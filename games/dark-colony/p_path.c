#include "dc_local.h"
#include "info.h"
#include <stdlib.h>
#include <string.h>

// DC.EXE 0x440dc4 searches from the order back to the unit. Scratch
// space belongs to the level. Only the resulting route survives a tick.
enum { BUCKETS = 256, LOCAL_POPS = 256, OUTSIDE = 255, PUSH_WAIT = 4 };

typedef struct {
    uint32_t stamp;
    int      cost;
    int      parent;
    int      next;
    int      previous;
} node_t;

struct dc_search_s {
    uint32_t stamp;
    node_t   nodes[];
};

bool            DC_InitPaths(dc_zones_t *zones, size_t count) {
    zones->search = calloc(1, sizeof(*zones->search) + count * sizeof(node_t));
    return zones->search != NULL;
}

/* 0x4759a8: row = sign(target-current) in a 3x3 grid; column = neighbor. */
static const uint8_t costs[9][9] = {
    { 1,10,20,10,90,50,20,50,70},
    {10, 1,10,20,90,20,70,50,70},
    {20,10, 1,50,90,10,70,50,20},
    {10,20,50, 1,90,70,10,20,50},
    {80,80,80,80,90,80,80,80,80},
    {50,20,10,70,90, 1,50,20,10},
    {20,50,70,10,90,50, 1,10,20},
    {70,50,70,20,90,20,10, 1,10},
    {70,50,20,50,90,10,20,10, 1},
};
static const ivec2_t neighbors[9] = {
    {-1,-1}, {0,-1}, {1,-1}, {-1,0}, {0,0}, {1,0}, {-1,1}, {0,1}, {1,1}
};
/* Preserve insertion order and LIFO ties from 0x43fcbf..0x440841. */
static const uint8_t expansion[8] = {5,8,2,3,0,6,7,1};

static int  direction(ivec2_t delta)                                                                                            {
    return 4 + (delta.x > 0) - (delta.x < 0) + 3 * ((delta.y > 0) - (delta.y < 0));
}

static bool free_step(const mobj_t *unit, ivec2_t cell)                                                                         {
    bool    air = (unit->traits & MF_FLY) != 0;
    mobj_t *at  = DC_Occupant(cell, air, false);
    return !at && !DC_ExitReserved(cell, air);
}

static bool terrain(const level_t *map, const dc_zones_t *zones, ivec2_t cell)                                                  {
    if (!L_Contains(map, cell.x, cell.y)) {
        return false;
    }
    if (!zones) {
        return L_IsWalkable(map, cell.x, cell.y);
    }
    uint8_t family = zones->file.bytes[DC_ROUTE_BYTES + L_Index(map, cell.x, cell.y)];
    return family && family != OUTSIDE;
}

// a request at slot +0x35 survives a guard sleep and its pending turn.
// Encode the native -1 sentinel as zero, with directions stored one-based.
void        DC_RequestPush(mobj_t *unit, int direction)                                                                         {
    if ((unit->traits & MF_MOBILE) && !unit->special.push && !unit->waypoints.count && unit->harvest.phase == HARVEST_PHASE_NONE && !unit->capturable) {
        unit->special.push = direction + 1;
    }
}

// try the two sides first (EXP 0x41a2b1, tables 0x49ec70..0x49ed1c).
bool        DC_Yield(mobj_t *unit, bool armed)                                                                                  {
    static const uint8_t polar[]  = {0, 1, 2, 7, 3, 6, 5, 4};
    static const uint8_t raster[] = {0, 1, 2, 5, 8, 7, 6, 3};
    static const int8_t  prefer[] = {2, -2, 1, -1, 3, -3, 0};
    static const int8_t  combat[] = {0, 1, -1, 2, -2};
    int  incoming = unit->special.push - 1;
    bool gate     = (incoming & DC_PUSH_GATE) != 0;
    bool air      = gate && (unit->traits & MF_FLY);
    incoming &= ~DC_PUSH_GATE;
    unit->special.push = 0;
    if ((unsigned)incoming >= sizeof(polar) / sizeof(*polar) || P_HasMoveOrder(unit) || unit->waypoints.count || unit->harvest.phase != HARVEST_PHASE_NONE) {
        return false;
    }
    const dc_zones_t *zones = DC_Zones(&level);
    ivec2_t           at    = DC_OccupiedPosition(unit);
    // attack_find_a_clear_spot 0x41a716 tries forward and two
    // pairs of adjacent headings even if the guard was aiming.
    int8_t        shuffled[sizeof(prefer)];
    const int8_t *order = armed ? combat : prefer;
    size_t        count = armed ? sizeof(combat) : sizeof(prefer);
    memcpy(shuffled, prefer, sizeof(prefer));
    for (size_t i = 0; i < (armed ? count : 2 * count); ++i) {
        int offset;
        if (i < count) {
            offset = order[i];
        } else {
            // get_a_clear_spot 0x41a493 shuffles the remaining choices
            // and allows a second push when all seven exits are occupied.
            size_t index = i - count;
            size_t next  = index + P_DC_Random() % (count - index);
            offset          = shuffled[next];
            shuffled[next]  = shuffled[index];
            shuffled[index] = offset;
        }
        ivec2_t delta = neighbors[raster[(polar[incoming] + offset) & 7]];
        ivec2_t cell  = ivec2_add(at, delta);
        if (air ? !L_Contains(&level, cell.x, cell.y) : !terrain(&level, zones, cell)) {
            continue;
        }
        if (!air && delta.x && delta.y && !terrain(&level, zones, (ivec2_t){cell.x, at.y}) && !terrain(&level, zones, (ivec2_t){at.x, cell.y})) {
            continue;
        }
        if ((i < count || gate) && !free_step(unit, cell)) {
            if (i >= count) {
                // let the next idle neighbor make room before routing the first unit
                mobj_t *next = DC_Occupant(cell, air, false);
                if (next && next->owner == unit->owner && !P_HasMoveOrder(next) && !next->attack.target && !next->special.push) {
                    int d = direction(delta);
                    DC_RequestPush(next, DC_PUSH_GATE | (d > 4 ? d - 1 : d));
                    if (next->special.push) {
                        return false;
                    }
                }
            }
            continue;
        }
        if (!P_MoveUnitTo(&level, unit, fixed2_cell_center(cell))) {
            return false;
        }
        unit->attack.target       = NULL;
        unit->move_only           = true;
        unit->special.guard_order = DC_GUARD_YIELD;
        return true;
    }
    return false;
}

static bool search(const level_t *map, const dc_zones_t *zones, const mobj_t *unit, ivec2_t goal, bool local, navpath_t *route) {
    ivec2_t start = fixed2_cell(fixed3_xy(unit->core.position));
    if (!L_Contains(map, start.x, start.y) || !L_Contains(map, goal.x, goal.y)) {
        return false;
    }
    int source = L_Index(map, goal.x, goal.y);
    int target = L_Index(map, start.x, start.y);
    if (source == target) {
        route->points[0] = fixed2_cell_center(goal);
        route->count     = 1;
        route->complete  = true;
        return true;
    }
    bool           flight          = (unit->traits & MF_FLY) != 0;
    const uint8_t *family          = zones->file.bytes + DC_ROUTE_BYTES;
    uint8_t        from            = family[source];
    uint8_t        to              = family[target];
    bool           allow[DC_ZONES] = {0};
    if ((!flight && !from) || from == OUTSIDE) {
        return false;
    }
    if (local || !to) {
        memset(allow + 1, 1, sizeof(allow) - 2);
        allow[0] = flight;
    } else {
        while (from && from != OUTSIDE && !allow[from]) {
            allow[from] = true;
            if (from == to) {
                break;
            }
            from = zones->file.bytes[from * DC_ZONES + to];
        }
        if (!allow[to]) {
            return false;
        }
    }

    struct dc_search_s *work  = zones->search;
    node_t             *nodes = work->nodes;
    if (!++work->stamp) {
        memset(nodes, 0, (size_t)map->width * map->height * sizeof(*nodes));
        ++work->stamp;
    }
    if (local) {
        // mark blockers once per detour instead of rescanning every actor per neighbour
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            const mobj_t *other = (const mobj_t *)th;
            if (th->function != P_MobjThinker || other->remove || other->hp <= 0 || other == unit) {
                continue;
            }
            if (other->production && other->production->release_active) {
                const mobjtype_t *type = actor_type_by_id(other->production->actor_id);
                ivec2_t           exit = other->production->cell;
                if (type && !!(type->traits & MF_FLY) == flight && L_Contains(map, exit.x, exit.y)) {
                    nodes[L_Index(map, exit.x, exit.y)] = (node_t){.stamp = work->stamp, .cost = -1};
                }
            }
            if ((other->traits & (MF_NOBLOCKMAP | MF_MISSILE | MF_LANDMINE)) || !!(other->traits & MF_FLY) != flight) {
                continue;
            }
            irect_t bounds = DC_OccupiedBounds(other);
            for (int x = bounds.x; x < bounds.x + bounds.w; ++x) {
                for (int y = bounds.y; y < bounds.y + bounds.h; ++y) {
                    if (L_Contains(map, x, y)) {
                        nodes[L_Index(map, x, y)] = (node_t){.stamp = work->stamp, .cost = -1};
                    }
                }
            }
        }
    }
    int heads[BUCKETS];
    for (int i = 0; i < BUCKETS; ++i) {
        heads[i] = -1;
    }
    int here     = source;
    int distance = 0;
    int pops     = 0;
    nodes[here]  = (node_t){.stamp = work->stamp};
    while (here != target) {
        ivec2_t at  = L_Cell(map, here);
        int     row = direction(ivec2_sub(start, at));
        int     next[9];
        for (int i = 0; i < 9; ++i) {
            ivec2_t cell = ivec2_add(at, neighbors[i]);
            next[i] = -1;
            if (!L_Contains(map, cell.x, cell.y)) {
                continue;
            }
            int id = L_Index(map, cell.x, cell.y);
            // allow an authored start on a blocked cell to walk out
            if (id == target || (allow[family[id]] && (nodes[id].stamp != work->stamp || nodes[id].cost >= 0))) {
                next[i] = id;
            }
        }
        for (int i = 0; i < 8; ++i) {
            int     d    = expansion[i];
            int     id   = next[d];
            ivec2_t step = neighbors[d];
            if (id < 0 || (step.x && step.y && next[4 + step.x] < 0 && next[4 + 3 * step.y] < 0)) {
                continue;
            }
            node_t *dest = &nodes[id];
            // EXP probe_square charges the south entry for a northwest
            // neighbour approached around a blocked western cell.
            enum { SOUTH = 1, WEST = 3, NORTHWEST = 6 };
            int cost = distance + costs[row][d == NORTHWEST && next[WEST] < 0 ? SOUTH : d];
            if (dest->stamp == work->stamp) {
                // an equal cost replaces the parent and moves the entry to the head
                if (dest->cost < cost) {
                    continue;
                }
                if (dest->previous < 0) {
                    heads[dest->cost % BUCKETS] = dest->next;
                } else {
                    nodes[dest->previous].next = dest->next;
                }
                if (dest->next >= 0) {
                    nodes[dest->next].previous = dest->previous;
                }
            }
            int *head = &heads[cost % BUCKETS];
            *dest = (node_t){work->stamp, cost, here, *head, -1};
            if (*head >= 0) {
                nodes[*head].previous = id;
            }
            *head = id;
        }
        if (local && ++pops > LOCAL_POPS) {
            return false;
        }
        int limit = distance + BUCKETS;
        while (heads[distance % BUCKETS] < 0) {
            if (++distance == limit) {
                return false;
            }
        }
        int *head = &heads[distance % BUCKETS];
        here  = *head;
        *head = nodes[here].next;
        if (*head >= 0) {
            nodes[*head].previous = -1;
        }
        nodes[here].cost = 0;
    }
    for (here = target; here != source && route->count < DC_ROUTE_STEPS;) {
        here = nodes[here].parent;
        route->points[route->count++] = fixed2_cell_center(L_Cell(map, here));
    }
    route->complete = here == source;
    return true;
}

// use the same static terrain correction for a click and every leg of a patrol
static bool destination(const level_t *map, const dc_zones_t *zones, bool air, ivec2_t wanted, ivec2_t *chosen)                 {
    wanted.x = SDL_clamp(wanted.x, 0, map->width - 1);
    wanted.y = SDL_clamp(wanted.y, 0, map->height - (air && map->height >= 3 ? 3 : 1));
    if (air || terrain(map, zones, wanted)) {
        *chosen = wanted;
        return true;
    }
    for (int r = 1; r < DC_ZONES; ++r) {
        for (int x = wanted.x - r; x <= wanted.x + r; ++x) {
            for (int y = wanted.y - r; y <= wanted.y + r; ++y) {
                if ((abs(x - wanted.x) == r || abs(y - wanted.y) == r) && terrain(map, zones, (ivec2_t){x, y})) {
                    *chosen = (ivec2_t){x, y};
                    return true;
                }
            }
        }
    }
    return false;
}

void        DC_PreparePatrol(mobj_t *unit)                                                                                    {
    waypoints_t      *path  = &unit->waypoints;
    const dc_zones_t *zones = DC_Zones(&level);
    if (!zones || !path->count || path->mode != WP_LOOP) {
        return;
    }
    bool air     = (unit->traits & MF_FLY) != 0;
    int  origin  = DC_ZoneAt(zones, &level, fixed2_cell(fixed3_xy(unit->core.position)));
    int  current = 0;
    int  count   = 0;
    for (int i = 0; i < path->count; ++i) {
        ivec2_t cell;
        if (!destination(&level, zones, air, path->points[i], &cell)) {
            continue;
        }
        if (!air && origin && DC_ZoneDistance(zones, DC_ZoneAt(zones, &level, cell), origin) == UINT8_MAX) {
            continue;
        }
        if (!count || !ivec2_equal(cell, path->points[count - 1])) {
            path->points[count++] = cell;
        }
        if (i == path->current) {
            current = count - 1;
        }
    }
    if (count > 1 && ivec2_equal(path->points[0], path->points[count - 1])) {
        --count;
    }
    path->count   = count;
    path->current = current < count ? current : 0;
    if (count == 1) {
        path->mode = WP_ONCE;
    }
}

bool        DC_PlanRoute(const level_t *map, mobj_t *unit, fixed2_t goal)                                                       {
    const dc_zones_t *zones  = DC_Zones(map);
    ivec2_t           wanted = fixed2_cell(goal);
    bool              air    = (unit->traits & MF_FLY) != 0;
    navpath_t         route  = {0};
    // EXP move_one_square completes the reserved leg before taking +0xa6/+0xa8.
    if (unit->special.remaining && P_HasMoveOrder(unit)) {
        // keep only the reserved leg. Even a repeat order starts a new search.
        navpath_t *path = &unit->movement.path;
        if (path->current < path->count) {
            path->count    = path->current + 1;
            path->goal     = path->points[path->current];
            path->complete = true;
        }
        unit->special.rejoin = 0;
        if (unit->native_type_id != DC_TYPE_HYYK && (unit->special.guard_order == DC_GUARD_APPROACH || unit->special.guard_order == DC_GUARD_YIELD)) {
            unit->special.guard_order = DC_GUARD_IDLE;
        }
        unit->movement.goal  = goal;
        return true;
    }
    ivec2_t chosen;
    if (!destination(map, zones, air, wanted, &chosen)) {
        return false;
    }
    if (air) {
        // path_fly 0x45ea77 traces back from the target. Store the
        // diagonal prefix and straight tail in traversal order, so
        // the local search can reconnect after passing another aircraft.
        ivec2_t at = fixed2_cell(fixed3_xy(unit->core.position));
        while (!ivec2_equal(at, chosen) && route.count < DC_ROUTE_STEPS) {
            at.x += (chosen.x > at.x) - (chosen.x < at.x);
            at.y += (chosen.y > at.y) - (chosen.y < at.y);
            route.points[route.count++] = fixed2_cell_center(at);
        }
        route.complete = ivec2_equal(at, chosen);
    } else if (!zones || !search(map, zones, unit, chosen, false, &route)) {
        return false;
    }
    P_ClearMove(unit);
    route.goal                   = ivec2_equal(chosen, fixed2_cell(goal)) ? goal : fixed2_cell_center(chosen);
    unit->movement.path          = route;
    // a pending rotation keeps the requested coordinates at +0xa6.
    // DC_MoveStep resolves the adjusted endpoint when the turn ends.
    unit->movement.goal          = unit->special.turning && !air ? goal : route.goal;
    unit->movement.order_arrived = false;
    unit->core.momentum          = fixed3_zero();
    return true;
}

// keep the tail after a local bypass. EXP 0x41d8c4 remembers the
// junction to see if a shorter route there opens on the following step.
static bool rejoin(mobj_t *unit, const dc_zones_t *zones, int resume)                                                           {
    navpath_t *route = &unit->movement.path;
    navpath_t  local = {.goal = route->goal};
    if (!zones || !search(&level, zones, unit, fixed2_cell(route->points[resume]), true, &local)) {
        return false;
    }
    unit->special.rejoin = local.complete ? (uint8_t)local.count : 0;
    int tail = route->count - resume - 1;
    if (local.complete && local.count + tail < DC_ROUTE_STEPS) {
        memcpy(local.points + local.count, route->points + resume + 1, (size_t)tail * sizeof(*local.points));
        local.count   += tail;
        local.complete = route->complete;
    } else {
        local.complete = false;
    }
    *route = local;
    return true;
}

// a blocked step restarts the path without changing the enclosing
// order. In mode two a new firing opportunity still ends the pursuit.
static bool reroute(mobj_t *unit, fixed2_t goal)                                                                                {
    uint8_t mode = unit->special.guard_order;
    bool    ok   = DC_PlanRoute(&level, unit, goal);
    unit->special.guard_order = mode;
    return ok;
}

bool        DC_NextStep(mobj_t *unit, ivec2_t *cell)                                                                            {
    const dc_zones_t *zones = DC_Zones(&level);
    navpath_t        *route = &unit->movement.path;
    ivec2_t           start = fixed2_cell(fixed3_xy(unit->core.position));
    if (unit->movement.stuck_tics > 0) {
        // object_asleep 0x419ddc wakes immediately when hit
        if (unit->special.guard_hp == unit->hp) {
            --unit->movement.stuck_tics;
            return false;
        }
        unit->movement.stuck_tics = 0;
    }
    if (route->current >= route->count) {
        if (!reroute(unit, unit->movement.goal)) {
            P_ClearMove(unit);
        }
        return false;
    }
    if (unit->special.rejoin && unit->special.rejoin <= route->count) {
        int resume = unit->special.rejoin - 1;
        if (ivec2_equal(start, fixed2_cell(route->points[resume]))) {
            unit->special.rejoin = 0;
        } else {
            rejoin(unit, zones, resume);
        }
    }
    // move_many_squares continues the state loop on a successful bypass
    enum { MAX_PROBES = 10, RETRY_WAIT = 8 };
    for (int attempt = 0; attempt < MAX_PROBES; ++attempt) {
        *cell = fixed2_cell(route->points[route->current]);
        ivec2_t delta = ivec2_sub(*cell, start);
        if (abs(delta.x) > 1 || abs(delta.y) > 1) {
            // Replan if the next cell is no longer adjacent to the unit.
            if (!reroute(unit, unit->movement.goal)) {
                P_ClearMove(unit);
                return false;
            }
            continue;
        }
        if (free_step(unit, *cell)) {
            return true;
        }
        int resume = route->current + 1;
        while (resume < route->count && !free_step(unit, fixed2_cell(route->points[resume]))) {
            ++resume;
        }
        if (resume == route->count) {
            if (ivec2_equal(start, fixed2_cell(route->points[resume - 1]))) {
                P_ClearMove(unit);
                return false;
            }
            int     dx     = (int)(P_DC_Random() % 3) - 1;
            ivec2_t offset = {dx, (int)(P_DC_Random() % 3) - 1};
            ivec2_t goal   = ivec2_add(fixed2_cell(unit->movement.goal), offset);
            if (!reroute(unit, fixed2_cell_center(goal))) {
                P_ClearMove(unit);
                return false;
            }
            if (ivec2_equal(start, fixed2_cell(unit->movement.goal))) {
                P_ClearMove(unit);
                unit->movement.order_arrived = true;
                // Handle_Block skips pushing a new route only when
                // the random offset itself lands on the current cell.
                // A later terrain correction still consumes a route pop.
                if (ivec2_equal(start, goal)) {
                    DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
                    DC_TickGuard(unit);
                }
                return false;
            }
            continue;
        }
        if (rejoin(unit, zones, resume)) {
            continue;
        }
        mobj_t *blocker = DC_Occupant(*cell, (unit->traits & MF_FLY) != 0, false);
        if (blocker && P_IsAlly(unit, blocker)) {
            // the block handler at 0x41dc42 leaves the direction of the last
            // probe in the push field, ending at the free junction.
            int d = direction(ivec2_sub(fixed2_cell(route->points[resume]), fixed2_cell(route->points[resume - 1])));
            DC_RequestPush(blocker, d > 4 ? d - 1 : d);
        }
        unit->movement.stuck_tics = PUSH_WAIT;
        unit->special.guard_hp    = unit->hp;
        DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
        return false;
    }
    // at 0x41e0b3 the eleventh probe starts a seven-turn sleep
    // with an additional pop, before the next retry
    unit->movement.stuck_tics = RETRY_WAIT;
    unit->special.guard_hp    = unit->hp;
    return false;
}
