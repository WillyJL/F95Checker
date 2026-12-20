#include "browser.h"

#include <shlex/shlex.h>
#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/hash.h>

#define PFX "Browser"

static browser_hash_t browser_name_hash(const char* name) {
    // Why did I think this was a good idea 5 years ago?
    uint8_t md5[WC_MD5_DIGEST_SIZE];
    plat_assert(wc_Md5Hash((void*)name, strlen(name), md5) == 0);
    browser_hash_t hash = 0;
    for(size_t i = 0; i < 6; i++) {
        hash = (hash << 8) | md5[10 + i];
    }
    plat_assert(hash != BROWSER_HASH_INTEGRATED && hash != BROWSER_HASH_CUSTOM);
    return hash;
}

static void browser_finish_init(browser_ptr browser) {
    browser->hash = browser_name_hash(m_string_get_cstr(browser->name));

    if(m_string_list_empty_p(browser->args_private)) {
        m_string_list_set(browser->args_private, browser->args_regular);
        struct {
            const char* search;
            const char* arg;
        } private_args[] = {
            // Firefox based
            {"fox", "--private-window"},
            {"LibreWolf", "--private-window"},
            {"Zen", "--private-window"},
            {"Floorp", "--private-window"},
            // Chromium based
            {"Chrom", "--incognito"},
            {"Helium", "--incognito"},
            {"Brave", "--incognito"},
            // Opera
            {"Opera", "-private"},
            // Microslop
            {"Edge", "-inprivate"},
        };
        for(size_t i = 0; i < ARRAY_LEN(private_args); i++) {
            if(m_string_search(browser->name, private_args[i].search) != M_STRING_FAILURE) {
                m_string_set(
                    *m_string_list_push_back_new(browser->args_private),
                    private_args[i].arg);
                break;
            }
        }
    }
}

#if PLAT_OS == PLAT_OS_WINDOWS

#error Not implemented // FIXME: browsers on windows

#elif PLAT_OS == PLAT_OS_LINUX

#include <unistd.h>

// Like shutil.which(), a bare name is looked up in PATH
static bool browser_executable_exists(const char* executable) {
    if(strchr(executable, '/') != NULL) {
        return access(executable, X_OK) == 0;
    }
    const char* path_env = getenv("PATH");
    if(path_env == NULL) return false;

    bool found = false;
    char* path_dirs = strdup(path_env);
    char* save = NULL;
    for(char* dir = strtok_r(path_dirs, ":", &save); dir != NULL && !found;
        dir = strtok_r(NULL, ":", &save)) {
        plat_path_t* path = plat_path_init(dir);
        plat_path_join(path, executable);
        found = plat_path_is_file(path) && access(plat_path_cstr(path), X_OK) == 0;
        plat_path_free(path);
    }
    free(path_dirs);
    return found;
}

static void browser_parse_desktop_file(browser_list_ptr browsers, plat_path_t* desktop_file) {
    PLAT_LOG_T(PFX, "Parsing '%s'...", plat_path_cstr(desktop_file));

    m_string_list_t lines;
    m_string_list_init(lines);

    if(plat_path_read_lines(desktop_file, lines)) {
        browser_t browser;
        browser_init(browser);

        bool is_desktop_entry = false;
        bool is_private_action = false;
        for each(m_string_t*, line, m_string_list_t, lines) {
            if(m_string_start_with_str_p(*line, "[") && m_string_end_with_str_p(*line, "]")) {
                is_desktop_entry = m_string_equal_p(*line, "[Desktop Entry]");
                is_private_action = m_string_equal_p(*line, "[Desktop Action new-private-window]");
                continue;
            }
            if(is_desktop_entry && m_string_start_with_str_p(*line, "Name=")) {
                m_string_right(*line, strlen("Name="));
                m_string_set(browser->name, *line);
            }
            if(m_string_start_with_str_p(*line, "Exec=")) {
                m_string_list_ptr args = NULL;
                if(is_desktop_entry && m_string_list_empty_p(browser->args_regular)) {
                    args = browser->args_regular;
                } else if(is_private_action && m_string_list_empty_p(browser->args_private)) {
                    args = browser->args_private;
                }
                if(args == NULL) continue;
                m_string_right(*line, strlen("Exec="));
                shlex_split(m_string_get_cstr(*line), args);
                // Drop field codes like %u, removing moves the iterator to the next arg already
                m_string_list_it_t it;
                for(m_string_list_it(it, args); !m_string_list_end_p(it);) {
                    const m_string_t* arg = m_string_list_cref(it);
                    if(m_string_size(*arg) == 2 && m_string_get_char(*arg, 0) == '%') {
                        m_string_list_remove(args, it);
                    } else {
                        m_string_list_next(it);
                    }
                }
            }
        }

        if(!m_string_empty_p(browser->name) && !m_string_list_empty_p(browser->args_regular) &&
           browser_executable_exists(
               m_string_get_cstr(*m_string_list_front(browser->args_regular)))) {
            PLAT_LOG_T(PFX, "  Found '%s':", m_string_get_cstr(browser->name));
            for each(m_string_t*, arg, m_string_list_t, browser->args_regular) {
                PLAT_LOG_T(PFX, "    - %s", m_string_get_cstr(*arg));
            }
            if(!m_string_list_empty_p(browser->args_private)) {
                PLAT_LOG_T(PFX, "  Private:");
                for each(m_string_t*, arg, m_string_list_t, browser->args_private) {
                    PLAT_LOG_T(PFX, "    - %s", m_string_get_cstr(*arg));
                }
            }
            browser_finish_init(browser);
            // Same browser can be found in multiple data dirs
            bool is_duplicate = false;
            for each(browser_t*, other, browser_list_t, browsers) {
                if((*other)->hash == browser->hash) {
                    is_duplicate = true;
                    break;
                }
            }
            if(is_duplicate) {
                PLAT_LOG_T(PFX, "  Already found, skipping");
                browser_clear(browser);
            } else {
                browser_list_push_back_move(browsers, &browser);
            }
        } else {
            browser_clear(browser);
        }
    }

    m_string_list_clear(lines);
}

static void browser_discover_installed_xdg_data_dir(
    browser_list_ptr browsers,
    const char* xdg_data_dir) {
    if(xdg_data_dir[0] != '/') return;

    plat_path_t* app_dir = plat_path_init(xdg_data_dir);
    plat_path_join(app_dir, "applications");

    plat_path_t* apps_file = plat_path_dup(app_dir);
    plat_path_join(apps_file, "mimeinfo.cache");
    m_string_list_t lines;
    m_string_list_init(lines);

    PLAT_LOG_T(PFX, "Looking in '%s'...", plat_path_cstr(apps_file));

    if(plat_path_is_file(apps_file) && plat_path_read_lines(apps_file, lines)) {
        m_string_list_t apps;
        m_string_list_init(apps);

        for each(m_string_t*, line, m_string_list_t, lines) {
            // x-scheme-handler/https=app1.desktop;app2.desktop;
            if(!m_string_start_with_str_p(*line, "x-scheme-handler/http=") &&
               !m_string_start_with_str_p(*line, "x-scheme-handler/https=")) {
                continue;
            }
            m_string_right(*line, m_string_search_char(*line, '=') + 1);

            m_string_t app;
            m_string_init(app);
            while(!m_string_empty_p(*line)) {
                size_t separator = m_string_search_char(*line, ';');
                if(separator != M_STRING_FAILURE) {
                    m_string_set_n(app, *line, 0, separator);
                    m_string_right(*line, separator + 1);
                } else {
                    m_string_set(app, *line);
                    m_string_reset(*line);
                }
                if(!m_string_empty_p(app)) {
                    bool is_duplicate = false;
                    for each(m_string_t*, found_app, m_string_list_t, apps) {
                        if(!m_string_equal_p(app, *found_app)) continue;
                        is_duplicate = true;
                        break;
                    }
                    if(!is_duplicate) {
                        m_string_list_push_back(apps, app);
                    }
                }
            }
            m_string_clear(app);
        }

        for each(m_string_t*, app, m_string_list_t, apps) {
            plat_path_t* app_file = plat_path_dup(app_dir);
            plat_path_join(app_file, m_string_get_cstr(*app));
            browser_parse_desktop_file(browsers, app_file);
            plat_path_free(app_file);
        }

        m_string_list_clear(apps);
    }

    m_string_list_clear(lines);
    plat_path_free(apps_file);

    plat_path_free(app_dir);
}

static void browser_discover_installed_xdg(browser_list_ptr browsers) {
    PLAT_LOG_T(PFX, "Scanning XDG_DATA_DIRS for browsers...");

    m_string_t xdg_data_dirs;
    m_string_init(xdg_data_dirs);
    const char* xdg_data_dirs_env = getenv("XDG_DATA_DIRS");
    if(xdg_data_dirs_env != NULL) {
        m_string_set(xdg_data_dirs, xdg_data_dirs_env);
    } else {
        PLAT_LOG_W(PFX, "XDG_DATA_DIRS not set?");
        m_string_set(xdg_data_dirs, "/usr/share/");
    }

    m_string_t xdg_data_dir;
    m_string_init(xdg_data_dir);
    while(true) {
        size_t separator = m_string_search_char(xdg_data_dirs, ':');
        if(separator == M_STRING_FAILURE) {
            browser_discover_installed_xdg_data_dir(browsers, m_string_get_cstr(xdg_data_dirs));
            break;
        }

        m_string_set_n(xdg_data_dir, xdg_data_dirs, 0, separator);
        browser_discover_installed_xdg_data_dir(browsers, m_string_get_cstr(xdg_data_dir));
        m_string_right(xdg_data_dirs, separator + 1);
    }
    m_string_clear(xdg_data_dir);

    m_string_clear(xdg_data_dirs);
}

#elif PLAT_OS == PLAT_OS_MACOS

#error Not implemented // FIXME: browsers on macos

#endif

void browser_discover_installed(browser_list_ptr browsers) {
    browser_t browser;
    browser_init(browser);

    m_string_set(browser->name, "Integrated");
    browser->hash = BROWSER_HASH_INTEGRATED;
    browser_list_push_back(browsers, browser);

    m_string_set(browser->name, "Custom");
    browser->hash = BROWSER_HASH_CUSTOM;
    browser_list_push_back(browsers, browser);

    browser_clear(browser);

#if PLAT_OS == PLAT_OS_WINDOWS
#error Not implemented // FIXME: browsers on windows
#elif PLAT_OS == PLAT_OS_LINUX
    browser_discover_installed_xdg(browsers);
#elif PLAT_OS == PLAT_OS_MACOS
#error Not implemented // FIXME: browsers on macos
#endif

    PLAT_LOG_D(PFX, "Found %zu browsers", browser_list_size(browsers));
}
