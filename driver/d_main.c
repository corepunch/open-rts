#define _DEFAULT_SOURCE
#include "engine.h"
#include "i_platform.h"
#ifdef RTS_MODULE_DARK_COLONY
#include "dark-colony.h"
#define HUD_CAPTION(en, ru) DC_Caption(en, ru)
#else
#define HUD_CAPTION(en, ru) (en)
#endif

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static const mobjtype_t *driver_actor_type_by_id(uint16_t type_id) {
    const mobjtype_t *types = (const mobjtype_t *)actor_types;
    if (!types) return NULL;
    for (int i = 0; i < num_actor_types; ++i) {
        if (types[i].id == type_id) return &types[i];
    }
    return NULL;
}

static const mobjtype_t *actor_type_for_unit(const mobj_t *unit) {
    const mobjtype_t *type = driver_actor_type_by_id(unit ? unit->type_id : 0);
    if (type) return type;
    const mobjtype_t *types = (const mobjtype_t *)actor_types;
    if (!types || !unit) return NULL;
    for (int i = 0; i < num_actor_types; ++i) {
        const char *sprite = types[i].sprite_name;
        if (sprite && sprite[0] != '\0' && strcasecmp(sprite, unit->core.sprite_name) == 0) {
            return &types[i];
        }
    }
    return num_actor_types > 0 ? &types[0] : NULL;
}

static void apply_actor_defaults(mobj_t *const *units, int count) {
    for (int i = 0; i < count; ++i) {
        P_ApplyActorTypeDefaults(units[i], actor_type_for_unit(units[i]));
        P_InitMobj(gameinfo, units[i]);
    }
}

#ifndef RTS_ORDER_MODIFIERS
static bool spawn_debug_enemy_unit(const level_t *map, const app_t *app,
                                   int sx, int sy) {
    if (!map || !app) return false;
    const mobjtype_t *type = driver_actor_type_by_id(g_debug_enemy_type);
    const mobjtype_t *types = (const mobjtype_t *)actor_types;
    if (!type && num_actor_types > 0) type = &types[0];
    if (!type) return false;
    cell_t cell = R_ScreenToMapGrid(app, map, sx, sy);
    if (!L_Contains(map, cell.x, cell.y)) return false;
    mobj_t *unit = P_SpawnMobj(fixed3_zero(), type->id);
    if (!unit) return false;
    unit->core.position = fixed3_with_xy(unit->core.position,
        fixed2_cell_center((ivec2_t){ cell.x, cell.y }));
    unit->owner = 1;
    unit->team = 1;
    unit->core.angle = direction_to_angle(12, 32, ANG90, true);
    P_ApplyActorTypeDefaults(unit, type);
    P_InitMobj(gameinfo, unit);
    return true;
}
#endif

static bool focus_camera_on_first_player_unit(app_t *app, const level_t *map,
                                              mobj_t *const *units, int unit_count) {
    if (!app || !map || !units) return false;
    for (int i = 0; i < unit_count; ++i) {
        if (units[i]->owner != consoleplayer || units[i]->remove || units[i]->hp <= 0) continue;
        float sx = 0.0f, sy = 0.0f;
        fvec2_t position = fixed3_xy_to_fvec2(units[i]->core.position);
        R_MapToScreen(app, map, position.x, position.y, &sx, &sy);
        app->cam = fvec2_add(R_PixelCamera(app),
                            (fvec2_t){(float)app->win.w * 0.5f - sx,
                                      (float)app->win.h * 0.5f - sy});
        return true;
    }
    return false;
}

static void focus_camera_on_grid(app_t *app, const level_t *map,
                                 float gx, float gy) {
    if (!app || !map) return;
    float sx = 0.0f, sy = 0.0f;
    R_MapToScreen(app, map, gx, gy, &sx, &sy);
    irect_t viewport = G_WorldViewport(app);
    app->cam = fvec2_add(R_PixelCamera(app),
                         (fvec2_t){(float)(viewport.x + viewport.w / 2) - sx,
                                   (float)(viewport.y + viewport.h / 2) - sy});
}

static bool focus_camera_on_map_start(app_t *app, const level_t *map) {
    if (!app || !map || !map->has_camera) return false;
    focus_camera_on_grid(app, map, map->camera.x, map->camera.y);
    return true;
}

/* Packaged builds keep the default data tree beside the executable. */
static const char *default_data_root(void) {
#ifdef RTS_EMBEDDED
    return rts_config->data_directory;
#else
    static char beside_executable[1024];
    if (access(g_game_default_root, F_OK) == 0) return g_game_default_root;
    char *base = SDL_GetBasePath();
    if (!base) return g_game_default_root;
    int written = snprintf(beside_executable, sizeof(beside_executable), "%s%s",
                           base, g_game_default_root);
    SDL_free(base);
    if (written < 0 || (size_t)written >= sizeof(beside_executable))
        return g_game_default_root;
    if (access(beside_executable, F_OK) == 0) return beside_executable;
    return g_game_default_root;
#endif
}

/* What a network resync needs to replace the running game under main()'s
 * feet: the lists and caches built from the old objects are rebuilt. */
static struct {
    app_t *app;
    AiContext *ai;
    hudtext_t *hud;
    mobjlist_t *objects;
    mobj_t ***units;
    int *unit_count;
    spritecache_t *sprites;
    const char *data_root;
#ifdef RTS_ROLLBACK
    /* a selected recruit might not exist at the beginning of replay */
    struct {
        uint32_t id;
        uint16_t type;
        uint8_t  owner;
    } selected[MAXCOMMANDUNITS];
    int count;
#endif
} resync;

static bool resync_save(void **data, size_t *length) {
    return G_ResyncSave(data, length, resync.app, resync.ai, resync.hud);
}

static bool resync_load(const void *data, size_t length) {
#ifdef RTS_ROLLBACK
    resync.count = 0;
    for (int i = 0; net_checkpoint && i < *resync.unit_count && resync.count < MAXCOMMANDUNITS; ++i) {
        const mobj_t *unit = (*resync.units)[i];
        if (P_MobjIsSelected(unit)) {
            int index = resync.count++;
            resync.selected[index].id    = unit->id;
            resync.selected[index].type  = unit->type_id;
            resync.selected[index].owner = unit->owner;
        }
    }
#endif
    if (!G_ResyncLoad(data, length, resync.app, resync.ai, resync.hud)) return false;
    P_FreeMobjList(resync.objects);
    *resync.objects = P_ListMobjs();
    *resync.units = resync.objects->items;
    *resync.unit_count = resync.objects->count;
#ifdef RTS_ROLLBACK
    if (net_checkpoint) {
        hudview.units      = *resync.units;
        hudview.unit_count = *resync.unit_count;
        return true;
    }
#endif
    R_InitSprites(resync.data_root, &level, *resync.units, *resync.unit_count, resync.sprites);
    return true;
}

static const netresync_t resync_handlers = { resync_save, resync_load };

static bool demo_camera(const char *text, int tic, void *context) {
    (void)tic;
    float x, y;
    if (sscanf(text, "view %f %f", &x, &y) == 2 &&
        x >= 0 && x < level.width && y >= 0 && y < level.height)
        focus_camera_on_grid(context, &level, x, y);
    return true;
}

#ifdef RTS_EMBEDDED
int D_RunGame(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif
#if defined(__ANDROID__) && !defined(RTS_EMBEDDED)
    /* Retail paths are relative to data/, including paths in mission scripts. */
    const char *directory = SDL_AndroidGetInternalStoragePath();
    if (!directory || chdir(directory) != 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot enter app data directory");
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--android-smoke")) {
        renderer_t probe;
        if (!renderer_create(&probe, sdl_renderer_backend(), "SDL probe", 640, 480, false, false))
            return 1;
        SDL_Log("OPEN_RTS_SMOKE_READY");
        uint64_t until = I_GetTicks64() + 15000;
        while (I_GetTicks64() < until) {
            SDL_Event event;
            while (I_PollEvent(&event)) {
                I_GraphicsEvent(&event);
                if (event.type == SDL_QUIT) until = 0;
                if (event.type == SDL_MOUSEBUTTONDOWN && event.button.which == SDL_TOUCH_MOUSEID)
                    SDL_Log("OPEN_RTS_SMOKE_TOUCH");
                if (event.type == SDL_APP_DIDENTERBACKGROUND) SDL_Log("OPEN_RTS_SMOKE_BACKGROUND");
                if (event.type == SDL_APP_DIDENTERFOREGROUND) SDL_Log("OPEN_RTS_SMOKE_FOREGROUND");
            }
            renderer_begin_frame(&probe, (SDL_Color){11, 14, 16, 255});
            renderer_end_frame(&probe);
            I_Delay(16);
        }
        renderer_destroy(&probe);
        SDL_Log("OPEN_RTS_SMOKE_OK");
        return 0;
    }
#endif
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) goto help;
    I_LoadingProgress(RTS_LOAD_RESOURCES, 0);
    G_InitGame();
    /* A game may default above retail speed; --speed still overrides it. */
    if (gameinfo->game_speed) D_SetGameSpeed(gameinfo->game_speed);
    D_LoadSettings();
    if (!I_InitNetwork(&argc, argv)) {
        I_DriverLog("%s\n", neterror);
        return 1;
    }
#ifndef RTS_EMBEDDED
    atexit(D_QuitNetGame);
#endif
    consoleplayer = doomcom->consoleplayer;
    bool check_only = false, screenshot_only = false;
    const char *screenshot_path = NULL;
    const char *play_demo = NULL, *record_demo = NULL, *attract_demo = NULL;
    demofile_t playback = {0}, recording = {0};
    bool demo_check = false, attract_playing = false;
#ifdef RTS_MODULE_WARCRAFT_2
    bool menu_replay  = false;
    bool menu_record  = false;
    int  return_speed = 0;
#endif
    bool software_renderer = false;
    int check_tics = 0, positional = 0;
    isize2_t window = {0, 0};
#ifdef RTS_EMBEDDED
    window = (isize2_t){ (int)rts_config->width, (int)rts_config->height };
#endif
    const char *paths[3]    = {NULL, NULL, NULL};
    const char *player_name = getenv("OPEN_RTS_PLAYER_NAME");
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--check")) check_only = true;
        else if (!strcmp(arg, "--play-demo") || !strcmp(arg, "--demo-check") ||
                 !strcmp(arg, "--record-demo") || !strcmp(arg, "--attract-demo")) {
            if (++i == argc || !argv[i][0]) goto usage;
            if (!strcmp(arg, "--record-demo")) record_demo = argv[i];
            else if (!strcmp(arg, "--attract-demo")) attract_demo = argv[i];
            else {
                if (play_demo) goto usage;
                play_demo = argv[i];
                demo_check = !strcmp(arg, "--demo-check");
            }
        }
        else if (!strcmp(arg, "--player-name")) {
            if (++i == argc || !argv[i][0]) {
                goto usage;
            }
            player_name = argv[i];
        }
        else if (!strcmp(arg, "--software")) software_renderer = true;
        else if (!strcmp(arg, "--nosound")) nosound = true;
        else if (!strncmp(arg, "-map=", 5) || !strncmp(arg, "--map=", 6)) {
            const char *value = strchr(arg, '=') + 1;
            if (!*value || paths[1]) goto usage;
            paths[1] = value;
        }
        else if (!strcmp(arg, "--map") || !strcmp(arg, "--data") || !strcmp(arg, "--sprite")) {
            int slot = !strcmp(arg, "--data") ? 0 : !strcmp(arg, "--map") ? 1 : 2;
            if (++i == argc || !argv[i][0] || paths[slot]) goto usage;
            paths[slot] = argv[i];
        } else if (!strncmp(arg, "-speed=", 7) || !strncmp(arg, "--speed=", 8)) {
            const char *value = strchr(arg, '=') + 1;
            char *end;
            long speed = strtol(value, &end, 10);
            if (!value[0] || *end || speed < 10 || speed > 200) goto usage;
            D_SetGameSpeed((int)speed);
        } else if (!strcmp(arg, "--speed") || !strcmp(arg, "-speed")) {
            if (++i == argc) goto usage;
            char *end;
            long speed = strtol(argv[i], &end, 10);
            if (!argv[i][0] || *end || speed < 10 || speed > 200) goto usage;
            D_SetGameSpeed((int)speed);
        } else if (!strcmp(arg, "--screenshot")) {
            if (++i == argc || !argv[i][0]) goto usage;
            screenshot_only = true; screenshot_path = argv[i];
        } else if (!strcmp(arg, "--window")) {
            if (++i == argc || sscanf(argv[i], "%dx%d", &window.w, &window.h) != 2 ||
                window.w < 320 || window.h < 240 || window.w > 8192 || window.h > 8192) goto usage;
        } else if (!strcmp(arg, "--net-check")) {
            if (++i == argc) goto usage;
            char *end;
            long count = strtol(argv[i], &end, 10);
            if (!argv[i][0] || *end || count < 1 || count > 1000000) goto usage;
            check_tics = (int)count;
        } else if (arg[0] == '-') goto usage;
        else {
            if (positional == 3 || paths[positional]) goto usage;
            paths[positional++] = arg;
        }
    }
    if ((check_only && screenshot_only) || (check_tics && (check_only || screenshot_only)) ||
        (netgame && (check_only || screenshot_only)) || (I_NetJoining() && paths[1])) goto usage;
    if (((play_demo || record_demo || attract_demo) && (netgame || check_only || check_tics || screenshot_only)) ||
        (play_demo && (paths[1] || record_demo || attract_demo)) ||
        (record_demo && (!paths[1] || attract_demo)) || (attract_demo && paths[1])) goto usage;
    snprintf(player_name_utf8, sizeof(player_name_utf8), "%s", player_name ? player_name : "");
    const char *data_root = paths[0] ? paths[0] : default_data_root();
    const char *sprite_name = paths[2] ? paths[2] : g_game_default_sprite;
    if (play_demo && !G_OpenDemo(&playback, play_demo)) {
        I_DriverLog("Could not open demo %s\n", play_demo);
        return 1;
    }
    char default_demo[1024];
    if (!play_demo && !record_demo && !attract_demo && !paths[1] && !netgame && !check_only &&
        !check_tics && !screenshot_only) {
        int size = snprintf(default_demo, sizeof(default_demo), "%s/demo1.ortsdemo", data_root);
        if (size > 0 && (size_t)size < sizeof(default_demo) && access(default_demo, R_OK) == 0)
            attract_demo = default_demo;
    }
    const char *map_arg = play_demo ? playback.map : paths[1] ? paths[1] : g_game_default_map;
    char map_name[1024], map_path[1024];
    if (strlen(map_arg) >= sizeof(map_name)) goto usage;
    strcpy(map_name, map_arg);

    renderer_t renderer;
    app_t app = { .win = { DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT } };
    isize2_t window_size = window.w > 0 ? window : app.win;
    app.show_grid = false;
    app.running = true;
    I_LoadingProgress(RTS_LOAD_GRAPHICS, 8);
    if (!renderer_create(&renderer, renderer_default_backend(), "open-rts - paletted RTS base",
                             window_size.w, window_size.h,
                             check_only || screenshot_only || check_tics || demo_check,
                             check_only || screenshot_only || check_tics || demo_check || software_renderer)) {
        G_CloseDemo(&playback);
        return 1;
    }
    app.win = (isize2_t){renderer.width, renderer.height};
    app.window = renderer.window;
    app.renderer = renderer.sdl;
    R_RefreshViewport(&app);

    if (!check_only && !screenshot_only && !check_tics && !demo_check) {
#ifdef RTS_EMBEDDED
        if (rts_host->audio) {
            I_LoadingProgress(RTS_LOAD_AUDIO, 15);
            S_InitCapture(data_root);
        }
#else
        S_Init(data_root);
#endif
    }
    if (!check_only && !check_tics && !demo_check) {
        I_LoadingProgress(RTS_LOAD_MENU, 70);
        if (!M_Init(&app, data_root)) {
            I_DriverLog("Could not initialize %s menu\n", g_game_name);
            M_Shutdown();
            S_Shutdown();
            renderer_destroy(&renderer);
            return 1;
        }
        /* Every game boots to its main menu unless a map was given. */
        if (!paths[1] && !netgame && !play_demo) {
            I_LoadingProgress(RTS_LOAD_MENU, 95);
            M_StartControlPanel(&app);
            I_LoadingProgress(RTS_LOAD_MENU, 100);
        }
    }
    /* No level, thinkers, mission or sidebar exists while choosing New Game. */
main_menu:
    ;
    uint64_t attract_at = I_GetTicks64() + 10000;
    menu_t *attract_menu = currentmenu, *last_menu = currentmenu;
    while (app.running && menuactive) {
        SDL_Event event;
        while (I_PollEvent(&event)) {
            if (event.type == SDL_KEYDOWN || event.type == SDL_MOUSEBUTTONDOWN ||
                event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEWHEEL)
                attract_at = I_GetTicks64() + 10000;
            I_GraphicsEvent(&event);
            M_Responder(&app, &event, false);
            if (event.type == SDL_WINDOWEVENT) R_RefreshViewport(&app);
            if (!menuactive || !app.running) break;
        }
        if (!menuactive || !app.running) break;
        if (currentmenu != last_menu) {
            last_menu = currentmenu;
            attract_at = I_GetTicks64() + 10000;
        }
        if (attract_demo && currentmenu && (currentmenu->attract || currentmenu == attract_menu) && !menumap &&
            !I_NetMenuSession() && I_GetTicks64() >= attract_at) {
            if (G_OpenDemo(&playback, attract_demo)) {
                int size = playback.map[0] == '/' ?
                    snprintf(map_path, sizeof(map_path), "%s", playback.map) :
                    snprintf(map_path, sizeof(map_path), "%s/%s", data_root, playback.map);
                if (size > 0 && (size_t)size < sizeof(map_path) && access(map_path, R_OK) == 0) {
                    snprintf(map_name, sizeof(map_name), "%s", playback.map);
                    attract_playing = true;
                    printf("Attract demo: %s\n", attract_demo);
                    M_ClearMenus();
                    goto load_level;
                }
                G_CloseDemo(&playback);
            }
            I_DriverLog("Could not open attract demo %s\n", attract_demo);
            attract_demo = NULL;
        }
        M_Ticker();
        S_UpdateSounds(&app, NULL);
        renderer_begin_frame(&renderer, (SDL_Color){11, 14, 16, 255});
        M_Drawer(&app);
        if (screenshot_only) {
            bool saved = renderer_save_screenshot(&renderer, screenshot_path);
            M_Shutdown();
            S_Shutdown();
            renderer_destroy(&renderer);
            return saved ? 0 : 1;
        }
        renderer_end_frame(&renderer);
        I_Delay(1);
    }
    if (!app.running) {
        M_Shutdown();
        S_Shutdown();
        renderer_destroy(&renderer);
        return menuerror ? 1 : 0;
    }
load_level:
    paused = false;
#ifdef RTS_MODULE_WARCRAFT_2
    const char *requested = W2_TakeReplay();
    if (requested) {
        menumap = NULL;
        if (!G_OpenDemo(&playback, requested)) {
            M_StartControlPanel(&app);
            M_StartMessage(HUD_CAPTION("Cannot read the selected replay.", "НЕ УДАЛОСЬ ОТКРЫТЬ ПОВТОР"));
            goto main_menu;
        }
        menu_replay  = true;
        return_speed = game_speed;
        snprintf(map_name, sizeof(map_name), "%s", M_FileName(playback.map));
    }
    menu_record = false;
    if (!playback.file && !record_demo && !netgame && !I_NetMenuSession() && !g_loadfile[0]) {
        record_demo = W2_RecordingPath();
        menu_record = record_demo != NULL;
    }
#endif
    if (playback.file) D_SetGameSpeed(playback.speed);
    app.cinematic_view = playback.file && playback.scene;
    app.cinematic_fog = app.cinematic_view;
    memset(app.groups, 0, sizeof(app.groups));
    if (menumap) {
        snprintf(map_name, sizeof(map_name), "%s", menumap);
        menumap = NULL;
    }

    if (!I_StartNetGame(g_game_id, map_name, sizeof(map_name))) goto network_failure;
    consoleplayer = doomcom->consoleplayer;
    int path_length = map_name[0] == '/' ?
        snprintf(map_path, sizeof(map_path), "%s", map_name) :
        snprintf(map_path, sizeof(map_path), "%s/%s", data_root, map_name);
#ifdef RTS_MODULE_WARCRAFT_2
    if (menu_replay && (path_length < 0 || (size_t)path_length >= sizeof(map_path))) {
        goto replay_failed;
    }
#endif
    if (path_length < 0 || (size_t)path_length >= sizeof(map_path)) {
        I_DriverLog("Map path is too long\n");
        M_Shutdown();
        S_Shutdown();
        renderer_destroy(&renderer);
        return 1;
    }
    P_InitThinkers();
    if (!G_DoLoadLevel(map_path, &level) || !G_LoadLevelData(data_root, &level) || !P_InitSight()) {
        P_FreeLevel(&level);
#ifdef RTS_MODULE_WARCRAFT_2
        if (menu_replay) {
            goto replay_failed;
        }
#endif
        M_Shutdown();
        S_Shutdown();
        renderer_destroy(&renderer);
        return 1;
    }

    tileset_t tileset;
    spritesheet_t unit_sprite;
    memset(&tileset, 0, sizeof(tileset));
    memset(&unit_sprite, 0, sizeof(unit_sprite));
    if (!W_LoadAssets(data_root, &level, sprite_name, &tileset, &unit_sprite)) {
        P_FreeLevel(&level);
#ifdef RTS_MODULE_WARCRAFT_2
        if (menu_replay) {
            R_FreeSprite(&unit_sprite);
            R_FreeTileset(&tileset);
            goto replay_failed;
        }
#endif
        M_Shutdown();
        S_Shutdown();
        renderer_destroy(&renderer);
        return 1;
    }
    R_SetLevelPalette(&tileset);
    app.cell.w = g_cell_w > 0 ? g_cell_w : (tileset.tile_w > 0 ? tileset.tile_w : CELL_W);
    app.cell.h = g_cell_h > 0 ? g_cell_h : (tileset.tile_h > 0 ? tileset.tile_h : CELL_H);

    P_LoadThings(map_path);
    mobjlist_t objects = P_ListMobjs();
    mobj_t **units = objects.items;
    int unit_count = objects.count;
    if (!app.cinematic_view) apply_actor_defaults(units, unit_count);
    for (int i = 0; i < unit_count; ++i)
        if (units[i]->owner != consoleplayer) P_MobjSetSelected(units[i], false);
    P_UpdateSight();

    /* The cache alone is over 1 MiB, larger than Android's SDL Java thread
     * stack. Its lifetime is the active game, like the other level globals. */
    static spritecache_t decoration_sprites;
    memset(&decoration_sprites, 0, sizeof(decoration_sprites));
    if (!R_InitSprites(data_root, &level, units, unit_count,
                              &decoration_sprites)) {
        I_DriverLog("warning: some %s runtime sprites were not loaded\n", g_game_name);
    }

    if (!(netgame && focus_camera_on_first_player_unit(&app, &level, units, unit_count)) &&
        !focus_camera_on_map_start(&app, &level)) {
        fvec2_t position = unit_count > 0 ? fixed3_xy_to_fvec2(units[0]->core.position) :
            (fvec2_t){ (float)level.width * 0.5f, (float)level.height * 0.5f };
        float focus_gx = position.x;
        float focus_gy = position.y;
        focus_camera_on_grid(&app, &level, focus_gx, focus_gy);
    }
    R_ClampCamera(&app, &level, G_WorldViewportWidth(&app), app.win.h);
    S_Start(&level, data_root);

    printf("Loaded %s (%dx%d, tileset %s, %d units, %d level decorations, %d resource vents). Controls: %s, %s, WASD/arrows pan, G grid, B blocked overlay, Ctrl+A select all, %s.\n",
           map_path, level.width, level.height, level.tileset_name, unit_count,
           level.decoration_count, level.resource_vent_count,
           R_Policy()->input == INPUT_RIGHT_CLICK_ORDERS ? "left select/drag, right order" : "left select/drag/order, right deselect",
#ifdef RTS_ORDER_MODIFIERS
           "Alt+left move without attacking, Ctrl+left attack-move",
#else
           "Alt+left spawn enemy",
#endif
           (R_Policy()->f10 == F10_CONTROL_MENU) ? "F10 menu" : "F10 +100 resources");

    AiContext ai;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    hudtext_t hud_text = { 0 };
    if (g_loadfile[0]) {
        if (!G_GameLoad(g_loadfile, &app, &ai, &hud_text)) {
            HU_PushMessage(&hud_text, HUD_CAPTION("Could not restore saved game", "НЕ УДАЛОСЬ ЗАГРУЗИТЬ ИГРУ"), 5000);
        }
        g_loadfile[0] = '\0';
        P_FreeMobjList(&objects);
        objects = P_ListMobjs(); units = objects.items; unit_count = objects.count;
        R_InitSprites(data_root, &level, units, unit_count, &decoration_sprites);
    }
#ifdef RTS_MODULE_WARCRAFT_2
    W2_ControlsReset();
    W2_ResetSession();
#endif
    /* Loading may restore the local player and race used to build the HUD. */
    menu_t *hud = app.cinematic_view || demo_check ? NULL : G_InitHUD(&app, data_root);
    resync.app = &app; resync.ai = &ai; resync.hud = &hud_text;
    resync.objects = &objects; resync.units = &units; resync.unit_count = &unit_count;
    resync.sprites = &decoration_sprites; resync.data_root = data_root;
    D_SetNetResync(&resync_handlers);
    if (check_only || screenshot_only) {
        if (screenshot_only) {
            app.ticks_ms = I_GetTicks();
            if (level.mission) {
                int before_count = unit_count;
                G_MissionTicker(&level, units, &unit_count,
                                &hud_text, RTS_TICK_MS);
                {
                    fvec2_t camera_cell;
                    if (G_TakeCameraRequest(&camera_cell)) {
                        focus_camera_on_grid(&app, &level, camera_cell.x, camera_cell.y);
                        R_ClampCamera(&app, &level, G_WorldViewportWidth(&app), app.win.h);
                    }
                }
                P_FreeMobjList(&objects);
                objects = P_ListMobjs();
                units = objects.items;
                unit_count = objects.count;
                if (unit_count != before_count && !level.has_camera)
                    focus_camera_on_first_player_unit(&app, &level, units, unit_count);
                R_ClampCamera(&app, &level, G_WorldViewportWidth(&app), app.win.h);
            }
            /* The HUD shows the first of the player's units selected, a
             * mobile one when there is one. */
            {
                mobj_t *shown = NULL;
                for (int i = 0; i < unit_count && !(shown && shown->info && shown->info->speed > 0); ++i) {
                    mobj_t *mo = units[i];
                    if (mo->owner != consoleplayer || mo->remove || mo->hp <= 0) continue;
                    if (!shown || (mo->info && mo->info->speed > 0)) shown = mo;
                }
                if (shown) P_MobjSetSelected(shown, true);
            }
            P_UpdateSight();
            renderer_begin_frame(&renderer, (SDL_Color){ 11, 14, 16, 255 });
            R_DrawLevel(&app, &level, &tileset);
            R_RenderPlayerView(&app, &level, &tileset, units,
                                 unit_count, &unit_sprite,
                                 &decoration_sprites, gameinfo, I_GetTicks());

            R_DrawGridOverlay(&app, &level);
            if (gameinfo->draw_fog)
                gameinfo->draw_fog(&app, &level, &tileset);
            else
                R_DrawFogTiles(&app, &level, &tileset);
            hudview = (hudview_t){units, unit_count, &decoration_sprites, &hud_text, &tileset};
            if (hud) M_MenuDrawer(hud);
            if (renderer_save_screenshot(&renderer, screenshot_path)) {
                printf("Saved screenshot %s.\n", screenshot_path);
            }
        }
        printf("Smoke check OK: %d terrain tiles, %d unit frames from %s, %d resource vents.\n",
               tileset.count, unit_sprite.numlumps, sprite_name, level.resource_vent_count);
        G_ShutdownHUD();
        R_FreeSpriteCache(&decoration_sprites);
        R_FreeSprite(&unit_sprite);
        R_FreeTileset(&tileset);
        P_FreeMobjList(&objects);
        P_FreeLevel(&level);
        M_Shutdown();
        S_Shutdown();
        renderer_destroy(&renderer);
        return 0;
    }

    uint64_t prev            = I_GetPerformanceCounter();
    double   freq            = (double)I_GetPerformanceFrequency();
    int      title_resources = -1;

    /* a loader can extract the requested scenario to a different file.
     * keep the portable name for the session and hash the file actually loaded. */
    const char *loaded_map = level.map_path[0] ? level.map_path : map_path;
    uint32_t    signature;
    if (!G_NetSignature(loaded_map, &signature)) {
        I_DriverLog("Could not fingerprint map %s\n", loaded_map);
        snprintf(neterror, sizeof(neterror), "Map fingerprint failed");
    } else if (playback.file && signature != playback.signature) {
        snprintf(neterror, sizeof(neterror), "Demo map or initial state differs (%08x versus %08x)",
                 signature, playback.signature);
        I_DriverLog("%s\n", neterror);
    } else {
        D_CheckNetGame(signature);
        if (netgame) {
            for (int player = 0; player < doomcom->numplayers; ++player) {
                bool has_units = false;
                for (int i = 0; i < unit_count; ++i)
                    if (units[i]->owner == player && units[i]->hp > 0 &&
                        !units[i]->remove && (units[i]->traits & MF_SELECTABLE)) has_units = true;
                if (has_units) continue;
                snprintf(neterror, sizeof(neterror),
                         "Map has no starting units for player %d; choose a multiplayer map with --map", player + 1);
                break;
            }
        }
    }
    uint64_t check_started = I_GetTicks64();
    int      check_resyncs = netresyncs;
    int      check_base    = 0;
    const char *record_map = map_name;
#ifdef RTS_MODULE_WARCRAFT_2
    record_map = M_FileName(map_name);
#endif
    if (record_demo && !neterror[0] && !G_BeginRecording(&recording, record_demo, record_map, false, 0, signature)) {
        I_DriverLog("Could not record demo %s\n", record_demo);
#ifdef RTS_MODULE_WARCRAFT_2
        if (menu_record) {
            HU_PushMessage(&chat_text, "Cannot write replay. Recording disabled.", 6000);
        } else
#endif
        {
            snprintf(neterror, sizeof(neterror), "Demo recording failed");
        }
    }
    demorecording = recording.file ? &recording : NULL;
    bool demo_done = false;
    double demo_clock = 0;
    ivec2_t demo_view = {-1, -1};

    while (app.running && !neterror[0] && !demo_done) {
        uint64_t now = I_GetPerformanceCounter();
        float frame_dt = (float)((double)(now - prev) / freq);
        if (frame_dt > 0.25f) frame_dt = 0.25f;
        prev = now;

        SDL_Event e;
        while (I_PollEvent(&e)) {
            I_GraphicsEvent(&e);
            if (playback.file) {
                if (e.type == SDL_QUIT) app.running = false;
                else if ((e.type == SDL_KEYDOWN && (attract_playing || e.key.keysym.sym == SDLK_ESCAPE)) ||
                         (attract_playing && e.type == SDL_MOUSEBUTTONDOWN)) demo_done = true;
                if (e.type == SDL_WINDOWEVENT) R_RefreshViewport(&app);
                continue;
            }
            hudview = (hudview_t){units, unit_count, &decoration_sprites, &hud_text, &tileset};
#ifdef RTS_MODULE_WARCRAFT_2
            if (W2_SessionEvent(&e)) {
                continue;
            }
#endif
            if (D_MenuResponder(&app, &e, hud)) {
                if (menumap || menuleave || !app.running) break;
                continue;
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat &&
                e.key.keysym.sym == SDLK_F10) {
                if (R_Policy()->f10 == F10_CONTROL_MENU) {
                    M_StartControlPanel(&app);
                    continue;
                }
                if (netgame || recording.file) continue;
                level.player_resources[consoleplayer][0] += 100;
                HU_PushMessage(&hud_text, HUD_CAPTION("CHEAT: +100 RESOURCES", "+100 РЕСУРСОВ"), 2000);
                continue;
            }
#ifndef RTS_ORDER_MODIFIERS
            if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT &&
#ifdef RTS_MODULE_WARCRAFT_2
                !(I_GetModState() & KMOD_SHIFT) && (!hud || !hud->target) &&
#endif
                (I_GetModState() & KMOD_ALT) != 0) {
                if (netgame || recording.file) continue;
                if (spawn_debug_enemy_unit(&level, &app, e.button.x, e.button.y)) {
                    P_FreeMobjList(&objects);
                    objects = P_ListMobjs();
                    units = objects.items;
                    unit_count = objects.count;
                    if (!R_InitSprites(data_root, &level,
                                             units, unit_count,
                                             &decoration_sprites)) {
                        I_DriverLog("warning: failed to load debug enemy sprite\n");
                    }
                }
                continue;
            }
#endif
            /* Cancellation applies over the HUD too, before its responders
             * consume mouse buttons. Future games can retain right orders. */
            if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_RIGHT &&
                !(R_Policy()->input == INPUT_RIGHT_CLICK_ORDERS)) {
                if (hud && M_MenuResponder(hud, &app, &e)) continue;
                G_Responder(&app, &level, units, unit_count, &unit_sprite,
                             &decoration_sprites, gameinfo, &e);
                continue;
            }
            if (hud && M_MenuResponder(hud, &app, &e)) {
                if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
                    app.dragging_select = false;
                    app.selection_rect = (irect_t){0};
                }
                continue;
            }
            G_Responder(&app, &level, units, unit_count, &unit_sprite,
                         &decoration_sprites, gameinfo, &e);
        }
        if (menumap || menuleave || !app.running || demo_done) break;
        if (g_savefile[0]) {
            bool saved = G_GameSave(g_savefile, g_savename, &app, &ai, &hud_text);
            HU_PushMessage(&hud_text, saved ? HUD_CAPTION("Game saved", "ИГРА СОХРАНЕНА") : HUD_CAPTION("Could not save game", "НЕ УДАЛОСЬ СОХРАНИТЬ ИГРУ"), 5000);
            g_savefile[0] = '\0';
        }
#ifdef RTS_MODULE_WARCRAFT_2
        if (!menuactive && !W2_Typing()) {
            G_CameraMove(&app, frame_dt);
            W2_UpdateTracking(&app);
        }
#else
        if (!menuactive) G_CameraMove(&app, frame_dt);
#endif
        M_Ticker();
        R_ClampCamera(&app, &level, G_WorldViewportWidth(&app), app.win.h);
        /* A menu lobby belongs to the next level, not the paused old world. */
        int runtics;
        if (playback.file) {
            demo_clock += frame_dt * RTS_TICRATE * game_speed / 100;
            int64_t due = demo_check ? 512 : (int64_t)demo_clock - gametic;
            runtics = due > 512 ? 512 : due > 0 ? (int)due : 0;
        } else runtics = I_NetMenuSession() ? 0 : TryRunTics();
        if (check_tics && runtics > check_tics - gametic) runtics = check_tics - gametic;
        while (runtics-- > 0) {
            if (playback.file) {
                if (!G_ReadDemoTic(&playback, gametic, demo_camera, &app)) {
                    demo_done = true;
                    break;
                }
            } else if (!D_RunTiccmds()) break;
            if (recording.file && !menuactive) {
                irect_t view = G_WorldViewport(&app);
                cell_t seen = R_ScreenToMapGrid(&app, &level, view.x + view.w / 2, view.y + view.h / 2);
                ivec2_t center = {seen.x, seen.y};
                if (L_Contains(&level, center.x, center.y) && !ivec2_equal(center, demo_view)) {
                    char note[48];
                    snprintf(note, sizeof(note), "view %d.5 %d.5", center.x, center.y);
                    if (!G_WriteDemoNote(&recording, gametic, 'N', note)) recording.failed = true;
                    demo_view = center;
                }
            }
            /* Like Doom, menu pause stops the world, not the tic clock.
             * Multiplayer continues so opening a menu cannot stall peers. */
            if (recording.file && menuactive && !netgame &&
                !G_WriteDemoNote(&recording, gametic, 'N', "hold")) recording.failed = true;
            if (paused || playback.hold || (menuactive && !netgame)) {
                ++gametic;
#ifdef RTS_ROLLBACK
                if (net_replaying) {
                    continue;
                }
#endif
                if (!playback.file) NetUpdate();
                continue;
            }
            /* A campaign trigger can freeze the world while the mission
             * ticker keeps running (G_WorldFrozen). */
            bool frozen = !app.cinematic_view && G_WorldFrozen();
            if (!frozen) P_Ticker();
            P_FreeMobjList(&objects);
            objects = P_ListMobjs();
            units = objects.items;
            unit_count = objects.count;
            if (!app.cinematic_view && level.mission) {
                int before_count = unit_count;
                G_MissionTicker(&level, units, &unit_count,
                                &hud_text, RTS_TICK_MS);
                {
                    fvec2_t camera_cell;
                    if (G_TakeCameraRequest(&camera_cell)) {
                        focus_camera_on_grid(&app, &level, camera_cell.x, camera_cell.y);
                        R_ClampCamera(&app, &level, G_WorldViewportWidth(&app), app.win.h);
                    }
                }
                P_FreeMobjList(&objects);
                objects = P_ListMobjs();
                units = objects.items;
                unit_count = objects.count;
                if (unit_count != before_count) {
                    if (!level.has_camera) focus_camera_on_first_player_unit(&app, &level, units, unit_count);
                    R_ClampCamera(&app, &level, G_WorldViewportWidth(&app), app.win.h);
                    if (!R_InitSprites(data_root, &level,
                                             units, unit_count,
                                             &decoration_sprites)) {
                        I_DriverLog("warning: failed to load scripted runtime sprites\n");
                    }
                }
            }
            /* After the mission, before production, as rts_game_model_tick orders it. */
            if (!app.cinematic_view) G_OutcomeTicker(units, unit_count);
            int before_production_count = unit_count;
            bool production_spawned;
            /* Every game's computer players buy through the universal AI. */
            bool after_production = ai.game && ai.game->after_production;
            if (!frozen && !app.cinematic_view && !after_production) {
                P_AiTick(&ai, &level, units, unit_count, gameinfo, RTS_TICK_MS);
            }
            production_spawned = !frozen && G_UpdateProduction(&level, units, &unit_count, RTS_TICK_MS);
            P_FreeMobjList(&objects);
            objects = P_ListMobjs();
            units = objects.items;
            unit_count = objects.count;
            if (!frozen && !app.cinematic_view && after_production) {
                P_AiTick(&ai, &level, units, unit_count, gameinfo, RTS_TICK_MS);
                P_FreeMobjList(&objects);
                objects    = P_ListMobjs();
                units      = objects.items;
                unit_count = objects.count;
            }
            if (production_spawned || unit_count != before_production_count) {
                if (!R_InitSprites(data_root, &level,
                                         units, unit_count,
                                         &decoration_sprites)) {
                    I_DriverLog("warning: failed to load produced unit sprite\n");
                }
            }
#ifdef RTS_ROLLBACK
            if (net_replaying) {
                ++gametic;
                continue;
            }
#endif
            HU_Ticker(&hud_text, RTS_TICK_MS / 1000.0f);
            HU_Ticker(&chat_text, RTS_TICK_MS / 1000.0f);
            if (hud) {
                hudview = (hudview_t){units, unit_count, &decoration_sprites, &hud_text, &tileset};
                if (hud->ticker) hud->ticker(hud);
                else M_MenuTicker(hud);
            }
            ++gametic;
            if (!playback.file) NetUpdate();
        }
        if (neterror[0]) break;
#ifdef RTS_ROLLBACK
        if (resync.count) {
            for (int i = 0; i < resync.count; ++i) {
                mobj_t *unit = P_MobjById(resync.selected[i].id);
                if (unit && unit->type_id == resync.selected[i].type && unit->owner == resync.selected[i].owner && !unit->remove && unit->hp > 0 && (unit->traits & MF_SELECTABLE) && G_UnitCommandable(unit)) {
                    P_MobjSetSelected(unit, true);
                }
            }
            resync.count = 0;
        }
        net_replaying = false;
#endif
        if (check_tics && gametic == check_tics) {
#ifdef RTS_ROLLBACK
            if (netgame && !D_Confirmed()) {
                I_Delay(1);
                continue;
            }
            if (netgame) {
                printf("Network prediction: predicted=%d rollbacks=%d replayed=%d resyncs=%d\n", net_predicted, net_rollbacks, net_replayed, netresyncs);
            }
#endif
            printf("Network check: player=%d gametic=%d consistency=%08x\n",
                   consoleplayer + 1, gametic, G_Consistency());
            app.running = false;
        }
        /* a full peer timeout can consume the whole diagnostic grace
         * period. Measure the remaining run from the confirmed restart. */
        if (check_tics && check_resyncs != netresyncs) {
            check_started = I_GetTicks64();
            check_resyncs = netresyncs;
            check_base    = gametic;
        }
        if (check_tics && I_GetTicks64() - check_started > (uint64_t)(check_tics - check_base) * 100000 / (RTS_TICRATE * game_speed) + 30000) {
            snprintf(neterror, sizeof(neterror), "Network check timed out at tic %d", gametic);
            I_DriverLog("%s\n", neterror);
            app.running = false;
        }
        if (check_tics || demo_check || demo_done) { if (check_tics) I_Delay(1); continue; }
        if (level.player_resources[consoleplayer][0] != title_resources) {
            char title[128];
            title_resources = level.player_resources[consoleplayer][0];
            snprintf(title, sizeof(title), "open-rts - %s - Resources %d", g_game_name, title_resources);
            I_SetWindowTitle(app.window, title);
        }

        app.ticks_ms = I_GetTicks();
        S_UpdateSounds(&app, &level);
        renderer_begin_frame(&renderer, (SDL_Color){ 11, 14, 16, 255 });
        R_DrawLevel(&app, &level, &tileset);
        R_RenderPlayerView(&app, &level, &tileset, units, unit_count, &unit_sprite,
                             &decoration_sprites, gameinfo, I_GetTicks());

        R_DrawGridOverlay(&app, &level);
        if (gameinfo->draw_fog)
            gameinfo->draw_fog(&app, &level, &tileset);
        else
            R_DrawFogTiles(&app, &level, &tileset);
        if (app.dragging_select)
            V_DrawRectOutline(app.selection_rect, V_NearestIndex(0xff62e0a1u));
        hudview = (hudview_t){units, unit_count, &decoration_sprites, &hud_text, &tileset};
        if (hud) M_MenuDrawer(hud);
#ifdef RTS_MODULE_WARCRAFT_2
        W2_DrawSession(&app);
#endif
        M_Drawer(&app);
        renderer_end_frame(&renderer);
        if (playback.file) I_Delay(1);
    }

    /* Let bounded-check clients consume the final commands and quit before
     * shutting down their relay. No further simulation tics run here. */
    if (check_tics && gametic == check_tics && netgame && !consoleplayer && !I_NetJoining()) {
        D_SetNetResync(NULL);
        uint64_t until = I_GetTicks64() + 2000;
        bool waiting = true;
        while (waiting && !neterror[0] && I_GetTicks64() < until) {
            NetUpdate();
            waiting = false;
            for (int p = 1; p < doomcom->numplayers; ++p) waiting |= playeringame[p];
            I_Delay(1);
        }
    }
    int exit_code = neterror[0] || menuerror || playback.failed ? 1 : 0;
    if (demo_check && playback.finished)
        printf("Demo check: gametic=%d consistency=%08x\n", gametic, G_Consistency());
    if (recording.file && !G_EndRecording(&recording, gametic)) {
        I_DriverLog("Demo recording failed: %s\n", record_demo);
#ifdef RTS_MODULE_WARCRAFT_2
        if (menu_record) {
            remove(record_demo);
        } else
#endif
        {
            exit_code = 1;
        }
    }
    demorecording = NULL;
    record_demo = NULL;
    G_CloseDemo(&playback);
    if (!neterror[0]) {
        if (!menumap && I_NetMenuSession()) I_CancelNetGame();
        if (!(menumap && I_NetMenuSession())) D_QuitNetGame();
    }
#ifdef RTS_MODULE_WARCRAFT_2
    W2_ResetSession();
#endif
    G_ShutdownHUD();
    R_FreeSpriteCache(&decoration_sprites);
    R_FreeSprite(&unit_sprite);
    R_FreeTileset(&tileset);
    P_FreeMobjList(&objects);
    P_FreeLevel(&level);
#ifdef RTS_MODULE_WARCRAFT_2
replay_return:
    if (menu_replay && app.running) {
        menu_replay = false;
        D_SetGameSpeed(return_speed);
        neterror[0] = 0;
        app.cinematic_view = app.cinematic_fog = false;
        M_ClearMenus();
        M_StartControlPanel(&app);
        if (exit_code) {
        M_StartMessage(HUD_CAPTION("Replay data or game rules do not match.", "ДАННЫЕ ПОВТОРА ИЛИ ПРАВИЛА ИГРЫ НЕ СОВПАДАЮТ"));
        }
        goto main_menu;
    }
#endif
    if (attract_playing && app.running) {
        if (exit_code) attract_demo = NULL;
        attract_playing = false;
        neterror[0] = 0;
        app.cinematic_view = app.cinematic_fog = false;
        M_StartControlPanel(&app);
        goto main_menu;
    }
    if (neterror[0]) goto network_failure;
    if (app.running && menumap && !exit_code) goto load_level;
    if (app.running && menuleave && !exit_code) {
        menuleave = false;
        M_StartControlPanel(&app);
        goto main_menu;
    }
    M_Shutdown();
    S_Shutdown();
    renderer_destroy(&renderer);
    return exit_code;
#ifdef RTS_MODULE_WARCRAFT_2
replay_failed:
    G_CloseDemo(&playback);
    D_QuitNetGame();
    exit_code = 1;
    goto replay_return;
#endif
network_failure:
    I_DriverLog("%s\n", neterror);
    if (check_tics || !app.running || menuerror) {
        D_QuitNetGame();
        M_Shutdown();
        S_Shutdown();
        renderer_destroy(&renderer);
        return 1;
    }
    D_NetGameError(&app);
    goto main_menu;
usage:
    I_DriverLog("Invalid arguments. Use --help for command-line options.\n");
    return 1;
help:
    printf("Usage: %s [options] [data-root [map [sprite]]]\n"
           "  --host                 Host a game (you are player 1)\n"
           "  --player-name <name>   Override OPEN_RTS_PLAYER_NAME for this run\n"
           "  --players <2..%d>       Players to wait for; default 2\n"
           "  --join <host[:port]>   Join; receive the host's map and player slot\n"
           "  --port <1..65535>      Local UDP port; host 5029, client automatic\n"
           "  --map <path>           Map relative to data root; chosen by host\n"
           "  -map=<path>           Start directly in a map (also --map=<path>)\n"
           "  --speed <10..200>     Simulation speed percent; default 100; joiners use host speed\n"
           "  Dark Colony opens its main menu when no map is supplied.\n"
           "  --check and --net-check use the default map; screenshots show startup.\n"
           "  --data <directory>     Game data directory (default %s, or that path beside the executable)\n"
           "  --sprite <path>        Default sprite asset\n"
           "  --software            Use the software renderer\n"
           "  --nosound             Disable sound effects\n"
           "  --window <WxH>         Initial window size (default "
#ifdef RTS_NATIVE_WORLD
           "1280x960"
#else
           "640x480"
#endif
           ")\n"
           "  --record-demo <file>   Record an offline match started with --map\n"
           "  --play-demo <file>     Replay an offline demo's commands\n"
           "  --demo-check <file>    Replay headlessly and print the final state hash\n"
           "  --attract-demo <file>  Play a demo after ten seconds in the main menu\n"
           "  --check | --screenshot <file.bmp>   Offline smoke check\n"
           "  --net-check <tics>     Run a bounded headless simulation\n"
           "  --net <1..%d> <peers...>  Legacy manual peer setup\n"
           "  --dup <1..9> --extratic  Doom command timing/redundancy\n",
           argv[0], MAXPLAYERS, g_game_default_root, MAXPLAYERS);
    return 0;
}
