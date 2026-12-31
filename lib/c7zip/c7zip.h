#pragma once

#include <plat/plat.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Extraction progress callback.
 * Only called once total is known (non-zero), and only when progress or total
 * changed since the last call (a new file alone does not trigger a call).
 * @param progress   amount of work completed so far, same unit as total
 * @param total      total amount of work, as reported by 7-Zip (usually packed bytes)
 * @param file       path (inside the archive) of the item currently being extracted,
 *                   UTF-8, empty before the first item; only valid during the call
 * @param ctx        user context passed to c7zip_extract()
 * @return true to continue, false to cancel the extraction
 * May be called from 7-Zip worker threads, but never concurrently.
 */
typedef bool (*c7zip_extract_cb_t)(uint64_t progress, uint64_t total, const char* file, void* ctx);

bool c7zip_extract(
    const char* archive,
    const char* output,
    c7zip_extract_cb_t cb,
    void* ctx,
    m_string_ptr error);

#ifdef __cplusplus
}
#endif
