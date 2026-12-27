#include "engine.h"
#include "d2k_local.h"

#include <stdlib.h>

/* Original Templates.bin reserves 60 unit and 100 building records. */
enum {
    TILE_ENTRIES = 1000,
    TILE_RECORD = 4,
    BUILDING_GROUP = 136,
};

typedef struct {
    ivec2_t cell;
    uint16_t type;
    uint8_t side;
    uint8_t facing;
} d2k_placement_t;

typedef struct {
    size_t count;
    d2k_placement_t things[];
} d2k_placements_t;

/* A group may have several house-specific records. Like the native lookup,
 * retain the first as fallback and prefer the last matching house version. */
static int house_version(const uint8_t *templates, bool building, unsigned group, unsigned house) {
    int count = building ? D2K_BUILDING_TYPES : D2K_UNIT_TYPES;
    int stride = building ? D2K_BUILDING_RECORD_BYTES : D2K_UNIT_RECORD_BYTES;
    const uint8_t *records = templates + (building ? D2K_BUILDINGS_OFFSET : 0);
    int found = -1;
    for (int i = 0; i < count; ++i) {
        const uint8_t *record = records + i * stride;
        if (record[building ? BUILDING_GROUP : 1] != group) continue;
        if (found < 0 || (house < 8 && (record[building ? 4 : 0] & (1u << house))))
            found = i;
    }
    return found;
}

static d2k_placement_t decode_placement(unsigned special, const level_t *map,
                                        const uint8_t *tiledata, const uint8_t *templates) {
    d2k_placement_t placement = {0};
    unsigned index;
    bool building;
    if (special >= TILE_ENTRIES) {
        if (special & 0x8000) return placement;
        if (special & 0x4000) {
            building = false;
            placement.side = (special >> 6) & 7;
            placement.facing = (special >> 9) & 7;
            index = special & 63;
        } else if (special & 0x2000) {
            building = true;
            placement.side = (special >> 7) & 7;
            index = special & 127;
            /* Extended maps reuse the primary/no-harvester bits for a
             * turret's cardinal facing. */
            if (index < D2K_BUILDING_TYPES &&
                (actor_types[D2K_UNIT_TYPES + index].traits & MF_TURRET))
                placement.facing = ((special >> 10) & 3) * 2;
        } else return placement;
    } else {
        if (special <= D2K_SPECIAL_THICK_SPICE || special == D2K_SPECIAL_START ||
            (special >= D2K_SPECIAL_BLOOM_FIRST && special <= D2K_SPECIAL_BLOOM_LAST)) return placement;
        const uint8_t *record = tiledata + special * TILE_RECORD;
        if ((record[3] != 0 && record[3] != 128) || record[2] >= 8) return placement;
        building = record[3] == 128;
        placement.side = record[2];
        int resolved = house_version(templates, building, read_u16_le(record), map->player_colors[placement.side]);
        if (resolved < 0) return placement;
        index = (unsigned)resolved;
    }
    if (index < (unsigned)(building ? D2K_BUILDING_TYPES : D2K_UNIT_TYPES))
        placement.type = (uint16_t)(1 + index + (building ? D2K_UNIT_TYPES : 0));
    return placement;
}

bool D2K_LoadThings(const char *root, level_t *map, const uint8_t *cells) {
    blob_t tiledata, templates;
    if (!D2K_ReadAsset(root, "Data/Bin/TILEDATA.BIN", &tiledata)) return false;
    if (!D2K_ReadAsset(root, "Data/Bin/TEMPLATES.BIN", &templates)) {
        W_FreeFile(&tiledata);
        return false;
    }
    if (tiledata.size != TILE_ENTRIES * TILE_RECORD || templates.size < D2K_TEMPLATES_BYTES) {
        fprintf(stderr, "Dune 2000: truncated placement tables\n");
        W_FreeFile(&tiledata);
        W_FreeFile(&templates);
        return false;
    }
    size_t count = (size_t)map->width * map->height;
    d2k_placements_t *placements = malloc(sizeof(*placements) + count * sizeof(placements->things[0]));
    if (!placements) {
        W_FreeFile(&tiledata);
        W_FreeFile(&templates);
        return false;
    }
    placements->count = 0;
    /* OpenD2K's extended-map pass applies explicit placements before the original queue. */
    for (int extended = 1; extended >= 0; --extended) {
        for (size_t i = 0; i < count; ++i) {
            unsigned special = read_u16_le(cells + i * D2K_MAP_CELL_BYTES + 2);
            if ((special >= TILE_ENTRIES) != (extended != 0)) continue;
            d2k_placement_t p = decode_placement(special, map, tiledata.bytes, templates.bytes);
            if (!p.type) continue;
            p.cell = L_Cell(map, (int)i);
            placements->things[placements->count++] = p;
        }
    }
    W_FreeFile(&tiledata);
    W_FreeFile(&templates);
    map->mission = placements;
    map->destroy_mission = free;
    return true;
}

int P_LoadThings(const char *path) {
    (void)path;
    const d2k_placements_t *placements = level.mission;
    if (!placements) return 0;
    int spawned = 0;
    for (size_t i = 0; i < placements->count; ++i) {
        const d2k_placement_t *p = &placements->things[i];
        if (p->type == 0 || p->type > num_actor_types) continue;
        const mobjtype_t *info = &actor_types[p->type - 1];
        fixed2_t at = info->corner_anchor ? P_BuildingPosition(p->type, p->cell) :
            fixed2_add(fixed2_from_cell(p->cell), (fixed2_t){FIXED_ONE / 2, FIXED_ONE / 2});
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), p->type);
        if (!unit) break;
        unit->owner = p->side;
        unit->team = p->side;
        unit->allegiance = p->side == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
        unit->core.angle = ANG90 - (angle_t)p->facing * ANG45;
        if (!level.has_camera && p->side == consoleplayer && (unit->traits & MF_SELECTABLE)) {
            level.camera = fixed3_xy_to_fvec2(unit->core.position);
            level.has_camera = true;
        }
        ++spawned;
    }
    P_SyncBuildingBlocking();
    free(level.mission);
    level.mission = NULL;
    level.destroy_mission = NULL;
    return spawned;
}
