#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

/* native MAINDAT GRPs 324..351, with five facings per directional row.
 * CD 0x818ca gives the pixel step for ordinary shots. The four area
 * attacks at 0x818e8 have a distinct minimum flight distance (0x81924).
 * Bouncing shots and spell effects still follow the Wargus definitions. */
const w2_effect_t w2_effects[W2_FX_COUNT] = {
    {"missile-lightning",               6, 2, 16, 0, 1, -1,                     0, true},
    {"missile-griffon-hammer",          3, 1, 16, 2, 2, W2_FX_EXPLOSION,        3, true},
    {"missile-dragon-breath",           1, 1, 16, 2, 2, W2_FX_EXPLOSION,        3, true},
    {"missile-fireball",                1, 1, 16, 2, 2, W2_FX_EXPLOSION,        5, true},
    {"missile-flame-shield",            6, 1,  0, 1, 1, -1,                     0, false},
    {"missile-blizzard",                4, 1, 16, 1, 1, -1,                     0, false},
    {"missile-death-and-decay",         8, 1,  0, 1, 1, -1,                     0, false},
    {"missile-big-cannon",              4, 1, 12, 2, 4, W2_FX_TOWER_EXPLOSION,  0, true},
    {"missile-exorcism",                6, 1,  0, 1, 1, -1,                     0, false},
    {"missile-heal-effect",             6, 1,  0, 1, 1, -1,                     0, false},
    {"missile-touch-of-death",          6, 3, 12, 0, 1, -1,                     0, true},
    {"missile-rune",                    4, 5,  0, 1, 1, W2_FX_EXPLOSION,        0, false},
    {"missile-whirlwind",               4, 1,  0, 2, 1, -1,                     0, false},
    {"missile-catapult-rock",           3, 2,  8, 2, 4, W2_FX_IMPACT,           0, true},
    {"missile-ballista-bolt",           1, 1,  8, 2, 4, W2_FX_IMPACT,           0, true},
    {"missile-arrow",                   1, 1, 12, 0, 1, -1,                     0, true},
    {"missile-axe",                     3, 4, 12, 0, 1, -1,                     0, true},
    {"missile-submarine-missile",       1, 1, 16, 0, 1, W2_FX_EXPLOSION,        0, true},
    {"missile-turtle-missile",          1, 1, 16, 0, 1, W2_FX_EXPLOSION,        0, true},
    {"missile-small-fire",              6, 2,  0, 0, 1, -1,                     0, false},
    {"missile-big-fire",               10, 2,  0, 0, 1, -1,                     0, false},
    {"missile-impact",                  6, 1,  0, 0, 1, -1,                     0, false},
    {"missile-normal-spell",            6, 5,  0, 0, 1, -1,                     0, false},
    {"missile-explosion",              16, 1,  0, 0, 1, -1,                     0, false},
    {"missile-small-cannon",            3, 1, 16, 2, 4, W2_FX_TOWER_EXPLOSION,  0, true},
    {"missile-cannon-explosion",        4, 2,  0, 0, 1, -1,                     0, false},
    {"missile-cannon-tower-explosion",  4, 2,  0, 0, 1, -1,                     0, false},
    {"missile-daemon-fire",             3, 2, 12, 0, 1, -1,                     0, true},
};

static void pose(mobj_t *effect) {
    int kind = effect->w2.fx.kind;
    const w2_effect_t *def = &w2_effects[kind];
    effect->core.sprite_id = W2_EFFECT_SPRITE + kind;
    bool with_hit = kind == W2_FX_LIGHTNING || kind == W2_FX_TOUCH || kind == W2_FX_BLIZZARD;
    effect->core.frame = with_hit ? effect->w2.fx.clock % def->frames :
        (effect->w2.fx.age / def->sleep) % def->frames;
    snprintf(effect->core.sprite_name, sizeof(effect->core.sprite_name), "%s", def->name);
}

mobj_t     *w2_spawn_effect(mobj_t *source, int kind, fixed3_t position) {
    if (kind < 0 || kind >= W2_FX_COUNT) return NULL;
    mobj_t *effect = P_SpawnMobj(position, MT_W2_EFFECT);
    if (!effect) return NULL;
    if (source) {
        effect->target = source;
        effect->owner = source->owner;
        effect->team = source->team;
        effect->allegiance = source->allegiance;
    }
    effect->w2.fx.kind = kind;
    effect->w2.fx.end = position;
    effect->w2.fx.bounces = w2_effects[kind].bounces;
    pose(effect);
    return effect;
}

static int  fire_kind(const mobj_t *unit) {
    if (!unit || unit->remove || unit->hp <= 0 || unit->max_hp <= 0) return -1;
    int percent = (int)((int64_t)unit->hp * 100 / unit->max_hp);
    return percent >= 75 ? -1 : percent >= 50 ? W2_FX_SMALL_FIRE : W2_FX_BIG_FIRE;
}

void        W2_Burning(mobj_t *unit) {
    if (!(mobjinfo[unit->type_id].w2.flags & W2_STRUCTURE) ||
        W2_UnderConstruction(unit) || fire_kind(unit) < 0 || P_MobjById(unit->w2.fire)) return;
    /* Stratagus HitUnit_Burning: centered one tile above the building.
     * World height gives that exact projection while retaining sort order. */
    fixed3_t position = fixed3_add(unit->core.position, (fixed3_t){0, 0, FIXED_ONE});
    mobj_t *fire = w2_spawn_effect(unit, fire_kind(unit), position);
    if (fire) { fire->w2.fx.subject = unit->id; unit->w2.fire = fire->id; }
}

/* ordinary shots use the CD launchers at 0x1d17c and 0x1d354. Keep the
 * launch vector in the saved endpoint slot. A zero duration leaves spell
 * effects, bouncing attacks and old saves on the endpoint path. */
static bool launch(mobj_t *source, fixed3_t end, mobj_t *target, int drain) {
    const w2_stats_t *stats = &mobjinfo[source->type_id].w2;
    int               kind  = stats->projectile;
    if (kind == W2_FX_NONE) {
        return false;
    }
    mobj_t *shot = w2_spawn_effect(source, kind, source->core.position);
    if (!shot) {
        return true;
    }
    const w2_effect_t *def = &w2_effects[kind];
    shot->core.angle     = W2_AttackAngle(source, target, false);
    shot->w2.fx.subject  = target ? target->id : 0;
    shot->w2.fx.basic    = W2_BasicDamage(source);
    shot->w2.fx.piercing = W2_PiercingDamage(source);
    shot->w2.fx.mask     = stats->target_mask;
    if (drain && !W2_Legacy()) {
        shot->w2.cast.spell  = W2_SPELL_DEATH_COIL;
        shot->missile.damage = drain;
        shot->w2.fx.end      = end;
        return true;
    }
    if (!W2_Legacy() || def->bounces || !def->speed) {
        shot->w2.fx.end = end;
        return true;
    }

    int total   = shot->w2.fx.basic + shot->w2.fx.piercing;
    int minimum = !def->range ? 0 : kind == W2_FX_ROCK || kind == W2_FX_BOLT ? 96 : 64;
    int dx      = end.x / (FIXED_ONE / TILE_W) - source->core.position.x / (FIXED_ONE / TILE_W);
    int dy      = end.y / (FIXED_ONE / TILE_H) - source->core.position.y / (FIXED_ONE / TILE_H);
    if (def->range) {
        shot->missile.damage = total > 255 ? 255 : total;
    } else {
        shot->missile.damage = w2_hit_damage(shot->w2.fx.basic, shot->w2.fx.piercing, W2_Armor(target), W2_ROLL_HIT);
    }
    if (drain) {
        /* 0x39d98 replaces the ordinary roll after launch */
        shot->w2.cast.spell  = W2_SPELL_DEATH_COIL;
        shot->missile.damage = drain;
    }
    if (!(stats->flags & W2_STRUCTURE)) {
        dx += (int)(W2_SyncRand() & 7) - 3;
        dy += (int)(W2_SyncRand() & 7) - 3;
    }
    int major = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    shot->w2.fx.flight     = (ivec2_t){dx, dy};
    shot->missile.clock    = major > 1 ? major / 2 : 1;
    shot->missile.duration = major > minimum ? major : minimum;
    if (!shot->missile.duration) {
        shot->missile.duration = 1;
    }
    return true;
}

bool        w2_fire_projectile(mobj_t *source, mobj_t *target, int drain) {
    return launch(source, target->core.position, target, drain);
}

bool        w2_fire_ground(mobj_t *source, fixed3_t point) {
    return launch(source, point, NULL, 0);
}

/* 0x2aaf0 steps both projectile paths and backwards traces to the shore */
ivec2_t     w2_line_step(ivec2_t delta, int *error) {
    int x = abs(delta.x);
    int y = abs(delta.y);
    *error -= x >= y ? y : x;
    bool diagonal = *error <= 0;
    if (diagonal) {
        *error += x >= y ? x : y;
    }
    return (ivec2_t){x >= y || diagonal ? (delta.x < 0 ? -1 : 1) : 0, x < y || diagonal ? (delta.y < 0 ? -1 : 1) : 0};
}

/* the two order markers surrounding flight each take a tic, even for an arrow with no hit pose */
static bool advance(mobj_t *shot, const w2_effect_t *def) {
    int kind = shot->w2.fx.kind;
    if (shot->w2.fx.age == 1) {
        return false;
    }
    if (shot->missile.age > shot->missile.duration) {
        if (kind == W2_FX_LIGHTNING || kind == W2_FX_TOUCH || kind == W2_FX_ROCK || kind == W2_FX_DAEMON) {
            int row = 1 + shot->w2.fx.clock++ / def->sleep;
            if (row < def->frames) {
                shot->core.frame = row;
                return false;
            }
        }
        return true;
    }

    ivec2_t direction = w2_line_step(shot->w2.fx.flight, &shot->missile.clock);
    int     step      = def->speed;
    shot->core.position.x += direction.x * step * (FIXED_ONE / TILE_W);
    shot->core.position.y += direction.y * step * (FIXED_ONE / TILE_H);
    shot->missile.age     += step;
    /* 0x1d64c and 0x1d6cc consume rolls even when no damage is applied */
    (void)W2_SyncRand();
    if (kind == W2_FX_ROCK || kind == W2_FX_CANNON) {
        int phase = shot->missile.age / ((shot->missile.duration + 4) / 5);
        if (phase < 5) {
            shot->core.frame = phase <= 2 ? phase : 4 - phase;
            (void)W2_SyncRand();
        }
    } else if (kind == W2_FX_AXE) {
        shot->core.frame = 2 - (shot->w2.fx.age - 2) / def->sleep % 3;
    } else if (kind == W2_FX_BIG_CANNON) {
        shot->core.frame = 1 + (shot->w2.fx.age - 2) % 3;
    }
    return false;
}

/* 0x1d858 visits the centre tile first, then the surrounding 7x7 cells
 * in row order. A large footprint gets one roll, at its first occupied
 * cell. The hit test at 0x1d778 uses the unit centre in pixel space. */
static void splash(mobj_t *shot, ivec2_t at) {
    mobj_t *target = P_MobjById(shot->w2.fx.subject);
    bool    air    = shot->w2.fx.kind == W2_FX_CANNON && target && (target->traits & MF_FLY);
    mobj_t *grid[1 + 7 * 7 * 2] = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit == shot->target || unit->remove || unit->hp <= 0 || unit->type_id == MT_W2_EFFECT || (unit->traits & MF_NOBLOCKMAP)) {
            continue;
        }
        bool flying = (unit->traits & MF_FLY) != 0;
        if (flying && !air) {
            continue;
        }
        isize2_t foot = mobjinfo[unit->type_id].w2.footprint;
        ivec2_t  cell = fixed2_footprint_corner(fixed3_xy(unit->core.position), foot);
        int      x    = cell.x - at.x + 3;
        int      y    = cell.y - at.y + 3;
        if (x + foot.w <= 0 || x >= 7 || y + foot.h <= 0 || y >= 7) {
            continue;
        }
        bool centre = !flying && x <= 3 && x + foot.w > 3 && y <= 3 && y + foot.h > 3;
        int  index  = centre ? 0 : 1 + ((y < 0 ? 0 : y) * 7 + (x < 0 ? 0 : x)) * 2 + flying;
        if (!grid[index]) {
            grid[index] = unit;
        }
    }
    for (unsigned i = 0; i < sizeof(grid) / sizeof(*grid); ++i) {
        mobj_t *unit = grid[i];
        if (!unit || unit->remove || unit->hp <= 0) {
            continue;
        }
        int dx   = abs(unit->core.position.x / (FIXED_ONE / TILE_W) - shot->core.position.x / (FIXED_ONE / TILE_W));
        int dy   = abs(unit->core.position.y / (FIXED_ONE / TILE_H) - shot->core.position.y / (FIXED_ONE / TILE_H));
        int dist = dx > dy ? dx : dy;
        if (dist <= 42) {
            int power = dist < 23 ? shot->missile.damage : shot->missile.damage / 4;
            P_DamageMobj(unit, shot->target, w2_hit_damage(power, 0, W2_Armor(unit), W2_ROLL_HIT));
        }
    }
}

static void hit(mobj_t *shot, mobj_t *victim, int divisor) {
    if (!victim || victim->remove || victim->hp <= 0 ||
        (victim == shot->target && shot->w2.fx.kind != W2_FX_RUNE) ||
        (victim->traits & MF_NOBLOCKMAP) ||
        (mobjinfo[victim->type_id].w2.attributes & W2_INDESTRUCTIBLE)) return;
    int damage;
    if (shot->w2.cast.spell == W2_SPELL_BLIZZARD || shot->w2.cast.spell == W2_SPELL_DECAY)
        damage = W2_SyncRand() % 10;
    else if (shot->missile.damage) damage = shot->missile.damage;
    else {
        damage = w2_hit_damage(shot->w2.fx.basic, shot->w2.fx.piercing, W2_Armor(victim), W2_ROLL_HIT);
    }
    P_DamageMobj(victim, shot->target, damage / divisor);
}

/* spells and bouncing shots use the older radial wall effect */
static void hit_walls(mobj_t *shot, int range, int splash) {
    int  spell  = shot->w2.cast.spell;
    bool rolled = spell == W2_SPELL_BLIZZARD || spell == W2_SPELL_DECAY;
    if ((!range && shot->w2.fx.subject) || (spell && !rolled && !shot->missile.damage)) {
        return;
    }
    ivec2_t at    = fixed2_cell(fixed3_xy(shot->core.position));
    int     reach = range > 0 ? range - 1 : 0;
    for (int dx = -reach; dx <= reach; ++dx) {
        for (int dy = -reach; dy <= reach; ++dy) {
            ivec2_t cell = {at.x + dx, at.y + dy};
            if (!W2_WallAt(cell)) {
                continue;
            }
            int d = 0;
            while ((d + 1) * (d + 1) <= dx * dx + dy * dy) {
                ++d;
            }
            d = d ? d * splash : 1;
            int damage;
            if (rolled) {
                damage = (int)(W2_SyncRand() % 10);
            } else if (shot->missile.damage) {
                damage = shot->missile.damage;
            } else {
                int type = W2_WallRace(cell) == 1 ? MT_HUMAN_WALL : MT_ORC_WALL;
                damage = w2_hit_damage(shot->w2.fx.basic, shot->w2.fx.piercing, W2_Legacy() ? 0 : mobjinfo[type].w2.armor, W2_ROLL_HIT);
            }
            W2_HitWall(cell, damage / d);
        }
    }
}

static void impact(mobj_t *shot) {
    const w2_effect_t *def = &w2_effects[shot->w2.fx.kind];
    int kind = shot->w2.fx.kind;
    int sound = kind == W2_FX_ARROW ? 67 : kind == W2_FX_HAMMER || kind == W2_FX_DRAGON ||
        kind == W2_FX_FIREBALL || kind == W2_FX_BLIZZARD ? 64 :
        kind == W2_FX_ROCK || kind == W2_FX_BOLT || kind == W2_FX_CANNON || kind == W2_FX_BIG_CANNON ? 31 : 0;
    if (sound) {
        S_StartSoundAt(fixed3_xy(shot->core.position), sound);
    }
    if (shot->missile.duration > 0) {
        ivec2_t at = fixed2_cell(fixed3_xy(shot->core.position));
        if (def->range) {
            static const ivec2_t offsets[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            w2_strike_wall(at, shot->missile.damage);
            for (int i = 0; i < 4; ++i) {
                w2_strike_wall(ivec2_add(at, offsets[i]), shot->missile.damage / 4);
            }
            splash(shot, at);
        } else if (shot->w2.fx.subject) {
            P_DamageMobj(P_MobjById(shot->w2.fx.subject), shot->target, shot->missile.damage);
        } else {
            w2_strike_wall(at, shot->missile.damage);
        }
    } else {
        bool tile   = kind == W2_FX_LIGHTNING || kind == W2_FX_TOUCH || kind == W2_FX_DAEMON || kind == W2_FX_SUB || kind == W2_FX_TURTLE;
        int  range  = !W2_Legacy() && tile ? 1 : def->range;
        int  splash = !W2_Legacy() && kind == W2_FX_CANNON ? 3 : def->splash;
        if (!range) {
            hit(shot, P_MobjById(shot->w2.fx.subject), 1);
        } else {
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                if (th->function != P_MobjThinker) {
                    continue;
                }
                mobj_t *victim = (mobj_t *)th;
                if (victim->remove || victim->hp <= 0 || victim->type_id == MT_W2_EFFECT) {
                    continue;
                }
                const w2_stats_t *stats = &mobjinfo[victim->type_id].w2;
                if (!(shot->w2.fx.mask & (1 << stats->domain))) {
                    continue;
                }
                int distance = W2_Distance(shot, victim);
                if (distance < range) {
                    hit(shot, victim, distance ? distance * splash : 1);
                }
            }
        }
        hit_walls(shot, range, splash);
    }
    if (def->impact >= 0) {
        w2_spawn_effect(shot->target, def->impact, shot->core.position);
    }
}

void        A_W2_Effect(mobj_t *effect) {
    int kind = effect->w2.fx.kind;
    if (kind < 0 || kind >= W2_FX_COUNT) { P_RemoveMobj(effect); return; }
    const w2_effect_t *def = &w2_effects[kind];
    if (effect->missile.wait > 0) { --effect->missile.wait; pose(effect); return; }
    effect->traits |= MF_RENDERABLE;
    if (effect->w2.ttl && --effect->w2.ttl == 0) { P_RemoveMobj(effect); return; }
    ++effect->w2.fx.age;
    if (effect->missile.duration > 0 && def->speed) {
        pose(effect);
        effect->core.frame = 0;
        if (advance(effect, def)) {
            impact(effect);
            P_RemoveMobj(effect);
        }
        return;
    }
    if (effect->w2.cast.spell == W2_SPELL_VISION) {
        if (effect->w2.fx.age >= def->frames * def->sleep) effect->traits &= ~MF_RENDERABLE;
        pose(effect);
        return;
    }
    if (kind == W2_FX_RUNE) {
        if (effect->w2.fx.age % def->sleep) { pose(effect); return; }
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function == P_MobjThinker && unit->hp > 0 && !unit->remove &&
                !(unit->traits & (MF_FLY | MF_NOBLOCKMAP)) && W2_Distance(effect, unit) == 0) {
                impact(effect); P_RemoveMobj(effect); return;
            }
        }
        pose(effect);
        return;
    }
    if (kind == W2_FX_FLAME_SHIELD) {
        mobj_t *unit = P_MobjById(effect->w2.fx.subject);
        /* centre the shield on the container as in Stratagus. Keep the passenger
         * as the subject so the shield follows it again on disembarkation. */
        if (unit && unit->transport.boarded) {
            unit = P_MobjById(unit->transport.carrier);
        }
        if (!unit) {
            P_RemoveMobj(effect);
            return;
        }
        /* Authored 36-position circle in Stratagus MissileFlameShield. */
        static const ivec2_t orbit[] = {
            {0,32},{5,31},{10,30},{16,27},{20,24},{24,20},{27,15},{30,10},{31,5},
            {32,0},{31,-5},{30,-10},{27,-16},{24,-20},{20,-24},{15,-27},{10,-30},{5,-31},
            {0,-32},{-5,-31},{-10,-30},{-16,-27},{-20,-24},{-24,-20},{-27,-15},{-30,-10},{-31,-5},
            {-32,0},{-31,5},{-30,10},{-27,16},{-24,20},{-20,24},{-15,27},{-10,30},{-5,31},
        };
        int     phase  = effect->w2.ttl + effect->w2.fx.clock;
        ivec2_t offset = orbit[phase % 36];
        effect->core.position = fixed3_add(unit->core.position, fixed3_from_fixed2((fixed2_t){offset.x * FIXED_ONE / TILE_W, offset.y * FIXED_ONE / TILE_H}, FIXED_ONE / 4));
        if (!(phase & 7)) {
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *victim = (mobj_t *)th;
                if (th->function == P_MobjThinker && victim != unit && !(victim->traits & MF_NOBLOCKMAP) && W2_Distance(unit, victim) <= 1) {
                    P_DamageMobj(victim, effect->target, effect->missile.damage);
                }
            }
        }
        pose(effect);
        return;
    }
    if (kind == W2_FX_WHIRLWIND) {
        if ((effect->w2.ttl % RTS_TICRATE) / 10 == 0) impact(effect);
        if (effect->w2.ttl % 100 == 0) {
            ivec2_t cell = fixed2_cell(fixed3_xy(effect->core.position)), goal;
            do { goal = (ivec2_t){cell.x + (int)(W2_SyncRand() % 5) - 2, cell.y + (int)(W2_SyncRand() % 5) - 2}; }
            while (!L_Contains(&level, goal.x, goal.y));
            effect->w2.fx.end = fixed3_from_fixed2(fixed2_cell_center(goal), 0);
        }
        if (effect->w2.fx.age % 8 == 0) {
            fixed2_t delta = fixed2_sub(fixed3_xy(effect->w2.fx.end), fixed3_xy(effect->core.position));
            fixed_t distance = fixed2_length(delta);
            if (distance > 0) effect->core.position = fixed3_add_planar(effect->core.position,
                fixed3_planar_delta(fixed2_rescale(delta, distance, fixed_min(distance, 2 * FIXED_ONE / TILE_W))));
        }
        pose(effect);
        return;
    }
    if (kind == W2_FX_SMALL_FIRE || kind == W2_FX_BIG_FIRE) {
        mobj_t *building = P_MobjById(effect->w2.fx.subject);
        if (!building) { P_RemoveMobj(effect); return; }
        if (effect->w2.fx.age % (def->frames * def->sleep) == 0) {
            int next = fire_kind(building);
            if (next < 0) { building->w2.fire = 0; P_RemoveMobj(effect); return; }
            effect->w2.fx.kind = next;
            effect->w2.fx.age = 0;
        }
    } else if (def->speed) {
        fixed2_t delta = fixed2_sub(fixed3_xy(effect->w2.fx.end),
                                    fixed3_xy(effect->core.position));
        fixed_t distance = fixed2_length(delta);
        int speed = def->speed;
        if (!W2_Legacy()) {
            switch (kind) {
            case W2_FX_ARROW:  case W2_FX_AXE:                          speed = 32; break;
            case W2_FX_CANNON:                                          speed = 22; break;
            case W2_FX_TOUCH:  case W2_FX_DAEMON: case W2_FX_BIG_CANNON: speed = 16; break;
            default: break;
            }
        }
        fixed_t step = speed * FIXED_ONE / TILE_W;
        if (distance <= step) {
            effect->core.position = effect->w2.fx.end;
            if ((kind == W2_FX_LIGHTNING || kind == W2_FX_TOUCH || kind == W2_FX_BLIZZARD) &&
                ++effect->w2.fx.clock < def->frames) { pose(effect); return; }
            if (effect->w2.cast.spell == W2_SPELL_DEATH_COIL) {
                mobj_t *victim = P_MobjById(effect->w2.fx.subject);
                bool hostile = W2_Legacy() || W2_SpellEnemy(effect->target, victim);
                if (hostile && victim && (mobjinfo[victim->type_id].w2.attributes & W2_ORGANIC)) {
                    P_DamageMobj(victim, effect->target, effect->missile.damage);
                    if (effect->target && effect->target->hp > 0) {
                        effect->target->hp += effect->missile.damage;
                        if (effect->target->hp > effect->target->max_hp) effect->target->hp = effect->target->max_hp;
                    }
                }
                P_RemoveMobj(effect); return;
            }
            impact(effect);
            if (effect->w2.fx.bounces > 1 && distance > 0) {
                --effect->w2.fx.bounces;
                /* Stratagus bounce advances (tile width + height) * 3 / 4. */
                effect->w2.fx.end = fixed3_add_planar(effect->w2.fx.end,
                    fixed3_planar_delta(fixed2_rescale(delta, distance, FIXED_LIT(1.5))));
            } else { P_RemoveMobj(effect); return; }
        } else {
            effect->core.momentum = fixed3_planar_delta(fixed2_rescale(delta, distance, step));
            effect->core.position = fixed3_add_planar(effect->core.position, effect->core.momentum);
        }
    } else if (effect->w2.fx.age >= def->frames * def->sleep) {
        if (kind == W2_FX_DECAY) impact(effect);
        P_RemoveMobj(effect);
        return;
    }
    pose(effect);
}
