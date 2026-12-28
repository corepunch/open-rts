#include "t_local.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, "Warcraft II sight", #c)

static int seen(int x, int y) {
    uint32_t bits = level.sight.cells[L_Index(&level, x, y)];
    return (bits & level.sight.allies[consoleplayer]) != 0;
}

/* one bit per cell from each CD mask with its origin at (16,16) */
static int masks(void) {
    static const uint32_t expected[] = {0, 0x05b3d4d8, 0x97aeeec0, 0xce968f74, 0xd886943c, 0xf1b3cd60, 0xdd04c9c0, 0x6427f744, 0xce48409c, 0x65ee50e8};
    for (int radius = 1; radius <= 9; ++radius) {
        P_FreeLevel(&level);
        level.width = level.height = 32;
        CHECK(P_InitSight());
        P_RevealSight((ivec2_t){16, 16}, radius, level.sight.allies[consoleplayer], false);
        uint32_t hash = UINT32_C(2166136261);
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x) {
                hash = (hash ^ seen(x, y)) * UINT32_C(16777619);
            }
        }
        CHECK(hash == expected[radius]);
    }
    P_FreeLevel(&level);
    level.width = level.height = 8;
    CHECK(P_InitSight());
    P_RevealSight((ivec2_t){0, 0}, 2, level.sight.allies[consoleplayer], false);
    CHECK(seen(0, 0) && seen(2, 1) && !seen(2, 2) && !seen(3, 0));
    P_FreeLevel(&level);
    return 0;
}

static int buildings(void) {
    P_InitThinkers();
    level.width = level.height = 32;
    CHECK(P_InitSight());
    mobj_t *tower = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14, 14), 0), MT_HUMAN_WATCH_TOWER);
    CHECK(tower && !tower->info->sight_from_footprint);
    tower->owner = tower->team = consoleplayer;
    tower->w2.build_left_tics = 10;
    P_UpdateSight();
    CHECK(W2_SightRange(tower) == 3 && seen(11, 14) && !seen(10, 14));
    tower->w2.build_left_tics = 0;
    P_UpdateSight();
    CHECK(W2_SightRange(tower) == 9 && seen(5, 14) && !seen(4, 14));
    P_FreeLevel(&level);
    return 0;
}

int        main(void) {
    G_InitGame();
    W2_SetLegacy(true);
    RTS_RUN(masks());
    W2_SetLegacy(false);
    level.width = level.height = 8;
    CHECK(P_InitSight());
    P_RevealSight((ivec2_t){0, 0}, 2, level.sight.allies[0], false);
    CHECK(seen(2, 2) && !seen(3, 0));
    P_FreeLevel(&level);
    RTS_RUN(buildings());
    puts("PASS: nine CD sight masks, map edges, construction and tower centre");
    return 0;
}
