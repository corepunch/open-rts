#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "dc_local.h"
#include <assert.h>
#include <stdio.h>

static void economy(RtsGameModel *model) {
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
    assert(P_SpawnMobj(site->core.position, MT_EXPLOITER));
    DC_TickSupport(1);
    assert(site->special.research_ticks == 0);
    assert(P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(64, 76), 0), MT_RSCHPOD));
    for (int t = 0; t < 449; ++t) {
        DC_TickSupport(t + 2);
    }
    assert(site->special.artifact_count == 5 && site->special.research_ticks == 449);
    DC_TickSupport(451);
    assert(site->special.artifact_count == 4 && site->special.artifacts[0] == 64);
    assert(((mobj_t *)thinkercap.prev)->type_id == MT_LENS);
    ivec2_t origin = DC_OccupiedPosition(site);
    assert(DC_Occupant(origin, true, false)->type_id == MT_LENS);
    for (int tick = 0; tick < 5 * DC_RESEARCH_TICKS; ++tick) {
        DC_TickSupport(452 + tick);
    }
    assert(site->remove && site->special.artifact_count == 0);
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
        if (unit->type_id == MT_EXPLOITER && !unit->owner && P_HasMoveOrder(unit)) {
            worker = unit;
        }
    }
    assert(worker);
    worker->core.position = fixed3_from_fixed2(worker->movement.goal, 0);
    P_ClearMove(worker);
    G_ProductionTicker(5000);
    assert(level.player_resources[0][0] == balance);
}

static void mixed_queue(RtsGameModel *model) {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/MPLAYER/D2PLAY01.MAP"};
    assert(rts_game_model_load(model, &config));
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
            assert(G_CountPlannedActors(0, MT_REAPER) == 2);
        }
    }
    const mobj_t *factory = G_FindProducer(0, G_ModelProductByUIId(NULL, DC_UI_FIRESTORM));
    assert(factory && factory->type_id == MT_ROBOPOD2);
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
        if (actor->native_type_id >= 69 && actor->native_type_id <= 76) {
            commanders[actor->owner] = actor;
            assert(actor->native_type_id == (setup.players[actor->owner].race ? 76 : 72));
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
    mixed_queue(model);
    economy(model);
    rts_game_model_destroy(model);
    puts("PASS: skirmish ownership, races, colors, alliances, commander rank, resources and campaign isolation");
    return 0;
}
