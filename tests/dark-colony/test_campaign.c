#include "dark-colony.h"
#include "dc_local.h"
#include "engine.h"
#include "info.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* keep real orders separate from trigger tests that move a probe directly */
static mobj_t *find_actor(int team, int type)                                                                           {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (th->function == P_MobjThinker && !actor->remove && actor->hp > 0 && actor->team == team && actor->type_id == type) {
            return actor;
        }
    }
    return NULL;
}

static void    load(RtsGameModel *model, const char *path)                                                              {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = path};
    assert(rts_game_model_load(model, &config));
    Mission *mission = level.mission;
    assert(mission && mission->script && !DC_ScriptErrors(mission->script));
    assert(DC_ScriptDecidesOutcome(mission->script));
}

static void    tick(RtsGameModel *model, int count)                                                                     {
    for (int i = 0; i < count; ++i) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
    }
}

/* isolate script outcomes from full playthroughs. Refresh the object list
 * after a trigger can create a dropship or spawn reinforcements. */
static void    advance_script(int dt)                                                                                   {
    Mission   *mission = level.mission;
    mobjlist_t units   = P_ListMobjs();
    /* advance one normal scan for an isolated condition check */
    DC_UpdateScript(mission->script, &level, units.items, &units.count, NULL, dt == RTS_TICK_MS ? DC_TRIGGER_PERIOD * WORLD_CLOCK_MS : dt);
    P_FreeMobjList(&units);
}

static void    destroy_targets(int team, int native_type, int expected)                                                 {
    Mission   *mission = level.mission;
    mobjlist_t units   = P_ListMobjs();
    int        count   = 0;
    for (int i = 0; i < units.count; ++i) {
        mobj_t *unit = units.items[i];
        bool    city = unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE;
        if (unit->team != team || unit->remove || unit->hp <= 0 || (native_type < 0 ? !city : unit->native_type_id != native_type)) {
            continue;
        }
        assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
        P_DamageMobj(unit, NULL, unit->hp);
        ++count;
        if (native_type >= 0) {
            advance_script(RTS_TICK_MS);
        }
    }
    P_FreeMobjList(&units);
    assert(count > 0 && (!expected || count == expected));
    advance_script(RTS_TICK_MS);
}

static void    enter_cell(int x, int y)                                                                                 {
    mobj_t *probe = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x + 1, y}), 0), MT_TROOPER);
    assert(probe);
    advance_script(RTS_TICK_MS);
    probe->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0);
    advance_script(RTS_TICK_MS);
}

enum { HUMAN, ALIEN, HTRAIN, ATRAIN, AERO, COUNCIL };

static void    check_defeat(const char *path, int series, int n)                                                        {
    Mission *mission = level.mission;
    bool     human   = (series == HUMAN && (n == 6 || n == 11 || n == 14)) || (series == AERO && n == 1);
    bool     gray    = (series == ALIEN && (n == 1 || n == 5 || n == 9 || n == 14)) || (series == COUNCIL && n == 4);
    if (series == HTRAIN || series == ATRAIN) {
        level.daylight.phase = !level.daylight.phase;
    } else if (series == HUMAN && n == 1) {
        advance_script(1201 * 16 * WORLD_CLOCK_MS);
    } else if (human || gray) {
        mobj_t *leader = find_actor(0, human ? MT_HUMAN_COMMANDER : MT_GRAY_COMMANDER);
        assert(leader);
        P_DamageMobj(leader, NULL, leader->hp);
    } else if (series == ALIEN && n == 10) {
        /* no initial hive, the player has 180 script intervals to build it */
        advance_script(170 * 16 * WORLD_CLOCK_MS);
        assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
        advance_script(11 * 16 * WORLD_CLOCK_MS);
    } else {
        destroy_targets(0, -1, 0);
    }
    advance_script(RTS_TICK_MS);
    MissionState result = DC_ScriptState(mission->script);
    if (result != MISSION_LOST && result != MISSION_ALLY_LOST) {
        fprintf(stderr, "defeat check failed for %s, state %d\n", path, result);
        abort();
    }
}

static const struct {
    const char *path;
    int         count;
} campaigns[] = {
    [HUMAN]   = {"SCENARIO/HUMAN/HUMAN%02d.MAP",  15},
    [ALIEN]   = {"SCENARIO/ALIEN/ALIEN%02d.MAP",  15},
    [HTRAIN]  = {"SCENARIO/TEST/HTRAIN%d.MAP",     7},
    [ATRAIN]  = {"SCENARIO/TEST/ATRAIN%d.MAP",     7},
    [AERO]    = {"SCENARIO/AEROGEN/AERO%02d.MAP",  8},
    [COUNCIL] = {"SCENARIO/COUNCIL/COUN%02d.MAP",  8}
};

static void    openings(RtsGameModel *model)                                                                            {
    int total = 0;
    for (int i = HUMAN; i <= COUNCIL; ++i) {
        if (i == AERO && !DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
            printf("SKIP: Council Wars installation absent\n");
            break;
        }
        for (int n = 1; n <= campaigns[i].count; ++n) {
            char path[80];
            snprintf(path, sizeof(path), campaigns[i].path, n);
            load(model, path);
            // include descent and the full passenger sequence before checking losses
            tick(model, 10 * RTS_TICRATE);
            if (G_LevelOutcome() != OUTCOME_NONE) {
                fprintf(stderr, "unexpected opening outcome on %s\n", path);
                abort();
            }
            check_defeat(path, i, n);
            ++total;
        }
    }
    printf("PASS: %d campaign openings and isolated defeats, all expressions and command names recognized\n", total);
}

/* a single scripted stop on a deposit must release the worker to mine.
 * In ALIEN11 these are also the only targets for the first two Gorrem. */
static void    scripted_harvest(RtsGameModel *model)                                                                    {
    static const struct {
        const char *path;
        int         team;
        int         type;
        ivec2_t     vents[3];
    } cases[] = {
        {"SCENARIO/ALIEN/ALIEN11.MAP", 1, MT_EXPLOITER, {{75,  24}, {63, 21}, { 23,  6}}},
        {"SCENARIO/HUMAN/HUMAN10.MAP", 2, MT_SLUG,      {{67, 100}, {33, 69}, {124, 64}}}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        load(model, cases[i].path);
        tick(model, 20 * RTS_TICRATE);
        for (size_t j = 0; j < sizeof(cases[i].vents) / sizeof(*cases[i].vents); ++j) {
            ivec2_t       cell   = cases[i].vents[j];
            const mobj_t *worker = DC_Occupant(cell, false, false);
            assert(worker && worker->team == cases[i].team && worker->type_id == cases[i].type);
            assert(!worker->waypoints.count && worker->harvest.phase == HARVEST_PHASE_MINING);
            assert((unsigned)worker->harvest.target < (unsigned)level.resource_vent_count);
            const resourcevent_t *vent = &level.resource_vents[worker->harvest.target];
            assert(ivec2_equal(vent->cell, cell) && vent->occupant == worker->id);
        }
    }
    puts("PASS: scripted Exploiters and Brozaars mine the six assigned vents");
}

static void    first_training(RtsGameModel *model, int race)                                                            {
    const char *map = race ? "SCENARIO/TEST/ATRAIN1.MAP" : "SCENARIO/TEST/HTRAIN1.MAP";
    load(model, map);
    tick(model, 1);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = race ? DC_UI_BROZAAR : DC_UI_EXPLOITER});
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    int sent = -1;
    for (int t = 0; t < 300 * RTS_TICRATE && G_LevelOutcome() == OUTCOME_NONE; ++t) {
        tick(model, 1);
        mobj_t *worker = find_actor(0, race ? MT_SLUG : MT_EXPLOITER);
        if (!worker || (sent >= 0 && level.resource_vents[sent].active)) {
            continue;
        }
        for (int i = 0; i < level.resource_vent_count; ++i) {
            resourcevent_t *vent = &level.resource_vents[i];
            if (vent->active) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {worker->id}, .position = fixed3_from_fixed2(vent->attachment, 0)});
                sent = i;
                break;
            }
        }
    }
    if (G_LevelOutcome() != OUTCOME_VICTORY) {
        fprintf(stderr, "%s outcome=%d vent=%d money=%d\n", map, G_LevelOutcome(), sent, level.player_resources[0][0]);
        abort();
    }
    printf("PASS: %s won by purchase and mining orders at tick %d\n", map, leveltime);
}

static void    move_force(int type, int x, int y, bool passive)                                                         {
    ticcmd_t cmd = {.order = TC_ORDER, .position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0)};
    for (thinker_t *th = thinkercap.next; th != &thinkercap && cmd.count < MAXCOMMANDUNITS; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->owner || unit->hp <= 0 || !(unit->traits & MF_MOBILE) || !(unit->traits & MF_SELECTABLE)) {
            continue;
        }
        if (type ? unit->type_id == type : (unit->traits & MF_ATTACK) != 0) {
            cmd.units[cmd.count++] = unit->id;
        }
    }
    if (cmd.count) {
        ticcmd_t mode = cmd;
        mode.order    = TC_MODE;
        mode.target   = passive;
        G_RunTiccmd(0, &mode);
        G_RunTiccmd(0, &cmd);
    }
}

static void    first_mission(RtsGameModel *model, int race)                                                             {
    const ivec2_t human[] = {{54, 17}, {26, 59}, {39, 68}, {72, 65}, {77, 69}, {74, 53}};
    static const ivec2_t gray[]  = {{13, 56}, {6, 46}, {26, 64}, {34, 55}, {45, 54}, {33, 54}, {26, 64}, {46, 69}, {69, 51}, {81, 54}, {44, 31}, {32, 49}, {45, 54}, {47, 52}};
    const char          *path    = race ? "SCENARIO/ALIEN/ALIEN01.MAP" : "SCENARIO/HUMAN/HUMAN01.MAP";
    const ivec2_t       *route   = race ? gray : human;
    int                  count   = race ? sizeof(gray) / sizeof(*gray) : sizeof(human) / sizeof(*human);
    load(model, path);
    tick(model, 20 * RTS_TICRATE);
    for (int i = 0; i < count && !G_LevelOutcome(); ++i) {
        for (int j = 0; j < 5 && !G_LevelOutcome(); ++j) {
            move_force(0, route[i].x, route[i].y, !race && i == 3 && !j);
            tick(model, 12 * RTS_TICRATE);
            if (!race && i == 3 && j == 1) {
                break;
            }
        }
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY);
    printf("PASS: %s won by movement and combat orders at tick %d\n", path, leveltime);
}

static void    escort(RtsGameModel *model, int race)                                                                    {
    const char *map = race ? "SCENARIO/TEST/ATRAIN2.MAP" : "SCENARIO/TEST/HTRAIN2.MAP";
    load(model, map);
    tick(model, 1);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = race ? DC_UI_WARFOLD : DC_UI_BARRACKS});
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    tick(model, 8 * RTS_TICRATE);
    for (int i = 0; i < 3; ++i) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = race ? DC_UI_GRAY : DC_UI_TROOPER});
    }
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    tick(model, 15 * RTS_TICRATE);
    for (int i = 0; i < 12 && !G_LevelOutcome(); ++i) {
        int type = race ? MT_SLUG : MT_EXPLOITER;
        if (find_actor(0, type)) {
            move_force(type, 52, 33, true);
        } else {
            move_force(0, 2, 33, true);
        }
        tick(model, 10 * RTS_TICRATE);
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY);
    printf("PASS: %s escort won with passive orders at tick %d\n", map, leveltime);
}

static void    buy(RtsGameModel *model, int product, int count)                                                         {
    for (int i = 0; i < count; ++i) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = product});
    }
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    tick(model, 12 * RTS_TICRATE);
}

/* ALIEN10 gives the player a dropship link and five stores, without a
 * producer. The commander can fund the first hive before block 0 expires. */
static void    establish_hive(RtsGameModel *model)                                                                      {
    tick(model, 32 * RTS_TICRATE);
    assert(!find_actor(0, MT_ALIEN_MINDHIVE) && level.player_resources[0][0] == 1500);
    move_force(MT_GRAY_COMMANDER, 124, 6, true);
    tick(model, 20 * RTS_TICRATE);
    assert(level.player_resources[0][0] == 5500);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = DC_UI_MIND_HIVE});
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    mobj_t *hive = find_actor(0, MT_ALIEN_MINDHIVE);
    assert(hive && hive->core.state_id == S_BIOHIV_BUILD1 && !level.purchases[0][DC_DEPEND_MIND_HIVE].queued);
    assert(hive->core.position.x == 117 * FIXED_ONE && hive->core.position.y == 6 * FIXED_ONE + 15 * FIXED_ONE / 32);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = DC_UI_MIND_HIVE});
    assert(level.player_resources[0][0] == 3500 && !level.purchases[0][DC_DEPEND_MIND_HIVE].selected);
    // approach and BIOHIVBUILD0 complete after 219 native turns
    for (int i = 0; i < 15 * RTS_TICRATE && hive->core.state_id == S_BIOHIV_BUILD1; ++i) {
        tick(model, 1);
    }
    assert(hive->core.state_id == S_ALIEN_MINDHIVE_STND);
}

static void    found_city(RtsGameModel *model)                                                                          {
    load(model, "SCENARIO/ALIEN/ALIEN10.MAP");
    establish_hive(model);
    buy(model, DC_UI_BROZAAR, 1);
    assert(find_actor(0, MT_SLUG));
    tick(model, 130 * RTS_TICRATE);
    assert(G_LevelOutcome() == OUTCOME_NONE && find_actor(0, MT_ALIEN_MINDHIVE));

    /* remove just the Exo Center and rebuild it using the model button */
    load(model, "SCENARIO/HUMAN/HUMAN02.MAP");
    mobj_t *center = find_actor(0, MT_EXCOPOD);
    assert(center && find_actor(0, MT_BRRKPOD));
    fixed3_t site = center->core.position;
    P_DamageMobj(center, NULL, center->hp);
    level.player_resources[0][0] = 4000;
    RtsGameCommand build = {.kind = RTS_GAME_COMMAND_ACTIVATE_UI_BUTTON, .data.activate_ui_button = {.ui_id = DC_UI_EXO_CENTER}};
    assert(rts_game_model_command(model, &build));
    center = find_actor(0, MT_EXCOPOD);
    assert(center && center->core.state_id == S_EXCOPOD_BUILD1 && center->core.position.x == site.x && center->core.position.y == site.y);
    assert(!rts_game_model_command(model, &build) && level.player_resources[0][0] == 2000);
    puts("PASS: ALIEN10 first Mind-Hive before the deadline and HUMAN02 Exo Center reconstruction");
}

static void    exercises(RtsGameModel *model, int race, int number)                                                     {
    char path[80];
    snprintf(path, sizeof(path), "SCENARIO/TEST/%cTRAIN%d.MAP", race ? 'A' : 'H', number);
    load(model, path);
    tick(model, 1);
    if (number >= 4) {
        mobj_t *worker = find_actor(0, race ? MT_SLUG : MT_EXPLOITER);
        assert(worker);
        int vent = 0;
        for (int i = 1; i < level.resource_vent_count; ++i) {
            if (fixed2_distance_squared64(level.resource_vents[i].attachment, fixed3_xy(worker->core.position)) < fixed2_distance_squared64(level.resource_vents[vent].attachment, fixed3_xy(worker->core.position))) {
                vent = i;
            }
        }
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {worker->id}, .position = fixed3_from_fixed2(level.resource_vents[vent].attachment, 0)});
        if (number == 6) {
            // keep the flight path and the production exit clear
            move_force(race ? MT_XENOWORT : MT_TURRET_CARRIER, race ? 49 : 56, race ? 10 : 20, true);
            tick(model, 13 * RTS_TICRATE);
            ticcmd_t towers = {.order = TC_DEPLOY};
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && !unit->owner && unit->type_id == (race ? MT_XENOWORT : MT_TURRET_CARRIER)) {
                    towers.units[towers.count++] = unit->id;
                }
            }
            G_RunTiccmd(0, &towers);
        }
        tick(model, 50 * RTS_TICRATE);
    }
    if (number == 3) {
        buy(model, race ? DC_UI_BREEDPOD : DC_UI_SCIPOD, 1);
        buy(model, race ? DC_UI_SLOM : DC_UI_SENTINEL, 8);
        tick(model, 15 * RTS_TICRATE);
        int type = race ? MT_SLOM : MT_SENTINEL;
        for (int wave = 0; wave < 2; ++wave) {
            int idx = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function != P_MobjThinker || unit->remove || unit->type_id != type || unit->owner) {
                    continue;
                }
                // intercept the fast drones before they cross the trip wire
                static const ivec2_t screens[DC_RACE_COUNT][8] = {
                    {{21, 15}, {20, 17}, {28, 15}, {28, 22}, {21, 14}, {21, 21}, {30, 17}, {23, 14}},
                    {{20, 20}, {22, 20}, {23, 14}, {23, 15}, {27, 17}, {29, 17}, {30, 24}, {27, 21}},
                };
                ivec2_t screen = screens[race][idx % 8];
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_ORDER, .count = 1, .units = {unit->id}, .position = fixed3_from_fixed2(fixed2_cell_center(screen), 0)});
                ++idx;
            }
            tick(model, (race ? 38 : 40) * RTS_TICRATE);
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && !unit->remove && unit->type_id == type && !unit->owner) {
                    G_RunTiccmd(0, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {unit->id}});
                }
            }
        }
        tick(model, 150 * RTS_TICRATE);
    } else if (number == 4) {
        // allow the Gene Sac to complete before ordering the Sy-Demon
        buy(model, race ? DC_UI_GENESAC : DC_UI_ROBOFTR, 1);
        if (race) {
            tick(model, 2 * RTS_TICRATE);
        }
        buy(model, race ? DC_UI_SYDEMON : DC_UI_REAPER, 1);
        if (race) {
            tick(model, 2 * RTS_TICRATE);
        }
        const ivec2_t corridor[] = {{26, 34}, {38, 34}, {38, 25}, {27, 25}, {27, 17}, {39, 17}, {39, 8}, {34, 5}};
        for (unsigned i = 0; i < sizeof(corridor) / sizeof(*corridor) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_SY_DEMON : MT_REAPER, corridor[i].x, corridor[i].y + !race, true);
            tick(model, 16 * RTS_TICRATE);
        }
    } else if (number == 5) {
        buy(model, race ? DC_UI_GENEUPGRADE : DC_UI_ROBOFTR2, 1);
        buy(model, race ? DC_UI_ATRIL : DC_UI_BARRAGER, 1);
        const ivec2_t attack[] = {{18, 37}, {20, 36}, {18, 31}, {19, 34}, {18, 37}, {19, 34}};
        for (unsigned i = 0; i < sizeof(attack) / sizeof(*attack) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_ATRIL : MT_THUNDERBOLT, attack[i].x, attack[i].y, false);
            tick(model, 10 * RTS_TICRATE);
            move_force(race ? MT_GREY : MT_TROOPER, 16, 34, false);
            move_force(race ? MT_ORTU : MT_SCOUT, 29, 35, true);
            tick(model, 20 * RTS_TICRATE);
        }
    } else if (number == 6) {
        buy(model, race ? DC_UI_PODUPGRADE : DC_UI_SCIPOD2, 1);
        buy(model, race ? DC_UI_ORTU : DC_UI_OSPREY, 1);
        const ivec2_t flight[] = {{28, 7}, {4, 26}, {50, 50}};
        for (unsigned i = 0; i < sizeof(flight) / sizeof(*flight) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_ORTU : MT_SCOUT, flight[i].x, flight[i].y, true);
            tick(model, 30 * RTS_TICRATE);
        }
    } else if (number == 7) {
        buy(model, race ? DC_UI_NEURHIVE : DC_UI_RSCHBAY, 1);
        buy(model, race ? DC_UI_ZISP : DC_UI_MEDI_CRAFT, 2);
        move_force(race ? MT_ZISP : MT_MEDI_CRAFT, 6, 6, true);
        tick(model, 48 * RTS_TICRATE);
        const ivec2_t return_path[] = {{27, 5}, {42, 4}, {50, 4}, {56, 4}, {58, 14}, {58, 28}};
        for (unsigned i = 0; i < sizeof(return_path) / sizeof(*return_path) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_GREY : MT_TROOPER, return_path[i].x, return_path[i].y, true);
            move_force(race ? MT_ZISP : MT_MEDI_CRAFT, return_path[i].x, return_path[i].y, true);
            tick(model, 38 * RTS_TICRATE);
        }
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY);
    printf("PASS: %s won by production and field orders at tick %d\n", path, leveltime);
}

static void    rescue(RtsGameModel *model, const char *only)                                                            {
    static const struct {
        const char *path;
        int         type;
        int         count;
        ivec2_t     route[6];
    } missions[] = {
        {"HUMAN/HUMAN06", MT_HUMAN_COMMANDER, 1, {{84, 38}}},
        {"HUMAN/HUMAN14", 0,                  1, {{111, 16}}},
        {"ALIEN/ALIEN14", 0,                  1, {{76, 20}}},
        {"ALIEN/ALIEN05", MT_GRAY_COMMANDER,  2, {{82, 50}, {83, 49}}},
        {"ALIEN/ALIEN09", MT_GRAY_COMMANDER,  3, {{115, 12}, {126, 13}, {118, 23}}},
        {"ALIEN/ALIEN02", 0,                  6, {{26, 22}, {24, 18}, {32, 15}, {88, 55}, {93, 53}, {89, 51}}}
    };
    for (unsigned i = 0; i < sizeof(missions) / sizeof(*missions); ++i) {
        char path[80];
        snprintf(path, sizeof(path), "SCENARIO/%s.MAP", missions[i].path);
        if (only && strcmp(path, only)) {
            continue;
        }
        load(model, path);
        bool dishes    = missions[i].count == 6;
        bool diversion = missions[i].type == MT_GRAY_COMMANDER && missions[i].count == 3;
        bool escort    = missions[i].type == MT_GRAY_COMMANDER && missions[i].count == 2;
        bool escape    = missions[i].type == MT_HUMAN_COMMANDER;
        int  interval  = escort ? 12 : escape ? 7 : 22;
        tick(model, (dishes ? 21 : diversion ? 20 : escort ? 39 : 12) * RTS_TICRATE);
        if (escort) {
            // free the eastern squad, withdraw while it clears the pass,
            // then cross the northern ridge to the abduction wires
            static const struct {
                ivec2_t point;
                int     seconds;
            } legs[] = {
                {{ 15, 80},  30}, {{101, 24}, 110}, {{ 10,  8},  10}, {{102, 23},  44}, {{ 89, 52},  50},
                {{ 85, 76},  25}, {{ 50, 84},  29}, {{ 43, 73},  18}, {{ 55, 68},  16}, {{ 58, 55},  14},
            };
            for (size_t j = 0; j < sizeof(legs) / sizeof(*legs) && !G_LevelOutcome(); ++j) {
                ivec2_t goal = legs[j].point;
                for (int time = 0; time < legs[j].seconds && !G_LevelOutcome(); ++time) {
                    const mobj_t *commander = find_actor(0, MT_GRAY_COMMANDER);
                    if (commander) {
                        ivec2_t delta = ivec2_sub(fixed2_cell(fixed3_xy(commander->core.position)), goal);
                        if (abs(delta.x) + abs(delta.y) <= 1) {
                            break;
                        }
                        if (!(time % interval) || !P_HasMoveOrder(commander)) {
                            move_force(MT_GRAY_COMMANDER, goal.x, goal.y, true);
                        }
                    }
                    tick(model, RTS_TICRATE);
                }
            }
        }
        if (diversion) {
            // cross the first wire and draw the Reapers east until
            // ALIEN09 block 5 arms the exit
            for (int time = 0; time < 270 && !G_LevelOutcome(); time += 2) {
                mobj_t *commander = find_actor(0, MT_GRAY_COMMANDER);
                assert(commander);
                ivec2_t goal = missions[i].route[time < 80 ? 0 : time < 136 ? 1 : 2];
                if (!(time % 8) || !P_HasMoveOrder(commander)) {
                    move_force(MT_GRAY_COMMANDER, goal.x, goal.y, true);
                }
                tick(model, 2 * RTS_TICRATE);
            }
        }
        if (dishes) {
            mobj_t *worker = find_actor(0, MT_SLUG);
            if (worker) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {worker->id}, .position = fixed3_from_fixed2(level.resource_vents[0].attachment, 0)});
            }
            for (int wave = 0; wave < 31 && !G_LevelOutcome(); ++wave) {
                buy(model, DC_UI_GRAY, 4);
                move_force(MT_GREY, 13, 71, false);
            }
        }
        for (int j = 0; j < missions[i].count && !G_LevelOutcome(); ++j) {
            static const int waves[]  = {8, 7, 9, 16, 16, 16};
            ivec2_t          target   = missions[i].route[j];
            int              attempts = dishes ? waves[j] : escort || escape ? 25 : 5;
            for (int k = 0; k < attempts && !G_LevelOutcome(); ++k) {
                if (!dishes) {
                    move_force(missions[i].type, target.x, target.y, true);
                    tick(model, interval * RTS_TICRATE);
                    continue;
                }
                // assemble a rear guard at the landing zone. Keep the two
                // infantry at home when the next column leaves.
                enum { DEFENDERS = 7 };
                ticcmd_t guard   = {.order = TC_ORDER, .position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){13, 73}), 0)};
                ticcmd_t assault = {.order = TC_ORDER, .position = fixed3_from_fixed2(fixed2_cell_center(target), 0)};
                int      reserve = 2;
                for (thinker_t *p = thinkercap.next; p != &thinkercap && assault.count < MAXCOMMANDUNITS; p = p->next) {
                    const mobj_t *unit = (const mobj_t *)p;
                    if (p->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->team || (unit->traits & (MF_MOBILE | MF_ATTACK)) != (MF_MOBILE | MF_ATTACK)) {
                        continue;
                    }
                    ivec2_t pos  = DC_OccupiedPosition(unit);
                    bool    hold = reserve && unit->type_id == MT_GREY && pos.y > 65;
                    reserve -= hold;
                    if (guard.count < DEFENDERS && pos.y > 54 && pos.x < 35) {
                        guard.units[guard.count++] = unit->id;
                    } else if (!hold) {
                        assault.units[assault.count++] = unit->id;
                    }
                }
                if (guard.count) {
                    G_RunTiccmd(0, &guard);
                }
                G_RunTiccmd(0, &assault);
                buy(model, DC_UI_GRAY, 3);
                tick(model, 2 * RTS_TICRATE);
            }
        }
        assert(G_LevelOutcome() == OUTCOME_VICTORY);
        printf("PASS: %s won by field orders at tick %d\n", path, leveltime);
    }
}

/* HUMAN02 block 17 activates team two after the daylight transition.
 * Protect the eastern vent before clearing its original patrol. */
static void    petrovent(RtsGameModel *model)                                                                           {
    const char *map = "SCENARIO/HUMAN/HUMAN02.MAP";
    load(model, map);
    const int attack = 820;
    for (int seconds = 0; seconds < 1690 && !G_LevelOutcome(); seconds += 10) {
        if (seconds < attack && !(seconds % 20)) {
            move_force(MT_TROOPER,         44, 52, false);
            move_force(MT_HUMAN_COMMANDER, 70, 53, false);
        }
        if (seconds == 30 || (seconds >= 300 && seconds % 40 == 0)) {
            mobj_t *worker = find_actor(0, MT_EXPLOITER);
            if (!worker) {
                buy(model, DC_UI_EXPLOITER, 1);
                worker = find_actor(0, MT_EXPLOITER);
            }
            if (worker) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {worker->id}, .position = fixed3_from_fixed2(FIXED2_LIT(69.5, 48.5), 0)});
            }
        }
        int soldiers = 0;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function == P_MobjThinker && !unit->owner && unit->type_id == MT_TROOPER && !unit->remove && unit->hp > 0) {
                ++soldiers;
            }
        }
        if (soldiers < 40 && level.player_resources[0][0] >= 350) {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = DC_UI_TROOPER});
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
        }
        if (seconds >= attack && !(seconds % 20)) {
            if (seconds < 970) {
                move_force(MT_TROOPER, 46, 56, false);
            } else {
                move_force(0, 53, 27, false);
                for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
                    const mobj_t *m = (const mobj_t *)p;
                    if (p->function == P_MobjThinker && !m->remove && m->hp > 0 && m->team == 2 && (m->traits & MF_MOBILE)) {
                        ivec2_t pos = DC_OccupiedPosition(m);
                        move_force(0, pos.x, pos.y, false);
                        break;
                    }
                }
            }
        }
        tick(model, 10 * RTS_TICRATE);
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY);
    printf("PASS: %s won by vent defense at tick %d\n", map, leveltime);
}

/* HUMAN11 switches between two extraction triggers depending on the
 * order of the seven rescues and arrival at the rendezvous point. */
static void    extraction(RtsGameModel *model)                                                                          {
    const char *map = "SCENARIO/HUMAN/HUMAN11.MAP";
    load(model, map);
    static const ivec2_t route[] = {
        {139, 120}, {124, 131}, {114, 130}, {108, 128}, { 97, 131},
        {114, 130}, {125, 130}, {119, 130}, {  9, 132}, {  8, 132}
    };
    for (unsigned i = 0; i < sizeof(route) / sizeof(*route) && !G_LevelOutcome(); ++i) {
        for (int attempt = 0; attempt < (i >= 8 ? 14 : 2) && !G_LevelOutcome(); ++attempt) {
            move_force(0, route[i].x, route[i].y, true);
            tick(model, (i >= 8 ? 18 : 7) * RTS_TICRATE);
        }
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY && G_SideStats(1)->losses == 7);
    printf("PASS: %s won by extraction orders at tick %d\n", map, leveltime);
}

static void    single_order(mobj_t *unit, ivec2_t cell, bool passive)                                                   {
    ticcmd_t cmd = {.order = TC_MODE, .target = passive, .count = 1, .units = {unit->id}, .position = fixed3_from_fixed2(fixed2_cell_center(cell), 0)};
    G_RunTiccmd(0, &cmd);
    cmd.order  = TC_ORDER;
    cmd.target = 0;
    G_RunTiccmd(0, &cmd);
}

/* issue attacks only against opponents already visible and in range.
 * The Gorrem must clear side six. The aircraft prefer armed defenders. */
static bool    engage(mobj_t *unit, const mobj_t *site, int priority, bool focus)                                       {
    enum { PROTOTYPES = 6 };
    ivec2_t pos  = DC_OccupiedPosition(unit);
    mobj_t *pick = NULL;
    int     best = INT_MAX;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *m = (mobj_t *)p;
        if (p->function != P_MobjThinker || m->remove || !m->team || m->team >= DC_PLAYER_COUNT || m->hp <= 0 || !P_VisibleToPlayer(m) || !P_CanTarget(unit, m) || !P_InAttackRange(unit, m)) {
            continue;
        }
        ivec2_t d     = ivec2_sub(DC_OccupiedPosition(m), pos);
        int     score = d.x * d.x + d.y * d.y;
        if (focus) {
            score += m->hp / 8;
        }
        if (site) {
            if (!(m->traits & MF_ATTACK)) {
                score += 200;
            }
            // Urur can silence the anti-aircraft screen from outside
            // the towers' range before attacking city modules.
            if (unit->type_id == MT_URUR) {
                score += m->hp / 32;
                if (m->type_id == MT_ATRIL || m->type_id == MT_GORREM || m->type_id == MT_GREY || m->type_id == MT_XENO_TOWER) {
                    score -= 120;
                }
            }
            if (m == site) {
                score -= priority;
            }
        } else if (m->team == PROTOTYPES) {
            score -= 100;
        } else if (!(m->traits & MF_ATTACK)) {
            continue;
        }
        if (!site) {
            // silence the wounded batteries before their second salvo
            score -= m->type_id == MT_THUNDERBOLT ? 200 : 0;
            score -= m->hp < 5 ? 80 : 0;
        }
        if (score < best) {
            best = score;
            pick = m;
        }
    }
    if (!pick) {
        return false;
    }
    if (unit->move_only || unit->attack.target != pick) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_MODE, .target = 0, .count = 1, .units = {unit->id}});
        if (!site) {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_STOP, .count = 1, .units = {unit->id}});
        }
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK, .target = pick->id, .count = 1, .units = {unit->id}});
    }
    return true;
}

// the first Gorrem draws the artillery away from the others. Send
// the two followers once the first has cleared the narrow approach.
static void    council_raid(RtsGameModel *model)                                                                        {
    const char *map = "SCENARIO/COUNCIL/COUN04.MAP";
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/COUNCIL/COUN04.MAP")) {
        return;
    }
    load(model, map);
    // stagger the scouts through the artillery corridor. A tight turn
    // needs a smaller arrival radius than the exposed northern ridge.
    static const struct {
        ivec2_t cell;
        int     radius;
        int     seconds;
    } pass[] = {
        {{ 27,  51}, 2, 10}, {{ 35,  55}, 2, 10}, {{ 40,  54}, 2, 10}, {{ 50,  54}, 2, 10}, {{ 57,  57}, 2, 10},
        {{ 66,  50}, 2,  9}, {{ 74,  49}, 2,  9}, {{ 79,  56}, 2,  9}, {{ 77,  61}, 2,  9}, {{ 75,  70}, 2,  9},
        {{ 76,  76}, 5, 40}, {{ 80,  83}, 5, 40}, {{ 79,  90}, 5, 40}, {{ 71,  99}, 5, 40}, {{ 58, 106}, 5, 40},
        {{ 49, 111}, 1,  6}, {{ 41, 108}, 1,  6}, {{ 35, 113}, 1,  6}, {{ 27, 116}, 3, 40}, {{ 26, 117}, 3, 40},
        {{ 29, 125}, 3, 40}, {{ 44, 125}, 3,  6}, {{ 55, 125}, 3,  6}, {{ 59, 115}, 3,  6}, {{ 70, 108}, 3,  6},
        {{ 81, 111}, 3,  6}, {{ 92, 111}, 3, 10}, {{103, 106}, 3, 10}, {{114, 113}, 3, 10}, {{125, 113}, 3, 10},
        {{136, 105}, 3, 10},
    };
    static const ivec2_t orders[] = {
        {134,108}, {139, 96}, {141, 90}, {143, 83}, {139, 80}, {142, 76}, {137, 75}, {132, 72},
        {129, 69}, {126, 65}, {126, 61}, {130, 59}, {132, 58}, {134, 54}, {135, 51}, {137, 41},
        {129, 35}, {115, 35}, {102, 30}, {123, 31}, {119, 31}, {115, 31}, {110, 31}, {103, 31}
    };
    enum { SQUAD = 3, CHECKS = 3, WIRE = 11, PASS = sizeof(pass) / sizeof(*pass), ORDERS = sizeof(orders) / sizeof(*orders) };
    static const int departure[SQUAD] = {0, 7, 9};
    uint32_t ids[SQUAD];
    int      point[SQUAD]  = {0};
    int      expiry[SQUAD] = {0};
    int      count         = 0;
    for (thinker_t *p = thinkercap.next; p != &thinkercap && count < SQUAD; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function == P_MobjThinker && !unit->owner && unit->type_id == MT_GORREM && !unit->remove && unit->hp > 0) {
            ids[count++] = unit->id;
        }
    }
    assert(count == SQUAD);
    bool crossed[SQUAD] = {false};
    bool arrived        = false;
    for (int t = 0; t < 500 * CHECKS && !G_LevelOutcome(); ++t) {
        for (int i = 0; i < SQUAD; ++i) {
            mobj_t *unit = P_MobjById(ids[i]);
            if (!unit || t < departure[i] * CHECKS) {
                continue;
            }
            ivec2_t at    = DC_OccupiedPosition(unit);
            ivec2_t delta = ivec2_sub(at, pass[point[i]].cell);
            crossed[i] |= at.x > 35;
            if (abs(delta.x) + abs(delta.y) <= pass[point[i]].radius || (expiry[i] && t >= expiry[i])) {
                expiry[i] = 0;
                if (++point[i] == PASS) {
                    arrived = true;
                    continue;
                }
            }
            int limit = pass[point[i]].seconds * CHECKS;
            if (!expiry[i] || !P_HasMoveOrder(unit) || !(t % limit)) {
                single_order(unit, pass[point[i]].cell, true);
                if (!expiry[i]) {
                    expiry[i] = t + limit;
                }
            }
        }
        if (arrived) {
            break;
        }
        tick(model, RTS_TICRATE / CHECKS);
    }
    assert(arrived && crossed[0] && crossed[1] && crossed[2]);
    // regroup before approaching the prototype hangars
    for (int i = 0; i < SQUAD; ++i) {
        if (P_MobjById(ids[i])) {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_STOP, .count = 1, .units = {ids[i]}});
        }
    }
    int next   = 0;
    int start  = 0;
    int resume = 0;
    for (int t = 0; t < 850 * CHECKS && !G_LevelOutcome(); ++t) {
        bool close    = false;
        bool grouped  = true;
        bool fighting = false;
        for (int i = 0; i < SQUAD; ++i) {
            mobj_t *unit = P_MobjById(ids[i]);
            if (!unit) {
                continue;
            }
            ivec2_t at       = DC_OccupiedPosition(unit);
            ivec2_t delta    = ivec2_sub(at, orders[next]);
            int     distance = abs(delta.x) + abs(delta.y);
            close   |= distance <= 3;
            grouped &= distance <= 6;
            // cross wire six to evacuate team five before engaging its guards
            if (at.y <= 64 && at.x >= 114 && find_actor(5, MT_GRAY_COMMANDER)) {
                if (!P_HasMoveOrder(unit) || !unit->move_only || !(t % CHECKS)) {
                    single_order(unit, (ivec2_t){131, 58}, true);
                }
                start  = t;
                resume = t;
                next   = WIRE;
                continue;
            }
            if (engage(unit, NULL, 0, false)) {
                // let the rest of the squad catch up between volleys
                ++start;
                fighting = true;
                resume   = t + 2 * CHECKS;
            } else if (!t || t == start || (!P_HasMoveOrder(unit) && distance > 2) || (!(t % (6 * CHECKS)) && distance > 3)) {
                single_order(unit, orders[next], false);
            }
        }
        if (fighting) {
            start = t;
        }
        if ((t >= resume && t - start >= 3 * CHECKS && close && grouped) || t - start >= 8 * CHECKS) {
            if (++next == ORDERS) {
                next = ORDERS - 4;
            }
            start = t + 1;
        }
        tick(model, RTS_TICRATE / CHECKS);
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY && find_actor(0, MT_GRAY_COMMANDER));
    printf("PASS: %s won by raid orders at tick %d\n", map, leveltime);
}

/* campaign missions without a complete order-driven route use isolated
 * checks. Team digits give the order of city destruction in the fixture. */
static void    objectives(RtsGameModel *model)                                                                          {
    static const char *const cities[][15] = {
        [HUMAN]   = {NULL,  NULL,  "2",  "2",  "21", NULL,  "23",  "23",  "12", "2", NULL, "12", "123", NULL, "124"},
        [ALIEN]   = {NULL,  NULL,  "1",  "1",  NULL, "2",   "127", "7",   NULL, "1", "1",  "27", "21",  NULL, "124"},
        [AERO]    = {"234", "234", "23", "25", "23", "217", "234", "364"},
        [COUNCIL] = {"17",  "1",   "12", "",   "25", "124", "457", "12347"}
    };
    int total = 0;
    for (int i = HUMAN; i <= COUNCIL; ++i) {
        if (i == AERO && !DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
            break;
        }
        for (int n = 1; n <= campaigns[i].count; ++n) {
            const char *teams = cities[i][n - 1];
            if (!teams) {
                continue;
            }
            char path[80];
            snprintf(path, sizeof(path), campaigns[i].path, n);
            load(model, path);
            tick(model, 2 * RTS_TICRATE);
            Mission *mission = level.mission;
            if (i == HUMAN && n == 4) {
                enter_cell(0, 36);
                enter_cell(4, 31);
            } else if (i == ALIEN && n == 3) {
                enter_cell(94, 12);
            }
            for (const char *team = teams; *team; ++team) {
                destroy_targets(*team - '0', -1, 0);
            }
            if (i == HUMAN && n == 5) {
                assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
                enter_cell(9, 23);
            } else if (i == HUMAN && n == 9) {
                destroy_targets(4, DC_TYPE_FETU, 12);
            } else if (i == ALIEN && (n == 4 || n == 8)) {
                if (n == 4) {
                    destroy_targets(2, DC_TYPE_TROOPER, 3);
                } else {
                    destroy_targets(6, DC_TYPE_HUMAN_COMMANDER, 1);
                }
                assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
                advance_script((n == 4 ? 4 : 21) * 16 * WORLD_CLOCK_MS);
            } else if (i == AERO && n == 2) {
                assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
                advance_script(1200 * 16 * WORLD_CLOCK_MS);
            } else if (i == COUNCIL && n == 3) {
                destroy_targets(7, DC_TYPE_SCID, 16);
            } else if (i == COUNCIL && n == 4) {
                destroy_targets(6, DC_TYPE_PROTOTYPE_A, 18);
            }
            advance_script(RTS_TICK_MS);
            if (DC_ScriptState(mission->script) != MISSION_WON) {
                fprintf(stderr, "objective check failed for %s\n", path);
                abort();
            }
            ++total;
        }
    }
    printf("PASS: %d isolated victory rules with injected events\n", total);
}

static void    wildlife(RtsGameModel *model)                                                                            {
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/COUNCIL/COUN04.MAP")) {
        return;
    }
    load(model, "SCENARIO/COUNCIL/COUN04.MAP");
    tick(model, RTS_TICRATE);
    int population[12] = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (unit->type_id == MT_SNAK && !unit->remove) {
            assert(unit->team == DC_TEAM_WILDLIFE && unit->special.habitat >= 1 && unit->special.habitat <= 11 && !G_UnitHoldsSide(unit));
            ++population[unit->special.habitat];
        }
    }
    static const int expected[] = {0, 4, 3, 5, 8, 6, 5, 4, 4, 6, 7, 5};
    assert(!memcmp(population, expected, sizeof(expected)));
    mobj_t *snake = find_actor(DC_TEAM_WILDLIFE, MT_SNAK);
    assert(snake);
    uint32_t previous = snake->id;
    int      habitat  = snake->special.habitat;
    P_DamageMobj(snake, NULL, snake->hp);
    /* exercise each starting position in the retail random table */
    for (int i = 0; i < 256; ++i) {
        level.random_index = (uint8_t)i;
        DC_TickWildlife(false);
    }
    int count = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (unit->type_id == MT_SNAK && unit->special.habitat == habitat && unit->hp > 0) {
            assert(unit->id != previous);
            ++count;
        }
    }
    assert(count == expected[habitat]);
    load(model, "SCENARIO/AEROGEN/AERO08.MAP");
    tick(model, 3 * RTS_TICRATE);
    assert(find_actor(0, MT_CITY_TOWER));
    assert(find_actor(3, MT_PIMPTOWR) && find_actor(4, MT_PIMPTOWR) && find_actor(6, MT_PIMPTOWR));
    puts("PASS: COUN04 native wildlife registration and replacement, AERO08 tower changes");

    /* the Breed Pod at (15,66) sits across an impassable edge */
    load(model, "SCENARIO/COUNCIL/COUN08.MAP");
    mobj_t *attacker = find_actor(1, MT_TROOPER);
    mobj_t *pod      = find_actor(0, MT_ALIEN_MINDHIVE2);
    assert(attacker && pod);
    fixed2_t center = fixed3_xy(pod->core.position);
    assert(!P_CheckPosition(&level, attacker, center));
    assert(P_MoveUnitTo(&level, attacker, center));
    assert(!fixed2_equal(attacker->movement.goal, center));
    assert(fixed2_equal(G_AttackApproach(attacker, pod, center), attacker->movement.goal));
    puts("PASS: COUN08 keeps the reachable firing position for a blocked city slot");
}

/* isolate a cityless raid from the ordinary base and guard controllers */
static void    raid_vision(RtsGameModel *model)                                                                         {
    load(model, "SCENARIO/TEST/HTRAIN3.MAP");
    tick(model, 11);
    mobj_t *party[3] = {0};
    int     count    = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap && count < 2; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && unit->team == 1 && unit->type_id == MT_GRND) {
            party[count++] = unit;
        }
    }
    assert(count == 2);
    mobj_t *probe = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){50, 5}), 0), MT_TROOPER);
    assert(probe);
    DC_AssignTeam(probe, DC_TEAM_PLAYER);
    party[2] = probe;
    P_UpdateSight();
    const dc_zones_t *zones = DC_Zones(&level);
    dc_army_t        *army  = DC_Army(&level, 1);
    dc_influence_t    intel[DC_ZONES] = {0};
    assert(zones && army && !P_VisibleTo(party[0], probe));
    memset(army, 0, sizeof(*army));
    DC_ObserveZones(zones, intel, army, 1, party, 3);
    assert(!army->sightings);
    level.sight.allies[1] |= DC_PLAYER_SIGHT;
    DC_ObserveZones(zones, intel, army, 1, party, 3);
    assert(army->sightings == 1 && army->contacts[0].id == probe->id);
    dc_contact_t last = army->contacts[0];
    level.sight.allies[1] &= ~DC_PLAYER_SIGHT;
    probe->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){51, 5}), 0);
    P_UpdateSight();
    DC_ObserveZones(zones, intel, army, 1, party, 3);
    assert(army->sightings == 1 && !memcmp(&last, army->contacts, sizeof(last)));
    level.sight.cells[L_Index(&level, last.x, last.y)] |= level.sight.allies[1];
    DC_ObserveZones(zones, intel, army, 1, party, 3);
    assert(!army->sightings);
    puts("PASS: scouting uses shared vision, remembers the last position and clears revisited cells");
}

static void    trip_wire(RtsGameModel *model)                                                                           {
    load(model, "SCENARIO/HUMAN/HUMAN01.MAP");
    tick(model, 1);
    mobj_t *probe = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(52.5, 19.5), 0), MT_TROOPER);
    assert(probe && find_actor(1, MT_BEEK));
    Mission     *mission = level.mission;
    ScriptState *script  = mission->script;
    mobjlist_t   objects = P_ListMobjs();
    DC_UpdateScript(script, &level, objects.items, &objects.count, NULL, 1);
    assert(find_actor(1, MT_BEEK) && !find_actor(1, MT_BEACON));
    probe->core.position = fixed3_from_fixed2(FIXED2_LIT(53.5, 19.5), 0);
    DC_UpdateScript(script, &level, objects.items, &objects.count, NULL, 1);
    assert(find_actor(1, MT_BEACON));
    assert(DC_ScriptState(script) == MISSION_ACTIVE);
    P_FreeMobjList(&objects);
    puts("PASS: HUMAN01 MTG entry changes the correct beacon");
}

static void    script_progress(RtsGameModel *model)                                                                     {
    load(model, "SCENARIO/HUMAN/HUMAN01.MAP");
    Mission *mission = level.mission;
    tick(model, 1);
    size_t      size;
    const void *archive = DC_MissionArchive(&size);
    void       *copy    = malloc(size);
    assert(copy && archive && size < 8192);
    memcpy(copy, archive, size);
    uint32_t hash = DC_MissionHash(1);
    mobj_t  *gray = find_actor(4, MT_GREY);
    assert(gray);
    G_UnitKilled(gray, NULL);
    assert(DC_MissionHash(1) != hash && !DC_ValidateMissionArchive(copy, size - 1));
    assert(DC_RestoreMission(copy, size) && DC_MissionHash(1) == hash);
    assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
    free(copy);
}

/* campaign order tests know the mission objectives and inspect the map
 * to choose waypoints. Every change to the battlefield comes from a ticcmd. */
enum {
    ASSAULT         = 0,
    BRING_COMMANDER = 1 << 0,
    RESEARCH        = 1 << 1,
    INSPIRE         = 1 << 2,
    EXPAND          = 1 << 3,
    OUTPOSTS        = 1 << 4,
    FRONTIER        = 1 << 5,
    WALKERS         = 1 << 6,
    MIXED           = 1 << 7,
    SUSTAIN         = 1 << 8,
    SIEGE           = 1 << 9,
    FOCUS           = 1 << 10,
    AIR_STRIKE      = 1 << 11,
    SNIPERS         = 1 << 12,
    INTERCEPT       = 1 << 13,
    GROUND_SCREEN   = -2,
};

typedef struct {
    int         series;
    int         number;
    const char *targets;
    int         muster;
    int         seconds;
    int         workers;
    int         guard;
    int         switch_to_infantry;
    unsigned    orders;
    int         interval;
    int         defense;
    int         wave;
    int         well_radius;
} Offensive;

/* targets are city owners in assault order. Times are seconds after
 * the opening. Keep guard fighters before investing in advanced units.
 * Defense and well searches are in cells. A wave is the minimum fighting
 * strength to resume an interrupted assault. Zero leaves a limit off. */
static const Offensive offensives[] = {
    {HUMAN,    3, "2",     165,  780, 0,  0,    0, BRING_COMMANDER | RESEARCH,                                  15,  0,  0,  0},
    {HUMAN,    4, "2",     380, 4100, 3,  6,    0, RESEARCH | INSPIRE | WALKERS | FOCUS,                        15, 34, 24,  0},
    {HUMAN,    5, "21",    300, 4100, 4,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | FOCUS,              15,  0,  0,  0},
    {HUMAN,    7, "23",    420, 3800, 4,  6,    0, RESEARCH | INSPIRE | EXPAND | WALKERS | SUSTAIN | INTERCEPT, 10,  0, 34,  0},
    {HUMAN,    8, "32",    560, 4400, 4,  5,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | FOCUS,              10, 15,  0,  0},
    {HUMAN,    9, "214",   460, 4200, 3,  6,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | FOCUS,              15,  0,  0,  0},
    {HUMAN,   10, "2",     420, 4100, 3,  4,    0, RESEARCH | INSPIRE | EXPAND | WALKERS | SUSTAIN,             15,  0,  0,  0},
    {HUMAN,   12, "21",    340, 4400, 3,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          15, 20,  0,  0},
    {HUMAN,   13, "312",   360, 2100, 3,  3,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      10, 15,  0,  0},
    {HUMAN,   15, "421",   210, 3000, 0,  0,    0, EXPAND | RESEARCH | INSPIRE,                                 15,  0,  0,  0},
    {ALIEN,    3, "1",     175, 4400, 3,  4,    0, RESEARCH | INSPIRE,                                          15, 30,  0,  0},
    {ALIEN,    4, "21",    390, 5100, 4,  4,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN,                        25, 25, 20,  0},
    {ALIEN,    6, "2",     420, 4100, 3,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      15,  0,  0,  0},
    {ALIEN,    7, "721",   620, 2850, 4,  4,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | INTERCEPT,            25, 20,  0, 85},
    {ALIEN,    8, "7",     500, 4100, 3,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | SIEGE,              15,  0,  0,  0},
    {ALIEN,   10, "1",     540, 4100, 4,  4,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN,                        20, 20,  0, 55},
    {ALIEN,   11, "1",     355, 4500, 4,  5,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          15,  0,  0, 85},
    {ALIEN,   12, "27",    300, 3350, 2,  4,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | INTERCEPT,            20, 34, 18,  0},
    {ALIEN,   13, "21",    500, 4100, 4,  5,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | SIEGE,                10,  0,  0,  0},
    {ALIEN,   15, "214",   510, 4100, 4,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      15, 25,  0,  0},
    {AERO,     1, "234",     0, 3100, 0,  0,    0, ASSAULT,                                                     15,  0,  0,  0},
    {AERO,     2, "234",   420, 3360, 3,  4,    0, WALKERS | RESEARCH | INSPIRE,                                15,  0,  0,  0},
    {AERO,     3, "23",    370, 4100, 3,  3,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      10, 18,  0,  0},
    {AERO,     4, "52",    175, 3800, 3,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      10, 20,  0, 85},
    {AERO,     5, "23",    420, 2400, 3,  6,    0, WALKERS | RESEARCH | INSPIRE,                                15,  0,  0,  0},
    {AERO,     6, "217",   250, 3350, 2,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | SIEGE,              15,  0, 28,  0},
    {AERO,     7, "342",   175, 4400, 4,  3,  900, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      10, 10,  0,  0},
    {AERO,     8, "364",  1450, 5000, 2,  5,    0, RESEARCH | INSPIRE | SIEGE | FOCUS,                          15,  0,  0,  0},
    {COUNCIL,  1, "71",     50, 2700, 0,  0,    0, ASSAULT,                                                     10,  0,  0,  0},
    {COUNCIL,  2, "1",     880, 4400, 3, 10,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | FOCUS | INTERCEPT,  10,  0, 34, 75},
    {COUNCIL,  3, "712",   300, 4100, 3,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          10, 15,  0, 60},
    // keep the home squad within the veteran route's 25-cell defense radius
    {COUNCIL,  5, "52",    620, 3500, 4,  7,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | FOCUS,                30, 25,  0,  0},
    {COUNCIL,  6, "124",   250, 4100, 3,  6,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      15, 25,  0,  0},
    {COUNCIL,  7, "745",   420, 4100, 4,  4,    0, RESEARCH | INSPIRE | EXPAND | WALKERS | SUSTAIN | INTERCEPT, 20, 20, 28, 65},
    {COUNCIL,  8, "31472", 510, 4400, 3,  8,  450, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      25, 25, 28, 65},
};

/* higher commander ranks have different weapons. Protect the first
 * discovery in ALIEN03 and adjust staging to the actual returning army. */
static const struct {
    int       rank;
    Offensive plan;
} veterans[] = {
    {1, {HUMAN,    4, "2",     360, 4400, 3,  3,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          10, 15,  0,  0}},
    {1, {HUMAN,    5, "21",    740, 4100, 6,  4,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | INTERCEPT,            15,  0, 24,  0}},
    {1, {HUMAN,    7, "23",    360, 4400, 3,  3,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          10, 15,  0,  0}},
    {2, {HUMAN,   10, "2",     340, 4100, 6,  6,    0, RESEARCH | INSPIRE | EXPAND | WALKERS | SUSTAIN | SIEGE,     25, 30, 18, 60}},
    {1, {HUMAN,   12, "21",    600, 4100, 4,  5,    0, RESEARCH | INSPIRE | EXPAND | MIXED | SUSTAIN,               20,  0,  0,  0}},
    {2, {HUMAN,   12, "21",    175, 4100, 3,  4,  900, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          25,  0, 24,  0}},
    {2, {HUMAN,   13, "312",   250, 2100, 4,  4,  900, RESEARCH | INSPIRE | WALKERS | SUSTAIN | SIEGE | FOCUS,      15, 10, 28, 65}},
    {2, {HUMAN,   15, "412",   280, 3000, 0,  0,    1, RESEARCH | INSPIRE | EXPAND,                                 15, 15, 24,  0}},
    {1, {ALIEN,    3, "1",     555, 4400, 4,  6,    0, RESEARCH | INSPIRE | MIXED | INTERCEPT,                      10,  0, 18, 75}},
    {1, {ALIEN,    6, "2",     620, 3800, 4,  3,    0, RESEARCH | INSPIRE | MIXED,                                  10,  0, 14, 65}},
    {1, {ALIEN,    8, "7",     250, 4400, 3,  4,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | SIEGE,                10,  0,  0, 75}},
    {2, {ALIEN,   10, "1",     360, 4400, 3,  3,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN | INTERCEPT,          10, 15,  0,  0}},
    {2, {ALIEN,   11, "1",     580, 4400, 4,  6,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN,                        25, 30,  0, 55}},
    {2, {ALIEN,   12, "72",    555, 4400, 4,  4,    0, RESEARCH | INSPIRE | MIXED | INTERCEPT,                      10, 20,  0,  0}},
    {2, {ALIEN,   13, "21",    510, 4100, 4,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      15, 25,  0,  0}},
    {1, {AERO,     4, "52",    555, 4400, 3,  9,    0, RESEARCH | INSPIRE | EXPAND | WALKERS | SUSTAIN | FOCUS,     15, 34, 34, 75}},
    {1, {AERO,     5, "23",    380, 2400, 4,  9,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      20, 15,  0,  0}},
    {1, {AERO,     6, "217",   480, 4100, 5,  4,    0, RESEARCH | INSPIRE | MIXED | FOCUS,                          10, 30, 24,  0}},
    {1, {AERO,     7, "342",   175, 4600, 5,  4,    0, RESEARCH | INSPIRE | WALKERS | SUSTAIN,                      15, 20,  0,  0}},
    {2, {AERO,     8, "364",  1500, 5000, 2,  3,    0, RESEARCH | INSPIRE | SIEGE,                                  30,  0,  0,  0}},
    {1, {COUNCIL,  5, "52",    620, 4400, 4,  9,    0, RESEARCH | INSPIRE | MIXED | SUSTAIN | INTERCEPT,            20, 25,  0, 60}},
    {1, {COUNCIL,  6, "124",   175, 4400, 3,  4,    0, RESEARCH | INSPIRE,                                          15,  0, 14,  0}},
    {1, {COUNCIL,  7, "745",   555, 4400, 3,  9,    0, RESEARCH | INSPIRE | EXPAND | WALKERS | SUSTAIN | INTERCEPT, 10,  0,  0,  0}},
    {1, {COUNCIL,  8, "31472", 270, 4500, 4,  8,  900, RESEARCH | INSPIRE | WALKERS | SUSTAIN | FOCUS | INTERCEPT,  15, 35,  0,  0}},
};

static void    position_squad(int native, ivec2_t cell, bool passive, bool commander)                                   {
    ticcmd_t cmd = {.order = TC_MODE, .target = passive, .position = fixed3_from_fixed2(fixed2_cell_center(cell), 0)};
    for (thinker_t *th = thinkercap.next; th != &thinkercap && cmd.count < MAXCOMMANDUNITS; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->team || unit->hp <= 0 || !(unit->traits & MF_MOBILE) || !(unit->traits & MF_SELECTABLE) || unit->capturable) {
            continue;
        }
        if (native == GROUND_SCREEN && (unit->type_id == MT_ATRIL || unit->type_id == MT_ORTU)) {
            continue;
        }
        if (native < 0 && (unit->type_id == MT_PORT || unit->type_id == MT_VATO || unit->type_id == MT_URUR || unit->type_id == MT_TOXX)) {
            continue;
        }
        bool leader = unit->type_id == MT_HUMAN_COMMANDER || unit->type_id == MT_GRAY_COMMANDER;
        int  kind   = leader ? (unit->type_id == MT_GRAY_COMMANDER ? DC_TYPE_GRAY_COMMANDER : DC_TYPE_HUMAN_COMMANDER) : unit->native_type_id;
        if (native >= 0 ? kind != native : !(unit->traits & MF_ATTACK) || (leader && !commander)) {
            continue;
        }
        cmd.units[cmd.count++] = unit->id;
    }
    if (cmd.count) {
        G_RunTiccmd(0, &cmd);
        cmd.order  = TC_ORDER;
        cmd.target = 0;
        G_RunTiccmd(0, &cmd);
    }
}

static void    commission(int button, int quantity)                                                                     {
    int money = level.player_resources[0][0];
    for (int j = 0; j < quantity; ++j) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = button});
    }
    if (level.player_resources[0][0] != money) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    }
}

/* meet the two captive Gorrem, then fly cover while they tap the
 * Exploiters. ALIEN11 restores passive income only above 1000 credits. */
static void    recover_gorrem(int time)                                                                                 {
    if (time > 300) {
        return;
    }
    int aircraft = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->team || unit->hp <= 0) {
            continue;
        }
        if (unit->type_id == MT_ZISP || unit->type_id == MT_ORTU) {
            if (time == 10 || time == 20 || time == 30) {
                single_order(unit, aircraft++ & 1 ? (ivec2_t){118, 42} : (ivec2_t){40, 10}, true);
            } else if (time == 55) {
                single_order(unit, aircraft++ & 1 ? (ivec2_t){76, 24} : (ivec2_t){24, 6}, true);
            }
        }
        if (unit->type_id != MT_GORREM || unit->special.link) {
            continue;
        }
        if (time < 140) {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {unit->id}});
            if (!unit->special.link && (!P_HasMoveOrder(unit) || !(time % 20))) {
                single_order(unit, DC_OccupiedPosition(unit).x > 55 ? (ivec2_t){86, 14} : (ivec2_t){31, 10}, true);
            }
        } else if (!P_HasMoveOrder(unit)) {
            single_order(unit, (ivec2_t){63, 21}, false);
        }
    }
    if (time >= 30 && time <= 130 && !(time % 10)) {
        position_squad(DC_TYPE_GRAY,           (ivec2_t){63, 21}, false, false);
        position_squad(DC_TYPE_GRAY_COMMANDER, (ivec2_t){63, 21}, false, false);
    }
}

/* destroying the transmitter in COUN08 block 8 awards Vato. */
static void    transmitter(int time)                                                                                    {
    mobj_t *object = find_actor(3, MT_TRANSMITTER);
    if (!object) {
        return;
    }
    ivec2_t cell = DC_OccupiedPosition(object);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->team || unit->hp <= 0 || (unit->traits & (MF_MOBILE | MF_ATTACK)) != (MF_MOBILE | MF_ATTACK)) {
            continue;
        }
        if (unit->type_id == MT_GRAY_COMMANDER && time < 15) {
            continue;
        }
        if (P_VisibleToPlayer(object) && P_CanTarget(unit, object)) {
            if (unit->attack.target != object) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_MODE,   .target = 0,          .count = 1, .units = {unit->id}});
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK, .target = object->id, .count = 1, .units = {unit->id}});
            }
        } else if (!P_HasMoveOrder(unit) || !(time % 20)) {
            single_order(unit, cell, true);
        }
    }
}

// the recovered aircraft circles its city. Individual fighters can
// close on visible guns without waiting for the next group order.
static void    intercept(mobj_t *unit, ivec2_t center, bool patrol)                                                     {
    if (!unit) {
        return;
    }
    const mobj_t *target = NULL;
    int           best   = patrol ? 28 * 28 : 15 * 15;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *enemy = (const mobj_t *)p;
        if (p->function != P_MobjThinker || enemy->remove || enemy->hp <= 0 || !enemy->team || enemy->team >= DC_PLAYER_COUNT || !(enemy->traits & MF_ATTACK) || (patrol && !(enemy->traits & MF_MOBILE)) || !P_VisibleToPlayer(enemy) || !P_CanTarget(unit, enemy)) {
            continue;
        }
        ivec2_t delta    = ivec2_sub(center, DC_OccupiedPosition(enemy));
        int     distance = delta.x * delta.x + delta.y * delta.y;
        if (distance < best) {
            best   = distance;
            target = enemy;
        }
    }
    ivec2_t delta = ivec2_sub(DC_OccupiedPosition(unit), center);
    if (target && (patrol || !P_InAttackRange(unit, target))) {
        single_order(unit, DC_OccupiedPosition(target), false);
    } else if (patrol && !target && abs(delta.x) + abs(delta.y) > 6) {
        single_order(unit, center, false);
    }
}

static void    defend_city(ivec2_t base, int radius)                                                                    {
    const mobj_t *threat = NULL;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->team >= DC_PLAYER_COUNT || (unit->traits & (MF_MOBILE | MF_ATTACK)) != (MF_MOBILE | MF_ATTACK)) {
            continue;
        }
        ivec2_t at = DC_OccupiedPosition(unit);
        if (!unit->team) {
            if (!radius && unit->type_id != MT_GRAY_COMMANDER && unit->type_id != MT_HUMAN_COMMANDER) {
                intercept(unit, at, false);
            }
        } else if (!threat && radius && P_VisibleToPlayer(unit)) {
            ivec2_t delta = ivec2_sub(at, base);
            if (delta.x * delta.x + delta.y * delta.y <= radius * radius) {
                threat = unit;
            }
        }
    }
    if (threat) {
        position_squad(-1, DC_OccupiedPosition(threat), false, false);
    }
}

static void    meet_commander(int time)                                                                                 {
    if (time <= 30) {
        position_squad(DC_TYPE_GRAY_COMMANDER, (ivec2_t){22, 57}, true, false);
    } else if (time <= 100) {
        position_squad(DC_TYPE_GRAY_COMMANDER, (ivec2_t){74, 57}, true, false);
    } else if (time <= 165) {
        position_squad(DC_TYPE_GRAY_COMMANDER, (ivec2_t){112, 48}, true, false);
    } else if (time <= 350 && find_actor(6, MT_HUMAN_COMMANDER)) {
        position_squad(DC_TYPE_GRAY_COMMANDER, (ivec2_t){35, 5}, true, false);
    }
}

/* reuse a worker on a depleted vent before paying for another one.
 * Reserve one distinct destination per worker already on the way. */
static bool    assign_vents(const Offensive *plan, bool gray, int time, ivec2_t base, int fighters)                     {
    bool    frontier = plan->orders & FRONTIER;
    bool    outposts = plan->orders & OUTPOSTS;
    bool    assigned[level.resource_vent_count + 1];
    mobj_t *idle[DC_MAX_TROOPS];
    int     workers  = 0;
    int     waiting  = 0;
    memset(assigned, 0, sizeof(assigned));
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->team || unit->hp <= 0 || !(unit->traits & MF_HARVESTER)) {
            continue;
        }
        ++workers;
        int vent = unit->harvest.target;
        if (unit->harvest.phase != HARVEST_PHASE_NONE && (unsigned)vent < (unsigned)level.resource_vent_count && P_VentYields(&level.resource_vents[vent])) {
            assigned[vent] = true;
        } else if (waiting < DC_MAX_TROOPS) {
            idle[waiting++] = unit;
        }
    }
    for (int i = 0; i <= waiting; ++i) {
        int best = plan->well_radius ? plan->well_radius * plan->well_radius : frontier ? 85 * 85 : outposts ? 94 * 94 : INT_MAX;
        int next = -1;
        for (int k = 0; k < level.resource_vent_count; ++k) {
            const resourcevent_t *deposit = &level.resource_vents[k];
            if (assigned[k] || !P_VentYields(deposit) || (!frontier && !outposts && deposit->occupant)) {
                continue;
            }
            ivec2_t delta    = ivec2_sub(deposit->cell, base);
            int     distance = delta.x * delta.x + delta.y * delta.y;
            if (distance < best) {
                best = distance;
                next = k;
            }
        }
        if (next < 0) {
            break;
        }
        assigned[next] = true;
        if (i < waiting) {
            if (!outposts || !(time % 10)) {
                fixed2_t at = level.resource_vents[next].attachment;
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .position = fixed3_from_fixed2(at, 0), .count = 1, .units = {idle[i]->id}});
            }
            continue;
        }
        if (workers >= plan->workers) {
            break;
        }
        bool expand = !workers || ((time < plan->muster || (plan->orders & SUSTAIN)) && best < 90 * 90 && (fighters >= plan->guard || time < 60));
        if (frontier) {
            expand = time < plan->muster && (!workers || time > 60);
        } else if (outposts) {
            expand = !workers || time > 100;
        }
        if (expand) {
            int                            button = gray ? DC_UI_BROZAAR : DC_UI_EXPLOITER;
            const StaticProductDefinition *item   = G_ModelProductByUIId(NULL, button);
            assert(item);
            if (!(time % (outposts ? 10 : 15)) && level.player_resources[0][0] >= item->cost) {
                commission(button, 1);
            }
            return outposts ? time >= 2700 : workers && fighters < plan->guard;
        }
    }
    return true;
}

/* keep the nearest wells supplied while Medi-Crafts repair Toxx */
static void    supply(const Offensive *plan, bool gray, int time, ivec2_t base)                                         {
    int targets[3] = {0};
    int count      = 0;
    for (int k = 0; k < level.resource_vent_count; ++k) {
        const resourcevent_t *deposit = &level.resource_vents[k];
        if (!deposit->active || deposit->rate <= 0 || !deposit->amount) {
            continue;
        }
        ivec2_t delta    = ivec2_sub(deposit->cell, base);
        int     distance = delta.x * delta.x + delta.y * delta.y;
        if (distance >= 63 * 63) {
            continue;
        }
        int index = count;
        while (index) {
            ivec2_t prev = ivec2_sub(level.resource_vents[targets[index - 1]].cell, base);
            if (prev.x * prev.x + prev.y * prev.y <= distance) {
                break;
            }
            if (index < 3) {
                targets[index] = targets[index - 1];
            }
            --index;
        }
        if (index < 3) {
            targets[index] = k;
            count += count < 3;
        }
    }
    int workers = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->team || unit->hp <= 0 || unit->native_type_id != (gray ? DC_TYPE_BROZAAR : DC_TYPE_EXPLOITER)) {
            continue;
        }
        int rank = workers++;
        if (!(time % 10) && rank < count && (unit->harvest.target != targets[rank] || unit->harvest.phase == HARVEST_PHASE_NONE)) {
            fixed2_t at = level.resource_vents[targets[rank]].attachment;
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .position = fixed3_from_fixed2(at, 0), .count = 1, .units = {unit->id}});
        }
    }
    if (workers < count && time < plan->muster && time % 30 == 5) {
        commission(gray ? DC_UI_BROZAAR : DC_UI_EXPLOITER, 1);
    }
}

static void    economy(const Offensive *plan, bool gray, int time, int *vent, ivec2_t base, int infantry, int fighters) {
    mobj_t *worker = find_actor(0, gray ? MT_SLUG : MT_EXPLOITER);
    if (!worker && !(time % 20)) {
        commission(gray ? DC_UI_BROZAAR : DC_UI_EXPLOITER, 1);
    }
    if ((plan->orders & OUTPOSTS) && base.x) {
        if (!assign_vents(plan, gray, time, base, fighters)) {
            return;
        }
    } else if ((plan->orders & EXPAND) && base.x) {
        supply(plan, gray, time, base);
    } else if (worker && base.x) {
        if (*vent < 0 || !P_VentYields(&level.resource_vents[*vent])) {
            int best = INT_MAX;
            *vent    = -1;
            for (int k = 0; k < level.resource_vent_count; ++k) {
                resourcevent_t *deposit = &level.resource_vents[k];
                if (!deposit->active || deposit->rate <= 0 || !deposit->amount) {
                    continue;
                }
                ivec2_t delta    = ivec2_sub(deposit->cell, base);
                int     distance = delta.x * delta.x + delta.y * delta.y;
                if (distance < best) {
                    best  = distance;
                    *vent = k;
                }
            }
        }
        if (*vent >= 0 && !(time % 15) && worker->harvest.phase != HARVEST_PHASE_MINING) {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .position = fixed3_from_fixed2(level.resource_vents[*vent].attachment, 0), .count = 1, .units = {worker->id}});
        }
    }
    if (plan->series == HUMAN && plan->number == 15 && time < 260) {
        /* Toxx starts with one hit point. Repair it before the first raid. */
        static const int clinic[] = {DC_UI_SCIPOD, DC_UI_ROBOFTR, DC_UI_SCIPOD2, DC_UI_RSCHBAY};
        for (size_t i = 0; i < sizeof(clinic) / sizeof(*clinic); ++i) {
            const StaticProductDefinition *item = G_ModelProductByUIId(NULL, clinic[i]);
            assert(item);
            if (!DC_PrerequisiteMet(0, item->row_id)) {
                commission(clinic[i], 1);
                return;
            }
        }
        if (time < 145 && !(time % 20)) {
            commission(DC_UI_MEDI_CRAFT, 1);
        }
        if (time < 125) {
            return;
        }
    }
    static const int builds[][4] = {
        {DC_UI_BARRACKS, DC_UI_SCIPOD,   DC_UI_TROOPER_WEAPON, DC_UI_TROOPER_ARMOR},
        {DC_UI_WARFOLD,  DC_UI_BREEDPOD, DC_UI_GRAY_WEAPON,    DC_UI_GRAY_ARMOR}
    };
    int limit = plan->orders & RESEARCH ? 4 : 1;
    for (int i = 0; i < limit; ++i) {
        int                            button = builds[gray][i];
        const StaticProductDefinition *item   = G_ModelProductByUIId(NULL, button);
        assert(item);
        if (DC_DependencyAllowed(0, item->row_id) && !DC_PrerequisiteMet(0, item->row_id)) {
            commission(button, 1);
            return;
        }
    }
    if (plan->orders & EXPAND) {
        if (fighters < 100) {
            commission(gray ? DC_UI_GRAY : DC_UI_TROOPER, 10);
        }
    } else if (infantry < 60) {
        commission(gray ? DC_UI_GRAY : DC_UI_TROOPER, 4);
    }
}

/* AERO01 has no player city. Each of the three starting Troopers scouts
 * a different hive. Keep the commander safe and let nearby medics stop. */
static void    discover_hives(RtsGameModel *model)                                                                      {
    tick(model, 7 * RTS_TICRATE);
    static const int sides[]   = {3, 2, 4};
    uint32_t         scouts[3] = {0};
    int              count     = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap && count < 3; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && !unit->team && unit->type_id == MT_TROOPER) {
            scouts[count++] = unit->id;
        }
    }
    assert(count == 3);
    for (int time = 0; time < 3100 && !G_LevelOutcome(); time += 5) {
        ivec2_t hives[DC_PLAYER_COUNT] = {0};
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            const mobj_t *unit = (const mobj_t *)th;
            if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->team < 2 || unit->team > 4 || unit->type_id < MT_EXCOPOD || unit->type_id > MT_ALIEN_RSCHIVE) {
                continue;
            }
            if (!hives[unit->team].x || unit->type_id == MT_ALIEN_MINDHIVE) {
                hives[unit->team] = DC_OccupiedPosition(unit);
            }
        }
        if (!(time % 30) && time < 165) {
            for (int i = 0; i < count; ++i) {
                mobj_t *scout = P_MobjById(scouts[i]);
                if (scout && scout->hp > 0) {
                    single_order(scout, hives[sides[i]], true);
                }
            }
        }
        if (!(time % 15)) {
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function != P_MobjThinker || unit->remove || unit->team || unit->hp <= 0 || !(unit->traits & MF_MOBILE) || !(unit->traits & MF_SELECTABLE) || unit->type_id == MT_HUMAN_COMMANDER || unit->id == scouts[0] || unit->id == scouts[1] || unit->id == scouts[2]) {
                    continue;
                }
                int target = 0;
                int best   = INT_MAX;
                for (int i = 2; i <= 4; ++i) {
                    if (!hives[i].x) {
                        continue;
                    }
                    ivec2_t delta    = ivec2_sub(DC_OccupiedPosition(unit), hives[i]);
                    int     distance = delta.x * delta.x + delta.y * delta.y;
                    if (distance < best) {
                        best   = distance;
                        target = i;
                    }
                }
                if (target && (unit->type_id != MT_MEDI_CRAFT || best >= 56)) {
                    single_order(unit, hives[target], false);
                }
            }
        }
        tick(model, 5 * RTS_TICRATE);
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY && find_actor(0, MT_HUMAN_COMMANDER));
    printf("PASS: AERO01 won with three scout orders and reinforcements at tick %d\n", leveltime);
}

/* secure the economy before growing a mechanized force. Switch to
 * ranged troops when the remaining city slots are hard to reach. */
static void    assemble(const Offensive *plan, bool gray, int time, ivec2_t base, int infantry, int fighters)           {
    bool frontier = plan->orders & FRONTIER;
    bool walkers  = !plan->switch_to_infantry || time < plan->switch_to_infantry;
    int  basic    = gray ? DC_UI_GRAY    : DC_UI_TROOPER;
    int  heavy    = gray ? DC_UI_SYDEMON : DC_UI_REAPER;
    if (!base.x) {
        return;
    }
    if (!frontier && !DC_PrerequisiteMet(0, gray ? DC_DEPEND_MIND_HIVE : DC_DEPEND_EXO_CENTER)) {
        commission(gray ? DC_UI_MIND_HIVE : DC_UI_EXO_CENTER, 1);
        return;
    }
    if (!assign_vents(plan, gray, time, base, fighters)) {
        return;
    }
    // the fuel caches in ALIEN04 can finance a bomber force before
    // the opposing base recruits enough anti-aircraft defenders
    if (plan->orders & (AIR_STRIKE | SNIPERS)) {
        bool      bombers = (plan->orders & AIR_STRIKE) != 0;
        const int tech[]  = {DC_UI_WARFOLD, DC_UI_BREEDPOD, bombers ? DC_UI_GENESAC : DC_UI_PODUPGRADE, bombers ? DC_UI_PODUPGRADE : DC_UI_NEURHIVE};
        for (size_t i = 0; i < sizeof(tech) / sizeof(*tech); ++i) {
            const StaticProductDefinition *buy = G_ModelProductByUIId(NULL, tech[i]);
            if (!DC_PrerequisiteMet(0, buy->row_id) && G_ModelProductAvailable(NULL, 0, buy)) {
                commission(tech[i], 1);
                return;
            }
        }
        if (fighters < 60) {
            commission(bombers ? DC_UI_ORTU : DC_UI_GORREM, bombers ? 4 : 2);
        }
        return;
    }
    if ((plan->orders & SIEGE) && fighters >= plan->guard && time >= 100) {
        const StaticProductDefinition *gun     = G_ModelProductByUIId(NULL, gray ? DC_UI_ATRIL : DC_UI_BARRAGER);
        const StaticProductDefinition *factory = G_ModelProductByUIId(NULL, gray ? DC_UI_GENESAC : DC_UI_ROBOFTR);
        if (DC_PrerequisiteMet(0, factory->row_id) && (!G_ModelProductAvailable(NULL, 0, gun) || G_CountPlannedActors(0, G_ModelActorIdForProduct(gun)) * 4 < fighters)) {
            return;
        }
    }
    if (plan->series == ALIEN && plan->number == 11 && !find_actor(0, MT_SLUG)) {
        return;
    }
    int steps[] = {gray ? DC_UI_WARFOLD : DC_UI_BARRACKS, gray ? DC_UI_BREEDPOD : DC_UI_SCIPOD, gray ? DC_UI_GENESAC : DC_UI_ROBOFTR};
    int limit   = walkers && (!frontier || (plan->orders & RESEARCH)) ? 3 : 1;
    for (int i = 0; i < limit; ++i) {
        const StaticProductDefinition *item = G_ModelProductByUIId(NULL, steps[i]);
        if (item && G_ModelProductAvailable(NULL, 0, item) && !DC_PrerequisiteMet(0, item->row_id)) {
            if (fighters < plan->guard && i >= (frontier ? 2 : 1)) {
                break;
            }
            commission(steps[i], 1);
            return;
        }
    }
    if (frontier) {
        if (fighters < 100) {
            if (plan->orders & RESEARCH) {
                commission(heavy, 3);
                if (level.player_resources[0][0] < G_ModelProductByUIId(NULL, heavy)->cost && fighters >= plan->guard) {
                    return;
                }
            }
            commission(basic, 5);
        }
        return;
    }
    int unit = walkers && G_ModelProductAvailable(NULL, 0, G_ModelProductByUIId(NULL, heavy)) ? heavy : basic;
    if ((plan->orders & RESEARCH) && fighters >= plan->guard) {
        static const int upgrades[2][2][5] = {
            {
                {DC_UI_TROOPER_ARMOR,  DC_UI_TROOPER_WEAPON,  DC_UI_SCIPOD2,    DC_UI_TROOPER_ARMOR_2,  DC_UI_TROOPER_WEAPON_2},
                {DC_UI_REAPER_ARMOR,   DC_UI_REAPER_WEAPON,   DC_UI_SCIPOD2,    DC_UI_REAPER_ARMOR_2,   DC_UI_REAPER_WEAPON_2}
            },
            {
                {DC_UI_GRAY_ARMOR,     DC_UI_GRAY_WEAPON,     DC_UI_PODUPGRADE, DC_UI_GRAY_ARMOR_2,     DC_UI_GRAY_WEAPON_2},
                {DC_UI_SY_DEMON_ARMOR, DC_UI_SY_DEMON_WEAPON, DC_UI_PODUPGRADE, DC_UI_SY_DEMON_ARMOR_2, DC_UI_SY_DEMON_WEAPON_2}
            }
        };
        for (size_t i = 0; i < sizeof(upgrades[0][0]) / sizeof(int); ++i) {
            const StaticProductDefinition *item = G_ModelProductByUIId(NULL, upgrades[gray][walkers][i]);
            assert(item);
            if (!DC_PrerequisiteMet(0, item->row_id) && G_ModelProductAvailable(NULL, 0, item)) {
                commission(item->ui_id, 1);
                if (!DC_PrerequisiteMet(0, item->row_id)) {
                    return;
                }
            }
        }
    }
    if (fighters < 100) {
        if (unit != basic && (plan->orders & MIXED) && (infantry * 3 < fighters || infantry < plan->guard)) {
            commission(basic, 2);
        }
        commission(unit, 5);
    }
}

/* use ordinary movement and attack commands for the campaign aircraft.
 * Prioritize visible armed opponents before engaging the next module. */
static void    pilot(mobj_t *fly, mobj_t *site, int seconds, int rank)                                                  {
    if (!fly || !site) {
        return;
    }
    ivec2_t pos  = DC_OccupiedPosition(fly);
    ivec2_t goal = DC_OccupiedPosition(site);
    int priority = fly->type_id == MT_VATO ? 75 : fly->type_id == MT_TOXX && rank != 2 ? 250 : 50;
    if (fly->type_id == MT_URUR) {
        priority = 700;
    }
    if (!engage(fly, site, priority, false)) {
        int     distance = (fly->type_id == MT_TOXX && rank == 2) || (fly->type_id == MT_VATO && rank) ? 8 : fly->type_id == MT_TOXX || fly->type_id == MT_PORT ? 7 : 6;
        if (fly->type_id == MT_URUR) {
            distance = 9;
        }
        ivec2_t delta = ivec2_sub(goal, pos);
        if (abs(delta.x) > abs(delta.y)) {
            goal.x += delta.x > 0 ? -distance : distance;
        } else {
            goal.y += delta.y > 0 ? -distance : distance;
        }
        if (!P_HasMoveOrder(fly) || !(seconds % 5)) {
            single_order(fly, goal, true);
        }
    }
    if (!(seconds % 3)) {
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            mobj_t *m = (mobj_t *)p;
            if (p->function != P_MobjThinker || m->remove || m->team || m->hp <= 0 || m->type_id != MT_MEDI_CRAFT) {
                continue;
            }
            ivec2_t d = ivec2_sub(DC_OccupiedPosition(m), pos);
            if (abs(d.x) > 6 || abs(d.y) > 6) {
                single_order(m, pos, true);
            }
        }
    }
}

static bool    commission_next(int button)                                                                              {
    const StaticProductDefinition *item = G_ModelProductByUIId(NULL, button);
    if (!item || DC_PrerequisiteMet(0, item->row_id) || !G_ModelProductAvailable(NULL, 0, item)) {
        return false;
    }
    commission(button, 1);
    return true;
}

// AERO08 opens the second vent late. Protect the new well, keep a
// reserve for the three landings and send the battery north first.
static void    siege(const Offensive *plan, mobj_t *site, int time, ivec2_t home, bool relief, bool veteran)            {
    enum { EAST = 6, GUARDS = 5, OUTPOST_END = 520 };
    static const ivec2_t perimeter[] = {
        { 5,  8}, { 8,  4}, {-4,  9}, {12,  5}, {11, 10}, { 2,  9}, {-5,  6}, { 7,  0},
        { 9,  7}, { 5, 10}, {-6,  9}, {10, -3}, { 1, -5}, { 2, 12}, {-3, 11}, {12,  8},
    };
    static const ivec2_t outpost[] = {
        { 0,  4}, { 4,  0}, {-4, -2}, { 2, -4}, { 4,  4}, {-3,  3}, { 4, -3}, {-4,  0},
    };
    const ivec2_t well       = {44, 37};
    int           claim      = veteran ? 215 : 240;
    int           guns       = veteran ? 24 : 18;
    int           wall       = veteran ? 8 : 10;
    int           detachment = veteran ? 5 : 2;
    int           launch     = veteran ? 1590 : 1550;
    int           counter    = veteran ? 1695 : 1640;
    bool          landing    = time >= counter && time < (veteran ? 1755 : 1705);
    bool          forward    = time >= (veteran ? 80 : 180) && time < OUTPOST_END;
    ivec2_t       rally      = {21, veteran ? 13 : 17};

    const resourcevent_t *deposit = NULL;
    const resourcevent_t *initial = NULL;
    for (int i = 0; i < level.resource_vent_count; ++i) {
        const resourcevent_t *vent = &level.resource_vents[i];
        if (ivec2_equal(vent->cell, well)) {
            deposit = vent;
        } else if (ivec2_equal(vent->cell, (ivec2_t){2, 8})) {
            initial = vent;
        }
    }
    assert(deposit && initial);
    int  towers  = 0;
    int  escorts = 0;
    int  cannons = 0;
    int  workers = 0;
    bool mining  = false;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function != P_MobjThinker || unit->team || unit->remove || unit->hp <= 0 || DC_IsEffect(unit)) {
            continue;
        }
        ivec2_t at = DC_OccupiedPosition(unit);
        if (unit->type_id == MT_MOBILE_TOWER) {
            if (at.x < 31 && at.y < 31) {
                ++towers;
            } else {
                ++escorts;
            }
        } else if (unit->type_id == MT_THUNDERBOLT) {
            ++cannons;
        } else if (unit->type_id == MT_EXPLOITER) {
            ++workers;
            if (unit->harvest.phase == HARVEST_PHASE_MINING) {
                mining |= at.x == well.x;
            } else {
                const resourcevent_t *goal = time < claim && unit->harvest.phase == HARVEST_PHASE_NONE ? initial : deposit;
                if (P_VentYields(goal) && (!P_HasMoveOrder(unit) || unit->harvest.phase == HARVEST_PHASE_NONE)) {
                    G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {unit->id}, .position = fixed3_from_fixed2(goal->attachment, 0)});
                }
            }
        }
    }

    int carriers = 0;
    int battery  = 0;
    int infantry = 0;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function != P_MobjThinker || unit->team || unit->remove || unit->hp <= 0 || DC_IsEffect(unit)) {
            continue;
        }
        ivec2_t at = DC_OccupiedPosition(unit);
        if (unit->type_id == MT_TURRET_CARRIER) {
            bool    cover  = forward && escorts < detachment && towers >= 2;
            ivec2_t goal   = cover ? ivec2_add(well, outpost[(escorts + carriers) % (sizeof(outpost) / sizeof(*outpost))]) : ivec2_add(home, perimeter[(towers + carriers) % (sizeof(perimeter) / sizeof(*perimeter))]);
            ivec2_t delta  = ivec2_sub(at, goal);
            int     range  = abs(delta.x) + abs(delta.y);
            int     radius = cover ? 4 : 5;
            ++carriers;
            if (range <= radius || (!P_HasMoveOrder(unit) && at.y >= home.y + 3 && at.x > home.x + 6 && range <= radius + 3)) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {unit->id}});
            } else if (!P_HasMoveOrder(unit) || !(time % 45)) {
                single_order(unit, goal, true);
            }
        } else if (unit->type_id == MT_THUNDERBOLT) {
            ++battery;
            ivec2_t goal;
            if (landing && battery <= GUARDS) {
                // block 12 lands Atril behind the city once the first hive falls
                goal = battery % 2 ? (ivec2_t){4, 4} : (ivec2_t){10, 3};
            } else if (battery <= GUARDS || time < plan->muster || !site || relief) {
                goal = veteran && forward && battery == 1 ? (ivec2_t){38, 29} : (ivec2_t){rally.x - 6 + battery % 5, rally.y - 7 + battery % 4};
                ivec2_t delta = ivec2_sub(at, goal);
                if (unit->special.bombard || (!unit->attack.target && !P_HasMoveOrder(unit) && !(time % plan->interval) && abs(delta.x) + abs(delta.y) > 6)) {
                    single_order(unit, goal, false);
                }
                continue;
            } else if (site->team == EAST && !find_actor(EAST, MT_ALIEN_MINDHIVE)) {
                goal = (ivec2_t){94, 54};
            } else {
                goal = DC_OccupiedPosition(site);
                if (site->type_id == MT_ALIEN_MINDHIVE) {
                    int offset = veteran ? 1 : 0;
                    goal = ivec2_add(goal, (ivec2_t){offset + (site->team == EAST), offset});
                }
            }
            if (!unit->special.bombard || !ivec2_equal(fixed2_cell(unit->special.ground), goal)) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK_GROUND, .count = 1, .units = {unit->id}, .position = fixed3_from_fixed2(fixed2_cell_center(goal), 0)});
            }
        } else if ((unit->traits & (MF_ATTACK | MF_MOBILE)) == (MF_ATTACK | MF_MOBILE) && unit->type_id != MT_URUR) {
            if (unit->type_id == MT_HUMAN_COMMANDER && unit->ability_charge > DC_INSPIRATION_COST && !(time % 20)) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {unit->id}});
            }
            if (site && (plan->orders & FOCUS) && engage(unit, site, 0, true)) {
                continue;
            }
            ivec2_t goal = {rally.x + infantry % 4 - 2, rally.y + infantry / 4 % 4 - 2};
            if (relief) {
                goal = (ivec2_t){9, 11};
            } else if (landing && !veteran && infantry < 7) {
                goal = (ivec2_t){7, 5};
            } else if (site && time >= launch) {
                goal = DC_OccupiedPosition(site);
            } else if (forward && infantry < plan->guard) {
                goal = (ivec2_t){well.x - 1 + infantry % 4, well.y + infantry / 4 % 3};
            }
            ivec2_t delta = ivec2_sub(at, goal);
            if (!unit->attack.target && (!(time % plan->interval) || !P_HasMoveOrder(unit)) && abs(delta.x) + abs(delta.y) > 5) {
                single_order(unit, goal, false);
            }
            ++infantry;
        }
    }

    if (!home.x) {
        return;
    }
    if (commission_next(DC_UI_SCIPOD2) || commission_next(DC_UI_ROBOFTR2)) {
        return;
    }
    if (workers < plan->workers && time >= claim && time < (veteran ? 760 : 1200) && !mining && !deposit->occupant) {
        commission(DC_UI_EXPLOITER, 1);
        return;
    }
    int total = towers + carriers + escorts;
    if (total < 2 || (forward && total < 2 + detachment)) {
        commission(DC_UI_FIRESTORM, 1);
        return;
    }
    if (cannons < (veteran ? 3 : 2)) {
        commission(DC_UI_BARRAGER, 1);
        return;
    }
    if (commission_next(DC_UI_BARRAGER_WEAPON) || commission_next(DC_UI_BARRAGER_WEAPON_2)) {
        return;
    }
    if (towers + carriers < wall && cannons >= (veteran ? 5 : 2)) {
        commission(DC_UI_FIRESTORM, 1);
    } else if (cannons < guns) {
        commission(DC_UI_BARRAGER, 1);
    } else {
        commission(DC_UI_REAPER, 3);
    }
}

static void    offensive(RtsGameModel *model, const Offensive *plan, const char *path)                                  {
    load(model, path);
    int rank = DC_Debrief(false, plan->number - 1).rank;
    if (rank) {
        for (size_t i = 0; i < sizeof(veterans) / sizeof(*veterans); ++i) {
            if (veterans[i].plan.series == plan->series && veterans[i].plan.number == plan->number && rank == veterans[i].rank) {
                plan = &veterans[i].plan;
                break;
            }
        }
    }
    if (plan->series == ALIEN && plan->number == 10) {
        establish_hive(model);
    } else {
        if (plan->series == COUNCIL && plan->number == 2) {
            position_squad(-1, (ivec2_t){15, 27}, true, true);
        }
        tick(model, 5 * RTS_TICRATE);
    }
    if (plan->series == AERO && plan->number == 1) {
        discover_hives(model);
        return;
    }
    bool    gray         = plan->series == ALIEN || plan->series == COUNCIL;
    bool    drones       = plan->series == COUNCIL && plan->number == 3;
    bool    stores       = plan->series == ALIEN && plan->number == 4;
    bool    racks        = plan->series == HUMAN && plan->number == 9;
    bool    retreat      = plan->series == HUMAN && plan->number == 5;
    bool    theft        = plan->series == ALIEN && plan->number == 11;
    bool    vato         = plan->series == COUNCIL && plan->number == 8;
    bool    council_hive = plan->series == AERO && plan->number == 8;
    bool    crash_site   = plan->series == AERO && plan->number == 4;
    bool    jungle       = plan->series == HUMAN && plan->number == 13;
    int     vent         = -1;
    int     fallen       = 0;
    int     defend_till  = 0;
    bool    advancing    = !plan->wave;
    ivec2_t base         = {0};
    for (int time = 0; time < plan->seconds && !G_LevelOutcome(); time += 5) {
        mobj_t *targets[DC_PLAYER_COUNT] = {0};
        int     infantry                 = 0;
        int     fighters                 = 0;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->team >= DC_PLAYER_COUNT || (unit->traits & MF_MISSILE) || unit->type_id == MT_DROPSHIP) {
                continue;
            }
            bool center = unit->type_id == MT_EXCOPOD || unit->type_id == MT_ALIEN_MINDHIVE;
            if (!unit->team) {
                if ((unit->traits & (MF_MOBILE | MF_ATTACK)) == (MF_MOBILE | MF_ATTACK)) {
                    ++fighters;
                }
                /* rocket smoke also has native type zero, the Trooper row */
                if (unit->type_id == MT_TROOPER || unit->type_id == MT_GREY) {
                    ++infantry;
                }
                if (center) {
                    base = DC_OccupiedPosition(unit);
                }
                continue;
            }
            bool city  = unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE;
            bool drone = drones && unit->team == 7 && unit->type_id == MT_SCID;
            bool guard = stores && unit->team == 2 && unit->type_id == MT_TROOPER;
            bool rack  = racks && unit->team == 4 && unit->type_id == MT_FETU;
            if ((city || drone || guard || rack) && (!targets[unit->team] || center)) {
                targets[unit->team] = unit;
            }
        }
        mobj_t *target = NULL;
        for (const char *team = plan->targets; *team && !target; ++team) {
            target = targets[*team - '0'];
        }
        if (council_hive) {
            enum { COUNCIL_BASE = 4, RETURN_TO_CITY = 60, NORTH_LEG = 76, EAST_LEG = 40 };
            // keep Urur over the city during the counterattack. Fly
            // along the north edge to bypass the anti-aircraft screen.
            if (find_actor(0, MT_URUR) && !fallen) {
                fallen      = 1;
                defend_till = time + RETURN_TO_CITY;
            }
            siege(plan, target, time, base, fallen && time < defend_till, rank >= 2);
            uint32_t id = target ? target->id : 0;
            for (int j = 0; j < 5; ++j) {
                mobj_t *site    = P_MobjById(id);
                mobj_t *fly     = find_actor(0, MT_URUR);
                int     elapsed = time + j - defend_till;
                if (fly && elapsed < 0) {
                    intercept(fly, base, true);
                } else if (fly && site && site->team == COUNCIL_BASE && elapsed < NORTH_LEG + EAST_LEG) {
                    if (!j) {
                        single_order(fly, elapsed < NORTH_LEG ? (ivec2_t){9, 130} : (ivec2_t){139, 137}, true);
                    }
                } else if (fly && site) {
                    pilot(fly, site, time + j, rank);
                }
                tick(model, RTS_TICRATE);
            }
            continue;
        }
        if (racks && !targets[1] && !targets[2] && targets[4] && time >= 10 && !(time % 50)) {
            position_squad(DC_TYPE_TROOPER, (ivec2_t){54, 88}, false, false);
        }
        /* two wounded turrets cover ALIEN06's western well. Secure
         * it before the second Brozaar arrives and keep the escort there. */
        if (plan->series == ALIEN && plan->number == 6) {
            if (!time) {
                position_squad(DC_TYPE_ORTU, (ivec2_t){5, 73}, false, false);
            } else if (time >= 40 && time < 270 && !(time % 20)) {
                position_squad(-1, (ivec2_t){5, 73}, false, true);
            }
        }
        if (rank && plan->series == ALIEN && plan->number == 3 && time >= 40 && time < 240 && !(time % 20)) {
            position_squad(-1, (ivec2_t){91, 11}, false, false);
        }
        if (plan->series == AERO && plan->number == 7 && time < plan->muster && !(time % 50)) {
            position_squad(-1, (ivec2_t){123, 133}, false, true);
        }
        // after establishing a screen, reserve one gun per four fighters
        if ((plan->orders & SIEGE) && base.x && fighters >= plan->guard && time >= 100) {
            commission(gray ? DC_UI_PODUPGRADE  : DC_UI_SCIPOD2,  1);
            commission(gray ? DC_UI_GENEUPGRADE : DC_UI_ROBOFTR2, 1);
            const StaticProductDefinition *gun = G_ModelProductByUIId(NULL, gray ? DC_UI_ATRIL : DC_UI_BARRAGER);
            if (G_ModelProductAvailable(NULL, 0, gun) && G_CountPlannedActors(0, G_ModelActorIdForProduct(gun)) * 4 < fighters) {
                commission(gun->ui_id, 1);
            }
        }
        if (theft) {
            recover_gorrem(time);
            // intercept raids on the hive once both siphons are attached
            if (time >= 70 && time <= 150 && !(time % 10)) {
                position_squad(DC_TYPE_ZISP, (ivec2_t){88, 99}, true,  false);
                position_squad(DC_TYPE_ORTU, (ivec2_t){87, 94}, false, false);
            }
        }
        if (!time && vato) {
            commission(DC_UI_SYDEMON, 5);
        }
        if (plan->orders & (FRONTIER | WALKERS | MIXED)) {
            assemble(plan, gray, time, base, infantry, fighters);
        } else {
            economy(plan, gray, time, &vent, base, infantry, fighters);
        }
        if (theft && time >= 200 && time < 1200 && !(time % 10)) {
            // shield the first Brozaar on the eastern vent
            position_squad(-1, (ivec2_t){110, 102}, false, true);
        }
        if (theft && !find_actor(0, MT_SLUG)) {
            tick(model, 5 * RTS_TICRATE);
            continue;
        }
        if (stores && time >= 125 && time <= 350 && !(time % 10)) {
            // screen the western approach to the second vent
            position_squad(-1, (ivec2_t){58, 94}, false, false);
        }
        if (plan->series == ALIEN && plan->number == 3 && time >= 20 && time <= (rank ? 300 : 400) && !(time % 15)) {
            // protect the cryogenic chamber before the northern raid
            position_squad(-1, rank ? (ivec2_t){90, 13} : (ivec2_t){84, 20}, false, true);
        }
        if (plan->series == ALIEN && plan->number == 3 && time < 100 && !(time % 30)) {
            position_squad(DC_TYPE_GRAY_COMMANDER, (ivec2_t){94, 10}, true, false);
        }
        if (plan->series == ALIEN && plan->number == 8) {
            meet_commander(time);
        }
        if (retreat && !targets[1] && !targets[2]) {
            position_squad(DC_TYPE_HUMAN_COMMANDER, (ivec2_t){11, 20}, true, false);
        }
        if (plan->series == HUMAN && plan->number == 4) {
            if (time < 140 && !(time % 20)) {
                position_squad(DC_TYPE_HUMAN_COMMANDER, time < 70 ? (ivec2_t){3, 32} : (ivec2_t){6, 29}, true, false);
            }
            if (!targets[2] && !(time % 60)) {
                position_squad(-1, time % 120 ? (ivec2_t){4, 30} : (ivec2_t){6, 34}, true, true);
            }
        }
        if (plan->series == HUMAN && plan->number == 8 && (time == 25 || time == 50 || time == 70)) {
            static const ivec2_t pickup[] = {{88, 30}, {51, 25}, {39, 20}, {59, 15}, {76, 5}, {88, 5}, {13, 66}};
            unsigned             index    = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && !unit->team && !unit->remove && unit->hp > 0 && (unit->type_id == MT_MEDI_CRAFT || unit->type_id == MT_SCOUT)) {
                    single_order(unit, pickup[index++ % (sizeof(pickup) / sizeof(*pickup))], true);
                }
            }
        }
        if (crash_site && time < 75 && !(time % 20)) {
            position_squad(DC_TYPE_HUMAN_COMMANDER, (ivec2_t){41, 48}, true, false);
        }
        if (plan->series == HUMAN && plan->number == 15 && time < plan->muster && !(time % 15)) {
            intercept(find_actor(0, MT_TOXX), base, true);
        }
        if (vato && time <= 185) {
            transmitter(time);
        }
        if (stores && !time) {
            position_squad(DC_TYPE_ORTU, (ivec2_t){8, 92}, true, false);
        }
        if ((plan->orders & INSPIRE) && !(time % 10)) {
            mobj_t *commander = find_actor(0, gray ? MT_GRAY_COMMANDER : MT_HUMAN_COMMANDER);
            if (commander && commander->ability_charge > DC_INSPIRATION_COST) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {commander->id}});
            }
        }
        /* cover the exposed starting well until the strike force is ready */
        if (plan->series == COUNCIL && plan->number == 7 && time < plan->muster && !(time % 100)) {
            ivec2_t rally = rank ? (ivec2_t){110, 20} : (ivec2_t){101, 17};
            position_squad(-1, rally, false, !rank);
        }
        if (time < plan->muster && !(time % 50)) {
            if (jungle && time >= 50) {
                position_squad(-1, (ivec2_t){41, 134}, false, true);
            } else if (crash_site && time >= 100) {
                position_squad(-1, (ivec2_t){53, 8}, false, true);
            }
        }
        if ((plan->orders & SIEGE) && time >= plan->muster && target) {
            for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
                mobj_t *unit = (mobj_t *)p;
                if (p->function == P_MobjThinker && !unit->team && !unit->remove && unit->hp > 0 && (unit->type_id == MT_ATRIL || unit->type_id == MT_THUNDERBOLT) && P_InAttackRange(unit, target)) {
                    G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK_GROUND, .position = target->core.position, .count = 1, .units = {unit->id}});
                }
            }
        }
        if (time >= plan->muster && !(time % 15) && retreat && !targets[1] && !targets[2]) {
            position_squad(-1, (ivec2_t){9, 23}, false, false);
        }
        // let the veteran commander lead smaller columns in the second assault
        enum { SECOND_ASSAULT = 1020 };
        bool reinforce = stores && rank && time >= SECOND_ASSAULT;
        int  wave      = reinforce ? 16 : plan->wave;
        int  interval  = reinforce ? 15 : plan->interval;
        if (reinforce && time == SECOND_ASSAULT) {
            advancing = true;
        }
        if (wave && time >= plan->muster) {
            if (fighters >= wave) {
                advancing = true;
            } else if (fighters < wave / 3) {
                advancing = false;
            }
        }
        if (plan->defense && time > 40 && (time < plan->muster || !advancing) && !(time % 15)) {
            ivec2_t rally = stores && rank ? (ivec2_t){base.x - 8, base.y - 1} : (ivec2_t){base.x + 2, base.y + 4};
            position_squad(-1, rally, false, false);
        }
        if (advancing && time >= plan->muster && target && !(time % interval)) {
            bool finish = plan->series == ALIEN && plan->number == 10 && time >= 1000 && !find_actor(1, MT_EXCOPOD);
            position_squad(plan->orders & AIR_STRIKE ? GROUND_SCREEN : -1, DC_OccupiedPosition(target), false, finish || reinforce || (plan->orders & BRING_COMMANDER));
        }
        int  aircraft = vato ? MT_VATO : gray ? MT_PORT : MT_TOXX;
        bool airborne = vato && find_actor(0, aircraft);
        if (target && (plan->orders & AIR_STRIKE) && time >= plan->muster) {
            for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
                mobj_t *unit = (mobj_t *)p;
                if (p->function != P_MobjThinker || unit->team || unit->remove || unit->hp <= 0 || !(unit->traits & MF_ATTACK) || !(unit->traits & MF_MOBILE)) {
                    continue;
                }
                if (unit->type_id == MT_ATRIL) {
                    if (!unit->special.bombard || !ivec2_equal(fixed2_cell(unit->special.ground), DC_OccupiedPosition(target))) {
                        G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK_GROUND, .position = target->core.position, .count = 1, .units = {unit->id}});
                    }
                } else if (unit->type_id == MT_ORTU) {
                    if (P_VisibleToPlayer(target) && P_CanTarget(unit, target)) {
                        if (unit->attack.target != target) {
                            G_RunTiccmd(0, &(ticcmd_t){.order = TC_MODE,   .target = 0,          .count = 1, .units = {unit->id}});
                            G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK, .target = target->id, .count = 1, .units = {unit->id}});
                        }
                    } else if (!P_HasMoveOrder(unit) || !(time % 30)) {
                        single_order(unit, DC_OccupiedPosition(target), true);
                    }
                }
            }
        }
        // focus on wounded defenders before advancing the next line
        if (target && (plan->orders & FOCUS)) {
            for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
                mobj_t *unit = (mobj_t *)p;
                if (p->function != P_MobjThinker || unit->team || unit->remove || unit->hp <= 0 || (unit->traits & (MF_MOBILE | MF_ATTACK)) != (MF_MOBILE | MF_ATTACK) || unit->type_id == MT_GRAY_COMMANDER || unit->type_id == MT_HUMAN_COMMANDER) {
                    continue;
                }
                if (!engage(unit, target, 50, true) && time >= plan->muster && !P_HasMoveOrder(unit) && !unit->attack.target) {
                    single_order(unit, DC_OccupiedPosition(target), false);
                }
            }
        }
        bool pursue = (plan->orders & INTERCEPT) && !(time % 10);
        int  radius = base.x && (!vato || time >= 150) ? plan->defense : 0;
        if (pursue) {
            defend_city(base, 0);
        }
        if (radius) {
            defend_city(base, radius);
        }
        if (target && (airborne || (plan->number == 15 && (gray || time >= plan->muster)))) {
            /* each fallen control center in COUN08 calls another landing
             * at (7,66). Intercept the landing before resuming the raid. */
            if (vato) {
                if (!(time % 15)) {
                    position_squad(-1, (ivec2_t){7, 66}, false, false);
                }
                int destroyed = 0;
                for (const char *team = plan->targets; *team; ++team) {
                    const mobj_t *site = targets[*team - '0'];
                    if (!site || (site->type_id != MT_EXCOPOD && site->type_id != MT_ALIEN_MINDHIVE)) {
                        ++destroyed;
                    }
                }
                if (destroyed > fallen) {
                    fallen      = destroyed;
                    defend_till = time + 70;
                }
            }
            uint32_t cur = target->id;
            for (int j = 0; j < 5; ++j) {
                mobj_t *fly  = find_actor(0, aircraft);
                mobj_t *site = P_MobjById(cur);
                if (fly && time + j < defend_till) {
                    ivec2_t delta = ivec2_sub(DC_OccupiedPosition(fly), base);
                    if (abs(delta.x) + abs(delta.y) > 14) {
                        single_order(fly, base, true);
                    } else if (!engage(fly, site, fly->type_id == MT_VATO ? 0 : 50, false)) {
                        single_order(fly, base, false);
                    }
                } else {
                    pilot(fly, site, time + j, rank);
                }
                tick(model, RTS_TICRATE);
            }
        } else {
            tick(model, 5 * RTS_TICRATE);
        }
    }
    if (G_LevelOutcome() != OUTCOME_VICTORY) {
        fprintf(stderr, "failed to complete %s after %d ticks, outcome %d\n", path, leveltime, G_LevelOutcome());
        abort();
    }
    printf("PASS: %s won by production and squad orders at tick %d\n", path, leveltime);
}

/* drive the same handoff as To Battle. Every battle starts from the
 * installed SCN and receives only the previous debrief's career. */
static void    play(RtsGameModel *model, int series, int n, const char *path)                                           {
    for (size_t i = 0; i < sizeof(offensives) / sizeof(*offensives); ++i) {
        const Offensive *plan = &offensives[i];
        if (plan->series == series && plan->number == n) {
            offensive(model, plan, path);
            return;
        }
    }
    if (series == HTRAIN || series == ATRAIN) {
        int race = series == ATRAIN ? DC_RACE_GRAY : DC_RACE_HUMAN;
        if (n == 1) {
            first_training(model, race);
        } else if (n == 2) {
            escort(model, race);
        } else {
            exercises(model, race, n);
        }
    } else if (series == COUNCIL && n == 4) {
        council_raid(model);
    } else if (series == HUMAN && n == 2) {
        petrovent(model);
    } else if (series == HUMAN && n == 11) {
        extraction(model);
    } else if (n == 1) {
        first_mission(model, series == ALIEN ? DC_RACE_GRAY : DC_RACE_HUMAN);
    } else {
        rescue(model, path);
    }
}

static int     campaign(RtsGameModel *model, const char *name, bool sequence)                                           {
    static const char *const names[] = {"HUMAN", "ALIEN", "HTRAIN", "ATRAIN", "AERO", "COUN"};
    for (int i = HUMAN; i <= COUNCIL; ++i) {
        if (sequence && strcmp(name, names[i])) {
            continue;
        }
        dc_career_t record = {0};
        for (int n = 1; n <= campaigns[i].count; ++n) {
            char path[80];
            snprintf(path, sizeof(path), campaigns[i].path, n);
            if (!sequence && strcmp(name, strrchr(path, '/') + 1)) {
                continue;
            }
            if (i >= AERO && !DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
                puts("SKIP: Council Wars installation absent");
                return EXIT_SUCCESS;
            }
            if (sequence) {
                DC_NextCareer(path, record);
            }
            play(model, i, n, path);
            assert(G_LevelOutcome() == OUTCOME_VICTORY);
            if (!sequence) {
                return EXIT_SUCCESS;
            }
            dc_career_t start = DC_Debrief(false, n - 1);
            dc_career_t next  = DC_Debrief(true, n - 1);
            assert(start.kills == record.kills && start.rank == record.rank && start.experience == record.experience && start.medals == record.medals);
            assert(next.rank >= start.rank && next.rank <= start.rank + 1 && next.kills >= start.kills && (next.medals & start.medals) == start.medals);
            printf("CAREER %s rank=%u experience=%u kills=%u medals=%u\n", path, next.rank, next.experience, next.kills, next.medals);
            fflush(stdout);
            record = next;
        }
        if (sequence) {
            return EXIT_SUCCESS;
        }
    }
    return EXIT_FAILURE;
}

int main(int argc, char **argv) {
    if (argc == 2 && (!strncmp(argv[1], "--play=", 7) || !strncmp(argv[1], "--series=", 9))) {
        bool          sequence = !strncmp(argv[1], "--series=", 9);
        RtsGameModel *model    = rts_game_model_create();
        assert(model);
        int result = campaign(model, argv[1] + (sequence ? 9 : 7), sequence);
        rts_game_model_destroy(model);
        return result;
    }
    bool          quick = argc == 2 && !strcmp(argv[1], "--quick");
    RtsGameModel *model = rts_game_model_create();
    assert(model && (argc == 1 || quick));
    objectives(model);
    openings(model);
    scripted_harvest(model);
    script_progress(model);
    raid_vision(model);
    trip_wire(model);
    wildlife(model);
    found_city(model);
    first_training(model, 0);
    first_training(model, 1);
    escort(model, 0);
    escort(model, 1);
    if (!quick) {
        for (int n = 3; n <= 7; ++n) {
            exercises(model, 0, n);
            exercises(model, 1, n);
        }
        first_mission(model, 0);
        first_mission(model, 1);
        rescue(model, NULL);
        council_raid(model);
        petrovent(model);
        extraction(model);
    }
    rts_game_model_destroy(model);
    return 0;
}
