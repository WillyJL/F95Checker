#pragma once

#include <plat/plat.h>

// Whether the compositor behind the wl_display advertises a global with this interface name,
// false if libwayland-client can't be loaded or the roundtrip fails
bool gui_wayland_has_global(void* display, const char* interface);
