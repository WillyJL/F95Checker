#pragma once

#include <plat/plat.h>

// Desktop notifications through org.freedesktop.Notifications over D-Bus, with libdbus loaded at
// runtime so it's optional. Requests are sent from their own thread. Only the main thread can call
// these functions.
typedef struct notify_t notify_t;

// Called on the main thread with the key of the action, "default" when the notification itself
// is clicked
typedef void (*notify_callback_t)(void* ctx, const char* action);

typedef struct {
    const char* title;
    const char* body;
    // Path or icon theme name, can be NULL
    const char* icon;
    // Shown big, like Python's attachments, can be NULL
    const char* image_path;
    // Key and label pairs
    const char* const (*actions)[2];
    size_t actions_count;
    int32_t timeout_ms;
    notify_callback_t callback;
    // Must stay valid until notify_free()
    void* ctx;
} notify_params_t;

// NULL bus_address for the session bus. NULL if libdbus isn't available.
notify_t* notify_init(const char* bus_address);

void notify_send(notify_t* notify, const notify_params_t* params);

void notify_free(notify_t* notify);
