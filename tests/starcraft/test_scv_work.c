#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <SDL.h>
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c,"StarCraft SCV work",#c)

static const char *root="data/STARCRAFT";
static const char *map_path="data/STARCRAFT/install/campaign/terran/tutorial/staredit/scenario.chk";
static spritecache_t cache;
typedef struct { mobjlist_t objects; AiContext ai; hudtext_t hud; } simulation_t;

static void tick(simulation_t *sim) {
    G_SimulationTick(&sim->objects,&sim->ai,&sim->hud,RTS_TICK_MS,false);
}

static int tic_frames_now(void) {
    return leveltime*24/RTS_TICRATE-(leveltime-1)*24/RTS_TICRATE;
}

static int raw_hp(const mobj_t *unit) {
    return unit->hp*256-unit->sc.wound;
}

static mobj_t *worker_for(void) {
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *unit=(mobj_t *)th;
        if(th->function==P_MobjThinker&&!unit->remove&&unit->type_id==MT_SCV&&
           unit->owner==consoleplayer&&(unit->traits&MF_MOBILE))return unit;
    }
    return NULL;
}

static mobj_t *site_for(ivec2_t cell,int owner) {
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *unit=(mobj_t *)th;
        if(th->function==P_MobjThinker&&!unit->remove&&unit->type_id==MT_SUPPLY_DEPOT&&
           unit->owner==owner&&unit->production&&unit->production->placed&&
           ivec2_equal(unit->production->cell,cell))return unit;
    }
    return NULL;
}

static bool find_cell(mobj_t *worker,ivec2_t *out) {
    ivec2_t origin=fixed2_cell(fixed3_xy(worker->core.position));
    for(int radius=0;radius<20;radius++)for(int y=origin.y-radius;y<=origin.y+radius;y++)
        for(int x=origin.x-radius;x<=origin.x+radius;x++) {
            if(abs(x-origin.x)!=radius&&abs(y-origin.y)!=radius)continue;
            ivec2_t cell={x,y};
            if(x>=0&&y>=0&&x<level.width&&y<level.height&&
               P_CanPlaceBuilding(MT_SUPPLY_DEPOT,cell,worker)){*out=cell;return true;}
        }
    return false;
}

static bool inside_site(const mobj_t *worker,const mobj_t *site) {
    irect_t footprint=P_MobjCells(site);
    const sc_unit_t *type=sc_unit(worker);
    if(!type)return false;
    int x=fixed_floor_int(worker->core.position.x*32)+type->bounds.x;
    int y=fixed_floor_int(worker->core.position.y*32)+type->bounds.y;
    irect_t body={x,y,type->bounds.w,type->bounds.h};
    irect_t building={footprint.x*32,footprint.y*32,footprint.w*32,footprint.h*32};
    return body.x<building.x+building.w&&building.x<body.x+body.w&&
           body.y<building.y+building.h&&building.y<body.y+body.h;
}

static fixed_t max_work_step(const mobj_t *worker,int frames) {
    int cls=P_MobjMoveClass(worker),terrain=100;
    if(level.speeds&&cls>0&&cls<level.speeds->class_count) {
        terrain=0;
        for(int i=0;i<16;i++)if(level.speeds->terrain[cls][i]>terrain)terrain=level.speeds->terrain[cls][i];
        for(int i=0;i<8;i++)if(level.speeds->overlay[cls][i]>terrain)terrain=level.speeds->overlay[cls][i];
    }
    fixed_t step=(fixed_t)((int64_t)sc_unit(worker)->speed*terrain*FIXED_ONE/(256*100*32));
    if(step<1)step=1;
    return step*frames+4;
}

static bool movement_goal(fixed2_t from,mobj_t *worker,fixed2_t *out) {
    int cls=P_MobjMoveClass(worker);
    ivec2_t origin=P_NavNodeAt(&level,cls,from),start={0,0};
    irect_t footprint=P_MobjCells(worker->target);
    bool found_start=false;
    for(int radius=0;radius<=4&&!found_start;radius++)for(int y=origin.y-radius;y<=origin.y+radius&&!found_start;y++)
        for(int x=origin.x-radius;x<=origin.x+radius&&!found_start;x++) {
            if(abs(x-origin.x)!=radius&&abs(y-origin.y)!=radius)continue;
            fixed2_t at=P_NavNodePoint(&level,cls,(ivec2_t){x,y});
            ivec2_t cell=fixed2_cell(at);
            if(!irect_contains(footprint,cell)&&P_CheckPosition(&level,worker,at)) {
                start=(ivec2_t){x,y};found_start=true;
            }
        }
    if(!found_start)return false;
    for(int radius=1;radius<=4;radius++)for(int y=start.y-radius;y<=start.y+radius;y++)
        for(int x=start.x-radius;x<=start.x+radius;x++) {
            if(abs(x-start.x)!=radius&&abs(y-start.y)!=radius)continue;
            fixed2_t at=P_NavNodePoint(&level,cls,(ivec2_t){x,y});
            ivec2_t cell=fixed2_cell(at),reachable;
            if(irect_contains(footprint,cell)||!P_CheckPosition(&level,worker,at))continue;
            if(P_NavNearestReachable(&level,cls,start,(ivec2_t){x,y},0,&reachable)) {
                *out=P_NavNodePoint(&level,cls,reachable);return true;
            }
        }
    return false;
}

static bool wait_for_cutter(simulation_t *sim,mobj_t *worker) {
    if(worker->core.frame!=0)return false;
    for(int i=0;i<8;i++) {
        if(worker->core.frame==2)return true;
        if(worker->sc.work.phase!=SC_WORK_DRILL)return false;
        tick(sim);
    }
    return worker->core.frame==2;
}

static bool tick_work_until_burst(simulation_t *sim,mobj_t *worker,mobj_t *site,
                                  bool *moved) {
    for(int i=0;i<320;i++) {
        if(worker->sc.work.phase==SC_WORK_DRILL&&worker->sc.timers[SC_TIMER_MAIN_ORDER]>0)return true;
        fixed2_t before=fixed3_xy(worker->core.position);
        int frames=tic_frames_now();
        tick(sim);
        fixed2_t after=fixed3_xy(worker->core.position);
        fixed2_t delta=fixed2_sub(after,before);
        fixed_t distance=fixed2_length(delta);
        if(distance>0) {
            if(frames<=0||distance>max_work_step(worker,frames)||!sc_scv_working(worker,site)||
               !P_CheckPositionSCVWork(worker,after,site))return false;
            *moved=true;
        }
    }
    return false;
}

static bool check_burst_countdown(simulation_t *sim,mobj_t *worker,mobj_t *site,
                                  int *elapsed,int *native_frames) {
    bool saw_zero=false;
    for(int i=0;i<200&&worker->sc.work.phase==SC_WORK_DRILL;i++) {
        int before=worker->sc.timers[SC_TIMER_MAIN_ORDER];
        int frames=tic_frames_now();
        tick(sim);
        if(!site->production)return false;
        int after=worker->sc.timers[SC_TIMER_MAIN_ORDER];
        if(!frames)saw_zero=true;
        *native_frames+=frames;
        if(after!=(before>frames?before-frames:0))return false;
        if(worker->sc.work.phase!=SC_WORK_DRILL&&worker->sc.work.phase!=SC_WORK_FIND_POINT)return false;
        ++*elapsed;
    }
    int idle=mobjinfo[MT_SCV].spawnstate;
    return worker->sc.work.phase==SC_WORK_FIND_POINT&&worker->sc.timers[SC_TIMER_MAIN_ORDER]==0&&
        saw_zero&&worker->core.state_id==idle&&worker->core.frame==0&&
        states[idle].group==SC_GROUP_IDLE;
}

static bool linked_cells_reject_unrelated_unit(mobj_t *worker,mobj_t *site,
                                               fixed2_t original_position) {
    fixed2_t at=fixed3_xy(worker->core.position);
    ivec2_t cell=fixed2_cell(at);
    if(P_CheckPosition(&level,worker,at)||!P_CheckPositionSCVWork(worker,at,site)||
       !sc_scv_work_cell_allowed(worker,site,cell.x,cell.y))return false;
    int x=fixed_floor_int(original_position.x*32),y=fixed_floor_int(original_position.y*32);
    mobj_t *unrelated=sc_spawn_actor(MT_SCV-1,(ivec2_t){x,y},worker->owner);
    if(!unrelated)return false;
    bool rejected=!sc_scv_work_cell_allowed(unrelated,site,cell.x,cell.y)&&
        !P_CheckPositionSCVWork(unrelated,at,site);
    P_RemoveMobj(unrelated);
    return rejected;
}

static bool linked_site_keeps_other_blockers(mobj_t *worker,mobj_t *site) {
    irect_t footprint=P_MobjCells(site);
    fixed2_t worker_at=fixed3_xy(worker->core.position),point={0,0};
    int x0=-1,y0=-1;
    int64_t farthest=-1;
    for(int y=0;y<level.height;y++)for(int x=0;x<level.width;x++) {
        if(irect_contains(footprint,(ivec2_t){x,y}))continue;
        size_t index=L_Index(&level,x,y);
        if(!level.blocked||!level.cell_solid||level.blocked[index]||level.cell_solid[index])continue;
        fixed2_t at=fixed2_from_cell((ivec2_t){x,y});
        int64_t distance=fixed2_distance_squared64(worker_at,at);
        if(distance>farthest){farthest=distance;x0=x;y0=y;point=at;}
    }
    if(x0<0)return false;
    size_t index=L_Index(&level,x0,y0);
    uint8_t old_blocked=level.blocked[index],old_solid=level.cell_solid[index];
    const uint8_t blockers[]={0,SC_SOLID_DOOR,SC_SOLID_BUILDING};
    for(size_t i=0;i<sizeof(blockers)/sizeof(*blockers);i++) {
        level.blocked[index]=1;level.cell_solid[index]=blockers[i];
        bool rejected=!P_CheckPositionSCVWork(worker,point,site);
        level.blocked[index]=old_blocked;level.cell_solid[index]=old_solid;
        if(!rejected)return false;
    }
    return true;
}

static int scv_work(void) {
    G_InitGame();P_InitThinkers();consoleplayer=0;
    CHECK(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)==0);
    sc_set_map_mode(SC_MAP_CAMPAIGN);
    CHECK(G_DoLoadLevel(map_path,&level));
    CHECK(G_LoadLevelData(root,&level));
    CHECK(P_LoadThings(level.map_path)>0&&P_InitSight());
    mobjlist_t loaded=P_ListMobjs();
    CHECK(R_InitSprites(root,&level,loaded.items,loaded.count,&cache));
    P_FreeMobjList(&loaded);

    simulation_t sim={0};
    sim.objects=P_ListMobjs();P_AiInit(&sim.ai);P_AiAttachGame(&sim.ai,G_AiInterface());
    mobj_t *worker=worker_for();
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,MT_SUPPLY_DEPOT);
    CHECK(worker&&product);
    fixed2_t original_position=fixed3_xy(worker->core.position);
    ivec2_t cell;CHECK(find_cell(worker,&cell));
    CHECK(G_PlaceProduct(worker,product,cell));
    mobj_t *site=NULL;
    for(int i=0;i<80&&!site;i++){tick(&sim);site=site_for(cell,worker->owner);}
    CHECK(site&&site->target==worker&&worker->target==site);
    for(int i=0;i<4&&!sc_scv_working(worker,site);i++)tick(&sim);
    CHECK(sc_scv_working(worker,site));

    int initial_time=site->production->time_left_ms,initial_hp=raw_hp(site);
    bool moved=false;
    CHECK(tick_work_until_burst(&sim,worker,site,&moved));
    CHECK(worker->sc.timers[SC_TIMER_MAIN_ORDER]>=30&&worker->sc.timers[SC_TIMER_MAIN_ORDER]<=93);
    CHECK(worker->core.frame==0&&wait_for_cutter(&sim,worker));
    CHECK(site->production->time_left_ms<initial_time&&raw_hp(site)>=initial_hp);

    int first_timer=worker->sc.timers[SC_TIMER_MAIN_ORDER];
    for(int i=0;i<5;i++)tick(&sim);
    CHECK(worker->sc.work.phase==SC_WORK_DRILL&&worker->sc.timers[SC_TIMER_MAIN_ORDER]<first_timer&&
          worker->sc.timers[SC_TIMER_MAIN_ORDER]>0);
    uint32_t worker_id=worker->id,site_id=site->id;
    app_t app={0};void *saved=NULL;size_t saved_size=0;
    uint32_t saved_hash=G_Consistency();
    CHECK(G_SaveGameBlob(&saved,&saved_size,"SCV work burst",&app,&sim.ai,&sim.hud));
    int saved_timer=worker->sc.timers[SC_TIMER_MAIN_ORDER],elapsed=0,native_frames=0;
    CHECK(check_burst_countdown(&sim,worker,site,&elapsed,&native_frames));
    CHECK(native_frames==saved_timer);
    uint32_t final_hash=G_Consistency();
    int final_hp=raw_hp(site),final_time=site->production->time_left_ms;
    CHECK(final_hp>initial_hp&&final_time<initial_time);
    CHECK(G_LoadGameBlob(saved,saved_size,&app,&sim.ai,&sim.hud));
    free(saved);
    P_FreeMobjList(&sim.objects);sim.objects=P_ListMobjs();
    worker=P_MobjById(worker_id);site=P_MobjById(site_id);
    CHECK(worker&&site&&G_Consistency()==saved_hash);
    for(int i=0;i<elapsed;i++)tick(&sim);
    CHECK(worker->sc.work.phase==SC_WORK_FIND_POINT&&worker->sc.timers[SC_TIMER_MAIN_ORDER]==0&&
          G_Consistency()==final_hash&&raw_hp(site)==final_hp&&
          site->production->time_left_ms==final_time);

    bool moved_again=false,deep_inside=false;
    for(int attempt=0;attempt<6&&!deep_inside;attempt++) {
        CHECK(tick_work_until_burst(&sim,worker,site,&moved_again));
        CHECK(worker->core.frame==0&&wait_for_cutter(&sim,worker));
        fixed2_t at=fixed3_xy(worker->core.position);
        deep_inside=inside_site(worker,site)&&!P_CheckPosition(&level,worker,at)&&
            P_CheckPositionSCVWork(worker,at,site);
        if(!deep_inside) {
            int skipped=0,skipped_frames=0;
            CHECK(check_burst_countdown(&sim,worker,site,&skipped,&skipped_frames));
        }
    }
    CHECK(moved_again&&deep_inside&&linked_cells_reject_unrelated_unit(worker,site,original_position));
    CHECK(linked_site_keeps_other_blockers(worker,site));
    fixed2_t goal;
    CHECK(movement_goal(fixed3_xy(worker->core.position),worker,&goal));
    ticcmd_t move={.order=TC_MOVE,.count=1,.units={worker_id},
        .position=fixed3_from_fixed2(goal,0)};
    G_RunTiccmd(worker->owner,&move);
    CHECK(!site->target&&!worker->target&&worker->sc.work.phase==SC_WORK_EXIT&&
          worker->sc.work.site==site_id&&worker->sc.queue.active==TC_MOVE);
    CHECK(P_HasMoveOrder(worker));
    int paused_time=site->production->time_left_ms;
    for(int i=0;i<5;i++)tick(&sim);
    CHECK(site->production->time_left_ms==paused_time&&worker->sc.queue.active==TC_MOVE);

    int start_x=fixed_floor_int(original_position.x*32),start_y=fixed_floor_int(original_position.y*32);
    mobj_t *replacement=sc_spawn_actor(MT_SCV-1,(ivec2_t){start_x,start_y},worker->owner);
    CHECK(replacement&&sc_resume_construction(replacement,product,cell));
    CHECK(site->target==replacement&&replacement->target==site);
    for(int i=0;i<240&&(worker->sc.work.phase==SC_WORK_EXIT||P_HasMoveOrder(worker));i++)tick(&sim);
    CHECK(worker->sc.work.phase==0&&!P_HasMoveOrder(worker)&&
          fixed2_distance_squared64(fixed3_xy(worker->core.position),goal)<fixed_sq64(SC_PIXELS(32))&&
          P_CheckPosition(&level,worker,fixed3_xy(worker->core.position))&&
          site->target==replacement&&worker->sc.queue.active==TC_MOVE);

    P_FreeMobjList(&sim.objects);
    R_FreeSpriteCache(&cache);P_FreeLevel(&level);SDL_Quit();
    return 0;
}

int main(void) {
    CHECK(scv_work()==0);
    puts("PASS: native SCV movement, cutter timing, save replay and interrupted exit");
    return 0;
}
