#include "../_ui.h"

void gui_ui_game_playtime(gui_t* gui, game_t* game) {
    char playtime[32];
    game_playtime_format(app_game_playtime(gui->app, game), playtime, sizeof(playtime));

    ImGui_PushFont(gui->fonts.mono);
    ImGui_TextUnformatted(playtime[0] != '\0' ? playtime : "None");
    ImGui_PopFont();
}
