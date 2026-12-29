#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c,"StarCraft zero-time construction",#c)

enum { UNIS_SIZE=3648, UNITS=228 };
static const char *map_path="data/STARCRAFT/install/campaign/terran/tutorial/staredit/scenario.chk";

static void put16(uint8_t *p,unsigned v) { p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p,uint32_t v) { put16(p,v);put16(p+2,v>>16); }
static int raw_hp(const mobj_t *u) { return u->hp*256-u->sc.wound; }
static void tick(void) { P_Ticker();G_ProductionTicker(RTS_TICK_MS); }
static mobj_t *spawn(int type,fixed2_t at) {
    mobj_t *u=P_SpawnMobj(fixed3_from_fixed2(at,0),(uint16_t)type);
    if(u)u->owner=u->team=(uint8_t)consoleplayer;
    return u;
}
static bool find_cell(uint16_t type,mobj_t *worker,ivec2_t *out) {
    ivec2_t origin=fixed2_cell(fixed3_xy(worker->core.position));
    for(int radius=0;radius<20;radius++)for(int y=origin.y-radius;y<=origin.y+radius;y++)
        for(int x=origin.x-radius;x<=origin.x+radius;x++) {
            if(abs(x-origin.x)!=radius&&abs(y-origin.y)!=radius)continue;
            ivec2_t cell={x,y};
            if(x>=0&&y>=0&&x<level.width&&y<level.height&&P_CanPlaceBuilding(type,cell,worker)) {*out=cell;return true;}
        }
    return false;
}
static mobj_t *site_at(uint16_t type,ivec2_t cell) {
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        if(th->function!=P_MobjThinker)continue;
        mobj_t *u=(mobj_t *)th;
        if(!u->remove&&u->type_id==type&&u->production&&u->production->placed&&ivec2_equal(u->production->cell,cell))return u;
    }
    return NULL;
}
static void native_unis_with_zero_build_times(uint8_t unis[UNIS_SIZE]) {
    memset(unis,1,UNITS);
    const int types[]={MT_SUPPLY_DEPOT,MT_PYLON};
    for(unsigned n=0;n<sizeof(types)/sizeof(*types);n++) {
        int row=types[n]-1;
        unis[row]=0;
        put32(unis+228+row*4,(uint32_t)sc_units[row].hp*256);
        put16(unis+1140+row*2,(unsigned)sc_units[row].shields);
        unis[1596+row]=(uint8_t)sc_units[row].armor;
        put16(unis+1824+row*2,0);
        put16(unis+2280+row*2,(unsigned)sc_units[row].minerals);
        put16(unis+2736+row*2,(unsigned)sc_units[row].gas);
    }
}

static int zero_time(void) {
    G_InitGame();P_InitThinkers();consoleplayer=0;
    level.width=level.height=48;
    level.blocked=calloc(48*48,1);level.cell_solid=calloc(48*48,1);
    static sc_mission_t mission;mission.rng=1;level.mission=&mission;
    snprintf(level.map_path,sizeof(level.map_path),"%s",map_path);
    CHECK(level.blocked&&level.cell_solid&&P_InitSight());

    rulepatchset_t original=g_rulepatch, decoded={0}, combined=g_rulepatch;
    uint8_t unis[UNIS_SIZE]={0};native_unis_with_zero_build_times(unis);
    sc_rule_sections_t sections={.unis=unis,.unis_size=sizeof(unis)};
    CHECK(sc_decode_rules(&sections,&decoded)==12);
    for(int i=0;i<decoded.count;i++)CHECK(R_PatchAdd(&combined,decoded.entries[i].table,
        decoded.entries[i].row,decoded.entries[i].field,decoded.entries[i].value));
    R_PatchApply(&combined);
    CHECK(sc_units[MT_SUPPLY_DEPOT-1].build_time==0&&sc_units[MT_PYLON-1].build_time==0);

    level.player_resources[consoleplayer][0]=500;
    CHECK(spawn(MT_COMMAND_CENTER,FIXED2_LIT(4.5,4.5)));
    mobj_t *worker=spawn(MT_SCV,FIXED2_LIT(7.5,7.5));
    mobj_t *probe=spawn(MT_PROBE,FIXED2_LIT(7.5,22.5));
    const StaticProductDefinition *depot=G_ModelProductByUIId(NULL,MT_SUPPLY_DEPOT);
    const StaticProductDefinition *pylon=G_ModelProductByUIId(NULL,MT_PYLON);
    CHECK(worker&&probe&&depot&&pylon&&G_ModelProductTrainingTimeMs(depot)==42&&
          G_ModelProductTrainingTimeMs(pylon)==42);
    ivec2_t cell;CHECK(find_cell(MT_SUPPLY_DEPOT,worker,&cell));
    CHECK(G_PlaceProduct(worker,depot,cell));
    mobj_t *site=NULL;
    for(int i=0;i<1000&&!site;i++){tick();site=site_at(MT_SUPPLY_DEPOT,cell);}
    CHECK(site&&site->production&&site->sc.construction.frames==1&&
          site->production->time_ms==42&&site->production->time_left_ms==42&&
          site->production->time_ms==G_ModelProductTrainingTimeMs(depot));
    int before=raw_hp(site);
    CHECK(before==(int64_t)site->max_hp*256/10);
    P_DamageMobj(site,NULL,1);
    int damaged=raw_hp(site);
    CHECK(damaged<before);
    app_t app={0};AiContext ai={0};hudtext_t hud={0};
    uint32_t site_id=site->id,probe_id=probe->id,saved_hash=G_Consistency();
    void *save=NULL;size_t save_size=0;
    CHECK(G_SaveGameBlob(&save,&save_size,"zero-time",&app,&ai,&hud));
    CHECK(G_LoadGameBlob(save,save_size,&app,&ai,&hud));
    free(save);
    site=P_MobjById(site_id);
    probe=P_MobjById(probe_id);
    CHECK(site&&site->production&&site->production->time_ms==42&&
          site->production->time_left_ms==42&&site->sc.construction.frames==1&&
          raw_hp(site)==damaged&&G_Consistency()==saved_hash);
    for(int i=0;i<20&&site->production;i++)tick();
    CHECK(!site->production&&raw_hp(site)==damaged+2);

    ivec2_t pylon_cell={18,24};CHECK(probe);
    CHECK(G_PlaceProduct(probe,pylon,pylon_cell));
    mobj_t *shielded=NULL;
    for(int i=0;i<1000&&!shielded;i++){tick();shielded=site_at(MT_PYLON,pylon_cell);}
    CHECK(shielded&&shielded->production&&shielded->sc.construction.frames<=1&&
          shielded->production->time_ms==42&&
          shielded->production->time_left_ms==(shielded->sc.construction.frames?42:1));
    int pylon_hp=raw_hp(shielded),pylon_shields=shielded->sc.shields;
    int pylon_start_hp=(int64_t)shielded->max_hp*256/10;
    int pylon_start_shields=sc_units[MT_PYLON-1].shields*256/10;
    int already_stepped=shielded->sc.construction.frames?0:1;
    CHECK(pylon_hp==pylon_start_hp+already_stepped&&
          pylon_shields==pylon_start_shields+256*already_stepped);
    int pylon_native_frame=leveltime*24/RTS_TICRATE;
    for(int i=0;i<20&&shielded->production;i++)tick();
    CHECK(!shielded->production&&raw_hp(shielded)==pylon_start_hp+2&&
          shielded->sc.shields==pylon_start_shields+512+
          7*(leveltime*24/RTS_TICRATE-pylon_native_frame));
    R_PatchApply(&original);
    P_FreeLevel(&level);P_FreeThinkers();
    return 0;
}
int main(void) {
    CHECK(zero_time()==0);
    puts("PASS: UNIS zero-time SCV and Probe construction steps and save duration");
    return 0;
}
