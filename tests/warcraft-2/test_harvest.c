#include "t_local.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II harvesting", #c)

static mobj_t *worker_unit;

static void fixture(bool orc) {
    P_FreeLevel(&level);
    P_InitThinkers();
    G_InitGame();
    consoleplayer = 0;
    level.width = 24;
    level.height = 20;
    int cells = level.width * level.height;
    level.tile_ids = calloc((size_t)cells, sizeof(*level.tile_ids));
    level.blocked = calloc((size_t)cells, 1);
    level.cell_solid = calloc((size_t)cells, 1);
    level.cell_terrain = calloc((size_t)cells, 1);
    level.resource_vents = calloc(5, sizeof(*level.resource_vents));
    level.speeds = calloc(1, sizeof(*level.speeds));
    level.speeds->class_count = 2;
    level.speeds->terrain[1][0] = 100;
    mobj_t *hall = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(5, 5), 0), orc ? 76 : 75);
    hall->owner = 0;
    w2_mark_footprint(3, 3, (isize2_t){4, 4});
    worker_unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(9.5, 7.5), 0), orc ? 4 : 3);
    worker_unit->owner = 0;
}

static void mine(int amount) {
    mobj_t *mine = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(13.5, 6.5), 0), 93);
    mine->owner = 15;
    mine->allegiance = ALLEGIANCE_NEUTRAL;
    w2_mark_footprint(12, 5, (isize2_t){3, 3});
    level.resource_vents[level.resource_vent_count++] = (resourcevent_t){
        .cell = {12, 5}, .attachment = FIXED2_LIT(13.5, 6.5), .footprint = {3, 3},
        .amount = amount, .rate = 100, .active = true, .source_id = mine->id,
    };
}

static void tree(ivec2_t cell) {
    int i = L_Index(&level, cell.x, cell.y);
    level.cell_terrain[i] = 2;
    level.blocked[i] = 1;
    level.tile_ids[i] = 0x70;
    level.resource_vents[level.resource_vent_count++] = (resourcevent_t){
        .cell = cell, .attachment = fixed2_cell_center(cell), .footprint = {1, 1},
        .amount = 100, .rate = 100, .active = true, .resource_type = 1,
    };
}

static void tick(int count) { while (count-- > 0) P_Ticker(); }

/* A two-column grove has two harvests: removing a bottom tile also clears
 * its unsupported top. Two isolated horizontal tiles are not valid trees. */
static void grove(void) {
    tree((ivec2_t){12, 10});
    tree((ivec2_t){13, 10});
    tree((ivec2_t){12, 9});
    tree((ivec2_t){13, 9});
    level.tile_ids[L_Index(&level, 12, 10)] = 0x710;
    level.tile_ids[L_Index(&level, 13, 10)] = 0x700;
    level.tile_ids[L_Index(&level, 12, 9)] = 0x770;
    level.tile_ids[L_Index(&level, 13, 9)] = 0x730;
}

static int test_gold(bool orc) {
    fixture(orc);
    mine(125);
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(13.5, 6.5)));
    for (int i = 0; i < 300 && worker_unit->harvest.phase != HARVEST_PHASE_MINING; ++i) {
        tick(1);
    }
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_MINING && !worker_unit->harvest.cargo);
    CHECK(level.resource_vents[0].amount == 125 && worker_unit->core.tics == 150);
    tick(149);
    mobj_t *source = P_MobjById(level.resource_vents[0].source_id);
    CHECK(source && source->core.frame == 1 && P_MobjIsHidden(worker_unit));
    tick(1);
    CHECK(!P_MobjIsHidden(worker_unit) && worker_unit->harvest.cargo == 100);
    CHECK(level.resource_vents[0].amount == 25);
    CHECK(P_HasMoveOrder(worker_unit) && worker_unit->harvest.phase == HARVEST_PHASE_TO_BASE);
    bool carried = false, hidden = false;
    for (int i = 0; i < 2000 && level.player_resources[0][0] < 125; ++i) {
        tick(1);
        hidden |= !(worker_unit->traits & MF_RENDERABLE);
        carried |= worker_unit->harvest.cargo && worker_unit->core.sprite_id >= W2_TYPE_COUNT;
    }
    CHECK(hidden && carried);
    CHECK(level.player_resources[0][0] == 125);
    CHECK(!level.resource_vents[0].active && level.resource_vents[0].amount == 0);
    CHECK(worker_unit->harvest.cargo == 0);
    CHECK(!level.cell_solid[L_Index(&level, 12, 5)]);
    CHECK(P_MobjIsHidden(worker_unit) && worker_unit->core.tics == 150);
    tick(175);
    CHECK(worker_unit->traits & MF_RENDERABLE);
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_NONE);
    return 0;
}

static int test_lumber(void) {
    fixture(false);
    grove();
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(12.5, 10.5)));
    for (int i = 0; i < 2000 && !worker_unit->w2.chops; ++i) {
        tick(1);
    }
    CHECK(worker_unit->w2.chops == 1 && worker_unit->harvest.cargo == 2);
    tick(48 * 24);
    CHECK(worker_unit->w2.chops == 49 && worker_unit->harvest.cargo == 98);
    CHECK(level.resource_vents[0].amount == 2 && !level.player_resources[0][1]);
    for (int i = 0; i < 5000 && level.player_resources[0][1] < 200; ++i) tick(1);
    CHECK(level.player_resources[0][1] == 200);
    CHECK(!level.cell_terrain[L_Index(&level, 12, 10)]);
    CHECK(!level.blocked[L_Index(&level, 12, 10)]);
    CHECK(level.tile_ids[L_Index(&level, 12, 10)] == W2_TILE_LOOKUP);
    return 0;
}

static int test_orders(void) {
    fixture(false);
    mine(1000);
    tree((ivec2_t){12, 10});
    worker_unit->harvest.cargo = 40;
    worker_unit->harvest.resource_type = 1;
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(13.5, 6.5)));
    CHECK(worker_unit->harvest.resource_type == 1);
    for (int i = 0; i < 1500 && !level.player_resources[0][1]; ++i) tick(1);
    CHECK(level.player_resources[0][1] == 40 && !level.player_resources[0][0]);
    for (int i = 0; i < 1500 && worker_unit->harvest.phase != HARVEST_PHASE_MINING; ++i) tick(1);
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_MINING);
    ticcmd_t invalid = {.order = TC_MOVE, .count = 1, .units = {worker_unit->id},
                       .position = {-FIXED_ONE, -FIXED_ONE, 0}};
    G_RunTiccmd(0, &invalid);
    CHECK(!(worker_unit->traits & MF_RENDERABLE));
    ticcmd_t stop = {.order = TC_STOP, .count = 1, .units = {worker_unit->id}};
    G_RunTiccmd(0, &stop);
    CHECK(worker_unit->traits & MF_RENDERABLE);
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_NONE && !worker_unit->harvest.cargo && level.resource_vents[0].amount == 1000);
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(13.5, 6.5)));
    for (int i = 0; i < 500 && !worker_unit->harvest.cargo; ++i) {
        tick(1);
    }
    CHECK(worker_unit->harvest.cargo == 100);
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(12.5, 10.5)));
    for (int i = 0; i < 1000 && !worker_unit->w2.chops; ++i) {
        tick(1);
    }
    CHECK(level.player_resources[0][0] == 100 && worker_unit->w2.chops == 1);
    G_RunTiccmd(0, &stop);
    CHECK(worker_unit->w2.chops == 0);
    worker_unit->harvest.cargo = 20;
    worker_unit->harvest.resource_type = 0;
    ticcmd_t goods = {.order = TC_RETURN_GOODS, .count = 1, .units = {worker_unit->id}};
    G_RunTiccmd(0, &goods);
    for (int i = 0; i < 1500 && level.player_resources[0][0] < 120; ++i) {
        tick(1);
    }
    CHECK(level.player_resources[0][0] == 120);
    return 0;
}

static int test_recovery(void) {
    fixture(false);
    mine(200);
    mobj_t *hall = (mobj_t *)thinkercap.next;
    hall->owner = 1; /* Another player's hall must not accept our cargo. */
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(13.5, 6.5)));
    tick(1000);
    CHECK(worker_unit->harvest.cargo == 100);
    CHECK(level.player_resources[0][0] == 0 && level.player_resources[1][0] == 0);
    CHECK(worker_unit->traits & MF_RENDERABLE);
    hall->owner = 0;
    for (int i = 0; i < 1500 && !level.player_resources[0][0]; ++i) tick(1);
    CHECK(level.player_resources[0][0] == 100);
    /* a depot lost after accepting the cargo must not credit it a second time */
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_UNLOADING && worker_unit->harvest.cargo == 0);
    P_RemoveMobj(hall);
    tick(200);
    CHECK(level.player_resources[0][0] == 100 && worker_unit->harvest.base == NULL);
    CHECK(worker_unit->traits & MF_RENDERABLE);
    hall = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(5, 5), 0), 75);
    hall->owner = 0;
    for (int i = 0; i < 1500 && level.player_resources[0][0] < 200; ++i) tick(1);
    CHECK(level.player_resources[0][0] == 200);
    return 0;
}

static int test_competition(void) {
    fixture(false);
    grove();
    mobj_t *second = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(10.5, 11.5), 0), 3);
    second->owner = 0;
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(12.5, 10.5)));
    CHECK(W2_HarvestOrder(second, FIXED2_LIT(12.5, 10.5)));
    P_SetMobjState(worker_unit, gameinfo->mobjinfo[3].spawnstate);
    P_SetMobjState(second, gameinfo->mobjinfo[3].spawnstate);
    worker_unit->harvest.phase = second->harvest.phase = HARVEST_PHASE_MINING;
    worker_unit->w2.chops      = 49;
    worker_unit->harvest.cargo = 98;
    level.resource_vents[0].amount = 2;
    CHECK(W2_TickHarvest(worker_unit));
    W2_TickHarvest(second);
    CHECK(worker_unit->harvest.cargo == 100 && second->harvest.cargo == 0);
    CHECK(second->w2.chops == 0 && second->harvest.target == 1);
    return 0;
}

/* simulate a failed route to an active tree in a crowded lane */
static int test_lumber_detour(void) {
    fixture(false);
    grove();
    tree((ivec2_t){20, 7});
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(20.5, 7.5)) && worker_unit->harvest.target == 4);
    P_ClearMove(worker_unit);
    worker_unit->movement.order_arrived = false;
    W2_TickHarvest(worker_unit);
    CHECK(worker_unit->harvest.target >= 0 && worker_unit->harvest.target < 4 && P_HasMoveOrder(worker_unit));
    for (int i = 0; i < 3000 && !level.player_resources[0][1]; ++i) {
        tick(1);
    }
    CHECK(level.player_resources[0][1] == 100 && level.resource_vents[4].active);

    fixture(true);
    tree((ivec2_t){20, 7});
    CHECK(W2_HarvestOrder(worker_unit, FIXED2_LIT(20.5, 7.5)));
    P_ClearMove(worker_unit);
    worker_unit->movement.order_arrived = false;
    W2_TickHarvest(worker_unit);
    CHECK(!worker_unit->harvest.target && worker_unit->harvest.phase == HARVEST_PHASE_TO_MINE && P_HasMoveOrder(worker_unit));
    return 0;
}

static int test_mining_group(void) {
    fixture(false);
    mine(1000);
    mobj_t *units[3] = {worker_unit};
    for (int i = 1; i < 3; ++i) {
        units[i] = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(9.5f, 7.5f + i), 0), 3);
        units[i]->owner = 0;
    }
    CHECK(P_HarvestUnitsAt(&level, units, 3, FIXED2_LIT(13.5, 6.5), false));
    for (int i = 0; i < 6000 && level.player_resources[0][0] < 1000; ++i) tick(1);
    CHECK(level.player_resources[0][0] == 1000);
    tick(175);
    for (int i = 0; i < 3; ++i)
        CHECK(units[i]->harvest.cargo == 0 && (units[i]->traits & MF_RENDERABLE));
    fixture(false);
    mine(1000);
    for (int y = 0; y < level.height; ++y)
        level.cell_solid[L_Index(&level, 11, y)] = level.blocked[L_Index(&level, 11, y)] = 1;
    CHECK(!W2_HarvestOrder(worker_unit, FIXED2_LIT(13.5, 6.5)));
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_NONE);
    return 0;
}

static int test_income_and_training(void) {
    fixture(false);
    mobj_t *keep = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20, 15), 0), 89);
    keep->owner = 0;
    mobj_t *mill = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20, 10), 0), 77);
    mill->owner = 0;
    CHECK(W2_ResourceIncome(0, 0) == 110 && W2_ResourceIncome(0, 1) == 125);
    worker_unit->harvest.cargo = 100;
    worker_unit->harvest.resource_type = 1;
    CHECK(W2_ReturnGoods(worker_unit));
    CHECK(worker_unit->harvest.base->type_id == 75); /* Bonus applies at the nearer hall. */
    for (int i = 0; i < 1500 && !level.player_resources[0][1]; ++i) tick(1);
    CHECK(level.player_resources[0][1] == 125);
    P_RemoveMobj(keep);
    P_RemoveMobj(mill);
    CHECK(W2_ResourceIncome(0, 0) == 100 && W2_ResourceIncome(0, 1) == 100);
    mill = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20, 10), 0), MT_ELVEN_LUMBER_MILL);
    mill->owner = 0;
    mobj_t *barracks = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20, 5), 0), 61);
    barracks->owner = 0;
    P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14, 14), 0), MT_FARM)->owner = 0;
    const StaticProductDefinition *archer = G_ModelProductByUIId(NULL, 5);
    level.player_resources[0][0] = 1000;
    level.player_resources[0][1] = 49;
    CHECK(!G_PlayerBuildProduct(barracks, archer));
    CHECK(level.player_resources[0][0] == 1000 && level.player_resources[0][1] == 49);
    level.player_resources[0][0] = 400;
    level.player_resources[0][1] = 100;
    CHECK(!G_PlayerBuildProduct(barracks, archer));
    CHECK(level.player_resources[0][0] == 400 && level.player_resources[0][1] == 100);
    level.player_resources[0][0] = 500;
    ticcmd_t train = {.order = TC_BUILD, .product = 5, .count = 1, .units = {barracks->id}};
    G_RunTiccmd(0, &train);
    CHECK(level.player_resources[0][0] == 0 && level.player_resources[0][1] == 50);
    CHECK(barracks->production && barracks->production->queue_count == 1);
    return 0;
}

/* the mine sprite may be picked outside its footprint. Keep its ID for
 * the worker, dispatch the other group member as a walker and let the
 * player choose a depot farther away than the automatic one. */
static int test_context(void) {
    fixture(false);
    mine(500);
    mobj_t  *source = P_MobjById(level.resource_vents[0].source_id);
    mobj_t  *guard  = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(8.5, 9.5), 0), MT_FOOTMAN);
    mobj_t  *depot  = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(19, 14),   0), MT_TOWN_HALL);
    CHECK(source && guard && depot);
    w2_mark_footprint(17, 12, (isize2_t){4, 4});
    ticcmd_t click = {.order = TC_ORDER, .count = 2, .units = {worker_unit->id, guard->id}, .target = source->id, .position = fixed3_from_fixed2(FIXED2_LIT(13.5, 4.5), 0)};
    G_RunTiccmd(0, &click);
    CHECK(worker_unit->harvest.phase == HARVEST_PHASE_TO_MINE);
    CHECK(P_HasMoveOrder(guard) && guard->move_only && !guard->attack.target);
    for (int i = 0; i < 600 && worker_unit->harvest.phase != HARVEST_PHASE_TO_BASE; ++i) {
        tick(1);
    }
    CHECK(worker_unit->harvest.cargo == 100 && worker_unit->harvest.base && worker_unit->harvest.base != depot);
    click.count    = 1;
    click.target   = depot->id;
    click.position = depot->core.position;
    G_RunTiccmd(0, &click);
    CHECK(worker_unit->harvest.base == depot && worker_unit->harvest.phase == HARVEST_PHASE_TO_BASE);
    for (int i = 0; i < 800 && worker_unit->harvest.cargo; ++i) {
        tick(1);
    }
    CHECK(level.player_resources[0][0] == 100 && worker_unit->harvest.base == depot);
    tick(175);
    depot->hp -= 10;
    G_RunTiccmd(0, &click);
    CHECK(worker_unit->w2.repair.target == depot->id && !worker_unit->harvest.phase);
    return 0;
}

/* 0x30e64 chooses an eligible drop-off using tile distance, the class of
 * the cargo and the native region. The closest site is still unfinished. */
static int test_depots(void) {
    static const uint32_t expected[] = {0xdd1dbcf9, 0x48f1a219, 0x88f289e2, 0x150d94c5, 0x3fa9f0d2, 0x4ccd3a3d};
    static const ivec2_t  sites[]    = {{9, 13}, {37, 42}, {43, 9}, {25, 24}};
    for (int k = 0; k < 6; ++k) {
        P_FreeLevel(&level);
        P_InitThinkers();
        G_InitGame();
        level.width = level.height = 64;
        uint16_t regions[64 * 64] = {0};
        w2_pud_t pud              = {.regions = regions};
        bool     oil              = k % 3 == 2;
        int      types[]          = {oil ? MT_HUMAN_SHIPYARD : MT_TOWN_HALL, oil ? MT_HUMAN_REFINERY : MT_ELVEN_LUMBER_MILL, oil ? MT_HUMAN_SHIPYARD : MT_KEEP, oil ? MT_HUMAN_REFINERY : MT_TOWN_HALL};
        mobj_t  *stores[4]        = {0};
        level.native_data = &pud;
        for (int i = 0; i < 4; ++i) {
            stores[i] = P_SpawnMobj(fixed3_from_fixed2(P_BuildingPosition(types[i], sites[i]), 0), types[i]);
            CHECK(stores[i]);
        }
        stores[3]->w2.build_left_tics = 1;
        mobj_t *unit = P_SpawnMobj(fixed3_zero(), oil ? MT_HUMAN_OIL_TANKER : MT_PEASANT);
        CHECK(unit);
        unit->harvest.resource_type = k % 3;
        for (int i = 0; i < 64 * 64; ++i) {
            regions[i] = k < 3 ? 0 : (i % 64 >= 24) + 2 * (i / 64 >= 43);
        }
        uint32_t digest = UINT32_C(2166136261);
        for (int i = 0; i < 64 * 64; ++i) {
            irect_t       origin = {i % 64, i / 64, 1, 1};
            const mobj_t *store  = w2_depot(unit, NULL, origin, NULL);
            int           id     = 0;
            for (int j = 0; j < 4; ++j) {
                if (store == stores[j]) {
                    id = j + 1;
                }
            }
            digest = (digest ^ id) * UINT32_C(16777619);
        }
        printf("CD depot case %d, digest %08x\n", k, digest);
        CHECK(digest == expected[k]);
        level.native_data = NULL;
    }
    return 0;
}

/* 0x2fde0, orders 23 and 24. Disturb the final position by a fraction
 * of a tile to exercise the continuous movement used by open-rts. */
static int test_work_range(void) {
    static const int      actors[]   = {MT_PEASANT, MT_PEON, MT_PEASANT, MT_PEON, MT_HUMAN_OIL_TANKER, MT_ORC_OIL_TANKER, MT_HUMAN_OIL_TANKER, MT_ORC_OIL_TANKER};
    static const int      targets[]  = {MT_GOLD_MINE, MT_GOLD_MINE, MT_TOWN_HALL, MT_TROLL_LUMBER_MILL, MT_HUMAN_OIL_PLATFORM, MT_ORC_OIL_PLATFORM, MT_HUMAN_SHIPYARD, MT_ORC_REFINERY};
    static const uint32_t expected[] = {0x013bbd1e, 0x013bbd1e, 0x50ca16c1, 0x013bbd1e, 0xd6b98af2, 0xd6b98af2, 0xd6b98af2, 0xd6b98af2};
    fixture(false);
    level.speeds->class_count  = 3;
    level.speeds->footprint[2] = 2;
    for (int k = 0; k < 8; ++k) {
        isize2_t foot   = mobjinfo[targets[k]].w2.footprint;
        irect_t  area   = {16, 16, foot.w, foot.h};
        mobj_t  *unit   = P_SpawnMobj(fixed3_zero(), actors[k]);
        uint32_t digest = UINT32_C(2166136261);
        CHECK(unit);
        for (int y = 10; y < 28; ++y) {
            for (int x = 10; x < 28; ++x) {
                fixed2_t at = P_BuildingPosition(actors[k], (ivec2_t){x, y});
                unit->core.position = fixed3_from_fixed2(fixed2_add(at, FIXED2_LIT(0.16, 0.12)), 0);
                digest = (digest ^ w2_work_range(unit, area)) * UINT32_C(16777619);
            }
        }
        printf("CD harvest reach %d, digest %08x\n", k, digest);
        CHECK(digest == expected[k]);
    }
    return 0;
}

/* 0x441f8 reads the next destination when selecting the first side
 * and direction of the exit search. Block successive choices in order. */
static int test_exit_order(void) {
    static const int      sites[]         = {MT_GOLD_MINE, MT_TOWN_HALL, MT_HUMAN_SHIPYARD};
    static const int      sizes[]         = {161, 129, 32};
    static const int      targets[]       = {20, 29, 40};
    static const uint32_t expected[][9]   = {
        {0xc07e5629, 0x6b25b7e6, 0x77ea9143, 0xc07e5629, 0x6b25b7e6, 0x77ea9143, 0x2d4a5629, 0x6c93b7e6, 0x415e9143},
        {0xa1afc49a, 0x7f725413, 0xaa36718f, 0xa1afc49a, 0x7f725413, 0xaa36718f, 0x9822c49a, 0x71995413, 0xc3c1718f},
        {0x0815b615, 0x00397b45, 0x03441735, 0x0815b615, 0x00397b45, 0x03441735, 0xe73db615, 0x6fcd7b45, 0x27d81735}
    };
    for (int k = 0; k < 3; ++k) {
        P_FreeLevel(&level);
        P_InitThinkers();
        G_InitGame();
        level.width  = level.height = 64;
        level.cell_solid   = calloc(64 * 64, 1);
        level.cell_terrain = calloc(64 * 64, 1);
        level.speeds       = calloc(1, sizeof(*level.speeds));
        CHECK(level.cell_solid && level.cell_terrain && level.speeds);
        level.speeds->class_count   = 3;
        level.speeds->terrain[1][0] = 100;
        level.speeds->terrain[2][1] = 100;
        memset(level.cell_terrain, k == 2, 64 * 64);
        fixed2_t here = P_BuildingPosition(sites[k], (ivec2_t){28, 28});
        mobj_t  *site = P_SpawnMobj(fixed3_from_fixed2(here, 0), sites[k]);
        mobj_t  *unit = P_SpawnMobj(fixed3_zero(), k == 2 ? MT_HUMAN_OIL_TANKER : MT_PEASANT);
        CHECK(site && unit);
        for (int d = 0; d < 9; ++d) {
            ivec2_t  toward = {targets[d % 3], targets[d / 3]};
            fixed2_t at     = {0};
            int      count  = 0;
            uint32_t digest = UINT32_C(2166136261);
            memset(level.cell_solid, 0, 64 * 64);
            while (w2_exit_toward(unit, site, toward, &at)) {
                int x = fixed_floor_int(at.x) - (k == 2);
                int y = fixed_floor_int(at.y) - (k == 2);
                CHECK(++count <= sizes[k] && L_Contains(&level, x, y));
                digest = (digest ^ (x | y << 16)) * UINT32_C(16777619);
                level.cell_solid[L_Index(&level, x, y)] = 1;
            }
            CHECK(digest == expected[k][d] && count == sizes[k]);
        }
    }
    puts("PASS: CD work exits, 27 directional sequences");
    return 0;
}

int        main(void) {
    RTS_RUN(test_exit_order());
    RTS_RUN(test_depots());
    RTS_RUN(test_work_range());
    RTS_RUN(test_gold(false));
    RTS_RUN(test_gold(true));
    RTS_RUN(test_lumber());
    RTS_RUN(test_orders());
    RTS_RUN(test_recovery());
    RTS_RUN(test_competition());
    RTS_RUN(test_lumber_detour());
    RTS_RUN(test_mining_group());
    RTS_RUN(test_context());
    RTS_RUN(test_income_and_training());
    P_FreeLevel(&level);
    puts("PASS: gold/lumber, depletion, orders, depot recovery, tree competition, income and training");
    return 0;
}
