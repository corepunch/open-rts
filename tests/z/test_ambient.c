#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c,"Z ambient inhabitants",#c)

static zambientview_t collect(void) {
    zambientview_t view = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker) Z_IndexAmbient(&view, (mobj_t *)th);
    return view;
}

/* Slot-ordered checksum of the same fields extracted from each occupied
 * ZED record. No runtime object IDs, padding or palette data. */
static uint32_t snapshot(const zambientview_t *view) {
    uint32_t sum = 0;
    for (int i = 0; i < view->end; ++i) {
        const mobj_t *actor = view->slots[i];
        if (!actor || actor->remove) continue;
        const zinhabitant_t *a = &actor->z.inhabitant;
        const unsigned values[] = {i + 1, a->x, a->y, a->home_x, a->home_y, a->delay, a->species,
            a->facing, a->pose, a->frame, a->timer, a->distance, a->grace, a->pause, a->flags};
        for (size_t j = 0; j < sizeof(values) / sizeof(*values); ++j) sum = sum * 33 + values[j];
    }
    return sum;
}

static int retail_start(void) {
    zmap_t *map = level.native_data;
    zambientview_t view = collect();
    CHECK(view.house_count == 15 && view.end >= 60 && view.end <= 90);
    for (int i = 0; i < view.end; ++i) {
        CHECK(view.slots[i] && !(view.slots[i]->traits & MF_RENDERABLE));
        CHECK(G_SavedObjectValid(view.slots[i]));
        P_RemoveMobj(view.slots[i]);
    }
    /* LEVEL01, same seed at 0x87475. Before the isolated 0x88c17 calls,
     * restore the seed captured at the first live 0x150a4 call. */
    map->combat_seed = 0x4d3c;
    int count = Z_PopulateHouses();
    view = collect();
    CHECK(count == 60 && view.end == 60 && map->combat_seed == 0xfce4);
    CHECK(snapshot(&view) == 0xdebe09cf);
    map->combat_seed = 0xe752;
    const mobj_t *first = view.slots[0];
    const zinhabitant_t *a = &first->z.inhabitant;
    CHECK(a->home_x == 688 && a->home_y == 208 && a->delay == 40 && a->species == 2);
    static const struct { int step; uint32_t checksum; } checks[] = {
        {32,0xbe88ba4f}, {34,0x187df698}, {41,0x48c2cf8d}, {42,0x483cf18c},
        {44,0x7f598904}, {48,0x05272573}, {60,0xd47d6aaa}, {74,0xdeb18a7e},
        {96,0x28358a05}, {128,0x475ea1d4}, {160,0xef882459}
    };
    int step = 0;
    for (size_t i = 0; i < sizeof(checks) / sizeof(*checks); ++i) {
        while (step < checks[i].step) {
            Z_AmbientStep(&view);
            ++step;
            if (step == 40) CHECK(!a->delay && !(first->traits & MF_RENDERABLE));
        }
        CHECK(snapshot(&view) == checks[i].checksum);
        if (step == 41) CHECK((first->traits & MF_RENDERABLE) && first->core.frame == 2197 && a->y == 208);
        if (step == 42) CHECK(a->y == 210 && first->core.frame == 2197 && a->frame == 1);
        if (step == 74) CHECK(a->x == 688 && a->y == 208 && a->delay == 203);
    }
    CHECK(map->combat_seed == 0x9c71);
    return 0;
}

static int save_resume(RtsGameModel *m) {
    RtsRenderSnapshot screen;
    for (int i = 0; i < 26; ++i) CHECK(rts_tick(m, &screen));
    zambientview_t view = collect();
    CHECK(view.end >= 60 && view.slots[1]);
    mobj_t *actor = view.slots[1];
    uint32_t hash = G_Consistency();
    zinhabitant_t saved = actor->z.inhabitant;
    actor->z.inhabitant.timer = 0;
    CHECK(!G_SavedObjectValid(actor) && G_Consistency() != hash);
    actor->z.inhabitant = saved;
    actor->z.inhabitant.species = 255;
    CHECK(!G_SavedObjectValid(actor));
    actor->z.inhabitant = saved;
    actor->z.ambient_slot = 1;
    CHECK(!G_SavedObjectsValid(view.slots, view.end));
    actor->z.ambient_slot = 2;
    CHECK(G_SavedObjectsValid(view.slots, view.end) && G_Consistency() == hash);

    /* 0x8953e accepts a vehicle's origin at the inclusive (+16,-8)
     * corner. It sets 127 before 0x8924b decrements the same timer. */
    zinhabitant_t *a = &actor->z.inhabitant;
    *a = (zinhabitant_t){.species = 2, .x = 688, .y = 208, .home_x = 688, .home_y = 208,
                         .timer = 2, .distance = 16, .pose = 4, .facing = 4};
    fixed2_t centre;
    CHECK(Z_UnitCentre(level.native_data, MT_UNIT_LIGHT_TANK - MT_UNITS, (ivec2_t){704,200}, &centre));
    mobj_t *tank = P_SpawnMobj(fixed3_from_fixed2(centre, 0), MT_UNIT_LIGHT_TANK);
    CHECK(tank);
    Z_SetTeam(tank, 0);
    tank->z.squad = Z_AllocateSquad(0);
    CHECK(tank->z.squad);
    Z_AmbientStep(&view);
    CHECK(a->timer == 126 && actor->core.frame == 2197 && G_SavedObjectValid(actor));
    Z_AmbientStep(&view);
    CHECK(a->timer == 126 && actor->core.frame == 2245);
    uint32_t id = actor->id;
    hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *blob = NULL; size_t bytes = 0;
    CHECK(G_SaveGameBlob(&blob, &bytes, "Inhabitants", &app, rts_game_model_ai(m), &hud));
    for (int i = 0; i < 10; ++i) CHECK(rts_tick(m, &screen));
    uint32_t expected = G_Consistency();
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
    free(blob);
    CHECK(G_Consistency() == hash);
    actor = P_MobjById(id);
    CHECK(actor && actor->core.frame == 2245 && actor->z.inhabitant.timer == 126);
    for (int i = 0; i < 10; ++i) CHECK(rts_tick(m, &screen));
    CHECK(G_Consistency() == expected);
    return 0;
}

int main(void) {
    RtsGameModel *m = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z"};
    CHECK(m && rts_game_model_load(m, &config));
    CHECK(!retail_start());
    CHECK(rts_game_model_load(m, &config));
    CHECK(!save_resume(m));
    config.map_path = "LEVEL18/LEVEL18.MAP";
    CHECK(rts_game_model_load(m, &config));
    zambientview_t full = collect();
    CHECK(full.house_count == 27 && full.end == Z_AMBIENT_SLOTS);
    for (int i = 0; i < full.end; ++i)
        CHECK(full.slots[i] && full.slots[i]->z.ambient_slot == i + 1 && G_SavedObjectValid(full.slots[i]));
    rts_game_model_destroy(m);
    puts("PASS: Z house inhabitants, native steps and save replay");
    return 0;
}
