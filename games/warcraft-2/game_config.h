#ifndef OPEN_RTS_GAMES_WARCRAFT_2_GAME_CONFIG_H
#define OPEN_RTS_GAMES_WARCRAFT_2_GAME_CONFIG_H

#include <stdint.h>

#define RTS_MUSIC_MP3 1
/* Compile-time shape of this game's engine build. Shared code tests these
 * capability macros and these level fields; it never names the game. */
#define RTS_MODULE_WARCRAFT_2 1
#define RTS_ROLLBACK 1
#define RTS_QUEUED_ORDERS 1
#define RTS_LOCAL_ALLEGIANCE 1
#define RTS_MAX_PRODUCTION_QUEUE 9

/* persistent movement orders from the CD dispatcher at 0x8436c */
enum { W2_FOLLOW = 6, W2_ADVANCE = 10 };
/* explicit friendly target, in TC_ATTACK.product and the saved march byte */
enum { W2_FORCE_ATTACK = 1 };

/* a frame of MAINDAT 278, up to and including the wait instruction */
typedef struct {
    uint8_t row;
    uint8_t pixels;
    uint8_t wait;
    uint8_t flags;
} w2_step_t;
/* CD programs can revisit poses and skip a one-time introduction. */
#define STATE_GAME_FIELDS const w2_step_t *steps; int repeat;
#define STATE_HAS_PROGRAM(state) ((state)->steps != NULL)
#define STATE_PROGRAM_TICS(state, frame) ((state)->steps[frame].wait)
enum { W2_STEP_WAIT = 15, W2_STEP_RELEASE = 16, W2_STEP_KEEP = 32, W2_STEP_NEUTRAL = 64 };

/* Historical counters for the result scene (p_stats.c). Part of the
 * simulation, the lockstep checksum and saved games. Resources are indexed
 * gold, lumber, oil. */
typedef struct { int units, buildings, resources[3], kills, razings, score; } w2_tally_t;
/* fields are bytes so lobby options and replay headers agree on every host */
typedef struct {
    uint8_t stock, start, fog, reveal, difficulty, opponents, strategy, race, terrain;
    uint8_t teams[8];
    uint8_t shuffle, campaign, orc;
} w2_setup_t;

typedef struct {
    w2_setup_t setup;
    uint32_t   allies[8], neutral[8], crazy[8];
    int32_t    lost[8];
    uint8_t    had_hall, revealed;
    uint8_t    configured;
} w2_match_t;

#define LEVEL_GAME_FIELDS \
    w2_match_t w2_match; \
    uint64_t w2_research[8]; \
    w2_tally_t w2_tally[8];
#endif /* OPEN_RTS_GAMES_WARCRAFT_2_GAME_CONFIG_H */
