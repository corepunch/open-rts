#include "engine.h"
#include <assert.h>
#include <stdlib.h>
#include <strings.h>

static void enter(app_t *app) {
    SDL_Event event = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_RETURN}};
    assert(M_Responder(app, &event, false));
}

static void check_menu(void) {
    app_t app = {.win = {640, 480}};
    assert(M_Init(&app, g_game_default_root));
    M_StartControlPanel(&app);
    enter(&app);
    assert(menuactive && currentmenu && currentmenu->numitems > 5);
    enter(&app);
    assert(!menuactive && menumap && strcasecmp(menumap, "Missions/A1v1.map") == 0);
    M_Shutdown();
}

static void load_campaign(const char *name) {
    P_InitThinkers();
    assert(G_DoLoadLevel(M_va("%s/Missions/%s", g_game_default_root, name), &level));
    assert(G_LoadLevelData(g_game_default_root, &level));
    assert(P_InitSight());
    assert(P_LoadThings(level.map_path) == 14);
}

static void check_campaign(void) {
    static spritecache_t cache;
    load_campaign("A1v1.map");
    assert(consoleplayer == 0 && level.player_resources[0][0] == 2300);
    mobjlist_t objects = P_ListMobjs();
    mobj_t *building = NULL, *vehicle = NULL;
    assert(R_InitSprites(g_game_default_root, &level, objects.items, objects.count, &cache));
    for (int i = 0; i < objects.count; ++i) {
        mobj_t *actor = objects.items[i];
        if (actor->owner == 0 && actor->info->corner_anchor) building = actor;
        if (actor->owner == 0 && !strcmp(actor->info->name, "TRIKE")) vehicle = actor;
        if (!(actor->traits & MF_RENDERABLE)) continue;
        const spritesheet_t *sprite = R_CacheLookup(&cache, actor->info->sprite_name);
        assert(sprite && sprite->numimages > 0);
        const uint8_t *blue = R_PaletteMap(sprite, 0), *red = R_PaletteMap(sprite, 1);
        assert(blue && red && blue[240] == 128 && red[240] == 144);
    }
    assert(building && vehicle);
    irect_t footprint = P_MobjCells(building);
    int cell = L_Index(&level, footprint.x, footprint.y);
    assert(level.cell_solid[cell]);
    P_RemoveMobj(building);
    P_SyncBuildingBlocking();
    assert(!level.cell_solid[cell]);

    fixed2_t start = fixed3_xy(vehicle->core.position);
    ivec2_t origin = fixed2_cell(start);
    static const ivec2_t steps[] = {{-1, 0}, {0, 1}, {1, 0}, {0, -1}};
    bool ordered = false;
    for (size_t i = 0; i < sizeof(steps) / sizeof(*steps) && !ordered; ++i) {
        ivec2_t cell = ivec2_add(origin, steps[i]);
        if (!L_MoveSpeed(&level, P_MobjMoveClass(vehicle), cell.x, cell.y)) continue;
        fixed2_t goal = fixed2_add(fixed2_from_cell(cell), (fixed2_t){FIXED_ONE / 2, FIXED_ONE / 2});
        ordered = P_MoveUnitTo(&level, vehicle, goal);
    }
    assert(ordered);
    for (int i = 0; i < RTS_TICRATE; ++i) P_Ticker();
    assert(!fixed2_equal(start, fixed3_xy(vehicle->core.position)));

    R_FreeSpriteCache(&cache);
    P_FreeMobjList(&objects);
    P_FreeLevel(&level);

    load_campaign("H1v1.map");
    assert(consoleplayer == 1 && level.player_colors[1] == 1);
    P_FreeLevel(&level);
}

static void check_turrets(void) {
    /* Two explicit building placements, medium turret facing east and large
     * turret facing south. Use the installed mission and native art tables. */
    static const uint8_t grid[] = {
        2, 0, 1, 0,
        0, 0, 23, 0x24,
        0, 0, 29, 0x28,
    };
    P_InitThinkers();
    level.width = 2;
    level.height = 1;
    strcpy(level.map_path, g_game_default_map);
    level.native_data = malloc(sizeof(grid));
    assert(level.native_data);
    memcpy(level.native_data, grid, sizeof(grid));
    level.destroy_native_data = free;
    assert(G_LoadLevelData(g_game_default_root, &level));
    assert(P_InitSight());
    assert(P_LoadThings(level.map_path) == 2);
    mobjlist_t objects = P_ListMobjs();
    static spritecache_t cache;
    assert(R_InitSprites(g_game_default_root, &level, objects.items, objects.count, &cache));
    assert(objects.count == 2);
    for (int i = 0; i < objects.count; ++i) {
        const mobj_t *actor = objects.items[i];
        const spritesheet_t *sprite = R_CacheLookup(&cache, actor->info->sprite_name);
        assert(sprite && sprite->numimages == 32);
        if (actor->type_id == 54) {
            assert(actor->core.angle == 0);
            assert(sprite->cells[0].rect.h == 44 && sprite->cells[0].ground_point.y == 14);
            assert(sprite->cells[24].rect.w == 36 && sprite->cells[24].ground_point.x == -1);
            assert(sprite->cells[8].rect.w == 37 && sprite->cells[8].ground_point.x == 5);
        } else {
            assert(actor->type_id == 60 && actor->core.angle == ANG270);
            assert(sprite->cells[0].rect.h == 39 && sprite->cells[0].ground_point.y == 9);
            assert(sprite->cells[16].rect.h == 44 && sprite->cells[16].ground_point.y == 14);
        }
    }
    R_FreeSpriteCache(&cache);
    P_FreeMobjList(&objects);
    P_FreeLevel(&level);
}

int main(void) {
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    check_menu();
    check_campaign();
    check_turrets();
    SDL_Quit();
    puts("Dune 2000 native menu, placement, sprites, and movement passed");
    return 0;
}
