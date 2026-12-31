#include "f95zone.h"

#include "html/html.h"

#include <plat/_plat_app.h>

static const char* const f95zone_forum_error_marker = "<body data-template=\"error\">";

static const char* const f95zone_rate_limit_markers[] = {
    "<body data-template=\"f95rl_paused\">",
    "<title>429 Too Many Requests</title>",
    "<h1>429 Too Many Requests</h1>",
    "<title>Error 429</title>",
    "<title>DDoS-Guard</title>",
    "<title>DDOS-GUARD</title>",
};

static const char* const f95zone_captcha_markers[] = {
    "(function(){window._cf_chl_opt = {",
    "<title>Just a moment...</title>",
};

static const char* const f95zone_downtime_markers[] = {
    "<div id=\"cf-error-details\" class=\"p-0\">",
    "<b>504 - Gateway Timeout .</b>",
    "<title>502 Bad Gateway</title>",
    "<title>Error 502</title>",
    "An unexpected error occurred. Please try again later.",
    "An unexpected database error occurred. Please try again later.\n<!--",
    "<!-- Connection refused -->",
    "<!-- Too many connections -->",
    "<p>Automated backups are currently executing. During this time, the site will be unavailable</p>",
    "<title>F95Zone :: Maintenance</title>",
    "<title>F95Zone :: Scheduled Maintenance</title>",
    "<script src=\"https://static.f95zone.to/assets/SamF95/ErrorPage",
    "<div class=\"blockMessage\"><p>Please check back in 10 mins</p></div>",
};

static const char* const f95zone_login_markers[] = {
    "<a href=\"/login/\" data-xf-click=\"overlay\">Log in or register now.</a>",
    "<title>Log in | F95zone",
    "<form action=\"/login/login\" method=\"post\" class=\"block\"",
};

static const char* const f95zone_json_login_error =
    "Cookies are required to use this site. You must accept them to continue using the site.";

static bool f95zone_has_marker(const m_bstring_t body, const char* marker) {
    return m_bstring_search_cstr(body, marker, strlen(marker), 0) != M_BSTRING_FAILURE;
}

static bool f95zone_has_any_marker(
    const m_bstring_t body,
    const char* const* markers,
    size_t count) {
    for(size_t i = 0; i < count; i++) {
        if(f95zone_has_marker(body, markers[i])) return true;
    }
    return false;
}

bool f95zone_is_rate_limit(const m_bstring_t body) {
    return f95zone_has_any_marker(
        body,
        f95zone_rate_limit_markers,
        ARRAY_LEN(f95zone_rate_limit_markers));
}

bool f95zone_is_captcha(const m_bstring_t body) {
    return f95zone_has_any_marker(
        body,
        f95zone_captcha_markers,
        ARRAY_LEN(f95zone_captcha_markers));
}

bool f95zone_is_logged_in(const m_bstring_t body) {
    return !f95zone_has_marker(
        body,
        "<pre>Sorry, you have to be <a href=\"/login\">logged in</a> to access this page</a></pre>");
}

// Order matters, pages can have markers of more than one kind
f95zone_result_t f95zone_classify(const m_bstring_t body) {
    if(f95zone_has_marker(body, f95zone_forum_error_marker)) {
        return F95ZONE_RESULT_FORUM_ERROR;
    }
    if(f95zone_has_any_marker(
           body,
           f95zone_rate_limit_markers,
           ARRAY_LEN(f95zone_rate_limit_markers))) {
        return F95ZONE_RESULT_RATE_LIMIT;
    }
    if(f95zone_has_any_marker(body, f95zone_captcha_markers, ARRAY_LEN(f95zone_captcha_markers))) {
        return F95ZONE_RESULT_CAPTCHA;
    }
    if(m_bstring_empty_p(body) || f95zone_has_any_marker(
                                      body,
                                      f95zone_downtime_markers,
                                      ARRAY_LEN(f95zone_downtime_markers))) {
        return F95ZONE_RESULT_DOWNTIME;
    }
    if(f95zone_has_any_marker(body, f95zone_login_markers, ARRAY_LEN(f95zone_login_markers))) {
        return F95ZONE_RESULT_LOGIN_EXPIRED;
    }
    return F95ZONE_RESULT_OK;
}

// NULL if missing or empty
static const char* f95zone_json_message(json_object* json) {
    json_object* msg = json_object_object_get(json, "msg");
    if(!json_object_is_type(msg, json_type_string)) return NULL;
    return json_object_get_string_len(msg) > 0 ? json_object_get_string(msg) : NULL;
}

// NULL if missing or empty
static json_object* f95zone_json_errors(json_object* json) {
    json_object* errors = json_object_object_get(json, "errors");
    if(!json_object_is_type(errors, json_type_array)) return NULL;
    return json_object_array_length(errors) > 0 ? errors : NULL;
}

f95zone_result_t f95zone_classify_json(json_object* json) {
    if(!json_object_is_type(json, json_type_object)) return F95ZONE_RESULT_OK;
    json_object* status = json_object_object_get(json, "status");
    if(!json_object_is_type(status, json_type_string) ||
       strcmp(json_object_get_string(status), "error") != 0) {
        return F95ZONE_RESULT_OK;
    }

    json_object* errors = f95zone_json_errors(json);
    if(f95zone_json_message(json) == NULL && errors != NULL) {
        for(size_t i = 0; i < json_object_array_length(errors); i++) {
            json_object* error = json_object_array_get_idx(errors, i);
            if(json_object_is_type(error, json_type_string) &&
               strcmp(json_object_get_string(error), f95zone_json_login_error) == 0) {
                return F95ZONE_RESULT_LOGIN_EXPIRED;
            }
        }
    }
    return F95ZONE_RESULT_API_ERROR;
}

static msgbox_t* f95zone_forum_error_msgbox(const m_bstring_t body) {
    m_string_t message;
    m_string_init(message);
    html_t* html = html_init(m_bstring_get_cstr(body), m_bstring_size(body));
    if(html != NULL) {
        const html_node_t* node = html_select_one(html, ".p-body-pageContent .blockMessage");
        if(node != NULL) {
            html_node_text(node, message);
            m_string_strim(message);
        }
        html_free(html);
    }

    msgbox_t* msgbox;
    if(!m_string_empty_p(message)) {
        msgbox = msgbox_init(MSGBOX_LEVEL_ERROR, "F95zone forum error", "");
        m_string_printf(
            msgbox->message,
            "The F95zone Forum returned a temporary error with the following message:\n%s",
            m_string_get_cstr(message));
    } else {
        msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Forum error",
            "The F95zone Forum returned a temporary error that could not be parsed.");
        m_string_set_cstrn(msgbox->more, m_bstring_get_cstr(body), m_bstring_size(body));
    }
    m_string_clear(message);
    return msgbox;
}

// For results that don't have details in the response
static msgbox_t* f95zone_result_generic_msgbox(f95zone_result_t result) {
    switch(result) {
    case F95ZONE_RESULT_RATE_LIMIT:
        return msgbox_init(
            MSGBOX_LEVEL_WARN,
            "Rate limit",
            "F95zone servers are ratelimiting you,\n"
            "please try again later.");
    case F95ZONE_RESULT_CAPTCHA:
        return msgbox_init(
            MSGBOX_LEVEL_WARN,
            "Cloudflare captcha",
            PLAT_APP_NAME " hit a Cloudflare captcha while connecting to F95zone.\n"
                          "\n"
                          "Please try again.");
    case F95ZONE_RESULT_DOWNTIME:
        return msgbox_init(
            MSGBOX_LEVEL_WARN,
            "Server downtime",
            "F95zone servers are currently unreachable,\n"
            "please retry in a few minutes.");
    case F95ZONE_RESULT_LOGIN_EXPIRED:
        return msgbox_init(
            MSGBOX_LEVEL_WARN,
            "Login expired",
            "Your F95zone login session has expired,\n"
            "press try again to login.");
    default:
        plat_crash("No message for F95zone result %u", result);
    }
}

msgbox_t* f95zone_result_msgbox(f95zone_result_t result, const m_bstring_t body) {
    if(result == F95ZONE_RESULT_FORUM_ERROR) return f95zone_forum_error_msgbox(body);
    return f95zone_result_generic_msgbox(result);
}

msgbox_t* f95zone_result_json_msgbox(f95zone_result_t result, json_object* json) {
    if(result != F95ZONE_RESULT_API_ERROR) return f95zone_result_generic_msgbox(result);

    msgbox_t* msgbox = msgbox_init(
        MSGBOX_LEVEL_ERROR,
        "F95zone API error",
        "The F95zone API returned an 'error' status");
    const char* message = f95zone_json_message(json);
    json_object* errors = f95zone_json_errors(json);
    if(message != NULL) {
        m_string_cat_printf(msgbox->message, " with the following message:\n%s", message);
    } else if(errors != NULL) {
        m_string_cat(msgbox->message, " with the following messages:");
        for(size_t i = 0; i < json_object_array_length(errors); i++) {
            const char* error = json_object_get_string(json_object_array_get_idx(errors, i));
            m_string_cat_printf(msgbox->message, "\n - %s", error != NULL ? error : "null");
        }
    } else {
        m_string_cat(msgbox->message, ".");
    }
    m_string_set(
        msgbox->more,
        json_object_to_json_string_ext(
            json,
            JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED | JSON_C_TO_STRING_NOSLASHESCAPE));
    return msgbox;
}

void f95zone_extract_thread_matches(const char* text, f95zone_thread_match_array_ptr out) {
    // Same as the regex threads/(?:([^\./]*)\.)?(\d+) of the Python version
    static const char prefix[] = "threads/";
    const char* pos = text;
    while((pos = strstr(pos, prefix)) != NULL) {
        const char* title = pos + sizeof(prefix) - 1;
        const char* title_end = title + strcspn(title, "./");
        const char* digits = title;
        if(*title_end == '.' && isdigit((uint8_t)title_end[1])) {
            digits = title_end + 1;
        } else {
            title_end = title;
        }
        const size_t digits_len = strspn(digits, "0123456789");
        pos = digits + digits_len;
        if(digits_len == 0) continue;

        // Python has no limit, but real ids are nowhere near it
        const int64_t id = digits_len > 10 ? INT64_MAX : strtoll(digits, NULL, 10);
        if(id > INT32_MAX) continue;

        f95zone_thread_match_t* match = f95zone_thread_match_array_push_new(out);
        m_string_set_cstrn((*match)->title, title, (size_t)(title_end - title));
        (*match)->id = (int32_t)id;
    }
}

static const char* const f95zone_domains[] = {
    F95ZONE_DOMAIN,
    "f95zone.com",
    "f95zone.ninja",
};

// Length of the host, 0 if it isn't an http(s) url
static size_t f95zone_url_host(const char* url, const char** host) {
    if(strncmp(url, "https://", 8) == 0) {
        *host = url + 8;
    } else if(strncmp(url, "http://", 7) == 0) {
        *host = url + 7;
    } else {
        return 0;
    }
    return strcspn(*host, "/");
}

void f95zone_url_domain(const char* url, m_string_ptr out) {
    const char* host;
    const size_t size = f95zone_url_host(url, &host);
    m_string_set_cstrn(out, size > 0 ? host : "", size);
}

// Python's regex also matches hosts that only end with a domain, like notf95zone.to
bool f95zone_is_url(const char* url) {
    const char* host;
    const size_t size = f95zone_url_host(url, &host);
    if(size == 0 || host[size] != '/') return false;
    for(size_t i = 0; i < ARRAY_LEN(f95zone_domains); i++) {
        const size_t domain_size = strlen(f95zone_domains[i]);
        if(size >= domain_size &&
           strncmp(host + size - domain_size, f95zone_domains[i], domain_size) == 0) {
            return true;
        }
    }
    return false;
}

void f95zone_extract_bookmarks(const void* data, size_t size, f95zone_thread_match_array_ptr out) {
    html_t* html = html_init(data, size);
    if(html == NULL) return;
    m_string_list_t hrefs;
    m_string_list_init(hrefs);
    html_select_attrs(html, "[href]", "href", hrefs);
    for each(m_string_t*, href, m_string_list_t, hrefs) {
        f95zone_extract_thread_matches(m_string_get_cstr(*href), out);
    }
    m_string_list_clear(hrefs);
    html_free(html);
}

void f95zone_extract_url_shortcut(const char* text, f95zone_thread_match_array_ptr out) {
    // Section names are case sensitive and option names aren't, the first = or : splits them
    bool in_section = false;
    m_string_t line;
    m_string_init(line);
    const char* c = text;
    while(*c != '\0') {
        const size_t len = strcspn(c, "\r\n");
        m_string_set_cstrn(line, c, len);
        c += len;
        c += strspn(c, "\r\n");
        m_string_strim(line);
        const char* l = m_string_get_cstr(line);
        if(l[0] == '\0' || l[0] == ';' || l[0] == '#') continue;
        if(l[0] == '[') {
            in_section = strcmp(l, "[InternetShortcut]") == 0;
            continue;
        }
        if(!in_section) continue;
        const size_t key_len = strcspn(l, "=:");
        if(l[key_len] == '\0') continue;
        size_t key_end = key_len;
        while(key_end > 0 && isspace((uint8_t)l[key_end - 1]))
            key_end--;
        if(key_end != 3 || strncasecmp(l, "url", 3) != 0) continue;
        const char* value = l + key_len + 1;
        while(isspace((uint8_t)*value))
            value++;
        f95zone_extract_thread_matches(value, out);
        break;
    }
    m_string_clear(line);
}

// Like Python's int() after removing "," and ".", surrounding whitespace is fine
static bool f95zone_notifs_count(json_object* visitor, const char* key, int64_t* out) {
    json_object* value = json_object_object_get(visitor, key);
    if(!json_object_is_type(value, json_type_string)) return false;
    m_string_t digits;
    m_string_init(digits);
    for(const char* c = json_object_get_string(value); *c != '\0'; c++) {
        if(*c != ',' && *c != '.') m_string_push_back(digits, *c);
    }
    const char* start = m_string_get_cstr(digits);
    char* end;
    errno = 0;
    const long long count = strtoll(start, &end, 10);
    bool valid = end != start && errno == 0;
    while(isspace((uint8_t)*end))
        end++;
    valid = valid && *end == '\0';
    m_string_clear(digits);
    if(valid) *out = count;
    return valid;
}

f95zone_notifs_t f95zone_notifs_parse(json_object* json, int64_t* alerts, int64_t* inbox) {
    json_object* visitor = json_object_object_get(json, "visitor");
    if(visitor == NULL) return F95ZONE_NOTIFS_NO_VISITOR;
    if(!f95zone_notifs_count(visitor, "alerts_unviewed", alerts) ||
       !f95zone_notifs_count(visitor, "conversations_unread", inbox)) {
        return F95ZONE_NOTIFS_INVALID;
    }
    return F95ZONE_NOTIFS_OK;
}

void f95zone_notifs_message(int64_t alerts, int64_t inbox, m_string_ptr out) {
    if(alerts != 0 && inbox != 0) {
        m_string_printf(
            out,
            "You have %" PRId64 " unread notifications!\n(%" PRId64 " alert%s and %" PRId64
            " direct message%s)",
            alerts + inbox,
            alerts,
            alerts > 1 ? "s" : "",
            inbox,
            inbox > 1 ? "s" : "");
    } else if(alerts != 0) {
        m_string_printf(out, "You have %" PRId64 " unread alert%s!", alerts, alerts > 1 ? "s" : "");
    } else if(inbox != 0) {
        m_string_printf(
            out,
            "You have %" PRId64 " unread direct message%s!",
            inbox,
            inbox > 1 ? "s" : "");
    } else {
        m_string_reset(out);
    }
}

// Python fails on rows without a link, here they're skipped
static void f95zone_list_link(
    const html_node_t* node,
    const char* selector,
    const char* attr,
    m_string_ptr href,
    f95zone_thread_match_array_ptr out) {
    const html_node_t* link = selector != NULL ? html_node_select_one(node, selector) : node;
    if(link != NULL && html_node_attr(link, attr, href)) {
        f95zone_extract_thread_matches(m_string_get_cstr(href), out);
    }
}

bool f95zone_list_threads(
    const void* data,
    size_t size,
    f95zone_list_t list,
    f95zone_thread_match_array_ptr out) {
    html_t* html = html_init(data, size);
    if(html == NULL) return false;
    // Python fails without it, here it's the end like a page without threads
    const html_node_t* content = html_select_one(html, ".p-body-pageContent");
    html_node_array_t rows;
    html_node_array_init(rows);
    m_string_t href;
    m_string_init(href);
    const html_node_t* container = NULL;
    switch(list) {
    case F95ZONE_LIST_NEW:
        if(content != NULL) html_node_select_all(content, ".f95wg-row", rows);
        for each(const html_node_t**, row, html_node_array_t, rows) {
            const html_node_t* title = html_node_select_one(*row, ".f95wg-row-title");
            if(title != NULL) f95zone_list_link(title, "a", "href", href, out);
        }
        break;
    case F95ZONE_LIST_WATCHED:
        container = content != NULL ? html_node_select_one(content, ".structItemContainer") : NULL;
        if(container != NULL) html_node_select_all(container, ".structItem-title", rows);
        for each(const html_node_t**, title, html_node_array_t, rows) {
            f95zone_list_link(*title, NULL, "uix-href", href, out);
        }
        break;
    case F95ZONE_LIST_BOOKMARKS:
        container = content != NULL ? html_node_select_one(content, ".listPlain") : NULL;
        if(container != NULL) html_node_select_all(container, ".contentRow-title", rows);
        for each(const html_node_t**, title, html_node_array_t, rows) {
            f95zone_list_link(*title, "a", "href", href, out);
        }
        break;
    }
    // Python goes on while the container is there, here also only while it has threads
    const bool more = !html_node_array_empty_p(rows);
    m_string_clear(href);
    html_node_array_clear(rows);
    html_free(html);
    return more;
}

static const char* const f95zone_redis_stopwords[] = {
    "a",    "is",    "the",  "an",    "and",   "are",  "as",   "at", "be",  "but",  "by",
    "for",  "if",    "in",   "into",  "it",    "no",   "not",  "of", "on",  "or",   "such",
    "that", "their", "then", "there", "these", "they", "this", "to", "was", "will", "with",
};

static bool f95zone_is_redis_stopword(const char* word, size_t len) {
    for(size_t i = 0; i < ARRAY_LEN(f95zone_redis_stopwords); i++) {
        const char* stopword = f95zone_redis_stopwords[i];
        if(strlen(stopword) == len && strncasecmp(word, stopword, len) == 0) return true;
    }
    return false;
}

void f95zone_search_sanitize(const char* query, m_string_ptr out) {
    // Possessives, then anything that isn't ASCII becomes ? like Python's encode() with replace
    m_string_t text;
    m_string_init(text);
    for(const char* c = query; *c != '\0';) {
        const bool apostrophe = strncmp(c, "'s ", 3) == 0;
        if(apostrophe || strncmp(c, "\u2019s ", 5) == 0) {
            m_string_push_back(text, ' ');
            c += apostrophe ? 3 : 5;
        } else if((uint8_t)*c < 0x80) {
            m_string_push_back(text, *c++);
        } else {
            m_string_push_back(text, '?');
            c++;
            while(((uint8_t)*c & 0xC0) == 0x80)
                c++;
        }
    }
    // Python also turns runs of dots next to spaces into a space first, which these cover
    m_string_t words;
    m_string_init(words);
    for(const char* c = m_string_get_cstr(text); *c != '\0'; c++) {
        if(strchr("?&/':;-.+!~(),*", *c) != NULL || isspace((uint8_t)*c)) {
            if(!m_string_empty_p(words) &&
               m_string_get_char(words, m_string_size(words) - 1) != ' ') {
                m_string_push_back(words, ' ');
            }
        } else {
            m_string_push_back(words, *c);
        }
    }
    m_string_reset(out);
    const char* c = m_string_get_cstr(words);
    while(*c != '\0') {
        const size_t len = strcspn(c, " ");
        const char* word = c;
        c += len;
        c += *c == ' ';
        if(len == 0 || f95zone_is_redis_stopword(word, len)) continue;
        const size_t space = m_string_empty_p(out) ? 0 : 1;
        if(m_string_size(out) + space + len > 30) {
            // Python keeps the cut part, with its space, if it's longer than 3 and not a stopword
            const size_t keep = 30 - m_string_size(out);
            const size_t keep_word = keep - MIN(space, keep);
            if(keep > 3 && !f95zone_is_redis_stopword(word, keep_word)) {
                if(space) m_string_push_back(out, ' ');
                m_string_cat_printf(out, "%.*s", (int)keep_word, word);
            }
            break;
        }
        if(space) m_string_push_back(out, ' ');
        m_string_cat_printf(out, "%.*s", (int)len, word);
    }
    m_string_clear(words);
    m_string_clear(text);
}

bool f95zone_search_needs_login(json_object* json) {
    const char* status = json_object_get_string(json_object_object_get(json, "status"));
    const char* msg = json_object_get_string(json_object_object_get(json, "msg"));
    return json_object_is_type(json_object_object_get(json, "status"), json_type_string) &&
           json_object_is_type(json_object_object_get(json, "msg"), json_type_string) &&
           strcmp(status, "error") == 0 &&
           strcmp(msg, "You have to be logged in to see Latest Updates.") == 0;
}

bool f95zone_search_results(json_object* json, f95zone_search_result_array_ptr out) {
    json_object* msg = json_object_object_get(json, "msg");
    json_object* data = json_object_object_get(msg, "data");
    if(!json_object_is_type(data, json_type_array)) return false;
    for(size_t i = 0; i < json_object_array_length(data); i++) {
        json_object* result = json_object_array_get_idx(data, i);
        json_object* title = json_object_object_get(result, "title");
        json_object* creator = json_object_object_get(result, "creator");
        json_object* thread_id = json_object_object_get(result, "thread_id");
        // Python's int() takes numbers and strings of them
        errno = 0;
        int64_t id = 0;
        bool valid_id = json_object_is_type(thread_id, json_type_int);
        if(valid_id) {
            id = json_object_get_int64(thread_id);
        } else if(json_object_is_type(thread_id, json_type_string)) {
            const char* text = json_object_get_string(thread_id);
            char* end;
            id = strtoll(text, &end, 10);
            valid_id = end != text && *end == '\0' && errno == 0;
        }
        if(!json_object_is_type(title, json_type_string) || !valid_id || id <= 0 ||
           id > INT32_MAX) {
            return false;
        }
        f95zone_search_result_t* item = f95zone_search_result_array_push_new(out);
        m_string_set_cstr((*item)->title, json_object_get_string(title));
        if(json_object_is_type(creator, json_type_string)) {
            m_string_set_cstr((*item)->creator, json_object_get_string(creator));
        }
        (*item)->id = (int32_t)id;
    }
    return true;
}

// Python's re.match(r"\[SPOILER=(.+)\]"), greedy so it ends at the last ]
static void f95zone_ddl_section_name(const char* name, m_string_ptr out) {
    static const char prefix[] = "[SPOILER=";
    const char* end = strrchr(name, ']');
    const char* start = name + strlen(prefix);
    if(strncmp(name, prefix, strlen(prefix)) == 0 && end != NULL && end > start) {
        m_string_set_cstrn(out, start, (size_t)(end - start));
    } else {
        m_string_set_cstr(out, name);
    }
}

// Python's int(), which takes numbers and strings of them
static bool f95zone_json_int64(json_object* json, int64_t* out) {
    if(json_object_is_type(json, json_type_int)) {
        *out = json_object_get_int64(json);
        return true;
    }
    if(!json_object_is_type(json, json_type_string)) return false;
    const char* text = json_object_get_string(json);
    char* end;
    errno = 0;
    *out = strtoll(text, &end, 10);
    return end != text && *end == '\0' && errno == 0;
}

// Like Python's strptime() of %Y-%m-%d, at noon UTC
static datestamp_t f95zone_ddl_date(const char* text) {
    int32_t year, month, day;
    char end;
    if(sscanf(text, "%4d-%2d-%2d%c", &year, &month, &day, &end) != 3) return 0;
    struct tm tm = {.tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day, .tm_hour = 12};
    return timegm(&tm);
}

static bool f95zone_ddl_file(
    json_object* json,
    const char* title,
    f95zone_ddl_file_array_ptr files) {
    f95zone_ddl_file_t* file = f95zone_ddl_file_array_push_new(files);
    m_string_set_cstr((*file)->title, title);
    if(!json_object_is_type(json, json_type_object)) {
        m_string_set_cstr((*file)->filename, json_object_get_string(json));
        return true;
    }
    json_object* id = json_object_object_get(json, "file_id");
    json_object* filename = json_object_object_get(json, "filename");
    json_object* date = json_object_object_get(json, "date");
    json_object* hash = json_object_object_get(json, "hash");
    if(id == NULL || !json_object_is_type(filename, json_type_string) ||
       !json_object_is_type(date, json_type_string) ||
       !json_object_is_type(hash, json_type_string) ||
       !f95zone_json_int64(json_object_object_get(json, "size"), &(*file)->size)) {
        return false;
    }
    m_string_set_cstr((*file)->id, json_object_get_string(id));
    m_string_set_cstr((*file)->filename, json_object_get_string(filename));
    (*file)->date = f95zone_ddl_date(json_object_get_string(date));
    m_string_set_cstr((*file)->sha1, json_object_get_string(hash));
    // An empty id would read as a placeholder
    return !m_string_empty_p((*file)->id);
}

f95zone_ddl_t f95zone_ddl_list(
    json_object* json,
    f95zone_ddl_section_array_ptr sections,
    m_string_ptr session) {
    if(!json_object_is_type(json, json_type_object)) return F95ZONE_DDL_INVALID;
    json_object* status = json_object_object_get(json, "status");
    const char* message = f95zone_json_message(json);
    if(json_object_is_type(status, json_type_string) &&
       strcmp(json_object_get_string(status), "error") == 0) {
        if(message != NULL && strcmp(message, "Not logged in") == 0) {
            return F95ZONE_DDL_NOT_LOGGED_IN;
        }
        if(message != NULL && strcmp(message, "Not a donor") == 0) {
            return F95ZONE_DDL_NOT_DONOR;
        }
        return F95ZONE_DDL_ERROR;
    }
    json_object* msg = json_object_object_get(json, "msg");
    json_object* files = json_object_object_get(msg, "files");
    json_object* session_json = json_object_object_get(msg, "session");
    // An empty list comes as an array from PHP
    const bool empty = json_object_is_type(files, json_type_array) &&
                       json_object_array_length(files) == 0;
    if((!json_object_is_type(files, json_type_object) && !empty) || session_json == NULL) {
        return F95ZONE_DDL_INVALID;
    }
    m_string_set_cstr(session, json_object_get_string(session_json));
    if(empty) return F95ZONE_DDL_OK;
    json_object_object_foreach(files, name, section_files) {
        if(!json_object_is_type(section_files, json_type_object)) return F95ZONE_DDL_INVALID;
        f95zone_ddl_section_t* section = f95zone_ddl_section_array_push_new(sections);
        f95zone_ddl_section_name(name, (*section)->name);
        json_object_object_foreach(section_files, title, file) {
            if(!f95zone_ddl_file(file, title, (*section)->files)) return F95ZONE_DDL_INVALID;
        }
    }
    return F95ZONE_DDL_OK;
}

bool f95zone_ddl_link(json_object* json, m_string_ptr url, cookie_dict_ptr cookies) {
    json_object* msg = json_object_object_get(json, "msg");
    json_object* url_json = json_object_object_get(msg, "url");
    json_object* cookies_json = json_object_object_get(msg, "cookie");
    if(!json_object_is_type(url_json, json_type_string)) return false;
    m_string_set_cstr(url, json_object_get_string(url_json));
    if(json_object_is_type(cookies_json, json_type_object)) {
        m_string_t key, value;
        m_string_init(key);
        m_string_init(value);
        json_object_object_foreach(cookies_json, name, cookie) {
            m_string_set_cstr(key, name);
            m_string_set_cstr(value, json_object_get_string(cookie));
            cookie_dict_set_at(cookies, key, value);
        }
        m_string_clear(key);
        m_string_clear(value);
    }
    return true;
}
