#include "_app.h"

#include <json-c/json.h>

#define PFX "Search"

// Python's search parameters for Latest Updates
#define APP_SEARCH_SORT  "likes"
#define APP_SEARCH_COUNT 15

static const char* const app_search_categories[] = {
    [APP_SEARCH_GAMES] = "games",
    [APP_SEARCH_COMICS] = "comics",
    [APP_SEARCH_ANIMATIONS] = "animations",
    [APP_SEARCH_ASSETS] = "assets",
};
static_assert(ARRAY_LEN(app_search_categories) == _APP_SEARCH_CATEGORY_MAX);

struct app_search_t {
    app_search_state_t state;
    // Bumped by each search, so late responses and logins of older ones are ignored
    uint32_t id;
    app_search_category_t category;
    bool creator;
    m_string_t query;
    f95zone_search_result_array_t results;
    app_f95zone_request_t* request;
};

void app_search_init(app_t* app) {
    app_search_t* search = malloc(sizeof(app_search_t));
    *search = (app_search_t){.state = APP_SEARCH_NONE};
    m_string_init(search->query);
    f95zone_search_result_array_init(search->results);
    app->search = search;
}

void app_search_free(app_t* app) {
    app_search_t* search = app->search;
    plat_assert(search->request == NULL);
    m_string_clear(search->query);
    f95zone_search_result_array_clear(search->results);
    free(search);
}

app_search_state_t app_search_state(app_t* app) {
    return app->search->state;
}

const char* app_search_query(app_t* app) {
    return m_string_get_cstr(app->search->query);
}

const f95zone_search_result_array_t* app_search_results(app_t* app) {
    return &app->search->results;
}

static void app_search_fail(app_t* app, msgbox_t* msgbox) {
    if(msgbox != NULL) app_msgbox_push(app, msgbox);
    // Python leaves the popup searching, here it says it failed
    app->search->state = APP_SEARCH_FAILED;
}

static void app_search_submit(app_t* app, bool do_login);

static void app_search_logged_in(app_t* app, void* ctx, app_f95zone_login_t result) {
    app_search_t* search = app->search;
    if((uint32_t)(uintptr_t)ctx != search->id) return;
    if(result == APP_F95ZONE_LOGIN_OK) {
        app_search_submit(app, true);
    } else {
        search->state = APP_SEARCH_LOGIN;
    }
}

static void app_search_done(app_t* app, void* ctx, net_response_t* response) {
    app_search_t* search = app->search;
    const bool do_login = (uintptr_t)ctx & 1;
    if((uint32_t)((uintptr_t)ctx >> 1) != search->id) return;
    search->request = NULL;
    if(response->error == NET_ERROR_CANCELLED) {
        search->state = APP_SEARCH_NONE;
        return;
    }
    if(response->error != NET_ERROR_NONE) {
        app_search_fail(app, net_response_msgbox(response));
        return;
    }
    const f95zone_result_t result = f95zone_classify(response->body);
    if(result != F95ZONE_RESULT_OK) {
        app_search_fail(app, f95zone_result_msgbox(result, response->body));
        return;
    }
    m_string_t body;
    m_string_init(body);
    m_string_set_cstrn(
        body,
        (const char*)m_bstring_view(response->body, 0, m_bstring_size(response->body)),
        m_bstring_size(response->body));
    json_object* json = json_tokener_parse(m_string_get_cstr(body));
    m_string_clear(body);
    if(f95zone_search_needs_login(json)) {
        json_object_put(json);
        if(do_login) {
            app_f95zone_login(app, false, app_search_logged_in, (void*)(uintptr_t)search->id);
        } else {
            search->state = APP_SEARCH_LOGIN;
        }
        return;
    }
    const f95zone_result_t json_result = f95zone_classify_json(json);
    if(json_result != F95ZONE_RESULT_OK) {
        app_search_fail(app, f95zone_result_json_msgbox(json_result, json));
        json_object_put(json);
        return;
    }
    if(!f95zone_search_results(json, search->results)) {
        f95zone_search_result_array_reset(search->results);
        msgbox_t* msgbox = msgbox_init(
            MSGBOX_LEVEL_ERROR,
            "Search error",
            "F95zone Latest Updates returned an unknown response.");
        const size_t size = MIN(m_bstring_size(response->body), (size_t)10000);
        m_string_printf(
            msgbox->more,
            "%.*s",
            (int)size,
            (const char*)m_bstring_view(response->body, 0, size));
        json_object_put(json);
        app_search_fail(app, msgbox);
        return;
    }
    json_object_put(json);
    PLAT_LOG_D(PFX, "%zu results", f95zone_search_result_array_size(search->results));
    search->state = APP_SEARCH_DONE;
}

// For a query parameter, unlike net's escaping of whole urls
static void app_search_escape(const char* text, m_string_ptr out) {
    for(const char* c = text; *c != '\0'; c++) {
        if(isalnum((uint8_t)*c) || strchr("-._~", *c) != NULL) {
            m_string_push_back(out, *c);
        } else {
            m_string_cat_printf(out, "%%%02X", (uint8_t)*c);
        }
    }
}

static void app_search_submit(app_t* app, bool do_login) {
    app_search_t* search = app->search;
    m_string_t url;
    m_string_init_printf(
        url,
        "%s/sam/latest_alpha/latest_data.php?cmd=list&cat=%s&page=1&%s=",
        app_f95zone_host(app),
        app_search_categories[search->category],
        search->creator ? "creator" : "search");
    app_search_escape(m_string_get_cstr(search->query), url);
    m_string_cat_printf(
        url,
        "&sort=" APP_SEARCH_SORT "&rows=%d&_=%lld",
        APP_SEARCH_COUNT,
        (long long)time(NULL));
    search->request = app_f95zone_request(
        app,
        &(app_f95zone_params_t){
            .method = NET_METHOD_GET,
            .url = m_string_get_cstr(url),
            .done = app_search_done,
            .ctx = (void*)(((uintptr_t)search->id << 1) | do_login),
        });
    m_string_clear(url);
}

void app_search(
    app_t* app,
    app_search_category_t category,
    bool creator,
    const char* query,
    bool do_login) {
    app_search_t* search = app->search;
    if(search->request != NULL) {
        app_f95zone_cancel(app, search->request);
        search->request = NULL;
    }
    search->id++;
    search->state = APP_SEARCH_RUNNING;
    search->category = category < _APP_SEARCH_CATEGORY_MAX ? category : APP_SEARCH_GAMES;
    search->creator = creator;
    f95zone_search_sanitize(query, search->query);
    f95zone_search_result_array_reset(search->results);
    PLAT_LOG_D(PFX, "Searching '%s'", m_string_get_cstr(search->query));
    app_search_submit(app, do_login);
}
