#include "dr_assets.h"
#include <strings.h>

/* SPRITES and SOUNDS share the same BOTG directory. Read just the index
 * and selected member, not the entire bank for each sprite or voice. */
typedef struct { char name[28]; uint8_t offset[4], size[4]; } FtgEntry;

bool DR_ReadFtg(const char *path, const char *name, blob_t *out) {
    *out = (blob_t){0};
    if (!name || !*name || strlen(name) > 27) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    uint8_t header[12];
    FtgEntry *entries = NULL;
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "BOTG", 4) || fseek(file, 0, SEEK_END)) goto done;
    long length = ftell(file);
    int directory = read_i32_le(header + 4), count = read_i32_le(header + 8);
    if (directory < 12 || directory > length || count < 1 || count > 65536 ||
        (size_t)count > (size_t)(length - directory) / sizeof(*entries)) goto done;
    entries = malloc((size_t)count * sizeof(*entries));
    if (!entries || fseek(file, directory, SEEK_SET) ||
        fread(entries, sizeof(*entries), (size_t)count, file) != (size_t)count) goto done;
    for (int i = 0; i < count; ++i) {
        if (strncasecmp(entries[i].name, name, 27)) continue;
        int offset = read_i32_le(entries[i].offset), size = read_i32_le(entries[i].size);
        if (offset < 0 || size <= 0 || offset > length || size > length - offset ||
            fseek(file, offset, SEEK_SET)) break;
        out->bytes = malloc((size_t)size);
        if (out->bytes && fread(out->bytes, 1, (size_t)size, file) == (size_t)size)
            out->size = (size_t)size;
        else W_FreeFile(out);
        break;
    }
done:
    free(entries);
    fclose(file);
    return out->size != 0;
}
