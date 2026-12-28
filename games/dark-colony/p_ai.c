#include "dark-colony.h"
#include "engine.h"
#include "info.h"
#include "dc_local.h"

/* guards retain authored waypoints. All autonomous seats use Krusty. */
static int  dc_ai_level(const level_t *map, int owner)                                                              {
    const dc_skirmish_t *setup = DC_LevelSkirmish(map);
    if ((unsigned)owner >= DC_PLAYER_COUNT || D_PlayerIsHuman(owner)) {
        return AI_LEVEL_NONE;
    }
    if (netgame && owner < doomcom->numplayers) {
        return AI_LEVEL_NORMAL;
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

static int  dc_ai_owned(int owner, int ui_id)                                                                       {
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
        if (DC_ProductActorMatches(actor->type_id, actor_id)) {
            ++count;
        }
        if (product->product_class == RTS_PRODUCT_UNIT && actor->production) {
            for (int slot = 0; slot < actor->production->queue_count; ++slot) {
                count += P_ProductionItem(actor->production, slot).actor_id == actor_id;
            }
        }
    }
    return count;
}

static int  dc_ai_can_purchase(const level_t *map, int owner, int ui_id)                                            {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || product->faction != DC_PlayerRace(owner) || !G_ModelProductAvailable(NULL, owner, product)) {
        return AI_BUY_BLOCKED;
    }
    if (product->product_class != RTS_PRODUCT_UPGRADE && !G_FindProducer(owner, product)) {
        return AI_BUY_BLOCKED;
    }
    return map->player_resources[owner][0] < product->cost ? AI_BUY_NEED_CREDITS : AI_BUY_OK;
}

static bool dc_ai_purchase(level_t *map, int owner, int ui_id)                                                      {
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
static int  dc_ai_force(const level_t *map, int owner, const AiDoctrine *army, const int *roster_only, int *choice) {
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
        if ((unsigned)type < DC_AI_CLASSES) {
            count += roster_only[type];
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

void        DC_KrustyPurchase(AiContext *ctx, level_t *map, int owner, const int *roster_only)                      {
    const faction_t *side = R_OwnerFaction(map, owner);
    if (!side) {
        return;
    }
    int choice = -1;
    int troops = dc_ai_force(map, owner, &side->doctrine, roster_only, &choice);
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
        } else if (dc_ai_owned(owner, id) >= goal->count) {
            // is_building 0x47735a waits for the module to finish. A
            // paid foundation satisfies the ownership check only.
            const StaticProductDefinition *product = G_ModelProductByUIId(NULL, id);
            if (product && product->product_class == RTS_PRODUCT_BUILDING && !DC_PrerequisiteMet(owner, product->row_id)) {
                return;
            }
            continue;
        } else if (dc_ai_can_purchase(map, owner, id) == AI_BUY_BLOCKED) {
            continue;
        }
        if (id >= 0 && dc_ai_can_purchase(map, owner, id) == AI_BUY_OK && dc_ai_purchase(map, owner, id)) {
            ++ctx->teams[owner].stats.purchases;
            P_AiEmit(ctx, AI_EVENT_PURCHASE, owner, id);
        }
        return;
    }
}

static bool dc_ai_is_base(const mobj_t *unit)                                                                       {
    return unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE && (unit->traits & MF_MOBILE) == 0 && unit->owner < DC_PLAYER_COUNT;
}

/* EXP 0x424da1 visits every seat on clock four, then one per
 * four clocks, including inactive seats. The game owns each unit's job. */
static bool dc_ai_tick(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count, bool think)        {
    (void)think;
    if (R_Rules() != &g_ruleset) {
        return false;
    }
    enum { SLOT_CLOCKS = 4 };
    int64_t slot   = (int64_t)leveltime * 1000 / (SLOT_CLOCKS * WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t before = ((int64_t)leveltime - 1) * 1000 / (SLOT_CLOCKS * WORLD_CLOCK_MS * RTS_TICRATE);
    if (ctx->features && slot != before && (slot == 1 || (slot - 1) % DC_PLAYER_COUNT == owner)) {
        /* EXP 0x424d3f draws even for passive_eval (zero weight).
         * A human or an empty seat has no descriptor and consumes none. */
        bool active = ctx->teams[owner].level != AI_LEVEL_NONE;
        if (active || DC_SeatAI(map, owner) == DC_AI_GUARD) {
            (void)P_DC_Random();
        }
        if (active) {
            DC_KrustyTurn(ctx, map, owner, units, count);
        }
    }
    return true;
}

static bool dc_ai_busy(const mobj_t *unit)                                                                          {
    return unit && R_Rules() == &g_ruleset;
}

static const AiGameInterface dc_ai_interface = {
    .name          = "dark-colony",
    .features      = AI_FEATURE_ALL,
    .after_production = true,
    .script_idle   = true,
    .player_level  = dc_ai_level,
    .owned         = dc_ai_owned,
    .can_purchase  = dc_ai_can_purchase,
    .purchase      = dc_ai_purchase,
    .is_base       = dc_ai_is_base,
    .is_anchor     = dc_ai_is_base,
    .is_busy       = dc_ai_busy,
    .script        = dc_ai_tick,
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
