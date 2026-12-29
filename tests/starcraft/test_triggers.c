#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define CHECK(c) RTS_CHECK(c, "StarCraft trigger coverage", #c)

static void put_u16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put_u32(uint8_t *p, unsigned v) { put_u16(p, v); put_u16(p + 2, v >> 16); }
static unsigned get_u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static const char *path = "/private/tmp/sc-trigger-coverage.chk";

static int write_chunk(FILE *f, const char *tag, const void *data, size_t size) {
    uint8_t hdr[8];
    memcpy(hdr, tag, 4); put_u32(hdr + 4, (unsigned)size);
    return fwrite(hdr, 1, 8, f) != 8 || (size && fwrite(data, 1, size, f) != size);
}

/* One 32x32 map with the given owners, TRIG records and, optionally, MRGN
 * locations. The default owners are human (0) and computer (1). */
static int write_map_owned(const uint8_t *trig, size_t triggers, const uint8_t *locations,
                           size_t count, const uint8_t *owners) {
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    uint8_t dim[4], era[2] = {0}, terrain[32 * 32 * 2] = {0};
    put_u16(dim, 32); put_u16(dim + 2, 32);
    int bad = write_chunk(f, "DIM ", dim, 4) || write_chunk(f, "ERA ", era, 2) ||
        write_chunk(f, "MTXM", terrain, sizeof(terrain)) || write_chunk(f, "OWNR", owners, 12) ||
        (trig && write_chunk(f, "TRIG", trig, triggers * 2400)) ||
        (count && write_chunk(f, "MRGN", locations, count * 20));
    return fclose(f) || bad;
}

static int write_map(const uint8_t *trig, size_t triggers, const uint8_t *locations, size_t count) {
    static const uint8_t owners[12] = {6, 5};
    return write_map_owned(trig, triggers, locations, count, owners);
}

/* A trigger for player 0 with an Always condition and no actions. */
static uint8_t *trigger(void) {
    uint8_t *t = calloc(1, 2400);
    if (t) { t[2372] = 1; t[15] = 22; }
    return t;
}

static void action(uint8_t *t, int i, unsigned type, unsigned modifier, unsigned loc,
                   unsigned text, unsigned time, unsigned player, unsigned number, unsigned unit) {
    uint8_t *a = t + 320 + i * 32;
    put_u32(a, loc); put_u32(a + 4, text); put_u32(a + 12, time);
    put_u32(a + 16, player); put_u32(a + 20, number); put_u16(a + 24, unit);
    a[26] = (uint8_t)type; a[27] = (uint8_t)modifier;
}

static void tick(int n) {
    hudtext_t hud = {0};
    while (n--) G_MissionTicker(&level, NULL, &(int){0}, &hud, RTS_TICK_MS);
}

static bool load_owned(uint8_t *t, const uint8_t *locations, size_t count, const uint8_t *owners) {
    bool ok = !write_map_owned(t, t ? 1 : 0, locations, count, owners) && G_DoLoadLevel(path, &level) &&
        level.mission;
    free(t);
    return ok;
}

static bool load(uint8_t *t, const uint8_t *locations, size_t count) {
    return load_owned(t, locations, count, (const uint8_t[12]){6, 5});
}

static void unload(void) {
    P_FreeLevel(&level);
    menuleave = false; menuactive = false; netgame = false;
}

static mobj_t *spawn(int native, int owner) {
    mobj_t *u = P_SpawnMobj((fixed3_t){(native + 1) * FIXED_ONE, (owner + 1) * FIXED_ONE, 0}, (uint16_t)(native + 1));
    if (u) {
        u->owner = u->team = (uint8_t)owner;
        u->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    }
    return u;
}

/* The inventory in docs/SC_EXE_FINDINGS.md: every action and condition type
 * in the installed campaign CHKs is classified, and none is unsupported (Set
 * Doodad State is partial: traps only). */
static unsigned action_count[256], condition_count[256];
static int scan_chk(const char *file) {
    FILE *f = fopen(file, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    uint8_t *bytes = malloc((size_t)size);
    if (!bytes || fread(bytes, 1, (size_t)size, f) != (size_t)size) { free(bytes); fclose(f); return 0; }
    fclose(f);
    for (long at = 0; at + 8 <= size;) {
        unsigned n = get_u32(bytes + at + 4);
        if (!memcmp(bytes + at, "TRIG", 4)) for (unsigned off = 0; off + 2400 <= n; off += 2400) {
            const uint8_t *t = bytes + at + 8 + off;
            for (int c = 0; c < 16 && t[c * 20 + 15]; c++) condition_count[t[c * 20 + 15]]++;
            for (int a = 0; a < 64 && t[320 + a * 32 + 26]; a++) action_count[t[320 + a * 32 + 26]]++;
        }
        at += 8 + n;
    }
    free(bytes);
    return 1;
}

static int inventory(void) {
    static const char *races[] = {"terran", "zerg", "protoss"};
    static const char *folders[] = {"tutorial", "01", "02", "03", "04", "05", "06", "07", "08", "09", "10", "11", "12"};
    int files = 0;
    for (int r = 0; r < 3; r++) for (int i = 0; i < 13; i++) {
        char file[256];
        snprintf(file, sizeof(file), "data/STARCRAFT/install/campaign/%s/%s%s/staredit/scenario.chk",
                 races[r], races[r], folders[i]);
        if (i == 0) snprintf(file, sizeof(file), "data/STARCRAFT/install/campaign/%s/tutorial/staredit/scenario.chk", races[r]);
        files += scan_chk(file);
    }
    CHECK(files == 35);
    for (int id = 0; id < 256; id++) {
        if (action_count[id]) CHECK(id < SC_TRIG_ACTION_TYPES);
        if (condition_count[id]) CHECK(id < SC_TRIG_CONDITION_TYPES);
        bool unsupported = action_count[id] && sc_trigger_action_status(id) == SC_TRIG_UNSUPPORTED;
        CHECK(!unsupported);
        CHECK(!condition_count[id] || sc_trigger_condition_status(id) != SC_TRIG_UNSUPPORTED);
    }
    CHECK(action_count[5] == 81 && action_count[6] == 23 && action_count[42] == 69);
    CHECK(action_count[15] == 9 && action_count[16] == 89 && action_count[17] == 1 &&
          action_count[19] == 1 && action_count[32] == 2 && action_count[29] == 0);
    return 0;
}

static int reports(void) {
    /* One report per type however often it runs, including unknown types. */
    uint8_t *t = trigger();
    CHECK(t);
    action(t, 0, 3, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 58, 0, 0, 0, 0, 0, 0, 0);
    action(t, 2, 59, 0, 0, 0, 0, 0, 0, 0);
    action(t, 3, 57, 5, 0, 0, 0, 17, 0, 207);
    action(t, 4, 58, 0, 0, 0, 0, 0, 0, 0);
    action(t, 5, 200, 0, 0, 0, 0, 0, 0, 0);
    action(t, 6, 54, 0, 0, 0, 0, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    sc_mission_t *m = level.mission;
    CHECK(!m->trigger_warnings);
    tick(3);
    CHECK(m->trigger_warnings == 3);
    CHECK(sc_trigger_reported(m, true, 58) && sc_trigger_reported(m, true, 59) &&
          sc_trigger_reported(m, true, 200));
    CHECK(!sc_trigger_reported(m, true, 54) && !sc_trigger_reported(m, true, 3));
    unload();

    /* A disabled action is skipped, not reported; a supported one is silent. */
    t = trigger();
    CHECK(t);
    action(t, 0, 58, 0, 0, 0, 0, 0, 0, 0);
    t[320 + 28] = 2;
    action(t, 1, 13, 4, 0, 0, 0, 0, 1, 0);
    CHECK(load(t, NULL, 0));
    tick(2);
    CHECK(!((sc_mission_t *)level.mission)->trigger_warnings);
    unload();

    /* Conditions: Mission Briefing (13) shares retail's never-stub 0x4aeaf0
     * with Never (23), so it is never satisfied and never reported; an
     * unknown type is reported once and never satisfied. */
    t = trigger();
    CHECK(t);
    t[15] = 13;
    action(t, 0, 13, 4, 0, 0, 0, 0, 3, 0);
    CHECK(load(t, NULL, 0));
    tick(2);
    m = level.mission;
    CHECK(!m->trigger_warnings && !sc_trigger_reported(m, false, 13));
    CHECK(!m->switches[3]);
    unload();
    t = trigger();
    CHECK(t);
    t[15] = 99;
    action(t, 0, 13, 4, 0, 0, 0, 0, 3, 0);
    CHECK(load(t, NULL, 0));
    tick(2);
    m = level.mission;
    CHECK(m->trigger_warnings == 1 && sc_trigger_reported(m, false, 99));
    CHECK(!m->switches[3]);
    unload();
    return 0;
}

static int leaderboards(void) {
    uint8_t loc[2 * 20] = {0};
    put_u32(loc + 8, 1023); put_u32(loc + 12, 1023);     /* Location 1: the map. */
    put_u32(loc + 20, 900); put_u32(loc + 24, 900);
    put_u32(loc + 28, 1000); put_u32(loc + 32, 1000);    /* Location 2: an empty corner. */
    struct { unsigned type, loc, unit, number; int64_t expect[2]; } rows[] = {
        {17, 0, MT_MARINE - 1, 0, {3, 2}},
        {18, 1, MT_MARINE - 1, 0, {3, 2}},
        {18, 2, MT_MARINE - 1, 0, {0, 0}},
        {19, 0, 0, 0, {111, 222}},   /* Ore. */
        {19, 0, 1, 0, {7, 9}},       /* Gas. */
        {19, 0, 2, 0, {118, 231}},   /* Both. */
        {20, 0, MT_MARINE - 1, 0, {5, 6}},
        {21, 0, 7, 0, {44, 55}},     /* Custom score. */
        {33, 0, MT_MARINE - 1, 25, {3, 2}},
        {34, 1, MT_MARINE - 1, 25, {3, 2}},
        {35, 0, 0, 500, {111, 222}},
        {36, 0, MT_MARINE - 1, 25, {5, 6}},
        {37, 0, 7, 25, {44, 55}},
        {40, 0, 0, 7500, {0, 0}},
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        uint8_t *t = trigger();
        CHECK(t);
        /* The Computer Players flag lists every active slot, so both the
         * human and the computer values below are computed. */
        action(t, 0, 32, 4, 0, 0, 0, 0, 0, 0);
        action(t, 1, rows[i].type, 0, rows[i].loc, 77, 0, 0, rows[i].number, rows[i].unit);
        CHECK(load(t, loc, 2));
        consoleplayer = 0;
        for (int n = 0; n < 3; n++) CHECK(spawn(MT_MARINE - 1, 0));
        for (int n = 0; n < 2; n++) CHECK(spawn(MT_MARINE - 1, 1));
        sc_mission_t *m = level.mission;
        level.player_resources[0][0] = 111; level.player_resources[1][0] = 222;
        level.player_resources[0][1] = 7; level.player_resources[1][1] = 9;
        m->kills[0][MT_MARINE - 1] = 5; m->kills[1][MT_MARINE - 1] = 6;
        m->custom_score[0] = 44; m->custom_score[1] = 55;
        CHECK(!sc_leaderboard());
        tick(1);
        const sc_leaderboard_t *lb = sc_leaderboard();
        CHECK(lb && lb->kind != SC_LB_NONE);
        CHECK(lb->value[0] == rows[i].expect[0] && lb->value[1] == rows[i].expect[1]);
        CHECK(lb->value[2] == 0 && lb->title == (rows[i].type == 40 ? 0 : 77));
        CHECK(lb->goal == (rows[i].type >= 33) && lb->quantity == (rows[i].type >= 33 ? rows[i].number : 0));
        CHECK(lb->location == (rows[i].type == 18 || rows[i].type == 34 ? rows[i].loc : 0));
        /* Values follow the game rather than the action's moment. */
        level.player_resources[0][0] += 5;
        tick(1);
        CHECK(sc_leaderboard()->value[0] == rows[i].expect[0] +
              (rows[i].type == 19 && rows[i].unit != 1 ? 5 : rows[i].type == 35 ? 5 : 0));
        unload();
    }

    /* The latest leaderboard replaces the active one; Computer Players
     * stores Set, Clear and Toggle, and is separate from the leaderboard. */
    uint8_t *t = trigger();
    CHECK(t);
    action(t, 0, 17, 0, 0, 5, 0, 0, 0, MT_MARINE - 1);
    action(t, 1, 32, 4, 0, 0, 0, 0, 0, 0);
    action(t, 2, 20, 0, 0, 6, 0, 0, 0, MT_MARINE - 1);
    action(t, 3, 32, 6, 0, 0, 0, 0, 0, 0);
    action(t, 4, 32, 6, 0, 0, 0, 0, 0, 0);
    action(t, 5, 32, 5, 0, 0, 0, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    tick(1);
    const sc_leaderboard_t *lb = sc_leaderboard();
    CHECK(lb && lb->kind == SC_LB_KILLS && lb->title == 6);
    CHECK(!((sc_mission_t *)level.mission)->leaderboard_computers);
    unload();
    t = trigger();
    CHECK(t);
    action(t, 0, 32, 4, 0, 0, 0, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    tick(1);
    CHECK(((sc_mission_t *)level.mission)->leaderboard_computers && !sc_leaderboard());
    unload();

    /* 0x4b0fc0 lists in-game type 2 (CHK OWNR 6) players only, and every
     * active slot once the Computer Players flag is set. */
    t = trigger();
    CHECK(t);
    action(t, 0, 20, 0, 0, 77, 0, 0, 0, MT_MARINE - 1);
    CHECK(load(t, NULL, 0));
    consoleplayer = 0;
    for (int n = 0; n < 3; n++) CHECK(spawn(MT_MARINE - 1, 0));
    for (int n = 0; n < 2; n++) CHECK(spawn(MT_MARINE - 1, 1));
    sc_mission_t *cm = level.mission;
    cm->kills[0][MT_MARINE - 1] = 5; cm->kills[1][MT_MARINE - 1] = 6;
    tick(1);
    lb = sc_leaderboard();
    CHECK(lb && lb->value[0] == 5 && lb->value[1] == 0);
    unload();
    t = trigger();
    CHECK(t);
    action(t, 0, 32, 4, 0, 0, 0, 0, 0, 0);
    action(t, 1, 20, 0, 0, 77, 0, 0, 0, MT_MARINE - 1);
    CHECK(load(t, NULL, 0));
    consoleplayer = 0;
    for (int n = 0; n < 3; n++) CHECK(spawn(MT_MARINE - 1, 0));
    for (int n = 0; n < 2; n++) CHECK(spawn(MT_MARINE - 1, 1));
    cm = level.mission;
    cm->kills[0][MT_MARINE - 1] = 5; cm->kills[1][MT_MARINE - 1] = 6;
    tick(1);
    lb = sc_leaderboard();
    CHECK(lb && lb->value[0] == 5 && lb->value[1] == 6);
    unload();
    return 0;
}

static int portrait(void) {
    uint8_t *t = trigger();
    CHECK(t);
    action(t, 0, 29, 0, 0, 0, 100, 0, 0, MT_MARINE - 1);
    CHECK(load(t, NULL, 0));
    uint16_t unit = 0;
    int ms = 0;
    CHECK(!sc_talking_portrait(&unit, &ms));
    tick(1);
    CHECK(sc_talking_portrait(&unit, &ms) && unit == MT_MARINE - 1 && ms == 100);
    tick(3);
    CHECK(sc_talking_portrait(&unit, &ms) && ms == 100 - 3 * RTS_TICK_MS);
    tick(1);
    CHECK(!sc_talking_portrait(&unit, &ms));
    CHECK(!((sc_mission_t *)level.mission)->portrait_unit);
    unload();
    /* A zero duration shows nothing. */
    t = trigger();
    CHECK(t);
    action(t, 0, 29, 0, 0, 0, 0, 0, 0, MT_SCV - 1);
    CHECK(load(t, NULL, 0));
    tick(1);
    CHECK(!sc_talking_portrait(NULL, NULL));
    CHECK(!((sc_mission_t *)level.mission)->portrait_unit);
    unload();
    /* A remote player's trigger must not replace the local presentation. */
    t = trigger();
    CHECK(t);
    t[2372] = 0;
    t[2373] = 1;
    action(t, 0, 29, 0, 0, 0, 500, 0, 0, MT_SCV - 1);
    CHECK(load(t, NULL, 0));
    consoleplayer = 0;
    tick(1);
    CHECK(!sc_talking_portrait(&unit, &ms));
    unload();
    return 0;
}

static int ai_scripts(void) {
    /* Retail 0x489eb0 gates the whole path: a Computer (CHK OWNR 5) owner
     * runs any id present in aiscript.bin, every other owner does nothing.
     * A present script is kept for the owner; one the engine cannot carry
     * out reports once per id. Shared-vision +Vi is handled before the gate
     * and is not recorded. */
    uint8_t *t = trigger();
    CHECK(t);
    memset(t + 2372, 0, 8); t[2373] = 1;               /* Player 1: Computer. */
    action(t, 0, 3, 0, 0, 0, 0, 0, 0, 0);              /* Preserve Trigger. */
    action(t, 1, 16, 0, 9, 0, 0, 0, 0x41756c56, 0);    /* VluA at location 9. */
    action(t, 2, 15, 0, 0, 0, 0, 0, 0x63697553, 0);    /* Suic. */
    action(t, 3, 15, 0, 0, 0, 0, 0, 0x3169562b, 0);    /* +Vi1. */
    CHECK(load(t, NULL, 0));
    sc_mission_t *m = level.mission;
    tick(1);
    CHECK(m->ai_script[1].id == 0x63697553 && m->ai_script[1].location == 0 && m->ai_script[1].runs == 2);
    CHECK(m->ai_script[0].id == 0);
    CHECK(m->ai_thread_count == 2 && !m->ai_fallback_count);
    tick(1);
    CHECK(m->ai_fallback_count == 2 && m->ai_fallback[0] == 0x63697553 && m->ai_fallback[1] == 0x41756c56);
    CHECK(m->trigger_warnings == 2);
    tick(1);
    CHECK(m->ai_fallback_count == 2 && m->trigger_warnings == 2 && m->ai_script[1].runs == 6);
    CHECK(sc_player_ai(1) && !sc_player_ai(0));
    unload();

    /* A human (OWNR 6) owner runs nothing at all: no record, no report. */
    t = trigger();
    CHECK(t);
    action(t, 0, 16, 0, 9, 0, 0, 0, 0x41756c56, 0);
    action(t, 1, 15, 0, 0, 0, 0, 0, 0x63697553, 0);
    action(t, 2, 15, 0, 0, 0, 0, 0, 0x3169562b, 0);
    CHECK(load(t, NULL, 0));
    m = level.mission;
    tick(1);
    CHECK(m->ai_script[0].id == 0 && !m->ai_fallback_count && !m->trigger_warnings);
    CHECK(!sc_player_ai(0));
    unload();

    /* An id absent from aiscript.bin does nothing, even for a Computer. */
    t = trigger();
    CHECK(t);
    memset(t + 2372, 0, 8); t[2373] = 1;
    action(t, 0, 16, 0, 20, 0, 0, 0, 0x74657374, 0);   /* absent from the table. */
    CHECK(load(t, NULL, 0));
    m = level.mission;
    tick(1);
    CHECK(m->ai_script[1].id == 0 && !sc_player_ai(1) && m->trigger_warnings == 1);
    unload();

    /* ClrC keeps its location. */
    t = trigger();
    CHECK(t);
    memset(t + 2372, 0, 8); t[2373] = 1;
    action(t, 0, 16, 0, 20, 0, 0, 0, 0x43726c43, 0);   /* ClrC at location 20. */
    CHECK(load(t, NULL, 0));
    m = level.mission;
    tick(1);
    CHECK(m->ai_script[1].id == 0x43726c43 && m->ai_script[1].location == 20 && m->ai_script[1].runs == 1);
    unload();
    return 0;
}

enum { AIS_TEST_ID = 0x54534554, AIS_FORK = 0x4b524f46, AIS_BAD = 0x21444142,
       AIS_OWN = 0x4e574f4e, AIS_TURRET = 0x52555454, AIS_NOOWN_BAD = 0x424e4f4e,
       AIS_BAD_ROW = 0x574f5242, AIS_BAD_PC = 0x21435042,
       AIS_TURRET_ROW = 4, AIS_TURRET_TYPE = AIS_TURRET_ROW + 1, AIS_TABLE = 89 };
static mobj_t *spawn_at(int type_id, int owner, int cx, int cy);

static int ai_thread_state_case(const char *root) {
    CHECK(load(NULL, NULL, 0));
    sc_aiscript_root(root);
    sc_mission_t *m = level.mission;
    sc_ai_script_start(m, 1, AIS_TEST_ID, 0);
    CHECK(m->ai_on[1] && m->ai_thread[0].id == AIS_TEST_ID);
    sc_aiscript_frame(m);
    sc_ai_thread_t *thread = &m->ai_thread[0];
    CHECK(thread->id == AIS_TEST_ID && thread->pc == 18 && thread->wait_frames == 2);
    /* Seed 1 gives 346. Its low byte exactly matches the threshold. */
    CHECK(thread->depth == 1 && thread->stack[0] == 7 && m->rng == 22695478u);
    CHECK(m->ai_fallback_count == 1 && m->ai_fallback[0] == AIS_TEST_ID);

    uint32_t hash = G_ConsistencyExtra(0);
    sc_ai_thread_t valid = *thread;
    thread->id ^= 1; CHECK(G_ConsistencyExtra(0) != hash); *thread = valid;
    thread->pc++; CHECK(G_ConsistencyExtra(0) != hash); *thread = valid;
    thread->wait_frames++; CHECK(G_ConsistencyExtra(0) != hash); *thread = valid;
    thread->depth = 0; CHECK(G_ConsistencyExtra(0) != hash); *thread = valid;
    thread->stack[0]++; CHECK(G_ConsistencyExtra(0) != hash); *thread = valid;
    m->rng ^= 1; CHECK(G_ConsistencyExtra(0) != hash); m->rng ^= 1;
    m->ai_on[1] = false; CHECK(G_ConsistencyExtra(0) != hash); m->ai_on[1] = true;

    size_t size = G_SaveExtraSize();
    void *blob = malloc(size);
    CHECK(blob);
    G_SaveExtra(blob);
    uint32_t end_hash = 0;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            m->rng = 0;
            m->ai_on[1] = false;
            CHECK(G_LoadExtra(blob, size) && G_ConsistencyExtra(0) == hash);
        }
        sc_aiscript_frame(m);
        CHECK(thread->wait_frames == 1 && thread->depth == 1);
        sc_aiscript_frame(m);
        sc_aiscript_frame(m);
        CHECK(!m->ai_thread_count && !thread->id && !thread->depth && !thread->wait_frames && m->ai_fallback_count == 1);
        /* The next draw is 130, so the same script falls through to stop.
         * A subsequent simulation consumer must see the third draw. */
        sc_ai_script_start(m, 1, AIS_TEST_ID, 0);
        sc_aiscript_frame(m);
        CHECK(!m->ai_thread_count && m->rng == 2156045615u);
        CHECK(sc_random() == 10982);
        if (!pass) end_hash = G_ConsistencyExtra(0);
        else CHECK(G_ConsistencyExtra(0) == end_hash);
    }
    /* Reject out-of-range values and in-range offsets into operands. */
    sc_mission_t *record = blob;
    sc_ai_thread_t invalid[7];
    for (int i = 0; i < 7; ++i) invalid[i] = valid;
    invalid[0].depth = SC_AI_CALL_DEPTH + 1;
    invalid[1].pc = UINT32_MAX;
    invalid[2].pc = 16;
    invalid[3].owner = 8;
    invalid[4].id++;
    invalid[5].stack[0] = 5;
    invalid[6].stack[0] = 8; /* Valid opcode, but not a return address. */
    for (int i = 0; i < 7; ++i) {
        record->ai_thread[0] = invalid[i];
        CHECK(!G_LoadExtra(blob, size) && G_ConsistencyExtra(0) == end_hash);
    }
    record->ai_thread[0] = valid;
    record->ai_thread_count = SC_AI_THREADS + 1;
    CHECK(!G_LoadExtra(blob, size) && G_ConsistencyExtra(0) == end_hash);
    record->ai_thread_count = 1;
    record->ai_phase = RTS_TICRATE;
    CHECK(!G_LoadExtra(blob, size) && G_ConsistencyExtra(0) == end_hash);
    record->ai_phase = 0;
    CHECK(G_LoadExtra(blob, size) && thread->id);
    free(blob);
    unload();
    /* The asset bank is still cached, the previous mission was mid-call. */
    CHECK(load(NULL, NULL, 0));
    sc_aiscript_root(root);
    m = level.mission;
    sc_aiscript_frame(m);
    CHECK(m->rng == 1 && !m->ai_thread[0].id && !m->ai_on[1]);
    return 0;
}

typedef struct { int count, source; } script_rng_t;
static uint32_t shared_script_random(void *ctx, int source) {
    script_rng_t *draw = ctx; ++draw->count; draw->source = source; return sc_random();
}
static int shared_rng_frame(mobj_t *marine, unsigned script, int *cooldown, uint32_t *hash) {
    sc_mission_t *m = level.mission;
    script_rng_t draw = {0}; sc_script_host_t host = {shared_script_random, NULL, NULL, NULL, &draw};
    sc_script_t cursor; CHECK(sc_script_start(sc_iscript_bin(), &cursor, script, 0, &host));
    CHECK(draw.count == 1 && draw.source == 3 && m->rng == 45390955u);
    uint32_t before_skip = m->rng;
    (void)G_WeaponCooldown(NULL, NULL, 1000);
    CHECK(m->rng == before_skip);
    *cooldown = G_WeaponCooldown(marine, NULL, 1000);
    CHECK(m->rng == 4289395752u && *cooldown == 1042);
    sc_ai_script_start(m, 1, AIS_TEST_ID, 0);
    sc_aiscript_frame(m);
    CHECK(m->ai_thread[0].id == AIS_TEST_ID && m->ai_thread[0].pc == 18);
    CHECK(m->rng == 3578422345u);
    *hash = G_ConsistencyExtra(0);
    return 0;
}
static int shared_rng_replay(const char *root) {
    unload(); CHECK(load(NULL, NULL, 0)); sc_aiscript_root(root);
    blob_t images = {0};
    CHECK(sc_iscript_load("data/STARCRAFT") && sc_read("data/STARCRAFT", "arr/images.dat", &images));
    unsigned ni = (unsigned)(images.size / 38);
    CHECK(ni > 136);
    unsigned script = read_u32_le(images.bytes + ni * 10u + 136u * 4u);
    W_FreeFile(&images);
    mobj_t *marine = spawn(MT_MARINE - 1, 1); CHECK(marine);
    sc_mission_t *m = level.mission;
    m->rng = 2; /* rolls 180, 170, then 74: AI random_jump takes its real branch. */
    size_t size = G_SaveExtraSize(); void *saved = malloc(size); CHECK(saved); G_SaveExtra(saved);
    int cooldown_a, cooldown_b; uint32_t hash_a, hash_b;
    CHECK(!shared_rng_frame(marine, script, &cooldown_a, &hash_a));
    CHECK(G_LoadExtra(saved, size) && !shared_rng_frame(marine, script, &cooldown_b, &hash_b));
    CHECK(cooldown_a == cooldown_b && hash_a == hash_b);
    free(saved); unload(); return 0;
}

static int ai_children(const char *root) {
    unload();
    uint8_t loc[20] = {0};
    put_u32(loc + 8, 320); put_u32(loc + 12, 160);
    CHECK(load(NULL, loc, 1));
    sc_aiscript_root(root);
    sc_mission_t *m = level.mission;
    m->elapsed_ms = 59999;
    sc_ai_script_start(m, 1, AIS_FORK, 1);
    sc_aiscript_frame(m);
    CHECK(!m->ai_thread_count && !m->ai_fallback_count);
    uint32_t hash = G_ConsistencyExtra(0);
    m->elapsed_ms++;
    CHECK(G_ConsistencyExtra(0) != hash);
    sc_ai_script_start(m, 1, AIS_FORK, 1);
    m->loc_right[0] = 32;
    sc_aiscript_frame(m);
    CHECK(m->ai_thread_count == 2 && !m->ai_fallback_count);
    sc_ai_thread_t *parent = m->ai_thread, *child = parent + 1;
    CHECK(parent->pc == 15 && parent->wait_frames == 2 && parent->depth == 1 && parent->stack[0] == 26);
    CHECK(child->pc == 16 && !child->wait_frames && !child->depth && !child->stack[0]);
    CHECK(child->id == AIS_FORK && child->owner == 1 && child->location == 1);
    CHECK(child->right == 320 && child->bottom == 160 && parent->right == 320);
    size_t size = G_SaveExtraSize();
    void *save = malloc(size);
    CHECK(save);
    G_SaveExtra(save);
    hash = G_ConsistencyExtra(0);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) CHECK(G_LoadExtra(save, size) && G_ConsistencyExtra(0) == hash);
        sc_aiscript_frame(m);
        CHECK(parent->wait_frames == 1 && child->wait_frames == 3 && child->pc == 19);
        sc_aiscript_frame(m);
        sc_aiscript_frame(m);
        CHECK(m->ai_thread_count == 1 && m->ai_thread[0].wait_frames == 1);
        sc_aiscript_frame(m);
        sc_aiscript_frame(m);
        CHECK(!m->ai_thread_count && !m->ai_fallback_count);
    }
    free(save);
    sc_ai_script_start(m, 1, AIS_BAD, 0);
    sc_aiscript_frame(m);
    CHECK(!m->ai_thread_count && m->ai_fallback_count == 1 && m->ai_fallback[0] == AIS_BAD);

    /* A newer script stops first. Only the next parent can claim its
     * slot. All other parents keep running even when allocation fails. */
    for (int i = 0; i < SC_AI_THREADS; ++i) sc_ai_script_start(m, 1, AIS_FORK, 1);
    m->ai_thread[SC_AI_THREADS - 1].pc = 3; /* stop */
    sc_aiscript_frame(m);
    CHECK(m->ai_thread_count == SC_AI_THREADS && m->ai_thread[SC_AI_THREADS - 1].pc == 16);
    for (int i = 0; i < SC_AI_THREADS - 1; ++i) CHECK(m->ai_thread[i].wait_frames == 2);
    return 0;
}

static int ai_notowns(const char *root) {
    /* TMCu at file 0x09d3 contains: 01 74 00 c7 09 (notowns_jump
     * for unit row 116 to file 0x09c7). Bind that real cursor as well as
     * exercising short, bounded scripts where each branch reaches a wait. */
    blob_t native = {0};
    CHECK(W_ReadFile("data/STARCRAFT/native/scripts/aiscript.bin", &native));
    CHECK(native.size > 0x09d8 && native.bytes[0x09d3] == 0x01 &&
          read_u16_le(native.bytes + 0x09d4) == 116 && read_u16_le(native.bytes + 0x09d6) == 0x09c7);
    W_FreeFile(&native);
    CHECK(load(NULL, NULL, 0));
    sc_aiscript_root(NULL);
    sc_mission_t *m = level.mission;
    sc_ai_script_start(m, 1, UINT32_C(0x75434d54), 0); /* TMCu */
    CHECK(m->ai_thread_count == 1 && m->ai_thread[0].id == UINT32_C(0x75434d54));
    m->ai_thread[0].pc = 0x09d3 - 0x0534;
    CHECK(sc_aiscript_valid(m));
    sc_aiscript_frame(m);
    CHECK(m->ai_thread[0].id == UINT32_C(0x75434d54) &&
          m->ai_thread[0].pc == 0x09d3 - 0x0534 && m->ai_thread[0].wait_frames == 4500 &&
          m->ai_fallback_count == 1 && m->ai_fallback[0] == UINT32_C(0x75434d54));
    unload();

    CHECK(load(NULL, NULL, 0));
    sc_aiscript_root(root);
    m = level.mission;
    mobj_t *foreign = spawn_at(MT_SCIENCE_FACILITY, 0, 3, 3);
    mobj_t *illusion = spawn_at(MT_SCIENCE_FACILITY, 1, 4, 3);
    CHECK(foreign && illusion);
    sc_initial_hallucination(illusion);
    sc_ai_script_start(m, 1, AIS_OWN, 0);
    sc_ai_thread_t *s = &m->ai_thread[0];
    size_t size = G_SaveExtraSize();
    void *save = malloc(size);
    CHECK(save);
    G_SaveExtra(save);
    /* Foreign and hallucinated units do not satisfy the owner's unit
     * counter. The absent case takes the branch to wait 20. */
    sc_aiscript_frame(m);
    CHECK(s->id == AIS_OWN && s->pc == 11 && s->wait_frames == 20 && !m->ai_fallback_count);
    CHECK(G_LoadExtra(save, size));
    m = level.mission;
    s = &m->ai_thread[0];
    sc_aiscript_frame(m);
    CHECK(s->id == AIS_OWN && s->pc == 11 && s->wait_frames == 20 && !m->ai_fallback_count);
    CHECK(G_LoadExtra(save, size));
    m = level.mission;
    s = &m->ai_thread[0];
    mobj_t *unfinished = spawn_at(MT_SCIENCE_FACILITY, 1, 5, 3);
    CHECK(unfinished && P_EnsureMobjProduction(unfinished));
    unfinished->production->queue_count = 1;
    unfinished->production->product_class = RTS_PRODUCT_BUILDING;
    unfinished->production->placed = true;
    /* Unit counters include an incomplete placed building and loaded units. */
    unfinished->sc.flags |= SC_LOADED;
    sc_aiscript_frame(m);
    CHECK(s->id == AIS_OWN && s->pc == 8 && s->wait_frames == 10 && !m->ai_fallback_count);
    CHECK(G_LoadExtra(save, size));
    m = level.mission;
    s = &m->ai_thread[0];
    unfinished->hp = 0;
    sc_aiscript_frame(m);
    CHECK(s->id == AIS_OWN && s->pc == 11 && s->wait_frames == 20 && !m->ai_fallback_count);

    sc_ai_script_start(m, 1, AIS_TURRET, 0);
    s = &m->ai_thread[1];
    mobj_t *turret = spawn_at(AIS_TURRET_TYPE, 1, 6, 3);
    CHECK(turret);
    sc_aiscript_frame(m);
    CHECK(s->id == AIS_TURRET && s->pc == 11 && s->wait_frames == 20 && !m->ai_fallback_count);

    sc_ai_script_start(m, 1, AIS_NOOWN_BAD, 0);
    sc_aiscript_frame(m);
    CHECK(!m->ai_thread[2].id && m->ai_fallback_count == 1 && m->ai_fallback[0] == AIS_NOOWN_BAD);
    sc_ai_script_start(m, 1, AIS_BAD_ROW, 0);
    sc_aiscript_frame(m);
    CHECK(!m->ai_thread[2].id && m->ai_fallback_count == 2 && m->ai_fallback[1] == AIS_BAD_ROW);
    sc_ai_script_start(m, 1, AIS_BAD_PC, 0);
    sc_aiscript_frame(m);
    CHECK(!m->ai_thread[2].id && m->ai_fallback_count == 3 && m->ai_fallback[2] == AIS_BAD_PC);
    free(save);
    unload();
    return 0;
}

static int ai_thread_state(void) {
    char root[] = "/private/tmp/sc-aiscript-XXXXXX";
    CHECK(mkdtemp(root));
    char native[128], dir[160], file[192];
    snprintf(native, sizeof(native), "%s/native", root);
    snprintf(dir, sizeof(dir), "%s/scripts", native);
    snprintf(file, sizeof(file), "%s/aiscript.bin", dir);
    int result = 1;
    if (mkdir(native, 0700) || mkdir(dir, 0700)) goto cleanup;
    /* Call the random branch. The branch skips a stop. The operands of
     * wait_train and set_attacks are also stops if decoded at bad widths. */
    uint8_t bytes[AIS_TABLE + 8 * 16 + 4] = {
        AIS_TABLE, 0, 0, 0, 0x40, 8, 0, 0x24, 0x30, 90, 13, 0, 0x24,
        0x4e, 0x24, 0x24, 0x24, 0x4f, 0x24, 0x02, 2, 0, 0x41,
        /* FORK at 23. Call a one-minute gate, then fork and wait.
         * The child at 39 waits independently of the caller. */
        0x40, 27, 0, 0x24, 0x31, 1, 32, 0, 0x24, 0x48, 39, 0,
        0x02, 2, 0, 0x41, 0x02, 3, 0, 0x24,
        0x48, 44, 0, 0x24, /* BAD! at 43 points into its own operand. */
        0x01, 116, 0, 55, 0, 0x02, 10, 0, 0x02, 20, 0, 0x24,
        0x01, AIS_TURRET_ROW, 0, 67, 0, 0x02, 10, 0, 0x02, 20, 0, 0x24,
        0x01, 116, 0, 0xff, 0xff, 0x24,
        0x01, SC_TYPES, 0, 82, 0, 0x24, /* Invalid unit, valid destination. */
        0x01, 0x24, 0, 84, 0, 0x24 /* Operand looks like a stop. */
    };
    put_u32(bytes + AIS_TABLE, AIS_TEST_ID);
    put_u32(bytes + AIS_TABLE + 4, 4);
    put_u32(bytes + AIS_TABLE + 16, AIS_FORK);
    put_u32(bytes + AIS_TABLE + 20, 23);
    put_u32(bytes + AIS_TABLE + 32, AIS_BAD);
    put_u32(bytes + AIS_TABLE + 36, 43);
    put_u32(bytes + AIS_TABLE + 48, AIS_OWN);
    put_u32(bytes + AIS_TABLE + 52, 47);
    put_u32(bytes + AIS_TABLE + 64, AIS_TURRET);
    put_u32(bytes + AIS_TABLE + 68, 59);
    put_u32(bytes + AIS_TABLE + 80, AIS_NOOWN_BAD);
    put_u32(bytes + AIS_TABLE + 84, 71);
    put_u32(bytes + AIS_TABLE + 96, AIS_BAD_ROW);
    put_u32(bytes + AIS_TABLE + 100, 77);
    put_u32(bytes + AIS_TABLE + 112, AIS_BAD_PC);
    put_u32(bytes + AIS_TABLE + 116, 83);
    FILE *f = fopen(file, "wb");
    if (!f) goto cleanup;
    bool ok = fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes);
    if (fclose(f) == 0 && ok) result = ai_thread_state_case(root) || shared_rng_replay(root) || ai_children(root) || ai_notowns(root);
    unload();
cleanup:
    sc_aiscript_root(NULL);
    remove(file);
    rmdir(dir);
    rmdir(native);
    CHECK(!rmdir(root));
    return result;
}

static int save_state(void) {
    uint8_t loc[20] = {0};
    put_u32(loc + 8, 1023); put_u32(loc + 12, 1023);
    uint8_t *t = trigger();
    CHECK(t);
    /* Player 1 is the Computer (OWNR 5), so the Run AI Script record passes
     * the retail owner gate and is saved. */
    memset(t + 2372, 0, 8); t[2372] = t[2373] = 1;
    action(t, 0, 18, 0, 1, 31, 0, 0, 0, MT_MARINE - 1);
    action(t, 1, 29, 0, 0, 0, 5000, 0, 0, MT_MARINE - 1);
    action(t, 2, 32, 4, 0, 0, 0, 0, 0, 0);
    action(t, 3, 16, 0, 12, 0, 0, 0, 0x41756c56, 0);
    CHECK(load(t, loc, 1));
    consoleplayer = 0;
    for (int n = 0; n < 4; n++) CHECK(spawn(MT_MARINE - 1, 0));
    tick(2);
    sc_mission_t *m = level.mission;
    CHECK(m->leaderboard.value[0] == 4 && m->portrait_ms == 5000 - RTS_TICK_MS);
    uint32_t hash = G_ConsistencyExtra(0);
    size_t size = G_SaveExtraSize();
    void *blob = malloc(size);
    CHECK(blob);
    G_SaveExtra(blob);

    sc_mission_t before = *m;
    m->leaderboard = (sc_leaderboard_t){0};
    m->leaderboard_computers = false;
    m->portrait_unit = 0; m->portrait_ms = 0;
    memset(m->ai_script, 0, sizeof(m->ai_script));
    CHECK(G_ConsistencyExtra(0) != hash);
    CHECK(G_LoadExtra(blob, size));
    m = level.mission;
    CHECK(G_ConsistencyExtra(0) == hash);
    CHECK(!memcmp(&m->leaderboard, &before.leaderboard, sizeof(before.leaderboard)));
    CHECK(m->leaderboard.kind == SC_LB_CONTROL_AT && m->leaderboard.title == 31 &&
          m->leaderboard.location == 1 && m->leaderboard.value[0] == 4);
    CHECK(m->leaderboard_computers && m->portrait_unit == MT_MARINE - 1 && m->portrait_ms == before.portrait_ms);
    CHECK(m->ai_script[1].id == 0x41756c56 && m->ai_script[1].location == 12 && m->ai_script[1].runs == 1);
    CHECK(m->ai_fallback_count == 1 && sc_trigger_reported(m, true, 5) == false);
    /* Shared state changes the consistency hash. */
    m->leaderboard.value[3]++; CHECK(G_ConsistencyExtra(0) != hash); m->leaderboard.value[3]--;
    m->leaderboard_computers = false; CHECK(G_ConsistencyExtra(0) != hash); m->leaderboard_computers = true;
    m->ai_script[2].location = 3; CHECK(G_ConsistencyExtra(0) != hash); m->ai_script[2].location = 0;
    /* Two clients may see different local portraits at the same simulation tic. */
    m->portrait_unit = MT_SCV - 1;
    m->portrait_ms = 250;
    CHECK(G_ConsistencyExtra(0) == hash);
    m->portrait_unit = before.portrait_unit;
    m->portrait_ms = before.portrait_ms;
    /* Rscu rewrites an owner type, so the types are hashed too. */
    m->owners[3] = 3; CHECK(G_ConsistencyExtra(0) != hash); m->owners[3] = 0;
    CHECK(G_ConsistencyExtra(0) == hash);

    /* Malformed records are rejected without changing the mission. */
    sc_mission_t *saved = (sc_mission_t *)blob;
    CHECK(G_SaveExtraSize() == size);
    sc_leaderboard_t good = saved->leaderboard;
    saved->leaderboard.kind = 99;
    CHECK(!G_LoadExtra(blob, size));
    saved->leaderboard = good;
    saved->portrait_ms = -1;
    CHECK(!G_LoadExtra(blob, size));
    saved->portrait_ms = 0; saved->portrait_unit = 4;
    CHECK(!G_LoadExtra(blob, size));
    saved->portrait_unit = 0;
    saved->ai_fallback_count = SC_AI_FALLBACK_LOG + 1;
    CHECK(!G_LoadExtra(blob, size));
    saved->ai_fallback_count = 1;
    CHECK(G_LoadExtra(blob, size) && !sc_talking_portrait(NULL, NULL));
    CHECK(G_ConsistencyExtra(0) == hash);
    saved->owners[1] = 9; /* CHK OWNR stops at Closed (8). */
    CHECK(!G_LoadExtra(blob, size));
    free(blob);
    unload();
    return 0;
}

static mobj_t *spawn_at(int type_id, int owner, int cx, int cy) {
    mobj_t *u = P_SpawnMobj((fixed3_t){cx * FIXED_ONE, cy * FIXED_ONE, 0}, (uint16_t)type_id);
    if (u) {
        u->owner = u->team = (uint8_t)owner;
        u->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    }
    return u;
}

/* One map with a Set Doodad State action over location 1 (the whole map) for
 * unit `unit`, All Players, with the given state. */
static bool doodad_map(unsigned loc, unsigned state, unsigned unit) {
    uint8_t whole[20] = {0};
    put_u32(whole + 8, 1023); put_u32(whole + 12, 1023);
    uint8_t *t = trigger();
    if (!t) return false;
    action(t, 0, 42, state, loc, 0, 0, 17, 0, unit);
    return load(t, whole, 1);
}

enum { TRAP_FLOOR_MISSILE = 204, TRAP_FLOOR_GUN = 210 };

/* Replay an installed door animation across a checkpoint. Only the signal
 * consumed on the following order frame changes collision. */
static int door_transition(unsigned row, int action_id, bool starts_open, int signal) {
    CHECK(doodad_map(1, action_id, row));
    CHECK(G_LoadLevelData("data/STARCRAFT", &level) && P_InitSight());
    memset(level.blocked, 0, (size_t)level.width * level.height);
    mobj_t *door = sc_spawn_actor(row, (ivec2_t){336, 336}, 11);
    mobj_t *other = sc_spawn_actor(row, (ivec2_t){656, 336}, 11);
    mobj_t *marine = spawn_at(MT_MARINE, 0, 7, 10);
    CHECK(door && other && marine);
    if (starts_open) sc_door_init(door, true);
    P_SyncBuildingBlocking();
    CHECK(sc_doodad_disabled(door) == starts_open && L_IsWalkable(&level, 10, 10) == starts_open);
    CHECK(L_IsWalkable(&level, 8, 8)); /* Outside the collision box, inside the placement box. */
    fixed2_t center = fixed3_xy(door->core.position), edge = center;
    edge.x += SC_PIXELS(sc_unit(door)->bounds.x - 9); /* Marine extends eight pixels right. */
    CHECK(P_CheckPosition(&level, marine, edge));
    edge.x += SC_PIXELS(1);
    CHECK(P_CheckPosition(&level, marine, edge) == starts_open);
    if (starts_open) CHECK(P_TryMove(marine, fixed3_from_fixed2(center, 0)));
    tick(1);
    CHECK(!sc_trigger_reported(level.mission, true, 42));
    CHECK(door->sc.order.kind == (starts_open ? SC_ORDER_CLOSE_DOOR : SC_ORDER_OPEN_DOOR));
    CHECK(!other->sc.order.kind && !sc_doodad_disabled(door) && door->sc.script.active);
    sc_door_tick(door, 7);
    CHECK(G_SavedObjectValid(door));
    /* Repeating the same action before sigorder must not rewind the script. */
    if (action_id == 4 || action_id == 5) {
        sc_script_t cursor = door->sc.script;
        ((sc_mission_t *)level.mission)->rt[0] = (sc_trig_t){0};
        tick(1);
        CHECK(door->sc.script.pc == cursor.pc && door->sc.script.wait == cursor.wait);
    }
    uint32_t hash = G_Consistency(), door_id = door->id, marine_id = marine->id;
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *blob = NULL; size_t size = 0;
    CHECK(G_SaveGameBlob(&blob, &size, "Door", &app, &ai, &hud));
    void *extra = malloc(G_SaveExtraSize());
    CHECK(extra);
    G_SaveExtra(extra);
    CHECK(!((sc_mission_t *)extra)->has_doors);
    CHECK(G_LoadExtra(extra, G_SaveExtraSize()) && ((sc_mission_t *)level.mission)->has_doors);
    free(extra);
    door->sc.order.time = 1;
    CHECK(!G_SavedObjectValid(door) && G_Consistency() != hash);
    door->sc.order.time = 0;
    uint32_t finished = 0;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            ((sc_mission_t *)level.mission)->has_doors = false;
            CHECK(G_LoadGameBlob(blob, size, &app, &ai, &hud));
            CHECK(((sc_mission_t *)level.mission)->has_doors);
            door = P_MobjById(door_id);
            marine = P_MobjById(marine_id);
            CHECK(door && marine && G_Consistency() == hash);
            CHECK(L_IsWalkable(&level, 10, 10) == starts_open);
            CHECK(P_CheckPosition(&level, marine, center) == starts_open);
        }
        sc_door_tick(door, signal - 8);
        CHECK(!door->sc.order.time && door->sc.script.active);
        sc_door_tick(door, 1);
        CHECK(door->sc.order.time == 1 && !door->sc.script.active && G_SavedObjectValid(door));
        CHECK(door->core.frame == (starts_open ? 0 : 9));
        CHECK(P_CheckPosition(&level, marine, center) == starts_open);
        sc_door_tick(door, 0);
        CHECK(!sc_doodad_disabled(door) && door->sc.order.kind);
        sc_door_tick(door, 1);
        CHECK(!door->sc.order.kind && sc_disabled(door) == !starts_open && G_SavedObjectValid(door));
        CHECK(P_CheckPosition(&level, marine, center) == !starts_open);
        CHECK(L_IsWalkable(&level, 10, 10) == !starts_open);
        if (!pass) finished = G_Consistency();
        else CHECK(G_Consistency() == finished);
    }
    free(blob);
    if (starts_open) {
        CHECK(marine->hp == marine->max_hp && fixed2_equal(fixed3_xy(marine->core.position), center));
        CHECK(P_TryMove(marine, fixed3_from_fixed2(fixed2_from_cell((ivec2_t){7, 10}), 0)));
        CHECK(!P_TryMove(marine, fixed3_from_fixed2(edge, 0)));
    } else CHECK(P_TryMove(marine, fixed3_from_fixed2(center, 0)));
    unload();
    return 0;
}

/* Set Doodad State (action 42, 0x4ae7b0): decoding, selection and the
 * disabled trap. Raw state 0, which the campaigns use 62 times, toggles like
 * 6; 4 enables and 5 disables; 1-3 and values above 6 do nothing; no
 * location does nothing; only the first matching unit is affected. */
static int doodads(void) {
    /* Disable (5): the trap stops shooting. A marine next to an enabled trap
     * is hurt; next to a disabled one it is not. */
    for (int pass = 0; pass < 2; pass++) {
        CHECK(pass ? doodad_map(1, 5, TRAP_FLOOR_GUN - 1) : doodad_map(1, 2, TRAP_FLOOR_GUN - 1));
        mobj_t *trap = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5), *marine = spawn_at(MT_MARINE, 0, 7, 5);
        CHECK(trap && marine);
        int full = marine->hp;
        tick(1);
        CHECK(sc_doodad_disabled(trap) == (pass == 1) && sc_disabled(trap) == (pass == 1));
        for (int n = 0; n < 300; n++) P_Ticker();
        if (pass) CHECK(marine->hp == full);
        else CHECK(marine->hp < full);
        unload();
    }

    /* Raw 0 and 6 toggle, 4 enables, 5 disables; the rest do nothing. */
    static const struct { unsigned state; bool before, after; } cases[] = {
        {0, false, true}, {0, true, false}, {6, false, true}, {6, true, false},
        {4, true, false}, {4, false, false}, {5, false, true}, {5, true, true},
        {1, false, false}, {2, true, true}, {3, false, false}, {7, true, true}, {255, false, false},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CHECK(doodad_map(1, cases[i].state, TRAP_FLOOR_GUN - 1));
        mobj_t *trap = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5);
        CHECK(trap);
        trap->sc.doodad_disabled = cases[i].before;
        tick(1);
        CHECK(sc_doodad_disabled(trap) == cases[i].after && sc_disabled(trap) == cases[i].after);
        unload();
    }

    /* No location, a different unit type and a unit outside the location do
     * nothing. Door orders obey the same target selection. */
    CHECK(doodad_map(0, 5, TRAP_FLOOR_GUN - 1));
    mobj_t *trap = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5);
    tick(1);
    CHECK(trap && !sc_doodad_disabled(trap));
    unload();
    CHECK(doodad_map(1, 5, TRAP_FLOOR_GUN));
    trap = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5);
    tick(1);
    CHECK(trap && !sc_doodad_disabled(trap));
    unload();
    CHECK(!door_transition(205, 0, false, 18));
    CHECK(!door_transition(208, 5, false, 16));
    CHECK(!door_transition(207, 4, true, 18));
    CHECK(!door_transition(206, 6, true, 18));
    CHECK(doodad_map(1, 5, TRAP_FLOOR_GUN - 1));
    trap = spawn_at(TRAP_FLOOR_GUN, 1, 100, 100);
    tick(1);
    CHECK(trap && !sc_doodad_disabled(trap));
    unload();

    /* Only the first matching unit; an already disabled unit (lockdown) is
     * not flagged by Disable; Enable on a locked down unit clears only the
     * flag. */
    CHECK(doodad_map(1, 5, TRAP_FLOOR_GUN - 1));
    mobj_t *first = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5), *second = spawn_at(TRAP_FLOOR_GUN, 1, 8, 5);
    CHECK(first && second);
    tick(1);
    CHECK(sc_doodad_disabled(first) + sc_doodad_disabled(second) == 1);
    unload();
    CHECK(doodad_map(1, 5, TRAP_FLOOR_GUN - 1));
    trap = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5);
    CHECK(trap);
    trap->sc.timers[SC_TIMER_LOCKDOWN] = 1000;
    tick(1);
    CHECK(!sc_doodad_disabled(trap));
    unload();

    /* The per-object state is saved, hashed and validated. */
    CHECK(doodad_map(1, 5, TRAP_FLOOR_GUN - 1));
    CHECK(G_LoadLevelData("data/STARCRAFT", &level) && P_InitSight());
    trap = spawn_at(TRAP_FLOOR_GUN, 1, 5, 5);
    CHECK(trap);
    tick(1);
    CHECK(sc_doodad_disabled(trap) && sc_disabled(trap));
    uint32_t hash = G_Consistency(), trap_id = trap->id;
    CHECK(G_SavedObjectValid(trap));
    trap->sc.doodad_disabled = 2;
    CHECK(!G_SavedObjectValid(trap));
    trap->sc.doodad_disabled = 1;
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *blob = NULL; size_t size = 0;
    CHECK(G_SaveGameBlob(&blob, &size, "doodad", &app, &ai, &hud));
    trap->sc.doodad_disabled = 0;
    CHECK(!sc_doodad_disabled(trap) && !sc_disabled(trap) && G_Consistency() != hash);
    CHECK(G_LoadGameBlob(blob, size, &app, &ai, &hud));
    free(blob);
    trap = P_MobjById(trap_id);
    CHECK(trap && sc_doodad_disabled(trap) && sc_disabled(trap) && G_Consistency() == hash);
    unload();
    return 0;
}

/* A real mission segment: the first Set Doodad State record of the installed
 * Terran04 that names a trap, run against the mission's own locations and
 * placed units. */
static int doodads_terran04(void) {
    const char *file = "data/STARCRAFT/install/campaign/terran/terran04/staredit/scenario.chk";
    CHECK(G_DoLoadLevel(file, &level) && level.mission);
    sc_mission_t *m = level.mission;
    CHECK(sc_spawn_things() > 0);
    const uint8_t *record = NULL;
    for (int i = 0; i < m->trig_count && !record; i++) for (int a = 0; a < 64; a++) {
        const uint8_t *r = m->trig + (size_t)i * 2400 + 320 + a * 32;
        if (r[26] == 42 && (read_u16_le(r + 24) == 203 || read_u16_le(r + 24) == 209)) { record = r; break; }
    }
    CHECK(record && record[27] == 0);
    /* Terran04 places two missile and eight gun traps. Record every
     * actor rather than assuming a toggle targets the last of its type. */
    uint32_t ids[10];
    bool initial[10];
    int count = 0, missiles_off = 0, guns_off = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *trap = (mobj_t *)th;
        if (trap->type_id != TRAP_FLOOR_MISSILE && trap->type_id != TRAP_FLOOR_GUN) continue;
        CHECK(count < 10 && sc_doodad_disabled(trap) == sc_disabled(trap));
        ids[count] = trap->id;
        initial[count++] = sc_disabled(trap);
        if (!sc_disabled(trap)) continue;
        if (trap->type_id == TRAP_FLOOR_MISSILE) ++missiles_off;
        else ++guns_off;
    }
    CHECK(count == 10 && missiles_off == 1 && guns_off == 1);
    uint8_t *t = trigger();
    CHECK(t);
    memcpy(t + 320, record, 32);
    int human = 0;
    while (human < 8 && m->owners[human] != 6) human++;
    CHECK(human < 8);
    memset(t + 2372, 0, 8); t[2372 + human] = 1;
    /* Swap in one synthetic trigger; the map, locations and units stay real. */
    free(m->rt);
    m->trig = t; m->trig_size = 2400; m->trig_count = 1;
    m->rt = calloc(8, sizeof(*m->rt));
    CHECK(m->rt);
    for (int pass = 0; pass < 2; ++pass) {
        m->rt[human] = (sc_trig_t){0};
        tick(1);
        int changed = 0;
        for (int i = 0; i < count; ++i) {
            mobj_t *trap = P_MobjById(ids[i]);
            CHECK(trap && sc_doodad_disabled(trap) == sc_disabled(trap));
            if (sc_disabled(trap) == initial[i]) continue;
            CHECK(trap->type_id == read_u16_le(record + 24) + 1);
            ++changed;
        }
        CHECK(changed == (pass == 0 ? 1 : 0));
    }
    m->trig = NULL; m->trig_size = 0;
    free(t);
    P_FreeLevel(&level);
    menuleave = false; menuactive = false; netgame = false;
    return 0;
}

/* Replay the first authored door action in isolation. Keep the original
 * map, owner selector, location flags, neutral actors and animation data. */
static int campaign_door(const char *scenario, unsigned location, unsigned row, int x, int y) {
    char file[256];
    snprintf(file, sizeof(file), "data/STARCRAFT/install/campaign/%s/staredit/scenario.chk", scenario);
    CHECK(G_DoLoadLevel(file, &level) && level.mission);
    CHECK(G_LoadLevelData("data/STARCRAFT", &level) && sc_spawn_things() > 0);
    sc_mission_t *m = level.mission;
    const uint8_t *record = NULL;
    for (int i = 0; i < m->trig_count && !record; ++i) for (int a = 0; a < 64; ++a) {
        const uint8_t *r = m->trig + (size_t)i * 2400 + 320 + a * 32;
        if (r[26] == 42 && sc_door_type(read_u16_le(r + 24))) { record = r; break; }
    }
    CHECK(record && read_u32_le(record + 16) == 17 && record[27] == 0);
    CHECK(read_u32_le(record) == location && read_u16_le(record + 24) == row);
    int human = 0;
    while (human < 8 && m->owners[human] != 6) ++human;
    CHECK(human < 8);
    uint8_t *t = trigger();
    CHECK(t);
    memcpy(t + 320, record, 32);
    t[2372] = 0;
    t[2372 + human] = 1;
    free(m->rt);
    m->trig = t; m->trig_size = 2400; m->trig_count = 1;
    m->rt = calloc(8, sizeof(*m->rt));
    CHECK(m->rt);
    P_SyncBuildingBlocking();
    tick(1);
    mobj_t *door = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || !sc_door_type(mo->type_id - 1) || !mo->sc.order.kind) continue;
        CHECK(!door && mo->owner == 11 && mo->type_id == read_u16_le(record + 24) + 1);
        door = mo;
    }
    CHECK(door && door->sc.script.active && !sc_trigger_reported(m, true, 42));
    CHECK(door->core.position.x == SC_PIXELS(x) && door->core.position.y == SC_PIXELS(y));
    CHECK(door->sc.order.kind == SC_ORDER_OPEN_DOOR && !(door->traits & MF_NOBLOCKMAP));
    for (int i = 0; i < RTS_TICRATE && door->sc.order.kind; ++i) P_Ticker();
    CHECK(!door->sc.order.kind && sc_disabled(door));
    CHECK(door->core.frame == 9 && (door->traits & MF_NOBLOCKMAP));
    m->trig = NULL; m->trig_size = 0;
    free(t);
    unload();
    return 0;
}

/* Several triggers in one map. */
static bool load_many(uint8_t *t, size_t count) {
    bool ok = !write_map(t, count, NULL, 0) && G_DoLoadLevel(path, &level) && level.mission;
    free(t);
    return ok;
}

static uint8_t *triggers(size_t count) {
    uint8_t *t = calloc(count, 2400);
    for (size_t i = 0; t && i < count; i++) { t[i * 2400 + 2372] = 1; t[i * 2400 + 15] = 22; }
    return t;
}

/* Pause Game and Unpause Game (actions 5 and 6, 0x4ac330 and 0x4ac3a0): one
 * boolean, human-owned triggers only, never in a network game; triggers and
 * Wait timers keep running while elapsed time and the countdown stop; a
 * trigger that holds the pause releases it when its list ends. */
static int pausing(void) {
    /* Pause freezes the world, and elapsed time and the countdown with it. */
    uint8_t *t = trigger();
    CHECK(t);
    action(t, 0, 14, 7, 0, 0, 10, 0, 0, 0);
    action(t, 1, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 2, 4, 0, 0, 0, 10 * RTS_TICK_MS, 0, 0, 0);
    action(t, 3, 13, 4, 0, 0, 0, 0, 0, 0);
    action(t, 4, 6, 0, 0, 0, 0, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    sc_mission_t *m = level.mission;
    CHECK(!sc_world_frozen() && !G_WorldFrozen());
    tick(1);
    CHECK(sc_world_frozen() && G_WorldFrozen() && m->rt[0].pauser);
    CHECK(m->elapsed_ms == RTS_TICK_MS && m->countdown_ms == 10000);
    int ticks = 0;
    while (!m->switches[0] && ticks < 40) {
        tick(1);
        ticks++;
        if (!m->switches[0]) CHECK(sc_world_frozen() && m->elapsed_ms == RTS_TICK_MS && m->countdown_ms == 10000);
    }
    /* The Wait kept counting while paused; Unpause then ran. */
    CHECK(m->switches[0] == 1 && ticks >= 9 && ticks <= 11);
    CHECK(!sc_world_frozen() && !m->rt[0].pauser);
    int elapsed = m->elapsed_ms;
    tick(2);
    CHECK(m->elapsed_ms == elapsed + 2 * RTS_TICK_MS && m->countdown_ms == 10000 - 2 * RTS_TICK_MS);
    unload();

    /* Pausing twice and unpausing once is not paused: no count. */
    t = trigger();
    CHECK(t);
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 2, 6, 0, 0, 0, 0, 0, 0, 0);
    action(t, 3, 4, 0, 0, 0, 100000, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    tick(1);
    CHECK(!sc_world_frozen());
    unload();

    /* A computer-owned trigger cannot pause. */
    t = trigger();
    CHECK(t);
    memset(t + 2372, 0, 8); t[2373] = 1;
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 4, 0, 0, 0, 100000, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    m = level.mission;
    tick(2);
    CHECK(!sc_world_frozen() && !m->rt[1].pauser);
    unload();

    /* ... and cannot end a human's pause, or unpause when none is held. */
    t = triggers(2);
    CHECK(t);
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 4, 0, 0, 0, 100000, 0, 0, 0);
    memset(t + 2400 + 2372, 0, 8); t[2400 + 2373] = 1;
    action(t + 2400, 0, 6, 0, 0, 0, 0, 0, 0, 0);
    CHECK(load_many(t, 2));
    m = level.mission;
    tick(3);
    CHECK(sc_world_frozen() && m->rt[0].pauser);
    unload();

    /* A network game ignores both actions. */
    t = trigger();
    CHECK(t);
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 4, 0, 0, 0, 100000, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    netgame = true;
    tick(1);
    CHECK(!sc_world_frozen());
    unload();

    /* Another trigger can unpause, but only the pausing trigger's mark is
     * cleared; the mark stays until that trigger's own list ends. */
    t = triggers(2);
    CHECK(t);
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 4, 0, 0, 0, 5 * RTS_TICK_MS, 0, 0, 0);
    action(t + 2400, 0, 6, 0, 0, 0, 0, 0, 0, 0);
    CHECK(load_many(t, 2));
    m = level.mission;
    tick(1);
    CHECK(!sc_world_frozen() && m->rt[0].pauser && !m->rt[8].pauser);
    for (int n = 0; n < 12; n++) tick(1);
    CHECK(!sc_world_frozen() && m->rt[0].disabled);
    unload();

    /* A trigger that holds the pause releases it when its list ends. */
    t = trigger();
    CHECK(t);
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 4, 0, 0, 0, 5 * RTS_TICK_MS, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    m = level.mission;
    tick(1);
    CHECK(sc_world_frozen());
    tick(3);
    CHECK(sc_world_frozen() && !m->rt[0].disabled);
    for (int n = 0; n < 6 && !m->rt[0].disabled; n++) tick(1);
    CHECK(m->rt[0].disabled && !sc_world_frozen() && !m->rt[0].pauser);
    unload();

    /* Save and load while paused, with malformed records rejected. */
    t = trigger();
    CHECK(t);
    action(t, 0, 5, 0, 0, 0, 0, 0, 0, 0);
    action(t, 1, 4, 0, 0, 0, 100000, 0, 0, 0);
    CHECK(load(t, NULL, 0));
    m = level.mission;
    tick(2);
    CHECK(sc_world_frozen());
    uint32_t hash = G_ConsistencyExtra(0);
    size_t size = G_SaveExtraSize();
    uint8_t *blob = malloc(size);
    CHECK(blob);
    G_SaveExtra(blob);
    m->trigger_paused = false;
    m->rt[0].pauser = false;
    CHECK(G_ConsistencyExtra(0) != hash);
    CHECK(G_LoadExtra(blob, size));
    m = level.mission;
    CHECK(sc_world_frozen() && m->rt[0].pauser && G_ConsistencyExtra(0) == hash);
    m->trigger_paused = false;
    CHECK(G_ConsistencyExtra(0) != hash);
    m->trigger_paused = true;
    m->rt[0].pauser = false;
    CHECK(G_ConsistencyExtra(0) != hash);
    m->rt[0].pauser = true;
    CHECK(G_ConsistencyExtra(0) == hash);
    sc_mission_t *saved = (sc_mission_t *)blob;
    unsigned char good = *(unsigned char *)&saved->trigger_paused;
    *(unsigned char *)&saved->trigger_paused = 2;
    CHECK(!G_LoadExtra(blob, size));
    *(unsigned char *)&saved->trigger_paused = good;
    CHECK(G_LoadExtra(blob, size));
    sc_trig_t *runtime = (sc_trig_t *)(blob + size - 8 * sizeof(sc_trig_t));
    unsigned char *mark = (unsigned char *)&runtime[0].pauser, mark_good = *mark;
    *mark = 2;
    CHECK(!G_LoadExtra(blob, size));
    *mark = mark_good;
    CHECK(G_LoadExtra(blob, size));
    free(blob);
    CHECK(G_SaveLayout() == 39);
    unload();
    return 0;
}

/* Action 15 has no location. Action 16 selects a nonzero MRGN. */
static bool script_map(uint32_t id, unsigned loc) {
    uint8_t whole[20] = {0};
    put_u32(whole + 8, 1023); put_u32(whole + 12, 1023);
    uint8_t *t = trigger();
    if (!t) return false;
    memset(t + 2372, 0, 8); t[2373] = 1;
    action(t, 0, loc ? 16 : 15, 0, loc, 0, 0, 0, id, 0);
    return load_owned(t, loc ? whole : NULL, loc ? 1 : 0, (const uint8_t[12]){6, 5});
}

/* Position a unit at an exact collision-box gap from a fixed Marine. */
static bool set_gap(mobj_t *a, mobj_t *b, int pixels) {
    int dx = sc_unit(a)->bounds.x + sc_unit(a)->bounds.w - sc_unit(b)->bounds.x + pixels;
    b->core.position = a->core.position;
    b->core.position.x += SC_PIXELS(dx);
    return sc_unit_distance(a, b) == pixels;
}

static int suir_range_case(int target_type, int gap, int upgrade, int owner, bool expect_skip) {
    CHECK(script_map(0x52697553u, 0) && P_InitSight());
    sc_mission_t *m = level.mission;
    m->allies[0] = m->allies[1] = 0;
    m->neutral_relations[0] = m->neutral_relations[1] = 0;
    m->rng = 0;
    mobj_t *rusher = spawn_at(MT_MARINE, 1, 8, 8);
    mobj_t *target = spawn_at(target_type, 0, 9, 8);
    mobj_t *closer = spawn_at(MT_MARINE, 0, 10, 8);
    CHECK(rusher && target && closer && set_gap(rusher, target, gap) && set_gap(rusher, closer, 32));
    if (owner >= 0) level.upgrades[upgrade][owner].weapon = 1;
    rusher->attack.target = target;
    P_UpdateSight();
    CHECK(P_CanTarget(target, rusher) && P_VisibleTo(target, rusher));
    sc_ai_suicide_rush(m, 1);
    CHECK(m->rng == (expect_skip ? 0u : 1u));
    CHECK(rusher->attack.target == (expect_skip ? target : closer));
    unload();
    return 0;
}

static int suir_illusion(void) {
    CHECK(script_map(0x52697553u, 0) && P_InitSight());
    sc_mission_t *m = level.mission;
    m->allies[0] = m->allies[1] = 0;
    m->neutral_relations[0] = m->neutral_relations[1] = 0;
    mobj_t *rusher = spawn_at(MT_MARINE, 1, 8, 8);
    mobj_t *illusion = spawn_at(MT_MARINE, 0, 11, 8);
    mobj_t *closer = spawn_at(MT_MARINE, 0, 10, 8);
    CHECK(rusher && illusion && closer);
    sc_initial_hallucination(illusion);
    P_UpdateSight();
    rusher->attack.target = illusion;
    m->rng = 0;
    sc_ai_suicide_rush(m, 1);
    CHECK(m->rng == 0 && rusher->attack.target == illusion);
    --illusion->hp;
    sc_ai_suicide_rush(m, 1);
    CHECK(m->rng == 1 && rusher->attack.target == closer);
    unload();
    return 0;
}

/* Two utility scripts share one owner with a long-running campaign
 * script. The newest relation change runs first, the earlier one wins. */
/* Installed melee scripts use these operations even though the campaign
 * CHKs do not explicitly request the three custom-game AI entries. */
static int native_ai_branches(void) {
    const uint32_t zerg = 0x75434d5a, terran = 0x75434d54;
    CHECK(load(NULL, NULL, 0));
    sc_mission_t *m = level.mission;
    sc_ai_script_start(m, 1, zerg, 0);
    CHECK(m->ai_thread_count == 1);
    sc_ai_thread_t *s = m->ai_thread;
    s->pc = 0x3460 - 0x2b14;
    CHECK(sc_aiscript_valid(m));
    m->elapsed_ms = 1199999;
    sc_aiscript_frame(m);
    CHECK(s->pc == 0x3467 - 0x2b14 && s->wait_frames == 1500 && !m->ai_fallback_count);
    /* The goto after the first wait loops back to the same clock check. */
    s->wait_frames = 0;
    m->elapsed_ms++;
    sc_aiscript_frame(m);
    CHECK(s->pc == 0x347f - 0x2b14 && s->wait_frames == 1500 && sc_aiscript_valid(m));
    sc_ai_script_start(m, 1, terran, 0);
    CHECK(m->ai_thread_count == 2);
    s[1].pc = 0x079e - 0x0534;
    CHECK(sc_aiscript_valid(m));
    sc_aiscript_frame(m);
    CHECK(m->ai_thread_count >= 3 && s[2].id == terran && s[2].pc == 0x09b8 - 0x0534);
    CHECK(!s[2].depth && !s[2].wait_frames && sc_aiscript_valid(m));
    unload();
    return 0;
}

static int concurrent_scripts(void) {
    const uint32_t ally = 0x796c6c41, enemy = 0x796d6e45, terran = 0x33726554;
    uint8_t loc[20] = {0};
    put_u32(loc + 8, 320); put_u32(loc + 12, 320);
    uint8_t *t = trigger();
    CHECK(t);
    t[2372] = 0; t[2373] = 1;
    action(t, 0, 16, 0, 0x100, 0, 0, 0, ally, 0); /* Low byte zero, ignored. */
    action(t, 1, 16, 0, 1, 0, 0, 0, terran, 0);
    action(t, 2, 16, 0, 0x101, 0, 0, 0, ally, 0);
    action(t, 3, 16, 0, 1, 0, 0, 0, enemy, 0);
    CHECK(load(t, loc, 1));
    sc_mission_t *m = level.mission;
    CHECK(spawn_at(MT_MARINE, 0, 5, 5));
    const uint32_t bit = UINT32_C(0x40000000);
    m->allies[1] &= ~bit;
    tick(1);
    CHECK(m->ai_thread_count == 3 && m->ai_script[1].runs == 3);
    CHECK(m->ai_thread[1].location == 1 && m->ai_thread[1].right == 320);
    CHECK(!(m->allies[1] & bit));
    m->loc_right[0] = 32; /* The queued actions retain their original bounds. */
    size_t size = G_SaveExtraSize();
    void *blob = malloc(size);
    CHECK(blob);
    G_SaveExtra(blob);
    uint32_t before = G_ConsistencyExtra(0), after = 0;
    m->ai_thread[1].right--;
    CHECK(G_ConsistencyExtra(0) != before);
    for (int pass = 0; pass < 2; ++pass) {
        CHECK(G_LoadExtra(blob, size) && G_ConsistencyExtra(0) == before);
        tick(1);
        CHECK(m->allies[1] & bit);
        CHECK(m->ai_thread_count == 1 && m->ai_thread[0].id == terran);
        CHECK(m->ai_thread[0].pc == 4 && m->ai_thread[0].wait_frames == 1);
        if (!pass) after = G_ConsistencyExtra(0);
        else CHECK(G_ConsistencyExtra(0) == after);
    }
    free(blob);
    /* 0x4418aa skips simulation during a trigger pause. The trigger
     * executor still runs, but the AI pass and its clock stay frozen. */
    m->trigger_paused = true;
    unsigned phase = m->ai_phase;
    tick(3);
    CHECK(m->ai_phase == phase && m->ai_thread[0].wait_frames == 1);
    m->trigger_paused = false;
    /* Fill the remaining slots. A rejected request must leave both the
     * running town script and the last accepted request untouched. */
    for (int i = 1; i < SC_AI_THREADS; ++i) sc_ai_script_start(m, 1, ally, 1);
    CHECK(m->ai_thread_count == SC_AI_THREADS);
    uint32_t full = G_ConsistencyExtra(0);
    sc_ai_script_start(m, 1, enemy, 1);
    CHECK(G_ConsistencyExtra(0) == full && m->ai_script[1].id == ally);
    sc_aiscript_frame(m);
    CHECK(m->ai_thread_count == 1 && m->ai_thread[0].id == terran && !m->ai_thread[0].wait_frames);
    sc_ai_script_start(m, 1, enemy, 1);
    CHECK(m->ai_thread_count == 2 && m->ai_thread[1].id == enemy);
    /* The middle utility stops. Both towns must keep their relative
     * order and captured rectangles when another utility is appended. */
    sc_ai_script_start(m, 1, terran, 1);
    sc_aiscript_frame(m);
    CHECK(m->ai_thread_count == 2 && m->ai_thread[0].id == terran && m->ai_thread[1].id == terran);
    CHECK(m->ai_thread[0].right == 320 && m->ai_thread[1].right == 32);
    sc_ai_script_start(m, 1, ally, 1);
    CHECK(m->ai_thread_count == 3 && m->ai_thread[2].id == ally);
    sc_aiscript_frame(m);
    CHECK(m->ai_thread_count == 2 && m->ai_thread[0].right == 320 && m->ai_thread[1].right == 32);
    unload();
    return 0;
}

/* Ter3 starts with native start_campaign (0x38), then wait 1. The first
 * command sets only that owner's native AI flag byte's 0x20 bit. */
static int campaign_start_flag(void) {
    const uint32_t ter3 = UINT32_C(0x33726554);
    CHECK(load(NULL, NULL, 0));
    sc_aiscript_root(g_game_default_root);
    sc_mission_t *m = level.mission;
    m->owners[1] = m->owners[2] = 5;
    m->native_ai_flags[2] = 0x20;
    CHECK(!m->native_ai_flags[1]);
    sc_ai_script_start(m, 1, ter3, 0);
    bool planner_after_start = m->ai_on[1];
    CHECK(!m->native_ai_flags[1] && m->native_ai_flags[2] == 0x20);
    sc_aiscript_frame(m);
    CHECK(m->native_ai_flags[1] == 0x20 && m->native_ai_flags[2] == 0x20 &&
          m->ai_on[1] == planner_after_start && m->ai_thread[0].pc == 4 &&
          m->ai_thread[0].wait_frames == 1 && !m->ai_fallback_count);
    uint32_t hash = G_ConsistencyExtra(0);
    size_t size = G_SaveExtraSize();
    void *saved = malloc(size);
    CHECK(saved);
    G_SaveExtra(saved);
    m->native_ai_flags[1] = 0;
    CHECK(G_ConsistencyExtra(0) != hash);
    CHECK(G_LoadExtra(saved, size) && G_ConsistencyExtra(0) == hash && m->native_ai_flags[1] == 0x20);
    ((sc_mission_t *)saved)->native_ai_flags[1] = 0x40;
    CHECK(!G_LoadExtra(saved, size) && m->native_ai_flags[1] == 0x20);
    free(saved);
    m->native_ai_flags[1] = 0;
    sc_ai_script_start(m, 1, ter3, 0);
    CHECK(m->ai_thread_count == 2 && m->ai_thread[1].id == ter3);
    sc_aiscript_frame(m);
    CHECK(m->native_ai_flags[1] == 0x20 && m->native_ai_flags[2] == 0x20 && m->ai_thread_count == 2);
    unload();
    CHECK(load(NULL, NULL, 0));
    sc_aiscript_root(g_game_default_root);
    m = level.mission;
    CHECK(!m->native_ai_flags[1] && !m->native_ai_flags[2]);
    unload();
    return 0;
}

/* The single-command utility scripts the retail gate lets a Computer run:
 * Rscu 0x483e30, Ally 0x483170, Enmy 0x483100 and EnBk 0x4a4140. */
static int ai_effects(void) {
    const uint32_t bit1 = 0x40000000u >> 1, bit0 = 0x40000000u >> 0;
    sc_mission_t *m;

    /* Rscu: the owner becomes Rescue Passive, is neutral to every player in
     * both directions of the relation table, and its units take order 161
     * until a human unit within 64 pixels takes them over. */
    CHECK(script_map(0x75637352u, 0)); /* Rscu. */
    m = level.mission;
    m->allies[0] |= bit1; m->allies[1] |= bit0;
    m->neutral_relations[0] &= ~bit1; m->neutral_relations[1] = 0;
    mobj_t *rescued = spawn_at(MT_MARINE, 1, 10, 10);
    CHECK(rescued);
    tick(2);
    CHECK(m->owners[1] == 3);
    CHECK(!(m->allies[0] & bit1) && !(m->allies[1] & bit0));
    CHECK((m->neutral_relations[0] & bit1) && (m->neutral_relations[1] & bit0));
    CHECK(rescued->sc.order.kind == SC_ORDER_RESCUE);
    CHECK(spawn_at(MT_MARINE, 0, 11, 10));
    for (int n = 0; n < 4; n++) P_Ticker();
    CHECK(rescued->owner == 0 && rescued->sc.order.kind == SC_ORDER_NONE);
    unload();

    /* 0x483ec0 uses a square in the unit finder. A marine just past
     * the far edge misses, but a corner overlap qualifies. A depot
     * transfers the distant actors as well as the one in range. */
    CHECK(script_map(0x75637352u, 0));
    mobj_t *depot = spawn_at(MT_COMMAND_CENTER, 1, 10, 10);
    mobj_t *distant = spawn_at(MT_SCV, 1, 22, 22);
    mobj_t *near = spawn_at(MT_MARINE, 0, 13, 13);
    CHECK(depot && distant && near);
    tick(2);
    CHECK(depot->sc.order.kind == SC_ORDER_RESCUE && distant->sc.order.kind == SC_ORDER_RESCUE);
    sc_rescue_transfer(depot);
    CHECK(depot->owner == 1 && distant->owner == 1);
    near->core.position.x = near->core.position.y = SC_PIXELS(320 + 64);
    near->sc.flags |= SC_LOADED;
    sc_rescue_transfer(depot);
    CHECK(depot->owner == 1 && distant->owner == 1);
    near->sc.flags &= ~SC_LOADED;
    sc_rescue_transfer(depot);
    CHECK(depot->owner == 0 && distant->owner == 0 &&
          distant->sc.order.kind == SC_ORDER_NONE && depot->sc.order.kind == SC_ORDER_NONE);
    unload();

    CHECK(script_map(0x75637352u, 0));
    depot = spawn_at(MT_COMMAND_CENTER, 1, 10, 10);
    distant = spawn_at(MT_SCV, 1, 22, 22);
    CHECK(depot && distant && spawn_at(MT_MARINE, 0, 11, 10));
    depot->traits |= MF_FLY;
    tick(2);
    sc_rescue_transfer(depot);
    CHECK(depot->owner == 0 && distant->owner == 1);
    unload();

    /* Ally and Enmy write one direction of the table for the owner of every
     * unit standing in the thread's location rectangle. */
    CHECK(script_map(0x796c6c41u, 1)); /* Ally. */
    m = level.mission;
    CHECK(spawn_at(MT_MARINE, 0, 5, 5));
    m->allies[1] = 0;
    tick(2);
    CHECK(m->allies[1] & bit0);
    unload();

    CHECK(script_map(0x796d6e45u, 1)); /* Enmy. */
    m = level.mission;
    CHECK(spawn_at(MT_MARINE, 0, 5, 5));
    m->allies[1] = bit0;
    tick(2);
    CHECK(!(m->allies[1] & bit0));
    unload();

    /* EnBk: every unit of the owner in the rectangle boards the nearest
     * same-owner Bunker that sc_can_board allows. */
    CHECK(script_map(0x6b426e45u, 1)); /* EnBk. */
    m = level.mission;
    mobj_t *bunker = spawn_at(MT_BUNKER, 1, 10, 10);
    mobj_t *first = spawn_at(MT_MARINE, 1, 12, 10);
    mobj_t *second = spawn_at(MT_MARINE, 1, 12, 12);
    CHECK(bunker && first && second);
    tick(2);
    for (int n = 0; n < 200; n++) P_Ticker();
    CHECK((first->sc.flags & SC_LOADED) && first->sc.parent == bunker->id);
    CHECK((second->sc.flags & SC_LOADED) && second->sc.parent == bunker->id);
    unload();
    /* SuiR (send_suicide 1, 0x4a6e00): every mobile unit of the owner goes
     * at the nearest attackable unit of an enemy player; an unarmed one
     * moves to it. Suic (operand 0) is not run. */
    CHECK(script_map(0x52697553u, 0)); /* SuiR. */
    m = level.mission;
    m->allies[0] = m->allies[1] = 0; m->neutral_relations[0] = m->neutral_relations[1] = 0;
    mobj_t *rusher = spawn_at(MT_MARINE, 1, 5, 5);
    mobj_t *far_foe = spawn_at(MT_MARINE, 0, 30, 30);
    mobj_t *near_foe = spawn_at(MT_MARINE, 0, 12, 5);
    CHECK(rusher && far_foe && near_foe);
    tick(2);
    CHECK(rusher->attack.target == near_foe);
    CHECK(m->ai_script[1].runs == 1);
    unload();

    CHECK(script_map(0x52697553u, 0));
    m = level.mission;
    m->allies[0] = m->allies[1] = 0; m->neutral_relations[0] = m->neutral_relations[1] = 0;
    mobj_t *friend_unit = spawn_at(MT_MARINE, 1, 5, 5);
    CHECK(spawn_at(MT_MARINE, 0, 12, 5) && friend_unit);
    m->allies[1] = bit0;
    tick(2);
    CHECK(!friend_unit->attack.target && !friend_unit->movement.order_id);
    unload();

    /* The current enemy's return range gates the random draw. */
    CHECK(!suir_range_case(MT_MARINE, 128, 0, -1, true));
    CHECK(!suir_range_case(MT_MARINE, 129, 0, -1, false));
    CHECK(!suir_range_case(MT_MARINE, 160, SC_UPGRADE_U238, 0, true));
    CHECK(!suir_range_case(MT_MARINE, 161, SC_UPGRADE_U238, 0, false));
    CHECK(!suir_range_case(MT_MARINE, 129, SC_UPGRADE_U238, 1, false));
    CHECK(!suir_range_case(MT_GHOST, 150, 0, -1, true));
    CHECK(!suir_range_case(MT_DRAGOON, 160, SC_UPGRADE_SINGULARITY, 0, true));
    CHECK(!suir_range_case(MT_DRAGOON, 161, SC_UPGRADE_SINGULARITY, 0, false));
    CHECK(!suir_range_case(MT_HYDRALISK, 160, SC_UPGRADE_GROOVED_SPINES, 0, true));
    CHECK(!suir_range_case(MT_HYDRALISK, 161, SC_UPGRADE_GROOVED_SPINES, 0, false));
    CHECK(!suir_illusion());

    return 0;
}

/* Move Unit (action 39, 0x4ae2d0): instant teleport of matching units to the
 * destination location center. No movement order is set; the unit count
 * modifier limits how many are moved per execution. */
static int move_unit(void) {
    uint8_t locs[2 * 20] = {0};
    put_u32(locs + 8, 500); put_u32(locs + 12, 1023);       /* Location 1: left part. */
    put_u32(locs + 20, 600); put_u32(locs + 24, 0);
    put_u32(locs + 28, 900); put_u32(locs + 32, 400);        /* Location 2: right part. */

    uint8_t *t = trigger();
    CHECK(t);
    action(t, 0, 39, 0, 1, 0, 0, 0, 2, MT_MARINE - 1);
    CHECK(load(t, locs, 2));
    consoleplayer = 0;
    mobj_t *inside = spawn_at(MT_MARINE, 0, 5, 5);           /* Pixel (160,160): inside loc 1. */
    mobj_t *outside = spawn_at(MT_MARINE, 0, 22, 5);         /* Pixel (704,160): outside loc 1. */
    CHECK(inside && outside);
    fixed2_t before_in = fixed3_xy(inside->core.position);
    fixed2_t before_out = fixed3_xy(outside->core.position);
    tick(1);
    CHECK(!fixed2_equal(fixed3_xy(inside->core.position), before_in));
    CHECK(!P_HasMoveOrder(inside));
    CHECK(fixed2_equal(fixed3_xy(outside->core.position), before_out));
    unload();

    /* A count of 1 moves only the first matching unit. */
    t = trigger();
    CHECK(t);
    action(t, 0, 39, 1, 1, 0, 0, 0, 2, MT_MARINE - 1);
    CHECK(load(t, locs, 2));
    consoleplayer = 0;
    mobj_t *first = spawn_at(MT_MARINE, 0, 5, 5);
    mobj_t *second = spawn_at(MT_MARINE, 0, 7, 5);
    CHECK(first && second);
    fixed2_t before_first = fixed3_xy(first->core.position);
    fixed2_t before_second = fixed3_xy(second->core.position);
    tick(1);
    int moved = !fixed2_equal(fixed3_xy(first->core.position), before_first) +
                !fixed2_equal(fixed3_xy(second->core.position), before_second);
    CHECK(moved == 1);
    unload();
    return 0;
}

/* Order (action 46, order_units): issues a movement command to matching units
 * without relocating them. The modifier selects the order type (0=move,
 * 1=patrol, 2=attack). */
static int order_dispatch(void) {
    uint8_t locs[2 * 20] = {0};
    put_u32(locs + 8, 1023); put_u32(locs + 12, 1023);      /* Location 1: whole map. */
    put_u32(locs + 20, 800); put_u32(locs + 24, 800);
    put_u32(locs + 28, 1000); put_u32(locs + 32, 1000);     /* Location 2: destination corner. */

    uint8_t *t = trigger();
    CHECK(t);
    action(t, 0, 46, 0, 1, 0, 0, 0, 2, MT_MARINE - 1);
    CHECK(load(t, locs, 2));
    consoleplayer = 0;
    mobj_t *m = spawn_at(MT_MARINE, 0, 5, 5);
    mobj_t *ghost = spawn_at(MT_GHOST, 0, 7, 5);
    CHECK(m && ghost);
    tick(1);
    CHECK(P_HasMoveOrder(m));
    CHECK(!P_HasMoveOrder(ghost));   /* Wrong unit type. */
    unload();

    /* Attack order (2) also sets a move order toward the destination. */
    t = trigger();
    CHECK(t);
    action(t, 0, 46, 2, 1, 0, 0, 0, 2, MT_MARINE - 1);
    CHECK(load(t, locs, 2));
    consoleplayer = 0;
    mobj_t *attacker = spawn_at(MT_MARINE, 0, 5, 5);
    CHECK(attacker);
    tick(1);
    CHECK(P_HasMoveOrder(attacker));
    unload();
    return 0;
}

static int lethal_hit_credit(void) {
    CHECK(load(trigger(), NULL, 0));
    sc_mission_t *m = level.mission;
    mobj_t *attacker = spawn(MT_MARINE - 1, 0);
    mobj_t *victim = spawn(MT_MARINE - 1, 1);
    CHECK(attacker && victim);
    P_DamageMobj(victim, attacker, victim->hp);
    CHECK(m->deaths[1][MT_MARINE - 1] == 1 && m->kills[0][MT_MARINE - 1] == 1);
    victim = spawn(MT_MARINE - 1, 1);
    CHECK(victim && victim->hp > 1);
    P_DamageMobj(victim, attacker, 1);
    P_DamageMobj(victim, NULL, victim->hp);
    CHECK(m->deaths[1][MT_MARINE - 1] == 2 && m->kills[0][MT_MARINE - 1] == 1);
    unload();
    return 0;
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    consoleplayer = 0;
    if (inventory() || reports() || leaderboards() || portrait() || ai_scripts() || ai_thread_state() ||
        native_ai_branches() || concurrent_scripts() || campaign_start_flag() || ai_effects() ||
        save_state() || pausing() || doodads() || doodads_terran04() ||
        campaign_door("terran/terran04", 26, 206, 3104, 656) ||
        campaign_door("zerg/zerg05", 21, 205, 2208, 560) ||
        campaign_door("protoss/protoss06", 1, 207, 1696, 1072) ||
        move_unit() || order_dispatch() || lethal_hit_credit()) return 1;
    remove(path);
    puts("PASS: trigger coverage, leaderboards, portrait, AI scripts, AI effects, saves, move and order");
    return 0;
}
