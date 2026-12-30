#include "t_local.h"
#include "engine.h"
#include "z_local.h"
#include "info.h"

#define CHECK(c) RTS_CHECK(c, "Z fire display", #c)

enum { FIRE_DISPLAY_PRESSURE = 400, PEER_NATIVE_STEPS = 10 };

static spritecache_t cache;

static RtsGameModel *load(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z"};
    if (model && rts_game_model_load(model, &config)) return model;
    rts_game_model_destroy(model);
    return NULL;
}

static uint32_t digest(void) {
    uint32_t hash = 2166136261u;
    for (int i = 0; i < screens[0].w * screens[0].h; ++i)
        hash = (hash ^ screens[0].pixels[i]) * 16777619u;
    return hash;
}

static uint32_t box_digest(int left, int top) {
    uint32_t hash = 2166136261u;
    for (int y = top; y < top + 16; ++y)
        for (int x = left; x < left + 16; ++x)
            hash = (hash ^ screens[0].pixels[y * screens[0].w + x]) * 16777619u;
    return hash;
}

static uint32_t draw(mobj_t *const *things, int count, fvec2_t camera) {
    app_t app = {.win = {64, 64}, .cell = {16, 16}, .cam = camera, .cinematic_view = true};
    memset(screens[0].pixels, 0, (size_t)screens[0].w * screens[0].h);
    R_DrawThings(&app, things, count, NULL, &cache, gameinfo, 0);
    return digest();
}

static bool fire_scene(mobj_t **fire_out, mobj_t **shells, mobj_t **crowded) {
    fixed3_t fire_at = fixed3_from_fixed2(fixed2_from_cell((ivec2_t){2, 2}), 0);
    fixed3_t shell_at = fixed3_from_fixed2(fixed2_from_cell((ivec2_t){1, 1}), 0);
    mobj_t *fire = P_SpawnMobj(fire_at, MT_GROUND_FIRE);
    if (!fire) return false;
    fire->z.object_slot = (uint8_t)Z_FreeObjectSlot();
    fire->z.fire = (zfire_t){.sprite = 71, .lifetime = 8, .frame = 3,
                            .frame_count = 4, .native_step = 0};
    fire->core.frame = 5836;
    fire->traits |= MF_RENDERABLE;
    *fire_out = fire;
    for (int i = 0; i < FIRE_DISPLAY_PRESSURE; ++i) {
        shells[i] = P_SpawnMobj(shell_at, MT_SHELL);
        if (!shells[i]) return false;
        crowded[i] = shells[i];
    }
    crowded[FIRE_DISPLAY_PRESSURE] = fire;
    return true;
}

static bool fire_pixels(mobj_t *fire, mobj_t *const *shells, mobj_t *const *crowded,
                        uint32_t *observed) {
    /* Baseline at the actual fire location without including that fire. */
    draw(shells, FIRE_DISPLAY_PRESSURE, (fvec2_t){0, 0});
    uint32_t empty = box_digest(24, 24);

    /* Draw the ordinary fire at a separate location to get its expected pixels. */
    mobj_t ordinary = *fire;
    ordinary.core.position = fixed3_from_fixed2(fixed2_from_cell((ivec2_t){1, 2}), 0);
    mobj_t *one[] = {&ordinary};
    draw(one, 1, (fvec2_t){0, 0});
    uint32_t expected = box_digest(8, 24);

    /* The fire is the 401st and final draw after 400 real shell entries. */
    draw(crowded, FIRE_DISPLAY_PRESSURE + 1, (fvec2_t){0, 0});
    *observed = box_digest(24, 24);
    return *observed != empty && *observed == expected;
}

static bool run_peer(bool offscreen, uint32_t hashes[PEER_NATIVE_STEPS + 1],
                     uint32_t *fire_pixel_hash) {
    RtsGameModel *model = load();
    if (!model) return false;
    bool ok = false;
    netgame = true;
    mobj_t *fire = NULL, *shells[FIRE_DISPLAY_PRESSURE], *crowded[FIRE_DISPLAY_PRESSURE + 1];
    if (!fire_scene(&fire, shells, crowded)) goto done;

    hashes[0] = G_Consistency();
    if (!offscreen) {
        static const int counts[] = {299, 300, 301, 399, 400};
        for (size_t i = 0; i < sizeof(counts) / sizeof(*counts); ++i) {
            draw(shells, counts[i], (fvec2_t){0, 0});
            if (G_Consistency() != hashes[0]) goto done;
        }
        if (!fire_pixels(fire, shells, crowded, fire_pixel_hash)) goto done;
        if (G_Consistency() != hashes[0]) goto done;
    } else {
        draw(crowded, FIRE_DISPLAY_PRESSURE + 1, (fvec2_t){512, 512});
        if (G_Consistency() != hashes[0]) goto done;
    }

    for (uint32_t native_end = 1; native_end <= PEER_NATIVE_STEPS; ++native_end) {
        Z_AdvanceGroundFire(fire, native_end);
        uint32_t before_draw = G_Consistency();
        draw(crowded, FIRE_DISPLAY_PRESSURE + 1,
             offscreen ? (fvec2_t){512, 512} : (fvec2_t){0, 0});
        if (G_Consistency() != before_draw) goto done;
        hashes[native_end] = G_Consistency();
    }
    ok = fire->remove;

done:
    netgame = false;
    rts_game_model_destroy(model);
    return ok;
}

int main(void) {
    RtsGameModel *model = load();
    CHECK(model);
    CHECK(R_InitSprites("data/Z", &level, NULL, 0, &cache));
    V_AllocScreen(64, 64);
    CHECK(screens[0].pixels);
    const spritesheet_t *rsc = R_CacheLookup(&cache, "SPRITES.RSC");
    CHECK(rsc);
    I_SetPalette(rsc->source_palette);

    mobj_t *fire = NULL, *shells[FIRE_DISPLAY_PRESSURE], *crowded[FIRE_DISPLAY_PRESSURE + 1];
    CHECK(fire_scene(&fire, shells, crowded));
    uint32_t hash = G_Consistency();
    uint32_t visible = draw(&fire, 1, (fvec2_t){0, 0});
    uint32_t culled = draw(&fire, 1, (fvec2_t){512, 512});
    CHECK(visible != culled && G_Consistency() == hash);
    Z_AdvanceGroundFire(fire, 2);
    CHECK(!fire->remove && fire->z.fire.frame == 0 && fire->z.fire.lifetime == 0);
    hash = G_Consistency();
    CHECK(draw(crowded, FIRE_DISPLAY_PRESSURE + 1, (fvec2_t){0, 0}) != culled);
    CHECK(draw(crowded, FIRE_DISPLAY_PRESSURE + 1, (fvec2_t){512, 512}) == culled);
    CHECK(G_Consistency() == hash);
    Z_AdvanceGroundFire(fire, PEER_NATIVE_STEPS);
    CHECK(fire->remove && Z_FreeObjectSlot() == fire->z.object_slot);
    rts_game_model_destroy(model);

    uint32_t visible_hashes[PEER_NATIVE_STEPS + 1] = {0};
    uint32_t offscreen_hashes[PEER_NATIVE_STEPS + 1] = {0};
    uint32_t fire_pixel_hash = 0;
    CHECK(run_peer(false, visible_hashes, &fire_pixel_hash));
    CHECK(run_peer(true, offscreen_hashes, NULL));
    for (int step = 0; step <= PEER_NATIVE_STEPS; ++step)
        CHECK(visible_hashes[step] == offscreen_hashes[step]);

    V_FreeScreen();
    R_FreeSpriteCache(&cache);
    printf("PASS: Z fire pixels %08x; netgame-mode hashes match at native steps 0..%d\n",
           fire_pixel_hash, PEER_NATIVE_STEPS);
    return 0;
}
