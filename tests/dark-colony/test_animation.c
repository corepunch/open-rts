#include "dc_local.h"
#include "info.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

// main-channel samples from ENGEXP AERO01. Compare the row visible
// to the renderer as well as the countdown that selects the next row.
static void advance(RtsGameModel *model, int turn) {
    int until = (turn * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000;
    while (leveltime < until) {
        assert(rts_game_model_tick(model, RTS_TICK_MS));
    }
}

static void pose(const spritecache_t *cache, const mobj_t *unit, int sprite, int row, int frame, int timer) {
    const spritesheet_t *sheet = R_StateSprite(cache, gameinfo, sprite, NULL);
    assert(sheet && unit && unit->core.sprite_id == sprite);
    assert(unit->anim.frame == frame && unit->anim.timer == timer);
    assert(unit->core.frame == sheet->numlumps + row && unit->core.frame < sheet->spritedef.numframes);
    const spriteframe_t *image = &sheet->spritedef.spriteframes[unit->core.frame];
    int                  angle = angle_to_direction(gameinfo->draw_angle(unit), image->rotations, ANG90, false);
    assert(angle == image->rotations / 2 && image->directions[angle].layers);
}

static void opening(RtsGameModel *model, const spritecache_t *cache) {
    advance(model, 2);
    const mobj_t *city[DC_TYPE_BREED_POD + 1] = {0};
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (unit->team == 2 && unit->native_type_id >= DC_TYPE_MIND_HIVE && unit->native_type_id <= DC_TYPE_BREED_POD) {
            city[unit->native_type_id] = unit;
        }
    }
    pose(cache, city[DC_TYPE_MIND_HIVE], SPR_ALBU,  1, 1, 3);
    pose(cache, city[DC_TYPE_WAR_FOLD],  SPR_ALBU, 14, 1, 1);
    pose(cache, city[DC_TYPE_GENE_SAC],  SPR_ALBU, 12, 1, 3);
    pose(cache, city[DC_TYPE_BREED_POD], SPR_ALBU,  4, 1, 3);
    const mobj_t *gray  = DC_Occupant((ivec2_t){21, 89}, false, false);
    const mobj_t *atril = DC_Occupant((ivec2_t){113, 47}, false, false);
    pose(cache, gray, SPR_GRAY, 1, 0, 0);
    advance(model, 5);
    assert((gray->core.angle >> 24) == 226 && gray->core.position.x == 5504 * DC_NATIVE_SCALE);
    pose(cache, gray, SPR_GRAY, 23, 0, 0);
    advance(model, 6);
    pose(cache, gray,  SPR_GRAY,  24, 1, 1);
    pose(cache, atril, SPR_ATRIL, 37, 1, 2);
    advance(model, 18);
    pose(cache, gray, SPR_GRAY, 38, 7, 1);
    advance(model, 20);
    pose(cache, gray, SPR_GRAY, 31, 0, 1);
    advance(model, 349);
    pose(cache, DC_Occupant((ivec2_t){70, 58}, false, false), SPR_SALY, 5, 0, 0);
    advance(model, 351);
    pose(cache, atril, SPR_ATRIL, 44, 8, 1);
    advance(model, 353);
    pose(cache, atril, SPR_ATRIL, 36, 0, 2);
}

static void council(RtsGameModel *model, const spritecache_t *cache) {
    enum { COLUMNS = 6 };
    mobj_t *units[DC_TYPE_COUNCIL_COUNT - DC_TYPE_VATO];
    for (int type = DC_TYPE_VATO; type < DC_TYPE_COUNCIL_COUNT; ++type) {
        int     i    = type - DC_TYPE_VATO;
        ivec2_t cell = {10 + 5 * (i % COLUMNS), 44 + 3 * (i / COLUMNS)};
        units[i] = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center(cell), 0), DC_ScenarioActor(type, DC_RACE_HUMAN));
        assert(units[i]);
        DC_AssignTeam(units[i], DC_TEAM_PLAYER);
    }
    const mobj_t *urur = units[DC_TYPE_URUR - DC_TYPE_VATO];
    const mobj_t *pimp = units[DC_TYPE_PIMP - DC_TYPE_VATO];
    const mobj_t *scid = units[DC_TYPE_SCID - DC_TYPE_VATO];
    assert(units[DC_TYPE_PIMP_TOWER - DC_TYPE_VATO]->core.position.z == DC_FLIGHT_HEIGHT * DC_NATIVE_SCALE);
    advance(model, 3);
    pose(cache, pimp, SPR_PIMP, 2, 2, 0);
    advance(model, 4);
    pose(cache, pimp, SPR_PIMP, 0, 0, 1);
    advance(model, 14);
    pose(cache, urur, SPR_URUR, 81, 7, 0);
    advance(model, 15);
    pose(cache, urur, SPR_URUR, 74, 0, 1);
    advance(model, 52);
    assert((scid->core.angle >> 24) == 10);
    pose(cache, scid, SPR_SCID, 22, 0, 0);
    advance(model, 60);
    assert((scid->core.angle >> 24) == 89);
    pose(cache, scid, SPR_SCID, 17, 0, 0);
}

int         main(void) {
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        puts("SKIP: Council Wars assets unavailable");
        return 0;
    }
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/AEROGEN/AERO01.MAP"};
    RtsGameModel      *model  = rts_game_model_create();
    spritecache_t     *cache  = calloc(1, sizeof(*cache));
    assert(model && cache && rts_game_model_load(model, &config));
    assert(R_InitSprites(config.data_root, &level, NULL, 0, cache));
    opening(model, cache);
    assert(rts_game_model_load(model, &config));
    council(model, cache);
    R_FreeSpriteCache(cache);
    free(cache);
    rts_game_model_destroy(model);
    puts("PASS: native FIN turns, directional frames, city rows and Council Wars sentries");
    return 0;
}
