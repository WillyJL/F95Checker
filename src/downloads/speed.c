#include "speed.h"

// Samples are spaced out so they span more than the window
#define DOWNLOADS_SPEED_INTERVAL (DOWNLOADS_SPEED_WINDOW * 1.5 / DOWNLOADS_SPEED_SAMPLES)

void downloads_speed_reset(downloads_speed_t* speed, float64_t now, int64_t position) {
    speed->times[0] = now;
    speed->positions[0] = position;
    speed->count = 1;
    speed->newest = 0;
    speed->position = position;
}

void downloads_speed_add(downloads_speed_t* speed, float64_t now, int64_t position) {
    speed->position = position;
    if(now - speed->times[speed->newest] < DOWNLOADS_SPEED_INTERVAL) return;
    speed->newest = (speed->newest + 1) % DOWNLOADS_SPEED_SAMPLES;
    speed->times[speed->newest] = now;
    speed->positions[speed->newest] = position;
    speed->count = MIN(speed->count + 1, (size_t)DOWNLOADS_SPEED_SAMPLES);
}

float64_t downloads_speed_get(const downloads_speed_t* speed, float64_t now) {
    if(speed->count == 0) return 0.0;
    // Newest sample from before the window, or the oldest one when they don't go back that far
    size_t base = (speed->newest + DOWNLOADS_SPEED_SAMPLES - (speed->count - 1)) %
                  DOWNLOADS_SPEED_SAMPLES;
    for(size_t i = 0; i < speed->count; i++) {
        const size_t index = (speed->newest + DOWNLOADS_SPEED_SAMPLES - i) %
                             DOWNLOADS_SPEED_SAMPLES;
        if(now - speed->times[index] >= DOWNLOADS_SPEED_WINDOW) {
            base = index;
            break;
        }
    }
    const float64_t elapsed = now - speed->times[base];
    if(elapsed <= 0.0) return 0.0;
    return (float64_t)(speed->position - speed->positions[base]) / elapsed;
}
