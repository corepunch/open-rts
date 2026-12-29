#ifndef GAME_CONFIG_H
#define GAME_CONFIG_H
/* Compile-time shape of this game's engine build. Shared code tests these
 * capability macros and these level fields; it never names the game. */
#define RTS_MODULE_STARCRAFT 1
#define RTS_LOCAL_ALLEGIANCE 1
#define RTS_MAX_PRODUCTION_QUEUE 5
#define RTS_QUEUED_ORDERS 1
#define LEVEL_GAME_FIELDS
/* One 24 Hz simulation clock. A script started by a thinker can also be
 * visited later on that same tic. Count exactly the frames that visit sees. */
#define SC_FRAME_AT(tick) ((int)((int64_t)(tick) * 24 / RTS_TICRATE))
#define SC_TIC_FRAMES (SC_FRAME_AT(leveltime) - SC_FRAME_AT(leveltime - 1))
#define STATE_TIC_STEP(state) ((state)->native_wait ? SC_TIC_FRAMES : 1)
/* Native waitrand frame bounds, facing plus one and setflipstate. */
#define STATE_GAME_FIELDS uint8_t wait_min, wait_max, dir1; bool flip : 1, native_wait : 1;
#endif
