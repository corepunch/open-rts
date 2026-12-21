#ifndef OPEN_RTS_GAMES_DARK_COLONY_MOBJ_DATA_H
#define OPEN_RTS_GAMES_DARK_COLONY_MOBJ_DATA_H

enum { DROPSHIP_MAX_PAYLOAD_TYPES = 5 };
enum { DC_SHIP_LEGACY, DC_SHIP_DESCEND, DC_SHIP_TURN, DC_SHIP_MOVE, DC_SHIP_ALIGN, DC_SHIP_UNLOAD, DC_SHIP_ASCEND, DC_SHIP_LAUNCH, DC_SHIP_BUILD_IN, DC_SHIP_BUILD_OUT };
enum { DC_BUILD_IDLE, DC_BUILD_WAITING, DC_BUILD_APPROACH, DC_BUILD_INSTALL, DC_BUILD_DEPART, DC_BUILD_DIRECT, DC_BUILD_UPGRADE };
typedef struct { int type; int count; } DropshipPayload;

typedef struct {
    ivec2_t         origin;
    DropshipPayload payload[DROPSHIP_MAX_PAYLOAD_TYPES];
    uint8_t         payload_count;
    uint8_t         stage;
    uint8_t         vertical;
    uint8_t         heading;
    uint8_t         payload_index;
    uint8_t         reserved;
    uint16_t        steps;
    int             released_count;
} dc_drop_t;

_Static_assert(sizeof(dc_drop_t) == 60, "preserve saved payload offsets");

/* a dropship carries passengers and never executes ordinary ground
 * orders. Keep the existing stride even in wasm32 saves. */
typedef struct {
    fixed2_t ground;
    uint16_t factor;
    uint8_t  inspired;
    uint8_t  bombard;
    union {
        uint16_t research_ticks;
        uint16_t dock_ticks;
        uint16_t crowded_gate;
        uint16_t guard_hp;
    };
    union {
        struct {
            uint8_t artifact_count;
            uint8_t artifacts[10];
        };
        struct {
            uint8_t spotted_by;
            uint8_t spotted_for;
            uint8_t seen_city[DC_PLAYER_COUNT];
            uint8_t push;
        };
    };
    uint8_t  rejoin;
    uint16_t slot;
    // the field coverage mask and ordinary actor state are mutually exclusive
    union {
        uint32_t blocked[2];
        struct {
            uint8_t  blood_wait;
            uint8_t  blood_pending;
            union {
                uint16_t transition;
                struct {
                    uint8_t build_stage;
                    uint8_t build_turns;
                };
            };
            uint16_t active_x;
            uint16_t active_y;
        };
    };
    uint8_t  habitat;
    uint8_t  confused;
    uint8_t  rebounds;
    union {
        uint8_t wait;
        uint8_t guard_order;
    };
    uint16_t distance;
    int16_t  velocity[3];
    uint32_t link;
    uint8_t  guard_wait;
    uint8_t  guard_checks;
    uint8_t  guard_facing;
    uint8_t  turning;
    uint8_t  cell_x;
    uint8_t  cell_y;
    uint8_t  heading;
    uint8_t  remaining;
} dc_special_t;

_Static_assert(sizeof(dc_special_t) <= sizeof(dc_drop_t), "keep the old actor stride");

// the release effect carries the producer ID instead of a troop animation
typedef struct {
    uint8_t sequence;
    uint8_t frame;
    uint8_t timer;
    uint8_t mode;
} dc_animation_t;

#define MOBJ_GAME_FIELDS \
    union { \
        dc_drop_t    drop; \
        dc_special_t special; \
    }; \
    int      resource_vent_index; \
    union { \
        uint32_t       producer_id; \
        dc_animation_t anim; \
    }; \
    int      repair_wait; \
    uint8_t  ability_charge; \
    uint8_t  capturable; \
    uint16_t trip_cell;

// a directly placed saucer uses a regular mobile slot
#define DC_DROP_FLIGHT(actor) ((actor)->native_type_id == DC_TYPE_DROPSHIP || ((actor)->native_type_id == DC_TYPE_SAUCER && ((actor)->traits & MF_NOBLOCKMAP)))

#define MOBJ_GAME_CLEAR_MOVE(actor) do { \
    if (!DC_DROP_FLIGHT(actor)) { \
        (actor)->special.rejoin    = 0; \
        (actor)->special.remaining = 0; \
        if ((actor)->native_type_id != DC_TYPE_HYYK && ((actor)->special.guard_order == DC_GUARD_APPROACH || (actor)->special.guard_order == DC_GUARD_YIELD)) { \
            (actor)->special.guard_order = DC_GUARD_IDLE; \
        } \
    } \
} while (0)

#define MOBJ_GAME_CHECKSUM(HASH, actor) do { \
    if (!DC_DROP_FLIGHT(actor) && (actor)->special.slot) { \
        HASH((actor)->special.slot); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->native_type_id != DC_TYPE_RESEARCH_SITE && (actor)->special.push) { \
        HASH((actor)->special.push); \
    } \
    if ((actor)->native_type_id == DC_TYPE_PETRA7_VENT) { \
        HASH((actor)->special.dock_ticks); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->native_type_id != DC_TYPE_RESEARCH_SITE && (actor)->native_type_id != DC_TYPE_PETRA7_VENT && (actor)->special.guard_hp) { \
        HASH((actor)->special.guard_hp); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->native_type_id != DC_TYPE_RESEARCH_SITE && (actor)->special.spotted_for) { \
        HASH((actor)->special.spotted_by); \
        HASH((actor)->special.spotted_for); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->native_type_id != DC_TYPE_HYYK && (actor)->special.guard_order) { \
        HASH((actor)->special.guard_order); \
    } \
    if ((actor)->movement.path.count) { \
        const navpath_t *route_ = &(actor)->movement.path; \
        HASH(route_->count); \
        HASH(route_->current); \
        HASH(route_->complete); \
        HASH(route_->goal.x); \
        HASH(route_->goal.y); \
        HASH((actor)->special.rejoin); \
        HASH((actor)->movement.stuck_tics); \
        for (int step_ = route_->current; step_ < route_->count; ++step_) { \
            HASH(route_->points[step_].x); \
            HASH(route_->points[step_].y); \
        } \
    } \
    HASH((actor)->ability_charge); \
    HASH((actor)->repair_wait); \
    if ((actor)->native_type_id == DC_TYPE_FIELD) { \
        HASH((actor)->special.blocked[0]); \
        HASH((actor)->special.blocked[1]); \
    } else if ((actor)->native_type_id == DC_TYPE_RESEARCH_SITE) { \
        HASH((actor)->special.research_ticks); \
        HASH((actor)->special.artifact_count); \
        for (int item = 0; item < (actor)->special.artifact_count && item < 10; ++item) { \
            HASH((actor)->special.artifacts[item]); \
        } \
    } else if (DC_DROP_FLIGHT(actor)) { \
        HASH((actor)->drop.origin.x); \
        HASH((actor)->drop.origin.y); \
        HASH((actor)->drop.stage); \
        HASH((actor)->drop.vertical); \
        HASH((actor)->drop.heading); \
        HASH((actor)->drop.steps); \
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
    if (!DC_DROP_FLIGHT(actor) && ((actor)->special.habitat || (actor)->special.confused || (actor)->special.rebounds || (actor)->special.distance)) { \
        HASH((actor)->special.habitat); \
        HASH((actor)->special.confused); \
        HASH((actor)->special.rebounds); \
        HASH((actor)->special.wait); \
        HASH((actor)->special.distance); \
        for (int axis = 0; axis < 3; ++axis) { \
            HASH((actor)->special.velocity[axis]); \
        } \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->native_type_id != DC_TYPE_FIELD && ((actor)->special.blood_pending || (actor)->special.blood_wait)) { \
        HASH((actor)->special.blood_pending); \
        HASH((actor)->special.blood_wait); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->native_type_id != DC_TYPE_FIELD && ((actor)->special.transition || (actor)->special.active_x || (actor)->special.active_y)) { \
        HASH((actor)->special.transition); \
        HASH((actor)->special.active_x); \
        HASH((actor)->special.active_y); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->special.link) { \
        HASH((actor)->special.link); \
    } \
    if (!DC_DROP_FLIGHT(actor) && ((actor)->special.guard_wait || (actor)->special.guard_checks || (actor)->special.turning)) { \
        HASH((actor)->special.guard_wait); \
        HASH((actor)->special.guard_checks); \
        HASH((actor)->special.turning); \
        HASH((actor)->special.guard_facing); \
    } \
    if (!DC_DROP_FLIGHT(actor) && (actor)->special.remaining) { \
        HASH((actor)->special.cell_x); \
        HASH((actor)->special.cell_y); \
        HASH((actor)->special.heading); \
        HASH((actor)->special.remaining); \
    } \
    if ((actor)->trip_cell || (actor)->capturable) { \
        HASH(((uint32_t)(actor)->capturable << 16) | (actor)->trip_cell); \
    } \
} while (0)

#endif // OPEN_RTS_GAMES_DARK_COLONY_MOBJ_DATA_H
