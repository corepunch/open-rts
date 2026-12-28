#include "engine.h"
#include "kknd.h"
#include "info.h"
#include "t_local.h"

#define CHECK(c) RTS_CHECK(c, "kknd derrick conversion", #c)

static int convert_derrick(uint16_t derrick_type, uint16_t rig_type, int ui_id,
                           int owner, fixed2_t at) {
    mobj_t *derrick = P_SpawnMobj(fixed3_from_fixed2(at, 0), derrick_type);
    CHECK(derrick);
    derrick->owner = derrick->team = owner;
    derrick->allegiance = owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER;

    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    CHECK(product && product->product_type == rig_type && product->makers[0] == derrick_type);
    uint32_t id = derrick->id;
    /* A mobile derrick cannot create a fresh deposit. */
    CHECK(!G_QueueProduct(derrick, product) && !derrick->production);
    int index = level.resource_vent_count++;
    resourcevent_t *vent = &level.resource_vents[index];
    ivec2_t cell = fixed2_cell(at);
    *vent = (resourcevent_t){.fixed_site = true, .attachment = fixed2_cell_center(cell),
        .cell = {cell.x - 1, cell.y - 1}, .footprint = {3, 3}, .rate = KK_DRILLRIG_RATE};
    CHECK(!G_QueueProduct(derrick, product));
    vent->amount = 25000;
    CHECK(G_QueueProduct(derrick, product));
    /* Leaving during planting must not create a rig at either endpoint. */
    derrick->core.position.x += FIXED_ONE;
    G_ProductionTicker(G_ModelProductTrainingTimeMs(product));
    CHECK(!derrick->production && derrick->type_id == derrick_type);
    CHECK(!vent->active && !vent->source_id && vent->amount == 25000);
    derrick->core.position.x -= FIXED_ONE;
    CHECK(G_QueueProduct(derrick, product));
    CHECK(!G_QueueProduct(derrick, product));
    CHECK(derrick->production && derrick->production->actor_id == rig_type);
    int build_ms = G_ModelProductTrainingTimeMs(product);
    CHECK(build_ms == 75 * 40);
    int deposits = level.resource_vent_count;
    G_ProductionTicker(build_ms - 1);
    P_Ticker();
    CHECK(derrick->type_id == derrick_type && derrick->production);
    CHECK(!(derrick->traits & MF_RESOURCE_SOURCE) && level.resource_vent_count == deposits);
    G_ProductionTicker(1);
    P_Ticker();
    CHECK(P_MobjById(id) == derrick && derrick->type_id == rig_type && !derrick->production);
    CHECK(derrick->owner == owner && derrick->team == owner);
    CHECK(fixed2_equal(fixed3_xy(derrick->core.position), vent->attachment));
    CHECK(derrick->traits & MF_RESOURCE_SOURCE);
    CHECK(level.resource_vent_count == deposits);
    CHECK(vent->source_id == id && vent->active);
    CHECK(vent->amount == 25000 && vent->rate == KK_DRILLRIG_RATE);
    vent->amount -= 375;
    mobj_t *replacement = P_SpawnMobj(fixed3_from_fixed2(at, 0), derrick_type);
    CHECK(replacement);
    replacement->owner = replacement->team = owner;
    replacement->allegiance = derrick->allegiance;
    CHECK(!G_QueueProduct(replacement, product));
    P_RemoveMobj(derrick);
    P_Ticker();
    CHECK(!vent->active && !vent->source_id && vent->amount == 24625);
    CHECK(G_QueueProduct(replacement, product));
    G_ProductionTicker(build_ms);
    P_Ticker();
    CHECK(vent->source_id == replacement->id && vent->active && vent->amount == 24625);
    CHECK(level.resource_vent_count == deposits);

    /* A last, partial load only belongs to the new rig's allies. */
    mobj_t *truck = P_SpawnMobj(fixed3_from_fixed2(vent->attachment, 0),
                                 owner ? MT_MUTE_OIL_TANKER : MT_SURV_OIL_TANKER);
    CHECK(truck);
    truck->owner = truck->team = 1 - owner;
    truck->allegiance = owner ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    CHECK(!P_VentOpenTo(&level, vent, truck));
    truck->owner = truck->team = owner;
    truck->allegiance = replacement->allegiance;
    CHECK(P_VentOpenTo(&level, vent, truck));
    /* A docked tanker takes one unit every 40 ms, with a 500-unit cap.
     * No power station exists here. A full tanker must leave 7 in stock. */
    vent->amount = 507;
    CHECK(P_HarvestUnitTo(&level, truck, vent->attachment));
    for (int tick = 0; tick < 10 * RTS_TICRATE && truck->harvest.phase != HARVEST_PHASE_MINING; ++tick)
        P_Ticker();
    CHECK(truck->harvest.phase == HARVEST_PHASE_MINING && !truck->harvest.cargo);
    for (int tick = 1; tick <= (500 * 40 + RTS_TICK_MS - 1) / RTS_TICK_MS; ++tick) {
        P_Ticker();
        CHECK(truck->harvest.cargo == tick * RTS_TICK_MS / 40);
        CHECK(vent->amount + truck->harvest.cargo == 507);
    }
    CHECK(vent->active && vent->amount == 7 && truck->harvest.cargo == 500);
    P_RemoveMobj(truck);
    P_Ticker();
    truck = P_SpawnMobj(fixed3_from_fixed2(vent->attachment, 0),
                        owner ? MT_MUTE_OIL_TANKER : MT_SURV_OIL_TANKER);
    CHECK(truck);
    truck->owner = truck->team = owner;
    truck->allegiance = replacement->allegiance;
    CHECK(P_HarvestUnitTo(&level, truck, vent->attachment));
    for (int tick = 0; tick < 10 * RTS_TICRATE && vent->active; ++tick) P_Ticker();
    CHECK(vent->amount == 0 && !vent->active && truck->harvest.cargo == 7);
    CHECK(vent->source_id == replacement->id && !replacement->remove);
    return 0;
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    level.width = level.height = 96;
    level.blocked = calloc(96 * 96, 1);
    level.resource_vents = calloc(2, sizeof(*level.resource_vents));
    CHECK(level.blocked && level.resource_vents);
    RTS_RUN(convert_derrick(MT_SURV_MOBILE_DERRICK, MT_SURV_DRILLRIG, 55, 0,
                            FIXED2_LIT(20, 20)));
    RTS_RUN(convert_derrick(MT_MUTE_MOBILE_DERRICK, MT_MUTE_DRILLRIG, 56, 1,
                            FIXED2_LIT(60, 60)));
    P_FreeLevel(&level);
    puts("PASS: both KKnD derricks require stocked patches and preserve oil across rig replacement");
    return 0;
}
