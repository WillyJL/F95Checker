#include "_app.h"

static const char* app_plural(size_t count) {
    return count != 1 ? "s" : "";
}

bool app_status_text(app_t* app, m_string_ptr out) {
    const app_refresh_t* refresh = &app->refresh;
    size_t count;
    if((count = app_image_download_ptr_array_size(refresh->downloads) +
                app->images_previews_downloads) > 0) {
        m_string_printf(out, "Downloading %zu image%s...", count, app_plural(count));
    } else if((count = refresh->full_checks) > 0) {
        m_string_printf(out, "Fetching %zu full thread%s...", count, app_plural(count));
    } else if((count = refresh->fast_check_items) > 0) {
        m_string_printf(out, "Validating %zu cached item%s...", count, app_plural(count));
    } else if(app_f95zone_ratelimited(app)) {
        // TODO: the update check comes before, like Python
        m_string_set_cstr(out, "Waiting for F95zone ratelimit...");
    } else if(app->refresh.notifs_running) {
        // Not in Python
        m_string_set_cstr(out, "Checking notifications...");
    } else if((count = app_images_compressing(app)) > 0) {
        // Images left instead of Python's frames, which Basis Universal can't count while compressing
        m_string_printf(out, "Compressing %zu image%s...", count, app_plural(count));
    } else {
        return false;
    }
    return true;
}
