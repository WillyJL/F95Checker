#include "f95indexer.h"

#include <errno.h>
#include <json-c/json.h>

// NULL if it isn't valid JSON
static json_object* f95indexer_parse_json(const m_bstring_t body) {
    if(m_bstring_empty_p(body)) return NULL;
    json_tokener* tokener = json_tokener_new();
    json_object* json = json_tokener_parse_ex(
        tokener,
        (const char*)m_bstring_view(body, 0, m_bstring_size(body)),
        (int)m_bstring_size(body));
    if(json_tokener_get_error(tokener) != json_tokener_success) {
        json_object_put(json);
        json = NULL;
    }
    json_tokener_free(tokener);
    return json;
}

const char* f95indexer_host(void) {
    const char* host = getenv("F95INDEXER_URL");
    return host != NULL && host[0] != '\0' ? host : "https://api.f95checker.dev";
}

void f95indexer_fast_check_url(const game_id_t* ids, size_t count, m_string_ptr out) {
    m_string_printf(out, "%s/fast?ids=", f95indexer_host());
    for(size_t i = 0; i < count; i++) {
        m_string_cat_printf(out, "%s%d", i > 0 ? "," : "", ids[i]);
    }
}

void f95indexer_full_check_url(game_id_t id, timestamp_t last_changed, m_string_ptr out) {
    m_string_printf(out, "%s/full/%d?ts=%" PRId64, f95indexer_host(), id, (int64_t)last_changed);
}

static const char f95indexer_downtime_marker[] = "<div id=\"cf-error-details\" class=\"p-0\">";

f95indexer_result_t f95indexer_classify(const m_bstring_t body) {
    if(m_bstring_empty_p(body) || m_bstring_search_cstr(
                                      body,
                                      f95indexer_downtime_marker,
                                      strlen(f95indexer_downtime_marker),
                                      0) != M_BSTRING_FAILURE) {
        return F95INDEXER_RESULT_DOWNTIME;
    }
    return F95INDEXER_RESULT_OK;
}

msgbox_t* f95indexer_result_msgbox(f95indexer_result_t result) {
    plat_assert(result == F95INDEXER_RESULT_DOWNTIME);
    return msgbox_init(
        MSGBOX_LEVEL_WARN,
        "Server downtime",
        "The F95Checker Cache API is currently unreachable,\n"
        "please retry in a few minutes.");
}

bool f95indexer_parse_fast_check(const m_bstring_t body, f95indexer_last_changes_t out) {
    f95indexer_last_changes_reset(out);
    json_object* json = f95indexer_parse_json(body);
    if(!json_object_is_type(json, json_type_object)) {
        json_object_put(json);
        return false;
    }
    json_object_object_foreach(json, key, value) {
        char* end;
        const long long id = strtoll(key, &end, 10);
        if(*end != '\0' || id <= 0 || id > INT32_MAX) continue;
        f95indexer_last_changes_set_at(out, (int32_t)id, json_object_get_int64(value));
    }
    json_object_put(json);
    return true;
}

void f95indexer_thread_init(f95indexer_thread_t* thread) {
    thread->has_data = false;
    m_string_init(thread->name);
    m_string_init(thread->version);
    m_string_init(thread->developer);
    thread->type = GAME_TYPE_UNKNOWN;
    thread->status = GAME_STATUS_UNKNOWN;
    thread->last_updated = 0;
    thread->score = 0.0f;
    thread->votes = 0;
    m_bitset_init(thread->tags);
    m_bitset_resize(thread->tags, _GAME_TAG_MAX);
    m_string_list_init(thread->unknown_tags);
    m_string_init(thread->image_url);
    m_string_list_init(thread->previews_urls);
    game_download_list_init(thread->downloads);
    thread->reviews_total = 0;
    game_review_list_init(thread->reviews);
    m_string_init(thread->description);
    m_string_init(thread->changelog);
    m_string_init(thread->index_error);
}

void f95indexer_thread_clear(f95indexer_thread_t* thread) {
    m_string_clear(thread->name);
    m_string_clear(thread->version);
    m_string_clear(thread->developer);
    m_bitset_clear(thread->tags);
    m_string_list_clear(thread->unknown_tags);
    m_string_clear(thread->image_url);
    m_string_list_clear(thread->previews_urls);
    game_download_list_clear(thread->downloads);
    game_review_list_clear(thread->reviews);
    m_string_clear(thread->description);
    m_string_clear(thread->changelog);
    m_string_clear(thread->index_error);
}

// NULL if missing or not a string
static const char* f95indexer_get_string(json_object* json, const char* key) {
    json_object* value;
    if(!json_object_object_get_ex(json, key, &value)) return NULL;
    if(!json_object_is_type(value, json_type_string)) return NULL;
    return json_object_get_string(value);
}

static bool f95indexer_get_int(json_object* json, const char* key, int64_t def, int64_t* out) {
    const char* str = f95indexer_get_string(json, key);
    if(str == NULL) {
        *out = def;
        return !json_object_object_get_ex(json, key, NULL);
    }
    char* end;
    errno = 0;
    *out = strtoll(str, &end, 10);
    return end != str && *end == '\0' && errno == 0;
}

// The value is a string of JSON, NULL if missing or not of that type
static json_object* f95indexer_get_json(json_object* json, const char* key, json_type type) {
    const char* str = f95indexer_get_string(json, key);
    if(str == NULL) return NULL;
    json_object* value = json_tokener_parse(str);
    if(!json_object_is_type(value, type)) {
        json_object_put(value);
        return NULL;
    }
    return value;
}

static bool f95indexer_set_string(json_object* json, const char* key, m_string_ptr out) {
    const char* str = f95indexer_get_string(json, key);
    if(str == NULL) return false;
    m_string_set_cstr(out, str);
    return true;
}

static bool f95indexer_string_list(json_object* array, m_string_list_ptr out) {
    m_string_list_reset(out);
    for(size_t i = 0; i < json_object_array_length(array); i++) {
        json_object* item = json_object_array_get_idx(array, i);
        if(!json_object_is_type(item, json_type_string)) return false;
        m_string_set_cstr(*m_string_list_push_back_new(out), json_object_get_string(item));
    }
    return true;
}

static bool f95indexer_parse_downloads(json_object* array, game_download_list_ptr out) {
    for(size_t i = 0; i < json_object_array_length(array); i++) {
        json_object* download = json_object_array_get_idx(array, i);
        json_object* text = json_object_array_get_idx(download, 0);
        json_object* links = json_object_array_get_idx(download, 1);
        if(!json_object_is_type(text, json_type_string) ||
           !json_object_is_type(links, json_type_array)) {
            return false;
        }
        game_download_t* item = game_download_list_push_back_new(out);
        m_string_set_cstr((*item)->text, json_object_get_string(text));
        for(size_t j = 0; j < json_object_array_length(links); j++) {
            json_object* link = json_object_array_get_idx(links, j);
            json_object* label = json_object_array_get_idx(link, 0);
            json_object* url = json_object_array_get_idx(link, 1);
            if(!json_object_is_type(label, json_type_string) ||
               !json_object_is_type(url, json_type_string)) {
                return false;
            }
            game_download_link_t* link_item = game_download_link_list_push_back_new(
                (*item)->links);
            m_string_set_cstr((*link_item)->label, json_object_get_string(label));
            m_string_set_cstr((*link_item)->url, json_object_get_string(url));
        }
    }
    return true;
}

// Like Python, only the fields it knows about
static bool f95indexer_parse_reviews(json_object* array, game_review_list_ptr out) {
    for(size_t i = 0; i < json_object_array_length(array); i++) {
        json_object* review = json_object_array_get_idx(array, i);
        if(!json_object_is_type(review, json_type_object)) return false;
        game_review_t* item = game_review_list_push_back_new(out);
        json_object* value;
        if(json_object_object_get_ex(review, "user", &value)) {
            m_string_set_cstr((*item)->user, json_object_get_string(value));
        }
        if(json_object_object_get_ex(review, "score", &value)) {
            (*item)->score = (float32_t)json_object_get_double(value);
        }
        if(json_object_object_get_ex(review, "message", &value)) {
            m_string_set_cstr((*item)->message, json_object_get_string(value));
        }
        if(json_object_object_get_ex(review, "likes", &value)) {
            (*item)->likes = (uint32_t)json_object_get_int64(value);
        }
        if(json_object_object_get_ex(review, "timestamp", &value)) {
            (*item)->timestamp = json_object_get_int64(value);
        }
    }
    return true;
}

static bool f95indexer_parse_thread_data(json_object* json, f95indexer_thread_t* out) {
    if(!f95indexer_set_string(json, "name", out->name) ||
       !f95indexer_set_string(json, "version", out->version) ||
       !f95indexer_set_string(json, "developer", out->developer) ||
       !f95indexer_set_string(json, "image_url", out->image_url) ||
       !f95indexer_set_string(json, "description", out->description) ||
       !f95indexer_set_string(json, "changelog", out->changelog)) {
        return false;
    }

    // Unparseable types and statuses are unknown, like Python
    int64_t value;
    if(f95indexer_get_string(json, "type") == NULL ||
       f95indexer_get_string(json, "status") == NULL) {
        return false;
    }
    if(!f95indexer_get_int(json, "type", -1, &value)) {
        value = -1;
    }
    out->type = game_type_is_valid(value) ? (game_type_t)value : GAME_TYPE_UNKNOWN;
    if(!f95indexer_get_int(json, "status", -1, &value)) {
        value = -1;
    }
    out->status = value > 0 && value < _GAME_STATUS_MAX ? (game_status_t)value :
                                                          GAME_STATUS_UNKNOWN;
    if(!f95indexer_get_int(json, "last_updated", 0, &value) ||
       f95indexer_get_string(json, "last_updated") == NULL) {
        return false;
    }
    out->last_updated = value;
    if(!f95indexer_get_int(json, "votes", 0, &value) ||
       f95indexer_get_string(json, "votes") == NULL || value < 0) {
        return false;
    }
    out->votes = (uint32_t)value;
    if(!f95indexer_get_int(json, "reviews_total", 0, &value) || value < 0) return false;
    out->reviews_total = (uint32_t)value;

    const char* score = f95indexer_get_string(json, "score");
    if(score == NULL) return false;
    char* end;
    out->score = strtof(score, &end);
    if(end == score || *end != '\0') return false;

    bool ok = true;
    json_object* tags = f95indexer_get_json(json, "tags", json_type_array);
    ok = ok && tags != NULL;
    for(size_t i = 0; ok && i < json_object_array_length(tags); i++) {
        const int64_t tag = json_object_get_int64(json_object_array_get_idx(tags, i));
        m_bitset_set_at(
            out->tags,
            tag > 0 && tag < _GAME_TAG_MAX ? (size_t)tag : GAME_TAG_UNKNOWN,
            true);
    }
    json_object_put(tags);

    json_object* unknown_tags = f95indexer_get_json(json, "unknown_tags", json_type_array);
    ok = ok && unknown_tags != NULL && f95indexer_string_list(unknown_tags, out->unknown_tags);
    json_object_put(unknown_tags);

    if(f95indexer_get_string(json, "previews_urls") != NULL) {
        json_object* previews = f95indexer_get_json(json, "previews_urls", json_type_array);
        ok = ok && previews != NULL && f95indexer_string_list(previews, out->previews_urls);
        json_object_put(previews);
    }

    json_object* downloads = f95indexer_get_json(json, "downloads", json_type_array);
    ok = ok && downloads != NULL && f95indexer_parse_downloads(downloads, out->downloads);
    json_object_put(downloads);

    if(f95indexer_get_string(json, "reviews") != NULL) {
        json_object* reviews = f95indexer_get_json(json, "reviews", json_type_array);
        ok = ok && reviews != NULL && f95indexer_parse_reviews(reviews, out->reviews);
        json_object_put(reviews);
    }
    return ok;
}

bool f95indexer_parse_full_check(const m_bstring_t body, f95indexer_thread_t* out) {
    json_object* json = f95indexer_parse_json(body);
    if(!json_object_is_type(json, json_type_object)) {
        json_object_put(json);
        return false;
    }
    bool ok = true;
    const char* index_error = f95indexer_get_string(json, "INDEX_ERROR");
    m_string_set_cstr(out->index_error, index_error != NULL ? index_error : "");
    out->has_data = json_object_object_get_ex(json, "name", NULL);
    if(out->has_data) {
        ok = f95indexer_parse_thread_data(json, out);
    }
    json_object_put(json);
    return ok;
}
