#ifndef __INFO__
#define __INFO__

#include "engine.h"

typedef struct mobjinfo_s {
    int doomednum;
    int spawnstate;
    int spawnhealth;
    int seestate;
    int seesound;
    int reactiontime;
    int attacksound;
    int painstate;
    int painchance;
    int painsound;
    int meleestate;
    int missilestate;
    int deathstate;
    int xdeathstate;
    int deathsound;
    int speed;
    int radius;
    int height;
    int mass;
    int damage;
    int activesound;
    int flags;
    int raisestate;
    fixed_t spawnz;
} mobjinfo_t;

/* SPRITES.RSC is one sheet whose frame n is native sprite n. Forts and
 * buildings change with the world, so they get sheets of their own. Each
 * unit names a sheet: robots share "ROBOT", guns and vehicles turn on
 * their own and still units draw from SPRITES.RSC. */
typedef enum {
    SPR_RSC,
    SPR_FORT,
#define Z_BUILDING(native, type, label, w, h, ...) SPR_##type,
#include "buildings.inc"
#undef Z_BUILDING
#define Z_UNIT(t, type, ...) SPR_##type,
#include "units.inc"
#undef Z_UNIT
    SPR_FLAG,
    SPR_CRANE_WORK,
    SPR_BRIDGE_REBUILD,
    SPR_BULLET,
    NUMSPRITES
} spritenum_t;

#define Z_SHEET_ROBOT(type) "ROBOT"
#define Z_SHEET_GUN(type) #type
#define Z_SHEET_VEHICLE(type) #type
#define Z_SHEET_STILL(type) "SPRITES.RSC"

/* Frames of the robot sheet: eight-way stand, walk and fire runs from the
 * ZED.EXE action table at 0x14b10c (actions 0, 2 and 5), the death, the
 * grenade throw (action 0x31, 0x6360e) and the cheer after taking a flag
 * (action 0x21, 0x62a9a: 1959..1962, the same every way). The death is
 * 290..295, a robot bursting into bits and sparks, the same every way;
 * which routine draws it is not traced. (304..314, used before, is the
 * idle sit of action 0x1a.) A robot a vehicle knocks down (0x58910) lies
 * in action 0x17 (315) or 0x2e (316) and gets up through 0x18 (319..329)
 * or 0x2f (365..375), stride 0 in 0x14b10c: the knock pictures are the two
 * lying ones, the rise pictures the two eleven-frame runs back to back. */
enum {
    Z_ROBOT_STAND = 0, Z_ROBOT_WALK = 1, Z_ROBOT_FIRE = 5, Z_ROBOT_DIE = 10,
    Z_ROBOT_DIE_FRAMES = 6, Z_ROBOT_THROW = Z_ROBOT_DIE + Z_ROBOT_DIE_FRAMES,
    Z_ROBOT_THROW_FRAMES = 4, Z_ROBOT_CHEER = Z_ROBOT_THROW + Z_ROBOT_THROW_FRAMES,
    Z_ROBOT_CHEER_FRAMES = 4, Z_ROBOT_PYRO = Z_ROBOT_CHEER + Z_ROBOT_CHEER_FRAMES,
    Z_ROBOT_PYRO_FRAMES = 3, Z_ROBOT_KNOCK = Z_ROBOT_PYRO + Z_ROBOT_PYRO_FRAMES,
    Z_ROBOT_KNOCK_FRAMES = 2, Z_ROBOT_RISE = Z_ROBOT_KNOCK + Z_ROBOT_KNOCK_FRAMES,
    Z_ROBOT_RISE_STEPS = 11, Z_ROBOT_RISE_FRAMES = 2 * Z_ROBOT_RISE_STEPS,
    Z_ROBOT_FRAMES = Z_ROBOT_RISE + Z_ROBOT_RISE_FRAMES,
};

/* Grenades: crates of 10 and 20 (0x79bea); a Grunt's throws burst with
 * strength 0x32 ([0x103f47], 0x5a3e0) and spin through 1336..1339 in
 * flight (0x59538). The burst's pictures are not traced: 476..479, the
 * ring run beside the flag, stands in. */
enum {
    Z_GRENADE_SPRITE = 1336, Z_GRENADE_FRAMES = 4, Z_GRENADE_DAMAGE = 0x32,
    Z_BLAST_SPRITE = 476, Z_BLAST_FRAMES = 4,
};

enum {
    Z_CRANE_BUILDING, Z_CRANE_SOUTH, Z_CRANE_WEST, Z_CRANE_NORTH, Z_CRANE_EAST, Z_CRANE_SITES,
    Z_CRANE_POSES = 12, Z_CRANE_HOOKS = 8, Z_CRANE_VARIANTS = 12,
    Z_CRANE_WORK_FRAME = 2 * Z_CRANE_POSES,
    Z_CRANE_SITE_FRAMES = Z_CRANE_WORK_FRAME + Z_CRANE_HOOKS * Z_CRANE_VARIANTS,
};

typedef enum {
    S_NULL,
    S_FORT,
    S_FORT_CPU,
    S_FORT_WRECK,
    S_FORT_CPU_WRECK,
#define Z_BUILDING(native, type, label, w, h, ...) S_##type,
#include "buildings.inc"
#undef Z_BUILDING
#define Z_OBJECT(native, type, label, sprite, flags, w, h, dead) S_##type,
#include "objects.inc"
#undef Z_OBJECT
#define Z_UNIT(t, type, ...) S_##type##_STND, S_##type##_WALK, S_##type##_FIRE, \
    S_##type##_SHOT, S_##type##_DIE, S_##type##_DEAD, S_##type##_THROW, S_##type##_TOSS, \
    S_##type##_CHEER, S_##type##_KNOCK, S_##type##_RISE,
#include "units.inc"
#undef Z_UNIT
    S_FLAG,
    S_GRENADE,
    S_GRENADE_BLAST,
    S_GRENADE_SMOKE,
    S_CLIFF,
    S_BRIDGE,
    S_BRIDGE_DEBRIS,
    S_BRIDGE_DEBRIS_LAST = S_BRIDGE_DEBRIS + 9,
#define Z_BUILDING(native, type, ...) S_##type##_WRECK,
#include "buildings.inc"
#undef Z_BUILDING
    S_CRANE_WORK,
    S_BRIDGE_REBUILD,
    S_SHELL, S_SHELL_BLAST, S_BOX_WAIT, S_BOX_BLAST,
    S_PYRO_FLAME, S_PYRO_RECOVER,
    S_WATER, S_WATER_BLAST, S_WATER_HIT, S_SHELL_HIT, S_GRENADE_HIT,
    S_BULLET,
    S_PYRO_PROJECTILE, S_GROUND_FIRE, S_INHABITANT, S_INHABITANT_BURST,
    S_BRIDGE_REBUILD_DONE, S_BUILDING_REBUILD_DONE,
    S_IMPACT_FRAGMENT,
    NUMSTATES
} statenum_t;

/* Object types come first, so native OBJECTnn.DAT type n is type n + 1. */
enum {
    MT_NULL,
#define Z_OBJECT(native, type, label, sprite, flags, w, h, dead) MT_##type,
#include "objects.inc"
#undef Z_OBJECT
    MT_FORT,
#define Z_BUILDING(native, type, label, w, h, ...) MT_##type,
#include "buildings.inc"
#undef Z_BUILDING
    MT_UNITS, /* Units follow in ROBOTS.DAT weapon order: T is MT_UNITS + T. */
#define Z_UNIT(t, type, ...) MT_UNIT_##type = MT_UNITS + t,
#include "units.inc"
#undef Z_UNIT
    MT_UNITS_END,
    MT_FLAG = MT_UNITS_END, /* A territory's flag (draw_flags, 0x2aade). */
    MT_GRENADE,             /* A thrown grenade in flight. */
    MT_CLIFF,
    MT_BRIDGE,
    MT_BRIDGE_DEBRIS,
    MT_SHELL,
    MT_BOX_BLAST,
    MT_BUILDING_DEBRIS,
    MT_BUILDING_REBUILD,
    MT_WATER,
    MT_BULLET,
    MT_PYRO_PROJECTILE,
    MT_GROUND_FIRE,
    MT_INHABITANT,
    MT_INHABITANT_BURST,
    MT_IMPACT_FRAGMENT,
    NUMMOBJTYPES
};

extern const char *const sprnames[NUMSPRITES];
extern const state_t states[NUMSTATES];
extern const mobjinfo_t mobjinfo[NUMMOBJTYPES];
extern const gameinfo_t game_info;

#endif
