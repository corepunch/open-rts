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
    assert(unit->core.frame == sheet->numimages + row && unit->core.frame < sheet->spritedef.numframes);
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

// the scout flyby shows the first Xeno impact on 269 and the
// last frame on 290. The next missile pass retires the effect.
static void    impact(RtsGameModel *model)                                                                     {
    advance(model, 269);
    mobj_t  *tower = place(DC_TYPE_XENOWORT_TOWER, ENEMY,          (ivec2_t){20, 11});
    mobj_t  *scout = place(DC_TYPE_OSPREY,         DC_TEAM_PLAYER, (ivec2_t){17, 10});
    mobj_t  *bolt  = P_SpawnMissile(tower, scout, MT_XENO_BOLT);
    uint32_t id    = bolt ? bolt->id : 0;
    assert(bolt && bolt->core.state_frame == 1 && bolt->anim.timer == 1);
    P_ExplodeMissile(bolt);
    assert(bolt->core.state_id == S_XENO_IMPACT && bolt->core.state_frame == 1 && bolt->anim.timer == 1);
    advance(model, 280);
    assert(P_MobjById(id) == bolt && bolt->core.state_frame == 6 && !bolt->anim.timer);
    advance(model, 290);
    assert(P_MobjById(id) == bolt && bolt->core.state_frame == 11 && !bolt->anim.timer);
    advance(model, 291);
    assert(!P_MobjById(id));
}

// the same Barrager received two target clicks in ENGEXP. A request
// made during a step cannot release the occupied cell midway through it.
static void    bombardment(RtsGameModel *model)                                                                {
    mobj_t *gun = place(DC_TYPE_BARRAGER, DC_TEAM_PLAYER, (ivec2_t){4, 10});
    advance(model, 58);
    ticcmd_t order = {.order = TC_ATTACK_GROUND, .count = 1, .units = {gun->id}, .position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){16, 3}), 0)};
    G_RunTiccmd(DC_TEAM_PLAYER, &order);
    advance(model, 59);
    assert((gun->core.angle >> 24) == 27 && gun->anim.sequence == DC_ANIM_MOVE);
    advance(model, 77);
    order.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){8, 7}), 0);
    G_RunTiccmd(DC_TEAM_PLAYER, &order);
    advance(model, 78);
    assert(gun->core.position.x == 1362 * DC_NATIVE_SCALE && gun->special.remaining);
    advance(model, 82);
    assert(gun->core.position.x == 1407 * DC_NATIVE_SCALE && !gun->special.remaining);
    advance(model, 88);
    assert(!gun->attack.cooldown_left_ms);
    advance(model, 89);
    assert((gun->core.angle >> 24) == 224 && gun->attack.cooldown_left_ms > 0);
    assert(gun->anim.sequence == DC_ANIM_FIRE_A && !gun->anim.frame);
    advance(model, 165);
    assert(gun->anim.sequence == DC_ANIM_STAND);
    advance(model, 166);
    assert(gun->anim.sequence == DC_ANIM_FIRE_A && !gun->anim.frame);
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

// ENGEXP turns 3 through 750. The first checksum includes the random
// cursor, eight balances and the unordered multiset of living troops.
// The second covers explored, observer and persistent bits on every cell.
static void    campaign_openings(RtsGameModel *model)                                                          {
    static const struct {
        const char *map;
        uint32_t    game;
        uint32_t    sight;
    } captures[] = {
        {"SCENARIO/AEROGEN/AERO01.MAP", 0xb7fc3865u, 0x03e38bddu},
        {"SCENARIO/AEROGEN/AERO02.MAP", 0x0993e569u, 0xc7fe1eedu},
        {"SCENARIO/AEROGEN/AERO03.MAP", 0x142052cfu, 0xf237bf01u},
        {"SCENARIO/AEROGEN/AERO04.MAP", 0x7cbf283bu, 0x7214732fu},
        {"SCENARIO/AEROGEN/AERO05.MAP", 0x0c4a93f0u, 0xf8d969ddu},
        {"SCENARIO/AEROGEN/AERO06.MAP", 0x4eb61a2eu, 0x6be6713du},
        {"SCENARIO/AEROGEN/AERO07.MAP", 0x4f67c66eu, 0x5f8a9211u},
        {"SCENARIO/AEROGEN/AERO08.MAP", 0xa80f9e80u, 0x5d421dcau},
        {"SCENARIO/COUNCIL/COUN01.MAP", 0x11a8adb8u, 0x553f5225u},
        {"SCENARIO/COUNCIL/COUN02.MAP", 0x80e93232u, 0x1d2e30a5u},
        {"SCENARIO/COUNCIL/COUN03.MAP", 0xd4d3aff5u, 0x494f38f5u},
        {"SCENARIO/COUNCIL/COUN04.MAP", 0xbac13902u, 0x2d5aa705u},
        {"SCENARIO/COUNCIL/COUN05.MAP", 0x46b6e2d8u, 0xb825e5c5u},
        {"SCENARIO/COUNCIL/COUN06.MAP", 0xe72f4bcbu, 0xe2dd8ecdu},
        {"SCENARIO/COUNCIL/COUN07.MAP", 0x2bbcd210u, 0xa00d6029u},
        {"SCENARIO/COUNCIL/COUN08.MAP", 0x9dcb1c7bu, 0x1619a5a5u},
    };
    const uint32_t seed = 2166136261u;
    for (size_t i = 0; i < sizeof(captures) / sizeof(*captures); ++i) {
        RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = captures[i].map};
        uint32_t           game   = seed;
        uint32_t           sight  = seed;
        assert(rts_game_model_load(model, &config));
        for (int turn = 3; turn <= 750; ++turn) {
            advance(model, turn);
            game = G_HashValue(game, level.random_index);
            for (int team = 0; team < DC_PLAYER_COUNT; ++team) {
                game = G_HashValue(game, level.player_resources[team][0]);
            }
            uint32_t actors = 0;
            for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
                const mobj_t *unit = (const mobj_t *)p;
                if (!DC_DynamicSlot(unit) || unit->hp <= 0 || unit->type_id == MT_VENT) {
                    continue;
                }
                uint32_t pose = G_HashValue(seed, unit->team);
                pose = G_HashValue(pose, unit->native_type_id);
                pose = G_HashValue(pose, unit->core.position.x / DC_NATIVE_SCALE);
                pose = G_HashValue(pose, unit->core.position.y / DC_NATIVE_SCALE);
                pose = G_HashValue(pose, unit->hp);
                pose = G_HashValue(pose, unit->core.angle >> 24);
                actors += G_HashValue(pose, unit->ability_charge);
            }
            game = G_HashValue(game, actors);
            for (int cell = 0; cell < level.width * level.height; ++cell) {
                sight = G_HashValue(sight, level.sight.cells[cell] & 0xff83fc00u);
            }
        }
        if (game != captures[i].game || sight != captures[i].sight) {
            fprintf(stderr, "%s turns 3..750 game=%08x sight=%08x\n", captures[i].map, game, sight);
            assert(game == captures[i].game && sight == captures[i].sight);
        }
    }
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
    impact(model);
    assert(rts_game_model_load(model, &config));
    bombardment(model);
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
    advance(model, 688);
    const mobj_t *carrier = DC_Occupant((ivec2_t){56, 79}, false, false);
    pose(cache, carrier, SPR_XENO, 0, 0, 0);
    advance(model, 689);
    pose(cache, carrier, SPR_XENO, 150, 0, 0);
    advance(model, 712);
    assert(carrier->native_type_id == DC_TYPE_XENOWORT_TOWER);
    pose(cache, carrier, SPR_XENO, 174, 0, 0);
    advance(model, 1367);
    const mobj_t *zisp = DC_Occupant((ivec2_t){99, 54}, true, false);
    pose(cache, zisp, SPR_ZISP, 66, 2, 1);
    assert(!P_HasMoveOrder(zisp));
    // a Medi-Craft keeps MOVE while waiting for the next patient
    config.map_path = "SCENARIO/COUNCIL/COUN08.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 1508);
    const mobj_t *medic = DC_Occupant((ivec2_t){60, 134}, true, false);
    pose(cache, medic, SPR_BEON, 123, 3, 1);
    assert(!P_HasMoveOrder(medic));
    // the commander pickup starts in STAND after the missile pass
    advance(model, 2402);
    const mobj_t *pickup = NULL;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function == P_MobjThinker && !unit->remove && unit->type_id == MT_DROPSHIP && unit->core.state_id == S_SHIP_LAUNCH) {
            pickup = unit;
        }
    }
    pose(cache, pickup, SPR_SAWS, 475, 0, 0);
    // a Barrager released on the pickup turn gets the next free slot
    advance(model, 2469);
    const mobj_t *barrager = DC_Occupant((ivec2_t){48, 132}, false, false);
    assert(barrager && barrager->type_id == MT_THUNDERBOLT && barrager->special.slot == 299);
    advance(model, 2476);
    assert(ivec2_equal(fixed2_cell(barrager->movement.goal), (ivec2_t){53, 116}));
    // damage crosses the 11/16 boundary after the slot was visited
    advance(model, 2943);
    const mobj_t *burning = DC_Occupant((ivec2_t){15, 66}, false, false);
    pose(cache, burning, SPR_ALBU, 3, 0, 2);
    assert(burning->hp == 1640 && burning->max_hp == 2400);
    advance(model, 2944);
    pose(cache, burning, SPR_BLEED, 78, 0, 0);
    advance(model, 2945);
    pose(cache, burning, SPR_BLEED, 79, 1, 1);
    // a casualty counts for the allocation pass, then leaves the scout list
    config.map_path = "SCENARIO/COUNCIL/COUN06.MAP";
    assert(rts_game_model_load(model, &config));
    advance(model, 1196);
    const mobj_t *reinforcement = DC_Occupant((ivec2_t){9, 99}, false, false);
    assert(reinforcement && reinforcement->type_id == MT_GREY && level.random_index == 87);
    assert(ivec2_equal(fixed2_cell(reinforcement->movement.goal), (ivec2_t){36, 90}));
    // a push after the step pop survives the pursuit-to-guard transition
    advance(model, 2103);
    assert(reinforcement == DC_Occupant((ivec2_t){46, 86}, false, false) && reinforcement->special.push);
    advance(model, 2104);
    assert(reinforcement == DC_Occupant((ivec2_t){47, 87}, false, false) && !reinforcement->special.push);
    advance(model, 2108);
    assert((reinforcement->core.angle >> 24) == 17 && level.random_index == 119);
    pose(cache, reinforcement, SPR_GRAY, 38, 7, 0);
    R_FreeSpriteCache(cache);
    free(cache);
    campaign_openings(model);
    rts_game_model_destroy(model);
    puts("PASS: native FIN turns, directional frames, cities, Council Wars sentries, volleys and deaths");
    return 0;
}
