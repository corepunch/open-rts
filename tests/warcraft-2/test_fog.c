#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II fog", #c)

static int mask_at(const tileset_t *tiles, int tile, int x, int y) {
    return tiles->indices[((size_t)tile * 32 + (size_t)y) * 32 + (size_t)x] != 0;
}

static uint8_t pixel(int x, int y) {
    return screens[0].pixels[(size_t)y * (size_t)screens[0].w + (size_t)x];
}

static int test_fog(const char *bmp) {
    G_InitGame();
    P_FreeLevel(&level);
    level.width = level.height = 5;
    CHECK(P_InitSight());
    uint32_t see = SIGHT_EXPLORED | level.sight.allies[consoleplayer];
    for (int i = 0; i < 25; ++i) level.sight.cells[i] = see;
    level.sight.cells[1 + 2 * 5] = 0;
    level.sight.cells[3 + 2 * 5] = SIGHT_EXPLORED;

    w2_archive_t archive;
    CHECK(w2_archive_open(&archive, "data/WAR2/DATA/MAINDAT.WAR"));
    tileset_t tiles = {0};
    CHECK(w2_decode_tileset(&archive, 1, &tiles));
    w2_archive_close(&archive);
    I_SetPalette(tiles.palette);

    uint8_t terrain = 0;
    for (int i = 1; i < 256; ++i)
        if (tiles.palette[i] & 0x00ffffffu) { terrain = (uint8_t)i; break; }
    CHECK(terrain);
    uint8_t black = V_NearestIndex(0xff000000u);
    CHECK(black != terrain);

    app_t app = {.win = {640, 480}, .cell = {32, 32}, .cam = {176, 16}};
    V_AllocScreen(app.win.w, app.win.h);
    memset(screens[0].pixels, terrain, (size_t)app.win.w * (size_t)app.win.h);
    CHECK(gameinfo->draw_fog);
    gameinfo->draw_fog(&app, &level, &tiles);

    int unseen_x = 176 + 32, seen_y = 16 + 64;
    CHECK(pixel(unseen_x + 4, seen_y + 7) == black);
    CHECK(pixel(unseen_x + 21, seen_y + 18) == black);

    int fog_x = 176 + 96;
    int covered = 0, open = 0;
    for (int py = 0; py < 32; ++py)
        for (int px = 0; px < 32; ++px) {
            uint8_t sample = pixel(fog_x + px, seen_y + py);
            if (((px + py) & 1) == 0) {
                CHECK(sample == black);
                ++covered;
            } else {
                CHECK(sample == terrain);
                ++open;
            }
        }
    CHECK(covered == 512 && open == 512);

    int view_x = 176 + 64;
    int shroud = 0, stipple = 0, clear = 0;
    for (int py = 0; py < 32; ++py)
        for (int px = 0; px < 32; ++px) {
            int left = mask_at(&tiles, 4, px, py);
            int right = mask_at(&tiles, 6, px, py);
            uint8_t sample = pixel(view_x + px, seen_y + py);
            if (left && !right) {
                CHECK(sample == black);
                ++shroud;
            } else if (right && !left) {
                if (((px + py) & 1) == 0) {
                    CHECK(sample == black);
                    ++stipple;
                } else {
                    CHECK(sample == terrain);
                    ++clear;
                }
            } else if (!left && !right) {
                CHECK(sample == terrain);
            }
        }
    CHECK(shroud > 50 && stipple > 50 && clear > 20);

    if (bmp) {
        SDL_Surface *image = SDL_CreateRGBSurfaceWithFormat(0, 160, 96, 32, SDL_PIXELFORMAT_ARGB8888);
        CHECK(image);
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 160; ++x) {
                uint8_t index = pixel(176 + x, 16 + y);
                ((uint32_t *)((uint8_t *)image->pixels + y * image->pitch))[x] =
                    vpalette[index] | 0xff000000u;
            }
        SDL_Surface *rgb = SDL_ConvertSurfaceFormat(image, SDL_PIXELFORMAT_RGB24, 0);
        CHECK(rgb && SDL_SaveBMP(rgb, bmp) == 0);
        SDL_FreeSurface(rgb);
        SDL_FreeSurface(image);
    }

    R_FreeTileset(&tiles);
    P_FreeLevel(&level);
    return 0;
}

static const sightmemory_t *remembered(uint32_t id) {
    const sightmemory_t *images = NULL;
    int                  count  = P_SightMemory(&images);
    for (int i = 0; i < count; ++i) {
        if (images[i].id == id) {
            return &images[i];
        }
    }
    return NULL;
}

/* EARS has a natural mine at (42,39) and the enemy Great Hall at (30,16).
 * Visit both with a scout, leave, destroy the hall out of sight and reload. */
static int                  contacts(void) {
    const char *path = "data/WAR2/EARS.PUD";
    P_InitThinkers();
    CHECK(G_DoLoadLevel(path, &level) && G_LoadLevelData("data/WAR2", &level) && P_InitSight());
    CHECK(P_LoadThings(path) > 0 && consoleplayer == 0);
    uint32_t mine = 0, hall = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->type_id == MT_GOLD_MINE && fixed_floor_int(unit->core.position.x) == 43) {
            mine = unit->id;
        }
        if (unit->type_id == MT_GREAT_HALL && unit->owner == 1) {
            hall = unit->id;
        }
    }
    CHECK(mine && hall);
    mobj_t *scout = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14.5, 65.5), 0), MT_FLYING_MACHINE);
    CHECK(scout);
    scout->owner = scout->team = 0;
    uint32_t id = scout->id;
    fixed3_t home = scout->core.position;
    P_UpdateSight();
    CHECK(!remembered(mine) && !remembered(hall));
    scout->core.position = P_MobjById(mine)->core.position;
    P_UpdateSight();
    CHECK(remembered(mine) && !remembered(hall));
    fixed3_t target = P_MobjById(hall)->core.position;
    scout->core.position = target;
    P_UpdateSight();
    CHECK(remembered(hall) && remembered(mine) && !P_VisibleToPlayer(P_MobjById(mine)));
    int frame = remembered(hall)->core.frame;
    scout->core.position = home;
    P_UpdateSight();
    CHECK(!P_VisibleToPlayer(P_MobjById(hall)) && !P_VisibleTo(scout, P_MobjById(hall)));
    P_RemoveMobj(P_MobjById(hall));
    P_Ticker();
    P_UpdateSight();
    CHECK(!P_MobjById(hall) && remembered(hall) && remembered(hall)->core.frame == frame);

    app_t     app    = {.win = {640, 480}, .cell = {32, 32}, .cam = {100000, 100000}};
    AiContext ai     = {0};
    hudtext_t hud    = {0};
    void     *bytes  = NULL;
    size_t    length = 0;
    uint32_t  digest = G_Consistency();
    CHECK(G_SaveGameBlob(&bytes, &length, "Fog", &app, &ai, &hud));
    /* a local rollback restores private knowledge with the world */
    CHECK(P_InitSight() && !P_SightMemory(NULL));
    net_checkpoint = true;
    CHECK(G_ResyncLoad(bytes, length, &app, &ai, &hud) && remembered(mine) && remembered(hall));
    net_checkpoint = false;
    CHECK(P_InitSight() && !P_SightMemory(NULL));
    CHECK(G_LoadGameBlob(bytes, length, &app, &ai, &hud));
    free(bytes);
    CHECK(G_Consistency() == digest && remembered(mine) && remembered(hall) && remembered(hall)->core.frame == frame);
    CHECK(!P_MobjById(hall) && !P_VisibleToPlayer(P_MobjById(mine)));

    V_AllocScreen(640, 480);
    menu_t *menu = G_InitHUD(&app, "data/WAR2");
    CHECK(menu);
    menuitem_t *map = NULL;
    for (int i = 0; i < menu->numitems; ++i) {
        if (menu->items[i].kind == MI_MINIMAP) {
            map = &menu->items[i];
        }
    }
    CHECK(map && map->ownerdraw);
    irect_t rect = M_MenuItemRect(menu, map);
    hudview = (hudview_t){0};
    map->ownerdraw(menu, map, rect);
    int mine_x = rect.x + 42 * rect.w / level.width + 2;
    int mine_y = rect.y + 39 * rect.h / level.height + 2;
    int hall_x = rect.x + 30 * rect.w / level.width + 2;
    int hall_y = rect.y + 16 * rect.h / level.height + 2;
    CHECK(pixel(mine_x, mine_y) == V_NearestIndex(0xffffff00u));
    CHECK(pixel(hall_x, hall_y) == 212);
    P_MobjById(id)->core.position = target;
    P_UpdateSight();
    CHECK(!remembered(hall) && remembered(mine));
    map->ownerdraw(menu, map, rect);
    CHECK(pixel(hall_x, hall_y) != 212 && pixel(mine_x, mine_y) == V_NearestIndex(0xffffff00u));
    G_ShutdownHUD();
    V_FreeScreen();
    P_FreeLevel(&level);
    puts("PASS: EARS retains mine and enemy hall in fog across reload, removes the hall on rediscovery");
    return 0;
}

int                         main(int argc, char **argv) {
    RTS_RUN(test_fog(argc > 1 ? argv[1] : NULL));
    RTS_RUN(contacts());
    puts("PASS: Warcraft II fog masks");
    return 0;
}
