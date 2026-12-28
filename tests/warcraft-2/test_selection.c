#include "t_local.h"
#include "info.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II selection", #c)

enum { W = 256, BACK = 1, BODY = 2 };

static int footprint(mobj_t *unit, app_t *app, irect_t expected) {
    memset(screens[0].pixels, BACK, W * W);
    R_DrawThings(app, &unit, 1, NULL, NULL, gameinfo, 0);
    uint8_t green = V_NearestIndex(0xff00fc00u);
    for (int y = 0; y < W; ++y)
        for (int x = 0; x < W; ++x) {
            bool edge = irect_contains(expected, (ivec2_t){x, y}) &&
                (x == expected.x || x == expected.x + expected.w - 1 ||
                 y == expected.y || y == expected.y + expected.h - 1);
            CHECK(screens[0].pixels[y * W + x] == (edge ? green : BACK));
        }
    return 0;
}

/* send every click before the next network tic, as during a slow frame */
static int delayed_orders(void) {
    G_InitGame();
    P_InitThinkers();
    level.width        = 32;
    level.height       = 32;
    level.blocked      = calloc(1024, 1);
    level.cell_solid   = calloc(1024, 1);
    level.cell_terrain = calloc(1024, 1);
    level.speeds       = calloc(1, sizeof(*level.speeds));
    CHECK(level.blocked && level.cell_solid && level.cell_terrain && level.speeds);
    level.speeds->class_count   = 2;
    level.speeds->terrain[1][0] = 100;
    app_t   app     = {.win = {640, 480}, .cell = {32, 32}};
    menu_t *hud     = G_InitHUD(&app, "data/WAR2");
    mobj_t *one     = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT( 8.5, 4.5), 0), MT_FOOTMAN);
    mobj_t *two     = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(11.5, 4.5), 0), MT_FOOTMAN);
    mobj_t *units[] = {one, two};
    CHECK(hud && one && two);
    netactive = true;
    for (int mode = 0; mode < 4; ++mode) {
        P_MobjSetSelected(one, true);
        P_MobjSetSelected(two, false);
        bool overlap = mode >= 2;
        bool box     = mode == 3;
        /* move A, release on the map or the status panel, then click or
         * drag over B. The last two cases issue B's order before release. */
        SDL_Event release = {.button = {.type = SDL_MOUSEBUTTONUP,   .button = SDL_BUTTON_LEFT,  .x = overlap ? 494 : 368, .y = 144}};
        SDL_Event order   = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_RIGHT, .x = 494,                 .y = 144}};
        SDL_Event events[] = {
            {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT,  .x = 30,                    .y = 355}},
            {.button = {.type = SDL_MOUSEBUTTONUP,   .button = SDL_BUTTON_LEFT,  .x = 30,                    .y = 355}},
            {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT,  .x = 220,                   .y = 144}},
            {.button = {.type = SDL_MOUSEBUTTONUP,   .button = SDL_BUTTON_LEFT,  .x = mode == 1 ? 165 : 220, .y = 144}},
            {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT,  .x = box ? 325 : 368,       .y = box ? 100 : 144}},
            {.motion = {.type = SDL_MOUSEMOTION,                                 .x = box ? 400 : 368,       .y = box ? 180 : 144}},
            overlap ? order : release,
            overlap ? release : order,
            {.button = {.type = SDL_MOUSEBUTTONUP,   .button = SDL_BUTTON_RIGHT, .x = 494,                   .y = 144}},
        };
        for (size_t i = 0; i < sizeof(events) / sizeof(*events); ++i) {
            if (!t_hud_event(hud, &app, units, 2, &events[i])) {
                G_Responder(&app, &level, units, 2, NULL, NULL, gameinfo, &events[i]);
            }
        }
        ticcmd_t first, second, empty;
        G_BuildTiccmd(&first);
        G_BuildTiccmd(&second);
        G_BuildTiccmd(&empty);
        CHECK(!app.dragging_select && !hud->lifted && !P_MobjIsSelected(one) && P_MobjIsSelected(two));
        CHECK(first.order == TC_MOVE && first.count == 1 && first.units[0] == one->id);
        CHECK(second.order == TC_ORDER && second.count == 1 && second.units[0] == two->id);
        CHECK(empty.order == TC_NONE);
        G_RunTiccmd(consoleplayer, &first);
        G_RunTiccmd(consoleplayer, &second);
        CHECK(fixed2_equal(one->movement.goal, FIXED2_LIT( 6.5, 4.5)));
        CHECK(fixed2_equal(two->movement.goal, FIXED2_LIT(15.5, 4.5)));
    }
    netactive = false;
    G_ShutdownHUD();
    P_FreeLevel(&level);
    return 0;
}

int        main(void) {
    G_InitGame();
    P_InitThinkers();
    level.width = level.height = 16;
    app_t app = {.win = {W, W}, .cell = {32, 32}};
    V_AllocScreen(W, W);
    uint32_t palette[256] = {0};
    palette[BACK] = 0xff404040u;
    palette[BODY] = 0xfffc0000u;
    palette[3] = 0xff00fc00u;
    I_SetPalette(palette);
    /* Independently authored expected extents: infantry, ship, barracks,
     * town hall. Sprite box sizes (31/70/95/126) do not determine these. */
    static const struct { int type; irect_t rect; } cases[] = {
        {1, {112, 112, 32, 32}}, {39, {96, 96, 64, 64}},
        {61, {80, 80, 96, 96}}, {75, {64, 64, 128, 128}},
    };
    mobj_t *units[4];
    for (int i = 0; i < 4; ++i) {
        units[i] = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4, 4), 0), cases[i].type);
        CHECK(units[i]);
        P_MobjSetSelected(units[i], true);
        RTS_RUN(footprint(units[i], &app, cases[i].rect));
    }
    app.cam = (fvec2_t){3.25f, -5.75f};
    app.cell = (isize2_t){40, 24};
    RTS_RUN(footprint(units[0], &app, (irect_t){143, 78, 40, 24}));
    app.cam = (fvec2_t){0};
    app.cell = (isize2_t){32, 32};
    /* A synthetic wide sprite covers the entire footprint, so every
     * selection pixel must be occluded. Exercise both world draw paths
     * and put the selected unit last to detect per-unit mark ordering. */
    spritesheet_t sprite = {0};
    CHECK(R_AllocSpriteCells(&sprite, 1));
    sprite.frame_size = (isize2_t){160, 160};
    sprite.cells[0].rect = sprite.cells[0].bounds = (irect_t){0, 0, 160, 160};
    sprite.cells[0].ground_point = (ivec2_t){80, 80};
    sprite.images[0].indices = malloc(160 * 160);
    CHECK(sprite.images[0].indices);
    memset(sprite.images[0].indices, BODY, 160 * 160);
    memcpy(sprite.source_palette, palette, sizeof(palette));
    CHECK(R_InitSpriteDef(&sprite, 1, 1) && R_InstallSpriteCell(&sprite, 0, 0, 0, false));
    mobj_t *drawn[] = {units[1], units[0]};
    P_MobjSetSelected(units[1], false);
    spritesheet_t transparent = sprite;
    spriteimage_t blank = {.indices = calloc(160 * 160, 1)};
    CHECK(blank.indices);
    transparent.images = &blank;
    const spritesheet_t *bound[W2_SPRITE_COUNT] = {0};
    bound[units[1]->core.sprite_id] = &sprite;
    bound[units[0]->core.sprite_id] = &transparent;
    spritecache_t cache = {.sprites = bound, .numsprites = W2_SPRITE_COUNT};
    for (int path = 0; path < 4; ++path) {
        memset(screens[0].pixels, BACK, W * W);
        const spritecache_t *images = path >= 2 ? &cache : NULL;
        if (path & 1) R_RenderPlayerView(&app, &level, NULL, drawn, 2, &sprite, images, gameinfo, 0);
        else R_DrawThings(&app, drawn, 2, &sprite, images, gameinfo, 0);
        for (int y = 0; y < W; ++y)
            for (int x = 0; x < W; ++x)
                CHECK(screens[0].pixels[y * W + x] ==
                      (irect_contains((irect_t){48, 48, 160, 160}, (ivec2_t){x, y}) ? BODY : BACK));
    }
    /* the mine remains clickable through transparent parts of the balloon.
     * With only the balloon present, retain the usual bounding box. */
    mobj_t *mine  = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4, 4), 0), MT_GOLD_MINE);
    mobj_t *flyer = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4, 4), 0), MT_ZEPPELIN);
    CHECK(mine && flyer);
    mine->owner                    = 15;
    flyer->owner                   = consoleplayer;
    bound[mine->core.sprite_id]    = &sprite;
    bound[flyer->core.sprite_id]   = &transparent;
    blank.indices[80 * 160 + 80]   = BODY;
    for (int i = 0; i < 2; ++i) {
        mobj_t *actors[2] = {0};
        actors[i]         = flyer;
        actors[1 - i]     = mine;
        CHECK(R_PickUnit(&app, &level, actors, 2, NULL, &cache, gameinfo, 128, 128, -1) == i);
        CHECK(R_PickUnit(&app, &level, actors, 2, NULL, &cache, gameinfo, 128, 129, -1) == 1 - i);
        CHECK(R_PickUnit(&app, &level, actors, 2, NULL, &cache, gameinfo, 128, 128, 15) == 1 - i);
        CHECK(R_PickUnit(&app, &level, actors, 2, NULL, &cache, gameinfo, 128, 129, consoleplayer) == i);
    }
    P_MobjSetHidden(flyer, true);
    mobj_t *both[] = {mine, flyer};
    CHECK(R_PickUnit(&app, &level, both, 2, NULL, &cache, gameinfo, 128, 128, -1) == 0);

    /* hidden units cannot leave a selection mark behind */
    P_MobjSetHidden(units[0], true);
    RTS_RUN(footprint(units[0], &app, (irect_t){0}));
    free(blank.indices);
    R_FreeSprite(&sprite);
    V_FreeScreen();
    P_FreeLevel(&level);
    RTS_RUN(delayed_orders());
    puts("PASS: tile footprints, camera/cell scaling, hidden units, selection beneath sprites and four deferred order sequences");
    return 0;
}
