#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c, "StarCraft auto-target priority", #c)

static mobj_t *spawn(int type, fixed2_t at, int owner) {
    mobj_t *u = P_SpawnMobj(fixed3_from_fixed2(at, 0), (uint16_t)type);
    if (u) {
        u->owner = u->team = (uint8_t)owner;
        u->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    }
    return u;
}

static void make_foundation(mobj_t *building) {
    building->production = calloc(1, sizeof(*building->production));
    if (!building->production) return;
    *building->production = (production_t){
        .actor_id = building->type_id,
        .product_class = RTS_PRODUCT_BUILDING,
        .product_type = building->type_id,
        .queue_count = 1,
        .time_ms = 10000,
        .time_left_ms = 10000,
        .placed = true,
    };
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    consoleplayer = 0;
    level.width = level.height = 32;
    level.blocked = calloc(32 * 32, 1);
    level.cell_solid = calloc(32 * 32, 1);
    level.mission = calloc(1, sizeof(sc_mission_t));
    CHECK(level.blocked && level.cell_solid && level.mission);
    CHECK(P_InitSight());

    /* Marine (player 0) at (16,16), weapon range 4 cells.
     * Foundation Barracks (enemy, player 1) at (17,16) — closer but incomplete.
     * Completed Supply Depot (enemy, player 1) at (19,16) — farther but complete. */
    mobj_t *marine = spawn(MT_MARINE, FIXED2_LIT(16, 16), 0);
    mobj_t *barracks = spawn(MT_BARRACKS, FIXED2_LIT(17, 16), 1);
    mobj_t *depot = spawn(MT_SUPPLY_DEPOT, FIXED2_LIT(19, 16), 1);
    CHECK(marine && barracks && depot);

    make_foundation(barracks);
    CHECK(sc_foundation(barracks));
    CHECK(!sc_foundation(depot));

    P_UpdateSight();

    /* Auto-target must pick the completed Supply Depot, not the closer foundation. */
    mobj_t *target = P_AttackTarget(marine);
    CHECK(target == depot);
    marine->attack.target = barracks;
    CHECK(P_AttackTarget(marine) == barracks); /* Explicit orders keep their target. */
    marine->attack.target = NULL;

    mobj_t *worker = spawn(MT_SCV, FIXED2_LIT(16, 18), 1);
    mobj_t *enemy = spawn(MT_MARINE, FIXED2_LIT(16, 19), 1);
    CHECK(worker && enemy);
    P_UpdateSight();
    CHECK(P_AttackTarget(marine) == enemy);
    P_RemoveMobj(enemy);
    CHECK(P_AttackTarget(marine) == worker);
    P_RemoveMobj(worker);
    CHECK(P_AttackTarget(marine) == depot);

    /* Once the completed building is gone, the foundation becomes the target. */
    P_RemoveMobj(depot);
    target = P_AttackTarget(marine);
    CHECK(target == barracks);

    P_FreeLevel(&level);
    puts("PASS: StarCraft auto-target skips incomplete buildings when completed enemies are in range");
    return 0;
}
