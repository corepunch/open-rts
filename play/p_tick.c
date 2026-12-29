#include "engine.h"
#include <stdlib.h>

level_t level;
thinker_t thinkercap;
int leveltime;

void P_InitThinkers(void) {
    thinkercap.prev = thinkercap.next = &thinkercap;
    leveltime = 0;
    level.random_index = 0;
}

void P_AddThinker(thinker_t *thinker) {
    if (!thinkercap.next) P_InitThinkers();
    thinker->prev = thinkercap.prev;
    thinker->next = &thinkercap;
    thinkercap.prev->next = thinker;
    thinkercap.prev = thinker;
    if (gameinfo && gameinfo->thinker_index) gameinfo->thinker_index->add(thinker);
}

void P_RemoveThinker(thinker_t *thinker) {
    thinker->function = NULL;
}

void P_RemoveMobj(mobj_t *mobj) {
    if (!mobj) return;
    mobj->remove = true;
    P_RemoveThinker(&mobj->thinker);
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *other = (mobj_t *)th;
        if (other->attack.target == mobj) other->attack.target = NULL;
        if (other->target == mobj) other->target = NULL;
        if (other->harvest.base == mobj) other->harvest.base = NULL;
    }
}

static void free_thinker(thinker_t *thinker) {
    thinker->prev->next = thinker->next;
    thinker->next->prev = thinker->prev;
    S_UnlinkMobj((mobj_t *)thinker);
    P_FreeMobjProduction((mobj_t *)thinker);
    free(thinker);
}

/* Late impacts see the completed world step. Borrow the first matching
 * link until the end of this tick. Removal is deferred until the next
 * pass, and a world without late actors incurs no additional scan. */
static thinker_t *run_thinkers(void) {
    if (!thinkercap.next) P_InitThinkers();
    thinker_t *late = &thinkercap;
    const thinkerindex_t *index = gameinfo ? gameinfo->thinker_index : NULL;
    if (index) index->begin();
    int slot = 0;
    thinker_t *th = thinkercap.next;
    while (th != &thinkercap) {
        if (!th->function) {
            thinker_t *next = th->next;
            if (index) index->relink(slot++, NULL);
            free_thinker(th);
            th = next;
        } else {
            mobj_t *actor = (mobj_t *)th;
            if (actor->traits & MF_LATESTATE) {
                if (late == &thinkercap) late = th;
            } else {
                th->function(actor);
            }
            if (index) index->relink(slot++, th);
            th = th->next;
        }
    }
    if (index) index->end();
    return late;
}

static void run_late_states(thinker_t *th) {
    for (; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (th->function && (actor->traits & MF_LATESTATE)) th->function(actor);
    }
}

void P_RunThinkers(void) {
    run_late_states(run_thinkers());
}

void P_FreeThinkers(void) {
    while (thinkercap.next && thinkercap.next != &thinkercap)
        free_thinker(thinkercap.next);
    P_InitThinkers();
}

mobjlist_t P_ListMobjs(void) {
    mobjlist_t list = {0};
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *mobj = (mobj_t *)th;
        if (!mobj->remove) list.count++;
    }
    if (!list.count) return list;
    list.items = malloc((size_t)list.count * sizeof(*list.items));
    if (!list.items) { list.count = 0; return list; }
    int i = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mobj = (mobj_t *)th;
        if (!mobj->remove) list.items[i++] = mobj;
    }
    return list;
}

void P_FreeMobjList(mobjlist_t *list) {
    free(list->items);
    *list = (mobjlist_t){0};
}

void P_VisitLiveActors(thinker_t *last, actionf_p1 action) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (th->function && !actor->remove && actor->hp > 0 && !(actor->traits & MF_LATESTATE))
            action(actor);
        if (th == last) break;
    }
}

thinker_t *P_BeginWorldTic(void) {
    P_SyncBuildingBlocking();
    P_NavRunPlans(&level);
    /* run world-turn orders before visiting individual thinkers */
    int64_t before = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t clock  = ((int64_t)leveltime + 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    // world-turn sight checks use the new lighting weight
    daylight_t *day = &level.daylight;
    if (clock != before && day->duration > 0) {
        if (++day->tics > day->duration) {
            day->tics  = 0;
            day->phase = !day->phase;
        }
        if (day->transition > 0 && day->tics <= day->transition) {
            int weight = (int)((int64_t)day->tics * 256 / day->transition);
            day->weight = day->phase ? weight : 256 - weight;
        } else {
            day->weight = day->phase ? 256 : 0;
        }
    }
    if (clock != before) {
        G_ClockBegin(clock);
    }
    thinker_t *late = run_thinkers();
    /* A cast issued by the AI after movement belongs to this tic even
     * when it creates the first late actor. Remember its predecessor. */
    thinker_t *before_late = late->prev;
    P_SyncDepositStructures(&level);
    P_SeparateUnits(&level);
    G_ClockEnd(before, clock);
    if (clock != before && gameinfo && gameinfo->missile_steps) {
        P_RunMissiles(gameinfo->missile_steps);
    }
    leveltime++;
    return before_late;
}

void P_FinishWorldTic(thinker_t *before_late) {
    if (gameinfo && gameinfo->finish_contacts) gameinfo->finish_contacts(thinkercap.prev);
    run_late_states(before_late->next);
}

void P_Ticker(void) {
    P_FinishWorldTic(P_BeginWorldTic());
}
