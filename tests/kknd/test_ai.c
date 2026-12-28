#include "engine.h"
#include "kknd.h"
#include "info.h"
#include "t_local.h"
#define DOCTRINE_BASE_A MT_SURV_MOBILE_OUTPOST, MT_SURV_OUTPOST, MT_SURV_MACHINE_SHOP, \
    MT_SURV_POWER_STATION, MT_SURV_RESEARCH_LAB
#define DOCTRINE_BASE_B MT_MUTE_CLANHALL_WAGON, MT_MUTE_CLANHALL, MT_MUTE_BLACKSMITH, \
    MT_MUTE_POWER_STATION, MT_MUTE_ALCHEMY_HALL
#define DOCTRINE_ANCHOR MT_SURV_OUTPOST
#define DOCTRINE_WEAK MT_SURV_RIFLEMAN
#define DOCTRINE_STRONG MT_SURV_ANACONDA_TANK
#define DOCTRINE_ENEMY MT_MUTE_WAR_MASTADONT
#include "../ai_doctrine_regression.h"
#define CHECK(c) RTS_CHECK(c, "kknd ai", #c)

/* Roles from the actor table: KKnD weapons reach air and ground alike. */
static const doctrine_role_t roles[] = {
    { MT_SURV_RIFLEMAN, AI_ROLE_FIGHTER | AI_ROLE_HITS_GROUND | AI_ROLE_HITS_AIR, AI_ROLE_WORKER },
    { MT_MUTE_BERSERKER, AI_ROLE_FIGHTER | AI_ROLE_HITS_GROUND, AI_ROLE_FLYER },
    { MT_SURV_BOMBER, AI_ROLE_FIGHTER | AI_ROLE_FLYER, 0 },
    { MT_SURV_OIL_TANKER, AI_ROLE_WORKER, AI_ROLE_FIGHTER },
    { MT_MUTE_OIL_TANKER, AI_ROLE_WORKER, AI_ROLE_FIGHTER },
    { MT_SURV_GUARD_TOWER, AI_ROLE_DEFENSE | AI_ROLE_HITS_GROUND, AI_ROLE_FIGHTER },
    { MT_MUTE_ROTARY_CANNON, AI_ROLE_DEFENSE, AI_ROLE_FIGHTER },
    { MT_SURV_DRILLRIG, 0, AI_ROLE_FIGHTER | AI_ROLE_DEFENSE | AI_ROLE_WORKER },
};

static mobj_t *spawn_owner(uint16_t type, int owner, fixed2_t at) {
    mobj_t *u = P_SpawnMobj(fixed3_from_fixed2(at, 0), type);
    if (u) { u->owner = u->team = owner; u->allegiance = owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER; }
    return u;
}

static int count(int owner, uint16_t type) {
    int n = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && u->owner == owner && u->type_id == type &&
            u->hp > 0 && !u->remove) n++;
    }
    return n;
}

static void run(AiContext *ai, int ticks) {
    for (int t = 0; t < ticks; ++t) {
        P_Ticker();
        mobjlist_t list = P_ListMobjs();
        P_AiTick(ai, &level, list.items, list.count, gameinfo, 1000);
        P_FreeMobjList(&list);
        G_ProductionTicker(1000);
    }
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = { .data_root = "data/KKND" };
    CHECK(model && rts_game_model_load(model, &config));
    P_FreeLevel(&level);
    P_InitThinkers();
    level.width = level.height = 96;
    level.blocked = calloc(96 * 96, 1);
    CHECK(level.blocked && G_AiInterface());
    level.resource_vent_count = 4;
    level.resource_vents = calloc(level.resource_vent_count, sizeof(*level.resource_vents));
    CHECK(level.resource_vents);
    for (int i = 0; i < level.resource_vent_count; ++i) {
        ivec2_t cell = {40 + i % 2 * 30, 20 + i / 2 * 5};
        level.resource_vents[i] = (resourcevent_t){.fixed_site = true,
            .cell = {cell.x - 1, cell.y - 1}, .footprint = {3, 3},
            .attachment = fixed2_cell_center(cell), .amount = 50000, .rate = KK_DRILLRIG_RATE};
    }
    /* A human Survivor, a Survivor computer player and a Mutant computer player,
     * each with only the mobile outpost that unpacks the base. */
    CHECK(spawn_owner(MT_SURV_MOBILE_OUTPOST, 0, FIXED2_LIT(10, 10)));
    CHECK(spawn_owner(MT_SURV_MOBILE_OUTPOST, 1, FIXED2_LIT(40, 10)));
    CHECK(spawn_owner(MT_MUTE_CLANHALL_WAGON, 2, FIXED2_LIT(70, 10)));
    for (int owner = 0; owner < 3; ++owner) level.player_resources[owner][0] = 60000;
    AiContext ai;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    P_AiSetFeatures(&ai, AI_FEATURE_ECONOMY | AI_FEATURE_PRODUCTION | AI_FEATURE_RESEARCH);
    /* Production is accelerated, movement still uses the world clock.
     * Wait for the second trip from each faction's different shop exit. */
    for (int tick = 0; tick < 45 * RTS_TICRATE; ++tick) {
        run(&ai, 1);
        if (count(1, MT_SURV_DRILLRIG) == 2 && count(2, MT_MUTE_DRILLRIG) == 2) break;
    }
    CHECK(level.player_resources[0][0] == 60000 && P_AiStats(&ai, 0)->purchases == 0);
    CHECK(count(0, MT_SURV_OUTPOST) == 0 && count(0, MT_SURV_MOBILE_OUTPOST) == 1);
    CHECK(count(1, MT_SURV_MOBILE_OUTPOST) == 0 && count(2, MT_MUTE_CLANHALL_WAGON) == 0);
    /* Survivors unpack an outpost and machine shop, then field an army. */
    CHECK(count(1, MT_SURV_OUTPOST) == 1 && count(1, MT_SURV_MACHINE_SHOP) == 1);
    CHECK(count(1, MT_SURV_RIFLEMAN) >= 3 && count(1, MT_SURV_OIL_TANKER) >= 1);
    CHECK(count(1, MT_MUTE_BERSERKER) == 0);
    /* The oil loop: a power station, and the derrick deployed into a rig. */
    CHECK(count(1, MT_SURV_POWER_STATION) == 1 && count(1, MT_SURV_DRILLRIG) >= 1);
    CHECK(count(1, MT_SURV_MOBILE_DERRICK) == 0);
    CHECK(count(2, MT_MUTE_POWER_STATION) == 1 && count(2, MT_MUTE_DRILLRIG) >= 1);
    for (int i = 0; i < level.resource_vent_count; ++i) {
        const resourcevent_t *patch = &level.resource_vents[i];
        mobj_t *rig = P_MobjById(patch->source_id);
        CHECK(rig && rig->owner == i % 2 + 1 && fixed2_equal(fixed3_xy(rig->core.position), patch->attachment));
    }
    /* The Mutants follow their own column of the shared ladder. */
    CHECK(count(2, MT_MUTE_CLANHALL) == 1 && count(2, MT_MUTE_BLACKSMITH) == 1);
    CHECK(count(2, MT_MUTE_BERSERKER) >= 3 && count(2, MT_MUTE_OIL_TANKER) >= 1);
    CHECK(count(2, MT_SURV_RIFLEMAN) == 0);
    /* Spending stays bounded once the early ladder is done. */
    int oil1 = level.player_resources[1][0], oil2 = level.player_resources[2][0];
    run(&ai, 60);
    CHECK(level.player_resources[1][0] >= oil1 - 3000 && level.player_resources[2][0] >= oil2 - 3000);
    /* Losses are replaced. */
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && u->owner == 1 && u->type_id == MT_SURV_MACHINE_SHOP) {
            P_RemoveMobj(u);
            break;
        }
    }
    CHECK(count(1, MT_SURV_MACHINE_SHOP) == 0);
    run(&ai, 120);
    CHECK(count(1, MT_SURV_MACHINE_SHOP) == 1);
    /* Income: with spending off, tankers shuttle rig to power station and the
     * oil of both computer players grows. The human's tanker-less oil does not. */
    P_AiSetFeatures(&ai, AI_FEATURE_ECONOMY);
    int before1 = level.player_resources[1][0], before2 = level.player_resources[2][0];
    int human = level.player_resources[0][0];
    for (int t = 0; t < RTS_TICRATE * 120; ++t) {
        P_RunThinkers();
        P_SyncDepositStructures(&level);
        mobjlist_t list = P_ListMobjs();
        P_AiTick(&ai, &level, list.items, list.count, gameinfo, 1000 / RTS_TICRATE);
        P_FreeMobjList(&list);
    }
    int rigs = 0;
    for (int v = 0; v < level.resource_vent_count; ++v) rigs += level.resource_vents[v].source_id != 0;
    CHECK(rigs == count(1, MT_SURV_DRILLRIG) + count(2, MT_MUTE_DRILLRIG));
    CHECK(P_AiStats(&ai, 1)->harvest_orders >= 1 && P_AiStats(&ai, 2)->harvest_orders >= 1);
    CHECK(level.player_resources[1][0] > before1 && level.player_resources[2][0] > before2);
    CHECK(level.player_resources[0][0] == human);
    /* A rig that dies closes its vent; a tanker on it is released. */
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && u->owner == 1 && u->type_id == MT_SURV_DRILLRIG) {
            P_RemoveMobj(u);
            break;
        }
    }
    P_SyncDepositStructures(&level);
    int open = 0;
    for (int v = 0; v < level.resource_vent_count; ++v) open += level.resource_vents[v].active;
    CHECK(open == rigs - 1);
    P_FreeLevel(&level);
    RTS_RUN(doctrine_roles(roles, (int)(sizeof(roles) / sizeof(*roles))));
    doctrine_army_t survivors, evolved;
    RTS_RUN(doctrine_mix(&survivors, &evolved));
    /* Survivor guns and engines outweigh the Evolved swarm unit for unit. */
    CHECK(survivors.strength / survivors.fighters > evolved.strength / evolved.fighters);
    RTS_RUN(doctrine_weights());
    RTS_RUN(doctrine_waves());
    rts_game_model_destroy(model);
    SDL_Quit();
    puts("PASS: kknd computer players build both factions' ladders, earn oil and replace losses; doctrines buy by weight and hold waves");
    return 0;
}
