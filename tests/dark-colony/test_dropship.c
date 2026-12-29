#include "engine.h"
#include "dc_local.h"
#include "t_local.h"
#include "../../games/dark-colony/info.h"

static int troopers(const RtsRenderSnapshot *snapshot) {
    int count = 0;
    for (int i = 0; i < snapshot->unit_count; ++i)
        if (snapshot->units[i].owner == 0 && snapshot->units[i].type_id == MT_TROOPER)
            count++;
    return count;
}

static int expansion(RtsGameModel *model)              {
    const char *map = "SCENARIO/AEROGEN/AERO01.MAP";
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        return 0;
    }
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = map};
    RTS_CHECK(rts_game_model_load(model, &config), "AERO01", "load expansion");
    const int turns[] = {82, 103, 119, 126};
    const int cells[] = {9, 9, 8, 8, 8, 9, 8, 10};
    int       count   = 0;
    int       last    = -1;
    for (int i = 0; i < 390; ++i) {
        RTS_CHECK(rts_game_model_tick(model, RTS_TICK_MS), "AERO01", "tick");
        int turn = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        if (turn == last || turn < 4 || turn > 191) {
            continue;
        }
        last = turn;
        if (turn == 4 || turn == 5 || turn == 84 || turn == 102 || turn == 103) {
            // ENGEXP commits a queued order after the reserved step, even
            // when the destination arrives nineteen turns before that pop.
            int  slot  = turn < 8 ? 155 : 173;
            bool found = false;
            for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
                const mobj_t *unit = (const mobj_t *)p;
                if (!DC_DynamicSlot(unit) || unit->special.slot != slot) {
                    continue;
                }
                fixed2_t request = slot == 155 ? FIXED2_LIT(89.5, 39.5) : FIXED2_LIT(121.5, 17.5);
                fixed2_t active  = turn == 4 ? (fixed2_t){0} : turn >= 84 && turn < 103 ? FIXED2_LIT(116.5, 17.5) : request;
                RTS_CHECK(fixed2_equal(unit->movement.goal, request) && fixed2_equal(DC_ActiveGoal(unit), active), "AERO01", "queued and active destinations");
                found = true;
            }
            RTS_CHECK(found, "AERO01", "moving slot found");
        }
        if (turn == 8) {
            const mobj_t *scout = DC_Occupant((ivec2_t){22, 89}, false, false);
            RTS_CHECK(scout && scout->team == 2 && scout->special.slot == 155, "AERO01", "the scout reserves its next cell before translation");
            RTS_CHECK(scout->core.position.x == 5529 * DC_NATIVE_SCALE && scout->core.position.y == 22912 * DC_NATIVE_SCALE, "AERO01", "first 8.8 step on the native route");
            RTS_CHECK(ivec2_equal(fixed2_cell(scout->movement.goal), (ivec2_t){89, 39}), "AERO01", "recorded recon destination");
        }
        if (turn == 16) {
            RTS_CHECK(level.random_index == 86, "AERO01", "ENGEXP passive seats and wildlife");
        }
        if (turn == 23 || turn == 50 || turn == 64 || turn == 115 || turn == 127 || turn == 179 || turn == 191) {
            bool          gray = turn == 50 || turn == 115 || turn == 179;
            ivec2_t       gate = gray ? (ivec2_t){12, 84} : (ivec2_t){14, 90};
            const mobj_t *u    = DC_Occupant(gate, false, false);
            RTS_CHECK(u && u->owner == 2 && u->type_id == (gray ? MT_GREY : MT_SY_DEMON), "AERO01", "hostile releases through the third pair of queues");
            RTS_CHECK((u->core.angle >> 24) == (gray ? 216 : 32), "AERO01", "GAMESTAT release heading");
            if (turn <= 50) {
                RTS_CHECK(level.random_index == (gray ? 171 : 107), "AERO01", "guard check on birth turn");
            }
        }
        if (turn == 30) {
            const mobj_t *worker = DC_Occupant((ivec2_t){119, 90}, false, false);
            RTS_CHECK(worker && worker->owner == 3 && worker->core.position.y == 23216 * DC_NATIVE_SCALE, "AERO01", "worker displacement in 8.8");
        }
        if (turn == 82) {
            const mobj_t *worker = DC_Occupant((ivec2_t){119, 89}, false, false);
            RTS_CHECK(worker && worker->native_type_id == DC_TYPE_BROZAAR_DEPLOYED, "AERO01", "site deploys Brozaar on the recorded turn");
            RTS_CHECK(worker->anim.sequence == DC_ANIM_DEPLOY && worker->anim.mode == DC_ANIM_ONCE && worker->anim.frame == 0, "AERO01", "reset deploy after the worker turn");
        }
        if (turn == 109) {
            const mobj_t *worker = DC_Occupant((ivec2_t){119, 89}, false, false);
            RTS_CHECK(worker && worker->anim.sequence == DC_ANIM_STAND && worker->anim.frame == 0 && worker->anim.timer == 0, "AERO01", "SDPLSTAND14 follows the last deploy frame");
        }
        if (turn == 86) {
            RTS_CHECK(level.player_resources[3][0] == 30, "AERO01", "first payment includes vent income");
        }
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            const mobj_t *ship = (const mobj_t *)p;
            if (p->function != P_MobjThinker || ship->type_id != MT_DROPSHIP || ship->owner) {
                continue;
            }
            RTS_CHECK(ship->team == DC_TEAM_NEUTRAL, "AERO01", "the ship has a neutral seat while its manifest belongs to the player");
            bool moving = turn >= 74 && turn < 126;
            int  start  = turn < 74 ? 15 : moving ? 74 : 126;
            int  frame  = (turn - start + 1) / 2 % 10;
            RTS_CHECK(ship->anim.sequence == (moving ? DC_ANIM_MOVE : DC_ANIM_STAND) && ship->anim.frame == frame, "AERO01", "independent DROPSTAND and DROPMOVE phases");
            int time   = turn < 66 ? 66 - turn : turn < 126 ? 1 : turn == 126 ? 0 : turn - 127;
            int height = DC_FLIGHT_HEIGHT + 3 * time * time;
            RTS_CHECK(ship->core.position.z == height * DC_NATIVE_SCALE, "AERO01", "measured vertical trajectory");
            if (ship->drop.released_count != count) {
                RTS_CHECK(count < 4 && turn == turns[count], "AERO01", "passenger release turn");
                ivec2_t cell = {cells[count * 2], cells[count * 2 + 1]};
                const mobj_t *unit = DC_Occupant(cell, false, false);
                RTS_CHECK(unit && !unit->owner && unit->type_id == (count ? MT_TROOPER : MT_HUMAN_COMMANDER), "AERO01", "correct passenger and landing cell");
                ++count;
            }
        }
    }
    RTS_CHECK(count == 4, "AERO01", "all passengers arrived");
    // spot checks from ENGEXP.EXE. Include a deferred patrol, an
    // occupied route, the next extractor and a late scout decision.
    static const struct {
        int turn, slot, x, y, facing, rng, credits;
    } checkpoints[] = {
        { 309, 166, 28459,  9424, 224, 208,  85},
        { 421, 190,  5488, 23929,  32, 196, 260},
        { 526, 188, 16783, 15242, 164, 195, 425},
        {2171, 209, 10613, 11907, 255,  50, 550},
        {2676, 218, 27776,  6272, 128,  49, 343},
        {3001, 155, 15428,  3918, 160, 122, 886}
    };
    for (size_t i = 0; i < sizeof(checkpoints) / sizeof(*checkpoints); ++i) {
        while (leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE) < checkpoints[i].turn) {
            RTS_CHECK(rts_game_model_tick(model, RTS_TICK_MS), "AERO01", "advance through the opening");
        }
        RTS_CHECK(level.random_index == checkpoints[i].rng && level.player_resources[2][0] == checkpoints[i].credits, "AERO01", "random sequence and income");
        bool found = false;
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            const mobj_t *unit = (const mobj_t *)p;
            if (p->function == P_MobjThinker && !unit->remove && unit->type_id != MT_DROPSHIP && unit->special.slot == checkpoints[i].slot) {
                RTS_CHECK(unit->core.position.x == checkpoints[i].x * DC_NATIVE_SCALE && unit->core.position.y == checkpoints[i].y * DC_NATIVE_SCALE && (unit->core.angle >> 24) == (unsigned)checkpoints[i].facing, "AERO01", "position and heading");
                found = true;
            }
        }
        RTS_CHECK(found, "AERO01", "recorded troop present");
    }
    return 0;
}

static bool checkpoint(void) {
    const char *path = "build/test-dc-ordered.sav";
    app_t app = {0};
    AiContext ai;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    hudtext_t hud = {0};
    uint32_t before = G_Consistency();
    if (!DC_SaveGame(path, "Ordered actor", &app, &ai, &hud)) return false;
    uint32_t after[10];
    for (size_t i = 0; i < sizeof(after) / sizeof(*after); ++i) {
        P_Ticker();
        after[i] = G_Consistency();
    }
    bool match = DC_LoadGame(path, &app, &ai, &hud) && G_Consistency() == before;
    for (size_t i = 0; match && i < sizeof(after) / sizeof(*after); ++i) {
        P_Ticker();
        match = G_Consistency() == after[i];
    }
    remove(path);
    return match;
}

static int saved_flight(void) {
    ivec2_t origin;
    RTS_CHECK(DC_FindClearSpot((ivec2_t){14, 14}, false, &origin), "dropship save", "find landing cell");
    const DropshipPayload cargo = {DC_TYPE_TROOPER, 3};
    mobj_t *flight = DC_StartDropship(0, origin, &cargo, 1);
    RTS_CHECK(flight, "dropship save", "launch with three troops");
    uint32_t flight_id = flight->id;
    bool descent = false, unload = false;
    for (int tick = 0; tick < 320 && !unload; ++tick) {
        P_Ticker();
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            mobj_t *ship = (mobj_t *)p;
            if (p->function != P_MobjThinker || ship->id != flight_id) continue;
            if (!descent && ship->core.state_id == S_SHIP_DESCENT) {
                mobj_t broken = *ship;
                broken.traits &= ~MF_ORDEREDSTATE;
                RTS_CHECK(!G_SavedObjectValid(&broken), "dropship save", "reject a flight without its turn order");
                RTS_CHECK(checkpoint(), "dropship save", "descent round trip");
                descent = true;
                break;
            }
            if (descent && ship->drop.released_count > 0) {
                RTS_CHECK(checkpoint(), "dropship save", "partial manifest round trip");
                unload = true;
                break;
            }
        }
    }
    RTS_CHECK(descent && unload, "dropship save", "reach both checkpoint phases");
    RTS_CHECK(DC_FindClearSpot((ivec2_t){20, 20}, false, &origin), "field save", "find unoccupied test cell");
    fixed3_t at = fixed3_from_fixed2(fixed2_cell_center(origin), 0);
    mobj_t *victim = P_SpawnMobj(at, MT_TROOPER);
    mobj_t *shot = P_SpawnMobj(at, MT_CANNONBALL);
    RTS_CHECK(victim && shot, "field save", "spawn caster impact and victim");
    DC_AssignTeam(victim, 1);
    shot->missile.damage = 100;
    shot->special.bombard = DC_GUN_NAPALM;
    shot->special.ground = fixed3_xy(at);
    P_ExplodeMissile(shot);
    mobj_t *field = (mobj_t *)thinkercap.prev;
    RTS_CHECK(field->type_id == MT_NAPALM, "field save", "spawn napalm field");
    for (int tick = 0; tick < 8; ++tick) P_Ticker();
    RTS_CHECK(victim->hp < victim->max_hp, "field save", "first pulse damages a troop");
    RTS_CHECK(field->core.state_id == S_NAPALM && checkpoint(), "field save", "active field round trip");
    return 0;
}

int main(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {
        .data_root = "data/DCOLONY", .map_path = "SCENARIO/HUMAN/HUMAN01.MAP",
    };
    RTS_CHECK(model && rts_game_model_load(model, &config), "dropship", "load Human01");
    RtsRenderSnapshot snapshot;
    RTS_CHECK(rts_game_model_snapshot(model, &snapshot), "dropship", "initial snapshot");
    int initial = troopers(&snapshot);
    bool seen = false, delivered = false, departed = false;
    uint32_t previous_id    = 0;
    int      previous_state = -1;
    int      smooth_ticks   = 0;
    int      released       = 0;
    bool     descended      = false;
    bool     ascending      = false;
    fixed_t  previous_z     = 0;
    const int turns[] = {80, 89, 105, 112, 135};
    fixed2_t previous_position = {0};
    for (int tick = 0; tick < 30 * 120; ++tick) {
        RTS_CHECK(rts_tick(model, &snapshot), "dropship", "tick reinforcement");
        bool visible = false;
        for (int i = 0; i < snapshot.unit_count; ++i)
            visible |= snapshot.units[i].type_id == MT_DROPSHIP;
        mobjlist_t objects = P_ListMobjs();
        for (int i = 0; i < objects.count; ++i) {
            const mobj_t *unit = objects.items[i];
            if (unit->type_id == MT_DROPSHIP) {
                if (previous_id == unit->id) {
                    descended |= unit->core.position.z < previous_z;
                    ascending |= unit->core.position.z > previous_z;
                }
                previous_z = unit->core.position.z;
                if (unit->drop.released_count != released) {
                    int turn = (int)((int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE));
                    RTS_CHECK(released < 5 && unit->drop.released_count == released + 1 && turn == turns[released], "dropship", "UK HUMAN01 release turn");
                    ++released;
                }
                fixed2_t position = fixed3_xy(unit->core.position);
                if (previous_id == unit->id) {
                    int64_t distance2 = fixed2_distance_squared64(position, previous_position);
                    int64_t step = DC_SHIP_SPEED * DC_NATIVE_SCALE;
                    RTS_CHECK(distance2 <= step * step, "dropship",
                              "movement never batches multiple tics into an animation step");
                    if (distance2 > 0 && previous_state == unit->core.state_id)
                        smooth_ticks++;
                }
                previous_id = unit->id;
                previous_state = unit->core.state_id;
                previous_position = position;
            }
            if (unit->type_id == MT_TROOPER)
                RTS_CHECK(unit->core.position.z == 0, "dropship", "cargo stays on ground");
        }
        P_FreeMobjList(&objects);
        seen |= visible;
        delivered |= troopers(&snapshot) >= initial + 4;
        if (seen && !visible) { departed = true; break; }
    }
    fprintf(stderr, "dropship seen=%d delivered=%d departed=%d troopers=%d -> %d\n",
            seen, delivered, departed, initial, troopers(&snapshot));
    RTS_CHECK(descended && ascending && released == 5 && smooth_ticks > 0, "dropship", "move between animation frame changes");
    RTS_CHECK(rts_game_model_load(model, &config), "dropship save", "reload Human01");
    RTS_RUN(saved_flight());
    RTS_RUN(expansion(model));
    rts_game_model_destroy(model);
    RTS_CHECK(seen && delivered && departed, "dropship", "deliver all four Troopers and remove ship object");
    return 0;
}
