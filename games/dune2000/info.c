#include "engine.h"
#include "info.h"

const char *const sprnames[1] = { NULL };

const state_t states[NUMSTATES] = {
    [S_NULL] = { 0, 0, 0, -1, NULL, S_NULL, 0, NULL },
};

const mobjinfo_t mobjinfo[1] = { { 0 } };

const gameinfo_t game_info = {
    sprnames,
    0,
    states,
    NUMSTATES,
    mobjinfo,
    0,
    S_NULL,
    RTS_STATE_COORDS_GROUND_OFFSET,
    { .style = SELECTION_STYLE_DEFAULT },
};
