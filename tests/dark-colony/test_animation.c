#include "dc_local.h"
#include "gamestat.h"
#include "info.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

// main-channel samples from ENGEXP AERO01. Compare the row visible
// to the renderer as well as the countdown that selects the next row.
static void    advance(RtsGameModel *model, int turn)                                                          {
    int until = (turn * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000;
    while (leveltime < until) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
    }
}

static void    pose(const spritecache_t *cache, const mobj_t *unit, int sprite, int row, int frame, int timer) {
    const spritesheet_t *sheet = R_StateSprite(cache, gameinfo, sprite, NULL);
    assert(sheet && unit && unit->core.sprite_id == sprite);
    assert(unit->anim.frame == frame && unit->anim.timer == timer);
    assert(unit->core.frame == sheet->numlumps + row && unit->core.frame < sheet->spritedef.numframes);
    const spriteframe_t *image = &sheet->spritedef.spriteframes[unit->core.frame];
    int                  angle = angle_to_direction(gameinfo->draw_angle(unit), image->rotations, ANG90, false);
    assert(angle == image->rotations / 2 && image->directions[angle].layers);
}

static void    opening(RtsGameModel *model, const spritecache_t *cache)                                        {
    advance(model, 2);
    const mobj_t *city[DC_TYPE_BREED_POD + 1] = {0};
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (unit->team == 2 && unit->native_type_id >= DC_TYPE_MIND_HIVE && unit->native_type_id <= DC_TYPE_BREED_POD) {
            city[unit->native_type_id] = unit;
        }
    }
    pose(cache, city[DC_TYPE_MIND_HIVE], SPR_ALBU,  1, 1, 3);
    pose(cache, city[DC_TYPE_WAR_FOLD],  SPR_ALBU, 14, 1, 1);
    pose(cache, city[DC_TYPE_GENE_SAC],  SPR_ALBU, 12, 1, 3);
    pose(cache, city[DC_TYPE_BREED_POD], SPR_ALBU,  4, 1, 3);
    const mobj_t *gray  = DC_Occupant((ivec2_t){21, 89}, false, false);
    const mobj_t *atril = DC_Occupant((ivec2_t){113, 47}, false, false);
    pose(cache, gray, SPR_GRAY, 1, 0, 0);
    advance(model, 5);
    assert((gray->core.angle >> 24) == 226 && gray->core.position.x == 5504 * DC_NATIVE_SCALE);
    pose(cache, gray, SPR_GRAY, 23, 0, 0);
    advance(model, 6);
    pose(cache, gray,  SPR_GRAY,  24, 1, 1);
    pose(cache, atril, SPR_ATRIL, 37, 1, 2);
    advance(model, 18);
    pose(cache, gray, SPR_GRAY, 38, 7, 1);
    advance(model, 20);
    pose(cache, gray, SPR_GRAY, 31, 0, 1);
    advance(model, 349);
    pose(cache, DC_Occupant((ivec2_t){70, 58}, false, false), SPR_SALY, 5, 0, 0);
    advance(model, 351);
    pose(cache, atril, SPR_ATRIL, 44, 8, 1);
    advance(model, 353);
    pose(cache, atril, SPR_ATRIL, 36, 0, 2);
}

static void    council(RtsGameModel *model, const spritecache_t *cache)                                        {
    enum { COLUMNS = 6 };
    mobj_t *units[DC_TYPE_COUNCIL_COUNT - DC_TYPE_VATO];
    for (int type = DC_TYPE_VATO; type < DC_TYPE_COUNCIL_COUNT; ++type) {
        int     i    = type - DC_TYPE_VATO;
        ivec2_t cell = {10 + 5 * (i % COLUMNS), 44 + 3 * (i / COLUMNS)};
        units[i] = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), DC_ScenarioActor(type, DC_RACE_HUMAN));
        assert(units[i]);
        DC_AssignTeam(units[i], DC_TEAM_PLAYER);
    }
    const mobj_t *urur = units[DC_TYPE_URUR - DC_TYPE_VATO];
    const mobj_t *pimp = units[DC_TYPE_PIMP - DC_TYPE_VATO];
    const mobj_t *scid = units[DC_TYPE_SCID - DC_TYPE_VATO];
    assert(units[DC_TYPE_PIMP_TOWER - DC_TYPE_VATO]->core.position.z == DC_FLIGHT_HEIGHT * DC_NATIVE_SCALE);
    advance(model, 3);
    pose(cache, pimp, SPR_PIMP, 2, 2, 0);
    advance(model, 4);
    pose(cache, pimp, SPR_PIMP, 0, 0, 1);
    advance(model, 14);
    pose(cache, urur, SPR_URUR, 81, 7, 0);
    advance(model, 15);
    pose(cache, urur, SPR_URUR, 74, 0, 1);
    advance(model, 52);
    assert((scid->core.angle >> 24) == 10);
    pose(cache, scid, SPR_SCID, 22, 0, 0);
    advance(model, 60);
    assert((scid->core.angle >> 24) == 89);
    pose(cache, scid, SPR_SCID, 17, 0, 0);
}

enum { ENEMY = 2 };

static mobj_t *place(int type, int team, ivec2_t cell)                                                         {
    int     race = team == DC_TEAM_PLAYER ? DC_RACE_HUMAN : DC_RACE_GRAY;
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), DC_ScenarioActor(type, race));
    assert(unit);
    unit->ability_charge = DC_INITIAL_CHARGE;
    if (type < GAMESTAT_UNIT_COUNT) {
        unit->core.angle = (angle_t)dc_gamestat_units[type].values[DC_COLUMN_HEADING] << 24;
    }
    DC_AssignTeam(unit, team);
    return unit;
}

// ENGEXP AERO01 with two facing rows appended to the scenario. Count
// displayed FIRE turns, including repeated frames and alternate volleys.
static void    battle(RtsGameModel *model, const spritecache_t *cache)                                         {
    enum { COLUMNS = 6, ACTORS = 2 * COLUMNS };
    static const struct {
        int type;
        int firing;
        int death;
        int health;
    } formation[ACTORS] = {
        {DC_TYPE_TROOPER,   166,   0,  604}, {DC_TYPE_REAPER,   123,   0, 604}, {DC_TYPE_SARGE,   163,   0,  500},
        {DC_TYPE_FIRESTORM,   0,   0,  770}, {DC_TYPE_BARRAGER,   0,  14,   0}, {DC_TYPE_SCID,      0,   4,    0},
        {DC_TYPE_GRAY,      175,   0,  366}, {DC_TYPE_SY_DEMON,  96,   0,  66}, {DC_TYPE_GORREM,   52, 125,    0},
        {DC_TYPE_XENOWORT,    0,   0,  800}, {DC_TYPE_ORTU,       0,   0, 800}, {DC_TYPE_VATO,      0,   0, 1600}
    };
    uint32_t ids[ACTORS];
    int      firing[ACTORS] = {0};
    for (int i = 0; i < ACTORS; ++i) {
        ivec2_t cell = {8 + 6 * (i % COLUMNS), 44 + 3 * (i / COLUMNS)};
        ids[i] = place(formation[i].type, i < COLUMNS ? DC_TEAM_PLAYER : ENEMY, cell)->id;
        assert(ids[i] == ids[0] + i);
    }
    // a real SCN places both rows before the first visibility sweep
    P_UpdateSight();
    int observations = 0;
    for (int turn = 2; turn <= 240; ++turn) {
        advance(model, turn);
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            const mobj_t *unit = (const mobj_t *)p;
            if (p->function != P_MobjThinker || unit->remove || unit->id < ids[0] || unit->id > ids[ACTORS - 1]) {
                continue;
            }
            int i = (int)(unit->id - ids[0]);
            assert(i < ACTORS && unit->id == ids[i] && unit->native_type_id == formation[i].type);
            ++observations;
            firing[i] += unit->anim.sequence >= DC_ANIM_FIRE && unit->anim.sequence <= DC_ANIM_FIRE_C && unit->anim.mode != DC_ANIM_OFF;
            if (formation[i].death) {
                assert((unit->hp <= 0) == (turn >= formation[i].death));
                assert((unit->anim.sequence == DC_ANIM_DIE) == (turn > formation[i].death));
            }
            if (unit->type_id == MT_SY_DEMON && turn == 53) {
                pose(cache, unit, SPR_SCYT, 96, 0, 0);
            }
            if (unit->type_id == MT_REAPER && (turn == 56 || turn == 57)) {
                // the second SCYTFIREB frame marker delays this hit
                assert(unit->hp == (turn == 56 ? 772 : 758));
            }
        }
    }
    assert(observations == 2704);
    for (int i = 0; i < ACTORS; ++i) {
        const mobj_t *unit = P_MobjById(ids[i]);
        assert(firing[i] == formation[i].firing);
        assert((unit ? unit->hp : 0) == formation[i].health);
    }
    // the lock reveals the shooter to the victim without extending
    // the sight of the dead Gorrem to surrounding cells
    unsigned enemy = DC_PLAYER_SIGHT >> ENEMY;
    advance(model, 420);
    assert(level.sight.cells[L_Index(&level, 20, 44)] & enemy);
    assert(!(level.sight.cells[L_Index(&level, 19, 44)] & enemy));
    assert(!(level.sight.cells[L_Index(&level, 21, 44)] & enemy));
    advance(model, 448);
    assert(!(level.sight.cells[L_Index(&level, 20, 44)] & enemy));
    advance(model, 1100);
    const mobj_t *reaper = P_MobjById(ids[1]);
    assert(reaper && reaper->hp == 598 && level.random_index == 109);
    assert(reaper->core.position.x == 2698 * DC_NATIVE_SCALE && reaper->core.position.y == 12157 * DC_NATIVE_SCALE);
    pose(cache, P_MobjById(ids[2]), SPR_SARG, 147, 3, 0);
}

// a longer shot hits before the next visibility sweep. Wake and check
// the guard radius again, without pursuing an unseen shooter.
static void    skirmish(RtsGameModel *model, const spritecache_t *cache)                                       {
    static const struct {
        int     type;
        int     team;
        ivec2_t cell;
    } formation[] = {
        {DC_TYPE_TROOPER, DC_TEAM_PLAYER, { 8, 44}}, {DC_TYPE_GORREM, ENEMY, { 8, 52}},
        {DC_TYPE_REAPER,  DC_TEAM_PLAYER, {17, 44}}, {DC_TYPE_GORREM, ENEMY, {17, 52}},
        {DC_TYPE_SARGE,   DC_TEAM_PLAYER, {26, 44}}, {DC_TYPE_GRAY,   ENEMY, {26, 52}},
        {DC_TYPE_TROOPER, DC_TEAM_PLAYER, {31, 44}}, {DC_TYPE_ATRIL,  ENEMY, {31, 55}}
    };
    for (size_t i = 0; i < sizeof(formation) / sizeof(*formation); ++i) {
        place(formation[i].type, formation[i].team, formation[i].cell);
    }
    P_UpdateSight();
    const mobj_t *trooper = DC_Occupant((ivec2_t){ 8, 44}, false, false);
    const mobj_t *reaper  = DC_Occupant((ivec2_t){17, 44}, false, false);
    const mobj_t *scout   = DC_Occupant((ivec2_t){26, 52}, false, false);
    assert(trooper && reaper && scout);
    advance(model, 4);
    assert(ivec2_equal(fixed2_cell(scout->movement.goal), (ivec2_t){123, 21}));
    advance(model, 14);
    assert(reaper->hp == 771 && trooper->hp == 681 && level.random_index == 86);
    advance(model, 39);
    const mobj_t *guard = DC_Occupant((ivec2_t){14, 90}, false, false);
    assert(!P_HasMoveOrder(reaper) && !P_HasMoveOrder(trooper));
    pose(cache, guard, SPR_SCYT, 3, 0, 1);
    advance(model, 40);
    pose(cache, guard, SPR_SCYT, 24, 0, 0);
    advance(model, 48);
    assert(trooper->hp == 562 && (trooper->core.angle >> 24) == 10);
    pose(cache, trooper, SPR_TRSC, 32, 0, 0);
    advance(model, 320);
    assert(level.random_index == 129 && reaper->hp == 423);
    pose(cache, reaper, SPR_REAP, 8, 0, 0);
}

int            main(void)                                                                                      {
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        puts("SKIP: Council Wars assets unavailable");
        return 0;
    }
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/AEROGEN/AERO01.MAP"};
    RtsGameModel      *model  = rts_game_model_create();
    spritecache_t     *cache  = calloc(1, sizeof(*cache));
    assert(model && cache && rts_game_model_load(model, &config));
    assert(R_InitSprites(config.data_root, &level, NULL, 0, cache));
    opening(model, cache);
    assert(rts_game_model_load(model, &config));
    council(model, cache);
    assert(rts_game_model_load(model, &config));
    battle(model, cache);
    assert(rts_game_model_load(model, &config));
    skirmish(model, cache);
    // VISION on turn 16 affects the mask on 17 and exploration on 32
    config.map_path = "SCENARIO/AEROGEN/AERO02.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 3);
    const mobj_t *commander = DC_Occupant((ivec2_t){112, 93}, false, false);
    assert(commander && commander->type_id == MT_HUMAN_COMMANDER && commander->ability_charge == 230);
    advance(model, 16);
    unsigned ally = DC_PLAYER_SIGHT >> 1;
    int      cell = L_Index(&level, 61, 8);
    assert(level.sight.allies[0] == DC_PLAYER_SIGHT && (level.sight.cells[cell] & ally));
    advance(model, 17);
    assert(level.sight.allies[0] == (DC_PLAYER_SIGHT | ally));
    advance(model, 27);
    const mobj_t *trooper = DC_Occupant((ivec2_t){63, 5}, false, false);
    assert(trooper && trooper->type_id == MT_TROOPER && trooper->core.position.y == 1408 * DC_NATIVE_SCALE);
    assert(!(level.sight.cells[cell] & SIGHT_EXPLORED));
    advance(model, 32);
    assert((level.sight.cells[cell] & SIGHT_EXPLORED) && !(level.sight.cells[cell] & gameinfo->sight_history));
    const mobj_t *science = DC_Occupant((ivec2_t){65, 8}, false, false);
    assert(science && science->type_id == MT_SCNCPOD && P_MobjIsHidden(science));
    advance(model, 59);
    assert(P_MobjIsHidden(science) && science->special.build_stage == DC_BUILD_APPROACH);
    advance(model, 60);
    assert(!P_MobjIsHidden(science));
    pose(cache, science, SPR_DROP, 94, 0, 0);
    advance(model, 61);
    pose(cache, science, SPR_DROP, 95, 1, 1);
    advance(model, 142);
    pose(cache, science, SPR_DROP, 135, 41, 0);
    advance(model, 143);
    assert(science->core.state_id == S_SCNCPOD_STND1 && science->special.build_stage == DC_BUILD_DEPART);
    advance(model, 194);
    assert(science->special.build_stage == DC_BUILD_IDLE);
    advance(model, 750);
    assert(commander->ability_charge == 253);
    // a paid Gene Sac waits for the Breed Pod ship to clear its slot
    config.map_path = "SCENARIO/AEROGEN/AERO05.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 12);
    assert(level.player_resources[2][0] == 2000);
    advance(model, 56);
    const mobj_t *pod = DC_Occupant((ivec2_t){11, 76}, false, false);
    pose(cache, pod, SPR_SAUC2, 0, 0, 0);
    advance(model, 198);
    pose(cache, pod, SPR_SAUC2, 71, 71, 0);
    advance(model, 199);
    assert(pod->core.state_id == S_ALIEN_MINDHIVE2_STND);
    advance(model, 204);
    const mobj_t *sac = DC_Occupant((ivec2_t){10, 78}, false, false);
    assert(level.player_resources[2][0] == 180 && sac && sac->special.build_stage == DC_BUILD_WAITING);
    advance(model, 301);
    assert(sac->special.build_stage == DC_BUILD_APPROACH);
    advance(model, 302);
    pose(cache, sac, SPR_SAUC2, 78, 0, 0);
    advance(model, 451);
    assert(sac->core.state_id == S_ALIEN_BRDRHIVE_STND);
    // a terrain-adjusted block pops one turn later than a direct stop
    config.map_path = "SCENARIO/AEROGEN/AERO07.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 232);
    const mobj_t *walker = DC_Occupant((ivec2_t){25, 108}, false, false);
    pose(cache, walker, SPR_SCYT, 18, 2, 1);
    advance(model, 233);
    pose(cache, walker, SPR_SCYT, 1, 0, 0);
    advance(model, 360);
    assert(level.random_index == 240);
    resourcevent_t *deposit = NULL;
    for (int i = 0; i < level.resource_vent_count; ++i) {
        if (ivec2_equal(level.resource_vents[i].cell, (ivec2_t){52, 18})) {
            deposit = &level.resource_vents[i];
        }
    }
    advance(model, 365);
    assert(deposit && deposit->amount == 12000 && level.player_resources[4][0] == 388);
    advance(model, 366);
    assert(deposit->amount == 11988 && level.player_resources[4][0] == 417);
    advance(model, 750);
    assert(deposit->amount == 11700 && level.player_resources[4][0] == 307);
    // a worker before its vent has already taken its turn at deployment
    config.map_path = "SCENARIO/COUNCIL/COUN08.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 64);
    const mobj_t *worker = DC_Occupant((ivec2_t){95, 86}, false, false);
    assert(worker && worker->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED);
    assert((unsigned)worker->harvest.target < (unsigned)level.resource_vent_count);
    assert(level.resource_vents[worker->harvest.target].amount == 40000 && level.player_resources[1][0] == 124);
    advance(model, 65);
    assert(worker->harvest.phase == HARVEST_PHASE_MINING);
    // a Trooper appearing between turns must roll after the older guards
    config.map_path = "SCENARIO/COUNCIL/COUN03.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 52);
    const mobj_t *north = DC_Occupant((ivec2_t){147, 109}, false, false);
    const mobj_t *south = DC_Occupant((ivec2_t){141, 105}, false, false);
    assert(north && south && north->core.angle == 0 && (south->core.angle >> 24) == 10);
    assert(south->special.guard_facing == 96 && level.random_index == 240);
    advance(model, 750);
    assert(level.random_index == 176);
    // the replacement city tower sees over the ridge. A mobile
    // Xenowort waits at its exit until the unarmed guard check.
    config.map_path = "SCENARIO/AEROGEN/AERO08.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 4);
    assert(level.player_resources[3][0] == 2100 && level.player_resources[6][0] == 2100 && level.random_index == 101);
    // the hive uses the separate RSCHIVSTAND0 strip with ALBU layers
    const mobj_t *hive    = NULL;
    const mobj_t *turret  = NULL;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function != P_MobjThinker || unit->team != 3) {
            continue;
        }
        if (unit->type_id == MT_ALIEN_RSCHIVE) {
            hive = unit;
        } else if (unit->type_id == MT_CITY_TOWER) {
            turret = unit;
        }
    }
    pose(cache, hive, SPR_BLEED2, 136, 2, 1);
    advance(model, 8);
    pose(cache, turret, SPR_TOWR, 0, 0, 1);
    advance(model, 9);
    pose(cache, turret, SPR_PIMPTOWR, 0, 0, 0);
    advance(model, 16);
    pose(cache, hive, SPR_BLEED2, 134, 0, 1);
    assert(level.sight.cells[L_Index(&level, 75, 81)] & (DC_PLAYER_SIGHT >> 3));
    advance(model, 53);
    const mobj_t *tower = DC_Occupant((ivec2_t){68, 83}, false, false);
    pose(cache, tower, SPR_XENO, 3, 0, 0);
    advance(model, 54);
    pose(cache, tower, SPR_XENO, 36, 0, 0);
    advance(model, 420);
    assert(level.random_index == 164);
    pose(cache, tower, SPR_XENO, 70, 4, 1);
    R_FreeSpriteCache(cache);
    free(cache);
    rts_game_model_destroy(model);
    puts("PASS: native FIN turns, directional frames, cities, Council Wars sentries, volleys and deaths");
    return 0;
}
