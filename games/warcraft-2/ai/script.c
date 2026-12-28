#include "w2_local.h"

#include <stdio.h>

/* CD 2X 1.3, resource 1277. Each profile points at a list of purchases,
 * a table of building delays and the first instruction, in that order. */
enum { SCRIPT_ENTRY = 277, FIRST_VAR = 9, END_VAR = FIRST_VAR + W2_AI_VARIABLES, WAVE_PERIOD = 50 };

bool        w2_script_start(const w2_blob_t *bank, int id, w2_script_t *script) {
    if (!bank || !bank->data || bank->size > UINT16_MAX || !script || id < 0 || id >= W2_SCRIPT_COUNT || bank->size < 2 * W2_SCRIPT_COUNT) {
        return false;
    }
    unsigned offset = read_u16_le(bank->data + id * 2);
    if (offset < 2 * W2_SCRIPT_COUNT || offset + 4 >= bank->size) {
        return false;
    }
    unsigned list   = read_u16_le(bank->data + offset);
    unsigned delays = read_u16_le(bank->data + offset + 2);
    if (list >= bank->size || delays + 2 * (MT_FORTRESS - MT_FARM + 1) > bank->size) {
        return false;
    }
    for (unsigned i = 0; i < W2_AI_ORDERS && list + i < bank->size; ++i) {
        uint8_t item = bank->data[list + i];
        if (item == 255) {
            *script = (w2_script_t){.pc = (uint16_t)(offset + 4)};
            script->vars[W2_AI_BUILD_LIMIT] = 255;
            return true;
        }
        if ((item < 60 || item > 84 || (item & 1)) && (item < 128 || item > 153)) {
            return false;
        }
    }
    return false;
}

static bool condition(const w2_census_t *census, const w2_script_t *script, unsigned test) {
    switch (test) {
    case 0: return census->yard;
    case 1: return census->keep;
    case 2: return census->castle;
    case 3: return census->workers >= script->vars[W2_AI_WORKERS];
    case 7: return census->enemy_workers;
    default: {
        unsigned domain = test - 4;
        return census->forces[domain] >= script->vars[W2_AI_GROUP_SIZE + 2 * domain] * script->vars[W2_AI_GROUP_COUNT + 2 * domain];
    }
    }
}

/* scripts/ai.lua adjusts only positive force quotas. One boat must
 * still fit its group and a zero request must stay disabled. */
static int  quota(unsigned request, int difficulty, bool transport) {
    if (!request || (transport && difficulty > 3)) {
        return (int)request;
    }
    int amount = (int)request + difficulty - 3;
    return amount < 1 ? 1 : amount > UINT8_MAX ? UINT8_MAX : amount;
}

static uint32_t sleep_cycles(uint32_t cycles, int difficulty) {
    static const uint8_t numerator[]   = {1, 5, 5, 1, 1, 1};
    static const uint8_t denominator[] = {1, 1, 4, 1, 2, 3};
    uint64_t             wait          = (uint64_t)cycles * numerator[difficulty] / denominator[difficulty];
    return wait > UINT32_MAX ? UINT32_MAX : (uint32_t)wait;
}

/* the countdown includes a separate tick for the transition from one to zero */
static bool program_step(const w2_blob_t *bank, w2_script_t *script, const w2_census_t *census, int difficulty) {
    if (!bank || !bank->data || !script || !census || script->pc >= bank->size) {
        return false;
    }
    if (script->wait) {
        --script->wait;
        return true;
    }
    unsigned pc = script->pc;
    /* a corrupt backward branch must not hang a simulation tick */
    for (size_t budget = bank->size; budget && pc < bank->size; --budget) {
        unsigned op = bank->data[pc++];
        unsigned n  = op == 2 ? 4 : op == 3 ? 1 : 2;
        if (op > 3 || n > bank->size - pc) {
            return false;
        }
        const uint8_t *args = bank->data + pc;
        pc += n;
        switch (op) {
        case 0:
            if (args[0] < FIRST_VAR || args[0] >= END_VAR) {
                return false;
            }
            unsigned index = args[0] - FIRST_VAR;
            bool     group = index == W2_AI_GROUP_SIZE || index == W2_AI_GROUP_SIZE + 2 || index == W2_AI_GROUP_SIZE + 4;
            bool     role  = index > W2_AI_WORKERS && index < W2_AI_WORKERS + 14 && index != W2_AI_WORKERS + 5;
            script->vars[index] = (uint8_t)(group || role ? quota(args[1], difficulty, index == W2_AI_WORKERS + 7) : args[1]);
            break;
        case 1:
            pc = read_u16_le(args);
            break;
        case 2:
            script->wait = sleep_cycles(read_u32_le(args), difficulty);
            break;
        case 3:
            if (*args >= 8) {
                return false;
            }
            if (!condition(census, script, *args)) {
                pc -= 2;
            }
            script->wait = 1;
            break;
        }
        if (script->wait) {
            if (pc >= bank->size) {
                return false;
            }
            script->pc = (uint16_t)pc;
            return true;
        }
    }
    return false;
}

bool        w2_script_step(const w2_blob_t *bank, w2_script_t *script, const w2_census_t *census) {
    return program_step(bank, script, census, 3);
}

static uint32_t program_signature(const w2_pud_t *pud, unsigned active) {
    uint32_t hash = G_HashValue(UINT32_C(2166136261), active);
    for (size_t i = 0; i < pud->programs.size; ++i) {
        hash = G_HashValue(hash, pud->programs.data[i]);
    }
    for (int p = 0; p < AI_MAX_TEAMS; ++p) {
        if (!(active & (1u << p))) {
            continue;
        }
        hash = G_HashValue(hash, pud->ai[p]);
    }
    return hash ? hash : 1;
}

void        w2_scripts_load(w2_archive_t *archive, level_t *map) {
    w2_pud_t              *pud     = map->native_data;
    w2_mission_t          *mission = map->mission;
    const AiGameInterface *game    = G_AiInterface();
    unsigned               active  = 0;
    for (int p = 0; p < AI_MAX_TEAMS; ++p) {
        if (game->player_level(map, p) != AI_LEVEL_NONE) {
            active |= 1u << p;
        }
    }
    w2_blob_free(&pud->programs);
    mission->scripts = (w2_scripts_t){0};
    if (!active) {
        return;
    }
    if (!w2_archive_extract(archive, SCRIPT_ENTRY, &pud->programs) || pud->programs.size > UINT16_MAX) {
        fprintf(stderr, "warcraft-2: no usable computer programs in MAINDAT 277\n");
        w2_blob_free(&pud->programs);
        return;
    }
    for (int p = 0; p < AI_MAX_TEAMS; ++p) {
        if (!(active & (1u << p))) {
            continue;
        }
        if (!w2_script_start(&pud->programs, pud->ai[p], &mission->scripts.player[p])) {
            fprintf(stderr, "warcraft-2: unsupported AIPL %u in slot %d, using standard plan\n", pud->ai[p], p);
        }
    }
    mission->scripts.signature = program_signature(pud, active);
}

/* the original human 8 save has no instruction pointer for the rebels.
 * Carry over the old armies only when their original program bank matches. */
void        w2_migrate_rebels(w2_scripts_t *saved) {
    const w2_mission_t *mission = level.mission;
    const w2_pud_t     *pud     = level.native_data;
    if (!mission || !pud || mission->campaign.orc || mission->campaign.number != 8 || saved->player[4].pc || !mission->scripts.player[4].pc) {
        return;
    }
    unsigned active = 0;
    for (int p = 0; p < AI_MAX_TEAMS; ++p) {
        if (p != 4 && G_AiInterface()->player_level(&level, p) != AI_LEVEL_NONE) {
            active |= 1u << p;
        }
    }
    if (saved->signature == program_signature(pud, active)) {
        saved->signature = mission->scripts.signature;
        w2_script_start(&pud->programs, pud->ai[4], &saved->player[4]);
    }
}

bool        w2_scripts_restore(const w2_scripts_t *saved) {
    const w2_pud_t *pud     = level.native_data;
    w2_mission_t   *mission = level.mission;
    if (!mission || !pud || (saved && (!saved->signature || saved->signature != mission->scripts.signature))) {
        return false;
    }
    w2_scripts_t restored = {.signature = mission->scripts.signature};
    for (int p = 0; p < AI_MAX_TEAMS; ++p) {
        if (mission->scripts.signature && G_AiInterface()->player_level(&level, p) != AI_LEVEL_NONE) {
            w2_script_start(&pud->programs, pud->ai[p], &restored.player[p]);
        }
        if (saved) {
            unsigned pc = saved->player[p].pc;
            if (!!pc != !!restored.player[p].pc || (pc && (pc < 2 * W2_SCRIPT_COUNT || pc >= pud->programs.size))) {
                return false;
            }
        }
    }
    /* saves predating this extension have no instruction pointer */
    mission->scripts = saved ? *saved : restored;
    return true;
}

static bool eligible(const mobj_t *unit) {
    return unit && !unit->remove && unit->hp > 0 && unit->type_id && unit->type_id <= W2_TYPE_COUNT;
}

static bool soldier(const mobj_t *unit) {
    uint32_t flags = MF_MOBILE | MF_ATTACK | MF_NOAUTOTARGET | MF_NOBLOCKMAP;
    return (unit->traits & flags) == (MF_MOBILE | MF_ATTACK) && !(mobjinfo[unit->type_id].w2.attributes & W2_HERO) && !w2_guarding(unit) && !unit->transport.boarded && !unit->transport.carrier && !unit->w2.ferry.phase;
}

static void census(int owner, mobj_t *const *units, int count, w2_census_t *result) {
    const uint32_t allies = G_AllianceMasks(&level)[owner] | (W2_Legacy() ? 0 : level.w2_match.neutral[owner]);
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (!eligible(unit)) {
            continue;
        }
        int  type   = unit->type_id;
        bool worker = type == MT_PEASANT || type == MT_PEON || type == MT_ATTACK_PEASANT || type == MT_ATTACK_PEON;
        if (unit->owner != owner) {
            if (worker && G_PlayerSide(unit->owner) && !(allies & (UINT32_C(0x40000000) >> unit->owner))) {
                result->enemy_workers = true;
            }
            continue;
        }
        result->workers += worker;
        if (soldier(unit) && !unit->attack.target) {
            ++result->forces[mobjinfo[type].w2.domain];
        }
        if (!W2_UnderConstruction(unit)) {
            result->yard   |= type == MT_HUMAN_SHIPYARD || type == MT_ORC_SHIPYARD;
            result->keep   |= type == MT_KEEP || type == MT_STRONGHOLD;
            result->castle |= type == MT_CASTLE || type == MT_FORTRESS;
        }
    }
}

/* 0x283ec selects the human opponent with the largest mobile force */
static int  send_waves(level_t *map, int owner, mobj_t *const *units, int count, w2_script_t *script) {
    const w2_pud_t *pud      = map->native_data;
    const uint32_t  allies   = G_AllianceMasks(map)[owner] | (W2_Legacy() ? 0 : map->w2_match.neutral[owner]);
    int             power[8] = {0};
    mobj_t         *goals[8] = {0};
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (!eligible(unit) || unit->owner >= 8 || unit->owner == owner || pud->owners[unit->owner] != 5 || !D_PlayerIsHuman(unit->owner) || (allies & (UINT32_C(0x40000000) >> unit->owner))) {
            continue;
        }
        int p = unit->owner;
        power[p] += !(mobjinfo[unit->type_id].w2.flags & W2_STRUCTURE);
        if (!goals[p] || (mobjinfo[unit->type_id].w2.flags & W2_HALL)) {
            goals[p] = unit;
        }
    }
    int target = -1;
    for (int p = 0; p < 8; ++p) {
        if (goals[p] && (target < 0 || power[p] > power[target])) {
            target = p;
        }
    }
    int sent = 0;
    for (int domain = 0; domain < W2_AI_DOMAINS; ++domain) {
        if (!script->vars[domain]) {
            continue;
        }
        script->vars[domain] = 0;
        if (target < 0) {
            continue;
        }
        int     size  = script->vars[W2_AI_GROUP_SIZE + 2 * domain];
        int     waves = script->vars[W2_AI_GROUP_COUNT + 2 * domain];
        int     n     = 0;
        mobj_t *group[UINT8_MAX];
        for (int i = 0; i < count && size && waves; ++i) {
            mobj_t *unit = units[i];
            if (!eligible(unit) || unit->owner != owner || !soldier(unit) || unit->attack.target || mobjinfo[unit->type_id].w2.domain != domain) {
                continue;
            }
            group[n++] = unit;
            if (n == size) {
                w2_ai_dispatch(map, owner, group, n, goals[target]);
                sent += n;
                n = 0;
                --waves;
            }
        }
        if (n) {
            w2_ai_dispatch(map, owner, group, n, goals[target]);
            sent += n;
        }
    }
    return sent;
}

bool        w2_script_tick(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count, bool think) {
    const w2_pud_t *pud     = map->native_data;
    w2_mission_t   *mission = map->mission;
    /* callers that override the factions also replace their production plan */
    if (!pud || !mission || !mission->scripts.signature || R_Rules()->factions != g_ruleset.factions) {
        return false;
    }
    w2_script_t *script = &mission->scripts.player[owner];
    if (!script->pc) {
        return false;
    }
    int difficulty = W2_Legacy() ? 3 : W2_Difficulty();
    /* scripts/ai.lua grants additional resources on the two highest
     * settings. Use the fixed simulation clock, never elapsed wall time. */
    if (difficulty >= 4 && (ctx->features & AI_FEATURE_ECONOMY) && leveltime % RTS_TICRATE == 0) {
        static const int bonus[][3] = {{50, 35, 25}, {100, 75, 50}};
        for (int i = 0; i < 3; ++i) {
            int amount = bonus[difficulty - 4][i];
            if (map->player_resources[owner][i] <= INT32_MAX - amount) {
                map->player_resources[owner][i] += amount;
            }
        }
    }
    /* level08h overrides the map's passive rescue player with a single
     * peasant force. Retain the script timer in saves between attacks. */
    if (!W2_Legacy() && owner == 4 && !mission->campaign.orc && mission->campaign.number == 8) {
        if (script->wait) {
            --script->wait;
        } else if (think && (ctx->features & AI_FEATURE_ATTACK)) {
            mobj_t *rebels[7] = {0};
            mobj_t *target    = NULL;
            int     n         = 0;
            int64_t closest   = INT64_MAX;
            for (int i = 0; i < count && n < 7; ++i) {
                mobj_t *unit = units[i];
                if (eligible(unit) && unit->owner == owner && unit->type_id == MT_PEASANT) {
                    rebels[n++] = unit;
                }
            }
            for (int i = 0; i < count && n; ++i) {
                mobj_t *candidate = units[i];
                if (!eligible(candidate) || (candidate->owner != 2 && candidate->owner != 6) || candidate->transport.boarded) {
                    continue;
                }
                int64_t d = fixed2_distance_squared64(fixed3_xy(rebels[0]->core.position), fixed3_xy(candidate->core.position));
                if (d < closest) {
                    target  = candidate;
                    closest = d;
                }
            }
            if (target) {
                for (int i = 0; i < n; ++i) {
                    W2_InterruptHarvest(rebels[i]);
                    /* the shared economy runs after the campaign program.
                     * These attackers have no depot and must not be sent
                     * to gather in place of their attack. */
                    rebels[i]->traits &= ~(MF_NOAUTOTARGET | MF_HARVESTER);
                }
                w2_ai_dispatch(map, owner, rebels, n, target);
                script->wait = sleep_cycles(12000, difficulty);
            }
        }
        return true;
    }
    w2_census_t totals = {0};
    if (!script->wait) {
        census(owner, units, count, &totals);
    }
    if (!program_step(&pud->programs, script, &totals, difficulty)) {
        fprintf(stderr, "warcraft-2: invalid AI instruction at offset %u for slot %d\n", script->pc, owner);
        script->pc = 0;
        return false;
    }
    if (ctx->features & AI_FEATURE_PRODUCTION) {
        w2_script_production(ctx, map, owner, units, count, think);
    }
    if (think && (ctx->features & AI_FEATURE_ECONOMY)) {
        w2_ai_repairs(owner, units, count);
    }
    if ((ctx->features & AI_FEATURE_ATTACK) && (leveltime - 1) % WAVE_PERIOD == 0) {
        int sent = send_waves(map, owner, units, count, script);
        if (sent) {
            ++ctx->teams[owner].stats.waves;
            ctx->teams[owner].stats.wave_units += sent;
            P_AiEmit(ctx, AI_EVENT_WAVE_LAUNCHED, owner, sent);
        }
    }
    return true;
}
