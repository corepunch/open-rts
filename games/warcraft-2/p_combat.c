#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

/* CD 0x59afc returns the upper 15 bits after advancing the shared seed */
static uint32_t w2_rng = 0x9E3779B9u;

void            W2_SeedCombat(uint32_t seed) {
    w2_rng = seed;
}

uint32_t        W2_SyncRand(void) {
    w2_rng = w2_rng * UINT32_C(0x015a4e35) + 1;
    return (w2_rng >> 16) & 0x7fff;
}

static int      research_level(const mobj_t *unit, bool armor) {
    if (unit->owner >= 8) {
        return 0;
    }
    return armor ? level.upgrades[unit->type_id][unit->owner].armor : level.upgrades[unit->type_id][unit->owner].weapon;
}

static bool     bow(int type) {
    return type == MT_ARCHER || type == MT_RANGER || type == MT_AXETHROWER || type == MT_BERSERKER;
}

/* CD 0x21050, 0x21134 and 0x211f8. Marksmanship moves a ranger's entire
 * basic component past armor. Bloodlust doubles the two components before armor. */
int             W2_BasicDamage(const mobj_t *unit) {
    if (!unit || !unit->type_id || unit->type_id > W2_TYPE_COUNT || (W2_Legacy() && unit->type_id == MT_RANGER && W2_HasResearch(unit->owner, W2_UPGRADE_MARKSMANSHIP))) {
        return 0;
    }
    const w2_stats_t *s      = &mobjinfo[unit->type_id].w2;
    bool              siege  = unit->type_id == MT_BALLISTA || unit->type_id == MT_CATAPULT;
    int               bonus  = (s->flags & W2_SEA) ? 5 : siege ? 15 : bow(unit->type_id) ? 0 : 2;
    int               damage = s->basic_damage + (W2_Legacy() ? bonus * research_level(unit, false) : 0);
    return unit->w2.buffs[W2_BUFF_BLOODLUST] ? 2 * damage : damage;
}

int             W2_PiercingDamage(const mobj_t *unit) {
    if (!unit || !unit->type_id || unit->type_id > W2_TYPE_COUNT) {
        return 0;
    }
    const w2_stats_t *s      = &mobjinfo[unit->type_id].w2;
    int               damage = s->piercing_damage;
    if (!W2_Legacy()) {
        bool ranged = bow(unit->type_id) || unit->type_id == MT_ALLERIA || unit->type_id == MT_ZULJIN;
        bool siege  = unit->type_id == MT_BALLISTA || unit->type_id == MT_CATAPULT;
        int  bonus  = (s->flags & W2_SEA) ? 5 : siege ? 15 : ranged ? 1 : 2;
        damage += bonus * research_level(unit, false);
        if (unit->type_id == MT_RANGER && W2_HasResearch(unit->owner, W2_UPGRADE_MARKSMANSHIP)) {
            damage += 3;
        }
    } else if (bow(unit->type_id)) {
        damage += research_level(unit, false);
        if (unit->type_id == MT_RANGER && W2_HasResearch(unit->owner, W2_UPGRADE_MARKSMANSHIP)) {
            damage += s->basic_damage;
        }
    }
    return unit->w2.buffs[W2_BUFF_BLOODLUST] ? 2 * damage : damage;
}

int             W2_Armor(const mobj_t *unit) {
    if (!unit || !unit->type_id || unit->type_id > W2_TYPE_COUNT) {
        return 0;
    }
    const w2_stats_t *s = &mobjinfo[unit->type_id].w2;
    return s->armor + ((s->flags & W2_SEA) ? 5 : 2) * research_level(unit, true);
}

/* CD 0x21260 draws from [ceil(total/2), 2*ceil(total/2)] inclusive */
int             w2_hit_damage(int basic, int piercing, int armor, uint32_t roll) {
    if (!W2_Legacy()) {
        /* Stratagus CalculateDamageStats always keeps one point before
         * piercing, then subtracts a synchronized roll from the total. */
        int total = (basic > armor ? basic - armor : 1) + piercing;
        if (roll == W2_ROLL_HIT) {
            roll = W2_SyncRand();
        }
        return total - (int)(roll % (uint32_t)((total + 2) / 2));
    }
    int half = ((basic > armor ? basic - armor : 0) + piercing + 1) / 2;
    if (half <= 0) {
        return 0;
    }
    if (roll == W2_ROLL_HIT) {
        roll = W2_SyncRand();
    }
    int damage = half + (int)(roll % (uint32_t)(half + 1));
    return damage > 255 ? 255 : damage;
}

int             W2_AttackDamage(const mobj_t *attacker, const mobj_t *target, uint32_t roll) {
    return w2_hit_damage(W2_BasicDamage(attacker), W2_PiercingDamage(attacker), W2_Armor(target), roll);
}

/* 0x2a920 compares the smaller tile offset to half the larger one,
 * rounded down. 0x2a9b0 aims a tile into buildings. 0x2aa08 presents
 * the appropriate side of a surface ship without turning its shot. */
angle_t         W2_AttackAngle(const mobj_t *unit, const mobj_t *target, bool hull) {
    irect_t source = P_MobjCells(unit);
    ivec2_t point  = fixed2_cell(fixed3_xy(unit->w2.ground.position));
    if (target) {
        irect_t cells  = P_MobjCells(target);
        int     offset = (mobjinfo[target->type_id].w2.flags & W2_STRUCTURE) && !(mobjinfo[unit->type_id].w2.flags & W2_STRUCTURE);
        point = (ivec2_t){cells.x + offset, cells.y + offset};
    }
    int dx     = point.x - source.x;
    int dy     = point.y - source.y;
    int x      = abs(dx);
    int y      = abs(dy);
    int facing = dx < 0 ? 6 : 2;
    if (x < y && (!x || x < y / 2)) {
        facing = dy < 0 ? 0 : 4;
    } else if (y && y >= x / 2) {
        facing += (dx < 0) == (dy < 0) ? 1 : -1;
    }
    if (hull && (mobjinfo[unit->type_id].w2.attributes & W2_SIDE_ATTACK)) {
        /* one bit per previous direction in each row of 0x834d9 */
        static const uint8_t clockwise[] = {0x1e, 0x3c, 0x3c, 0xf0, 0xe0, 0xc3, 0xc3, 0x0f};
        int previous = angle_to_direction(unit->core.angle, 8, ANG90, true);
        facing = (facing + ((clockwise[facing] & (1 << previous)) ? 2 : 6)) & 7;
    }
    return direction_to_angle(facing, 8, ANG90, true);
}

/* UDTA 0x98920 uses one occupied cell for mobile combat targets.
 * The two-cell clearance used by ships for navigation is independent. */
irect_t         w2_target_area(const mobj_t *unit) {
    irect_t area = P_MobjCells(unit);
    if (mobjinfo[unit->type_id].w2.flags & W2_MOBILE) {
        area.w = 1;
        area.h = 1;
    }
    return area;
}

/* 0x1f990 measures the distance from an attacker's anchor, bounding
 * each coordinate separately against the target building. */
int             w2_target_distance(irect_t from, irect_t to) {
    int dx = from.x - to.x;
    int dy = from.y - to.y;
    dx = dx <= 0 ? -dx : dx >= (to.w & ~1) ? dx - to.w + 1 : abs(dx - to.w / 2);
    dy = dy <= 0 ? -dy : dy >= (to.h & ~1) ? dy - to.h + 1 : abs(dy - to.h / 2);
    return dx > dy ? dx : dy;
}

/* 0x18a50 includes the far row and column of a tower in the search.
 * 0x189dc admits any building overlapping that rectangle. */
static bool     in_box(irect_t from, irect_t to, int range) {
    return to.x + to.w > from.x - range && to.y + to.h > from.y - range && to.x < from.x + from.w + range && to.y < from.y + from.h + range;
}

bool            W2_InAttackRange(const mobj_t *unit, const mobj_t *target, int reach) {
    irect_t from    = w2_target_area(unit);
    irect_t to      = w2_target_area(target);
    int     minimum = mobjinfo[unit->type_id].w2.min_attack_range;
    if (minimum && !W2_Legacy() && W2_Distance(unit, target) < minimum) {
        return false;
    }
    if (mobjinfo[unit->type_id].w2.flags & W2_STRUCTURE) {
        return in_box(from, to, reach);
    }
    return w2_target_distance(from, to) <= reach;
}

/* a siege engine must reach a legal firing cell even if a melee unit
 * has already closed the distance. Expand the target's footprint by
 * the dead zone and reuse the normal walkable perimeter search. */
fixed2_t        W2_AttackApproach(mobj_t *unit, const mobj_t *target, fixed2_t goal) {
    int minimum = mobjinfo[unit->type_id].w2.min_attack_range;
    if (!minimum || W2_Legacy()) {
        return goal;
    }
    ivec2_t cell = fixed2_cell(goal);
    irect_t box  = target ? P_MobjCells(target) : (irect_t){cell.x, cell.y, 1, 1};
    if (!in_box(P_MobjCells(unit), box, minimum - 1)) {
        return goal;
    }
    int      gap    = minimum - 1;
    fixed2_t result = fixed3_xy(unit->core.position);
    ivec2_t  corner = {box.x - gap, box.y - gap};
    isize2_t area   = {box.w + gap * 2, box.h + gap * 2};
    P_ApproachFootprint(unit, corner, area, &result);
    return result;
}

/* 0x1931c records the first hostile source. 0x18e88 calls idle fighters
 * of the same owner, including when a worker or a building was hit. The
 * row search in 0x18650 starts three rows above the expanded footprint. */
void            W2_AlertDefenders(mobj_t *victim, mobj_t *source) {
    if (!source || source->remove || source->hp <= 0 || victim->owner >= 8 || source->owner >= 8 || victim->type_id > W2_TYPE_COUNT || source->type_id > W2_TYPE_COUNT || victim->owner == source->owner || !W2_Hostile(victim, source) || !P_VisibleTo(victim, source)) {
        return;
    }
    bool computer = !D_PlayerIsHuman(victim->owner);
    if (!computer && (mobjinfo[source->type_id].w2.flags & W2_STRUCTURE)) {
        return;
    }
    /* the saved general target is otherwise used for a follower's leader */
    if (victim->w2.march != W2_FOLLOW) {
        if (victim->target && !victim->target->remove && victim->target->hp > 0) {
            return;
        }
        victim->target = source;
    }
    irect_t area  = w2_target_area(victim);
    int     reach = computer ? 13 : (mobjinfo[victim->type_id].w2.flags & W2_SEA) ? 4 : 2;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *guard = (mobj_t *)th;
        if (th->function != P_MobjThinker || guard == victim || guard->owner != victim->owner || guard->remove || guard->hp <= 0 || (guard->traits & (MF_MOBILE | MF_ATTACK | MF_NOAUTOTARGET | MF_NOBLOCKMAP)) != (MF_MOBILE | MF_ATTACK)) {
            continue;
        }
        if (guard->w2.stand_ground || guard->w2.cast.spell || guard->w2.ground.active || guard->waypoints.count || guard->transport.carrier || P_HasMoveOrder(guard) || (guard->attack.target && guard->attack.target->hp > 0)) {
            continue;
        }
        if ((mobjinfo[guard->type_id].w2.attributes & (W2_COWARD | W2_VOLATILE)) || !P_CanTarget(guard, source)) {
            continue;
        }
        irect_t cell = P_MobjCells(guard);
        if (cell.x < area.x - reach || cell.x >= area.x + area.w + reach || cell.y < area.y - reach - 3 || cell.y >= area.y + area.h + reach) {
            continue;
        }
        /* posted defenders have the stricter four-tile limit at 0x190bd */
        if (computer && w2_guarding(guard) && w2_target_distance(cell, area) > 4) {
            continue;
        }
        guard->attack.target = source;
    }
}

/* CD 0x18a50 chooses the search rectangle. 0x1889c scores eligible targets
 * by threat, priority and a distance penalty. Ties keep the first candidate. */
mobj_t         *W2_AcquireTarget(const mobj_t *attacker, bool react) {
    const w2_stats_t *stats = &mobjinfo[attacker->type_id].w2;
    int               reach = fixed_floor_int(W2_AttackRange(attacker));
    int               range = reach;
    if (react && (attacker->traits & MF_MOBILE) && !attacker->w2.stand_ground) {
        if (!D_PlayerIsHuman(attacker->owner)) {
            range = stats->reaction_range.computer;
        } else if (attacker->waypoints.count || P_HasMoveOrder(attacker)) {
            range = stats->reaction_range.person;
        }
    }
    irect_t from    = w2_target_area(attacker);
    int     kind    = stats->projectile;
    int     minimum = W2_Legacy() ? (kind == W2_FX_ROCK || kind == W2_FX_BOLT ? 2 : kind == W2_FX_CANNON || kind == W2_FX_BIG_CANNON ? 1 : 0) : stats->min_attack_range;
    mobj_t *best    = NULL;
    int     high    = 0;
    /* the query uses centres, the exact box test uses footprint corners */
    w2_scan_t scan;
    fixed2_t  center = fixed2_from_cell((ivec2_t){from.x, from.y});
    int       span   = from.w > from.h ? from.w : from.h;
    W2_Nearby(&scan, center, FIXED_FROM_INT(range + span + W2_TargetMargin()), 0, thinkercap.next);
    for (thinker_t *th; (th = W2_Next(&scan));) {
        mobj_t *candidate = (mobj_t *)th;
        if (th->function != P_MobjThinker || candidate->type_id > W2_TYPE_COUNT || candidate->allegiance == ALLEGIANCE_NEUTRAL || !P_CanTarget(attacker, candidate)) {
            continue;
        }
        irect_t to = w2_target_area(candidate);
        if (!in_box(from, to, range)) {
            continue;
        }
        int distance = w2_target_distance(from, to);
        if ((minimum && (W2_Legacy() ? distance : W2_Distance(attacker, candidate)) < minimum) || !P_VisibleTo(attacker, candidate)) {
            continue;
        }
        bool armed = (candidate->traits & MF_ATTACK) != 0;
        bool air   = (candidate->traits & MF_FLY) != 0;
        bool sub   = candidate->type_id == MT_GNOMISH_SUBMARINE || candidate->type_id == MT_GIANT_TURTLE;
        if (!armed && air && (attacker->traits & MF_FLY)) {
            continue;
        }
        int score = mobjinfo[candidate->type_id].w2.priority - distance * distance / 4;
        if (armed) {
            score += distance > reach ? 0x10000 : (air || sub) ? 0x30000 : 0x20000;
        }
        if (score < 1) {
            score = 1;
        }
        if (score > high) {
            high = score;
            best = candidate;
        }
    }
    return best;
}

/* 0x367a7 admits only types with bit 0x4000 for orders 17 and 18 */
bool            W2_CanAttackGround(const mobj_t *unit) {
    return unit && !unit->remove && unit->hp > 0 && (unit->traits & MF_ATTACK) && unit->type_id > 0 && unit->type_id < NUMMOBJTYPES && (mobjinfo[unit->type_id].w2.attributes & W2_GROUND_ATTACK);
}

static bool     ground_in_reach(const mobj_t *unit, fixed3_t point) {
    irect_t from  = w2_target_area(unit);
    ivec2_t to    = fixed2_cell(fixed3_xy(point));
    int     reach = fixed_floor_int(W2_AttackRange(unit));
    return abs(from.x - to.x) <= reach && abs(from.y - to.y) <= reach;
}

bool            W2_GroundOrder(mobj_t *unit, fixed3_t point) {
    ivec2_t cell = fixed2_cell(fixed3_xy(point));
    bool    wall = !W2_CanAttackGround(unit);
    if (!L_Contains(&level, cell.x, cell.y) || (wall && (!unit || unit->remove || unit->hp <= 0 || !(unit->traits & MF_ATTACK) || W2_UnderConstruction(unit) || !W2_WallAt(cell)))) {
        return false;
    }
    W2_InterruptRepair(unit);
    W2_InterruptHarvest(unit);
    W2_InterruptBuild(unit);
    unit->transport.carrier   = 0;
    unit->transport.unloading = false;
    unit->w2.stand_ground     = false;
    unit->w2.cast.spell       = 0;
    unit->waypoints           = (waypoints_t){0};
    unit->attack.target       = NULL;
    unit->harvest.target      = -1;
    unit->harvest.base        = NULL;
    unit->harvest.phase       = 0;
    unit->harvest.timer_ms    = 0;
    P_ClearMove(unit);
    unit->movement.order_id      = 0;
    unit->movement.order_arrived = false;
    unit->w2.ground.active       = true;
    unit->w2.ground.wall         = wall;
    unit->w2.ground.delay        = 3;
    unit->w2.ground.position     = fixed3_from_fixed2(fixed2_cell_center(cell), 0);
    return true;
}

/* 0x10ed8 releases a shot. The callback at 0x19aa4 repeats order 17. */
static void     fire_ground(mobj_t *unit) {
    fixed3_t point = unit->w2.ground.position;
    if (unit->w2.ground.delay || !ground_in_reach(unit, point)) {
        return;
    }
    S_ActorSound(unit, SE_ATTACK);
    unit->w2.buffs[W2_BUFF_INVISIBLE] = 0;
    /* 0x10ed8 rolls against no defender for a direct wall order */
    if (!w2_fire_ground(unit, point)) {
        ivec2_t cell = fixed2_cell(fixed3_xy(point));
        if (W2_WallAt(cell)) {
            if (W2_Legacy()) {
                w2_strike_wall(cell, W2_AttackDamage(unit, NULL, W2_ROLL_HIT));
            } else {
                int type = W2_WallRace(cell) == 1 ? MT_HUMAN_WALL : MT_ORC_WALL;
                W2_HitWall(cell, w2_hit_damage(W2_BasicDamage(unit), W2_PiercingDamage(unit), mobjinfo[type].w2.armor, W2_ROLL_HIT));
            }
        }
    }
}

void            W2_TickGroundAttack(mobj_t *unit) {
    if (!unit->w2.ground.active) {
        return;
    }
    fixed3_t point = unit->w2.ground.position;
    if (unit->w2.ground.wall && !W2_WallAt(fixed2_cell(fixed3_xy(point)))) {
        unit->w2.ground.active  = false;
        unit->movement.order_id = 0;
        P_ClearMove(unit);
        return;
    }
    if (unit->w2.ground.delay) {
        --unit->w2.ground.delay;
        return;
    }
    if (states[unit->core.state_id].group == W2_GROUP_ATTACK) {
        return;
    }
    int minimum = mobjinfo[unit->type_id].w2.min_attack_range;
    if (minimum && !W2_Legacy()) {
        fixed2_t goal = fixed3_xy(point);
        fixed2_t bay  = W2_AttackApproach(unit, NULL, goal);
        if (!fixed2_equal(bay, goal)) {
            if (!P_HasMoveOrder(unit) && !fixed2_equal(bay, fixed3_xy(unit->core.position))) {
                P_MoveUnitTo(&level, unit, bay);
            }
            return;
        }
    }
    if (ground_in_reach(unit, point)) {
        int attack = mobjinfo[unit->type_id].missilestate;
        if (!attack) {
            unit->w2.ground.active = false;
            return;
        }
        P_ClearMove(unit);
        unit->movement.order_id = 0;
        unit->core.angle        = W2_AttackAngle(unit, NULL, true);
        P_SetMobjState(unit, attack);
        return;
    }
    if (P_HasMoveOrder(unit)) {
        return;
    }
    if (!(unit->traits & MF_MOBILE) || unit->movement.order_arrived) {
        unit->w2.ground.active = false;
        return;
    }
    if (P_MoveUnitTo(&level, unit, fixed3_xy(point))) {
        return;
    }
    /* a wall cell is solid. Walk beside it if the direct route failed. */
    ivec2_t wall = fixed2_cell(fixed3_xy(point));
    if (W2_WallAt(wall)) {
        fixed2_t bay;
        if (P_ApproachFootprint(unit, wall, (isize2_t){1, 1}, &bay) && P_MoveUnitTo(&level, unit, bay)) {
            return;
        }
    }
    unit->w2.ground.active = false;
}

/* the target may have moved since the windup */
void            A_W2_Attack(mobj_t *unit) {
    if (unit && unit->w2.cast.spell) {
        A_W2_Cast(unit);
        return;
    }
    if (unit && unit->w2.ground.active) {
        fire_ground(unit);
        return;
    }
    mobj_t *target = unit ? unit->attack.target : NULL;
    if (!target || target->remove || target->hp <= 0 || unit->hp <= 0 || !W2_AttackGoal(unit, target) || !P_InAttackRange(unit, target)) {
        return;
    }
    if (W2_CanCast(unit, W2_SPELL_DEMOLISH)) {
        unit->w2.cast.spell = W2_SPELL_DEMOLISH;
        unit->w2.cast.position = unit->core.position;
        A_W2_Cast(unit);
        return;
    }
    S_ActorSound(unit, SE_ATTACK);
    unit->w2.buffs[W2_BUFF_INVISIBLE] = 0;
    if (w2_fire_projectile(unit, target, 0)) {
        return;
    }
    P_DamageMobj(target, unit, W2_AttackDamage(unit, target, W2_ROLL_HIT));
}

/* A destroyed building stops blocking its cells. */
void            A_W2_Collapse(mobj_t *unit) {
    if (!unit || unit->type_id == 0 || unit->type_id >= NUMMOBJTYPES) return;
    isize2_t foot = mobjinfo[unit->type_id].w2.footprint;
    if (foot.w <= 0 || foot.h <= 0 || !level.cell_solid) return;
    ivec2_t corner = fixed2_footprint_corner(fixed3_xy(unit->core.position), foot);
    w2_clear_footprint(corner.x, corner.y, foot);
    W2_RestoreOilPatch(unit);
}

/* Saved games keep the combat dice (m_menu.c writes them with the campaign). */
uint32_t W2_CombatState(void) { return w2_rng; }
void W2_SetCombatState(uint32_t state) { w2_rng = state; }
