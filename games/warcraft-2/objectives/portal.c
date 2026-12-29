#include "engine.h"
#include "warcraft-2.h"
#include "w2_local.h"

/* objective dispatch and unit counters in the CD 2X build, see WAR2_EXE_FINDINGS */
enum {
    ALLERIA = 1 << 0, DANATH = 1 << 1, KHADGAR = 1 << 2, KURDRAN = 1 << 3, TURALYON = 1 << 4,
    DENTARG = 1 << 5, GROM   = 1 << 6, KARGATH = 1 << 7, TERON   = 1 << 8, MAGE     = 1 << 9
};

static const uint16_t escort[W2_TYPE_COUNT + 1] = {
    [MT_ALLERIA]         = ALLERIA, [MT_DANATH]          = DANATH,   [MT_KHADGAR]           = KHADGAR,
    [MT_KURDRAN]         = KURDRAN, [MT_TURALYON]        = TURALYON,
    [MT_DENTARG]         = DENTARG, [MT_GROM_HELLSCREAM] = GROM,     [MT_KARGATH_BLADEFIST] = KARGATH,
    [MT_TERON_GOREFIEND] = TERON,   [MT_MAGE]            = MAGE
};

static bool present(const mobj_t *unit) {
    return unit && !unit->remove && unit->hp > 0 && unit->type_id > 0 && unit->type_id <= W2_TYPE_COUNT;
}

void             w2_start_campaign(w2_campaign_t campaign) {
    const int  number = campaign.number;
    const bool orc    = campaign.orc;
    bool       legacy = W2_Legacy();
    if (!legacy && !orc && number == 8) {
        W2_SetDiplomacy(4, 2, 0);
        W2_SetDiplomacy(2, 4, 0);
        W2_SetDiplomacy(4, 6, 0);
        W2_SetDiplomacy(6, 4, 0);
    }
    if (!legacy && !orc && number == 13) {
        for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function == P_MobjThinker && unit->owner == 3 && unit->type_id == MT_LOTHAR) {
                unit->hp = 25;
            }
        }
    }
    if (!orc && (number == 21 || number >= 24 || (legacy ? number == 17 || number == 20 : number == 15))) {
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_HEALING);
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_EXORCISM);
        if (number == 21) {
            W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_PALADIN);
        }
    }
    if (orc && (number == 16 || number == 26)) {
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_BLOODLUST);
        if (number == 26) {
            for (int id = W2_UPGRADE_RUNES; id <= W2_UPGRADE_DEATH_AND_DECAY; ++id) {
                W2_ApplyUpgrade(consoleplayer, id);
            }
        }
    }
    if (!orc && number == 21) {
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_FLAME_SHIELD);
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_SLOW);
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_INVISIBILITY);
        W2_ApplyUpgrade(consoleplayer, W2_UPGRADE_BLIZZARD);
    }
    if (!orc && (legacy ? number >= 24 : number == 25)) {
        for (int id = W2_UPGRADE_FLAME_SHIELD; id <= W2_UPGRADE_BLIZZARD; ++id) {
            W2_ApplyUpgrade(consoleplayer, id);
        }
    }
}

/* retain the Khadgar-only objective for original recordings */
void             G_UnitDamaged(mobj_t *victim, const mobj_t *source, int old_hp) {
    if (victim->owner == consoleplayer && source && W2_Hostile(victim, source)) W2_LastEvent(victim);
    const w2_mission_t *mission = level.mission;
    if (victim->type_id != MT_DARK_PORTAL || !mission || mission->campaign.number != W2_LAST_LEVEL || !W2_Legacy()) {
        return;
    }
    if (!mission->campaign.orc && (!source || source->type_id != MT_KHADGAR || source->owner != consoleplayer)) {
        victim->hp = old_hp;
    }
}

/* Wargus campaign scripts distinguish completed type counts, total
 * units per slot and the set of living non-wall opponents. A hero can
 * survive in the rescue slot before the player takes control. */
static outcome_t portal_triggers(w2_mission_t *mission, mobj_t *const *units, int count, outcome_t battle) {
    const int     episode                  = mission->campaign.number - W2_CAMPAIGN_LEVELS;
    const bool    orc                      = mission->campaign.orc;
    const mobj_t *circle                   = NULL;
    unsigned      slots[W2_TYPE_COUNT + 1] = {0};
    unsigned      heroes[8]                = {0};
    unsigned      sides                    = 0;
    unsigned      near                     = 0;
    unsigned      needed                   = 0;
    int           yards                    = 0;
    int           roosts                   = 0;
    bool          won                      = false;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (!present(unit) || unit->owner >= 16) {
            continue;
        }
        int type  = unit->type_id;
        int owner = unit->owner;
        sides |= 1u << owner;
        if (W2_UnderConstruction(unit)) {
            continue;
        }
        slots[type] |= 1u << owner;
        if (owner < 8) {
            heroes[owner] |= escort[type];
        }
        if (owner == consoleplayer) {
            yards  += type == MT_HUMAN_SHIPYARD + orc;
            roosts += type == MT_DRAGON_ROOST;
        }
        if (type == MT_CIRCLE_OF_POWER) {
            circle = unit;
        }
    }
    if (circle) {
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (present(unit) && unit->owner == consoleplayer && (unit->w2.escorted || w2_prisoner(mission, unit)) && w2_in_circle(unit, circle)) {
                near |= escort[unit->type_id];
            }
        }
        mission->progress.escorted = near;
    }
    unsigned mine  = heroes[consoleplayer];
    unsigned safe  = mine;
    bool     clear = battle == OUTCOME_VICTORY;
    if (orc) {
        switch (episode) {
        case 1:
            needed = GROM;
            safe  |= heroes[0];
            won    = (mine & GROM) && !((slots[MT_DEATH_KNIGHT] | slots[MT_TEMPLE_OF_THE_DAMNED]) & (1u << 6));
            break;
        case 2:
            needed = DENTARG | KARGATH;
            safe  |= (heroes[1] & DENTARG) | (heroes[6] & KARGATH);
            won    = clear && (mine & needed) == needed;
            break;
        case 3: case 8: case 12:
            won = clear;
            break;
        case 4: case 6:
            needed = TERON;
            safe  |= heroes[7];
            won    = clear && (mine & TERON);
            break;
        case 5:
            if (!slots[MT_DRAGON_ROOST]) {
                return OUTCOME_DEFEAT;
            }
            won = roosts == 1;
            break;
        case 7:
            won = yards >= 5 && !((slots[MT_BATTLESHIP] | slots[MT_HUMAN_DESTROYER] | slots[MT_HUMAN_TRANSPORT]) & ((1u << 1) | (1u << 2)));
            break;
        case 9:
            won = !(slots[MT_DAEMON] & (1u << 1));
            break;
        case 10:
            needed = MAGE;
            safe  |= heroes[4];
            won    = clear && (near & MAGE);
            break;
        case 11:
            won = !(sides & (1u << 3)) && !(slots[MT_MAGE_TOWER] & (1u << 6));
            break;
        }
    } else {
        switch (episode) {
        case 1:
            needed = ALLERIA | DANATH | TURALYON;
            safe  |= heroes[0];
            won    = (near & needed) == needed;
            break;
        case 2:
            needed = DANATH;
            safe  |= heroes[4];
            won    = clear && (mine & DANATH);
            break;
        case 3:
            needed = TURALYON;
            safe  |= heroes[6];
            won    = (near & TURALYON) && !((slots[MT_FORTRESS] | slots[MT_STRONGHOLD]) & (1u | (1u << 3) | (1u << 4)));
            break;
        case 4:
            won = clear && (slots[MT_CASTLE] & (1u << consoleplayer));
            break;
        case 5:
            won = yards >= 3 && !(slots[MT_ORC_SHIPYARD] & ((1u << 2) | (1u << 3) | (1u << 4) | (1u << 7)));
            break;
        case 6:
            needed = DANATH | TURALYON;
            safe  |= heroes[6];
            won    = (near & needed) == needed && !(sides & (1u << 5));
            break;
        case 7:
            needed = ALLERIA | KURDRAN | KHADGAR;
            safe  |= heroes[4];
            won    = !((slots[MT_DEATHWING] | slots[MT_DRAGON_ROOST]) & ((1u << 2) | (1u << 5) | (1u << 6)));
            break;
        case 8:
            won = !(sides & ((1u << 3) | (1u << 6) | (1u << 7)));
            break;
        case 9:
            won = !(slots[MT_RUNESTONE] & (1u << 4)) && !(slots[MT_FORTRESS] & (1u << 5));
            break;
        case 10:
            needed = ALLERIA | DANATH | KHADGAR | KURDRAN | TURALYON;
            safe  |= heroes[0];
            won    = !(sides & ((1u << 2) | (1u << 3) | (1u << 6)));
            break;
        case 11:
            needed = ALLERIA | KHADGAR | TURALYON;
            safe  |= heroes[0];
            won    = !(sides & ((1u << 2) | (1u << 3)));
            break;
        case 12:
            needed = KHADGAR;
            safe  |= heroes[4];
            won    = !(slots[MT_DARK_PORTAL] & (1u << 15));
            break;
        }
    }
    if ((safe & needed) != needed) {
        return OUTCOME_DEFEAT;
    }
    return won ? OUTCOME_VICTORY : OUTCOME_NONE;
}

/* counters belonging to a specific slot include rescued units until
 * transfer. The table at 0x819c4 groups the two races and their heroes. */
outcome_t        w2_portal_objectives(w2_mission_t *mission, mobj_t *const *units, int count, bool sample, outcome_t battle) {
    if (!W2_Legacy()) {
        return portal_triggers(mission, units, count, battle);
    }
    const int     me         = consoleplayer;
    const int     episode    = mission->campaign.number - W2_CAMPAIGN_LEVELS;
    const bool    orc        = mission->campaign.orc;
    const mobj_t *circle     = NULL;
    unsigned      alive      = 0;
    unsigned      needed     = 0;
    unsigned      sides      = 0;
    int           yards      = 0;
    bool          enemy_yard = false;
    bool          fleet      = false;
    bool          castle     = false;
    bool          keeps      = false;
    bool          citadel    = false;
    bool          own_roost  = false;
    bool          roosts     = false;
    bool          wild_roost = false;
    bool          dragons    = false;
    bool          deathwing  = false;
    bool          daemon     = false;
    bool          clan       = false;
    bool          portal     = false;
    bool          captured   = false;
    bool          won        = false;
    bool          lost       = false;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (!present(unit)) {
            continue;
        }
        int  type  = unit->type_id;
        int  owner = unit->owner;
        bool mine  = owner == me;
        if (type == MT_CIRCLE_OF_POWER) {
            circle = unit;
        }
        if (type == MT_DARK_PORTAL && owner == 15) {
            portal = true;
        }
        if (owner >= 8) {
            continue;
        }
        if (type != MT_MAGE || mine || owner == 4) {
            alive |= escort[type];
        }
        if (!mine && W2_EliminationUnit(unit)) {
            sides |= 1u << owner;
        }
        if (owner == 6 && (mobjinfo[type].w2.flags & W2_STRUCTURE)) {
            clan = true;
        }
        if (W2_UnderConstruction(unit)) {
            continue;
        }
        bool yard  = type == MT_HUMAN_SHIPYARD || type == MT_ORC_SHIPYARD;
        bool fort  = type == MT_CASTLE || type == MT_FORTRESS;
        bool roost = type == MT_GRYPHON_AVIARY || type == MT_DRAGON_ROOST;
        if (mine) {
            yards     += yard;
            castle    |= fort;
            own_roost |= roost;
            captured  |= type == MT_DARK_PORTAL;
        } else {
            enemy_yard |= yard;
            fleet      |= (mobjinfo[type].w2.flags & W2_SEA) && type != MT_HUMAN_TRANSPORT && type != MT_ORC_TRANSPORT;
            keeps      |= owner != 4 && (fort || type == MT_KEEP || type == MT_STRONGHOLD);
            roosts     |= roost;
            deathwing  |= type == MT_DEATHWING;
        }
        clan       |= owner == 6 && (type == MT_MAGE || type == MT_DEATH_KNIGHT || type == MT_TERON_GOREFIEND || type == MT_KHADGAR);
        dragons    |= owner == 2 && (type == MT_GRYPHON_RIDER || type == MT_DRAGON || type == MT_KURDRAN || type == MT_DEATHWING);
        wild_roost |= owner == 2 && roost;
        daemon     |= owner == 1 && type == MT_DAEMON;
        citadel    |= (owner == 5 && fort) || (owner == 4 && type == MT_RUNESTONE);
    }

    /* 0x486cc and 0x48858 switch to an escort handler once the
     * prerequisite falls. Earlier visits must be repeated afterwards. */
    enum { READY = 1u << 15, OTHER = 1u << 16 };
    uint32_t *arrivals = &mission->progress.escorted;
    unsigned  eligible = 0;
    bool      first    = !orc && episode == 1;
    if (first) {
        eligible = ALLERIA | DANATH | TURALYON;
    } else if (!orc && (episode == 3 || episode == 6)) {
        if (*arrivals & (READY | DANATH | TURALYON)) {
            eligible = episode == 3 ? TURALYON : DANATH | TURALYON;
        } else if (mission->progress.countdown == W2_OBJECTIVE_PERIOD && (episode == 3 ? !keeps : !(sides & (1u << 4)))) {
            *arrivals = READY;
        }
    } else if (orc && episode == 10) {
        eligible = MAGE;
    }
    if (eligible && circle) {
        for (int i = 0; sample && i < count; ++i) {
            mobj_t *unit = units[i];
            if (!present(unit) || unit->owner != me || !w2_in_circle(unit, circle)) {
                continue;
            }
            if (escort[unit->type_id] & eligible) {
                *arrivals |= escort[unit->type_id];
            } else if (first && !unit->w2.escorted && w2_prisoner(mission, unit)) {
                *arrivals += OTHER;
                unit->w2.escorted = 1;
            }
        }
        won = (*arrivals & eligible) == eligible;
        if (first && !won) {
            /* 0x48590 separately checks three arrivals and three living heroes */
            unsigned count_in = *arrivals / OTHER;
            for (unsigned bits = *arrivals & eligible; bits; bits &= bits - 1) {
                ++count_in;
            }
            won = count_in >= 3;
        }
    }
    if (orc) {
        switch (episode) {
        case 1:
            needed = GROM;
            won    = !clan;
            break;
        case 2:
            needed = DENTARG | KARGATH;
            won    = battle == OUTCOME_VICTORY;
            break;
        case 3: case 8:
            return battle;
        case 4: case 6:
            needed = TERON;
            won    = battle == OUTCOME_VICTORY;
            break;
        case 5:
            won  = own_roost && !dragons;
            lost = !own_roost && !wild_roost;
            break;
        case 7:
            won = yards >= 5 && !enemy_yard && !fleet;
            break;
        case 9:
            won = !daemon;
            break;
        case 10:
            needed = MAGE;
            won    = won && !(sides & ((1u << 6) | (1u << 2) | 1u));
            break;
        case 11:
            won = !(sides & (1u << 3));
            break;
        case 12:
            lost = !captured && !portal;
            won  = captured && battle == OUTCOME_VICTORY;
            break;
        }
    } else {
        switch (episode) {
        case 1:
            needed = ALLERIA | DANATH | TURALYON;
            break;
        case 2:
            needed = DANATH;
            won    = battle == OUTCOME_VICTORY;
            break;
        case 3:
            needed = TURALYON;
            break;
        case 4:
            won = castle && !(sides & ~(1u << 7));
            break;
        case 5:
            won = yards >= 3 && !enemy_yard;
            break;
        case 6:
            needed = TURALYON | DANATH;
            break;
        case 7:
            needed = KHADGAR | ALLERIA | KURDRAN;
            won    = !deathwing && !roosts;
            break;
        case 8:
            return battle;
        case 9:
            won = !citadel;
            break;
        case 10:
            needed = DANATH | KHADGAR | TURALYON | ALLERIA;
            won    = true;
            for (int p = 0; p < 8; ++p) {
                if (p != me && level.player_resources[p][0] >= 400) {
                    won = battle == OUTCOME_VICTORY;
                    break;
                }
            }
            break;
        case 11:
            needed = ALLERIA | KHADGAR | TURALYON;
            won    = battle == OUTCOME_VICTORY;
            break;
        case 12:
            needed = KHADGAR;
            won    = !portal;
            break;
        }
    }
    if (lost || (alive & needed) != needed) {
        return OUTCOME_DEFEAT;
    }
    return won ? OUTCOME_VICTORY : OUTCOME_NONE;
}
