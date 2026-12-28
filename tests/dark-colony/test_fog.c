#include "t_local.h"
#include "engine.h"
#include "dark-colony.h"
#include "info.h"
#include "gamestat.h"
#include "dc_local.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define PLAYER UINT32_C(0x40000000)
#define ENEMY UINT32_C(0x20000000)

static void clear_sight(void) {
    memset(level.sight.cells, 0, (size_t)level.width * level.height * sizeof(uint32_t));
}

static uint32_t sight(int x, int y) {
    return level.sight.cells[L_Index(&level, x, y)];
}

static void clock_tick(void) {
    int before = level.daylight.tics;
    while (level.daylight.tics == before) P_Ticker();
}

static void idle(mobj_t *actor) { (void)actor; }

static void check_refresh(void) {
    P_InitThinkers();
    level.daylight = (daylight_t){0};
    clear_sight();
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(24.5, 24.5), 0), MT_TROOPER);
    mobj_t *base = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4.5, 4.5), 0), MT_EXCOPOD);
    assert(unit && base);
    unit->thinker.function = base->thinker.function = idle;
    level.exo_income[0] = 17;
    level.player_resources[0][0] = 100;
    P_UpdateSight();
    assert(sight(31, 24) & PLAYER);
    assert(!(sight(32, 24) & PLAYER));
    unit->core.position = fixed3_from_fixed2(FIXED2_LIT(25.5, 24.5), 0);
    while (leveltime < 31) {
        P_Ticker();
        assert(!(sight(32, 24) & PLAYER));
    }
    P_Ticker();
    assert(sight(32, 24) & PLAYER);
    assert(sight(17, 24) == SIGHT_EXPLORED);
    while (leveltime < 64) {
        level.sight.cells[L_Index(&level, 47, 47)] = PLAYER | SIGHT_EXPLORED;
        P_Ticker();
        int clock  = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        int before = (leveltime - 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        assert(!!(sight(47, 47) & PLAYER) == (clock == before || clock % DC_SIGHT_PERIOD != 0));
        assert(level.player_resources[0][0] == 100 + clock / 16 * 17);
    }
    P_FreeThinkers();
}

static void check_hidden_ui_and_minimap(void) {
    P_InitThinkers();
    level.daylight.weight = 0;
    level.sight.allies[0] = PLAYER;
    level.sight.allies[1] = ENEMY;
    clear_sight();
    mobj_t *friendly = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(8.5, 8.5), 0), MT_TROOPER);
    mobj_t *hidden = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14.5, 8.5), 0), MT_GREY);
    assert(friendly && hidden);
    hidden->team = hidden->owner = 1;
    friendly->traits |= MF_SELECTABLE;
    hidden->traits |= MF_SELECTABLE;
    level.sight.cells[L_Index(&level, 8, 8)] = PLAYER | SIGHT_EXPLORED;
    level.sight.cells[L_Index(&level, 8, 8)] |= ENEMY;
    level.sight.cells[L_Index(&level, 14, 8)] = ENEMY | SIGHT_EXPLORED;
    assert(P_VisibleTo(hidden, friendly)); /* Team one's current sight is independent. */
    assert(!P_VisibleToPlayer(hidden));

    app_t app = {.win = {640, 480}, .cell = {32, 32}, .cam = {0, -1000}};
    float sx, sy;
    R_MapPositionToScreen(&app, &level, hidden->core.position, &sx, &sy);
    mobj_t *units[] = {friendly, hidden};
    assert(R_PickUnit(&app, &level, units, 2, NULL, NULL, NULL,
                      (int)floorf(sx), (int)floorf(sy), -1) == -1);
    level.sight.cells[L_Index(&level, 14, 8)] |= PLAYER;
    assert(R_PickUnit(&app, &level, units, 2, NULL, NULL, NULL,
                      (int)floorf(sx), (int)floorf(sy), -1) == 1);

    uint32_t palette[256];
    for (int i = 0; i < 256; ++i) palette[i] = 0xff000000u | (unsigned)i * 0x010101u;
    I_SetPalette(palette);
    V_AllocScreen(3, 1);
    memset(screens[0].pixels, 200, 3);
    level.sight.cells[L_Index(&level, 0, 47)] = 0;
    level.sight.cells[L_Index(&level, 16, 47)] = SIGHT_EXPLORED;
    level.sight.cells[L_Index(&level, 32, 47)] = PLAYER | SIGHT_EXPLORED;
    R_DrawMinimapFog(&level, (irect_t){0, 0, 3, 1});
    assert(screens[0].pixels[0] == 0);
    assert(screens[0].pixels[1] > 0 && screens[0].pixels[1] < 200);
    assert(screens[0].pixels[2] == 200);
    V_FreeScreen();
    P_FreeThinkers();
    level.sight.allies[0] = PLAYER;
    level.sight.allies[1] = ENEMY;
    clear_sight();
}

static void check_native_minimap_ovh(void) {
    assert(G_DoLoadLevel("data/DCOLONY/SCENARIO/HUMAN/HUMAN03.MAP", &level));
    assert(level.width == 112 && level.height == 98 && P_InitSight());
    blob_t ovh;
    assert(W_ReadFile("data/DCOLONY/SCENARIO/HUMAN/HUMAN03.OVH", &ovh));
    assert(ovh.size == 2 * 96 * 84);
    V_AllocScreen(96, 84);

    /* Each group starts with unseen, remembered, our sight and team one's
     * sight. The first four cells match the DC.EXE sample in the trace. */
    const uint32_t states[] = {0, SIGHT_EXPLORED, PLAYER | SIGHT_EXPLORED, ENEMY | SIGHT_EXPLORED};
    for (int y = 0; y < level.height; ++y)
        for (int x = 0; x < level.width; ++x)
            level.sight.cells[L_Index(&level, x, y)] = states[(97 - y + x) & 3];
    for (int shared = 0; shared <= 1; ++shared) {
        level.sight.allies[consoleplayer] = PLAYER | (shared ? ENEMY : 0);
        for (int step = 1; step <= 2; ++step) {
            DC_DrawMinimapTerrain(&level, (irect_t){0, 0, 96 / step, 84 / step});
            for (int y = 0; y < 84; y += step) {
                for (int x = 0; x < 96; x += step) {
                    int state = (x * 112 / 96 + y * 98 / 84) & 3;
                    int plane = state == 1 || (state == 3 && !shared);
                    uint8_t want = state ? ovh.bytes[(plane * 84 + y) * 96 + x] : 0;
                    assert(screens[0].pixels[y / step * screens[0].w + x / step] == want);
                }
            }
        }
    }
    V_FreeScreen();
    W_FreeFile(&ovh);
    P_FreeLevel(&level);
}

static int reference_corner(ivec2_t corner) {
    int sum = 0;
    for (int y = corner.y - 1; y <= corner.y; ++y)
        for (int x = corner.x - 1; x <= corner.x; ++x) {
            ivec2_t cell = {x < 0 ? 0 : x >= level.width ? level.width - 1 : x,
                           y < 0 ? 0 : y >= level.height ? level.height - 1 : y};
            cell.y = L_ScreenY(&level, cell.y);
            sum += P_SightBrightness(&level, cell);
        }
    return sum >> 2;
}

static void check_render_equivalence(void) {
    uint32_t palette[256];
    for (int i = 0; i < 256; ++i) palette[i] = 0xff000000u | (unsigned)i * 0x010101u;
    I_SetPalette(palette);
    V_AllocScreen(640, 128);
    for (int y = 0; y < level.height; ++y)
        for (int x = 0; x < level.width; ++x)
            level.sight.cells[L_Index(&level, x, y)] = (x + 2 * y) % 3 == 0 ? 0 :
                (x + 2 * y) % 3 == 1 ? SIGHT_EXPLORED : PLAYER | SIGHT_EXPLORED;
    const isize2_t sizes[] = {{16, 16}, {23, 37}, {32, 32}, {48, 48}};
    const fvec2_t cameras[] = {{0, 0}, {-15.75f, -51.25f}, {7.5f, 3.75f}, {-1100, -1100}};
    const ivec2_t offsets[] = {{0, 0}, {-16, -51}, {8, 4}, {-1100, -1100}};
    for (unsigned s = 0; s < sizeof(sizes) / sizeof(*sizes); ++s)
        for (unsigned c = 0; c < sizeof(cameras) / sizeof(*cameras); ++c) {
            app_t app = {.win = {640, 128}, .cell = sizes[s], .cam = cameras[c]};
            ivec2_t offset = offsets[c];
            ivec2_t first = {(int)floorf(-(float)offset.x / app.cell.w),
                             (int)floorf(-(float)offset.y / app.cell.h)};
            ivec2_t start = {first.x * app.cell.w + offset.x, first.y * app.cell.h + offset.y};
            for (int y = 0; y < 128; ++y)
                for (int x = 0; x < 640; ++x) screens[0].pixels[y * 640 + x] = (uint8_t)(x * 17 + y * 31);
            R_DrawFog(&app, &level);
            for (int y = 0; y < 128; ++y)
                for (int x = 0; x < 640; ++x) {
                    int expected = (uint8_t)(x * 17 + y * 31);
                    if (x < G_WorldViewportWidth(&app) && x >= start.x && y >= start.y) {
                        ivec2_t source = {(x - start.x) * 32 / app.cell.w, (y - start.y) * 32 / app.cell.h};
                        ivec2_t cell = ivec2_add(first, (ivec2_t){source.x / 32, source.y / 32});
                        int corners[4] = {0};
                        if (L_Contains(&level, cell.x, cell.y)) {
                            corners[0] = reference_corner(cell);
                            corners[1] = reference_corner(ivec2_add(cell, (ivec2_t){1, 0}));
                            corners[2] = reference_corner(ivec2_add(cell, (ivec2_t){0, 1}));
                            corners[3] = reference_corner(ivec2_add(cell, (ivec2_t){1, 1}));
                        }
                        int light = R_FogSample(corners, (ivec2_t){source.x % 32, source.y % 32}) * 255 / 16;
                        expected = expected * light / 255;
                    }
                    assert(screens[0].pixels[y * 640 + x] == expected);
                }
        }
    clear_sight();
    palette[0] = 0xffff0000u;
    palette[17] = 0xff000000u;
    I_SetPalette(palette);
    app_t app = {.win = {640, 128}, .cell = {32, 32}};
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level);
    assert(screens[0].pixels[0] == 17); /* Black need not be palette index zero. */
    V_FreeScreen();
}

static void check_detection(void) {
    clear_sight();
    mobj_t *detector = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(24.5, 24.5), 0), MT_TROOPER);
    mobj_t *mine = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(26.5, 24.5), 0), MT_HUMAN_MINE);
    assert(detector && mine);
    detector->traits |= MF_DETECTOR;
    mine->team = mine->owner = 1;
    int near = L_Index(&level, 26, 24);
    level.tile_flags[near] = MAP_SIGHT_PASS | MAP_SIGHT_NEAR;
    P_UpdateSight();
    assert(P_Detectors(mine) == PLAYER); /* Detection still visits near-only terrain. */
    assert(!P_VisibleToPlayer(mine));
    level.tile_flags[near] = MAP_SIGHT_PASS;
    P_UpdateSight();
    assert(P_VisibleToPlayer(mine));
    level.tile_flags[L_Index(&level, 25, 24)] = 0;
    P_UpdateSight();
    assert(!P_Detectors(mine) && !P_VisibleToPlayer(mine));
    detector->traits |= MF_FLY;
    P_UpdateSight();
    assert(P_Detectors(mine) == PLAYER && P_VisibleToPlayer(mine));
    detector->hp = 0;
    P_UpdateSight();
    assert(!P_Detectors(mine));
    level.tile_flags[L_Index(&level, 25, 24)] = MAP_SIGHT_PASS;
    P_FreeThinkers();
}

static void check_human02(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/HUMAN/HUMAN02.MAP"};
    assert(model && rts_game_model_load(model, &config));
    int visible = 0;
    for (int i = 0; i < level.width * level.height; ++i)
        visible += !!(level.sight.cells[i] & level.sight.allies[consoleplayer]);
    assert(visible == 411);
    printf("Human02: %d initially visible cells at retail sight distances\n", visible);
    assert(P_SightBrightness(&level, (ivec2_t){54, 55}) == 16); /* Exo-Ctr. */
    assert(P_SightBrightness(&level, (ivec2_t){64, 52}) == 16); /* Landing beacon. */
    int credits = level.player_resources[0][0], day_tics = level.daylight.tics;
    assert(level.exo_income[0] == 3);
    for (int tick = 1; tick <= 120; ++tick) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
        int clock = tick * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        assert(leveltime == tick);
        assert(level.player_resources[0][0] == credits + (clock / 16) * 3);
        assert(level.daylight.tics == day_tics + clock);
        assert(P_SightBrightness(&level, (ivec2_t){54, 55}) == 16);
    }
    rts_game_model_destroy(model);
}

static void benchmark(void) {
    if (!getenv("OPEN_RTS_BENCH_FOG")) return;
    P_InitThinkers();
    level.width = level.height = 128;
    assert(P_InitSight());
    mobjtype_t observer = {.sight = {10, 10, false}};
    for (int i = 0; i < 800; ++i) {
        mobj_t *actor = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20 + i % 80, 20 + i / 80), 0), MT_TROOPER);
        assert(actor);
        actor->info = &observer;
    }
    uint64_t start = SDL_GetPerformanceCounter();
    for (int i = 0; i < 200; ++i) P_UpdateSight();
    double sight_ms = (SDL_GetPerformanceCounter() - start) * 1000.0 / SDL_GetPerformanceFrequency() / 200;
    observer.sight.day = observer.sight.night = 5;
    start = SDL_GetPerformanceCounter();
    for (int i = 0; i < 200; ++i) P_UpdateSight();
    double same_area_ms = (SDL_GetPerformanceCounter() - start) * 1000.0 / SDL_GetPerformanceFrequency() / 200;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        ((mobj_t *)th)->traits |= MF_DETECTOR;
    start = SDL_GetPerformanceCounter();
    for (int i = 0; i < 200; ++i) P_UpdateSight();
    double detector_ms = (SDL_GetPerformanceCounter() - start) * 1000.0 / SDL_GetPerformanceFrequency() / 200;
    uint32_t palette[256];
    for (int i = 0; i < 256; ++i) palette[i] = 0xff000000u | (unsigned)i * 0x010101u;
    I_SetPalette(palette);
    V_AllocScreen(1920, 1080);
    app_t app = {.win = {1920, 1080}, .cell = {32, 32}};
    for (int y = 0; y < level.height; ++y)
        for (int x = 0; x < level.width; ++x)
            level.sight.cells[L_Index(&level, x, y)] = x < 12 ? PLAYER | SIGHT_EXPLORED : x < 24 ? SIGHT_EXPLORED : 0;
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level); /* Warm palette lookup tables. */
    start = SDL_GetPerformanceCounter();
    for (int i = 0; i < 200; ++i) {
        memset(screens[0].pixels, 255, (size_t)screens[0].w * screens[0].h);
        R_DrawFog(&app, &level);
    }
    double draw_ms = (SDL_GetPerformanceCounter() - start) * 1000.0 / SDL_GetPerformanceFrequency() / 200;
    printf("fog benchmark: 800 radius-10 observers %.3f ms/pass; radius-5 %.3f ms/pass; radius-5 detectors %.3f ms/pass; 1920x1080 draw %.3f ms/frame\n",
           sight_ms, same_area_ms, detector_ms, draw_ms);
    V_FreeScreen();
    P_FreeLevel(&level);
}

static void check_render(void) {
    uint32_t palette[256];
    for (int i = 0; i < 256; ++i)
        palette[i] = 0xff000000u | (unsigned)i * 0x010101u;
    palette[1] = 0xff00ff00u;
    palette[2] = 0xffff0000u;
    I_SetPalette(palette);
    V_AllocScreen(640, 128);
    app_t app = {.win = {640, 128}, .cell = {32, 32}};
    uint32_t pixels[640 * 128];
    clear_sight();
    for (int y = 0; y < level.height; ++y)
        level.sight.cells[L_Index(&level, 0, y)] = PLAYER | SIGHT_EXPLORED;
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level);
    V_ReadPixels(pixels, 640 * 4);
    assert((pixels[32 * 640] & 255) == 255);
    assert((pixels[32 * 640 + 31] & 255) == 127);
    assert((pixels[32 * 640 + 32] & 255) == 127);
    assert((pixels[32 * 640 + 63] & 255) == 0);
    assert((pixels[32 * 640 + 600] & 255) == 255); /* HUD is outside fog. */
    app.cam = (fvec2_t){-16, 0};
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level);
    V_ReadPixels(pixels, 640 * 4);
    assert((pixels[32 * 640 + 15] & 255) == 127);
    assert((pixels[32 * 640 + 47] & 255) == 0);
    /* With a frame clock, fog eases between sight refreshes the way
     * Warcraft 2000 relaxes its light map, then settles on the native shade. */
    app.cam = (fvec2_t){0, 0};
    clear_sight();
    app.ticks_ms = 1000;
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level);
    for (int i = 0; i < level.width * level.height; ++i)
        level.sight.cells[i] = PLAYER | SIGHT_EXPLORED;
    int previous = 0;
    for (uint32_t t = 1016; t <= 1064; t += 16) {
        app.ticks_ms = t;
        V_BeginFrame(0xffffffffu);
        R_DrawFog(&app, &level);
        V_ReadPixels(pixels, 640 * 4);
        int shade = pixels[64 * 640 + 64] & 255;
        assert(shade > previous && shade < 255);
        previous = shade;
    }
    app.ticks_ms = 2000;
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level);
    V_ReadPixels(pixels, 640 * 4);
    assert((pixels[64 * 640 + 64] & 255) == 255);
    app.ticks_ms = 0;
    /* Scene rows use the map's bottom-up coordinates; a bright bottom row
     * must not reveal the top of the map after camera movement. */
    clear_sight();
    for (int x = 0; x < level.width; ++x)
        level.sight.cells[L_Index(&level, x, 0)] = PLAYER | SIGHT_EXPLORED;
    app.cam = (fvec2_t){0, -(level.height - 2) * 32};
    V_BeginFrame(0xffffffffu);
    R_DrawFog(&app, &level);
    V_ReadPixels(pixels, 640 * 4);
    assert((pixels[0] & 255) == 0);
    assert((pixels[63 * 640] & 255) == 255);
    /* A cell rectangle starts at its top edge, whereas world positions use
     * the bottom-up point transform. Terrain and fog must cover the same row. */
    uint32_t colors[] = {0xffff0000, 0xff00ff00};
    level_t rows = {.width = 1, .height = 2, .cell_colors = colors,
                    .render_capabilities = MAP_RENDER_CAP_CELL_COLORS};
    tileset_t tiles = {0};
    app.cam = (fvec2_t){0, 0};
    V_BeginFrame(0xff000000u);
    R_DrawLevel(&app, &rows, &tiles);
    V_ReadPixels(pixels, 640 * 4);
    assert(pixels[0] == 0xff00ff00 && pixels[32 * 640] == 0xffff0000);
    /* DC.EXE 0x40a7b3: terrain reads light-selector row night_weight*7>>8. */
    uint8_t texels[32 * 32];
    memset(texels, 5, sizeof(texels));
    uint16_t ids[] = {0};
    level_t ground = {.width = 1, .height = 1, .tile_ids = ids};
    tileset_t night = {.indices = texels, .count = 1, .tile_w = 32, .tile_h = 32,
                       .light_row_count = 8};
    memcpy(night.palette, palette, sizeof(palette));
    for (int row = 0; row < 8; ++row) {
        for (int i = 0; i < 256; ++i) night.light_rows[row][i] = (uint8_t)i;
        night.light_rows[row][5] = (uint8_t)(10 + row);
    }
    const struct { int weight, index; } shades[] = {{0, 10}, {36, 10}, {37, 11}, {128, 13}, {256, 17}};
    for (unsigned i = 0; i < sizeof(shades) / sizeof(*shades); ++i) {
        ground.daylight.weight = shades[i].weight;
        V_BeginFrame(0xff000000u);
        R_DrawLevel(&app, &ground, &night);
        assert(screens[0].pixels[0] == shades[i].index);
        assert(screens[0].pixels[31 * screens[0].w + 31] == shades[i].index);
    }
    V_FreeScreen();
}

// use the observed slot codes from the scout flyby, including the
// research site which is recorded before its icon becomes available.
static void check_memory(void) {
    G_InitGame();
    P_InitThinkers();
    clear_sight();
    level.daylight = (daylight_t){0};
    resourcevent_t vent = {.cell = {18, 11}, .attachment = FIXED2_LIT(18.5, 11.5), .rate = 15, .amount = 15000, .active = true};
    level.resource_vents      = &vent;
    level.resource_vent_count = 1;
    mobj_t *scout  = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(17.5, 10.5), 0), MT_SCOUT);
    mobj_t *well   = P_SpawnMobj(fixed3_from_fixed2(vent.attachment, 0), MT_VENT);
    mobj_t *tower  = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20.5, 11.5), 0), MT_XENO_TOWER);
    mobj_t *site   = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(21.5,  8.5), 0), MT_RESEARCH_SITE);
    mobj_t *patrol = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(17.5, 11.5), 0), MT_GREY);
    assert(scout && well && tower && site && patrol);
    well->resource_vent_index = 0;
    well->team = site->team = DC_TEAM_RESEARCH;
    tower->owner = tower->team = patrol->owner = patrol->team = 2;
    A_DC_Vent(well);
    P_UpdateSight();
    assert(P_VisibleToPlayer(tower) && P_VisibleToPlayer(well) && !P_VisibleToPlayer(site));
    assert(((sight(18, 11) >> 10) & 255) == 16);
    assert(((sight(20, 11) >> 10) & 255) == 34);
    assert(((sight(21,  8) >> 10) & 255) == 8);
    assert(!P_SightMemory(NULL));
    scout->core.position = fixed3_from_fixed2(FIXED2_LIT(3.5, 3.5), 0);
    P_UpdateSight();
    const sightmemory_t *images = NULL;
    assert(P_SightMemory(&images) == 2);
    assert(images[0].type_id == MT_VENT && images[1].type_id == MT_XENO_TOWER && images[1].team == 2);
    assert(!P_VisibleToPlayer(tower) && !P_VisibleToPlayer(well));
    assert(!images[1].id && !images[1].hp && images[1].core.frame == states[S_XDEPLOY_STND1].frame);
    vent.active = false;
    P_RemoveMobj(tower);
    assert(P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(3.5, 4.5), 0), MT_RSCHPOD));
    P_UpdateSight();
    assert(P_SightMemory(&images) == 3 && images[0].type_id == MT_RESEARCH_SITE);
    patrol->core.position = fixed3_from_fixed2(FIXED2_LIT(20.5, 10.5), 0);
    level.sight.allies[0] |= PLAYER >> 2;
    P_UpdateSight();
    assert(P_VisibleToPlayer(site) && !P_SightMemory(NULL));
    assert(!(sight(18, 11) & gameinfo->sight_history) && !(sight(20, 11) & gameinfo->sight_history));
    level.sight.allies[0] = PLAYER;
    P_UpdateSight();
    assert(P_SightMemory(&images) == 1 && images[0].type_id == MT_RESEARCH_SITE);
    level.resource_vents      = NULL;
    level.resource_vent_count = 0;
    P_FreeThinkers();

    // seeing just one corner identifies a city module. An upgrade
    // outside sight must not replace its last observed picture.
    clear_sight();
    scout = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(22.5, 30.5), 0), MT_SCOUT);
    mobj_t *factory = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(31, 30), 0), MT_ROBOPOD);
    assert(scout && factory);
    DC_AssignTeam(factory, 2);
    P_UpdateSight();
    assert((sight(30, 30) & PLAYER) && !(sight(31, 30) & PLAYER) && P_VisibleToPlayer(factory));
    assert(!(sight(31, 30) & gameinfo->sight_history));
    assert(factory->special.seen_city[DC_TEAM_PLAYER] == MT_ROBOPOD);
    scout->core.position = fixed3_from_fixed2(FIXED2_LIT(3.5, 3.5), 0);
    P_UpdateSight();
    P_ApplyActorTypeDefaults(factory, actor_type_by_id(MT_ROBOPOD2));
    assert(!P_VisibleToPlayer(factory));
    assert(P_SightMemory(&images) == 1 && images[0].type_id == MT_ROBOPOD);
    scout->core.position = fixed3_from_fixed2(FIXED2_LIT(22.5, 30.5), 0);
    P_UpdateSight();
    assert(P_VisibleToPlayer(factory) && !P_SightMemory(NULL));
    P_FreeThinkers();
}

int main(void) {
    for (int i = 0; i < num_actor_types; ++i) {
        const mobjtype_t *type = &actor_types[i];
        if (!type->sight.day && !type->sight.night) continue;
        assert(type->native_type_id < GAMESTAT_UNIT_COUNT);
        const int *native = dc_gamestat_units[type->native_type_id].values;
        assert(type->sight.day == native[GAMESTAT_UNIT_OBS_DAY]);
        assert(type->sight.night == native[GAMESTAT_UNIT_OBS_NIGHT]);
    }
    P_InitThinkers();
    level.width = level.height = 48;
    level.blocked = calloc(48 * 48, 1);
    level.tile_flags = malloc(48 * 48 * sizeof(uint16_t));
    assert(level.blocked && level.tile_flags && P_InitSight());
    for (int i = 0; i < 48 * 48; ++i) level.tile_flags[i] = MAP_SIGHT_PASS;
    /* Native root table 0x483fbc: exact full-circle counts, not a square or
     * Manhattan-distance approximation. */
    const int counts[] = {5, 13, 29, 49, 81, 113, 149, 197, 253, 317};
    for (int radius = 1; radius <= 10; ++radius) {
        clear_sight();
        P_RevealSight((ivec2_t){24, 24}, radius, PLAYER, false);
        int count = 0;
        for (int y = 0; y < 48; ++y) {
            for (int x = 0; x < 48; ++x) {
                bool expected = (x - 24) * (x - 24) + (y - 24) * (y - 24) <= radius * radius;
                assert((sight(x, y) != 0) == expected);
                count += sight(x, y) != 0;
            }
        }
        assert(count == counts[radius - 1]);
    }
    clear_sight();
    level.tile_flags[L_Index(&level, 17, 16)] = 0;
    P_RevealSight((ivec2_t){16, 16}, 4, PLAYER, false);
    assert(sight(17, 16) == (PLAYER | SIGHT_EXPLORED));
    assert(sight(18, 16) == 0);
    assert(sight(16, 20) == (PLAYER | SIGHT_EXPLORED));
    P_RevealSight((ivec2_t){16, 16}, 4, PLAYER, true);
    assert(sight(18, 16) == (PLAYER | SIGHT_EXPLORED));
    level.tile_flags[L_Index(&level, 17, 16)] = MAP_SIGHT_PASS;
    level.tile_flags[L_Index(&level, 18, 16)] = MAP_SIGHT_PASS | MAP_SIGHT_NEAR;
    clear_sight();
    P_RevealSight((ivec2_t){16, 16}, 4, PLAYER, false);
    assert(sight(18, 16) == SIGHT_EXPLORED);
    assert(P_SightBrightness(&level, (ivec2_t){18, 16}) == 10);
    assert(sight(19, 16) == (PLAYER | SIGHT_EXPLORED));
    P_UpdateSight();
    assert(sight(19, 16) == SIGHT_EXPLORED);
    clear_sight();
    P_RevealSight((ivec2_t){0, 0}, 2, PLAYER, false);
    assert(sight(0, 2) == (PLAYER | SIGHT_EXPLORED));
    assert(sight(2, 0) == (PLAYER | SIGHT_EXPLORED));
    assert(!sight(31, 31));
    clear_sight();
    P_RevealSight((ivec2_t){16, 16}, 2, ENEMY, false);
    assert(sight(16, 16) == ENEMY);
    assert(P_SightBrightness(&level, (ivec2_t){16, 16}) == 0);
    level.sight.allies[0] |= ENEMY;
    P_RevealSight((ivec2_t){16, 16}, 2, ENEMY, false);
    assert(P_SightBrightness(&level, (ivec2_t){16, 16}) == 16);
    level.sight.allies[0] = PLAYER;

    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(8.5, 8.5), 0), MT_TROOPER);
    mobj_t *enemy = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14.5, 8.5), 0), MT_GREY);
    assert(unit && enemy);
    enemy->team = enemy->owner = 1;
    enemy->allegiance = ALLEGIANCE_ENEMY;
    clear_sight();
    level.daylight.weight = 0;
    P_UpdateSight();
    assert(P_VisibleToPlayer(enemy));
    assert(P_VisibleTo(unit, enemy));
    assert(unit->info->sight.day == 7 && unit->info->sight.night == 4);
    assert(enemy->info->sight.day == 4 && enemy->info->sight.night == 7);
    assert(!P_VisibleTo(enemy, unit)); /* Grey's daytime radius is four. */
    level.daylight.weight = 256;
    P_UpdateSight();
    assert(!P_VisibleToPlayer(enemy));
    assert(!P_VisibleTo(unit, enemy));
    assert(P_VisibleTo(enemy, unit)); /* Its nighttime radius is seven. */
    assert(P_SightBrightness(&level, (ivec2_t){14, 8}) == 10);
    enemy->hp = 0;
    unit->hp = 0;
    P_UpdateSight();
    assert(P_SightBrightness(&level, (ivec2_t){8, 8}) == 10);
    P_FreeThinkers();
    check_refresh();
    check_detection();
    level.daylight = (daylight_t){.phase = 1, .duration = 4, .transition = 2};
    P_Ticker(); assert(level.daylight.tics == 0); /* 33 ms is not a native tic. */
    clock_tick(); assert(level.daylight.weight == 128);
    clock_tick(); assert(level.daylight.weight == 256);
    clock_tick(); clock_tick(); clock_tick();
    assert(level.daylight.phase == 0 && level.daylight.weight == 256);
    clock_tick(); assert(level.daylight.weight == 128);
    clock_tick(); assert(level.daylight.weight == 0);

    const int edge[4] = {0, 16, 0, 16};
    assert(R_FogSample(edge, (ivec2_t){0, 0}) == 0);
    assert(R_FogSample(edge, (ivec2_t){15, 12}) == 7);
    assert(R_FogSample(edge, (ivec2_t){16, 12}) == 8);
    assert(R_FogSample(edge, (ivec2_t){31, 31}) == 16);
    const int diagonal[4] = {0, 0, 0, 16};
    assert(R_FogSample(diagonal, (ivec2_t){16, 16}) == 4);
    assert(R_FogSample(diagonal, (ivec2_t){30, 30}) == 14);
    check_render();
    check_render_equivalence();
    check_hidden_ui_and_minimap();
    check_memory();
    P_FreeLevel(&level);
    assert(!level.sight.cells && !level.tile_flags);
    check_native_minimap_ovh();
    assert(G_DoLoadLevel("data/DCOLONY/SCENARIO/HUMAN/HUMAN01.MAP", &level));
    assert(level.daylight.phase == 0 && level.daylight.weight == 0);
    assert(level.daylight.duration == 6750 && level.daylight.tics == 1500 &&
           level.daylight.transition == 75);
    blob_t map;
    assert(W_ReadFile("data/DCOLONY/SCENARIO/HUMAN/HUMAN01.MAP", &map));
    size_t count = (size_t)level.width * level.height;
    assert(map.size >= 8 + count * 6);
    for (int y = 0; y < level.height; ++y) {
        for (int x = 0; x < level.width; ++x) {
            size_t src = (size_t)L_ScreenY(&level, y) * level.width + x;
            int dst = L_Index(&level, x, y);
            uint16_t flags = read_u16_le(map.bytes + 8 + count * 4 + src * 2);
            assert(level.tile_flags[dst] == (flags | ((flags & 512) ? 0 : MAP_SIGHT_PASS)));
            /* The PTH family byte may block further cells; it never frees an obstacle. */
            assert(!(flags & 512) || level.blocked[dst]);
            assert(level.tile_ids[dst] == read_u16_le(map.bytes + 8 + src * 4));
        }
    }
    W_FreeFile(&map);
    P_FreeLevel(&level);
    check_human02();
    benchmark();
    puts("fog: native circles, pruning, near-only terrain, flying sight, teams, exploration, day/night and interpolation OK");
    return 0;
}
