#include "engine.h"
#include "info.h"
#include "dc_local.h"
#include "gamestat.h"

/* EXP Load_Animation_Set maps 16 suffixes to 32 slots. At a tie
 * the lower direction is one half-step closer to an authored slot. */
void            A_DC_ReaperDeath(mobj_t *unit)                                     {
    if (!unit) {
        return;
    }
    static const int deaths[] = {S_REAP_DIEA2_1, S_REAP_DIEA14_1, S_REAP_DIEA10_1, S_REAP_DIEA6_1};
    enum { FACINGS_PER_POSE = 4 };
    unsigned pose = (dc_angle_to_direction(unit->core.angle) + FACINGS_PER_POSE - 1) / FACINGS_PER_POSE;
    P_SetMobjState(unit, deaths[pose % (sizeof(deaths) / sizeof(*deaths))]);
}

void            A_DC_Vent(mobj_t *actor)                                           {
    if (actor->resource_vent_index < 0 ||
        actor->resource_vent_index >= level.resource_vent_count) return;
    const resourcevent_t *vent = &level.resource_vents[actor->resource_vent_index];
    int state = S_VENT_EXHAUSTED;
    if (vent->active && vent->rate > 0 && vent->amount > 0) {
        state = S_VENT_ACTIVE1;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            const mobj_t *unit = (const mobj_t *)th;
            if (!unit->remove && unit->hp > 0 && (unit->traits & MF_HARVESTER) &&
                unit->harvest.target == actor->resource_vent_index &&
                (unit->harvest.phase == HARVEST_PHASE_MINING || unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED || unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED)) {
                state = S_VENT_ATTACHED;
                break;
            }
        }
    }
    P_MobjSetHidden(actor, state != S_VENT_ACTIVE1);
    if (state != S_VENT_ATTACHED) {
        actor->core.angle = 0;
    }
    DC_SetAnimation(actor, DC_ANIM_STAND, state == S_VENT_ACTIVE1 ? DC_ANIM_LOOP : DC_ANIM_OFF);
    if (actor->core.state_id != state) P_SetMobjState(actor, state);
}

// do_building_code at 0x41c746 selects a damage strip before production.
int             DC_CityAnimation(const mobj_t *building)                           {
    enum { BURN = 11, SCORCH = 5, SCALE = 16 };
    if (building->hp > building->max_hp * BURN / SCALE) {
        return DC_ANIM_STAND;
    }
    return building->hp > building->max_hp * SCORCH / SCALE ? DC_ANIM_BURN : DC_ANIM_SCORCH;
}

void            A_DC_BuildingStand(mobj_t *building)                               {
    if (building->hp <= 0 || building->type_id < MT_EXCOPOD ||
        building->type_id > MT_RSCHPOD || states[building->core.state_id].group != 1)
        return;
    enum { SCRCH, BURN };
    const dc_building_sequence_t *sequences = dc_building_sequences[building->type_id - MT_EXCOPOD];
    int pose  = DC_CityAnimation(building);
    int band  = pose == DC_ANIM_STAND ? -1 : pose == DC_ANIM_BURN ? BURN : SCRCH;
    int first = mobjinfo[building->type_id].spawnstate;
    if (band >= 0) {
        first = sequences[band].state;
        if (building->core.state_id == first) return;
    } else {
        bool damaged = false;
        for (int i = SCRCH; i <= BURN; ++i)
            damaged |= building->core.state_id == sequences[i].state;
        if (!damaged) return;
    }
    P_SetMobjState(building, first);
    /* 0x41856c precedes the idle action: its reset frame zero is shown
     * until the next native tick, then 0x423e0c advances to frame one. */
    building->core.tics = (66 * RTS_TICRATE + 500) / 1000;
}

// acquisition at 0x44ac21 and Check_For_Hit 0x44a146 exclude the same rows.
// a beacon still occupies a square and can block a moving platoon.
bool            DC_CanTarget(const mobj_t *unit, const mobj_t *target)             {
    (void)unit;
    unsigned type = target->native_type_id;
    if ((type >= DC_TYPE_LIGHT_1 && type <= DC_TYPE_LIGHT_12) || (type >= DC_TYPE_WATCH && type <= DC_TYPE_ENERGY_10000)) {
        return false;
    }
    switch (type) {
    case DC_TYPE_CITY_TOWER:
    case DC_TYPE_BEACON:
    case DC_TYPE_FUEL:
    case DC_TYPE_DROP_LINK:
    case DC_TYPE_ENERGY_STORE:
    case DC_TYPE_SIGHT:
    case DC_TYPE_BEACON_OFF:
    case DC_TYPE_PIMP_TOWER:
        return false;
    default:
        return true;
    }
}

// the table at 0x4491ba enumerates 797 offsets by squared distance.
// ties have no consistent compass order. Store only each offset's
// rank among equal distances, two per byte. Layers follow cell order.
static unsigned cell_order(int dx, int dy, int d2, const mobj_t *target)           {
    enum { WIDTH = 2 * DC_TARGET_RADIUS + 1 };
    static const uint8_t ranks[(WIDTH * WIDTH + 1) / 2] = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x20, 0x06, 0x71, 0x62, 0x63, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x30, 0xc0, 0xe5, 0x07, 0x13, 0x21, 0x21, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4c,
        0x34, 0x05, 0x02, 0x21, 0x72, 0x43, 0x93, 0x60, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46, 0x21, 0xa5,
        0x07, 0x17, 0x23, 0x32, 0x72, 0x53, 0xb2, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x90, 0x34, 0x26, 0x11, 0x7b,
        0x30, 0x91, 0x34, 0x57, 0xdb, 0x05, 0x02, 0x00, 0x00, 0x00, 0x00, 0x74, 0x36, 0x40, 0x57, 0x14, 0x40, 0x67,
        0x43, 0x02, 0x51, 0x44, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x12, 0x06, 0xd0, 0x6f, 0x12, 0xc0, 0x23, 0x97, 0x75,
        0x71, 0x73, 0x21, 0x21, 0x0e, 0x00, 0x00, 0x30, 0xc0, 0xf5, 0x40, 0x71, 0x55, 0xe1, 0xc0, 0x40, 0x04, 0x63,
        0x31, 0x97, 0x07, 0x00, 0x00, 0x60, 0x01, 0x7a, 0x19, 0xf0, 0x92, 0x62, 0x17, 0x25, 0x07, 0xd7, 0x23, 0x01,
        0x7f, 0x42, 0x00, 0x00, 0xa1, 0x00, 0x14, 0x85, 0x63, 0x16, 0x52, 0x32, 0x07, 0x77, 0x02, 0x36, 0x45, 0xd2,
        0x06, 0x00, 0x3f, 0x61, 0x35, 0x60, 0x20, 0x74, 0x62, 0x06, 0x54, 0x20, 0x42, 0x35, 0xc7, 0x34, 0x57, 0x0b,
        0x70, 0x64, 0x05, 0x55, 0xf0, 0x35, 0x50, 0x50, 0x01, 0x42, 0x41, 0x23, 0x42, 0x23, 0xb6, 0x02, 0x00, 0xc4,
        0x64, 0x0a, 0x13, 0x65, 0x35, 0x22, 0x03, 0x57, 0xa1, 0x57, 0x64, 0x54, 0x5e, 0x57, 0x07, 0x50, 0x64, 0x13,
        0x14, 0x03, 0x04, 0x44, 0x41, 0x02, 0x70, 0x26, 0x73, 0x44, 0xe7, 0x21, 0x32, 0x00, 0x63, 0x9e, 0x13, 0x75,
        0x0b, 0x60, 0x62, 0x12, 0x70, 0x34, 0x62, 0xa3, 0x30, 0x84, 0x54, 0x06, 0x53, 0x52, 0x01, 0x1a, 0x01, 0xb0,
        0x12, 0x33, 0x20, 0x20, 0x60, 0x33, 0x02, 0x20, 0x92, 0xa1, 0x00, 0x77, 0xad, 0x56, 0x66, 0x70, 0x47, 0x16,
        0x01, 0x53, 0x10, 0x43, 0xb8, 0x01, 0xb5, 0x37, 0x05, 0x20, 0x5a, 0x25, 0x56, 0x45, 0x45, 0x35, 0x23, 0x31,
        0x02, 0x17, 0x16, 0x27, 0xf2, 0x34, 0x1b, 0x00, 0xb0, 0x46, 0x66, 0x21, 0x36, 0x76, 0x13, 0x31, 0x65, 0x10,
        0x23, 0x70, 0x36, 0x7d, 0x00, 0x01, 0x30, 0xa7, 0x43, 0x20, 0x11, 0x61, 0x82, 0x73, 0x23, 0x91, 0x13, 0x82,
        0x66, 0x76, 0x10, 0x40, 0x00, 0x15, 0x84, 0x42, 0x44, 0x11, 0x56, 0x71, 0x25, 0x31, 0x04, 0x09, 0x56, 0xd5,
        0x06, 0x80, 0x07, 0x00, 0x62, 0x76, 0x53, 0x34, 0x51, 0x70, 0x11, 0x21, 0x40, 0x34, 0x70, 0x48, 0x62, 0x74,
        0x07, 0x00, 0x50, 0x15, 0x69, 0x5c, 0xe2, 0x33, 0x31, 0x2a, 0x51, 0xd3, 0x64, 0x31, 0x12, 0x48, 0x77, 0x00,
        0x00, 0x20, 0xe4, 0xe2, 0x72, 0x2b, 0x03, 0x56, 0x43, 0x32, 0x17, 0x02, 0x03, 0x73, 0x16, 0x00, 0x00, 0x00,
        0x89, 0x72, 0xc3, 0x00, 0x36, 0xb7, 0x32, 0xa4, 0x02, 0x23, 0x68, 0x12, 0x03, 0x08, 0x00, 0x00, 0x00, 0x41,
        0x60, 0x21, 0x60, 0x71, 0x25, 0x79, 0x21, 0xb7, 0x36, 0x56, 0xd5, 0x03, 0x00, 0x00, 0x00, 0x00, 0x63, 0x87,
        0x15, 0x60, 0x85, 0x12, 0xa7, 0x57, 0x33, 0x5c, 0xb0, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x95, 0x35, 0x17,
        0x24, 0x56, 0x40, 0x10, 0xb1, 0x61, 0x63, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x71, 0x46, 0xf6, 0x11,
        0x40, 0x43, 0x25, 0x12, 0x53, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0xa3, 0xf3, 0x49, 0x20,
        0x83, 0xf6, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1d, 0x75, 0x30, 0x44, 0x52,
        0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
    };
    int index = (dy + DC_TARGET_RADIUS) * WIDTH + dx + DC_TARGET_RADIUS;
    int rank  = (ranks[index / 2] >> ((index & 1) * 4)) & 15;
    int layer = target->traits & MF_LANDMINE ? 2 : (target->traits & MF_FLY) != 0;
    return (16 * d2 + rank) * 3 + layer;
}

// code at 0x44ae43 gives direct shots zero score against every living
// target. An explosive weapon favors armed and airborne victims and
// counts occupied ground squares in the 3 by 3 neighborhood. The sign
// depends on the candidate's team, even for adjacent allied squares.
static int      area_score(const mobj_t *unit, const mobj_t *target, int x, int y) {
    // the type flag at +0x60 also marks city modules, even though
    // their 2 by 2 footprint occupies the ground layer.
    unsigned   type   = target->native_type_id;
    const int *row    = type < GAMESTAT_UNIT_COUNT ? dc_gamestat_units[type].values : NULL;
    int        gun    = row ? row[GAMESTAT_UNIT_WEAPON0] : DC_CouncilWeapon(type);
    bool       high   = row ? row[DC_COLUMN_FLYING] != 0 : (target->traits & MF_FLY) != 0;
    int        score  = (gun < 0 ? 50 : 150) + (high ? 200 : 0);
    bool       allied = unit->team < DC_PLAYER_COUNT && (level.peace[unit->team] & (DC_PLAYER_SIGHT >> target->team));
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *other = (const mobj_t *)p;
        if (p->function != P_MobjThinker || other->remove || other->hp <= 0 || (other->traits & (MF_MISSILE | MF_FLY | MF_NOBLOCKMAP | MF_LANDMINE))) {
            continue;
        }
        irect_t box = DC_OccupiedBounds(other);
        int     w   = SDL_min(x + 2, box.x + box.w) - SDL_max(x - 1, box.x);
        int     h   = SDL_min(y + 2, box.y + box.h) - SDL_max(y - 1, box.y);
        if (w > 0 && h > 0) {
            score += (allied ? -15 : 10) * w * h;
        }
    }
    return score;
}

// at 0x44a817 acquisition tests the reserved square independently of
// the displayed position. Visit the occupied cells in this radius
// without scanning the entire map for every shooter.
mobj_t         *DC_Acquire(const mobj_t *unit, int radius)                         {
    ivec2_t           at     = fixed2_cell(fixed3_xy(unit->core.position));
    const mobjtype_t *shot   = actor_type_by_id(unit->info->attack.projectile_type);
    bool              area   = shot && shot->blast.size;
    unsigned          eyes   = unit->team < DC_PLAYER_COUNT ? level.sight.allies[unit->team] : UINT32_MAX;
    unsigned          best   = UINT_MAX;
    int               score  = -1;
    int               limit  = (radius + 1) * (radius + 1);
    mobj_t           *target = NULL;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *other = (mobj_t *)p;
        if (p->function != P_MobjThinker || other->team >= DC_PLAYER_COUNT || other == unit || other->remove || other->hp <= 0 || (other->traits & (MF_MISSILE | MF_NOBLOCKMAP))) {
            continue;
        }
        irect_t box = DC_OccupiedBounds(other);
        if (!box.w || box.x > at.x + radius || box.y > at.y + radius || box.x + box.w <= at.x - radius || box.y + box.h <= at.y - radius) {
            continue;
        }
        if (!P_CanTarget(unit, other) || (other->traits & MF_CLOAKED && !P_VisibleTo(unit, other)) || (other->special.build_stage && other->special.build_stage != DC_BUILD_UPGRADE && states[other->core.state_id].group == DC_GROUP_BUILD)) {
            continue;
        }
        for (int y = box.y; y < box.y + box.h; ++y) {
            for (int x = box.x; x < box.x + box.w; ++x) {
                int dx = x - at.x;
                int dy = y - at.y;
                int d2 = dx * dx + dy * dy;
                if (d2 >= limit || d2 > DC_TARGET_RADIUS * DC_TARGET_RADIUS || !L_Contains(&level, x, y) || (level.sight.cells && !(level.sight.cells[L_Index(&level, x, y)] & eyes))) {
                    continue;
                }
                int      value = area ? area_score(unit, other, x, y) : 0;
                unsigned order = cell_order(dx, dy, d2, other);
                if (value > score || (value == score && order < best)) {
                    score  = value;
                    best   = order;
                    target = other;
                }
            }
        }
    }
    return target;
}
