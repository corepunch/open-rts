#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The robot coordinate attack and the CPU's building attack task 6
 * (ZED.EXE 0x7c817 -> 0x7cb27 -> 0x75046, 0x9a801, 0x9a9ae). */

static int fail(const char *msg) { return rts_fail("z point attack", msg); }
static RtsGameModel *load(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z"};
    if (model && rts_game_model_load(model, &config)) {
        P_AiSetFeatures(rts_game_model_ai(model), 0);
        return model;
    }
    rts_game_model_destroy(model);
    return NULL;
}
static bool tick(RtsGameModel *model, int tics) {
    RtsRenderSnapshot snap;
    for (int t = 0; t < tics; ++t) if (!rts_tick(model, &snap)) return false;
    return true;
}
static int count_type(int type) {
    int n = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->type_id == type && !mo->remove) ++n;
    }
    return n;
}
/* A robot whose first picture's top-left pixel is `pixel`. */
static mobj_t *robot(int type, int team, ivec2_t pixel, int squad, int slot, int grenades) {
    fixed2_t centre;
    if (!Z_UnitCentre(level.native_data, type - MT_UNITS, pixel, &centre)) return NULL;
    mobj_t *mo = P_SpawnMobj(fixed3_from_fixed2(centre, 0), type);
    if (!mo) return NULL;
    Z_SetTeam(mo, team);
    mo->z.squad = (uint8_t)squad;
    mo->z.squad_slot = (uint8_t)slot;
    mo->z.grenades = (uint8_t)grenades;
    /* A squad need not already be present in LEVEL01 for the commander
     * to use the matching ROBOTS.DAT leader record. */
    for (int group = 0; group < 32; ++group) {
        if (Z_GroupType(level.native_data, group, 0) != type - MT_UNITS) continue;
        mo->z.robot = (uint16_t)(Z_GroupRobot(level.native_data, group, 0) + 1);
        break;
    }
    return mo;
}
static mobj_t *first_building(int team) {
    mobj_t *best = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->z.building && !mo->remove && (team < 0 || mo->team == team) &&
            (!best || mo->z.building < best->z.building)) best = mo;
    }
    return best;
}
static ivec2_t aim_of(const mobj_t *b) {
    static const ivec2_t offsets[] = {[0] = {31, 28}, [1] = {32, 60}, [4] = {40, 48}, [8] = {23, 9}};
    return ivec2_add(Z_BuildingOrigin(b), offsets[b->native_type_id]);
}
static void put(mobj_t *mo, ivec2_t pixel) {
    fixed2_t centre;
    Z_UnitCentre(level.native_data, Z_UnitType(mo), pixel, &centre);
    mo->core.position = fixed3_from_fixed2(centre, 0);
}
static int total_grenades(int squad) {
    int sum = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && !mo->remove && mo->z.squad == squad) sum += mo->z.grenades;
    }
    return sum;
}

static int test_range_rule(void) {
    RtsGameModel *model = load();
    if (!model) return fail("range load");
    mobj_t *grunt = robot(MT_UNIT_GRUNT, 0, (ivec2_t){400, 400}, 201, UINT8_MAX, 1);
    if (!grunt) return fail("range fixture");
    ivec2_t at = Z_AITopLeft(grunt);
    /* 0x75285: root of the squared 16-pixel cells, times four, below 2 * (120 >> 3). */
    static const struct { int dx; bool in; } cases[] = {
        {127, true}, {128, false}, {-112, true}, {-113, false}, {0, true}};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        ivec2_t point = {at.x - cases[i].dx, at.y};
        if (Z_PointInRange(grunt, point) != cases[i].in) return fail("throw range boundary of the 16-pixel root rule");
    }
    if (Z_PointInRange(grunt, (ivec2_t){at.x - 96, at.y - 96}) || !Z_PointInRange(grunt, (ivec2_t){at.x + 80, at.y - 80}))
        return fail("diagonal throw range");
    /* 0x7bf85: the no-grenade move stops at squared distance <= (range byte * 8)^2. */
    if (!Z_PointMoveDone(grunt, (ivec2_t){at.x + 120, at.y}) || Z_PointMoveDone(grunt, (ivec2_t){at.x + 121, at.y}) ||
        !Z_PointMoveDone(grunt, (ivec2_t){at.x + 72, at.y + 96}) || Z_PointMoveDone(grunt, (ivec2_t){at.x + 73, at.y + 96}))
        return fail("stop distance boundary is inclusive and squared");
    puts("PASS: z coordinate attack range and stop distance rules");
    rts_game_model_destroy(model);
    return 0;
}

static int test_attackable_point(void) {
    RtsGameModel *model = load();
    if (!model) return fail("attackable load");
    mobj_t *building = first_building(-1);
    if (!building) return fail("building fixture");
    if (!Z_PointAttackable(aim_of(building))) return fail("terrain under a BUILD aim point is attackable (0x193f0)");
    zmap_t *map = level.native_data;
    ivec2_t aim = aim_of(building);
    map->terrain[(aim.y / Z_TILE) * Z_MAP_STRIDE + aim.x / Z_TILE] = 0;
    if (Z_PointAttackable(aim)) return fail("plain ground is not attackable");
    if (Z_PointAttackable((ivec2_t){-4, 10})) return fail("outside the map");
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 40, aim.y}, 202, UINT8_MAX, 2);
    if (!leader || Z_PointAttackOrder(leader, aim) || Z_PointActive(leader)) return fail("rejected point leaves no order");
    puts("PASS: z coordinate attack acceptance");
    rts_game_model_destroy(model);
    return 0;
}

static int test_leader_throw(void) {
    RtsGameModel *model = load();
    if (!model) return fail("leader throw load");
    mobj_t *building = first_building(-1);
    if (!building) return fail("building fixture");
    ivec2_t aim = aim_of(building);
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 40, aim.y}, 203, UINT8_MAX, 3);
    mobj_t *follower = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 44, aim.y + 16}, 203, 2, 4);
    if (!leader || !follower) return fail("leader fixture");
    int hp = building->hp, before = count_type(MT_GRENADE);
    if (!Z_PointAttackOrder(leader, aim) || leader->z.point_mode != 1 || leader->attack.target) return fail("order accepted");
    bool thrown = false;
    for (int t = 0; t < 120 && !thrown; ++t) {
        if (!tick(model, 1)) return fail("leader tick");
        thrown = count_type(MT_GRENADE) > before;
    }
    /* 0x753bb: the leader throws itself with no target object; one grenade. */
    if (!thrown || leader->z.grenades != 2 || follower->z.grenades != 4) return fail("the leader throws one of its own grenades");
    if (!tick(model, 60) || Z_PointActive(leader) || leader->z.grenades != 2 || follower->z.grenades != 4)
        return fail("the order completes after the leader's throw (0x79049, group target 0xff)");
    /* Within 48 pixels there is no scatter (0x64250), so the burst lands on the aim point. */
    if (building->hp >= hp) return fail("the grenade burst damages the building at the aim point");
    puts("PASS: z leader throws one grenade at a coordinate and completes");
    rts_game_model_destroy(model);
    return 0;
}

static int test_carrier_choice(void) {
    RtsGameModel *model = load();
    if (!model) return fail("carrier load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 40, aim.y}, 204, UINT8_MAX, 0);
    mobj_t *empty = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 44, aim.y}, 204, 1, 0);
    mobj_t *busy = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 44, aim.y + 16}, 204, 2, 5);
    mobj_t *second = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 44, aim.y - 16}, 204, 3, 2);
    mobj_t *third = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 40, aim.y - 32}, 204, 7, 1);
    if (!leader || !empty || !busy || !second || !third) return fail("carrier fixture");
    int total = total_grenades(204);
    if (!Z_PointAttackOrder(leader, aim) || leader->z.point_mode != 1) return fail("carrier order");
    P_MoveUnitTo(&level, busy, fixed2_add(fixed3_xy(busy->core.position), (fixed2_t){60 * FIXED_ONE, 0}));
    if (!P_HasMoveOrder(busy)) return fail("moving follower fixture");
    if (!tick(model, 1)) return fail("carrier tick");
    /* 0x7545c: the first slot in order holding grenades that is standing. */
    if (!second->z.point_throw || third->z.point_throw || empty->z.point_throw || busy->z.point_throw ||
        second->core.state_id != S_GRUNT_THROW)
        return fail("first standing grenade holder in slot order throws");
    if (!ivec2_equal(second->z.point, aim)) return fail("the carrier receives the point");
    if (!tick(model, 1) || !third->z.point_throw) return fail("the next tick picks the next free holder");
    if (!tick(model, 150)) return fail("carrier drain tick");
    /* The leader keeps waiting while a grenade remains in the group, even one
     * nobody standing can throw (0x7a776 sum, 0x75411 wait). */
    if (second->z.grenades || third->z.grenades || empty->z.grenades || busy->z.grenades != 5 ||
        leader->z.point_mode != 1 || total_grenades(204) != 5 || total - total_grenades(204) != 3)
        return fail("carriers throw their grenades one by one; the moving holder is skipped");
    P_ClearMove(busy);
    if (!tick(model, 300) || leader->z.point_mode || busy->z.grenades)
        return fail("the order ends when the group holds no grenade");
    puts("PASS: z grenade carrier choice and grenade consumption");
    rts_game_model_destroy(model);
    return 0;
}

static int test_approach(void) {
    RtsGameModel *model = load();
    if (!model) return fail("approach load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x + 300, aim.y}, 205, UINT8_MAX, 2);
    if (!leader) return fail("approach fixture");
    int before = count_type(MT_GRENADE);
    if (!Z_PointAttackOrder(leader, aim)) return fail("out-of-range order accepted");
    if (!tick(model, 2) || !P_HasMoveOrder(leader) || leader->z.grenades != 2) return fail("out of range: approach first, no throw");
    ivec2_t start = Z_AITopLeft(leader);
    bool thrown = false;
    for (int t = 0; t < 900 && !thrown; ++t) {
        tick(model, 1);
        thrown = count_type(MT_GRENADE) > before;
    }
    if (!thrown) return fail("the leader reaches range and throws");
    ivec2_t at = Z_AITopLeft(leader);
    if (at.x >= start.x - 100 || !Z_PointInRange(leader, aim) || P_HasMoveOrder(leader))
        return fail("the throw starts only inside the range rule and the unit stops");
    puts("PASS: z coordinate attack approaches before throwing");
    rts_game_model_destroy(model);
    return 0;
}

static int test_unreachable_point(void) {
    RtsGameModel *model = load();
    if (!model) return fail("unreachable point load");
    mobj_t *building = first_building(-1);
    if (!building) return fail("unreachable building fixture");
    ivec2_t aim = aim_of(building);
    int wall = aim.x / Z_TILE + 10;
    if (wall >= level.width) return fail("unreachable wall outside the map");
    for (int y = 0; y < level.height; ++y) level.blocked[L_Index(&level, wall, y)] = 1;
    P_NavFree(&level);
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x + 300, aim.y}, 205, UINT8_MAX, 2);
    int hp = building->hp, before = count_type(MT_GRENADE);
    if (!leader || !Z_PointAttackOrder(leader, aim)) return fail("unreachable order setup");
    for (int t = 0; t < 900 && Z_PointActive(leader); ++t) {
        if (!tick(model, 1) || count_type(MT_GRENADE) != before)
            return fail("unreachable target must never receive a grenade");
    }
    if (Z_PointActive(leader) || P_HasMoveOrder(leader) || Z_PointInRange(leader, aim) ||
        leader->z.grenades != 2 || building->hp != hp)
        return fail("a failed approach retires the order without spending ammunition or dealing damage");
    puts("PASS: z unreachable coordinate attack retires without throwing");
    rts_game_model_destroy(model);
    return 0;
}

static int test_no_grenade_move(void) {
    RtsGameModel *model = load();
    if (!model) return fail("move load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x + 300, aim.y}, 206, UINT8_MAX, 0);
    if (!leader) return fail("move fixture");
    int before = count_type(MT_GRENADE);
    if (!Z_PointAttackOrder(leader, aim) || leader->z.point_mode != 2) return fail("0x7cb93 rewrites to a ranged move");
    bool moved = false;
    for (int t = 0; t < 900 && leader->z.point_mode; ++t) { tick(model, 1); moved |= P_HasMoveOrder(leader); }
    if (!moved || leader->z.point_mode || P_HasMoveOrder(leader) || !Z_PointMoveDone(leader, aim) ||
        count_type(MT_GRENADE) != before)
        return fail("stops within weapon range and throws nothing");
    ivec2_t at = Z_AITopLeft(leader);
    int64_t dx = at.x - aim.x, dy = at.y - aim.y;
    if (dx * dx + dy * dy <= 100 * 100 || dx * dx + dy * dy > 120 * 120)
        return fail("the move ends at weapon range, not at the point");
    puts("PASS: z grenade-less squad moves to range and stops");
    rts_game_model_destroy(model);
    return 0;
}

static int test_tough(void) {
    RtsGameModel *model = load();
    if (!model) return fail("tough load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    mobj_t *tough = robot(MT_UNIT_TOUGH, 0, (ivec2_t){aim.x - 60, aim.y}, 207, UINT8_MAX, 0);
    if (!tough) return fail("tough fixture");
    if (!Z_PointAttackOrder(tough, aim) || tough->z.point_mode != 1) return fail("a Tough takes the order without grenades");
    int seen = 0, shells = 0;
    for (int t = 0; t < 400 && tough->z.point_mode; ++t) {
        tick(model, 1);
        int now = count_type(MT_SHELL);
        if (now > seen) shells += now - seen;
        seen = now;
    }
    if (tough->z.point_mode || shells != 2 || count_type(MT_GRENADE)) return fail("action 0x13 fires two launcher shells and ends");
    puts("PASS: z Tough launcher fires twice at a coordinate");
    rts_game_model_destroy(model);
    return 0;
}

static int test_pyro_line(void) {
    static zmap_t map;
    ivec2_t origin = {0, 0}, east = {56, 0}, south = {0, 40};
    map.terrain[0] = 16;
    if (!Z_PyroLineClear(&map, origin, (ivec2_t){7, 7}, false) ||
        !Z_PyroLineClear(&map, origin, east, false) || Z_PyroLineClear(&map, origin, south, false))
        return fail("point ray checks the stepped cells, swapping endpoints at equal x");
    map.terrain[0] = 0;
    map.terrain[3 * Z_MAP_STRIDE] = 16;
    map.terrain[2] = 16;
    if (!Z_PyroLineClear(&map, origin, south, false) || Z_PyroLineClear(&map, origin, east, false) ||
        !Z_PyroLineClear(&map, origin, east, true))
        return fail("BUILD height table admits the intervening building cell");
    map.terrain[2] = 1;
    if (Z_PyroLineClear(&map, origin, east, true)) return fail("a cliff blocks even a BUILD point ray");
    puts("PASS: z Pyro point ray and BUILD height table");
    return 0;
}

static int test_pyro_spots(void) {
    RtsGameModel *model = load();
    if (!model) return fail("Pyro terrain load");
    zmap_t *map = level.native_data;
    ivec2_t point = {400, 400}, aim;
    mobj_t *pyro = robot(MT_UNIT_PYRO, 0, (ivec2_t){360, 400}, 216, UINT8_MAX, 0);
    if (!pyro || Z_PointBuilding(point, false) || Z_PointBridge(point)) return fail("Pyro terrain fixture");
    int cell = 25 * Z_MAP_STRIDE + 25;
    map->terrain[cell] = 1;
    if (Z_PointAttackOrder(pyro, point)) return fail("a grenade-only point requires grenades");
    pyro->z.grenades = 1;
    if (!Z_PointAttackOrder(pyro, point) || !tick(model, 1) || !pyro->z.point_throw ||
        Z_PyroPointActive(pyro)) return fail("terrain class 2 takes the grenade path");
    if (!tick(model, 50) || pyro->z.grenades || Z_PointActive(pyro)) return fail("Pyro finishes the grenade order");

    /* 0x14a930: the first candidate is -16,-16, the last is +24,+24. */
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) map->terrain[cell + y * Z_MAP_STRIDE + x] = 0;
    map->terrain[cell] = 59;
    if (!Z_PointAttackOrder(pyro, point) || !Z_PyroAim(pyro, &aim) || !ivec2_equal(aim, point))
        return fail("Pyro-only terrain accepts the original point");
    mobj_t *fire = P_SpawnMobj(fixed3_from_fixed2(fixed2_from_cell((ivec2_t){25, 25}), 0), MT_GROUND_FIRE);
    if (!fire) return fail("existing fire fixture");
    map->terrain[cell - Z_MAP_STRIDE - 1] = 59;
    /* Three eight-pixel aims in the northwest tile are clear. A blocked
     * first pick (7 or 30) starts the row-major search at index zero. */
    static const struct { uint16_t before, after; ivec2_t aim; } picks[] = {
        {0x0401, 0x0c02, {392, 384}}, {0x1301, 0x3080, {384, 392}},
        {0x1001, 0x3400, {384, 384}}, {0x4201, 0xd68b, {384, 384}}
    };
    for (size_t i = 0; i < sizeof(picks) / sizeof(*picks); ++i) {
        map->combat_seed = picks[i].before;
        if (!Z_PyroAim(pyro, &aim) || !ivec2_equal(aim, picks[i].aim) || map->combat_seed != picks[i].after)
            return fail("existing fire redirects to a clear grid point with one draw");
    }
    map->terrain[cell - Z_MAP_STRIDE - 1] = 0;
    if (Z_PyroAim(pyro, &aim)) return fail("fire covers every valid position");
    puts("PASS: z Pyro terrain classes, fire exclusion and fallback search");
    rts_game_model_destroy(model);
    return 0;
}

static int test_pyro_burst(void) {
    RtsGameModel *model = load();
    if (!model) return fail("Pyro burst load");
    mobj_t *building = first_building(-1);
    if (!building) return fail("Pyro building");
    ivec2_t point = aim_of(building);
    mobj_t *pyro = robot(MT_UNIT_PYRO, 0, (ivec2_t){point.x - 40, point.y}, 216, UINT8_MAX, 2);
    if (!pyro || !Z_PointAttackOrder(pyro, point) || !tick(model, 1)) return fail("Pyro attack BUILD");
    uint32_t id = pyro->id, target = building->id;
    int hp = building->hp;
    if (!Z_PyroPointActive(pyro) || pyro->attack.target || pyro->z.grenades != 2 || !count_type(MT_PYRO_PROJECTILE))
        return fail("class 3 uses a travelling flame even with grenades");
    mobj_t invalid = *pyro;
    invalid.z.point_shots = 1;
    if (Z_PointPhaseValid(&invalid)) return fail("Pyro cannot own a Tough shot counter");
    uint32_t hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
    if (!G_SaveGameBlob(&save, &size, "Point flame", &app, rts_game_model_ai(model), &hud))
        return fail("save during flame flight");
    if (!tick(model, 65) || building->hp >= hp || pyro->z.grenades != 2 || !Z_PyroPointActive(pyro))
        return fail("repeated fire damages the live building without spending grenades");
    uint32_t after = G_Consistency();
    if (!G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud) || G_Consistency() != hash)
        return fail("load Pyro attack during flame flight");
    free(save);
    pyro = P_MobjById(id);
    building = P_MobjById(target);
    if (!pyro || !building || !tick(model, 65) || G_Consistency() != after)
        return fail("saved Pyro burst replays deterministically");
    /* A live BUILD wins even when a destroyed bridge covers the same pixel. */
    zmap_t *map = level.native_data;
    mobj_t *bridge = P_SpawnMobj(building->core.position, MT_BRIDGE);
    if (!bridge) return fail("overlapping bridge");
    bridge->z.bridge = Z_BRIDGES;
    bridge->hp = 0;
    map->bridges[Z_BRIDGES - 1].bounds = (irect_t){point.x, point.y, 16, 16};
    ivec2_t aim;
    if (Z_PointBridge(point) != bridge || !Z_PyroAim(pyro, &aim) || !ivec2_equal(aim, point))
        return fail("live BUILD precedes destroyed bridge");
    building->hp = 0;
    if (Z_PyroAim(pyro, &aim)) return fail("destroyed bridge and BUILD block fallback fire");
    P_RemoveMobj(bridge);
    if (!tick(model, 20) || Z_PointActive(pyro)) return fail("destroyed BUILD retires the flame cycle");
    puts("PASS: z Pyro ground attack damages a BUILD, replays and retires");
    rts_game_model_destroy(model);
    return 0;
}

static int test_save_mid_order(void) {
    RtsGameModel *model = load();
    if (!model) return fail("save load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    mobj_t *leader = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 60, aim.y}, 208, UINT8_MAX, 0);
    mobj_t *a = robot(MT_UNIT_GRUNT, 0, (ivec2_t){aim.x - 80, aim.y}, 208, 1, 3);
    if (!leader || !a) return fail("save fixture");
    mobj_t invalid = *leader;
    invalid.z.point_phase = 1;
    if (Z_PointPhaseValid(&invalid)) return fail("orphaned point phase");
    invalid.z.point_phase = 0;
    invalid.z.point_shots = 1;
    if (Z_PointPhaseValid(&invalid)) return fail("orphaned point shots");
    uint32_t leader_id = leader->id, a_id = a->id;
    if (!Z_PointAttackOrder(leader, aim) || !tick(model, 2)) return fail("save order");
    a = P_MobjById(a_id);
    if (!a->z.point_throw) return fail("carrier mid-throw before saving");
    uint32_t hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
    if (!G_SaveGameBlob(&save, &size, "Point", &app, rts_game_model_ai(model), &hud) ||
        !G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud)) return fail("save and load mid-order");
    leader = P_MobjById(leader_id); a = P_MobjById(a_id);
    if (!leader || !a || leader->z.point_mode != 1 || !ivec2_equal(leader->z.point, aim) || !a->z.point_throw ||
        !ivec2_equal(a->z.point, aim) || G_Consistency() != hash)
        return fail("point, provenance and hash survive the save");
    if (!tick(model, 200) || Z_PointActive(P_MobjById(leader_id)) || P_MobjById(a_id)->z.grenades != 0)
        return fail("the restored order finishes the same way");
    /* A malformed saved order is rejected. */
    P_MobjById(leader_id)->z.point_mode = 9;
    free(save); save = NULL;
    if (!G_SaveGameBlob(&save, &size, "Bad point", &app, rts_game_model_ai(model), &hud)) return fail("save malformed order");
    if (G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud)) return fail("malformed saved order is rejected");
    free(save);
    puts("PASS: z coordinate attack survives save and load");
    rts_game_model_destroy(model);
    return 0;
}

/* Commander task 6: a CPU group in a human territory with a human unit near its flag. */
static zaitask_t *task_of(const mobj_t *mo) {
    zmap_t *map = level.native_data;
    for (int i = 0; i < Z_AI_TASKS; ++i) if (map->ai.tasks[i].unit == mo->id) return &map->ai.tasks[i];
    return NULL;
}
static void think(int tics) {
    leveltime += tics;
    mobjlist_t list = P_ListMobjs();
    G_AiInterface()->tactics(&level, 1, list.items, list.count);
    P_FreeMobjList(&list);
}
static int territory_of(const mobj_t *b) {
    return Z_AITerritory(level.native_data, (fixed2_t){Z_BuildingOrigin(b).x * (FIXED_ONE / Z_TILE),
                                                         Z_BuildingOrigin(b).y * (FIXED_ONE / Z_TILE)});
}

static int task_six(int type, bool destroy_first) {
    RtsGameModel *model = load();
    if (!model) return fail("task 6 load");
    P_AiSetFeatures(rts_game_model_ai(model), 0);
    zmap_t *map = level.native_data;
    mobj_t *building = first_building(-1);
    int t = territory_of(building);
    if (t < 0) return fail("building territory");
    mobj_t *first = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->z.building && !mo->remove && territory_of(mo) == t &&
            (!first || mo->z.building < first->z.building)) first = mo;
    }
    if (destroy_first) { first->hp = 0; first->traits &= ~MF_SELECTABLE; }
    map->territories[t].importance = 200;
    ivec2_t flag = ivec2_scale(map->territories[t].flag, Z_TILE);
    mobj_t *lead = robot(type, 1, (ivec2_t){flag.x + 24, flag.y + 8}, 209, UINT8_MAX,
                         type == MT_UNIT_PYRO ? 0 : 2);
    mobj_t *human = robot(MT_UNIT_GRUNT, 0, (ivec2_t){flag.x + 64, flag.y - 64}, 210, UINT8_MAX, 0);
    if (!lead || !human) return fail("task 6 fixture");
    /* Start inside the no-scatter radius so the hit tests the BUILD aim. */
    ivec2_t aim = aim_of(first);
    put(lead, (ivec2_t){aim.x - 40, aim.y});
    map->computer.intelligence = 127;
    map->computer.allocation = 0;
    think(0);
    map->territories[t].team = 0;
    map->ai.territories[t].owner = 0;
    map->ai.territories[t].flags &= ~3;
    zaitask_t *task = task_of(lead);
    if (!task) return fail("task for the squad");
    task->task = 3;
    task->target = task->destination = (int16_t)t;
    task->current = (int16_t)t;
    task->flags |= 8 | 16;
    task->pending = false;
    map->ai.delay = 0;
    think(1);
    task = task_of(lead);
    if (!task || task->task != 6 || task->pending || task->point)
        return fail("task 6 is set and its command was delivered (execute_at is now, intelligence 127)");
    if (lead->z.point_mode != 1 || !ivec2_equal(lead->z.point, aim))
        return fail("task 6 aims at the first BUILD record's descriptor point, destroyed or live");
    /* A sighting triggers the order. The unit then leaves the flag so
     * automatic targeting cannot interrupt the coordinate attack. */
    put(human, (ivec2_t){aim.x + 400, aim.y});
    int hp = first->hp, before = count_type(MT_GRENADE);
    if (type == MT_UNIT_PYRO) {
        if (!tick(model, 1) || !Z_PyroPointActive(lead) || !count_type(MT_PYRO_PROJECTILE) ||
            !tick(model, 50) || first->hp >= hp || lead->z.grenades || count_type(MT_GRENADE) != before)
            return fail("task 6 damages a BUILD with a grenade-less Pyro squad");
        puts("PASS: z task 6 launches a Pyro burst at the first BUILD record");
        rts_game_model_destroy(model);
        return 0;
    }
    bool thrown = false;
    for (int step = 0; step < 120; ++step) {
        if (!tick(model, 1)) return fail("tick task 6 point order");
        thrown |= count_type(MT_GRENADE) > before;
        if (thrown && !Z_PointActive(lead) && count_type(MT_GRENADE) == before) break;
    }
    if (!thrown || count_type(MT_GRENADE) != before || lead->z.grenades != 1 || Z_PointActive(lead) ||
        (destroy_first ? first->hp != 0 : first->hp >= hp))
        return fail("task 6 throws once, damages a live BUILD and completes on either record");
    /* Capture retires the task (0x99818). */
    task = task_of(lead);
    map->territories[t].team = 1;
    map->ai.territories[t].owner = 1;
    map->ai.delay = 0;
    think(1);
    if (task->task == 6 || task->task == 1 || task->task == 3) return fail("capturing the destination retires task 6");
    printf("PASS: z task 6 %s first BUILD record\n", destroy_first ? "destroyed" : "live");
    rts_game_model_destroy(model);
    return 0;
}

static int task_six_filters(void) {
    RtsGameModel *model = load();
    if (!model) return fail("task 6 filter load");
    zmap_t *map = level.native_data;
    mobj_t *building = first_building(-1);
    int t = territory_of(building);
    map->territories[t].importance = 200;
    ivec2_t flag = ivec2_scale(map->territories[t].flag, Z_TILE);
    mobj_t *lead = robot(MT_UNIT_GRUNT, 1, (ivec2_t){flag.x + 24, flag.y + 8}, 211, UINT8_MAX, 0);
    mobj_t *human = robot(MT_UNIT_GRUNT, 0, (ivec2_t){flag.x + 64, flag.y - 64}, 212, UINT8_MAX, 0);
    if (!lead || !human) return fail("filter fixture");
    map->computer.allocation = 0;
    map->computer.intelligence = 127;
    think(0);
    map->territories[t].team = 0;
    map->ai.territories[t].owner = 0;
    map->ai.territories[t].flags &= ~3;
    zaitask_t *task = task_of(lead);
    task->task = 3; task->target = task->destination = task->current = (int16_t)t;
    task->flags |= 24; task->pending = false;
    map->ai.delay = 0;
    think(1);
    if (task->task == 6) return fail("a grenadier group with no grenades is not sent (0x9a89c)");
    lead->z.grenades = 1;
    put(human, (ivec2_t){flag.x + 65, flag.y});
    map->ai.delay = 0;
    think(1);
    if (task->task == 6) return fail("a human unit outside the 128-pixel square (inclusive) is ignored");
    put(human, (ivec2_t){flag.x + 64, flag.y + 64});
    map->ai.delay = 0;
    think(1);
    if (task->task != 6) return fail("a human unit on the inclusive boundary triggers task 6");
    puts("PASS: z task 6 grenade and sighting filters");
    rts_game_model_destroy(model);
    return 0;
}

/* 0x9a801 lets vehicle leaders through without a grenade sum; their command 5
 * is the vehicle branch (approach into reach, stop). */
static int task_six_tank(void) {
    RtsGameModel *model = load();
    if (!model) return fail("task 6 tank load");
    P_AiSetFeatures(rts_game_model_ai(model), 0);
    zmap_t *map = level.native_data;
    mobj_t *first = first_building(-1);
    int t = territory_of(first);
    if (t < 0) return fail("tank building territory");
    first = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->z.building && !mo->remove && territory_of(mo) == t &&
            (!first || mo->z.building < first->z.building)) first = mo;
    }
    map->territories[t].importance = 200;
    ivec2_t flag = ivec2_scale(map->territories[t].flag, Z_TILE);
    mobj_t *lead = robot(MT_UNIT_HEAVY_TANK, 1, (ivec2_t){flag.x + 24, flag.y + 8}, 0, UINT8_MAX, 0);
    mobj_t *human = robot(MT_UNIT_GRUNT, 0, (ivec2_t){flag.x + 64, flag.y - 64}, 214, UINT8_MAX, 0);
    if (!lead || !human) return fail("task 6 tank fixture");
    lead->z.driver = MT_UNIT_GRUNT - MT_UNITS + 1; /* An empty vehicle has no strength to commit. */
    lead->z.crew_count = 1;
    lead->z.crew[0].hp = mobjinfo[MT_UNIT_GRUNT].spawnhealth;
    lead->z.robot = human->z.robot;
    map->computer.intelligence = 127;
    map->computer.allocation = 0;
    think(0);
    map->territories[t].team = 0;
    map->ai.territories[t].owner = 0;
    map->ai.territories[t].flags &= ~3;
    zaitask_t *task = task_of(lead);
    if (!task) return fail("task for the tank");
    task->task = 3;
    task->target = task->destination = task->current = (int16_t)t;
    task->flags |= 8 | 16;
    task->pending = false;
    map->ai.delay = 0;
    think(1);
    task = task_of(lead);
    if (!task || task->task != 6) return fail("a tank leader needs no grenades for task 6 (0x9a801)");
    if (!ivec2_equal(lead->z.point, aim_of(first))) return fail("the tank's coordinate order carries the descriptor point");
    if (lead->z.point_mode != 3) return fail("the tank takes the vehicle branch");
    puts("PASS: z task 6 with a tank leader");
    rts_game_model_destroy(model);
    return 0;
}

/* Vehicles: command 5 on a point runs action 9 (0x57dd6); 0x764e8 only tests the
 * reach (0x591ca) and stops the unit. No shot is fired at the point. */
static int test_vehicle_reach(void) {
    RtsGameModel *model = load();
    if (!model) return fail("vehicle reach load");
    mobj_t *tank = robot(MT_UNIT_LIGHT_TANK, 0, (ivec2_t){400, 400}, 0, UINT8_MAX, 0);
    if (!tank) return fail("vehicle reach fixture");
    ivec2_t at = Z_AITopLeft(tank);
    if (!Z_PointReach(tank, (ivec2_t){at.x + 12 + 120, at.y + 8}) || Z_PointReach(tank, (ivec2_t){at.x + 12 + 121, at.y + 8}) ||
        !Z_PointReach(tank, (ivec2_t){at.x + 12 - 72, at.y + 8 + 96}) || Z_PointReach(tank, (ivec2_t){at.x + 12 - 73, at.y + 8 + 96}))
        return fail("0x591ca reach is inclusive, squared and measured from top-left + (12,8)");
    puts("PASS: z vehicle point reach boundary");
    rts_game_model_destroy(model);
    return 0;
}

static int test_vehicle_order(void) {
    RtsGameModel *model = load();
    if (!model) return fail("vehicle load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    int hp = building->hp;
    mobj_t *tank = robot(MT_UNIT_HEAVY_TANK, 0, (ivec2_t){aim.x + 300, aim.y}, 0, UINT8_MAX, 0);
    if (!tank) return fail("vehicle fixture");
    if (!Z_PointAttackOrder(tank, aim) || tank->z.point_mode != 3 || !P_HasMoveOrder(tank)) return fail("out of range: the vehicle is ordered to approach");
    int shells = 0, seen = 0;
    for (int t = 0; t < 1500 && tank->z.point_mode; ++t) {
        tick(model, 1);
        int now = count_type(MT_SHELL) + count_type(MT_GRENADE);
        if (now > seen) shells += now - seen;
        seen = now;
    }
    ivec2_t at = Z_AITopLeft(tank);
    int64_t dx = at.x + 12 - aim.x, dy = at.y + 8 - aim.y;
    if (tank->z.point_mode || P_HasMoveOrder(tank) || !Z_PointReach(tank, aim) || dx * dx + dy * dy < 100 * 100)
        return fail("the vehicle stops as soon as the point is in reach, not at the point");
    if (shells || building->hp != hp) return fail("a vehicle fires nothing at the point (0x764e8 only stops it)");
    /* Already deep inside the reach (five times the root below +4): no path is planned. */
    mobj_t *close = robot(MT_UNIT_LIGHT_TANK, 0, (ivec2_t){aim.x - 40, aim.y}, 0, UINT8_MAX, 0);
    if (!close || !Z_PointAttackOrder(close, aim) || P_HasMoveOrder(close) || close->z.point_mode != 3)
        return fail("0x7c906: a point well inside the range plans no path");
    if (!tick(model, 2) || close->z.point_mode) return fail("the order ends on the first reach test");
    /* Negative: unattackable terrain is rejected (0x7cb27), nothing is left behind. */
    zmap_t *map = level.native_data;
    map->terrain[(aim.y / Z_TILE) * Z_MAP_STRIDE + aim.x / Z_TILE] = 0;
    mobj_t *other = robot(MT_UNIT_LIGHT_TANK, 0, (ivec2_t){aim.x - 40, aim.y}, 0, UINT8_MAX, 0);
    if (!other || Z_PointAttackOrder(other, aim) || Z_PointActive(other)) return fail("plain ground is refused for a vehicle");
    puts("PASS: z vehicle point order approaches, stops in reach and fires nothing");
    rts_game_model_destroy(model);
    return 0;
}

static int test_vehicle_save(void) {
    RtsGameModel *model = load();
    if (!model) return fail("vehicle save load");
    mobj_t *building = first_building(-1);
    ivec2_t aim = aim_of(building);
    mobj_t *tank = robot(MT_UNIT_MED_TANK, 0, (ivec2_t){aim.x + 300, aim.y}, 0, UINT8_MAX, 0);
    if (!tank) return fail("vehicle save fixture");
    uint32_t id = tank->id;
    if (!Z_PointAttackOrder(tank, aim) || !tick(model, 5)) return fail("vehicle save order");
    uint32_t hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
    if (!G_SaveGameBlob(&save, &size, "Vehicle point", &app, rts_game_model_ai(model), &hud) ||
        !G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud)) return fail("vehicle save and load");
    tank = P_MobjById(id);
    if (!tank || tank->z.point_mode != 3 || !ivec2_equal(tank->z.point, aim) || G_Consistency() != hash)
        return fail("vehicle order and hash survive the save");
    if (!tick(model, 1500) || Z_PointActive(P_MobjById(id)) || !Z_PointReach(P_MobjById(id), aim))
        return fail("the restored vehicle order finishes in reach");
    /* A vehicle mode on a robot is malformed. */
    mobj_t *grunt = robot(MT_UNIT_GRUNT, 0, (ivec2_t){400, 400}, 213, UINT8_MAX, 0);
    grunt->z.point_mode = 3; grunt->z.point = aim;
    free(save); save = NULL;
    if (!G_SaveGameBlob(&save, &size, "Bad vehicle point", &app, rts_game_model_ai(model), &hud)) return fail("save malformed vehicle order");
    if (G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud)) return fail("a robot with vehicle mode is rejected");
    free(save);
    puts("PASS: z vehicle point order survives save and load");
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    return test_range_rule() || test_attackable_point() || test_leader_throw() || test_carrier_choice() ||
           test_approach() || test_unreachable_point() || test_no_grenade_move() || test_tough() || test_save_mid_order() ||
           test_pyro_line() || test_pyro_spots() || test_pyro_burst() ||
           test_vehicle_reach() || test_vehicle_order() || test_vehicle_save() ||
           task_six(MT_UNIT_GRUNT, false) || task_six(MT_UNIT_GRUNT, true) ||
           task_six(MT_UNIT_PYRO, false) || task_six_filters() || task_six_tank();
}
