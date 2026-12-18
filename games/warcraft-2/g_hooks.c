#include "engine.h"
#include "warcraft-2.h"
#include "w2_local.h"

/* Warcraft II's share of the engine's game hooks: orders only it has, the
 * state it adds to the lockstep checksum, and how it interrupts a unit. */

fixed2_t    G_AttackApproach(mobj_t *unit, const mobj_t *target, fixed2_t goal) {
    return W2_AttackApproach(unit, target, goal);
}

bool        w2_can_board(const mobj_t *passenger, const mobj_t *carrier) {
    (void)carrier;
    return mobjinfo[passenger->type_id].w2.domain == W2_DOMAIN_LAND;
}

void        w2_on_carrier_lost(mobj_t *passenger, mobj_t *carrier) {
    (void)carrier;
    passenger->w2.buffs[W2_BUFF_ARMOR] = 0;
    P_DamageMobj(passenger, NULL, passenger->hp);
    P_RemoveMobj(passenger);
}

uint32_t    G_ConsistencyExtra(uint32_t hash) {
    hash = G_HashValue(hash, W2_CombatState());
    const w2_pud_t *pud = level.native_data;
    if (pud && pud->regions) {
        hash = G_HashValue(hash, pud->region_digest);
    }
    if (pud && pud->animation_hash) {
        hash = G_HashValue(hash, pud->animation_hash);
    }
    for (int p = 0; p < 8; ++p) {
        hash = G_HashValue(hash, (uint32_t)level.w2_research[p]);
        hash = G_HashValue(hash, (uint32_t)(level.w2_research[p] >> 32));
    }
    const w2_mission_t *mission = level.mission;
    if (mission && mission->scripts.signature) {
        hash = G_HashValue(hash, mission->scripts.signature);
        for (int p = 0; p < AI_MAX_TEAMS; ++p) {
            const w2_script_t *script = &mission->scripts.player[p];
            if (!script->pc) {
                continue;
            }
            hash = G_HashValue(hash, p);
            hash = G_HashValue(hash, script->pc);
            hash = G_HashValue(hash, script->wait);
            for (int i = 0; i < W2_AI_VARIABLES; ++i) {
                hash = G_HashValue(hash, script->vars[i]);
            }
        }
    }
    if (mission && mission->campaign.number) {
        hash = G_HashValue(hash, mission->campaign.number);
        hash = G_HashValue(hash, mission->campaign.orc);
        hash = G_HashValue(hash, mission->progress.rescued);
        hash = G_HashValue(hash, mission->progress.escorted);
        hash = G_HashValue(hash, mission->progress.circle_wait);
    }
    if (mission && (netgame || mission->campaign.number)) {
        hash = G_HashValue(hash, mission->progress.countdown);
    }
    hash = W2_WallHash(W2_TallyHash(hash));
    return W2_Legacy() ? hash : w2_order_hash(W2_MatchHash(hash));
}

/* a surrender command always applies to the issuing seat */
bool        G_GameCommand(int player, const ticcmd_t *cmd) {
    if (cmd->order != TC_SUBMIT || cmd->product != W2_SUBMIT_SURRENDER || cmd->count || !netgame || !D_PlayerIsHuman(player) || level.outcome) {
        return false;
    }
    w2_mission_t *mission = level.mission;
    if (mission) {
        mission->progress.countdown = 0;
    }
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->owner != player || unit->remove || unit->hp <= 0 || !G_UnitHoldsSide(unit)) {
            continue;
        }
        unit->w2.buffs[W2_BUFF_ARMOR] = 0;
        P_DamageMobj(unit, NULL, unit->hp);
    }
    return true;
}

bool        G_UnitCommandable(const mobj_t *unit) {
    return !unit->transport.boarded && (W2_Legacy() || unit->w2.build_phase != W2_BUILD_WORKING);
}

/* special orders replace an escort or patrol only after acceptance */
void        w2_end_march(mobj_t *unit, ticorder_t next) {
    unit->target    = NULL;
    unit->w2.march  = 0;
    unit->move_only = false;
    if (next != TC_ATTACK_GROUND) {
        unit->w2.ground.active = false;
    }
    if (next != TC_WAYPOINT) {
        unit->waypoints = (waypoints_t){0};
    }
}

bool        G_GameUnitCommand(int player, const ticcmd_t *cmd, mobj_t *const *units, int count, mobj_t *target) {
    /* like Stratagus' explicit attack, skip self and incompatible weapons.
     * let the combat ticker approach to weapon range, never move onto the ally */
    if (cmd->order == TC_ATTACK && cmd->target && cmd->product == W2_FORCE_ATTACK && !W2_Legacy()) {
        for (int i = 0; i < count; ++i) {
            mobj_t *unit = units[i];
            if (!W2_CanForceAttack(unit, target)) {
                continue;
            }
            G_InterruptOrders(cmd, &unit, 1, false);
            P_ClearMove(unit);
            unit->movement.order_id      = 0;
            unit->movement.order_arrived = false;
            unit->attack.target          = target;
            unit->w2.march               = W2_FORCE_ATTACK;
        }
        return true;
    }
    if (cmd->order == TC_ORDER || cmd->order == TC_MOVE || (cmd->order == TC_ATTACK && !cmd->target) || (cmd->order == TC_PATH && cmd->path.mode == WP_BACKTRACK && cmd->path.count == 1)) {
        w2_move_order(cmd, units, count, target);
        return true;
    }
    if (cmd->order == TC_STAND_GROUND) {
        ticcmd_t stop = *cmd;
        stop.order = TC_STOP;
        G_RunTiccmd(player, &stop);
        for (int i = 0; i < count; ++i) {
            units[i]->w2.stand_ground = true;
        }
        return true;
    }
    if (cmd->order == TC_CONSTRUCT && cmd->product) {
        if (cmd->product > 0 && cmd->product <= UINT16_MAX && W2_ConstructOrder(units[0], (uint16_t)cmd->product, fixed2_cell(fixed3_xy(cmd->position)))) {
            w2_end_march(units[0], cmd->order);
        }
        return true;
    }
    if (cmd->order == TC_ATTACK_GROUND && !L_Contains(&level, fixed_floor_int(cmd->position.x), fixed_floor_int(cmd->position.y))) {
        return true;
    }
    for (int i = 0; i < count; ++i) {
        mobj_t *unit     = units[i];
        bool    accepted = false;
        switch (cmd->order) {
        case TC_CANCEL_PRODUCTION:
            if (!cmd->target) {
                W2_CancelProduction(unit);
            } else if (unit->production && (unsigned)cmd->product < (unsigned)unit->production->queue_count) {
                productionitem_t               queued  = P_ProductionItem(unit->production, cmd->product);
                const StaticProductDefinition *product = G_ModelProductByClassType(NULL, queued.product_class, queued.product_type);
                if (product && (unsigned)product->ui_id == cmd->target) {
                    W2_CancelProductionAt(unit, cmd->product);
                }
            }
            break;
        case TC_CONSTRUCT:
            W2_CancelConstruction(unit);
            break;
        case TC_BOARD:
            W2_BoardOrder(unit, target);
            break;
        case TC_UNLOAD:
            accepted = cmd->target ? W2_UnloadPassengerOrder(unit, cmd->target, fixed3_xy(cmd->position)) : W2_UnloadOrder(unit, fixed3_xy(cmd->position));
            break;
        case TC_SPELL:
            accepted = W2_CastOrder(unit, cmd->product, target, cmd->position);
            break;
        case TC_REPAIR:
            accepted = W2_RepairOrder(unit, target);
            break;
        case TC_RETURN_GOODS:
            accepted = W2_ReturnGoods(unit);
            break;
        case TC_ATTACK_GROUND:
            accepted = W2_GroundOrder(unit, cmd->position);
            break;
        default:
            return false;
        }
        if (accepted) {
            w2_end_march(unit, cmd->order);
        }
    }
    return true;
}

void        G_InterruptOrders(const ticcmd_t *cmd, mobj_t *const *units, int count, bool late) {
    bool interrupts = late ? cmd->order == TC_ORDER : cmd->order == TC_STOP || cmd->order == TC_MOVE || cmd->order == TC_ATTACK || cmd->order == TC_PATH || cmd->order == TC_WAYPOINT;
    if (!interrupts) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        W2_InterruptRepair(units[i]);
        W2_InterruptHarvest(units[i]);
        W2_InterruptBuild(units[i]);
        P_InterruptBoarding(units[i]);
        w2_end_march(units[i], cmd->order);
        units[i]->w2.stand_ground     = false;
        units[i]->w2.cast.spell       = 0;
        units[i]->transport.unloading = false;
    }
}

/* hidden workers contribute sight only from inside a gold mine */
bool        G_SightRadius(const mobj_t *actor, int *radius) {
    if (actor->transport.boarded || (P_MobjIsHidden(actor) && (actor->harvest.phase != HARVEST_PHASE_MINING || actor->harvest.resource_type != 0))) {
        return false;
    }
    *radius = W2_SightRange(actor);
    return true;
}

bool        G_ViewerSees(const mobj_t *target, int owner, int team) {
    (void)team;
    return owner >= 0 && W2_VisibleTo(target, owner);
}

bool        G_GameHarvestAt(mobj_t *const *units, int count, fixed2_t position, bool *issued) {
    *issued = false;
    for (int i = 0; i < count; ++i) {
        if (W2_HarvestOrder(units[i], position)) {
            w2_end_march(units[i], TC_HARVEST);
            *issued = true;
        }
    }
    return true;
}

/* Archers, axethrowers, knights and ogres trained after their elite research
 * leave the barracks as rangers, berserkers, paladins and ogre-magi. */
void        G_UnitProduced(mobj_t *unit, const mobj_t *producer) {
    W2_UpgradeUnit(unit);
    W2_TallyProduced(unit);
    w2_ready_event(unit);
    if (!W2_Legacy()) {
        w2_apply_rally(unit, producer);
    }
}

void        G_UnitKilled(mobj_t *victim, mobj_t *killer) {
    W2_TallyKill(victim, killer);
}
