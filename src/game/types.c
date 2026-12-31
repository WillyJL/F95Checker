#include "types.h"

#include <fonts/mdi.h>

const game_status_info_t game_status[] = {
    [GAME_STATUS_NORMAL] =
        {
            .name = "Normal",
            .color = {0.95f, 0.95f, 0.95f, 1.0f},
            .icon = mdi_lightning_bolt_circle,
        },
    [GAME_STATUS_COMPLETED] =
        {
            .name = "Completed",
            .color = {0.0f, 0.87f, 0.0f, 1.0f},
            .icon = mdi_checkbox_marked_circle,
        },
    [GAME_STATUS_ON_HOLD] =
        {
            .name = "OnHold",
            .color = {0.0f, 0.5f, 0.95f, 1.0f},
            .icon = mdi_pause_circle,
        },
    [GAME_STATUS_ABANDONED] =
        {
            .name = "Abandoned",
            .color = {0.87f, 0.2f, 0.2f, 1.0f},
            .icon = mdi_close_circle,
        },
    [GAME_STATUS_UNCHECKED] =
        {
            .name = "Unchecked",
            .color = {0.5f, 0.5f, 0.5f, 1.0f},
            .icon = mdi_alert_circle,
        },
    [GAME_STATUS_CUSTOM] =
        {
            .name = "Custom",
            .color = {0.95f, 0.5f, 0.0f, 1.0f},
            .icon = mdi_dots_horizontal_circle,
        },
    [GAME_STATUS_UNKNOWN] =
        {
            .name = "Unknown",
            .color = {0.5f, 0.5f, 0.5f, 1.0f},
            .icon = mdi_alert_circle,
        },
};

const game_tag_info_t game_tag[] = {
    [GAME_TAG_2D_GAME] = {.name = "2d game"},
    [GAME_TAG_2DCG] = {.name = "2dcg"},
    [GAME_TAG_3D_GAME] = {.name = "3d game"},
    [GAME_TAG_3DCG] = {.name = "3dcg"},
    [GAME_TAG_ADVENTURE] = {.name = "adventure"},
    [GAME_TAG_AHEGAO] = {.name = "ahegao"},
    [GAME_TAG_AI_CG] = {.name = "ai cg"},
    [GAME_TAG_ANAL_SEX] = {.name = "anal sex"},
    [GAME_TAG_ANIMATED] = {.name = "animated"},
    [GAME_TAG_ASSET_ADDON] = {.name = "asset-addon"},
    [GAME_TAG_ASSET_AI_SHOUJO] = {.name = "asset-ai-shoujo"},
    [GAME_TAG_ASSET_ANIMAL] = {.name = "asset-animal"},
    [GAME_TAG_ASSET_ANIMATION] = {.name = "asset-animation"},
    [GAME_TAG_ASSET_AUDIO] = {.name = "asset-audio"},
    [GAME_TAG_ASSET_BUNDLE] = {.name = "asset-bundle"},
    [GAME_TAG_ASSET_CHARACTER] = {.name = "asset-character"},
    [GAME_TAG_ASSET_CLOTHING] = {.name = "asset-clothing"},
    [GAME_TAG_ASSET_DAZ_GEN1] = {.name = "asset-daz-gen1"},
    [GAME_TAG_ASSET_DAZ_GEN2] = {.name = "asset-daz-gen2"},
    [GAME_TAG_ASSET_DAZ_GEN3] = {.name = "asset-daz-gen3"},
    [GAME_TAG_ASSET_DAZ_GEN8] = {.name = "asset-daz-gen8"},
    [GAME_TAG_ASSET_DAZ_GEN81] = {.name = "asset-daz-gen81"},
    [GAME_TAG_ASSET_DAZ_GEN9] = {.name = "asset-daz-gen9"},
    [GAME_TAG_ASSET_DAZ_M4] = {.name = "asset-daz-m4"},
    [GAME_TAG_ASSET_DAZ_V4] = {.name = "asset-daz-v4"},
    [GAME_TAG_ASSET_ENVIRONMENT] = {.name = "asset-environment"},
    [GAME_TAG_ASSET_EXPRESSION] = {.name = "asset-expression"},
    [GAME_TAG_ASSET_FEMALE] = {.name = "asset-female"},
    [GAME_TAG_ASSET_HAIR] = {.name = "asset-hair"},
    [GAME_TAG_ASSET_HDRI] = {.name = "asset-hdri"},
    [GAME_TAG_ASSET_HONEY_SELECT] = {.name = "asset-honey-select"},
    [GAME_TAG_ASSET_HONEY_SELECT2] = {.name = "asset-honey-select2"},
    [GAME_TAG_ASSET_KOIKATU] = {.name = "asset-koikatu"},
    [GAME_TAG_ASSET_LIGHT] = {.name = "asset-light"},
    [GAME_TAG_ASSET_MALE] = {.name = "asset-male"},
    [GAME_TAG_ASSET_MORPH] = {.name = "asset-morph"},
    [GAME_TAG_ASSET_NONBINARY] = {.name = "asset-nonbinary"},
    [GAME_TAG_ASSET_PLAYHOME] = {.name = "asset-playhome"},
    [GAME_TAG_ASSET_PLUGIN] = {.name = "asset-plugin"},
    [GAME_TAG_ASSET_POSE] = {.name = "asset-pose"},
    [GAME_TAG_ASSET_PROP] = {.name = "asset-prop"},
    [GAME_TAG_ASSET_SCENE] = {.name = "asset-scene"},
    [GAME_TAG_ASSET_SCRIPT] = {.name = "asset-script"},
    [GAME_TAG_ASSET_SHADER] = {.name = "asset-shader"},
    [GAME_TAG_ASSET_TEXTURE] = {.name = "asset-texture"},
    [GAME_TAG_ASSET_UTILITY] = {.name = "asset-utility"},
    [GAME_TAG_ASSET_VEHICLE] = {.name = "asset-vehicle"},
    [GAME_TAG_BDSM] = {.name = "bdsm"},
    [GAME_TAG_BESTIALITY] = {.name = "bestiality"},
    [GAME_TAG_BIG_ASS] = {.name = "big ass"},
    [GAME_TAG_BIG_TITS] = {.name = "big tits"},
    [GAME_TAG_BLACKMAIL] = {.name = "blackmail"},
    [GAME_TAG_BUKKAKE] = {.name = "bukkake"},
    [GAME_TAG_CENSORED] = {.name = "censored"},
    [GAME_TAG_CHARACTER_CREATION] = {.name = "character creation"},
    [GAME_TAG_CHEATING] = {.name = "cheating"},
    [GAME_TAG_COMBAT] = {.name = "combat"},
    [GAME_TAG_CORRUPTION] = {.name = "corruption"},
    [GAME_TAG_COSPLAY] = {.name = "cosplay"},
    [GAME_TAG_CREAMPIE] = {.name = "creampie"},
    [GAME_TAG_DATING_SIM] = {.name = "dating sim"},
    [GAME_TAG_DILF] = {.name = "dilf"},
    [GAME_TAG_DRUGS] = {.name = "drugs"},
    [GAME_TAG_DYSTOPIAN_SETTING] = {.name = "dystopian setting"},
    [GAME_TAG_EXHIBITIONISM] = {.name = "exhibitionism"},
    [GAME_TAG_FANTASY] = {.name = "fantasy"},
    [GAME_TAG_FEMALE_PROTAGONIST] = {.name = "female protagonist"},
    [GAME_TAG_FEMALEDOMINATION] = {.name = "female domination"},
    [GAME_TAG_FOOTJOB] = {.name = "footjob"},
    [GAME_TAG_FURRY] = {.name = "furry"},
    [GAME_TAG_FUTA_TRANS] = {.name = "futa/trans"},
    [GAME_TAG_FUTA_TRANS_PROTAGONIST] = {.name = "futa/trans protagonist"},
    [GAME_TAG_GAY] = {.name = "gay"},
    [GAME_TAG_GRAPHIC_VIOLENCE] = {.name = "graphic violence"},
    [GAME_TAG_GROPING] = {.name = "groping"},
    [GAME_TAG_GROUP_SEX] = {.name = "group sex"},
    [GAME_TAG_HANDJOB] = {.name = "handjob"},
    [GAME_TAG_HAREM] = {.name = "harem"},
    [GAME_TAG_HORROR] = {.name = "horror"},
    [GAME_TAG_HUMILIATION] = {.name = "humiliation"},
    [GAME_TAG_HUMOR] = {.name = "humor"},
    [GAME_TAG_INCEST] = {.name = "incest"},
    [GAME_TAG_INTERNAL_VIEW] = {.name = "internal view"},
    [GAME_TAG_INTERRACIAL] = {.name = "interracial"},
    [GAME_TAG_JAPANESE_GAME] = {.name = "japanese game"},
    [GAME_TAG_KINETIC_NOVEL] = {.name = "kinetic novel"},
    [GAME_TAG_LACTATION] = {.name = "lactation"},
    [GAME_TAG_LESBIAN] = {.name = "lesbian"},
    [GAME_TAG_LOLI] = {.name = "loli"},
    [GAME_TAG_MALE_PROTAGONIST] = {.name = "male protagonist"},
    [GAME_TAG_MALEDOMINATION] = {.name = "male domination"},
    [GAME_TAG_MANAGEMENT] = {.name = "management"},
    [GAME_TAG_MASTURBATION] = {.name = "masturbation"},
    [GAME_TAG_MILF] = {.name = "milf"},
    [GAME_TAG_MIND_CONTROL] = {.name = "mind control"},
    [GAME_TAG_MOBILE_GAME] = {.name = "mobile game"},
    [GAME_TAG_MONSTER] = {.name = "monster"},
    [GAME_TAG_MONSTER_GIRL] = {.name = "monster girl"},
    [GAME_TAG_MULTIPLE_ENDINGS] = {.name = "multiple endings"},
    [GAME_TAG_MULTIPLE_PENETRATION] = {.name = "multiple penetration"},
    [GAME_TAG_MULTIPLE_PROTAGONIST] = {.name = "multiple protagonist"},
    [GAME_TAG_NECROPHILIA] = {.name = "necrophilia"},
    [GAME_TAG_NO_SEXUAL_CONTENT] = {.name = "no sexual content"},
    [GAME_TAG_NTR] = {.name = "netorare"},
    [GAME_TAG_ORAL_SEX] = {.name = "oral sex"},
    [GAME_TAG_PARANORMAL] = {.name = "paranormal"},
    [GAME_TAG_PARODY] = {.name = "parody"},
    [GAME_TAG_PLATFORMER] = {.name = "platformer"},
    [GAME_TAG_POINT_CLICK] = {.name = "point & click"},
    [GAME_TAG_POSSESSION] = {.name = "possession"},
    [GAME_TAG_POV] = {.name = "pov"},
    [GAME_TAG_PREGNANCY] = {.name = "pregnancy"},
    [GAME_TAG_PROSTITUTION] = {.name = "prostitution"},
    [GAME_TAG_PUZZLE] = {.name = "puzzle"},
    [GAME_TAG_RAPE] = {.name = "rape"},
    [GAME_TAG_REAL_PORN] = {.name = "real porn"},
    [GAME_TAG_RELIGION] = {.name = "religion"},
    [GAME_TAG_ROMANCE] = {.name = "romance"},
    [GAME_TAG_RPG] = {.name = "rpg"},
    [GAME_TAG_SANDBOX] = {.name = "sandbox"},
    [GAME_TAG_SCAT] = {.name = "scat"},
    [GAME_TAG_SCHOOL_SETTING] = {.name = "school setting"},
    [GAME_TAG_SCI_FI] = {.name = "sci-fi"},
    [GAME_TAG_SEX_TOYS] = {.name = "sex toys"},
    [GAME_TAG_SEXUAL_HARASSMENT] = {.name = "sexual harassment"},
    [GAME_TAG_SHOOTER] = {.name = "shooter"},
    [GAME_TAG_SHOTA] = {.name = "shota"},
    [GAME_TAG_SIDE_SCROLLER] = {.name = "side-scroller"},
    [GAME_TAG_SIMULATOR] = {.name = "simulator"},
    [GAME_TAG_SISSIFICATION] = {.name = "sissification"},
    [GAME_TAG_SLAVE] = {.name = "slave"},
    [GAME_TAG_SLEEP_SEX] = {.name = "sleep sex"},
    [GAME_TAG_SPANKING] = {.name = "spanking"},
    [GAME_TAG_STRATEGY] = {.name = "strategy"},
    [GAME_TAG_STRIPPING] = {.name = "stripping"},
    [GAME_TAG_SUPERPOWERS] = {.name = "superpowers"},
    [GAME_TAG_SWINGING] = {.name = "swinging"},
    [GAME_TAG_TEASING] = {.name = "teasing"},
    [GAME_TAG_TENTACLES] = {.name = "tentacles"},
    [GAME_TAG_TEXT_BASED] = {.name = "text based"},
    [GAME_TAG_TITFUCK] = {.name = "titfuck"},
    [GAME_TAG_TRAINER] = {.name = "trainer"},
    [GAME_TAG_TRANSFORMATION] = {.name = "transformation"},
    [GAME_TAG_TRAP] = {.name = "trap"},
    [GAME_TAG_TURN_BASED_COMBAT] = {.name = "turn based combat"},
    [GAME_TAG_TWINS] = {.name = "twins"},
    [GAME_TAG_URINATION] = {.name = "urination"},
    [GAME_TAG_VAGINAL_SEX] = {.name = "vaginal sex"},
    [GAME_TAG_VIRGIN] = {.name = "virgin"},
    [GAME_TAG_VIRTUAL_REALITY] = {.name = "virtual reality"},
    [GAME_TAG_VOICED] = {.name = "voiced"},
    [GAME_TAG_VORE] = {.name = "vore"},
    [GAME_TAG_VOYEURISM] = {.name = "voyeurism"},
    [GAME_TAG_UNKNOWN] = {.name = "unknown"},
};

static int game_tags_sorted_cmp(const void* a, const void* b) {
    return strcmp(game_tag[*(const game_tag_t*)a].name, game_tag[*(const game_tag_t*)b].name);
}

size_t game_tags_sorted(const game_tag_t** out) {
    static game_tag_t sorted[_GAME_TAG_MAX];
    static size_t count = 0;
    if(count == 0) {
        for(game_tag_t tag = 1; tag < _GAME_TAG_MAX; tag++) {
            if(game_tag[tag].name == NULL) continue;
            sorted[count++] = tag;
        }
        qsort(sorted, count, sizeof(sorted[0]), game_tags_sorted_cmp);
    }
    *out = sorted;
    return count;
}

const game_timeline_event_type_info_t game_timeline_event_type[] = {
    [GAME_TIMELINE_EVENT_ADDED] =
        {
            .name = "Added",
            .icon = mdi_alert_decagram,
            .args_min = 0,
            .template = "Added to the library",
        },
    [GAME_TIMELINE_EVENT_LAUNCHED] =
        {
            .name = "Launched",
            .icon = mdi_play,
            .args_min = 1,
            .template = "Launched {}",
        },
    [GAME_TIMELINE_EVENT_FINISHED] =
        {
            .name = "Finished",
            .icon = mdi_flag_checkered,
            .args_min = 1,
            .template = "Finished {}",
        },
    [GAME_TIMELINE_EVENT_INSTALLED] =
        {
            .name = "Installed",
            .icon = mdi_download,
            .args_min = 1,
            .template = "Installed {}",
        },
    [GAME_TIMELINE_EVENT_CHANGED_NAME] =
        {
            .name = "Changed name",
            .icon = mdi_spellcheck,
            .args_min = 2,
            .template = "Name changed from \"{}\" to \"{}\"",
        },
    [GAME_TIMELINE_EVENT_CHANGED_STATUS] =
        {
            .name = "Changed status",
            .icon = mdi_lightning_bolt,
            .args_min = 2,
            .template = "Status changed from \"{}\" to \"{}\"",
        },
    [GAME_TIMELINE_EVENT_CHANGED_VERSION] =
        {
            .name = "Changed version",
            .icon = mdi_star,
            .args_min = 2,
            .template = "Version changed from \"{}\" to \"{}\"",
        },
    [GAME_TIMELINE_EVENT_CHANGED_DEVELOPER] =
        {
            .name = "Changed developer",
            .icon = mdi_account,
            .args_min = 2,
            .template = "Developer changed from \"{}\" to \"{}\"",
        },
    [GAME_TIMELINE_EVENT_CHANGED_TYPE] =
        {
            .name = "Changed type",
            .icon = mdi_shape,
            .args_min = 2,
            .template = "Type changed from \"{}\" to \"{}\"",
        },
    [GAME_TIMELINE_EVENT_TAGS_ADDED] =
        {
            .name = "Tags added",
            .icon = mdi_tag_plus,
            .args_min = 1,
            .template = "Tags were added: {}",
        },
    [GAME_TIMELINE_EVENT_TAGS_REMOVED] =
        {
            .name = "Tags removed",
            .icon = mdi_tag_minus,
            .args_min = 1,
            .template = "Tags were removed: {}",
        },
    [GAME_TIMELINE_EVENT_SCORE_INCREASED] =
        {
            .name = "Score increased",
            .icon = mdi_thumb_up,
            .args_min = 4,
            .template = "Forum score increased from {} ({}) to {} ({})",
        },
    [GAME_TIMELINE_EVENT_SCORE_DECREASED] =
        {
            .name = "Score decreased",
            .icon = mdi_thumb_down,
            .args_min = 4,
            .template = "Forum score decreased from {} ({}) to {} ({})",
        },
    [GAME_TIMELINE_EVENT_RECHECK_EXPIRED] =
        {
            .name = "Recheck expired",
            .icon = mdi_timer_sync,
            .args_min = 1,
            .template =
                "Forcefully performed a full recheck because game has remained idle for {} day(s)",
        },
    [GAME_TIMELINE_EVENT_RECHECK_USER_REQ] =
        {
            .name = "Recheck requested",
            .icon = mdi_reload_alert,
            .args_min = 0,
            .template = "Forcefully performed a full recheck requested by user",
        },
};

const game_type_info_t game_type[] = {
    [GAME_TYPE_ADRIFT] =
        {
            .name = "ADRIFT",
            .color = {0.129f, 0.588f, 0.953f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_FLASH] =
        {
            .name = "Flash",
            .color = {0.38f, 0.38f, 0.38f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_GODOT] =
        {
            .name = "Godot",
            .color = {0.0118f, 0.663f, 0.957f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_HTML] =
        {
            .name = "HTML",
            .color = {0.408f, 0.624f, 0.22f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_JAVA] =
        {
            .name = "Java",
            .color = {0.322f, 0.651f, 0.69f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_OTHERS] =
        {
            .name = "Others",
            .color = {0.545f, 0.765f, 0.29f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_QSP] =
        {
            .name = "QSP",
            .color = {0.827f, 0.184f, 0.184f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_RAGS] =
        {
            .name = "RAGS",
            .color = {1.0f, 0.596f, 0.0f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_RENPY] =
        {
            .name = "RenPy",
            .color = {0.69f, 0.412f, 0.91f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_RPGM] =
        {
            .name = "RPGM",
            .color = {0.129f, 0.588f, 0.953f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_TADS] =
        {
            .name = "Tads",
            .color = {0.129f, 0.588f, 0.953f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_UNITY] =
        {
            .name = "Unity",
            .color = {0.996f, 0.349f, 0.00392f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_UNREAL_ENG] =
        {
            .name = "Unreal Eng",
            .color = {0.051f, 0.278f, 0.631f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_WEBGL] =
        {
            .name = "WebGL",
            .color = {0.996f, 0.349f, 0.00392f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_WOLF_RPG] =
        {
            .name = "Wolf RPG",
            .color = {0.298f, 0.686f, 0.314f, 1.0f},
            .category = GAME_CATEGORY_GAMES,
        },
    [GAME_TYPE_GIF] =
        {
            .name = "GIF",
            .color = {0.0118f, 0.663f, 0.957f, 1.0f},
            .category = GAME_CATEGORY_ANIMATIONS,
        },
    [GAME_TYPE_VIDEO] =
        {
            .name = "Video",
            .color = {1.0f, 0.596f, 0.0f, 1.0f},
            .category = GAME_CATEGORY_ANIMATIONS,
        },
    [GAME_TYPE_CG] =
        {
            .name = "CG",
            .color = {0.875f, 0.796f, 0.216f, 1.0f},
            .category = GAME_CATEGORY_COMICS,
        },
    [GAME_TYPE_COMICS] =
        {
            .name = "Comics",
            .color = {1.0f, 0.596f, 0.0f, 1.0f},
            .category = GAME_CATEGORY_COMICS,
        },
    [GAME_TYPE_MANGA] =
        {
            .name = "Manga",
            .color = {0.0588f, 0.698f, 0.988f, 1.0f},
            .category = GAME_CATEGORY_COMICS,
        },
    [GAME_TYPE_PINUP] =
        {
            .name = "Pinup",
            .color = {0.129f, 0.588f, 0.953f, 1.0f},
            .category = GAME_CATEGORY_COMICS,
        },
    [GAME_TYPE_CHEAT_MOD] =
        {
            .name = "Cheat Mod",
            .color = {0.827f, 0.184f, 0.184f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_MOD] =
        {
            .name = "Mod",
            .color = {0.729f, 0.271f, 0.271f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_README] =
        {
            .name = "README",
            .color = {0.863f, 0.0784f, 0.235f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_REQUEST] =
        {
            .name = "Request",
            .color = {0.827f, 0.184f, 0.184f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_TOOL] =
        {
            .name = "Tool",
            .color = {0.925f, 0.333f, 0.333f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_TUTORIAL] =
        {
            .name = "Tutorial",
            .color = {0.925f, 0.333f, 0.333f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_MISC] =
        {
            .name = "Misc",
            .color = {0.722f, 0.69f, 0.0471f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_UNCHECKED] =
        {
            .name = "Unchecked",
            .color = {0.224f, 0.224f, 0.224f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
    [GAME_TYPE_UNKNOWN] =
        {
            .name = "Unknown",
            .color = {0.224f, 0.224f, 0.224f, 1.0f},
            .category = GAME_CATEGORY_MISC,
        },
};

// In Python's order, grouped by category
const game_type_t game_types_ordered[] = {
    GAME_TYPE_ADRIFT,     GAME_TYPE_FLASH,     GAME_TYPE_GODOT,    GAME_TYPE_HTML,
    GAME_TYPE_JAVA,       GAME_TYPE_OTHERS,    GAME_TYPE_QSP,      GAME_TYPE_RAGS,
    GAME_TYPE_RENPY,      GAME_TYPE_RPGM,      GAME_TYPE_TADS,     GAME_TYPE_UNITY,
    GAME_TYPE_UNREAL_ENG, GAME_TYPE_WEBGL,     GAME_TYPE_WOLF_RPG, GAME_TYPE_GIF,
    GAME_TYPE_VIDEO,      GAME_TYPE_CG,        GAME_TYPE_COMICS,   GAME_TYPE_MANGA,
    GAME_TYPE_PINUP,      GAME_TYPE_CHEAT_MOD, GAME_TYPE_MOD,      GAME_TYPE_README,
    GAME_TYPE_REQUEST,    GAME_TYPE_TOOL,      GAME_TYPE_TUTORIAL, GAME_TYPE_MISC,
    GAME_TYPE_UNCHECKED,  GAME_TYPE_UNKNOWN,
};
const size_t game_types_ordered_count = ARRAY_LEN(game_types_ordered);

const char* const game_category_name[] = {
    [GAME_CATEGORY_GAMES] = "Games",
    [GAME_CATEGORY_ANIMATIONS] = "Animations",
    [GAME_CATEGORY_COMICS] = "Comics",
    [GAME_CATEGORY_MISC] = "Misc",
};

void game_timeline_event_format(const game_timeline_event_t* event, m_string_ptr out) {
    m_string_reset(out);
    m_string_list_it_t arg;
    m_string_list_it(arg, (*event)->arguments);
    for(const char* c = game_timeline_event_type[(*event)->type].template; *c != '\0'; c++) {
        if(c[0] != '{' || c[1] != '}') {
            m_string_push_back(out, *c);
            continue;
        }
        c++;
        if(m_string_list_end_p(arg)) {
            m_string_push_back(out, '?');
        } else {
            m_string_cat(out, *m_string_list_cref(arg));
            m_string_list_next(arg);
        }
    }
}
