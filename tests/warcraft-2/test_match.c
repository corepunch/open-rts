#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

#include <sys/wait.h>

#define CHECK(c) RTS_CHECK(c, "Warcraft II network production", #c)

/* run two independent worlds through the same UDP session and tic commands as play */
static int peer(int player, int read_fd, int write_fd, bool full) {
    char address[64];
    char map[512] = "EARS.PUD";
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
    CHECK(consoleplayer == player && !strcmp(map, "EARS.PUD"));

    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = map};
    CHECK(model && rts_game_model_load(model, &config));
    mobj_t *hall[2]    = {0};
    mobj_t *worker[2]  = {0};
    int     balance[2] = {0};
    for (int p = 0; p < 2; ++p) {
        const StaticProductDefinition *product = G_ModelProductByUIId(model, 3 + p);
        hall[p]    = G_FindProducer(p, product);
        balance[p] = level.player_resources[p][0] - product->cost;
        CHECK(hall[p] && hall[p]->type_id == MT_TOWN_HALL + p);
        CHECK(w2_food(p).used == 1 && w2_food(p).supply == 5);
        if (!full) {
            /* keep the default run within the quick suite's time budget */
            mobjinfo[MT_PEASANT + p].w2.costs.time = 1;
        }
    }
    D_CheckNetGame(G_Consistency());
    CHECK(G_BuildOrder(hall[player], 3 + player));
    uint32_t first_id = level.next_mobj_id;
    uint32_t digest   = 0;
    uint64_t deadline = SDL_GetTicks64() + 30000;
    int      end      = full ? 450 : 90;
    while (gametic < end && SDL_GetTicks64() < deadline) {
        int before = gametic;
        CHECK(rts_game_model_tick(model, RTS_TICK_MS) && !neterror[0] && !netresyncs);
        if (gametic == before) {
            SDL_Delay(1);
            continue;
        }
        digest = G_HashValue(digest, G_Consistency());
        for (int p = 0; p < 2; ++p) {
            if (worker[p] || !W2_Tally(p)->units) {
                continue;
            }
            CHECK(!hall[p]->production && level.player_resources[p][0] == balance[p]);
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && unit->id >= first_id && unit->type_id == MT_PEASANT + p && unit->owner == p) {
                    worker[p] = unit;
                }
            }
            CHECK(worker[p] && worker[p]->hp > 0 && worker[p]->team == p);
            if (p == player) {
                P_MobjSetSelected(worker[p], true);
                CHECK(G_SelectedTiccmd(TC_MOVE, &worker[p], 1, fixed2_cell_center((ivec2_t){p ? 28 : 70, 20}), 0));
            }
        }
    }
    CHECK(gametic == end && worker[0] && worker[1]);
    for (int p = 0; p < 2; ++p) {
        CHECK(W2_Tally(p)->units == 1 && w2_food(p).used == 2 && !w2_food(p).queued);
        CHECK(worker[p]->movement.order_arrived || P_HasMoveOrder(worker[p]));
    }
    uint32_t remote = 0;
    CHECK(write(write_fd, &digest, sizeof(digest)) == sizeof(digest));
    CHECK(read(read_fd, &remote, sizeof(remote)) == sizeof(remote) && digest == remote);
    if (!player) {
        printf("PASS: EARS, both races trained and commanded workers over UDP, %d tics, digest %08x\n", end, digest);
    }
    D_QuitNetGame();
    rts_game_model_destroy(model);
    I_ShutdownNetwork();
    SDL_Quit();
    return 0;
}

int        main(int argc, char **argv) {
    int up[2], down[2];
    CHECK(rts_test_net_port() && !pipe(up) && !pipe(down));
    bool  full  = argc == 2 && !strcmp(argv[1], "--full");
    pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        close(up[0]);
        close(down[1]);
        _exit(peer(1, down[0], up[1], full));
    }
    close(up[1]);
    close(down[0]);
    int result = peer(0, up[0], down[1], full);
    int status = 0;
    close(down[1]);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
    return result;
}
