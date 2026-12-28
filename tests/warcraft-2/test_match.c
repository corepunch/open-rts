#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

#include <sys/wait.h>

#define CHECK(c) RTS_CHECK(c, "Warcraft II network production", #c)

/* run two independent worlds through the same UDP session and tic commands as play */
static bool    advance(RtsGameModel *model, uint32_t *digest, uint64_t deadline) {
    int before = gametic;
    while (gametic == before) {
        if (SDL_GetTicks64() >= deadline || !rts_game_model_tick(model, RTS_TICK_MS) || neterror[0] || netresyncs) {
            return false;
        }
        if (gametic == before) {
            SDL_Delay(1);
        }
    }
    *digest = G_HashValue(*digest, G_Consistency());
    return true;
}

static mobj_t *owned(int player, int type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && !unit->remove && unit->hp > 0 && unit->owner == player && unit->type_id == type && !W2_UnderConstruction(unit)) {
            return unit;
        }
    }
    return NULL;
}

/* a real one-worker opening, including two rejected orders before the farm */
static int     opening(RtsGameModel *model, int player, uint32_t *digest) {
    mobj_t *builder = owned(player, MT_PEASANT + player);
    CHECK(builder && w2_food(player).used == 1 && !w2_food(player).supply);
    int      types[]  = {MT_TOWN_HALL + player, MT_HUMAN_BARRACKS + player, MT_FARM + player};
    int      stock[3] = {0};
    uint64_t deadline = SDL_GetTicks64() + 210000;
    memcpy(stock, level.player_resources[player], sizeof(stock));
    for (int step = 0; step < 3; ++step) {
        int     type = types[step];
        ivec2_t site = {0};
        CHECK(W2_FindBuildSite(player, type, &site) && G_ConstructOrder(builder, type, site));
        for (int r = 0; r < 3; ++r) {
            stock[r] -= mobjinfo[type].w2.costs.resources[r];
        }
        mobj_t *producer = NULL;
        while (!(producer = owned(player, type))) {
            CHECK(advance(model, digest, deadline));
        }
        CHECK(producer && !memcmp(stock, level.player_resources[player], sizeof(stock)));
        if (step < 2) {
            CHECK(w2_food(player).supply == 1);
            CHECK(G_BuildOrder(producer, (step ? 1 : 3) + player));
        }
    }
    mobj_t *barracks = owned(player, MT_HUMAN_BARRACKS + player);
    mobj_t *hall     = owned(player, MT_TOWN_HALL + player);
    CHECK(hall && barracks && !barracks->production && !hall->production && !W2_Tally(player)->units);
    CHECK(G_BuildOrder(barracks, 1 + player));
    return 0;
}

static int     finish(RtsGameModel *model, int player, int read_fd, int write_fd, const char *map, const char *action, uint32_t digest) {
    uint32_t remote = 0;
    CHECK(write(write_fd, &digest, sizeof(digest)) == sizeof(digest));
    CHECK(read(read_fd, &remote, sizeof(remote)) == sizeof(remote) && digest == remote);
    if (!player) {
        printf("PASS: %s, %s over UDP, %d tics, digest %08x\n", map, action, gametic, digest);
    }
    D_QuitNetGame();
    rts_game_model_destroy(model);
    I_ShutdownNetwork();
    SDL_Quit();
    return 0;
}

/* spend five training fees with only four free places. Each peer builds
 * a real farm only after both halls report a paid order at full progress. */
static int     wait_for_supply(RtsGameModel *model, int player, uint32_t *digest) {
    mobj_t  *hall     = owned(player, MT_TOWN_HALL + player);
    mobj_t  *builder  = owned(player, MT_PEASANT   + player);
    uint64_t deadline = SDL_GetTicks64() + 100000;
    CHECK(hall && builder);
    D_CheckNetGame(G_Consistency());
    for (int i = 0; i < 5; ++i) {
        CHECK(G_BuildOrder(hall, 3 + player));
        CHECK(advance(model, digest, deadline));
    }
    while (gametic < 1380) {
        CHECK(advance(model, digest, deadline));
    }
    for (int p = 0; p < 2; ++p) {
        mobj_t *town = owned(p, MT_TOWN_HALL + p);
        CHECK(town && town->production && town->production->queue_count == 1 && !town->production->time_left_ms && !town->production->blocked);
        CHECK(w2_order_progress(town->production) == 255 && w2_production_limit(p, MT_PEASANT + p) == W2_NO_FOOD);
        CHECK(w2_food(p).used == 5 && w2_food(p).queued == 1 && W2_Tally(p)->units == 4);
        CHECK(level.player_resources[p][0] == 5000 - 5 * mobjinfo[MT_PEASANT + p].w2.costs.resources[0]);
    }
    /* EARS has narrow peninsulas. A player can use the strip beside the
     * hall even when the AI would leave the entire mine approach free. */
    const ivec2_t sites[] = {{72, 15}, {30, 14}};
    CHECK(W2_CanPlace(MT_FARM + player, sites[player], builder));
    CHECK(G_ConstructOrder(builder, MT_FARM + player, sites[player]));
    while (gametic < 3600) {
        CHECK(advance(model, digest, deadline));
    }
    for (int p = 0; p < 2; ++p) {
        mobj_t *town = owned(p, MT_TOWN_HALL + p);
        CHECK(town && !town->production && w2_food(p).supply == 9 && w2_food(p).used == 6 && W2_Tally(p)->units == 5);
        CHECK(level.player_resources[p][0] == 5000 - 5 * mobjinfo[MT_PEASANT + p].w2.costs.resources[0] - mobjinfo[MT_FARM + p].w2.costs.resources[0]);
    }
    return 0;
}

/* the original workers can hit their own farms. The second player must
 * receive the same forced attack order after granting shared vision */
static int     allies(RtsGameModel *model, int player, uint32_t *digest) {
    uint64_t deadline = SDL_GetTicks64() + 30000;
    mobj_t  *worker   = owned(player,  MT_PEASANT + player);
    mobj_t  *farm     = owned(player,  MT_FARM    + player);
    mobj_t  *other    = owned(!player, MT_PEASANT + !player);
    CHECK(worker && farm && other);
    D_CheckNetGame(G_Consistency());
    P_MobjSetSelected(worker, true);
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_ALLY,        .target = !player, .product = 1}));
    CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_SHARE_SIGHT, .target = !player, .product = 1}));
    CHECK(G_SelectedTiccmd(TC_ATTACK, &worker, 1, fixed3_xy(farm->core.position), farm->id));
    while (gametic < 180) {
        CHECK(advance(model, digest, deadline));
    }
    for (int p = 0; p < 2; ++p) {
        mobj_t *building = owned(p, MT_FARM    + p);
        mobj_t *attacker = owned(p, MT_PEASANT + p);
        CHECK(building && building->hp < building->max_hp && attacker && attacker->attack.target == building);
    }
    CHECK(P_IsAlly(worker, other) && P_VisibleTo(worker, other));
    CHECK(G_SelectedTiccmd(TC_ATTACK, &worker, 1, fixed3_xy(other->core.position), other->id));
    while (gametic < 215) {
        CHECK(advance(model, digest, deadline));
    }
    CHECK(worker->attack.target == other && other->attack.target == worker);
    CHECK(worker->w2.march == W2_FORCE_ATTACK && other->w2.march == W2_FORCE_ATTACK);
    return 0;
}

static int     peer(int player, int read_fd, int write_fd, const char *mode) {
    bool        full      = !strcmp(mode, "--full");
    bool        start     = !strcmp(mode, "--opening");
    bool        computers = !strcmp(mode, "--computers");
    bool        supply    = !strcmp(mode, "--supply");
    const char *selected  = computers ? "ARENA.PUD" : start ? "HOURGLAS.PUD" : "EARS.PUD";
    char        address[64];
    char        map[512];
    snprintf(map, sizeof(map), "%s", selected);
    snprintf(address, sizeof(address), "127.0.0.1:%s", getenv("OPEN_RTS_NET_PORT"));
    char *host[]  = {"test", "--host", "--port", getenv("OPEN_RTS_NET_PORT"), NULL};
    char *guest[] = {"test", "--join", address, NULL};
    int   argc    = player ? 3 : 4;
    if (player) {
        map[0] = 0;
    }
    CHECK(!SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS));
    D_SetGameSpeed(200);
    CHECK(I_InitNetwork(&argc, player ? guest : host));
    CHECK(I_StartNetGame("warcraft-2", map, sizeof(map)));
    consoleplayer = doomcom->consoleplayer;
    CHECK(consoleplayer == player && !strcmp(map, selected));
    if (start || computers || supply) {
        W2_SetStartResources(2);
    }

    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = map};
    CHECK(model && rts_game_model_load(model, &config));
    uint32_t digest = 0;
    if (!strcmp(mode, "--allies")) {
        RTS_RUN(allies(model, player, &digest));
        return finish(model, player, read_fd, write_fd, map, "explicit attacks on own farms and allied workers", digest);
    }
    if (supply) {
        RTS_RUN(wait_for_supply(model, player, &digest));
        return finish(model, player, read_fd, write_fd, map, "two queues at the food limit, farm construction and automatic release", digest);
    }
    if (computers) {
        const w2_mission_t *mission = level.mission;
        CHECK(mission && mission->scripts.signature);
        D_CheckNetGame(G_Consistency());
        uint64_t deadline = SDL_GetTicks64() + 90000;
        while (gametic < 2400) {
            CHECK(advance(model, &digest, deadline));
        }
        for (int p = 0; p < 4; ++p) {
            const AiStats *stats = P_AiStats(rts_game_model_ai(model), p);
            CHECK((mission->scripts.player[p].pc != 0) == (p >= 2));
            CHECK((stats->purchases > 0) == (p >= 2));
        }
        if (player) {
            CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_SUBMIT, .product = W2_SUBMIT_SURRENDER}));
        }
        while (gametic < 2460) {
            CHECK(advance(model, &digest, deadline) && !level.outcome);
        }
        CHECK(mission->waiting_for_result == (player != 0));
        if (!player) {
            CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_SUBMIT, .product = W2_SUBMIT_SURRENDER}));
        }
        while (!level.outcome && gametic < 2520) {
            CHECK(advance(model, &digest, deadline));
        }
        CHECK(level.outcome == OUTCOME_DEFEAT);
        return finish(model, player, read_fd, write_fd, map, "two players, two CD programs and successive surrenders", digest);
    }
    mobj_t *hall[2]    = {0};
    mobj_t *worker[2]  = {0};
    int     balance[2] = {0};
    if (start) {
        D_CheckNetGame(G_Consistency());
        RTS_RUN(opening(model, player, &digest));
    }
    for (int p = 0; p < 2; ++p) {
        const StaticProductDefinition *product = G_ModelProductByUIId(model, 3 + p);
        if (start) {
            hall[p] = owned(p, MT_TOWN_HALL + p);
            CHECK(hall[p]);
            continue;
        }
        hall[p]    = G_FindProducer(p, product);
        balance[p] = level.player_resources[p][0] - product->cost;
        CHECK(hall[p] && hall[p]->type_id == MT_TOWN_HALL + p);
        CHECK(w2_food(p).used == 1 && w2_food(p).supply == 5);
        if (!full) {
            /* keep the default run within the quick suite's time budget */
            mobjinfo[MT_PEASANT + p].w2.costs.time = 1;
        }
    }
    if (!start) {
        D_CheckNetGame(G_Consistency());
    }
    CHECK(G_BuildOrder(hall[player], 3 + player));
    uint32_t first_id = level.next_mobj_id;
    uint64_t deadline = SDL_GetTicks64() + (start ? 130000 : 30000);
    int      end      = start ? 8400 : full ? 600 : 90;
    while (gametic < end) {
        CHECK(advance(model, &digest, deadline));
        for (int p = 0; p < 2; ++p) {
            if (worker[p] || !W2_Tally(p)->units) {
                continue;
            }
            if (start && !owned(p, MT_FARM + p)) {
                continue;
            }
            CHECK(!hall[p]->production && (start || level.player_resources[p][0] == balance[p]));
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && unit->id >= first_id && unit->type_id == MT_PEASANT + p && unit->owner == p) {
                    worker[p] = unit;
                }
            }
            CHECK(worker[p] && worker[p]->hp > 0 && worker[p]->team == p);
            if (p == player) {
                P_MobjSetSelected(worker[p], true);
                CHECK(G_SelectedTiccmd(TC_MOVE, &worker[p], 1, fixed2_cell_center(start ? (ivec2_t){43, p ? 56 : 25} : (ivec2_t){p ? 28 : 70, 20}), 0));
            }
        }
    }
    CHECK(gametic == end && worker[0] && worker[1]);
    for (int p = 0; p < 2; ++p) {
        CHECK(W2_Tally(p)->units == (start ? 2 : 1) && w2_food(p).used == (start ? 3 : 2) && !w2_food(p).queued);
        if (start) {
            CHECK(owned(p, MT_FOOTMAN + p) && W2_Tally(p)->buildings == 3);
        }
        CHECK(worker[p]->movement.order_arrived || P_HasMoveOrder(worker[p]));
    }
    if (start) {
        /* let both newly trained fighters escort their workers and then
         * start a two-unit patrol through the actual network command path */
        mobj_t *troops[] = {worker[player], owned(player, MT_FOOTMAN + player)};
        P_MobjSetSelected(troops[1], true);
        CHECK(G_SelectedTiccmd(TC_ORDER, &troops[1], 1, fixed3_xy(troops[0]->core.position), troops[0]->id));
        end += 45;
        while (gametic < end) {
            CHECK(advance(model, &digest, deadline));
        }
        for (int p = 0; p < 2; ++p) {
            mobj_t *fighter = owned(p, MT_FOOTMAN + p);
            CHECK(fighter && fighter->w2.march == W2_FOLLOW && fighter->target == worker[p]);
        }
        waypoints_t route = {.count = 1, .mode = WP_BACKTRACK, .points = {{40, player ? 52 : 29}}};
        P_MobjSetSelected(troops[0], true);
        CHECK(G_PathOrder(troops, 2, &route));
        end += 90;
        while (gametic < end) {
            CHECK(advance(model, &digest, deadline));
        }
        for (int p = 0; p < 2; ++p) {
            mobj_t *fighter = owned(p, MT_FOOTMAN + p);
            CHECK(fighter && !fighter->target && !fighter->w2.march && fighter->waypoints.count == 2 && worker[p]->waypoints.count == 2);
        }
    }
    if (player) {
        CHECK(G_QueueTiccmd(&(ticcmd_t){.order = TC_SUBMIT, .product = W2_SUBMIT_SURRENDER}));
    }
    while (!level.outcome && gametic < end + 60) {
        CHECK(advance(model, &digest, deadline));
    }
    CHECK(level.outcome == (player ? OUTCOME_DEFEAT : OUTCOME_VICTORY));
    return finish(model, player, read_fd, write_fd, map, start ? "construction, training, escort, patrol and surrender" : "training, movement and surrender", digest);
}

int            main(int argc, char **argv) {
    int up[2], down[2];
    CHECK(rts_test_net_port() && !pipe(up) && !pipe(down));
    const char *mode  = argc == 2 ? argv[1] : "";
    pid_t       child = fork();
    CHECK(child >= 0);
    if (!child) {
        close(up[0]);
        close(down[1]);
        _exit(peer(1, down[0], up[1], mode));
    }
    close(up[1]);
    close(down[0]);
    int result = peer(0, up[0], down[1], mode);
    int status = 0;
    close(down[1]);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
    return result;
}
