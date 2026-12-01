#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

bool W2_BoardOrder(mobj_t *unit, mobj_t *ship) {
    if (!unit || !ship || unit->remove || ship->remove || unit->hp <= 0 || ship->hp <= 0 ||
        unit->transport.boarded) return false;
    W2_InterruptHarvest(unit); W2_InterruptBuild(unit); W2_InterruptRepair(unit);
    unit->harvest.phase = HARVEST_PHASE_NONE;
    unit->w2.cast.spell = 0;
    unit->w2.stand_ground = false;
    return P_BoardOrder(unit, ship);
}

int W2_PassengerIds(const mobj_t *ship, uint32_t *ids, int max) {
    return P_PassengerIds(ship, ids, max);
}

bool W2_UnloadOrder(mobj_t *ship, fixed2_t goal) { return P_UnloadOrder(ship, goal); }

bool W2_UnloadPassengerOrder(mobj_t *ship, uint32_t passenger, fixed2_t goal) {
    return P_UnloadPassengerOrder(ship, passenger, goal);
}

bool W2_TickTransport(mobj_t *unit) { return P_TickTransport(unit); }
