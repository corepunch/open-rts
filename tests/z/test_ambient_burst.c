#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <limits.h>

#define CHECK(c) RTS_CHECK(c, "Z ambient bursts", #c)

static int fail(const char *message) { return rts_fail("Z ambient bursts", message); }

static RtsGameModel *load(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z"};
    if (model && rts_game_model_load(model, &config)) return model;
    rts_game_model_destroy(model);
    return NULL;
}

static mobj_t *burst(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->type_id == MT_INHABITANT_BURST) return mo;
    }
    return NULL;
}

static ivec2_t rendered_top_left(const mobj_t *mo) {
    isize2_t size;
    if (!Z_SpriteSize(level.native_data, mo->z.debris.sprite, &size))
        return (ivec2_t){INT_MIN, INT_MIN};
    ivec2_t centre = fixed2_cell(fixed2_scale(fixed3_xy(mo->core.position), FIXED_FROM_INT(Z_TILE)));
    return ivec2_sub(centre, (ivec2_t){size.w / 2, size.h / 2});
}

static int test_launch_save_and_malformed(void) {
    RtsGameModel *model = load();
    if (!model) return fail("load LEVEL01");
    zmap_t *map = level.native_data;
    map->combat_seed = 0x1234;
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *mo = burst();
    CHECK(mo && view.has_bursts && Z_ValidAmbientBurst(mo));
    CHECK(mo->z.debris.origin.x == 608 && mo->z.debris.origin.y == 676);
    CHECK(mo->z.debris.position.x == 0 && mo->z.debris.position.y == 0);
    CHECK(mo->z.debris.height == 0 && mo->z.debris.ticks == 0);
    CHECK(mo->z.debris.velocity.x == -6 && mo->z.debris.velocity.y == 2);
    CHECK(mo->z.debris.rise == -6 && mo->z.debris.rotation == 15 && map->combat_seed == 0xFA2F);
    CHECK(mo->core.frame == 2181 && mo->z.debris.slot >= 1 && mo->z.debris.slot <= Z_PARTICLE_SLOTS);
    CHECK(!(mo->traits & MF_RENDERABLE));
    Z_AdvanceAmbientBursts(&view);
    CHECK(!mo->remove && mo->z.debris.ticks == 1 && mo->z.debris.samples == 0);
    CHECK(mo->core.frame == 2181 && (mo->traits & MF_RENDERABLE) && Z_ValidAmbientBurst(mo));
    uint16_t slot = mo->z.debris.slot;
    mo->z.debris.slot = 0;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.slot = Z_PARTICLE_SLOTS + 1;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.slot = slot;
    mo->z.debris.rotation = 32;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.rotation = 15;
    mo->z.debris.velocity.x = 16;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.velocity.x = -6;
    mo->z.debris.rise = 9;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.rise = -6;
    mo->z.debris.origin.x = INT16_MAX + 1;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.origin.x = 608;
    mo->z.debris.sprite = UINT16_MAX;
    CHECK(!Z_ValidAmbientBurst(mo));
    mo->z.debris.sprite = 2181;
    CHECK(Z_ValidAmbientBurst(mo));
    uint32_t hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t bytes = 0;
    CHECK(G_SaveGameBlob(&save, &bytes, "ambient burst", &app,
                         rts_game_model_ai(model), &hud));
    CHECK(G_LoadGameBlob(save, bytes, &app, rts_game_model_ai(model), &hud));
    free(save);
    CHECK(G_Consistency() == hash);
    mo = burst();
    CHECK(mo && Z_ValidAmbientBurst(mo) && mo->z.debris.ticks == 1);
    rts_game_model_destroy(model);
    return 0;
}

static int test_measured_landing_save(void) {
    RtsGameModel *model = load();
    if (!model) return fail("load measured landing fixture");
    zambientview_t view = {0};
    zmap_t *map = level.native_data;
    map->combat_seed = 0x1234;
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *mo = burst();
    CHECK(mo && mo->z.debris.velocity.x == -6 && mo->z.debris.velocity.y == 2 &&
          mo->z.debris.rise == -6 && mo->z.debris.rotation == 15);
    static const struct { int step; ivec2_t pixel; } checkpoints[] = {
        {1,{768,776}}, {5,{756,767}}, {20,{722,739}}, {45,{712,736}}, {65,{716,776}}
    };
    int step = 0;
    for (size_t i = 0; i < sizeof(checkpoints) / sizeof(*checkpoints); ++i) {
        while (step < checkpoints[i].step) { Z_AdvanceAmbientBursts(&view); ++step; }
        CHECK(ivec2_equal(rendered_top_left(mo), checkpoints[i].pixel));
        isize2_t size;
        CHECK(Z_SpriteSize(level.native_data, mo->z.debris.sprite, &size));
        ivec2_t centre = fixed2_cell(fixed2_scale(fixed3_xy(mo->core.position), FIXED_FROM_INT(Z_TILE)));
        CHECK(ivec2_equal(centre, ivec2_add(checkpoints[i].pixel,
              (ivec2_t){size.w / 2, size.h / 2})));
        if (step == 5) CHECK(mo->z.debris.position.x == -30 && mo->z.debris.position.y == 10 && mo->z.debris.height == -30);
        if (step == 20) CHECK(mo->z.debris.position.x == -90 && mo->z.debris.position.y == 15 && mo->z.debris.height == -90);
        if (step == 45) CHECK(mo->z.debris.position.x == -105 && mo->z.debris.position.y == 15 && mo->z.debris.height == -90);
        if (step == 65) CHECK(mo->z.debris.position.x == -105 && mo->z.debris.position.y == 15 && mo->z.debris.height == 0);
    }
    CHECK(!mo->remove && mo->z.debris.ticks == 65 && mo->z.debris.height == 0);
    Z_AdvanceAmbientBursts(&view);
    CHECK(mo->remove && mo->z.debris.ticks == 66 &&
          ivec2_equal(rendered_top_left(mo), (ivec2_t){717,778}) && G_SavedObjectValid(mo));
    uint32_t hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t bytes = 0;
    CHECK(G_SaveGameBlob(&save, &bytes, "landed burst", &app,
                         rts_game_model_ai(model), &hud));
    CHECK(G_LoadGameBlob(save, bytes, &app, rts_game_model_ai(model), &hud));
    free(save);
    CHECK(G_Consistency() == hash);
    rts_game_model_destroy(model);
    return 0;
}

static int test_out_of_bounds_save(void) {
    RtsGameModel *model = load();
    if (!model) return fail("load out-of-bounds fixture");
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){-2000,-2000}, 2181);
    mobj_t *mo = burst();
    CHECK(mo);
    Z_AdvanceAmbientBursts(&view);
    CHECK(mo->remove && G_SavedObjectValid(mo));
    uint32_t hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t bytes = 0;
    CHECK(G_SaveGameBlob(&save, &bytes, "expired burst", &app,
                         rts_game_model_ai(model), &hud));
    CHECK(G_LoadGameBlob(save, bytes, &app, rts_game_model_ai(model), &hud));
    free(save);
    CHECK(G_Consistency() == hash);
    rts_game_model_destroy(model);
    return 0;
}

static zambientview_t collect_ambient(void) {
    zambientview_t view = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker) Z_IndexAmbient(&view, (mobj_t *)th);
    return view;
}

static int test_recursive_slot_order(uint16_t parent_slot, int child_step) {
    RtsGameModel *model = load();
    if (!model) return fail("load recursive landing fixture");
    zambientview_t view = collect_ambient();
    CHECK(view.end >= 2 && view.slots[0] && view.slots[1]);
    for (int i = 2; i < view.end; ++i) {
        if (view.slots[i] && !view.slots[i]->remove) P_RemoveMobj(view.slots[i]);
        view.slots[i] = NULL;
    }
    for (int i = 0; i < 2; ++i) {
        mobj_t *actor = view.slots[i];
        actor->z.inhabitant.x = i ? 732 : 731;
        actor->z.inhabitant.y = 797;
        actor->z.inhabitant.species = 2;
        actor->z.inhabitant.delay = 0;
        actor->z.inhabitant.flags = 0;
        actor->z.inhabitant.facing = 4;
        actor->z.inhabitant.pose = 4;
        actor->z.inhabitant.frame = 0;
        actor->z.inhabitant.timer = 1;
    }
    zmap_t *map = level.native_data;
    map->combat_seed = 0x1234;
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *parent = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function == P_MobjThinker && ((mobj_t *)th)->type_id == MT_INHABITANT_BURST)
            parent = (mobj_t *)th;
    }
    CHECK(parent);
    if (parent_slot != 1) {
        parent->z.debris.slot = parent_slot;
        view.particle_used_ready = false;
    }
    for (int i = 0; i < 65; ++i) Z_AdvanceAmbientBursts(&view);
    CHECK(!parent->remove && parent->z.debris.ticks == 65);
    Z_AdvanceAmbientBursts(&view);
    CHECK(parent->remove);
    int children = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->type_id != MT_INHABITANT_BURST || mo->remove || mo == parent) continue;
        CHECK(mo->z.debris.ticks == child_step);
        if (child_step == 1) CHECK(mo->z.debris.slot > parent_slot);
        else CHECK(mo->z.debris.slot < parent_slot);
        ++children;
    }
    CHECK(children == 2);
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    if (test_launch_save_and_malformed() || test_measured_landing_save() || test_out_of_bounds_save() ||
        test_recursive_slot_order(1, 1) || test_recursive_slot_order(50, 0)) return 1;
    puts("PASS: Z ambient burst physics and save state");
    return 0;
}
