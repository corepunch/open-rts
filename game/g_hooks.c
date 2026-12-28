#include "engine.h"

/* Weak defaults for the game hooks declared in engine.h. A game that needs
 * one defines it in games/<id>/ and the linker prefers that definition. */
#define WEAK __attribute__((weak))

/* the default bitmap fonts accept printable ASCII. */
WEAK void G_EncodeText(char *out, size_t size, const char *utf8) {
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)utf8; *p && n + 1 < size; ++p) {
        if (*p >= 32 && *p < 127) {
            out[n++] = (char)*p;
        }
    }
    if (size) {
        out[n] = '\0';
    }
}

WEAK uint32_t G_ConsistencyExtra(uint32_t hash) { return hash; }
WEAK bool G_GameCommand(int player, const ticcmd_t *cmd) { (void)player; (void)cmd; return false; }

WEAK bool P_IsAlly(const mobj_t *a, const mobj_t *b) {
    if (!a || !b) {
        return false;
    }
    if (!netgame && !level.player_teams) {
        return P_AreAllegiancesAllied(a->allegiance, b->allegiance);
    }
    if (a->allegiance == ALLEGIANCE_NEUTRAL || b->allegiance == ALLEGIANCE_NEUTRAL) {
        return false;
    }
    const uint32_t *allies = G_AllianceMasks(&level);
    return a->owner == b->owner || (a->team < MAXPLAYERS && b->team < MAXPLAYERS && (allies[a->team] & (UINT32_C(0x40000000) >> b->team)));
}

WEAK unsigned G_ArmorClass(const mobj_t *unit) {
    return unit->info ? unit->info->armor_class : 0;
}

WEAK fixed2_t G_AttackApproach(mobj_t *unit, const mobj_t *target, fixed2_t goal) {
    (void)unit;
    (void)target;
    return goal;
}

WEAK bool G_NonPlayerSight(const mobj_t *observer, const mobj_t *target) {
    (void)observer;
    (void)target;
    return false;
}

WEAK bool G_GameMining(level_t *map, mobj_t *unit, resourcevent_t *vent) {
    (void)map;
    (void)unit;
    (void)vent;
    return false;
}

WEAK bool G_UnitCommandable(const mobj_t *unit) { (void)unit; return true; }
WEAK bool G_GameUnitCommand(int player, const ticcmd_t *cmd, mobj_t *const *units,
                            int count, mobj_t *target) {
    (void)player; (void)cmd; (void)units; (void)count; (void)target;
    return false;
}
WEAK void G_InterruptOrders(const ticcmd_t *cmd, mobj_t *const *units, int count, bool late) {
    (void)cmd; (void)units; (void)count; (void)late;
}
WEAK bool G_GameSave(const char *path, const char *name, const app_t *app,
                     const AiContext *ai, const hudtext_t *hud) {
    return G_SaveGame(path, name, app, ai, hud);
}
WEAK bool G_GameLoad(const char *path, app_t *app, AiContext *ai, hudtext_t *hud) {
    return G_LoadGame(path, app, ai, hud);
}
WEAK bool G_WorldFrozen(void) { return false; }
WEAK void G_UpdateMusic(const level_t *map) { (void)map; }
WEAK void G_StopMusic(void) {}
WEAK bool G_TakeCameraRequest(fvec2_t *cell) { (void)cell; return false; }
WEAK void G_FreeLevelData(level_t *map) { (void)map; }
WEAK bool G_LoadLevelData(const char *root, level_t *map) { (void)root; (void)map; return true; }
WEAK void G_ClockBegin(int64_t clock) { (void)clock; }
WEAK void G_ClockEnd(int64_t before, int64_t clock) {
    if (clock != before && (clock & 3) == 0) P_UpdateSight();
}
WEAK const uint32_t *G_AllianceMasks(const level_t *map) { return map->sight.allies; }
WEAK void G_ProductionBegin(int elapsed_ms) { (void)elapsed_ms; }
WEAK void G_UnitProduced(mobj_t *unit, const mobj_t *producer) { (void)unit; (void)producer; }
WEAK void G_UnitKilled(mobj_t *victim, mobj_t *killer) { (void)victim; (void)killer; }
WEAK void G_UnitDamaged(mobj_t *victim, const mobj_t *source, int old_hp) { (void)victim; (void)source; (void)old_hp; }
WEAK bool G_DamageSurvives(mobj_t *target, const mobj_t *source) { (void)target; (void)source; return false; }
WEAK bool G_SavedObjectValid(const mobj_t *object) { (void)object; return true; }
WEAK bool G_SavedObjectsValid(mobj_t *const *objects, int count) { (void)objects; (void)count; return true; }
WEAK uint32_t G_SaveLayout(void) { return 0; }
WEAK bool G_SightRadius(const mobj_t *actor, int *radius) { (void)actor; (void)radius; return true; }
WEAK int G_WeaponCooldown(const mobj_t *unit, const weapondef_t *weapon, int cooldown_ms) {
    (void)unit; (void)weapon;
    return cooldown_ms;
}
WEAK bool G_ViewerSees(const mobj_t *target, int owner, int team) {
    (void)target; (void)owner; (void)team;
    return true;
}
WEAK bool G_GameHarvestAt(mobj_t *const *units, int count, fixed2_t position, bool *issued) {
    (void)units; (void)count; (void)position; (void)issued;
    return false;
}
WEAK bool G_QueueLocksProduct(const StaticProductDefinition *product) { (void)product; return true; }
WEAK unsigned G_LevelObjectives(mobj_t *const *units, int count) {
    (void)units; (void)count;
    return ELIMINATE_ALL;
}
WEAK bool G_PlayerSide(int owner) { return owner >= 0 && owner < 8; }
/* Units and structures; not missiles, effects or neutral critters. */
WEAK bool G_UnitHoldsSide(const mobj_t *unit) {
    return unit->info && unit->allegiance != ALLEGIANCE_NEUTRAL &&
           !(unit->traits & (MF_MISSILE | MF_NOBLOCKMAP));
}
WEAK void G_ShowOutcome(outcome_t outcome) { G_ResultScreen(outcome); }
