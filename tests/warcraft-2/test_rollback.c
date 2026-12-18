#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II rollback at %d, line %d", gametic, __LINE__), #c)

static app_t     app;
static AiContext ai;
static hudtext_t messages;
static uint32_t  ship, passenger, caster, victim;

static mobj_t *spawn(int type, int owner, fixed2_t at) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), type);
    assert(unit);
    unit->owner      = owner;
    unit->team       = owner;
    unit->allegiance = owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER;
    unit->traits    |= MF_NOAUTOTARGET;
    return unit;
}

/* reserve a short beach on the fixture map. The effects and a casualty
 * change the thinker list while the local attack is being predicted. */
static void    landing(void) {
    for (int y = 10; y < 16; ++y) {
        for (int x = 4; x < 15; ++x) {
            int i = L_Index(&level, x, y);
            level.cell_terrain[i] = x < 10 ? 0 : x == 10 ? 3 : 1;
            level.cell_solid[i]   = 0;
            level.blocked[i]      = x >= 10;
        }
    }
    ship      = spawn(MT_ORC_TRANSPORT, 1, FIXED2_LIT(11, 13))->id;
    passenger = spawn(MT_GRUNT,         1, FIXED2_LIT(9.5, 12.5))->id;
    caster    = spawn(MT_DEATH_KNIGHT,  1, FIXED2_LIT(7.5, 12.5))->id;
    victim    = spawn(MT_FOOTMAN,       0, FIXED2_LIT(6.5, 14.5))->id;
    P_MobjById(caster)->w2.mana = 255;
    P_MobjById(victim)->hp      = 1;
    W2_ApplyUpgrade(1, W2_UPGRADE_HASTE);
    P_UpdateSight();
}

static bool    save(void **data, size_t *length) {
    return G_ResyncSave(data, length, &app, &ai, &messages);
}

static bool    load(const void *data, size_t length) {
    return G_ResyncLoad(data, length, &app, &ai, &messages);
}

static const netresync_t handlers = {save, load};

static mobj_t *owned(int player, int type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (!unit->remove && unit->owner == player && unit->type_id == type) {
            return unit;
        }
    }
    return NULL;
}

/* feed the wire decoder's output in a controlled order. The spell,
 * boarding, attack and production must all survive a replay. */
static void    deliver(int tic, uint32_t worker, uint32_t hall) {
    ticcmd_t cmd = {0};
    if (tic == 9) {
        cmd = (ticcmd_t){.order = TC_BUILD, .count = 1, .units = {hall}, .product = 4};
    }
    if (tic == 10) {
        cmd = (ticcmd_t){.order = TC_BOARD, .count = 1, .units = {passenger}, .target = ship};
    }
    if (tic == 11) {
        cmd = (ticcmd_t){.order = TC_SPELL, .count = 1, .units = {caster}, .target = ship, .product = W2_SPELL_HASTE};
    }
    if (tic == 45) {
        cmd = (ticcmd_t){.order = TC_ATTACK, .count = 1, .units = {caster}, .target = victim};
    }
    if (tic == 15) {
        cmd = (ticcmd_t){.order = TC_MOVE, .count = 1, .units = {worker}, .position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){28,20}), 0)};
    }
    if (tic == 17) {
        cmd = (ticcmd_t){.order = TC_CHAT, .target = 3, .text = "once"};
    }
    netbuffer->first          = tic;
    netbuffer->ack            = maketic;
    netbuffer->received       = 0;
    netbuffer->hash_tic       = UINT32_MAX;
    netbuffer->retransmitfrom = 1;
    netbuffer->starttic       = 0;
    netbuffer->cmds[0]        = cmd;
    if (tic == 256) {
        /* send the tail twice before the rest of a group order. Removed
         * actors have no effect, the worker in the last part must stop. */
        netbuffer->retransmitfrom = 2;
        netbuffer->starttic       = 1;
        netbuffer->cmds[0]        = (ticcmd_t){.order = TC_STAND_GROUND, .count = 1, .units = {worker}};
        D_ReceiveInputs(1, 1);
        D_ReceiveInputs(1, 1);
        netbuffer->starttic = 0;
        netbuffer->cmds[0]  = (ticcmd_t){.order = TC_STAND_GROUND, .count = 224};
    }
    D_ReceiveInputs(1, 1);
}

static int     simulate(void) {
    int count = D_PredictTics(&handlers);
    while (count-- > 0) {
        CHECK(D_RunTiccmds());
        P_Ticker();
        mobjlist_t list = P_ListMobjs();
        G_MissionTicker(&level, list.items, &list.count, &messages, RTS_TICK_MS);
        G_OutcomeTicker(list.items, list.count);
        P_AiTick(&ai, &level, list.items, list.count, gameinfo, RTS_TICK_MS);
        G_UpdateProduction(&level, list.items, &list.count, RTS_TICK_MS);
        P_FreeMobjList(&list);
        ++gametic;
    }
    return 0;
}

static int     run(int speed, bool delayed, uint32_t *hash) {
    char *args[] = {"test", "--port", getenv("OPEN_RTS_NET_PORT"), "--net", "1", "127.0.0.1:5098", NULL};
    int   argc   = 6;
    CHECK(I_InitNetwork(&argc, args));
    D_SetGameSpeed(speed);
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = "EARS.PUD"};
    CHECK(model && rts_game_model_load(model, &config));
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    landing();
    D_CheckNetGame(G_Consistency());
    D_SetNetResync(&handlers);
    netready = true;
    CHECK(owned(0, MT_PEASANT) && owned(1, MT_PEON) && owned(1, MT_GREAT_HALL));
    uint32_t peon    = owned(1, MT_PEON)->id;
    uint32_t hall    = owned(1, MT_GREAT_HALL)->id;
    uint32_t peasant = owned(0, MT_PEASANT)->id;
    int      limit   = 2 * RTS_TICRATE * speed / 100;
    int      end     = 8 + limit;
    int      gold    = level.player_resources[1][0];
    int      cost    = G_ModelProductByUIId(NULL, 4)->cost;
    for (int t = 0; t < 340; ++t) {
        if (t == 12) {
            P_MobjSetSelected(P_MobjById(peasant), true);
            app.cam.x = 37;
            CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {peasant}, .position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){70,20}), 0)}));
        }
        D_ExchangeInputs(1);
        if (!delayed || t < 8 || (t > end && t != 255 && t != 256)) {
            deliver(t, peon, hall);
        }
        if (delayed && t == 259) {
            /* a lone missing empty command does not need a rollback */
            deliver(255, peon, hall);
        }
        if (delayed && t == 261) {
            CHECK(net_rollbacks == 1 && nettics[1] == 256);
            deliver(256, peon, hall);
        }
        RTS_RUN(simulate());
        if (t == 261) {
            CHECK(P_MobjById(peon)->w2.stand_ground && net_rollbacks == (delayed ? 2 : 0));
        }
        if (delayed && t == end) {
            CHECK(net_waiting && gametic == end && net_predicted == limit);
            CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_CHAT, .target = 3, .text = "queued during outage"}));
            for (int i = end; i >= 8; --i) {
                deliver(i, peon, hall);
                deliver(i, peon, hall);
            }
            RTS_RUN(simulate());
            CHECK(net_rollbacks == 1 && net_replayed == limit && !net_waiting);
            CHECK(app.cam.x == 37 && P_MobjIsSelected(P_MobjById(peasant)));
        } else if (!delayed && t == end) {
            CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_CHAT, .target = 3, .text = "queued during outage"}));
        }
    }
    CHECK(gametic == 340 && !netresyncs && D_Confirmed() && chat_text.count == 2);
    CHECK(W2_Tally(1)->units == 1 && level.player_resources[1][0] == gold - cost);
    CHECK(P_MobjById(passenger)->transport.boarded && P_MobjById(passenger)->transport.carrier == ship);
    CHECK(P_MobjById(ship)->w2.buffs[W2_BUFF_HASTE] > 0);
    CHECK(!P_MobjById(victim) || P_MobjById(victim)->hp <= 0);
    *hash = G_Consistency();
    /* a genuine disagreement must still be detected after the ring wraps */
    D_ExchangeInputs(1);
    netbuffer->first          = gametic;
    netbuffer->ack            = maketic;
    netbuffer->hash_tic       = gametic;
    netbuffer->retransmitfrom = 1;
    netbuffer->starttic       = 0;
    netbuffer->cmds[0]        = (ticcmd_t){.consistancy = *hash ^ 1};
    D_ReceiveInputs(1, 1);
    RTS_RUN(simulate());
    CHECK(D_Desync() && netdesync.tic == 340 && netdesync.player == 1);
    D_QuitNetGame();
    rts_game_model_destroy(model);
    return 0;
}

int            main(void) {
    CHECK(rts_test_net_port() && !SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS));
    for (int speed = 100; speed <= 200; speed += 100) {
        uint32_t clean = 0, corrected = 0;
        RTS_RUN(run(speed, false, &clean));
        RTS_RUN(run(speed, true, &corrected));
        CHECK(clean == corrected);
        printf("PASS: %d%% two-second replay after a reversed duplicate burst, hash %08x\n", speed, clean);
    }
    SDL_Quit();
    return 0;
}
