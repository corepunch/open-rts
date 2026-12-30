#include "z_commander_fixture.h"

static void service_fixture(void) {
    zmap_t *map = level.native_data;
    map->computer.intelligence = 127;
    map->computer.allocation = 100;
    for (int t = 0; t < map->territory_count; ++t) map->territories[t].team = 1;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (Z_UnitType(mo) >= 0) P_RemoveMobj(mo);
        else if (mo->type_id == MT_FLAG) Z_SetTeam(mo, 1);
        else if (Z_Producer(mo)) mo->z.rating = 0;
    }
    P_SyncBuildingBlocking();
}

static mobj_t *service_unit(int type, fixed2_t near) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(near, 0), (uint16_t)type);
    if (!unit) return NULL;
    Z_SetTeam(unit, 1);
    ivec2_t centre = fixed2_cell(near);
    for (int d = 1; d <= 6; ++d)
        for (int y = -d; y <= d; ++y)
            for (int x = -d; x <= d; ++x) {
                fixed2_t at = fixed2_cell_center(ivec2_add(centre, (ivec2_t){x,y}));
                if (!P_CheckPosition(&level, unit, at)) continue;
                unit->core.position = fixed3_from_fixed2(at, 0);
                return unit;
            }
    return NULL;
}

static int test_unreachable_service_return(void) {
    for (int unreachable = 0; unreachable < 2; ++unreachable) {
        RtsGameModel *model = load();
        if (!model) return fail("load service return fixture");
        service_fixture();
        zmap_t *map = level.native_data;
        mobj_t *unit = service_unit(MT_UNIT_FIRE_TRUCK, fixed2_cell_center(map->territories[4].flag));
        if (!unit) return fail("spawn returning fire truck");
        think(0);
        zaitask_t *task = task_of(unit);
        if (!task || task->current != 4 || task->task != -1) return fail("idle service unit outside fort");
        task->target = 4;
        task->destination = 7;
        task->pending = true;
        task->execute_at = map->ai.clock + 1000;
        task->order = fixed3_xy(unit->core.position);
        if (unreachable) map->forts[0] = (ivec2_t){-10000, -10000};
        map->ai.delay = 0;
        think(1);
        if (task->task != 8 || task->target != 4 || task->destination != 7 ||
            task->pending || P_HasMoveOrder(unit) == (bool)unreachable)
            return fail("service return replaces pending order and preserves task coordinates");
        rts_game_model_destroy(model);
    }
    return 0;
}

static int test_unreachable_crane_assignment(void) {
    RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
    if (!model) return fail("load crane reservation fixture");
    service_fixture();
    mobj_t *building = nth(MT_REPAIR, -1, 0);
    if (!building) return fail("crane reservation building");
    Z_SetTeam(building, 1);
    building->hp = 0;
    zmap_t *map = level.native_data;
    mobj_t *crane = service_unit(MT_UNIT_CRANE, fixed2_cell_center(map->territories[4].flag));
    if (!crane) return fail("spawn crane reservation fixture");
    ivec2_t cell = fixed2_cell(fixed3_xy(crane->core.position));
    for (int y = -3; y <= 3; ++y)
        for (int x = -3; x <= 3; ++x)
            if ((x || y) && L_Contains(&level, cell.x + x, cell.y + y))
                level.blocked[L_Index(&level, cell.x + x, cell.y + y)] = 1;
    P_NavFree(&level);
    fixed2_t goal;
    if (Z_ServiceApproach(crane, building, &goal)) return fail("crane fixture has no reachable approach");
    mobj_t *other = service_unit(MT_UNIT_CRANE, fixed3_xy(building->core.position));
    if (!other || !Z_ServiceApproach(other, building, &goal)) return fail("second crane can reach building");
    think(0);
    zaitask_t *task = task_of(crane);
    zaitask_t *other_task = task_of(other);
    if (!task || !other_task) return fail("register crane reservation tasks");
    task->pending = true;
    task->enemy = other->id;
    task->execute_at = map->ai.clock + 10000;
    map->ai.delay = 0;
    think(1);
    if (task->task != 9 || task->service != building->id || task->pending || task->enemy || crane->z.service ||
        other_task->service == building->id)
        return fail("unreachable building remains assigned to crane");
    uint32_t crane_id = crane->id, building_id = building->id;
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
    uint32_t hash = G_ConsistencyExtra(0);
    if (!G_SaveGameBlob(&save, &size, "Crane assignment", &app, rts_game_model_ai(model), &hud) ||
        !G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud))
        return fail("save and load unreachable crane assignment");
    free(save);
    crane = P_MobjById(crane_id);
    building = Z_ServiceTarget(building_id);
    map = level.native_data;
    task = crane ? task_of(crane) : NULL;
    if (!crane || !building || !task || task->task != 9 || task->service != building_id ||
        G_ConsistencyExtra(0) != hash) return fail("saved crane reservation and hash survive load");
    building->hp = building->max_hp;
    map->ai.delay = 0;
    think(1);
    if (task->task != 8 || task->service) return fail("completed building releases unreachable crane assignment");
    rts_game_model_destroy(model);
    return 0;
}

static int test_unreachable_vehicle_repair(void) {
    for (int mode = 0; mode < 3; ++mode) {
        RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
        if (!model) return fail("load unreachable vehicle repair fixture");
        service_fixture();
        zmap_t *map = level.native_data;
        map->computer.intelligence = 126;
        mobj_t *facility = nth(MT_REPAIR, -1, 0);
        if (!facility) return fail("unreachable vehicle repair facility");
        Z_SetTeam(facility, 1);
        fixed2_t near = fixed2_add(fixed3_xy(facility->core.position), fixed2_from_cell((ivec2_t){6, 0}));
        mobj_t *tank = service_unit(MT_UNIT_MED_TANK, near);
        if (!tank) return fail("spawn unreachable damaged tank");
        tank->hp = tank->max_hp / 2 - 1;
        ivec2_t cell = fixed2_cell(fixed3_xy(tank->core.position));
        for (int y = -3; y <= 3; ++y)
            for (int x = -3; x <= 3; ++x)
                if ((x || y) && L_Contains(&level, cell.x + x, cell.y + y))
                    level.blocked[L_Index(&level, cell.x + x, cell.y + y)] = 1;
        P_NavFree(&level);
        fixed2_t goal;
        if (Z_ServiceApproach(tank, facility, &goal)) return fail("tank fixture has no reachable approach");
        think(0);
        zaitask_t *task = task_of(tank);
        if (!task) return fail("register unreachable damaged tank");
        task->target = 4;
        task->destination = 7;
        map->ai.delay = 0;
        think(1);
        if (task->task != 11 || task->pending || task->service || tank->z.service ||
            task->target != 4 || task->destination != 7 || (task->flags & 16))
            return fail("unreachable reserve vehicle retains repair assignment and task fields");
        uint32_t id = tank->id, facility_id = facility->id, hash = G_ConsistencyExtra(0);
        app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
        if (!G_SaveGameBlob(&save, &size, "Unreachable vehicle repair", &app, rts_game_model_ai(model), &hud) ||
            !G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud))
            return fail("save unreachable vehicle repair");
        free(save);
        tank = P_MobjById(id);
        facility = P_MobjById(facility_id);
        map = level.native_data;
        task = tank ? task_of(tank) : NULL;
        if (!task || !facility || task->task != 11 || G_ConsistencyExtra(0) != hash)
            return fail("unreachable repair assignment survives save and hash");
        for (int y = -3; y <= 3; ++y)
            for (int x = -3; x <= 3; ++x)
                if ((x || y) && L_Contains(&level, cell.x + x, cell.y + y))
                    level.blocked[L_Index(&level, cell.x + x, cell.y + y)] = 0;
        P_NavFree(&level);
        if (mode) {
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *mo = (mobj_t *)th;
                if (th->function == P_MobjThinker && mo->type_id == MT_REPAIR && mo != facility) Z_SetTeam(mo, 0);
            }
            if (mode == 1) Z_SetTeam(facility, 0);
            else facility->hp = 0;
            for (int i = 0; i < 5; ++i) { map->ai.delay = 0; think(1); }
            if (task->task == 11 || task->pending || tank->z.service)
                return fail("lost repair facility releases failed assignment");
            mobj_t *replacement = P_SpawnMobj(facility->core.position, MT_REPAIR);
            if (!replacement) return fail("spawn replacement repair facility");
            Z_SetTeam(replacement, 1);
            facility = replacement;
        }
        if (!Z_ServiceApproach(tank, facility, &goal)) return fail("repair route opens after load");
        for (int i = 0; i < 10 && tank->z.service != facility->id; ++i) { map->ai.delay = 0; think(1); }
        if (tank->z.service != facility->id)
            return fail("damaged vehicle retries repair after route or facility changes");
        rts_game_model_destroy(model);
    }
    return 0;
}

static int test_bridge_takeover_unreachable_return(void) {
    RtsGameModel *model = load_map("LEVEL14/LEVEL14.MAP");
    if (!model) return fail("load bridge takeover fixture");
    service_fixture();
    zmap_t *map = level.native_data;
    mobj_t *bridge = nth(MT_BRIDGE, Z_NEUTRAL, 0);
    if (!bridge || !map->bridges[bridge->z.bridge - 1].cpu_rebuild)
        return fail("bridge takeover target");
    bridge->hp = 0;
    mobj_t *old = service_unit(MT_UNIT_CRANE, fixed2_cell_center(map->territories[4].flag));
    mobj_t *near = service_unit(MT_UNIT_CRANE, fixed3_xy(bridge->core.position));
    if (!old || !near) return fail("spawn bridge takeover cranes");
    think(0);
    zaitask_t *previous = task_of(old), *next = task_of(near);
    if (!previous || !next) return fail("register bridge takeover tasks");
    previous->task = 9;
    previous->service = bridge->id;
    previous->pending = true;
    previous->execute_at = map->ai.clock + 10000;
    map->forts[0] = (ivec2_t){-10000, -10000};
    map->ai.delay = 0;
    think(1);
    if (previous->task != 8 || previous->pending || previous->service || old->z.service ||
        next->task != 9 || (next->service != bridge->id && near->z.service != bridge->id))
        return fail("bridge takeover clears displaced pending assignment when fort is unreachable");
    for (int i = 0; i < 3; ++i) think(1);
    if (previous->service == bridge->id || old->z.service == bridge->id ||
        (next->service != bridge->id && near->z.service != bridge->id))
        return fail("displaced crane does not reclaim bridge");
    rts_game_model_destroy(model);
    return 0;
}

/* 0x9c7f2 stops at the first crane that cannot take any bridge. */
static int test_bridge_scan_stops(void) {
    RtsGameModel *model = load_map("LEVEL14/LEVEL14.MAP");
    if (!model) return fail("bridge scan load");
    service_fixture();
    zmap_t *map = level.native_data;
    mobj_t *bridge = nth(MT_BRIDGE, Z_NEUTRAL, 0);
    if (!bridge || !map->bridges[bridge->z.bridge - 1].cpu_rebuild) return fail("bridge scan target");
    for (int i = 0; i < Z_BRIDGES; ++i)
        if (i != bridge->z.bridge - 1) map->bridges[i].cpu_rebuild = false;
    bridge->hp = 0;
    fixed2_t centre = fixed3_xy(bridge->core.position);
    mobj_t *old = service_unit(MT_UNIT_CRANE, centre);
    mobj_t *far = service_unit(MT_UNIT_CRANE, fixed2_cell_center(map->territories[4].flag));
    mobj_t *near = service_unit(MT_UNIT_CRANE, centre);
    if (!old || !far || !near) return fail("bridge scan cranes");
    /* Place the existing owner between the first and second candidate. */
    old->core.position = fixed3_from_fixed2(fixed2_add(centre, (fixed2_t){FIXED_ONE * 3, 0}), 0);
    near->core.position = fixed3_from_fixed2(centre, 0);
    if (fixed2_distance_squared64(fixed3_xy(far->core.position), centre) <=
        fixed2_distance_squared64(fixed3_xy(old->core.position), centre))
        return fail("bridge scan first crane is farther away");
    think(0);
    zaitask_t *owner = task_of(old), *first = task_of(far), *second = task_of(near);
    if (!owner || !first || !second) return fail("bridge scan register");
    owner->task = 9; owner->service = bridge->id; owner->pending = true;
    owner->execute_at = map->ai.clock + 10000;
    map->ai.delay = 0;
    think(1);
    if (owner->task != 9 || owner->service != bridge->id || second->task == 9 || near->z.service)
        return fail("farther first crane ends bridge pass");
    far->hp = 0;
    map->ai.delay = 0;
    think(1);
    if (second->task != 9 || (second->service != bridge->id && near->z.service != bridge->id))
        return fail("closer crane takes over on next bridge pass");
    rts_game_model_destroy(model);
    puts("PASS: z bridge search stops at first unsuccessful crane");
    return 0;
}

static int test_bridge_and_crane(void) {
    RtsGameModel *model = load_map("LEVEL14/LEVEL14.MAP");
    if (!model) return fail("bridge campaign load");
    service_fixture();
    zmap_t *map = level.native_data;
    mobj_t *bridge = nth(MT_BRIDGE, Z_NEUTRAL, 0);
    if (!bridge || bridge->hp != 600 || bridge->z.bridge != 1 || !map->bridges[0].cpu_rebuild || bridge->z.hold)
        return fail("LEVEL14 bridge slot, health and CPU eligibility");
    fixed3_t firing_position = bridge->core.position;
    firing_position.x -= FIXED_ONE;
    mobj_t *tank = P_SpawnMobj(firing_position, MT_UNIT_LIGHT_TANK);
    if (!tank) return fail("spawn bridge attacker");
    Z_SetTeam(tank, 0);
    if (!Z_Attack(tank, &tank->info->attack, bridge)) return fail("fire shell at bridge");
    mobj_t *shot = nth(MT_SHELL, 0, 0);
    if (!shot) return fail("bridge shell exists");
    P_ExplodeMissile(shot);
    if (bridge->hp != 550)
        return fail("shell deals its direct damage to a bridge exactly once");
    P_RemoveMobj(tank);
    P_DamageMobj(bridge, NULL, bridge->hp);
    ivec2_t deck = {368 / Z_TILE + 2, 304 / Z_TILE + 1};
    if (!level.blocked[L_Index(&level, deck.x, deck.y)] ||
        (map->terrain[deck.y * Z_MAP_STRIDE + deck.x] & 0x7f) != 0x2f || !nth(MT_BRIDGE_DEBRIS, -1, 0))
        return fail("bridge destruction blocks the deck and leaves native debris");
    mobj_t *crane = service_unit(MT_UNIT_CRANE, fixed3_xy(bridge->core.position));
    if (!crane) return fail("crane fixture at bridge approach");
    think(0); think(1);
    if (crane->z.service != bridge->id || task_of(crane)->task != 9)
        return fail("CPU sends its crane to the destroyed bridge");
    bool deploying = false, working = false, stowing = false;
    for (int i = 0; i < 10 * RTS_TICRATE && crane->z.service; ++i) {
        if (!tick(model, 1)) return fail("crane work simulation");
        if (crane->core.state_id != S_CRANE_WORK) continue;
        int frame = crane->core.state_frame % Z_CRANE_SITE_FRAMES;
        int site = crane->core.state_frame / Z_CRANE_SITE_FRAMES;
        if (site < Z_CRANE_SOUTH || site > Z_CRANE_EAST) return fail("native bridge approach pose");
        if (frame < Z_CRANE_POSES && !working && !bridge->z.service_work) deploying = true;
        if (frame >= Z_CRANE_WORK_FRAME && deploying && bridge->z.service_work > 0) working = true;
        if (frame >= Z_CRANE_POSES && frame < Z_CRANE_WORK_FRAME && working &&
            bridge->z.service_work >= bridge->max_hp) stowing = true;
    }
    if (!deploying || !working || !stowing) return fail("crane deploys, moves its hook, then stows");
    for (int i = 0; i < 15 * RTS_TICRATE && bridge->hp != bridge->max_hp; ++i)
        if (!tick(model, 1)) return fail("bridge reconstruction simulation");
    if (bridge->hp != bridge->max_hp || level.blocked[L_Index(&level, deck.x, deck.y)])
        return fail("crane rebuilds the bridge and opens its deck");
    for (int i = 0; nth(MT_BRIDGE_DEBRIS, -1, i); ++i)
        if (nth(MT_BRIDGE_DEBRIS, -1, i)->z.bridge == bridge->z.bridge)
            return fail("reconstruction clears the bridge's debris");
    puts("PASS: z native bridge records, crane dispatch and rebuilt crossing");
    rts_game_model_destroy(model);
    return 0;
}

static int test_automatic_bridge(void) {
    RtsGameModel *model = load_map("LEVEL31/LEVEL31.MAP");
    if (!model) return fail("automatic bridge map load");
    service_fixture();
    zmap_t *map = level.native_data;
    mobj_t *bridge = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->type_id == MT_BRIDGE && mo->z.bridge == 1) bridge = mo;
    }
    if (!bridge || bridge->hp || bridge->z.hold != 58 * 17 + 1)
        return fail("LEVEL31 slot 0 starts collapsed with its native timer");
    irect_t bounds = map->bridges[0].bounds;
    size_t deck = L_Index(&level, bounds.x / Z_TILE + 1, bounds.y / Z_TILE + 1);
    if (!level.blocked[deck]) return fail("automatic bridge starts with a closed deck");

    zaitask_t *reservation = &map->ai.tasks[0];
    *reservation = (zaitask_t){.pending = true, .service = bridge->id};
    Z_BridgeTick(bridge);
    if (bridge->z.hold != 58 * 17 + 1) return fail("queued crane reserves automatic bridge");
    *reservation = (zaitask_t){0};
    mobj_t *crane = service_unit(MT_UNIT_CRANE, fixed3_xy(bridge->core.position));
    if (!crane) return fail("automatic bridge crane fixture");
    crane->z.service = bridge->id;
    Z_BridgeTick(bridge);
    if (bridge->z.hold != 58 * 17 + 1) return fail("active crane reserves automatic bridge");
    P_RemoveMobj(crane);

    if (!tick(model, 422) || bridge->hp || bridge->z.hold != 3 || !level.blocked[deck])
        return fail("bridge stays closed while its native stock remains");
    if (!tick(model, 1) || bridge->hp || bridge->z.hold || !bridge->z.service_ticks || level.blocked[deck])
        return fail("timer expiry opens the deck and starts segment effects before HP returns");
    uint32_t id = bridge->id;
    int effects = bridge->z.service_ticks;
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
    if (!G_SaveGameBlob(&save, &size, "Rebuilding bridge", &app, rts_game_model_ai(model), &hud))
        return fail("save automatic reconstruction");
    if (!tick(model, RTS_TICRATE) || bridge->hp != 600 || bridge->z.service_ticks)
        return fail("uninterrupted segment effects finish");
    uint32_t finished_hash = G_Consistency();
    if (!G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud))
        return fail("load automatic reconstruction");
    free(save);
    bridge = Z_ServiceTarget(id);
    if (!bridge || bridge->hp || bridge->z.service_ticks != effects || level.blocked[deck] ||
        !tick(model, RTS_TICRATE) || bridge->hp != 600 || bridge->z.service_ticks ||
        bridge->z.hold != 58 * 17 + 1 || G_Consistency() != finished_hash)
        return fail("restored effects replay completion and reset the bridge timer");
    bridge->hp = 0;
    Z_BridgeDamage(bridge);
    for (int i = 0; i < 64; ++i)
        if (!P_SpawnMobj((fixed3_t){0}, MT_BUILDING_REBUILD)) return fail("fill reconstruction effect slots");
    if (Z_RebuildSlotAvailable()) return fail("reconstruction effect slots are full");
    Z_RebuildBridge(bridge);
    if (bridge->hp != 600 || bridge->z.service_ticks || level.blocked[deck] ||
        bridge->z.hold != 58 * 17 + 1) return fail("full effect pool immediately restores the bridge");
    puts("PASS: z native bridge timer, crane reservation, segment effects and save/load");
    rts_game_model_destroy(model);
    return 0;
}

static int test_task_seven(void) {
    RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
    if (!model) return fail("task 7 campaign load");
    service_fixture();
    mobj_t *facility = nth(MT_REPAIR, -1, 0);
    if (!facility) return fail("task 7 building fixture");
    Z_SetTeam(facility, 1);
    zmap_t *map = level.native_data;
    ivec2_t fort_exit = ivec2_add(map->forts[0], (ivec2_t){80,200});
    fixed2_t goal = fixed2_scale(fixed2_from_cell(fort_exit), FIXED_ONE / Z_TILE);
    mobj_t *unit = service_unit(MT_UNIT_FIRE_TRUCK, goal);
    if (!unit) return fail("task 7 unit fixture");
    think(0); think(1);
    zaitask_t *task = task_of(unit);
    if (!task) return fail("task 7 task fixture");
    /* The executable has a task-7 consumer but no confirmed assignment. */
    task->task = 7;
    task->idle = 0;
    unit->target = facility;
    if (!P_MoveUnitTo(&level, unit, goal)) return fail("task 7 movement fixture");
    facility->hp--;
    think(1);
    if (task->task != 7 || unit->target != facility) return fail("task 7 keeps a damaged owned building");
    facility->hp = facility->max_hp;
    think(1);
    if (task->task != 8 || unit->target) return fail("task 7 returns to fort at full HP");
    facility->hp--;
    ivec2_t origin = Z_BuildingOrigin(facility);
    int territory = Z_AITerritory(map, fixed2_scale(fixed2_from_cell(origin), FIXED_ONE / Z_TILE));
    if (territory < 0) return fail("task 7 territory fixture");
    map->territories[territory].team = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *flag = (mobj_t *)th;
        if (th->function == P_MobjThinker && flag->type_id == MT_FLAG && flag->z.territory == territory + 1)
            Z_SetTeam(flag, 0);
    }
    task->task = 7;
    task->idle = 0;
    unit->target = facility;
    think(1);
    if (task->task != 8 || unit->target) return fail("task 7 returns when building territory changes hands");
    task->task = 7;
    task->idle = 0;
    task->pending = true;
    task->service = facility->id;
    task->enemy = facility->id;
    task->execute_at = map->ai.clock + 10000;
    unit->target = facility;
    map->forts[0] = (ivec2_t){-10000, -10000};
    map->ai.delay = 0;
    think(1);
    if (task->task != 8 || task->pending || task->service || task->enemy || unit->target)
        return fail("unreachable service return cancels the superseded pending order");
    puts("PASS: z task 7 retains damaged owned buildings and returns when healed");
    rts_game_model_destroy(model);
    return 0;
}

/* 0x9c373 stops the repair pass if its first vehicle has no nearby bay. */
static int test_repair_scan_stops(void) {
    RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
    if (!model) return fail("repair scan load");
    service_fixture();
    mobj_t *facility = nth(MT_REPAIR, -1, 0);
    if (!facility) return fail("repair scan facility");
    for (int i = 0; nth(MT_REPAIR, -1, i); ++i) Z_SetTeam(nth(MT_REPAIR, -1, i), 0);
    Z_SetTeam(facility, 1);
    mobj_t *far = service_unit(MT_UNIT_MED_TANK, fixed3_xy(facility->core.position));
    mobj_t *near = service_unit(MT_UNIT_MED_TANK, fixed3_xy(facility->core.position));
    if (!far || !near) return fail("repair scan vehicles");
    far->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){1,1}), 0);
    ivec2_t origin = Z_BuildingOrigin(facility);
    isize2_t size = facility->info->footprint;
    ivec2_t centre = ivec2_add(origin, (ivec2_t){size.w * 8 - 8, size.h * 8 - 8});
    if (ivec2_distance_squared64(Z_AITopLeft(far), centre) < 256 * 256)
        far->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){level.width - 2,level.height - 2}), 0);
    if (ivec2_distance_squared64(Z_AITopLeft(far), centre) < 256 * 256 ||
        ivec2_distance_squared64(Z_AITopLeft(near), centre) >= 256 * 256)
        return fail("repair scan distance fixtures");
    far->hp = far->max_hp / 2 - 1;
    near->hp = near->max_hp / 2 - 1;
    think(0); think(1);
    zaitask_t *first = task_of(far), *second = task_of(near);
    if (!first || !second || (first->flags & 16) || (second->flags & 16) ||
        first->task != -1 || second->task != -1 || near->z.service)
        return fail("first out-of-range vehicle stops repair pass");
    far->hp = far->max_hp;
    think(1);
    if (second->task != 11 || near->z.service != facility->id)
        return fail("next repair pass can service the nearby vehicle");
    rts_game_model_destroy(model);
    puts("PASS: z out-of-range vehicle stops the repair pass");
    return 0;
}

static int test_full_health_repair(void) {
    for (int mode = 0; mode < 3; ++mode) {
        bool queued = mode == 1;
        RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
        if (!model) return fail("full-health repair load");
        service_fixture();
        mobj_t *facility = nth(MT_REPAIR, -1, 0);
        if (!facility) return fail("full-health repair facility");
        Z_SetTeam(facility, 1);
        mobj_t *tank = service_unit(MT_UNIT_MED_TANK, fixed3_xy(facility->core.position));
        if (!tank) return fail("full-health repair tank");
        if (mode == 2) tank->hp--;
        if (queued) {
            ticcmd_t move = {.order = TC_MOVE, .position = tank->core.position, .count = 1, .units = {tank->id}};
            G_RunTiccmd(1, &move);
        }
        ticcmd_t repair = {.order = TC_REPAIR, .target = facility->id, .position = facility->core.position,
                           .queued = queued, .count = 1, .units = {tank->id}};
        G_RunTiccmd(1, &repair);
        if (queued && !tank->z.route.count) return fail("full-health repair is queued");
        if (queued) {
            uint32_t tank_id = tank->id, facility_id = facility->id;
            app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t bytes = 0;
            if (!G_SaveGameBlob(&save, &bytes, "Full-health repair", &app, rts_game_model_ai(model), &hud) ||
                !G_LoadGameBlob(save, bytes, &app, rts_game_model_ai(model), &hud))
                return fail("save queued full-health repair");
            free(save); tank = P_MobjById(tank_id); facility = P_MobjById(facility_id);
            if (!tank || !facility || !tank->z.route.count) return fail("restore queued full-health repair");
        }
        if (mode == 2) tank->hp = tank->max_hp; /* Health changes during approach. */
        for (int i = 0; i < 8 * RTS_TICRATE && tank->z.service_work >= 0; ++i)
            if (!tick(model, 1)) return fail("full-health tank approaches repair bay");
        const zmap_t *map = level.native_data;
        if (tank->z.service_work != -(2 * 880 / map->production_speed) ||
            tank->hp != tank->max_hp || tank->z.service != facility->id)
            return fail("full-health tank enters friendly repair bay");
        for (int i = 0; i < 15 * RTS_TICRATE && tank->z.service; ++i)
            if (!tick(model, 1)) return fail("full-health repair completes");
        if (tank->z.service || tank->hp != tank->max_hp || !(tank->traits & MF_MOBILE))
            return fail("full-health tank leaves repair bay");
        rts_game_model_destroy(model);
    }
    puts("PASS: z full-health vehicles accept immediate and queued repair orders");
    return 0;
}

static int test_repair_facility(void) {
    RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
    if (!model) return fail("repair campaign load");
    service_fixture();
    mobj_t *facility = nth(MT_REPAIR, -1, 0);
    if (!facility) return fail("native repair facility fixture");
    Z_SetTeam(facility, 1);
    mobj_t *tank = service_unit(MT_UNIT_MED_TANK, fixed3_xy(facility->core.position));
    if (!tank) return fail("tank fixture near repair bay");
    P_DamageMobj(tank, NULL, tank->max_hp / 2);
    if (!tank->z.body_tracked || tank->z.body_speed != 34 || tank->z.body_accuracy != 68 || tank->z.body_fire != 59)
        return fail("repair fixture has actual body degradation");
    think(0); think(1);
    if (tank->z.service) return fail("exactly half health does not trigger repairs");
    zaitask_t *task = task_of(tank);
    if (!task || task->task != -1) return fail("register idle repair candidate");
    task->pending = true;
    task->execute_at = ((zmap_t *)level.native_data)->ai.clock + 1000;
    task->order = fixed3_xy(tank->core.position);
    tank->hp--;
    think(1);
    if (tank->z.service != facility->id || task->task != 11 ||
        task->execute_at >= ((zmap_t *)level.native_data)->ai.clock + 1000)
        return fail("damaged reserve replaces its queued order with repair");
    for (int i = 0; i < 4 * RTS_TICRATE && tank->z.service_work >= 0; ++i)
        if (!tick(model, 1)) return fail("repair approach simulation");
    if (tank->z.service_work >= 0) return fail("tank enters the repair bay");
    if (tank->hp >= tank->max_hp || tank->z.body_speed != 40 || tank->z.body_base_speed != 40 ||
        tank->z.body_accuracy != 80 || tank->z.body_fire != 59)
        return fail("bay entry restores speed and accuracy before health, retaining fire rate");
    uint32_t tank_id = tank->id, facility_id = facility->id;
    int remaining = tank->z.service_work;
    app_t app = {0}; hudtext_t hud = {0}; void *save = NULL; size_t size = 0;
    if (!G_SaveGameBlob(&save, &size, "Vehicle in repair", &app, rts_game_model_ai(model), &hud) ||
        !G_LoadGameBlob(save, size, &app, rts_game_model_ai(model), &hud)) return fail("save active vehicle repair");
    free(save);
    tank = P_MobjById(tank_id); facility = P_MobjById(facility_id);
    if (!tank || !facility || tank->z.service != facility_id || tank->z.service_work != remaining ||
        tank->z.body_speed != 40 || tank->z.body_base_speed != 40 || tank->z.body_accuracy != 80 || tank->z.body_fire != 59)
        return fail("restore bay occupant and exact timer");
    Z_SetTeam(facility, 0);
    if (!tick(model, 1) || tank->z.service || !(tank->traits & MF_MOBILE) || tank->hp == tank->max_hp)
        return fail("loss of the bay releases the tank with its current health");
    Z_SetTeam(facility, 1);
    tank->hp = 40;
    for (int i = 0; i < 15 * RTS_TICRATE && (tank->z.service || tank->hp != tank->max_hp); ++i)
        if (!tick(model, 1)) return fail("bay release simulation");
    if (tank->z.service || tank->hp != tank->max_hp)
        return fail("friendly repair bay restores health and releases the tank");
    P_DamageMobj(tank, NULL, tank->max_hp / 4);
    if (tank->z.body_speed != 36 || tank->z.body_accuracy != 72 || tank->z.body_fire != 53)
        return fail("new damage scales restored speed and accuracy but retained fire rate");
    P_RemoveMobj(tank);
    mobj_t *apc = service_unit(MT_UNIT_APC, fixed3_xy(facility->core.position));
    if (!apc) return fail("reboarded APC repair fixture");
    apc->z.driver = MT_UNIT_GRUNT - MT_UNITS + 1;
    P_DamageMobj(apc, NULL, apc->max_hp / 4);
    if (!Z_EjectCrew(apc)) return fail("damaged APC exits before repair");
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->team == 1 && Z_IsRobot(Z_UnitType(mo))) P_RemoveMobj(mo);
    }
    mobj_t *psycho = P_SpawnMobj(apc->core.position, MT_UNIT_PSYCHO);
    if (!psycho) return fail("APC replacement driver for repair");
    Z_SetTeam(psycho, 1);
    if (!Z_DetourBoard(psycho, apc)) return fail("replacement driver boards APC for repair");
    P_DamageMobj(apc, NULL, apc->max_hp / 4 + 1);
    if (apc->z.body_speed != 38 || apc->z.body_base_speed != 45 || apc->z.body_fire != 83)
        return fail("reboarded APC has independently damaged speed and fire");
    fixed2_t goal;
    if (!Z_ServiceApproach(apc, facility, &goal) || !Z_ServiceOrder(apc, facility, goal))
        return fail("reboarded APC starts repair order");
    for (int i = 0; i < 8 * RTS_TICRATE && apc->z.service_work >= 0; ++i)
        if (!tick(model, 1)) return fail("reboarded APC approaches repair bay");
    if (apc->z.service_work >= 0 || apc->z.body_speed != 45 ||
        apc->z.body_accuracy != Z_UnitAccuracy(MT_UNIT_PSYCHO - MT_UNITS) || apc->z.body_fire != 83)
        return fail("repair bay restores speed retained when APC was boarded");
    puts("PASS: z reserve repair threshold, bay ownership and release");
    rts_game_model_destroy(model);
    return 0;
}

static int test_building_service(void) {
    RtsGameModel *model = load_map("LEVEL12/LEVEL12.MAP");
    if (!model) return fail("building service campaign load");
    service_fixture();
    mobj_t *facility = nth(MT_REPAIR, -1, 0);
    if (!facility) return fail("building service fixture");
    Z_SetTeam(facility, 1);
    mobj_t *crane = service_unit(MT_UNIT_CRANE, fixed3_xy(facility->core.position));
    if (!crane) return fail("crane fixture near destroyed building");
    P_DamageMobj(facility, NULL, facility->hp);
    if (facility->remove || facility->core.state_id != S_REPAIR_WRECK)
        return fail("ruin stays on the map with its native wreck state");
    ticcmd_t move = {.order = TC_MOVE, .position = crane->core.position, .count = 1, .units = {crane->id}};
    G_RunTiccmd(1, &move);
    zroute_t previous = crane->z.route;
    fixed3_t crane_position = crane->core.position;
    crane->core.position = (fixed3_t){-FIXED_FROM_INT(100), -FIXED_FROM_INT(100), 0};
    ticcmd_t unreachable = {.order = TC_REPAIR, .target = facility->id, .position = facility->core.position,
                            .count = 1, .units = {crane->id}};
    G_RunTiccmd(1, &unreachable);
    if (memcmp(&crane->z.route, &previous, sizeof(previous)) || crane->z.service)
        return fail("unreachable repair preserves the active order");
    unreachable.queued = true;
    G_RunTiccmd(1, &unreachable);
    P_ClearMove(crane); crane->movement.order_arrived = true;
    Z_RouteTick(crane);
    if (crane->z.route.count || crane->z.route.active || crane->z.service)
        return fail("unreachable queued repair is skipped");
    crane->core.position = crane_position;
    G_RunTiccmd(1, &move);
    ticcmd_t repair = {.order = TC_ORDER, .position = facility->core.position, .queued = true,
                       .count = 1, .units = {crane->id}};
    G_RunTiccmd(1, &repair);
    if (crane->z.route.count != 1 || crane->z.route.steps[0].order != TC_REPAIR ||
        crane->z.route.steps[0].target != facility->id) return fail("queued ground click resolves wreck ID");
    P_ClearMove(crane); crane->movement.order_arrived = true;
    Z_RouteTick(crane);
    if (crane->z.service != facility->id) return fail("queued wreck order starts crane service");
    Z_CancelService(crane); P_ClearMove(crane); crane->z.route = (zroute_t){0};
    think(0); think(1);
    if (crane->z.service != facility->id) return fail("crane gets the dead building before bridge work");
    for (int i = 0; i < 8 * RTS_TICRATE && crane->core.state_id != S_CRANE_WORK; ++i)
        if (!tick(model, 1)) return fail("building crane approach simulation");
    if (crane->core.state_id != S_CRANE_WORK || crane->core.state_frame / Z_CRANE_SITE_FRAMES != Z_CRANE_BUILDING)
        return fail("ruin uses the building work poses");
    for (int i = 0; i < 12 * RTS_TICRATE && facility->core.state_id != S_REPAIR; ++i)
        if (!tick(model, 1)) return fail("facility reconstruction simulation");
    if (facility->hp != facility->max_hp || facility->core.state_id != S_REPAIR ||
        !(facility->traits & MF_SELECTABLE))
        return fail("crane restores the destroyed repair facility");
    puts("PASS: z native building reconstruction and wreck state");
    rts_game_model_destroy(model);
    return 0;
}

static int test_building_alert(void) {
    RtsGameModel *model = load();
    if (!model) return fail("building alert campaign load");
    service_fixture();
    mobj_t *factory = nth(MT_ROBOT_FACTORY, -1, 0);
    if (!factory) return fail("building alert fixture");
    Z_SetTeam(factory, 1);
    zmap_t *map = level.native_data;
    mobj_t *defender = service_unit(MT_UNIT_GRUNT, fixed3_xy(factory->core.position));
    mobj_t *enemy = service_unit(MT_UNIT_GRUNT, fixed2_cell_center(map->territories[8].flag));
    if (!defender || !enemy) return fail("building alert unit fixtures");
    Z_SetTeam(enemy, 0);
    P_DamageMobj(factory, enemy, 1);
    think(0); think(1);
    if (defender->attack.target != enemy) return fail("a struck building calls its local defenders to the attacker");
    puts("PASS: z building damage triggers the local reserve response");
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    return test_unreachable_service_return() || test_unreachable_crane_assignment() ||
           test_unreachable_vehicle_repair() || test_bridge_takeover_unreachable_return() ||
           test_bridge_scan_stops() || test_bridge_and_crane() || test_automatic_bridge() ||
           test_task_seven() || test_repair_scan_stops() || test_full_health_repair() ||
           test_repair_facility() || test_building_service() || test_building_alert();
}
