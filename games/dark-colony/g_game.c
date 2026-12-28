#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include "engine.h"
#include "dark-colony.h"
#include "info.h"
#include "gamestat.h"
#include "dc_local.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

bool load_dark_colony_map(const char *map_path, level_t *out);
int load_dark_colony_initial_units(void);
extern bool load_dark_colony_tileset(const char *path, tileset_t *out);

/* DC.EXE 0x4758b0: height = flight_ticks * table[index] / 64 in 8.8 cells. */
static const fixed_t artillery_arc[] = {
    25*4,150*4,280*4,390*4,480*4,550*4,600*4,630*4,640*4,
    630*4,600*4,550*4,480*4,390*4,280*4,150*4,25*4
};
static const uint8_t artillery_blast[] = {
    10,25,50,25,10, 25,50,75,50,25, 50,75,100,75,50,
    25,50,75,50,25, 10,25,50,25,10
};
static const uint8_t mine_blast[] = {
    5,10,15,20,15,10,5, 10,15,30,50,30,15,10,
    15,30,75,90,75,30,15, 20,50,90,100,90,50,20,
    15,30,75,90,75,30,15, 10,15,30,50,30,15,10,
    5,10,15,20,15,10,5
};
/* MBULLET.TXT classes 3 and 6, converted to the native 8.8 multipliers. */
static const uint16_t infantry_damage[]  = { 64,30, 64,46, 64,230,12,128,0,12};
static const uint16_t melee_damage[]     = {256,64,  0,64,128,256,25,128,0,25};
static const uint16_t bomb_damage[]      = { 17,64,  0,20, 64,115,12, 64,0,12};
static const uint16_t artillery_damage[] = {256,89,  0,64,179,460,38,128,0,25};
static const uint16_t siphon_damage[]    = {256,64, 64,64,128,256,25,512,0,25};
static const uint16_t turret_damage[]    = {256,84,128,84,168,204,84,128,0,84};
static const uint16_t mine_damage[]      = {419,64,  0,64,128,332,33,  5,0, 5};
static const uint16_t ua_damage[]        = {256,84,128,84,168,204,84,128,0,12};
static const uint8_t  bomb_blast[]       = {0,0,0,0,100,0,0,0,0};
/* DC.EXE 0x4758f4; flight mode 2 advances four entries each native tick. */
static const int8_t rocket_weave[] = {
    0,19,38,55,70,83,92,98,99,98,92,83,70,55,38,19,
    0,-19,-38,-55,-70,-83,-92,-98,-99,-98,-92,-83,-70,-55,-38,-19
};

static mobjtype_t DARK_COLONY_ACTOR_TYPES[] = {
    {
        .id = MT_TROOPER,
        .defense = {256,204,170},
        .sight = { 7, 4, false },
        .native_type_id = DC_TYPE_TROOPER,
        .damage_action = A_DC_Damage,
        .name = "Trooper",
        .sprite_name = "SPRITES/TRSC.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE |
                  MF_RENDERABLE | MF_ATTACK,
        /* GAMESTAT.TXT speed is 8.8 map units per native world tick. */
        .speed = DC_SPEED(25),
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(4), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 15 * 66 },
    },
    { .id = MT_BEACON, .native_type_id = DC_TYPE_BEACON,
      .sight = { 8, 5, false },
      .name = "Beacon", .sprite_name = "SPRITES/BEAC.SPR", .max_hp = 800,
      .traits = MF_RENDERABLE },
    { .id = MT_VENT, .native_type_id = OBJECT_TYPE_PETRA7_VENT,
      .name = "Petra-7 vent", .sprite_name = "SPRITES/VENT.SPR",
      .traits = MF_RENDERABLE | MF_NOBLOCKMAP },
    { .id = MT_PRODUCTION_RELEASE, .name = "Production release",
      .traits = MF_RENDERABLE | MF_NOBLOCKMAP },
    { .id = MT_BLOOD, .name = "Blood", .traits = MF_RENDERABLE | MF_NOBLOCKMAP },
    {
        .id = MT_GREY,
        .defense = {256,204,170},
        .sight = { 4, 7, false },
        .native_type_id = DC_TYPE_GRAY,
        .damage_action = A_DC_Damage,
        .name = "Grey",
        .sprite_name = "SPRITES/GRAY.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE |
                  MF_RENDERABLE | MF_ATTACK,
        .speed = DC_SPEED(25),
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(4), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 15 * 66 },
    },
    {
        .id = MT_EXPLOITER,
        .armor_class = 5,
        .sight = { 6, 4, false },
        .native_type_id = DC_TYPE_EXPLOITER,
        .damage_action = A_DC_Damage,
        .name = "Exploiter",
        .sprite_name = "SPRITES/EXPL.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE |
                  MF_RENDERABLE | MF_HARVESTER,
        .speed = DC_SPEED(40),
        .max_hp = 800,
        .harvest = { .state_id = S_EXPL_DEPLOY1, .resources = {{.exclusive = true}} },
    },
    {
        .id = MT_REAPER,
        .defense = {256,204,170},
        .sight = { 7, 4, false },
        .native_type_id = DC_TYPE_REAPER,
        .damage_action = A_DC_Damage,
        .name = "Reaper",
        .armor_class = 1,
        .sprite_name = "SPRITES/REAP.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE |
                  MF_RENDERABLE | MF_ATTACK,
        .speed = DC_SPEED(30),
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(2), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 15 * 66 },
    },
    {
        .id = MT_THUNDERBOLT,
        .turn_step = (uint64_t)5 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
        .defense = {256,204,170},
        .sight = { 7, 4, false },
        .native_type_id = DC_TYPE_BARRAGER,
        .damage_action = A_DC_Damage,
        .name = "Barrager",
        .armor_class = 3,
        .sprite_name = "SPRITES/BARR.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE |
                  MF_RENDERABLE | MF_ATTACK,
        .speed = DC_SPEED(15),
        .max_hp = 400,
        .attack = { .range = FIXED_FROM_INT(12), .damage = 250, .cooldown_ms = 75 * 66,
                    .projectile_type = MT_CANNONBALL },
    },
    {
        .id = MT_CYBORG,
        .defense = {256,204,170},
        .sight = { 10, 10, false },
        .native_type_id = DC_TYPE_SARGE,
        .damage_action = A_DC_Damage,
        .name = "Cyborg",
        .armor_class = 4,
        .sprite_name = "SPRITES/SARG.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE | MF_DETECTOR |
                  MF_RENDERABLE | MF_ATTACK,
        .speed = DC_SPEED(45),
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(8), .damage = 200, .upgrade_damage = {250,250}, .cooldown_ms = 15 * 66 },
    },
    {
        .id = MT_SCOUT,
        .turn_step = (uint64_t)10 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
        .defense = {256,204,170},
        .sight = { 8, 8, true },
        .native_type_id = DC_TYPE_OSPREY,
        .damage_action = A_DC_Damage,
        .name = "Osprey",
        .armor_class = 2,
        .sprite_name = "SPRITES/SCGM.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE | MF_FLY |
                  MF_RENDERABLE | MF_ATTACK,
        .speed = DC_SPEED(47),
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(2), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 10 * 66,
                    .projectile_type = MT_SCOUT_BOMB, .shots = 3, .reload_ms = 30 * 66 },
    },
    {
        .id = MT_EXCOPOD,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_EXO_CENTER,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Exco Center",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 4800,
    },
    {
        .id = MT_BRRKPOD,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_BARRACKS,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Barracks",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 2400,
    },
    {
        .id = MT_ROBOPOD,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_ROBOT_FACTORY,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Robot Factory",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 2400,
    },
    {
        .id = MT_ROBOPOD2,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_ROBOT_FACTORY_2,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Robot Factory II",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 3600,
    },
    {
        .id = MT_SCNCPOD,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_SCIENCE_POD,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Science Pod",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 2400,
    },
    {
        .id = MT_SCNCPOD2,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_SCIENCE_POD_2,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Science Pod II",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 3600,
    },
    {
        .id = MT_RSCHPOD,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_RESEARCH_BAY,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Research Pod",
        .sprite_name = "SPRITES/HUBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 3600,
    },
    {
        .id = MT_ALIEN_MINDHIVE,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_MIND_HIVE,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Mind Hive",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 4800,
    },
    {
        .id = MT_ALIEN_WARHIVE,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_WAR_FOLD,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Warrior Hive",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 2400,
    },
    {
        .id = MT_ALIEN_BRDRHIVE,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_GENE_SAC,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Breeder Hive",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 2400,
    },
    {
        .id = MT_ALIEN_BRDRHIVE2,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_GENE_SAC_2,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Breeder Hive II",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 3600,
    },
    {
        .id = MT_ALIEN_MINDHIVE2,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_BREED_POD,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Mind Hive II",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 2400,
    },
    {
        .id = MT_ALIEN_MINDHIVE3,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_BREED_POD_2,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Mind Hive III",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 3600,
    },
    {
        .id = MT_ALIEN_RSCHIVE,
        .sight = { 6, 9, true },
        .native_type_id = DC_TYPE_NEUR_HIVE,
        .armor_class = 9,
        .damage_action = A_DC_Damage,
        .name = "Research Hive",
        .sprite_name = "SPRITES/ALBU.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 3600,
    },
    {
        .id = MT_COMMS_DISH,
        .sight = { 8, 5, false },
        .native_type_id = DC_TYPE_DISH,
        .damage_action = A_DC_Damage,
        .name = "Communication Dish",
        .sprite_name = "SPRITES/DISH.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .armor_class = 6,
        .max_hp = 800,
    },
    {
        .id = MT_CITY_TOWER,
        .sight = { 9, 6, true },
        .native_type_id = DC_TYPE_CITY_TOWER,
        .armor_class = 8,
        .damage_action = A_DC_Damage,
        .name = "City Tower",
        .sprite_name = "SPRITES/TOWR.SPR",
        .traits = MF_RENDERABLE,
        .max_hp = 1600,
    },
    {
        .id = MT_ORTU,
        .turn_step = (uint64_t)10 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
        .defense = {256,204,170},
        .sight = { 8, 8, true },
        .native_type_id = DC_TYPE_ORTU,
        .damage_action = A_DC_Damage,
        .name = "Saucer Scout",
        .armor_class = 2,
        .sprite_name = "SPRITES/ORTU.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE | MF_FLY |
                  MF_RENDERABLE | MF_ATTACK,
        .speed = DC_SPEED(47),
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(2), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 10 * 66,
                    .projectile_type = MT_SCOUT_BOMB, .shots = 3, .reload_ms = 30 * 66 },
    },
    {
        .id = MT_SLUG,
        .armor_class = 5,
        .sight = { 4, 6, false },
        .native_type_id = DC_TYPE_BROZAAR,
        .damage_action = A_DC_Damage,
        .name = "Alien Worker",
        .sprite_name = "SPRITES/SLUG.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE |
                  MF_RENDERABLE | MF_HARVESTER,
        .speed = DC_SPEED(40),
        .max_hp = 800,
        .harvest = { .state_id = S_SLUG_DEPLOY1, .resources = {{.exclusive = true}} },
    },
    {
        .id = MT_MOBILE_TOWER,
        .sight = { 9, 5, false },
        .native_type_id = DC_TYPE_FIRESTORM_TOWER,
        .defense = {256,204,170},
        .damage_action = A_DC_Damage,
        .name = "Mobile Tower",
        .sprite_name = "SPRITES/TURR.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK | MF_TURRET,
        .turn_step = (uint64_t)5 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
        .armor_class = 6,
        .max_hp = 800,
        .attack = { .range = FIXED_FROM_INT(6), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 15 * 66,
                    .projectile_type = MT_TOWER_ROCKET },
    },
    {
        .id = MT_DROPSHIP,
        .armor_class = 2,
        .sight = { 8, 8, true },
        .native_type_id = DC_TYPE_DROPSHIP,
        .damage_action = A_DC_Damage,
        .name = "Dropship",
        .sprite_name = "SPRITES/DROP.SPR",
        .traits = MF_RENDERABLE | MF_MOBILE | MF_FLY,
        .speed = DC_SPEED(DC_SHIP_SPEED),
        .max_hp = 800,
    },
    {
        .id = MT_DROP_LINK,
        .sight = { 8, 5, false },
        .native_type_id = DC_TYPE_DROP_LINK,
        .damage_action = A_DC_Damage,
        .name = "Dropship Link",
        .sprite_name = "SPRITES/CENT.SPR",
        .traits = MF_RENDERABLE,
        .max_hp = 800,
    },
    {
        .id = MT_ALIEN_COM,
        .sight = { 8, 5, false },
        .native_type_id = DC_TYPE_COM_TOWER,
        .damage_action = A_DC_Damage,
        .name = "Alien Com Tower",
        .sprite_name = "SPRITES/TONG.SPR",
        .traits = MF_SELECTABLE | MF_RENDERABLE,
        .max_hp = 800,
    },
    {
        .id = MT_VISION_SIGHT,
        .sight = { 8, 8, true },
        .native_type_id = DC_TYPE_SIGHT,
        .damage_action = A_DC_Damage,
        .name = "Vision Sight",
        .sprite_name = "SPRITES/DOTT.SPR",
        .traits = MF_RENDERABLE,
        .max_hp = 300,
    },
    {
        .id = MT_CANNONBALL,
        .name = "Cannonball",
        .sprite_name = "SPRITES/BARR.SPR",
        .traits = MF_RENDERABLE | MF_MISSILE,
        .max_hp = 1,
        .missile = { .step = 60 * FIXED_ONE / 256, .period_ms = 66,
                     .lifetime = (12 * 256 + 1024) / 60 + 1, .timed = true,
                     .arc = artillery_arc, .arc_count = 17 },
        .blast = { artillery_blast, 5, artillery_damage, 10 },
    },
    {
        .id = MT_SENTINEL,
        .defense = {256,213,182},
        .sight = { 6, 4, false },
        .native_type_id = DC_TYPE_SENTINEL,
        .damage_action = A_DC_Damage,
        .name = "Sentinel",
        .sprite_name = "SPRITES/ENGI.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_DETECTOR,
        .speed = DC_SPEED(30),
        .max_hp = 800,
        .armor_class = 5,
        .deploy = { S_ENGI_DEPLOY1, MT_HUMAN_MINE },
    },
    {
        .id = MT_MEDI_CRAFT,
        .turn_step = (uint64_t)10 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
        .defense = {256,204,170},
        .sight = { 5, 3, true },
        .armor_class = 2,
        .native_type_id = DC_TYPE_MEDI_CRAFT,
        .damage_action = A_DC_Damage,
        .name = "Medi-craft",
        .sprite_name = "SPRITES/BEON.SPR",
        .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_FLY,
        .speed = DC_SPEED(47),
        .max_hp = 400,
    },
    /* GAMESTAT.TXT native types 9..12, 44 and 50; authored C gameplay stats. */
    { .id = MT_XENOWORT, .native_type_id = DC_TYPE_XENOWORT, .sight = {4, 7, false},
      .damage_action = A_DC_Damage, .name = "Xenowort", .sprite_name = "SPRITES/XENO.SPR",
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = DC_SPEED(15), .max_hp = 800,
      .deploy = { S_XENO_DEPLOY1, MT_XENO_TOWER } },
    { .id = MT_SY_DEMON, .native_type_id = DC_TYPE_SY_DEMON, .sight = {4, 7, false},
      .defense = {256,204,170},
      .damage_action = A_DC_Damage, .name = "Sy-Demon", .sprite_name = "SPRITES/SCYT.SPR",
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = DC_SPEED(36), .max_hp = 800,
      .armor_class = 1,
      .attack = { .range = FIXED_FROM_INT(1), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 15 * 66 } },
    { .id = MT_ATRIL, .native_type_id = DC_TYPE_ATRIL, .sight = {4, 7, false},
      .turn_step = (uint64_t)5 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
      .defense = {256,204,170},
      .damage_action = A_DC_Damage, .name = "Atril", .sprite_name = "SPRITES/ATRIL.SPR",
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = DC_SPEED(15), .max_hp = 400,
      .armor_class = 3,
      .attack = { .range = FIXED_FROM_INT(12), .damage = 250, .cooldown_ms = 75 * 66,
                  .projectile_type = MT_PUS_BOMB } },
    { .id = MT_GORREM, .native_type_id = DC_TYPE_GORREM, .sight = {10, 10, false},
      .defense = {256,204,170},
      .damage_action = A_DC_Damage, .name = "Gorrem", .sprite_name = "SPRITES/PSYC.SPR",
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK | MF_DETECTOR,
      .speed = DC_SPEED(47), .max_hp = 800,
      .armor_class = 4,
      .attack = { .range = FIXED_FROM_INT(9), .damage = 200, .upgrade_damage = {250,300}, .cooldown_ms = 30 * 66 } },
    { .id = MT_SLOM, .native_type_id = DC_TYPE_SLOM, .sight = {4, 6, false},
      .defense = {256,213,182},
      .damage_action = A_DC_Damage, .name = "Slom", .sprite_name = "SPRITES/SLOM.SPR",
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_DETECTOR,
      .speed = DC_SPEED(30), .max_hp = 800, .armor_class = 5,
      .deploy = { S_SLOM_DEPLOY1, MT_ALIEN_MINE } },
    { .id = MT_ZISP, .native_type_id = DC_TYPE_ZISP, .sight = {3, 5, true},
      .turn_step = (uint64_t)10 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
      .defense = {256,204,170},
      .armor_class = 2,
      .damage_action = A_DC_Damage, .name = "Zisp", .sprite_name = "SPRITES/ZISP.SPR",
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_FLY,
      .speed = DC_SPEED(47), .max_hp = 400 },
#define ROUND(id_, name_, speed_, range_, factors_, flags_) \
    { .id = id_, .name = name_, .max_hp = 1, .traits = MF_MISSILE | (flags_), \
      .missile = { .step = (speed_) * DC_NATIVE_SCALE, .period_ms = WORLD_CLOCK_MS, .lifetime = ((range_) * 256 + 1024) / (speed_) + 1 }, \
      .blast = { .damage_factors = factors_, .armor_classes = GAMESTAT_MBULLET_COLS } }
    ROUND(MT_INFANTRY_ROUND, "Infantry round", 60, 4, infantry_damage, 0),
    ROUND(MT_MELEE_ROUND,    "Melee round",    60, 2, melee_damage,    0),
    ROUND(MT_SARGE_ROUND,    "Sarge round",    60, 8, siphon_damage,   0),
    ROUND(MT_GORREM_ROUND,   "Gorrem round",   60, 9, siphon_damage,   0),
    ROUND(MT_UA_ROUND,       "UA round",       90, 9, ua_damage,       MF_RENDERABLE),
#undef ROUND
    { .id = MT_SCOUT_BOMB, .name = "Scout bomb", .max_hp = 1,
      .traits = MF_MISSILE,
      .missile = { .step = 15 * FIXED_ONE / 256, .period_ms = 66,
                   .lifetime = (2 * 256 + 1024) / 15 + 1, .timed = true },
      .blast = { bomb_blast, 3, bomb_damage, 10 } },
    { .id = MT_PUS_BOMB, .name = "Atril bomb", .sprite_name = "SPRITES/ATRIL.SPR",
      .traits = MF_RENDERABLE | MF_MISSILE, .max_hp = 1,
      .missile = { .step = 60 * FIXED_ONE / 256, .period_ms = 66,
                   .lifetime = (12 * 256 + 1024) / 60 + 1, .timed = true,
                   .arc = artillery_arc, .arc_count = 17 },
      .blast = { artillery_blast, 5, artillery_damage, 10 } },
    { .id = MT_TOWER_ROCKET, .name = "Tower rocket", .sprite_name = "SPRITES/TURR.SPR",
      .traits = MF_RENDERABLE | MF_MISSILE, .max_hp = 1,
      .missile = { .step = 60 * FIXED_ONE / 256, .period_ms = 66,
                   .lifetime = (6 * 256 + 1024) / 60 + 1,
                   .weave = rocket_weave, .weave_count = 32, .weave_step = 4,
                   .trail_type = MT_ROCKET_SMOKE },
      .blast = { .damage_factors = turret_damage, .armor_classes = 10 } },
    { .id = MT_XENO_BOLT, .name = "Xenowort bolt", .sprite_name = "SPRITES/XENO.SPR",
      .traits = MF_RENDERABLE | MF_MISSILE, .max_hp = 1,
      .missile = { .step = 60 * FIXED_ONE / 256, .period_ms = 66,
                   .lifetime = (6 * 256 + 1024) / 60 + 1 },
      .blast = { .damage_factors = turret_damage, .armor_classes = 10 } },
    { .id = MT_MINE_BLAST, .name = "Mine charge",
      .traits = MF_MISSILE, .max_hp = 1,
      .missile = { .step = 60 * FIXED_ONE / 256, .period_ms = 66, .timed = true,
                   .lifetime = (256 + 1024) / 60 + 1 },
      .blast = { mine_blast, 7, mine_damage, 10 } },
    { .id = MT_TURRET_CARRIER, .native_type_id = DC_TYPE_FIRESTORM, .name = "Firestorm",
      .damage_action = A_DC_Damage,
      .sprite_name = "SPRITES/TURR.SPR", .sight = {7,4,false},
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_MOBILE,
      .speed = DC_SPEED(15), .max_hp = 800,
      .deploy = { S_TURR_DEPLOY1, MT_MOBILE_TOWER } },
    { .id = MT_XENO_TOWER, .native_type_id = DC_TYPE_XENOWORT_TOWER, .name = "Deployed Xenowort",
      .defense = {256,204,170},
      .damage_action = A_DC_Damage,
      .sprite_name = "SPRITES/XENO.SPR", .sight = {5,9,false},
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK | MF_TURRET,
      .turn_step = (uint64_t)5 * (1u << 24) * 1000 / (66 * RTS_TICRATE),
      .max_hp = 800, .armor_class = 6,
      .attack = { .range = FIXED_FROM_INT(6), .damage = 100, .upgrade_damage = {125,150}, .cooldown_ms = 15 * 66,
                  .projectile_type = MT_XENO_BOLT } },
    { .id = MT_ROCKET_SMOKE, .name = "Rocket smoke", .sprite_name = "SPRITES/TURR.SPR",
      .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1 },
    { .id = MT_HUMAN_MINE, .native_type_id = DC_TYPE_HUMAN_MINE, .name = "Deployed Sentinel",
      .defense = {256,213,182},
      .sprite_name = "SPRITES/ENGI.SPR", .sight = {6,4,false},
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK | MF_LANDMINE | MF_CLOAKED,
      .max_hp = 800, .armor_class = 7,
      .attack = { .range = FIXED_FROM_INT(1), .damage = 1300, .cooldown_ms = 150 * 66,
                  .projectile_type = MT_MINE_BLAST, .health_cost = 300 } },
    { .id = MT_ALIEN_MINE, .native_type_id = DC_TYPE_GRAY_MINE, .name = "Deployed Slom",
      .defense = {256,213,182},
      .sprite_name = "SPRITES/ENGI.SPR", .sight = {4,6,false},
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK | MF_LANDMINE | MF_CLOAKED,
      .max_hp = 800, .armor_class = 7,
      .attack = { .range = FIXED_FROM_INT(1), .damage = 1300, .cooldown_ms = 150 * 66,
                  .projectile_type = MT_MINE_BLAST, .health_cost = 300 } },
    /* scenario objects use their own GAMESTAT rows even on a shared sheet */
#define SCENARIO(id_, row_, sheet_) { .id = MT_##id_, .native_type_id = row_, .name = #id_, .sprite_name = "SPRITES/" #sheet_ ".SPR" }
    SCENARIO(HUMAN_COMMANDER,  DC_TYPE_HUMAN_COMMANDER,   TRSC),
    SCENARIO(GRAY_COMMANDER,   DC_TYPE_GRAY_COMMANDER,    GRAY),
    { .id = MT_RESEARCH_SITE, .native_type_id = DC_TYPE_RESEARCH_SITE,  .name = "Research site", .sprite_name = "ANIMATE/ARTF.FIN" },
    { .id = MT_NAPALM,        .native_type_id = DC_TYPE_FIELD, .name = "Napalm",        .sprite_name = "ANIMATE/N1.FIN",   .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1 },
    { .id = MT_DISEASE,       .native_type_id = DC_TYPE_FIELD, .name = "Disease",       .sprite_name = "ANIMATE/HAZE.FIN", .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1 },
    SCENARIO(GRND,             DC_TYPE_GRND,              GRND),
    SCENARIO(AIRD,             DC_TYPE_AIRD,              AIRD),
    SCENARIO(SALA,             DC_TYPE_SALA,              SALA),
    SCENARIO(CRYO,             DC_TYPE_CRYO,              CRYO),
    SCENARIO(FUEL,             DC_TYPE_FUEL,              FUEL),
    SCENARIO(FETU,             DC_TYPE_FETU,              FETU),
    SCENARIO(TORT,             DC_TYPE_TORT,              TORT),
    SCENARIO(FILL,             DC_TYPE_ENERGY_STORE,      FILL),
    SCENARIO(BEEK,             DC_TYPE_BEACON_OFF,        BEAC),
    SCENARIO(WATC,             DC_TYPE_WATCH,             WATC),
    SCENARIO(CAM,              DC_TYPE_CAMERA,            CAMM),
    SCENARIO(FUEL_DEPOT,       DC_TYPE_FUEL_DEPOT,        FUEL),
    SCENARIO(DROA,             DC_TYPE_DROA,              DROA),
    SCENARIO(SHRI,             DC_TYPE_SHRI,              SHRI),
    SCENARIO(LENS,             DC_TYPE_LENS,              LENS),
    SCENARIO(MAKT,             DC_TYPE_MAKTOR,            MAKT),
    SCENARIO(LUNA,             DC_TYPE_LUNATEK,           LUNA),
    SCENARIO(HYYK,             DC_TYPE_HYYK,              HYYK),
    SCENARIO(TEKT,             DC_TYPE_TEKTARA,           TEKT),
    SCENARIO(TOXX,             DC_TYPE_TOXX,              TOXX),
    SCENARIO(PORT,             DC_TYPE_PORT,              PORT),
    SCENARIO(SALY,             DC_TYPE_SALY,              SALY),
    SCENARIO(AVII,             DC_TYPE_AVII,              AVII),
    SCENARIO(RNAT,             DC_TYPE_RNAT,              RNAT),
    SCENARIO(SPID,             DC_TYPE_SPID,              SPID),
    SCENARIO(GRUB,             DC_TYPE_GRUB,              GRUB),
    SCENARIO(CARRY_ALL,        DC_TYPE_CARRY_ALL,         ATRIL),
    SCENARIO(GRAY_CARRY_ALL,   DC_TYPE_GRAY_CARRY_ALL,    ATRIL),
    SCENARIO(ESCORT,           DC_TYPE_HUMAN_ESCORT,      ATRIL),
    SCENARIO(RSCHIV2,          DC_TYPE_RESEARCH_POD_2,    ALBU),
    SCENARIO(NODE2,            DC_TYPE_DEFENSE_NODE_2,    RNAT),
    SCENARIO(NODE3,            DC_TYPE_DEFENSE_NODE_3,    ATRIL),
    SCENARIO(PCFO,             DC_TYPE_PCFORMAT,          PCFO),
    SCENARIO(FUEL_500,         DC_TYPE_FUEL_500,          FUEL),
    SCENARIO(ENERGY_5000,      DC_TYPE_ENERGY_5000,       FILL),
    SCENARIO(ENERGY_10000,     DC_TYPE_ENERGY_10000,      FILL),
    { .id = MT_ONEF,   .native_type_id = DC_TYPE_LIGHT_1, .name = "ONEF", .sprite_name = "ANIMATE/LIGHT1F.FIN" },
    { .id = MT_TWOF,   .native_type_id = DC_TYPE_LIGHT_4, .name = "TWOF", .sprite_name = "ANIMATE/LIGHT2F.FIN" },
    { .id = MT_SAUCER, .native_type_id = DC_TYPE_SAUCER,  .name = "SAUC", .sprite_name = "ANIMATE/SAWS.FIN" },
#undef SCENARIO
    /* only the final twelve rows use EXP/GAMESTAT/GAMESTAT.TXT */
    { .id = MT_VATO,        .native_type_id = DC_TYPE_VATO,           .name = "VATO",          .sprite_name = "SPRITES/VATO.SPR" },
    { .id = MT_URUR,        .native_type_id = DC_TYPE_URUR,           .name = "URUR",          .sprite_name = "SPRITES/URUR.SPR" },
    { .id = MT_PIMP,        .native_type_id = DC_TYPE_PIMP,           .name = "PIMP",          .sprite_name = "SPRITES/PIMP.SPR" },
    { .id = MT_SCID,        .native_type_id = DC_TYPE_SCID,           .name = "SCID",          .sprite_name = "SPRITES/SCID.SPR" },
    { .id = MT_SNAK,        .native_type_id = DC_TYPE_SNAKE,          .name = "SNAK",          .sprite_name = "SPRITES/SNAK.SPR" },
    { .id = MT_HORN,        .native_type_id = DC_TYPE_HORN,           .name = "HORN",          .sprite_name = "SPRITES/HORN.SPR" },
    { .id = MT_PIMPTOWR,    .native_type_id = DC_TYPE_PIMP_TOWER,     .name = "PIMPTOWR",      .sprite_name = "SPRITES/PIMPTOWR.SPR" },
    { .id = MT_CARA,        .native_type_id = DC_TYPE_PROTOTYPE_A,    .name = "CARA",          .sprite_name = "SPRITES/CARR.SPR" },
    { .id = MT_CARB,        .native_type_id = DC_TYPE_PROTOTYPE_B,    .name = "CARB",          .sprite_name = "SPRITES/CARR.SPR" },
    { .id = MT_CARC,        .native_type_id = DC_TYPE_PROTOTYPE_C,    .name = "CARC",          .sprite_name = "SPRITES/CARR.SPR" },
    { .id = MT_CARD,        .native_type_id = DC_TYPE_PROTOTYPE_D,    .name = "CARD",          .sprite_name = "SPRITES/CARR.SPR" },
    { .id = MT_TRANSMITTER, .native_type_id = DC_TYPE_TRANSMITTER,    .name = "Transmitter",   .sprite_name = "SPRITES/SCID.SPR" },
};

const mobjtype_t *actor_type_by_id(uint16_t type_id) {
    for (int i = 0; i < (int)(sizeof(DARK_COLONY_ACTOR_TYPES) / sizeof(DARK_COLONY_ACTOR_TYPES[0])); ++i) {
        if (DARK_COLONY_ACTOR_TYPES[i].id == type_id) return &DARK_COLONY_ACTOR_TYPES[i];
    }
    return NULL;
}

bool DC_LoadFont(const char *data_root, const char *name,
                 bitmapfont_t *font) {
    if (!data_root || !font) return false;
    memset(font, 0, sizeof(*font));
    char path[1024];
    M_PathJoin(path, sizeof(path), data_root, name);
    if (!DC_LoadSpriteImage(path, &font->sprite)) return false;
    /* Localized SPRs continue past ASCII, with the same font_offset as STORYE and SHUMANE. */
    const int font_offset = 31;
    font->glyph_limit = sizeof(font->glyph_index) / sizeof(font->glyph_index[0]);
    for (int i = 0; i < font->glyph_limit; ++i) font->glyph_index[i] = -1;
    int max_w = 0, max_h = 0;
    for (int ch = font_offset; ch < font->glyph_limit; ++ch) {
        int frame = ch - font_offset;
        if (frame >= font->sprite.numimages) break;
        font->glyph_index[ch] = frame;
        irect_t rect = font->sprite.cells[frame].rect;
        if (rect.w > max_w) max_w = rect.w;
        if (rect.h > max_h) max_h = rect.h;
    }
    font->draw_divisor = 1;
    font->native_origin = true;
    font->glyph_size = (isize2_t){max_w, max_h};
    font->line_h = font->glyph_size.h + 1;
    /* 0x424446: every glyph, including space, advances max width + 1. */
    memset(font->glyph_width, font->glyph_size.w + 1, sizeof(font->glyph_width));
    return true;
}

/* ── game identity (Doom-style externs) ─────────────────────────────────── */

const char *const g_game_id            = "dark-colony";
const char *const g_game_name          = "Dark Colony";
const char *const g_game_default_root  = "data/DCOLONY";
const char *const g_game_default_map   = "SCENARIO/HUMAN/HUMAN01.MAP";
const char *const g_game_default_sprite = "SPRITES/TROOPER1.SPR";
const int g_cell_w = 32;
const int g_cell_h = 32;
const uint16_t g_debug_enemy_type = MT_GREY;
static state_t runtime_states[NUM_DC_STATES];
static uint8_t direct_class[NUMMOBJTYPES];
static gameinfo_t runtime_info;

const gameinfo_t *gameinfo = &runtime_info;
const mobjtype_t *const actor_types =
    (const mobjtype_t *)DARK_COLONY_ACTOR_TYPES;
const int num_actor_types =
    (int)(sizeof(DARK_COLONY_ACTOR_TYPES) / sizeof(DARK_COLONY_ACTOR_TYPES[0]));

/* ── G_* / R_* interface ────────────────────────────────────────────────── */

static char requested_map[128];
static dc_skirmish_t requested_setup;

void DC_RequestSkirmish(const char *map, const dc_skirmish_t *setup) {
    snprintf(requested_map, sizeof(requested_map), "%s", M_FileName(map));
    requested_setup = *setup;
}

bool DC_TakeSkirmish(const char *map, dc_skirmish_t *setup) {
    bool matches = requested_map[0] && !strcasecmp(M_FileName(map), requested_map);
    if (matches) *setup = requested_setup;
    requested_map[0] = '\0';
    return matches;
}

// display the midpoint on the first of two presentation tics. The
// underlying positions and collision decisions stay on the world clock.
fixed3_t        DC_ViewPosition(const mobj_t *unit)                                   {
    fixed3_t position = unit->core.position;
    bool     ship     = unit->type_id == MT_DROPSHIP;
    bool     step     = unit->special.remaining && unit->special.remaining != DC_LOCAL_DETOUR;
    if (ship || step || unit->special.distance || unit->core.state_id == S_HYYK_BOUNCE || unit->core.state_id == S_MAKT_LOWER) {
        position.x -= unit->core.momentum.x / 2;
        position.y -= unit->core.momentum.y / 2;
        position.z -= unit->core.momentum.z / 2;
    }
    return position;
}

static fixed3_t draw_position(const mobj_t *unit)                                     {
    fixed3_t position = DC_ViewPosition(unit);
    // EXP draw_engine_sprite 0x44b55e truncates the horizontal
    // coordinate and projects (height - y - 1) >> 3 vertically.
    enum { PIXEL = FIXED_ONE / 32 };
    position.x &= -PIXEL;
    position.y  = (position.y & -PIXEL) + PIXEL;
    return position;
}

// EXP missile_do_damage 0x45ab18 never replaces orders with the
// attacker's coordinates. The next guard check uses the hit point
// loss to extend the search, even if the original shooter is gone.
static bool     can_retaliate(const mobj_t *unit)                                     {
    return !level.native_data && !unit->move_only;
}

static void     dc_draw_fog(app_t *app, const level_t *map, const tileset_t *tileset) {
    if (!tileset || !tileset->fog_rows) {
        R_DrawFog(app, map);
    }
}

/* weapon IDs are sparse and not in file order. Keep projectile damage
 * on its existing impact path, which already applies the class factor. */
void DC_ConfigureWeapon(mobjtype_t *actor, int id) {
    for (int i = 0; i < GAMESTAT_WEAPON_COUNT; ++i) {
        const DcGamestatWeapon *weapon = &dc_gamestat_weapons[i];
        if (weapon->id != id || weapon->range <= 0 || weapon->weapon_class < 0 || weapon->weapon_class >= GAMESTAT_MBULLET_ROWS) {
            continue;
        }
        actor->traits             |= MF_ATTACK;
        actor->attack.range        = FIXED_FROM_INT(weapon->range);
        actor->attack.damage       = weapon->damage;
        actor->attack.cooldown_ms  = weapon->rate_of_fire * WORLD_CLOCK_MS;
        direct_class[actor->id]    = weapon->weapon_class + 1;
        switch (actor->id) {
            case MT_TROOPER:
            case MT_GREY:
            case MT_HUMAN_COMMANDER:
            case MT_GRAY_COMMANDER:
                actor->attack.projectile_type = MT_INFANTRY_ROUND;
                break;
            case MT_REAPER:
            case MT_SY_DEMON:
            case MT_SCID:
                actor->attack.projectile_type = MT_MELEE_ROUND;
                break;
            case MT_CYBORG:
                actor->attack.projectile_type = MT_SARGE_ROUND;
                break;
            case MT_GORREM:
                actor->attack.projectile_type = MT_GORREM_ROUND;
                break;
            case MT_VATO:
            case MT_URUR:
                actor->attack.projectile_type = MT_UA_ROUND;
                break;
        }
        break;
    }
}

int  DC_DirectFactor(const mobj_t *attacker, const mobj_t *victim) {
    unsigned type  = attacker->type_id;
    unsigned armor = G_ArmorClass(victim);
    if (type >= NUMMOBJTYPES || !direct_class[type] || armor >= GAMESTAT_MBULLET_COLS) {
        return 256;
    }
    return dc_gamestat_mbullet.values[direct_class[type] - 1][armor] * 256 / 100;
}

/* EXP disconnect 0x429011 gives the lost slot to Krusty. Amounts
 * reserved in the sidebar have already been deducted in open-rts. */
static void handoff(int player) {
    for (int i = 0; i < DC_DEPEND_ROWS; ++i) {
        level.purchases[player][i].queued  += level.purchases[player][i].selected;
        level.purchases[player][i].selected = 0;
    }
}

void G_InitGame(void) {
    static bool initialized;
    gameinfo = &runtime_info;
    if (initialized) return;

    for (int i = 0; i < num_actor_types; ++i) {
        mobjtype_t *actor = &DARK_COLONY_ACTOR_TYPES[i];
        if (actor->native_type_id >= GAMESTAT_UNIT_COUNT || (actor->traits & MF_MISSILE)) {
            continue;
        }
        const int *row = dc_gamestat_units[actor->native_type_id].values;
        int        gun = row[GAMESTAT_UNIT_WEAPON0];
        if (actor->id < MT_HUMAN_COMMANDER) {
            if ((actor->traits & MF_ATTACK) && !actor->attack.projectile_type) {
                DC_ConfigureWeapon(actor, gun);
            }
            continue;
        }
        actor->damage_action = A_DC_Damage;
        actor->max_hp        = row[GAMESTAT_UNIT_HEALTH];
        actor->armor_class   = row[GAMESTAT_UNIT_FLY];
        actor->speed         = DC_SPEED(row[GAMESTAT_UNIT_SPEED]);
        actor->sight.day     = row[GAMESTAT_UNIT_OBS_DAY];
        actor->sight.night   = row[GAMESTAT_UNIT_OBS_NIGHT];
        actor->traits        = MF_RENDERABLE | (actor->id == MT_BEEK ? 0 : actor->id == MT_RESEARCH_SITE ? MF_NOBLOCKMAP : MF_SELECTABLE);
        if (actor->speed) {
            actor->traits |= MF_MOBILE;
        }
        if (actor->armor_class == DC_ARMOR_AIR || actor->id == MT_RSCHIV2) {
            actor->traits |= MF_FLY;
        }
        DC_ConfigureWeapon(actor, gun);
    }
    memcpy(runtime_states, states, sizeof(runtime_states));
    runtime_info                = game_info;
    runtime_info.states         = runtime_states;
    runtime_info.sound          = &dc_soundinfo;
    runtime_info.draw_fog       = dc_draw_fog;
    runtime_info.mobj_ticker    = DC_TickGuard;
    runtime_info.corpse_ticker  = DC_TickCorpse;
    runtime_info.active_goal    = DC_ActiveGoal;
    runtime_info.move_step      = DC_MoveStep;
    runtime_info.can_retaliate  = can_retaliate;
    runtime_info.can_target     = DC_CanTarget;
    runtime_info.target_visible = DC_TargetVisible;
    runtime_info.range_bonus    = DC_RangeBonus;
    runtime_info.within_range   = DC_WithinRange;
    runtime_info.draw_position  = draw_position;
    runtime_info.draw_angle     = DC_SpriteAngle;
    runtime_info.player_left    = handoff;
    DC_InitSight(&runtime_info);
    initialized = true;
}

bool G_DoLoadLevel(const char *path, level_t *out) {
    if (!load_dark_colony_map(path, out)) return false;
    char *canonical = realpath(DC_AssetPath(path), NULL);
    const char *map_path = canonical;
#if defined(__wasi__) && defined(ENOTCAPABLE)
    /* A read-only preopen can allow loading a map but deny the readlink
     * probes inside realpath. The save records an absolute guest filename,
     * never a host path. Reject relative and unnormalized names as before. */
    if (!canonical && errno == ENOTCAPABLE && path[0] == '/' &&
        !strstr(path, "//") && !strstr(path, "/./") && !strstr(path, "/../"))
        map_path = path;
#endif
    if (!map_path || strlen(map_path) >= sizeof(out->map_path)) {
        free(canonical);
        P_FreeLevel(out);
        return false;
    }
    strcpy(out->map_path, map_path);
    free(canonical);
    if (!DC_ConfigureCouncil(out->map_path, &runtime_info, DARK_COLONY_ACTOR_TYPES, num_actor_types)) {
        P_FreeLevel(out);
        return false;
    }
    runtime_info.cell_route     = DC_Zones(out) ? DC_PlanRoute : NULL;
    DC_InitAlliances(out);
    char root[1024];
    snprintf(root, sizeof(root), "%s", path);
    char *scenario = strchr(root, '/');
    while (scenario && strncasecmp(scenario, "/SCENARIO/", 10)) {
        scenario = strchr(scenario + 1, '/');
    }
    if (scenario) {
        if (scenario - root >= 4 && !strncasecmp(scenario - 4, "/EXP", 4)) {
            scenario -= 4;
        }
        *scenario = '\0';
        if (!DC_LoadAnimations(out, root)) {
            P_FreeLevel(out);
            return false;
        }
    }
    out->mission = load_mission(path);
    out->destroy_mission = destroy_mission;
    DC_BeginScript(out);
    return true;
}

bool W_LoadAssets(const char *root, const level_t *map, const char *sprite,
                  tileset_t *tileset, spritesheet_t *unit_sprite) {
    if (!load_render_tables(root, map->tileset_name)) {
        fprintf(stderr, "failed to load Dark Colony render tables for %s\n", map->tileset_name);
        return false;
    }
    char bts_path[1024];
    snprintf(bts_path, sizeof(bts_path), "%s/SCENARIO/%s.BTS", root, map->tileset_name);
    if (!load_dark_colony_tileset(bts_path, tileset)) return false;
    DC_TerrainLighting(tileset);

    char sprite_path[1024];
    uint32_t sprite_palette[256] = { 0 };
    if (sprite[0] == '/') {
        snprintf(sprite_path, sizeof(sprite_path), "%s", sprite);
    } else {
        M_PathJoin(sprite_path, sizeof(sprite_path), root, sprite);
    }
    if (!load_dark_colony_sprite(sprite_path, unit_sprite, sprite_palette)) {
        fprintf(stderr, "failed to load %s\n", sprite_path);
        R_FreeTileset(tileset);
        return false;
    }
    return true;
}

int P_LoadThings(const char *path) {
    (void)path;
    return load_dark_colony_initial_units();
}

bool R_InitSprites(const char *root, const level_t *map, mobj_t *const *mobjs,
                   int count, spritecache_t *cache) {
    return load_dark_colony_unit_sprites(root, map, mobjs, count, cache);
}

bool HU_LoadFont(const char *root, bitmapfont_t *font) {
    return DC_LoadFont(root, "INTRFACE/MFONTO7.SPR", font);
}

void G_MissionTicker(level_t *map, mobj_t *const *mobjs, int *count,
                     hudtext_t *hud, int dt_ms) {
    if (!map || !map->mission) return;
    update_mission(map, mobjs, count, hud, dt_ms);
    /* EXP 0x4234db evaluates exomoney before crediting this same turn. */
    int64_t clock  = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t before = ((int64_t)leveltime - 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    if (clock != before) {
        DC_TickIncome(clock);
    }
}

bool G_UpdateProduction(level_t *map, mobj_t *const *units, int *unit_count, int dt_ms) {
    return G_ModelUpdateProduction(map, units, unit_count, dt_ms);
}
