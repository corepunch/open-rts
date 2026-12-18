#include "w2_local.h"

/* 0x2bc60 captures the REGM word at the marker. 0x1f7d4 accepts
 * any cell in a completed building's footprint in the same region. */
bool             w2_in_region(const mobj_t *unit) {
    const w2_pud_t *pud = level.native_data;
    if (!pud || !pud->regions || pud->circle_cell < 0 || W2_UnderConstruction(unit)) {
        return false;
    }
    return w2_region_touches(pud->regions, pud->regions[pud->circle_cell], P_MobjCells(unit));
}

/* level09o uses one inclusive fortress rectangle and five possible
 * shore rectangles. Stratagus GetNumUnitsAt tests footprint overlap. */
static bool      in_bay(const mobj_t *unit) {
    if (W2_Legacy()) {
        return w2_in_region(unit);
    }
    static const uint8_t boxes[][4] = {
        {52, 15, 72, 40},
        {48, 20, 69, 42}, {69, 31, 74, 39}, {73, 13, 76, 34}, {51, 16, 58, 20}, {55, 12, 75, 16}
    };
    irect_t at   = P_MobjCells(unit);
    bool    fort = unit->type_id == MT_FORTRESS;
    for (size_t i = fort ? 0 : 1; i < (fort ? 1 : sizeof(boxes) / sizeof(*boxes)); ++i) {
        const uint8_t *box = boxes[i];
        if (at.x <= box[2] && at.x + at.w > box[0] && at.y <= box[3] && at.y + at.h > box[1]) {
            return true;
        }
    }
    return false;
}

/* Wargus checks who is present at the circle now. Only level02h keeps
 * a timer across calls, saving one count for each qualifying cycle. */
static outcome_t nearby(w2_mission_t *mission, mobj_t *const *units, int count, const mobj_t *circle, int hero) {
    int      number    = mission->campaign.number;
    int      slot      = hero ? (number == 2 ? 2 : 3) : number == 2 ? 6 : 4;
    unsigned alive     = 0;
    unsigned remaining = 0;
    unsigned near      = 0;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0 || (unit->owner != consoleplayer && unit->owner != slot)) {
            continue;
        }
        bool match = hero ? unit->type_id == hero : number == 2 ? unit->type_id == MT_ARCHER || unit->type_id == MT_RANGER : unit->type_id == MT_ATTACK_PEASANT || unit->type_id == MT_PEASANT;
        if (!match || (!hero && !w2_prisoner(mission, unit))) {
            continue;
        }
        ++alive;
        remaining += unit->owner == slot;
        near      += unit->owner == consoleplayer && w2_in_circle(unit, circle);
    }
    if (alive < (number == 10 ? 4u : 1u)) {
        return OUTCOME_DEFEAT;
    }
    if (!hero && number == 2) {
        if (!remaining && near && mission->progress.escorted < 120) {
            ++mission->progress.escorted;
        }
        return mission->progress.escorted >= 120 ? OUTCOME_VICTORY : OUTCOME_NONE;
    }
    mission->progress.escorted = near;
    bool won = hero ? near == 1 && (number != 2 || !remaining) : near >= 4;
    return won ? OUTCOME_VICTORY : OUTCOME_NONE;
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
    if (!W2_Legacy()) {
        return nearby(mission, units, count, circle, hero);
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
    bool rebels    = false;
    bool legacy    = W2_Legacy();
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
        if (unit->owner == 3 && (!legacy || type == MT_PEASANT || type == MT_MAGE)) {
            prisoners = true;
        }
        if (W2_UnderConstruction(unit)) {
            continue;
        }
        rebels |= type == MT_PEASANT && (unit->owner == 2 || unit->owner == 4);
        if (type == MT_RUNESTONE && (legacy || unit->owner == 7)) {
            stone     = true;
            captured |= mine;
        }
        if (mine) {
            /* Wargus level01 and level03 test the campaign faction's exact types */
            farms     += type == MT_FARM + orc;
            barracks  |= type == MT_HUMAN_BARRACKS + orc;
            platforms += type == MT_HUMAN_OIL_PLATFORM + orc;
            if (orc && number == 9) {
                shipyard |= type == MT_ORC_SHIPYARD && in_bay(unit);
                castle   |= type == MT_FORTRESS && in_bay(unit);
            } else {
                shipyard |= type == MT_HUMAN_SHIPYARD + orc;
                castle   |= type == MT_CASTLE || (legacy && type == MT_FORTRESS);
            }
        } else {
            enemy_hq  |= legacy ? type == MT_CASTLE || type == MT_FORTRESS : type == MT_CASTLE && unit->owner == 1;
            enemy_oil |= legacy ? type == MT_HUMAN_REFINERY || type == MT_ORC_REFINERY : type == MT_ORC_REFINERY && unit->owner == 2;
            /* check the orc port in slot zero at Crestfall, including refineries */
            fleet     |= unit->owner == 0 && (type == MT_ORC_TRANSPORT || type == MT_ORC_SHIPYARD || type == MT_ORC_REFINERY);
        }
    }
    bool won = false;
    switch (number) {
    case 1:
        won = farms >= 4 && barracks;
        break;
    case 3:
        won = shipyard && platforms >= 4;
        break;
    case 7:
        won = !enemy_oil;
        break;
    case 8:
        if (!legacy) {
            won = orc ? !stone && !enemy_hq : castle && !rebels && battle == OUTCOME_VICTORY;
            break;
        }
        if (orc && !stone) {
            return OUTCOME_DEFEAT;
        }
        won = orc ? captured && !enemy_hq : castle && battle == OUTCOME_VICTORY;
        break;
    case 9:
        won = castle && shipyard;
        break;
    case 11:
        if (!legacy) {
            won = !prisoners && battle == OUTCOME_VICTORY;
            break;
        }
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
