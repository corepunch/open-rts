#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) RTS_CHECK(c, "Z water ambient", #c)

static zambientview_t collect(void) {
    zambientview_t view = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker) Z_IndexAmbient(&view, (mobj_t *)th);
    return view;
}

static mobj_t *find_species(const zambientview_t *view, int species) {
    for (int i = 0; i < view->end; ++i)
        if (view->slots[i] && !view->slots[i]->remove &&
            view->slots[i]->z.inhabitant.species == species) return view->slots[i];
    return NULL;
}

static mobj_t *find_burst(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && ((mobj_t *)th)->type_id == MT_INHABITANT_BURST &&
            !((mobj_t *)th)->remove) return (mobj_t *)th;
    return NULL;
}

typedef struct {
    const char *map;
    int initial, active, sprite;
    bool bullet;
} water_case_t;

static int save_replay_transition(RtsGameModel *model, zambientview_t *view,
                                  mobj_t *initial, int active_species,
                                  app_t *app, hudtext_t *hud) {
    void *blob = NULL;
    size_t bytes = 0;
    int initial_species = initial->z.inhabitant.species;
    uint32_t initial_hash = G_Consistency();
    if (!G_SaveGameBlob(&blob, &bytes, "water ambient transition", app,
                        rts_game_model_ai(model), hud)) return 1;

    Z_AmbientStep(view);
    Z_AmbientStep(view);
    mobj_t *active = find_species(view, active_species);
    if (!active || !initial->remove) { free(blob); return 1; }
    uint32_t advanced_hash = G_Consistency();

    if (!G_LoadGameBlob(blob, bytes, app, rts_game_model_ai(model), hud)) {
        free(blob);
        return 1;
    }
    free(blob);
    if (G_Consistency() != initial_hash) return 1;
    *view = collect();
    initial = find_species(view, initial_species);
    if (!initial) return 1;
    Z_AmbientStep(view);
    Z_AmbientStep(view);
    active = find_species(view, active_species);
    return active && initial->remove && G_Consistency() == advanced_hash ? 0 : 1;
}

static int run_case(RtsGameModel *model, const water_case_t *test) {
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = test->map};
    CHECK(rts_game_model_load(model, &config));
    zmap_t *map = level.native_data;
    CHECK(map && map->world < Z_WORLDS);
    zambientview_t view = collect();
    CHECK(view.house_count > 0 && view.end > 0); /* Keep the map's original residents. */
    map->combat_seed = 1;
    Z_WaterEvent(&view);
    view = collect();
    mobj_t *actor = find_species(&view, test->initial);
    CHECK(actor && actor->z.inhabitant.delay == 0);
    ivec2_t origin = {actor->z.inhabitant.x, actor->z.inhabitant.y};
    if (test->initial == 36 || test->initial == 44) {
        CHECK(!Z_HitAmbient(&view, origin, test->bullet)); /* Initial class-6 gate. */
        CHECK(!actor->remove);
    }

    app_t app = {0};
    hudtext_t hud = {0};
    CHECK(!save_replay_transition(model, &view, actor, test->active, &app, &hud));
    actor = find_species(&view, test->active);
    CHECK(actor && actor->z.inhabitant.timer == 20 && actor->z.inhabitant.repeats == 3);
    CHECK(actor->z.inhabitant.x == origin.x && actor->z.inhabitant.y == origin.y);
    CHECK(G_SavedObjectValid(actor) && G_SavedObjectsValid(&actor, 1));
    actor->z.inhabitant.repeats = 0;
    CHECK(!G_SavedObjectValid(actor));
    actor->z.inhabitant.repeats = 3;
    actor->z.inhabitant.species = test->active == 35 ? 43 : 35;
    CHECK(G_SavedObjectValid(actor) && !G_SavedObjectsValid(&actor, 1));
    actor->z.inhabitant.species = test->active;
    origin = (ivec2_t){actor->z.inhabitant.x, actor->z.inhabitant.y};
    ivec2_t hit = test->bullet ? ivec2_add(origin, (ivec2_t){16,0}) :
                                 ivec2_add(origin, (ivec2_t){24,0});
    int pose = actor->z.inhabitant.pose;
    CHECK(Z_HitAmbient(&view, hit, test->bullet));
    CHECK(actor->remove);
    mobj_t *effect = find_burst();
    CHECK(effect && effect->z.debris.sprite == test->sprite + pose);
    CHECK(view.has_bursts);
    for (int draw = 1; draw <= 3; ++draw) {
        Z_AdvanceAmbientBursts(&view);
        CHECK(!effect->remove && effect->z.debris.ticks == draw);
    }
    return 0;
}

static int shoreline(RtsGameModel *model) {
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = "LEVEL09/LEVEL09.MAP"};
    CHECK(rts_game_model_load(model, &config));
    zmap_t *map = level.native_data;
    /* A single entry makes the draw stream 2 (admit), 4 (index 0),
     * 8 (north), 16 (surface). Type 42 proceeds to the south check. */
    memset(&map->water, 0, sizeof(map->water));
    map->water.count = map->water.rows[10] = 1;
    map->water.cells[10][1] = 1 << 2;
    int cell = 10 * Z_MAP_STRIDE + 10;
    map->terrain[cell] = 9;
    map->terrain[cell - Z_MAP_STRIDE] = 42;
    map->terrain[cell + Z_MAP_STRIDE] = 8;
    zambientview_t view = {0};
    map->combat_seed = 1;
    Z_WaterEvent(&view);
    CHECK(!view.end && map->combat_seed == 16);
    map->terrain[cell + Z_MAP_STRIDE] = 39;
    map->combat_seed = 1;
    Z_WaterEvent(&view);
    CHECK(view.end == 2 && map->combat_seed == 16 && find_species(&view, 36));
    map->combat_seed = 1;
    Z_WaterEvent(&view);
    CHECK(view.end == 2 && map->combat_seed == 4); /* Occupied before heading draw. */
    map->combat_seed = 16;
    for (int step = 1; step <= 150; ++step) {
        Z_AmbientStep(&view);
        mobj_t *animal = find_species(&view, 35);
        if (step == 2 || step == 22 || step == 42) {
            int turn = (step - 2) / 20;
            CHECK(animal && animal->z.inhabitant.timer == 20);
            CHECK(animal->z.inhabitant.facing == ((8 - turn) & 7));
            CHECK(animal->z.inhabitant.x == 160 && animal->z.inhabitant.y == 160);
            CHECK(map->combat_seed == (32 << turn));
        }
        if (step == 62) {
            mobj_t *swimmer = find_species(&view, 24);
            CHECK(!animal && find_species(&view, 36) && swimmer);
            CHECK(swimmer->z.inhabitant.delay == 49 && map->combat_seed == 128);
        }
        for (int i = 0; i < view.end; ++i)
            if (view.slots[i]) CHECK(G_SavedObjectValid(view.slots[i]));
    }
    for (int i = 0; i < view.end; ++i) CHECK(!view.slots[i]);
    CHECK(map->combat_seed == 128);
    return 0;
}

int main(void) {
    RtsGameModel *model = rts_game_model_create();
    CHECK(model);
    static const water_case_t cases[] = {
        {"LEVEL09/LEVEL09.MAP", 36, 35, 0x10c3, true},
        {"LEVEL17/LEVEL17.MAP", 44, 43, 0x10cc, false},
        {"LEVEL13/LEVEL13.MAP", 46, 46, 0x1855, true}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        CHECK(!run_case(model, &cases[i]));
    CHECK(!shoreline(model));
    rts_game_model_destroy(model);
    puts("PASS: Z water ambient transition, hit, burst and save replay");
    return 0;
}
