/* A small radio transponder label keeps the two same-model transports
 * identifiable even on a phone and after the first one loses power. */
static void truck_badges(const app_t *app,int scene) {
    if(scene!=0 && scene!=3 && scene!=4)return;
    for(int r=CARGO_A;r<=CARGO_B;++r){
        const mobj_t *m=person(r);
        if(!m)continue;
        float x,y;
        R_MapPositionToScreen(app,&level,m->core.position,&x,&y);
        const ivec2_t p={(int)lroundf(x)+21,(int)lroundf(y)+2};
        rect((irect_t){p.x,p.y,19,17},0x131b21);
        rect((irect_t){p.x,p.y,2,17},r==CARGO_A?0xeabb84:0x98ddd7);
        text(r==CARGO_A?"1":"2",ivec2_add(p,(ivec2_t){5,-1}),12,1,0xf3efdf);
    }
}
