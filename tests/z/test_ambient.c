#include "t_local.h"
#include "engine.h"
#include "../../games/z/z_local.h"
#include "../../games/z/info.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c,"Z ambient inhabitants",#c)

static zambientview_t collect(void) {
    zambientview_t view = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker) Z_IndexAmbient(&view, (mobj_t *)th);
    return view;
}

static fixed3_t test_position(int x, int y) {
    fixed2_t at = fixed2_scale(fixed2_from_cell((ivec2_t){x, y}), FIXED_ONE / Z_TILE);
    return fixed3_from_fixed2(at, 0);
}

/* Slot-ordered checksum of the same fields extracted from each occupied
 * ZED record. No runtime object IDs, padding or palette data. */
static uint32_t snapshot(const zambientview_t *view) {
    uint32_t sum = 0;
    for (int i = 0; i < view->end; ++i) {
        const mobj_t *actor = view->slots[i];
        if (!actor || actor->remove) continue;
        const zinhabitant_t *a = &actor->z.inhabitant;
        const unsigned values[] = {i + 1, a->x, a->y, a->home_x, a->home_y, a->delay, a->species,
            a->facing, a->pose, a->frame, a->timer, a->distance, a->grace, a->pause, a->flags};
        for (size_t j = 0; j < sizeof(values) / sizeof(*values); ++j) sum = sum * 33 + values[j];
    }
    return sum;
}

static int species_count(const zambientview_t *view, int species_id) {
    int count = 0;
    for (int i = 0; i < view->end; ++i)
        if (view->slots[i] && !view->slots[i]->remove && view->slots[i]->z.inhabitant.species == species_id)
            ++count;
    return count;
}

static mobj_t *hit_actor(int slot, int kind, int x, int y, int delay, int flags) {
    mobj_t *actor = P_SpawnMobj(test_position(x, y), MT_INHABITANT);
    if (!actor) return NULL;
    actor->z.ambient_slot = (uint8_t)slot;
    actor->z.inhabitant = (zinhabitant_t){.x=x, .y=y, .home_x=x, .home_y=y,
        .delay=(uint16_t)delay, .species=(uint8_t)kind, .timer=1, .flags=(uint8_t)flags};
    actor->core.frame = 2181;
    Z_SetTeam(actor, Z_NEUTRAL);
    return actor;
}

static int ambient_hit_scan(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && Z_UnitType((mobj_t *)th) >= 0) P_RemoveMobj((mobj_t *)th);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && ((mobj_t *)th)->type_id == MT_INHABITANT) P_RemoveMobj((mobj_t *)th);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && ((mobj_t *)th)->type_id == MT_INHABITANT_BURST) P_RemoveMobj((mobj_t *)th);
    zambientview_t view = {0};
    mobj_t *actor = hit_actor(1, 2, 500, 500, 256, 0);
    CHECK(actor);
    view.slots[0] = actor; view.end = 1;
    CHECK(Z_HitAmbient(&view, (ivec2_t){484,500}, true));
    CHECK(actor->remove && !view.slots[0]);
    int bursts = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && !((mobj_t *)th)->remove && ((mobj_t *)th)->type_id == MT_INHABITANT_BURST) ++bursts;
    CHECK(bursts == 1);
    actor = hit_actor(1, 2, 500, 500, 0, 0);
    CHECK(actor);
    view = (zambientview_t){.slots={actor}, .end=1};
    CHECK(!Z_HitAmbient(&view, (ivec2_t){483,500}, true)); /* 17 px */
    CHECK(!Z_HitAmbient(&view, (ivec2_t){476,500}, true)); /* 24 px is outside bullets */
    CHECK(!actor->remove);
    actor->z.inhabitant.flags = 4;
    CHECK(!Z_HitAmbient(&view, (ivec2_t){500,500}, false));
    actor->z.inhabitant.flags = 0;
    actor->z.inhabitant.species = 41;
    CHECK(!Z_HitAmbient(&view, (ivec2_t){500,500}, false)); /* hit category zero */
    actor->z.inhabitant.species = 2;
    actor->z.inhabitant.delay = 1;
    CHECK(!Z_HitAmbient(&view, (ivec2_t){500,500}, false));
    actor->z.inhabitant.delay = 256;
    CHECK(Z_HitAmbient(&view, (ivec2_t){476,500}, false)); /* area edge, low delay byte only */
    actor = hit_actor(1, 13, 500, 500, 0, 0); /* native class 6 hole */
    CHECK(actor);
    view = (zambientview_t){.slots={actor}, .end=1};
    CHECK(!Z_HitAmbient(&view, (ivec2_t){500,500}, false) && !actor->remove);
    P_RemoveMobj(actor);
    mobj_t *ordered[4];
    view = (zambientview_t){0};
    for (int i = 0; i < 4; ++i) {
        ordered[i] = hit_actor(i + 1, 2, 792 + i * 24, 768, 0, 0);
        CHECK(ordered[i]); view.slots[i] = ordered[i]; view.end = i + 1;
    }
    CHECK(Z_HitAmbient(&view, (ivec2_t){768,768}, false));
    for (int i = 0; i < 4; ++i) CHECK(ordered[i]->remove);
    view = (zambientview_t){0};
    for (int i = 0; i < 4; ++i) {
        ordered[i] = hit_actor(i + 1, 2, 864 - i * 24, 768, 0, 0);
        CHECK(ordered[i]); view.slots[i] = ordered[i]; view.end = i + 1;
    }
    CHECK(Z_HitAmbient(&view, (ivec2_t){768,768}, false));
    for (int i = 0; i < 3; ++i) CHECK(!ordered[i]->remove);
    CHECK(ordered[3]->remove);
    for (int i = 0; i < 3; ++i) P_RemoveMobj(ordered[i]);
    actor = hit_actor(1, 2, 500, 500, 0, 0);
    CHECK(actor);
    mobj_t *unit = P_SpawnMobj(test_position(500,500), MT_UNIT_GRUNT);
    CHECK(unit);
    Z_SetTeam(unit, 1);
    unit->hp = unit->max_hp = 100;
    mobj_t *shooter = P_SpawnMobj(test_position(480,480), MT_UNIT_GRUNT);
    CHECK(shooter);
    Z_SetTeam(shooter, 0);
    mobj_t *bullet = P_SpawnMobj(test_position(501,501), MT_BULLET);
    CHECK(bullet);
    bullet->z.water.speed = bullet->z.water.major = bullet->z.water.remaining = 1;
    bullet->z.water.range = 64;
    bullet->z.water.start = (ivec2_t){501,501};
    bullet->z.water.direction = (ivec2_t){1,0};
    bullet->z.water.bullet_slot = 1;
    bullet->team = 0;
    bullet->target = shooter;
    bullet->missile.damage = 10;
    Z_BulletStep(bullet);
    CHECK(bullet->remove && actor->remove && Z_NativeHp(unit) == 100);
    bullet = P_SpawnMobj(test_position(501,501), MT_BULLET);
    CHECK(bullet);
    bullet->z.water.speed = bullet->z.water.major = bullet->z.water.remaining = 1;
    bullet->z.water.range = 64;
    bullet->z.water.start = (ivec2_t){501,501};
    bullet->z.water.direction = (ivec2_t){1,0};
    bullet->z.water.bullet_slot = 1;
    bullet->team = 0;
    bullet->target = shooter;
    bullet->missile.damage = 10;
    Z_BulletStep(bullet);
    CHECK(bullet->remove && Z_NativeHp(unit) < 100);
    actor = hit_actor(1, 2, 500, 500, 0, 0);
    CHECK(actor);
    unit->core.position = test_position(520,520);
    unit->movement.goal = fixed3_xy(unit->core.position);
    mobj_t *truck = P_SpawnMobj(test_position(520,520), MT_UNIT_FIRE_TRUCK);
    mobj_t *neutral = P_SpawnMobj(test_position(520,520), MT_UNIT_FIRE_TRUCK);
    CHECK(truck && neutral);
    Z_SetTeam(truck, 0); Z_SetTeam(neutral, Z_NEUTRAL);
    truck->hp = truck->max_hp = 100;
    neutral->hp = neutral->max_hp = 100;
    Z_AmbientLanding(&(zambientview_t){.slots={actor}, .end=1}, (ivec2_t){500,500});
    CHECK(actor->remove && Z_NativeHp(unit) < 100 && Z_NativeHp(truck) < 100);
    CHECK(Z_NativeHp(neutral) == 100);
    actor = hit_actor(1, 2, 500, 500, 0, 0);
    CHECK(actor);
    mobj_t *shell = P_SpawnMobj(test_position(518,514), MT_SHELL);
    CHECK(shell);
    shell->movement.goal = fixed3_xy(shell->core.position);
    A_ZBlastHit(shell);
    CHECK(actor->remove);
    actor = hit_actor(1, 2, 500, 500, 0, 0);
    CHECK(actor);
    mobj_t *box = P_SpawnMobj(test_position(522,506), MT_BOX_BLAST);
    CHECK(box);
    A_ZBoxBlast(box);
    CHECK(actor->remove);
    actor = hit_actor(1, 2, 600, 600, 0, 0);
    mobj_t *fire = P_SpawnMobj(test_position(600,600), MT_GROUND_FIRE);
    CHECK(actor && fire);
    fire->z.object_slot = 1;
    fire->z.fire.sprite = 71;
    fire->z.fire.frame_count = 4;
    fire->z.fire.frame = 3;
    fire->z.fire.damage = 1;
    fire->z.fire.lifetime = 127;
    fire->z.fire.native_step = (uint32_t)((int64_t)leveltime * Z_NATIVE_HZ / RTS_TICRATE);
    Z_RunProjectiles();
    CHECK(actor->remove);
    actor = hit_actor(1, 2, 650, 650, 0, 0);
    bullet = P_SpawnMobj(test_position(651,651), MT_BULLET);
    CHECK(actor && bullet);
    bullet->z.water.speed = bullet->z.water.major = bullet->z.water.remaining = 1;
    bullet->z.water.range = 64;
    bullet->z.water.start = (ivec2_t){651,651};
    bullet->z.water.direction = (ivec2_t){1,0};
    bullet->z.water.bullet_slot = 1;
    bullet->team = 0;
    Z_RunProjectiles();
    CHECK(actor->remove && bullet->remove);
    return 0;
}

static mobj_t *ambient_landing_crate(ivec2_t origin) {
    mobj_t *crate = P_SpawnMobj(test_position(origin.x + 8, origin.y + 8), MT_GRENADES);
    if (!crate) return NULL;
    Z_SetTeam(crate, Z_NEUTRAL);
    int slot = Z_FreeObjectSlot();
    if (!slot) { P_RemoveMobj(crate); return NULL; }
    crate->z.object_slot = (uint8_t)slot;
    crate->z.object_hp = 20; /* The 10-point probe cannot start the crate chain. */
    return crate;
}

static int ambient_landing_probes(RtsGameModel *model) {
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = "LEVEL01/LEVEL01.MAP"};
    CHECK(rts_game_model_load(model, &config));
    zmap_t *map = level.native_data;
    CHECK(map);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->z.building) continue;
        if (Z_UnitType(mo) >= 0 || mo->type_id == MT_INHABITANT || mo->z.object_slot)
            P_RemoveMobj(mo);
    }

    mobj_t *building = NULL;
    ivec2_t landing = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *candidate = (mobj_t *)th;
        if (candidate->remove || !candidate->z.building || candidate->hp <= 0) continue;
        ivec2_t origin = Z_BuildingOrigin(candidate);
        ivec2_t at = ivec2_sub(origin, (ivec2_t){16,16});
        if (at.x < 32 || at.y < 32 ||
            Z_PointBuilding(ivec2_add(at, (ivec2_t){4,-8}), false) ||
            Z_PointBuilding(origin, false) != candidate) continue;
        landing = at;
        building = candidate;
        break;
    }
    CHECK(building);
    building->hp = building->max_hp = 500;
    mobj_t *correct = ambient_landing_crate(ivec2_add(landing, (ivec2_t){4,16}));
    mobj_t *old_probe = ambient_landing_crate(ivec2_add(landing, (ivec2_t){-8,-8}));
    CHECK(correct && old_probe &&
          ivec2_equal(Z_ObjectOrigin(correct), ivec2_add(landing, (ivec2_t){4,16})) &&
          ivec2_equal(Z_ObjectOrigin(old_probe), ivec2_add(landing, (ivec2_t){-8,-8})));

    ivec2_t vehicle_origin = ivec2_add(landing, (ivec2_t){32,24});
    fixed2_t jeep_centre, grunt_centre;
    CHECK(Z_UnitCentre(map, MT_UNIT_JEEP - MT_UNITS, vehicle_origin, &jeep_centre));
    CHECK(Z_UnitCentre(map, MT_UNIT_GRUNT - MT_UNITS, vehicle_origin, &grunt_centre));
    mobj_t *jeep = P_SpawnMobj(fixed3_from_fixed2(jeep_centre, 0), MT_UNIT_JEEP);
    mobj_t *grunt = P_SpawnMobj(fixed3_from_fixed2(grunt_centre, 0), MT_UNIT_GRUNT);
    CHECK(jeep && grunt);
    Z_SetTeam(jeep, Z_NEUTRAL);
    jeep->traits &= ~(MF_MOBILE | MF_ATTACK);
    P_SetMobjState(jeep, S_JEEP);
    Z_SetTeam(grunt, 0);
    grunt->z.squad = Z_AllocateSquad(0);
    grunt->z.squad_slot = UINT8_MAX;
    CHECK(grunt->z.squad && Z_DetourBoard(grunt, jeep));
    CHECK(grunt->remove && jeep->z.crew_count == 1 && jeep->z.driver &&
          G_SavedObjectValid(jeep));
    int crew_hp = jeep->z.crew[0].hp;
    int jeep_hp = Z_NativeHp(jeep);

    zambientview_t view = collect();
    Z_AmbientLanding(&view, landing);
    CHECK(correct->z.object_hp == 10 && old_probe->z.object_hp == 20);
    CHECK(building->hp == 490);
    CHECK(Z_NativeHp(jeep) == jeep_hp - 10 && jeep->z.crew_count == 1 &&
          jeep->z.crew[0].hp == crew_hp && jeep->z.crew_hurt == 0);
    return 0;
}

static int gaff_inputs(const zmap_t *map, int expected, int expected_open) {
    char path[1024]; blob_t blob = {0};
    CHECK(snprintf(path, sizeof(path), "%s/%s", map->dir, map->objects) > 0);
    CHECK(W_ReadFile(path, &blob) && blob.size == 1500);
    int count = 0, accepted = 0;
    for (size_t at = 0; at < blob.size; at += 10) {
        const uint8_t *r = blob.bytes + at;
        if (r[4] + 1 != MT_GOPHERS_GAFF || (r[0] == 0xff && r[1] == 0xff)) continue;
        int x = r[0] | r[1] << 8, y = r[2] | r[3] << 8;
        CHECK(x / Z_TILE < Z_MAP_STRIDE && y / Z_TILE < Z_MAP_STRIDE);
        int terrain = map->terrain[(y / Z_TILE) * Z_MAP_STRIDE + x / Z_TILE];
        int open = (terrain & 0x7f) == 0;
        ++count; accepted += open;
    }
    W_FreeFile(&blob);
    CHECK(count == expected);
    CHECK(accepted == expected_open);
    return 0;
}

static int gaff_levels(RtsGameModel *m) {
    static const struct { const char *path; int gaffs, openings; } cases[] = {
        {"LEVEL02/LEVEL02.MAP", 1, 0}, {"LEVEL40/LEVEL40.MAP", 9, 9}
    };
    RtsGameModelConfig config = {.data_root = "data/Z"};
    RtsRenderSnapshot screen;
    app_t app = {0}; hudtext_t hud = {0};
    for (size_t k = 0; k < sizeof(cases) / sizeof(*cases); ++k) {
        config.map_path = cases[k].path;
        CHECK(rts_game_model_load(m, &config));
        zambientview_t view = collect();
        CHECK(!gaff_inputs(level.native_data, cases[k].gaffs, cases[k].openings));
        CHECK(species_count(&view, 6) == cases[k].openings);
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *mo = (mobj_t *)th;
            CHECK(mo->type_id != MT_GOPHERS_GAFF || mo->remove || !mo->z.object_slot);
        }
        uint32_t hash = G_Consistency();
        void *blob = NULL; size_t bytes = 0;
        CHECK(G_SaveGameBlob(&blob, &bytes, "Gaff", &app, rts_game_model_ai(m), &hud));
        CHECK(rts_tick(m, &screen));
        uint32_t expected = G_Consistency();
        CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
        free(blob);
        CHECK(G_Consistency() == hash);
        CHECK(rts_tick(m, &screen) && G_Consistency() == expected);
    }
    return 0;
}

static mobj_t *spawn_gaff(int x, int y) {
    isize2_t size;
    if (!Z_SpriteSize(level.native_data, states[mobjinfo[MT_GOPHERS_GAFF].spawnstate].frame, &size)) return NULL;
    fixed2_t pos = fixed2_scale(fixed2_from_cell((ivec2_t){x + size.w / 2, y + size.h / 2}), FIXED_ONE / Z_TILE);
    mobj_t *gaff = P_SpawnMobj(fixed3_from_fixed2(pos, 0), MT_GOPHERS_GAFF);
    if (gaff) gaff->z.object_slot = Z_OBJECT_SLOTS;
    return gaff;
}

static int controlled_gaff(RtsGameModel *m) {
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = "LEVEL01/LEVEL01.MAP"};
    CHECK(rts_game_model_load(m, &config));
    zmap_t *map = level.native_data;
    CHECK(map);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->type_id == MT_INHABITANT) P_RemoveMobj(mo);
        else {
            ivec2_t home;
            if (Z_HouseOrigin(mo, &home)) P_RemoveMobj(mo);
        }
    }
    int tile = 48 * Z_MAP_STRIDE + 48;
    uint8_t old_terrain = map->terrain[tile];
    map->terrain[tile] = 0x80;
    mobj_t *placed = spawn_gaff(771, 773);
    CHECK(placed && Z_ObjectOrigin(placed).x == 771 && Z_ObjectOrigin(placed).y == 773);
    CHECK(Z_PopulateAmbient() == 1);
    zambientview_t view = collect();
    CHECK(view.end == 1 && view.slots[0]->z.inhabitant.species == 6);
    mobj_t *opening = view.slots[0];
    zinhabitant_t *oa = &opening->z.inhabitant;
    CHECK(oa->x == 768 && oa->y == 768 && G_SavedObjectValid(opening));
    oa->delay = 2;
    for (int step = 1; step <= 12; ++step) {
        Z_AmbientStep(&view);
        if (step == 2) CHECK(!oa->delay && !(opening->traits & MF_RENDERABLE));
        if (step == 4) CHECK(oa->frame == 1 && opening->core.frame == 2282);
        if (step == 10) CHECK(oa->frame == 4 && opening->core.frame == 2285);
    }
    CHECK(view.end == 2 && view.slots[0]->z.inhabitant.species == 5 &&
          view.slots[0]->z.inhabitant.x == 768 && view.slots[0]->z.inhabitant.y == 768 &&
          view.slots[0]->z.inhabitant.timer == 3);
    CHECK(view.slots[1]->z.inhabitant.species == 12 && view.slots[1]->z.inhabitant.y == 763 &&
          view.slots[1]->z.inhabitant.timer == 1 && view.slots[1]->z.inhabitant.repeats == 16);
    zinhabitant_t saved_hole = view.slots[1]->z.inhabitant;
    view.slots[1]->z.inhabitant.repeats = 17;
    CHECK(!G_SavedObjectValid(view.slots[1]));
    view.slots[1]->z.inhabitant = saved_hole;
    CHECK(G_SavedObjectValid(view.slots[1]));

    app_t app = {0}; hudtext_t hud = {0}; void *blob = NULL; size_t bytes = 0;
    uint32_t hash = G_Consistency();
    CHECK(G_SaveGameBlob(&blob, &bytes, "GaffSequence", &app, rts_game_model_ai(m), &hud));
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
    free(blob);
    blob = NULL;
    CHECK(G_Consistency() == hash);
    map = level.native_data;
    map->terrain[tile] = 0x80;
    view = collect();
    mobj_t *gopher = view.slots[0];

    for (int step = 13; step <= 15; ++step) {
        Z_AmbientStep(&view);
        if (step == 15) CHECK(gopher->z.inhabitant.y == 767 && gopher->z.inhabitant.frame == 1);
    }
    gopher->z.inhabitant.x = 768; gopher->z.inhabitant.y = 769;
    gopher->z.inhabitant.flags = 1; gopher->z.inhabitant.facing = 0;
    gopher->z.inhabitant.timer = 1; gopher->z.inhabitant.distance = 1;
    map->combat_seed = 0x1234;
    Z_AmbientStep(&view);
    CHECK(view.slots[0]->z.inhabitant.species == 14 && view.slots[0]->z.inhabitant.flags == 8);
    CHECK(view.end == 3 && view.slots[1]->z.inhabitant.species == 12 &&
          view.slots[2]->z.inhabitant.species == 6 && view.slots[2]->z.inhabitant.delay == 37);
    for (int step = 17; step <= 45; ++step) {
        Z_AmbientStep(&view);
        if (step == 44) CHECK(view.slots[1]->z.inhabitant.repeats == 0 && view.slots[1]->z.inhabitant.timer == 1);
        if (step == 45) {
            CHECK(view.slots[0] && view.slots[0]->z.inhabitant.species == 13 && !view.slots[1]);
            hash = G_Consistency();
            CHECK(G_SaveGameBlob(&blob, &bytes, "GaffClose", &app, rts_game_model_ai(m), &hud));
            CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
            free(blob); blob = NULL;
            CHECK(G_Consistency() == hash);
            map = level.native_data;
            map->terrain[tile] = 0x80;
            view = collect();
        }
    }
    CHECK(view.slots[0]->z.inhabitant.species == 13 && view.slots[0]->z.inhabitant.timer == 2);
    for (int step = 46; step <= 53; ++step) {
        Z_AmbientStep(&view);
        if (step == 47) CHECK(view.slots[0]->z.inhabitant.frame == 1);
        if (step == 50) CHECK(view.slots[0]->z.inhabitant.frame == 2 && view.slots[0]->z.inhabitant.timer == 1);
        if (step == 52) CHECK(view.slots[0]->z.inhabitant.frame == 3 && view.slots[0]->z.inhabitant.timer == 1);
        if (step == 53) CHECK(!view.slots[0]);
    }
    hash = G_Consistency();
    CHECK(G_SaveGameBlob(&blob, &bytes, "GaffClosed", &app, rts_game_model_ai(m), &hud));
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
    free(blob);
    CHECK(G_Consistency() == hash);
    map = level.native_data;
    map->terrain[tile] = 0x80;
    view = collect();

    mobj_t *crushed_opening = P_SpawnMobj(test_position(768, 768), MT_INHABITANT);
    CHECK(crushed_opening);
    Z_SetTeam(crushed_opening, Z_NEUTRAL);
    crushed_opening->z.ambient_slot = 4;
    crushed_opening->z.inhabitant = (zinhabitant_t){.x=768,.y=768,.home_x=768,.home_y=768,
        .species=6,.timer=2,.distance=16};
    view.slots[3] = crushed_opening; view.end = 4;
    mobj_t *crushed_gopher = P_SpawnMobj(test_position(768, 768), MT_INHABITANT);
    CHECK(crushed_gopher);
    Z_SetTeam(crushed_gopher, Z_NEUTRAL);
    crushed_gopher->z.ambient_slot = 1;
    crushed_gopher->z.inhabitant = (zinhabitant_t){.x=768,.y=768,.home_x=768,.home_y=768,
        .species=5,.timer=3,.distance=16};
    view.slots[0] = crushed_gopher;
    mobj_t *hole = P_SpawnMobj(test_position(768, 763), MT_INHABITANT);
    CHECK(hole);
    Z_SetTeam(hole, Z_NEUTRAL);
    hole->z.ambient_slot = 2;
    hole->z.inhabitant = (zinhabitant_t){.x=768,.y=763,.home_x=768,.home_y=763,
        .species=12,.timer=2,.distance=16,.repeats=16};
    view.slots[1] = hole;
    mobj_t *higher = P_SpawnMobj(test_position(768, 768), MT_INHABITANT);
    CHECK(higher);
    Z_SetTeam(higher, Z_NEUTRAL);
    higher->z.ambient_slot = 5;
    higher->z.inhabitant = (zinhabitant_t){.x=768,.y=768,.home_x=768,.home_y=768,
        .species=52,.timer=2,.distance=16};
    view.slots[4] = higher; view.end = 5;
    fixed2_t centre;
    CHECK(Z_UnitCentre(map, MT_UNIT_LIGHT_TANK - MT_UNITS, (ivec2_t){768,768}, &centre));
    mobj_t *tank = P_SpawnMobj(fixed3_from_fixed2(centre, 0), MT_UNIT_LIGHT_TANK);
    CHECK(tank); Z_SetTeam(tank, 0); tank->z.squad = Z_AllocateSquad(0);
    Z_AmbientStep(&view);
    CHECK((crushed_gopher->z.inhabitant.flags & 4) && crushed_gopher->z.inhabitant.timer == 126);
    CHECK((crushed_opening->z.inhabitant.flags & 4) && (crushed_opening->traits & MF_RENDERABLE));
    CHECK((higher->z.inhabitant.flags & 4) && G_SavedObjectValid(higher));
    CHECK(!(hole->z.inhabitant.flags & 4) && G_SavedObjectValid(crushed_gopher) &&
          G_SavedObjectValid(crushed_opening) && G_SavedObjectValid(higher));
    Z_AmbientStep(&view);
    CHECK(!(crushed_opening->traits & MF_RENDERABLE) && (crushed_gopher->traits & MF_RENDERABLE) &&
          crushed_gopher->core.frame == 3515 && (higher->traits & MF_RENDERABLE) &&
          higher->core.frame == 3758);
    int openings = species_count(&view, 6);
    map->terrain[tile] = 0x81;
    CHECK(spawn_gaff(771, 773));
    Z_PopulateAmbient();
    view = collect();
    CHECK(species_count(&view, 6) == openings);
    map->terrain[tile] = old_terrain;
    return 0;
}

static int gaff_first_free_slot(RtsGameModel *m) {
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = "LEVEL01/LEVEL01.MAP"};
    CHECK(rts_game_model_load(m, &config));
    zmap_t *map = level.native_data;
    CHECK(map);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->type_id == MT_INHABITANT) P_RemoveMobj(mo);
        else {
            ivec2_t home;
            if (Z_HouseOrigin(mo, &home)) P_RemoveMobj(mo);
        }
    }
    int tile = 48 * Z_MAP_STRIDE + 48;
    uint8_t old_terrain = map->terrain[tile];
    map->terrain[tile] = 0x80;
    mobj_t *keeper = P_SpawnMobj(test_position(900, 900), MT_INHABITANT);
    mobj_t *opening = P_SpawnMobj(test_position(768, 768), MT_INHABITANT);
    CHECK(keeper && opening);
    Z_SetTeam(keeper, Z_NEUTRAL);
    keeper->z.ambient_slot = 2;
    keeper->z.inhabitant = (zinhabitant_t){.x=900,.y=900,.home_x=900,.home_y=900,
        .species=52,.timer=2,.delay=1,.distance=16};
    Z_SetTeam(opening, Z_NEUTRAL);
    opening->z.ambient_slot = 3;
    opening->z.inhabitant = (zinhabitant_t){.x=768,.y=768,.home_x=768,.home_y=768,
        .species=6,.frame=4,.timer=1,.distance=16};
    zambientview_t view = {.slots={NULL, keeper, opening}, .end=3};
    Z_AmbientStep(&view);
    CHECK(view.slots[0] && view.slots[0]->z.inhabitant.species == 5 && view.slots[0]->z.inhabitant.timer == 3);
    CHECK(view.slots[1] == keeper && view.slots[1]->z.inhabitant.delay == 0);
    CHECK(view.slots[2] && view.slots[2]->z.inhabitant.species == 12 &&
          view.slots[2]->z.inhabitant.timer == 2 && view.slots[2]->z.inhabitant.repeats == 16);
    CHECK(opening->remove && opening->z.inhabitant.frame == 4 && opening->z.inhabitant.timer == 1 &&
          G_SavedObjectValid(opening));
    app_t app = {0}; hudtext_t hud = {0}; void *blob = NULL; size_t bytes = 0;
    uint32_t hash = G_Consistency();
    CHECK(G_SaveGameBlob(&blob, &bytes, "GaffFirstFree", &app, rts_game_model_ai(m), &hud));
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
    free(blob);
    CHECK(G_Consistency() == hash);
    map = level.native_data;
    map->terrain[tile] = old_terrain;
    view = collect();
    CHECK(view.slots[0]->z.inhabitant.species == 5 && view.slots[0]->z.inhabitant.timer == 3);
    CHECK(view.slots[2]->z.inhabitant.species == 12 && view.slots[2]->z.inhabitant.timer == 2);
    return 0;
}

static int gaff_natural_return(RtsGameModel *m) {
    RtsGameModelConfig config = {.data_root = "data/Z", .map_path = "LEVEL01/LEVEL01.MAP"};
    CHECK(rts_game_model_load(m, &config));
    zmap_t *map = level.native_data;
    CHECK(map);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->type_id == MT_INHABITANT) P_RemoveMobj(mo);
        else {
            ivec2_t home;
            if (Z_HouseOrigin(mo, &home)) P_RemoveMobj(mo);
        }
    }
    for (int y = 45; y <= 51; ++y)
        for (int x = 45; x <= 51; ++x)
            map->terrain[y * Z_MAP_STRIDE + x] = 0x80;
    mobj_t *placed = spawn_gaff(771, 773);
    CHECK(placed);
    map->combat_seed = 0x1234;
    CHECK(Z_PopulateAmbient() == 1);
    zambientview_t view = collect();
    CHECK(view.end == 1 && view.slots[0]->z.inhabitant.species == 6);
    CHECK(view.slots[0]->z.inhabitant.delay == 32 && map->combat_seed == 0x32ea);
    for (int i = 0; i < 41; ++i) Z_AmbientStep(&view);
    CHECK(view.slots[0]->z.inhabitant.species == 6);
    Z_AmbientStep(&view);
    CHECK(view.slots[0] && view.slots[0]->z.inhabitant.species == 5 &&
          view.slots[0]->z.inhabitant.x == 768 && view.slots[0]->z.inhabitant.y == 768);
    mobj_t *gopher = view.slots[0];

    fixed2_t centre;
    CHECK(Z_UnitCentre(map, MT_UNIT_LIGHT_TANK - MT_UNITS, (ivec2_t){840,768}, &centre));
    mobj_t *tank = P_SpawnMobj(fixed3_from_fixed2(centre, 0), MT_UNIT_LIGHT_TANK);
    CHECK(tank);
    Z_SetTeam(tank, 0);
    tank->z.squad = Z_AllocateSquad(0);
    CHECK(tank->z.squad);

    int returning_step = 0, return_step = 0;
    for (int step = 1; step <= 100; ++step) {
        Z_AmbientStep(&view);
        if (view.slots[0] == gopher && (gopher->z.inhabitant.flags & 1) && !returning_step)
            returning_step = step;
        if (view.slots[0] && view.slots[0] != gopher &&
            view.slots[0]->z.inhabitant.species == 14) {
            return_step = step;
            break;
        }
    }
    CHECK(returning_step == 48 && return_step == 66 && gopher->remove);
    CHECK(view.slots[0] && view.slots[0]->z.inhabitant.species == 14 &&
          (view.slots[0]->z.inhabitant.flags & 8) && G_SavedObjectValid(view.slots[0]));
    CHECK(view.slots[1] && view.slots[1]->z.inhabitant.species == 6 &&
          G_SavedObjectValid(view.slots[1]));
    return 0;
}

static int retail_start(void) {
    zmap_t *map = level.native_data;
    zambientview_t view = collect();
    CHECK(view.house_count == 15 && view.end >= 60 && view.end <= 90);
    for (int i = 0; i < view.end; ++i) {
        CHECK(view.slots[i] && !(view.slots[i]->traits & MF_RENDERABLE));
        CHECK(G_SavedObjectValid(view.slots[i]));
        P_RemoveMobj(view.slots[i]);
    }
    /* LEVEL01, same seed at 0x87475. Before the isolated 0x88c17 calls,
     * restore the seed captured at the first live 0x150a4 call. */
    map->combat_seed = 0x4d3c;
    int count = Z_PopulateAmbient();
    view = collect();
    CHECK(count == 60 && view.end == 60 && map->combat_seed == 0xfce4);
    CHECK(snapshot(&view) == 0xdebe09cf);
    map->combat_seed = 0xe752;
    const mobj_t *first = view.slots[0];
    const zinhabitant_t *a = &first->z.inhabitant;
    CHECK(a->home_x == 688 && a->home_y == 208 && a->delay == 40 && a->species == 2);
    static const struct { int step; uint32_t checksum; } checks[] = {
        {32,0xbe88ba4f}, {34,0x187df698}, {41,0x48c2cf8d}, {42,0x483cf18c},
        {44,0x7f598904}, {48,0x05272573}, {60,0xd47d6aaa}, {74,0xdeb18a7e},
        {96,0x28358a05}, {128,0x475ea1d4}, {160,0xef882459}
    };
    int step = 0;
    for (size_t i = 0; i < sizeof(checks) / sizeof(*checks); ++i) {
        while (step < checks[i].step) {
            Z_AmbientStep(&view);
            ++step;
            if (step == 40) CHECK(!a->delay && !(first->traits & MF_RENDERABLE));
        }
        CHECK(snapshot(&view) == checks[i].checksum);
        if (step == 41) CHECK((first->traits & MF_RENDERABLE) && first->core.frame == 2197 && a->y == 208);
        if (step == 42) CHECK(a->y == 210 && first->core.frame == 2197 && a->frame == 1);
        if (step == 74) CHECK(a->x == 688 && a->y == 208 && a->delay == 203);
    }
    CHECK(map->combat_seed == 0x9c71);
    return 0;
}

static int save_resume(RtsGameModel *m) {
    RtsRenderSnapshot screen;
    for (int i = 0; i < 26; ++i) CHECK(rts_tick(m, &screen));
    zambientview_t view = collect();
    CHECK(view.end >= 60 && view.slots[1]);
    mobj_t *actor = view.slots[1];
    uint32_t hash = G_Consistency();
    zinhabitant_t saved = actor->z.inhabitant;
    actor->z.inhabitant.timer = 0;
    CHECK(!G_SavedObjectValid(actor) && G_Consistency() != hash);
    actor->z.inhabitant = saved;
    actor->z.inhabitant.species = 255;
    CHECK(!G_SavedObjectValid(actor));
    actor->z.inhabitant = saved;
    actor->z.ambient_slot = 1;
    CHECK(!G_SavedObjectsValid(view.slots, view.end));
    actor->z.ambient_slot = 2;
    CHECK(G_SavedObjectsValid(view.slots, view.end) && G_Consistency() == hash);

    /* 0x8953e accepts a vehicle's origin at the inclusive (+16,-8)
     * corner. It sets 127 before 0x8924b decrements the same timer. */
    zinhabitant_t *a = &actor->z.inhabitant;
    *a = (zinhabitant_t){.species = 2, .x = 688, .y = 208, .home_x = 688, .home_y = 208,
                         .timer = 2, .distance = 16, .pose = 4, .facing = 4};
    fixed2_t centre;
    CHECK(Z_UnitCentre(level.native_data, MT_UNIT_LIGHT_TANK - MT_UNITS, (ivec2_t){704,200}, &centre));
    mobj_t *tank = P_SpawnMobj(fixed3_from_fixed2(centre, 0), MT_UNIT_LIGHT_TANK);
    CHECK(tank);
    Z_SetTeam(tank, 0);
    tank->z.squad = Z_AllocateSquad(0);
    CHECK(tank->z.squad);
    Z_AmbientStep(&view);
    CHECK(a->timer == 126 && actor->core.frame == 2197 && G_SavedObjectValid(actor));
    Z_AmbientStep(&view);
    CHECK(a->timer == 126 && actor->core.frame == 2245);
    uint32_t id = actor->id;
    hash = G_Consistency();
    app_t app = {0}; hudtext_t hud = {0}; void *blob = NULL; size_t bytes = 0;
    CHECK(G_SaveGameBlob(&blob, &bytes, "Inhabitants", &app, rts_game_model_ai(m), &hud));
    for (int i = 0; i < 10; ++i) CHECK(rts_tick(m, &screen));
    uint32_t expected = G_Consistency();
    CHECK(G_LoadGameBlob(blob, bytes, &app, rts_game_model_ai(m), &hud));
    free(blob);
    CHECK(G_Consistency() == hash);
    actor = P_MobjById(id);
    CHECK(actor && actor->core.frame == 2245 && actor->z.inhabitant.timer == 126);
    for (int i = 0; i < 10; ++i) CHECK(rts_tick(m, &screen));
    CHECK(G_Consistency() == expected);
    return 0;
}

int main(void) {
    RtsGameModel *m = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z"};
    CHECK(m && rts_game_model_load(m, &config));
    CHECK(!retail_start());
    CHECK(rts_game_model_load(m, &config));
    CHECK(!save_resume(m));
    CHECK(!gaff_levels(m));
    CHECK(!controlled_gaff(m));
    CHECK(!gaff_first_free_slot(m));
    CHECK(!gaff_natural_return(m));
    CHECK(!ambient_landing_probes(m));
    config.map_path = "LEVEL18/LEVEL18.MAP";
    CHECK(rts_game_model_load(m, &config));
    zambientview_t full = collect();
    CHECK(full.house_count == 27 && full.end == Z_AMBIENT_SLOTS);
    for (int i = 0; i < full.end; ++i)
        CHECK(full.slots[i] && full.slots[i]->z.ambient_slot == i + 1 && G_SavedObjectValid(full.slots[i]));
    CHECK(!ambient_hit_scan());
    rts_game_model_destroy(m);
    puts("PASS: Z house inhabitants, native steps and save replay");
    return 0;
}
