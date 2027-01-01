// Remove imgui.h defines before dcimgui.h re-defines them
#undef IMGUI_CHECKVERSION
#undef IM_ALLOC
#undef IM_FREE

#ifdef __cplusplus
extern "C" {
#endif
// Debug log lines in our log instead of printed as they are, in dcimgui_log.c
void dcimgui_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// The last error line logged, like "In window 'Name': Missing End()", empty if none
const char* dcimgui_log_last_error(void);
// Crashes like M_ASSERT() and plat_assert(), in dcimgui_assert.c
__attribute__((noreturn)) void dcimgui_assert_fail(
    const char* expr,
    const char* file,
    int line,
    const char* func);
#ifdef __cplusplus
}
#endif
#define IMGUI_DEBUG_PRINTF(_FMT, ...) dcimgui_log(_FMT, __VA_ARGS__)
#ifndef NDEBUG
#define IM_ASSERT(_EXPR) \
    ((_EXPR) ? (void)0 : dcimgui_assert_fail(#_EXPR, __FILE__, __LINE__, __func__))
#else
// Asserts are compiled out, but user errors are always checked to recover from them, so crashing on
// them instead costs nothing. Same as the defaults with IM_ASSERT(), only used in imgui's own C++.
#define DCIMGUI_USER_ERROR(_EXPR, _MSG)                                                  \
    do {                                                                                 \
        if(ImGui::ErrorLog(_MSG)) {                                                      \
            dcimgui_assert_fail("(" #_EXPR ") && " #_MSG, __FILE__, __LINE__, __func__); \
        }                                                                                \
    } while(0)
#define IM_ASSERT_USER_ERROR(_EXPR, _MSG)    \
    do {                                     \
        if(!(_EXPR)) {                       \
            DCIMGUI_USER_ERROR(_EXPR, _MSG); \
        }                                    \
    } while(0)
#define IM_ASSERT_USER_ERROR_RET(_EXPR, _MSG) \
    do {                                      \
        if(!(_EXPR)) {                        \
            DCIMGUI_USER_ERROR(_EXPR, _MSG);  \
            return;                           \
        }                                     \
    } while(0)
#define IM_ASSERT_USER_ERROR_RETV(_EXPR, _RETV, _MSG) \
    do {                                              \
        if(!(_EXPR)) {                                \
            DCIMGUI_USER_ERROR(_EXPR, _MSG);          \
            return _RETV;                             \
        }                                             \
    } while(0)
#endif

// 32-bit characters for drawing
#define IMGUI_USE_WCHAR32 (1)

// FreeType instead of stb_truetype, for color emoji and better hinting
#define IMGUI_ENABLE_FREETYPE

// Mark all items with conflicting ids, not just hovered ones. Slower, so only in debug builds.
#ifndef NDEBUG
#define IMGUI_DEBUG_HIGHLIGHT_ALL_ID_CONFLICTS
#endif

// Max amount of items for ListClipper before 32bit int coordinates cause issues
#define IMGUI_LISTCLIPPER_MAX (1'000'000)

// ImVec4 alias to distinguish color types without wrapping in ImColor
#ifndef __cplusplus
typedef struct ImVec4_t ImColor4;
#define ImGui_PushStyleColor4 ImGui_PushStyleColorImVec4

// Define OPLIST for use with M*LIB types
#define M_OPL_ImColor4() M_POD_OPLIST
#endif
