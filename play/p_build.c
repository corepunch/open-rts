#include "engine.h"
#include "info.h"
#ifdef RTS_MODULE_WARCRAFT_2
#include "warcraft-2.h"
#endif
#ifdef RTS_MODULE_STARCRAFT
#include "starcraft.h"
#endif

const mobjtype_t *P_ActorType(uint16_t type) {
    for (int i = 0; i < num_actor_types; ++i)
        if (actor_types[i].id == type) return &actor_types[i];
    return NULL;
}

fixed2_t P_BuildingPosition(uint16_t type, ivec2_t cell) {
    const mobjtype_t *actor = P_ActorType(type);
    fixed2_t at = fixed2_from_cell(cell);
    if (actor && !actor->corner_anchor)
        at = fixed2_add(at, (fixed2_t){actor->footprint.w * (FIXED_ONE / 2), actor->footprint.h * (FIXED_ONE / 2)});
    return at;
}

/* Whether another builder's placed site covers cell. */
static bool cell_reserved(ivec2_t cell, const mobj_t *builder) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *other = (const mobj_t *)th;
        const production_t *queue = other->production;
        if (other == builder || !queue || !queue->queue_count || !queue->placed || other->remove || other->hp <= 0)
            continue;
        const mobjtype_t *planned = P_ActorType(queue->actor_id);
        if (!planned) continue;
        ivec2_t local = ivec2_sub(cell, queue->cell);
        if (irect_contains((irect_t){0, 0, planned->footprint.w, planned->footprint.h}, local) &&
            (!planned->foundation || planned->foundation[local.y * planned->footprint.w + local.x] != ' '))
            return true;
    }
    return false;
}

bool P_BuildingCellClear(uint16_t type, ivec2_t cell, const mobj_t *builder) {
#ifdef RTS_MODULE_WARCRAFT_2
    return W2_BuildCellClear(type, cell, builder);
#else
    const mobjtype_t *actor = P_ActorType(type);
    uint16_t replace = actor ? actor->build_on_type : 0;
    if (!irect_contains((irect_t){0, 0, level.width, level.height}, cell)) return false;
#ifdef RTS_MODULE_7LEGION
    int index = L_Index(&level, cell.x, cell.y);
    if (level.cell_terrain) {
        if (level.cell_terrain[index] != 1 && level.cell_terrain[index] != 2) return false;
    } else
#endif
    if (replace ? (level.blocked && level.blocked[L_Index(&level, cell.x, cell.y)]) :
                  !L_IsWalkable(&level, cell.x, cell.y)) return false;
    if (!replace && level.cell_solid && level.cell_solid[L_Index(&level, cell.x, cell.y)]) return false;
    if (cell_reserved(cell, builder)) return false;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *other = (const mobj_t *)th;
        if (replace && other->type_id == replace) continue;
        /* A vehicle unfolding into its own building vacates this footprint. */
        if (other == builder && other->info && other->info->deploy.type == type) continue;
        if (other->remove || other->hp <= 0 ||
            (other->traits & (MF_FLY | MF_MISSILE | MF_NOBLOCKMAP))) continue;
        irect_t bounds = P_MobjCells(other);
        if (!irect_contains(bounds, cell)) continue;
        const char *mask = other->info ? other->info->foundation : NULL;
        if (!mask || mask[(cell.y - bounds.y) * bounds.w + cell.x - bounds.x] != ' ') return false;
    }
    return true;
#endif
}

/* Bit zero belongs to authored terrain. Bit one is rebuilt from live mobjs,
 * so destruction releases a foundation without erasing native obstacles. */
void P_SyncBuildingBlocking(void) {
#if defined(RTS_MODULE_7LEGION) || defined(RTS_MODULE_STARCRAFT) || defined(RTS_DYNAMIC_BUILDING_BLOCKING)
    size_t cells = (size_t)level.width * level.height;
    if (!cells) return;
    if (!level.cell_solid) level.cell_solid = calloc(cells, 1);
    if (!level.cell_solid) return;
    unsigned rebuilt = 2;
#ifdef RTS_MODULE_STARCRAFT
    rebuilt |= SC_SOLID_DOOR;
#endif
    for (size_t i = 0; i < cells; ++i) level.cell_solid[i] &= ~rebuilt;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->remove || unit->hp <= 0 || !unit->info ||
            (unit->traits & (MF_MOBILE | MF_FLY | MF_NOBLOCKMAP | MF_MISSILE)) ||
            unit->info->footprint.w <= 0) continue;
#ifdef RTS_MODULE_STARCRAFT
        if (sc_door_type(unit->type_id - 1)) {
            sc_mark_door(unit);
            continue;
        }
#endif
        irect_t rect = P_MobjCells(unit);
        for (int y = 0; y < rect.h; ++y)
            for (int x = 0; x < rect.w; ++x) {
                if (unit->info->foundation && unit->info->foundation[y * rect.w + x] != 'x') continue;
                ivec2_t cell = ivec2_add((ivec2_t){rect.x, rect.y}, (ivec2_t){x, y});
                if (L_Contains(&level, cell.x, cell.y)) level.cell_solid[L_Index(&level, cell.x, cell.y)] |= 2;
            }
    }
#endif
}

static bool can_place_building(uint16_t type, ivec2_t cell, const mobj_t *builder, int owner) {
    (void)owner;
#ifdef RTS_MODULE_WARCRAFT_2
    return W2_CanPlace(type, cell, builder);
#else
    const mobjtype_t *actor = P_ActorType(type);
    if (!actor || actor->footprint.w <= 0 || actor->footprint.h <= 0) return false;
    if (actor->build_on_type) {
        bool found = false;
        for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
            if (th->function != P_MobjThinker) continue;
            const mobj_t *source = (const mobj_t *)th;
            if (source->remove || source->hp <= 0 || source->type_id != actor->build_on_type) continue;
            irect_t bounds = P_MobjCells(source);
            if (ivec2_equal((ivec2_t){bounds.x, bounds.y}, cell) &&
                bounds.w == actor->footprint.w && bounds.h == actor->footprint.h) found = true;
        }
        if (!found) return false;
    }
#ifdef RTS_MODULE_STARCRAFT
    if (!sc_ground_ok(type, cell, builder ? builder->owner : owner)) return false;
#endif
    isize2_t foot = actor->footprint;
    for (int y = 0; y < foot.h; ++y)
        for (int x = 0; x < foot.w; ++x) {
            if (actor->foundation && actor->foundation[y * foot.w + x] == ' ') continue;
            if (!P_BuildingCellClear(type, ivec2_add(cell, (ivec2_t){x, y}), builder)) return false;
        }
    return true;
#endif
}

bool P_CanPlaceBuilding(uint16_t type, ivec2_t cell, const mobj_t *builder) {
    return can_place_building(type, cell, builder, -1);
}

bool P_CanPlaceBuildingForOwner(uint16_t type, ivec2_t cell, int owner) {
    return can_place_building(type, cell, NULL, owner);
}

bool P_MorphMobj(mobj_t *mo, uint16_t type) {
    const mobjtype_t *to = P_ActorType(type);
    if (!mo || mo->remove || mo->hp <= 0 || !to) return false;
    int old_max = mo->max_hp > 0 ? mo->max_hp : 1;
    unsigned selected = mo->traits & MF_SELECTED;
    mo->hp = (int)((int64_t)mo->hp * to->max_hp / old_max);
    if (mo->hp < 1) mo->hp = 1;
    mo->max_hp = to->max_hp;
    mo->speed = to->speed;
    mo->core.sprite_name[0] = '\0';
    mo->info = NULL;
    P_ApplyActorTypeDefaults(mo, to);
    mo->traits |= selected;
    mo->attack.target = NULL;
    P_ClearMove(mo);
    if (gameinfo && type < gameinfo->mobj_type_count) P_SetMobjState(mo, gameinfo->mobjinfo[type].spawnstate);
    return true;
}

/* Approach the actual footprint, never the blocked building centre. The
 * nav component check excludes banks and trees behind an enclosing wall. */
static bool approach_footprint(mobj_t *unit, ivec2_t cell, isize2_t size,
                               int vent_index, fixed2_t *bay) {
    fixed2_t from = fixed3_xy(unit->core.position);
    int cls = P_MobjMoveClass(unit);
    ivec2_t home = P_NavNodeAt(&level, cls, from);
    const uint16_t *regions = P_NavRegions(&level, cls);
    if (!regions || !L_Contains(&level, home.x, home.y)) return false;
    uint16_t region = regions[L_Index(&level, home.x, home.y)];
#ifdef RTS_MODULE_STARCRAFT
    /* A detached SCV may still stand in its old foundation. Use a valid exit
     * bay for its route region while keeping `from` at the actor position. */
    if (!region) {
        fixed2_t exit_position;
        if (sc_scv_work_exit_position(unit,&exit_position)) {
            ivec2_t exit_home=P_NavNodeAt(&level,cls,exit_position);
            if (L_Contains(&level,exit_home.x,exit_home.y))
                region=regions[L_Index(&level,exit_home.x,exit_home.y)];
        }
    }
#endif
    /* A unit wider than a cell stands on a node whose whole block touches the footprint. */
    ivec2_t ring[256];
    int ring_count = P_NavRing(&level, cls, cell, size, ring, 256);
    bool found = false;
    int64_t distance = 0;
    for (int i = 0; i < ring_count; ++i) {
        ivec2_t candidate = ring[i];
        fixed2_t at = P_NavNodePoint(&level, cls, candidate);
        int64_t d = fixed2_distance_squared64(from, at);
        /* Never wait inside another site: two builders would block each other. */
        if ((found && d >= distance) || !P_CheckPosition(&level, unit, at) ||
            cell_reserved(fixed2_cell(at), unit)) continue;
        bool occupied = false;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            if (th->function != P_MobjThinker) continue;
            const mobj_t *other = (const mobj_t *)th;
            if (other == unit || other->remove || other->hp <= 0 || !(other->traits & MF_MOBILE)) continue;
            fixed_t radius = P_MobjRadius(unit) + P_MobjRadius(other);
            fixed2_t position = fixed3_xy(other->core.position);
            /* Another worker may be en route to this same resource edge. */
            if (fixed2_distance_squared64(at, position) < fixed_sq64(radius) ||
                (vent_index >= 0 && other->harvest.target == vent_index &&
                 other->harvest.phase == HARVEST_PHASE_TO_MINE &&
                 fixed2_distance_squared64(at, other->movement.goal) < fixed_sq64(radius))) {
                occupied = true;
                break;
            }
        }
        if (occupied) continue;
        if (!region || !L_Contains(&level, candidate.x, candidate.y) ||
            regions[L_Index(&level, candidate.x, candidate.y)] != region) continue;
        *bay = at;
        distance = d;
        found = true;
    }
    return found;
}

bool P_ApproachFootprint(mobj_t *unit, ivec2_t cell, isize2_t size, fixed2_t *bay) {
    return approach_footprint(unit, cell, size, -1, bay);
}

bool P_ApproachResourceVent(mobj_t *unit, const resourcevent_t *vent,
                            int vent_index, fixed2_t *bay) {
    return approach_footprint(unit, vent->cell, vent->footprint, vent_index, bay);
}
