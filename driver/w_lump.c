#define _DEFAULT_SOURCE
#include "engine.h"
#include <strings.h>

typedef struct {
    char *path;
    blob_t file;
} lumpfile_t;

typedef struct {
    char *name;
    char *format;
    w_source_t source;
    size_t file_index;
    bool has_file;
    blob_t owned;
    size_t offset, length, parent_offset;
} lumpinfo_t;

static lumpfile_t *files;
static size_t file_count;
static lumpinfo_t *lumps;
static size_t lump_count;
static size_t lump_capacity, file_capacity;

/* Menu FINs and their frame pointers survive level changes. The raw store
 * belongs to the engine session, including headless clients using menus. */
void W_InitLumps(void) {
    static bool registered;
    if (!registered) registered = atexit(W_ShutdownLumps) == 0;
}

void W_ShutdownLumps(void) {
    for (size_t i = 0; i < lump_count; ++i) {
        free(lumps[i].name);
        free(lumps[i].format);
        W_FreeFile(&lumps[i].owned);
    }
    for (size_t i = 0; i < file_count; ++i) {
        free(files[i].path);
        W_FreeFile(&files[i].file);
    }
    free(lumps); free(files);
    lumps = NULL; files = NULL; lump_count = file_count = 0;
    lump_capacity = file_capacity = 0;
}

static lumpnum_t add_lump(const char *name, w_source_t source, const char *format,
                          size_t file_index, bool has_file, blob_t *owned, size_t offset,
                          size_t length, size_t parent_offset) {
    if (!name || !*name || !format || !*format || lump_count >= INT_MAX) return -1;
    /* A generated replacement may have the same size but different bytes. */
    for (size_t i = lump_count; has_file && i > 0; --i) {
        lumpinfo_t *old = &lumps[i - 1];
        if (old->has_file && old->file_index == file_index && old->source == source &&
            old->offset == offset && old->length == length &&
            old->parent_offset == parent_offset && !strcmp(old->format, format) &&
            !strcasecmp(old->name, name)) return (lumpnum_t)(i - 1);
    }
    if (lump_count == lump_capacity) {
        size_t capacity = lump_capacity ? lump_capacity * 2 : 32;
        lumpinfo_t *next = realloc(lumps, capacity * sizeof(*next));
        if (!next) return -1;
        lumps = next; lump_capacity = capacity;
    }
    lumpinfo_t *lump = &lumps[lump_count];
    *lump = (lumpinfo_t){0};
    lump->name = strdup(name);
    lump->format = strdup(format);
    if (!lump->name || !lump->format) {
        free(lump->name);
        free(lump->format);
        return -1;
    }
    lump->source = source; lump->file_index = file_index; lump->has_file = has_file;
    if (owned) { lump->owned = *owned; *owned = (blob_t){0}; }
    lump->offset = offset; lump->length = length; lump->parent_offset = parent_offset;
    return (lumpnum_t)lump_count++;
}

lumpnum_t W_AddLumpFile(const char *name, const char *path, w_source_t source,
                        const char *format, size_t offset, size_t length,
                        size_t parent_offset) {
    if (!path) return -1;
    lumpfile_t *file = NULL;
    size_t file_index = 0;
    for (size_t i = 0; i < file_count; ++i)
        if (!strcmp(files[i].path, path)) { file = &files[i]; file_index = i; break; }
    if (!file) {
        blob_t blob;
        if (!W_ReadFile(path, &blob)) return -1;
        if (file_count == file_capacity) {
            size_t capacity = file_capacity ? file_capacity * 2 : 8;
            lumpfile_t *next = realloc(files, capacity * sizeof(*next));
            if (!next) { W_FreeFile(&blob); return -1; }
            files = next; file_capacity = capacity;
        }
        file_index = file_count; file = &files[file_count];
        *file = (lumpfile_t){ .path = strdup(path), .file = blob };
        if (!file->path) { W_FreeFile(&file->file); return -1; }
        ++file_count;
    }
    if (offset > file->file.size) return -1;
    if (length == SIZE_MAX) length = file->file.size - offset;
    if (length > file->file.size - offset || parent_offset > offset) return -1;
    return add_lump(name, source, format, file_index, true, NULL, offset, length, parent_offset);
}

lumpnum_t W_LumpFile(const char *path, w_source_t source, const char *format) {
    return W_AddLumpFile(path, path, source, format, 0, SIZE_MAX, 0);
}

bool W_GameFileView(const char *path, const char *format, lumpview_t *view) {
    if (!view) return false;
    lumpnum_t number = W_LumpFile(path, W_SOURCE_GAME, format);
    *view = (lumpview_t){ W_CacheLumpNum(number), W_LumpLength(number) };
    return view->bytes != NULL;
}

lumpnum_t W_AddLumpData(const char *name, w_source_t source, const char *format,
                        const void *data, size_t length) {
    if (!data || length == SIZE_MAX) return -1;
    blob_t copy = { .bytes = malloc(length + 1), .size = length };
    if (!copy.bytes) return -1;
    memcpy(copy.bytes, data, length); copy.bytes[length] = 0;
    lumpnum_t result = add_lump(name, source, format, 0, false, &copy, 0, length, 0);
    W_FreeFile(&copy);
    return result;
}

lumpnum_t W_GetNumForName(const char *name) {
    if (!name) return -1;
    for (size_t i = lump_count; i > 0; --i)
        if (!strcasecmp(lumps[i - 1].name, name)) return (lumpnum_t)(i - 1);
    return -1;
}

static const uint8_t *lump_bytes(lumpnum_t number) {
    if (number < 0 || (size_t)number >= lump_count) return NULL;
    lumpinfo_t *lump = &lumps[number];
    const uint8_t *bytes = lump->has_file ? files[lump->file_index].file.bytes : lump->owned.bytes;
    size_t size = lump->has_file ? files[lump->file_index].file.size : lump->owned.size;
    return bytes && lump->offset <= size && lump->length <= size - lump->offset
        ? bytes + lump->offset : NULL;
}

const uint8_t *W_CacheLumpNum(lumpnum_t lump) { return lump_bytes(lump); }
const uint8_t *W_CacheLumpParent(lumpnum_t number) {
    if (number < 0 || (size_t)number >= lump_count) return NULL;
    lumpinfo_t *lump = &lumps[number];
    const uint8_t *bytes = lump->has_file ? files[lump->file_index].file.bytes : lump->owned.bytes;
    size_t size = lump->has_file ? files[lump->file_index].file.size : lump->owned.size;
    return bytes && lump->parent_offset <= size ? bytes + lump->parent_offset : NULL;
}
size_t W_LumpLength(lumpnum_t lump) {
    return lump >= 0 && (size_t)lump < lump_count ? lumps[lump].length : 0;
}
size_t W_LumpOffset(lumpnum_t lump) {
    return lump >= 0 && (size_t)lump < lump_count
        ? lumps[lump].offset - lumps[lump].parent_offset : 0;
}
w_source_t W_LumpSource(lumpnum_t lump) {
    return lump >= 0 && (size_t)lump < lump_count ? lumps[lump].source : W_SOURCE_ENGINE;
}
const char *W_LumpFormat(lumpnum_t lump) {
    return lump >= 0 && (size_t)lump < lump_count ? lumps[lump].format : NULL;
}
bool W_ReadLump(lumpnum_t lump, void *dest) {
    const uint8_t *data = lump_bytes(lump);
    if (!data || !dest) return false;
    memcpy(dest, data, W_LumpLength(lump));
    return true;
}
