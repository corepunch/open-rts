#include "dark-colony.h"
#include "engine.h"
#include "info.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* keep real orders separate from trigger tests that move a probe directly */
static mobj_t *find_actor(int team, int type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (th->function == P_MobjThinker && !actor->remove && actor->hp > 0 && actor->team == team && actor->type_id == type) {
            return actor;
        }
    }
    return NULL;
}

static void    load(RtsGameModel *model, const char *path) {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = path};
    assert(rts_game_model_load(model, &config));
    Mission *mission = level.mission;
    assert(mission && mission->script && !DC_ScriptErrors(mission->script));
    assert(DC_ScriptDecidesOutcome(mission->script));
}

static void    tick(RtsGameModel *model, int count) {
    for (int i = 0; i < count; ++i) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
    }
}

static void    openings(RtsGameModel *model, bool quick) {
    static const struct {
        const char *path;
        int         count;
    } series[] = {
        {"HUMAN/HUMAN%02d",  15},
        {"ALIEN/ALIEN%02d",  15},
        {"TEST/HTRAIN%d",     7},
        {"TEST/ATRAIN%d",     7},
        {"AEROGEN/AERO%02d",  8},
        {"COUNCIL/COUN%02d",  8}
    };
    int total = 0;
    for (unsigned i = 0; i < sizeof(series) / sizeof(*series); ++i) {
        for (int n = 1; n <= series[i].count; ++n) {
            char name[64], path[128];
            snprintf(name, sizeof(name), series[i].path, n);
            snprintf(path, sizeof(path), "SCENARIO/%s.MAP", name);
            if (i == 4 && n == 1 && !DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
                printf("SKIP: Council Wars installation absent\n");
                return;
            }
            load(model, path);
            tick(model, quick ? 6 : 2 * RTS_TICRATE);
            if (G_LevelOutcome() != OUTCOME_NONE) {
                fprintf(stderr, "unexpected opening outcome on %s\n", path);
                abort();
            }
            ++total;
        }
    }
    printf("PASS: %d campaign openings, all expressions and command names recognized\n", total);
}

static void    first_training(RtsGameModel *model, int race) {
    const char *map = race ? "SCENARIO/TEST/ATRAIN1.MAP" : "SCENARIO/TEST/HTRAIN1.MAP";
    load(model, map);
    tick(model, 1);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = race ? 46 : 87});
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

static void    move_force(int type, int x, int y, bool passive) {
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

static void    first_mission(RtsGameModel *model, int race) {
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

static void    escort(RtsGameModel *model, int race) {
    const char *map = race ? "SCENARIO/TEST/ATRAIN2.MAP" : "SCENARIO/TEST/HTRAIN2.MAP";
    load(model, map);
    tick(model, 1);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = race ? 41 : 80});
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    tick(model, 8 * RTS_TICRATE);
    for (int i = 0; i < 3; ++i) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = race ? 48 : 89});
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

static void    buy(RtsGameModel *model, int product, int count) {
    for (int i = 0; i < count; ++i) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = product});
    }
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    tick(model, 12 * RTS_TICRATE);
}

static void    exercises(RtsGameModel *model, int race, int number) {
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
            move_force(race ? MT_XENOWORT : MT_TURRET_CARRIER, 56, 20, true);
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
        buy(model, race ? 42 : 81, 1);
        buy(model, race ? 71 : 90, 8);
        tick(model, 15 * RTS_TICRATE);
        int type = race ? MT_SLOM : MT_SENTINEL;
        for (int wave = 0; wave < 2; ++wave) {
            int idx = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function != P_MobjThinker || unit->remove || unit->type_id != type || unit->owner) {
                    continue;
                }
                const ivec2_t ring[] = {{20, 19}, {19, 20}, {21, 18}, {27, 21}, {28, 18}, {22, 16}, {24, 14}, {21, 15}};
                ivec2_t screen = ring[idx % 8];
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_ORDER, .count = 1, .units = {unit->id}, .position = fixed3_from_fixed2(fixed2_cell_center(screen), 0)});
                ++idx;
            }
            tick(model, 35 * RTS_TICRATE);
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function == P_MobjThinker && !unit->remove && unit->type_id == type && !unit->owner) {
                    G_RunTiccmd(0, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {unit->id}});
                }
            }
        }
        tick(model, 150 * RTS_TICRATE);
    } else if (number == 4) {
        buy(model, race ? 43 : 82, 1);
        buy(model, race ? 50 : 91, 1);
        const ivec2_t corridor[] = {{26, 34}, {38, 34}, {38, 25}, {27, 25}, {27, 17}, {39, 17}, {39, 8}, {34, 5}};
        for (unsigned i = 0; i < sizeof(corridor) / sizeof(*corridor) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_SY_DEMON : MT_REAPER, corridor[i].x, corridor[i].y, true);
            tick(model, 16 * RTS_TICRATE);
        }
    } else if (number == 5) {
        buy(model, race ? 98 : 86, 1);
        buy(model, race ? 51 : 93, 1);
        const ivec2_t attack[] = {{18, 37}, {20, 36}, {18, 31}, {19, 34}, {18, 37}, {19, 34}};
        for (unsigned i = 0; i < sizeof(attack) / sizeof(*attack) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_ATRIL : MT_THUNDERBOLT, attack[i].x, attack[i].y, false);
            tick(model, 10 * RTS_TICRATE);
            move_force(race ? MT_GREY : MT_TROOPER, race && i == 1 ? 18 : 10, race && i == 1 ? 34 : 43, false);
            move_force(race ? MT_ORTU : MT_SCOUT, 29, 35, true);
            tick(model, 20 * RTS_TICRATE);
        }
    } else if (number == 6) {
        buy(model, race ? 97 : 85, 1);
        buy(model, race ? 49 : 92, 1);
        const ivec2_t flight[] = {{28, 7}, {4, 26}, {50, 50}};
        for (unsigned i = 0; i < sizeof(flight) / sizeof(*flight) && !G_LevelOutcome(); ++i) {
            move_force(race ? MT_ORTU : MT_SCOUT, flight[i].x, flight[i].y, true);
            tick(model, 30 * RTS_TICRATE);
        }
    } else if (number == 7) {
        buy(model, race ? 44 : 83, 1);
        buy(model, race ? 134 : 135, 2);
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

static void    rescue(RtsGameModel *model) {
    static const struct {
        const char *path;
        int         type;
        int         count;
        ivec2_t     route[6];
    } missions[] = {
        {"HUMAN/HUMAN06", MT_HUMAN_COMMANDER, 1, {{84, 38}}},
        {"HUMAN/HUMAN14", 0,                  1, {{111, 16}}},
        {"ALIEN/ALIEN14", 0,                  1, {{76, 20}}},
        {"ALIEN/ALIEN05", MT_GRAY_COMMANDER,  2, {{80, 50}, {81, 49}}},
        {"ALIEN/ALIEN09", MT_GRAY_COMMANDER,  4, {{110, 13}, {117, 23}, {110, 13}, {117, 23}}},
        {"ALIEN/ALIEN02", 0,                  6, {{26, 22}, {24, 18}, {32, 15}, {88, 55}, {93, 53}, {89, 51}}}
    };
    for (unsigned i = 0; i < sizeof(missions) / sizeof(*missions); ++i) {
        char path[80];
        snprintf(path, sizeof(path), "SCENARIO/%s.MAP", missions[i].path);
        load(model, path);
        const bool dishes = i == 5;
        tick(model, (dishes ? 23 : 12) * RTS_TICRATE);
        if (dishes) {
            mobj_t *worker = find_actor(0, MT_SLUG);
            if (worker) {
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {worker->id}, .position = fixed3_from_fixed2(level.resource_vents[0].attachment, 0)});
            }
        }
        for (int j = 0; j < missions[i].count && !G_LevelOutcome(); ++j) {
            ivec2_t target = missions[i].route[j];
            static const int waves[] = {3, 2, 4};
            int attempts = dishes && j < 3 ? waves[j] : 5;
            for (int k = 0; k < attempts && !G_LevelOutcome(); ++k) {
                if (dishes) {
                    ticcmd_t cmd = {.order = TC_ORDER, .position = fixed3_from_fixed2(fixed2_cell_center(target), 0)};
                    for (thinker_t *th = thinkercap.next; th != &thinkercap && cmd.count < MAXCOMMANDUNITS; th = th->next) {
                        mobj_t *unit = (mobj_t *)th;
                        if (!unit->owner && (unit->traits & MF_ATTACK) && (unit->traits & MF_MOBILE)) {
                            cmd.units[cmd.count++] = unit->id;
                        }
                    }
                    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                        mobj_t *unit = (mobj_t *)th;
                        if (!unit->remove && unit->hp > 0 && unit->type_id == MT_COMMS_DISH && P_VisibleToPlayer(unit)) {
                            cmd.order  = TC_ATTACK;
                            cmd.target = unit->id;
                            break;
                        }
                    }
                    G_RunTiccmd(0, &cmd);
                    buy(model, 48, 3);
                    tick(model, 10 * RTS_TICRATE);
                } else {
                    move_force(missions[i].type, target.x, target.y, true);
                    tick(model, 22 * RTS_TICRATE);
                }
            }
        }
        assert(G_LevelOutcome() == OUTCOME_VICTORY);
        printf("PASS: %s won by field orders at tick %d\n", path, leveltime);
    }
}

/* HUMAN02 block 17 activates team two after the daylight transition.
 * Protect the eastern vent before clearing its original patrol. */
static void    petrovent(RtsGameModel *model) {
    const char *map = "SCENARIO/HUMAN/HUMAN02.MAP";
    load(model, map);
    for (int seconds = 0; seconds < 1240 && !G_LevelOutcome(); seconds += 10) {
        if (seconds == 30 || (seconds >= 300 && seconds % 40 == 0)) {
            mobj_t *worker = find_actor(0, MT_EXPLOITER);
            assert(worker);
            ivec2_t vent = seconds < 600 ? (ivec2_t){69, 48} : seconds < 940 ? (ivec2_t){88, 72} : (ivec2_t){11, 68};
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_HARVEST, .count = 1, .units = {worker->id}, .position = fixed3_from_fixed2(fixed2_cell_center(vent), 0)});
        }
        int soldiers = 0;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function == P_MobjThinker && !unit->owner && unit->type_id == MT_TROOPER && !unit->remove && unit->hp > 0) {
                ++soldiers;
            }
        }
        if (soldiers < 40 && level.player_resources[0][0] >= 350) {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = 89});
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
        }
        if (seconds >= 30 && seconds % 20 == 0) {
            if ((seconds >= 400 && seconds < 560) || seconds >= 1040) {
                move_force(0, 53, 27, false);
            } else {
                move_force(MT_TROOPER, seconds >= 240 && seconds < 400 ? 68 : 54, 51, false);
            }
        }
        tick(model, 10 * RTS_TICRATE);
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY);
    printf("PASS: %s won by vent defense at tick %d\n", map, leveltime);
}

/* HUMAN11 switches between two extraction triggers depending on the
 * order of the seven rescues and arrival at the rendezvous point. */
static void    extraction(RtsGameModel *model) {
    const char *map = "SCENARIO/HUMAN/HUMAN11.MAP";
    load(model, map);
    static const ivec2_t route[] = {
        {140, 120}, {125, 131}, {115, 130}, {109, 128}, {98, 131},
        {115, 130}, {126, 130}, {120, 130}, { 10, 132}, { 9, 132}
    };
    for (unsigned i = 0; i < sizeof(route) / sizeof(*route) && !G_LevelOutcome(); ++i) {
        for (int attempt = 0; attempt < 2 && !G_LevelOutcome(); ++attempt) {
            move_force(0, route[i].x, route[i].y, i == 0 || i >= 8);
            tick(model, 24 * RTS_TICRATE);
        }
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY && G_SideStats(1)->losses == 7);
    printf("PASS: %s won by extraction orders at tick %d\n", map, leveltime);
}

/* COUN04 starts with three Gorrem and one commander. Issue separate
 * orders into the same turning lane so a neighbour cannot hide a stuck unit. */
static void    council_raid(RtsGameModel *model) {
    const char *map = "SCENARIO/COUNCIL/COUN04.MAP";
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/COUNCIL/COUN04.MAP")) {
        return;
    }
    load(model, map);
    static const ivec2_t approach[] = {
        { 27, 51}, { 35, 55}, { 48, 54}, { 58, 58}, { 67, 53}, { 78, 54}, { 76, 66}, { 78, 74},
        { 81, 85}, { 74, 92}, { 67, 99}, { 60,106}, { 49,109}, { 39,105}, { 31,111}, { 24,118},
        { 30,126}, { 42,128}, { 56,128}, { 68,126}, { 73,117}, { 82,112}, { 94,110}, {104,106},
        {112,112}, {125,113}, {137,111}, {137, 99}, {137, 85}, {131, 77}, {131, 63}, {133, 51}
    };
    static const ivec2_t targets[] = {
        {137, 41}, {129, 35}, {115, 35}, {102, 30}, {123, 31}, {119, 31}, {115, 31}, {110, 31}, {103, 31}
    };
    for (int attack = 0; attack < 2; ++attack) {
        const ivec2_t *orders = attack ? targets : approach;
        unsigned       length = attack ? sizeof(targets) / sizeof(*targets) : sizeof(approach) / sizeof(*approach);
        for (unsigned i = 0; i < length && G_LevelOutcome() == OUTCOME_NONE; ++i) {
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *unit = (mobj_t *)th;
                if (th->function != P_MobjThinker || unit->remove || unit->owner || unit->type_id != MT_GORREM || unit->hp <= 0) {
                    continue;
                }
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_MODE, .target = !attack, .count = 1, .units = {unit->id}});
                G_RunTiccmd(0, &(ticcmd_t){.order = TC_ORDER, .position = fixed3_from_fixed2(fixed2_cell_center(orders[i]), 0), .count = 1, .units = {unit->id}});
            }
            tick(model, (attack ? 40 : 7) * RTS_TICRATE);
            if (!attack && i == 4) {
                int passed = 0;
                for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                    mobj_t *unit = (mobj_t *)th;
                    if (th->function == P_MobjThinker && unit->type_id == MT_GORREM && !unit->owner && DC_OccupiedPosition(unit).x > 35) {
                        ++passed;
                    }
                }
                assert(passed == 3);
            }
        }
    }
    assert(G_LevelOutcome() == OUTCOME_VICTORY && find_actor(0, MT_GRAY_COMMANDER));
    printf("PASS: %s won by raid orders at tick %d\n", map, leveltime);
}

/* focused end conditions use injected casualties. These checks are
 * intentionally separate from the runs that play using orders alone. */
static void    council_objectives(RtsGameModel *model) {
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        return;
    }
    static const char *const teams[][8] = {
        {"234", "234", "23", "25", "23", "217", "234", "364"},
        {"17",  "1",   "12", "",   "25", "124", "457", "12347"}
    };
    for (int race = 0; race < 2; ++race) {
        for (int n = 0; n < 8; ++n) {
            char path[80];
            snprintf(path, sizeof(path), race ? "SCENARIO/COUNCIL/COUN%02d.MAP" : "SCENARIO/AEROGEN/AERO%02d.MAP", n + 1);
            load(model, path);
            tick(model, 2 * RTS_TICRATE);
            Mission   *mission = level.mission;
            mobjlist_t units   = P_ListMobjs();
            for (const char *team = teams[race][n]; *team; ++team) {
                for (int i = 0; i < units.count; ++i) {
                    mobj_t *unit = units.items[i];
                    if (unit->team == *team - '0' && unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE) {
                        P_DamageMobj(unit, NULL, unit->hp);
                    }
                }
                DC_UpdateScript(mission->script, &level, units.items, &units.count, NULL, RTS_TICK_MS);
            }
            if (!race && n == 1) {
                assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
                DC_UpdateScript(mission->script, &level, units.items, &units.count, NULL, 1200 * 16 * WORLD_CLOCK_MS);
            }
            if (race && (n == 2 || n == 3)) {
                int remaining = n == 2 ? 16 : 18;
                for (int i = 0; i < units.count; ++i) {
                    mobj_t *unit = units.items[i];
                    if (unit->team != (n == 2 ? 7 : 6) || unit->native_type_id != (n == 2 ? 109 : 113)) {
                        continue;
                    }
                    assert(DC_ScriptState(mission->script) == MISSION_ACTIVE);
                    P_DamageMobj(unit, NULL, unit->hp);
                    --remaining;
                    DC_UpdateScript(mission->script, &level, units.items, &units.count, NULL, RTS_TICK_MS);
                }
                assert(remaining == 0);
            }
            DC_UpdateScript(mission->script, &level, units.items, &units.count, NULL, RTS_TICK_MS);
            if (DC_ScriptState(mission->script) != MISSION_WON) {
                fprintf(stderr, "objective check failed for %s\n", path);
                abort();
            }
            P_FreeMobjList(&units);
        }
    }
    puts("PASS: 16 Council Wars outcome rules with injected casualties");
}

static void    trip_wire(RtsGameModel *model) {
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

static void    script_progress(RtsGameModel *model) {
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

int main(int argc, char **argv) {
    bool          quick = argc == 2 && !strcmp(argv[1], "--quick");
    RtsGameModel *model = rts_game_model_create();
    assert(model && (argc == 1 || quick));
    council_objectives(model);
    openings(model, quick);
    script_progress(model);
    trip_wire(model);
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
        rescue(model);
        council_raid(model);
        petrovent(model);
        extraction(model);
    }
    rts_game_model_destroy(model);
    return 0;
}
