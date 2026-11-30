void CaptureFrame(const char *,int,int,const uint8_t *,const uint32_t *);
void CaptureFinish(void);
void CaptureDialogue(int);
void CaptureCough(void);
void CaptureTread(void);

#include "stage.inc"
#include "artifact-props.inc"

typedef struct {const uint8_t *pixels; int width,height;} FilmGlyphs;
FilmGlyphs FilmText(const char *,int,int);

static uint8_t color(uint32_t rgb){return V_NearestIndex(0xff000000u|rgb);}
static void rect(irect_t r,uint32_t rgb){V_FillRect(r,color(rgb));}

static int clamp(int x,int low,int high){
    if(x<low)return low;
    return x>high?high:x;
}

static void ink(FilmGlyphs mask,ivec2_t at,uint32_t rgb){
    if(!mask.pixels || at.x<0 || at.y<0 ||
       at.x+mask.width>screens[0].w || at.y+mask.height>screens[0].h)return;
    uint8_t strong=color(rgb),soft=color(((rgb&0xfefefeu)>>1)+0x0c1014);
    for(int y=0;y<mask.height;++y){
        uint8_t *dst=screens[0].pixels+(size_t)(at.y+y)*screens[0].w+at.x;
        const uint8_t *src=mask.pixels+(size_t)y*mask.width;
        for(int x=0;x<mask.width;++x)
            if(src[x]>90)dst[x]=src[x]>198?strong:soft;
    }
}

static void text(const char *s,ivec2_t at,int px,int weight,uint32_t rgb) {
    ink(FilmText(s,px,weight),at,rgb);
}

typedef struct {int time,role,second; int dx,dy;} mark_camera_t;
static const mark_camera_t shots[]={
    {0,CENTER,CARGO_A,1,0},{6,MARA,CARGO_A,1,1},{12,IVO,MARA,0,0},{19,CARGO_B,CARGO_B,0,-6},{26,MARA,IVO,1,0},
    {34,CARGO_A,CENTER,2,1},{40,ROLES+WEST_SOLARIS,ROLES+WEST_SOLARIS,7,5},{44,BEACON,MARA,1,2},
    {51,IVO,MARA,2,2},{55,DISH,FRONT_POST,0,0},{64,ROLES+WRECK,MARA,0,2},
    {71,IVO,MARA,4,2},{80,DISH,IVO,0,1},{84,REAPER,DISH,0,1},{88,DISH,REAPER,-2,1},
    {94,MARA,REAPER,0,1},{99,IVO,REAPER,1,1},{104,IVO,MARA,-2,-1},
    {110,MARA,IVO,3,2},{114,REAPER,IVO,2,1},{121,IVO,MARA,0,1},{129,ROLES+WRECK,ROLES+CARGO_POD,0,2},{135,MARA,IVO,-2,0},
    {139,IVO,MARA,-2,-1},{147,MARA,IVO,-2,-1},
    {150,CARGO_A,CARGO_B,2,1},{155,CARGO_A,CARGO_B,2,1},{165,CARGO_B,IVO,2,0},
    {171,CARGO_A,REAPER,2,1},{176,CARGO_A,MARA,1,1},{182,DRIVER,CARGO_A,1,1},
    {189,IVO,REAPER,1,1},{195,DRIVER,CARGO_B,1,1},{201,CARGO_B,FAR_POST,2,1},
    {210,CARGO_B,IVO,1,1},{216,CARGO_A,REAPER,0,0},{222,CARGO_B,MARA,1,1},
    {225,CARGO_B,TURRET,-3,1},{234,CARGO_B,FRONT_POST,-2,1},{244,REAPER,CARGO_B,0,2},
    {250,IVO,MARA,-2,0},{259,TURRET,CARGO_B,2,1},{268,REAPER,TURRET,0,1},
    {274,TURRET,REAPER,0,1},{281,REAPER,TURRET,0,1},{287,MARA,IVO,-2,-1},
    {295,CENTER,FRONT_POST,1,0},{301,CENTER,FRONT_POST,1,0},
    {309,TURRET,FRONT_POST,2,2},{315,DARK_A,DARK_B,1,0},{318,DARK_A,DARK_B,2,0},
    {330,MEDIC,DRIVER,0,1},{338,IVO,DRIVER,0,1},{344,MARA,IVO,0,1},
    {349,CENTER,FRONT_POST,0,0},{355,CENTER,BARRACKS,0,0}
};

static bool anchor(int role,fvec2_t *p) {
    const mobj_t *actor=role>=ROLES?&set_dressing[role-ROLES]:person(role);
    if(!actor || P_MobjIsHidden(actor))return false;
    *p=fixed3_xy_to_fvec2(actor->core.position);
    return true;
}

static void camera(app_t *app,int frame,bool cut) {
    const int sec=frame/FILM_FPS;
    unsigned i=0;
    while(i+1<sizeof shots/sizeof *shots && sec>=shots[i+1].time)++i;
    const mark_camera_t *shot=&shots[i];
    fvec2_t aim=fvec2_cell_center(stage),also;
    bool first=anchor(shot->role,&aim);
    if(anchor(shot->second,&also))
        aim=first?fvec2_add(aim,fvec2_scale(fvec2_sub(also,aim),0.42f)):also;
    aim=fvec2_add(aim,(fvec2_t){shot->dx,shot->dy});
    if(sec>=218 && sec<222 && has_explosion_marker) aim=fvec2_cell_center(explosion_marker);
    fvec2_t previous=app->cam;
    focus_camera_on_grid(app,&level,aim.x,aim.y);
    R_ClampCamera(app,&level,app->win.w,app->win.h);
    if(!cut)app->cam=fvec2_add(previous,fvec2_scale(fvec2_sub(app->cam,previous),0.073f));
}

static void wrap(const char *src,char out[390]){
    enum {MAX_COLUMNS=34};
    size_t bytes=0;
    int columns=0;
    while(*src && bytes<385){
        const char *end=src;
        int n=0;
        while(*end && *end!=' '){
            if(((unsigned char)*end&0xc0)!=0x80)++n;
            ++end;
        }
        if(columns){
            const bool newline=columns+n+1>MAX_COLUMNS;
            out[bytes++]=newline?'\n':' ';
            columns=newline?0:columns+1;
        }
        size_t len=(size_t)(end-src);
        if(bytes+len>=385)break;
        memcpy(out+bytes,src,len);
        bytes+=len;
        columns+=n;
        src=*end?end+1:end;
    }
    out[bytes]=0;
}

static void portrait(int who,irect_t dst){
    const spritesheet_t *sheet=(who==BASE || who==CHECK)?&chief_art:&hud_art;
    int cell=portraits[who];
    irect_t raw=sheet->cells[cell].rect;
    rect(dst,0x121d24);
    if(raw.w>0 && raw.h>0){
        int cw=dst.w,ch=dst.h;
        if(raw.w>=raw.h)ch=dst.w*raw.h/raw.w;
        else cw=dst.h*raw.w/raw.h;
        irect_t at={dst.x+(dst.w-cw)/2,dst.y+(dst.h-ch)/2,cw,ch};
        V_DrawSpriteCellScaled(at,sheet,cell,&raw,V_RemapPalette(sheet->source_palette),0);
    }
    V_DrawRectOutline(dst,color(0x628088));
}

static bool bubble(const app_t *app,const dialogue_t *cue,float elapsed){
    enum {X=22,Y=61,PAD=11,FACE=57};
    char rows[390];
    wrap(cue->line,rows);
    FilmGlyphs label=FilmText(names[cue->speaker],20,1);
    FilmGlyphs body=FilmText(rows,27,0);
    const int content=body.width>label.width?body.width:label.width;
    const int w=content+FACE+3*PAD;
    const int h=label.height+body.height+2*PAD;
    if(!body.pixels || w>670 || h>181){
        fprintf(stderr,"Caption does not fit %dx%d, %s\n",w,h,cue->line);
        return false;
    }
    const int y=cue->speaker==BASE?app->win.h-h-26:Y;
    const int bottom=y+h-1;
    rect((irect_t){X+3,y+4,w,h},0x070b0f);
    rect((irect_t){X,y,w,h},0x101b22);
    V_DrawRectOutline((irect_t){X,y,w,h},color(0x67838d));
    const uint32_t a=accent[cue->speaker];
    rect((irect_t){X+1,y+1,3,h-2},a);
    portrait(cue->speaker,(irect_t){X+PAD,y+PAD,FACE,FACE});
    ivec2_t top={X+FACE+2*PAD,y+PAD};
    ink(label,top,a);
    ink(body,ivec2_add(top,(ivec2_t){0,label.height}),0xf7fbfc);
    if(cue->speaker==CHECK){
        for(int i=0;i<4;++i) {
            int x=X+w-19+i*3,thick=3+(int)(elapsed*32+i*3)%9;
            rect((irect_t){x,bottom-5-thick,2,thick},0x81c5a7);
        }
        return true;
    }
    if(cue->speaker==BASE)return true;
    const mobj_t *speaker=person(cue->speaker);
    if(!speaker || P_MobjIsHidden(speaker))return true;
    float fx,fy;
    R_MapPositionToScreen(app,&level,speaker->core.position,&fx,&fy);
    ivec2_t foot={(int)lroundf(fx),(int)lroundf(fy)-21};
    if(foot.x<X+14 || foot.x>=X+w-14 || foot.y<bottom+8 || foot.y>bottom+42)return true;
    V_DrawLine((ivec2_t){foot.x-7,bottom},foot,color(0x67838d));
    V_DrawLine((ivec2_t){foot.x+7,bottom},foot,color(0x67838d));
    for(int i=-6;i<=6;++i)V_DrawLine((ivec2_t){foot.x+i,bottom},(ivec2_t){foot.x,foot.y-1},color(0x101b22));
    return true;
}

static void channel(const app_t *app,const char *main,const char *detail,
                    uint32_t a,int y,float pulse){
    FilmGlyphs first=FilmText(main,18,1),second=FilmText(detail,15,0);
    const int w=(first.width>second.width?first.width:second.width)+31;
    const int x=app->win.w-w-23;
    const int h=first.height+second.height+15;
    rect((irect_t){x+2,y+4,w,h},0x080c0f);
    rect((irect_t){x,y,w,h},0x122129);
    rect((irect_t){x,y,3,h},a);
    ink(first,(ivec2_t){x+10,y+7},a);
    ink(second,(ivec2_t){x+10,y+7+first.height},0xe2eff0);
    if(pulse>=0) {
        int step=(int)(pulse*30);
        for(int i=0;i<3;++i){
            int amp=3+(step+i*2)%10;
            rect((irect_t){x+w-13+i*3,y+h-6-amp,2,amp},a);
        }
    }
}

static ivec2_t ground_screen(const app_t *app,fvec2_t cell){
    float x,y;
    R_MapToScreen(app,&level,cell.x,cell.y,&x,&y);
    return (ivec2_t){(int)lroundf(x),(int)lroundf(y)};
}

static void headlamps(const app_t *app,int frame){
    if(frame<313*FILM_FPS || frame>=330*FILM_FPS)return;
    for(int role=DARK_A;role<=DARK_C;++role){
        const mobj_t *a=person(role);
        if(!a || P_MobjIsHidden(a))continue;
        float x,y;
        R_MapPositionToScreen(app,&level,a->core.position,&x,&y);
        ivec2_t c={(int)lroundf(x)-11,(int)lroundf(y)-5};
        for(int i=-1;i<=1;i+=2){
            ivec2_t lamp=ivec2_add(c,(ivec2_t){-i*4,6*i});
            uint8_t lead=color(0xd4aa81);
            V_DrawLine(lamp,ivec2_add(lamp,(ivec2_t){-37,9*i}),lead);
            rect((irect_t){lamp.x-2,lamp.y-2,4,4},0xf8e9aa);
        }
    }
}

#include "truck-badge.inc"

static void display(const app_t *app,int scene,int frame){
    const int sec=frame/FILM_FPS;
    if(scene > 0 && sec-chapters[scene].from<7){
        FilmGlyphs name=FilmText(chapters[scene].place,16,1);
        rect((irect_t){22,20,name.width+22,26},0x111c24);
        rect((irect_t){22,20,2,26},0x96cfd7);
        ink(name,(ivec2_t){33,23},0xd2eced);
    }
    const int radios[]={44,58,350};
    for(unsigned i=0;i<sizeof radios/sizeof *radios;++i){
        int offset=frame-radios[i]*FILM_FPS;
        if(offset< -24 || offset>=5*FILM_FPS)continue;
        channel(app,i==2?"North Post":"East Crossing",
             "Channel Open",0xabd1b7,24,(float)(offset+24)/FILM_FPS);
    }
    if(sec>=40 && sec<44){
        const mobj_t *site=&set_dressing[WEST_SOLARIS];
        float x,y;
        R_MapPositionToScreen(app,&level,site->core.position,&x,&y);
        const ivec2_t mid={(int)lroundf(x),(int)lroundf(y)-7};
        const uint8_t line=color(0xdac197);
        for(int side=-1;side<=1;side+=2){
            const ivec2_t edge=ivec2_add(mid,(ivec2_t){side*32,0});
            for(int vertical=-1;vertical<=1;vertical+=2){
                const ivec2_t corner=ivec2_add(edge,(ivec2_t){0,vertical*25});
                V_DrawLine(corner,ivec2_add(corner,(ivec2_t){-side*8,0}),line);
                V_DrawLine(corner,ivec2_add(corner,(ivec2_t){0,-vertical*8}),line);
            }
        }
    }
    if(sec>=88 && sec<103)
        channel(app,"East Crossing","Signal Lost",0xf0b59f,24,-1);
    if(sec>=176 && sec<207)
        channel(app,"Loading Yard","Lead Transport Disabled",0xf0c5a3,24,-1);
    if(sec>=301 && sec<316)
        channel(app,"Base","Gate Closed",0xb8e1c7,24,-1);
    if(sec>=356)
        V_FillRectTranslucent((irect_t){0,0,app->win.w,app->win.h},
            (uint32_t)clamp(45+(frame-356*FILM_FPS)*12,0,255)<<24);
}

static bool proof_time(int second) {
    static const int anchors[]={0,3,20,15,37,40,42,44,58,64,65,74,85,88,89,97,103,108,115,130,132,
        137,144,155,171,176,183,191,199,205,216,218,219,225,249,259,274,278,
        286,298,303,315,322,333,339,345,350,358};
    for(unsigned i=0;i<sizeof anchors/sizeof *anchors;++i)if(anchors[i]==second)return true;
    return false;
}

static int cough_frame(int frame){
    return frame==44*FILM_FPS-24 || frame==58*FILM_FPS-24 || frame==350*FILM_FPS-24;
}

static bool film_record(app_t *app,renderer_t *renderer,const tileset_t *tileset,
                        const spritesheet_t *sprite,spritecache_t *cache,
                        const char *root,const char *path){
    const char *proof=getenv("OPEN_RTS_FILM_PROOFS");
    const char *range=getenv("OPEN_RTS_FILM_PREVIEW");
    int frames=range?atoi(range)*FILM_FPS:LENGTH*FILM_FPS;
    if(frames<=0 || frames>LENGTH*FILM_FPS || !load_film(root) || !setup_artifact_sprites(root,cache))return false;
    stage_next(0);
    level.player_teams=false;
    level.daylight.duration=0;
    int scene=0,cue=0,voiced=0;
    for(int frame=0;frame<frames;++frame){
        int sec=frame/FILM_FPS;
        bool start=!(frame%FILM_FPS);
        bool cut=!frame;
        quiet_unscripted_attacks();
        if(start && scene+1<CHAPTERS && sec==chapters[scene+1].from){
            stage_next(++scene);
            cut=true;
        }
        if(start) {
            reenact(sec);
            for(unsigned i=0;i<sizeof shots/sizeof *shots;++i)
                if(shots[i].time==sec)cut=true;
        }
        if(!proof && cough_frame(frame))CaptureCough();
        if(!proof && frame==111*FILM_FPS)CaptureTread();
        level.daylight.weight=chapters[scene].light;
        exchange(frame);
        P_Ticker();
        P_UpdateSight();
        if(cue<CUE_COUNT && sec>=cues[cue].from+cues[cue].duration)++cue;
        const dialogue_t *line=(cue<CUE_COUNT && sec>=cues[cue].from)?&cues[cue]:NULL;
        if(start && line && sec==line->from) {
            if(!proof)CaptureDialogue(cue+1);
            ++voiced;
        }
        const bool roster_changed=start && (sec==84||sec==170||sec==242||sec==313);
        if(cut || roster_changed){
            mobjlist_t all=P_ListMobjs();
            bool ok=R_InitSprites(root,&level,all.items,all.count,cache);
            P_FreeMobjList(&all);
            if(!ok)fprintf(stderr,"Incomplete sprite cache at %ds\n",sec);
        }
        camera(app,frame,cut);
        const bool save=proof && start && proof_time(sec);
        if(proof && !save) {
            if(line && start && sec==line->from && !bubble(app,line,0.f))return false;
            continue;
        }
        app->ticks_ms=(uint32_t)((uint64_t)frame*1000/FILM_FPS);
        S_UpdateSounds(app,&level);
        renderer_begin_frame(renderer,(SDL_Color){10,13,17,255});
        V_SetClip((irect_t){0,0,app->win.w,app->win.h});
        R_DrawLevel(app,&level,tileset);
        uint32_t *sight=level.sight.cells;
        level.sight.cells=NULL; /* The camera is not tied to a team's vision. */
        mobjlist_t all=P_ListMobjs();
        if(!append_artifact_sprites(&all,frame)){P_FreeMobjList(&all);return false;}
        R_RenderPlayerView(app,&level,tileset,all.items,all.count,sprite,cache,gameinfo,app->ticks_ms);
        P_FreeMobjList(&all);
        level.sight.cells=sight;
        if(scene>=1 && scene<=4) {
            uint32_t filter=scene==2?0x76131a27u:scene==4?0x37101821u:0x2516222bu;
            V_FillRectTranslucent((irect_t){0,0,app->win.w,app->win.h},filter);
        }
        headlamps(app,frame);
        truck_badges(app,scene);
        display(app,scene,frame);
        if(line && !bubble(app,line,(float)frame/FILM_FPS-line->from))return false;
        V_SetClip((irect_t){0});
        if(save){
            char label[1024];
            snprintf(label,sizeof label,"%s/t%03d.bmp",proof,sec);
            if(!I_SaveScreenshot(label))return false;
        }
        if(!proof)CaptureFrame(path,screens[0].w,screens[0].h,screens[0].pixels,vpalette);
    }
    const bool native_static=same_foundations();
    fprintf(stderr,"Native visible attacks: checkpoint %d, yard %d, gate %d.\n",checkpoint_fire,yard_fire,gate_fire);
    fprintf(stderr,"Retained %d of %d original immobile origins; authored beacon loss=%d. Actors unchanged by camera cuts.\n",still_checked,still_count,antenna_down);
    if(!proof)CaptureFinish();
    fprintf(stderr,"Right Clear: %d frames, %d/%d cues, %d/%d moves, %d attack starts, %d authored impacts\n",
            frames,voiced,CUE_COUNT,sent_orders-failed_orders,sent_orders,gun_runs,detonations);
    fprintf(stderr,"Continuity: antenna down %d, driver transferred %d, second truck away %d, empty truck down %d, lead Reaper down %d, gate %d, rescue %d.\n",
            antenna_down,driver_saved,cargo_b_moving,cargo_a_down,lead_down,gate_close,all_safe);
    R_FreeSprite(&hud_art);
    R_FreeSprite(&chief_art);
    return range || (native_static && voiced==CUE_COUNT && antenna_down && driver_saved && cargo_b_moving &&
        cargo_a_down && lead_down && all_safe && gate_close==301 && gun_runs>=4);
}
