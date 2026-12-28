#ifndef OPEN_RTS_GAMES_DARK_COLONY_GAME_CONFIG_H
#define OPEN_RTS_GAMES_DARK_COLONY_GAME_CONFIG_H
/* Compile-time shape of this game's engine build. Shared code tests these
 * capability macros and these level fields; it never names the game. */
#include "native.h"

#define RTS_MODULE_DARK_COLONY 1
#define RTS_AUTHORED_EXIT 1
#define RTS_ROLLBACK 1
#define RTS_ROLLBACK_DIAGNOSTICS 1
#define RTS_MAX_PRODUCTION_QUEUE 50
#define LEVEL_GAME_FIELDS \
    uint8_t                               alliance_offers[2][DC_PLAYER_COUNT]; \
    uint16_t                              slot_end; \
    uint32_t                              resource_digest; \
    uint32_t                              peace[DC_PLAYER_COUNT]; \
    struct dc_animations_s               *animations; \
    struct { uint8_t selected, queued; }  purchases[DC_PLAYER_COUNT][DC_DEPEND_ROWS]; /* native DEPEND rows. */ \
    int                                   exo_income[DC_PLAYER_COUNT]; /* credits per 16 native ticks while the base stands (team +0xe1c) */
#endif // OPEN_RTS_GAMES_DARK_COLONY_GAME_CONFIG_H
