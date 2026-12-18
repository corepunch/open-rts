/* Level-owned mission lifecycle and deterministic subsystem order. */
#include "dark-colony.h"
#include "dc_local.h"
#include "info.h"
#include "gamestat.h"
#include <stdlib.h>
#include <string.h>

Mission *load_mission(const char *map_path) {
    if (!map_path) return NULL;
    Mission *mission = calloc(1, sizeof(*mission));
    if (!mission) return NULL;
    mission->script = DC_LoadScript(map_path);
    if (!mission->script) {
        destroy_mission(mission);
        return NULL;
    }
    return mission;
}

void update_mission(level_t *map, mobj_t *const *units, int *unit_count,
                    hudtext_t *hud, int dt_ms) {
    Mission *mission = map ? map->mission : NULL;
    if (!mission || !unit_count ||
        mission_get_state(mission) != MISSION_ACTIVE) return;
    DC_UpdateScript(mission->script, map, units, unit_count, hud, dt_ms);
}

MissionState mission_get_state(const void *ptr) {
    const Mission *mission = ptr;
    return mission ? DC_ScriptState(mission->script) : MISSION_ACTIVE;
}

/* A campaign script ends its own mission, also when a saved game restores
 * an ended one; a map without bail actions is left to elimination. */
unsigned G_LevelObjectives(mobj_t *const *units, int count) {
    (void)units; (void)count;
    const Mission *mission = level.mission;
    MissionState state = mission_get_state(mission);
    if (state != MISSION_ACTIVE) {
        G_EndLevel(state == MISSION_WON ? OUTCOME_VICTORY : OUTCOME_DEFEAT);
        return 0;
    }
    return mission && DC_ScriptDecidesOutcome(mission->script) ? 0 : ELIMINATE_ALL;
}

/* Units and structures; not vents, beacons, mines, projectiles or effects. */
bool G_UnitHoldsSide(const mobj_t *unit) {
    if (unit->capturable == 2) {
        return false;
    }
    switch (unit->type_id) {
    case MT_NAPALM: case MT_DISEASE: case MT_RESEARCH_SITE:
    case MT_NULL: case MT_VISION_SIGHT: case MT_DROPSHIP: case MT_BLOOD: case MT_VENT:
    case MT_BEACON: case MT_COMMS_DISH: case MT_PRODUCTION_RELEASE: case MT_CANNONBALL:
    case MT_PUS_BOMB: case MT_TOWER_ROCKET: case MT_XENO_BOLT: case MT_MINE_BLAST:
    case MT_HUMAN_MINE: case MT_ALIEN_MINE: case MT_ROCKET_SMOKE: case MT_SCOUT_BOMB:
        return false;
    default:
        return unit->type_id < NUMMOBJTYPES && unit->allegiance != ALLEGIANCE_NEUTRAL;
    }
}

void G_ShowOutcome(outcome_t outcome) { DC_ShowResult(outcome); }

void destroy_mission(void *ptr) {
    Mission *mission = ptr;
    if (!mission) return;
    DC_FreeScript(mission->script);
    free(mission);
}

static void repair(mobj_t *healer) {
    /* 0x412f74: expanding squares, X then Y, air before ground. MBULLET row 7. */
    static const uint16_t factors[] = {256,128,128,128,128,256,128,128,0,512};
    if (healer->ability_charge < 4 || healer->repair_wait || P_HasMoveOrder(healer)) return;
    ivec2_t origin = DC_OccupiedPosition(healer);
    for (int radius = 0; radius <= 7; ++radius)
        for (int x = origin.x - radius; x <= origin.x + radius; ++x)
            for (int y = origin.y - radius; y <= origin.y + radius; ++y)
                for (int layer = 0; layer < 2; ++layer) {
                    mobj_t *target = DC_Occupant((ivec2_t){x,y}, layer == 0, false);
                    if (!target || !target->info || target->owner != healer->owner ||
                        target->hp >= target->max_hp || target->info->armor_class >= 10) continue;
                    int amount = 36 * factors[target->info->armor_class] / 256;
                    if (amount > target->max_hp - target->hp) amount = target->max_hp - target->hp;
                    target->hp += amount;
                    healer->ability_charge = 0;
                    healer->repair_wait = 50; /* 0x4133ca, native ticks. */
                    return;
                }
}

void DC_TickIncome(void) {
    /* Team +0xbd4 is city slot 0 (Exo-Ctr / Mind-Hive), cleared when it dies
     * (0x41554a); the credit is added directly, without the AI+ multiplier. */
    bool base[8] = {false};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *actor = (mobj_t *)th;
        if (!actor->remove && actor->hp > 0 && actor->owner < 8 &&
            (actor->type_id == MT_EXCOPOD || actor->type_id == MT_ALIEN_MINDHIVE)) base[actor->owner] = true;
    }
    for (int owner = 0; owner < 8; ++owner) {
        if (base[owner]) {
            P_AddResource(&level, owner, 0, level.exo_income[owner]);
        }
    }
}

/* EXP.EXE 0x42014c. Native search order matters when the commander
 * reaches the recipient limit before exhausting the rectangle. */
static bool inspire(mobj_t *commander) {
    if (commander->ability_charge <= 32) {
        return false;
    }
    const int *row       = dc_gamestat_units[commander->native_type_id].values;
    int        remaining = row[26];
    ivec2_t    at        = DC_OccupiedPosition(commander);
    commander->ability_charge = 0;
    for (int r = 0; r <= 10; ++r) {
        for (int d = -20; d <= 20; ++d) {
            const ivec2_t cells[] = {{at.x - r, at.y + d}, {at.x + r, at.y + d}, {at.x + d, at.y - r}, {at.x + d, at.y + r}};
            for (int i = 0; i < 4; ++i) {
                if (!L_Contains(&level, cells[i].x, cells[i].y)) {
                    continue;
                }
                for (int layer = 0; layer < 2; ++layer) {
                    mobj_t *unit = DC_Occupant(cells[i], layer == 0, false);
                    if (!unit || unit->team != commander->team || unit->native_type_id >= GAMESTAT_UNIT_COUNT || unit->type_id == MT_DROPSHIP) {
                        continue;
                    }
                    const int *type = dc_gamestat_units[unit->native_type_id].values;
                    if (type[25] || type[GAMESTAT_UNIT_WEAPON0] < 0) {
                        continue;
                    }
                    unit->special.inspired = (P_DC_Random() & 15) + 20;
                    unit->special.factor   = (uint16_t)(row[25] * 256 / 100);
                    if (!--remaining) {
                        return true;
                    }
                }
            }
        }
    }
    return true;
}

bool        DC_UseAbility(mobj_t *unit) {
    if (unit->native_type_id >= 69 && unit->native_type_id <= 76) {
        return inspire(unit);
    }
    if (unit->type_id == MT_CYBORG || unit->type_id == MT_GORREM) {
        bool hidden = unit->native_type_id == 77 || unit->native_type_id == 78;
        P_ClearMove(unit);
        unit->attack.target  = NULL;
        unit->native_type_id = hidden ? unit->info->native_type_id : unit->type_id == MT_CYBORG ? 77 : 78;
        unit->traits         = (unit->traits & MF_SELECTED) | unit->info->traits;
        if (!hidden) {
            unit->traits = (unit->traits & ~(MF_ATTACK | MF_MOBILE)) | MF_CLOAKED;
        }
        return true;
    }
    return false;
}

static void bombard(mobj_t *unit) {
    if (unit->attack.cooldown_left_ms > 0) {
        return;
    }
    mobj_t point = {.hp = 1, .core.position = fixed3_from_fixed2(unit->special.ground, 0)};
    int gun = unit->special.bombard;
    const DcGamestatWeapon *secondary = NULL;
    if (gun > 1) {
        for (int i = 0; i < GAMESTAT_WEAPON_COUNT; ++i) {
            if (dc_gamestat_weapons[i].id == gun) {
                secondary = &dc_gamestat_weapons[i];
                break;
            }
        }
        if (!secondary || unit->ability_charge != 255) {
            unit->special.bombard = 0;
            return;
        }
    }
    if (secondary ? fixed2_distance_squared64(fixed3_xy(unit->core.position), unit->special.ground) > fixed_sq64(FIXED_FROM_INT(secondary->range)) : !P_InAttackRange(unit, &point)) {
        if (!P_HasMoveOrder(unit)) {
            P_MoveUnitTo(&level, unit, unit->special.ground);
        }
        return;
    }
    P_ClearMove(unit);
    fixed2_t delta = fixed2_sub(unit->special.ground, fixed3_xy(unit->core.position));
    unit->core.angle = angle_from_screen_vector_fixed(delta.x, -delta.y);
    if (secondary) {
        mobj_t *shot = P_SpawnMissile(unit, &point, MT_CANNONBALL);
        if (shot) {
            shot->special.bombard = (uint8_t)gun;
            shot->special.ground  = unit->special.ground;
            shot->missile.damage  = secondary->damage;
            unit->special.bombard = 0;
            unit->special.ground  = (fixed2_t){0};
            unit->ability_charge  = 0;
            S_ActorSound(unit, SE_ATTACK);
        }
        return;
    }
    const weapondef_t *weapon = &unit->info->attack;
    if (DC_FireMissiles(unit, &point, weapon->projectile_type)) {
        unit->attack.cooldown_left_ms = unit->type_id == MT_ATRIL && DC_WeaponLevel(unit) ? 150 * WORLD_CLOCK_MS : weapon->cooldown_ms;
        S_ActorSound(unit, SE_ATTACK);
    }
}

/* EXP.EXE guard_stuff / do_capturable, X then Y, air before ground */
static void capture(mobj_t *actor) {
    ivec2_t at = DC_OccupiedPosition(actor);
    for (int x = at.x - 2; x <= at.x + 2; ++x) {
        for (int y = at.y - 2; y <= at.y + 2; ++y) {
            for (int layer = 0; layer < 2; ++layer) {
                const mobj_t *unit = DC_Occupant((ivec2_t){x, y}, !layer, false);
                if (!unit || unit->capturable || unit->team >= 8 || unit->allegiance == ALLEGIANCE_NEUTRAL) {
                    continue;
                }
                if (actor->capturable == 1) {
                    if (unit->team) {
                        continue;
                    }
                    DC_AssignTeam(actor, 0);
                    actor->capturable = 0;
                    actor->traits     = actor->info->traits;
                } else {
                    int *money = &level.player_resources[unit->team][0];
                    *money = *money <= INT_MAX - actor->hp ? *money + actor->hp : INT_MAX;
                    P_RemoveMobj(actor);
                }
                return;
            }
        }
    }
}

/* EXP.EXE 0x41b0cc restarts the entire interval when the worker or
 * the research module leaves. The same site can hold several rewards. */
static void research(mobj_t *site) {
    dc_special_t *state = &site->special;
    if (!state->artifact_count || state->artifact_count > sizeof(state->artifacts)) {
        return;
    }
    ivec2_t cell   = DC_OccupiedPosition(site);
    mobj_t *worker = DC_Occupant(cell, false, false);
    if (!worker || (worker->native_type_id != 6 && worker->native_type_id != 14) || worker->team >= 8 || P_HasMoveOrder(worker) || !DC_PrerequisiteMet(worker->owner, DC_PlayerRace(worker->owner) ? 20 : 6)) {
        state->research_ticks = 0;
        return;
    }
    if (++state->research_ticks < 450) {
        return;
    }
    state->research_ticks = 0;
    if (DC_SpawnReinforcement(worker->team, cell.x, cell.y, state->artifacts[0])) {
        --state->artifact_count;
        memmove(state->artifacts, state->artifacts + 1, state->artifact_count);
    }
}

void        DC_TickSupport(int64_t clock) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (th->function != P_MobjThinker || actor->remove || actor->hp <= 0) {
            continue;
        }
        if (actor->type_id == MT_NAPALM || actor->type_id == MT_DISEASE) {
            DC_TickField(actor);
            continue;
        }
        if (actor->type_id == MT_RESEARCH_SITE) {
            research(actor);
            continue;
        }
        if (actor->capturable && !(clock & 3)) {
            capture(actor);
        }
        if (actor->remove || actor->type_id == MT_DROPSHIP) {
            continue;
        }
        if (actor->special.inspired && !--actor->special.inspired) {
            actor->special.factor = 0;
        }
        if (!(clock & 31) && actor->native_type_id < GAMESTAT_UNIT_COUNT && actor->ability_charge < 255) {
            int recharge = dc_gamestat_units[actor->native_type_id].values[24];
            int charge   = actor->ability_charge + recharge;
            actor->ability_charge = charge > 255 ? 255 : (uint8_t)charge;
        }
        if (actor->special.bombard && (actor->traits & MF_ATTACK) && !(actor->traits & MF_MISSILE)) {
            bombard(actor);
        }
        if (actor->type_id >= MT_VATO && actor->type_id != MT_HUMAN_COMMANDER && actor->type_id != MT_GRAY_COMMANDER && (actor->traits & MF_ATTACK)) {
            A_Look(actor);
        }
        if (actor->type_id != MT_MEDI_CRAFT && actor->type_id != MT_ZISP) {
            continue;
        }
        if (actor->repair_wait) {
            --actor->repair_wait;
        }
        repair(actor);
    }
}
