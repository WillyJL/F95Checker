#include "tab.h"

#include "db/db.h"

void tab_list_update_positions(tab_list_ptr tabs, db_t* db) {
    int32_t i = -1;
    for each(tab_t*, tab, tab_list_t, tabs) {
        if((*tab)->position != ++i) {
            (*tab)->position = i;
            db_save_tab(db, *tab, DB_TABS_COLUMN_position);
        }
    }
}
