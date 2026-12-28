#include "engine.h"
#include "d2k_local.h"

#include <math.h>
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
    size_t original_count;
    bool skirmish;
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

/* Eight multiplayer flags in the MAP, and ten signed five-byte placements
 * per technology level in TECHPOS.BIN. The network profile uses OpenD2K's
 * defaults. A map that already supplies its armies bypasses this pass. */
enum { STARTS = 8, TECH = 7, ESCORT = 10, GROUP_BYTES = 5, BEHAVIOR = 45 };

static int next_start(const ivec2_t *starts, unsigned used) {
    if (!used) return 0; /* The host takes the first fixed lobby start. */
    int best = -1, distance = -1;
    for (int i = 0; i < STARTS; ++i) {
        if (used & (1u << i)) continue;
        int nearest = INT_MAX;
        for (int j = 0; j < STARTS; ++j) {
            if (!(used & (1u << j))) continue;
            int dx = starts[i].x - starts[j].x, dy = starts[i].y - starts[j].y;
            int cells = (int)sqrt((double)dx * dx + (double)dy * dy);
            if (cells < nearest) nearest = cells;
        }
        if (nearest > distance) { best = i; distance = nearest; }
    }
    return best;
}

static bool free_start(const level_t *map, const d2k_placements_t *placements, ivec2_t *cell, int movement) {
    for (int r = 0; r <= 6; ++r) {
        for (int y = cell->y - r; y <= cell->y + r; ++y) {
            for (int x = cell->x - r; x <= cell->x + r; ++x) {
                if (L_MoveSpeed(map, movement, x, y) <= 0) continue;
                bool free = true;
                for (size_t i = 0; i < placements->count; ++i) {
                    ivec2_t at = placements->things[i].cell;
                    if (at.x == x && at.y == y) { free = false; break; }
                }
                if (free) { *cell = (ivec2_t){x, y}; return true; }
            }
        }
    }
    return false;
}

static void net_starts(const char *root, level_t *map, const uint8_t *cells, const uint8_t *templates,
                       d2k_placements_t *placements) {
    if (!netgame || !doomcom || doomcom->numplayers < 2 || doomcom->numplayers > STARTS ||
        D2K_CampaignSide(map->map_path) >= 0) return;
    for (size_t i = 0; i < placements->count; ++i) {
        int id = placements->things[i].type - 1;
        if ((unsigned)id >= D2K_UNIT_TYPES || templates[id * D2K_UNIT_RECORD_BYTES + BEHAVIOR] != 5) return;
    }
    ivec2_t starts[STARTS];
    int found = 0, mcv = -1;
    for (int i = 0; i < map->width * map->height; ++i) {
        if (read_u16_le(cells + i * D2K_MAP_CELL_BYTES + 2) != D2K_SPECIAL_START) continue;
        if (found == STARTS) return;
        starts[found++] = L_Cell(map, i);
    }
    if (found != STARTS) return;
    for (int i = 0; i < D2K_UNIT_TYPES; ++i)
        if (templates[i * D2K_UNIT_RECORD_BYTES + BEHAVIOR] == 6) mcv = i;
    if (mcv < 0) return;
    blob_t tech = {0};
    bool have_tech = D2K_ReadAsset(root, "Data/Bin/TECHPOS.BIN", &tech) &&
                     tech.size == 10 * ESCORT * GROUP_BYTES;
    unsigned used = 0;
    unsigned houses[STARTS];
    ivec2_t cameras[STARTS];
    for (int side = 0; side < doomcom->numplayers; ++side) {
        int choice = M_NetPlayerRace(side);
        unsigned house = (unsigned)choice < 3 ? choice : side % 3;
        houses[side] = house;
        int index = next_start(starts, used);
        if (index < 0) goto invalid;
        used |= 1u << index;
        for (int k = -1; k < (have_tech ? ESCORT : 0); ++k) {
            ivec2_t at = starts[index];
            unsigned group = templates[mcv * D2K_UNIT_RECORD_BYTES + 1];
            if (k >= 0) {
                const uint8_t *row = tech.bytes + (TECH * ESCORT + k) * GROUP_BYTES;
                if (row[0] == 255 || row[house] == 255) continue;
                group = row[house];
                at.x += (int8_t)row[3];
                at.y += (int8_t)row[4];
            }
            int id = house_version(templates, false, group, house);
            if (id < 0 || !free_start(map, placements, &at, actor_types[id].move_class)) goto invalid;
            if (k < 0) cameras[side] = at;
            placements->things[placements->count++] = (d2k_placement_t){.cell = at, .side = side, .type = id + 1};
        }
    }
    for (int side = 0; side < doomcom->numplayers; ++side) {
        map->player_colors[side] = houses[side];
        map->player_resources[side][0] = 5000;
        if (side == consoleplayer) {
            map->camera = (fvec2_t){cameras[side].x + 0.5f, cameras[side].y + 0.5f};
            map->has_camera = true;
        }
    }
    placements->skirmish = true;
    W_FreeFile(&tech);
    return;
invalid:
    placements->count = placements->original_count;
    W_FreeFile(&tech);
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
    size_t capacity = count + (netgame ? STARTS * (1 + ESCORT) : 0);
    d2k_placements_t *placements = malloc(sizeof(*placements) + capacity * sizeof(placements->things[0]));
    if (!placements) {
        W_FreeFile(&tiledata);
        W_FreeFile(&templates);
        return false;
    }
    placements->count = 0;
    placements->skirmish = false;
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
    placements->original_count = placements->count;
    if (netgame) net_starts(root, map, cells, templates.bytes, placements);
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
        if (placements->skirmish && i < placements->original_count) unit->allegiance = ALLEGIANCE_NEUTRAL;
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
