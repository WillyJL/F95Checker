#include "../_ui.h"

void gui_ui_games_add(
    gui_t* gui,
    f95zone_thread_match_array_ptr threads,
    bool force_summary,
    bool open_duplicate) {
    if(f95zone_thread_match_array_empty_p(threads)) return;
    // TODO: confirm adding many games with select_executable_after_add, once exes can be picked

    m_string_list_t added;
    m_string_list_init(added);
    m_string_list_t dupes;
    m_string_list_init(dupes);
    app_games_add_threads(gui->app, threads, added, dupes);

    const size_t added_count = m_string_list_size(added);
    const size_t dupes_count = m_string_list_size(dupes);
    if(open_duplicate && dupes_count == 1 && added_count == 0) {
        // TODO: open game info popup of the duplicate
    } else if(force_summary || dupes_count > 0 || added_count > 1) {
        gui_ui_msgbox_push(gui, app_games_added_msgbox(added, dupes), NULL, 0, NULL, NULL);
    }

    m_string_list_clear(added);
    m_string_list_clear(dupes);
}
