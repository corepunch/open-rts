#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <stdlib.h>

/* PUD deposits and SQM forests share the level's resource table. Workers
 * remain ordinary thinkers; entry waits and axe swings use state tics. */
bool w2_init_resources(level_t *map) {
    const w2_pud_t *pud = map->native_data;
    int count = 0;
    for (int i = 0; i < map->width * map->height; ++i)
        count += map->cell_terrain[i] == 2;
    for (int i = 0; i < pud->unit_count; ++i)
        count += pud->units[i].type == 92 || pud->units[i].type == 93 ||
                 pud->units[i].type == 86 || pud->units[i].type == 87;
    map->resource_vents = calloc((size_t)count, sizeof(*map->resource_vents));
    if (count && !map->resource_vents) return false;
    for (int y = 0; y < map->height; ++y)
        for (int x = 0; x < map->width; ++x) {
            if (map->cell_terrain[L_Index(map, x, y)] != 2) continue;
            ivec2_t cell = {x, y};
            map->resource_vents[map->resource_vent_count++] = (resourcevent_t){
                .cell = cell, .attachment = fixed2_cell_center(cell), .footprint = {1, 1},
                .amount = 100, .rate = 100, .resource_type = 1, .active = true,
            };
        }
    return true;
}

static bool worker(const mobj_t *unit) {
    return unit && !unit->remove && unit->hp > 0 &&
        (mobjinfo[unit->type_id].w2.flags & W2_HARVEST);
}

int W2_ResourceIncome(int owner, int resource) {
    int bonus = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *base = (const mobj_t *)th;
        if (base->remove || base->hp <= 0 || base->owner != owner || W2_UnderConstruction(base)) continue;
        if (resource < 0 || resource >= 3 || base->type_id >= NUMMOBJTYPES) continue;
        int value = mobjinfo[base->type_id].w2.income[resource];
        if (value > bonus) bonus = value;
    }
    return 100 + bonus;
}

static resourcevent_t *deposit(const mobj_t *unit) {
    int index = unit->harvest.target;
    return index >= 0 && index < level.resource_vent_count ? &level.resource_vents[index] : NULL;
}

static bool go_to_deposit(mobj_t *unit, resourcevent_t *vent) {
    fixed2_t bay;
    if (!P_VentOpenTo(&level, vent, unit) ||
        !P_ApproachFootprint(unit, vent->cell, vent->footprint, &bay) || !P_MoveUnitTo(&level, unit, bay)) return false;
    unit->movement.order_id = 0;
    unit->harvest.phase = HARVEST_PHASE_TO_MINE;
    return true;
}

void W2_InterruptHarvest(mobj_t *unit) {
    if (!worker(unit)) return;
    unit->traits |= MF_RENDERABLE | MF_SELECTABLE | MF_MOBILE;
    unit->traits &= ~MF_NOBLOCKMAP;
    P_MobjSetHidden(unit, false);
    unit->w2.chops         = 0;
    unit->harvest.timer_ms = 0;
    P_SetMobjState(unit, gameinfo->mobjinfo[unit->type_id].spawnstate);
}

bool w2_return_to(mobj_t *unit, mobj_t *depot) {
    if (!worker(unit) || !unit->harvest.cargo || (unsigned)unit->harvest.resource_type >= 3) {
        return false;
    }
    mobj_t  *best     = NULL;
    fixed2_t bay      = {0};
    int64_t  distance = 0;
    fixed2_t from     = fixed3_xy(unit->core.position);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *base = (mobj_t *)th;
        if ((depot && base != depot) || base->remove || base->hp <= 0 || base->owner != unit->owner || W2_UnderConstruction(base)) {
            continue;
        }
        int pud = base->type_id - 1;
        if (pud < 0 || pud >= W2_TYPE_COUNT) continue;
        const w2_stats_t *type = &mobjinfo[base->type_id].w2;
        if (!(type->store_mask & (1 << unit->harvest.resource_type))) continue;
        isize2_t size = type->footprint;
        ivec2_t cell = fixed2_foot_origin_cell(fixed3_xy(base->core.position), size);
        fixed2_t at;
        if (!P_ApproachFootprint(unit, cell, size, &at)) continue;
        int64_t d = fixed2_distance_squared64(from, at);
        if (best && d >= distance) continue;
        best = base;
        bay = at;
        distance = d;
    }
    if (depot && !best) {
        return false;
    }
    W2_InterruptHarvest(unit);
    W2_InterruptRepair(unit); W2_InterruptBuild(unit);
    unit->transport.carrier = 0;
    unit->w2.stand_ground = false;
    P_ClearMove(unit);
    unit->attack.target = NULL;
    unit->harvest.base = best;
    unit->harvest.phase = HARVEST_PHASE_TO_BASE;
    if (!best || !P_MoveUnitTo(&level, unit, bay)) return false;
    unit->movement.order_id = 0;
    unit->harvest.return_position = bay;
    return true;
}

bool W2_ReturnGoods(mobj_t *unit) {
    return w2_return_to(unit, NULL);
}

bool W2_HarvestOrder(mobj_t *unit, fixed2_t goal) {
    if (!worker(unit)) return false;
    for (int i = 0; i < level.resource_vent_count; ++i) {
        resourcevent_t *vent = &level.resource_vents[i];
        if (!P_ResourceVentContainsCell(vent, fixed2_cell(goal)) || !P_VentOpenTo(&level, vent, unit)) continue;
        fixed2_t bay;
        if (!P_ApproachFootprint(unit, vent->cell, vent->footprint, &bay)) return false;
        W2_InterruptHarvest(unit);
        W2_InterruptRepair(unit); W2_InterruptBuild(unit);
        unit->transport.carrier = 0;
        unit->w2.stand_ground = false;
        unit->attack.target = NULL;
        unit->harvest.target = i;
        unit->harvest.base = NULL;
        if (unit->harvest.cargo) {
            W2_ReturnGoods(unit);
            return true;
        }
        unit->harvest.resource_type = vent->resource_type;
        return go_to_deposit(unit, vent);
    }
    return false;
}

static bool next_tree(mobj_t *unit, fixed2_t origin) {
    int best = -1;
    int64_t distance = 0;
    fixed2_t bay;
    for (int i = 0; i < level.resource_vent_count; ++i) {
        resourcevent_t *vent = &level.resource_vents[i];
        if (!vent->active || vent->resource_type != 1) continue;
        int64_t d = fixed2_distance_squared64(origin, vent->attachment);
        if ((best >= 0 && d >= distance) || !P_ApproachFootprint(unit, vent->cell, vent->footprint, &bay)) continue;
        best = i;
        distance = d;
    }
    unit->w2.chops = 0;
    unit->harvest.target = best;
    if (best < 0) { unit->harvest.phase = HARVEST_PHASE_NONE; return false; }
    return go_to_deposit(unit, &level.resource_vents[best]);
}

static void exhaust(resourcevent_t *vent) {
    vent->active = false;
    if (vent->resource_type == 1) {
        w2_remove_tree(vent->cell);
    } else {
        mobj_t *mine = P_MobjById(vent->source_id);
        if (!mine) return;
        for (int y = 0; y < vent->footprint.h; ++y)
            for (int x = 0; x < vent->footprint.w; ++x) {
                int cell = L_Index(&level, vent->cell.x + x, vent->cell.y + y);
                level.cell_solid[cell] = 0;
                level.blocked[cell] = level.cell_terrain[cell] != 0;
            }
        P_RemoveMobj(mine);
    }
}

static void collect(mobj_t *unit, resourcevent_t *vent) {
    int capacity = mobjinfo[unit->type_id].w2.gather[vent->resource_type].capacity;
    int take     = vent->amount < capacity ? vent->amount : capacity;
    unit->harvest.cargo         = take;
    unit->harvest.resource_type = vent->resource_type;
    vent->amount               -= take;
    if (!vent->amount) {
        exhaust(vent);
    }
}

static void deliver(mobj_t *unit) {
    if (unit->owner < 8 && unit->harvest.cargo) {
        int resource = unit->harvest.resource_type;
        int banked   = unit->harvest.cargo * W2_ResourceIncome(unit->owner, resource) / 100;
        level.player_resources[unit->owner][resource] += banked;
        W2_TallyResource(unit->owner, resource, banked);
    }
    unit->harvest.cargo = 0;
}

static void wait_inside(mobj_t *unit, int phase) {
    P_ClearMove(unit);
    unit->harvest.phase = phase;
    unit->traits &= ~(MF_RENDERABLE | MF_SELECTABLE | MF_MOBILE);
    unit->traits |= MF_NOBLOCKMAP;
    P_MobjSetHidden(unit, true);
    P_SetMobjState(unit, unit->harvest.resource_type == 2 ? W2_TANK_WAIT_STATE(unit->type_id - 1) : W2_WAIT_STATE(unit->type_id - 1));
    /* CD 0x2643a sets the same unmodified counter for peasants and tankers */
    unit->core.tics = 150;
}

bool        W2_TickHarvest(mobj_t *unit) {
    if (!worker(unit) || unit->harvest.phase == HARVEST_PHASE_NONE) return false;
    resourcevent_t *vent = deposit(unit);
    int group = gameinfo->states[unit->core.state_id].group;
    if (unit->harvest.phase == HARVEST_PHASE_TO_BASE) {
        mobj_t *base = unit->harvest.base;
        if (!base || base->remove || base->hp <= 0) { W2_ReturnGoods(unit); return false; }
        if (P_HasMoveOrder(unit)) return false;
        if (!unit->movement.order_arrived || !fixed2_near(fixed3_xy(unit->core.position),
                                                        unit->harvest.return_position, FIXED_LIT(0.001))) {
            W2_ReturnGoods(unit);
            return false;
        }
        /* 0x2653b deposits the cargo on entry, before the hidden wait */
        deliver(unit);
        wait_inside(unit, HARVEST_PHASE_UNLOADING);
        return true;
    }
    bool unloading = unit->harvest.phase == HARVEST_PHASE_UNLOADING;
    if (unloading || (unit->harvest.phase == HARVEST_PHASE_MINING && unit->harvest.cargo)) {
        if (group == W2_GROUP_WORK) {
            return true;
        }
        if (unloading && unit->harvest.cargo) {
            /* a pre-CD-timing save may still have the pending delivery */
            deliver(unit);
        }
        W2_InterruptHarvest(unit);
        unit->harvest.base     = NULL;
        unit->harvest.phase    = unloading ? HARVEST_PHASE_UNLOAD_TURNING : HARVEST_PHASE_TURNING;
        unit->harvest.timer_ms = 25 * RTS_TICK_MS; /* 0x26382, visible exit wait */
        return true;
    }
    if (unit->harvest.phase == HARVEST_PHASE_TURNING || unit->harvest.phase == HARVEST_PHASE_UNLOAD_TURNING) {
        unit->harvest.timer_ms -= RTS_TICK_MS;
        if (unit->harvest.timer_ms > 0) {
            return true;
        }
        if (unit->harvest.cargo) {
            W2_ReturnGoods(unit);
            return true;
        }
        /* let the computer reconsider building, repairs and lumber quotas between trips */
        const w2_mission_t *mission = level.mission;
        if (mission && unit->owner < 8 && mission->scripts.player[unit->owner].pc && unit->harvest.resource_type != 2) {
            unit->harvest.phase  = HARVEST_PHASE_NONE;
            unit->harvest.target = -1;
            return true;
        }
        unit->harvest.phase = HARVEST_PHASE_NONE;
        if (vent && P_VentOpenTo(&level, vent, unit)) {
            unit->harvest.resource_type = vent->resource_type;
            go_to_deposit(unit, vent);
        } else if (vent && vent->resource_type == 1) {
            next_tree(unit, vent->attachment);
        }
        return true;
    }
    if (!vent || !P_VentOpenTo(&level, vent, unit)) {
        W2_InterruptHarvest(unit);
        if (unit->harvest.cargo) W2_ReturnGoods(unit);
        else if (vent && vent->resource_type == 1) next_tree(unit, vent->attachment);
        else unit->harvest.phase = HARVEST_PHASE_NONE;
        return false;
    }
    if (unit->harvest.phase == HARVEST_PHASE_TO_MINE) {
        if (P_HasMoveOrder(unit)) return false;
        if (!unit->movement.order_arrived ||
            !fixed2_near(fixed3_xy(unit->core.position), unit->movement.goal, FIXED_LIT(0.001))) {
            go_to_deposit(unit, vent);
            return false;
        }
        if (vent->resource_type != 1) {
            /* 0x2657b claims the load immediately, including the last one */
            collect(unit, vent);
            wait_inside(unit, HARVEST_PHASE_MINING);
        } else {
            fixed2_t delta = fixed2_sub(vent->attachment, fixed3_xy(unit->core.position));
            unit->core.angle = angle_from_screen_vector_fixed(delta.x, delta.y);
            unit->harvest.phase = HARVEST_PHASE_MINING;
            P_SetMobjState(unit, W2_WORK_STATE(unit->type_id - 1));
        }
        return true;
    }
    if (group == W2_GROUP_WORK) {
        return true;
    }
    if (vent->resource_type == 1 && ++unit->w2.chops < 51) {
        P_SetMobjState(unit, W2_WORK_STATE(unit->type_id - 1));
        return true;
    }
    collect(unit, vent);
    W2_ReturnGoods(unit);
    return true;
}

void        W2_WorkerPose(mobj_t *unit) {
    if (!worker(unit)) return;
    int group = gameinfo->states[unit->core.state_id].group;
    if (group != 0 && group != 2) return;
    int pud = unit->type_id - 1;
    int state = 1 + pud * 2;
    if (unit->harvest.cargo) {
        if (unit->type_id == MT_HUMAN_OIL_TANKER || unit->type_id == MT_ORC_OIL_TANKER)
            state = W2_TANK_CARRY_STATE(pud - 26);
        else state = W2_CARRY_STATE((pud - 2) * 2 + unit->harvest.resource_type);
    }
    if (group == 2) ++state;
    if (state != unit->core.state_id) P_SetMobjState(unit, state);
}

/* 0x26559 and 0x2629b switch the occupied pose on first entry and last exit */
void        A_W2_Platform(mobj_t *actor) {
    bool active = false;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 ||
            unit->harvest.phase != HARVEST_PHASE_MINING) continue;
        resourcevent_t *vent = deposit(unit);
        if (vent && vent->source_id == actor->id) { active = true; break; }
    }
    int state = mobjinfo[actor->type_id].spawnstate;
    if (active) {
        state = actor->type_id == MT_GOLD_MINE ? state + 1 : W2_PLATFORM_ACTIVE_STATE(actor->type_id - MT_HUMAN_OIL_PLATFORM);
    }
    if (actor->core.state_id != state) P_SetMobjState(actor, state);
}
