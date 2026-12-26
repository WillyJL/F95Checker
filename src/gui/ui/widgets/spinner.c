#include "../_ui.h"

// Material Design's indeterminate circular progress: the arc turns steadily, while its head runs
// ahead and then its tail catches up
#define GUI_UI_SPINNER_TURN_S  (1.568)
#define GUI_UI_SPINNER_CYCLE_S (1.333)
// Of a whole turn
#define GUI_UI_SPINNER_MIN_ARC (0.03)
#define GUI_UI_SPINNER_MAX_ARC (0.75)
// M_PI isn't standard C
#define GUI_UI_SPINNER_TAU     (6.283185307179586)

static float64_t gui_ui_spinner_ease(float64_t x) {
    return x * x * (3.0 - 2.0 * x);
}

void gui_ui_spinner_arc(float64_t time, float32_t* start, float32_t* end) {
    const float64_t grow = GUI_UI_SPINNER_MAX_ARC - GUI_UI_SPINNER_MIN_ARC;
    const float64_t cycles = time / GUI_UI_SPINNER_CYCLE_S;
    const float64_t cycle = floor(cycles);
    const float64_t phase = cycles - cycle;
    // Each cycle the tail moves on by as much as the head grew, so they line up with the next one
    float64_t tail = fmod(cycle * grow, 1.0);
    float64_t head = tail + GUI_UI_SPINNER_MAX_ARC;
    if(phase < 0.5) {
        head = tail + GUI_UI_SPINNER_MIN_ARC + grow * gui_ui_spinner_ease(phase * 2.0);
    } else {
        tail += grow * gui_ui_spinner_ease(phase * 2.0 - 1.0);
    }
    const float64_t turn = fmod(time / GUI_UI_SPINNER_TURN_S, 1.0);
    // From the top, clockwise on screen
    const float64_t offset = turn - 0.25;
    *start = (float32_t)((offset + tail) * GUI_UI_SPINNER_TAU);
    *end = (float32_t)((offset + head) * GUI_UI_SPINNER_TAU);
}

void gui_ui_spinner(gui_t* gui, ImVec2 center, float32_t radius, ImU32 color) {
    UNUSED(gui);
    float32_t start;
    float32_t end;
    gui_ui_spinner_arc(ImGui_GetTime(), &start, &end);
    ImDrawList* draw_list = ImGui_GetWindowDrawList();
    const float32_t thickness = radius * 0.3f;
    ImDrawList_PathArcTo(draw_list, center, radius - thickness / 2.0f, start, end, 0);
    ImDrawList_PathStroke(draw_list, color, thickness, ImDrawFlags_None);
}
