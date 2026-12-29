#include "sc_local.h"

/* A worker may cross only the exact, otherwise-clear cells of its live site.
 * `site` is supplied by the attached or outgoing worker state; no global map
 * cell is opened for navigation or any other unit. */
bool sc_scv_work_cell_allowed(const mobj_t *worker, const mobj_t *site, int x, int y) {
    if (!worker || !site || worker->type_id != MT_SCV || site->remove || site->hp <= 0 ||
        worker->sc.work.site != site->id || !L_Contains(&level, x, y)) return false;
    const sc_work_t *work = &worker->sc.work;
    bool attached = work->phase >= SC_WORK_FIND_POINT && work->phase <= SC_WORK_DRILL &&
        worker->target == site && site->target == worker;
    bool exiting = work->phase == SC_WORK_EXIT && (work->flags & SC_WORK_EXITING) && worker->target != site;
    if (!attached && !exiting) return false;
    irect_t footprint = P_MobjCells(site);
    ivec2_t local = {x - footprint.x, y - footprint.y};
    if (!irect_contains(footprint, (ivec2_t){x, y}) || !site->info ||
        local.x >= footprint.w || local.y >= footprint.h ||
        (site->info->foundation && site->info->foundation[local.y * footprint.w + local.x] != 'x')) return false;
    size_t index = L_Index(&level, x, y);
    if ((level.blocked && level.blocked[index]) || !level.cell_solid ||
        level.cell_solid[index] != SC_SOLID_BUILDING) return false;
    int cls = P_MobjMoveClass(worker);
    if (level.speeds && cls > 0 && cls < level.speeds->class_count) {
        int effect = level.cell_effect ? level.cell_effect[index] : 255;
        int speed = effect < 8 ? level.speeds->overlay[cls][effect] :
            level.speeds->terrain[cls][(level.cell_terrain ? level.cell_terrain[index] : 15) & 15];
        if (speed <= 0) return false;
    }
    return true;
}

bool sc_scv_working(const mobj_t *worker, const mobj_t *site) {
    return worker && site && worker->type_id == MT_SCV && worker->sc.work.site == site->id &&
        worker->sc.work.phase >= SC_WORK_FIND_POINT && worker->sc.work.phase <= SC_WORK_DRILL &&
        worker->target == site && site->target == worker && !site->remove && site->hp > 0 &&
        site->production && site->production->placed && site->production->actor_id == site->type_id;
}

const mobj_t *sc_scv_work_exit_site(const mobj_t *worker) {
    if (!worker || worker->type_id != MT_SCV || worker->sc.work.phase != SC_WORK_EXIT ||
        !(worker->sc.work.flags & SC_WORK_EXITING) || !P_HasMoveOrder(worker)) return NULL;
    return P_MobjById(worker->sc.work.site);
}

static fixed2_t pixel_point(int x, int y) {
    return (fixed2_t){SC_PIXELS(x), SC_PIXELS(y)};
}

static int pixel_x(fixed_t x) {
    return (int)(((int64_t)x * 32 + FIXED_ONE / 2) / FIXED_ONE);
}

static int random_range(int low, int high) {
    if (high <= low) return low;
    uint32_t range = (uint32_t)(high - low + 1);
    return low + (int)(((uint64_t)sc_random() * range) >> 15);
}

static bool segment_fits(const mobj_t *worker, const mobj_t *site, int x, int y) {
    fixed2_t from = fixed3_xy(worker->core.position), to = pixel_point(x, y);
    int ax = pixel_x(to.x - from.x), ay = pixel_x(to.y - from.y);
    int steps = SDL_max(abs(ax), abs(ay)) / 8 + 1;
    for (int i = 1; i <= steps; ++i) {
        fixed2_t at = {from.x + (fixed_t)((int64_t)(to.x - from.x) * i / steps),
                       from.y + (fixed_t)((int64_t)(to.y - from.y) * i / steps)};
        if (!P_CheckPositionSCVWork(worker, at, site)) return false;
    }
    return true;
}

static bool choose_work_target(mobj_t *worker, mobj_t *site, int *out_x, int *out_y) {
    if (!sc_scv_working(worker, site) || !out_x || !out_y) return false;
    isize2_t sprite = {0, 0};
    if (!sc_scv_sprite_size(site->type_id, &sprite) || sprite.w <= 0 || sprite.h <= 0) return false;
    fixed2_t centre = fixed3_xy(site->core.position);
    int cx = pixel_x(centre.x), cy = pixel_x(centre.y);
    irect_t bounds = sc_unit(worker)->bounds;
    int left = cx - sprite.w / 2, top = cy - sprite.h / 2;
    int right = left + sprite.w - 1, bottom = top + sprite.h - 1;
    int x = random_range(left, right), y = random_range(top, bottom);
    x = SDL_max(-bounds.x, SDL_min(x, level.width * 32 - (bounds.x + bounds.w)));
    y = SDL_max(-bounds.y, SDL_min(y, (level.height - 1) * 32 - (bounds.y + bounds.h)));
    if (segment_fits(worker, site, x, y)) { *out_x = x; *out_y = y; return true; }

    isize2_t placement = sc_unit(site)->placement;
    if (placement.w <= 0 || placement.h <= 0) return false;
    int placement_left = cx - placement.w / 2, placement_top = cy - placement.h / 2;
    int placement_right = placement_left + placement.w - 1, placement_bottom = placement_top + placement.h - 1;
    int inside_left = placement_left - bounds.x + 1;
    int inside_top = placement_top - bounds.y + 1;
    int inside_right = placement_right - (bounds.x + bounds.w - 1) - 1;
    int inside_bottom = placement_bottom - (bounds.y + bounds.h - 1) - 1;
    inside_left = SDL_max(inside_left, left);
    inside_top = SDL_max(inside_top, top);
    inside_right = SDL_min(inside_right, right);
    inside_bottom = SDL_min(inside_bottom, bottom);
    if (inside_right < inside_left || inside_bottom < inside_top) return false;
    x = random_range(inside_left, inside_right);
    y = random_range(inside_top, inside_bottom);
    x = SDL_max(-bounds.x, SDL_min(x, level.width * 32 - (bounds.x + bounds.w)));
    y = SDL_max(-bounds.y, SDL_min(y, (level.height - 1) * 32 - (bounds.y + bounds.h)));
    if (!segment_fits(worker, site, x, y)) return false;
    *out_x = x; *out_y = y;
    return true;
}

static int terrain_speed_for_work(mobj_t *worker) {
    ivec2_t cell = fixed2_cell(fixed3_xy(worker->core.position));
    if (!L_Contains(&level, cell.x, cell.y)) return 0;
    int index = L_Index(&level, cell.x, cell.y);
    int cls = P_MobjMoveClass(worker);
    if (level.speeds && cls > 0 && cls < level.speeds->class_count) {
        int effect = level.cell_effect ? level.cell_effect[index] : 255;
        return effect < 8 ? level.speeds->overlay[cls][effect] :
            level.speeds->terrain[cls][(level.cell_terrain ? level.cell_terrain[index] : 15) & 15];
    }
    return 100;
}

static bool move_one_frame(mobj_t *worker, const mobj_t *site, int goal_x, int goal_y) {
    int walk = mobjinfo[MT_SCV].seestate;
    if (walk > 0 && worker->core.state_id != walk) P_SetMobjState(worker, walk);
    fixed2_t from = fixed3_xy(worker->core.position), goal = pixel_point(goal_x, goal_y);
    fixed2_t delta = fixed2_sub(goal, from);
    fixed_t distance = fixed2_length(delta);
    if (distance <= FIXED_LIT(0.01)) return true;
    int terrain = terrain_speed_for_work(worker);
    int speed = sc_unit(worker)->speed;
    if (terrain <= 0 || speed <= 0) return false;
    fixed_t step = (fixed_t)((int64_t)speed * terrain * FIXED_ONE / (256 * 100 * 32));
    if (step < 1) step = 1;
    if (step > distance) step = distance;
    fixed2_t next = {from.x + (fixed_t)((int64_t)delta.x * step / distance),
                     from.y + (fixed_t)((int64_t)delta.y * step / distance)};
    if (step == distance) next = goal;
    if (!P_TryMoveSCVWork(worker, fixed3_with_xy(worker->core.position, next), site)) return false;
    fixed2_t face = fixed2_sub(goal, next);
    if (face.x || face.y) worker->core.angle = P_PointToAngle(face.x, face.y);
    return true;
}

static bool work_target_reached(const mobj_t *worker, int x, int y) {
    fixed2_t delta = fixed2_sub(pixel_point(x, y), fixed3_xy(worker->core.position));
    return fixed2_length(delta) < SC_PIXELS(21);
}

static bool inside_site(const mobj_t *worker, const mobj_t *site) {
    irect_t footprint = P_MobjCells(site);
    const sc_unit_t *type = sc_unit(worker);
    if (!type) return false;
    int x = pixel_x(worker->core.position.x) + type->bounds.x;
    int y = pixel_x(worker->core.position.y) + type->bounds.y;
    irect_t body = {x, y, type->bounds.w, type->bounds.h};
    irect_t building = {footprint.x * 32, footprint.y * 32, footprint.w * 32, footprint.h * 32};
    return body.x < building.x + building.w && building.x < body.x + body.w &&
           body.y < building.y + building.h && building.y < body.y + body.h;
}

/* A detach may start inside blocked site cells. Select the nearest
 * unoccupied legal perimeter point with a direct terrain-clear segment. */
static bool choose_exit_bay(const mobj_t *worker, const mobj_t *site, fixed2_t *bay) {
    irect_t footprint = P_MobjCells(site);
    int cls = P_MobjMoveClass(worker);
    ivec2_t cells[256];
    int count = P_NavRing(&level, cls, (ivec2_t){footprint.x, footprint.y},
                          (isize2_t){footprint.w, footprint.h}, cells, 256);
    fixed2_t from = fixed3_xy(worker->core.position);
    int best = -1;
    int64_t best_distance = INT64_MAX;
    bool occupied[256] = {0};
    /* One thinker pass marks all candidate bays, rather than rescanning the
     * world once for every ring cell. */
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *other = (const mobj_t *)th;
        if (other == worker || other->remove || other->hp <= 0 ||
            !(other->traits & MF_MOBILE) || (other->traits & MF_FLY)) continue;
        fixed_t radius = P_MobjRadius(worker) + P_MobjRadius(other);
        int64_t radius2 = fixed_sq64(radius);
        for (int i = 0; i < count; ++i) {
            if (fixed2_distance_squared64(P_NavNodePoint(&level, cls, cells[i]),
                    fixed3_xy(other->core.position)) < radius2) occupied[i] = true;
        }
    }
    for (int i = 0; i < count; ++i) {
        fixed2_t at = P_NavNodePoint(&level, cls, cells[i]);
        int x = pixel_x(at.x), y = pixel_x(at.y);
        if (occupied[i] || !P_CheckPosition(&level, worker, at) || !segment_fits(worker, site, x, y)) continue;
        int64_t distance = fixed2_distance_squared64(from, at);
        if (best < 0 || distance < best_distance) {
            best = i; best_distance = distance; *bay = at;
        }
    }
    return best >= 0;
}

bool sc_scv_work_exit_position(const mobj_t *worker, fixed2_t *position) {
    if (!worker || !position || worker->type_id != MT_SCV ||
        worker->sc.work.phase != SC_WORK_EXIT || !(worker->sc.work.flags & SC_WORK_EXITING)) return false;
    mobj_t *site=P_MobjById(worker->sc.work.site);
    if (!site || site->remove || site->hp <= 0) return false;
    fixed2_t bay;
    if (worker->sc.work.flags & SC_WORK_DIRECT_TARGET) {
        int x=worker->sc.work.x,y=worker->sc.work.y;
        bay=pixel_point(x,y);
        if (!P_CheckPosition(&level,worker,bay) || !segment_fits(worker,site,x,y))
            if (!choose_exit_bay(worker,site,&bay)) return false;
    } else if (!choose_exit_bay(worker,site,&bay)) return false;
    *position=bay;
    return true;
}

void sc_builder_detach(mobj_t *worker, mobj_t *site) {
    if (!worker || !site || worker->type_id != MT_SCV) return;
    if (worker->remove || worker->hp <= 0) {
        if (worker->target == site) worker->target = NULL;
        if (site->target == worker) site->target = NULL;
        worker->sc.work = (sc_work_t){0};
        return;
    }
    bool same_work = !worker->sc.work.site || worker->sc.work.site == site->id;
    if (!same_work) {
        if (worker->target == site) worker->target = NULL;
        if (site->target == worker) site->target = NULL;
        return;
    }
    fixed2_t position = fixed3_xy(worker->core.position);
    bool inside = inside_site(worker, site) || !P_CheckPosition(&level, worker, position);
    if (worker->target == site) worker->target = NULL;
    if (site->target == worker) site->target = NULL;
    if (!inside) { worker->sc.work = (sc_work_t){0}; worker->sc.timers[SC_TIMER_MAIN_ORDER] = 0; return; }
    worker->sc.work.site = site->id;
    worker->sc.work.phase = SC_WORK_EXIT;
    worker->sc.work.flags = SC_WORK_EXITING;
    if (P_HasMoveOrder(worker)) {
        worker->sc.work.x = (uint16_t)pixel_x(worker->movement.goal.x);
        worker->sc.work.y = (uint16_t)pixel_x(worker->movement.goal.y);
        P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
        return;
    }
    fixed2_t bay;
    if (choose_exit_bay(worker, site, &bay)) {
        worker->sc.work.x = (uint16_t)pixel_x(bay.x);
        worker->sc.work.y = (uint16_t)pixel_x(bay.y);
        worker->sc.work.flags |= SC_WORK_DIRECT_TARGET;
    } else worker->sc.timers[SC_TIMER_MAIN_ORDER] = SC_WORK_EXIT_RETRY_FRAMES;
    P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
}

void sc_builder_site_killed(mobj_t *site) {
    if (!site || !site->target) return;
    mobj_t *worker = site->target;
    if (worker->type_id == MT_SCV) {
        if (worker->sc.work.site == site->id) {
            worker->sc.work = (sc_work_t){0};
            worker->sc.timers[SC_TIMER_MAIN_ORDER] = 0;
        }
        if (worker->target == site) worker->target = NULL;
        if (worker->core.state_id > 0 && worker->core.state_id < SC_STATES &&
            states[worker->core.state_id].group == SC_GROUP_CONSTRUCT)
            P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
    }
    site->target = NULL;
}

void sc_builder_worker_tick(mobj_t *worker, int frames) {
    if (!worker || worker->type_id != MT_SCV || worker->remove || worker->hp <= 0 ||
        (worker->sc.flags & SC_LOADED) || frames <= 0) return;
    sc_work_t *work = &worker->sc.work;
    if (!work->phase) {
        if (P_HasMoveOrder(worker)) return;
        mobj_t *site = worker->target;
        if (!site || !site->target || site->target != worker || !site->production ||
            !site->production->placed || site->production->actor_id != site->type_id ||
            !sc_builder_adjacent(worker, site)) return;
        *work = (sc_work_t){.site = site->id, .phase = SC_WORK_FIND_POINT};
        worker->sc.timers[SC_TIMER_MAIN_ORDER] = 0;
    }
    mobj_t *site = worker->target && worker->target->id == work->site ?
        worker->target : P_MobjById(work->site);
    if (!site || site->remove || site->hp <= 0) {
        *work = (sc_work_t){0}; worker->sc.timers[SC_TIMER_MAIN_ORDER] = 0;
        if (!P_HasMoveOrder(worker)) P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
        return;
    }
    for (int frame = 0; frame < frames; ++frame) {
        if (work->phase >= SC_WORK_FIND_POINT && work->phase <= SC_WORK_DRILL && !sc_scv_working(worker, site)) {
            sc_builder_detach(worker, site);
        }
        if (work->phase == SC_WORK_EXIT) {
            if (!inside_site(worker, site) && P_CheckPosition(&level, worker, fixed3_xy(worker->core.position))) {
                *work = (sc_work_t){0}; worker->sc.timers[SC_TIMER_MAIN_ORDER] = 0;
                if (!P_HasMoveOrder(worker)) P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
                return;
            }
            if (!P_HasMoveOrder(worker) && !(work->flags & SC_WORK_DIRECT_TARGET) &&
                worker->sc.timers[SC_TIMER_MAIN_ORDER] <= 0) {
                fixed2_t bay;
                if (choose_exit_bay(worker, site, &bay)) {
                    work->x = (uint16_t)pixel_x(bay.x); work->y = (uint16_t)pixel_x(bay.y);
                    work->flags = SC_WORK_EXITING | SC_WORK_DIRECT_TARGET;
                } else worker->sc.timers[SC_TIMER_MAIN_ORDER] = SC_WORK_EXIT_RETRY_FRAMES;
            }
            if (!P_HasMoveOrder(worker) && (work->flags & SC_WORK_DIRECT_TARGET) &&
                !move_one_frame(worker, site, work->x, work->y)) {
                work->flags = SC_WORK_EXITING;
                worker->sc.timers[SC_TIMER_MAIN_ORDER] = SC_WORK_EXIT_RETRY_FRAMES;
            }
            continue;
        }
        if (!sc_scv_working(worker, site)) { *work = (sc_work_t){0}; return; }
        if (work->phase == SC_WORK_FIND_POINT) {
            int x, y;
            if (choose_work_target(worker, site, &x, &y)) {
                work->x = (uint16_t)x; work->y = (uint16_t)y; work->phase = SC_WORK_NEXT_POINT;
            }
        } else if (work->phase == SC_WORK_NEXT_POINT) work->phase = SC_WORK_MOVE_IN;
        else if (work->phase == SC_WORK_MOVE_IN) {
            if (work_target_reached(worker, work->x, work->y)) {
                fixed2_t center = fixed3_xy(site->core.position);
                fixed2_t delta = fixed2_sub(center, fixed3_xy(worker->core.position));
                fixed_t length = fixed2_length(delta);
                if (length <= 1) delta = (fixed2_t){FIXED_ONE, 0}, length = FIXED_ONE;
                worker->core.angle = P_PointToAngle(delta.x, delta.y);
                worker->core.momentum = fixed3_zero();
                P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
                work->phase = SC_WORK_FACE_SITE;
            } else if (!move_one_frame(worker, site, work->x, work->y)) {
                work->phase = SC_WORK_FIND_POINT;
                return;
            }
        } else if (work->phase == SC_WORK_FACE_SITE) {
            fixed2_t toward_site = fixed2_sub(fixed3_xy(site->core.position), fixed3_xy(worker->core.position));
            angle_t facing = P_PointToAngle(toward_site.x, toward_site.y);
            if (worker->core.angle != facing) { worker->core.angle = facing; continue; }
            worker->sc.timers[SC_TIMER_MAIN_ORDER] = 30 + (int)(sc_random() & 63);
            work->phase = SC_WORK_DRILL;
            if (sc_construction_worker_state > 0) P_SetMobjState(worker, sc_construction_worker_state);
        } else if (work->phase == SC_WORK_DRILL) {
            int *timer = &worker->sc.timers[SC_TIMER_MAIN_ORDER];
            if (*timer <= 0) {
                *timer = 0; work->phase = SC_WORK_FIND_POINT;
                P_SetMobjState(worker, mobjinfo[MT_SCV].spawnstate);
            }
        }
    }
}
