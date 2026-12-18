#include "t_local.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II attack ground", #c)

/* An open 24x20 field of plain land, as the combat tests use. */
static void fixture(void) {
    P_FreeLevel(&level);
    P_InitThinkers();
    G_InitGame();
    consoleplayer = 0;
    level.width = 24;
    level.height = 20;
    int cells = level.width * level.height;
    level.tile_ids = calloc((size_t)cells, sizeof(*level.tile_ids));
    level.blocked = calloc((size_t)cells, 1);
    level.cell_solid = calloc((size_t)cells, 1);
    level.cell_terrain = calloc((size_t)cells, 1);
    level.speeds = calloc(1, sizeof(*level.speeds));
    level.speeds->class_count = 2;
    level.speeds->terrain[1][0] = 100;
}

static mobj_t *spawn(int type, int x, int y, int owner) {
    isize2_t foot = mobjinfo[type].w2.footprint;
    bool structure = (mobjinfo[type].w2.flags & W2_STRUCTURE) != 0;
    fixed2_t at = structure ? (fixed2_t){FIXED_FROM_INT(x) + foot.w * (FIXED_ONE / 2), FIXED_FROM_INT(y) + foot.h * (FIXED_ONE / 2)} : fixed2_cell_center((ivec2_t){x, y});
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), (uint16_t)type);
    assert(unit);
    unit->owner = (uint8_t)owner;
    unit->team = (uint8_t)(owner < 8 ? owner : 8);
    unit->allegiance = owner == 0 ? ALLEGIANCE_PLAYER : owner >= 8 ? ALLEGIANCE_NEUTRAL : ALLEGIANCE_ENEMY;
    if (structure) w2_mark_footprint(x, y, foot);
    return unit;
}

static void tick(int count) { while (count-- > 0) P_Ticker(); }

static fixed3_t cell_point(int x, int y) {
    return fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0);
}

/* Shots that `source` loosed at the ground: its own projectile kind with no
 * unit subject. Impact puffs also carry no subject, so the kind decides. */
static int ground_shots(const mobj_t *source) {
    int count = 0, kind = mobjinfo[source->type_id].w2.projectile;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *shot = (const mobj_t *)th;
        if (th->function == P_MobjThinker && shot->type_id == MT_W2_EFFECT && !shot->remove &&
            shot->target == source && shot->w2.fx.kind == kind && shot->w2.fx.subject == 0) ++count;
    }
    return count;
}

static void ground_order(const mobj_t *unit, fixed3_t point) {
    ticcmd_t cmd = {.order = TC_ATTACK_GROUND, .count = 1, .units = {unit->id}, .position = point};
    G_RunTiccmd(unit->owner, &cmd);
}

/* the CD command applies to siege units and capital ships */
static int test_capability(void) {
    fixture();
    mobj_t *ballista = spawn(MT_BALLISTA, 3, 3, 0);
    mobj_t *catapult = spawn(MT_CATAPULT, 3, 6, 0);
    mobj_t *footman = spawn(MT_FOOTMAN, 3, 9, 0);
    mobj_t *archer = spawn(MT_ARCHER, 3, 12, 0);
    mobj_t *farm = spawn(MT_FARM, 10, 10, 0);
    CHECK(W2_CanAttackGround(ballista));
    CHECK(W2_CanAttackGround(catapult));
    CHECK(!W2_CanAttackGround(footman));
    CHECK(!W2_CanAttackGround(archer));
    CHECK(!W2_CanAttackGround(farm));
    CHECK(!W2_CanAttackGround(NULL));
    CHECK(!W2_CanAttackGround(spawn(MT_HUMAN_DESTROYER,    8,  8, 0)));
    CHECK(!W2_CanAttackGround(spawn(MT_HUMAN_CANNON_TOWER, 8, 14, 0)));
    /* Attack Ground is an attack for the wargus buttons: a footman's order is refused. */
    ground_order(footman, cell_point(14, 9));
    CHECK(!footman->w2.ground.active);
    ground_order(ballista, cell_point(-2, 4));
    CHECK(!ballista->w2.ground.active);
    return 0;
}

/* a mobile siege unit closes to firing range and keeps its point order */
static int test_approach(void) {
    fixture();
    mobj_t *ballista = spawn(MT_BALLISTA, 2, 4, 0);
    mobj_t *victim = spawn(MT_FOOTMAN, 12, 4, 1);
    fixed3_t point = cell_point(12, 4);
    ground_order(ballista, point);
    CHECK(ballista->w2.ground.active);
    CHECK(ballista->w2.ground.position.x == point.x && ballista->w2.ground.position.y == point.y);
    int hp = victim->hp;
    for (int t = 0; t < 2000 && !ground_shots(ballista); ++t) {
        tick(1);
    }
    CHECK(ground_shots(ballista) && ballista->w2.ground.active && !P_HasMoveOrder(ballista));
    tick(80);
    CHECK(victim->hp < hp);
    return 0;
}

/* Until it fires, the ground order is the ballista's only goal: an enemy
 * in reach that the unit would otherwise acquire is left alone. */
static int test_no_unit_target_while_pending(void) {
    fixture();
    mobj_t *ballista = spawn(MT_BALLISTA, 2, 4, 0);
    mobj_t *farm = spawn(MT_FARM, 4, 4, 1);
    int farm_hp = farm->hp;
    ground_order(ballista, cell_point(16, 14));
    CHECK(ballista->w2.ground.active);
    for (int t = 0; t < 1200; ++t) {
        tick(1);
        CHECK(!ballista->attack.target && ballista->w2.ground.active && farm->hp == farm_hp);
    }
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {ballista->id}, .position = cell_point(20, 10)});
    CHECK(!ballista->w2.ground.active);
    return 0;
}

/* A stop order abandons the ground order before the shot. */
static int test_stop_cancels(void) {
    fixture();
    mobj_t *ballista = spawn(MT_BALLISTA, 2, 4, 0);
    mobj_t *guard = spawn(MT_FOOTMAN, 9, 4, 1);
    guard->w2.stand_ground = true;
    ground_order(ballista, cell_point(9, 4));
    CHECK(ballista->w2.ground.active);
    ticcmd_t stop = {.order = TC_STOP, .count = 1, .units = {ballista->id}};
    G_RunTiccmd(0, &stop);
    CHECK(!ballista->w2.ground.active);
    /* Idle, the ballista may still auto-acquire the victim; a ground shot must not happen. */
    for (int t = 0; t < 600; ++t) {
        tick(1);
        CHECK(ground_shots(ballista) == 0);
    }
    return 0;
}

/* a stationary adjacent enemy is inside both siege engines' dead zone */
static int test_minimum_range(void) {
    for (int ground = 0; ground < 2; ++ground) {
        fixture();
        mobj_t *siege  = spawn(MT_BALLISTA + ground, 8, 8, 0);
        mobj_t *victim = spawn(MT_GRUNT,             9, 8, 1);
        victim->w2.stand_ground = true;
        CHECK(!P_InAttackRange(siege, victim));
        if (ground) {
            ground_order(siege, victim->core.position);
        } else {
            G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK, .count = 1, .units = {siege->id}, .target = victim->id, .position = victim->core.position});
        }
        int hp = victim->hp;
        for (int t = 0; t < 300 && victim->hp == hp; ++t) {
            tick(1);
        }
        CHECK(victim->hp < hp && W2_Distance(siege, victim) >= 2);
    }
    return 0;
}

/* count releases over 799 world tics against the original 0x19aa4 and
 * slot 4 in MAINDAT 278. A broken wall ends order 11 at the next check. */
static int test_salvos(void) {
    static const struct {
        int type;
        int first;
        int period;
    } cases[] = {
        {MT_BALLISTA,          29, 200},
        {MT_CATAPULT,           4, 200},
        {MT_BATTLESHIP,         4, 230},
        {MT_OGRE_JUGGERNAUGHT, 4, 230}
    };
    fixture();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level) && G_LoadLevelData(g_game_default_root, &level));
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        for (int wall = 0; wall <= 1; ++wall) {
            ivec2_t  cell = {20, 16};
            fixed3_t at   = i < 2 ? cell_point(16, 16) : fixed3_from_fixed2(FIXED2_LIT(17, 17), 0);
            mobj_t  *unit = P_SpawnMobj(at, cases[i].type);
            CHECK(unit && W2_CanAttackGround(unit));
            if (wall) {
                level.tile_ids[L_Index(&level, cell.x, cell.y)] = 0x090;
                w2_walls_init(&level);
            }
            ticcmd_t cmd = {.order = wall ? TC_ORDER : TC_ATTACK_GROUND, .count = 1, .units = {unit->id}, .position = cell_point(cell.x, cell.y)};
            G_RunTiccmd(unit->owner, &cmd);
            CHECK(unit->w2.ground.active && unit->w2.ground.wall == wall);
            int      hits = 0;
            uint32_t last = 0;
            for (int t = 1; t < 800; ++t) {
                if (wall && t == 310) {
                    W2_ClearTile(cell);
                }
                tick(1);
                for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                    mobj_t *shot = (mobj_t *)th;
                    if (th->function != P_MobjThinker || shot->type_id != MT_W2_EFFECT || shot->target != unit || shot->id <= last || shot->w2.fx.kind != mobjinfo[unit->type_id].w2.projectile) {
                        continue;
                    }
                    int expected = cases[i].first + hits * cases[i].period;
                    if (!W2_Legacy() && cases[i].type == MT_BALLISTA) {
                        --expected;
                    }
                    if (t != expected) {
                        fprintf(stderr, "type %d wall %d shot %d tic %d expected %d\n", unit->type_id, wall, hits, t, expected);
                    }
                    CHECK(t == expected);
                    /* keep the fixture wall intact until the scripted removal */
                    if (wall) {
                        P_RemoveMobj(shot);
                    }
                    last = shot->id;
                    ++hits;
                }
            }
            CHECK(hits == (wall ? 2 : 4) && unit->w2.ground.active == !wall);
            P_FreeThinkers();
            P_InitThinkers();
        }
    }
    return 0;
}

int        main(void) {
    RTS_RUN(test_capability());
    RTS_RUN(test_approach());
    W2_SetLegacy(true);
    RTS_RUN(test_salvos());
    W2_SetLegacy(false);
    RTS_RUN(test_salvos());
    RTS_RUN(test_no_unit_target_while_pending());
    RTS_RUN(test_stop_cancels());
    RTS_RUN(test_minimum_range());
    P_FreeLevel(&level);
    puts("PASS: CD ground fire repeats, wall attacks end at the breach, stop and move cancel");
    return 0;
}
