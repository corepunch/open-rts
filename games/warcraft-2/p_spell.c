#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

/* costs from CD 0x86054. Casts release on the actor's attack marker. */
const w2_spell_t w2_spells[W2_SPELL_COUNT] = {
    [W2_SPELL_VISION] = {"Holy vision", 70, 0, 106, 0, false, false},
    [W2_SPELL_HEAL] = {"Healing", 6, 6, 107, W2_UPGRADE_HEALING, true, false},
    [W2_SPELL_EXORCISM] = {"Exorcism", 4, 10, 110, W2_UPGRADE_EXORCISM, false, false},
    [W2_SPELL_EYE] = {"Eye of Kilrogg", 70, 6, 111, 0, false, false},
    [W2_SPELL_BLOODLUST] = {"Bloodlust", 50, 6, 112, W2_UPGRADE_BLOODLUST, true, false},
    [W2_SPELL_RUNES] = {"Runes", 200, 10, 97, W2_UPGRADE_RUNES, false, false},
    [W2_SPELL_FIREBALL] = {"Fireball", 100, 8, 101, 0, false, false},
    [W2_SPELL_SLOW] = {"Slow", 50, 10, 94, W2_UPGRADE_SLOW, true, false},
    [W2_SPELL_FLAME_SHIELD] = {"Flame shield", 80, 6, 100, W2_UPGRADE_FLAME_SHIELD, true, false},
    [W2_SPELL_INVISIBILITY] = {"Invisibility", 200, 6, 95, W2_UPGRADE_INVISIBILITY, true, false},
    [W2_SPELL_POLYMORPH] = {"Polymorph", 200, 10, 115, W2_UPGRADE_POLYMORPH, true, false},
    [W2_SPELL_BLIZZARD] = {"Blizzard", 25, 12, 105, W2_UPGRADE_BLIZZARD, false, true},
    [W2_SPELL_DEATH_COIL] = {"Death coil", 100, 10, 103, 0, false, false},
    [W2_SPELL_HASTE] = {"Haste", 50, 6, 96, W2_UPGRADE_HASTE, true, false},
    [W2_SPELL_RAISE_DEAD] = {"Raise dead", 50, 6, 114, W2_UPGRADE_RAISE_DEAD, false, false},
    [W2_SPELL_WHIRLWIND] = {"Whirlwind", 100, 12, 104, W2_UPGRADE_WHIRLWIND, false, false},
    [W2_SPELL_UNHOLY_ARMOR] = {"Unholy armor", 100, 6, 98, W2_UPGRADE_UNHOLY_ARMOR, true, false},
    [W2_SPELL_DECAY] = {"Death and decay", 25, 12, 108, W2_UPGRADE_DEATH_AND_DECAY, false, true},
    [W2_SPELL_DEMOLISH] = {"Demolish", 0, 1, 113, 0, false, false},
};

bool W2_CanCast(const mobj_t *unit, w2_spell_id_t spell) {
    if (!unit || unit->hp <= 0 || unit->remove || spell <= 0 || spell >= W2_SPELL_COUNT) return false;
    const w2_spell_t *def = &w2_spells[spell];
    const w2_stats_t *stats = &mobjinfo[unit->type_id].w2;
    for (int i = 0; i < 6; ++i) {
        if (stats->spells[i] == spell)
            return stats->innate_spells || !def->research || W2_HasResearch(unit->owner, def->research);
    }
    return false;
}

bool        w2_flame_shielded(const mobj_t *unit) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *fx = (const mobj_t *)th;
        if (th->function == P_MobjThinker && !fx->remove && fx->type_id == MT_W2_EFFECT && fx->w2.cast.spell == W2_SPELL_FLAME_SHIELD && fx->w2.fx.subject == unit->id) {
            return true;
        }
    }
    return false;
}

static bool valid_target(const mobj_t *unit, int spell, const mobj_t *target) {
    if (!w2_spells[spell].unit_target) return true;
    if (!target || target->remove || target->hp <= 0 || target->type_id > W2_TYPE_COUNT ||
        (target->traits & MF_NOBLOCKMAP) || !P_VisibleTo(unit, target)) return false;
    const w2_stats_t *stats = &mobjinfo[target->type_id].w2;
    if (stats->flags & W2_STRUCTURE) return false;
    switch (spell) {
    case W2_SPELL_HEAL: return (stats->attributes & W2_ORGANIC) && target->hp < target->max_hp;
    case W2_SPELL_POLYMORPH: return stats->attributes & W2_ORGANIC;
    case W2_SPELL_BLOODLUST: return (stats->attributes & W2_ORGANIC) && !target->w2.buffs[W2_BUFF_BLOODLUST];
    case W2_SPELL_HASTE: return !target->w2.buffs[W2_BUFF_HASTE];
    case W2_SPELL_SLOW: return !target->w2.buffs[W2_BUFF_SLOW];
    case W2_SPELL_INVISIBILITY: return target->w2.buffs[W2_BUFF_INVISIBLE] <= 10;
    case W2_SPELL_UNHOLY_ARMOR: return target->w2.buffs[W2_BUFF_ARMOR] <= 10;
    case W2_SPELL_FLAME_SHIELD: return !(stats->flags & W2_AIR) && !w2_flame_shielded(target);
    default: return true;
    }
}

bool W2_CastOrder(mobj_t *unit, w2_spell_id_t spell, mobj_t *target, fixed3_t position) {
    if (!W2_CanCast(unit, spell) || unit->w2.mana < w2_spells[spell].mana ||
        !valid_target(unit, spell, target)) return false;
    if (target) position = target->core.position;
    if (!L_Contains(&level, position.x >> FIXED_FRAC_BITS, position.y >> FIXED_FRAC_BITS)) return false;
    W2_InterruptRepair(unit);
    unit->transport.carrier = 0;
    P_ClearMove(unit);
    unit->attack.target = NULL;
    unit->waypoints = (waypoints_t){0};
    unit->w2.stand_ground = false;
    unit->w2.cast.spell = spell;
    unit->w2.cast.target = target ? target->id : 0;
    unit->w2.cast.position = position;
    P_SetMobjState(unit, mobjinfo[unit->type_id].spawnstate);
    return true;
}

static bool in_range(const mobj_t *unit) {
    int range = w2_spells[unit->w2.cast.spell].range;
    if (!range) return true;
    const mobj_t *target = P_MobjById(unit->w2.cast.target);
    if (target) return W2_Distance(unit, target) <= range;
    ivec2_t from = fixed2_cell(fixed3_xy(unit->core.position));
    ivec2_t to = fixed2_cell(fixed3_xy(unit->w2.cast.position));
    return abs(from.x - to.x) <= range && abs(from.y - to.y) <= range;
}

static mobj_t *summon(mobj_t *unit, int type, fixed3_t at) {
    mobj_t *spawn = P_SpawnMobj(at, type);
    if (!spawn) return NULL;
    spawn->owner = unit->owner; spawn->team = unit->team; spawn->allegiance = unit->allegiance;
    spawn->w2.ttl = 255 * mobjinfo[type].w2.decay;
    W2_EnsureUnitSprite(type - 1);
    return spawn;
}

static mobj_t *spell_effect(mobj_t *unit, int kind, fixed3_t at, int damage, int ttl) {
    mobj_t *effect = w2_spawn_effect(unit, kind, at);
    if (effect) {
        effect->missile.damage = damage;
        effect->w2.ttl = ttl;
        effect->w2.cast.spell = unit->w2.cast.spell;
        effect->w2.fx.mask = W2_TARGET_LAND | W2_TARGET_SEA | W2_TARGET_AIR;
    }
    return effect;
}

/* 0x39388 checks the centre first and then square rings out to radius
 * three. Within a ring the lower and upper edges precede right and left. */
static int exorcise(mobj_t *caster, ivec2_t centre, int price) {
    mobj_t *grid[7][7] = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || (unit->traits & MF_NOBLOCKMAP) || !(mobjinfo[unit->type_id].w2.attributes & W2_UNDEAD)) {
            continue;
        }
        ivec2_t at = fixed2_cell(fixed3_xy(unit->core.position));
        int     x  = at.x - centre.x + 3;
        int     y  = at.y - centre.y + 3;
        if ((unsigned)x < 7 && (unsigned)y < 7 && !grid[y][x]) {
            grid[y][x] = unit;
        }
    }
    int paid = 0;
    for (int r = 0; r <= 3 && paid + price <= caster->w2.mana; ++r) {
        for (int i = 0; i < (r ? 8 * r : 1) && paid + price <= caster->w2.mana; ++i) {
            int     side = i & 1 ? -r : r;
            int     pos  = i / 2;
            mobj_t *unit = pos <= 2 * r ? grid[3 + side][3 + pos - r] : grid[3 + pos - 3 * r][3 + side];
            if (!unit) {
                continue;
            }
            int amount = (caster->w2.mana - paid) / price;
            if (amount > unit->hp) {
                amount = unit->hp;
            }
            spell_effect(caster, W2_FX_EXORCISM, unit->core.position, 0, 0);
            P_DamageMobj(unit, caster, amount);
            paid += amount * price;
        }
    }
    return paid;
}

void       A_W2_Cast(mobj_t *unit) {
    int spell = unit->w2.cast.spell;
    mobj_t *target = P_MobjById(unit->w2.cast.target);
    if (!W2_CanCast(unit, spell) || unit->w2.mana < w2_spells[spell].mana ||
        !valid_target(unit, spell, target) || !in_range(unit)) { unit->w2.cast.spell = 0; return; }
    fixed3_t at = target ? target->core.position : unit->w2.cast.position;
    const w2_spell_t *def = &w2_spells[spell];
    int cost = def->mana;
    bool success = true;
    unit->w2.buffs[W2_BUFF_INVISIBLE] = 0;
    switch (spell) {
    case W2_SPELL_EXORCISM:
        cost    = exorcise(unit, fixed2_cell(fixed3_xy(at)), cost);
        success = cost > 0;
        break;
    case W2_SPELL_HEAL: {
        int amount = target->max_hp - target->hp;
        if (amount > unit->w2.mana / cost) {
            amount = unit->w2.mana / cost;
        }
        if (amount > 40) {
            amount = 40; /* CD 0x39336 */
        }
        cost *= amount;
        target->hp += amount;
        spell_effect(unit, W2_FX_HEAL, at, 0, 0);
        break;
    }
    case W2_SPELL_HASTE:
    case W2_SPELL_SLOW: {
        /* 0x3967a and 0x39e8e share a signed counter */
        int from = spell == W2_SPELL_HASTE ? W2_BUFF_SLOW : W2_BUFF_HASTE;
        int to   = spell == W2_SPELL_HASTE ? W2_BUFF_HASTE : W2_BUFF_SLOW;
        int left = 1000 - target->w2.buffs[from];
        target->w2.buffs[to]   = left > 0 ? left : 0;
        target->w2.buffs[from] = left < 0 ? -left : 0;
        target->speed = target->info->speed;
        break;
    }
    case W2_SPELL_BLOODLUST: target->w2.buffs[W2_BUFF_BLOODLUST] = 1000; break;
    case W2_SPELL_INVISIBILITY: target->w2.buffs[W2_BUFF_INVISIBLE] = 2000; break;
    case W2_SPELL_UNHOLY_ARMOR:
        if (target->hp >= 2) {
            target->hp /= 2;
        }
        target->w2.buffs[W2_BUFF_ARMOR] = 500;
        break;
    case W2_SPELL_POLYMORPH:
        success = W2_TransformUnit(target, MT_CRITTER);
        if (success) {
            target->owner = target->team = 15; target->allegiance = ALLEGIANCE_NEUTRAL;
            target->w2.cast.spell = 0; target->attack.target = NULL;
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
    case W2_SPELL_EYE: success = summon(unit, MT_EYE_OF_KILROGG, at) != NULL; break;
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
            if (states[mobjinfo[corpse->type_id].seestate].steps && corpse->core.sprite_id != W2_CORPSE_SPRITE) {
                continue;
            }
            ivec2_t cell = fixed2_cell(fixed3_xy(corpse->core.position));
            int     dx   = cell.x - centre.x;
            int     dy   = cell.y - centre.y;
            if (dx * dx + dy * dy <= 36 && summon(unit, MT_SKELETON, corpse->core.position)) {
                P_RemoveMobj(corpse);
                cost += price;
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
            shot->w2.fx.subject = target ? target->id : 0;
            fixed2_t delta = fixed2_sub(fixed3_xy(at), fixed3_xy(unit->core.position));
            shot->core.angle = P_PointToAngle(delta.x, delta.y);
        }
        break;
    }
    case W2_SPELL_DEATH_COIL: {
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
            mobj_t *effect = spell_effect(unit, W2_FX_FLAME_SHIELD, at, 1, 500);
            if (effect) {
                effect->w2.fx.subject = target->id;
                effect->w2.fx.clock   = i * 7;
            }
        }
        break;
    case W2_SPELL_RUNES: {
        static const ivec2_t offsets[] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
        for (int i = 0; i < 5; ++i) {
            fixed3_t pos = fixed3_add_planar(at, fixed3_planar_delta((fixed2_t){offsets[i].x * FIXED_ONE, offsets[i].y * FIXED_ONE}));
            if (L_Contains(&level, pos.x >> FIXED_FRAC_BITS, pos.y >> FIXED_FRAC_BITS))
                spell_effect(unit, W2_FX_RUNE, pos, 50, 2000);
        }
        break;
    }
    case W2_SPELL_BLIZZARD: case W2_SPELL_DECAY:
        for (int field = 0; field < 5; ++field) {
            ivec2_t cell = fixed2_cell(fixed3_xy(at)), dest;
            do { dest = (ivec2_t){cell.x + (int)(W2_SyncRand() % 5) - 2, cell.y + (int)(W2_SyncRand() % 5) - 2}; }
            while (!L_Contains(&level, dest.x, dest.y));
            fixed3_t end = fixed3_from_fixed2(fixed2_cell_center(dest), 0);
            for (int shard = 0; shard < 11; ++shard) {
                fixed3_t start = spell == W2_SPELL_BLIZZARD ?
                    fixed3_add_planar(end, fixed3_planar_delta((fixed2_t){-4 * FIXED_ONE, -4 * FIXED_ONE})) : end;
                mobj_t *effect = spell_effect(unit, spell == W2_SPELL_BLIZZARD ? W2_FX_BLIZZARD : W2_FX_DECAY, start, 0, 0);
                if (effect) {
                    effect->w2.fx.end = end;
                    effect->missile.wait = shard * (spell == W2_SPELL_BLIZZARD ? 16 : 8);
                    if (effect->missile.wait) effect->traits &= ~MF_RENDERABLE;
                }
            }
        }
        break;
    case W2_SPELL_WHIRLWIND: spell_effect(unit, W2_FX_WHIRLWIND, at, 3, 800); break;
    case W2_SPELL_DEMOLISH:
        spell_effect(unit, W2_FX_EXPLOSION, unit->core.position, 0, 0);
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *victim = (mobj_t *)th;
            if (th->function == P_MobjThinker && victim->type_id <= W2_TYPE_COUNT &&
                !(victim->traits & MF_FLY) && W2_Distance(unit, victim) <= 3) P_DamageMobj(victim, unit, 400);
        }
        /* Wargus spells.lua: demolish range 3; Spell_Demolish clears wall, rock and forest tiles. */
        w2_demolish_terrain(fixed2_cell(fixed3_xy(unit->core.position)), 3);
        break;
    default: success = false; break;
    }
    if (success) {
        if (w2_spell_sounds[spell]) S_StartSound(unit, w2_spell_sounds[spell]);
        unit->w2.mana -= cost;
        if (def->unit_target && spell != W2_SPELL_HEAL && spell != W2_SPELL_EXORCISM)
            spell_effect(unit, W2_FX_SPELL, at, 0, 0);
    }
    if (!success || !def->repeat || unit->w2.mana < cost) unit->w2.cast.spell = 0;
}

void       W2_TickSpells(mobj_t *unit) {
    if (unit->hp <= 0) {
        return;
    }
    const w2_stats_t *stats         = &mobjinfo[unit->type_id].w2;
    bool              speed_changed = unit->w2.buffs[W2_BUFF_HASTE] || unit->w2.buffs[W2_BUFF_SLOW];
    if ((stats->attributes & W2_VOLATILE) && (unit->w2.buffs[W2_BUFF_INVISIBLE] || unit->w2.buffs[W2_BUFF_ARMOR])) {
        unit->w2.buffs[W2_BUFF_ARMOR] = 0;
        P_DamageMobj(unit, NULL, unit->hp);
        return;
    }
    for (int i = 0; i < W2_BUFF_COUNT; ++i) {
        if (unit->w2.buffs[i]) {
            --unit->w2.buffs[i];
        }
    }
    /* CD 0x43790 uses a separate clock per actor. Mana stops the clock
     * at full capacity. Berserkers count even while at full health. */
    if (unit->type_id == MT_BERSERKER && W2_HasResearch(unit->owner, W2_UPGRADE_REGENERATION)) {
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
        } else if (++unit->w2.ttl == 0) {
            int armor = unit->w2.buffs[W2_BUFF_ARMOR];
            unit->w2.buffs[W2_BUFF_ARMOR] = 0;
            P_DamageMobj(unit, NULL, 5);
            if (unit->hp <= 0) {
                return;
            }
            unit->w2.buffs[W2_BUFF_ARMOR] = armor;
        }
        if (!unit->w2.ttl) {
            unit->w2.ttl = -stats->decay;
        }
    }
    if (speed_changed)
        unit->speed = unit->w2.buffs[W2_BUFF_HASTE] ? unit->info->speed * 2 :
                      unit->w2.buffs[W2_BUFF_SLOW] ? unit->info->speed / 2 : unit->info->speed;
    if (!unit->w2.cast.spell || states[unit->core.state_id].group == W2_GROUP_ATTACK) return;
    mobj_t *target = P_MobjById(unit->w2.cast.target);
    if (!W2_CanCast(unit, unit->w2.cast.spell) ||
        unit->w2.mana < w2_spells[unit->w2.cast.spell].mana || !valid_target(unit, unit->w2.cast.spell, target)) {
        unit->w2.cast.spell = 0; P_ClearMove(unit); return;
    }
    if (target) unit->w2.cast.position = target->core.position;
    if (in_range(unit)) {
        P_ClearMove(unit);
        fixed2_t delta = fixed2_sub(fixed3_xy(unit->w2.cast.position), fixed3_xy(unit->core.position));
        unit->core.angle = P_PointToAngle(delta.x, delta.y);
        P_SetMobjState(unit, mobjinfo[unit->type_id].missilestate);
    } else if (!P_HasMoveOrder(unit) && !P_MoveUnitTo(&level, unit, fixed3_xy(unit->w2.cast.position))) {
        unit->w2.cast.spell = 0;
    }
}

bool W2_VisibleTo(const mobj_t *unit, int owner) {
    if (!unit || owner < 0 || owner >= 8) return false;
    if (unit->owner == owner || (unit->team < 8 &&
        (level.sight.allies[owner] & (UINT32_C(0x40000000) >> unit->team)))) return true;
    if (unit->w2.buffs[W2_BUFF_INVISIBLE]) return false;
    if (!(mobjinfo[unit->type_id].w2.attributes & W2_PERMANENT_CLOAK)) return true;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *detector = (const mobj_t *)th;
        if (th->function != P_MobjThinker || detector->remove || detector->hp <= 0 ||
            (detector->owner != owner && (detector->team >= 8 ||
             !(level.sight.allies[owner] & (UINT32_C(0x40000000) >> detector->team))))) continue;
        if (((mobjinfo[detector->type_id].w2.attributes & W2_DETECT_CLOAK) ||
             (detector->type_id == MT_W2_EFFECT && detector->w2.cast.spell == W2_SPELL_VISION)) &&
            W2_Distance(detector, unit) <= W2_SightRange(detector)) return true;
    }
    return false;
}
