#define _GNU_SOURCE
#include "engine.h"
#include "info.h"
#include "dc_local.h"
#include "gamestat.h"
#include "dark-colony.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void replace_extension(char *dst, size_t dst_size, const char *path, const char *ext) {
    char copy[1024];
    /* snprintf destination and source must not overlap; glibc clears the output first. */
    snprintf(copy, sizeof(copy), "%s", path);
    char *dot = strrchr(copy, '.');
    char *slash = strrchr(copy, '/');
    if (dot && (!slash || dot > slash)) {
        snprintf(dot, sizeof(copy) - (size_t)(dot - copy), "%s", ext);
    } else {
        strncat(copy, ext, sizeof(copy) - strlen(copy) - 1);
    }
    snprintf(dst, dst_size, "%s", copy);
}

static void copy_trimmed_token(char *dst, size_t dst_size, const char *src, size_t len) {
    while (len > 0 && isspace((unsigned char)*src)) { src++; len--; }
    while (len > 0 && isspace((unsigned char)src[len - 1])) len--;
    if (len >= dst_size) len = dst_size - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

enum {
    DARK_COLONY_SCN_AI_SLOTS     = 2,
    DARK_COLONY_SCN_CITY_SLOTS   = 7,
    DARK_COLONY_SCN_CITY_VALUES  = 12,
    DARK_COLONY_SCN_LIST_VALUES  = 32,
    DARK_COLONY_SCN_UPGRADE_ROWS = 8,
    HABITATS                     = 25,
};

typedef struct {
    blob_t file;
    char path[1024];
    isize2_t size;
    bool terrain;
} MapFile;

typedef struct {
    int                               number;
    int                               active;
    int                               race;
    int                               money;
    int                               ai;
    uint8_t                           color;
    uint8_t                           disabled[DC_DEPEND_ROWS];
    int                               allies_count;
    int                               allies[DARK_COLONY_SCN_LIST_VALUES];
    int                               ai_slot_count;
    ivec2_t                           ai_slots[DARK_COLONY_SCN_AI_SLOTS];
    int                               city_value_count;
    int                               city_values[DARK_COLONY_SCN_CITY_VALUES];
    int                               upgrade_count;
    struct { uint8_t weapon, armor; } upgrades[DARK_COLONY_SCN_UPGRADE_ROWS];
} ScenarioTeam;

typedef struct {
    ivec2_t cell;
    int     type;
    int     team;
    int     status;
    int     capture;
} ScenarioObject;

typedef struct {
    char            tileset_file[32];
    int             header_values[8];
    int             header_value_count;
    ScenarioTeam    teams[DC_SCN_MAX_TEAMS];
    int             team_count;
    ScenarioObject *objects;
    int             object_count;
    int             sources[HABITATS];
    int             source_count;
    bool            skirmish;
    dc_skirmish_t   setup;
    dc_zones_t      zones;
} ScenarioFile;

static int parse_dark_colony_int_list(const char *token, int *out, int max_count) {
    int count = 0;
    const char *p = token;
    while (p && *p && count < max_count) {
        char *end = NULL;
        long value = strtol(p, &end, 10);
        if (end == p) break;
        out[count++] = (int)value;
        p = end;
        while (isspace((unsigned char)*p)) p++;
    }
    return count;
}

static void scenario_destroy(ScenarioFile *scenario) {
    if (!scenario) return;
    free(scenario->zones.search);
    W_FreeFile(&scenario->zones.file);
    free(scenario->objects);
    memset(scenario, 0, sizeof(*scenario));
}

static void scenario_free(void *ptr) {
    ScenarioFile *scenario = ptr;
    if (!scenario) return;
    scenario_destroy(scenario);
    free(scenario);
}

const dc_zones_t *DC_Zones(const level_t *map) {
    const ScenarioFile *scenario = map->native_data;
    return scenario && scenario->zones.file.bytes ? &scenario->zones : NULL;
}

int  DC_SeatAI(const level_t *map, int owner) {
    const ScenarioFile *scenario = map ? map->native_data : NULL;
    if (!scenario || owner <= 0 || owner >= DC_PLAYER_COUNT || owner >= scenario->team_count) {
        return DC_AI_OFF;
    }
    const ScenarioTeam *seat = &scenario->teams[owner];
    // EXP ai_tick still visits inactive campaign slots. AERO01 seat 7
    // runs passive_eval. AERO08 seat 5 runs the empty Krusty roster.
    if (scenario->skirmish && !seat->active) {
        return DC_AI_OFF;
    }
    return DC_ScriptAI(map, owner, seat->ai);
}

bool map_has_ai(const level_t *map, int owner) {
    return DC_SeatAI(map, owner) == DC_AI_KRUSTY;
}

const dc_skirmish_t *DC_LevelSkirmish(const level_t *map) {
    const ScenarioFile *scenario = map ? map->native_data : NULL;
    return scenario && scenario->skirmish ? &scenario->setup : NULL;
}

// EXP mobiles_init resolves the race partner in column 30 before placement.
static int map_type(int type, int race) {
    if ((unsigned)type < GAMESTAT_UNIT_COUNT) {
        const DcGamestatUnit *row = &dc_gamestat_units[type];
        int partner = row->values[DC_COLUMN_OTHER_RACE];
        if (row->value_count > DC_COLUMN_OTHER_RACE && row->values[GAMESTAT_UNIT_RACE] != race && (unsigned)partner < GAMESTAT_UNIT_COUNT) {
            return partner;
        }
    }
    return type;
}

static bool apply_skirmish(ScenarioFile *scenario, level_t *map) {
    ScenarioTeam starts[DC_PLAYER_COUNT];
    memcpy(starts, scenario->teams, sizeof(starts));
    int capacity = scenario->header_values[1], count = 0;
    if (scenario->header_value_count < 2 || capacity < 1 || capacity > DC_PLAYER_COUNT) return false;
    int players[DC_PLAYER_COUNT] = {-1,-1,-1,-1,-1,-1,-1,-1};
    for (int i = 0; i < DC_PLAYER_COUNT; ++i)
        if (scenario->setup.players[i].type != DC_PLAYER_NONE) players[count++] = i;
    if (count > capacity) return false;
    map->player_teams = true;
    /* 0x401507..0x401595: compact occupied slots, include empty starts,
     * then shuffle with the native table RNG. Keep engine player IDs stable. */
    uint8_t random = scenario->setup.seed;
    for (int i = 0; i < capacity; ++i) {
        int j = i + M_DC_Random(&random) % (capacity - i);
        int swap = players[i]; players[i] = players[j]; players[j] = swap;
    }
    memset(scenario->teams, 0, sizeof(starts));
    for (int i = 0; i < capacity; ++i)
        if (players[i] >= 0) scenario->teams[players[i]] = starts[i];
    if (scenario->team_count < DC_PLAYER_COUNT) scenario->team_count = DC_PLAYER_COUNT;
    map->random_index = scenario->setup.seed; /* Native SCN load resets RNG. */
    for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
        const dc_skirmish_player_t *player = &scenario->setup.players[i];
        ScenarioTeam               *team   = &scenario->teams[i];
        team->active       = player->type != DC_PLAYER_NONE;
        team->number       = i;
        team->race         = player->race;
        team->ai           = player->type == DC_PLAYER_HUMAN ? DC_AI_OFF : DC_AI_KRUSTY;
        team->allies_count = DC_PLAYER_COUNT;
        for (int j = 0; j < DC_PLAYER_COUNT; ++j) {
            team->allies[j] = player->team == scenario->setup.players[j].team;
        }
        map->player_colors[i] = player->color;
    }
    DC_ApplyAiIncome(map, &scenario->setup);
    for (int i = 0; i < scenario->object_count; ++i) {
        ScenarioObject *object = &scenario->objects[i];
        if (object->type == OBJECT_TYPE_PETRA7_VENT || object->type == DC_TYPE_RESEARCH_SITE || object->team < 0 || object->team >= DC_PLAYER_COUNT) {
            continue;
        }
        object->team = players[object->team];
        if (object->team < 0) continue;
        object->type = map_type(object->type, scenario->teams[object->team].race);
        if (object->type >= DC_TYPE_HUMAN_COMMANDER && object->type <= DC_TYPE_GRAY_COMMANDER_MAX) {
            object->type = (scenario->teams[object->team].race ? DC_TYPE_GRAY_COMMANDER : DC_TYPE_HUMAN_COMMANDER) + scenario->setup.rank;
            object->status = -1;
        }
    }
    return true;
}

int DC_PlayerRace(int owner) {
    const ScenarioFile *scenario = level.native_data;
    return scenario && owner >= 0 && owner < scenario->team_count ? scenario->teams[owner].race : DC_RACE_HUMAN;
}

bool DC_PlayerActive(int player) {
    const ScenarioFile *scenario = level.native_data;
    return scenario && player >= 0 && player < DC_PLAYER_COUNT && player < scenario->team_count &&
        scenario->teams[player].active;
}

const char *DC_PlayerName(int player) {
    const dc_skirmish_t *setup = DC_LevelSkirmish(&level);
    if (netgame && player >= 0 && player < doomcom->numplayers && !D_PlayerIsHuman(player)) {
        return "AI PLAYER";
    }
    if (setup && player >= 0 && player < DC_PLAYER_COUNT) {
        if (setup->players[player].type == DC_PLAYER_AI || setup->players[player].type == DC_PLAYER_AI_PLUS) {
            return setup->players[player].type == DC_PLAYER_AI ? "AI PLAYER" : "AI+ PLAYER";
        }
        return setup->players[player].name;
    }
    return player == consoleplayer ? "PLAYER" : "AI PLAYER";
}

void DC_ApplyAlliances(level_t *map) {
    for (int a = 0; a < DC_PLAYER_COUNT; ++a) {
        map->peace[a] = map->sight.allies[a] = DC_PLAYER_SIGHT >> a;
        for (int b = 0; b < DC_PLAYER_COUNT; ++b) {
            bool peace = (map->alliance_offers[0][a] & (1u << b)) &&
                         (map->alliance_offers[0][b] & (1u << a));
            bool vision = (map->alliance_offers[1][a] & (1u << b)) &&
                          (map->alliance_offers[1][b] & (1u << a));
            if (peace) {
                map->peace[a] |= DC_PLAYER_SIGHT >> b;
            }
            if (vision) {
                map->sight.allies[a] |= DC_PLAYER_SIGHT >> b;
            }
        }
    }
}

void DC_InitAlliances(level_t *map) {
    for (int a = 0; a < DC_PLAYER_COUNT; ++a) {
        for (int b = 0; b < DC_PLAYER_COUNT; ++b) {
            if (map->sight.allies[a] & (DC_PLAYER_SIGHT >> b)) {
                map->alliance_offers[0][a] |= 1u << b;
            }
        }
        map->alliance_offers[1][a] = 1u << a;
    }
    DC_ApplyAlliances(map);
}

bool DC_SetAlliance(int player, int other, int channel, bool offer) {
    if ((unsigned)player >= DC_PLAYER_COUNT || (unsigned)other >= DC_PLAYER_COUNT || player == other || (unsigned)channel > 1 || !DC_PlayerActive(other)) {
        return false;
    }
    if (offer) {
        level.alliance_offers[channel][player] |= 1u << other;
    } else {
        level.alliance_offers[channel][player] &= ~(1u << other);
    }
    return true;
}

static bool scenario_append_object(ScenarioFile *scenario,
                                               const ScenarioObject *object) {
    ScenarioObject *objects = realloc(
        scenario->objects, (size_t)(scenario->object_count + 1) * sizeof(*objects));
    if (!objects) return false;
    scenario->objects = objects;
    if (object->team == DC_TEAM_SPAWNER && object->status > 0 && object->status < 10 && scenario->source_count < HABITATS) {
        scenario->sources[scenario->source_count++] = scenario->object_count;
    }
    scenario->objects[scenario->object_count++] = *object;
    return true;
}

static bool scenario_load(const char *path, ScenarioFile *out, uint32_t *digest) {
    memset(out, 0, sizeof(*out));
    blob_t file;
    if (!W_ReadFile(path, &file)) return false;
    char *text = (char *)file.bytes;

    int line_no = 0;
    int current_team = -1;
    int team_count = 0;
    bool object_mode = false;
    int trailing_blank_lines = 0;
    char section[32] = { 0 };
    for (char *line = text; line && *line;) {
        char *next = strpbrk(line, "\r\n");
        if (next) {
            char nl = *next;
            *next++ = '\0';
            if (nl == '\r' && *next == '\n') next++;
        }
        line_no++;

        char token[256] = { 0 };
        copy_trimmed_token(token, sizeof(token), line, strlen(line));
        /* the second and third lines are a filename and a localized title */
        if (line_no != 2 && line_no != 3) {
            for (const unsigned char *p = (const unsigned char *)token; *p; ++p) {
                *digest = G_HashValue(*digest, (uint32_t)toupper(*p));
            }
            *digest = G_HashValue(*digest, 0);
        }
        if (line_no == 1) {
            copy_trimmed_token(out->tileset_file, sizeof(out->tileset_file), line, strlen(line));
            line = next;
            continue;
        }
        if (line_no == 2 || line_no == 3) {
            line = next;
            continue;
        }
        if (line_no >= 4 && line_no <= 8) {
            int values[8] = { 0 };
            int count = parse_dark_colony_int_list(token, values, 8);
            for (int i = 0; i < count && out->header_value_count < 8; ++i)
                out->header_values[out->header_value_count++] = values[i];
            line = next;
            continue;
        }

        if (token[0] == '\0') {
            if (team_count >= DC_PLAYER_COUNT && !object_mode && ++trailing_blank_lines >= 2) {
                object_mode = true;
                current_team = -1;
                section[0] = '\0';
            }
            line = next;
            continue;
        }
        trailing_blank_lines = 0;

        int team = DC_TEAM_SPAWNER, active = 0;
        if (sscanf(token, "TEAM %d %d", &team, &active) >= 1) {
            if (team >= 0 && team < DC_SCN_MAX_TEAMS) {
                current_team            = team;
                out->teams[team].number = team;
                out->teams[team].active = active != 0;
                out->teams[team].color  = team % DC_PLAYER_COUNT;
                if (team + 1 > out->team_count) out->team_count = team + 1;
                team_count++;
            } else {
                current_team = -1;
            }
            object_mode = false;
            section[0] = '\0';
            line = next;
            continue;
        }

        if (!object_mode && token[0] == '%') {
            copy_trimmed_token(section, sizeof(section), token, strlen(token));
            line = next;
            continue;
        }

        if (!object_mode && current_team >= 0 && current_team < DC_SCN_MAX_TEAMS) {
            ScenarioTeam *team_info = &out->teams[current_team];
            int values[DARK_COLONY_SCN_LIST_VALUES] = { 0 };
            int value_count = parse_dark_colony_int_list(token, values,
                                                         DARK_COLONY_SCN_LIST_VALUES);
            if (section[0] == '\0') {
                if (value_count > 0) team_info->race = values[0];
            } else if (strcmp(section, "%Race") == 0) {
                if (value_count > 0) team_info->money = values[0];
            } else if (strcmp(section, "%Money") == 0) {
                if (value_count > 0) team_info->ai = values[0];
            } else if (strcmp(section, "%AI") == 0) {
                if (value_count && (unsigned)values[0] < DC_PLAYER_COUNT) {
                    team_info->color = (uint8_t)values[0];
                }
            } else if (strcmp(section, "%TeamColour") == 0) {
                /* like %Money, %Depend follows the values it identifies */
                for (int i = 0; i < value_count && values[i] >= 0; ++i) {
                    if (values[i] < DC_DEPEND_ROWS) {
                        team_info->disabled[values[i]] = 1;
                    }
                }
            } else if (strcmp(section, "%Depend") == 0) {
                team_info->allies_count = value_count;
                memcpy(team_info->allies, values, (size_t)value_count * sizeof(values[0]));
            } else if (strcmp(section, "%AISlots") == 0) {
                if (value_count >= 2 && team_info->ai_slot_count < DARK_COLONY_SCN_AI_SLOTS) {
                    int slot = team_info->ai_slot_count++;
                    team_info->ai_slots[slot] = (ivec2_t){ values[0], values[1] };
                }
            } else if (strcmp(section, "%City") == 0) {
                if (team_info->city_value_count == 0) {
                    team_info->city_value_count = value_count > DARK_COLONY_SCN_CITY_VALUES ?
                        DARK_COLONY_SCN_CITY_VALUES : value_count;
                    memcpy(team_info->city_values, values,
                           (size_t)team_info->city_value_count * sizeof(values[0]));

                } else if (value_count >= 5 && team_info->upgrade_count < DARK_COLONY_SCN_UPGRADE_ROWS) {
                    int row = team_info->upgrade_count++;
                    if (values[2] >= 0 && values[2] <= 2) {
                        team_info->upgrades[row].weapon = values[2];
                    }
                    if (values[3] >= 0 && values[3] <= 2) {
                        team_info->upgrades[row].armor = values[3];
                    }
                }
            }
            line = next;
            continue;
        }

        int values[6] = { 0 };
        int parsed = parse_dark_colony_int_list(token, values, 6);
        if (parsed >= 5) {
            ScenarioObject object = {
                .cell    = { values[0], values[1] },
                .type    = values[2],
                .team    = values[3],
                .status  = values[4],
                .capture = values[5],
            };
            if (!scenario_append_object(out, &object)) {
                scenario_destroy(out);
                free(text);
                return false;
            }
        }
        line = next;
    }

    free(text);
    return true;
}

static bool map_file_load(const char *path, MapFile *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->path, sizeof(out->path), "%s", path);
    if (!W_ReadFile(out->path, &out->file)) {
        const char *dot = strrchr(path, '.');
        if (!dot || strcasecmp(dot, ".MAP") != 0) return false;
        replace_extension(out->path, sizeof(out->path), path, ".MTG");
        if (!W_ReadFile(out->path, &out->file)) return false;
    }
    const blob_t *file = &out->file;
    if (file->size >= 8) {
        isize2_t size = { read_i32_le(file->bytes), read_i32_le(file->bytes + 4) };
        if (size.w > 0 && size.h > 0 && size.w <= 256 && size.h <= 256 &&
            file->size >= 8 + (size_t)size.w * size.h * 6) {
            out->size = size;
            out->terrain = true;
            return true;
        }
    }
    if (file->size >= 2) {
        isize2_t size = { file->bytes[0], file->bytes[1] };
        if (size.w > 0 && size.h > 0 && file->size >= 2 + (size_t)size.w * size.h) {
            out->size = size;
            return true;
        }
    }
    W_FreeFile(&out->file);
    return false;
}

static bool append_dark_colony_resource_vent(level_t *map, int x, int y, int rate, int amount) {
    if (!map || !L_Contains(map, x, y)) return false;

    resourcevent_t *vents = realloc(map->resource_vents,
                                     (size_t)(map->resource_vent_count + 1) * sizeof(resourcevent_t));
    if (!vents) return false;
    map->resource_vents = vents;
    /* A terrain vent has no owning structure or occupant. realloc leaves
     * those fields unspecified for each new slot. */
    map->resource_vents[map->resource_vent_count++] = (resourcevent_t){
        .cell = { x, y },
        .attachment = fixed2_cell_center((ivec2_t){ x, y }),
        .amount = amount,
        .rate = rate,
        .active = rate > 0 && amount > 0,
    };
    return true;
}

static void load_dark_colony_resource_vents_from_scenario(const ScenarioFile *scenario,
                                                          level_t *map) {
    if (!scenario || !map) return;
    for (int i = 0; i < scenario->object_count; ++i) {
        const ScenarioObject *object = &scenario->objects[i];
        if (object->type == OBJECT_TYPE_PETRA7_VENT) {
            int rate = object->team, amount = object->status;
            if (scenario->skirmish) {
                /* 0x41b1af/0x41b22a: stats (0,2)/(0,1), signed 8.8. */
                rate = (int)((int64_t)rate * scenario->setup.flow / 4);
                amount = (int)((int64_t)amount * scenario->setup.quantity / 4);
            }
            append_dark_colony_resource_vent(map, object->cell.x, object->cell.y,
                                             rate, amount);
        }
    }
}

static void load_dark_colony_camera_from_scenario(const ScenarioFile *scenario,
                                                  level_t *map) {
    if (!scenario || !map || scenario->team_count <= 0) return;
    const ScenarioTeam *team = &scenario->teams[0];
    for (int i = 0; i < team->ai_slot_count; ++i) {
        if (ivec2_equal(team->ai_slots[i], (ivec2_t){0})) continue;
        map->has_camera = true;
        map->camera = fvec2_cell_center(team->ai_slots[i]);
        return;
    }
}

static uint32_t rgb565_to_rgba(uint16_t value) {
    uint8_t r5 = (uint8_t)((value >> 11) & 0x1f);
    uint8_t g6 = (uint8_t)((value >> 5) & 0x3f);
    uint8_t b5 = (uint8_t)(value & 0x1f);
    uint8_t r = (uint8_t)((r5 << 3) | (r5 >> 2));
    uint8_t g = (uint8_t)((g6 << 2) | (g6 >> 4));
    uint8_t b = (uint8_t)((b5 << 3) | (b5 >> 2));
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

bool load_dark_colony_map(const char *map_path, level_t *out) {
    memset(out, 0, sizeof(*out));
    MapFile map;
    if (!map_file_load(map_path, &map)) return false;

    /* Preserve the blank-MTG fallback, but keep only the file being decoded. */
    if (!map.terrain) {
        size_t count = (size_t)map.size.w * map.size.h;
        bool blank = true;
        for (size_t i = 0; i < count; ++i)
            if (map.file.bytes[2 + i]) { blank = false; break; }
        const char *dot = strrchr(map.path, '.');
        if (blank && dot && strcasecmp(dot, ".MTG") == 0) {
            char path[1024];
            replace_extension(path, sizeof(path), map.path, ".MAP");
            MapFile alternate;
            if (map_file_load(path, &alternate) && alternate.terrain) {
                W_FreeFile(&map.file);
                map = alternate;
            } else {
                W_FreeFile(&alternate.file);
            }
        }
    }

    out->width = map.size.w;
    out->height = map.size.h;
    size_t count = (size_t)out->width * out->height;
    /* DC.EXE 0x44ba87 composites the foreground word into the terrain
       buffer, so foreground tiles are ground: never depth-sorted over units. */
    out->render_capabilities = MAP_RENDER_CAP_TILE_TRANSFORMS;
    out->tile_ids = calloc(count, sizeof(*out->tile_ids));
    out->blocked = calloc(count, sizeof(*out->blocked));
    out->tile_flags = calloc(count, sizeof(*out->tile_flags));
    out->tile_overlay_count = 1;
    out->tile_overlays[0] = calloc(count, sizeof(*out->tile_overlays[0]));
    out->tile_transforms[0] = calloc(count, sizeof(*out->tile_transforms[0]));
    out->tile_transforms[1] = calloc(count, sizeof(*out->tile_transforms[1]));
    if (!out->tile_ids || !out->blocked || !out->tile_flags || !out->tile_overlays[0] ||
        !out->tile_transforms[0] || !out->tile_transforms[1]) goto fail;

    blob_t overview = {0};
    if (!map.terrain) {
        char path[1024];
        replace_extension(path, sizeof(path), map.path, ".OVH");
        if (W_ReadFile(path, &overview) && overview.size >= count * 2) {
            out->cell_colors = calloc(count, sizeof(*out->cell_colors));
            if (!out->cell_colors) { W_FreeFile(&overview); goto fail; }
            out->render_capabilities |= MAP_RENDER_CAP_CELL_COLORS;
        }
    }
    for (int y = 0; y < out->height; ++y) {
        for (int x = 0; x < out->width; ++x) {
            size_t dst = (size_t)y * out->width + x;
            size_t src = (size_t)(out->height - 1 - y) * out->width + x;
            if (map.terrain) {
                const uint8_t *pair = map.file.bytes + 8 + src * 4;
                uint16_t flags = read_u16_le(map.file.bytes + 8 + count * 4 + src * 2);
                /* DC.EXE 0x44ea30: non-obstacle cells always pass sight. */
                out->tile_flags[dst] = flags | ((flags & (1u << 9)) ? 0 : MAP_SIGHT_PASS);
                out->tile_ids[dst] = read_u16_le(pair);
                out->tile_overlays[0][dst] = read_u16_le(pair + 2);
                out->blocked[dst] = (flags & (1u << 9)) != 0;
                out->tile_transforms[0][dst] = (flags & (1u << 5)) ? MAP_TILE_TRANSFORM_FLIP_X : 0;
                out->tile_transforms[1][dst] = (flags & (1u << 6)) ? MAP_TILE_TRANSFORM_FLIP_X : 0;
            } else {
                out->tile_ids[dst] = map.file.bytes[2 + src];
                out->tile_flags[dst] = MAP_SIGHT_PASS;
            }
            if (out->cell_colors)
                out->cell_colors[dst] = rgb565_to_rgba(read_u16_le(overview.bytes + src * 2));
        }
    }
    W_FreeFile(&overview);
    W_FreeFile(&map.file);

    // keep the next-hop matrix for Krusty. Family zero also blocks movement.
    ScenarioFile *scenario = calloc(1, sizeof(*scenario));
    if (!scenario) {
        goto fail;
    }
    out->native_data         = scenario;
    out->destroy_native_data = scenario_free;
    char path_file[1024];
    replace_extension(path_file, sizeof(path_file), map.path, ".PTH");
    out->resource_digest = UINT32_C(2166136261);
    blob_t pth = {0};
    if (W_ReadFile(path_file, &pth)) {
        if (pth.size != DC_ROUTE_BYTES + count) {
            fprintf(stderr, "%s: invalid Dark Colony PTH size\n", path_file);
            W_FreeFile(&pth);
            goto fail;
        }
        for (size_t i = 0; i < pth.size; ++i) {
            out->resource_digest = G_HashValue(out->resource_digest, pth.bytes[i]);
        }
        for (size_t i = 0; i < count; ++i) {
            if (!pth.bytes[DC_ROUTE_BYTES + i]) {
                out->blocked[i] = 1;
            }
        }
    }

    char path[1024];
    replace_extension(path, sizeof(path), map.path, ".SCN");
    bool loaded = scenario_load(path, scenario, &out->resource_digest);
    scenario->zones.file = pth;
    if (pth.bytes && !DC_InitPaths(&scenario->zones, count)) {
        goto fail;
    }
    if (loaded) {
        scenario->skirmish = DC_TakeSkirmish(map_path, &scenario->setup);
        if (scenario->skirmish && !apply_skirmish(scenario, out)) goto fail;
        char *dot = strrchr(scenario->tileset_file, '.');
        if (dot) *dot = '\0';
        snprintf(out->tileset_name, sizeof(out->tileset_name), "%s", M_Upper(scenario->tileset_file));
        load_dark_colony_camera_from_scenario(scenario, out);
        load_dark_colony_resource_vents_from_scenario(scenario, out);
        if (scenario->header_value_count >= 6) {
            if (scenario->header_values[3] < 0 || scenario->header_values[4] < 0 ||
                scenario->header_values[5] < 0) goto fail;
            out->daylight = (daylight_t){
                .phase = scenario->header_values[2] != 0,
                .duration = scenario->header_values[3],
                .tics = scenario->header_values[4],
                .transition = scenario->header_values[5],
                .weight = scenario->header_values[2] ? 256 : 0,
            };
        }
        for (int team = 0; team < scenario->team_count && team < DC_PLAYER_COUNT; ++team) {
            const ScenarioTeam *info = &scenario->teams[team];
            if (!scenario->skirmish) {
                out->player_colors[team] = info->color;
            }
            /* 0x419bc0 maps the eight SCN troop rows to native types */
            static const uint8_t types[DC_RACE_COUNT][DARK_COLONY_SCN_UPGRADE_ROWS] = {
                [DC_RACE_HUMAN] = {DC_TYPE_TROOPER, DC_TYPE_REAPER,   DC_TYPE_BARRAGER, DC_TYPE_EXPLOITER, DC_TYPE_SENTINEL, DC_TYPE_OSPREY, DC_TYPE_FIRESTORM, DC_TYPE_SARGE},
                [DC_RACE_GRAY]  = {DC_TYPE_GRAY,    DC_TYPE_SY_DEMON, DC_TYPE_ATRIL,    DC_TYPE_BROZAAR,   DC_TYPE_SLOM,     DC_TYPE_ORTU,   DC_TYPE_XENOWORT,  DC_TYPE_GORREM},
            };
            for (int row = 0; row < info->upgrade_count; ++row) {
                int type = types[info->race == DC_RACE_GRAY][row];
                out->upgrades[type][team].weapon = info->upgrades[row].weapon;
                out->upgrades[type][team].armor  = info->upgrades[row].armor;
            }
            for (int i = 0; i < info->allies_count && i < DC_PLAYER_COUNT; ++i) {
                if (info->allies[i] == 1) {
                    out->sight.allies[team] |= DC_PLAYER_SIGHT >> i;
                }
            }
        }
        for (int i = 0; i < scenario->team_count && i < DC_PLAYER_COUNT; ++i)
            out->player_resources[i][0] = scenario->teams[i].money;
        /* 0x41ae71: SCN load gives every team three credits of exo income. */
        for (int i = 0; i < DC_PLAYER_COUNT; ++i) out->exo_income[i] = 3;
    }
    if (!out->tileset_name[0]) {
        const char *tileset = "DESERT";
        switch (toupper((unsigned char)M_FileName(map.path)[0])) {
            case 'J': tileset = "JUNGLE"; break;
            case 'A': tileset = "ATLANTIS"; break;
            case 'H': tileset = "HTRAIN"; break;
        }
        snprintf(out->tileset_name, sizeof(out->tileset_name), "%s", tileset);
    }
    return true;
fail:
    W_FreeFile(&map.file);
    P_FreeLevel(out);
    return false;
}

static int default_health_for_type(int type) {
    if (type >= 0 && type < GAMESTAT_UNIT_COUNT) {
        const DcGamestatUnit *unit = &dc_gamestat_units[type];
        if (unit->value_count > GAMESTAT_UNIT_HEALTH && unit->values[GAMESTAT_UNIT_HEALTH] > 0)
            return unit->values[GAMESTAT_UNIT_HEALTH];
    }
    return 1;
}

void       DC_UnhandledType(const char *source, int type, ivec2_t cell) {
    fprintf(stderr, "%s: unsupported Dark Colony %s type %d at (%d,%d)\n", level.map_path, source, type, cell.x, cell.y);
}

uint16_t   DC_ActorType(const mobj_t *unit, int type)                   {
    if (type >= DC_TYPE_HUMAN_COMMANDER && type <= DC_TYPE_GRAY_COMMANDER_MAX) {
        return unit->info->native_type_id + (type - DC_TYPE_HUMAN_COMMANDER) % DC_COMMANDER_RANKS;
    }
    if (type == DC_TYPE_TROOPER || type == DC_TYPE_CARRY_ALL || type == DC_TYPE_GRAY_CARRY_ALL) {
        return unit->info->native_type_id;
    }
    return (uint16_t)type;
}

uint16_t   DC_ScenarioActor(int type, int race)                         {
    if (type >= GAMESTAT_UNIT_COUNT) {
        return DC_CouncilActor(type);
    }
    if (type < 0 || type == OBJECT_TYPE_PETRA7_VENT) {
        return MT_NULL;
    }
    if (type >= DC_TYPE_HUMAN_COMMANDER && type <= DC_TYPE_GRAY_COMMANDER_MAX) {
        return race == DC_RACE_GRAY ? MT_GRAY_COMMANDER : MT_HUMAN_COMMANDER;
    }
    if (type == DC_TYPE_EXPLOITER_DEPLOYED || type == DC_TYPE_BROZAAR_DEPLOYED) {
        return type == DC_TYPE_EXPLOITER_DEPLOYED ? MT_EXPLOITER : MT_SLUG;
    }
    if (type == DC_TYPE_TROOPER) {
        return race == DC_RACE_GRAY ? MT_GREY : MT_TROOPER;
    }
    if (type == DC_TYPE_SARGE_SIPHON || type == DC_TYPE_GORREM_SIPHON) {
        return type == DC_TYPE_SARGE_SIPHON ? MT_CYBORG : MT_GORREM;
    }
    if (type == DC_TYPE_CARRY_ALL || type == DC_TYPE_GRAY_CARRY_ALL) {
        return race == DC_RACE_GRAY ? MT_GRAY_CARRY_ALL : MT_CARRY_ALL;
    }
    if (type >= DC_TYPE_LIGHT_1 && type <= DC_TYPE_LIGHT_12) {
        return (type >= DC_TYPE_LIGHT_4 && type <= DC_TYPE_LIGHT_6) || type >= DC_TYPE_LIGHT_10 ? MT_TWOF : MT_ONEF;
    }
    for (int i = 0; i < num_actor_types; ++i) {
        if (actor_types[i].native_type_id == type) {
            return actor_types[i].id;
        }
    }
    return MT_NULL;
}

static int city_unit_type_for_slot(int race, int slot) {
    static const uint8_t city_types[DC_RACE_COUNT][DC_CITY_SLOT_COUNT] = {
        [DC_RACE_HUMAN] = {DC_TYPE_EXO_CENTER, DC_TYPE_BARRACKS, DC_TYPE_ROBOT_FACTORY, DC_TYPE_SCIENCE_POD, DC_TYPE_RESEARCH_BAY, DC_TYPE_CITY_TOWER},
        [DC_RACE_GRAY]  = {DC_TYPE_MIND_HIVE,  DC_TYPE_WAR_FOLD, DC_TYPE_GENE_SAC,      DC_TYPE_BREED_POD,   DC_TYPE_NEUR_HIVE,    DC_TYPE_CITY_TOWER},
    };
    if ((unsigned)slot < DC_CITY_SLOT_COUNT) {
        return city_types[race == DC_RACE_GRAY][slot];
    }
    /* preserve the remaining entries of the original lookup table */
    enum { LAST_UNKNOWN_SLOT = 12 };
    return slot >= DC_CITY_SLOT_COUNT && slot <= LAST_UNKNOWN_SLOT ? DC_TYPE_RNAT : 0;
}

int DC_CityActor(int race, int slot) {
    int type = city_unit_type_for_slot(race, slot);
    return type ? DC_ScenarioActor(type, race) : MT_NULL;
}

ivec2_t DC_CitySlotOffset(int slot) {
    static const ivec2_t offsets[DARK_COLONY_SCN_CITY_SLOTS] = {
        { -64, 15 }, { 0, 0 }, { 32, 64 }, { 64, 10 }, { -32, 65 }, { 0, 32 }, { 0, 0 },
    };
    return slot >= 0 && slot < DARK_COLONY_SCN_CITY_SLOTS ? offsets[slot] : (ivec2_t){0};
}

static bool team_city_anchor(const ScenarioTeam *team, ivec2_t *anchor) {
    if (team->ai_slot_count < 2) return false;
    /* DC.EXE 0x41ad47: only the second AISlots pair enables city slots. */
    *anchor = team->ai_slots[1];
    return anchor->x != 0;
}

void DC_AssignTeam(mobj_t *unit, int team) {
    unit->owner      = (uint8_t)team;
    unit->team       = (uint8_t)team;
    unit->allegiance = !team ? ALLEGIANCE_PLAYER : (level.peace[0] & (DC_PLAYER_SIGHT >> team)) ? ALLEGIANCE_ALLIED : ALLEGIANCE_ENEMY;
}

typedef struct {
    int count;
    int dynamic_count;
    bool player_selected;
} InitialUnits;

/* EXP.EXE 0x42a258 reserves space for the registered fauna, neutral
 * objects and the non-producing factions before dividing by active cities. */
/* EXP Drop_Smoke 0x45aa34 uses the missile pool. Visuals and release
 * animations have thinkers here but never occupy a retail troop slot. */
bool        DC_IsEffect(const mobj_t *unit) {
    return (unit->traits & MF_MISSILE) || (unit->info && (unit->info->traits & MF_MISSILE)) || unit->type_id == MT_ROCKET_SMOKE || unit->type_id == MT_PRODUCTION_RELEASE || unit->type_id == MT_BLOOD || unit->type_id == MT_NAPALM || unit->type_id == MT_DISEASE;
}

bool        DC_TroopLimitReached(int owner) {
    const ScenarioFile *scenario = level.native_data;
    if (!scenario || (unsigned)owner >= DC_PLAYER_COUNT) {
        return false;
    }
    bool city[DC_PLAYER_COUNT]   = {0};
    int  troops[DC_PLAYER_COUNT] = {0};
    int  reserve   = 100 + level.resource_vent_count;
    int  cities    = 0;
    for (int i = 0; i < scenario->object_count; ++i) {
        const ScenarioObject *entry = &scenario->objects[i];
        if (entry->team == DC_TEAM_SPAWNER && entry->status > 0 && entry->status <= MAX_OBJECTS) {
            reserve += entry->status;
        }
    }
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || DC_IsEffect(unit) || unit->type_id == MT_VENT || unit->type_id == MT_CITY_TOWER || unit->type_id == MT_PIMPTOWR) {
            continue;
        }
        if (unit->type_id >= MT_SALY && unit->type_id <= MT_SNAK && unit->special.habitat) {
            if (unit->team < DC_PLAYER_COUNT) {
                ++troops[unit->team];
            }
            continue;
        }
        if (unit->team >= DC_PLAYER_COUNT || unit->capturable == DC_CAPTURE_CREDIT) {
            ++reserve;
        } else if (unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE) {
            if (!city[unit->team]) {
                ++cities;
                city[unit->team] = true;
            }
        } else {
            ++troops[unit->team];
        }
    }
    for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
        if (!city[i]) {
            reserve += troops[i];
        }
    }
    int limit = MAX_OBJECTS - DYNAMIC_OBJECT_FIRST - reserve;
    if (cities) {
        limit /= cities;
    }
    return troops[owner] >= DC_MAX_TROOPS || troops[owner] >= limit;
}

bool        DC_CanDeploy(const mobj_t *actor) {
    const ScenarioFile *scenario = level.native_data;
    if (!scenario || !actor || actor->type_id == MT_CYBORG || actor->type_id == MT_GORREM || (actor->native_type_id >= DC_TYPE_LENS && actor->native_type_id <= DC_TYPE_LUNATEK) || (actor->native_type_id >= DC_TYPE_HUMAN_COMMANDER && actor->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX)) {
        return true;
    }
    ivec2_t cell = DC_OccupiedPosition(actor);
    for (int team = 0; team < DC_PLAYER_COUNT; ++team) {
        ivec2_t anchor;
        if (scenario->teams[team].active && team_city_anchor(&scenario->teams[team], &anchor) && anchor.y && abs(cell.x - anchor.x) + abs(cell.y - anchor.y) < 7) {
            return false;
        }
    }
    return true;
}

/* slot zero can be empty on entry or destroyed while other modules survive */
bool        DC_BasePosition(int team, fixed3_t *out) {
    const ScenarioFile *scenario = level.native_data;
    ivec2_t             anchor   = {0};
    if (!scenario || (unsigned)team >= DC_PLAYER_COUNT || !scenario->teams[team].active || !team_city_anchor(&scenario->teams[team], &anchor) || !L_Contains(&level, anchor.x, anchor.y)) {
        return false;
    }
    ivec2_t position = ivec2_add(ivec2_scale(anchor, 256), ivec2_scale(DC_CitySlotOffset(DC_CITY_CENTER), 8));
    if (!L_Contains(&level, position.x >> 8, position.y >> 8)) {
        return false;
    }
    if (out) {
        *out = (fixed3_t){position.x * 256, position.y * 256, 0};
    }
    return true;
}

bool        DC_InitialDependency(int team, int row) {
    const ScenarioFile *scenario = level.native_data;
    return !scenario || scenario->skirmish || (unsigned)team >= DC_PLAYER_COUNT || (unsigned)row >= DC_DEPEND_ROWS || !scenario->teams[team].disabled[row];
}

static void spawn_object(InitialUnits *units, int type, int team, int race, ivec2_t position, int health, int city_slot, int capture) {
    type = DC_CommanderType(team, type);
    uint16_t mobj_type = DC_ScenarioActor(type, race);
    if (!mobj_type || !actor_type_by_id(mobj_type)) {
        return;
    }
    mobj_t *u = P_SpawnMobj(fixed3_zero(), (uint16_t)mobj_type);
    if (!u) return;
    /* Preserve native signed 8.8 gameplay positions, including city slots.
     * Their raw Z controls depth sorting, as in DC.EXE 0x4365a7. */
    /* Non-negative positions stay unsigned: maps wider than 128 cells (D4PLAY02
     * is 160) place objects at 8.8 values above 0x7fff, which a signed 16-bit
     * cast would wrap off the map. */
    ivec2_t native = {
        position.x >= 0 && position.x <= 0xffff ? position.x : (int16_t)position.x,
        position.y >= 0 && position.y <= 0xffff ? position.y : (int16_t)position.y,
    };
    bool city_origin = city_slot >= 0 && city_slot < DC_CITY_SLOT_COUNT;
    u->core.position = (fixed3_t){ native.x * 256, native.y * 256,
                                   u->core.position.z };
    u->attack.target = NULL;
    u->harvest.target = -1;
    u->native_type_id = DC_ActorType(u, type);
    if (type == DC_TYPE_EXPLOITER_DEPLOYED || type == DC_TYPE_BROZAAR_DEPLOYED) {
        // a preplaced extractor occupies its site from the first turn
        u->traits &= ~MF_MOBILE;
        P_SetMobjState(u, type == DC_TYPE_EXPLOITER_DEPLOYED ? S_EXPL_WORK1 : S_SLUG_WORK1);
    }
    // city slots bypass mob_set_troop. EXP Tick 0x423238 primes registered
    // commanders before computing the first limit. Later landings start at 64.
    bool commander    = type >= DC_TYPE_HUMAN_COMMANDER && type <= DC_TYPE_GRAY_COMMANDER_MAX;
    u->ability_charge = city_origin ? 0 : commander ? DC_COMMANDER_CHARGE : DC_INITIAL_CHARGE;
    if (!city_origin && u->native_type_id < GAMESTAT_UNIT_COUNT) {
        u->core.angle = (angle_t)dc_gamestat_units[u->native_type_id].values[DC_COLUMN_HEADING] << 24;
    }
    DC_AssignTeam(u, team);
    if (city_slot == DC_CITY_TOWER && !netgame && !DC_LevelSkirmish(&level)) {
        u->max_hp = 1;
    }
    u->hp = health < 0 || city_slot == DC_CITY_TOWER ? u->max_hp : health;
    if (mobj_type == MT_RESEARCH_SITE) {
        u->allegiance = ALLEGIANCE_NEUTRAL;
        u->owner      = 0;
        u->team       = DC_TEAM_RESEARCH;
    }
    if (capture == DC_CAPTURE_UNIT || capture == DC_CAPTURE_CREDIT) {
        u->capturable = (uint8_t)capture;
        u->traits    &= ~(MF_ATTACK | MF_SELECTABLE);
    }
    P_MobjSetSelected(u, u->owner == 0 && (u->traits & MF_SELECTABLE) &&
                      (u->traits & MF_MOBILE) && !units->player_selected);
    if (P_MobjIsSelected(u)) units->player_selected = true;
    if (city_origin) {
        /* The native draw queue subtracts the slot in world coordinates.
         * FIN keeps the shared origin. */
        ivec2_t slot = DC_CitySlotOffset(city_slot);
        u->core.render_offset = (ivec2_t){ -slot.x, -slot.y };
    }
    units->count++;
}

static void spawn_dynamic(InitialUnits *units, const ScenarioFile *scenario, ScenarioObject object) {
    if ((unsigned)object.type >= DC_TYPE_COUNCIL_COUNT || (object.type >= GAMESTAT_UNIT_COUNT && !DC_CouncilActor(object.type))) {
        DC_UnhandledType("SCN", object.type, object.cell);
        return;
    }
    if (object.cell.x < 0 || object.cell.y < 0 || object.team < 0 || object.team >= DC_PLAYER_COUNT || object.type < 0 || object.type > UINT8_MAX || units->dynamic_count >= MAX_OBJECTS - DYNAMIC_OBJECT_FIRST) {
        return;
    }
    units->dynamic_count++;
    if (object.type == DC_TYPE_RESEARCH_SITE && scenario->skirmish && !scenario->setup.artifacts) {
        return;
    }
    if (object.type >= DC_TYPE_LENS && object.type <= DC_TYPE_TOXX && DC_StoreArtifact(object.cell, object.type)) {
        return;
    }
    if (object.type != DC_TYPE_RESEARCH_SITE && scenario->skirmish && !scenario->teams[object.team].active) {
        return;
    }
    int race = scenario->teams[object.team].race;
    if (!scenario->skirmish) {
        object.type = map_type(object.type, race);
    }
    ivec2_t position = ivec2_add(ivec2_scale(object.cell, 256),
                               (ivec2_t){ FIXED_TILE_CENTER, FIXED_TILE_CENTER });
    int health = object.status;
    if (health < 0 && object.type < GAMESTAT_UNIT_COUNT) health = default_health_for_type(object.type);
    if (race != DC_RACE_GRAY && object.type == DC_TYPE_EXO_CENTER) {
        spawn_object(units, DC_TYPE_CITY_TOWER, object.team, race, position, health, -1, 0);
    }
    spawn_object(units, object.type, object.team, race, position, health, -1, object.capture);
}

int load_dark_colony_initial_units(void) {
    /* The active level already owns the parsed SCN used for terrain setup. */
    ScenarioFile *scenario = level.native_data;
    if (!scenario) return 0;
    InitialUnits units = {0};
    for (int team = 0; team < scenario->team_count && team < DC_PLAYER_COUNT; ++team) {
        const ScenarioTeam *info = &scenario->teams[team];
        if (!info->active) continue;
        ivec2_t anchor;
        if (!team_city_anchor(info, &anchor)) continue;
        for (int slot = 0; slot < DARK_COLONY_SCN_CITY_SLOTS; ++slot) {
            bool tower = slot == DC_CITY_TOWER && info->city_values[DC_CITY_CENTER * 2] > 0 && info->city_values[DC_CITY_TOWER * 2] <= 0;
            if (!tower && (slot * 2 >= info->city_value_count || info->city_values[slot * 2] <= 0)) {
                continue;
            }
            int type = city_unit_type_for_slot(info->race, slot);
            if ((slot == DC_CITY_FACTORY || slot == DC_CITY_SCIENCE) && info->city_values[slot * 2] == 2) {
                ++type;
            }
            /* DC.EXE 0x4412d4: city anchor * 256 + authored slot offset * 8. */
            ivec2_t position = ivec2_add(ivec2_scale(anchor, 256), ivec2_scale(DC_CitySlotOffset(slot), 8));
            if (position.x < 0 || position.y < 0 || type <= 0) continue;
            int health = slot < DC_CITY_MODULE_COUNT && slot * 2 + 1 < info->city_value_count ? info->city_values[slot * 2 + 1] : -1;
            spawn_object(&units, type, team, info->race, position, health < 0 ? default_health_for_type(type) : health, slot, 0);
        }
    }
    int vent_index = 0;
    for (int i = 0; i < scenario->object_count; ++i) {
        const ScenarioObject *object = &scenario->objects[i];
        if (object->type != OBJECT_TYPE_PETRA7_VENT) {
            spawn_dynamic(&units, scenario, *object);
        } else if (vent_index < level.resource_vent_count &&
                   ivec2_equal(object->cell, level.resource_vents[vent_index].cell)) {
            const resourcevent_t *vent = &level.resource_vents[vent_index];
            /* SCN cell is the script key; attachment is the crater's shared
             * visual and harvesting origin. Keep all FIN offsets intact. */
            mobj_t *actor = P_SpawnMobj(fixed3_from_fixed2(vent->attachment, 0), MT_VENT);
            if (actor) {
                actor->resource_vent_index = vent_index;
                A_DC_Vent(actor);
                units.count++;
            }
            vent_index++;
        }
    }
    /* EXP.EXE mobiles_init registers one group of storage caches per start */
    if (scenario->skirmish && scenario->setup.storage > 0) {
        for (int team = 0; team < DC_PLAYER_COUNT; ++team) {
            if (!scenario->teams[team].active) {
                continue;
            }
            for (int j = 0; j < scenario->setup.storage && j < 3; ++j) {
                int type = P_DC_Random() % 2 ? DC_TYPE_FUEL : DC_TYPE_ENERGY_STORE;
                for (int left = level.width * level.height; left > 0; --left) {
                    int x = P_DC_Random() % level.width;
                    int y = P_DC_Random() % level.height;
                    if (L_IsWalkable(&level, x, y) && !DC_Occupant((ivec2_t){x, y}, false, false)) {
                        spawn_dynamic(&units, scenario, (ScenarioObject){.cell = {x, y}, .type = type, .team = team, .status = -1, .capture = DC_CAPTURE_CREDIT});
                        break;
                    }
                }
            }
        }
    }
    // EXP init_zone_locations 0x478543 uses the city anchor at +0xbc8
    // and falls back to the first SCN pair. Search after placing the city.
    if (scenario->zones.file.bytes) {
        ivec2_t starts[DC_PLAYER_COUNT];
        for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
            const ScenarioTeam *info   = &scenario->teams[i];
            ivec2_t             anchor = info->ai_slots[1];
            ivec2_t             start  = anchor.x && anchor.y ? anchor : info->ai_slots[0];
            starts[i] = start;
            if (info->active && L_Contains(&level, start.x, start.y)) {
                DC_FindClearSpot(start, false, &starts[i]);
            }
        }
        DC_BuildZones(&scenario->zones, &level, starts);
    }
    return units.count;
}

/* find_clear_spot (EXP 0x4259de) scans squares in X-major order. Cells
 * inside the previous square were already tested at the smaller radius. */
static bool spawn_animal(const ScenarioObject *source, int habitat) {
    uint16_t type = DC_ScenarioActor(source->type, 0);
    if (type < MT_SALY || type > MT_SNAK || !L_Contains(&level, source->cell.x, source->cell.y)) {
        return false;
    }
    bool air = type == MT_AVII;
    for (int r = 0; r < level.width || r < level.height; ++r) {
        for (int dx = -r; dx <= r; ++dx) {
            for (int dy = -r; dy <= r; ++dy) {
                if (abs(dx) < r && abs(dy) < r) {
                    continue;
                }
                ivec2_t cell = {source->cell.x + dx, source->cell.y + dy};
                if (!L_Contains(&level, cell.x, cell.y) || (!air && !L_IsWalkable(&level, cell.x, cell.y)) || DC_Occupant(cell, air, false)) {
                    continue;
                }
                mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), type);
                if (!unit) {
                    return false;
                }
                unit->owner           = DC_TEAM_WILDLIFE;
                unit->team            = DC_TEAM_WILDLIFE;
                unit->allegiance      = ALLEGIANCE_NEUTRAL;
                unit->special.habitat = (uint8_t)habitat;
                return true;
            }
        }
    }
    return false;
}

/* EXP renat_handle (0x4588d1) keeps recruited animals in their original
 * source until death. Rebuild the live counts from the archived actors. */
void        DC_TickWildlife(bool first) {
    const ScenarioFile *scenario = level.native_data;
    if (!scenario || !scenario->source_count) {
        return;
    }
    int counts[HABITATS] = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (th->function == P_MobjThinker && !unit->remove && unit->hp > 0 && unit->type_id >= MT_SALY && unit->type_id <= MT_SNAK && unit->special.habitat && unit->special.habitat <= scenario->source_count) {
            ++counts[unit->special.habitat - 1];
        }
    }
    for (int i = 0; i < scenario->source_count; ++i) {
        const ScenarioObject *source = &scenario->objects[scenario->sources[i]];
        if (!L_Contains(&level, source->cell.x, source->cell.y)) {
            continue;
        }
        if (first) {
            for (int j = counts[i]; j < source->status; ++j) {
                if (!spawn_animal(source, i + 1)) {
                    break;
                }
                ++counts[i];
            }
        }
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function != P_MobjThinker || unit->remove || unit->team != DC_TEAM_WILDLIFE || unit->hp <= 0 || unit->special.habitat != i + 1 || unit->special.distance || (P_DC_Random() & 3)) {
                continue;
            }
            /* EXP renat_handle draws both offsets again on a map edge.
             * Stop at a full RNG cycle if no pair reaches the map. */
            enum { OFFSET_MASK = 15, OFFSET_ORIGIN = 7 };
            uint8_t first_draw = level.random_index;
            do {
                int x = source->cell.x + (int)(P_DC_Random() & OFFSET_MASK) - OFFSET_ORIGIN;
                int y = source->cell.y + (int)(P_DC_Random() & OFFSET_MASK) - OFFSET_ORIGIN;
                if (L_Contains(&level, x, y)) {
                    if (P_MoveUnitTo(&level, unit, fixed2_cell_center((ivec2_t){x, y}))) {
                        unit->move_only = false;
                    }
                    break;
                }
            } while (level.random_index != first_draw);
        }
        if (!(P_DC_Random() & 127) && counts[i] < source->status) {
            spawn_animal(source, i + 1);
            return;
        }
    }
}
