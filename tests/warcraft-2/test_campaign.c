#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

static int  number;
static bool orc;
static bool soak;
static int  budget = INT32_MAX;

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II mission %d%c, line %d", number, orc ? 'o' : 'h', __LINE__), #c)

static mobj_t *completed(int human_type, int index) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && !unit->remove && unit->hp > 0 && unit->type_id == human_type + orc && unit->owner == consoleplayer && !W2_UnderConstruction(unit)) {
            if (index == 0) {
                return unit;
            }
            --index;
        }
    }
    return NULL;
}

static bool    gather(mobj_t *worker, int resource) {
    resourcevent_t *vent = NULL;
    int64_t         best = INT64_MAX;
    for (int i = 0; i < level.resource_vent_count; ++i) {
        resourcevent_t *candidate = &level.resource_vents[i];
        if (candidate->resource_type != resource || !P_VentOpenTo(&level, candidate, worker)) {
            continue;
        }
        int64_t distance = fixed2_distance_squared64(fixed3_xy(worker->core.position), candidate->attachment);
        if (distance < best) {
            best = distance;
            vent = candidate;
        }
    }
    P_MobjSetSelected(worker, true);
    return vent && G_SelectedTiccmd(TC_HARVEST, &worker, 1, vent->attachment, 0);
}

/* reproduce the three opening grunts converging beside the peon and the
 * mine. Each click starts with the unmodified positions from Orc 1. */
static int     orc_routes(const RtsGameModelConfig *config) {
    static const ivec2_t clicks[] = {{25, 19}, {27, 16}, {25, 15}, {25, 17}, {26, 18}};
    for (size_t i = 0; i < sizeof(clicks) / sizeof(*clicks); ++i) {
        RtsGameModel *model = rts_game_model_create();
        CHECK(model && rts_game_model_load(model, config));
        mobj_t *grunts[3]   = {0};
        mobj_t *peon        = completed(MT_PEASANT, 0);
        int     previous[3] = {-1, -1, -1};
        int     last[3]     = {-1, -1, -1};
        int     reversals   = 0;
        int     arrived     = 0;
        CHECK(peon);
        fixed2_t occupied = fixed3_xy(peon->core.position);
        for (int j = 0; j < 3; ++j) {
            grunts[j] = completed(MT_FOOTMAN, j);
            CHECK(grunts[j]);
            P_MobjSetSelected(grunts[j], true);
        }
        CHECK(G_SelectedTiccmd(TC_ORDER, grunts, 3, fixed2_cell_center(clicks[i]), 0));
        for (int tic = 0; tic < 630 && arrived < 3; ++tic) {
            CHECK(rts_game_model_tick(model, RTS_TICK_MS));
            arrived = 0;
            for (int j = 0; j < 3; ++j) {
                mobj_t *unit   = grunts[j];
                int     facing = angle_to_direction(unit->core.angle, 8, ANG90, false);
                CHECK(!fixed2_equal(unit->movement.goal, occupied));
                reversals   += facing != last[j] && facing == previous[j];
                previous[j]  = last[j];
                last[j]      = facing;
                arrived     += unit->movement.order_arrived && !P_HasMoveOrder(unit);
            }
        }
        printf("Orc 1 at (%d,%d), %d arrivals, %d immediate facing reversals\n", clicks[i].x, clicks[i].y, arrived, reversals);
        CHECK(arrived == 3 && !reversals);
        M_ClearMenus();
        rts_game_model_destroy(model);
        W2_SetCampaign(number, orc);
    }
    return 0;
}

/* a short --play budget also applies inside the scripted openings */
static int     advance(RtsGameModel *model) {
    CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    return leveltime >= budget && !level.outcome ? 2 : 0;
}

/* play the opening through issued orders and the normal economy */
static int     tutorial(RtsGameModel *model) {
    mobj_t *worker = completed(MT_PEASANT, 0);
    CHECK(worker);
    const int *stock = level.player_resources[consoleplayer];
    int        farm  = MT_FARM + orc;
    int        army  = MT_HUMAN_BARRACKS + orc;
    for (int r = 0; r < 2; ++r) {
        int price = 3 * mobjinfo[farm].w2.costs.resources[r] + mobjinfo[army].w2.costs.resources[r];
        CHECK(gather(worker, r));
        for (int t = 0; t < 18000 && stock[r] < price && !level.outcome; ++t) {
            RTS_RUN(advance(model));
        }
        CHECK(stock[r] >= price);
    }
    for (int i = 0; i < 4; ++i) {
        int     type = i == 3 ? army : farm;
        ivec2_t site = {0};
        CHECK(W2_FindBuildSite(consoleplayer, type, &site) && G_ConstructOrder(worker, type, site));
        for (int t = 0; t < 3600 && worker->w2.build_phase && !level.outcome; ++t) {
            RTS_RUN(advance(model));
        }
        CHECK(W2_Tally(consoleplayer)->buildings == i + 1);
    }
    for (int i = 0; i < W2_OBJECTIVE_PERIOD && !level.outcome; ++i) {
        RTS_RUN(advance(model));
    }
    CHECK(level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 1 won through harvesting and building in %d ticks\n", orc ? "Orc" : "Human", leveltime);
    return 0;
}

/* mission 2 on the original CD maps. Break the stockade, approach the
 * prisoners and lead them back using only player commands. In the Orc
 * mission a single grunt goes through the breach while the group clears
 * the archers along Zul'jin's return route. */
static int     escort(RtsGameModel *model) {
    typedef struct {
        int        tic;
        ticorder_t order;
        ivec2_t    cell;
    } command_t;
    /* advance to each post, then stop to engage its defenders. Keep
     * the exit clear for the prisoners once the stockade is breached. */
    static const command_t human[] = {
        {   1, TC_ATTACK,        {18, 22}},
        { 450, TC_STOP,          { 0,  0}},
        {1150, TC_ATTACK,        {11, 15}},
        {1450, TC_STOP,          { 0,  0}},
        {2200, TC_ATTACK,        { 5, 11}},
        {2380, TC_STOP,          { 0,  0}},
        {3200, TC_ATTACK_GROUND, { 5,  9}},
        {3950, TC_ATTACK,        { 5,  5}},
        {4390, TC_MOVE,          {16, 14}}
    };
    static const command_t horde[] = {
        {   1, TC_ATTACK,        {54, 27}},
        { 500, TC_STOP,          { 0,  0}},
        {1100, TC_ATTACK,        {57, 16}},
        {1510, TC_STOP,          { 0,  0}},
        {2200, TC_ATTACK,        {51,  9}},
        {2520, TC_STOP,          { 0,  0}},
        {3250, TC_ATTACK_GROUND, {51, 11}},
        {3780, TC_MOVE,          {51, 13}},
        {4000, TC_ATTACK,        {33,  8}},
        {4400, TC_STOP,          { 0,  0}},
        {5100, TC_ATTACK,        {15, 10}},
        {5650, TC_STOP,          { 0,  0}},
        {6400, TC_ATTACK,        { 4, 25}}
    };

    uint32_t army[9]      = {0};
    uint32_t prisoners[6] = {0};
    int      fighters     = 0;
    int      captives     = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->owner == consoleplayer && (unit->type_id == MT_ARCHER || unit->type_id == MT_GRUNT || unit->type_id == MT_FOOTMAN)) {
            CHECK(fighters < 9);
            army[fighters++] = unit->id;
        } else if (orc ? unit->type_id == MT_ZULJIN : unit->type_id == MT_ARCHER && unit->owner == 6) {
            CHECK(captives < 6);
            prisoners[captives++] = unit->id;
        }
    }
    CHECK(fighters == 9 && captives == (orc ? 1 : 6));
    const command_t *orders  = orc ? horde : human;
    size_t           count   = orc ? sizeof(horde) / sizeof(*horde) : sizeof(human) / sizeof(*human);
    size_t           next    = 0;
    ivec2_t          circle  = orc ? (ivec2_t){3, 41} : (ivec2_t){31, 37};
    ivec2_t          wall    = orc ? (ivec2_t){51, 11} : (ivec2_t){5, 9};
    uint32_t         rescuer = 0;
    int              freed   = 0;
    CHECK(W2_WallAt(wall));
    for (int t = 0; t < 9000 && !level.outcome; ++t) {
        if (next < count && t == orders[next].tic) {
            const command_t *command  = &orders[next++];
            mobj_t          *group[9] = {0};
            int              selected = 0;
            if (orc && command->order == TC_MOVE) {
                int best = INT32_MAX;
                for (int j = 0; j < fighters; ++j) {
                    mobj_t *unit = P_MobjById(army[j]);
                    if (unit) {
                        ivec2_t at = fixed2_cell(fixed3_xy(unit->core.position));
                        int     d  = abs(at.x - wall.x) + abs(at.y - wall.y);
                        if (d < best) {
                            rescuer = unit->id;
                            best    = d;
                        }
                    }
                }
                CHECK(rescuer);
            }
            for (int j = 0; j < fighters; ++j) {
                if (rescuer && (command->order == TC_MOVE ? army[j] != rescuer : army[j] == rescuer)) {
                    continue;
                }
                mobj_t *unit = P_MobjById(army[j]);
                if (unit) {
                    P_MobjSetSelected(unit, true);
                    group[selected++] = unit;
                }
            }
            CHECK(G_SelectedTiccmd(command->order, group, selected, fixed2_cell_center(command->cell), 0));
        }
        if (!orc || t >= 5400) {
            for (int j = 0; j < captives; ++j) {
                mobj_t *unit = P_MobjById(prisoners[j]);
                if (unit && unit->owner == consoleplayer) {
                    CHECK(!W2_WallAt(wall));
                    P_MobjSetSelected(unit, true);
                    CHECK(G_SelectedTiccmd(TC_MOVE, &unit, 1, fixed2_cell_center(circle), 0));
                    prisoners[j] = 0;
                    ++freed;
                }
            }
        }
        RTS_RUN(advance(model));
    }
    CHECK(freed == captives && level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 2 won through a breach and rescue in %d ticks, %d freed, digest %08x\n", orc ? "Orc" : "Human", leveltime, freed, G_Consistency());
    return 0;
}

static int     recruit(int type);

/* mission 3 has only three free oil patches. The fourth platform must
 * replace one of the opposing player's two starting platforms. */
static int     oil_fields(RtsGameModel *model) {
    /* issue the next order after the previous product exists and the
     * stock is sufficient. Worker paths depend on the hall exit tile. */
    const struct {
        int type;
        int index;
    } orders[] = {
        {MT_FARM,               1},
        {MT_PEASANT,            1 + orc},
        {MT_PEASANT,            2 + orc},
        {MT_ELVEN_LUMBER_MILL,  0},
        {MT_FARM,               2},
        {MT_HUMAN_SHIPYARD,     0},
        {MT_HUMAN_DESTROYER,    1},
        {MT_HUMAN_DESTROYER,    2},
        {MT_HUMAN_OIL_TANKER,   0},
        {MT_HUMAN_OIL_PLATFORM, 0},
        {MT_HUMAN_OIL_PLATFORM, 1},
        {MT_HUMAN_OIL_PLATFORM, 2},
        {MT_HUMAN_OIL_PLATFORM, 3}
    };
    ivec2_t field   = orc ? (ivec2_t){59, 1} : (ivec2_t){57, 57};
    ivec2_t rally   = orc ? (ivec2_t){61, 10} : (ivec2_t){60, 50};
    int     sail    = orc ? 26000 : 18000;
    size_t  next    = 0;
    size_t  count   = sizeof(orders) / sizeof(*orders);
    int     workers = 3 + orc;
    int     wells   = 0;
    for (int i = 0; i < level.resource_vent_count; ++i) {
        const resourcevent_t *vent = &level.resource_vents[i];
        if (vent->resource_type == 2 && ivec2_equal(vent->cell, field)) {
            const mobj_t *well = P_MobjById(vent->source_id);
            CHECK(well && well->owner != consoleplayer && well->type_id == MT_HUMAN_OIL_PLATFORM + !orc);
            ++wells;
        }
    }
    CHECK(wells == 1);
    for (int t = 0; t < 82000 && !level.outcome; ++t) {
        if (t % 30 == 5) {
            mobj_t *builder = NULL;
            /* a sunk tanker can be replaced even when one of the
             * original three escort ships has already been lost */
            if (next >= 9) {
                if (!completed(MT_HUMAN_OIL_TANKER, 0)) {
                    RTS_RUN(recruit(MT_HUMAN_OIL_TANKER));
                    next = 9;
                }
                while (next < count && completed(orders[next].type, orders[next].index)) {
                    ++next;
                }
            }
            if (next < count && (!next || completed(orders[next - 1].type, orders[next - 1].index))) {
                int        type  = orders[next].type;
                const int *price = mobjinfo[type + orc].w2.costs.resources;
                const int *stock = level.player_resources[consoleplayer];
                if (stock[0] >= price[0] && stock[1] >= price[1] && stock[2] >= price[2]) {
                    if (type == MT_PEASANT || type == MT_HUMAN_DESTROYER || type == MT_HUMAN_OIL_TANKER) {
                        const StaticProductDefinition *product = G_ModelProductByClassType(model, RTS_PRODUCT_UNIT, type + orc);
                        mobj_t                        *maker   = completed(type == MT_PEASANT ? MT_TOWN_HALL : MT_HUMAN_SHIPYARD, 0);
                        CHECK(product && maker && G_BuildOrder(maker, product->ui_id));
                        ++next;
                    } else {
                        ivec2_t site = {0};
                        mobj_t *unit = completed(type == MT_HUMAN_OIL_PLATFORM ? MT_HUMAN_OIL_TANKER : MT_PEASANT, 0);
                        if (unit && (unit->traits & MF_SELECTABLE) && !unit->w2.build_phase && W2_FindBuildSite(consoleplayer, type + orc, &site)) {
                            CHECK(next + 1 != count || ivec2_equal(site, field));
                            CHECK(G_ConstructOrder(unit, type + orc, site));
                            builder = unit;
                            ++next;
                        }
                    }
                }
            }
            for (int w = 0; w < workers; ++w) {
                mobj_t *unit = completed(MT_PEASANT, w);
                if (unit && unit != builder && (unit->traits & MF_SELECTABLE) && !unit->w2.build_phase && !unit->harvest.phase) {
                    CHECK(gather(unit, w >= 2));
                }
            }
        }
        /* after taking the eastern patch, cover the moving tanker on its
         * west-to-east crossing past the remaining Orc patrol */
        bool cover = !orc && t >= 30000;
        if (cover ? t < 51000 && t % 120 == 0 : t >= sail && t <= sail + 10000 && (t - sail) % 125 == 0) {
            mobj_t *ships[3] = {0};
            int     size     = 0;
            while (size < 3) {
                ships[size] = completed(MT_HUMAN_DESTROYER, size);
                if (!ships[size]) {
                    break;
                }
                P_MobjSetSelected(ships[size], true);
                ++size;
            }
            CHECK(size);
            mobj_t *target = NULL;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *enemy = (mobj_t *)th;
                if (enemy->owner == consoleplayer || enemy->remove || enemy->hp <= 0 || (!orc && !cover && fixed_floor_int(enemy->core.position.x) < 40)) {
                    continue;
                }
                bool seen = false;
                for (int s = 0; s < size && !seen; ++s) {
                    seen = P_VisibleTo(ships[s], enemy);
                }
                if (!seen) {
                    continue;
                }
                if (enemy->type_id == MT_HUMAN_DESTROYER + !orc) {
                    if (!cover || !target || enemy->core.position.x > target->core.position.x) {
                        target = enemy;
                    }
                    if (!cover) {
                        break;
                    }
                }
                if (!cover && enemy->type_id == MT_HUMAN_OIL_PLATFORM + !orc && fixed_floor_int(enemy->core.position.x) > 40) {
                    target = enemy;
                }
            }
            if (target && t > sail) {
                CHECK(G_SelectedTiccmd(TC_ATTACK, ships, size, fixed3_xy(target->core.position), target->id));
            } else if (cover ? t < 33500 : t < sail + 6000) {
                ivec2_t point = cover ? (ivec2_t){34, 52} : rally;
                CHECK(G_SelectedTiccmd(TC_ORDER, ships, size, fixed2_cell_center(point), 0));
            }
        }
        RTS_RUN(advance(model));
    }
    CHECK(next == count && completed(MT_HUMAN_SHIPYARD, 0) && completed(MT_HUMAN_OIL_PLATFORM, 3));
    CHECK(level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 3 won with a shipyard and four platforms in %d ticks, digest %08x\n", orc ? "Orc" : "Human", leveltime, G_Consistency());
    return 0;
}

/* mission 4 on entries 198 and 199. The player knows the route and
 * the oil fields. Only visible actors may be given as attack targets. */
typedef struct {
    int      plan;
    int      ordered;
    int      fleet;
    int      sea_order;
    int      pickup;
    int      sailing;
    int      landed;
    int      march;
    int      land_order;
    uint32_t troops[2 * W2_SEATS];
    uint32_t guards[3];
    int      guard_count;
} expedition_t;

static int     distance_to(const mobj_t *unit, ivec2_t cell) {
    ivec2_t delta = ivec2_sub(fixed2_cell(fixed3_xy(unit->core.position)), cell);
    return abs(delta.x) > abs(delta.y) ? abs(delta.x) : abs(delta.y);
}

static int     command(mobj_t **units, int count, ticorder_t order, ivec2_t cell, mobj_t *target) {
    fixed2_t point = target ? fixed3_xy(target->core.position) : fixed2_cell_center(cell);
    for (int i = 0; i < count; ++i) {
        P_MobjSetSelected(units[i], true);
    }
    for (int i = 0; i < count; i += 9) {
        CHECK(G_SelectedTiccmd(order, units + i, count - i > 9 ? 9 : count - i, point, target ? target->id : 0));
    }
    return 0;
}

static bool    afford(const StaticProductDefinition *product) {
    const int *stock = level.player_resources[consoleplayer];
    return product && stock[0] >= product->cost && stock[1] >= product->extra_costs[0] && stock[2] >= product->extra_costs[1] && G_ModelProductAvailable(NULL, consoleplayer, product);
}

static int     recruit(int type) {
    const StaticProductDefinition *product = G_ModelProductByClassType(NULL, RTS_PRODUCT_UNIT, type + orc);
    int                            maker   = type == MT_PEASANT ? MT_TOWN_HALL : type == MT_FOOTMAN || type == MT_ARCHER ? MT_HUMAN_BARRACKS : MT_HUMAN_SHIPYARD;
    mobj_t                        *unit    = completed(maker, 0);
    if (unit && !unit->production && afford(product)) {
        w2_food_t food = w2_food(consoleplayer);
        if (food.used + food.queued + mobjinfo[type + orc].w2.food.demand <= food.supply) {
            CHECK(G_BuildOrder(unit, product->ui_id));
        }
    }
    return 0;
}

static int     equip(expedition_t *party, int tic) {
    /* total quantities include the starting units and structures */
    static const struct {
        uint8_t type;
        uint8_t human;
        uint8_t horde;
    } plan[] = {
        {MT_FARM,               3, 2}, {MT_PEASANT,            4, 4}, {MT_ELVEN_LUMBER_MILL,  1, 1},
        {MT_FARM,               3, 3}, {MT_PEASANT,            6, 6}, {MT_HUMAN_SHIPYARD,     1, 1},
        {MT_HUMAN_OIL_TANKER,   1, 1}, {MT_HUMAN_OIL_PLATFORM, 1, 1}, {MT_FARM,               4, 3},
        {MT_HUMAN_DESTROYER,    3, 2}, {MT_HUMAN_FOUNDRY,      1, 1}, {MT_FARM,               4, 4},
        {MT_HUMAN_BARRACKS,     1, 1}, {MT_HUMAN_DESTROYER,    4, 3}, {MT_HUMAN_TRANSPORT,    1, 1},
        {MT_FARM,               5, 5}, {MT_FOOTMAN,            4, 4}, {MT_FARM,               6, 6},
        {MT_HUMAN_DESTROYER,    5, 5}, {MT_FOOTMAN,            8, 8}, {MT_FARM,               7, 7},
        {MT_HUMAN_TRANSPORT,    2, 2}, {MT_ARCHER,             4, 4}, {MT_FARM,               8, 8},
        {MT_HUMAN_DESTROYER,    7, 6}, {0,                     0, 0}
    };
    int me = consoleplayer;
    if (tic % 30 == 9) {
        mobj_t *foundry = completed(MT_HUMAN_FOUNDRY, 0);
        int     id      = orc ? W2_UPGRADE_ORC_SHIP_ARMOR1 : W2_UPGRADE_HUMAN_SHIP_ARMOR1;
        if (W2_HasResearch(me, id)) {
            id = orc ? W2_UPGRADE_ORC_CANNON1 : W2_UPGRADE_HUMAN_CANNON1;
        }
        const StaticProductDefinition *product = G_ModelProductByClassType(NULL, RTS_PRODUCT_UPGRADE, id);
        if (foundry && !foundry->production && !W2_HasResearch(me, id) && afford(product)) {
            CHECK(G_BuildOrder(foundry, product->ui_id));
        }
    }
    if (tic % 30 != 5) {
        return 0;
    }
    int step = party->plan;
    while (plan[step].type && completed(plan[step].type, (orc ? plan[step].horde : plan[step].human) - 1)) {
        ++step;
        party->ordered = 0;
    }
    party->plan = step;
    int     type    = plan[step].type;
    mobj_t *builder = NULL;
    if (type && !(mobjinfo[type + orc].w2.flags & W2_STRUCTURE)) {
        RTS_RUN(recruit(type));
    } else if (type && (!party->ordered || tic - party->ordered > 5000) && afford(G_ModelProductByClassType(NULL, RTS_PRODUCT_BUILDING, type + orc))) {
        bool platform = type == MT_HUMAN_OIL_PLATFORM;
        for (int w = 0; w < (platform ? 1 : 6); ++w) {
            mobj_t *unit = completed(platform ? MT_HUMAN_OIL_TANKER : MT_PEASANT, w);
            if (!unit || !(unit->traits & MF_SELECTABLE) || unit->w2.build_phase) {
                continue;
            }
            ivec2_t site = {25, 1};
            if ((!platform || orc) && !W2_FindBuildSite(me, type + orc, &site)) {
                break;
            }
            CHECK(G_ConstructOrder(unit, type + orc, site));
            builder        = unit;
            party->ordered = tic;
            break;
        }
    }
    for (int w = 0; w < 6; ++w) {
        mobj_t *unit = completed(MT_PEASANT, w);
        if (unit && unit != builder && (unit->traits & MF_SELECTABLE) && !unit->w2.build_phase && !unit->harvest.phase) {
            CHECK(gather(unit, w >= 3));
        }
    }
    return 0;
}

static int     destroyers(mobj_t **ships) {
    int n = 0;
    while (n < 9 && (ships[n] = completed(MT_HUMAN_DESTROYER, n))) {
        ++n;
    }
    return n;
}

/* follow the two sea routes, concentrating fire on visible ships before
 * moving on to the enemy yard and platforms */
static int     sail(expedition_t *party, int tic) {
    static const ivec2_t route[2][10] = {
        {{85,  5}, {79, 43}, {25, 55}, {46, 66}, {43, 91}, {54, 88}, {63, 90}, {71, 92}, {79, 93}, {82, 94}},
        {{57, 29}, {83,  5}, {84,  4}, {57, 29}, {28, 39}, {13, 38}, {10, 37}, { 5, 33}, {14, 37}, {19, 37}}
    };
    int     start    = orc ? 43000 : 39000;
    mobj_t *ships[9] = {0};
    if (tic == 1 && !orc) {
        ships[0] = completed(MT_HUMAN_DESTROYER, 0);
        CHECK(ships[0]);
        return command(ships, 1, TC_MOVE, (ivec2_t){26, 6}, NULL);
    }
    if (tic < start) {
        if (tic >= 9500 && tic % 240 == 12) {
            /* screen the harbours against the first enemy landing while
             * the foundry researches and the transports are still docked */
            ivec2_t point = orc ? (ivec2_t){52, 64} : (ivec2_t){16, 16};
            int     size  = destroyers(ships);
            int     n     = 0;
            for (int s = 0; s < size; ++s) {
                mobj_t *ship = ships[s];
                if (!ship->attack.target && !P_HasMoveOrder(ship) && distance_to(ship, point) > 4) {
                    ships[n++] = ship;
                }
            }
            return command(ships, n, TC_ATTACK, point, NULL);
        }
        return 0;
    }
    if (party->fleet >= 10 || (tic - start) % 120) {
        return 0;
    }
    int     n      = destroyers(ships);
    int     close  = 0;
    int     best   = INT32_MAX;
    mobj_t *target = NULL;
    ivec2_t goal   = route[orc][party->fleet];
    if (!n) {
        RTS_RUN(recruit(MT_HUMAN_DESTROYER));
        return 0;
    }
    if (!party->sea_order) {
        party->sea_order = tic;
    }
    for (int i = 0; i < n; ++i) {
        close += distance_to(ships[i], goal) <= 6;
    }
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *enemy = (mobj_t *)th;
        if (enemy->owner >= 8 || enemy->owner == consoleplayer || !P_CanTarget(ships[0], enemy) || !P_VisibleTo(ships[0], enemy)) {
            continue;
        }
        int type = enemy->type_id - !orc;
        int rank = type == MT_HUMAN_DESTROYER ? 1 : type == MT_HUMAN_TRANSPORT ? 2 : type == MT_HUMAN_SHIPYARD ? 3 : type == MT_HUMAN_OIL_PLATFORM ? 4 : type == MT_HUMAN_OIL_TANKER ? 5 : type == MT_HUMAN_FOUNDRY || type == MT_HUMAN_REFINERY ? 6 : 0;
        if (!rank) {
            continue;
        }
        for (int i = 0; i < n; ++i) {
            int d = distance_to(ships[i], fixed2_cell(fixed3_xy(enemy->core.position)));
            if (d <= 10 && rank * 100 + d < best) {
                best   = rank * 100 + d;
                target = enemy;
            }
        }
    }
    if (!target && (close * 2 >= n || tic - party->sea_order >= 5000)) {
        party->sea_order = tic;
        if (++party->fleet == 10) {
            return 0;
        }
        goal = route[orc][party->fleet];
    }
    return command(ships, n, TC_ATTACK, goal, target);
}

/* send eight infantry and four archers as two full transports. A single
 * boarding order per group checks that followers can share the last bend. */
static int     crossing(expedition_t *party, int tic) {
    static const ivec2_t pickup[2][2] = {{{11, 14}, {21, 19}}, {{60, 62}, {66, 58}}};
    static const ivec2_t beach[2][2]  = {{{59, 84}, {64, 87}}, {{14, 34}, {18, 35}}};
    if (tic % 90 || party->landed) {
        return 0;
    }
    mobj_t *ships[2] = {completed(MT_HUMAN_TRANSPORT, 0), completed(MT_HUMAN_TRANSPORT, 1)};
    CHECK(ships[0] && ships[1]);
    if (!party->pickup) {
        party->pickup = tic;
        for (int i = 0; i < 2; ++i) {
            RTS_RUN(command(&ships[i], 1, TC_MOVE, pickup[orc][i], NULL));
        }
    } else if (tic == party->pickup + 360) {
        for (int i = 0; i < 2; ++i) {
            mobj_t *group[W2_SEATS] = {0};
            for (int j = 0; j < W2_SEATS; ++j) {
                int k = i * W2_SEATS + j;
                group[j] = k < 8 ? completed(MT_FOOTMAN, k) : completed(MT_ARCHER, k - 8);
                CHECK(group[j]);
                party->troops[k] = group[j]->id;
            }
            RTS_RUN(command(group, W2_SEATS, TC_BOARD, (ivec2_t){0}, ships[i]));
        }
    } else if (!party->sailing && P_PassengerCount(ships[0]) == W2_SEATS && P_PassengerCount(ships[1]) == W2_SEATS) {
        party->sailing = tic;
        for (int i = 0; i < 2; ++i) {
            RTS_RUN(command(&ships[i], 1, TC_UNLOAD, beach[orc][i], NULL));
        }
    } else if (party->sailing && !ships[0]->transport.unloading && !ships[1]->transport.unloading) {
        if (P_PassengerCount(ships[0]) || P_PassengerCount(ships[1])) {
            for (int i = 0; i < 2; ++i) {
                if (P_PassengerCount(ships[i])) {
                    RTS_RUN(command(&ships[i], 1, TC_UNLOAD, beach[orc][1 - i], NULL));
                }
            }
            return 0;
        }
        for (int i = 0; i < 2 * W2_SEATS; ++i) {
            const mobj_t *unit = P_MobjById(party->troops[i]);
            CHECK(unit && !unit->transport.boarded && (orc ? fixed_floor_int(unit->core.position.x) < 50 : fixed_floor_int(unit->core.position.x) > 50));
        }
        party->landed = tic;
        printf("CD %s mission 4 embarked 12 at %d, landed 12 at %d\n", orc ? "Orc" : "Human", party->sailing, tic);
    }
    return 0;
}

static int     protect_home(expedition_t *party, int tic) {
    if (orc && tic >= 43000 && tic % 120 == 0) {
        mobj_t *guards[9] = {0};
        mobj_t *target    = NULL;
        int     n         = 0;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (unit->remove || unit->hp <= 0 || unit->transport.carrier || !(unit->traits & MF_MOBILE) || (unit->traits & MF_NOBLOCKMAP) || fixed_floor_int(unit->core.position.x) < 52 || fixed_floor_int(unit->core.position.y) < 58) {
                continue;
            }
            if (unit->owner == consoleplayer && (unit->type_id == MT_GRUNT || unit->type_id == MT_AXETHROWER) && n < 9) {
                guards[n++] = unit;
            }
            if (unit->owner == 1 && (unit->type_id == MT_FOOTMAN || unit->type_id == MT_ARCHER) && P_VisibleToPlayer(unit)) {
                target = unit;
            }
        }
        if (target) {
            RTS_RUN(command(guards, n, TC_ATTACK, (ivec2_t){0}, target));
        }
    }
    if (!party->sailing || tic % 60) {
        return 0;
    }
    if (!completed(MT_FOOTMAN, 13) || !completed(MT_ARCHER, 8)) {
        RTS_RUN(recruit(!completed(MT_FOOTMAN, 10) || completed(MT_ARCHER, 7) ? MT_FOOTMAN : MT_ARCHER));
    }
    for (int i = 0; orc && party->guard_count < 3; ++i) {
        mobj_t *guard = completed(MT_FOOTMAN, i);
        if (!guard) {
            break;
        }
        if (guard->transport.carrier || fixed_floor_int(guard->core.position.x) < 45) {
            continue;
        }
        bool posted = false;
        for (int j = 0; j < party->guard_count; ++j) {
            posted |= party->guards[j] == guard->id;
        }
        if (!posted) {
            party->guards[party->guard_count++] = guard->id;
            RTS_RUN(command(&guard, 1, TC_ATTACK, (ivec2_t){59, 68}, NULL));
        }
    }
    return 0;
}

static int     cover_beach(int elapsed) {
    mobj_t *ships[9] = {0};
    int     n        = destroyers(ships);
    if (!n || elapsed % 180) {
        return 0;
    }
    if (!orc) {
        if (elapsed == 0 || elapsed == 2520 || elapsed == 5580 || elapsed == 9000) {
            ivec2_t point = elapsed == 2520 ? (ivec2_t){61, 87} : elapsed == 9000 ? (ivec2_t){80, 92} : (ivec2_t){72, 87};
            return command(ships, n, TC_ATTACK, point, NULL);
        }
    } else if (!elapsed || elapsed == 7200) {
        return command(ships, n, TC_ATTACK, elapsed ? (ivec2_t){18, 33} : (ivec2_t){21, 59}, NULL);
    } else if (elapsed < 6500) {
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *well = (mobj_t *)th;
            if (well->type_id == MT_HUMAN_OIL_PLATFORM && well->owner == 1 && well->hp > 0 && P_VisibleTo(ships[0], well)) {
                return command(ships, n, TC_ATTACK, (ivec2_t){0}, well);
            }
        }
        if (elapsed > 4500) {
            return command(ships, n, TC_ATTACK, (ivec2_t){9, 33}, NULL);
        }
    }
    return 0;
}

static int     advance_inland(expedition_t *party, int tic) {
    static const ivec2_t patrol[2][8] = {
        {{61, 83}, {69, 84}, {77, 84}, {83, 83}, {88, 90}, {92, 86}, {83, 77}, {79, 82}},
        {{26, 21}, {21, 19}, {13, 19}, { 8, 24}, { 7, 11}, {12,  8}, {18,  6}, {14, 24}}
    };
    if (!party->landed || tic % 90) {
        return 0;
    }
    int elapsed = tic - party->landed;
    RTS_RUN(cover_beach(elapsed));
    bool    sweep                 = !orc && elapsed > 16000;
    ivec2_t goal                  = sweep ? (ivec2_t){62, 75} : patrol[orc][party->march % 8];
    mobj_t *group[2 * W2_SEATS]   = {0};
    int     n                     = 0;
    int     close                 = 0;
    for (int k = 0; k < 2 * W2_SEATS; ++k) {
        mobj_t *unit = P_MobjById(party->troops[k]);
        if (unit && unit->hp > 0) {
            group[n++] = unit;
            close     += distance_to(unit, goal) < 4;
        }
    }
    CHECK(n);
    mobj_t *target = NULL;
    int     best   = INT32_MAX;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *enemy = (mobj_t *)th;
        if (enemy->owner >= 8 || enemy->owner == consoleplayer || enemy->type_id > W2_TYPE_COUNT || (mobjinfo[enemy->type_id].w2.flags & W2_SEA) || !P_CanTarget(group[0], enemy) || !P_VisibleTo(group[0], enemy)) {
            continue;
        }
        int rank = enemy->traits & MF_ATTACK ? 1 : enemy->traits & MF_MOBILE ? 2 : 3;
        for (int j = 0; j < n; ++j) {
            int d     = distance_to(group[j], fixed2_cell(fixed3_xy(enemy->core.position)));
            int score = rank * 10000 + d * 100 + enemy->hp / 4;
            if (d <= (rank == 3 ? 6 : 8) && score < best) {
                best   = score;
                target = enemy;
            }
        }
    }
    if (!target && party->land_order && (close * 2 >= n || tic - party->land_order > 4000)) {
        ++party->march;
        party->land_order = 0;
        if (!sweep) {
            goal = patrol[orc][party->march % 8];
        }
    }
    if (!party->land_order) {
        party->land_order = tic;
    }
    if (target || tic == party->land_order || elapsed % 360 == 0) {
        return command(group, n, TC_ATTACK, goal, target);
    }
    return 0;
}

static int     islands(RtsGameModel *model) {
    expedition_t party = {0};
    for (int tic = 0; tic < 145000 && !level.outcome; ++tic) {
        RTS_RUN(equip(&party, tic));
        RTS_RUN(sail(&party, tic));
        if (party.fleet == 10) {
            RTS_RUN(crossing(&party, tic));
        }
        RTS_RUN(protect_home(&party, tic));
        RTS_RUN(advance_inland(&party, tic));
        RTS_RUN(advance(model));
    }
    CHECK(party.landed && level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 4 won through production, naval combat and a landing in %d ticks, digest %08x\n", orc ? "Orc" : "Human", leveltime, G_Consistency());
    return 0;
}

/* escort Cho'gall through the line of archers. Issue only normal
 * commands and keep the hero behind the siege party at the start. */
static int     chogall(RtsGameModel *model) {
    for (int t = 0; t < 10000 && !level.outcome; ++t) {
        if (t % 260 == 1) {
            mobj_t    *army[24] = {0};
            mobj_t    *hero     = NULL;
            int        n        = 0;
            ivec2_t    circle   = {87, 90};
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function != P_MobjThinker || unit->owner != consoleplayer || unit->remove || unit->hp <= 0 || !(unit->traits & MF_MOBILE) || unit->transport.boarded) {
                    continue;
                }
                if (unit->type_id == MT_CHOGALL) {
                    hero = unit;
                } else if ((unit->traits & MF_ATTACK) && n < 24) {
                    army[n++] = unit;
                }
            }
            RTS_RUN(command(army, n, TC_ATTACK, circle, NULL));
            if (hero && t >= 1600) {
                RTS_RUN(command(&hero, 1, TC_MOVE, circle, NULL));
            }
        }
        RTS_RUN(advance(model));
    }
    CHECK(level.outcome == OUTCOME_VICTORY);
    printf("PASS: Orc mission 6 escorted Cho'gall to the circle in %d ticks, digest %08x\n", leveltime, G_Consistency());
    return 0;
}

/* the remaining scenarios share a player strategy. Attack-move towards
 * known objectives, only selecting enemies when they become visible. */
static int     campaign_turn(int tic) {
    static const ivec2_t objectives[W2_LAST_LEVEL + 1][2] = {
        [ 5] = {{111, 43}, { 36,105}}, [ 6] = {{ 19, 86}, { 87, 90}},
        [ 7] = {{ 73, 73}, { 59,  2}}, [ 8] = {{ 15, 13}, { 76, 72}},
        [ 9] = {{ 91, 90}, { 66, 22}}, [10] = {{112, 28}, { 40,  7}},
        [11] = {{ 78, 10}, { 25,123}}, [12] = {{ 48, 19}, { 72, 22}},
        [13] = {{ 53, 55}, { 61, 58}}, [14] = {{ 60, 38}, { 64,  9}},
        [15] = {{  6,  5}, { 47, 13}}, [16] = {{ 71, 57}, { 89, 38}},
        [17] = {{ 61, 13}, { 86, 63}}, [18] = {{ 13, 65}, { 62, 56}},
        [19] = {{ 66, 48}, { 86,  6}}, [20] = {{ 70, 99}, { 24,  8}},
        [21] = {{ 69, 86}, { 94,124}}, [22] = {{ 55, 68}, { 53, 20}},
        [23] = {{ 63, 17}, { 10, 10}}, [24] = {{ 18, 51}, {115,  7}},
        [25] = {{ 20, 83}, { 93, 92}}, [26] = {{ 26, 78}, { 28, 77}}
    };
    ivec2_t goal = objectives[number][orc];
    CHECK(L_Contains(&level, goal.x, goal.y));
    mobj_t *army[W2_MAX_UNITS];
    mobj_t *fleet[W2_MAX_UNITS];
    mobj_t *escort[W2_MAX_UNITS];
    mobj_t *ship     = NULL;
    mobj_t *builder  = NULL;
    int     soldiers = 0;
    int     ships    = 0;
    int     rescued  = 0;
    int     workers  = 0;
    bool    building = false;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->owner != consoleplayer || unit->remove || unit->hp <= 0 || unit->type_id > W2_TYPE_COUNT) {
            continue;
        }
        building |= unit->w2.build_phase != 0;
        if (!(unit->traits & MF_MOBILE) || !(unit->traits & MF_SELECTABLE) || !G_UnitCommandable(unit)) {
            continue;
        }
        int type = unit->type_id;
        if (P_IsTransport(unit)) {
            if (!ship || P_PassengerCount(unit)) {
                ship = unit;
            }
        } else if (type == MT_PEASANT + orc) {
            if (!unit->w2.build_phase) {
                if (!builder || !unit->harvest.phase) {
                    builder = unit;
                }
                if (!unit->harvest.phase) {
                    gather(unit, workers % 3 == 2);
                }
            }
            ++workers;
        } else if (mobjinfo[type].w2.attributes & W2_HERO || (!orc && number == 10 && type == MT_ATTACK_PEASANT)) {
            if (rescued < W2_MAX_UNITS) {
                escort[rescued++] = unit;
            }
        } else if (unit->traits & MF_ATTACK) {
            if (mobjinfo[type].w2.domain == W2_DOMAIN_SEA) {
                if (ships < W2_MAX_UNITS) {
                    fleet[ships++] = unit;
                }
            } else if (soldiers < W2_MAX_UNITS && !unit->transport.carrier) {
                army[soldiers++] = unit;
            }
        }
    }

    w2_food_t food = w2_food(consoleplayer);
    if (builder && !building) {
        int site = 0;
        if (!W2_OwnerHas(consoleplayer, MT_TOWN_HALL + orc)) {
            site = MT_TOWN_HALL;
        } else if (food.used + food.queued >= food.supply) {
            site = MT_FARM;
        } else if (!completed(MT_HUMAN_BARRACKS, 0)) {
            site = MT_HUMAN_BARRACKS;
        } else if (!completed(MT_ELVEN_LUMBER_MILL, 0)) {
            site = MT_ELVEN_LUMBER_MILL;
        } else if (!completed(MT_HUMAN_SHIPYARD, (number == 19 && !orc) ? 2 : (number == 21 && orc) ? 4 : 0)) {
            site = MT_HUMAN_SHIPYARD;
        }
        ivec2_t cell;
        if (site && afford(G_ModelProductByClassType(NULL, RTS_PRODUCT_BUILDING, site + orc)) && W2_FindBuildSite(consoleplayer, site + orc, &cell)) {
            CHECK(G_ConstructOrder(builder, site + orc, cell));
        }
    }
    if (!completed(MT_PEASANT, 5)) {
        RTS_RUN(recruit(MT_PEASANT));
    }
    RTS_RUN(recruit(soldiers % 3 == 2 && completed(MT_ELVEN_LUMBER_MILL, 0) ? MT_ARCHER : MT_FOOTMAN));
    RTS_RUN(recruit(MT_HUMAN_DESTROYER));

    /* rescue Uther from the isolated northwest shore before sailing to
     * the circle. An existing pickup persists until the ship docks. */
    if (number == 9 && !orc) {
        mobj_t *hero = completed(MT_UTHER_LIGHTBRINGER, 0);
        if (hero && hero->transport.carrier) {
            ship = P_MobjById(hero->transport.carrier);
        }
        if (hero && ship && !hero->transport.carrier && distance_to(hero, goal) > 40) {
            RTS_RUN(command(&hero, 1, TC_BOARD, goal, ship));
        }
        if (hero && ship && hero->transport.boarded && !ship->transport.unloading) {
            RTS_RUN(command(&ship, 1, TC_UNLOAD, (ivec2_t){73, 85}, NULL));
        }
        if (hero && !hero->transport.carrier && distance_to(hero, goal) <= 40) {
            RTS_RUN(command(&hero, 1, TC_MOVE, goal, NULL));
        }
        return command(fleet, ships, TC_ATTACK, hero && hero->transport.boarded ? (ivec2_t){72, 74} : (ivec2_t){23, 25}, NULL);
    }
    if (number == 10 && !orc) {
        RTS_RUN(command(escort, rescued, TC_MOVE, goal, NULL));
        goal = (ivec2_t){111, 110};
    }
    if (number == 15 && !orc) {
        if (tic < 2400) {
            goal = (ivec2_t){15, 90};
        } else if (tic < 7200) {
            goal = (ivec2_t){70, 4};
        }
        RTS_RUN(command(escort, rescued, TC_MOVE, goal, NULL));
    }
    if (number == 15 && orc && !G_ModelHasActorType(NULL, consoleplayer, MT_GROM_HELLSCREAM)) {
        goal = (ivec2_t){4, 38};
    }
    mobj_t *target = NULL;
    for (thinker_t *th = thinkercap.next; soldiers && th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->owner == consoleplayer || unit->remove || unit->hp <= 0 || !P_VisibleToPlayer(unit) || !P_CanTarget(army[0], unit)) {
            continue;
        }
        if (!target || distance_to(unit, goal) < distance_to(target, goal)) {
            target = unit;
        }
    }
    if (number == 19 && orc) {
        return command(army, soldiers, TC_MOVE, goal, NULL);
    }
    RTS_RUN(command(fleet, ships, TC_ATTACK, goal, NULL));
    return command(army, soldiers, TC_ATTACK, goal, target);
}

/* hold north of the portal until Kurdran deals with his pursuer, then
 * concentrate fire on the portal from outside the guard tower range. */
static int     dark_portal(RtsGameModel *model) {
    ivec2_t watch = {27, 71};
    while (!level.outcome) {
        if (leveltime % 75 == 1 || leveltime == 2000) {
            mobj_t *hero   = completed(MT_KURDRAN, 0);
            mobj_t *portal = NULL;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && unit->type_id == MT_DARK_PORTAL && unit->hp > 0 && !unit->remove && P_VisibleToPlayer(unit)) {
                    portal = unit;
                }
            }
            if (hero) {
                if (leveltime == 2000 && portal) {
                    RTS_RUN(command(&hero, 1, TC_ATTACK, watch, portal));
                } else if (distance_to(hero, watch) < 3 && hero->move_only) {
                    RTS_RUN(command(&hero, 1, TC_STAND_GROUND, watch, NULL));
                } else if (!hero->attack.target && portal && distance_to(hero, watch) < 3 && leveltime > 1500) {
                    RTS_RUN(command(&hero, 1, TC_ATTACK, watch, portal));
                } else if (!hero->attack.target && !P_HasMoveOrder(hero)) {
                    RTS_RUN(command(&hero, 1, TC_MOVE, watch, NULL));
                }
            }
        }
        RTS_RUN(advance(model));
    }
    return 0;
}

static int     orders(RtsGameModel *model) {
    if (!orc && number == 26) {
        return dark_portal(model);
    }
    switch (number) {
    case 1:
        return tutorial(model);
    case 2:
        return escort(model);
    case 3:
        return oil_fields(model);
    case 4:
        return islands(model);
    case 6:
        if (orc) {
            return chogall(model);
        }
        break;
    }
    while (!level.outcome) {
        if (leveltime % 180 == 1) {
            RTS_RUN(campaign_turn(leveltime));
        }
        RTS_RUN(advance(model));
    }
    return 0;
}

static int     play(const char *root) {
    char path[1200];
    CHECK(w2_extract_campaign_level(root, number, orc, path, sizeof(path)));
    W2_SetCampaign(number, orc);
    RtsGameModelConfig config = {.data_root = root, .map_path = path};
    RtsGameModel      *model  = rts_game_model_create();
    CHECK(model && rts_game_model_load(model, &config));
    int         result = orders(model);
    bool        won    = level.outcome == OUTCOME_VICTORY;
    const char *status = won ? "victory" : level.outcome == OUTCOME_DEFEAT ? "defeat" : result == 2 ? "timeout" : "error";
    printf("mission=%02d%c status=%s ticks=%d hash=%08x\n", number, orc ? 'o' : 'h', status, leveltime, G_Consistency());
    M_ClearMenus();
    rts_game_model_destroy(model);
    CHECK(!remove(path));
    return won && !result ? 0 : 1;
}

static mobj_t *add(int type, int x, int y) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0), type);
    assert(unit);
    unit->owner      = consoleplayer;
    unit->team       = consoleplayer;
    unit->allegiance = ALLEGIANCE_PLAYER;
    return unit;
}

/* human 10 counts four different rescued peasants. Restore after two,
 * leaving both of them inside the marker until the next sample. */
static int     save_escort(app_t *app, AiContext *ai, hudtext_t *hud) {
    w2_mission_t *mission = level.mission;
    mobjlist_t    list    = P_ListMobjs();
    mobj_t       *scout   = completed(MT_FOOTMAN, 0);
    mobj_t       *circle  = NULL;
    for (int i = 0; i < list.count; ++i) {
        if (list.items[i]->type_id == MT_CIRCLE_OF_POWER) {
            circle = list.items[i];
            break;
        }
    }
    CHECK(scout && circle && mission->prisoners[7]);
    irect_t area = P_MobjCells(circle);
    for (int i = 0; i < 4; ++i) {
        mobj_t *unit = P_MobjById(mission->prisoners[i]);
        CHECK(unit && unit->type_id == MT_ATTACK_PEASANT);
        scout->core.position = unit->core.position;
        G_MissionTicker(&level, list.items, &list.count, NULL, RTS_TICK_MS);
        CHECK(unit->owner == consoleplayer);
        if (i < 2) {
            unit->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){area.x + i, area.y}), 0);
        }
    }
    mission->progress.circle_wait = 0;
    G_LevelObjectives(list.items, list.count);
    CHECK(mission->progress.escorted == 2 && !level.outcome);
    P_FreeMobjList(&list);

    /* simulate the blocked planes found in earlier saves */
    w2_mark_footprint(area.x, area.y, (isize2_t){area.w, area.h});
    void    *data   = NULL;
    size_t   length = 0;
    uint32_t hash   = G_Consistency();
    CHECK(G_SaveGameBlob(&data, &length, "Escort", app, ai, hud));
    W2_VictoryReset();
    CHECK(G_LoadGameBlob(data, length, app, ai, hud) && G_Consistency() == hash);
    free(data);
    list = P_ListMobjs();
    G_MissionTicker(&level, list.items, &list.count, NULL, RTS_TICK_MS);
    for (int i = 0; i < W2_CIRCLE_PERIOD; ++i) {
        G_LevelObjectives(list.items, list.count);
    }
    CHECK(mission->progress.escorted == 2 && !level.outcome);
    for (int i = 0; i < 4; ++i) {
        mobj_t *unit = P_MobjById(mission->prisoners[i]);
        ivec2_t cell = {area.x + i % 2, area.y + i / 2};
        int     tile = L_Index(&level, cell.x, cell.y);
        CHECK(unit && unit->w2.escorted);
        CHECK(!level.cell_solid[tile] && !level.blocked[tile]);
        unit->core.position = fixed3_from_fixed2(fixed2_cell_center(cell), 0);
    }
    for (int i = 0; i < W2_CIRCLE_PERIOD + W2_OBJECTIVE_PERIOD && !level.outcome; ++i) {
        G_LevelObjectives(list.items, list.count);
    }
    CHECK(mission->progress.escorted == 4 && level.outcome == OUTCOME_VICTORY);
    puts("PASS: Human mission 10 restored two arrivals, reopened four tiles and counted two more");
    P_FreeMobjList(&list);
    M_ClearMenus();
    return 0;
}

static int     save_opening(const char *root, const char *path) {
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = root, .map_path = path};
    CHECK(model && rts_game_model_load(model, &config));
    const w2_mission_t *mission = level.mission;
    CHECK(mission && mission->campaign.number == number && mission->campaign.orc == orc);
    if (!orc && number == 8 && w2_expansion_strings()) {
        /* cc26c530 saved three opponents and no program for the rebels */
        w2_scripts_t old = mission->scripts;
        CHECK(old.player[4].pc && old.player[0].pc);
        old.player[4] = (w2_script_t){0};
        old.signature = UINT32_C(0xdba2bff0);
        old.player[0].wait = 123;
        w2_scripts_t corrupt = old;
        corrupt.signature ^= 1;
        w2_migrate_rebels(&corrupt);
        CHECK(!w2_scripts_restore(&corrupt));
        w2_migrate_rebels(&old);
        CHECK(old.signature == mission->scripts.signature && old.player[4].pc == mission->scripts.player[4].pc && old.player[0].wait == 123);
    }
    if (!orc && number == 12) {
        CHECK(consoleplayer == 1 && completed(MT_MAGE, 1) && completed(MT_HUMAN_TRANSPORT, 0));
        CHECK(!W2_Banned(consoleplayer, G_ModelProductByClassType(model, RTS_PRODUCT_UPGRADE, W2_UPGRADE_POLYMORPH)));
        CHECK(!W2_Banned(consoleplayer, G_ModelProductByClassType(model, RTS_PRODUCT_UPGRADE, W2_UPGRADE_BLIZZARD)));
    }
    if (orc && number == 14) {
        CHECK(consoleplayer == 0 && completed(MT_KNIGHT, 0) && !completed(MT_HUMAN_SHIPYARD, 0));
        CHECK(!W2_Banned(consoleplayer, G_ModelProductByClassType(model, RTS_PRODUCT_UPGRADE, W2_UPGRADE_UNHOLY_ARMOR)));
        CHECK(!W2_Banned(consoleplayer, G_ModelProductByClassType(model, RTS_PRODUCT_UPGRADE, W2_UPGRADE_DEATH_AND_DECAY)));
    }
    if (number == 2 && orc) {
        int guards = 0;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            const mobj_t *unit = (const mobj_t *)th;
            if (th->function == P_MobjThinker && unit->owner == 1 && w2_guarding(unit)) {
                ++guards;
            }
        }
        CHECK(guards == 11);
    }
    for (int i = 0; i < RTS_TICRATE * 60; ++i) {
        CHECK(rts_game_model_tick(model, RTS_TICK_MS) && !level.outcome);
        if (!orc && number == 8 && i + 1 == RTS_TICRATE) {
            int rebels = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                const mobj_t *unit = (const mobj_t *)th;
                if (th->function == P_MobjThinker && unit->owner == 4 && unit->type_id == MT_PEASANT) {
                    CHECK(unit->attack.target && (unit->attack.target->owner == 2 || unit->attack.target->owner == 6));
                    CHECK(!unit->harvest.phase);
                    ++rebels;
                }
            }
            CHECK(rebels == 7);
        }
    }
    for (int p = 0; p < AI_MAX_TEAMS; ++p) {
        bool active = G_AiInterface()->player_level(&level, p) != AI_LEVEL_NONE;
        CHECK((mission->scripts.player[p].pc != 0) == active);
    }

    app_t      app    = {.win = {640, 480}};
    hudtext_t  hud    = {0};
    AiContext *ai     = rts_game_model_ai(model);
    uint32_t   hash   = G_Consistency();
    void      *data   = NULL;
    size_t     length = 0;
    CHECK(G_SaveGameBlob(&data, &length, "Campaign check", &app, ai, &hud));
    CHECK(G_LoadGameBlob(data, length, &app, ai, &hud) && G_Consistency() == hash);
    printf("%02d%c: %d ticks, restored %08x\n", number, orc ? 'o' : 'h', leveltime, hash);
    free(data);
    if (!orc && number == 10) {
        RTS_RUN(save_escort(&app, ai, &hud));
    }
    rts_game_model_destroy(model);
    return 0;
}

/* unit 100 at (65,21) selects REGM 0x4001 in entry 209. Compare the
 * CD 0x1f7d4 result for every on-map origin of both required buildings. */
static int     region(void) {
    static const struct {
        int      type;
        int      eligible;
        uint32_t hash;
    } cases[] = {
        {MT_ORC_SHIPYARD, 694, 0x886a2511},
        {MT_FORTRESS,     754, 0xb4269ebb}
    };
    CHECK(level.width == 96 && level.height == 96);
    for (int i = 0; i < 2; ++i) {
        int      type     = cases[i].type;
        mobj_t   building = {.type_id = type, .hp = 1, .info = &actor_types[type - 1]};
        isize2_t foot     = building.info->footprint;
        uint32_t hash     = UINT32_C(2166136261);
        int      eligible = 0;
        for (int y = 0; y + foot.h <= level.height; ++y) {
            for (int x = 0; x + foot.w <= level.width; ++x) {
                building.core.position = (fixed3_t){FIXED_FROM_INT(x) + foot.w * (FIXED_ONE / 2), FIXED_FROM_INT(y) + foot.h * (FIXED_ONE / 2), 0};
                bool match = w2_in_region(&building);
                eligible += match;
                hash      = (hash ^ match) * UINT32_C(16777619);
            }
        }
        printf("CD Orc 9, type %d, %d eligible origins, digest %08x\n", type, eligible, hash);
        CHECK(hash == cases[i].hash && eligible == cases[i].eligible);
    }
    return 0;
}

/* exercise the PUD slots, contact transfers and objective predicates.
 * fast-forward only the world conditions, never the level outcome */
static int     scenario(const char *root) {
    char path[1200];
    CHECK(w2_extract_campaign_level(root, number, orc, path, sizeof(path)));
    W2_SetCampaign(number, orc);
    /* the full run adds both naval expeditions and the Cho'gall escort */
    if (number == 1 || (w2_expansion_strings() && (number == 2 || (soak && (number <= 4 || (number == 6 && orc)))))) {
        RtsGameModelConfig config = {.data_root = root, .map_path = path};
        if (number == 1 && orc && w2_expansion_strings()) {
            RTS_RUN(orc_routes(&config));
        }
        RtsGameModel *model = rts_game_model_create();
        CHECK(model && rts_game_model_load(model, &config));
        RTS_RUN(orders(model));
        M_ClearMenus();
        rts_game_model_destroy(model);
        W2_SetCampaign(number, orc);
    }
    if (soak) {
        RTS_RUN(save_opening(root, path));
        W2_SetCampaign(number, orc);
    }
    CHECK(G_DoLoadLevel(path, &level) && P_LoadThings(path) > 0);
    CHECK(remove(path) == 0);

    w2_mission_t   *mission = level.mission;
    const w2_pud_t *pud     = level.native_data;
    mobjlist_t      list    = P_ListMobjs();
    mobj_t         *scout   = NULL;
    mobj_t         *circle  = NULL;
    mobj_t         *portal  = NULL;
    mobj_t         *khadgar = NULL;
    CHECK(mission && mission->campaign.number == number && mission->campaign.orc == orc);
    mission->progress.countdown = 0;
    G_LevelObjectives(list.items, list.count);
    CHECK(!level.outcome);
    for (int i = 0; i < list.count; ++i) {
        mobj_t *unit = list.items[i];
        if (unit->owner == consoleplayer && (unit->traits & (MF_MOBILE | MF_FLY)) == MF_MOBILE) {
            scout = unit;
        }
        if (unit->type_id == MT_CIRCLE_OF_POWER) {
            circle = unit;
        }
        if (unit->type_id == MT_DARK_PORTAL) {
            portal = unit;
        }
        if (unit->type_id == MT_KHADGAR) {
            khadgar = unit;
        }
    }
    CHECK(scout);
    if (circle) {
        irect_t footprint = P_MobjCells(circle);
        for (int y = footprint.y; y < footprint.y + footprint.h; ++y) {
            for (int x = footprint.x; x < footprint.x + footprint.w; ++x) {
                CHECK(L_Contains(&level, x, y) && !level.cell_solid[L_Index(&level, x, y)]);
                CHECK(!W2_BuildCellClear(MT_FARM + orc, (ivec2_t){x, y}, NULL));
            }
        }
    }
    if (number == 1) {
        CHECK(!W2_SiteAllowed(consoleplayer, MT_PEASANT + orc, MT_ELVEN_LUMBER_MILL + orc));
        CHECK(W2_SiteAllowed(consoleplayer, MT_PEASANT + orc, MT_FARM + orc));
        CHECK(W2_SiteAllowed(consoleplayer, MT_PEASANT + orc, MT_HUMAN_BARRACKS + orc));
    }
    for (int i = 0; i < list.count; ++i) {
        mobj_t *unit = list.items[i];
        if (unit->owner >= 8 || (pud->owners[unit->owner] != 6 && pud->owners[unit->owner] != 7)) {
            continue;
        }
        scout->core.position = unit->core.position;
        G_MissionTicker(&level, list.items, &list.count, NULL, RTS_TICK_MS);
        CHECK(unit->owner == consoleplayer && unit->team == consoleplayer && unit->allegiance == ALLEGIANCE_PLAYER);
    }

    size_t   size  = G_SaveExtraSize();
    uint8_t *saved = malloc(size);
    CHECK(saved);
    G_SaveExtra(saved);
    w2_progress_t before = mission->progress;
    W2_VictoryReset();
    CHECK(G_LoadExtra(saved, size));
    CHECK(!memcmp(&mission->progress, &before, sizeof(before)));
    CHECK(!G_LoadExtra(saved, size - 1));
    /* the previous extra block ended at the last map plane */
    CHECK(G_LoadExtra(saved, size - sizeof(before)));
    CHECK(!mission->progress.escorted && !mission->progress.rescued);
    CHECK(G_LoadExtra(saved, size));
    free(saved);

    int lost_type = 0;
    if (!orc && number == 15) {
        lost_type = MT_ALLERIA;
    } else if (orc && number == 15) {
        lost_type = MT_GROM_HELLSCREAM;
    } else if (orc && number == 19) {
        lost_type = MT_DRAGON_ROOST;
    } else if (!orc && number == 24) {
        lost_type = MT_KURDRAN;
    } else if (!orc && number == 26) {
        lost_type = MT_KHADGAR;
    }
    if (lost_type) {
        mobj_t *lost = NULL;
        for (int i = 0; i < list.count; ++i) {
            if (list.items[i]->type_id == lost_type) {
                lost = list.items[i];
                break;
            }
        }
        CHECK(lost);
        int hp = lost->hp;
        lost->hp = 0;
        mission->progress.countdown   = 0;
        mission->progress.circle_wait = 0;
        G_LevelObjectives(list.items, list.count);
        CHECK(level.outcome == OUTCOME_DEFEAT);
        M_ClearMenus();
        W2_VictoryReset();
        mission->progress = before;
        lost->hp = hp;
    }

    for (int i = 0; i < list.count; ++i) {
        mobj_t *unit = list.items[i];
        if (unit->owner != consoleplayer && G_PlayerSide(unit->owner)) {
            unit->hp = 0;
        } else if (circle && unit->owner == consoleplayer && (unit->traits & MF_MOBILE)) {
            unit->core.position = circle->core.position;
        }
    }
    if (number == 1) {
        for (int i = 0; i < 3; ++i) {
            add(MT_FARM + orc, 5 + i * 3, 5);
        }
        add(MT_HUMAN_BARRACKS + orc, 5, 10);
    } else if (number == 3) {
        add(MT_HUMAN_SHIPYARD + orc, 5, 10);
        for (int i = 0; i < 4; ++i) {
            add(MT_HUMAN_OIL_PLATFORM + orc, 5 + i * 3, 5);
        }
    } else if (!orc && (number == 8 || number == 18)) {
        add(MT_CASTLE, 8, 8);
    } else if (orc && number == 9) {
        CHECK(circle && pud->regions && pud->circle_cell == L_Index(&level, 65, 21) && pud->regions[pud->circle_cell] == 0x4001);
        RTS_RUN(region());
        add(MT_FORTRESS, 55, 20);
        add(MT_ORC_SHIPYARD, 50, 30);
    } else if (!orc && number == 14) {
        CHECK(portal);
        portal->hp = 0;
    } else if ((!orc && number == 19) || (orc && number == 21)) {
        for (int i = 0; i < (orc ? 5 : 3); ++i) {
            add(MT_HUMAN_SHIPYARD + orc, 5 + i * 4, 5);
        }
    } else if (number == W2_LAST_LEVEL) {
        CHECK(portal);
        if (orc) {
            scout->core.position = portal->core.position;
            G_MissionTicker(&level, list.items, &list.count, NULL, RTS_TICK_MS);
            CHECK(portal->owner == 15);
        } else {
            CHECK(khadgar);
            P_DamageMobj(portal, NULL, portal->hp);
            CHECK(portal->hp <= 0);
        }
    }
    P_FreeMobjList(&list);
    list = P_ListMobjs();
    int triggers = number == 2 && !orc ? 120 : 1;
    for (int t = 0; t < triggers && !level.outcome; ++t) {
        mission->progress.countdown   = 0;
        mission->progress.circle_wait = 0;
        G_LevelObjectives(list.items, list.count);
    }
    CHECK(level.outcome == OUTCOME_VICTORY);
    M_ClearMenus();
    P_FreeMobjList(&list);
    P_FreeLevel(&level);
    P_InitThinkers();
    return 0;
}

static int     suite(const char *root, bool fleet) {
    int last = w2_expansion_strings() ? W2_LAST_LEVEL : W2_CAMPAIGN_LEVELS;
    int maps = 0;
    for (number = 1; number <= last; ++number) {
        for (int race = 0; race < 2; ++race) {
            orc = race != 0;
            if (fleet) {
                if (number != (orc ? 14 : 12)) {
                    continue;
                }
                /* exercise the portable name used in demos before the menu
                 * extracts a temporary file and sets its campaign explicitly */
                RTS_RUN(save_opening(root, orc ? "campaign-level14o.pud" : "campaign-level12h.pud"));
            }
            RTS_RUN(scenario(root));
            ++maps;
        }
    }
    printf("PASS: %d real PUDs, opening state, rescues, mission data round trips and victory conditions\n", maps);
    return 0;
}

int            main(int argc, char **argv) {
    bool        single = argc > 1 && !strcmp(argv[1], "--play");
    const char *root   = argc > 1 && !single ? argv[1] : "data/WAR2";
    char        dir[]  = "/tmp/open-rts-war2-XXXXXX";
    if (single) {
        CHECK(argc == 3 || argc == 4);
        const char *mission = argv[2];
        CHECK(strlen(mission) == 3 && strspn(mission, "0123456789") == 2 && (mission[2] == 'h' || mission[2] == 'o'));
        number = atoi(mission);
        orc    = mission[2] == 'o';
        CHECK(number >= 1 && number <= W2_LAST_LEVEL);
        budget = 145000;
        if (argc == 4) {
            char *end;
            long  ticks = strtol(argv[3], &end, 10);
            CHECK(!*end && ticks > 0 && ticks <= INT32_MAX);
            budget = (int)ticks;
        }
    }
    soak = argc > 2 && !strcmp(argv[2], "--soak");
    CHECK(mkdtemp(dir) && !setenv("OPEN_RTS_USER_DIR", dir, 1));
    app_t app = {.win = {640, 480}};
    G_InitGame();
    P_InitThinkers();
    CHECK(M_Init(&app, root));
    int result = single ? play(root) : suite(root, argc > 2 && !strcmp(argv[2], "--fleet"));
    M_Shutdown();
    char profile[1200];
    M_PathJoin(profile, sizeof(profile), dir, "campaign.bin");
    remove(profile);
    CHECK(!rmdir(dir));
    return result;
}
