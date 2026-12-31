#include "downloads.h"

#include <c7zip/c7zip.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/sha.h>

#ifdef _WIN32
// No symlinks to worry about
#define lstat stat
#endif

#define PFX "Downloads"

// For the first step of compressed tars, inside the output dir
#define DOWNLOADS_TAR_DIR ".F95Checker-tar"

void downloads_size_format(float64_t num, bool whole, m_string_ptr out) {
    static const char* const units[] = {"", "Ki", "Mi", "Gi", "Ti", "Pi", "Ei", "Zi", "Yi"};
    size_t unit = 0;
    while(fabs(num) >= 1024.0 && unit < ARRAY_LEN(units) - 1) {
        num /= 1024.0;
        whole = false;
        unit++;
    }
    if(num < 100.0 && !whole) {
        m_string_printf(out, "%.1f%sB", num, units[unit]);
    } else {
        m_string_printf(out, "%lld%sB", (long long)num, units[unit]);
    }
}

// Python's shutil formats and the ones F95Checker registers
static const char* const downloads_archive_extensions[] = {
    ".tar.bz2",
    ".tbz2",
    ".tar.gz",
    ".tgz",
    ".tar",
    ".tar.xz",
    ".txz",
    ".zip",
    ".7z",
    ".rar",
};

// Compressed tars, a tar inside another archive
static const char* const downloads_compressed_tar_extensions[] = {
    ".tar.bz2",
    ".tbz2",
    ".tar.gz",
    ".tgz",
    ".tar.xz",
    ".txz",
};

static bool downloads_ends_with(const char* name, const char* end) {
    const size_t name_len = strlen(name);
    const size_t end_len = strlen(end);
    return name_len >= end_len && strcasecmp(name + name_len - end_len, end) == 0;
}

const char* downloads_archive_extension(const char* name) {
    for(size_t i = 0; i < ARRAY_LEN(downloads_archive_extensions); i++) {
        if(downloads_ends_with(name, downloads_archive_extensions[i])) {
            return downloads_archive_extensions[i];
        }
    }
    return NULL;
}

bool downloads_file_name(const char* name, m_string_ptr out) {
    const char* start = name;
    for(const char* c = name; *c != '\0'; c++) {
        if(*c == '/' || *c == '\\') start = c + 1;
    }
    m_string_set_cstr(out, start);
    m_string_strim(out);
    return !m_string_empty_p(out) && !m_string_equal_cstr_p(out, ".") &&
           !m_string_equal_cstr_p(out, "..");
}

bool downloads_sha1(
    plat_path_t* path,
    downloads_progress_t progress,
    void* ctx,
    m_string_ptr out,
    m_string_ptr error) {
    FILE* file = plat_path_open(path, "rb");
    if(file == NULL) {
        m_string_printf(error, "%s: %s", plat_path_cstr(path), strerror(errno));
        return false;
    }
    struct stat info;
    const uint64_t total = fstat(fileno(file), &info) == 0 ? (uint64_t)info.st_size : 0;
    wc_Sha sha;
    plat_assert(wc_InitSha(&sha) == 0);
    const size_t buffer_size = 1024 * 1024;
    uint8_t* buffer = malloc(buffer_size);
    bool ok = true;
    uint64_t done = 0;
    size_t read;
    while((read = fread(buffer, 1, buffer_size, file)) > 0) {
        if(progress != NULL && progress(ctx, done, total)) {
            m_string_set_cstr(error, "Cancelled");
            ok = false;
            break;
        }
        plat_assert(wc_ShaUpdate(&sha, buffer, (word32)read) == 0);
        done += read;
    }
    if(ok && progress != NULL) {
        progress(ctx, done, MAX(total, done));
    }
    if(ok && ferror(file)) {
        m_string_printf(error, "%s: %s", plat_path_cstr(path), strerror(errno));
        ok = false;
    }
    fclose(file);
    free(buffer);
    uint8_t hash[WC_SHA_DIGEST_SIZE];
    plat_assert(wc_ShaFinal(&sha, hash) == 0);
    wc_ShaFree(&sha);
    if(ok) {
        m_string_reset(out);
        for(size_t i = 0; i < sizeof(hash); i++) {
            m_string_cat_printf(out, "%02x", hash[i]);
        }
    }
    return ok;
}

typedef struct {
    downloads_progress_t progress;
    void* ctx;
} downloads_extract_ctx_t;

static bool downloads_extract_progress(
    uint64_t progress,
    uint64_t total,
    const char* file,
    void* ctx) {
    UNUSED(file);
    downloads_extract_ctx_t* extract = ctx;
    return extract->progress == NULL || !extract->progress(extract->ctx, progress, total);
}

static void downloads_remove_tree(const char* path) {
    struct stat info;
    if(lstat(path, &info) != 0) return;
    if(S_ISDIR(info.st_mode)) {
        DIR* dir = opendir(path);
        if(dir != NULL) {
            m_string_t child;
            m_string_init(child);
            struct dirent* entry;
            while((entry = readdir(dir)) != NULL) {
                if(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
                m_string_printf(child, "%s/%s", path, entry->d_name);
                downloads_remove_tree(m_string_get_cstr(child));
            }
            m_string_clear(child);
            closedir(dir);
        }
        if(rmdir(path) != 0) {
            PLAT_LOG_W(PFX, "Can't remove %s: %s", path, strerror(errno));
        }
    } else if(unlink(path) != 0) {
        PLAT_LOG_W(PFX, "Can't remove %s: %s", path, strerror(errno));
    }
}

bool downloads_extract(
    const char* archive,
    const char* extension,
    const char* output,
    downloads_progress_t progress,
    void* ctx,
    m_string_ptr error) {
    downloads_extract_ctx_t extract = {.progress = progress, .ctx = ctx};
    bool compressed_tar = false;
    for(size_t i = 0; i < ARRAY_LEN(downloads_compressed_tar_extensions); i++) {
        compressed_tar |= strcmp(extension, downloads_compressed_tar_extensions[i]) == 0;
    }
    if(!compressed_tar) {
        return c7zip_extract(archive, output, downloads_extract_progress, &extract, error);
    }

    // 7-Zip only takes off the compression, which leaves the tar
    m_string_t tar_dir;
    m_string_init_printf(tar_dir, "%s/" DOWNLOADS_TAR_DIR, output);
    bool ok = c7zip_extract(
        archive,
        m_string_get_cstr(tar_dir),
        downloads_extract_progress,
        &extract,
        error);
    DIR* dir = ok ? opendir(m_string_get_cstr(tar_dir)) : NULL;
    if(ok && dir == NULL) {
        m_string_printf(error, "%s: %s", m_string_get_cstr(tar_dir), strerror(errno));
        ok = false;
    }
    if(dir != NULL) {
        m_string_t tar;
        m_string_init(tar);
        struct dirent* entry;
        while(ok && (entry = readdir(dir)) != NULL) {
            if(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
            m_string_printf(tar, "%s/%s", m_string_get_cstr(tar_dir), entry->d_name);
            ok = c7zip_extract(
                m_string_get_cstr(tar),
                output,
                downloads_extract_progress,
                &extract,
                error);
        }
        m_string_clear(tar);
        closedir(dir);
    }
    downloads_remove_tree(m_string_get_cstr(tar_dir));
    m_string_clear(tar_dir);
    return ok;
}

void downloads_delete(const char* path, const char* extracted, int32_t nest_level) {
    if(extracted != NULL && extracted[0] != '\0') {
        downloads_remove_tree(extracted);
    }
    struct stat info;
    if(lstat(path, &info) == 0 && unlink(path) != 0) {
        PLAT_LOG_W(PFX, "Can't remove %s: %s", path, strerror(errno));
    }
    plat_path_t* parent = plat_path_init(path);
    for(int32_t i = 0; i < nest_level; i++) {
        plat_path_parent(parent);
        // Fails unless empty
        rmdir(plat_path_cstr(parent));
    }
    plat_path_free(parent);
}
