#include "w2_local.h"

#include "info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* PUD sections are tag + u32 length. Unknown sections are skipped. Movement
 * comes from SQM: 0x0002/0x0082 are coast, 0x0040 water, 0x0081 forest/rock.
 * Coast must be recognized before the obstacle bit. Forests are not
 * cell_solid, so air can cross them. Buildings and walls are cell_solid. */

static const char *era_names[] = { "forest", "winter", "wasteland", "swamp" };

static void destroy_pud(void *pointer) {
    w2_pud_t *pud = pointer;
    if (!pud) return;
    w2_blob_free(&pud->programs);
    w2_free_animations(pud);
    free(pud->regions);
    free(pud->units);
    free(pud);
}

static bool tag_is(const uint8_t *p, const char *tag) {
    return memcmp(p, tag, 4) == 0;
}

/* 0x1f7d4 tests the whole footprint for coast buildings and objectives */
bool           w2_region_touches(const uint16_t *regions, uint16_t wanted, irect_t area) {
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            if (L_Contains(&level, x, y) && regions[L_Index(&level, x, y)] == wanted) {
                return true;
            }
        }
    }
    return false;
}

static uint8_t terrain_of(uint16_t sqm) {
    if ((sqm & 0x00ffu) == 0x0002u || (sqm & 0x00ffu) == 0x0082u) return 3;
    if (sqm & 0x0080u) return 2;
    if (sqm & 0x0040u) return 1;
    return 0;
}

static void fill_speeds(terrainspeeds_t *speeds) {
    speeds->class_count = 5;
    speeds->terrain[1][0] = 100;
    speeds->terrain[2][1] = 100;
    speeds->terrain[3][0] = 100;
    speeds->terrain[3][1] = 100;
    speeds->terrain[3][2] = 100;
    speeds->terrain[3][3] = 100;
    speeds->terrain[3][W2_TERRAIN_ROCK] = 100;
    /* Wargus transports can enter coast; other ships stay in water. */
    speeds->terrain[4][1] = speeds->terrain[4][3] = 100;
    /* Every ship covers 2x2 tiles, so ships sail and dock on tile corners. */
    speeds->footprint[2] = speeds->footprint[4] = 2;
}

static bool take_section(const uint8_t **p, const uint8_t *end,
                         const uint8_t **payload, uint32_t *length) {
    if ((size_t)(end - *p) < 8) return false;
    uint32_t len = read_u32_le(*p + 4);
    if ((uint64_t)len > (uint64_t)(end - (*p + 8))) return false;
    *payload = *p + 8;
    *length = len;
    *p += 8 + len;
    return true;
}

/* Menu-chosen starting stock, per Wargus wc2.lua: gold, lumber, oil. */
static int        start_resources;
static w2_setup_t next_setup;

bool W2_ValidSetup(const w2_setup_t *setup) {
    for (int i = 0; i < 8; ++i) {
        if (setup->teams[i] > 8) {
            return false;
        }
    }
    return setup->stock <= 4 && setup->start <= 1 && setup->fog <= 1 && setup->reveal <= 2 && setup->difficulty <= 5 && setup->opponents <= 8 && setup->strategy <= 4 && setup->race <= 2 && setup->terrain <= 4 && setup->campaign <= W2_LAST_LEVEL && setup->orc <= 1;
}

void W2_Configure(const w2_setup_t *options) {
    next_setup = options ? *options : (w2_setup_t){0};
    W2_SetStartResources(next_setup.stock);
    W2_SetDifficulty(next_setup.difficulty);
    if (next_setup.campaign) {
        W2_SetCampaign(next_setup.campaign, next_setup.orc);
    }
}
/* Lobby races copied before the session setup is wiped. -1 is unset. */
static int net_races[MAXPLAYERS];
static bool net_races_set;

void W2_SetStartResources(int mode) { start_resources = mode; }

void w2_set_net_races(const int *races) {
    net_races_set = races != NULL;
    for (int i = 0; i < MAXPLAYERS; ++i) net_races[i] = races ? races[i] : -1;
}

/* Human is the even type of each pair. The human wall is PUD 103, not 102. */
static int paired_race(uint8_t type, uint8_t *twin) {
    if (type == 103 || type == 104) {
        *twin = type == 103 ? 104 : 103;
        return type == 104;
    }
    static const uint8_t human[] = {
        0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32,
        38, 40, 42, 44, 46, 50, 52, 58, 60, 62, 64, 66, 68, 70, 72,
        74, 76, 78, 80, 82, 84, 86, 88, 90, 94, 96, 98
    };
    for (size_t i = 0; i < sizeof(human); ++i)
        if (type == human[i] || type == (uint8_t)(human[i] + 1)) {
            *twin = (uint8_t)(type ^ 1);
            return type & 1;
        }
    return -1;
}

static void point_at_start(level_t *out, const w2_pud_t *pud) {
    out->camera = (fvec2_t){ (float)out->width * 0.5f, (float)out->height * 0.5f };
    if (!pud || pud->view_player < 0) return;
    for (int i = 0; i < pud->unit_count; ++i) {
        const w2_pud_unit_t *unit = &pud->units[i];
        if (unit->player != (uint8_t)pud->view_player) continue;
        if (unit->type != 94 && unit->type != 95) continue;
        out->camera = (fvec2_t){ unit->x + 0.5f, unit->y + 0.5f };
        return;
    }
}

/* Network seats are 0..numplayers-1. A PUD's person slots are whichever
 * OWNR entries are 5, so move those slots onto the seats and park the
 * slots that used to occupy 0..n-1 in the holes that move leaves. */
void w2_apply_net_seats(level_t *out) {
    if (!netgame || !doomcom || doomcom->numplayers < 2 || !out) return;
    w2_pud_t *pud = out->native_data;
    if (!pud) return;
    int person[16], person_count = 0;
    for (int i = 0; i < 16; ++i)
        if (pud->owners[i] == 5) person[person_count++] = i;
    int seats = doomcom->numplayers > MAXPLAYERS ? MAXPLAYERS : doomcom->numplayers;
    int n = seats < person_count ? seats : person_count;
    if (n < 1) return;

    int dest[16];
    for (int i = 0; i < 16; ++i) dest[i] = -1;
    for (int p = 0; p < n; ++p) dest[person[p]] = p;
    bool taken[16] = {0};
    for (int i = 0; i < 16; ++i)
        if (dest[i] >= 0) taken[dest[i]] = true;
    int spare[16], spare_count = 0;
    for (int d = 0; d < 16; ++d)
        if (!taken[d]) spare[spare_count++] = d;
    int spare_at = 0;
    for (int i = 0; i < 16; ++i)
        if (dest[i] < 0) dest[i] = spare[spare_at++];

    uint8_t owners[16], sides[16], ai[16];
    int resources[8][RTS_MAX_RESOURCES];
    memcpy(owners, pud->owners, sizeof(owners));
    memcpy(sides, pud->sides, sizeof(sides));
    memcpy(ai, pud->ai, sizeof(ai));
    memcpy(resources, out->player_resources, sizeof(resources));
    for (int src = 0; src < 16; ++src) {
        int d = dest[src];
        pud->owners[d] = owners[src];
        pud->sides[d] = sides[src];
        pud->ai[d] = ai[src];
        if (d >= 8) continue;
        if (src < 8) memcpy(out->player_resources[d], resources[src], sizeof(resources[src]));
        else memset(out->player_resources[d], 0, sizeof(out->player_resources[d]));
    }
    for (int p = n; p < person_count; ++p) pud->owners[dest[person[p]]] = 4;

    for (int i = 0; i < pud->unit_count; ++i) {
        w2_pud_unit_t *unit = &pud->units[i];
        if (unit->player >= 16) continue;
        int seat = dest[unit->player];
        unit->player = (uint8_t)seat;
        int want = net_races_set && seat < n ? net_races[seat] : -1;
        uint8_t twin;
        int have = paired_race(unit->type, &twin);
        if ((want == 0 || want == 1) && have >= 0 && have != want) unit->type = twin;
    }
    for (int seat = 0; seat < n; ++seat) {
        int want = net_races_set ? net_races[seat] : -1;
        if (want == 0 || want == 1) pud->sides[seat] = (uint8_t)want;
    }
    if (consoleplayer >= 0 && consoleplayer < MAXPLAYERS) pud->view_player = consoleplayer;
    point_at_start(out, pud);
}

/* preserve the map's authored resources and position for each seat.
 * A random solo start is chosen once and carried by the replay header. */
void W2_BeginMatch(level_t *map) {
    w2_mission_t *mission = map->mission;
    w2_pud_t     *pud     = map->native_data;
    w2_match_t   *match   = &map->w2_match;
    w2_setup_t    setup   = next_setup;
    next_setup = (w2_setup_t){0};
    if (!mission || !pud || W2_Legacy()) {
        return;
    }
    setup.difficulty = mission->difficulty;
    setup.campaign   = mission->campaign.number;
    setup.orc        = mission->campaign.orc;
    match->setup     = setup;
    for (int i = 0; i < 8; ++i) {
        map->player_colors[i] = i;
    }
    if (mission->campaign.number) {
        return;
    }
    map->player_teams = netgame;
    int seats[8], count = 0;
    for (int i = 0; i < 8; ++i) {
        if (pud->owners[i] == 4 || pud->owners[i] == 5) {
            seats[count++] = i;
        }
    }
    if (!netgame && count && setup.shuffle && pud->view_player >= 0) {
        pud->owners[pud->view_player] = 4;
        pud->view_player = seats[(setup.shuffle - 1) % count];
        pud->owners[pud->view_player] = 5;
    }
    if (setup.terrain && setup.terrain <= 4) {
        pud->era = setup.terrain - 1;
        snprintf(map->tileset_name, sizeof(map->tileset_name), "%s", era_names[pud->era]);
    }
    int    bots    = 0;
    int    humans  = netgame && doomcom ? doomcom->numplayers : 1;
    int    local   = pud->view_player;
    bool   enabled = setup.strategy || setup.opponents || setup.start || setup.shuffle || setup.race;
    bool   remove[8] = {false};
    int    spawn[8];
    for (int i = 0; i < 8; ++i) {
        spawn[i] = -1;
        if (pud->owners[i] != 4 && pud->owners[i] != 5) {
            continue;
        }
        bool person = netgame ? i < humans : i == local;
        if (!person && enabled) {
            if (setup.opponents && (setup.opponents == 8 || bots >= setup.opponents)) {
                remove[i] = true;
                pud->owners[i] = 3;
                continue;
            }
            pud->owners[i] = 4;
            static const uint8_t plans[] = {W2_AI_LAND, W2_AI_SEA, W2_AI_AIR, W2_AI_PASSIVE};
            if (setup.strategy && setup.strategy <= sizeof(plans)) {
                pud->ai[i] = plans[setup.strategy - 1];
            }
            ++bots;
        }
        if (!netgame && person && (setup.race == 1 || setup.race == 2)) {
            pud->sides[i] = setup.race - 1;
        }
    }
    for (int i = 0; i < pud->unit_count; ++i) {
        w2_pud_unit_t *u = &pud->units[i];
        int            p = u->player;
        if (p >= 8) {
            continue;
        }
        if (remove[p]) {
            u->type = UINT8_MAX;
            continue;
        }
        if (!netgame && p == local && setup.race) {
            uint8_t twin;
            int side = paired_race(u->type, &twin);
            if (side >= 0 && side != pud->sides[p]) {
                u->type = twin;
            }
        }
        if (!setup.start || (pud->owners[p] != 4 && pud->owners[p] != 5)) {
            continue;
        }
        bool marker = u->type == MT_HUMAN_START_LOCATION - 1 || u->type == MT_ORC_START_LOCATION - 1;
        if (marker || spawn[p] < 0 || u->type == MT_PEASANT - 1 || u->type == MT_PEON - 1) {
            spawn[p] = i;
        }
        u->type = UINT8_MAX;
    }
    for (int i = 0; i < 8; ++i) {
        if (spawn[i] >= 0) {
            pud->units[spawn[i]].type = (pud->sides[i] == 1 ? MT_PEON : MT_PEASANT) - 1;
        }
        if (netgame) {
            match->configured = true;
            match->allies[i] |= UINT32_C(0x40000000) >> i;
            for (int j = 0; j < 8; ++j) {
                if (setup.teams[i] && setup.teams[i] == setup.teams[j]) {
                    match->allies[i]     |= UINT32_C(0x40000000) >> j;
                    map->sight.allies[i] |= UINT32_C(0x40000000) >> j;
                }
            }
        }
    }
    if (!netgame && setup.shuffle && (unsigned)local < 8) {
        if (spawn[local] >= 0) {
            map->camera = (fvec2_t){pud->units[spawn[local]].x, pud->units[spawn[local]].y};
        } else {
            point_at_start(map, pud);
        }
    }
}

static void apply_start_resources(level_t *out, const w2_pud_t *pud) {
    static const int stock[5][3] = {
        { 0, 0, 0 }, { 2000, 1000, 1000 }, { 5000, 2000, 2000 },
        { 10000, 5000, 5000 }, { 30000, 15000, 10000 },
    };
    int mode = start_resources;
    start_resources = 0; /* One load only: restarts and --map keep the map's own. */
    if (mode < 1 || mode > 4) return;
    for (int i = 0; i < 8; ++i)
        if (pud->owners[i] == 4 || pud->owners[i] == 5)
            for (int r = 0; r < 3; ++r) out->player_resources[i][r] = stock[mode][r];
}

bool w2_pud_info_bytes(const uint8_t *data, size_t size, w2_pud_info_t *out) {
    memset(out, 0, sizeof(*out));
    const uint8_t *p = data, *end = data + size, *payload;
    uint32_t length;
    if (!take_section(&p, end, &payload, &length) || !tag_is(data, "TYPE") ||
        length < 8 || memcmp(payload, "WAR2 MAP", 8) != 0) return false;
    while (p < end) {
        const uint8_t *header = p;
        if (!take_section(&p, end, &payload, &length)) break;
        if (tag_is(header, "DESC")) {
            memcpy(out->description, payload, length < 32 ? length : 32);
        } else if (tag_is(header, "DIM ") && length >= 4) {
            out->width = read_u16_le(payload);
            out->height = read_u16_le(payload + 2);
        } else if ((tag_is(header, "ERA ") || tag_is(header, "ERAX")) && length >= 1) {
            out->era = payload[0] < 4 ? payload[0] : 0;
        } else if (tag_is(header, "OWNR")) {
            memcpy(out->owners, payload, length < 16 ? length : 16);
        } else if (tag_is(header, "SIDE")) {
            memcpy(out->sides, payload, length < 16 ? length : 16);
        }
    }
    return out->width > 0 && out->height > 0;
}

bool w2_pud_info(const char *path, w2_pud_info_t *out) {
    blob_t file;
    if (!W_ReadFile(path, &file)) return false;
    bool ok = w2_pud_info_bytes(file.bytes, file.size, out);
    W_FreeFile(&file);
    return ok;
}

bool w2_campaign_infos(const char *root, bool orc, w2_pud_info_t infos[W2_CAMPAIGN_LEVELS]) {
    char archive_path[1100];
    memset(infos, 0, sizeof(*infos) * W2_CAMPAIGN_LEVELS);
    snprintf(archive_path, sizeof(archive_path), "%s/DATA/MAINDAT.WAR", root ? root : "data/WAR2");
    w2_archive_t arc;
    if (!w2_archive_open(&arc, archive_path)) return false;
    bool any = false;
    for (int level = 0; level < W2_CAMPAIGN_LEVELS; ++level) {
        w2_blob_t blob = { 0 };
        if (!w2_archive_extract(&arc, W2_CAMPAIGN_ENTRY + 2 * level + (orc ? 1 : 0), &blob)) continue;
        any = w2_pud_info_bytes(blob.data, blob.size, &infos[level]) || any;
        w2_blob_free(&blob);
    }
    w2_archive_close(&arc);
    return any;
}

bool w2_extract_campaign_level(const char *root, int level, bool orc, char *path, size_t size) {
    if (level < 1 || level > W2_LAST_LEVEL) return false;
    char name[64];
    snprintf(name, sizeof(name), "campaign-level%02d%c.pud", level, orc ? 'o' : 'h');
    int first = W2_CAMPAIGN_ENTRY;
    if (level > W2_CAMPAIGN_LEVELS) {
        first = W2_PORTAL_ENTRY;
        level -= W2_CAMPAIGN_LEVELS;
    }
    return w2_extract_map(root, first + 2 * (level - 1) + (orc ? 1 : 0), name, path, size);
}

bool w2_extract_map(const char *root, int entry, const char *name, char *path, size_t size) {
    if (!D_UserDirectory()[0]) return false;
    char archive_path[1100];
    /* The driver joins a relative map to the data root, so hand it an absolute path. */
    char directory[1100];
    if (D_UserDirectory()[0] != '/' && getcwd(directory, sizeof(directory))) {
        char joined[1100];
        M_PathJoin(joined, sizeof(joined), directory, D_UserDirectory());
        M_PathJoin(path, size, joined, name);
    } else {
        M_PathJoin(path, size, D_UserDirectory(), name);
    }
    snprintf(archive_path, sizeof(archive_path), "%s/DATA/MAINDAT.WAR", root ? root : "data/WAR2");
    w2_archive_t arc;
    if (!w2_archive_open(&arc, archive_path)) return false;
    w2_blob_t blob = { 0 };
    w2_pud_info_t info;
    bool ok = w2_archive_extract(&arc, entry, &blob) && w2_pud_info_bytes(blob.data, blob.size, &info);
    if (ok) {
        FILE *file = fopen(path, "wb");
        ok = file && fwrite(blob.data, 1, blob.size, file) == blob.size;
        if (file && fclose(file)) ok = false;
    }
    w2_blob_free(&blob);
    w2_archive_close(&arc);
    return ok;
}

/* Appendix B of the PUD format: the 52 UGRD slots, as our upgrade ids (0: none). */
static const uint8_t pud_upgrades[52] = {
    W2_UPGRADE_SWORD1, W2_UPGRADE_SWORD2, W2_UPGRADE_AXE1, W2_UPGRADE_AXE2,
    W2_UPGRADE_ARROW1, W2_UPGRADE_ARROW2, W2_UPGRADE_THROWING_AXE1, W2_UPGRADE_THROWING_AXE2,
    W2_UPGRADE_HUMAN_SHIELD1, W2_UPGRADE_HUMAN_SHIELD2, W2_UPGRADE_ORC_SHIELD1, W2_UPGRADE_ORC_SHIELD2,
    W2_UPGRADE_HUMAN_CANNON1, W2_UPGRADE_HUMAN_CANNON2, W2_UPGRADE_ORC_CANNON1, W2_UPGRADE_ORC_CANNON2,
    W2_UPGRADE_HUMAN_SHIP_ARMOR1, W2_UPGRADE_HUMAN_SHIP_ARMOR2,
    W2_UPGRADE_ORC_SHIP_ARMOR1, W2_UPGRADE_ORC_SHIP_ARMOR2,
    W2_UPGRADE_CATAPULT1, W2_UPGRADE_CATAPULT2, W2_UPGRADE_BALLISTA1, W2_UPGRADE_BALLISTA2,
    W2_UPGRADE_RANGER, W2_UPGRADE_LONGBOW, W2_UPGRADE_RANGER_SCOUTING, W2_UPGRADE_MARKSMANSHIP,
    W2_UPGRADE_BERSERKER, W2_UPGRADE_LIGHT_AXES, W2_UPGRADE_BERSERKER_SCOUTING, W2_UPGRADE_REGENERATION,
    W2_UPGRADE_OGRE_MAGE, W2_UPGRADE_PALADIN, W2_UPGRADE_NONE /* holy vision */, W2_UPGRADE_HEALING,
    W2_UPGRADE_EXORCISM, W2_UPGRADE_FLAME_SHIELD, W2_UPGRADE_NONE /* fireball */, W2_UPGRADE_SLOW,
    W2_UPGRADE_INVISIBILITY, W2_UPGRADE_POLYMORPH, W2_UPGRADE_BLIZZARD, W2_UPGRADE_NONE /* eye of kilrogg */,
    W2_UPGRADE_BLOODLUST, W2_UPGRADE_RAISE_DEAD, W2_UPGRADE_NONE /* death coil */, W2_UPGRADE_WHIRLWIND,
    W2_UPGRADE_HASTE, W2_UPGRADE_UNHOLY_ARMOR, W2_UPGRADE_RUNES, W2_UPGRADE_DEATH_AND_DECAY,
};

/* offsets in the CD records, excluding the PUD's two-byte use-default marker */
enum { UDTA_UNITS = 110, UGRD_UPGRADES = 52 };
enum {
    UDTA_SIGHT    = 1236, UDTA_HP          = 1676, UDTA_BUILD_TIME = 2006, UDTA_GOLD     = 2116,
    UDTA_LUMBER   = 2226, UDTA_OIL         = 2336, UDTA_RANGE      = 3326, UDTA_AI_RANGE = 3436,
    UDTA_PERSON   = 3546, UDTA_ARMOR       = 3656, UDTA_PRIORITY   = 3876, UDTA_BASIC    = 3986,
    UDTA_PIERCING = 4096, UDTA_REPAIR      = 4756, UDTA_POINTS     = 4924, UDTA_TARGETS  = 5144
};
enum { UGRD_TIME = 0, UGRD_GOLD = 52, UGRD_LUMBER = 156, UGRD_OIL = 260 };

static int decode_tables(const uint8_t *udta, const uint8_t *ugrd, rulepatchset_t *out) {
    int before = out->count;
    if (udta) {
        for (int unit = 0; unit < UDTA_UNITS; ++unit) {
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_SIGHT, (int32_t)read_u32_le(udta + UDTA_SIGHT + unit * 4));
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_HP, read_u16_le(udta + UDTA_HP + unit * 2));
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_BUILD_TIME, udta[UDTA_BUILD_TIME + unit]);
            /* Costs are stored in tenths. */
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_GOLD, udta[UDTA_GOLD + unit] * 10);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_LUMBER, udta[UDTA_LUMBER + unit] * 10);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_OIL, udta[UDTA_OIL + unit] * 10);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_RANGE, udta[UDTA_RANGE + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_ARMOR, udta[UDTA_ARMOR + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_BASIC, udta[UDTA_BASIC + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_PIERCING, udta[UDTA_PIERCING + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_POINTS, read_u16_le(udta + UDTA_POINTS + unit * 2));
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_AI_RANGE,    udta[UDTA_AI_RANGE + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_HUMAN_RANGE, udta[UDTA_PERSON + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_PRIORITY,    udta[UDTA_PRIORITY + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_REPAIR,      udta[UDTA_REPAIR + unit]);
            R_PatchAdd(out, W2_PATCH_UNIT, unit, W2_UNIT_TARGETS,     udta[UDTA_TARGETS + unit]);
        }
    }
    if (ugrd) {
        for (int slot = 0; slot < UGRD_UPGRADES; ++slot) {
            int id = pud_upgrades[slot];
            if (!id) continue;
            R_PatchAdd(out, W2_PATCH_UPGRADE, id, W2_UPGRADE_FIELD_TIME, ugrd[UGRD_TIME + slot]);
            R_PatchAdd(out, W2_PATCH_UPGRADE, id, W2_UPGRADE_FIELD_GOLD, read_u16_le(ugrd + UGRD_GOLD + slot * 2));
            R_PatchAdd(out, W2_PATCH_UPGRADE, id, W2_UPGRADE_FIELD_LUMBER, read_u16_le(ugrd + UGRD_LUMBER + slot * 2));
            R_PatchAdd(out, W2_PATCH_UPGRADE, id, W2_UPGRADE_FIELD_OIL, read_u16_le(ugrd + UGRD_OIL + slot * 2));
        }
    }
    return out->count - before;
}

int        w2_decode_rules(const uint8_t *udta, size_t udta_size, const uint8_t *ugrd, size_t ugrd_size, rulepatchset_t *out) {
    const uint8_t *units    = udta && udta_size >= W2_UDTA_SIZE && !read_u16_le(udta) ? udta + 2 : NULL;
    const uint8_t *upgrades = ugrd && ugrd_size >= W2_UGRD_SIZE && !read_u16_le(ugrd) ? ugrd + 2 : NULL;
    return decode_tables(units, upgrades, out);
}

/* CD 0x2c4b7 reads resources 1472 and 1001 independently when a scenario
 * requests defaults. Older discs carry only the base unit table at 1000. */
bool       G_LoadLevelData(const char *root, level_t *map) {
    if (!map || !map->native_data || !map->mission || !root) {
        return false;
    }
    char         path[1100];
    w2_archive_t archive = {0};
    M_PathJoin(path, sizeof(path), root, "DATA/MAINDAT.WAR");
    if (!w2_archive_open(&archive, path)) {
        return true;
    }
    /* explicit map patches were applied by G_DoLoadLevel. A standard
     * game uses the Wargus definitions, v1 recordings use the CD tables. */
    bool use_units    = W2_Legacy();
    bool use_upgrades = W2_Legacy();
    for (int i = 0; i < g_rulepatch.count; ++i) {
        use_units    &= g_rulepatch.entries[i].table != W2_PATCH_UNIT;
        use_upgrades &= g_rulepatch.entries[i].table != W2_PATCH_UPGRADE;
    }
    w2_blob_t units    = {0};
    w2_blob_t upgrades = {0};
    if (use_units && (!w2_archive_extract(&archive, 472, &units) || units.size != 5948)) {
        w2_blob_free(&units);
        if (!w2_archive_extract(&archive, 0, &units) || units.size != W2_UDTA_SIZE - 2) {
            w2_blob_free(&units);
        }
    }
    if (use_upgrades && (!w2_archive_extract(&archive, 1, &upgrades) || upgrades.size != W2_UGRD_SIZE - 2)) {
        w2_blob_free(&upgrades);
    }
    if (decode_tables(units.data, upgrades.data, &g_rulepatch)) {
        R_PatchApply(&g_rulepatch);
    }
    w2_blob_free(&units);
    w2_blob_free(&upgrades);
    w2_blob_t animations = {0};
    if (w2_archive_extract(&archive, 278, &animations)) {
        if (!w2_load_animations(map->native_data, &animations)) {
            fprintf(stderr, "warcraft-2: invalid MAINDAT 278, using fallback timings\n");
        }
        w2_blob_free(&animations);
    }
    w2_scripts_load(&archive, map);
    w2_archive_close(&archive);
    return true;
}

/* ALOW: four sets of 16 players, one little-endian 32-bit mask each. A unit
 * or research is allowed to a player when its bit is set in the set of
 * starting allowances or in the set that forces it allowed; the masks cover
 * unit types 0 to 31 and the first 32 UGRD slots. No retail PUD ships the
 * section and no document in reference/ describes it, so this layout follows
 * the common PUD specification as recalled and is untested against a map from
 * the original editor. Banned entries only; sections of another size are ignored. */
enum { ALOW_SET_UNITS, ALOW_SET_UNITS_FORCED, ALOW_SET_UPGRADES, ALOW_SET_UPGRADES_FORCED, ALOW_SETS };
enum { ALOW_PLAYERS = 16, ALOW_SIZE = ALOW_SETS * ALOW_PLAYERS * 4 };

int w2_decode_allow(const uint8_t *alow, size_t size, rulepatchset_t *out) {
    if (!alow || size != ALOW_SIZE) return 0;
    int before = out->count;
    for (int player = 0; player < 8; ++player) {
        uint32_t units = read_u32_le(alow + (ALOW_SET_UNITS * ALOW_PLAYERS + player) * 4) |
                         read_u32_le(alow + (ALOW_SET_UNITS_FORCED * ALOW_PLAYERS + player) * 4);
        uint32_t upgrades = read_u32_le(alow + (ALOW_SET_UPGRADES * ALOW_PLAYERS + player) * 4) |
                            read_u32_le(alow + (ALOW_SET_UPGRADES_FORCED * ALOW_PLAYERS + player) * 4);
        for (int bit = 0; bit < 32; ++bit) {
            if (!(units & (1u << bit)))
                R_PatchAdd(out, W2_PATCH_ALLOW, player, W2_ALLOW_UNIT * 256 + bit, 1);
            if (!(upgrades & (1u << bit)) && bit < UGRD_UPGRADES && pud_upgrades[bit])
                R_PatchAdd(out, W2_PATCH_ALLOW, player, W2_ALLOW_UPGRADE * 256 + pud_upgrades[bit], 1);
        }
    }
    return out->count - before;
}

bool w2_load_pud(const char *path, level_t *out) {
    if (!out) return false;
    P_FreeLevel(out);
    blob_t file;
    if (!W_ReadFile(path, &file)) {
        fprintf(stderr, "warcraft-2: cannot read %s\n", path);
        return false;
    }
    const uint8_t *p = file.bytes;
    const uint8_t *end = file.bytes + file.size;
    const uint8_t *payload = NULL;
    uint32_t length = 0;
    if (!take_section(&p, end, &payload, &length) || !tag_is(file.bytes, "TYPE") ||
        length < 8 || memcmp(payload, "WAR2 MAP", 8) != 0) {
        fprintf(stderr, "warcraft-2: %s is not a WAR2 MAP\n", path);
        W_FreeFile(&file);
        return false;
    }

    w2_pud_t *pud = calloc(1, sizeof(*pud));
    if (!pud) { W_FreeFile(&file); return false; }
    pud->view_player = -1;
    int width = 0, height = 0, ver = -1;
    const uint8_t *mtxm = NULL, *sqm = NULL, *units = NULL, *udta = NULL, *ugrd = NULL, *alow = NULL, *regm = NULL;
    uint32_t       mtxm_len = 0, sqm_len = 0, unit_len = 0, udta_len = 0, ugrd_len = 0, alow_len = 0, regm_len = 0;
    bool failed = false;

    while (p < end) {
        const uint8_t *header = p;
        if (!take_section(&p, end, &payload, &length)) { failed = true; break; }
        if (tag_is(header, "VER ")) {
            if (length < 1) { failed = true; break; }
            ver = length >= 2 ? read_u16_le(payload) : payload[0];
            if (ver != 0x11 && ver != 0x13) {
                fprintf(stderr, "warcraft-2: %s version %d is not 0x11 or 0x13\n", path, ver);
                failed = true;
                break;
            }
        } else if (tag_is(header, "OWNR")) {
            int n = length < 16 ? (int)length : 16;
            memcpy(pud->owners, payload, (size_t)n);
            for (int i = 0; i < n; ++i)
                if (pud->owners[i] == 5 && pud->view_player < 0) pud->view_player = i;
        } else if (tag_is(header, "ERA ") || tag_is(header, "ERAX")) {
            if (length < 1) { failed = true; break; }
            pud->era = payload[0];
            if (pud->era < 0 || pud->era > 3) {
                fprintf(stderr, "warcraft-2: era %d is outside 0..3\n", pud->era);
                pud->era = 0;
            }
        } else if (tag_is(header, "DIM ")) {
            if (length < 4) { failed = true; break; }
            width = read_u16_le(payload);
            height = read_u16_le(payload + 2);
        } else if (tag_is(header, "SIDE")) {
            int n = length < 16 ? (int)length : 16;
            memcpy(pud->sides, payload, (size_t)n);
        } else if (tag_is(header, "AIPL")) {
            int n = length < 16 ? (int)length : 16;
            memcpy(pud->ai, payload, (size_t)n);
        } else if (tag_is(header, "SGLD") || tag_is(header, "SLBR") || tag_is(header, "SOIL")) {
            int which = tag_is(header, "SGLD") ? 0 : tag_is(header, "SLBR") ? 1 : 2;
            int slots = (int)(length / 2);
            if (slots > 16) slots = 16;
            for (int i = 0; i < slots && i < 8; ++i)
                out->player_resources[i][which] = read_u16_le(payload + (size_t)i * 2);
        } else if (tag_is(header, "MTXM")) {
            mtxm = payload;
            mtxm_len = length;
        } else if (tag_is(header, "SQM ")) {
            sqm = payload;
            sqm_len = length;
        } else if (tag_is(header, "REGM")) {
            regm     = payload;
            regm_len = length;
        } else if (tag_is(header, "UNIT")) {
            units = payload;
            unit_len = length;
        } else if (tag_is(header, "UDTA")) {
            udta = payload;
            udta_len = length;
        } else if (tag_is(header, "UGRD")) {
            ugrd = payload;
            ugrd_len = length;
        } else if (tag_is(header, "ALOW")) {
            alow = payload;
            alow_len = length;
        }
    }
    pud->ver = ver;
    if (failed || width < 1 || height < 1 || width > 256 || height > 256 || !mtxm) {
        fprintf(stderr, "warcraft-2: %s is missing DIM or MTXM\n", path);
        destroy_pud(pud);
        W_FreeFile(&file);
        return false;
    }
    size_t cells = (size_t)width * (size_t)height;
    if (mtxm_len < cells * 2u) {
        fprintf(stderr, "warcraft-2: MTXM is %u bytes for a %dx%d map\n", mtxm_len, width, height);
        destroy_pud(pud);
        W_FreeFile(&file);
        return false;
    }

    out->width = width;
    out->height = height;
    out->tile_ids = calloc(cells, sizeof(uint16_t));
    out->blocked = calloc(cells, 1);
    out->cell_terrain = calloc(cells, 1);
    out->cell_solid = calloc(cells, 1);
    out->speeds = calloc(1, sizeof(terrainspeeds_t));
    if (!out->tile_ids || !out->blocked || !out->cell_terrain || !out->cell_solid || !out->speeds) {
        destroy_pud(pud);
        W_FreeFile(&file);
        P_FreeLevel(out);
        return false;
    }
    fill_speeds(out->speeds);
    snprintf(out->tileset_name, sizeof(out->tileset_name), "%s",
             era_names[pud->era >= 0 && pud->era <= 3 ? pud->era : 0]);
    for (size_t i = 0; i < cells; ++i) {
        uint16_t value = read_u16_le(mtxm + i * 2u);
        out->tile_ids[i] = value;
        if (w2_wall_tile(value)) {
            out->cell_solid[i] = 1;
            out->blocked[i] = 1;
        }
    }
    if (!sqm || sqm_len < cells * 2u) {
        fprintf(stderr, "warcraft-2: %s has no SQM; treating every cell as land\n", path);
    } else {
        for (size_t i = 0; i < cells; ++i) {
            uint8_t terrain = terrain_of(read_u16_le(sqm + i * 2u));
            /* Rocks share the forest bit in SQM; the tile tells them apart. */
            if (terrain == 2 && w2_rock_tile(out->tile_ids[i])) terrain = W2_TERRAIN_ROCK;
            /* A wall is solid through cell_solid; whatever SQM says, it is not a tree. */
            if (w2_wall_tile(out->tile_ids[i])) terrain = 0;
            out->cell_terrain[i] = terrain;
            if (terrain != 0) out->blocked[i] = 1;
        }
    }
    w2_walls_init(out);
    if (units && unit_len >= 8) {
        int count = (int)(unit_len / 8u);
        pud->units = calloc((size_t)count, sizeof(w2_pud_unit_t));
        if (!pud->units) {
            destroy_pud(pud);
            W_FreeFile(&file);
            P_FreeLevel(out);
            return false;
        }
        pud->unit_count = count;
        pud->circle_cell = -1;
        for (int i = 0; i < count; ++i) {
            const uint8_t *rec = units + (size_t)i * 8u;
            pud->units[i] = (w2_pud_unit_t){
                .x = read_u16_le(rec),
                .y = read_u16_le(rec + 2),
                .type = rec[4],
                .player = rec[5],
                .data = read_u16_le(rec + 6),
            };
            const w2_pud_unit_t *record = &pud->units[i];
            if (record->type + 1 == MT_CIRCLE_OF_POWER && L_Contains(out, record->x, record->y)) {
                pud->circle_cell = L_Index(out, record->x, record->y);
            }
        }
        /* both the Orc 9 objective and disembarkation use the original
         * REGM words, independent of obstacles added during play */
        if (regm && regm_len >= cells * 2) {
            pud->regions = malloc(2 * cells * sizeof(*pud->regions));
            if (!pud->regions) {
                destroy_pud(pud);
                W_FreeFile(&file);
                P_FreeLevel(out);
                return false;
            }
            pud->initial_regions = pud->regions + cells;
            for (size_t i = 0; i < cells; ++i) {
                pud->regions[i]          = read_u16_le(regm + 2 * i);
                pud->initial_regions[i]  = pud->regions[i];
                pud->region_digest      += (uint32_t)pud->regions[i] * (uint32_t)(i + 1);
            }
        }
    }
    /* The map's own unit and upgrade data, applied by G_DoLoadLevel. */
    g_rulepatch.count = 0;
    w2_decode_rules(udta, udta_len, ugrd, ugrd_len, &g_rulepatch);
    w2_decode_allow(alow, alow_len, &g_rulepatch);
    out->has_camera = true;
    point_at_start(out, pud);
    snprintf(out->map_path, sizeof(out->map_path), "%s", path);
    out->native_data = pud;
    out->destroy_native_data = destroy_pud;
    W_FreeFile(&file);
    apply_start_resources(out, pud);
    if (!w2_init_resources(out)) { P_FreeLevel(out); return false; }
    return true;
}

void w2_mark_footprint(int x, int y, isize2_t foot) {
    for (int yy = 0; yy < foot.h; ++yy)
        for (int xx = 0; xx < foot.w; ++xx) {
            int cx = x + xx, cy = y + yy;
            if (!L_Contains(&level, cx, cy)) continue;
            int index = L_Index(&level, cx, cy);
            level.cell_solid[index] = 1;
            level.blocked[index] = 1;
        }
}

void w2_clear_footprint(int x, int y, isize2_t foot) {
    for (int yy = 0; yy < foot.h; ++yy)
        for (int xx = 0; xx < foot.w; ++xx) {
            int cx = x + xx, cy = y + yy;
            if (!L_Contains(&level, cx, cy)) continue;
            int index = L_Index(&level, cx, cy);
            level.cell_solid[index] = 0;
            level.blocked[index] = level.cell_terrain && level.cell_terrain[index] != 0;
        }
}

static uint8_t allegiance_for(const w2_pud_t *pud, uint8_t player) {
    if (player < 8 && player == (uint8_t)consoleplayer) return ALLEGIANCE_PLAYER;
    if (player >= 8) return ALLEGIANCE_NEUTRAL;
    if (pud && (pud->owners[player] == 2 || pud->owners[player] == 6)) {
        return ALLEGIANCE_NEUTRAL;
    }
    return ALLEGIANCE_ENEMY;
}

/* A player slot that has a start location and nothing else on the map is a
 * melee start: its side's faction says what stands there. */
static int spawn_start_units(const w2_pud_t *pud, const bool *placed) {
    int spawned = 0;
    for (int i = 0; i < pud->unit_count; ++i) {
        const w2_pud_unit_t *rec = &pud->units[i];
        if (rec->type != MT_HUMAN_START_LOCATION - 1 && rec->type != MT_ORC_START_LOCATION - 1) continue;
        int player = rec->player;
        if (player >= 8 || placed[player] || (pud->owners[player] != 4 && pud->owners[player] != 5)) continue;
        startplace_t places[16];
        int count = R_StartPlacements(&g_ruleset.factions[pud->sides[player] == 1],
                                      (ivec2_t){ rec->x, rec->y }, places, 16);
        for (int p = 0; p < count; ++p) {
            const mobjinfo_t *info = &mobjinfo[places[p].type];
            isize2_t foot = info->w2.footprint;
            fixed2_t at = { places[p].at.x * FIXED_ONE + foot.w * (FIXED_ONE / 2),
                            places[p].at.y * FIXED_ONE + foot.h * (FIXED_ONE / 2) };
            mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), places[p].type);
            if (!unit) return spawned;
            unit->owner = (uint8_t)player;
            unit->team = player;
            unit->allegiance = allegiance_for(pud, (uint8_t)player);
            unit->core.angle = ANG270;
            if (info->w2.flags & W2_STRUCTURE) w2_mark_footprint(places[p].at.x, places[p].at.y, foot);
            ++spawned;
        }
    }
    return spawned;
}

int w2_spawn_units(void) {
    const w2_pud_t *pud = level.native_data;
    if (!pud) return 0;
    int spawned = 0;
    bool          placed[8] = {false};
    int           prisoners = 0;
    w2_mission_t *mission   = level.mission;
    for (int i = 0; i < pud->unit_count; ++i) {
        const w2_pud_unit_t *rec = &pud->units[i];
        if (rec->type >= W2_TYPE_COUNT) continue;
        const mobjinfo_t *info = &mobjinfo[rec->type + 1];
        if (!info->name || (info->w2.flags & W2_SKIP)) continue;
        if (rec->player < 8) placed[rec->player] = true;
        isize2_t foot = info->w2.footprint;
        fixed2_t at = { FIXED_FROM_INT(rec->x) + foot.w * (FIXED_ONE / 2), FIXED_FROM_INT(rec->y) + foot.h * (FIXED_ONE / 2) };
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), (uint16_t)(rec->type + 1));
        if (!unit) break;
        unit->owner = rec->player;
        unit->team = rec->player < 8 ? rec->player : 8;
        unit->allegiance = allegiance_for(pud, rec->player);
        /* CD 0x2be9c excludes preassigned fighters from the available forces */
        if (mission && rec->player < 8 && mission->scripts.player[rec->player].pc && (uint8_t)rec->data && (unit->traits & (MF_MOBILE | MF_HARVESTER | MF_ATTACK)) == (MF_MOBILE | MF_ATTACK)) {
            unit->w2.guard_post = 1 + L_Index(&level, rec->x, rec->y);
        }
        if (rec->player < 8 && (pud->owners[rec->player] == 6 || pud->owners[rec->player] == 7)) {
            if (pud->owners[rec->player] == 6) {
                unit->traits |= MF_NOAUTOTARGET;
            }
            /* the CD routine at 0x2be30 marks both rescue slots before transfer. The
             * counted escorts in entries 194, 210 and 446 have 6, 8 and 7 movers. */
            if (mission && (info->w2.flags & W2_MOBILE) && prisoners < 8) {
                mission->prisoners[prisoners++] = unit->id;
            }
        }
        if (mission && !mission->campaign.orc && mission->campaign.number == 23 && unit->type_id == MT_RUNESTONE) {
            unit->hp = 400;
        }
        unit->core.angle = ANG270;
        if ((info->w2.flags & W2_STRUCTURE) && unit->type_id != MT_CIRCLE_OF_POWER) {
            w2_mark_footprint(rec->x, rec->y, foot);
        }
        if ((rec->type == 92 || rec->type == 93 || rec->type == 86 || rec->type == 87) &&
            L_Contains(&level, rec->x + foot.w - 1, rec->y + foot.h - 1)) {
            /* CD 0x2be72 uses only the low byte, with zero meaning 120 lots */
            int lots = (uint8_t)rec->data;
            level.resource_vents[level.resource_vent_count++] = (resourcevent_t){
                .cell = {rec->x, rec->y}, .attachment = at, .footprint = foot,
                .amount = (lots ? lots : 120) * 2500, .rate = 100, .resource_type = rec->type == 92 ? 0 : 2,
                .active = true, .source_id = unit->id,
            };
        }
        spawned++;
    }
    return spawned + spawn_start_units(pud, placed);
}

int w2_era_palette(int era) {
    if (era == 1) return 18;
    if (era == 2 || era == 3) return 10;
    return 2;
}

static const char *maindat_path(const char *root, char *dst, size_t dst_size) {
    snprintf(dst, dst_size, "%s/DATA/MAINDAT.WAR", root ? root : "data/WAR2");
    return dst;
}

static bool load_named_sprite(const w2_archive_t *arc, const uint32_t palette[256],
                              int era, int pud, spritesheet_t *out, int *phases) {
    const mobjinfo_t *unit = &mobjinfo[pud + 1];
    int entry = w2_grp_entry(unit, era, arc->count);
    if (!entry && pud + 1 == MT_DEATHWING) {
        /* Classic PUDs leave type 35 unused. The expansion's default UDTA
         * omits the PUD use-default word. Its first graphic table names
         * MAINDAT resource 1036 for Deathwing and 0x8000 | 1036 for Dragon. */
        w2_blob_t defaults = {0};
        if (w2_archive_extract(arc, 472, &defaults) && defaults.size == 5948) {
            const uint8_t *graphics = defaults.data + 2 * UDTA_UNITS;
            if (read_u16_le(graphics + 2 * pud) == 1036 &&
                read_u16_le(graphics + 2 * (MT_DRAGON - 1)) == (0x8000 | 1036)) entry = 36;
        }
        w2_blob_free(&defaults);
    }
    if (!entry) {
        fprintf(stderr, "warcraft-2: no GRP entry for %s\n", unit->name ? unit->name : "unit");
        return false;
    }
    w2_blob_t blob;
    if (!w2_archive_extract(arc, entry, &blob)) {
        fprintf(stderr, "warcraft-2: cannot extract entry %d (%s)\n",
                entry, unit->name ? unit->name : "unit");
        return false;
    }
    bool directional = (unit->w2.flags & W2_MOBILE) != 0;
    bool ok = w2_decode_grp(&blob, palette, out, directional, phases);
    w2_blob_free(&blob);
    if (!ok) {
        fprintf(stderr, "warcraft-2: GRP %d (%s) did not decode\n",
                entry, unit->name ? unit->name : "unit");
        return false;
    }
    int matched = w2_install_team_colors(out, palette);
    if (matched < 4)
        fprintf(stderr, "warcraft-2: palette matched %d/4 red team shades\n", matched);
    w2_build_states(pud, phases ? *phases : 1);
    return true;
}

bool w2_load_assets(const char *data_root, const level_t *map, const char *sprite_name,
                    tileset_t *tileset, spritesheet_t *unit_sprite) {
    char path[1024];
    w2_archive_t arc;
    if (!w2_archive_open(&arc, maindat_path(data_root, path, sizeof(path)))) return false;
    const w2_pud_t *pud = map ? map->native_data : NULL;
    int era = pud ? pud->era : 0;
    if (!w2_decode_tileset(&arc, era, tileset)) {
        w2_archive_close(&arc);
        return false;
    }
    int named = w2_pud_named(sprite_name);
    if (named < 0) named = 0;
    uint32_t palette[256];
    w2_blob_t pal;
    int phases = 1;
    bool ok = w2_archive_extract(&arc, w2_map_palette(&arc, era), &pal) &&
              w2_decode_palette(&pal, palette) &&
              load_named_sprite(&arc, palette, era, named, unit_sprite, &phases);
    w2_blob_free(&pal);
    w2_archive_close(&arc);
    if (!ok) R_FreeTileset(tileset);
    return ok;
}

bool w2_load_runtime_sprites(const char *data_root, const level_t *map,
                             mobj_t *const *units, int unit_count, spritecache_t *cache) {
    /* training a second unit of the same type already has every sheet.
     * The shared sprites follow the PUD types in the bound state table. */
    const sightmemory_t *memory = NULL;
    int                  known  = P_SightMemory(&memory);
    if (cache->sprites && cache->numsprites == W2_SPRITE_COUNT && cache->turrets) {
        bool ready = true;
        for (int i = W2_TYPE_COUNT; i < W2_SPRITE_COUNT && ready; ++i) {
            ready = cache->sprites[i] != NULL;
        }
        for (int i = 0; i < unit_count && ready; ++i) {
            int type = units[i] ? units[i]->type_id : 0;
            if (type > 0 && type <= W2_TYPE_COUNT && type != MT_HUMAN_WALL && type != MT_ORC_WALL && mobjinfo[type].name) {
                ready = cache->sprites[type - 1] != NULL;
            }
        }
        for (int i = 0; i < known && ready; ++i) {
            int sprite = memory[i].core.sprite_id;
            if ((unsigned)sprite < W2_TYPE_COUNT) {
                ready = cache->sprites[sprite] != NULL;
            }
        }
        if (ready) {
            return true;
        }
    }
    char path[1024];
    w2_archive_t arc;
    if (!w2_archive_open(&arc, maindat_path(data_root, path, sizeof(path)))) return false;
    const w2_pud_t *pud = map ? map->native_data : NULL;
    int era = pud ? pud->era : 0;
    w2_blob_t pal;
    uint32_t palette[256];
    if (!w2_archive_extract(&arc, w2_map_palette(&arc, era), &pal) || !w2_decode_palette(&pal, palette)) {
        w2_blob_free(&pal);
        w2_archive_close(&arc);
        return false;
    }
    w2_blob_free(&pal);
    bool ok = true;
    /* a remembered building can be absent from the restored world */
    for (int i = 0; i < unit_count + known; ++i) {
        int type = i >= unit_count ? memory[i - unit_count].core.sprite_id : units[i] ? (int)units[i]->type_id - 1 : -1;
        if ((unsigned)type >= W2_TYPE_COUNT || type == MT_HUMAN_WALL - 1 || type == MT_ORC_WALL - 1) {
            continue;
        }
        const char *name = mobjinfo[type + 1].name;
        if (!name || R_CacheFind(cache, name)) continue;
        if (cache->count >= MAX_DECORATION_SPRITES) { ok = false; break; }
        cachedsprite_t *slot = &cache->entries[cache->count];
        memset(slot, 0, sizeof(*slot));
        int phases = 1;
        if (!load_named_sprite(&arc, palette, era, type, &slot->sprite, &phases)) {
            R_FreeSprite(&slot->sprite);
            ok = false;
            continue;
        }
        snprintf(slot->name, sizeof(slot->name), "%s", name);
        cache->count++;
    }
    if (!w2_load_shared_sprites(&arc, palette, era, cache)) ok = false;
    w2_archive_close(&arc);
    if (!R_BindSprites(cache, &game_info)) ok = false;
    return ok;
}

bool w2_cache_unit_sprite(const char *root, spritecache_t *cache, int pud) {
    if (pud == MT_HUMAN_WALL - 1 || pud == MT_ORC_WALL - 1) {
        return true;
    }
    if (!cache || pud < 0 || pud >= W2_TYPE_COUNT || !mobjinfo[pud + 1].name) return false;
    if (R_CacheFind(cache, mobjinfo[pud + 1].name)) return true;
    if (cache->count >= MAX_DECORATION_SPRITES) return false;
    char path[1024];
    w2_archive_t arc;
    if (!w2_archive_open(&arc, maindat_path(root, path, sizeof(path)))) return false;
    const w2_pud_t *map = level.native_data;
    int era = map ? map->era : 0;
    w2_blob_t pal = { 0 };
    uint32_t palette[256];
    bool ok = w2_archive_extract(&arc, w2_map_palette(&arc, era), &pal) && w2_decode_palette(&pal, palette);
    w2_blob_free(&pal);
    if (!ok) {
        w2_archive_close(&arc);
        return false;
    }
    cachedsprite_t *slot = &cache->entries[cache->count];
    memset(slot, 0, sizeof(*slot));
    int phases = 1;
    if (!load_named_sprite(&arc, palette, era, pud, &slot->sprite, &phases)) {
        R_FreeSprite(&slot->sprite);
        w2_archive_close(&arc);
        return false;
    }
    snprintf(slot->name, sizeof(slot->name), "%s", mobjinfo[pud + 1].name);
    cache->count++;
    w2_archive_close(&arc);
    return R_BindSprites(cache, &game_info);
}

/* Carrier sheets, and the site art every structure shares: the land
 * construction site (MAINDAT 252) and the destroyed site in its era
 * (121 forest, 163 winter, 191 wasteland and swamp; 189/190/188 small). */
bool w2_load_shared_sprites(const w2_archive_t *arc, const uint32_t palette[256], int era,
                            spritecache_t *cache) {
    static const char *const names[] = { "peasant-gold", "peasant-lumber", "peon-gold", "peon-lumber",
        "construction-site", "destroyed-site", "small-destroyed-site",
        "human-tanker-full", "orc-tanker-full", "human-shipyard-site", "orc-shipyard-site",
        "human-oil-well-site", "orc-oil-well-site", "human-refinery-site", "orc-refinery-site",
        "human-foundry-site", "orc-foundry-site", "corpse"};
    static const int rubble[4] = { 121, 163, 191, 191 }, small[4] = { 189, 190, 188, 188 };
    if (era < 0 || era > 3) era = 0;
    int shore = era == 1 ? 263 : 253, well = era == 1 ? 265 : era >= 2 ? 271 : 255;
    int refinery = era == 1 ? 267 : 257, foundry = era == 1 ? 269 : 259;
    const int entries[] = {124, 122, 125, 123, 252, rubble[era], small[era], 126, 127,
        shore, shore + 1, well, well + 1, refinery, refinery + 1, foundry, foundry + 1, 120};
    int shared = sizeof(entries) / sizeof(*entries);
    for (int i = 0; i < shared + W2_FX_COUNT; ++i) {
        const char *name = i < shared ? names[i] : w2_effects[i - shared].name;
        int entry = i < shared ? entries[i] : 324 + i - shared;
        bool directional = i < shared ? i < 4 || i == 7 || i == 8 || entry == 120 : w2_effects[i - shared].directional;
        if (R_CacheFind(cache, name)) continue;
        if (cache->count >= MAX_DECORATION_SPRITES) return false;
        cachedsprite_t *slot = &cache->entries[cache->count];
        w2_blob_t blob = {0};
        bool ok = w2_archive_extract(arc, entry, &blob) &&
                  w2_decode_grp(&blob, palette, &slot->sprite, directional, NULL);
        w2_blob_free(&blob);
        if (!ok) { R_FreeSprite(&slot->sprite); return false; }
        w2_install_team_colors(&slot->sprite, palette);
        snprintf(slot->name, sizeof(slot->name), "%s", name);
        ++cache->count;
    }
    return true;
}
