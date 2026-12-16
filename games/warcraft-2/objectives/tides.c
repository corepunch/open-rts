#include "w2_local.h"

/* 0x2bc60 captures the REGM word at the marker. 0x1f7d4 accepts
 * any cell in a completed building's footprint in the same region. */
bool             w2_in_region(const mobj_t *unit) {
    const w2_pud_t *pud = level.native_data;
    if (!pud || !pud->regions || pud->circle_cell < 0 || W2_UnderConstruction(unit)) {
        return false;
    }
    irect_t footprint = P_MobjCells(unit);
    for (int y = footprint.y; y < footprint.y + footprint.h; ++y) {
        for (int x = footprint.x; x < footprint.x + footprint.w; ++x) {
            if (L_Contains(&level, x, y)) {
                int cell = L_Index(&level, x, y);
                if (pud->regions[cell] == pud->regions[pud->circle_cell]) {
                    return true;
                }
            }
        }
    }
    return false;
}

/* 0x218e2 consumes an eligibility flag, leaving the actor in play.
 * Count an arrival once even when the prisoner later leaves the circle. */
static outcome_t escort(w2_mission_t *mission, mobj_t *const *units, int count, bool sample) {
    const mobj_t *circle = NULL;
    int           number = mission->campaign.number;
    int           hero   = mission->campaign.orc ? (number == 2 ? MT_ZULJIN : MT_CHOGALL) : number == 9 ? MT_UTHER_LIGHTBRINGER : 0;
    unsigned      needed = number == 10 ? 4 : 1;
    unsigned      alive  = 0;
    if (sample) {
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (unit->type_id == MT_CIRCLE_OF_POWER && !unit->remove && unit->hp > 0) {
                circle = unit;
                break;
            }
        }
    }
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0 || unit->w2.escorted || unit->type_id > W2_TYPE_COUNT) {
            continue;
        }
        if (hero ? unit->type_id != hero : !w2_prisoner(mission, unit)) {
            continue;
        }
        if (unit->owner == consoleplayer && w2_in_circle(unit, circle)) {
            unit->w2.escorted = 1;
            ++mission->progress.escorted;
        } else {
            ++alive;
        }
    }
    if (mission->progress.escorted >= needed) {
        return OUTCOME_VICTORY;
    }
    return mission->progress.escorted + alive < needed ? OUTCOME_DEFEAT : OUTCOME_NONE;
}

/* the 28 CD scenarios share dispatch records at 0x8202c. Count both
 * halves of each building pair, as the table at 0x819c4 does. */
outcome_t        w2_tides_objectives(w2_mission_t *mission, mobj_t *const *units, int count, bool sample, outcome_t battle) {
    int  number = mission->campaign.number;
    bool orc    = mission->campaign.orc;
    if (number == 2 || (orc ? number == 6 : number == 9 || number == 10)) {
        return escort(mission, units, count, sample);
    }
    if (number == 4 || number == 5 || number == 13 || (orc ? number == 7 || number >= 10 : number == 6)) {
        return battle;
    }

    int  farms     = 0;
    int  platforms = 0;
    bool barracks  = false;
    bool shipyard  = false;
    bool castle    = false;
    bool enemy_hq  = false;
    bool enemy_oil = false;
    bool fleet     = false;
    bool stone     = false;
    bool captured  = false;
    bool prisoners = false;
    bool portal    = false;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0 || unit->type_id > W2_TYPE_COUNT) {
            continue;
        }
        int  type = unit->type_id;
        bool mine = unit->owner == consoleplayer;
        if (type == MT_DARK_PORTAL && unit->owner == 15) {
            portal = true;
        }
        if (unit->owner >= 8) {
            continue;
        }
        if (unit->owner == 3 && (type == MT_PEASANT || type == MT_MAGE)) {
            prisoners = true;
        }
        if (W2_UnderConstruction(unit)) {
            continue;
        }
        if (type == MT_RUNESTONE) {
            stone     = true;
            captured |= mine;
        }
        if (mine) {
            farms     += type == MT_FARM || type == MT_PIG_FARM;
            barracks  |= type == MT_HUMAN_BARRACKS || type == MT_ORC_BARRACKS;
            platforms += type == MT_HUMAN_OIL_PLATFORM || type == MT_ORC_OIL_PLATFORM;
            if (orc && number == 9) {
                shipyard |= type == MT_ORC_SHIPYARD && w2_in_region(unit);
                castle   |= type == MT_FORTRESS && w2_in_region(unit);
            } else {
                castle |= type == MT_CASTLE || type == MT_FORTRESS;
            }
        } else {
            enemy_hq  |= type == MT_CASTLE || type == MT_FORTRESS;
            enemy_oil |= type == MT_HUMAN_REFINERY || type == MT_ORC_REFINERY;
            fleet     |= type == MT_HUMAN_TRANSPORT || type == MT_ORC_TRANSPORT || type == MT_HUMAN_SHIPYARD || type == MT_ORC_SHIPYARD || type == MT_HUMAN_OIL_PLATFORM || type == MT_ORC_OIL_PLATFORM;
        }
    }
    bool won = false;
    switch (number) {
    case 1:
        won = farms >= 4 && barracks;
        break;
    case 3:
        won = platforms >= 4;
        break;
    case 7:
        won = !enemy_oil;
        break;
    case 8:
        if (orc && !stone) {
            return OUTCOME_DEFEAT;
        }
        won = orc ? captured && !enemy_hq : castle && battle == OUTCOME_VICTORY;
        break;
    case 9:
        won = castle && shipyard;
        break;
    case 11:
        if (!mission->progress.rescued && !prisoners) {
            return OUTCOME_DEFEAT;
        }
        /* 0x47e9c arms 0x47c08 for the next poll after a transfer */
        won                       = mission->progress.escorted && battle == OUTCOME_VICTORY;
        mission->progress.escorted = mission->progress.rescued != 0;
        break;
    case 12:
        won = !fleet;
        break;
    case 14:
        won = !portal;
        break;
    }
    return won ? OUTCOME_VICTORY : OUTCOME_NONE;
}
