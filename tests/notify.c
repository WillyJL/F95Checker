#define TEST_SUITE "notify"
#include "test.h"

#include "gui/icons.h"
#include "gui/notify.h"
#include "notify/_notify.h"

#include <SDL3_image/SDL_image.h>
#include <signal.h>
#include <stdatomic.h>

// A private bus with only a fake notification server on it, without service activation so no real
// notification daemon can be started on it

typedef struct {
    plat_path_t* dir;
    plat_proc_t* daemon;
    m_string_t address;
} bus_t;

static bool bus_init(bus_t* bus) {
    bus->dir = test_temp_dir_init();
    m_string_init(bus->address);
    plat_path_t* socket = plat_path_dup(bus->dir);
    plat_path_join(socket, "bus");
    plat_path_t* config = plat_path_dup(bus->dir);
    plat_path_join(config, "bus.conf");
    m_string_t text;
    m_string_init_printf(
        text,
        "<!DOCTYPE busconfig PUBLIC \"-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN\"\n"
        " \"http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd\">\n"
        "<busconfig><type>session</type><listen>unix:path=%s</listen>"
        "<auth>EXTERNAL</auth><policy context=\"default\"><allow send_destination=\"*\"/>"
        "<allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>\n",
        plat_path_cstr(socket));
    plat_path_write_raw(config, m_string_get_cstr(text), m_string_size(text));
    m_string_printf(text, "--config-file=%s", plat_path_cstr(config));
    const char* argv[] = {"dbus-daemon", m_string_get_cstr(text), "--nofork", NULL};
    bus->daemon = plat_proc_spawn(&(plat_proc_params_t){.argv = argv, .quiet = true});
    m_string_clear(text);
    bool ready = false;
    for(int32_t i = 0; bus->daemon != NULL && i < 5000 && !ready; i++) {
        struct stat info;
        ready = stat(plat_path_cstr(socket), &info) == 0;
        if(!ready) plat_time_sleep_ms(1);
    }
    m_string_printf(bus->address, "unix:path=%s", plat_path_cstr(socket));
    plat_path_free(socket);
    plat_path_free(config);
    return ready;
}

static void bus_free(bus_t* bus) {
    if(bus->daemon != NULL) {
        kill((pid_t)plat_proc_pid(bus->daemon), SIGTERM);
        plat_proc_wait(bus->daemon, 5000, NULL);
        plat_proc_free(bus->daemon);
    }
    m_string_clear(bus->address);
    test_temp_dir_free(bus->dir);
}

typedef struct {
    const notify_dbus_t* dbus;
    DBusConnection* connection;
    plat_thread_t* thread;
    atomic_bool quit;
    atomic_int calls;
    // Sent back after each call, NULL for none
    const char* invoke;
    // Only read after the thread is joined
    m_string_t recorded;
} server_t;

static void server_record_iter(server_t* server, DBusMessageIter* iter) {
    const notify_dbus_t* dbus = server->dbus;
    do {
        const int type = dbus->dbus_message_iter_get_arg_type(iter);
        if(type == DBUS_TYPE_STRING) {
            const char* text;
            dbus->dbus_message_iter_get_basic(iter, &text);
            m_string_cat_printf(server->recorded, "'%s'", text);
        } else if(type == DBUS_TYPE_UINT32 || type == DBUS_TYPE_INT32) {
            int32_t value;
            dbus->dbus_message_iter_get_basic(iter, &value);
            m_string_cat_printf(server->recorded, "%d", value);
        } else if(type == DBUS_TYPE_BYTE) {
            uint8_t value;
            dbus->dbus_message_iter_get_basic(iter, &value);
            m_string_cat_printf(server->recorded, "y%u", value);
        } else if(
            type == DBUS_TYPE_ARRAY || type == DBUS_TYPE_DICT_ENTRY || type == DBUS_TYPE_VARIANT) {
            DBusMessageIter sub;
            dbus->dbus_message_iter_recurse(iter, &sub);
            m_string_cat_cstr(server->recorded, "[");
            if(dbus->dbus_message_iter_get_arg_type(&sub) != 0) server_record_iter(server, &sub);
            m_string_cat_cstr(server->recorded, "]");
        }
        m_string_cat_cstr(server->recorded, " ");
    } while(dbus->dbus_message_iter_next(iter));
}

static void server_signal(server_t* server, const char* name, uint32_t id, const char* action) {
    const notify_dbus_t* dbus = server->dbus;
    DBusMessage* signal = dbus->dbus_message_new_signal(
        NOTIFY_DBUS_PATH,
        NOTIFY_DBUS_INTERFACE,
        name);
    DBusMessageIter args;
    dbus->dbus_message_iter_init_append(signal, &args);
    dbus->dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &id);
    if(action != NULL) {
        dbus->dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &action);
    } else {
        const uint32_t reason = 2;
        dbus->dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &reason);
    }
    dbus->dbus_connection_send(server->connection, signal, NULL);
    dbus->dbus_message_unref(signal);
}

static plat_thread_result_t server_thread(void* ctx) {
    server_t* server = ctx;
    const notify_dbus_t* dbus = server->dbus;
    while(
        !atomic_load(&server->quit) && dbus->dbus_connection_read_write(server->connection, 20)) {
        DBusMessage* message;
        while((message = dbus->dbus_connection_pop_message(server->connection)) != NULL) {
            if(dbus->dbus_message_is_method_call(message, NOTIFY_DBUS_INTERFACE, "Notify")) {
                DBusMessageIter iter;
                if(dbus->dbus_message_iter_init(message, &iter)) server_record_iter(server, &iter);
                m_string_cat_cstr(server->recorded, "|");
                const uint32_t id = (uint32_t)atomic_fetch_add(&server->calls, 1) + 10;
                DBusMessage* reply = dbus->dbus_message_new_method_return(message);
                DBusMessageIter args;
                dbus->dbus_message_iter_init_append(reply, &args);
                dbus->dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &id);
                dbus->dbus_connection_send(server->connection, reply, NULL);
                dbus->dbus_message_unref(reply);
                // Another notification's events must not be confused with this one
                server_signal(server, "ActionInvoked", id + 100, "default");
                if(server->invoke != NULL) {
                    server_signal(server, "ActionInvoked", id, server->invoke);
                    server_signal(server, "NotificationClosed", id, NULL);
                }
                dbus->dbus_connection_flush(server->connection);
            }
            dbus->dbus_message_unref(message);
        }
    }
    return 0;
}

static bool server_init(server_t* server, const char* address, const char* invoke) {
    server->dbus = notify_dbus();
    atomic_init(&server->quit, false);
    atomic_init(&server->calls, 0);
    server->invoke = invoke;
    m_string_init(server->recorded);
    DBusError error;
    server->dbus->dbus_error_init(&error);
    server->connection = server->dbus->dbus_connection_open_private(address, &error);
    bool ok = server->connection != NULL &&
              server->dbus->dbus_bus_register(server->connection, &error) &&
              server->dbus->dbus_bus_request_name(
                  server->connection,
                  NOTIFY_DBUS_NAME,
                  DBUS_NAME_FLAG_DO_NOT_QUEUE,
                  &error) == 1;
    server->dbus->dbus_error_free(&error);
    if(ok) {
        server->dbus->dbus_connection_set_exit_on_disconnect(server->connection, false);
        server->thread = plat_thread_start("server", server_thread, server, 256 * 1024);
    }
    return ok;
}

static void server_free(server_t* server) {
    if(server->connection != NULL) {
        atomic_store(&server->quit, true);
        if(server->thread != NULL) plat_thread_join(server->thread, NULL, PLAT_TIMEOUT_FOREVER);
        server->dbus->dbus_connection_close(server->connection);
        server->dbus->dbus_connection_unref(server->connection);
    }
    m_string_clear(server->recorded);
}

typedef struct {
    int32_t calls;
    m_string_t action;
} clicked_t;

static void clicked(void* ctx, const char* action) {
    clicked_t* clicked = ctx;
    clicked->calls++;
    m_string_set_cstr(clicked->action, action);
}

static bool wait_until(atomic_int* value, int32_t expected) {
    for(int32_t i = 0; i < 5000 && atomic_load(value) < expected; i++) {
        plat_run_tick();
        plat_time_sleep_ms(1);
    }
    return atomic_load(value) >= expected;
}

#define SKIP_WITHOUT_DBUS()                                        \
    do {                                                           \
        if(notify_dbus() == NULL) {                                \
            PLAT_LOG_W("Test", "libdbus not available, skipping"); \
            return;                                                \
        }                                                          \
    } while(0)

TEST(send) {
    SKIP_WITHOUT_DBUS();
    bus_t bus;
    const bool bus_ok = bus_init(&bus);
    server_t server;
    const bool server_ok = bus_ok && server_init(&server, m_string_get_cstr(bus.address), "open");
    clicked_t result = {0};
    m_string_init(result.action);
    m_string_t recorded;
    m_string_init(recorded);
    bool sent = false;
    if(server_ok) {
        notify_t* notify = notify_init(m_string_get_cstr(bus.address));
        static const char* const actions[][2] = {{"open", "Open in Browser"}, {"view", "View"}};
        notify_send(
            notify,
            &(notify_params_t){
                .title = "Updates",
                .body = "1 item has received updates!",
                .icon = "/icons/icon.png",
                .image_path = "/images/1/cover.webp",
                .actions = actions,
                .actions_count = ARRAY_LEN(actions),
                .timeout_ms = 5000,
                .callback = clicked,
                .ctx = &result,
            });
        notify_send(notify, &(notify_params_t){.title = "Plain", .timeout_ms = -1});
        sent = wait_until(&server.calls, 2);
        for(int32_t i = 0; i < 2000 && result.calls == 0; i++) {
            plat_run_tick();
            plat_time_sleep_ms(1);
        }
        notify_free(notify);
        atomic_store(&server.quit, true);
        plat_thread_join(server.thread, NULL, PLAT_TIMEOUT_FOREVER);
        server.thread = NULL;
        m_string_swap(recorded, server.recorded);
        server_free(&server);
    }
    bus_free(&bus);

    CHECK(bus_ok);
    CHECK(server_ok);
    CHECK(sent);
    CHECK_MSTR(
        recorded,
        "'F95Checker' 0 '/icons/icon.png' 'Updates' '1 item has received updates!' "
        "['open' 'Open in Browser' 'view' 'View' ] "
        "[['urgency' [y1 ] ] ['image-path' ['/images/1/cover.webp' ] ] ] 5000 |"
        "'F95Checker' 0 '' 'Plain' '' [] [['urgency' [y1 ] ] ] -1 |");
    // Only the action for this notification, once
    CHECK_INT(result.calls, 1);
    CHECK_MSTR(result.action, "open");
    m_string_clear(result.action);
    m_string_clear(recorded);
}

// Without a server or a bus, notifications are dropped and nothing hangs
TEST(no_server) {
    SKIP_WITHOUT_DBUS();
    bus_t bus;
    const bool bus_ok = bus_init(&bus);
    notify_t* notify = notify_init(m_string_get_cstr(bus.address));
    notify_send(notify, &(notify_params_t){.title = "Nobody"});
    plat_time_sleep_ms(200);
    const plat_time_ms_t start = plat_time_get_mono_ms();
    notify_free(notify);
    const plat_time_ms_t took = plat_time_get_mono_ms() - start;

    notify_t* nowhere = notify_init("unix:path=/nonexistent/bus");
    notify_send(nowhere, &(notify_params_t){.title = "Nowhere"});
    notify_send(nowhere, &(notify_params_t){.title = "Nowhere"});
    plat_time_sleep_ms(100);
    notify_free(nowhere);
    bus_free(&bus);
    CHECK(bus_ok);
    CHECK(took < 3000);
}

// Callbacks already handed to the main thread don't run after notify_free()
TEST(free_pending) {
    SKIP_WITHOUT_DBUS();
    bus_t bus;
    const bool bus_ok = bus_init(&bus);
    server_t server;
    const bool server_ok = bus_ok && server_init(&server, m_string_get_cstr(bus.address), "view");
    clicked_t result = {0};
    m_string_init(result.action);
    if(server_ok) {
        notify_t* notify = notify_init(m_string_get_cstr(bus.address));
        notify_send(
            notify,
            &(notify_params_t){.title = "Late", .callback = clicked, .ctx = &result});
        // Without running the main thread queue
        for(int32_t i = 0; i < 5000 && atomic_load(&server.calls) < 1; i++) {
            plat_time_sleep_ms(1);
        }
        plat_time_sleep_ms(200);
        notify_free(notify);
        plat_run_tick();
        server_free(&server);
    }
    bus_free(&bus);
    CHECK(server_ok);
    CHECK_INT(result.calls, 0);
    m_string_clear(result.action);
}

TEST(msgbox_action) {
    // Shown as usual while visible and focused
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_ERROR, "Rate limit", false, true),
        GUI_NOTIFY_MSGBOX_SHOW);
    // Only warnings and errors are notified about
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_INFO, "Added games", true, false),
        GUI_NOTIFY_MSGBOX_SHOW);
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_WARN, "RPC server error", false, false),
        GUI_NOTIFY_MSGBOX_NOTIFY);
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_ERROR, "Oops", true, false),
        GUI_NOTIFY_MSGBOX_NOTIFY);
    // Temporary errors are dropped only while hidden, unfocused they're still notified about
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_WARN, "Rate limit", true, false),
        GUI_NOTIFY_MSGBOX_DROP);
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_ERROR, "Login expired", true, true),
        GUI_NOTIFY_MSGBOX_DROP);
    CHECK_INT(
        gui_notify_msgbox_action(MSGBOX_LEVEL_WARN, "Rate limit", false, false),
        GUI_NOTIFY_MSGBOX_NOTIFY);
}

TEST(updates_text) {
    m_string_t text;
    m_string_init(text);
    gui_notify_updates_text(1, text);
    CHECK_MSTR(text, "1 item in your library has received updates!");
    gui_notify_updates_text(3, text);
    CHECK_MSTR(text, "3 items in your library have received updates!");
    m_string_clear(text);
}

// Red, green and blue thirds along the long side, the middle one as long as the short side
static void notify_write_thirds(const char* path, int32_t width, int32_t height) {
    SDL_Surface* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    const int32_t side = MIN(width, height);
    const int32_t edge = (MAX(width, height) - side) / 2;
    for(int32_t y = 0; y < height; y++) {
        for(int32_t x = 0; x < width; x++) {
            const int32_t along = width > height ? x : y;
            const uint8_t r = along < edge ? 255 : 0;
            const uint8_t g = along >= edge && along < edge + side ? 255 : 0;
            const uint8_t b = along >= edge + side ? 255 : 0;
            SDL_WriteSurfacePixel(surface, x, y, r, g, b, 255);
        }
    }
    IMG_SavePNG(surface, path);
    SDL_DestroySurface(surface);
}

// Size of the banner, and whether all of it is green
static bool notify_banner_green(const char* path, int32_t* width, int32_t* height) {
    SDL_Surface* surface = IMG_Load(path);
    if(surface == NULL) return false;
    *width = surface->w;
    *height = surface->h;
    bool green = true;
    for(int32_t y = 0; y < surface->h; y++) {
        for(int32_t x = 0; x < surface->w; x++) {
            uint8_t r, g, b, a;
            SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a);
            green = green && r == 0 && g == 255 && b == 0;
        }
    }
    SDL_DestroySurface(surface);
    return green;
}

// Notification servers squish it to a square, so it's the middle of the cover instead
TEST(crop_banner) {
    plat_path_t* dir = test_temp_dir_init();
    plat_path_t* cover = plat_path_dup(dir);
    plat_path_join(cover, "cover.png");
    plat_path_t* banner = plat_path_dup(dir);
    plat_path_join(banner, "banner.png");
    m_string_t error;
    m_string_init(error);

    notify_write_thirds(plat_path_cstr(cover), 40, 20);
    const bool wide_ok = gui_notify_crop_banner(
        plat_path_cstr(cover),
        plat_path_cstr(banner),
        error);
    int32_t wide_w = 0, wide_h = 0;
    const bool wide_green = notify_banner_green(plat_path_cstr(banner), &wide_w, &wide_h);

    notify_write_thirds(plat_path_cstr(cover), 20, 40);
    const bool tall_ok = gui_notify_crop_banner(
        plat_path_cstr(cover),
        plat_path_cstr(banner),
        error);
    int32_t tall_w = 0, tall_h = 0;
    const bool tall_green = notify_banner_green(plat_path_cstr(banner), &tall_w, &tall_h);

    plat_path_join(cover, "missing");
    const bool missing = gui_notify_crop_banner(
        plat_path_cstr(cover),
        plat_path_cstr(banner),
        error);
    const bool explained = !m_string_empty_p(error);

    m_string_clear(error);
    plat_path_free(banner);
    plat_path_free(cover);
    test_temp_dir_free(dir);
    CHECK(wide_ok);
    CHECK_INT(wide_w, 20);
    CHECK_INT(wide_h, 20);
    CHECK(wide_green);
    CHECK(tall_ok);
    CHECK_INT(tall_w, 20);
    CHECK_INT(tall_h, 20);
    CHECK(tall_green);
    CHECK(!missing);
    CHECK(explained);
}

static size_t notify_count(const char* str, const char* sub) {
    size_t count = 0;
    for(const char* found = strstr(str, sub); found != NULL; found = strstr(found + 1, sub)) {
        count++;
    }
    return count;
}

// Cropped on a job and sent with it, or without one when the cover can't be read
TEST(banner_sent) {
    SKIP_WITHOUT_DBUS();
    bus_t bus;
    const bool bus_ok = bus_init(&bus);
    server_t server;
    const bool server_ok = bus_ok && server_init(&server, m_string_get_cstr(bus.address), NULL);
    plat_path_t* dir = test_temp_dir_init();
    // The icon and banner are written there
    const char* tmp = getenv("TMPDIR");
    m_string_t tmp_prev;
    m_string_init_set_cstr(tmp_prev, tmp != NULL ? tmp : "");
    setenv("TMPDIR", plat_path_cstr(dir), 1);
    plat_path_t* cover = plat_path_dup(dir);
    plat_path_join(cover, "cover.png");
    notify_write_thirds(plat_path_cstr(cover), 40, 20);
    plat_path_t* missing = plat_path_dup(dir);
    plat_path_join(missing, "missing.png");
    plat_path_t* banner = plat_path_dup(dir);
    plat_path_join(banner, "f95checker-banner.png");
    m_string_t recorded;
    m_string_init(recorded);
    bool sent = false;
    if(server_ok) {
        app_t* app = app_init(dir, NULL);
        app->rpc_port = 0;
        app->notify_bus = m_string_get_cstr(bus.address);
        gui_t gui = {.app = app};
        gui_notify_with_banner(&gui, "Updates", "Cropped", plat_path_cstr(cover));
        gui_notify_with_banner(&gui, "Updates", "Plain", plat_path_cstr(missing));
        sent = wait_until(&server.calls, 2);
        gui_notify_free(&gui);
        atomic_store(&server.quit, true);
        plat_thread_join(server.thread, NULL, PLAT_TIMEOUT_FOREVER);
        server.thread = NULL;
        m_string_swap(recorded, server.recorded);
        server_free(&server);
        app_free(app);
        plat_run_tick();
    }
    int32_t width = 0, height = 0;
    const bool green = notify_banner_green(plat_path_cstr(banner), &width, &height);
    // The embedded icon.png, written as is
    plat_path_t* icon = plat_path_dup(dir);
    plat_path_join(icon, "f95checker-icon.png");
    m_bstring_t icon_bytes;
    m_bstring_init(icon_bytes);
    const bool icon_read = plat_path_read_bytes(icon, icon_bytes);
    const bool icon_same = icon_read && m_bstring_size(icon_bytes) == gui_icons_icon_png_size &&
                           memcmp(
                               m_bstring_view(icon_bytes, 0, gui_icons_icon_png_size),
                               gui_icons_icon_png,
                               gui_icons_icon_png_size) == 0;
    m_bstring_clear(icon_bytes);
    plat_path_free(icon);
    m_string_t hint;
    m_string_init_printf(hint, "['image-path' ['%s' ] ]", plat_path_cstr(banner));
    const size_t with_banner = notify_count(m_string_get_cstr(recorded), m_string_get_cstr(hint));
    const size_t images = notify_count(m_string_get_cstr(recorded), "image-path");
    m_string_clear(hint);

    if(m_string_empty_p(tmp_prev)) {
        unsetenv("TMPDIR");
    } else {
        setenv("TMPDIR", m_string_get_cstr(tmp_prev), 1);
    }
    m_string_clear(tmp_prev);
    m_string_clear(recorded);
    plat_path_free(banner);
    plat_path_free(missing);
    plat_path_free(cover);
    test_temp_dir_free(dir);
    bus_free(&bus);
    CHECK(bus_ok);
    CHECK(server_ok);
    CHECK(sent);
    CHECK_INT(with_banner, 1);
    CHECK_INT(images, 1);
    CHECK(green);
    CHECK_INT(width, 20);
    CHECK(icon_same);
}

typedef struct {
    gui_t* gui;
    int32_t clicks;
    int32_t freed;
} notify_button_ctx_t;

static void notify_button_clicked(gui_t* gui, void* ctx) {
    notify_button_ctx_t* button = ctx;
    button->gui = gui;
    button->clicks++;
}

static void notify_button_free(void* ctx) {
    notify_button_ctx_t* button = ctx;
    button->freed++;
}

// Buttons go before View like Python, clicking one calls its func with its ctx
TEST(buttons) {
    SKIP_WITHOUT_DBUS();
    bus_t bus;
    const bool bus_ok = bus_init(&bus);
    server_t server;
    const bool server_ok = bus_ok &&
                           server_init(&server, m_string_get_cstr(bus.address), "button 1 0");
    plat_path_t* dir = test_temp_dir_init();
    notify_button_ctx_t ctx = {0};
    int32_t freed_before = -1;
    m_string_t recorded;
    m_string_init(recorded);
    gui_t gui = {0};
    if(server_ok) {
        app_t* app = app_init(dir, NULL);
        app->rpc_port = 0;
        app->notify_bus = m_string_get_cstr(bus.address);
        gui = (gui_t){.app = app};
        const gui_popup_button_t buttons[] = {
            {.text = "Open in Browser", .func = notify_button_clicked, .ctx = &ctx},
        };
        gui_notify(&gui, "Notifications", "Body", NULL, NULL, buttons, 1, &ctx, notify_button_free);
        wait_until(&server.calls, 1);
        for(int32_t i = 0; i < 2000 && ctx.clicks == 0; i++) {
            plat_run_tick();
            plat_time_sleep_ms(1);
        }
        freed_before = ctx.freed;
        gui_notify_free(&gui);
        atomic_store(&server.quit, true);
        plat_thread_join(server.thread, NULL, PLAT_TIMEOUT_FOREVER);
        server.thread = NULL;
        m_string_swap(recorded, server.recorded);
        server_free(&server);
        app_free(app);
        plat_run_tick();
    }
    test_temp_dir_free(dir);
    bus_free(&bus);
    CHECK(server_ok);
    CHECK(
        strstr(
            m_string_get_cstr(recorded),
            "['button 1 0' 'Open in Browser' 'default' '' 'view' 'View' ]") != NULL);
    CHECK_INT(ctx.clicks, 1);
    CHECK(ctx.gui == &gui);
    CHECK_INT(freed_before, 0);
    CHECK_INT(ctx.freed, 1);
    m_string_clear(recorded);
}

// Freed right away without notifications, once pushed out by newer ones, or with the rest at the end
TEST(buttons_ctx_freed) {
    SKIP_WITHOUT_DBUS();
    plat_path_t* dir = test_temp_dir_init();
    app_t* app = app_init(dir, NULL);
    app->rpc_port = 0;
    gui_t gui = {.app = app};

    app->notify_bus = "";
    notify_button_ctx_t off = {0};
    gui_notify(&gui, "Title", NULL, NULL, NULL, NULL, 0, &off, notify_button_free);
    const int32_t off_freed = off.freed;

    bus_t bus;
    const bool bus_ok = bus_init(&bus);
    app->notify_bus = m_string_get_cstr(bus.address);
    notify_button_ctx_t ctxs[ARRAY_LEN(gui.notify_sent) + 1] = {0};
    for(size_t i = 0; bus_ok && i < ARRAY_LEN(ctxs); i++) {
        gui_notify(&gui, "Title", NULL, NULL, NULL, NULL, 0, &ctxs[i], notify_button_free);
    }
    int32_t freed_sent = 0;
    for(size_t i = 0; i < ARRAY_LEN(ctxs); i++) {
        freed_sent += ctxs[i].freed;
    }
    const int32_t first_freed = ctxs[0].freed;
    gui_notify_free(&gui);
    int32_t freed_end = 0;
    for(size_t i = 0; i < ARRAY_LEN(ctxs); i++) {
        freed_end += ctxs[i].freed;
    }
    app_free(app);
    plat_run_tick();
    test_temp_dir_free(dir);
    bus_free(&bus);
    CHECK_INT(off_freed, 1);
    CHECK(bus_ok);
    // The oldest one made room for the last
    CHECK_INT(freed_sent, 1);
    CHECK_INT(first_freed, 1);
    CHECK_INT(freed_end, (int32_t)ARRAY_LEN(ctxs));
}
