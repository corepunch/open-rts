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
    CHECK(G_QueueProduct(derrick, product));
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
    CHECK(fixed2_equal(fixed3_xy(derrick->core.position), at) && derrick->core.position.z == 0);
    CHECK(derrick->traits & MF_RESOURCE_SOURCE);
    CHECK(level.resource_vent_count == deposits + 1);
    const resourcevent_t *vent = &level.resource_vents[deposits];
    CHECK(vent->source_id == id && vent->active);
    CHECK(vent->amount == KK_DRILLRIG_OIL && vent->rate == KK_DRILLRIG_RATE);
    CHECK(fixed2_equal(vent->attachment, at));
    P_Ticker();
    CHECK(level.resource_vent_count == deposits + 1);
    return 0;
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    level.width = level.height = 96;
    level.blocked = calloc(96 * 96, 1);
    CHECK(level.blocked);
    RTS_RUN(convert_derrick(MT_SURV_MOBILE_DERRICK, MT_SURV_DRILLRIG, 55, 0,
                            FIXED2_LIT(20, 20)));
    RTS_RUN(convert_derrick(MT_MUTE_MOBILE_DERRICK, MT_MUTE_DRILLRIG, 56, 1,
                            FIXED2_LIT(60, 60)));
    P_FreeLevel(&level);
    puts("PASS: both KKnD mobile derricks convert through production in place and register deposits");
    return 0;
}
