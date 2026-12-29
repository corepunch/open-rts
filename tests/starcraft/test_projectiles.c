#include "t_local.h"
#include "sc_local.h"
#include "sc_fixture.h"
#include <stdlib.h>
#define CHECK(c) RTS_CHECK(c,"StarCraft projectiles",#c)

static const char *map="data/STARCRAFT/install/campaign/terran/terran01/staredit/scenario.chk";
static const char *root="data/STARCRAFT";
static tileset_t tiles;
static spritesheet_t fallback;
static spritecache_t cache;
static mobj_t *spawn(int type,fixed2_t at,int owner) {
    return sc_fixture_spawn_player(type,at,owner,false);
}
static mobj_t *fire(mobj_t *source,mobj_t *target) {
    ((sc_mission_t *)level.mission)->rng=2;
    uint32_t id=level.next_mobj_id+1;
    if(!sc_projectile_fire(source,&source->info->attack,target))return NULL;
    return P_MobjById(id);
}
static void flight(mobj_t *shot,int ticks) {
    while(ticks--&&!shot->remove)sc_fixture_tick_mobj(shot);
}
static int actor_wait_ticks(const mobj_t *actor) {
    if(!actor||actor->core.state_id<=0||actor->core.state_id>=SC_STATES)return 0;
    int wait = actor->core.tics;
    if(wait<=0)return 0;
    return states[actor->core.state_id].native_wait ?
        sc_fixture_native_frame(leveltime, wait) - leveltime : wait;
}
static bool finish_actor_wait(mobj_t *actor) {
    int ticks=actor_wait_ticks(actor);
    if(ticks<=0)return false;
    int state=actor->core.state_id,frame=actor->core.state_frame;
    if(ticks>1) {
        flight(actor,ticks-1);
        if(actor->remove||actor->core.state_id!=state||actor->core.state_frame!=frame)return false;
    }
    flight(actor,1);
    return actor->remove||actor->core.state_id!=state||actor->core.state_frame!=frame;
}
static void world_until(int tick) { while(leveltime < tick)sc_fixture_step_world(); }
static int native_state_duration(const mobj_t *actor) {
    int state=actor->core.state_id, frame=actor->core.state_frame, total=0;
    for(int guard=0;state>0&&state<SC_STATES&&guard<SC_STATES*2;guard++) {
        const state_t *st=&states[state];
        if(!st->native_wait)return -1;
        total+=P_StateTics(st,frame);
        if(++frame<P_StateFrames(st))continue;
        frame=0;state=st->nextstate;
    }
    return state==S_NULL?total:-1;
}
static int visuals(void) {
    int count=0;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *mo=(mobj_t *)th;
        if(th->function==P_MobjThinker&&!mo->remove&&mo->type_id==MT_SC_PROJECTILE&&mo->sc.projectile.weapon<0)++count;
    }
    return count;
}
typedef struct {
    int sprite,frame,tics,nextstate,group;
    actionf_p1 action;
    bool native_wait,flip;
    uint8_t wait_min,wait_max,dir1;
} compiled_state_t;
static compiled_state_t *snapshot_states(void) {
    compiled_state_t *copy=malloc((size_t)SC_STATES*sizeof(*copy));
    if(!copy)return NULL;
    for(int i=0;i<SC_STATES;i++) {
        const state_t *s=&states[i];
        copy[i]=(compiled_state_t){s->sprite,s->frame,s->tics,s->nextstate,s->group,s->action,
            s->native_wait,s->flip,s->wait_min,s->wait_max,s->dir1};
    }
    return copy;
}
static bool same_state_compile(const compiled_state_t *expected,int sprite_count) {
    if(gameinfo->sprite_count!=sprite_count) {
        fprintf(stderr,"FAIL StarCraft state compile: sprite count expected %d actual %d\n",
                sprite_count,gameinfo->sprite_count);
        return false;
    }
    for(int i=0;i<SC_STATES;i++) {
        const compiled_state_t *a=&expected[i];
        const state_t *b=&states[i];
#define STATE_FIELD(field) if(a->field!=b->field) { \
            fprintf(stderr,"FAIL StarCraft state compile: state %d field %s differs\n",i,#field); \
            return false; \
        }
        STATE_FIELD(sprite) STATE_FIELD(frame) STATE_FIELD(tics) STATE_FIELD(nextstate)
        STATE_FIELD(group) STATE_FIELD(action) STATE_FIELD(native_wait) STATE_FIELD(wait_min)
        STATE_FIELD(wait_max) STATE_FIELD(dir1) STATE_FIELD(flip)
#undef STATE_FIELD
    }
    return true;
}
static mobj_t *effect_for_image(unsigned image) {
    char name[16];snprintf(name,sizeof(name),"sc-img-%03u",image);
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *mo=(mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->remove||mo->type_id!=MT_SC_PROJECTILE||
           mo->sc.projectile.weapon>=0||mo->core.state_id<=0||mo->core.state_id>=SC_STATES)continue;
        int sprite=states[mo->core.state_id].sprite;
        if(sprite>=SC_TYPES&&sprite<SC_SPRITES&&sprnames[sprite]&&!strcmp(sprnames[sprite],name))return mo;
    }
    return NULL;
}
static int effects_for_image(unsigned image) {
    char name[16];snprintf(name,sizeof(name),"sc-img-%03u",image);
    int count=0;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *mo=(mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->remove||mo->type_id!=MT_SC_PROJECTILE||
           mo->sc.projectile.weapon>=0||mo->core.state_id<=0||mo->core.state_id>=SC_STATES)continue;
        int sprite=states[mo->core.state_id].sprite;
        if(sprite>=SC_TYPES&&sprite<SC_SPRITES&&sprnames[sprite]&&!strcmp(sprnames[sprite],name))++count;
    }
    return count;
}
static int effect_blend(void) {
    static const char *const effects[] = {"sc-img-214", "sc-img-333"};
    static const char *const tables[] = {"bexpl", "ofire"};
    for (size_t i = 0; i < sizeof(effects) / sizeof(*effects); ++i) {
        const spritesheet_t *effect = R_CacheLookup(&cache, effects[i]);
        CHECK(effect && effect->indexed_blend_table);
        char path[256];
        snprintf(path, sizeof(path), "%s/native/tileset/%s/%s.pcx", root, level.tileset_name, tables[i]);
        spritesheet_t source = {0};
        CHECK(W_LoadIndexedSheet(path, &source));
        const uint8_t *table = effect->indexed_blend_table;
        CHECK(table[64] == 64);
        CHECK(!memcmp(table + 256, source.images[0].indices, (size_t)source.frame_size.h * 256));
        R_FreeSprite(&source);
    }
    return 0;
}
static int building_death(void) {
    mobj_t *bunker=spawn(MT_BUNKER,FIXED2_LIT(10,10),0);
    CHECK(bunker);
    int body=bunker->core.sprite_id;
    P_DamageMobj(bunker,NULL,bunker->hp+1);
    mobj_t *blast=effect_for_image(334);
    CHECK(blast&&blast!=bunker&&bunker->hp==0&&!bunker->remove);
    CHECK(bunker->core.sprite_id==body);
    int native_frames=0,state=bunker->core.state_id;
    for(int guard=0;state>0&&state<SC_STATES&&states[state].sprite==body&&guard<SC_STATES;++guard) {
        CHECK(states[state].native_wait);
        native_frames+=P_StateTics(&states[state],0);
        state=states[state].nextstate;
    }
    CHECK(native_frames>0&&state>0&&state<SC_STATES&&states[state].sprite!=body);
    int transition=sc_fixture_native_frame(leveltime,native_frames);
    world_until(transition-1);
    CHECK(!bunker->remove&&bunker->core.sprite_id==body);
    world_until(transition);
    CHECK(!bunker->remove&&bunker->core.sprite_id!=body&&effect_for_image(334)==blast);
    CHECK(!strcmp(sprnames[bunker->core.sprite_id],"sc-img-335"));
    return 0;
}
static int trail_lifecycle(void) {
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *muta=spawn(MT_MUTALISK,FIXED2_LIT(5,5),0),*target=spawn(MT_MARINE,FIXED2_LIT(7,5),1);
    CHECK(muta&&target&&sc_projectile_trail_repeats(48));
    mobj_t *shot=fire(muta,target);CHECK(shot&&!shot->sc.projectile.missed);
    uint32_t ids[32];int count=0;
    for(int tic=0;tic<12;tic++) {
        P_Ticker();
        for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
            mobj_t *mo=(mobj_t *)th;
            if(th->function!=P_MobjThinker||mo->remove||mo->type_id!=MT_SC_PROJECTILE||mo->sc.projectile.weapon>=0)continue;
            bool known=false;for(int i=0;i<count;i++)known|=ids[i]==mo->id;
            if(known)continue;
            CHECK(count<(int)(sizeof(ids)/sizeof(*ids)));
            CHECK(mo->traits&MF_RENDERABLE);
            CHECK(mo->core.state_id>0&&mo->core.state_id<SC_STATES);
            CHECK(mo->core.sprite_id>=SC_TYPES&&mo->core.sprite_id<gameinfo->sprite_count);
            const spritesheet_t *sheet=R_CacheLookup(&cache,sprnames[mo->core.sprite_id]);
            CHECK(sheet&&mo->core.frame>=0&&mo->core.frame<sheet->spritedef.numframes);
            ids[count++]=mo->id;
        }
    }
    CHECK(count>=2);
    for(int tic=0;tic<RTS_TICRATE*3;tic++) {
        bool alive=false;
        for(int i=0;i<count;i++)alive|=P_MobjById(ids[i])!=NULL;
        if(!alive)break;
        P_Ticker();
    }
    for(int i=0;i<count;i++)CHECK(P_MobjById(ids[i])==NULL);
    P_FreeLevel(&level);P_InitThinkers();
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    return 0;
}
/* AcidSporeDeath emits imgol 510 before waiting. The missile remains under
 * that child image for its Death wait; the child's Init then runs twelve
 * poses independently from Death entry, before the final hit. */
static int acid_impact(void) {
    mobj_t *source=spawn(MT_GUARDIAN,FIXED2_LIT(8,8),0);
    mobj_t *target=spawn(MT_ZEALOT,FIXED2_LIT(12,8),1);
    CHECK(source&&target&&source->info->attack.native_id==46);
    sc_start(target);
    int shields=target->sc.shields;
    mobj_t *shot=fire(source,target);
    CHECK(shot&&shot->sc.projectile.weapon==46&&!shot->sc.projectile.missed);
    for(int t=0;t<3*RTS_TICRATE&&shot->sc.projectile.weapon>=0&&!shot->remove;++t)flight(shot,1);
    CHECK(target->sc.shields<shields&&shot->sc.projectile.weapon==-1);
    mobj_t *effect=effect_for_image(510);
    CHECK(effect&&effect!=shot&&effect->core.frame==0&&effects_for_image(510)==1);
    CHECK(!shot->remove&&shot->core.state_id==sc_projectile_death_state(46));
    CHECK(shot->core.sprite_id==states[sc_projectile_states[46]].sprite);
    CHECK(fixed2_equal(fixed3_xy(shot->core.position),fixed3_xy(effect->core.position))&&
          shot->core.position.z==effect->core.position.z);
    int hit_shields=target->sc.shields;
    uint32_t shot_id=shot->id,effect_id=effect->id,target_id=target->id;
    uint32_t impact_hash=G_Consistency();
    app_t impact_app={0}; AiContext impact_ai={0}; hudtext_t impact_hud={0};
    void *impact_data=NULL; size_t impact_length=0;
    CHECK(G_SaveGameBlob(&impact_data,&impact_length,"Impact overlap",&impact_app,&impact_ai,&impact_hud));
    CHECK(states[shot->core.state_id].native_wait&&shot->core.tics>0&&shot->core.tics<=2);
    CHECK(finish_actor_wait(shot));
    CHECK(shot->remove&&!effect->remove&&effects_for_image(510)==1);
    const uint32_t impact_ids[] = {shot_id,effect_id,target_id};
    CHECK(sc_fixture_checkpoint_load(impact_data,impact_length,&impact_app,&impact_ai,&impact_hud,impact_hash,impact_ids,3));
    free(impact_data);
    shot=P_MobjById(shot_id);effect=P_MobjById(effect_id);target=P_MobjById(target_id);
    CHECK(shot&&effect&&target&&!shot->remove&&!effect->remove&&shot->core.state_id==sc_projectile_death_state(46));
    CHECK(effect->core.frame==0&&G_Consistency()==impact_hash&&effect_for_image(510)==effect);
    CHECK(states[shot->core.state_id].native_wait&&shot->core.tics>0&&shot->core.tics<=2);
    CHECK(finish_actor_wait(shot));
    CHECK(shot->remove&&!effect->remove&&effects_for_image(510)==1);
    int start_tick=leveltime,native_frames=native_state_duration(effect);
    CHECK(native_frames==12);
    int expected_end=sc_fixture_native_frame(start_tick,native_frames);
    for(int pose=0;pose<12;++pose) {
        CHECK(!effect->remove&&effect->core.frame==pose&&effects_for_image(510)==1);
        if(pose==3) {
            uint32_t hash=G_Consistency();
            app_t app={0}; AiContext ai={0}; hudtext_t hud={0};
            void *data=NULL; size_t length=0;
            CHECK(G_SaveGameBlob(&data,&length,"Impact",&app,&ai,&hud));
            int replay=sc_fixture_native_frame(leveltime,4)-leveltime;
            flight(effect,replay);
            CHECK(G_LoadGameBlob(data,length,&app,&ai,&hud));
            free(data);
            effect=P_MobjById(effect_id);target=P_MobjById(target_id);
            CHECK(effect&&target&&effect->core.frame==pose&&G_Consistency()==hash&&effect_for_image(510)==effect);
        }
        CHECK(states[effect->core.state_id].native_wait&&effect->core.tics>0&&effect->core.tics<=2);
        CHECK(finish_actor_wait(effect));
    }
    CHECK(effect->remove&&leveltime==expected_end&&expected_end-start_tick==RTS_TICRATE/2);
    CHECK(target->sc.shields==hit_shields); /* the child image never owns damage */
    return 0;
}
/* A behavior-2 Gauss bullet appears at its target instead of flying. Its
 * Death program uses image 527 as the bullet's main image for 15 native frames. */
static int stationary_hit(void) {
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *source=spawn(MT_MARINE,FIXED2_LIT(5,5),0);
    mobj_t *target=spawn(MT_MARINE,FIXED2_LIT(7,5),1);
    CHECK(source&&target&&source->info->attack.native_id==0);
    CHECK(sc_weapons[0].behavior==SC_BEHAVIOR_APPEAR_TARGET&&sc_projectile_death_state(0)>0);
    sc_start(target);
    int before=target->hp*256+target->sc.shields;
    mobj_t *shot=fire(source,target);
    CHECK(shot&&shot->sc.projectile.weapon==-1&&!shot->sc.projectile.pending);
    CHECK(effect_for_image(527)==shot&&shot->core.frame>=0&&effects_for_image(527)==1);
    CHECK(shot->core.state_id==sc_projectile_death_state(0)&&
          !strcmp(sprnames[shot->core.sprite_id],"sc-img-527"));
    CHECK(target->hp*256+target->sc.shields<before);
    int after=target->hp*256+target->sc.shields;
    uint32_t shot_id=shot->id,target_id=target->id;
    uint32_t hash=G_Consistency();
    app_t app={0}; AiContext ai={0}; hudtext_t hud={0};
    void *data=NULL;size_t length=0;
    CHECK(G_SaveGameBlob(&data,&length,"Stationary impact",&app,&ai,&hud));
    int start_tick=leveltime,native_frames=native_state_duration(shot);
    CHECK(native_frames==15);
    int expected_end=sc_fixture_native_frame(start_tick,native_frames);
    while(!shot->remove)CHECK(finish_actor_wait(shot));
    CHECK(shot->remove&&leveltime==expected_end&&expected_end-start_tick>=18&&expected_end-start_tick<=20&&
          effects_for_image(527)==0&&target->hp*256+target->sc.shields==after);
    CHECK(G_LoadGameBlob(data,length,&app,&ai,&hud));free(data);
    shot=P_MobjById(shot_id);target=P_MobjById(target_id);
    CHECK(shot&&target&&!shot->remove&&effect_for_image(527)==shot);
    CHECK(G_Consistency()==hash&&shot->sc.projectile.weapon==-1&&!shot->sc.projectile.pending);
    start_tick=leveltime;native_frames=native_state_duration(shot);
    CHECK(native_frames>0);
    expected_end=sc_fixture_native_frame(start_tick,native_frames);
    while(!shot->remove)CHECK(finish_actor_wait(shot));
    CHECK(shot->remove&&leveltime==expected_end&&expected_end-start_tick>=18&&expected_end-start_tick<=20&&
          effects_for_image(527)==0);
    CHECK(target->hp*256+target->sc.shields==after);
    P_FreeLevel(&level);P_InitThinkers();
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    return 0;
}
/* A thinker can first visit a new shot before or on a 24 Hz frame boundary.
 * Both phase-zero and phase-two launches should reach the Vulture's frame 9. */
static int launch_phases(void) {
    for(int phase=0;phase<=4;phase++) {
        P_FreeLevel(&level);P_InitThinkers();
        CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
        leveltime=phase;
        mobj_t *source=spawn(MT_VULTURE,FIXED2_LIT(8,8),0);
        mobj_t *target=spawn(MT_MARINE,FIXED2_LIT(12,8),1);
        CHECK(source&&target);source->core.angle=0;
        mobj_t *shot=fire(source,target);CHECK(shot&&!shot->sc.projectile.missed);
        int launch_tick=leveltime;
        fixed2_t start=fixed3_xy(shot->core.position);
        gameinfo->mobj_ticker(shot); /* P_RunThinkers visits the new shot on this tic. */
        CHECK(shot->missile.age==1&&fixed2_equal(start,fixed3_xy(shot->core.position)));
        int native9=sc_fixture_native_frame(launch_tick,9);
        while(leveltime<native9-1) {
            ++leveltime;P_TickMobjState(shot);
            if(!shot->remove)gameinfo->mobj_ticker(shot);
        }
        CHECK(!shot->remove&&shot->sc.projectile.weapon>=0);
        ++leveltime;P_TickMobjState(shot);
        if(!shot->remove)gameinfo->mobj_ticker(shot);
        CHECK(leveltime==native9&&shot->sc.projectile.weapon==-1);
    }
    P_FreeLevel(&level);P_InitThinkers();
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    return 0;
}
static int laser_visibility_case(int target_x,bool visible) {
    P_FreeLevel(&level);P_InitThinkers();
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *source=spawn(MT_WRAITH,(fixed2_t){0,SC_PIXELS(5*32)},0);
    mobj_t *target=spawn(MT_MARINE,(fixed2_t){SC_PIXELS(target_x),SC_PIXELS(5*32)},1);
    CHECK(source&&target);source->core.angle=0;
    int weapon=source->info->attack.native_id;
    CHECK(sc_projectile_hidden_range(weapon)==40);
    sc_start(target);
    int before=target->hp;
    mobj_t *shot=fire(source,target);CHECK(shot);
    CHECK(((shot->traits&MF_RENDERABLE)!=0)==visible);
    uint32_t shot_id=shot->id,target_id=target->id;
    uint32_t hash=G_Consistency();
    app_t app={0};AiContext ai={0};hudtext_t hud={0};void *data=NULL;size_t length=0;
    CHECK(G_SaveGameBlob(&data,&length,"Laser range",&app,&ai,&hud));
    shot->traits^=MF_RENDERABLE;
    CHECK(G_LoadGameBlob(data,length,&app,&ai,&hud));free(data);
    shot=P_MobjById(shot_id);target=P_MobjById(target_id);
    CHECK(shot&&target&&G_Consistency()==hash&&((shot->traits&MF_RENDERABLE)!=0)==visible);
    for(int t=0;t<RTS_TICRATE*2&&target->hp==before&&!shot->remove;t++)flight(shot,1);
    mobj_t *hit=effect_for_image(447);
    CHECK(target->hp==before-8&&hit&&hit!=shot&&(hit->traits&MF_RENDERABLE));
    CHECK(((shot->traits&MF_RENDERABLE)!=0)==visible);
    P_FreeLevel(&level);return 0;
}
static int laser_visibility(void) {
    CHECK(!laser_visibility_case(44,false));
    CHECK(!laser_visibility_case(45,true));
    P_InitThinkers();CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    return 0;
}

static bool state_chain_has_sprite(int state,const char *name) {
    for(int n=0;state>0&&state<SC_STATES&&n<256;n++,state=states[state].nextstate) {
        int sprite=states[state].sprite;
        if(sprite>=0&&sprite<SC_SPRITES&&sprnames[sprite]&&!strcmp(sprnames[sprite],name))return true;
        if(states[state].nextstate==state)return false;
    }
    return false;
}
static int scenario(void) {
    CHECK(sc_projectile_weapon(4)&&sc_projectile_weapon(16)&&sc_projectile_weapon(19));
    CHECK(!sc_projectile_weapon(25)&&sc_projectile_weapon(48));
    CHECK(sc_weapons[4].flingy==145&&sc_weapons[4].speed==8533&&sc_weapons[4].acceleration==667);
    CHECK(sc_projectile_death_state(4)>0&&sc_projectile_trail_state(4)>0);
    CHECK(sc_projectile_death_state(16)>0&&sc_projectile_death_state(18)>0);
    CHECK(!sc_projectile_trail_repeats(4)&&sc_projectile_trail_repeats(48));
    /* Each of the eleven distinct Death programs with an impact effect
     * emits it before the first wait. The parent stays at the head; the
     * state-entry action starts its child image on the impact tick. */
    static const struct { int weapon, image; } hits[]={
        {4,440},{8,530},{15,530},{16,447},{19,447},{46,510},{48,512},
        {52,512},{66,427},{74,442},{80,427}
    };
    for(size_t i=0;i<sizeof(hits)/sizeof(*hits);++i) {
        int state=sc_projectile_death_state(hits[i].weapon);
        CHECK(state>0&&state<SC_STATES);
        CHECK(states[state].tics>0&&states[state].action);
    }
    CHECK(state_chain_has_sprite(sc_projectile_trail_state(48),"sc-img-513"));
    mobj_t *source=spawn(MT_VULTURE,FIXED2_LIT(8,8),0),*target=spawn(MT_ZEALOT,FIXED2_LIT(12,8),1);
    CHECK(source&&target); source->core.angle=0; sc_start(target);
    sc_mission_t *mission=level.mission;
    if(!mission->terrain)mission->terrain=calloc((size_t)level.width*level.height,sizeof(*mission->terrain));
    CHECK(mission->terrain);
    sc_terrain_t *high=&mission->terrain[L_Index(&level,12,8)];
    sc_terrain_t *low=&mission->terrain[L_Index(&level,8,8)];
    uint16_t original_low=low->vf4[0];low->vf4[0]=0;
    uint16_t original=high->vf4[0],cover=high->cv5;
    high->vf4[0]=SC_TERRAIN_HIGH; mission->rng=1; /* next roll 90 */
    CHECK(sc_projectile_fire(source,&source->info->attack,target));
    mobj_t *probe=P_MobjById(level.next_mobj_id);CHECK(probe&&probe->sc.projectile.missed);P_RemoveMobj(probe);
    high->vf4[0]=0;high->cv5=SC_TERRAIN_COVER;mission->rng=1;
    CHECK(sc_projectile_fire(source,&source->info->attack,target));
    probe=P_MobjById(level.next_mobj_id);CHECK(probe&&probe->sc.projectile.missed);P_RemoveMobj(probe);
    high->cv5=0;mission->rng=0; /* zero roll also misses at zero chance */
    CHECK(sc_projectile_fire(source,&source->info->attack,target));
    probe=P_MobjById(level.next_mobj_id);CHECK(probe&&probe->sc.projectile.missed);P_RemoveMobj(probe);
    high->vf4[0]=original;high->cv5=cover;low->vf4[0]=original_low;
    int shields=target->sc.shields;
    mobj_t *shot=fire(source,target); CHECK(shot&&shot->type_id==MT_SC_PROJECTILE);
    CHECK(target->sc.shields==shields&&shot->sc.projectile.speed==0);
    fixed2_t initial=fixed3_xy(shot->core.position),aim=shot->movement.goal;
    while(shot->missile.age<1){++leveltime;gameinfo->mobj_ticker(shot);}
    CHECK(fixed2_equal(initial,fixed3_xy(shot->core.position)));
    while(shot->missile.age<2){++leveltime;gameinfo->mobj_ticker(shot);}
    CHECK(shot->sc.projectile.speed==667 && shot->core.position.x-initial.x==667*8);
    target->core.position=fixed3_from_fixed2(FIXED2_LIT(16,8),0);
    level.upgrades[sc_weapons[4].upgrade][0].weapon=2; /* evaluated at impact */
    for(int i=0;i<RTS_TICRATE*3&&!shot->remove&&shot->sc.projectile.weapon>=0;i++)flight(shot,1);
    CHECK(!shot->remove&&shot->sc.projectile.weapon==-1&&shot->core.state_id==shot->sc.projectile.death_state);
    mobj_t *grenade_hit=effect_for_image(440);
    CHECK(grenade_hit&&grenade_hit!=shot&&grenade_hit->core.frame==0&&effects_for_image(440)==1);
    CHECK(fixed2_equal(shot->movement.goal,aim));
    CHECK(!shot->remove&&shot->core.sprite_id!=grenade_hit->core.sprite_id);
    CHECK(states[shot->core.state_id].native_wait&&shot->core.tics>0&&shot->core.tics<=2);
    CHECK(finish_actor_wait(shot));
    CHECK(shot->remove&&!grenade_hit->remove&&effects_for_image(440)==1);
    int start_tick=leveltime,native_frames=native_state_duration(grenade_hit);
    CHECK(native_frames>0);
    int expected_end=sc_fixture_native_frame(start_tick,native_frames);
    while(!grenade_hit->remove)CHECK(finish_actor_wait(grenade_hit));
    CHECK(grenade_hit->remove&&leveltime==expected_end&&expected_end-start_tick>=22&&expected_end-start_tick<=24&&
          effects_for_image(440)==0);
    CHECK(target->sc.shields==shields-(24<<8));
    CHECK(target->attack.target==source); /* Shield-only hits still provoke. */

    target->sc.shields=0; target->hp=10;
    shot=fire(source,target); CHECK(shot);
    uint32_t shot_id=shot->id,target_id=target->id;
    P_RemoveMobj(source); CHECK(!shot->target);
    app_t app={0};AiContext ai={0};hudtext_t hud={0};void *saved=NULL;size_t length=0;
    uint32_t hash=G_Consistency();
    CHECK(G_SaveGameBlob(&saved,&length,"projectile",&app,&ai,&hud));
    P_FreeLevel(&level);P_InitThinkers();CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    CHECK(G_LoadGameBlob(saved,length,&app,&ai,&hud));free(saved);
    CHECK(G_Consistency()==hash);
    shot=P_MobjById(shot_id);target=P_MobjById(target_id);
    CHECK(shot&&target&&!shot->target&&shot->attack.target==target);
    flight(shot,RTS_TICRATE*5);
    CHECK(shot->remove&&target->hp<=0&&target->sc.attacker==0);

    source=spawn(MT_VULTURE,FIXED2_LIT(8,8),0);target=spawn(MT_MARINE,FIXED2_LIT(12,8),1);
    mobj_t *cloud=spawn(MT_DARK_SWARM,FIXED2_LIT(12,8),0);
    CHECK(source&&target&&cloud);
    cloud->sc.order.tech=SC_TECH_DARK_SWARM;cloud->sc.timers[SC_TIMER_LIFE]=100;
    int hp=target->hp;
    shot=fire(source,target);CHECK(shot&&shot->sc.projectile.missed);
    cloud->core.position=fixed3_from_fixed2(FIXED2_LIT(20,20),0);
    flight(shot,RTS_TICRATE*5);CHECK(shot->remove&&target->hp==hp);
    target->sc.flags|=SC_INVINCIBLE;
    shot=fire(source,target);CHECK(shot&&!shot->sc.projectile.missed);
    flight(shot,RTS_TICRATE*5);CHECK(shot->remove&&target->hp==hp);

    source=spawn(MT_VULTURE,(fixed2_t){FIXED_FROM_INT(level.width)-SC_PIXELS(21),FIXED_FROM_INT(12)},0);
    target=spawn(MT_MARINE,(fixed2_t){FIXED_FROM_INT(level.width-4),FIXED_FROM_INT(12)},1);
    CHECK(source&&target);source->core.angle=0;
    shot=fire(source,target);CHECK(shot);
    for(int t=0;t<RTS_TICRATE&&!shot->remove&&!shot->missile.wait;t++)flight(shot,1);
    CHECK(!shot->remove&&shot->missile.wait&&shot->core.position.x==FIXED_FROM_INT(level.width)-SC_PIXELS(1));
    int old_age=shot->missile.age;
    while(!shot->remove&&shot->missile.age==old_age)flight(shot,1);
    CHECK(!shot->remove&&shot->sc.projectile.weapon==-1&&shot->core.state_id==shot->sc.projectile.death_state);
    flight(shot,RTS_TICRATE*3);CHECK(shot->remove); /* bounds expiry enters Death on the next native frame */
    int life=sc_weapons[4].lifetime;sc_weapons[4].lifetime=2;
    source=spawn(MT_VULTURE,FIXED2_LIT(4,4),0);target=spawn(MT_MARINE,FIXED2_LIT(20,4),1);
    CHECK(source&&target);source->core.angle=0;
    shot=fire(source,target);CHECK(shot);
    while(shot->missile.age<3)flight(shot,1);
    fixed2_t before=fixed3_xy(shot->core.position);
    while(!shot->remove)flight(shot,1);
    CHECK(shot->missile.age==4 && shot->core.position.x>before.x);
    sc_weapons[4].lifetime=life;
    P_FreeLevel(&level);
    return 0;
}
static int bounce(void) {
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *muta=spawn(MT_MUTALISK,FIXED2_LIT(5,5),0);
    mobj_t *a=spawn(MT_MARINE,FIXED2_LIT(7,5),1),*b=spawn(MT_MARINE,FIXED2_LIT(8,5),1),
           *c=spawn(MT_MARINE,FIXED2_LIT(9,5),1);
    CHECK(muta&&a&&b&&c);P_UpdateSight();
    uint32_t a_id=a->id,b_id=b->id,c_id=c->id;
    int launch_tick=leveltime;
    mobj_t *shot=fire(muta,a);CHECK(shot&&!shot->sc.projectile.missed);
    gameinfo->mobj_ticker(shot); /* consume its birth tic before 24 Hz movement */
    CHECK(sc_projectile_trail_state(48)>0);
    int old_visuals=visuals();
    flight(shot,4);CHECK(visuals()>=old_visuals+2);
    int hp=a->hp;
    int first_hit=-1;
    for(int t=0;t<RTS_TICRATE*5&&!shot->remove&&shot->missile.phase==0;t++) {
        flight(shot,1);
        if(shot->missile.phase==1)first_hit=leveltime==sc_fixture_native_frame(launch_tick,7)?7:-1;
    }
    CHECK(first_hit==7);
    CHECK(!shot->remove&&shot->missile.phase==1&&a->hp==hp-9&&b->hp==hp&&c->hp==hp);
    mobj_t *bounce_hit=effect_for_image(512);CHECK(bounce_hit);
    uint32_t bounce_hit_id=bounce_hit->id;
    CHECK((bounce_hit->traits&MF_RENDERABLE)&&bounce_hit->core.state_id>0&&
          bounce_hit->core.state_id<SC_STATES&&bounce_hit->core.frame>=0);
    CHECK(bounce_hit->core.frame==0&&states[bounce_hit->core.state_id].frame==0);
    CHECK(bounce_hit->core.sprite_id>=SC_TYPES&&bounce_hit->core.sprite_id<gameinfo->sprite_count);
    uint32_t shot_id=shot->id,bounce_hit_hash=G_Consistency();
    app_t bounce_app={0}; AiContext bounce_ai={0}; hudtext_t bounce_hud={0};
    void *bounce_data=NULL;size_t bounce_length=0;
    CHECK(G_SaveGameBlob(&bounce_data,&bounce_length,"Bounce image",&bounce_app,&bounce_ai,&bounce_hud));
    flight(bounce_hit,3);
    CHECK(G_LoadGameBlob(bounce_data,bounce_length,&bounce_app,&bounce_ai,&bounce_hud));
    free(bounce_data);
    shot=P_MobjById(shot_id);bounce_hit=P_MobjById(bounce_hit_id);
    a=P_MobjById(a_id);b=P_MobjById(b_id);c=P_MobjById(c_id);
    CHECK(shot&&bounce_hit&&a&&b&&c&&shot->missile.phase==1&&bounce_hit->core.frame==0&&G_Consistency()==bounce_hit_hash);
    int second_hit=-1;
    for(int t=0;t<RTS_TICRATE*5&&!shot->remove&&shot->missile.phase==1;t++) {
        flight(shot,1);
        if(shot->missile.phase==2)second_hit=leveltime==sc_fixture_native_frame(launch_tick,9)?9:-1;
    }
    CHECK(second_hit==9);
    CHECK(!shot->remove&&shot->missile.phase==2&&b->hp==hp-3&&c->hp==hp);
    CHECK(effects_for_image(512)>=2);
    int final_hit=-1;
    for(int t=0;t<RTS_TICRATE*5&&!shot->remove&&c->hp==hp;t++) {
        flight(shot,1);
        if(c->hp<hp)final_hit=leveltime==sc_fixture_native_frame(launch_tick,11)?11:-1;
    }
    CHECK(!shot->remove&&c->hp==hp-1&&final_hit==11);
    for(int t=0;t<120&&!shot->remove;t++)flight(shot,1);
    CHECK(shot->remove&&c->hp==hp-1);
    bounce_hit=P_MobjById(bounce_hit_id);CHECK(bounce_hit);
    flight(bounce_hit,RTS_TICRATE);
    CHECK(bounce_hit->remove);
    P_RunThinkers();CHECK(!P_MobjById(bounce_hit_id));
    P_FreeLevel(&level);return 0;
}
/* The first bounce target, from a glaive that lands on the first marine at pixel (224, 160):
 * OpenBW's unit finder walks the units' box edges by x. Fresh level per case. */
static int first_bounce(const fixed2_t *at,int count,int *index) {
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *muta=spawn(MT_MUTALISK,FIXED2_LIT(5,5),0),*first=spawn(MT_MARINE,FIXED2_LIT(7,5),1);
    CHECK(muta&&first);
    mobj_t *others[4]={0};
    for(int i=0;i<count;i++){others[i]=spawn(MT_MARINE,at[i],1);CHECK(others[i]);}
    P_UpdateSight();
    mobj_t *shot=fire(muta,first);CHECK(shot&&!shot->sc.projectile.missed);
    CHECK(fixed3_xy(first->core.position).x/SC_PIXELS(1)==224&&fixed3_xy(first->core.position).y/SC_PIXELS(1)==160);
    for(int t=0;t<RTS_TICRATE*5&&!shot->remove&&shot->missile.phase==0;t++)flight(shot,1);
    *index=-1;
    if(!shot->remove&&shot->missile.phase==1)
        for(int i=0;i<count;i++)if(shot->attack.target==others[i])*index=i;
    P_FreeLevel(&level);
    return 0;
}
static int bounce_order(void) {
    const irect_t box=sc_units[MT_MARINE-1].bounds;
    CHECK(box.x==-8&&box.w==17&&box.y==-9&&box.h==20); /* left 8, right 8, up 9, down 10 around the centre */
    int pick=-2;
    /* Both inside the square: the one with the smaller box x wins whichever came first. */
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(9.5,5),FIXED2_LIT(8.5,5)},2,&pick));
    CHECK(pick==1);
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(8.5,5),FIXED2_LIT(9.5,5)},2,&pick));
    CHECK(pick==0);
    /* The box counts, not the centre: 100 pixels east, its left edge is at 316 < 320. */
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(10.125,5)},1,&pick));
    CHECK(pick==0);
    /* 100 pixels north: its bottom edge, 70, is below the square's top, 64. */
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(7,1.875)},1,&pick));
    CHECK(pick==0);
    /* Past the square on either axis there is no bounce: left edge 320 on the east, bottom edge 63 north. */
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(10.25,5)},1,&pick));
    CHECK(pick<0);
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(7,1.65625)},1,&pick));
    CHECK(pick<0);
    /* West of the square by centre (102 pixels), right edge 130 inside it: an entry at x = 130 comes
     * before one at 276 although the east one was created first. */
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(8.875,5),FIXED2_LIT(3.8125,5)},2,&pick));
    CHECK(pick==1);
    /* Entirely west: right edge 126 before the window starts at 128: no entry, no bounce. */
    CHECK(!first_bounce((fixed2_t[]){FIXED2_LIT(3.6875,5)},1,&pick));
    CHECK(pick<0);
    return 0;
}
static int homing(void) {
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *source=spawn(MT_GOLIATH,FIXED2_LIT(5,5),0),*target=spawn(MT_BATTLECRUISER,FIXED2_LIT(8,5),1);
    CHECK(source&&target);source->core.angle=0;
    ((sc_mission_t *)level.mission)->rng=2;
    uint32_t first=level.next_mobj_id+1;
    CHECK(sc_projectile_fire(source,&source->info->air_attack,target));
    mobj_t *a=P_MobjById(first),*b=P_MobjById(first+1);
    CHECK(a&&b&&a->core.angle!=b->core.angle&&!a->sc.projectile.missed&&!b->sc.projectile.missed);
    CHECK(sc_weapons[8].behavior==1&&sc_weapons[8].spin==64);
    fixed2_t destination=FIXED2_LIT(9,6);target->core.position=fixed3_from_fixed2(destination,0);
    int hp=target->hp;
    for(int t=0;t<RTS_TICRATE*5&&(!a->remove||!b->remove);t++) {
        ++leveltime;
        if(!a->remove){P_TickMobjState(a);if(!a->remove)gameinfo->mobj_ticker(a);}
        if(!b->remove){P_TickMobjState(b);if(!b->remove)gameinfo->mobj_ticker(b);}
    }
    CHECK(a->remove&&b->remove&&fixed2_equal(a->movement.goal,destination)&&fixed2_equal(b->movement.goal,destination));
    CHECK(target->hp==hp-2*(10-sc_units[MT_BATTLECRUISER-1].armor));
    P_FreeLevel(&level);return 0;
}
static int bounce_lifetimes(void) {
    CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    mobj_t *source=spawn(MT_MUTALISK,FIXED2_LIT(5,5),0),*target=spawn(MT_MARINE,FIXED2_LIT(7,5),1),
           *next=spawn(MT_MARINE,FIXED2_LIT(8,5),1);
    CHECK(source&&target&&next);P_UpdateSight();
    mobj_t *shot=fire(source,target);CHECK(shot&&!shot->sc.projectile.missed);
    P_RemoveMobj(target);CHECK(!shot->attack.target);
    for(int t=0;t<RTS_TICRATE*5&&!shot->remove&&shot->missile.phase==0;t++)flight(shot,1);
    CHECK(!shot->remove&&shot->missile.phase==1&&shot->attack.target==next);
    flight(shot,RTS_TICRATE*5);CHECK(shot->remove&&next->hp<next->max_hp);
    P_FreeLevel(&level);P_InitThinkers();CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    source=spawn(MT_MUTALISK,FIXED2_LIT(5,5),0);target=spawn(MT_MARINE,FIXED2_LIT(7,5),1);
    next=spawn(MT_MARINE,FIXED2_LIT(8,5),1);CHECK(source&&target&&next);P_UpdateSight();
    shot=fire(source,target);CHECK(shot&&!shot->sc.projectile.missed);
    P_RemoveMobj(source);CHECK(!shot->target);flight(shot,RTS_TICRATE*5);
    CHECK(shot->remove&&target->hp<target->max_hp&&next->hp==next->max_hp);
    P_FreeLevel(&level);return 0;
}
int main(void) {
    CHECK(SDL_Init(SDL_INIT_TIMER|SDL_INIT_VIDEO)==0);
    G_InitGame();P_InitThinkers();CHECK(G_DoLoadLevel(map,&level)&&P_InitSight());
    CHECK(W_LoadAssets(root,&level,"sc-000",&tiles,&fallback));
    CHECK(P_LoadThings(level.map_path)>0);
    mobjlist_t units=P_ListMobjs();
    CHECK(sc_compile_states(root,&level,NULL));
    compiled_state_t *headless=snapshot_states();
    CHECK(headless);
    int headless_sprite_count=gameinfo->sprite_count;
    CHECK(R_InitSprites(root,&level,units.items,units.count,&cache));
    CHECK(same_state_compile(headless,headless_sprite_count));
    free(headless);
    CHECK(!effect_blend());
    CHECK(!building_death());
    P_FreeMobjList(&units);P_FreeThinkers();P_InitThinkers();CHECK(P_InitSight());
    CHECK(!acid_impact());P_FreeThinkers();P_InitThinkers();CHECK(!stationary_hit());
    CHECK(!launch_phases());P_FreeThinkers();P_InitThinkers();CHECK(!laser_visibility());P_FreeThinkers();P_InitThinkers();
    CHECK(!scenario());P_InitThinkers();CHECK(!bounce());P_InitThinkers();CHECK(!trail_lifecycle());P_InitThinkers();CHECK(!homing());
    P_InitThinkers();CHECK(!bounce_lifetimes());P_InitThinkers();CHECK(!bounce_order());
    puts("PASS: native flight delay, acceleration, fixed aim, upgrades, dead shooter and save");
    return 0;
}
