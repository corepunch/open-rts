#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

#include <errno.h>

/* use the scene path of --demo-check, including its initial map and clock.
 * the order generator has its own RNG and never advances the combat RNG. */
enum { PERIOD = 64, STEP = 3, TROOPS = 4 };
static const char    file[] = "data/WAR2/EARS.PUD";
static const ivec2_t mine   = {28, 10};

typedef struct {
    uint32_t   actor;
    uint32_t   target;
    ivec2_t    cell;
    ticorder_t order;
    bool       queued;
} input_t;

typedef struct {
    input_t                    input;
    uint32_t                   hash[STEP];
    enum { KEEP, DROP, TRIAL } state;
} sample_t;

typedef struct {
    const StaticProductDefinition *peon;
    uint32_t                       troop[TROOPS];
    uint32_t                       ship;
    uint32_t                       walker;
    uint32_t                       victim;
    uint32_t                       hall;
    uint32_t                       worker;
    uint32_t                       random;
    int                            counts[TC_MAX];
    int                            saves;
    int                            aboard;
    int                            vent;
    int                            gold[2];
    int                            index;
    int                            tick;
} run_t;

static run_t       run;
static const char *failure;
static demofile_t  demo;
static bool        verbose;

#define REQUIRE(test) do { \
    if (!(test)) { \
        failure = #test; \
        if (verbose) { \
            fprintf(stderr, "FAIL random orders line %d, order %d, tic %d: %s\n", __LINE__, run.index + 1, run.tick, failure); \
        } \
        return __LINE__; \
    } \
} while (0)

static unsigned pick(unsigned count) {
    run.random = 1664525u * run.random + 1013904223u;
    return (uint64_t)run.random * count >> 32;
}

/* deleting one order can invalidate another, e.g. unloading a passenger
 * whose boarding order has just been removed. */
static bool     legal(input_t input) {
    const mobj_t *unit = P_MobjById(input.actor);
    if (!unit || !G_UnitCommandable(unit) || P_MobjIsHidden(unit)) {
        return false;
    }
    switch (input.order) {
    case TC_BUILD:
        return (!unit->production || !unit->production->queue_count) && !w2_production_limit(unit->owner, MT_PEON) && level.player_resources[unit->owner][0] >= run.peon->cost && G_ModelProductAvailable(NULL, unit->owner, run.peon);
    case TC_CANCEL_PRODUCTION:
        return unit->production && unit->production->queue_count;
    case TC_UNLOAD: {
        const mobj_t *passenger = P_MobjById(input.target);
        return input.target ? passenger && passenger->transport.boarded && passenger->transport.carrier == unit->id : P_PassengerCount(unit) > 0;
    }
    case TC_HARVEST:
        return !unit->harvest.cargo && P_VentOpenTo(&level, &level.resource_vents[run.vent], unit);
    case TC_RETURN_GOODS:
        return unit->harvest.cargo > 0;
    default:
        return true;
    }
}

static int      send_order(input_t input) {
    mobj_t *unit = P_MobjById(input.actor);
    REQUIRE(unit && G_UnitCommandable(unit) && !P_MobjIsHidden(unit));
    ticcmd_t cmd = {.order = input.order, .count = 1, .units = {input.actor}, .target = input.target, .position = fixed3_from_fixed2(fixed2_cell_center(input.cell), 0), .queued = input.queued};
    if (input.order == TC_PATH) {
        cmd.path = (waypoints_t){.mode = WP_BACKTRACK, .count = 1, .points = {input.cell}};
    }
    if (input.order == TC_BUILD) {
        cmd.product = run.peon->ui_id;
    }
    REQUIRE(!demo.file || G_WriteDemoTiccmd(&demo, run.tick, unit->owner, &cmd));
    G_RunTiccmd(unit->owner, &cmd);
    switch (input.order) {
    case TC_BUILD:
        REQUIRE(unit->production && unit->production->queue_count == 1 && unit->production->actor_id == MT_PEON);
        run.gold[unit->owner] -= run.peon->cost;
        break;
    case TC_CANCEL_PRODUCTION:
        REQUIRE(!unit->production || !unit->production->queue_count);
        run.gold[unit->owner] += run.peon->cost;
        break;
    case TC_BOARD:
        REQUIRE(unit->transport.carrier == input.target);
        break;
    case TC_UNLOAD:
        REQUIRE(unit->transport.unloading && unit->transport.unload_one == input.target);
        break;
    case TC_STAND_GROUND:
    case TC_STOP:
        REQUIRE(!P_HasMoveOrder(unit) && unit->w2.stand_ground == (input.order == TC_STAND_GROUND));
        break;
    case TC_HARVEST:
        REQUIRE(unit->harvest.phase != HARVEST_PHASE_NONE);
        break;
    case TC_RETURN_GOODS:
        REQUIRE(unit->harvest.phase == HARVEST_PHASE_TO_BASE && unit->harvest.base);
        break;
    case TC_PATH:
        REQUIRE(cmd.queued || (unit->waypoints.mode == WP_LOOP && unit->waypoints.count == 2));
        break;
    case TC_MOVE:
    case TC_ORDER:
        REQUIRE(cmd.queued || (unit->move_only && !unit->attack.target));
        break;
    case TC_ATTACK:
        REQUIRE(input.target ? unit->attack.target == P_MobjById(input.target) : cmd.queued || unit->w2.march == W2_ADVANCE);
        break;
    default:
        break;
    }
    return 0;
}

static int      start(uint32_t seed, const char *path) {
    const struct {
        int      type;
        int      owner;
        fixed2_t at;
    } cast[] = {
        {MT_FOOTMAN,         0, FIXED2_LIT(66.5, 37.5)},
        {MT_FOOTMAN,         0, FIXED2_LIT(66.5, 38.5)},
        {MT_FOOTMAN,         0, FIXED2_LIT(65.5, 37.5)},
        {MT_FOOTMAN,         0, FIXED2_LIT(65.5, 38.5)},
        {MT_HUMAN_TRANSPORT, 0, FIXED2_LIT(68,   38)},
        {MT_FOOTMAN,         0, FIXED2_LIT(60.5, 34.5)},
        {MT_KNIGHT,          0, FIXED2_LIT(36.5, 44.5)},
        {MT_PEON,            1, FIXED2_LIT(37.5, 44.5)}
    };
    memset(&run, 0, sizeof(run));
    run.random = seed;
    P_FreeLevel(&level);
    G_InitGame();
    P_InitThinkers();
    const char *root = "data/WAR2";
    REQUIRE(G_DoLoadLevel(file, &level) && G_LoadLevelData(root, &level) && P_InitSight());
    P_LoadThings(file);
    P_UpdateSight();
    if (path) {
        uint32_t signature;
        REQUIRE(G_NetSignature(level.map_path, &signature) && G_BeginRecording(&demo, path, M_FileName(file), true, 0, signature));
    }
    uint32_t miner = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        switch (unit->type_id) {
        case MT_PEASANT:    miner      = unit->id; break;
        case MT_PEON:       run.worker = unit->id; break;
        case MT_GREAT_HALL: run.hall   = unit->id; break;
        }
    }
    run.peon    = G_ModelProductByClassType(NULL, RTS_PRODUCT_UNIT, MT_PEON);
    run.gold[0] = level.player_resources[0][0];
    run.gold[1] = level.player_resources[1][0];
    REQUIRE(miner && run.worker && run.hall && run.peon);
    while (run.vent < level.resource_vent_count && !P_ResourceVentContainsCell(&level.resource_vents[run.vent], mine)) {
        ++run.vent;
    }
    REQUIRE(run.vent < level.resource_vent_count && level.resource_vents[run.vent].resource_type == 0);
    uint32_t ids[sizeof(cast) / sizeof(*cast)];
    for (unsigned i = 0; i < sizeof(cast) / sizeof(*cast); ++i) {
        char stage[96];
        snprintf(stage, sizeof(stage), "spawn %d %d %d %d", cast[i].type, cast[i].owner, cast[i].at.x, cast[i].at.y);
        REQUIRE(!demo.file || G_WriteDemoNote(&demo, 0, 'S', stage));
        REQUIRE(G_RunDemoStage(stage));
        mobj_t *unit = (mobj_t *)thinkercap.prev;
        REQUIRE(P_CheckPosition(&level, unit, cast[i].at));
        ids[i] = unit->id;
    }
    memcpy(run.troop, ids, sizeof(run.troop));
    run.ship   = ids[TROOPS];
    run.walker = ids[TROOPS + 1];
    run.victim = ids[TROOPS + 3];
    /* three independent orders with clear routes must finish even while
     * unrelated orders are replacing each other on the beach. */
    RTS_RUN(send_order((input_t){.actor = miner,           .order = TC_HARVEST, .cell = {71, 9}}));
    RTS_RUN(send_order((input_t){.actor = run.walker,      .order = TC_MOVE,    .cell = {63, 34}}));
    RTS_RUN(send_order((input_t){.actor = ids[TROOPS + 2], .order = TC_ATTACK,  .target = run.victim}));
    RTS_RUN(send_order((input_t){.actor = run.troop[0],    .order = TC_BOARD,   .target = run.ship}));
    return 0;
}

static input_t  generate(void) {
    mobj_t   *ship   = P_MobjById(run.ship);
    mobj_t   *worker = P_MobjById(run.worker);
    mobj_t   *hall   = P_MobjById(run.hall);
    unsigned  choice = pick(12);
    if (!choice) {
        input_t cmd = {.actor = hall->id, .order = hall->production && hall->production->queue_count ? TC_CANCEL_PRODUCTION : TC_BUILD};
        if (legal(cmd)) {
            return cmd;
        }
    }
    if (choice < 3 && !P_MobjIsHidden(worker) && G_UnitCommandable(worker)) {
        if (worker->harvest.cargo) {
            return (input_t){.actor = worker->id, .order = choice == 1 ? TC_RETURN_GOODS : TC_STOP};
        }
        if (P_VentOpenTo(&level, &level.resource_vents[run.vent], worker)) {
            return (input_t){.actor = worker->id, .order = TC_HARVEST, .cell = mine};
        }
        return (input_t){.actor = worker->id, .order = TC_STOP};
    }
    uint32_t aboard[TROOPS];
    int      count = W2_PassengerIds(ship, aboard, TROOPS);
    if (count && (choice < 5 || count == TROOPS)) {
        return (input_t){.actor = ship->id, .order = TC_UNLOAD, .target = pick(2) ? aboard[pick(count)] : 0, .cell = {67, 37}};
    }
    int first = pick(TROOPS);
    for (int i = 0; i < TROOPS; ++i) {
        mobj_t *unit = P_MobjById(run.troop[(first + i) % TROOPS]);
        if (unit->transport.boarded) {
            continue;
        }
        if (choice < 6) {
            return (input_t){.actor = unit->id, .order = TC_BOARD, .target = ship->id};
        }
        static const ticorder_t orders[] = {TC_STOP, TC_STAND_GROUND, TC_PATH, TC_MOVE, TC_ORDER, TC_ATTACK};
        input_t cmd = {.actor = unit->id, .order = orders[choice - 6]};
        if (choice >= 8) {
            cmd.cell.x = 61 + pick(6);
            cmd.cell.y = 36 + pick(5);
            cmd.queued = !pick(4);
        }
        return cmd;
    }
    return (input_t){0};
}

static int      invariants(void) {
    for (int player = 0; player < RTS_MODEL_MAX_PLAYERS; ++player) {
        if (player < 2) {
            REQUIRE(level.player_resources[player][0] == run.gold[player] + W2_Tally(player)->resources[0]);
        }
        for (int r = 0; r < RTS_MAX_RESOURCES; ++r) {
            REQUIRE(level.player_resources[player][r] >= 0);
        }
    }
    mobj_t *ship = P_MobjById(run.ship);
    REQUIRE(ship && P_IsTransport(ship) && P_MobjById(run.worker) && P_MobjById(run.hall));
    int      aboard = 0;
    unsigned seats  = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        if (unit->hp <= 0 || unit->remove) {
            REQUIRE(!P_MobjById(unit->id) && !P_MobjIsSelected(unit));
            if (unit->id == run.victim) {
                REQUIRE(!(unit->traits & (MF_MOBILE | MF_SELECTABLE | MF_ATTACK)) && !P_HasMoveOrder(unit) && !unit->attack.target);
            }
            continue;
        }
        REQUIRE(unit->harvest.cargo >= 0);
        if (unit->harvest.cargo) {
            REQUIRE(unit->harvest.resource_type == 0 && unit->harvest.cargo <= mobjinfo[unit->type_id].w2.gather[0].capacity);
        }
        if (!unit->transport.boarded) {
            REQUIRE(!unit->w2.seat);
            continue;
        }
        REQUIRE(unit->transport.carrier == run.ship && P_MobjIsHidden(unit) && !G_UnitCommandable(unit));
        REQUIRE(!(unit->traits & (MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE)) && (unit->traits & MF_NOBLOCKMAP));
        REQUIRE(unit->w2.seat >= 1 && unit->w2.seat <= W2_SEATS && !(seats & (1u << unit->w2.seat)));
        seats |= 1u << unit->w2.seat;
        ++aboard;
    }
    REQUIRE(aboard <= TROOPS && aboard <= ship->info->transport_capacity && P_PassengerCount(ship) == aboard && W2_PassengerIds(ship, NULL, 0) == aboard);
    for (int i = 0; i < TROOPS; ++i) {
        REQUIRE(P_MobjById(run.troop[i]));
    }
    if (aboard > run.aboard) {
        run.aboard = aboard;
    }
    if (run.tick >= 10 * RTS_TICRATE) {
        mobj_t *walker = P_MobjById(run.walker);
        REQUIRE(walker && !P_HasMoveOrder(walker) && ivec2_equal(fixed2_cell(fixed3_xy(walker->core.position)), (ivec2_t){63, 34}));
    }
    if (run.tick >= 20 * RTS_TICRATE) {
        REQUIRE(!P_MobjById(run.victim) && W2_Tally(0)->kills == 1);
        REQUIRE(W2_Tally(0)->resources[0] > 0);
    }
    return 0;
}

static int      checkpoint(void) {
    static app_t     app;
    static AiContext ai;
    static hudtext_t hud;
    void       *bytes = NULL;
    size_t      size  = 0;
    uint32_t    hash  = G_Consistency();
    const char *name  = "Random orders";
    REQUIRE(G_SaveGameBlob(&bytes, &size, name, &app, &ai, &hud));
    bool ok = G_LoadGameBlob(bytes, size, &app, &ai, &hud);
    free(bytes);
    REQUIRE(ok && G_Consistency() == hash);
    ++run.saves;
    return 0;
}

/* first record the uninterrupted world. Only the second pass replaces
 * thinkers and navigation caches. Compare every subsequent simulation tic. */
static int      play(sample_t *samples, int length, uint32_t seed, bool generate_orders, bool restore, const char *path) {
    RTS_RUN(start(seed, path));
    for (run.index = 0; run.index < length; ++run.index) {
        sample_t *sample = &samples[run.index];
        if (generate_orders) {
            sample->input = generate();
        }
        if (sample->state == KEEP && !generate_orders && !restore && !path && !legal(sample->input)) {
            sample->state = TRIAL;
        }
        if (sample->state == KEEP) {
            REQUIRE(legal(sample->input));
            RTS_RUN(send_order(sample->input));
            ++run.counts[sample->input.order];
        }
        for (int step = 0; step < STEP; ++step) {
            P_Ticker();
            G_ProductionTicker(RTS_TICK_MS);
            ++run.tick;
            REQUIRE(leveltime == run.tick);
            RTS_RUN(invariants());
            uint32_t hash = G_Consistency();
            if (restore) {
                if (verbose && sample->hash[step] != hash) {
                    fprintf(stderr, "expected %08x, got %08x after %d loads\n", sample->hash[step], hash, run.saves);
                }
                REQUIRE(sample->hash[step] == hash);
            } else {
                sample->hash[step] = hash;
            }
        }
        if (restore && run.index % PERIOD == 0) {
            RTS_RUN(checkpoint());
        }
    }
    return 0;
}

static int      compare(sample_t *samples, int length, uint32_t seed, bool generate_orders) {
    RTS_RUN(play(samples, length, seed, generate_orders, false, NULL));
    return play(samples, length, seed, false, true, NULL);
}

/* keep the original tic numbers and discard blocks only when the very
 * same invariant still fails. Bound the effort on long failing runs. */
static int      minimize(sample_t *samples, int length, uint32_t seed, int error) {
    int trials = 0;
    for (int width = length; width > 0 && trials < 32; width /= 2) {
        for (int i = 0; i < length && trials < 32; i += width) {
            bool changed = false;
            for (int j = i; j < length && j < i + width; ++j) {
                if (samples[j].state == KEEP) {
                    samples[j].state = TRIAL;
                    changed = true;
                }
            }
            if (!changed) {
                continue;
            }
            ++trials;
            bool reproduced = compare(samples, length, seed, false) == error;
            if (reproduced) {
                length = run.index + 1;
            }
            for (int j = 0; j < length; ++j) {
                if (samples[j].state == TRIAL) {
                    samples[j].state = reproduced ? DROP : KEEP;
                }
            }
        }
    }
    return length;
}

int             main(int argc, char **argv) {
    const char *output    = NULL;
    const char *recording = NULL;
    uint32_t    seed      = 1;
    int         length    = 256;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 == argc) {
            goto usage;
        }
        const char *value = argv[i + 1];
        if (!strcmp(argv[i], "--output")) {
            output = value;
        } else if (!strcmp(argv[i], "--demo")) {
            recording = value;
        } else {
            char *end;
            errno = 0;
            unsigned long number = strtoul(value, &end, 0);
            if (errno || *end || value == end || *value == '-' || number > UINT32_MAX) {
                goto usage;
            }
            if (!strcmp(argv[i], "--seed")) {
                seed = number;
            } else if (!strcmp(argv[i], "--orders") && number && number <= INT32_MAX / STEP) {
                length = number;
            } else {
                goto usage;
            }
        }
    }

    if (output && recording && !strcmp(output, recording)) {
        goto usage;
    }
    verbose = true;
    sample_t *samples = calloc(length, sizeof(*samples));
    REQUIRE(samples && !SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS));
    int         error    = compare(samples, length, seed, true);
    int         tick     = run.tick;
    int         saves    = run.saves;
    int         kept     = length;
    int         end      = length;
    const char *reason   = error ? failure : "";
    uint32_t    hash     = G_Consistency();
    run_t       original = run;
    char        path[4096];
    if (error) {
        fprintf(stderr, "reproduce: %s --seed %u --orders %d\n", argv[0], seed, length);
        length  = run.index + 1;
        verbose = false;
        end     = minimize(samples, length, seed, error);
        kept    = 0;
        for (int i = 0; i < end; ++i) {
            kept += samples[i].state == KEEP;
        }
        if (!recording) {
            if (!output || snprintf(path, sizeof(path), "%s.demo", output) >= (int)sizeof(path)) {
                snprintf(path, sizeof(path), "/tmp/w2-random-%u-%ld.demo", seed, (long)getpid());
            }
            recording = path;
        }
    }
    if (recording) {
        int result = play(samples, end, seed, false, false, recording);
        if (!G_EndRecording(&demo, run.tick) || (result && result != error)) {
            fprintf(stderr, "could not record %s\n", recording);
            if (!error) {
                reason = "recording failed";
            }
            error = 1;
        } else {
            fprintf(stderr, "warcraft-2 --demo-check %s\n", recording);
        }
    }
    FILE *report = output ? fopen(output, "w") : stdout;
    if (report) {
        fprintf(report, "{\"ok\":%s,\"seed\":%u,\"orders\":%d,\"kept\":%d,\"ticks\":%d,\"loads\":%d,\"hash\":\"%08x\",\"board\":%d,\"unload\":%d,\"max_aboard\":%d,\"train\":%d,\"cancel\":%d,\"failure\":\"%s\"}\n",
                error ? "false" : "true", seed, length, kept, tick, saves, hash, original.counts[TC_BOARD], original.counts[TC_UNLOAD], original.aboard, original.counts[TC_BUILD], original.counts[TC_CANCEL_PRODUCTION], reason);
        if (output ? fclose(report) : fflush(report)) {
            error = 1;
        }
    } else {
        perror(output);
        error = 1;
    }
    free(samples);
    P_FreeLevel(&level);
    SDL_Quit();
    return error ? 1 : 0;

usage:
    fprintf(stderr, "usage: %s [--seed N] [--orders N] [--output report.json] [--demo file.demo]\n", argv[0]);
    return 2;
}
