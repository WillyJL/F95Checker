#include "../_ui.h"

static void gui_ui_tag_cycle_highlight(gui_t* gui, game_tag_t tag) {
    tag_highlight_t* highlight = &gui->app->settings->tags_highlights[tag];
    *highlight = *highlight == TAG_HIGHLIGHT_CRITICAL ? TAG_HIGHLIGHT_NONE : *highlight + 1;
    app_setting_changed(gui->app, DB_SETTINGS_COLUMN_tags_highlights);
}

void gui_ui_tag(gui_t* gui, game_tag_t tag, bool quick_filter, bool change_highlight) {
    quick_filter = quick_filter && gui->app->settings->quick_filters;
    const bool interaction = quick_filter || change_highlight;
    tag_highlight_t highlight = TAG_HIGHLIGHT_NONE;
    if(gui->app->settings->highlight_tags) {
        highlight = gui->app->settings->tags_highlights[tag];
    }

    char text[64];
    snprintf(text, sizeof(text), "%s###tag_%d", game_tag[tag].name, tag);
    gui_ui_framed_text_begin(gui, tag_highlight[highlight].color, interaction);
    if(ImGui_SmallButton(text) && quick_filter) {
        // TODO: add tag filter
    }
    if(change_highlight && ImGui_IsItemClickedEx(ImGuiMouseButton_Right)) {
        gui_ui_tag_cycle_highlight(gui, tag);
    }
    gui_ui_framed_text_end(gui, interaction);
}

// Wraps by itself, the next item starts on a new line
static void gui_ui_tags_wrapped(
    gui_t* gui,
    bool (*shown)(game_tag_t tag, void* ctx),
    void* ctx,
    bool quick_filter,
    bool change_highlight) {
    const float32_t pad = 2.0f * gui->style->FramePadding.x + gui->style->ItemSpacing.x;
    const game_tag_t* tags;
    const size_t count = game_tags_sorted(&tags);
    bool first = true;
    for(size_t i = 0; i < count; i++) {
        if(!shown(tags[i], ctx)) continue;
        if(!first) {
            ImGui_SameLine();
            if(ImGui_GetContentRegionAvail().x <
               ImGui_CalcTextSize(game_tag[tags[i]].name).x + pad) {
                ImGui_NewLine();
            }
        }
        first = false;
        gui_ui_tag(gui, tags[i], quick_filter, change_highlight);
    }
}

static bool gui_ui_game_tags_shown(game_tag_t tag, void* ctx) {
    game_t* game = ctx;
    return m_bitset_get(game->tags, tag);
}

void gui_ui_game_tags(gui_t* gui, game_t* game) {
    gui_ui_tags_wrapped(gui, gui_ui_game_tags_shown, game, true, true);
}

// Python also matched the ids, which are the names with dashes for spaces. Here dashes match
// either and case is ignored.
bool gui_ui_tag_search_match(game_tag_t tag, const char* search) {
    const char* name = game_tag[tag].name;
    for(const char* start = name; *start != '\0'; start++) {
        size_t i = 0;
        for(; search[i] != '\0' && start[i] != '\0'; i++) {
            const char s = (char)tolower((unsigned char)search[i]);
            const char n = start[i];
            if(s == n || (s == '-' && n == ' ')) continue;
            break;
        }
        if(search[i] == '\0') return true;
    }
    return search[0] == '\0';
}

static bool gui_ui_tags_search_shown(game_tag_t tag, void* ctx) {
    return gui_ui_tag_search_match(tag, ctx);
}

void gui_ui_tags_search(gui_t* gui, const char* search, bool quick_filter, bool change_highlight) {
    gui_ui_tags_wrapped(
        gui,
        gui_ui_tags_search_shown,
        (void*)search,
        quick_filter,
        change_highlight);
}
