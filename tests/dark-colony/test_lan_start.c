/* A LAN / custom match must hand every human slot the same start the retail
 * game does: its chosen race, 1500 credits, a base of that race, and a working
 * Exploiter / Brozaar purchase (reserve with the product button, start with
 * Build). Everything here goes through the same command path a network
 * game uses: ticcmds queued by the HUD and executed with G_RunTiccmd. */
#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "t_local.h"
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(cond, msg) do { if (!(cond)) return rts_fail("lan_start", msg); } while (0)
#define TICKS_PER_SECOND 30
#define BUILD_BUTTON 19
enum { UI_EXPLOITER = 87, UI_BROZAAR = 46, START_CREDITS = 1500 };

static const char *MAPS[] = {"SCENARIO/MPLAYER/D2PLAY01.MAP", "SCENARIO/MPLAYER/J4PLAY01.MAP"};

static RtsGameModel *start_lan(const char *map, const int races[2], int humans) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = map};
    dc_skirmish_t setup = {.quantity = 4, .flow = 4, .erupting = 1};
    for (int i = 0; i < 8; ++i)
        setup.players[i] = (dc_skirmish_player_t){.type = i < humans ? DC_PLAYER_HUMAN : DC_PLAYER_NONE,
                                                  .race = i < 2 ? races[i] : 0, .color = i, .team = i};
    DC_RequestSkirmish(map, &setup);
    if (!model || !rts_game_model_load(model, &config)) return NULL;
    return model;
}

static int count_owned(int owner, int type) {
    int n = 0;
    mobjlist_t l = P_ListMobjs();
    for (int i = 0; i < l.count; ++i)
        n += l.items[i]->owner == owner && !l.items[i]->remove && l.items[i]->hp > 0 &&
             (type < 0 || l.items[i]->type_id == type);
    P_FreeMobjList(&l);
    return n;
}

static int count_harvesters(int owner) {
    int n = 0;
    mobjlist_t l = P_ListMobjs();
    for (int i = 0; i < l.count; ++i)
        n += l.items[i]->owner == owner && !l.items[i]->remove && l.items[i]->hp > 0 &&
             (l.items[i]->traits & MF_HARVESTER);
    P_FreeMobjList(&l);
    return n;
}

/* Race-specific base structures: human pods or alien hives. */
static int count_race_buildings(int owner, int race) {
    int n = 0;
    mobjlist_t l = P_ListMobjs();
    for (int i = 0; i < l.count; ++i) {
        const mobj_t *m = l.items[i];
        int t = m->type_id;
        if (m->owner != owner || m->remove || m->hp <= 0) continue;
        n += race ? (t >= MT_ALIEN_MINDHIVE && t <= MT_ALIEN_RSCHIVE) : (t >= MT_EXCOPOD && t <= MT_RSCHPOD);
    }
    P_FreeMobjList(&l);
    return n;
}

static bool tick_seconds(RtsGameModel *model, int seconds) {
    for (int t = 0; t < seconds * TICKS_PER_SECOND; ++t) if (!rts_tick(model, NULL)) return false;
    return true;
}

/* The executable's tic body (driver/d_main.c), including the custom UI's
 * production update, which differs from the model's G_ProductionTicker. */
static void driver_tic(menu_t *ui, AiContext *ai) {
    P_Ticker();
    mobjlist_t objects = P_ListMobjs();
    int count = objects.count;
    P_AiTick(ai, &level, objects.items, count, gameinfo, (int)(RTS_TICK_MS * 1000));
    G_UpdateProduction(&level, objects.items, &count, RTS_TICK_MS);
    P_FreeMobjList(&objects);
}

static void driver_seconds(menu_t *ui, AiContext *ai, int seconds) {
    for (int t = 0; t < seconds * TICKS_PER_SECOND; ++t) driver_tic(ui, ai);
}

/* Executes everything the local HUD queued, as the network tic loop would. */
static void pump(int player) {
    ticcmd_t cmd;
    for (G_BuildTiccmd(&cmd); cmd.order != TC_NONE; G_BuildTiccmd(&cmd)) G_RunTiccmd(player, &cmd);
}

static void click(menu_t *ui, app_t *app, int id, int button) {
    FILE *file = fopen("data/DCOLONY/INTRFACE/MAINE", "r");
    char line[512], kind[16];
    irect_t rect = {0};
    while (file && fgets(line, sizeof(line), file)) {
        int control, description;
        irect_t value;
        if (sscanf(line, "%15s %d %d %d %d %d %d", kind, &control, &description,
                   &value.x, &value.y, &value.w, &value.h) != 7 || control != id) continue;
        if (!strcmp(kind, "pushb") || !strcmp(kind, "checkb") || !strcmp(kind, "count")) { rect = value; break; }
    }
    if (file) fclose(file);
    assert(rect.w > 0 && rect.h > 0);
    SDL_Event event = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = button,
                                  .x = rect.x + rect.w / 2, .y = rect.y + rect.h / 2}};
    mobjlist_t objects = P_ListMobjs();
    assert(t_hud_event(ui, app, objects.items, objects.count, &event));
    P_FreeMobjList(&objects);
}

/* Both slots begin as their chosen race, funded with 1500, with a base. */
static int test_start(const char *map, const int races[2]) {
    RtsGameModel *model = start_lan(map, races, 2);
    REQUIRE(model, "LAN skirmish loads");
    for (int p = 0; p < 2; ++p) {
        REQUIRE(DC_PlayerRace(p) == races[p], "slot keeps the race chosen in the lobby");
        REQUIRE(level.player_resources[p][0] == START_CREDITS, "every human starts with 1500 credits");
        REQUIRE(count_owned(p, -1) > 0, "every human slot owns units");
        REQUIRE(count_owned(p, races[p] ? MT_ALIEN_MINDHIVE : MT_EXCOPOD) == 1,
                "the starting base is the race's exploiter pod / mindhive");
        REQUIRE(count_race_buildings(p, !races[p]) == 0, "no buildings of the other race");
    }
    rts_game_model_destroy(model);
    return 0;
}

/* Reserve, then Build: charged once, harvester appears, no leftovers. */
static int test_purchase_commands(const char *map, const int races[2], int player) {
    RtsGameModel *model = start_lan(map, races, 2);
    REQUIRE(model, "LAN skirmish loads");
    int ui = races[player] ? UI_BROZAAR : UI_EXPLOITER;
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    REQUIRE(product && product->cost > 0 && product->cost <= START_CREDITS, "harvester is affordable at start");
    int row = product->row_id, before = count_harvesters(player), other = count_harvesters(!player);
    netactive = true; consoleplayer = player;

    G_RunTiccmd(player, &(ticcmd_t){.order = TC_PURCHASE, .product = ui});
    REQUIRE(level.purchases[player][row].selected == 1, "product click reserves one");
    REQUIRE(level.player_resources[player][0] == START_CREDITS - product->cost, "reservation is charged");
    REQUIRE(count_harvesters(player) == before, "reserving alone builds nothing");
    REQUIRE(level.purchases[!player][row].selected == 0 &&
            level.player_resources[!player][0] == START_CREDITS, "other player is untouched");

    G_RunTiccmd(player, &(ticcmd_t){.order = TC_SUBMIT});
    REQUIRE(level.purchases[player][row].selected == 0, "Build consumes the reservation");
    REQUIRE(level.player_resources[player][0] == START_CREDITS - product->cost, "Build does not charge twice");
    int ready = G_ModelProductTrainingTimeMs(product) / 33, tic = 0;
    for (; tic < 5 * TICKS_PER_SECOND && count_harvesters(player) == before; ++tic)
        REQUIRE(rts_tick(model, NULL), "simulation runs");
    REQUIRE(count_harvesters(player) == before + 1, "the harvester appears");
    REQUIRE(tic >= ready - 2 && tic <= ready + TICKS_PER_SECOND,
            "the harvester leaves after its native release time, not a cost-based timer");
    REQUIRE(tick_seconds(model, 30), "simulation runs");
    REQUIRE(count_harvesters(!player) == other, "the other player gains no harvester");
    REQUIRE(level.purchases[player][row].queued == 0, "nothing stays queued");
    REQUIRE(level.player_resources[player][0] >= START_CREDITS - product->cost, "no extra charge");
    netactive = false; consoleplayer = 0;
    rts_game_model_destroy(model);
    return 0;
}

/* The real sidebar: product button, then Build, for either slot. */
static int test_purchase_hud(const char *map, const int races[2], int player) {
    RtsGameModel *model = start_lan(map, races, 2);
    REQUIRE(model, "LAN skirmish loads");
    app_t app = {.win = {640, 480}, .cell = {32, 32}, .running = true};
    netactive = true; consoleplayer = player;
    menu_t *ui = G_InitHUD(&app, "data/DCOLONY");
    REQUIRE(ui, "HUD loads");
    int id = races[player] ? UI_BROZAAR : UI_EXPLOITER;
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, id);
    int before = count_harvesters(player);
    G_ClearTiccmds();
    REQUIRE(tick_seconds(model, 2), "HUD settles");
    mobjlist_t objects = P_ListMobjs();
    mobj_t *base = NULL;
    for (int i = 0; i < objects.count; ++i) {
        mobj_t *m = objects.items[i];
        P_MobjSetSelected(m, false);
        if (m->owner == player && m->type_id == (races[player] ? MT_ALIEN_MINDHIVE : MT_EXCOPOD)) base = m;
    }
    REQUIRE(base, "the slot owns its base");
    P_MobjSetSelected(base, true);
    P_FreeMobjList(&objects);

    int funds = level.player_resources[player][0]; /* Includes exo income accrued while settling. */
    click(ui, &app, 0, SDL_BUTTON_LEFT); pump(player);
    click(ui, &app, id, SDL_BUTTON_LEFT);
    pump(player);
    REQUIRE(level.purchases[player][product->row_id].selected == 1, "clicking the product shows 1 on its badge");
    REQUIRE(level.player_resources[player][0] == funds - product->cost, "badge reserves the cost");
    click(ui, &app, BUILD_BUTTON, SDL_BUTTON_LEFT); pump(player);
    AiContext ai;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    int tic = 0;
    for (; tic < 5 * TICKS_PER_SECOND && count_harvesters(player) == before; ++tic) driver_tic(ui, &ai);
    REQUIRE(count_harvesters(player) == before + 1, "Build produces the harvester");
    REQUIRE(tic <= G_ModelProductTrainingTimeMs(product) / 33 + TICKS_PER_SECOND,
            "the harvester appears within a second of its release time after Build");
    driver_seconds(ui, &ai, 30);
    REQUIRE(level.player_resources[player][0] >= funds - product->cost, "charged once");
    netactive = false; consoleplayer = 0;
    rts_game_model_destroy(model);
    return 0;
}

static app_t     view;
static AiContext computer;
static hudtext_t messages;

static bool checkpoint(void **data, size_t *size) {
    return G_ResyncSave(data, size, &view, &computer, &messages);
}

static bool restore(const void *data, size_t size) {
    return G_ResyncLoad(data, size, &view, &computer, &messages);
}

static const netresync_t handlers = {checkpoint, restore};

static int  check_checkpoint_slots(void) {
    const uint16_t saved       = level.slot_end;
    const uint16_t invalid     = MAX_OBJECTS + 1;
    const size_t   shared_size = G_SaveExtraSize();
    REQUIRE(saved && !net_checkpoint, "live slot limit outside a rewind");
    net_checkpoint = true;
    const size_t size = G_SaveExtraSize();
    uint8_t     *data = malloc(size);
    REQUIRE(data && size == shared_size + sizeof(saved), "private slot limit follows the mission");
    G_SaveExtra(data);
    level.slot_end = 0;
    REQUIRE(!G_LoadExtra(data, shared_size) && !level.slot_end, "reject a truncated checkpoint");
    REQUIRE(G_LoadExtra(data, size) && level.slot_end == saved, "rewind restores the original slot limit");
    memcpy(data + shared_size, &invalid, sizeof(invalid));
    REQUIRE(!G_LoadExtra(data, size) && level.slot_end == saved, "reject a slot limit beyond the object table");
    net_checkpoint = false;
    memcpy(data + shared_size, &saved, sizeof(saved));
    REQUIRE(!G_LoadExtra(data, size), "peer snapshots cannot include a private slot limit");
    free(data);
    return 0;
}

static void receive(int tic) {
    ticcmd_t cmd = {0};
    if (tic == 9) {
        cmd = (ticcmd_t){.order = TC_PURCHASE, .product = UI_BROZAAR};
    } else if (tic == 10) {
        cmd = (ticcmd_t){.order = TC_SUBMIT};
    } else if (tic == 11) {
        cmd = (ticcmd_t){.order = TC_CHAT, .target = 3, .text = "received"};
    } else if (tic == 12) {
        cmd = (ticcmd_t){.order = TC_SHARE_SIGHT, .target = 0, .product = 1};
    }
    netbuffer->first          = tic;
    netbuffer->ack            = maketic;
    netbuffer->received       = 0;
    netbuffer->hash_tic       = UINT32_MAX;
    netbuffer->retransmitfrom = 1;
    netbuffer->starttic       = 0;
    netbuffer->cmds[0]        = cmd;
    D_ReceiveInputs(1, 1);
}

static int  simulate(void) {
    for (int n = D_PredictTics(&handlers); n > 0; --n) {
        REQUIRE(D_RunTiccmds(), "commands delivered");
        P_Ticker();
        mobjlist_t objects = P_ListMobjs();
        G_MissionTicker(&level, objects.items, &objects.count, &messages, RTS_TICK_MS);
        G_OutcomeTicker(objects.items, objects.count);
        P_AiTick(&computer, &level, objects.items, objects.count, gameinfo, RTS_TICK_MS);
        G_UpdateProduction(&level, objects.items, &objects.count, RTS_TICK_MS);
        P_FreeMobjList(&objects);
        ++gametic;
    }
    return 0;
}

/* repeat the same two-human, two-AI game with a reversed burst of duplicate
 * commands after the prediction window. The actual command decoder above
 * receives the same data the UDP socket supplies. */
static int  replay(int speed, bool delayed, uint32_t *hash) {
    char *args[] = {"test", "--port", getenv("OPEN_RTS_NET_PORT"), "--net", "1", "127.0.0.1:5098", NULL};
    int   argc   = 6;
    REQUIRE(I_InitNetwork(&argc, args), "two network nodes");
    D_SetGameSpeed(speed);
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/MPLAYER/D4PLAY01.MAP"};
    dc_skirmish_t       setup  = {.quantity = 4, .flow = 4, .erupting = 1, .renewable = 1, .artifacts = 1};
    for (int i = 0; i < 8; ++i) {
        setup.players[i] = (dc_skirmish_player_t){.type = i < 2 ? DC_PLAYER_HUMAN : i == 2 ? DC_PLAYER_AI : i == 3 ? DC_PLAYER_AI_PLUS : DC_PLAYER_NONE, .race = i & 1, .team = i, .color = i};
    }
    DC_RequestSkirmish(config.map_path, &setup);
    REQUIRE(model && rts_game_model_load(model, &config), "four occupied slots");
    P_AiInit(&computer);
    P_AiAttachGame(&computer, G_AiInterface());
    D_CheckNetGame(G_Consistency());
    D_SetNetResync(&handlers);
    netready = true;
    int limit = 2 * RTS_TICRATE * speed / 100;
    int end   = 8 + limit;
    for (int t = 0; t < 310; ++t) {
        D_ExchangeInputs(1);
        if (!delayed || t < 8 || t > end) {
            receive(t);
        }
        RTS_RUN(simulate());
        if (delayed && t == end) {
            REQUIRE(net_waiting && gametic == end && net_predicted == limit, "two-second prediction bound");
            for (int i = end; i >= 8; --i) {
                receive(i);
                receive(i);
            }
            RTS_RUN(simulate());
            REQUIRE(net_rollbacks == 1 && net_replayed == limit && !net_waiting, "one rewind for the burst");
        }
    }
    REQUIRE(gametic == 310 && D_Confirmed() && netresyncs == 0, "all commands confirmed");
    REQUIRE(count_harvesters(1) == 1 && chat_text.count == 1, "one purchase and one chat message");
    REQUIRE((level.alliance_offers[1][1] & 1) != 0, "late sight offer retained");
    REQUIRE(P_AiStats(&computer, 2)->purchases && P_AiStats(&computer, 3)->purchases, "both AI players buy independently");
    *hash = G_Consistency();
    RTS_RUN(check_checkpoint_slots());
    D_QuitNetGame();
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return rts_fail("lan_start", "SDL video init");
    static const int combos[4][2] = {{0, 1}, {1, 0}, {0, 0}, {1, 1}};
    for (unsigned m = 0; m < sizeof(MAPS) / sizeof(MAPS[0]); ++m)
        for (int c = 0; c < 4; ++c) {
            RTS_RUN(test_start(MAPS[m], combos[c]));
            for (int player = 0; player < 2; ++player) {
                RTS_RUN(test_purchase_commands(MAPS[m], combos[c], player));
                RTS_RUN(test_purchase_hud(MAPS[m], combos[c], player));
            }
        }
    REQUIRE(rts_test_net_port(), "available UDP port");
    static const int speeds[] = {50, 100, 200};
    for (unsigned i = 0; i < sizeof(speeds) / sizeof(*speeds); ++i) {
        uint32_t normal, late;
        RTS_RUN(replay(speeds[i], false, &normal));
        RTS_RUN(replay(speeds[i], true,  &late));
        REQUIRE(normal == late, "rollback preserves world, AI, purchase, trigger and lobby state");
        printf("PASS: %d%% delayed two-human two-AI session, hash %08x\n", speeds[i], late);
    }
    puts("PASS: LAN start gives each slot its race, 1500 credits and a base; Exploiter/Brozaar purchase works");
    return 0;
}
