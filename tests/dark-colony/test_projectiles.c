#include "t_local.h"
#include "info.h"
#include "engine.h"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

static mobj_t *spawn(int type, float x, float y, int owner) {
    mobj_t *actor = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(x,y),0), type);
    assert(actor);
    actor->owner = actor->team = owner;
    actor->allegiance = owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER;
    actor->traits &= ~MF_ATTACK;
    return actor;
}

static mobj_t *projectile(void) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (!actor->remove && (actor->traits & MF_MISSILE)) return actor;
    }
    return NULL;
}

int main(void) {
    gameinfo = &game_info;
    level = (level_t){0};
    P_FreeThinkers();
    const int launchers[] = {MT_THUNDERBOLT, MT_ATRIL};
    const int shots[] = {MT_CANNONBALL, MT_PUS_BOMB};
    for (int i = 0; i < 2; ++i) {
        mobj_t *source = spawn(launchers[i],10,10,0);
        mobj_t *target = spawn(MT_TROOPER,14,10,1);
        mobj_t *blocker = spawn(MT_TROOPER,11,10,1);
        mobj_t *ally = spawn(MT_TROOPER,14,11,0);
        mobj_t *air = spawn(MT_SCOUT,14,10,1);
        int hp = target->hp, ally_hp = ally->hp;
        mobj_t *shot = P_SpawnMissile(source,target,shots[i]);
        CHECK(shot && shot->target == source);
        CHECK(shot->core.sprite_id == (i ? SPR_ATRIL : SPR_BARR));
        CHECK(shot->core.frame == (i ? 321 : 282));
        CHECK(shot->missile.duration == 17); /* floor(4*256/60). */
        int start = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        for (int tick = 0; tick < 6 && leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE) < start + 2; ++tick) {
            P_Ticker();
        }
        CHECK(shot->missile.age == 8 && target->hp == hp && blocker->hp == 800);
        CHECK(shot->core.position.z == (17 * 630 * 4 / DC_NATIVE_SCALE) * DC_NATIVE_SCALE);
        for (int tic = 0; tic < 20 && (shot->traits & MF_MISSILE); ++tic) {
            P_Ticker();
        }
        CHECK(!(shot->traits & MF_MISSILE));
        CHECK(target->hp == hp - 187); /* Lands in cell 13: 75% of 250. */
        CHECK(ally->hp == ally_hp - 31); /* 50% at quarter friendly damage. */
        CHECK(blocker->hp == 675 && air->hp == air->max_hp);
        CHECK(shot->core.position.z == 0 && shot->core.tics > 0);
        for (int tic = 0; tic < 120; ++tic) P_Ticker();
        CHECK(target->hp == hp - 187);
        P_FreeThinkers();
    }
    mobj_t *source = spawn(MT_MOBILE_TOWER,10,10,0);
    mobj_t *target = spawn(MT_TROOPER,14,10,1);
    mobj_t *blocker = spawn(MT_TROOPER,12,10,1);
    CHECK(P_SpawnMissile(source,target,MT_TOWER_ROCKET));
    for (int tic = 0; tic < 45; ++tic) P_Ticker();
    CHECK(blocker->hp == 700 && target->hp == 800);
    CHECK(P_SpawnMissile(source,target,MT_XENO_BOLT));
    P_RemoveMobj(target); P_RemoveMobj(blocker); P_RemoveMobj(source);
    for (int tic = 0; tic < 100; ++tic) P_Ticker();
    CHECK(!projectile());
    P_FreeThinkers();

    // a buried mine with no detector coverage cannot absorb the shot
    source = spawn(MT_XENO_TOWER, 10, 10, 0);
    target = spawn(MT_TROOPER,    14, 10, 1);
    blocker = spawn(MT_HUMAN_MINE, 12, 10, 1);
    CHECK(!P_Detectors(blocker) && P_SpawnMissile(source, target, MT_XENO_BOLT));
    for (int tic = 0; tic < 45; ++tic) {
        P_Ticker();
    }
    CHECK(blocker->hp == blocker->max_hp && target->hp < target->max_hp);
    P_FreeThinkers();

    // LunaTek is tested at impact, including shots already in flight
    source = spawn(MT_XENO_TOWER, 10, 10, 0);
    target = spawn(MT_TROOPER,    13, 10, 0);
    for (int confused = 0; confused < 2; ++confused) {
        mobj_t *shot = P_SpawnMissile(source, target, MT_XENO_BOLT);
        assert(shot);
        source->special.confused = confused;
        for (int tic = 0; tic < 100 && !shot->remove && (shot->traits & MF_MISSILE); ++tic) {
            P_Ticker();
        }
        CHECK(confused ? target->hp < 800 : target->hp == 800);
    }
    P_FreeThinkers();

    source = spawn(MT_TROOPER,10,10,0);
    target = spawn(MT_TROOPER,20,10,1);
    source->traits |= MF_ATTACK;
    source->attack.target = target;
    CHECK(!P_Attack(source) && target->hp == target->max_hp);
    P_FreeThinkers();

    const int mobile[] = {MT_TURRET_CARRIER,MT_XENOWORT,MT_SENTINEL,MT_SLOM};
    const int deployed[] = {MT_MOBILE_TOWER,MT_XENO_TOWER,MT_HUMAN_MINE,MT_ALIEN_MINE};
    for (int i = 0; i < 4; ++i) {
        mobj_t *unit = spawn(mobile[i],10,10,0);
        uint32_t id = unit->id;
        unit->hp = 700;
        unit->traits |= MF_SELECTED;
        ticcmd_t command = {.order=TC_DEPLOY,.count=1,.units={id}};
        G_RunTiccmd(0,&command);
        CHECK(!(unit->traits & MF_MOBILE));
        CHECK(!P_Deploy(unit));
        for (int tic = 0; tic < 140; ++tic) P_Ticker();
        CHECK(unit->type_id == deployed[i] && unit->id == id);
        CHECK(unit->hp == 700 && (unit->traits & MF_SELECTED));
        CHECK(unit->traits & (i < 2 ? MF_TURRET : MF_LANDMINE));
        CHECK(!P_MoveUnitTo(&level,unit,FIXED2_LIT(12,10)));
        if (i < 2) {
            target = spawn(MT_TROOPER,12,10,1);
            for (int tic = 0; tic < 25; ++tic) P_Ticker();
            CHECK(target->hp < target->max_hp);
        }
        P_FreeThinkers();
    }
    mobj_t *mine = spawn(MT_HUMAN_MINE,10.5f,10.5f,0);
    mine->traits |= MF_ATTACK;
    mobj_t *friendly = spawn(MT_TROOPER,11.25f,10.5f,0);
    spawn(MT_SCOUT,11.25f,10.5f,1);
    for (int tic = 0; tic < 20; ++tic) P_Ticker();
    CHECK(mine->hp == 800 && !projectile());
    P_RemoveMobj(friendly);
    for (int charge = 0; charge < 3; ++charge) {
        target = spawn(MT_TROOPER,11.25f,10.5f,1);
        mine->attack.cooldown_left_ms = 0;
        for (int tic = 0; tic < 8; ++tic) P_Ticker();
        CHECK(target->hp == 0);
        if (charge < 2) CHECK(mine->hp == 495 - charge * 305);
    }
    bool live_mine = false;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th=th->next) {
        mobj_t *unit=(mobj_t *)th;
        if (!unit->remove && unit->type_id == MT_HUMAN_MINE) live_mine=true;
    }
    CHECK(!live_mine);
    P_FreeThinkers();
    puts("PASS: native artillery, rocket collision, turret deployment, and three-charge mines");
    return 0;
}
