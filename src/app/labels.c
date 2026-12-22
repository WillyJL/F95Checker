#include "app.h"

#define PFX "App"

label_ptr app_label_create(app_t* app) {
    label_t label;
    label_init(label);
    db_create_label(app->db, label);
    label_list_push_back_move(app->labels, &label);
    label_ptr new_label = *label_list_back(app->labels);
    PLAT_LOG_D(PFX, "Created label %d", new_label->id);

    app_labels_update_positions(app);
    return new_label;
}

void app_label_changed(app_t* app, label_ptr label, db_labels_column_t column) {
    db_save_label(app->db, label, column);
}

// Games keep their labels in position order
static void app_game_labels_sort(app_t* app, game_t* game) {
    if(label_ptr_list_size(game->labels) < 2) return;
    label_ptr_list_t sorted;
    label_ptr_list_init(sorted);
    for each(label_t*, ordered, label_list_t, app->labels) {
        if(app_game_label_has(game, *ordered)) {
            label_ptr_list_push_back(sorted, *ordered);
        }
    }
    label_ptr_list_move(game->labels, sorted);
}

static void app_label_find(app_t* app, label_ptr label, label_list_it_t it) {
    for(label_list_it(it, app->labels); !label_list_end_p(it); label_list_next(it)) {
        if(*label_list_cref(it) == label) return;
    }
    plat_crash("Label %d not in list", label->id);
}

void app_label_move_after(app_t* app, label_ptr label, label_ptr after) {
    label_list_it_t it;
    app_label_find(app, label, it);
    label_list_it_t after_it;
    app_label_find(app, after, after_it);

    PLAT_LOG_D(PFX, "Moving label %d after label %d", label->id, after->id);
    label_list_splice_at(app->labels, after_it, app->labels, it);
    app_labels_update_positions(app);

    // The db doesn't need it as it sorts on load
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        app_game_labels_sort(app, pair->value);
    }
}

void app_game_label_add(app_t* app, game_t* game, label_ptr label) {
    if(app_game_label_has(game, label)) return;
    label_ptr_list_push_back(game->labels, label);
    app_game_labels_sort(app, game);
    app_game_changed(app, game, DB_GAMES_COLUMN_labels);
}

void app_game_label_remove(app_t* app, game_t* game, label_ptr label) {
    label_ptr_list_it_t it;
    for(label_ptr_list_it(it, game->labels); !label_ptr_list_end_p(it); label_ptr_list_next(it)) {
        if(*label_ptr_list_cref(it) == label) {
            label_ptr_list_remove(game->labels, it);
            app_game_changed(app, game, DB_GAMES_COLUMN_labels);
            return;
        }
    }
}

bool app_game_label_has(game_t* game, label_ptr label) {
    for each(label_ptr*, it, label_ptr_list_t, game->labels) {
        if(*it == label) return true;
    }
    return false;
}

void app_label_delete(app_t* app, label_ptr label) {
    PLAT_LOG_D(PFX, "Deleting label %d '%s'", label->id, m_string_get_cstr(label->name));
    size_t games_count = 0;
    for each(const game_ptr_dict_itref_t*, pair, game_ptr_dict_t, app->games) {
        label_ptr_list_it_t it;
        for(label_ptr_list_it(it, pair->value->labels); !label_ptr_list_end_p(it);
            label_ptr_list_next(it)) {
            if(*label_ptr_list_cref(it) == label) {
                label_ptr_list_remove(pair->value->labels, it);
                app_game_changed(app, pair->value, DB_GAMES_COLUMN_labels);
                games_count++;
                break;
            }
        }
    }

    PLAT_LOG_T(PFX, "Removed label %d from %zu games", label->id, games_count);
    db_delete_label(app->db, label->id);

    label_list_it_t it;
    app_label_find(app, label, it);
    label_list_remove(app->labels, it);

    app_labels_update_positions(app);
}

void app_labels_update_positions(app_t* app) {
    int32_t i = -1;
    for each(label_t*, label, label_list_t, app->labels) {
        if((*label)->position != ++i) {
            PLAT_LOG_T(PFX, "Label %d position %d -> %d", (*label)->id, (*label)->position, i);
            (*label)->position = i;
            app_label_changed(app, *label, DB_LABELS_COLUMN_position);
        }
    }
}
