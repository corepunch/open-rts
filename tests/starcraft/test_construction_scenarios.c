#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c, "StarCraft scenario construction", #c)

typedef struct {
    const char *path;
    uint16_t worker_type, product_type;
    const char *race;
    int chk_minerals, first_tick_minerals, foundation_tics, mid_left_ms, mid_hp, mid_frames, elapsed_ticks;
} scenario_case_t;
typedef struct { mobjlist_t objects; AiContext ai; hudtext_t hud; } simulation_t;

static const scenario_case_t cases[] = {
    {"data/STARCRAFT/install/campaign/terran/tutorial/staredit/scenario.chk", MT_SCV, MT_SUPPLY_DEPOT, "Terran", 150, 150, 6, 23334, 80, 560, 750},
    {"data/STARCRAFT/install/campaign/protoss/protoss02/staredit/scenario.chk", MT_PROBE, MT_PYLON, "Protoss", 0, 170, 5, 17125, 54, 411, 651},
    {"data/STARCRAFT/install/campaign/zerg/zerg01/staredit/scenario.chk", MT_DRONE, MT_CREEP_COLONY, "Zerg", 200, 200, 6, 10875, 87, 261, 385},
};

static void tick(simulation_t *sim) {
    G_SimulationTick(&sim->objects, &sim->ai, &sim->hud, RTS_TICK_MS, false);
}

static mobj_t *worker_for(uint16_t type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && !u->remove && u->type_id == type &&
            u->owner == consoleplayer && sc_owner_kind(u->owner) == 6 && (u->traits & MF_MOBILE)) return u;
    }
    return NULL;
}

static int actor_count(unsigned owner, uint16_t type) {
    int count = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        count += th->function == P_MobjThinker && !u->remove && u->owner == owner && u->type_id == type;
    }
    return count;
}

static bool find_cell(mobj_t *worker, uint16_t product, ivec2_t *out) {
    fixed2_t at = fixed3_xy(worker->core.position);
    ivec2_t origin = fixed2_cell(at);
    for (int radius = 0; radius < 20; ++radius) {
        for (int y = origin.y - radius; y <= origin.y + radius; ++y) {
            for (int x = origin.x - radius; x <= origin.x + radius; ++x) {
                if (abs(x - origin.x) != radius && abs(y - origin.y) != radius) continue;
                ivec2_t cell = {x, y};
                if (x >= 0 && y >= 0 && x < level.width && y < level.height &&
                    P_CanPlaceBuilding(product, cell, worker)) { *out = cell; return true; }
            }
        }
    }
    return false;
}

static mobj_t *construction_at(uint16_t type, unsigned owner, ivec2_t cell) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && !u->remove && u->type_id == type &&
            u->owner == owner && u->production && u->production->placed &&
            u->production->cell.x == cell.x && u->production->cell.y == cell.y) return u;
    }
    return NULL;
}

static int play_case(const scenario_case_t *c) {
    /* P_InitThinkers resets leveltime before every scenario. */
    P_FreeThinkers(); P_FreeLevel(&level); P_InitThinkers();
    sc_set_map_mode(SC_MAP_CAMPAIGN);
    CHECK(G_DoLoadLevel(c->path, &level));
    CHECK(G_LoadLevelData(g_game_default_root, &level));
    CHECK(sc_iscript_bin());
    const int handover = sc_hand_over(c->product_type);
    CHECK(c->worker_type == MT_SCV ? handover == 0 : handover > 0);
    CHECK(P_LoadThings(level.map_path) > 0);
    CHECK(P_InitSight());

    simulation_t sim = {0};
    sim.objects = P_ListMobjs();
    P_AiInit(&sim.ai);
    P_AiAttachGame(&sim.ai, G_AiInterface());
    const int chk_minerals = level.player_resources[consoleplayer][0];
    /* Advance one full game tic so the CHK's original trigger resources apply. */
    tick(&sim);
    mobj_t *worker = worker_for(c->worker_type);
    CHECK(worker);
    CHECK(sc_owner_kind(consoleplayer) == 6 && !sc_player_ai(consoleplayer));
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, c->product_type);
    CHECK(product && G_ModelProductAvailable(NULL, worker->owner, product));
    const int native_minerals = level.player_resources[worker->owner][0];
    CHECK(chk_minerals == c->chk_minerals && native_minerals == c->first_tick_minerals);
    CHECK(native_minerals >= product->cost);
    CHECK(level.player_resources[worker->owner][1] >= product->extra_costs[0]);
    ivec2_t cell;
    CHECK(find_cell(worker, c->product_type, &cell));
    const int minerals_before = level.player_resources[worker->owner][0];
    const int gas_before = level.player_resources[worker->owner][1];
    const unsigned owner = worker->owner;
    const int product_count_before = actor_count(owner, c->product_type);
    uint32_t worker_id = worker->id;
    ticcmd_t build = {.order = TC_CONSTRUCT, .count = 1, .units = {worker_id},
        .product = product->ui_id, .position = fixed3_from_fixed2(fixed2_cell_center(cell), 0)};
    G_RunTiccmd(worker->owner, &build);
    CHECK(worker->production && worker->production->product_type == c->product_type);

    int ticks_to_foundation = 0;
    mobj_t *site = NULL;
    while (ticks_to_foundation < 4000 && !(site = construction_at(c->product_type, owner, cell))) {
        tick(&sim); ++ticks_to_foundation;
    }
    CHECK(site && site->production && site->production->placed);
    CHECK(ticks_to_foundation == c->foundation_tics);
    CHECK(level.player_resources[worker->owner][0] == minerals_before - product->cost);
    CHECK(level.player_resources[worker->owner][1] == gas_before - product->extra_costs[0]);
    CHECK(actor_count(owner, c->product_type) > product_count_before);
    int supply_used_before, supply_have_before, supply_used_after, supply_have_after;
    sc_supply_counts(owner, &supply_used_before, &supply_have_before);
    const int foundation_tick = leveltime;
    const uint32_t site_id = site->id;
    for (int i = 0; i < 48; ++i) tick(&sim);
    site = P_MobjById(site_id);
    CHECK(site && site->production && site->production->time_left_ms > 0 &&
          site->production->time_left_ms < site->production->time_ms && !G_ModelUnitReady(site));
    const int saved_left = site->production->time_left_ms;
    const int saved_total = site->production->time_ms;
    const int saved_hp = site->hp;
    const int saved_frames = site->sc.construction.frames;
    CHECK(saved_left == c->mid_left_ms && saved_hp == c->mid_hp && saved_frames == c->mid_frames &&
          saved_total == G_ModelProductTrainingTimeMs(product));
    app_t app = {0};
    void *save = NULL; size_t save_size = 0;
    const uint32_t mid_hash = G_Consistency();
    CHECK(G_SaveGameBlob(&save, &save_size, c->race, &app, &sim.ai, &sim.hud));
    uint32_t hash;
    int finish_ticks = 0;
    while (finish_ticks < 5000 && (site = P_MobjById(site_id)) && site->production) {
        tick(&sim); ++finish_ticks;
    }
    site = P_MobjById(site_id);
    CHECK(site && !site->production && G_ModelUnitReady(site) &&
          actor_count(owner, c->product_type) > product_count_before);
    sc_supply_counts(owner, &supply_used_after, &supply_have_after);
    CHECK(supply_used_after == supply_used_before &&
          supply_have_after == supply_have_before + sc_units[c->product_type - 1].supply_provided);
    const int elapsed_ticks = leveltime - foundation_tick;
    CHECK(elapsed_ticks == c->elapsed_ticks && elapsed_ticks == 48 + finish_ticks);
    hash = G_Consistency();
    CHECK(G_LoadGameBlob(save, save_size, &app, &sim.ai, &sim.hud));
    free(save);
    CHECK(G_Consistency() == mid_hash);
    P_FreeMobjList(&sim.objects);
    sim.objects = P_ListMobjs();
    site = P_MobjById(site_id);
    CHECK(site && site->production && site->production->time_left_ms == saved_left &&
          site->hp == saved_hp && site->sc.construction.frames == saved_frames);
    for (int i = 0; i < finish_ticks; ++i) tick(&sim);
    CHECK(G_Consistency() == hash);
    P_FreeMobjList(&sim.objects);
    return 0;
}

int main(void) {
    G_InitGame(); P_InitThinkers(); consoleplayer = 0;
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) CHECK(!play_case(&cases[i]));
    P_FreeLevel(&level);
    puts("PASS: campaign CHK workers built and completed one structure per race; mid-build save replay matched");
    return 0;
}
