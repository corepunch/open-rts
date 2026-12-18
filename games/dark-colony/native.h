#ifndef OPEN_RTS_GAMES_DARK_COLONY_NATIVE_H
#define OPEN_RTS_GAMES_DARK_COLONY_NATIVE_H

/* SCN owners outside the player slots have distinct roles. EXP puts
 * creatures on side nine, while side eight holds research rewards. */
enum {
    DC_TEAM_SPAWNER  = -1,
    DC_TEAM_PLAYER   =  0,
    DC_PLAYER_COUNT  =  8,
    DC_TEAM_RESEARCH =  8,
    DC_TEAM_WILDLIFE =  9,
};

enum {
    DC_RACE_HUMAN = 0,
    DC_RACE_GRAY  = 1,
    DC_RACE_COUNT = 2,
};

/* the SCN reader and save validator also accept non-player teams */
enum { DC_SCN_MAX_TEAMS = 16 };

/* both factions use the same five city modules plus a defense tower */
enum {
    DC_CITY_CENTER       = 0,
    DC_CITY_BARRACKS     = 1,
    DC_CITY_FACTORY      = 2,
    DC_CITY_SCIENCE      = 3,
    DC_CITY_RESEARCH     = 4,
    DC_CITY_MODULE_COUNT = 5,
    DC_CITY_TOWER        = 5,
    DC_CITY_SLOT_COUNT   = 6,
};

/* each seat occupies the next lower bit in the sight and peace masks */
enum { DC_PLAYER_SIGHT = 0x40000000 };

enum {
    DC_CAPTURE_NONE   = 0,
    DC_CAPTURE_UNIT   = 1,
    DC_CAPTURE_CREDIT = 2,
};

enum {
    DC_AI_OFF     = 0,
    DC_AI_KRUSTY  = 3,
    DC_AI_GUARD   = 4,
};

/* IDs stored in the type byte of SCN, TRO and GAMESTAT. MT_* instead
 * indexes the engine's actor table and can represent several native IDs. */
enum {
    DC_TYPE_TROOPER             =   0,
    DC_TYPE_FIRESTORM           =   1,
    DC_TYPE_REAPER              =   2,
    DC_TYPE_BARRAGER            =   3,
    DC_TYPE_SARGE               =   4,
    DC_TYPE_OSPREY              =   5,
    DC_TYPE_EXPLOITER           =   6,
    DC_TYPE_GRAY                =   8,
    DC_TYPE_XENOWORT            =   9,
    DC_TYPE_SY_DEMON            =  10,
    DC_TYPE_ATRIL               =  11,
    DC_TYPE_GORREM              =  12,
    DC_TYPE_ORTU                =  13,
    DC_TYPE_BROZAAR             =  14,
    DC_TYPE_EXO_CENTER          =  16,
    DC_TYPE_BARRACKS            =  17,
    DC_TYPE_ROBOT_FACTORY       =  18,
    DC_TYPE_ROBOT_FACTORY_2     =  19,
    DC_TYPE_SCIENCE_POD         =  20,
    DC_TYPE_SCIENCE_POD_2       =  21,
    DC_TYPE_RESEARCH_BAY        =  22,
    DC_TYPE_SALY                =  23,
    DC_TYPE_AVII                =  24,
    DC_TYPE_RNAT                =  25,
    DC_TYPE_SPID                =  26,
    DC_TYPE_MIND_HIVE           =  28,
    DC_TYPE_WAR_FOLD            =  29,
    DC_TYPE_GENE_SAC            =  30,
    DC_TYPE_GENE_SAC_2          =  31,
    DC_TYPE_BREED_POD           =  32,
    DC_TYPE_BREED_POD_2         =  33,
    DC_TYPE_NEUR_HIVE           =  34,
    DC_TYPE_GRUB                =  36,
    DC_TYPE_RESEARCH_SITE       =  37,
    DC_TYPE_FIRESTORM_TOWER     =  41,
    DC_TYPE_XENOWORT_TOWER      =  42,
    DC_TYPE_SENTINEL            =  43,
    DC_TYPE_SLOM                =  44,
    DC_TYPE_HUMAN_MINE          =  45,
    DC_TYPE_GRAY_MINE           =  46,
    DC_TYPE_EXPLOITER_DEPLOYED  =  47,
    DC_TYPE_BROZAAR_DEPLOYED    =  48,
    DC_TYPE_MEDI_CRAFT          =  49,
    DC_TYPE_ZISP                =  50,
    DC_TYPE_LENS                =  63,
    DC_TYPE_MAKTOR              =  64,
    DC_TYPE_LUNATEK             =  65,
    DC_TYPE_HYYK                =  66,
    DC_TYPE_TEKTARA             =  67,
    DC_TYPE_TOXX                =  68,
    DC_TYPE_HUMAN_COMMANDER     =  69,
    DC_TYPE_HUMAN_COMMANDER_MAX =  72,
    DC_TYPE_GRAY_COMMANDER      =  73,
    DC_TYPE_GRAY_COMMANDER_MAX  =  76,
    DC_TYPE_SARGE_SIPHON        =  77,
    DC_TYPE_GORREM_SIPHON       =  78,
    DC_TYPE_GRND                =  79,
    DC_TYPE_AIRD                =  80,
    DC_TYPE_CITY_TOWER          =  81,
    DC_TYPE_SALA                =  82,
    DC_TYPE_CRYO                =  83,
    DC_TYPE_BEACON              =  84,
    DC_TYPE_FUEL                =  85,
    DC_TYPE_DISH                =  86,
    DC_TYPE_FETU                =  87,
    DC_TYPE_TORT                =  88,
    DC_TYPE_DROP_LINK           =  89,
    DC_TYPE_ENERGY_STORE        =  90,
    DC_TYPE_COM_TOWER           =  91,
    DC_TYPE_DROPSHIP            =  92,
    DC_TYPE_SIGHT               =  94,
    DC_TYPE_BEACON_OFF          =  95,
    DC_TYPE_WATCH               =  97,
    DC_TYPE_CAMERA              =  98,
    DC_TYPE_FUEL_DEPOT          = 100,
    DC_TYPE_DROA                = 103,
    DC_TYPE_SHRI                = 104,
    DC_TYPE_PORT                = 105,
    DC_TYPE_VATO                = 106,
    DC_TYPE_URUR                = 107,
    DC_TYPE_PIMP                = 108,
    DC_TYPE_SCID                = 109,
    DC_TYPE_SNAKE               = 110,
    DC_TYPE_HORN                = 111,
    DC_TYPE_PIMP_TOWER          = 112,
    DC_TYPE_PROTOTYPE_A         = 113,
    DC_TYPE_PROTOTYPE_B         = 114,
    DC_TYPE_PROTOTYPE_C         = 115,
    DC_TYPE_PROTOTYPE_D         = 116,
    DC_TYPE_TRANSMITTER         = 117,
    DC_TYPE_COUNCIL_COUNT       = 118,
    DC_TYPE_FIELD               = 255,
};

enum {
    DC_GUN_LENS            = 46,
    DC_GUN_NAPALM          = 50,
    DC_GUN_DISEASE         = 51,
    DC_GUN_DROP_TROOPERS   = 57,
    DC_GUN_DROP_REAPER     = 58,
    DC_GUN_DROP_BARRAGER   = 59,
    DC_GUN_ABDUCT_FOUR     = 60,
    DC_GUN_ABDUCT_SIX      = 63,
    DC_GUN_ABDUCT_EIGHT    = 64,
};

enum {
    /* button IDs in MAINE for the DEPEND rows */
    DC_UI_WARFOLD           =  41,
    DC_UI_BREEDPOD          =  42,
    DC_UI_GENESAC           =  43,
    DC_UI_NEURHIVE          =  44,
    DC_UI_BROZAAR           =  46,
    DC_UI_XENOWORT          =  47,
    DC_UI_GRAY              =  48,
    DC_UI_ORTU              =  49,
    DC_UI_SYDEMON           =  50,
    DC_UI_ATRIL             =  51,
    DC_UI_GORREM            =  52,
    DC_UI_GRAY_WEAPON       =  56,
    DC_UI_SY_DEMON_WEAPON   =  58,
    DC_UI_GRAY_ARMOR_2      =  68,
    DC_UI_SLOM              =  71,
    DC_UI_SY_DEMON_ARMOR    =  72,
    DC_UI_BARRACKS          =  80,
    DC_UI_SCIPOD            =  81,
    DC_UI_ROBOFTR           =  82,
    DC_UI_RSCHBAY           =  83,
    DC_UI_SCIPOD2           =  85,
    DC_UI_ROBOFTR2          =  86,
    DC_UI_EXPLOITER         =  87,
    DC_UI_FIRESTORM         =  88,
    DC_UI_TROOPER           =  89,
    DC_UI_SENTINEL          =  90,
    DC_UI_REAPER            =  91,
    DC_UI_OSPREY            =  92,
    DC_UI_BARRAGER          =  93,
    DC_UI_SARGE             =  94,
    DC_UI_PODUPGRADE        =  97,
    DC_UI_GENEUPGRADE       =  98,
    DC_UI_GRAY_ARMOR        =  99,
    DC_UI_GRAY_WEAPON_2     = 100,
    DC_UI_SY_DEMON_WEAPON_2 = 103,
    DC_UI_SY_DEMON_ARMOR_2  = 104,
    DC_UI_TROOPER_WEAPON    = 110,
    DC_UI_TROOPER_WEAPON_2  = 111,
    DC_UI_TROOPER_ARMOR     = 112,
    DC_UI_TROOPER_ARMOR_2   = 113,
    DC_UI_ZISP              = 134,
    DC_UI_MEDI_CRAFT        = 135,
    DC_UI_MIND_HIVE         = 205,
    DC_UI_EXO_CENTER        = 206,
};

enum {
    DC_ACTION_SECONDARY = 143,
    DC_ACTION_NAPALM    = 144,
    DC_ACTION_DISEASE   = 145,
    DC_ACTION_DROP      = 197,
    DC_ACTION_ABDUCT    = 198,
};

enum {
    DC_COLUMN_RECHARGE      = 24,
    DC_COLUMN_INSPIRATION   = 25,
    DC_COLUMN_RECIPIENTS    = 26,
    DC_COLUMN_PRIMARY       = 27,
    DC_COLUMN_SECONDARY     = 28,
    DC_COLUMN_SECONDARY_GUN = 29,
    DC_COLUMN_OTHER_RACE    = 30,
};

enum {
    DC_DEPEND_EXO_CENTER = 0,
    DC_DEPEND_RESEARCH   = 6,
    DC_DEPEND_MIND_HIVE  = 14,
    DC_DEPEND_NEUR_HIVE  = 20,
    DC_DEPEND_ROWS       = 110,
    DC_MAX_TROOPS        = 150,
    DC_COMMANDER_RANKS   = 4,
    DC_MAX_CHARGE        = 255,
    DC_INITIAL_CHARGE    = 64,
    DC_CHARGE_PERIOD     = 32,
    DC_EFFECT_PERIOD     = 16,
    DC_FAUNA_PERIOD      = 8,
    DC_VENT_DAMAGE       = 270,
    DC_INSPIRATION_COST  = 32,
    DC_RESEARCH_TICKS    = 450,
    DC_ARMOR_AIR         = 2,
    DC_ARMOR_EXTRACTOR   = 6,
    DC_ARMOR_IMMUNE      = 8,
    DC_BOOM_NAPALM       = 10,
    DC_BOOM_LENS         = 11,
    DC_BOOM_DISEASE      = 12,
};

#endif // OPEN_RTS_GAMES_DARK_COLONY_NATIVE_H
