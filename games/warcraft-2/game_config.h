#ifndef GAME_CONFIG_H
#define GAME_CONFIG_H
#define RTS_MUSIC_MP3 1
/* Compile-time shape of this game's engine build. Shared code tests these
 * capability macros and these level fields; it never names the game. */
#define RTS_MODULE_WARCRAFT_2 1
#define RTS_LOCAL_ALLEGIANCE 1
#define RTS_MAX_PRODUCTION_QUEUE 9
/* Historical counters for the result scene (p_stats.c). Part of the
 * simulation, the lockstep checksum and saved games. Resources are indexed
 * gold, lumber, oil. */
typedef struct { int units, buildings, resources[3], kills, razings, score; } w2_tally_t;
#define LEVEL_GAME_FIELDS \
    uint64_t w2_research[8]; \
    w2_tally_t w2_tally[8];
#endif
