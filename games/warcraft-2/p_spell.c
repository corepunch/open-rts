#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

/* use Wargus spells.lua costs. Casts release on the actor's attack marker. */
const w2_spell_t w2_spells[W2_SPELL_COUNT] = {
    [W2_SPELL_VISION]       = {"Holy vision",      70,  0, 106, 0,                          false, false},
    [W2_SPELL_HEAL]         = {"Healing",           6,  6, 107, W2_UPGRADE_HEALING,         true,  false},
    [W2_SPELL_EXORCISM]     = {"Exorcism",          4, 10, 110, W2_UPGRADE_EXORCISM,        true,  false},
    [W2_SPELL_EYE]          = {"Eye of Kilrogg",   70,  6, 111, 0,                          false, false},
    [W2_SPELL_BLOODLUST]    = {"Bloodlust",        50,  6, 112, W2_UPGRADE_BLOODLUST,       true,  false},
    [W2_SPELL_RUNES]        = {"Runes",           200, 10,  97, W2_UPGRADE_RUNES,           false, false},
    [W2_SPELL_FIREBALL]     = {"Fireball",        100,  8, 101, 0,                          false, false},
    [W2_SPELL_SLOW]         = {"Slow",             50, 10,  94, W2_UPGRADE_SLOW,            true,  false},
    [W2_SPELL_FLAME_SHIELD] = {"Flame shield",     50,  6, 100, W2_UPGRADE_FLAME_SHIELD,    true,  false},
    [W2_SPELL_INVISIBILITY] = {"Invisibility",    200,  6,  95, W2_UPGRADE_INVISIBILITY,    true,  false},
    [W2_SPELL_POLYMORPH]    = {"Polymorph",       200, 10, 115, W2_UPGRADE_POLYMORPH,       true,  false},
    [W2_SPELL_BLIZZARD]     = {"Blizzard",         25, 12, 105, W2_UPGRADE_BLIZZARD,        false, true},
    [W2_SPELL_DEATH_COIL]   = {"Death coil",      100, 10, 103, 0,                          false, false},
    [W2_SPELL_HASTE]        = {"Haste",            50,  6,  96, W2_UPGRADE_HASTE,           true,  false},
    [W2_SPELL_RAISE_DEAD]   = {"Raise dead",       50,  6, 114, W2_UPGRADE_RAISE_DEAD,      false, false},
    [W2_SPELL_WHIRLWIND]    = {"Whirlwind",       100, 12, 104, W2_UPGRADE_WHIRLWIND,       false, false},
    [W2_SPELL_UNHOLY_ARMOR] = {"Unholy armor",    100,  6,  98, W2_UPGRADE_UNHOLY_ARMOR,    true,  false},
    [W2_SPELL_DECAY]        = {"Death and decay",  25, 12, 108, W2_UPGRADE_DEATH_AND_DECAY, false, true},
    [W2_SPELL_DEMOLISH]     = {"Demolish",          0,  1, 113, 0,                          false, false},
};

bool           W2_CanCast(const mobj_t *unit, w2_spell_id_t spell) {
    if (!unit || unit->hp <= 0 || unit->remove || spell <= 0 || spell >= W2_SPELL_COUNT) {
        return false;
    }
    /* levelx07h_c.sms permits trained paladins but forbids Holy Vision */
    const w2_mission_t *mission = level.mission;
    if (spell == W2_SPELL_VISION && !W2_Legacy() && mission && !mission->campaign.orc && mission->campaign.number == W2_CAMPAIGN_LEVELS + 7) {
        return false;
    }
    const w2_spell_t *def   = &w2_spells[spell];
    const w2_stats_t *stats = &mobjinfo[unit->type_id].w2;
    for (int i = 0; i < 6; ++i) {
        if (stats->spells[i] == spell) {
            return stats->innate_spells || !def->research || W2_HasResearch(unit->owner, def->research);
        }
    }
    return false;
}

bool           W2_AutoAvailable(const mobj_t *unit, int spell) {
    if (W2_Legacy() || !unit || unit->type_id > W2_TYPE_COUNT || unit->remove || unit->hp <= 0) {
        return false;
    }
    return spell ? spell != W2_SPELL_RUNES && W2_CanCast(unit, spell) : mobjinfo[unit->type_id].w2.repair.auto_range > 0;
}

bool           w2_flame_shielded(const mobj_t *unit) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *fx = (const mobj_t *)th;
        if (th->function == P_MobjThinker && !fx->remove && fx->type_id == MT_W2_EFFECT && fx->w2.cast.spell == W2_SPELL_FLAME_SHIELD && fx->w2.fx.subject == unit->id) {
            return true;
        }
    }
    return false;
}

static bool    valid_target(const mobj_t *unit, int spell, const mobj_t *target) {
    if (!w2_spells[spell].unit_target) {
        return true;
    }
    if (!target || target->remove || target->hp <= 0 || target->type_id > W2_TYPE_COUNT || (target->traits & MF_NOBLOCKMAP) || !P_VisibleTo(unit, target)) {
        return false;
    }
    const w2_stats_t *stats = &mobjinfo[target->type_id].w2;
    if (stats->flags & W2_STRUCTURE) {
        return false;
    }
    switch (spell) {
    case W2_SPELL_HEAL:          return (stats->attributes & W2_ORGANIC) && target->hp < target->max_hp;
    case W2_SPELL_EXORCISM:      return stats->attributes & W2_UNDEAD;
    case W2_SPELL_POLYMORPH:     return stats->attributes & W2_ORGANIC;
    case W2_SPELL_BLOODLUST:     return (stats->attributes & W2_ORGANIC) && !target->w2.buffs[W2_BUFF_BLOODLUST];
    case W2_SPELL_HASTE:         return !target->w2.buffs[W2_BUFF_HASTE];
    case W2_SPELL_SLOW:          return !target->w2.buffs[W2_BUFF_SLOW];
    case W2_SPELL_INVISIBILITY:  return target->w2.buffs[W2_BUFF_INVISIBLE] < 10;
    case W2_SPELL_UNHOLY_ARMOR:  return target->w2.buffs[W2_BUFF_ARMOR] < 10;
    case W2_SPELL_FLAME_SHIELD:  return !(stats->flags & W2_AIR);
    default:                     return true;
    }
}

bool           W2_SpellEnemy(const mobj_t *caster, const mobj_t *target) {
    if (!caster || !target || caster->owner >= 8 || target->team >= 8 || caster->owner == target->owner || target->allegiance == ALLEGIANCE_NEUTRAL || (target->traits & MF_NOBLOCKMAP)) {
        return false;
    }
    return W2_Hostile(caster, target);
}

/* the position callback in spells.lua weighs the priority of neighbours
 * within five tiles, subtracting friendly units from the score */
int            w2_area_priority(const mobj_t *caster, const mobj_t *target) {
    int score = target->hp <= 0 ? mobjinfo[target->type_id].w2.priority : 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *near = (const mobj_t *)th;
        if (th->function != P_MobjThinker || near == caster || near->hp <= 0 || near->remove || near->type_id > W2_TYPE_COUNT || (near->traits & MF_NOBLOCKMAP) || near->allegiance == ALLEGIANCE_NEUTRAL || W2_Distance(target, near) > 5 || !P_VisibleTo(caster, near)) {
            continue;
        }
        int priority = mobjinfo[near->type_id].w2.priority;
        score += P_IsAlly(caster, near) ? -priority : W2_SpellEnemy(caster, near) ? priority : 0;
    }
    return score > 20 ? score : 0;
}

bool           W2_AutoCast(mobj_t *caster, int spell, bool computer) {
    if (!spell || !W2_AutoAvailable(caster, spell) || caster->w2.mana < w2_spells[spell].mana || caster->transport.boarded || caster->w2.cast.spell) {
        return false;
    }
    const w2_spell_t *def    = &w2_spells[spell];
    int               range  = spell == W2_SPELL_UNHOLY_ARMOR ? 9 : spell == W2_SPELL_DEMOLISH ? 6 : def->range;
    bool              combat = false;
    mobj_t           *best   = NULL;
    int               high   = 0;
    if (spell == W2_SPELL_EYE || spell == W2_SPELL_VISION) {
        if (caster->attack.target || caster->w2.mana * 100 <= mobjinfo[caster->type_id].w2.mana.max * 99 || level.width < 2 || level.height < 2) {
            return false;
        }
        fixed3_t at = caster->core.position;
        if (spell == W2_SPELL_VISION) {
            int x = 1 + W2_SyncRand() % (level.width - 1);
            int y = 1 + W2_SyncRand() % (level.height - 1);
            at = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0);
        }
        return W2_CastOrder(caster, spell, NULL, at);
    }
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *target = (mobj_t *)th;
        if (th->function != P_MobjThinker || target->remove || target->type_id > W2_TYPE_COUNT || (target->hp <= 0) != (spell == W2_SPELL_RAISE_DEAD) || !P_VisibleTo(caster, target)) {
            continue;
        }
        int distance = W2_Distance(caster, target);
        if (distance > range || !valid_target(caster, spell, target)) {
            continue;
        }
        const w2_stats_t *stats    = &mobjinfo[target->type_id].w2;
        bool              ally     = P_IsAlly(caster, target);
        bool              enemy    = W2_SpellEnemy(caster, target);
        bool              fighter  = !(stats->attributes & W2_COWARD);
        bool              attacker = fighter && (target->attack.target || target->w2.ground.active || target->w2.cast.spell);
        int               score    = 0;
        if (enemy && (P_CanTarget(caster, target) || P_CanTarget(target, caster))) {
            combat = true;
        }
        switch (spell) {
        case W2_SPELL_HEAL:
            if (ally && target->hp * 10 < target->max_hp * 9) {
                score = target->max_hp - target->hp;
            }
            break;
        case W2_SPELL_EXORCISM:     score = enemy ? target->hp : 0; break;
        case W2_SPELL_BLOODLUST:    score = ally && attacker ? stats->priority + 1 : 0; break;
        case W2_SPELL_UNHOLY_ARMOR: score = ally && attacker && !(stats->attributes & W2_VOLATILE) ? stats->points + 1 : 0; break;
        case W2_SPELL_FLAME_SHIELD: score = attacker && (!computer || (ally && !w2_flame_shielded(target))) ? stats->priority + 1 : 0; break;
        case W2_SPELL_INVISIBILITY: score = ally && (computer ? stats->domain != W2_DOMAIN_LAND : stats->domain == W2_DOMAIN_AIR) ? stats->priority + 1 : 0; break;
        case W2_SPELL_HASTE:        score = ally && fighter ? stats->priority + 1 : 0; break;
        case W2_SPELL_SLOW:         score = enemy && fighter ? stats->speed + 1 : 0; break;
        case W2_SPELL_POLYMORPH:    score = enemy && target->hp * 2 > target->max_hp ? target->hp : 0; break;
        case W2_SPELL_DEATH_COIL:   score = enemy && (stats->attributes & W2_ORGANIC) ? target->hp : 0; break;
        case W2_SPELL_RAISE_DEAD:   score = enemy && !(stats->flags & (W2_STRUCTURE | W2_SEA)) ? w2_area_priority(caster, target) : 0; break;
        case W2_SPELL_DEMOLISH:     score = enemy && distance <= def->range ? 1 : 0; break;
        case W2_SPELL_WHIRLWIND:
        case W2_SPELL_FIREBALL:
        case W2_SPELL_BLIZZARD:
        case W2_SPELL_DECAY:
            if (enemy && (spell != W2_SPELL_WHIRLWIND || (stats->flags & W2_STRUCTURE))) {
                score = w2_area_priority(caster, target);
            }
            break;
        default: break;
        }
        if (score > high) {
            high = score;
            best = target;
        }
    }
    if (!best || (computer && spell == W2_SPELL_INVISIBILITY && combat) || (!combat && (spell == W2_SPELL_HASTE || spell == W2_SPELL_BLIZZARD || (computer && spell == W2_SPELL_SLOW)))) {
        return false;
    }
    return W2_CastOrder(caster, spell, def->unit_target ? best : NULL, spell == W2_SPELL_DEMOLISH ? caster->core.position : best->core.position);
}

bool           W2_CastOrder(mobj_t *unit, w2_spell_id_t spell, mobj_t *target, fixed3_t position) {
    if (!W2_CanCast(unit, spell) || unit->w2.mana < w2_spells[spell].mana || !valid_target(unit, spell, target)) {
        return false;
    }
    /* a ship under the cursor must not drag a position spell along its route */
    if (w2_spells[spell].unit_target) {
        position = target->core.position;
    } else {
        target = NULL;
        if (spell == W2_SPELL_DEMOLISH && !W2_Legacy()) {
            position = unit->core.position;
        }
    }
    if (!L_Contains(&level, position.x >> FIXED_FRAC_BITS, position.y >> FIXED_FRAC_BITS)) {
        return false;
    }
    W2_InterruptRepair(unit);
    unit->transport.carrier = 0;
    P_ClearMove(unit);
    unit->attack.target    = NULL;
    unit->waypoints        = (waypoints_t){0};
    unit->w2.stand_ground  = false;
    unit->w2.cast.spell    = spell;
    unit->w2.cast.target   = target ? target->id : 0;
    unit->w2.cast.position = position;
    P_SetMobjState(unit, mobjinfo[unit->type_id].spawnstate);
    return true;
}

static bool    in_range(const mobj_t *unit) {
    int range = w2_spells[unit->w2.cast.spell].range;
    if (!range) {
        return true;
    }
    const mobj_t *target = P_MobjById(unit->w2.cast.target);
    ivec2_t point = fixed2_cell(fixed3_xy(unit->w2.cast.position));
    if (W2_Legacy()) {
        ivec2_t from = fixed2_cell(fixed3_xy(unit->core.position));
        return target ? W2_Distance(unit, target) <= range : abs(from.x - point.x) <= range && abs(from.y - point.y) <= range;
    }
    /* Stratagus floors the Euclidean distance between footprint edges */
    irect_t a  = P_MobjCells(unit);
    irect_t b  = target ? P_MobjCells(target) : (irect_t){point.x, point.y, 1, 1};
    int     dx = a.x > b.x ? a.x - b.x - b.w + 1 : b.x - a.x - a.w + 1;
    int     dy = a.y > b.y ? a.y - b.y - b.h + 1 : b.y - a.y - a.h + 1;
    return (dx > 0 ? dx * dx : 0) + (dy > 0 ? dy * dy : 0) < (range + 1) * (range + 1);
}

static mobj_t *summon(mobj_t *unit, int type, fixed3_t at) {
    mobj_t *spawn = P_SpawnMobj(at, type);
    if (!spawn) {
        return NULL;
    }
    spawn->owner      = unit->owner;
    spawn->team       = unit->team;
    spawn->allegiance = unit->allegiance;
    spawn->w2.ttl     = W2_Legacy() ? 255 * mobjinfo[type].w2.decay : type == MT_SKELETON ? 3600 : 765;
    W2_EnsureUnitSprite(type - 1);
    return spawn;
}

static mobj_t *spell_effect(mobj_t *unit, int kind, fixed3_t at, int damage, int ttl) {
    mobj_t *effect = w2_spawn_effect(unit, kind, at);
    if (effect) {
        effect->missile.damage = damage;
        effect->w2.ttl        = ttl;
        effect->w2.cast.spell = unit->w2.cast.spell;
        effect->w2.fx.mask    = W2_TARGET_LAND | W2_TARGET_SEA | W2_TARGET_AIR;
    }
    return effect;
}

/* Stratagus Spell_SpawnMissile distributes fifty points, nearest first.
 * At most fifty victims can receive damage. Keep the next one to tell
 * whether the last missile should take the remaining balance. */
static void    death_coil(mobj_t *caster, ivec2_t center) {
    enum { DAMAGE = 50 };
    mobj_t *victims[DAMAGE + 1];
    int     distances[DAMAGE + 1];
    int     count = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->type_id > W2_TYPE_COUNT || !W2_SpellEnemy(caster, unit) || !(mobjinfo[unit->type_id].w2.attributes & W2_ORGANIC)) {
            continue;
        }
        irect_t box = P_MobjCells(unit);
        if (box.x > center.x + 2 || box.y > center.y + 2 || box.x + box.w <= center.x - 2 || box.y + box.h <= center.y - 2) {
            continue;
        }
        int distance = W2_Distance(caster, unit);
        int slot     = count;
        while (slot && (distance < distances[slot - 1] || (distance == distances[slot - 1] && unit->id < victims[slot - 1]->id))) {
            if (slot <= DAMAGE) {
                victims[slot]   = victims[slot - 1];
                distances[slot] = distances[slot - 1];
            }
            --slot;
        }
        if (slot <= DAMAGE) {
            victims[slot]   = unit;
            distances[slot] = distance;
            if (count <= DAMAGE) {
                ++count;
            }
        }
    }
    int left = DAMAGE;
    for (int i = 0; i < count && left; ++i) {
        int damage = i + 1 == count || victims[i]->hp > left ? left : victims[i]->hp;
        w2_fire_projectile(caster, victims[i], damage);
        left -= damage;
    }
}

void           A_W2_Cast(mobj_t *unit) {
    int     spell  = unit->w2.cast.spell;
    mobj_t *target = P_MobjById(unit->w2.cast.target);
    if (!W2_CanCast(unit, spell) || unit->w2.mana < w2_spells[spell].mana || !valid_target(unit, spell, target) || !in_range(unit)) {
        unit->w2.cast.spell = 0;
        return;
    }
    fixed3_t          at      = target ? target->core.position : unit->w2.cast.position;
    const w2_spell_t *def     = &w2_spells[spell];
    int               cost    = def->mana;
    bool              success = true;
    unit->w2.buffs[W2_BUFF_INVISIBLE] = 0;
    switch (spell) {
    case W2_SPELL_HEAL:
    case W2_SPELL_EXORCISM: {
        /* spend available mana on one target as in Stratagus adjust-vitals */
        bool heal   = spell == W2_SPELL_HEAL;
        int  amount = heal ? target->max_hp - target->hp : target->hp;
        if (amount > unit->w2.mana / cost) {
            amount = unit->w2.mana / cost;
        }
        cost *= amount;
        if (heal) {
            target->hp += amount;
            spell_effect(unit, W2_FX_HEAL, at, 0, 0);
        } else {
            spell_effect(unit, W2_FX_EXORCISM, at, 0, 0);
            P_DamageMobj(target, unit, amount);
        }
        break;
    }
    case W2_SPELL_HASTE:
    case W2_SPELL_SLOW: {
        /* each Wargus spell replaces the opposite effect for its full duration */
        target->w2.buffs[W2_BUFF_HASTE] = spell == W2_SPELL_HASTE ? 1000 : 0;
        target->w2.buffs[W2_BUFF_SLOW]  = spell == W2_SPELL_SLOW  ? 1000 : 0;
        target->speed                   = target->info->speed;
        break;
    }
    case W2_SPELL_BLOODLUST: target->w2.buffs[W2_BUFF_BLOODLUST] = 1000; break;
    case W2_SPELL_INVISIBILITY: target->w2.buffs[W2_BUFF_INVISIBLE] = 2000; break;
    case W2_SPELL_UNHOLY_ARMOR: {
        /* only this spell consumes a volatile unit. An invisible squad
         * can still embark, travel and disembark under the same spell. */
        bool volatile_unit = mobjinfo[target->type_id].w2.attributes & W2_VOLATILE;
        int  damage        = volatile_unit || target->hp == 1 ? target->hp : target->hp / 2;
        P_DamageMobj(target, NULL, damage);
        if (target->hp > 0) {
            target->w2.buffs[W2_BUFF_ARMOR] = 500;
        }
        break;
    }
    case W2_SPELL_POLYMORPH:
        success = W2_TransformUnit(target, MT_CRITTER);
        if (success) {
            target->owner         = target->team = 15;
            target->allegiance    = ALLEGIANCE_NEUTRAL;
            target->w2.cast.spell = 0;
            target->attack.target = NULL;
            memset(target->w2.buffs, 0, sizeof(target->w2.buffs));
            target->waypoints = (waypoints_t){0};
            P_ClearMove(target);
        }
        break;
    case W2_SPELL_VISION: {
        mobj_t *effect = spell_effect(unit, W2_FX_SPELL, at, 0, 25);
        success = effect != NULL;
        break;
    }
    case W2_SPELL_EYE: {
        mobj_t *eye = summon(unit, MT_EYE_OF_KILROGG, at);
        success = eye != NULL;
        if (eye && !W2_Legacy() && ivec2_equal(fixed2_cell(fixed3_xy(at)), fixed2_cell(fixed3_xy(unit->core.position)))) {
            G_RunTiccmd(unit->owner, &(ticcmd_t){.order = TC_EXPLORE, .count = 1, .units = {eye->id}});
        }
        break;
    }
    case W2_SPELL_RAISE_DEAD: {
        /* one pass over the corpses within six tiles of the cast point */
        int     price  = cost;
        ivec2_t centre = fixed2_cell(fixed3_xy(at));
        cost = 0;
        for (thinker_t *th = thinkercap.next; th != &thinkercap && cost + price <= unit->w2.mana; th = th->next) {
            mobj_t *corpse = (mobj_t *)th;
            if (th->function != P_MobjThinker || corpse->remove || corpse->hp > 0 || corpse->type_id > W2_TYPE_COUNT || (mobjinfo[corpse->type_id].w2.flags & (W2_STRUCTURE | W2_SEA))) {
                continue;
            }
            if (W2_Legacy() && states[mobjinfo[corpse->type_id].seestate].steps && corpse->core.sprite_id != W2_CORPSE_SPRITE) {
                continue;
            }
            ivec2_t cell = fixed2_cell(fixed3_xy(corpse->core.position));
            int     dx   = cell.x - centre.x;
            int     dy   = cell.y - centre.y;
            bool near = W2_Legacy() ? dx * dx + dy * dy <= 36 : abs(dx) <= 1 && abs(dy) <= 1;
            if (near && summon(unit, MT_SKELETON, corpse->core.position)) {
                P_RemoveMobj(corpse);
                cost += price;
                if (!W2_Legacy()) {
                    spell_effect(unit, W2_FX_SPELL, at, 0, 0);
                    break;
                }
            }
        }
        success = cost > 0;
        break;
    }
    case W2_SPELL_FIREBALL: {
        mobj_t *shot = spell_effect(unit, W2_FX_FIREBALL, unit->core.position, 20, 0);
        success = shot != NULL;
        if (shot) {
            shot->w2.fx.end = at;
            fixed2_t delta = fixed2_sub(fixed3_xy(at), fixed3_xy(unit->core.position));
            shot->core.angle = P_PointToAngle(delta.x, delta.y);
        }
        break;
    }
    case W2_SPELL_DEATH_COIL: {
        if (!W2_Legacy()) {
            death_coil(unit, fixed2_cell(fixed3_xy(at)));
            break;
        }
        /* 0x39a84 scans both layers row by row. Sort the 5x5 candidates
         * by HP and heal immediately for the amount allocated at launch. */
        mobj_t *grid[50] = {0};
        ivec2_t goal     = fixed2_cell(fixed3_xy(at));
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *victim = (mobj_t *)th;
            if (th->function != P_MobjThinker || victim->hp <= 0 || victim->remove || victim->type_id > W2_TYPE_COUNT || (victim->traits & MF_NOBLOCKMAP) || victim->owner == unit->owner || !(mobjinfo[victim->type_id].w2.attributes & W2_ORGANIC)) {
                continue;
            }
            ivec2_t cell = fixed2_cell(fixed3_xy(victim->core.position));
            int     x    = cell.x - goal.x + 2;
            int     y    = cell.y - goal.y + 2;
            if ((unsigned)x < 5 && (unsigned)y < 5) {
                grid[(y * 5 + x) * 2 + !!(victim->traits & MF_FLY)] = victim;
            }
        }
        int count = 0;
        for (int i = 0; i < 50; ++i) {
            if (grid[i]) {
                grid[count++] = grid[i];
            }
        }
        int left = 50;
        for (int i = 0; i < count && left > 0; ++i) {
            for (int j = i + 1; j < count; ++j) {
                if (grid[j]->hp < grid[i]->hp) {
                    mobj_t *next = grid[j];
                    grid[j] = grid[i];
                    grid[i] = next;
                }
            }
            int damage = grid[i]->hp < left ? grid[i]->hp : left;
            w2_fire_projectile(unit, grid[i], damage);
            left -= damage;
        }
        unit->hp += 50 - left;
        if (unit->hp > unit->max_hp) {
            unit->hp = unit->max_hp;
        }
        break;
    }
    case W2_SPELL_FLAME_SHIELD:
        for (int i = 0; i < 5; ++i) {
            mobj_t *effect = spell_effect(unit, W2_FX_FLAME_SHIELD, at, 1, 600 + i * 7);
            if (effect) {
                effect->w2.fx.subject = target->id;
            }
        }
        break;
    case W2_SPELL_RUNES: {
        static const ivec2_t offsets[] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
        for (int i = 0; i < 5; ++i) {
            fixed3_t pos = fixed3_add_planar(at, fixed3_planar_delta((fixed2_t){offsets[i].x * FIXED_ONE, offsets[i].y * FIXED_ONE}));
            if (L_Contains(&level, pos.x >> FIXED_FRAC_BITS, pos.y >> FIXED_FRAC_BITS)) {
                spell_effect(unit, W2_FX_RUNE, pos, 50, 2000);
            }
        }
        break;
    }
    case W2_SPELL_BLIZZARD: case W2_SPELL_DECAY:
        for (int field = 0; field < 5; ++field) {
            ivec2_t cell = fixed2_cell(fixed3_xy(at));
            ivec2_t dest;
            do {
                dest = (ivec2_t){cell.x + (int)(W2_SyncRand() % 5) - 2, cell.y + (int)(W2_SyncRand() % 5) - 2};
            } while (!L_Contains(&level, dest.x, dest.y));
            fixed3_t end = fixed3_from_fixed2(fixed2_cell_center(dest), 0);
            for (int shard = 0; shard < 11; ++shard) {
                fixed3_t start  = spell == W2_SPELL_BLIZZARD ? fixed3_add_planar(end, fixed3_planar_delta((fixed2_t){-4 * FIXED_ONE, -4 * FIXED_ONE})) : end;
                mobj_t *effect = spell_effect(unit, spell == W2_SPELL_BLIZZARD ? W2_FX_BLIZZARD : W2_FX_DECAY, start, 0, 0);
                if (effect) {
                    effect->w2.fx.end    = end;
                    effect->missile.wait = shard * (spell == W2_SPELL_BLIZZARD ? 16 : 8);
                    if (effect->missile.wait) {
                        effect->traits &= ~MF_RENDERABLE;
                    }
                }
            }
        }
        break;
    case W2_SPELL_WHIRLWIND: spell_effect(unit, W2_FX_WHIRLWIND, at, 3, 800); break;
    case W2_SPELL_DEMOLISH:
        spell_effect(unit, W2_FX_EXPLOSION, unit->core.position, 0, 0);
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *victim = (mobj_t *)th;
            if (th->function == P_MobjThinker && victim->type_id <= W2_TYPE_COUNT && !(victim->traits & MF_FLY) && W2_Distance(unit, victim) <= 3) {
                P_DamageMobj(victim, unit, 400);
            }
        }
        /* match the three-tile range for walls, rocks and forest in Wargus */
        w2_demolish_terrain(fixed2_cell(fixed3_xy(unit->core.position)), 3);
        break;
    default: success = false; break;
    }
    if (success) {
        if (w2_spell_sounds[spell]) {
            S_StartSound(unit, w2_spell_sounds[spell]);
        }
        unit->w2.mana -= cost;
        if (def->unit_target && spell != W2_SPELL_HEAL && spell != W2_SPELL_EXORCISM && spell != W2_SPELL_FLAME_SHIELD) {
            spell_effect(unit, W2_FX_SPELL, at, 0, 0);
        }
    }
    bool repeat = def->repeat || (!W2_Legacy() && spell == W2_SPELL_RAISE_DEAD);
    if (!success || !repeat || unit->w2.mana < cost) {
        unit->w2.cast.spell = 0;
    }
}

void           W2_TickSpells(mobj_t *unit) {
    if (unit->hp <= 0) {
        return;
    }
    const w2_stats_t *stats         = &mobjinfo[unit->type_id].w2;
    bool              speed_changed = unit->w2.buffs[W2_BUFF_HASTE] || unit->w2.buffs[W2_BUFF_SLOW];
    for (int i = 0; i < W2_BUFF_COUNT; ++i) {
        if (unit->w2.buffs[i]) {
            --unit->w2.buffs[i];
        }
    }
    /* CD 0x43790 uses a separate clock per actor. Mana stops the clock
     * at full capacity. Berserkers count even while at full health. */
    if (!W2_Legacy()) {
        /* Stratagus increases enabled variables on whole game seconds */
        if ((leveltime + 1) % RTS_TICRATE == 0) {
            if (stats->mana.increase > 0 && unit->w2.mana < stats->mana.max) {
                int mana = unit->w2.mana + stats->mana.increase;
                unit->w2.mana = mana < stats->mana.max ? mana : stats->mana.max;
            }
            if ((leveltime + 1) % (2 * RTS_TICRATE) == 0 && unit->type_id == MT_BERSERKER && W2_HasResearch(unit->owner, W2_UPGRADE_REGENERATION) && unit->hp < unit->max_hp) {
                ++unit->hp;
            }
        }
    } else if (unit->type_id == MT_BERSERKER && W2_HasResearch(unit->owner, W2_UPGRADE_REGENERATION)) {
        if (++unit->w2.recovery >= 240) {
            unit->w2.recovery = 0;
            if (unit->hp < unit->max_hp) {
                ++unit->hp;
            }
        }
    } else if ((stats->flags & W2_MOBILE) && unit->w2.mana < stats->mana.max && ++unit->w2.recovery >= 40) {
        unit->w2.recovery = 0;
        ++unit->w2.mana;
    }
    /* 0x438cf drains the summoned unit's 255 charges first. A negative
     * timer counts the subsequent intervals of five HP each. */
    if (stats->decay && unit->w2.ttl) {
        if (unit->w2.ttl > 0) {
            --unit->w2.ttl;
        } else if (!W2_Legacy() || ++unit->w2.ttl == 0) {
            int armor = unit->w2.buffs[W2_BUFF_ARMOR];
            unit->w2.buffs[W2_BUFF_ARMOR] = 0;
            P_DamageMobj(unit, NULL, W2_Legacy() ? 5 : 1);
            if (unit->hp <= 0) {
                return;
            }
            unit->w2.buffs[W2_BUFF_ARMOR] = armor;
        }
        if (!unit->w2.ttl) {
            unit->w2.ttl = -stats->decay;
        }
    }
    if (speed_changed) {
        unit->speed = unit->w2.buffs[W2_BUFF_HASTE] ? unit->info->speed * 2 : unit->w2.buffs[W2_BUFF_SLOW] ? unit->info->speed / 2 : unit->info->speed;
    }
    /* Stratagus checks idle automatic actions twice a second */
    if (!W2_Legacy() && stats->spells[0] && (leveltime + unit->id) % (RTS_TICRATE / 2) == 0 && w2_idle(unit) && states[unit->core.state_id].group != W2_GROUP_ATTACK) {
        for (int i = 0; i < 6 && stats->spells[i]; ++i) {
            int spell = stats->spells[i];
            if (W2_AutoEnabled(unit, spell) && W2_AutoCast(unit, spell, false)) {
                break;
            }
        }
    }
    if (!unit->w2.cast.spell || states[unit->core.state_id].group == W2_GROUP_ATTACK) {
        return;
    }
    mobj_t *target = P_MobjById(unit->w2.cast.target);
    if (!W2_CanCast(unit, unit->w2.cast.spell) || unit->w2.mana < w2_spells[unit->w2.cast.spell].mana || !valid_target(unit, unit->w2.cast.spell, target)) {
        unit->w2.cast.spell = 0;
        P_ClearMove(unit);
        return;
    }
    if (target) {
        unit->w2.cast.position = target->core.position;
    }
    if (in_range(unit)) {
        P_ClearMove(unit);
        fixed2_t delta = fixed2_sub(fixed3_xy(unit->w2.cast.position), fixed3_xy(unit->core.position));
        unit->core.angle = P_PointToAngle(delta.x, delta.y);
        P_SetMobjState(unit, mobjinfo[unit->type_id].missilestate);
    } else if (!P_HasMoveOrder(unit) && !P_MoveUnitTo(&level, unit, fixed3_xy(unit->w2.cast.position))) {
        unit->w2.cast.spell = 0;
    }
}

bool           W2_VisibleTo(const mobj_t *unit, int owner) {
    if (!unit || owner < 0 || owner >= 8) {
        return false;
    }
    if (unit->owner == owner || (unit->team < 8 && (level.sight.allies[owner] & (UINT32_C(0x40000000) >> unit->team)))) {
        return true;
    }
    if (unit->w2.buffs[W2_BUFF_INVISIBLE]) {
        return false;
    }
    if (!(mobjinfo[unit->type_id].w2.attributes & W2_PERMANENT_CLOAK)) {
        return true;
    }
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *detector = (const mobj_t *)th;
        if (th->function != P_MobjThinker || detector->remove || detector->hp <= 0 || (detector->owner != owner && (detector->team >= 8 || !(level.sight.allies[owner] & (UINT32_C(0x40000000) >> detector->team))))) {
            continue;
        }
        if (((mobjinfo[detector->type_id].w2.attributes & W2_DETECT_CLOAK) || (detector->type_id == MT_W2_EFFECT && detector->w2.cast.spell == W2_SPELL_VISION)) && W2_Distance(detector, unit) <= W2_SightRange(detector)) {
            return true;
        }
    }
    return false;
}
