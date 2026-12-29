#ifndef OPEN_RTS_GAMES_DARK_COLONY_DC_LOCAL_H
#define OPEN_RTS_GAMES_DARK_COLONY_DC_LOCAL_H

#include "dark-colony.h"

/* a pickup carries an existing actor ID in the payload count word */
enum { DC_PICKUP = -1, DC_PICKUP_GROUP = 3 };

enum { DC_MEDAL_COUNT = 6 };

enum {
    DC_ANIM_NONE, DC_ANIM_STAND, DC_ANIM_MOVE, DC_ANIM_DEPLOY,
    DC_ANIM_FIRE, DC_ANIM_FIRE_A, DC_ANIM_FIRE_B, DC_ANIM_FIRE_C,
    DC_ANIM_DIE, DC_ANIM_DIE_A, DC_ANIM_DIE_B, DC_ANIM_DIE_C,
    DC_ANIM_BURN, DC_ANIM_SCORCH, DC_ANIM_FUNK, DC_ANIM_COUNT
};

enum { DC_ANIM_LOOP, DC_ANIM_ONCE, DC_ANIM_OFF, DC_ANIM_HOLD };

enum { DC_GROUP_EFFECT, DC_GROUP_STAND, DC_GROUP_MOVE, DC_GROUP_ATTACK, DC_GROUP_DEATH, DC_GROUP_DEPLOY, DC_GROUP_BUILD };

enum { DC_OVERLAY_NONE, DC_OVERLAY_REAR, DC_OVERLAY_FRONT };

enum { DC_LAUNCH_POINTS = 8 };

typedef struct {
    ivec2_t offset;
    int     delay;
} dc_launch_t;

bool     DC_LoadAnimations(level_t *map, const char *root);
void     DC_FreeAnimations(level_t *map);
void     DC_StartConstruction(mobj_t *unit, const mobj_t *previous);
void     DC_TickConstruction(int64_t clock);
void     DC_ReleaseUnits(void);
void     DC_SetAnimation(mobj_t *unit, int sequence, int mode);
int      DC_CityAnimation(const mobj_t *building);
int      DC_FireAnimation(mobj_t *unit, dc_launch_t shots[DC_LAUNCH_POINTS]);
bool     DC_TickCorpse(mobj_t *unit, bool start);
void     DC_AdvanceAnimation(mobj_t *unit);
void     A_DC_ProjectileFrame(mobj_t *unit);
void     DC_ShowAnimation(mobj_t *unit);
angle_t  DC_SpriteAngle(const mobj_t *unit);
fixed3_t DC_ViewPosition(const mobj_t *unit);
void     DC_Inspect(const mobj_t *unit);
void     DC_PointAt(const app_t *app, mobj_t *const *units, int count, const spritecache_t *cache);
bool     DC_Highlighted(const mobj_t *unit);
void     DC_HealEffect(mobj_t *target, unsigned healer);
int      DC_OverlayFrame(const mobj_t *unit, int *sprite, int *frame);

enum { DC_HISTORY_SIZE = 16, DC_READ = 255, DC_BLINK = 1 };

typedef struct {
    uint8_t id;
    uint8_t color;
    uint8_t style;
    uint8_t seconds;
} dc_notice_t;

typedef struct {
    uint32_t    start;
    uint8_t     count;
    uint8_t     cursor;
    dc_notice_t items[DC_HISTORY_SIZE];
} dc_history_t;

dc_history_t *DC_History(void);
const char   *DC_Message(uint32_t now, int step, int *palette);

typedef struct {
    uint32_t kills;
    uint16_t experience;
    uint8_t  rank;
    uint8_t  medals;
    uint32_t reserved; /* previous campaign controller selector */
} dc_career_t;

/* EXP init_kai and ai_compute_zones. The PTH belongs to the loaded
 * map. Only per-owner observations and orders travel through a save. */
enum {
    DC_ZONES         = 256,
    DC_ROUTE_BYTES   = DC_ZONES * DC_ZONES,
    DC_LINKS         = 31,
    DC_ATTACK_GROUPS = 2,
    DC_GUARD_GROUPS  = 16,
    DC_AI_CLASSES    = 9,
};

typedef struct {
    blob_t              file;
    struct dc_search_s *search;

    uint8_t x[DC_ZONES];
    uint8_t y[DC_ZONES];
    uint8_t links[DC_ZONES];
    uint8_t neighbors[DC_ZONES][DC_LINKS];
    uint8_t distance[DC_PLAYER_COUNT][DC_ZONES];
} dc_zones_t;

typedef struct {
    uint32_t id;
    uint8_t  x, y, type, team;
} dc_contact_t;

typedef struct {
    uint32_t id;
    uint8_t  task, group, order, joined;
    uint8_t  x, y, stopped, slot;
} dc_member_t;

enum { DC_CAPTURE, DC_DEFEND, DC_ATTACK, DC_SCOUT, DC_TASKS };
enum { DC_ADVANCE, DC_REGROUP, DC_CHOOSE, DC_STATION };
enum { DC_SEARCH = 4, DC_BOMB_RUN, DC_BOMBING };

typedef struct {
    uint8_t zone, destination, status;
} dc_group_t;

typedef struct {
    dc_contact_t contacts[MAX_OBJECTS];
    dc_member_t  members[DC_MAX_TROOPS];
    dc_group_t   attack[DC_ATTACK_GROUPS];
    dc_group_t   defense[DC_GUARD_GROUPS];
    uint16_t     sightings;
    uint16_t     count;
} dc_army_t;

typedef struct {
    uint32_t threshold;
    uint8_t  next[DC_ATTACK_GROUPS][DC_ZONES];
} dc_routes_t;

typedef struct {
    int     force;
    int     flying;
    int     air;
    uint8_t team;
    uint8_t air_team;
    uint8_t flying_team;
    uint8_t unarmed;
    bool    conflict;
} dc_influence_t;

uint8_t           DC_ZoneAt(const dc_zones_t *zones, const level_t *map, ivec2_t cell);
int               DC_ZoneDistance(const dc_zones_t *zones, int start, int end);
int               DC_RouteThreat(const dc_zones_t *zones, const dc_influence_t *intel, int owner, int start, int end, const uint8_t *next);
bool              DC_Detour(const dc_zones_t *zones, const dc_influence_t *intel, int owner, int start, int end, int strength, uint8_t *next);
dc_routes_t      *DC_Routes(level_t *map, int owner);
int               DC_ArmyStrength(const int *counts);
void              DC_ObserveZones(const dc_zones_t *zones, dc_influence_t *intel, dc_army_t *army, int owner, mobj_t *const *units, int count);
void              DC_BuildZones(dc_zones_t *zones, const level_t *map, const ivec2_t *starts);
const dc_zones_t *DC_Zones(const level_t *map);
enum { DC_OVH_WIDTH = 96, DC_OVH_HEIGHT = 84, DC_OVH_PLANE = DC_OVH_WIDTH * DC_OVH_HEIGHT };
const uint8_t *DC_Overview(const level_t *map);
dc_army_t        *DC_Army(level_t *map, int owner);
void              DC_ArmyChanged(level_t *map, int owner);
void              DC_KrustyTurn(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count);
void              DC_KrustyPurchase(AiContext *ctx, level_t *map, int owner, const int *roster_only);

void           DC_TerrainLighting(tileset_t *tileset);
const uint8_t *DC_SpriteColors(unsigned team);
int            DC_TeamColor(unsigned team);
void           DC_InitSight(gameinfo_t *game);
void           DC_FreeLighting(void);
unsigned       DC_RunTriggers(int64_t clock);
void           DC_ApplyAlliances(level_t *map);
void           DC_NextCareer(const char *map, dc_career_t career);
dc_career_t    DC_Debrief(bool victory, int scene);
int            DC_CommanderType(int team, int type);
const uint8_t *DC_ArmyWeights(const level_t *map, int owner);
int            DC_CouncilWeapon(unsigned type);
int            DC_CouncilGunSound(unsigned type);
enum { DC_XTR_ERUPT = 1, DC_XTR_CAPTURE = 3, DC_XTR_REWARD = 4 };
void           DC_PlayExtra(int row);
bool           DC_InitialDependency(int team, int row);
bool           DC_BasePosition(int team, fixed3_t *out);
mobj_t        *DC_MissileHit(const mobj_t *shot);
irect_t        DC_OccupiedBounds(const mobj_t *unit);
bool           DC_InitPaths(dc_zones_t *zones, size_t count);
bool           DC_PlanRoute(const level_t *map, mobj_t *unit, fixed2_t goal);
bool           DC_NextStep(mobj_t *unit, ivec2_t *cell);
enum { DC_PUSH_GATE = 8 };
void           DC_RequestPush(mobj_t *unit, int direction);
bool           DC_Yield(mobj_t *unit, bool armed);
int            DC_TurnSpeed(unsigned type);
int            DC_Exposure(unsigned type);
bool           DC_CanIdleTurn(unsigned type);
fixed2_t       DC_ActiveGoal(const mobj_t *unit);
void           DC_TakeGoal(mobj_t *unit, fixed2_t goal);
bool           DC_MoveStep(mobj_t *unit, fixed2_t goal, bool final, bool *travel);
bool           DC_FindClearSpot(ivec2_t origin, bool airborne, ivec2_t *out);
bool           DC_ExitReserved(ivec2_t cell, bool airborne);
bool           DC_ArmSecondary(mobj_t *unit, unsigned button, ivec2_t cell);
void           DC_TickWildlife(bool first);
bool           DC_StartArtifact(mobj_t *unit);
bool           DC_ArmingArtifact(const mobj_t *unit);
void           A_DC_Artifact(mobj_t *unit);
void           DC_TickArtifact(mobj_t *unit);
ivec2_t        DC_Direction(uint8_t heading);
uint8_t        DC_Heading(int x, int y);
bool           DC_Pivot(mobj_t *unit, uint8_t goal, int speed);
static inline bool DC_IsSiphon(const mobj_t *unit) {
    return unit->native_type_id == DC_TYPE_SARGE_SIPHON || unit->native_type_id == DC_TYPE_GORREM_SIPHON;
}

static inline bool DC_ExtractorFolding(const mobj_t *unit) {
    return (unit->traits & MF_HARVESTER) && unit->anim.sequence == DC_ANIM_STAND && unit->anim.mode == DC_ANIM_ONCE;
}

static inline bool DC_IsDeploying(const mobj_t *unit) {
    return unit->info && unit->info->deploy.type && unit->core.state_id == unit->info->deploy.state;
}

bool           DC_CanLook(const mobj_t *unit);
bool           DC_TargetVisible(const mobj_t *unit, const mobj_t *target);
fixed_t        DC_RangeBonus(const mobj_t *unit, const weapondef_t *weapon);
bool           DC_WithinRange(const mobj_t *unit, const mobj_t *target, fixed_t range);
mobj_t        *DC_Acquire(const mobj_t *unit, int radius);
bool           DC_CanTarget(const mobj_t *unit, const mobj_t *target);
void           DC_TickGuard(mobj_t *unit);
void           DC_TickBlood(mobj_t *unit);
bool           DC_IsBuildingShip(const mobj_t *ship);
void           DC_TickShipState(mobj_t *ship);
void           DC_BuildShip(const mobj_t *unit, int slot, bool depart);
int            DC_ModuleSlot(int actor_id);
int            DC_SeatAI(const level_t *map, int owner);
bool           DC_DynamicSlot(const mobj_t *unit);
bool           DC_IsEffect(const mobj_t *unit);
bool           DC_TroopLimitReached(int owner);
void           DC_UnhandledType(const char *source, int type, ivec2_t cell);
uint16_t       DC_ActorType(const mobj_t *unit, int type);
uint16_t       DC_ScenarioActor(int type, int race);
void           DC_BeginScript(level_t *map);
void           DC_AssignTeam(mobj_t *unit, int team);
mobj_t        *DC_StoreArtifact(ivec2_t cell, int type);
mobj_t        *DC_SpawnReinforcement(int team, int gx, int gy, int type);

#endif // OPEN_RTS_GAMES_DARK_COLONY_DC_LOCAL_H
