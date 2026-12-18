#include "w2_local.h"

#include <stdlib.h>
#include <string.h>

/* the current task stays in the actor. Only units with additional work,
 * a rally point or automatic actions need an entry in this list. */
enum { PENDING = W2_ORDER_LIMIT - 1 };
typedef struct {
    uint32_t type;
    uint32_t target;
    int32_t  product;
    fixed2_t point;
} order_task_t;

typedef struct {
    uint32_t     actor;
    uint32_t     owner;
    uint32_t     automatic;
    uint32_t     exploring;
    uint32_t     count;
    order_task_t rally;
} order_state_t;

typedef struct plan_s {
    struct plan_s *next;
    order_task_t  *tasks;
    order_state_t  state;
} plan_t;

_Static_assert(sizeof(order_task_t) == 20 && sizeof(order_state_t) == 40, "order saves use fixed 32-bit words");
static plan_t *plans;

static plan_t *lookup(const mobj_t *unit, bool create) {
    plan_t **at = &plans;
    while (*at && (*at)->state.actor < unit->id) {
        at = &(*at)->next;
    }
    if (*at && (*at)->state.actor == unit->id) {
        if ((*at)->state.owner == unit->owner) {
            return *at;
        }
        if (!create) {
            return NULL;
        }
        (*at)->state = (order_state_t){.actor = unit->id, .owner = unit->owner};
    } else if (create) {
        plan_t *entry = calloc(1, sizeof(*entry));
        if (!entry) {
            return NULL;
        }
        entry->state.actor = unit->id;
        entry->state.owner = unit->owner;
        entry->next        = *at;
        *at                = entry;
    } else {
        return NULL;
    }
    return *at;
}

static void    drop(plan_t **at) {
    plan_t *old = *at;
    *at = old->next;
    free(old->tasks);
    free(old);
}

void           W2_ClearOrders(void) {
    while (plans) {
        drop(&plans);
    }
}

bool           W2_AutoEnabled(const mobj_t *unit, int spell) {
    const plan_t *plan = unit && (unsigned)spell < W2_SPELL_COUNT ? lookup(unit, false) : NULL;
    return plan && (plan->state.automatic & (1u << spell));
}

bool           w2_scout(const mobj_t *unit) {
    return unit->type_id == MT_ZEPPELIN || unit->type_id == MT_FLYING_MACHINE || unit->type_id == MT_EYE_OF_KILROGG;
}

static bool    finished(const mobj_t *unit) {
    if (P_HasMoveOrder(unit) || unit->attack.target || unit->harvest.phase || unit->w2.repair.target || unit->w2.build_phase || unit->w2.cast.spell || unit->w2.ground.active) {
        return false;
    }
    return !unit->waypoints.count && !unit->w2.march && !unit->transport.carrier && !unit->transport.unloading;
}

bool           w2_idle(const mobj_t *unit) {
    const plan_t *p = lookup(unit, false);
    return (!p || (!p->state.exploring && !p->state.count)) && finished(unit);
}

/* save exactly the words that define the simulation, in ascending actor
 * order. A pre-queue save loads with an empty list. */
size_t         W2_OrdersSize(void) {
    size_t size = 0;
    for (const plan_t *p = plans; p; p = p->next) {
        size += sizeof(order_state_t) + p->state.count * sizeof(order_task_t);
    }
    return size;
}

void           W2_SaveOrders(void *out) {
    uint8_t *dst = out;
    for (const plan_t *p = plans; p; p = p->next) {
        memcpy(dst, &p->state, sizeof(order_state_t));
        dst += sizeof(order_state_t);
        if (p->state.count) {
            memcpy(dst, p->tasks, p->state.count * sizeof(order_task_t));
            dst += p->state.count * sizeof(order_task_t);
        }
    }
}

static uint32_t hash_words(uint32_t hash, const void *data, size_t bytes) {
    const uint8_t *ptr = data;
    for (size_t i = 0; i < bytes; i += sizeof(uint32_t)) {
        uint32_t word;
        memcpy(&word, ptr + i, sizeof(word));
        hash = G_HashValue(hash, word);
    }
    return hash;
}

uint32_t        w2_order_hash(uint32_t hash) {
    for (const plan_t *p = plans; p; p = p->next) {
        hash = hash_words(hash, &p->state, sizeof(order_state_t));
        hash = hash_words(hash, p->tasks, p->state.count * sizeof(order_task_t));
    }
    return hash;
}

static bool     queueable(unsigned order) {
    switch (order) {
    case TC_MOVE:  case TC_ORDER:  case TC_HARVEST:      case TC_RETURN_GOODS:
    case TC_BOARD: case TC_UNLOAD: case TC_ATTACK:       case TC_ATTACK_GROUND:
    case TC_PATH:  case TC_REPAIR: case TC_CONSTRUCT:    case TC_SPELL:
    case TC_EXPLORE:
        return true;
    default:
        return false;
    }
}

static bool     valid(order_task_t task) {
    return queueable(task.type) && L_Contains(&level, fixed_floor_int(task.point.x), fixed_floor_int(task.point.y)) && (task.type != TC_CONSTRUCT || (task.product > 0 && task.product <= W2_TYPE_COUNT)) && (task.type != TC_SPELL || (task.product > 0 && task.product < W2_SPELL_COUNT));
}

bool            W2_LoadOrders(const void *data, size_t size) {
    return w2_restore_session(data, size, NULL, 0);
}

bool            w2_restore_session(const void *data, size_t size, const void *extra, size_t extra_size) {
    const uint8_t *src   = data;
    plan_t        *head  = NULL;
    plan_t       **tail  = &head;
    uint32_t       last  = 0;
    unsigned       count = 0;
    while (size) {
        order_state_t state;
        if (!src || size < sizeof(state) || ++count > 8 * W2_MAX_TOTAL) {
            goto fail;
        }
        memcpy(&state, src, sizeof(state));
        src  += sizeof(state);
        size -= sizeof(state);
        if (state.actor <= last || state.owner >= 8 || state.exploring > 1 || state.automatic >> W2_SPELL_COUNT || state.count > PENDING || state.count * sizeof(order_task_t) > size) {
            goto fail;
        }
        if (state.rally.type && (!valid(state.rally) || (state.rally.type != TC_ORDER && state.rally.type != TC_MOVE && state.rally.type != TC_ATTACK && state.rally.type != TC_HARVEST))) {
            goto fail;
        }
        plan_t *p = calloc(1, sizeof(*p));
        if (!p) {
            goto fail;
        }
        *tail    = p;
        tail     = &p->next;
        p->state = state;
        last     = state.actor;
        if (state.count) {
            size_t bytes = state.count * sizeof(order_task_t);
            p->tasks = malloc(bytes);
            if (!p->tasks) {
                goto fail;
            }
            memcpy(p->tasks, src, bytes);
            for (unsigned i = 0; i < state.count; ++i) {
                if (!valid(p->tasks[i])) {
                    goto fail;
                }
            }
            src  += bytes;
            size -= bytes;
        }
    }
    /* validate and allocate every pending task before replacing the map */
    if (extra && !w2_load_extra(extra, extra_size, false)) {
        goto fail;
    }
    W2_ClearOrders();
    plans = head;
    return true;
fail:
    while (head) {
        drop(&head);
    }
    return false;
}

/* the display's fog bit is local. Choose a destination from the acting
 * player's exploration mask using the same four samples as Stratagus. */
static void     explore(mobj_t *unit) {
    if (level.width < 2 || level.height < 2) {
        return;
    }
    ivec2_t cell;
    for (int attempt = 0; attempt < 4; ++attempt) {
        cell.x = 1 + W2_SyncRand() % (level.width - 1);
        cell.y = 1 + W2_SyncRand() % (level.height - 1);
        if (!W2_Explored(unit->owner, cell.x, cell.y)) {
            break;
        }
    }
    P_MoveUnitTo(&level, unit, fixed2_cell_center(cell));
}

static void     issue(mobj_t *unit, order_task_t task) {
    if (task.type == TC_EXPLORE) {
        if (w2_scout(unit)) {
            plan_t *p = lookup(unit, true);
            if (p) {
                ticcmd_t stop = {.order = TC_STOP, .internal = true, .count = 1, .units = {unit->id}};
                G_RunTiccmd(unit->owner, &stop);
                p->state.exploring = 1;
                explore(unit);
            }
        }
        return;
    }
    ticcmd_t cmd = {.order = task.type, .position = fixed3_from_fixed2(task.point, 0), .target = task.target, .product = task.product, .internal = true, .count = 1, .units = {unit->id}};
    if (task.type == TC_PATH) {
        cmd.path = (waypoints_t){.mode = WP_BACKTRACK, .count = 1, .points = {fixed2_cell(task.point)}};
    }
    G_RunTiccmd(unit->owner, &cmd);
}

void            w2_apply_rally(mobj_t *unit, const mobj_t *producer) {
    plan_t *p = producer ? lookup(producer, false) : NULL;
    if (p && p->state.rally.type && unit->owner == producer->owner && (unit->traits & MF_MOBILE)) {
        if (p->state.rally.target && !P_MobjById(p->state.rally.target)) {
            p->state.rally = (order_task_t){0};
            return;
        }
        issue(unit, p->state.rally);
    }
}

bool            w2_producer(const mobj_t *unit) {
    switch (unit->type_id) {
    case MT_HUMAN_BARRACKS: case MT_ORC_BARRACKS:
    case MT_HUMAN_SHIPYARD: case MT_ORC_SHIPYARD:
    case MT_INVENTOR:       case MT_ALCHEMIST:
    case MT_MAGE_TOWER:     case MT_TEMPLE_OF_THE_DAMNED:
    case MT_GRYPHON_AVIARY: case MT_DRAGON_ROOST:
        return true;
    default:
        return (mobjinfo[unit->type_id].w2.flags & W2_HALL) != 0;
    }
}

/* the network FIFO has already fixed the issuer, actors and position.
 * Split only Shift orders: members of a group finish work independently. */
bool            W2_HandleOrder(int player, const ticcmd_t *cmd) {
    if (W2_Legacy() || cmd->internal || !cmd->count || (unsigned)player >= 8) {
        return false;
    }
    unsigned order       = cmd->order;
    bool     auto_action = order == TC_AUTO;
    bool     clear       = order == TC_STOP || order == TC_STAND_GROUND;
    bool     rally       = order == TC_SET_RALLY;
    if (!clear && !auto_action && !rally && !queueable(order)) {
        return false;
    }
    if ((order == TC_CONSTRUCT && !cmd->product) || (order == TC_PATH && (cmd->path.mode != WP_BACKTRACK || cmd->path.count != 1))) {
        return false;
    }
    order_task_t task = {.type = rally ? TC_ORDER : order, .target = cmd->target, .product = cmd->product, .point = order == TC_PATH ? fixed2_cell_center(cmd->path.points[0]) : fixed3_xy(cmd->position)};
    if (!auto_action && !clear && !valid(task)) {
        return true;
    }
    bool split = cmd->queued && !clear;
    for (unsigned i = 0; i < cmd->count; ++i) {
        mobj_t *unit = P_MobjById(cmd->units[i]);
        if (!unit || unit->owner != player || unit->transport.boarded || (!split && unit->w2.build_phase == W2_BUILD_WORKING)) {
            continue;
        }
        if (auto_action) {
            if ((unsigned)cmd->product < W2_SPELL_COUNT && cmd->target <= 1 && W2_AutoAvailable(unit, cmd->product)) {
                plan_t *p = lookup(unit, cmd->target != 0);
                if (p) {
                    uint32_t bit = 1u << cmd->product;
                    p->state.automatic = cmd->target ? p->state.automatic | bit : p->state.automatic & ~bit;
                }
            }
            continue;
        }
        if (w2_producer(unit) && (rally || order == TC_ORDER || order == TC_MOVE || order == TC_HARVEST || order == TC_ATTACK)) {
            plan_t *p = lookup(unit, true);
            if (p) {
                p->state.rally = cmd->target == unit->id ? (order_task_t){0} : task;
            }
            continue;
        }
        if (rally || (order == TC_EXPLORE && !w2_scout(unit))) {
            continue;
        }
        plan_t *p = lookup(unit, false);
        if (split && ((p && (p->state.count || p->state.exploring)) || !finished(unit))) {
            p = lookup(unit, true);
            if (p && p->state.count < PENDING) {
                order_task_t *more = realloc(p->tasks, (p->state.count + 1) * sizeof(order_task_t));
                if (more) {
                    p->tasks                   = more;
                    p->tasks[p->state.count++] = task;
                    continue;
                }
            }
            if (player == consoleplayer) {
                w2_production_notice(W2_QUEUE_FULL);
            }
            continue;
        }
        if (p) {
            p->state.count     = 0;
            p->state.exploring = 0;
            p->state.rally     = (order_task_t){0};
        }
        if (split || order == TC_EXPLORE) {
            issue(unit, task);
        }
    }
    return auto_action || rally || split || order == TC_EXPLORE;
}

void            W2_TickOrders(void) {
    if (W2_Legacy()) {
        return;
    }
    plan_t **at = &plans;
    while (*at) {
        plan_t *p    = *at;
        mobj_t *unit = P_MobjById(p->state.actor);
        if (!unit || unit->owner != p->state.owner) {
            drop(at);
            continue;
        }
        if (p->state.exploring && (!w2_scout(unit) || (p->state.count && !P_HasMoveOrder(unit)))) {
            p->state.exploring = 0;
        }
        if (p->state.exploring && !P_HasMoveOrder(unit)) {
            explore(unit);
        } else if (p->state.count && finished(unit)) {
            order_task_t task = p->tasks[0];
            --p->state.count;
            memmove(p->tasks, p->tasks + 1, p->state.count * sizeof(order_task_t));
            issue(unit, task);
        }
        if (!p->state.count && !p->state.rally.type && !p->state.exploring && !p->state.automatic) {
            drop(at);
        } else {
            at = &p->next;
        }
    }
}

int             w2_destinations(const mobj_t *unit, fixed2_t points[W2_ORDER_LIMIT]) {
    const plan_t *p     = lookup(unit, false);
    int           count = 0;
    if (p && p->state.rally.type) {
        points[count++] = p->state.rally.point;
    } else if (p && p->state.count) {
        if (P_HasMoveOrder(unit)) {
            points[count++] = unit->movement.goal;
        }
        for (unsigned i = 0; i < p->state.count; ++i) {
            const order_task_t *task = &p->tasks[i];
            if (task->type != TC_RETURN_GOODS && task->type != TC_EXPLORE) {
                points[count++] = task->point;
            }
        }
    } else {
        for (int i = 0; i < unit->waypoints.count; ++i) {
            points[count++] = fixed2_cell_center(unit->waypoints.points[i]);
        }
    }
    return count;
}
