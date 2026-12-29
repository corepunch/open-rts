#include "sc_local.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
uint32_t sc_palette[256];
/* The combined installation keeps differing Brood War files separately.
 * The retail expansion CHKs start with TYPE RAWB, unlike the base maps. */
static bool expansion_map(void) {
    const sc_mission_t *mission = level.mission;
    if (!mission || mission->file.size < 12) return false;
    const uint8_t *data = mission->file.bytes;
    return !memcmp(data,"TYPE",4) && read_u32_le(data + 4) == 4 && !memcmp(data + 8,"RAWB",4);
}

void sc_asset_path(char *path,size_t size,const char *root,const char *name) {
    static const char *const dirs[] = {"broodwar/native", "broodwar/install", "native", "install"};
    for (int i = expansion_map() ? 0 : 2; i < 4; ++i) {
        int n = snprintf(path,size,"%s/%s/%s",root,dirs[i],name);
        if (n < 0 || (size_t)n >= size) continue;
        for (char *p = path + strlen(root) + 1; *p; ++p) {
            if (*p == '\\') *p = '/';
            *p = (char)tolower((unsigned char)*p);
        }
        if (i == 3 || !access(path,R_OK)) return;
    }
    if (size) *path = 0;
}
bool sc_read(const char *root,const char *name,blob_t *out) {
    char path[2048];sc_asset_path(path,sizeof(path),root,name);
    return W_ReadFile(path,out);
}
bool sc_decode_grp(const blob_t *file,const uint32_t *palette,bool turns,spritesheet_t *out) {
    memset(out,0,sizeof(*out));
    if(!file||file->size<6) return false;
    const uint8_t *b=file->bytes;
    int count=read_u16_le(b),cw=read_u16_le(b+2),ch=read_u16_le(b+4);
    if(count<1||count>4096||cw<1||cw>1024||ch<1||ch>1024||file->size<6u+count*8u) return false;
    size_t raw_size=read_u32_le(b+10);
    for(int f=0;f<count;f++) {
        const uint8_t *r=b+6+f*8; bool unique=true;
        for(int j=0;j<f;j++) if(read_u32_le(b+10+j*8)==read_u32_le(r+4)) { unique=false; break; }
        if(unique) raw_size+=(size_t)r[2]*r[3];
    }
    bool raw=raw_size==file->size;
    if(!R_AllocSpriteCells(out,count)) return false;
    out->indexed=true; out->frame_size=(isize2_t){cw,ch};
    memcpy(out->palette,palette,sizeof(out->palette));
    memcpy(out->source_palette,palette,sizeof(out->palette));
    out->palette[0]=out->source_palette[0]=0;
    for(int f=0;f<count;f++) {
        const uint8_t *r=b+6+f*8;
        int xoff=r[0],yoff=r[1],w=r[2],h=r[3];
        size_t base=read_u32_le(r+4);
        if(xoff+w>cw||yoff+h>ch||base>file->size||(!raw && h*2u>file->size-base)) goto bad;
        /* Empty native pictures still have a cell, but no visible bounds. */
        int aw=w?w:1,ah=h?h:1;
        uint8_t *pixels=calloc((size_t)aw*ah,1); if(!pixels) goto bad;
        out->images[f].indices=pixels;
        /* The crop offset lives in ground_point only; a displacement too
         * would shift unflipped layers right of their selection bounds. */
        out->cells[f]=(spritecell_t){.rect={0,0,aw,ah},.bounds={0,0,w,h},
            .ground_point={cw/2-xoff,ch/2-yoff}};
        if(raw) {
            if((size_t)w*h>file->size-base) goto bad;
            memcpy(pixels,b+base,(size_t)w*h); continue;
        }
        for(int y=0;y<h;y++) {
            size_t at=base+read_u16_le(b+base+y*2); int x=0;
            while(x<w) {
                if(at>=file->size) goto bad;
                unsigned code=b[at++],n=code&0x80?code&0x7f:code&0x40?code&0x3f:code;
                if(!n||n>(unsigned)(w-x)) goto bad;
                if(code&0x80) { x+=(int)n; continue; }
                if(code&0x40) {
                    if(at>=file->size) goto bad;
                    memset(pixels+y*aw+x,b[at++],n);
                } else {
                    if(n>file->size-at) goto bad;
                    memcpy(pixels+y*aw+x,b+at,n); at+=n;
                }
                x+=(int)n;
            }
        }
    }
    /* Native GRPs store north..south clockwise (17 images); renderer slots
     * run counterclockwise. This is sprite facing, never a world-axis flip. */
    /* A turning sheet's sets of 17 are followed by one single-direction
     * frame per picture, for script frames that do not turn (deaths). */
    int frames=turns?(count+16)/17:count;
    if(!R_InitSpriteDef(out,turns?frames+count:frames,turns?32:1)) goto bad;
    for(int f=0;f<frames;f++) for(int d=0;d<(turns?32:1);d++) {
        int facing=(32-d)%32,slot=facing<=16?facing:32-facing;
        int image_index=turns?f*17+slot:f;
        if(image_index>=count) continue;
        if(!R_InstallSpriteCell(out,f,d,image_index,turns&&facing>16)) goto bad;
    }
    if(turns) for(int image_index=0;image_index<count;image_index++) {
        spriteframe_t *exact=&out->spritedef.spriteframes[frames+image_index];
        free(exact->directions); exact->directions=NULL; exact->rotations=0;
        if(!R_AllocSpriteDirections(exact,1)||!R_InstallSpriteCell(out,frames+image_index,0,image_index,false)) goto bad;
    }
    return true;
bad:
    R_FreeSprite(out); return false;
}

bool sc_load_tiles(const char *root,const level_t *map,tileset_t *out) {
    blob_t vx={0},vr={0},cv={0},pal={0},grp={0}; bool ok=false;
    const char *extensions[]={"vx4","vr4","cv5","wpe","grp"};
    blob_t *files[]={&vx,&vr,&cv,&pal,&grp};
    memset(out,0,sizeof(*out));
    for(size_t i=0;i<sizeof(files)/sizeof(files[0]);i++) {
        char path[128]; snprintf(path,sizeof(path),"tileset/%s.%s",map->tileset_name,extensions[i]);
        if(!sc_read(root,path,files[i])) goto done;
    }
    if(!vx.size||vx.size%32||!vr.size||vr.size%64||!cv.size||cv.size%52||pal.size!=1024) goto done;
    out->count=(int)(vx.size/32); out->tile_w=out->tile_h=32; out->atlas_cols=16;
    out->indices=malloc((size_t)out->count*1024);
    out->tile_lookup_count=(int)(cv.size/52)*16;
    out->tile_lookup=malloc((size_t)out->tile_lookup_count*sizeof(int));
    if(!out->indices||!out->tile_lookup) goto done;
    for(int i=0;i<256;i++) {
        const uint8_t *p=pal.bytes+i*4;
        out->palette[i]=0xff000000u|p[0]<<16|p[1]<<8|p[2];
    }
    memcpy(sc_palette,out->palette,sizeof(sc_palette));
    for(int i=0;i<out->tile_lookup_count;i++) {
        unsigned tile=read_u16_le(cv.bytes+(i/16)*52+20+(i%16)*2);
        if(tile>=(unsigned)out->count) goto done;
        out->tile_lookup[i]=(int)tile;
    }
    for(int i=0;i<out->count;i++) for(int m=0;m<16;m++) {
        unsigned ref=read_u16_le(vx.bytes+i*32+m*2),index=ref>>1;
        if(index>=vr.size/64) goto done;
        for(int y=0;y<8;y++) for(int x=0;x<8;x++)
            out->indices[i*1024+(m/4*8+y)*32+m%4*8+x]=vr.bytes[index*64+y*8+((ref&1)?7-x:x)];
    }
    for(size_t i=0;i<(size_t)map->width*map->height;i++) {
        unsigned id=map->tile_ids[i];
        if(id>=(unsigned)out->tile_lookup_count) goto done;
    }
    /* CV5 group 1 supplies the thirteen interior variants. */
    if(out->tile_lookup_count<29) goto done;
    out->transitions=calloc(1,sizeof(*out->transitions));
    if(!out->transitions || !sc_decode_grp(&grp,out->palette,false,out->transitions) ||
       out->transitions->numimages!=37 || out->transitions->frame_size.w!=32 ||
       out->transitions->frame_size.h!=32) goto done;
    ok=true;
done:
    for(size_t i=0;i<sizeof(files)/sizeof(files[0]);i++) W_FreeFile(files[i]);
    if(!ok) R_FreeTileset(out);
    return ok;
}

const char *sc_tbl_string(const blob_t *tbl,unsigned index) {
    if(tbl->size<2||!index||index>read_u16_le(tbl->bytes)||2+index*2>tbl->size) return NULL;
    unsigned off=read_u16_le(tbl->bytes+index*2);
    return off<tbl->size&&memchr(tbl->bytes+off,0,tbl->size-off)?(char*)tbl->bytes+off:NULL;
}

/* Compile the visual portion of an IScript path into the shared state table.
 * Opcode lengths and header entry counts are PyMS IScriptBIN.py's. Sound,
 * movement and most combat opcodes are skipped; the first attack opcode puts
 * A_Attack on the frame it precedes. Later ones in the same pass are the
 * weapon's further hits (two attackmelee for the Zealot), which the engine
 * deals from weapondef_t.hits, so they do not strike again. */
static int next_state;
static int projectile_death_states[SC_WEAPONS], projectile_hit_states[SC_WEAPONS], projectile_trail_states[SC_WEAPONS];
static int projectile_hidden_range[SC_WEAPONS];
static bool projectile_trail_repeats[SC_WEAPONS];
enum { SC_OP_TMP_GRAPHIC_START=50, SC_OP_TMP_GRAPHIC_END=51, SC_OP_TARGET_RANGE_JUMP=58 };

/* Cache only the native Init prefix: its target skips exactly the temporary
 * graphic end, so no search can accidentally cross a wait or goto. */
static int image_hidden_range(const blob_t *script,unsigned start) {
    if(!start||start>script->size||script->size-start<7)return -1;
    const uint8_t *code=script->bytes+start;
    if(code[0]!=SC_OP_TMP_GRAPHIC_START||code[1]!=SC_OP_TARGET_RANGE_JUMP||
       code[6]!=SC_OP_TMP_GRAPHIC_END||read_u16_le(code+4)!=start+7)return -1;
    return read_u16_le(code+2);
}

int sc_projectile_death_state(int weapon) {
    return weapon >= 0 && weapon < SC_WEAPONS ? projectile_death_states[weapon] : 0;
}
int sc_projectile_trail_state(int weapon) {
    return weapon >= 0 && weapon < SC_WEAPONS ? projectile_trail_states[weapon] : 0;
}
int sc_projectile_hit_state(int weapon) {
    return weapon >= 0 && weapon < SC_WEAPONS ? projectile_hit_states[weapon] : 0;
}
int sc_projectile_hidden_range(int weapon) {
    return weapon >= 0 && weapon < SC_WEAPONS ? projectile_hidden_range[weapon] : -1;
}
bool sc_projectile_trail_repeats(int weapon) {
    return weapon >= 0 && weapon < SC_WEAPONS && projectile_trail_repeats[weapon];
}
enum {
    SC_INIT=0, SC_DEATH=1, SC_GND_ATTACK=2, SC_AIR_ATTACK=3, SC_GND_ATTACK_RPT=5, SC_WALKING=11,
    SC_ALMOST_BUILT=15, SC_LANDING=17, SC_LIFT_OFF=18, SC_STAREDIT_INIT=23, SC_BURROW=25, SC_UNBURROW=26,
};
/* The sfxdata.dat ids of the first sound an animation plays, following its
 * gotos and calls: playsnd (0x18), playsndrand (0x19), playsndbtwn (0x1a) or
 * the hit sounds of attackmelee (0x1c), whose operands are PyMS's. A strike
 * reached first means the animation has no sound of its own. */
static int first_sound(const blob_t *script,unsigned id,int anim,uint16_t *out,int max,bool opening) {
    unsigned at=sc_iscript_animation(script,id,anim),stack[16],sp=0;
    for(int step=0;at&&step<512&&at<script->size;step++) {
        unsigned op=script->bytes[at++];
        int size=sc_iscript_op_length(op,script->bytes+at,script->size-at);
        if(size<0) return 0;
        unsigned len=(unsigned)size;
        const uint8_t *arg=script->bytes+at; at+=len;
        /* Only an unconditional, fixed playsnd before the first wait can
         * be dispatched on entry without running the script's branches. */
        if(opening && (op==5 || op==6 || op==25 || op==26 || op==28 || op==30 ||
                       (op>=57 && op<=60) || op==63)) return 0;
        int n=0;
        if(op==0x18) out[n++]=read_u16_le(arg);
        else if(op==0x19||op==0x1c) for(unsigned i=0;i<arg[0]&&n<max;i++) out[n++]=read_u16_le(arg+1+i*2);
        else if(op==0x1a) for(unsigned s=read_u16_le(arg);s<=read_u16_le(arg+2)&&n<max;s++) out[n++]=(uint16_t)s;
        else if(op==7) at=read_u16_le(arg);
        else if(op==0x35) { if(sp==16) return 0; stack[sp++]=at; at=read_u16_le(arg); }
        else if(op==0x36) { if(!sp) return 0; at=stack[--sp]; }
        else if(op==27||op==37||op==38||op==40||op==68||op==0x16||op==0x30) return 0;
        if(n) return n;
    }
    return 0;
}
int sc_iscript_sounds(const blob_t *script,unsigned id,int anim,uint16_t *out,int max) {
    return first_sound(script,id,anim,out,max,false);
}

/* One visual chain can serve both target classes. A delayed sound belongs
 * only to classes that actually use the compiled script. */
static uint16_t attack_opening[SC_TYPES][2];
static bool attack_script_sound[SC_TYPES][2];
static bool unit_death_cue[SC_TYPES];
static uint16_t *attack_cue_pcs;
static unsigned attack_cue_pc_count, attack_cue_pc_capacity;
static bool attack_cue_overflow;
static struct {
    uint16_t first, count;
    unsigned melee_pc;
    actionf_p1 action; /* The original strike or random wait at this point. */
} attack_cue[SC_STATES];

static bool add_attack_cue_pc(unsigned pc) {
    if (pc > UINT16_MAX || attack_cue_pc_count >= UINT16_MAX) {
        attack_cue_overflow = true;
        return false;
    }
    if (attack_cue_pc_count == attack_cue_pc_capacity) {
        unsigned capacity = attack_cue_pc_capacity ? attack_cue_pc_capacity * 2 : 128;
        if (capacity > UINT16_MAX) capacity = UINT16_MAX;
        uint16_t *cues = realloc(attack_cue_pcs, capacity * sizeof(*cues));
        if (!cues) { attack_cue_overflow = true; return false; }
        attack_cue_pcs = cues;
        attack_cue_pc_capacity = capacity;
    }
    attack_cue_pcs[attack_cue_pc_count++] = (uint16_t)pc;
    return true;
}

bool sc_attack_has_script_sound(const mobj_t *unit) {
    int id=unit->core.state_id;
    if(!unit->attack.target||unit->type_id<1||unit->type_id>SC_TYPES||
       id<0||id>=SC_STATES||states[id].group!=SC_GROUP_ATTACK)return false;
    int air=(unit->attack.target->traits&MF_FLY)!=0;
    return attack_opening[unit->type_id-1][air]||attack_script_sound[unit->type_id-1][air];
}

bool sc_unit_death_has_script_cue(int type) {
    return type>=1&&type<=SC_TYPES&&unit_death_cue[type-1];
}

static void A_AttackCue(mobj_t *unit) {
    int id = unit->core.state_id;
    int frame = unit->core.state_frame;
    actionf_p1 action = sc_attack_action(id);
    const mobj_t *target = unit->attack.target;
    int sprite = states[id].sprite;
    int air = target && (target->traits & MF_FLY);
    bool cue = target && attack_script_sound[sprite][air];
    /* A different air/ground path can have its own fixed opening row. */
    if (target && !cue && id == 1 + SC_TYPES * 2 + sprite && attack_opening[sprite][air])
        sc_script_play(unit, attack_opening[sprite][air]);
    if (cue) for (unsigned i = 0; i < attack_cue[id].count; ++i)
        sc_script_play_sound_at(unit, attack_cue_pcs[attack_cue[id].first + i]);
    /* attackmelee deals damage before choosing its sound. The following
     * waitrand, if any, consumes a separate random draw after the sound. */
    if (action == A_Attack || action == A_WaitRandAction) A_Attack(unit);
    else if (cue && attack_cue[id].melee_pc && unit->attack.cooldown_left_ms > 0 &&
             !sc_disabled(unit) && P_CanTarget(unit, target))
        sc_script_melee_hit(unit, &unit->info->attack, unit->attack.target);
    if (cue && attack_cue[id].melee_pc) sc_script_play_sound_at(unit, attack_cue[id].melee_pc);
    /* A strike or sound callback may enter another state. Its wait is
     * already installed and belongs to that state. */
    if (!unit->remove && unit->core.state_id == id && unit->core.state_frame == frame &&
        (action == A_WaitRand || action == A_WaitRandAction)) A_WaitRand(unit);
}

static void A_DeathCue(mobj_t *unit) {
    int id = unit->core.state_id;
    if (id < 0 || id >= SC_STATES) return;
    for (unsigned i = 0; i < attack_cue[id].count; ++i)
        sc_script_play_sound_at(unit, attack_cue_pcs[attack_cue[id].first + i]);
    /* A cue collected before this wait must draw before waitrand. */
    if (states[id].action == A_DeathCue && attack_cue[id].action == A_WaitRand)
        A_WaitRand(unit);
}

/* Each attackmelee calls 0x418c20 once. The shared attack starts the
 * cooldown on the first hit. Subsequent opcodes use the current target
 * without starting a new attack or drawing another cooldown. */
bool sc_script_melee_hit(mobj_t *unit, const weapondef_t *weapon, mobj_t *target) {
    if (!weapon || weapon->hits < 2 || !target) return false;
    int id = unit->core.state_id;
    if (id < 0 || id >= SC_STATES || states[id].action != A_AttackCue || !attack_cue[id].melee_pc)
        return false;
    int damage = gameinfo->hit_damage(unit, weapon, target, weapon->damage, 1);
    if (damage > 0) P_DamageMobj(target, unit, damage);
    else P_ProvokeMobj(target, unit);
    return true;
}

/* Resolve the gameplay action even when a sound shares the strike frame. */
actionf_p1 sc_attack_action(int id) {
    return states[id].action == A_AttackCue ? attack_cue[id].action : states[id].action;
}

/* A turning GRP's playfram argument is a multiple of 17 plus the facing slot.
 * After setfldirect, or off a multiple of 17, it names one picture: those are
 * the extra one-direction frames that follow the turning ones. playframtile's
 * argument is one of those, and the CHK ERA offsets it onto the tileset's own
 * frame. */
static int script_tileset;
static int script_frame(const spritesheet_t *sheet,bool turns,unsigned arg,bool fixed) {
    if(arg>=(unsigned)sheet->numimages) return -1;
    if(!turns) return (int)arg;
    int turning=(sheet->numimages+16)/17;
    return !fixed&&arg%17==0?(int)arg/17:turning+(int)arg;
}
typedef struct {
    int image, sprite, sprite_count, image_state;
    bool immediate, parent_pose;
    ivec2_t image_offset;
} sc_trail_t;
/* Returns the last state compiled, or -1. A death or effect ends in S_NULL
 * unless the caller chains a trail onto it. */
/* A script that waits before its first playfram keeps showing frame, the
 * picture the unit had (walking and attacks start from the idle pose). */
static int animation(const blob_t *script,unsigned start,int sprite,int head,bool turns,int group,
                     const spritesheet_t *sheet,sc_trail_t *trail,int frame) {
    if(!start||start>=script->size) return -1;
    bool once=group==SC_GROUP_DEATH,fixed=false,strike=false,struck=false,flip=false;
    uint8_t dir1=0;
    unsigned at=start,stack[16],sp=0,visited[128]; int ids[128],n=0,last=-1;
    unsigned melee_pc=0;
    unsigned sound_start=attack_cue_pc_count;
    int wait_remainder=12;
    for(int step=0;step<2048 && at<script->size;step++) {
        unsigned here=at,op=script->bytes[at++];
        int size=sc_iscript_op_length(op,script->bytes+at,script->size-at);
        if(size<0) break;
        unsigned len=(unsigned)size;
        const uint8_t *arg=script->bytes+at; at+=len;
        if(trail&&(op==0||op==1)) trail->parent_pose=true;
        if((group==SC_GROUP_ATTACK||(group==SC_GROUP_DEATH&&sprite<SC_TYPES))&&
           (op==0x18||op==0x19||op==0x1a)&&!add_attack_cue_pc(here)) break;
        if (group == SC_GROUP_ATTACK && op == 28 && arg[0]) melee_pc = here;
        if(op==0) { int f=script_frame(sheet,turns,read_u16_le(arg),fixed); if(f<0) break; frame=f; }
        else if(op==1) {
            /* playframtile's operand plus the CHK ERA names one of the tileset's own frames. */
            int f=script_frame(sheet,turns,read_u16_le(arg)+(unsigned)script_tileset,fixed); if(f<0) break; frame=f;
        }
        /* setfldirect pins the picture to one facing: a raw image index for the rest
         * of this pass, and the heading the renderer keeps for the state. */
        else if(op==0x34) { fixed=true; dir1=(uint8_t)(arg[0]+1); }
        else if(op==23) flip=arg[0]!=0;
        else if(op==5||op==6) {
            for(int i=0;i<n;i++) if(visited[i]==here) {
                if(last>=0) states[last].nextstate=group==SC_GROUP_ATTACK||group==SC_GROUP_WORK?1+sprite*2:ids[i];
                return last;
            }
            if(n==128||next_state>=SC_STATES) break;
            int id=n?next_state++:head;
            int ticks=arg[0]; if(ticks<1) ticks=1;
            int wait_min=op==6?arg[0]:0;
            int wait_max=op==6?arg[1]:0;
            /* Native script waits count 24 Hz frames; engine ticks are 30 Hz. */
            /* Round elapsed script time across consecutive fixed waits.
             * Attack hits, sound cues and effect poses share that clock. */
            if(op==5&&(group==SC_GROUP_ATTACK||(once&&sprite>=SC_TYPES)||
                       (group==SC_GROUP_HOLD&&sprite>=SC_TYPES&&!trail))) {
                int scaled=ticks*RTS_TICRATE+wait_remainder;
                ticks=scaled/24;
                wait_remainder=scaled%24;
            } else {
                if(group==SC_GROUP_ATTACK) wait_remainder=12;
                ticks=(ticks*RTS_TICRATE+12)/24;
            }
            actionf_p1 action=group==SC_GROUP_ATTACK?(strike?A_Attack:NULL):group==SC_GROUP_WALK?A_Chase:
                              group==SC_GROUP_IDLE?A_Look:NULL;
            /* A random wait rolls its length, then runs the action this wait replaces. */
            if(op==6) action=action?A_WaitRandAction:A_WaitRand;
            if (attack_cue_pc_count > sound_start || melee_pc) {
                unsigned script_id = sc_unit_script[sprite];
                if (group == SC_GROUP_ATTACK) {
                    attack_script_sound[sprite][0] = start == sc_iscript_animation(script, script_id, SC_GND_ATTACK);
                    attack_script_sound[sprite][1] = start == sc_iscript_animation(script, script_id, SC_AIR_ATTACK);
                }
                attack_cue[id].first = (uint16_t)sound_start;
                attack_cue[id].count = (uint16_t)(attack_cue_pc_count - sound_start);
                attack_cue[id].melee_pc = melee_pc;
                attack_cue[id].action = action;
                action = group == SC_GROUP_DEATH ? A_DeathCue : A_AttackCue;
                if(group==SC_GROUP_DEATH&&sprite<SC_TYPES) unit_death_cue[sprite]=true;
                sound_start = attack_cue_pc_count;
                melee_pc = 0;
            }
            if(strike) { strike=false; struck=true; }
            if(trail&&trail->image>=0&&!trail->image_state) trail->image_state=id;
            states[id]=(state_t){.sprite=sprite,.frame=frame,.tics=ticks,
                .wait_min=(uint8_t)wait_min,.wait_max=(uint8_t)wait_max,
                .group=group,.nextstate=head,.action=action,.dir1=dir1,.flip=flip};
            if(last>=0) states[last].nextstate=id;
            visited[n]=here; ids[n++]=id; last=id;
        } else if(op==7) at=read_u16_le(arg);
        else if(op==0x35) { if(sp==16) break; stack[sp++]=at; at=read_u16_le(arg); }
        else if(op==0x36) { if(!sp) break; at=stack[--sp]; }
        else if(op==27||op==28||op==37||op==38||op==40||op==68) strike=!struck;
        else if(trail&&(op==8||op==9||op==13||op==14)&&trail->image<0) {
            trail->image=read_u16_le(arg);
            trail->immediate=!n;
            trail->image_offset=(ivec2_t){(int8_t)arg[2],(int8_t)arg[3]};
        }
        else if(trail&&(op==15||op==16||op==17||op==19||op==20||op==21||op==66)) {
            if(trail->sprite<0) {
                trail->sprite=read_u16_le(arg);
                trail->immediate=!n;
            }
            if(trail->sprite==read_u16_le(arg))++trail->sprite_count;
        }
        else if(op==0x16) break;
        else if(op==42&&group==SC_GROUP_WORK) break; /* gotorepeatattk (42; engframe is 43): the last opcode of every worker swing, before its ignorerest */
        else if(op==0x30) break;
    }
    if(last<0) {
        if(next_state>=SC_STATES) return -1;
        states[head]=(state_t){.sprite=sprite,.frame=frame,.tics=1,.group=group,.nextstate=head,
            .action=group==SC_GROUP_WALK?A_Chase:group==SC_GROUP_IDLE?A_Look:NULL,.dir1=dir1,.flip=flip};
        last=head;
    }
    if(trail&&trail->image>=0&&!trail->image_state) trail->image_state=last;
    /* Attack scripts without an attack opcode still strike on their first
     * frame. Keep an opening sound/cue action and compose it with the strike. */
    if(group==SC_GROUP_ATTACK&&!struck) {
        if(states[head].action==A_WaitRand) states[head].action=A_WaitRandAction;
        else if(!states[head].action) states[head].action=A_Attack;
        else if(states[head].action==A_AttackCue) {
            if(attack_cue[head].action==A_WaitRand) attack_cue[head].action=A_WaitRandAction;
            else if(!attack_cue[head].action) attack_cue[head].action=A_Attack;
        }
    }
    /* A Death sound after the final wait still runs when that wait expires.
     * If there was no wait, use the initial state for its frame-zero action. */
    if(once&&attack_cue_pc_count>sound_start) {
        int id=last;
        if(n>0) {
            if(next_state>=SC_STATES) return -1;
            id=next_state++;
            states[id]=(state_t){.sprite=sprite,.frame=frame,.tics=1,.group=group,
                .nextstate=S_NULL,.action=A_DeathCue,.dir1=dir1,.flip=flip};
            states[last].nextstate=id;
            last=id;
        } else {
            states[head].action=A_DeathCue;
            states[head].nextstate=S_NULL;
            id=head;
        }
        attack_cue[id].first=(uint16_t)sound_start;
        attack_cue[id].count=(uint16_t)(attack_cue_pc_count-sound_start);
        attack_cue[id].action=NULL;
        unit_death_cue[sprite]=true;
    }
    if(group==SC_GROUP_ATTACK||group==SC_GROUP_WORK) states[last].nextstate=1+sprite*2;
    else if(once) states[last].nextstate=S_NULL;
    else { states[last].nextstate=last; states[last].tics=1; }
    return last;
}

/* Death overlays and remnants are images.dat entries outside the unit table.
 * The overlay is a separate thinker, so the parent's death and remnant advance
 * while the explosion plays its own IScript. */
typedef struct {
    const char *root;
    const blob_t *script,*images,*sprites,*names;
    spritecache_t *cache;
    unsigned ni,ns;
} sc_effects_t;
static sc_effects_t effects;
int sc_fire_overlay_state;
static int extra_count,extra_image[SC_EXTRA_SPRITES],extra_head[SC_EXTRA_SPRITES],extra_slot[SC_EXTRA_SPRITES];
static char extra_names[SC_EXTRA_SPRITES][16];
static struct { int head; ivec2_t offset; bool random_wait; } death_overlay[SC_STATES];

static void A_DeathOverlay(mobj_t *actor) {
    int state=actor->core.state_id;
    bool cursor_owned=actor->type_id==MT_SC_PROJECTILE&&actor->sc.script.active;
    if(!cursor_owned) {
        A_DeathCue(actor);
        if(death_overlay[state].random_wait) A_WaitRand(actor);
    }
    ivec2_t offset=death_overlay[state].offset;
    fixed3_t at=fixed3_add(actor->core.position,
        fixed3_from_fixed2((fixed2_t){SC_PIXELS(offset.x),SC_PIXELS(offset.y)},0));
    sc_spawn_visual(at,death_overlay[state].head);
}
/* images.dat draw function 9 selects these tileset-specific PCX2D tables.
 * The maps borrow this storage for the life of the active level. */
static struct {
    uint8_t map[256 * 256];
    bool loaded;
} image_blends[4];

static bool load_image_blends(const char *root, const char *tileset) {
    static const char *const names[] = {"ofire", "gfire", "bfire", "bexpl"};
    for (int i = 0; i < 4; ++i) {
        char name[128], path[2048];
        snprintf(name, sizeof(name), "tileset/%s/%s.pcx", tileset, names[i]);
        sc_asset_path(path, sizeof(path), root, name);
        spritesheet_t table = {0};
        image_blends[i].loaded = false;
        if (!W_LoadIndexedSheet(path, &table) || table.frame_size.w != 256 ||
            table.frame_size.h <= 0 || table.frame_size.h >= 256 ||
            !table.images || !table.images[0].indices) {
            R_FreeSprite(&table);
            if (i == 0) return false; /* Existing SCV glow dependency. */
            continue;
        }
        for (int source = 0; source < 256; ++source) {
            uint8_t *row = image_blends[i].map + source * 256;
            if (source > 0 && source <= table.frame_size.h)
                memcpy(row, table.images[0].indices + (source - 1) * 256, 256);
            else for (int dest = 0; dest < 256; ++dest) row[dest] = (uint8_t)dest;
        }
        R_FreeSprite(&table);
        image_blends[i].loaded = true;
    }
    return true;
}

const uint8_t *sc_image_blend(const blob_t *images, unsigned image) {
    size_t rows = images->size / 38;
    if (image >= rows || images->bytes[rows * 8 + image] != 9) return NULL;
    unsigned remapping = images->bytes[rows * 9 + image];
    if (remapping < 1 || remapping > 4 || !image_blends[remapping - 1].loaded) return NULL;
    return image_blends[remapping - 1].map;
}

static int extra_sprite(const sc_effects_t *e,unsigned image) {
    for(int k=0;k<extra_count;k++) if(extra_image[k]==(int)image) return k;
    if(image>=e->ni||extra_count==SC_EXTRA_SPRITES||e->cache->count>=MAX_DECORATION_SPRITES) return -1;
    const char *grp=sc_tbl_string(e->names,read_u32_le(e->images->bytes+image*4));
    if(!grp) return -1;
    cachedsprite_t *slot=&e->cache->entries[e->cache->count];
    char path[512]; snprintf(path,sizeof(path),"unit/%s",grp);
    blob_t file={0};
    bool decoded=sc_read(e->root,path,&file)&&
        sc_decode_grp(&file,sc_palette,e->images->bytes[e->ni*4+image]!=0,&slot->sprite);
    W_FreeFile(&file);
    if(!decoded) { R_FreeSprite(&slot->sprite); return -1; }
    slot->sprite.indexed_blend_table = sc_image_blend(e->images, image);
    int k=extra_count++;
    extra_slot[k]=e->cache->count;
    snprintf(extra_names[k],sizeof(extra_names[k]),"sc-img-%03u",image);
    snprintf(slot->name,sizeof(slot->name),"%s",extra_names[k]);
    e->cache->count++;
    sprnames[SC_TYPES+k]=extra_names[k];
    extra_image[k]=(int)image; extra_head[k]=0;
    return k;
}
static int effect_state(const sc_effects_t *e,unsigned image,bool per_actor) {
    int k=extra_sprite(e,image);
    if(k<0) return 0;
    if(!per_actor&&extra_head[k]) return extra_head[k];
    if(next_state>=SC_STATES) return 0;
    const spritesheet_t *sheet=&e->cache->entries[extra_slot[k]].sprite;
    int head=next_state++;
    int last=animation(e->script,sc_iscript_animation(e->script,read_u32_le(e->images->bytes+e->ni*10+image*4),SC_INIT),
                       SC_TYPES+k,head,e->images->bytes[e->ni*4+image]!=0,SC_GROUP_DEATH,sheet,NULL,0);
    if(last<0) { next_state--; return 0; }
    if(!per_actor) extra_head[k]=head;
    return head;
}

static void append_remnant(const sc_effects_t *e,int tail,unsigned image) {
    int head=effect_state(e,image,false);
    if(head) states[tail].nextstate=head;
}

int sc_construction_site_states[SC_TYPES][4], sc_construction_worker_state;

static int hold_animation(const sc_effects_t *e, unsigned script, int anim, int sprite, int slot, bool turns,
                          int group, int pose) {
    unsigned pc = sc_iscript_animation(e->script, script, anim);
    if (!pc || next_state >= SC_STATES) return 0;
    const cachedsprite_t *entry = &e->cache->entries[slot];
    const spritesheet_t *sheet = entry->alias ? entry->alias : &entry->sprite;
    int head = next_state++;
    if (animation(e->script, pc, sprite, head, turns, group, sheet, NULL, pose) >= 0)
        return head;
    --next_state;
    return 0;
}

static void load_construction(const sc_effects_t *e, const blob_t *units, const unsigned *body) {
    enum { CONSTRUCTION = SC_TYPES * (1 + 2 + 2) + (202 - 106) * 2, ZERG = 1, TERRAN = 2 };
    /* Several Zerg buildings share each construction image. The
     * compiled sequence is immutable and independent of the unit row. */
    uint8_t morph[SC_EXTRA_SPRITES] = {0}; /* First unit row plus one. */
    memset(sc_construction_site_states, 0, sizeof(sc_construction_site_states));
    for (int type = 0; type < SC_TYPES; ++type) {
        if (!(sc_units[type].flags & SC_UNIT_BUILDING)) continue;
        unsigned image = read_u32_le(units->bytes + CONSTRUCTION + type * 4);
        if (sc_units[type].race & ZERG) {
            if (!image || image >= e->ni) continue;
            unsigned script = read_u32_le(e->images->bytes + e->ni * 10 + image * 4);
            if (!sc_iscript_animation(e->script, script, SC_ALMOST_BUILT)) continue;
            int picture = extra_sprite(e, image);
            if (picture < 0) continue;
            int *stages = sc_construction_site_states[type];
            if (morph[picture]) {
                memcpy(stages, sc_construction_site_states[morph[picture] - 1],
                       sizeof(sc_construction_site_states[type]));
                continue;
            }
            morph[picture] = (uint8_t)(type + 1);
            bool turns = e->images->bytes[e->ni * 4 + image] != 0;
            const int anims[] = {SC_INIT, SC_ANIM_SPECIAL1, SC_ANIM_SPECIAL2, SC_ALMOST_BUILT};
            unsigned previous = 0;
            for (int i = 0; i < 4; ++i) {
                unsigned pc = sc_iscript_animation(e->script, script, anims[i]);
                if (!pc) {
                    previous = 0;
                    continue;
                }
                /* Three of the four installed images reuse the same loop. */
                stages[i] = i && pc == previous ? stages[i - 1] :
                    hold_animation(e, script, anims[i], SC_TYPES + picture,
                                   extra_slot[picture], turns, SC_GROUP_HOLD, 0);
                previous = pc;
            }
            continue;
        }
        if (!(sc_units[type].race & TERRAN)) continue;
        int picture = image ? extra_sprite(e, image) : -1;
        int *stages = sc_construction_site_states[type];
        if (picture >= 0) {
            unsigned script = read_u32_le(e->images->bytes + e->ni * 10 + image * 4);
            bool turns = e->images->bytes[e->ni * 4 + image] != 0;
            const int anims[] = {SC_INIT, SC_ANIM_SPECIAL1, SC_ANIM_SPECIAL2};
            int pose = 0;
            for (int stage = 0; stage < 3; ++stage) {
                stages[stage] = hold_animation(e, script, anims[stage], SC_TYPES + picture,
                                               extra_slot[picture], turns, SC_GROUP_HOLD, pose);
                if (stages[stage]) pose = states[stages[stage]].frame;
            }
        }
        stages[3] = hold_animation(e, (unsigned)sc_unit_script[type], SC_ALMOST_BUILT, type, type,
                                   e->images->bytes[e->ni * 4 + body[type]] != 0, SC_GROUP_HOLD,
                                   states[1 + type * 2].frame);
    }
    int worker = MT_SCV - 1;
    sc_construction_worker_state = hold_animation(e, (unsigned)sc_unit_script[worker], SC_ALMOST_BUILT,
                                                  worker, worker, true, SC_GROUP_CONSTRUCT,
                                                  states[1 + worker * 2].frame);
}

/* Native subunit1 + images.dat special-overlay LOL coordinates: each body
 * picture's mount is its pivot plus its first location, where the engine
 * stands the turret subunit's own pivot (games/starcraft/g_game.c names
 * the turret). Placement is the difference of authored pivots, never a
 * visual offset. */
static bool compose_turrets(const char *root, const blob_t *units, const blob_t *images,
                           const blob_t *names, const unsigned *image_ids, spritecache_t *cache) {
    unsigned ni=(unsigned)images->size/38;
    for (int i=0;i<SC_TYPES;i++) {
        unsigned sub=read_u16_le(units->bytes+228+i*2);
        if (sub>=SC_TYPES || cache->entries[i].alias || !(sc_units[sub].flags&16)) continue;
        spritesheet_t *body=&cache->entries[i].sprite;
        const spritesheet_t *turret=R_CacheLookup(cache,sc_names[sub]);
        if (!turret) return false;
        unsigned name=read_u32_le(images->bytes+ni*26+image_ids[i]*4);
        const char *lol=sc_tbl_string(names,name);
        blob_t locations={0};
        char path[512];
        if (!lol) return false;
        snprintf(path,sizeof(path),"unit/%s",lol);
        if (!sc_read(root,path,&locations) || locations.size<8) { W_FreeFile(&locations); return false; }
        unsigned nf=read_u32_le(locations.bytes),no=read_u32_le(locations.bytes+4);
        if (!no || nf>(locations.size-8)/4) { W_FreeFile(&locations); return false; }
        int tf=states[1+sub*2].frame;
        if (tf<0 || tf>=turret->spritedef.numframes) { W_FreeFile(&locations); return false; }
        int turning=(body->numimages+16)/17;
        for (int f=0;f<turning&&f<body->spritedef.numframes;f++) {
            const spriteframe_t *frame=&body->spritedef.spriteframes[f];
            for (int d=0;d<frame->rotations;d++) {
                const spritelayer_t *part=frame->directions[d].layers;
                if (!part) continue;
                if (part->cell>=nf) { W_FreeFile(&locations); return false; }
                unsigned off=read_u32_le(locations.bytes+8+part->cell*4);
                if (off>locations.size || no*2u>locations.size-off) { W_FreeFile(&locations); return false; }
                spritecell_t *bc=&body->cells[part->cell];
                bc->mount=ivec2_add(bc->ground_point,
                                    (ivec2_t){(int8_t)locations.bytes[off],(int8_t)locations.bytes[off+1]});
            }
        }
        W_FreeFile(&locations);
    }
    return true;
}


bool sc_load_graphics(const char *root,const level_t *map,spritecache_t *cache) {
    blob_t units={0},flingy={0},sprites={0},images={0},names={0},script={0}; bool ok=false;
    script_tileset=map?map->tileset:0; /* playframtile's operand is offset by the CHK ERA */
    if(!sc_read(root,"arr/units.dat",&units)||!sc_read(root,"arr/flingy.dat",&flingy)||
       !sc_read(root,"arr/sprites.dat",&sprites)||!sc_read(root,"arr/images.dat",&images)||
       !sc_read(root,"arr/images.tbl",&names)||!sc_read(root,"scripts/iscript.bin",&script)) goto done;
    if((units.size!=19192&&units.size!=19876)||flingy.size%15||images.size%38||sprites.size<520||(sprites.size-520)%7) goto done;
    unsigned nf=(unsigned)flingy.size/15,ni=(unsigned)images.size/38;
    /* The original disc has 386 image indices (772 bytes); Stargus's
     * 7-byte row formula is for the expanded Brood War table. */
    unsigned ns=sprites.size==2081?386:130+((unsigned)sprites.size-520)/7;
    /* The short health-bar column starts at sprite 207 (130 in Brood War).
     * The visibility column follows it and the unused full byte column. */
    const uint8_t *visible=sprites.bytes+4*ns-(sprites.size==2081?207:130);
    free(attack_cue_pcs); attack_cue_pcs=NULL; attack_cue_pc_capacity=0;
    next_state=SC_SCRIPT_STATES;
    memset(sc_flight_states,0,sizeof(sc_flight_states));
    memset(death_overlay,0,sizeof(death_overlay));
    extra_count=0;
    memset(attack_opening,0,sizeof(attack_opening));
    memset(unit_death_cue,0,sizeof(unit_death_cue));
    memset(attack_cue,0,sizeof(attack_cue));
    memset(attack_script_sound,0,sizeof(attack_script_sound));
    attack_cue_pc_count=0; attack_cue_overflow=false;
    if(!sc_iscript_load(root) || !load_image_blends(root, map->tileset_name)) goto done;
    for(int i=1;i<NUMMOBJTYPES;i++) mobjinfo[i].deathstate=S_NULL;
    int loaded=0; unsigned image_ids[SC_SPRITES];
    for(int i=0;i<SC_TYPES;i++) {
        unsigned f=units.bytes[i]; if(f>=nf) goto done;
        unsigned s=read_u16_le(flingy.bytes+f*2); if(s>=ns) goto done;
        unsigned im=read_u16_le(sprites.bytes+s*2); if(im>=ni) goto done;
        image_ids[i]=im;
        unsigned name=read_u32_le(images.bytes+im*4);
        const char *grp=sc_tbl_string(&names,name); if(!grp) goto done;
        cachedsprite_t *slot=&cache->entries[cache->count];
        snprintf(slot->name,sizeof(slot->name),"%s",sc_names[i]);
        for(int j=0;j<i;j++) if(image_ids[j]==im) {
            slot->alias=cache->entries[j].alias?cache->entries[j].alias:&cache->entries[j].sprite; break;
        }
        bool turns=images.bytes[ni*4+im]!=0;
        if(!slot->alias) {
            char path[512]; snprintf(path,sizeof(path),"unit/%s",grp); blob_t file={0};
            if(!sc_read(root,path,&file)||!sc_decode_grp(&file,sc_palette,turns,&slot->sprite)) {
                fprintf(stderr,"starcraft: unit %d image %u could not load %s\n",i,im,path); W_FreeFile(&file); goto done;
            }
            W_FreeFile(&file); ++loaded;
        }
        cache->count++;
        const spritesheet_t *sheet=slot->alias?slot->alias:&slot->sprite;
        unsigned scriptid=read_u32_le(images.bytes+ni*10+im*4);
        sc_unit_script[i]=(int)scriptid;
        /* The editor preview shows doors open. THG2 chooses the game pose. */
        unsigned init=sc_iscript_animation(&script,scriptid,sc_door_type(i)?SC_INIT:SC_STAREDIT_INIT);
        if(!init) init=sc_iscript_animation(&script,scriptid,SC_INIT);
        unsigned attack=sc_iscript_animation(&script,scriptid,SC_GND_ATTACK);
        if(!attack) attack=sc_iscript_animation(&script,scriptid,SC_AIR_ATTACK);
        animation(&script,init,i,1+i*2,turns,SC_GROUP_IDLE,sheet,NULL,0);
        int pose=states[1+i*2].frame;
        animation(&script,sc_iscript_animation(&script,scriptid,SC_WALKING),i,2+i*2,turns,SC_GROUP_WALK,sheet,NULL,pose);
        int head=1+SC_TYPES*2+i;
        if(animation(&script,attack,i,head,turns,SC_GROUP_ATTACK,sheet,NULL,pose)>=0 &&
           !sc_hangar_type((uint16_t)(i+1))) {
            for(int air=0;air<2;++air)
                first_sound(&script,scriptid,air?SC_AIR_ATTACK:SC_GND_ATTACK,&attack_opening[i][air],1,true);
            if((attack_opening[i][0]||attack_opening[i][1])&&states[head].action!=A_AttackCue) {
                attack_cue[head].action=states[head].action;
                states[head].action=A_AttackCue;
            }
        }
    }
    /* Deaths, after every unit has its cache slot: overlays and remnants are
     * appended past them. Mining swings for the workers. */
    effects=(sc_effects_t){.root=root,.script=&script,.images=&images,.sprites=&sprites,.names=&names,
                           .cache=cache,.ni=ni,.ns=ns};
    sc_fire_overlay_state=(unsigned)sc_fire_overlay_image<ni?effect_state(&effects,sc_fire_overlay_image,false):0;
    for(int i=0;i<SC_TYPES;i++) {
        const spritesheet_t *sheet=cache->entries[i].alias?cache->entries[i].alias:&cache->entries[i].sprite;
        unsigned im=image_ids[i],scriptid=read_u32_le(images.bytes+ni*10+im*4);
        bool turns=images.bytes[ni*4+im]!=0;
        unsigned death=sc_iscript_animation(&script,scriptid,SC_DEATH);
        if(sc_units[i].flags&SC_UNIT_FLYING_BUILDING)for(int phase=0;phase<2;phase++) {
            unsigned start=sc_iscript_animation(&script,scriptid,phase?SC_LANDING:SC_LIFT_OFF);
            if(start&&next_state<SC_STATES) {
                int head=next_state++;
                if(animation(&script,start,i,head,turns,SC_GROUP_WORK,sheet,NULL,states[1+i*2].frame)>=0)
                    sc_flight_states[i][phase]=head;
            }
        }
        /* Burrow and UnBurrow hold their last frame: dug in, or up again
         * until the unit's order puts it back to its idle pose. */
        if((sc_units[i].flags&SC_UNIT_BURROWABLE)||i+1==MT_SPIDER_MINE)for(int phase=0;phase<2;phase++) {
            unsigned start=sc_iscript_animation(&script,scriptid,phase?SC_UNBURROW:SC_BURROW);
            if(start&&next_state<SC_STATES) {
                int head=next_state++;
                int final=animation(&script,start,i,head,turns,SC_GROUP_HOLD,sheet,NULL,states[1+i*2].frame);
                if(final>=0) {
                    sc_burrow_states[i][phase]=head;
                    if(!phase) sc_burrow_final_states[i]=final;
                }
            }
        }
        if(death&&next_state<SC_STATES) {
            int head=next_state++;
            sc_trail_t trail={.image=-1,.sprite=-1};
            int tail=animation(&script,death,i,head,turns,SC_GROUP_DEATH,sheet,&trail,states[1+i*2].frame);
            if(tail>=0) {
                mobjinfo[i+1].deathstate=head;
                bool remnant=trail.sprite>=0&&(unsigned)trail.sprite<ns;
                if(trail.image_state>0) {
                    /* Preserve the old allocation order: saved mobjs refer to
                     * the compiled state table by index. */
                    int overlay=effect_state(&effects,(unsigned)trail.image,remnant);
                    if(overlay) {
                        int attach=trail.image_state;
                        death_overlay[attach].head=overlay;
                        death_overlay[attach].offset=trail.image_offset;
                        death_overlay[attach].random_wait=states[attach].action==A_WaitRand ||
                            (states[attach].action==A_DeathCue && attack_cue[attach].action==A_WaitRand);
                        states[attach].action=A_DeathOverlay;
                    }
                }
                if(remnant) append_remnant(&effects,tail,read_u16_le(sprites.bytes+trail.sprite*2));
            }
        }
        /* A worker mines with its ground attack's repeat: the cutter swings. */
        unsigned mine=sc_iscript_animation(&script,scriptid,SC_GND_ATTACK_RPT);
        if(!mine) mine=sc_iscript_animation(&script,scriptid,SC_GND_ATTACK);
        if((sc_units[i].flags&8)&&mine&&next_state<SC_STATES) {
            int head=next_state++;
            if(animation(&script,mine,i,head,turns,SC_GROUP_WORK,sheet,NULL,states[1+i*2].frame)>=0)
                sc_set_harvest_state(i+1,head);
        }
    }
    memset(sc_projectile_states,0,sizeof(sc_projectile_states));
    memset(projectile_death_states,0,sizeof(projectile_death_states));
    memset(projectile_hit_states,0,sizeof(projectile_hit_states));
    memset(projectile_trail_states,0,sizeof(projectile_trail_states));
    memset(projectile_trail_repeats,0,sizeof(projectile_trail_repeats));
    for(int w=0;w<SC_WEAPONS;w++)projectile_hidden_range[w]=-1;
    for(int w=0;w<SC_WEAPONS;w++) {
        const sc_weapon_t *weapon=&sc_weapons[w];
        bool spell=sc_weapon_spell(weapon)!=0;
        bool moving=sc_projectile_weapon(w)||(spell&&weapon->behavior<=1);
        bool stationary=(spell&&!moving)||(weapon->behavior==SC_BEHAVIOR_APPEAR_TARGET&&weapon->damage>0&&
            (weapon->explosion==1||weapon->explosion==SC_EXPLOSION_RADIAL||weapon->explosion==SC_EXPLOSION_ENEMY));
        if(!moving&&!stationary)continue;
        for(int prev=0;prev<w;prev++)if((sc_projectile_states[prev]||projectile_death_states[prev])&&
            sc_weapons[prev].flingy==weapon->flingy) {
            sc_projectile_states[w]=sc_projectile_states[prev];
            projectile_death_states[w]=projectile_death_states[prev];
            projectile_hit_states[w]=projectile_hit_states[prev];
            projectile_trail_states[w]=projectile_trail_states[prev];
            projectile_trail_repeats[w]=projectile_trail_repeats[prev];
            projectile_hidden_range[w]=projectile_hidden_range[prev];
        }
        if((moving&&sc_projectile_states[w])||(stationary&&projectile_death_states[w]))continue;
        unsigned f=(unsigned)weapon->flingy;
        if(f>=nf)goto done;
        unsigned sprite=read_u16_le(flingy.bytes+f*2);
        if(sprite>=ns)goto done;
        /* Sprite 370 is a hidden marker. Its Death script (292) still runs
         * from sc_weapon_script and has no child image to draw. */
        if(!visible[sprite])continue;
        unsigned image=read_u16_le(sprites.bytes+sprite*2);
        unsigned scriptid=read_u32_le(images.bytes+ni*10+image*4);
        projectile_hidden_range[w]=image_hidden_range(&script,
            sc_iscript_animation(&script,scriptid,SC_INIT));
        int k=-1;
        const spritesheet_t *sheet=NULL;
        if(moving) {
            k=extra_sprite(&effects,image);
            if(k<0||next_state>=SC_STATES)goto done;
            sheet=&cache->entries[extra_slot[k]].sprite;
            int head=next_state++;
            sc_trail_t trail={.image=-1,.sprite=-1};
            if(animation(&script,sc_iscript_animation(&script,scriptid,SC_GND_ATTACK),SC_TYPES+k,head,
                         images.bytes[ni*4+image]!=0,SC_GROUP_HOLD,sheet,&trail,0)<0)goto done;
            sc_projectile_states[w]=head;
            if(trail.sprite>=0&&(unsigned)trail.sprite<ns) {
                unsigned trail_image=read_u16_le(sprites.bytes+trail.sprite*2);
                int trail_slot=extra_sprite(&effects,trail_image);
                if(trail_slot>=0&&next_state<SC_STATES) {
                    int trail_head=next_state++;
                    int trail_tail=animation(&script,sc_iscript_animation(&script,
                        read_u32_le(images.bytes+ni*10+trail_image*4),SC_INIT),SC_TYPES+trail_slot,
                        trail_head,images.bytes[ni*4+trail_image]!=0,SC_GROUP_DEATH,
                        &cache->entries[extra_slot[trail_slot]].sprite,NULL,0);
                    if(trail_tail>=0) {
                        projectile_trail_states[w]=trail_head;
                        projectile_trail_repeats[w]=trail.sprite_count>1;
                    }
                }
            }
        }
        unsigned death=sc_iscript_animation(&script,scriptid,SC_DEATH);
        if(death&&next_state<SC_STATES) {
            if(!sheet) {
                k=extra_sprite(&effects,image);
                if(k<0)goto done;
                sheet=&cache->entries[extra_slot[k]].sprite;
            }
            int death_head=next_state++;
            sc_trail_t impact={.image=-1,.sprite=-1};
            int death_tail=animation(&script,death,SC_TYPES+k,death_head,
                images.bytes[ni*4+image]!=0,SC_GROUP_DEATH,sheet,&impact,0);
            if(death_tail>=0) {
                int hit=impact.image;
                if(hit<0&&impact.sprite>=0&&(unsigned)impact.sprite<ns)
                    hit=read_u16_le(sprites.bytes+(size_t)impact.sprite*2);
                int overlay=hit>=0?effect_state(&effects,(unsigned)hit,false):0;
                /* imgol creates another image on the bullet's sprite. Keep
                 * the missile's Death pose and run the hit image as a sibling
                 * visual; replacing the bullet here loses the missile during
                 * the wait and makes the two images mutually exclusive. */
                if(overlay&&impact.immediate&&!impact.parent_pose) {
                    projectile_hit_states[w]=overlay;
                    death_overlay[death_head].head=overlay;
                    death_overlay[death_head].offset=impact.image_offset;
                    death_overlay[death_head].random_wait=states[death_head].action==A_WaitRand;
                    states[death_head].action=A_DeathOverlay;
                } else if(overlay) states[death_tail].nextstate=overlay;
                projectile_death_states[w]=death_head;
            }
        }
    }
    if(attack_cue_overflow) goto done;
    load_construction(&effects, &units, image_ids);
    game_info.sprite_count=SC_TYPES+extra_count;
    for (int extra = 0; extra < extra_count; ++extra)
        image_ids[SC_TYPES + extra] = (unsigned)extra_image[extra];
    spritesheet_t ramp={0}; char ramp_path[2048];
    snprintf(ramp_path,sizeof(ramp_path),"%s/native/game/tunit.pcx",root);
    if(!W_LoadIndexedSheet(ramp_path,&ramp))goto done;
    for(int i=0;i<cache->count;i++)if(!cache->entries[i].alias) {
        spritesheet_t *sheet=&cache->entries[i].sprite;
        sheet->palette_maps=calloc(8,sizeof(*sheet->palette_maps));
        if(!sheet->palette_maps){R_FreeSprite(&ramp);goto done;}
        sheet->palette_map_count=8;
        for(int team=0;team<8;team++) {
            spritepalettemap_t *map=&sheet->palette_maps[team]; map->id=team;
            for(int k=0;k<256;k++)map->indices[k]=k;
            for(int k=0;k<8;k++)map->indices[8+k]=ramp.images[0].indices[team*8+k];
        }
    }
    R_FreeSprite(&ramp);
    ok=sc_load_worker_effects(root,&images,&names) &&
       compose_turrets(root,&units,&images,&names,image_ids,cache) &&
       sc_load_shadows(root,map,&images,&names,&script,image_ids,SC_TYPES+extra_count,cache) &&
       sc_load_warp_light(root,map) &&
       sc_load_selection(root,&units,&flingy,&sprites,&images,&names) &&
       sc_load_spell_overlays(root,&images,&names) &&
       R_BindSprites(cache,&game_info);
    printf("StarCraft graphics: %d unit entries, %d unique unit GRPs, %d effect sprites, %d visual states.\n",
           SC_TYPES,loaded,extra_count,next_state);
    if(!ok) goto done;
    ok=false;
    const blob_t *chk=map->mission;
    int decoration=0;
    for(size_t at=0;chk&&at<chk->size;) {
        const uint8_t *tag=chk->bytes+at,*data=tag+8;
        size_t size=read_u32_le(tag+4);
        if(!memcmp(tag,"THG2",4)) for(size_t i=0;i<size;i+=10) {
            const uint8_t *d=data+i;
            if(!(read_u16_le(d+8)&0x1000)) continue;
            unsigned id=read_u16_le(d);
            if(id>=ns) goto done;
            unsigned im=read_u16_le(sprites.bytes+id*2);
            if(im>=ni) goto done;
            const char *grp=sc_tbl_string(&names,read_u32_le(images.bytes+im*4));
            if(!grp) goto done;
            mapdecoration_t *dec=&map->decorations[decoration++];
            snprintf(dec->sprite_name,sizeof(dec->sprite_name),"sc-doodad-%u",im);
            const spritesheet_t *sheet=R_CacheLookup(cache,dec->sprite_name);
            if(!sheet) {
                if(cache->count>=MAX_DECORATION_SPRITES) goto done;
                cachedsprite_t *slot=&cache->entries[cache->count];
                snprintf(slot->name,sizeof(slot->name),"%s",dec->sprite_name);
                char path[512]; snprintf(path,sizeof(path),"unit/%s",grp);
                blob_t file={0};
                bool decoded=sc_read(root,path,&file)&&sc_decode_grp(&file,sc_palette,false,&slot->sprite);
                W_FreeFile(&file);
                if(!decoded) goto done;
                ++cache->count;
                sheet=&slot->sprite;
            }
            ivec2_t pixel={read_u16_le(d+2),read_u16_le(d+4)};
            dec->cell=(ivec2_t){pixel.x/32,pixel.y/32};
            dec->has_sprite_pivot=true;
            /* GRP crop pivot minus the native pixel remainder in this cell. */
            dec->sprite_pivot=ivec2_sub(sheet->cells[0].ground_point,
                                      (ivec2_t){pixel.x%32,pixel.y%32});
            dec->frame2_index=dec->frame3_index=-1;
        }
        at+=8+size;
    }
    ok=true;
done:
    if(!ok) { free(attack_cue_pcs); attack_cue_pcs=NULL; attack_cue_pc_count=0; attack_cue_pc_capacity=0; }
    W_FreeFile(&units); W_FreeFile(&flingy); W_FreeFile(&sprites); W_FreeFile(&images); W_FreeFile(&names); W_FreeFile(&script);
    return ok;
}
/* portdata.dat is column-major: idle names, then talking names (u32 tbl ids). */
bool sc_portrait_movie(const char *root,int id,bool talking,char *path,size_t size) {
    blob_t dat={0},tbl={0};bool ok=false;
    if(!sc_read(root,"arr/portdata.dat",&dat)||!sc_read(root,"arr/portdata.tbl",&tbl))goto done;
    unsigned count=(unsigned)(dat.size/12);
    if(id<0||(unsigned)id>=count)goto done;
    const char *name=sc_tbl_string(&tbl,read_u32_le(dat.bytes+(talking?count*4:0)+id*4));
    if(!name)goto done;
    snprintf(path,size,"%s/native/portrait/%s0.smk",root,name);
    for(char *p=path+strlen(root)+1;*p;p++){if(*p=='\\')*p='/';*p=(char)tolower((unsigned char)*p);}
    ok=true;
done:W_FreeFile(&dat);W_FreeFile(&tbl);return ok;
}
bool sc_portrait(const char *root,int id,char *path,size_t size) {
    return sc_portrait_movie(root,id,false,path,size);
}
