#include "dark-colony.h"
#include "engine.h"
#include "info.h"
#include "dc_local.h"

/* both campaign and skirmish use the shared economy, combat and production
 * path. Passive guards must keep their authored waypoints until activated. */
static int dc_ai_level(const level_t *map, int owner) {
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

static int dc_ai_owned(int owner, int ui_id) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || owner < 0 || owner >= DC_PLAYER_COUNT) return 0;
    int actor_id = G_ModelActorIdForProduct(product);
    int count = 0;
    if (product->row_id >= 0 && product->row_id < 110)
        count += level.purchases[owner][product->row_id].queued +
                 level.purchases[owner][product->row_id].selected;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *actor = (const mobj_t *)th;
        if (actor->owner != owner || actor->remove || actor->hp <= 0) continue;
        if (DC_ProductActorMatches(actor->type_id, actor_id)) ++count;
        if (product->product_class == RTS_PRODUCT_UNIT && actor->production &&
            actor->production->queue_count > 0 &&
            actor->production->product_class == RTS_PRODUCT_UNIT &&
            actor->production->product_type == product->product_type)
            count += actor->production->queue_count;
    }
    return count;
}

/* EXP.EXE done_troops, 0x4775f3. A high weight makes a class reach
 * saturation sooner. The first minimum in dependency order wins ties. */
static int dc_ai_preferred(int owner, const uint8_t *weights) {
    static const int rows[2][4] = {
        {DC_UI_TROOPER, DC_UI_REAPER,  DC_UI_BARRAGER, DC_UI_SARGE},
        {DC_UI_GRAY,    DC_UI_SYDEMON, DC_UI_ATRIL,    DC_UI_GORREM}
    };
    int race  = DC_PlayerRace(owner) == 1;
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

static int dc_ai_can_purchase(const level_t *map, int owner, int ui_id) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || product->faction != DC_PlayerRace(owner) ||
        !G_ModelProductAvailable(NULL, owner, product)) return AI_BUY_BLOCKED;
    if (product->product_class != RTS_PRODUCT_UPGRADE && !G_FindProducer(owner, product))
        return AI_BUY_BLOCKED;
    const uint8_t *weights = DC_ArmyWeights(map, owner);
    if (weights && product->product_class == RTS_PRODUCT_UNIT && product->product_type >= 0 && product->product_type < 16) {
        int type = product->product_type % 8;
        if ((type == 0 || (type >= 2 && type <= 4)) && dc_ai_preferred(owner, weights) != ui_id) {
            return AI_BUY_BLOCKED;
        }
    }
    return map->player_resources[owner][0] < product->cost ?
        AI_BUY_NEED_CREDITS : AI_BUY_OK;
}

static bool dc_ai_purchase(level_t *map, int owner, int ui_id) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if (!product || product->row_id < 0 || product->row_id >= 110) return false;
    int before = map->purchases[owner][product->row_id].selected;
    DC_SelectPurchase(owner, ui_id, false);
    if (map->purchases[owner][product->row_id].selected <= before) return false;
    DC_SubmitPurchases(owner);
    return true;
}

static bool dc_ai_is_base(const mobj_t *unit) {
    return unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE &&
           (unit->traits & MF_MOBILE) == 0 && unit->owner < DC_PLAYER_COUNT;
}

/* scripted forces can be activated without a city. They have no
 * production rally or base for the ordinary wave planner. Leave patrols
 * intact and give unassigned attackers an objective. */
static void dc_ai_raid(level_t *map, int owner, mobj_t *const *units, int count) {
    if (DC_LevelSkirmish(map)) {
        return;
    }
    const mobj_t *target = NULL;
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0) {
            continue;
        }
        if (unit->owner == owner && dc_ai_is_base(unit)) {
            return;
        }
        if (unit->owner || !G_UnitHoldsSide(unit) || unit->capturable || (map->peace[owner] & UINT32_C(0x40000000))) {
            continue;
        }
        if (!target || unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED || unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED) {
            target = unit;
        }
    }
    if (!target) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        if (unit->owner != owner || unit->remove || unit->hp <= 0 || unit->waypoints.count || unit->attack.target || P_HasMoveOrder(unit) || (unit->traits & (MF_MOBILE | MF_ATTACK)) != (MF_MOBILE | MF_ATTACK)) {
            continue;
        }
        P_MoveUnitTo(map, unit, fixed3_xy(target->core.position));
    }
}

static const AiGameInterface dc_ai_interface = {
    .name = "dark-colony",
    .features = AI_FEATURE_ALL,
    .player_level = dc_ai_level,
    .owned = dc_ai_owned,
    .can_purchase = dc_ai_can_purchase,
    .purchase = dc_ai_purchase,
    .is_base = dc_ai_is_base,
    .tactics = dc_ai_raid,
};

const AiGameInterface *G_AiInterface(void) {
    return &dc_ai_interface;
}

/* 0x401694/0x4016a0 set the owner's credit multiplier to 0x200 for AI+ and
 * 0x100 for AI; 0x412daa scales non-human owners' credits by it. */
void DC_ApplyAiIncome(level_t *map, const dc_skirmish_t *setup) {
    if (!map || !setup) return;
    for (int i = 0; i < DC_PLAYER_COUNT; ++i)
        map->income_scale[i] = setup->players[i].type == DC_PLAYER_AI_PLUS ? 0x200 : 0;
}
