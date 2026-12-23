#include "_app.h"

#include "game/exe.h"

#define PFX "Autostart"

#if PLAT_OS == PLAT_OS_LINUX
#include <unistd.h>
#elif PLAT_OS == PLAT_OS_MACOS
#include <mach-o/dyld.h>
#endif

// Like Python's start_cmd, quoted like shlex.join(). AppImages run from a new mount each time, so
// they're started through the image itself.
static void app_autostart_cmd(m_string_ptr out) {
    m_string_reset(out);
    m_string_list_t args;
    m_string_list_init(args);
#if PLAT_OS == PLAT_OS_LINUX
    const char* appimage = getenv("APPIMAGE");
    char exe[4096];
    if(appimage != NULL && appimage[0] != '\0') {
        m_string_set_cstr(*m_string_list_push_back_new(args), appimage);
    } else {
        const ssize_t len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
        if(len > 0) {
            exe[len] = '\0';
            m_string_set_cstr(*m_string_list_push_back_new(args), exe);
        }
    }
#elif PLAT_OS == PLAT_OS_MACOS
    char exe[4096];
    uint32_t size = sizeof(exe);
    if(_NSGetExecutablePath(exe, &size) == 0) {
        m_string_set_cstr(*m_string_list_push_back_new(args), exe);
    }
#endif
    game_exe_join_args(args, out);
    m_string_list_clear(args);
}

static void app_autostart_content(const char* cmd, m_string_ptr out) {
#if PLAT_OS == PLAT_OS_MACOS
    m_string_set(
        out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n"
        "\t<key>KeepAlive</key>\n"
        "\t<false/>\n"
        "\t<key>Label</key>\n"
        "\t<string>io.github.willy-jl.f95checker</string>\n"
        "\t<key>ProgramArguments</key>\n"
        "\t<array>\n");
    m_string_list_t args;
    m_string_list_init(args);
    game_exe_split_args(cmd, args);
    for each(m_string_t*, arg, m_string_list_t, args) {
        m_string_cat_cstr(out, "\t\t<string>");
        for(const char* c = m_string_get_cstr(*arg); *c != '\0'; c++) {
            switch(*c) {
            case '&':
                m_string_cat_cstr(out, "&amp;");
                break;
            case '<':
                m_string_cat_cstr(out, "&lt;");
                break;
            case '>':
                m_string_cat_cstr(out, "&gt;");
                break;
            default:
                m_string_push_back(out, *c);
            }
        }
        m_string_cat_cstr(out, "</string>\n");
    }
    m_string_list_clear(args);
    m_string_cat_cstr(
        out,
        "\t</array>\n"
        "\t<key>RunAtLoad</key>\n"
        "\t<true/>\n"
        "</dict>\n"
        "</plist>\n");
#else
    // Like Python's configparser output
    m_string_printf(
        out,
        "[Desktop Entry]\n"
        "Name=F95Checker\n"
        "Comment=An update checker tool for (NSFW) games on the F95zone platform\n"
        "Type=Application\n"
        "Exec=%s\n"
        "\n",
        cmd);
#endif
}

// Python reads back only the command, here the whole entry has to match what would be written
static bool app_autostart_matches(app_t* app) {
    m_string_t content;
    m_string_init(content);
    m_string_t expected;
    m_string_init(expected);
    const bool read = plat_path_is_file(app->autostart_path) &&
                      plat_path_read_text(app->autostart_path, content);
    bool matches = false;
    if(read) {
#if PLAT_OS == PLAT_OS_LINUX
        // The Exec line of the Desktop Entry, other changes don't matter
        m_string_t exec;
        m_string_init_printf(exec, "\nExec=%s\n", m_string_get_cstr(app->autostart_cmd));
        matches = m_string_start_with_str_p(content, "[Desktop Entry]") &&
                  m_string_search(content, exec) != M_STRING_FAILURE;
        m_string_clear(exec);
#else
        app_autostart_content(m_string_get_cstr(app->autostart_cmd), expected);
        matches = m_string_equal_p(content, expected);
#endif
    }
    m_string_clear(expected);
    m_string_clear(content);
    return matches;
}

void app_autostart_init(app_t* app) {
    m_string_init(app->autostart_cmd);
    app_autostart_cmd(app->autostart_cmd);
    plat_path_t* path = app_home_dir();
#if PLAT_OS == PLAT_OS_MACOS
    plat_path_join(path, "Library/LaunchAgents/io.github.willy-jl.f95checker.plist");
#else
    plat_path_join(path, ".config/autostart/F95Checker.desktop");
#endif
    app->autostart_path = path;
    app->start_with_system = app_autostart_supported() && app_autostart_matches(app);
}

void app_autostart_free(app_t* app) {
    plat_path_free(app->autostart_path);
    m_string_clear(app->autostart_cmd);
}

bool app_autostart_supported() {
    // TODO: the registry Run key on Windows like Python
    return PLAT_OS != PLAT_OS_WINDOWS;
}

void app_autostart_reload(app_t* app) {
    app->start_with_system = app_autostart_supported() && app_autostart_matches(app);
}

bool app_start_with_system(app_t* app, bool enabled) {
    if(!app_autostart_supported()) return false;
    bool ok;
    if(enabled) {
        plat_path_t* dir = plat_path_dup(app->autostart_path);
        plat_path_parent(dir);
        plat_path_mkdir(dir, true);
        plat_path_free(dir);
        m_string_t content;
        m_string_init(content);
        app_autostart_content(m_string_get_cstr(app->autostart_cmd), content);
        ok = plat_path_write_text(app->autostart_path, content);
        m_string_clear(content);
    } else {
        ok = !plat_path_is_file(app->autostart_path) ||
             remove(plat_path_cstr(app->autostart_path)) == 0;
    }
    if(ok) {
        app->start_with_system = enabled;
        PLAT_LOG_I(PFX, "%s", enabled ? "Enabled" : "Disabled");
    } else {
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Start with system error",
            "Something went wrong changing the start with system setting:\n");
        m_string_cat_printf(msgbox->message, "%s", strerror(errno));
        app_msgbox_push(app, msgbox);
    }
    return ok;
}
