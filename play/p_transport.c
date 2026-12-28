#include "engine.h"
#include "info.h"
#ifdef RTS_MODULE_WARCRAFT_2
#include "warcraft-2.h"
#endif

bool P_IsTransport(const mobj_t *unit) {
    return unit && unit->info && unit->info->transport_capacity > 0;
}

int P_PassengerCount(const mobj_t *carrier) {
    int count = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && !u->remove && u->hp > 0 &&
            u->transport.boarded && u->transport.carrier == carrier->id) ++count;
    }
    return count;
}

int P_PassengerIds(const mobj_t *carrier, uint32_t *ids, int max) {
    int count = 0;
    if (!carrier) return 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function != P_MobjThinker || u->remove || u->hp <= 0 ||
            !u->transport.boarded || u->transport.carrier != carrier->id) continue;
        if (ids && count < max) ids[count] = u->id;
        ++count;
    }
    return count;
}

static bool can_board(const mobj_t *passenger, const mobj_t *carrier) {
    if (!passenger || !carrier || passenger->remove || carrier->remove ||
        passenger->hp <= 0 || carrier->hp <= 0 ||
        !(passenger->traits & MF_MOBILE) ||
        !carrier->info || !carrier->info->transport_capacity) return false;
    if (passenger->owner != carrier->owner && !P_IsAlly(passenger, carrier))
        return false;
    if (P_PassengerCount(carrier) >= carrier->info->transport_capacity)
        return false;
    if (gameinfo && gameinfo->can_board && !gameinfo->can_board(passenger, carrier))
        return false;
    return true;
}

bool P_BoardOrder(mobj_t *passenger, mobj_t *carrier) {
    if (!can_board(passenger, carrier) || passenger->transport.boarded) return false;
    P_ClearMove(passenger);
    passenger->attack.target = NULL;
    passenger->waypoints = (waypoints_t){0};
    passenger->transport.carrier = carrier->id;
    return true;
}

bool P_FindUnloadBay(mobj_t *passenger, const mobj_t *carrier, fixed2_t *bay) {
#ifdef RTS_MODULE_WARCRAFT_2
    return W2_ExitPoint(passenger, carrier, bay);
#else
    isize2_t foot = carrier->info ? carrier->info->footprint : (isize2_t){0, 0};
    if (foot.w <= 0) foot.w = 1;
    if (foot.h <= 0) foot.h = 1;
    ivec2_t origin = fixed2_foot_origin_cell(fixed3_xy(carrier->core.position), foot);
    for (int y = -1; y <= foot.h; ++y) for (int x = -1; x <= foot.w; ++x) {
        if (x >= 0 && x < foot.w && y >= 0 && y < foot.h) continue;
        fixed2_t at = fixed2_cell_center(ivec2_add(origin, (ivec2_t){x, y}));
        if (!P_CheckPosition(&level, passenger, at)) continue;
        bool occupied = false;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *other = (mobj_t *)th;
            if (th->function != P_MobjThinker || other == passenger || other == carrier ||
                other->remove || other->hp <= 0 ||
                (other->traits & (MF_FLY | MF_NOBLOCKMAP))) continue;
            fixed_t radius = P_MobjRadius(passenger) + P_MobjRadius(other);
            if (fixed2_distance_squared64(at, fixed3_xy(other->core.position)) < fixed_sq64(radius)) {
                occupied = true; break;
            }
        }
        if (!occupied) { *bay = at; return true; }
    }
    return false;
#endif
}

static bool start_unload(mobj_t *carrier, fixed2_t goal, uint32_t passenger) {
    if (!carrier || !carrier->info || !carrier->info->transport_capacity ||
        !P_PassengerCount(carrier)) return false;
    if (!P_MoveUnitTo(&level, carrier, goal)) return false;
    carrier->transport.unloading = true;
    carrier->transport.unload_one = passenger;
    return true;
}

bool P_UnloadOrder(mobj_t *carrier, fixed2_t goal) {
    return start_unload(carrier, goal, 0);
}

bool P_UnloadPassengerOrder(mobj_t *carrier, uint32_t passenger, fixed2_t goal) {
    const mobj_t *unit = passenger ? P_MobjById(passenger) : NULL;
    if (!unit || !carrier || unit->remove || unit->hp <= 0 ||
        !unit->transport.boarded || unit->transport.carrier != carrier->id)
        return false;
    return start_unload(carrier, goal, passenger);
}

static void embark(mobj_t *passenger, const mobj_t *carrier) {
#ifdef RTS_MODULE_WARCRAFT_2
    /* 0x43d54 fills the first vacant slot, including gaps left by selective unloading */
    mobj_t *slots[W2_SEATS];
    W2_Seats(carrier, slots);
    for (int i = 0; i < W2_SEATS; ++i) {
        if (!slots[i]) {
            passenger->w2.seat = i + 1;
            break;
        }
    }
#endif
    P_ClearMove(passenger);
    passenger->transport.boarded = true;
    P_MobjSetSelected(passenger, false);
    P_MobjSetHidden(passenger, true);
    passenger->traits &= ~(MF_MOBILE | MF_SELECTABLE | MF_RENDERABLE);
    passenger->traits |= MF_NOBLOCKMAP;
    passenger->core.position = carrier->core.position;
}

static void disembark(mobj_t *passenger, fixed2_t at) {
#ifdef RTS_MODULE_WARCRAFT_2
    passenger->w2.seat = 0;
#endif
    passenger->transport.carrier = 0;
    passenger->transport.boarded = false;
    passenger->core.position = fixed3_from_fixed2(at, 0);
    passenger->traits = passenger->info->traits;
    P_MobjSetHidden(passenger, false);
    int spawn = gameinfo ? gameinfo->mobjinfo[passenger->type_id].spawnstate : 0;
    P_SetMobjState(passenger, spawn);
}

void P_InterruptBoarding(mobj_t *unit) {
    if (!unit->transport.boarded)
        unit->transport.carrier = 0;
}

bool P_TickTransport(mobj_t *unit) {
    if (unit->transport.carrier) {
        mobj_t *carrier = P_MobjById(unit->transport.carrier);
        if (unit->transport.boarded) {
            if (!carrier) {
                if (gameinfo && gameinfo->on_carrier_lost)
                    gameinfo->on_carrier_lost(unit, NULL);
                else {
                    P_DamageMobj(unit, NULL, unit->hp);
                    P_RemoveMobj(unit);
                }
            } else
                unit->core.position = carrier->core.position;
            return true;
        }
        if (!can_board(unit, carrier)) {
            unit->transport.carrier = 0;
            P_ClearMove(unit);
            return false;
        }
#ifdef RTS_MODULE_WARCRAFT_2
        /* 0x21a30 measures each axis from the carrier's anchor. The
         * slot handoff at 0x43d54 waits until the ship is stationary. */
        irect_t from = P_MobjCells(unit);
        irect_t ship = P_MobjCells(carrier);
        bool    near = abs(from.x - ship.x) <= 2 && abs(from.y - ship.y) <= 2;
        /* the hull may still be offshore. Approach once the ship has
         * docked so an empty ring of water cannot cancel the pickup. */
        if (carrier->transport.unloading || P_HasMoveOrder(carrier)) {
            if (near) {
                P_ClearMove(unit);
            }
            return false;
        }
#else
        bool near = P_CellDistance(unit, carrier) <= 1;
#endif
        if (near) {
            embark(unit, carrier);
            return true;
        }
        if (!P_HasMoveOrder(unit)) {
            isize2_t foot = carrier->info ? carrier->info->footprint : (isize2_t){0, 0};
            if (foot.w <= 0) foot.w = 1;
            if (foot.h <= 0) foot.h = 1;
            ivec2_t cell = fixed2_foot_origin_cell(fixed3_xy(carrier->core.position), foot);
            fixed2_t bay;
            if (!P_ApproachFootprint(unit, cell, foot, &bay) ||
                !P_MoveUnitTo(&level, unit, bay))
                unit->transport.carrier = 0;
        }
    }
    if (unit->transport.unloading && !P_HasMoveOrder(unit)) {
#ifdef RTS_MODULE_WARCRAFT_2
        /* 0x21cd8 visits the six slots from the last to the first */
        mobj_t *slots[W2_SEATS];
        W2_Seats(unit, slots);
        for (int i = W2_SEATS - 1; i >= 0; --i) {
            mobj_t *passenger = slots[i];
            if (!passenger) {
                continue;
            }
#else
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *passenger = (mobj_t *)th;
            if (th->function != P_MobjThinker || passenger->remove || passenger->hp <= 0 ||
                !passenger->transport.boarded || passenger->transport.carrier != unit->id)
                continue;
#endif
            if (unit->transport.unload_one && passenger->id != unit->transport.unload_one)
                continue;
            fixed2_t bay;
            if (!P_FindUnloadBay(passenger, unit, &bay)) continue;
            disembark(passenger, bay);
        }
        unit->transport.unloading = false;
        unit->transport.unload_one = 0;
    }
    return false;
}
