#define TEST_SUITE "settings"
#include "test.h"

#include "settings/settings.h"

TEST(manual_sort_list_resolve) {
    game_ptr_dict_t games;
    game_ptr_dict_init(games);
    game_t* a = game_init();
    a->id = 1;
    game_ptr_dict_set_at(games, a->id, a);
    game_t* b = game_init();
    b->id = 2;
    game_ptr_dict_set_at(games, b->id, b);

    settings_t* settings = settings_init();
    game_id_array_push_back(settings->_manual_sort_list_temp, 2);
    game_id_array_push_back(settings->_manual_sort_list_temp, 99);
    game_id_array_push_back(settings->_manual_sort_list_temp, 1);
    settings_after_games_load(settings, games);

    CHECK_INT(game_ptr_array_size(settings->manual_sort_list), 2);
    CHECK(*game_ptr_array_get(settings->manual_sort_list, 0) == b);
    CHECK(*game_ptr_array_get(settings->manual_sort_list, 1) == a);

    settings_free(settings);
    game_free(a);
    game_free(b);
    game_ptr_dict_clear(games);
}

TEST(color_parse) {
    ImColor4 color = {0};
    CHECK(settings_color_parse("#ff8000", &color));
    CHECK_FLOAT(color.x, 1.0f);
    CHECK_FLOAT(color.y, 128.0f / 255.0f);
    CHECK_FLOAT(color.z, 0.0f);
    CHECK_FLOAT(color.w, 1.0f);
    CHECK(settings_color_parse("#FFFFFF80", &color));
    CHECK_FLOAT(color.x, 1.0f);
    CHECK_FLOAT(color.w, 128.0f / 255.0f);

    // Left alone when invalid
    CHECK(!settings_color_parse("#fff", &color));
    CHECK(!settings_color_parse("ff8000", &color));
    CHECK(!settings_color_parse("#ff80zz", &color));
    CHECK(!settings_color_parse("", &color));
    CHECK_FLOAT(color.x, 1.0f);
}

TEST(style_defaults) {
    settings_t* settings = settings_init();
    settings->style_corner_radius = 0;
    settings->style_accent = (ImColor4){0};
    settings_style_defaults(settings);
    const int32_t corners = settings->style_corner_radius;
    const ImColor4 accent = settings->style_accent;
    const ImColor4 text_dim = settings->style_text_dim;
    settings_free(settings);
    CHECK_INT(corners, 6);
    CHECK_FLOAT(accent.x, 0xd4 / 255.0f);
    CHECK_FLOAT(accent.y, 0x20 / 255.0f);
    CHECK_FLOAT(accent.z, 0x2e / 255.0f);
    CHECK_FLOAT(text_dim.x, 0x80 / 255.0f);
}

TEST(style_load_toml) {
    settings_t* settings = settings_init();
    settings->style_text = (ImColor4){0};

    // Missing keys go back to the defaults, other keys and tables are ignored
    const bool valid = settings_style_load_toml(
        settings,
        "# My style\r\n"
        "corner_radius = 1_0 # comment\n"
        "\n"
        "accent = \"#00ff00\"\n"
        "bg='#0000ff80'\n"
        "unknown = [1, 2]\n"
        "[table]\n"
        "border = \"#ff0000\"\n");
    const int32_t corners = settings->style_corner_radius;
    const ImColor4 accent = settings->style_accent;
    const ImColor4 bg = settings->style_bg;
    const ImColor4 border = settings->style_border;
    const ImColor4 text = settings->style_text;

    // Invalid files change nothing
    const bool bad_color = settings_style_load_toml(settings, "accent = \"#00ff\"\n");
    const bool bad_type = settings_style_load_toml(settings, "corner_radius = \"6\"\n");
    const bool bad_line = settings_style_load_toml(settings, "accent\n");
    const bool duplicate = settings_style_load_toml(settings, "bg = \"#000000\"\nbg = \"#000000\"");
    const bool unclosed = settings_style_load_toml(settings, "accent = \"#00ff00\n");
    const int32_t corners_after = settings->style_corner_radius;
    const ImColor4 accent_after = settings->style_accent;

    settings_free(settings);
    CHECK(valid);
    CHECK_INT(corners, 10);
    CHECK_FLOAT(accent.x, 0.0f);
    CHECK_FLOAT(accent.y, 1.0f);
    CHECK_FLOAT(bg.z, 1.0f);
    CHECK_FLOAT(bg.w, 128.0f / 255.0f);
    CHECK_FLOAT(border.x, 0x45 / 255.0f);
    CHECK_FLOAT(text.x, 1.0f);
    CHECK(!bad_color);
    CHECK(!bad_type);
    CHECK(!bad_line);
    CHECK(!duplicate);
    CHECK(!unclosed);
    CHECK_INT(corners_after, 10);
    CHECK_FLOAT(accent_after.y, 1.0f);
}
