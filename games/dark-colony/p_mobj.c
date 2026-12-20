#include "dark-colony.h"
#include "dc_local.h"
#include "engine.h"
#include "info.h"
#include "gamestat.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

ivec2_t DC_OccupiedPosition(const mobj_t *unit)                            {
    if (unit->type_id != MT_DROPSHIP && unit->special.remaining && unit->special.remaining != DC_LOCAL_DETOUR && P_HasMoveOrder(unit)) {
        return (ivec2_t){unit->special.cell_x, unit->special.cell_y};
    }
    return fixed2_cell(fixed3_xy(unit->core.position));
}

irect_t DC_OccupiedBounds(const mobj_t *unit)                             {
    ivec2_t at = DC_OccupiedPosition(unit);
    // EXP Sync_Building 0x45f90d uses four cells per module. Slot 5 owns no cells.
    if (unit->type_id == MT_CITY_TOWER || unit->type_id == MT_PIMPTOWR) {
        return (irect_t){0};
    }
    if (unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE) {
        int top = at.y - ((unit->type_id == MT_BRRKPOD || unit->type_id == MT_ALIEN_WARHIVE) ? 2 : 0);
        return (irect_t){at.x - 1, top, 2, 2};
    }
    return (irect_t){at.x, at.y, 1, 1};
}

mobj_t *DC_Occupant(ivec2_t cell, bool airborne, bool buried)              {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || (unit->traits & (MF_NOBLOCKMAP | MF_MISSILE)) || !!(unit->traits & MF_FLY) != airborne || !!(unit->traits & MF_LANDMINE) != buried) {
            continue;
        }
        if (irect_contains(DC_OccupiedBounds(unit), cell)) {
            return unit;
        }
    }
    return NULL;
}

// EXP find_clear_spot 0x4259de expands a square in X, Y order on the requested layer.
bool    DC_FindClearSpot(ivec2_t origin, bool airborne, ivec2_t *out)      {
    int limit = level.width > level.height ? level.width : level.height;
    for (int r = 0; r < limit; ++r) {
        for (int x = origin.x - r; x <= origin.x + r; ++x) {
            for (int y = origin.y - r; y <= origin.y + r; ++y) {
                ivec2_t cell = {x, y};
                if (abs(x - origin.x) != r && abs(y - origin.y) != r) {
                    continue;
                }
                if (L_Contains(&level, x, y) && (airborne || L_IsWalkable(&level, x, y)) && !DC_Occupant(cell, airborne, false) && !DC_ExitReserved(cell, airborne)) {
                    *out = cell;
                    return true;
                }
            }
        }
    }
    return false;
}

mobj_t *DC_StoreArtifact(ivec2_t cell, int type)                           {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *site = (mobj_t *)th;
        if (th->function != P_MobjThinker || site->remove || site->type_id != MT_RESEARCH_SITE || !ivec2_equal(DC_OccupiedPosition(site), cell)) {
            continue;
        }
        dc_special_t *state = &site->special;
        if (state->artifact_count < sizeof(state->artifacts)) {
            state->artifacts[state->artifact_count++] = (uint8_t)type;
        }
        return site;
    }
    return NULL;
}

mobj_t *DC_SpawnReinforcement(int team, int gx, int gy, int type)          {
    if (team == DC_TEAM_RESEARCH && type >= DC_TYPE_LENS && type <= DC_TYPE_TOXX) {
        return DC_StoreArtifact((ivec2_t){gx, gy}, type);
    }
    if ((unsigned)team >= DC_PLAYER_COUNT) {
        return NULL;
    }
    type = DC_CommanderType(team, type);
    const level_t *map     = &level;
    uint16_t       type_id = DC_ScenarioActor(type, DC_PlayerRace(team));
    if (!type_id) {
        DC_UnhandledType("reinforcement", type, (ivec2_t){gx, gy});
        return NULL;
    }
    const mobjtype_t *info = actor_type_by_id(type_id);
    ivec2_t           cell = {gx, gy};
    if (!info || !L_Contains(map, gx, gy) || !DC_FindClearSpot(cell, (info->traits & MF_FLY) != 0, &cell)) {
        return NULL;
    }
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), type_id);
    if (!unit) {
        return NULL;
    }
    DC_AssignTeam(unit, team);
    if (unit->owner == consoleplayer && (unit->traits & MF_SELECTABLE)) {
        bool has_selected_player = false;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *other = (mobj_t *)th;
            if (!other->remove && other->owner == consoleplayer && P_MobjIsSelected(other)) {
                has_selected_player = true;
                break;
            }
        }
        P_MobjSetSelected(unit, !has_selected_player);
    }
    unit->native_type_id = DC_ActorType(unit, type);
    if (unit->native_type_id < GAMESTAT_UNIT_COUNT) {
        unit->core.angle = (angle_t)dc_gamestat_units[unit->native_type_id].values[DC_COLUMN_HEADING] << 24;
    }
    unit->ability_charge = DC_INITIAL_CHARGE;
    DC_AdvanceAnimation(unit);
    return unit;
}

// EXP keeps incoming orders (+0xa6/+0xa8) separate from the
// destination currently being followed (+0x2e/+0x30).
fixed2_t    DC_ActiveGoal(const mobj_t *unit)                                  {
    if (!level.native_data || !DC_Zones(&level) || unit->type_id == MT_DROPSHIP || unit->native_type_id == DC_TYPE_FIELD) {
        return unit->movement.goal;
    }
    return (fixed2_t){unit->special.active_x * DC_NATIVE_SCALE, unit->special.active_y * DC_NATIVE_SCALE};
}

static void take_goal(mobj_t *unit, fixed2_t goal)                             {
    fixed2_t center = fixed2_cell_center(fixed2_cell(goal));
    unit->special.active_x = (uint16_t)(center.x / DC_NATIVE_SCALE);
    unit->special.active_y = (uint16_t)(center.y / DC_NATIVE_SCALE);
}

// EXP 0x419f11 reserves the next cell before rotation. Keep the 8.8
// velocity for the whole leg. The remainder carries into the next leg.
bool        DC_MoveStep(mobj_t *unit, fixed2_t goal, bool final, bool *travel) {
    if (!level.native_data || !unit->info || !(unit->traits & MF_MOBILE) || unit->type_id == MT_DROPSHIP || !DC_Zones(&level)) {
        return false;
    }
    if (DC_IsSiphon(unit)) {
        return true;
    }
    int           speed  = (unit->speed + DC_SPEED(1) / 2) / DC_SPEED(1);
    int           turn   = DC_TurnSpeed(unit->native_type_id);
    dc_special_t *state  = &unit->special;
    bool          flight = (unit->traits & MF_FLY) != 0;
    if (speed <= 0 || !turn) {
        return false;
    }
    int64_t before = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t clock  = ((int64_t)leveltime + 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    if (clock == before) {
        *travel = state->remaining && (unit->core.angle >> 24) == state->heading;
        return true;
    }
    const mobj_t *target = unit->attack.target;
    if (!state->remaining && !state->guard_checks && state->guard_wait && !DC_CanLook(unit)) {
        return true;
    }
    if (!state->remaining && !unit->move_only && target && !target->remove && target->hp > 0 && !DC_CanLook(unit) && P_VisibleTo(unit, target) && P_InAttackRange(unit, target)) {
        return true;
    }
    // an interrupted guard sleep pops before its pending rotation
    if (state->turning) {
        state->turning = !DC_Pivot(unit, state->guard_facing, turn);
        if (state->turning) {
            return true;
        }
    }
    if (!flight && !state->remaining && !fixed2_equal(unit->movement.path.goal, goal)) {
        if (!DC_PlanRoute(&level, unit, goal)) {
            P_ClearMove(unit);
            return true;
        }
        goal = unit->movement.goal;
    }
    fixed2_t at = fixed3_xy(unit->core.position);
    if (state->remaining == 1) {
        state->remaining = 0;
        // EXP 0x41a185 pops only the step. The route itself is popped
        // on the next turn, before the unit can check for guard targets.
        if (!flight) {
            ++unit->movement.path.current;
        } else if (fixed2_equal(DC_ActiveGoal(unit), fixed2_cell_center(fixed2_cell(goal)))) {
            ++state->flight_steps;
        }
        *travel = true;
        DC_SetAnimation(unit, DC_ANIM_MOVE, DC_ANIM_LOOP);
        return true;
    }
    if (!state->remaining) {
        take_goal(unit, goal);
        ivec2_t cell = fixed2_cell(at);
        ivec2_t dest = fixed2_cell(DC_ActiveGoal(unit));
        ivec2_t next;
        if (final && ivec2_equal(cell, dest)) {
            // flight also stops at the last integrated 8.8 position
            P_ClearMove(unit);
            unit->movement.order_arrived = true;
            return true;
        }
        if (!flight) {
            bool ready = DC_NextStep(unit, &next);
            if (!fixed2_equal(goal, unit->movement.goal)) {
                take_goal(unit, unit->movement.goal);
            }
            if (!ready) {
                return true;
            }
        } else {
            // start_moving_many_squares caps trace_path at 32 entries.
            // consume the route pop before integrating the next leg.
            if (state->flight_steps >= DC_ROUTE_STEPS) {
                state->flight_steps = 0;
                return true;
            }
            // EXP path_fly 0x45ea77 writes parents backwards, straight then diagonal
            ivec2_t d = ivec2_sub(dest, cell);
            next = ivec2_add(cell, (ivec2_t){(d.x > 0) - (d.x < 0), (d.y > 0) - (d.y < 0)});
            mobj_t *blocker = DC_Occupant(next, true, false);
            if (blocker || DC_ExitReserved(next, true)) {
                if (!DC_FindClearSpot(next, true, &next)) {
                    return true;
                }
                if (!(unit->traits & MF_ATTACK) && abs(d.x) <= 1 && abs(d.y) <= 1 && blocker && blocker->owner == unit->owner && !P_HasMoveOrder(blocker) && !unit->attack.target) {
                    unit->movement.goal = fixed2_cell_center(next);
                    take_goal(unit, unit->movement.goal);
                }
                if (ivec2_equal(next, cell)) {
                    return true;
                }
            }
        }
        if ((unsigned)next.x > UINT8_MAX || (unsigned)next.y > UINT8_MAX || !L_Contains(&level, next.x, next.y)) {
            P_ClearMove(unit);
            return true;
        }
        // EXP start_moving_one_square preserves current sight at both
        // ends of a step until the next complete visibility sweep.
        if (unit->team < DC_PLAYER_COUNT && level.sight.cells && L_Contains(&level, cell.x, cell.y)) {
            uint32_t mask = DC_PLAYER_SIGHT >> unit->team;
            level.sight.cells[L_Index(&level, cell.x, cell.y)] |= mask;
            level.sight.cells[L_Index(&level, next.x, next.y)] |= mask;
        }
        fixed2_t center = fixed2_cell_center(next);
        int x = (center.x - at.x) / DC_NATIVE_SCALE;
        int y = (center.y - at.y) / DC_NATIVE_SCALE;
        state->heading   = DC_Heading(x, y);
        ivec2_t dir      = DC_Direction(state->heading);
        state->remaining = (uint8_t)((x * dir.x + y * dir.y) / 2048 / speed + 1);
        state->cell_x    = next.x;
        state->cell_y    = next.y;
    }
    DC_SetAnimation(unit, DC_ANIM_MOVE, DC_ANIM_LOOP);
    if (!DC_Pivot(unit, state->heading, turn) || state->remaining == 1) {
        return true;
    }
    ivec2_t  dir   = DC_Direction(state->heading);
    fixed2_t shift = {dir.x * speed / 2048 * DC_NATIVE_SCALE, dir.y * speed / 2048 * DC_NATIVE_SCALE};
    fixed2_t next  = fixed2_add(at, shift);
    unit->core.position = fixed3_with_xy(unit->core.position, next);
    unit->core.momentum = fixed3_from_fixed2(shift, 0);
    --state->remaining;
    *travel = true;
    return true;
}

// EXP drop_start 0x421746 and drop_do 0x421845 use acceleration six,
// zero initial velocity and a separate 50-turn vertical clock.
static fixed_t ship_height(const mobj_t *ship)                                                               {
    int t    = ship->drop.vertical;
    int base = ship->native_type_id == DC_TYPE_SAUCER ? 2 * DC_FLIGHT_HEIGHT : DC_FLIGHT_HEIGHT;
    return (base + 3 * t * t) * DC_NATIVE_SCALE;
}

static void    approach(mobj_t *ship, fixed2_t goal)                                                         {
    dc_drop_t *drop  = &ship->drop;
    fixed2_t   delta = fixed2_sub(goal, fixed3_xy(ship->core.position));
    int        x     = delta.x / DC_NATIVE_SCALE;
    int        y     = delta.y / DC_NATIVE_SCALE;
    drop->heading    = DC_Heading(x, y);
    ivec2_t dir      = DC_Direction(drop->heading);
    drop->steps      = (uint16_t)(((int64_t)x * dir.x + (int64_t)y * dir.y) / 2048 / DC_SHIP_SPEED);
    drop->stage      = DC_SHIP_TURN;
    ship->movement.goal = goal;
}

void           A_DC_Drop(mobj_t *ship)                                                                       {
    dc_drop_t *drop = &ship->drop;
    if (drop->payload_index >= drop->payload_count) {
        return;
    }
    DropshipPayload *payload  = &drop->payload[drop->payload_index];
    fixed2_t         position = fixed3_xy(ship->core.position);
    bool             pickup   = payload->type == DC_PICKUP;
    if (pickup) {
        mobj_t *unit = P_MobjById((uint32_t)payload->count);
        if (unit && unit != ship && !unit->remove && unit->hp > 0) {
            fixed2_t at    = fixed3_xy(unit->core.position);
            fixed2_t delta = fixed2_sub(at, position);
            if (abs(delta.x) + abs(delta.y) > FIXED_ONE) {
                approach(ship, at);
                return;
            }
            P_RemoveMobj(unit);
        }
        ++drop->payload_index;
    } else {
        ivec2_t cell = fixed2_cell(position);
        if (!DC_Occupant(cell, false, false) && !DC_ExitReserved(cell, false)) {
            if (!DC_SpawnReinforcement(ship->owner, cell.x, cell.y, payload->type)) {
                return;
            }
            if (!--payload->count) {
                ++drop->payload_index;
            }
            ++drop->released_count;
        }
    }
    if (drop->payload_index == drop->payload_count) {
        DC_SetAnimation(ship, DC_ANIM_STAND, DC_ANIM_LOOP);
        drop->stage           = DC_SHIP_ASCEND;
        drop->vertical        = 0;
        ship->core.position.z = ship_height(ship);
    } else if (!pickup) {
        ivec2_t next;
        if (DC_FindClearSpot(drop->origin, false, &next)) {
            approach(ship, fixed2_cell_center(next));
        }
    }
}

void           A_DC_Arrive(mobj_t *ship)                                                                     {
    if (ship->drop.payload_index >= ship->drop.payload_count) {
        P_SetMobjState(ship, S_NULL);
    }
}

void           DC_TickDropship(mobj_t *ship)                                                                 {
    dc_drop_t *drop = &ship->drop;
    if (drop->stage == DC_SHIP_LEGACY) {
        return;
    }
    if (drop->stage == DC_SHIP_BUILD_IN || drop->stage == DC_SHIP_BUILD_OUT) {
        bool depart = drop->stage == DC_SHIP_BUILD_OUT;
        if (drop->steps >= DC_SHIP_TURNS + !depart) {
            P_RemoveMobj(ship);
            return;
        }
        int base = ship->native_type_id == DC_TYPE_SAUCER ? 1412 : 900;
        int time = depart ? drop->steps : DC_SHIP_TURNS - drop->steps;
        if (depart || time) {
            ship->core.position.z = (base + 3 * time * time) * DC_NATIVE_SCALE;
        }
        ++drop->steps;
        return;
    }
    if (drop->stage == DC_SHIP_ASCEND) {
        if (drop->vertical == DC_SHIP_TURNS) {
            A_DC_Arrive(ship);
            return;
        }
        ship->core.position.z = ship_height(ship);
        ++drop->vertical;
        return;
    }
    if (drop->stage == DC_SHIP_DESCEND) {
        if (drop->vertical) {
            // the launch tick already sampled t=50. Pop the descent at
            // zero without overwriting the final t=1 height.
            if (--drop->vertical) {
                ship->core.position.z = ship_height(ship);
            }
            return;
        }
        drop->stage = DC_SHIP_TURN;
    }
    if (drop->stage == DC_SHIP_TURN) {
        if (!DC_Pivot(ship, drop->heading, DC_FLIGHT_TURN)) {
            return;
        }
        drop->stage = DC_SHIP_MOVE;
        DC_SetAnimation(ship, DC_ANIM_MOVE, DC_ANIM_LOOP);
    }
    if (drop->stage == DC_SHIP_MOVE) {
        if (drop->steps) {
            ivec2_t dir = DC_Direction(drop->heading);
            ship->core.position.x += dir.x * DC_SHIP_SPEED / 2048 * DC_NATIVE_SCALE;
            ship->core.position.y += dir.y * DC_SHIP_SPEED / 2048 * DC_NATIVE_SCALE;
            --drop->steps;
        } else {
            drop->stage = DC_SHIP_ALIGN;
        }
        return;
    }
    if (drop->stage == DC_SHIP_ALIGN) {
        ship->core.position = fixed3_with_xy(ship->core.position, ship->movement.goal);
        drop->stage         = DC_SHIP_UNLOAD;
    }
    A_DC_Drop(ship);
}

static mobj_t *launch_ship(int team, fixed2_t start)                                                         {
    mobj_t *ship = P_SpawnMobj(fixed3_from_fixed2(start, 0), MT_DROPSHIP);
    if (!ship) {
        return NULL;
    }
    bool saucer = DC_PlayerRace(team) == DC_RACE_GRAY;
    // the recipient owns the manifest. The ship is a neutral object.
    DC_AssignTeam(ship, team);
    ship->team           = DC_TEAM_NEUTRAL;
    ship->allegiance     = ALLEGIANCE_NEUTRAL;
    ship->native_type_id = saucer ? DC_TYPE_SAUCER : DC_TYPE_DROPSHIP;
    ship->traits         = MF_RENDERABLE | MF_FLY | MF_NOBLOCKMAP;
    ship->core.angle     = (angle_t)dc_gamestat_units[ship->native_type_id].values[DC_COLUMN_HEADING] << 24;
    P_SetMobjState(ship, saucer ? S_SAUC_MOVE : S_DROP_MOVE1);
    return ship;
}

// EXP city_get_drop_offset 0x45f101 and start_do_approach 0x4219f1.
// the city has a dedicated vertical transport independent of landings.
void           DC_BuildShip(const mobj_t *unit, int slot, bool depart)                                        {
    static const int8_t offset[DC_CITY_MODULE_COUNT] = {17, -32, 32, 22, 31};
    fixed2_t start = fixed3_xy(unit->core.position);
    start.y += offset[slot] * 8 * DC_NATIVE_SCALE;
    mobj_t *ship = launch_ship(unit->team, start);
    if (ship) {
        ship->drop.stage = depart ? DC_SHIP_BUILD_OUT : DC_SHIP_BUILD_IN;
        if (!depart) {
            S_ActorSound(ship, SE_ACTIVE);
        }
    }
}

mobj_t        *DC_StartDropship(int team, ivec2_t origin, const DropshipPayload *payload, int payload_count) {
    if (!payload || payload_count <= 0 || payload_count > DROPSHIP_MAX_PAYLOAD_TYPES || (unsigned)team >= DC_PLAYER_COUNT || !L_Contains(&level, origin.x, origin.y)) {
        return NULL;
    }
    for (int i = 0; i < payload_count; ++i) {
        bool pickup = payload[i].type == DC_PICKUP;
        if (payload[i].count <= 0 || pickup != (payload[0].type == DC_PICKUP) || (!pickup && !DC_ScenarioActor(payload[i].type, DC_PlayerRace(team)))) {
            return NULL;
        }
    }
    int active = 0;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *other = (const mobj_t *)th;
        if (th->function == P_MobjThinker && !other->remove && other->type_id == MT_DROPSHIP && other->owner == team && other->drop.stage <= DC_SHIP_ASCEND && ++active >= DC_SHIP_LIMIT) {
            return NULL;
        }
    }
    int     dx    = P_DC_Random() & 1 ? 1 : -1;
    int     dy    = P_DC_Random() & 1 ? 1 : -1;
    ivec2_t start = ivec2_add(origin, (ivec2_t){dx, dy});
    mobj_t *ship  = launch_ship(team, fixed2_cell_center(start));
    if (!ship) {
        return NULL;
    }
    ship->drop = (dc_drop_t){.origin = origin, .payload_count = payload_count, .vertical = DC_SHIP_TURNS};
    memcpy(ship->drop.payload, payload, (size_t)payload_count * sizeof(*payload));
    ship->core.position.z = ship_height(ship);
    approach(ship, fixed2_cell_center(origin));
    ship->drop.stage = DC_SHIP_DESCEND;
    S_ActorSound(ship, SE_ACTIVE);
    return ship;
}
