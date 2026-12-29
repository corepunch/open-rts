#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <stdlib.h>
#define CHECK(c) RTS_CHECK(c,"StarCraft units",#c)
/* Units that carry, launch, attach or merge, and every spell: Carrier
 * interceptors, Reaver scarabs, siege mode, add-ons, Bunkers, Archons,
 * research, and what the computer player does with them. */

static mobj_t *spawn(int type, fixed2_t at, int owner) {
    mobj_t *u = P_SpawnMobj(fixed3_from_fixed2(at, 0), (uint16_t)type);
    if (u) { u->owner = u->team = (uint8_t)owner; u->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY; }
    return u;
}
static mobj_t *first_of(int type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && !mo->remove && mo->hp > 0 && mo->type_id == type) return mo;
    }
    return NULL;
}
static const StaticProductDefinition *product(int ui) { return G_ModelProductByUIId(NULL, ui); }
static void tick(int tics) {
    for (int t = 0; t < tics; t++) { P_Ticker(); G_ProductionTicker(RTS_TICK_MS); }
}
/* Count native regeneration frames after the first wound. A unit's own
 * status damage runs before its regeneration; external Storm runs after. */
static int tick_wounded(mobj_t *unit, int tics, bool own_status) {
    bool wounded = unit->hp < unit->max_hp || unit->sc.wound;
    int frames = 0;
    for (int t = 0; t < tics; ++t) {
        int native = leveltime * 24 / RTS_TICRATE - (leveltime - 1) * 24 / RTS_TICRATE;
        tick(1);
        bool now = unit->hp < unit->max_hp || unit->sc.wound;
        if (wounded || (own_status && now)) frames += native;
        wounded |= now;
    }
    return frames;
}
/* Long enough for a product to finish (production counts whole milliseconds). */
static void finish(int ui) { tick(G_ModelProductTrainingTimeMs(product(ui)) * RTS_TICRATE / 1000 * 21 / 20 + 2); }
static void reset(void) {
    P_FreeThinkers();
    P_InitThinkers();
    memset(level.upgrades, 0, sizeof(level.upgrades));
    memset(level.cell_solid, 0, (size_t)level.width * level.height);
    level.player_resources[0][0] = level.player_resources[0][1] = 5000;
    level.player_resources[1][0] = level.player_resources[1][1] = 5000;
}
static void learn(int owner, int tech) { level.upgrades[SC_UPGRADES + tech][owner].weapon = 1; }
static int count_of(int type, uint32_t parent) {
    int n = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *mo = (const mobj_t *)th;
        if (th->function == P_MobjThinker && !mo->remove && mo->hp > 0 && mo->type_id == type &&
            (!parent || mo->sc.parent == parent)) ++n;
    }
    return n;
}

static int mixed_queue(void) {
    CHECK(spawn(MT_COMMAND_CENTER,FIXED2_LIT(8.5,8.5),0));
    mobj_t *barracks=spawn(MT_BARRACKS,FIXED2_LIT(18.5,8.5),0);
    CHECK(barracks&&spawn(MT_ACADEMY,FIXED2_LIT(28.5,8.5),0));
    const StaticProductDefinition *marine=product(MT_MARINE),*firebat=product(MT_FIREBAT);
    CHECK(marine&&firebat&&G_QueueProduct(barracks,marine));
    CHECK(G_QueueProduct(barracks,firebat));
    CHECK(G_QueueProduct(barracks,marine));
    CHECK(barracks->production->queue_count==3&&
          P_ProductionItem(barracks->production,1).product_type==MT_FIREBAT);
    CHECK(G_QueueProduct(barracks,firebat)&&G_QueueProduct(barracks,marine));
    CHECK(barracks->production->queue_count==5&&!G_QueueProduct(barracks,marine));
    CHECK(sc_cancel_production(barracks,4)&&sc_cancel_production(barracks,3));
    int minerals=level.player_resources[0][0],gas=level.player_resources[0][1];
    CHECK(sc_cancel_production(barracks,1));
    CHECK(barracks->production->queue_count==2&&
          P_ProductionItem(barracks->production,1).product_type==MT_MARINE&&
          level.player_resources[0][0]==minerals+firebat->cost&&
          level.player_resources[0][1]==gas+firebat->extra_costs[0]);
    CHECK(G_QueueProduct(barracks,firebat));
    barracks->production->time_left_ms=1;
    G_ProductionTicker(2);
    CHECK(count_of(MT_MARINE,0)==1&&barracks->production&&
          barracks->production->queue_count==2&&barracks->production->product_type==MT_MARINE);
    barracks->production->time_left_ms=1;
    G_ProductionTicker(2);
    CHECK(count_of(MT_MARINE,0)==2&&barracks->production&&
          barracks->production->queue_count==1&&barracks->production->product_type==MT_FIREBAT);
    barracks->production->time_left_ms=1;
    G_ProductionTicker(2);
    CHECK(count_of(MT_FIREBAT,0)==1&&!barracks->production);
    reset();
    return 0;
}

static int carrier(void) {
    mobj_t *c = spawn(MT_CARRIER, FIXED2_LIT(8.5, 20.5), 0);
    CHECK(c && (c->traits & MF_ATTACK) && c->info->attack.range == FIXED_FROM_INT(8));
    /* Interceptors are built at the Carrier and wait in its hangar. */
    CHECK(sc_hangar_capacity(c) == 4);
    CHECK(G_QueueProduct(c, product(MT_INTERCEPTOR)));
    finish(MT_INTERCEPTOR);
    CHECK(c->sc.hangar == 1 && count_of(MT_INTERCEPTOR, 0) == 0);
    c->sc.hangar = 4;
    CHECK(!G_ModelProducerHasTech(c, product(MT_INTERCEPTOR))); /* full */
    level.upgrades[43][0].weapon = 1; /* Carrier Capacity */
    CHECK(sc_hangar_capacity(c) == 8 && G_ModelProducerHasTech(c, product(MT_INTERCEPTOR)));
    /* In combat the Carrier launches them; they kill the target and come home. */
    mobj_t *target = spawn(MT_MARINE, FIXED2_LIT(14.5, 20.5), 1);
    CHECK(target);
    c->attack.target = target;
    int launched = 0;
    for (int t = 0; t < RTS_TICRATE * 30 && target->hp > 0; t++) {
        tick(1);
        if (count_of(MT_INTERCEPTOR, c->id) > launched) launched = count_of(MT_INTERCEPTOR, c->id);
    }
    CHECK(launched == 4 && target->hp <= 0 && c->sc.hangar == 0);
    tick(RTS_TICRATE * 15);
    CHECK(count_of(MT_INTERCEPTOR, 0) == 0 && c->sc.hangar == 4);
    /* A Carrier's strength for the AI follows its hangar. */
    AiUnitInfo full, empty;
    P_AiUnitInfo(NULL, MT_CARRIER, &full);
    empty = full;
    G_AiInterface()->describe_unit(c, &full);
    c->sc.hangar = 0;
    G_AiInterface()->describe_unit(c, &empty);
    CHECK(full.air_strength > 0 && empty.air_strength == 0);
    AiUnitInfo interceptor;
    P_AiUnitInfo(NULL, MT_INTERCEPTOR, &interceptor);
    CHECK(!(interceptor.roles & AI_ROLE_FIGHTER)); /* counted in the Carrier */
    reset();
    return 0;
}

static int reaver(void) {
    mobj_t *r = spawn(MT_REAVER, FIXED2_LIT(6.5, 6.5), 0);
    mobj_t *a = spawn(MT_ULTRALISK, FIXED2_LIT(12.5, 6.5), 1), *b = spawn(MT_ULTRALISK, FIXED2_LIT(13.9, 6.5), 1);
    mobj_t *far = spawn(MT_ULTRALISK, FIXED2_LIT(12.5, 10.5), 1);
    CHECK(r && a && b && far && sc_hangar_capacity(r) == 5);
    /* No scarab, no shot. */
    r->attack.target = a;
    tick(RTS_TICRATE * 3);
    CHECK(a->hp == a->max_hp && count_of(MT_SCARAB, 0) == 0);
    r->sc.hangar = 2;
    r->attack.target = a;
    bool flew = false;
    for (int t = 0; t < RTS_TICRATE * 5 && a->hp == a->max_hp; t++) { tick(1); flew |= count_of(MT_SCARAB, r->id) > 0; }
    /* Scarab: 100 normal damage less armor; enemy splash on the neighbour. */
    CHECK(flew && r->sc.hangar == 1);
    CHECK(a->max_hp - a->hp == 100 - sc_units[MT_ULTRALISK - 1].armor);
    CHECK(b->hp < b->max_hp && a->max_hp - a->hp > b->max_hp - b->hp && far->hp == far->max_hp);
    tick(2);
    CHECK(count_of(MT_SCARAB, 0) == 0);
    /* Scarab Damage adds 25. */
    level.upgrades[35][0].weapon = 1;
    int hp = a->hp;
    r->attack.target = a;
    for (int t = 0; t < RTS_TICRATE * 4 && a->hp == hp; t++) tick(1);
    CHECK(hp - a->hp == 125 - sc_units[MT_ULTRALISK - 1].armor && r->sc.hangar == 0);
    reset();
    r = spawn(MT_REAVER, FIXED2_LIT(6.5, 6.5), 0);
    a = spawn(MT_ULTRALISK, FIXED2_LIT(12.5, 6.5), 1); CHECK(r && a);
    a->traits &= ~(MF_MOBILE | MF_ATTACK);
    r->sc.hangar = 1; sc_initial_hallucination(r);
    CHECK(sc_launch(r, &r->info->attack, a));
    mobj_t *illusion_scarab = first_of(MT_SCARAB);
    CHECK(illusion_scarab && (illusion_scarab->sc.flags & SC_HALLUCINATION));
    for (int t = 0; t < RTS_TICRATE * 5 && count_of(MT_SCARAB, r->id); t++) tick(1);
    CHECK(!count_of(MT_SCARAB, r->id) && a->hp == a->max_hp);
    reset();
    return 0;
}

static int hero_hangars(void) {
    const int heroes[] = {MT_GANTRITHOR, MT_WARBRINGER};
    const int fighters[] = {MT_INTERCEPTOR, MT_SCARAB};
    const int capacities[] = {8, 10};
    for (int i = 0; i < 2; i++) {
        mobj_t *hero = spawn(heroes[i], FIXED2_LIT(8.5, 8.5), 0);
        CHECK(hero && (hero->traits & MF_ATTACK));
        CHECK(sc_hangar_type(hero->type_id) == fighters[i] && sc_hangar_capacity(hero) == capacities[i]);
        CHECK(G_QueueProduct(hero, product(fighters[i]))); finish(fighters[i]);
        CHECK(hero->sc.hangar == 1);
        hero->sc.hangar = capacities[i];
        CHECK(!G_ModelProducerHasTech(hero, product(fighters[i])));
        mobj_t *enemy = spawn(MT_ULTRALISK, FIXED2_LIT(14.5, 8.5), 1); CHECK(enemy);
        hero->sc.hangar = 1; hero->attack.target = enemy;
        bool launched = false;
        for (int t = 0; t < RTS_TICRATE * 10 && enemy->hp == enemy->max_hp; t++) {
            tick(1); launched |= count_of(fighters[i], hero->id) > 0;
        }
        CHECK(launched && enemy->hp < enemy->max_hp);
        reset();
    }
    return 0;
}

static int siege(void) {
    mobj_t *tank = spawn(MT_SIEGE_TANK, FIXED2_LIT(10.5, 10.5), 0);
    CHECK(tank && (tank->traits & MF_MOBILE) && tank->info->attack.range == FIXED_FROM_INT(7) && tank->info->attack.min_range == 0);
    /* Siege Tech first. */
    ticcmd_t deploy = {.order = TC_DEPLOY, .count = 1, .units = {tank->id}};
    G_RunTiccmd(0, &deploy);
    tick(RTS_TICRATE * 3);
    CHECK(tank->type_id == MT_SIEGE_TANK);
    learn(0, SC_TECH_SIEGE_MODE);
    G_RunTiccmd(0, &deploy);
    CHECK(!(tank->traits & MF_MOBILE) && tank->type_id == MT_SIEGE_TANK);
    tick(RTS_TICRATE * 3);
    const weapondef_t *w = &tank->info->attack;
    CHECK(tank->type_id == MT_SIEGE_MODE && !(tank->traits & MF_MOBILE));
    CHECK(w->range == FIXED_FROM_INT(12) && w->min_range == FIXED_FROM_INT(2) && w->splash == SPLASH_RADIAL);
    /* The dead zone: too near to shell, in reach further out. */
    mobj_t *near = spawn(MT_ZERGLING, FIXED2_LIT(11.5, 10.5), 1), *mid = spawn(MT_ZERGLING, FIXED2_LIT(18.5, 10.5), 1);
    CHECK(near && mid && !P_InAttackRange(tank, near) && P_InAttackRange(tank, mid));
    P_RemoveMobj(near);
    tick(RTS_TICRATE);
    CHECK(mid->hp < mid->max_hp);
    P_RemoveMobj(mid);
    /* And back: tank mode moves again with its own cannon. */
    G_RunTiccmd(0, &deploy);
    tick(RTS_TICRATE * 3);
    CHECK(tank->type_id == MT_SIEGE_TANK && (tank->traits & MF_MOBILE) && tank->info->attack.range == FIXED_FROM_INT(7));
    reset();
    mobj_t *duke = spawn(MT_DUKE_TANK, FIXED2_LIT(10.5, 10.5), 0); CHECK(duke);
    duke->hp = 300; duke->sc.wound = 37; P_MobjSetSelected(duke, true);
    deploy.units[0] = duke->id;
    CHECK(!sc_has_tech(0, SC_TECH_SIEGE_MODE));
    G_RunTiccmd(0, &deploy);
    CHECK(duke->core.state_id == SC_DUKE_SIEGE_STATE && !(duke->traits & MF_MOBILE));
    tick(RTS_TICRATE * 3);
    CHECK(duke->type_id == MT_DUKE_SIEGE && duke->hp == 300 && duke->sc.wound == 37 && P_MobjIsSelected(duke));
    CHECK(duke->info->attack.min_range > 0 && !(duke->traits & MF_MOBILE));
    G_RunTiccmd(0, &deploy);
    CHECK(duke->core.state_id == SC_DUKE_UNSIEGE_STATE);
    tick(RTS_TICRATE * 3);
    CHECK(duke->type_id == MT_DUKE_TANK && duke->hp == 300 && duke->sc.wound == 37 &&
          P_MobjIsSelected(duke) && (duke->traits & MF_MOBILE));
    reset();
    return 0;
}

/* A building put down as a map's would be: its cells solid. */
static mobj_t *building(int type, ivec2_t cell, int owner) {
    mobj_t *mo = spawn(type, P_BuildingPosition((uint16_t)type, cell), owner);
    P_SyncBuildingBlocking();
    return mo;
}

static int addons(void) {
    mobj_t *factory = building(MT_FACTORY, (ivec2_t){4, 4}, 0), *bare = building(MT_FACTORY, (ivec2_t){4, 12}, 0);
    CHECK(factory && bare);
    CHECK(building(MT_SUPPLY_DEPOT, (ivec2_t){30, 30}, 0)); /* room for a tank */
    /* Tanks need the Machine Shop on the Factory that makes them. */
    CHECK(!G_ModelProducerHasTech(factory, product(MT_SIEGE_TANK)));
    CHECK(G_ModelProducerHasTech(factory, product(MT_MACHINE_SHOP)));
    CHECK(!G_QueueProduct(factory, product(MT_CONTROL_TOWER))); /* a Starport's */
    ticcmd_t build = {.order = TC_BUILD, .count = 1, .units = {factory->id}, .product = MT_MACHINE_SHOP};
    G_RunTiccmd(0, &build);
    CHECK(factory->production && factory->production->product_type == MT_MACHINE_SHOP);
    finish(MT_MACHINE_SHOP);
    mobj_t *shop = sc_addon_of(factory);
    CHECK(shop && shop->type_id == MT_MACHINE_SHOP && shop->sc.parent == factory->id && !factory->production);
    /* Attached right of the Factory, level with its lower edge. */
    irect_t f = P_MobjCells(factory), s = P_MobjCells(shop);
    CHECK(s.x == f.x + f.w && s.y + s.h == f.y + f.h && s.w == 2 && s.h == 2);
    CHECK(level.cell_solid[L_Index(&level, s.x, s.y)] & 2);
    CHECK(G_ModelProducerHasTech(factory, product(MT_SIEGE_TANK)));
    CHECK(!G_ModelProducerHasTech(bare, product(MT_SIEGE_TANK)));
    CHECK(!G_ModelProducerHasTech(factory, product(MT_MACHINE_SHOP))); /* one each */
    /* The shop researches Siege Tech. */
    CHECK(!sc_has_tech(0, SC_TECH_SIEGE_MODE) && G_QueueProduct(shop, product(SC_TECH_UI + SC_TECH_SIEGE_MODE)));
    CHECK(!G_ModelProductAvailable(NULL, 0, product(SC_TECH_UI + SC_TECH_SIEGE_MODE))); /* already under way */
    finish(SC_TECH_UI + SC_TECH_SIEGE_MODE);
    CHECK(sc_has_tech(0, SC_TECH_SIEGE_MODE) && !G_ModelProductAvailable(NULL, 0, product(SC_TECH_UI + SC_TECH_SIEGE_MODE)));
    /* A blocked place holds the add-on until it clears. */
    mobj_t *in_way = building(MT_SUPPLY_DEPOT, (ivec2_t){8, 13}, 0);
    CHECK(in_way && !G_ModelProducerHasTech(bare, product(MT_MACHINE_SHOP)));
    /* The retail tree for the other add-ons and what they unlock. */
    const StaticProductDefinition *bc = product(MT_BATTLECRUISER), *ghost = product(MT_GHOST);
    CHECK(bc->prerequisite_count == 2 && bc->prerequisites[0] == MT_CONTROL_TOWER && bc->prerequisites[1] == MT_PHYSICS_LAB);
    CHECK(ghost->prerequisites[1] == MT_COVERT_OPS && product(MT_DROPSHIP)->prerequisites[0] == MT_CONTROL_TOWER);
    CHECK(product(MT_COMSAT_STATION)->makers[0] == MT_COMMAND_CENTER && product(MT_NUCLEAR_SILO)->makers[0] == MT_COMMAND_CENTER);
    CHECK(product(MT_COVERT_OPS)->makers[0] == MT_SCIENCE_FACILITY && product(MT_PHYSICS_LAB)->makers[0] == MT_SCIENCE_FACILITY);
    CHECK(product(SC_TECH_UI + SC_TECH_YAMATO_GUN)->makers[0] == MT_PHYSICS_LAB);
    CHECK(product(SC_TECH_UI + SC_TECH_LOCKDOWN)->makers[0] == MT_COVERT_OPS);
    CHECK(product(SC_TECH_UI + SC_TECH_CLOAKING_FIELD)->makers[0] == MT_CONTROL_TOWER);
    reset();
    return 0;
}

static bool shoot(mobj_t *attacker, mobj_t *target) {
    attacker->attack.target = target;
    attacker->attack.cooldown_left_ms = 0;
    return P_Attack(attacker);
}
static bool inside(const mobj_t *mo, irect_t r) {
    ivec2_t c = fixed2_cell(fixed3_xy(mo->core.position));
    return c.x >= r.x && c.y >= r.y && c.x < r.x + r.w && c.y < r.y + r.h;
}

static int bunker(void) {
    mobj_t *b = building(MT_BUNKER, (ivec2_t){10, 10}, 0);
    mobj_t *m[5];
    for (int i = 0; i < 5; i++) m[i] = spawn(MT_MARINE, FIXED2_LIT(9.5 + i, 15.5), 0);
    mobj_t *scv = spawn(MT_SCV, FIXED2_LIT(9.5, 17.5), 0), *zealot = spawn(MT_ZEALOT, FIXED2_LIT(10.5, 17.5), 0);
    mobj_t *vulture = spawn(MT_VULTURE, FIXED2_LIT(11.5, 17.5), 0), *foe = spawn(MT_MARINE, FIXED2_LIT(12.5, 17.5), 1);
    CHECK(b && m[4] && scv && zealot && vulture && foe && sc_units[MT_BUNKER - 1].space_provided == 4);
    /* One-slot Terrans only, SCVs too (OpenBW unit_can_load_target), and only its owner's. */
    CHECK(sc_can_board(m[0], b) && sc_can_board(scv, b) && !sc_can_board(zealot, b) &&
          !sc_can_board(vulture, b) && !sc_can_board(foe, b));
    foe->sc.flags|=SC_INVINCIBLE; /* Keep the target alive while the Marines board. */
    /* Marines walk in on the board order, or on a right click on the Bunker. */
    ticcmd_t board = {.order = TC_BOARD, .count = 3, .units = {m[0]->id, m[1]->id, m[2]->id}, .target = b->id};
    G_RunTiccmd(0, &board);
    ticcmd_t click = {.order = TC_ORDER, .count = 1, .units = {m[3]->id}, .target = b->id,
                      .position = b->core.position};
    G_RunTiccmd(0, &click);
    tick(RTS_TICRATE * 4);
    for (int i = 0; i < 4; i++)
        CHECK((m[i]->sc.flags & SC_LOADED) && m[i]->sc.parent == b->id && P_MobjIsHidden(m[i]) &&
              !(m[i]->traits & (MF_SELECTABLE | MF_MOBILE)));
    CHECK(sc_cargo_space(b) == 4 && !sc_can_board(m[4], b));
    /* Fire from it with a cell more reach; out of the enemy's reach and splash. */
    mobj_t *ling = spawn(MT_ZERGLING, FIXED2_LIT(16.5, 10.5), 1);
    CHECK(ling && sc_range_bonus(m[0], &m[0]->info->attack) == FIXED_ONE && P_InAttackRange(m[0], ling));
    uint32_t ling_id = ling->id;
    foe->sc.flags&=~SC_INVINCIBLE;
    CHECK(!P_CanTarget(ling, m[0]) && !P_CanTarget(foe, m[0]) && P_CanTarget(foe, b));
    mobj_t *tank = spawn(MT_SIEGE_MODE, FIXED2_LIT(11.5, 21.5), 1);
    CHECK(tank && shoot(tank, b) && b->hp < b->max_hp && m[0]->hp == m[0]->max_hp);
    P_RemoveMobj(tank);
    P_RemoveMobj(foe);
    tick(RTS_TICRATE);
    CHECK(!P_MobjById(ling_id)); /* shot dead from inside */
    /* The AI counts a Bunker as the infantry it holds. */
    AiUnitInfo marine, held;
    P_AiUnitInfo(NULL, MT_MARINE, &marine);
    P_AiUnitInfo(NULL, MT_BUNKER, &held);
    CHECK(held.roles & AI_ROLE_DEFENSE);
    G_AiInterface()->describe_unit(b, &held);
    CHECK(held.ground_strength == 4 * marine.ground_strength && held.air_strength == 4 * marine.air_strength);
    /* When the Bunker falls they step out of it. */
    irect_t cells = P_MobjCells(b);
    P_DamageMobj(b, NULL, b->hp);
    tick(2);
    for (int i = 0; i < 4; i++) {
        CHECK(!(m[i]->sc.flags & SC_LOADED) && m[i]->hp > 0 && (m[i]->traits & MF_SELECTABLE) &&
              (m[i]->traits & MF_MOBILE) && !P_MobjIsHidden(m[i]) && !inside(m[i], cells));
    }
    /* Unload All empties one on order. */
    mobj_t *b2 = building(MT_BUNKER, (ivec2_t){20, 20}, 0);
    mobj_t *a = spawn(MT_GHOST, FIXED2_LIT(21.5, 22.6), 0), *f = spawn(MT_FIREBAT, FIXED2_LIT(20.5, 22.6), 0);
    CHECK(b2 && a && f && sc_board(a, b2) && sc_board(f, b2) && (a->sc.flags & f->sc.flags & SC_LOADED));
    ticcmd_t unload = {.order = TC_UNLOAD, .count = 1, .units = {b2->id}};
    G_RunTiccmd(0, &unload);
    CHECK(!(a->sc.flags & SC_LOADED) && !(f->sc.flags & SC_LOADED) && sc_cargo_space(b2) == 0 &&
          !inside(a, P_MobjCells(b2)) && !inside(f, P_MobjCells(b2)));

    /* A disabled Bunker cannot unload. On a later order, placement starts at
     * its center and moves the passenger out of the colliding container. */
    mobj_t *b3 = building(MT_BUNKER, (ivec2_t){30, 30}, 0);
    mobj_t *c = spawn(MT_MARINE, FIXED2_LIT(30.5, 33.5), 0);
    CHECK(b3 && c && sc_board(c, b3));
    tick(RTS_TICRATE * 4);
    CHECK(c->sc.flags & SC_LOADED);
    b3->sc.timers[SC_TIMER_STASIS] = 2;
    ticcmd_t addressed = {.order = TC_UNLOAD, .count = 1, .units = {b3->id}, .target = c->id};
    G_RunTiccmd(0, &addressed);
    CHECK(c->sc.flags & SC_LOADED);
    sc_unload(b3);
    CHECK(c->sc.flags & SC_LOADED);
    b3->sc.timers[SC_TIMER_STASIS] = 0;
    mobj_t *blocker = spawn(MT_MARINE, fixed3_xy(b3->core.position), 0);
    CHECK(blocker);
    irect_t footprint = P_MobjCells(b3);
    sc_unload(b3);
    CHECK(!(c->sc.flags & SC_LOADED) && !inside(c, footprint) &&
          fixed2_distance_squared64(fixed3_xy(c->core.position), fixed3_xy(b3->core.position)) <= fixed_sq64(SC_PIXELS(128)));

    mobj_t *b4 = building(MT_BUNKER, (ivec2_t){36, 30}, 0);
    mobj_t *d = spawn(MT_MARINE, FIXED2_LIT(36.5, 34.5), 0);
    CHECK(b4 && d && sc_board(d, b4));
    tick(RTS_TICRATE * 4);
    CHECK(d->sc.flags & SC_LOADED);
    uint32_t d_id = d->id;
    b4->sc.timers[SC_TIMER_STASIS] = 2;
    P_DamageMobj(b4, NULL, b4->hp);
    CHECK(!P_MobjById(d_id)); /* disabled Bunker fails unit_unload, then kills cargo */
    reset();
    return 0;
}

static int archon(void) {
    mobj_t *a = spawn(MT_HIGH_TEMPLAR, FIXED2_LIT(5.5, 30.5), 0), *b = spawn(MT_HIGH_TEMPLAR, FIXED2_LIT(8.5, 30.5), 0);
    CHECK(a && b);
    sc_initial_hp(a, 1);
    ticcmd_t merge = {.order = TC_SPELL, .count = 2, .units = {a->id, b->id}, .product = SC_TECH_ARCHON_WARP};
    G_RunTiccmd(0, &merge);
    tick(RTS_TICRATE * 3);
    CHECK(count_of(MT_HIGH_TEMPLAR, 0) == 2 && count_of(MT_ARCHON, 0) == 0); /* still warping */
    tick(sc_units[MT_ARCHON - 1].build_time * RTS_TICRATE / 24);
    CHECK(count_of(MT_HIGH_TEMPLAR, 0) == 0 && count_of(MT_ARCHON, 0) == 1);
    mobj_t *archon = first_of(MT_ARCHON);
    CHECK(archon && archon->hp == archon->max_hp && !archon->sc.wound && sc_shields(archon) == 350 && (archon->traits & MF_ATTACK));
    reset();
    return 0;
}

/* A caster with full energy. */
static mobj_t *caster(int type, fixed2_t at) {
    mobj_t *mo = spawn(type, at, 0);
    sc_start(mo);
    mo->sc.energy = 200 << 8;
    return mo;
}
static ticcmd_t spell(mobj_t *by, int tech, const mobj_t *target, fixed2_t at) {
    return (ticcmd_t){.order = TC_SPELL, .count = 1, .units = {by->id}, .product = tech,
                      .target = target ? target->id : 0, .position = fixed3_from_fixed2(at, 0)};
}
static int frames(int n) { return n * RTS_TICRATE / 24 + 2; }
static fixed2_t at_of(const mobj_t *mo) { return fixed3_xy(mo->core.position); }

static int protoss_spells(void) {
    /* Tassadar knows Storm and Hallucination without player research. */
    mobj_t *tassadar = caster(MT_TASSADAR, FIXED2_LIT(4.5, 4.5));
    mobj_t *hero_target = spawn(MT_ZEALOT, FIXED2_LIT(7.5, 4.5), 0);
    CHECK(tassadar && hero_target && !sc_has_tech(0, SC_TECH_PSIONIC_STORM));
    int hero_techs[8], hero_count = sc_unit_techs(MT_TASSADAR, hero_techs, 8);
    bool has_storm = false, has_hallucination = false;
    for (int i = 0; i < hero_count; i++) {
        has_storm |= hero_techs[i] == SC_TECH_PSIONIC_STORM;
        has_hallucination |= hero_techs[i] == SC_TECH_HALLUCINATION;
    }
    CHECK(has_storm && has_hallucination && sc_unit_has_tech(tassadar, SC_TECH_PSIONIC_STORM));
    CHECK(sc_cast(tassadar, SC_TECH_HALLUCINATION, hero_target, at_of(hero_target)));
    CHECK(count_of(MT_ZEALOT, 0) == 3 && sc_energy(tassadar) == 200 - sc_techs[SC_TECH_HALLUCINATION].energy);
    CHECK(sc_cast(tassadar, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8.5, 4.5)));
    CHECK(sc_energy(tassadar) == 200 - sc_techs[SC_TECH_HALLUCINATION].energy - sc_techs[SC_TECH_PSIONIC_STORM].energy);
    reset();
    /* Psionic Storm: researched first, 75 energy, 128 over its pulse train ignoring
     * armor, storms do not stack, buildings stand. */
    mobj_t *ht = caster(MT_HIGH_TEMPLAR, FIXED2_LIT(4.5, 4.5)), *ht2 = caster(MT_HIGH_TEMPLAR, FIXED2_LIT(4.5, 6.5));
    mobj_t *ultra = spawn(MT_ULTRALISK, FIXED2_LIT(10.5, 4.5), 1), *ling = spawn(MT_ZERGLING, FIXED2_LIT(10.9, 5.0), 1);
    mobj_t *pool = building(MT_SPAWNING_POOL, (ivec2_t){11, 2}, 1);
    CHECK(ht && ht2 && ultra && ling && pool);
    ultra->traits &= ~MF_MOBILE; /* rooted in the storm for the count */
    ling->traits &= ~MF_MOBILE;
    uint32_t ling_id = ling->id;
    CHECK(!sc_cast(ht, SC_TECH_PSIONIC_STORM, NULL, at_of(ultra)));
    learn(0, SC_TECH_PSIONIC_STORM);
    ticcmd_t cmd = spell(ht, SC_TECH_PSIONIC_STORM, NULL, at_of(ultra));
    G_RunTiccmd(0, &cmd);
    CHECK(sc_energy(ht) == 125 && count_of(MT_MAP_REVEALER, 0) == 1);
    CHECK(sc_cast(ht2, SC_TECH_PSIONIC_STORM, NULL, at_of(ultra)));
    int start_frame = leveltime * 24 / RTS_TICRATE;
    int pulse_frames[9], pulse_count = 0, regen_frames = 0;
    bool wounded = false;
    for (int i = 0; i < frames(70); ++i) {
        int native = leveltime * 24 / RTS_TICRATE - (leveltime - 1) * 24 / RTS_TICRATE;
        int hp = ultra->hp;
        tick(1);
        if (wounded) regen_frames += native;
        if (ultra->hp < hp && pulse_count < 9)
            pulse_frames[pulse_count++] = (leveltime - 1) * 24 / RTS_TICRATE - start_frame;
        wounded |= ultra->hp < ultra->max_hp || ultra->sc.wound;
    }
    static const int expected_pulses[] = {7, 14, 21, 28, 35, 42, 49, 56};
    CHECK(pulse_count == (int)(sizeof(expected_pulses) / sizeof(*expected_pulses)) &&
          !memcmp(pulse_frames, expected_pulses, sizeof(expected_pulses)) &&
          (ultra->max_hp - ultra->hp) * 256 + ultra->sc.wound == 128 * 256 - regen_frames * 4 &&
          !P_MobjById(ling_id) && pool->hp == pool->max_hp);
    CHECK(count_of(MT_MAP_REVEALER, 0) == 0);
    /* A cast from afar walks into range first. */
    ultra->hp = ultra->max_hp;
    ht->sc.energy = 200 << 8;
    ht->core.position = fixed3_from_fixed2(FIXED2_LIT(4.5, 30.5), 0);
    CHECK(sc_cast(ht, SC_TECH_PSIONIC_STORM, NULL, at_of(ultra)) && sc_energy(ht) == 200 && P_HasMoveOrder(ht));
    tick(RTS_TICRATE * 12);
    CHECK(sc_energy(ht) < 200 && ultra->hp < ultra->max_hp && ht->sc.order.kind == SC_ORDER_NONE);
    reset();

    /* Hallucination: two copies that deal nothing and take double damage. */
    learn(0, SC_TECH_HALLUCINATION);
    ht = caster(MT_HIGH_TEMPLAR, FIXED2_LIT(4.5, 4.5));
    mobj_t *zealot = spawn(MT_ZEALOT, FIXED2_LIT(7.5, 4.5), 0), *marine = spawn(MT_MARINE, FIXED2_LIT(8.5, 5.8), 1);
    mobj_t *interceptor_target = spawn(MT_INTERCEPTOR, FIXED2_LIT(6.5, 4.5), 0);
    CHECK(interceptor_target); interceptor_target->traits &= ~(MF_NOBLOCKMAP | MF_MISSILE);
    int before_cast = ht->sc.energy;
    CHECK(!sc_cast(ht, SC_TECH_HALLUCINATION, interceptor_target, at_of(interceptor_target)) && ht->sc.energy == before_cast);
    P_RemoveMobj(interceptor_target);
    CHECK(zealot); sc_initial_hp(zealot, 33);
    CHECK(sc_cast(ht, SC_TECH_HALLUCINATION, zealot, at_of(zealot)) && count_of(MT_ZEALOT, 0) == 3);
    int supply, cap;
    sc_supply_counts(0, &supply, &cap);
    CHECK(supply == sc_units[MT_ZEALOT - 1].supply_required + sc_units[MT_HIGH_TEMPLAR - 1].supply_required);
    mobj_t *copy = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (mo->type_id == MT_ZEALOT && (mo->sc.flags & SC_HALLUCINATION)) copy = mo;
    }
    CHECK(copy && copy->owner == 0 && copy->hp == copy->max_hp && !copy->sc.wound &&
          shoot(copy, marine) && marine->hp == marine->max_hp);
    CHECK(shoot(marine, copy) && shoot(marine, zealot) && sc_shields(copy) == 80 - 12 && sc_shields(zealot) == 80 - 6);
    tick(frames(1350));
    CHECK(count_of(MT_ZEALOT, 0) == 1);
    reset();

    /* Reaver copies receive the source's stored and deployed Scarabs. */
    learn(0, SC_TECH_HALLUCINATION);
    ht = caster(MT_HIGH_TEMPLAR, FIXED2_LIT(4.5, 4.5));
    mobj_t *source_reaver = spawn(MT_REAVER, FIXED2_LIT(7.5, 4.5), 0);
    mobj_t *deployed = spawn(MT_SCARAB, FIXED2_LIT(8.5, 4.5), 0);
    CHECK(ht && source_reaver && deployed);
    source_reaver->sc.hangar = 2; deployed->sc.parent = source_reaver->id;
    CHECK(sc_cast(ht, SC_TECH_HALLUCINATION, source_reaver, at_of(source_reaver)));
    int copies = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function == P_MobjThinker && mo->type_id == MT_REAVER && (mo->sc.flags & SC_HALLUCINATION)) {
            CHECK(mo->sc.hangar == 3); copies++;
        }
    }
    CHECK(copies == 2);
    reset();
    return 0;
}

static int rejected_cast_keeps_orders(void) {
    reset();learn(0,SC_TECH_PSIONIC_STORM);
    mobj_t *caster_unit=caster(MT_HIGH_TEMPLAR,FIXED2_LIT(4.5,4.5));CHECK(caster_unit);
    ticcmd_t move={.order=TC_MOVE,.count=1,.units={caster_unit->id},.position=fixed3_from_fixed2(FIXED2_LIT(8.5,4.5),0)};
    G_RunTiccmd(0,&move);CHECK(P_HasMoveOrder(caster_unit));
    move.queued=true;move.position=fixed3_from_fixed2(FIXED2_LIT(12.5,4.5),0);
    G_RunTiccmd(0,&move);CHECK(caster_unit->sc.queue.count==1);
    fixed2_t old_goal=caster_unit->movement.goal;
    int old_path_count=caster_unit->movement.path.count;
    caster_unit->core.momentum=fixed3_from_fixed2(FIXED2_LIT(0.1,0.2),0);
    fixed3_t old_momentum=caster_unit->core.momentum;
    memset(level.blocked,1,(size_t)level.width*level.height);P_NavFree(&level);P_NavBeginTick();
    fixed2_t remote=FIXED2_LIT(30.5,30.5);
    CHECK(!sc_cast(caster_unit,SC_TECH_PSIONIC_STORM,NULL,remote));
    CHECK(caster_unit->sc.queue.count==1&&fixed2_equal(caster_unit->movement.goal,old_goal)&&
          caster_unit->movement.path.count==old_path_count&&!memcmp(&caster_unit->core.momentum,&old_momentum,sizeof(old_momentum)));
    ticcmd_t cmd=spell(caster_unit,SC_TECH_PSIONIC_STORM,NULL,remote);G_RunTiccmd(0,&cmd);
    CHECK(caster_unit->sc.queue.count==1&&fixed2_equal(caster_unit->movement.goal,old_goal)&&
          caster_unit->movement.path.count==old_path_count&&!memcmp(&caster_unit->core.momentum,&old_momentum,sizeof(old_momentum)));
    memset(level.blocked,0,(size_t)level.width*level.height);P_NavFree(&level);reset();return 0;
}

static int terran_spells(void) {
    const int hero_battlecruisers[] = {MT_HYPERION, MT_NORAD_II};
    for (int i = 0; i < 2; i++) {
        mobj_t *hero = caster(hero_battlecruisers[i], FIXED2_LIT(4.5, 4.5));
        mobj_t *target = spawn(MT_ULTRALISK, FIXED2_LIT(10.5, 4.5), 1);
        CHECK(hero && target && !sc_has_tech(0, SC_TECH_YAMATO_GUN));
        int abilities[8], n = sc_unit_techs(hero->type_id, abilities, 8); bool found = false;
        for (int j = 0; j < n; j++) found |= abilities[j] == SC_TECH_YAMATO_GUN;
        CHECK(found && sc_cast(hero, SC_TECH_YAMATO_GUN, target, at_of(target)));
        CHECK(target->max_hp - target->hp == 250 - sc_units[MT_ULTRALISK - 1].armor);
        reset();
    }
    /* Magellan uses Science Vessel abilities without player research. */
    const int magellan_techs[] = {SC_TECH_DEFENSIVE_MATRIX, SC_TECH_EMP, SC_TECH_IRRADIATE};
    for (int i = 0; i < 3; i++) {
        mobj_t *magellan = caster(MT_MAGELLAN, FIXED2_LIT(4.5, 4.5));
        mobj_t *victim = spawn(i == 1 ? MT_ZEALOT : MT_MARINE, FIXED2_LIT(8.5, 4.5), i ? 1 : 0);
        CHECK(magellan && victim && (i == 0 || !sc_has_tech(0, magellan_techs[i])));
        int abilities[8], n = sc_unit_techs(MT_MAGELLAN, abilities, 8); bool found = false;
        for (int j = 0; j < n; j++) found |= abilities[j] == magellan_techs[i];
        CHECK(found && sc_cast(magellan, magellan_techs[i], i == 1 ? NULL : victim, at_of(victim)));
        if (i == 0) CHECK(victim->sc.matrix > 0);
        else if (i == 1) CHECK(sc_shields(victim) == 0);
        else CHECK(victim->sc.timers[SC_TIMER_IRRADIATE] > 0);
        reset();
    }
    /* Sarah Kerrigan is a hero Ghost with Lockdown and cloak without research. */
    mobj_t *sarah = caster(MT_SARAH_KERRIGAN, FIXED2_LIT(4.5, 4.5));
    mobj_t *hero_machine = spawn(MT_GOLIATH, FIXED2_LIT(8.5, 4.5), 1);
    CHECK(sarah && hero_machine && !sc_has_tech(0, SC_TECH_LOCKDOWN));
    int sarah_techs[8], sarah_count = sc_unit_techs(MT_SARAH_KERRIGAN, sarah_techs, 8);
    bool lockdown = false, personnel = false, nuke = false;
    for (int i = 0; i < sarah_count; i++) {
        lockdown |= sarah_techs[i] == SC_TECH_LOCKDOWN;
        personnel |= sarah_techs[i] == SC_TECH_PERSONNEL_CLOAKING;
        nuke |= sarah_techs[i] == SC_TECH_NUCLEAR_STRIKE;
    }
    CHECK(lockdown && personnel && !nuke);
    CHECK(sc_cast(sarah, SC_TECH_LOCKDOWN, hero_machine, at_of(hero_machine)));
    CHECK(hero_machine->sc.timers[SC_TIMER_LOCKDOWN] > 0);
    CHECK(sc_cast(sarah, SC_TECH_PERSONNEL_CLOAKING, NULL, at_of(sarah)) && (sarah->traits & MF_CLOAKED));
    reset();
    /* Defensive Matrix (no research): absorbs 250, then hits land. */
    mobj_t *vessel = caster(MT_SCIENCE_VESSEL, FIXED2_LIT(4.5, 4.5)), *marine = spawn(MT_MARINE, FIXED2_LIT(6.5, 4.5), 0);
    mobj_t *hydra = spawn(MT_HYDRALISK, FIXED2_LIT(9.5, 4.5), 1);
    CHECK(sc_cast(vessel, SC_TECH_DEFENSIVE_MATRIX, marine, at_of(marine)) && sc_energy(vessel) == 100);
    for (int i = 0; i < 25; i++) CHECK(shoot(hydra, marine));
    CHECK(marine->hp == marine->max_hp && marine->sc.matrix == 0);
    CHECK(shoot(hydra, marine) && marine->hp < marine->max_hp);
    CHECK(sc_cast(vessel, SC_TECH_DEFENSIVE_MATRIX, marine, at_of(marine)));
    tick(frames(168 * 8));
    CHECK(marine->sc.matrix == 0 && !marine->sc.timers[SC_TIMER_MATRIX]);
    reset();

    /* EMP Shockwave: shields and energy in the area are gone, the Vessel's kept. */
    learn(0, SC_TECH_EMP);
    vessel = caster(MT_SCIENCE_VESSEL, FIXED2_LIT(4.5, 4.5));
    mobj_t *z1 = spawn(MT_ZEALOT, FIXED2_LIT(10.5, 4.5), 1), *z2 = spawn(MT_ZEALOT, FIXED2_LIT(11.3, 4.5), 1);
    mobj_t *templar = spawn(MT_HIGH_TEMPLAR, FIXED2_LIT(10.5, 5.3), 1), *far = spawn(MT_ZEALOT, FIXED2_LIT(10.5, 9.5), 1);
    CHECK(sc_cast(vessel, SC_TECH_EMP, NULL, at_of(z1)));
    CHECK(sc_shields(z1) == 0 && sc_shields(z2) == 0 && sc_shields(templar) == 0 && sc_energy(templar) == 0);
    CHECK(sc_shields(far) == 80 && sc_energy(vessel) == 100 && z1->hp == z1->max_hp);
    reset();

    /* Irradiate: 250 over time to organic units around the host. */
    learn(0, SC_TECH_IRRADIATE);
    vessel = caster(MT_SCIENCE_VESSEL, FIXED2_LIT(4.5, 4.5));
    mobj_t *ultra = spawn(MT_ULTRALISK, FIXED2_LIT(10.5, 4.5), 1), *ling = spawn(MT_ZERGLING, FIXED2_LIT(11.1, 4.5), 1);
    mobj_t *goliath = spawn(MT_GOLIATH, FIXED2_LIT(10.5, 5.1), 1);
    uint32_t ling_id = ling->id;
    CHECK(!sc_cast(vessel, SC_TECH_IRRADIATE, NULL, at_of(ultra))); /* needs a unit */
    CHECK(sc_cast(vessel, SC_TECH_IRRADIATE, ultra, at_of(ultra)) && sc_energy(vessel) == 125);
    int regen_frames = tick_wounded(ultra, frames(37 * 8 + 16), true);
    CHECK((ultra->max_hp - ultra->hp) * 256 + ultra->sc.wound == 250 * 256 - regen_frames * 4 &&
          !P_MobjById(ling_id) && goliath->hp == goliath->max_hp);
    reset();

    /* Lockdown: a machine stands and holds fire; flesh is no target. */
    learn(0, SC_TECH_LOCKDOWN);
    mobj_t *ghost = caster(MT_GHOST, FIXED2_LIT(4.5, 4.5));
    goliath = spawn(MT_GOLIATH, FIXED2_LIT(10.5, 4.5), 1);
    marine = spawn(MT_MARINE, FIXED2_LIT(10.5, 6.5), 1);
    mobj_t *bait = spawn(MT_MARINE, FIXED2_LIT(12.5, 4.5), 0);
    CHECK(!sc_cast(ghost, SC_TECH_LOCKDOWN, marine, at_of(marine)));
    CHECK(sc_cast(ghost, SC_TECH_LOCKDOWN, goliath, at_of(goliath)));
    P_RemoveMobj(marine);
    ghost->traits &= ~MF_ATTACK;
    fixed2_t was = at_of(goliath);
    P_MoveUnitTo(&level, goliath, FIXED2_LIT(20.5, 4.5));
    tick(RTS_TICRATE * 3);
    CHECK(fixed2_near(at_of(goliath), was, FIXED_LIT(0.01)) && bait->hp == bait->max_hp);
    goliath->sc.timers[SC_TIMER_LOCKDOWN] = 1;
    tick(RTS_TICRATE * 2);
    CHECK(bait->hp < bait->max_hp);
    reset();

    /* Yamato Gun and Scanner Sweep. */
    learn(0, SC_TECH_YAMATO_GUN);
    mobj_t *bc = caster(MT_BATTLECRUISER, FIXED2_LIT(4.5, 4.5));
    ultra = spawn(MT_ULTRALISK, FIXED2_LIT(12.5, 4.5), 1);
    CHECK(sc_cast(bc, SC_TECH_YAMATO_GUN, ultra, at_of(ultra)) && sc_energy(bc) == 50);
    CHECK(ultra->max_hp - ultra->hp == 250 - sc_units[MT_ULTRALISK - 1].armor);
    reset();
    CHECK(P_InitSight());
    mobj_t *comsat = caster(MT_COMSAT_STATION, FIXED2_LIT(4.5, 4.5));
    marine = spawn(MT_MARINE, FIXED2_LIT(30.5, 30.5), 0);
    mobj_t *dt = spawn(75 + 1, FIXED2_LIT(32.5, 30.5), 1); /* Dark Templar */
    P_UpdateSight();
    CHECK(!P_VisibleTo(marine, dt));
    CHECK(sc_cast(comsat, SC_TECH_SCANNER_SWEEP, NULL, at_of(dt)) && sc_energy(comsat) == 125);
    P_UpdateSight();
    CHECK(P_VisibleTo(marine, dt));
    tick(frames(262));
    P_UpdateSight();
    CHECK(!P_VisibleTo(marine, dt) && count_of(MT_MAP_REVEALER, 0) == 0);
    reset();

    /* A Nuclear Silo keeps one nuke; a Ghost paints the spot for 14 s. */
    mobj_t *silo = building(MT_NUCLEAR_SILO, (ivec2_t){2, 40}, 0);
    CHECK(building(MT_SUPPLY_DEPOT, (ivec2_t){8, 40}, 0)); /* a nuke takes 8 supply */
    CHECK(G_ModelProducerHasTech(silo, product(MT_NUCLEAR_MISSILE)));
    silo->sc.hangar = 1;
    CHECK(!G_ModelProducerHasTech(silo, product(MT_NUCLEAR_MISSILE)) && sc_armed_silo(0) == silo);
    ghost = caster(MT_GHOST, FIXED2_LIT(4.5, 20.5));
    mobj_t *hit = spawn(MT_ULTRALISK, FIXED2_LIT(10.5, 20.5), 1), *edge = spawn(MT_ULTRALISK, FIXED2_LIT(16.0, 20.5), 1);
    mobj_t *safe = spawn(MT_ULTRALISK, FIXED2_LIT(10.5, 30.5), 1);
    uint32_t hit_id = hit->id;
    CHECK(sc_cast(ghost, SC_TECH_NUCLEAR_STRIKE, NULL, at_of(hit)) && silo->sc.hangar == 0);
    tick(frames(13 * 24));
    CHECK(hit->hp == hit->max_hp && ghost->sc.order.kind == SC_ORDER_NUKE);
    tick(frames(2 * 24));
    CHECK(!P_MobjById(hit_id) && edge->hp < edge->max_hp && edge->hp > 0 && safe->hp == safe->max_hp);
    CHECK(!sc_cast(ghost, SC_TECH_NUCLEAR_STRIKE, NULL, at_of(edge))); /* no nuke left */
    free(level.sight.cells);
    level.sight.cells = NULL;
    reset();
    return 0;
}

static int zerg_spells(void) {
    /* Infested Kerrigan can use the three abilities listed by OpenBW. */
    const int kerrigan_techs[] = {SC_TECH_CONSUME, SC_TECH_ENSNARE, SC_TECH_PSIONIC_STORM};
    for (int i = 0; i < 3; i++) {
        mobj_t *kerrigan = caster(MT_INFESTED_KERRIGAN, FIXED2_LIT(4.5, 4.5));
        mobj_t *victim = spawn(i ? MT_MARINE : MT_ZERGLING, FIXED2_LIT(5.5, 4.5), i ? 1 : 0);
        CHECK(kerrigan && victim && !sc_has_tech(0, kerrigan_techs[i]));
        int abilities[8], n = sc_unit_techs(MT_INFESTED_KERRIGAN, abilities, 8); bool found = false;
        for (int j = 0; j < n; j++) found |= abilities[j] == kerrigan_techs[i];
        CHECK(found && sc_cast(kerrigan, kerrigan_techs[i], i ? NULL : victim, at_of(victim)));
        if (i == 0) CHECK(victim->hp <= 0 && sc_energy(kerrigan) == 250);
        else if (i == 1) CHECK(victim->sc.timers[SC_TIMER_ENSNARE] > 0);
        else CHECK(count_of(MT_MAP_REVEALER, 0) == 1);
        reset();
    }
    /* Hero Queen and Defiler variants use their native spells without research. */
    mobj_t *matriarch = caster(MT_MATRIARCH, FIXED2_LIT(4.5, 4.5));
    mobj_t *hero_victim = spawn(MT_ULTRALISK, FIXED2_LIT(8.5, 4.5), 1);
    CHECK(matriarch && hero_victim && !sc_has_tech(0, SC_TECH_SPAWN_BROODLING));
    int hero_techs[8], hero_count = sc_unit_techs(MT_MATRIARCH, hero_techs, 8);
    bool broodling = false, parasite = false, ensnare = false, infestation = false;
    for (int i = 0; i < hero_count; i++) {
        broodling |= hero_techs[i] == SC_TECH_SPAWN_BROODLING;
        parasite |= hero_techs[i] == SC_TECH_PARASITE;
        ensnare |= hero_techs[i] == SC_TECH_ENSNARE;
        infestation |= hero_techs[i] == SC_TECH_INFESTATION;
    }
    CHECK(broodling && parasite && ensnare && infestation);
    CHECK(sc_cast(matriarch, SC_TECH_SPAWN_BROODLING, hero_victim, at_of(hero_victim)));
    CHECK(hero_victim->hp <= 0 && count_of(MT_BROODLING, 0) == 2);
    reset();
    mobj_t *unclean = caster(MT_UNCLEAN_ONE, FIXED2_LIT(4.5, 4.5));
    hero_victim = spawn(MT_ULTRALISK, FIXED2_LIT(8.5, 4.5), 1);
    CHECK(unclean && hero_victim && !sc_has_tech(0, SC_TECH_PLAGUE));
    hero_count = sc_unit_techs(MT_UNCLEAN_ONE, hero_techs, 8);
    bool plague = false, swarm = false, consume = false;
    for (int i = 0; i < hero_count; i++) {
        plague |= hero_techs[i] == SC_TECH_PLAGUE;
        swarm |= hero_techs[i] == SC_TECH_DARK_SWARM;
        consume |= hero_techs[i] == SC_TECH_CONSUME;
    }
    CHECK(plague && swarm && consume && sc_cast(unclean, SC_TECH_PLAGUE, NULL, at_of(hero_victim)));
    CHECK(hero_victim->sc.timers[SC_TIMER_PLAGUE] > 0);
    reset();
    /* Parasite (no research): the host's sight is the caster's too. */
    CHECK(P_InitSight());
    mobj_t *queen = caster(MT_QUEEN, FIXED2_LIT(10.5, 30.5));
    mobj_t *host = spawn(MT_MARINE, FIXED2_LIT(18.5, 30.5), 1), *behind = spawn(MT_MARINE, FIXED2_LIT(24.5, 30.5), 1);
    P_UpdateSight();
    CHECK(!P_VisibleTo(queen, behind));
    CHECK(sc_cast(queen, SC_TECH_PARASITE, host, at_of(host)) && sc_energy(queen) == 150);
    P_UpdateSight();
    CHECK(P_VisibleTo(queen, behind) && (host->sc.parasite & (UINT32_C(0x40000000) >> queen->team)));
    free(level.sight.cells);
    level.sight.cells = NULL;
    reset();

    /* Spawn Broodling kills a ground, non-robotic unit and hatches two. */
    learn(0, SC_TECH_SPAWN_BROODLING);
    queen = caster(MT_QUEEN, FIXED2_LIT(4.5, 4.5));
    mobj_t *zealot = spawn(MT_ZEALOT, FIXED2_LIT(9.5, 4.5), 1), *reaver = spawn(MT_REAVER, FIXED2_LIT(9.5, 6.5), 1);
    mobj_t *muta = spawn(MT_MUTALISK, FIXED2_LIT(9.5, 8.5), 1);
    uint32_t zealot_id = zealot->id;
    CHECK(!sc_cast(queen, SC_TECH_SPAWN_BROODLING, reaver, at_of(reaver)) &&
          !sc_cast(queen, SC_TECH_SPAWN_BROODLING, muta, at_of(muta)));
    CHECK(sc_cast(queen, SC_TECH_SPAWN_BROODLING, zealot, at_of(zealot)) && sc_energy(queen) == 50);
    tick(2);
    CHECK(!P_MobjById(zealot_id) && count_of(MT_BROODLING, 0) == 2);
    tick(frames(1800));
    CHECK(count_of(MT_BROODLING, 0) == 0);
    reset();

    /* Ensnare slows a clump for a while. */
    learn(0, SC_TECH_ENSNARE);
    queen = caster(MT_QUEEN, FIXED2_LIT(4.5, 4.5));
    mobj_t *m1 = spawn(MT_MARINE, FIXED2_LIT(10.5, 4.5), 1), *m2 = spawn(MT_MARINE, FIXED2_LIT(11.5, 4.5), 1);
    CHECK(sc_cast(queen, SC_TECH_ENSNARE, NULL, at_of(m1)));
    tick(1); /* speed follows the timers each tic */
    CHECK(m1->speed == m1->info->speed / 2 && m2->speed == m2->info->speed / 2 && queen->speed == queen->info->speed);
    tick(frames(75 * 8));
    CHECK(m1->speed == m1->info->speed);
    reset();

    /* Dark Swarm: ranged attacks miss the units under it, blows land. */
    mobj_t *defiler = caster(MT_DEFILER, FIXED2_LIT(4.5, 4.5));
    mobj_t *ling = spawn(MT_ZERGLING, FIXED2_LIT(10.5, 4.5), 0), *marine = spawn(MT_MARINE, FIXED2_LIT(13.5, 4.5), 1);
    zealot = spawn(MT_ZEALOT, FIXED2_LIT(11.4, 4.5), 1);
    CHECK(sc_cast(defiler, SC_TECH_DARK_SWARM, NULL, at_of(ling)) && count_of(MT_DARK_SWARM, 0) == 1);
    fixed2_t swarm_at = at_of(ling);
    mobj_t *edge_x = spawn(MT_ULTRALISK, fixed2_add(swarm_at, (fixed2_t){SC_PIXELS(98), 0}), 0);
    mobj_t *outside_x99 = spawn(MT_ULTRALISK, fixed2_add(swarm_at, (fixed2_t){SC_PIXELS(99), 0}), 0);
    mobj_t *outside_x100 = spawn(MT_ULTRALISK, fixed2_add(swarm_at, (fixed2_t){SC_PIXELS(100), 0}), 0);
    mobj_t *edge_y = spawn(MT_ULTRALISK, fixed2_add(swarm_at, (fixed2_t){0, SC_PIXELS(95)}), 0);
    mobj_t *outside_y96 = spawn(MT_ULTRALISK, fixed2_add(swarm_at, (fixed2_t){0, SC_PIXELS(96)}), 0);
    CHECK(edge_x && outside_x99 && outside_x100 && edge_y && outside_y96);
    CHECK(sc_dark_swarm_protects(edge_x) && !sc_dark_swarm_protects(outside_x99) &&
          !sc_dark_swarm_protects(outside_x100));
    CHECK(sc_dark_swarm_protects(edge_y) && !sc_dark_swarm_protects(outside_y96));
    mobj_t *max_width = spawn(MT_FLOOR_HATCH, FIXED2_LIT(20.5, 20.5), 0);
    CHECK(max_width && !(sc_units[MT_FLOOR_HATCH - 1].flags & SC_UNIT_BUILDING));
    fixed2_t max_width_at = at_of(max_width);
    mobj_t *cloud = spawn(MT_DARK_SWARM, fixed2_add(max_width_at, (fixed2_t){SC_PIXELS(206), 0}), 0);
    CHECK(cloud);
    cloud->sc.order.tech = SC_TECH_DARK_SWARM;
    cloud->sc.timers[SC_TIMER_LIFE] = 100;
    CHECK(sc_dark_swarm_protects(max_width)); /* 256px inner query expands neither x edge. */
    P_RemoveMobj(cloud);
    cloud = spawn(MT_DARK_SWARM, fixed2_add(max_width_at, (fixed2_t){SC_PIXELS(207), 0}), 0);
    CHECK(cloud);
    cloud->sc.order.tech = SC_TECH_DARK_SWARM;
    cloud->sc.timers[SC_TIMER_LIFE] = 100;
    CHECK(!sc_dark_swarm_protects(max_width));
    CHECK(shoot(marine, ling) && ling->hp == ling->max_hp);
    CHECK(shoot(zealot, ling) && ling->hp < ling->max_hp);
    tick(frames(900));
    CHECK(count_of(MT_DARK_SWARM, 0) == 0);
    reset();

    /* Plague: 300 over time that never kills. */
    learn(0, SC_TECH_PLAGUE);
    defiler = caster(MT_DEFILER, FIXED2_LIT(4.5, 4.5));
    marine = spawn(MT_MARINE, FIXED2_LIT(10.5, 4.5), 1);
    mobj_t *ultra = spawn(MT_ULTRALISK, FIXED2_LIT(11.3, 4.5), 1);
    CHECK(sc_cast(defiler, SC_TECH_PLAGUE, NULL, at_of(marine)) && sc_energy(defiler) == 50);
    int regen_frames = tick_wounded(ultra, frames(75 * 8 + 16), true);
    CHECK(marine->hp == 1 && (ultra->max_hp - ultra->hp) * 256 + ultra->sc.wound == 300 * 256 - regen_frames * 4 &&
          defiler->hp == defiler->max_hp);
    reset();

    /* Consume: an own zerg unit for 50 energy. */
    learn(0, SC_TECH_CONSUME);
    defiler = caster(MT_DEFILER, FIXED2_LIT(4.5, 4.5));
    defiler->sc.energy = 20 << 8;
    ling = spawn(MT_ZERGLING, FIXED2_LIT(5.3, 4.5), 0);
    mobj_t *foe = spawn(MT_ZERGLING, FIXED2_LIT(5.3, 5.3), 1), *pool = building(MT_SPAWNING_POOL, (ivec2_t){8, 8}, 0);
    uint32_t ling_id = ling->id;
    CHECK(!sc_cast(defiler, SC_TECH_CONSUME, foe, at_of(foe)) && !sc_cast(defiler, SC_TECH_CONSUME, pool, at_of(pool)));
    CHECK(sc_cast(defiler, SC_TECH_CONSUME, ling, at_of(ling)));
    tick(2);
    CHECK(!P_MobjById(ling_id) && sc_energy(defiler) == 70);
    reset();
    return 0;
}

static void think(int owner) {
    mobjlist_t all = P_ListMobjs();
    sc_ai_tactics(&level, owner, all.items, all.count);
    P_FreeMobjList(&all);
}

static int addon_clearance_preserves_builder(void) {
    reset();
    mobj_t *cc=building(MT_COMMAND_CENTER,(ivec2_t){10,10},0);
    uint16_t addon=0;irect_t pad={0};
    CHECK(cc&&sc_addon_place(MT_COMMAND_CENTER,(ivec2_t){P_MobjCells(cc).x,P_MobjCells(cc).y},&addon,&pad));
    mobj_t *site=building(MT_SUPPLY_DEPOT,(ivec2_t){pad.x+pad.w,pad.y},0);
    CHECK(site);
    production_t *prod=P_EnsureMobjProduction(site);
    CHECK(prod);
    *prod=(production_t){.actor_id=MT_SUPPLY_DEPOT,.product_class=RTS_PRODUCT_BUILDING,
        .product_type=MT_SUPPLY_DEPOT,.queue_count=1,.placed=true,.cell={pad.x+pad.w,pad.y}};
    mobj_t *worker=spawn(MT_SCV,fixed2_cell_center((ivec2_t){pad.x,pad.y}),0);
    mobj_t *idle=spawn(MT_SCV,fixed2_cell_center((ivec2_t){pad.x+1,pad.y+1}),0);
    CHECK(worker&&idle);
    worker->target=site;site->target=worker;
    worker->sc.work=(sc_work_t){.site=site->id,.phase=SC_WORK_FIND_POINT};
    worker->sc.queue=(sc_order_queue_t){.active=TC_CONSTRUCT,.target=site->id};
    think(0);
    CHECK(worker->target==site&&site->target==worker&&worker->sc.work.site==site->id&&
          !P_HasMoveOrder(worker));
    CHECK(P_HasMoveOrder(idle)&&fixed2_equal(idle->movement.goal,
        fixed2_cell_center((ivec2_t){pad.x+1,pad.y+pad.h+1})));
    worker->target=NULL;site->target=NULL;
    worker->sc.work=(sc_work_t){.site=site->id,.phase=SC_WORK_EXIT,.flags=SC_WORK_EXITING};
    think(0);
    CHECK(!P_HasMoveOrder(worker));
    worker->sc.work=(sc_work_t){0};P_ClearMove(worker);
    think(0);
    CHECK(P_HasMoveOrder(worker));
    reset();
    return 0;
}

static int wave_plan(const level_t *map, int owner) { (void)map; return owner == 1 ? AI_LEVEL_NORMAL : AI_LEVEL_NONE; }
static bool small_plan(const level_t *map, int owner, int level_, AiPlan *out) {
    (void)map; (void)owner; (void)level_;
    *out = (AiPlan){.wave_interval_ms = 100, .wave_min_size = 1, .wave_max_size = 8};
    return true;
}

static int computer(void) {
    mobj_t *duke = spawn(MT_DUKE_TANK, FIXED2_LIT(10.5, 10.5), 0);
    mobj_t *duke_enemy = spawn(MT_ULTRALISK, FIXED2_LIT(18.5, 10.5), 1);
    CHECK(duke && duke_enemy && !sc_has_tech(0, SC_TECH_SIEGE_MODE));
    think(0); CHECK(duke->core.state_id == SC_DUKE_SIEGE_STATE);
    tick(RTS_TICRATE * 3); CHECK(duke->type_id == MT_DUKE_SIEGE);
    P_RemoveMobj(duke_enemy); think(0); CHECK(duke->core.state_id == SC_DUKE_UNSIEGE_STATE);
    tick(RTS_TICRATE * 3); CHECK(duke->type_id == MT_DUKE_TANK);
    reset();
    const int hero_battlecruisers[] = {MT_HYPERION, MT_NORAD_II};
    for (int i = 0; i < 2; i++) {
        mobj_t *hero = caster(hero_battlecruisers[i], FIXED2_LIT(4.5, 4.5));
        mobj_t *target = spawn(MT_ULTRALISK, FIXED2_LIT(10.5, 4.5), 1);
        CHECK(hero && target && !sc_has_tech(0, SC_TECH_YAMATO_GUN));
        think(0); CHECK(target->hp < target->max_hp);
        reset();
    }
    mobj_t *magellan = caster(MT_MAGELLAN, FIXED2_LIT(4.5, 4.5));
    mobj_t *magellan_target = spawn(MT_ULTRALISK, FIXED2_LIT(8.5, 4.5), 1);
    CHECK(magellan && magellan_target && !sc_has_tech(0, SC_TECH_IRRADIATE));
    think(0); CHECK(magellan_target->sc.timers[SC_TIMER_IRRADIATE] > 0);
    reset();
    mobj_t *sarah = caster(MT_SARAH_KERRIGAN, FIXED2_LIT(4.5, 4.5));
    mobj_t *sarah_target = spawn(MT_GOLIATH, FIXED2_LIT(8.5, 4.5), 1);
    CHECK(sarah && sarah_target && !sc_has_tech(0, SC_TECH_LOCKDOWN));
    think(0); CHECK(sarah_target->sc.timers[SC_TIMER_LOCKDOWN] > 0);
    reset();
    mobj_t *kerrigan = caster(MT_INFESTED_KERRIGAN, FIXED2_LIT(4.5, 4.5));
    for (int i = 0; i < 3; i++) CHECK(spawn(MT_ZERGLING, FIXED2_LIT(10.5 + 0.5 * i, 4.5), 1));
    CHECK(kerrigan && !sc_has_tech(0, SC_TECH_PSIONIC_STORM));
    think(0); CHECK(count_of(MT_MAP_REVEALER, 0) == 1 && sc_energy(kerrigan) == 125);
    reset();
    /* Hero spell access also applies to autonomous casting. */
    mobj_t *hero = caster(MT_TASSADAR, FIXED2_LIT(4.5, 4.5));
    for (int i = 0; i < 3; i++) CHECK(spawn(MT_ZERGLING, FIXED2_LIT(10.5 + 0.5 * i, 4.5), 1));
    CHECK(hero && !sc_has_tech(0, SC_TECH_PSIONIC_STORM));
    think(0); CHECK(count_of(MT_MAP_REVEALER, 0) == 1 && sc_energy(hero) == 125);
    reset();
    hero = caster(MT_MATRIARCH, FIXED2_LIT(4.5, 4.5));
    mobj_t *hero_target = spawn(MT_ULTRALISK, FIXED2_LIT(8.5, 4.5), 1);
    CHECK(hero && hero_target && !sc_has_tech(0, SC_TECH_SPAWN_BROODLING));
    think(0); CHECK(hero_target->hp <= 0 && count_of(MT_BROODLING, 0) == 2);
    reset();
    hero = caster(MT_UNCLEAN_ONE, FIXED2_LIT(4.5, 4.5));
    for (int i = 0; i < 4; i++) CHECK(spawn(MT_ZERGLING, FIXED2_LIT(10.5 + 0.5 * i, 4.5), 1));
    CHECK(hero && !sc_has_tech(0, SC_TECH_PLAGUE));
    think(0); CHECK(sc_energy(hero) == 200 - sc_techs[SC_TECH_PLAGUE].energy);
    reset();
    /* Storm where enemies clump, never over our own. */
    learn(0, SC_TECH_PSIONIC_STORM);
    mobj_t *ht = caster(MT_HIGH_TEMPLAR, FIXED2_LIT(4.5, 4.5));
    for (int i = 0; i < 3; i++) spawn(MT_ZERGLING, FIXED2_LIT(10.5 + 0.5 * i, 4.5), 1);
    mobj_t *own = spawn(MT_ZEALOT, FIXED2_LIT(11.0, 4.9), 0);
    think(0);
    CHECK(count_of(MT_MAP_REVEALER, 0) == 0 && sc_energy(ht) == 200);
    P_RemoveMobj(own);
    think(0);
    CHECK(count_of(MT_MAP_REVEALER, 0) == 1 && sc_energy(ht) == 125);
    reset();

    /* A Defensive Matrix for a wounded frontliner under fire. */
    mobj_t *vessel = caster(MT_SCIENCE_VESSEL, FIXED2_LIT(4.5, 4.5)), *marine = spawn(MT_MARINE, FIXED2_LIT(6.5, 4.5), 0);
    think(0);
    CHECK(!marine->sc.matrix);
    marine->hp = 20;
    marine->sc.flags |= SC_HIT;
    think(0);
    CHECK(marine->sc.matrix > 0 && sc_energy(vessel) == 100);
    reset();

    /* EMP where shields are thick, Irradiate on the biggest organic body. */
    learn(0, SC_TECH_EMP);
    learn(0, SC_TECH_IRRADIATE);
    vessel = caster(MT_SCIENCE_VESSEL, FIXED2_LIT(4.5, 4.5));
    mobj_t *z1 = spawn(MT_ZEALOT, FIXED2_LIT(10.5, 4.5), 1);
    spawn(MT_ZEALOT, FIXED2_LIT(11.3, 4.5), 1);
    think(0);
    CHECK(sc_shields(z1) == 0 && sc_energy(vessel) == 100);
    mobj_t *ultra = spawn(MT_ULTRALISK, FIXED2_LIT(8.5, 8.5), 1);
    vessel->sc.timers[SC_TIMER_SPELL_COOLDOWN] = 0; /* the EMP just armed it */
    think(0);
    CHECK(ultra->sc.timers[SC_TIMER_IRRADIATE] > 0 && sc_energy(vessel) == 25);
    reset();

    /* Queens hatch broodlings in big ground units and ensnare clumps. */
    learn(0, SC_TECH_SPAWN_BROODLING);
    learn(0, SC_TECH_ENSNARE);
    mobj_t *queen = caster(MT_QUEEN, FIXED2_LIT(4.5, 4.5));
    mobj_t *tank = spawn(MT_SIEGE_TANK, FIXED2_LIT(9.5, 4.5), 1);
    uint32_t tank_id = tank->id;
    think(0);
    tick(2);
    CHECK(!P_MobjById(tank_id) && count_of(MT_BROODLING, 0) == 2);
    for (int i = 0; i < 3; i++) spawn(MT_MARINE, FIXED2_LIT(10.5 + 0.5 * i, 6.5), 1);
    queen->sc.energy = 200 << 8;
    queen->sc.timers[SC_TIMER_SPELL_COOLDOWN] = 0; /* the Broodling cast just armed it */
    think(0);
    mobj_t *slowed = first_of(MT_MARINE);
    CHECK(slowed && slowed->sc.timers[SC_TIMER_ENSNARE] > 0 && sc_energy(queen) == 125);
    reset();

    /* Defilers swarm over melee under fire, plague clumps, and eat a zergling when low. */
    learn(0, SC_TECH_PLAGUE);
    learn(0, SC_TECH_CONSUME);
    mobj_t *defiler = caster(MT_DEFILER, FIXED2_LIT(4.5, 4.5));
    mobj_t *ling = spawn(MT_ZERGLING, FIXED2_LIT(8.5, 4.5), 0), *shooter = spawn(MT_MARINE, FIXED2_LIT(12.5, 4.5), 1);
    shooter->attack.target = ling;
    think(0);
    CHECK(count_of(MT_DARK_SWARM, 0) == 1 && sc_energy(defiler) == 100);
    P_RemoveMobj(shooter);
    for (int i = 0; i < 4; i++) spawn(MT_MARINE, FIXED2_LIT(10.5 + 0.4 * i, 8.5), 1);
    defiler->sc.energy = 200 << 8;
    defiler->sc.timers[SC_TIMER_SPELL_COOLDOWN] = 0; /* the Swarm cast just armed it */
    think(0);
    CHECK(sc_energy(defiler) == 50 && first_of(MT_MARINE)->sc.timers[SC_TIMER_PLAGUE] > 0);
    uint32_t ling_id = ling->id;
    think(0);
    tick(RTS_TICRATE * 4); /* it walks over first */
    CHECK(!P_MobjById(ling_id) && sc_energy(defiler) >= 100);
    reset();

    /* Ghosts lock down machines, Battlecruisers fire the Yamato Gun, a
     * Comsat sweeps a cloaked enemy beside our units. */
    learn(0, SC_TECH_LOCKDOWN);
    learn(0, SC_TECH_YAMATO_GUN);
    mobj_t *ghost = caster(MT_GHOST, FIXED2_LIT(4.5, 4.5)), *bc = caster(MT_BATTLECRUISER, FIXED2_LIT(4.5, 12.5));
    mobj_t *goliath = spawn(MT_GOLIATH, FIXED2_LIT(10.5, 4.5), 1), *big = spawn(MT_ULTRALISK, FIXED2_LIT(12.5, 12.5), 1);
    think(0);
    CHECK(goliath->sc.timers[SC_TIMER_LOCKDOWN] > 0 && big->hp < big->max_hp &&
          sc_energy(ghost) == 100 && sc_energy(bc) == 50);
    CHECK(P_InitSight());
    mobj_t *comsat = caster(MT_COMSAT_STATION, FIXED2_LIT(30.5, 40.5));
    marine = spawn(MT_MARINE, FIXED2_LIT(30.5, 30.5), 0);
    spawn(75 + 1, FIXED2_LIT(32.5, 30.5), 1); /* Dark Templar */
    P_UpdateSight();
    think(0);
    CHECK(count_of(MT_MAP_REVEALER, 0) == 1 && sc_energy(comsat) == 125);
    free(level.sight.cells);
    level.sight.cells = NULL;
    reset();

    /* Tanks siege as enemies come into reach and unsiege when they are gone. */
    learn(0, SC_TECH_SIEGE_MODE);
    tank = spawn(MT_SIEGE_TANK, FIXED2_LIT(4.5, 20.5), 0);
    ling = spawn(MT_ZERGLING, FIXED2_LIT(14.5, 20.5), 1);
    ling->traits &= ~(MF_MOBILE | MF_ATTACK);
    think(0);
    CHECK(tank->core.state_id == SC_SIEGE_STATE);
    tick(RTS_TICRATE * 3);
    CHECK(tank->type_id == MT_SIEGE_MODE);
    P_RemoveMobj(ling);
    tick(1);
    think(0);
    tick(RTS_TICRATE * 3);
    CHECK(tank->type_id == MT_SIEGE_TANK && (tank->traits & MF_MOBILE));
    reset();

    /* Marines man the Bunker; Carriers and Reavers refill their hangars. */
    mobj_t *b = building(MT_BUNKER, (ivec2_t){10, 10}, 0);
    marine = spawn(MT_MARINE, FIXED2_LIT(11.5, 14.5), 0);
    mobj_t *carrier = spawn(MT_CARRIER, FIXED2_LIT(30.5, 30.5), 0);
    think(0);
    tick(RTS_TICRATE * 3);
    CHECK((marine->sc.flags & SC_LOADED) && marine->sc.parent == b->id);
    CHECK(carrier->production && carrier->production->product_type == MT_INTERCEPTOR);
    reset();

    /* Research starts for the abilities our units have. */
    mobj_t *archives = building(MT_TEMPLAR_ARCHIVES, (ivec2_t){10, 10}, 0);
    CHECK(archives && building(MT_PYLON, (ivec2_t){14, 10}, 0)); /* power */
    think(0);
    CHECK(!archives->production);
    caster(MT_HIGH_TEMPLAR, FIXED2_LIT(4.5, 4.5));
    think(0);
    CHECK(archives->production && archives->production->product_class == RTS_PRODUCT_UPGRADE &&
          archives->production->product_type - SC_TECH_UI == SC_TECH_PSIONIC_STORM);
    reset();

    /* An add-on a product waits for is built first. */
    const AiGameInterface *ai = G_AiInterface();
    mobj_t *factory = building(MT_FACTORY, (ivec2_t){4, 4}, 0);
    CHECK(factory && building(MT_SUPPLY_DEPOT, (ivec2_t){30, 30}, 0));
    CHECK(ai->can_purchase(&level, 0, MT_SIEGE_TANK) == AI_BUY_NEED_TECH);
    CHECK(ai->develop(&level, 0, MT_SIEGE_TANK) && factory->production &&
          factory->production->product_type == MT_MACHINE_SHOP);
    finish(MT_MACHINE_SHOP);
    CHECK(sc_addon_of(factory) && ai->can_purchase(&level, 0, MT_SIEGE_TANK) == AI_BUY_OK);
    reset();

    /* Casters ride along with a wave. */
    AiGameInterface waves = *ai;
    waves.player_level = wave_plan;
    waves.plan = small_plan;
    waves.tactics = NULL;
    AiContext ctx;
    P_AiInit(&ctx);
    P_AiAttachGame(&ctx, &waves);
    P_AiSetFeatures(&ctx, AI_FEATURE_ATTACK);
    building(MT_NEXUS, (ivec2_t){4, 4}, 1);
    building(MT_COMMAND_CENTER, (ivec2_t){36, 36}, 0);
    mobj_t *zealot = spawn(MT_ZEALOT, FIXED2_LIT(10.5, 10.5), 1);
    ht = spawn(MT_HIGH_TEMPLAR, FIXED2_LIT(11.5, 10.5), 1);
    for (int t = 0; t < 40 && !P_HasMoveOrder(ht); t++) {
        mobjlist_t all = P_ListMobjs();
        P_AiTick(&ctx, &level, all.items, all.count, gameinfo, 1000 / RTS_TICRATE);
        P_FreeMobjList(&all);
        P_NavRunPlans(&level);
    }
    CHECK(P_AiStats(&ctx, 1)->waves == 1 && P_HasMoveOrder(zealot) && P_HasMoveOrder(ht));
    reset();
    return 0;
}

/* flingy.dat turn rates and units.dat boxes reach movement: a Siege Tank
 * (13) takes longer to turn about than a Marine (40), and a Dragoon is a
 * wider disc than a Marine. */
static int tics_to_turn_about(int type) {
    reset();
    mobj_t *u = spawn(type, FIXED2_LIT(20.5, 20.5), 0);
    if (!u) return -1;
    u->traits |= MF_NOAUTOTARGET;
    u->core.angle = 0; /* facing +x */
    if (!P_MoveUnitTo(&level, u, FIXED2_LIT(10.5, 20.5))) return -1;
    fixed_t start = u->core.position.x;
    for (int t = 0; t < 120; t++) {
        tick(1);
        if (u->core.position.x < start) return t;
    }
    return -1;
}
static int turning_and_size(void) {
    CHECK(sc_units[MT_MARINE - 1].turn == 40 && sc_units[MT_SIEGE_TANK - 1].turn == 13 &&
          sc_units[MT_ZERGLING - 1].turn == 27);
    CHECK(actor_types[MT_SIEGE_TANK - 1].turn_step < actor_types[MT_MARINE - 1].turn_step);
    int marine = tics_to_turn_about(MT_MARINE), tank = tics_to_turn_about(MT_SIEGE_TANK);
    CHECK(marine >= 0 && tank >= 0 && tank > marine + 4);
    reset();
    mobj_t *m = spawn(MT_MARINE, FIXED2_LIT(5.5, 5.5), 0), *d = spawn(MT_DRAGOON, FIXED2_LIT(8.5, 5.5), 0);
    mobj_t *ultra = spawn(MT_ULTRALISK, FIXED2_LIT(11.5, 5.5), 0);
    CHECK(m && d && ultra && P_MobjRadius(d) > P_MobjRadius(m) && P_MobjRadius(ultra) > P_MobjRadius(d));
    return 0;
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    consoleplayer = 0;
    level.width = level.height = 48;
    level.blocked = calloc(48 * 48, 1);
    level.cell_solid = calloc(48 * 48, 1);
    level.mission = calloc(1, sizeof(sc_mission_t));
    CHECK(level.blocked && level.cell_solid && level.mission);
    ((sc_mission_t *)level.mission)->rng=2;
    reset();
    CHECK(!mixed_queue());
    CHECK(!carrier());
    CHECK(!reaver());
    CHECK(!hero_hangars());
    CHECK(!siege());
    CHECK(!addons());
    CHECK(!bunker());
    CHECK(!archon());
    CHECK(!protoss_spells());
    CHECK(!rejected_cast_keeps_orders());
    CHECK(!terran_spells());
    CHECK(!zerg_spells());
    CHECK(!addon_clearance_preserves_builder());
    CHECK(!computer());
    CHECK(!turning_and_size());
    free(level.mission); level.mission=NULL;
    P_FreeLevel(&level);
    puts("PASS: interceptors, scarabs, siege mode, add-ons, Bunkers, Archons, research, every spell and the computer player's use of them");
    return 0;
}
