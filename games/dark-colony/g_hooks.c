#include "engine.h"
#include "dark-colony.h"
#include "info.h"
#include "gamestat.h"
#include "dc_local.h"

/* Dark Colony's share of the engine's game hooks: alliances and purchases
 * that need no unit, its environment clock, and the state it adds to saves and
 * to the lockstep checksum. */

uint32_t G_ConsistencyExtra(uint32_t hash) {
#define HASH(v) hash = G_HashValue(hash, (uint32_t)(v))
    HASH(level.resource_digest);
    if (level.slot_end) {
        HASH(level.slot_end);
    }
    if (netgame && netready) {
        for (int p = 1; p < doomcom->numplayers; ++p) {
            if (!D_PlayerIsHuman(p)) {
                HASH(p);
            }
        }
    }
    for (int p = 0; p < DC_PLAYER_COUNT; ++p) {
        HASH(level.peace[p]);
        HASH(level.alliance_offers[0][p]); HASH(level.alliance_offers[1][p]);
        HASH(level.exo_income[p]);
    }
    for (int owner = 0; owner < DC_PLAYER_COUNT; ++owner) {
        for (int row = 0; row < DC_DEPEND_ROWS; ++row) {
            HASH(level.purchases[owner][row].selected);
            HASH(level.purchases[owner][row].queued);
        }
    }
#undef HASH
    return DC_MissionHash(hash);
}

/* EXP vent_check switches the two harvesters to EDPLY and SDPL */
unsigned G_ArmorClass(const mobj_t *unit)                                    {
    if ((unit->traits & MF_HARVESTER) && (unit->harvest.phase == HARVEST_PHASE_MINING || unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED || unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED)) {
        return DC_ARMOR_EXTRACTOR;
    }
    return unit->info ? unit->info->armor_class : 0;
}

bool     P_IsAlly(const mobj_t *a, const mobj_t *b)                          {
    if (!a || !b) {
        return false;
    }
    // EXP mobiles_init sets both wildlife-to-player entries in the
    // peace table and leaves the wildlife diagonal clear.
    if (a->team == DC_TEAM_WILDLIFE || b->team == DC_TEAM_WILDLIFE) {
        return a->team < DC_PLAYER_COUNT || b->team < DC_PLAYER_COUNT;
    }
    // EXP tick_missiles 0x45b9d5 reads the shooter's current LunaTek timer at impact.
    const mobj_t *shooter = (a->traits & MF_MISSILE) && a->target ? a->target : a;
    if ((shooter != b && shooter->type_id != MT_DROPSHIP && shooter->special.confused && b->team < DC_PLAYER_COUNT) || a->allegiance == ALLEGIANCE_NEUTRAL || b->allegiance == ALLEGIANCE_NEUTRAL) {
        return false;
    }
    if (level.native_data && a->team < DC_PLAYER_COUNT && b->team < DC_PLAYER_COUNT && level.peace[a->team]) {
        return (level.peace[a->team] & (DC_PLAYER_SIGHT >> b->team)) != 0;
    }
    if (!netgame && !level.player_teams) {
        return P_AreAllegiancesAllied(a->allegiance, b->allegiance);
    }
    return a->owner == b->owner || (a->team < DC_PLAYER_COUNT && b->team < DC_PLAYER_COUNT && (level.peace[a->team] & (DC_PLAYER_SIGHT >> b->team)));
}

/* a city slot can sit across a cliff edge. Keep an existing reachable
 * firing position instead of chasing the unreachable FIN origin every tic. */
fixed2_t G_AttackApproach(mobj_t *unit, const mobj_t *target, fixed2_t goal) {
    if (unit->type_id != MT_DROPSHIP && unit->special.remaining && P_HasMoveOrder(unit) && !fixed2_equal(DC_ActiveGoal(unit), unit->movement.goal)) {
        return unit->movement.goal;
    }
    if (!target || (target->traits & MF_MOBILE) || (unit->traits & MF_FLY) || !unit->info || !P_HasMoveOrder(unit) || P_CheckPosition(&level, unit, goal)) {
        return goal;
    }
    const weapondef_t *weapon = P_MobjWeapon(unit, target);
    if (weapon && fixed2_distance_squared64(unit->movement.goal, goal) <= fixed_sq64(weapon->range)) {
        return unit->movement.goal;
    }
    return goal;
}

// EXP set_visible_map samples each native type at the start of the turn.
// Script transports belong to neutral seat 8 until a passenger lands.
bool     G_SightRadius(const mobj_t *actor, int *radius)                     {
    if (!level.native_data) {
        return true;
    }
    if (actor->type_id == MT_DROPSHIP || actor->capturable || DC_IsEffect(actor)) {
        return false;
    }
    if (actor->native_type_id < GAMESTAT_UNIT_COUNT) {
        const int *row    = dc_gamestat_units[actor->native_type_id].values;
        int        weight = level.daylight.weight;
        *radius = (weight * row[GAMESTAT_UNIT_OBS_NIGHT] + (256 - weight) * row[GAMESTAT_UNIT_OBS_DAY]) >> 8;
    }
    // EXP do_object_vision scales a dying slot's sight by the
    // remaining rot interval. The last visible ring has radius one.
    if ((actor->traits & MF_CORPSE_SIGHT) && *radius > 0) {
        int remaining = DC_ROT_TURNS - actor->special.transition;
        *radius = SDL_max(1, *radius * remaining / DC_ROT_TURNS);
    }
    return true;
}

bool     G_NonPlayerSight(const mobj_t *observer, const mobj_t *target)      {
    if (observer->team != DC_TEAM_WILDLIFE || !observer->info || target->team >= DC_PLAYER_COUNT) {
        return false;
    }
    int range = level.daylight.phase ? observer->info->sight.night : observer->info->sight.day;
    return fixed2_distance_squared64(fixed3_xy(observer->core.position), fixed3_xy(target->core.position)) <= fixed_sq64(FIXED_FROM_INT(range));
}

// ENGEXP manual release and depletion both play the deployed STAND set once.
static void fold_extractor(mobj_t *unit) {
    P_ClearMove(unit);
    unit->waypoints              = (waypoints_t){0};
    unit->movement.order_id      = 0;
    unit->movement.order_arrived = true;
    unit->core.momentum          = fixed3_zero();
    unit->harvest.phase          = HARVEST_PHASE_RETRACTING;
    unit->harvest.timer_ms       = 0;
    DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_ONCE);
}

bool        DC_ExtractorOrder(mobj_t *unit, const ticcmd_t *cmd) {
    if (!(unit->traits & MF_HARVESTER)) {
        return false;
    }
    if (unit->harvest.phase == HARVEST_PHASE_RETRACTING) {
        if (cmd->order == TC_STOP) {
            unit->movement.order_arrived = true;
        } else if (cmd->order == TC_ORDER || cmd->order == TC_MOVE || cmd->order == TC_HARVEST) {
            fixed2_t goal = fixed3_xy(cmd->position);
            ivec2_t  cell = fixed2_cell(goal);
            if (L_Contains(&level, cell.x, cell.y)) {
                unit->movement.goal          = goal;
                unit->movement.order_arrived = false;
            }
        }
        return true;
    }
    // a spent vent has already released its reservation. Allow planning
    // the next task while DC_MoveStep keeps the worker on the current cell.
    if (DC_ExtractorFolding(unit)) {
        return false;
    }
    if (unit->harvest.phase != HARVEST_PHASE_MINING && unit->native_type_id != DC_TYPE_EXPLOITER_DEPLOYED && unit->native_type_id != DC_TYPE_BROZAAR_DEPLOYED) {
        return false;
    }
    if (cmd->order == TC_DEPLOY && DC_CanUndeploy()) {
        fold_extractor(unit);
    }
    return true;
}

bool        G_GameMining(level_t *map, mobj_t *unit, resourcevent_t *vent) {
    if (!map->native_data) {
        return false;
    }
    // vent_check owns the countdown and signals completion on a world turn
    if (unit->harvest.phase == HARVEST_PHASE_TURNING) {
        if (!P_VentYields(vent)) {
            unit->harvest.phase    = HARVEST_PHASE_NONE;
            unit->harvest.target   = -1;
            unit->harvest.timer_ms = 0;
        } else if (!ivec2_equal(DC_OccupiedPosition(unit), vent->cell)) {
            // a detour may have ended one cell short of the vent.
            // only its actual occupant receives deployment ticks.
            unit->harvest.phase          = HARVEST_PHASE_TO_MINE;
            unit->harvest.timer_ms       = 0;
            unit->movement.turn_timer_ms = 0;
            if (!DC_Occupant(vent->cell, false, false)) {
                P_MoveUnitTo(map, unit, vent->attachment);
            }
        } else if (!unit->harvest.timer_ms) {
            unit->harvest.timer_ms = DC_ATTACH_TICKS * WORLD_CLOCK_MS;
            if (unit->native_type_id == DC_TYPE_EXPLOITER) {
                unit->core.angle = dc_direction_to_angle(DC_DOCK_DIRECTION);
            }
        }
        return true;
    }
    /* EXP 0x41b86f exhausts the vent before the next full extraction */
    if (unit->harvest.phase == HARVEST_PHASE_MINING && vent->active && vent->rate > 0 && vent->amount <= vent->rate) {
        vent->amount           = 0;
        vent->active           = false;
        unit->harvest.target   = -1;
        unit->harvest.phase    = HARVEST_PHASE_NONE;
        unit->harvest.timer_ms = 0;
        P_DamageMobj(unit, NULL, DC_VENT_DAMAGE);
        if (!unit->remove && unit->hp > 0) {
            P_SetMobjState(unit, mobjinfo[unit->type_id].spawnstate);
            unit->traits |= MF_MOBILE;
            DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_ONCE);
            // depletion is detected between FIN turns. The first turn
            // displays frame zero before Update_Animation increments it.
            unit->anim.timer = 1;
        }
    }
    /* DC_TickIncome credits all active extractors on a shared native clock */
    return true;
}

bool     G_UnitCommandable(const mobj_t *unit)                               {
    if (unit->capturable || unit->allegiance == ALLEGIANCE_NEUTRAL) {
        return false;
    }
    int vent = unit->harvest.target;
    return unit->harvest.phase != HARVEST_PHASE_MINING || (unsigned)vent >= (unsigned)level.resource_vent_count || !level.resource_vents[vent].active || DC_CanUndeploy();
}

bool G_GameCommand(int player, const ticcmd_t *cmd)                                                      {
    switch (cmd->order) {
    case TC_ALLY:
    case TC_SHARE_SIGHT:
        // keep the immediate refresh for an interactive offer. Script
        // changes occur after the sweep and apply on its next turn.
        if (DC_SetAlliance(player, cmd->target, cmd->order == TC_SHARE_SIGHT, cmd->product != 0)) {
            DC_ApplyAlliances(&level);
            P_UpdateSight();
        }
        return true;
    case TC_GIVE:
        if (cmd->target < 8 && cmd->target != (unsigned)player &&
            DC_PlayerActive(cmd->target) && level.player_resources[player][0] > 1000 &&
            level.player_resources[cmd->target][0] <= INT_MAX - 1000) {
            level.player_resources[player][0] -= 1000;
            level.player_resources[cmd->target][0] += 1000;
        }
        return true;
    case TC_PURCHASE:
        DC_SelectPurchase(player, cmd->product, cmd->target != 0);
        return true;
    case TC_SUBMIT:
        DC_SubmitPurchases(player);
        return true;
    default:
        return false;
    }
}

bool G_GameUnitCommand(int player, const ticcmd_t *cmd, mobj_t *const *units, int count, mobj_t *target) {
    (void)player;
    (void)target;
    if (cmd->order != TC_ATTACK_GROUND && cmd->order != TC_SPELL) {
        return false;
    }
    ivec2_t cell = fixed2_cell(fixed3_xy(cmd->position));
    if (!L_Contains(&level, cell.x, cell.y)) {
        return true;
    }
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (cmd->order == TC_SPELL) {
            DC_ArmSecondary(unit, cmd->target, cell);
        } else if (unit->type_id == MT_THUNDERBOLT || unit->type_id == MT_ATRIL) {
            // a new point order waits for the reserved step to finish
            fixed2_t point = fixed2_cell_center(cell);
            if (unit->special.remaining && P_HasMoveOrder(unit)) {
                P_MoveUnitTo(&level, unit, point);
            } else {
                P_ClearMove(unit);
            }
            unit->attack.target       = NULL;
            unit->waypoints           = (waypoints_t){0};
            unit->special.guard_order = DC_GUARD_IDLE;
            unit->special.ground      = point;
            unit->special.bombard     = DC_BOMBARD_GROUND;
        }
    }
    return true;
}

void G_InterruptOrders(const ticcmd_t *cmd, mobj_t *const *units, int count, bool late)                  {
    if (late || cmd->order == TC_MODE || cmd->order == TC_BUILD) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (unit->type_id != MT_DROPSHIP && unit->native_type_id != DC_TYPE_HYYK && (unit->traits & MF_ATTACK)) {
            unit->special.guard_order = cmd->order == TC_ATTACK ? DC_GUARD_ORDERED : DC_GUARD_IDLE;
        }
        if (cmd->order == TC_STOP && unit->type_id != MT_DROPSHIP && unit->native_type_id != DC_TYPE_FIELD) {
            unit->special.active_x = (uint16_t)(unit->core.position.x / DC_NATIVE_SCALE);
            unit->special.active_y = (uint16_t)(unit->core.position.y / DC_NATIVE_SCALE);
        }
        if (unit->type_id != MT_DROPSHIP && unit->special.bombard) {
            unit->special.bombard = false;
            unit->special.ground  = (fixed2_t){0};
        }
    }
}

void G_FreeLevelData(level_t *map)                                                                       {
    DC_FreeAnimations(map);
    DC_FreeLighting();
}

const uint32_t *G_AllianceMasks(const level_t *map)       {
    return map->peace;
}

bool            DC_DynamicSlot(const mobj_t *unit)        {
    return unit->thinker.function == P_MobjThinker && !unit->remove && unit->type_id != MT_DROPSHIP && !DC_IsEffect(unit) && (unit->type_id < MT_EXCOPOD || unit->type_id > MT_ALIEN_RSCHIVE) && unit->type_id != MT_CITY_TOWER && unit->type_id != MT_PIMPTOWR;
}

// EXP 0x4234d3 runs the wildlife orders before the mobile slot scan.
void            G_ClockBegin(int64_t clock)               {
    // Tick updates the accepted team masks before the sight sweep.
    // A VISION command later in the turn is effective on the next one.
    if (level.native_data && !netgame && !DC_LevelSkirmish(&level)) {
        DC_ApplyAlliances(&level);
    }
    if (!(clock % DC_SIGHT_PERIOD)) {
        P_UpdateSight();
    }
    if (!(clock % DC_FAUNA_PERIOD)) {
        DC_TickWildlife(clock == DC_FAUNA_PERIOD);
    }
    unsigned towers = DC_RunTriggers(clock);
    if (!level.native_data) {
        return;
    }
    DC_TickConstruction(clock);
    DC_ReleaseUnits();
    // set_troop_at 0x425d55 reuses the last vacant mobile slot. Keep
    // external IDs unchanged for command references and saved targets.
    bool       used[MAX_OBJECTS] = {0};
    int        end               = SDL_max(DYNAMIC_OBJECT_FIRST, level.slot_end);
    thinker_t *pending           = NULL;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function == P_MobjThinker && !unit->remove && (unit->hp > 0 || unit->type_id == MT_VENT)) {
            if (towers && unit->type_id == MT_CITY_TOWER && unit->team < DC_PLAYER_COUNT && (towers & (1u << unit->team)) && DC_CouncilActor(DC_TYPE_PIMP_TOWER)) {
                unit->type_id        = MT_PIMPTOWR;
                unit->native_type_id = DC_TYPE_PIMP_TOWER;
                unit->info           = actor_type_by_id(MT_PIMPTOWR);
                P_SetMobjState(unit, S_PIMPTOWR_STAND);
            }
            if (unit->type_id != MT_DROPSHIP) {
                DC_AdvanceAnimation(unit);
            }
        }
        if (!DC_DynamicSlot(unit)) {
            continue;
        }
        if (unit->native_type_id != DC_TYPE_RESEARCH_SITE && unit->special.spotted_for) {
            --unit->special.spotted_for;
        }
        unsigned slot = unit->special.slot;
        if (slot >= DYNAMIC_OBJECT_FIRST && slot < MAX_OBJECTS && !used[slot]) {
            used[slot] = true;
            if ((int)slot >= end) {
                end = (int)slot + 1;
            }
        } else {
            unit->special.slot = 0;
            if (!pending) {
                pending = p;
            }
        }
    }
    int free_slot = end - 1;
    for (thinker_t *p = pending, *next; p && p != &thinkercap; p = next) {
        next = p->next;
        mobj_t *unit = (mobj_t *)p;
        if (!DC_DynamicSlot(unit) || unit->special.slot) {
            continue;
        }
        while (free_slot >= DYNAMIC_OBJECT_FIRST && used[free_slot]) {
            --free_slot;
        }
        if (free_slot >= DYNAMIC_OBJECT_FIRST) {
            unit->special.slot = (uint16_t)free_slot--;
            // do_unit visits the reused slot before later occupants.
            // relink on insertion, before P_RunThinkers starts its walk.
            for (thinker_t *other = thinkercap.next; other != p; other = other->next) {
                const mobj_t *actor = (const mobj_t *)other;
                if (DC_DynamicSlot(actor) && actor->special.slot > unit->special.slot) {
                    p->prev->next     = p->next;
                    p->next->prev     = p->prev;
                    p->prev           = other->prev;
                    p->next           = other;
                    other->prev->next = p;
                    other->prev       = p;
                    break;
                }
            }
        } else if (end < MAX_OBJECTS) {
            unit->special.slot = (uint16_t)end++;
        }
    }
    // world +0x7d40 never shrinks when the highest slot is freed.
    // reuse that hole first, even if an earlier slot is also vacant.
    level.slot_end = (uint16_t)end;
}

void            G_ClockEnd(int64_t before, int64_t clock) {
    if (clock != before) {
        DC_TickSupport(clock);
        if (!level.mission) {
            DC_TickIncome(clock);
        }
    }
    if (level.animations) {
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            if (p->function == P_MobjThinker && !((mobj_t *)p)->remove) {
                DC_ShowAnimation((mobj_t *)p);
            }
        }
    }
}

bool G_GameSave(const char *path, const char *name, const app_t *app,
                const AiContext *ai, const hudtext_t *hud) {
    return DC_SaveGame(path, name, app, ai, hud);
}

bool G_GameLoad(const char *path, app_t *app, AiContext *ai, hudtext_t *hud) {
    return DC_LoadGame(path, app, ai, hud);
}

/* The generic save body (network resync) carries what DC adds to a level. */
typedef struct {
    uint8_t offers[2][8], purchases[sizeof(level.purchases)];
    uint32_t peace[8];
    int exo_income[8];
    size_t mission_size;
} dc_extra_t;

// a rewind must discard slots allocated during prediction. Only private
// checkpoints append the limit, keeping the peer archive unchanged.
size_t G_SaveExtraSize(void)                     {
    size_t mission = 0;
    DC_MissionArchive(&mission);
    return sizeof(dc_extra_t) + mission + (net_checkpoint ? sizeof(level.slot_end) : 0);
}

void   G_SaveExtra(void *out)                    {
    size_t      mission = 0;
    const void *archive = DC_MissionArchive(&mission);
    dc_extra_t  extra   = {.mission_size = mission};
    uint8_t    *payload = (uint8_t *)out + sizeof(extra);
    memcpy(extra.offers, level.alliance_offers, sizeof(extra.offers));
    memcpy(extra.purchases, level.purchases, sizeof(extra.purchases));
    memcpy(extra.peace, level.peace, sizeof(extra.peace));
    memcpy(extra.exo_income, level.exo_income, sizeof(extra.exo_income));
    memcpy(out, &extra, sizeof(extra));
    if (mission) {
        memcpy(payload, archive, mission);
    }
    if (net_checkpoint) {
        memcpy(payload + mission, &level.slot_end, sizeof(level.slot_end));
    }
}

bool   G_LoadExtra(const void *data, size_t size) {
    dc_extra_t extra;
    uint16_t   slot_end = level.slot_end;
    if (size < sizeof(extra)) {
        return false;
    }
    if (net_checkpoint) {
        if (size - sizeof(extra) < sizeof(slot_end)) {
            return false;
        }
        size -= sizeof(slot_end);
        memcpy(&slot_end, (const uint8_t *)data + size, sizeof(slot_end));
        if (slot_end > MAX_OBJECTS) {
            return false;
        }
    }
    memcpy(&extra, data, sizeof(extra));
    const uint8_t *mission = (const uint8_t *)data + sizeof(extra);
    if (extra.mission_size != size - sizeof(extra) || !DC_ValidateMissionArchive(mission, extra.mission_size) || !DC_RestoreMission(mission, extra.mission_size)) {
        return false;
    }
    level.slot_end = slot_end;
    memcpy(level.alliance_offers, extra.offers, sizeof(extra.offers));
    memcpy(level.purchases, extra.purchases, sizeof(extra.purchases));
    memcpy(level.peace, extra.peace, sizeof(extra.peace));
    memcpy(level.exo_income, extra.exo_income, sizeof(extra.exo_income));
    return true;
}

// make_troop appends type bytes to the producer's FIFO, including mixed orders.
bool G_QueueLocksProduct(const StaticProductDefinition *product) {
    (void)product;
    return false;
}
