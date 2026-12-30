// Remove imgui.h defines before dcimgui.h re-defines them
#undef IMGUI_CHECKVERSION
#undef IM_ALLOC
#undef IM_FREE

#ifdef __cplusplus
extern "C" {
#endif
// Debug log lines in our log instead of printed as they are, in dcimgui_log.c
void dcimgui_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#ifndef NDEBUG
// Crashes like M_ASSERT() and plat_assert(), in dcimgui_assert.c. Compiled out in release builds,
// where recoverable errors are only logged.
__attribute__((noreturn)) void dcimgui_assert_fail(
    const char* expr,
    const char* file,
    int line,
    const char* func);
#endif
#ifdef __cplusplus
}
#endif
#define IMGUI_DEBUG_PRINTF(_FMT, ...) dcimgui_log(_FMT, __VA_ARGS__)
#ifndef NDEBUG
#define IM_ASSERT(_EXPR) \
    ((_EXPR) ? (void)0 : dcimgui_assert_fail(#_EXPR, __FILE__, __LINE__, __func__))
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
