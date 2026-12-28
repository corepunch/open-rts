#include "engine.h"
#include "kknd.h"
#include "info.h"
#include <stdlib.h>

#define SPR(idx) "LEVELS/640/SPRITES.LVL|" #idx ".mobd"

/* UNITS.CFG: speed (px/s) and range (px) over 32-pixel cells, reloads in
   1/60 s, tspeed in quarter turns per second, damage by victim class. */
#define KK_CELLS(px) ((fixed_t)((px) * (FIXED_ONE / 32)))
#define KK_MS(sixtieths) ((sixtieths) * 1000 / 60)
#define KK_TURN(tspeed) (ANG90 / RTS_TICRATE * (tspeed))
#define KK_ATTACK(px, reload, i, v, b) \
    { .range = KK_CELLS(px), .damage = (i), .versus = { (i), (v), (b) }, \
      .cooldown_ms = KK_MS(reload) }
/* Turrets fire volleys: reload between shots, reload2 after each volley. */
#define KK_VOLLEY(px, reload, reload2, volley, i, v, b) \
    { .range = KK_CELLS(px), .damage = (i), .versus = { (i), (v), (b) }, \
      .cooldown_ms = KK_MS(reload), .shots = (volley), .reload_ms = KK_MS(reload2) }
enum { KK_ARMOR_INFANTRY, KK_ARMOR_VEHICLE, KK_ARMOR_STRUCTURE };

static const mobjtype_t ACTOR_TYPES[] = {
    /* === Survivor Infantry === */
    { .id = MT_SURV_RIFLEMAN, .name = "Rifleman",
      .sprite_name = SPR(34),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 400,
      .attack = KK_ATTACK(96, 60, 40, 30, 15),
    },
    { .id = MT_SURV_FLAMER, .name = "Flamer",
      .sprite_name = SPR(25),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 400,
      .attack = KK_ATTACK(80, 120, 15, 15, 18),
    },
    { .id = MT_SURV_SWAT, .name = "SWAT",
      .sprite_name = SPR(76),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 500,
      .attack = KK_ATTACK(128, 60, 70, 55, 30),
    },
    { .id = MT_SURV_SAPPER, .name = "Sapper",
      .sprite_name = SPR(63),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 500,
      .attack = KK_ATTACK(96, 120, 90, 150, 120),
    },
    { .id = MT_SURV_SABOTEUR, .name = "Saboteur",
      .sprite_name = SPR(62),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(64), .max_hp = 600,
      .attack = KK_ATTACK(96, 120, 40, 30, 15),
    },
    { .id = MT_SURV_TECHNICIAN, .name = "Technician",
      .sprite_name = SPR(78),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(64), .max_hp = 500,
    },
    { .id = MT_SURV_RPG_LAUNCHER, .name = "RPG Launcher",
      .sprite_name = SPR(59),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 400,
      .attack = KK_ATTACK(160, 150, 80, 130, 90),
    },
    { .id = MT_SURV_SNIPER, .name = "Sniper",
      .sprite_name = SPR(71),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(64), .max_hp = 600,
      .attack = KK_ATTACK(224, 90, 250, 90, 50),
    },
    /* === Survivor Vehicles === */
    { .id = MT_SURV_DIRT_BIKE, .name = "Dirt Bike",
      .sprite_name = SPR(7),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(80), .turn_step = KK_TURN(3), .max_hp = 500,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_ATTACK(128, 60, 40, 30, 15),
    },
    { .id = MT_SURV_4X4_PICKUP, .name = "4x4 Pickup",
      .sprite_name = SPR(54),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(70), .turn_step = KK_TURN(3), .max_hp = 800,
      /* The gun on the bed (w_spr.c); UNITS.CFG has no turret tspeed, so
       * it turns twice as fast as the truck, authored. */
      .turret = {.sprite_name = "UNIT_SURV_PICKUP_GUN", .turn_step = KK_TURN(6), .frame = 0, .fire_frame = 1},
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(128, 45, 60, 10, 40, 30, 15),
    },
    { .id = MT_SURV_ATV, .name = "All-Terrain Vehicle",
      .sprite_name = SPR(1),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(60), .turn_step = KK_TURN(3), .max_hp = 1200,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(160, 30, 90, 10, 40, 30, 15),
    },
    { .id = MT_SURV_ATV_FLAMETHROWER, .name = "Flame ATV",
      .sprite_name = SPR(24),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(55), .turn_step = KK_TURN(3), .max_hp = 1200,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(96, 120, 120, 1, 15, 15, 18),
    },
    { .id = MT_SURV_ANACONDA_TANK, .name = "Anaconda Tank",
      .sprite_name = SPR(77),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(45), .turn_step = KK_TURN(3), .max_hp = 1600,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(192, 105, 105, 1, 100, 200, 100),
    },
    { .id = MT_SURV_BARRAGE_CRAFT, .name = "Barrage Craft",
      .sprite_name = SPR(2),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(3), .max_hp = 1800,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(240, 20, 420, 6, 150, 170, 120),
    },
    { .id = MT_SURV_AUTOCANNON_TANK, .name = "Autocannon Tank",
      .sprite_name = SPR(11),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(3), .max_hp = 1700,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(224, 5, 5, 1, 40, 30, 15),
    },
    /* === Survivor Harvesters === */
    /* Deploys into a drill rig through the Drill Rig product (see p_prod.c). */
    { .id = MT_SURV_MOBILE_DERRICK, .name = "Mobile Derrick",
      .deploy = {.type = MT_SURV_DRILLRIG},
      .sprite_name = SPR(65),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(3), .max_hp = 4000,
      .armor_class = KK_ARMOR_VEHICLE,
    },
    { .id = MT_SURV_OIL_TANKER, .name = "Oil Tanker",
      .sprite_name = SPR(73),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_HARVESTER,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(3), .max_hp = 3000,
      .armor_class = KK_ARMOR_VEHICLE,
      .harvest = { .resources = { { .capacity = KK_TANKER_CAPACITY, .interval_ms = KK_LOAD_MS } } },
    },
    { .id = MT_SURV_MOBILE_OUTPOST, .name = "Mobile Outpost",
      .deploy = {.type = MT_SURV_OUTPOST},
      .sprite_name = SPR(53),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = KK_CELLS(20), .turn_step = KK_TURN(2), .max_hp = 6000,
      .armor_class = KK_ARMOR_VEHICLE,
    },
    /* === Survivor Buildings === */
    /* A drill rig opens the authored oil patch beneath it. */
    { .id = MT_SURV_DRILLRIG, .name = "Drill Rig",
      .footprint = {5, 5}, .foundation = "=======x===xxx===x=======",
      .sprite_name = SPR(75),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_RESOURCE_SOURCE,
      .max_hp = 4000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_SURV_POWER_STATION, .name = "Power Station",
      .footprint = {4, 3}, .foundation = "xxxxxxxx====",
      .sprite_name = SPR(74),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_RESOURCE_BASE,
      .max_hp = 4000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_SURV_OUTPOST, .name = "Outpost",
      .footprint = {4, 3}, .foundation = "=xx=xxx=====",
      .sprite_name = SPR(52),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 6000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_SURV_MACHINE_SHOP, .name = "Machine Shop",
      .footprint = {4, 4}, .foundation = "xxxxxxxx========",
      .sprite_name = SPR(37),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 4000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_SURV_REPAIR_BAY, .name = "Repair Bay",
      .footprint = {4, 4}, .foundation = "xxxxxxxx========",
      .sprite_name = SPR(56),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 3000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_SURV_RESEARCH_LAB, .name = "Research Lab",
      .footprint = {4, 3}, .foundation = "=xx=xxx=====",
      .sprite_name = SPR(57),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 3000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    /* === Survivor Towers === */
    { .id = MT_SURV_GUARD_TOWER, .name = "Guard Tower",
      .footprint = {2, 2}, .foundation = "xx==",
      .sprite_name = SPR(67),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK,
      .max_hp = 1200, .armor_class = KK_ARMOR_STRUCTURE,
      .attack = KK_VOLLEY(192, 15, 90, 10, 40, 30, 15),
    },
    { .id = MT_SURV_MISSILE_BATTERY, .name = "Missile Battery",
      .footprint = {2, 2}, .foundation = "xx==",
      .sprite_name = SPR(44),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK,
      .max_hp = 1800, .armor_class = KK_ARMOR_STRUCTURE,
      .attack = KK_VOLLEY(256, 30, 120, 3, 150, 150, 100),
    },
    { .id = MT_SURV_CANNON_TOWER, .name = "Cannon Tower",
      .footprint = {2, 2}, .foundation = "xx==",
      .sprite_name = SPR(12),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK,
      .max_hp = 2400, .armor_class = KK_ARMOR_STRUCTURE,
      .attack = KK_VOLLEY(256, 10, 125, 2, 80, 150, 80),
    },
    /* === Survivor Aircraft === */
    { .id = MT_SURV_BOMBER, .name = "Bomber",
      .sprite_name = SPR(83),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_FLY | MF_ATTACK,
      .speed = KK_CELLS(120), .turn_step = KK_TURN(1), .max_hp = 1500,
      .armor_class = KK_ARMOR_VEHICLE,
      /* UNITS.CFG has no bomber range or reload; these remain engine values. */
      .attack = { .range = FIXED_FROM_INT(3), .damage = 2000, .versus = { 2000, 2900, 1500 },
                  .cooldown_ms = 3000 },
    },
    /* === Mutant Infantry === */
    { .id = MT_MUTE_BERSERKER, .name = "Berserker",
      .sprite_name = SPR(5),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 320,
      .attack = KK_ATTACK(96, 60, 40, 30, 15),
    },
    { .id = MT_MUTE_PYROMANIAC, .name = "Pyromaniac",
      .sprite_name = SPR(55),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 400,
      .attack = KK_ATTACK(80, 120, 15, 15, 18),
    },
    { .id = MT_MUTE_SHOTGUNNER, .name = "Shotgunner",
      .sprite_name = SPR(68),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 500,
      .attack = KK_ATTACK(128, 90, 70, 55, 30),
    },
    { .id = MT_MUTE_RIOTER, .name = "Rioter",
      .sprite_name = SPR(58),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 500,
      .attack = KK_ATTACK(96, 120, 90, 150, 120),
    },
    { .id = MT_MUTE_VANDAL, .name = "Vandal",
      .sprite_name = SPR(81),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(64), .max_hp = 600,
      .attack = KK_ATTACK(96, 120, 40, 30, 15),
    },
    { .id = MT_MUTE_MEKANIK, .name = "Mekanik",
      .sprite_name = SPR(41),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(64), .max_hp = 500,
    },
    { .id = MT_MUTE_BAZOOKA, .name = "Bazooka",
      .sprite_name = SPR(60),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 400,
      .attack = KK_ATTACK(160, 150, 80, 130, 90),
    },
    { .id = MT_MUTE_CRAZY_HARRY, .name = "Crazy Harry",
      .sprite_name = SPR(31),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(64), .max_hp = 500,
      .attack = KK_ATTACK(192, 30, 250, 90, 50),
    },
    /* === Mutant Vehicles === */
    { .id = MT_MUTE_DIRE_WOLF, .name = "Dire Wolf",
      .sprite_name = SPR(19),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(75), .turn_step = KK_TURN(16), .max_hp = 600,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_ATTACK(128, 60, 40, 30, 15),
    },
    { .id = MT_MUTE_BIKE_SIDECAR, .name = "Bike and Sidecar",
      .sprite_name = SPR(70),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(70), .turn_step = KK_TURN(3), .max_hp = 700,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(128, 45, 60, 10, 40, 30, 15),
    },
    { .id = MT_MUTE_MONSTER_TRUCK, .name = "Monster Truck",
      .sprite_name = SPR(47),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(55), .turn_step = KK_TURN(3), .max_hp = 1000,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(160, 30, 90, 10, 40, 30, 15),
    },
    { .id = MT_MUTE_GIANT_SCORPION, .name = "Giant Scorpion",
      .sprite_name = SPR(64),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(45), .turn_step = KK_TURN(3), .max_hp = 1000,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_ATTACK(160, 120, 50, 100, 70),
    },
    { .id = MT_MUTE_WAR_MASTADONT, .name = "War Mastodon",
      .sprite_name = SPR(38),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(3), .max_hp = 1600,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(192, 10, 160, 4, 25, 50, 25),
    },
    { .id = MT_MUTE_GIANT_BEETLE, .name = "Giant Beetle",
      .sprite_name = SPR(4),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(3), .max_hp = 1200,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_ATTACK(192, 150, 50, 60, 40),
    },
    { .id = MT_MUTE_MISSILE_CRAB, .name = "Missile Crab",
      .sprite_name = SPR(16),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_ATTACK,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(3), .max_hp = 1800,
      .armor_class = KK_ARMOR_VEHICLE,
      .attack = KK_VOLLEY(256, 30, 90, 2, 100, 180, 120),
    },
    /* === Mutant Harvesters === */
    { .id = MT_MUTE_MOBILE_DERRICK, .name = "Mutant Mobile Derrick",
      .deploy = {.type = MT_MUTE_DRILLRIG},
      .sprite_name = SPR(39),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = KK_CELLS(30), .turn_step = KK_TURN(3), .max_hp = 4000,
      .armor_class = KK_ARMOR_VEHICLE,
    },
    { .id = MT_MUTE_OIL_TANKER, .name = "Mutant Oil Tanker",
      .sprite_name = SPR(48),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_HARVESTER,
      .speed = KK_CELLS(35), .turn_step = KK_TURN(3), .max_hp = 3000,
      .armor_class = KK_ARMOR_VEHICLE,
      .harvest = { .resources = { { .capacity = KK_TANKER_CAPACITY, .interval_ms = KK_LOAD_MS } } },
    },
    { .id = MT_MUTE_CLANHALL_WAGON, .name = "Clanhall Wagon",
      .deploy = {.type = MT_MUTE_CLANHALL},
      .sprite_name = SPR(14),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE,
      .speed = KK_CELLS(20), .turn_step = KK_TURN(2), .max_hp = 6000,
      .armor_class = KK_ARMOR_VEHICLE,
    },
    /* === Mutant Buildings === */
    { .id = MT_MUTE_DRILLRIG, .name = "Mutant Drill Rig",
      .footprint = {5, 5}, .foundation = "=======x===xxx===x=======",
      .sprite_name = SPR(50),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_RESOURCE_SOURCE,
      .max_hp = 4000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_MUTE_POWER_STATION, .name = "Mutant Power Station",
      .footprint = {4, 3}, .foundation = "xxxxxxx=====",
      .sprite_name = SPR(49),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_RESOURCE_BASE,
      .max_hp = 4000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_MUTE_CLANHALL, .name = "Clan Hall",
      .footprint = {5, 4}, .foundation = "=xxx=" "xxxx=" "xxxx=" "=====",
      .sprite_name = SPR(13),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 6000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_MUTE_BLACKSMITH, .name = "Blacksmith",
      .footprint = {5, 3}, .foundation = "xxxxx==========",
      .sprite_name = SPR(8),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 3200, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_MUTE_BEAST_ENCLOSURE, .name = "Beast Enclosure",
      .footprint = {5, 4}, .foundation = "=xxx=xxxxx==========",
      .sprite_name = SPR(3),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 3200, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_MUTE_MENAGERIE, .name = "Menagerie",
      .footprint = {4, 4}, .foundation = "=xx=xxx=========",
      .sprite_name = SPR(42),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 3000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    { .id = MT_MUTE_ALCHEMY_HALL, .name = "Alchemy Hall",
      .footprint = {3, 2}, .foundation = "xxx===",
      .sprite_name = SPR(0),
      .traits = MF_SELECTABLE | MF_RENDERABLE,
      .max_hp = 3000, .armor_class = KK_ARMOR_STRUCTURE,
    },
    /* === Mutant Towers === */
    { .id = MT_MUTE_MACHINEGUN_NEST, .name = "Machinegun Nest",
      .footprint = {2, 2}, .foundation = "xx==",
      .sprite_name = SPR(43),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK,
      .max_hp = 1200, .armor_class = KK_ARMOR_STRUCTURE,
      .attack = KK_VOLLEY(192, 15, 90, 10, 40, 30, 15),
    },
    { .id = MT_MUTE_GRAPESHOT_TOWER, .name = "Grapeshot Tower",
      .footprint = {2, 2}, .foundation = "xx==",
      .sprite_name = SPR(29),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK,
      .max_hp = 1800, .armor_class = KK_ARMOR_STRUCTURE,
      .attack = KK_VOLLEY(256, 0, 120, 10, 20, 17, 12),
    },
    { .id = MT_MUTE_ROTARY_CANNON, .name = "Rotary Cannon",
      .footprint = {2, 2}, .foundation = "xx==",
      .sprite_name = SPR(61),
      .traits = MF_SELECTABLE | MF_RENDERABLE | MF_ATTACK,
      .max_hp = 2500, .armor_class = KK_ARMOR_STRUCTURE,
      .attack = KK_VOLLEY(260, 6, 10, 10, 40, 30, 15),
    },
    /* === Mutant Aircraft === */
    { .id = MT_MUTE_WASP, .name = "Wasp",
      .sprite_name = SPR(82),
      .traits = MF_SELECTABLE | MF_MOBILE | MF_RENDERABLE | MF_FLY | MF_ATTACK,
      .speed = KK_CELLS(120), .turn_step = KK_TURN(1), .max_hp = 1500,
      .armor_class = KK_ARMOR_VEHICLE,
      /* UNITS.CFG has no wasp range or reload; these remain engine values. */
      .attack = { .range = FIXED_FROM_INT(3), .damage = 2000, .versus = { 2000, 2900, 1500 },
                  .cooldown_ms = 3000 },
    },
};


/* The sidebar: time and money over the world, and the list of what the
 * selected building makes. */
enum { HUD_SIDEBAR, HUD_STATUS, HUD_MONEY, HUD_TECH, HUD_PRODUCTS, HUD_PAGE, NUMHUD };
static void hud_refresh(menu_t *menu);
static menuitem_t hud_items[NUMHUD] = {
    [HUD_SIDEBAR] = {.visible = true, .rect = {480, 0, 160, 480},
                     .fill = 0xff000000u, .border = 0xff686860u},
    [HUD_STATUS] = {.visible = true, .rect = {230, 0, 180, 28}, .fill = 0xff000000u,
                    .border = 0xffffffffu, .ownerdraw = HU_DrawClock},
    [HUD_MONEY] = {.visible = true, .rect = {400, 3, 0, 22}, .ink = 0xffffffffu,
                   .align = MALIGN_HCENTER, .ownerdraw = HU_DrawCounter},
    /* A line over the world: no height, so it takes no clicks. */
    [HUD_TECH] = {.visible = true, .rect = {230, 36, 400, 0}, .ink = 0xffffffffu},
    [HUD_PRODUCTS] = {.kind = MI_LIST, .visible = true, .enabled = true, .rect = {480, 32, 160, 416},
                      .row_height = 32, .value = -1, .fill = 0xff0c1216u,
                      .routine = HU_ProductList, .ownerdraw = HU_DrawProducts,
                      .drawtarget = HU_DrawProductPlacement},
    [HUD_PAGE] = {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {480, 448, 160, 32},
                  .fill = 0xff0c1216u, .link = HUD_PRODUCTS, .routine = HU_ProductPage,
                  .ownerdraw = HU_DrawProductPage},
};
static menu_t hud = {.items = hud_items, .numitems = NUMHUD, .itemOn = -1, .refresh = hud_refresh};

/* ── game identity (Doom-style externs) ─────────────────────────────────── */

const char *const g_game_id            = "kknd";
const char *const g_game_name          = "KKnD";
const char *const g_game_default_root  = "data/KKND";
const char *const g_game_default_map   = "LEVELS/640/SURV_01.LVL";
const char *const g_game_default_sprite = "LEVELS/640/SPRITES.LVL|Infantry.mobd";
const int g_cell_w = 32;
const int g_cell_h = 32;
const uint16_t g_debug_enemy_type = MT_MUTE_BERSERKER;
const gameinfo_t *gameinfo = &game_info;
const mobjtype_t *const actor_types = ACTOR_TYPES;
const int num_actor_types =
    (int)(sizeof(ACTOR_TYPES) / sizeof(ACTOR_TYPES[0]));

/* ── G_* / R_* interface ────────────────────────────────────────────────── */

void G_InitGame(void) {
    /* info.c is generated. Keep platform sound hooks outside the generator. */
    extern const soundinfo_t kk_soundinfo;
    static gameinfo_t runtime;
    runtime = game_info;
    runtime.sound = &kk_soundinfo;
    gameinfo = &runtime;
}

bool G_DoLoadLevel(const char *path, level_t *out) {
    return load_kknd_map(path, out);
}

bool W_LoadAssets(const char *root, const level_t *map, const char *sprite,
                  tileset_t *tileset, spritesheet_t *unit_sprite) {
    return load_assets(root, map, sprite, tileset, unit_sprite);
}

static uint16_t kknd_unit_type(const char *name) {
    for (int i = 1; i < NUMMOBJTYPES; ++i)
        if (cplc_names[i] && strcasecmp(cplc_names[i], name) == 0)
            return (uint16_t)i;
    return 0;
}

static uint16_t kknd_player_native_team(const char *path) {
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    return strncasecmp(name, "MUTE_", 5) == 0 ? 2 : 1;
}

/* Open-rts two-player rule for the CD's MLTI layouts (no authored armies).
 * The dummy positions are map data. The farthest pair and the escort are
 * our deterministic lobby setup. See docs/KKND_CD.md. */
static int match_forces(const char *path, const KkndMapUnit *objects, int count, const int *races) {
    const char *name = M_FileName(path);
    if ((!races && (!netgame || !doomcom || doomcom->numplayers != 2)) || strlen(name) != 11 ||
        strncmp(name, "MLTI_", 5) || strcmp(name + 7, ".LVL") ||
        !((name[5] == '0' && name[6] >= '1' && name[6] <= '9') || (name[5] == '1' && name[6] == '0'))) return 0;
    int first = 0;
    while (first < count && strcmp(objects[first].name, "UNIT_DUMMY")) ++first;
    const KkndMapUnit *candidates = objects + first;
    int starts = count - first;
    for (int i = 0; i < starts; ++i) {
        ivec2_t cell = fixed2_cell(candidates[i].position);
        if (!L_Contains(&level, cell.x, cell.y)) return 0;
    }
    int picked[2] = {0, 0};
    int64_t distance = 0;
    for (int i = 0; i < starts; ++i) for (int j = i + 1; j < starts; ++j) {
        int64_t d = fixed2_distance_squared64(candidates[i].position, candidates[j].position);
        if (d > distance) { distance = d; picked[0] = i; picked[1] = j; }
    }
    if (!distance) return 0;
    int spawned = 0;
    for (int player = 0; player < 2; ++player) {
        int faction = races ? races[player] : M_NetPlayerRace(player);
        if (faction < 0) faction = player;
        int base = faction ? MT_MUTE_CLANHALL_WAGON : MT_SURV_MOBILE_OUTPOST;
        int troop = faction ? MT_MUTE_BERSERKER : MT_SURV_RIFLEMAN;
        ivec2_t at = fixed2_cell(candidates[picked[player]].position);
        /* Leave the whole deployed footprint clear. A wagon cannot
         * unfold while a member of its own escort occupies a base cell. */
        const mobjtype_t *building = P_ActorType(faction ? MT_MUTE_CLANHALL : MT_SURV_OUTPOST);
        if (!building) return 0;
        isize2_t size = building->footprint;
        ivec2_t corner = fixed2_footprint_corner(fixed2_cell_center(at), size);
        int row = at.y < level.height / 2 ? corner.y + size.h : corner.y - 1;
        for (int i = 0; i <= 5; ++i) {
            ivec2_t cell = at;
            if (i) {
                cell.x += i - 3;
                cell.y = row;
            }
            if (!L_Contains(&level, cell.x, cell.y)) continue;
            mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), i ? troop : base);
            if (!unit) continue;
            unit->owner = unit->team = player;
            unit->allegiance = player ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER;
            ++spawned;
        }
    }
    return spawned;
}

uint32_t G_SaveLayout(void) { return 3; } /* Stored oil rates now count one draw per loading update. */

/* Preplaced rigs snap to the nearest oil patch within ten cells, using
 * Manhattan distance (OpenKKND oilspot_list_407090). */
static void attach_initial_rig(mobj_t *rig) {
    fixed2_t at = fixed3_xy(rig->core.position);
    resourcevent_t *best = NULL;
    int64_t distance = FIXED_FROM_INT(10);
    for (int i = 0; i < level.resource_vent_count; ++i) {
        resourcevent_t *site = &level.resource_vents[i];
        if (!site->fixed_site || site->source_id) continue;
        int64_t d = llabs((int64_t)at.x - site->attachment.x) +
                    llabs((int64_t)at.y - site->attachment.y);
        if (d < distance) {
            distance = d;
            best = site;
        }
    }
    if (best) {
        rig->core.position = fixed3_from_fixed2(best->attachment, 0);
        best->source_id = rig->id;
        best->active = best->amount > 0;
    }
}

int P_LoadThings(const char *path) {
    int races[2];
    bool skirmish = M_TakeSkirmish(path, &level, races);
    KkndMapUnit native[128];
    int native_count = load_kknd_map_units(path, native,
                                           (int)(sizeof(native) / sizeof(native[0])));
    if (native_count <= 0) return 0;

    uint16_t player_team = kknd_player_native_team(path);
    int64_t player_sum_x = 0, player_sum_y = 0;
    int player_count = 0;
    int count = 0;
    for (int i = 0; i < native_count; ++i) {
        uint16_t type = kknd_unit_type(native[i].name);
        if (type == 0) continue;
        mobj_t *unit = P_SpawnMobj(fixed3_zero(), type);
        if (!unit) continue;
        bool player = native[i].native_team == player_team;
        unit->core.position = fixed3_from_fixed2(native[i].position, 0);
        if (type == MT_SURV_DRILLRIG || type == MT_MUTE_DRILLRIG) attach_initial_rig(unit);
        unit->owner = player ? 0 : 1;
        unit->team = unit->owner;
        unit->allegiance = player ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
        if (player) {
            player_sum_x += native[i].position.x;
            player_sum_y += native[i].position.y;
            player_count++;
        }
        count++;
    }

    if (!count) count = match_forces(path, native, native_count, skirmish ? races : NULL);
    if (player_count > 0) {
        level.has_camera = true;
        level.camera = fvec2_from_fixed2((fixed2_t){ (fixed_t)(player_sum_x / player_count),
                                                       (fixed_t)(player_sum_y / player_count) });
    }
    level.player_resources[0][0] = 5000;
    level.player_resources[1][0] = 5000;
    return count;
}

bool HU_LoadFont(const char *root, bitmapfont_t *font) {
    (void)root; (void)font;
    return false;
}

void  G_MissionTicker(level_t *map, mobj_t *const *mobjs, int *count,
                      hudtext_t *hud, int dt_ms) {
    (void)map; (void)mobjs; (void)count;
    (void)hud; (void)dt_ms;
}

/* The selected building's research: its level, and the lab working on it. */
static void hud_refresh(menu_t *menu) {
    HU_RefreshProducts(menu);
    char *text = hud_items[HUD_TECH].text;
    text[0] = '\0';
    for (int i = 0; i < hudview.unit_count; ++i) {
        const mobj_t *u = hudview.units[i];
        if (u->owner != consoleplayer || !P_MobjIsSelected(u) || u->remove || u->hp <= 0) continue;
        if (!KK_NextTechLevel(u) && !u->research.level) continue;
        snprintf(text, sizeof(hud_items[HUD_TECH].text), "TECH LEVEL %d", u->research.level);
        for (int j = 0; j < hudview.unit_count; ++j) {
            const mobj_t *lab = hudview.units[j];
            if (lab->remove || lab->hp <= 0 || lab->research.target != u->id) continue;
            snprintf(text, sizeof(hud_items[HUD_TECH].text), "TECH %d - RESEARCH %d%% - %d OIL LEFT",
                u->research.level,
                100*(lab->research.total_time-lab->research.remaining_time)/lab->research.total_time,
                lab->research.remaining_cost);
            break;
        }
        break;
    }
}

menu_t *G_InitHUD(app_t *app, const char *data_root) {
    HU_InitProducts(&hud, data_root);
    hud.app = app;
    return &hud;
}

void G_ShutdownHUD(void) {
    hudview = (hudview_t){0};
}

bool G_UpdateProduction(level_t *map, mobj_t *const *units, int *unit_count, int dt_ms) {
    (void)map; (void)units; (void)unit_count;
    return G_ProductionTicker(dt_ms);
}

irect_t G_WorldViewport(const app_t *app) {
    return (irect_t){0, 0, 480 * app->win.w / 640, app->win.h};
}
