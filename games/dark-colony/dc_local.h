#ifndef OPEN_RTS_GAMES_DARK_COLONY_DC_LOCAL_H
#define OPEN_RTS_GAMES_DARK_COLONY_DC_LOCAL_H

#include "engine.h"

/* a pickup carries an existing actor ID in the payload count word */
enum { DC_PICKUP = -1, DC_PICKUP_GROUP = 3 };

enum { DC_MEDAL_COUNT = 6 };

typedef struct {
    uint32_t kills;
    uint16_t experience;
    uint8_t  rank;
    uint8_t  medals;
    uint32_t krusty;
} dc_career_t;

bool           DC_KrustyEconomy(const level_t *map);
bool           DC_AiPlan(const level_t *map, int owner, int difficulty, AiPlan *out);
void           DC_NextCareer(const char *map, dc_career_t career);
dc_career_t    DC_Debrief(bool victory, int scene);
int            DC_CommanderType(int team, int type);
const uint8_t *DC_ArmyWeights(const level_t *map, int owner);
int            DC_CouncilGunSound(unsigned type);
bool           DC_InitialDependency(int team, int row);
bool           DC_BasePosition(int team, fixed3_t *out);
bool           DC_ArmSecondary(mobj_t *unit, unsigned button, ivec2_t cell);
void           DC_TickField(mobj_t *field);
void           DC_TickWildlife(bool first);
bool           DC_StartArtifact(mobj_t *unit);
void           A_DC_Artifact(mobj_t *unit);
void           DC_TickArtifact(mobj_t *unit);
ivec2_t        DC_Direction(uint8_t heading);
bool           DC_TroopLimitReached(int owner);
uint16_t       DC_ScenarioActor(int type, int race);
void           DC_BeginScript(level_t *map);
void           DC_AssignTeam(mobj_t *unit, int team);
mobj_t        *DC_StoreArtifact(ivec2_t cell, int type);
mobj_t        *DC_SpawnReinforcement(int team, int gx, int gy, int type);

#endif // OPEN_RTS_GAMES_DARK_COLONY_DC_LOCAL_H
