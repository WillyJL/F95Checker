#include "label.h"

#include "db/db.h"

void label_list_update_positions(label_list_ptr labels, db_t* db) {
    int32_t i = -1;
    for each(label_t*, label, label_list_t, labels) {
        if((*label)->position != ++i) {
            (*label)->position = i;
            db_save_label(db, *label, DB_LABELS_COLUMN_position);
        }
    }
}
