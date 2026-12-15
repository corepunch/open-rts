#include "engine.h"
#include "warcraft-2.h"
#include "w2_local.h"

/* objective dispatch and unit counters in the CD 2X build, see WAR2_EXE_FINDINGS */
enum {
    ALLERIA  = 1 << 0, DANATH = 1 << 1, KHADGAR = 1 << 2, KURDRAN = 1 << 3, TURALYON = 1 << 4,
    DENTARG  = 1 << 5, GROM   = 1 << 6, KARGATH = 1 << 7, TERON   = 1 << 8, MAGE     = 1 << 9
};

static const uint16_t escort[W2_TYPE_COUNT + 1] = {
    [MT_ALLERIA]         = ALLERIA, [MT_DANATH]         = DANATH, [MT_KHADGAR]           = KHADGAR,
    [MT_KURDRAN]         = KURDRAN, [MT_TURALYON]       = TURALYON,
    [MT_DENTARG]         = DENTARG, [MT_GROM_HELLSCREAM] = GROM,  [MT_KARGATH_BLADEFIST] = KARGATH,
    [MT_TERON_GOREFIEND] = TERON,   [MT_MAGE]           = MAGE
};

static bool present(const mobj_t *unit) {
    return unit && !unit->remove && unit->hp > 0 && unit->type_id > 0 && unit->type_id <= W2_TYPE_COUNT;
}

static bool beside(const mobj_t *unit, const mobj_t *destination) {
    return destination && (unit->traits & MF_MOBILE) && !(unit->traits & MF_NOBLOCKMAP) && !unit->transport.boarded && W2_Distance(unit, destination) <= 1;
}

void        w2_start_campaign(w2_campaign_t campaign) {
    const int  number = campaign.number;
    const bool      orc      = campaign.orc;
    if (!orc && (number == 17 || number == 20 || number == 21 || number >= 24)) {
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
    if (!orc && number >= 24) {
        for (int id = W2_UPGRADE_FLAME_SHIELD; id <= W2_UPGRADE_BLIZZARD; ++id) {
            W2_ApplyUpgrade(consoleplayer, id);
        }
    }
}

/* the final human objective only accepts damage from Khadgar */
void        G_UnitDamaged(mobj_t *victim, const mobj_t *source, int old_hp) {
    const w2_mission_t *mission = level.mission;
    if (victim->type_id != MT_DARK_PORTAL || !mission || mission->campaign.number != W2_LAST_LEVEL) {
        return;
    }
    if (!mission->campaign.orc && (!source || source->type_id != MT_KHADGAR || source->owner != consoleplayer)) {
        victim->hp = old_hp;
    }
}

unsigned    w2_portal_objectives(w2_mission_t *mission, mobj_t *const *units, int count) {
    const int       me       = consoleplayer;
    const int       episode  = mission->campaign.number - W2_CAMPAIGN_LEVELS;
    const bool      orc      = mission->campaign.orc;
    const w2_pud_t *pud      = level.native_data;
    const mobj_t   *circle   = NULL;
    mobj_t         *portal   = NULL;
    unsigned        alive    = 0;
    unsigned        needed   = 0;
    unsigned        sides    = 0;
    unsigned        fleets   = 0;
    int             roosts   = 0;
    int             dragons  = 0;
    int             stones   = 0;
    int             temples  = 0;
    int             fortress = 0;
    bool            won      = false;
    bool            lost     = false;

    int own[W2_TYPE_COUNT + 1] = {0};
    int foe[W2_TYPE_COUNT + 1] = {0};
    if (me < 0 || me >= 8 || episode < 1 || episode > W2_PORTAL_LEVELS) {
        return ELIMINATE_DEFEAT;
    }
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (!present(unit)) {
            continue;
        }
        int type  = unit->type_id;
        int owner = unit->owner;
        if (type == MT_CIRCLE_OF_POWER) {
            circle = unit;
        } else if (type == MT_DARK_PORTAL) {
            portal = unit;
        }
        if (owner == me || (owner < 8 && (pud->owners[owner] == 6 || pud->owners[owner] == 7))) {
            alive |= escort[type];
        }
        roosts   += type == MT_DRAGON_ROOST && owner == 2;
        dragons  += type == MT_DRAGON && owner == 2;
        stones   += type == MT_RUNESTONE && owner == 4;
        temples  += type == MT_TEMPLE_OF_THE_DAMNED && owner == 6;
        fortress += type == MT_FORTRESS && owner == 5;
        if (owner == me) {
            own[type] += !W2_UnderConstruction(unit);
        } else if (G_PlayerSide(owner) && G_UnitHoldsSide(unit) && type != MT_HUMAN_WALL && type != MT_ORC_WALL) {
            ++foe[type];
            if ((mobjinfo[type].w2.flags & W2_SEA) && (mobjinfo[type].w2.flags & W2_MOBILE)) {
                fleets |= 1u << owner;
            }
            if (type != MT_HUMAN_OIL_TANKER && type != MT_ORC_OIL_TANKER && type != MT_HUMAN_TRANSPORT && type != MT_ORC_TRANSPORT && type != MT_ZEPPELIN && type != MT_FLYING_MACHINE) {
                sides |= 1u << owner;
            }
        }
    }

    /* escorts arriving on separate ticks count once each, including after reload */
    unsigned eligible = 0;
    if (!orc && episode == 1) {
        eligible = ALLERIA | DANATH | TURALYON;
    } else if (!orc && episode == 3 && !foe[MT_STRONGHOLD] && !foe[MT_FORTRESS]) {
        eligible = TURALYON;
    } else if (!orc && episode == 6 && !(sides & (1u << 4))) {
        eligible = DANATH | TURALYON;
    } else if (orc && episode == 10 && !sides) {
        eligible = MAGE;
    }
    if (eligible && circle) {
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (present(unit) && unit->owner == me && (escort[unit->type_id] & eligible) && beside(unit, circle)) {
                mission->progress.escorted |= escort[unit->type_id];
            }
        }
        won = (mission->progress.escorted & eligible) == eligible;
    }
    if (orc) {
        switch (episode) {
        case 1:
            needed = GROM;
            won    = !foe[MT_DEATH_KNIGHT] && !temples;
            break;
        case 2:
            needed = DENTARG | KARGATH;
            won    = !sides;
            break;
        case 3: case 8:
            won = !sides;
            break;
        case 4: case 6:
            needed = TERON;
            won    = !sides;
            break;
        case 5:
            won  = own[MT_DRAGON_ROOST] && !dragons;
            lost = !own[MT_DRAGON_ROOST] && !roosts;
            break;
        case 7:
            won = own[MT_ORC_SHIPYARD] >= 5 && !foe[MT_HUMAN_SHIPYARD] && !foe[MT_ORC_SHIPYARD] && !fleets;
            break;
        case 9:
            won = !foe[MT_DAEMON];
            break;
        case 10:
            needed = MAGE;
            break;
        case 11:
            won = !(sides & (1u << 3));
            break;
        case 12:
            lost = !portal;
            if (portal && portal->owner != me) {
                for (int i = 0; i < count; ++i) {
                    const mobj_t *unit = units[i];
                    if (present(unit) && unit->owner == me && beside(unit, portal)) {
                        portal->owner      = me;
                        portal->team       = unit->team;
                        portal->allegiance = unit->allegiance;
                        break;
                    }
                }
            }
            won = portal && portal->owner == me && !sides;
            break;
        }
    } else {
        switch (episode) {
        case 1:  needed = ALLERIA | DANATH | TURALYON; break;
        case 2:  needed = DANATH; won = !sides; break;
        case 3:  needed = TURALYON; break;
        case 4:  won = own[MT_CASTLE] && !(sides & ~(1u << 7)); break;
        case 5:  won = own[MT_HUMAN_SHIPYARD] >= 3 && !foe[MT_ORC_SHIPYARD]; break;
        case 6:  needed = TURALYON | DANATH; break;
        case 7:
            needed = KHADGAR | ALLERIA | KURDRAN;
            won    = !foe[MT_DEATHWING] && !foe[MT_DRAGON_ROOST];
            break;
        case 8:  won = !sides; break;
        case 9:  won = !fortress && !stones; break;
        case 10:
            needed = DANATH | KHADGAR | TURALYON | ALLERIA;
            won    = true;
            for (int p = 0; p < 8; ++p) {
                if (p != me && (sides & (1u << p)) && level.player_resources[p][0] >= 400) {
                    won = false;
                }
            }
            break;
        case 11: needed = ALLERIA | KHADGAR | TURALYON; won = !sides; break;
        case 12: needed = KHADGAR; won = !portal; break;
        }
    }
    if (lost || (alive & needed) != needed) {
        G_EndLevel(OUTCOME_DEFEAT);
    } else if (won) {
        G_EndLevel(OUTCOME_VICTORY);
    }
    return ELIMINATE_DEFEAT;
}
