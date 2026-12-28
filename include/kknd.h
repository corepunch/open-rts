#ifndef __KKND__
#define __KKND__

#include "engine.h"


enum { KKND_RESEARCH = 9000 };
/* DOS 0x48f40 loads one oil per scheduled update, up to 500.
 * Use the same normal-speed 25 Hz clock as production and research. */
enum { KK_DRILLRIG_RATE = 1, KK_TANKER_CAPACITY = 500, KK_LOAD_MS = 1000 / 25 };
void KK_DrawUnitOverlays(const unitoverlaycontext_t *ctx);
bool KK_Research(mobj_t *target);
int KK_NextTechLevel(const mobj_t *actor);
/* The catalog faction (1 Survivor, 2 Mutant) of what `owner` fields, or -1. */
int KK_OwnerFaction(int owner);

bool load_kknd_map(const char *map_path, level_t *out);
bool load_assets(const char *data_root, const level_t *map,
                 const char *sprite_name, tileset_t *tileset,
                 spritesheet_t *unit_sprite);


enum { MAX_LAYERS = 3 };

typedef struct {
    int tile_count;
    uint32_t palette[256];
    uint8_t *indices; /* tile_count tiles, 32x32, contiguous */
} KkndMapData;

typedef struct {
    char name[32];
    uint16_t native_team;
    fixed2_t position;
} KkndMapUnit;

bool range_ok(size_t size, uint32_t offset, size_t length);
void map_data_destroy(void *opaque);
bool open_lvl(const char *path, const uint8_t **segment, size_t *segment_size);
lumpnum_t KK_LevelLump(const char *path, const char *type, int index, size_t *segment_size);
bool lvl_asset(const uint8_t *segment, size_t size, const char type[4],
                    int index, uint32_t *asset_offset);
int load_kknd_map_units(const char *path, KkndMapUnit *out, int max_units);
bool load_kknd_map_vents(const char *path, level_t *out);


#endif
