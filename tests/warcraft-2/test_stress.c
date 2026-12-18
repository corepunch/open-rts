#include "t_local.h"
#include "warcraft-2.h"
#include "info.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II UDP stress, player %d, tic %d, line %d, desync tic %d, %s", consoleplayer, gametic, __LINE__, netdesync.tic, neterror), #c)

static struct {
    int  players, units, ticks, delay, loss, seed, outage;
    bool endurance;
} options = {2, 100, 90, 15, 5, 1, -1, false};

static app_t     app;
static AiContext ai;
static hudtext_t hud;

static bool save(void **data, size_t *length)       {
    return G_ResyncSave(data, length, &app, &ai, &hud);
}

static bool load(const void *data, size_t length)   {
    return G_ResyncLoad(data, length, &app, &ai, &hud);
}

static long peak_kib(void)                          {
    struct rusage usage = {0};
    getrusage(RUSAGE_SELF, &usage);
#ifdef __APPLE__
    return usage.ru_maxrss / 1024;
#else
    return usage.ru_maxrss;
#endif
}

/* interleave enemy ranks on cleared ground. In endurance mode keep most
 * fighters alive but let the first ranks die to test removal during replay. */
static int  battle(ticcmd_t *troops, int *health)   {
    W2_SeedCombat(options.seed);
    int width = 1;
    while (width * width < options.units) {
        ++width;
    }
    const ivec2_t origin = {(level.width - width) / 2, (level.height - width) / 2};
    CHECK(origin.x > 0 && origin.y > 0);
    for (int i = 0; i < options.units; ++i) {
        int     owner = i % options.players;
        int     type  = (i / options.players % 3 ? MT_FOOTMAN : MT_ARCHER) + (owner & 1);
        ivec2_t cell  = ivec2_add(origin, (ivec2_t){i % width, i / width});
        int     index = L_Index(&level, cell.x, cell.y);
        level.cell_terrain[index] = 0;
        level.cell_solid[index]   = 0;
        level.blocked[index]      = 0;
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), type);
        CHECK(unit && unit->hp > 0);
        unit->owner      = owner;
        unit->team       = owner;
        unit->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
        if (options.endurance && i >= options.units / 8) {
            unit->hp = unit->max_hp = 1000000;
        }
        *health += unit->hp;
        if (owner == consoleplayer) {
            troops->units[troops->count++] = unit->id;
        }
    }
    P_UpdateSight();
    return 0;
}

typedef struct {
    int      player;
    uint32_t hash;
    bool     complete;
} report_t;

/* the interactive driver can predict and replay whole tics. The model's
 * lockstep-only tick would miss all late-command rollbacks. */
static int  peer(int port, int output, int release) {
    char address[64], players[16], map[512] = "3VS5.PUD";
    snprintf(address, sizeof(address), "127.0.0.1:%d", port);
    snprintf(players, sizeof(players), "%d", options.players);
    char *host[]  = {"test", "--host", "--players", players, NULL};
    char *guest[] = {"test", "--join", address, NULL};
    int   argc    = port ? 3 : 4;
    if (port) {
        map[0] = 0;
    }
    CHECK(!SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS));
    D_SetGameSpeed(200);
    CHECK(I_InitNetwork(&argc, port ? guest : host));
    CHECK(I_StartNetGame("warcraft-2", map, sizeof(map)));
    consoleplayer = doomcom->consoleplayer;
    CHECK(doomcom->numplayers == options.players && !strcmp(map, "3VS5.PUD"));
    W2_Configure(&(w2_setup_t){.start = 1, .opponents = 8});
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/WAR2", .map_path = map};
    CHECK(model && rts_game_model_load(model, &config));
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    for (int i = 0; i < options.players; ++i) {
        CHECK(G_PlayerSide(i));
    }

    ticcmd_t troops = {0};
    int      health = 0;
    uint32_t first  = level.next_mobj_id + 1;
    RTS_RUN(battle(&troops, &health));
    static const netresync_t handlers = {save, load};
    D_CheckNetGame(G_Consistency());
    D_SetNetResync(&handlers);
    uint64_t start    = SDL_GetTicks64();
    uint64_t progress = start;
    int      next     = 0;
    int      reported = 0;
    int      stalls   = 0;
    bool     waiting  = false;
    while (gametic < options.ticks || !D_Confirmed()) {
        /* queue empty tics too. The clock may build several commands in
         * one pass, so polling maketic for equality would shift orders. */
        while (next < maketic + BACKUPTICS && next < options.ticks) {
            troops.order = next / RTS_TICRATE % 2 ? TC_STOP : TC_STAND_GROUND;
            CHECK(G_QueueTiccmd(next % RTS_TICRATE ? &(ticcmd_t){0} : &troops));
            ++next;
        }
        int count = TryRunTics();
        CHECK(!neterror[0] && !netresyncs && !netdesync.detected);
        stalls += net_waiting && !waiting;
        waiting = net_waiting;
        if (!count || gametic == options.ticks) {
            SDL_Delay(1);
        }
        while (count-- > 0 && gametic < options.ticks) {
            CHECK(D_RunTiccmds());
            P_Ticker();
            mobjlist_t list = P_ListMobjs();
            G_MissionTicker(&level, list.items, &list.count, &hud, RTS_TICK_MS);
            G_OutcomeTicker(list.items, list.count);
            P_AiTick(&ai, &level, list.items, list.count, gameinfo, RTS_TICK_MS);
            G_UpdateProduction(&level, list.items, &list.count, RTS_TICK_MS);
            P_FreeMobjList(&list);
            ++gametic;
            CHECK(!level.outcome);
        }
        uint64_t now = SDL_GetTicks64();
        if (gametic >= 10 && gametic > reported && (!reported || now - progress >= 10000)) {
            report_t running = {.player = consoleplayer};
            CHECK(write(output, &running, sizeof(running)) == sizeof(running));
            reported = gametic;
        }
        if (now - progress >= 10000) {
            fprintf(stderr, "player=%d tic=%d elapsed_ms=%llu tps=%.2f stalls=%d rollbacks=%d replayed=%d peak_kib=%ld\n", consoleplayer, gametic, (unsigned long long)(now - start), 1000.0 * gametic / (now - start), stalls, net_rollbacks, net_replayed, peak_kib());
            progress = now;
        }
    }
    CHECK(gametic == options.ticks && D_Confirmed() && !D_Desync());
    int alive = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && unit->id >= first && unit->id < first + options.units && unit->hp > 0 && !unit->remove) {
            ++alive;
            health -= unit->hp;
        }
    }
    report_t result = {consoleplayer, G_Consistency(), true};
    uint64_t ms     = SDL_GetTicks64() - start;
    printf("player=%d confirmed=%d hash=%08x elapsed_ms=%llu tps=%.2f peak_kib=%ld stalls=%d predicted=%d rollbacks=%d replayed=%d alive=%d damage=%d\n",
           consoleplayer, gametic, result.hash, (unsigned long long)ms, 1000.0 * gametic / (ms ? ms : 1), peak_kib(), stalls, net_predicted, net_rollbacks, net_replayed, alive, health);
    fflush(stdout);
    CHECK(options.ticks < 90 || health > 0);
    CHECK(write(output, &result, sizeof(result)) == sizeof(result));
    /* keep serving missing commands and routed packets until every peer
     * has confirmed the same final tic. An early quit changes the world. */
    struct pollfd done = {.fd = release, .events = POLLIN};
    while (!poll(&done, 1, 1)) {
        NetUpdate();
        CHECK(!neterror[0] && !netresyncs);
    }
    D_QuitNetGame();
    rts_game_model_destroy(model);
    SDL_Quit();
    return 0;
}

typedef struct packet_s {
    struct packet_s   *next;
    struct sockaddr_in to;
    uint64_t           due;
    int                fd;
    size_t             size;
    bool               duplicate;
    uint8_t            data[];
} packet_t;

/* one loopback socket per guest, so the real host still handles all
 * routing between players. Both directions pass through the same FIFO. */
static int  relay(struct pollfd *links, int output, pid_t *children) {
    struct sockaddr_in host               = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK), .sin_port = htons(atoi(getenv("OPEN_RTS_NET_PORT")))};
    struct sockaddr_in guests[MAXPLAYERS] = {0};
    packet_t          *head               = NULL;
    packet_t         **tail               = &head;
    uint32_t           random             = options.seed;
    uint32_t           reference          = 0;
    unsigned           finished           = 0;
    uint64_t           dropped            = 0;
    uint64_t           duplicated         = 0;
    uint64_t           interrupted        = 0;
    uint64_t           until              = 0;
    uint64_t           deadline           = SDL_GetTicks64() + 120000;
    links[0] = (struct pollfd){.fd = output, .events = POLLIN};
    while (finished != (1u << options.players) - 1) {
        CHECK(poll(links, options.players, 1) >= 0);
        uint64_t now = SDL_GetTicks64();
        CHECK(now < deadline);
        for (int i = 0; i < options.players; ++i) {
            int status;
            if (waitpid(children[i], &status, WNOHANG) == children[i]) {
                children[i] = 0;
                return rts_fail("UDP stress", "peer exited before confirmation");
            }
        }
        if (links[0].revents) {
            report_t report;
            CHECK(read(output, &report, sizeof(report)) == sizeof(report));
            /* watch for a lack of progress, independent of the requested
             * run length and the machine's speed under heavy replay. */
            deadline = now + 120000;
            if (!report.complete && !report.player && !until) {
                until = now + options.outage;
            }
            if (report.complete) {
                CHECK(!finished || report.hash == reference);
                reference = report.hash;
                finished |= 1u << report.player;
            }
        }
        for (int i = 1; i < options.players; ++i) {
            if (!(links[i].revents & POLLIN)) {
                continue;
            }
            struct sockaddr_in from;
            socklen_t          length = sizeof(from);
            uint8_t            wire[65536];
            ssize_t            size   = recvfrom(links[i].fd, wire, sizeof(wire), 0, (struct sockaddr *)&from, &length);
            CHECK(size > 0);
            bool outbound = from.sin_port == host.sin_port;
            if (!outbound && !guests[i].sin_port) {
                guests[i] = from;
            }
            CHECK(guests[i].sin_port && (outbound || from.sin_port == guests[i].sin_port));
            if (i == 1 && now < until) {
                ++interrupted;
                continue;
            }
            random = random * UINT32_C(1664525) + UINT32_C(1013904223);
            if ((int)(random >> 16) % 100 < options.loss) {
                ++dropped;
                continue;
            }
            packet_t *packet = malloc(sizeof(*packet) + size);
            CHECK(packet);
            *packet = (packet_t){.to = outbound ? guests[i] : host, .due = now + options.delay, .fd = links[i].fd, .size = (size_t)size, .duplicate = options.loss && (random & 31) == 0};
            memcpy(packet->data, wire, size);
            *tail = packet;
            tail  = &packet->next;
        }
        while (head && head->due <= now) {
            packet_t *packet = head;
            head = packet->next;
            if (!head) {
                tail = &head;
            }
            for (int copy = 0; copy <= packet->duplicate; ++copy) {
                CHECK(sendto(packet->fd, packet->data, packet->size, 0, (struct sockaddr *)&packet->to, sizeof(packet->to)) == (ssize_t)packet->size);
                duplicated += copy;
            }
            free(packet);
        }
    }
    while (head) {
        packet_t *next = head->next;
        free(head);
        head = next;
    }
    CHECK(!options.outage || options.ticks < 20 || interrupted);
    printf("PASS: UDP players=%d units=%d ticks=%d delay_ms=%d loss_pct=%d seed=%d outage_ms=%d endurance=%d dropped=%llu duplicated=%llu interrupted=%llu hash=%08x\n",
           options.players, options.units, options.ticks, options.delay, options.loss, options.seed, options.outage, options.endurance, (unsigned long long)dropped, (unsigned long long)duplicated, (unsigned long long)interrupted, reference);
    return 0;
}

int         main(int argc, char **argv)                              {
    const char *usage = "test_stress [--players 2|4|8] [--units 100..1000] [--ticks N] [--delay 0..1000] [--loss 0..20] [--seed N] [--outage 0..20000] [--endurance]";
    const struct {
        const char *name;
        int        *value, min, max;
    } flags[] = {
        {"--players", &options.players,   2, 8},
        {"--units",   &options.units,   100, 1000},
        {"--ticks",   &options.ticks,     1, INT_MAX / 2},
        {"--delay",   &options.delay,     0, 1000},
        {"--loss",    &options.loss,      0, 20},
        {"--seed",    &options.seed,      0, INT_MAX},
        {"--outage",  &options.outage,    0, 20000}
    };
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--help")) {
            puts(usage);
            puts("Delay is in milliseconds per direction of each host/guest link. Loss is a percentage and also enables duplicates and a 200 ms outage unless overridden. Endurance raises HP for seven of every eight fighters.");
            return 0;
        }
        if (!strcmp(argv[i], "--endurance")) {
            options.endurance = true;
            continue;
        }
        size_t f = 0;
        while (f < sizeof(flags) / sizeof(*flags) && strcmp(flags[f].name, argv[i])) {
            ++f;
        }
        RTS_CHECK(f < sizeof(flags) / sizeof(*flags) && i + 1 < argc, argv[i], usage);
        char *end;
        errno = 0;
        long value = strtol(argv[i + 1], &end, 10);
        RTS_CHECK(!errno && end != argv[i + 1] && !*end && value >= flags[f].min && value <= flags[f].max, argv[i], usage);
        *flags[f].value = (int)value;
        ++i;
    }
    RTS_CHECK(options.players == 2 || options.players == 4 || options.players == 8, "--players", usage);
    if (options.outage < 0) {
        options.outage = options.loss ? 200 : 0;
    }
    int           results[2], release[2];
    struct pollfd links[MAXPLAYERS]    = {0};
    int           ports[MAXPLAYERS]    = {0};
    pid_t         children[MAXPLAYERS] = {0};
    for (int i = 1; i < options.players; ++i) {
        struct sockaddr_in address = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
        socklen_t          size    = sizeof(address);
        links[i] = (struct pollfd){.fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), .events = POLLIN};
        CHECK(links[i].fd >= 0 && !bind(links[i].fd, (struct sockaddr *)&address, size));
        CHECK(!getsockname(links[i].fd, (struct sockaddr *)&address, &size));
        ports[i] = ntohs(address.sin_port);
    }
    CHECK(rts_test_net_port() && !pipe(results) && !pipe(release));
    int failed = 0;
    for (int i = 0; i < options.players; ++i) {
        children[i] = fork();
        if (children[i] < 0) {
            perror("fork");
            failed = 1;
            break;
        }
        if (!children[i]) {
            close(results[0]);
            close(release[1]);
            for (int j = 1; j < options.players; ++j) {
                close(links[j].fd);
            }
            _exit(peer(ports[i], results[1], release[0]));
        }
    }
    close(results[1]);
    close(release[0]);
    if (!failed) {
        failed = relay(links, results[0], children);
    }
    close(release[1]);
    for (int i = 0; i < options.players; ++i) {
        if (children[i] > 0) {
            if (failed) {
                kill(children[i], SIGKILL);
            }
            int status = 0;
            failed |= waitpid(children[i], &status, 0) != children[i] || !WIFEXITED(status) || WEXITSTATUS(status);
        }
    }
    return failed;
}
