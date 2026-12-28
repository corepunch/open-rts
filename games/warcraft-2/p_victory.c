#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"
#include <stdlib.h>

/* the map is loaded after the campaign menu or test has selected its entry */
static w2_campaign_t next_campaign;
static int           next_difficulty = 2;

void                 W2_SetCampaign(int number, bool orc) { next_campaign = (w2_campaign_t){number, orc}; }

void                 W2_SetDifficulty(int difficulty)     {
    next_difficulty = difficulty >= 1 && difficulty <= 5 ? difficulty : 2;
}

int                  W2_Difficulty(void)                  {
    const w2_mission_t *mission = level.mission;
    return mission && mission->difficulty ? mission->difficulty : 2;
}

bool                 w2_init_mission(level_t *map) {
    w2_mission_t *mission = calloc(1, sizeof(*mission));
    if (!mission) {
        return false;
    }
    mission->campaign           = next_campaign;
    mission->difficulty         = (uint8_t)next_difficulty;
    mission->progress.countdown = 2;
    next_campaign               = (w2_campaign_t){0};
    next_difficulty             = 2;
    map->mission                = mission;
    map->destroy_mission        = free;
    w2_pud_t *pud = map->native_data;
    if (pud && !W2_Legacy() && !mission->campaign.orc) {
        /* level08h overrides the map's two rescue slots. The villagers
         * can be rescued and the seven rebels fight on their own. */
        if (mission->campaign.number == 8) {
            pud->owners[2] = 6;
            pud->owners[4] = 4;
            pud->ai[4]     = W2_AI_LAND;
        }
        /* level10h replaces the captives while creating the original
         * units. A worker trained later cannot count as a prisoner. */
        if (mission->campaign.number == 10) {
            for (int i = 0; i < pud->unit_count; ++i) {
                w2_pud_unit_t *record = &pud->units[i];
                if (record->player == 4 && record->type == MT_PEASANT - 1) {
                    record->type = MT_ATTACK_PEASANT - 1;
                }
            }
        }
    }
    return true;
}

/* only person and computer slots participate in competitive play */
bool                 G_PlayerSide(int owner) {
    const w2_pud_t *pud = level.native_data;
    return pud && owner >= 0 && owner < 8 && (pud->owners[owner] == 4 || pud->owners[owner] == 5);
}

bool                 G_UnitHoldsSide(const mobj_t *unit) {
    return unit->type_id && unit->type_id <= W2_TYPE_COUNT && !(mobjinfo[unit->type_id].w2.attributes & W2_NEUTRAL);
}

/* close any local menu so all network participants finish together */
void                 G_ShowOutcome(outcome_t outcome) {
    if (menuactive) {
        M_ClearMenus();
    }
    W2_ShowResult(outcome == OUTCOME_VICTORY);
}

void                 W2_VictoryReset(void) {
    w2_mission_t *mission = level.mission;
    if (mission) {
        mission->done               = false;
        mission->victory            = false;
        mission->waiting_for_result = false;
        mission->progress           = (w2_progress_t){.countdown = 2};
    }
    level.outcome = OUTCOME_NONE;
}

static void          rescue(mobj_t *unit, const mobj_t *rescuer, w2_mission_t *mission) {
    P_ClearMove(unit);
    unit->attack.target = NULL;
    unit->owner         = rescuer->owner;
    unit->team          = rescuer->team;
    unit->allegiance    = rescuer->allegiance;
    if (unit->info && !(unit->info->traits & MF_NOAUTOTARGET)) {
        unit->traits &= ~MF_NOAUTOTARGET;
    }
    if (mission->campaign.number && unit->owner == consoleplayer) {
        ++mission->progress.rescued;
        if (!W2_Legacy()) {
            unit->w2.escorted = 1;
        }
    }
}

/* the CD routine at 0x44994 scans the ground layer from top left. The spawn flags
 * at 0x8244c extend the near edge by one tile for sea and air targets. */
static bool          ground_unit(const mobj_t *unit) {
    return (unit->traits & MF_MOBILE) && !(unit->traits & (MF_NOBLOCKMAP | MF_FLY)) && !unit->transport.boarded;
}

static const mobj_t *rescuer(const w2_pud_t *pud, const mobj_t *unit, mobj_t *const *units, int count) {
    irect_t       area = w2_target_area(unit);
    int           edge = mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_LAND ? 1 : 2;
    const mobj_t *best = NULL;
    int           cell = 0;
    for (int j = 0; j < count; ++j) {
        const mobj_t *near = units[j];
        if (near->owner >= 8 || pud->owners[near->owner] != 5 || near->remove || near->hp <= 0 || !ground_unit(near)) {
            continue;
        }
        irect_t at = P_MobjCells(near);
        if (at.x < area.x - edge || at.x > area.x + area.w || at.y < area.y - edge || at.y > area.y + area.h || !L_Contains(&level, at.x, at.y)) {
            continue;
        }
        int index = L_Index(&level, at.x, at.y);
        if (!best || index < cell) {
            best = near;
            cell = index;
        }
    }
    return best;
}

/* the OWNR values 6 and 7 change hands on contact. Taking a hall frees the rest of that slot. */
void                 G_MissionTicker(level_t *map, mobj_t *const *units, int *count, hudtext_t *hud, int dt_ms) {
    (void)hud;
    (void)dt_ms;
    const w2_pud_t *pud     = map->native_data;
    w2_mission_t   *mission = map->mission;
    if (!pud || !mission || mission->done || !count) {
        return;
    }
    for (int i = 0; i < *count; ++i) {
        mobj_t *unit  = units[i];
        int     owner = unit->owner;
        if (unit->remove || unit->hp <= 0 || unit->type_id > W2_TYPE_COUNT) {
            continue;
        }
        if (unit->type_id == MT_CIRCLE_OF_POWER && map->cell_solid) {
            /* older save files recorded the circle as a solid building */
            irect_t area = P_MobjCells(unit);
            if (L_Contains(map, area.x, area.y) && map->cell_solid[L_Index(map, area.x, area.y)]) {
                w2_clear_footprint(area.x, area.y, (isize2_t){area.w, area.h});
                P_NavFree(map);
            }
        }
        /* 0x48494 marks the neutral portal for transfer in the final Orc mission */
        bool portal = W2_Legacy() && owner == 15 && unit->type_id == MT_DARK_PORTAL && mission->campaign.orc && mission->campaign.number == W2_LAST_LEVEL;
        if (!portal && (owner >= 8 || (pud->owners[owner] != 6 && pud->owners[owner] != 7))) {
            continue;
        }
        const mobj_t *near = rescuer(pud, unit, units, *count);
        if (!near) {
            continue;
        }
        rescue(unit, near, mission);
        if (mobjinfo[unit->type_id].w2.flags & W2_HALL) {
            for (int k = 0; k < *count; ++k) {
                mobj_t *other = units[k];
                if (other->owner == owner && !other->remove && other->hp > 0 && other->type_id <= W2_TYPE_COUNT) {
                    rescue(other, near, mission);
                }
            }
        }
    }
}

/* network games and the opposing side of elimination missions use
 * 0x47a98 and 0x47cc5. Support craft count towards the score but do
 * not keep the side in play after its last building and fighter fall. */
bool                 W2_EliminationUnit(const mobj_t *unit) {
    switch (unit->type_id) {
    case MT_HUMAN_OIL_TANKER:
    case MT_ORC_OIL_TANKER:
    case MT_HUMAN_TRANSPORT:
    case MT_ORC_TRANSPORT:
    case MT_FLYING_MACHINE:
    case MT_ZEPPELIN:
    case MT_HUMAN_WALL:
    case MT_ORC_WALL:
        return false;
    default:
        return G_UnitHoldsSide(unit);
    }
}

/* the CD routine at 0x47c08 treats the local player differently. An active unit order
 * or construction site postpones elimination. With no mobile units, the
 * player needs 400 gold and one of the producers counted by 0x90540. */
static outcome_t     battle_result(mobj_t *const *units, int count, int me, w2_campaign_t campaign) {
    bool count_all = campaign.number == (campaign.orc ? 14 : 12) || (campaign.number && !W2_Legacy());
    bool deployed  = false;
    bool producer  = false;
    bool foes      = false;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (!unit || unit->remove || unit->hp <= 0 || unit->owner >= 8 || !G_UnitHoldsSide(unit)) {
            continue;
        }
        /* use Wargus TotalNumUnits for defeat on these maps. GetNumOpponents
         * keeps support craft in play and excludes walls on the opposing side. */
        if (count_all) {
            deployed |= unit->owner == me;
            foes     |= unit->owner != me && unit->allegiance == ALLEGIANCE_ENEMY && (W2_Legacy() || G_PlayerSide(unit->owner)) && unit->type_id != MT_HUMAN_WALL && unit->type_id != MT_ORC_WALL;
            continue;
        }
        if (unit->owner != me) {
            if (campaign.number && W2_EliminationUnit(unit)) {
                foes = true;
            }
            continue;
        }
        const production_t *queue = unit->production;
        if (W2_UnderConstruction(unit) || (queue && queue->queue_count && queue->product_class == RTS_PRODUCT_UNIT)) {
            return OUTCOME_NONE;
        }
        int type = unit->type_id;
        if (mobjinfo[type].w2.flags & W2_MOBILE) {
            deployed = true;
        } else if ((mobjinfo[type].w2.flags & W2_HALL) || type == MT_HUMAN_BARRACKS || type == MT_ORC_BARRACKS || type == MT_HUMAN_SHIPYARD || type == MT_ORC_SHIPYARD || (type >= MT_HUMAN_GUARD_TOWER && type <= MT_ORC_CANNON_TOWER)) {
            producer = true;
        }
    }
    if (!deployed) {
        return producer && level.player_resources[me][0] >= 400 ? OUTCOME_NONE : OUTCOME_DEFEAT;
    }
    return foes ? OUTCOME_NONE : OUTCOME_VICTORY;
}

bool                 w2_prisoner(const w2_mission_t *mission, const mobj_t *unit) {
    for (int j = 0; j < 8 && mission->prisoners[j]; ++j) {
        if (unit->id == mission->prisoners[j]) {
            return true;
        }
    }
    return false;
}

/* 0x21888 reads the ground layer under the circle. Passing beside it
 * and crossing it aboard a ship do not constitute an arrival. */
bool                 w2_in_circle(const mobj_t *unit, const mobj_t *circle) {
    if (!circle || !ground_unit(unit)) {
        return false;
    }
    irect_t area = P_MobjCells(circle);
    irect_t cell = P_MobjCells(unit);
    int     edge = W2_Legacy() ? 0 : 1;
    return cell.x >= area.x - edge && cell.x < area.x + area.w + edge && cell.y >= area.y - edge && cell.y < area.y + area.h + edge;
}

unsigned             G_LevelObjectives(mobj_t *const *units, int count) {
    w2_mission_t *mission = level.mission;
    int           me      = consoleplayer;
    if (!mission || mission->done || !level.native_data || (unsigned)me >= 8) {
        return 0;
    }
    /* 0x49184 fires on underflow and resets to 200. A surrender requests
     * an immediate check, preserving the shared network end tic. */
    int  number   = mission->campaign.number;
    bool campaign = number != 0;
    bool escort   = mission->campaign.orc ? number == 2 || number == 6 || number == 24 : number == 2 || number == 9 || number == 10 || number == 15 || number == 17 || number == 20;
    bool trigger  = campaign && !W2_Legacy();
    bool sample   = escort && (trigger || --mission->progress.circle_wait <= 0);
    bool evaluate = trigger || --mission->progress.countdown <= 0;
    if (sample) {
        mission->progress.circle_wait = W2_CIRCLE_PERIOD;
    }
    if (evaluate) {
        mission->progress.countdown = W2_OBJECTIVE_PERIOD;
    } else if (!sample) {
        return 0;
    }

    if (!campaign && netgame && doomcom) {
        unsigned people = 0;
        for (int i = 0; i < count; ++i) {
            const mobj_t *unit = units[i];
            if (!unit->remove && unit->hp > 0 && D_PlayerIsHuman(unit->owner) && W2_EliminationUnit(unit)) {
                people |= 1u << unit->owner;
            }
        }
        mission->waiting_for_result = !(people & (1u << me));
        if (!people) {
            G_EndLevel(OUTCOME_DEFEAT);
            return 0;
        }
        return ELIMINATE_ALL;
    }
    outcome_t battle = evaluate ? battle_result(units, count, me, mission->campaign) : OUTCOME_NONE;
    if (!campaign) {
        if (battle == OUTCOME_DEFEAT) {
            G_EndLevel(OUTCOME_DEFEAT);
        }
        /* the shared engine remembers hostile sides and team alliances */
        return battle == OUTCOME_VICTORY ? ELIMINATE_ALL : ELIMINATE_DEFEAT;
    }

    outcome_t result = number > W2_CAMPAIGN_LEVELS ? w2_portal_objectives(mission, units, count, sample, battle) : w2_tides_objectives(mission, units, count, sample, battle);
    if (!evaluate) {
        return 0;
    }
    if (result != OUTCOME_NONE) {
        G_EndLevel(result);
    } else if (battle == OUTCOME_DEFEAT) {
        G_EndLevel(OUTCOME_DEFEAT);
    }
    return ELIMINATE_DEFEAT;
}
