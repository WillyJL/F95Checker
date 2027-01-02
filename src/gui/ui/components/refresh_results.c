#include "../_ui.h"

#include "gui/notify.h"

#define GUI_UPDATES_ID         "updates"
#define GUI_API_ERRORS_ID      "api_errors"
#define GUI_MISSING_THREADS_ID "missing_threads"

// Grouped by category like Python. Python keeps the order they were checked in inside of each
// category, here they are by name.
static int gui_ui_updates_cmp(const void* a, const void* b) {
    const game_t* game_a = *(game_t* const*)a;
    const game_t* game_b = *(game_t* const*)b;
    const game_category_t category_a = game_type[game_a->type].category;
    const game_category_t category_b = game_type[game_b->type].category;
    if(category_a != category_b) return category_a < category_b ? -1 : 1;
    return SDL_strcasecmp(m_string_get_cstr(game_a->name), m_string_get_cstr(game_b->name));
}

void gui_ui_updates_sorted(gui_t* gui, game_ptr_array_ptr out) {
    game_ptr_array_reset(out);
    for each(const app_updates_itref_t*, update, app_updates_t, gui->app->refresh.updates) {
        game_ptr* game = game_ptr_dict_get(gui->app->games, update->key);
        if(game != NULL) {
            game_ptr_array_push_back(out, *game);
        }
    }
    if(game_ptr_array_size(out) > 1) {
        qsort(
            game_ptr_array_get(out, 0),
            game_ptr_array_size(out),
            sizeof(game_ptr),
            gui_ui_updates_cmp);
    }
}

// Old and new value with an arrow between them, wrapping like normal text
static void gui_ui_updates_change(const char* label, const char* old_value, const char* new_value) {
    if(old_value[0] == '\0') {
        old_value = "Unknown";
    }
    if(new_value[0] == '\0') {
        new_value = "Unknown";
    }
    if(strcmp(old_value, new_value) == 0) return;
    ImGui_Spacing();
    ImGui_TextDisabled("%s: ", label);
    ImGui_SameLine();
    // FIXME: recheck this behavior
    // HACK: wrap the whole line, but with the arrow dimmed. Draws it all dimmed, then over it in
    // the normal color with an em space in place of the arrow. It's the only whitespace that
    // wraps like a solid character, so the arrow keeps its space.
    const ImVec2 start = ImGui_GetCursorPos();
    ImGui_TextDisabled("%s  ->  %s", old_value, new_value);
    ImGui_SetCursorPos(start);
    ImGui_Text("%s  \u2003  %s", old_value, new_value);
}

static void gui_ui_updates_status(
    gui_t* gui,
    game_status_t old_status,
    game_status_t status,
    float32_t wrap) {
    UNUSED(gui);
    if(old_status == status) return;
    ImGui_Spacing();
    ImGui_TextDisabled("Status: ");
    ImGui_SameLine();
    ImGui_TextUnformatted(game_status[old_status].name);
    ImGui_SameLine();
    ImGui_TextColored(game_status[old_status].color, "%s", game_status[old_status].icon);
    ImGui_SameLine();
    const float32_t arrow_width = ImGui_CalcTextSize(" -> ").x + ImGui_GetStyle()->ItemSpacing.x;
    if(wrap - ImGui_GetCursorPosX() < arrow_width) {
        ImGui_Dummy((ImVec2){0.0f, 0.0f});
    }
    ImGui_TextDisabled(" -> ");
    ImGui_SameLine();
    ImGui_TextUnformatted(game_status[status].name);
    ImGui_SameLine();
    ImGui_TextColored(game_status[status].color, "%s", game_status[status].icon);
}

static void gui_ui_updates_image(gui_t* gui, game_t* game, ImVec2 pos, ImVec2 size) {
    ImGui_SetCursorPos(pos);
    gui_ui_game_image(
        gui,
        game,
        size,
        gui_ui_size(gui, gui->app->settings->style_corner_radius),
        ImDrawFlags_RoundCornersAll);
}

static void gui_ui_updates_game(
    gui_t* gui,
    game_t* game,
    const app_update_t* old,
    game_ptr_array_ptr sorted,
    float32_t image_x,
    float32_t image_width,
    float32_t wrap) {
    ImGui_PushIDInt(game->id);
    const float32_t image_y = ImGui_GetCursorPosY();
    ImGui_BeginGroup();

    ImGui_PushFont(gui->fonts.big);
    ImGui_TextUnformatted(m_string_get_cstr((*old)->name));
    ImGui_PopFont();

    ImGui_Spacing();
    ImGui_TextDisabled("Update date: ");
    ImGui_SameLine();
    m_string_t text;
    m_string_init(text);
    gui_ui_datestamp_format(gui, game->last_updated, "", text);
    ImGui_TextUnformatted(m_string_get_cstr(text));
    m_string_clear(text);

    if(!tab_list_empty_p(gui->app->tabs)) {
        ImGui_Spacing();
        gui_ui_game_tab(gui, game);
    }

    gui_ui_updates_change("Name", m_string_get_cstr((*old)->name), m_string_get_cstr(game->name));
    gui_ui_updates_change(
        "Version",
        m_string_get_cstr((*old)->version),
        m_string_get_cstr(game->version));
    gui_ui_updates_status(gui, (*old)->status, game->status, wrap);

    ImGui_Spacing();
    gui_ui_game_open_url_button(gui, game, mdi_open_in_new " Thread");
    ImGui_SameLine();
    gui_ui_game_copy_url_button(gui, game, mdi_content_copy " Link");
    ImGui_SameLine();
    if(ImGui_Button(mdi_information_outline " Info")) {
        gui_ui_game_info_open(gui, game, sorted);
    }

    ImGui_EndGroup();
    const float32_t height = ImGui_GetItemRectSize().y + gui->style->ItemSpacing.y;
    gui_ui_updates_image(gui, game, (ImVec2){image_x, image_y}, (ImVec2){image_width, height});
    ImGui_PopID();
}

static bool gui_ui_updates_content(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    const float32_t indent = gui_ui_size(gui, 222.0f);
    const float32_t image_width = indent - 3 * gui->style->ItemSpacing.x;
    const float32_t image_x = ImGui_GetCursorPosX();
    const float32_t wrap = image_x + 3 * indent;

    game_ptr_array_t sorted;
    game_ptr_array_init(sorted);
    gui_ui_updates_sorted(gui, sorted);

    ImGui_PushTextWrapPos(wrap);
    ImGui_IndentEx(indent);
    bool has_category = false;
    game_category_t category = 0;
    bool category_open = false;
    size_t i = 0;
    for each(game_ptr*, game, game_ptr_array_t, sorted) {
        const game_category_t game_category = game_type[(*game)->type].category;
        if(!has_category || category != game_category) {
            has_category = true;
            category = game_category;
            ImGui_PushFont(gui->fonts.big);
            ImGui_SetCursorPosX(image_x - gui_ui_size(gui, 8.0f));
            category_open = ImGui_TreeNodeEx(
                game_category_name[category],
                ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanFullWidth |
                    ImGuiTreeNodeFlags_DefaultOpen);
            ImGui_PopFont();
        }
        i++;
        if(!category_open) continue;
        const app_update_t* old = app_updates_cget(gui->app->refresh.updates, (*game)->id);
        gui_ui_updates_game(gui, *game, old, sorted, image_x, image_width, wrap);
        if(i != game_ptr_array_size(sorted)) {
            ImGui_TextUnformatted("\n");
        }
    }
    ImGui_UnindentEx(indent);
    ImGui_PopTextWrapPos();

    game_ptr_array_clear(sorted);
    return false;
}

static void gui_ui_updates_closed(gui_t* gui, void* ctx) {
    UNUSED(ctx);
    app_refresh_updates_clear(gui->app);
}

// The banner is the cover of the first game in the popup, Python picked the first one the refresh
// found which is in no particular order
static void gui_ui_updates_notify(gui_t* gui) {
    m_string_t body;
    m_string_init(body);
    gui_notify_updates_text(app_updates_size(gui->app->refresh.updates), body);
    plat_path_t* image = NULL;
    if(gui->app->settings->notifs_show_update_banner) {
        game_ptr_array_t sorted;
        game_ptr_array_init(sorted);
        gui_ui_updates_sorted(gui, sorted);
        const game_id_t id = (*game_ptr_array_front(sorted))->id;
        game_ptr_array_clear(sorted);
        const m_string_t* cover = images_covers_cget(gui->app->images_covers, id);
        // Notification servers can't show texture compressed caches
        if(cover != NULL && !images_is_cache(m_string_get_cstr(*cover)) &&
           !images_is_python_cache(m_string_get_cstr(*cover))) {
            image = images_cover_dir(gui->app->images_dir, id);
            plat_path_join(image, m_string_get_cstr(*cover));
        }
    }
    if(image != NULL) {
        gui_notify_with_banner(gui, "Updates", m_string_get_cstr(body), plat_path_cstr(image));
        plat_path_free(image);
    } else {
        gui_notify(gui, "Updates", m_string_get_cstr(body), NULL, NULL, NULL, 0, NULL, NULL);
    }
    m_string_clear(body);
}

static void gui_ui_updates_open(gui_t* gui) {
    static const gui_popup_button_t ok = {.text = mdi_check " Ok"};
    const size_t count = app_updates_size(gui->app->refresh.updates);
    m_string_t title;
    m_string_init_printf(title, "%zu update%s", count, count == 1 ? "" : "s");
    gui_ui_popup_push(
        gui,
        &(gui_popup_params_t){
            .title = m_string_get_cstr(title),
            .id = GUI_UPDATES_ID,
            .content = gui_ui_updates_content,
            .on_close = gui_ui_updates_closed,
            .buttons = &ok,
            .buttons_count = 1,
            .closable = true,
        });
    m_string_clear(title);
}

static void gui_ui_api_errors_open(gui_t* gui) {
    size_t count = 0;
    m_string_t more;
    m_string_init(more);
    for each(const app_api_errors_itref_t*, error, app_api_errors_t, gui->app->refresh.api_errors) {
        count += game_id_set_size(error->value);
        m_string_cat_printf(
            more,
            "%s%s:",
            m_string_empty_p(more) ? "" : "\n\n",
            m_string_get_cstr(error->key));
        game_id_set_it_t it;
        for(game_id_set_it(it, error->value); !game_id_set_end_p(it); game_id_set_next(it)) {
            const game_id_t* id = game_id_set_cref(it);
            game_ptr* game = game_ptr_dict_get(gui->app->games, *id);
            if(game == NULL) continue;
            m_string_cat_printf(more, "\n- %s", m_string_get_cstr((*game)->name));
        }
    }
    msgbox_t* msgbox = msgbox_init(MSGBOX_LEVEL_WARN, count == 1 ? "API error" : "API errors", "");
    m_string_printf(
        msgbox->message,
        "The F95Checker Cache API returned %s.\n"
        "\n"
        "The last data that the API had cached has been saved where possible.\n"
        "This is just a warning that the Cache API has had issues caching\n"
        "these threads, so the data you're seeing might be more out of date\n"
        "than usual.\n"
        "\n"
        "This is typically due to F95zone downtime or elevated traffic and\n"
        "usually resolves itself after a while.",
        count == 1 ? "an error" : "some errors");
    m_string_swap(msgbox->more, more);
    m_string_clear(more);
    gui_ui_msgbox_push_id(gui, GUI_API_ERRORS_ID, msgbox, NULL, 0, NULL, NULL);
}

// Games that still exist, the msgbox can stay open while they are removed
static size_t gui_ui_missing_threads_games(
    gui_t* gui,
    game_id_array_ptr ids,
    game_ptr_array_ptr out) {
    game_ptr_array_reset(out);
    for each(game_id_t*, id, game_id_array_t, ids) {
        game_ptr* game = game_ptr_dict_get(gui->app->games, *id);
        if(game != NULL) {
            game_ptr_array_push_back(out, *game);
        }
    }
    return game_ptr_array_size(out);
}

static void gui_ui_missing_threads_remove(gui_t* gui, void* ctx) {
    game_ptr_array_t games;
    game_ptr_array_init(games);
    const size_t count = gui_ui_missing_threads_games(gui, ctx, games);
    if(count > 0) {
        gui_ui_games_remove(gui, game_ptr_array_get(games, 0), count);
    }
    game_ptr_array_clear(games);
}

static void gui_ui_missing_threads_convert(gui_t* gui, void* ctx) {
    game_ptr_array_t games;
    game_ptr_array_init(games);
    gui_ui_missing_threads_games(gui, ctx, games);
    for each(game_ptr*, game, game_ptr_array_t, games) {
        app_game_make_custom(gui->app, *game);
    }
    game_ptr_array_clear(games);
}

static void gui_ui_missing_threads_archive(gui_t* gui, void* ctx) {
    game_ptr_array_t games;
    game_ptr_array_init(games);
    gui_ui_missing_threads_games(gui, ctx, games);
    for each(game_ptr*, game, game_ptr_array_t, games) {
        gui_ui_game_set_archived(gui, *game, true);
    }
    game_ptr_array_clear(games);
}

static void gui_ui_missing_threads_free(void* ctx) {
    game_id_array_clear(ctx);
    free(ctx);
}

static void gui_ui_missing_threads_open(gui_t* gui) {
    game_id_array_ptr ids = malloc(sizeof(game_id_array_t));
    game_id_array_init(ids);
    m_string_t names;
    m_string_init(names);
    game_id_set_it_t it;
    for(game_id_set_it(it, gui->app->refresh.missing_threads); !game_id_set_end_p(it);
        game_id_set_next(it)) {
        const game_id_t* id = game_id_set_cref(it);
        game_ptr* game = game_ptr_dict_get(gui->app->games, *id);
        if(game == NULL) continue;
        game_id_array_push_back(ids, *id);
        m_string_cat_printf(names, "- %s\n", m_string_get_cstr((*game)->name));
    }
    const bool one = game_id_array_size(ids) == 1;
    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_WARN,
        one ? "Thread not found" : "Threads not found",
        "");
    m_string_printf(
        msgbox->message,
        "The F95zone thread%s for %s could not be found:\n"
        "%s"
        "\n"
        "%s might have been privated, moved or deleted, maybe for breaking forum rules.\n"
        "\n"
        "You can remove %s from your library, convert %s to custom, or archive %s.\n"
        "Custom games are untied from F95zone and are not checked for updates, so you won't\n"
        "get this error anymore. You can later convert them back to F95zone games from their info\n"
        "popup. You can also find more details there.\n"
        "Archiving will mute this error, but it will come back if you unarchive later on.",
        one ? "" : "s",
        one ? "this game" : "these games",
        m_string_get_cstr(names),
        one ? "It" : "They",
        one ? "this game" : "these games",
        one ? "it" : "them",
        one ? "it" : "them");
    m_string_clear(names);
    const gui_popup_button_t buttons[] = {
        {.text = mdi_cancel " Do nothing"},
        {.text = mdi_trash_can_outline " Remove",
         .func = gui_ui_missing_threads_remove,
         .ctx = ids},
        {.text = mdi_puzzle_outline " Convert", .func = gui_ui_missing_threads_convert, .ctx = ids},
        {.text = mdi_archive_outline " Archive",
         .func = gui_ui_missing_threads_archive,
         .ctx = ids},
    };
    gui_ui_msgbox_push_id(
        gui,
        GUI_MISSING_THREADS_ID,
        msgbox,
        buttons,
        ARRAY_LEN(buttons),
        ids,
        gui_ui_missing_threads_free);
}

void gui_ui_refresh_results(gui_t* gui) {
    app_refresh_t* refresh = &gui->app->refresh;
    if(gui->ui_state.refresh_updates_generation != refresh->updates_generation) {
        gui->ui_state.refresh_updates_generation = refresh->updates_generation;
        gui_ui_popup_close(gui, GUI_UPDATES_ID);
        if(!app_updates_empty_p(refresh->updates)) {
            gui_ui_updates_open(gui);
            if(gui_notify_wanted(gui)) gui_ui_updates_notify(gui);
        }
    }
    if(gui->ui_state.refresh_results_generation == refresh->results_generation) return;
    gui->ui_state.refresh_results_generation = refresh->results_generation;

    // Only the latest of each, like Python
    gui_ui_popup_close(gui, GUI_API_ERRORS_ID);
    gui_ui_popup_close(gui, GUI_MISSING_THREADS_ID);
    if(!app_api_errors_empty_p(refresh->api_errors)) {
        gui_ui_api_errors_open(gui);
    }
    if(!game_id_set_empty_p(refresh->missing_threads)) {
        gui_ui_missing_threads_open(gui);
    }
}
