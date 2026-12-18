#include "dark-colony.h"
#include "engine.h"
#include "info.h"
#include "dc_local.h"

/* guards retain authored waypoints. Active owners share movement and
 * combat, with a choice of economy for the single-player campaigns. */
static int  dc_ai_level(const level_t *map, int owner)                                      {
    const dc_skirmish_t *setup = DC_LevelSkirmish(map);
    if ((unsigned)owner >= DC_PLAYER_COUNT || D_PlayerIsHuman(owner)) {
        return AI_LEVEL_NONE;
    }
    if (!setup) {
        return map_has_ai(map, owner) ? AI_LEVEL_NORMAL : AI_LEVEL_NONE;
    }
    switch (setup->players[owner].type) {
    case DC_PLAYER_AI: return AI_LEVEL_NORMAL;
    case DC_PLAYER_AI_PLUS: return AI_LEVEL_PLUS;
    default: return AI_LEVEL_NONE;
    }
}

static int  dc_ai_owned(int owner, int ui_id)                                               {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || (unsigned)owner >= DC_PLAYER_COUNT) {
        return 0;
    }
    int actor_id = G_ModelActorIdForProduct(product);
    int count    = 0;
    if ((unsigned)product->row_id < DC_DEPEND_ROWS) {
        count += level.purchases[owner][product->row_id].queued + level.purchases[owner][product->row_id].selected;
    }
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *actor = (const mobj_t *)th;
        if (th->function != P_MobjThinker || actor->owner != owner || actor->remove || actor->hp <= 0) {
            continue;
        }
        bool deployed = (ui_id == DC_UI_FIRESTORM && actor->native_type_id == DC_TYPE_FIRESTORM_TOWER) || (ui_id == DC_UI_XENOWORT && actor->native_type_id == DC_TYPE_XENOWORT_TOWER);
        if (DC_ProductActorMatches(actor->type_id, actor_id) || (deployed && DC_KrustyEconomy(&level))) {
            ++count;
        }
        if (product->product_class == RTS_PRODUCT_UNIT && actor->production && actor->production->queue_count > 0 && actor->production->product_class == RTS_PRODUCT_UNIT && actor->production->product_type == product->product_type) {
            count += actor->production->queue_count;
        }
    }
    return count;
}

/* EXP.EXE done_troops, 0x4775f3. A high weight makes a class reach
 * saturation sooner. The first minimum in dependency order wins ties. */
static int  dc_ai_preferred(int owner, const uint8_t *weights)                              {
    static const int rows[2][4] = {
        {DC_UI_TROOPER, DC_UI_REAPER,  DC_UI_BARRAGER, DC_UI_SARGE},
        {DC_UI_GRAY,    DC_UI_SYDEMON, DC_UI_ATRIL,    DC_UI_GORREM}
    };
    int race  = DC_PlayerRace(owner) == DC_RACE_GRAY;
    int best  = -1;
    int score = INT_MAX;
    for (int i = 0; i < 4; ++i) {
        int                            id      = rows[race][i];
        const StaticProductDefinition *product = G_ModelProductByUIId(NULL, id);
        if (!product || !G_ModelProductAvailable(NULL, owner, product) || !G_FindProducer(owner, product)) {
            continue;
        }
        int value = dc_ai_owned(owner, id) * weights[i];
        if (value < score) {
            score = value;
            best  = id;
        }
    }
    return best;
}

static int  dc_ai_can_purchase(const level_t *map, int owner, int ui_id)                    {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || product->faction != DC_PlayerRace(owner) || !G_ModelProductAvailable(NULL, owner, product)) {
        return AI_BUY_BLOCKED;
    }
    if (product->product_class != RTS_PRODUCT_UPGRADE && !G_FindProducer(owner, product)) {
        return AI_BUY_BLOCKED;
    }
    const uint8_t *weights = DC_ArmyWeights(map, owner);
    if (weights && !DC_KrustyEconomy(map) && product->product_class == RTS_PRODUCT_UNIT && (unsigned)product->product_type < DC_TYPE_EXO_CENTER) {
        int type = product->product_type % DC_TYPE_GRAY;
        if ((type == DC_TYPE_TROOPER || (type >= DC_TYPE_REAPER && type <= DC_TYPE_SARGE)) && dc_ai_preferred(owner, weights) != ui_id) {
            return AI_BUY_BLOCKED;
        }
    }
    return map->player_resources[owner][0] < product->cost ? AI_BUY_NEED_CREDITS : AI_BUY_OK;
}

static bool dc_ai_purchase(level_t *map, int owner, int ui_id)                              {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || (unsigned)product->row_id >= DC_DEPEND_ROWS) {
        return false;
    }
    int before = map->purchases[owner][product->row_id].selected;
    DC_SelectPurchase(owner, ui_id, false);
    if (map->purchases[owner][product->row_id].selected <= before) {
        return false;
    }
    DC_SubmitPurchases(owner);
    return true;
}

/* done_troops 0x4775f3. The four AIMSG multipliers affect infantry,
 * walkers, artillery and heavy infantry. A tie keeps the earlier row. */
static int  dc_ai_force(const level_t *map, int owner, const AiDoctrine *army, int *choice) {
    const uint8_t *weights = DC_ArmyWeights(map, owner);
    int            minimum = INT_MAX;
    int            troops  = 0;
    *choice = -1;
    for (int i = 0; i < army->roster_count; ++i) {
        int                            id      = army->roster[i].product;
        int                            weight  = army->roster[i].weight;
        int                            count   = dc_ai_owned(owner, id);
        const StaticProductDefinition *product = G_ModelProductByUIId(NULL, id);
        if (!product) {
            continue;
        }
        int type = product->product_type;
        if (type >= DC_TYPE_GRAY && type < DC_TYPE_EXO_CENTER) {
            type -= DC_TYPE_GRAY;
        }
        if (type == DC_TYPE_TROOPER || (type >= DC_TYPE_REAPER && type <= DC_TYPE_OSPREY)) {
            troops += count;
            if (weights && type != DC_TYPE_OSPREY) {
                weight = weights[type == DC_TYPE_TROOPER ? 0 : type - 1];
            }
        }
        if (count * weight < minimum && dc_ai_can_purchase(map, owner, id) != AI_BUY_BLOCKED) {
            minimum = count * weight;
            *choice = id;
        }
    }
    return troops;
}

/* EXP ai_tick 0x424da1 visits every seat at clock four, then cycles
 * through all eight slots. Derive time from leveltime for replay/load. */
static bool dc_ai_economy(AiContext *ctx, level_t *map, int owner)                          {
    if (!DC_KrustyEconomy(map) || R_Rules() != &g_ruleset) {
        return false;
    }
    enum { SLOT_CLOCKS = 4 };
    int64_t slot   = (int64_t)leveltime * 1000 / (SLOT_CLOCKS * WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t before = ((int64_t)leveltime - 1) * 1000 / (SLOT_CLOCKS * WORLD_CLOCK_MS * RTS_TICRATE);
    if (slot == before || (slot != 1 && (slot - 1) % DC_PLAYER_COUNT != owner)) {
        return true;
    }
    // ai_player_tick 0x424c23 draws even when the descriptor has only one task.
    (void)P_DC_Random();
    const faction_t *side = R_OwnerFaction(map, owner);
    if (!side) {
        return true;
    }
    int choice = -1;
    int troops = dc_ai_force(map, owner, &side->doctrine, &choice);
    /* satisfy_build_goals 0x478f18 issues one action. Unavailable
     * modules are skipped, insufficient money stalls the current goal. */
    for (int i = 0; i < side->opening_count; ++i) {
        const AiStep *goal = &side->opening[i];
        int           id   = goal->product;
        if (id == DC_UI_TROOPER || id == DC_UI_GRAY) {
            if (troops >= goal->count || DC_TroopLimitReached(owner)) {
                continue;
            }
            id = choice;
        } else if (dc_ai_owned(owner, id) >= goal->count || dc_ai_can_purchase(map, owner, id) == AI_BUY_BLOCKED) {
            continue;
        }
        if (id >= 0 && dc_ai_can_purchase(map, owner, id) == AI_BUY_OK && dc_ai_purchase(map, owner, id)) {
            ++ctx->teams[owner].stats.purchases;
            P_AiEmit(ctx, AI_EVENT_PURCHASE, owner, id);
        }
        return true;
    }
    return true;
}

static bool dc_ai_is_base(const mobj_t *unit)                                               {
    return unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE && (unit->traits & MF_MOBILE) == 0 && unit->owner < DC_PLAYER_COUNT;
}

/* EXP 0x47c0fe tries a live vent on one of four draws. The alternative
 * samples walkable cells. Bound attempts to one cycle of the random table. */
static void dc_ai_scout(level_t *map, mobj_t *unit)                                         {
    enum { VENT_DRAW = 4, DRAW_COUNT = 256 };
    if (!(P_DC_Random() % VENT_DRAW)) {
        const resourcevent_t *pick    = NULL;
        unsigned              samples = 0;
        for (int i = 0; i < map->resource_vent_count; ++i) {
            const resourcevent_t *vent = &map->resource_vents[i];
            if (vent->active && vent->amount > 0 && vent->rate > 0) {
                ++samples;
                if (P_DC_Random() % DRAW_COUNT < DRAW_COUNT / samples) {
                    pick = vent;
                }
            }
        }
        if (pick) {
            P_MoveUnitTo(map, unit, fixed2_cell_center(pick->cell));
            return;
        }
    }
    for (int i = 0; i < DRAW_COUNT / 2; ++i) {
        int x = P_DC_Random() % map->width;
        int y = P_DC_Random() % map->height;
        if (L_IsWalkable(map, x, y)) {
            P_MoveUnitTo(map, unit, fixed2_cell_center((ivec2_t){x, y}));
            return;
        }
    }
}

/* scripted forces can be activated without a city. They have no
 * production rally or base for the ordinary wave planner. Leave patrols
 * intact and give unassigned attackers an objective. */
static void dc_ai_raid(level_t *map, int owner, mobj_t *const *units, int count)            {
    if (DC_LevelSkirmish(map) || (map->peace[owner] & DC_PLAYER_SIGHT)) {
        return;
    }
    const mobj_t *eye    = NULL;
    const mobj_t *target = NULL;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (unit->owner == owner && !unit->remove && unit->hp > 0) {
            if (dc_ai_is_base(unit)) {
                return;
            }
            eye = unit;
        }
    }
    if (!eye) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0) {
            continue;
        }
        if (unit->owner != DC_TEAM_PLAYER || !G_UnitHoldsSide(unit) || unit->capturable) {
            continue;
        }
        /* fixed SCN installations can carry the mobile harvester trait */
        bool fixed = unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED || unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED;
        if (fixed || (!target && (!(unit->traits & MF_MOBILE) || P_VisibleTo(eye, unit)))) {
            target = unit;
        }
    }
    mobj_t *scout = NULL;
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (unit->owner != owner || unit->remove || unit->hp <= 0 || unit->waypoints.count || unit->attack.target || (unit->traits & (MF_MOBILE | MF_ATTACK)) != (MF_MOBILE | MF_ATTACK)) {
            continue;
        }
        if (!target) {
            if (P_HasMoveOrder(unit)) {
                return;
            }
            if (!scout || unit->speed > scout->speed) {
                scout = unit;
            }
        } else if (!P_HasMoveOrder(unit)) {
            P_MoveUnitTo(map, unit, fixed3_xy(target->core.position));
        }
    }
    if (scout && map->width > 0 && map->height > 0) {
        /* sample EXP ai_tick 0x424da1 on the shared think cadence */
        enum { SLOT_CLOCKS = 4 };
        int64_t slot   = (int64_t)leveltime * 1000 / (SLOT_CLOCKS * WORLD_CLOCK_MS * RTS_TICRATE);
        int64_t before = ((int64_t)leveltime - AI_THINK_INTERVAL_TICKS) * 1000 / (SLOT_CLOCKS * WORLD_CLOCK_MS * RTS_TICRATE);
        if (slot != before && (slot == 1 || (slot - 1) % DC_PLAYER_COUNT == owner)) {
            dc_ai_scout(map, scout);
        }
    }
}

static const AiGameInterface dc_ai_interface = {
    .name            = "dark-colony",
    .features        = AI_FEATURE_ALL,
    .after_mission   = true,
    .player_level    = dc_ai_level,
    .plan            = DC_AiPlan,
    .owned           = dc_ai_owned,
    .can_purchase    = dc_ai_can_purchase,
    .purchase        = dc_ai_purchase,
    .is_base         = dc_ai_is_base,
    .production_tick = dc_ai_economy,
    .tactics         = dc_ai_raid,
};

const AiGameInterface *G_AiInterface(void) {
    return &dc_ai_interface;
}

/* 0x401694/0x4016a0 set the owner's credit multiplier to 0x200 for AI+ and
 * 0x100 for AI; 0x412daa scales non-human owners' credits by it. */
void DC_ApplyAiIncome(level_t *map, const dc_skirmish_t *setup) {
    if (!map || !setup) {
        return;
    }
    for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
        map->income_scale[i] = setup->players[i].type == DC_PLAYER_AI_PLUS ? 0x200 : 0;
    }
}
