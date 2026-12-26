#pragma once

#include <plat/plat.h>

#define DOWNLOADS_SPEED_SAMPLES (32)
// Seconds the speed is averaged over
#define DOWNLOADS_SPEED_WINDOW  (5.0)

// Rolling average of how fast a download goes, times are in seconds
typedef struct {
    float64_t times[DOWNLOADS_SPEED_SAMPLES];
    int64_t positions[DOWNLOADS_SPEED_SAMPLES];
    size_t count;
    // Index of the newest sample
    size_t newest;
    int64_t position;
} downloads_speed_t;

void downloads_speed_reset(downloads_speed_t* speed, float64_t now, int64_t position);
void downloads_speed_add(downloads_speed_t* speed, float64_t now, int64_t position);
// In bytes per second, falls while no data arrives
float64_t downloads_speed_get(const downloads_speed_t* speed, float64_t now);
