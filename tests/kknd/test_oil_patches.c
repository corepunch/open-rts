#include "engine.h"
#include "kknd.h"
#include "info.h"
#include "t_local.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c, "kknd native oil patches", #c)

static resourcevent_t *vent_at(ivec2_t cell) {
    for (int i = 0; i < level.resource_vent_count; ++i)
        if (ivec2_equal(fixed2_cell(level.resource_vents[i].attachment), cell))
            return &level.resource_vents[i];
    return NULL;
}

static int load_map(const char *name) {
    P_FreeLevel(&level);
    P_InitThinkers();
    char path[128];
    snprintf(path, sizeof(path), "data/KKND/LEVELS/640/%s", name);
    CHECK(G_DoLoadLevel(path, &level));
    snprintf(level.map_path, sizeof(level.map_path), "%s", path);
    return 0;
}

static int fixed_patch(const char *name, int expected_count, ivec2_t cell,
                       int amount) {
    RTS_RUN(load_map(name));
    CHECK(level.resource_vent_count == expected_count);
    resourcevent_t *vent = vent_at(cell);
    CHECK(vent);
    CHECK(!vent->active && vent->fixed_site && !vent->source_id);
    CHECK(vent->amount == amount && vent->rate == KK_DRILLRIG_RATE);
    CHECK(fixed2_equal(vent->attachment, fixed2_cell_center(cell)));
    CHECK(ivec2_equal(vent->cell, (ivec2_t){cell.x - 1, cell.y - 1}));
    CHECK(vent->footprint.w == 3 && vent->footprint.h == 3);
    return 0;
}

static int native_patches(void) {
    RTS_RUN(fixed_patch("MLTI_01.LVL", 21, (ivec2_t){2, 29}, 50000));
    RTS_RUN(load_map("SURV_01.LVL"));
    CHECK(level.resource_vent_count == 0);
    RTS_RUN(fixed_patch("MUTE_02.LVL", 1, (ivec2_t){14, 30}, 10000));
    RTS_RUN(fixed_patch("MUTE_13.LVL", 7, (ivec2_t){9, 12}, 0));
    return 0;
}

static int preplaced_rig_and_save(void) {
    RTS_RUN(load_map("MUTE_11.LVL"));
    resourcevent_t *vent = vent_at((ivec2_t){23, 6});
    CHECK(vent && vent->amount == 100000 && !vent->active && vent->fixed_site);
    CHECK(P_LoadThings(level.map_path) > 0 && P_InitSight());
    vent = vent_at((ivec2_t){23, 6});
    CHECK(vent && vent->active && vent->source_id);
    CHECK(vent->amount == 100000 && fixed2_equal(vent->attachment, FIXED2_LIT(23.5, 6.5)));
    mobj_t *rig = P_MobjById(vent->source_id);
    CHECK(rig && rig->type_id == MT_SURV_DRILLRIG);
    CHECK(fixed2_equal(fixed3_xy(rig->core.position), vent->attachment));

    /* A real mission blob must preserve a partially depleted native patch and
     * the preplaced rig identity that owns it. */
    static app_t app;
    static AiContext ai;
    static hudtext_t hud;
    void *bytes = NULL;
    size_t length = 0;
    uint32_t rig_id = vent->source_id;
    vent->amount = 43210;
    uint32_t hash = G_Consistency();
    vent->source_id = 0;
    CHECK(G_Consistency() != hash);
    vent->source_id = rig_id;
    CHECK(G_SaveGameBlob(&bytes, &length, "native-oil-patch", &app, &ai, &hud));
    vent->amount = 1;
    vent->source_id = 0;
    vent->active = false;
    bool loaded = G_LoadGameBlob(bytes, length, &app, &ai, &hud);
    free(bytes);
    CHECK(loaded);
    vent = vent_at((ivec2_t){23, 6});
    CHECK(vent && vent->amount == 43210 && vent->source_id == rig_id && vent->active);
    CHECK(P_MobjById(rig_id) && G_Consistency() == hash);
    return 0;
}

static int survey(void) {
    const char *prefix[] = {"SURV", "MUTE", "MLTI"};
    int total = 0, empty = 0, occupied = 0, maps = 0;
    for (int type = 0; type < 3; ++type) {
        int count = type == 2 ? 10 : 15;
        for (int n = 1; n <= count; ++n) {
            char name[32];
            snprintf(name, sizeof(name), "%s_%02d.LVL", prefix[type], n);
            RTS_RUN(load_map(name));
            P_LoadThings(level.map_path);
            maps += level.resource_vent_count > 0;
            total += level.resource_vent_count;
            for (int i = 0; i < level.resource_vent_count; ++i) {
                const resourcevent_t *patch = &level.resource_vents[i];
                empty += patch->amount == 0;
                CHECK(patch->fixed_site && L_Contains(&level, patch->cell.x + 1, patch->cell.y + 1));
                if (!patch->source_id) continue;
                ++occupied;
                mobj_t *rig = P_MobjById(patch->source_id);
                CHECK(rig && fixed2_equal(fixed3_xy(rig->core.position), patch->attachment));
            }
        }
    }
    printf("KKnD oil: %d maps of 40, %d patches, %d empty, %d preplaced rigs\n",
           maps, total, empty, occupied);
    CHECK(maps == 36 && total == 336 && empty == 3 && occupied == 54);
    return 0;
}

int main(int argc, char **argv) {
    G_InitGame();
    P_InitThinkers();
    if (argc == 2 && !strcmp(argv[1], "--survey")) {
        RTS_RUN(survey());
    } else {
        CHECK(argc == 1);
        RTS_RUN(native_patches());
        RTS_RUN(preplaced_rig_and_save());
    }
    P_FreeLevel(&level);
    puts("PASS: native KKnD oil patches load, bind to rigs, and survive mission save/load");
    return 0;
}
