#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "dc_local.h"
#include <assert.h>

static void align_for_release(mobj_t *ship, ivec2_t exit) {
    ship->movement.goal = fixed2_cell_center(exit);
    assert(P_SetMobjState(ship, S_SHIP_ALIGN_WAIT));
}

static void ordered_releases(void) {
    const ivec2_t shared = {4, 4};
    const ivec2_t separate = {10, 10};
    const DropshipPayload cargo = {DC_TYPE_TROOPER, 1};
    level = (level_t){.width = 16, .height = 16};
    size_t cells = (size_t)level.width * level.height;
    level.blocked = malloc(cells);
    assert(level.blocked);
    memset(level.blocked, 1, cells);
    level.blocked[L_Index(&level, shared.x, shared.y)] = 0;

    /* Insert team 1 first to distinguish city order from thinker order. */
    mobj_t *second = DC_StartDropship(1, shared, &cargo, 1);
    mobj_t *first = DC_StartDropship(0, shared, &cargo, 1);
    mobj_t *third = DC_StartDropship(0, separate, &cargo, 1);
    mobj_t *blocker = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(shared), 0), MT_TROOPER);
    assert(first && second && third && blocker);
    align_for_release(first, shared);
    align_for_release(second, shared);
    DC_ReleaseUnits();
    assert(first->core.state_id == S_SHIP_RELEASE && second->core.state_id == S_SHIP_RELEASE);
    assert(first->drop.released_count == 0 && second->drop.released_count == 0);
    assert(first->drop.payload[0].count == 1 && second->drop.payload[0].count == 1);

    P_RemoveMobj(blocker);
    level.blocked[L_Index(&level, separate.x, separate.y)] = 0;
    align_for_release(third, separate);
    DC_ReleaseUnits();
    mobj_t *shared_cargo = DC_Occupant(shared, false, false);
    mobj_t *separate_cargo = DC_Occupant(separate, false, false);
    assert(shared_cargo && shared_cargo->owner == 0 && shared_cargo->type_id == MT_TROOPER);
    assert(separate_cargo && separate_cargo->owner == 0 && separate_cargo->type_id == MT_TROOPER);
    assert(shared_cargo->id < separate_cargo->id);
    assert(first->drop.released_count == 1 && third->drop.released_count == 1);
    assert(second->drop.released_count == 0 && second->drop.payload[0].count == 1);

    P_RemoveMobj(shared_cargo);
    DC_ReleaseUnits();
    shared_cargo = DC_Occupant(shared, false, false);
    assert(shared_cargo && shared_cargo->owner == 1 && shared_cargo->type_id == MT_TROOPER);
    assert(second->drop.released_count == 1 && second->drop.payload_index == 1);

    uint32_t last_id = level.next_mobj_id;
    for (int turn = 0; turn <= DC_SHIP_TURNS; ++turn) DC_ReleaseUnits();
    assert(first->remove && second->remove && third->remove);
    assert(level.next_mobj_id == last_id);
    P_RunThinkers();
    mobjlist_t objects = P_ListMobjs();
    assert(objects.count == 2);
    assert(objects.items[0] == separate_cargo && objects.items[1] == shared_cargo);
    P_FreeMobjList(&objects);
    P_FreeLevel(&level);
}

static void flight_capacity(void) {
    const ivec2_t exit = {4, 4};
    const DropshipPayload cargo = {DC_TYPE_TROOPER, 1};
    level = (level_t){.width = 16, .height = 16};
    mobj_t *first = DC_StartDropship(0, exit, &cargo, 1);
    assert(first);
    for (int slot = 1; slot < DC_SHIP_LIMIT; ++slot) assert(DC_StartDropship(0, exit, &cargo, 1));
    uint32_t last_id = level.next_mobj_id;
    unsigned random = level.random_index;
    assert(!DC_StartDropship(0, exit, &cargo, 1));
    assert(level.next_mobj_id == last_id && level.random_index == random);
    assert(DC_StartDropship(1, exit, &cargo, 1));

    P_RemoveMobj(first);
    mobj_t *replacement = DC_StartDropship(0, exit, &cargo, 1);
    assert(replacement && replacement != first && replacement->id > last_id);
    assert(!DC_StartDropship(0, exit, &cargo, 1));
    P_RunThinkers();
    mobjlist_t objects = P_ListMobjs();
    assert(objects.count == DC_SHIP_LIMIT + 1);
    P_FreeMobjList(&objects);
    P_FreeLevel(&level);
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    level = (level_t){ .width = 16, .height = 16 };
    level.mission = load_mission("missing-mission.map");
    level.destroy_mission = destroy_mission;
    assert(level.mission);
    mobj_t *removed = P_SpawnMobj(fixed3_zero(), 0);
    assert(removed);
    P_RemoveMobj(removed);
    DropshipPayload payload[] = { { .type = 0, .count = 2 }, { .type = 2, .count = 1 } };
    assert(DC_StartDropship(0, (ivec2_t){4, 4}, payload, 2));
    mobj_t *ship = (mobj_t *)thinkercap.prev;
    payload[0].count = 99;
    P_Ticker();
    assert(thinkercap.next == &ship->thinker);
    assert(ship->drop.payload[0].count == 2);
    for (int i = 0; i < 1000; ++i) P_Ticker();
    mobjlist_t objects = P_ListMobjs();
    assert(objects.count == 3);
    assert(objects.items[0]->type_id == MT_TROOPER && objects.items[1]->type_id == MT_TROOPER);
    assert(objects.items[2]->type_id == MT_REAPER);
    assert(mission_get_state(level.mission) == MISSION_ACTIVE);
    P_FreeMobjList(&objects);
    P_FreeLevel(&level);
    assert(!level.mission && thinkercap.next == &thinkercap);
    ordered_releases();
    flight_capacity();
    return 0;
}
