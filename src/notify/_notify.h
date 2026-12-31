#pragma once

#include "notify.h"

// The parts of libdbus' public ABI used here, its headers aren't needed to build

typedef uint32_t dbus_bool_t;
typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;

typedef struct {
    const char* name;
    const char* message;
    unsigned int dummy1 : 1;
    unsigned int dummy2 : 1;
    unsigned int dummy3 : 1;
    unsigned int dummy4 : 1;
    unsigned int dummy5 : 1;
    void* padding1;
} DBusError;

typedef struct {
    void* dummy1;
    void* dummy2;
    uint32_t dummy3;
    int dummy4;
    int dummy5;
    int dummy6;
    int dummy7;
    int dummy8;
    int dummy9;
    int dummy10;
    int dummy11;
    int pad1;
    void* pad2;
    void* pad3;
} DBusMessageIter;

#define DBUS_BUS_SESSION 0

#define DBUS_TYPE_ARRAY      ((int)'a')
#define DBUS_TYPE_BYTE       ((int)'y')
#define DBUS_TYPE_DICT_ENTRY ((int)'e')
#define DBUS_TYPE_INT32      ((int)'i')
#define DBUS_TYPE_STRING     ((int)'s')
#define DBUS_TYPE_UINT32     ((int)'u')
#define DBUS_TYPE_VARIANT    ((int)'v')

#define DBUS_NAME_FLAG_DO_NOT_QUEUE 4

#define NOTIFY_DBUS_NAME      "org.freedesktop.Notifications"
#define NOTIFY_DBUS_PATH      "/org/freedesktop/Notifications"
#define NOTIFY_DBUS_INTERFACE "org.freedesktop.Notifications"

// clang-format off
#define NOTIFY_DBUS_FUNCTIONS(X) \
    X(dbus_threads_init_default, dbus_bool_t, (void)) \
    X(dbus_error_init, void, (DBusError*)) \
    X(dbus_error_free, void, (DBusError*)) \
    X(dbus_error_is_set, dbus_bool_t, (const DBusError*)) \
    X(dbus_bus_get_private, DBusConnection*, (int, DBusError*)) \
    X(dbus_connection_open_private, DBusConnection*, (const char*, DBusError*)) \
    X(dbus_bus_register, dbus_bool_t, (DBusConnection*, DBusError*)) \
    X(dbus_bus_add_match, void, (DBusConnection*, const char*, DBusError*)) \
    X(dbus_bus_request_name, int, (DBusConnection*, const char*, unsigned int, DBusError*)) \
    X(dbus_connection_set_exit_on_disconnect, void, (DBusConnection*, dbus_bool_t)) \
    X(dbus_connection_get_is_connected, dbus_bool_t, (DBusConnection*)) \
    X(dbus_connection_close, void, (DBusConnection*)) \
    X(dbus_connection_unref, void, (DBusConnection*)) \
    X(dbus_connection_flush, void, (DBusConnection*)) \
    X(dbus_connection_read_write, dbus_bool_t, (DBusConnection*, int)) \
    X(dbus_connection_pop_message, DBusMessage*, (DBusConnection*)) \
    X(dbus_connection_send, dbus_bool_t, (DBusConnection*, DBusMessage*, uint32_t*)) \
    X(dbus_connection_send_with_reply_and_block, DBusMessage*, (DBusConnection*, DBusMessage*, int, DBusError*)) \
    X(dbus_message_new_method_call, DBusMessage*, (const char*, const char*, const char*, const char*)) \
    X(dbus_message_new_method_return, DBusMessage*, (DBusMessage*)) \
    X(dbus_message_new_signal, DBusMessage*, (const char*, const char*, const char*)) \
    X(dbus_message_unref, void, (DBusMessage*)) \
    X(dbus_message_is_signal, dbus_bool_t, (DBusMessage*, const char*, const char*)) \
    X(dbus_message_is_method_call, dbus_bool_t, (DBusMessage*, const char*, const char*)) \
    X(dbus_message_iter_init, dbus_bool_t, (DBusMessage*, DBusMessageIter*)) \
    X(dbus_message_iter_init_append, void, (DBusMessage*, DBusMessageIter*)) \
    X(dbus_message_iter_append_basic, dbus_bool_t, (DBusMessageIter*, int, const void*)) \
    X(dbus_message_iter_open_container, dbus_bool_t, (DBusMessageIter*, int, const char*, DBusMessageIter*)) \
    X(dbus_message_iter_close_container, dbus_bool_t, (DBusMessageIter*, DBusMessageIter*)) \
    X(dbus_message_iter_get_arg_type, int, (DBusMessageIter*)) \
    X(dbus_message_iter_get_basic, void, (DBusMessageIter*, void*)) \
    X(dbus_message_iter_next, dbus_bool_t, (DBusMessageIter*)) \
    X(dbus_message_iter_recurse, void, (DBusMessageIter*, DBusMessageIter*))
// clang-format on

typedef struct {
#define NOTIFY_DBUS_MEMBER(name, ret, args) ret(*name) args;
    NOTIFY_DBUS_FUNCTIONS(NOTIFY_DBUS_MEMBER)
#undef NOTIFY_DBUS_MEMBER
} notify_dbus_t;

// Loaded once and kept, NULL if libdbus isn't available
const notify_dbus_t* notify_dbus();
