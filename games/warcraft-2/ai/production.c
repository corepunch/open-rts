#include "w2_local.h"

/* research tokens from the paired seven-byte records at CD addresses
 * 0x8135c, 0x813c0, 0x81408, 0x8146c and 0x814a4 */
static const uint8_t research[][2] = {
    {W2_UPGRADE_ARROW1,            W2_UPGRADE_THROWING_AXE1},
    {W2_UPGRADE_ARROW2,            W2_UPGRADE_THROWING_AXE2},
    {W2_UPGRADE_RANGER,            W2_UPGRADE_BERSERKER},
    {W2_UPGRADE_MARKSMANSHIP,      W2_UPGRADE_REGENERATION},
    {W2_UPGRADE_LONGBOW,           W2_UPGRADE_LIGHT_AXES},
    {W2_UPGRADE_RANGER_SCOUTING,   W2_UPGRADE_BERSERKER_SCOUTING},
    {W2_UPGRADE_SWORD1,            W2_UPGRADE_AXE1},
    {W2_UPGRADE_SWORD2,            W2_UPGRADE_AXE2},
    {W2_UPGRADE_HUMAN_SHIELD1,     W2_UPGRADE_ORC_SHIELD1},
    {W2_UPGRADE_HUMAN_SHIELD2,     W2_UPGRADE_ORC_SHIELD2},
    {W2_UPGRADE_BALLISTA1,         W2_UPGRADE_CATAPULT1},
    {W2_UPGRADE_BALLISTA2,         W2_UPGRADE_CATAPULT2},
    {W2_UPGRADE_HUMAN_CANNON1,     W2_UPGRADE_ORC_CANNON1},
    {W2_UPGRADE_HUMAN_CANNON2,     W2_UPGRADE_ORC_CANNON2},
    {W2_UPGRADE_HUMAN_SHIP_ARMOR1, W2_UPGRADE_ORC_SHIP_ARMOR1},
    {W2_UPGRADE_HUMAN_SHIP_ARMOR2, W2_UPGRADE_ORC_SHIP_ARMOR2},
    {W2_UPGRADE_PALADIN,           W2_UPGRADE_OGRE_MAGE},
    {W2_UPGRADE_HEALING,           W2_UPGRADE_BLOODLUST},
    {W2_UPGRADE_EXORCISM,          W2_UPGRADE_RUNES},
    {W2_UPGRADE_FLAME_SHIELD,      W2_UPGRADE_RAISE_DEAD},
    {W2_UPGRADE_SLOW,              W2_UPGRADE_HASTE},
    {W2_UPGRADE_INVISIBILITY,      W2_UPGRADE_WHIRLWIND},
    {W2_UPGRADE_POLYMORPH,         W2_UPGRADE_UNHOLY_ARMOR},
    {W2_UPGRADE_BLIZZARD,          W2_UPGRADE_DEATH_AND_DECAY}
};

/* unit requests in script bytes 0x13..0x20, indexed by the human half of each pair */
static const uint8_t requests[] = {
    MT_PEASANT, MT_FOOTMAN, MT_ARCHER, MT_BALLISTA, MT_KNIGHT, MT_HUMAN_OIL_TANKER, MT_HUMAN_DESTROYER,
    MT_HUMAN_TRANSPORT, MT_BATTLESHIP, MT_GNOMISH_SUBMARINE, MT_MAGE, MT_FLYING_MACHINE, MT_DEMOLITION_SQUAD, MT_GRYPHON_RIDER
};

typedef struct {
    int      race;
    int      owner;
    uint32_t unplaced;
    uint16_t stock[W2_TYPE_COUNT + 1];
    mobj_t  *ready[MT_FORTRESS - MT_FARM + 1];
} town_t;

static bool buy(AiContext *ctx, level_t *map, town_t *town, int kind, int type) {
    const StaticProductDefinition *product = G_ModelProductByClassType(NULL, kind, type);
    if (!product) {
        return false;
    }
    bool    site  = w2_product_is_site(product);
    mobj_t *maker = NULL;
    if (!site) {
        if (kind != RTS_PRODUCT_UNIT && !(ctx->features & AI_FEATURE_RESEARCH)) {
            return false;
        }
        for (int j = 0; j < product->maker_count && !maker; ++j) {
            unsigned index = product->makers[j] - MT_FARM;
            if (index < sizeof(town->ready) / sizeof(*town->ready)) {
                maker = town->ready[index];
            }
        }
        if (!maker) {
            return false;
        }
    }
    if (ctx->game->can_purchase(map, town->owner, product->ui_id) != AI_BUY_OK) {
        return false;
    }
    if (site) {
        if (!ctx->game->purchase(map, town->owner, product->ui_id)) {
            if (type >= MT_FARM && type <= MT_ORC_REFINERY) {
                town->unplaced |= 1u << (type - MT_FARM);
            }
            return false;
        }
    } else {
        if (!G_PlayerBuildProduct(maker, product)) {
            return false;
        }
        town->ready[maker->type_id - MT_FARM] = NULL;
    }
    AiStats *stats = &ctx->teams[town->owner].stats;
    ++stats->purchases;
    P_AiEmit(ctx, AI_EVENT_PURCHASE, town->owner, product->ui_id);
    if (kind == RTS_PRODUCT_UPGRADE) {
        ++stats->upgrades;
        ++stats->research_orders;
        P_AiEmit(ctx, AI_EVENT_RESEARCH, town->owner, product->ui_id);
    }
    return true;
}

static int  basic_type(int type) {
    switch (type) {
    case MT_PALADIN: case MT_OGRE_MAGE: return MT_KNIGHT + type - MT_PALADIN;
    case MT_RANGER: case MT_BERSERKER: return MT_ARCHER + type - MT_RANGER;
    case MT_HUMAN_GUARD_TOWER: case MT_ORC_GUARD_TOWER:
    case MT_HUMAN_CANNON_TOWER: case MT_ORC_CANNON_TOWER: return MT_HUMAN_WATCH_TOWER + ((type - 1) & 1);
    default: return type;
    }
}

static void inventory(town_t *town, mobj_t *const *units, int count) {
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if (unit->remove || unit->hp <= 0 || unit->owner != town->owner || unit->type_id > W2_TYPE_COUNT || w2_guarding(unit)) {
            continue;
        }
        int type = basic_type(unit->type_id);
        ++town->stock[type];
        if (type != unit->type_id && (type == MT_HUMAN_WATCH_TOWER || type == MT_ORC_WATCH_TOWER)) {
            ++town->stock[unit->type_id];
        }
        if (type == MT_KEEP + town->race || type == MT_CASTLE + town->race) {
            ++town->stock[MT_TOWN_HALL + town->race];
        }
        if (type == MT_CASTLE + town->race) {
            ++town->stock[MT_KEEP + town->race];
        }
        if (unit->w2.build_phase == W2_BUILD_TO_SITE && unit->w2.build_type <= W2_TYPE_COUNT) {
            ++town->stock[unit->w2.build_type];
        }
        const production_t *queue = unit->production;
        if (queue && queue->product_class != RTS_PRODUCT_UPGRADE) {
            for (int j = 0; j < queue->queue_count; ++j) {
                int planned = basic_type(P_ProductionItem(queue, j).actor_id);
                if (planned > 0 && planned <= W2_TYPE_COUNT && planned != type) {
                    ++town->stock[planned];
                }
            }
        }
    }
}

/* CD 0x318f0 consumes the first unfilled slot in the unlocked prefix.
 * Repeated buildings are distinct requirements. Losing one reopens a slot. */
static int  next_order(const town_t *town, const uint8_t *list, unsigned limit) {
    uint8_t wanted[MT_ORC_REFINERY + 1] = {0};
    for (unsigned i = 0; i < limit && i < W2_AI_ORDERS && list[i] != 255; ++i) {
        unsigned item = list[i];
        if (item < 128) {
            int type = item + 1 + town->race;
            if (!(town->unplaced & (1u << (type - MT_FARM))) && ++wanted[type] > town->stock[type]) {
                return type;
            }
        } else if (item < 152) {
            int upgrade = research[item - 128][town->race];
            if (!W2_HasResearch(town->owner, upgrade)) {
                /* a permanently forbidden ALOW entry cannot become
                 * available on a later producer turn. Keep rebuilding
                 * and researching the rest of the unlocked plan. */
                if (!W2_Legacy() && g_rulepatch.count) {
                    if (W2_Banned(town->owner, G_ModelProductByClassType(NULL, RTS_PRODUCT_UPGRADE, upgrade))) {
                        continue;
                    }
                    const w2_upgrade_t *step = W2_Upgrade(upgrade);
                    if (step && step->tier == 2 && W2_Banned(town->owner, G_ModelProductByClassType(NULL, RTS_PRODUCT_UPGRADE, upgrade - 1))) {
                        continue;
                    }
                }
                return -upgrade;
            }
        } else {
            int type = (item == 152 ? MT_KEEP : MT_CASTLE) + town->race;
            if (!town->stock[type]) {
                return type;
            }
        }
    }
    return 0;
}

void        w2_script_production(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count, bool think) {
    const w2_pud_t     *pud     = map->native_data;
    const w2_mission_t *mission = map->mission;
    const w2_script_t  *script  = &mission->scripts.player[owner];
    const uint8_t      *data    = pud->programs.data;
    const uint8_t      *header  = data + read_u16_le(data + pud->ai[owner] * 2);
    const uint8_t      *list    = data + read_u16_le(header);
    const uint8_t      *delays  = data + read_u16_le(header + 2);
    town_t              town    = {.race = pud->sides[owner] == 1, .owner = owner};
    bool                due     = false;
    /* the previous counter must exceed the per-building word before a decision */
    for (int i = 0; i < count; ++i) {
        mobj_t *unit = units[i];
        int     type = unit->type_id;
        if (unit->remove || unit->hp <= 0 || unit->owner != owner || type < MT_FARM || type > MT_FORTRESS || unit->production || W2_UnderConstruction(unit)) {
            continue;
        }
        int delay = read_u16_le(delays + 2 * (type - MT_FARM));
        if (delay == UINT16_MAX) {
            continue;
        }
        /* 0x219fd sees one callback per idle program turn, including
         * the callback that first increments the counter from zero */
        if (unit->w2.ai_delay >= (delay + 2) * W2_ORDER_STEP - 1) {
            unit->w2.ai_delay          = 0;
            town.ready[type - MT_FARM] = unit;
            due                        = true;
        } else {
            ++unit->w2.ai_delay;
        }
    }
    if (!think && !due) {
        return;
    }
    inventory(&town, units, count);
    int race = town.race;
    int todo = next_order(&town, list, script->vars[W2_AI_BUILD_LIMIT]);
    int hall = MT_TOWN_HALL + race;
    if (town.stock[MT_PEASANT + race]) {
        if (!town.stock[hall]) {
            buy(ctx, map, &town, RTS_PRODUCT_BUILDING, hall);
        } else {
            if (think) {
                w2_food_t food = w2_food(owner);
                if (food.supply + food.planned <= food.used + food.queued + 3 && food.units < W2_MAX_UNITS && food.buildings < W2_MAX_BUILDINGS) {
                    buy(ctx, map, &town, RTS_PRODUCT_BUILDING, MT_FARM + race);
                }
            }
            /* 0x318f0 skips unplaceable sites. Also do this on producer
             * turns, which need never coincide with a worker decision. */
            while (todo > 0 && W2_Buildable(todo)) {
                uint32_t skipped = town.unplaced;
                if (buy(ctx, map, &town, RTS_PRODUCT_BUILDING, todo) || skipped == town.unplaced) {
                    break;
                }
                todo = next_order(&town, list, script->vars[W2_AI_BUILD_LIMIT]);
            }
        }
    }
    if (think && town.stock[MT_HUMAN_OIL_TANKER + race] && !town.stock[MT_HUMAN_OIL_PLATFORM + race]) {
        buy(ctx, map, &town, RTS_PRODUCT_BUILDING, MT_HUMAN_OIL_PLATFORM + race);
    }
    if (!due) {
        return;
    }
    if (town.stock[MT_PEASANT + race] < script->vars[W2_AI_WORKERS] && buy(ctx, map, &town, RTS_PRODUCT_UNIT, MT_PEASANT + race)) {
        ++town.stock[MT_PEASANT + race];
    }
    if (todo < 0) {
        buy(ctx, map, &town, RTS_PRODUCT_UPGRADE, -todo);
    } else if (todo > 0 && !W2_Buildable(todo)) {
        buy(ctx, map, &town, RTS_PRODUCT_BUILDING, todo);
    }
    if (town.stock[MT_HUMAN_WATCH_TOWER + race]) {
        /* alternate the two tower upgrades in a land skirmish as in
         * land_attack.lua. Recheck the mix after a tower is lost. */
        int  guard  = MT_HUMAN_GUARD_TOWER + race;
        int  cannon = MT_HUMAN_CANNON_TOWER + race;
        bool mix    = !W2_Legacy() && !mission->campaign.number && pud->ai[owner] == W2_AI_LAND;
        if (!mix || town.stock[guard] <= town.stock[cannon] || !buy(ctx, map, &town, RTS_PRODUCT_BUILDING, cannon)) {
            buy(ctx, map, &town, RTS_PRODUCT_BUILDING, guard);
        }
    }
    /* fill empty combat roles before reinforcing the same role */
    for (int pass = 0; pass <= 1; ++pass) {
        for (int i = 1; i < (int)(sizeof(requests) / sizeof(*requests)); ++i) {
            int type = requests[i] + race;
            int have = town.stock[type];
            if ((have != 0) == pass && have < script->vars[W2_AI_WORKERS + i] && buy(ctx, map, &town, RTS_PRODUCT_UNIT, type)) {
                ++town.stock[type];
            }
        }
    }
}
