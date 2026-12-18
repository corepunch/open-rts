#include "t_local.h"
#include "info.h"
#include "dark-colony.h"
#include "gamestat.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); return 1; } } while (0)

static mobj_t *spawn(int type, int x, int y, int owner) {
    mobj_t *actor = P_SpawnMobj((fixed3_t){x*FIXED_ONE+FIXED_ONE/2,y*FIXED_ONE+FIXED_ONE/2,0},type);
    assert(actor);
    actor->owner = actor->team = owner;
    actor->allegiance = owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER;
    actor->traits &= ~MF_ATTACK;
    return actor;
}

static void secondary(int type, int button, int field_type) {
    P_FreeThinkers();
    memset(level.upgrades, 0, sizeof(level.upgrades));
    level.blocked = calloc((size_t)level.width * level.height, 1);
    assert(level.blocked);
    level.blocked[L_Index(&level, 14, 14)] = 1;
    mobj_t *caster = spawn(type,       10, 10, 0);
    mobj_t *victim = spawn(MT_TROOPER, 15, 15, 1);
    caster->traits        |= MF_ATTACK;
    caster->ability_charge = 255;
    ticcmd_t cmd = {.order = TC_SPELL, .count = 1, .units = {caster->id}, .target = button, .position = fixed3_from_fixed2(FIXED2_LIT(15.5, 15.5), 0)};
    G_RunTiccmd(0, &cmd);
    assert(!caster->special.bombard);
    level.upgrades[caster->native_type_id][0].weapon = 2;
    G_RunTiccmd(0, &cmd);
    assert(caster->special.bombard);
    DC_TickSupport(1);
    assert(!caster->special.bombard && !caster->ability_charge);
    mobj_t *shot = (mobj_t *)thinkercap.prev;
    assert(shot->type_id == MT_CANNONBALL);
    P_ExplodeMissile(shot);
    mobj_t *field = (mobj_t *)thinkercap.prev;
    assert(field->type_id == field_type);
    DC_TickSupport(2);
    assert(victim->hp < victim->max_hp && level.blocked[L_Index(&level, 16, 16)] == 2);
    for (int tick = 3; tick <= 214; ++tick) {
        DC_TickSupport(tick);
    }
    assert(field->remove && level.blocked[L_Index(&level, 16, 16)] == 0 && level.blocked[L_Index(&level, 14, 14)] == 1);
    free(level.blocked);
    level.blocked = NULL;
    P_FreeThinkers();
}

int main(void) {
    G_InitGame();
    level = (level_t){.width=40,.height=40};
    P_InitThinkers();
    const int healers[] = {MT_MEDI_CRAFT,MT_ZISP};
    for (int i = 0; i < 2; ++i) {
        mobj_t *healer = spawn(healers[i],10,10,0);
        mobj_t *air = spawn(MT_SCOUT,11,10,0);
        mobj_t *ground = spawn(MT_TROOPER,11,10,0);
        mobj_t *enemy = spawn(MT_TROOPER,10,10,1);
        air->hp = ground->hp = enemy->hp = 700;
        CHECK(healer->ability_charge == 64);
        DC_TickSupport(1);
        CHECK(air->hp == 718 && ground->hp == 700 && enemy->hp == 700);
        CHECK(healer->ability_charge == 0 && healer->repair_wait == 50);
        for (int tick=2; tick<128; ++tick) DC_TickSupport(tick);
        CHECK(air->hp == 718 && healer->ability_charge == 3);
        DC_TickSupport(128);
        CHECK(air->hp == 736 && healer->ability_charge == 0);
        air->hp = air->max_hp;
        ground->hp = ground->max_hp-5;
        healer->repair_wait=0; healer->ability_charge=4;
        DC_TickSupport(129);
        CHECK(ground->hp == ground->max_hp && healer->ability_charge == 0);
        P_FreeThinkers();
    }
    CHECK(P_InitSight());
    mobj_t *trooper=spawn(MT_TROOPER,10,10,0);
    mobj_t *mine=spawn(MT_HUMAN_MINE,12,10,1);
    P_UpdateSight();
    CHECK(!P_VisibleTo(trooper,mine));
    mobj_t *detector=spawn(MT_SENTINEL,11,10,0);
    P_UpdateSight();
    CHECK(P_VisibleTo(trooper,mine));
    P_RemoveMobj(detector);
    P_UpdateSight();
    CHECK(!P_VisibleTo(trooper,mine));
    free(level.sight.cells); level.sight.cells=NULL;
    P_FreeThinkers();
    mobj_t *source=spawn(MT_THUNDERBOLT,10,10,0);
    mobj_t *target=spawn(MT_TROOPER,14,12,1);
    mobj_t *shot=P_SpawnMissile(source,target,MT_CANNONBALL);
    CHECK(shot && shot->core.momentum.x == 54*256 && shot->core.momentum.y == 25*256);
    CHECK(shot->missile.duration == 18 && shot->core.angle == (angle_t)18<<24);
    /* The native probability buckets leave six byte values at (+2,+2). */
    bool residual = false;
    for (int seed = 0; seed < 256; ++seed) {
        uint8_t index = seed;
        if ((M_DC_Random(&index) & 255) < 250) continue;
        mobj_t expected = *shot;
        DC_AimMissile(&expected, fixed3_add(target->core.position,
                     (fixed3_t){2*FIXED_ONE,2*FIXED_ONE,0}));
        level.random_index = seed;
        DC_ScatterMissile(shot,target->core.position);
        CHECK(shot->core.angle == expected.core.angle && shot->missile.duration == expected.missile.duration);
        CHECK(shot->core.momentum.x == expected.core.momentum.x && shot->core.momentum.y == expected.core.momentum.y);
        residual = true;
    }
    CHECK(residual);
    shot->core.position=target->core.position;
    A_Explode(shot);
    CHECK(target->hp==550);
    P_FreeThinkers();
    /* Every research family must alter combat, not just the purchased icon. */
    const int research_units[] = {MT_TROOPER,MT_GREY,MT_REAPER,MT_SY_DEMON,MT_CYBORG,MT_GORREM};
    const int damages[][3] = {{100,125,150},{100,125,150},{100,125,150},
                             {100,125,150},{200,250,250},{200,250,300}};
    for (unsigned i = 0; i < sizeof(research_units) / sizeof(*research_units); ++i)
        for (int tier = 0; tier < 3; ++tier) {
            mobj_t *attacker = spawn(research_units[i],10,10,0);
            mobj_t *victim = spawn(research_units[i],11,10,1);
            attacker->traits |= MF_ATTACK;
            attacker->attack.target = victim;
            level.upgrades[attacker->native_type_id][0].weapon = tier;
            level.upgrades[victim->native_type_id][1].armor = tier;
            /* Each race's own time of day, which carries no 3/4 penalty. */
            level.daylight.phase =
                dc_gamestat_units[attacker->native_type_id].values[GAMESTAT_UNIT_RACE];
            CHECK(P_Attack(attacker));
            int hit = damages[i][tier] * (i < 4 ? 25 : 50) / 100;
            CHECK(victim->hp == victim->max_hp - hit * victim->info->defense[tier] / 256);
            CHECK(level.upgrades[victim->native_type_id][1].weapon == 0);
            P_FreeThinkers();
            memset(level.upgrades,0,sizeof(level.upgrades));
        }
    level.daylight.phase = 0;
    /* DC.EXE 0x43ecbd: humans hit for 3/4 at night, aliens by day. */
    const struct { int type, phase, damage; } daylight[] = {
        {MT_TROOPER,0,100},{MT_TROOPER,1,75},{MT_GREY,0,75},{MT_GREY,1,100}};
    for (unsigned i = 0; i < sizeof(daylight) / sizeof(*daylight); ++i) {
        mobj_t *attacker = spawn(daylight[i].type,10,10,0);
        mobj_t *victim = spawn(MT_TROOPER,11,10,1);
        attacker->traits |= MF_ATTACK;
        attacker->attack.target = victim;
        level.daylight.phase = daylight[i].phase;
        CHECK(DC_DaylightDamage(attacker,100) == daylight[i].damage);
        CHECK(P_Attack(attacker));
        CHECK(victim->hp == victim->max_hp - 25 * daylight[i].damage / 100);
        P_FreeThinkers();
    }
    level.daylight.phase = 0;
    CHECK(DC_LoadWeapons(&level,"data/DCOLONY"));
    source=spawn(MT_THUNDERBOLT,10,10,0);
    target=spawn(MT_TROOPER,10,8,1);
    source->core.angle=ANG270;
    shot=DC_FireMissiles(source,target,MT_CANNONBALL);
    CHECK(shot && shot->missile.wait==8);
    CHECK(shot->core.position.x==source->core.position.x);
    CHECK(shot->core.position.y==source->core.position.y+19*2048);
    fixed3_t origin=shot->core.position;
    for (int tick=0; tick<16; ++tick) P_Ticker();
    CHECK(shot->missile.age==0 && shot->core.position.x==origin.x && shot->core.position.y==origin.y);
    for (int tick=0; tick<2; ++tick) P_Ticker();
    CHECK(shot->missile.age==1);
    P_FreeThinkers();
    DC_FreeWeapons(&level);
    const int artillery[]={MT_THUNDERBOLT,MT_ATRIL};
    for (int i=0; i<2; ++i) {
        source=spawn(artillery[i],10,10,0);
        target=spawn(MT_TROOPER,25,10,1);
        source->traits |= MF_ATTACK;
        source->attack.target=target;
        CHECK(!P_Attack(source));
        level.upgrades[source->native_type_id][0].weapon=2;
        CHECK(P_Attack(source));
        CHECK(source->attack.cooldown_left_ms==(i ? 150 : 75)*66);
        P_FreeThinkers();
    }
    source=spawn(MT_SCOUT,10,10,0);
    target=spawn(MT_TROOPER,11,10,1);
    level.upgrades[5][0].weapon=2;
    shot=P_SpawnMissile(source,target,MT_SCOUT_BOMB);
    CHECK(shot->missile.damage==150 && shot->core.state_id==S_SPIKE_BULLET1);
    level.upgrades[0][1].armor=1;
    CHECK(DC_DefendedDamage(target,187)==149);
    level.upgrades[0][1].armor=2;
    CHECK(DC_DefendedDamage(target,187)==124);
    mobj_t *infantry = spawn(MT_TROOPER,11,11,0);
    infantry->traits |= MF_ATTACK;
    infantry->attack.target = target;
    int hp = target->hp;
    CHECK(P_Attack(infantry));
    CHECK(target->hp == hp - 25 * 170 / 256);
    /* A projectile cannot reserve the ground layer or hide its occupant. */
    mobj_t *empty_shot = P_SpawnMobj((fixed3_t){12*FIXED_ONE,12*FIXED_ONE,0},MT_SCOUT_BOMB);
    CHECK(empty_shot && !DC_Occupant((ivec2_t){12,12},false,false));
    P_FreeThinkers();
    mobj_t *commander = spawn(MT_HUMAN_COMMANDER, 12, 12, 0);
    mobj_t *soldier   = spawn(MT_TROOPER,         12, 13, 0);
    mobj_t *opponent  = spawn(MT_GREY,            13, 12, 1);
    CHECK(commander->info->attack.range == FIXED_FROM_INT(6) && commander->info->attack.damage == 160);
    CHECK(P_Deploy(commander) && commander->ability_charge == 0);
    CHECK(soldier->special.inspired >= 20 && soldier->special.inspired <= 35);
    CHECK(DC_ImpactDamage(soldier, 100) == 129 && !opponent->special.inspired);
    CHECK(!P_Deploy(commander));
    DC_TickSupport(32);
    CHECK(commander->ability_charge == 1);
    for (int i = 33; i <= 67; ++i) {
        DC_TickSupport(i);
    }
    CHECK(DC_ImpactDamage(soldier, 100) == 100);
    mobj_t *scout = spawn(MT_CYBORG, 15, 15, 0);
    CHECK(P_Deploy(scout) && (scout->traits & MF_CLOAKED) && !(scout->traits & MF_ATTACK));
    CHECK(P_Deploy(scout) && !(scout->traits & MF_CLOAKED) && (scout->traits & MF_ATTACK));
    P_FreeThinkers();
    mobj_t *gun = spawn(MT_THUNDERBOLT, 12, 12, 0);
    gun->traits |= MF_ATTACK;
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_ATTACK_GROUND, .count = 1, .units = {gun->id}, .position = fixed3_from_fixed2(FIXED2_LIT(14.5, 12.5), 0)});
    CHECK(gun->special.bombard);
    DC_TickSupport(1);
    CHECK(gun->attack.cooldown_left_ms > 0 && ((mobj_t *)thinkercap.prev)->type_id == MT_CANNONBALL);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_STOP, .count = 1, .units = {gun->id}});
    CHECK(!gun->special.bombard);
    P_FreeThinkers();
    scout    = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(12.5, 12.5), 0), MT_CYBORG);
    opponent = spawn(MT_GREY, 14, 12, 1);
    CHECK(scout && (scout->traits & MF_ATTACK));
    scout->attack.target = opponent;
    level.daylight.phase = 0;
    for (int i = 0; i < RTS_TICRATE && opponent->hp == opponent->max_hp; ++i) {
        P_Ticker();
    }
    CHECK(scout->core.state_id == S_SARG_ATK1 && opponent->hp == opponent->max_hp - 200);
    secondary(MT_CYBORG, 144, MT_NAPALM);
    secondary(MT_GORREM, 145, MT_DISEASE);
    commander = spawn(MT_HUMAN_COMMANDER, 12, 12, 0);
    commander->native_type_id = 72;
    commander->ability_charge = 255;
    commander->traits |= MF_ATTACK;
    ticcmd_t call = {.order = TC_SPELL, .count = 1, .units = {commander->id}, .target = 197, .position = fixed3_from_fixed2(FIXED2_LIT(14.5, 14.5), 0)};
    G_RunTiccmd(0, &call);
    DC_TickSupport(1);
    mobj_t *signal = (mobj_t *)thinkercap.prev;
    CHECK(signal->type_id == MT_CANNONBALL);
    P_ExplodeMissile(signal);
    mobj_t *ship = (mobj_t *)thinkercap.prev;
    CHECK(ship->type_id == MT_DROPSHIP && ship->drop.payload_count == 3 && ship->drop.payload[0].count == 2);
    P_FreeThinkers();
    commander = spawn(MT_GRAY_COMMANDER, 12, 12, 0);
    commander->native_type_id = 74;
    commander->ability_charge = 255;
    commander->traits |= MF_ATTACK;
    opponent = spawn(MT_TROOPER, 14, 14, 1);
    call.target   = 198;
    call.units[0] = commander->id;
    G_RunTiccmd(0, &call);
    DC_TickSupport(1);
    signal = (mobj_t *)thinkercap.prev;
    CHECK(signal->type_id == MT_CANNONBALL);
    P_ExplodeMissile(signal);
    ship = (mobj_t *)thinkercap.prev;
    CHECK(!opponent->remove && ship->type_id == MT_DROPSHIP && ship->drop.payload_count == 1);
    uint32_t passenger = opponent->id;
    uint32_t leader    = commander->id;
    for (int i = 0; i < 10 * RTS_TICRATE; ++i) {
        P_Ticker();
    }
    CHECK(!P_MobjById(passenger) && P_MobjById(leader));
    P_FreeThinkers();
    puts("PASS: healer priority/recharge/caps, detector concealment, quantized launch and reserved blast cells");
    return 0;
}
