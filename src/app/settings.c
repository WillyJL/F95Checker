#include "app.h"

void app_setting_changed(app_t* app, db_settings_column_t column) {
    db_save_setting(app->db, app->settings, column);
}
