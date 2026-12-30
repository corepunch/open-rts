#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>

static int fail(const char *msg) { return rts_fail("z flame response", msg); }

static RtsGameModel *load(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {
        .data_root = "data/Z", .map_path = "LEVEL20/LEVEL20.MAP"
    };
    if (model && rts_game_model_load(model, &config)) {
        P_AiSetFeatures(rts_game_model_ai(model), 0);
        /* Isolate the recorded flight seed from the preceding 0x87756
         * water-event roll. The full LEVEL20 movement test keeps it on. */
        ((zmap_t *)level.native_data)->water.count = 0;
        return model;
    }
    rts_game_model_destroy(model);
    return NULL;
}

static void clear_units(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap;) {
        thinker_t *next = th->next;
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && Z_UnitType(mo) >= 0) P_RemoveMobj(mo);
        th = next;
    }
}

/* `top_left` is the native pixel origin used by the response routine. */
static mobj_t *unit_at(int type, int team, ivec2_t top_left) {
    fixed2_t center;
    if (!Z_UnitCentre(level.native_data, type - MT_UNITS, top_left, &center)) return NULL;
    mobj_t *mo = P_SpawnMobj(fixed3_from_fixed2(center, 0), (uint16_t)type);
    if (!mo) return NULL;
    Z_SetTeam(mo, team);
    mo->traits &= ~MF_ATTACK;
    mo->z.squad = Z_AllocateSquad(team);
    mo->z.squad_slot = UINT8_MAX;
    P_ClearMove(mo);
    mo->movement.goal = fixed3_xy(mo->core.position);
    mo->movement.order_arrived = true;
    if (!ivec2_equal(Z_AITopLeft(mo), top_left)) return NULL;
    return mo;
}

static bool launch(mobj_t *source, int slot, ivec2_t start, ivec2_t aim) {
    if (!Z_LaunchFlame(source, start, aim)) return false;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->type_id == MT_PYRO_PROJECTILE &&
            !mo->remove && mo->z.flight_slot == slot) return true;
    }
    return false;
}

static mobj_t *fire_at(ivec2_t top_left) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || mo->type_id != MT_GROUND_FIRE || mo->remove) continue;
        ivec2_t at = fixed2_cell(fixed2_scale(fixed3_xy(mo->core.position), FIXED_FROM_INT(Z_TILE)));
        if (ivec2_equal(at, top_left)) return mo;
    }
    return NULL;
}

static bool response_flight(mobj_t *source) {
    static const ivec2_t start = {286, 1615};
    static const ivec2_t aim = {312, 1632};
    for (int slot = 1; slot < Z_FLIGHT_SLOTS; ++slot)
        if (!launch(source, slot, start, (ivec2_t){1900, 1900})) return false;
    return launch(source, Z_FLIGHT_SLOTS, start, aim);
}

static bool save_and_step(RtsGameModel *model, uint32_t *hash) {
    app_t app = {0};
    hudtext_t hud = {0};
    void *blob = NULL;
    size_t bytes = 0;
    if (!G_SaveGameBlob(&blob, &bytes, "Flame response", &app,
                        rts_game_model_ai(model), &hud)) return false;
    Z_RunProjectiles();
    *hash = G_Consistency();
    bool loaded = G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(model), &hud);
    free(blob);
    if (!loaded) return false;
    Z_RunProjectiles();
    return *hash == G_Consistency();
}

static int test_slot49_order_and_replay(void) {
    RtsGameModel *model = load();
    if (!model) return fail("load LEVEL20 response fixture");
    clear_units();
    mobj_t *source = unit_at(MT_UNIT_PYRO, 0, (ivec2_t){272, 1600});
    mobj_t *ally = unit_at(MT_UNIT_GRUNT, 0, (ivec2_t){278, 1640});
    mobj_t *moving = unit_at(MT_UNIT_GRUNT, 1, (ivec2_t){330, 1600});
    mobj_t *gun = unit_at(MT_UNIT_LIGHT_GUN, 1, (ivec2_t){330, 1640});
    mobj_t *latched = unit_at(MT_UNIT_GRUNT, 1, (ivec2_t){280, 1616});
    mobj_t *leader = unit_at(MT_UNIT_GRUNT, 1, (ivec2_t){278, 1605});
    mobj_t *follower = unit_at(MT_UNIT_GRUNT, 1, (ivec2_t){295, 1606});
    mobj_t *first = unit_at(MT_UNIT_JEEP, 1, (ivec2_t){304, 1616});
    mobj_t *second = unit_at(MT_UNIT_GRUNT, 1, (ivec2_t){284, 1633});
    if (!source || !ally || !moving || !gun || !latched || !leader || !follower || !first || !second)
        return fail("spawn ordered LEVEL20 candidates");
    if (!P_MoveUnitTo(&level, moving,
            fixed2_add(fixed3_xy(moving->core.position), FIXED2_LIT(128, 0))))
        return fail("place moving candidate through the public move API");
    if (!P_MoveUnitTo(&level, latched,
            fixed2_add(fixed3_xy(latched->core.position), FIXED2_LIT(-64, 0))))
        return fail("place latched candidate on a real move order");
    latched->z.flame_response = true;
    latched->z.speed_bonus = 2;
    leader->z.squad_slot = UINT8_MAX;
    leader->z.formation_active = true;
    follower->z.squad = leader->z.squad;
    follower->z.squad_slot = 1;
    if (!P_MoveUnitTo(&level, leader,
            fixed2_add(fixed3_xy(leader->core.position), FIXED2_LIT(128, 0))) ||
        Z_FormationLeader(follower) != leader)
        return fail("prepare a formation-following candidate");
    first->z.body_tracked = true;
    first->z.body_speed = first->z.body_base_speed = 60;
    first->z.body_accuracy = 64;
    first->z.pattern_level = 6;
    first->z.pattern_cursor = 0;
    Z_MobjTicker(first);
    int base_level = first->z.pattern_level;
    if (base_level > 10) return fail("keep vehicle speed below the response clamp");
    fixed_t base_speed = first->speed;
    zmap_t *map = level.native_data;
    map->combat_seed = 0x1234;
    leveltime = 0;
    if (!response_flight(source)) return fail("fill flight slots through slot 49");

    const fixed2_t expected_goal = {1409024, 6914048};
    uint32_t ally_id = ally->id, moving_id = moving->id, gun_id = gun->id;
    uint32_t latched_id = latched->id, follower_id = follower->id;
    uint32_t first_id = first->id, second_id = second->id;
    Z_RunProjectiles();
    if (!first->z.flame_response || first->z.speed_bonus != 2 || !P_HasMoveOrder(first) ||
        !fixed2_equal(first->movement.goal, expected_goal) || first->z.pattern_level != base_level + 2 ||
        first->speed != Z_LevelSpeed(base_level + 2) || !second->z.flame_response ||
        second->z.speed_bonus != 2 || !P_HasMoveOrder(second) || ally->z.flame_response ||
        moving->z.flame_response || gun->z.flame_response || !latched->z.flame_response ||
        follower->z.flame_response || map->combat_seed != 0x30c1)
        return fail("slot 49 scans candidates in thinker order and filters exclusions");

    uint32_t replay_hash;
    if (!save_and_step(model, &replay_hash)) return fail("save and replay one native flight step");
    ally = P_MobjById(ally_id); moving = P_MobjById(moving_id); gun = P_MobjById(gun_id);
    latched = P_MobjById(latched_id); follower = P_MobjById(follower_id);
    first = P_MobjById(first_id); second = P_MobjById(second_id);
    map = level.native_data;
    if (!ally || !moving || !gun || !latched || !follower || !first || !second)
        return fail("restore candidate identities after save replay");
    if (!first->z.flame_response || first->z.speed_bonus != 2 || !P_HasMoveOrder(first) ||
        !fixed2_equal(first->movement.goal, expected_goal) || first->z.pattern_level != base_level + 2 ||
        first->speed != Z_LevelSpeed(base_level + 2) || !second->z.flame_response ||
        second->z.speed_bonus != 2 || !P_HasMoveOrder(second) || !latched->z.flame_response ||
        latched->z.speed_bonus != 2 || follower->z.flame_response || map->combat_seed != 0x30c1)
        return fail("save replay preserves active flame responses mid-dodge");

    uint32_t active = G_Consistency();
    first->z.speed_bonus = 0;
    if (G_SavedObjectValid(first) || G_Consistency() == active)
        return fail("a latched response requires its saved speed modifier");
    first->z.speed_bonus = 2;
    first->z.flame_response = false;
    if (G_SavedObjectValid(first) || G_Consistency() == active)
        return fail("a saved speed modifier requires its response latch");
    first->z.flame_response = true;
    if (!G_SavedObjectValid(first) || G_Consistency() != active) return fail("restore valid response");

    ticcmd_t move = {.order = TC_MOVE};
    mobj_t *replacement[] = {first};
    G_InterruptOrders(&move, replacement, 1, false);
    if (first->z.flame_response || first->z.speed_bonus || first->speed != base_speed)
        return fail("replacement order clears response and restores vehicle speed");
    if (!P_MoveUnitTo(&level, first,
            fixed2_add(fixed3_xy(first->core.position), FIXED2_LIT(96, 0))) || first->z.flame_response)
        return fail("replacement move keeps response state clear");
    P_ClearMove(second);
    if (second->z.flame_response || second->z.speed_bonus)
        return fail("arrival clear resets response latch and speed bonus");
    Z_SetTeam(latched, Z_NEUTRAL);
    if (latched->z.flame_response || latched->z.speed_bonus)
        return fail("team change releases the old response");
    Z_MobjTicker(first);
    rts_game_model_destroy(model);
    return 0;
}

enum { EXCLUDE_ALLY, EXCLUDE_MOVE, EXCLUDE_GUN, EXCLUDE_LATCH };

static int exclusion_case(int exclusion) {
    RtsGameModel *model = load();
    if (!model) return fail("load in-radius exclusion case");
    clear_units();
    mobj_t *source = unit_at(MT_UNIT_PYRO, 0, (ivec2_t){272,1600});
    int type = exclusion == EXCLUDE_GUN ? MT_UNIT_LIGHT_GUN : MT_UNIT_GRUNT;
    int team = exclusion == EXCLUDE_ALLY ? 0 : 1;
    mobj_t *candidate = unit_at(type, team, (ivec2_t){287,1628});
    mobj_t *target = unit_at(MT_UNIT_JEEP, 1, (ivec2_t){304,1616});
    if (!source || !candidate || !target) return fail("spawn in-radius exclusion actors");
    target->z.body_tracked = true;
    target->z.body_accuracy = 64;
    if (exclusion == EXCLUDE_MOVE && !P_MoveUnitTo(&level, candidate,
            fixed2_add(fixed3_xy(candidate->core.position), FIXED2_LIT(128,0))))
        return fail("give in-radius candidate a real move order");
    fixed2_t old_goal = candidate->movement.goal;
    if (exclusion == EXCLUDE_LATCH) {
        candidate->z.flame_response = true;
        candidate->z.speed_bonus = 2;
    }
    zmap_t *map = level.native_data;
    map->combat_seed = 0x1234;
    leveltime = 0;
    if (!launch(source, 1, (ivec2_t){286,1615}, (ivec2_t){312,1632}))
        return fail("launch flame through in-radius exclusions");
    Z_RunProjectiles();
    bool unchanged = exclusion == EXCLUDE_LATCH
        ? candidate->z.flame_response && candidate->z.speed_bonus == 2 &&
          !P_HasMoveOrder(candidate) && fixed2_equal(candidate->movement.goal, old_goal)
        : !candidate->z.flame_response;
    if (!unchanged || !target->z.flame_response || target->z.speed_bonus != 2 ||
        !P_HasMoveOrder(target) || map->combat_seed != 0x5b52)
        return fail("in-radius ally, moving, gun or latched candidate is excluded");
    rts_game_model_destroy(model);
    return 0;
}

static int test_final_step_response_and_save(void) {
    RtsGameModel *model = load();
    if (!model) return fail("load terminal response fixture");
    clear_units();
    zmap_t *map = level.native_data;
    map->terrain[101 * Z_MAP_STRIDE + 18] = 0;
    map->terrain[101 * Z_MAP_STRIDE + 19] = 0;
    mobj_t *source = unit_at(MT_UNIT_PYRO, 0, (ivec2_t){272,1600});
    mobj_t *target = unit_at(MT_UNIT_JEEP, 1, (ivec2_t){304,1616});
    if (!source || !target) return fail("spawn terminal response actors");
    target->z.body_tracked = true;
    target->z.body_accuracy = 64;
    map->combat_seed = 0x1234;
    leveltime = 0;
    if (!launch(source, 1, (ivec2_t){303,1616}, (ivec2_t){304,1616}))
        return fail("launch one-pixel terminal flame");
    uint32_t target_id = target->id, flight_id = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->type_id == MT_PYRO_PROJECTILE && mo->z.flight_slot == 1)
            flight_id = mo->id;
    }
    if (!flight_id) return fail("find final-step flight before response");
    uint32_t replay_hash;
    if (!save_and_step(model, &replay_hash)) return fail("save before response and replay final impact");
    target = P_MobjById(target_id);
    map = level.native_data;
    mobj_t *fire = fire_at((ivec2_t){301,1613});
    if (!target || P_MobjById(flight_id) || !fire || !fire->z.object_slot ||
        !target->z.flame_response || target->z.speed_bonus != 2 || !P_HasMoveOrder(target) ||
        map->combat_seed != 0x5d84)
        return fail("final movement response precedes impact and consumes two plus three RNG draws");
    rts_game_model_destroy(model);
    return 0;
}

static int boundary_case(int start_x, bool accepted) {
    RtsGameModel *model = load();
    if (!model) return fail("load flame distance boundary");
    clear_units();
    mobj_t *source = unit_at(MT_UNIT_PYRO, 0, (ivec2_t){272, 1600});
    mobj_t *target = unit_at(MT_UNIT_JEEP, 1, (ivec2_t){304, 1616});
    if (!source || !target) return fail("spawn flame distance boundary units");
    target->z.body_tracked = true;
    target->z.body_accuracy = 64;
    zmap_t *map = level.native_data;
    map->combat_seed = 0x1234;
    leveltime = 0;
    if (!launch(source, 1, (ivec2_t){start_x, 1616}, (ivec2_t){336, 1616}))
        return fail("launch flame at distance boundary");
    Z_RunProjectiles();
    if (target->z.flame_response != accepted || map->combat_seed != (accepted ? 0x5b52 : 0x1234))
        return fail(accepted ? "20-pixel boundary is inclusive" : "21-pixel boundary is excluded");
    rts_game_model_destroy(model);
    return 0;
}

static int test_terrain_before_scan(void) {
    RtsGameModel *model = load();
    if (!model) return fail("load terrain response gate");
    clear_units();
    zmap_t *map = level.native_data;
    map->terrain[100 * Z_MAP_STRIDE + 18] = 0;
    map->terrain[101 * Z_MAP_STRIDE + 19] = 6;
    mobj_t *source = unit_at(MT_UNIT_PYRO, 0, (ivec2_t){272, 1600});
    mobj_t *target = unit_at(MT_UNIT_GRUNT, 1, (ivec2_t){304, 1616});
    if (!source || !target || Z_TerrainHeight(map, 18, 100) != 0 ||
        Z_TerrainHeight(map, 19, 101) <= 1) return fail("prepare raised terrain before candidate");
    map->combat_seed = 0x1234;
    leveltime = 0;
    if (!launch(source, 1, (ivec2_t){303, 1615}, (ivec2_t){312, 1632}))
        return fail("launch flame into raised terrain");
    Z_RunProjectiles();
    if (target->z.flame_response || map->combat_seed != 0xfa2f)
        return fail("terrain intercepts before candidate scan and impact consumes seed");
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    if (test_slot49_order_and_replay() || exclusion_case(EXCLUDE_ALLY) ||
        exclusion_case(EXCLUDE_MOVE) || exclusion_case(EXCLUDE_GUN) ||
        exclusion_case(EXCLUDE_LATCH) || test_final_step_response_and_save() ||
        boundary_case(323, true) || boundary_case(324, false) || test_terrain_before_scan()) return 1;
    puts("PASS: Z flame response scans, filters and replays in-flight candidates");
    return 0;
}
