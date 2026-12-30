#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *s) { return rts_fail("z projectile slots", s); }

static RtsGameModel *load(void) {
    RtsGameModel *m = rts_game_model_create();
    RtsGameModelConfig c = {.data_root = "data/Z"};
    if (m && rts_game_model_load(m, &c)) return m;
    rts_game_model_destroy(m);
    return NULL;
}

static bool tick(RtsGameModel *m) { return rts_tick(m, NULL); }

static mobj_t *unit(int type) {
    mobj_t *u = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){40, 40}), 0), (uint16_t)type);
    if (u) { Z_SetTeam(u, 0); u->traits &= ~MF_ATTACK; }
    return u;
}

static mobj_t *slot(int n) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *m = (mobj_t *)th;
        if (th->function == P_MobjThinker && !m->remove && m->z.flight_slot == n) return m;
    }
    return NULL;
}

static bool bullet_present(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && ((mobj_t *)th)->type_id == MT_BULLET) return true;
    return false;
}

static int count_flights(void) {
    int n = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *m = (mobj_t *)th;
        if (th->function == P_MobjThinker && !m->remove && m->z.flight_slot) ++n;
    }
    return n;
}

static bool launch(mobj_t *u, ivec2_t from, int dx, int dy) {
    return Z_LaunchFlame(u, from, (ivec2_t){from.x + dx, from.y + dy});
}

static mobj_t *fire_at(ivec2_t p) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *m = (mobj_t *)th;
        if (th->function != P_MobjThinker || m->remove || m->type_id != MT_GROUND_FIRE) continue;
        ivec2_t at = fixed2_cell(fixed2_scale(fixed3_xy(m->core.position), FIXED_FROM_INT(Z_TILE)));
        if (ivec2_equal(at, p)) return m;
    }
    return NULL;
}

static int test_capacity_reuse_validation(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load capacity fixture");
    mobj_t *pyro = unit(MT_UNIT_PYRO);
    if (!pyro) return fail("spawn Pyro");
    ivec2_t from = {40 * Z_TILE + 8, 40 * Z_TILE + 8};
    for (int i = 1; i <= Z_FLIGHT_SLOTS; i++) {
        if (!launch(pyro, from, 120 + i, 0)) return fail("launch flame into each slot");
        mobj_t *f = slot(i);
        if (!f || f->type_id != MT_PYRO_PROJECTILE || f->z.flame.major <= 0 ||
            f->z.flame.remaining != f->z.flame.major) return fail("slot and flame shape");
    }
    if (count_flights() != Z_FLIGHT_SLOTS) return fail("all 50 slots filled");
    uint32_t hash = G_Consistency();
    if (!launch(pyro, from, 200, 0) || count_flights() != Z_FLIGHT_SLOTS || G_Consistency() != hash)
        return fail("full pool rejects another flight without state change");
    mobj_t *grunt = unit(MT_UNIT_GRUNT), *jeep = unit(MT_UNIT_JEEP);
    if (!grunt || !jeep) return fail("spawn thrower and vehicle");
    jeep->core.position.x += FIXED_FROM_INT(3);
    Z_SetTeam(jeep, 1);
    grunt->z.grenades = 1;
    if (Z_ThrowAtPoint(grunt, (ivec2_t){from.x + 48, from.y}) ||
        !Z_Attack(grunt, &grunt->info->attack, jeep) || grunt->z.grenades != 1 ||
        count_flights() != Z_FLIGHT_SLOTS) return fail("rejected throws retain ammunition");
    if (bullet_present()) return fail("rejected throw fell through to regular shot");
    grunt->z.grenades = 0;
    if (!Z_Attack(grunt, &grunt->info->attack, jeep) || !bullet_present())
        return fail("ordinary shot uses separate bullet pool");
    mobj_t *old = slot(3);
    if (!old) return fail("find slot three");
    P_RemoveMobj(old);
    mobj_t *tough = unit(MT_UNIT_TOUGH);
    if (!tough || !Z_ShellAtPoint(tough, (ivec2_t){from.x + 150, from.y + 20}))
        return fail("launch Tough shell after release");
    mobj_t *shell = slot(3);
    if (!shell || shell->type_id != MT_SHELL || shell->z.water.major <= 0 ||
        shell->z.water.remaining <= 0) return fail("shell reuses slot three with valid flight state");
    mobj_t *objects[Z_FLIGHT_SLOTS];
    const int n = Z_FLIGHT_SLOTS;
    for (int i = 0; i < n; ++i) {
        objects[i] = slot(i + 1);
        if (!objects[i]) return fail("every slot is occupied");
    }
    if (!G_SavedObjectsValid(objects, n)) return fail("valid unique slots pass save checks");
    hash = G_Consistency();
    mobj_t *later = slot(4);
    if (!later) return fail("find slot four");
    uint8_t original = shell->z.flight_slot;
    shell->z.flight_slot = later->z.flight_slot;
    if (G_SavedObjectsValid(objects, n) || G_Consistency() == hash) return fail("duplicate slot rejected and hashed");
    shell->z.flight_slot = 0;
    if (G_SavedObjectsValid(objects, n)) return fail("zero slot rejected");
    shell->z.flight_slot = Z_FLIGHT_SLOTS + 1;
    if (G_SavedObjectsValid(objects, n)) return fail("out-of-range slot rejected");
    shell->z.flight_slot = original;
    pyro->z.flight_slot = 1;
    if (G_SavedObjectsValid(&pyro, 1)) return fail("unrelated object cannot own a flight slot");
    pyro->z.flight_slot = 0;
    rts_game_model_destroy(m);
    return 0;
}

static int test_save_resume(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load save fixture");
    mobj_t *pyro = unit(MT_UNIT_PYRO);
    ivec2_t from = {40 * Z_TILE + 8, 40 * Z_TILE + 8};
    if (!pyro || !launch(pyro, from, 100, 20) || !tick(m)) return fail("launch and advance flame");
    mobj_t *f = slot(1);
    if (!f || f->z.flame.remaining <= 0 || f->z.flame.remaining >= f->z.flame.major)
        return fail("flame remains in flight after advancing");
    uint32_t id = f->id, hash = G_Consistency(); int remaining = f->z.flame.remaining;
    fixed3_t position = f->core.position;
    app_t app = {0}; hudtext_t hud = {0}; void *blob = NULL; size_t bytes = 0;
    if (!G_SaveGameBlob(&blob, &bytes, "Projectile slots", &app, rts_game_model_ai(m), &hud) ||
        !tick(m)) return fail("save and advance midflight");
    uint32_t expected = G_Consistency();
    if (!G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud)) return fail("load midflight");
    free(blob); f = P_MobjById(id);
    if (!f || f->z.flight_slot != 1 || f->z.flame.remaining != remaining ||
        memcmp(&f->core.position, &position, sizeof(position)) || G_Consistency() != hash)
        return fail("restore slot and exact flight progress");
    if (!tick(m) || G_Consistency() != expected) return fail("resumed flight diverged");
    f = P_MobjById(id);
    if (!f || f->remove || f->z.flight_slot != 1 || f->z.flame.remaining >= remaining)
        return fail("resumed flight advances");
    rts_game_model_destroy(m);
    return 0;
}

static int test_ground_fire_slots(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load ground fire pool");
    mobj_t *pyro = unit(MT_UNIT_PYRO), *release = NULL, *last = NULL;
    int first = Z_FreeObjectSlot();
    if (!pyro || !first) return fail("initial free effect slot");
    for (int n; (n = Z_FreeObjectSlot()) != 0;) {
        mobj_t *object = unit(MT_DESERT_HOUSE);
        if (!object) return fail("fill effect pool with placed objects");
        object->z.object_slot = (uint8_t)n;
        if (n == first) release = object;
        if (n == Z_OBJECT_SLOTS) last = object;
    }
    if (first != 72 || !release || !last || Z_FreeObjectSlot()) return fail("fill LEVEL01 slots 72 through 200");
    zmap_t *map = level.native_data;
    ivec2_t from = {40 * Z_TILE + 8, 40 * Z_TILE + 8}, origin = {from.x - 1, from.y - 3};
    /* Start the captured impact with no intervening water event draws. */
    map->water.count = 0;
    /* LEVEL20 ZED.EXE, 0x595e6 to 0x59677. The third impact starts
     * from the original seed with both slots 72 and 200 available. */
    static const struct {
        uint16_t seed;
        uint8_t sprite, next_free;
    } results[] = {{0xfa2f, 0, 0}, {0xf103, 71, 0}, {0xfa2f, 72, Z_OBJECT_SLOTS}};
    mobj_t *fire = NULL;
    /* A two-pixel shot moves one pixel on step 4201 and hits on 4202,
     * after the fire pass. A recycled slot still starts on frame zero. */
    leveltime = 60 * RTS_TICRATE;
    map->combat_seed = 0x1234;
    for (size_t pass = 0; pass < sizeof(results) / sizeof(*results); ++pass) {
        if (pass == 1) P_RemoveMobj(release);
        if (pass == 2) {
            P_RemoveMobj(fire);
            P_RemoveMobj(last);
            if (Z_FreeObjectSlot() != first) return fail("release ground fire slot");
            map->combat_seed = 0x1234;
        }
        if (!launch(pyro, from, 2, 0) || !slot(1)) return fail("launch at full or recycled effect pool");
        Z_RunProjectiles();
        fire = fire_at(origin);
        if (slot(1) || map->combat_seed != results[pass].seed)
            return fail("impact releases flight and consumes all three rolls");
        if (Z_FreeObjectSlot() != results[pass].next_free) return fail("next free slot after impact");
        if (!results[pass].sprite) {
            if (fire) return fail("full effect table refuses ground fire");
        } else if (!fire || fire->z.object_slot != first || fire->z.fire.sprite != results[pass].sprite)
            return fail("recycle first effect slot for fire");
        else if (fire->z.fire.native_step != 4202 || fire->z.fire.frame != 0)
            return fail("new fire ages only after its late impact step");
    }
    mobj_t *pair[] = {pyro, fire};
    if (!G_SavedObjectsValid(pair, 2)) return fail("valid flame effect slot");
    pyro->z.object_slot = fire->z.object_slot;
    if (G_SavedObjectsValid(pair, 2)) return fail("duplicate effect slot in save");
    pyro->z.object_slot = 0;
    fire->z.object_slot = 0;
    if (G_SavedObjectsValid(pair, 2)) return fail("missing ground fire slot in save");
    fire->z.object_slot = Z_OBJECT_SLOTS + 1;
    if (G_SavedObjectsValid(pair, 2)) return fail("out-of-range ground fire slot in save");
    fire->z.object_slot = (uint8_t)first;
    rts_game_model_destroy(m);
    return 0;
}

static int test_truck_spray(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load Fire Truck reaction");
    zmap_t *map = level.native_data;
    mobj_t *truck = unit(MT_UNIT_FIRE_TRUCK), *west = unit(MT_UNIT_GRUNT);
    fixed2_t at;
    if (!truck || !west || !Z_UnitCentre(map, Z_UnitType(truck), (ivec2_t){304,1616}, &at))
        return fail("place Fire Truck at LEVEL20 probe origin");
    truck->core.position = fixed3_from_fixed2(at, 0);
    truck->core.angle = P_PointToAngle(-FIXED_ONE, 0);
    west->core.position = fixed3_from_fixed2((fixed2_t){at.x - 6 * FIXED_ONE, at.y}, 0);
    Z_SetTeam(west, 1);
    if (!Z_Attack(truck, &truck->info->attack, west) || !slot(1)) return fail("aim the nozzle west");
    P_RemoveMobj(slot(1));
    for (int y = 98; y <= 103; ++y)
        for (int x = 17; x <= 22; ++x) map->terrain[y * Z_MAP_STRIDE + x] = 0;
    ivec2_t p = Z_AITopLeft(truck);
    mobj_t *fire = P_SpawnMobj(fixed3_from_fixed2(fixed2_scale(fixed2_from_cell(p),
        FIXED_ONE / Z_TILE), 0), MT_GROUND_FIRE);
    if (!fire) return fail("place fire under truck");
    fire->z.object_slot = (uint8_t)Z_FreeObjectSlot();
    fire->z.fire = (zfire_t){.damage = 20, .sprite = 71, .lifetime = 6, .frame = 3, .frame_count = 4};
    fire->team = 1;
    int hp = truck->hp;
    if (!tick(m) || truck->hp != hp || count_flights()) return fail("flame arms the next vehicle update");
    if (!tick(m)) return fail("advance truck spray");
    if (count_flights() != 4 || truck->z.spray != 2 || truck->z.next_nozzle != 1)
        return fail("first two native updates launch two water pairs");
    uint32_t partial = G_Consistency();
    truck->z.spray = 5;
    if (G_SavedObjectValid(truck) || G_Consistency() == partial) return fail("invalid spray count");
    truck->z.spray = 2;
    truck->z.next_nozzle = 8;
    if (G_SavedObjectValid(truck) || G_Consistency() == partial) return fail("invalid nozzle bearing");
    truck->z.next_nozzle = 1;
    app_t app = {0}; hudtext_t hud = {0}; void *blob = NULL; size_t bytes = 0;
    if (!G_SaveGameBlob(&blob, &bytes, "Rotating spray", &app, rts_game_model_ai(m), &hud) ||
        !tick(m)) return fail("save and advance half-complete spray");
    uint32_t hash = G_Consistency();
    if (!G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud)) return fail("restore truck spray");
    free(blob);
    if (!tick(m) || G_Consistency() != hash) return fail("spray diverged on reload");

    /* DOSBox-X LEVEL20 supplied a west-facing hull and nozzle at (304,1616). */
    static const ivec2_t starts[] = {{300,1605},{307,1601},{317,1604},{322,1609}};
    static const ivec2_t aims[] = {{290,1595},{307,1591},{327,1594},{332,1609}};
    int n = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *shot = (mobj_t *)th;
        if (th->function != P_MobjThinker || shot->type_id != MT_WATER) continue;
        if (n >= 8 || !ivec2_equal(shot->z.water.start, starts[n / 2]) ||
            !fixed2_equal(shot->movement.goal, fixed2_scale(fixed2_from_cell(aims[n / 2]), FIXED_ONE / Z_TILE)) ||
            shot->attack.target || shot->missile.damage != 10)
            return fail("spray origin, aim or projectile metadata");
        ++n;
    }
    if (n != 8) return fail("four paired sprays then stop");
    rts_game_model_destroy(m);
    return 0;
}

static int test_fire_resume(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load native fire save fixture");
    mobj_t *victim = unit(MT_UNIT_GRUNT);
    if (!victim) return fail("spawn ground fire victim");
    ivec2_t origin = Z_AITopLeft(victim);
    mobj_t *fire = P_SpawnMobj(fixed3_from_fixed2(fixed2_scale(fixed2_from_cell(origin),
        FIXED_ONE / Z_TILE), 0), MT_GROUND_FIRE);
    if (!fire) return fail("spawn ground fire");
    int fire_slot = Z_FreeObjectSlot();
    fire->z.object_slot = (uint8_t)fire_slot;
    fire->z.fire = (zfire_t){.damage = 1, .sprite = 71, .lifetime = 0, .frame = 2,
                           .frame_count = 4};
    Z_SetTeam(fire, 1);
    uint32_t fire_id = fire->id, victim_id = victim->id;
    int before_hp = victim->hp;
    Z_AdvanceGroundFire(fire, 3);
    if (fire->z.fire.frame != 3 || victim->hp != before_hp) return fail("park before the fire pulse");

    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t len = 0;
    uint32_t before_hash = G_Consistency();
    if (!G_SaveGameBlob(&save, &len, "Before fire pulse", &app, rts_game_model_ai(m), &hud))
        return fail("save ground fire before pulse");
    Z_AdvanceGroundFire(fire, 4);
    if (!fire->remove || victim->hp >= before_hp || Z_FreeObjectSlot() != fire_slot)
        return fail("last pulse damages and releases the fire slot");
    uint32_t after_hash = G_Consistency();
    if (!G_LoadGameBlob(save, len, &app, rts_game_model_ai(m), &hud))
        return fail("restore ground fire before pulse");
    free(save);
    fire = P_MobjById(fire_id);
    if (!fire || fire->z.object_slot != fire_slot || G_Consistency() != before_hash)
        return fail("restore fire phase and occupied slot");
    Z_AdvanceGroundFire(fire, 4);
    if (!fire->remove || G_Consistency() != after_hash || Z_FreeObjectSlot() != fire_slot)
        return fail("resumed last pulse diverged");
    save = NULL;
    if (!G_SaveGameBlob(&save, &len, "After fire pulse", &app, rts_game_model_ai(m), &hud) ||
        !G_LoadGameBlob(save, len, &app, rts_game_model_ai(m), &hud))
        return fail("restore spent ground fire");
    free(save);
    if (P_MobjById(fire_id) || !P_MobjById(victim_id) ||
        G_Consistency() != after_hash || Z_FreeObjectSlot() != fire_slot)
        return fail("saved spent fire must retain its damage without reclaiming a slot");
    rts_game_model_destroy(m);
    return 0;
}

static int test_truck_interruptions(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load interrupted spray");
    mobj_t *truck = unit(MT_UNIT_FIRE_TRUCK), *pyro = unit(MT_UNIT_PYRO);
    if (!truck || !pyro) return fail("place fresh truck");
    ivec2_t origin = Z_AITopLeft(truck);
    mobj_t *fire = P_SpawnMobj(fixed3_from_fixed2(fixed2_scale(fixed2_from_cell(origin),
        FIXED_ONE / Z_TILE), 0), MT_GROUND_FIRE);
    if (!fire) return fail("place second fire");
    fire->z.object_slot = (uint8_t)Z_FreeObjectSlot();
    fire->z.fire = (zfire_t){.damage = 20, .sprite = 71, .lifetime = 127, .frame = 3, .frame_count = 4};
    fire->team = truck->team;
    Z_AdvanceGroundFire(fire, 2);
    if (truck->z.spray) return fail("friendly flame cannot start the spray");
    fire->team = 1;
    Z_AdvanceGroundFire(fire, 10);
    if (truck->z.spray != 4 || truck->z.next_nozzle) return fail("fresh body starts with northward spray");
    if (!P_MoveUnitTo(&level, truck, fixed2_cell_center((ivec2_t){42, 40})))
        return fail("issue truck move order");
    Z_RunProjectiles();
    if (truck->z.spray != 4 || count_flights()) return fail("movement defers spray");
    P_ClearMove(truck);
    truck->z.service = 1;
    Z_RunProjectiles();
    if (truck->z.spray != 4 || count_flights()) return fail("service defers spray");
    truck->z.service = 0;
    for (int n = 1; n < Z_FLIGHT_SLOTS; ++n)
        if (!launch(pyro, (ivec2_t){400,400}, 100, 0) || !slot(n)) return fail("leave one flight slot free");
    Z_RunProjectiles();
    mobj_t *last = slot(Z_FLIGHT_SLOTS);
    if (!last || last->type_id != MT_WATER || last->z.water.direction.x || last->z.water.direction.y != -1 ||
        truck->z.spray != 2 || truck->z.next_nozzle != 2) return fail("partial pair with one free flight slot");
    Z_AdvanceGroundFire(fire, 18);
    if (truck->z.spray != 4 || truck->z.next_nozzle != 2) return fail("flame refresh retains the nozzle");
    Z_NativeDamage(truck, NULL, 1);
    if (truck->z.spray || truck->hp != truck->max_hp - 1) return fail("ordinary damage stops the spray");
    rts_game_model_destroy(m);
    return 0;
}

static int test_same_step_order(void) {
    RtsGameModel *m = load();
    if (!m) return fail("load ordering fixture");
    mobj_t *pyro = unit(MT_UNIT_PYRO);
    ivec2_t from = {40 * Z_TILE + 8, 40 * Z_TILE + 8};
    if (!pyro || !launch(pyro, from, 120, 0) || !launch(pyro, from, 121, 0) ||
        !launch(pyro, from, 122, 0)) return fail("occupy slots one through three");
    ivec2_t p4 = {from.x, from.y + 12};
    if (!launch(pyro, p4, 2, 0)) return fail("launch slot four impact");
    mobj_t *old3 = slot(3), *four = slot(4);
    if (!old3 || !four) return fail("find slots three and four");
    P_RemoveMobj(old3);
    ivec2_t p3 = {from.x, from.y + 24};
    if (!launch(pyro, p3, 2, 0)) return fail("reuse slot three for impact");
    mobj_t *three = slot(3); four = slot(4);
    if (!three || !four || three->id <= four->id) return fail("slot three is newer in thinker order");
    uint32_t four_id = four->id;
    if (!tick(m)) return fail("advance same-step impacts");
    mobj_t *fire3 = fire_at((ivec2_t){p3.x - 1, p3.y - 3});
    mobj_t *fire4 = fire_at((ivec2_t){p4.x - 1, p4.y - 3});
    if (!fire3 || !fire4 || fire3->id >= fire4->id || P_MobjById(four_id) || slot(3) || slot(4))
        return fail("slot three impact precedes slot four in same pass");
    rts_game_model_destroy(m);
    return 0;
}

/* Keep the installed army and its normal squad, speed and accuracy. Drive
 * the whole model to arrival so that path following and the next projectile
 * pass both see the response through the ordinary thinker loop. */
static int test_level20_movement(void) {
    RtsGameModel *m = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = "LEVEL20/LEVEL20.MAP"};
    if (!m || !rts_game_model_load(m, &config)) return fail("load LEVEL20 movement");
    P_AiSetFeatures(rts_game_model_ai(m), 0);
    mobj_t *target = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *unit = (mobj_t *)th;
        if (unit->team == 0 && unit->type_id == MT_UNIT_PSYCHO &&
            ivec2_equal(Z_AITopLeft(unit), (ivec2_t){304,1616})) { target = unit; break; }
    }
    if (!target || !target->z.squad) return fail("installed LEVEL20 Psycho");
    uint32_t id = target->id;
    fixed2_t start = fixed3_xy(target->core.position);
    /* No Pyro starts here. Remove the launcher so no new orders or
     * retaliation can mask arrival of the original squad. */
    mobj_t *pyro = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(17,101), 0), MT_UNIT_PYRO);
    if (!pyro) return fail("spawn LEVEL20 launcher");
    Z_SetTeam(pyro, 1);
    ((zmap_t *)level.native_data)->combat_seed = 0x1234;
    if (!launch(pyro, (ivec2_t){286,1615}, 26, 17)) return fail("launch at installed group");
    P_RemoveMobj(pyro);
    if (!tick(m) || !target->z.flame_response || !P_HasMoveOrder(target))
        return fail("installed unit reacts");
    fixed_t boosted = target->speed;
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t bytes = 0;
    if (!G_SaveGameBlob(&save, &bytes, "LEVEL20 arrival", &app, rts_game_model_ai(m), &hud))
        return fail("save LEVEL20 response");
    enum { LIMIT = RTS_TICRATE * 5 };
    uint32_t hashes[LIMIT];
    int arrival = 0;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            if (!G_LoadGameBlob(save, bytes, &app, rts_game_model_ai(m), &hud))
                return fail("reload LEVEL20 response");
            free(save);
        }
        for (int i = 0; i < LIMIT; ++i) {
            if (!tick(m) || !(target = P_MobjById(id)) || target->hp <= 0)
                return fail("follow LEVEL20 response");
            if (pass && (i >= arrival || G_Consistency() != hashes[i])) return fail("LEVEL20 movement replay");
            if (!pass) hashes[i] = G_Consistency();
            if (target->z.flame_response) continue;
            if (P_HasMoveOrder(target) || !target->movement.order_arrived ||
                target->z.speed_bonus || target->speed >= boosted ||
                fixed2_equal(start, fixed3_xy(target->core.position))) return fail("move then release bonus");
            if (pass && arrival != i + 1) return fail("LEVEL20 arrival step changes after replay");
            arrival = i + 1;
            break;
        }
        if (!arrival || target->z.flame_response) return fail("LEVEL20 response failed to end");
    }
    printf("PASS: Z LEVEL20 Psycho arrived after %d tics with identical movement replay\n", arrival);
    rts_game_model_destroy(m);
    return 0;
}

int main(void) {
    if (test_capacity_reuse_validation() || test_save_resume() || test_fire_resume() || test_same_step_order() ||
        test_ground_fire_slots() || test_truck_spray() || test_truck_interruptions() ||
        test_level20_movement()) return 1;
    puts("PASS: Z projectile slots allocate, validate, save, resume and order impacts");
    return 0;
}
