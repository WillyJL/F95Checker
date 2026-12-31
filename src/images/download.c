#include "download.h"

#include "f95zone/f95zone.h"

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <netdb.h>
#endif

static const char* const images_attachments_hosts[] = {
    "https://attachments." F95ZONE_DOMAIN "/",
    "https://attachments.f95zone.com/",
    "https://attachments.f95zone.ninja/",
};

bool images_is_attachments_url(const char* url) {
    for(size_t i = 0; i < ARRAY_LEN(images_attachments_hosts); i++) {
        if(strncmp(url, images_attachments_hosts[i], strlen(images_attachments_hosts[i])) == 0) {
            return true;
        }
    }
    return false;
}

void images_dead_url(m_string_ptr url) {
    m_string_set_cstr(
        url,
        m_string_start_with_str_p(url, "https://i.imgur.com") ? "blocked" : "dead");
}

// Swaps the host for the next one, false after the last
static bool images_attachments_next_host(m_string_ptr url) {
    for(size_t i = 0; i + 1 < ARRAY_LEN(images_attachments_hosts); i++) {
        const size_t size = strlen(images_attachments_hosts[i]);
        if(strncmp(m_string_get_cstr(url), images_attachments_hosts[i], size) == 0) {
            m_string_replace_at(url, 0, size, images_attachments_hosts[i + 1]);
            return true;
        }
    }
    return false;
}

images_download_step_t images_download_next(const net_response_t* response, m_string_ptr url) {
    switch(response->error) {
    case NET_ERROR_NONE:
        // Redirects aren't followed to avoid straining the forum with failed signed url checks
        if(response->status >= 400) {
            images_dead_url(url);
            return IMAGES_DOWNLOAD_DEAD;
        }
        return response->status >= 300 ? IMAGES_DOWNLOAD_ERROR : IMAGES_DOWNLOAD_SAVE;
    case NET_ERROR_RESOLVE:
    case NET_ERROR_CONNECT:
        if(images_attachments_next_host(url)) {
            return IMAGES_DOWNLOAD_RETRY;
        }
        // Not a dead host, or not a foreign one
        if(response->error != NET_ERROR_RESOLVE || f95zone_is_url(m_string_get_cstr(url))) {
            return IMAGES_DOWNLOAD_ERROR;
        }
        return IMAGES_DOWNLOAD_CHECK_HOST;
    default:
        return IMAGES_DOWNLOAD_ERROR;
    }
}

static bool images_host_resolves(const char* domain) {
    struct addrinfo* info = NULL;
    const bool resolves = getaddrinfo(domain, NULL, NULL, &info) == 0;
    if(info != NULL) {
        freeaddrinfo(info);
    }
    return resolves;
}

bool images_host_is_dead(const char* url) {
    m_string_t domain;
    m_string_init(domain);
    f95zone_url_domain(url, domain);
    const bool dead = images_host_resolves(F95ZONE_DOMAIN) &&
                      !images_host_resolves(m_string_get_cstr(domain));
    m_string_clear(domain);
    return dead;
}
