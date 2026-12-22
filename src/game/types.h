#pragma once

#include <dcimgui/dcimgui.h>
#include <plat/plat.h>

#include "types/datetime.h"

typedef enum : uint8_t {
    GAME_CATEGORY_GAMES = 1,
    GAME_CATEGORY_ANIMATIONS = 2,
    GAME_CATEGORY_COMICS = 3,
    GAME_CATEGORY_MISC = 4,
} game_category_t;

M_TUPLE_DEF2(game_download_link, (label, m_string_t), (url, m_string_t))
#define M_OPL_game_download_link_t() \
    M_TUPLE_OPLIST(game_download_link, M_OPL_m_string_t(), M_OPL_m_string_t())

M_LIST_DUALF_DEF(game_download_link_list, game_download_link_t)
#define M_OPL_game_download_link_list_t() \
    M_LIST_DUALF_OPLIST(game_download_link_list, M_OPL_game_download_link_t())

M_TUPLE_DEF2(game_download, (text, m_string_t), (links, game_download_link_list_t))
#define M_OPL_game_download_t() \
    M_TUPLE_OPLIST(game_download, M_OPL_m_string_t(), M_OPL_game_download_link_list_t())

M_LIST_DUALF_DEF(game_download_list, game_download_t)
#define M_OPL_game_download_list_t() \
    M_LIST_DUALF_OPLIST(game_download_list, M_OPL_game_download_t())

M_TUPLE_DEF2(
    game_review,
    (user, m_string_t),
    (score, float32_t),
    (message, m_string_t),
    (likes, uint32_t),
    (timestamp, timestamp_t))
#define M_OPL_game_review_t() \
    M_TUPLE_OPLIST(           \
        game_review,          \
        M_OPL_m_string_t(),   \
        M_OPL_float32_t(),    \
        M_OPL_m_string_t(),   \
        M_OPL_uint32_t(),     \
        M_OPL_timestamp_t())

M_LIST_DUALF_DEF(game_review_list, game_review_t)
#define M_OPL_game_review_list_t() M_LIST_DUALF_OPLIST(game_review_list, M_OPL_game_review_t())

typedef enum : uint8_t {
    GAME_STATUS_NORMAL = 1,
    GAME_STATUS_COMPLETED = 2,
    GAME_STATUS_ON_HOLD = 3,
    GAME_STATUS_ABANDONED = 4,
    GAME_STATUS_UNCHECKED = 5,
    GAME_STATUS_CUSTOM = 6,
    GAME_STATUS_UNKNOWN = 7,
    _GAME_STATUS_MAX = 8,
} game_status_t;
typedef struct {
    const char* name;
    ImColor4 color;
    const char* icon;
} game_status_info_t;
extern const game_status_info_t game_status[];

typedef enum : uint16_t {
    GAME_TAG_2D_GAME = 1,
    GAME_TAG_2DCG = 2,
    GAME_TAG_3D_GAME = 3,
    GAME_TAG_3DCG = 4,
    GAME_TAG_ADVENTURE = 5,
    GAME_TAG_AHEGAO = 6,
    GAME_TAG_AI_CG = 140,
    GAME_TAG_ANAL_SEX = 7,
    GAME_TAG_ANIMATED = 8,
    GAME_TAG_ASSET_ADDON = 9,
    GAME_TAG_ASSET_AI_SHOUJO = 10,
    GAME_TAG_ASSET_ANIMAL = 11,
    GAME_TAG_ASSET_ANIMATION = 12,
    GAME_TAG_ASSET_AUDIO = 13,
    GAME_TAG_ASSET_BUNDLE = 14,
    GAME_TAG_ASSET_CHARACTER = 15,
    GAME_TAG_ASSET_CLOTHING = 16,
    GAME_TAG_ASSET_DAZ_GEN1 = 151,
    GAME_TAG_ASSET_DAZ_GEN2 = 141,
    GAME_TAG_ASSET_DAZ_GEN3 = 142,
    GAME_TAG_ASSET_DAZ_GEN8 = 143,
    GAME_TAG_ASSET_DAZ_GEN81 = 144,
    GAME_TAG_ASSET_DAZ_GEN9 = 145,
    GAME_TAG_ASSET_DAZ_M4 = 152,
    GAME_TAG_ASSET_DAZ_V4 = 153,
    GAME_TAG_ASSET_ENVIRONMENT = 17,
    GAME_TAG_ASSET_EXPRESSION = 18,
    GAME_TAG_ASSET_FEMALE = 146,
    GAME_TAG_ASSET_HAIR = 19,
    GAME_TAG_ASSET_HDRI = 20,
    GAME_TAG_ASSET_HONEY_SELECT = 21,
    GAME_TAG_ASSET_HONEY_SELECT2 = 22,
    GAME_TAG_ASSET_KOIKATU = 23,
    GAME_TAG_ASSET_LIGHT = 24,
    GAME_TAG_ASSET_MALE = 147,
    GAME_TAG_ASSET_MORPH = 25,
    GAME_TAG_ASSET_NONBINARY = 148,
    GAME_TAG_ASSET_PLAYHOME = 150,
    GAME_TAG_ASSET_PLUGIN = 26,
    GAME_TAG_ASSET_POSE = 27,
    GAME_TAG_ASSET_PROP = 28,
    GAME_TAG_ASSET_SCENE = 149,
    GAME_TAG_ASSET_SCRIPT = 29,
    GAME_TAG_ASSET_SHADER = 30,
    GAME_TAG_ASSET_TEXTURE = 31,
    GAME_TAG_ASSET_UTILITY = 32,
    GAME_TAG_ASSET_VEHICLE = 33,
    GAME_TAG_BDSM = 34,
    GAME_TAG_BESTIALITY = 35,
    GAME_TAG_BIG_ASS = 36,
    GAME_TAG_BIG_TITS = 37,
    GAME_TAG_BLACKMAIL = 38,
    GAME_TAG_BUKKAKE = 39,
    GAME_TAG_CENSORED = 40,
    GAME_TAG_CHARACTER_CREATION = 41,
    GAME_TAG_CHEATING = 42,
    GAME_TAG_COMBAT = 43,
    GAME_TAG_CORRUPTION = 44,
    GAME_TAG_COSPLAY = 45,
    GAME_TAG_CREAMPIE = 46,
    GAME_TAG_DATING_SIM = 47,
    GAME_TAG_DILF = 48,
    GAME_TAG_DRUGS = 49,
    GAME_TAG_DYSTOPIAN_SETTING = 50,
    GAME_TAG_EXHIBITIONISM = 51,
    GAME_TAG_FANTASY = 52,
    GAME_TAG_FEMALE_PROTAGONIST = 54,
    GAME_TAG_FEMALEDOMINATION = 53,
    GAME_TAG_FOOTJOB = 55,
    GAME_TAG_FURRY = 56,
    GAME_TAG_FUTA_TRANS = 57,
    GAME_TAG_FUTA_TRANS_PROTAGONIST = 58,
    GAME_TAG_GAY = 59,
    GAME_TAG_GRAPHIC_VIOLENCE = 60,
    GAME_TAG_GROPING = 61,
    GAME_TAG_GROUP_SEX = 62,
    GAME_TAG_HANDJOB = 63,
    GAME_TAG_HAREM = 64,
    GAME_TAG_HORROR = 65,
    GAME_TAG_HUMILIATION = 66,
    GAME_TAG_HUMOR = 67,
    GAME_TAG_INCEST = 68,
    GAME_TAG_INTERNAL_VIEW = 69,
    GAME_TAG_INTERRACIAL = 70,
    GAME_TAG_JAPANESE_GAME = 71,
    GAME_TAG_KINETIC_NOVEL = 72,
    GAME_TAG_LACTATION = 73,
    GAME_TAG_LESBIAN = 74,
    GAME_TAG_LOLI = 75,
    GAME_TAG_MALE_PROTAGONIST = 77,
    GAME_TAG_MALEDOMINATION = 76,
    GAME_TAG_MANAGEMENT = 78,
    GAME_TAG_MASTURBATION = 79,
    GAME_TAG_MILF = 80,
    GAME_TAG_MIND_CONTROL = 81,
    GAME_TAG_MOBILE_GAME = 82,
    GAME_TAG_MONSTER = 83,
    GAME_TAG_MONSTER_GIRL = 84,
    GAME_TAG_MULTIPLE_ENDINGS = 85,
    GAME_TAG_MULTIPLE_PENETRATION = 86,
    GAME_TAG_MULTIPLE_PROTAGONIST = 87,
    GAME_TAG_NECROPHILIA = 88,
    GAME_TAG_NO_SEXUAL_CONTENT = 89,
    GAME_TAG_NTR = 90,
    GAME_TAG_ORAL_SEX = 91,
    GAME_TAG_PARANORMAL = 92,
    GAME_TAG_PARODY = 93,
    GAME_TAG_PLATFORMER = 94,
    GAME_TAG_POINT_CLICK = 95,
    GAME_TAG_POSSESSION = 96,
    GAME_TAG_POV = 97,
    GAME_TAG_PREGNANCY = 98,
    GAME_TAG_PROSTITUTION = 99,
    GAME_TAG_PUZZLE = 100,
    GAME_TAG_RAPE = 101,
    GAME_TAG_REAL_PORN = 102,
    GAME_TAG_RELIGION = 103,
    GAME_TAG_ROMANCE = 104,
    GAME_TAG_RPG = 105,
    GAME_TAG_SANDBOX = 106,
    GAME_TAG_SCAT = 107,
    GAME_TAG_SCHOOL_SETTING = 108,
    GAME_TAG_SCI_FI = 109,
    GAME_TAG_SEX_TOYS = 110,
    GAME_TAG_SEXUAL_HARASSMENT = 111,
    GAME_TAG_SHOOTER = 112,
    GAME_TAG_SHOTA = 113,
    GAME_TAG_SIDE_SCROLLER = 114,
    GAME_TAG_SIMULATOR = 115,
    GAME_TAG_SISSIFICATION = 116,
    GAME_TAG_SLAVE = 117,
    GAME_TAG_SLEEP_SEX = 118,
    GAME_TAG_SPANKING = 119,
    GAME_TAG_STRATEGY = 120,
    GAME_TAG_STRIPPING = 121,
    GAME_TAG_SUPERPOWERS = 122,
    GAME_TAG_SWINGING = 123,
    GAME_TAG_TEASING = 124,
    GAME_TAG_TENTACLES = 125,
    GAME_TAG_TEXT_BASED = 126,
    GAME_TAG_TITFUCK = 127,
    GAME_TAG_TRAINER = 128,
    GAME_TAG_TRANSFORMATION = 129,
    GAME_TAG_TRAP = 130,
    GAME_TAG_TURN_BASED_COMBAT = 131,
    GAME_TAG_TWINS = 132,
    GAME_TAG_URINATION = 133,
    GAME_TAG_VAGINAL_SEX = 134,
    GAME_TAG_VIRGIN = 135,
    GAME_TAG_VIRTUAL_REALITY = 136,
    GAME_TAG_VOICED = 137,
    GAME_TAG_VORE = 138,
    GAME_TAG_VOYEURISM = 139,
    GAME_TAG_UNKNOWN = 154,
    _GAME_TAG_MAX = 155,
} game_tag_t;
typedef struct {
    const char* name;
} game_tag_info_t;
extern const game_tag_info_t game_tag[];
// Valid tags sorted by name, like Python sorts them. Python lists unknown last in its tag pickers,
// here it is sorted with the others. Main thread only, sorted on the first call.
size_t game_tags_sorted(const game_tag_t** out);

typedef enum : uint8_t {
    GAME_TIMELINE_EVENT_ADDED = 1,
    GAME_TIMELINE_EVENT_LAUNCHED = 2,
    GAME_TIMELINE_EVENT_FINISHED = 3,
    GAME_TIMELINE_EVENT_INSTALLED = 4,
    GAME_TIMELINE_EVENT_CHANGED_NAME = 5,
    GAME_TIMELINE_EVENT_CHANGED_STATUS = 6,
    GAME_TIMELINE_EVENT_CHANGED_VERSION = 7,
    GAME_TIMELINE_EVENT_CHANGED_DEVELOPER = 8,
    GAME_TIMELINE_EVENT_CHANGED_TYPE = 9,
    GAME_TIMELINE_EVENT_TAGS_ADDED = 10,
    GAME_TIMELINE_EVENT_TAGS_REMOVED = 11,
    GAME_TIMELINE_EVENT_SCORE_INCREASED = 12,
    GAME_TIMELINE_EVENT_SCORE_DECREASED = 13,
    GAME_TIMELINE_EVENT_RECHECK_EXPIRED = 14, // Unused
    GAME_TIMELINE_EVENT_RECHECK_USER_REQ = 15,
    _GAME_TIMELINE_EVENT_MAX = 16,
} game_timeline_event_type_t;
#define M_OPL_game_timeline_event_type_t() M_INT_OPLIST(uint8_t)
typedef struct {
    const char* name;
    const char* icon;
    uint8_t args_min;
    const char* template;
} game_timeline_event_type_info_t;
extern const game_timeline_event_type_info_t game_timeline_event_type[];

static inline bool game_timeline_event_type_is_valid(int64_t type) {
    return type > 0 && type < _GAME_TIMELINE_EVENT_MAX;
}

M_TUPLE_DEF2(
    game_timeline_event,
    (type, game_timeline_event_type_t),
    (timestamp, timestamp_t),
    (arguments, m_string_list_t))
#define M_OPL_game_timeline_event_t()       \
    M_TUPLE_OPLIST(                         \
        game_timeline_event,                \
        M_OPL_game_timeline_event_type_t(), \
        M_OPL_timestamp_t(),                \
        M_OPL_m_string_list_t())

// The template filled with the arguments, missing ones are shown as ? like Python
void game_timeline_event_format(const game_timeline_event_t* event, m_string_ptr out);

M_LIST_DUALF_DEF(game_timeline_event_list, game_timeline_event_t)
#define M_OPL_game_timeline_event_list_t() \
    M_LIST_DUALF_OPLIST(game_timeline_event_list, M_OPL_game_timeline_event_t())

typedef enum {
    GAME_TYPE_ADRIFT = 2,
    GAME_TYPE_FLASH = 4,
    GAME_TYPE_GODOT = 31,
    GAME_TYPE_HTML = 5,
    GAME_TYPE_JAVA = 6,
    GAME_TYPE_OTHERS = 9,
    GAME_TYPE_QSP = 10,
    GAME_TYPE_RAGS = 11,
    GAME_TYPE_RENPY = 14,
    GAME_TYPE_RPGM = 13,
    GAME_TYPE_TADS = 16,
    GAME_TYPE_UNITY = 19,
    GAME_TYPE_UNREAL_ENG = 20,
    GAME_TYPE_WEBGL = 21,
    GAME_TYPE_WOLF_RPG = 22,
    GAME_TYPE_GIF = 25,
    GAME_TYPE_VIDEO = 29,
    GAME_TYPE_CG = 30,
    GAME_TYPE_COMICS = 24,
    GAME_TYPE_MANGA = 26,
    GAME_TYPE_PINUP = 27,
    GAME_TYPE_CHEAT_MOD = 3,
    GAME_TYPE_MOD = 8,
    GAME_TYPE_README = 12,
    GAME_TYPE_REQUEST = 15,
    GAME_TYPE_TOOL = 17,
    GAME_TYPE_TUTORIAL = 18,
    GAME_TYPE_MISC = 1,
    GAME_TYPE_UNCHECKED = 23,
    GAME_TYPE_UNKNOWN = 32,
    _GAME_TYPE_MAX = 33,
} game_type_t;
typedef struct {
    const char* name;
    ImColor4 color;
    game_category_t category;
} game_type_info_t;
extern const game_type_info_t game_type[];
extern const game_type_t game_types_ordered[];
extern const size_t game_types_ordered_count;
extern const char* const game_category_name[];

// Ids have gaps, so check the table too
static inline bool game_type_is_valid(int64_t type) {
    return type > 0 && type < _GAME_TYPE_MAX && game_type[type].name != NULL;
}
