#include "t_local.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II transports", #c)

static mobj_t *spawn(int type, fixed2_t at, int owner, uint8_t allegiance) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), type);
    assert(unit);
    unit->owner = unit->team = owner;
    unit->allegiance = allegiance;
    unit->traits |= MF_NOAUTOTARGET;
    return unit;
}

/* land through x = 9, coast at x = 10 and water beyond it */
static void    fixture(void) {
    P_FreeLevel(&level); P_InitThinkers(); G_InitGame();
    consoleplayer = 0; leveltime = 1;
    level.width = level.height = 64;
    level.tile_ids     = calloc(64 * 64, sizeof(*level.tile_ids));
    level.blocked      = calloc(64 * 64, 1);
    level.cell_solid   = calloc(64 * 64, 1);
    level.cell_terrain = calloc(64 * 64, 1);
    level.speeds       = calloc(1, sizeof(*level.speeds));
    level.speeds->class_count = 5;
    level.speeds->terrain[1][0] = 100;
    level.speeds->terrain[2][1] = 100;
    level.speeds->terrain[4][1] = level.speeds->terrain[4][3] = 100;
    level.speeds->footprint[2] = level.speeds->footprint[4] = 2;
    for (int y = 0; y < level.height; ++y) {
        for (int x = 10; x < level.width; ++x) {
            level.cell_terrain[L_Index(&level, x, y)] = x == 10 ? 3 : 1;
            level.blocked[L_Index(&level, x, y)]      = 1;
        }
    }
    for (int r = 0; r < 3; ++r) {
        level.player_resources[0][r] = 10000;
    }
}

/* compare every cell of eight coastlines with the inland transport
 * click correction at 0x3085c, in row order from (0,0) to (63,63) */
static int     shores(void) {
    static const uint32_t expected[] = {0xa3ec55c5, 0xd10d637f, 0xc6353c45, 0x4b978ee9, 0xf424d82d, 0xee9ad693, 0x776f58a4, 0x50319dfa};
    fixture();
    uint16_t regions[64 * 64] = {0};
    w2_pud_t pud              = {.regions = regions};
    level.native_data = &pud;
    mobj_t *ship = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(33, 33), 0, ALLEGIANCE_PLAYER);
    int     hits = 0;
    for (int mode = 0; mode < 8; ++mode) {
        uint32_t hash = UINT32_C(2166136261);
        for (int i = 0; i < 64 * 64; ++i) {
            int x    = mode & 1 ? i / 64 : i % 64;
            int y    = mode & 1 ? i % 64 : i / 64;
            int east = mode & 2 ? 63 - x : x;
            int edge = 18 + (mode & 4 ? (y / 4) & 3 : 0);
            regions[i]            = east <= edge ? 0x4000 : 0;
            level.cell_terrain[i] = east < edge ? 0 : east == edge ? 3 : 1;
        }
        for (int i = 0; i < 64 * 64; ++i) {
            if (level.cell_terrain[i] != 0) {
                continue;
            }
            ivec2_t hit = w2_landing_cell(ship, (ivec2_t){i % 64, i / 64});
            hash = (hash ^ (hit.x | hit.y << 16)) * UINT32_C(16777619);
            ++hits;
        }
        printf("CD shoreline %d, digest %08x\n", mode, hash);
        CHECK(hash == expected[mode]);
    }
    CHECK(hits == 9600);
    level.native_data = NULL;
    P_FreeLevel(&level);
    return 0;
}

/* block each accepted anchor in turn and compare the entire search
 * order with 0x43b50 for a ship, a hall and three smaller producers */
static int     exits(void) {
    static const struct {
        int      source;
        int      type;
        int      count;
        uint32_t digest;
    } cases[] = {
        {MT_HUMAN_TRANSPORT, MT_FOOTMAN,         49, 0xda354f47},
        {MT_TOWN_HALL,       MT_PEASANT,        129, 0xa1afc49a},
        {MT_HUMAN_BARRACKS,  MT_FOOTMAN,        161, 0xc07e5629},
        {MT_GRYPHON_AVIARY,  MT_GRYPHON_RIDER,   32, 0x0815b615},
        {MT_HUMAN_SHIPYARD,  MT_HUMAN_DESTROYER, 32, 0x0815b615}
    };
    for (int i = 0; i < 5; ++i) {
        fixture();
        int      size    = mobjinfo[cases[i].source].w2.footprint.w;
        mobj_t  *source  = spawn(cases[i].source, FIXED2_LIT(28 + size * 0.5, 28 + size * 0.5), 0, ALLEGIANCE_PLAYER);
        mobj_t  *unit    = spawn(cases[i].type, FIXED2_LIT(1, 1), 0, ALLEGIANCE_PLAYER);
        int      wide    = mobjinfo[unit->type_id].w2.domain != W2_DOMAIN_LAND;
        int      count   = 0;
        uint32_t hash    = UINT32_C(2166136261);
        fixed2_t at      = {0};
        memset(level.cell_terrain, i == 4, 64 * 64);
        if (!i) {
            level.cell_terrain[L_Index(&level, 28, 28)] = 3;
        }
        while (W2_ExitPoint(unit, source, &at)) {
            int x = fixed_floor_int(at.x) - wide;
            int y = fixed_floor_int(at.y) - wide;
            CHECK(++count <= cases[i].count && L_Contains(&level, x, y));
            hash = (hash ^ (x | y << 16)) * UINT32_C(16777619);
            if (unit->traits & MF_FLY) {
                spawn(cases[i].type, at, 0, ALLEGIANCE_PLAYER);
            } else {
                level.cell_solid[L_Index(&level, x, y)] = 1;
            }
        }
        printf("CD exit %d, %d anchors, digest %08x\n", i, count, hash);
        CHECK(count == cases[i].count && hash == cases[i].digest);
        P_FreeLevel(&level);
    }
    return 0;
}

static int     aboard(const mobj_t *ship, uint32_t *ids) {
    return W2_PassengerIds(ship, ids, 9);
}

static bool    in_list(uint32_t id, const uint32_t *ids, int count) {
    for (int i = 0; i < count; ++i) if (ids[i] == id) return true;
    return false;
}

/* both races have six land seats on the ship. The two scouts have none. */
static int     unload_one(bool orc) {
    fixture();
    int      type          = orc ? MT_GRUNT : MT_FOOTMAN;
    mobj_t  *ship          = spawn(orc ? MT_ORC_TRANSPORT : MT_HUMAN_TRANSPORT, FIXED2_LIT(11,  13),   0, ALLEGIANCE_PLAYER);
    mobj_t  *scout         = spawn(orc ? MT_ZEPPELIN      : MT_FLYING_MACHINE,  FIXED2_LIT(9.5, 12.5), 0, ALLEGIANCE_PLAYER);
    mobj_t  *passengers[6] = {0};
    ticcmd_t board         = {.order = TC_BOARD, .count = 6, .target = scout->id};
    CHECK(P_CheckPosition(&level, ship, FIXED2_LIT(11, 13)));
    CHECK(P_IsTransport(ship) && !P_IsTransport(scout) && !W2_BoardOrder(scout, ship));
    for (int i = 0; i < 6; ++i) {
        passengers[i]  = spawn(type, FIXED2_LIT(9.5, 12.5), 0, ALLEGIANCE_PLAYER);
        board.units[i] = passengers[i]->id;
    }
    G_RunTiccmd(0, &board);
    for (int i = 0; i < 6; ++i) {
        CHECK(!passengers[i]->transport.carrier);
    }
    board.target = ship->id;
    G_RunTiccmd(0, &board);
    P_Ticker();
    mobj_t *spare = spawn(type, FIXED2_LIT(9.5, 12.5), 0, ALLEGIANCE_PLAYER);
    CHECK(!W2_BoardOrder(spare, ship));
    uint32_t ids[9];
    CHECK(aboard(ship, ids) == 6);

    /* refuse a foreign ID, unload one passenger, then the remaining five */
    ticcmd_t unload = {.order = TC_UNLOAD, .count = 1, .units = {ship->id}, .target = spare->id, .position = ship->core.position};
    G_RunTiccmd(0, &unload);
    for (int i = 0; i < 10; ++i) {
        P_Ticker();
    }
    CHECK(aboard(ship, ids) == 6 && !spare->transport.boarded);

    mobj_t *chosen = passengers[2];
    unload.target = chosen->id;
    G_RunTiccmd(0, &unload);
    for (int i = 0; i < 40; ++i) {
        P_Ticker();
    }
    CHECK(!chosen->transport.boarded && !chosen->transport.carrier && !(chosen->traits & MF_NOBLOCKMAP) && P_MobjById(unload.target) == chosen);
    CHECK(!ship->transport.unloading && ship->transport.unload_one == 0);
    CHECK(aboard(ship, ids) == 5 && !in_list(unload.target, ids, 5));
    for (int i = 0; i < 6; ++i) {
        if (i != 2) {
            CHECK(passengers[i]->transport.boarded && passengers[i]->transport.carrier == ship->id);
        }
    }
    CHECK(P_CheckPosition(&level, chosen, fixed3_xy(chosen->core.position)));
    unload.target = 0;
    G_RunTiccmd(0, &unload);
    for (int i = 0; i < 40 && ship->transport.unloading; ++i) {
        P_Ticker();
    }
    CHECK(!aboard(ship, ids) && !ship->transport.unloading);
    P_FreeLevel(&level);
    return 0;
}

/* Unload all empties a ship whose passengers all find a bay: the west coast
 * offers four landing cells beside a 2x2 hull. */
static int     unload_all(void) {
    fixture();
    mobj_t *passengers[4];
    mobj_t *ship = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(11, 13), 0, ALLEGIANCE_PLAYER);
    CHECK(P_CheckPosition(&level, ship, FIXED2_LIT(11, 13)));
    for (int i = 0; i < 4; ++i) {
        passengers[i] = spawn(MT_FOOTMAN, FIXED2_LIT(9.5, 12.5), 0, ALLEGIANCE_PLAYER);
        CHECK(W2_BoardOrder(passengers[i], ship));
    }
    P_Ticker();
    uint32_t ids[9];
    CHECK(aboard(ship, ids) == 4);
    ticcmd_t all = {.order = TC_UNLOAD, .count = 1, .units = {ship->id},
        .position = fixed3_from_fixed2(fixed3_xy(ship->core.position), 0)};
    G_RunTiccmd(0, &all);
    for (int i = 0; i < 40; ++i) P_Ticker();
    CHECK(aboard(ship, ids) == 0 && !ship->transport.unloading && ship->transport.unload_one == 0);
    for (int i = 0; i < 4; ++i) CHECK(!passengers[i]->transport.boarded && !passengers[i]->transport.carrier);
    P_FreeLevel(&level);
    return 0;
}

/* The status row lists a selected transport's passengers as targets, one
 * unit each; the command card keeps its unload-all button. */
static int     status_row(void) {
    fixture();
    mobj_t *passengers[3];
    mobj_t *ship = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(11, 13), 0, ALLEGIANCE_PLAYER);
    CHECK(P_CheckPosition(&level, ship, FIXED2_LIT(11, 13)));
    for (int i = 0; i < 3; ++i) {
        passengers[i] = spawn(MT_FOOTMAN, FIXED2_LIT(9.5, 12.5), 0, ALLEGIANCE_PLAYER);
        CHECK(W2_BoardOrder(passengers[i], ship));
    }
    P_Ticker();
    P_MobjSetSelected(ship, true);
    mobj_t *selected[] = {ship};
    hudview = (hudview_t){.units = selected, .unit_count = 1};
    app_t app = {.win = {640, 480}, .cell = {32, 32}};
    menu_t *menu = G_InitHUD(&app, "data/WAR2");
    CHECK(menu && menu->refresh);
    menu->refresh(menu);
    int rows = 0, all = 0;
    for (int i = 0; i < menu->numitems; ++i) {
        const menuitem_t *item = &menu->items[i];
        if (!item->tooltip || !item->visible) continue;
        if (!strcmp(item->tooltip, "Unload")) ++all;
        else if (!strncmp(item->tooltip, "Unload ", 7) && item->enabled) ++rows;
    }
    CHECK(rows == 3 && all == 1);
    /* With no passengers left the row is empty again. */
    for (int i = 0; i < 3; ++i) P_RemoveMobj(passengers[i]);
    menu->refresh(menu);
    rows = 0;
    for (int i = 0; i < menu->numitems; ++i)
        if (menu->items[i].tooltip && menu->items[i].visible && !strncmp(menu->items[i].tooltip, "Unload ", 7)) ++rows;
    CHECK(rows == 0);
    hudview = (hudview_t){0};
    P_FreeLevel(&level);
    return 0;
}

/* Allied owners board an allied transport; enemies are refused. */
static int     allies(void) {
    fixture();
    mobj_t *ship = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(11, 13), 0, ALLEGIANCE_PLAYER);
    CHECK(P_CheckPosition(&level, ship, FIXED2_LIT(11, 13)));
    mobj_t *ally = spawn(MT_FOOTMAN, FIXED2_LIT(9.5, 12.5), 1, ALLEGIANCE_ALLIED);
    mobj_t *enemy = spawn(MT_FOOTMAN, FIXED2_LIT(9.5, 12.5), 2, ALLEGIANCE_ENEMY);
    CHECK(!W2_BoardOrder(enemy, ship));
    /* The ally is commanded by its own player, so the order travels as player 1. */
    ticcmd_t board = {.order = TC_BOARD, .count = 1, .units = {ally->id}, .target = ship->id};
    G_RunTiccmd(1, &board);
    P_Ticker();
    uint32_t ids[9];
    CHECK(ally->transport.boarded && ally->transport.carrier == ship->id && !enemy->transport.boarded);
    CHECK(aboard(ship, ids) == 1 && ids[0] == ally->id);
    mobj_t  *footman = spawn(MT_FOOTMAN, FIXED2_LIT(9.5, 12.5), 0, ALLEGIANCE_PLAYER);
    ticcmd_t click   = {.order = TC_ORDER, .count = 1, .units = {footman->id}, .target = ship->id, .position = ship->core.position};
    G_RunTiccmd(0, &click);
    P_Ticker();
    CHECK(footman->transport.boarded && footman->transport.carrier == ship->id && aboard(ship, ids) == 2);
    P_FreeLevel(&level);
    return 0;
}

/* a request made before the transport is docked must survive the approach */
static int     pickup(void) {
    for (int mode = 0; mode < 3; ++mode) {
        fixture();
        mobj_t  *ship = spawn(MT_ORC_TRANSPORT, FIXED2_LIT(32,   18),   0, ALLEGIANCE_PLAYER);
        mobj_t  *one  = spawn(MT_DEATH_KNIGHT,  FIXED2_LIT( 3.5,  8.5), 0, ALLEGIANCE_PLAYER);
        mobj_t  *two  = spawn(MT_OGRE_MAGE,     FIXED2_LIT( 4.5,  9.5), 0, ALLEGIANCE_PLAYER);
        bool     call = mode == 2;
        mobj_t  *goal = call ? one : ship;
        ticcmd_t cmd  = {.order = mode ? TC_ORDER : TC_BOARD, .count = call ? 1 : 2, .units = {call ? ship->id : one->id, two->id}, .target = goal->id, .position = goal->core.position};
        G_RunTiccmd(0, &cmd);
        CHECK(one->transport.carrier == ship->id && P_HasMoveOrder(ship));
        int seats = call ? 1 : 2;
        for (int t = 0; t < 1800 && P_PassengerCount(ship) < seats; ++t) {
            P_Ticker();
        }
        CHECK(one->transport.boarded && two->transport.boarded == !call && P_PassengerCount(ship) == seats);
        CHECK(!P_HasMoveOrder(ship) && P_MobjCells(ship).x == 10);
    }
    return 0;
}

/* sample 0x21a30 around a ship anchored at (28,28) */
static int     boarding_range(void) {
    fixture();
    mobj_t  *ship = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(29, 29), 0, ALLEGIANCE_PLAYER);
    uint32_t hash = UINT32_C(2166136261);
    for (int i = 0; i < 81; ++i) {
        mobj_t *unit = spawn(MT_FOOTMAN, FIXED2_LIT(24.5 + i % 9, 24.5 + i / 9), 0, ALLEGIANCE_PLAYER);
        CHECK(W2_BoardOrder(unit, ship));
        P_TickTransport(unit);
        hash = (hash ^ unit->transport.boarded) * UINT32_C(16777619);
        P_RemoveMobj(unit);
    }
    CHECK(hash == 0xc841b2c4);
    mobj_t *unit = spawn(MT_FOOTMAN, FIXED2_LIT(27.5, 28.5), 0, ALLEGIANCE_PLAYER);
    CHECK(P_MoveUnitTo(&level, ship, FIXED2_LIT(22, 23)));
    CHECK(W2_BoardOrder(unit, ship));
    P_TickTransport(unit);
    CHECK(!unit->transport.boarded && unit->transport.carrier == ship->id);
    P_ClearMove(ship);
    CHECK(P_TickTransport(unit) && unit->transport.boarded);
    P_FreeLevel(&level);
    return 0;
}

/* 0x43d54 fills the vacant second slot, 0x21cd8 unloads in reverse.
 * Compare the passenger positions after disembarking actor two alone. */
static int     boarding_order(void) {
    fixture();
    for (int y = 0; y < level.height; ++y) {
        for (int x = 10; x <= 28; ++x) {
            level.cell_terrain[L_Index(&level, x, y)] = x == 28 ? 3 : 0;
            level.blocked[L_Index(&level, x, y)]      = x == 28;
        }
    }
    static const int     order[] = {4, 2, 6, 1, 3, 5};
    static const ivec2_t exit[]  = {{26, 30}, {26, 29}, {26, 28}, {26, 27}, {27, 27}, {27, 29}};
    mobj_t  *ship     = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(29, 29), 0, ALLEGIANCE_PLAYER);
    mobj_t  *group[8] = {0};
    uint32_t ids[6]   = {0};
    for (int i = 1; i < 7; ++i) {
        group[i] = spawn(MT_FOOTMAN, FIXED2_LIT(27.5, 28.5), 0, ALLEGIANCE_PLAYER);
    }
    for (int i = 0; i < 6; ++i) {
        CHECK(W2_BoardOrder(group[order[i]], ship));
        P_Ticker();
        CHECK(aboard(ship, ids) == i + 1 && ids[i] == group[order[i]]->id);
    }
    mobj_t *worker = spawn(MT_PEASANT, FIXED2_LIT(27.5, 29.5), 0, ALLEGIANCE_PLAYER);
    worker->w2.stand_ground = true;
    ticcmd_t full = {.order = TC_ORDER, .count = 1, .units = {worker->id}, .target = ship->id, .position = ship->core.position};
    G_RunTiccmd(0, &full);
    CHECK(worker->w2.stand_ground && !worker->transport.carrier);
    CHECK(W2_UnloadPassengerOrder(ship, group[2]->id, fixed3_xy(ship->core.position)));
    for (int t = 0; t < 40 && ship->transport.unloading; ++t) {
        P_Ticker();
    }
    CHECK(aboard(ship, ids) == 5 && !group[2]->w2.seat);
    CHECK(ivec2_equal(fixed2_cell(fixed3_xy(group[2]->core.position)), (ivec2_t){27, 28}));
    G_RunTiccmd(0, &full);
    P_Ticker();
    CHECK(aboard(ship, ids) == 6 && ids[1] == worker->id && !worker->w2.stand_ground);
    CHECK(W2_UnloadOrder(ship, fixed3_xy(ship->core.position)));
    for (int t = 0; t < 40 && ship->transport.unloading; ++t) {
        P_Ticker();
    }
    CHECK(!P_PassengerCount(ship));
    for (int i = 0; i < 6; ++i) {
        mobj_t *unit = P_MobjById(ids[i]);
        CHECK(unit && !unit->w2.seat && ivec2_equal(fixed2_cell(fixed3_xy(unit->core.position)), exit[i]));
    }
    P_FreeLevel(&level);
    return 0;
}

/* after departure, occupy the original beach. Check that the AI lands
 * a partial group, clears the shore and returns for the rest. */
static int     ferry(bool blocked) {
    fixture();
    for (int y = 0; y < level.height; ++y) {
        for (int x = 22; x < level.width; ++x) {
            level.cell_terrain[L_Index(&level, x, y)] = x == 22 ? 3 : 0;
            level.blocked[L_Index(&level, x, y)]      = x == 22;
        }
    }
    mobj_t *ship     = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(11, 13), 0, ALLEGIANCE_PLAYER);
    mobj_t *goal     = spawn(MT_PIG_FARM,        FIXED2_LIT(30, 13), 1, ALLEGIANCE_ENEMY);
    mobj_t *group[6] = {0};
    for (int i = 0; i < 6; ++i) {
        group[i] = spawn(MT_FOOTMAN, FIXED2_LIT(8.5 + i % 2, 11.5 + i / 2), 0, ALLEGIANCE_PLAYER);
        group[i]->traits &= ~MF_NOAUTOTARGET;
    }
    CHECK(w2_ai_dispatch(&level, 0, group, 6, goal) && ship->w2.ferry.phase);
    bool sailed  = false;
    bool partial = false;
    int  tic     = 0;
    for (; tic < 3000 && ship->w2.ferry.phase; ++tic) {
        if (tic % 4 == 0) {
            mobjlist_t all = P_ListMobjs();
            w2_ai_tactics(&level, 0, all.items, all.count);
            P_FreeMobjList(&all);
        }
        int aboard_now = P_PassengerCount(ship);
        if (!sailed && ship->transport.unloading) {
            CHECK(aboard_now == 6);
            sailed = true;
            if (blocked) {
                for (int y = 8; y <= 16; ++y) {
                    for (int x = 23; x < 26; ++x) {
                        spawn(MT_PEON, FIXED2_LIT(x + 0.5, y + 0.5), 1, ALLEGIANCE_ENEMY);
                    }
                }
            }
        }
        partial |= sailed && aboard_now > 0 && aboard_now < 6;
        P_Ticker();
    }
    CHECK(sailed && partial == blocked && !ship->w2.ferry.phase && !P_PassengerCount(ship));
    for (int i = 0; i < 6; ++i) {
        CHECK(!group[i]->transport.boarded && fixed_floor_int(group[i]->core.position.x) >= 23);
    }
    printf("PASS: six passengers landed on the %s shore after %d tics\n", blocked ? "contested" : "free", tic);
    P_FreeLevel(&level);
    return 0;
}

/* sail out from the EARS beach, return for a single landing and leave
 * again. The save must retain both Shift orders and the chosen seat. */
static int     resume_voyage(void) {
    enum { DURATION = 600 };
    const char *map = "data/WAR2/EARS.PUD";
    P_FreeLevel(&level);
    G_InitGame();
    P_InitThinkers();
    CHECK(G_DoLoadLevel(map, &level) && G_LoadLevelData("data/WAR2", &level) && P_InitSight());
    CHECK(P_LoadThings(map) > 0);

    mobj_t  *ship  = spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(68, 38), 0, ALLEGIANCE_PLAYER);
    uint32_t id    = ship->id;
    ticcmd_t board = {.order = TC_BOARD, .count = 6, .target = id};
    CHECK(P_CheckPosition(&level, ship, fixed3_xy(ship->core.position)));
    for (int i = 0; i < 6; ++i) {
        fixed2_t at   = fixed2_cell_center((ivec2_t){66 - i / 2, 37 + i % 2});
        mobj_t  *unit = spawn(MT_FOOTMAN, at, 0, ALLEGIANCE_PLAYER);
        CHECK(P_CheckPosition(&level, unit, at));
        board.units[i] = unit->id;
    }
    P_UpdateSight();
    G_RunTiccmd(0, &board);
    for (int t = 0; t < 300 && P_PassengerCount(ship) < 6; ++t) {
        P_Ticker();
    }
    uint32_t ids[6] = {0};
    CHECK(aboard(ship, ids) == 6);
    uint32_t chosen = ids[2];
    fixed2_t origin = fixed3_xy(ship->core.position);
    fixed2_t away   = FIXED2_LIT(76, 44);
    ticcmd_t sail   = {.order = TC_MOVE,   .count = 1, .units = {id}, .position = fixed3_from_fixed2(FIXED2_LIT(76, 38), 0)};
    ticcmd_t land   = {.order = TC_UNLOAD, .count = 1, .units = {id}, .position = fixed3_from_fixed2(origin, 0), .queued = true, .target = chosen};
    ticcmd_t leave  = {.order = TC_MOVE,   .count = 1, .units = {id}, .position = fixed3_from_fixed2(away,   0), .queued = true};
    G_RunTiccmd(0, &sail);
    for (int t = 0; t < 10; ++t) {
        P_Ticker();
    }
    CHECK(P_HasMoveOrder(ship) && !fixed2_equal(origin, fixed3_xy(ship->core.position)));
    G_RunTiccmd(0, &land);
    G_RunTiccmd(0, &leave);
    fixed2_t points[W2_ORDER_LIMIT] = {0};
    CHECK(w2_destinations(ship, points) == 3 && fixed2_equal(points[1], origin) && fixed2_equal(points[2], away));

    app_t     app              = {0};
    AiContext ai               = {0};
    hudtext_t hud              = {0};
    void     *save             = NULL;
    size_t    length           = 0;
    uint32_t  start            = G_Consistency();
    uint32_t  hashes[DURATION] = {0};
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    CHECK(G_SaveGameBlob(&save, &length, "Voyage", &app, &ai, &hud));
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            CHECK(G_LoadGameBlob(save, length, &app, &ai, &hud));
            free(save);
            ship = P_MobjById(id);
            CHECK(ship && G_Consistency() == start && aboard(ship, ids) == 6);
        }
        bool landing = false;
        bool retreat = false;
        for (int t = 0; t < DURATION; ++t) {
            P_Ticker();
            /* after leaving the queue, the same target lives on the ship */
            if (pass && !landing && ship->transport.unloading) {
                CHECK(G_SaveGameBlob(&save, &length, "Landing", &app, &ai, &hud));
                CHECK(G_LoadGameBlob(save, length, &app, &ai, &hud));
                free(save);
                ship = P_MobjById(id);
                CHECK(ship && ship->transport.unloading && P_HasMoveOrder(ship) && aboard(ship, ids) == 6);
            }
            if (ship->transport.unloading) {
                CHECK(ship->transport.unload_one == chosen);
                landing = true;
            }
            retreat |= landing && P_PassengerCount(ship) == 5 && P_HasMoveOrder(ship);
            uint32_t hash = G_Consistency();
            if (pass) {
                RTS_CHECK(hashes[t] == hash, "Warcraft II transports", M_va("tic %d, expected %08x, got %08x", t + 1, hashes[t], hash));
            } else {
                hashes[t] = hash;
            }
        }
        CHECK(landing && retreat && w2_idle(ship) && ship->movement.order_arrived && !ship->transport.unload_one);
        CHECK(ivec2_equal(fixed2_foot_origin_cell(fixed3_xy(ship->core.position), ship->info->footprint), fixed2_cell(away)));
        CHECK(aboard(ship, ids) == 5 && !in_list(chosen, ids, 5));
        for (int i = 0; i < 6; ++i) {
            mobj_t *unit = P_MobjById(board.units[i]);
            CHECK(unit);
            if (unit->id == chosen) {
                CHECK(!unit->transport.boarded && !unit->transport.carrier && !unit->w2.seat && !P_MobjIsHidden(unit));
                CHECK(P_CheckPosition(&level, unit, fixed3_xy(unit->core.position)));
            } else {
                CHECK(unit->transport.boarded && unit->transport.carrier == id && in_list(unit->id, ids, 5));
            }
        }
    }
    printf("PASS: EARS, selective landing and retreat with five aboard, %d matching tics after two reloads, hash %08x\n", DURATION, hashes[DURATION - 1]);
    P_FreeLevel(&level);
    return 0;
}

int            main(void)          {
    RTS_RUN(shores());
    RTS_RUN(exits());
    RTS_RUN(boarding_range());
    RTS_RUN(boarding_order());
    RTS_RUN(ferry(false));
    RTS_RUN(ferry(true));
    RTS_RUN(unload_one(false));
    RTS_RUN(unload_one(true));
    RTS_RUN(unload_all());
    RTS_RUN(status_row());
    RTS_RUN(allies());
    RTS_RUN(pickup());
    RTS_RUN(resume_voyage());
    puts("PASS: transports unload one chosen passenger or all at the shore, refuse strangers, take allied boarders, and list passengers in the status row");
    return 0;
}
