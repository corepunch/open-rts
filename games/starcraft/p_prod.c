#include "sc_local.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
/* Stargus command cards, with native DAT costs and build times.
 * Orders, queues, payment, placement and spawning belong to the engine. */
/* Retail tech tree: an add-on prerequisite whose building is the maker must
 * be attached to that maker (a Siege Tank needs its Factory's Machine Shop). */
static const struct { mobjtype_id_t type, maker, prerequisite, also; } recipes[] = {
    {MT_SCV, MT_COMMAND_CENTER, MT_NONE, MT_NONE},
    {MT_MARINE, MT_BARRACKS, MT_NONE, MT_NONE},
    {MT_FIREBAT, MT_BARRACKS, MT_ACADEMY, MT_NONE},
    {MT_GHOST, MT_BARRACKS, MT_ACADEMY, MT_COVERT_OPS},
    {MT_COMMAND_CENTER, MT_SCV, MT_NONE, MT_NONE},
    {MT_SUPPLY_DEPOT, MT_SCV, MT_NONE, MT_NONE},
    {MT_REFINERY, MT_SCV, MT_NONE, MT_NONE},
    {MT_BARRACKS, MT_SCV, MT_COMMAND_CENTER, MT_NONE},
    {MT_ACADEMY, MT_SCV, MT_BARRACKS, MT_NONE},
    {MT_ENGINEERING_BAY, MT_SCV, MT_COMMAND_CENTER, MT_NONE},
    {MT_MISSILE_TURRET, MT_SCV, MT_ENGINEERING_BAY, MT_NONE},
    {MT_BUNKER, MT_SCV, MT_BARRACKS, MT_NONE},
    {MT_FACTORY, MT_SCV, MT_BARRACKS, MT_NONE},
    {MT_STARPORT, MT_SCV, MT_FACTORY, MT_NONE},
    {MT_SCIENCE_FACILITY, MT_SCV, MT_STARPORT, MT_NONE},
    {MT_ARMORY, MT_SCV, MT_FACTORY, MT_NONE},
    {MT_VULTURE, MT_FACTORY, MT_NONE, MT_NONE},
    {MT_SIEGE_TANK, MT_FACTORY, MT_MACHINE_SHOP, MT_NONE},
    {MT_GOLIATH, MT_FACTORY, MT_ARMORY, MT_NONE},
    {MT_WRAITH, MT_STARPORT, MT_NONE, MT_NONE},
    {MT_DROPSHIP, MT_STARPORT, MT_CONTROL_TOWER, MT_NONE},
    {MT_SCIENCE_VESSEL, MT_STARPORT, MT_CONTROL_TOWER, MT_SCIENCE_FACILITY},
    {MT_BATTLECRUISER, MT_STARPORT, MT_CONTROL_TOWER, MT_PHYSICS_LAB},
    /* Add-ons are built by their building, beside it. */
    {MT_COMSAT_STATION, MT_COMMAND_CENTER, MT_ACADEMY, MT_NONE},
    {MT_NUCLEAR_SILO, MT_COMMAND_CENTER, MT_COVERT_OPS, MT_NONE},
    {MT_MACHINE_SHOP, MT_FACTORY, MT_NONE, MT_NONE},
    {MT_CONTROL_TOWER, MT_STARPORT, MT_NONE, MT_NONE},
    {MT_COVERT_OPS, MT_SCIENCE_FACILITY, MT_NONE, MT_NONE},
    {MT_PHYSICS_LAB, MT_SCIENCE_FACILITY, MT_NONE, MT_NONE},
    /* What a hangar holds is made where it is kept. */
    {MT_NUCLEAR_MISSILE, MT_NUCLEAR_SILO, MT_NONE, MT_NONE},
    {MT_INTERCEPTOR, MT_CARRIER, MT_NONE, MT_NONE},
    {MT_SCARAB, MT_REAVER, MT_NONE, MT_NONE},
    {MT_NEXUS, MT_PROBE, MT_NONE, MT_NONE},
    {MT_PYLON, MT_PROBE, MT_NONE, MT_NONE},
    {MT_ASSIMILATOR, MT_PROBE, MT_NONE, MT_NONE},
    {MT_GATEWAY, MT_PROBE, MT_NEXUS, MT_NONE},
    {MT_FORGE, MT_PROBE, MT_NEXUS, MT_NONE},
    {MT_PHOTON_CANNON, MT_PROBE, MT_FORGE, MT_NONE},
    {MT_CYBERNETICS_CORE, MT_PROBE, MT_GATEWAY, MT_NONE},
    {MT_SHIELD_BATTERY, MT_PROBE, MT_GATEWAY, MT_NONE},
    {MT_ROBOTICS_FACILITY, MT_PROBE, MT_CYBERNETICS_CORE, MT_NONE},
    {MT_STARGATE, MT_PROBE, MT_CYBERNETICS_CORE, MT_NONE},
    {MT_CITADEL_OF_ADUN, MT_PROBE, MT_CYBERNETICS_CORE, MT_NONE},
    {MT_ROBOTICS_SUPPORT_BAY, MT_PROBE, MT_ROBOTICS_FACILITY, MT_NONE},
    {MT_FLEET_BEACON, MT_PROBE, MT_STARGATE, MT_NONE},
    {MT_TEMPLAR_ARCHIVES, MT_PROBE, MT_CITADEL_OF_ADUN, MT_NONE},
    {MT_OBSERVATORY, MT_PROBE, MT_ROBOTICS_FACILITY, MT_NONE},
    {MT_ARBITER_TRIBUNAL, MT_PROBE, MT_TEMPLAR_ARCHIVES, MT_STARGATE},
    {MT_PROBE, MT_NEXUS, MT_NONE, MT_NONE},
    {MT_ZEALOT, MT_GATEWAY, MT_NONE, MT_NONE},
    {MT_DRAGOON, MT_GATEWAY, MT_CYBERNETICS_CORE, MT_NONE},
    {MT_HIGH_TEMPLAR, MT_GATEWAY, MT_TEMPLAR_ARCHIVES, MT_NONE},
    {MT_SHUTTLE, MT_ROBOTICS_FACILITY, MT_NONE, MT_NONE},
    {MT_REAVER, MT_ROBOTICS_FACILITY, MT_ROBOTICS_SUPPORT_BAY, MT_NONE},
    {MT_OBSERVER, MT_ROBOTICS_FACILITY, MT_OBSERVATORY, MT_NONE},
    {MT_SCOUT, MT_STARGATE, MT_NONE, MT_NONE},
    {MT_CARRIER, MT_STARGATE, MT_FLEET_BEACON, MT_NONE},
    {MT_ARBITER, MT_STARGATE, MT_ARBITER_TRIBUNAL, MT_NONE},
    {MT_HATCHERY, MT_DRONE, MT_NONE, MT_NONE},
    {MT_CREEP_COLONY, MT_DRONE, MT_NONE, MT_NONE},
    {MT_EXTRACTOR, MT_DRONE, MT_NONE, MT_NONE},
    {MT_SPAWNING_POOL, MT_DRONE, MT_HATCHERY, MT_NONE},
    {MT_EVOLUTION_CHAMBER, MT_DRONE, MT_HATCHERY, MT_NONE},
    {MT_HYDRALISK_DEN, MT_DRONE, MT_SPAWNING_POOL, MT_NONE},
    {MT_SPIRE, MT_DRONE, MT_LAIR, MT_NONE},
    {MT_QUEENS_NEST, MT_DRONE, MT_LAIR, MT_NONE},
    {MT_NYDUS_CANAL, MT_DRONE, MT_HIVE, MT_NONE},
    {MT_ULTRALISK_CAVERN, MT_DRONE, MT_HIVE, MT_NONE},
    {MT_DEFILER_MOUND, MT_DRONE, MT_HIVE, MT_NONE},
    /* Zerg morphs: a building or unit turns into the product where it is.
     * Larva products are offered on the hatchery too (see init_products). */
    {MT_LAIR, MT_HATCHERY, MT_SPAWNING_POOL, MT_NONE},
    {MT_HIVE, MT_LAIR, MT_QUEENS_NEST, MT_NONE},
    {MT_GREATER_SPIRE, MT_SPIRE, MT_HIVE, MT_NONE},
    {MT_SUNKEN_COLONY, MT_CREEP_COLONY, MT_SPAWNING_POOL, MT_NONE},
    {MT_SPORE_COLONY, MT_CREEP_COLONY, MT_EVOLUTION_CHAMBER, MT_NONE},
    {MT_DRONE, MT_LARVA, MT_NONE, MT_NONE},
    {MT_ZERGLING, MT_LARVA, MT_SPAWNING_POOL, MT_NONE},
    {MT_OVERLORD, MT_LARVA, MT_NONE, MT_NONE},
    {MT_HYDRALISK, MT_LARVA, MT_HYDRALISK_DEN, MT_NONE},
    {MT_MUTALISK, MT_LARVA, MT_SPIRE, MT_NONE},
    {MT_SCOURGE, MT_LARVA, MT_SPIRE, MT_NONE},
    {MT_QUEEN, MT_LARVA, MT_QUEENS_NEST, MT_NONE},
    {MT_ULTRALISK, MT_LARVA, MT_ULTRALISK_CAVERN, MT_NONE},
    {MT_DEFILER, MT_LARVA, MT_DEFILER_MOUND, MT_NONE},
    {MT_GUARDIAN, MT_MUTALISK, MT_GREATER_SPIRE, MT_NONE},
    /* A Command Center the Queen took breeds Infested Terrans. */
    {MT_INFESTED_TERRAN, MT_INFESTED_COMMAND_CENTER, MT_NONE, MT_NONE},
};
/* Researching buildings (upgrades.dat names no maker), Stargus's command
 * cards; Brood War research is left out. Levels 2 and 3 need a later
 * building, as in retail: a Science Facility for Terran, Lair and Hive for
 * Zerg, Templar Archives, Fleet Beacon or a Cybernetics Core for Protoss. */
static const struct { int upgrade; mobjtype_id_t maker, level2, level3; } research[] = {
    {7,MT_ENGINEERING_BAY,MT_SCIENCE_FACILITY,MT_SCIENCE_FACILITY},
    {0,MT_ENGINEERING_BAY,MT_SCIENCE_FACILITY,MT_SCIENCE_FACILITY},
    {8,MT_ARMORY,MT_SCIENCE_FACILITY,MT_SCIENCE_FACILITY},{1,MT_ARMORY,MT_SCIENCE_FACILITY,MT_SCIENCE_FACILITY},
    {9,MT_ARMORY,MT_SCIENCE_FACILITY,MT_SCIENCE_FACILITY},{2,MT_ARMORY,MT_SCIENCE_FACILITY,MT_SCIENCE_FACILITY},
    {16,MT_ACADEMY,MT_NONE,MT_NONE},
    {10,MT_EVOLUTION_CHAMBER,MT_LAIR,MT_HIVE},{11,MT_EVOLUTION_CHAMBER,MT_LAIR,MT_HIVE},{3,MT_EVOLUTION_CHAMBER,MT_LAIR,MT_HIVE},
    {12,MT_SPIRE,MT_LAIR,MT_HIVE},{4,MT_SPIRE,MT_LAIR,MT_HIVE},
    {27,MT_SPAWNING_POOL,MT_NONE,MT_NONE},{29,MT_HYDRALISK_DEN,MT_NONE,MT_NONE},{30,MT_HYDRALISK_DEN,MT_NONE,MT_NONE},
    {13,MT_FORGE,MT_TEMPLAR_ARCHIVES,MT_TEMPLAR_ARCHIVES},{5,MT_FORGE,MT_TEMPLAR_ARCHIVES,MT_TEMPLAR_ARCHIVES},
    {15,MT_FORGE,MT_CYBERNETICS_CORE,MT_CYBERNETICS_CORE},
    {14,MT_CYBERNETICS_CORE,MT_FLEET_BEACON,MT_FLEET_BEACON},{6,MT_CYBERNETICS_CORE,MT_FLEET_BEACON,MT_FLEET_BEACON},
    {33,MT_CYBERNETICS_CORE,MT_NONE,MT_NONE},{34,MT_CITADEL_OF_ADUN,MT_NONE,MT_NONE},
    {17,MT_MACHINE_SHOP,MT_NONE,MT_NONE},{22,MT_CONTROL_TOWER,MT_NONE,MT_NONE},{20,MT_COVERT_OPS,MT_NONE,MT_NONE},{21,MT_COVERT_OPS,MT_NONE,MT_NONE},{23,MT_PHYSICS_LAB,MT_NONE,MT_NONE},
    {19,MT_SCIENCE_FACILITY,MT_NONE,MT_NONE},{31,MT_QUEENS_NEST,MT_NONE,MT_NONE},{32,MT_DEFILER_MOUND,MT_NONE,MT_NONE},{40,MT_TEMPLAR_ARCHIVES,MT_NONE,MT_NONE},
    {35,MT_ROBOTICS_SUPPORT_BAY,MT_NONE,MT_NONE},{36,MT_ROBOTICS_SUPPORT_BAY,MT_NONE,MT_NONE},{43,MT_FLEET_BEACON,MT_NONE,MT_NONE},
    /* Retail's remaining base-game research: speed, sight, transport and
     * energy upgrades. The Lair's are offered on a Hive too. */
    {24,MT_LAIR,MT_NONE,MT_NONE},{25,MT_LAIR,MT_NONE,MT_NONE},{26,MT_LAIR,MT_NONE,MT_NONE},
    {28,MT_SPAWNING_POOL,MT_NONE,MT_NONE},
    {37,MT_ROBOTICS_SUPPORT_BAY,MT_NONE,MT_NONE},{38,MT_OBSERVATORY,MT_NONE,MT_NONE},{39,MT_OBSERVATORY,MT_NONE,MT_NONE},
    {41,MT_FLEET_BEACON,MT_NONE,MT_NONE},{42,MT_FLEET_BEACON,MT_NONE,MT_NONE},{44,MT_ARBITER_TRIBUNAL,MT_NONE,MT_NONE},
};
/* A research that a second building also offers, and one that needs a
 * building before its first level (Adrenal Glands waits for a Hive). */
static mobjtype_id_t research_also(mobjtype_id_t maker) {
    return maker==MT_SPIRE?MT_GREATER_SPIRE:maker==MT_LAIR?MT_HIVE:MT_NONE;
}
static mobjtype_id_t research_needs(int upgrade) { return upgrade==28?MT_HIVE:MT_NONE; }
/* Where techdata.dat abilities are researched. Burrowing is offered on
 * every hatchery tier. */
static const struct { int tech; mobjtype_id_t maker; } tech_research[] = {
    {SC_TECH_STIM_PACKS,MT_ACADEMY},{SC_TECH_SPIDER_MINES,MT_MACHINE_SHOP},{SC_TECH_BURROWING,MT_HATCHERY},
    {SC_TECH_RECALL,MT_ARBITER_TRIBUNAL},{SC_TECH_STASIS_FIELD,MT_ARBITER_TRIBUNAL},
    {SC_TECH_SIEGE_MODE,MT_MACHINE_SHOP},{SC_TECH_CLOAKING_FIELD,MT_CONTROL_TOWER},
    {SC_TECH_LOCKDOWN,MT_COVERT_OPS},{SC_TECH_PERSONNEL_CLOAKING,MT_COVERT_OPS},{SC_TECH_YAMATO_GUN,MT_PHYSICS_LAB},
    {SC_TECH_EMP,MT_SCIENCE_FACILITY},{SC_TECH_IRRADIATE,MT_SCIENCE_FACILITY},
    {SC_TECH_SPAWN_BROODLING,MT_QUEENS_NEST},{SC_TECH_ENSNARE,MT_QUEENS_NEST},
    {SC_TECH_PLAGUE,MT_DEFILER_MOUND},{SC_TECH_CONSUME,MT_DEFILER_MOUND},
    {SC_TECH_PSIONIC_STORM,MT_TEMPLAR_ARCHIVES},{SC_TECH_HALLUCINATION,MT_TEMPLAR_ARCHIVES},
};
enum { SC_RECIPES = sizeof(recipes)/sizeof(*recipes), SC_RESEARCH = sizeof(research)/sizeof(*research),
       SC_TECH_RESEARCH = sizeof(tech_research)/sizeof(*tech_research) };
/* One product per level: ui id 1000 + upgrade*4 + the level it starts from;
 * a tech is SC_TECH_UI + its techdata row. */
static StaticProductDefinition products[SC_RECIPES+SC_RESEARCH*3+SC_TECH_RESEARCH];
static int product_count;
static bool upgrade_product(const StaticProductDefinition *p,int *upgrade,int *tier) {
    if(!p||p->product_class!=RTS_PRODUCT_UPGRADE)return false;
    *upgrade=(p->product_type-SC_UPGRADE_UI)/4; *tier=(p->product_type-SC_UPGRADE_UI)%4;
    return *upgrade>=0&&*upgrade<SC_UPGRADES;
}
/* The techdata row a research product teaches, or -1. */
static int tech_product(const StaticProductDefinition *p) {
    return p&&p->product_class==RTS_PRODUCT_UPGRADE&&p->product_type>=SC_TECH_UI&&
        p->product_type<SC_TECH_UI+SC_TECHS?p->product_type-SC_TECH_UI:-1;
}
/* level.upgrades[upgrade][owner].weapon holds the level for every upgrades.dat
 * id, so it is saved and hashed with the level; a level load clears it. */
/* The catalog row that raises `upgrade` to `level`: one product per level. */
int sc_upgrade_product(int upgrade,int level) {
    return level>=1&&level<=3&&upgrade>=0&&upgrade<SC_UPGRADES?SC_UPGRADE_UI+upgrade*4+level-1:0;
}
int sc_upgrade_level(int owner,int upgrade) {
    return owner>=0&&owner<8&&upgrade>=0&&upgrade<SC_UPGRADES?level.upgrades[upgrade][owner].weapon:0;
}
bool sc_tech_available(int owner,int tech) {
    const sc_mission_t *mission=level.mission;
    return owner>=0&&owner<8&&tech>=0&&tech<SC_TECHS&&
        (!mission||!mission->research_rules_loaded||mission->tech_available[owner][tech]);
}
static bool products_built;
static void init_products(void) {
    if(products_built)return;
    product_count=0;
    for(unsigned i=0;i<sizeof(recipes)/sizeof(*recipes);i++) {
        mobjtype_id_t type=recipes[i].type,maker=recipes[i].maker; const sc_unit_t *u=&sc_units[type-1];
        StaticProductDefinition *p=&products[product_count++];
        *p=(StaticProductDefinition){.row_id=type,.ui_id=type,.label=u->name,
            .cost=u->minerals,.extra_costs={u->gas},.icon_frame=type-1,
            .product_class=(u->flags&1)?RTS_PRODUCT_BUILDING:RTS_PRODUCT_UNIT,
            .product_type=type,.makers={maker},.maker_count=1,
            .worker_build=(u->flags&1)&&(sc_units[maker-1].flags&8),
            .prerequisites={recipes[i].prerequisite,recipes[i].also},
            .prerequisite_count=(recipes[i].prerequisite!=MT_NONE)+(recipes[i].also!=MT_NONE)};
        /* Selecting a hatchery offers its larvae's card. */
        if(maker==MT_LARVA)
            memcpy(p->makers,(int[]){MT_LARVA,MT_HATCHERY,MT_LAIR,MT_HIVE},sizeof(int[4])),p->maker_count=4;
        else if(type==MT_INTERCEPTOR || type==MT_SCARAB) {
            p->makers[1]=type==MT_INTERCEPTOR?MT_GANTRITHOR:MT_WARBRINGER;
            p->maker_count=2;
        }
    }
    for(unsigned i=0;i<SC_RESEARCH;i++) {
        const sc_upgrade_t *u=&sc_upgrades[research[i].upgrade];
        for(int tier=0;tier<u->max_level&&tier<3;tier++) {
            int id=SC_UPGRADE_UI+research[i].upgrade*4+tier;
            mobjtype_id_t later=tier==1?research[i].level2:tier==2?research[i].level3:
                research_needs(research[i].upgrade);
            mobjtype_id_t also=research_also(research[i].maker);
            products[product_count++]=(StaticProductDefinition){.row_id=id,.ui_id=id,.label=u->name,
                .prerequisites={later},.prerequisite_count=later!=MT_NONE,
                .cost=u->minerals+tier*u->mineral_factor,.extra_costs={u->gas+tier*u->gas_factor},
                .icon_frame=u->icon,.product_class=RTS_PRODUCT_UPGRADE,.product_type=id,
                .makers={research[i].maker,also},.maker_count=also!=MT_NONE?2:1};
        }
    }
    for(unsigned i=0;i<SC_TECH_RESEARCH;i++) {
        const sc_tech_t *t=&sc_techs[tech_research[i].tech]; int id=SC_TECH_UI+tech_research[i].tech;
        products[product_count++]=(StaticProductDefinition){.row_id=id,.ui_id=id,.label=t->name,
            .cost=t->minerals,.extra_costs={t->gas},.icon_frame=t->icon,.product_class=RTS_PRODUCT_UPGRADE,
            .product_type=id,.makers={tech_research[i].maker},.maker_count=1};
        if(tech_research[i].maker==MT_HATCHERY)
            memcpy(products[product_count-1].makers,(int[]){MT_HATCHERY,MT_LAIR,MT_HIVE},sizeof(int[3])),
            products[product_count-1].maker_count=3;
    }
    products_built=true;
}
/* The catalog prices come from the unit and upgrade tables: after a map's
 * overrides they are built again. */
void sc_rebuild_products(void) { products_built=false; init_products(); }
/* A Zerg product other than research or a drone's building takes the
 * maker's place: larva and mutalisk through an egg, buildings directly. */
static bool zerg_morph(const StaticProductDefinition *p) {
    return p&&p->product_class!=RTS_PRODUCT_UPGRADE&&!p->worker_build&&p->makers[0]>0&&
        p->makers[0]<=SC_TYPES&&(sc_units[p->makers[0]-1].race&1)&&
        p->makers[0]!=MT_INFESTED_COMMAND_CENTER; /* It trains, as the Command Center did. */
}
/* Zerglings and scourge hatch two to an egg (units.dat flag 0x400). */
static int per_egg(int type) {
    return type>0&&type<=SC_TYPES&&(sc_units[type-1].flags&0x400)?2:1;
}
bool sc_counts_as(uint16_t type,uint16_t as) {
    return type==as||(as==MT_HATCHERY&&(type==MT_LAIR||type==MT_HIVE))||(as==MT_LAIR&&type==MT_HIVE)||
        (as==MT_SPIRE&&type==MT_GREATER_SPIRE);
}
bool sc_owner_has(int owner,uint16_t type) {
    static const uint16_t higher[]={MT_LAIR,MT_HIVE,MT_GREATER_SPIRE};
    if(G_ModelHasActorType(NULL,owner,type))return true;
    for(unsigned i=0;i<sizeof(higher)/sizeof(*higher);i++)
        if(sc_counts_as(higher[i],type)&&G_ModelHasActorType(NULL,owner,higher[i]))return true;
    return false;
}
/* Only the next level is offered, and only while no building of the owner
 * is already researching it. */
static bool researching(int owner,int product_type) {
    if(!thinkercap.next)return false;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||!mo->production||
           mo->production->product_class!=RTS_PRODUCT_UPGRADE||!mo->production->queue_count)continue;
        if(mo->production->product_type==product_type)return true;
    }
    return false;
}
bool sc_upgrade_offered(int owner,const StaticProductDefinition *p) {
    int upgrade,tier,tech=tech_product(p);
    if(tech>=0)return sc_tech_available(owner,tech)&&!level.upgrades[SC_UPGRADES+tech][owner].weapon;
    if(!upgrade_product(p,&upgrade,&tier))return true;
    if(owner<0||owner>=8)return false;
    const sc_mission_t *mission=level.mission;
    int max_level=mission&&mission->research_rules_loaded?
        mission->upgrade_max_level[owner][upgrade]:sc_upgrades[upgrade].max_level;
    return tier==sc_upgrade_level(owner,upgrade)&&tier<max_level&&tier<sc_upgrades[upgrade].max_level;
}
int G_ModelGetProducts(const RtsGameModel *m,int owner,StaticProductDefinition *out,int cap) {
    (void)m;(void)owner;init_products();int n=product_count;
    if(!out||cap<1)return 0;if(n>cap)n=cap;memcpy(out,products,(size_t)n*sizeof(*out));return n;
}
const StaticProductDefinition *G_ModelProductByUIId(const RtsGameModel *m,int id) {
    (void)m;init_products();for(int i=0;i<product_count;i++)if(products[i].ui_id==id)return &products[i];return NULL;
}
const StaticProductDefinition *G_ModelProductByClassType(const RtsGameModel *m,int cls,int type) {
    const StaticProductDefinition *p=G_ModelProductByUIId(m,type);return p&&(int)p->product_class==cls?p:NULL;
}
bool G_ModelProductAvailable(const RtsGameModel *m,int owner,const StaticProductDefinition *p) {
    if(!p)return false;
    (void)m;
    if(p->product_class!=RTS_PRODUCT_UPGRADE&&sc_unit_unavailable(owner,p->product_type))return false;
    for(int i=0;i<p->prerequisite_count;i++)if(!sc_owner_has(owner,p->prerequisites[i]))return false;
    if(!R_RowsMet(owner,p))return false;
    if(p->product_class==RTS_PRODUCT_UPGRADE)
        return sc_upgrade_offered(owner,p)&&!researching(owner,p->product_type)&&sc_owner_has(owner,p->makers[0]);
    return true;
}
/* A unit's name without its race: "Terran Academy" reads "Academy". */
static const char *short_name(int type) {
    const char *name=type>0&&type<=SC_TYPES?sc_units[type-1].name:"";
    const char *space=strchr(name,' ');
    return space&&(!strncmp(name,"Terran ",7)||!strncmp(name,"Zerg ",5)||!strncmp(name,"Protoss ",8))?space+1:name;
}
/* Retail command cards grey what the tech tree withholds and name what it
 * needs; what the map forbids, research already done or under way, and a
 * second add-on are not shown at all. `maker` may be NULL. */
sc_lock_t sc_product_lock(int owner,const mobj_t *maker,const StaticProductDefinition *p,char *why,size_t n) {
    if(why&&n)why[0]=0;
    if(!p)return SC_LOCK_HIDDEN;
    if(p->product_class==RTS_PRODUCT_UPGRADE) {
        if(!sc_upgrade_offered(owner,p)||researching(owner,p->product_type))return SC_LOCK_HIDDEN;
    } else if(sc_unit_unavailable(owner,p->product_type))return SC_LOCK_HIDDEN;
    if(maker&&sc_addon_parent((uint16_t)p->product_type)==maker->type_id&&sc_addon_of(maker))return SC_LOCK_HIDDEN;
    int missing[4],count=0;
    for(int i=0;i<p->prerequisite_count&&count<4;i++) {
        int need=p->prerequisites[i];
        const mobj_t *own=maker?sc_addon_ready(maker):NULL;
        bool attached=maker&&sc_addon_parent((uint16_t)need)==maker->type_id;
        if(attached?(!own||own->type_id!=need):!sc_owner_has(owner,(uint16_t)need))missing[count++]=need;
    }
    if(count) {
        if(why&&n) {
            snprintf(why,n,"Requires: ");
            for(int i=0;i<count;i++) {
                size_t used=strlen(why);
                snprintf(why+used,n-used,"%s%s",i?", ":"",short_name(missing[i]));
            }
        }
        return SC_LOCK_GREYED;
    }
    if(!G_ModelProductAvailable(NULL,owner,p)) {
        if(why&&n)snprintf(why,n,"Requirements are not met");
        return SC_LOCK_GREYED;
    }
    return SC_LOCK_OPEN;
}
/* Research stays in its building: the engine's actor id is the maker's. */
uint16_t G_ModelActorIdForProduct(const StaticProductDefinition *p) {
    if(p&&p->product_class==RTS_PRODUCT_UPGRADE)return (uint16_t)p->makers[0];
    return p?p->product_type:0;
}
int G_ModelBuildingFrameForProduct(const StaticProductDefinition *p) { (void)p;return 0; }
int G_ModelBuildingStateForProduct(const gameinfo_t *g,const StaticProductDefinition *p) { return p?g->mobjinfo[p->product_type].spawnstate:0; }
static int construction_frames(int build_time) { return build_time > 0 ? build_time : 1; }
static int frames_to_ms(int frames) { return (frames*1000+23)/24; }
int G_ModelProductTrainingTimeMs(const StaticProductDefinition *p) {
    int upgrade,tier;
    if(upgrade_product(p,&upgrade,&tier)) {
        const sc_upgrade_t *u=&sc_upgrades[upgrade];
        return ((u->time+tier*u->time_factor)*1000+23)/24;
    }
    if(tech_product(p)>=0)return (sc_techs[tech_product(p)].time*1000+23)/24;
    if(p&&p->product_class==RTS_PRODUCT_BUILDING&&p->product_type>0&&
       p->product_type<=SC_TYPES&&(p->worker_build||sc_addon_parent((uint16_t)p->product_type))&&
       sc_units[p->product_type-1].build_time==0)
        return frames_to_ms(1);
    return p?(sc_units[p->product_type-1].build_time*1000+23)/24:0;
}

static bool sc_worker_build_product(const mobj_t *builder,const StaticProductDefinition *p) {
    return builder&&p&&p->product_class==RTS_PRODUCT_BUILDING&&
        p->product_type>0&&p->product_type<=SC_TYPES&&
        ((p->worker_build&&p->makers[0]==builder->type_id) ||
         (builder->type_id==MT_DRONE&&p->makers[0]==MT_DRONE));
}

static bool sc_builder_adjacent(const mobj_t *builder,const mobj_t *site) {
    irect_t worker=P_MobjCells(builder),building=P_MobjCells(site);
    int dx=SDL_max(0,SDL_max(building.x-(worker.x+worker.w),worker.x-(building.x+building.w)));
    int dy=SDL_max(0,SDL_max(building.y-(worker.y+worker.h),worker.y-(building.y+building.h)));
    return dx<=1&&dy<=1;
}

static void sc_advance_terran_foundation_order(mobj_t *site);

bool G_ModelConstructionNeedsWorker(const mobj_t *unit,const StaticProductDefinition *p) {
    return sc_worker_build_product(unit,p);
}

bool sc_foundation(const mobj_t *unit) {
    return unit&&unit->production&&unit->production->placed&&
        unit->production->product_class==RTS_PRODUCT_BUILDING&&
        unit->production->actor_id==unit->type_id;
}

bool G_ModelIsConstructionSite(const mobj_t *unit,const StaticProductDefinition *p) {
    return unit&&p&&unit->production&&unit->production->placed&&
        unit->production->product_class==RTS_PRODUCT_BUILDING&&
        unit->production->actor_id==unit->type_id&&p->product_type==unit->type_id;
}

bool G_ModelCanProgressConstruction(mobj_t *site,const StaticProductDefinition *p) {
    if(!G_ModelIsConstructionSite(site,p))return false;
    uint16_t addon_parent=sc_addon_parent(site->type_id);
    /* OpenBW's incomplete-building order advances independently of its SCV.
     * Keep that visual order moving on the native 24 Hz cadence even while
     * the worker is absent, travelling, or its parent add-on is disabled. */
    if(addon_parent||p->makers[0]==MT_SCV)
        sc_advance_terran_foundation_order(site);
    if(addon_parent) {
        /* secondary_order_BuildAddon runs on the building: it steps the add-on
         * while grounded and not disabled, and cancels it once lifted. An
         * add-on its building let go of (infestation clears the secondary
         * order) stays as it is until its owner cancels it. */
        mobj_t *parent=P_MobjById(site->sc.parent);
        if(!parent||parent->remove||parent->hp<=0||parent->sc.addon!=site->id)return false;
        if(parent->traits&MF_FLY) { sc_cancel_production(site,0); return false; }
        return !sc_disabled(parent);
    }
    if(p->makers[0]!=MT_SCV)return true;
    mobj_t *builder=site->target;
    if(!builder||builder->remove||builder->hp<=0||builder->type_id!=MT_SCV||
       builder->owner!=site->owner||builder->sc.queue.active!=TC_CONSTRUCT||
       builder->sc.queue.target!=site->id||builder->target!=site) {
        if(builder&&builder->target==site)builder->target=NULL;
        site->target=NULL;
        return false;
    }
    if(P_HasMoveOrder(builder))return false;
    /* Placement and resume paths already route the SCV to an approach bay.
     * Recomputing it after the foundation exists can reject that same bay
     * against the new building footprint (notably at refineries). */
    return sc_builder_adjacent(builder,site);
}

bool sc_resume_construction(mobj_t *worker,const StaticProductDefinition *p,ivec2_t cell) {
    if(!worker||!p||worker->type_id!=MT_SCV||p->makers[0]!=MT_SCV||
       p->product_class!=RTS_PRODUCT_BUILDING)return false;
    mobj_t *site=NULL;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap&&!site;th=th->next) {
        if(th->function!=P_MobjThinker)continue;
        mobj_t *candidate=(mobj_t *)th;
        if(candidate->remove||candidate->owner!=worker->owner||
           !G_ModelIsConstructionSite(candidate,p)||candidate->target)continue;
        if(ivec2_equal(candidate->production->cell,cell))site=candidate;
    }
    if(!site)return false;
    fixed2_t bay;
    const mobjtype_t *type=P_ActorType(site->type_id);
    if(!type||worker->production||!P_ApproachFootprint(worker,cell,type->footprint,&bay)||
       !P_MoveUnitTo(&level,worker,bay))return true;
    site->target=worker;
    worker->target=site;
    worker->sc.queue=(sc_order_queue_t){.active=TC_CONSTRUCT,.owner=worker->owner,
        .target=site->id};
    worker->attack.target=NULL;
    worker->harvest.phase=HARVEST_PHASE_NONE;
    worker->harvest.target=-1;
    return true;
}

bool G_ModelPlaceConstruction(RtsGameModel *m,mobj_t *builder,
                              const StaticProductDefinition *p,ivec2_t cell,bool *handled) {
    (void)m;
    *handled=sc_worker_build_product(builder,p);
    if(!*handled)return false;
    const mobjtype_t *type=P_ActorType((uint16_t)p->product_type);
    fixed2_t bay;
    if(!type||builder->production||!P_ApproachFootprint(builder,cell,type->footprint,&bay))return false;
    production_t *queue=P_EnsureMobjProduction(builder);
    if(!queue)return false;
    if(!P_MoveUnitTo(&level,builder,bay)) { P_FreeMobjProduction(builder); return false; }
    int time=G_ModelProductTrainingTimeMs(p);
    *queue=(production_t){.actor_id=(uint16_t)p->product_type,
        .product_class=(uint8_t)p->product_class,.product_type=p->product_type,
        .queue_count=1,.time_ms=time,.time_left_ms=time,.placed=true,.cell=cell};
    builder->attack.target=NULL;
    builder->harvest.phase=HARVEST_PHASE_NONE;
    builder->harvest.target=-1;
    return true;
}

/* production->time_left_ms mirrors the frame countdown for the status bar
 * and the saved-duration checks; sc.construction holds the authoritative
 * frames and hand-over stage (the shared ticker subtracts whole tics from the
 * mirror first). */
static int64_t raw_hp(const mobj_t *unit) { return (int64_t)unit->hp*256-unit->sc.wound; }
static void sc_advance_terran_foundation_order(mobj_t *site) {
    int frames=leveltime*24/RTS_TICRATE-(leveltime-1)*24/RTS_TICRATE;
    if(frames<=0)return;
    sc_construction_t *construction=&site->sc.construction;
    int order=construction->stage;
    if(order<0||order>6)order=0;
    const int *art=sc_construction_site_states[site->type_id-1];
    int64_t hp=raw_hp(site);
    for(int frame=0;frame<frames;frame++) {
        if(order>=6)break;
        int phase=1+order/2;
        if(order&1) {
            if(art[phase])P_SetMobjState(site,art[phase]);
            ++order;
        } else if(hp*5>(int64_t)site->max_hp*256*phase)++order;
    }
    construction->stage=order;
}
static void set_raw_hp(mobj_t *unit,int64_t raw) {
    int64_t maximum=(int64_t)unit->max_hp*256;
    if(raw>maximum)raw=maximum;
    unit->hp=(int)((raw+255)/256);
    unit->sc.wound=(uint8_t)((int64_t)unit->hp*256-raw);
}
/* OpenBW initialize_unit_type: the HP gained per frame is the missing
 * nine tenths divided over the build time, rounded up in 1/256 HP and never
 * zero; shields use a truncating division with a one point floor. */
static int64_t construction_hp_rate(const mobj_t *unit,int build_time) {
    int64_t maximum=(int64_t)unit->max_hp*256;
    if(build_time<=0)return 1;
    int64_t rate=(maximum-maximum/10+build_time-1)/build_time;
    return rate?rate:1;
}
int sc_zerg_construction_first_transition(int build_time) {
    return build_time*3/4-2;
}
static int construction_shield_rate(const sc_unit_t *type) {
    if(type->build_time<=0)return 256;
    int maximum=type->shields*256;
    int rate=(maximum-maximum/10)/type->build_time;
    return rate?rate:256;
}

static mobj_t *sc_building_on_source(const mobj_t *site,uint16_t source_type) {
    if(!site)return NULL;
    irect_t bounds=P_MobjCells(site);
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        if(th->function!=P_MobjThinker)continue;
        mobj_t *source=(mobj_t *)th;
        if(source==site||source->remove||source->type_id!=source_type)continue;
        irect_t source_bounds=P_MobjCells(source);
        if(source_bounds.x==bounds.x&&source_bounds.y==bounds.y&&
           source_bounds.w==bounds.w&&source_bounds.h==bounds.h)return source;
    }
    return NULL;
}

static void sc_capture_extractor_vent(mobj_t *site) {
    if(!site||site->type_id!=MT_EXTRACTOR)return;
    mobj_t *source=sc_building_on_source(site,MT_VESPENE_GEYSER);
    if(!source)return;
    site->sc.parent=source->id;
    P_MobjSetHidden(source,true);
}

void sc_restore_extractor_vent(mobj_t *site) {
    if(!site||site->type_id!=MT_EXTRACTOR||!site->sc.parent)return;
    mobj_t *source=P_MobjById(site->sc.parent);
    if(source&&source->type_id==MT_VESPENE_GEYSER&&!source->remove)
        P_MobjSetHidden(source,false);
    site->sc.parent=0;
}

void sc_extractor_source_killed(mobj_t *source) {
    if(!source||source->type_id!=MT_VESPENE_GEYSER)return;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        if(th->function!=P_MobjThinker)continue;
        mobj_t *site=(mobj_t *)th;
        if(site->remove||site->type_id!=MT_EXTRACTOR||!site->production||
           !site->production->placed||site->sc.parent!=source->id)continue;
        site->sc.parent=0;
    }
}

bool G_ModelStartConstruction(RtsGameModel *m,mobj_t *builder,
                              const StaticProductDefinition *p,bool *handled) {
    *handled=sc_worker_build_product(builder,p);
    if(!*handled)return false;
    if(!builder->production||!builder->production->placed||
       builder->production->actor_id!=(uint16_t)p->product_type)return false;
    production_t saved=*builder->production;
    sc_order_queue_t builder_queue=builder->sc.queue;
    ivec2_t cell=saved.cell;
    uint16_t type_id=(uint16_t)p->product_type;
    int previous_worker_hp=(int)(raw_hp(builder)/256);
    if(previous_worker_hp<1)previous_worker_hp=1;
    bool zerg=builder->type_id==MT_DRONE;
    production_t *construction=zerg?builder->production:malloc(sizeof(*construction));
    if(!construction)return false;
    fixed2_t at=P_BuildingPosition(type_id,cell);
    ivec2_t pixel={fixed_floor_int(at.x*32),fixed_floor_int(at.y*32)};
    bool can_pay=builder->owner>=0&&builder->owner<8&&
        level.player_resources[builder->owner][0]>=p->cost;
    for(int r=1;r<RTS_MAX_RESOURCES&&can_pay;r++)
        can_pay=p->extra_costs[r-1]>=0&&level.player_resources[builder->owner][r]>=p->extra_costs[r-1];
    if(!can_pay||!G_ModelProductAvailable(m,builder->owner,p)||
       !P_CanPlaceBuilding(type_id,cell,builder)) {
        sc_order_queue_t queued=builder->sc.queue;
        if(!zerg)free(construction);
        P_FreeMobjProduction(builder);
        P_ClearMove(builder);
        builder->movement.order_arrived=true;
        if(queued.count>0&&queued.count<=SC_QUEUED_ORDERS) {
            queued.active=0;
            queued.target=0;
            queued.target_owner=0;
            queued.forced=false;
            queued.harvest_phase=HARVEST_PHASE_NONE;
            builder->sc.queue=queued;
        } else builder->sc.queue=(sc_order_queue_t){0};
        builder->target=NULL;
        return false;
    }
    mobj_t *site=builder;
    if(zerg) {
        if(!P_MorphMobj(builder,type_id))return false;
        builder->core.position=fixed3_with_xy(builder->core.position,at);
        builder->sc.queue=(sc_order_queue_t){0};
        builder->target=NULL;
    } else {
        site=sc_spawn_actor(type_id-1,pixel,builder->owner);
        if(!site) { free(construction); return false; }
        site->team=builder->team;
        site->allegiance=builder->allegiance;
        site->target=builder->type_id==MT_SCV?builder:NULL;
        builder->target=site->target?site:NULL;
        builder->sc.queue=builder_queue;
        if(site->target) {
            builder->sc.queue.active=TC_CONSTRUCT;
            builder->sc.queue.owner=builder->owner;
            builder->sc.queue.target=site->id;
            builder->sc.queue.target_owner=0;
            builder->sc.queue.forced=false;
            builder->sc.queue.harvest_phase=HARVEST_PHASE_NONE;
        } else {
            /* Protoss releases the Probe as soon as the foundation appears. */
            builder->sc.queue.active=0;
            builder->sc.queue.target=0;
            builder->sc.queue.target_owner=0;
            builder->sc.queue.forced=false;
            builder->sc.queue.harvest_phase=HARVEST_PHASE_NONE;
        }
        P_ClearMove(builder);
        builder->movement.order_arrived=true;
    }
    sc_start(site);
    site->sc.wound=0;
    site->hp=1;
    set_raw_hp(site,(int64_t)site->max_hp*256/10);
    site->sc.shields=sc_unit(site)->shields*256/10;
    saved.time_left_ms=saved.time_ms;
    site->sc.construction=(sc_construction_t){.worker_hp=zerg?previous_worker_hp:0,
        .frames=construction_frames(sc_unit(site)->build_time)};
    sc_capture_extractor_vent(site);
    int foundation=sc_construction_site_states[site->type_id-1][0];
    if(foundation)P_SetMobjState(site,foundation);
    *construction=saved;
    if(site!=builder) {
        site->production=construction;
        P_FreeMobjProduction(builder);
    }
    level.player_resources[builder->owner][0]-=p->cost;
    for(int r=1;r<RTS_MAX_RESOURCES;r++)level.player_resources[builder->owner][r]-=p->extra_costs[r-1];
    P_SyncBuildingBlocking();
    return true;
}

/* OpenBW order_PlaceAddon: a grounded building creates the add-on at once
 * as an incomplete building (create_unit, so a tenth of its HP), pays for
 * it and keeps it as current_build_unit under secondary order BuildAddon;
 * connect_addon happens only at completion. Here the queued order (paid
 * when queued) becomes that site on the next production tick, linked
 * through sc.parent and sc.addon from the start; sc_addon_ready tells the
 * two stages apart. If the place is taken by then nothing is built and the
 * cost comes back, as OpenBW never takes it. */
static void start_addon(mobj_t *u) {
    production_t saved=*u->production;
    uint16_t type=(uint16_t)saved.product_type;
    const StaticProductDefinition *p=G_ModelProductByClassType(NULL,saved.product_class,saved.product_type);
    ivec2_t cell;
    mobj_t *site=NULL;
    P_FreeMobjProduction(u);
    if(p&&!(u->traits&MF_FLY)&&!sc_addon_of(u)&&sc_addon_site(u,type,&cell)) {
        fixed2_t at=P_BuildingPosition(type,cell);
        site=sc_spawn_actor(type-1u,(ivec2_t){fixed_floor_int(at.x*32),fixed_floor_int(at.y*32)},u->owner);
    }
    production_t *construction=site?P_EnsureMobjProduction(site):NULL;
    if(!construction) {
        if(site)P_RemoveMobj(site);
        if(p&&u->owner>=0&&u->owner<8) {
            P_AddResource(&level,u->owner,0,p->cost);
            for(int r=1;r<RTS_MAX_RESOURCES;r++)P_AddResource(&level,u->owner,r,p->extra_costs[r-1]);
        }
        return;
    }
    site->team=u->team;
    site->allegiance=u->allegiance;
    site->sc.sprite_owner=u->owner;
    sc_start(site);
    site->sc.wound=0;
    site->hp=1;
    set_raw_hp(site,(int64_t)site->max_hp*256/10);
    int time=G_ModelProductTrainingTimeMs(p);
    *construction=(production_t){.actor_id=type,.product_class=RTS_PRODUCT_BUILDING,.product_type=type,
        .queue_count=1,.time_ms=time,.time_left_ms=time,.placed=true,.cell=cell};
    site->sc.construction=(sc_construction_t){.frames=construction_frames(sc_unit(site)->build_time)};
    int foundation=sc_construction_site_states[site->type_id-1][0];
    if(foundation)P_SetMobjState(site,foundation);
    site->sc.parent=u->id;
    u->sc.addon=site->id;
    P_SyncBuildingBlocking();
}
void sc_addon_ticker(void) {
    if(!thinkercap.next)return;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *mo=(mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->remove||mo->hp<=0||!mo->production||
           mo->production->placed||mo->production->queue_count<=0||mo->production->release_active||
           mo->production->product_class!=RTS_PRODUCT_BUILDING||
           sc_addon_parent((uint16_t)mo->production->product_type)!=mo->type_id)continue;
        start_addon(mo);
    }
}

/* One OpenBW update per 24 Hz frame: Terran resume_building_unit, Protoss
 * order_IncompleteWarping and Zerg order_IncompleteMorphing. All three add the
 * per-frame HP (and Protoss shield) step to the current value, so damage taken
 * is never healed and the building finishes with whatever it holds.
 *
 * Once the timer has run out, stage counts the frames since T, the first frame
 * that sees it at zero. A Protoss foundation steps on T, waits without steps
 * for the IScript signals of states 1 to 3 and completes on frame T + d with
 * one more step (that state falls through to the step); a Zerg one steps on T
 * and T + 1 and completes without a step on T + d (state 6 returns). d is
 * sc_hand_over, counted from the scripts (p_handover.c). With no iscript.bin
 * loaded d is unknown and the signals are taken as instant: Protoss completes
 * on T + 1 and Zerg on T + 2, both without a step. */
void G_ModelUpdateConstruction(RtsGameModel *m,mobj_t *site,const StaticProductDefinition *p) {
    (void)m;
    production_t *queue=site?site->production:NULL;
    const sc_unit_t *type=sc_unit(site);
    if(!queue||!type||queue->time_ms<=0||!p)return;
    int frames=leveltime*24/RTS_TICRATE-(leveltime-1)*24/RTS_TICRATE;
    sc_construction_t *state=&site->sc.construction;
    int total_frames=construction_frames(type->build_time);
    int remaining=state->frames,stage=state->stage;
    if(remaining<0||remaining>total_frames)remaining=total_frames;
    if(stage<0||stage>SC_HAND_OVER_MAX)stage=SC_HAND_OVER_MAX;
    /* An add-on steps like an SCV's building (resume_building_unit). */
    uint16_t maker=sc_addon_parent(site->type_id)?MT_SCV:p->makers[0];
    if(maker==MT_SCV) {
        mobj_t *worker=site->target;
        if(worker&&sc_construction_worker_state>0&&
           (worker->core.state_id<=0||worker->core.state_id>=SC_STATES||
            states[worker->core.state_id].group!=SC_GROUP_CONSTRUCT)) {
            fixed2_t facing=fixed2_sub(fixed3_xy(site->core.position),fixed3_xy(worker->core.position));
            worker->core.angle=P_PointToAngle(facing.x,facing.y);
            P_SetMobjState(worker,sc_construction_worker_state);
        }
    }
    int64_t hp_rate=construction_hp_rate(site,type->build_time);
    int shield_rate=construction_shield_rate(type);
    bool shielded=maker==MT_PROBE&&type->shields>0;
    int hand_over=sc_hand_over(site->type_id);
    bool modelled=hand_over>0;
    if(!modelled)hand_over=maker==MT_PROBE?1:2;
    for(int f=0;f<frames;f++) {
        /* 0x437148 and 0x437210 test strictly below each threshold before
         * decrementing. The next order update actually starts the loop.
         * The timer already records this progress through save/load. */
        if(maker==MT_DRONE) {
            int phase = 0;
            if(!remaining && stage==1) phase=3;
            else if(remaining>0 && remaining==sc_zerg_construction_first_transition(type->build_time)) phase=1;
            else if(remaining>0 && remaining+2==type->build_time/2) phase=2;
            if(phase) {
                int state_id=sc_construction_site_states[site->type_id-1][phase];
                if(state_id)P_SetMobjState(site,state_id);
            }
        }
        bool done=false,step=true;
        if(maker==MT_SCV) {
            if(!remaining)done=true;
        } else if(!remaining) {
            if(stage>=hand_over) done=true,step=modelled&&maker==MT_PROBE;
            else {
                step=maker==MT_PROBE?stage==0:stage<=1;
                ++stage;
            }
        }
        if(step) {
            set_raw_hp(site,raw_hp(site)+hp_rate);
            if(shielded) {
                site->sc.shields+=shield_rate;
                if(site->sc.shields>type->shields*256)site->sc.shields=type->shields*256;
            }
            if(remaining>0)--remaining;
        }
        if(done) { state->frames=0;state->stage=stage;queue->time_left_ms=0;return; }
    }
    state->frames=remaining;
    state->stage=stage;
    queue->time_left_ms=remaining>0?frames_to_ms(remaining):1;
}

bool G_ModelCompleteConstruction(RtsGameModel *m,mobj_t *site,
                                 const StaticProductDefinition *p,bool *handled) {
    (void)m;(void)p;
    *handled=site&&site->production&&site->production->placed&&
        site->production->product_class==RTS_PRODUCT_BUILDING&&
        site->production->actor_id==site->type_id;
    if(!*handled)return false;
    mobj_t *builder=site->target;
    if(builder&&builder->sc.queue.target==site->id) {
        sc_order_queue_t *queue=&builder->sc.queue;
        if(queue->count>0&&queue->count<=SC_QUEUED_ORDERS) {
            queue->active=0;
            queue->target=0;
            queue->target_owner=0;
            queue->forced=false;
            queue->harvest_phase=HARVEST_PHASE_NONE;
        } else *queue=(sc_order_queue_t){0};
        builder->target=NULL;
    }
    const mobjtype_t *type=P_ActorType(site->type_id);
    if(type&&type->build_on_type) {
        mobj_t *source=sc_building_on_source(site,type->build_on_type);
        if(source) {
            for(int i=0;i<level.resource_vent_count;i++) {
                resourcevent_t *vent=&level.resource_vents[i];
                if(vent->source_id!=source->id)continue;
                vent->source_id=site->id;
                vent->active=vent->amount>0||vent->depleted;
            }
            P_RemoveMobj(source);
        }
    }
    if(site->type_id==MT_EXTRACTOR)site->sc.parent=0;
    site->target=NULL;
    const int *art=sc_construction_site_states[site->type_id-1];
    if(art[0]||art[3])P_SetMobjState(site,mobjinfo[site->type_id].spawnstate);
    G_UnitProduced(site,builder);
    S_Bark(&site,1,SE_READY,false);
    site->sc.construction=(sc_construction_t){0};
    P_SyncBuildingBlocking();
    /* OpenBW's ConstructingBuilding completion path hands an SCV that built
     * a refinery directly into gas harvesting. Keep queued player orders
     * behind that active gas order. */
    if(site->type_id==MT_REFINERY&&builder&&!builder->remove&&builder->hp>0&&
       builder->type_id==MT_SCV) {
        for(int i=0;i<level.resource_vent_count;i++) {
            resourcevent_t *vent=&level.resource_vents[i];
            if(vent->source_id!=site->id||vent->resource_type!=1)continue;
            P_HarvestUnitsAt(&level,&builder,1,vent->attachment,true);
            break;
        }
    }
    return true;
}
/* A larva can stand just outside the Hatchery's pixel box but inside its
 * solid map cells. Check both birth positions with the emerging unit's
 * movement class and radius before consuming an egg or issuing a rally. */
static bool hatch_positions(uint16_t type, fixed2_t at[2], fixed_t *radius) {
    mobj_t form = {0};
    P_ApplyActorTypeDefaults(&form, P_ActorType(type));
    P_InitMobj(gameinfo, &form);
    *radius = form.radius;
    for (int i = 0; i < per_egg(type); ++i) {
        if (i) at[i] = fixed2_add(at[0], (fixed2_t){SC_PIXELS(12), SC_PIXELS(4)});
        if ((form.traits & MF_FLY) || P_CheckPosition(&level, &form, at[i])) continue;
        if (!sc_place_near(&form, at[i])) return false;
        at[i] = fixed3_xy(form.core.position);
    }
    return true;
}

/* Finished research raises the owner's level, a Zerg morph turns the egg
 * or building into the product and a hangar keeps what it made; all leave
 * the queue here. An unpowered Protoss building holds what it finished until
 * it can let it out. Add-ons never get here: sc_addon_ticker turns the order
 * into a construction site first. */
bool G_ModelStartProductionRelease(RtsGameModel *m,mobj_t *u,const StaticProductDefinition *p,uint16_t id) {
    (void)m;(void)id;
    int upgrade,tier,tech=tech_product(p);
    if(!u||!p)return false;
    if(!sc_powered(u)) {
        if(u->production)u->production->time_left_ms=0;
        return true;
    }
    if(sc_hangar_type(u->type_id)==p->product_type) u->sc.hangar++;
    else if(tech>=0) {
        if(u->owner<8)level.upgrades[SC_UPGRADES+tech][u->owner].weapon=1;
        S_Bark(&u,1,SE_RESEARCH_COMPLETE,false);
    } else if(zerg_morph(p)) {
        fixed2_t at[2]={fixed3_xy(u->core.position)};
        fixed_t radius=u->radius;
        if(p->product_class==RTS_PRODUCT_UNIT&&!hatch_positions((uint16_t)p->product_type,at,&radius)) {
            u->production->blocked=true;
            u->production->time_left_ms=0;
            return true;
        }
        const mobj_t *hatchery=P_MobjById(u->sc.parent);
        if(!P_MorphMobj(u,(uint16_t)p->product_type))return false;
        if(p->product_class==RTS_PRODUCT_UNIT) {
            u->radius=radius;
            u->core.position=fixed3_with_xy(u->core.position,at[0]);
            G_UnitProduced(u,hatchery);
        }
        if(per_egg(p->product_type)>1) {
            mobj_t *twin=sc_spawn_actor((unsigned)p->product_type-1,
                (ivec2_t){at[1].x>>(FIXED_FRAC_BITS-5),at[1].y>>(FIXED_FRAC_BITS-5)},u->owner);
            if(twin) { twin->team=u->team; twin->allegiance=u->allegiance; twin->hp=twin->max_hp*u->hp/u->max_hp; G_UnitProduced(twin,hatchery); }
        }
        S_Bark(&u,1,SE_READY,false);
    } else {
        if(!upgrade_product(p,&upgrade,&tier))return false;
        if(u->owner<8&&level.upgrades[upgrade][u->owner].weapon==tier)
            level.upgrades[upgrade][u->owner].weapon=(uint8_t)(tier+1);
        S_Bark(&u,1,SE_RESEARCH_COMPLETE,false);
    }
    if(u->production) {
        if(--u->production->queue_count>0)u->production->time_left_ms=u->production->time_ms;
        else P_FreeMobjProduction(u);
    }
    return true;
}
bool G_ModelSpecialReleaseSpawnPoint(const RtsGameModel *m,const mobj_t *u,const StaticProductDefinition *p,const mobj_t *n,fixed2_t *out) { (void)m;(void)u;(void)p;(void)n;(void)out; return false; }
void G_ModelBuildUIScript(const RtsGameModel *m,const RtsRenderSnapshot *s,char *out,size_t n) { (void)m;(void)s;if(n)*out=0; }
bool sc_cancel_production(mobj_t *producer,int slot) {
    /* OpenBW action_cancel_addon: the building's Cancel Addon cancels the
     * add-on it is putting up. */
    mobj_t *pending_addon=producer&&!producer->production&&slot<=0?sc_addon_building(producer):NULL;
    if(pending_addon)return sc_cancel_production(pending_addon,0);
    production_t *queue=producer?producer->production:NULL;
    if(queue&&queue->placed&&queue->product_class==RTS_PRODUCT_BUILDING&&
       queue->actor_id==producer->type_id&&producer->owner>=0&&producer->owner<8&&
       slot<=0) {
        production_t saved=*queue;
        const StaticProductDefinition *product=G_ModelProductByClassType(NULL,
            saved.product_class,saved.product_type);
        if(!product)return false;
        mobj_t *builder=producer->target;
        if(builder&&builder->sc.queue.target==producer->id) {
            builder->sc.queue=(sc_order_queue_t){0};
            builder->target=NULL;
        }
        int refund=product->cost*3/4;
        P_AddResource(&level,producer->owner,0,refund);
        for(int r=1;r<RTS_MAX_RESOURCES;r++)
            P_AddResource(&level,producer->owner,r,product->extra_costs[r-1]*3/4);
        if(product->makers[0]==MT_DRONE) {
            /* cancel_building_unit builds a fresh Drone for an Extractor, whose
             * HP is the geyser's, capped at a Drone's maximum. */
            int restore_hp=product->product_type==MT_EXTRACTOR?0:producer->sc.construction.worker_hp;
            if(product->product_type==MT_EXTRACTOR)sc_restore_extractor_vent(producer);
            if(!P_MorphMobj(producer,MT_DRONE))return false;
            producer->hp=restore_hp>0&&restore_hp<producer->max_hp?restore_hp:producer->max_hp;
            producer->sc.wound=0;
            producer->sc.construction=(sc_construction_t){0};
        } else {
            mobj_t *parent=sc_addon_parent(producer->type_id)?P_MobjById(producer->sc.parent):NULL;
            if(parent&&parent->sc.addon==producer->id)parent->sc.addon=0;
            producer->sc.parent=0;
            P_RemoveMobj(producer);
        }
        P_FreeMobjProduction(producer);
        P_SyncBuildingBlocking();
        return true;
    }
    if(queue&&queue->placed&&slot<=0&&queue->actor_id!=producer->type_id) {
        P_FreeMobjProduction(producer);
        P_ClearMove(producer);
        producer->sc.queue=(sc_order_queue_t){0};
        producer->target=NULL;
        return true;
    }
    if(queue&&!queue->placed&&slot==-1) {
        while(producer->production)
            if(!sc_cancel_production(producer,0))return false;
        return true;
    }
    if(!queue||queue->placed||slot<0||slot>=queue->queue_count||
       producer->owner<0||producer->owner>=8)return false;
    productionitem_t item=P_ProductionItem(queue,slot);
    const StaticProductDefinition *p=G_ModelProductByClassType(NULL,item.product_class,item.product_type);
    if(!p)return false;
    /* Our egg/cocoon is an in-place morph, so dismissing its order must
     * restore the maker as well as refunding it. Buildings keep their type
     * until completion and need no restoration. A cancelled Cocoon (or Lurker
     * Egg) becomes its Mutalisk again, but cancel_building_unit has no morph
     * for an Egg: it refunds the product and kills the egg, so the larva is
     * lost. */
    bool egg=slot==0&&zerg_morph(p)&&sc_egg_for((uint16_t)p->makers[0])==producer->type_id;
    bool lost_larva=egg&&p->makers[0]==MT_LARVA;
    if(egg&&!lost_larva&&!P_MorphMobj(producer,(uint16_t)p->makers[0]))return false;
    P_AddResource(&level,producer->owner,0,p->cost);
    for(int r=1;r<RTS_MAX_RESOURCES;r++)P_AddResource(&level,producer->owner,r,p->extra_costs[r-1]);
    G_RemoveProductionAt(producer,slot);
    if(lost_larva)P_DamageMobj(producer,NULL,producer->hp);
    return true;
}
/* An order on a hatchery goes to the first of its larvae that is free. */
bool G_PlayerBuildProduct(mobj_t *u,const StaticProductDefinition *p) {
    if(u&&p&&p->makers[0]==MT_LARVA&&u->type_id!=MT_LARVA) {
        mobj_t *larva=NULL;
        for(thinker_t *th=thinkercap.next;th!=&thinkercap&&!larva;th=th->next) {
            mobj_t *mo=(mobj_t *)th;
            if(th->function==P_MobjThinker&&!mo->remove&&mo->hp>0&&mo->type_id==MT_LARVA&&
               mo->sc.parent==u->id&&!mo->production)larva=mo;
        }
        u=larva;
    }
    return G_QueueProduct(u,p);
}
/* Larvae alone take larva orders, and a morph or an add-on is one order at
 * a time. A building needs its own add-on for what that add-on unlocks, a
 * free place for a new one, and a hangar room for what it keeps. */
bool G_ModelProducerHasTech(const mobj_t *u,const StaticProductDefinition *p) {
    if(!u||!p||(p->makers[0]==MT_LARVA&&u->type_id!=MT_LARVA)||!sc_powered(u))return false;
    /* An unfinished placed building cannot train, research or upgrade. */
    if(sc_foundation(u))return false;
    if((sc_unit(u)->flags&SC_UNIT_BUILDING)&&(u->traits&MF_FLY))return false;
    if(sc_addon_parent(u->type_id)&&u->owner==11)return false;
    /* unit_is_constructing: a building putting up an add-on trains,
     * researches and upgrades nothing. */
    if(sc_addon_building(u)||(u->production&&u->production->queue_count&&!u->production->placed&&
       sc_addon_parent((uint16_t)u->production->product_type)==u->type_id))return false;
    int queued=u->production?u->production->queue_count:0;
    bool addon=sc_addon_parent((uint16_t)p->product_type)==u->type_id;
    ivec2_t cell;
    if((zerg_morph(p)||addon)&&queued)return false;
    if(addon&&(sc_addon_of(u)||!sc_addon_site(u,(uint16_t)p->product_type,&cell)))return false;
    if(sc_hangar_type(u->type_id)==p->product_type&&sc_hangar_count(u)+queued>=sc_hangar_capacity(u))return false;
    for(int i=0;i<p->prerequisite_count;i++) {
        const mobj_t *own=sc_addon_ready(u);
        if(sc_addon_parent((uint16_t)p->prerequisites[i])==u->type_id&&(!own||own->type_id!=p->prerequisites[i]))
            return false;
    }
    return G_ModelProductAvailable(NULL,u->owner,p)&&sc_supply_ok(u->owner,p,u);
}
int G_ModelRadarLevel(int owner) { (void)owner; return 2; }

/* Supply is stored in halves. 400 halves is the retail 200 cap. A queued unit
 * reserves its cost so a full queue cannot slip past the cap; a silo's nuke
 * takes its supply, a hallucination none. */
void sc_supply_counts(int owner,int *used,int *provided) {
    int have=0,need=0;
    if(thinkercap.next) for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||mo->remove||mo->hp<=0||
           (mo->sc.flags&SC_HALLUCINATION)) continue;
        if(mo->production&&mo->production->placed&&
           mo->production->product_class==RTS_PRODUCT_BUILDING&&
           mo->production->actor_id==mo->type_id)continue;
        if(mo->type_id&&mo->type_id<=SC_TYPES) {
            have+=sc_units[mo->type_id-1].supply_provided;
            need+=sc_units[mo->type_id-1].supply_required;
        }
        if(mo->type_id==MT_NUCLEAR_SILO) need+=sc_units[MT_NUCLEAR_MISSILE-1].supply_required*mo->sc.hangar;
        if(mo->production)for(int slot=0;slot<mo->production->queue_count;slot++) {
            productionitem_t item=P_ProductionItem(mo->production,slot);
            if(item.product_class==RTS_PRODUCT_UNIT&&item.product_type>0&&item.product_type<=SC_TYPES)
                need+=sc_units[item.product_type-1].supply_required*per_egg(item.product_type);
        }
    }
    if(have>400) have=400;
    if(used) *used=need;
    if(provided) *provided=have;
}
/* A morph needs only what the product takes beyond its maker. */
int sc_supply_cost(const StaticProductDefinition *product,const mobj_t *maker) {
    if(!product||product->product_class!=RTS_PRODUCT_UNIT) return 0;
    int type=product->product_type-1;
    if(type<0||type>=SC_TYPES) return 0;
    int cost=sc_units[type].supply_required*per_egg(product->product_type);
    if(maker&&zerg_morph(product)&&maker->type_id>0&&maker->type_id<=SC_TYPES)
        cost-=sc_units[maker->type_id-1].supply_required;
    return cost>0?cost:0;
}
bool sc_supply_ok(int owner,const StaticProductDefinition *product,const mobj_t *maker) {
    int cost=sc_supply_cost(product,maker);
    if(!cost)return true;
    int used,have; sc_supply_counts(owner,&used,&have);
    return used+cost<=have;
}

static int sc_ai_level(const level_t *map,int owner) {
    if(owner<0||owner>=8 || (map && map->mission && ((const sc_mission_t *)map->mission)->player_result[owner])) return AI_LEVEL_NONE;
    if(netgame?D_PlayerIsHuman(owner):owner==consoleplayer) return AI_LEVEL_NONE;
    int kind=sc_owner_kind(owner);
    if(kind==1||kind==5||sc_player_ai(owner)) return AI_LEVEL_NORMAL;
    return AI_LEVEL_NONE;
}
/* Brood War adds half a caster's energy to its strength, counts a Bunker as
 * what it holds, and a Carrier or Reaver as full as its hangar. */
static void sc_ai_describe_unit(const mobj_t *unit,AiUnitInfo *info) {
    const sc_unit_t *u=sc_unit(unit);
    if(!u) return;
    if(u->flags&SC_UNIT_SPELLCASTER) {
        int bonus=sc_energy(unit)/2;
        info->ground_strength+=bonus; info->air_strength+=bonus;
    }
    if(u->space_provided&&(u->flags&SC_UNIT_BUILDING)) {
        info->ground_strength=info->air_strength=0;
        for(int i=0;i<SC_CARGO;i++) {
            const mobj_t *in=P_MobjById(unit->sc.cargo[i]);
            if(!in||!(in->sc.flags&SC_LOADED)||in->sc.parent!=unit->id) continue;
            AiUnitInfo held; P_AiUnitInfo(NULL,in->type_id,&held);
            info->ground_strength+=held.ground_strength; info->air_strength+=held.air_strength;
        }
    }
    /* The Carrier's weapon counts its first four interceptors; a Reaver
     * fights while it has a scarab. */
    uint16_t hangar=sc_hangar_type(unit->type_id);
    if(hangar==MT_INTERCEPTOR||hangar==MT_SCARAB) {
        int full=sc_hangar_count(unit),of=hangar==MT_INTERCEPTOR?4:1;
        if(full>of&&hangar==MT_SCARAB) full=of;
        info->ground_strength=info->ground_strength*full/of; info->air_strength=info->air_strength*full/of;
    }
}
/* Whole supply, counting what queues and walking workers will add. */
static bool sc_ai_supply(int owner,int *used,int *cap) {
    int need,have; sc_supply_counts(owner,&need,&have);
    if(thinkercap.next) for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||mo->remove||mo->hp<=0||!mo->production) continue;
        int type=mo->production->actor_id;
        const StaticProductDefinition *p=G_ModelProductByUIId(NULL,mo->production->product_type);
        if(p&&zerg_morph(p)&&p->product_class!=RTS_PRODUCT_UNIT) continue;
        if(type>0&&type<=SC_TYPES) have+=sc_units[type-1].supply_provided*mo->production->queue_count;
    }
    *used=need/2; *cap=(have<400?have:400)/2;
    return have<400;
}
/* A town is a town hall and the patches around it, out to a geyser some
 * maps set apart from the fields. */
#define SC_TOWN_RADIUS_CELLS 16
#define SC_TOWN_RADIUS FIXED_FROM_INT(SC_TOWN_RADIUS_CELLS)
/* Whether owner has a building of type with add-on attached. */
static bool has_attached(int owner,uint16_t type,uint16_t addon) {
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th,*own;
        if(th->function==P_MobjThinker&&!mo->remove&&mo->hp>0&&mo->owner==owner&&mo->type_id==type&&
           (own=sc_addon_ready(mo))&&own->type_id==addon) return true;
    }
    return false;
}
/* The add-on a product still waits for, once everything else it needs
 * stands: the computer player builds that add-on first. */
static uint16_t missing_addon(int owner,const StaticProductDefinition *p) {
    for(int i=0;i<p->prerequisite_count;i++)
        if(!sc_addon_parent((uint16_t)p->prerequisites[i])&&!sc_owner_has(owner,(uint16_t)p->prerequisites[i])) return MT_NONE;
    for(int i=0;i<p->prerequisite_count;i++) {
        uint16_t addon=(uint16_t)p->prerequisites[i],parent=sc_addon_parent(addon);
        if(!parent||(parent==p->makers[0]?has_attached(owner,parent,addon):sc_owner_has(owner,addon))) continue;
        return sc_owner_has(owner,parent)?addon:MT_NONE;
    }
    return MT_NONE;
}
static mobj_t *idle_maker(int owner,int maker);
static bool sc_ai_busy(const mobj_t *unit);
static bool find_site(const mobj_t *builder,uint16_t type,ivec2_t *out);
/* Workers pay on arrival. Keep those funds out of subsequent AI purchases
 * until the foundation takes payment or the worker loses the order. */
AiBuyStatus sc_ai_budget(const level_t *map,int owner,const StaticProductDefinition *product) {
    if(!product)return AI_BUY_BLOCKED;
    int64_t minerals=map->player_resources[owner][0],gas=map->player_resources[owner][1];
    for(thinker_t *th=thinkercap.next;th&&th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||mo->remove||mo->hp<=0||
           !mo->production||!mo->production->placed||sc_foundation(mo))continue;
        const StaticProductDefinition *due=G_ModelProductByUIId(NULL,mo->production->actor_id);
        if(!sc_worker_build_product(mo,due))continue;
        minerals-=due->cost;
        gas-=due->extra_costs[0];
    }
    if(product->extra_costs[0]>gas)
        return G_ModelHasActorType(NULL,owner,MT_REFINERY)||G_ModelHasActorType(NULL,owner,MT_EXTRACTOR)||
            G_ModelHasActorType(NULL,owner,MT_ASSIMILATOR)?AI_BUY_NEED_CREDITS:AI_BUY_BLOCKED;
    return minerals<product->cost?AI_BUY_NEED_CREDITS:AI_BUY_OK;
}

/* Puts missing power or an add-on in place; true while one is coming. */
static bool sc_ai_develop(level_t *map,int owner,int ui) {
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,ui);
    if(product&&product->worker_build&&(sc_units[product->product_type-1].flags&0x80000)&&
       G_ModelProductAvailable(NULL,owner,product)) {
        mobj_t *worker=idle_maker(owner,product->makers[0]);
        ivec2_t cell;
        if(worker&&!find_site(worker,(uint16_t)product->product_type,&cell)) {
            for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
                const mobj_t *mo=(const mobj_t *)th;
                if(th->function==P_MobjThinker&&mo->owner==owner&&!mo->remove&&mo->hp>0&&
                   mo->production&&mo->production->product_type==MT_PYLON)return true;
            }
            const StaticProductDefinition *pylon=G_ModelProductByUIId(NULL,MT_PYLON);
            return sc_ai_budget(map,owner,pylon)==AI_BUY_OK&&
                find_site(worker,MT_PYLON,&cell)&&G_PlaceProduct(worker,pylon,cell);
        }
    }
    uint16_t addon=product?missing_addon(owner,product):MT_NONE;
    if(!addon) return false;
    const StaticProductDefinition *build=G_ModelProductByUIId(NULL,addon);
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *mo=(mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->remove||mo->hp<=0||mo->owner!=owner||mo->type_id!=sc_addon_parent(addon))
            continue;
        const mobj_t *pending=sc_addon_building(mo);
        if((mo->production&&mo->production->product_type==addon)||(pending&&pending->type_id==addon)) return true;
        if(!sc_addon_of(mo)&&sc_ai_budget(map,owner,build)==AI_BUY_OK&&G_QueueProduct(mo,build)) return true;
    }
    return false;
}
/* A building of ours still without its add-on, busy with a queue: an add-on
 * for it is worth waiting for, as for credits, rather than more units. */
static bool addon_waits(int owner,uint16_t addon) {
    uint16_t parent=sc_addon_parent(addon);
    for(thinker_t *th=thinkercap.next;parent&&th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function==P_MobjThinker&&mo->owner==owner&&!mo->remove&&mo->hp>0&&mo->type_id==parent&&
           ((!sc_addon_of(mo)&&mo->production)||sc_addon_building(mo))) return true;
    }
    return false;
}
static int sc_ai_can_purchase(const level_t *map,int owner,int ui) {
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,ui);
    if(!product) return AI_BUY_BLOCKED;
    bool available=G_ModelProductAvailable(NULL,owner,product);
    if(!available||!(product->worker_build?G_FindProducer(owner,product):G_FindProducerBelow(owner,product,AI_QUEUE_DEPTH))) {
        if(available&&addon_waits(owner,(uint16_t)product->product_type)) return AI_BUY_NEED_CREDITS;
        return missing_addon(owner,product)?AI_BUY_NEED_TECH:AI_BUY_BLOCKED;
    }
    return sc_ai_budget(map,owner,product);
}
/* A worker for a new building, the one nearest our first town hall: not
 * one already on a job, nor one walking somewhere other than the minerals
 * (the scout, a worker sent home). */
static mobj_t *idle_maker(int owner,int maker) {
    mobj_t *best=NULL;
    fixed2_t home={0,0};
    int64_t best_d=0;
    bool found=false;
    if(!thinkercap.next) return NULL;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap&&!found;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function==P_MobjThinker&&mo->owner==owner&&!mo->remove&&mo->hp>0&&(mo->traits&MF_RESOURCE_BASE))
            home=fixed3_xy(mo->core.position),found=true;
    }
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        mobj_t *mo=(mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||mo->remove||mo->hp<=0||mo->type_id!=maker||
           sc_ai_busy(mo)||
           (mo->harvest.phase==HARVEST_PHASE_NONE&&P_HasMoveOrder(mo))) continue;
        int64_t d=fixed2_distance_squared64(fixed3_xy(mo->core.position),home);
        if(!best||d<best_d) { best=mo; best_d=d; }
    }
    return best;
}
/* Cells between two footprints along the axis where they are furthest apart. */
static int footprint_gap(ivec2_t a,isize2_t as,ivec2_t b,isize2_t bs) {
    int dx=b.x-(a.x+as.w),dy=b.y-(a.y+as.h);
    if(a.x-(b.x+bs.w)>dx) dx=a.x-(b.x+bs.w);
    if(a.y-(b.y+bs.h)>dy) dy=a.y-(b.y+bs.h);
    return dx>dy?dx:dy;
}
/* Retail keeps a town hall three cells from minerals and geysers; the
 * computer keeps every other building out of that mining lane too. */
static bool clear_of_resources(uint16_t type,ivec2_t cell) {
    isize2_t size=actor_types[type-1].footprint;
    for(int i=0;i<level.resource_vent_count;i++) {
        const resourcevent_t *vent=&level.resource_vents[i];
        if(P_VentYields(vent)&&footprint_gap(cell,size,vent->cell,vent->footprint)<3) return false;
    }
    return true;
}
/* A lane of width cells around a footprint, so builders reach their bays
 * and the army walks out of the base. */
static bool lanes_clear(irect_t foot,int width) {
    for(int y=-width;y<foot.h+width;y++) for(int x=-width;x<foot.w+width;x++) {
        if(x>=0&&y>=0&&x<foot.w&&y<foot.h) continue;
        int cx=foot.x+x,cy=foot.y+y;
        if(!L_Contains(&level,cx,cy)||level.cell_solid[L_Index(&level,cx,cy)]) return false;
    }
    return true;
}
/* One cell around a building; two around the add-on it will get, which
 * goes up later beside it with no lane of its own. */
static bool lane_clear(uint16_t type,ivec2_t cell) {
    uint16_t addon; irect_t place;
    if(sc_addon_place(type,cell,&addon,&place)&&!lanes_clear(place,2)) return false;
    return lanes_clear((irect_t){cell.x,cell.y,actor_types[type-1].footprint.w,actor_types[type-1].footprint.h},1);
}
/* Room for add-ons: a building's own add-on place is free, and nothing
 * covers the place of an add-on another building, standing or about to
 * be built, has still to get. */
static bool addon_room(uint16_t type,ivec2_t cell,const mobj_t *builder) {
    uint16_t addon;
    irect_t place,foot={cell.x,cell.y,actor_types[type-1].footprint.w,actor_types[type-1].footprint.h};
    if(sc_addon_place(type,cell,&addon,&place)&&!P_CanPlaceBuilding(addon,(ivec2_t){place.x,place.y},builder)) return false;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=builder->owner||mo->remove||mo->hp<=0||sc_addon_of(mo)) continue;
        irect_t at=P_MobjCells(mo);
        bool planned=mo->production&&mo->production->placed;
        if(sc_addon_place(planned?mo->production->actor_id:mo->type_id,planned?mo->production->cell:(ivec2_t){at.x,at.y},
                          &addon,&place)&&
           place.x<foot.x+foot.w&&foot.x<place.x+place.w&&place.y<foot.y+foot.h&&foot.y<place.y+place.h) return false;
    }
    return true;
}
static bool site_near(uint16_t type,fixed2_t origin,int limit,const mobj_t *builder,ivec2_t *out) {
    for(int radius=2;radius<limit;radius++) for(int y=-radius;y<=radius;y++) for(int x=-radius;x<=radius;x++) {
        if(abs(x)!=radius&&abs(y)!=radius) continue;
        ivec2_t cell={fixed2_cell(origin).x+x,fixed2_cell(origin).y+y};
        /* A refinery sits on its geyser among the fields; anything else keeps its lanes. */
        if(P_CanPlaceBuilding(type,cell,builder)&&(actor_types[type-1].build_on_type||
           (lane_clear(type,cell)&&addon_room(type,cell,builder)&&clear_of_resources(type,cell)))) { *out=cell; return true; }
    }
    return false;
}
/* Rings out from the base; a building that needs creep or psi looks
 * around each hatchery or pylon first, and a refinery takes a geyser by
 * one of our town halls. */
static bool find_site(const mobj_t *builder,uint16_t type,ivec2_t *out) {
    uint32_t flags=sc_units[type-1].flags;
    bool refinery=actor_types[type-1].build_on_type!=0;
    fixed2_t origin={level.width*(FIXED_ONE/2),level.height*(FIXED_ONE/2)};
    bool found=false;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=builder->owner||mo->hp<=0||mo->remove) continue;
        fixed2_t at=fixed3_xy(mo->core.position);
        if(!found) { origin=at; found=true; }
        if((((flags&0x20000)&&sc_counts_as(mo->type_id,MT_HATCHERY))||((flags&0x80000)&&mo->type_id==MT_PYLON)||
            (refinery&&(mo->traits&MF_RESOURCE_BASE)))&&site_near(type,at,refinery?SC_TOWN_RADIUS_CELLS:12,builder,out)) return true;
    }
    return !refinery&&site_near(type,origin,48,builder,out);
}
static bool sc_ai_purchase(level_t *map,int owner,int ui) {
    (void)map;
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,ui);
    if(!product) return false;
    if(!product->worker_build) return G_AiCatalogPurchase(map,owner,ui);
    mobj_t *worker=idle_maker(owner,product->makers[0]);
    ivec2_t cell;
    if(!worker)return false;
    if(!find_site(worker,G_ModelActorIdForProduct(product),&cell)) {
        sc_ai_develop(map,owner,ui);
        return false;
    }
    return G_PlaceProduct(worker,product,cell);
}
/* Alive and ordered, counting a Lair or Hive as a Hatchery and an egg
 * of zerglings as two; a morphing building counts as what it was.
 * Research counts one once it is done or under way. */
static int sc_ai_owned(int owner,int ui) {
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,ui);
    int upgrade,tier,tech=tech_product(product),count=0;
    if(!product) return 0;
    if(tech>=0) return sc_has_tech(owner,tech)||researching(owner,ui);
    if(upgrade_product(product,&upgrade,&tier)) return sc_upgrade_level(owner,upgrade)>tier||researching(owner,ui);
    uint16_t type=G_ModelActorIdForProduct(product);
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||mo->remove||mo->hp<=0) continue;
        if(sc_counts_as(mo->type_id,type)) ++count;
        else if(mo->production&&sc_counts_as(mo->production->actor_id,type))
            count+=mo->production->queue_count*per_egg(mo->production->actor_id);
    }
    return count;
}
static bool near_hall(const mobj_t *mo,fixed2_t at) {
    fixed2_t hall;
    if(mo->traits&MF_RESOURCE_BASE) hall=fixed3_xy(mo->core.position);
    else if(mo->production&&mo->production->placed&&mo->production->actor_id>0&&mo->production->actor_id<=SC_TYPES&&
            (sc_units[mo->production->actor_id-1].flags&0x1000))
        hall=P_BuildingPosition(mo->production->actor_id,mo->production->cell);
    else return false;
    return fixed2_distance_squared64(hall,at)<fixed_sq64(SC_TOWN_RADIUS);
}
/* Workers spread over the patches of our towns, nearest first: three to a
 * refinery before anything else, as tech waits on gas, then up to three to
 * a mineral field, the retail saturation. A patch no town hall of ours
 * stands by is left alone: nobody walks across the map to mine. */
static bool sc_ai_assign_harvester(level_t *map,int owner,mobj_t *unit) {
    enum { SATURATION=3 };
    int count=map->resource_vent_count>0?map->resource_vent_count:1,workers[count];
    bool town[count];
    memset(workers,0,sizeof(workers)); memset(town,0,sizeof(town));
    if(thinkercap.next) for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo==unit||mo->owner!=owner||mo->remove||mo->hp<=0) continue;
        if(mo->harvest.phase!=HARVEST_PHASE_NONE&&mo->harvest.target>=0&&mo->harvest.target<map->resource_vent_count)
            workers[mo->harvest.target]++;
        if(mo->traits&MF_RESOURCE_BASE)
            for(int i=0;i<map->resource_vent_count;i++) town[i]|=near_hall(mo,map->resource_vents[i].attachment);
    }
    fixed2_t at=fixed3_xy(unit->core.position);
    for(int load=-1;load<SATURATION;load++) {
        int best=-1; int64_t best_d=0;
        for(int i=0;i<map->resource_vent_count;i++) {
            const resourcevent_t *vent=&map->resource_vents[i];
            int has=vent->resource_type?(workers[i]<SATURATION?-1:SATURATION):workers[i];
            if(has!=load||!town[i]||!P_VentOpenTo(map,vent,unit)) continue;
            int64_t d=fixed2_distance_squared64(at,vent->attachment);
            if(best<0||d<best_d) { best=i; best_d=d; }
        }
        if(best>=0&&P_HarvestUnitTo(map,unit,map->resource_vents[best].attachment)) return true;
    }
    return false;
}
/* Each race's town hall, by CHK side. */
static const mobjtype_id_t town_hall[3]={MT_HATCHERY,MT_COMMAND_CENTER,MT_NEXUS};
/* A resource site: the fields and geysers within a few cells of one
 * another, grown from seed; returns their centre. */
static fixed2_t resource_site(const level_t *map,int seed,bool *member) {
    int count=map->resource_vent_count,n=0;
    fixed2_t centre={0,0};
    memset(member,0,(size_t)count*sizeof(*member));
    member[seed]=true;
    for(bool grew=true;grew;) {
        grew=false;
        for(int i=0;i<count;i++) for(int j=0;j<count&&!member[i]&&map->resource_vents[i].amount>0;j++)
            if(member[j]&&fixed2_distance_squared64(map->resource_vents[i].attachment,map->resource_vents[j].attachment)<fixed_sq64(FIXED_FROM_INT(6)))
                member[i]=grew=true;
    }
    for(int i=0;i<count;i++) if(member[i]) { centre=fixed2_add(centre,map->resource_vents[i].attachment); ++n; }
    return (fixed2_t){centre.x/n,centre.y/n};
}
/* The free cell for a town hall nearest a site's patches, keeping the
 * retail three-cell gap to every field and geyser. */
static bool town_site(const level_t *map,uint16_t hall,const bool *member,fixed2_t centre,const mobj_t *builder,ivec2_t *out) {
    isize2_t size=actor_types[hall-1].footprint;
    int64_t best=0; bool found=false;
    for(int y=-10;y<=10;y++) for(int x=-10;x<=10;x++) {
        ivec2_t cell={fixed2_cell(centre).x-size.w/2+x,fixed2_cell(centre).y-size.h/2+y};
        fixed2_t at=P_BuildingPosition(hall,cell);
        int64_t score=0;
        for(int i=0;i<map->resource_vent_count;i++)
            if(member[i]) score+=fixed2_length(fixed2_sub(map->resource_vents[i].attachment,at));
        if((found&&score>=best)||!clear_of_resources(hall,cell)||!P_CanPlaceBuilding(hall,cell,builder)) continue;
        best=score; *out=cell; found=true;
    }
    return found;
}
/* A new town at the free resource site nearest the base that a worker can
 * walk to; one town at a time. */
static int sc_ai_expand(level_t *map,int owner) {
    int side=sc_player_side(owner),count=map->resource_vent_count;
    uint16_t hall=town_hall[side>=0&&side<3?side:1];
    const StaticProductDefinition *product=G_ModelProductByUIId(NULL,hall);
    fixed2_t base={0,0}; bool has_base=false;
    for(thinker_t *th=thinkercap.next;th!=&thinkercap;th=th->next) {
        const mobj_t *mo=(const mobj_t *)th;
        if(th->function!=P_MobjThinker||mo->owner!=owner||mo->remove||mo->hp<=0) continue;
        if(mo->production&&mo->production->placed&&mo->production->actor_id==hall) return AI_BUY_BLOCKED;
        if(!has_base&&(mo->traits&MF_RESOURCE_BASE)) { base=fixed3_xy(mo->core.position); has_base=true; }
    }
    mobj_t *worker=idle_maker(owner,product?product->makers[0]:MT_NONE);
    if(!has_base||!worker||count<=0||!G_ModelProductAvailable(NULL,owner,product)) return AI_BUY_BLOCKED;
    bool tried[count],member[count];
    memset(tried,0,sizeof(tried));
    for(int tries=0;tries<4;) {
        int seed=-1; int64_t seed_d=0;
        for(int i=0;i<count;i++) {
            const resourcevent_t *vent=&map->resource_vents[i];
            int64_t d=fixed2_distance_squared64(vent->attachment,base);
            if(tried[i]||vent->resource_type!=0||vent->amount<=0||(seed>=0&&d>=seed_d)) continue;
            seed=i; seed_d=d;
        }
        if(seed<0) break;
        fixed2_t centre=resource_site(map,seed,member);
        bool claimed=false;
        for(int i=0;i<count;i++) {
            tried[i]|=member[i];
            for(thinker_t *th=thinkercap.next;th!=&thinkercap&&member[i]&&!claimed;th=th->next)
                claimed=th->function==P_MobjThinker&&!((mobj_t *)th)->remove&&((mobj_t *)th)->hp>0&&
                    near_hall((mobj_t *)th,map->resource_vents[i].attachment);
        }
        ivec2_t near,cell;
        if(claimed||!P_NavNearestReachable(map,P_MobjMoveClass(worker),fixed2_cell(fixed3_xy(worker->core.position)),
                                           fixed2_cell(centre),4,&near)) continue;
        ++tries;
        AiBuyStatus budget=sc_ai_budget(map,owner,product);
        if(budget!=AI_BUY_OK)return budget;
        if(town_site(map,hall,member,centre,worker,&cell)&&G_PlaceProduct(worker,product,cell)) return AI_BUY_OK;
    }
    return AI_BUY_BLOCKED;
}
/* CHK start locations: Start Location rows of the UNIT section. */
static int sc_ai_starts(const level_t *map,fixed2_t *out,int cap) {
    const blob_t *file=map->mission;
    int n=0;
    for(size_t at=0;file&&at+8<=file->size;) {
        const uint8_t *tag=file->bytes+at;
        size_t size=read_u32_le(tag+4);
        if(size>file->size-at-8) break;
        if(!memcmp(tag,"UNIT",4)) for(size_t i=0;i+36<=size&&n<cap;i+=36) {
            const uint8_t *u=tag+8+i;
            if(read_u16_le(u+8)+1==MT_START_LOCATION) out[n++]=(fixed2_t){(int32_t)read_u16_le(u+4)*(FIXED_ONE/32),(int32_t)read_u16_le(u+6)*(FIXED_ONE/32)};
        }
        at+=8+size;
    }
    return n;
}
/* The next step toward ui: ui itself once it can be bought, else (through
 * the same rule) the building or researcher it still lacks; 0 while that
 * is already on its way or nothing is left. */
static int unlock(int owner,int ui,int depth) {
    const StaticProductDefinition *p=G_ModelProductByUIId(NULL,ui);
    if(!p||depth>6) return 0;
    if(G_ModelProductAvailable(NULL,owner,p)&&(p->worker_build||sc_owner_has(owner,(uint16_t)p->makers[0]))) return ui;
    if(sc_ai_owned(owner,ui)) return 0;
    for(int i=0;i<p->prerequisite_count;i++)
        if(!sc_owner_has(owner,(uint16_t)p->prerequisites[i]))
            return sc_ai_owned(owner,p->prerequisites[i])?0:unlock(owner,p->prerequisites[i],depth+1);
    if(!sc_owner_has(owner,(uint16_t)p->makers[0]))
        return sc_ai_owned(owner,p->makers[0])?0:unlock(owner,p->makers[0],depth+1);
    return 0;
}
/* The research that takes a roster unit further, as Brood War's AI keeps
 * up its army: what unlocks the unit, then the next level of its weapons,
 * armor and shields, then the abilities it casts. A Carrier's weapon is
 * its interceptors', a Reaver's its scarabs'. */
static int sc_ai_advance(const level_t *map,int owner,int ui) {
    (void)map;
    const StaticProductDefinition *p=G_ModelProductByUIId(NULL,ui);
    if(!p||p->product_class!=RTS_PRODUCT_UNIT) return 0;
    if(!G_ModelProductAvailable(NULL,owner,p)) return unlock(owner,ui,0);
    uint16_t type=(uint16_t)p->product_type,armed=sc_hangar_type(type)?sc_hangar_type(type):type;
    const sc_unit_t *u=&sc_units[type-1];
    const sc_weapon_t *ground=sc_weapon(sc_units[armed-1].ground_weapon),*air=sc_weapon(sc_units[armed-1].air_weapon);
    int upgrades[4]={ground?ground->upgrade:-1,air?air->upgrade:-1,u->armor_upgrade,u->shields?15:-1};
    for(int i=0;i<4;i++) {
        int level=sc_upgrade_level(owner,upgrades[i]);
        if(upgrades[i]<0||upgrades[i]>=SC_UPGRADES||level>=sc_upgrades[upgrades[i]].max_level||
           !G_ModelProductByUIId(NULL,sc_upgrade_product(upgrades[i],level+1))) continue;
        int step=unlock(owner,sc_upgrade_product(upgrades[i],level+1),0);
        if(step) return step;
    }
    int techs[8],n=sc_unit_techs(type,techs,8);
    for(int i=0;i<n;i++) {
        if(sc_has_tech(owner,techs[i])||!G_ModelProductByUIId(NULL,SC_TECH_UI+techs[i])) continue;
        int step=unlock(owner,SC_TECH_UI+techs[i],0);
        if(step) return step;
    }
    return 0;
}
/* Buildings anchor a base; larvae and eggs do not. */
static bool sc_ai_anchor(const mobj_t *unit) {
    return unit->type_id>0&&unit->type_id<=SC_TYPES&&(sc_units[unit->type_id-1].flags&1)&&G_AiIsStructure(unit);
}
static bool sc_ai_busy(const mobj_t *unit) {
    if(!unit)return false;
    if(unit->production&&unit->production->placed)return true;
    if(unit->sc.queue.active!=TC_CONSTRUCT||!unit->sc.queue.target)return false;
    const mobj_t *site=P_MobjById(unit->sc.queue.target);
    return site&&!site->remove&&site->owner==unit->owner&&site->target==unit&&
        site->production&&site->production->placed&&
        site->production->product_class==RTS_PRODUCT_BUILDING&&
        site->production->actor_id==site->type_id;
}
static const AiGameInterface sc_ai={
    .name="starcraft",.features=AI_FEATURE_ALL,.player_level=sc_ai_level,
    .owned=sc_ai_owned,.can_purchase=sc_ai_can_purchase,.purchase=sc_ai_purchase,
    .is_anchor=sc_ai_anchor,.is_busy=sc_ai_busy,
    .assign_harvester=sc_ai_assign_harvester,
    .describe_unit=sc_ai_describe_unit,.supply=sc_ai_supply,
    .develop=sc_ai_develop,.tactics=sc_ai_tactics,.advance=sc_ai_advance,.expand=sc_ai_expand,.starts=sc_ai_starts,
};
const AiGameInterface *G_AiInterface(void) { return &sc_ai; }
