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

enum {
    MT_NONE,
    D2K_UNIT_TYPES = 30,
    D2K_BUILDING_TYPES = 62,
    NUMSPRITES = D2K_UNIT_TYPES + D2K_BUILDING_TYPES,
    NUMMOBJTYPES = 1 + NUMSPRITES,
    S_NULL = 0,
    NUMSTATES = 1 + NUMSPRITES * 3,
};

extern const char *const sprnames[NUMSPRITES];
extern const state_t states[NUMSTATES];
extern const mobjinfo_t mobjinfo[NUMMOBJTYPES];
extern const mobjtype_t d2k_actor_types[NUMSPRITES];
extern const gameinfo_t game_info;

#endif
