#include "t_local.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <string.h>

#define CHECK(c) RTS_CHECK(c, "Warcraft II combat", #c)

static void open_field(int width, int height) {
    P_FreeLevel(&level);
    P_InitThinkers();
    G_InitGame();
    consoleplayer = 0;
    level.width  = width;
    level.height = height;
    int cells = level.width * level.height;
    level.tile_ids = calloc((size_t)cells, sizeof(*level.tile_ids));
    level.blocked = calloc((size_t)cells, 1);
    level.cell_solid = calloc((size_t)cells, 1);
    level.cell_terrain = calloc((size_t)cells, 1);
    level.speeds = calloc(1, sizeof(*level.speeds));
    level.speeds->class_count = 2;
    level.speeds->terrain[1][0] = 100;
}

static void fixture(void) {
    open_field(24, 20);
}

/* Units stand at a cell centre; structures at the centre of their footprint
 * from a top-left cell, as w2_spawn_units places them. */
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

/* Any actor still in the world, corpses included (P_MobjById skips the dead). */
static mobj_t *find_id(uint32_t id) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && unit->id == id && !unit->remove) return unit;
    }
    return NULL;
}

static int group_of(const mobj_t *unit) { return states[unit->core.state_id].group; }

static bool attack_order(mobj_t *unit, const mobj_t *target) {
    ticcmd_t cmd = {.order = TC_ATTACK, .count = 1, .units = {unit->id}, .target = target->id,
                    .position = target->core.position};
    G_RunTiccmd(unit->owner, &cmd);
    return unit->attack.target == target;
}

static int test_tables(void) {
    fixture();
    const mobjtype_t *footman = &actor_types[MT_FOOTMAN - 1];
    const mobjtype_t *peasant = &actor_types[MT_PEASANT - 1];
    CHECK((footman->traits & (MF_ATTACK | MF_NOAUTOTARGET)) == MF_ATTACK);
    CHECK((peasant->traits & (MF_ATTACK | MF_NOAUTOTARGET)) == (MF_ATTACK | MF_NOAUTOTARGET));
    CHECK(!(actor_types[MT_FARM - 1].traits & MF_ATTACK));
    CHECK(actor_types[MT_HUMAN_GUARD_TOWER - 1].traits & MF_ATTACK);
    CHECK(!(actor_types[MT_HUMAN_TRANSPORT - 1].traits & MF_ATTACK));
    CHECK(footman->attack.range == FIXED_ONE && actor_types[MT_ARCHER - 1].attack.range == 4 * FIXED_ONE);
    CHECK(footman->footprint.w == 1 && actor_types[MT_FARM - 1].footprint.w == 2 &&
          actor_types[MT_TOWN_HALL - 1].footprint.h == 4);
    /* State rows follow the retail GRP layout and the Wargus waits. */
    CHECK(mobjinfo[MT_FOOTMAN].missilestate == W2_ATTACK_STATE(0));
    CHECK(mobjinfo[MT_FOOTMAN].deathstate == W2_DEATH_STATE(0));
    CHECK(states[W2_ATTACK_STATE(0)].frame == 5 && states[W2_ATTACK_STATE(0)].count == 3 &&
          states[W2_ATTACK_STATE(0)].tics == 3 && states[W2_ATTACK_STATE(0)].group == W2_GROUP_ATTACK);
    CHECK(states[W2_ATTACK_STATE(0) + 1].frame == 8 && states[W2_ATTACK_STATE(0) + 1].action == A_W2_Attack);
    CHECK(states[W2_ATTACK_STATE(0) + 2].nextstate == mobjinfo[MT_FOOTMAN].spawnstate);
    CHECK(states[W2_DEATH_STATE(0)].frame == 9 && states[W2_DEATH_STATE(0)].count == 2 &&
          states[W2_DEATH_STATE(0) + 1].frame == 11 && states[W2_DEATH_STATE(0) + 1].tics == 100 &&
          states[W2_DEATH_STATE(0) + 1].nextstate == 0);
    CHECK(states[W2_ATTACK_STATE(8)].frame == 5 && states[W2_ATTACK_STATE(8) + 1].frame == 6 &&
          states[W2_ATTACK_STATE(8) + 2].tics == 45 && states[W2_DEATH_STATE(8)].frame == 7);
    CHECK(states[W2_DEATH_STATE(6) + 2].frame == 12 && states[W2_DEATH_STATE(6) + 2].count == 2);
    CHECK(states[W2_DEATH_STATE(2)].frame == 10 && states[W2_ATTACK_STATE(2) + 2].frame == 9);
    CHECK(mobjinfo[MT_BALLISTA].deathstate == 0 && mobjinfo[MT_BALLISTA].missilestate == W2_ATTACK_STATE(4));
    CHECK(states[W2_DEATH_STATE(58)].action == A_W2_Collapse && mobjinfo[MT_FARM].deathstate == W2_DEATH_STATE(58));
    CHECK(mobjinfo[MT_FARM].missilestate == 0);
    CHECK(states[mobjinfo[MT_FOOTMAN].spawnstate].action == A_Look &&
          !states[mobjinfo[MT_FARM].spawnstate].action);
    return 0;
}

/* One attack's length in tics equals the Wargus anim.lua Attack row total
 * at 30 cycles a second. */
static int attack_cycle(int type) {
    int row = W2_ATTACK_STATE(type - 1), tics = states[row].count * states[row].tics;
    for (int state = row + 1; state && states[state].group == W2_GROUP_ATTACK; state = states[state].nextstate)
        tics += states[state].count * states[state].tics;
    return tics;
}

static int test_attack_cycles(void) {
    static const struct { int type, tics; } rows[] = {
        {MT_FOOTMAN, 25}, {MT_GRUNT, 25}, {MT_KNIGHT, 25}, {MT_AXETHROWER, 74}, {MT_ARCHER, 65},
        {MT_MAGE, 40}, {MT_DEATH_KNIGHT, 40}, {MT_GRYPHON_RIDER, 190}, {MT_DRAGON, 190},
        {MT_HUMAN_GUARD_TOWER, 60}, {MT_ORC_GUARD_TOWER, 60},
        {MT_HUMAN_CANNON_TOWER, 151}, {MT_ORC_CANNON_TOWER, 151},
        {MT_HUMAN_DESTROYER, 120}, {MT_BATTLESHIP, 230},
        {MT_PEASANT, 25}, {MT_PEON, 25}, {MT_BALLISTA, 200}, {MT_CATAPULT, 200},
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(*rows); ++i) {
        if (attack_cycle(rows[i].type) != rows[i].tics)
            fprintf(stderr, "type %d attack cycle %d, Wargus %d\n", rows[i].type, attack_cycle(rows[i].type), rows[i].tics);
        CHECK(attack_cycle(rows[i].type) == rows[i].tics);
    }
    return 0;
}

static int test_wargus_roll(void) {
    fixture();
    mobj_t *footman = spawn(MT_FOOTMAN, 4, 4, 0);
    mobj_t *grunt   = spawn(MT_GRUNT,   6, 4, 1);
    for (unsigned roll = 0; roll < 32; ++roll) {
        CHECK(W2_AttackDamage(footman, grunt, roll) == 7 - (int)(roll % 4));
    }
    W2_ApplyUpgrade(0, W2_UPGRADE_SWORD1);
    CHECK(W2_BasicDamage(footman) == 6 && W2_PiercingDamage(footman) == 5);
    CHECK(W2_AttackDamage(footman, grunt, 0) == 9 && W2_AttackDamage(footman, grunt, 4) == 5);
    CHECK(w2_hit_damage(20, 0, 20, 7) == 1);
    CHECK(w2_hit_damage(300, 30, 0, 0) == 330);
    return 0;
}

/* CD 0x21260 with controlled rolls */
static int test_damage_roll(void) {
    fixture();
    mobj_t *footman = spawn(MT_FOOTMAN, 4, 4, 0);
    mobj_t *grunt = spawn(MT_GRUNT, 6, 4, 1);
    mobj_t *archer = spawn(MT_ARCHER, 4, 8, 0);
    CHECK(W2_PiercingDamage(footman) == 3 && W2_Armor(grunt) == 2);
    for (unsigned roll = 0; roll < 5; ++roll) {
        CHECK(W2_AttackDamage(footman, grunt, roll) == 4 + (int)roll);
    }
    level.upgrades[MT_FOOTMAN][0].weapon = 1;
    CHECK(W2_BasicDamage(footman) == 8 && W2_PiercingDamage(footman) == 3 && W2_AttackDamage(footman, grunt, 5) == 10);
    level.upgrades[MT_FOOTMAN][0].weapon = 2;
    CHECK(W2_BasicDamage(footman) == 10 && W2_AttackDamage(footman, grunt, 0) == 6 && W2_AttackDamage(footman, grunt, 6) == 12);
    level.upgrades[MT_GRUNT][1].armor = 1;
    CHECK(W2_Armor(grunt) == 4 && W2_AttackDamage(footman, grunt, 0) == 5);
    level.upgrades[MT_GRUNT][1].armor = 2;
    CHECK(W2_Armor(grunt) == 6 && W2_AttackDamage(footman, grunt, 0) == 4 && W2_AttackDamage(footman, grunt, 4) == 8);
    level.upgrades[MT_FOOTMAN][0].weapon = 0;
    level.upgrades[MT_GRUNT][1].armor    = 0;
    level.upgrades[MT_FOOTMAN][1].weapon = 2;
    CHECK(W2_BasicDamage(footman) == 6);
    int base = W2_PiercingDamage(archer);
    level.upgrades[MT_ARCHER][0].weapon = 1;
    CHECK(W2_PiercingDamage(archer) == base + 1);
    mobj_t *farm = spawn(MT_FARM, 10, 10, 1);
    CHECK(W2_AttackDamage(footman, farm, 0) == 2 && W2_AttackDamage(footman, farm, 2) == 4);
    uint32_t before = W2_CombatState();
    CHECK(!w2_hit_damage(20, 0, 20, W2_ROLL_HIT) && W2_CombatState() == before);
    CHECK(w2_hit_damage(300, 30, 0, 165) == 255);
    /* The synced roll replays from its seed. */
    W2_SeedCombat(7);
    uint32_t first[4];
    for (int i = 0; i < 4; ++i) first[i] = W2_SyncRand();
    W2_SeedCombat(7);
    for (int i = 0; i < 4; ++i) CHECK(W2_SyncRand() == first[i]);
    CHECK(first[0] != first[1]);
    return 0;
}

/* record damage events for the same horizontal duel as the live Wargus
 * comparison. Strike spacing is independent of the two random streams. */
static int test_duel(void)            {
    fixture();
    mobj_t *units[] = {spawn(MT_FOOTMAN, 5, 5, 0), spawn(MT_GRUNT, 6, 5, 1)};
    int     hp[]    = {units[0]->hp, units[1]->hp};
    CHECK(P_InitSight());
    P_UpdateSight();
    for (int tic = 1; tic <= 120; ++tic) {
        if (tic == 10) {
            CHECK(attack_order(units[0], units[1]));
            CHECK(attack_order(units[1], units[0]));
        }
        tick(1);
        for (int i = 0; i < 2; ++i) {
            if (units[i]->hp < hp[i]) {
                printf("DUEL %d %d %d\n", i + 1, tic, hp[i] - units[i]->hp);
                hp[i] = units[i]->hp;
            }
        }
    }
    CHECK(hp[0] < units[0]->max_hp && hp[1] < units[1]->max_hp);
    return 0;
}

/* Two melee units beside each other on the diagonal find each other, trade
 * blows through the attack rows, and the loser falls, rests, and is removed. */
static int test_melee_and_death(void) {
    fixture();
    mobj_t *footman = spawn(MT_FOOTMAN, 5, 5, 0);
    mobj_t *grunt = spawn(MT_GRUNT, 6, 6, 1);
    uint32_t footman_id = footman->id, grunt_id = grunt->id;
    bool attacked = false;
    int first_hit = 0;
    for (int i = 0; i < 60 && grunt->hp == grunt->max_hp; ++i) {
        tick(1);
        attacked |= group_of(footman) == W2_GROUP_ATTACK;
        first_hit = i + 1;
    }
    CHECK(attacked && grunt->hp < grunt->max_hp);
    CHECK(first_hit >= 10 && first_hit <= 20); /* Four tics of looking, nine of windup. */
    CHECK(grunt->max_hp - grunt->hp >= 4 && grunt->max_hp - grunt->hp <= 7);
    CHECK(footman->attack.target == grunt);
    CHECK(grunt->attack.target == footman); /* Doom's retaliation. */
    mobj_t *dead = NULL, *alive = NULL;
    for (int i = 0; i < 2000 && !dead; ++i) {
        tick(1);
        if (footman->hp <= 0) { dead = footman; alive = grunt; }
        else if (grunt->hp <= 0) { dead = grunt; alive = footman; }
    }
    CHECK(dead && alive);
    uint32_t dead_id = dead == footman ? footman_id : grunt_id;
    CHECK(dead->hp == 0 && !(dead->traits & (MF_SELECTABLE | MF_ATTACK | MF_MOBILE)));
    CHECK(group_of(dead) == W2_GROUP_DEATH);
    CHECK(dead->core.state_id == W2_DEATH_STATE(dead->type_id - 1));
    int falling = 0;
    while (falling < 8 && dead->core.state_id == W2_DEATH_STATE(dead->type_id - 1)) { tick(1); ++falling; }
    CHECK(falling >= 5 && falling <= 7); /* Two frames of three tics each. */
    CHECK(find_id(dead_id) == dead && dead->core.state_id == W2_DEATH_STATE(dead->type_id - 1) + 1);
    CHECK(!P_MobjById(dead_id)); /* No longer a live target. */
    tick(12); /* The winner finishes its attack row and finds nothing else. */
    CHECK(alive->hp > 0 && group_of(alive) == W2_GROUP_STAND);
    CHECK(!alive->attack.target || alive->attack.target == dead);
    int hp = alive->hp;
    tick(78);
    CHECK(find_id(dead_id) == dead && alive->hp == hp); /* Rests on the ground for a hundred tics. */
    tick(20);
    CHECK(!find_id(dead_id));
    CHECK(P_MobjById(dead == footman ? grunt_id : footman_id) == alive && alive->hp > 0);
    CHECK(!alive->attack.target); /* Removal drops the last reference. */
    CHECK(group_of(alive) == W2_GROUP_STAND);
    return 0;
}

/* Range is Warcraft's tile distance: a melee unit reaches neighbours only
 * and an archer four cells, an order walks a unit into range. */
static int test_range_and_orders(void) {
    fixture();
    mobj_t *footman = spawn(MT_FOOTMAN, 5, 5, 0);
    mobj_t *grunt = spawn(MT_GRUNT, 7, 5, 1);
    footman->w2.stand_ground = true;
    grunt->w2.stand_ground   = true;
    tick(60);
    CHECK(grunt->hp == grunt->max_hp && footman->hp == footman->max_hp);
    CHECK(!footman->attack.target && group_of(footman) == W2_GROUP_STAND);
    CHECK(!P_InAttackRange(footman, grunt));
    CHECK(attack_order(footman, grunt));
    for (int i = 0; i < 300 && grunt->hp == grunt->max_hp; ++i) tick(1);
    CHECK(grunt->hp < grunt->max_hp);
    ivec2_t a = fixed2_cell(fixed3_xy(footman->core.position));
    ivec2_t b = fixed2_cell(fixed3_xy(grunt->core.position));
    CHECK(abs(a.x - b.x) <= 1 && abs(a.y - b.y) <= 1);

    fixture();
    mobj_t *archer = spawn(MT_ARCHER, 5, 5, 0);
    mobj_t *far = spawn(MT_GRUNT, 10, 5, 1);
    archer->w2.stand_ground = true;
    far->w2.stand_ground    = true;
    tick(120);
    CHECK(far->hp == far->max_hp && !archer->attack.target);
    far->core.position = fixed3_from_fixed2(FIXED2_LIT(9.5, 1.5), 0);
    for (int i = 0; i < 120 && far->hp == far->max_hp; ++i) tick(1);
    CHECK(far->hp < far->max_hp);
    CHECK(archer->core.position.x == fixed3_from_fixed2(FIXED2_LIT(5.5, 5.5), 0).x); /* Shot from where it stood. */
    return 0;
}

/* A melee unit razes a structure from the cell beside its footprint. The
 * ground clears at once; the rubble (Wargus destroyed-place, two frames of
 * 200 cycles) lies there a while and then vanishes. */
static int test_building_destroyed(void) {
    fixture();
    mobj_t *grunt = spawn(MT_GRUNT, 7, 8, 0);
    mobj_t *farm = spawn(MT_FARM, 8, 8, 1);
    uint32_t farm_id = farm->id;
    farm->hp = 20;
    CHECK(level.cell_solid[L_Index(&level, 8, 8)] && level.blocked[L_Index(&level, 9, 9)]);
    CHECK(P_InAttackRange(grunt, farm));
    for (int i = 0; i < 400 && farm->hp > 0; ++i) tick(1);
    CHECK(farm->hp == 0 && find_id(farm_id) == farm);
    CHECK(farm->core.state_id == W2_DEATH_STATE(MT_FARM - 1) && group_of(farm) == W2_GROUP_DEATH);
    CHECK(farm->core.sprite_id == W2_SPRITE_RUBBLE && farm->core.frame == 0);
    CHECK(!strcmp(farm->core.sprite_name, "destroyed-site"));
    tick(1);
    CHECK(!level.cell_solid[L_Index(&level, 8, 8)] && !level.cell_solid[L_Index(&level, 9, 9)]);
    CHECK(!level.blocked[L_Index(&level, 8, 8)] && !level.blocked[L_Index(&level, 9, 9)]);
    CHECK(!P_MobjById(farm_id) && grunt->hp == grunt->max_hp);
    CHECK(!grunt->attack.target || grunt->attack.target == farm); /* A corpse, not a target. */
    tick(200);
    CHECK(find_id(farm_id) == farm && farm->core.frame == 1); /* The second rubble frame. */
    tick(190);
    CHECK(find_id(farm_id) == farm);
    tick(12);
    CHECK(!find_id(farm_id) && !grunt->attack.target);
    /* A one-cell footprint uses the small sheet; sea structures the water frames. */
    CHECK(states[W2_DEATH_STATE(MT_HUMAN_WALL - 1)].sprite == W2_SPRITE_SMALL_RUBBLE);
    CHECK(states[W2_DEATH_STATE(MT_HUMAN_OIL_PLATFORM - 1)].frame == 2 &&
          states[W2_DEATH_STATE(MT_HUMAN_OIL_PLATFORM - 1) + 1].frame == 3);
    CHECK(states[W2_DEATH_STATE(MT_TOWN_HALL - 1)].tics == 200 && states[W2_DEATH_STATE(MT_TOWN_HALL - 1) + 1].nextstate == 0);
    /* A diagonal neighbour of a four-cell hall reaches it too; two cells off does not. */
    mobj_t *hall = spawn(MT_TOWN_HALL, 12, 12, 1);
    mobj_t *ogre = spawn(MT_OGRE, 11, 11, 0);
    mobj_t *knight = spawn(MT_KNIGHT, 10, 14, 0);
    CHECK(P_InAttackRange(ogre, hall) && !P_InAttackRange(knight, hall));
    return 0;
}

/* Neutral mines and critters are left alone unless ordered; workers never
 * start fights but do what they are told. */
static int test_neutral_and_cowards(void) {
    fixture();
    mobj_t *footman = spawn(MT_FOOTMAN, 11, 12, 0);
    mobj_t *mine = spawn(MT_GOLD_MINE, 12, 12, 15);
    mobj_t *critter = spawn(MT_CRITTER, 11, 13, 15);
    uint32_t critter_id = critter->id;
    tick(100);
    CHECK(mine->hp == mine->max_hp && critter->hp == critter->max_hp && !footman->attack.target);
    CHECK(attack_order(footman, critter));
    /* Five hit points and no death art: one blow, and it is gone at once. */
    for (int i = 0; i < 100 && find_id(critter_id); ++i) tick(1);
    CHECK(!find_id(critter_id) && mine->hp == mine->max_hp);
    CHECK(attack_order(footman, mine));
    for (int i = 0; i < 100 && mine->hp == mine->max_hp; ++i) tick(1);
    CHECK(mine->hp < mine->max_hp);

    fixture();
    mobj_t *peasant = spawn(MT_PEASANT, 7, 8, 0);
    mobj_t *farm = spawn(MT_FARM, 8, 8, 1);
    tick(100);
    CHECK(farm->hp == farm->max_hp && !peasant->attack.target);
    CHECK(attack_order(peasant, farm));
    for (int i = 0; i < 100 && farm->hp == farm->max_hp; ++i) tick(1);
    CHECK(farm->hp < farm->max_hp && group_of(peasant) != W2_GROUP_WORK);
    return 0;
}

/* a human patrol and computer fighter can engage outside melee range */
static int test_reaction(void) {
    fixture();
    mobj_t *footman = spawn(MT_FOOTMAN, 5, 5, 0);
    mobj_t *grunt   = spawn(MT_GRUNT,  11, 5, 1);
    CHECK(!P_AttackTarget(footman) && !P_AttackTarget(grunt));
    A_Look(footman);
    A_Look(grunt);
    CHECK(!footman->attack.target && grunt->attack.target == footman);
    grunt->core.position = fixed3_from_fixed2(FIXED2_LIT(9.5, 5.5), 0);
    A_Look(footman);
    CHECK(!footman->attack.target);
    footman->waypoints = (waypoints_t){.mode = WP_LOOP, .count = 2, .points = {{12, 5}, {5, 5}}};
    A_Look(footman);
    CHECK(footman->attack.target == grunt && !P_InAttackRange(footman, grunt));
    tick(180);
    CHECK(footman->hp < footman->max_hp && grunt->hp < grunt->max_hp);
    fixture();
    mobj_t *archer = spawn(MT_ARCHER, 6, 6, 0);
    spawn(MT_PIG_FARM, 7, 6, 1);
    spawn(MT_PEON,     6, 7, 1);
    mobj_t *ogre   = spawn(MT_OGRE,   9, 6, 1);
    CHECK(P_AttackTarget(archer) == ogre);
    mobj_t *dragon = spawn(MT_DRAGON, 6, 9, 1);
    CHECK(P_AttackTarget(archer) == dragon);
    archer->attack.target = ogre;
    CHECK(P_AttackTarget(archer) == ogre);
    archer->w2.stand_ground = true;
    ogre->core.position = fixed3_from_fixed2(FIXED2_LIT(20.5, 6.5), 0);
    CHECK(P_AttackTarget(archer) == dragon);
    return 0;
}

static int test_context_orders(void) {
    fixture();
    mobj_t  *footman = spawn(MT_FOOTMAN, 5, 5, 0);
    mobj_t  *archer  = spawn(MT_ARCHER,  8, 6, 1);
    ticcmd_t point   = {.order = TC_ORDER, .count = 1, .units = {footman->id}, .position = fixed3_from_fixed2(FIXED2_LIT(18.5, 5.5), 0)};
    G_RunTiccmd(0, &point);
    CHECK(P_HasMoveOrder(footman) && footman->move_only);
    P_ProvokeMobj(footman, archer);
    A_Look(footman);
    CHECK(!footman->attack.target && P_HasMoveOrder(footman));
    point.order = TC_ATTACK;
    G_RunTiccmd(0, &point);
    CHECK(footman->w2.march == W2_ADVANCE);
    A_Look(footman);
    CHECK(!footman->attack.target);
    P_ProvokeMobj(footman, archer);
    CHECK(footman->attack.target == archer);
    point.order = TC_MOVE;
    G_RunTiccmd(0, &point);
    CHECK(!footman->attack.target && !footman->w2.march);
    point.order    = TC_ORDER;
    point.target   = archer->id;
    point.position = archer->core.position;
    G_RunTiccmd(0, &point);
    CHECK(footman->attack.target == archer && !footman->move_only);
    return 0;
}

/* the original 0x18e88 returned order 12 for each responder. Move a
 * single idle footman across 40 by 40 candidate positions centred near
 * a footman, destroyer or hall. The last two samples use posted guards. */
static int test_alarm_area(void) {
    static const struct {
        int      type;
        int      owner;
        bool     posted;
        uint32_t hash;
    } cases[] = {
        {MT_FOOTMAN,         0, false, 0x3ad6f645},
        {MT_HUMAN_DESTROYER, 0, false, 0x153b5505},
        {MT_TOWN_HALL,       0, false, 0x17fb371d},
        {MT_FOOTMAN,         1, false, 0xce7ed7e5},
        {MT_HUMAN_DESTROYER, 1, false, 0xce7ed7e5},
        {MT_TOWN_HALL,       1, false, 0x78880757},
        {MT_FOOTMAN,         1, true,  0xecda5a44},
        {MT_TOWN_HALL,       1, true,  0x23376a55}
    };
    for (size_t s = 0; s < sizeof(cases) / sizeof(*cases); ++s) {
        open_field(64, 64);
        int      owner  = cases[s].owner;
        mobj_t  *unit   = spawn(cases[s].type, 24, 24,  owner);
        mobj_t  *enemy  = spawn(MT_ARCHER,     32, 28, !owner);
        mobj_t  *guard  = spawn(MT_FOOTMAN,     1,  1,  owner);
        uint32_t digest = UINT32_C(2166136261);
        if (unit->type_id == MT_HUMAN_DESTROYER) {
            unit->core.position = fixed3_from_fixed2(FIXED2_LIT(25, 25), 0);
        }
        guard->w2.guard_post = cases[s].posted;
        for (int y = 6; y < 46; ++y) {
            for (int x = 6; x < 46; ++x) {
                guard->core.position = fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0);
                guard->attack.target = NULL;
                unit->target         = NULL;
                W2_AlertDefenders(unit, enemy);
                digest = (digest ^ (guard->attack.target == enemy)) * UINT32_C(16777619);
            }
        }
        printf("CD defence, type %d, computer %d, posted %d, digest %08x\n", unit->type_id, owner, cases[s].posted, digest);
        CHECK(digest == cases[s].hash);
    }
    return 0;
}

static int test_defenders(void) {
    fixture();
    mobj_t *hall    = spawn(MT_GREAT_HALL,       4,  5, 1);
    mobj_t *source  = spawn(MT_ARCHER,          10,  6, 0);
    mobj_t *guard   = spawn(MT_GRUNT,           12,  5, 1);
    mobj_t *reserve = spawn(MT_AXETHROWER,      17,  4, 1);
    mobj_t *peon    = spawn(MT_PEON,             7, 10, 1);
    mobj_t *mage    = spawn(MT_DEATH_KNIGHT,     8, 10, 1);
    mobj_t *sapper  = spawn(MT_GOBLIN_SAPPERS,   9, 10, 1);
    mobj_t *posted  = spawn(MT_GRUNT,           11,  5, 1);
    mobj_t *moving  = spawn(MT_GRUNT,            8,  2, 1);
    mobj_t *hold    = spawn(MT_OGRE,             8,  3, 1);
    guard->w2.guard_post  = 1;
    posted->w2.guard_post = 1;
    hold->w2.stand_ground = true;
    CHECK(P_MoveUnitTo(&level, moving, FIXED2_LIT(14.5, 2.5)));
    P_DamageMobj(hall, source, 5);
    CHECK(hall->target == source && reserve->attack.target == source && posted->attack.target == source);
    CHECK(!guard->attack.target && !peon->attack.target && !mage->attack.target && !sapper->attack.target);
    CHECK(!moving->attack.target && !hold->attack.target);
    reserve->attack.target = NULL;
    P_DamageMobj(hall, source, 5);
    CHECK(!reserve->attack.target);
    P_RemoveMobj(source);
    CHECK(!hall->target && !posted->attack.target);
    source = spawn(MT_FOOTMAN, 10, 6, 0);
    P_DamageMobj(hall, source, 5);
    CHECK(reserve->attack.target == source);
    return 0;
}

/* CD 0x18a50 with a single visible target. Columns select a direct
 * search, an idle player, an idle computer and a player on patrol. */
static int test_acquisition(void) {
    static const struct {
        int      type;
        uint32_t hash[4];
    } cases[] = {
        {MT_FOOTMAN,            {0x8b923ddd, 0x8b923ddd, 0x246513f9, 0xc577fac5}},
        {MT_BALLISTA,           {0x7eb15e68, 0x7eb15e68, 0x9d8dd8fc, 0x6f1e355c}},
        {MT_ARCHER,             {0x53126fbb, 0x53126fbb, 0xbb0efb67, 0x47cf005b}},
        {MT_HUMAN_DESTROYER,    {0x6656fec4, 0x6656fec4, 0x9979828c, 0x5c149db4}},
        {MT_BATTLESHIP,         {0xbfac7704, 0xbfac7704, 0x49e6a804, 0x281f7cd4}},
        {MT_GRYPHON_RIDER,      {0x53126fbb, 0x53126fbb, 0xe8872a43, 0x3ac68897}},
        {MT_HUMAN_GUARD_TOWER,  {0x9e3b53dd, 0x9e3b53dd, 0x9e3b53dd, 0x9e3b53dd}},
        {MT_HUMAN_CANNON_TOWER, {0x6483bb33, 0x6483bb33, 0x6483bb33, 0x6483bb33}}
    };
    static const int targets[] = {MT_GRUNT, MT_HUMAN_DESTROYER, MT_DRAGON, MT_GREAT_HALL};
    /* 0x2fde0 checks distance for order 9 after a target has been chosen.
     * The towers use their own search and firing callback at 0x19a50. */
    static const uint32_t ordered[] = {0xee557dd3, 0xe8872a43, 0x53126fbb, 0x53126fbb, 0x3ac68897, 0x53126fbb};
    fixture();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level) && G_LoadLevelData(g_game_default_root, &level));
    consoleplayer = 0;
    for (size_t s = 0; s < sizeof(cases) / sizeof(*cases); ++s) {
        for (int mode = 0; mode < 4; ++mode) {
            uint32_t hash  = 0;
            uint32_t reach = 0;
            for (int k = 0; k < 4; ++k) {
                int      owner  = mode == 2;
                mobj_t  *unit   = spawn(cases[s].type, 16, 16,  owner);
                mobj_t  *target = spawn(targets[k],     2,  2, !owner);
                uint32_t part   = UINT32_C(2166136261);
                uint32_t range  = UINT32_C(2166136261);
                int      size   = unit->info->footprint.w;
                unit->core.position   = (fixed3_t){FIXED_FROM_INT(16) + size * (FIXED_ONE / 2), FIXED_FROM_INT(16) + size * (FIXED_ONE / 2), 0};
                unit->waypoints.count = mode == 3 ? 2 : 0;
                W2_BeginScan();
                for (int y = 0; y < 32; ++y) {
                    for (int x = 0; x < 32; ++x) {
                        isize2_t foot = target->info->footprint;
                        target->core.position = (fixed3_t){FIXED_FROM_INT(x) + foot.w * (FIXED_ONE / 2), FIXED_FROM_INT(y) + foot.h * (FIXED_ONE / 2), 0};
                        W2_Relink(1, &target->thinker);
                        part = (part ^ (W2_AcquireTarget(unit, mode != 0) == target)) * UINT32_C(16777619);
                        if (!mode && s < sizeof(ordered) / sizeof(*ordered)) {
                            range = (range ^ P_InAttackRange(unit, target)) * UINT32_C(16777619);
                        }
                    }
                }
                W2_EndScan();
                hash  = (hash  ^ part)  * UINT32_C(16777619);
                reach = (reach ^ range) * UINT32_C(16777619);
                P_FreeThinkers();
                P_InitThinkers();
            }
            if (hash != cases[s].hash[mode]) {
                fprintf(stderr, "acquisition type %d mode %d digest %08x expected %08x\n", cases[s].type, mode, hash, cases[s].hash[mode]);
            }
            CHECK(hash == cases[s].hash[mode]);
            if (!mode && s < sizeof(ordered) / sizeof(*ordered)) {
                CHECK(reach == ordered[s]);
            }
        }
    }
    puts("PASS: 131072 CD acquisition checks and 24576 range checks for direct orders");
    return 0;
}

/* the first enemy on an equal score must win even when it occupies a
 * later map cell. Exercise both ends of a mask word and the list fallback. */
static int test_neighbours(void) {
    open_field(128, 128);
    mobj_t *archer = spawn(MT_ARCHER, 64, 64, 0);
    for (int i = 1; i < 63; ++i) {
        spawn(MT_GRUNT, i, 1, 1);
    }
    mobj_t *first  = spawn(MT_GRUNT, 67, 64, 1);
    mobj_t *second = spawn(MT_GRUNT, 61, 64, 1);
    CHECK(W2_AcquireTarget(archer, false) == first);
    W2_BeginScan();
    CHECK(W2_AcquireTarget(archer, false) == first);
    first->core.position.x = FIXED_FROM_INT(90);
    W2_Relink(63, &first->thinker);
    CHECK(W2_AcquireTarget(archer, false) == second);
    w2_scan_t scan;
    W2_Nearby(&scan, fixed3_xy(second->core.position), FIXED_ONE, 65, &thinkercap);
    CHECK(!W2_Next(&scan));
    for (int i = 65; i <= MAXCOMMANDUNITS; ++i) {
        spawn(MT_PEASANT, 1 + i % 120, 2 + i / 120, 0);
    }
    CHECK(W2_AcquireTarget(archer, false) == second);
    W2_EndScan();
    return 0;
}

/* compare all three push passes against the full list, including pushes
 * across a band and across the first two mask words, on both planes */
static int test_crowd(void) {
    enum { COUNT = 130 };
    fixed3_t positions[COUNT];
    fixed3_t momentum[COUNT];
    for (int pass = 0; pass < 2; ++pass) {
        open_field(64, 64);
        mobj_t *units[COUNT];
        for (int i = 0; i < COUNT; ++i) {
            mobj_t *unit = spawn(i % 3 ? MT_FOOTMAN : MT_GRYPHON_RIDER, 7 + i % 13, 7 + i / 13, 0);
            unit->core.position.x += (i % 5) * (FIXED_ONE / 5);
            unit->core.position.y -= (i % 4) * (FIXED_ONE / 4);
            units[i] = unit;
        }
        if (pass) {
            for (int i = COUNT; i <= MAXCOMMANDUNITS; ++i) {
                spawn(MT_FARM, 50, 50, 0);
            }
        }
        P_SeparateUnits(&level);
        for (int i = 0; i < COUNT; ++i) {
            if (pass) {
                CHECK(fixed2_equal(fixed3_xy(positions[i]), fixed3_xy(units[i]->core.position)));
                CHECK(fixed2_equal(fixed3_xy(momentum[i]), fixed3_xy(units[i]->core.momentum)));
            } else {
                positions[i] = units[i]->core.position;
                momentum[i]  = units[i]->core.momentum;
            }
        }
    }
    return 0;
}

static int test_orders_and_losses(void) {
    fixture();
    spawn(MT_PIG_FARM, 20, 20, 1);
    mobj_t *barracks = spawn(MT_ORC_BARRACKS, 10, 4, 1);
    mobj_t *grunt = spawn(MT_GRUNT, 9, 4, 1);
    mobj_t *knight = spawn(MT_KNIGHT, 5, 5, 0);
    level.player_resources[1][0] = 600;
    CHECK(G_PlayerBuildProduct(barracks, G_ModelProductByUIId(NULL, 2)));
    CHECK(barracks->production && barracks->production->queue_count == 1);
    CHECK(attack_order(knight, grunt));
    tick(30);
    CHECK(P_HasMoveOrder(knight) || knight->attack.target == grunt);
    ticcmd_t stop = {.order = TC_STOP, .count = 1, .units = {knight->id}};
    G_RunTiccmd(0, &stop);
    CHECK(!knight->attack.target && !P_HasMoveOrder(knight));
    barracks->hp = 1;
    P_DamageMobj(barracks, knight, 1);
    CHECK(barracks->hp == 0);
    G_ProductionTicker(RTS_TICK_MS);
    CHECK(!barracks->production);
    return 0;
}

/* FNV-1a over the original x86 routines' three 16-bit return values and
 * the byte returned by 0x21260 for each of the 100 named target types */
static int test_cd_damage(void) {
    static const uint32_t reference[3][3] = {
        {0x390d27e1, 0xe2114c78, 0x89b656e4},
        {0xd1374c27, 0x90344597, 0xb70ae079},
        {0x29116c9d, 0xb50bdff2, 0x9f075009}
    };
    fixture();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level) && G_LoadLevelData(g_game_default_root, &level));
    for (int weapon = 0; weapon <= 2; ++weapon) {
        for (int armor = 0; armor <= 2; ++armor) {
            uint32_t hash = UINT32_C(2166136261);
            for (int lust = 0; lust <= 1; ++lust) {
                for (int aim = 0; aim <= 1; ++aim) {
                    W2_SeedCombat(7);
                    memset(level.upgrades, 0, sizeof(level.upgrades));
                    level.w2_research[0] = 0;
                    for (int id = 1; id < W2_UPGRADE_COUNT; ++id) {
                        const w2_upgrade_t *up = W2_Upgrade(id);
                        if ((up->bonus && up->tier <= (up->armor ? armor : weapon)) || (aim && id == W2_UPGRADE_MARKSMANSHIP)) {
                            W2_ApplyUpgrade(0, id);
                        }
                    }
                    mobj_t attacker = {0};
                    mobj_t target   = {0};
                    attacker.w2.buffs[W2_BUFF_BLOODLUST] = lust;
                    for (int i = 1; i <= W2_TYPE_COUNT; ++i) {
                        if (!mobjinfo[i].name) {
                            continue;
                        }
                        attacker.type_id = i;
                        int component[] = {W2_BasicDamage(&attacker), W2_PiercingDamage(&attacker), W2_Armor(&attacker)};
                        for (int k = 0; k < 3; ++k) {
                            hash = (hash ^ (component[k] & 255)) * UINT32_C(16777619);
                            hash = (hash ^ (component[k] >> 8))  * UINT32_C(16777619);
                        }
                        for (int j = 1; j <= W2_TYPE_COUNT; ++j) {
                            if (mobjinfo[j].name) {
                                target.type_id = j;
                                hash = (hash ^ W2_AttackDamage(&attacker, &target, W2_ROLL_HIT)) * UINT32_C(16777619);
                            }
                        }
                    }
                }
            }
            printf("CD damage, weapon %d, armor %d, digest %08x\n", weapon, armor, hash);
            CHECK(hash == reference[weapon][armor]);
        }
    }
    return 0;
}

int        main(void) {
    RTS_RUN(test_tables());
    RTS_RUN(test_attack_cycles());
    RTS_RUN(test_wargus_roll());
    W2_SetLegacy(true);
    RTS_RUN(test_damage_roll());
    W2_SetLegacy(false);
    RTS_RUN(test_duel());
    RTS_RUN(test_melee_and_death());
    RTS_RUN(test_range_and_orders());
    RTS_RUN(test_building_destroyed());
    RTS_RUN(test_neutral_and_cowards());
    RTS_RUN(test_reaction());
    RTS_RUN(test_context_orders());
    RTS_RUN(test_alarm_area());
    RTS_RUN(test_defenders());
    W2_SetLegacy(true);
    RTS_RUN(test_acquisition());
    W2_SetLegacy(false);
    RTS_RUN(test_neighbours());
    RTS_RUN(test_crowd());
    RTS_RUN(test_orders_and_losses());
    W2_SetLegacy(true);
    RTS_RUN(test_cd_damage());
    W2_SetLegacy(false);
    P_FreeLevel(&level);
    puts("PASS: attack rows, CD damage with research, tile range, death and corpse removal, razing, neutrals and cowards");
    return 0;
}
