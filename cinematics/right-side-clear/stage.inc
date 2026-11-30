/* HUMAN07 is loaded intact. The cast below are verified SCN actors in the
 * normal retail map load order. No stage spawns, scenery relocations, health
 * buffs, actor replacements or native team reassignment are needed. */
enum {
    MARA, IVO, BASE, CHECK, DRIVER, MEDIC, SPEAKERS,
    CARGO_A=SPEAKERS, CARGO_B, DISH, BEACON, FRONT_POST, FAR_POST,
    BARRACKS, CENTER, INFIRMARY, REAPER, WING_LEFT, WING_RIGHT,
    TURRET, WATCH_A, WATCH_B, WATCH_C, DARK_A, DARK_B, DARK_C, ROLES
};
enum { FILM_FPS=30,LENGTH=360,CUE_COUNT=37 };
typedef struct {int from,duration,speaker;char line[320];} dialogue_t;
static dialogue_t cues[CUE_COUNT];
static const char *const keys[SPEAKERS]={"MARA","IVO","BASE","CHECK","DRIVER","MEDIC"};
static const char *const names[SPEAKERS]={"Mara","Ivo","Dispatch","Checkpoint","Driver","Medic"};
static const uint32_t accent[SPEAKERS]={0xb2e8ef,0xf8d097,0x9dd9ef,0xc4dab5,0xefe4bb,0xbbe8ca};
static spritesheet_t hud_art,chief_art;
static int portraits[SPEAKERS];
static uint32_t actors[ROLES];
typedef struct {int from,light;const char *place;ivec2_t near;} chapter_t;
static const chapter_t chapters[]={
    {0,66,"Base and east road",{24,10}},
    {55,90,"East checkpoint",{19,12}},
    {110,113,"Below the ledge",{24,18}},
    {150,141,"Loading yard",{45,24}},
    {225,162,"East gate",{26,13}},
    {330,159,"Infirmary",{23,9}}
};
enum {CHAPTERS=sizeof chapters/sizeof *chapters};
static ivec2_t stage,explosion_marker;
static int sent_orders,failed_orders,gun_runs,detonations,gate_close;
static bool lead_seen_at_gate;
static int checkpoint_fire,yard_fire,gate_fire;
static int film_second;
static bool antenna_down,driver_saved,cargo_a_down,lead_down,all_safe,cargo_b_moving,has_explosion_marker;
static fixed3_t still_at[128];
static uint32_t still_id[128];
static int still_count,still_checked;

typedef struct {int role,id,type,x,y;} binding_t;
static const binding_t original_cast[]={
    {MARA,23,MT_TROOPER,24,15},{IVO,24,MT_TROOPER,27,15},
    {CARGO_A,26,MT_EXPLOITER,13,11},{CARGO_B,49,MT_EXPLOITER,45,34},
    {DRIVER,50,MT_TROOPER,47,31},{MEDIC,51,MT_TROOPER,41,22},
    {DISH,28,MT_BEACON,17,10}, /* A scenario radio beacon is our east repeater. */
    {BEACON,28,MT_BEACON,17,10},{FRONT_POST,25,MT_MOBILE_TOWER,24,14},
    {FAR_POST,29,MT_MOBILE_TOWER,29,3},{BARRACKS,2,MT_BRRKPOD,24,8},
    {CENTER,1,MT_EXCOPOD,22,8},{INFIRMARY,3,MT_CITY_TOWER,24,9},
    {REAPER,52,MT_REAPER,41,20},{WING_LEFT,48,MT_REAPER,42,34},
    {WING_RIGHT,53,MT_REAPER,55,19},{TURRET,25,MT_MOBILE_TOWER,24,14},
    {WATCH_A,22,MT_MOBILE_TOWER,6,16},{WATCH_B,27,MT_MOBILE_TOWER,15,11},
    {WATCH_C,47,MT_MOBILE_TOWER,45,37},
    {DARK_A,48,MT_REAPER,42,34},{DARK_B,53,MT_REAPER,55,19},
};

static mobj_t *person(int who){return P_MobjById(actors[who]);}
static ivec2_t at_cell(const mobj_t *m){return fixed2_cell(fixed3_xy(m->core.position));}
static ivec2_t spot(int x,int y){return ivec2_add(stage,(ivec2_t){x,y});}
static int distance(ivec2_t a,ivec2_t b){return abs(a.x-b.x)+abs(a.y-b.y);}

static bool bind_cast(void){
    mobjlist_t all=P_ListMobjs();
    for(int i=0;i<all.count;++i){
        mobj_t *u=all.items[i];
        P_MobjSetSelected(u,false);
        /* The scenario continues with explicit cinematic orders instead of
         * unattended auto-acquisition, while normal movement and weapons tick. */
        if(u->traits&MF_ATTACK)u->traits|=MF_NOAUTOTARGET;
        if(!(u->traits&MF_MOBILE) && still_count<(int)(sizeof still_id/sizeof *still_id)){
            still_id[still_count]=u->id;
            still_at[still_count++]=u->core.position;
        }
    }
    P_FreeMobjList(&all);
    for(unsigned i=0;i<sizeof original_cast/sizeof *original_cast;++i){
        const binding_t *b=&original_cast[i];
        mobj_t *u=P_MobjById(b->id);
        if(!u || u->type_id!=b->type || !ivec2_equal(at_cell(u),(ivec2_t){b->x,b->y})){
            fprintf(stderr,"Could not verify native cast actor %d (retail id %d)\n",b->role,b->id);
            return false;
        }
        actors[b->role]=b->id;
        fprintf(stderr,"Bound native actor %u (%s), team %u at %d,%d\n",u->id,u->info->name,u->team,b->x,b->y);
    }
    return true;
}

static void stop(mobj_t *u){
    if(!u)return;
    P_ClearMove(u);
    u->movement.order_id=0;
    u->movement.order_arrived=false;
    u->attack.target=NULL;
    u->core.momentum=fixed3_zero();
}

static void hide(int who,bool hidden){
    mobj_t *u=person(who);
    if(u)P_MobjSetHidden(u,hidden);
}

static bool toward(int who,ivec2_t requested){
    mobj_t *u=person(who);
    if(!u || !(u->traits&MF_MOBILE))return false;
    const int kind=P_MobjMoveClass(u);
    ivec2_t current=P_NavNodeAt(&level,kind,fixed3_xy(u->core.position));
    ivec2_t wanted=P_NavNodeAt(&level,kind,fixed2_cell_center(requested)),reachable;
    if(!P_NavNearestReachable(&level,kind,current,wanted,13,&reachable)){
        fprintf(stderr,"No connected point for %u from (%d,%d) toward %d,%d\n",
                u->id,current.x,current.y,requested.x,requested.y);
        ++failed_orders;
        return false;
    }
    const fixed2_t goal=P_NavNodePoint(&level,kind,reachable);
    if(fixed2_near(goal,fixed3_xy(u->core.position),FIXED_LIT(0.42)))return true;
    ++sent_orders;
    bool done=P_MoveUnitTo(&level,u,goal);
    fprintf(stderr,"Move native %u (%s): %d,%d [%d,%d] %s\n",u->id,u->info->name,
            fixed2_cell(goal).x,fixed2_cell(goal).y,requested.x,requested.y,done?"accepted":"refused");
    failed_orders+=!done;
    return done;
}

static void beside(int actor,int near,int dx,int dy){
    mobj_t *peer=person(near);
    if(peer)toward(actor,ivec2_add(at_cell(peer),(ivec2_t){dx,dy}));
}

static void face(int a,int b){
    mobj_t *u=person(a),*v=person(b);
    if(!u || !v || P_HasMoveOrder(u))return;
    fixed2_t d=fixed2_sub(fixed3_xy(v->core.position),fixed3_xy(u->core.position));
    u->core.angle=angle_from_screen_vector_fixed(d.x,-d.y);
}

static void target(int a,int b){
    mobj_t *u=person(a),*v=person(b);
    if(!u || !v || u->attack.cooldown_left_ms>0 || !P_InAttackRange(u,v) ||
       gameinfo->states[u->core.state_id].group==3 ||
       (u->info->attack.range<=0 && !P_MobjWeapon(u,v)->range))return;
    if(!P_VisibleTo(u,v))return;
    int fire=mobjinfo[u->type_id].missilestate;
    if(fire<=S_NULL)return;
    face(a,b);
    u->attack.target=v;
    P_SetMobjState(u,fire);
    ++gun_runs;
    if(film_second<110) ++checkpoint_fire;
    else if(film_second<225) ++yard_fire;
    else ++gate_fire;
    const ivec2_t at=at_cell(u),hit=at_cell(v);
    fprintf(stderr,"Native attack shot: %s at %d,%d sees %s at %d,%d\n",u->info->name,at.x,at.y,v->info->name,hit.x,hit.y);
}

static void impact_at(ivec2_t c,int owner){
    /* Ordinary native artillery FX at verified on-screen actor or terrain
     * locations. The source hit is narrated by the film, not a new unit. */
    mobj_t *effect=P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(c),0),MT_CANNONBALL);
    if(!effect)return;
    effect->owner=effect->team=owner;
    effect->missile.damage=0;
    S_ActorSound(effect,SE_EXPLODE);
    P_SetMobjState(effect,S_ARTILLERY_IMPACT);
    ++detonations;
}

static bool same_foundations(void){
    bool unchanged=true;
    mobjlist_t all=P_ListMobjs();
    for(int i=0;i<still_count;++i){
        mobj_t *a=NULL;
        for(int j=0;j<all.count;++j)if(all.items[j]->id==still_id[i]){
            a=all.items[j];
            break;
        }
        if(!a) {
            if(still_id[i]!=28) unchanged=false; /* Authored beacon destroyed on screen. */
            continue;
        }
        if(a->core.position.x!=still_at[i].x || a->core.position.y!=still_at[i].y ||
           a->core.position.z!=still_at[i].z) {
            fprintf(stderr,"Native immobile actor %u changed origin\n",still_id[i]);
            unchanged=false;
        } else ++still_checked;
    }
    P_FreeMobjList(&all);
    return unchanged;
}

static void stage_next(int shot){
    stage=chapters[shot].near;
    fprintf(stderr,"Camera chapter %d near (%d,%d): %s; no scene reset\n",shot+1,stage.x,stage.y,chapters[shot].place);
}

typedef struct {int at,who,x,y;} movement_t;
static const movement_t route[]={
    {11,MARA,29,15},{12,IVO,31,15},{23,MARA,28,13},{24,IVO,30,12},
    {33,CARGO_A,24,13},{34,CARGO_B,43,26},{46,MARA,23,13},{47,IVO,24,14},
    {56,MARA,19,12},{56,IVO,20,11},{65,MARA,18,11},{69,IVO,19,10},
    {61,REAPER,27,12},{73,REAPER,24,13},{78,REAPER,21,13},{92,MARA,23,13},{93,IVO,24,13},
    {95,MARA,22,17},{96,IVO,23,17},{106,MARA,25,16},{108,IVO,24,16},
    {110,REAPER,30,17},{117,MARA,27,19},{126,IVO,28,19},
    {132,CARGO_A,40,22},{138,REAPER,45,22},{143,DRIVER,40,22},
    {144,MARA,37,21},{145,IVO,37,23},{147,CARGO_B,43,24},
    {152,MARA,39,22},{156,IVO,39,24},{163,CARGO_A,41,22},{167,CARGO_B,44,24},
    {175,IVO,42,25},{183,MARA,42,22},{190,IVO,44,21},
    {202,CARGO_B,33,16},{203,IVO,37,20},{204,MARA,38,18},
    {211,CARGO_B,28,15},{212,IVO,33,16},{214,MARA,35,16},
    {225,CARGO_B,29,14},{225,MEDIC,25,11},{231,IVO,29,18},{233,MARA,29,17},
    {238,CARGO_B,25,11},{239,REAPER,33,14},{242,REAPER,29,14},
    {246,IVO,27,16},{247,MARA,26,17},{254,CARGO_B,20,10},
    {260,IVO,26,15},{261,MARA,25,15},{285,MARA,21,15},{287,IVO,22,16},
    {293,MARA,21,11},{294,IVO,23,11},{314,DARK_A,34,17},{318,DARK_B,36,13},
    {331,MEDIC,24,11},{338,IVO,23,10},{342,MARA,22,11},
};

static void reenact(int sec){
    film_second=sec;
    for(unsigned i=0;i<sizeof route/sizeof *route;++i)
        if(route[i].at==sec)toward(route[i].who,(ivec2_t){route[i].x,route[i].y});
    if(sec==84||sec==88||sec==100||sec==170||sec==188||sec==206||sec==217||sec==225||sec==240||sec==274||sec==284) {
        const mobj_t *lead=person(REAPER);
        if(lead) fprintf(stderr,"At %d: authored Reaper HP=%d and at %d,%d\n",sec,lead->hp,at_cell(lead).x,at_cell(lead).y);
        else fprintf(stderr,"At %d: authored Reaper absent\n",sec);
    }
    switch(sec){
    case 65: {
        mobj_t *scout=person(MARA);
        if(scout && !P_HasMoveOrder(scout)) {
            const fixed2_t to_wreck=fixed2_sub(fixed2_cell_center((ivec2_t){13,17}),fixed3_xy(scout->core.position));
            scout->core.angle=angle_from_screen_vector_fixed(to_wreck.x,-to_wreck.y);
        }
        break;
    }
    case 80: {
        const mobj_t *a=person(MARA),*b=person(REAPER);
        if(a&&b)DC_SetAlliance(a->team,b->team,0,false); /* Betrayal at the scripted ambush. */
        break;
    }
    case 88: {
        mobj_t *relay=person(BEACON);
        if(!relay)break;
        const ivec2_t p=at_cell(relay);
        impact_at(p,1);
        P_DamageMobj(relay,person(REAPER),relay->hp+1);
        antenna_down=!person(BEACON);
        fprintf(stderr,"The authored relay at (%d,%d) is down: %d\n",p.x,p.y,antenna_down);
        break;
    }
    case 107:
        if(person(REAPER))person(REAPER)->attack.target=NULL;
        if(person(IVO))person(IVO)->attack.target=NULL;
        break;
    case 158:
        /* Boarding does not recreate the actual scenario actor. */
        if(person(DRIVER)&&person(CARGO_A)&&distance(at_cell(person(DRIVER)),at_cell(person(CARGO_A)))<=3)
            hide(DRIVER,true);
        break;
    case 170:beside(REAPER,CARGO_A,1,0);break;
    case 174:target(REAPER,CARGO_A);break;
    case 175: {
        mobj_t *u=person(CARGO_A);
        if(!u)break;
        stop(u);
        if(u->hp>170)P_DamageMobj(u,person(REAPER),u->hp-170);
        fprintf(stderr,"First authored vehicle disabled at native position (%d,%d), HP=%d\n",
                at_cell(u).x,at_cell(u).y,u->hp);
        break;
    }
    case 181:hide(DRIVER,false);beside(DRIVER,CARGO_A,0,1);break;
    case 188:beside(DRIVER,CARGO_B,0,1);break;
    case 191:
        if(person(REAPER)) { stop(person(REAPER)); toward(REAPER,(ivec2_t){47,17}); }
        break;
    case 199: {
        mobj_t *driver=person(DRIVER),*rear=person(CARGO_B);
        const int gap=driver&&rear?distance(at_cell(driver),at_cell(rear)):99;
        driver_saved=gap<=3;
        if(driver_saved){stop(driver);hide(DRIVER,true);}
        fprintf(stderr,"Native driver to rear truck gap=%d (transfer %d)\n",gap,driver_saved);
        break;
    }
    case 218: {
        mobj_t *a=person(CARGO_A),*b=person(CARGO_B);
        if(!a||!b||!driver_saved)break;
        const int distance_apart=distance(at_cell(a),at_cell(b));
        cargo_b_moving=distance_apart>=6;
        if(!cargo_b_moving)break;
        explosion_marker=at_cell(a);
        has_explosion_marker=true;
        impact_at(explosion_marker,1);
        P_DamageMobj(a,person(REAPER),a->hp+1);
        cargo_a_down=!person(CARGO_A);
        fprintf(stderr,"First empty vehicle exploded %d cells from the evacuated second vehicle\n",distance_apart);
        break;
    }
    case 268:beside(REAPER,TURRET,4,0);break;
    case 274:
        lead_seen_at_gate=person(REAPER)&&person(TURRET)&&P_VisibleTo(person(TURRET),person(REAPER));
        fprintf(stderr,"Turret sees the still-live native Reaper at the gate: %d\n",lead_seen_at_gate);
        target(TURRET,REAPER);
        break;
    case 284: {
        mobj_t *v=person(REAPER);
        if(v)P_DamageMobj(v,person(TURRET),v->hp+1);
        lead_down=lead_seen_at_gate&&!person(REAPER);
        break;
    }
    case 298: {
        mobj_t *a=person(MARA),*b=person(IVO),*truck=person(CARGO_B);
        all_safe=a&&b&&truck&&at_cell(a).x<25&&at_cell(b).x<25&&at_cell(truck).x<25;
        fprintf(stderr,"Reached west compound: Mara %d, Ivo %d, truck %d, all safe %d\n",
            a?at_cell(a).x:-1,b?at_cell(b).x:-1,truck?at_cell(truck).x:-1,all_safe);
        break;
    }
    case 301:
        if(all_safe)gate_close=sec;
        break;
    case 309:
        /* Move the boarded actor along the same corridor off-camera. */
        beside(DRIVER,CARGO_B,1,-1);
        break;
    case 331:hide(DRIVER,false);beside(MEDIC,DRIVER,1,0);break;
    case 334:face(MEDIC,DRIVER);break;
    case 339:face(IVO,MARA);break;
    case 345:face(MARA,IVO);break;
    }
}

static void quiet_unscripted_attacks(void){
    const int roles[]={MARA,IVO,REAPER,TURRET,WATCH_A,WATCH_B,WATCH_C};
    for(unsigned i=0;i<sizeof roles/sizeof *roles;++i){
        mobj_t *u=person(roles[i]);
        if(u && gameinfo->states[u->core.state_id].group!=3)u->attack.target=NULL;
    }
}

static void exchange(int frame){
    int sec=frame/FILM_FPS,sub=frame%FILM_FPS;
    if(sec>=88&&sec<97){
        if(sub==4&&sec==93)target(REAPER,IVO);
        if(sub==11&&sec==91)target(IVO,REAPER);
        if(sub==18&&sec==92)target(MARA,REAPER);
    }
    if(sec>=172&&sec<193){
        if(sub==4&&(sec==173||sec==184))target(REAPER,sec<175?CARGO_A:MARA);
        if(sub==12&&sec==178)target(IVO,REAPER);
        if(sub==23&&sec==185)target(MARA,REAPER);
    }
    if(sec>=251&&sec<293){
        if(sub==4&&sec%4==1)target(REAPER,TURRET);
        if(sub==13&&sec==255)target(IVO,REAPER);
        if(sub==22&&sec==256)target(MARA,REAPER);
        if(sec>=274&&sec<280&&sub==5&&sec%2==0)target(TURRET,REAPER);
    }
    if(sec==276&&sub==9&&person(REAPER))impact_at(at_cell(person(REAPER)),0);
}

static bool load_film(const char *root){
    const char *source=getenv("OPEN_RTS_FILM_CUES");
    FILE *file=source?fopen(source,"r"):NULL;
    if(!file)return false;
    char row[512],key[12];
    for(int i=0;i<CUE_COUNT;++i){
        dialogue_t *d=&cues[i];
        if(!fgets(row,sizeof row,file)||sscanf(row,"%d\t%d\t%11[A-Z]\t%319[^\r\n]",
            &d->from,&d->duration,key,d->line)!=4){fclose(file);return false;}
        int who=0;
        while(who<SPEAKERS&&strcmp(key,keys[who]))++who;
        if(who==SPEAKERS||d->from+d->duration>LENGTH||
            (i&&d->from<cues[i-1].from+cues[i-1].duration)){fclose(file);return false;}
        d->speaker=who;
    }
    fclose(file);
    char path[1024];
    M_PathJoin(path,sizeof path,root,"INTRFACE/MAINBUT.SPR");
    if(!DC_LoadSpriteImage(path,&hud_art))return false;
    M_PathJoin(path,sizeof path,root,"INTRFACE/HCOM.SPR");
    if(!DC_LoadSpriteImage(path,&chief_art))return false;
    const int controls[SPEAKERS]={89,89,-1,-1,87,89};
    for(int i=0;i<SPEAKERS;++i){
        if(controls[i]<0){portraits[i]=3;continue;}
        const StaticProductDefinition *p=G_ModelProductByUIId(NULL,controls[i]);
        if(!p||p->icon_frame<0||p->icon_frame>=hud_art.numlumps)return false;
        portraits[i]=p->icon_frame;
    }
    return bind_cast();
}
