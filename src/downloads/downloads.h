#pragma once

#include <plat/plat.h>

// Blocking file work of downloads, meant for workers

// Python's sizeof_fmt(), at most 4 digits so it aligns. Whole numbers under 100 have no decimal,
// like Python with ints.
void downloads_size_format(float64_t num, bool whole, m_string_ptr out);

// Extension of the archive formats Python extracts, NULL if the name has none. Unlike Python it
// ignores case.
const char* downloads_archive_extension(const char* name);

// Last part of a file name from a server, so it stays in the folder it's saved to unlike Python.
// False if there's nothing usable.
bool downloads_file_name(const char* name, m_string_ptr out);

// How much of the work is done, in a unit only meaningful against total, returns true to stop
typedef bool (*downloads_progress_t)(void* ctx, uint64_t progress, uint64_t total);

// Lowercase hex, false with an error if it can't be read or was cancelled
bool downloads_sha1(
    plat_path_t* path,
    downloads_progress_t progress,
    void* ctx,
    m_string_ptr out,
    m_string_ptr error);

// Into output, with the extension from downloads_archive_extension(). Compressed tars are extracted
// in two steps, like Python unpacks their contents, with progress starting over for the second.
// False with an error otherwise.
bool downloads_extract(
    const char* archive,
    const char* extension,
    const char* output,
    downloads_progress_t progress,
    void* ctx,
    m_string_ptr error);

// Like Python's FileDownload.delete(): the extracted dir if any, the file, then its parents up to
// nest_level that are left empty. Symlinks are removed, not followed.
void downloads_delete(const char* path, const char* extracted, int32_t nest_level);
