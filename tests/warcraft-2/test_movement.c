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

// reissuing a route at the same position must not count as progress
static int check_reissued_goal(void) {
    open_field();
    fixed2_t goal = FIXED2_LIT(14.5, 4.5);
    mobj_t  *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4.5, 4.5), 0), MT_FOOTMAN);
    CHECK(unit && P_MoveUnitTo(&level, unit, goal));
    CHECK(P_SteerProgress(&level, unit, true) && !unit->movement.stuck_tics);
    CHECK(P_MoveUnitTo(&level, unit, goal));
    CHECK(P_SteerProgress(&level, unit, true) && unit->movement.stuck_tics == 1);
    P_ClearMove(unit);
    CHECK(P_MoveUnitTo(&level, unit, goal));
    CHECK(P_SteerProgress(&level, unit, true) && !unit->movement.stuck_tics);
    P_FreeLevel(&level);
    return 0;
}

static int check_diagonal(void)      {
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

/* mirrors of the approach to the Human 4 foundry and the Orc 4 farm.
 * An idle neighbour and a wall leave a single cell of lateral clearance. */
static int wall_lane(void) {
    static const ivec2_t headings[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    ivec2_t              origin     = {15, 15};
    int                  arrived    = 0;
    for (int dir = 0; dir < 4; ++dir) {
        ivec2_t along = headings[dir];
        for (int sign = -1; sign <= 1; sign += 2) {
            ivec2_t side = {-along.y * sign, along.x * sign};
            for (int start = 1; start <= 5; ++start) {
                for (int depth = 1; depth <= 3; ++depth) {
                    for (int ahead = 1; ahead <= 4; ++ahead) {
                        for (int offset = 0; offset < 4; ++offset) {
                            open_field();
                            for (int d = start; d < start + depth; ++d) {
                                w2_mark_footprint(origin.x + side.x + d * along.x, origin.y + side.y + d * along.y, (isize2_t){1, 1});
                            }
                            fixed2_t here = fixed2_cell_center(origin);
                            fixed2_t goal = fixed2_cell_center((ivec2_t){origin.x + 10 * along.x, origin.y + 10 * along.y});
                            fixed_t  gap  = FIXED_ONE - offset * (FIXED_ONE / 16);
                            fixed2_t next = {here.x + along.x * ahead * FIXED_ONE - side.x * gap, here.y + along.y * ahead * FIXED_ONE - side.y * gap};
                            mobj_t  *unit = P_SpawnMobj(fixed3_from_fixed2(here, 0), MT_PEASANT + (dir & 1));
                            mobj_t  *idle = P_SpawnMobj(fixed3_from_fixed2(next, 0), MT_ARCHER + (dir & 1));
                            CHECK(unit && idle && P_MoveUnitTo(&level, unit, goal));
                            for (int tick = 0; tick < 750 && P_HasMoveOrder(unit); ++tick) {
                                P_Ticker();
                            }
                            CHECK(unit->movement.order_arrived && fixed2_equal(fixed3_xy(unit->core.position), goal));
                            ++arrived;
                        }
                    }
                }
            }
        }
    }
    printf("PASS: %d routes between idle units and one-sided walls\n", arrived);
    return 0;
}

/* compare the raw destinations before open-rts finds free cells for
 * overlapping orders. CD 0x3653c, 0x3668c with a 32x32 map. */
static int formation(void) {
    static const int      sizes[4]       = {1, 2, 4, 9};
    static const uint32_t expected[2][4] = {
        {0xe7229dc5, 0x540933d1, 0x58498775, 0xc75e3a79},
        {0xe7229dc5, 0x0baf5dc5, 0x48d69dc5, 0x69b79dc5}
    };
    open_field();
    mobj_t *units[9] = {0};
    for (int j = 0; j < 9; ++j) {
        units[j] = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(2.5, 3.5), 0), MT_FOOTMAN);
        CHECK(units[j]);
    }
    for (int wall = 0; wall <= 1; ++wall) {
        for (int s = 0; s < 4; ++s) {
            uint32_t hash  = UINT32_C(2166136261);
            int      n     = sizes[s];
            int      scale = n > 1 ? n - 1 : 1;
            for (int width = 0; width < 8; ++width) {
                for (int height = 0; height < 8; ++height) {
                    for (int j = 0; j < n; ++j) {
                        int x = 13 + j * width / scale;
                        int y = 14 + (j == n - 1 ? height : j * 5 % n * height / scale);
                        units[j]->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0);
                    }
                    for (int x = 0; x < 32; ++x) {
                        for (int y = 0; y < 32; ++y) {
                            ivec2_t slots[9];
                            w2_order_slots(units, n, (ivec2_t){x, y}, wall, slots);
                            for (int j = 0; j < n; ++j) {
                                hash = (hash ^ slots[j].x) * UINT32_C(16777619);
                                hash = (hash ^ slots[j].y) * UINT32_C(16777619);
                            }
                        }
                    }
                }
            }
            printf("CD formation, wall %d, group %d, digest %08x\n", wall, n, hash);
            CHECK(hash == expected[wall][s]);
        }
    }
    return 0;
}

/* CD 0x2a9b0 and 0x2aa08. A vessel presents its side, a projectile
 * always points towards its destination. */
static int facings(void) {
    static const uint32_t expected[2][2] = {{0x5d21bf0d, 0x552f818d}, {0x8379f511, 0x80e2da95}};
    open_field();
    mobj_t *ship = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(17, 17), 0), MT_HUMAN_DESTROYER);
    CHECK(ship);
    for (int hull = 0; hull <= 1; ++hull) {
        for (int building = 0; building <= 1; ++building) {
            mobj_t  *target = P_SpawnMobj(fixed3_zero(), building ? MT_TOWN_HALL : MT_GRUNT);
            uint32_t hash   = UINT32_C(2166136261);
            CHECK(target);
            int offset = building ? 2 * FIXED_ONE : FIXED_ONE / 2;
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 32; ++x) {
                    target->core.position = (fixed3_t){FIXED_FROM_INT(x) + offset, FIXED_FROM_INT(y) + offset, 0};
                    for (int dir = 0; dir < 8; ++dir) {
                        ship->core.angle = direction_to_angle(dir, 8, ANG90, true);
                        int facing = angle_to_direction(W2_AttackAngle(ship, target, hull), 8, ANG90, true);
                        hash = (hash ^ facing) * UINT32_C(16777619);
                    }
                }
            }
            printf("CD facing, hull %d, building %d, digest %08x\n", hull, building, hash);
            CHECK(hash == expected[hull][building]);
        }
    }
    return 0;
}

static int move_orders(void) {
    open_field();
    consoleplayer = 0;
    mobj_t *a = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(3.5, 3.5), 0), MT_FOOTMAN);
    mobj_t *b = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(5.5, 3.5), 0), MT_FOOTMAN);
    mobj_t *c = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(4.5, 4.5), 0), MT_ARCHER);
    CHECK(a && b && c);
    /* a single explicit destination remains the ordered cell even
     * when another soldier is standing there as the order is issued. */
    ticcmd_t solo = {.order = TC_MOVE, .count = 1, .units = {a->id}, .position = b->core.position};
    G_RunTiccmd(0, &solo);
    CHECK(fixed2_equal(a->movement.goal, fixed3_xy(b->core.position)));

    ticcmd_t move = {.order = TC_ORDER, .count = 3, .units = {c->id, b->id, a->id}, .position = fixed3_from_fixed2(FIXED2_LIT(20.3, 14.8), 0)};
    G_RunTiccmd(0, &move);
    CHECK(fixed2_equal(a->movement.goal, FIXED2_LIT(19.5, 14.5)));
    CHECK(fixed2_equal(b->movement.goal, FIXED2_LIT(21.5, 14.5)));
    CHECK(fixed2_equal(c->movement.goal, FIXED2_LIT(20.5, 15.5)));
    CHECK(a->movement.order_id && a->movement.order_id == b->movement.order_id && b->movement.order_id == c->movement.order_id);
    for (int t = 0; t < 900 && (P_HasMoveOrder(a) || P_HasMoveOrder(b) || P_HasMoveOrder(c)); ++t) {
        P_Ticker();
    }
    CHECK(a->movement.order_arrived && b->movement.order_arrived && c->movement.order_arrived);

    /* a short patrol begins at each current position, including after Move */
    ivec2_t start_a = fixed2_cell(fixed3_xy(a->core.position));
    ivec2_t start_b = fixed2_cell(fixed3_xy(b->core.position));
    ticcmd_t patrol = {.order = TC_PATH, .count = 2, .units = {a->id, b->id}, .path = {.mode = WP_BACKTRACK, .count = 1, .points = {{20, 6}}}};
    G_RunTiccmd(0, &patrol);
    CHECK(!a->move_only && !b->move_only && a->waypoints.count == 2 && b->waypoints.count == 2);
    CHECK(ivec2_equal(a->waypoints.points[1], start_a) && ivec2_equal(b->waypoints.points[1], start_b));
    CHECK(!ivec2_equal(a->waypoints.points[0], b->waypoints.points[0]));
    bool returned = false;
    for (int t = 0; t < 900 && !returned; ++t) {
        P_Ticker();
        returned = a->waypoints.current == 1 && b->waypoints.current == 1;
    }
    CHECK(returned);
    return 0;
}

/* eight dragons over the harbour at Lordaeron used to share one goal
 * and could all be hit by a single spell on that cell */
static int flight_orders(void) {
    open_field();
    consoleplayer = 0;
    mobj_t  *flight[8] = {0};
    ticcmd_t order     = {.order = TC_MOVE, .count = 8};
    for (int i = 0; i < 8; ++i) {
        flight[i] = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){5 + 2 * i, 4}), 0), MT_DRAGON);
        CHECK(flight[i]);
        flight[i]->owner      = 0;
        flight[i]->allegiance = ALLEGIANCE_PLAYER;
        order.units[i]        = flight[i]->id;
    }
    fixed3_t port = fixed3_from_fixed2(FIXED2_LIT(14.5, 14.5), 0);
    mobj_t  *yard = P_SpawnMobj(port, MT_ORC_SHIPYARD);
    CHECK(yard);
    w2_mark_footprint(13, 13, (isize2_t){3, 3});
    for (int leg = 0; leg < 3; ++leg) {
        order.position = leg == 0 ? port : fixed3_from_fixed2(leg == 1 ? FIXED2_LIT(26.5, 24.5) : FIXED2_LIT(0.5, 0.5), 0);
        G_RunTiccmd(0, &order);
        for (int t = 0; t < 900; ++t) {
            P_Ticker();
        }
        for (int i = 0; i < 8; ++i) {
            irect_t at = P_MobjCells(flight[i]);
            CHECK(!P_HasMoveOrder(flight[i]) && L_Contains(&level, at.x, at.y) && L_Contains(&level, at.x + at.w - 1, at.y + at.h - 1));
            for (int j = 0; j < i; ++j) {
                CHECK(W2_Distance(flight[i], flight[j]) > 0);
            }
        }
        if (!leg) {
            CHECK(!W2_Distance(flight[0], yard));
        }
    }
    return 0;
}

static int follow_orders(void) {
    open_field();
    consoleplayer = 0;
    mobj_t *escort = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(3.5, 5.5), 0), MT_FOOTMAN);
    mobj_t *leader = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(8.5, 5.5), 0), MT_KNIGHT);
    CHECK(escort && leader);
    ticcmd_t join = {.order = TC_ORDER, .count = 1, .units = {escort->id}, .position = leader->core.position, .target = leader->id};
    ticcmd_t go   = {.order = TC_MOVE,  .count = 1, .units = {leader->id}, .position = fixed3_from_fixed2(FIXED2_LIT(20.5, 5.5), 0)};
    ticcmd_t stop = {.order = TC_STOP,  .count = 1, .units = {escort->id}};
    G_RunTiccmd(0, &join);
    for (int t = 0; t < 220; ++t) {
        P_Ticker();
    }
    CHECK(escort->target == leader && !P_HasMoveOrder(escort) && W2_Distance(escort, leader) == 1);
    G_RunTiccmd(0, &go);
    for (int t = 0; t < 650; ++t) {
        P_Ticker();
    }
    CHECK(escort->target == leader && W2_Distance(escort, leader) == 1 && leader->movement.order_arrived);
    /* a follower approaching from east or south must close the same gap
     * as one approaching from the opposite direction */
    go.position = fixed3_from_fixed2(FIXED2_LIT(6.5, 5.5), 0);
    G_RunTiccmd(0, &go);
    for (int t = 0; t < 750; ++t) {
        P_Ticker();
    }
    fixed2_t gap = fixed2_sub(fixed3_xy(leader->core.position), fixed3_xy(escort->core.position));
    CHECK(leader->movement.order_arrived && !P_HasMoveOrder(escort) && abs(gap.x) <= FIXED_ONE && abs(gap.y) <= FIXED_ONE);
    G_RunTiccmd(0, &stop);
    CHECK(!escort->target && !escort->w2.march && !P_HasMoveOrder(escort));
    G_RunTiccmd(0, &join);
    P_RemoveMobj(leader);
    P_Ticker();
    CHECK(!escort->target && !escort->w2.march && !P_HasMoveOrder(escort));
    return 0;
}

/* a neighbour touches the unit at the narrow entrance. Separating the
 * pair must not cause a replan to the same turn every four tics. */
static int breach(void) {
    open_field();
    w2_mark_footprint(0,  9, (isize2_t){8,  1});
    w2_mark_footprint(9,  9, (isize2_t){23, 1});
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(8.5,  8.5), 0), MT_GRUNT);
    mobj_t *near = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(7.74, 8.3), 0), MT_GRUNT);
    CHECK(unit && near && P_MoveUnitTo(&level, unit, FIXED2_LIT(8.5, 12.5)));
    P_SeparateUnits(&level);
    CHECK(unit->core.position.x == FIXED_LIT(8.5));
    for (int t = 0; t < 300 && P_HasMoveOrder(unit); ++t) {
        P_Ticker();
        CHECK(P_CheckPosition(&level, unit, fixed3_xy(unit->core.position)));
        CHECK(!unit->movement.replans);
    }
    CHECK(unit->movement.order_arrived && fixed2_equal(fixed3_xy(unit->core.position), FIXED2_LIT(8.5, 12.5)));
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
    RTS_RUN(check_reissued_goal());
    RTS_RUN(check_diagonal());
    RTS_RUN(check_oblique());
    RTS_RUN(blocked_turn());
    RTS_RUN(narrow_turn());
    RTS_RUN(wall_lane());
    RTS_RUN(formation());
    RTS_RUN(facings());
    RTS_RUN(move_orders());
    RTS_RUN(flight_orders());
    RTS_RUN(follow_orders());
    RTS_RUN(breach());
    P_FreeLevel(&level);
    puts("PASS: 17 movement cycles, diagonal and oblique routes with stable GRP facings");
    return 0;
}
