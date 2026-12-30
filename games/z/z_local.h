#ifndef __Z_LOCAL__
#define __Z_LOCAL__

#include "engine.h"
#include "z.h"

enum {
    Z_WORLDS = 5,     /* desert, arctic, city, volcano, jungle */
    Z_NEUTRAL = 4,    /* Team of a territory nobody holds. */
    Z_MAX_TERRITORIES = 64,
    Z_MAX_FORTS = 4,
    Z_LEVELS = 51,    /* LEVELS.DAT entries */
    Z_LEVEL_BYTES = 240,
    Z_EXP_LEVELS = 97, /* Last installed WinZ map is 96. */
    Z_EXP_SLOTS = 160, /* LEVELS.EXP also reserves slots for editor maps. */
    Z_MAX_GROUPS = 12, /* Starting groups per level, LEVELS.DAT +0x55 */
    Z_MAX_PLACED = 26, /* CPUPLRnn.DAT +0x792, ZED.EXE 0x9d985. */
    Z_CLIFF_BLOCKS = 20, Z_CLIFF_BYTES = 138,
    Z_AI_TASKS = 240,
    Z_BRIDGES = 12,
    Z_NATIVE_HZ = 70,
    Z_BRIDGE_SCRIPTS = 8,
    Z_BRIDGE_REBUILD_FRAMES = 26,
};

typedef struct {
    irect_t bounds; /* Native pixel rectangle. */
    uint16_t initial_hp;
    uint16_t rebuild_ticks;
    bool vertical, cpu_rebuild;
} zbridge_t;

/* ZED.EXE turns a turret an eighth of a circle toward its target, then
 * waits three updates (0x58b7a); here it turns smoothly at that rate. */
#define Z_TURRET_TURN (ANG45 / 3u)

/* A group the computer starts with, CPUPLRnn.DAT +0x792. */
typedef struct {
    int group;
    ivec2_t at; /* Pixels, the first member's top-left. */
    uint8_t home; /* +7: initial destination territory + 1. */
} zplaced_t;

typedef struct {
    ivec2_t min, max; /* Cells, max exclusive. */
    int team;
    ivec2_t flag;     /* Cell; whoever reaches it takes the territory. */
    uint8_t options;  /* +0x18: bits 0 and 1 leave it without a flag. */
    uint8_t importance; /* CPUPLR territory +9. */
    uint8_t capture_hold; /* Remaining engine tics before another capture. */
} zterritory_t;

/* Native computer records at 0x18d388, with native pointers represented
 * by territory indices and stable mobj IDs. These own orders, not units. */
typedef struct {
    uint32_t unit, boarding, service, enemy, execute_at;
    fixed2_t order;
    int32_t strength;
    int16_t current, target, destination;
    int16_t home;     /* Group +0xc: where a donated reserve returns, or -1. */
    int8_t task;      /* +0x11: -1 idle, 0 march, 1 flag, 2 staged, 3 assault,
                       * 4 garrison, 5 vehicle, 7 building support, 8 return, 9 crane work,
                       * 6 building attack, 10 frontier, 11 vehicle repair. */
    uint8_t squad, flags, idle;
    uint8_t passes;   /* +0x12: heavy passes spent idle inside CPU land. */
    int8_t retry;
    bool pending;
    bool point;       /* The pending order is a coordinate attack (task 6, 0x9a9ae). */
} zaitask_t;

typedef struct {
    uint32_t attacker; /* Last unit to hit a building here. */
    uint16_t strength[4];
    uint16_t lockout; /* +0x16: frames left of the 510 set when its flag turns. */
    int32_t value;
    uint8_t owner, flags, known;
} zai_territory_t;

typedef struct {
    zaitask_t tasks[Z_AI_TASKS];
    zai_territory_t territories[Z_MAX_TERRITORIES];
    uint32_t clock, order_tail, stray_cursor;
    int last_tic, fraction, delay;
    int32_t total, mobile, imbalance;
    uint16_t seed;
    uint8_t intelligence, phase;
    bool initialized;
} zai_t;

typedef struct {
    uint16_t seed;
    uint8_t owner, frames[4];
} zrebuild_t;

/* What a level keeps of its native files after G_DoLoadLevel. */
typedef struct {
    char root[1024], dir[1024];
    char objects[16], buildings[16], robots[16]; /* LEVELS.DAT file names. */
    int number;                      /* LEVELS.DAT entry */
    bool expansion;                  /* WinZ start tables and map layout */
    int world;                       /* LEVELS.DAT +0x6e */
    uint8_t flag_players;            /* Native 0x103d7f, fixed at match start. */
    int production_speed;            /* CPUPLR +0x8a2, ZED.EXE 0x103d81. */
    int16_t debris_trig[2];          /* SINCOS.DAT, 0x6d3d3 / 0x6e26e. */
    struct { uint8_t intelligence, allocation, territory_weight; } computer;
    zai_t ai;
    zrebuild_t rebuild;
    uint8_t squad_cooldown[240];      /* Released group slots, native 0x11d567. */
    uint8_t groups[Z_MAX_GROUPS];    /* ROBOTS.DAT groups, 0xff ends */
    zplaced_t placed[Z_MAX_PLACED];
    int placed_count;
    zterritory_t territories[Z_MAX_TERRITORIES];
    int territory_count;
    ivec2_t forts[Z_MAX_FORTS];      /* Pixels; the first is drawn with its gate. */
    int fort_count;
    zbridge_t bridges[Z_BRIDGES];
    blob_t bridge_scripts[Z_BRIDGE_SCRIPTS];
    uint8_t terrain[Z_MAP_STRIDE * Z_MAP_STRIDE]; /* Attribute plane. */
    /* Immutable startup water list in descending map order (0x87354). */
    struct {
        uint16_t count;
        uint8_t rows[Z_MAP_STRIDE], cells[Z_MAP_STRIDE][Z_MAP_STRIDE / 8];
    } water;
    uint8_t ground[Z_MAP_STRIDE * Z_MAP_STRIDE], ground_attr[Z_MAP_STRIDE * Z_MAP_STRIDE];
    uint8_t cliffs[Z_CLIFF_BLOCKS * Z_CLIFF_BYTES + 1];
    blob_t rsc;                      /* SPRITES.RSC */
    blob_t roster;                   /* ROBOTS.DAT, including production requirements. */
    blob_t weights, square_roots, trig; /* MULT.DAT and WARDATA.PAC lookup tables. */
    uint16_t combat_seed;
    /* Display only. The native tracer alternates on visible draws. */
    struct { uint32_t id; bool phase; } laser[Z_BULLET_SLOTS];
} zmap_t;

bool Z_LoadLevel(const char *map_path, level_t *out);
bool Z_IsExpansionCatalog(const blob_t *levels);
extern const soundinfo_t z_soundinfo;
int Z_LoadThings(void);
int Z_TeamAt(const zmap_t *map, ivec2_t pixel);
/* Give a thing to team 0..3, or Z_NEUTRAL for nobody (owner 7). */
void Z_SetTeam(mobj_t *mo, int team);
void Z_FortTerritory(mobj_t *fort, int team);
/* Centre of a unit of weapon type `t` whose first picture's top-left is
 * at `pixel`; false for a bad type. */
bool Z_UnitCentre(const zmap_t *map, int t, ivec2_t pixel, fixed2_t *centre);
/* Weapon type of a unit's mobj type, or -1. */
int Z_UnitType(const mobj_t *mo);
int Z_UnitAccuracy(int type);
ivec2_t Z_BlastAnchor(const mobj_t *mo);
fixed_t Z_LevelSpeed(int level);
void Z_BodyDamaged(mobj_t *mo, int old_hp);
void Z_RepairBody(mobj_t *mo);
/* p_damage.c: retail unit health keeps a unit alive at exactly zero. */
int Z_NativeHp(const mobj_t *mo);
void Z_SetNativeHp(mobj_t *mo, int hp);
void Z_NativeDamage(mobj_t *target, mobj_t *source, int damage);
bool Z_EjectCrew(mobj_t *vehicle);
int Z_GroupType(const zmap_t *map, int group, int member);
int Z_GroupRobot(const zmap_t *map, int group, int member);
int Z_GroupFormation(const zmap_t *map, int group);
uint8_t Z_AllocateSquad(int team);
void Z_SquadCooldownTick(void);
void A_ZBoxBlast(mobj_t *effect);
bool Z_IsRobot(int t);
bool Z_IsClassOneUnit(int t);
bool Z_CanCarryGrenades(int t);
/* Size of a SPRITES.RSC picture; false for a bad index or file. */
bool Z_SpriteSize(const zmap_t *map, int index, isize2_t *size);
ivec2_t Z_BuildingOrigin(const mobj_t *building);
bool Z_LoadAssets(const char *root, const level_t *map, tileset_t *tileset,
                  spritesheet_t *unit_sprite);
bool Z_InitSprites(const level_t *map, spritecache_t *cache);
/* UI-owned SPRITES.RSC images in native index order; -1 leaves a blank cell. */
bool Z_LoadUISprites(const char *root, const int *indices, int count, spritesheet_t *out);

/* p_capture.c: flags, vehicles and grenades, run once a tic. */
void Z_Ticker(void);
void Z_DetourTicker(void);
bool Z_CrateEligible(const mobj_t *unit, const mobj_t *target);
void Z_DetourCancel(mobj_t *unit);
void Z_DetourCaptured(mobj_t *unit, mobj_t *flag);
bool Z_DetourBoard(mobj_t *unit, mobj_t *target);
void Z_RebuildTicker(void);
bool Z_RouteCommand(int player, const ticcmd_t *cmd, mobj_t *const *units, int count);
void Z_RouteTick(mobj_t *unit);
void Z_RouteProduced(mobj_t *unit, const mobj_t *producer);
void Z_SquadLeave(mobj_t *unit);
ivec2_t Z_FormationOffset(int shape, int slot, int direction);
mobj_t *Z_SquadLeader(mobj_t *unit);
mobj_t *Z_FormationLeader(mobj_t *unit);
void Z_SquadTick(mobj_t *unit);
void Z_SquadOrder(mobj_t *leader, bool active);
void Z_SquadEjected(mobj_t **units, int count);
void Z_BuildingDestroyed(mobj_t *building);
bool Z_StartBuildingRebuild(mobj_t *building);
bool Z_RebuildSlotAvailable(void);
bool Z_BoardOrder(mobj_t *const *units, int count, mobj_t *target);
bool Z_CanTarget(const mobj_t *attacker, const mobj_t *victim);
fixed_t Z_AttackRangeBonus(const mobj_t *attacker, const weapondef_t *weapon);
void Z_MobjTicker(mobj_t *mo);
void A_PyroFlame(mobj_t *mo);
void A_PyroRecover(mobj_t *mo);
void A_ZToss(mobj_t *mo);
/* p_point.c: the robot coordinate attack (ZED.EXE command 5, target 0x0d80). */
bool Z_PointCanAttack(const mobj_t *unit);
bool Z_PointVehicle(const mobj_t *unit);
bool Z_APCGroundActive(const mobj_t *apc);
void Z_APCGroundOrder(mobj_t *apc, ivec2_t point);
bool Z_PointAttackable(ivec2_t point);
bool Z_PyroPointActive(const mobj_t *unit);
bool Z_PyroAim(const mobj_t *unit, ivec2_t *aim);
mobj_t *Z_PointBuilding(ivec2_t point, bool destroyed);
const mobj_t *Z_PointBridge(ivec2_t point);
bool Z_PointInRange(const mobj_t *unit, ivec2_t point);
bool Z_PointMoveDone(const mobj_t *unit, ivec2_t point);
bool Z_PointActive(const mobj_t *unit);
bool Z_PointOrdering(const mobj_t *unit);
bool Z_PointReach(const mobj_t *unit, ivec2_t point);
bool Z_PointPhaseValid(const mobj_t *unit);
bool Z_PointAttackOrder(mobj_t *leader, ivec2_t point);
int Z_SquadGrenades(const mobj_t *unit);
void Z_PointCancel(mobj_t *unit);
void Z_PointGetUp(mobj_t *unit);
void Z_PointTick(mobj_t *unit);
void Z_PointToss(mobj_t *unit);
/* p_capture.c: the projectiles a coordinate attack launches. */
bool Z_ThrowAtPoint(mobj_t *attacker, ivec2_t point);
bool Z_ShellAtPoint(mobj_t *attacker, ivec2_t point);
void Z_ServiceTick(mobj_t *unit);
bool Z_ServiceOrder(mobj_t *unit, const mobj_t *target, fixed2_t goal);
bool Z_ServiceApproach(const mobj_t *unit, const mobj_t *target, fixed2_t *goal);
mobj_t *Z_ServiceTarget(uint32_t id);
bool Z_RepairVehicle(const mobj_t *unit);
void Z_CancelService(mobj_t *unit);
void Z_BridgeDamage(mobj_t *bridge);
void Z_RebuildBridge(mobj_t *bridge);
void Z_BridgeTick(mobj_t *bridge);
void Z_BridgeEffectTick(mobj_t *effect);
void A_ZBridgeRebuilt(mobj_t *effect);
void A_ZBuildingRebuilt(mobj_t *effect);
int Z_BridgeTerritory(const zmap_t *map, const mobj_t *bridge);
bool Z_BridgeOrder(const ticcmd_t *cmd, mobj_t *const *units, int count);

/* Crossings of a native clock during this simulation tic. */
static inline int Z_NativeSteps(int64_t tick, int hz) {
    return (int)((tick + 1) * hz / RTS_TICRATE - tick * hz / RTS_TICRATE);
}
bool Z_Attack(mobj_t *attacker, const weapondef_t *weapon, mobj_t *target);
/* APC scanner (0x1ea5c) and command 12 (0x1eb04) share the flame flight path. */
bool Z_LaunchFlame(mobj_t *attacker, ivec2_t start, ivec2_t aim);
bool Z_FireFlameFrom(mobj_t *attacker, mobj_t *target, const ivec2_t *port);
bool Z_APCGroundCapable(const mobj_t *apc);
bool Z_AutonomousAPC(const mobj_t *apc);
bool Z_APCGroundFire(mobj_t *apc);
bool Z_APCFireReady(const mobj_t *apc);
bool Z_APCScannerPyro(mobj_t *apc);
void Z_APCAdvancePhases(mobj_t *apc);
void A_ZBlastImpact(mobj_t *missile);
void Z_RunProjectiles(void);
void Z_BulletStep(mobj_t *bullet);
enum { Z_LASER_FRAME = 1364 };
bool Z_DrawEffect(const level_t *map, const mobj_t *effect, const spritecache_t *cache, ivec2_t center);
void Z_GrenadeStep(mobj_t *grenade);
void Z_AdvanceGroundFire(mobj_t *fire, uint32_t native_end);
void A_ZBlastHit(mobj_t *missile);
/* 0x7911a copies nine lists of at most 32 units. The
 * index is scratch shared by the independent contact and flight passes. */
typedef struct zunitbins_s zunitbins_t;
typedef struct {
    const zunitbins_t *bins;
    int origin;
    uint8_t neighbor, index;
} zunitscan_t;
const zunitbins_t *Z_IndexUnitBins(void);
zunitscan_t Z_NearbyUnits(const zunitbins_t *bins, ivec2_t at);
mobj_t *Z_NextNearby(zunitscan_t *scan);
/* p_knock.c: vehicles knock down or run over opposing robots (0x58679);
 * a knocked robot lies while a vehicle is near, then gets up (0x61f43). */
void Z_KnockdownTicker(void);
bool Z_Knocked(const mobj_t *mo);
/* p_detour.c: terrain heights, the rays that test them, and the nine bins
 * each native search direction (0x1047ca) covers. */
int Z_TerrainHeight(const zmap_t *map, int x, int y);
bool Z_UnitLineClear(const zmap_t *map, const mobj_t *a, const mobj_t *b);
bool Z_PyroLineClear(const zmap_t *map, ivec2_t origin, ivec2_t point, bool building);
extern const int16_t z_sectors[8][9];
bool Z_InScanSector(int direction, ivec2_t delta);
int Z_HitDamage(const mobj_t *attacker, const weapondef_t *weapon, mobj_t *target, int damage, int divisor);
/* p_fort.c: a fort takes no harm; it falls to a unit that gets inside. */
void Z_FortUnharmed(mobj_t *fort);
/* Cell at the middle of a fort's entrance, where a unit takes it. */
bool Z_FortEntrance(const mobj_t *fort, fixed2_t *at);
/* p_alert.c: an idle unit takes its squad's enemy or one close by. */
void Z_Alert(mobj_t *unit);
uint16_t Z_NextRandom(uint16_t *seed);
bool Z_LeadGate(int accuracy, unsigned roll);
bool Z_RollLead(int accuracy, uint16_t *seed);
ivec2_t Z_LeadAim(const uint8_t *roots, ivec2_t source, ivec2_t aim, int target_speed, int facing, int shot_speed);
void Z_AdvancePattern(mobj_t *unit, int speed_level, int steps);
bool Z_ValidPattern(unsigned level, unsigned cursor);
ivec2_t Z_PatternAim(const uint8_t *roots, ivec2_t source, ivec2_t aim, int level, int cursor, int facing, int shot_speed);
int Z_FreeObjectSlot(void);
extern const uint8_t z_object_flags[];
void Z_InitUnitPhase(mobj_t *unit);
int Z_AIEstimate(int value, int intelligence);
int Z_AIUnitValue(const mobj_t *unit);
int Z_AIEmptyValue(const mobj_t *unit);
ivec2_t Z_AITopLeft(const mobj_t *unit);
int Z_AITerritory(const zmap_t *map, fixed2_t at);
void Z_AIFortFollowup(zmap_t *map, int territory);
void Z_AIFlagRunners(zmap_t *map, int team, int territory, bool rejoin);
void Z_AIFlagCaptured(zmap_t *map, int territory);
uint32_t Z_AIReserveValue(const zai_t *ai, int territory);
uint32_t Z_AIRank(int value, ivec2_t from, ivec2_t to, const uint8_t *roots);
int Z_AIMobileBudget(int total, int imbalance, int home_human, int home_computer, int allocation);

/* p_prod.c: what forts and factories make (products.inc). */
int Z_ProductId(int type); /* Catalog ui_id of a unit's mobj type. */
bool Z_Producer(const mobj_t *mo);
int Z_ProductsFor(const mobj_t *producer, const StaticProductDefinition **out, int max);
const StaticProductDefinition *Z_ProductInProduction(const mobj_t *producer);
const StaticProductDefinition *Z_AIProduct(const mobj_t *producer);
bool Z_GunReady(const mobj_t *producer);
const StaticProductDefinition *Z_StoredGun(const mobj_t *producer, int index);
int Z_ProductTimeMs(const mobj_t *producer, const StaticProductDefinition *product);
bool Z_PlaceGun(mobj_t *producer, int type, ivec2_t cell);
bool Z_GunPosition(const mobj_t *producer, int type, ivec2_t cell, fixed3_t *out);
bool Z_AIGunPosition(const mobj_t *producer, int type, ivec2_t cell, fixed3_t *out);
bool Z_PlaceAIGun(mobj_t *producer, int type, ivec2_t cell);
void Z_AIPlaceGun(mobj_t *producer);
/* Flags a team holds (Z_NEUTRAL: nobody's), and all of them. */
int Z_TerritoriesHeld(int team, int *total);
int Z_ProductionRate(const mobj_t *producer, int held, int total);

/* w_panel.c: the 640x480 panel art from SHEADFX.PAC. `pieces` is
 * NSNEWPAN.DAT (the panel, labels, buttons, digits and bars), `heads` the
 * robot faces SHEADBI0..4.DAT and `backs` SHEADBAK.DAT, the scenery behind
 * a face. Pictures are one byte a pixel in the world palette. */
enum { Z_FACES = 5 };
typedef struct {
    spritesheet_t pieces, backs, heads[Z_FACES], window;
    spritesheet_t small_backs, small_heads[Z_FACES]; /* HEADFX production portraits. */
} zpanel_t;
/* SPRITES.RSC: product labels 787..808, preview background 1889, then
 * the building window and its small font, 4694..4816. */
enum { Z_UI_LABEL = 0, Z_UI_BACKGROUND = 22, Z_UI_WINDOW = 23, Z_UI_FIRST = 4694 };
bool Z_LoadPanelSprites(const char *root, spritesheet_t *out);
bool Z_LoadPanel(const char *root, zpanel_t *out);
void Z_FreePanel(zpanel_t *panel);
/* Give every sheet the world's palette. */
void Z_PanelPalette(zpanel_t *panel, const uint32_t palette[256]);

/* Build the destructible cliffs into the planes, as a level start does. */
void Z_StampCliffs(uint8_t *tiles, uint8_t *attrs, const uint8_t *blocks, int world);
void Z_RebuildCliffs(level_t *level);
void Z_StampObjectTerrain(mobj_t *object, int type, ivec2_t origin);
void Z_RestoreObjectTerrain(mobj_t *object, ivec2_t origin);
void Z_StampFlagTerrain(ivec2_t cell);
void Z_StampHouseTerrain(void);
ivec2_t Z_ObjectOrigin(const mobj_t *object);
bool Z_HouseOrigin(const mobj_t *house, ivec2_t *origin);

/* One borrowed view for a native pass. Actor state lives on the thinkers. */
typedef struct {
    mobj_t *slots[Z_AMBIENT_SLOTS];
    ivec2_t houses[50];
    int end, house_count;
    bool has_bursts;
    mobj_t **particles; /* Borrowed, function-local view during burst advance. */
    int particle_end;
    uint8_t particle_used[Z_PARTICLE_SLOTS / 8];
    bool particle_used_ready;
} zambientview_t;
int Z_PopulateAmbient(void);
bool Z_ValidInhabitant(const mobj_t *actor);
int Z_WaterWorld(int kind);
void Z_IndexAmbient(zambientview_t *view, mobj_t *actor);
void Z_AmbientStep(zambientview_t *view);
void Z_WaterEvent(zambientview_t *view);
void Z_StartAmbientBurst(zambientview_t *view, ivec2_t origin, int sprite);
enum { Z_FRAGMENT_CHIP, Z_FRAGMENT_SOIL, Z_FRAGMENT_DROP, Z_FRAGMENT_SPLASH, Z_FRAGMENT_FOAM };
void Z_BulletFragment(zambientview_t *view, ivec2_t at);
void Z_BlastFragments(zambientview_t *view, ivec2_t origin);
bool Z_ValidFragment(const mobj_t *actor);
int Z_SplashWorld(const zdebris_t *d);
void Z_AdvanceAmbientBursts(zambientview_t *view);
bool Z_ValidAmbientBurst(const mobj_t *actor);
bool Z_BurstSpriteValid(int sprite);
bool Z_HitAmbient(zambientview_t *view, ivec2_t centre, bool bullet);
void Z_AmbientLanding(zambientview_t *view, ivec2_t at);
bool Z_FlagAvailable(const zmap_t *map, const zterritory_t *territory);
int Z_LoadCliffs(void);
mobj_t *Z_CliffAt(ivec2_t cell);
void Z_CliffDamage(mobj_t *cliff);
bool Z_CliffOrder(const ticcmd_t *cmd, mobj_t *const *units, int count);
bool Z_CliffWeapon(const mobj_t *unit);
bool Z_Enterable(const mobj_t *mo);
/* World sprite of a building type, or -1. */
int Z_BuildingSprite(int native, int world);

#endif
