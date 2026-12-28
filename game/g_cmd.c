#include "engine.h"
#include "i_platform.h"
#ifdef RTS_MODULE_DARK_COLONY
#include "dark-colony.h"
#endif
#include <limits.h>

#ifdef RTS_ROLLBACK
/* make room ahead of the normal input queue for a discarded network epoch */
enum { MAXPENDINGCOMMANDS = 64 + 256 };
#else
enum { MAXPENDINGCOMMANDS = 64 };
#endif
static ticcmd_t pending[MAXPENDINGCOMMANDS];
static unsigned commandhead, commandcount;
bool paused;
hudtext_t chat_text;

void G_ClearTiccmds(void) {
    commandhead = commandcount = 0;
    chat_text = (hudtext_t){0};
}

bool G_QueueTiccmd(const ticcmd_t *cmd) {
    if (!cmd || cmd->count > MAXCOMMANDUNITS || (unsigned)cmd->order > TC_MAX ||
        cmd->order == TC_RESYNC) return false;
    if (cmd->order == TC_PATH && (cmd->path.count < 1 || cmd->path.count > MAXWAYPOINTS ||
                                 (unsigned)cmd->path.mode > WP_ONCE)) return false;
    if (!netactive) { G_RunTiccmd(consoleplayer, cmd); return true; }
#ifdef RTS_ROLLBACK
    if (commandcount >= 64) {
#else
    if (commandcount == MAXPENDINGCOMMANDS) {
#endif
        fprintf(stderr, "Order queue full; order was not accepted.\n");
        return false;
    }
    pending[(commandhead + commandcount++) % MAXPENDINGCOMMANDS] = *cmd;
    return true;
}

#ifdef RTS_ROLLBACK
void G_PrependOrder(const ticcmd_t *cmd) {
    if (commandcount < MAXPENDINGCOMMANDS) {
        commandhead = (commandhead + MAXPENDINGCOMMANDS - 1) % MAXPENDINGCOMMANDS;
        pending[commandhead] = *cmd;
        ++commandcount;
    }
}
#endif

void G_BuildTiccmd(ticcmd_t *cmd) {
    *cmd = (ticcmd_t){0};
    if (commandcount) {
        *cmd = pending[commandhead];
        commandhead = (commandhead + 1) % MAXPENDINGCOMMANDS;
        --commandcount;
    }
}

static bool selected_command(ticcmd_t *cmd, mobj_t *const *units, int count) {
#ifdef RTS_ORDER_MODIFIERS
    if ((cmd->order == TC_ORDER || cmd->order == TC_MOVE) && !cmd->target) {
        SDL_Keymod mods = I_GetModState();
        if (mods & KMOD_ALT) cmd->order = TC_MOVE;
        else if (mods & KMOD_CTRL) cmd->order = TC_ORDER;
    }
#endif
#ifdef RTS_QUEUED_ORDERS
    cmd->queued = (I_GetModState() & KMOD_SHIFT) != 0;
#endif
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (!P_MobjIsSelected(unit) || unit->owner != consoleplayer || unit->remove || unit->hp <= 0) continue;
        if (cmd->count == MAXCOMMANDUNITS) {
            fprintf(stderr, "Too many units in one order (maximum %d).\n", MAXCOMMANDUNITS);
            return false;
        }
#ifdef RTS_MODULE_WARCRAFT_2
        /* distinguish an intentional allied click from a normal attack
         * whose target changed sides while the command was in flight */
        if (!cmd->count && cmd->order == TC_ATTACK && cmd->target) {
            const mobj_t *target = P_MobjById(cmd->target);
            if (target && P_IsAlly(unit, target) && !W2_Hostile(unit, target)) {
                cmd->product = W2_FORCE_ATTACK;
            }
        }
#endif
        cmd->units[cmd->count++] = unit->id;
    }
    if (!cmd->count || !G_QueueTiccmd(cmd)) return false;
    /* The units answer an order to go somewhere or do something. */
    if (cmd->order == TC_ORDER || cmd->order == TC_MOVE || cmd->order == TC_ATTACK ||
        cmd->order == TC_HARVEST || cmd->order == TC_PATH)
        S_Bark(units, count, cmd->order == TC_ATTACK ? SE_ACK_ATTACK : SE_ACK, true);
    return true;
}

bool G_SelectedTiccmd(ticorder_t order, mobj_t *const *units, int count,
                     fixed2_t position, uint32_t target) {
    ticcmd_t cmd = { .order = order, .position = fixed3_from_fixed2(position, 0), .target = target };
    return selected_command(&cmd, units, count);
}

bool G_PathOrder(mobj_t *const *units, int count, const waypoints_t *path) {
    if (!path || path->count < 1 || path->count > MAXWAYPOINTS ||
        (unsigned)path->mode > WP_ONCE) return false;
    for (int i = 0; i < path->count; ++i)
        if (!L_Contains(&level, path->points[i].x, path->points[i].y)) return false;
    ticcmd_t cmd = {.order = TC_PATH, .path = *path};
    cmd.path.current = 0;
    cmd.path.backwards = false;
    return selected_command(&cmd, units, count);
}

bool G_BuildOrder(mobj_t *producer, int product) {
    if (!producer || producer->owner != consoleplayer) return false;
    ticcmd_t cmd = { .order = TC_BUILD, .product = product, .count = 1, .units = { producer->id } };
    return G_QueueTiccmd(&cmd);
}

bool G_ConstructOrder(mobj_t *builder, int type, ivec2_t cell) {
    if (!builder || builder->owner != consoleplayer || type < 0) return false;
    ticcmd_t cmd = { .order = TC_CONSTRUCT, .product = type, .count = 1, .units = { builder->id },
                     .position = fixed3_from_fixed2(fixed2_cell_center(cell), 0) };
#ifdef RTS_MODULE_WARCRAFT_2
    cmd.queued = (I_GetModState() & KMOD_SHIFT) != 0;
#endif
    return G_QueueTiccmd(&cmd);
}

bool G_CancelConstructionOrder(mobj_t *site) {
    if (!site || site->owner != consoleplayer) return false;
    ticcmd_t cmd = { .order = TC_CONSTRUCT, .product = 0, .count = 1, .units = { site->id } };
    return G_QueueTiccmd(&cmd);
}

void G_RunTiccmd(int player, const ticcmd_t *cmd) {
    if (!cmd || cmd->order == TC_NONE || cmd->order == TC_RESYNC || (unsigned)cmd->order > TC_MAX || cmd->count > MAXCOMMANDUNITS ||
        player < 0 || player >= RTS_MODEL_MAX_PLAYERS) return;
    if (cmd->order == TC_PATH) {
        if (cmd->path.count < 1 || cmd->path.count > MAXWAYPOINTS ||
            (unsigned)cmd->path.mode > WP_ONCE) return;
        for (int i = 0; i < cmd->path.count; ++i)
            if (!L_Contains(&level, cmd->path.points[i].x, cmd->path.points[i].y)) return;
    }
    if (cmd->order == TC_PAUSE) { paused = !paused; return; }
    if (cmd->order == TC_CHAT) {
        if (cmd->text[0] && memchr(cmd->text, 0, sizeof(cmd->text)) &&
            (cmd->target & (1u << consoleplayer))) {
            char        message[256];
            char        fallback[NET_NAME_SIZE];
            const char *name = I_NetPlayerName(player);
            if (!name[0]) {
                G_EncodeText(fallback, sizeof(fallback), M_va("Player %d", player + 1));
                name = fallback;
            }
            snprintf(message, sizeof(message), "%s: %s", name, cmd->text);
            HU_PushMessage(&chat_text, message, 10000);
        }
        return;
    }
    if (cmd->order == TC_SPEED) {
        if (!netgame || player == 0) D_SetGameSpeed(cmd->product);
        return;
    }
#ifdef RTS_MODULE_WARCRAFT_2
    if (W2_ChangeRelation(player, cmd) || W2_HandleOrder(player, cmd)) {
        return;
    }
#endif
    if (G_GameCommand(player, cmd)) return;
    mobj_t *units[MAXCOMMANDUNITS], *target = NULL;
    int count = 0;
    /* Resolve in thinker order, never in UI selection order or by array index. */
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *unit = (mobj_t *)th;
        if (unit->remove || unit->hp <= 0) continue;
        if (unit->id == cmd->target) target = unit;
        if (unit->owner != player) continue;
        if (!G_UnitCommandable(unit)) continue;
        for (unsigned i = 0; i < cmd->count; ++i) {
            if (unit->id != cmd->units[i]) continue;
#ifdef RTS_MODULE_DARK_COLONY
            if (DC_ExtractorOrder(unit, cmd)) {
                break;
            }
#endif
            units[count++] = unit;
            break;
        }
    }
    if (!count) return;
    if (G_GameUnitCommand(player, cmd, units, count, target)) return;
    if (cmd->order == TC_CONSTRUCT) {
        const StaticProductDefinition *product = G_ModelProductByUIId(NULL, cmd->product);
        ivec2_t cell = {cmd->position.x >> FIXED_FRAC_BITS, cmd->position.y >> FIXED_FRAC_BITS};
        G_PlaceProduct(units[0], product, cell);
        return;
    }
    if (cmd->order >= TC_REPAIR) return; /* Orders only a game's hook understands. */
    if (cmd->order == TC_ATTACK) {
        bool eligible = false;
        for (int i = 0; i < count; ++i) eligible |= P_CanTarget(units[i], target);
        if (!eligible) return;
    }
    if ((cmd->order == TC_MOVE || cmd->order == TC_ORDER || cmd->order == TC_HARVEST) &&
        !L_Contains(&level, cmd->position.x >> FIXED_FRAC_BITS,
                    cmd->position.y >> FIXED_FRAC_BITS)) return;
    G_InterruptOrders(cmd, units, count, false);
    if (cmd->order == TC_MODE) {
        for (int i = 0; i < count; ++i) {
            units[i]->move_only = cmd->target != 0;
            if (units[i]->move_only) units[i]->attack.target = NULL;
        }
        return;
    }
    if (cmd->order == TC_PATH || cmd->order == TC_WAYPOINT) {
        ivec2_t point = {cmd->position.x >> FIXED_FRAC_BITS, cmd->position.y >> FIXED_FRAC_BITS};
        if (cmd->order == TC_WAYPOINT && !L_Contains(&level, point.x, point.y)) return;
        for (int i = 0; i < count; ++i) {
            mobj_t *actor = units[i];
            if (!(actor->traits & MF_MOBILE)) continue;
            if (cmd->order == TC_PATH) {
                actor->waypoints = cmd->path;
                actor->waypoints.current = 0;
                actor->waypoints.backwards = false;
#ifdef RTS_MODULE_DARK_COLONY
                DC_PreparePatrol(actor);
                if (!actor->waypoints.count) {
                    continue;
                }
#endif
            } else {
                if (!cmd->target) actor->waypoints = (waypoints_t){.mode = WP_LOOP};
                if (actor->waypoints.count < MAXWAYPOINTS)
                    actor->waypoints.points[actor->waypoints.count++] = point;
            }
            if (cmd->order == TC_PATH || !cmd->target) {
                actor->attack.target = NULL;
                actor->harvest.target = -1;
                actor->harvest.base = NULL;
                actor->harvest.phase = actor->harvest.timer_ms = 0;
                P_ClearMove(actor);
                actor->movement.order_id = 0;
                actor->movement.order_arrived = false;
                P_MoveUnitTo(&level, actor, fixed2_cell_center(actor->waypoints.points[0]));
            }
        }
        return;
    }
    if (cmd->order != TC_BUILD)
        for (int i = 0; i < count; ++i) units[i]->waypoints = (waypoints_t){0};
    if (cmd->order == TC_DEPLOY) {
        for (int i = 0; i < count; ++i) P_Deploy(units[i]);
        return;
    }
    fixed2_t goal = fixed3_xy(cmd->position);
    if (cmd->order == TC_BUILD) {
        const StaticProductDefinition *product = G_ModelProductByUIId(NULL, cmd->product);
        G_PlayerBuildProduct(units[0], product);
        return;
    }
    if (cmd->order == TC_STOP) {
        for (int i = 0; i < count; ++i) {
            mobj_t *unit = units[i];
            P_ClearMove(unit);
            unit->movement.goal = fixed3_xy(unit->core.position);
            unit->movement.order_id = 0;
            unit->movement.order_arrived = true;
            unit->attack.target = NULL;
            unit->harvest.target = -1;
            unit->harvest.base = NULL;
            unit->harvest.phase = unit->harvest.timer_ms = 0;
            unit->core.momentum = fixed3_zero();
        }
        return;
    }
    if (cmd->order == TC_ATTACK) {
        goal = fixed3_xy(target->core.position);
    } else {
        target = NULL;
        if (cmd->order == TC_HARVEST || cmd->order == TC_ORDER) {
            bool harvested = P_HarvestUnitsAt(&level, units, count, goal, cmd->internal);
            if (harvested || cmd->order == TC_HARVEST) return;
        }
    }
    if (!L_Contains(&level, cmd->position.x >> FIXED_FRAC_BITS,
                   cmd->position.y >> FIXED_FRAC_BITS) && cmd->order != TC_ATTACK) return;
    G_InterruptOrders(cmd, units, count, true);
    for (int i = 0; i < count; ++i) {
        if (R_Policy()->input == INPUT_RIGHT_CLICK_ORDERS)
            units[i]->move_only = cmd->order == TC_MOVE;
#ifdef RTS_MODULE_STARCRAFT
        if (cmd->order == TC_ORDER) units[i]->move_only = true;
#endif
        units[i]->attack.target = P_CanTarget(units[i], target) ? target : NULL;
        units[i]->harvest.target = -1;
        units[i]->harvest.base = NULL;
        units[i]->harvest.phase = 0;
        units[i]->harvest.timer_ms = 0;
    }
    P_MoveUnitsAt(&level, units, count, goal);
}

uint32_t G_HashValue(uint32_t hash, uint32_t value) {
#ifdef RTS_ROLLBACK
    /* four zero bytes multiply the accumulator by the fourth power of the FNV prime */
    if (!value) {
        return hash * (UINT32_C(16777619) * UINT32_C(16777619) * UINT32_C(16777619) * UINT32_C(16777619));
    }
#endif
    for (int i = 0; i < 4; ++i) { hash = (hash ^ (value & 255)) * UINT32_C(16777619); value >>= 8; }
    return hash;
}
#define hash_value G_HashValue

const char *const g_consistency_names[CONSISTENCY_COUNT] = {
    "globals", "resources", "upgrades", "thinkers", "game"
};

/* Doom samples mo->x or rndindex. Hash every mobj and the RTS economy, one
 * subsystem at a time so a mismatch can say where it started; local
 * selection, the displayed fog bit, render caches and pointers are excluded. */
void G_ConsistencyVector(uint32_t out[CONSISTENCY_COUNT]) {
    uint32_t hash;
#define BEGIN() hash = UINT32_C(2166136261)
#define HASH(v) hash = hash_value(hash, (uint32_t)(v))
    BEGIN();
    HASH(leveltime); HASH(paused); HASH(game_speed); HASH(level.random_index); HASH(level.next_mobj_id); HASH(level.next_move_order_id);
    out[CONSISTENCY_GLOBALS] = hash;
    BEGIN();
    for (int p = 0; p < RTS_MODEL_MAX_PLAYERS; ++p) {
        for (int r = 0; r < RTS_MAX_RESOURCES; ++r) HASH(level.player_resources[p][r]);
        if (level.income_scale[p]) { HASH(p); HASH(level.income_scale[p]); }
    }
    for (int i = 0; i < level.resource_vent_count; ++i) {
        HASH(level.resource_vents[i].amount); HASH(level.resource_vents[i].active);
        if (level.resource_vents[i].fixed_site) HASH(level.resource_vents[i].source_id);
    }
    out[CONSISTENCY_RESOURCES] = hash;
    BEGIN();
    for (int type = 0; type < RTS_MAX_UPGRADE_TYPES; ++type)
        for (int owner = 0; owner < 8; ++owner) {
            HASH(level.upgrades[type][owner].weapon);
            HASH(level.upgrades[type][owner].armor);
        }
    out[CONSISTENCY_UPGRADES] = hash;
    BEGIN();
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *u = (mobj_t *)th;
        HASH(u->id); HASH(u->type_id); HASH(u->owner); HASH(u->team);
        int allegiance = u->allegiance;
#ifdef RTS_LOCAL_ALLEGIANCE
        /* A local player's friendly/enemy tint changes with consoleplayer.
         * Hash the view from seat zero while preserving neutral and allied
         * states and the authoritative owner and team on every peer. */
        if (netgame && (allegiance == ALLEGIANCE_PLAYER || allegiance == ALLEGIANCE_ENEMY))
            allegiance = u->owner == 0 ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
#endif
        HASH(allegiance);
        HASH(u->core.position.x); HASH(u->core.position.y); HASH(u->core.position.z);
        HASH(u->core.momentum.x); HASH(u->core.momentum.y); HASH(u->core.momentum.z);
        HASH(u->missile.clock); HASH(u->missile.age); HASH(u->missile.duration);
        HASH(u->missile.damage);
        HASH(u->missile.wait);
        HASH(u->missile.phase);
        HASH(u->core.angle); HASH(u->core.state_id); HASH(u->core.state_frame);
        HASH(u->core.tics);
        HASH(u->hp); HASH(u->traits & ~MF_SELECTED); HASH(u->remove);
        HASH(u->move_only); HASH(u->waypoints.count); HASH(u->waypoints.current);
        HASH(u->waypoints.mode); HASH(u->waypoints.backwards);
        for (int i = 0; i < u->waypoints.count; ++i) {
            HASH(u->waypoints.points[i].x); HASH(u->waypoints.points[i].y);
        }
        HASH(u->transport.carrier); HASH(u->transport.boarded);
        HASH(u->transport.unloading); HASH(u->transport.unload_one);
#ifdef MOBJ_GAME_CHECKSUM
        MOBJ_GAME_CHECKSUM(HASH, u);
#endif
        HASH(u->target ? u->target->id : 0);
        HASH(u->attack.target ? u->attack.target->id : 0); HASH(u->attack.cooldown_left_ms);
        HASH(u->attack.shots);
        /* Only a turret moves its aim; leaving it out elsewhere keeps the
         * other games' vectors as they were. */
        if (u->info && u->info->turret.sprite_name) HASH(u->attack.aim);
        HASH(u->harvest.target); HASH(u->harvest.phase); HASH(u->harvest.timer_ms); HASH(u->harvest.cargo);
        HASH(u->harvest.resource_type); HASH(u->harvest.base ? u->harvest.base->id : 0);
        HASH(u->harvest.return_position.x); HASH(u->harvest.return_position.y);
        HASH(u->speed); HASH(u->radius);
        HASH(u->movement.goal.x); HASH(u->movement.goal.y); HASH(u->movement.order_id); HASH(u->movement.order_arrived);
        if (u->production) {
            HASH(u->production->actor_id); HASH(u->production->queue_count);
            HASH(u->production->time_left_ms); HASH(u->production->release_active);
            HASH(u->production->release_ready);
            HASH(u->production->placed);
            HASH(u->production->cell.x); HASH(u->production->cell.y);
            HASH(u->production->product_class);HASH(u->production->product_type);
            for(int i=1;i<u->production->queue_count;i++) {
                productionitem_t item=P_ProductionItem(u->production,i);
                HASH(item.actor_id);HASH(item.product_class);HASH(item.product_type);HASH(item.time_ms);
            }
        }
    }
    out[CONSISTENCY_THINKERS] = hash;
    /* The map's ruleset patch changes what the tables say, so it is hashed too. */
    out[CONSISTENCY_GAME] = R_PatchHash(G_ConsistencyExtra(UINT32_C(2166136261)));
#undef BEGIN
#undef HASH
}

uint32_t G_Consistency(void) {
    uint32_t parts[CONSISTENCY_COUNT], hash = UINT32_C(2166136261);
    G_ConsistencyVector(parts);
    for (int i = 0; i < CONSISTENCY_COUNT; ++i) hash = hash_value(hash, parts[i]);
    return hash;
}

bool G_NetSignature(const char *map_path, uint32_t *signature) {
    FILE *file = fopen(map_path, "rb");
    if (!file) return false;
    uint32_t hash = G_Consistency();
    int byte;
    while ((byte = fgetc(file)) != EOF) hash = hash_value(hash, (unsigned)byte);
    bool ok = !ferror(file);
    fclose(file);
    for (const char *s = g_game_id; *s; ++s) hash = hash_value(hash, (unsigned char)*s);
    if (gameinfo) {
        for (int i = 0; i < gameinfo->state_count; ++i) {
            const state_t *state = &gameinfo->states[i];
            hash = hash_value(hash, state->sprite); hash = hash_value(hash, state->frame);
            hash = hash_value(hash, state->nextstate); hash = hash_value(hash, state->group);
            for (int frame = 0; frame < P_StateFrames(state); ++frame)
                hash = hash_value(hash, P_StateTics(state, frame));
        }
    }
    *signature = hash;
    return ok;
}
