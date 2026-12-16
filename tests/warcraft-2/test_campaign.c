#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

static int  number;
static bool orc;
static bool soak;

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II mission %d%c, line %d", number, orc ? 'o' : 'h', __LINE__), #c)

/* play the opening through issued orders and the normal economy */
static int     tutorial(const char *root, const char *path) {
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = root, .map_path = path};
    CHECK(model && rts_game_model_load(model, &config));
    mobj_t *worker = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (unit->owner == consoleplayer && unit->type_id == MT_PEASANT + orc) {
            worker = unit;
        }
    }
    CHECK(worker);
    const int *stock = level.player_resources[consoleplayer];
    int        farm  = MT_FARM + orc;
    int        army  = MT_HUMAN_BARRACKS + orc;
    for (int r = 0; r < 2; ++r) {
        int             price = 3 * mobjinfo[farm].w2.costs.resources[r] + mobjinfo[army].w2.costs.resources[r];
        resourcevent_t *vent  = NULL;
        int64_t         best  = INT64_MAX;
        for (int i = 0; i < level.resource_vent_count; ++i) {
            resourcevent_t *candidate = &level.resource_vents[i];
            if (candidate->resource_type != r || !P_VentOpenTo(&level, candidate, worker)) {
                continue;
            }
            int64_t distance = fixed2_distance_squared64(fixed3_xy(worker->core.position), fixed2_cell_center(candidate->cell));
            if (distance < best) {
                best = distance;
                vent = candidate;
            }
        }
        CHECK(vent);
        P_MobjSetSelected(worker, true);
        CHECK(G_SelectedTiccmd(TC_HARVEST, &worker, 1, fixed2_cell_center(vent->cell), 0));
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
    for (int i = 0; i < RTS_TICRATE && !level.outcome; ++i) {
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    }
    CHECK(level.outcome == OUTCOME_VICTORY);
    printf("PASS: %s mission 1 won through harvesting and building in %d ticks\n", orc ? "Orc" : "Human", leveltime);
    M_ClearMenus();
    rts_game_model_destroy(model);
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
    rts_game_model_destroy(model);
    return 0;
}

/* exercise the PUD slots, contact transfers and objective predicates.
 * fast-forward only the world conditions, never the level outcome */
static int     scenario(const char *root) {
    char path[1200];
    CHECK(w2_extract_campaign_level(root, number, orc, path, sizeof(path)));
    W2_SetCampaign(number, orc);
    if (number == 1) {
        RTS_RUN(tutorial(root, path));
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
    G_LevelObjectives(list.items, list.count);
    CHECK(!level.outcome);
    for (int i = 0; i < list.count; ++i) {
        mobj_t *unit = list.items[i];
        if (unit->owner == consoleplayer && (unit->traits & MF_MOBILE)) {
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
        mission->progress.countdown = 0;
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
        mission->progress.countdown = 0;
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
