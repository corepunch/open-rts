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
    if (unit->capturable == DC_CAPTURE_CREDIT || unit->capturable == DC_CAPTURE_SPENT || DC_IsEffect(unit)) {
        return false;
    }
    switch (unit->type_id) {
    case MT_CITY_TOWER: case MT_PIMPTOWR: case MT_RESEARCH_SITE: case MT_NULL: case MT_VISION_SIGHT:
    case MT_DROPSHIP: case MT_VENT: case MT_BEACON: case MT_COMMS_DISH:
    case MT_HUMAN_MINE: case MT_ALIEN_MINE:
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

static void recharge(mobj_t *unit, int64_t phase) {
    if (!(phase % DC_CHARGE_PERIOD) && unit->native_type_id < GAMESTAT_UNIT_COUNT && unit->ability_charge < DC_MAX_CHARGE) {
        int amount = dc_gamestat_units[unit->native_type_id].values[DC_COLUMN_RECHARGE];
        unit->ability_charge = (uint8_t)SDL_min(unit->ability_charge + amount, DC_MAX_CHARGE);
    }
}

static void repair(mobj_t *healer)                {
    /* EXP 0x41be6e visits expanding squares in X, Y, air, ground order.
     * Rank each occupied cell once, preserving the first actor per layer. */
    if (healer->repair_wait) {
        --healer->repair_wait;
    }
    enum { RADIUS = 7, WIDTH = 2 * RADIUS + 1, MIN_CHARGE = 4, POWER = 36, RECOVERY = 50 };
    static const uint16_t factors[] = {256,128,128,128,128,256,128,128,0,512};
    if (healer->ability_charge < MIN_CHARGE || healer->repair_wait || P_HasMoveOrder(healer)) {
        return;
    }
    ivec2_t origin             = DC_OccupiedPosition(healer);
    uint8_t seen[WIDTH][WIDTH] = {0};
    int     best               = INT_MAX;
    mobj_t *target             = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || (unit->traits & (MF_NOBLOCKMAP | MF_MISSILE | MF_LANDMINE))) {
            continue;
        }
        ivec2_t delta = ivec2_sub(DC_OccupiedPosition(unit), origin);
        int     x     = delta.x + RADIUS;
        int     y     = delta.y + RADIUS;
        int     layer = !(unit->traits & MF_FLY);
        if ((unsigned)x >= WIDTH || (unsigned)y >= WIDTH || (seen[x][y] & (1u << layer))) {
            continue;
        }
        seen[x][y] |= 1u << layer;
        if (!unit->info || unit->owner != healer->owner || unit->hp >= unit->max_hp || G_ArmorClass(unit) >= GAMESTAT_MBULLET_COLS) {
            continue;
        }
        int radius = abs(delta.x) > abs(delta.y) ? abs(delta.x) : abs(delta.y);
        int rank   = ((radius * WIDTH + x) * WIDTH + y) * 2 + layer;
        if (rank < best) {
            target = unit;
            best   = rank;
        }
    }
    if (target) {
        int amount = POWER * factors[G_ArmorClass(target)] / 256;
        target->hp             += amount > target->max_hp - target->hp ? target->max_hp - target->hp : amount;
        healer->ability_charge  = 0;
        healer->repair_wait     = RECOVERY;
        DC_SetAnimation(healer, DC_ANIM_DEPLOY, DC_ANIM_ONCE);
        DC_HealEffect(target, healer->native_type_id);
        if (S_PositionVisible(&level, fixed3_xy(healer->core.position))) {
            S_ActorSound(healer, SE_DEPLOY);
        }
    }
}

/* EXP 0x420a00 scans the edges in this order. The first visible
 * deployed extractor has one slot for a siphon, even across alliances. */
static bool mining(const mobj_t *unit)            {
    return unit && !unit->remove && unit->hp > 0 && unit->team < DC_PLAYER_COUNT && (unit->traits & MF_HARVESTER) && unit->harvest.phase == HARVEST_PHASE_MINING && (unsigned)unit->harvest.target < (unsigned)level.resource_vent_count && level.resource_vents[unit->harvest.target].active;
}

// EXP stealing_check 0x41bdc7 starts deployment after the link fails.
// object_deploying 0x420c84 restores the original type at the last frame.
static void withdraw(mobj_t *unit)                {
    mobj_t *worker = P_MobjById(unit->special.link);
    if (worker && worker->special.link == unit->id) {
        worker->special.link = 0;
    }
    unit->special.link       = 0;
    unit->special.transition = 0;
    P_SetMobjState(unit, unit->type_id == MT_CYBORG ? S_SARG_SIPHON : S_PSYC_SIPHON);
}

static void tick_siphon(mobj_t *unit)             {
    mobj_t *worker = P_MobjById(unit->special.link);
    if (mining(worker) && worker->special.link == unit->id) {
        return;
    }
    if (!unit->special.transition) {
        withdraw(unit);
    }
    enum { FRAME_TURNS = 2 };
    int state = unit->type_id == MT_CYBORG ? S_SARG_SIPHON : S_PSYC_SIPHON;
    int frame = ++unit->special.transition / FRAME_TURNS;
    if (frame < P_StateFrames(&states[state])) {
        if (unit->core.state_id != state || unit->core.state_frame != frame) {
            P_SetMobjStateFrame(unit, state, frame);
        }
        return;
    }
    unit->special.transition = 0;
    unit->native_type_id     = unit->info->native_type_id;
    unit->traits             = unit->info->traits | (unit->traits & MF_SELECTED);
    P_SetMobjState(unit, mobjinfo[unit->type_id].spawnstate);
}

static bool siphon(mobj_t *unit)                  {
    if (unit->special.link) {
        withdraw(unit);
        return true;
    }
    if (DC_IsSiphon(unit)) {
        return false;
    }
    enum { RADIUS = 11, SPAN = 2 * RADIUS };
    ivec2_t origin = DC_OccupiedPosition(unit);
    mobj_t *worker = NULL;
    int     best   = INT_MAX;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *other = (mobj_t *)th;
        if (th->function != P_MobjThinker || other->team == unit->team || !mining(other) || !P_VisibleTo(unit, other)) {
            continue;
        }
        ivec2_t offset = ivec2_sub(DC_OccupiedPosition(other), origin);
        for (int axis = 0; axis < 2; ++axis) {
            int side = axis ? offset.y : offset.x;
            int edge = axis ? offset.x : offset.y;
            if (abs(side) > RADIUS || abs(edge) > SPAN) {
                continue;
            }
            int rank = (abs(side) * (2 * SPAN + 1) + edge + SPAN) * 4 + 2 * axis + (side > 0);
            if (rank < best) {
                best   = rank;
                worker = other;
            }
        }
    }
    if (!worker || (worker->special.link && P_MobjById(worker->special.link))) {
        return false;
    }
    P_ClearMove(unit);
    bool human = unit->type_id == MT_CYBORG;
    unit->waypoints      = (waypoints_t){0};
    unit->attack.target  = NULL;
    unit->native_type_id = human ? DC_TYPE_SARGE_SIPHON : DC_TYPE_GORREM_SIPHON;
    unit->special.link   = worker->id;
    worker->special.link = unit->id;
    unit->traits        &= ~(MF_ATTACK | MF_MOBILE);
    P_SetMobjState(unit, human ? S_SARG_SIPHON : S_PSYC_SIPHON);
    return true;
}

/* base credits follow the global clock (+0x94c). Venting and aircraft
 * attrition follow the current day or night (+0x530), including tick zero. */
void        DC_TickIncome(int64_t clock) {
    bool exo                   = !(clock % DC_EXO_PERIOD);
    bool venting               = !((level.daylight.duration ? level.daylight.tics : clock) % DC_EFFECT_PERIOD);
    bool base[DC_PLAYER_COUNT] = {false};
    if (!exo && !venting) {
        return;
    }
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *actor = (mobj_t *)th;
        if (th->function && !actor->remove && actor->hp > 0 && actor->owner < DC_PLAYER_COUNT && (actor->type_id == MT_EXCOPOD || actor->type_id == MT_ALIEN_MINDHIVE)) {
            base[actor->owner] = true;
        }
    }
    for (int owner = 0; owner < DC_PLAYER_COUNT; ++owner) {
        if (exo && base[owner]) {
            P_AddResource(&level, owner, 0, level.exo_income[owner]);
        }
    }
    if (!venting) {
        return;
    }
    bool skirmish = netgame || DC_LevelSkirmish(&level);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *worker = (mobj_t *)th;
        if (th->function != P_MobjThinker || worker->remove || worker->hp <= 0) {
            continue;
        }
        /* EXP do_unit 0x422b7b and DC 0x418477. Losing the center
         * drains aircraft directly, without giving an enemy kill. */
        if (skirmish && worker->team < DC_PLAYER_COUNT && !base[worker->team] && (worker->traits & (MF_FLY | MF_MOBILE | MF_MISSILE)) == (MF_FLY | MF_MOBILE)) {
            if (worker->hp <= DC_AIRCRAFT_DECAY) {
                worker->hp = 0;
                P_RemoveMobj(worker);
            } else {
                worker->hp -= DC_AIRCRAFT_DECAY;
            }
            continue;
        }
        if (!mining(worker)) {
            continue;
        }
        resourcevent_t *vent = &level.resource_vents[worker->harvest.target];
        if (vent->rate <= 0 || vent->amount <= 0 || (vent->occupant && vent->occupant != worker->id)) {
            continue;
        }
        int      take  = P_ScaleIncome(&level, worker->team, vent->rate);
        int      share = take;
        mobj_t  *thief = worker->special.link ? P_MobjById(worker->special.link) : NULL;
        if (thief && !thief->remove && thief->hp > 0 && thief->team < DC_PLAYER_COUNT && thief->special.link == worker->id && (thief->native_type_id == DC_TYPE_SARGE_SIPHON || thief->native_type_id == DC_TYPE_GORREM_SIPHON)) {
            share /= 2;
            if (base[thief->team]) {
                P_AddResource(&level, thief->team, 0, share);
            }
        } else {
            worker->special.link = 0;
        }
        if (base[worker->team]) {
            P_AddResource(&level, worker->team, 0, share);
        }
        vent->amount = vent->amount > take ? vent->amount - take : 0;
        if (!vent->amount) {
            G_GameMining(&level, worker, vent);
        }
    }
}

/* EXP.EXE 0x42014c. Native search order matters when the commander
 * reaches the recipient limit before exhausting the rectangle. */
static bool inspire(mobj_t *commander) {
    if (commander->ability_charge <= DC_INSPIRATION_COST) {
        return false;
    }
    const int *row       = dc_gamestat_units[commander->native_type_id].values;
    int        remaining = row[DC_COLUMN_RECIPIENTS];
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
                    if (type[DC_COLUMN_INSPIRATION] || type[GAMESTAT_UNIT_WEAPON0] < 0) {
                        continue;
                    }
                    unit->special.inspired = (P_DC_Random() & 15) + 20;
                    unit->special.factor   = (uint16_t)(row[DC_COLUMN_INSPIRATION] * 256 / 100);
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
    if (unit->native_type_id >= DC_TYPE_LENS && unit->native_type_id <= DC_TYPE_TEKTARA) {
        return DC_StartArtifact(unit);
    }
    if (unit->native_type_id >= DC_TYPE_HUMAN_COMMANDER && unit->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX) {
        return inspire(unit);
    }
    if (unit->type_id == MT_CYBORG || unit->type_id == MT_GORREM) {
        return siphon(unit);
    }
    return false;
}

static void bombard(mobj_t *unit)  {
    bool artillery = unit->special.bombard == DC_BOMBARD_GROUND;
    if (artillery && unit->special.guard_checks) {
        unit->special.guard_checks = 0;
        unit->special.guard_wait   = 0;
    }
    if (unit->attack.cooldown_left_ms > 0 || (artillery && (unit->special.guard_wait || unit->special.remaining))) {
        return;
    }
    mobj_t                  point     = {.hp = 1, .core.position = fixed3_from_fixed2(unit->special.ground, 0)};
    int                     gun       = unit->special.bombard;
    const weapondef_t      *weapon    = &unit->info->attack;
    const DcGamestatWeapon *secondary = NULL;
    if (!artillery) {
        for (int i = 0; i < GAMESTAT_WEAPON_COUNT; ++i) {
            if (dc_gamestat_weapons[i].id == gun) {
                secondary = &dc_gamestat_weapons[i];
                break;
            }
        }
        if (!secondary || unit->ability_charge != DC_MAX_CHARGE) {
            unit->special.bombard = 0;
            return;
        }
    }
    // start_second_attack and move_many_squares mode four compare
    // squared 8.8 distances at cell boundaries, before aiming.
    fixed_t range = secondary ? FIXED_FROM_INT(secondary->range) : weapon->range + DC_RangeBonus(unit, weapon);
    if (fixed2_distance_squared64(fixed3_xy(unit->core.position), unit->special.ground) > fixed_sq64(range)) {
        if (!P_HasMoveOrder(unit)) {
            P_MoveUnitTo(&level, unit, unit->special.ground);
        }
        return;
    }
    P_ClearMove(unit);
    fixed2_t delta = fixed2_sub(unit->special.ground, fixed3_xy(unit->core.position));
    if (artillery) {
        uint8_t heading = DC_Heading(delta.x / DC_NATIVE_SCALE, delta.y / DC_NATIVE_SCALE);
        if (!DC_Pivot(unit, heading, DC_TurnSpeed(unit->native_type_id))) {
            return;
        }
    }
    if (secondary) {
        unit->core.angle = angle_from_screen_vector_fixed(delta.x, -delta.y);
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
    if (DC_FireMissiles(unit, &point, weapon->projectile_type)) {
        unit->attack.cooldown_left_ms = G_WeaponCooldown(unit, weapon, weapon->cooldown_ms);
        unit->special.guard_wait      = unit->attack.cooldown_left_ms / WORLD_CLOCK_MS + 2;
        S_ActorSound(unit, SE_ATTACK);
    }
}

// EXP do_capturable 0x41c466 scans X, then Y, ground before air.
static void capture(mobj_t *actor) {
    ivec2_t at = DC_OccupiedPosition(actor);
    for (int x = at.x - 2; x <= at.x + 2; ++x) {
        for (int y = at.y - 2; y <= at.y + 2; ++y) {
            for (int layer = 0; layer < 2; ++layer) {
                const mobj_t *unit = DC_Occupant((ivec2_t){x, y}, layer != 0, false);
                if (!unit || unit->capturable || unit->team >= DC_PLAYER_COUNT || unit->allegiance == ALLEGIANCE_NEUTRAL) {
                    continue;
                }
                if (actor->capturable == DC_CAPTURE_UNIT) {
                    if (unit->team) {
                        continue;
                    }
                    DC_AssignTeam(actor, 0);
                    actor->capturable = DC_CAPTURE_NONE;
                    actor->traits     = actor->info->traits;
                } else {
                    int *money = &level.player_resources[unit->team][0];
                    *money = *money <= INT_MAX - actor->hp ? *money + actor->hp : INT_MAX;
                    // start_rotting removes occupancy immediately. The original
                    // slot stays reserved until rot counts 150 more turns.
                    actor->capturable         = DC_CAPTURE_SPENT;
                    actor->traits             = MF_RENDERABLE | MF_NOBLOCKMAP;
                    actor->special.transition = 0;
                }
                DC_PlayExtra(DC_XTR_CAPTURE);
                return;
            }
        }
    }
}

/* EXP.EXE 0x41b0cc restarts the entire interval when the worker or
 * the research module leaves. The same site can hold several rewards. */
static void research(mobj_t *site) {
    dc_special_t *state = &site->special;
    if (state->artifact_count > sizeof(state->artifacts)) {
        return;
    }
    ivec2_t cell   = DC_OccupiedPosition(site);
    mobj_t *worker = DC_Occupant(cell, false, false);
    if (!worker || (worker->native_type_id != DC_TYPE_EXPLOITER && worker->native_type_id != DC_TYPE_BROZAAR) || worker->team >= DC_PLAYER_COUNT || P_HasMoveOrder(worker) || !DC_PrerequisiteMet(worker->owner, DC_PlayerRace(worker->owner) ? DC_DEPEND_NEUR_HIVE : DC_DEPEND_RESEARCH)) {
        if (worker && worker->anim.sequence == DC_ANIM_FUNK && (worker->traits & MF_HARVESTER)) {
            DC_SetAnimation(worker, DC_ANIM_STAND, DC_ANIM_LOOP);
        }
        state->research_ticks = 0;
        return;
    }
    DC_SetAnimation(worker, DC_ANIM_FUNK, DC_ANIM_LOOP);
    if (++state->research_ticks < DC_RESEARCH_TICKS) {
        return;
    }
    state->research_ticks = 0;
    // research_get reports an exhausted site on the next completed interval.
    if (!state->artifact_count) {
        DC_SetAnimation(worker, DC_ANIM_STAND, DC_ANIM_LOOP);
        P_RemoveMobj(site);
    } else if (DC_SpawnReinforcement(worker->team, cell.x, cell.y, state->artifacts[0])) {
        DC_PlayExtra(DC_XTR_REWARD);
        --state->artifact_count;
        memmove(state->artifacts, state->artifacts + 1, state->artifact_count);
    }
}

static bool    sentry(const mobj_t *unit)                                              {
    return level.native_data && unit->info && unit->info->attack.projectile_type;
}

bool           DC_CanLook(const mobj_t *unit)                                          {
    return !DC_IsSiphon(unit) && !sentry(unit) && (unit->type_id == MT_DROPSHIP || (!unit->special.bombard && (!unit->special.remaining || !P_HasMoveOrder(unit))));
}

fixed_t        DC_RangeBonus(const mobj_t *unit, const weapondef_t *weapon)            {
    (void)weapon;
    return unit->type_id == MT_THUNDERBOLT || unit->type_id == MT_ATRIL ? 2 * FIXED_ONE * DC_WeaponLevel(unit) : 0;
}

// EXP Acquire_Target_Range walks rings of floor(sqrt(dx*dx+dy*dy)).
// The target reserves the next cell before its sprite crosses the edge.
bool           DC_WithinRange(const mobj_t *unit, const mobj_t *target, fixed_t range) {
    ivec2_t origin = fixed2_cell(fixed3_xy(unit->core.position));
    irect_t bounds = DC_OccupiedBounds(target);
    if (!bounds.w) {
        ivec2_t at = DC_OccupiedPosition(target);
        bounds     = (irect_t){at.x, at.y, 1, 1};
    }
    int dx    = SDL_clamp(origin.x, bounds.x, bounds.x + bounds.w - 1) - origin.x;
    int dy    = SDL_clamp(origin.y, bounds.y, bounds.y + bounds.h - 1) - origin.y;
    int limit = fixed_floor_int(range) + 1;
    int d2    = dx * dx + dy * dy;
    // EXP 0x4491ba ends with just the four axial cells at radius 16.
    return d2 <= DC_TARGET_RADIUS * DC_TARGET_RADIUS && d2 < limit * limit;
}

// EXP guard_stuff 0x41d21a probes farther only after a weapon-range
// miss. Human aircraft keep their position. AI guards can approach.
static mobj_t *approach_target(mobj_t *unit)                                           {
    enum { GUARD_RADIUS = 4, ALERT_RADIUS = 9 };
    bool ai    = DC_SeatAI(&level, unit->owner) != DC_AI_OFF;
    bool alert = unit->hp < unit->special.guard_hp;
    if (alert) {
        unit->special.guard_checks = 0;
    }
    unit->special.guard_hp = (uint16_t)unit->hp;
    if (!(unit->traits & MF_MOBILE) || (!ai && (unit->traits & MF_FLY))) {
        return NULL;
    }
    return DC_Acquire(unit, ai ? DC_TARGET_RADIUS : alert ? ALERT_RADIUS : GUARD_RADIUS);
}

// EXP guard_stuff 0x41d2df and object_asleep 0x419ddc. The direction
// lottery runs on a guard check, even for weapons on a fixed mount.
static void    idle_guard(mobj_t *unit)                                                {
    enum { SHORT_CHECKS = 3, UNARMED_SLEEP = 7, SHORT_SLEEP = 15, LONG_SLEEP = 45 };
    dc_special_t *s = &unit->special;
    if (!level.native_data || DC_IsSiphon(unit) || unit->native_type_id >= DC_TYPE_COUNCIL_COUNT || unit->capturable || (unit->traits & MF_MISSILE)) {
        return;
    }
    if (unit->native_type_id != DC_TYPE_HYYK && s->guard_order == DC_GUARD_ARRIVING) {
        s->guard_order = DC_GUARD_IDLE;
    }
    // a mobile tower has no weapon yet. EXP guard_stuff 0x41d0e0
    // sleeps for seven turns before checking for another exit push.
    if (!(unit->traits & MF_ATTACK)) {
        if (s->push && !s->guard_wait && (unit->traits & MF_MOBILE) && DC_Yield(unit, false)) {
            return;
        }
        if (unit->type_id == MT_TURRET_CARRIER || unit->type_id == MT_XENOWORT) {
            if (P_HasMoveOrder(unit)) {
                s->guard_wait = 0;
            } else if (s->guard_wait && s->guard_hp == unit->hp) {
                --s->guard_wait;
            } else {
                s->guard_hp   = (uint16_t)unit->hp;
                s->guard_wait = UNARMED_SLEEP + 1;
            }
        }
        return;
    }
    bool guard  = sentry(unit);
    bool moving = P_HasMoveOrder(unit);
    if (moving && s->guard_order == DC_GUARD_YIELD) {
        return;
    }
    if (guard && s->guard_wait && !s->guard_checks) {
        return;
    }
    if ((!guard && unit->attack.target) || moving || unit->waypoints.count || s->bombard) {
        s->guard_wait   = 0;
        s->guard_checks = 0;
        if (!moving) {
            s->turning = 0;
        }
        if (!guard || !moving || unit->move_only || s->remaining || s->turning || s->bombard) {
            return;
        }
        // move_many_squares 0x41e070 pops an exhausted route before
        // checking for targets. A blocked unit sleeps until pop or hit.
        const navpath_t *path      = &unit->movement.path;
        bool             on_goal   = ivec2_equal(DC_OccupiedPosition(unit), fixed2_cell(unit->movement.goal));
        bool             exhausted = path->current >= path->count && fixed2_equal(path->goal, unit->movement.goal);
        if (on_goal || exhausted || (unit->movement.stuck_tics && s->guard_hp == unit->hp)) {
            return;
        }
        // the route is active while its first shot is still pending
        DC_TakeGoal(unit, unit->movement.goal);
    }
    // EXP object_asleep 0x419ddc compares the saved HP before
    // counting down. A hit wakes the guard on the next world turn.
    if (guard && s->guard_checks && s->guard_hp != unit->hp) {
        s->guard_wait = 0;
    }
    if (s->guard_wait) {
        --s->guard_wait;
        return;
    }
    int turn = DC_TurnSpeed(unit->native_type_id);
    if (s->turning) {
        s->turning = !DC_Pivot(unit, s->guard_facing, turn);
        if (s->turning) {
            return;
        }
    }
    // EXP Lock_And_Fire 0x41aa8d starts aiming only after a guard
    // rotation has finished. Reload sleeps for the weapon period plus pop.
    if (guard) {
        if (s->guard_order != DC_GUARD_ORDERED || !unit->attack.target || unit->attack.target->remove || unit->attack.target->hp <= 0) {
            unit->attack.target = NULL;
            if (s->guard_order == DC_GUARD_ORDERED) {
                s->guard_order = DC_GUARD_IDLE;
            }
        }
        int     radius = fixed_floor_int(unit->info->attack.range + DC_RangeBonus(unit, &unit->info->attack));
        mobj_t *target = s->guard_order == DC_GUARD_ORDERED ? P_AttackTarget(unit) : DC_Acquire(unit, radius);
        if (target && s->guard_order == DC_GUARD_APPROACH) {
            // mode two pops into guard on contact. A pending push
            // can now reserve a sidestep before lock and fire.
            P_ClearMove(unit);
            unit->movement.order_id = 0;
            moving                  = false;
        }
        if (!moving && s->push && DC_Yield(unit, target != NULL)) {
            return;
        }
        if (moving && !target) {
            return;
        }
        unit->attack.target = target;
        if (target) {
            if (target->team < DC_PLAYER_COUNT) {
                s->spotted_by  = target->team;
                s->spotted_for = DC_Exposure(unit->native_type_id);
            }
            fixed3_t delta = fixed3_sub(target->core.position, unit->core.position);
            uint8_t  angle = DC_Heading(delta.x / DC_NATIVE_SCALE, delta.y / DC_NATIVE_SCALE);
            s->guard_checks = 0;
            if (DC_Pivot(unit, angle, turn) && !unit->attack.cooldown_left_ms) {
                int state = mobjinfo[unit->type_id].missilestate;
                if (state != S_NULL) {
                    P_SetMobjState(unit, state);
                }
                if (state == S_NULL || !states[state].action) {
                    P_Attack(unit);
                }
                s->guard_wait = unit->attack.cooldown_left_ms / WORLD_CLOCK_MS + 2;
                if (s->guard_order != DC_GUARD_ORDERED) {
                    unit->attack.target = NULL;
                }
            }
            return;
        }
        // guard_stuff changes to STAND only after a weapon-range
        // miss. During a pivot the MOVE strip continues until lock.
        DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
        target = approach_target(unit);
        if (target && P_MoveUnitTo(&level, unit, fixed3_xy(target->core.position))) {
            DC_TakeGoal(unit, unit->movement.goal);
            unit->move_only = false;
            s->guard_order  = DC_GUARD_APPROACH;
            s->guard_wait   = 1;
            s->guard_checks = 0;
            return;
        }
    }
    if (!(P_DC_Random() & 15) && DC_CanIdleTurn(unit->native_type_id) && turn) {
        s->guard_facing = (uint8_t)P_DC_Random();
        s->turning      = 1;
    }
    s->guard_wait = (s->guard_checks < SHORT_CHECKS ? SHORT_SLEEP : LONG_SLEEP) + 1;
    if (s->guard_checks < SHORT_CHECKS) {
        ++s->guard_checks;
    }
}

// advance guards in slot order alongside movers. New passengers
// entering after the thinker pass take their first turn in support.
void           DC_TickGuard(mobj_t *unit)                                              {
    int64_t before = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t clock  = ((int64_t)leveltime + 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    if (clock == before && unit->attack.target && sentry(unit) && unit->special.guard_order != DC_GUARD_ORDERED) {
        // a transient aim is re-evaluated by the next guard pass.
        // suppress a pursuit between scans if the victim just moved.
        unit->attack.target = NULL;
    }
    if (clock != before && unit->type_id != MT_DROPSHIP) {
        if (unit->native_type_id != DC_TYPE_FIELD && (unit->special.blood_wait || unit->special.blood_pending)) {
            DC_TickBlood(unit);
        }
        if (DC_ArmingArtifact(unit)) {
            if (unit->anim.sequence == DC_ANIM_DEPLOY && unit->anim.mode == DC_ANIM_OFF) {
                P_SetMobjState(unit, S_ARTIFACT_RELEASE);
            }
            return;
        }
        if (DC_IsDeploying(unit)) {
            if (unit->anim.sequence == DC_ANIM_DEPLOY && unit->anim.mode == DC_ANIM_OFF) {
                A_Deploy(unit);
                DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
                unit->special.guard_wait   = 0;
                unit->special.guard_checks = 0;
            }
            return;
        }
        if (unit->special.slot) {
            if (unit->special.bombard == DC_BOMBARD_GROUND && (unit->traits & MF_ATTACK)) {
                bombard(unit);
                return;
            }
            idle_guard(unit);
            if (unit->type_id == MT_MEDI_CRAFT || unit->type_id == MT_ZISP) {
                recharge(unit, level.daylight.duration ? level.daylight.tics : clock);
                repair(unit);
            }
        }
    }
}

// EXP 0x4251f4 initializes heading before the new slot gets its guard turn.
void           G_UnitProduced(mobj_t *unit, const mobj_t *producer)                    {
    if (!producer || !(unit->traits & MF_MOBILE) || unit->native_type_id >= GAMESTAT_UNIT_COUNT) {
        return;
    }
    unit->core.angle = (angle_t)dc_gamestat_units[unit->native_type_id].values[DC_COLUMN_HEADING] << 24;
    if (level.native_data && unit->type_id != MT_TROOPER) {
        return;
    }
    // a release animation can end between world turns. Leave that
    // unit's first guard roll in slot order with the upcoming scan.
    int64_t before = ((int64_t)leveltime - 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t clock  = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    if (clock == before) {
        return;
    }
    DC_AdvanceAnimation(unit);
    DC_ShowAnimation(unit);
    idle_guard(unit);
    // a newly released unit runs after the movement pass. Its
    // pursuit can take the first step on the very next turn.
    if (unit->special.guard_order == DC_GUARD_APPROACH) {
        unit->special.guard_wait = 0;
    }
}

// EXP 0x41b4ab samples the ground layer including a reserved approach.
// A replacement inherits the elapsed time until the site is empty.
static void    dock_worker(mobj_t *actor, bool first)                                  {
    int index = actor->resource_vent_index;
    if ((unsigned)index >= (unsigned)level.resource_vent_count) {
        return;
    }
    const resourcevent_t *vent   = &level.resource_vents[index];
    mobj_t               *worker = DC_Occupant(vent->cell, false, false);
    if (!worker || !(worker->traits & MF_HARVESTER) || worker->capturable || !P_VentYields(vent)) {
        actor->special.dock_ticks = 0;
        return;
    }
    if (worker->harvest.phase == HARVEST_PHASE_RETRACTING) {
        actor->special.dock_ticks = 0;
        return;
    }
    if (worker->harvest.phase == HARVEST_PHASE_NONE && (!P_HasMoveOrder(worker) || ivec2_equal(fixed2_cell(worker->movement.goal), vent->cell)) && worker->waypoints.count <= 1) {
        worker->harvest.target        = index;
        worker->harvest.resource_type = vent->resource_type;
        worker->harvest.phase         = HARVEST_PHASE_TO_MINE;
        worker->waypoints             = (waypoints_t){0};
    }
    if (worker->harvest.target != index) {
        actor->special.dock_ticks = 0;
        return;
    }
    // A worker allocated after the deposit reserves its last step
    // after that deposit has already checked its ground slot this turn.
    if (!actor->special.dock_ticks && worker->special.slot > actor->special.slot && !worker->harvest.timer_ms && worker->harvest.phase == HARVEST_PHASE_TO_MINE && P_HasMoveOrder(worker)) {
        worker->harvest.timer_ms = DC_ATTACH_TICKS * WORLD_CLOCK_MS;
        return;
    }
    // vent_check starts at -1. Only a vacant turn arms the 50-turn delay.
    if (first && ivec2_equal(fixed2_cell(fixed3_xy(worker->core.position)), vent->cell)) {
        actor->special.dock_ticks = DC_ATTACH_TICKS;
    } else if (actor->special.dock_ticks < DC_ATTACH_TICKS) {
        ++actor->special.dock_ticks;
    }
    if (worker->harvest.phase != HARVEST_PHASE_MINING) {
        worker->harvest.timer_ms = (DC_ATTACH_TICKS - actor->special.dock_ticks) * WORLD_CLOCK_MS;
    }
    if (actor->special.dock_ticks == DC_ATTACH_TICKS && worker->native_type_id == worker->info->native_type_id) {
        // vent_check 0x41b4ab pushes object_venting and returns one.
        // only a worker later in the slot scan can run it this turn
        if (worker->special.slot > actor->special.slot && worker->harvest.phase == HARVEST_PHASE_TURNING) {
            worker->movement.turn_timer_ms = 0;
            worker->harvest.base           = NULL;
            worker->harvest.phase          = HARVEST_PHASE_MINING;
            P_SetMobjState(worker, worker->info->harvest.state_id);
        }
        // vent_check uses the mobile DPY row before converting 6/14 to 47/48
        if (worker->owner == consoleplayer && S_PositionVisible(&level, fixed3_xy(worker->core.position))) {
            S_ActorSound(worker, SE_DEPLOY);
        }
        worker->native_type_id = worker->type_id == MT_SLUG ? DC_TYPE_BROZAAR_DEPLOYED : DC_TYPE_EXPLOITER_DEPLOYED;
        actor->core.angle      = worker->core.angle;
        A_DC_Vent(actor);
        DC_SetAnimation(worker, DC_ANIM_DEPLOY, DC_ANIM_ONCE);
        if (worker->special.slot > actor->special.slot) {
            DC_AdvanceAnimation(worker);
        }
    }
}

static void    release_extractor(mobj_t *unit)                                         {
    int      index = unit->harvest.target;
    fixed2_t goal  = unit->movement.goal;
    bool     move  = !unit->movement.order_arrived;
    unit->harvest.target = -1;
    unit->harvest.phase  = HARVEST_PHASE_NONE;
    unit->native_type_id = unit->info->native_type_id;
    unit->traits        |= MF_MOBILE;
    P_SetMobjState(unit, mobjinfo[unit->type_id].spawnstate);
    DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
    if ((unsigned)index < (unsigned)level.resource_vent_count) {
        resourcevent_t *vent = &level.resource_vents[index];
        if (vent->occupant == unit->id) {
            vent->occupant = 0;
        }
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *site = (mobj_t *)th;
            if (th->function == P_MobjThinker && !site->remove && site->type_id == MT_VENT && site->resource_vent_index == index) {
                site->special.dock_ticks = 0;
                A_DC_Vent(site);
                break;
            }
        }
    }
    if (move && !P_HarvestUnitTo(&level, unit, goal)) {
        P_MoveUnitTo(&level, unit, goal);
    }
}

void           DC_TickSupport(int64_t clock)                                           {
    int64_t phase = level.daylight.duration ? level.daylight.tics : clock;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (th->function != P_MobjThinker || actor->remove || (actor->hp <= 0 && actor->type_id != MT_VENT)) {
            continue;
        }
        if (actor->harvest.phase == HARVEST_PHASE_RETRACTING) {
            if (actor->anim.mode != DC_ANIM_ONCE || !level.animations) {
                release_extractor(actor);
            }
            continue;
        }
        if (actor->type_id == MT_DROPSHIP) {
            if (!level.native_data) {
                fixed3_t before = actor->core.position;
                DC_TickDropship(actor);
                actor->core.momentum = fixed3_sub(actor->core.position, before);
            }
            continue;
        }
        if (actor->type_id == MT_NAPALM || actor->type_id == MT_DISEASE) {
            DC_TickField(actor);
            continue;
        }
        if (DC_IsSiphon(actor)) {
            tick_siphon(actor);
            continue;
        }
        if (actor->type_id == MT_VENT) {
            dock_worker(actor, clock == 1);
            continue;
        }
        if (actor->type_id == MT_RESEARCH_SITE) {
            research(actor);
            continue;
        }
        if (actor->special.distance || actor->core.state_id == S_MAKT_LOWER || actor->core.state_id == S_HYYK_BOUNCE) {
            fixed3_t before = actor->core.position;
            DC_TickArtifact(actor);
            actor->core.momentum = fixed3_sub(actor->core.position, before);
            continue;
        }
        if (actor->capturable == DC_CAPTURE_SPENT) {
            if (!actor->special.transition) {
                // EXP rot 0x41f11e selects the death sequence on the next turn
                (void)P_DC_Random();
                bool fuel = actor->type_id == MT_FUEL || actor->type_id == MT_FUEL_500 || actor->type_id == MT_FUEL_DEPOT;
                P_SetMobjState(actor, fuel ? S_FUEL_SPENT : S_FILL_SPENT);
            }
            if (++actor->special.transition >= DC_ROT_TURNS) {
                P_RemoveMobj(actor);
            } else if (actor->core.state_id == S_STORE_EMPTY) {
                P_MobjSetHidden(actor, true);
            }
            continue;
        }
        if (actor->capturable && !(phase % DC_CAPTURE_PERIOD)) {
            capture(actor);
        }
        if (actor->remove) {
            continue;
        }
        if (!(phase % DC_EFFECT_PERIOD) && actor->special.confused && !--actor->special.confused && actor->attack.target && P_IsAlly(actor, actor->attack.target)) {
            actor->attack.target = NULL;
            P_ClearMove(actor);
        }
        if (!(phase % DC_EFFECT_PERIOD) && actor->special.inspired && !--actor->special.inspired) {
            actor->special.factor = 0;
        }
        bool healer = actor->type_id == MT_MEDI_CRAFT || actor->type_id == MT_ZISP;
        if (!actor->special.slot || !healer) {
            recharge(actor, phase);
        }
        if (actor->special.bombard && (!actor->special.slot || actor->special.bombard != DC_BOMBARD_GROUND) && (actor->traits & MF_ATTACK) && !(actor->traits & MF_MISSILE)) {
            bombard(actor);
        }
        /* EXP guard_stuff 0x41ce8f runs independently of the art loop.
         * A stationary Reaper has no frame callback to acquire its next shot. */
        bool guard = (actor->traits & (MF_ATTACK | MF_MOBILE)) == (MF_ATTACK | MF_MOBILE) && actor->core.tics < 0 && !P_HasMoveOrder(actor);
        bool extra = actor->type_id >= MT_VATO && actor->type_id != MT_HUMAN_COMMANDER && actor->type_id != MT_GRAY_COMMANDER;
        if ((guard || extra) && (actor->traits & MF_ATTACK)) {
            A_Look(actor);
        }
        if (!actor->special.slot) {
            idle_guard(actor);
        }
        // the reload pop consumes its own turn, even if the target has
        // already died and an AI destination is waiting behind it.
        if (actor->special.guard_wait && !actor->special.guard_checks && sentry(actor)) {
            --actor->special.guard_wait;
        }
        if (!actor->special.slot && healer) {
            repair(actor);
        }
    }
}
