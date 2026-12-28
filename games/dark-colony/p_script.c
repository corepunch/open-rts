#include "dark-colony.h"
#include "dc_local.h"
#include "i_platform.h"
#include "info.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void  replace_extension(char *dst, size_t dst_size, const char *path, const char *ext) {
    char copy[1024];
    /* glibc clears the output before reading the input to snprintf */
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

static char *load_text(const char *path) {
    FILE *fp = fopen(DC_AssetPath(path), "rb");
    if (!fp) {
        return NULL;
    }
    fclose(fp);
    blob_t blob;
    if (!W_ReadFile(path, &blob)) {
        return NULL;
    }
    char *text = malloc(blob.size + 1);
    if (!text) {
        W_FreeFile(&blob);
        return NULL;
    }
    memcpy(text, blob.bytes, blob.size);
    text[blob.size] = '\0';
    W_FreeFile(&blob);
    return text;
}

static void  trim_copy(char *dst, size_t dst_size, const char *src) {
    while (*src && isspace((unsigned char)*src)) {
        ++src;
    }
    size_t len = strlen(src);
    while (len > 0 && isspace((unsigned char)src[len - 1])) {
        --len;
    }
    if (len >= dst_size) {
        len = dst_size - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

/* EXP.EXE 0x4548e3 uses signed 16-bit operands. Compile the text once,
 * preserving native trigger IDs, precedence and the order of RNG draws. */
enum {
    TRIGGERS     = 128,
    NATIVE_TYPES = 128,
    STACK_LIMIT  = 256,
    MAX_CODE     = UINT16_MAX,
    MISSION_V2   = 0x324f5254,
    MISSION_V3   = 0x334f5254,
    MISSION_V4   = 0x344f5254,
    MISSION_V5   = 0x354f5254
};

typedef enum {
    NUMBER, COUNTER, RANDOM, SIDE, TYPE, CITY, VENT, STAT, TSTAT,
    OR, AND, EQ, NE, LT, GT, LE, GE, ADD, SUB, MUL, DIV, MOD, TEST,
    MSG, BAIL, REINFORCE, REINFORCE2, WAYPOINT, NEWTYPE, SETARRAY, SETLIFES, EXOMONEY,
    NEWRATE, NEWRATE2, SETMONEY, ALLY, VISION, AI, AIMSG, NOUNDEPLOY, ARTIFACT,
    ABDUCT, DFIDDLE, NOPICKUP, FUNKYTOWER
} Opcode;

typedef struct {
    uint8_t  op;
    uint8_t  args;
    uint16_t value;
} Instruction;

typedef struct {
    uint16_t begin;
    uint16_t end;
    bool     trip;
} Trigger;

typedef struct {
    uint32_t version;
    uint32_t clock;
    uint32_t state;
    uint32_t council;
    uint8_t  lives[TRIGGERS];
    int16_t  variables[NATIVE_TYPES];
    uint16_t deaths[DC_PLAYER_COUNT][NATIVE_TYPES];
    uint16_t lost[DC_PLAYER_COUNT];
    uint16_t kills[DC_PLAYER_COUNT];
    uint32_t income[DC_PLAYER_COUNT];
    uint8_t  ai[DC_PLAYER_COUNT];
    uint8_t  weights[DC_PLAYER_COUNT][4];
    uint8_t  no_pickup;
    uint8_t  tower;
    uint8_t  no_undeploy;
    uint8_t  started;
    uint8_t  dependency[DC_PLAYER_COUNT][DC_DEPEND_ROWS];

    dc_career_t career;
    uint16_t    commander_kills;
    uint16_t    nearby_kills;
} Progress;

typedef struct {
    int  id;
    char text[256];
} ScriptMessage;

struct ScriptState {
    Progress      progress;
    dc_army_t     armies[DC_PLAYER_COUNT];
    dc_routes_t   routes[DC_PLAYER_COUNT];
    uint32_t      army_hash[DC_PLAYER_COUNT];
    Trigger       triggers[TRIGGERS];
    Instruction  *code;
    unsigned      length;
    unsigned      capacity;
    unsigned      errors;
    bool          outcome;
    bool          scanned;
    blob_t        grid;
    ScriptMessage messages[64];
    int           message_count;
    dc_history_t  history;
};

typedef struct {
    ScriptState *script;
    const char  *p;
    int          depth;
} Parser;

typedef struct {
    ScriptState    *script;
    level_t        *map;
    mobj_t *const  *units;
    int             count;
    const mobj_t   *entrant;
    uint8_t         city[DC_PLAYER_COUNT];
    int             troops[DC_PLAYER_COUNT];
} Context;

static ScriptState *active_script(const level_t *map) {
    const Mission *mission = map ? map->mission : NULL;
    return mission ? mission->script : NULL;
}

/* only To Battle supplies a continuation. A direct load, network match
 * or replay must not inherit the previous commander's statistics. */
static struct {
    char        map[64];
    dc_career_t career;
} pending;

void                DC_NextCareer(const char *map, dc_career_t career) {
    snprintf(pending.map, sizeof(pending.map), "%s", M_FileName(map));
    pending.career = career;
}

int                 DC_CommanderType(int team, int type) {
    const ScriptState *script = active_script(&level);
    if (type < DC_TYPE_HUMAN_COMMANDER || type > DC_TYPE_GRAY_COMMANDER_MAX) {
        return type;
    }
    // mob_set_troop 0x4251f4 chooses the seat's rank, including rank zero.
    const dc_skirmish_t *setup = DC_LevelSkirmish(&level);
    int                  base  = type < DC_TYPE_GRAY_COMMANDER ? DC_TYPE_HUMAN_COMMANDER : DC_TYPE_GRAY_COMMANDER;
    int                  rank  = setup ? setup->rank : team == DC_TEAM_PLAYER && script ? script->progress.career.rank : 0;
    return base + rank;
}

/* EXP do_win_game 0x40482c and 0x405548. Unlike the loss counters,
 * medals count kills by the commander. Promotion counts nearby deaths. */
dc_career_t         DC_Debrief(bool victory, int scene) {
    const ScriptState *script = active_script(&level);
    if (!script) {
        return (dc_career_t){0};
    }
    const Progress *p      = &script->progress;
    dc_career_t     record = p->career;
    if (!victory || scene < 0) {
        return record;
    }
    enum { SERVICE = 1, COMBAT = 2, COMMAND = 4, VALOR = 8, FINAL = 16, EIGHTH = 32 };
    record.kills  += p->commander_kills;
    record.medals |= SERVICE;
    if (p->commander_kills >= 15 && !(record.medals & COMBAT)) {
        record.medals |= COMBAT;
    } else if (p->commander_kills >= 30) {
        record.medals |= COMMAND;
    }
    if (record.kills >= 80) {
        record.medals |= VALOR;
    }
    if (scene == 14) {
        record.medals |= FINAL;
    } else if (scene == 7) {
        record.medals |= EIGHTH;
    }
    static const int experience[] = {10, 100, 400};
    static const int missions[]   = { 5,  10,  15};
    if (record.rank < DC_COMMANDER_RANKS - 1) {
        unsigned earned = record.experience + p->nearby_kills;
        if (earned >= (unsigned)experience[record.rank] || scene + 1 >= missions[record.rank]) {
            ++record.rank;
            record.experience = 0;
        } else {
            record.experience = (uint16_t)earned;
        }
    }
    return record;
}

void                G_UnitKilled(mobj_t *victim, mobj_t *killer) {
    ScriptState *script = active_script(&level);
    if (!script || !victim || victim->team >= DC_PLAYER_COUNT || victim->native_type_id >= NATIVE_TYPES || DC_IsEffect(victim)) {
        return;
    }
    Progress *progress = &script->progress;
    ++progress->deaths[victim->team][victim->native_type_id];
    ++progress->lost[victim->team];
    // start_rotting 0x41ef65 requests extraction at the actual death
    // cell. The NOPICKUP command at team +0xbb4 suppresses this flight.
    if (!netgame && !(progress->no_pickup & (1u << victim->team)) && victim->native_type_id >= DC_TYPE_HUMAN_COMMANDER && victim->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX) {
        DropshipPayload pickup = {DC_PICKUP, (int)victim->id};
        mobj_t         *ship   = DC_StartDropship(victim->team, fixed2_cell(fixed3_xy(victim->core.position)), &pickup, 1);
        if (ship) {
            // the missile pass runs after this turn's flight updates
            ship->drop.stage = DC_SHIP_LAUNCH;
            DC_SetAnimation(ship, DC_ANIM_STAND, DC_ANIM_LOOP);
            DC_ShowAnimation(ship);
        }
    }
    if (killer && killer->team < DC_PLAYER_COUNT && killer->team != victim->team) {
        ++progress->kills[killer->team];
    }
    if (!killer || killer->team != DC_TEAM_PLAYER || netgame || DC_LevelSkirmish(&level)) {
        return;
    }
    if (victim->team != killer->team && killer->native_type_id >= DC_TYPE_HUMAN_COMMANDER && killer->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX && progress->commander_kills < UINT16_MAX) {
        ++progress->commander_kills;
    }
    /* EXP missile_do_damage 0x45ad4f uses the first commander slot. */
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *commander = (const mobj_t *)th;
        if (th->function != P_MobjThinker || commander->remove || commander->hp <= 0 || commander->team != DC_TEAM_PLAYER || commander->native_type_id < DC_TYPE_HUMAN_COMMANDER || commander->native_type_id > DC_TYPE_GRAY_COMMANDER_MAX) {
            continue;
        }
        ivec2_t delta = ivec2_sub(DC_OccupiedPosition(commander), DC_OccupiedPosition(victim));
        if (abs(delta.x) + abs(delta.y) < 20 && progress->nearby_kills < UINT16_MAX) {
            ++progress->nearby_kills;
        }
        break;
    }
}

void                DC_BeginScript(level_t *map) {
    ScriptState *script = active_script(map);
    if (script && !netgame && !DC_LevelSkirmish(map) && pending.map[0] && !strcasecmp(M_FileName(map->map_path), pending.map)) {
        script->progress.career = pending.career;
    }
    pending.map[0] = 0;
    if (script && !script->progress.started) {
        for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
            script->progress.income[i] = map->player_resources[i][0];
        }
        /* bind the network handshake to executable mission instructions,
         * without incorporating localized MSG entries or host pointers */
        uint32_t hash = map->resource_digest;
        for (int i = 0; i < TRIGGERS; ++i) {
            const Trigger *trigger = &script->triggers[i];
            hash = G_HashValue(hash, trigger->begin | ((uint32_t)trigger->end << 16));
            hash = G_HashValue(hash, trigger->trip);
        }
        for (unsigned i = 0; i < script->length; ++i) {
            const Instruction *code = &script->code[i];
            hash = G_HashValue(hash, code->op | (code->args << 8) | ((uint32_t)code->value << 16));
        }
        for (size_t i = 0; i < script->grid.size; ++i) {
            hash = G_HashValue(hash, script->grid.bytes[i]);
        }
        map->resource_digest     = hash;
        script->progress.started = 1;
    }
}

void                DC_RecordIncome(level_t *map, int owner, int amount) {
    ScriptState *script = active_script(map);
    if (script && (unsigned)owner < DC_PLAYER_COUNT && amount > 0) {
        script->progress.income[owner] += (uint32_t)amount;
    }
}

int                 DC_ScriptAI(const level_t *map, int owner, int initial) {
    const ScriptState *script = active_script(map);
    return script && (unsigned)owner < DC_PLAYER_COUNT && script->progress.ai[owner] ? script->progress.ai[owner] - 1 : initial;
}

const uint8_t      *DC_ArmyWeights(const level_t *map, int owner) {
    const ScriptState *script = active_script(map);
    if (!script || (unsigned)owner >= DC_PLAYER_COUNT) {
        return NULL;
    }
    const uint8_t *weights = script->progress.weights[owner];
    return weights[0] || weights[1] || weights[2] || weights[3] ? weights : NULL;
}

bool                DC_CanUndeploy(void) {
    const ScriptState *script = active_script(&level);
    return !script || !script->progress.no_undeploy;
}

bool                DC_DependencyAllowed(int team, int row) {
    if ((row == DC_DEPEND_EXO_CENTER || row == DC_DEPEND_MIND_HIVE) && !DC_BasePosition(team, NULL)) {
        return false;
    }
    const ScriptState *script = active_script(&level);
    if (script && (unsigned)team < DC_PLAYER_COUNT && (unsigned)row < DC_DEPEND_ROWS && script->progress.dependency[team][row]) {
        return script->progress.dependency[team][row] == 2;
    }
    return !script || DC_InitialDependency(team, row);
}

// serialize the stable prefix only. Never persist pointers, zone geometry
// or a cached checksum supplied by a save file.
enum { TACTICAL_SIZE = offsetof(ScriptState, routes), ROUTED_SIZE = offsetof(ScriptState, army_hash) };

dc_routes_t        *DC_Routes(level_t *map, int owner) {
    ScriptState *script = active_script(map);
    return script && (unsigned)owner < DC_PLAYER_COUNT ? &script->routes[owner] : NULL;
}

dc_army_t          *DC_Army(level_t *map, int owner) {
    ScriptState *script = active_script(map);
    return script && (unsigned)owner < DC_PLAYER_COUNT ? &script->armies[owner] : NULL;
}

void                DC_ArmyChanged(level_t *map, int owner) {
    ScriptState *script = active_script(map);
    if (!script || (unsigned)owner >= DC_PLAYER_COUNT) {
        return;
    }
    if (script->progress.version != MISSION_V5) {
        script->progress.version = MISSION_V4;
    }
    const uint8_t *bytes = (const uint8_t *)&script->armies[owner];
    uint32_t       hash  = 0;
    for (size_t i = 0; i < sizeof(dc_army_t); ++i) {
        hash = (hash ^ bytes[i]) * UINT32_C(16777619);
    }
    script->army_hash[owner] = hash;
}

uint32_t            DC_MissionHash(uint32_t hash) {
    const ScriptState *script = active_script(&level);
    if (!script) {
        return hash;
    }
    const uint8_t *bytes = (const uint8_t *)&script->progress;
    for (size_t i = 0; i < sizeof(Progress); ++i) {
        hash = (hash ^ bytes[i]) * UINT32_C(16777619);
    }
    if (script->progress.version == MISSION_V5) {
        const uint8_t *paths = (const uint8_t *)script->routes;
        for (size_t n = 0; n < sizeof(script->routes); ++n) {
            hash = (hash ^ paths[n]) * UINT32_C(16777619);
        }
    }
    if (script->progress.version == MISSION_V4 || script->progress.version == MISSION_V5) {
        for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
            hash = G_HashValue(hash, script->army_hash[i]);
        }
    }
    return hash;
}

const void         *DC_MissionArchive(size_t *size) {
    const ScriptState *script = active_script(&level);
    *size = !script ? 0 : script->progress.version == MISSION_V5 ? ROUTED_SIZE : script->progress.version == MISSION_V4 ? TACTICAL_SIZE : sizeof(Progress);
    return script;
}

/* ORTSDC1 included 64 parsed blocks. Recover their IDs and progress without
 * ever accepting executable commands or pointers from a saved game. */
typedef struct {
    int32_t id;
    uint8_t trip;
    uint8_t fired;
    uint8_t unused[2986];
    int32_t commands;
    uint8_t condition[64];
} LegacyTrigger;

typedef struct {
    uint8_t       messages[64 * 260];
    int32_t       message_count;
    LegacyTrigger blocks[64];
    int32_t       block_count;
    int32_t       elapsed_ms;
    int32_t       state;
    int32_t       cities;
    uint8_t       slots[32 * 20];
    int32_t       council;
    int32_t       variables[15];
    int32_t       arrays[8][128];
} LegacyMission;

_Static_assert(sizeof(LegacyMission) == 217300, "ORTSDC1 script layout");

static int32_t legacy_value(const void *data, size_t offset) {
    int32_t value;
    memcpy(&value, (const uint8_t *)data + offset, sizeof(value));
    return value;
}

bool           DC_ValidateMissionArchive(const void *data, size_t size) {
    if (!size) {
        return true;
    }
    if (!data) {
        return false;
    }
    if (size == ROUTED_SIZE || size == TACTICAL_SIZE || size == sizeof(Progress) || size == offsetof(Progress, career)) {
        Progress p = {0};
        memcpy(&p, data, size >= TACTICAL_SIZE ? sizeof(p) : size);
        if (size >= TACTICAL_SIZE) {
            for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
                dc_army_t a;
                memcpy(&a, (const uint8_t *)data + offsetof(ScriptState, armies) + i * sizeof(a), sizeof(a));
                if (a.sightings > MAX_OBJECTS || a.count > DC_MAX_TROOPS) {
                    return false;
                }
                for (int n = 0; n < a.sightings; ++n) {
                    if (a.contacts[n].type >= DC_TYPE_COUNCIL_COUNT || a.contacts[n].team >= DC_PLAYER_COUNT) {
                        return false;
                    }
                }
                for (int n = 0; n < a.count; ++n) {
                    const dc_member_t *member = &a.members[n];
                    if (member->task >= DC_TASKS || member->slot >= DC_AI_CLASSES || member->group >= (member->task == DC_ATTACK ? DC_ATTACK_GROUPS : DC_GUARD_GROUPS)) {
                        return false;
                    }
                }
            }
        }
        unsigned version = size == ROUTED_SIZE ? MISSION_V5 : size == TACTICAL_SIZE ? MISSION_V4 : size == sizeof(p) ? MISSION_V3 : MISSION_V2;
        return p.version == version && p.state <= MISSION_ALLY_LOST && p.council <= 1 && p.started <= 1 && p.career.reserved <= 1 && p.career.rank < DC_COMMANDER_RANKS && p.career.medals < (1u << DC_MEDAL_COUNT);
    }
    if (size != sizeof(LegacyMission)) {
        return false;
    }
    int count = legacy_value(data, offsetof(LegacyMission, block_count));
    if ((unsigned)count > 64 || (unsigned)legacy_value(data, offsetof(LegacyMission, message_count)) > 64 || (unsigned)legacy_value(data, offsetof(LegacyMission, cities)) > 32) {
        return false;
    }
    for (int i = 0; i < count; ++i) {
        size_t pos = offsetof(LegacyMission, blocks) + i * sizeof(LegacyTrigger);
        if ((unsigned)legacy_value(data, pos) >= TRIGGERS || (unsigned)legacy_value(data, pos + offsetof(LegacyTrigger, commands)) > 32) {
            return false;
        }
    }
    return (unsigned)legacy_value(data, offsetof(LegacyMission, state)) <= MISSION_ALLY_LOST && (unsigned)legacy_value(data, offsetof(LegacyMission, council)) <= 1 && legacy_value(data, offsetof(LegacyMission, elapsed_ms)) >= 0;
}

bool           DC_RestoreMission(const void *data, size_t size) {
    ScriptState *script = active_script(&level);
    if (!size) {
        return !script;
    }
    if (!script || !DC_ValidateMissionArchive(data, size)) {
        return false;
    }
    script->scanned = false;
    Progress *p = &script->progress;
    if (size == ROUTED_SIZE || size == TACTICAL_SIZE || size == sizeof(*p) || size == offsetof(Progress, career)) {
        if ((unsigned)legacy_value(data, offsetof(Progress, council)) != p->council) {
            return false;
        }
        memset(script->armies, 0, sizeof(script->armies));
        memset(script->routes, 0, sizeof(script->routes));
        memset(script->army_hash, 0, sizeof(script->army_hash));
        memset(p, 0, sizeof(*p));
        memcpy(script, data, size);
        p->career.reserved = 0;
        if (size >= TACTICAL_SIZE) {
            for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
                DC_ArmyChanged(&level, i);
            }
        } else {
            p->version = MISSION_V3;
        }
        return true;
    }
    if ((unsigned)legacy_value(data, offsetof(LegacyMission, council)) != p->council) {
        return false;
    }
    p->clock = (uint32_t)legacy_value(data, offsetof(LegacyMission, elapsed_ms)) * RTS_TICRATE;
    p->state = legacy_value(data, offsetof(LegacyMission, state));
    int count = legacy_value(data, offsetof(LegacyMission, block_count));
    for (int i = 0; i < count; ++i) {
        size_t pos = offsetof(LegacyMission, blocks) + i * sizeof(LegacyTrigger);
        int    id  = legacy_value(data, pos);
        if (p->council || ((const uint8_t *)data)[pos + offsetof(LegacyTrigger, fired)]) {
            p->lives[id] = !((const uint8_t *)data)[pos + offsetof(LegacyTrigger, fired)];
        }
    }
    size_t variables = p->council ? offsetof(LegacyMission, variables) : offsetof(LegacyMission, arrays);
    for (int i = 0; i < (p->council ? 15 : 128); ++i) {
        p->variables[i] = (int16_t)legacy_value(data, variables + i * 4);
    }
    if (p->council) {
        for (int team = 0; team < DC_PLAYER_COUNT; ++team) {
            for (int i = 0; i < NATIVE_TYPES; ++i) {
                unsigned n = legacy_value(data, offsetof(LegacyMission, arrays) + (team * 128 + i) * 4);
                p->deaths[team][i]  = (uint16_t)n;
                p->lost[team]      += (uint16_t)n;
            }
        }
    }
    return true;
}

static bool emit(ScriptState *s, Opcode op, int args, int value) {
    if (s->length == MAX_CODE) {
        return false;
    }
    if (s->length == s->capacity) {
        unsigned     capacity = s->capacity ? s->capacity * 2 : 128;
        Instruction *code     = realloc(s->code, capacity * sizeof(*code));
        if (!code) {
            return false;
        }
        s->capacity = capacity;
        s->code     = code;
    }
    s->code[s->length++] = (Instruction){(uint8_t)op, (uint8_t)args, (uint16_t)value};
    return true;
}

static void whitespace(Parser *parser) {
    while (isspace((unsigned char)*parser->p)) {
        ++parser->p;
    }
}

static bool expression(Parser *parser, int minimum) {
    static const struct {
        const char *name;
        int         precedence;
        Opcode      op;
    } ops[] = {
        {"||", 1, OR},  {"&&", 2, AND}, {"==", 3, EQ}, {"!=", 3, NE},
        {"<=", 3, LE},  {">=", 3, GE},  {"<",  3, LT}, {">",  3, GT},
        {"+",  4, ADD}, {"-",  4, SUB}, {"*",  5, MUL}, {"/", 5, DIV}, {"%", 5, MOD}
    };
    if (++parser->depth > 32) {
        return false;
    }
    whitespace(parser);
    char c = *parser->p;
    if (isdigit((unsigned char)c) || (c == '-' && isdigit((unsigned char)parser->p[1]))) {
        char *end;
        long  number = strtol(parser->p, &end, 10);
        if (number < INT16_MIN || number > UINT16_MAX || !emit(parser->script, NUMBER, 0, (int)number)) {
            return false;
        }
        parser->p = end;
    } else if (c == '(') {
        ++parser->p;
        if (!expression(parser, 1) || *parser->p != ')') {
            return false;
        }
        ++parser->p;
    } else if (c == 's' || c == 'b' || c == 'm') {
        ++parser->p;
        if (*parser->p != '(') {
            return false;
        }
        int args = 0;
        do {
            ++parser->p;
            if (++args > 3 || !expression(parser, 1)) {
                return false;
            }
        } while (*parser->p == ',');
        Opcode op = c == 'b' ? CITY : c == 'm' ? VENT : args == 3 ? TSTAT : STAT;
        if (*parser->p != ')' || args != (op == TSTAT ? 3 : 2) || !emit(parser->script, op, args, 0)) {
            return false;
        }
        ++parser->p;
    } else {
        Opcode op = c == 'S' ? SIDE : c == 't' ? TYPE : c == 'r' ? RANDOM : c == 'c' ? COUNTER : NUMBER;
        if (op == NUMBER || !emit(parser->script, op, 0, 0)) {
            return false;
        }
        ++parser->p;
    }
    for (;;) {
        whitespace(parser);
        /* HUMAN09 has an extra conjunction in b(1,3)&&==0. */
        if (!strncmp(parser->p, "&&==", 4)) {
            parser->p += 2;
        }
        unsigned i = 0;
        for (; i < sizeof(ops) / sizeof(*ops); ++i) {
            if (!strncmp(parser->p, ops[i].name, strlen(ops[i].name))) {
                break;
            }
        }
        if (i == sizeof(ops) / sizeof(*ops) || ops[i].precedence < minimum) {
            --parser->depth;
            return true;
        }
        parser->p += strlen(ops[i].name);
        if (!expression(parser, ops[i].precedence + 1) || !emit(parser->script, ops[i].op, 2, 0)) {
            return false;
        }
    }
}

static bool command(ScriptState *script, const char *line) {
    static const struct {
        const char *name;
        Opcode      op;
        uint8_t     min;
        uint8_t     max;
    } commands[] = {
        {"msg",        MSG,         5,  5}, {"bail",      BAIL,      1,  2},
        {"reinforce",  REINFORCE,   5, 15}, {"reinforce2",REINFORCE2,5, 15},
        {"waypoint",   WAYPOINT,    5, 19}, {"newtype",   NEWTYPE,   3,  3},
        {"setarray",   SETARRAY,    2,  2}, {"setlifes",  SETLIFES,  2,  2},
        {"exomoney",   EXOMONEY,    2,  2}, {"setmoney",  SETMONEY,  3,  3},
        {"newrate",    NEWRATE,     3,  3}, {"newrate2",  NEWRATE2,  3,  3},
        {"ally",       ALLY,        3,  3}, {"vision",    VISION,    2,  3},
        {"ai",         AI,          2,  2}, {"aimsg",     AIMSG,     4,  4},
        {"noundeploy", NOUNDEPLOY,  0,  0}, {"artifact",  ARTIFACT,  2,  2},
        {"abduct",     ABDUCT,      2,  2}, {"dfiddle",   DFIDDLE,   3,  3},
        {"nopickup",   NOPICKUP,    1,  1}, {"funkytower",FUNKYTOWER,1,  1}
    };
    size_t len = strcspn(line, " \t");
    for (unsigned i = 0; i < sizeof(commands) / sizeof(*commands); ++i) {
        if (strlen(commands[i].name) != len || strncmp(line, commands[i].name, len)) {
            continue;
        }
        Parser parser = {script, line + len, 0};
        int    args   = 0;
        whitespace(&parser);
        while (*parser.p) {
            if (++args > commands[i].max || !expression(&parser, 1)) {
                return false;
            }
        }
        if (args < commands[i].min || !emit(script, commands[i].op, args, 0)) {
            return false;
        }
        script->outcome |= commands[i].op == BAIL && args == 2;
        return true;
    }
    return false;
}

static void reverse_code(Instruction *code, unsigned first, unsigned end) {
    while (first < end && first < --end) {
        Instruction swap = code[first];
        code[first++]    = code[end];
        code[end]        = swap;
    }
}

static void parse_tro(ScriptState *script, const char *path) {
    char    *text  = load_text(path);
    Trigger *block = NULL;
    for (char *line = text; line && *line;) {
        char *next = strpbrk(line, "\r\n");
        if (next) {
            *next++ = 0;
        }
        line += strspn(line, " \t");
        if (!*line) {
            line = next;
            continue;
        }
        if (isdigit((unsigned char)*line)) {
            char *end;
            long  id = strtol(line, &end, 10);
            end += strspn(end, " \t");
            bool trip = !strncmp(end, "trip", 4);
            block = NULL;
            if ((unsigned long)id < TRIGGERS && (trip || !strncmp(end, "norm", 4))) {
                end += 4;
                end += strspn(end, " \t");
                /* ALIEN02 trigger 8 omits the life count. */
                long     lives  = *end == '(' ? 1 : strtol(end, &end, 10);
                Parser   parser = {script, end, 0};
                unsigned start  = script->length;
                if ((unsigned long)lives <= UINT8_MAX && expression(&parser, 1) && !*parser.p && emit(script, TEST, 1, 0)) {
                    block = &script->triggers[id];
                    *block = (Trigger){(uint16_t)start, (uint16_t)script->length, trip};
                    script->progress.lives[id] = (uint8_t)lives;
                } else {
                    script->length = start;
                }
            }
            if (!block) {
                ++script->errors;
            }
        } else if (!strncmp(line, "end", 3)) {
            block = NULL;
        } else if (block) {
            if (command(script, line)) {
                /* EXP get_trigger links each action ahead of its predecessor.
                 * Reverse twice to keep the operands within each command. */
                reverse_code(script->code, block->end, script->length);
                block->end = (uint16_t)script->length;
            } else {
                ++script->errors;
                script->length = block->end;
            }
        } else {
            ++script->errors;
        }
        line = next;
    }
    for (int id = 0; id < TRIGGERS; ++id) {
        const Trigger *trigger = &script->triggers[id];
        for (unsigned i = trigger->begin; i < trigger->end; ++i) {
            if (script->code[i].op == TEST) {
                reverse_code(script->code, i + 1, trigger->end);
                break;
            }
        }
    }
    free(text);
}

static const char *script_message(const ScriptState *script, int id) {
    for (int i = 0; i < script->message_count; ++i) {
        if (script->messages[i].id == id) {
            return script->messages[i].text;
        }
    }
    return NULL;
}

/* EXP message_inject 0x46bb07 keeps sixteen IDs in the presentation
 * state. Local time and browsing do not enter the simulation checksum. */
dc_history_t      *DC_History(void) {
    ScriptState *script = active_script(&level);
    return script ? &script->history : NULL;
}

static void        enqueue(ScriptState *script, int id, int color, int style, int seconds) {
    dc_history_t *log = &script->history;
    if (log->count == DC_HISTORY_SIZE) {
        memmove(log->items, log->items + 1, (DC_HISTORY_SIZE - 1) * sizeof(*log->items));
        --log->count;
        if (log->cursor) {
            --log->cursor;
        } else {
            log->start = I_GetTicks();
        }
    }
    bool ready = log->cursor == log->count || log->items[log->cursor].seconds == DC_READ;
    if (ready) {
        log->cursor = log->count;
        log->start  = I_GetTicks();
        S_StartUISound(UI_SOUND_MESSAGE);
    }
    log->items[log->count++] = (dc_notice_t){.id = id, .color = color & 7, .style = style, .seconds = seconds};
}

const char        *DC_Message(uint32_t now, int step, int *palette) {
    ScriptState *script = active_script(&level);
    if (!script || !script->history.count) {
        return NULL;
    }
    dc_history_t *log = &script->history;
    dc_notice_t  *msg = log->cursor < log->count ? &log->items[log->cursor] : NULL;
    /* cl_message_draw 0x4489e7. Each newly displayed entry gets
     * its full duration, even if a single trigger pushed an entire page. */
    uint32_t elapsed = now - log->start;
    if (msg && msg->seconds != DC_READ && elapsed > msg->seconds * 1000u) {
        msg->seconds = DC_READ;
        if (log->cursor + 1 < log->count && log->items[log->cursor + 1].seconds != DC_READ) {
            msg        = &log->items[++log->cursor];
            log->start = now;
            elapsed    = 0;
            S_StartUISound(UI_SOUND_MESSAGE);
        }
    }
    if ((!msg || msg->seconds == DC_READ) && step) {
        if (step < 0 && log->cursor) {
            --log->cursor;
        } else if (step > 0 && log->cursor < log->count) {
            ++log->cursor;
        }
        msg = log->cursor < log->count ? &log->items[log->cursor] : NULL;
    }
    if (!msg) {
        return "";
    }
    if (palette) {
        int intensity = msg->seconds == DC_READ && msg->style > 1 ? 10 : 31;
        *palette = intensity * 8 + msg->color;
    }
    if (msg->seconds != DC_READ && (msg->style & DC_BLINK) && elapsed % 1000 < 200) {
        return "";
    }
    return script_message(script, msg->id);
}

static void        parse_messages(ScriptState *script, const char *path) {
    char *text = load_text(path);
    if (!text) {
        return;
    }
    ScriptMessage *current = NULL;
    for (char *line = text; line && *line;) {
        char *next = strpbrk(line, "\r\n");
        if (next) {
            char nl = *next;
            *next++ = 0;
            if (nl == '\r' && *next == '\n') {
                ++next;
            }
        }
        char token[256];
        trim_copy(token, sizeof(token), line);
        int id = 0;
        if (sscanf(token, "text %d", &id) == 1) {
            if (script->message_count < (int)(sizeof(script->messages) / sizeof(script->messages[0]))) {
                current = &script->messages[script->message_count++];
                memset(current, 0, sizeof(*current));
                current->id = id;
            }
        } else if (current && token[0] != '\0') {
            size_t len = strlen(current->text);
            snprintf(current->text + len, sizeof(current->text) - len, "%s%s", len > 0 ? " " : "", token);
        }
        line = next;
    }
    free(text);
}

static resourcevent_t *vent_at(level_t *map, int x, int y) {
    for (int i = 0; i < map->resource_vent_count; ++i) {
        resourcevent_t *vent = &map->resource_vents[i];
        if (vent->cell.x == x && vent->cell.y == y) {
            return vent;
        }
    }
    return NULL;
}

static int             statistic(const Context *ctx, int team, int stat) {
    if ((unsigned)team >= DC_PLAYER_COUNT) {
        return 0;
    }
    const Progress      *p     = &ctx->script->progress;
    const dc_skirmish_t *setup = DC_LevelSkirmish(ctx->map);
    switch (stat) {
    case 0:
        if (!setup) {
            return 0;
        }
        switch (team) {
        case 1: return setup->quantity * 64;
        case 2: return setup->flow * 64;
        case 3: return setup->erupting;
        case 4: return setup->renewable;
        case 5: return setup->storage;
        case 6: return setup->artifacts;
        default: return 0;
        }
    case 1:  return (int16_t)p->income[team];
    case 2:  return p->kills[team];
    case 3:  return p->lost[team];
    case 6:  return ctx->troops[team];
    case 10: return !ctx->map->daylight.phase;
    default: return 0;
    }
}

static mobj_t         *unit_at(int x, int y) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) {
            continue;
        }
        mobj_t *unit = (mobj_t *)th;
        if (unit->hp > 0 && !unit->remove && ivec2_equal(DC_OccupiedPosition(unit), (ivec2_t){x, y})) {
            return unit;
        }
    }
    return NULL;
}

static void            launch(Context *ctx, int team, ivec2_t origin, const DropshipPayload *payload, int count) {
    mobj_t *ship = DC_StartDropship(team, origin, payload, count);
    if (ship && ctx->script->scanned) {
        // the launch turn samples height 50 in this turn's object loop
        ++ship->drop.vertical;
    }
}

static void            reinforce(Context *ctx, const int *args, int count, bool ship) {
    int             team = args[0];
    ivec2_t         spot = {args[1], args[2]};
    DropshipPayload payload[DROPSHIP_MAX_PAYLOAD_TYPES];
    int             size = 0;
    if ((unsigned)team > DC_TEAM_RESEARCH || !L_Contains(ctx->map, spot.x, spot.y)) {
        return;
    }
    for (int i = 3; i + 1 < count && size < DROPSHIP_MAX_PAYLOAD_TYPES; i += 2) {
        int type = args[i];
        int n    = args[i + 1];
        if (n <= 0 || n > UINT8_MAX) {
            continue;
        }
        if (!DC_ScenarioActor(type, DC_PlayerRace(team))) {
            DC_UnhandledType("reinforce", type, spot);
            continue;
        }
        if (ship) {
            payload[size++] = (DropshipPayload){type, n};
        } else {
            for (int j = 0; j < n; ++j) {
                if (!DC_SpawnReinforcement(team, spot.x, spot.y, type)) {
                    break;
                }
            }
        }
    }
    if (size) {
        launch(ctx, team, spot, payload, size);
    }
}

static void            activate(Context *ctx, bool messages, Opcode op, const int *args, int count) {
    ScriptState *script = ctx->script;
    Progress    *p      = &script->progress;
    level_t     *map    = ctx->map;
    int          a      = count > 0 ? args[0] : 0;
    int          b      = count > 1 ? args[1] : 0;
    int          c      = count > 2 ? args[2] : 0;
    switch (op) {
    case MSG: {
        if (messages && (unsigned)c <= UINT8_MAX && script_message(script, c)) {
            enqueue(script, c, a, args[3], args[4]);
        }
        break;
    }
    case BAIL:
        if (count == 1) {
            /* the multiplayer map uses a winning player, resolved locally by elimination */
            break;
        }
        p->state = !a ? MISSION_WON : b == 3 ? MISSION_ALLY_LOST : MISSION_LOST;
        if (getenv("OPEN_RTS_DEBUG_SCRIPT")) {
            fprintf(stderr, "Dark Colony mission state -> %u (bail %d %d)\n", p->state, a, b);
        }
        break;
    case REINFORCE:
    case REINFORCE2:
        reinforce(ctx, args, count, op == REINFORCE);
        break;
    case WAYPOINT: {
        mobj_t *unit = unit_at(a, b);
        if (unit && c > 0 && c <= MAXWAYPOINTS && count == 3 + c * 2) {
            unit->waypoints = (waypoints_t){.count = c, .mode = WP_LOOP};
            for (int i = 0; i < c; ++i) {
                unit->waypoints.points[i] = (ivec2_t){args[3 + i * 2], args[4 + i * 2]};
            }
            unit->attack.target = NULL;
            P_ClearMove(unit);
            unit->movement.order_id      = 0;
            unit->movement.order_arrived = false;
        }
        break;
    }
    case NEWTYPE: {
        mobj_t *unit = unit_at(a, b);
        if (unit) {
            uint16_t type = DC_ScenarioActor(c, DC_PlayerRace(unit->team));
            if (!type) {
                DC_UnhandledType("newtype", c, (ivec2_t){a, b});
            } else if (P_MorphMobj(unit, type)) {
                unit->native_type_id = DC_ActorType(unit, c);
            }
        }
        break;
    }
    case SETARRAY:
        if ((unsigned)a < NATIVE_TYPES) {
            p->variables[a] = (int16_t)b;
        }
        break;
    case SETLIFES:
        if ((unsigned)a < TRIGGERS) {
            p->lives[a] = (uint8_t)b;
        }
        break;
    case EXOMONEY:
        if ((unsigned)a < DC_PLAYER_COUNT) {
            map->exo_income[a] = b;
        }
        break;
    case SETMONEY:
    case NEWRATE:
    case NEWRATE2: {
        resourcevent_t *vent = op == NEWRATE ? vent_at(map, b, c) : vent_at(map, a, b);
        if (vent) {
            bool                 active = vent->active;
            const dc_skirmish_t *setup  = DC_LevelSkirmish(map);
            if (op == SETMONEY) {
                vent->amount   = (int)((uint16_t)c * (setup ? setup->quantity : 4) / 4);
                vent->depleted = false;
            } else {
                vent->rate = (op == NEWRATE ? a : c) * (setup ? setup->flow : 4) / 4;
            }
            vent->active = vent->amount > 0 && vent->rate > 0;
            if (!active && vent->active) {
                DC_PlayExtra(DC_XTR_ERUPT);
            }
        }
        break;
    }
    case ALLY:
    case VISION:
        DC_SetAlliance(a, b, op == VISION, c != 0);
        DC_SetAlliance(b, a, op == VISION, c != 0);
        break;
    case AI:
        if ((unsigned)a < DC_PLAYER_COUNT && (unsigned)b <= DC_AI_GUARD) {
            p->ai[a] = (uint8_t)(b + 1);
        }
        break;
    case AIMSG:
        /* EXP ai_krusty_msg 0x469af2. The percentage is opt-in. */
        if ((unsigned)a < DC_PLAYER_COUNT && b == 2 && c == DC_AI_ROUTE_RISK && args[3] >= 0) {
            p->version = MISSION_V5;
            script->routes[a] = (dc_routes_t){.threshold = (unsigned)args[3] * 256 / 100};
            for (int group = 0; group < DC_ATTACK_GROUPS; ++group) {
                script->armies[a].attack[group].status = DC_CHOOSE;
            }
            DC_ArmyChanged(map, a);
        } else if ((unsigned)a < DC_PLAYER_COUNT && b == 2 && c >= 1 && c <= 4) {
            if (!DC_ArmyWeights(map, a)) {
                static const uint8_t defaults[] = {1, 1, 2, 4};
                memcpy(p->weights[a], defaults, sizeof(defaults));
            }
            p->weights[a][c - 1] = (uint8_t)args[3];
        }
        break;
    case DFIDDLE:
        if ((unsigned)a < DC_PLAYER_COUNT && (unsigned)b < DC_DEPEND_ROWS) {
            p->dependency[a][b] = c ? 2 : 1;
        }
        break;
    case NOUNDEPLOY:
        p->no_undeploy = 1;
        break;
    case NOPICKUP:
        if ((unsigned)a < DC_PLAYER_COUNT) {
            p->no_pickup |= 1u << a;
        }
        break;
    case FUNKYTOWER:
        if ((unsigned)a < DC_PLAYER_COUNT) {
            p->tower |= 1u << a;
        }
        break;
    case ABDUCT:
        if ((unsigned)a < DC_PLAYER_COUNT && !(p->no_pickup & (1u << a))) {
            for (int i = 0; i < ctx->count; ++i) {
                mobj_t *unit = ctx->units[i];
                if (!unit->remove && unit->hp > 0 && unit->team == a && unit->native_type_id >= DC_TYPE_HUMAN_COMMANDER && unit->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX) {
                    DropshipPayload pickup = {DC_PICKUP, (int)unit->id};
                    launch(ctx, b, DC_OccupiedPosition(unit), &pickup, 1);
                    break;
                }
            }
        }
        break;
    case ARTIFACT:
        DC_SpawnReinforcement(DC_TEAM_RESEARCH, a, b, DC_TYPE_LENS + P_DC_Random() % (DC_TYPE_TEKTARA - DC_TYPE_LENS + 1));
        break;
    default:
        break;
    }
}

static void            run(Context *ctx, int id, bool messages) {
    const Trigger *block = &ctx->script->triggers[id];
    Progress      *p     = &ctx->script->progress;
    int            stack[STACK_LIMIT];
    int            top   = 0;
    if (!p->lives[id] || block->begin == block->end || block->trip != (ctx->entrant != NULL) || p->state != MISSION_ACTIVE) {
        return;
    }
    for (int i = block->begin; i < block->end; ++i) {
        Instruction ins = ctx->script->code[i];
        if (top < ins.args) {
            return;
        }
        top -= ins.args;
        int *args = stack + top;
        if (ins.op == TEST) {
            if (!args[0]) {
                return;
            }
            if (getenv("OPEN_RTS_DEBUG_SCRIPT")) {
                fprintf(stderr, "Dark Colony script block %d fired (%u lives)\n", id, p->lives[id]);
            }
            continue;
        }
        if (ins.op > TEST) {
            activate(ctx, messages, ins.op, args, ins.args);
            continue;
        }
        if (top >= STACK_LIMIT) {
            return;
        }
        int a     = ins.args ? args[0] : 0;
        int b     = ins.args >= 2 ? args[1] : 0;
        int value = 0;
        switch (ins.op) {
        case NUMBER:  value = ins.value; break;
        case COUNTER: value = p->clock / (WORLD_CLOCK_MS * 16 * RTS_TICRATE); break;
        case RANDOM:  value = P_DC_Random(); break;
        case SIDE:    value = ctx->entrant ? ctx->entrant->team : -1; break;
        case TYPE:    value = ctx->entrant ? ctx->entrant->native_type_id : -1; break;
        case CITY:    value = (unsigned)a < DC_PLAYER_COUNT && (unsigned)b < 5 && (ctx->city[a] & (1u << b)); break;
        case VENT: {
            const resourcevent_t *vent = vent_at(ctx->map, a, b);
            value = vent && vent->amount > 0;
            break;
        }
        case STAT:    value = statistic(ctx, a, b); break;
        case TSTAT:
            if ((unsigned)a < DC_PLAYER_COUNT && (unsigned)args[2] < NATIVE_TYPES) {
                value = b == 0 ? p->deaths[a][args[2]] : b == 2 && !a ? p->variables[args[2]] : 0;
            }
            break;
        case OR:      value = a | b; break;
        case AND:     value = a & b; break;
        case EQ:      value = a == b; break;
        case NE:      value = a != b; break;
        case LT:      value = a < b; break;
        case GT:      value = a > b; break;
        case LE:      value = a <= b; break;
        case GE:      value = a >= b; break;
        case ADD:     value = a + b; break;
        case SUB:     value = a - b; break;
        case MUL:     value = a * b; break;
        case DIV:
        case MOD:
            if (!b) {
                return;
            }
            value = ins.op == DIV ? a / b : a % b;
            break;
        default: return;
        }
        stack[top++] = (int16_t)value;
    }
    if (p->lives[id]) {
        --p->lives[id];
    }
}

ScriptState           *DC_LoadScript(const char *map_path) {
    if (!map_path) {
        return NULL;
    }
    ScriptState *script = calloc(1, sizeof(*script));
    if (!script) {
        return NULL;
    }
    script->progress.version = MISSION_V3;
    script->progress.council = DC_CouncilMap(map_path);
    char path[1024];
    replace_extension(path, sizeof(path), map_path, ".MSG");
    parse_messages(script, path);
    replace_extension(path, sizeof(path), map_path, ".TRO");
    parse_tro(script, path);
    for (int i = 1; i < TRIGGERS; ++i) {
        if (!script->triggers[i].trip) {
            continue;
        }
        replace_extension(path, sizeof(path), map_path, ".MTG");
        blob_t *grid = &script->grid;
        if (!W_ReadFile(path, grid) || grid->size < 2 || grid->size != 2u + grid->bytes[0] * grid->bytes[1]) {
            W_FreeFile(grid);
            ++script->errors;
        }
        break;
    }
    if (getenv("OPEN_RTS_DEBUG_SCRIPT")) {
        fprintf(stderr, "Dark Colony mission %s: %u instructions, %u errors\n", map_path, script->length, script->errors);
    }
    return script;
}

unsigned               DC_ScriptErrors(const ScriptState *script) {
    return script ? script->errors : 1;
}

static void  update_script(ScriptState *script, level_t *map, mobj_t *const *units, int *unit_count, bool messages, int dt_ms, bool early) {
    if (!script || !map || !unit_count || script->progress.state != MISSION_ACTIVE || dt_ms <= 0 || !script->length) {
        return;
    }
    Context   ctx = {.script = script, .map = map, .units = units, .count = *unit_count};
    Progress *p   = &script->progress;
    if (!p->started) {
        for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
            p->income[i] += map->player_resources[i][0];
        }
        p->started = 1;
    }
    /* ordinary blocks run once per eight native ticks. Trip wires
     * still observe each cell crossing between these scans. */
    enum { INTERVAL = DC_TRIGGER_PERIOD * WORLD_CLOCK_MS * RTS_TICRATE };
    uint32_t previous = p->clock / INTERVAL;
    if (early || !script->scanned) {
        p->clock += dt_ms == RTS_TICK_MS ? 1000u : (uint32_t)dt_ms * RTS_TICRATE;
    }
    script->scanned     = early;
    bool           scan = p->clock / INTERVAL != previous;
    const uint8_t *grid = early ? NULL : script->grid.bytes;
    if (!scan && !grid) {
        return;
    }
    for (int i = 0; i < ctx.count; ++i) {
        mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0 || unit->team >= DC_PLAYER_COUNT || (unit->traits & MF_MISSILE)) {
            continue;
        }
        if (unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE) {
            for (int slot = 0; slot < DC_CITY_MODULE_COUNT; ++slot) {
                if (DC_ProductActorMatches(unit->type_id, DC_CityActor(DC_PlayerRace(unit->team), slot))) {
                    ctx.city[unit->team] |= 1u << slot;
                }
            }
        } else if (unit->type_id != MT_CITY_TOWER && unit->type_id != MT_PIMPTOWR && (G_UnitHoldsSide(unit) || unit->type_id == MT_VISION_SIGHT)) {
            ++ctx.troops[unit->team];
        }
    }
    if (grid && grid[0] == map->width && grid[1] == map->height) {
        for (int i = 0; i < ctx.count; ++i) {
            mobj_t *unit = units[i];
            if (unit->remove || unit->hp <= 0 || unit->team >= DC_PLAYER_COUNT || !(unit->traits & MF_MOBILE) || (unit->traits & MF_MISSILE) || unit->type_id == MT_DROPSHIP) {
                continue;
            }
            ivec2_t cell = DC_OccupiedPosition(unit);
            if (!L_Contains(map, cell.x, cell.y)) {
                continue;
            }
            unsigned at       = (map->height - 1 - cell.y) * map->width + cell.x;
            unsigned previous = unit->trip_cell;
            unit->trip_cell = (uint16_t)(at + 1);
            if (previous && previous != unit->trip_cell && grid[at + 2] && grid[at + 2] < TRIGGERS) {
                ctx.entrant = unit;
                run(&ctx, grid[at + 2], messages);
            }
        }
    }
    if (!scan) {
        return;
    }
    ctx.entrant = NULL;
    for (int id = 0; id < TRIGGERS; ++id) {
        if (p->lives[id]) {
            run(&ctx, id, messages);
        }
    }
}

// EXP Tick 0x4234db issues periodic orders between fauna and do_unit.
// keep trip wires on the completed positions and advance the clock once.
unsigned     DC_RunTriggers(int64_t clock)                                                                                                 {
    ScriptState *script = active_script(&level);
    // Sync_Building 0x45f677 reads the side flags before this turn's
    // script. AERO08 arms FUNKYTOWER on 8 and displays it on 9.
    unsigned towers = script ? script->progress.tower : 0;
    if (!(clock % DC_TRIGGER_PERIOD) && script && script->length && script->progress.state == MISSION_ACTIVE) {
        mobjlist_t units = P_ListMobjs();
        update_script(script, &level, units.items, &units.count, true, RTS_TICK_MS, true);
        P_FreeMobjList(&units);
    }
    return towers;
}

void         DC_UpdateScript(ScriptState *script, level_t *map, mobj_t *const *units, int *unit_count, hudtext_t *hud, int dt_ms)          {
    update_script(script, map, units, unit_count, hud != NULL, dt_ms, false);
}

MissionState DC_ScriptState(const ScriptState *script)                                                                                     {
    return script ? (MissionState)script->progress.state : MISSION_ACTIVE;
}

bool         DC_ScriptDecidesOutcome(const ScriptState *script)                                                                            {
    return script && script->outcome;
}

void         DC_FreeScript(ScriptState *script)                                                                                            {
    if (script) {
        W_FreeFile(&script->grid);
        free(script->code);
        free(script);
    }
}
