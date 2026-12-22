#pragma once

#include "app.h"

// Applies connection settings to new requests
void app_net_configure(app_t* app);

void app_refresh_init(app_t* app);
// After the requests are done
void app_refresh_free(app_t* app);
