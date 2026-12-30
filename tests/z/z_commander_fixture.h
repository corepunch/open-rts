#ifndef __Z_COMMANDER_FIXTURE__
#define __Z_COMMANDER_FIXTURE__

#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) { return rts_fail("z commander", msg); }
static RtsGameModel *load_map(const char *path) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = path};
    if (model && rts_game_model_load(model, &config)) return model;
    rts_game_model_destroy(model);
    return NULL;
}
static RtsGameModel *load(void) { return load_map(NULL); }
static mobj_t *nth(int type, int team, int n) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->type_id == type && !mo->remove && mo->hp > 0 &&
            (team < 0 || mo->team == team) && n-- == 0) return mo;
    }
    return NULL;
}
static bool tick(RtsGameModel *model, int tics) {
    for (int t = 0; t < tics; ++t) if (!rts_tick(model, NULL)) return false;
    return true;
}
static void think(int tics) {
    leveltime += tics;
    mobjlist_t list = P_ListMobjs();
    G_AiInterface()->tactics(&level, 1, list.items, list.count);
    P_FreeMobjList(&list);
}
static zaitask_t *task_of(const mobj_t *mo) {
    zmap_t *map = level.native_data;
    for (int i = 0; i < Z_AI_TASKS; ++i)
        if (map->ai.tasks[i].unit == mo->id) return &map->ai.tasks[i];
    return NULL;
}

#endif
