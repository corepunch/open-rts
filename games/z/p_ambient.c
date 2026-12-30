#include "z_local.h"
#include "info.h"

/* House selection at 0x45a62, 0x87553 and descriptor words at 0x14c309.
 * The water animations share these slots and the same hit-class filter. */
static const uint8_t species[Z_WORLDS][4] = {
    {2,3,11,2}, {15,16,42,15}, {32,32,33,41}, {8,9,10,37}, {18,19,20,52}
};

typedef struct {
    uint16_t walk, flat, look;
    uint8_t frames, hit, stride, class_id;
} inhabitantdef_t;

enum { GOPHER = 5, OPENING = 6, OPEN_HOLE = 12, CLOSING = 13, DIVING = 14 };
enum {
    DESERT_WAKE = 0, DESERT_NORTH = 1, DESERT_DIVE = 7,
    ARCTIC_SWIM = 21, ARCTIC_WAKE = 26, CITY_SWIM = 27, CITY_WAKE = 31,
    ARCTIC_ANIMAL = 35, ARCTIC_SURFACE = 36, DESERT_EAST = 38, DESERT_WEST = 40,
    CITY_ANIMAL = 43, CITY_SURFACE = 44, JUNGLE_FIRST = 45, JUNGLE_ANIMAL = 46,
    JUNGLE_SECOND = 47, JUNGLE_END = 48, JUNGLE_START = 49, JUNGLE_WAKE = 50, JUNGLE_DIVE = 51
};
static const inhabitantdef_t kinds[] = {
    [DESERT_WAKE] = {0x872,0xffff,0,10,0,1,4}, [DESERT_DIVE] = {0x87c,0xffff,0,7,0,0,6},
    [DESERT_NORTH] = {0xdcf,0xffff,0,14,0,1,4}, [DESERT_EAST] = {0xdc1,0xffff,0,14,0,1,4},
    [DESERT_WEST] = {0xda5,0xffff,0,14,0,1,4},
    [ 2] = {2181,2245,2249,4,8,2,0}, [ 3] = {2213,2247,2265,4,6,2,0},
    [GOPHER] = {3419,3515,3519,4,8,1,1}, [OPENING] = {2282,0xffff,0,5,0,0,0},
    [OPEN_HOLE] = {2285,0xffff,0,1,0,0,6}, [CLOSING] = {2285,0xffff,0,4,0,0,6}, [DIVING] = {2286,0xffff,0,4,0,0,6},
    [ 8] = {3660,3708,3692,4,8,2,0}, [ 9] = {2325,2373,2357,4,8,2,0},
    [10] = {3610,3658,3642,4,8,2,0}, [11] = {3451,3517,   0,8,6,1,0},
    [15] = {3770,3818,3802,4,8,1,0}, [16] = {3820,3868,3852,4,8,2,0},
    [18] = {3972,4020,4004,4,8,2,2}, [19] = {4026,4058,4060,4,8,2,0},
    [20] = {4076,4124,4108,4,8,1,0}, [32] = {4494,4692,4526,4,6,1,0},
    [33] = {4542,4590,4574,4,8,2,0}, [37] = {2375,2407,   0,4,6,1,0},
    [41] = {4642,4690,4674,4,0,1,0}, [42] = {4126,4174,4158,4,0,2,0},
    [21] = {0x1050,0xffff,0,9,0,0,0}, [22] = {0x1059,0xffff,0,9,0,0,0},
    [23] = {0x1062,0xffff,0,9,0,0,0}, [24] = {0x106b,0xffff,0,9,0,0,0},
    [27] = {0x108a,0xffff,0,12,0,0,0}, [28] = {0x1096,0xffff,0,12,0,0,0},
    [29] = {0x10a2,0xffff,0,12,0,0,0}, [30] = {0x10ae,0xffff,0,12,0,0,0},
    [ARCTIC_WAKE] = {0x107d,0xffff,0,13,0,0,6}, [CITY_WAKE] = {0x1074,0xffff,0,9,0,0,6},
    [ARCTIC_ANIMAL] = {0x10c3,0xffff,0,1,6,0,0}, [ARCTIC_SURFACE] = {0x10cb,0xffff,0,1,6,0,6},
    [CITY_ANIMAL] = {0x10cc,0xffff,0,1,6,0,0}, [CITY_SURFACE] = {0x10d4,0xffff,0,1,6,0,6},
    [JUNGLE_ANIMAL] = {0x1855,0xffff,0,1,1,0,0}, [JUNGLE_WAKE] = {0x188f,0xffff,0,5,0,0,6},
    [JUNGLE_FIRST] = {0x17fb,0xffff,0,4,0,0,5}, [JUNGLE_SECOND] = {0x181b,0xffff,0,4,0,0,5},
    [JUNGLE_START] = {0x183b,0xffff,0,1,0,0,5}, [JUNGLE_END] = {0x1843,0xffff,0,6,0,0,5},
    [JUNGLE_DIVE] = {0x1844,0xffff,0,5,0,0,5},
    [52] = {3710,3758,3742,4,8,1,0}
};

enum { RETURNING = 1, LOOKING = 2, FLATTENED = 4, REVERSE = 8, SOUTH = 4, WATER_KIND = 18 };
static const int8_t delta[8][2] = {
    {0,-1}, {1,-1}, {1,0}, {1,1}, {0,1}, {-1,1}, {-1,0}, {-1,-1}
};

static fixed3_t pixel_position(int x, int y) {
    return fixed3_from_fixed2(fixed2_scale(fixed2_from_cell((ivec2_t){x,y}), FIXED_ONE / Z_TILE), 0);
}

static void set_actor(mobj_t *actor, int slot, int x, int y, int kind,
                      int delay, int facing, bool reverse) {
    if (y < 0) { y = -y; reverse = true; }
    actor->traits &= ~MF_RENDERABLE;
    Z_SetTeam(actor, Z_NEUTRAL);
    actor->z.ambient_slot = (uint8_t)(slot + 1);
    actor->z.inhabitant = (zinhabitant_t){
        .x = x, .y = y, .home_x = x, .home_y = y, .species = kind, .delay = delay,
        .timer = kind == GOPHER ? 3 : 2, .distance = 16, .facing = facing, .pose = facing,
        .flags = reverse ? REVERSE : 0, .repeats = kind == OPEN_HOLE ? 16 : 0
    };
}

static mobj_t *add_actor(zambientview_t *view, int x, int y, int kind, int delay, int facing, bool reverse) {
    int i = 0;
    while (i < view->end && view->slots[i] && !view->slots[i]->remove) ++i;
    if (i == Z_AMBIENT_SLOTS) return NULL;
    if (x < 0) x = -x;
    if (y < 0) { y = -y; reverse = true; }
    mobj_t *actor = P_SpawnMobj(pixel_position(x, y), MT_INHABITANT);
    if (!actor) return NULL;
    set_actor(actor, i, x, y, kind, delay, facing, reverse);
    view->slots[i] = actor;
    if (i == view->end) ++view->end;
    return actor;
}

static int terrain_at(const zmap_t *map, int x, int y) {
    if (x < 0 || y < 0 || !L_Contains(&level, x / Z_TILE, y / Z_TILE)) return -1;
    return map->terrain[y / Z_TILE * Z_MAP_STRIDE + x / Z_TILE] & 0x7f;
}

/* 0x879b0 checks the terrain byte before rounding down to the tile. */
static bool open_gaff(zambientview_t *view, int x, int y, int delay) {
    return !terrain_at(level.native_data, x, y) &&
           add_actor(view, x & -Z_TILE, y & -Z_TILE, OPENING, delay, 0, false);
}

static bool event_water(int t) { return t == 9 || t == 39 || t == 42; }

/* 0x87354 visits the terrain plane backwards and stores up to 16383
 * pairs. Store one bit per cell plus row totals for indexed selection. */
static void index_water(zmap_t *map) {
    memset(&map->water, 0, sizeof(map->water));
    for (int y = level.height - 1; y >= 0; --y) {
        for (int x = level.width - 1; x >= 0; --x) {
            if (!event_water(map->terrain[y * Z_MAP_STRIDE + x] & 0x7f)) continue;
            map->water.cells[y][x >> 3] |= (uint8_t)(1u << (x & 7));
            ++map->water.rows[y];
            if (++map->water.count == 0x3fff) return;
        }
    }
}

/* 0x87475 walks the just-created OBJECT slots in ascending order. Four
 * unconditional attempts then two masked draws. Even a failed allocation
 * has already consumed its delay and species draws. */
int Z_PopulateAmbient(void) {
    zmap_t *map = level.native_data;
    if (!map || (unsigned)map->world >= Z_WORLDS) return 0;
    index_water(map);
    zambientview_t view = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *object = (mobj_t *)th;
        if (!object->z.object_slot || object->remove) continue;
        if (object->type_id == MT_GOPHERS_GAFF) {
            ivec2_t origin = Z_ObjectOrigin(object);
            int delay = 20 + Z_NextRandom(&map->combat_seed) / (65535 / 61 + 1);
            P_RemoveMobj(object);
            open_gaff(&view, origin.x, origin.y, delay);
            continue;
        }
        ivec2_t home;
        if (!Z_HouseOrigin(object, &home)) continue;
        int mask = 1;
        for (int n = 6; n; --n) {
            if (n <= 2 && (Z_NextRandom(&map->combat_seed) & mask)) continue;
            mask = mask * 2 + 1;
            int delay = 32 + Z_NextRandom(&map->combat_seed) / (65535 / 11 + 1);
            int kind = species[map->world][Z_NextRandom(&map->combat_seed) & 3];
            add_actor(&view, home.x, home.y, kind, delay, SOUTH, false);
        }
    }
    return view.end;
}

static bool water_actor(int species_id) {
    return species_id == ARCTIC_ANIMAL || species_id == CITY_ANIMAL || species_id == JUNGLE_ANIMAL;
}

static bool swimming(int kind) {
    return (kind >= ARCTIC_SWIM && kind < ARCTIC_SWIM + 4) ||
           (kind >= CITY_SWIM && kind < CITY_SWIM + 4);
}

int Z_WaterWorld(int kind) {
    if (swimming(kind)) return kind < CITY_SWIM ? 1 : 2;
    switch (kind) {
    case DESERT_WAKE: case DESERT_DIVE: case DESERT_NORTH: case DESERT_EAST: case DESERT_WEST: return 0;
    case ARCTIC_ANIMAL: case ARCTIC_SURFACE: case ARCTIC_WAKE: return 1;
    case CITY_ANIMAL: case CITY_SURFACE: case CITY_WAKE: return 2;
    case JUNGLE_START: case JUNGLE_FIRST: case JUNGLE_SECOND: case JUNGLE_END:
    case JUNGLE_ANIMAL: case JUNGLE_WAKE: case JUNGLE_DIVE: return 4;
    default: return -1;
    }
}

/* 0x877a2 uses the inclusive range 0..2N and rejects its upper half. */
static ivec2_t water_position(zmap_t *map) {
    int total = map->water.count, index;
    do {
        index = Z_NextRandom(&map->combat_seed) / (65535 / (total * 2 + 1) + 1);
    } while (index >= total);
    for (int y = level.height - 1; y >= 0; --y) {
        if (index >= map->water.rows[y]) {
            index -= map->water.rows[y];
            continue;
        }
        for (int x = level.width - 1; x >= 0; --x) {
            if (!(map->water.cells[y][x >> 3] & (1u << (x & 7)))) continue;
            if (!index--) return (ivec2_t){x * Z_TILE, y * Z_TILE};
        }
    }
    return (ivec2_t){-1,-1};
}

static int wake_type(int species_id) {
    return species_id == ARCTIC_ANIMAL ? ARCTIC_WAKE :
           species_id == CITY_ANIMAL ? CITY_WAKE : JUNGLE_WAKE;
}

/* 0x87ab5, 0x8825f and 0x88037. The first two surface records have
 * class 6. The jungle family allows a hit even during its first pose. */
static void surface(zambientview_t *view, ivec2_t at, int type) {
    int first = type == ARCTIC_ANIMAL ? ARCTIC_SURFACE : type == CITY_ANIMAL ? CITY_SURFACE : type;
    add_actor(view, at.x, at.y - 2, wake_type(type), 0, 0, false);
    mobj_t *actor = add_actor(view, at.x, at.y, first, 0, 0, false);
    if (actor) actor->z.inhabitant.repeats = 4;
}

/* 0x88835 selects N/E/S/W, but the checks are laid out E,W,N,S.
 * A neighbor of type 42 falls through to the next check in that order. */
static bool can_surface(const zmap_t *map, ivec2_t at, int direction) {
    static const uint8_t next[] = {2,3,4,0};
    if (!event_water(terrain_at(map, at.x, at.y))) return false;
    for (int d = direction; d < 4; d = next[d]) {
        int terrain = terrain_at(map, at.x + Z_TILE * delta[2 * d][0],
                                 at.y + Z_TILE * delta[2 * d][1]);
        if (terrain != 42) return terrain == 9 || terrain == 39;
    }
    return true;
}

/* Even actors with hit category zero consume a slot and exclude a new
 * event within 32 pixels. Keep them on the same actor list as residents. */
static void desert_event(zambientview_t *view, const zmap_t *map, ivec2_t at, int choice) {
    /* 0x887c5 requires water on all four sides. */
    for (int i = 0; i < 8; i += 2)
        if (!event_water(terrain_at(map, at.x + Z_TILE * delta[i][0], at.y + Z_TILE * delta[i][1]))) return;
    if (!event_water(terrain_at(map, at.x, at.y))) return;
    int type = choice == 3 ? DESERT_NORTH : choice == 1 ? DESERT_WEST : DESERT_EAST;
    int facing = choice == 3 ? 0 : choice == 1 ? 6 : 2;
    add_actor(view, at.x, at.y, type, 0, facing, false);
    add_actor(view, at.x + 2, at.y - 46, DESERT_WAKE, 0, 0, false);
}

/* 0x87dc6 / 0x88570 and the delayed continuation at 0x87d1c / 0x884c6.
 * The two signed displacement tables start at 0x14c65d and 0x14c665. */
static void swim(zambientview_t *view, ivec2_t at, int world, int dir, bool delayed) {
    static const int8_t start[][2] = {{1,-5},{3,0},{2,4},{-4,0}};
    int dx = start[dir][0], dy = start[dir][1], delay = delayed ? 50 : 0;
    int wake = world == 1 ? ARCTIC_WAKE : CITY_WAKE;
    int type = (world == 1 ? ARCTIC_SWIM : CITY_SWIM) + dir;
    add_actor(view, at.x - (delayed ? 0 : dx), at.y - 16 - (delayed ? 0 : dy), wake, delay, 0, false);
    add_actor(view, at.x + (delayed ? dx : 0), at.y + (delayed ? dy : 0), type, delay, 0, false);
}

static const ivec2_t jungle_offset[] = {{2,4},{0,2},{2,0},{4,2}};

static void jungle_pair(zambientview_t *view, const zmap_t *map, ivec2_t at, int dir) {
    /* 0x87eb0 enables the extra neighbor test at 0x888c1. Directions
     * 1 and 3 both enter that second test on the eastern side. */
    static const int opposite[] = {2,1,0,1};
    at = ivec2_add(at, jungle_offset[dir]);
    if (!can_surface(map, at, dir) || !can_surface(map, at, opposite[dir])) return;
    for (int i = 1; i <= 2; ++i) {
        mobj_t *part = add_actor(view, at.x, at.y, JUNGLE_START, 0, 2 * dir, false);
        if (part) part->z.inhabitant.repeats = (uint8_t)i;
        at.x -= Z_TILE * delta[2 * dir][0];
        at.y -= Z_TILE * delta[2 * dir][1];
    }
}

void Z_WaterEvent(zambientview_t *view) {
    zmap_t *map = level.native_data;
    if (!map || !map->water.count) return;
    /* 0x8778b..0x8779c draws 1..100 and accepts 1..10. */
    if (Z_NextRandom(&map->combat_seed) / (65535 / 100 + 1) >= 10) return;
    ivec2_t at = water_position(map);
    if (at.x < 0) return;
    for (int i = 0; i < view->end; ++i) {
        const mobj_t *other = view->slots[i];
        if (!other || other->remove) continue;
        const zinhabitant_t *a = &other->z.inhabitant;
        if (ivec2_distance_squared64(at, (ivec2_t){a->x,a->y}) <= 32 * 32) return;
    }
    if (map->world == 3) return; /* 0x878cd uses the separate general effect table. */
    uint16_t direction = Z_NextRandom(&map->combat_seed);
    if (!map->world) {
        desert_event(view, map, at, direction & 3);
        return;
    }
    int dir = (direction & 7) >> 1;
    int branch = Z_NextRandom(&map->combat_seed) & (map->world == 4 ? 2 : 8);
    if (branch && map->world == 4) {
        jungle_pair(view, map, at, dir);
        return;
    }
    if (!can_surface(map, at, dir)) return;
    if (branch) {
        swim(view, at, map->world, dir, false);
        return;
    }
    int type = map->world == 1 ? ARCTIC_ANIMAL : map->world == 2 ? CITY_ANIMAL : JUNGLE_ANIMAL;
    surface(view, at, type);
}

static bool valid_water(const zinhabitant_t *a, const inhabitantdef_t *kind) {
    int type = a->species;
    bool surface = type == ARCTIC_SURFACE || type == CITY_SURFACE;
    bool delayed = type == ARCTIC_WAKE || type == CITY_WAKE || swimming(type);
    bool pose = water_actor(type) && a->repeats != 4;
    int limit = (a->flags & FLATTENED) ? 126 : pose ? 20 : 2;
    if (a->home_x < 0 || a->home_y < 0 || a->home_x >= Z_MAP_STRIDE * Z_TILE ||
        a->home_y >= Z_MAP_STRIDE * Z_TILE || a->frame >= kind->frames ||
        a->distance != 16 || a->pause || a->grace || !a->timer || a->timer > limit ||
        a->delay > (delayed ? 50 : 0) || a->pose != a->facing || a->facing >= 8 ||
        (a->flags & ~(REVERSE | FLATTENED)) || (kind->class_id == 6 && (a->flags & FLATTENED)) ||
        ((a->flags & REVERSE) && a->home_y > 48)) return false;
    if (kind->class_id == 4) {
        int dir = type == DESERT_EAST ? 2 : type == DESERT_WEST ? 6 : 0;
        return !a->repeats && a->facing == dir && abs(a->x - a->home_x) < kind->frames &&
               abs(a->y - a->home_y) < kind->frames;
    }
    if (a->x != a->home_x || a->y != a->home_y) return false;
    if (type == JUNGLE_START) return !(a->facing & 1) && (a->repeats == 1 || a->repeats == 2);
    if (type == JUNGLE_FIRST || type == JUNGLE_SECOND) return !(a->facing & 1) && a->repeats <= 4;
    if (type == JUNGLE_END) return !(a->facing & ~2) && !a->repeats;
    if (pose) return a->repeats >= 1 && a->repeats <= 3 && !(a->flags & REVERSE);
    if (a->facing) return false;
    if (surface || type == JUNGLE_ANIMAL)
        return !(a->flags & REVERSE) && (a->repeats == 4 || (surface && !a->repeats));
    return !a->repeats;
}

bool Z_ValidInhabitant(const mobj_t *actor) {
    const zinhabitant_t *a = &actor->z.inhabitant;
    if (!actor->z.ambient_slot || actor->z.ambient_slot > Z_AMBIENT_SLOTS ||
        actor->z.object_slot || actor->team != Z_NEUTRAL || actor->owner != 7 ||
        actor->allegiance != ALLEGIANCE_NEUTRAL || actor->hp != 1 ||
        actor->core.state_id != S_INHABITANT || a->species >= sizeof(kinds) / sizeof(*kinds)) return false;
    const inhabitantdef_t *kind = &kinds[a->species];
    if (Z_WaterWorld(a->species) >= 0) return valid_water(a, kind);
    bool gaff = a->species == GOPHER || a->species == OPENING || a->species == OPEN_HOLE ||
                a->species == CLOSING || a->species == DIVING;
    bool effect = a->species == OPENING || a->species == OPEN_HOLE ||
                  a->species == CLOSING || a->species == DIVING;
    bool reverse = a->species == CLOSING || a->species == DIVING;
    bool reverse_allowed = reverse || a->species == OPEN_HOLE;
    bool can_flatten = a->species != OPEN_HOLE && a->species != CLOSING && a->species != DIVING;
    int timer_max = (a->flags & FLATTENED) ? 126 : a->species == GOPHER ? 24 : gaff ? 2 : 16;
    return kind->frames && a->frame < kind->frames && a->facing < 8 && a->pose < 8 &&
        a->delay <= (gaff ? 80 : 287) && a->timer && a->timer <= timer_max &&
        a->distance && a->distance <= 16 && a->pause <= 15 && a->grace <= 15 &&
        !(a->flags & ~(RETURNING | LOOKING | FLATTENED | REVERSE)) &&
        (!(a->flags & FLATTENED) || can_flatten) && (!effect || !(a->flags & (RETURNING | LOOKING))) &&
        (!(a->flags & REVERSE) || reverse_allowed) && (!(reverse) || (a->flags & REVERSE)) &&
        (a->species == OPEN_HOLE ? a->repeats <= 16 : a->repeats == 0) &&
        (!(a->flags & LOOKING) || (kind->look && a->frame < 4)) &&
        a->home_x >= 0 && a->home_y >= 0 && a->home_x < Z_MAP_STRIDE * Z_TILE &&
        a->home_y < Z_MAP_STRIDE * Z_TILE && abs(a->x - a->home_x) < 80 && abs(a->y - a->home_y) < 80 &&
        (!effect || (a->x == a->home_x && a->y == a->home_y));
}

void Z_IndexAmbient(zambientview_t *view, mobj_t *actor) {
    if (actor->remove) return;
    if (actor->type_id == MT_INHABITANT) {
        int n = actor->z.ambient_slot;
        if (!n || n > Z_AMBIENT_SLOTS) return;
        view->slots[n - 1] = actor;
        if (n > view->end) view->end = n;
    } else if (view->house_count < 50 && Z_HouseOrigin(actor, &view->houses[view->house_count]))
        ++view->house_count;
}

/* 0x89280 submits the current graphic before motion. RSC cells in this
 * renderer have a centred pivot whereas ZED records the top left. */
static void show(mobj_t *actor, const zinhabitant_t *a, const inhabitantdef_t *kind) {
    actor->traits &= ~MF_RENDERABLE;
    int image;
    if (a->flags & FLATTENED) {
        if (!kind->flat || kind->flat == 0xffff) return;
        image = kind->flat;
    }
    else if (a->flags & LOOKING) image = kind->look + (a->facing & 6) * 2 + a->frame;
    else if (a->flags & REVERSE) image = kind->walk - a->frame;
    else image = kind->walk + a->pose * kind->frames + a->frame;
    isize2_t size;
    if (!Z_SpriteSize(level.native_data, image, &size)) return;
    actor->traits |= MF_RENDERABLE;
    actor->core.frame = image;
    actor->core.position = pixel_position(a->x + size.w / 2, a->y + size.h / 2);
}

static bool water(int terrain) { return terrain == 9 || terrain == 38; }

/* 0x88dae tries nine successive headings. A terrain rejection repeats
 * the turn. Only failing the home rectangle widens it by an octant. */
static bool choose_direction(zinhabitant_t *a, const zmap_t *map, int turn) {
    /* Bit t is set if byte 0x1172dd[t] is zero. */
    static const uint32_t walkable[] = {0x40720101u, 0xf8e83010u, 0x00000007u};
    for (int i = 0; i < 9; ++i) {
        a->facing = (a->facing + turn) & 7;
        int x = a->x + 16 * delta[a->facing][0], y = a->y + 16 * delta[a->facing][1];
        int t = terrain_at(map, x, y);
        if ((unsigned)t >= 67 || (!(walkable[t >> 5] & (1u << (t & 31))) &&
                                 !(a->species == WATER_KIND && water(t)))) continue;
        if (abs(x - a->home_x) < 80 && abs(y - a->home_y) < 80) return true;
        turn += turn < 0 ? -1 : 1;
    }
    return false;
}

static int home_direction(const zinhabitant_t *a) {
    int x = a->home_x - a->x, y = a->home_y - a->y;
    if (abs(x) > abs(y)) return x < 0 ? 6 : 2;
    if (abs(x) < abs(y)) return y < 0 ? 0 : 4;
    return x < 0 ? (y < 0 ? 7 : 5) : (y < 0 ? 1 : 3);
}

/* 0x88d72 and 0x88f63. The look-duration roll is consumed even though
 * 0x88fac then sets distance to a literal six. */
static bool wander(zinhabitant_t *a, zmap_t *map, const inhabitantdef_t *kind) {
    int turn = Z_NextRandom(&map->combat_seed) & 3;
    if (turn & 1) return choose_direction(a, map, turn - 2);
    if (!kind->look) return choose_direction(a, map, 1);
    if ((Z_NextRandom(&map->combat_seed) & 15) && !(a->frame & 1) && !(a->facing & 1)) {
        a->flags |= LOOKING;
        Z_NextRandom(&map->combat_seed);
        a->distance = 6;
        a->frame = Z_NextRandom(&map->combat_seed) & 2;
        return true;
    }
    if (!a->frame) {
        int pause = Z_NextRandom(&map->combat_seed) & 15;
        if (pause) {
            a->pause = pause | 1;
            a->distance = 16;
            return true;
        }
    }
    return choose_direction(a, map, 0);
}

/* Native 0x7911a concatenates nine 128-pixel bins. For these two
 * predicates only occupancy and a class-one contact matter. */
static bool nearby(const uint8_t counts[256], int centre) {
    for (int row = centre - 16; row <= centre + 16; row += 16)
        for (int i = row - 1; i <= row + 1; ++i)
            if ((unsigned)i < 256 && counts[i]) return true;
    return false;
}

static void traffic(const zambientview_t *view, uint8_t counts[256], bool crushed[Z_AMBIENT_SLOTS]) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        int type = Z_UnitType(unit);
        if (type < 0 || !unit->z.squad || unit->remove || unit->hp <= 0 ||
            unit->team >= Z_NEUTRAL || unit->allegiance == ALLEGIANCE_NEUTRAL) continue;
        ivec2_t pos = Z_AITopLeft(unit);
        if ((unsigned)pos.x >= 2048 || (unsigned)pos.y >= 2048) continue;
        int bin = (pos.y >> 7) * 16 + (pos.x >> 7);
        if (counts[bin] >= 32) continue;
        ++counts[bin];
        if (!Z_IsClassOneUnit(type)) continue;
        for (int i = 0; i < view->end; ++i) {
            const mobj_t *actor = view->slots[i];
            if (!actor || actor->remove) continue;
            const zinhabitant_t *a = &actor->z.inhabitant;
            if (a->species >= sizeof(kinds) / sizeof(*kinds) || kinds[a->species].class_id == 6) continue;
            if ((unsigned)(pos.x - a->x + 8) <= 24 && (unsigned)(pos.y - a->y + 8) <= 24)
                crushed[i] = true;
        }
    }
}

static bool at_house(const zambientview_t *view, const zinhabitant_t *a) {
    for (int i = 0; i < view->house_count; ++i)
        if (view->houses[i].x == a->x && view->houses[i].y == a->y) return true;
    return false;
}

static void hide(zinhabitant_t *a, zmap_t *map) {
    a->flags &= ~RETURNING;
    a->delay = 160 + (Z_NextRandom(&map->combat_seed) & 127);
    a->grace = a->delay & 15;
}

static bool advance(zambientview_t *view, mobj_t *actor, int slot, zinhabitant_t *a,
                    const inhabitantdef_t *kind,
                    const uint8_t counts[256], zmap_t *map) {
    int bin = (a->x >> 7) + (a->y >> 7) * 16;
    int distance = 1;
    if (a->flags & LOOKING) {
        /* 0x8926d skips both the long wait and the increment once
         * the look frame is odd. It holds that pose for the rest. */
        a->timer = a->species == GOPHER ? 3 : 2;
        if (!(a->frame & 1)) {
            a->timer = a->species == GOPHER ? 24 : 16;
            ++a->frame;
        }
    } else {
        a->timer = a->species == GOPHER ? ((a->flags & RETURNING) ? 1 : 3) :
                   (a->flags & RETURNING) ? 1 : 2;
        a->pose = a->facing;
        if (a->pause) return --a->pause || wander(a, map, kind);
        if (++a->frame == kind->frames) a->frame = 0;
        distance = kind->stride;
        a->x += distance * delta[a->facing][0];
        a->y += distance * delta[a->facing][1];
    }
    if (a->species == WATER_KIND && a->distance == 16 && water(terrain_at(map, a->x, a->y)))
        return false;
    a->distance = a->distance <= distance ? 16 : a->distance - distance;
    if (a->species != GOPHER && at_house(view, a)) {
        hide(a, map);
        return true;
    }
    if (a->distance != 16) return true;
    a->flags &= ~LOOKING;
    a->frame = 0;
    if (!(a->flags & RETURNING)) {
        if (a->grace) --a->grace;
        else if (nearby(counts, bin)) a->flags |= RETURNING;
    }
    if (!(a->flags & RETURNING)) return wander(a, map, kind);
    if (a->x == a->home_x && a->y == a->home_y) {
        if (a->species == GOPHER) {
            int delay = 32 + Z_NextRandom(&map->combat_seed) / (65535 / 33 + 1);
            open_gaff(view, a->x, a->y, delay);
            int x = a->x, y = a->y;
            a->timer = 1;
            P_RemoveMobj(actor);
            view->slots[slot] = NULL;
            add_actor(view, x, y, DIVING, 0, 0, true);
            return true;
        }
        hide(a, map);
        return true;
    }
    /* 0x88d68 subtracts the old direction as a signed byte. */
    int turn = (home_direction(a) - a->facing + 4) & 7;
    return choose_direction(a, map, turn - 4);
}

static void advance_gaff_effect(zambientview_t *view, mobj_t *actor, int slot,
                                zinhabitant_t *a) {
    if (a->species == OPENING) {
        if (a->frame + 1 < kinds[OPENING].frames) {
            ++a->frame;
            a->timer = 2;
            return;
        }
        int x = a->x, y = a->y;
        P_RemoveMobj(actor);
        view->slots[slot] = NULL;
        add_actor(view, x, y, GOPHER, 0, 0, false);
        add_actor(view, x, y - 5, OPEN_HOLE, 0, 0, false);
        return;
    }
    if (a->species == OPEN_HOLE) {
        if (a->repeats) {
            --a->repeats;
            a->timer = 2;
            return;
        }
        int x = a->x, y = a->y;
        P_RemoveMobj(actor);
        view->slots[slot] = NULL;
        add_actor(view, x, y, CLOSING, 0, 0, true);
        return;
    }
    if (a->frame + 1 < kinds[a->species].frames) {
        ++a->frame;
        a->timer = 2;
        return;
    }
    P_RemoveMobj(actor);
    view->slots[slot] = NULL;
}

/* 0x891c3 frees the old slot before invoking its completion callback.
 * The first pose lasts two steps. The next three last 20 each. A hit
 * removes the callback with the actor, suppressing the next turn draw. */
static void advance_water(zambientview_t *view, mobj_t *actor, int slot, zmap_t *map) {
    zinhabitant_t *a = &actor->z.inhabitant;
    if (--a->timer) return;
    a->timer = 2;
    /* 0x891f1 fires the frame-four callback before the swimmer expires. */
    if (swimming(a->species) && a->frame == 3) {
        static const int8_t end[][2] = {{1,4},{-5,0},{2,-7},{4,0}};
        int dir = a->species - (map->world == 1 ? ARCTIC_SWIM : CITY_SWIM);
        add_actor(view, a->x - end[dir][0], a->y - end[dir][1] - 16,
                  map->world == 1 ? ARCTIC_WAKE : CITY_WAKE, 0, 0, false);
    }
    if (a->frame + 1 < kinds[a->species].frames) {
        ++a->frame;
        if (kinds[a->species].class_id == 4) {
            a->x += delta[a->facing][0];
            a->y += delta[a->facing][1];
        }
        return;
    }
    if ((a->species == JUNGLE_FIRST || a->species == JUNGLE_SECOND) && a->repeats) {
        --a->repeats;
        a->frame = 0;
        return;
    }
    int x = a->x, y = a->y, stage = a->repeats, facing = a->facing;
    int type = a->species == ARCTIC_SURFACE ? ARCTIC_ANIMAL :
               a->species == CITY_SURFACE ? CITY_ANIMAL : a->species;
    P_RemoveMobj(actor);
    view->slots[slot] = NULL;
    if (type == DESERT_NORTH || type == DESERT_WEST || type == DESERT_EAST) {
        add_actor(view, x + 1, y, DESERT_DIVE, 0, 0, false);
        add_actor(view, x + 2, y - 48, DESERT_WAKE, 0, 0, false);
        return;
    }
    if (type == JUNGLE_START) {
        ivec2_t offset = jungle_offset[facing / 2];
        mobj_t *child = add_actor(view, x - offset.x, y - offset.y,
                                  stage == 1 ? JUNGLE_FIRST : JUNGLE_SECOND, 0, facing, false);
        if (child) child->z.inhabitant.repeats = 4;
        return;
    }
    if (type == JUNGLE_FIRST || type == JUNGLE_SECOND) {
        add_actor(view, x, y, JUNGLE_END, 0, facing & 2, false);
        return;
    }
    if (!stage) return;
    if (stage > 1) {
        /* 0x87602 stores the original X. The byte at 0x103e93 goes
         * to +0x2d and selects a pose in 32-unit octants at 0x876c7. */
        int roll = Z_NextRandom(&map->combat_seed);
        facing = stage == 4 ? roll & 7 : (facing + ((roll & 1) ? 1 : -1)) & 7;
        mobj_t *next = add_actor(view, x, y, type, 0, facing, false);
        if (next) {
            next->z.inhabitant.timer = 20;
            next->z.inhabitant.repeats = (uint8_t)(stage - 1);
        }
        if (stage != 4) add_actor(view, x, y - 16, wake_type(type), 0, 0, false);
        return;
    }
    if (type == JUNGLE_ANIMAL) {
        add_actor(view, x, y - 16, JUNGLE_DIVE, 0, 0, false);
    } else {
        add_actor(view, x, y - 16, wake_type(type), 0, 0, false);
        add_actor(view, x, y, type == ARCTIC_ANIMAL ? ARCTIC_SURFACE : CITY_SURFACE, 0, 0, false);
        swim(view, (ivec2_t){x,y}, map->world, facing >> 1, true);
    }
}

void Z_AmbientStep(zambientview_t *view) {
    zmap_t *map = level.native_data;
    if (!map || !view->end) return;
    uint8_t counts[256] = {0};
    bool crushed[Z_AMBIENT_SLOTS] = {false};
    bool indexed = false;
    for (int i = 0; i < view->end; ++i) {
        mobj_t *actor = view->slots[i];
        if (!actor || actor->remove) continue;
        zinhabitant_t *a = &actor->z.inhabitant;
        if (a->delay) {
            --a->delay;
            actor->traits &= ~MF_RENDERABLE;
            continue;
        }
        const inhabitantdef_t *kind = &kinds[a->species];
        show(actor, a, kind);
        if (a->flags & FLATTENED) continue;
        if (!indexed) {
            traffic(view, counts, crushed);
            indexed = true;
        }
        if (crushed[i]) {
            a->flags |= FLATTENED;
            a->frame = 0;
            a->timer = 127;
        }
        if (Z_WaterWorld(a->species) >= 0) {
            advance_water(view, actor, i, map);
        } else if (a->species == OPENING || a->species == OPEN_HOLE ||
            a->species == CLOSING || a->species == DIVING) {
            if (a->timer > 1) {
                --a->timer;
                continue;
            }
            advance_gaff_effect(view, actor, i, a);
        } else if (!--a->timer) {
            if (!advance(view, actor, i, a, kind, counts, map)) {
                a->timer = 1;
                P_RemoveMobj(actor);
                view->slots[i] = NULL;
            }
        }
    }
}

/* Save-file previews may run before a map has loaded SPRITES.RSC. */
bool Z_BurstSpriteValid(int sprite) {
    for (size_t i = 0; i < sizeof(kinds) / sizeof(*kinds); ++i) {
        const inhabitantdef_t *kind = &kinds[i];
        if (!kind->hit || kind->class_id == 6) continue;
        int offset = sprite - kind->walk;
        if (offset >= 0 && offset < 8 * kind->frames && !(offset % kind->frames)) return true;
    }
    return false;
}

bool Z_HitAmbient(zambientview_t *view, ivec2_t centre, bool bullet) {
    if (!view) return false;
    view->particle_used_ready = false;
    bool hit = false;
    int radius = bullet ? 16 : 24;
    for (int i = 0; i < view->end; ++i) {
        mobj_t *actor = view->slots[i];
        if (!actor || actor->remove) continue;
        const zinhabitant_t *a = &actor->z.inhabitant;
        const inhabitantdef_t *kind = &kinds[a->species];
        if ((a->delay & 0xff) || (a->flags & FLATTENED) || !kind->hit ||
            kind->class_id == 6 || (bullet && kind->hit == 0xff)) continue;
        if (abs(a->x - centre.x) > radius || abs(a->y - centre.y) > radius) continue;
        ivec2_t origin = {a->x, a->y};
        int sprite = kind->walk + a->pose * kind->frames;
        P_RemoveMobj(actor);
        view->slots[i] = NULL;
        Z_StartAmbientBurst(view, origin, sprite);
        hit = true;
        centre = origin;
        if (bullet) break;
    }
    return hit;
}
