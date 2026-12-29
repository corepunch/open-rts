#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "dc_local.h"
#include "gamestat.h"
#include <assert.h>
#include <stdio.h>

// ENGEXP types 7 and 15 have movement and stop orders. A click in
// either direction leaves both units active when the carrier departs.
static void carry_all(RtsGameModel *model)      {
    for (int race = 0; race < DC_RACE_COUNT; ++race) {
        RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/HUMAN/HUMAN01.MAP"};
        assert(rts_game_model_load(model, &config));
        fixed3_t start   = fixed3_from_fixed2(FIXED2_LIT(22.5, 3.5), 0);
        fixed3_t origin  = fixed3_from_fixed2(FIXED2_LIT(24.5, 3.5), 0);
        fixed3_t away    = fixed3_from_fixed2(FIXED2_LIT(26.5, 3.5), 0);
        mobj_t  *carrier = P_SpawnMobj(origin, DC_ScenarioActor(DC_TYPE_CARRY_ALL, race));
        mobj_t  *trooper = P_SpawnMobj(start,  DC_ScenarioActor(DC_TYPE_TROOPER, race));
        assert(carrier && trooper);
        assert((carrier->traits & (MF_MOBILE | MF_SELECTABLE | MF_FLY | MF_ATTACK)) == (MF_MOBILE | MF_SELECTABLE));
        assert(!P_IsTransport(carrier) && !P_BoardOrder(trooper, carrier) && !P_BoardOrder(carrier, trooper));
        assert(!P_UnloadOrder(carrier, fixed3_xy(away)));
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_ORDER, .count = 1, .units = {trooper->id}, .position = origin});
        for (int i = 0; i < 90; ++i) {
            assert(rts_game_model_tick(model, RTS_TICK_MS));
        }
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_ORDER, .count = 1, .units = {carrier->id}, .position = trooper->core.position});
        for (int i = 0; i < 90; ++i) {
            assert(rts_game_model_tick(model, RTS_TICK_MS));
        }
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_ORDER, .count = 1, .units = {carrier->id}, .position = away});
        for (int i = 0; i < 180; ++i) {
            assert(rts_game_model_tick(model, RTS_TICK_MS));
        }
        assert(!P_PassengerCount(carrier) && !P_MobjIsHidden(trooper) && !trooper->transport.boarded);
        assert(ivec2_equal(DC_OccupiedPosition(carrier), fixed2_cell(fixed3_xy(away))));
        assert(!ivec2_equal(DC_OccupiedPosition(carrier), DC_OccupiedPosition(trooper)));
    }
}

// ENGEXP do_capturable at daylight 2252 awards all three credits.
// The spent slots stay out of collision and cannot pay out a second time.
static void capture_stores(RtsGameModel *model) {
    const char *map = "SCENARIO/AEROGEN/AERO01.MAP";
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        return;
    }
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = map};
    assert(rts_game_model_load(model, &config));
    for (int i = 0; i < DC_COMMANDER_RANKS; ++i) {
        assert(DC_CommanderType(0, DC_TYPE_HUMAN_COMMANDER + i) == DC_TYPE_HUMAN_COMMANDER);
        assert(DC_CommanderType(2, DC_TYPE_GRAY_COMMANDER  + i) == DC_TYPE_GRAY_COMMANDER);
    }
    const int types[] = {DC_TYPE_FUEL_500, DC_TYPE_ENERGY_5000, DC_TYPE_ENERGY_10000};
    uint32_t  ids[3];
    for (int i = 0; i < 3; ++i) {
        mobj_t *store = DC_SpawnReinforcement(0, 11 + i * 2, 12, types[i]);
        assert(store && DC_SpawnReinforcement(0, 11 + i * 2, 10, DC_TYPE_CARRY_ALL));
        store->capturable = DC_CAPTURE_CREDIT;
        ids[i]            = store->id;
    }
    for (int tick = 0; tick < 302; ++tick) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
        int turn = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        assert(level.player_resources[0][0] == (turn < 2 ? 0 : 15500));
        for (int i = 0; i < 3; ++i) {
            const mobj_t *store = P_MobjById(ids[i]);
            if (turn < 2 + DC_ROT_TURNS) {
                assert(store && !store->remove);
                if (turn >= 2) {
                    assert(store->capturable == DC_CAPTURE_SPENT && (store->traits & MF_NOBLOCKMAP));
                }
            } else {
                assert(!store || store->remove);
            }
        }
    }
}

static void scenario_types(RtsGameModel *model) {
    for (int type = 0; type < GAMESTAT_UNIT_COUNT; ++type) {
        for (int race = 0; race < DC_RACE_COUNT; ++race) {
            assert((DC_ScenarioActor(type, race) == MT_NULL) == (type == DC_TYPE_PETRA7_VENT));
        }
    }
    assert(!DC_ScenarioActor(-1, DC_RACE_HUMAN));
    assert(!DC_ScenarioActor(DC_TYPE_VATO, DC_RACE_HUMAN));
    assert(!DC_ScenarioActor(DC_TYPE_FIELD, DC_RACE_HUMAN));
    assert(DC_ScenarioActor(DC_TYPE_CARRY_ALL, DC_RACE_GRAY) == MT_GRAY_CARRY_ALL);
    assert(DC_ScenarioActor(DC_TYPE_GRAY_CARRY_ALL, DC_RACE_HUMAN) == MT_CARRY_ALL);
    const int extra[] = {
        DC_TYPE_CARRY_ALL, DC_TYPE_HUMAN_ESCORT, DC_TYPE_RESEARCH_POD_2, DC_TYPE_DEFENSE_NODE_2, DC_TYPE_DEFENSE_NODE_3,
        DC_TYPE_LIGHT_1, DC_TYPE_LIGHT_2, DC_TYPE_LIGHT_3, DC_TYPE_LIGHT_4, DC_TYPE_LIGHT_5, DC_TYPE_LIGHT_6,
        DC_TYPE_LIGHT_7, DC_TYPE_LIGHT_8, DC_TYPE_LIGHT_9, DC_TYPE_LIGHT_10, DC_TYPE_LIGHT_11, DC_TYPE_LIGHT_12,
        DC_TYPE_PCFORMAT, DC_TYPE_FUEL_500, DC_TYPE_ENERGY_5000, DC_TYPE_ENERGY_10000, DC_TYPE_SAUCER,
    };
    mobj_t *objects[sizeof(extra) / sizeof(*extra)];
    for (size_t i = 0; i < sizeof(extra) / sizeof(*extra); ++i) {
        int     id   = extra[i];
        mobj_t *unit = DC_SpawnReinforcement(0, 20, 20, id);
        assert(unit && unit->native_type_id == id);
        assert(unit->hp == dc_gamestat_units[id].values[GAMESTAT_UNIT_HEALTH]);
        assert(unit->speed == DC_SPEED(dc_gamestat_units[id].values[GAMESTAT_UNIT_SPEED]));
        assert(!!(unit->traits & MF_ATTACK) == (id == DC_TYPE_DEFENSE_NODE_2));
        objects[i] = unit;
    }
    spritecache_t *cache = calloc(1, sizeof(*cache));
    assert(cache && R_InitSprites("data/DCOLONY", &level, objects, sizeof(extra) / sizeof(*extra), cache));
    for (size_t i = 0; i < sizeof(extra) / sizeof(*extra); ++i) {
        const state_t       *state = &states[objects[i]->core.state_id];
        const spritesheet_t *sheet = R_StateSprite(cache, gameinfo, state->sprite, NULL);
        assert(sheet && state->frame + P_StateFrames(state) <= sheet->spritedef.numframes);
    }
    R_FreeSpriteCache(cache);
    free(cache);
    if (DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/AEROGEN/AERO01.MAP"};
        assert(rts_game_model_load(model, &config));
        for (int type = GAMESTAT_UNIT_COUNT; type < DC_TYPE_COUNCIL_COUNT; ++type) {
            assert(DC_ScenarioActor(type, DC_RACE_HUMAN));
        }
        assert(!DC_ScenarioActor(DC_TYPE_COUNCIL_COUNT, DC_RACE_HUMAN));
        assert(DC_TurnSpeed(DC_TYPE_VATO) == 25 && DC_TurnSpeed(DC_TYPE_SCID) == 10);
    }
}

static void recovery(RtsGameModel *model)       {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/MPLAYER/J2PLAY07.MAP"};
    dc_skirmish_t      setup  = {.quantity = 4, .flow = 4};
    for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
        setup.players[i] = (dc_skirmish_player_t){.type = i < 2 ? DC_PLAYER_HUMAN : DC_PLAYER_NONE, .race = i & 1, .color = i, .team = i};
    }
    DC_RequestSkirmish(config.map_path, &setup);
    assert(rts_game_model_load(model, &config));
    uint32_t ids[2] = {0};
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (unit->type_id == MT_HUMAN_COMMANDER || unit->type_id == MT_GRAY_COMMANDER) {
            assert(unit->owner < 2);
            ids[unit->owner] = unit->id;
            P_DamageMobj(unit, NULL, unit->hp);
        }
    }
    assert(ids[0] && ids[1]);
    unsigned ships = 0;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *ship = (mobj_t *)p;
        if (ship->type_id == MT_DROPSHIP && ship->drop.payload[0].type == DC_PICKUP) {
            assert(ship->owner < 2 && ship->drop.payload[0].count == (int)ids[ship->owner]);
            ships |= 1u << ship->owner;
        }
    }
    assert(ships == 3);
    for (int i = 0; i < 2 * DC_ROT_TURNS; ++i) {
        P_Ticker();
    }
    G_CheckElimination(ELIMINATE_ALL);
    assert(!G_LevelOutcome());
    bool tower = false;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        assert(unit->id != ids[0] && unit->id != ids[1]);
        if (unit->owner == 1 && unit->type_id == MT_CITY_TOWER) {
            tower = true;
            assert(!G_UnitHoldsSide(unit));
        } else if (unit->owner == 1 && G_UnitHoldsSide(unit)) {
            P_RemoveMobj(unit);
        }
    }
    assert(tower);
    G_CheckElimination(ELIMINATE_ALL);
    assert(G_LevelOutcome() == OUTCOME_VICTORY);
}

static void economy(RtsGameModel *model)        {
    const char        *map    = "SCENARIO/MPLAYER/D2PLAY01.MAP";
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = map};
    dc_skirmish_t      setup  = {.quantity = 8, .flow = 4, .storage = 1, .artifacts = 2, .erupting = 1, .renewable = 1};
    for (int i = 0; i < 8; ++i) {
        setup.players[i] = (dc_skirmish_player_t){.type = i < 2 ? DC_PLAYER_HUMAN : DC_PLAYER_NONE, .race = i & 1, .color = i, .team = i};
    }
    DC_RequestSkirmish(map, &setup);
    assert(rts_game_model_load(model, &config));
    int             caches = 0;
    mobj_t         *site   = NULL;
    resourcevent_t *vent   = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        caches += unit->capturable == 2;
        if (unit->type_id == MT_RESEARCH_SITE) {
            site = unit;
        }
    }
    for (int i = 0; i < level.resource_vent_count; ++i) {
        if (ivec2_equal(level.resource_vents[i].cell, (ivec2_t){81, 77})) {
            vent = &level.resource_vents[i];
        }
    }
    assert(caches == 2 && site && vent);
    assert(vent->rate == 15 && vent->amount == 30000);
    vent->amount = 0;
    vent->active = false;
    Mission *mission = level.mission;
    int      count   = 0;
    DC_UpdateScript(mission->script, &level, NULL, &count, NULL, DC_TRIGGER_PERIOD * WORLD_CLOCK_MS);
    assert(site->special.artifact_count == 5 && site->special.artifacts[0] == 63);
    DC_UpdateScript(mission->script, &level, NULL, &count, NULL, 300 * 16 * WORLD_CLOCK_MS);
    assert(vent->active && vent->amount == 30000 && vent->rate == 15);
    mobj_t *excavator = P_SpawnMobj(site->core.position, MT_EXPLOITER);
    assert(excavator);
    DC_TickSupport(1);
    assert(site->special.research_ticks == 0);
    assert(P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(64, 76), 0), MT_RSCHPOD));
    for (int t = 0; t < 449; ++t) {
        DC_TickSupport(t + 2);
    }
    assert(site->special.artifact_count == 5 && site->special.research_ticks == 449);
    assert(excavator->anim.sequence == DC_ANIM_FUNK && excavator->anim.mode == DC_ANIM_LOOP);
    DC_TickSupport(451);
    assert(site->special.artifact_count == 4 && site->special.artifacts[0] == 64);
    assert(((mobj_t *)thinkercap.prev)->type_id == MT_LENS);
    ivec2_t origin = DC_OccupiedPosition(site);
    assert(DC_Occupant(origin, true, false)->type_id == MT_LENS);
    for (int tick = 0; tick < 5 * DC_RESEARCH_TICKS; ++tick) {
        DC_TickSupport(452 + tick);
    }
    assert(site->remove && site->special.artifact_count == 0);
    assert(excavator->anim.sequence == DC_ANIM_STAND);
    // Both GLOT strips stay attached to the patient for their authored 35 turns.
    for (int i = 0; i < 2; ++i) {
        int sprite, frame;
        int pose = excavator->core.frame;
        fixed3_t origin = excavator->core.position;
        int healer = i ? DC_TYPE_ZISP : DC_TYPE_MEDI_CRAFT;
        int start = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        DC_HealEffect(excavator, healer);
        for (int turn = 0; turn < 35; ++turn) {
            leveltime = ((start + turn) * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000;
            excavator->core.position.x += FIXED_ONE / 8;
            assert(DC_OverlayFrame(excavator, &sprite, &frame) == DC_OVERLAY_FRONT);
            assert(sprite == SPR_GLOT && frame == 18 * i + (turn + 1) / 2);
            DC_HealEffect(excavator, healer);
            assert(excavator->heal_turn == (unsigned)start && excavator->core.frame == pose);
        }
        leveltime = ((start + 35) * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000;
        assert(DC_OverlayFrame(excavator, &sprite, &frame) == DC_OVERLAY_NONE);
        excavator->core.position = origin;
    }
    for (int i = 0; i < 4; ++i) {
        ivec2_t cell = ivec2_add(origin, (ivec2_t){i / 3 - 1, i % 3 - 1});
        mobj_t *item = DC_Occupant(cell, true, false);
        assert(item && item->native_type_id == DC_TYPE_MAKTOR + i);
    }

    mobj_t *carrier = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(67, 68), 0), MT_TURRET_CARRIER);
    assert(carrier && !P_Deploy(carrier));
    carrier->core.position = fixed3_from_fixed2(FIXED2_LIT(67, 67), 0);
    assert(P_Deploy(carrier));
    assert(!DC_TroopLimitReached(0));
    assert(actor_type_by_id(MT_EXPLOITER)->speed == DC_SPEED(40));
    assert(actor_type_by_id(MT_SLUG)->speed == DC_SPEED(40));
    assert(actor_type_by_id(MT_TROOPER)->speed == DC_SPEED(25));
    mobj_t *last = NULL;
    for (int i = 0; i < DC_MAX_TROOPS && !DC_TroopLimitReached(0); ++i) {
        last = P_SpawnMobj(fixed3_zero(), MT_TROOPER);
        assert(last);
    }
    assert(last && DC_TroopLimitReached(0));
    P_RemoveMobj(last);
    assert(P_SpawnMobj(fixed3_zero(), MT_ROCKET_SMOKE));
    assert(!DC_TroopLimitReached(0));
    int funds = level.player_resources[0][0];
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = DC_UI_EXPLOITER});
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    G_ProductionTicker(5000);
    assert(level.player_resources[0][0] == funds - 1500);
    level.player_resources[0][0] = funds;
    assert(DC_TroopLimitReached(0) && !DC_TroopLimitReached(1));
    int balance = level.player_resources[0][0];
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = DC_UI_EXPLOITER});
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
    assert(level.player_resources[0][0] == balance - 1500);
    G_ProductionTicker(5000);
    // EXP checks the limit only after the previous worker clears the gate.
    assert(level.player_resources[0][0] == balance - 1500);
    mobj_t *worker = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (unit->type_id == MT_EXPLOITER && !unit->owner && unit->special.push) {
            worker = unit;
        }
    }
    assert(worker && !P_HasMoveOrder(worker));
    for (int i = 0; i < 2 && !P_HasMoveOrder(worker); ++i) {
        P_Ticker();
    }
    assert(P_HasMoveOrder(worker));
    worker->core.position = fixed3_from_fixed2(worker->movement.goal, 0);
    P_ClearMove(worker);
    G_ProductionTicker(5000);
    assert(level.player_resources[0][0] == balance);
}

static void mixed_queue(RtsGameModel *model) {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/MPLAYER/D2PLAY01.MAP"};
    assert(rts_game_model_load(model, &config));
    /* D2PLAY01 already fields a Reaper. Count purchases above the starting army. */
    int reapers = G_CountPlannedActors(0, MT_REAPER);
    int carriers = G_CountPlannedActors(0, MT_TURRET_CARRIER);
    level.player_resources[0][0] = 20000;
    const int orders[] = {DC_UI_BARRACKS, DC_UI_SCIPOD, DC_UI_ROBOFTR, DC_UI_REAPER, DC_UI_REAPER, DC_UI_ROBOFTR2, DC_UI_REAPER, DC_UI_FIRESTORM, DC_UI_REAPER};
    for (int i = 0; i < 9; ++i) {
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_PURCHASE, .product = orders[i]});
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_SUBMIT});
        if (i < 3 || i == 5) {
            for (int tic = 0; tic < 320; ++tic) {
                assert(rts_game_model_tick(model, RTS_TICK_MS));
            }
        }
        if (i == 5) {
            assert(G_CountPlannedActors(0, MT_REAPER) == reapers + 2);
        }
    }
    const mobj_t *factory = G_FindProducer(0, G_ModelProductByUIId(NULL, DC_UI_FIRESTORM));
    assert(factory && factory->type_id == MT_ROBOPOD2);
    // a paid queue waits while the construction ship departs.
    // verify both earlier orders survived, then inspect the remaining FIFO.
    assert(G_CountPlannedActors(0, MT_REAPER) == reapers + 4 &&
           G_CountPlannedActors(0, MT_TURRET_CARRIER) == carriers + 1);
    for (int i = 0; i < 10 * RTS_TICRATE && factory->production && factory->production->queue_count > 3; ++i) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
    }
    assert(factory->production && factory->production->queue_count == 3);
    assert(P_ProductionItem(factory->production, 0).actor_id == MT_REAPER);
    assert(P_ProductionItem(factory->production, 1).actor_id == MT_TURRET_CARRIER);
    assert(P_ProductionItem(factory->production, 2).actor_id == MT_REAPER);
}

int main(void) {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/DCOLONY",
        .map_path = "SCENARIO/MPLAYER/D8PLAY01.MAP"};
    assert(model && rts_game_model_load(model, &config));
    int rate = level.resource_vents[0].rate;
    int amount = level.resource_vents[0].amount;
    assert(amount > 0);
    dc_skirmish_t setup = {.quantity = 20, .flow = 2, .rank = 3};
    for (int i = 0; i < 8; ++i)
        setup.players[i] = (dc_skirmish_player_t){.type = DC_PLAYER_NONE, .team = i};
    setup.players[0] = (dc_skirmish_player_t){.type = DC_PLAYER_HUMAN, .race = 1, .color = 6, .team = 2};
    setup.players[1] = (dc_skirmish_player_t){.type = DC_PLAYER_AI_PLUS, .race = 0, .color = 4, .team = 3};
    setup.players[2] = (dc_skirmish_player_t){.type = DC_PLAYER_AI, .race = 1, .color = 0, .team = 2};
    setup.players[7] = (dc_skirmish_player_t){.type = DC_PLAYER_AI, .race = 0, .color = 2, .team = 7};
    DC_RequestSkirmish(config.map_path, &setup);
    assert(rts_game_model_load(model, &config));
    assert(level.player_teams && DC_LevelSkirmish(&level));
    assert(level.player_colors[0] == 6 && level.player_colors[1] == 4);
    assert(level.resource_vents[0].rate == rate / 2);
    assert(level.resource_vents[0].amount == amount * 5);
    mobj_t *commanders[8] = {0};
    int bases[8] = {0};
    mobjlist_t objects = P_ListMobjs();
    for (int i = 0; i < objects.count; ++i) {
        mobj_t *actor = objects.items[i];
        if (actor->type_id == MT_VENT || actor->owner >= 8) continue;
        assert(actor->owner == actor->team);
        assert(setup.players[actor->owner].type != DC_PLAYER_NONE);
        if (actor->type_id == MT_EXCOPOD || actor->type_id == MT_ALIEN_MINDHIVE) {
            ++bases[actor->owner];
            assert(actor->type_id == (setup.players[actor->owner].race ? MT_ALIEN_MINDHIVE : MT_EXCOPOD));
        }
        if (actor->native_type_id >= DC_TYPE_HUMAN_COMMANDER && actor->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX) {
            commanders[actor->owner] = actor;
            assert(actor->native_type_id == (setup.players[actor->owner].race ? DC_TYPE_GRAY_COMMANDER_MAX : DC_TYPE_HUMAN_COMMANDER_MAX));
            assert(actor->type_id == (setup.players[actor->owner].race ? MT_GRAY_COMMANDER : MT_HUMAN_COMMANDER));
        }
    }
    assert(commanders[0] && commanders[1] && commanders[2] && commanders[7]);
    assert(bases[0] == 1 && bases[1] == 1 && bases[2] == 1 && bases[7] == 1);
    assert(P_IsAlly(commanders[0], commanders[2]));
    assert(!P_IsAlly(commanders[0], commanders[1]));
    assert(!P_IsAlly(commanders[1], commanders[7]));
    P_FreeMobjList(&objects);
    /* A two-start map must retain a player in lobby slot seven. Seed zero
     * gives 5758 % 2 == 0, so the native shuffle keeps start zero first. */
    config.map_path = "SCENARIO/MPLAYER/D2PLAY01.MAP";
    setup.players[1].type = setup.players[2].type = DC_PLAYER_NONE;
    DC_RequestSkirmish(config.map_path, &setup);
    assert(rts_game_model_load(model, &config));
    int ortu = 0, atril = 0, last_player = 0, gray = 0;
    objects = P_ListMobjs();
    for (int i = 0; i < objects.count; ++i) {
        mobj_t *actor = objects.items[i];
        if (actor->owner == 0) {
            gray += actor->type_id == MT_GREY;
            ortu += actor->type_id == MT_ORTU;
            atril += actor->type_id == MT_ATRIL;
        }
        last_player += actor->owner == 7;
    }
    /* the Russian two-player map has infantry instead of the air group */
    assert(last_player > 0);
    if (!ortu && !atril) {
        assert(gray == 1 && last_player == 4 && objects.count == 16);
    } else {
        assert(ortu == 1 && atril == 1);
    }
    P_FreeMobjList(&objects);
    config.map_path = "SCENARIO/HUMAN/HUMAN01.MAP";
    assert(rts_game_model_load(model, &config));
    assert(!level.player_teams && !DC_LevelSkirmish(&level));
    scenario_types(model);
    carry_all(model);
    capture_stores(model);
    mixed_queue(model);
    economy(model);
    recovery(model);
    rts_game_model_destroy(model);
    puts("PASS: skirmish ownership, races, colors, alliances, commander rank, resources and campaign isolation");
    return 0;
}
