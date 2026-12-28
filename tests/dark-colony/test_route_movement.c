#include "t_local.h"
#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "dc_local.h"

#include <stdio.h>

static int routes_move_units(void)                              {
    const char *tag = "route_movement";
    gameinfo = NULL;
    level = (level_t){ .width = 16, .height = 16 };
    P_FreeThinkers();
    mobj_t *units[2];
    for (int i = 0; i < 2; ++i) units[i] = spawn_mobj_fixture((mobj_t){0});

    for (int i = 0; i < 2; ++i) {
        units[i]->core.position = fixed3_from_fixed2(
            FIXED2_LIT(2.5, 3.5 + i), 2 * FIXED_ONE);
        units[i]->speed = FIXED_LIT(4.0);
        units[i]->hp = 1;
        units[i]->radius = FIXED_LIT(0.25);
        units[i]->traits = MF_MOBILE;
        units[i]->attack.target = NULL;
        units[i]->harvest.target = -1;
        RTS_CHECK(P_MoveUnitTo(&level, units[i], FIXED2_LIT(10.5, 8.5)), tag,
                  "route created");
    }

    RTS_CHECK(units[0]->movement.path.count && units[1]->movement.path.count, tag,
              "units own waypoint routes");
    RTS_CHECK(ivec2_equal(fixed2_cell(units[0]->movement.goal),
                           fixed2_cell(units[1]->movement.goal)), tag,
              "units receive the shared destination without formation slots");

    int unit_count = 2;
    for (int tic = 0; tic < 300 &&
         (!units[0]->movement.order_arrived || !units[1]->movement.order_arrived); ++tic) {
        P_Ticker();
    }

    RTS_CHECK(unit_count == 2, tag, "movement preserves both units");
    RTS_CHECK(units[0]->movement.order_arrived && units[1]->movement.order_arrived,
              tag,
              "both units arrive through their routes");
    RTS_CHECK(units[0]->core.position.z == fixed_from_float(2.0f) &&
              units[1]->core.position.z == fixed_from_float(2.0f),
              tag,
              "planar movement preserves z");

    P_FreeLevel(&level);
    return 0;
}

static int unit_turns_before_moving(int type, const char *stem) {
    const char *tag = stem;
    spritesheet_t sprite;
    RTS_CHECK(load_dark_colony_sprite(M_va("data/DCOLONY/ANIMATE/%s.FIN", stem), &sprite, NULL),
              tag, "load actual turning and travel poses");
    level = (level_t){ .width = 16, .height = 16 };
    P_FreeThinkers();
    gameinfo = &game_info;
    mobj_t *unit = spawn_mobj_fixture((mobj_t){
        .type_id = type, .traits = MF_MOBILE,
        .core = { .angle = ANG90 },
        .attack.target = NULL, .harvest.target = -1,
    });
    unit->core.position = fixed3_from_fixed2(FIXED2_LIT(2.5, 3.5), 0);
    P_InitMobj(&game_info, unit);
    fixed3_t start = unit->core.position;
    RTS_CHECK(P_MoveUnitTo(&level, unit, FIXED2_LIT(10.5, 3.5)), tag,
              "create eastbound movement order");
    bool saw_intermediate_pose = false, moved = false;
    for (int tic = 0; tic < 120; ++tic) {
        P_Ticker();
        const spriteframe_t *frame = &sprite.spritedef.spriteframes[unit->core.frame];
        if (memcmp(&unit->core.position, &start, sizeof(start)) != 0) {
            RTS_CHECK(states[unit->core.state_id].group == 2, tag,
                      "translation selects the travel cycle");
            RTS_CHECK(frame->rotations == 8, tag, "travel renders eight animated facings");
            moved = true;
            break;
        }
        RTS_CHECK(unit->core.state_id == mobjinfo[type].spawnstate, tag,
                  "turning stays in the standing state without translating");
        RTS_CHECK(frame->rotations == 16, tag, "turning renders all sixteen poses");
        int rotation = angle_to_direction(unit->core.angle, frame->rotations, ANG90, false);
        if (rotation & 1) {
            static const int images[8] = { 7, 5, 3, 1, 1, 3, 5, 7 };
            RTS_CHECK(frame->directions[rotation].layers[0].cell == images[rotation / 2],
                      tag, "intermediate angle selects the authored stationary body");
            saw_intermediate_pose = true;
        }
    }
    P_FreeLevel(&level);
    R_FreeSprite(&sprite);
    V_FreeScreen();
    RTS_CHECK(saw_intermediate_pose && moved, tag,
              "turn passes through intermediate stationary facings before travel");
    return 0;
}

static int artifact_flight(void)                                {
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/MPLAYER/D2PLAY01.MAP"};
    RTS_CHECK(model && rts_game_model_load(model, &config), "flight", "load D2PLAY01");
    static const int types[]  = {MT_LENS, MT_MAKT, MT_LUNA, MT_HYYK, MT_TEKT};
    static const int cycles[] = {4, 4, 5, 23, 4};
    const fixed2_t   start    = FIXED2_LIT(56.5, 62.5);
    const fixed2_t   goal     = FIXED2_LIT(75.5, 71.5);
    for (size_t i = 0; i < sizeof(types) / sizeof(*types); ++i) {
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(start, 0), types[i]);
        RTS_CHECK(unit && unit->speed == DC_SPEED(47), "flight", "native speed");
        RTS_CHECK(unit->core.position.z == DC_FLIGHT_HEIGHT * DC_NATIVE_SCALE, "flight", "initial height");
        unit->core.angle = 0;
        if (!i) {
            /* The first real movement reservation happens between sweeps. */
            level.sight.cells[L_Index(&level, 56, 62)] = SIGHT_EXPLORED;
            level.sight.cells[L_Index(&level, 57, 63)] = SIGHT_EXPLORED;
        }
        G_RunTiccmd(0, &(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {unit->id}, .position = fixed3_from_fixed2(goal, 0)});
        int      first   = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        unsigned frames  = 0;
        bool     reached = false;
        for (int tick = 0; tick < 600; ++tick) {
            RTS_CHECK(rts_game_model_tick(model, RTS_TICK_MS), "flight", "advance flight");
            const mobjcore_t *core = &unit->core;
            int               turn = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE) - first;
            if (turn == 1) {
                RTS_CHECK((core->angle >> 24) == DC_FLIGHT_TURN && core->position.x == start.x, "flight", "turn before advancing");
                RTS_CHECK(DC_Occupant((ivec2_t){57, 63}, true, false) == unit, "flight", "reserve destination during turn");
                if (!i) {
                    RTS_CHECK(P_SightBrightness(&level, (ivec2_t){56, 62}) == 16 &&
                              P_SightBrightness(&level, (ivec2_t){57, 63}) == 16,
                              "flight", "both endpoints are visible on the reservation turn");
                }
            }
            if (turn == 4 && core->momentum.x) {
                RTS_CHECK(core->position.x == start.x + 33 * DC_NATIVE_SCALE && core->position.y == start.y + 33 * DC_NATIVE_SCALE, "flight", "diagonal first in native precision");
                fixed3_t midpoint = gameinfo->draw_position(unit);
                RTS_CHECK(midpoint.x > start.x && midpoint.x < core->position.x, "flight", "render between world steps");
            }
            if (core->state_id == mobjinfo[types[i]].seestate) {
                RTS_CHECK(core->state_frame >= 0 && core->state_frame < cycles[i], "flight", "travel frame bounds");
                frames |= 1u << core->state_frame;
            }
            if (unit->movement.order_arrived) {
                reached = ivec2_equal(fixed2_cell(fixed3_xy(core->position)), fixed2_cell(goal)) && fixed2_near(fixed3_xy(core->position), goal, 47 * DC_NATIVE_SCALE);
                break;
            }
        }
        RTS_CHECK(reached && frames == (1u << cycles[i]) - 1, "flight", "complete animated journey");
        P_RemoveMobj(unit);
    }
    mobj_t *first  = P_SpawnMobj(fixed3_from_fixed2(goal, 0), MT_LENS);
    mobj_t *second = P_SpawnMobj(fixed3_from_fixed2(start, 0), MT_MAKT);
    RTS_CHECK(first && second && P_MoveUnitTo(&level, second, goal), "flight", "approach occupied destination");
    for (int i = 0; i < 600 && !second->movement.order_arrived; ++i) {
        RTS_CHECK(rts_game_model_tick(model, RTS_TICK_MS), "flight", "advance second artifact");
    }
    ivec2_t gap = ivec2_sub(DC_OccupiedPosition(first), DC_OccupiedPosition(second));
    RTS_CHECK(second->movement.order_arrived && (gap.x || gap.y) && abs(gap.x) <= 1 && abs(gap.y) <= 1, "flight", "land beside the first artifact");
    rts_game_model_destroy(model);
    return 0;
}

static int artifact_activation(void)                            {
    // compare full deploy strips on the 66 ms FIN clock, then follow each effect
    const int frames[] = {7,  13, 24, 11, 17};
    const int turns[]  = {13, 25, 24, 21, 17};
    const int bursts[] = {37, 22, 35,  8, 27};
    RtsGameModel       *model  = rts_game_model_create();
    RtsGameModelConfig  config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/MPLAYER/J2PLAY07.MAP"};
    for (int type = DC_TYPE_LENS; type <= DC_TYPE_TEKTARA; ++type) {
        RTS_CHECK(model && rts_game_model_load(model, &config), "artifact", "load empty target area");
        mobj_t *unit = DC_SpawnReinforcement(0, 40, 44, type);
        RTS_CHECK(unit && P_Deploy(unit), "artifact", "start deployment");
        int i = type - DC_TYPE_LENS;
        for (int tick = 0; tick < RTS_TICRATE && unit->core.state_id == S_MAKT_LOWER; ++tick) {
            P_Ticker();
        }
        int start = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        int first = unit->core.frame;
        int seen  = 0;
        while (DC_ArmingArtifact(unit) && leveltime < 5 * RTS_TICRATE) {
            if (unit->core.frame == first + seen) {
                ++seen;
            }
            P_Ticker();
        }
        int end = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        RTS_CHECK(seen == frames[i] && end - start == turns[i], "artifact", "all deployment frames in native time");
        first = unit->core.frame;
        seen  = 0;
        for (int tick = 0; tick < 10 * RTS_TICRATE && seen < bursts[i]; ++tick) {
            if (unit->core.frame == first + seen) {
                ++seen;
            }
            if (seen < bursts[i]) {
                P_Ticker();
            }
        }
        RTS_CHECK(seen == bursts[i], "artifact", "the idle pose cannot cover the release sequence");
    }
    rts_game_model_destroy(model);
    return 0;
}

int main(void) {
    RTS_RUN(artifact_activation());
    RTS_RUN(artifact_flight());
    RTS_RUN(routes_move_units());
    RTS_RUN(unit_turns_before_moving(MT_EXPLOITER, "EXPL"));
    RTS_RUN(unit_turns_before_moving(MT_THUNDERBOLT, "BARR"));
    puts("All route movement tests passed.");
    return 0;
}
