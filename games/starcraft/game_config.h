#ifndef GAME_CONFIG_H
#define GAME_CONFIG_H
/* Compile-time shape of this game's engine build. Shared code tests these
 * capability macros and these level fields; it never names the game. */
#define RTS_MODULE_STARCRAFT 1
#define RTS_LOCAL_ALLEGIANCE 1
#define RTS_MAX_PRODUCTION_QUEUE 5
#define RTS_QUEUED_ORDERS 1
#define LEVEL_GAME_FIELDS
/* Native waitrand frame bounds, facing plus one and setflipstate. */
#define STATE_GAME_FIELDS uint8_t wait_min, wait_max, dir1; bool flip;
#endif
