#include "app/f95checker.h"
#include "gui/gui.h"

int main(int argc, char** argv) {
    UNUSED(argc);
    UNUSED(argv);

    plat_init();

    f95checker_t* app = app_init();
    if(app == NULL) {
        return 1;
    }

    app->gui = gui_init(app);
    if(app->gui == NULL) {
        app_free(app);
        return 1;
    }

    // Draw first frame while hidden to avoid flashbang
    gui_tick(app->gui);
    if(!app->gui->background_mode) {
        SDL_ShowWindow(app->gui->window);
    }

    while(!gui_should_close(app->gui)) {
        gui_tick(app->gui);
    }

    gui_free(app->gui);
    app->gui = NULL;
    app_free(app);
    return 0;
}
