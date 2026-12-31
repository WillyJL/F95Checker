#define TEST_SUITE "widgets"
#include "gui_env.h"

// Whether anything drawn since vtx_start has this color
static bool widgets_drew_color(int32_t vtx_start, ImColor4 color) {
    const ImU32 col = ImGui_GetColorU32ImVec4(color);
    const ImVector_ImDrawVert* vtx = &ImGui_GetWindowDrawList()->VtxBuffer;
    for(int32_t i = vtx_start; i < vtx->Size; i++) {
        if(vtx->Data[i].col == col) return true;
    }
    return false;
}

TEST(checkbox_colors) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    const ImColor4 accent = env.app->settings->style_accent;
    const ImColor4 bg = env.app->settings->style_bg;

    ImGui_NewFrame();
    // New windows start without a size, so anything past the first item would be clipped
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env.gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    bool checked = true;

    // Checked is filled with the accent and the mark cut out of it with the background
    int32_t vtx_start = ImGui_GetWindowDrawList()->VtxBuffer.Size;
    gui_ui_checkbox(&env.gui, "###patched", &checked);
    const bool patched_frame = widgets_drew_color(vtx_start, accent);
    const bool patched_mark = widgets_drew_color(vtx_start, bg);

    // Plain checkboxes are left with the background and an accent mark
    vtx_start = ImGui_GetWindowDrawList()->VtxBuffer.Size;
    ImGui_Checkbox("###plain", &checked);
    const bool plain_frame = widgets_drew_color(vtx_start, bg);
    const bool plain_mark = widgets_drew_color(vtx_start, accent);

    ImGui_End();
    ImGui_EndFrame();
    gui_env_free(&env);

    CHECK(patched_frame);
    CHECK(patched_mark);
    CHECK(plain_frame);
    CHECK(plain_mark);
}

typedef struct {
    gui_env_t env;
    float32_t value;
    bool done;
    ImVec2 pos;
    float32_t star_width;
} rating_env_t;

static void rating_draw(gui_env_t* env) {
    rating_env_t* r = env->ctx;
    r->pos = ImGui_GetCursorScreenPos();
    r->star_width = ImGui_CalcTextSize(mdi_star).x;
    r->done = gui_ui_rating(&env->gui, "###rating", &r->value) || r->done;
}

// Somewhere in a star, 0.25 is its left half and 0.75 its right half
static void rating_click(rating_env_t* r, float32_t stars) {
    gui_env_frame(&r->env);
    ImGuiIO_AddMousePosEvent(r->env.gui.io, r->pos.x + stars * r->star_width, r->pos.y + 2.0f);
    gui_env_frame(&r->env);
    ImGuiIO_AddMouseButtonEvent(r->env.gui.io, 0, true);
    gui_env_frame(&r->env);
    ImGuiIO_AddMouseButtonEvent(r->env.gui.io, 0, false);
    gui_env_frame(&r->env);
}

TEST(rating_click) {
    rating_env_t r = {};
    gui_env_init(&r.env, rating_draw);
    r.env.ctx = &r;

    rating_click(&r, 2.75f);
    const float32_t full = r.value;
    const bool full_done = r.done;
    rating_click(&r, 1.25f);
    const float32_t half = r.value;
    // Clicking the current rating resets it
    rating_click(&r, 1.25f);
    const float32_t reset = r.value;

    // Negative sets from nothing
    r.value = -1.0f;
    rating_click(&r, 4.75f);
    const float32_t from_negative = r.value;

    gui_env_free(&r.env);
    CHECK_FLOAT(full, 3.0f);
    CHECK(full_done);
    CHECK_FLOAT(half, 1.5f);
    CHECK_FLOAT(reset, 0.0f);
    CHECK_FLOAT(from_negative, 5.0f);
}

typedef struct {
    gui_env_t env;
    m_string_t text;
    ImGuiInputTextFlags flags;
    ImVec2 min;
    ImVec2 max;
    int32_t returned;
    int32_t edited;
} clear_env_t;

static void clear_draw(gui_env_t* env) {
    clear_env_t* c = env->ctx;
    c->returned += gui_ui_input_text_ex(&env->gui, "###clear", NULL, c->text, c->flags, true);
    // Still the input, as if typed in
    c->edited += ImGui_IsItemEdited();
    c->min = ImGui_GetItemRectMin();
    c->max = ImGui_GetItemRectMax();
}

static void clear_click(clear_env_t* c, float32_t x) {
    ImGuiIO_AddMousePosEvent(c->env.gui.io, x, (c->min.y + c->max.y) / 2);
    gui_env_frame(&c->env);
    ImGuiIO_AddMouseButtonEvent(c->env.gui.io, 0, true);
    gui_env_frame(&c->env);
    ImGuiIO_AddMouseButtonEvent(c->env.gui.io, 0, false);
    gui_env_frames(&c->env, 2);
}

TEST(input_text_clear) {
    clear_env_t c = {.flags = ImGuiInputTextFlags_None};
    m_string_init_set(c.text, "abc");
    gui_env_init(&c.env, clear_draw);
    c.env.ctx = &c;
    gui_env_frame(&c.env);

    // Inside the text it's only typing
    clear_click(&c, c.min.x + 4.0f);
    const bool kept = m_string_equal_cstr_p(c.text, "abc");
    const bool typing = ImGui_IsAnyItemActive();
    // Also while typing in it
    ImGuiIO_AddInputCharactersUTF8(c.env.gui.io, "d");
    gui_env_frames(&c.env, 2);
    const bool typed = m_string_equal_cstr_p(c.text, "dabc") ||
                       m_string_equal_cstr_p(c.text, "abcd");
    c.returned = c.edited = 0;

    clear_click(&c, c.max.x - 4.0f);
    const bool cleared = m_string_empty_p(c.text);
    const int32_t returned = c.returned;
    const int32_t edited = c.edited;

    // Enter returning true is left for entering
    c.flags = ImGuiInputTextFlags_EnterReturnsTrue;
    c.returned = c.edited = 0;
    m_string_set(c.text, "abc");
    gui_env_frame(&c.env);
    clear_click(&c, c.max.x - 4.0f);
    const bool cleared_enter = m_string_empty_p(c.text);
    const int32_t returned_enter = c.returned;
    const int32_t edited_enter = c.edited;

    gui_env_free(&c.env);
    m_string_clear(c.text);
    CHECK(kept);
    CHECK(typing);
    CHECK(typed);
    CHECK(cleared);
    CHECK_INT(returned, 1);
    CHECK_INT(edited, 1);
    CHECK(cleared_enter);
    CHECK_INT(returned_enter, 0);
    CHECK_INT(edited_enter, 1);
}

// Turns smoothly with an arc that grows and shrinks without ever jumping, also between cycles
TEST(spinner_arc) {
    const float32_t tau = 6.2831853f;
    float32_t prev_start;
    float32_t prev_end;
    gui_ui_spinner_arc(0.0, &prev_start, &prev_end);
    float32_t min_length = tau;
    float32_t max_length = 0.0f;
    float32_t max_step = 0.0f;
    for(int32_t frame = 1; frame <= 60 * 10; frame++) {
        float32_t start;
        float32_t end;
        gui_ui_spinner_arc(frame / 60.0, &start, &end);
        min_length = MIN(min_length, end - start);
        max_length = MAX(max_length, end - start);
        // Wrapping a whole turn draws the same
        float32_t start_step = fmodf(fabsf(start - prev_start), tau);
        float32_t end_step = fmodf(fabsf(end - prev_end), tau);
        start_step = MIN(start_step, tau - start_step);
        end_step = MIN(end_step, tau - end_step);
        max_step = MAX(max_step, MAX(start_step, end_step));
        prev_start = start;
        prev_end = end;
    }
    CHECK(min_length > 0.0f);
    CHECK(min_length < tau * 0.05f);
    CHECK(max_length > tau * 0.7f);
    CHECK(max_length < tau);
    // Turning while the head runs ahead at its fastest, a jump between cycles would be most of a turn
    CHECK(max_step < tau * 0.06f);
}

static void spinner_draw(gui_env_t* env) {
    gui_ui_spinner(&env->gui, (ImVec2){100.0f, 100.0f}, 10.0f, IM_COL32(255, 0, 0, 255));
}

// Strokes a ring of the given thickness around the center, not a hairline or nothing
TEST(spinner_draw) {
    gui_env_t env;
    gui_env_init(&env, spinner_draw);
    gui_env_frame(&env);
    const ImDrawList* draw_list = ImGui_FindWindowByName("main")->DrawList;
    int32_t vertices = 0;
    float32_t min_distance = 100.0f;
    float32_t max_distance = 0.0f;
    for(int32_t i = 0; i < draw_list->VtxBuffer.Size; i++) {
        const ImDrawVert* vertex = &draw_list->VtxBuffer.Data[i];
        if((vertex->col & ~IM_COL32_A_MASK) != IM_COL32(255, 0, 0, 0)) continue;
        vertices++;
        const float32_t distance = hypotf(vertex->pos.x - 100.0f, vertex->pos.y - 100.0f);
        min_distance = MIN(min_distance, distance);
        max_distance = MAX(max_distance, distance);
    }
    gui_env_free(&env);
    CHECK(vertices > 0);
    CHECK(min_distance > 5.0f);
    CHECK(max_distance < 11.0f);
    CHECK(max_distance - min_distance > 2.0f);
}

TEST(set_finished_installed_events) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    game_t* game = app_game_create(env.app, 1);
    m_string_set(game->version, "1.0");
    game->updated = true;

    // Only actual changes add events, setting many at once can hit games that already were
    gui_ui_game_set_finished(&env.gui, game, true);
    gui_ui_game_set_finished(&env.gui, game, true);
    app_game_set_installed(env.gui.app, game, true);
    app_game_set_installed(env.gui.app, game, true);
    gui_ui_game_set_finished(&env.gui, game, false);
    app_game_set_installed(env.gui.app, game, false);
    const size_t events = game_timeline_event_list_size(game->timeline_events);
    const bool updated = game->updated;
    const bool empty = m_string_empty_p(game->finished) && m_string_empty_p(game->installed);

    gui_env_free(&env);
    CHECK_INT(events, 2);
    CHECK(!updated);
    CHECK(empty);
}

TEST(recheck) {
    // Closed port, the request is cancelled when the app is freed
    setenv("F95INDEXER_URL", "http://127.0.0.1:1", true);
    gui_env_t env;
    gui_env_init(&env, NULL);
    game_t* games[] = {app_game_create(env.app, 1), app_game_create(env.app, 2)};
    app_game_make_custom(env.app, games[1]);

    // None picked doesn't fall back to the whole library
    gui_ui_games_recheck(&env.gui, games, 0);
    const bool none = !env.app->refresh.active;
    gui_ui_games_recheck(&env.gui, games, ARRAY_LEN(games));
    const bool started = env.app->refresh.active && env.app->refresh.full &&
                         env.app->refresh.total == 1;
    // Already running
    gui_ui_games_recheck(&env.gui, games, 1);
    const size_t events = game_timeline_event_list_size(games[0]->timeline_events);
    const game_timeline_event_type_t
        type = (*game_timeline_event_list_back(games[0]->timeline_events))->type;
    const size_t custom_events = game_timeline_event_list_size(games[1]->timeline_events);

    gui_env_free(&env);
    unsetenv("F95INDEXER_URL");
    CHECK(none);
    CHECK(started);
    CHECK_INT(events, 1);
    CHECK_INT(type, GAME_TIMELINE_EVENT_RECHECK_USER_REQ);
    CHECK_INT(custom_events, 0);
}

typedef struct {
    gui_env_t env;
    ImVec2 center;
} tag_env_t;

static void tag_draw(gui_env_t* env) {
    tag_env_t* t = env->ctx;
    gui_ui_tag(&env->gui, GAME_TAG_2DCG, false, true);
    const ImVec2 min = ImGui_GetItemRectMin();
    const ImVec2 max = ImGui_GetItemRectMax();
    t->center = (ImVec2){(min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f};
}

static void tag_right_click(tag_env_t* t) {
    gui_env_frame(&t->env);
    ImGuiIO_AddMousePosEvent(t->env.gui.io, t->center.x, t->center.y);
    gui_env_frame(&t->env);
    ImGuiIO_AddMouseButtonEvent(t->env.gui.io, ImGuiMouseButton_Right, true);
    gui_env_frame(&t->env);
    ImGuiIO_AddMouseButtonEvent(t->env.gui.io, ImGuiMouseButton_Right, false);
    gui_env_frame(&t->env);
}

// Right click goes through every highlight and back to none
TEST(tag_highlight_cycle) {
    tag_env_t t = {};
    gui_env_init(&t.env, tag_draw);
    t.env.ctx = &t;
    tag_highlight_t* highlight = &t.env.app->settings->tags_highlights[GAME_TAG_2DCG];

    tag_highlight_t seen[4];
    for(size_t i = 0; i < ARRAY_LEN(seen); i++) {
        tag_right_click(&t);
        seen[i] = *highlight;
    }
    const tag_highlight_t other = t.env.app->settings->tags_highlights[GAME_TAG_3DCG];

    gui_env_free(&t.env);
    CHECK_INT(seen[0], TAG_HIGHLIGHT_POSITIVE);
    CHECK_INT(seen[1], TAG_HIGHLIGHT_NEGATIVE);
    CHECK_INT(seen[2], TAG_HIGHLIGHT_CRITICAL);
    CHECK_INT(seen[3], TAG_HIGHLIGHT_NONE);
    CHECK_INT(other, TAG_HIGHLIGHT_NONE);
}

TEST(tag_search_match) {
    CHECK(gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, ""));
    CHECK(gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, "anal sex"));
    CHECK(gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, "anal-sex"));
    CHECK(gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, "L S"));
    CHECK(gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, "sex"));
    CHECK(!gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, "sexy"));
    CHECK(!gui_ui_tag_search_match(GAME_TAG_ANAL_SEX, "anal_sex"));
}

TEST(tab_name) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    m_string_t name;
    m_string_init(name);

    gui_ui_tab_name(&env.gui, NULL, name);
    const bool is_default = strstr(m_string_get_cstr(name), "Default") != NULL;
    env.app->settings->default_tab_is_new = true;
    gui_ui_tab_name(&env.gui, NULL, name);
    const bool is_new = strstr(m_string_get_cstr(name), "New") != NULL;
    tab_ptr tab = app_tab_create(env.app);
    gui_ui_tab_name(&env.gui, tab, name);
    const bool unnamed = strstr(m_string_get_cstr(name), TAB_DEF_NAME) != NULL;
    m_string_set(tab->name, "Mine");
    gui_ui_tab_name(&env.gui, tab, name);
    const bool named = strstr(m_string_get_cstr(name), "Mine") != NULL;

    m_string_clear(name);
    gui_env_free(&env);
    CHECK(is_default);
    CHECK(is_new);
    CHECK(unnamed);
    CHECK(named);
}

TEST(icon_picker_match) {
    const mdi_name_t heart = {"heart-box", mdi_heart_box};
    CHECK(gui_ui_icon_picker_match(&heart, ""));
    CHECK(gui_ui_icon_picker_match(&heart, "heart"));
    CHECK(gui_ui_icon_picker_match(&heart, "Box"));
    CHECK(gui_ui_icon_picker_match(&heart, mdi_heart_box));
    CHECK(!gui_ui_icon_picker_match(&heart, "hearts"));
    CHECK(!gui_ui_icon_picker_match(&heart, mdi_heart));
}

// Top of anything drawn since vtx_start with this color, FLT_MAX if nothing
static float32_t widgets_color_top(int32_t vtx_start, ImColor4 color) {
    const ImU32 col = ImGui_GetColorU32ImVec4(color);
    const ImVector_ImDrawVert* vtx = &ImGui_GetWindowDrawList()->VtxBuffer;
    float32_t top = FLT_MAX;
    for(int32_t i = vtx_start; i < vtx->Size; i++) {
        if(vtx->Data[i].col == col) top = MIN(top, vtx->Data[i].pos.y);
    }
    return top;
}

// Small labels are centered on the text before them, all of them and not only the first
TEST(small_labels_aligned) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    game_t* game = app_game_create(env.app, 1);
    const ImColor4 colors[] = {
        {1.0f, 0.0f, 0.0f, 1.0f},
        {0.0f, 1.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f, 1.0f},
    };
    for(size_t i = 0; i < ARRAY_LEN(colors); i++) {
        label_ptr label = app_label_create(env.app);
        m_string_printf(label->name, "Label %zu", i);
        label->color = colors[i];
        app_game_label_add(env.app, game, label);
    }

    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env.gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    // Bigger text than the labels, like the game names they follow
    ImGui_PushFontFloat(env.gui.fonts.base, 30.0f);
    ImGui_TextUnformatted("Name");
    ImGui_SameLine();
    const int32_t vtx_start = ImGui_GetWindowDrawList()->VtxBuffer.Size;
    gui_ui_game_labels(&env.gui, game, false, true, true);
    float32_t tops[ARRAY_LEN(colors)];
    for(size_t i = 0; i < ARRAY_LEN(colors); i++) {
        tops[i] = widgets_color_top(vtx_start, colors[i]);
    }
    ImGui_PopFont();
    ImGui_End();
    ImGui_Render();
    gui_env_free(&env);

    CHECK(tops[0] < FLT_MAX);
    CHECK_FLOAT(tops[1], tops[0]);
    CHECK_FLOAT(tops[2], tops[0]);
}

// Stars follow the text baseline of the line, like the frame padding aligned ones in list rows
TEST(rating_baseline) {
    gui_env_t env;
    gui_env_init(&env, NULL);
    const ImColor4 before = {1.0f, 0.0f, 0.0f, 1.0f};
    const ImColor4 accent = env.gui.style->Colors[ImGuiCol_ButtonHovered];
    float32_t value = 5.0f;

    ImGui_NewFrame();
    ImGui_SetNextWindowPos((ImVec2){0.0f, 0.0f}, ImGuiCond_Always);
    ImGui_SetNextWindowSize(env.gui.io->DisplaySize, ImGuiCond_Always);
    ImGui_Begin("main", NULL, ImGuiWindowFlags_NoTitleBar);
    ImGui_AlignTextToFramePadding();
    const int32_t vtx_start = ImGui_GetWindowDrawList()->VtxBuffer.Size;
    ImGui_TextColored(before, "%s", mdi_star);
    ImGui_SameLine();
    gui_ui_rating(&env.gui, "###rating", &value);
    const float32_t before_top = widgets_color_top(vtx_start, before);
    const float32_t stars_top = widgets_color_top(vtx_start, accent);
    ImGui_End();
    ImGui_Render();
    gui_env_free(&env);

    CHECK(before_top < FLT_MAX);
    CHECK_FLOAT(stars_top, before_top);
}

// Rounded, but 100% only once it's really done
TEST(percent) {
    CHECK_INT(gui_ui_percent(0, 0), 0);
    CHECK_INT(gui_ui_percent(0, 200), 0);
    CHECK_INT(gui_ui_percent(101, 200), 51);
    CHECK_INT(gui_ui_percent(1999, 2000), 99);
    CHECK_INT(gui_ui_percent(2000, 2000), 100);
    CHECK_INT(gui_ui_percent(2001, 2000), 100);
}
