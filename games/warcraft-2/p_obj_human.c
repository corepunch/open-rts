#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <limits.h>

/* Human campaign objectives for missions 2-14: the victory and defeat triggers
 * of reference/wargus/campaigns/human/levelNNh_c.sms. The victory trigger is
 * checked first, as the script lists it. Defeat by TotalNumUnits == 0 is the
 * engine's ELIMINATE_DEFEAT, so it is not repeated here.
 *
 * Stratagus runs triggers every cycle. Checks here run every 30 tics, so a
 * count that the script holds for 120 cycles is four checks. */

enum { W2_HUMAN_HOLD_CHECKS = 4 };

static bool live(const mobj_t *unit) { return unit && !unit->remove && unit->hp > 0; }

static bool is_wall(const mobj_t *unit) {
    return unit->type_id == MT_HUMAN_WALL || unit->type_id == MT_ORC_WALL;
}

/* GetPlayerData(owner, "UnitTypesCount", type). Stratagus counts a building
 * from the moment it is placed, so a site under construction counts too. */
static int type_count(mobj_t *const *units, int count, int owner, int type) {
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (live(units[i]) && units[i]->owner == owner && units[i]->type_id == type) ++n;
    return n;
}

/* IfNearUnit and IfRescuedNearUnit: some unit of target type has between min
 * and max units of the given type within one cell of it, the scan Stratagus
 * makes with SelectAroundUnit(centre, 1). */
static bool around_target(mobj_t *const *units, int count, int owner, int type,
                          int target, int min, int max) {
    for (int c = 0; c < count; ++c) {
        const mobj_t *centre = units[c];
        if (!live(centre) || centre->type_id != target) continue;
        int n = 0;
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (live(unit) && unit->owner == owner && unit->type_id == type &&
                W2_Distance(unit, centre) <= 1) ++n;
        }
        if (n >= min && n <= max) return true;
    }
    return false;
}

/* GetNumOpponents(this) > 0: a side that is not allied with this player keeps
 * a unit that is not a wall. Allies are judged by P_IsAlly, as combat judges them. */
static bool opponents_left(mobj_t *const *units, int count, int me) {
    const mobj_t *mine = NULL;
    for (int i = 0; i < count && !mine; ++i)
        if (live(units[i]) && units[i]->owner == me && G_UnitHoldsSide(units[i])) mine = units[i];
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (!live(unit) || unit->owner == me || !G_PlayerSide(unit->owner) ||
            !G_UnitHoldsSide(unit) || is_wall(unit)) continue;
        if (!P_IsAlly(mine, unit)) return true;
    }
    return false;
}

unsigned W2_HumanObjectives(w2_mission_t *mission, mobj_t *const *units, int count) {
    const int me = consoleplayer;
    if (me < 0 || me >= 8) return ELIMINATE_DEFEAT;
    bool won = false, lost = false;
    switch (mission->campaign.number) {
    case 2: {
        /* the CD supplies both friendly archers and prisoners of the same type */
        bool returned = false;
        int  living   = 0;
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (!live(unit) || (unit->type_id != MT_ARCHER && unit->type_id != MT_RANGER)) {
                continue;
            }
            bool prisoner = !mission->prisoners[0] && (unit->owner == me || unit->owner == 6);
            for (int j = 0; !prisoner && j < 8; ++j) {
                prisoner = unit->id == mission->prisoners[j];
            }
            if (!prisoner) {
                continue;
            }
            ++living;
            if (unit->owner == me && !unit->transport.boarded) {
                for (int j = 0; j < count; ++j) {
                    if (live(units[j]) && units[j]->type_id == MT_CIRCLE_OF_POWER && W2_Distance(unit, units[j]) <= 1) {
                        returned = true;
                    }
                }
            }
        }
        if (returned) {
            won = ++mission->progress.hold >= W2_HUMAN_HOLD_CHECKS;
        } else {
            mission->progress.hold = 0;
        }
        lost = living == 0;
        break;
    }
    case 3: {
        /* A shipyard and four oil platforms. */
        int yards     = 0;
        int platforms = 0;
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (live(unit) && unit->owner == me && !W2_UnderConstruction(unit)) {
                yards     += unit->type_id == MT_HUMAN_SHIPYARD;
                platforms += unit->type_id == MT_HUMAN_OIL_PLATFORM;
            }
        }
        won = yards && platforms >= 4;
        break;
    }
    case 4: case 5: case 6: case 13:
        /* GetNumOpponents == 0: destroy every enemy. */
        won = !opponents_left(units, count, me);
        break;
    case 7:
        /* Player 2 has no orc refinery left. */
        won = type_count(units, count, 2, MT_ORC_REFINERY) == 0;
        break;
    case 8:
        /* A castle, no peasants left for players 2 and 4, and no opponents. */
        won = type_count(units, count, me, MT_CASTLE) >= 1 &&
              type_count(units, count, 2, MT_PEASANT) == 0 &&
              type_count(units, count, 4, MT_PEASANT) == 0 &&
              !opponents_left(units, count, me);
        break;
    case 9:
        /* Exactly one Uther beside a circle of power. Lost when neither this
         * player nor player 3 has Uther left. */
        won = around_target(units, count, me, MT_UTHER_LIGHTBRINGER, MT_CIRCLE_OF_POWER, 1, 1);
        lost = type_count(units, count, me, MT_UTHER_LIGHTBRINGER) == 0 &&
               type_count(units, count, 3, MT_UTHER_LIGHTBRINGER) == 0;
        break;
    case 10: {
        int survivors = 0;
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (!live(unit) || (unit->owner != me && unit->owner != 4)) {
                continue;
            }
            bool prisoner = unit->type_id == MT_ATTACK_PEASANT;
            for (int j = 0; !prisoner && j < 8; ++j) {
                prisoner = unit->id == mission->prisoners[j];
            }
            if (!prisoner) {
                continue;
            }
            ++survivors;
            if (unit->owner == me && !unit->transport.boarded) {
                for (int j = 0; j < count; ++j) {
                    if (live(units[j]) && units[j]->type_id == MT_CIRCLE_OF_POWER && W2_Distance(unit, units[j]) <= 1) {
                        ++mission->progress.escorted;
                        --survivors;
                        P_RemoveMobj(units[i]);
                        break;
                    }
                }
            }
        }
        won  = mission->progress.escorted >= 4;
        lost = survivors + mission->progress.escorted < 4;
        break;
    }
    case 11:
        /* the CD checks the receiving player’s transfer counter */
        won = mission->progress.rescued && !opponents_left(units, count, me);
        lost = !mission->progress.rescued && !type_count(units, count, 3, MT_PEASANT) && !type_count(units, count, 3, MT_MAGE);
        break;
    case 12:
        /* Player 0 has no transport, refinery or shipyard. */
        won = type_count(units, count, 0, MT_ORC_TRANSPORT) == 0 &&
              type_count(units, count, 0, MT_ORC_REFINERY) == 0 &&
              type_count(units, count, 0, MT_ORC_SHIPYARD) == 0;
        break;
    case 14:
        /* The neutral dark portal (owner 15) is gone. */
        won = type_count(units, count, 15, MT_DARK_PORTAL) == 0;
        break;
    default:
        break;
    }
    if (won) G_EndLevel(OUTCOME_VICTORY);
    else if (lost) G_EndLevel(OUTCOME_DEFEAT);
    return ELIMINATE_DEFEAT;
}
