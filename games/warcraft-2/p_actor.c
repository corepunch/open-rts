#include "w2_local.h"

/* The spatial index borrows the current thinker order for one pass. */
static const thinkerindex_t nearby = {
    .begin = W2_BeginScan, .add = W2_Track, .relink = W2_Relink, .end = W2_EndScan
};

void G_ClockEnd(int64_t before, int64_t clock) {
    W2_TickOrders();
    W2_UpdateBases();
    if (clock != before && (clock & 3) == 0) P_UpdateSight();
}

static void init_actor(mobj_t *unit) {
    if (unit->type_id < NUMMOBJTYPES) unit->w2.mana = mobjinfo[unit->type_id].w2.mana.initial;
}

static bool begin_actor(mobj_t *unit) {
    W2_UpgradeUnit(unit);
    W2_TickSpells(unit);
    W2_TickGroundAttack(unit);
    return false;
}

static bool work_ticker(mobj_t *unit) {
    return W2_TickRepair(unit) || W2_TickHarvest(unit) || W2_TickBuild(unit);
}

static bool can_use_vent(const resourcevent_t *vent, const mobj_t *unit, const mobj_t *source) {
    if (!unit || vent->resource_type < 0 || vent->resource_type >= 3 ||
        !mobjinfo[unit->type_id].w2.gather[vent->resource_type].capacity) return false;
    if (!vent->source_id) return true;
    if (source && source->type_id == MT_GOLD_MINE) return true;
    if (source && (source->type_id == MT_OIL_PATCH || W2_UnderConstruction(source))) return false;
    return source && (source->allegiance == ALLEGIANCE_NEUTRAL || P_IsAlly(source, unit));
}

static void frame_pose(mobjcore_t *core, const state_t *state) {
    if (state->steps) core->frame = state->steps[core->state_frame].row;
}

static int frame_wait(const mobj_t *unit, const state_t *state, int frame) {
    if (state->steps) return W2_StepWait(unit, &state->steps[frame]);
    int tics = P_StateTics(state, frame);
    if (tics > 0 && unit->w2.buffs[W2_BUFF_SLOW]) tics *= 2;
    if (tics > 1 && unit->w2.buffs[W2_BUFF_HASTE]) tics /= 2;
    return tics;
}

static int loop_frame(const state_t *state) {
    return state->repeat;
}

static void frame_wrap(mobj_t *unit, const state_t *state) {
    if (state->steps && (state->steps[0].flags & W2_STEP_KEEP))
        unit->core.frame = state->steps[state->count - 1].row;
}

/* Movement opcodes execute once on entry. Waiting keeps the pose without
 * advancing the crowd planner's stuck counter. */
static fixed_t walk_step(const mobj_t *unit, bool entered, fixed_t step) {
    if (!states[mobjinfo[unit->type_id].seestate].steps) return step;
    const state_t *pose = &states[unit->core.state_id];
    if (!entered || pose->group != W2_GROUP_WALK || !pose->steps) return 0;
    return pose->steps[unit->core.state_frame].pixels * (FIXED_ONE / TILE_W);
}

static fixed_t diagonal_step(const mobj_t *unit, fixed_t *step) {
    /* Keep the exact axial displacement of programmed walks. */
    bool programmed = states[mobjinfo[unit->type_id].seestate].steps != NULL;
    fixed_t axis = programmed ? *step : 0;
    if (programmed || P_MobjMoveClass(unit) == 1) *step = fixed_hypot32(*step, *step);
    return axis;
}

static bool can_damage(const mobj_t *unit, const mobj_t *victim, const weapondef_t *weapon) {
    (void)weapon;
    const mobjinfo_t *target = &mobjinfo[victim->type_id];
    return (mobjinfo[unit->type_id].w2.target_mask & (1 << target->w2.domain)) &&
           !(target->w2.attributes & W2_INDESTRUCTIBLE);
}

/* only the issuing player's sight is authoritative, also on a remote peer */
bool W2_CanForceAttack(const mobj_t *unit, const mobj_t *target) {
    if (!unit || !(unit->traits & MF_ATTACK) || W2_UnderConstruction(unit)) {
        return false;
    }
    return target && unit != target && !target->remove && target->hp > 0 && (target->traits & MF_SELECTABLE) && !(target->traits & (MF_NOBLOCKMAP | MF_MISSILE)) && P_IsAlly(unit, target) && P_VisibleTo(unit, target) && P_CanDamage(unit, target);
}

bool W2_AttackGoal(const mobj_t *unit, const mobj_t *target)     {
    return unit->w2.march == W2_FORCE_ATTACK ? W2_CanForceAttack(unit, target) : P_CanTarget(unit, target);
}

static bool within_range(const mobj_t *unit, const mobj_t *target, fixed_t range) {
    return W2_InAttackRange(unit, target, fixed_floor_int(range));
}

static bool can_look(const mobj_t *unit) {
    return !unit->w2.cast.spell && !unit->w2.repair.target;
}

static bool can_engage(const mobj_t *unit) {
    return can_look(unit) && !unit->transport.carrier && !unit->w2.ground.active;
}

static bool keep_distant_goal(const mobj_t *unit) {
    return !unit->w2.stand_ground;
}

static bool can_pursue(const mobj_t *unit, const mobj_t *enemy) {
    return !unit->w2.stand_ground && !unit->w2.cast.spell && !unit->transport.carrier &&
           !unit->w2.ground.active && (unit->w2.march == W2_FORCE_ATTACK || W2_Hostile(unit, enemy));
}

static void retaliate(mobj_t *unit, mobj_t *source) {
    if ((unit->move_only && unit->w2.march != W2_ADVANCE && P_HasMoveOrder(unit)) ||
        unit->harvest.phase != HARVEST_PHASE_NONE || unit->w2.repair.target ||
        unit->w2.build_phase || unit->w2.cast.spell || unit->w2.ground.active ||
        !P_CanTarget(unit, source)) return;
    mobj_t *enemy = unit->attack.target;
    if ((unit->traits & MF_ATTACK) && (!enemy || enemy->remove || enemy->hp <= 0 ||
        (unit->w2.march != W2_FORCE_ATTACK && !W2_Hostile(unit, enemy))))
        unit->attack.target = source;
}

static bool absorb_damage(mobj_t *unit, mobj_t *source) {
    W2_AlertDefenders(unit, source);
    return unit->w2.buffs[W2_BUFF_ARMOR] ||
           (mobjinfo[unit->type_id].w2.attributes & W2_INDESTRUCTIBLE);
}

void G_InitActorRules(gameinfo_t *game) {
    game->thinker_index = &nearby;
    game->init_actor = init_actor;
    game->begin_actor = begin_actor;
    game->finish_actor = W2_WorkerPose;
    game->work_ticker = work_ticker;
    game->can_use_vent = can_use_vent;
    game->frame_pose = frame_pose;
    game->frame_wait = frame_wait;
    game->loop_frame = loop_frame;
    game->frame_wrap = frame_wrap;
    game->walk_step = walk_step;
    game->diagonal_step = diagonal_step;
    game->can_damage = can_damage;
    game->hostile = W2_Hostile;
    game->can_look = can_look;
    game->can_engage = can_engage;
    game->can_pursue = can_pursue;
    game->keep_distant_goal = keep_distant_goal;
    game->attack_range = W2_AttackRange;
    game->within_range = within_range;
    game->attack_goal = W2_AttackGoal;
    game->attack_angle = W2_AttackAngle;
    game->acquire_target = W2_AcquireTarget;
    game->retaliate = retaliate;
    game->absorb_damage = absorb_damage;
}
