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

static int      direction(ivec2_t delta)                                                             {
    return 4 + (delta.x > 0) - (delta.x < 0) + 3 * ((delta.y > 0) - (delta.y < 0));
}

static bool     free_step(const mobj_t *unit, ivec2_t cell)                                          {
    bool    air = (unit->traits & MF_FLY) != 0;
    mobj_t *at  = DC_Occupant(cell, air, false);
    return (!at || at == unit) && !DC_ExitReserved(cell, air);
}

static bool     terrain(const level_t *map, const dc_zones_t *zones, ivec2_t cell)                     {
    if (!L_Contains(map, cell.x, cell.y)) {
        return false;
    }
    if (!zones) {
        return L_IsWalkable(map, cell.x, cell.y);
    }
    uint8_t family = zones->file.bytes[DC_ROUTE_BYTES + L_Index(map, cell.x, cell.y)];
    return family && family != OUTSIDE;
}

// EXP 0x41a2b1, tables 0x49ec70..0x49ed08. Try the two sides first.
// A moving unit or one with a work order keeps its own destination.
bool            DC_Yield(mobj_t *unit, int incoming)                                                {
    static const uint8_t polar[]  = {0, 1, 2, 7, 3, 6, 5, 4};
    static const uint8_t raster[] = {0, 1, 2, 5, 8, 7, 6, 3};
    static const int8_t  prefer[] = {2, -2, 1, -1, 3, -3, 0};
    if ((unsigned)incoming >= sizeof(polar) / sizeof(*polar) || !(unit->traits & MF_MOBILE) || P_HasMoveOrder(unit) || unit->waypoints.count || unit->harvest.phase != HARVEST_PHASE_NONE || unit->capturable || unit->attack.target) {
        return false;
    }
    // a blocked exit requests a push each turn. The guard handles
    // it after object_asleep pops, without interrupting the sleep.
    if (unit->special.guard_wait || unit->special.turning) {
        return false;
    }
    const dc_zones_t *zones = DC_Zones(&level);
    ivec2_t           at    = DC_OccupiedPosition(unit);
    for (size_t i = 0; i < sizeof(prefer) / sizeof(*prefer); ++i) {
        ivec2_t delta = neighbors[raster[(polar[incoming] + prefer[i]) & 7]];
        ivec2_t cell  = ivec2_add(at, delta);
        if (!terrain(&level, zones, cell) || !free_step(unit, cell)) {
            continue;
        }
        if (delta.x && delta.y && !terrain(&level, zones, (ivec2_t){cell.x, at.y}) && !terrain(&level, zones, (ivec2_t){at.x, cell.y})) {
            continue;
        }
        return P_MoveUnitTo(&level, unit, fixed2_cell_center(cell));
    }
    return false;
}

static bool     search(const level_t *map, const dc_zones_t *zones, const mobj_t *unit, ivec2_t goal, bool local, navpath_t *route) {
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
    const uint8_t *family          = zones->file.bytes + DC_ROUTE_BYTES;
    uint8_t        from            = family[source];
    uint8_t        to              = family[target];
    bool           allow[DC_ZONES] = {0};
    if (!from || from == OUTSIDE) {
        return false;
    }
    if (local || !to) {
        memset(allow + 1, 1, sizeof(allow) - 2);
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
                if (type && !(type->traits & MF_FLY) && L_Contains(map, exit.x, exit.y)) {
                    nodes[L_Index(map, exit.x, exit.y)] = (node_t){.stamp = work->stamp, .cost = -1};
                }
            }
            if (other->traits & (MF_NOBLOCKMAP | MF_FLY | MF_MISSILE | MF_LANDMINE)) {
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

bool            DC_PlanRoute(const level_t *map, mobj_t *unit, fixed2_t goal)                         {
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
        if (unit->native_type_id != DC_TYPE_HYYK && unit->special.guard_order == DC_GUARD_APPROACH) {
            unit->special.guard_order = DC_GUARD_IDLE;
        }
        unit->movement.goal  = goal;
        return true;
    }
    wanted.x = SDL_clamp(wanted.x, 0, map->width - 1);
    wanted.y = SDL_clamp(wanted.y, 0, map->height - (air && map->height >= 3 ? 3 : 1));
    ivec2_t chosen = wanted;
    if (air) {
        // aircraft use a direct order and ignore all ground families
        route.complete = true;
    } else if (zones) {
        bool found = terrain(map, zones, chosen);
        for (int r = 1; !found && r < DC_ZONES; ++r) {
            for (int x = wanted.x - r; !found && x <= wanted.x + r; ++x) {
                for (int y = wanted.y - r; y <= wanted.y + r; ++y) {
                    if ((abs(x - wanted.x) == r || abs(y - wanted.y) == r) && terrain(map, zones, (ivec2_t){x, y})) {
                        chosen = (ivec2_t){x, y};
                        found  = true;
                        break;
                    }
                }
            }
        }
        if (!found || !search(map, zones, unit, chosen, false, &route)) {
            return false;
        }
    } else {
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
static bool     rejoin(mobj_t *unit, const dc_zones_t *zones, int resume)                            {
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

bool            DC_NextStep(mobj_t *unit, ivec2_t *cell)                                             {
    const dc_zones_t *zones = DC_Zones(&level);
    navpath_t        *route = &unit->movement.path;
    ivec2_t           start = fixed2_cell(fixed3_xy(unit->core.position));
    if (unit->movement.stuck_tics > 0) {
        --unit->movement.stuck_tics;
        return false;
    }
    if (route->current >= route->count) {
        if (!DC_PlanRoute(&level, unit, unit->movement.goal)) {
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
    enum { MAX_PROBES = 10 };
    for (int attempt = 0; attempt < MAX_PROBES; ++attempt) {
        *cell = fixed2_cell(route->points[route->current]);
        ivec2_t delta = ivec2_sub(*cell, start);
        if (abs(delta.x) > 1 || abs(delta.y) > 1) {
            // an older save can contain a long leg from the shared planner
            if (!DC_PlanRoute(&level, unit, unit->movement.goal)) {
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
            if (unit->harvest.phase != HARVEST_PHASE_NONE) {
                return false;
            }
            if (ivec2_equal(start, fixed2_cell(route->points[resume - 1]))) {
                P_ClearMove(unit);
                return false;
            }
            int     dx     = (int)(P_DC_Random() % 3) - 1;
            ivec2_t offset = {dx, (int)(P_DC_Random() % 3) - 1};
            ivec2_t goal   = ivec2_add(fixed2_cell(unit->movement.goal), offset);
            if (!DC_PlanRoute(&level, unit, fixed2_cell_center(goal))) {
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
        mobj_t *blocker = DC_Occupant(*cell, false, false);
        if (blocker && P_IsAlly(unit, blocker)) {
            int d = direction(ivec2_sub(*cell, start));
            DC_Yield(blocker, d > 4 ? d - 1 : d);
        }
        break;
    }
    unit->movement.stuck_tics = PUSH_WAIT;
    DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
    return false;
}
