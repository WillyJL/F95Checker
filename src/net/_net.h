#pragma once

#include "net.h"

#include <curl/curl.h>

#define PFX "Net"

// Mozilla's certificates, PEM
extern const uint8_t net_ca_bundle[];
extern const size_t net_ca_bundle_size;

// Certificates provided by the system, NULL if there are none
const char* net_ca_system_path();

// Escapes what is not allowed in a url and leaves the rest as is, including existing escapes
void net_url_escape(m_string_ptr escaped, const char* url);
