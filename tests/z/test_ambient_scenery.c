#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) RTS_CHECK(c, "Z ambient scenery", #c)
typedef struct {
    const char *map;
    int pair[2], world, child, child_step;
    uint16_t seed, draws[4];
} fixture_t;

static zambientview_t collect(void) {
    zambientview_t v = {0};
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next)
        if (t->function == P_MobjThinker) Z_IndexAmbient(&v, (mobj_t *)t);
    return v;
}
static int count(const zambientview_t *v, int type) {
    int n = 0;
    for (int i = 0; i < v->end; ++i)
        if (v->slots[i] && !v->slots[i]->remove && v->slots[i]->z.inhabitant.species == type) ++n;
    return n;
}
static int advance(zambientview_t *v, int steps) {
    for (int step = 0; step < steps; ++step) {
        Z_AmbientStep(v);
        for (int i = 0; i < v->end; ++i)
            if (v->slots[i]) CHECK(G_SavedObjectValid(v->slots[i]));
    }
    return 0;
}

static void tile(zmap_t *m) {
    memset(&m->water, 0, sizeof(m->water));
    m->water.count = m->water.rows[10] = 1;
    m->water.cells[10][10 >> 3] = 1u << (10 & 7);
    for (int y = 9; y <= 11; ++y) for (int x = 9; x <= 11; ++x)
        m->terrain[y * Z_MAP_STRIDE + x] = (x == 10 && y == 10) ? 42 : 9;
}
static int sequence(const fixture_t *f) {
    uint16_t seed = f->seed;
    CHECK(Z_NextRandom(&seed) == f->draws[0] && f->draws[0] < 6560);
    CHECK(Z_NextRandom(&seed) == f->draws[1] && f->draws[1] < 21846);
    CHECK(Z_NextRandom(&seed) == f->draws[2]);
    if (f->world == 0) CHECK((f->draws[2] & 3) == 0);
    else {
        CHECK(((f->draws[2] & 7) >> 1) == 0);
        CHECK(Z_NextRandom(&seed) == f->draws[3]);
        CHECK(f->world == 4 ? (f->draws[3] & 2) != 0 : (f->draws[3] & 8) != 0);
    }
    return seed;
}
static int scenery(RtsGameModel *model, const fixture_t *f) {
    RtsGameModelConfig cfg = {.data_root = "data/Z", .map_path = f->map};
    CHECK(rts_game_model_load(model, &cfg));
    for (thinker_t *t = thinkercap.next; t != &thinkercap; t = t->next)
        if (t->function == P_MobjThinker && ((mobj_t *)t)->type_id == MT_INHABITANT)
            P_RemoveMobj((mobj_t *)t);
    zmap_t *map = level.native_data;
    CHECK(map && map->world == f->world);
    tile(map);
    zambientview_t view = {0};
    map->combat_seed = f->seed;
    Z_WaterEvent(&view);
    CHECK(map->combat_seed == sequence(f) && view.end == 2);
    for (int i = 0; i < 2; ++i) {
        mobj_t *actor = view.slots[i];
        CHECK(actor && actor->z.inhabitant.species == f->pair[i] && G_SavedObjectValid(actor));
        ivec2_t at = {actor->z.inhabitant.x, actor->z.inhabitant.y};
        CHECK(!Z_HitAmbient(&view, at, false) && !Z_HitAmbient(&view, at, true));
    }

    int start = count(&view, f->child);
    app_t app = {0};
    hudtext_t hud = {0};
    void *blob = NULL;
    size_t bytes = 0;
    uint32_t before = G_Consistency();
    CHECK(G_SaveGameBlob(&blob, &bytes, "water scenery", &app, rts_game_model_ai(model), &hud));
    CHECK(!advance(&view, f->child_step - 1) && count(&view, f->child) == start);
    CHECK(!advance(&view, 1) && count(&view, f->child) == start + 1);
    if (f->world == 4) CHECK(count(&view, 47) == 1);
    uint32_t after = G_Consistency();
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(model), &hud));
    free(blob);
    CHECK(G_Consistency() == before);
    view = collect();
    CHECK(!advance(&view, f->child_step) && G_Consistency() == after);
    CHECK(!advance(&view, 99 - f->child_step));
    for (int i = 0; i < view.end; ++i) CHECK(!view.slots[i]);
    return 0;
}

int main(void) {
    RtsGameModel *model = rts_game_model_create();
    CHECK(model);
    static const fixture_t cases[] = {
        {"LEVEL01/LEVEL01.MAP", {38,0},  0, 7, 28, 1,    {2,4,8,0}},
        {"LEVEL09/LEVEL09.MAP", {26,21}, 1, 26, 8, 2304, {6144,11778,30848,38671}},
        {"LEVEL17/LEVEL17.MAP", {31,27}, 2, 31, 8, 2304, {6144,11778,30848,38671}},
        {"LEVEL13/LEVEL13.MAP", {49,49}, 4, 45, 2, 512,  {1664,2944,8064,10114}}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) CHECK(!scenery(model, &cases[i]));
    rts_game_model_destroy(model);
    puts("PASS: Z ambient scenery alternatives, callbacks and save replay");
    return 0;
}
