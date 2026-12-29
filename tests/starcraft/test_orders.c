#include "t_local.h"
#include "sc_local.h"
#define CHECK(c) RTS_CHECK(c,"StarCraft orders",#c)
static mobj_t *spawn(int type, fixed2_t at, int owner) {
    mobj_t *u=P_SpawnMobj(fixed3_from_fixed2(at,0),type);
    if(u){u->owner=u->team=owner;u->allegiance=owner?ALLEGIANCE_ENEMY:ALLEGIANCE_PLAYER;}
    return u;
}
static void tick(int n){while(n--)P_Ticker();}
static void order(mobj_t *u,ticorder_t kind,fixed2_t at,mobj_t *target) {
    ticcmd_t cmd={.order=kind,.count=1,.units={u->id},.target=target?target->id:0,
        .position=fixed3_from_fixed2(at,0)};
    if(kind==TC_PATH)cmd.path=(waypoints_t){.count=1,.mode=WP_BACKTRACK,.points={fixed2_cell(at)}};
    G_RunTiccmd(u->owner,&cmd);
}
static void reset(void) {
    P_FreeThinkers();P_InitThinkers();
    memset(level.cell_solid,0,1024);
    level.player_resources[0][0]=level.player_resources[0][1]=1000;
}
static int combat_orders(void) {
    reset();
    mobj_t *marine=spawn(MT_MARINE,FIXED2_LIT(6.5,6.5),0);
    mobj_t *enemy=spawn(MT_MARINE,FIXED2_LIT(9.5,6.5),1);
    CHECK(marine&&enemy);
    order(enemy,TC_STAND_GROUND,(fixed2_t){0},NULL);
    order(marine,TC_STAND_GROUND,(fixed2_t){0},NULL);
    order(marine,TC_MOVE,FIXED2_LIT(-2,-2),NULL);
    CHECK(marine->sc.flags&SC_HOLD); /* A rejected order preserves Hold. */
    fixed3_t start=marine->core.position;
    tick(20);
    CHECK(enemy->hp<enemy->max_hp);
    CHECK(marine->core.position.x==start.x&&marine->core.position.y==start.y);
    enemy->core.position=fixed3_from_fixed2(FIXED2_LIT(19.5,6.5),0);
    tick(30);
    CHECK(!P_HasMoveOrder(marine)&&marine->core.position.x==start.x);
    order(marine,TC_MOVE,FIXED2_LIT(6.5,20.5),NULL);
    CHECK(!(marine->sc.flags&SC_HOLD)&&marine->move_only);
    P_DamageMobj(marine,enemy,1);tick(10);
    CHECK(!marine->attack.target&&marine->movement.goal.y==FIXED_LIT(20.5));
    order(marine,TC_STOP,(fixed2_t){0},NULL);
    CHECK(!marine->move_only&&!P_HasMoveOrder(marine));
    order(marine,TC_ORDER,FIXED2_LIT(6.5,20.5),NULL);
    P_DamageMobj(marine,enemy,1);
    CHECK(marine->move_only&&!marine->attack.target);

    reset();
    marine=spawn(MT_MARINE,FIXED2_LIT(4.5,6.5),0);
    enemy=spawn(MT_MARINE,FIXED2_LIT(10.5,6.5),1);
    enemy->traits&=~MF_ATTACK;enemy->hp=1;
    uint32_t enemy_id=enemy->id;
    order(marine,TC_ATTACK,FIXED2_LIT(20.5,6.5),NULL);
    CHECK(marine->waypoints.count==1&&marine->waypoints.mode==WP_ONCE);
    bool fought=false;
    for(int i=0;i<600&&marine->waypoints.count;i++){
        tick(1);enemy=P_MobjById(enemy_id);fought|=!enemy||enemy->hp<=0;
    }
    CHECK(fought&&!marine->waypoints.count&&marine->movement.order_arrived);
    CHECK(fixed2_near(fixed3_xy(marine->core.position),FIXED2_LIT(20.5,6.5),FIXED_LIT(0.1)));

    reset();
    marine=spawn(MT_MARINE,FIXED2_LIT(4.5,6.5),0);
    order(marine,TC_PATH,FIXED2_LIT(12.5,6.5),NULL);
    bool returning=false,again=false;
    for(int i=0;i<600&&!again;i++) {
        tick(1);returning|=marine->waypoints.current==1;
        again=returning&&marine->waypoints.current==0;
    }
    CHECK(returning&&again&&marine->waypoints.count==2);
    enemy=spawn(MT_MARINE,fixed2_add(fixed3_xy(marine->core.position),FIXED2_LIT(2,0)),1);
    enemy->traits&=~MF_ATTACK;
    marine->attack.target=enemy;
    enemy->core.position=fixed3_from_fixed2(FIXED2_LIT(18.5,12.5),0);
    tick(2);CHECK(marine->attack.target==enemy&&marine->waypoints.count==2);
    /* A ground patrol lets an air target go instead of leaving its route. */
    enemy->traits|=MF_FLY;
    tick(2);CHECK(!marine->attack.target&&marine->waypoints.count==2);
    order(marine,TC_STOP,(fixed2_t){0},NULL);CHECK(!marine->waypoints.count);
    mobj_t *scout=spawn(MT_OVERLORD,FIXED2_LIT(4.5,20.5),0);
    order(scout,TC_PATH,FIXED2_LIT(5.5,20.5),NULL);
    for(int i=0;i<600&&scout->waypoints.current==0;i++)tick(1);
    CHECK(scout->waypoints.current==1); /* An unarmed flyer can patrol. */
    return 0;
}
static int repairs(void) {
    reset();
    mobj_t *scv=spawn(MT_SCV,FIXED2_LIT(5.5,5.5),0);
    mobj_t *vulture=spawn(MT_VULTURE,FIXED2_LIT(6.5,5.5),0);
    CHECK(scv&&vulture);
    vulture->hp=40;
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);
    CHECK(scv->sc.order.kind==SC_ORDER_REPAIR);
    sc_repair_ticker(scv,1);
    /* 80 HP, 450 native frames: rate 41/256; first debit is 1 mineral. */
    CHECK(vulture->hp==41&&vulture->sc.wound==215);
    CHECK(level.player_resources[0][0]==999&&level.player_resources[0][1]==1000);
    for(int i=0;i<400&&scv->sc.order.kind;i++)tick(1);
    CHECK(vulture->hp==80&&!vulture->sc.wound&&!scv->sc.order.kind);
    CHECK(level.player_resources[0][0]==987);
    vulture->hp=50;level.player_resources[0][0]=0;
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);tick(2);
    CHECK(vulture->hp==50&&!scv->sc.order.kind);
    level.player_resources[0][0]=1000;
    mobj_t *marine=spawn(MT_MARINE,FIXED2_LIT(6.5,7.5),0);marine->hp=10;
    mobj_t *dragoon=spawn(MT_DRAGOON,FIXED2_LIT(6.5,9.5),0);dragoon->hp=10;
    order(scv,TC_REPAIR,(fixed2_t){0},marine);CHECK(!scv->sc.order.kind);
    order(scv,TC_REPAIR,(fixed2_t){0},dragoon);CHECK(!scv->sc.order.kind);
    order(scv,TC_REPAIR,(fixed2_t){0},scv);CHECK(!scv->sc.order.kind);
    mobj_t *unfinished=spawn(MT_BARRACKS,FIXED2_LIT(10.5,10.5),0);
    CHECK(unfinished);
    unfinished->production=calloc(1,sizeof(*unfinished->production));CHECK(unfinished->production);
    *unfinished->production=(production_t){.actor_id=MT_BARRACKS,
        .product_class=RTS_PRODUCT_BUILDING,.product_type=MT_BARRACKS,
        .queue_count=1,.time_ms=1000,.time_left_ms=500,.placed=true};
    unfinished->hp=unfinished->max_hp/2;
    order(scv,TC_REPAIR,(fixed2_t){0},unfinished);CHECK(!scv->sc.order.kind);
    P_FreeMobjProduction(unfinished);
    vulture->hp=50;vulture->sc.timers[SC_TIMER_STASIS]=10;
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);CHECK(!scv->sc.order.kind);
    vulture->sc.timers[SC_TIMER_STASIS]=0;
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);CHECK(scv->sc.order.kind==SC_ORDER_REPAIR);
    vulture->sc.timers[SC_TIMER_STASIS]=10;
    int stasis_hp=vulture->hp;
    sc_repair_ticker(scv,1);
    CHECK(!scv->sc.order.kind&&vulture->hp==stasis_hp);
    vulture->sc.timers[SC_TIMER_STASIS]=0;
    vulture->owner=vulture->team=1;vulture->allegiance=ALLEGIANCE_ENEMY;
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);CHECK(!scv->sc.order.kind);
    vulture->owner=vulture->team=0;vulture->allegiance=ALLEGIANCE_PLAYER;
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);
    order(scv,TC_MOVE,FIXED2_LIT(4.5,15.5),NULL);CHECK(!scv->sc.order.kind);
    int hp=vulture->hp;tick(10);CHECK(vulture->hp==hp);
    vulture->owner=1; /* Friendly Terran units can be repaired at our expense. */
    order(scv,TC_REPAIR,(fixed2_t){0},vulture);
    CHECK(scv->sc.order.kind==SC_ORDER_REPAIR);
    order(scv,TC_STOP,(fixed2_t){0},NULL);

    reset();
    scv=spawn(MT_SCV,FIXED2_LIT(3.5,5.5),0);
    mobj_t *bunker=spawn(MT_BUNKER,FIXED2_LIT(12.5,6),0);bunker->hp=320;
    P_SyncBuildingBlocking();
    order(scv,TC_ORDER,fixed3_xy(bunker->core.position),bunker);
    CHECK(scv->sc.order.kind==SC_ORDER_REPAIR);
    for(int i=0;i<900&&scv->sc.order.kind;i++)tick(1);
    CHECK(bunker->hp==bunker->max_hp&&!(scv->sc.flags&SC_LOADED));
    mobj_t *wraith=spawn(MT_WRAITH,fixed2_add(fixed3_xy(scv->core.position),(fixed2_t){0,SC_PIXELS(30)}),0);
    wraith->hp=100;
    order(scv,TC_REPAIR,(fixed2_t){0},wraith);sc_repair_ticker(scv,1);
    CHECK(wraith->hp>100&&level.player_resources[0][1]==999);
    mobj_t *second=spawn(MT_SCV,fixed2_add(fixed3_xy(wraith->core.position),FIXED2_LIT(1,0)),0);
    order(second,TC_REPAIR,(fixed2_t){0},wraith);
    int raw=wraith->hp*256-wraith->sc.wound;
    sc_repair_ticker(scv,1);sc_repair_ticker(second,1);
    CHECK(wraith->hp*256-wraith->sc.wound==raw+62); /* Two 31/256 repairs. */
    P_RemoveMobj(wraith);tick(1);CHECK(!scv->sc.order.kind&&!P_HasMoveOrder(scv));
    return 0;
}
static int repair_bounds(void) {
    reset();
    mobj_t *scv=spawn(MT_SCV,FIXED2_LIT(5,5),0);
    mobj_t *vulture=spawn(MT_VULTURE,fixed2_add(FIXED2_LIT(5,5),(fixed2_t){SC_PIXELS(33),0}),0);
    CHECK(sc_unit_distance(scv,vulture)==5);
    vulture->hp=40;order(scv,TC_REPAIR,(fixed2_t){0},vulture);
    sc_repair_ticker(scv,1);CHECK(vulture->hp==41);
    vulture->core.position.x+=SC_PIXELS(1);
    CHECK(sc_unit_distance(scv,vulture)==6);
    int raw=vulture->hp*256-vulture->sc.wound;
    sc_repair_ticker(scv,1);CHECK(vulture->hp*256-vulture->sc.wound==raw);
    scv->core.position=fixed3_from_fixed2(FIXED2_LIT(5,5),0);
    vulture->core.position=fixed3_from_fixed2(FIXED2_LIT(6,6),0);
    CHECK(sc_unit_distance(scv,vulture)==5); /* Native rounding of gaps (4,4). */
    vulture->core.position=fixed3_from_fixed2(fixed2_add(FIXED2_LIT(6,6),(fixed2_t){SC_PIXELS(1),SC_PIXELS(1)}),0);
    CHECK(sc_unit_distance(scv,vulture)==6);
    /* A deep placement margin must not leave the SCV stranded at a tile edge. */
    reset();scv=spawn(MT_SCV,FIXED2_LIT(3,6),0);
    mobj_t *bay=spawn(MT_ENGINEERING_BAY,FIXED2_LIT(12,6.5),0);bay->hp=800;
    P_SyncBuildingBlocking();order(scv,TC_REPAIR,(fixed2_t){0},bay);
    for(int i=0;i<1600&&scv->sc.order.kind;i++)tick(1);
    CHECK(bay->hp==bay->max_hp&&sc_unit_distance(scv,bay)<=5);
    return 0;
}
static int follow_and_flight(void) {
    reset();
    mobj_t *a=spawn(MT_MARINE,FIXED2_LIT(4,4),0),*b=spawn(MT_MARINE,FIXED2_LIT(12,4),0);
    order(a,TC_ORDER,fixed3_xy(b->core.position),b);
    CHECK(a->sc.order.kind==SC_ORDER_FOLLOW);
    tick(200);CHECK(a->sc.order.kind==SC_ORDER_FOLLOW&&!P_HasMoveOrder(a)&&sc_unit_distance(a,b)<=96);
    order(b,TC_MOVE,FIXED2_LIT(22,4),NULL);
    tick(250);CHECK(sc_unit_distance(a,b)<=96&&a->core.position.x>FIXED_FROM_INT(12));
    order(a,TC_STOP,(fixed2_t){0},NULL);CHECK(!a->sc.order.kind);
    order(a,TC_MOVE,fixed3_xy(b->core.position),b);CHECK(a->sc.order.kind==SC_ORDER_FOLLOW);
    P_RemoveMobj(b);tick(1);CHECK(!a->sc.order.kind&&!P_HasMoveOrder(a));

    reset();mobj_t *hall=spawn(MT_COMMAND_CENTER,P_BuildingPosition(MT_COMMAND_CENTER,(ivec2_t){4,4}),0);
    P_SyncBuildingBlocking();CHECK(!L_IsWalkable(&level,4,4));
    const StaticProductDefinition *scv=G_ModelProductByUIId(NULL,MT_SCV);
    CHECK(G_QueueProduct(hall,scv));order(hall,TC_LIFT,(fixed2_t){0},NULL);
    CHECK(!(hall->traits&MF_FLY));sc_cancel_production(hall,-1);
    mobj_t *hauler=spawn(MT_SCV,FIXED2_LIT(3.5,4.5),0);hauler->harvest.cargo=8;
    order(hauler,TC_RETURN_GOODS,(fixed2_t){0},hall);
    CHECK(hauler->harvest.base==hall);
    order(hall,TC_LIFT,(fixed2_t){0},NULL);
    CHECK((hall->traits&(MF_MOBILE|MF_FLY))==(MF_MOBILE|MF_FLY));
    CHECK(!(hall->traits&MF_RESOURCE_BASE)&&L_IsWalkable(&level,4,4)&&!G_QueueProduct(hall,scv));
    tick(100);CHECK(!hall->sc.order.kind&&hall->core.position.z==SC_PIXELS(42));
    CHECK(hauler->harvest.cargo==8);
    level.blocked[L_Index(&level,14,4)]=1;
    order(hall,TC_LAND,FIXED2_LIT(14,4),NULL);CHECK(!hall->sc.order.kind);
    level.blocked[L_Index(&level,14,4)]=0;
    order(hall,TC_LAND,FIXED2_LIT(14,4),NULL);
    CHECK(hall->sc.order.kind==SC_ORDER_LAND);
    for(int i=0;i<1200&&(hall->traits&MF_FLY);i++)tick(1);
    CHECK(!(hall->traits&(MF_FLY|MF_MOBILE))&&hall->core.position.z==0);
    CHECK((hall->traits&MF_RESOURCE_BASE)&&!L_IsWalkable(&level,14,4)&&L_IsWalkable(&level,4,4));
    CHECK(G_QueueProduct(hall,scv));sc_cancel_production(hall,-1);
    for(int i=0;i<1000&&hauler->harvest.cargo;i++)tick(1);
    CHECK(!hauler->harvest.cargo);

    reset();mobj_t *factory=spawn(MT_FACTORY,P_BuildingPosition(MT_FACTORY,(ivec2_t){4,4}),0);
    P_SyncBuildingBlocking();mobj_t *shop=sc_attach_addon(factory,MT_MACHINE_SHOP);CHECK(shop);
    order(factory,TC_LIFT,(fixed2_t){0},NULL);tick(100);
    CHECK(!shop->sc.parent&&!factory->sc.addon&&shop->owner==11);
    factory->owner=factory->team=1; factory->allegiance=ALLEGIANCE_ENEMY;
    order(factory,TC_LAND,FIXED2_LIT(4,4),NULL);tick(100);
    CHECK(!(factory->traits&MF_FLY)&&sc_addon_of(factory)==shop&&shop->owner==factory->owner&&
          shop->sc.sprite_owner==1);
    /* A unit entering the site during travel prevents landing. */
    order(factory,TC_LIFT,(fixed2_t){0},NULL);tick(100);
    order(factory,TC_LAND,FIXED2_LIT(14,4),NULL);
    spawn(MT_SCV,FIXED2_LIT(14.5,4.5),0);tick(1000);
    CHECK((factory->traits&MF_FLY)&&!factory->sc.order.kind);
    return 0;
}
static int cargo(void) {
    reset();
    mobj_t *scv=spawn(MT_SCV,FIXED2_LIT(12.5,8.5),0);
    mobj_t *hall=spawn(MT_COMMAND_CENTER,FIXED2_LIT(6,6.5),0);
    CHECK(scv&&hall);P_SyncBuildingBlocking();
    mobj_t *far_hall=spawn(MT_COMMAND_CENTER,FIXED2_LIT(24,20.5),0);P_SyncBuildingBlocking();
    scv->harvest.cargo=8;
    order(scv,TC_ORDER,fixed3_xy(far_hall->core.position),far_hall);
    CHECK(scv->harvest.base==far_hall);
    scv->harvest.cargo=8;scv->harvest.resource_type=1;
    order(scv,TC_STOP,(fixed2_t){0},NULL);CHECK(scv->harvest.target==-1);
    order(scv,TC_RETURN_GOODS,(fixed2_t){0},NULL);
    for(int i=0;i<500&&scv->harvest.cargo;i++)tick(1);
    CHECK(!scv->harvest.cargo&&level.player_resources[0][1]==1008);
    CHECK(scv->harvest.phase==HARVEST_PHASE_NONE);
    scv->harvest.cargo=8;P_RemoveMobj(hall);P_RemoveMobj(far_hall);
    order(scv,TC_RETURN_GOODS,(fixed2_t){0},NULL);tick(30);
    CHECK(scv->harvest.cargo==8);
    hall=spawn(MT_COMMAND_CENTER,FIXED2_LIT(6,6.5),0);P_SyncBuildingBlocking();
    for(int i=0;i<500&&scv->harvest.cargo;i++)tick(1);
    CHECK(!scv->harvest.cargo&&level.player_resources[0][1]==1016);
    return 0;
}
static int queued_orders(void) {
    reset();
    mobj_t *u=spawn(MT_MARINE,FIXED2_LIT(4.5,4.5),0); CHECK(u);
    order(u,TC_MOVE,FIXED2_LIT(8.5,4.5),NULL);
    ticcmd_t cmd={.order=TC_MOVE,.queued=true,.count=1,.units={u->id},
        .position=fixed3_from_fixed2(FIXED2_LIT(12.5,4.5),0)};
    G_RunTiccmd(0,&cmd);
    CHECK(u->sc.queue.count==1 && u->movement.goal.x==FIXED_LIT(8.5));
    for(int i=0;i<1000 && u->sc.queue.count;i++)tick(1);
    CHECK(!u->sc.queue.count && u->movement.goal.x==FIXED_LIT(12.5));
    for(int i=0;i<1000 && !u->movement.order_arrived;i++)tick(1);
    CHECK(u->movement.order_arrived && fixed2_near(fixed3_xy(u->core.position),FIXED2_LIT(12.5,4.5),FIXED_LIT(0.2)));
    order(u,TC_MOVE,FIXED2_LIT(6.5,4.5),NULL);
    for(int i=0;i<SC_QUEUED_ORDERS+2;i++)G_RunTiccmd(0,&cmd);
    CHECK(u->sc.queue.count==SC_QUEUED_ORDERS);
    order(u,TC_STOP,(fixed2_t){0},NULL);
    CHECK(!u->sc.queue.count && !u->sc.queue.active && !P_HasMoveOrder(u));
    order(u,TC_MOVE,FIXED2_LIT(6.5,4.5),NULL);
    ticcmd_t queued_stop={.order=TC_STOP,.queued=true,.count=1,.units={u->id}};
    G_RunTiccmd(0,&queued_stop);G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==2);
    for(int i=0;i<1200 && u->sc.queue.count;i++)tick(1);
    CHECK(!u->sc.queue.count && u->movement.goal.x==FIXED_LIT(12.5));
    order(u,TC_STOP,(fixed2_t){0},NULL);
    order(u,TC_MOVE,FIXED2_LIT(6.5,4.5),NULL);
    ticcmd_t hold={.order=TC_STAND_GROUND,.queued=true,.count=1,.units={u->id}};
    G_RunTiccmd(0,&hold);G_RunTiccmd(0,&cmd);
    for(int i=0;i<1200 && u->sc.queue.count>1;i++)tick(1);
    tick(100);CHECK(u->sc.queue.count==1 && (u->sc.flags&SC_HOLD));
    order(u,TC_MOVE,FIXED2_LIT(12.5,4.5),NULL);CHECK(!u->sc.queue.count && !(u->sc.flags&SC_HOLD));
    order(u,TC_STOP,(fixed2_t){0},NULL);
    G_RunTiccmd(0,&cmd); /* Shift from idle starts immediately. */
    CHECK(!u->sc.queue.count && u->movement.goal.x==FIXED_LIT(12.5));
    order(u,TC_MOVE,FIXED2_LIT(8.5,4.5),NULL);
    cmd.order=TC_ATTACK; cmd.position=fixed3_from_fixed2(FIXED2_LIT(12.5,4.5),0);
    G_RunTiccmd(0,&cmd);
    cmd.order=TC_MOVE; cmd.position=fixed3_from_fixed2(FIXED2_LIT(16.5,4.5),0);
    G_RunTiccmd(0,&cmd); CHECK(u->sc.queue.count==2);
    for(int i=0;i<2000 && u->sc.queue.count;i++)tick(1);
    CHECK(!u->sc.queue.count && u->movement.goal.x==FIXED_LIT(16.5));
    mobj_t *enemy=spawn(MT_MARINE,FIXED2_LIT(20.5,4.5),1);CHECK(enemy);
    cmd.order=TC_ATTACK;cmd.target=enemy->id;
    G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==1);P_RemoveMobj(enemy);
    cmd.order=TC_MOVE;cmd.target=0;cmd.position=fixed3_from_fixed2(FIXED2_LIT(20.5,8.5),0);
    G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==2);
    for(int i=0;i<2000&&u->sc.queue.count;i++)tick(1);
    CHECK(!u->sc.queue.count && u->movement.goal.x==FIXED_LIT(20.5));
    reset();
    u=spawn(MT_MARINE,FIXED2_LIT(5.5,5.5),0);
    enemy=spawn(MT_MARINE,FIXED2_LIT(8.5,5.5),1);
    mobj_t *other=spawn(MT_MARINE,FIXED2_LIT(9.5,5.5),1);CHECK(u&&enemy&&other);
    order(u,TC_ATTACK,fixed3_xy(enemy->core.position),enemy);
    cmd=(ticcmd_t){.order=TC_MOVE,.queued=true,.count=1,.units={u->id},
        .position=fixed3_from_fixed2(FIXED2_LIT(3.5,3.5),0)};
    G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==1);
    level.upgrades[SC_UPGRADES+SC_TECH_STIM_PACKS][0].weapon=1;
    ticcmd_t stim={.order=TC_SPELL,.product=SC_TECH_STIM_PACKS,.count=1,.units={u->id}};
    G_RunTiccmd(0,&stim);CHECK(u->sc.queue.count==1 && u->sc.timers[SC_TIMER_STIM]>0);
    order(u,TC_REPAIR,fixed3_xy(enemy->core.position),enemy); /* Marine cannot repair. */
    CHECK(u->sc.queue.count==1);
    order(u,TC_LIFT,(fixed2_t){0},NULL);CHECK(u->sc.queue.count==1);
    order(u,TC_LAND,FIXED2_LIT(10,10),NULL);CHECK(u->sc.queue.count==1);
    ticcmd_t invalid_build={.order=TC_CONSTRUCT,.product=-1,.count=1,.units={u->id},
        .position=fixed3_from_fixed2(FIXED2_LIT(10,10),0)};
    G_RunTiccmd(0,&invalid_build);CHECK(u->sc.queue.count==1);
    P_RemoveMobj(enemy);u->attack.target=other;
    tick(1);CHECK(!u->sc.queue.count && u->move_only && u->movement.goal.x==FIXED_LIT(3.5));
    P_MobjSetSelected(u,true);netactive=true;SDL_SetModState(KMOD_SHIFT);
    CHECK(G_SelectedTiccmd(TC_MOVE,&u,1,FIXED2_LIT(10.5,5.5),0));
    ticcmd_t built;G_BuildTiccmd(&built);
    CHECK(built.queued && !built.internal && built.order==TC_MOVE);
    SDL_SetModState(KMOD_NONE);netactive=false;G_ClearTiccmds();
    order(u,TC_ATTACK,fixed3_xy(other->core.position),other);
    cmd=(ticcmd_t){.order=TC_MOVE,.queued=true,.count=1,.units={u->id},
        .position=fixed3_from_fixed2(FIXED2_LIT(3.5,3.5),0)};
    G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==1);
    other->owner=other->team=0;other->allegiance=ALLEGIANCE_PLAYER;tick(1);
    CHECK(!u->sc.queue.count && u->movement.goal.x==FIXED_LIT(3.5));
    reset();
    u=spawn(MT_MARINE,FIXED2_LIT(5.5,5.5),0);
    enemy=spawn(MT_MARINE,FIXED2_LIT(12.5,5.5),1);CHECK(u&&enemy);
    order(u,TC_MOVE,FIXED2_LIT(8.5,5.5),NULL);
    cmd=(ticcmd_t){.order=TC_ATTACK,.queued=true,.count=1,.units={u->id},.target=enemy->id,
        .position=enemy->core.position};
    G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==1);
    enemy->owner=enemy->team=0;enemy->allegiance=ALLEGIANCE_PLAYER;
    int hp=enemy->hp;
    for(int i=0;i<2000 && enemy->hp==hp;i++)tick(1);
    CHECK(enemy->hp<hp && u->attack.target==enemy && !u->sc.queue.count);
    u->attack.target=NULL;
    CHECK(!P_AttackTarget(u)); /* The forced target is not auto-acquired. */
    reset();
    mobj_t *worker=spawn(MT_SCV,FIXED2_LIT(5.5,5.5),0);
    mobj_t *tank=spawn(MT_SIEGE_TANK,FIXED2_LIT(7.5,5.5),0);
    CHECK(worker&&tank); tank->hp=tank->max_hp-2;
    order(worker,TC_REPAIR,fixed3_xy(tank->core.position),tank);
    cmd=(ticcmd_t){.order=TC_MOVE,.queued=true,.count=1,.units={worker->id},
        .position=fixed3_from_fixed2(FIXED2_LIT(12.5,5.5),0)};
    G_RunTiccmd(0,&cmd); CHECK(worker->sc.queue.count==1);
    for(int i=0;i<2000&&worker->sc.queue.count;i++)tick(1);
    CHECK(tank->hp==tank->max_hp && !worker->sc.queue.count && worker->movement.goal.x==FIXED_LIT(12.5));
    order(worker,TC_MOVE,FIXED2_LIT(8.5,5.5),NULL);G_RunTiccmd(0,&cmd);
    worker->sc.timers[SC_TIMER_STASIS]=10;worker->movement.order_arrived=true;
    tick(1);CHECK(worker->sc.queue.count==1);
    worker->sc.timers[SC_TIMER_STASIS]=0;
    worker->owner=1;tick(1);CHECK(!worker->sc.queue.count);
    worker->owner=0;order(worker,TC_MOVE,FIXED2_LIT(8.5,5.5),NULL);G_RunTiccmd(0,&cmd);
    P_DamageMobj(worker,NULL,worker->hp);CHECK(!worker->sc.queue.count);
    reset();
    u=spawn(MT_MARINE,FIXED2_LIT(4.5,4.5),0);
    mobj_t *ship=spawn(MT_DROPSHIP,FIXED2_LIT(12.5,4.5),0);CHECK(u&&ship);
    order(u,TC_MOVE,FIXED2_LIT(8.5,4.5),NULL);
    cmd=(ticcmd_t){.order=TC_BOARD,.queued=true,.count=1,.units={u->id},.target=ship->id};
    G_RunTiccmd(0,&cmd);CHECK(u->sc.queue.count==1);
    for(int i=0;i<2000&&!(u->sc.flags&SC_LOADED);i++)tick(1);
    CHECK(u->sc.flags&SC_LOADED);
    return 0;
}
static int cloaked_ghost(void) {
    reset();
    mobj_t *ghost=spawn(MT_GHOST,FIXED2_LIT(5.5,5.5),0);
    mobj_t *enemy=spawn(MT_MARINE,FIXED2_LIT(7.5,5.5),1);CHECK(ghost&&enemy);
    ghost->traits|=MF_CLOAKED;
    CHECK(!P_Attack(ghost) && !ghost->attack.target);
    ghost->attack.target=enemy;CHECK(P_Attack(ghost)); /* Explicit attack. */
    ghost->attack.target=NULL;ghost->attack.cooldown_left_ms=0;
    P_ProvokeMobj(ghost,enemy);CHECK(ghost->attack.target==enemy && P_Attack(ghost));
    ghost->attack.target=NULL;ghost->attack.cooldown_left_ms=0;
    ghost->sc.flags|=SC_HOLD;CHECK(P_Attack(ghost));
    mobj_t *nearby=spawn(MT_MARINE,FIXED2_LIT(7.5,6.5),1);CHECK(nearby);
    fixed3_t enemy_position=enemy->core.position;
    enemy->core.position=fixed3_from_fixed2(FIXED2_LIT(19.5,5.5),0);
    ghost->attack.target=enemy;
    ghost->attack.cooldown_left_ms=0;
    CHECK(!P_InAttackRange(ghost,enemy)&&P_InAttackRange(ghost,nearby));
    /* Hold keeps the explicit target while it is out of weapon range. */
    CHECK(!P_Attack(ghost)&&ghost->attack.target==enemy&&!P_HasMoveOrder(ghost));
    enemy->core.position=enemy_position;
    mobj_t *hero=spawn(MT_SARAH_KERRIGAN,FIXED2_LIT(5.5,6.5),0);
    mobj_t *wraith=spawn(MT_WRAITH,FIXED2_LIT(5.5,7.5),0);CHECK(hero&&wraith);
    hero->traits|=MF_CLOAKED;wraith->traits|=MF_CLOAKED;
    CHECK(!P_Attack(hero) && P_Attack(wraith));
    return 0;
}
int main(void) {
    G_InitGame();P_InitThinkers();consoleplayer=0;
    static sc_mission_t mission; mission.rng=2; level.mission=&mission;
    level.width=level.height=32;level.blocked=calloc(1024,1);level.cell_solid=calloc(1024,1);
    if(combat_orders()||repairs()||repair_bounds()||cargo()||follow_and_flight()||queued_orders()||cloaked_ghost())return 1;
    puts("StarCraft orders: ok");return 0;
}
