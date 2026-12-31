#include "_notify.h"

#include <plat/_plat_app.h>
#include <SDL3/SDL_loadso.h>
#include <stdatomic.h>

#define PFX "Notify"

#define NOTIFY_THREAD_STACK (256 * 1024)
#define NOTIFY_POLL_MS      (100)
#define NOTIFY_CALL_MS      (2000)
// Servers that never say they're closed don't grow this forever
#define NOTIFY_MAX_TRACKED  (64)

typedef struct {
    m_string_t title;
    m_string_t body;
    m_string_t icon;
    m_string_t image_path;
    m_string_list_t actions;
    int32_t timeout_ms;
    notify_callback_t callback;
    void* ctx;
} notify_request_t;

M_LIST_DUALF_DEF(notify_request_ptr_list, notify_request_t*, M_PTR_OPLIST)
#define M_OPL_notify_request_ptr_list_t() \
    M_LIST_DUALF_OPLIST(notify_request_ptr_list, M_PTR_OPLIST)

typedef struct {
    uint32_t id;
    notify_callback_t callback;
    void* ctx;
} notify_tracked_t;

M_ARRAY_DEF(notify_tracked_array, notify_tracked_t, M_POD_OPLIST)

struct notify_t {
    const notify_dbus_t* dbus;
    m_string_t bus_address;
    bool session_bus;
    plat_thread_t* thread;
    atomic_bool quit;
    // Callbacks posted to the main thread and not run yet, the last one frees it after
    // notify_free()
    atomic_size_t pending;
    bool freed;

    // Protects requests
    plat_mutex_t* mutex;
    notify_request_ptr_list_t requests;

    // Only used on the notify thread
    DBusConnection* connection;
    bool connect_failed;
    notify_tracked_array_t tracked;
};

typedef struct {
    notify_t* notify;
    notify_callback_t callback;
    void* ctx;
    m_string_t action;
} notify_invoked_t;

static const notify_dbus_t* notify_dbus_load() {
    static notify_dbus_t dbus;
    SDL_SharedObject* object = SDL_LoadObject("libdbus-1.so.3");
    if(object == NULL) return NULL;
    bool ok = true;
#define NOTIFY_DBUS_LOAD(name, ret, args)                                \
    dbus.name = (ret(*) args)(uintptr_t)SDL_LoadFunction(object, #name); \
    ok &= dbus.name != NULL;
    NOTIFY_DBUS_FUNCTIONS(NOTIFY_DBUS_LOAD)
#undef NOTIFY_DBUS_LOAD
    if(!ok) {
        PLAT_LOG_W(PFX, "libdbus is missing functions");
        SDL_UnloadObject(object);
        return NULL;
    }
    // SDL also uses it from its own threads
    dbus.dbus_threads_init_default();
    return &dbus;
}

const notify_dbus_t* notify_dbus() {
    static bool loaded = false;
    static const notify_dbus_t* dbus = NULL;
    if(!loaded) {
        loaded = true;
        dbus = notify_dbus_load();
    }
    return dbus;
}

static void notify_request_free(notify_request_t* request) {
    m_string_clear(request->title);
    m_string_clear(request->body);
    m_string_clear(request->icon);
    m_string_clear(request->image_path);
    m_string_list_clear(request->actions);
    free(request);
}

static void notify_disconnect(notify_t* notify) {
    if(notify->connection == NULL) return;
    notify->dbus->dbus_connection_close(notify->connection);
    notify->dbus->dbus_connection_unref(notify->connection);
    notify->connection = NULL;
    notify_tracked_array_reset(notify->tracked);
}

static bool notify_connect(notify_t* notify) {
    if(notify->connection != NULL) {
        if(notify->dbus->dbus_connection_get_is_connected(notify->connection)) return true;
        notify_disconnect(notify);
    }
    const notify_dbus_t* dbus = notify->dbus;
    DBusError error;
    dbus->dbus_error_init(&error);
    DBusConnection* connection;
    if(notify->session_bus) {
        connection = dbus->dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    } else {
        connection = dbus->dbus_connection_open_private(
            m_string_get_cstr(notify->bus_address),
            &error);
        if(connection != NULL && !dbus->dbus_bus_register(connection, &error)) {
            dbus->dbus_connection_close(connection);
            dbus->dbus_connection_unref(connection);
            connection = NULL;
        }
    }
    if(connection != NULL) {
        // libdbus exits the process by default when the bus goes away
        dbus->dbus_connection_set_exit_on_disconnect(connection, false);
        dbus->dbus_bus_add_match(
            connection,
            "type='signal',interface='" NOTIFY_DBUS_INTERFACE "'",
            &error);
    }
    if(dbus->dbus_error_is_set(&error)) {
        // Only once, it's retried for every notification
        if(!notify->connect_failed) {
            PLAT_LOG_W(PFX, "Can't connect to D-Bus: %s", error.message);
        }
        if(connection != NULL) {
            dbus->dbus_connection_close(connection);
            dbus->dbus_connection_unref(connection);
            connection = NULL;
        }
    }
    dbus->dbus_error_free(&error);
    notify->connect_failed = connection == NULL;
    notify->connection = connection;
    return connection != NULL;
}

static void notify_append_string(const notify_dbus_t* dbus, DBusMessageIter* iter, const char* s) {
    dbus->dbus_message_iter_append_basic(iter, DBUS_TYPE_STRING, &s);
}

static void notify_append_hint(
    const notify_dbus_t* dbus,
    DBusMessageIter* hints,
    const char* key,
    int type,
    const char* signature,
    const void* value) {
    DBusMessageIter entry;
    DBusMessageIter variant;
    dbus->dbus_message_iter_open_container(hints, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    notify_append_string(dbus, &entry, key);
    dbus->dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant);
    dbus->dbus_message_iter_append_basic(&variant, type, value);
    dbus->dbus_message_iter_close_container(&entry, &variant);
    dbus->dbus_message_iter_close_container(hints, &entry);
}

// Like desktop-notifier, which Python uses
static void notify_request_send(notify_t* notify, notify_request_t* request) {
    const notify_dbus_t* dbus = notify->dbus;
    DBusMessage* message = dbus->dbus_message_new_method_call(
        NOTIFY_DBUS_NAME,
        NOTIFY_DBUS_PATH,
        NOTIFY_DBUS_INTERFACE,
        "Notify");
    DBusMessageIter args;
    dbus->dbus_message_iter_init_append(message, &args);
    notify_append_string(dbus, &args, PLAT_APP_NAME);
    const uint32_t replaces_id = 0;
    dbus->dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &replaces_id);
    notify_append_string(dbus, &args, m_string_get_cstr(request->icon));
    notify_append_string(dbus, &args, m_string_get_cstr(request->title));
    notify_append_string(dbus, &args, m_string_get_cstr(request->body));

    DBusMessageIter actions;
    dbus->dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &actions);
    for each(m_string_t*, action, m_string_list_t, request->actions) {
        notify_append_string(dbus, &actions, m_string_get_cstr(*action));
    }
    dbus->dbus_message_iter_close_container(&args, &actions);

    DBusMessageIter hints;
    dbus->dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &hints);
    const uint8_t urgency_normal = 1;
    notify_append_hint(dbus, &hints, "urgency", DBUS_TYPE_BYTE, "y", &urgency_normal);
    if(!m_string_empty_p(request->image_path)) {
        const char* image_path = m_string_get_cstr(request->image_path);
        notify_append_hint(dbus, &hints, "image-path", DBUS_TYPE_STRING, "s", &image_path);
    }
    dbus->dbus_message_iter_close_container(&args, &hints);
    dbus->dbus_message_iter_append_basic(&args, DBUS_TYPE_INT32, &request->timeout_ms);

    DBusError error;
    dbus->dbus_error_init(&error);
    DBusMessage* reply = dbus->dbus_connection_send_with_reply_and_block(
        notify->connection,
        message,
        NOTIFY_CALL_MS,
        &error);
    dbus->dbus_message_unref(message);
    if(reply == NULL) {
        PLAT_LOG_W(PFX, "Notify failed: %s", error.message);
        dbus->dbus_error_free(&error);
        return;
    }
    uint32_t id = 0;
    DBusMessageIter iter;
    if(dbus->dbus_message_iter_init(reply, &iter) &&
       dbus->dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_UINT32) {
        dbus->dbus_message_iter_get_basic(&iter, &id);
    }
    dbus->dbus_message_unref(reply);
    PLAT_LOG_D(PFX, "Sent '%s' as %u", m_string_get_cstr(request->title), id);
    if(request->callback == NULL || id == 0) return;
    if(notify_tracked_array_size(notify->tracked) >= NOTIFY_MAX_TRACKED) {
        notify_tracked_array_pop_at(NULL, notify->tracked, 0);
    }
    notify_tracked_array_push_back(
        notify->tracked,
        (notify_tracked_t){.id = id, .callback = request->callback, .ctx = request->ctx});
}

static void notify_invoked_run(void* ctx) {
    notify_invoked_t* invoked = ctx;
    notify_t* notify = invoked->notify;
    if(!notify->freed) {
        invoked->callback(invoked->ctx, m_string_get_cstr(invoked->action));
    }
    m_string_clear(invoked->action);
    free(invoked);
    if(atomic_fetch_sub(&notify->pending, 1) == 1 && notify->freed) {
        free(notify);
    }
}

static void notify_signal(notify_t* notify, DBusMessage* message) {
    const notify_dbus_t* dbus = notify->dbus;
    const bool invoked = dbus->dbus_message_is_signal(
        message,
        NOTIFY_DBUS_INTERFACE,
        "ActionInvoked");
    const bool closed = dbus->dbus_message_is_signal(
        message,
        NOTIFY_DBUS_INTERFACE,
        "NotificationClosed");
    if(!invoked && !closed) return;
    DBusMessageIter iter;
    uint32_t id = 0;
    if(!dbus->dbus_message_iter_init(message, &iter) ||
       dbus->dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_UINT32) {
        return;
    }
    dbus->dbus_message_iter_get_basic(&iter, &id);
    for(size_t i = 0; i < notify_tracked_array_size(notify->tracked); i++) {
        const notify_tracked_t tracked = *notify_tracked_array_get(notify->tracked, i);
        if(tracked.id != id) continue;
        if(closed) {
            notify_tracked_array_pop_at(NULL, notify->tracked, i);
            return;
        }
        const char* action = NULL;
        if(dbus->dbus_message_iter_next(&iter) &&
           dbus->dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_STRING) {
            dbus->dbus_message_iter_get_basic(&iter, &action);
        }
        if(action == NULL) return;
        PLAT_LOG_D(PFX, "Action '%s' on %u", action, id);
        notify_invoked_t* run = malloc(sizeof(notify_invoked_t));
        run->notify = notify;
        run->callback = tracked.callback;
        run->ctx = tracked.ctx;
        m_string_init_set(run->action, action);
        atomic_fetch_add(&notify->pending, 1);
        plat_run_soon(notify_invoked_run, run);
        return;
    }
}

static plat_thread_result_t notify_thread(void* ctx) {
    notify_t* notify = ctx;
    const notify_dbus_t* dbus = notify->dbus;
    while(!atomic_load(&notify->quit)) {
        plat_mutex_acquire(notify->mutex, PLAT_TIMEOUT_FOREVER);
        notify_request_t* request = NULL;
        if(!notify_request_ptr_list_empty_p(notify->requests)) {
            notify_request_ptr_list_pop_front(&request, notify->requests);
        }
        plat_mutex_release(notify->mutex);
        if(request != NULL) {
            if(notify_connect(notify)) notify_request_send(notify, request);
            notify_request_free(request);
            continue;
        }
        if(notify->connection == NULL) {
            plat_time_sleep_ms(NOTIFY_POLL_MS);
            continue;
        }
        if(!dbus->dbus_connection_read_write(notify->connection, NOTIFY_POLL_MS)) {
            notify_disconnect(notify);
            continue;
        }
        DBusMessage* message;
        while((message = dbus->dbus_connection_pop_message(notify->connection)) != NULL) {
            notify_signal(notify, message);
            dbus->dbus_message_unref(message);
        }
    }
    notify_disconnect(notify);
    return 0;
}

notify_t* notify_init(const char* bus_address) {
    const notify_dbus_t* dbus = notify_dbus();
    if(dbus == NULL) {
        PLAT_LOG_I(PFX, "libdbus not available, notifications are disabled");
        return NULL;
    }
    notify_t* notify = malloc(sizeof(notify_t));
    notify->dbus = dbus;
    m_string_init_set(notify->bus_address, bus_address != NULL ? bus_address : "");
    notify->session_bus = bus_address == NULL;
    atomic_init(&notify->quit, false);
    atomic_init(&notify->pending, 0);
    notify->freed = false;
    notify->mutex = plat_mutex_alloc(PLAT_MUTEX_TYPE_NORMAL);
    notify_request_ptr_list_init(notify->requests);
    notify->connection = NULL;
    notify->connect_failed = false;
    notify_tracked_array_init(notify->tracked);
    notify->thread = plat_thread_start("notify", notify_thread, notify, NOTIFY_THREAD_STACK);
    return notify;
}

void notify_send(notify_t* notify, const notify_params_t* params) {
    notify_request_t* request = malloc(sizeof(notify_request_t));
    m_string_init_set(request->title, params->title);
    m_string_init_set(request->body, params->body != NULL ? params->body : "");
    m_string_init_set(request->icon, params->icon != NULL ? params->icon : "");
    m_string_init_set(request->image_path, params->image_path != NULL ? params->image_path : "");
    m_string_list_init(request->actions);
    for(size_t i = 0; i < params->actions_count; i++) {
        m_string_set_cstr(*m_string_list_push_back_new(request->actions), params->actions[i][0]);
        m_string_set_cstr(*m_string_list_push_back_new(request->actions), params->actions[i][1]);
    }
    request->timeout_ms = params->timeout_ms;
    request->callback = params->callback;
    request->ctx = params->ctx;
    plat_mutex_acquire(notify->mutex, PLAT_TIMEOUT_FOREVER);
    notify_request_ptr_list_push_back(notify->requests, request);
    plat_mutex_release(notify->mutex);
}

void notify_free(notify_t* notify) {
    atomic_store(&notify->quit, true);
    plat_thread_join(notify->thread, NULL, PLAT_TIMEOUT_FOREVER);
    for each(notify_request_t**, request, notify_request_ptr_list_t, notify->requests) {
        notify_request_free(*request);
    }
    notify_request_ptr_list_clear(notify->requests);
    notify_tracked_array_clear(notify->tracked);
    plat_mutex_free(notify->mutex);
    m_string_clear(notify->bus_address);
    notify->freed = true;
    if(atomic_load(&notify->pending) == 0) free(notify);
}
