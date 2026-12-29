#include "engine.h"
#include "starcraft.h"
#include "info.h"

static void frame_pose(mobjcore_t *core, const state_t *state) {
    core->render_flags = state->flip ? RTS_FRAME_FLIP_X : 0;
    if (state->dir1) core->angle = direction_to_angle((32 - (state->dir1 - 1)) % 32, 32, ANG90, false);
}

static bool accepts_cargo(const mobj_t *base, const mobj_t *worker) {
    return base->owner == worker->owner && G_ModelUnitReady(base);
}

static bool hostile(const mobj_t *attacker, const mobj_t *victim) {
    if (attacker->sc.queue.active == TC_ATTACK && attacker->sc.queue.forced &&
        attacker->sc.queue.target == victim->id && attacker->sc.queue.target_owner == victim->owner)
        return true;
    return !P_IsAlly(attacker, victim);
}

static bool within_range(const mobj_t *attacker, const mobj_t *target, fixed_t range) {
    /* A tile gap can stop a suicide unit outside its own splash radius. */
    int close = sc_suicide_range(attacker);
    if (close <= 0) return P_WeaponInRange(attacker, target, range);
    const weapondef_t *weapon = P_MobjWeapon(attacker, target);
    int distance = sc_unit_distance(attacker, target);
    return distance <= close && (!weapon || distance >= weapon->min_range / (FIXED_ONE / 32));
}

static bool can_retaliate(const mobj_t *unit) {
    return unit->sc.order.kind != SC_ORDER_REPAIR && unit->sc.order.kind != SC_ORDER_FOLLOW &&
           !(unit->move_only && P_HasMoveOrder(unit));
}

static bool can_engage(const mobj_t *unit) {
    const production_t *site = unit->production;
    if (site && site->placed && site->product_class == RTS_PRODUCT_BUILDING &&
        site->actor_id == unit->type_id && site->product_type == unit->type_id) return false;
    return can_retaliate(unit);
}

static bool can_pursue(const mobj_t *unit, const mobj_t *target) {
    return !(unit->sc.flags & SC_HOLD) && can_retaliate(unit) && P_CanTarget(unit, target);
}

static bool can_acquire(const mobj_t *unit) {
    /* Cloaked Ghosts only seek on Hold. */
    return (unit->type_id != MT_GHOST && unit->type_id != MT_SARAH_KERRIGAN) ||
           !(unit->traits & MF_CLOAKED) || (unit->sc.flags & SC_HOLD);
}

static bool can_auto_target(const mobj_t *unit, const mobj_t *target) {
    /* A forced friendly target is only valid for the explicit order. */
    return !(unit->sc.queue.forced && unit->sc.queue.active == TC_ATTACK &&
             unit->sc.queue.target == target->id && P_IsAlly(unit, target));
}

void G_InitActorRules(gameinfo_t *game) {
    game->frame_pose = frame_pose;
    game->accepts_cargo = accepts_cargo;
    game->hostile = hostile;
    game->within_range = within_range;
    game->can_retaliate = can_retaliate;
    game->can_engage = can_engage;
    game->can_pursue = can_pursue;
    game->can_acquire = can_acquire;
    game->can_auto_target = can_auto_target;
    game->travel_on_displacement = true; /* repair inside the placement margin */
}
