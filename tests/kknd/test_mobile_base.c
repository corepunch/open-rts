#include "engine.h"
#include "kknd.h"
#include "info.h"
#include "t_local.h"

#define CHECK(c) RTS_CHECK(c, "kknd mobile base", #c)

static mobj_t *spawn(uint16_t type, int owner, int team, fixed2_t at) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(at, 0), type);
    if (unit) {
        unit->owner = owner;
        unit->team = team;
        unit->allegiance = owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER;
    }
    return unit;
}

static int check_deployment(uint16_t mobile_type, uint16_t base_type, int deploy_ui,
                            int base_ui, int industry_ui, int other_base_ui,
                            int other_industry_ui, int owner, int team,
                            fixed2_t blocked_at, fixed2_t deploy_at) {
    const StaticProductDefinition *deploy = G_ModelProductByUIId(NULL, deploy_ui);
    const StaticProductDefinition *base_product = G_ModelProductByUIId(NULL, base_ui);
    const StaticProductDefinition *industry = G_ModelProductByUIId(NULL, industry_ui);
    const StaticProductDefinition *other_base = G_ModelProductByUIId(NULL, other_base_ui);
    const StaticProductDefinition *other_industry = G_ModelProductByUIId(NULL, other_industry_ui);
    CHECK(deploy && deploy->product_type == base_type && deploy->cost == 0);
    CHECK(G_ModelProductTrainingTimeMs(deploy) == 0);
    CHECK(base_product && industry && other_base && other_industry);

    mobj_t *blocked = spawn(mobile_type, owner, team, blocked_at);
    CHECK(blocked);
    blocked->hp -= 777;
    int hp = blocked->hp;
    int credits = level.player_resources[owner][0];
    uint32_t blocked_id = blocked->id;
    fixed3_t blocked_position = blocked->core.position;
    ivec2_t center = fixed2_cell(fixed3_xy(blocked->core.position));
    size_t blocked_cell = L_Index(&level, center.x, center.y);
    level.blocked[blocked_cell] = 1;
    CHECK(!G_QueueProduct(blocked, deploy) && !blocked->production);
    CHECK(blocked->type_id == mobile_type && blocked->id == blocked_id);
    CHECK(blocked->hp == hp && level.player_resources[owner][0] == credits);
    CHECK(memcmp(&blocked->core.position, &blocked_position, sizeof(blocked_position)) == 0);
    level.blocked[blocked_cell] = 0;
    level.cell_solid[blocked_cell] = 1;
    CHECK(!G_QueueProduct(blocked, deploy) && !blocked->production);
    level.cell_solid[blocked_cell] = 0;

    mobj_t *mobile = spawn(mobile_type, owner, team, fixed2_add(blocked_at, FIXED2_LIT(10, 0)));
    mobj_t *base = spawn(mobile_type, owner, team, deploy_at);
    CHECK(mobile && base);
    base->hp -= 913;
    base->traits |= MF_SELECTED;
    hp = base->hp;
    credits = level.player_resources[owner][0];
    uint32_t id = base->id;
    fixed3_t position = base->core.position;
    CHECK(!G_PlaceProduct(base, deploy, (ivec2_t){40, 40}));
    ticcmd_t command = {.order = TC_ORDER, .target = id, .count = 1, .units = {id}};
    G_RunTiccmd(owner, &command);
    CHECK(!base->production && !P_HasMoveOrder(base));
    CHECK(P_MobjById(id) == base && base->type_id == base_type);
    CHECK(base->owner == owner && base->team == team && base->hp == hp);
    CHECK((base->traits & MF_SELECTED) && level.player_resources[owner][0] == credits);
    CHECK(memcmp(&base->core.position, &position, sizeof(position)) == 0);

    credits = level.player_resources[owner][0];
    CHECK(!G_QueueProduct(mobile, base_product));
    CHECK(!G_QueueProduct(mobile, industry));
    CHECK(level.player_resources[owner][0] == credits);

    CHECK(!G_QueueProduct(base, other_base));
    CHECK(!G_QueueProduct(base, other_industry));
    CHECK(G_ModelProductByClassType(NULL, RTS_PRODUCT_BUILDING, base_type) == base_product);
    CHECK(base_product->cost == 1000 && G_ModelProductTrainingTimeMs(base_product) == 25000);
    CHECK(G_QueueProduct(base, base_product));
    CHECK(level.player_resources[owner][0] == credits - base_product->cost);
    CHECK(G_ProductionTicker(25000) && !base->production);
    CHECK(G_CountPlannedActors(owner, base_type) == 2);
    credits = level.player_resources[owner][0];
    CHECK(G_QueueProduct(base, industry));
    CHECK(level.player_resources[owner][0] == credits - industry->cost);

    /* A button order also consumes the vehicle when the treasury is empty. */
    level.player_resources[owner][0] = 0;
    command = (ticcmd_t){.order = TC_BUILD, .product = deploy_ui, .count = 1, .units = {mobile->id}};
    G_RunTiccmd(owner, &command);
    CHECK(mobile->type_id == base_type && !mobile->production && !level.player_resources[owner][0]);
    return 0;
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    CHECK(!G_ModelProductByUIId(NULL, 34) && !G_ModelProductByUIId(NULL, 35));
    level.width = level.height = 96;
    level.blocked = calloc(96 * 96, 1);
    level.cell_solid = calloc(96 * 96, 1);
    CHECK(level.blocked && level.cell_solid);
    level.player_resources[0][0] = level.player_resources[1][0] = 20000;

    RTS_RUN(check_deployment(MT_SURV_MOBILE_OUTPOST, MT_SURV_OUTPOST, 57, 40, 42,
                             41, 43, 0, 3, FIXED2_LIT(12, 12), FIXED2_LIT(30, 30)));
    RTS_RUN(check_deployment(MT_MUTE_CLANHALL_WAGON, MT_MUTE_CLANHALL, 58, 41, 43,
                             40, 42, 1, 4, FIXED2_LIT(58, 58), FIXED2_LIT(72, 72)));
    P_FreeLevel(&level);
    puts("PASS: KKnD mobile bases deploy in place and only established bases produce buildings");
    return 0;
}
