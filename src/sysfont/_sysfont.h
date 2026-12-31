#pragma once

#include "sysfont.h"

// Implemented once per OS in os.c

#define PFX "Sysfont"

typedef struct sysfont_os_t sysfont_os_t;

typedef struct {
    // BCP 47 language tag, "und-zsye" for emoji
    const char* lang;
    // Must be covered by the font, so unrelated last resort matches are skipped
    uint32_t codepoint;
    sysfont_weight_t weight;
    bool color;
} sysfont_query_t;

// Returns NULL if fonts can't be looked up on this system
sysfont_os_t* sysfont_os_init(void);
void sysfont_os_free(sysfont_os_t* os);

// Finds the font the system prefers for a query, fills path, index, color and embolden
bool sysfont_os_find(sysfont_os_t* os, const sysfont_query_t* query, sysfont_t* font);

// The user's preferred languages, most preferred first
void sysfont_os_locales(m_string_list_t locales);
