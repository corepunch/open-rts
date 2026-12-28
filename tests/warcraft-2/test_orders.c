#include "t_local.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II orders", #c)

static app_t      app;
static menu_t    *hud;
static mobjlist_t actors;

static void    field(void) {
    P_FreeMobjList(&actors);
    P_FreeLevel(&level);
    P_InitThinkers();
    G_InitGame();
    W2_ControlsReset();
    G_ClearTiccmds();
    app                      = (app_t){.win = {640, 480}, .cell = {32, 32}};
    consoleplayer            = 0;
    level.width              = 32;
    level.height             = 32;
    level.tile_ids           = calloc(1024, sizeof(*level.tile_ids));
    level.blocked            = calloc(1024, 1);
    level.cell_solid         = calloc(1024, 1);
    level.cell_terrain       = calloc(1024, 1);
    level.speeds             = calloc(1, sizeof(*level.speeds));
    level.resource_vents     = calloc(1, sizeof(*level.resource_vents));
    level.speeds->class_count   = 4;
    level.speeds->terrain[1][0] = 100;
    for (int i = 0; i < 3; ++i) {
        level.player_resources[0][i] = 10000;
    }
}

static mobj_t *spawn(int type, int x, int y) {
    mobj_t *actor = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0), type);
    assert(actor);
    actor->owner      = 0;
    actor->team       = 0;
    actor->allegiance = ALLEGIANCE_PLAYER;
    return actor;
}

static void    select_one(mobj_t *unit) {
    P_FreeMobjList(&actors);
    actors = P_ListMobjs();
    for (int i = 0; i < actors.count; ++i) {
        P_MobjSetSelected(actors.items[i], actors.items[i] == unit);
    }
    hudview = (hudview_t){.units = actors.items, .unit_count = actors.count};
    hud->refresh(hud);
}

static void    event(SDL_Event e) {
    if (!W2_SessionEvent(&e) && !t_hud_event(hud, &app, actors.items, actors.count, &e)) {
        G_Responder(&app, &level, actors.items, actors.count, NULL, NULL, gameinfo, &e);
    }
}

static void    mouse(int x, int y, int button, int clicks) {
    SDL_Event e = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = button, .clicks = clicks, .x = x, .y = y}};
    event(e);
    e.type = SDL_MOUSEBUTTONUP;
    event(e);
}

static void    press(SDL_Keycode code, SDL_Keymod mod) {
    event((SDL_Event){.key = {.type = SDL_KEYDOWN, .keysym = {.sym = code, .mod = mod}}});
}

static void    drag(int x0, int y0, int x1, int y1) {
    event((SDL_Event){.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT, .x = x0, .y = y0}});
    event((SDL_Event){.motion = {.type = SDL_MOUSEMOTION, .x = x1, .y = y1}});
    event((SDL_Event){.button = {.type = SDL_MOUSEBUTTONUP, .button = SDL_BUTTON_LEFT, .x = x1, .y = y1}});
}

static int     mixed_selection(void) {
    field();
    mobj_t *barracks = spawn(MT_HUMAN_BARRACKS,  8,  4);
    mobj_t *soldier  = spawn(MT_FOOTMAN,        12,  4);
    mobj_t *worker   = spawn(MT_PEASANT,        16,  4);
    mobj_t *second   = spawn(MT_HUMAN_BARRACKS,  8, 10);
    mobj_t *farm     = spawn(MT_FARM,           12, 10);
    mobj_t *another  = spawn(MT_FARM,           16, 10);
    select_one(barracks);
    uint32_t hash = G_Consistency();
    drag(221, 88, 578, 200);
    CHECK(P_MobjIsSelected(soldier) && P_MobjIsSelected(worker) && !P_MobjIsSelected(barracks));
    /* a move across the map must not set the barracks rally point */
    netactive = true;
    mouse(584, 240, SDL_BUTTON_RIGHT, 1);
    ticcmd_t cmd;
    G_BuildTiccmd(&cmd);
    netactive = false;
    CHECK(cmd.order == TC_ORDER && cmd.count == 2 && cmd.units[0] == soldier->id && cmd.units[1] == worker->id);
    drag(574, 390, 350, 97);
    CHECK(P_MobjIsSelected(soldier) && P_MobjIsSelected(worker) && !P_MobjIsSelected(farm) && !P_MobjIsSelected(another));
    press(SDLK_1, KMOD_CTRL);
    SDL_SetModState(KMOD_SHIFT);
    drag(212, 280, 573, 387);
    CHECK(P_MobjIsSelected(soldier) && P_MobjIsSelected(worker) && !P_MobjIsSelected(second) && !P_MobjIsSelected(farm));
    mouse(272, 144, SDL_BUTTON_LEFT, 1);
    CHECK(P_MobjIsSelected(barracks) && !P_MobjIsSelected(soldier) && !P_MobjIsSelected(worker));
    press(SDLK_1, KMOD_SHIFT);
    CHECK(app.groups[1].count == 2);
    drag(220, 86, 579, 199);
    CHECK(P_MobjIsSelected(barracks) && !P_MobjIsSelected(soldier) && !P_MobjIsSelected(worker));
    SDL_SetModState(KMOD_CTRL | KMOD_SHIFT);
    mouse(400, 144, SDL_BUTTON_LEFT, 1);
    CHECK(P_MobjIsSelected(barracks) && !P_MobjIsSelected(soldier));
    SDL_SetModState(KMOD_SHIFT);
    mouse(400, 144, SDL_BUTTON_LEFT, 1);
    CHECK(!P_MobjIsSelected(barracks) && P_MobjIsSelected(soldier) && !P_MobjIsSelected(worker));
    SDL_SetModState(KMOD_NONE);
    drag(210, 80, 331, 391);
    CHECK(P_MobjIsSelected(barracks) && P_MobjIsSelected(second) && !P_MobjIsSelected(soldier));
    drag(354, 290, 576, 390);
    CHECK(P_MobjIsSelected(farm) != P_MobjIsSelected(another));
    mouse(400, 336, SDL_BUTTON_LEFT, 2);
    CHECK(P_MobjIsSelected(farm) && !P_MobjIsSelected(another));
    mouse(272, 144, SDL_BUTTON_LEFT, 2);
    CHECK(P_MobjIsSelected(barracks) && P_MobjIsSelected(second) && !P_MobjIsSelected(farm));
    press(SDLK_a, KMOD_CTRL);
    CHECK(P_MobjIsSelected(soldier) && P_MobjIsSelected(worker) && !P_MobjIsSelected(barracks) && !P_MobjIsSelected(second) && !P_MobjIsSelected(farm) && !P_MobjIsSelected(another));
    CHECK(G_Consistency() == hash);
    return 0;
}

static int     model_selection(void) {
    field();
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = "EARS.PUD"};
    CHECK(model && rts_game_model_load(model, &config));
    actors = P_ListMobjs();
    int worker = -1, hall = -1;
    for (int i = 0; i < actors.count; ++i) {
        const mobj_t *unit = actors.items[i];
        if (unit->owner == consoleplayer) {
            if (unit->traits & MF_HARVESTER) {
                worker = i;
            }
            if (mobjinfo[unit->type_id].w2.flags & W2_HALL) {
                hall = i;
            }
        }
    }
    CHECK(worker >= 0 && hall >= 0);
    CHECK(rts_game_model_command(model, &(RtsGameCommand){.kind = RTS_GAME_COMMAND_SELECT_ALL_PLAYER_UNITS}));
    CHECK(P_MobjIsSelected(actors.items[worker]) && !P_MobjIsSelected(actors.items[hall]));
    RtsGameCommand cmd = {.kind = RTS_GAME_COMMAND_SELECT_UNIT_INDEX, .data.select_unit_index = {.unit_index = hall, .additive = true}};
    CHECK(rts_game_model_command(model, &cmd));
    CHECK(!P_MobjIsSelected(actors.items[worker]) && P_MobjIsSelected(actors.items[hall]));
    cmd.data.select_unit_index.unit_index = worker;
    CHECK(rts_game_model_command(model, &cmd));
    CHECK(P_MobjIsSelected(actors.items[worker]) && !P_MobjIsSelected(actors.items[hall]));
    P_FreeMobjList(&actors);
    rts_game_model_destroy(model);
    return 0;
}

/* sample the held state for six frames after the same HUD dispatch
 * as the driver. Sending just a keydown misses the camera conflict. */
static void    hold(SDL_Keycode code, SDL_Scancode scan, SDL_Keymod mod) {
    Uint8     keys[SDL_NUM_SCANCODES] = {0};
    SDL_Event e                        = {.key = {.type = SDL_KEYDOWN, .keysym = {.sym = code, .scancode = scan, .mod = mod}}};
    keys[scan] = 1;
    event(e);
    for (int i = 0; i < 6; ++i) {
        w2_camera_move(&app, 1.0f / 60.0f, keys);
    }
    e.type = SDL_KEYUP;
    event(e);
}

static int     camera(void) {
    field();
    mobj_t *barracks = spawn(MT_HUMAN_BARRACKS, 8, 4);
    mobj_t *soldier  = spawn(MT_FOOTMAN,       12, 4);
    mobj_t *worker   = spawn(MT_PEASANT,       16, 4);
    select_one(barracks);
    hold(SDLK_a, SDL_SCANCODE_A, KMOD_CTRL);
    CHECK(P_MobjIsSelected(soldier) && P_MobjIsSelected(worker) && !P_MobjIsSelected(barracks));
    CHECK(!app.cam.x && !app.cam.y);
    select_one(soldier);
    netactive = true;
    hold(SDLK_s, SDL_SCANCODE_S, KMOD_NONE);
    ticcmd_t cmd;
    G_BuildTiccmd(&cmd);
    netactive = false;
    CHECK(cmd.order == TC_STOP && !app.cam.x && !app.cam.y);
    hold(SDLK_a, SDL_SCANCODE_A, KMOD_NONE);
    CHECK(hud->target && !app.cam.x && !app.cam.y);
    press(SDLK_ESCAPE, KMOD_NONE);
    select_one(NULL);
    hold(SDLK_a,     SDL_SCANCODE_A,     KMOD_NONE);
    hold(SDLK_DOWN,  SDL_SCANCODE_DOWN,  KMOD_NONE);
    CHECK(fabsf(app.cam.x - 60) < 0.001f && fabsf(app.cam.y + 60) < 0.001f);
    hold(SDLK_RIGHT, SDL_SCANCODE_RIGHT, KMOD_NONE);
    hold(SDLK_w,     SDL_SCANCODE_W,     KMOD_NONE);
    CHECK(fabsf(app.cam.x) < 0.001f && fabsf(app.cam.y) < 0.001f);
    return 0;
}

static int     selection(void) {
    field();
    mobj_t *first  = spawn(MT_FOOTMAN,  8, 4);
    mobj_t *second = spawn(MT_FOOTMAN, 11, 4);
    mobj_t *other  = spawn(MT_FOOTMAN, 22, 4);
    mobj_t *worker = spawn(MT_PEASANT,  9, 6);
    mobj_t *next   = spawn(MT_PEASANT, 12, 6);
    mobj_t *enemy  = spawn(MT_FOOTMAN, 14, 4);
    enemy->owner      = 1;
    enemy->team       = 1;
    enemy->allegiance = ALLEGIANCE_ENEMY;
    select_one(worker);
    uint32_t hash = G_Consistency();
    mouse(272, 144, SDL_BUTTON_LEFT, 2);
    CHECK(P_MobjIsSelected(first) && P_MobjIsSelected(second) && !P_MobjIsSelected(other) && !P_MobjIsSelected(worker) && !P_MobjIsSelected(enemy));
    SDL_SetModState(KMOD_SHIFT);
    mouse(368, 144, SDL_BUTTON_LEFT, 1);
    SDL_SetModState(KMOD_NONE);
    CHECK(P_MobjIsSelected(first) && !P_MobjIsSelected(second));
    press(SDLK_3, KMOD_CTRL);
    select_one(second);
    press(SDLK_3, KMOD_SHIFT);
    press(SDLK_3, KMOD_SHIFT);
    CHECK(app.groups[3].count == 2);
    select_one(worker);
    press(SDLK_3, KMOD_NONE);
    CHECK(P_MobjIsSelected(first) && P_MobjIsSelected(second));
    press(SDLK_i, KMOD_ALT);
    CHECK(P_MobjIsSelected(worker) && !P_MobjIsSelected(first));
    press(SDLK_i, KMOD_ALT);
    CHECK(P_MobjIsSelected(next));
    press(SDLK_F3, KMOD_SHIFT);
    fvec2_t saved = app.cam;
    app.cam = (fvec2_t){0};
    press(SDLK_F3, KMOD_NONE);
    CHECK(app.cam.x == saved.x && app.cam.y == saved.y);
    W2_LastEvent(first);
    press(SDLK_SPACE, KMOD_NONE);
    CHECK(app.cam.x != saved.x);
    press(SDLK_c, KMOD_ALT);
    CHECK(app.cam.x == saved.x);
    press(SDLK_t, KMOD_CTRL);
    next->core.position.x += FIXED_ONE;
    W2_UpdateTracking(&app);
    CHECK(app.cam.x == saved.x - app.cell.w);
    press(SDLK_t, KMOD_CTRL);
    next->core.position.x -= FIXED_ONE;
    W2_UpdateTracking(&app);
    CHECK(app.cam.x == saved.x - app.cell.w && G_Consistency() == hash);
    app.cam = (fvec2_t){0};
    for (int i = 0; i < 6; ++i) {
        spawn(MT_FOOTMAN, 6 + i, 9);
    }
    select_one(first);
    press(SDLK_a, KMOD_CTRL);
    event((SDL_Event){.motion = {.type = SDL_MOUSEMOTION, .x = 30, .y = 190}});
    event((SDL_Event){.wheel = {.type = SDL_MOUSEWHEEL, .y = -1}});
    hud->refresh(hud);
    netactive = true;
    mouse(24 + 4 * 13, 26 + 4 * 10, SDL_BUTTON_RIGHT, 1);
    ticcmd_t cmd;
    G_BuildTiccmd(&cmd);
    CHECK(cmd.count == 11 && cmd.order == TC_ORDER && fixed2_equal(fixed3_xy(cmd.position), FIXED2_LIT(13.5, 10.5)));
    CHECK(!app.cam.x && !app.cam.y);
    mouse(30, 190, SDL_BUTTON_LEFT, 1);
    CHECK(P_MobjIsSelected(actors.items[10]) && !P_MobjIsSelected(first));
    press(SDLK_m, KMOD_NONE);
    mouse(24 + 4 * 25, 26 + 4 * 23, SDL_BUTTON_LEFT, 1);
    G_BuildTiccmd(&cmd);
    CHECK(!hud->target && !app.cam.x && !app.cam.y && cmd.count == 1 && cmd.order == TC_MOVE && fixed2_equal(fixed3_xy(cmd.position), FIXED2_LIT(25.5, 23.5)));
    mouse(24 + 4 * 25, 26 + 4 * 23, SDL_BUTTON_LEFT, 1);
    CHECK(app.cam.x && app.cam.y);
    netactive = false;
    return 0;
}

/* the attack cursor must preserve the picked ID through the wire.
 * a plain right click or an old unmarked command cannot cause friendly fire */
static int     friendly_fire(void) {
    field();
    mobj_t *one = spawn(MT_FOOTMAN,  8, 4);
    mobj_t *two = spawn(MT_FOOTMAN, 13, 4);
    select_one(one);
    mouse(432, 144, SDL_BUTTON_RIGHT, 1);
    CHECK(one->w2.march == W2_FOLLOW && !one->attack.target);
    press(SDLK_s, KMOD_NONE);
    netactive = true;
    press(SDLK_a, KMOD_NONE);
    CHECK(hud->target);
    mouse(432, 144, SDL_BUTTON_LEFT, 1);
    netactive = false;
    ticcmd_t cmd;
    uint8_t  wire[TICCMD_WIRE_MAX];
    G_BuildTiccmd(&cmd);
    size_t bytes = G_EncodeTiccmd(wire, &cmd);
    CHECK(G_DecodeTiccmd(wire, bytes, &cmd) == bytes && cmd.order == TC_ATTACK && cmd.target == two->id && cmd.product == W2_FORCE_ATTACK);
    G_RunTiccmd(1, &cmd);
    CHECK(!one->attack.target && !P_HasMoveOrder(one));
    cmd.product = 0;
    G_RunTiccmd(0, &cmd);
    CHECK(!one->attack.target && !P_HasMoveOrder(one));
    cmd.product  = W2_FORCE_ATTACK;
    cmd.count    = 2;
    cmd.units[1] = two->id;
    G_RunTiccmd(0, &cmd);
    CHECK(one->attack.target == two && !two->attack.target && !P_HasMoveOrder(two));
    int health = two->hp;
    for (int i = 0; i < 500 && two->hp == health; ++i) {
        P_Ticker();
        CHECK(!ivec2_equal(fixed2_cell(fixed3_xy(one->core.position)), fixed2_cell(fixed3_xy(two->core.position))));
    }
    CHECK(two->hp < health && !two->attack.target && !W2_AcquireTarget(one, true));
    press(SDLK_s, KMOD_NONE);
    health = two->hp;
    for (int i = 0; i < 240; ++i) {
        P_Ticker();
    }
    CHECK(two->hp == health && !one->attack.target && !two->attack.target);
    two->owner      = 1;
    two->team       = 1;
    two->allegiance = ALLEGIANCE_ALLIED;
    W2_SetDiplomacy(0, 1, 1);
    W2_SetDiplomacy(1, 0, 1);
    select_one(one);
    press(SDLK_a, KMOD_NONE);
    mouse(432, 144, SDL_BUTTON_LEFT, 1);
    CHECK(one->attack.target == two);
    for (int i = 0; i < 180 && two->hp == health; ++i) {
        P_Ticker();
    }
    CHECK(two->hp < health && !two->attack.target && !P_CanTarget(two, one));

    field();
    mobj_t *archer = spawn(MT_ARCHER,  8, 4);
    mobj_t *farm   = spawn(MT_FARM,   12, 4);
    select_one(archer);
    press(SDLK_a, KMOD_NONE);
    mouse(400, 144, SDL_BUTTON_LEFT, 1);
    CHECK(archer->attack.target == farm);
    uint32_t id = farm->id;
    for (int i = 0; i < 10000 && P_MobjById(id); ++i) {
        P_Ticker();
    }
    P_Ticker();
    CHECK(!P_MobjById(id) && !archer->attack.target && !archer->w2.march);
    return 0;
}

static int     queue(void) {
    field();
    mobj_t *one = spawn(MT_FOOTMAN, 8, 4);
    mobj_t *two = spawn(MT_GRUNT,  11, 7);
    select_one(one);
    netactive = true;
    mouse(400, 144, SDL_BUTTON_RIGHT, 1);
    SDL_SetModState(KMOD_SHIFT);
    mouse(400, 304, SDL_BUTTON_RIGHT, 1);
    SDL_SetModState(KMOD_NONE);
    select_one(two);
    netactive = false;
    for (int i = 0; i < 2; ++i) {
        ticcmd_t cmd;
        uint8_t  wire[TICCMD_WIRE_MAX];
        G_BuildTiccmd(&cmd);
        size_t bytes = G_EncodeTiccmd(wire, &cmd);
        CHECK(G_DecodeTiccmd(wire, bytes, &cmd) == bytes && cmd.queued == (i == 1));
        G_RunTiccmd(0, &cmd);
    }
    fixed2_t points[W2_ORDER_LIMIT];
    CHECK(w2_destinations(one, points) == 2 && !P_HasMoveOrder(two));
    CHECK(fixed2_equal(points[0], FIXED2_LIT(12.5, 4.5)) && fixed2_equal(points[1], FIXED2_LIT(12.5, 9.5)));
    size_t   bytes = W2_OrdersSize();
    uint8_t *saved = malloc(bytes);
    uint32_t hash  = G_Consistency();
    CHECK(saved && bytes);
    W2_SaveOrders(saved);
    CHECK(!W2_LoadOrders(saved, bytes - 1) && G_Consistency() == hash);
    W2_ClearOrders();
    CHECK(G_Consistency() != hash && W2_LoadOrders(saved, bytes) && G_Consistency() == hash);
    free(saved);
    bool reached = false;
    for (int tick = 0; tick < 600 && P_HasMoveOrder(one); ++tick) {
        P_Ticker();
        reached |= fixed2_equal(fixed3_xy(one->core.position), points[0]);
    }
    CHECK(reached && fixed2_equal(fixed3_xy(one->core.position), points[1]) && !W2_OrdersSize());
    ticcmd_t go = {.order = TC_MOVE, .count = 1, .units = {one->id}, .position = fixed3_from_fixed2(points[0], 0)};
    G_RunTiccmd(0, &go);
    go.queued = true;
    G_RunTiccmd(0, &go);
    CHECK(W2_OrdersSize());
    go.order = TC_STOP;
    G_RunTiccmd(0, &go);
    P_Ticker();
    CHECK(!W2_OrdersSize() && !P_HasMoveOrder(one));
    return 0;
}

static int     buildings(void) {
    field();
    mobj_t *worker = spawn(MT_PEASANT, 6, 6);
    select_one(worker);
    press(SDLK_b, KMOD_NONE);
    press(SDLK_f, KMOD_NONE);
    SDL_SetModState(KMOD_ALT | KMOD_SHIFT);
    mouse(272, 208, SDL_BUTTON_LEFT, 1);
    CHECK(hud->target && worker->w2.build_phase == W2_BUILD_TO_SITE);
    for (int tick = 0; tick < 600 && worker->w2.build_phase == W2_BUILD_TO_SITE; ++tick) {
        P_Ticker();
    }
    CHECK(worker->w2.build_phase == W2_BUILD_WORKING && !P_MobjIsSelected(worker));
    mouse(400, 208, SDL_BUTTON_LEFT, 1);
    SDL_SetModState(KMOD_NONE);
    CHECK(hud->target && W2_OrdersSize());
    press(SDLK_ESCAPE, KMOD_NONE);
    CHECK(!hud->target);
    for (int tick = 0; tick < 5000 && worker->w2.build_phase; ++tick) {
        P_Ticker();
    }
    CHECK(!worker->w2.build_phase && !W2_OrdersSize() && w2_food(0).buildings == 2);
    CHECK(level.player_resources[0][0] == 9000 && level.player_resources[0][1] == 9500);
    mobj_t *barracks = spawn(MT_HUMAN_BARRACKS, 8, 10);
    spawn(MT_ELVEN_LUMBER_MILL, 18, 19);
    select_one(barracks);
    CHECK(G_BuildOrder(barracks, 1) && G_BuildOrder(barracks, 5) && G_BuildOrder(barracks, 1));
    int gold = level.player_resources[0][0];
    int left = barracks->production->time_left_ms;
    mouse(84, 191, SDL_BUTTON_LEFT, 1);
    CHECK(barracks->production->queue_count == 2 && P_ProductionItem(barracks->production, 1).actor_id == MT_FOOTMAN);
    CHECK(barracks->production->time_left_ms == left && level.player_resources[0][0] == gold + G_ModelProductByUIId(NULL, 5)->cost);
    /* a stale slot now refers to a different unit, so a duplicate is harmless */
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_CANCEL_PRODUCTION, .count = 1, .units = {barracks->id}, .product = 1, .target = 5});
    CHECK(barracks->production->queue_count == 2);
    mouse(496, 304, SDL_BUTTON_RIGHT, 1);
    barracks->production->time_left_ms = 1;
    CHECK(G_ProductionTicker(RTS_TICK_MS));
    mobj_t *recruit = (mobj_t *)thinkercap.prev;
    CHECK(recruit->type_id == MT_FOOTMAN && fixed2_equal(recruit->movement.goal, FIXED2_LIT(15.5, 9.5)));
    press(SDLK_z, KMOD_NONE);
    barracks->production->time_left_ms = 1;
    CHECK(G_ProductionTicker(RTS_TICK_MS) && !P_HasMoveOrder((mobj_t *)thinkercap.prev));
    return 0;
}

static int     rally_and_automation(void) {
    field();
    mobj_t *hall   = spawn(MT_TOWN_HALL,  7,  6);
    mobj_t *worker = spawn(MT_PEASANT,   10,  6);
    mobj_t *mine   = spawn(MT_GOLD_MINE, 14,  6);
    mobj_t *mage   = spawn(MT_MAGE,       8, 10);
    mine->owner                    = 15;
    mine->team                     = 8;
    mine->allegiance               = ALLEGIANCE_NEUTRAL;
    level.resource_vent_count      = 1;
    level.resource_vents[0]        = (resourcevent_t){.cell = {13, 5}, .attachment = FIXED2_LIT(14.5, 6.5), .footprint = {3, 3}, .amount = 5000, .rate = 100, .active = true, .source_id = mine->id};
    select_one(hall);
    press(SDLK_h, KMOD_NONE);
    mouse(464, 208, SDL_BUTTON_LEFT, 1);
    G_UnitProduced(worker, hall);
    CHECK(worker->harvest.phase == HARVEST_PHASE_TO_MINE);
    select_one(worker);
    SDL_SetModState(KMOD_CTRL);
    mouse(30, 400, SDL_BUTTON_LEFT, 1);
    CHECK(!hud->target && W2_AutoEnabled(worker, 0));
    hud->refresh(hud);
    CHECK(M_MenuHover(hud) && M_MenuHover(hud)->border);
    mouse(30, 400, SDL_BUTTON_LEFT, 1);
    CHECK(!W2_AutoEnabled(worker, 0));
    SDL_SetModState(KMOD_NONE);
    select_one(mage);
    press(SDLK_c, KMOD_NONE);
    SDL_SetModState(KMOD_CTRL);
    mouse(30, 355, SDL_BUTTON_LEFT, 1);
    SDL_SetModState(KMOD_NONE);
    CHECK(!hud->target && W2_AutoEnabled(mage, W2_SPELL_FIREBALL));
    mobj_t *enemy = spawn(MT_GRUNT, 17, 7);
    enemy->owner      = 1;
    enemy->team       = 1;
    enemy->allegiance = ALLEGIANCE_ENEMY;
    select_one(hall);
    press(SDLK_e, KMOD_NONE);
    mouse(560, 240, SDL_BUTTON_LEFT, 1);
    mobj_t *soldier = spawn(MT_FOOTMAN, 10, 9);
    G_UnitProduced(soldier, hall);
    CHECK(soldier->attack.target == enemy);
    return 0;
}

static int     explore(void) {
    field();
    mobj_t *scout = spawn(MT_ZEPPELIN, 8, 6);
    select_one(scout);
    press(SDLK_x, KMOD_NONE);
    CHECK(P_HasMoveOrder(scout) && W2_OrdersSize());
    fixed2_t first = scout->movement.goal;
    for (int i = 0; i < 2000 && fixed2_equal(scout->movement.goal, first); ++i) {
        P_Ticker();
    }
    CHECK(P_HasMoveOrder(scout) && !fixed2_equal(scout->movement.goal, first));
    press(SDLK_s, KMOD_NONE);
    P_Ticker();
    CHECK(!P_HasMoveOrder(scout) && !W2_OrdersSize());
    W2_SetLegacy(true);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_EXPLORE, .count = 1, .units = {scout->id}});
    CHECK(!P_HasMoveOrder(scout) && !W2_OrdersSize());
    W2_SetLegacy(false);
    return 0;
}

/* a checkpoint replaces every pointer. Recover an active scout and
 * a queued waypoint by their IDs and run both to the same checksum. */
static int     resume(void) {
    field();
    P_FreeLevel(&level);
    P_InitThinkers();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level) && G_LoadLevelData(g_game_default_root, &level));
    CHECK(P_LoadThings(NULL) == 64 && P_InitSight());
    mobj_t    *scout  = spawn(MT_FLYING_MACHINE, 10, 10);
    mobj_t    *archer = spawn(MT_ARCHER,         11, 10);
    mobj_t    *farm   = spawn(MT_FARM,           13, 10);
    uint32_t   bow    = archer->id;
    uint32_t   home   = farm->id;
    uint32_t   id     = scout->id;
    ticcmd_t   cmd    = {.order = TC_EXPLORE, .count = 1, .units = {id}};
    AiContext  ai     = {0};
    hudtext_t  log    = {0};
    size_t     length = 0;
    void      *backup = NULL;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    archer->owner = archer->team = consoleplayer;
    farm->owner   = farm->team   = consoleplayer;
    P_UpdateSight();
    P_MobjSetSelected(archer, true);
    CHECK(G_SelectedTiccmd(TC_ATTACK, &archer, 1, fixed3_xy(farm->core.position), home));
    P_MobjSetSelected(archer, false);
    CHECK(archer->attack.target == farm && archer->w2.march == W2_FORCE_ATTACK);
    G_RunTiccmd(0, &cmd);
    cmd.order    = TC_MOVE;
    cmd.position = fixed3_from_fixed2(FIXED2_LIT(14.5, 15.5), 0);
    cmd.queued   = true;
    G_RunTiccmd(0, &cmd);
    /* A box selection prefers the scout over the barracks. */
    mobj_t  *barracks = spawn(MT_HUMAN_BARRACKS, 20, 20);
    uint32_t producer = barracks->id;
    P_MobjSetSelected(barracks, true);
    P_MobjSetSelected(scout,    true);
    mobj_t *box[] = {barracks, scout};
    w2_filter_selection(box, 2, NULL);
    CHECK(P_MobjIsSelected(scout) && !P_MobjIsSelected(barracks));
    uint32_t start = G_Consistency();
    CHECK(W2_OrdersSize() && G_SaveGameBlob(&backup, &length, "Scout", &app, &ai, &log));
    for (int i = 0; i < 80; ++i) {
        P_Ticker();
    }
    uint32_t end = G_Consistency();
    W2_ClearOrders();
    CHECK(G_LoadGameBlob(backup, length, &app, &ai, &log));
    free(backup);
    CHECK(P_MobjById(id) && W2_OrdersSize() && G_Consistency() == start);
    CHECK(P_MobjById(bow) && P_MobjById(home) && P_MobjById(bow)->attack.target == P_MobjById(home) && P_MobjById(bow)->w2.march == W2_FORCE_ATTACK);
    CHECK(P_MobjIsSelected(P_MobjById(id)) && P_MobjById(producer) && !P_MobjIsSelected(P_MobjById(producer)));
    for (int i = 0; i < 80; ++i) {
        P_Ticker();
    }
    farm = P_MobjById(home);
    CHECK(G_Consistency() == end && farm && farm->hp < farm->max_hp);
    return 0;
}

int            main(void) {
    CHECK(SDL_Init(SDL_INIT_EVENTS) == 0);
    hud = G_InitHUD(&app, "data/WAR2");
    CHECK(hud);
    RTS_RUN(camera());
    RTS_RUN(selection());
    RTS_RUN(mixed_selection());
    RTS_RUN(model_selection());
    RTS_RUN(friendly_fire());
    RTS_RUN(queue());
    RTS_RUN(buildings());
    RTS_RUN(rally_and_automation());
    RTS_RUN(explore());
    RTS_RUN(resume());
    G_ShutdownHUD();
    P_FreeMobjList(&actors);
    P_FreeLevel(&level);
    SDL_Quit();
    puts("PASS: explicit friendly fire, Shift queues, worker sites, training slots, rally points, automatic actions, scouts, separate building and troop selections, groups, portraits and minimap");
    return 0;
}
