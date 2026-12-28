#ifndef OPEN_RTS_GAMES_WARCRAFT_2_MOBJ_DATA_H
#define OPEN_RTS_GAMES_WARCRAFT_2_MOBJ_DATA_H

typedef struct {
    uint32_t target;
    union {
        int tics;    /* worker helping a builder */
        int strokes; /* repaired structure, shared by every repairer */
    };
} w2_repair_t;

/* the first saved word is shared by three mutually exclusive tasks
 * for a lumber worker, a computer producer and a posted fighter.
 * A worker's building job is its own: the type and top-left cell it was
 * sent to build, the site it works inside, and how often it re-approached.
 * A structure under construction carries the time left, the whole build
 * time and the builder inside it. A computer's transport carries its
 * ferry job: gathering, sailing, then landing troops at `to`. */
#define MOBJ_GAME_FIELDS struct { \
    union {                \
        int chops;         \
        int ai_delay;      \
        int guard_post;    \
    };                     \
    int      build_phase;  \
    uint16_t build_type;   \
    ivec2_t  build_cell;   \
    uint32_t site;         \
    union {                \
        int build_tries;   \
        int build_progress;\
    };                     \
    int build_left_tics, build_tics; uint32_t builder; \
    w2_repair_t repair;       \
    bool        stand_ground; \
    uint8_t     march;        \
    uint8_t     escorted;     \
    uint8_t     seat;         \
    uint32_t    fire;         \
    struct { int phase, wait; ivec2_t to; } ferry; \
    uint16_t mana;          \
    uint16_t recovery;      \
    int      buffs[5];      \
    int      ttl;           \
    struct { int spell; uint32_t target; fixed3_t position; } cast; \
    struct {                \
        bool     active;    \
        bool     wall;      \
        uint8_t  delay;     \
        fixed3_t position;  \
    } ground;               \
    struct {                 \
        int       kind;      \
        int       age;       \
        int       clock;     \
        int       basic;     \
        int       piercing;  \
        int       mask;      \
        int       bounces;   \
        uint32_t  subject;   \
        union {              \
            fixed3_t end;    \
            ivec2_t  flight; \
        };                   \
    } fx;                    \
} w2;
#define MOBJ_GAME_CHECKSUM(HASH, mo) do { \
    HASH((mo)->w2.chops); HASH((mo)->w2.build_phase); HASH((mo)->w2.build_type); \
    HASH((mo)->w2.build_cell.x); HASH((mo)->w2.build_cell.y); HASH((mo)->w2.site); \
    HASH((mo)->w2.build_left_tics); HASH((mo)->w2.builder); \
    HASH((mo)->w2.build_tics); HASH((mo)->w2.build_tries); \
    HASH((mo)->w2.repair.target); HASH((mo)->w2.repair.tics); HASH((mo)->w2.stand_ground | (mo)->w2.march << 8 | (mo)->w2.escorted << 16 | (uint32_t)(mo)->w2.seat << 24); \
    HASH((mo)->w2.ferry.phase); HASH((mo)->w2.ferry.wait); \
    HASH((mo)->w2.ferry.to.x); HASH((mo)->w2.ferry.to.y); \
    HASH((mo)->w2.fire); HASH((mo)->w2.fx.kind); HASH((mo)->w2.fx.age); HASH((mo)->w2.fx.clock); \
    HASH((mo)->w2.fx.basic); HASH((mo)->w2.fx.piercing); HASH((mo)->w2.fx.mask); HASH((mo)->w2.fx.bounces); \
    HASH((mo)->w2.fx.subject); HASH((mo)->w2.fx.end.x); HASH((mo)->w2.fx.end.y); \
    HASH((mo)->w2.fx.end.z); \
    HASH((mo)->w2.mana | (uint32_t)(mo)->w2.recovery << 16); HASH((mo)->w2.ttl); \
    for (int b = 0; b < 5; ++b) { \
        HASH((mo)->w2.buffs[b]); \
    } \
    HASH((mo)->w2.cast.spell); HASH((mo)->w2.cast.target); \
    HASH((mo)->w2.cast.position.x); HASH((mo)->w2.cast.position.y); \
    HASH((mo)->w2.cast.position.z); \
    HASH((mo)->w2.ground.active ? 1 | (mo)->w2.ground.wall << 8 | (mo)->w2.ground.delay << 16 : 0); \
    HASH((mo)->w2.ground.position.x); \
    HASH((mo)->w2.ground.position.y); HASH((mo)->w2.ground.position.z); \
} while (0)

#endif /* OPEN_RTS_GAMES_WARCRAFT_2_MOBJ_DATA_H */
