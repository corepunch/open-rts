#include "sc_local.h"
#include <stdio.h>
#include <string.h>
/* Writable: a map's UNIx/UNIS section overlays it (see rules.c). */
sc_unit_t sc_units[SC_TYPES] = {
#define SC_UNIT(id,name,rank,hp,flags,w,h,sight,orders,race,minerals,gas,portrait,time,supply,used,armor,armor_up,build_score,destroy_score,shields,subunit,ground,air,size,speed,space,space_provided,addon_x,addon_y,left,top,right,bottom,turn,availability) \
    [id] = {name,rank,hp,flags,{w,h},sight,orders,race,minerals,gas,portrait,time,supply,used,armor,armor_up,build_score,destroy_score,shields,subunit,ground,air,size,speed,space,space_provided,{addon_x,addon_y},{-(int)left,-(int)top,left+right+1,top+bottom+1},turn,availability},
#include "units.inc"
#undef SC_UNIT
};
typedef struct { uint8_t width,height; } scv_building_sprite_size_t;
static const scv_building_sprite_size_t scv_building_sprite_sizes[MT_BUNKER - MT_COMMAND_CENTER + 1] = {
#define SC_SCV_SPRITE_SIZE(type,width,height) [type - MT_COMMAND_CENTER] = {width,height},
#include "scv_sprite_sizes.inc"
#undef SC_SCV_SPRITE_SIZE
};
bool sc_scv_sprite_size(uint16_t type_id,isize2_t *size) {
    if(!size) return false;
    *size=(isize2_t){0,0};
    if(type_id<MT_COMMAND_CENTER||type_id>MT_BUNKER) return false;
    const scv_building_sprite_size_t *native=&scv_building_sprite_sizes[type_id-MT_COMMAND_CENTER];
    if(!native->width||!native->height) return false;
    *size=(isize2_t){native->width,native->height};
    return true;
}
sc_upgrade_t sc_upgrades[SC_UPGRADES] = {
#define SC_UPGRADE(id,name,minerals,mf,gas,gf,time,tf,icon,race,max) [id] = {name,minerals,mf,gas,gf,time,tf,icon,race,max},
#include "upgrades.inc"
#undef SC_UPGRADE
};
sc_weapon_t sc_weapons[SC_WEAPONS] = {
#define SC_WEAPON(id,name,damage,bonus,cooldown,factor,upgrade,type,explosion,behavior,min,max,inner,medium,outer,targets,icon,flingy,speed,accel,turn,movement,lifetime,spin,forward,upward) \
    [id] = {name,damage,bonus,cooldown,factor,upgrade,type,explosion,behavior,min,max,{inner,medium,outer},targets,icon,flingy,speed,accel,turn,movement,lifetime,spin,forward,upward},
#include "weapons.inc"
#undef SC_WEAPON
};
int sc_projectile_states[SC_WEAPONS];
sc_tech_t sc_techs[SC_TECHS] = {
#define SC_TECH(id,name,minerals,gas,time,energy,race,icon) [id] = {name,minerals,gas,time,energy,race,icon},
#include "techs.inc"
#undef SC_TECH
};
char sc_names[SC_TYPES][16];
const char *sprnames[SC_SPRITES];
state_t states[SC_STATES];
mobjinfo_t mobjinfo[NUMMOBJTYPES];
gameinfo_t game_info = {
    .sprnames=sprnames,.sprite_count=SC_TYPES,.states=states,.state_count=SC_STATES,
    .mobjinfo=mobjinfo,.mobj_type_count=NUMMOBJTYPES,.null_state=S_NULL,
    .draw_underlays=sc_draw_selection_circle,.draw_overlays=sc_draw_overlays,
    .draw_shadow=sc_draw_shadow,.draw_world_overlays=sc_draw_world_overlays,.sound=&sc_soundinfo,
};
void sc_init_info(void) {
    memset(states,0,sizeof(states));
    memset(mobjinfo,0,sizeof(mobjinfo));
    memset(sc_projectile_states,0,sizeof(sc_projectile_states));
    for(int i=0;i<SC_TYPES;i++) {
        snprintf(sc_names[i],sizeof(sc_names[i]),"sc-%03d",i);
        sprnames[i]=sc_names[i];
        int stand=1+i*2,walk=stand+1;
        states[stand]=(state_t){.sprite=i,.tics=1,.action=A_Look,.nextstate=stand};
        states[walk]=(state_t){.sprite=i,.tics=1,.action=A_Chase,.nextstate=walk,.group=2};
        int attack=1+SC_TYPES*2+i;
        states[attack]=(state_t){.sprite=i,.tics=1,.action=A_Attack,.nextstate=stand,.group=3};
        mobjinfo[i+1]=(mobjinfo_t){.doomednum=i,.spawnstate=stand,.seestate=walk,
            .missilestate=attack,.spawnhealth=sc_units[i].hp>0?sc_units[i].hp:1,.radius=8,.mass=100};
    }
    /* A tank stands still for the transform, then A_Deploy swaps its type. This
     * engine takes two seconds either way. */
    int frames=48*RTS_TICRATE/24;
    states[SC_SIEGE_STATE]=(state_t){.sprite=MT_SIEGE_TANK-1,.tics=frames,.nextstate=SC_SIEGE_STATE+1};
    states[SC_SIEGE_STATE+1]=(state_t){.sprite=MT_SIEGE_TANK-1,.tics=1,.action=A_SiegeMorph,.nextstate=1+(MT_SIEGE_MODE-1)*2};
    states[SC_UNSIEGE_STATE]=(state_t){.sprite=MT_SIEGE_MODE-1,.tics=frames,.action=A_SiegeBegin,.nextstate=SC_UNSIEGE_STATE+1};
    states[SC_UNSIEGE_STATE+1]=(state_t){.sprite=MT_SIEGE_MODE-1,.tics=1,.action=A_SiegeMorph,.nextstate=1+(MT_SIEGE_TANK-1)*2};
    states[SC_PROJECTILE_STATE]=(state_t){.sprite=0,.tics=-1,.nextstate=SC_PROJECTILE_STATE};
    states[SC_DUKE_SIEGE_STATE]=(state_t){.sprite=MT_DUKE_TANK-1,.tics=frames,.nextstate=SC_DUKE_SIEGE_STATE+1};
    states[SC_DUKE_SIEGE_STATE+1]=(state_t){.sprite=MT_DUKE_TANK-1,.tics=1,.action=A_SiegeMorph,.nextstate=1+(MT_DUKE_SIEGE-1)*2};
    states[SC_DUKE_UNSIEGE_STATE]=(state_t){.sprite=MT_DUKE_SIEGE-1,.tics=frames,.action=A_SiegeBegin,.nextstate=SC_DUKE_UNSIEGE_STATE+1};
    states[SC_DUKE_UNSIEGE_STATE+1]=(state_t){.sprite=MT_DUKE_SIEGE-1,.tics=1,.action=A_SiegeMorph,.nextstate=1+(MT_DUKE_TANK-1)*2};
    mobjinfo[MT_SC_PROJECTILE]=(mobjinfo_t){.doomednum=-1,.spawnstate=SC_PROJECTILE_STATE,
        .spawnhealth=1,.flags=MF_NOBLOCKMAP};
}
