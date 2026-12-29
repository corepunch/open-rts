#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <SDL.h>
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c,"StarCraft construction stages",#c)

static const char *root="data/STARCRAFT";
static const char *map_path="data/STARCRAFT/install/campaign/terran/tutorial/staredit/scenario.chk";
static spritecache_t cache;
static app_t draw_app;
typedef struct { mobjlist_t objects; AiContext ai; hudtext_t hud; } simulation_t;

static void tick(simulation_t *sim) {
    G_SimulationTick(&sim->objects,&sim->ai,&sim->hud,RTS_TICK_MS,false);
}

static mobj_t *worker_for(void) {
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *unit=(mobj_t *)th;
        if(th->function==P_MobjThinker&&!unit->remove&&unit->type_id==MT_SCV&&
           unit->owner==consoleplayer&&(unit->traits&MF_MOBILE))return unit;
    }
    return NULL;
}

static bool find_cell(mobj_t *worker,ivec2_t *out) {
    ivec2_t origin=fixed2_cell(fixed3_xy(worker->core.position));
    for(int radius=0;radius<20;radius++) {
        for(int y=origin.y-radius;y<=origin.y+radius;y++)
            for(int x=origin.x-radius;x<=origin.x+radius;x++) {
                if(abs(x-origin.x)!=radius&&abs(y-origin.y)!=radius)continue;
                ivec2_t cell={x,y};
                if(x>=0&&y>=0&&x<level.width&&y<level.height&&
                   P_CanPlaceBuilding(MT_SUPPLY_DEPOT,cell,worker)) {*out=cell;return true;}
            }
    }
    return false;
}

static const drawcommand_t *unit_command(const drawcommand_t *commands,int count,
                                         const mobj_t *unit) {
    for(int i=0;i<count;i++)if(commands[i].ref.unit==unit)return &commands[i];
    return NULL;
}

static int assert_worker_sort_elevation(mobj_t *worker,mobj_t *site) {
    mobj_t *objects[]={worker,site};
    drawcommand_t commands[2];
    fixed3_t worker_position=worker->core.position,site_position=site->core.position;
    P_UpdateSight();
    int count=R_UnitDrawCommands(&draw_app,&level,objects,2,commands);
    const drawcommand_t *worker_cmd=unit_command(commands,count,worker);
    const drawcommand_t *site_cmd=unit_command(commands,count,site);
    bool valid=worker_cmd&&site_cmd&&worker_cmd->sort_z>site_cmd->sort_z&&
        worker_cmd->sort_z==worker_position.z+FIXED_ONE&&
        site_cmd->sort_z==site_position.z&&
        worker_cmd->sort_y==L_ScreenYF(&level,fixed_to_float(worker_position.y))&&
        worker->core.position.x==worker_position.x&&worker->core.position.y==worker_position.y&&
        worker->core.position.z==worker_position.z&&site->core.position.x==site_position.x&&
        site->core.position.y==site_position.y&&site->core.position.z==site_position.z;
    return valid?0:rts_fail("StarCraft construction stages","working SCV sorts above its foundation without shifting position");
}

static int assert_worker_ground_sort(mobj_t *worker) {
    mobj_t *objects[]={worker};
    drawcommand_t commands[1];
    fixed3_t position=worker->core.position;
    P_UpdateSight();
    int count=R_UnitDrawCommands(&draw_app,&level,objects,1,commands);
    const drawcommand_t *command=unit_command(commands,count,worker);
    bool valid=command&&command->sort_z==position.z&&
        command->sort_y==L_ScreenYF(&level,fixed_to_float(position.y))&&
        worker->core.position.x==position.x&&worker->core.position.y==position.y&&
        worker->core.position.z==position.z;
    return valid?0:rts_fail("StarCraft construction stages","detached SCV sort key resets without shifting position");
}

static int construction_stages(void) {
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
    sim.objects=P_ListMobjs();
    P_AiInit(&sim.ai);P_AiAttachGame(&sim.ai,G_AiInterface());
    mobj_t *worker=worker_for();
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,MT_SUPPLY_DEPOT);
    CHECK(worker&&product);
    P_UpdateSight();
    mobj_t *initial[]={worker};
    drawcommand_t initial_commands[1];
    int initial_count=R_UnitDrawCommands(&draw_app,&level,initial,1,initial_commands);
    const drawcommand_t *initial_worker=unit_command(initial_commands,initial_count,worker);
    CHECK(initial_worker&&initial_worker->sort_z==worker->core.position.z);
    ivec2_t cell;
    CHECK(find_cell(worker,&cell));
    CHECK(G_PlaceProduct(worker,product,cell));

    mobj_t *site=NULL;
    for(int i=0;i<1000&&!site;i++) {
        tick(&sim);
        for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
            mobj_t *unit=(mobj_t *)th;
            if(th->function==P_MobjThinker&&!unit->remove&&unit->type_id==MT_SUPPLY_DEPOT&&
               unit->owner==worker->owner&&unit->production&&unit->production->placed&&
               ivec2_equal(unit->production->cell,cell)) {site=unit;break;}
        }
    }
    CHECK(site&&site->target==worker&&worker->target==site);
    for(int i=0;i<4&&!sc_scv_working(worker,site);i++)tick(&sim);
    CHECK(worker->sc.work.phase>=SC_WORK_FIND_POINT&&worker->sc.work.phase<=SC_WORK_DRILL&&
          worker->sc.work.site==site->id);
    CHECK(assert_worker_sort_elevation(worker,site)==0);
    const int *art=sc_construction_site_states[MT_SUPPLY_DEPOT-1];
    CHECK(art[0]>0&&art[1]>0&&art[2]>0&&art[3]>0);
    CHECK(states[art[0]].frame==0&&states[art[1]].frame==1&&
          states[art[2]].frame==2&&states[art[3]].frame==1);
    CHECK(site->core.state_id==art[0]&&site->sc.construction.stage==0);

    /* A non-multiple-of-five max HP exposes the fp8 strict threshold. */
    int saved_type_hp=sc_units[MT_SUPPLY_DEPOT-1].hp;
    int saved_spawn_hp=mobjinfo[MT_SUPPLY_DEPOT].spawnhealth;
    sc_units[MT_SUPPLY_DEPOT-1].hp=351;
    mobjinfo[MT_SUPPLY_DEPOT].spawnhealth=351;
    site->max_hp=351;
    bool can_progress;
    site->hp=71;site->sc.wound=204; /* 70.2031, above 20%; leveltime 31 has no native frame. */
    leveltime=31;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==0&&site->core.state_id==art[0]);
    site->sc.wound=205; /* 70.1992, below 20%. */
    leveltime=32;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==0&&site->core.state_id==art[0]);
    site->sc.wound=204;
    leveltime=33;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==1&&site->core.state_id==art[0]);
    leveltime=34;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==2&&site->core.state_id==art[1]);

    site->hp=141;site->sc.wound=154; /* 140.3984, below 40%. */
    leveltime=35;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==2&&site->core.state_id==art[1]);
    leveltime=36;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==2&&site->core.state_id==art[1]);
    leveltime=37;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==2&&site->core.state_id==art[1]);
    site->sc.wound=153; /* 140.4023, above 40%. */
    leveltime=38;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==3&&site->core.state_id==art[1]);
    leveltime=39;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==4&&site->core.state_id==art[2]);

    site->hp=211;site->sc.wound=103; /* 210.5977, below 60%. */
    leveltime=40;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==4&&site->core.state_id==art[2]);
    leveltime=41;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==4&&site->core.state_id==art[2]);
    leveltime=42;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==4&&site->core.state_id==art[2]);
    site->sc.wound=102; /* 210.6016, above 60%. */
    leveltime=43;can_progress=G_ModelCanProgressConstruction(site,product);
    CHECK(can_progress&&site->sc.construction.stage==5&&site->core.state_id==art[2]);

    uint32_t worker_id=worker->id,site_id=site->id;
    fixed2_t replacement_at=fixed3_xy(worker->core.position);
    int paused_left=site->production->time_left_ms;
    int move_class=P_MobjMoveClass(worker);
    ivec2_t from=P_NavNodeAt(&level,move_class,fixed3_xy(worker->core.position));
    ivec2_t wanted={from.x+(from.x<level.width/2?4:-4),from.y};
    ivec2_t goal;
    CHECK(P_NavNearestReachable(&level,move_class,from,wanted,16,&goal));
    fixed2_t goal_at=P_NavNodePoint(&level,move_class,goal);
    CHECK(!ivec2_equal(from,goal));
    ticcmd_t move={.order=TC_MOVE,.count=1,.units={worker_id},
        .position=fixed3_from_fixed2(goal_at,0)};
    G_RunTiccmd(worker->owner,&move);
    CHECK(!site->target&&!worker->target&&worker->sc.queue.active==TC_MOVE);
    CHECK(assert_worker_ground_sort(worker)==0);
    P_Ticker();G_ProductionTicker(RTS_TICK_MS);
    CHECK(site->sc.construction.stage==6&&site->core.state_id==art[3]&&
          site->production->time_left_ms==paused_left);
    site->hp=71;site->sc.wound=0;
    for(int i=0;i<5;i++) {P_Ticker();G_ProductionTicker(RTS_TICK_MS);}
    CHECK(site->sc.construction.stage==6&&site->core.state_id==art[3]&&
          site->production->time_left_ms==paused_left);

    app_t app={0};void *saved=NULL;size_t saved_size=0;
    uint32_t hash=G_Consistency();
    CHECK(G_SaveGameBlob(&saved,&saved_size,"SCV construction stages",&app,&sim.ai,&sim.hud));
    CHECK(G_LoadGameBlob(saved,saved_size,&app,&sim.ai,&sim.hud));
    free(saved);
    CHECK(G_Consistency()==hash);
    site=P_MobjById(site_id);worker=P_MobjById(worker_id);
    CHECK(site&&worker&&site->sc.construction.stage==6&&site->core.state_id==art[3]&&
          site->production&&site->production->time_left_ms==paused_left&&
          !site->target&&!worker->target);

    ivec2_t pixel={fixed_floor_int(replacement_at.x*32),fixed_floor_int(replacement_at.y*32)};
    mobj_t *replacement=sc_spawn_actor(MT_SCV-1,pixel,worker->owner);
    CHECK(replacement&&sc_resume_construction(replacement,product,cell));
    CHECK(site->target==replacement&&replacement->target==site&&site->sc.construction.stage==6);
    P_FreeMobjList(&sim.objects);sim.objects=P_ListMobjs();
    int build_time=sc_units[MT_SUPPLY_DEPOT-1].build_time;
    int64_t maximum=(int64_t)site->max_hp*256;
    int64_t rate=(maximum-maximum/10+build_time-1)/build_time;
    int64_t final_raw=maximum-rate;
    site->hp=(int)((final_raw+255)/256);
    site->sc.wound=(uint8_t)((int64_t)site->hp*256-final_raw);
    site->sc.construction.frames=1;
    site->production->time_left_ms=(1000+23)/24;
    for(int i=0;i<12&&site->production;i++)tick(&sim);
    CHECK(!site->production);
    CHECK(site->sc.construction.stage==0&&site->core.state_id==mobjinfo[MT_SUPPLY_DEPOT].spawnstate&&
          !site->target&&!replacement->target);

    P_FreeMobjList(&sim.objects);
    sc_units[MT_SUPPLY_DEPOT-1].hp=saved_type_hp;
    mobjinfo[MT_SUPPLY_DEPOT].spawnhealth=saved_spawn_hp;
    R_FreeSpriteCache(&cache);
    P_FreeLevel(&level);
    SDL_Quit();
    return 0;
}

int main(void) {
    CHECK(construction_stages()==0);
    puts("PASS: native Terran construction stage cadence, pause, replacement and save");
    return 0;
}
