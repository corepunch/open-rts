#include "engine.h"
#include "info.h"
#include <assert.h>

static mobj_t *other;

static void count_action(mobj_t *actor) {
    assert(actor->thinker.function == P_MobjThinker);
    level.player_resources[0][0]++;
}

static void nested_action(mobj_t *actor) {
    assert(P_SetMobjState(other, 2));
    count_action(actor);
    assert(level.player_resources[0][0] == 2);
    assert(!P_SetMobjState(other, 0));
}

enum {
    PHASE_FIRST_LATE,
    PHASE_REMOVED_LATE,
    PHASE_ORDERED,
    PHASE_ORDINARY,
    PHASE_NEW_ORDINARY,
    PHASE_NEW_LATE,
    PHASE_NEXT_ORDINARY,
    PHASE_ACTOR_COUNT,
};

static mobj_t *removed_late;
static int phase_trace[PHASE_ACTOR_COUNT];
static size_t phase_count;

static mobj_t *phase_actor(int role, unsigned traits) {
    mobj_t *actor = P_SpawnMobj(fixed3_zero(), 1);
    assert(actor);
    actor->traits = traits;
    actor->missile.phase = role;
    return actor;
}

static void phase_action(mobj_t *actor) {
    assert(phase_count < PHASE_ACTOR_COUNT);
    phase_trace[phase_count++] = actor->missile.phase;
    if (actor->missile.phase == PHASE_ORDINARY) {
        P_RemoveMobj(removed_late);
        phase_actor(PHASE_NEW_ORDINARY, 0);
        phase_actor(PHASE_NEW_LATE, MF_LATESTATE);
    } else if (actor->missile.phase == PHASE_FIRST_LATE) {
        phase_actor(PHASE_NEXT_ORDINARY, 0);
    }
}

static void phase_dispatch(void) {
    const state_t states[] = {
        {0}, { .tics = 1, .nextstate = 2 },
        { .tics = -1, .action = phase_action },
    };
    const mobjinfo_t info[] = {{0}, { .spawnstate = 1, .spawnhealth = 1 }};
    const gameinfo_t game = {
        .states = states, .state_count = 3,
        .mobjinfo = info, .mobj_type_count = 2,
    };
    gameinfo = &game;
    P_InitThinkers();
    phase_actor(PHASE_FIRST_LATE, MF_LATESTATE);
    removed_late = phase_actor(PHASE_REMOVED_LATE, MF_LATESTATE);
    mobj_t *ordered = phase_actor(PHASE_ORDERED, MF_ORDEREDSTATE);
    phase_actor(PHASE_ORDINARY, 0);

    P_RunThinkers();
    const int expected[] = {
        PHASE_ORDINARY, PHASE_NEW_ORDINARY, PHASE_FIRST_LATE, PHASE_NEW_LATE,
    };
    assert(phase_count == sizeof(expected) / sizeof(*expected));
    for (size_t i = 0; i < phase_count; ++i) assert(phase_trace[i] == expected[i]);
    assert(removed_late->remove && !removed_late->thinker.function);
    assert(ordered->core.state_id == 1 && ordered->core.tics == 1);
    assert(P_TickMobjState(ordered));
    assert(phase_count == 5 && phase_trace[4] == PHASE_ORDERED);
    P_RunThinkers();
    assert(phase_count == 6 && phase_trace[5] == PHASE_NEXT_ORDINARY);
    P_FreeLevel(&level);
}

int main(void) {
    const state_t states[] = {
        {0}, { .tics = -1, .action = nested_action },
        { .tics = -1, .action = count_action },
    };
    const mobjinfo_t info[] = {{0}, { .spawnstate = 1 }};
    const gameinfo_t game = {
        .states = states, .state_count = 3,
        .mobjinfo = info, .mobj_type_count = 2,
    };
    gameinfo = &game;
    P_InitThinkers();
    mobj_t *actor = P_SpawnMobj(fixed3_zero(), 1);
    other = P_SpawnMobj(fixed3_zero(), 1);
    assert(actor && other && level.player_resources[0][0] == 0);
    assert(P_SetMobjState(actor, 1));
    assert(level.player_resources[0][0] == 2 && other->remove);
    P_FreeLevel(&level);
    assert(!level.player_resources[0][0]);
    assert(thinkercap.next == &thinkercap);
    phase_dispatch();
    return 0;
}
