#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "dc_local.h"
#include "gamestat.h"
#include <stdlib.h>
#include <string.h>

/* DC.EXE: 0x4746ac sampled every 32 entries; atan at 0x4756ae. */
static const int16_t dc_sine[65] = {
0, 50, 100, 150, 200, 250, 300, 350, 399, 448, 497, 546,
594, 642, 689, 737, 783, 829, 875, 920, 965, 1009, 1052, 1095,
1137, 1179, 1219, 1259, 1299, 1337, 1375, 1412, 1448, 1483, 1517, 1550,
1583, 1614, 1644, 1674, 1702, 1730, 1756, 1781, 1806, 1829, 1851, 1872,
1892, 1910, 1928, 1944, 1959, 1973, 1986, 1998, 2008, 2017, 2025, 2032,
2038, 2042, 2045, 2047, 2048,
};
static const int16_t dc_atan[257] = {
0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55,
61, 66, 71, 76, 81, 86, 91, 96, 101, 106, 111, 116,
121, 126, 131, 137, 142, 147, 152, 157, 162, 167, 172, 177,
182, 187, 192, 197, 202, 207, 212, 216, 221, 226, 231, 236,
241, 246, 251, 256, 261, 266, 271, 275, 280, 285, 290, 295,
300, 304, 309, 314, 319, 324, 328, 333, 338, 343, 348, 352,
357, 362, 366, 371, 376, 380, 385, 390, 394, 399, 404, 408,
413, 417, 422, 427, 431, 436, 440, 445, 449, 454, 458, 463,
467, 472, 476, 481, 485, 489, 494, 498, 503, 507, 511, 516,
520, 524, 529, 533, 537, 541, 546, 550, 554, 558, 563, 567,
571, 575, 579, 583, 588, 592, 596, 600, 604, 608, 612, 616,
620, 624, 628, 632, 636, 640, 644, 648, 652, 656, 660, 664,
668, 671, 675, 679, 683, 687, 691, 694, 698, 702, 706, 709,
713, 717, 720, 724, 728, 731, 735, 739, 742, 746, 750, 753,
757, 760, 764, 767, 771, 774, 778, 781, 785, 788, 792, 795,
798, 802, 805, 809, 812, 815, 819, 822, 825, 829, 832, 835,
838, 842, 845, 848, 851, 855, 858, 861, 864, 867, 870, 874,
877, 880, 883, 886, 889, 892, 895, 898, 901, 904, 907, 910,
913, 916, 919, 922, 925, 928, 931, 934, 937, 940, 942, 945,
948, 951, 954, 957, 959, 962, 965, 968, 971, 973, 976, 979,
981, 984, 987, 990, 992, 995, 998, 1000, 1003, 1005, 1008, 1011,
1013, 1016, 1018, 1021, 1024,
};

mobj_t *DC_FireMissiles(mobj_t *source, mobj_t *target, uint16_t type) {
    dc_launch_t launches[DC_LAUNCH_POINTS];
    int         count = DC_FireAnimation(source, launches);
    mobj_t     *first = NULL;
    for (int i = 0; i < count; ++i) {
        mobj_t *shot = P_SpawnMissile(source, target, type);
        if (!shot) {
            break;
        }
        if (!first) {
            first = shot;
        }
        if (type == MT_INFANTRY_ROUND && source->type_id == MT_GREY && !DC_WeaponLevel(source)) {
            P_SetMobjState(shot, S_GRAY_BULLET);
            shot->traits |= MF_RENDERABLE;
        }
        ivec2_t offset = ivec2_scale(launches[i].offset, DC_NATIVE_SCALE);
        shot->core.position = fixed3_add(shot->core.position, (fixed3_t){offset.x, offset.y, 0});
        shot->missile.wait  = launches[i].delay * DC_MISSILE_STEPS;
        if (shot->missile.wait) {
            shot->traits &= ~MF_RENDERABLE;
        }
        if (shot->info->blast.size) {
            DC_ScatterMissile(shot, target->core.position);
        } else if (offset.x || offset.y) {
            DC_AimMissile(shot, target->core.position);
        }
        // the launch at 0x45a878 draws the phase after lock scatter.
        if (!shot->info->missile.weave) {
            (void)P_DC_Random();
        }
    }
    return first;
}

/* EXP.EXE 0x421194 chooses the secondary weapon at type +0x110,
 * except for the two artillery units that aim their usual weapon. */
bool    DC_ArmSecondary(mobj_t *unit, unsigned button, ivec2_t cell)   {
    int type = unit->native_type_id;
    if (type >= GAMESTAT_UNIT_COUNT || unit->ability_charge != DC_MAX_CHARGE || !(unit->traits & MF_ATTACK)) {
        return false;
    }
    const int *row = dc_gamestat_units[type].values;
    int        gun = row[DC_COLUMN_SECONDARY_GUN];
    if ((type == DC_TYPE_SARGE || type == DC_TYPE_GORREM) && DC_WeaponLevel(unit) != 2) {
        return false;
    }
    if (gun != DC_GUN_NAPALM && gun != DC_GUN_DISEASE && (gun < DC_GUN_DROP_TROOPERS || gun > DC_GUN_ABDUCT_FOUR) && gun != DC_GUN_ABDUCT_SIX && gun != DC_GUN_ABDUCT_EIGHT) {
        return false;
    }
    unsigned action = gun == DC_GUN_NAPALM ? DC_ACTION_NAPALM : gun == DC_GUN_DISEASE ? DC_ACTION_DISEASE : gun <= DC_GUN_DROP_BARRAGER ? DC_ACTION_DROP : DC_ACTION_ABDUCT;
    if (button != DC_ACTION_SECONDARY && button != action) {
        return false;
    }
    P_ClearMove(unit);
    unit->attack.target   = NULL;
    unit->waypoints       = (waypoints_t){0};
    unit->special.ground  = fixed2_cell_center(cell);
    unit->special.bombard = (uint8_t)gun;
    return true;
}

/* ground occupancy uses 0 for walkable and 1 for permanent terrain. Higher
 * values count overlapping fields so expiration cannot open a cliff. */
static void field_cells(mobj_t *field, bool done) {
    bool damage_turn = !(field->core.state_frame & 15);
    const DcGamestatBoom *blast  = &dc_gamestat_booms[field->type_id == MT_NAPALM ? DC_BOOM_NAPALM : DC_BOOM_DISEASE];
    ivec2_t               center = DC_OccupiedPosition(field);
    for (int x = 0; x < blast->size; ++x) {
        for (int y = 0; y < blast->size; ++y) {
            ivec2_t cell = {center.x + x - blast->size / 2, center.y + y - blast->size / 2};
            if (!L_Contains(&level, cell.x, cell.y)) {
                continue;
            }
            int       bit     = y * blast->size + x;
            uint32_t *mask    = &field->special.blocked[bit / 32];
            uint32_t  flag    = 1u << (bit % 32);
            uint8_t  *blocked = level.blocked ? &level.blocked[L_Index(&level, cell.x, cell.y)] : NULL;
            if (done) {
                if ((*mask & flag) && blocked && *blocked > 1) {
                    *blocked = *blocked == 2 ? 0 : *blocked - 1;
                }
                continue;
            }
            if (*mask & flag) {
                continue;
            }
            mobj_t *unit = DC_Occupant(cell, false, false);
            if (!unit) {
                if (blocked && *blocked != 1 && *blocked != UINT8_MAX) {
                    *blocked = *blocked ? *blocked + 1 : 2;
                    *mask |= flag;
                }
            } else if (damage_turn && unit->info && G_ArmorClass(unit) < GAMESTAT_MBULLET_COLS) {
                int factor = dc_gamestat_mbullet.values[6][G_ArmorClass(unit)] * 256 / 100;
                int impact = blast->damage[y][x] * 256 / 100;
                int damage = ((field->missile.damage * factor >> 8) * impact) >> 8;
                P_DamageMobj(unit, field->target, DC_DefendedDamage(unit, damage));
            }
        }
    }
}

void A_DC_Field(mobj_t *field) {
    field_cells(field, false);
}

void A_DC_FieldExpire(mobj_t *field) {
    field_cells(field, true);
}

static bool commander_shot(const mobj_t *shot) {
    return shot->type_id == MT_INFANTRY_ROUND && shot->target && (shot->target->type_id == MT_HUMAN_COMMANDER || shot->target->type_id == MT_GRAY_COMMANDER);
}

bool        DC_SecondaryImpact(mobj_t *shot)   {
    // tick_missiles consumes a draw even for one impact animation
    if (commander_shot(shot) || shot->type_id == MT_MINE_BLAST || shot->type_id == MT_XENO_BOLT || shot->type_id == MT_TOWER_ROCKET || shot->type_id == MT_SCOUT_BOMB || shot->type_id == MT_GORREM_ROUND) {
        (void)P_DC_Random();
        shot->traits |= MF_RENDERABLE;
    }
    if (shot->type_id != MT_CANNONBALL || !shot->special.bombard) {
        return false;
    }
    int     gun  = shot->special.bombard;
    ivec2_t cell = fixed2_cell(shot->special.ground);
    if (gun == DC_GUN_NAPALM || gun == DC_GUN_DISEASE) {
        mobj_t *field = P_SpawnMobj(fixed3_from_fixed2(shot->special.ground, 0), gun == DC_GUN_NAPALM ? MT_NAPALM : MT_DISEASE);
        if (field) {
            DC_AssignTeam(field, shot->team);
            field->traits |= MF_ORDEREDSTATE;
            field->target         = shot->target;
            field->missile.damage = shot->missile.damage;
            field->missile.clock  = leveltime;
        }
    } else if (gun >= DC_GUN_DROP_TROOPERS && gun <= DC_GUN_DROP_BARRAGER) {
        const DropshipPayload payload[] = {{DC_TYPE_TROOPER, 2}, {DC_TYPE_REAPER, 1}, {DC_TYPE_BARRAGER, 1}};
        DC_StartDropship(shot->team, cell, payload, gun - DC_GUN_DROP_TROOPERS + 1);
    } else if (gun == DC_GUN_ABDUCT_FOUR || gun == DC_GUN_ABDUCT_SIX || gun == DC_GUN_ABDUCT_EIGHT) {
        mobj_t *targets[8] = {0};
        int     selected   = 0;
        int     remaining  = gun == DC_GUN_ABDUCT_FOUR ? 4 : gun == DC_GUN_ABDUCT_SIX ? 6 : 8;
        for (int r = 0; r <= 9 && remaining; ++r) {
            for (int d = -18; d <= 18 && remaining; ++d) {
                const ivec2_t cells[] = {{cell.x - r, cell.y + d}, {cell.x + r, cell.y + d}, {cell.x + d, cell.y - r}, {cell.x + d, cell.y + r}};
                for (int i = 0; i < 4 && remaining; ++i) {
                    for (int layer = 0; layer < 2 && remaining; ++layer) {
                        mobj_t *unit = DC_Occupant(cells[i], layer == 0, false);
                        if (!unit || !(unit->traits & MF_MOBILE) || unit->team >= DC_PLAYER_COUNT || unit->type_id == MT_DROPSHIP || (unit->native_type_id >= DC_TYPE_HUMAN_COMMANDER && unit->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX) || P_IsAlly(shot, unit)) {
                            continue;
                        }
                        int n = 0;
                        while (n < selected && targets[n] != unit) {
                            ++n;
                        }
                        if (n == selected) {
                            targets[selected++] = unit;
                            --remaining;
                        }
                    }
                }
            }
        }
        for (int first = 0; first < selected; first += DC_PICKUP_GROUP) {
            DropshipPayload group[DC_PICKUP_GROUP];
            int             count = 0;
            while (count < DC_PICKUP_GROUP && first + count < selected) {
                group[count] = (DropshipPayload){DC_PICKUP, (int)targets[first + count]->id};
                ++count;
            }
            DC_StartDropship(shot->team, DC_OccupiedPosition(targets[first]), group, count);
        }
    }
    P_RemoveMobj(shot);
    return true;
}

int     DC_WeaponLevel(const mobj_t *actor)                                              {
    if (!actor || actor->native_type_id >= GAMESTAT_UNIT_COUNT || actor->owner >= DC_PLAYER_COUNT) return 0;
    int upgrade = level.upgrades[actor->native_type_id][actor->owner].weapon;
    return upgrade <= 2 ? upgrade : 0;
}

int     G_WeaponCooldown(const mobj_t *unit, const weapondef_t *weapon, int cooldown_ms) {
    (void)weapon;
    enum { UPGRADED_ATRIL_TURNS = 150 };
    return unit && unit->type_id == MT_ATRIL && DC_WeaponLevel(unit) ? UPGRADED_ATRIL_TURNS * WORLD_CLOCK_MS : cooldown_ms;
}

int     DC_ImpactDamage(const mobj_t *actor, int damage)                                 {
    if (actor && actor->type_id != MT_DROPSHIP && actor->special.inspired) {
        return (int)(((int64_t)damage * actor->special.factor) >> 8);
    }
    return damage;
}

int     DC_DefendedDamage(const mobj_t *victim, int damage)                              {
    if (!victim->info || victim->native_type_id >= GAMESTAT_UNIT_COUNT || victim->owner >= DC_PLAYER_COUNT) return damage;
    int upgrade = level.upgrades[victim->native_type_id][victim->owner].armor;
    int factor = upgrade <= 2 ? victim->info->defense[upgrade] : 0;
    return factor ? damage * factor / 256 : damage;
}

/* DC.EXE 0x43ecbd-0x43ece1: a direct hit flags the shot when the shooter's
 * GAMESTAT race (type +0x04) is human at night or alien by day; 0x43df64
 * then applies (damage*3)>>2 after defense. The test reads phase +0x53c, not
 * the blended weight. Area blasts pass zero (0x43e678) and stay unchanged. */
int     DC_DaylightDamage(const mobj_t *shooter, int damage)                             {
    if (!shooter || shooter->native_type_id >= GAMESTAT_UNIT_COUNT) {
        return damage;
    }
    int  race  = dc_gamestat_units[shooter->native_type_id].values[GAMESTAT_UNIT_RACE];
    bool night = level.daylight.phase == 1;
    if ((race == DC_RACE_HUMAN && night) || (race == DC_RACE_GRAY && !night)) {
        return damage * 3 >> 2;
    }
    return damage;
}

ivec2_t DC_Direction(uint8_t heading)                                                    {
    int quarter = heading / 64, index = heading % 64;
    int sine = dc_sine[index], cosine = dc_sine[64 - index];
    ivec2_t direction;
    switch (quarter) {
        case 0: direction = (ivec2_t){cosine,sine}; break;
        case 1: direction = (ivec2_t){-sine,cosine}; break;
        case 2: direction = (ivec2_t){-cosine,-sine}; break;
        default: direction = (ivec2_t){sine,-cosine}; break;
    }
    return direction;
}

// EXP atanfunc 0x45a3c4 handles equal magnitudes as exactly one eighth of a turn.
uint8_t DC_Heading(int x, int y)                                                         {
    int ax = abs(x), ay = abs(y), angle = 0;
    if (ax || ay) {
        angle = ax >= ay ? dc_atan[ay * 256 / ax] : 2048 - dc_atan[ax * 256 / ay];
        if (x < 0) angle = 4096 - angle;
        if (y < 0) angle = (8192 - angle) & 8191;
    }
    return (uint8_t)(angle / 32);
}

bool    DC_Pivot(mobj_t *unit, uint8_t goal, int speed)                                  {
    int current = unit->core.angle >> 24;
    int delta   = goal - current;
    if (delta > 128) {
        delta -= 256;
    } else if (delta < -128) {
        delta += 256;
    }
    int step = delta < -speed ? -speed : delta > speed ? speed : delta;
    unit->core.angle = (angle_t)(uint8_t)(current + step) << 24;
    return step == delta;
}

void    DC_AimMissile(mobj_t *missile, fixed3_t destination)                             {
    // a spawn installs the state without invoking its action. The
    // muzzle offset can require a second aim on the same turn.
    if (missile->core.tics >= 0 && states[missile->core.state_id].action == A_DC_ProjectileFrame) {
        A_DC_ProjectileFrame(missile);
    }
    // commander guns 5 and 62 use the infantry damage class at a different speed
    enum { COMMANDER_SPEED = 50 };
    fixed3_t delta     = fixed3_sub(destination, missile->core.position);
    int      x         = delta.x / DC_NATIVE_SCALE;
    int      y         = delta.y / DC_NATIVE_SCALE;
    uint8_t  heading   = DC_Heading(x, y);
    ivec2_t  direction = DC_Direction(heading);
    int      speed     = commander_shot(missile) ? COMMANDER_SPEED : missile->info->missile.step / DC_NATIVE_SCALE;
    ivec2_t  velocity  = {direction.x * speed / 2048, direction.y * speed / 2048};
    int      duration  = abs(velocity.x) > abs(velocity.y) ? x / velocity.x : velocity.y ? y / velocity.y : 0;
    int      dz        = duration ? delta.z / DC_NATIVE_SCALE / duration : 0;
    missile->missile.duration = duration;
    missile->core.momentum    = (fixed3_t){velocity.x * DC_NATIVE_SCALE, velocity.y * DC_NATIVE_SCALE, dz * DC_NATIVE_SCALE};
    missile->core.angle       = (angle_t)heading << 24;
}

void    DC_ScatterMissile(mobj_t *missile, fixed3_t destination)                         {
    if (!missile->info->blast.size) return;
    // the lock at 0x41ace3 draws even when inspiration forces center.
    unsigned value = P_DC_Random() & 255;
    if (missile->target && missile->target->type_id != MT_DROPSHIP && missile->target->special.inspired) {
        DC_AimMissile(missile, destination);
        return;
    }
    if (missile->type_id == MT_CANNONBALL || missile->type_id == MT_PUS_BOMB) {
        static const uint8_t weights[] = {3,10,3,10,48,10,3,10,3};
        int index = 0;
        while (index < 9 && value >= weights[index] * 256u / 100u) {
            value -= weights[index] * 256u / 100u;
            index++;
        }
        /* The floored weights total 250. Retail exits with row=column=3
         * for bytes 250..255, producing the unusual (+2,+2) aim offset. */
        ivec2_t offset = index == 9 ? (ivec2_t){2,2} : (ivec2_t){index % 3 - 1,index / 3 - 1};
        destination = fixed3_add(destination,
            (fixed3_t){offset.x * FIXED_ONE, offset.y * FIXED_ONE, 0});
    }
    DC_AimMissile(missile, destination);
}

// detonate_missile 0x45ae41 calls missile_do_damage on each occupied
// square. Even a rounded zero sets the pending hit byte at +0xc7.
void    DC_BlastHit(mobj_t *victim, const mobj_t *shot, int damage)                      {
    damage = DC_DefendedDamage(victim, damage);
    if (level.native_data && !damage) {
        A_DC_Damage(victim);
        return;
    }
    P_DamageMobj(victim, shot->target, damage);
}

void    A_DC_ArtilleryExplode(mobj_t *actor)                                             {
    /* 0x43e501..0x43e521 selects one BOOMSTAT animation, not both. */
    int state = P_DC_Random() % 2 ? S_GASY1 : S_NUKE1;
    A_Explode(actor);
    P_SetMobjState(actor, state);
}

// ENGEXP 0x4fb7e8, stride 0x118, fields +0x48..+0x54 in GAMESTAT order.
// UK 0x4f1880 agrees on all 106 base rows. Store the bounds in pixels.
static const int16_t hit_bounds[DC_TYPE_COUNCIL_COUNT][4] = {
    { -16, -12,  12,  43}, { -20, -17,  20,  23}, { -28, -24,  22,  51}, { -35, -35,  32,  28}, { -32, -12,  32,  95},
    { -39, -37,  19,  29}, { -30, -28,  30,  32}, { -29, -12,  31,  54}, { -15, -12,  12,  34}, { -22, -15,  22,  28},
    { -35, -18,  23,  52}, { -29, -12,  31,  54}, { -20, -15,  19,  35}, { -28, -26,  22,  24}, { -36, -28,  36,  39},
    { -29, -12,  31,  54}, {-110, -12,   6, 137}, { -32, -37,  16,  68}, {  -7,  36,  46, 254}, {  -7,  36,  45, 254},
    {  11, -14, 104,  86}, {  11, -14,  93, 109}, { -91,  38,  -3, 233}, { -23, -17,  14,  20}, { -17, -42, 158,  14},
    { -16, -12,  12,  23}, { -12, -12,  12,  12}, { -29, -12,  31,  54}, {-105, -19,  20, 239}, { -91, -41, -48, 205},
    {  -3,   3, 104, 154}, {  -3,   3, 104, 154}, {   3, -21,  97, 174}, {   3, -21,  97, 174}, { -84,  43, -14, 143},
    { -84,  43, -14, 143}, { -12, -12,  12,  12}, { -15, -12,  15,  13}, { -16, -12,  12,  23}, { -29, -12,  31,  54},
    { -18, -14,  17,  54}, { -30, -16,  12,  24}, { -12, -12,  58,  21}, { -12, -12,  12,  26}, { -18, -14,  20,  27},
    { -12, -12,  12,  12}, { -12, -12,  12,  12}, { -29, -25,  33,  56}, { -17, -15,  77,  82}, { -19, -23,  22,  28},
    {  -6, -24,   7,  19}, { -17, -41,  47,  12}, { -17, -41,  47,  12}, { -17, -41,  47,  12}, { -12, -64,  46,  12},
    { -12, -64,  46,  12}, { -12, -64,  46,  12}, { -17, -41,  47,  12}, { -17, -41,  47,  12}, { -17, -41,  47,  12},
    { -12, -64,  46,  12}, { -12, -64,  46,  12}, { -12, -64,  46,  12}, { -22, -21,  22,  14}, { -18,  -3,  16,  30},
    { -26, -11,  22,  33}, { -24, -10,  23,  34}, { -25, -12,  17,  42}, { -52, -37,  51,  55}, { -16, -12,  12,  43},
    { -16, -12,  12,  43}, { -16, -12,  12,  43}, { -16, -12,  12,  43}, { -15, -12,  12,  34}, { -15, -12,  12,  34},
    { -15, -12,  12,  34}, { -15, -12,  12,  34}, { -18, -12,  66,  64}, { -20, -15,  62,  77}, { -27, -21, 154,  19},
    { -19, -11, 160,  20}, { -36,   9,  41, 266}, { -41, -12,  35,  94}, { -35, -26,  12,  25}, { -12, -14,  58,  82},
    { -45, -21,  34, 149}, { -12, -17, 161, 315}, { -27, -25,  27,  15}, { -31, -20,  32,  34}, { -25, -15,  19,  52},
    { -53, -12,  12, 126}, { -32, -12,  12, 170}, { -65, -69, -33,  82}, {-120, -74, 121,  99}, { 142,-118, 143,-117},
    { -12, -14,  58,  77}, { -23, -13,  25,  20}, { -24, -12,  22,  32}, { -19, -12,  12,  25}, { -45, -21,  34, 149},
    { -45, -21,  34, 149}, { -53, -12,  12, 126}, { -53, -12,  12, 126}, { -19, -17, 160,  12}, {  -8, -14, 160,  17},
    { -40, -36,  44,  37}, { -24, -26,  18,  22}, { -47, -35,  19,  35}, { -34, -27,  37,  70}, { -23, -15, 158,  29},
    { -16, -12,  15,  12}, { -21, -13,  16,  41}, { -36,   8,  41, 265}, { -26, -12,  22,  36}, { -31, -16,  29,  39},
    { -32, -23,  33,  34}, { -31, -12,  26,  38}, { -23, -15, 158,  29},
};

// EXP Check_For_Hit 0x44a146 samples the shot after each flight step.
// Rank matching occupants in X, Y, air, ground, buried order.
mobj_t *DC_MissileHit(const mobj_t *shot)                                                {
    const blastdef_t *blast = &shot->info->blast;
    bool              air   = blast->damage_factors && blast->armor_classes > DC_ARMOR_AIR && blast->damage_factors[DC_ARMOR_AIR];
    ivec2_t           cell  = fixed2_cell(fixed3_xy(shot->core.position));
    mobj_t           *hit   = NULL;
    int               best  = 0;
    int               tie   = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit == shot->target || unit->remove || unit->hp <= 0 || (unit->traits & (MF_NOBLOCKMAP | MF_MISSILE)) || unit->native_type_id >= DC_TYPE_COUNCIL_COUNT || unit->team == DC_TEAM_RESEARCH) {
            continue;
        }
        bool flying = (unit->traits & MF_FLY) != 0;
        if ((flying && !air) || P_IsAlly(shot, unit) || !DC_CanTarget(shot, unit)) {
            continue;
        }
        if ((unit->traits & MF_CLOAKED) && (shot->team >= DC_PLAYER_COUNT || !(P_Detectors(unit) & (DC_PLAYER_SIGHT >> shot->team)))) {
            continue;
        }
        irect_t occupied = DC_OccupiedBounds(unit);
        if (!occupied.w) {
            continue;
        }
        int x = SDL_clamp(cell.x, occupied.x, occupied.x + occupied.w - 1);
        int y = SDL_clamp(cell.y, occupied.y, occupied.y + occupied.h - 1);
        if (abs(x - cell.x) > 1 || abs(y - cell.y) > 1) {
            continue;
        }
        bool city = occupied.w > 1;
        if (!city) {
            const int16_t *rect = hit_bounds[unit->native_type_id];
            int            dx   = shot->core.position.x / DC_NATIVE_SCALE - unit->core.position.x / DC_NATIVE_SCALE;
            int            dy   = shot->core.position.y / DC_NATIVE_SCALE - unit->core.position.y / DC_NATIVE_SCALE;
            if (dx < rect[0] * 8 || dy < rect[1] * 8 || dx >= rect[2] * 8 || dy >= rect[3] * 8) {
                continue;
            }
        }
        int layer = flying ? 0 : (unit->traits & MF_LANDMINE) ? 2 : 1;
        int order = (x - cell.x) * 9 + (y - cell.y) * 3 + layer;
        int score = (city ? 1 : 4) + (x == cell.x) + (y == cell.y);
        if (score > best || (score == best && order < tie)) {
            best = score;
            tie  = order;
            hit  = unit;
        }
    }
    return hit;
}
