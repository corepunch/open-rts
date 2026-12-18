#ifndef OPEN_RTS_GAMES_DARK_COLONY_MOBJ_DATA_H
#define OPEN_RTS_GAMES_DARK_COLONY_MOBJ_DATA_H

enum { DROPSHIP_MAX_PAYLOAD_TYPES = 5 };
typedef struct { int type; int count; } DropshipPayload;

typedef struct {
    ivec2_t         origin;
    DropshipPayload payload[DROPSHIP_MAX_PAYLOAD_TYPES];
    int             payload_count;
    int             payload_index;
    int             released_count;
} dc_drop_t;

/* a dropship carries passengers and never executes ordinary ground
 * orders. Keep the existing stride even in wasm32 saves. */
typedef struct {
    fixed2_t ground;
    uint16_t factor;
    uint8_t  inspired;
    uint8_t  bombard;
    uint16_t research_ticks;
    uint8_t  artifact_count;
    uint8_t  artifacts[10];
    uint32_t blocked[2];
} dc_special_t;

_Static_assert(sizeof(dc_special_t) <= sizeof(dc_drop_t), "keep the old actor stride");

#define MOBJ_GAME_FIELDS \
    union { \
        dc_drop_t    drop; \
        dc_special_t special; \
    }; \
    int      resource_vent_index; \
    uint32_t producer_id; \
    int      repair_wait; \
    uint8_t  ability_charge; \
    uint8_t  capturable; \
    uint16_t trip_cell;

#define MOBJ_GAME_CHECKSUM(HASH, actor) do { \
    HASH((actor)->ability_charge); \
    HASH((actor)->repair_wait); \
    if ((actor)->native_type_id == 255) { \
        HASH((actor)->special.blocked[0]); \
        HASH((actor)->special.blocked[1]); \
    } else if ((actor)->native_type_id == 37) { \
        HASH((actor)->special.research_ticks); \
        HASH((actor)->special.artifact_count); \
        for (int item = 0; item < (actor)->special.artifact_count && item < 10; ++item) { \
            HASH((actor)->special.artifacts[item]); \
        } \
    } else if ((actor)->native_type_id == 92) { \
        HASH((actor)->drop.origin.x); \
        HASH((actor)->drop.origin.y); \
        HASH((actor)->drop.payload_index); \
        HASH((actor)->drop.payload_count); \
        HASH((actor)->drop.released_count); \
        for (int payload = 0; payload < DROPSHIP_MAX_PAYLOAD_TYPES; ++payload) { \
            HASH((actor)->drop.payload[payload].type); \
            HASH((actor)->drop.payload[payload].count); \
        } \
    } else if ((actor)->special.inspired || (actor)->special.bombard) { \
        HASH((actor)->special.inspired); \
        HASH((actor)->special.factor); \
        HASH((actor)->special.bombard); \
        HASH((actor)->special.ground.x); \
        HASH((actor)->special.ground.y); \
    } \
    if ((actor)->trip_cell || (actor)->capturable) { \
        HASH(((uint32_t)(actor)->capturable << 16) | (actor)->trip_cell); \
    } \
} while (0)

#endif // OPEN_RTS_GAMES_DARK_COLONY_MOBJ_DATA_H
