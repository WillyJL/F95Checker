#include "wayland.h"

#if PLAT_OS == PLAT_OS_LINUX

#include <SDL3/SDL_loadso.h>

#define PFX "Wayland"

// Loaded at runtime like SDL does, only the few types and functions used here are declared. Their
// ABI has been stable since libwayland 1.11.
struct wl_display;
struct wl_event_queue;
struct wl_interface;
struct wl_proxy;

#define WL_DISPLAY_GET_REGISTRY 1

typedef struct {
    void (*global)(
        void* data,
        struct wl_proxy* registry,
        uint32_t name,
        const char* interface,
        uint32_t version);
    void (*global_remove)(void* data, struct wl_proxy* registry, uint32_t name);
} gui_wayland_registry_listener_t;

// clang-format off
#define GUI_WAYLAND_FUNCTIONS(X) \
    X(wl_display_create_queue, struct wl_event_queue*, (struct wl_display*)) \
    X(wl_display_roundtrip_queue, int, (struct wl_display*, struct wl_event_queue*)) \
    X(wl_event_queue_destroy, void, (struct wl_event_queue*)) \
    X(wl_proxy_create_wrapper, void*, (void*)) \
    X(wl_proxy_wrapper_destroy, void, (void*)) \
    X(wl_proxy_set_queue, void, (struct wl_proxy*, struct wl_event_queue*)) \
    X(wl_proxy_marshal_constructor, struct wl_proxy*, (struct wl_proxy*, uint32_t, const struct wl_interface*, ...)) \
    X(wl_proxy_add_listener, int, (struct wl_proxy*, void (**)(void), void*)) \
    X(wl_proxy_destroy, void, (struct wl_proxy*))
// clang-format on

typedef struct {
#define GUI_WAYLAND_FIELD(name, ret, args) ret(*name) args;
    GUI_WAYLAND_FUNCTIONS(GUI_WAYLAND_FIELD)
#undef GUI_WAYLAND_FIELD
    const struct wl_interface* wl_registry_interface;
} gui_wayland_t;

typedef struct {
    const char* interface;
    bool found;
} gui_wayland_search_t;

// Never unloaded, SDL keeps its own reference for the display connection anyway
static const gui_wayland_t* gui_wayland_load() {
    static bool loaded = false;
    static gui_wayland_t wl;
    static const gui_wayland_t* result = NULL;
    if(loaded) return result;
    loaded = true;

    SDL_SharedObject* object = SDL_LoadObject("libwayland-client.so.0");
    if(object == NULL) {
        PLAT_LOG_W(PFX, "Can't load libwayland-client: %s", SDL_GetError());
        return NULL;
    }
    bool ok = true;
#define GUI_WAYLAND_LOAD(name, ret, args)                              \
    wl.name = (ret(*) args)(uintptr_t)SDL_LoadFunction(object, #name); \
    ok &= wl.name != NULL;
    GUI_WAYLAND_FUNCTIONS(GUI_WAYLAND_LOAD)
#undef GUI_WAYLAND_LOAD
    wl.wl_registry_interface = (const struct wl_interface*)(uintptr_t)SDL_LoadFunction(
        object,
        "wl_registry_interface");
    ok &= wl.wl_registry_interface != NULL;
    if(!ok) {
        PLAT_LOG_W(PFX, "libwayland-client is missing functions");
        SDL_UnloadObject(object);
        return NULL;
    }
    result = &wl;
    return result;
}

static void gui_wayland_global(
    void* data,
    struct wl_proxy* registry,
    uint32_t name,
    const char* interface,
    uint32_t version) {
    UNUSED(registry);
    UNUSED(name);
    UNUSED(version);
    gui_wayland_search_t* search = data;
    if(strcmp(interface, search->interface) == 0) search->found = true;
}

static void gui_wayland_global_remove(void* data, struct wl_proxy* registry, uint32_t name) {
    UNUSED(data);
    UNUSED(registry);
    UNUSED(name);
}

bool gui_wayland_has_global(void* display, const char* interface) {
    const gui_wayland_t* wl = gui_wayland_load();
    if(wl == NULL) return false;

    // On a queue of its own, so the roundtrip doesn't dispatch events meant for SDL
    struct wl_event_queue* queue = wl->wl_display_create_queue(display);
    if(queue == NULL) {
        PLAT_LOG_W(PFX, "Can't create an event queue");
        return false;
    }
    struct wl_proxy* wrapper = wl->wl_proxy_create_wrapper(display);
    if(wrapper == NULL) {
        PLAT_LOG_W(PFX, "Can't wrap the display");
        wl->wl_event_queue_destroy(queue);
        return false;
    }
    wl->wl_proxy_set_queue(wrapper, queue);
    struct wl_proxy* registry = wl->wl_proxy_marshal_constructor(
        wrapper,
        WL_DISPLAY_GET_REGISTRY,
        wl->wl_registry_interface,
        NULL);
    wl->wl_proxy_wrapper_destroy(wrapper);

    bool found = false;
    if(registry == NULL) {
        PLAT_LOG_W(PFX, "Can't get the registry");
    } else {
        static const gui_wayland_registry_listener_t listener = {
            .global = gui_wayland_global,
            .global_remove = gui_wayland_global_remove,
        };
        gui_wayland_search_t search = {.interface = interface};
        wl->wl_proxy_add_listener(registry, (void (**)(void))&listener, &search);
        if(wl->wl_display_roundtrip_queue(display, queue) < 0) {
            PLAT_LOG_W(PFX, "Can't enumerate the globals");
        } else {
            found = search.found;
        }
        wl->wl_proxy_destroy(registry);
    }
    wl->wl_event_queue_destroy(queue);
    return found;
}

#else

bool gui_wayland_has_global(void* display, const char* interface) {
    UNUSED(display);
    UNUSED(interface);
    return false;
}

#endif
