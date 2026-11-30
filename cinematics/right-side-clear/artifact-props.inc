/* Cinema set dressing is submitted to the ordinary, depth-sorted world draw.
 * It has no thinkers, blocking, spawn IDs, team ownership, or combat. Solaris
 * uses both authored SCN sites; the downed Taar saucer and its debris are set
 * dressing made from unchanged native sprite cells. */
enum { WEST_SOLARIS, FAR_SOLARIS, WRECK, CARGO_POD, PANEL_A, PANEL_B, PANEL_C, WRECK_SMOKE, PROP_COUNT };
static mobj_t set_dressing[PROP_COUNT];
static const ivec2_t crash_cell={13,17};

static void set_piece(int prop,int sprite,int frame,ivec2_t cell){
    set_dressing[prop]=(mobj_t){
        .traits=MF_RENDERABLE,
        .core={ .position=fixed3_from_fixed2(fixed2_cell_center(cell),0),
                .sprite_id=sprite, .frame=frame, .render_intensity=16 },
    };
}

static bool read_artifact_sites(const char *root){
    char path[1024],line[256];
    M_PathJoin(path,sizeof path,root,"SCENARIO/HUMAN/HUMAN07.SCN");
    FILE *file=fopen(path,"r");
    if(!file)return false;
    ivec2_t sites[2];
    int records[2]={0};
    int distinct=0;
    while(fgets(line,sizeof line,file)){
        ivec2_t cell;
        int type,team,status,flags;
        if(sscanf(line,"%d %d %d %d %d %d",&cell.x,&cell.y,&type,&team,&status,&flags)!=6 ||
           type!=63 || team!=0 || status!=-1 || flags!=2)continue;
        int found=0;
        while(found<distinct && !ivec2_equal(cell,sites[found]))++found;
        if(found==distinct){
            if(distinct==2){fclose(file);return false;}
            sites[distinct++]=cell;
        }
        ++records[found];
    }
    fclose(file);
    if(distinct!=2 || records[0]!=3 || records[1]!=3)return false;
    const int west=sites[0].x<sites[1].x?0:1;
    set_piece(WEST_SOLARIS,SPR_LENS,0,sites[west]);
    set_piece(FAR_SOLARIS,SPR_LENS,0,sites[1-west]);
    for(int i=0;i<distinct;++i)
        fprintf(stderr,"HUMAN07 native Solaris site (%d,%d), %d type-63 SCN records\n",
                sites[i].x,sites[i].y,records[i]);
    return true;
}

static int lens_first,lens_length,lens_ticks;
static bool setup_artifact_sprites(const char *root,const spritecache_t *cache){
    char path[1024];
    dc_fin_t fin={0};
    if(!read_artifact_sites(root))return false;
    M_PathJoin(path,sizeof path,root,"ANIMATE/LENS.FIN");
    if(!DC_LoadFIN(path,&fin))return false;
    const dc_fin_label_t *stand=DC_FINLabel(&fin,"LENSSTAND0");
    const spritesheet_t *lens=R_StateSprite(cache,gameinfo,SPR_LENS,NULL);
    if(stand && lens){
        const int native_start=SDL_SwapLE16(stand->start);
        lens_first=lens->numlumps+native_start;
        lens_length=SDL_SwapLE16(stand->end)+1-native_start;
        lens_ticks=SDL_SwapLE16(fin.frames[native_start].ticks);
        lens_ticks=((lens_ticks?lens_ticks:15)+3)*15/100; /* Same conversion as dc_info_conv. */
    }
    fprintf(stderr,"Solaris from FIN: asset=%d, label=%d, first=%d, length=%d, ticks=%d, cached frames=%d\n",lens!=NULL,stand!=NULL,lens_first,lens_length,lens_ticks,lens?lens->spritedef.numframes:0);
    DC_FreeFIN(&fin);
    if(!lens || lens_length<1 || lens_ticks<1 ||
       lens_first+lens_length>lens->spritedef.numframes)return false;
    set_piece(WRECK,SPR_SAUC,0,crash_cell);
    set_dressing[WRECK].team=7; /* Preserve the retail sheet’s source-color band. */
    set_piece(CARGO_POD,SPR_CRYO,0,ivec2_add(crash_cell,(ivec2_t){3,-1}));
    set_piece(PANEL_A,SPR_BITS,8,ivec2_add(crash_cell,(ivec2_t){-3,1}));
    set_piece(PANEL_B,SPR_BITS,9,ivec2_add(crash_cell,(ivec2_t){1,-2}));
    set_piece(PANEL_C,SPR_BITS,10,ivec2_add(crash_cell,(ivec2_t){3,1}));
    set_piece(WRECK_SMOKE,SPR_SMOK,3,ivec2_add(crash_cell,(ivec2_t){-1,3}));
    set_dressing[WRECK_SMOKE].core.position.z=FIXED_LIT(0.01);
    for(int i=WRECK;i<PROP_COUNT;++i){
        const spritesheet_t *asset=R_StateSprite(cache,gameinfo,set_dressing[i].core.sprite_id,NULL);
        if(!asset || set_dressing[i].core.frame>=asset->numlumps){
            fprintf(stderr,"Cinematic prop %d (asset %s) frame %d unavailable, cached lumps=%d\n",i,sprnames[set_dressing[i].core.sprite_id],set_dressing[i].core.frame,asset?asset->numlumps:0);
            return false;
        }
    }
    fprintf(stderr,"Film dressing at (%d,%d): native SAUC cell 0, CRYO cell 0, BITS cells 8–10\n",
            crash_cell.x,crash_cell.y);
    return true;
}

static bool append_artifact_sprites(mobjlist_t *list,int frame){
    /* The layout is revealed by the camera cut, never by a prop popping
     * into a continuous shot. Both authored sites remain in every shot. */
    const int count=frame<64*FILM_FPS?WRECK:PROP_COUNT;
    mobj_t **items=realloc(list->items,(size_t)(list->count+count)*sizeof(*items));
    if(!items)return false;
    list->items=items;
    const int animation_tick=frame*1000/(FILM_FPS*WORLD_CLOCK_MS);
    const int lens_frame=lens_first+animation_tick/lens_ticks%lens_length;
    set_dressing[WEST_SOLARIS].core.frame=lens_frame;
    set_dressing[FAR_SOLARIS].core.frame=lens_frame;
    set_dressing[WRECK_SMOKE].core.frame=1+animation_tick/2%7;
    for(int i=0;i<count;++i)list->items[list->count++]=&set_dressing[i];
    return true;
}
