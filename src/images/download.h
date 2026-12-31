#pragma once

#include <plat/plat.h>

#include "net/net.h"

// Cover and preview downloads, like Python's download_image()

typedef enum : uint8_t {
    // Save the body for the url
    IMAGES_DOWNLOAD_SAVE,
    // Gone, the url was changed to "dead" or "blocked" and there is nothing to save
    IMAGES_DOWNLOAD_DEAD,
    // Try again with the url changed to the next F95zone attachments host
    IMAGES_DOWNLOAD_RETRY,
    // The host doesn't resolve, use images_host_is_dead() to know if it's gone or offline
    IMAGES_DOWNLOAD_CHECK_HOST,
    // Show the response's error
    IMAGES_DOWNLOAD_ERROR,
} images_download_step_t;

// Requests to these are limited like Python
bool images_is_attachments_url(const char* url);

// What to do with the response of a request for url, which is changed as noted for each step
images_download_step_t images_download_next(const net_response_t* response, m_string_ptr url);

// Blocking DNS lookups. The url's host is dead if F95zone resolves but it doesn't, otherwise the
// connection could be down.
bool images_host_is_dead(const char* url);

// For a dead image like Python
void images_dead_url(m_string_ptr url);
