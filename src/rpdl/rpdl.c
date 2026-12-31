// For memmem()
#define _GNU_SOURCE
#include "rpdl.h"

static const char* const rpdl_downtime_markers[] = {
    "<title>Site Maintenance</title>",
    "<h1>We&rsquo;ll be back soon!</h1>",
};

static bool rpdl_contains(const void* data, size_t size, const char* text) {
    const size_t len = strlen(text);
    return size >= len && memmem(data, size, text, len) != NULL;
}

bool rpdl_is_downtime(const void* data, size_t size) {
    for(size_t i = 0; i < ARRAY_LEN(rpdl_downtime_markers); i++) {
        if(rpdl_contains(data, size, rpdl_downtime_markers[i])) return true;
    }
    return false;
}

void rpdl_search_query(const char* name, m_string_ptr out) {
    m_string_reset(out);
    for(const char* c = name; *c != '\0'; c++) {
        if(*c == '&') {
            m_string_cat_cstr(out, "And");
        } else if(isascii((uint8_t)*c) && isalnum((uint8_t)*c)) {
            m_string_push_back(out, *c);
        }
    }
}

// Python's str() of numbers and strings
static bool rpdl_json_text(json_object* json, m_string_ptr out) {
    if(!json_object_is_type(json, json_type_int) && !json_object_is_type(json, json_type_string)) {
        return false;
    }
    m_string_set_cstr(out, json_object_get_string(json));
    return true;
}

bool rpdl_search_results(json_object* json, rpdl_torrent_array_ptr out) {
    json_object* data = json_object_object_get(json, "data");
    json_object* results = json_object_object_get(data, "results");
    if(!json_object_is_type(results, json_type_array)) return false;
    for(size_t i = 0; i < json_object_array_length(results); i++) {
        json_object* result = json_object_array_get_idx(results, i);
        json_object* id = json_object_object_get(result, "torrent_id");
        json_object* title = json_object_object_get(result, "title");
        json_object* size = json_object_object_get(result, "file_size");
        json_object* date = json_object_object_get(result, "upload_date");
        if(!json_object_is_type(id, json_type_int) ||
           !json_object_is_type(title, json_type_string) ||
           !json_object_is_type(size, json_type_int) ||
           !json_object_is_type(date, json_type_int)) {
            return false;
        }
        rpdl_torrent_t* torrent = rpdl_torrent_array_push_new(out);
        (*torrent)->id = json_object_get_int64(id);
        m_string_set_cstr((*torrent)->title, json_object_get_string(title));
        (*torrent)->size = json_object_get_int64(size);
        (*torrent)->date = (timestamp_t)json_object_get_int64(date);
        if(!rpdl_json_text(json_object_object_get(result, "seeders"), (*torrent)->seeders) ||
           !rpdl_json_text(json_object_object_get(result, "leechers"), (*torrent)->leechers)) {
            return false;
        }
    }
    return true;
}

bool rpdl_login_result(json_object* json, m_string_ptr username, m_string_ptr token) {
    json_object* data = json_object_object_get(json, "data");
    json_object* username_json = json_object_object_get(data, "username");
    json_object* token_json = json_object_object_get(data, "token");
    if(!json_object_is_type(username_json, json_type_string) ||
       !json_object_is_type(token_json, json_type_string)) {
        return false;
    }
    m_string_set_cstr(username, json_object_get_string(username_json));
    m_string_set_cstr(token, json_object_get_string(token_json));
    return true;
}

void rpdl_error_message(json_object* json, m_string_ptr out) {
    json_object* error = json_object_object_get(json, "error");
    m_string_set_cstr(out, error != NULL ? json_object_get_string(error) : "");
}

// Bencode, just enough to read strings out of dicts

typedef struct {
    const uint8_t* data;
    size_t size;
    size_t pos;
} rpdl_bencode_t;

static bool rpdl_bencode_string(rpdl_bencode_t* b, const uint8_t** out, size_t* out_size) {
    size_t len = 0;
    size_t digits = 0;
    while(b->pos < b->size && isdigit(b->data[b->pos])) {
        if(len > b->size) return false;
        len = len * 10 + (size_t)(b->data[b->pos++] - '0');
        digits++;
    }
    if(digits == 0 || b->pos >= b->size || b->data[b->pos++] != ':') return false;
    if(len > b->size - b->pos) return false;
    if(out != NULL) {
        *out = &b->data[b->pos];
        *out_size = len;
    }
    b->pos += len;
    return true;
}

// Nested values are limited, so hostile files can't use up the stack
static bool rpdl_bencode_skip(rpdl_bencode_t* b, int32_t depth) {
    if(b->pos >= b->size || depth > 64) return false;
    const uint8_t type = b->data[b->pos];
    if(type == 'i') {
        b->pos++;
        if(b->pos < b->size && b->data[b->pos] == '-') b->pos++;
        const size_t start = b->pos;
        while(b->pos < b->size && isdigit(b->data[b->pos])) {
            b->pos++;
        }
        if(b->pos == start || b->pos >= b->size || b->data[b->pos] != 'e') return false;
        b->pos++;
        return true;
    }
    if(type == 'l' || type == 'd') {
        b->pos++;
        while(b->pos < b->size && b->data[b->pos] != 'e') {
            if(type == 'd' && !rpdl_bencode_string(b, NULL, NULL)) return false;
            if(!rpdl_bencode_skip(b, depth + 1)) return false;
        }
        if(b->pos >= b->size) return false;
        b->pos++;
        return true;
    }
    return rpdl_bencode_string(b, NULL, NULL);
}

// Leaves the position at the value of the key in the dict at the position, false if missing
static bool rpdl_bencode_find(rpdl_bencode_t* b, const char* key) {
    if(b->pos >= b->size || b->data[b->pos] != 'd') return false;
    b->pos++;
    const size_t key_len = strlen(key);
    while(b->pos < b->size && b->data[b->pos] != 'e') {
        const uint8_t* name;
        size_t name_len;
        if(!rpdl_bencode_string(b, &name, &name_len)) return false;
        if(name_len == key_len && memcmp(name, key, key_len) == 0) return true;
        if(!rpdl_bencode_skip(b, 1)) return false;
    }
    return false;
}

// Whether it's a single valid dict, like Python's bdecode() which fails otherwise
static bool rpdl_bencode_valid(const void* data, size_t size) {
    rpdl_bencode_t b = {.data = data, .size = size};
    return size > 0 && b.data[0] == 'd' && rpdl_bencode_skip(&b, 0) && b.pos == size;
}

// String at the path of dict keys, false if missing or not a string
static bool rpdl_bencode_get(
    const void* data,
    size_t size,
    const char* const* keys,
    size_t keys_count,
    m_string_ptr out) {
    if(!rpdl_bencode_valid(data, size)) return false;
    rpdl_bencode_t b = {.data = data, .size = size};
    for(size_t i = 0; i < keys_count; i++) {
        if(!rpdl_bencode_find(&b, keys[i])) return false;
    }
    const uint8_t* value;
    size_t value_len;
    if(b.pos >= b.size || !isdigit(b.data[b.pos]) ||
       !rpdl_bencode_string(&b, &value, &value_len)) {
        return false;
    }
    m_string_set_cstrn(out, (const char*)value, value_len);
    return true;
}

static bool rpdl_starts_with(const char* text, const char* start) {
    return strncmp(text, start, strlen(start)) == 0;
}

rpdl_check_t rpdl_torrent_check(const void* data, size_t size) {
    if(size > 0 && ((const char*)data)[0] == '{') {
        m_string_t text;
        m_string_init(text);
        m_string_set_cstrn(text, data, size);
        json_object* json = json_tokener_parse(m_string_get_cstr(text));
        m_string_clear(text);
        json_object* error = json_object_object_get(json, "error");
        rpdl_check_t result = RPDL_CHECK_UNKNOWN;
        if(json_object_is_type(error, json_type_string)) {
            const char* message = json_object_get_string(error);
            if(strcmp(message, "Token invalid.") == 0 ||
               rpdl_starts_with(message, "Token expired.") ||
               rpdl_starts_with(message, "Token not found.")) {
                result = RPDL_CHECK_UNAUTHENTICATED;
            }
        }
        json_object_put(json);
        return result;
    }
    if(!rpdl_bencode_valid(data, size)) return RPDL_CHECK_INVALID;
    m_string_t tracker;
    m_string_init(tracker);
    static const char* const announce[] = {"announce"};
    rpdl_bencode_get(data, size, announce, ARRAY_LEN(announce), tracker);
    // Python's tracker.split("/announce")[-1], the token after the last one
    const char* rest = m_string_get_cstr(tracker);
    for(const char* found = rest; (found = strstr(found, "/announce")) != NULL;) {
        found += strlen("/announce");
        rest = found;
    }
    const bool authenticated = rest[0] != '\0';
    m_string_clear(tracker);
    return authenticated ? RPDL_CHECK_OK : RPDL_CHECK_UNAUTHENTICATED;
}

bool rpdl_torrent_name(const void* data, size_t size, m_string_ptr out) {
    static const char* const name[] = {"info", "name"};
    return rpdl_bencode_get(data, size, name, ARRAY_LEN(name), out);
}
