#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

static int  number;
static bool orc;
static bool soak;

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
            CHECK(rts_game_model_tick(model, RTS_TICK_MS));
        }
        CHECK(stock[r] >= price);
    }
    for (int i = 0; i < 4; ++i) {
        int     type = i == 3 ? army : farm;
        ivec2_t site = {0};
        CHECK(W2_FindBuildSite(consoleplayer, type, &site) && G_ConstructOrder(worker, type, site));
        for (int t = 0; t < 3600 && worker->w2.build_phase && !level.outcome; ++t) {
            CHECK(rts_game_model_tick(model, RTS_TICK_MS));
        }
        CHECK(W2_Tally(consoleplayer)->buildings == i + 1);
    }
    for (int i = 0; i < W2_OBJECTIVE_PERIOD && !level.outcome; ++i) {
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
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
                rescuer = army[2];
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
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    }
    CHECK(freed == captives && level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 2 won through a breach and rescue in %d ticks, %d freed, digest %08x\n", orc ? "Orc" : "Human", leveltime, freed, G_Consistency());
    return 0;
}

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
    int     sail    = orc ? 37900 : 23500;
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
    for (int t = 0; t < 52000 && !level.outcome; ++t) {
        if (t % 30 == 5) {
            mobj_t *builder = NULL;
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
        if (t >= sail && t <= sail + 10000 && (t - sail) % 125 == 0) {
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
                if (enemy->owner == consoleplayer || enemy->remove || enemy->hp <= 0 || (!orc && fixed_floor_int(enemy->core.position.x) < 40)) {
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
                    target = enemy;
                    break;
                }
                if (enemy->type_id == MT_HUMAN_OIL_PLATFORM + !orc && fixed_floor_int(enemy->core.position.x) > 40) {
                    target = enemy;
                }
            }
            if (target && t > sail) {
                CHECK(G_SelectedTiccmd(TC_ATTACK, ships, size, fixed3_xy(target->core.position), target->id));
            } else if (t < sail + 6000) {
                CHECK(G_SelectedTiccmd(TC_ORDER, ships, size, fixed2_cell_center(rally), 0));
            }
        }
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    }
    CHECK(next == count && completed(MT_HUMAN_SHIPYARD, 0) && completed(MT_HUMAN_OIL_PLATFORM, 3));
    CHECK(level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 3 won with a shipyard and four platforms in %d ticks, digest %08x\n", orc ? "Orc" : "Human", leveltime, G_Consistency());
    return 0;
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
        CHECK(unit && unit->type_id == MT_PEASANT);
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
        CHECK(unit && unit->w2.escorted == (i < 2));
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
    }
    const w2_mission_t *mission = level.mission;
    CHECK(mission);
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
    /* the escort and naval routes use the 2X CD maps */
    if (number == 1 || (w2_expansion_strings() && (number == 2 || (number == 3 && soak)))) {
        RtsGameModel       *model  = rts_game_model_create();
        RtsGameModelConfig  config = {.data_root = root, .map_path = path};
        CHECK(model && rts_game_model_load(model, &config));
        RTS_RUN(number == 1 ? tutorial(model) : number == 2 ? escort(model) : oil_fields(model));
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
    } else if (number == 26) {
        lost_type = orc ? MT_DARK_PORTAL : MT_KHADGAR;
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
            CHECK(portal->owner == consoleplayer);
        } else {
            CHECK(khadgar);
            P_DamageMobj(portal, NULL, portal->hp);
            CHECK(portal->hp > 0);
            P_DamageMobj(portal, khadgar, portal->hp);
        }
    }
    P_FreeMobjList(&list);
    list = P_ListMobjs();
    for (int t = 0; t < 4 && !level.outcome; ++t) {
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

int            main(int argc, char **argv) {
    const char *root  = argc > 1 ? argv[1] : "data/WAR2";
    char        dir[] = "/tmp/open-rts-war2-XXXXXX";
    soak = argc > 2 && !strcmp(argv[2], "--soak");
    CHECK(mkdtemp(dir) && !setenv("OPEN_RTS_USER_DIR", dir, 1));
    app_t app = {.win = {640, 480}};
    G_InitGame();
    P_InitThinkers();
    CHECK(M_Init(&app, root));
    int last = w2_expansion_strings() ? W2_LAST_LEVEL : W2_CAMPAIGN_LEVELS;
    for (number = 1; number <= last; ++number) {
        for (int race = 0; race < 2; ++race) {
            orc = race != 0;
            RTS_RUN(scenario(root));
        }
    }
    M_Shutdown();
    CHECK(!rmdir(dir));
    printf("PASS: %d real PUDs, opening state, rescues, mission data round trips and victory conditions\n", last * 2);
    return 0;
}
