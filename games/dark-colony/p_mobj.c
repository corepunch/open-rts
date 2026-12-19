#include "dark-colony.h"
#include "dc_local.h"
#include "engine.h"
#include "info.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

ivec2_t DC_OccupiedPosition(const mobj_t *unit) {
    return fixed2_cell(fixed3_xy(unit->core.position));
}

mobj_t *DC_Occupant(ivec2_t cell, bool airborne, bool buried) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *unit = (mobj_t *)th;
        if (unit->remove || unit->hp <= 0 || (unit->traits & (MF_NOBLOCKMAP | MF_MISSILE)) ||
            !!(unit->traits & MF_FLY) != airborne ||
            !!(unit->traits & MF_LANDMINE) != buried) continue;
        ivec2_t at = DC_OccupiedPosition(unit);
        // EXP Sync_Building 0x45f90d uses four cells per module. Slot 5 owns no cells.
        if (unit->type_id == MT_CITY_TOWER || unit->type_id == MT_PIMPTOWR) {
            continue;
        }
        if (unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE) {
            int top = at.y - ((unit->type_id == MT_BRRKPOD || unit->type_id == MT_ALIEN_WARHIVE) ? 2 : 0);
            if ((unsigned)(at.x - cell.x) <= 1 && (unsigned)(cell.y - top) <= 1) {
                return unit;
            }
        } else if (ivec2_equal(cell, at)) {
            return unit;
        }
    }
    return NULL;
}

// EXP find_clear_spot 0x4259de expands a square in X, Y order on the requested layer.
bool DC_FindClearSpot(ivec2_t origin, bool airborne, ivec2_t *out) {
    int limit = level.width > level.height ? level.width : level.height;
    for (int r = 0; r < limit; ++r) {
        for (int x = origin.x - r; x <= origin.x + r; ++x) {
            for (int y = origin.y - r; y <= origin.y + r; ++y) {
                ivec2_t cell = {x, y};
                if (abs(x - origin.x) != r && abs(y - origin.y) != r) {
                    continue;
                }
                if (L_Contains(&level, x, y) && (airborne || L_IsWalkable(&level, x, y)) && !DC_Occupant(cell, airborne, false) && !DC_ExitReserved(cell, airborne)) {
                    *out = cell;
                    return true;
                }
            }
        }
    }
    return false;
}

mobj_t *DC_StoreArtifact(ivec2_t cell, int type) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *site = (mobj_t *)th;
        if (th->function != P_MobjThinker || site->remove || site->type_id != MT_RESEARCH_SITE || !ivec2_equal(DC_OccupiedPosition(site), cell)) {
            continue;
        }
        dc_special_t *state = &site->special;
        if (state->artifact_count < sizeof(state->artifacts)) {
            state->artifacts[state->artifact_count++] = (uint8_t)type;
        }
        return site;
    }
    return NULL;
}

mobj_t *DC_SpawnReinforcement(int team, int gx, int gy, int type) {
    if (team == DC_TEAM_RESEARCH && type >= DC_TYPE_LENS && type <= DC_TYPE_TOXX) {
        return DC_StoreArtifact((ivec2_t){gx, gy}, type);
    }
    if ((unsigned)team >= DC_PLAYER_COUNT) {
        return NULL;
    }
    type = DC_CommanderType(team, type);
    const level_t *map     = &level;
    uint16_t       type_id = DC_ScenarioActor(type, DC_PlayerRace(team));
    if (!type_id) {
        return NULL;
    }
    const mobjtype_t *info = actor_type_by_id(type_id);
    ivec2_t           cell = {gx, gy};
    if (!info || !L_Contains(map, gx, gy) || !DC_FindClearSpot(cell, (info->traits & MF_FLY) != 0, &cell)) {
        return NULL;
    }
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), type_id);
    if (!unit) {
        return NULL;
    }
    DC_AssignTeam(unit, team);
    if (unit->owner == consoleplayer && (unit->traits & MF_SELECTABLE)) {
        bool has_selected_player = false;
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *other = (mobj_t *)th;
            if (!other->remove && other->owner == consoleplayer && P_MobjIsSelected(other)) {
                has_selected_player = true;
                break;
            }
        }
        P_MobjSetSelected(unit, !has_selected_player);
    }
    unit->core.angle = dc_direction_to_angle(unit->owner == 0 ? 6 : 14);
    if (type >= DC_TYPE_HUMAN_COMMANDER && type <= DC_TYPE_GRAY_COMMANDER_MAX) {
        unit->native_type_id += (type - DC_TYPE_HUMAN_COMMANDER) % DC_COMMANDER_RANKS;
    } else if (type == DC_TYPE_EXPLOITER_DEPLOYED || type == DC_TYPE_BROZAAR_DEPLOYED) {
        unit->native_type_id = (uint16_t)type;
    }
    unit->ability_charge = DC_INITIAL_CHARGE;
    return unit;
}

static bool dropship_cell_occupied(mobj_t *const *units, int unit_count,
                                   ivec2_t cell) {
    for (int i = 0; i < unit_count; ++i) {
        if (units[i]->remove || units[i]->hp <= 0 || (units[i]->traits & MF_FLY)) continue;
        fixed2_t position = fixed3_xy(units[i]->core.position);
        if (fixed_floor_int(position.x) == cell.x &&
            fixed_floor_int(position.y) == cell.y) {
            return true;
        }
    }
    return false;
}

static fixed2_t dropship_drop_position(const level_t *map, mobj_t *const *units,
                                      int unit_count, ivec2_t origin, int slot) {
    static const ivec2_t drop_formation[] = {
        { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, -1 },
        { 0, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 },
        { 1, 1 }, { -2, 0 }, { 2, 0 }, { 0, -2 },
    };

    int formation_count = (int)(sizeof(drop_formation) /
                                sizeof(drop_formation[0]));
    for (int attempt = 0; attempt < formation_count; ++attempt) {
        ivec2_t offset = drop_formation[(slot + attempt) % formation_count];
        ivec2_t cell = ivec2_add(origin, offset);
        if ((!map || L_IsWalkable(map, cell.x, cell.y)) &&
            !dropship_cell_occupied(units, unit_count, cell)) {
            return fixed2_cell_center(cell);
        }
    }
    return fixed2_cell_center(origin);
}

void A_DC_Drop(mobj_t *ship) {
    dc_drop_t *drop = &ship->drop;
    if (drop->payload_index >= drop->payload_count) {
        return;
    }
    DropshipPayload *payload  = &drop->payload[drop->payload_index];
    fixed2_t         position = fixed3_xy(ship->core.position);
    bool             pickup   = payload->type == DC_PICKUP;
    if (pickup) {
        mobj_t *unit = P_MobjById((uint32_t)payload->count);
        if (unit && unit != ship && !unit->remove && unit->hp > 0) {
            fixed2_t at    = fixed3_xy(unit->core.position);
            fixed2_t delta = fixed2_sub(at, position);
            if (abs(delta.x) + abs(delta.y) > FIXED_ONE) {
                P_MoveUnitTo(&level, ship, at);
                P_SetMobjState(ship, S_DROP_MOVE1);
                return;
            }
            /* EXP.EXE 0x421ff7 removes the passenger without a death event */
            P_RemoveMobj(unit);
        }
        ++drop->payload_index;
    } else {
        if (!DC_SpawnReinforcement(ship->team, fixed_floor_int(position.x), fixed_floor_int(position.y), payload->type)) {
            P_SetMobjState(ship, S_DROP_UNLOAD1);
            return;
        }
        if (--payload->count == 0) {
            ++drop->payload_index;
        }
    }
    ++drop->released_count;
    fixed2_t goal = fixed2_cell_center(ivec2_add(drop->origin, (ivec2_t){-1, -1}));
    if (drop->payload_index < drop->payload_count) {
        if (pickup) {
            mobj_t *next = P_MobjById((uint32_t)drop->payload[drop->payload_index].count);
            goal = next ? fixed3_xy(next->core.position) : position;
        } else {
            mobjlist_t objects = P_ListMobjs();
            goal = dropship_drop_position(&level, objects.items, objects.count, drop->origin, drop->released_count);
            P_FreeMobjList(&objects);
        }
    }
    P_MoveUnitTo(&level, ship, goal);
    P_SetMobjState(ship, S_DROP_MOVE1);
}

void A_DC_Arrive(mobj_t *ship) {
    if (ship->drop.payload_index >= ship->drop.payload_count)
        P_SetMobjState(ship, S_NULL);
}

bool DC_StartDropship(int team, ivec2_t origin, const DropshipPayload *payload, int payload_count) {
    if (!payload || payload_count <= 0 || payload_count > DROPSHIP_MAX_PAYLOAD_TYPES) {
        return false;
    }
    if ((unsigned)team >= DC_PLAYER_COUNT) {
        return false;
    }
    for (int i = 0; i < payload_count; ++i) {
        bool pickup = payload[i].type == DC_PICKUP;
        if (payload[i].count <= 0 || pickup != (payload[0].type == DC_PICKUP) || (!pickup && !DC_ScenarioActor(payload[i].type, DC_PlayerRace(team)))) {
            return false;
        }
    }
    mobj_t *ship = P_SpawnMobj(fixed3_from_fixed2(
        fixed2_cell_center(ivec2_add(origin, (ivec2_t){ -1, -1 })), 0), MT_DROPSHIP);
    if (!ship) return false;
    DC_AssignTeam(ship, team);
    ship->drop = (dc_drop_t){ .origin = origin, .payload_count = payload_count };
    memcpy(ship->drop.payload, payload, (size_t)payload_count * sizeof(*payload));
    ship->core.angle = dc_direction_to_angle(6);
    P_MoveUnitTo(&level, ship, fixed2_cell_center(origin));
    P_SetMobjState(ship, S_DROP_MOVE1);
    S_ActorSound(ship, SE_ACTIVE); /* 0x4177e7: the engine loop follows the ship. */
    return true;
}
