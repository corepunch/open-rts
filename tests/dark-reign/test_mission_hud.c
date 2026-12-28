#include "t_local.h"
#include "engine.h"
#include "info.h"
#include "dark-reign.h"

#define CHECK(c) RTS_CHECK(c, "dark-reign mission HUD", #c)

static bool special_button_visible(const menu_t *bar) {
    for (int i = 0; i < bar->numitems; ++i)
        if (bar->items[i].rect.x == 504 && bar->items[i].rect.y == 150 &&
            bar->items[i].rect.w == 103 && bar->items[i].rect.h == 22 &&
            bar->items[i].visible && bar->items[i].enabled &&
            bar->items[i].look[MS_NORMAL].part.x == 284) return true;
    return false;
}

static int compare_buildings(spritecache_t *cache) {
    const char *bodies[] = {"nfhqt1l0.spr", "nclnc1l0.spr", "ncpow1l0.spr"};
    const char *tops[] = {"tfhqt1l0.spr", "tclnc1l0.spr", "tcpow1l0.spr"};
    mapdecoration_t decorations[3] = {0};
    for (int i = 0; i < 3; ++i) {
        snprintf(decorations[i].sprite_name, 32, "tileset|%s", bodies[i]);
        snprintf(decorations[i].sprite2_name, 32, "base|%s", bodies[i]);
        snprintf(decorations[i].sprite3_name, 32, "base|%s", tops[i]);
    }
    level_t fixture = level;
    fixture.decorations = decorations;
    fixture.decoration_count = 3;
    CHECK(R_InitSprites(g_game_default_root, &fixture, NULL, 0, cache));
    int pixels = 0;
    for (int i = 0; i < 3; ++i) {
        const spritesheet_t *result = R_CacheLookup(cache, bodies[i]);
        const spritesheet_t *layers[] = {
            R_CacheLookup(cache, decorations[i].sprite_name),
            R_CacheLookup(cache, decorations[i].sprite2_name),
            R_CacheLookup(cache, decorations[i].sprite3_name),
        };
        CHECK(result && layers[0] && layers[1] && layers[2]);
        for (int y = 0; y < result->frame_size.h; ++y)
            for (int x = 0; x < result->frame_size.w; ++x) {
                uint32_t expected = 0;
                for (int layer = 2; layer >= 0; --layer) {
                    const spritesheet_t *s = layers[layer];
                    if (x >= s->frame_size.w || y >= s->frame_size.h) continue;
                    int frame = s->numimages > 1 ? 1 : 0;
                    int index = s->images[frame].indices[y*s->frame_size.w+x];
                    if (index) { expected = s->palette[index]; break; }
                }
                CHECK(result->palette[result->images[0].indices[y*result->frame_size.w+x]] == expected);
                ++pixels;
            }
    }
    printf("PASS: %d completed-building pixels match the native three-layer presentation\n", pixels);
    return 0;
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {0};
    CHECK(model && rts_game_model_load(model, &config));
    CHECK(!strcmp(g_game_default_map, "scenario/FIXED/M01F/M01F.SCN"));
    CHECK(level.width == 60 && level.height == 60);
    CHECK(level.player_resources[0][0] == 4000);
    CHECK(level.has_camera && level.camera.x == 225.0f/24 && level.camera.y == 1160.0f/24);
    CHECK(G_ModelHasActorType(model, 0, MT_FG_HQ1));
    CHECK(G_ModelHasActorType(model, 0, MT_FG_LIFE_PLANT));
    CHECK(G_ModelHasActorType(model, 0, MT_FG_POWER_PLANT));
    CHECK(!G_ModelHasActorType(model, 0, MT_FG_CONSTRUCTION_CREW));
    CHECK(DR_ProductInTech(11) && DR_ProductInTech(13) && DR_ProductInTech(9) && DR_ProductInTech(1));
    CHECK(!DR_ProductInTech(10) && !DR_ProductInTech(14));
    StaticProductDefinition products[128];
    int product_count = G_ModelGetProducts(model, 0, products, 128);
    CHECK(product_count > 64 && product_count <= 128);
    for (int i = 0; i < product_count; ++i) {
        int matches = 0;
        for (int j = 0; j < dr_menu_product_count; ++j)
            matches += dr_menu_products[j].id == products[i].ui_id;
        CHECK(matches == 1);
    }
    irect_t radar = DR_MinimapRect(&level);
    CHECK(radar.x == 488 && radar.y == 381 && radar.w == 60 && radar.h == 60);

    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 640,480,32,SDL_PIXELFORMAT_ARGB8888);
    CHECK(surface);
    app_t app = {.win = {640,480}, .cell = {24,24}};
    V_AllocScreen(app.win.w, app.win.h);
    CHECK(screens[0].pixels);
    /* The HUD draws over a level, whose tileset palette is the screen palette. */
    tileset_t tiles = {0};
    spritesheet_t fallback = {0};
    CHECK(W_LoadAssets(g_game_default_root, &level, g_game_default_sprite, &tiles, &fallback));
    I_SetPalette(tiles.palette);
    V_BeginFrame(0xff000000u);
    menu_t *bar = G_InitHUD(&app, g_game_default_root);
    CHECK(bar);
    mobjlist_t objects = P_ListMobjs();
    spritecache_t *cache = calloc(1, sizeof(*cache));
    CHECK(cache && R_InitSprites(g_game_default_root, &level, objects.items, objects.count, cache));
    const spritesheet_t *hq = R_CacheLookup(cache, "nfhqt1l0.spr");
    CHECK(hq && hq->numimages == 1 && hq->cells[0].ground_point.x == 0 && hq->cells[0].ground_point.y == 0);
    CHECK(compare_buildings(cache) == 0);
    for (int i = 0; i < objects.count; ++i) P_MobjSetSelected(objects.items[i], false);
    t_hud_draw(bar, &app, objects.items, objects.count, cache, NULL);
    V_ReadPixels(surface->pixels, surface->pitch);
    CHECK(SDL_SaveBMP(surface, "/private/tmp/open-rts-mission01-hud.bmp") == 0);
    SDL_Event click = {.type = SDL_MOUSEBUTTONDOWN};
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = 458; click.button.y = 74;
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &click));
    CHECK(level.player_resources[0][0] == 3700); /* First native slot builds a rig at the HQ. */
    click.button.x = 522; /* Freighter is unavailable without an assembly plant. */
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &click));
    CHECK(level.player_resources[0][0] == 3700);
    click.button.x = 590; click.button.y = 10;
    /* MENU hands over to the native options screen (none before M_Init). */
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &click));
    CHECK(!menuactive);
    /* The selected Imperium rig must expose structures, just like the FG rig. */
    dr_mission_t *mission = level.mission;
    mission->product_count = 1;
    mission->products[0].type = 11001;
    mission->products[0].tech_level = 0;
    mobj_t *rig = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(10, 10), 0), MT_IMP_CONSTRUCTION_CREW);
    CHECK(rig);
    rig->owner = rig->team = 0;
    rig->allegiance = ALLEGIANCE_PLAYER;
    P_MobjSetSelected(rig, true);
    click.button.x = 458; click.button.y = 74;
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &click));
    CHECK(bar->target && !rig->production);
    CHECK(level.player_resources[0][0] == 3700); /* Paid after selecting a site. */
    SDL_Event release = click;
    release.type = SDL_MOUSEBUTTONUP;
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &release));
    SDL_Event motion = {.motion = {.type = SDL_MOUSEMOTION}};
    CHECK(!t_hud_event(bar, &app, objects.items, objects.count, &motion));
    t_hud_draw(bar, &app, objects.items, objects.count, cache, NULL);
    V_ReadPixels(surface->pixels, surface->pitch);
    CHECK(SDL_SaveBMP(surface, "/private/tmp/open-rts-imperium-hud.bmp") == 0);
    click.button.x = 530; click.button.y = 45;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.page == DR_PAGE_PATHS);
    click.button.x = 515; click.button.y = 108;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(bar->target == M_MenuFind(bar, DR_HUD_WAYPOINT));
    click.button.x = 100; click.button.y = 150;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    click.button.x = 150;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.paths.path.count == 2 && !rig->waypoints.count);
    click.button.x = 570; click.button.y = 78; /* Native Advanced path page. */
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.path_advanced);
    click.button.x = 560; click.button.y = 212;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.paths.path.mode == WP_LOOP);
    click.button.x = 480; click.button.y = 312;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.paths.saved_count == 1 && drhud.paths.saved[0].count == 2);
    click.button.x = 480; click.button.y = 132;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(!drhud.paths.path.count && drhud.paths.saved[0].count == 2);
    click.button.x = 563; click.button.y = 261;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.paths.path.count == 2 && drhud.paths.selection == 0);
    click.button.x = 520; click.button.y = 160;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(rig->waypoints.count == 2 && rig->waypoints.mode == WP_LOOP);
    t_hud_draw(bar, &app, objects.items,objects.count,cache,NULL);
    V_ReadPixels(surface->pixels, surface->pitch);
    CHECK(SDL_SaveBMP(surface,"/private/tmp/open-rts-paths-hud.bmp") == 0);
    SDL_Event key = {.key = {.type = SDL_KEYDOWN,.keysym.sym = SDLK_s}};
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&key));
    CHECK(!rig->waypoints.count && !P_HasMoveOrder(rig));
    /* The saved-path widget owns wheel scrolling even with the native font. */
    drhud.paths.saved_count = 12;
    for (int i = 1; i < drhud.paths.saved_count; ++i) drhud.paths.saved[i] = drhud.paths.saved[0];
    motion.motion.x = 563; motion.motion.y = 261;
    t_hud_event(bar, &app, objects.items,objects.count,&motion);
    SDL_Event wheel = {.wheel = {.type = SDL_MOUSEWHEEL, .y = -2}};
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&wheel));
    click.button.x = 563; click.button.y = 261;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(drhud.paths.selection == 2);
    /* Controls use scaled rectangles. */
    app.win = (isize2_t){1280,960};
    key.key.keysym.sym = SDLK_b;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&key));
    CHECK(drhud.page == DR_PAGE_BUILD);
    key.key.keysym.sym = SDLK_x;
    CHECK(!t_hud_event(bar, &app, objects.items,objects.count,&key));
    /* Use the driver's routing: Escape cancels the HUD before opening a menu. */
    CHECK(M_Init(&app, g_game_default_root));
    key.key.keysym.sym = SDLK_m;
    CHECK(!D_MenuResponder(&app,&key,bar));
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&key));
    CHECK(bar->target == M_MenuFind(bar, DR_HUD_MOVE));
    key.key.keysym.sym = SDLK_ESCAPE;
    CHECK(D_MenuResponder(&app,&key,bar));
    CHECK(!bar->target && !menuactive);
    click.button.x = 1180; click.button.y = 20;
    CHECK(t_hud_event(bar, &app, objects.items,objects.count,&click));
    CHECK(menuactive); /* the shell's options screen */
    CHECK(D_MenuResponder(&app,&key,bar));
    CHECK(!menuactive);
    /* With no HUD cancellation, Escape opens the options screen. While that
     * menu is open it takes Escape, leaving a pending HUD order alone. */
    CHECK(D_MenuResponder(&app,&key,bar));
    CHECK(menuactive);
    M_MenuTarget(bar, M_MenuFind(bar, DR_HUD_ATTACK));
    CHECK(D_MenuResponder(&app,&key,bar));
    CHECK(!menuactive && bar->target == M_MenuFind(bar, DR_HUD_ATTACK));
    CHECK(D_MenuResponder(&app,&key,bar));
    CHECK(!menuactive && !bar->target);

    mobj_t *tachyon = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(52, 52), 0), MT_IMP_TACHYON_TANK);
    CHECK(tachyon && DR_CanSelfDestruct(tachyon) && !DR_CanSelfDestruct(rig));
    tachyon->owner = tachyon->team = consoleplayer;
    P_MobjSetSelected(tachyon, true);
    P_MobjSetSelected(rig, true);
    int tachyon_hp = tachyon->hp, rig_hp = rig->hp;
    SDL_Event destruct = {.key = {.type = SDL_KEYDOWN, .keysym = {.sym = SDLK_d, .mod = KMOD_NONE}}};
    CHECK(!t_hud_event(bar, &app, objects.items, objects.count, &destruct));
    CHECK(tachyon->hp == tachyon_hp && rig->hp == rig_hp); /* plain D is not the native shortcut */
    destruct.key.keysym.mod = KMOD_SHIFT;
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &destruct));
    CHECK(tachyon->hp <= 0 && rig->hp == rig_hp); /* only the eligible selected unit fires */
    destruct.key.repeat = 1;
    CHECK(!t_hud_event(bar, &app, objects.items, objects.count, &destruct));
    CHECK(tachyon->hp <= 0 && rig->hp == rig_hp); /* repeat does not issue a second spell */
    app.win = (isize2_t){640, 480};
    click.button.x = 590; click.button.y = 45;
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &click));
    t_hud_draw(bar, &app, objects.items, objects.count, cache, NULL);
    CHECK(drhud.page == DR_PAGE_SPECIAL && !special_button_visible(bar));
    mobj_t *click_tachyon = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(52, 52), 0), MT_IMP_TACHYON_TANK);
    CHECK(click_tachyon && DR_CanSelfDestruct(click_tachyon));
    click_tachyon->owner = click_tachyon->team = 1;
    P_MobjSetSelected(click_tachyon, true);
    t_hud_draw(bar, &app, objects.items, objects.count, cache, NULL);
    CHECK(!special_button_visible(bar)); /* an enemy tank cannot enable the local command */
    click_tachyon->owner = click_tachyon->team = consoleplayer;
    t_hud_draw(bar, &app, objects.items, objects.count, cache, NULL);
    CHECK(special_button_visible(bar));
    click.button.x = 604; click.button.y = 160; /* right edge of the wide SBTNS style */
    CHECK(t_hud_event(bar, &app, objects.items, objects.count, &click));
    CHECK(click_tachyon->hp <= 0 && rig->hp == rig_hp); /* button uses the same self-destruct action */
    t_hud_draw(bar, &app, objects.items, objects.count, cache, NULL);
    CHECK(!special_button_visible(bar));
    puts("PASS: Shift+D and SPECIAL self-destruct only the eligible local Tachyon Tank");
    M_Shutdown();
    G_ShutdownHUD();
    R_FreeSpriteCache(cache); free(cache);
    P_FreeMobjList(&objects);
    R_FreeSprite(&fallback);
    R_FreeTileset(&tiles);
    V_FreeScreen();
    SDL_FreeSurface(surface);
    rts_game_model_destroy(model);
    SDL_Quit();
    puts("PASS: Mission 01 start, native HUD assets, technology, production slots and MENU");
    return 0;
}
