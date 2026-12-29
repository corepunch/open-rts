#include "t_local.h"
#include "engine.h"
#include "../../games/rustfront/info.h"
#include "../../games/rustfront/rustfront.h"

#include <stdlib.h>
#include <string.h>

#define CHECK(c) RTS_CHECK(c, "rustfront units", #c)

/* Each faction's special units and powers (g_units.c), on maps/skirmish.txt: Blue (owner 0, the
 * local player) top left, Red (owner 1) bottom right, the computer kept still. */

static RtsGameModel *load(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = g_game_default_root};
    if (!rts_game_model_load(model, &config)) return NULL;
    P_AiSetFeatures(rts_game_model_ai(model), 0);
    return model;
}

static void run(RtsGameModel *model, int tics) {
    for (int t = 0; t < tics; ++t) rts_game_model_tick(model, RTS_TICK_MS);
}

static bool live(const mobj_t *u) { return u && !u->remove && u->hp > 0; }

static int count_owned(int owner, uint16_t type) {
    int n = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *u = (const mobj_t *)th;
        n += th->function == P_MobjThinker && u->owner == owner && u->type_id == type && live(u);
    }
    return n;
}

static mobj_t *find(int owner, uint16_t type) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function == P_MobjThinker && u->owner == owner && u->type_id == type && live(u)) return u;
    }
    return NULL;
}

/* A w x h patch of open ground with nobody on it, searched outward from (x, y). */
static ivec2_t open_area(int x0, int y0, int w, int h) {
    for (int r = 0; r < 20; ++r)
        for (int y = y0 - r; y <= y0 + r; ++y)
            for (int x = x0 - r; x <= x0 + r; ++x) {
                bool ok = true;
                for (int dy = -1; dy <= h && ok; ++dy)
                    for (int dx = -1; dx <= w && ok; ++dx) {
                        int cx = x + dx, cy = y + dy;
                        ok = L_Contains(&level, cx, cy) && !level.blocked[L_Index(&level, cx, cy)] &&
                             !RF_TerrainHoldsOre(level.cell_terrain[L_Index(&level, cx, cy)]);
                    }
                for (thinker_t *th = thinkercap.next; ok && th != &thinkercap; th = th->next) {
                    const mobj_t *u = (const mobj_t *)th;
                    if (th->function != P_MobjThinker || !live(u)) continue;
                    int ux = u->core.position.x >> FIXED_FRAC_BITS, uy = u->core.position.y >> FIXED_FRAC_BITS;
                    ok = !(ux >= x - 1 && ux <= x + w && uy >= y - 1 && uy <= y + h);
                }
                if (ok) return (ivec2_t){x, y};
            }
    return (ivec2_t){-1, -1};
}

static mobj_t *spawn(uint16_t type, int owner, ivec2_t cell) {
    return RF_SpawnThing(type, owner, 0, cell);
}

static void order(int player, ticorder_t what, mobj_t *const *units, int count, const mobj_t *target, fixed2_t at) {
    ticcmd_t cmd = {.order = what, .count = (unsigned)count, .position = fixed3_from_fixed2(at, 0),
                    .target = target ? target->id : 0};
    for (int i = 0; i < count; ++i) cmd.units[i] = units[i]->id;
    G_RunTiccmd(player, &cmd);
}

static void place(mobj_t *u, ivec2_t cell) {
    u->core.position = fixed3_from_fixed2(fixed2_cell_center(cell), 0);
}

/* The APC: three riflemen board it, ride it, are out of reach inside, step out on unload, and
 * bail out hurt when it is destroyed. */
static int test_transport(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 6, 4);
    CHECK(at.x >= 0);
    mobj_t *apc = spawn(MT_APC, 0, at);
    mobj_t *men[3];
    for (int i = 0; i < 3; ++i) men[i] = spawn(MT_RIFLEMAN, 0, (ivec2_t){at.x + 3 + i, at.y + 2});
    mobj_t *tank = spawn(MT_TANK, 1, (ivec2_t){at.x + 3, at.y + 8});
    CHECK(apc && men[0] && men[2] && tank);
    tank->traits &= ~MF_ATTACK; /* a witness, not a combatant */
    CHECK(RF_IsTransport(apc));
    order(0, TC_BOARD, men, 3, apc, fixed3_xy(apc->core.position));
    for (int t = 0; t < 20 * RTS_TICRATE && RF_Passengers(apc, NULL, 0) < 3; ++t) run(model, 1);
    CHECK(RF_Passengers(apc, NULL, 0) == 3);
    for (int i = 0; i < 3; ++i) {
        CHECK(men[i]->transport.boarded && !G_UnitCommandable(men[i]) && !(men[i]->traits & MF_SELECTABLE));
        CHECK(!RF_CanTargetHook(tank, men[i]));
    }
    /* They ride along. */
    ivec2_t to = {at.x + 4, at.y + 1};
    order(0, TC_MOVE, &apc, 1, NULL, fixed2_cell_center(to));
    run(model, 6 * RTS_TICRATE);
    CHECK(fixed2_distance_squared64(fixed3_xy(men[0]->core.position), fixed3_xy(apc->core.position)) == 0);
    /* A sixth would not fit: two more board, then the seats are full. */
    mobj_t *more[3];
    for (int i = 0; i < 3; ++i) more[i] = spawn(MT_RIFLEMAN, 0, (ivec2_t){to.x - 2 + i, to.y + 2});
    order(0, TC_BOARD, more, 3, apc, fixed3_xy(apc->core.position));
    run(model, 10 * RTS_TICRATE);
    CHECK(RF_Passengers(apc, NULL, 0) == RF_APC_SEATS);
    { int rejected = 0;
      for (int i = 0; i < 3; ++i)
          rejected += !more[i]->transport.boarded && more[i]->transport.carrier == 0;
      CHECK(rejected == 1);
    }
    /* Unloaded, they stand round it, visible and in command again. */
    order(0, TC_UNLOAD, &apc, 1, NULL, (fixed2_t){0});
    CHECK(RF_Passengers(apc, NULL, 0) == 0);
    for (int i = 0; i < 3; ++i) {
        CHECK(!men[i]->transport.boarded && (men[i]->traits & MF_SELECTABLE) && !P_MobjIsHidden(men[i]));
        CHECK(fixed2_distance_squared64(fixed3_xy(men[i]->core.position), fixed3_xy(apc->core.position)) <=
              (int64_t)FIXED_LIT(3.5) * FIXED_LIT(3.5));
    }
    /* Board again and blow the APC up: they bail out at half strength. */
    order(0, TC_BOARD, men, 3, apc, fixed3_xy(apc->core.position));
    for (int t = 0; t < 15 * RTS_TICRATE && RF_Passengers(apc, NULL, 0) < 3; ++t) run(model, 1);
    CHECK(RF_Passengers(apc, NULL, 0) == 3);
    int hp = men[0]->hp;
    P_DamageMobj(apc, tank, apc->hp);
    run(model, 2);
    for (int i = 0; i < 3; ++i) CHECK(live(men[i]) && !men[i]->transport.boarded);
    CHECK(men[0]->hp == hp / 2);
    rts_game_model_destroy(model);
    puts("PASS: the APC carries five soldiers out of reach, unloads them, and they bail out of its wreck");
    return 0;
}

/* Deploying: a Sentry Truck unfolds into a Sentry Post on its cell and back; a Drill Rig sets a
 * Derrick down that opens a well of ore for its side; neither deploys on ore or blocked ground. */
static int test_deploy(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 6, 4);
    CHECK(at.x >= 0);
    mobj_t *truck = spawn(MT_SENTRY_TRUCK, 0, at);
    CHECK(truck && RF_CanDeploy(truck));
    uint32_t id = truck->id;
    order(0, TC_DEPLOY, &truck, 1, NULL, (fixed2_t){0});
    CHECK(truck->type_id == MT_SENTRY && truck->id == id && !(truck->traits & MF_MOBILE));
    CHECK((truck->traits & MF_DETECTOR) && truck->max_hp == 380 && truck->hp == truck->max_hp);
    run(model, 1);
    CHECK(level.blocked[L_Index(&level, at.x, at.y)]);
    order(0, TC_DEPLOY, &truck, 1, NULL, (fixed2_t){0});
    CHECK(truck->type_id == MT_SENTRY_TRUCK && (truck->traits & MF_MOBILE));
    run(model, RTS_TICRATE);
    CHECK(!level.blocked[L_Index(&level, at.x, at.y)]);

    mobj_t *rig = spawn(MT_CL_DRILL, 0, (ivec2_t){at.x + 3, at.y + 1});
    CHECK(rig);
    CHECK(RF_Deploy(rig) && rig->type_id == MT_CL_DERRICK && (rig->traits & MF_RESOURCE_SOURCE));
    run(model, 2);
    bool well = false;
    for (int v = 0; v < level.resource_vent_count; ++v)
        well |= level.resource_vents[v].source_id == rig->id && level.resource_vents[v].amount == RF_DERRICK_ORE &&
                level.resource_vents[v].active;
    CHECK(well);
    /* Not on ore: find an ore cell and try there. */
    mobj_t *rig2 = spawn(MT_CL_DRILL, 0, at);
    bool on_ore = false;
    for (int i = 0; i < level.width * level.height && !on_ore; ++i)
        if (RF_TerrainHoldsOre(level.cell_terrain[i])) {
            place(rig2, (ivec2_t){i % level.width, i / level.width});
            on_ore = true;
        }
    CHECK(on_ore && !RF_Deploy(rig2) && rig2->type_id == MT_CL_DRILL);
    /* Not on another unit: next to the derrick's own cells. */
    place(rig2, (ivec2_t){(rig->core.position.x >> FIXED_FRAC_BITS), (rig->core.position.y >> FIXED_FRAC_BITS)});
    CHECK(!RF_Deploy(rig2));
    rts_game_model_destroy(model);
    puts("PASS: sentry trucks deploy and pack up; a drill rig's derrick opens its own well of ore");
    return 0;
}

/* The Phantom: the first hit phases it for three seconds (untouchable, untargetable, silent);
 * the next hit within twenty seconds lands. */
static int test_phase(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 4, 4);
    mobj_t *phantom = spawn(MT_PHANTOM, 0, at), *tank = spawn(MT_TANK, 1, (ivec2_t){at.x + 2, at.y + 2});
    CHECK(phantom && tank);
    tank->traits &= ~MF_ATTACK;
    phantom->traits &= ~MF_ATTACK;
    CHECK(RF_CanTargetHook(tank, phantom));
    P_DamageMobj(phantom, tank, 50);
    CHECK(RF_Phased(phantom) && phantom->hp == phantom->max_hp - 50);
    CHECK(!RF_CanTargetHook(tank, phantom) && RF_AttackBlockedHook(phantom, tank));
    CHECK(RF_HitDamage(tank, &tank->info->attack, phantom, 60, 1) == 0);
    CHECK(RF_ShieldDamage(phantom, 60) == 0);
    run(model, 3 * RTS_TICRATE - 1);
    CHECK(RF_Phased(phantom) && phantom->rf_phase == 1);
    run(model, 1);
    CHECK(!RF_Phased(phantom) && RF_CanTargetHook(tank, phantom));
    int hp = phantom->hp;
    P_DamageMobj(phantom, tank, 50);
    CHECK(!RF_Phased(phantom) && phantom->hp == hp - 50);
    rts_game_model_destroy(model);
    puts("PASS: a Phantom phases out of reach for three seconds when first hit, then recharges");
    return 0;
}

/* Aircraft: only anti-air weapons reach them, and a gunship shoots the ground. */
static int test_aircraft(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 5, 4);
    mobj_t *kestrel = spawn(MT_KESTREL, 1, at), *tank = spawn(MT_TANK, 0, (ivec2_t){at.x + 3, at.y + 1});
    mobj_t *rifleman = spawn(MT_RIFLEMAN, 0, (ivec2_t){at.x + 3, at.y + 3});
    CHECK(kestrel && tank && rifleman && (kestrel->traits & MF_FLY));
    CHECK(!RF_CanTargetHook(tank, kestrel) && RF_CanTargetHook(rifleman, kestrel));
    CHECK(RF_AntiAir(MT_LC_SERAPH) && !RF_AntiAir(MT_KESTREL) && !RF_AntiAir(MT_CL_BUZZARD) &&
          RF_AntiAir(MT_CL_TOWER) && RF_AntiAir(MT_LC_TOWER) && !RF_AntiAir(MT_GUN_TURRET));
    /* The gunship rockets the tank; the tank cannot answer. */
    rifleman->hp = 0;
    P_RemoveMobj(rifleman);
    int hp = tank->hp, khp = kestrel->hp;
    run(model, 8 * RTS_TICRATE);
    CHECK(tank->hp < hp && kestrel->hp == khp);
    rts_game_model_destroy(model);
    puts("PASS: aircraft are reached only by anti-air weapons; the Kestrel rockets armour");
    return 0;
}

/* Support: the Field Crane welds a damaged tank and a structure back, the Cantor mends soldiers. */
static int test_support(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 6, 4);
    mobj_t *crane = spawn(MT_CRANE, 0, at), *tank = spawn(MT_TANK, 0, (ivec2_t){at.x + 1, at.y});
    CHECK(crane && tank);
    tank->traits &= ~MF_ATTACK;
    tank->hp = 200;
    int until_second = RTS_TICRATE - leveltime % RTS_TICRATE;
    run(model, until_second - 1);
    CHECK(tank->hp == 200);
    run(model, 1);
    CHECK(tank->hp == 230);
    CHECK(crane->core.state_id == S_CRANE_WORK || crane->core.state_id == S_CRANE_WORK2);
    mobj_t *cantor = spawn(MT_LC_CANTOR, 0, (ivec2_t){at.x + 4, at.y + 2});
    mobj_t *man = spawn(MT_RIFLEMAN, 0, (ivec2_t){at.x + 5, at.y + 2});
    CHECK(cantor && man);
    man->traits &= ~MF_ATTACK;
    man->hp = 10;
    run(model, RTS_TICRATE - 1);
    CHECK(man->hp == 10);
    run(model, 1);
    CHECK(man->hp == 20);
    rts_game_model_destroy(model);
    puts("PASS: the Field Crane mends vehicles, the Cantor mends soldiers");
    return 0;
}

/* KKnD's ground war: the Crusher rolls over soldiers; a Sapper holding ground lays a mine that
 * the enemy cannot see without a detector and that blows up the first enemy to drive over it. */
static int test_crusher_and_mines(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 8, 3);
    mobj_t *crusher = spawn(MT_CL_CRUSHER, 0, at);
    mobj_t *men[2] = {spawn(MT_RIFLEMAN, 1, (ivec2_t){at.x + 3, at.y}), spawn(MT_RIFLEMAN, 1, (ivec2_t){at.x + 5, at.y})};
    CHECK(crusher && men[0] && men[1]);
    for (int i = 0; i < 2; ++i) men[i]->traits &= ~(MF_ATTACK | MF_MOBILE);
    crusher->traits &= ~MF_ATTACK;
    order(0, TC_MOVE, &crusher, 1, NULL, fixed2_cell_center((ivec2_t){at.x + 7, at.y}));
    run(model, 6 * RTS_TICRATE);
    CHECK(!live(men[0]) && !live(men[1]));

    /* Red's sapper mines the ground away from Blue's eyes. */
    ivec2_t far = open_area(30, 6, 4, 4);
    CHECK(far.x >= 0);
    mobj_t *sapper = spawn(MT_CL_SAPPER, 1, far);
    CHECK(sapper);
    sapper->traits &= ~MF_ATTACK;
    run(model, 6 * RTS_TICRATE - 1);
    CHECK(RF_MineCount(1) == 0);
    run(model, 1);
    mobj_t *mine = find(1, MT_CL_MINE);
    CHECK(mine && RF_MineCount(1) == 1 && (mine->traits & MF_CLOAKED));
    sapper->hp = 0; /* one mine is enough */
    P_RemoveMobj(sapper);
    /* Blue looks with a scout: it sees the ground, not the mine; a Sentry Post detects it. */
    mobj_t *scout = spawn(MT_SCOUT, 0, (ivec2_t){far.x - 2, far.y});
    scout->traits &= ~MF_ATTACK;
    P_UpdateSight();
    CHECK(!P_VisibleToPlayer(mine));
    mobj_t *post = spawn(MT_SENTRY, 0, (ivec2_t){far.x - 2, far.y + 2});
    post->traits &= ~MF_ATTACK;
    P_UpdateSight();
    CHECK(P_VisibleToPlayer(mine));
    /* The scout drives over it and goes up. */
    int hp = scout->hp;
    uint32_t mine_id = mine->id;
    place(scout, far);
    run(model, 1);
    CHECK(P_MobjById(mine_id) == NULL && scout->hp == hp - 180);
    run(model, 1);
    CHECK(scout->hp == hp - 180);
    rts_game_model_destroy(model);
    puts("PASS: the Crusher rolls over soldiers; sappers lay hidden mines that detectors reveal");
    return 0;
}

/* Aegis upkeep precedes contacts, even if the mine was spawned first. */
static int test_maintenance_before_contacts(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(22, 18, 5, 3);
    CHECK(at.x >= 0);
    run(model, RTS_TICRATE - leveltime % RTS_TICRATE - 1);
    mobj_t *mine = spawn(MT_CL_MINE, 1, at);
    mobj_t *tank = spawn(MT_TANK, 0, at);
    mobj_t *aegis = spawn(MT_LC_AEGIS, 0, (ivec2_t){at.x + 2, at.y});
    CHECK(mine && tank && aegis && mine->id < aegis->id);
    uint32_t mine_id = mine->id;
    tank->traits &= ~MF_ATTACK;
    aegis->traits &= ~MF_ATTACK;
    tank->hp = 115;
    run(model, 1);
    CHECK(P_MobjById(mine_id) == NULL && tank->hp == 115 + 12 - 120);
    rts_game_model_destroy(model);
    puts("PASS: Aegis maintenance heals before the shielded mine hit on the same tic");
    return 0;
}

/* The Strider's arc leaps from its target to one more. */
static int test_strider(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(18, 12, 6, 3);
    mobj_t *strider = spawn(MT_LC_STRIDER, 0, at);
    mobj_t *men[3];
    for (int i = 0; i < 3; ++i) {
        men[i] = spawn(MT_RIFLEMAN, 1, (ivec2_t){at.x + 3 + i, at.y + 1});
        men[i]->traits &= ~(MF_ATTACK | MF_MOBILE);
        men[i]->hp = men[i]->max_hp = 1000;
    }
    order(0, TC_ATTACK, &strider, 1, men[0], fixed3_xy(men[0]->core.position));
    run(model, 3 * RTS_TICRATE);
    int hurt = 0;
    for (int i = 0; i < 3; ++i) hurt += men[i]->hp < 1000;
    CHECK(hurt == 2);
    rts_game_model_destroy(model);
    puts("PASS: the Strider's arc chains to one more enemy");
    return 0;
}

/* 7th Legion's Concord: the Spire deals Rites into a hand of three, each plays as it says, a
 * played card leaves the hand, and a kill pays a tithe. */
static int test_rites(void) {
    RtsGameModel *model = load();
    CHECK(model);
    CHECK(RF_NextDrawMs(0) == -1); /* no Spire, no cards */
    ivec2_t at = open_area(18, 10, 3, 3);
    CHECK(at.x >= 0);
    mobj_t *spire = spawn(MT_LC_SPIRE, 0, at);
    CHECK(spire);
    run(model, 1);
    CHECK(RF_NextDrawMs(0) > 0 && RF_HandCard(0, 0) == RF_RITE_NONE);
    run(model, RF_RITE_DRAW_MS / RTS_TICK_MS);
    CHECK(RF_HandCard(0, 0) != RF_RITE_NONE);
    bool played[RF_RITE_COUNT] = {0};
    ivec2_t field = open_area(24, 18, 4, 4);
    for (int round = 0; round < 24 && !(played[1] && played[2] && played[3] && played[4]); ++round) {
        rf_rite_t rite = RF_HandCard(0, 0);
        if (!rite) { run(model, RF_RITE_DRAW_MS / RTS_TICK_MS); continue; }
        fixed2_t spot = fixed2_cell_center((ivec2_t){field.x + 1, field.y + 1});
        mobj_t *mine = spawn(MT_TANK, 0, (ivec2_t){field.x + 1, field.y + 1});
        mobj_t *theirs = spawn(MT_TANK, 1, (ivec2_t){field.x + 2, field.y + 1});
        mine->traits &= ~MF_ATTACK; theirs->traits &= ~MF_ATTACK;
        mine->hp = 100;
        int credits = level.player_resources[0][0];
        /* Played the way the sidebar plays it: a TC_SPELL with no units. */
        ticcmd_t cmd = {.order = TC_SPELL, .product = 0, .position = fixed3_from_fixed2(spot, 0)};
        G_RunTiccmd(0, &cmd);
        CHECK(RF_HandCard(0, 0) == RF_RITE_NONE);
        switch (rite) {
        case RF_RITE_WINDFALL: CHECK(level.player_resources[0][0] == credits + 200); break;
        case RF_RITE_MENDING: CHECK(mine->hp == 100 + mine->max_hp / 3 && theirs->hp == theirs->max_hp); break;
        case RF_RITE_WARD:
            CHECK(mine->rf_ward > 0 && theirs->rf_ward == 0);
            CHECK(RF_ShieldDamage(mine, 100) == 50 && RF_ShieldDamage(theirs, 100) == 100);
            break;
        case RF_RITE_STRIKE: {
            int before = theirs->hp;
            run(model, RTS_TICRATE);
            CHECK(theirs->hp == before);                     /* not yet */
            run(model, RTS_TICRATE + 1);
            CHECK(!live(theirs) || theirs->hp <= before - 150);
            CHECK(live(mine) && mine->hp == 100);            /* its own side is spared */
            break;
        }
        default: CHECK(false);
        }
        played[rite] = true;
        mine->hp = 0; P_RemoveMobj(mine);
        if (live(theirs)) { theirs->hp = 0; P_RemoveMobj(theirs); }
        run(model, 2);
    }
    CHECK(played[RF_RITE_STRIKE] && played[RF_RITE_MENDING] && played[RF_RITE_WINDFALL] && played[RF_RITE_WARD]);
    /* The hand and the next draw survive a save. */
    run(model, RF_RITE_DRAW_MS / RTS_TICK_MS);
    rf_rite_t card = RF_HandCard(0, 0);
    CHECK(card != RF_RITE_NONE);
    size_t size = G_SaveExtraSize();
    void *save = malloc(size);
    CHECK(save);
    G_SaveExtra(save);
    ticcmd_t play = {.order = TC_SPELL, .product = 0, .position = fixed3_from_fixed2(fixed2_cell_center(field), 0)};
    G_RunTiccmd(0, &play);
    CHECK(RF_HandCard(0, 0) == RF_RITE_NONE);
    CHECK(G_LoadExtra(save, size) && RF_HandCard(0, 0) == card);
    free(save);
    /* Salvage: a Concord Warden's kill of a Battle Tank pays a tenth of 800; of a rifleman, nothing. */
    mobj_t *warden = spawn(MT_LC_WARDEN, 0, field), *victim = spawn(MT_TANK, 1, (ivec2_t){field.x + 1, field.y});
    int credits = level.player_resources[0][0];
    P_DamageMobj(victim, warden, victim->hp);
    CHECK(level.player_resources[0][0] == credits + 80);
    mobj_t *soldier = spawn(MT_RIFLEMAN, 1, (ivec2_t){field.x + 2, field.y});
    credits = level.player_resources[0][0];
    P_DamageMobj(soldier, warden, soldier->hp);
    CHECK(level.player_resources[0][0] == credits);
    rts_game_model_destroy(model);
    puts("PASS: the Spire deals the Rites; Strike, Mending, Windfall and Warding play; wrecks pay salvage");
    return 0;
}

static mobj_t *pending_strike(int owner) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (th->function && u->type_id == MT_RF_STRIKE && u->owner == owner) return u;
    }
    return NULL;
}

static mobj_t *strike_target(int owner, fixed2_t at) {
    mobj_t *u = spawn(MT_TANK, owner, (ivec2_t){at.x >> FIXED_FRAC_BITS, at.y >> FIXED_FRAC_BITS});
    if (u) {
        u->core.position = fixed3_from_fixed2(at, 0);
        u->traits &= ~(MF_ATTACK | MF_MOBILE);
    }
    return u;
}

/* Owner one's first draw is always a strike. The warning frame restarts
 * every six tics and the impact begins on the sixtieth world tic. */
static int test_pending_strike(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t center = open_area(22, 18, 8, 6);
    CHECK(center.x >= 0);
    mobj_t *spire = spawn(MT_LC_SPIRE, 1, (ivec2_t){center.x + 5, center.y + 3});
    mobj_t *other_spire = spawn(MT_LC_SPIRE, 3, (ivec2_t){center.x + 1, center.y + 5});
    CHECK(spire && other_spire);
    run(model, (RF_RITE_DRAW_MS + RTS_TICK_MS - 1) / RTS_TICK_MS);
    CHECK(RF_HandCard(1, 0) == RF_RITE_STRIKE && RF_HandCard(3, 0) == RF_RITE_STRIKE);

    fixed2_t at = fixed2_cell_center(center);
    fixed2_t far = fixed2_add(at, FIXED2_LIT(5, 0));
    mobj_t *victim = strike_target(0, at);
    mobj_t *edge = strike_target(0, fixed2_add(at, FIXED2_LIT(1.25, 0)));
    mobj_t *outside = strike_target(0, fixed2_add(at, FIXED2_LIT(0, 1.26)));
    mobj_t *friendly = strike_target(1, fixed2_add(at, FIXED2_LIT(-1, 0)));
    mobj_t *neutral = strike_target(0, fixed2_add(at, FIXED2_LIT(0, 1)));
    mobj_t *shielded = strike_target(0, far);
    mobj_t *shield = spawn(MT_LC_AEGIS, 0, (ivec2_t){center.x + 7, center.y});
    mobj_t *carrier = spawn(MT_APC, 0, (ivec2_t){center.x, center.y - 1});
    mobj_t *boarded = spawn(MT_RIFLEMAN, 0, (ivec2_t){center.x, center.y - 1});
    CHECK(victim && edge && outside && friendly && neutral && shielded && shield && carrier && boarded);
    carrier->traits &= ~(MF_ATTACK | MF_MOBILE);
    boarded->transport.carrier = carrier->id;
    boarded->transport.boarded = true;
    boarded->traits |= MF_NOBLOCKMAP;
    int boarded_hp = boarded->hp;
    shield->traits &= ~(MF_ATTACK | MF_MOBILE);
    neutral->allegiance = ALLEGIANCE_NEUTRAL;

    CHECK(!RF_PlayRite(1, 0, FIXED2_LIT(-1, -1)) && RF_HandCard(1, 0) == RF_RITE_STRIKE);
    CHECK(RF_PlayRite(1, 0, at) && RF_PlayRite(3, 0, far));
    CHECK(!RF_PlayRite(1, 0, at) && RF_HandCard(1, 0) == RF_RITE_NONE);
    P_RemoveMobj(spire);
    P_RemoveMobj(other_spire);

    mobj_t *strike = pending_strike(1), *other = pending_strike(3);
    CHECK(strike && other && !G_UnitHoldsSide(strike));
    mobj_t broken = *victim;
    broken.core.state_id = S_RF_STRIKE_WARN;
    CHECK(!G_SavedObjectValid(&broken));
    uint32_t ids[] = {victim->id, edge->id, outside->id, friendly->id, neutral->id, shielded->id, boarded->id};
    uint32_t strike_id = strike->id, other_id = other->id;
    int before = victim->hp;
    int tick0 = leveltime;
    paused = true;
    run(model, RTS_TICRATE);
    CHECK(leveltime == tick0 && strike->core.tics == 2);
    paused = false;
    for (int tick = 0; tick < 2 * RTS_TICRATE; ++tick) {
        if (tick) run(model, 1);
        CHECK(strike->core.state_id == S_RF_STRIKE_WARN);
        CHECK(strike->core.state_frame == tick % 6 / 2 && strike->core.tics == 2 - tick % 2);
        CHECK(victim->hp == before && shielded->hp == before);
    }

    app_t app = {0};
    hudtext_t hud = {0};
    AiContext *ai = rts_game_model_ai(model);
    size_t size, malformed_size;
    void *save, *malformed;
    CHECK(G_SaveGameBlob(&save, &size, "Pending Lumen Strike", &app, ai, &hud));
    strike->rf_victim = UINT32_MAX;
    CHECK(G_SaveGameBlob(&malformed, &malformed_size, "Invalid source", &app, ai, &hud));
    CHECK(!G_LoadGameBlob(malformed, malformed_size, &app, ai, &hud));
    free(malformed);
    strike->rf_victim = 0;

    enum { TRACE_TICS = 39 };
    uint32_t hash[TRACE_TICS];
    int hp[TRACE_TICS][sizeof(ids) / sizeof(*ids)];
    for (int pass = 0; pass < 2; ++pass) {
        for (int t = 0; t < TRACE_TICS; ++t) {
            run(model, 1);
            for (size_t i = 0; i < sizeof(ids) / sizeof(*ids); ++i) {
                mobj_t *u = P_MobjById(ids[i]);
                CHECK(u);
                if (pass == 0) hp[t][i] = u->hp;
                else CHECK(u->hp == hp[t][i]);
                CHECK(u->hp == hp[0][i]);
            }
            strike = pending_strike(1);
            other = pending_strike(3);
            if (t == 0) {
                CHECK(hp[t][0] == before - 150 && hp[t][1] == before - 150 && hp[t][5] == before - 100);
                CHECK(hp[t][2] == before && hp[t][3] == before && hp[t][4] == before && hp[t][6] == boarded_hp);
                CHECK(strike && other && strike->id == strike_id && other->id == other_id);
                CHECK(strike->core.state_id == S_RF_STRIKE_IMPACT && other->core.state_id == S_RF_STRIKE_IMPACT);
            }
            if (t >= 36) CHECK(!strike && !other);
            CHECK(RF_HandCard(1, 0) == RF_RITE_NONE && RF_HandCard(3, 0) == RF_RITE_NONE);
            if (pass == 0) hash[t] = G_Consistency();
            else CHECK(G_Consistency() == hash[t]);
        }
        if (pass == 0) {
            CHECK(G_LoadGameBlob(save, size, &app, ai, &hud));
            CHECK(pending_strike(1) && pending_strike(1)->id == strike_id);
            CHECK(pending_strike(3) && pending_strike(3)->id == other_id);
        }
    }
    free(save);
    printf("PASS: Strike pulses every six tics, impacts once at tic 60, and restores from a %zu-byte save\n", size);
    rts_game_model_destroy(model);
    model = load();
    CHECK(model && !pending_strike(1) && !pending_strike(3) && RF_HandCard(1, 0) == RF_RITE_NONE);
    rts_game_model_destroy(model);
    return 0;
}

static int test_ai_strike_clock(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t center = open_area(22, 18, 8, 6);
    CHECK(center.x >= 0);
    CHECK(spawn(MT_LC_SPIRE, 1, (ivec2_t){center.x + 4, center.y + 3}));
    run(model, (RF_RITE_DRAW_MS + RTS_TICK_MS - 1) / RTS_TICK_MS);
    CHECK(RF_HandCard(1, 0) == RF_RITE_STRIKE);
    fixed2_t at = fixed2_cell_center(center);
    const fixed2_t offsets[] = {{0, 0}, FIXED2_LIT(1, 0), FIXED2_LIT(-1, 0),
                                FIXED2_LIT(0, 1), FIXED2_LIT(0, -1)};
    mobj_t *victim = NULL;
    for (size_t i = 0; i < sizeof(offsets) / sizeof(*offsets); ++i) {
        mobj_t *u = strike_target(0, fixed2_add(at, offsets[i]));
        CHECK(u);
        if (i == 0) victim = u;
    }
    AiContext *ai = rts_game_model_ai(model);
    P_AiSetFeatures(ai, AI_FEATURE_DEFENSE);
    mobj_t *strike = NULL;
    for (int tick = 0; tick < AI_THINK_INTERVAL_TICKS && !strike; ++tick) {
        run(model, 1);
        strike = pending_strike(1);
    }
    CHECK(strike && RF_HandCard(1, 0) == RF_RITE_NONE);
    /* The world tick that ran the AI decision counts toward the delay. */
    CHECK(strike->core.state_frame == 0 && strike->core.tics == 1);
    P_AiSetFeatures(ai, 0);
    int hp = victim->hp;
    run(model, 2 * RTS_TICRATE - 2);
    CHECK(victim->hp == hp);
    run(model, 1);
    CHECK(victim->hp == hp - 150 && strike->core.state_id == S_RF_STRIKE_IMPACT);
    rts_game_model_destroy(model);
    puts("PASS: an AI-cast Strike counts its decision tic and impacts on tic 60");
    return 0;
}

static int test_draw_before_strike(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t field = open_area(22, 18, 8, 6);
    CHECK(field.x >= 0);
    CHECK(spawn(MT_LC_SPIRE, 1, (ivec2_t){field.x + 5, field.y + 3}));
    int draw_tics = (RF_RITE_DRAW_MS + RTS_TICK_MS - 1) / RTS_TICK_MS;
    run(model, draw_tics);
    CHECK(RF_HandCard(1, 0) == RF_RITE_STRIKE);
    mobj_t *spire = spawn(MT_LC_SPIRE, 0, field);
    CHECK(spire && RF_HandCard(0, 0) == RF_RITE_NONE);
    uint32_t spire_id = spire->id;
    run(model, draw_tics - 2 * RTS_TICRATE);
    spire->hp = 100;
    CHECK(RF_PlayRite(1, 0, fixed3_xy(spire->core.position)));
    run(model, 2 * RTS_TICRATE - 1);
    CHECK(P_MobjById(spire_id) && RF_HandCard(0, 0) == RF_RITE_NONE);
    run(model, 1);
    CHECK(!P_MobjById(spire_id) && RF_HandCard(0, 0) != RF_RITE_NONE);
    rts_game_model_destroy(model);
    puts("PASS: a Spire deals its card before a same-tic Strike destroys it");
    return 0;
}

static int test_strike_admission(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t field = open_area(22, 18, 8, 6);
    CHECK(field.x >= 0);
    CHECK(spawn(MT_LC_SPIRE, 1, (ivec2_t){field.x + 5, field.y + 3}));
    run(model, (RF_RITE_DRAW_MS + RTS_TICK_MS - 1) / RTS_TICK_MS);
    CHECK(RF_HandCard(1, 0) == RF_RITE_STRIKE);
    size_t size = RF_UnitsSaveSize();
    void *deck = malloc(size);
    CHECK(deck);
    RF_UnitsSave(deck);
    mobjlist_t before = P_ListMobjs();
    int previous = before.count;
    P_FreeMobjList(&before);
    for (int i = 0; i < 9; ++i) {
        /* Supply the same dealt card independently to isolate cast admission. */
        CHECK(RF_UnitsLoad(deck, size) && RF_PlayRite(1, 0, fixed2_cell_center(field)));
    }
    free(deck);
    mobjlist_t after = P_ListMobjs();
    CHECK(after.count == previous + 9 && RF_HandCard(1, 0) == RF_RITE_NONE);
    P_FreeMobjList(&after);
    run(model, 2 * RTS_TICRATE + 37);
    CHECK(!pending_strike(1));
    rts_game_model_destroy(model);
    puts("PASS: nine simultaneous Strikes use nine world actors and expire");
    return 0;
}

/* The computer deploys its trucks and rigs, and plays its cards. */
static int test_ai(void) {
    RtsGameModel *model = load();
    CHECK(model);
    ivec2_t at = open_area(30, 20, 6, 4);
    mobj_t *truck = spawn(MT_SENTRY_TRUCK, 1, at), *rig = spawn(MT_CL_DRILL, 1, (ivec2_t){at.x + 3, at.y + 1});
    CHECK(truck && rig);
    mobjlist_t list = P_ListMobjs();
    RF_AiUnits(1, list.items, list.count);
    P_FreeMobjList(&list);
    CHECK(truck->type_id == MT_SENTRY && rig->type_id == MT_CL_DERRICK);
    CHECK(count_owned(1, MT_SENTRY) == 1);
    rts_game_model_destroy(model);
    puts("PASS: the computer deploys sentry trucks and drill rigs where they stop");
    return 0;
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    RTS_RUN(test_transport());
    RTS_RUN(test_deploy());
    RTS_RUN(test_phase());
    RTS_RUN(test_aircraft());
    RTS_RUN(test_support());
    RTS_RUN(test_crusher_and_mines());
    RTS_RUN(test_maintenance_before_contacts());
    RTS_RUN(test_strider());
    RTS_RUN(test_rites());
    RTS_RUN(test_pending_strike());
    RTS_RUN(test_strike_admission());
    RTS_RUN(test_ai_strike_clock());
    RTS_RUN(test_draw_before_strike());
    RTS_RUN(test_ai());
    SDL_Quit();
    return 0;
}
