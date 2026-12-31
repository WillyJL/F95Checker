#define TEST_SUITE "images_download"
#include "test.h"

#include "images/download.h"

static const char* step_names[] = {"save", "dead", "retry", "check_host", "error"};

// Step and the url after it
static const char* download_next(const char* url, net_error_t error, int32_t status) {
    static char out[256];
    net_response_t response = {.error = error, .status = status};
    m_string_t str;
    m_string_init_set(str, url);
    const images_download_step_t step = images_download_next(&response, str);
    snprintf(out, sizeof(out), "%s %s", step_names[step], m_string_get_cstr(str));
    m_string_clear(str);
    return out;
}

TEST(steps) {
    CHECK_STR(
        download_next("https://a.com/x.png", NET_ERROR_NONE, 200),
        "save https://a.com/x.png");
    CHECK_STR(
        download_next("https://a.com/x.png", NET_ERROR_NONE, 302),
        "error https://a.com/x.png");
    CHECK_STR(download_next("https://a.com/x.png", NET_ERROR_NONE, 404), "dead dead");
    CHECK_STR(download_next("https://i.imgur.com/x.png", NET_ERROR_NONE, 403), "dead blocked");
    CHECK_STR(
        download_next("https://a.com/x.png", NET_ERROR_TIMEOUT, 0),
        "error https://a.com/x.png");
    CHECK_STR(download_next("https://a.com/x.png", NET_ERROR_TLS, 0), "error https://a.com/x.png");

    // Through the attachments hosts, then like any other host
    CHECK_STR(
        download_next("https://attachments.f95zone.to/2024/x.png", NET_ERROR_CONNECT, 0),
        "retry https://attachments.f95zone.com/2024/x.png");
    CHECK_STR(
        download_next("https://attachments.f95zone.com/2024/x.png", NET_ERROR_RESOLVE, 0),
        "retry https://attachments.f95zone.ninja/2024/x.png");
    CHECK_STR(
        download_next("https://attachments.f95zone.ninja/2024/x.png", NET_ERROR_RESOLVE, 0),
        "error https://attachments.f95zone.ninja/2024/x.png");

    // Only a host that doesn't resolve can be dead, and never F95zone's
    CHECK_STR(
        download_next("https://a.com/x.png", NET_ERROR_RESOLVE, 0),
        "check_host https://a.com/x.png");
    CHECK_STR(
        download_next("https://a.com/x.png", NET_ERROR_CONNECT, 0),
        "error https://a.com/x.png");
    CHECK_STR(
        download_next("https://f95zone.to/data/x.png", NET_ERROR_RESOLVE, 0),
        "error https://f95zone.to/data/x.png");
}

TEST(attachments_url) {
    CHECK(images_is_attachments_url("https://attachments.f95zone.to/a.png"));
    CHECK(images_is_attachments_url("https://attachments.f95zone.ninja/a.png"));
    CHECK(!images_is_attachments_url("https://f95zone.to/a.png"));
    CHECK(!images_is_attachments_url("http://attachments.f95zone.to/a.png"));
}

TEST(host_is_dead) {
    // Always resolves, with or without a connection
    CHECK(!images_host_is_dead("https://localhost/a.png"));
}
