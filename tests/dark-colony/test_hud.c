#include "engine.h"
#include "info.h"
#include "dc_local.h"
#include "t_local.h"
#include <assert.h>
#include <stdlib.h>

static mobj_t *find(int type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (!actor->remove && actor->owner == 0 && actor->type_id == type) return actor;
    }
    return NULL;
}

static void click(menu_t *ui, app_t *app, int id, int button) {
    FILE *file = fopen("data/DCOLONY/INTRFACE/MAINE", "r");
    assert(file);
    char line[512], kind[16];
    irect_t rect = {0};
    while (fgets(line, sizeof(line), file)) {
        int control, description;
        irect_t value;
        if (sscanf(line, "%15s %d %d %d %d %d %d", kind, &control, &description,
                   &value.x, &value.y, &value.w, &value.h) != 7 || control != id) continue;
        if (!strcmp(kind,"pushb") || !strcmp(kind,"checkb") || !strcmp(kind,"count")) {
            rect = value; break;
        }
    }
    fclose(file);
    assert(rect.w > 0 && rect.h > 0);
    if (rect.x >= 516) rect.x += app->win.w - 640;
    SDL_Event event = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = button,
                                  .x = rect.x + rect.w / 2, .y = rect.y + rect.h / 2}};
    mobjlist_t objects = P_ListMobjs();
    assert(t_hud_event(ui, app, objects.items, objects.count, &event));
    P_FreeMobjList(&objects);
}

/* MAINE text fields: the pointer's label is in_text 79 above Build, the strip
 * (in_text 148) carries only messages, the day count is centred in in_text
 * 234's three characters, and money is scount 75's right-aligned digit
 * pictures. All use their intens 31 remaps, which are cyan like retail's. */
static bool cyan(uint8_t index)                                                   {
    uint32_t c = vpalette[index];
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    return b > 120 && g > 120 && r < b - 60;
}

/* Cyan pixels in a 640x480 frame: count and horizontal extent. */
static int  cyan_in(const uint8_t *pixels, irect_t r, int *left, int *right)      {
    int n = 0;
    *left = r.x + r.w; *right = r.x - 1;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            if (!cyan(pixels[y * 640 + x])) continue;
            ++n;
            if (x < *left) *left = x;
            if (x > *right) *right = x;
        }
    return n;
}

static void check_digits(const spritesheet_t *sheet, int first)                   {
    assert(sheet && first >= 0 && first + 10 <= sheet->numimages);
    for (int digit = first; digit < first + 10; ++digit) {
        irect_t r   = sheet->cells[digit].rect;
        int     lit = 0;
        for (int i = 0; i < r.w * r.h; ++i) {
            int index = sheet->images[digit].indices[i];
            assert(index != 142 && index != 143);
            lit += index >= 138 && index <= 141;
        }
        assert(lit);
    }
}

static int  text_fields(const spritecache_t *sprites)                             {
    V_AllocScreen(640, 480);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 640, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    app_t app = {.win = {640, 480}, .cell = {32, 32}, .running = true};
    menu_t *ui = G_InitHUD(&app, "data/DCOLONY");
    if (!surface || !ui || !screens[0].pixels) return rts_fail("hud", "640x480 HUD loads");
    mobjlist_t objects = P_ListMobjs();
    for (int i = 0; i < objects.count; ++i) P_MobjSetSelected(objects.items[i], false);
    level.player_resources[0][0] = 1506;
    hudtext_t log = {0};
    const uint8_t *pixels = screens[0].pixels;
    int left, right;

    t_hud_draw(ui, &app, objects.items, objects.count, sprites, &log);
    const bitmapfont_t *digits = NULL;
    for (int i = 0; i < ui->numitems; ++i) {
        if (ui->items[i].id == DC_UI_EXPLOITER) {
            digits = ui->items[i].font;
        }
    }
    assert(digits);
    check_digits(&digits->sprite, digits->glyph_index['0']);
    // the large digits start at MAINBUT cell 104 in MAINE scount 75
    check_digits(R_CacheLookup(sprites->ui, "INTRFACE/MAINBUT.SPR"), 104);
    if (cyan_in(pixels, (irect_t){0, 456, 516, 24}, &left, &right))
        return rts_fail("hud", "the strip is empty without messages");
    int idle = cyan_in(pixels, (irect_t){516, 400, 124, 18}, &left, &right);

    /* Exploiter's count control is at (518,112,59,41). */
    SDL_Event hover = {.motion = {.type = SDL_MOUSEMOTION, .x = 547, .y = 132}};
    t_hud_event(ui, &app, objects.items, objects.count, &hover);
    HU_PushMessage(&log, "Reinforcements", 5000);
    t_hud_draw(ui, &app, objects.items, objects.count, sprites, &log);
    const char *screenshot = getenv("OPEN_RTS_HUD_TEXT_SCREENSHOT");
    if (screenshot) {
        V_ReadPixels(surface->pixels, surface->pitch);
        SDL_SaveBMP(surface, screenshot);
    }
    int label = cyan_in(pixels, (irect_t){516, 400, 124, 18}, &left, &right);
    if (label <= idle || left < 518 || left > 524)
        return rts_fail("hud", "the hovered product's name and cost start at x=520 above Build");
    int strip = cyan_in(pixels, (irect_t){0, 456, 516, 24}, &left, &right);
    if (!strip || left < 48 || left > 54)
        return rts_fail("hud", "the strip shows the message from x=50, not the hover label");
    /* "000" spans three 1-pixel-spaced glyphs centred in the 3-glyph field at 613. */
    int days = cyan_in(pixels, (irect_t){600, 430, 40, 12}, &left, &right);
    if (!days || abs((left + right) / 2 - 623) > 2)
        return rts_fail("hud", "the day count is centred in its three-character field");
    int money = cyan_in(pixels, (irect_t){524, 456, 72, 17}, &left, &right);
    if (!money || right < 590 || left < 596 - 4 * 12)
        return rts_fail("hud", "money is four right-aligned 12-pixel digits ending at x=596");
    // point at both deployed forms and an enemy base, then click an enemy soldier
    const int types[] = {MT_MOBILE_TOWER, MT_XENO_TOWER, MT_EXPLOITER, MT_SLUG, MT_ALIEN_MINDHIVE, MT_TROOPER};
    for (size_t i = 0; i < sizeof(types) / sizeof(*types); ++i) {
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14.5, 67.5), 0), types[i]);
        assert(unit);
        unit->hp = 321;
        if (unit->traits & MF_HARVESTER) {
            unit->native_type_id = types[i] == MT_SLUG ? DC_TYPE_BROZAAR_DEPLOYED : DC_TYPE_EXPLOITER_DEPLOYED;
            unit->harvest.phase  = HARVEST_PHASE_MINING;
            unit->harvest.target = 0;
            level.resource_vents[0].amount = 12345;
            P_SetMobjState(unit, unit->info->harvest.state_id);
        }
        if (i >= 4) {
            DC_AssignTeam(unit, 1);
        }
        if (level.sight.cells) {
            for (int j = 0; j < level.width * level.height; ++j) {
                level.sight.cells[j] = UINT32_MAX;
            }
        }
        app.cam = (fvec2_t){0};
        fvec2_t anchor;
        R_MapPositionToScreen(&app, &level, unit->core.position, &anchor.x, &anchor.y);
        app.cam   = fvec2_sub((fvec2_t){245, 225}, anchor);
        app.mouse = (ivec2_t){types[i] == MT_ALIEN_MINDHIVE ? 185 : 245, 212};
        if (types[i] == MT_TROOPER) {
            SDL_Event e = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT, .x = app.mouse.x, .y = app.mouse.y}};
            G_Responder(&app, &level, &unit, 1, NULL, sprites, gameinfo, &e);
            e.type = SDL_MOUSEBUTTONUP;
            G_Responder(&app, &level, &unit, 1, NULL, sprites, gameinfo, &e);
            app.mouse = (ivec2_t){0};
        }
        DC_PointAt(&app, &unit, 1, sprites);
        assert(DC_Highlighted(unit) && !P_MobjIsSelected(unit));
        t_hud_draw(ui, &app, &unit, 1, sprites, NULL);
        bool found = false;
        for (int j = 0; j < ui->numitems; ++j) {
            const char *text = ui->items[j].text;
            if (strstr(text, "321/") && (!(unit->traits & MF_HARVESTER) || strstr(text, "12345"))) {
                found = true;
            }
        }
        assert(found);
        P_RemoveMobj(unit);
    }
    P_FreeMobjList(&objects);
    G_ShutdownHUD();
    SDL_FreeSurface(surface);
    return 0;
}

/* block 2 pushes the scan countdown in reverse file order. The
 * twelve messages must keep independent expiry times and navigation. */
static void message_history(RtsGameModel *model)                                  {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/ALIEN/ALIEN09.MAP"};
    assert(rts_game_model_load(model, &config));
    hudtext_t messages = {0};
    mobj_t   *leader   = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){108, 13}), 0), MT_GRAY_COMMANDER);
    assert(leader);
    for (int i = 0; i < 2; ++i) {
        leader->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){108 + i, 13}), 0);
        mobjlist_t units = P_ListMobjs();
        G_MissionTicker(&level, units.items, &units.count, &messages, RTS_TICK_MS);
        P_FreeMobjList(&units);
    }
    static const int ids[] = {1, 13, 10, 11, 2, 12, 8, 3, 7, 9, 4, 5};
    dc_history_t    *log   = DC_History();
    uint32_t         hash  = G_Consistency();
    assert(log && log->count == sizeof(ids) / sizeof(*ids));
    for (int i = 0; i < log->count; ++i) {
        assert(log->cursor == i && log->items[i].id == ids[i]);
        int      palette = 0;
        uint32_t end     = log->start + 1000u * log->items[i].seconds;
        assert(!*DC_Message(log->start, 0, NULL));
        assert(*DC_Message(log->start + 200, -1, &palette));
        assert(palette == 31 * 8 + 2 && log->cursor == i);
        DC_Message(end, 0, NULL);
        assert(log->cursor == i);
        DC_Message(end + 1, 0, NULL);
    }
    assert(log->cursor == 11 && log->items[11].seconds == DC_READ);
    int palette = 0;
    assert(*DC_Message(log->start, -1, &palette) && log->cursor == 10 && palette == 10 * 8 + 2);
    assert(*DC_Message(log->start,  1, &palette) && log->cursor == 11);
    assert(!*DC_Message(log->start, 1, &palette) && log->cursor == 12);
    assert(G_Consistency() == hash);
}

int main(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/HUMAN/HUMAN02.MAP"};
    assert(model);
    message_history(model);
    assert(rts_game_model_load(model, &config));
    if (level.destroy_mission) level.destroy_mission(level.mission);
    level.mission = NULL; level.destroy_mission = NULL;
    assert(SDL_Init(SDL_INIT_VIDEO) == 0);
    app_t app = {.win = {640,480}, .cell = {32,32}, .running = true};
    assert(M_Init(&app, config.data_root));
    menu_t *ui = G_InitHUD(&app, "data/DCOLONY");
    assert(ui);
    mobj_t *barracks = find(MT_BRRKPOD), *center = find(MT_EXCOPOD);
    assert(barracks && center);
    // Cyrillic editions reuse the lowercase ASCII slots on the HUD sheet
    char probe[8], expected[40];
    G_EncodeText(probe, sizeof(probe), "a");
    bool russian = !strcmp(probe, "A");
    G_EncodeText(expected, sizeof(expected), russian ? "ИГРА СОХРАНЕНА" : "Game saved");
    assert(!strcmp(DC_Caption("Game saved", "ИГРА СОХРАНЕНА"), expected));
    G_EncodeText(expected, sizeof(expected), russian ? "ЭКЗО-ЦЕНТР" : "Exo-Ctr");
    P_MobjSetSelected(center, true);
    SDL_Event motion = {.motion = {.type = SDL_MOUSEMOTION, .x = 100, .y = 100}};
    t_hud_event(ui, &app, &center, 1, &motion);
    bool found = false;
    for (int i = 0; i < ui->numitems; ++i) {
        if (ui->items[i].visible && !strcmp(ui->items[i].text, expected)) {
            found = true;
        }
    }
    assert(found);
    P_MobjSetSelected(center, false);
    for (int t = 0; t < 300; ++t) P_Ticker();
    level.player_resources[0][0] = 100000;
    click(ui,&app,0,SDL_BUTTON_LEFT);
    click(ui,&app,81,SDL_BUTTON_LEFT);
    assert(level.player_resources[0][0] == 98000 && level.purchases[0][2].selected == 1);
    assert(!find(MT_SCNCPOD)); /* Product clicks reserve; Build starts construction. */
    click(ui,&app,81,SDL_BUTTON_LEFT);
    assert(level.player_resources[0][0] == 98000);
    click(ui,&app,81,SDL_BUTTON_RIGHT);
    assert(level.player_resources[0][0] == 100000 && !level.purchases[0][2].selected);
    click(ui,&app,81,SDL_BUTTON_LEFT);
    click(ui,&app,19,SDL_BUTTON_LEFT);
    assert(find(MT_SCNCPOD) && level.player_resources[0][0] == 98000);
    click(ui,&app,81,SDL_BUTTON_LEFT);
    assert(level.player_resources[0][0] == 98000); /* No duplicate construction. */
    click(ui,&app,89,SDL_BUTTON_LEFT);
    click(ui,&app,89,SDL_BUTTON_LEFT);
    assert(!barracks->production && level.purchases[0][9].selected == 2);
    assert(level.player_resources[0][0] == 97300);
    click(ui,&app,89,SDL_BUTTON_RIGHT);
    assert(level.player_resources[0][0] == 97650 && level.purchases[0][9].selected == 1);
    click(ui,&app,19,SDL_BUTTON_LEFT);
    assert(barracks->production && barracks->production->queue_count == 1);
    assert(!level.purchases[0][9].selected && level.player_resources[0][0] == 97650);
    for (int t = 0; t < 300; ++t) P_Ticker();
    click(ui,&app,1,SDL_BUTTON_LEFT);
    click(ui,&app,110,SDL_BUTTON_LEFT);
    assert(!level.upgrades[0][0].weapon && level.purchases[0][59].selected == 1);
    click(ui,&app,19,SDL_BUTTON_LEFT);
    assert(level.upgrades[0][0].weapon == 1 && !level.upgrades[0][1].weapon);
    int money = level.player_resources[0][0];
    click(ui,&app,110,SDL_BUTTON_LEFT);
    assert(level.player_resources[0][0] == money); /* Purchased tier stays hidden. */
    click(ui,&app,2,SDL_BUTTON_LEFT);
    click(ui,&app,62,SDL_BUTTON_LEFT);
    assert(menuactive && app.running);
    SDL_Event resume = {.key = {.type = SDL_KEYDOWN, .keysym = {.sym = SDLK_ESCAPE}}};
    assert(M_Responder(&app, &resume, true));
    assert(!menuactive && app.running);
    click(ui,&app,64,SDL_BUTTON_LEFT);
    assert(menuactive && app.running); /* Native LOPTE popup. */
    assert(M_Responder(&app, &resume, true));
    assert(!menuactive && app.running);
    click(ui,&app,196,SDL_BUTTON_LEFT);
    assert(paused);
    int stopped_at = leveltime;
    assert(rts_game_model_tick(model,RTS_TICK_MS) && leveltime == stopped_at);
    click(ui,&app,196,SDL_BUTTON_LEFT);
    assert(!paused);
    mobj_t *trooper = P_SpawnMobj(center->core.position,MT_TROOPER);
    assert(trooper);
    P_MobjSetSelected(trooper,true);
    click(ui,&app,0,SDL_BUTTON_LEFT);
    click(ui,&app,33,SDL_BUTTON_LEFT);
    assert(trooper->move_only);
    click(ui,&app,35,SDL_BUTTON_LEFT);
    assert(!trooper->move_only);
    G_SelectedTiccmd(TC_MOVE,&trooper,1,FIXED2_LIT(30.5, 30.5),0);
    click(ui,&app,150,SDL_BUTTON_LEFT);
    assert(!P_HasMoveOrder(trooper));
    click(ui,&app,36,SDL_BUTTON_LEFT);
    SDL_Event point = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT,.x = 100,.y = 100}};
    assert(t_hud_event(ui, &app, &trooper,1,&point));
    point.button.x = 150;
    assert(t_hud_event(ui, &app, &trooper,1,&point));
    assert(!trooper->waypoints.count && !P_HasMoveOrder(trooper));
    point.button.button = SDL_BUTTON_RIGHT;
    assert(t_hud_event(ui, &app, &trooper,1,&point));
    assert(trooper->waypoints.count == 2);
    click(ui,&app,150,SDL_BUTTON_LEFT);
    assert(!trooper->waypoints.count && !P_HasMoveOrder(trooper));
    // unmodified letters belong to the camera, including a hidden patrol button
    SDL_Event shortcut = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_w}};
    SDL_Event escape   = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_ESCAPE}};
    SDL_Event lost     = {.window = {.type = SDL_WINDOWEVENT, .event = SDL_WINDOWEVENT_FOCUS_LOST}};
    assert(!t_hud_event(ui, &app, &trooper, 1, &shortcut) && !ui->target);
    shortcut.key.keysym.mod = KMOD_LSHIFT;
    P_MobjSetSelected(trooper, false);
    t_hud_event(ui, &app, &trooper, 1, &shortcut);
    assert(!ui->target);
    P_MobjSetSelected(trooper, true);
    point.button.button = SDL_BUTTON_LEFT;
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && ui->target);
    assert(t_hud_event(ui, &app, &trooper, 1, &point));
    assert(t_hud_event(ui, &app, &trooper, 1, &escape) && !ui->target && !trooper->waypoints.count);
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && ui->target);
    t_hud_event(ui, &app, &trooper, 1, &lost);
    assert(!ui->target);
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && ui->target);
    P_MobjSetSelected(trooper, false);
    assert(!t_hud_event(ui, &app, &trooper, 1, &point) && !ui->target);
    P_MobjSetSelected(trooper, true);
    shortcut.key.keysym.sym = SDLK_m;
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && trooper->move_only);
    shortcut.key.keysym.sym = SDLK_a;
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && !trooper->move_only);
    shortcut.key.keysym.sym = SDLK_w;
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && ui->target);
    assert(t_hud_event(ui, &app, &trooper, 1, &point));
    assert(t_hud_event(ui, &app, &trooper, 1, &point) && !ui->target);
    assert(trooper->waypoints.count == 1 && trooper->waypoints.mode == WP_ONCE);
    shortcut.key.keysym.sym = SDLK_s;
    assert(t_hud_event(ui, &app, &trooper, 1, &shortcut) && !trooper->waypoints.count);
    /* Taller screens keep the sidebar column at the top-right corner and
     * cover the world under it; only the message strip follows the bottom. */
    G_ShutdownHUD();
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0,800,600,32,SDL_PIXELFORMAT_ARGB8888);
    assert(surface);
    V_AllocScreen(800, 600);
    assert(screens[0].pixels);
    app_t tall = {.win = {800,600}, .cell = {32,32}, .running = true};
    ui = G_InitHUD(&tall, "data/DCOLONY");
    assert(ui);
    /* The HUD draws over a level, whose tileset palette is the screen palette. */
    tileset_t tiles = {0};
    spritesheet_t fallback = {0};
    assert(W_LoadAssets(config.data_root, &level, g_game_default_sprite, &tiles, &fallback));
    I_SetPalette(tiles.palette);
    /* Fill with a marker index the HUD's chrome does not use, so an untouched
     * pixel is recognisable whatever colours the palette holds. */
    enum { MARKER = 255 };
    memset(screens[0].pixels, MARKER, 800 * 600);
    spritecache_t sprites = {0};
    assert(R_InitSprites(config.data_root, NULL, NULL, 0, &sprites));
    hudtext_t hud = {0};
    mobjlist_t objects = P_ListMobjs();
    t_hud_draw(ui, &tall, objects.items, objects.count, &sprites, &hud);
    const char *options_screenshot = getenv("OPEN_RTS_HUD_OPTIONS_SCREENSHOT");
    if (options_screenshot) {
        click(ui, &tall, 2, SDL_BUTTON_LEFT);
        t_hud_draw(ui, &tall, objects.items, objects.count, &sprites, &hud);
        V_ReadPixels(surface->pixels, surface->pitch);
        assert(!SDL_SaveBMP(surface, options_screenshot));
    }
    const char *allies_screenshot = getenv("OPEN_RTS_HUD_ALLIES_SCREENSHOT");
    if (allies_screenshot) {
        click(ui, &tall, 2, SDL_BUTTON_LEFT);
        click(ui, &tall, 151, SDL_BUTTON_LEFT);
        t_hud_draw(ui, &tall, objects.items, objects.count, &sprites, &hud);
        V_ReadPixels(surface->pixels, surface->pitch);
        assert(!SDL_SaveBMP(surface, allies_screenshot));
    }
    P_FreeMobjList(&objects);
    const uint8_t *pixels = screens[0].pixels;
    const char *screenshot = getenv("OPEN_RTS_HUD_SCREENSHOT");
    if (screenshot) {
        V_ReadPixels(surface->pixels, surface->pitch);
        assert(!SDL_SaveBMP(surface, screenshot));
    }
    uint8_t black = V_NearestIndex(0xff000000u);
    for (int y = 480; y < 600; ++y)
        for (int x = 676; x < 800; ++x) assert(pixels[y * 800 + x] == black);
    int box = 0, strip = 0, world = 0;
    for (int y = 456; y < 473; ++y)
        for (int x = 684; x < 756; ++x) box += pixels[y * 800 + x] != MARKER;
    for (int y = 575; y < 600; ++y)
        for (int x = 0; x < 516; ++x) strip += pixels[y * 800 + x] != MARKER;
    for (int y = 100; y < 575; ++y)
        for (int x = 0; x < 516; ++x) world += pixels[y * 800 + x] != MARKER;
    assert(box == 72 * 17 && strip > 516 * 20 && world == 0);
    G_ShutdownHUD();
    SDL_FreeSurface(surface);
    RTS_RUN(text_fields(&sprites));
    M_Shutdown();
    R_FreeSpriteCache(&sprites);
    R_FreeSprite(&fallback);
    R_FreeTileset(&tiles);
    V_FreeScreen();
    SDL_Quit();
    rts_game_model_destroy(model);
    puts("PASS: native HUD tabs, reserved purchases/refunds/Build, research, quit, Options popup, pause, orders and waypoints");
    return 0;
}
