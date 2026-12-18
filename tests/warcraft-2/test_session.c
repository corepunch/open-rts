#include "t_local.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II session, line %d", __LINE__), #c)

/* the host's network snapshot replaces the world. The client's selection,
 * camera, unexplored terrain and pending orders are its own. */
static int full_resync(void) {
    CHECK(rts_test_net_port());
    char  *args[] = {"test", "--port", getenv("OPEN_RTS_NET_PORT"), "--net", "1", "127.0.0.1:5098", NULL};
    int    argc   = 6;
    CHECK(I_InitNetwork(&argc, args));
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = "EARS.PUD"};
    W2_Configure(&(w2_setup_t){.difficulty = 3});
    CHECK(model && rts_game_model_load(model, &config));
    D_CheckNetGame(G_Consistency());
    CHECK(W2_Difficulty() == 3 && netgame && consoleplayer == 0);
    uint32_t worker = 0, hall = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        if (unit->owner == 1 && unit->type_id == MT_PEON) {
            worker = unit->id;
        }
        if (unit->owner == 1 && unit->type_id == MT_GREAT_HALL) {
            hall = unit->id;
        }
    }
    CHECK(worker && hall);
    W2_UpdateBases();
    P_MobjById(hall)->hp = 0;
    W2_UpdateBases();
    leveltime += 30 * RTS_TICRATE + 1;
    W2_UpdateBases();
    CHECK(W2_Revealed(P_MobjById(worker)));
    P_UpdateSight();
    CHECK(!P_VisibleToPlayer(P_MobjById(worker)));
    P_MobjById(worker)->w2.buffs[W2_BUFF_INVISIBLE] = 10;
    CHECK(!W2_Revealed(P_MobjById(worker)));
    P_MobjById(worker)->w2.buffs[W2_BUFF_INVISIBLE] = 0;
    CHECK(P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14, 14), 0), MT_GREAT_HALL));
    ((mobj_t *)thinkercap.prev)->owner = 1;
    W2_UpdateBases();
    CHECK(!W2_Revealed(P_MobjById(worker)));
    const uint32_t seat = UINT32_C(0x40000000);
    mobj_t         own  = {.owner = 0, .team = 0, .allegiance = ALLEGIANCE_PLAYER};
    mobj_t        *peer = P_MobjById(worker);
    CHECK(W2_Hostile(&own, peer) && !P_IsAlly(&own, peer));
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_ALLY, .target = 1, .product = 3});
    CHECK(W2_Hostile(&own, peer) && P_IsAlly(&own, peer));
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_ALLY, .target = 1, .product = 2});
    CHECK(!W2_Hostile(&own, peer) && !P_IsAlly(&own, peer));
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_ALLY, .target = 1, .product = 1});
    CHECK(!W2_Hostile(&own, peer) && P_IsAlly(&own, peer));
    CHECK(level.player_colors[1] == 1);
    CHECK((G_AllianceMasks(&level)[0] & (seat >> 1)) && !(level.sight.allies[1] & seat));
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SHARE_SIGHT, .target = 1, .product = 1});
    CHECK((level.sight.allies[1] & seat) && !(G_AllianceMasks(&level)[1] & seat));
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SHARE_SIGHT, .target = 1, .product = 0});
    /* only the host has explored the mine at (42,39) */
    mobj_t *scout = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(43.5, 40.5), 0), MT_FLYING_MACHINE);
    CHECK(scout);
    scout->owner = scout->team = 0;
    P_UpdateSight();
    scout->core.position = fixed3_from_fixed2(FIXED2_LIT(14.5, 65.5), 0);
    P_UpdateSight();
    CHECK(W2_Explored(0, 43, 40) && !W2_Explored(1, 43, 40) && P_SightMemory(NULL));
    level.sight.cells[0] = SIGHT_EXPLORED | 0x8000;
    level.sight.cells[1] = 0x4000;
    app_t     app = {0};
    AiContext ai  = {0};
    hudtext_t hud = {0};
    size_t    len = 0;
    void     *buf = NULL;
    CHECK(G_ResyncSave(&buf, &len, &app, &ai, &hud));
    consoleplayer = 1;
    CHECK(P_InitSight());
    app.cam.x = 83;
    P_MobjSetSelected(P_MobjById(worker), true);
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {worker}, .position = fixed3_from_fixed2(FIXED2_LIT(28.5, 20.5), 0)}));
    CHECK(G_ResyncLoad(buf, len, &app, &ai, &hud));
    free(buf);
    CHECK(!(level.sight.cells[0] & SIGHT_EXPLORED) && (level.sight.cells[1] & SIGHT_EXPLORED));
    CHECK(W2_Explored(1, 1, 0) && !W2_Explored(1, 0, 0) && W2_Explored(0, 0, 0));
    CHECK(level.player_colors[1] == 1);
    CHECK(app.cam.x == 83 && P_MobjIsSelected(P_MobjById(worker)));
    const sightmemory_t *images = NULL;
    int                  count  = P_SightMemory(&images);
    for (int i = 0; i < count; ++i) {
        CHECK(images[i].type_id != MT_GOLD_MINE || fixed_floor_int(images[i].core.position.x) != 43);
    }
    ticcmd_t cmd;
    G_BuildTiccmd(&cmd);
    CHECK(cmd.order == TC_MOVE && cmd.units[0] == worker);
    G_BuildTiccmd(&cmd);
    CHECK(cmd.order == TC_NONE);
    /* one command predates the new base, two have already left this
     * client and one has not yet been sent. Preserve each pending order once. */
    int base = maketic + 1;
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_STAND_GROUND}));
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {worker}}));
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_ATTACK, .count = 1, .units = {worker}, .queued = true}));
    D_ExchangeInputs(3);
    CHECK(maketic == base + 2);
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_STOP}));
    W2_PreserveInputs(base);
    D_ClearHistory(base);
    G_BuildTiccmd(&cmd);
    CHECK(cmd.order == TC_MOVE && cmd.units[0] == worker);
    G_BuildTiccmd(&cmd);
    CHECK(cmd.order == TC_ATTACK && cmd.queued);
    G_BuildTiccmd(&cmd);
    CHECK(cmd.order == TC_STOP);
    G_BuildTiccmd(&cmd);
    CHECK(cmd.order == TC_NONE);
    D_QuitNetGame();
    rts_game_model_destroy(model);
    return 0;
}

static int setup(void) {
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = "ARENA.PUD"};
    W2_Configure(&(w2_setup_t){.race = 2, .stock = 3, .start = 1, .opponents = 1, .strategy = 3, .difficulty = 4, .terrain = 2, .shuffle = 2});
    CHECK(model && rts_game_model_load(model, &config));
    w2_pud_t *pud = level.native_data;
    CHECK(pud->sides[consoleplayer] == 1 && pud->era == 1 && W2_Difficulty() == 4);
    CHECK(level.player_resources[consoleplayer][0] == 10000);
    int own = 0, other = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        if (unit->owner == consoleplayer) {
            CHECK(unit->type_id == MT_PEON);
            ++own;
        } else if (unit->owner < 8) {
            CHECK(pud->ai[unit->owner] == W2_AI_AIR);
            ++other;
        }
    }
    CHECK(own == 1 && other == 1);
    int        player = consoleplayer;
    uint32_t   hash   = G_Consistency();
    app_t      app    = {0};
    AiContext  ai     = {0};
    hudtext_t  hud    = {0};
    saveinfo_t info   = {0};
    char       path[] = "/tmp/w2-custom-XXXXXX";
    int        fd     = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    CHECK(G_SaveGame(path, "New game", &app, &ai, &hud));
    W2_SeedCombat(321);
    CHECK(W2_PrepareSave(path, &info));
    CHECK(rts_game_model_load(model, &config));
    CHECK(G_LoadGame(path, &app, &ai, &hud));
    CHECK(consoleplayer == player && ((w2_pud_t *)level.native_data)->era == 1 && G_Consistency() == hash);
    CHECK(!unlink(path));

    /* G_LoadGame replaces actors outside the model API. Start the recording
     * from a fresh model so it owns the current actor list and AI context. */
    W2_Configure(&level.w2_match.setup);
    CHECK(rts_game_model_load(model, &config) && G_Consistency() == hash);
    /* the replay itself carries the non-default launch choices */
    char       recording[] = "/tmp/w2-replay-XXXXXX";
    demofile_t demo        = {0};
    uint32_t   signature   = 0;
    fd = mkstemp(recording);
    CHECK(fd >= 0);
    close(fd);
    CHECK(G_NetSignature(level.map_path, &signature));
    CHECK(G_BeginRecording(&demo, recording, "ARENA.PUD", false, 0, signature));
    CHECK(G_WriteDemoNote(&demo, 0, 'N', "view 10.5 10.5"));
    for (int i = 0; i < 50; ++i) {
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    }
    CHECK(G_EndRecording(&demo, 50));
    W2_SeedCombat(123);
    CHECK(G_OpenDemo(&demo, recording) && W2_Playback() && !W2_Legacy());
    CHECK(rts_game_model_load(model, &config) && consoleplayer == player && W2_Difficulty() == 4);
    CHECK(G_NetSignature(level.map_path, &signature) && signature == demo.signature);
    for (int i = 0; i < 50; ++i) {
        CHECK(G_ReadDemoTic(&demo, i, NULL, NULL));
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    }
    CHECK(!G_ReadDemoTic(&demo, 50, NULL, NULL) && demo.finished && !demo.failed);
    G_CloseDemo(&demo);
    CHECK(!W2_Playback());
    /* a future recording must not silently open in either known mode */
    FILE *file = fopen(recording, "r+b");
    CHECK(file && fseek(file, (long)strlen("ORTSDEMO"), SEEK_SET) == 0 && fputc('3', file) != EOF && !fclose(file));
    CHECK(!G_OpenDemo(&demo, recording) && !W2_Playback() && !W2_Legacy());
    CHECK(!unlink(recording));
    rts_game_model_destroy(model);
    return 0;
}

int        main(void) {
    CHECK(!SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS));
    RTS_RUN(full_resync());
    RTS_RUN(setup());
    SDL_Quit();
    puts("PASS: resync keeps personal vision and input, diplomacy, base revelation and skirmish settings");
    return 0;
}
