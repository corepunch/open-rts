#include "dr_assets.h"
#include <strings.h>

/* Keep the bank in the key: the caller chooses tileset, shared and expansion
 * precedence. All sprites and sounds in one BOTG bank borrow its bytes. */
typedef struct { char name[28]; uint8_t offset[4], size[4]; } FtgEntry;

bool DR_ReadFtg(const char *path, const char *name, lumpview_t *out) {
    *out = (lumpview_t){0};
    if (!path || !name || !*name || strlen(name) > 27) return false;
    lumpview_t bank;
    if (!W_GameFileView(path, "FTG", &bank) || bank.size < 12 ||
        memcmp(bank.bytes, "BOTG", 4)) return false;
    int directory = read_i32_le(bank.bytes + 4), count = read_i32_le(bank.bytes + 8);
    if (directory < 12 || (size_t)directory > bank.size || count < 1 || count > 65536 ||
        (size_t)count > (bank.size - (size_t)directory) / sizeof(FtgEntry)) return false;
    const FtgEntry *entries = (const void *)(bank.bytes + directory);
    for (int i = 0; i < count; ++i) {
        if (strncasecmp(entries[i].name, name, 27)) continue;
        int offset = read_i32_le(entries[i].offset), size = read_i32_le(entries[i].size);
        if (offset < 0 || size <= 0) return false;
        lumpnum_t member = W_AddLumpFile(M_va("%s|%s", path, name), path, W_SOURCE_GAME,
                                         "FTG", (size_t)offset, (size_t)size, 0);
        *out = (lumpview_t){ W_CacheLumpNum(member), W_LumpLength(member) };
        return out->bytes != NULL;
    }
    return false;
}
