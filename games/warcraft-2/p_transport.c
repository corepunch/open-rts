#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <stdlib.h>

/* the carrier's simulation point is one tile, while the pathfinder
 * reserves a 2 by 2 block. Accept the first beach cell under that block. */
static bool coast(irect_t hull, ivec2_t *cell) {
    for (int y = hull.y; y < hull.y + hull.h; ++y) {
        for (int x = hull.x; x < hull.x + hull.w; ++x) {
            if (L_Contains(&level, x, y) && level.cell_terrain && level.cell_terrain[L_Index(&level, x, y)] == 3) {
                *cell = (ivec2_t){x, y};
                return true;
            }
        }
    }
    return false;
}

/* 0x43a78 checks movement masks and even anchors for sea and air. Keep
 * the entire navigation footprint free for a ship taking its first step. */
static bool open_exit(const mobj_t *unit, const mobj_t *source, ivec2_t cell) {
    int  domain = mobjinfo[unit->type_id].w2.domain;
    int  size   = domain == W2_DOMAIN_LAND ? 1 : 2;
    bool air    = domain == W2_DOMAIN_AIR;
    if (size == 2 && ((cell.x | cell.y) & 1)) {
        return false;
    }
    if (!L_Contains(&level, cell.x, cell.y) || !L_Contains(&level, cell.x + size - 1, cell.y + size - 1)) {
        return false;
    }
    if (!air) {
        for (int y = cell.y; y < cell.y + size; ++y) {
            for (int x = cell.x; x < cell.x + size; ++x) {
                if (L_MoveSpeed(&level, domain == W2_DOMAIN_SEA ? 2 : 1, x, y) <= 0) {
                    return false;
                }
            }
        }
    }
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *other = (const mobj_t *)th;
        if (th->function != P_MobjThinker || other == unit || other == source || other->remove || other->hp <= 0 || (other->traits & MF_NOBLOCKMAP) || !!(other->traits & MF_FLY) != air) {
            continue;
        }
        irect_t area = P_MobjCells(other);
        if (area.x < cell.x + size && cell.x < area.x + area.w && area.y < cell.y + size && cell.y < area.y + area.h) {
            return false;
        }
    }
    return true;
}

/* 0x1163c starts on the side facing the next destination. New units
 * and passengers use the source origin, so their first step is south.
 * The last leg includes the next ring's first cell. */
static bool search(const mobj_t *source, const mobj_t *unit, irect_t area, ivec2_t toward, int limit, const uint16_t *regions, ivec2_t *out) {
    static const ivec2_t step[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    if (!L_Contains(&level, area.x, area.y)) {
        return false;
    }
    int  region = regions ? regions[L_Index(&level, area.x, area.y)] : 0;
    bool right  = toward.x >= area.x + area.w;
    bool bottom = toward.y >= area.y + area.h;
    bool middle = toward.x > area.x && !right;
    int  first  = middle ? 0 : bottom ? 3 : 1;
    int  turn   = (middle || right) != bottom ? 1 : -1;
    for (int r = 1; area.w + 2 * (r - 1) < limit; ++r) {
        ivec2_t at = {right ? area.x + area.w + r - 1 : area.x - r, bottom ? area.y + area.h + r - 1 : area.y - r};
        int     dir = first;
        for (int side = 0; side < 4; ++side, dir = (dir + turn + 4) % 4) {
            int length = (dir & 1 ? area.h : area.w) + 2 * r - 1 + (side == 3);
            for (int i = 0; i < length; ++i) {
                at = ivec2_add(at, step[dir]);
                if (!L_Contains(&level, at.x, at.y)) {
                    continue;
                }
                int index = L_Index(&level, at.x, at.y);
                if (regions && regions[index] != region) {
                    continue;
                }
                if (unit ? open_exit(unit, source, at) : level.cell_terrain[index] == 3 && L_MoveSpeed(&level, 4, at.x, at.y) > 0) {
                    *out = at;
                    return true;
                }
            }
        }
    }
    return false;
}

/* preview the same landing before the AI commits to the trip */
bool        w2_landing_bay(const mobj_t *ship, ivec2_t node, const mobj_t *passenger, ivec2_t *cell) {
    const w2_pud_t *pud    = level.native_data;
    isize2_t        size   = ship->info->footprint;
    irect_t         hull   = {node.x - size.w / 2, node.y - size.h / 2, size.w, size.h};
    ivec2_t         anchor = {0};
    return coast(hull, &anchor) && search(ship, passenger, (irect_t){anchor.x, anchor.y, 1, 1}, anchor, 6, pud ? pud->regions : NULL, cell);
}

bool        w2_exit_toward(const mobj_t *unit, const mobj_t *source, ivec2_t toward, fixed2_t *out) {
    if (!unit || !source || !out || !unit->type_id || unit->type_id > W2_TYPE_COUNT) {
        return false;
    }
    ivec2_t cell = {0};
    if (P_IsTransport(source)) {
        ivec2_t node = P_NavNodeAt(&level, P_MobjMoveClass(source), fixed3_xy(source->core.position));
        if (!w2_landing_bay(source, node, unit, &cell)) {
            return false;
        }
    } else if (!search(source, unit, P_MobjCells(source), toward, 12, NULL, &cell)) {
        return false;
    }
    fixed_t half = mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_LAND ? FIXED_ONE / 2 : FIXED_ONE;
    *out = (fixed2_t){FIXED_FROM_INT(cell.x) + half, FIXED_FROM_INT(cell.y) + half};
    return true;
}

bool        W2_ExitPoint(const mobj_t *unit, const mobj_t *source, fixed2_t *out) {
    return w2_exit_toward(unit, source, (ivec2_t){0}, out);
}

/* 0x3085c traces from the inland click back towards the transport.
 * If the last dry cell is on a different island, look around the click. */
ivec2_t     w2_landing_cell(const mobj_t *ship, ivec2_t goal) {
    if (!level.cell_terrain || !L_Contains(&level, goal.x, goal.y)) {
        return goal;
    }
    int tile = L_Index(&level, goal.x, goal.y);
    if (level.cell_terrain[tile] == 1 || level.cell_terrain[tile] == 3) {
        return goal;
    }
    const w2_pud_t *pud     = level.native_data;
    const uint16_t *regions = pud ? pud->regions : NULL;
    irect_t         from    = P_MobjCells(ship);
    ivec2_t         at      = goal;
    if (L_Contains(&level, from.x, from.y)) {
        int origin = L_Index(&level, from.x, from.y);
        if (level.cell_terrain[origin] == 1) {
            ivec2_t delta = {from.x - goal.x, from.y - goal.y};
            int     major = abs(delta.x) > abs(delta.y) ? abs(delta.x) : abs(delta.y);
            int     error = major > 1 ? major / 2 : 1;
            for (int i = 0; i < major; ++i) {
                ivec2_t next  = ivec2_add(at, w2_line_step(delta, &error));
                int     index = L_Index(&level, next.x, next.y);
                if (level.cell_terrain[index] == 1 && (!regions || regions[index] == regions[origin])) {
                    break;
                }
                at = next;
            }
            int index = L_Index(&level, at.x, at.y);
            if (level.cell_terrain[index] == 3 && L_MoveSpeed(&level, 4, at.x, at.y) > 0 && (!regions || regions[index] == regions[tile])) {
                return at;
            }
        }
    }
    search(ship, NULL, (irect_t){goal.x, goal.y, 1, 1}, goal, 8, regions, &at);
    return at;
}

fixed2_t    w2_transport_goal(const mobj_t *ship, fixed2_t goal) {
    if (!P_IsTransport(ship)) {
        return goal;
    }
    int     cls  = P_MobjMoveClass(ship);
    ivec2_t cell = w2_landing_cell(ship, fixed2_cell(goal));
    ivec2_t node = P_NavNodeAt(&level, cls, goal);
    if (L_Contains(&level, cell.x, cell.y) && level.cell_terrain && level.cell_terrain[L_Index(&level, cell.x, cell.y)] == 3) {
        /* choose a reachable hull position covering the CD anchor */
        ivec2_t from = P_NavNodeAt(&level, cls, fixed3_xy(ship->core.position));
        for (int i = 0; i < 4; ++i) {
            ivec2_t candidate = {cell.x + (i & 1), cell.y + (i >> 1)};
            if (P_NavReachable(&level, cls, from, candidate)) {
                node = candidate;
                break;
            }
        }
    }
    return P_NavNodePoint(&level, cls, node);
}

/* pair boarding with a pickup order as in Stratagus. Keep an accessible
 * berth, otherwise find the closest point connected to both actors. */
static void meet_passenger(const mobj_t *unit, mobj_t *ship) {
    if (ship->owner != unit->owner || ship->transport.unloading || ship->w2.ferry.phase || P_HasMoveOrder(ship)) {
        return;
    }
    isize2_t foot = ship->info->footprint;
    irect_t  hull = P_MobjCells(ship);
    if (w2_site_reachable(unit, (ivec2_t){hull.x, hull.y}, foot)) {
        return;
    }
    /* use the two cached navigation layers throughout the search. Rechecking
     * the terrain arrays for every candidate is quadratic in the map area. */
    int             cls    = P_MobjMoveClass(ship);
    ivec2_t         from   = P_NavNodeAt(&level, cls, fixed3_xy(ship->core.position));
    ivec2_t         inland = fixed2_cell(fixed3_xy(unit->core.position));
    const uint16_t *sea    = P_NavRegions(&level, cls);
    const uint16_t *land   = P_NavRegions(&level, P_MobjMoveClass(unit));
    if (!land || !sea || !L_Contains(&level, from.x, from.y) || !L_Contains(&level, inland.x, inland.y)) {
        return;
    }
    uint16_t water = sea[L_Index(&level, from.x, from.y)];
    uint16_t home  = land[L_Index(&level, inland.x, inland.y)];
    if (!water || !home) {
        return;
    }
    ivec2_t best  = from;
    int     score = INT32_MAX;
    for (int y = 0; y < level.height; ++y) {
        for (int x = 0; x < level.width; ++x) {
            ivec2_t node  = {x, y};
            ivec2_t delta = ivec2_sub(node, inland);
            int     d     = delta.x * delta.x + delta.y * delta.y;
            if (d >= score || sea[L_Index(&level, x, y)] != water) {
                continue;
            }
            /* a navigable hull contains only water and coast. Dry land
             * in this rectangle is necessarily on its outer ring. */
            irect_t ring = {x - foot.w / 2 - 1, y - foot.h / 2 - 1, foot.w + 2, foot.h + 2};
            if (w2_region_touches(land, home, ring)) {
                best  = node;
                score = d;
            }
        }
    }
    if (score < INT32_MAX && P_MoveUnitTo(&level, ship, P_NavNodePoint(&level, cls, best))) {
        w2_end_march(ship, TC_BOARD);
    }
}

bool        W2_BoardOrder(mobj_t *unit, mobj_t *ship) {
    if (!P_BoardOrder(unit, ship)) {
        return false;
    }
    W2_InterruptHarvest(unit);
    W2_InterruptBuild(unit);
    W2_InterruptRepair(unit);
    w2_end_march(unit, TC_BOARD);
    unit->harvest.base    = NULL;
    unit->harvest.target  = -1;
    unit->harvest.phase   = HARVEST_PHASE_NONE;
    unit->w2.cast.spell   = 0;
    unit->w2.stand_ground = false;
    meet_passenger(unit, ship);
    return true;
}

/* the slot lives on the passenger alongside its saved carrier ID.
 * Zero in older snapshots gives the next available slot in list order. */
void        W2_Seats(const mobj_t *ship, mobj_t **slots) {
    for (int i = 0; i < W2_SEATS; ++i) {
        slots[i] = NULL;
    }
    for (thinker_t *th = thinkercap.next; ship && th && th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || !unit->transport.boarded || unit->transport.carrier != ship->id) {
            continue;
        }
        int seat = unit->w2.seat - 1;
        if (seat < 0 || seat >= W2_SEATS || slots[seat]) {
            seat = 0;
            while (seat < W2_SEATS && slots[seat]) {
                ++seat;
            }
        }
        if (seat < W2_SEATS) {
            slots[seat] = unit;
        }
    }
}

int         W2_PassengerIds(const mobj_t *ship, uint32_t *ids, int max) {
    mobj_t *slots[W2_SEATS];
    int     count = 0;
    W2_Seats(ship, slots);
    for (int i = 0; i < W2_SEATS; ++i) {
        if (slots[i]) {
            if (ids && count < max) {
                ids[count] = slots[i]->id;
            }
            ++count;
        }
    }
    return count;
}

bool        W2_UnloadOrder(mobj_t *ship, fixed2_t goal) {
    return P_UnloadOrder(ship, w2_transport_goal(ship, goal));
}

bool        W2_UnloadPassengerOrder(mobj_t *ship, uint32_t passenger, fixed2_t goal) {
    return P_UnloadPassengerOrder(ship, passenger, w2_transport_goal(ship, goal));
}

bool        W2_TickTransport(mobj_t *unit) {
    return P_TickTransport(unit);
}
