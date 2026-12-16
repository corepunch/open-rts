#include "t_local.h"
#include "info.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II movement", #c)

#include <stdlib.h>

/* Wargus Move frame operands divided by the five authored GRP facings.
 * Ships' other rows are sinking/attack art, not movement poses. */
static const struct { int type, first, count; } movement[] = {
    {MT_BALLISTA, 0, 2}, {MT_CATAPULT, 0, 2},
    {MT_HUMAN_OIL_TANKER, 0, 1}, {MT_ORC_OIL_TANKER, 0, 1},
    {MT_HUMAN_TRANSPORT, 0, 1}, {MT_ORC_TRANSPORT, 0, 1},
    {MT_HUMAN_DESTROYER, 0, 1}, {MT_ORC_DESTROYER, 0, 1},
    {MT_BATTLESHIP, 0, 1}, {MT_OGRE_JUGGERNAUGHT, 0, 1},
    {MT_GNOMISH_SUBMARINE, 0, 1}, {MT_GIANT_TURTLE, 0, 1},
    {MT_FLYING_MACHINE, 0, 2}, {MT_ZEPPELIN, 0, 1},
    {MT_EYE_OF_KILROGG, 0, 1},
    /* Preserve the existing infantry cycle. */
    {MT_FOOTMAN, 1, 4}, {MT_ARCHER, 1, 4},
};

static int check_cycles(void) {
    for (size_t i = 0; i < sizeof(movement) / sizeof(*movement); ++i) {
        const mobjinfo_t *info = &mobjinfo[movement[i].type];
        const state_t *walk = &states[info->seestate];
        CHECK(info->seestate != info->spawnstate);
        CHECK(walk->group == W2_GROUP_WALK && walk->action == A_Chase);
        CHECK(walk->frame == movement[i].first && walk->count == movement[i].count);
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(8, 8), 0), movement[i].type);
        CHECK(unit && P_SetMobjState(unit, info->seestate));
        for (int tic = 0; tic < 3 * walk->count * walk->tics; ++tic) {
            CHECK(unit->core.state_id == info->seestate);
            CHECK(unit->core.frame == movement[i].first + (tic / walk->tics) % movement[i].count);
            CHECK(P_TickMobjState(unit));
        }
        CHECK(P_SetMobjState(unit, info->spawnstate) && unit->core.frame == 0);
        P_RemoveMobj(unit);
        P_RunThinkers();
    }
    return 0;
}

/* Units walk the eight Warcraft II headings: a goal off at 45 degrees is
 * reached along the diagonal, not by an axis run and a turn. */
static void open_field(void) {
    P_FreeLevel(&level); P_InitThinkers(); G_InitGame();
    level.width = level.height = 32;
    level.tile_ids = calloc(1024, sizeof(*level.tile_ids));
    level.blocked = calloc(1024, 1);
    level.cell_solid = calloc(1024, 1);
    level.cell_terrain = calloc(1024, 1);
    level.speeds = calloc(1, sizeof(*level.speeds));
    level.speeds->class_count = 2;
    level.speeds->terrain[1][0] = 100;
}

static int check_diagonal(void) {
    open_field();
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4.5, 4.5), 0), MT_FOOTMAN);
    CHECK(unit);
    unit->traits |= MF_NOAUTOTARGET;
    CHECK(P_MoveUnitTo(&level, unit, FIXED2_LIT(14.5, 14.5)));
    int steps = 0, diagonal = 0;
    for (int i = 0; i < 2000 && P_HasMoveOrder(unit); ++i) {
        fixed2_t before = fixed3_xy(unit->core.position);
        P_Ticker();
        fixed2_t step = fixed2_sub(fixed3_xy(unit->core.position), before);
        if (!step.x && !step.y) continue;
        ++steps; /* not a staircase of alternating axis steps */
        diagonal += step.x > 0 && step.y > 0;
    }
    CHECK(steps > 10 && diagonal >= steps - 2);
    CHECK(fixed2_near(fixed3_xy(unit->core.position), FIXED2_LIT(14.5, 14.5), FIXED_LIT(0.1)));
    P_FreeLevel(&level);
    return 0;
}

static int check_oblique(void) {
    for (int dir = 0; dir < 8; ++dir) {
        open_field();
        fixed2_t start = FIXED2_LIT(14.5, 14.5);
        int      dx    = (dir & 1 ? -1 : 1) * (dir & 4 ? 3 : 8);
        int      dy    = (dir & 2 ? -1 : 1) * (dir & 4 ? 8 : 3);
        fixed2_t goal  = fixed2_add(start, (fixed2_t){dx * FIXED_ONE, dy * FIXED_ONE});
        mobj_t  *unit  = P_SpawnMobj(fixed3_from_fixed2(start, 0), MT_PEASANT);
        CHECK(unit && P_MoveUnitTo(&level, unit, goal));
        int last  = -1;
        int turns = 0;
        for (int i = 0; i < 2000 && P_HasMoveOrder(unit); ++i) {
            P_Ticker();
            int facing = angle_to_direction(unit->core.angle, 8, ANG90, false);
            if (last >= 0 && facing != last) {
                ++turns;
            }
            fixed2_t pos   = fixed3_xy(unit->core.position);
            fixed2_t delta = fixed2_sub(pos, start);
            CHECK(abs(delta.x) == abs(delta.y) || pos.y == goal.y || pos.x == goal.x);
            last = facing;
        }
        CHECK(turns == 1 && fixed2_equal(fixed3_xy(unit->core.position), goal));
        P_FreeLevel(&level);
    }
    return 0;
}

static int blocked_turn(void) {
    open_field();
    fixed2_t here = FIXED2_LIT(8.5, 8.5);
    fixed2_t goal = FIXED2_LIT(14.5, 8.5);
    mobj_t  *unit = P_SpawnMobj(fixed3_from_fixed2(here, 0), MT_PEASANT);
    CHECK(unit);
    unit->movement.goal = goal;
    unit->movement.path = (navpath_t){.points = {here, goal}, .count = 2, .complete = true, .goal = goal};
    w2_mark_footprint(10, 8, (isize2_t){2, 2});
    for (int tick = 0; tick < 600 && P_HasMoveOrder(unit); ++tick) {
        P_Ticker();
    }
    CHECK(unit->movement.order_arrived && fixed2_equal(fixed3_xy(unit->core.position), goal));
    P_FreeLevel(&level);
    return 0;
}

/* the next cell is beside a solid building. Another walker on the right
 * must not push the chosen heading through the building's corner */
static int narrow_turn(void) {
    open_field();
    fixed2_t here = FIXED2_LIT(8.5, 8.5);
    fixed2_t next = FIXED2_LIT(8.5, 9.5);
    mobj_t  *unit = P_SpawnMobj(fixed3_from_fixed2(here, 0), MT_PEASANT);
    CHECK(unit && P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(9.2, 9.4), 0), MT_PEASANT));
    w2_mark_footprint(7, 9, (isize2_t){1, 2});
    unit->movement.goal = next;
    unit->movement.path = (navpath_t){.points = {next}, .count = 1, .complete = true, .goal = next};
    fixed2_t direction = FIXED2_LIT(0, 1);
    CHECK(fixed2_equal(P_SteerAvoid(unit, direction, FIXED_STEP_PER_TIC(unit->speed)), direction));
    P_FreeLevel(&level);
    return 0;
}

int        main(void) {
    G_InitGame();
    P_InitThinkers();
    RTS_RUN(check_cycles());
    spritecache_t cache = {0};
    for (size_t i = 0; i < sizeof(movement) / sizeof(*movement); ++i) {
        int type = movement[i].type;
        CHECK(w2_cache_unit_sprite("data/WAR2", &cache, type - 1));
        const cachedsprite_t *sprite = R_CacheFind(&cache, mobjinfo[type].name);
        CHECK(sprite && sprite->sprite.spritedef.numframes >= movement[i].first + movement[i].count);
        for (int frame = movement[i].first; frame < movement[i].first + movement[i].count; ++frame)
            CHECK(sprite->sprite.spritedef.spriteframes[frame].rotations == 8);
    }
    RTS_RUN(check_cycles());
    R_FreeSpriteCache(&cache);
    RTS_RUN(check_diagonal());
    RTS_RUN(check_oblique());
    RTS_RUN(blocked_turn());
    RTS_RUN(narrow_turn());
    P_FreeLevel(&level);
    puts("PASS: 17 movement cycles, diagonal and oblique routes with stable GRP facings");
    return 0;
}
