#define TEST_SUITE "wayland"
#include "test.h"

#include "gui/wayland.h"

#if PLAT_OS == PLAT_OS_LINUX

#include <SDL3/SDL_loadso.h>
#include <sys/socket.h>
#include <unistd.h>

// A fake compositor on the other end of a socketpair: the registry events are written ahead, the
// client only reads them in its roundtrip. Its ids are predictable: 2 is the registry it creates
// first, 3 the callback of the roundtrip's sync.
#define WAYLAND_REGISTRY_ID 2
#define WAYLAND_CALLBACK_ID 3

typedef struct {
    void* (*connect_to_fd)(int fd);
    void (*disconnect)(void* display);
    void* display;
    int server;
    uint32_t events[256];
    size_t events_count;
} wayland_fake_t;

static bool wayland_fake_init(wayland_fake_t* fake) {
    *fake = (wayland_fake_t){.server = -1};
    SDL_SharedObject* object = SDL_LoadObject("libwayland-client.so.0");
    if(object == NULL) return false;
    fake->connect_to_fd = (void* (*)(int))(
        uintptr_t)SDL_LoadFunction(object, "wl_display_connect_to_fd");
    fake->disconnect = (void (*)(void*))(
        uintptr_t)SDL_LoadFunction(object, "wl_display_disconnect");
    if(fake->connect_to_fd == NULL || fake->disconnect == NULL) return false;

    int fds[2];
    if(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0) return false;
    fake->server = fds[1];
    // Takes the fd, the display closes it
    fake->display = fake->connect_to_fd(fds[0]);
    return fake->display != NULL;
}

static void wayland_fake_free(wayland_fake_t* fake) {
    if(fake->display != NULL) fake->disconnect(fake->display);
    if(fake->server >= 0) close(fake->server);
}

static void wayland_fake_global(wayland_fake_t* fake, uint32_t name, const char* interface) {
    const uint32_t len = strlen(interface) + 1;
    const uint32_t words = (len + 3) / 4;
    const uint32_t size = (2 + 1 + 1 + words + 1) * sizeof(uint32_t);
    uint32_t* event = &fake->events[fake->events_count];
    event[0] = WAYLAND_REGISTRY_ID;
    event[1] = size << 16; // wl_registry.global
    event[2] = name;
    event[3] = len;
    memset(&event[4], 0, words * sizeof(uint32_t));
    memcpy(&event[4], interface, len);
    event[4 + words] = 1;
    fake->events_count += size / sizeof(uint32_t);
}

static bool wayland_fake_send(wayland_fake_t* fake) {
    uint32_t* done = &fake->events[fake->events_count];
    done[0] = WAYLAND_CALLBACK_ID;
    done[1] = (3 * sizeof(uint32_t)) << 16; // wl_callback.done
    done[2] = 0;
    fake->events_count += 3;
    const size_t size = fake->events_count * sizeof(uint32_t);
    return write(fake->server, fake->events, size) == (ssize_t)size;
}

TEST(has_global) {
    wayland_fake_t fake;
    const bool ok = wayland_fake_init(&fake);
    if(ok) {
        wayland_fake_global(&fake, 1, "wl_compositor");
        wayland_fake_global(&fake, 2, "zxdg_decoration_manager_v1");
        wayland_fake_global(&fake, 3, "xdg_wm_base");
    }
    const bool sent = ok && wayland_fake_send(&fake);
    const bool found = sent && gui_wayland_has_global(fake.display, "zxdg_decoration_manager_v1");
    wayland_fake_free(&fake);
    CHECK(ok);
    CHECK(sent);
    CHECK(found);
}

TEST(missing_global) {
    wayland_fake_t fake;
    const bool ok = wayland_fake_init(&fake);
    if(ok) {
        wayland_fake_global(&fake, 1, "wl_compositor");
        // A prefix of the name isn't a match
        wayland_fake_global(&fake, 2, "zxdg_decoration_manager");
        wayland_fake_global(&fake, 3, "xdg_wm_base");
    }
    const bool sent = ok && wayland_fake_send(&fake);
    const bool found = sent && gui_wayland_has_global(fake.display, "zxdg_decoration_manager_v1");
    wayland_fake_free(&fake);
    CHECK(ok);
    CHECK(sent);
    CHECK(!found);
}

TEST(compositor_gone) {
    wayland_fake_t fake;
    const bool ok = wayland_fake_init(&fake);
    if(ok) {
        close(fake.server);
        fake.server = -1;
    }
    const bool found = ok && gui_wayland_has_global(fake.display, "wl_compositor");
    wayland_fake_free(&fake);
    CHECK(ok);
    CHECK(!found);
}

#endif
