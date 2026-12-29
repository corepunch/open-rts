#include "sc_local.h"
/* StarCraft combat on the engine's weapon model: weapons.dat rows become
 * weapondef_t, every hit goes through damage types, armor and shields, and
 * casters keep energy, which pays for their spells. Rates are OpenBW's, in
 * 1/256 points per 24 Hz frame. */
enum {
    SC_UPGRADE_PLASMA_SHIELDS = 15,
    /* Brood War caster-energy upgrades. */
    SC_UPGRADE_ANABOLIC_SYNTHESIS = 47,  /* Ultralisk speed       */
    SC_UPGRADE_CHITINOUS_PLATING  = 48,  /* Ultralisk +2 armor    */
    SC_UPGRADE_ARGUS_JEWEL        = 49,  /* Corsair +50 energy    */
    SC_UPGRADE_ARGUS_TALISMAN     = 50,  /* Dark Archon +50 energy */
    SC_UPGRADE_CADUCEUS_REACTOR   = 51,  /* Medic +50 energy      */
    SC_HP_REGEN = 4, SC_BURN_DAMAGE = 20, SC_SHIELD_REGEN = 7, SC_ENERGY_REGEN = 8, SC_CLOAK_DRAIN = 13,
    SC_START_ENERGY = 50 << 8, SC_MAX_ENERGY = 200 << 8, SC_REACTOR_ENERGY = 50 << 8,
    /* An interceptor strikes once a pass; weapons.dat's cooldown of 1 is
     * its attack script's repeat, so this engine times a pass instead. */
    SC_INTERCEPTOR_PASS = 30,
    SC_REAVER_COOLDOWN = 60, /* Retail Reaver: a scarab every 60 frames. */
    /* Corrosive Acid (Devourer attack): weapons.dat rows 46 (base) and 47 (upgraded). */
    SC_WEAPON_ACID_SPORE = 46,
};
/* The native recharge order accepts completed, damaged Protoss mobile units
 * owned by the battery's player, excluding Interceptors and Scarabs. */
enum { SC_BATTERY_RATE = 5 << 8 };

const sc_weapon_t *sc_weapon(int id) {
    return id >= 0 && id < SC_WEAPONS && sc_weapons[id].name ? &sc_weapons[id] : NULL;
}

/* Attack scripts that strike twice for one cooldown (two attackmelee in
 * ZealotGndAttkRpt; the Firebat's flames). Brood War's units.dat records max
 * ground hits 2 for these; the classic DAT has no such column, and
 * weapons.dat's damage factor already gives the Goliath and Scout 2 air hits. */
static const mobjtype_id_t strikes_twice[] = {MT_FIREBAT, MT_ZEALOT, 10 + 1 /* Gui Montag */, 77 + 1 /* Fenix */};
static const struct { uint8_t frame, shift; } volley[]={{1,24},{3,52},{4,80}};

/* Resolve fields after all units have moved, before the usual sight update. */
void G_ClockEnd(int64_t before, int64_t clock) {
    if (sc_tic_frames()) sc_cloak_fields();
    if (clock != before && (clock & 3) == 0) P_UpdateSight();
}
static int frames_ms(int frames) { return (frames * 1000 + 23) / 24; }
static bool sc_type(const mobj_t *mo) { return sc_unit(mo) != NULL; }
enum { HERO_RAYNOR_VULTURE = 20, HERO_HUNTER_KILLER = 54, HERO_DEVOURING_ONE = 55, HERO_YGGDRASILL = 58,
       HERO_FENIX_ZEALOT = 78, HERO_MOJO = 81 };


static weapondef_t weapon(int id, uint8_t targets) {
    const sc_weapon_t *w = sc_weapon(id);
    if (!w || !w->damage) return (weapondef_t){0};
    uint8_t splash = w->explosion == SC_EXPLOSION_RADIAL ? SPLASH_RADIAL :
                     w->explosion == SC_EXPLOSION_ENEMY ? SPLASH_ENEMY :
                     w->explosion == SC_EXPLOSION_AIR ? SPLASH_AIR : SPLASH_NONE;
    return (weapondef_t){.range = FIXED_FROM_INT((w->max_range + 31) / 32), .min_range = SC_PIXELS(w->min_range),
        .damage = w->damage, .cooldown_ms = frames_ms(w->cooldown), .targets = targets, .hits = (uint8_t)w->factor,
        .splash = splash, .radius = {SC_PIXELS(w->splash[0]), SC_PIXELS(w->splash[1]), SC_PIXELS(w->splash[2])},
        /* OpenBW: a bouncing bullet strikes three targets in all. */
        .bounces = w->behavior == SC_BEHAVIOR_BOUNCE ? 2 : 0, .native_id = (uint16_t)id};
}

void sc_unit_weapons(int type, mobjtype_t *out) {
    const sc_unit_t *u = &sc_units[type - 1];
    /* Goliaths, tanks and turrets fire from their subunit; Carriers and
     * Reavers with what their hangar launches. */
    uint16_t child = sc_hangar_type((uint16_t)type);
    if (child && child != MT_NUCLEAR_MISSILE) u = &sc_units[child - 1];
    else if (!sc_weapon(u->ground_weapon) && !sc_weapon(u->air_weapon) && u->subunit < SC_TYPES)
        u = &sc_units[u->subunit];
    weapondef_t ground = weapon(u->ground_weapon, MOBJ_TARGET_GROUND), air = weapon(u->air_weapon, MOBJ_TARGET_AIR);
    out->air_attack = (weapondef_t){0};
    if (ground.damage && u->ground_weapon == u->air_weapon) {
        out->attack = ground;
        out->attack.targets = MOBJ_TARGET_GROUND | MOBJ_TARGET_AIR;
    } else if (ground.damage) {
        out->attack = ground;
        out->air_attack = air;
    } else out->attack = air;
    for (unsigned i = 0; i < sizeof(strikes_twice) / sizeof(*strikes_twice); i++)
        if (type == (int)strikes_twice[i]) out->attack.hits = 2;
    /* Both launchers reach 8 cells. The Carrier's four hits are its first
     * four interceptors, for the AI's strength, and it relaunches as often as
     * an interceptor passes. A scarab strikes on contact. */
    if (child == MT_INTERCEPTOR) {
        out->attack.range = FIXED_FROM_INT(8);
        out->attack.hits = 4;
        out->attack.cooldown_ms = frames_ms(SC_INTERCEPTOR_PASS);
    } else if (child == MT_SCARAB) {
        out->attack.range = FIXED_FROM_INT(8);
        out->attack.cooldown_ms = frames_ms(SC_REAVER_COOLDOWN);
    } else if (type == MT_SCARAB) out->attack.range = FIXED_ONE;
    else if (type == MT_INTERCEPTOR) out->attack.cooldown_ms = frames_ms(SC_INTERCEPTOR_PASS);
    if (sc_units[type - 1].flags & SC_UNIT_PERMANENT_CLOAK) out->traits |= MF_CLOAKED;
}


/* Shields and energy take their spawn values on first use. */
void sc_start(mobj_t *mo) {
    if (!sc_type(mo) || (mo->sc.flags & SC_STARTED)) return;
    const sc_unit_t *u = &sc_units[mo->type_id - 1];
    mo->sc.flags |= SC_STARTED;
    mo->sc.shields = u->shields << 8;
    mo->sc.energy = (u->flags & SC_UNIT_SPELLCASTER) ? SC_START_ENERGY : 0;
    /* OpenBW create_unit: every Vulture carries three Spider Mines. */
    if (mo->type_id == MT_VULTURE || mo->type_id == HERO_RAYNOR_VULTURE) mo->sc.hangar = 3;
}

void sc_initial_hp(mobj_t *mo, unsigned percent) {
    int64_t max = (int64_t)mo->max_hp * 256;
    if (max <= 0) { mo->hp = 0; mo->sc.wound = 0; return; }
    int64_t hp = max * percent / 100;
    if (hp > max) hp = max;
    if (hp < 1) hp = 1;
    mo->hp = (int)((hp + 255) / 256);
    mo->sc.wound = (uint8_t)((int64_t)mo->hp * 256 - hp);
}

void sc_initial_vitals(mobj_t *mo, unsigned valid, unsigned shields, unsigned energy) {
    if (!(valid & (4 | 8))) return;
    const sc_unit_t *type = sc_unit(mo);
    if (!type) return;
    sc_start(mo);
    if ((valid & 4) && type->shields) {
        if (shields > 100) shields = 100;
        mo->sc.shields = (type->shields * (int)shields / 100) << 8;
    }
    if (valid & 8) {
        if (energy > 100) energy = 100;
        mo->sc.energy = sc_max_energy(mo) * (int)energy / 100;
    }
}

int sc_shields(const mobj_t *mo) {
    if (!sc_type(mo)) return 0;
    return (mo->sc.flags & SC_STARTED ? mo->sc.shields : sc_units[mo->type_id - 1].shields << 8) >> 8;
}
int sc_energy(const mobj_t *mo) {
    if (!sc_type(mo) || !(sc_units[mo->type_id - 1].flags & SC_UNIT_SPELLCASTER)) return 0;
    return (mo->sc.flags & SC_STARTED ? mo->sc.energy : SC_START_ENERGY) >> 8;
}

/* Each caster's reactor upgrade (upgrades.dat) adds 50 to its 200. */
static const struct { mobjtype_id_t type; int upgrade; } reactors[] = {
    {MT_SCIENCE_VESSEL, 19}, {MT_GHOST, 21}, {MT_WRAITH, 22}, {MT_BATTLECRUISER, 23}, {MT_QUEEN, 31},
    {MT_DEFILER, 32}, {MT_HIGH_TEMPLAR, 40}, {MT_ARBITER, 44},
    /* Brood War casters. */
    {MT_CORSAIR, SC_UPGRADE_ARGUS_JEWEL}, {MT_DARK_ARCHON, SC_UPGRADE_ARGUS_TALISMAN},
    {MT_MEDIC, SC_UPGRADE_CADUCEUS_REACTOR},
};
int sc_max_energy(const mobj_t *mo) {
    const sc_unit_t *unit=sc_unit(mo);
    if(unit&&(unit->flags&SC_UNIT_HERO))
        return SC_MAX_ENERGY+SC_REACTOR_ENERGY;
    for (unsigned i = 0; i < sizeof(reactors) / sizeof(*reactors); i++)
        if (mo->type_id == reactors[i].type && sc_upgrade_level(mo->owner, reactors[i].upgrade))
            return SC_MAX_ENERGY + SC_REACTOR_ENERGY;
    return SC_MAX_ENERGY;
}

/* ── speed, cooldown and sight upgrades (OpenBW update_unit_speed_upgrades) ── */

static bool speed_upgraded(const mobj_t *mo) {
    int upgrade = -1;
    switch (mo->type_id) {
    case MT_VULTURE: case HERO_RAYNOR_VULTURE: upgrade = 17; break; /* Ion Thrusters */
    case MT_OVERLORD: upgrade = 26; break;                         /* Pneumatized Carapace */
    case MT_ZERGLING: upgrade = 27; break;                         /* Metabolic Boost */
    case MT_HYDRALISK: upgrade = 29; break;                        /* Muscular Augments */
    case MT_ZEALOT: upgrade = 34; break;                           /* Leg Enhancements */
    case MT_SCOUT: upgrade = 42; break;                            /* Gravitic Thrusters */
    case MT_SHUTTLE: upgrade = 37; break;                          /* Gravitic Drive */
    case MT_OBSERVER: upgrade = 39; break;                         /* Gravitic Boosters */
    case MT_ULTRALISK: upgrade = SC_UPGRADE_ANABOLIC_SYNTHESIS; break; /* Anabolic Synthesis (BW) */
    case HERO_HUNTER_KILLER: case HERO_YGGDRASILL: case HERO_FENIX_ZEALOT: case HERO_MOJO: return true;
    }
    return upgrade >= 0 && sc_upgrade_level(mo->owner, upgrade);
}
static bool cooldown_upgraded(const mobj_t *mo) {
    return mo->type_id == HERO_DEVOURING_ONE || (mo->type_id == MT_ZERGLING && sc_upgrade_level(mo->owner, 28));
}
/* Stim Packs and a speed upgrade each count one up, Ensnare one down. */
static int speed_mod(const mobj_t *mo, bool upgraded) {
    return (mo->sc.timers[SC_TIMER_STIM] > 0) + upgraded - (mo->sc.timers[SC_TIMER_ENSNARE] > 0);
}
/* Top speed after Stim Packs, upgrades and Ensnare: half when slowed; when
 * hastened half again, at least 3 1/3 pixels a frame, or a Scout's 6 2/3. */
fixed_t sc_unit_speed(const mobj_t *mo) {
    fixed_t speed = mo->info->speed;
    int mod = speed_mod(mo, speed_upgraded(mo));
    if (mod < 0) return speed / 2;
    if (mod == 0) return speed;
    if (mo->type_id == MT_SCOUT) return SC_PIXELS(20 * 24) / 3;
    speed += speed / 2;
    return speed < SC_PIXELS(10 * 24) / 3 ? SC_PIXELS(10 * 24) / 3 : speed;
}
/* Corrosive Acid (OpenBW add_acid_spore, update_unit_values): the count is
 * the number of live spores; a tenth hit renews the one nearest to expiring. */
int sc_acid_spores(const mobj_t *unit) {
    int count = 0;
    for (int i = 0; i < SC_ACID_SPORES; i++) count += unit->sc.acid[i] != 0;
    return count;
}
void sc_add_acid_spore(mobj_t *unit) {
    uint8_t *best = unit->sc.acid;
    for (int i = 1; i < SC_ACID_SPORES; i++) if (unit->sc.acid[i] < *best) best = &unit->sc.acid[i];
    *best = SC_ACID_FRAMES;
}
void sc_acid_tick(mobj_t *unit, int frames) {
    for (int i = 0; i < SC_ACID_SPORES; i++)
        if (unit->sc.acid[i]) unit->sc.acid[i] = unit->sc.acid[i] > frames ? (uint8_t)(unit->sc.acid[i] - frames) : 0;
}
/* OpenBW get_modified_weapon_cooldown on whole frames, in its order: acid
 * spores add an eighth (at least 3) each, Stim Packs and a cooldown upgrade
 * halve, Ensnare adds a quarter (the three net out as one step), then the
 * result is kept to 5..250 frames. */
int sc_modified_cooldown_frames(const mobj_t *unit, int frames) {
    int spores = sc_acid_spores(unit);
    if (spores) frames += (frames / 8 > 3 ? frames / 8 : 3) * spores;
    int mod = speed_mod(unit, cooldown_upgraded(unit));
    if (mod > 0) frames /= 2;
    if (mod < 0) frames += frames / 4;
    return frames > 250 ? 250 : frames < 5 ? 5 : frames;
}
/* The cooldown a shot sets (OpenBW attack_unit_fire_weapon and
 * try_attack_something): the modified cooldown plus the shared LCG's
 * (roll & 3) - 1, which is added after the clamp. An interceptor's pass and
 * a Carrier's relaunch are this engine's own timings, not a weapon row,
 * and stay as set. */
int G_WeaponCooldown(const mobj_t *unit, const weapondef_t *weapon, int cooldown_ms) {
    (void)weapon;
    if (!sc_type(unit) || unit->type_id == MT_INTERCEPTOR || sc_hangar_type(unit->type_id) == MT_INTERCEPTOR) return cooldown_ms;
    int frames = sc_modified_cooldown_frames(unit, (cooldown_ms * 24 + 500) / 1000) + (int)(sc_random() & 3) - 1;
    return frames_ms(frames);
}
/* Ocular Implants, Antennae, Sensor Array and Apial Sensors: 11 cells.
 * A unit aboard a flying transport sees nothing of its own. */
bool G_SightRadius(const mobj_t *actor, int *radius) {
    if (!sc_type(actor)) return true;
    if (actor->sc.flags & SC_LOADED) {
        const mobj_t *carrier = P_MobjById(actor->sc.parent);
        if (!carrier || !(sc_units[carrier->type_id - 1].flags & SC_UNIT_BUILDING)) return false;
    }
    static const struct { mobjtype_id_t type; int upgrade; } eyes[] = {
        {MT_GHOST, 20}, {MT_OVERLORD, 25}, {MT_OBSERVER, 38}, {MT_SCOUT, 41},
    };
    for (unsigned i = 0; i < sizeof(eyes) / sizeof(*eyes); i++)
        if (actor->type_id == eyes[i].type && sc_upgrade_level(actor->owner, eyes[i].upgrade)) *radius = 11;
    return true;
}

/* Percent damage by SC_DAMAGE_* and target SC_SIZE_*. */
static const uint8_t type_factor[5][4] = {
    {100, 100, 100, 100}, {100, 50, 75, 100}, {100, 100, 50, 25}, {100, 100, 100, 100}, {100, 100, 100, 100},
};

/* OpenBW: shields take the hit first, less Plasma Shields and whatever the
 * damage type; what passes them loses armor and is scaled by damage type
 * against size, at least half a point. Hit points keep the fraction. */
static int take(mobj_t *target, int type, int dealt) {
    const sc_unit_t *t = &sc_units[target->type_id - 1];
    if (target->sc.shields > 0) {
        int hit = dealt - (sc_upgrade_level(target->owner, SC_UPGRADE_PLASMA_SHIELDS) << 8);
        if (hit < 0) hit = 0;
        if (hit <= target->sc.shields) { target->sc.shields -= hit; return 0; }
        dealt = hit - target->sc.shields;
        target->sc.shields = 0;
    }
    if (type != SC_DAMAGE_IGNORE_ARMOR) {
        int armor = t->armor + sc_upgrade_level(target->owner, t->armor_upgrade);
        /* Chitinous Plating (BW): adds 2 armor to Ultralisks on top of Zerg Carapace. */
        if (target->type_id == MT_ULTRALISK)
            armor += 2 * sc_upgrade_level(target->owner, SC_UPGRADE_CHITINOUS_PLATING);
        dealt -= armor << 8;
    }
    dealt = dealt * type_factor[type][t->size & 3] / 100;
    if (dealt < 128) dealt = 128;
    dealt += target->sc.wound;
    target->sc.wound = (uint8_t)(dealt & 255);
    return dealt >> 8;
}

/* The weapon's base damage plus its upgrade bonus, split for splash and
 * bounces, in 1/256 points. */
static int base_damage(int owner, const sc_weapon_t *w, int damage, int divisor) {
    if (w) damage += w->bonus * sc_upgrade_level(owner, w->upgrade);
    return (damage << 8) / divisor;
}

int sc_hit(int owner, const sc_weapon_t *w, mobj_t *target, int damage, int divisor) {
    if (!sc_type(target) || (target->sc.flags & SC_INVINCIBLE) || target->sc.timers[SC_TIMER_STASIS]) return 0;
    sc_start(target);
    return take(target, w && w->type < 5 ? w->type : SC_DAMAGE_NORMAL, base_damage(owner, w, damage, divisor));
}

static int hit_damage(const mobj_t *attacker, const weapondef_t *def, mobj_t *target, int damage, int divisor) {
    if (!sc_type(attacker) || !sc_type(target)) return damage / divisor;
    if ((target->sc.flags & SC_INVINCIBLE) || target->sc.timers[SC_TIMER_STASIS]) return 0;
    sc_start(target);
    /* Height advantage: a ground unit attacking a ground target on higher terrain
     * misses ~47% of the time (same roll as weapon_misses for ranged weapons).
     * Air units ignore height; dark swarm and cover terrain do not apply to melee. */
    if (!(attacker->traits & MF_FLY) && !(target->traits & MF_FLY)) {
        unsigned src = sc_terrain_flags(fixed3_xy(attacker->core.position));
        unsigned dst = sc_terrain_flags(fixed3_xy(target->core.position));
        int src_h = (src & SC_TERRAIN_HIGH) ? 2 : (src & SC_TERRAIN_MIDDLE) ? 1 : 0;
        int dst_h = (dst & SC_TERRAIN_HIGH) ? 2 : (dst & SC_TERRAIN_MIDDLE) ? 1 : 0;
        if (dst_h > src_h && (sc_random() & 255) <= 119) return 0;
    }
    const sc_weapon_t *w = sc_weapon(def->native_id);
    int dealt = sc_projectile_spell_hit(attacker, target, base_damage(attacker->owner, w, damage, divisor));
    int hp = dealt > 0 ? take(target, w && w->type < 5 ? w->type : SC_DAMAGE_NORMAL, dealt) : 0;
    if (dealt > 0) hp += sc_acid_spores(target); /* +1 HP per active spore, bypasses armor */
    return hp;
}

bool sc_projectile_weapon(int id) {
    const sc_weapon_t *w=sc_weapon(id);
    return w&&w->damage>0&&(w->behavior==0||w->behavior==1||w->behavior==SC_BEHAVIOR_BOUNCE)&&
        w->explosion==1&&w->movement==1&&w->speed>0&&w->acceleration>0;
}


static bool weapon_misses(const mobj_t *source,const mobj_t *target) {
    unsigned src=sc_terrain_flags(fixed3_xy(source->core.position));
    unsigned dst=sc_terrain_flags(fixed3_xy(target->core.position));
    int chance=0;
    if(!(target->traits&MF_FLY)) {
        if(sc_dark_swarm_protects(target))chance=255;
        else if(dst&SC_TERRAIN_COVER)chance=119;
        int source_height=(src&SC_TERRAIN_HIGH)?2:(src&SC_TERRAIN_MIDDLE)?1:0;
        int target_height=(dst&SC_TERRAIN_HIGH)?2:(dst&SC_TERRAIN_MIDDLE)?1:0;
        if(!(source->traits&MF_FLY)&&target_height>source_height&&chance<119)chance=119;
    }
    return (sc_random()&255)<=(unsigned)chance;
}

/* The damage of an appear-on-target bullet, dealt when its Death script
 * reaches domissiledmg (OpenBW bullet_hit). The bullet is the shot mobj: its
 * owner, allegiance and hallucination flag were taken when it was fired, its
 * source and target are cleared if either unit is removed first (as OpenBW's
 * remove_target_references does), and upgrades are read now. A source that
 * is gone still gets the damage, credited to the bullet's player. */
static void shot_hit(mobj_t *shot,const sc_weapon_t *w,mobj_t *target,int divisor) {
    if(!sc_type(target)||target->remove||target->hp<=0||
       (target->sc.flags&SC_INVINCIBLE)||target->sc.timers[SC_TIMER_STASIS])return;
    mobj_t *by=shot->target?shot->target:shot;
    sc_start(target);
    int dealt=sc_projectile_spell_hit(shot,target,base_damage(shot->owner,w,w->damage,divisor));
    int damage=dealt>0?take(target,w->type<5?w->type:SC_DAMAGE_NORMAL,dealt):0;
    if(dealt>0)damage+=sc_acid_spores(target); /* +1 HP per active spore, bypasses armor */
    if(shot->sc.projectile.weapon==SC_WEAPON_ACID_SPORE||shot->sc.projectile.weapon==SC_WEAPON_ACID_SPORE+1)
        sc_add_acid_spore(target); /* Corrosive Acid: apply a spore on each hit */
    if(damage>0)P_DamageMobj(target,by,damage);
    else if(shot->target)P_ProvokeMobj(target,by);
}

/* OpenBW fire_weapon: clip the line from the target's shrunken inner box
 * centre toward the shooter, then place an appear-at-target bullet there. */
static fixed2_t immediate_position(const mobj_t *source,const mobj_t *target) {
    irect_t box=sc_unit(target)->bounds;
    ivec2_t unit={target->core.position.x/SC_PIXELS(1),target->core.position.y/SC_PIXELS(1)};
    int left=unit.x+box.x,top=unit.y+box.y,right=left+box.w-1,bottom=top+box.h-1;
    int mx=(right-left)/4,my=(bottom-top)/4;
    left+=mx;right-=mx;top+=my;bottom-=my;
    ivec2_t from={left+(right-left)/2,top+(bottom-top)/2};
    ivec2_t to={source->core.position.x/SC_PIXELS(1),source->core.position.y/SC_PIXELS(1)};
    for(;;) {
        int flags=(to.y<top?8:0)|(to.y>bottom?4:0)|(to.x>right?2:0)|(to.x<left?1:0);
        if(!flags)break;
        if(flags&8)to=(ivec2_t){from.x+(int)((int64_t)(top-from.y)*(to.x-from.x)/(to.y-from.y)),top};
        else if(flags&4)to=(ivec2_t){from.x+(int)((int64_t)(bottom-from.y)*(to.x-from.x)/(to.y-from.y)),bottom};
        else if(flags&2)to=(ivec2_t){right,from.y+(int)((int64_t)(right-from.x)*(to.y-from.y)/(to.x-from.x))};
        else to=(ivec2_t){left,from.y+(int)((int64_t)(left-from.x)*(to.y-from.y)/(to.x-from.x))};
    }
    return (fixed2_t){SC_PIXELS(to.x),SC_PIXELS(to.y)};
}

static bool projectile_visible_at_fire(const mobj_t *source,const mobj_t *target,int weapon) {
    int range=sc_projectile_hidden_range(weapon);
    if(range<0)return true;
    fixed2_t impact=immediate_position(source,target);
    fixed2_t delta=fixed2_sub(impact,fixed3_xy(source->core.position));
    /* OpenBW measures in 1/256 pixels, then truncates the length. */
    int scale=SC_PIXELS(1)/256;
    return sc_distance_xy(SDL_abs(delta.x)/scale,SDL_abs(delta.y)/scale)/256>range;
}

/* OpenBW weapon_can_target_unit for a unit the bullet's splash reaches:
 * weapons.dat target flags (air 1, ground 2, mechanical 4, organic 8, not a
 * building 0x10, not robotic 0x20, organic or mechanical 0x80). */
static bool splash_can_hit(const sc_weapon_t *w,const mobj_t *victim) {
    const sc_unit_t *type=sc_unit(victim);
    if(!type||(victim->sc.flags&SC_INVINCIBLE))return false;
    unsigned f=w->targets;
    if(!(f&((victim->traits&MF_FLY)?1u:2u)))return false;
    if((f&4)&&!(type->flags&SC_UNIT_MECHANICAL))return false;
    if((f&8)&&!(type->flags&SC_UNIT_ORGANIC))return false;
    if((f&0x10)&&(type->flags&SC_UNIT_BUILDING))return false;
    if((f&0x20)&&(type->flags&SC_UNIT_ROBOTIC))return false;
    if((f&0x80)&&!(type->flags&(SC_UNIT_MECHANICAL|SC_UNIT_ORGANIC)))return false;
    return true;
}

/* domissiledmg of a pending bullet: single-target weapons hit the target the
 * bullet still has unless the roll missed; splash weapons are OpenBW
 * bullet_deal_splash_damage around where the bullet appeared: not the
 * bullet's source, an enemy splash spares units of the bullet's own player
 * (but not the bullet's target), every unit the weapon can target whose box
 * lies within the outer radius takes the full damage inside the inner
 * radius, and, unless it is burrowed, a half inside the medium and a quarter
 * inside the outer. The shot is spent. */
static void finish_pending_hit(mobj_t *shot) {
    sc_projectile_t *p=&shot->sc.projectile;
    const sc_weapon_t *w=sc_weapon(p->weapon);
    mobj_t *source=shot->target,*target=shot->attack.target;
    if(shot->remove||!p->pending)return;
    int visual=sc_projectile_death_state(p->weapon);
    p->pending=false;
    int tech=sc_weapon_spell(w);
    if(tech)sc_spell_impact(shot,tech);
    else if(w&&w->explosion==1) {
        if(!p->missed&&target)shot_hit(shot,w,target,1);
    } else if(w) {
        fixed2_t at=fixed3_xy(shot->core.position);
        for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
            mobj_t *victim=(mobj_t *)th;
            if(th->function!=P_MobjThinker||victim==source||victim->remove||victim->hp<=0||
               (victim->traits&(MF_NOBLOCKMAP|MF_MISSILE))||!splash_can_hit(w,victim)||
               (w->explosion==SC_EXPLOSION_ENEMY&&victim->owner==shot->owner&&victim!=target))continue;
            int d=sc_point_distance(victim,at);
            int divisor=d<=w->splash[0]?1:(victim->sc.flags&SC_BURROWED)?0:d<=w->splash[1]?2:d<=w->splash[2]?4:0;
            if(divisor)shot_hit(shot,w,victim,divisor);
        }
    }
    p->weapon=-1;
    /* The compiled Death picture started with the native Death cursor. Keep
     * its current frame: restarting here would erase the windup before hit. */
    if(visual<=0)P_SetMobjState(shot,S_NULL);
}

void sc_projectile_script_hit(mobj_t *shot) {
    if(shot&&shot->type_id==MT_SC_PROJECTILE)finish_pending_hit(shot);
}

/* Runs a made pending bullet's Death script. A script that ended without
 * reaching domissiledmg still deals the hit. */
static void finish_unsignaled_hit(mobj_t *shot) {
    if(!shot->sc.script.active)finish_pending_hit(shot);
}

/* During the windup each compiled pose corresponds to one wait of the
 * running Death script. Let that cursor advance both the pose and the hit.
 * The ordinary state clock takes over for the remaining poses after impact. */
static void pending_pose(mobj_t *shot,int state) {
    if(P_SetMobjState(shot,state)&&shot->sc.projectile.pending)shot->core.tics=-1;
}

static void start_pending_death(mobj_t *shot) {
    /* Frame-zero damage can retire the weapon before script_begin returns. */
    int weapon=shot->sc.projectile.weapon;
    int visual=sc_projectile_death_state(weapon);
    sc_script_begin(shot,sc_weapon_script[weapon],SC_ANIM_DEATH);
    finish_unsignaled_hit(shot);
    if(visual>0&&!shot->remove)pending_pose(shot,visual);
}

/* OpenBW fire_weapon for a bullet that appears on its attacker (types 5 and
 * 6): the attacker's position moved forward_offset along its heading (an
 * attkshiftproj shift replaces it) and upward_offset up. */
static fixed2_t source_position(const mobj_t *source,const sc_weapon_t *w,int shift) {
    fixed2_t heading;angle_to_screen_vector_fixed(source->core.angle,&heading.x,&heading.y);
    fixed2_t at=fixed2_add(fixed3_xy(source->core.position),fixed2_scale(heading,SC_PIXELS(shift?shift:w->forward)));
    return fixed2_add(at,(fixed2_t){0,-SC_PIXELS(w->upward)});
}

/* The unit a bullet credits (OpenBW initialize_bullet): a Scarab's is the
 * Reaver that launched it. */
static mobj_t *bullet_owner(mobj_t *source) {
    return source->type_id==MT_SCARAB?P_MobjById(source->sc.parent):source;
}

/* OpenBW create_bullet and initialize_bullet for a type 5 or 6 weapon, with
 * no miss roll (only flying and appear-at-target bullets roll): the bullet
 * is made at position at, owned by the player of source, aimed at target, and
 * its Death script starts on this frame. */
static mobj_t *make_source_bullet(mobj_t *source,mobj_t *shot,mobj_t *target,fixed2_t at) {
    sc_projectile_t *p=&shot->sc.projectile;
    shot->core.position=fixed3_from_fixed2(at,source->core.position.z);
    shot->owner=source->owner;shot->team=source->team;shot->allegiance=source->allegiance;
    shot->core.angle=source->core.angle;
    shot->target=bullet_owner(source);shot->attack.target=target;
    shot->sc.flags=source->sc.flags&SC_HALLUCINATION;
    p->delay=0;
    /* The three shifted shots share one flame image on the attacker. */
    if(p->shift==volley[0].shift) {
        sc_script_first_frame(source,sc_fire_overlay_script,SC_ANIM_INIT);
        sc_spawn_oriented_visual(source->core.position,sc_fire_overlay_state,source->core.angle);
    }
    start_pending_death(shot);
    return shot;
}

/* A pending bullet runs its Death script on the frame it is made (OpenBW
 * runs Init and starts Death in that same frame); script frame k then runs on
 * the k-th 24 Hz frame after that tick, and its first tick is the making
 * tick's own. A shot that waits for its attacker's script (delay) is made on
 * the delay-th such frame, from the attacker as it is then: a dead,
 * disabled or target-less attacker makes nothing (OpenBW attack_with
 * returns without an order target, a dead unit's script has left its attack
 * animation, and create_bullet refuses a unit that cannot attack). */
static void pending_tick(mobj_t *shot,int frames) {
    sc_projectile_t *p=&shot->sc.projectile;
    if(!shot->missile.age){shot->missile.age=1;return;}
    if(p->delay>0) {
        if((p->delay=(uint8_t)(p->delay>frames?p->delay-frames:0))>0)return;
        mobj_t *source=shot->target,*target=source?source->attack.target:NULL;
        const sc_weapon_t *w=sc_weapon(p->weapon);
        if(!w||!source||source->remove||source->hp<=0||sc_disabled(source)||!target||target->remove||target->hp<=0)
            {P_RemoveMobj(shot);return;}
        make_source_bullet(source,shot,target,source_position(source,w,p->shift));
        return;
    }
    if(!frames)return;
    bool advance=shot->sc.script.wait==0&&shot->core.state_id>0&&sc_projectile_death_state(p->weapon)>0;
    sc_script_tick(shot,frames);
    finish_unsignaled_hit(shot);
    if(advance&&!shot->remove)pending_pose(shot,states[shot->core.state_id].nextstate);
}

static void immediate_fire(mobj_t *source,const weapondef_t *def,mobj_t *target) {
    for(int i=0;i<(def->hits?def->hits:1);i++) {
        bool missed=weapon_misses(source,target);
        fixed2_t at=immediate_position(source,target);
        if(missed) {
            fixed2_t heading;angle_to_screen_vector_fixed(source->core.angle,&heading.x,&heading.y);
            at=fixed2_sub(at,fixed2_scale(heading,SC_PIXELS(30)));
        }
        mobj_t *shot=P_SpawnMobj(fixed3_from_fixed2(at,source->core.position.z),MT_SC_PROJECTILE);
        if(!shot)continue;
        if(sc_projectile_death_state(def->native_id)&&projectile_visible_at_fire(source,target,def->native_id))
            shot->traits|=MF_RENDERABLE;
        shot->owner=source->owner;shot->team=source->team;shot->allegiance=source->allegiance;
        shot->target=source;shot->attack.target=target;shot->core.angle=source->core.angle;
        shot->sc.flags=source->sc.flags&SC_HALLUCINATION;
        shot->sc.projectile=(sc_projectile_t){.weapon=def->native_id,.missed=missed,.pending=true};
        start_pending_death(shot);
    }
}

/* The shots a Firebat's attack script makes, in script frames after it
 * starts and the pixels forward each attkshiftproj moves them: GndAttkInit
 * and GndAttkRpt of the Firebat and Gui Montag, and the wall Flame Traps'
 * attack, all play attkshiftproj 24, wait 2, attkshiftproj 52, wait 1,
 * attkshiftproj 80 after one frame (test_flames reads this from iscript.bin). */
/* Weapons of those units: Flame Thrower, its hero and wall trap rows. */
static bool volley_weapon(int id) { return id==25||id==26||id==98; }

/* A bullet of weapon def that appears on its attacker (types 5 and 6),
 * either now (a delay of 0) or when its attacker's script makes it. */
mobj_t *sc_source_bullet(mobj_t *source,int weapon,mobj_t *target,int delay,int shift) {
    const sc_weapon_t *w=sc_weapon(weapon);
    if(!source||!w||w->flingy<=0||w->damage<=0)return NULL;
    if(!sc_iscript_bin())delay=0; /* no scripts, no script timing: every shot at once */
    mobj_t *shot=P_SpawnMobj(source->core.position,MT_SC_PROJECTILE);
    if(!shot)return NULL;
    shot->sc.projectile=(sc_projectile_t){.weapon=weapon,.pending=true,.delay=(uint8_t)delay,.shift=(uint8_t)shift};
    shot->target=source;
    if(delay>0)return shot;
    return make_source_bullet(source,shot,target,source_position(source,w,shift));
}

static mobj_t *launch_bullet(mobj_t *source,int weapon,mobj_t *target,fixed2_t goal) {
    const sc_weapon_t *w=sc_weapon(weapon);
    fixed2_t at=source_position(source,w,0);
    mobj_t *shot=P_SpawnMobj(fixed3_from_fixed2(at,source->core.position.z),MT_SC_PROJECTILE);
    if(!shot)return NULL;
    shot->owner=source->owner; shot->team=source->team; shot->allegiance=source->allegiance;
    shot->target=source; shot->attack.target=target; shot->core.angle=source->core.angle;
    sc_mission_t *mission=level.mission;
    if(w->spin) {
        bool clockwise=mission&&mission->previous_bullet_source==source->id?
            !mission->previous_bullet_clockwise:(sc_random()&1)!=0;
        if(mission){mission->previous_bullet_source=source->id;mission->previous_bullet_clockwise=clockwise;}
        angle_t offset=(angle_t)((uint32_t)w->spin<<24);
        shot->core.angle+=clockwise?offset:0u-offset;
    }
    shot->sc.flags=source->sc.flags&SC_HALLUCINATION;
    shot->movement.goal=goal;
    bool missed=target&&weapon_misses(source,target);
    if(missed) {
        fixed2_t heading;angle_to_screen_vector_fixed(source->core.angle,&heading.x,&heading.y);
        shot->movement.goal=fixed2_sub(goal,fixed2_scale(heading,SC_PIXELS(30)));
    }
    shot->sc.projectile=(sc_projectile_t){.weapon=weapon,.turn=w->turn,
        .death_state=sc_projectile_death_state(weapon),
        .trail_state=sc_projectile_trail_state(weapon),.missed=missed,
        .trail_repeat=sc_projectile_trail_repeats(weapon)};
    if(sc_projectile_states[weapon]) {
        if(!target||projectile_visible_at_fire(source,target,weapon))shot->traits|=MF_RENDERABLE;
        P_SetMobjState(shot,sc_projectile_states[weapon]);
    }
    return shot;
}

/* castspell runs during the unit update. OpenBW processes the new missile
 * in that same frame. Point-targeted spells never roll a unit miss. */
void sc_fire_spell(mobj_t *source,int weapon,mobj_t *target,fixed2_t goal) {
    const sc_weapon_t *w=sc_weapon(weapon);
    if(!w)return;
    if(w->behavior==0||w->behavior==1) {
        mobj_t *shot=launch_bullet(source,weapon,target,goal);
        if(!shot)return;
        shot->missile.age=1;
        int row=sc_weapon_sound(weapon);
        if(row>0)sc_script_play(shot,row);
        return;
    }
    fixed2_t at=w->behavior==SC_BEHAVIOR_APPEAR_SOURCE?fixed3_xy(source->core.position):
        target?immediate_position(source,target):goal;
    bool missed=target&&weapon_misses(source,target);
    mobj_t *shot=P_SpawnMobj(fixed3_from_fixed2(at,source->core.position.z),MT_SC_PROJECTILE);
    if(!shot)return;
    shot->owner=source->owner;shot->team=source->team;shot->allegiance=source->allegiance;
    shot->target=source;shot->attack.target=target;
    shot->movement.goal=goal;
    shot->sc.projectile=(sc_projectile_t){.weapon=weapon,.pending=true,.missed=missed};
    if(sc_projectile_death_state(weapon))shot->traits|=MF_RENDERABLE;
    start_pending_death(shot);
}

bool sc_projectile_fire(mobj_t *source,const weapondef_t *def,mobj_t *target) {
    if(!source||!target||!def)return false;
    const sc_weapon_t *w=sc_weapon(def->native_id);
    if(!w)return false;
    if(w->behavior==SC_BEHAVIOR_APPEAR_TARGET&&w->damage>0&&(w->explosion==1||w->explosion==SC_EXPLOSION_RADIAL||w->explosion==SC_EXPLOSION_ENEMY)) {
        immediate_fire(source,def,target);return true;
    }
    /* Flame Thrower bullets (behavior 5) never leave their attacker: three per attack,
     * made by the attacker's script, striking where weapons.dat's splash radii say. */
    if(volley_weapon(def->native_id)&&w->behavior==SC_BEHAVIOR_APPEAR_SOURCE&&w->flingy>0&&w->explosion==SC_EXPLOSION_ENEMY) {
        for(unsigned i=0;i<sizeof(volley)/sizeof(*volley);i++)sc_source_bullet(source,def->native_id,target,volley[i].frame,volley[i].shift);
        return true;
    }
    /* Types 5 and 6 appear on their attacker (OpenBW initialize_bullet) and
     * strike from their Death script: Spider Mines, the Scourge, Infested
     * Terrans, Scarabs and the Zealot's Warp Blades. Rows with no flingy
     * bullet or no damage (melee claws, repair cutters) keep the shared
     * strike below. */
    if((w->behavior==SC_BEHAVIOR_APPEAR_SOURCE||w->behavior==SC_BEHAVIOR_SELF_DESTRUCT)&&
       w->flingy>0&&w->damage>0)
        return sc_source_bullet(source,def->native_id,target,0,0)!=NULL;
    if(!sc_projectile_weapon(def->native_id))return false;
    for(int i=0;i<w->factor;i++)
        if(!launch_bullet(source,def->native_id,target,fixed3_xy(target->core.position)))break;
    return true;
}

/* OpenBW bullet_state_bounce takes the first unit find_unit_noexpand yields over
 * the 96 pixel square around the glaive. The unit finder lists every unit's
 * inner box twice, at its left and right edge, in one array sorted by x, and
 * walks the entries with x in [left, right) of the square, skipping a unit
 * already seen and any whose box misses the square in y (or starts past its right
 * side). So a unit's place in the order is its left edge, or its right edge when
 * the left one lies west of the square, and the first candidate is the one with the
 * smallest such x; units with the same x come out in the reverse of the order they
 * entered the finder, which is not kept here, so they stay in thinker order. A
 * candidate qualifies by its box, not its centre. */
static mobj_t *bounce_target(const mobj_t *shot,const mobj_t *source,const mobj_t *target) {
    ivec2_t at={shot->core.position.x/SC_PIXELS(1),shot->core.position.y/SC_PIXELS(1)};
    int left=at.x-96,right=at.x+96,top=at.y-96,bottom=at.y+96;
    mobj_t *best=NULL;
    int best_x=0;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *candidate=(mobj_t *)th;
        const sc_unit_t *type=sc_unit(candidate);
        if(th->function!=P_MobjThinker||!type||candidate==target||candidate->id==shot->sc.projectile.previous||
           candidate->allegiance==ALLEGIANCE_NEUTRAL||!P_CanTarget(source,candidate)||!P_VisibleTo(source,candidate))continue;
        int x0=candidate->core.position.x/SC_PIXELS(1)+type->bounds.x,x1=x0+type->bounds.w-1;
        int y0=candidate->core.position.y/SC_PIXELS(1)+type->bounds.y,y1=y0+type->bounds.h-1;
        if(x0>=right||y0>=bottom||y1<top)continue;
        int x=x0>=left?x0:x1;
        if(x<left||x>=right)continue;
        if(!best||x<best_x){best=candidate;best_x=x;}
    }
    return best;
}

static void projectile_impact(mobj_t *shot) {
    mobj_t *target=shot->attack.target,*source=shot->target;
    const sc_weapon_t *w=sc_weapon(shot->sc.projectile.weapon);
    if(!w){P_RemoveMobj(shot);return;}
    if(sc_weapon_spell(w)) {
        shot->sc.projectile.pending=true;
        start_pending_death(shot);
        return;
    }
    mobj_t *next=NULL;
    if(w->behavior==SC_BEHAVIOR_BOUNCE&&shot->missile.phase<2&&source&&!source->remove&&source->hp>0) {
        next=bounce_target(shot,source,target);
    }
    bool can_hit=!shot->sc.projectile.missed&&target&&!target->remove&&target->hp>0&&sc_type(target)&&
        !(target->sc.flags&SC_INVINCIBLE)&&!target->sc.timers[SC_TIMER_STASIS];
    int divisor=shot->missile.phase==0?1:shot->missile.phase==1?3:9;
    int damage=0;
    if(can_hit) {
        sc_start(target);
        int dealt=sc_projectile_spell_hit(shot,target,base_damage(shot->owner,w,w->damage,divisor));
        damage=dealt>0?take(target,w->type<5?w->type:SC_DAMAGE_NORMAL,dealt):0;
        if(dealt>0)damage+=sc_acid_spores(target); /* +1 HP per active spore, bypasses armor */
        if(shot->sc.projectile.weapon==SC_WEAPON_ACID_SPORE||shot->sc.projectile.weapon==SC_WEAPON_ACID_SPORE+1)
            sc_add_acid_spore(target); /* Corrosive Acid: apply a spore on each hit */
    }
    if(!next) {
        int death=shot->sc.projectile.death_state;
        sc_script_begin(shot,sc_weapon_script[shot->sc.projectile.weapon],SC_ANIM_DEATH);
        if(death>0&&P_SetMobjState(shot,death)) shot->sc.projectile.weapon=-1;
        else P_RemoveMobj(shot);
    }
    if(damage>0)P_DamageMobj(target,source?source:shot,damage);
    else if(can_hit&&source)P_ProvokeMobj(target,source);
    if(next) {
        sc_script_begin(shot,sc_weapon_script[shot->sc.projectile.weapon],SC_ANIM_SPECIAL1);
        /* GlaveWurmSpecialState1 spawns the Death imgol child at each
         * intermediate impact; the compiled state is shared with its final
         * Death path but remains a separate visual actor. */
        int hit_state=sc_projectile_hit_state(shot->sc.projectile.weapon);
        if(hit_state>0)sc_spawn_visual(shot->core.position,hit_state);
        shot->sc.projectile.previous=target?target->id:0;
        shot->attack.target=next;
        if(!shot->sc.projectile.missed)shot->movement.goal=fixed3_xy(next->core.position);
        ++shot->missile.phase;
    }
}

static fixed2_t projectile_map_bounds(fixed2_t point) {
    fixed_t max_x=FIXED_FROM_INT(level.width)-SC_PIXELS(1), max_y=FIXED_FROM_INT(level.height)-SC_PIXELS(1);
    return (fixed2_t){point.x<0?0:point.x>max_x?max_x:point.x,
                      point.y<0?0:point.y>max_y?max_y:point.y};
}

void sc_spawn_visual(fixed3_t position,int state) {
    sc_spawn_oriented_visual(position,state,0);
}

void sc_spawn_oriented_visual(fixed3_t position,int state,angle_t angle) {
    if(state<=0)return;
    mobj_t *effect=P_SpawnMobj(position,MT_SC_PROJECTILE);
    if(!effect)return;
    effect->traits|=MF_RENDERABLE;
    effect->sc.projectile.weapon=-1;
    effect->core.angle=angle;
    P_SetMobjState(effect,state);
}

static void step_projectile_flight(mobj_t *shot,int frames) {
    sc_projectile_t *p=&shot->sc.projectile;
    const sc_weapon_t *w=sc_weapon(p->weapon);
    if(!w){P_RemoveMobj(shot);return;}
    /* A newly linked bullet is visited in its creation tic even when that
     * tic has no native 24 Hz frame. Consume Init once before movement. */
    if(!shot->missile.age){shot->missile.age=1;return;}
    while(frames-->0&&!shot->remove) {
        ++shot->missile.age;
        if(shot->missile.wait){projectile_impact(shot);return;}
        if(p->trail_state>0&&(p->trail_repeat||!p->trail_emitted)) {
            sc_spawn_visual(shot->core.position,p->trail_state);
            p->trail_emitted=true;
        }
        bool expired=w->behavior!=SC_BEHAVIOR_BOUNCE&&shot->missile.age-1>w->lifetime;
        if((w->behavior==1||w->behavior==SC_BEHAVIOR_BOUNCE)&&shot->attack.target&&!shot->sc.projectile.missed)
            shot->movement.goal=fixed3_xy(shot->attack.target->core.position);
        fixed2_t delta=fixed2_sub(shot->movement.goal,fixed3_xy(shot->core.position));
        fixed_t distance=fixed2_length(delta);
        if(!distance){projectile_impact(shot);return;}
        angle_t desired=angle_from_screen_vector_fixed(delta.x,delta.y);
        angle_t turn=p->turn>=128?ANG180:(angle_t)((uint32_t)p->turn<<24);
        int32_t change=(int32_t)(desired-shot->core.angle);
        uint32_t difference=angle_distance(desired,shot->core.angle);
        int distance_px=distance/SC_PIXELS(1);
        bool accelerate=difference==0||distance_px>=32;
        if(!accelerate&&p->turn>0) {
            int angle=(int)(difference>>24);
            int64_t needed=(int64_t)(angle*2+p->turn-1)*p->speed/(p->turn*256);
            accelerate=needed*3/2<=distance_px;
        }
        if(difference<=turn)shot->core.angle=desired;
        else shot->core.angle+=change>0?turn:0u-turn;
        if(w->flingy>=0x8d&&w->flingy<=0xab)p->turn++;
        p->speed+=accelerate?w->acceleration:-w->acceleration;
        if(p->speed<0)p->speed=0;
        if(p->speed>w->speed)p->speed=w->speed;
        fixed_t step=(fixed_t)(p->speed*8); /* 8.8 pixels to 16.16 cells. */
        if(distance<=step&&shot->core.angle==desired){shot->core.position=fixed3_with_xy(shot->core.position,shot->movement.goal);projectile_impact(shot);return;}
        fixed2_t direction; angle_to_screen_vector_fixed(shot->core.angle,&direction.x,&direction.y);
        fixed2_t next=fixed2_add(fixed3_xy(shot->core.position),fixed2_scale(direction,step));
        if(level.width>0&&level.height>0&&!L_Contains(&level,fixed_floor_int(next.x),fixed_floor_int(next.y))) {
            next=projectile_map_bounds(next);
            shot->missile.wait=1; /* OpenBW expires an out-of-bounds bullet on its next frame. */
        }
        shot->core.position=fixed3_with_xy(shot->core.position,next);
        if(expired){projectile_impact(shot);return;}
    }
}

/* A projectile's current phase chooses who owns its next event. Compiled
 * pictures advance in the shared thinker before this native-clock step.
 * A pending Death script owns the hit; a flying shot owns its own impact.
 * Once the weapon is retired, only the visual chain and its sound script run. */
static void sc_projectile_tick(mobj_t *shot,int frames) {
    if(shot->sc.projectile.pending) {
        pending_tick(shot,frames);
        return;
    }
    sc_script_tick(shot,frames);
    if(!shot->remove&&shot->sc.projectile.weapon>=0)
        step_projectile_flight(shot,frames);
}

bool sc_can_recharge_shields(const mobj_t *unit, mobj_t *battery) {
    if (!unit || !battery || battery->type_id != MT_SHIELD_BATTERY || battery->owner != unit->owner ||
        sc_foundation(battery)) return false; /* unit_can_use_shield_battery needs a completed battery */
    sc_start(battery);
    if (battery->sc.energy <= 0 || sc_disabled(battery) ||
        !sc_type(unit) || unit->owner >= 12 || unit->type_id == MT_INTERCEPTOR ||
        unit->type_id == MT_SCARAB || unit->type_id == MT_SHIELD_BATTERY ||
        !(unit->traits & MF_MOBILE) || (sc_units[unit->type_id - 1].flags & SC_UNIT_BUILDING) ||
        !(sc_units[unit->type_id - 1].race & 4) || !sc_units[unit->type_id - 1].shields ||
        unit->type_id == MT_EGG || unit->type_id == MT_COCOON || sc_disabled(unit)) return false;
    return sc_shields(unit) < sc_units[unit->type_id - 1].shields;
}

static void finish_recharging(mobj_t *unit, const mobj_t *battery) {
    sc_finish_recharge_order(unit, battery->id);
}

static void recharge(mobj_t *battery, int frames) {
    if (battery->sc.energy <= 0 || sc_disabled(battery)) return;
    for (thinker_t *th = thinkercap.next; th != &thinkercap && battery->sc.energy > 0; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || mo->sc.order.kind != SC_ORDER_FOLLOW ||
            mo->sc.order.target != battery->id || mo->remove || mo->hp <= 0 ||
            !sc_can_recharge_shields(mo, battery) || sc_unit_distance(mo, battery) > 128) continue;
        sc_start(mo);
        int room = (sc_units[mo->type_id - 1].shields << 8) - mo->sc.shields;
        int give = SC_BATTERY_RATE * frames;
        if (give > room) give = room;
        if (give > battery->sc.energy * 2) give = battery->sc.energy * 2;
        if (give <= 0) { finish_recharging(mo, battery); continue; }
        mo->sc.shields += give;
        battery->sc.energy -= give / 2;
        if (mo->sc.shields >= sc_units[mo->type_id - 1].shields << 8 || battery->sc.energy <= 0)
            finish_recharging(mo, battery);
    }
}

/* Spells and unit orders run every tic (a locked-down unit must stay put);
 * then, once for each 24 Hz frame, shields regenerate and casters regain
 * energy, except while a cloak they switched on drains it. */
static void sc_mobj_ticker(mobj_t *mo) {
    int frames = sc_tic_frames();
    if (mo->type_id == MT_SC_PROJECTILE) { sc_projectile_tick(mo, frames); return; }
    if (sc_door_type(mo->type_id - 1)) { sc_door_tick(mo, frames); return; }
    sc_script_tick(mo, frames);
    if (!sc_type(mo)) return;
    sc_start(mo);
    sc_spell_ticker(mo, frames);
    if (mo->remove || mo->hp <= 0) return;
    sc_unit_ticker(mo, frames);
    sc_repair_ticker(mo, frames);
    sc_order_ticker(mo, frames);
    if (mo->remove || mo->hp <= 0) return;
    const sc_unit_t *u = &sc_units[mo->type_id - 1];
    /* Lifted buildings keep their one pixel a frame; burrowed units stand. */
    if ((mo->traits & MF_MOBILE) && !(u->flags & SC_UNIT_BUILDING)) mo->speed = sc_unit_speed(mo);
    if (frames <= 0) return;
    /* OpenBW update_unit_values heals completed units with the DAT regen
     * flag by 4/256 HP per frame, including hidden and invincible units. */
    if ((u->flags & SC_UNIT_REGENERATES) &&
        !(mo->production && mo->production->product_class == RTS_PRODUCT_BUILDING) &&
        (mo->hp < mo->max_hp || mo->sc.wound)) {
        int64_t hp = (int64_t)mo->hp * 256 - mo->sc.wound + SC_HP_REGEN * frames;
        int64_t max = (int64_t)mo->max_hp * 256;
        if (hp > max) hp = max;
        mo->hp = (int)((hp + 255) / 256);
        mo->sc.wound = (uint8_t)((int64_t)mo->hp * 256 - hp);
    }
    /* OpenBW updates burn damage only for completed buildings. */
    if ((u->race & 2) && (u->flags & SC_UNIT_BUILDING) && mo->max_hp > 0 &&
        !(mo->production && mo->production->placed &&
          mo->production->product_class == RTS_PRODUCT_BUILDING &&
          mo->production->actor_id == mo->type_id) &&
        (int64_t)mo->hp * 100 / mo->max_hp <= 33) {
        int damage = mo->sc.wound + SC_BURN_DAMAGE * frames;
        mo->sc.wound = (uint8_t)(damage & 255);
        if (damage >= 256) P_DamageMobj(mo, NULL, damage >> 8);
        if (mo->remove || mo->hp <= 0) return;
    }
    if (mo->sc.shields < u->shields << 8) {
        mo->sc.shields += SC_SHIELD_REGEN * frames;
        if (mo->sc.shields > u->shields << 8) mo->sc.shields = u->shields << 8;
    }
    if (sc_foundation(mo)) return; /* update_unit_energy runs only for completed units */
    if (!(u->flags & SC_UNIT_SPELLCASTER)) return;
    if ((mo->traits & MF_CLOAKED) && !(mo->info->traits & MF_CLOAKED) &&
        !(mo->sc.flags & SC_BURROWED) && !mo->sc.field_cloak) {
        mo->sc.energy -= SC_CLOAK_DRAIN * frames;
        if (mo->sc.energy <= 0) { mo->sc.energy = 0; mo->traits &= ~MF_CLOAKED; }
    } else if (mo->sc.energy < sc_max_energy(mo)) {
        mo->sc.energy += SC_ENERGY_REGEN * frames;
        if (mo->sc.energy > sc_max_energy(mo)) mo->sc.energy = sc_max_energy(mo);
    }
    if (mo->type_id == MT_SHIELD_BATTERY) recharge(mo, frames);
}

/* Nobody fires on a unit in stasis, a loaded passenger or a mine's
 * blast, and a disabled unit fires on nobody. */
static bool can_target(const mobj_t *attacker, const mobj_t *victim) {
    if (!sc_type(victim) || !sc_type(attacker)) return true;
    return !victim->sc.timers[SC_TIMER_STASIS] && !(victim->sc.flags & SC_LOADED) && !sc_disabled(attacker) &&
        !(attacker->sc.flags & SC_BURROWED) && !sc_cast_pending(attacker);
}

/* OpenBW unit_target_attack_priority compares the threat posed by the
 * candidate, including the first occupant of a Bunker, before distance. */
static int target_priority(const mobj_t *attacker, const mobj_t *target) {
    if (!(attacker->traits & MF_ATTACK) || !sc_type(target)) return 0;
    bool occupied = false;
    if (target->type_id == MT_BUNKER) {
        for (int i = 0; i < SC_CARGO; ++i) {
            const mobj_t *passenger = P_MobjById(target->sc.cargo[i]);
            if (passenger && (passenger->sc.flags & SC_LOADED) && passenger->sc.parent == target->id) {
                target = passenger;
                occupied = true;
                break;
            }
        }
    }
    if (target->type_id == MT_LARVA || target->type_id == MT_EGG ||
        target->type_id == MT_COCOON || target->type_id == MT_LURKER_EGG) return 5;
    int priority = 0;
    if (sc_unit(target)->flags & SC_UNIT_WORKER) priority = 2;
    else if (!(target->traits & MF_ATTACK) || !P_CanTarget(target, attacker)) {
        if (target->traits & MF_ATTACK) priority = 2;
        else priority = (target->traits & MF_MOBILE) ? 3 : 4;
    }
    return priority + (occupied || !G_ModelUnitReady(target));
}

/* A passenger aboard a mobile transport may not fire at all; one set down
 * from it may not fire until the
 * timers OpenBW unit_unload sets run out: a Reaver's main-order timer
 * blocks its attacks at any target, other units wait for the ground or air
 * weapon cooldown that matches the target. */
static bool attack_blocked(const mobj_t *attacker, const mobj_t *target) {
    if (!sc_type(attacker)) return false;
    /* Only a Bunker's passengers shoot from inside. */
    if (attacker->sc.flags & SC_LOADED) {
        const mobj_t *carrier = P_MobjById(attacker->sc.parent);
        if (!carrier || !(sc_units[carrier->type_id - 1].flags & SC_UNIT_BUILDING)) return true;
    }
    /* States run before the ticker counts this tic's frame down, and
     * OpenBW counts a frame down before orders run, so a timer on its last
     * frame no longer blocks. */
    int frames = sc_tic_frames();
    uint16_t child = sc_hangar_type(attacker->type_id);
    if ((child == MT_SCARAB || child == MT_INTERCEPTOR) && attacker->sc.timers[SC_TIMER_MAIN_ORDER] > frames) return true;
    return attacker->sc.timers[(target->traits & MF_FLY) ? SC_TIMER_AIR_COOLDOWN : SC_TIMER_GROUND_COOLDOWN] > frames;
}

void sc_init_combat(void) {
    game_info.target_priority = target_priority;
    game_info.attack_blocked = attack_blocked;
    game_info.can_target = can_target;
    game_info.hit_damage = hit_damage;
    game_info.mobj_ticker = sc_mobj_ticker;
    game_info.attack = sc_launch;
    game_info.range_bonus = sc_range_bonus;
    game_info.sight_teams = sc_sight_teams;
}
