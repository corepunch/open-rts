#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c, "Z impact fragments", #c)

static RtsGameModel *load_level(const char *map_path) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = map_path};
    if (model && rts_game_model_load(model, &config)) return model;
    rts_game_model_destroy(model);
    return NULL;
}

static RtsGameModel *load(void) { return load_level("LEVEL01/LEVEL01.MAP"); }

static mobj_t *burst(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (!mo->remove && mo->type_id == MT_INHABITANT_BURST) return mo;
    }
    return NULL;
}

static mobj_t *particle(uint16_t slot) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (!mo->remove && mo->type_id == MT_IMPACT_FRAGMENT && mo->z.debris.slot == slot) return mo;
    }
    return NULL;
}

static int fragment_count(int kind) {
    int count = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (!mo->remove && mo->type_id == MT_IMPACT_FRAGMENT && mo->z.debris.kind == kind) ++count;
    }
    return count;
}

static zambientview_t collect(void) {
    zambientview_t view = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (!mo->remove && (mo->type_id == MT_INHABITANT_BURST || mo->type_id == MT_IMPACT_FRAGMENT))
            view.has_bursts = true;
    }
    return view;
}

static void terrain_neighborhood(zmap_t *map, int type) {
    /* Remove native cliff masks over the 5x6 controlled footprint so the
     * fixture survives the same cliff rebuild used on save/load. */
    for (int b = 0; b < Z_CLIFF_BLOCKS; ++b) {
        uint8_t *block = map->cliffs + b * Z_CLIFF_BYTES;
        int bx = read_u16_le(block) / Z_TILE;
        int by = read_u16_le(block + 2) / Z_TILE;
        for (int y = 47; y <= 52; ++y) for (int x = 42; x <= 46; ++x) {
            int dx = x - bx, dy = y - by;
            if (dx < 0 || dx >= 32 || dy < 0 || dy >= 32) continue;
            int bit = dy * 32 + dx;
            block[0xa + bit / 8] &= (uint8_t)~(0x80 >> (bit & 7));
        }
    }
    for (int y = 47; y <= 52; ++y)
        for (int x = 42; x <= 46; ++x) {
            map->terrain[y * Z_MAP_STRIDE + x] = (uint8_t)type;
            map->ground_attr[y * Z_MAP_STRIDE + x] = (uint8_t)type;
        }
    int parent = (778 / Z_TILE) * Z_MAP_STRIDE + 717 / Z_TILE;
    map->terrain[parent] = (uint8_t)(0x80 | type);
    map->ground_attr[parent] = (uint8_t)(0x80 | type);
    Z_RebuildCliffs(&level);
}

static int expected_soil(uint16_t *seed, const mobj_t *mo, int sprite) {
    CHECK(mo);
    const zdebris_t *d = &mo->z.debris;
    int samples = Z_NextRandom(seed) & 3;
    uint16_t v = Z_NextRandom(seed);
    int rise = -(int)(Z_NextRandom(seed) & 7) - 4;
    int lifetime = 47 + (Z_NextRandom(seed) & 15);
    if (!(d->kind == Z_FRAGMENT_SOIL && d->sprite == sprite && d->samples == samples &&
          d->velocity.x == (v & 15) - 8 && d->velocity.y == ((v >> 8) & 15) - 8 &&
          d->rise == rise && d->lifetime == lifetime && d->ticks == 1 && d->height == rise &&
          !d->rotation && d->origin.x == 573 && d->origin.y == 702 && G_SavedObjectValid(mo)))
        fprintf(stderr, "soil slot%u kind%u sprite%u/%d sample%u/%d vel%d,%d/%d,%d rise%d/%d life%u/%d ticks%d h%d valid%d seed%04x\n",
                d->slot, d->kind, d->sprite, sprite, d->samples, samples, d->velocity.x, d->velocity.y,
                (v & 15) - 8, ((v >> 8) & 15) - 8, d->rise, rise, d->lifetime, lifetime,
                d->ticks, d->height, G_SavedObjectValid(mo), *seed);
    CHECK(d->kind == Z_FRAGMENT_SOIL && d->sprite == sprite && d->samples == samples &&
          d->velocity.x == (v & 15) - 8 && d->velocity.y == ((v >> 8) & 15) - 8 &&
          d->rise == rise && d->lifetime == lifetime && d->ticks == 1 && d->height == rise &&
          !d->rotation && d->origin.x == 573 && d->origin.y == 702 && G_SavedObjectValid(mo));
    return 0;
}

static int expected_chip(uint16_t *seed, const mobj_t *mo) {
    CHECK(mo);
    const zdebris_t *d = &mo->z.debris;
    int samples = Z_NextRandom(seed) & 3;
    uint16_t v = Z_NextRandom(seed);
    uint16_t extra = Z_NextRandom(seed);
    int rise = -(int)(Z_NextRandom(seed) & 7) - 4;
    CHECK(d->kind == Z_FRAGMENT_CHIP && d->sprite == 0xfa && d->samples == samples &&
          d->velocity.x == (v & 15) + (extra & 7) - 12 &&
          d->velocity.y == ((v >> 8) & 15) + ((extra >> 8) & 7) - 12 &&
          d->rise == rise && !d->rotation && !d->lifetime && d->ticks == 1 &&
          d->height == rise && d->origin.x == 563 && d->origin.y == 698 &&
          G_SavedObjectValid(mo));
    return 0;
}

static int expected_splash(uint16_t *seed, const mobj_t *mo, int kind, int sprite, int ticks) {
    CHECK(mo);
    const zdebris_t *d = &mo->z.debris;
    int samples = Z_NextRandom(seed) & 3;
    uint16_t v = Z_NextRandom(seed);
    int x = v & 31, y = (v >> 8) & 31;
    int rise = (Z_NextRandom(seed) & 15) - 3;
    rise = rise < 3 ? -3 : -rise;
    int rotation = (int)(Z_NextRandom(seed) & 63) - 32;
    CHECK(d->kind == kind && d->sprite == sprite && d->samples == samples &&
          d->velocity.x == x + (x >> 2) - 20 && d->velocity.y == y + (y >> 2) - 20 &&
          d->rise == rise && d->rotation == rotation && d->ticks == ticks &&
          (ticks ? (d->height == rise && d->scale == 16) : (!d->height && !d->scale)) &&
          d->origin.x == 569 && d->origin.y == 710 &&
          G_SavedObjectValid(mo));
    return 0;
}

static ivec2_t rendered_top_left(const mobj_t *mo) {
    isize2_t size;
    if (!Z_SpriteSize(level.native_data, mo->core.frame, &size)) return (ivec2_t){-1,-1};
    ivec2_t centre = fixed2_cell(fixed2_scale(fixed3_xy(mo->core.position), FIXED_FROM_INT(Z_TILE)));
    return ivec2_sub(centre, (ivec2_t){size.w / 2, size.h / 2});
}

static int save_at(RtsGameModel *model, void **blob, size_t *bytes, uint32_t *hash) {
    app_t app = {0};
    hudtext_t hud = {0};
    *hash = G_Consistency();
    CHECK(G_SaveGameBlob(blob, bytes, "Impact fragments", &app,
                         rts_game_model_ai(model), &hud));
    return 0;
}

static int replay_at(RtsGameModel *model, void *blob, size_t bytes, uint32_t hash) {
    app_t app = {0};
    hudtext_t hud = {0};
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(model), &hud));
    CHECK(G_Consistency() == hash);
    return 0;
}

static int soil_case(void) {
    RtsGameModel *model = load();
    CHECK(model);
    zmap_t *map = level.native_data;
    terrain_neighborhood(map, 8);
    map->combat_seed = 0x1234;
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *parent = burst();
    CHECK(parent && parent->z.debris.slot == 1 && map->combat_seed == 0xFA2F);
    for (int i = 0; i < 65; ++i) Z_AdvanceAmbientBursts(&view);
    CHECK(parent->z.debris.ticks == 65 && !parent->remove);

    void *blob = NULL;
    size_t bytes = 0;
    uint32_t before = 0;
    CHECK(!save_at(model, &blob, &bytes, &before));
    uint16_t seed = map->combat_seed;
    Z_AdvanceAmbientBursts(&view);
    CHECK(parent->remove && parent->z.debris.ticks == 66 &&
          ivec2_equal(parent->z.debris.origin, (ivec2_t){608,676}));
    CHECK(fragment_count(Z_FRAGMENT_SOIL) == 12 && fragment_count(Z_FRAGMENT_CHIP) >= 4);
    CHECK(!fragment_count(Z_FRAGMENT_SPLASH) && !fragment_count(Z_FRAGMENT_FOAM));
    CHECK(map->terrain[(778 / Z_TILE) * Z_MAP_STRIDE + 717 / Z_TILE] == 0x88);
    CHECK(particle(2) && ivec2_equal(particle(2)->z.debris.origin, (ivec2_t){573,702}));
    for (int i = 0; i < 12; ++i) CHECK(!expected_soil(&seed, particle((uint16_t)(i + 2)), 8));
    int count = 4 + (Z_NextRandom(&seed) & 3);
    CHECK(fragment_count(Z_FRAGMENT_CHIP) == count);
    for (int i = 0; i < count; ++i) CHECK(!expected_chip(&seed, particle((uint16_t)(14 + i))));
    CHECK(count == 4 && map->combat_seed == seed && seed == 0x9a07);
    uint32_t after = G_Consistency();
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (!mo->remove && mo->type_id == MT_IMPACT_FRAGMENT) CHECK(G_SavedObjectValid(mo));
    }
    mobj_t *bad = particle(2);
    CHECK(bad);
    uint16_t slot = bad->z.debris.slot;
    bad->z.debris.slot = Z_PARTICLE_SLOTS + 1;
    CHECK(!G_SavedObjectValid(bad));
    bad->z.debris.slot = slot;
    CHECK(G_SavedObjectValid(bad));

    CHECK(!replay_at(model, blob, bytes, before));
    free(blob);
    view = collect();
    parent = burst();
    CHECK(parent && parent->z.debris.ticks == 65);
    Z_AdvanceAmbientBursts(&view);
    CHECK(G_Consistency() == after && map->combat_seed == seed);
    rts_game_model_destroy(model);
    return 0;
}

static int water_case(void) {
    RtsGameModel *model = load();
    CHECK(model);
    zmap_t *map = level.native_data;
    terrain_neighborhood(map, 9);
    map->combat_seed = 0x1234;
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *parent = burst();
    CHECK(parent && parent->z.debris.slot == 1 && map->combat_seed == 0xFA2F);
    for (int i = 0; i < 65; ++i) Z_AdvanceAmbientBursts(&view);
    CHECK(parent->z.debris.ticks == 65 && !parent->remove);

    void *blob = NULL;
    size_t bytes = 0;
    uint32_t before = 0;
    CHECK(!save_at(model, &blob, &bytes, &before));
    uint16_t seed = map->combat_seed;
    Z_AdvanceAmbientBursts(&view);
    CHECK(parent->remove && parent->z.debris.ticks == 66);
    CHECK(fragment_count(Z_FRAGMENT_SOIL) == 12 && fragment_count(Z_FRAGMENT_SPLASH) == 16 &&
          fragment_count(Z_FRAGMENT_FOAM) == 8 && !fragment_count(Z_FRAGMENT_CHIP));
    CHECK(map->terrain[(778 / Z_TILE) * Z_MAP_STRIDE + 717 / Z_TILE] == 0x89);
    for (int i = 0; i < 12; ++i) CHECK(!expected_soil(&seed, particle((uint16_t)(i + 2)), 9));
    CHECK(particle(1) && particle(1)->z.debris.kind == Z_FRAGMENT_SPLASH &&
          particle(1)->z.debris.ticks == 0 && particle(1)->core.frame == 0 &&
          !(particle(1)->traits & MF_RENDERABLE) && particle(1)->z.debris.origin.x == 569 &&
          particle(1)->z.debris.origin.y == 710 && G_SavedObjectValid(particle(1)));
    CHECK(!expected_splash(&seed, particle(1), Z_FRAGMENT_SPLASH, 0x799, 0));
    for (int i = 0; i < 7; ++i) CHECK(!expected_splash(&seed, particle((uint16_t)(14 + i)), Z_FRAGMENT_SPLASH, 0x799, 1));
    for (int i = 0; i < 8; ++i) CHECK(!expected_splash(&seed, particle((uint16_t)(21 + i)), Z_FRAGMENT_SPLASH, 0x799, 1));
    for (int i = 0; i < 8; ++i) CHECK(!expected_splash(&seed, particle((uint16_t)(29 + i)), Z_FRAGMENT_FOAM, 0xdd1, 1));
    CHECK(map->combat_seed == seed && seed == 0x0521 && fragment_count(Z_FRAGMENT_SOIL) == 12);
    mobj_t *first_later_splash = particle(14);
    mobj_t *first_foam = particle(29);
    mobj_t *hidden_splash = particle(1);
    CHECK(hidden_splash && first_later_splash && first_foam && hidden_splash->core.frame == 0 &&
          !(hidden_splash->traits & MF_RENDERABLE) && hidden_splash->z.debris.ticks == 0 &&
          first_later_splash->core.frame == 0x799 + first_later_splash->z.debris.samples % 8 &&
          first_later_splash->z.debris.ticks == 1 &&
          first_foam->core.frame == 0xdd1 + first_foam->z.debris.samples % 11 &&
          first_foam->z.debris.ticks == 1 && G_SavedObjectValid(hidden_splash) &&
          G_SavedObjectValid(first_later_splash) && G_SavedObjectValid(first_foam));
    uint32_t after = G_Consistency();

    CHECK(!replay_at(model, blob, bytes, before));
    free(blob);
    view = collect();
    parent = burst();
    CHECK(parent && parent->z.debris.ticks == 65);
    Z_AdvanceAmbientBursts(&view);
    CHECK(G_Consistency() == after && map->combat_seed == seed);

    void *emitted_blob = NULL;
    size_t emitted_bytes = 0;
    uint32_t emitted_hash = 0;
    CHECK(!save_at(model, &emitted_blob, &emitted_bytes, &emitted_hash));
    CHECK(!replay_at(model, emitted_blob, emitted_bytes, emitted_hash));
    free(emitted_blob);

    mobj_t *first_splash = particle(1);
    CHECK(first_splash && first_splash->z.debris.kind == Z_FRAGMENT_SPLASH &&
          first_splash->z.debris.ticks == 0);
    view = collect();
    Z_AdvanceAmbientBursts(&view);
    first_splash = particle(1);
    first_later_splash = particle(14);
    first_foam = particle(29);
    CHECK(first_splash && first_later_splash && first_foam && first_splash->z.debris.ticks == 1 &&
          first_splash->core.frame == 0x799 + first_splash->z.debris.samples % 8 &&
          (first_splash->traits & MF_RENDERABLE) && first_later_splash->z.debris.ticks == 2 &&
          first_later_splash->core.frame == 0x799 + (first_later_splash->z.debris.samples + 1) % 8 &&
          first_foam->z.debris.ticks == 2 &&
          first_foam->core.frame == 0xdd1 + (first_foam->z.debris.samples + 1) % 11 &&
          G_SavedObjectValid(first_splash) && G_SavedObjectValid(first_later_splash) &&
          G_SavedObjectValid(first_foam));
    uint16_t saved_sprite = first_splash->z.debris.sprite;
    first_splash->z.debris.sprite = 0x1234;
    CHECK(!G_SavedObjectValid(first_splash));
    first_splash->z.debris.sprite = saved_sprite;
    CHECK(G_SavedObjectValid(first_splash));
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (!mo->remove && mo->type_id == MT_IMPACT_FRAGMENT && mo != first_splash) P_RemoveMobj(mo);
    }
    view = collect();
    int steps = 1;
    while (!fragment_count(Z_FRAGMENT_DROP) && steps < 100) {
        Z_AdvanceAmbientBursts(&view);
        ++steps;
    }
    CHECK(steps < 100 && fragment_count(Z_FRAGMENT_DROP) == 12 && first_splash->remove);
    ivec2_t drop_origin = ivec2_sub(rendered_top_left(first_splash), (ivec2_t){160,92});
    CHECK(steps == 18 && ivec2_equal(drop_origin, (ivec2_t){645,762}));
    CHECK(drop_origin.x >= 0 && drop_origin.y >= 0);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->remove || mo->type_id != MT_IMPACT_FRAGMENT || mo->z.debris.kind != Z_FRAGMENT_DROP) continue;
        CHECK(mo->z.debris.sprite == 9 && ivec2_equal(mo->z.debris.origin, drop_origin) &&
              mo->z.debris.ticks == 1 && G_SavedObjectValid(mo));
    }
    rts_game_model_destroy(model);
    return 0;
}

static int world_splash_case(const char *path, int world, uint16_t first, uint16_t second) {
    RtsGameModel *model = load_level(path);
    CHECK(model);
    zmap_t *map = level.native_data;
    CHECK(map->world == world);
    terrain_neighborhood(map, 9);
    map->combat_seed = 0x1234;
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *parent = burst();
    CHECK(parent && parent->z.debris.slot == 1);
    for (int i = 0; i < 66; ++i) Z_AdvanceAmbientBursts(&view);
    CHECK(parent->remove && fragment_count(Z_FRAGMENT_SPLASH) == 16 &&
          fragment_count(Z_FRAGMENT_FOAM) == (world == 0 ? 8 : 0));
    mobj_t *hidden = particle(1);
    CHECK(hidden && hidden->z.debris.sprite == first && hidden->z.debris.ticks == 0);
    CHECK(G_SavedObjectValid(hidden) && G_SavedObjectsValid(&hidden, 1));
    hidden->z.debris.sprite = world ? 0x799 : 0xbf7;
    CHECK(G_SavedObjectValid(hidden) && !G_SavedObjectsValid(&hidden, 1));
    hidden->z.debris.sprite = first;
    for (int slot = 14; slot <= 20; ++slot) {
        mobj_t *mo = particle((uint16_t)slot);
        CHECK(mo && mo->z.debris.sprite == first);
    }
    for (int slot = 21; slot <= 28; ++slot) {
        mobj_t *mo = particle((uint16_t)slot);
        CHECK(mo && mo->z.debris.sprite == second);
    }
    if (world == 0) for (int slot = 29; slot <= 36; ++slot) {
        mobj_t *mo = particle((uint16_t)slot);
        CHECK(mo && mo->z.debris.sprite == 0xdd1);
    }
    rts_game_model_destroy(model);
    return 0;
}

static int all_world_splashes(void) {
    CHECK(!world_splash_case("LEVEL01/LEVEL01.MAP", 0, 0x799, 0x799));
    CHECK(!world_splash_case("LEVEL09/LEVEL09.MAP", 1, 0xbf7, 0xbff));
    CHECK(!world_splash_case("LEVEL17/LEVEL17.MAP", 2, 0xbb5, 0xbad));
    CHECK(!world_splash_case("LEVEL05/LEVEL05.MAP", 3, 0xa83, 0xa93));
    CHECK(!world_splash_case("LEVEL13/LEVEL13.MAP", 4, 0xc32, 0xc3a));
    return 0;
}

static int shoreline_case(void) {
    RtsGameModel *model = load();
    CHECK(model);
    zmap_t *map = level.native_data;
    terrain_neighborhood(map, 9);
    int parent_cell = (778 / Z_TILE) * Z_MAP_STRIDE + 717 / Z_TILE;
    int sample_cell = (810 / Z_TILE) * Z_MAP_STRIDE + 729 / Z_TILE;
    map->ground_attr[parent_cell] = map->terrain[parent_cell] = 0x89;
    static const ivec2_t sample_offsets[] = {{0,0},{-1,0},{1,0},{0,-1},{0,1}};
    for (size_t i = 0; i < sizeof(sample_offsets) / sizeof(sample_offsets[0]); ++i) {
        int cell = sample_cell + sample_offsets[i].y * Z_MAP_STRIDE + sample_offsets[i].x;
        map->ground_attr[cell] = map->terrain[cell] = 8;
    }
    Z_RebuildCliffs(&level);
    map->combat_seed = 0x1234;
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *parent = burst();
    CHECK(parent && parent->z.debris.slot == 1);
    for (int i = 0; i < 66; ++i) Z_AdvanceAmbientBursts(&view);
    CHECK(parent->remove && fragment_count(Z_FRAGMENT_SOIL) == 12 &&
          !fragment_count(Z_FRAGMENT_CHIP) && !fragment_count(Z_FRAGMENT_SPLASH) &&
          !fragment_count(Z_FRAGMENT_FOAM));
    uint16_t expected = 0xFA2F;
    for (int i = 0; i < 12; ++i) {
        const mobj_t *mo = particle((uint16_t)(i + 2));
        CHECK(mo && mo->z.debris.sprite == 8);
        (void)Z_NextRandom(&expected); /* samples */
        (void)Z_NextRandom(&expected); /* velocity */
        (void)Z_NextRandom(&expected); /* rise */
        (void)Z_NextRandom(&expected); /* lifetime */
    }
    CHECK(map->combat_seed == expected && expected == 0x9a53);
    rts_game_model_destroy(model);
    return 0;
}

static int full_table_case(void) {
    RtsGameModel *model = load();
    CHECK(model);
    zmap_t *map = level.native_data;
    terrain_neighborhood(map, 8);
    for (int slot = 2; slot <= Z_PARTICLE_SLOTS; ++slot) {
        mobj_t *debris = P_SpawnMobj(fixed3_zero(), MT_BUILDING_DEBRIS);
        CHECK(debris);
        debris->z.debris.slot = (uint16_t)slot;
    }
    map->combat_seed = 0x1234;
    zambientview_t view = {0};
    Z_StartAmbientBurst(&view, (ivec2_t){768,768}, 2181);
    mobj_t *parent = burst();
    CHECK(parent && parent->z.debris.slot == 1 && map->combat_seed == 0xFA2F);
    for (int i = 0; i < 66; ++i) Z_AdvanceAmbientBursts(&view);
    uint16_t expected = 0x1234;
    for (int i = 0; i < 4; ++i) Z_NextRandom(&expected); /* burst setup and the unconditional land count */
    CHECK(parent->remove && !burst() && !fragment_count(Z_FRAGMENT_SOIL) &&
          !fragment_count(Z_FRAGMENT_CHIP) && map->combat_seed == expected);
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    CHECK(!soil_case());
    CHECK(!water_case());
    CHECK(!all_world_splashes());
    CHECK(!shoreline_case());
    CHECK(!full_table_case());
    puts("PASS: Z native impact fragment ordering, motion and save replay");
    return 0;
}
