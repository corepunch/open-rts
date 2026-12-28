#include "t_local.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <stdlib.h>

#define LINE_STR2(x) #x
#define LINE_STR(x) LINE_STR2(x)
#define CHECK(c) RTS_CHECK(c, "Warcraft II objectives", #c " line " LINE_STR(__LINE__))

/* A fresh campaign mission for `me`. Player `me` is a person; the rest are computers. */
static void     fixture(int campaign, bool orc, int me) {
    P_FreeLevel(&level); P_InitThinkers(); G_InitGame();
    consoleplayer = me; leveltime = 1;
    level.width = level.height = 32;
    level.tile_ids = calloc(1024, sizeof(*level.tile_ids));
    level.blocked = calloc(1024, 1); level.cell_solid = calloc(1024, 1); level.cell_terrain = calloc(1024, 1);
    level.speeds = calloc(1, sizeof(*level.speeds));
    level.speeds->class_count = 5;
    level.speeds->terrain[1][0] = level.speeds->terrain[2][0] = 100;
    for (int r = 0; r < 3; ++r) {
        level.player_resources[me][r] = 10000;
    }
    w2_pud_t *pud = calloc(1, sizeof(*pud));
    for (int p = 0; p < 8; ++p) {
        pud->owners[p] = p == me ? 5 : 4;
    }
    level.native_data         = pud;
    level.destroy_native_data = free;
    level.outcome             = OUTCOME_NONE;
    W2_SetCampaign(campaign, orc);
    w2_init_mission(&level);
}

static mobj_t  *spawn(int type, fixed2_t at, int owner) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), type);
    assert(unit);
    unit->owner = unit->team = owner;
    unit->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    unit->traits |= MF_NOAUTOTARGET;
    return unit;
}

/* the original circle samples its four cells, then the mission checks
 * the stored count independently. Force both polls in isolated cases. */
static unsigned check(void) {
    mobjlist_t    all     = P_ListMobjs();
    w2_mission_t *mission = level.mission;
    mission->progress.circle_wait = 0;
    mission->progress.countdown   = 0;
    unsigned rules = G_LevelObjectives(all.items, all.count);
    P_FreeMobjList(&all);
    return rules;
}

static void     kill(mobj_t *unit) {
    unit->hp = 0;
}

static int      mission1(void) {
    for (int race = 0; race < 2; ++race) {
        fixture(1, race, 0);
        spawn(MT_PEASANT + race,        FIXED2_LIT( 4.5,  3.5), 0);
        spawn(MT_ORC_BARRACKS - race,   FIXED2_LIT( 4.5,  6.5), 0);
        spawn(MT_PIG_FARM - race,       FIXED2_LIT( 8.5,  6.5), 0);
        spawn(MT_FARM + race,           FIXED2_LIT(11.5,  6.5), 1);
        for (int i = 0; i < 3; ++i) {
            spawn(MT_FARM + race, FIXED2_LIT(4.5 + 3 * i, 12.5), 0);
        }
        check();
        CHECK(level.outcome == OUTCOME_NONE);
        spawn(MT_HUMAN_BARRACKS + race, FIXED2_LIT(15.5,  6.5), 0);
        check();
        CHECK(level.outcome == OUTCOME_NONE);
        spawn(MT_FARM + race,           FIXED2_LIT(19.5,  6.5), 0);
        check();
        CHECK(level.outcome == OUTCOME_VICTORY);
    }
    return 0;
}

static int      mission2(void) {
    fixture(2, false, 0);
    spawn(MT_RANGER,          FIXED2_LIT(10.5, 10.5),  0);
    spawn(MT_CIRCLE_OF_POWER, FIXED2_LIT(11,   11),   15);
    mobj_t *archer = spawn(MT_ARCHER, FIXED2_LIT(20.5, 20.5), 6);
    ((w2_mission_t *)level.mission)->prisoners[0] = archer->id;
    CHECK(check() == ELIMINATE_DEFEAT);
    CHECK(level.outcome == OUTCOME_NONE);
    archer->owner         = 0;
    archer->core.position = fixed3_from_fixed2(FIXED2_LIT(10.5, 9.5), 0);
    mobj_t *last = spawn(MT_ARCHER, FIXED2_LIT(15.5, 15.5), 6);
    ((w2_mission_t *)level.mission)->prisoners[1] = last->id;
    check();
    CHECK(level.outcome == OUTCOME_NONE && !((w2_mission_t *)level.mission)->progress.escorted);
    last->owner = 0;
    archer->transport.boarded = true;
    check();
    CHECK(level.outcome == OUTCOME_NONE && !((w2_mission_t *)level.mission)->progress.escorted);
    archer->transport.boarded = false;
    for (int t = 0; t < 119; ++t) {
        check();
        CHECK(level.outcome == OUTCOME_NONE);
    }
    check();
    CHECK(level.outcome == OUTCOME_VICTORY && !archer->remove);
    return 0;
}

static int      mission2_needs_circle(void) {
    fixture(2, false, 0);
    mobj_t *archer = spawn(MT_RANGER, FIXED2_LIT(10.5, 10.5), 0);
    ((w2_mission_t *)level.mission)->prisoners[0] = archer->id;
    for (int i = 0; i < 8; ++i) {
        check();
    }
    CHECK(level.outcome == OUTCOME_NONE);
    return 0;
}

static int      mission3(void) {
    fixture(3, false, 0);
    spawn(MT_PEASANT, FIXED2_LIT(5.5, 5.5), 0);
    for (int i = 0; i < 3; ++i) {
        spawn(MT_HUMAN_OIL_PLATFORM, FIXED2_LIT(8.5 + 3 * i, 5.5), 0);
    }
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    spawn(MT_HUMAN_OIL_PLATFORM, FIXED2_LIT(8.5, 9.5), 0);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    mobj_t *yard = spawn(MT_HUMAN_SHIPYARD, FIXED2_LIT(12.5, 9.5), 0);
    yard->w2.build_left_tics = 1;
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    yard->w2.build_left_tics = 0;
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

/* Missions whose victory is GetNumOpponents == 0. */
static int      no_opponents(void) {
    static const int missions[] = {4, 5, 6, 13};
    for (unsigned m = 0; m < sizeof(missions) / sizeof(missions[0]); ++m) {
        fixture(missions[m], false, 0);
        spawn(MT_FOOTMAN, FIXED2_LIT(5.5, 5.5), 0);
        mobj_t *foe = spawn(MT_FOOTMAN, FIXED2_LIT(20.5, 20.5), 2);
        spawn(MT_HUMAN_WALL, FIXED2_LIT(25.5, 25.5), 3);
        check();
        CHECK(level.outcome == OUTCOME_NONE);
        kill(foe);
        check();
        CHECK(level.outcome == OUTCOME_VICTORY); /* A wall alone is no opponent. */
    }
    return 0;
}

static int      mission7(void) {
    fixture(7, false, 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(2.5, 2.5), 0);
    mobj_t *refinery = spawn(MT_ORC_REFINERY, FIXED2_LIT(20.5, 20.5), 2);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(refinery);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

static int      mission8(void) {
    fixture(8, false, 0);
    mobj_t *castle = spawn(MT_CASTLE, FIXED2_LIT(5.5, 5.5), 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(2.5, 5.5), 0);
    mobj_t *peasant = spawn(MT_PEASANT, FIXED2_LIT(20.5, 20.5), 2);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(peasant);
    castle->w2.build_left_tics = 10;
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    castle->w2.build_left_tics = 0;
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

static int      mission9(void) {
    /* the eligible hero must enter the circle */
    fixture(9, false, 0);
    spawn(MT_UTHER_LIGHTBRINGER, FIXED2_LIT(10.5, 10.5), 0);
    spawn(MT_CIRCLE_OF_POWER, FIXED2_LIT(11.5, 10.5), 15);
    spawn(MT_FOOTMAN, FIXED2_LIT(3.5, 3.5), 0);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);

    /* IfNearUnit requires exactly one Uther */
    fixture(9, false, 0);
    spawn(MT_CIRCLE_OF_POWER, FIXED2_LIT(11.5, 10.5), 15);
    spawn(MT_UTHER_LIGHTBRINGER, FIXED2_LIT(10.5, 10.5), 0);
    mobj_t *duplicate = spawn(MT_UTHER_LIGHTBRINGER, FIXED2_LIT(10.5, 9.5), 0);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(duplicate);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);

    /* No Uther for this player or player 3 is defeat, while a footman lives. */
    fixture(9, false, 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(3.5, 3.5), 0);
    mobj_t *keep = spawn(MT_UTHER_LIGHTBRINGER, FIXED2_LIT(9.5, 9.5), 3);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(keep);
    check();
    CHECK(level.outcome == OUTCOME_DEFEAT);
    return 0;
}

static int      mission10(void) {
    fixture(10, false, 0);
    spawn(MT_CIRCLE_OF_POWER, FIXED2_LIT(11, 10), 15);
    spawn(MT_PEASANT, FIXED2_LIT(11.5, 9.5), 0);
    w2_mission_t *mission = level.mission;
    mobj_t       *last    = NULL;
    for (int i = 0; i < 4; ++i) {
        mission->prisoners[i] = spawn(MT_PEASANT, FIXED2_LIT(3.5 + i, 3.5), 0)->id;
    }
    for (int i = 0; i < 4; ++i) {
        last = P_MobjById(mission->prisoners[i]);
        CHECK(last);
        last->core.position = fixed3_from_fixed2(FIXED2_LIT(10.5, 10.5), 0);
        if (i < 3) {
            check();
            CHECK(!last->remove && level.outcome == OUTCOME_NONE);
            last->core.position = fixed3_from_fixed2(FIXED2_LIT(5.5 + i, 4.5), 0);
        }
    }
    check();
    CHECK(level.outcome == OUTCOME_NONE && mission->progress.escorted == 1);
    for (int i = 0; i < 3; ++i) {
        P_MobjById(mission->prisoners[i])->core.position = fixed3_from_fixed2(FIXED2_LIT(9.5 + i, 9.5), 0);
    }
    check();
    CHECK(level.outcome == OUTCOME_VICTORY && mission->progress.escorted == 4);

    fixture(10, false, 0);
    mission = level.mission;
    for (int i = 0; i < 3; ++i) {
        mission->prisoners[i] = spawn(MT_PEASANT, FIXED2_LIT(3.5, 3.5 + i), i == 2 ? 4 : 0)->id;
    }
    spawn(MT_FOOTMAN, FIXED2_LIT(9.5, 9.5), 0);
    check();
    CHECK(level.outcome == OUTCOME_DEFEAT);
    return 0;
}

static int      mission11(void) {
    fixture(11, false, 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(5.5, 5.5), 0);
    mobj_t *p3 = spawn(MT_MAGE, FIXED2_LIT(20.5, 20.5), 3);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    p3->owner = p3->team = 0;
    p3->allegiance = ALLEGIANCE_PLAYER;
    ((w2_mission_t *)level.mission)->progress.rescued = 1;
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

static int      mission12(void) {
    /* check the three types in slot zero from Wargus level12h_c.sms */
    fixture(12, false, 1);
    spawn(MT_MAGE, FIXED2_LIT(5.5, 5.5), 1);
    mobj_t *tower     = spawn(MT_MAGE_TOWER,    FIXED2_LIT(10.5, 10.5), 1);
    mobj_t *transport = spawn(MT_ORC_TRANSPORT, FIXED2_LIT(20.5, 20.5), 0);
    mobj_t *refinery  = spawn(MT_ORC_REFINERY,  FIXED2_LIT(22.5, 20.5), 0);
    mobj_t *shipyard  = spawn(MT_ORC_SHIPYARD,  FIXED2_LIT(24.5, 20.5), 0);
    spawn(MT_ORC_OIL_PLATFORM, FIXED2_LIT(2.5, 14.5), 0);
    spawn(MT_ORC_REFINERY,     FIXED2_LIT(2.5, 19.5), 3);
    for (int id = W2_UPGRADE_POLYMORPH; id <= W2_UPGRADE_BLIZZARD; ++id) {
        const StaticProductDefinition *product = G_ModelProductByClassType(NULL, RTS_PRODUCT_UPGRADE, id);
        CHECK(product && G_ModelProductAvailable(NULL, 1, product) && G_BuildOrder(tower, product->ui_id));
        CHECK(tower->production && !W2_HasResearch(1, id));
        G_ProductionTicker(tower->production->time_ms);
        CHECK(!tower->production && W2_HasResearch(1, id));
    }
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(transport);
    kill(shipyard);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(refinery);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

static int      lordaeron(void) {
    fixture(14, true, 0);
    mobj_t *farm      = spawn(MT_PIG_FARM,         FIXED2_LIT( 4.5,  4.5), 0);
    mobj_t *transport = spawn(MT_HUMAN_TRANSPORT,  FIXED2_LIT(10.5, 10.5), 6);
    mobj_t *tanker    = spawn(MT_HUMAN_OIL_TANKER, FIXED2_LIT(12.5, 12.5), 2);
    mobj_t *scout     = spawn(MT_FLYING_MACHINE,   FIXED2_LIT(14.5, 14.5), 1);
    spawn(MT_HUMAN_WALL, FIXED2_LIT(20.5, 20.5), 1);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(transport);
    kill(tanker);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(scout);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    W2_VictoryReset();
    kill(farm);
    spawn(MT_HUMAN_TRANSPORT, FIXED2_LIT(11.5, 17.5), 6);
    check();
    CHECK(level.outcome == OUTCOME_DEFEAT);
    return 0;
}

static int      mission14(void) {
    fixture(14, false, 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(2.5, 2.5), 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(5.5, 5.5), 0);
    mobj_t *portal = spawn(MT_DARK_PORTAL, FIXED2_LIT(20.5, 20.5), 15);
    check();
    CHECK(level.outcome == OUTCOME_NONE);
    kill(portal);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

/* no rescuable archer left makes the second human objective impossible */
static int      orc_and_defaults(void) {
    fixture(3, true, 0);
    spawn(MT_HUMAN_SHIPYARD, FIXED2_LIT(5.5, 5.5), 0);
    for (int i = 0; i < 4; ++i) {
        spawn(MT_HUMAN_OIL_PLATFORM, FIXED2_LIT(8.5 + 3 * i, 5.5), 0);
    }
    CHECK(check() == ELIMINATE_DEFEAT);
    CHECK(level.outcome == OUTCOME_NONE);
    spawn(MT_ORC_SHIPYARD, FIXED2_LIT(5.5, 10.5), 0);
    check();
    CHECK(level.outcome == OUTCOME_NONE);

    fixture(2, false, 0);
    spawn(MT_FOOTMAN, FIXED2_LIT(5.5, 5.5), 0);
    CHECK(check() == ELIMINATE_DEFEAT);
    CHECK(level.outcome == OUTCOME_DEFEAT);
    return 0;
}

/* drive the same player counters as 0x20904 and compare the results of
 * CD 0x47c08 (solo) and 0x47a98 (competitive survival) for each side. */
static int      balance(void) {
    static const uint32_t expected[] = {0xde613aad, 0xde613aad, 0x70e8ee0d, 0x70e8ee0d, 0x805559aa, 0xb11f66fd, 0xb11f66fd, 0x3cfb432d};
    fixture(4, false, 0);
    w2_mission_t *mission = level.mission;
    for (int k = 0; k < 8; ++k) {
        uint32_t digest = UINT32_C(2166136261);
        for (int type = MT_FOOTMAN; type <= MT_RUNESTONE; ++type) {
            if (!mobjinfo[type].name || (type >= MT_GOLD_MINE && type <= MT_ORC_START_LOCATION) || type == MT_CIRCLE_OF_POWER) {
                continue;
            }
            for (int owner = 0; owner <= 1; ++owner) {
                mobj_t        actor    = {.type_id = type,              .owner = owner,  .hp = 1};
                mobj_t        other    = {.type_id = MT_FOOTMAN,        .owner = !owner, .hp = 1};
                mobj_t        barracks = {.type_id = MT_HUMAN_BARRACKS, .owner = owner,  .hp = 1};
                production_t  training = {.queue_count = 1, .product_class = RTS_PRODUCT_UNIT, .product_type = MT_FOOTMAN};
                mobj_t       *units[]  = {&actor, &other, &barracks};
                int           count    = k == 4 ? 1 : k == 5 || k == 6 ? 3 : 2;
                if (k == 5) {
                    barracks.production = &training;
                } else if (k == 6) {
                    barracks.w2.build_left_tics = 1;
                } else if (k == 7 && (mobjinfo[type].w2.flags & W2_STRUCTURE)) {
                    actor.w2.build_left_tics = 1;
                }
                level.player_resources[0][0] = k == 0 ? 0 : k == 1 ? 399 : k == 2 ? 400 : 10000;
                W2_VictoryReset();
                mission->progress.countdown = 0;
                G_LevelObjectives(units, count);
                int  result  = level.outcome == OUTCOME_VICTORY ? 2 : level.outcome == OUTCOME_DEFEAT ? 1 : 0;
                bool present = W2_EliminationUnit(&actor) || (count == 3 && W2_EliminationUnit(&barracks));
                digest = (digest ^ result)  * UINT32_C(16777619);
                digest = (digest ^ present) * UINT32_C(16777619);
            }
        }
        printf("CD elimination case %d, digest %08x\n", k, digest);
        CHECK(digest == expected[k]);
    }
    return 0;
}

/* CD 0x44994 with one human footman and one captive at (12,12) */
static int      contacts(void) {
    static const struct {
        int      type;
        uint32_t hash;
    } targets[] = {
        {MT_ARCHER,          0x8cc7bad3},
        {MT_TOWN_HALL,       0x5a009225},
        {MT_HUMAN_DESTROYER, 0xe2ac7305},
        {MT_DRAGON,          0xe2ac7305}
    };
    fixture(2, false, 0);
    w2_pud_t *pud = level.native_data;
    pud->owners[6] = 6;
    pud->owners[1] = 5;
    mobj_t *ours = spawn(MT_FOOTMAN, FIXED2_LIT(14.5, 14.5), 0);
    for (int i = 0; i < 4; ++i) {
        int      type    = targets[i].type;
        isize2_t foot    = mobjinfo[type].w2.footprint;
        mobj_t  *captive = spawn(type, FIXED2_LIT(12 + foot.w * 0.5, 12 + foot.h * 0.5), 6);
        mobj_t  *pair[]  = {captive, ours};
        int      count   = 2;
        uint32_t hash    = UINT32_C(2166136261);
        for (int y = 8; y < 20; ++y) {
            for (int x = 8; x < 20; ++x) {
                captive->owner      = 6;
                ours->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0);
                G_MissionTicker(&level, pair, &count, NULL, RTS_TICK_MS);
                hash = (hash ^ captive->owner) * UINT32_C(16777619);
            }
        }
        printf("CD rescue case %d, digest %08x\n", i, hash);
        CHECK(hash == targets[i].hash);
    }

    /* the earlier row wins even when its actor comes last in the list */
    mobj_t *village = spawn(MT_TOWN_HALL, FIXED2_LIT(14,   14),    6);
    mobj_t *worker  = spawn(MT_PEASANT,   FIXED2_LIT( 1.5,  1.5), 6);
    mobj_t *first   = spawn(MT_GRUNT,     FIXED2_LIT(16.5, 11.5), 1);
    mobj_t *bird    = spawn(MT_ZEPPELIN,  FIXED2_LIT(12,   12),    0);
    mobj_t *group[] = {village, worker, ours, bird, first};
    int     count   = 5;
    ours->core.position      = fixed3_from_fixed2(FIXED2_LIT(11.5, 12.5), 0);
    ours->transport.boarded  = true;
    first->transport.boarded = true;
    G_MissionTicker(&level, group, &count, NULL, RTS_TICK_MS);
    CHECK(village->owner == 6 && worker->owner == 6);
    ours->transport.boarded  = false;
    first->transport.boarded = false;
    G_MissionTicker(&level, group, &count, NULL, RTS_TICK_MS);
    CHECK(village->owner == 1 && worker->owner == 1 && worker->team == 1);
    return 0;
}

/* drive the 52 handlers selected by 0x48d4c with all positive goals
 * available, varying the last opponent, its slot and completion state.
 * The CD runs use the same zero-based UNIT type numbers and slot order. */
static int      campaigns(bool fleet) {
    static const uint8_t roster[] = {2, 2, 2, 2, 8, 10, 20, 21, 22, 23, 24, 25, 44, 46, 47, 49, 52, 53, 58, 58, 58, 58, 60, 71, 73, 73, 73, 73, 73, 86, 86, 86, 86, 91, 101, 102};
    static const uint32_t expected[][2] = {
        {0x4f730e45, 0x4f730e45}, {0x3634449f, 0x3634449f}, {0x61d5b2ed, 0x4f730e45}, {0x3f15122d, 0x4f730e45},
        {0xb8cc40a7, 0x8455a167}, {0x2003fba5, 0x2003fba5}, {0x469abc65, 0x4f730e45}, {0xded7e8dd, 0xded7e8dd},
        {0x803e126d, 0x4f730e45}, {0x1d61600d, 0x1d61600d}, {0xc3892a3f, 0xc3892a3f}, {0x5d8d3d6f, 0x67c02e47},
        {0xb6ebe2bd, 0x8620de95}, {0xdb84aebf, 0x4f730e45}, {0x81a61b3f, 0x81a61b3f}, {0xdb40297f, 0xdb40297f},
        {0x31b82d97, 0x31b82d97}
    };
    static const uint8_t cases[][2] = {
        { 0,  0}, { 0,  0}, { 0,  0}, { 1,  1}, { 1,  1}, { 1,  0}, { 2,  1},
        { 1,  3}, { 0,  0}, { 0,  1}, { 1,  1}, { 4,  1}, { 1,  1}, { 0, 16},
        { 0,  5}, { 1,  1}, { 6,  1}, { 7,  1}, { 8,  9}, {10,  1},
        {11, 12}, { 1,  1}, {13, 14}, { 1, 15}, { 1, 10}, { 0,  1}
    };
    int total = 0;
    for (int entry = 0; entry < 2 * W2_LAST_LEVEL; ++entry) {
        int race   = entry & 1;
        int number = entry / 2 + 1;
        int me     = race ? 5 : 1;
        if (fleet && number != (race ? 14 : 12)) {
            continue;
        }
        fixture(number, race, me);
        uint16_t      regions[32 * 32] = {0};
        w2_pud_t     *pud     = level.native_data;
        w2_mission_t *mission = level.mission;
        mobj_t        foe     = {.hp = 1, .allegiance = ALLEGIANCE_ENEMY};
        mobj_t       *units[sizeof(roster) + 2];
        pud->regions = regions;
        for (int p = 0; p < 8; ++p) {
            level.player_resources[p][0] = 10000;
        }
        for (unsigned i = 0; i < sizeof(roster); ++i) {
            int type = roster[i] + 1;
            /* retain the CD last-opponent table with positive prerequisites
             * supplied by the correct faction in the two Wargus build missions */
            if (number == 1 && (type == MT_FARM || type == MT_HUMAN_BARRACKS)) {
                type += race;
            } else if (number == 3 && type == MT_ORC_SHIPYARD) {
                type = MT_HUMAN_SHIPYARD + race;
            } else if (number == 3 && type == MT_HUMAN_OIL_PLATFORM) {
                type += race;
            }
            units[i] = spawn(type, FIXED2_LIT(10.5, 10.5), me);
            if (i < 4) {
                mission->prisoners[i] = units[i]->id;
            }
        }
        units[sizeof(roster)]     = spawn(MT_CIRCLE_OF_POWER, FIXED2_LIT(11, 11), 15);
        units[sizeof(roster) + 1] = &foe;
        for (int mode = 0; mode < 2; ++mode) {
            uint32_t digest = UINT32_C(2166136261);
            for (int owner = 0; owner < 8; ++owner) {
                if (owner == me) {
                    continue;
                }
                for (int type = MT_FOOTMAN; type <= MT_RUNESTONE; ++type) {
                    if (!mobjinfo[type].name || (type >= MT_GOLD_MINE && type <= MT_ORC_START_LOCATION) || type == MT_CIRCLE_OF_POWER) {
                        continue;
                    }
                    foe.owner              = owner;
                    foe.type_id            = type;
                    foe.w2.build_left_tics = mode && (mobjinfo[type].w2.flags & W2_STRUCTURE);
                    W2_VictoryReset();
                    mission->progress.rescued = 8;
                    for (unsigned i = 0; i < sizeof(roster); ++i) {
                        units[i]->w2.escorted = 0;
                    }
                    for (int pass = 0; pass < 3 && !level.outcome; ++pass) {
                        mission->progress.countdown   = 0;
                        mission->progress.circle_wait = 0;
                        G_LevelObjectives(units, sizeof(roster) + 2);
                    }
                    int result = level.outcome == OUTCOME_VICTORY ? 2 : level.outcome == OUTCOME_DEFEAT ? 1 : 0;
                    digest = (digest ^ result) * UINT32_C(16777619);
                    ++total;
                }
            }
            printf("%s %02d%c mode %d, digest %08x\n", number == (race ? 14 : 12) ? "Wargus" : "CD", number, race ? 'o' : 'h', mode, digest);
            CHECK(digest == expected[cases[entry / 2][race]][mode]);
        }
        pud->regions = NULL;
    }
    CHECK(total == (fleet ? 2604 : 67704));
    printf("PASS: %d last-opponent cases\n", total);
    return 0;
}

static int      portal_goals(void) {
    /* human 3 and 6 use different slots and simultaneous arrivals */
    for (int ep = 3; ep <= 6; ep += 3) {
        fixture(W2_CAMPAIGN_LEVELS + ep, false, 1);
        mobj_t *turalyon = spawn(MT_TURALYON,        FIXED2_LIT( 9.5,  9.5), 1);
        mobj_t *danath   = spawn(MT_DANATH,          FIXED2_LIT(12.5, 10.5), 1);
        mobj_t *target   = spawn(ep == 3 ? MT_STRONGHOLD : MT_ORC_TRANSPORT, FIXED2_LIT(22.5, 16.5), ep == 3 ? 4 : 5);
        spawn(MT_CIRCLE_OF_POWER, FIXED2_LIT(11, 11), 15);
        spawn(MT_FORTRESS,        FIXED2_LIT(24, 24), ep == 3 ? 5 : 4);
        turalyon->w2.escorted = 1;
        danath->w2.escorted   = 1;
        check();
        CHECK(!level.outcome);
        kill(target);
        turalyon->core.position = fixed3_from_fixed2(FIXED2_LIT(8.5, 9.5), 0);
        check();
        CHECK(!level.outcome);
        turalyon->core.position = fixed3_from_fixed2(FIXED2_LIT(9.5, 9.5), 0);
        check();
        CHECK(level.outcome == OUTCOME_VICTORY);
    }

    fixture(W2_CAMPAIGN_LEVELS + 10, false, 1);
    static const int heroes[] = {MT_TURALYON, MT_DANATH, MT_ALLERIA, MT_KHADGAR, MT_KURDRAN};
    mobj_t *hero = NULL;
    for (size_t i = 0; i < sizeof(heroes) / sizeof(*heroes); ++i) {
        hero = spawn(heroes[i], FIXED2_LIT(3.5 + i, 4.5), 1);
    }
    mobj_t *enemy = spawn(MT_GRUNT, FIXED2_LIT(20.5, 18.5), 6);
    check();
    CHECK(!level.outcome);
    int hp = hero->hp;
    kill(hero);
    check();
    CHECK(level.outcome == OUTCOME_DEFEAT);
    W2_VictoryReset();
    hero->hp = hp;
    kill(enemy);
    check();
    CHECK(level.outcome == OUTCOME_VICTORY);
    return 0;
}

static int      cadence(void) {
    fixture(4, false, 0);
    mobj_t *ours  = spawn(MT_FOOTMAN, FIXED2_LIT( 4.5,  4.5), 0);
    mobj_t *enemy = spawn(MT_GRUNT,   FIXED2_LIT(20.5, 20.5), 1);
    mobj_t *all[] = {ours, enemy};
    for (int t = 1; t <= 806; ++t) {
        unsigned result = G_LevelObjectives(all, 2);
        CHECK((result != 0) == (t == 2 || t == 203 || t == 404 || t == 605 || t == 806));
        CHECK(level.outcome == OUTCOME_NONE);
    }
    return 0;
}

int             main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--fleet")) {
        RTS_RUN(campaigns(true));
        RTS_RUN(mission12());
        RTS_RUN(lordaeron());
        P_FreeLevel(&level);
        return 0;
    }
    W2_SetLegacy(true);
    RTS_RUN(balance());
    RTS_RUN(cadence());
    RTS_RUN(contacts());
    RTS_RUN(campaigns(false));
    W2_SetLegacy(false);
    RTS_RUN(mission1());
    RTS_RUN(mission2()); RTS_RUN(mission2_needs_circle()); RTS_RUN(mission3());
    RTS_RUN(no_opponents()); RTS_RUN(mission7()); RTS_RUN(mission8()); RTS_RUN(mission9());
    RTS_RUN(mission10()); RTS_RUN(mission11()); RTS_RUN(mission12()); RTS_RUN(mission14());
    RTS_RUN(portal_goals());
    RTS_RUN(lordaeron());
    RTS_RUN(orc_and_defaults());
    P_FreeLevel(&level);
    puts("PASS: Wargus escorts, naval targets, surviving heroes and CD recording compatibility");
    return 0;
}
