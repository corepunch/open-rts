#include "w2_local.h"

/* reserve the Stratagus air layer for flyers. Include friendly
 * destinations so consecutive orders cannot stack a whole squadron on
 * one cell. Ground troops, ships and buildings do not occupy this layer. */
static bool air_space(const mobj_t *unit, fixed2_t point) {
    isize2_t foot = unit->info->footprint;
    ivec2_t  cell = fixed2_footprint_corner(point, foot);
    if (!L_Contains(&level, cell.x, cell.y) || !L_Contains(&level, cell.x + foot.w - 1, cell.y + foot.h - 1)) {
        return false;
    }
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *other = (const mobj_t *)th;
        if (th->function != P_MobjThinker || other == unit || other->remove || other->hp <= 0 || !other->info || (other->traits & (MF_MOBILE | MF_FLY)) != (MF_MOBILE | MF_FLY) || !P_IsAlly(unit, other)) {
            continue;
        }
        isize2_t size = other->info->footprint;
        fixed2_t pos  = P_HasMoveOrder(other) ? other->movement.goal : fixed3_xy(other->core.position);
        ivec2_t  at   = fixed2_footprint_corner(pos, size);
        if (at.x < cell.x + foot.w && at.x + size.w > cell.x && at.y < cell.y + foot.h && at.y + size.h > cell.y) {
            return false;
        }
    }
    return true;
}

fixed2_t    W2_FlightGoal(const mobj_t *unit, fixed2_t goal) {
    if (!unit->info || unit->info->footprint.w <= 0 || unit->info->footprint.h <= 0 || air_space(unit, goal)) {
        return goal;
    }
    /* keep the original sub-tile offset when choosing the closest free slot */
    int      limit = level.width > level.height ? level.width : level.height;
    int      best  = INT32_MAX;
    fixed2_t found = fixed3_xy(unit->core.position);
    for (int r = 1; r <= limit && r * r < best; ++r) {
        for (int y = -r; y <= r; ++y) {
            for (int x = -r; x <= r; ++x) {
                int distance = x * x + y * y;
                if ((abs(x) != r && abs(y) != r) || distance >= best) {
                    continue;
                }
                fixed2_t point = fixed2_add(goal, fixed2_from_cell((ivec2_t){x, y}));
                if (air_space(unit, point)) {
                    found = point;
                    best  = distance;
                }
            }
        }
    }
    return found;
}

/* 0x3653c measures each axis independently. A click inside the selection
 * box or on a wall gives everyone the same goal. For a compact axis the
 * entire group shifts by the distance from its truncated mean to the click. */
void        w2_order_slots(mobj_t *const *units, int count, ivec2_t goal, bool wall, ivec2_t *slots) {
    ivec2_t low  = {level.width, level.height};
    ivec2_t high = {0, 0};
    ivec2_t sum  = {0, 0};
    for (int i = 0; i < count; ++i) {
        irect_t footprint = P_MobjCells(units[i]);
        ivec2_t cell      = {footprint.x, footprint.y};
        slots[i] = cell;
        sum      = ivec2_add(sum, cell);
        if (cell.x < low.x) {
            low.x = cell.x;
        }
        if (cell.y < low.y) {
            low.y = cell.y;
        }
        if (cell.x > high.x) {
            high.x = cell.x;
        }
        if (cell.y > high.y) {
            high.y = cell.y;
        }
    }
    bool spread = !wall && (goal.x < low.x || goal.x > high.x || goal.y < low.y || goal.y > high.y);
    bool keep_x = spread && high.x - low.x <= 3;
    bool keep_y = spread && high.y - low.y <= 3;
    for (int i = 0; i < count; ++i) {
        int x = keep_x ? slots[i].x + goal.x - sum.x / count : goal.x;
        int y = keep_y ? slots[i].y + goal.y - sum.y / count : goal.y;
        /* 0x3668c clamps the translated top-left before path planning */
        slots[i].x = x < 0 ? 0 : x >= level.width  ? level.width  - 1 : x;
        slots[i].y = y < 0 ? 0 : y >= level.height ? level.height - 1 : y;
    }
}

/* 0x32a58 and 0x32aac give a worker's cargo priority over repairs.
 * Only an explicit depot click overrides the automatic nearest depot. */
static bool work_order(mobj_t *unit, mobj_t *target, fixed2_t point) {
    if (!(unit->traits & MF_HARVESTER)) {
        return false;
    }
    if (target && target->owner == unit->owner) {
        if (unit->harvest.cargo && w2_return_to(unit, target)) {
            return true;
        }
        if ((mobjinfo[target->type_id].w2.flags & W2_STRUCTURE) && W2_RepairOrder(unit, target)) {
            return true;
        }
    }
    return !unit->harvest.cargo && W2_HarvestOrder(unit, target ? fixed3_xy(target->core.position) : point);
}

/* 0x32c68 dispatches one right-click separately for every actor. The
 * shared command contains the picked ID and cell, never a local pointer. */
void        w2_move_order(const ticcmd_t *cmd, mobj_t *const *units, int count, mobj_t *target) {
    bool     patrol = cmd->order == TC_PATH;
    fixed2_t point  = patrol ? fixed2_cell_center(cmd->path.points[0]) : fixed3_xy(cmd->position);
    ivec2_t  goal   = fixed2_cell(point);
    if (!L_Contains(&level, goal.x, goal.y) || count <= 0 || count > MAXCOMMANDUNITS) {
        return;
    }
    bool     wall = W2_WallAt(goal);
    int      size = 0;
    ivec2_t  slots[count];
    fixed2_t destinations[count];
    mobj_t  *moving[count];
    w2_order_slots(units, count, goal, wall, slots);
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (unit == target || (!(unit->traits & MF_MOBILE) && !unit->harvest.phase)) {
            continue;
        }
        if (target && target->owner == unit->owner && P_IsTransport(target) && mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_LAND) {
            W2_BoardOrder(unit, target);
            continue;
        }
        if (cmd->order == TC_ORDER && target && target->owner == unit->owner && P_IsTransport(unit) && W2_BoardOrder(target, unit)) {
            continue;
        }
        G_InterruptOrders(cmd, &unit, 1, cmd->order == TC_ORDER);
        unit->attack.target = NULL;
        unit->harvest.phase = HARVEST_PHASE_NONE;
        unit->harvest.base  = NULL;
        if (cmd->order == TC_ORDER && work_order(unit, target, point)) {
            continue;
        }
        unit->harvest.target = -1;
        if (!patrol && cmd->order != TC_MOVE && wall && (unit->traits & MF_ATTACK) && (cmd->order == TC_ATTACK || (!(unit->traits & MF_HARVESTER) && !(mobjinfo[unit->type_id].w2.attributes & W2_VOLATILE)))) {
            if (W2_GroundOrder(unit, fixed3_from_fixed2(fixed2_cell_center(goal), 0))) {
                unit->w2.ground.wall = true;
                continue;
            }
        }
        if (target && target->owner == unit->owner && (target->traits & MF_MOBILE)) {
            P_ClearMove(unit);
            unit->movement.order_id      = 0;
            unit->movement.order_arrived = false;
            unit->target                 = target;
            unit->w2.march               = W2_FOLLOW;
            w2_tick_follow(unit);
            continue;
        }
        if (patrol) {
            unit->waypoints = (waypoints_t){.mode = WP_LOOP, .count = 2, .points = {slots[i], fixed2_cell(fixed3_xy(unit->core.position))}};
        } else if (cmd->order == TC_ORDER && target && target->allegiance != ALLEGIANCE_NEUTRAL && P_CanTarget(unit, target)) {
            unit->attack.target = target;
        } else {
            unit->move_only = true;
            if (cmd->order == TC_ATTACK) {
                unit->w2.march = W2_ADVANCE;
            }
        }
        int      cls = P_MobjMoveClass(unit);
        fixed2_t at  = fixed2_cell_center(slots[i]);
        moving[size]       = unit;
        destinations[size] = P_IsTransport(unit) ? w2_transport_goal(unit, at) : P_NavNodePoint(&level, cls, P_NavNodeAt(&level, cls, at));
        ++size;
    }
    if (size) {
        P_MoveUnitsToSlots(&level, moving, size, point, destinations);
    }
}

/* follow orders 6 and 7 track the unit across stops. Once in touch,
 * an idle escort can fight. New orders and loss of the leader end it. */
void        w2_tick_follow(mobj_t *unit) {
    if (unit->w2.march == W2_FORCE_ATTACK && !W2_CanForceAttack(unit, unit->attack.target)) {
        unit->attack.target = NULL;
        unit->w2.march      = 0;
        P_ClearMove(unit);
    }
    if (unit->w2.march == W2_ADVANCE && !P_HasMoveOrder(unit)) {
        unit->w2.march  = 0;
        unit->move_only = false;
    }
    if (unit->w2.march != W2_FOLLOW) {
        return;
    }
    mobj_t *leader = unit->target;
    if (!leader || leader->owner != unit->owner || leader->remove || leader->hp <= 0 || !(leader->traits & MF_MOBILE)) {
        unit->w2.march = 0;
        unit->target   = NULL;
        if (unit->move_only) {
            P_ClearMove(unit);
            unit->movement.order_id = 0;
        }
        unit->move_only = false;
        return;
    }
    /* comparing two floored origins lets an escort stop almost two
     * cells short from the east or south. Compare the centres instead. */
    fixed2_t delta = fixed2_sub(fixed3_xy(leader->core.position), fixed3_xy(unit->core.position));
    isize2_t own   = mobjinfo[unit->type_id].w2.footprint;
    isize2_t other = mobjinfo[leader->type_id].w2.footprint;
    if (abs(delta.x) <= (own.w + other.w) * (FIXED_ONE / 2) && abs(delta.y) <= (own.h + other.h) * (FIXED_ONE / 2)) {
        if (unit->move_only) {
            P_ClearMove(unit);
            unit->movement.order_id      = 0;
            unit->movement.order_arrived = true;
            unit->move_only              = false;
        }
        return;
    }
    if (states[unit->core.state_id].group == W2_GROUP_ATTACK) {
        return;
    }
    /* unwalkable goals can resolve to the shore or the map edge. Bound
     * replanning to one check per idle turn while keeping the first immediate. */
    fixed2_t goal    = fixed3_xy(leader->core.position);
    bool     refresh = !unit->move_only || (leveltime + unit->id) % W2_ORDER_STEP == 0;
    unit->attack.target = NULL;
    unit->move_only     = true;
    if (refresh && (!P_HasMoveOrder(unit) || !ivec2_equal(fixed2_cell(goal), fixed2_cell(unit->movement.goal)))) {
        P_MoveUnitTo(&level, unit, goal);
    }
}
