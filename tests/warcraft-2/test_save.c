#include "t_local.h"
#include "warcraft-2.h"
#include "w2_local.h"

#include <stdlib.h>
#include <sys/stat.h>

#define CHECK(c) RTS_CHECK(c, "Warcraft II saves", #c)

static mobj_t *by_id(uint32_t id) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function == P_MobjThinker && ((mobj_t *)th)->id == id) return (mobj_t *)th;
    return NULL;
}

static int programs(void) {
    w2_mission_t *mission = level.mission;
    CHECK(mission && mission->scripts.signature && mission->scripts.player[2].pc && !mission->scripts.player[consoleplayer].pc);
    w2_scripts_t initial = mission->scripts;
    uint32_t     clean   = G_Consistency();
    size_t       size    = G_SaveExtraSize();
    uint8_t     *data    = malloc(size);
    CHECK(data && size > sizeof(initial));
    mission->scripts.player[2].vars[W2_AI_WORKERS] = 9;
    CHECK(G_Consistency() != clean);
    mission->scripts.player[2].wait = 4321;
    mission->progress.countdown     = 157;
    G_SaveExtra(data);
    size_t tail = size - sizeof(initial);
    mission->progress.countdown = 0;
    mission->scripts = initial;
    CHECK(!G_LoadExtra(data, tail) && mission->progress.countdown == 0);
    CHECK(!memcmp(&mission->scripts, &initial, sizeof(initial)));
    uint32_t unchanged = G_Consistency();
    data[tail] ^= 1;
    CHECK(!G_LoadExtra(data, size) && G_Consistency() == unchanged);
    data[tail] ^= 1;
    CHECK(G_LoadExtra(data, size) && mission->scripts.player[2].wait == 4321 && mission->progress.countdown == 157);
    w2_scripts_t bad = mission->scripts;
    bad.player[2].pc = 0;
    CHECK(!w2_scripts_restore(&bad));
    bad.player[2].pc = UINT16_MAX;
    CHECK(!w2_scripts_restore(&bad));
    unchanged = G_Consistency();
    size_t old = tail - sizeof(mission->progress);
    memmove(data + old, data + tail, sizeof(initial));
    CHECK(!G_LoadExtra(data, old + sizeof(initial)));
    CHECK(!G_LoadExtra(data, old) && G_Consistency() == unchanged);
    CHECK(!W2_PrepareMatch(data, old) && !W2_LoadMatch(data, old));
    free(data);
    mission->scripts = initial;
    return 0;
}

/* Region changes are mandatory on maps with a REGM plane. */
static int regions(void) {
    w2_pud_t *pud = level.native_data;
    CHECK(pud && pud->regions);
    app_t      app    = {.win = {640, 480}};
    AiContext  ai     = {0};
    hudtext_t  hud    = {0};
    void      *backup = NULL;
    size_t     length = 0;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    CHECK(G_SaveGameBlob(&backup, &length, "Original terrain", &app, &ai, &hud));
    size_t   count    = (size_t)level.width * level.height;
    size_t   bytes    = 4 + count * sizeof(*pud->regions);
    size_t   size     = G_SaveExtraSize();
    size_t   offset   = size - sizeof(w2_progress_t) - sizeof(w2_scripts_t) - bytes;
    uint8_t *before   = malloc(size);
    uint8_t *after    = malloc(size);
    uint32_t original = G_ConsistencyExtra(0);
    CHECK(before && after && offset < size);
    G_SaveExtra(before);
    CHECK(!memcmp(before + offset, "REGM", 4));
    int tree = -1;
    for (int i = 1; i < (int)count; ++i) {
        if (i % level.width && pud->regions[i] == 0xfffe && level.cell_terrain[i] == 2 && pud->regions[i - 1] == 0x4000) {
            tree = i;
            break;
        }
    }
    CHECK(tree >= 0);
    w2_remove_tree(L_Cell(&level, tree));
    CHECK(pud->regions[tree] == 0x4000);
    G_SaveExtra(after);
    uint32_t cleared = G_ConsistencyExtra(0);
    CHECK(cleared != original);
    CHECK(!G_LoadExtra(after, offset + bytes - 1) && G_ConsistencyExtra(0) == cleared);
    CHECK(G_LoadExtra(before, size) && pud->regions[tree] == 0xfffe && G_ConsistencyExtra(0) == original);
    CHECK(G_LoadExtra(after, size) && pud->regions[tree] == 0x4000 && G_ConsistencyExtra(0) == cleared);
    CHECK(G_LoadExtra(before, size));
    memmove(after + offset, after + offset + bytes, size - offset - bytes);
    CHECK(!G_LoadExtra(after, size - bytes) && pud->regions[tree] == 0xfffe);
    CHECK(G_LoadGameBlob(backup, length, &app, &ai, &hud) && G_ConsistencyExtra(0) == original);
    free(backup);
    free(after);
    free(before);
    return 0;
}

int        main(void) {
    mkdir("build/test-user", 0777);
    G_InitGame();
    P_InitThinkers();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level));
    CHECK(G_LoadLevelData(g_game_default_root, &level));
    CHECK(P_LoadThings(NULL) == 64);
    CHECK(P_InitSight());
    RTS_RUN(programs());
    RTS_RUN(regions());
    mobjlist_t list = P_ListMobjs();
    CHECK(list.count == 64);
    mobj_t *first = list.items[0], *other = list.items[1];
    uint32_t first_id = first->id, other_id = other->id;
    fixed3_t at = first->core.position;
    first->hp                      = 17;
    first->target                  = other;
    first->w2.mana                 = 123;
    first->w2.recovery             = 31;
    first->w2.buffs[W2_BUFF_HASTE] = 456;
    first->w2.cast.spell           = W2_SPELL_HASTE;
    first->w2.cast.target          = other->id;
    first->w2.repair.target        = other->id;
    first->transport.carrier       = other->id;
    level.w2_research[consoleplayer] = UINT64_C(1) << W2_UPGRADE_DEATH_AND_DECAY;
    level.player_resources[consoleplayer][0] = 1234;
    level.w2_tally[consoleplayer] = (w2_tally_t){.units = 4, .buildings = 2, .resources = {900, 450, 70},
                                                 .kills = 3, .razings = 1, .score = 640};
    leveltime = 321;
    W2_SeedCombat(777);
    W2_SyncRand();
    uint32_t dice = W2_CombatState();
    int count = list.count;
    P_FreeMobjList(&list);
    mobj_t *shot = w2_spawn_effect(first, W2_FX_ARROW, first->core.position);
    CHECK(shot);
    shot->w2.fx.end = other->core.position;
    shot->w2.fx.subject = other->id;
    shot->w2.fx.basic = 12;
    uint32_t shot_id = shot->id;
    ++count;
    level.sides = 0x05; level.foes = 0x04;
    level.side_stats[consoleplayer] = (sidestats_t){.kills = 3, .losses = 2, .team = 1};

    app_t app = {.win = {640, 480}, .cam = {12.5f, 30.0f}};
    AiContext ai;
    P_AiInit(&ai);
    P_AiAttachGame(&ai, G_AiInterface());
    hudtext_t hud = {0};
    const char *path = "build/test-user/test.sav";
    CHECK(G_SaveGame(path, "Test", &app, &ai, &hud));
    saveinfo_t info;
    CHECK(G_SaveInfo(path, &info) && !strcmp(info.name, "Test") && strstr(info.map, "ALAMO.PUD"));

    /* A tree felled after the save stands again after the load. */
    int tree = -1;
    for (int i = 0; i < level.width * level.height && tree < 0; ++i)
        if (level.cell_terrain[i] == 2) tree = i;
    CHECK(tree >= 0);
    ivec2_t tree_cell = {tree % level.width, tree / level.width};
    uint16_t tree_tile = level.tile_ids[tree];

    /* Play on, then restore: the thinkers, links, stock and clock come back. */
    w2_remove_tree(tree_cell);
    CHECK(level.cell_terrain[tree] == 0 && level.tile_ids[tree] != tree_tile);
    first->hp = 1;
    first->target = NULL;
    first->core.position.x += 5 * FIXED_ONE;
    level.player_resources[consoleplayer][0] = 0;
    leveltime = 0;
    level.sides = level.foes = 0;
    memset(level.side_stats, 0, sizeof(level.side_stats));
    memset(level.w2_tally, 0, sizeof(level.w2_tally));
    W2_SeedCombat(1);
    app.cam = (fvec2_t){0, 0};
    CHECK(G_LoadGame(path, &app, &ai, &hud));
    CHECK(level.cell_terrain[tree] == 2 && level.tile_ids[tree] == tree_tile);
    list = P_ListMobjs();
    CHECK(list.count == count);
    P_FreeMobjList(&list);
    first = by_id(first_id);
    other = by_id(other_id);
    CHECK(first && other && first->hp == 17 && first->target == other);
    CHECK(first->core.position.x == at.x && first->core.position.y == at.y);
    CHECK(first->info && first->thinker.function == P_MobjThinker);
    CHECK(level.player_resources[consoleplayer][0] == 1234 && leveltime == 321);
    CHECK(level.sides == 0x05 && level.foes == 0x04 && level.outcome == OUTCOME_NONE);
    CHECK(G_SideStats(consoleplayer)->kills == 3 && G_SideStats(consoleplayer)->losses == 2 &&
          G_SideStats(consoleplayer)->team == 1);
    CHECK(app.cam.x == 12.5f && app.cam.y == 30.0f);
    CHECK(W2_CombatState() == dice);
    CHECK(W2_Tally(consoleplayer)->units == 4 && W2_Tally(consoleplayer)->buildings == 2 &&
          W2_Tally(consoleplayer)->resources[0] == 900 && W2_Tally(consoleplayer)->resources[1] == 450 &&
          W2_Tally(consoleplayer)->resources[2] == 70 && W2_Tally(consoleplayer)->kills == 3 &&
          W2_Tally(consoleplayer)->razings == 1 && W2_Tally(consoleplayer)->score == 640);
    CHECK(first->w2.mana == 123 && first->w2.recovery == 31 && first->w2.buffs[W2_BUFF_HASTE] == 456);
    CHECK(first->w2.cast.spell == W2_SPELL_HASTE && first->w2.cast.target == other_id);
    CHECK(first->w2.repair.target == other_id && first->transport.carrier == other_id);
    CHECK(W2_HasResearch(consoleplayer, W2_UPGRADE_DEATH_AND_DECAY));
    shot = by_id(shot_id);
    CHECK(shot && shot->target == first && shot->w2.fx.subject == other_id && shot->w2.fx.basic == 12);

    /* resume both a saved CD pixel trace and a current point-to-point arrow */
    for (int legacy = 1; legacy >= 0; --legacy) {
        mobj_t *archer = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14.5, 14.5), 0), MT_ARCHER);
        mobj_t *grunt  = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(18.5, 12.5), 0), MT_GRUNT);
        W2_SetLegacy(legacy);
        CHECK(archer && grunt && w2_fire_projectile(archer, grunt, 0));
        W2_SetLegacy(false);
        uint32_t grunt_id = grunt->id;
        int      elapsed  = legacy ? 6 : 2;
        int      impact   = legacy ? 13 : 5;
        shot    = (mobj_t *)thinkercap.prev;
        shot_id = shot->id;
        for (int i = 0; i < elapsed; ++i) {
            CHECK(P_TickMobjState(shot));
        }
        CHECK(legacy ? shot->missile.age == 60 : shot->w2.fx.age == 2);
        CHECK(G_SaveGame(path, "In flight", &app, &ai, &hud));
        for (int run = 0; run < 2; ++run) {
            if (run) {
                CHECK(G_LoadGame(path, &app, &ai, &hud));
                shot  = by_id(shot_id);
                grunt = by_id(grunt_id);
                CHECK(shot && grunt && (legacy ? shot->missile.age == 60 : shot->w2.fx.age == 2));
            }
            for (int i = elapsed; i < impact - 1; ++i) {
                CHECK(P_TickMobjState(shot));
            }
            CHECK(!P_TickMobjState(shot) && grunt->hp < grunt->max_hp);
            if (!run) {
                dice = G_Consistency();
            } else {
                CHECK(G_Consistency() == dice);
            }
        }
    }

    /* The delayed shard and the bounce resume with the same visual rows,
     * damage order and RNG after both original participants disappear. */
    fixed3_t start = fixed3_from_fixed2(FIXED2_LIT(14.5, 14.5), 0);
    mobj_t *caster = P_SpawnMobj(start, MT_MAGE);
    mobj_t *victim = P_SpawnMobj(start, MT_GRUNT);
    mobj_t *bounce = w2_spawn_effect(caster, W2_FX_FIREBALL, start);
    mobj_t *decay = w2_spawn_effect(caster, W2_FX_DECAY, start);
    CHECK(caster && victim && bounce && decay);
    bounce->w2.fx.end.x += FIXED_ONE / 2;
    bounce->w2.fx.subject = victim->id;
    decay->w2.cast.spell = W2_SPELL_DECAY;
    w2_delay_effect(decay, 3);
    mobj_t obsolete = *decay;
    obsolete.core.state_id = W2_EFFECT_STATE;
    CHECK(!G_SavedObjectValid(&obsolete));
    CHECK(P_TickMobjState(bounce) && bounce->core.state_id == W2_FX_BOUNCE(W2_FX_FIREBALL));
    CHECK(decay->core.state_id == W2_FX_WAIT(W2_FX_DECAY) && !(decay->traits & MF_RENDERABLE));
    P_RemoveMobj(caster);
    P_RemoveMobj(victim);
    CHECK(!decay->target && !bounce->target && !P_MobjById(bounce->w2.fx.subject));
    uint32_t bounce_id = bounce->id, decay_id = decay->id;
    CHECK(G_SaveGame(path, "Bounce and launch", &app, &ai, &hud));
    struct {
        uint32_t hash;
        int bounce_frame, decay_frame;
    } effects[20];
    for (int run = 0; run < 2; ++run) {
        if (run) {
            CHECK(G_LoadGame(path, &app, &ai, &hud));
            bounce = by_id(bounce_id);
            decay = by_id(decay_id);
            CHECK(bounce && decay && !bounce->target && !decay->target);
        }
        for (size_t t = 0; t < sizeof(effects) / sizeof(*effects); ++t) {
            P_TickMobjState(bounce);
            P_TickMobjState(decay);
            uint32_t hash = G_Consistency();
            if (run) {
                CHECK(hash == effects[t].hash);
                CHECK(bounce->core.frame == effects[t].bounce_frame && decay->core.frame == effects[t].decay_frame);
            } else {
                effects[t].hash = hash;
                effects[t].bounce_frame = bounce->core.frame;
                effects[t].decay_frame = decay->core.frame;
            }
        }
        CHECK(bounce->remove && decay->remove);
    }

    /* follow and defend use the saved actor reference in separate
     * orders. Restore the leader by ID after clearing the escort. */
    mobj_t *escort = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14.5, 14.5), 0), MT_FOOTMAN);
    mobj_t *leader = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(19.5, 16.5), 0), MT_KNIGHT);
    CHECK(escort && leader);
    uint32_t escort_id = escort->id;
    uint32_t leader_id = leader->id;
    ticcmd_t follow    = {.order = TC_ORDER, .count = 1, .units = {escort_id}, .target = leader_id, .position = leader->core.position};
    G_RunTiccmd(escort->owner, &follow);
    CHECK(escort->w2.march == W2_FOLLOW && escort->target == leader);
    uint32_t escort_state = G_Consistency();
    CHECK(G_SaveGame(path, "Escort", &app, &ai, &hud));
    G_RunTiccmd(escort->owner, &(ticcmd_t){.order = TC_STOP, .count = 1, .units = {escort_id}});
    CHECK(!escort->target && !escort->w2.march);
    CHECK(G_LoadGame(path, &app, &ai, &hud) && G_Consistency() == escort_state);
    escort = by_id(escort_id);
    leader = by_id(leader_id);
    CHECK(escort && leader && escort->target == leader && escort->w2.march == W2_FOLLOW);

    /* boarding order differs from allocation order. Restore the selected
     * passenger, its slot, and a pending unload with its carrier. */
    mobj_t *ship = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(20, 17), 0), MT_HUMAN_TRANSPORT);
    CHECK(ship);
    escort->core.position = leader->core.position;
    CHECK(W2_BoardOrder(leader, ship) && P_TickTransport(leader));
    CHECK(W2_BoardOrder(escort, ship) && P_TickTransport(escort));
    CHECK(!escort->w2.march && !escort->target);
    ship->transport.unloading  = true;
    ship->transport.unload_one = leader_id;
    uint32_t ship_id    = ship->id;
    uint32_t ship_state = G_Consistency();
    uint32_t seats[2]   = {0};
    CHECK(G_SaveGame(path, "Passengers", &app, &ai, &hud));
    leader->w2.seat = 0;
    CHECK(ship_state != G_Consistency());
    CHECK(G_LoadGame(path, &app, &ai, &hud) && G_Consistency() == ship_state);
    ship = by_id(ship_id);
    CHECK(ship && ship->transport.unloading && ship->transport.unload_one == leader_id);
    CHECK(W2_PassengerIds(ship, seats, 2) == 2 && seats[0] == leader_id && seats[1] == escort_id);

    /* Both obsolete Footman timings must be rejected without conversion. */
    mobj_t *barracks = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(14, 14), 0), MT_HUMAN_BARRACKS);
    CHECK(barracks);
    uint32_t      id    = barracks->id;
    production_t *queue = P_EnsureMobjProduction(barracks);
    CHECK(queue);
    queue->product_class = RTS_PRODUCT_UNIT;
    queue->product_type  = MT_FOOTMAN;
    queue->actor_id      = MT_FOOTMAN;
    queue->queue_count   = 2;
    queue->time_ms       = 12000;
    queue->time_left_ms  = 6000;
    queue->pending[0]    = (productionitem_t){MT_FOOTMAN, RTS_PRODUCT_UNIT, MT_FOOTMAN, 12000};
    CHECK(G_SaveGame(path, "Earlier build", &app, &ai, &hud) && !G_LoadGame(path, &app, &ai, &hud));
    CHECK(by_id(id)->production == queue && queue->time_ms == 12000 && queue->time_left_ms == 6000);
    queue->time_ms            = 613 * RTS_TICK_MS;
    queue->time_left_ms       = queue->time_ms / 3;
    queue->pending[0].time_ms = queue->time_ms;
    CHECK(G_SaveGame(path, "CD clock", &app, &ai, &hud) && !G_LoadGame(path, &app, &ai, &hud));
    CHECK(by_id(id)->production == queue && queue->time_ms == 613 * RTS_TICK_MS);
    queue->time_ms            = 355 * RTS_TICK_MS;
    queue->time_left_ms       = queue->time_ms / 3;
    queue->pending[0].time_ms = queue->time_ms;
    CHECK(G_SaveGame(path, "Current queue", &app, &ai, &hud) && G_LoadGame(path, &app, &ai, &hud));
    queue = by_id(id)->production;
    CHECK(queue && queue->time_ms == 355 * RTS_TICK_MS && queue->time_left_ms == queue->time_ms / 3);
    CHECK(queue->pending[0].time_ms == queue->time_ms);
    queue->time_left_ms = 0;
    uint32_t waiting = G_Consistency();
    CHECK(G_SaveGame(path, "Waiting for food", &app, &ai, &hud));
    CHECK(W2_CancelProduction(by_id(id)) && queue->queue_count == 1);
    CHECK(G_LoadGame(path, &app, &ai, &hud) && G_Consistency() == waiting);
    queue = by_id(id)->production;
    CHECK(queue && queue->queue_count == 2 && !queue->time_left_ms && !queue->blocked);
    queue->pending[0].time_ms = 11999;
    CHECK(G_SaveGame(path, "Unknown duration", &app, &ai, &hud));
    CHECK(!G_LoadGame(path, &app, &ai, &hud) && by_id(id)->production == queue);

    /* A damaged file is refused rather than misread. */
    FILE *file = fopen(path, "r+b");
    CHECK(file);
    fseek(file, -9, SEEK_END);
    fputc(0x5a, file);
    fclose(file);
    CHECK(!G_SaveInfo(path, &info) && !G_LoadGame(path, &app, &ai, &hud));
    remove(path);
    P_FreeLevel(&level);
    puts("PASS: engine saved games restore mobjs, links, stock, clock and game state, and refuse damage");
    return 0;
}
