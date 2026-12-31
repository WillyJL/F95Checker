#include "settings.h"

#define PFX "Settings"

void settings_after_games_load(settings_t* settings, game_ptr_dict_ptr games) {
    for each(game_id_t*, id, game_id_array_t, settings->_manual_sort_list_temp) {
        game_ptr* game = game_ptr_dict_get(games, *id);
        if(game) {
            game_ptr_array_push_back(settings->manual_sort_list, *game);
        } else {
            PLAT_LOG_T(PFX, "Dropping unknown game %d from manual sort list", *id);
        }
    }
}

settings_t* settings_init() {
    settings_t* settings = calloc(1, sizeof(settings_t));

    m_string_init(settings->browser_custom_arguments);
    m_string_init(settings->browser_custom_executable);
    m_string_init(settings->datestamp_format);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        settings->default_exe_dir[os] = plat_path_init("");
        for(game_type_t type = 0; type < _GAME_TYPE_MAX; type++) {
            m_string_init(settings->default_launch_wrapper[os][type]);
        }
        settings->wine_prefixes_dir[os] = plat_path_init("");
        m_string_list_init(settings->wine_extra_runners_dirs[os]);
    }
    m_string_init(settings->github_token);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        settings->downloads_dir[os] = plat_path_init("");
    }
    game_ptr_array_init(settings->manual_sort_list);
    m_string_init(settings->proxy_host);
    m_string_init(settings->proxy_username);
    m_string_init(settings->proxy_password);
    m_string_init(settings->rpdl_password);
    m_string_init(settings->rpdl_token);
    m_string_init(settings->rpdl_username);
    m_string_init(settings->timestamp_format);
    game_id_array_init(settings->_manual_sort_list_temp);

    return settings;
}

void settings_free(settings_t* settings) {
    m_string_clear(settings->browser_custom_arguments);
    m_string_clear(settings->browser_custom_executable);
    m_string_clear(settings->datestamp_format);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        plat_path_free(settings->default_exe_dir[os]);
        for(game_type_t type = 0; type < _GAME_TYPE_MAX; type++) {
            m_string_clear(settings->default_launch_wrapper[os][type]);
        }
        plat_path_free(settings->wine_prefixes_dir[os]);
        m_string_list_clear(settings->wine_extra_runners_dirs[os]);
    }
    m_string_clear(settings->github_token);
    for(plat_os_t os = _PLAT_OS_MIN; os < _PLAT_OS_MAX; os++) {
        plat_path_free(settings->downloads_dir[os]);
    }
    game_ptr_array_clear(settings->manual_sort_list);
    m_string_clear(settings->proxy_host);
    m_string_clear(settings->proxy_username);
    m_string_clear(settings->proxy_password);
    m_string_clear(settings->rpdl_password);
    m_string_clear(settings->rpdl_token);
    m_string_clear(settings->rpdl_username);
    m_string_clear(settings->timestamp_format);
    game_id_array_clear(settings->_manual_sort_list_temp);

    free(settings);
}
