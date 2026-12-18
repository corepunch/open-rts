#ifndef OPEN_RTS_INCLUDE_WARCRAFT_2_H
#define OPEN_RTS_INCLUDE_WARCRAFT_2_H

#define TILE_W 32
#define TILE_H 32

bool W2_HarvestOrder(mobj_t *unit, fixed2_t goal);
bool W2_ReturnGoods(mobj_t *unit);
bool W2_TickHarvest(mobj_t *unit);
void W2_WorkerPose(mobj_t *unit);
void W2_InterruptHarvest(mobj_t *unit);
int W2_ProductLumber(const StaticProductDefinition *product);
int W2_ProductOil(const StaticProductDefinition *product);
bool W2_CancelProduction(mobj_t *producer);
int W2_ResourceIncome(int owner, int resource);
int W2_WorkRate(int owner);

/* Research and hall upgrades (games/warcraft-2/p_prod.c). */
typedef struct {
    const char *label;
    int icon;           /* Icon of the level being researched (Wargus icons.lua). */
    int time, gold, lumber, oil;
    bool armor;         /* raises armor or the unit's applicable damage component */
    int tier, bonus;
    uint16_t maker;     /* The building that researches it. */
    uint16_t units[9];  /* Types it applies to, including native heroes. */
} w2_upgrade_t;
const w2_upgrade_t *W2_Upgrade(int id);
int W2_UpgradeLevel(int owner, const w2_upgrade_t *upgrade);
void W2_ApplyUpgrade(int owner, int id);
bool W2_HasResearch(int owner, int id);
void W2_UpgradeUnit(mobj_t *unit);
uint16_t W2_TrainedType(int owner, uint16_t type); /* An archer is a ranger after its research. */
fixed_t W2_AttackRange(const mobj_t *unit);
int     W2_SightRange(const mobj_t *unit);
int     W2_StepWait(const mobj_t *unit, const w2_step_t *step);
void    W2_RestoreQueueClock(production_t *queue);
typedef enum { W2_SPELL_NONE, W2_SPELL_VISION, W2_SPELL_HEAL, W2_SPELL_EXORCISM,
    W2_SPELL_EYE, W2_SPELL_BLOODLUST, W2_SPELL_RUNES, W2_SPELL_FIREBALL,
    W2_SPELL_SLOW, W2_SPELL_FLAME_SHIELD, W2_SPELL_INVISIBILITY, W2_SPELL_POLYMORPH,
    W2_SPELL_BLIZZARD, W2_SPELL_DEATH_COIL, W2_SPELL_HASTE, W2_SPELL_RAISE_DEAD,
    W2_SPELL_WHIRLWIND, W2_SPELL_UNHOLY_ARMOR, W2_SPELL_DECAY, W2_SPELL_DEMOLISH,
    W2_SPELL_COUNT } w2_spell_id_t;
enum { W2_BUFF_BLOODLUST, W2_BUFF_HASTE, W2_BUFF_SLOW, W2_BUFF_INVISIBLE, W2_BUFF_ARMOR, W2_BUFF_COUNT };
typedef struct {
    const char *label;
    int mana, range, icon, research;
    bool unit_target, repeat;
} w2_spell_t;
extern const w2_spell_t w2_spells[W2_SPELL_COUNT];
bool W2_CanCast(const mobj_t *unit, w2_spell_id_t spell);
bool W2_CastOrder(mobj_t *unit, w2_spell_id_t spell, mobj_t *target, fixed3_t position);
void A_W2_Cast(mobj_t *unit);
void W2_TickSpells(mobj_t *unit);
bool W2_VisibleTo(const mobj_t *unit, int owner);
bool W2_TransformUnit(mobj_t *unit, uint16_t type);
void W2_EnsureUnitSprite(int pud); /* HUD: load art for a type that appeared mid-game. */

/* Construction (games/warcraft-2/p_build.c). A worker walks to a clear
 * footprint, pays on arrival, steps inside, and the structure rises through
 * the Wargus stages over its build time; the builder steps out when done. */
enum { W2_BUILD_NONE = 0, W2_BUILD_TO_SITE = 1, W2_BUILD_WORKING = 2 };
bool W2_Buildable(uint16_t type);          /* A structure a worker can place. */
bool W2_CanPlace(uint16_t type, ivec2_t cell, const mobj_t *builder);
bool W2_BuildCellClear(uint16_t type, ivec2_t cell, const mobj_t *builder);
bool W2_ConstructOrder(mobj_t *builder, uint16_t type, ivec2_t cell);
bool W2_TickBuild(mobj_t *unit);
void W2_InterruptBuild(mobj_t *unit);       /* A new order drops a walk to a site. */
bool W2_CancelConstruction(mobj_t *site);  /* Refunds the price; the builder steps out. */
bool W2_UnderConstruction(const mobj_t *unit);
int W2_BuildProgress(const mobj_t *site);   /* Percent complete. */
bool W2_FindBuildSite(int owner, uint16_t type, ivec2_t *out);
bool W2_CountsAs(uint16_t type, uint16_t wanted); /* A keep is a town hall or better. */
bool W2_OwnerHas(int owner, uint16_t type);        /* A finished structure that counts as type. */
bool W2_SiteAllowed(int owner, uint16_t builder, uint16_t type); /* The tech tree lets this worker raise it. */
bool W2_RepairOrder(mobj_t *worker, mobj_t *target);
bool W2_TickRepair(mobj_t *worker);
void W2_InterruptRepair(mobj_t *worker);
void A_W2_Repair(mobj_t *worker);
int W2_Distance(const mobj_t *a, const mobj_t *b);

/* Victory and defeat (games/warcraft-2/p_victory.c). */
void W2_VictoryReset(void);
bool W2_EliminationUnit(const mobj_t *unit);

/* transient neighbourhoods, in the same order as the thinker list */
enum { W2_SCAN_WORDS = (MAXCOMMANDUNITS + 63) / 64 };
typedef struct {
    uint64_t   bits[W2_SCAN_WORDS];
    thinker_t *next;
    int        word;
    int        slot;
} w2_scan_t;

void       W2_BeginScan(void);
void       W2_EndScan(void);
void       W2_Track(thinker_t *unit);
void       W2_Relink(int slot, thinker_t *unit);
void       W2_Nearby(w2_scan_t *scan, fixed2_t at, fixed_t reach, int first, thinker_t *fallback);
thinker_t *W2_Next(w2_scan_t *scan);
fixed_t    W2_MaxRadius(void);
int        W2_TargetMargin(void);

/* Combat (games/warcraft-2/p_combat.c). */
void     W2_SeedCombat(uint32_t seed);
uint32_t W2_CombatState(void);
void     W2_SetCombatState(uint32_t state);
uint32_t W2_SyncRand(void);
int      W2_BasicDamage(const mobj_t *unit);
int      W2_PiercingDamage(const mobj_t *unit);
int      W2_Armor(const mobj_t *unit);
int      W2_AttackDamage(const mobj_t *attacker, const mobj_t *target, uint32_t roll);
fixed2_t W2_AttackApproach(mobj_t *unit, const mobj_t *target, fixed2_t goal);
bool     W2_SpellEnemy(const mobj_t *caster, const mobj_t *target);
angle_t  W2_AttackAngle(const mobj_t *unit, const mobj_t *target, bool hull);
bool     W2_InAttackRange(const mobj_t *unit, const mobj_t *target, int reach);
bool     W2_CanForceAttack(const mobj_t *unit, const mobj_t *target);
bool     W2_AttackGoal(const mobj_t *unit, const mobj_t *target);
fixed2_t W2_FlightGoal(const mobj_t *unit, fixed2_t goal);
void     W2_AlertDefenders(mobj_t *victim, mobj_t *source);
mobj_t  *W2_AcquireTarget(const mobj_t *attacker, bool react);
void     A_W2_Attack(mobj_t *unit);
/* explicit ground attacks continue until replaced. A wall order ends
 * when that wall tile falls. */
bool W2_CanAttackGround(const mobj_t *unit);
bool W2_GroundOrder(mobj_t *unit, fixed3_t point);
void W2_TickGroundAttack(mobj_t *unit);
void A_W2_Collapse(mobj_t *unit);
void W2_Burning(mobj_t *unit);
void W2_RestoreOilPatch(mobj_t *site);
enum { W2_SEATS = 6 };
void W2_Seats(const mobj_t *ship, mobj_t **slots);
bool W2_ExitPoint(const mobj_t *unit, const mobj_t *source, fixed2_t *out);
bool W2_BoardOrder(mobj_t *unit, mobj_t *ship);
bool W2_UnloadOrder(mobj_t *ship, fixed2_t goal);
bool W2_UnloadPassengerOrder(mobj_t *ship, uint32_t passenger, fixed2_t goal);
int  W2_PassengerIds(const mobj_t *ship, uint32_t *ids, int max);
bool W2_TickTransport(mobj_t *unit);

#endif /* OPEN_RTS_INCLUDE_WARCRAFT_2_H */
