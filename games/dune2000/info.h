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

typedef enum {
    NUMSPRITES = 0
} spritenum_t;

typedef enum {
    S_NULL,
    NUMSTATES
} statenum_t;

enum {
    MT_NONE,
    NUMMOBJTYPES
};

extern const char *const sprnames[NUMSPRITES > 0 ? NUMSPRITES : 1];
extern const state_t states[NUMSTATES];
extern const mobjinfo_t mobjinfo[NUMMOBJTYPES > 0 ? NUMMOBJTYPES : 1];
extern const gameinfo_t game_info;

#endif
