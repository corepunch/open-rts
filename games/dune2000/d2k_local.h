#ifndef __D2K_LOCAL__
#define __D2K_LOCAL__

#include "info.h"

enum {
    D2K_CELL_SIZE = 32,
    D2K_NATIVE_TICRATE = 20,
    D2K_WALK = 1,
    D2K_DRIVE,
    D2K_MOVE_CLASSES,
    D2K_MAP_CELL_BYTES = 4,
    D2K_SPECIAL_THIN_SPICE = 1,
    D2K_SPECIAL_THICK_SPICE = 2,
    D2K_SPECIAL_START = 23,
    D2K_SPECIAL_BLOOM_FIRST = 41,
    D2K_SPECIAL_BLOOM_LAST = 45,
    D2K_TEMPLATES_BYTES = 133140,
    D2K_UNIT_RECORD_BYTES = 256,
    D2K_BUILDING_RECORD_BYTES = 268,
    D2K_BUILDINGS_OFFSET = 60 * D2K_UNIT_RECORD_BYTES,
};

bool D2K_ReadAsset(const char *root, const char *name, blob_t *out);
bool D2K_LoadPalette(const char *root, uint32_t palette[256]);
bool D2K_ResolvePath(char *path, bool directory);
extern const soundinfo_t d2k_soundinfo;
void D2K_MusicStart(const char *root, const level_t *map);
int D2K_CampaignSide(const char *path);
bool D2K_LoadThings(const char *root, level_t *map, const uint8_t *cells);

#endif
