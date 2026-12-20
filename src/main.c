#include "app/f95checker.h"
#include "gui/gui.h"

int main(int argc, char** argv) {
    UNUSED(argc);
    UNUSED(argv);
    f95checker_t f95checker = {};

    plat_init();

    if(!app_init(&f95checker)) {
        return 1;
    }

    f95checker.gui = gui_init(&f95checker);
    if(f95checker.gui == NULL) {
        app_free(&f95checker);
        return 1;
    }

    // Draw first frame while hidden to avoid flashbang
    gui_tick(f95checker.gui);
    if(!f95checker.gui->background_mode) {
        SDL_ShowWindow(f95checker.gui->window);
    }

    while(!gui_should_close(f95checker.gui)) {
        gui_tick(f95checker.gui);
    }

    gui_free(f95checker.gui);
    app_free(&f95checker);
    return 0;
}
