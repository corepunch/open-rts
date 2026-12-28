#include "t_local.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II computer program line %d", __LINE__), #c)

/* the digests come from running the original 0x267fc on three census traces */
static uint32_t mix(uint32_t hash, uint32_t value) {
    return (hash ^ value) * UINT32_C(16777619);
}

static int      verify(const w2_blob_t *bank, int mode, uint32_t expected) {
    uint32_t total = UINT32_C(2166136261);
    for (int id = 0; id < W2_SCRIPT_COUNT; ++id) {
        w2_script_t script = {0};
        uint32_t    hash   = UINT32_C(2166136261);
        CHECK(w2_script_start(bank, id, &script));
        for (int tick = 0; tick < 200000; ++tick) {
            bool        ready  = mode == 1 || (mode == 2 && (tick / 1000) % 2);
            w2_census_t census = {.workers = ready * 30, .forces = {ready * 30, ready * 20, ready * 15}, .yard = ready, .keep = ready, .castle = ready, .enemy_workers = ready};
            CHECK(w2_script_step(bank, &script, &census));
            hash = mix(hash, script.wait);
            hash = mix(hash, script.pc);
            if (!(tick & 255) || tick == 199999) {
                for (int j = 0; j < W2_AI_VARIABLES; ++j) {
                    hash = mix(hash, script.vars[j]);
                }
            }
        }
        total = mix(total, hash);
    }
    printf("census %d, 83 profiles, 200000 ticks each, digest %08x\n", mode, total);
    CHECK(total == expected);
    return 0;
}

/* a land wave, one transport and a 120-cycle wait. The two highest
 * settings grant resources once a second to active computers. */
static int      difficulties(void) {
    static const unsigned wait[] = {600, 150, 120, 60, 40};
    static const int      gold[] = {0, 0, 0, 50, 100};
    uint8_t               code[] = {0, 0, 13, 4, 0, 26, 1, 2, 120, 0, 0, 0, 0};
    w2_pud_t              pud    = {.programs = {code, sizeof(code)}};
    AiContext             ctx    = {.features = AI_FEATURE_ECONOMY};
    G_InitGame();
    P_InitThinkers();
    level.native_data = &pud;
    leveltime         = RTS_TICRATE;
    for (int d = 1; d <= 5; ++d) {
        W2_SetDifficulty(d);
        CHECK(w2_init_mission(&level) && W2_Difficulty() == d);
        w2_mission_t *mission = level.mission;
        w2_script_t  *script  = &mission->scripts.player[1];
        mission->scripts.signature = 1;
        script->pc                  = 1;
        level.player_resources[1][0] = 0;
        CHECK(w2_script_tick(&ctx, &level, 1, NULL, 0, false));
        CHECK(script->wait == wait[d - 1] && script->vars[W2_AI_GROUP_SIZE] == 1 + d);
        CHECK(script->vars[W2_AI_WORKERS + 7] == 1 && level.player_resources[1][0] == gold[d - 1]);
        free(level.mission);
        level.mission = NULL;
    }
    level.native_data = NULL;
    return 0;
}

int             main(void) {
    w2_archive_t archive = {0};
    w2_blob_t    bank    = {0};
    CHECK(w2_archive_open(&archive, "data/WAR2/DATA/MAINDAT.WAR") && w2_archive_extract(&archive, 277, &bank));
    w2_archive_close(&archive);
    w2_script_t script = {0};
    CHECK(!w2_script_start(&bank, -1, &script) && !w2_script_start(&bank, W2_SCRIPT_COUNT, &script));
    CHECK(w2_script_start(&bank, 0, &script));
    w2_blob_t short_bank = {bank.data, script.pc + 1u};
    CHECK(!w2_script_start(&short_bank, 0, &script));
    CHECK(bank.size == 22377);
    RTS_RUN(verify(&bank, 0, UINT32_C(0x865e0565)));
    RTS_RUN(verify(&bank, 1, UINT32_C(0xd4d7a324)));
    RTS_RUN(verify(&bank, 2, UINT32_C(0xbe7aef75)));
    w2_blob_free(&bank);
    uint8_t     bad[]   = {1, 0, 0};
    w2_blob_t   loop    = {bad, sizeof(bad)};
    w2_census_t census  = {0};
    script              = (w2_script_t){0};
    CHECK(!w2_script_step(&loop, &script, &census));
    bad[0] = 0;
    CHECK(!w2_script_step(&loop, &script, &census));
    bad[0] = 3;
    bad[1] = 8;
    CHECK(!w2_script_step(&loop, &script, &census));
    RTS_RUN(difficulties());
    return 0;
}
