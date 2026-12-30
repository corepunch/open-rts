#ifndef __MOBJ_DATA__
#define __MOBJ_DATA__

enum { Z_CREW_MAX = 21 }; /* ROBOTS.DAT group has 21 member slots. */
enum { Z_BULLET_SLOTS = 200 }; /* ZED.EXE 0x5b021. */
enum { Z_OBJECT_SLOTS = 200 }; /* 0x4a5d7, placed objects and effects. */
enum { Z_AMBIENT_SLOTS = 100 }; /* 0x889fc, independent of placed objects. */
enum { Z_PARTICLE_SLOTS = 2000 }; /* 0x6e0f1; represented particles only. */
enum { Z_FLIGHT_SLOTS = 50 }; /* 0x592a8, shared by arcs, rockets, water and flames. */
enum { Z_GUN_STOCK = 4 }; /* Native building +0x4b..+0x4e. */
typedef struct { int hp; uint16_t robot; uint8_t type, grenades, home, flame_phase, zero; bool manufactured; } zcrew_t;
typedef struct { fixed3_t position; uint32_t target; int order; } zroute_step_t;
typedef struct {
    zroute_step_t steps[MAXWAYPOINTS];
    uint32_t target;
    int active;
    uint8_t count, owner;
} zroute_t;
enum { Z_DETOUR_TRAVEL = 1, Z_DETOUR_CHEER = 2 };
typedef struct {
    fixed2_t resume;
    uint32_t target, claimant;
    uint8_t phase, cooldown;
} zdetour_t;
typedef struct {
    ivec2_t start, direction;
    int remaining, major, minor, error, height, range, speed;
    int segment, segment_length, arc, sample;
    bool vertical;
} zgrenade_t;
typedef struct {
    ivec2_t direction;
    int remaining, major, minor, error, height;
    bool vertical;
} zflame_t;
typedef struct {
    int damage, frame;
    uint32_t native_step;
    uint8_t lifetime, sprite, frame_count;
} zfire_t;
typedef struct {
    int16_t x, y, home_x, home_y;
    uint16_t delay;
    uint8_t species, facing, pose, frame, timer, distance, grace, pause, flags, repeats;
} zinhabitant_t;
typedef struct {
    ivec2_t origin, position, velocity;
    int height, rise, ticks;
    uint16_t slot, sprite;
    int8_t rotation;
    uint8_t kind, samples;
    union { uint8_t lifetime, scale; }; /* Point lifetime or projected sprite scale. */
} zdebris_t;

/* A replaced path, AI reroute or arrival ends the response. Completing a
 * deferred plan installs the original order, so retain its speed bonus.
 * The ticker handles failed plans which leave the actor without an order. */
void Z_EndFlameResponse(mobj_t *unit);
#define MOBJ_GAME_CLEAR_MOVE(unit) do { \
    if ((unit)->z.flame_response && !(unit)->movement.plan_pending) Z_EndFlameResponse(unit); \
} while (0)

/* A robot sent to drive an empty vehicle or gun names it in `board`; a
 * manned one keeps its driver's weapon type + 1 in `driver`. Robots of a
 * starting group share a `squad` and the `grenades` its crates gave them.
 * A flag carries its territory + 1 and the tics before it can be taken
 * again. */
#define MOBJ_GAME_FIELDS struct { \
    zroute_t route; /* Player order queue, or a factory's rally template. */ \
    zdetour_t detour; /* Interaction reservation and interrupted goal. */ \
    uint32_t board; \
    uint32_t rating; /* Native building +0x0c production technology. */ \
    int32_t rebuild_stock; uint16_t rebuild_setting; /* BUILD +0x45 / +0x49. */ \
    union { \
        zdebris_t debris; \
        zinhabitant_t inhabitant; \
    }; \
    uint8_t ambient_slot; /* One-based, zero for all other thinkers. */ \
    struct { ivec2_t start, direction; int remaining, major, minor, error, height, speed, range, sprite; bool vertical; uint8_t bullet_slot; } water; \
    uint8_t flight_slot; /* One-based, released on impact. */ \
    zgrenade_t grenade; \
    zflame_t flame; \
    zfire_t fire; \
    uint32_t service; /* Stable target ID for a crane or vehicle at a repair bay. */ \
    int service_work; /* Work on a wreck, crane animation phase, or negative repair stock. */ \
    uint16_t cliff_bit; \
    uint16_t robot; /* ROBOTS.DAT record + 1, retained for native AI valuation. */ \
    uint8_t cliff_block, home; \
    uint8_t object, building, object_slot, object_hp; /* Native OBJECT type, slot and effect health. */ \
    uint8_t object_terrain; bool object_stamped; /* Effect +0x14, before its terrain mark. */ \
    uint8_t driver, squad, squad_slot, formation, formation_direction, grenades, territory, flame_phase; \
    bool formation_active, formation_rejoin, flag_runner; \
    bool flame_response; uint8_t speed_bonus; /* Unit +0x62 bit 6 and +0x89. */ \
    uint8_t gun_count, guns[Z_GUN_STOCK]; /* Stored weapon types + 1, newest first. */ \
    uint8_t crew_count; zcrew_t crew[Z_CREW_MAX]; \
    uint8_t crew_hurt; /* Damage the driver has taken from bullets. */ \
    uint8_t body_speed, body_base_speed, body_fire, body_accuracy; bool body_tracked; /* Mutable native stats. */ \
    uint8_t bridge; /* BRIDGEnn.DAT slot + 1. */ \
    uint8_t service_ticks; /* Service animation, pending bridge effects, or repair bay HP clock. */ \
    bool manufactured; /* CPU unit flag 0x10, set by 0x5103e. */ \
    bool just_left_cannon; /* Zod voluntary ejection suppresses automatic cannon entry. */ \
    int hold; \
    uint8_t point_mode, point_phase, point_shots; bool point_throw; /* p_point.c coordinate attack. */ \
    ivec2_t point; \
    uint8_t pattern_level, pattern_cursor; /* Next step at +0x20 for fixed-gun lead. */ \
    bool zero_hp; /* Native hp is exactly zero: alive, and the next hit kills. */ \
    uint8_t next_nozzle, spray; /* Fire Truck: next octant and paired launches left. */ \
} z;
#define MOBJ_GAME_CHECKSUM(HASH, mo) do { \
    HASH((mo)->z.route.count); HASH((mo)->z.route.active); HASH((mo)->z.route.owner); HASH((mo)->z.route.target); \
    HASH((mo)->z.detour.resume.x); HASH((mo)->z.detour.resume.y); \
    HASH((mo)->z.detour.target); HASH((mo)->z.detour.claimant); \
    HASH((mo)->z.detour.phase); HASH((mo)->z.detour.cooldown); \
    for (int zi = 0; zi < (mo)->z.route.count && zi < MAXWAYPOINTS; ++zi) { \
        HASH((mo)->z.route.steps[zi].order); HASH((mo)->z.route.steps[zi].target); \
        HASH((mo)->z.route.steps[zi].position.x); HASH((mo)->z.route.steps[zi].position.y); HASH((mo)->z.route.steps[zi].position.z); \
    } \
    HASH((mo)->z.board); HASH((mo)->z.rating); HASH((mo)->z.driver); HASH((mo)->z.squad); HASH((mo)->z.squad_slot); HASH((mo)->z.formation); HASH((mo)->z.formation_direction); HASH((mo)->z.formation_active); HASH((mo)->z.formation_rejoin); HASH((mo)->z.flag_runner); HASH((mo)->z.grenades); HASH((mo)->z.flame_phase); \
    HASH((mo)->z.just_left_cannon); \
    HASH((mo)->z.flame_response); HASH((mo)->z.speed_bonus); \
    HASH((mo)->z.rebuild_stock); HASH((mo)->z.rebuild_setting); \
    HASH((mo)->z.ambient_slot); \
    if ((mo)->z.ambient_slot) { \
        const zinhabitant_t *za = &(mo)->z.inhabitant; \
        HASH(za->x); HASH(za->y); HASH(za->home_x); HASH(za->home_y); HASH(za->delay); \
        HASH(za->species); HASH(za->facing); HASH(za->pose); HASH(za->frame); HASH(za->timer); \
        HASH(za->distance); HASH(za->grace); HASH(za->pause); HASH(za->flags); HASH(za->repeats); \
    } else { \
        HASH((mo)->z.debris.origin.x); HASH((mo)->z.debris.origin.y); \
        HASH((mo)->z.debris.position.x); HASH((mo)->z.debris.position.y); \
        HASH((mo)->z.debris.velocity.x); HASH((mo)->z.debris.velocity.y); \
        HASH((mo)->z.debris.height); HASH((mo)->z.debris.rise); HASH((mo)->z.debris.ticks); \
        HASH((mo)->z.debris.kind); HASH((mo)->z.debris.samples); HASH((mo)->z.debris.slot); \
        HASH((mo)->z.debris.sprite); HASH((mo)->z.debris.rotation); \
        HASH((mo)->z.debris.lifetime); \
    } \
    HASH((mo)->z.water.bullet_slot); HASH((mo)->z.flight_slot); \
    HASH((mo)->z.water.start.x); HASH((mo)->z.water.start.y); \
    HASH((mo)->z.water.direction.x); HASH((mo)->z.water.direction.y); HASH((mo)->z.water.remaining); \
    HASH((mo)->z.water.major); HASH((mo)->z.water.minor); HASH((mo)->z.water.error); \
    HASH((mo)->z.water.height); HASH((mo)->z.water.speed); HASH((mo)->z.water.range); HASH((mo)->z.water.sprite); HASH((mo)->z.water.vertical); \
    HASH((mo)->z.grenade.start.x); HASH((mo)->z.grenade.start.y); \
    HASH((mo)->z.grenade.direction.x); HASH((mo)->z.grenade.direction.y); \
    HASH((mo)->z.grenade.remaining); HASH((mo)->z.grenade.major); HASH((mo)->z.grenade.minor); HASH((mo)->z.grenade.error); \
    HASH((mo)->z.grenade.height); HASH((mo)->z.grenade.range); HASH((mo)->z.grenade.speed); \
    HASH((mo)->z.grenade.segment); HASH((mo)->z.grenade.segment_length); HASH((mo)->z.grenade.arc); \
    HASH((mo)->z.grenade.sample); HASH((mo)->z.grenade.vertical); \
    HASH((mo)->z.flame.direction.x); HASH((mo)->z.flame.direction.y); \
    HASH((mo)->z.flame.remaining); HASH((mo)->z.flame.major); HASH((mo)->z.flame.minor); \
    HASH((mo)->z.flame.error); HASH((mo)->z.flame.height); HASH((mo)->z.flame.vertical); \
    HASH((mo)->z.fire.damage); HASH((mo)->z.fire.lifetime); HASH((mo)->z.fire.frame); HASH((mo)->z.fire.native_step); \
    HASH((mo)->z.fire.sprite); HASH((mo)->z.fire.frame_count); \
    HASH((mo)->z.territory); HASH((mo)->z.hold); \
    HASH((mo)->z.gun_count); for (int z_g = 0; z_g < (mo)->z.gun_count && z_g < Z_GUN_STOCK; ++z_g) HASH((mo)->z.guns[z_g]); \
    HASH((mo)->z.cliff_block); HASH((mo)->z.cliff_bit); HASH((mo)->z.home); \
    HASH((mo)->z.robot); HASH((mo)->z.object); HASH((mo)->z.building); HASH((mo)->z.object_slot); HASH((mo)->z.object_hp); HASH((mo)->z.crew_hurt); \
    HASH((mo)->z.object_terrain); HASH((mo)->z.object_stamped); \
    HASH((mo)->z.service); HASH((mo)->z.service_work); HASH((mo)->z.bridge); HASH((mo)->z.service_ticks); \
    HASH((mo)->z.body_speed); HASH((mo)->z.body_base_speed); HASH((mo)->z.body_fire); HASH((mo)->z.body_accuracy); HASH((mo)->z.body_tracked); \
    HASH((mo)->z.pattern_level); HASH((mo)->z.pattern_cursor); \
    HASH((mo)->z.next_nozzle); HASH((mo)->z.spray); \
    HASH((mo)->z.manufactured); HASH((mo)->z.zero_hp); \
    HASH((mo)->z.point_mode); HASH((mo)->z.point_phase); HASH((mo)->z.point_shots); HASH((mo)->z.point_throw); \
    HASH((mo)->z.point.x); HASH((mo)->z.point.y); \
    HASH((mo)->z.crew_count); \
    for (int z_i = 0; z_i < (mo)->z.crew_count && z_i < Z_CREW_MAX; ++z_i) { \
        HASH((mo)->z.crew[z_i].hp); HASH((mo)->z.crew[z_i].zero); HASH((mo)->z.crew[z_i].robot); HASH((mo)->z.crew[z_i].type); \
        HASH((mo)->z.crew[z_i].grenades); HASH((mo)->z.crew[z_i].home); HASH((mo)->z.crew[z_i].flame_phase); HASH((mo)->z.crew[z_i].manufactured); \
    } \
} while (0)

#endif
