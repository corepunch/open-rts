#include "engine.h"

/* Called by the ordinary mobj thinker: routes survive a local combat stop. */
void P_TickWaypoints(mobj_t *actor) {
    waypoints_t *path = &actor->waypoints;
    if (!path->count || !(actor->traits & MF_MOBILE)) return;
    if (gameinfo && actor->core.state_id > 0 && actor->core.state_id < gameinfo->state_count &&
        gameinfo->states[actor->core.state_id].group == 3) return;
    mobj_t *target = actor->attack.target;
#ifdef RTS_MODULE_STARCRAFT
    /* Pursue a patrol encounter, but never lure ground patrols after air. */
    if (P_CanTarget(actor, target) && P_VisibleTo(actor, target) &&
        (P_InAttackRange(actor, target) || path->mode == WP_ONCE ||
         (actor->traits & MF_FLY) || !(target->traits & MF_FLY))) return;
    if (target) {
        P_ClearMove(actor);
        actor->movement.order_arrived = false;
    }
#elif defined(RTS_MODULE_WARCRAFT_2)
    if (P_CanTarget(actor, target) && P_VisibleTo(actor, target)) {
        return;
    }
    if (target) {
        P_ClearMove(actor);
        actor->movement.order_arrived = false;
    }
#else
    if (P_CanTarget(actor, target)) {
        const weapondef_t *weapon = P_MobjWeapon(actor, target);
        fixed_t            range  = weapon ? weapon->range : 0;
        // keep a patrol's lock under the same range rule as its weapon
        if (gameinfo && gameinfo->within_range ? P_InAttackRange(actor, target) : fixed2_distance_squared64(fixed3_xy(actor->core.position), fixed3_xy(target->core.position)) <= fixed_sq64(range)) {
            return;
        }
    }
#endif
    actor->attack.target = NULL;
    if (actor->movement.order_arrived) {
        if (path->mode == WP_BACKTRACK && path->count > 1) {
            if (path->current == path->count - 1) path->backwards = true;
            else if (!path->current) path->backwards = false;
            path->current += path->backwards ? -1 : 1;
        } else if (path->current + 1 < path->count) {
            ++path->current;
        } else if (path->mode == WP_LOOP) {
            path->current = 0;
        } else {
            *path = (waypoints_t){0};
            return;
        }
        actor->movement.order_arrived = false;
        P_ClearMove(actor);
        actor->movement.order_id = 0;
    }
    if (!P_HasMoveOrder(actor))
        P_MoveUnitTo(&level, actor, fixed2_cell_center(path->points[path->current]));
}
