/* The IScript runtime (p_iscript.c) against OpenBW's iscript_execute: exact
 * frames of frame changes, sounds and branches on synthetic programs, then
 * the real iscript.bin driving sounds of a missile impact, a lift-off, a
 * landing and a burrow in the running game, and the cursor through a save.
 * --audio-inventory opts into a bounded mapped-animation sound inventory. */
#include "t_local.h"
#include "sc_local.h"
#include "sc_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(c) RTS_CHECK(c, "StarCraft IScript", #c)

static const char *map = "data/STARCRAFT/install/campaign/terran/terran01/staredit/scenario.chk";
static const char *root = "data/STARCRAFT";

/* ---- synthetic programs -------------------------------------------------- */

typedef struct { int frame; char kind; int value; } event_t;
static event_t events[64];
static int event_count, frame_now, draws, draw_sources[16], cond_calls[16], cond_count;
static uint32_t rolls[16];
static bool cond_answer;
static uint32_t inventory_roll[8];

static void note(char kind, int value) {
    if (event_count < 64) events[event_count++] = (event_t){frame_now, kind, value};
}
static uint32_t host_random(void *ctx, int source) {
    (void)ctx;
    draw_sources[draws & 15] = source;
    return rolls[draws++ & 15];
}
static void host_op(void *ctx, int op, const int *arg, int n) {
    (void)ctx;
    /* f playfram frame, e end, m attackmelee sound count, t turnrand flag, o any other opcode */
    if (op == 0) note('f', arg[0]);
    else if (op == 22) note('e', 0);
    else if (op == 28) note('m', arg[0]);
    else if (op == 34) note('t', arg[1]);
    else if (op == 23) note('x', arg[0]); /* setflipstate operand */
    else if (op == 36) note('g', arg[0]); /* sigorder operand */
    else note('o', op);
    (void)n;
}
static bool host_cond(void *ctx, int op, const int *arg) {
    (void)ctx; (void)arg;
    cond_calls[cond_count++ & 15] = frame_now * 100 + op;
    return cond_answer;
}
static void host_sound(void *ctx, int row) { (void)ctx; note('s', row); }
static const sc_script_host_t host = {host_random, host_op, host_cond, host_sound, NULL};

/* Let a single deterministic path through each installed animation show
 * whether a first-sound lookup at the strike can reproduce its timing. */
typedef struct {
    sc_script_t cursor;
    int frame, strike, first_sound, first_row, delayed, sound_count;
    int last_sound, same_frame;
    int rows[64], sound_frames[64];
} sound_inventory_t;

static uint32_t inventory_random(void *ctx, int source) {
    (void)ctx;
    return source >= 0 && source < 8 ? inventory_roll[source] : 0;
}
static void inventory_op(void *ctx, int op, const int *arg, int n) {
    sound_inventory_t *scan = ctx;
    (void)arg; (void)n;
    if (op == 36) scan->cursor = (sc_script_t){0};
    /* First strike, using the same opcode set as animation() in w_assets.c. */
    if (scan->strike < 0 && (op == 27 || op == 28 || op == 37 || op == 38 || op == 40 || op == 68))
        scan->strike = scan->frame;
}
static bool inventory_cond(void *ctx, int op, const int *arg) {
    (void)ctx; (void)arg;
    return op == 48 || cond_answer;
}
static void inventory_sound(void *ctx, int row) {
    sound_inventory_t *scan = ctx;
    if (!scan->sound_count++) {
        scan->first_row = row;
        scan->first_sound = scan->frame;
    }
    if (scan->sound_count <= (int)(sizeof(scan->rows) / sizeof(*scan->rows))) {
        scan->rows[scan->sound_count - 1] = row;
        scan->sound_frames[scan->sound_count - 1] = scan->frame;
    }
    if (scan->sound_count > 1 && scan->last_sound == scan->frame) ++scan->same_frame;
    scan->last_sound = scan->frame;
    if (scan->frame > 0) scan->delayed = 1;
}

typedef struct { int controls, random_branches, sounds; } cue_audit_t;
static void audit_cue_op(void *ctx, unsigned pc, unsigned op, const uint8_t *arg, unsigned len) {
    cue_audit_t *audit = ctx;
    (void)pc; (void)arg; (void)len;
    if (op == 30) { ++audit->controls; ++audit->random_branches; }
    else if ((op >= 57 && op <= 60) || op == 63) ++audit->controls;
    if (op == 24 || op == 25 || op == 26 || op == 28) ++audit->sounds;
}
static bool same_sound_events(const sound_inventory_t *a, const sound_inventory_t *b) {
    if (a->sound_count != b->sound_count) return false;
    int count = a->sound_count < 64 ? a->sound_count : 64;
    for (int i = 0; i < count; ++i)
        if (a->rows[i] != b->rows[i] || a->sound_frames[i] != b->sound_frames[i]) return false;
    return true;
}
static void run_inventory_path(const blob_t *bin, unsigned script, int anim,
                               bool branch, uint32_t roll, sound_inventory_t *scan) {
    memset(scan, 0, sizeof(*scan));
    scan->strike = -1;
    cond_answer = branch;
    memset(inventory_roll, 0, sizeof(inventory_roll));
    inventory_roll[7] = roll;
    sc_script_host_t callbacks = {inventory_random, inventory_op, inventory_cond,
                                  inventory_sound, scan};
    bool running = sc_script_start(bin, &scan->cursor, script, anim, &callbacks);
    for (scan->frame = 1; running && scan->frame < 256; ++scan->frame)
        running = sc_script_frame(bin, &scan->cursor, &callbacks);
}

static int audio_inventory(void) {
    enum { GROUND_ATTACK_INIT = 2, AIR_ATTACK_INIT = 3 };
    static const struct { const char *name; int anim; bool projectile; } scans[] = {
        {"death", SC_ANIM_DEATH, false}, {"ground-attack-init", GROUND_ATTACK_INIT, false},
        {"air-attack-init", AIR_ATTACK_INIT, false}, {"projectile-init", SC_ANIM_INIT, true},
        {"projectile-flight", GROUND_ATTACK_INIT, true}, {"projectile-death", SC_ANIM_DEATH, true},
        {"projectile-bounce", SC_ANIM_SPECIAL1, true}
    };
    const blob_t *bin = sc_iscript_bin();
    CHECK(bin);
    uint8_t *seen = malloc(bin->size);
    CHECK(seen);
    int branch_sound_scripts = 0, conditional_sound_changes = 0, random_sound_changes = 0;
    for (size_t s = 0; s < sizeof(scans) / sizeof(*scans); ++s) {
        int anim = scans[s].anim;
        bool projectile = scans[s].projectile;
        const char *name = scans[s].name;
        int entries = 0, audible = 0, delayed = 0, multiple = 0, offset = 0, same_frame = 0;
        for (int i = 0; i < (projectile ? SC_WEAPONS : SC_TYPES); ++i) {
            if (projectile && (!sc_projectile_states[i] ||
                (anim == SC_ANIM_SPECIAL1 && sc_weapons[i].behavior != SC_BEHAVIOR_BOUNCE))) continue;
            int script = projectile ? sc_weapon_script[i] : sc_unit_script[i];
            if (script < 0) continue;
            unsigned start = sc_iscript_animation(bin, (unsigned)script, anim);
            if (!start) continue;
            ++entries;
            sound_inventory_t scan;
            run_inventory_path(bin, (unsigned)script, anim, false, 0, &scan);
            if (!projectile) {
                cue_audit_t audit = {0};
                memset(seen, 0, bin->size);
                CHECK(sc_iscript_walk(bin, start, seen, audit_cue_op, &audit));
                if (audit.controls && audit.sounds) {
                    ++branch_sound_scripts;
                    sound_inventory_t branch;
                    run_inventory_path(bin, (unsigned)script, anim, true, 0, &branch);
                    conditional_sound_changes += !same_sound_events(&scan, &branch);
                    if (audit.random_branches) {
                        run_inventory_path(bin, (unsigned)script, anim, false, 255, &branch);
                        random_sound_changes += !same_sound_events(&scan, &branch);
                    }
                }
            }
            if (!scan.sound_count) continue;
            ++audible;
            delayed += scan.delayed;
            multiple += scan.sound_count > 1;
            same_frame += scan.same_frame > 0;
            if (!projectile && scan.sound_count > 1)
                printf("%s %s script %d: %d sounds from frame %d to %d, same-frame repeats=%d\n",
                       name, sc_units[i].name, script, scan.sound_count,
                       scan.first_sound, scan.last_sound, scan.same_frame);
            if (projectile) {
                printf("%s weapon %d script %d: first sound row %d frame %d, count %d\n",
                       name, i, script, scan.first_row, scan.first_sound, scan.sound_count);
            } else if (anim >= GROUND_ATTACK_INIT && scan.strike >= 0 && scan.first_sound != scan.strike) {
                ++offset;
                printf("%s %s: first sound row %d frame %d, strike frame %d\n",
                       name, sc_units[i].name, scan.first_row, scan.first_sound, scan.strike);
            }
        }
        printf("%s: entries=%d audible=%d delayed=%d multiple=%d same-frame=%d off-strike=%d\n",
               name, entries, audible, delayed, multiple, same_frame, offset);
    }
    free(seen);
    printf("unit cue branch audit: reachable conditional/sound scripts=%d target-branch sound changes=%d random-branch sound changes=%d\n",
           branch_sound_scripts, conditional_sound_changes, random_sound_changes);
    return 0;
}

/* Runs prog from its first byte for frames frames; frame 0 is the call that
 * starts it. */
static sc_script_t run(const uint8_t *prog, size_t size, int frames) {
    blob_t bin = {.bytes = (uint8_t *)prog, .size = size};
    sc_script_t c = {.pc = 1, .active = 1};
    event_count = draws = cond_count = 0;
    for (frame_now = 0; frame_now < frames && c.active; ++frame_now) sc_script_frame(&bin, &c, &host);
    return c;
}
/* Whether an event of this kind and value happened on frame. */
static bool has(int frame, char kind, int value) {
    for (int i = 0; i < event_count; ++i)
        if (events[i].frame == frame && events[i].kind == kind && events[i].value == value) return true;
    return false;
}
static bool is(int i, int frame, char kind, int value) {
    return i < event_count && events[i].frame == frame && events[i].kind == kind && events[i].value == value;
}
static bool frame_sequence(const int *poses, int count) {
    int found = 0;
    for (int i = 0; i < event_count; ++i) if (events[i].kind == 'f') {
        if (found >= count || events[i].frame != found * 2 || events[i].value != poses[found]) return false;
        ++found;
    }
    return found == count;
}
static int count_event(char kind, int value) {
    int found = 0;
    for (int i = 0; i < event_count; ++i)
        if (events[i].kind == kind && events[i].value == value) ++found;
    return found;
}
enum { PLAYFRAM = 0, WAIT = 5, WAITRAND = 6, GOTO = 7, END = 22, PLAYSND = 24, PLAYSNDRAND = 25, PLAYSNDBTWN = 26,
       ATTACKMELEE = 28, RANDCONDJMP = 30, TURNRAND = 34, IGNOREREST = 48, CALL = 53, RETURN = 54, LIFTOFFCONDJMP = 63 };

static void replace_cursor(void *ctx, int op, const int *arg, int count) {
    (void)arg;
    (void)count;
    sc_script_t *cursor = ctx;
    if (op == 36) *cursor = (sc_script_t){.pc = 7, .anim = 2, .active = 1};
}

static int synthetic(void) {
    /* wait n resumes n frames later: frame changes at 0, 3 and 4 (OpenBW stores n-1 and counts it down). */
    const uint8_t wait[] = {0xff, PLAYFRAM, 1, 0, WAIT, 3, PLAYFRAM, 2, 0, WAIT, 1, PLAYFRAM, 3, 0, END};
    run(wait, sizeof(wait), 20);
    CHECK(event_count == 4 && is(0, 0, 'f', 1) && is(1, 3, 'f', 2) && is(2, 4, 'f', 3) && is(3, 4, 'e', 0));
    /* A wait of zero resumes on the next frame like a wait of one. */
    const uint8_t wait0[] = {0xff, PLAYFRAM, 1, 0, WAIT, 0, PLAYFRAM, 2, 0, END};
    run(wait0, sizeof(wait0), 5);
    CHECK(is(1, 1, 'f', 2));

    /* waitrand lo hi: lo + (roll & 0xff) % (hi - lo + 1) frames, drawn once from source 3. */
    const uint8_t wr[] = {0xff, WAITRAND, 2, 5, PLAYFRAM, 7, 0, END};
    rolls[0] = 0x1ff; /* & 0xff = 255, % 4 = 3 */
    run(wr, sizeof(wr), 20);
    CHECK(draws == 1 && draw_sources[0] == 3 && is(0, 5, 'f', 7));
    rolls[0] = 0x300; /* & 0xff = 0: the shortest wait */
    run(wr, sizeof(wr), 20);
    CHECK(is(0, 2, 'f', 7));
    rolls[0] = 1; /* hi - lo + 1 draws: 1 % 4 = 1 */
    run(wr, sizeof(wr), 20);
    CHECK(is(0, 3, 'f', 7));
    const uint8_t wr_same[] = {0xff, WAITRAND, 4, 4, PLAYFRAM, 7, 0, END};
    rolls[0] = 77;
    run(wr_same, sizeof(wr_same), 20);
    CHECK(is(0, 4, 'f', 7));

    /* goto loops: the frame changes every two frames for as long as it runs. */
    const uint8_t loop[] = {0xff, PLAYFRAM, 1, 0, WAIT, 2, PLAYFRAM, 2, 0, WAIT, 2, GOTO, 1, 0};
    sc_script_t c = run(loop, sizeof(loop), 9);
    CHECK(c.active && event_count == 5 && is(0, 0, 'f', 1) && is(1, 2, 'f', 2) && is(2, 4, 'f', 1) &&
          is(3, 6, 'f', 2) && is(4, 8, 'f', 1));

    /* call keeps one return address: the sound is at 0, the frame after the sub's wait. */
    const uint8_t sub[] = {0xff, CALL, 10, 0, PLAYFRAM, 9, 0, WAIT, 1, END, PLAYSND, 5, 0, WAIT, 2, RETURN};
    run(sub, sizeof(sub), 12);
    CHECK(event_count == 3 && is(0, 0, 's', 5) && is(1, 2, 'f', 9) && is(2, 3, 'e', 0));
    /* A return with no call has nowhere to go, and stops. */
    const uint8_t no_call[] = {0xff, RETURN};
    c = run(no_call, sizeof(no_call), 3);
    CHECK(!c.active && event_count == 0);

    /* randcondjmp chance target: taken when (roll & 0xff) <= chance, source 7. */
    const uint8_t rc[] = {0xff, RANDCONDJMP, 100, 9, 0, PLAYFRAM, 1, 0, END, PLAYFRAM, 2, 0, END};
    rolls[0] = 100;
    run(rc, sizeof(rc), 3);
    CHECK(draws == 1 && draw_sources[0] == 7 && is(0, 0, 'f', 2));
    rolls[0] = 101;
    run(rc, sizeof(rc), 3);
    CHECK(is(0, 0, 'f', 1));
    rolls[0] = 0x164; /* only the low byte counts: 0x64 = 100 */
    run(rc, sizeof(rc), 3);
    CHECK(is(0, 0, 'f', 2));
    /* A random conditional selects one sound-bearing arm and consumes source 7. */
    const uint8_t branch_sound[] = {0xff, RANDCONDJMP, 0, 9, 0,
                                    PLAYSND, 10, 0, END, PLAYSND, 11, 0, END};
    rolls[0] = 0;
    run(branch_sound, sizeof(branch_sound), 2);
    CHECK(draws == 1 && draw_sources[0] == 7 && is(0, 0, 's', 11) && count_event('s', 10) == 0);
    rolls[0] = 1;
    run(branch_sound, sizeof(branch_sound), 2);
    CHECK(draws == 1 && draw_sources[0] == 7 && is(0, 0, 's', 10) && count_event('s', 11) == 0);

    /* playsnd plays at its own frame; none is drawn. */
    const uint8_t ps[] = {0xff, WAIT, 4, PLAYSND, 0x2c, 1, END};
    run(ps, sizeof(ps), 8);
    CHECK(draws == 0 && is(0, 4, 's', 300));
    /* Two ordinary cues between waits keep their order and the same frame. */
    const uint8_t multi[] = {0xff, WAIT, 1, PLAYSND, 9, 0, PLAYSND, 10, 0,
                             WAIT, 1, END};
    run(multi, sizeof(multi), 4);
    CHECK(draws == 0 && is(0, 1, 's', 9) && is(1, 1, 's', 10));
    /* playsndrand picks row roll % count, source 4. */
    const uint8_t pr[] = {0xff, PLAYSNDRAND, 3, 10, 0, 20, 0, 30, 0, END};
    rolls[0] = 7;
    run(pr, sizeof(pr), 2);
    CHECK(draws == 1 && draw_sources[0] == 4 && is(0, 0, 's', 20));
    /* playsndbtwn a b: a + roll % (b - a + 1), source 5. */
    const uint8_t pb[] = {0xff, PLAYSNDBTWN, 40, 0, 43, 0, END};
    rolls[0] = 5;
    run(pb, sizeof(pb), 2);
    CHECK(draws == 1 && draw_sources[0] == 5 && is(0, 0, 's', 41));
    /* attackmelee deals its blow, then plays one of its sounds from source 4. */
    const uint8_t am[] = {0xff, ATTACKMELEE, 2, 50, 0, 51, 0, END};
    rolls[0] = 3;
    run(am, sizeof(am), 2);
    CHECK(draws == 1 && draw_sources[0] == 4 && is(0, 0, 'm', 2) && is(1, 0, 's', 51));
    /* turnrand turns the other way on one roll in four (roll % 4 == 1), source 6. */
    const uint8_t tr[] = {0xff, TURNRAND, 2, END};
    rolls[0] = 5;
    run(tr, sizeof(tr), 2);
    CHECK(draw_sources[0] == 6 && is(0, 0, 't', 1));
    rolls[0] = 6;
    run(tr, sizeof(tr), 2);
    CHECK(is(0, 0, 't', 0));

    /* A world-dependent jump asks the host; liftoffcondjmp jumps when it is true. */
    const uint8_t lo[] = {0xff, LIFTOFFCONDJMP, 8, 0, PLAYFRAM, 1, 0, END, PLAYFRAM, 2, 0, END};
    cond_answer = true;
    run(lo, sizeof(lo), 3);
    CHECK(cond_count == 1 && is(0, 0, 'f', 2));
    cond_answer = false;
    run(lo, sizeof(lo), 3);
    CHECK(is(0, 0, 'f', 1));
    /* ignorerest waits ten frames and then asks again (frames 0, 11, 22) until the host lets it through. */
    const uint8_t ir[] = {0xff, IGNOREREST, PLAYFRAM, 4, 0, END};
    cond_answer = false;
    run(ir, sizeof(ir), 25);
    CHECK(event_count == 0 && cond_count == 3 && cond_calls[0] == 48 && cond_calls[1] == 1148 && cond_calls[2] == 2248);
    cond_answer = true;
    run(ir, sizeof(ir), 25);
    CHECK(is(1, 0, 'f', 4));

    /* Malformed programs stop instead of running away. */
    const uint8_t bad_op[] = {0xff, 0xee, END};
    c = run(bad_op, sizeof(bad_op), 3);
    CHECK(!c.active && event_count == 0);
    const uint8_t truncated[] = {0xff, PLAYSND, 1};
    c = run(truncated, sizeof(truncated), 3);
    CHECK(!c.active && event_count == 0);
    const uint8_t spin[] = {0xff, GOTO, 1, 0};
    c = run(spin, sizeof(spin), 3);
    CHECK(!c.active);
    const uint8_t falls_off[] = {0xff, PLAYFRAM, 1, 0};
    c = run(falls_off, sizeof(falls_off), 3);
    CHECK(!c.active && event_count == 1);
    /* An ended script does nothing further. */
    blob_t bin = {.bytes = (uint8_t *)wait, .size = sizeof(wait)};
    sc_script_t ended = {0};
    CHECK(!sc_script_frame(&bin, &ended, &host));

    /* The signal replaces the cursor. The old frame's sound and wait must
     * not run or overwrite the replacement, even on a multi-frame tick. */
    const uint8_t signal_replace[] = {0xff, 36, 1, PLAYSND, 9, 0, WAIT, PLAYSND, 10, 0, END};
    sc_script_t replacement = {.pc = 1, .anim = 1, .active = 1};
    sc_script_host_t replacing_host = host;
    replacing_host.ctx = &replacement;
    replacing_host.op = replace_cursor;
    bin = (blob_t){.bytes = (uint8_t *)signal_replace, .size = sizeof(signal_replace)};
    event_count = 0;
    CHECK(!sc_script_frame(&bin, &replacement, &replacing_host) &&
          replacement.active && replacement.pc == 7 && replacement.anim == 2 && !event_count);
    CHECK(!sc_script_frame(&bin, &replacement, &replacing_host) &&
          !replacement.active && is(0, frame_now, 's', 10));

    /* Header lookup and start: SCPE with two entry points; start runs frame 0 at once. */
    uint8_t file[64] = {0x10, 0};
    file[0x10] = 5; file[0x12] = 0x20; file[0x14] = 0xff; file[0x15] = 0xff;
    memcpy(file + 0x20, "SCPE", 4); file[0x24] = 0;
    file[0x28] = 0x30; file[0x2a] = 0x34;
    file[0x30] = END; file[0x34] = PLAYSND; file[0x35] = 9; file[0x37] = END;
    bin = (blob_t){.bytes = file, .size = sizeof(file)};
    CHECK(sc_iscript_animation(&bin, 5, 0) == 0x30 && sc_iscript_animation(&bin, 5, 1) == 0x34 &&
          !sc_iscript_animation(&bin, 5, 2) && !sc_iscript_animation(&bin, 6, 0));
    event_count = 0; frame_now = 0;
    CHECK(!sc_script_start(&bin, &c, 5, 1, &host) && is(0, 0, 's', 9) && !c.active);
    CHECK(!sc_script_start(&bin, &c, 6, 1, &host) && !c.active);

    /* Saved cursors: idle is all zero; running needs an offset and a real animation. */
    CHECK(sc_script_valid(&(sc_script_t){0}) && sc_script_valid(&(sc_script_t){.pc = 9, .anim = 17, .active = 1}));
    CHECK(!sc_script_valid(&(sc_script_t){.pc = 9}) && !sc_script_valid(&(sc_script_t){.active = 2, .pc = 9}) &&
          !sc_script_valid(&(sc_script_t){.active = 1, .pc = 0}) &&
          !sc_script_valid(&(sc_script_t){.active = 1, .pc = 9, .anim = 40}) &&
          !sc_script_valid(&(sc_script_t){.wait = 3}));
    return 0;
}

/* ---- the real iscript.bin in the running game ------------------------------ */

typedef struct { int tick, row; } heard_t;
static heard_t sounds[32];
static int sound_count;
static const mobj_t *sound_actor;
static void record(const mobj_t *actor, int row) {
    sound_actor = actor;
    if (sound_count < 32) sounds[sound_count++] = (heard_t){leveltime, row};
}
static mobj_t *spawn(int type, fixed2_t at, int owner) {
    return sc_fixture_spawn_player(type, at, owner, false);
}
static void step(mobj_t *mo) { sc_fixture_tick_mobj(mo); }
static void step_world(void) { sc_fixture_step_world(); }
static int tick_of_frame(int start, int k) { return sc_fixture_native_frame(start, k); }
static void clear_level(void) { sc_fixture_reset_level(2); }

/* The Drone and Mutalisk play a fixed sound, wait one frame and only then
 * attack. Standalone attack events still need a sound outside that chain. */
static int opening_sounds(void) {
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    CHECK(S_Init(root));
    sc_script_play = record;
    static const struct { int type, target, row; } cases[] = {
        {MT_DRONE, MT_MARINE, 64}, {MT_MUTALISK, MT_MARINE, 113},
        {MT_MUTALISK, MT_MUTALISK, 113},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        int anim = cases[i].target == MT_MUTALISK ? 3 : 2;
        sc_script_t cursor;
        event_count = frame_now = 0;
        CHECK(sc_script_start(sc_iscript_bin(), &cursor, sc_unit_script[cases[i].type - 1], anim, &host));
        CHECK(has(0, 's', cases[i].row) && !has(0, 'o', 37));
        frame_now = 1;
        sc_script_frame(sc_iscript_bin(), &cursor, &host);
        CHECK(has(1, 'o', 37)); /* attackwith follows the opening wait */
        clear_level();
        mobj_t *unit = spawn(cases[i].type, FIXED2_LIT(5, 5), 0);
        mobj_t *enemy = spawn(cases[i].target, FIXED2_LIT(6, 5), 1);
        CHECK(unit && enemy);
        P_UpdateSight();
        unit->attack.target = enemy;
        CHECK(gameinfo->sound->actor_sound(unit, SE_ATTACK) == cases[i].row);
        sound_count = 0;
        int now = leveltime;
        CHECK(P_SetMobjState(unit, mobjinfo[unit->type_id].missilestate));
        CHECK(sound_count == 1 && sounds[0].row == cases[i].row && sounds[0].tick == now);
        CHECK(unit->attack.cooldown_left_ms == 0);
        if (!i) {
            app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
            void *save = NULL; size_t length = 0;
            uint32_t id = unit->id, hash = G_Consistency();
            CHECK(G_SaveGameBlob(&save, &length, "windup", &app, &ai, &hud));
            CHECK(sc_fixture_checkpoint_load(save, length, &app, &ai, &hud, hash, &id, 1));
            free(save);
            unit = P_MobjById(id);
            CHECK(unit && sound_count == 1);
        }
        int hit = tick_of_frame(now, 1);
        while (leveltime < hit - 1) {
            step(unit);
            if (unit->attack.cooldown_left_ms)
                fprintf(stderr, "early attack type=%d tick=%d expected=%d cooldown=%d\n",
                        unit->type_id, leveltime, hit, unit->attack.cooldown_left_ms);
            CHECK(!unit->attack.cooldown_left_ms && sound_count == 1);
        }
        step(unit);
        CHECK(unit->attack.cooldown_left_ms > 0 && sound_count == 1);
        CHECK(gameinfo->sound->actor_sound(unit, SE_ATTACK) == 0);
    }
    /* Scourge's row 778 belongs only to Air Attack Init. */
    clear_level();
    mobj_t *scourge = spawn(MT_SCOURGE, FIXED2_LIT(5, 5), 0);
    mobj_t *ground = spawn(MT_MARINE, FIXED2_LIT(6, 5), 1);
    mobj_t *air = spawn(MT_MUTALISK, FIXED2_LIT(6, 6), 1);
    CHECK(scourge && ground && air);
    scourge->attack.target = ground;
    sound_count = 0;
    CHECK(P_SetMobjState(scourge, mobjinfo[MT_SCOURGE].missilestate));
    CHECK(sound_count == 0);
    scourge->attack.target = air;
    sound_count = 0;
    CHECK(P_SetMobjState(scourge, mobjinfo[MT_SCOURGE].missilestate));
    CHECK(sound_count == 1 && sounds[0].row == 778);
    /* Both turret entries exist but only the ground path has a cue. */
    int turret = sc_units[MT_GOLIATH - 1].subunit;
    CHECK(turret >= 0 && turret < SC_TYPES);
    int script = sc_unit_script[turret];
    sound_inventory_t turret_ground, turret_air;
    run_inventory_path(sc_iscript_bin(), script, 2, false, 0, &turret_ground);
    run_inventory_path(sc_iscript_bin(), script, 3, false, 0, &turret_air);
    CHECK(sc_iscript_animation(sc_iscript_bin(), script, 3) &&
          turret_ground.sound_count == 1 && turret_ground.first_row == 70 &&
          turret_ground.first_sound == 0 && !turret_air.sound_count);
    /* Death's script row plays on the compiled first Death state, once. */
    uint16_t death_rows[MAXSFXLINKS];
    int death_count = sc_iscript_sounds(sc_iscript_bin(),
        (unsigned)sc_unit_script[MT_MARINE - 1], SC_ANIM_DEATH,
        death_rows, MAXSFXLINKS);
    CHECK(death_count > 0);
    clear_level();
    mobj_t *victim = spawn(MT_MARINE, FIXED2_LIT(5, 5), 1);
    CHECK(victim);
    victim->hp = 1;
    sound_count = 0;
    int death_tick = leveltime;
    P_DamageMobj(victim, NULL, 1);
    CHECK(sound_count == 1 && sounds[0].tick == death_tick);
    bool expected_death_row = false;
    for (int i = 0; i < death_count; ++i) expected_death_row |= sounds[0].row == death_rows[i];
    CHECK(expected_death_row);
    S_Shutdown();
    clear_level();
    return 0;
}

/* Ultralisk GndAttkInit (native iscript.bin, script id 29) waits one frame,
 * then plays one of rows 891-893 before its melee strike on frame five. */
static int delayed_attack_sound(void) {
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    CHECK(S_Init(root));
    sc_script_play = record;
    sc_script_t cursor;
    event_count = frame_now = draws = 0;
    rolls[0] = rolls[1] = 0;
    CHECK(sc_script_start(sc_iscript_bin(), &cursor, sc_unit_script[MT_ULTRALISK - 1], 2, &host));
    for (frame_now = 1; frame_now <= 5; ++frame_now) sc_script_frame(sc_iscript_bin(), &cursor, &host);
    CHECK(has(1, 's', 891) && has(5, 'm', 2) && has(5, 's', 894));
    CHECK(draws == 2 && draw_sources[0] == 4 && draw_sources[1] == 4);

    clear_level();
    mobj_t *ultra = spawn(MT_ULTRALISK, FIXED2_LIT(5, 5), 0);
    mobj_t *target = spawn(MT_MARINE, FIXED2_LIT(6, 5), 1);
    CHECK(ultra && target);
    ultra->attack.target = target;
    sound_count = 0;
    int start = leveltime, hp = target->hp;
    uint32_t next = ((sc_mission_t *)level.mission)->rng * UINT32_C(22695477) + 1;
    int expected = 891 + (int)(((next >> 16) & 0x7fff) % 3);
    CHECK(P_SetMobjState(ultra, mobjinfo[MT_ULTRALISK].missilestate));
    CHECK(sound_count == 0 && target->hp == hp);
    while (leveltime < tick_of_frame(start, 1)) step(ultra);
    CHECK(sound_count == 1 && sounds[0].row == expected && sounds[0].tick == tick_of_frame(start, 1));
    CHECK(((sc_mission_t *)level.mission)->rng == next && target->hp == hp);
    /* Resume between windup and contact without replaying the first cue. */
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *save = NULL; size_t length = 0;
    uint32_t id = ultra->id, victim = target->id, hash = G_Consistency();
    CHECK(G_SaveGameBlob(&save, &length, "swing", &app, &ai, &hud));
    CHECK(G_LoadGameBlob(save, length, &app, &ai, &hud));
    free(save);
    ultra = P_MobjById(id);
    target = P_MobjById(victim);
    CHECK(ultra && target && ultra->attack.target == target && G_Consistency() == hash);
    /* The cumulative 1 + 2 + 2 waits reach native frame five. */
    while (leveltime < tick_of_frame(start, 5) - 1) step(ultra);
    CHECK(target->hp == hp && sound_count == 1);
    step(ultra);
    CHECK(target->hp < hp && sound_count == 2 && sounds[1].tick == tick_of_frame(start, 5));
    CHECK(sounds[1].row == 894 || sounds[1].row == 895);
    CHECK(gameinfo->sound->actor_sound(ultra, SE_ATTACK) == 0);

    /* Compare both melee sounds against the native script frame numbers. */
    event_count = frame_now = draws = 0;
    CHECK(sc_script_start(sc_iscript_bin(), &cursor, sc_unit_script[MT_ZEALOT - 1], 2, &host));
    for (frame_now = 1; frame_now <= 6; ++frame_now) sc_script_frame(sc_iscript_bin(), &cursor, &host);
    CHECK(has(1, 's', 662) && has(4, 's', 664) && has(6, 's', 664));
    /* Each start phase must agree with the interpreted script, including
     * reload after the first blade and the second blade's single RNG draw. */
    for (int phase = 0; phase < 5; ++phase) {
        clear_level();
        leveltime = phase;
        mobj_t *zealot = spawn(MT_ZEALOT, FIXED2_LIT(5, 5), 0);
        target = spawn(MT_MARINE, FIXED2_LIT(6, 5), 1);
        CHECK(zealot && target);
        zealot->attack.target = target;
        sound_count = 0;
        start = leveltime;
        CHECK(P_SetMobjState(zealot, mobjinfo[MT_ZEALOT].missilestate));
        hp = target->hp;
        while (leveltime < tick_of_frame(start, 4) - 1) step(zealot);
        CHECK(target->hp == hp && sound_count == 1);
        step(zealot);
        CHECK(target->hp == hp - 8 && sound_count == 2);
        int cooldown = zealot->attack.cooldown_left_ms;
        CHECK(cooldown > 0);
        id = zealot->id; victim = target->id; hash = G_Consistency();
        save = NULL;
        CHECK(G_SaveGameBlob(&save, &length, "between blades", &app, &ai, &hud));
        CHECK(G_LoadGameBlob(save, length, &app, &ai, &hud));
        free(save);
        zealot = P_MobjById(id);
        target = P_MobjById(victim);
        CHECK(zealot && target && zealot->attack.target == target && G_Consistency() == hash);
        while (leveltime < tick_of_frame(start, 6) - 1) step(zealot);
        CHECK(target->hp == hp - 8 && sound_count == 2);
        uint32_t seed = ((sc_mission_t *)level.mission)->rng;
        step(zealot);
        CHECK(target->hp == hp - 16 && zealot->attack.cooldown_left_ms == cooldown);
        /* Only the second sound rolls again. A new cooldown would draw twice. */
        CHECK(((sc_mission_t *)level.mission)->rng == seed * UINT32_C(22695477) + 1);
        CHECK(sound_count == 3 && sounds[0].tick == tick_of_frame(start, 1) && (sounds[0].row == 662 || sounds[0].row == 663));
        CHECK(sounds[1].tick == tick_of_frame(start, 4) && sounds[1].row == 664);
        CHECK(sounds[2].tick == tick_of_frame(start, 6) && sounds[2].row == 664);
    }

    /* Fenix shares script 163. A lethal first blade leaves no target for
     * the second, even when another enemy is within weapon range. */
    clear_level();
    enum { FENIX_ZEALOT = 78 };
    mobj_t *fenix = spawn(FENIX_ZEALOT, FIXED2_LIT(5, 5), 0);
    target = spawn(MT_MARINE, FIXED2_LIT(6, 5), 1);
    mobj_t *other = spawn(MT_MARINE, FIXED2_LIT(5, 6), 1);
    CHECK(fenix && target && other);
    fenix->attack.target = target;
    target->hp = fenix->info->attack.damage;
    hp = other->hp;
    CHECK(P_SetMobjState(fenix, mobjinfo[FENIX_ZEALOT].missilestate));
    for (int i = 0; i < 5; ++i) step(fenix);
    CHECK(target->hp <= 0 && other->hp == hp);
    for (int i = 0; i < 3; ++i) step(fenix);
    CHECK(other->hp == hp);
    S_Shutdown();
    clear_level();
    return 0;
}

static int real_scripts(void) {
    CHECK(sc_iscript_load(root) && sc_iscript_bin());
    const blob_t bin = *sc_iscript_bin();
    /* Native row indices are zero-based. The mirrored opening starts at
     * pose 1. The left opening repeats pose 4 and skips 5. */
    static const int left[] = {0, 1, 2, 3, 4, 4, 6, 7, 8, 9};
    static const int right[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    static const int close[] = {9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
    for (int row = 205; row <= 208; ++row) {
        bool mirrored = row == 206 || row == 208;
        int script = sc_unit_script[row];
        CHECK(script == (mirrored ? 341 : 340));
        CHECK(states[1 + row * 2].frame == 0 && !!states[1 + row * 2].flip == mirrored);
        sc_script_t door;
        for (int pose = 0; pose < 2; ++pose) {
            event_count = frame_now = 0;
            CHECK(sc_script_start(&bin, &door, script, pose ? 15 : 0, &host));
            CHECK(has(0, 'f', pose ? 9 : 0) && has(0, 'x', 1) == mirrored);
        }
        for (int closing = 0; closing < 2; ++closing) {
            event_count = frame_now = 0;
            CHECK(sc_script_start(&bin, &door, script, closing ? 27 : 24, &host));
            for (frame_now = 1; frame_now <= 18; ++frame_now) sc_script_frame(&bin, &door, &host);
            int poses = !closing && mirrored ? 9 : 10;
            CHECK(frame_sequence(closing ? close : mirrored ? right : left, poses));
            CHECK(has(2 * (poses - 1), 'g', 1) && count_event('g', 1) == 1);
        }
    }
    int hall = MT_COMMAND_CENTER - 1;
    CHECK(sc_unit_script[hall] >= 0 && sc_weapon_script[48] == 264 && sc_unit_script[MT_SPIDER_MINE - 1] >= 0);
    /* iscript.bin by hand: Lift Off plays row 471 on its first frame; Landing plays 472 on
     * its 18th and ends; a Glave Wurm's Death plays 93, spawns, damages, and ends the next
     * frame, while its bounce (SpecialState1) chooses 91 or 92 and loops its trail. */
    sc_script_t c;
    event_count = 0; frame_now = 0;
    sc_script_start(&bin, &c, (unsigned)sc_unit_script[hall], SC_ANIM_LIFT_OFF, &host);
    CHECK(has(0, 's', 471));
    event_count = 0; frame_now = 0;
    sc_script_start(&bin, &c, (unsigned)sc_unit_script[hall], SC_ANIM_LANDING, &host);
    for (frame_now = 1; frame_now < 60 && c.active; ++frame_now) sc_script_frame(&bin, &c, &host);
    int sound_frame = -1;
    for (int i = 0; i < event_count; ++i) if (events[i].kind == 's') sound_frame = events[i].frame;
    CHECK(sound_frame == 18 && has(18, 's', 472) && c.active); /* it then idles: the engine host stops it at sigorder */
    event_count = 0; frame_now = 0;
    sc_script_start(&bin, &c, 264, SC_ANIM_DEATH, &host);
    for (frame_now = 1; frame_now < 4 && c.active; ++frame_now) sc_script_frame(&bin, &c, &host);
    CHECK(event_count == 4 && is(0, 0, 's', 93) && is(1, 0, 'o', 15) && is(2, 0, 'o', 27) && is(3, 1, 'e', 0));
    for (int choice = 0; choice < 2; ++choice) {
        event_count = frame_now = draws = 0;
        rolls[0] = choice;
        sc_script_start(&bin, &c, 264, SC_ANIM_SPECIAL1, &host);
        for (frame_now = 1; frame_now < 30; ++frame_now) sc_script_frame(&bin, &c, &host);
        CHECK(is(0, 0, 's', 91 + choice) && c.active);
    }
    event_count = 0; frame_now = 0;
    sc_script_start(&bin, &c, (unsigned)sc_unit_script[MT_SPIDER_MINE - 1], SC_ANIM_BURROW, &host);
    CHECK(has(0, 's', 354));

    /* In the game. A Spider Mine burrows with row 354 on the order's own tick. */
    sc_script_play = record;
    clear_level();
    mobj_t *mine = spawn(MT_SPIDER_MINE, FIXED2_LIT(5, 5), 0);
    CHECK(mine);
    sound_count = 0;
    int t0 = leveltime;
    sc_burrow(mine);
    CHECK(sound_count == 1 && sounds[0].row == 354 && sounds[0].tick == t0);
    sound_count = 0;
    sc_unburrow(mine); /* not dug in: nothing happens */
    CHECK(sound_count == 0);
    mine->sc.flags |= SC_BURROWED;
    sc_unburrow(mine);
    CHECK(sound_count == 1 && sounds[0].row == 354);

    /* A Command Center lifts (471 on the order's tick) and lands (472 on script frame 18). */
    clear_level();
    mobj_t *cc = spawn(MT_COMMAND_CENTER, P_BuildingPosition(MT_COMMAND_CENTER, (ivec2_t){8, 8}), 0);
    CHECK(cc); P_SyncBuildingBlocking();
    sound_count = 0;
    ticcmd_t lift = {.order = TC_LIFT, .count = 1, .units = {cc->id}};
    G_RunTiccmd(0, &lift);
    CHECK(cc->traits & MF_FLY);
    CHECK(sound_count == 1 && sounds[0].row == 471 && sounds[0].tick == leveltime);
    for (int i = 0; i < 100; ++i) P_Ticker();
    sound_count = 0;
    ticcmd_t land = {.order = TC_LAND, .count = 1, .units = {cc->id},
                     .position = fixed3_from_fixed2(FIXED2_LIT(18, 8), 0)};
    G_RunTiccmd(0, &land);
    CHECK(cc->sc.order.kind == SC_ORDER_LAND);
    int started = 0;
    for (int i = 0; i < 1200 && !started; ++i) {
        P_Ticker();
        if (cc->sc.script.active && cc->sc.script.anim == SC_ANIM_LANDING) started = leveltime - 1; /* P_Ticker runs the thinkers, then advances the clock */
    }
    CHECK(started && sound_count == 0);
    for (int i = 0; i < 80 && !sound_count; ++i) P_Ticker();
    CHECK(sound_count == 1 && sounds[0].row == 472 && sounds[0].tick == tick_of_frame(started, 18));
    for (int i = 0; i < 100; ++i) P_Ticker();
    CHECK(sound_count == 1 && !cc->sc.script.active);

    /* Siege Tank: the siege base's Init plays 319 on its frame 1 and SpecialState2 plays 319 on
     * frame 38, the turret's SpecialState2 plays 318 on frame 0 (iscript.txt: SiegeTank_Siege_*). */
    event_count = 0; frame_now = 0;
    sc_script_start(&bin, &c, (unsigned)sc_unit_script[MT_SIEGE_MODE - 1], SC_ANIM_INIT, &host);
    for (frame_now = 1; frame_now < 80 && c.active; ++frame_now) sc_script_frame(&bin, &c, &host);
    CHECK(has(1, 's', 319));
    event_count = 0; frame_now = 0;
    sc_script_start(&bin, &c, (unsigned)sc_unit_script[MT_SIEGE_MODE - 1], SC_ANIM_SPECIAL2, &host);
    for (frame_now = 1; frame_now < 80 && c.active; ++frame_now) sc_script_frame(&bin, &c, &host);
    CHECK(has(38, 's', 319));
    clear_level();
    mobj_t *tank = spawn(MT_SIEGE_TANK, FIXED2_LIT(6, 6), 0);
    CHECK(tank);
    sound_count = 0;
    CHECK(P_Deploy(tank));
    CHECK(sound_count == 0); /* sieging is silent until the morph runs the sieged Init */
    for (int i = 0; i < 200 && tank->type_id != MT_SIEGE_MODE; ++i) P_Ticker();
    CHECK(tank->type_id == MT_SIEGE_MODE);
    int morphed = leveltime - 1;
    for (int i = 0; i < 20 && !sound_count; ++i) P_Ticker();
    /* Init frame 1 is the first advancing tick from the morph tick: begun inside the ticker, so the tick itself is the cursor's first. */
    CHECK(sound_count == 1 && sounds[0].row == 319 && sounds[0].tick == tick_of_frame(morphed - 1, 1));
    for (int i = 0; i < 100; ++i) P_Ticker();
    CHECK(sound_count == 1 && !tank->sc.script.active); /* Init stops at sigorder */
    sound_count = 0;
    int unsiege = leveltime;
    CHECK(P_Deploy(tank));
    CHECK(sound_count == 1 && sounds[0].row == 318 && sounds[0].tick == unsiege);
    for (int i = 0; i < 200 && tank->type_id != MT_SIEGE_TANK; ++i) P_Ticker();
    CHECK(tank->type_id == MT_SIEGE_TANK);
    CHECK(sound_count >= 2 && sounds[1].row == 319 && sounds[1].tick == tick_of_frame(unsiege - 1, 38));

    /* A state wait uses one source-3 draw's low byte as a 24 Hz duration. */
    clear_level();
    mobj_t *scourge_unit = spawn(MT_SCOURGE, FIXED2_LIT(5, 5), 0);
    CHECK(scourge_unit);
    int scourge_state = 1 + (MT_SCOURGE - 1) * 2;
    ((sc_mission_t *)level.mission)->rng = 1;
    CHECK(P_SetMobjState(scourge_unit, scourge_state));
    CHECK(((sc_mission_t *)level.mission)->rng == UINT32_C(22695478) && scourge_unit->core.tics == 1);
    ((sc_mission_t *)level.mission)->rng = 3;
    CHECK(P_SetMobjState(scourge_unit, scourge_state));
    CHECK(((sc_mission_t *)level.mission)->rng == UINT32_C(68086432) && scourge_unit->core.tics == 5);
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *scourge_save = NULL;
    size_t scourge_size = 0;
    uint32_t scourge_id = scourge_unit->id, scourge_hash = G_Consistency();
    CHECK(G_SaveGameBlob(&scourge_save, &scourge_size, "scourge waitrand", &app, &ai, &hud));
    CHECK(G_LoadGameBlob(scourge_save, scourge_size, &app, &ai, &hud));
    free(scourge_save);
    scourge_unit = P_MobjById(scourge_id);
    CHECK(scourge_unit && scourge_unit->core.state_id == scourge_state &&
          scourge_unit->core.tics == 5 && ((sc_mission_t *)level.mission)->rng == UINT32_C(68086432) &&
          G_Consistency() == scourge_hash);

    /* Seed 42's first LCG state and frame-8 UnBurrow signal match the pinned
     * OpenBW run. P_SetMobjState happens before sc_script_begin here. */
    clear_level();
    mobj_t *zergling = spawn(MT_ZERGLING, FIXED2_LIT(5, 5), 0);
    CHECK(zergling);
    zergling->sc.flags |= SC_BURROWED;
    ((sc_mission_t *)level.mission)->rng = 42;
    int unburrow_start = leveltime;
    sc_unburrow(zergling);
    const uint32_t unburrow_rng = UINT32_C(953210035);
    CHECK(zergling->sc.script.active && zergling->sc.script.wait == 3 && zergling->core.tics == -1 &&
          ((sc_mission_t *)level.mission)->rng == unburrow_rng);
    int signal_tick = tick_of_frame(unburrow_start, 8);
    uint32_t zergling_id = zergling->id;
    void *unburrow_save = NULL;
    size_t unburrow_size = 0;
    uint32_t unburrow_hash;
    CHECK(G_SaveGameBlob(&unburrow_save, &unburrow_size, "unburrow waitrand", &app, &ai, &hud));
    while (leveltime < signal_tick) step(zergling);
    CHECK(leveltime == signal_tick && zergling->sc.order.kind == SC_ORDER_NONE &&
          zergling->core.state_id == mobjinfo[MT_ZERGLING].spawnstate &&
          ((sc_mission_t *)level.mission)->rng == unburrow_rng);
    unburrow_hash = G_Consistency();
    CHECK(G_LoadGameBlob(unburrow_save, unburrow_size, &app, &ai, &hud));
    free(unburrow_save);
    zergling = P_MobjById(zergling_id);
    CHECK(zergling);
    while (leveltime < signal_tick - 1) step(zergling);
    CHECK(zergling->sc.order.kind == SC_ORDER_UNBURROW);
    step(zergling);
    CHECK(leveltime == signal_tick && zergling->sc.order.kind == SC_ORDER_NONE &&
          zergling->core.state_id == mobjinfo[MT_ZERGLING].spawnstate &&
          ((sc_mission_t *)level.mission)->rng == unburrow_rng && G_Consistency() == unburrow_hash);
    return 0;
}

/* Native CastSpell (animation 7) reaches Psionic Storm's castspell at frame 4
 * for High Templar/Tassadar and frame 7 for Infested Kerrigan. The area then
 * waits seven 24 Hz frames before its first strike. */
static int storm_castscripts(void) {
    static const struct { int type, cast_frame; } casters[] = {
        {MT_HIGH_TEMPLAR, 4}, {MT_TASSADAR, 4}, {MT_INFESTED_KERRIGAN, 7},
    };
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    CHECK(S_Init(root));
    sc_script_play = record;
    for (unsigned i = 0; i < sizeof(casters) / sizeof(*casters); ++i) {
        clear_level();
        level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 1;
        fixed2_t center = FIXED2_LIT(10.5, 10.5);
        mobj_t *caster = spawn(casters[i].type, center, 0);
        mobj_t *victim = spawn(MT_MARINE, fixed2_add(center, (fixed2_t){SC_PIXELS(32), 0}), 1);
        CHECK(caster && victim);
        caster->traits &= ~MF_ATTACK;
        victim->traits &= ~MF_ATTACK;
        sc_start(caster);
        caster->sc.energy = 200 << 8;
        int hp = victim->hp, start = leveltime;
        sound_count = 0;
        CHECK(sc_cast(caster, SC_TECH_PSIONIC_STORM, NULL, center));
        CHECK(sc_cast_pending(caster) && caster->sc.script.active && caster->sc.script.anim == SC_ANIM_CAST);
        CHECK(G_SavedObjectValid(caster) && !P_CanTarget(caster, victim));
        CHECK(caster->sc.energy == (125 << 8) && caster->sc.timers[SC_TIMER_SPELL_COOLDOWN] > 0);
        mobj_t invalid = *caster;
        invalid.sc.script = (sc_script_t){0};
        CHECK(!G_SavedObjectValid(&invalid));
        invalid = *caster;
        invalid.sc.order.time = 2;
        CHECK(!G_SavedObjectValid(&invalid));
        CHECK(victim->hp == hp && sound_count == 0);
        for (int frame = 1; frame < casters[i].cast_frame; ++frame) {
            while (leveltime < tick_of_frame(start, frame)) step_world();
            CHECK(victim->hp == hp && sound_count == 0 && sc_cast_pending(caster) && !caster->attack.target);
        }
        while (leveltime < tick_of_frame(start, casters[i].cast_frame)) step_world();
        CHECK(sound_count == 1 && sounds[0].row == 620 &&
              sounds[0].tick == tick_of_frame(start, casters[i].cast_frame));
        CHECK(sound_actor == caster);
        CHECK(victim->hp == hp && caster->sc.order.kind == SC_ORDER_NONE);
        while (leveltime < tick_of_frame(start, casters[i].cast_frame + 6)) step_world();
        CHECK(victim->hp == hp);
        while (leveltime < tick_of_frame(start, casters[i].cast_frame + 7)) step_world();
        CHECK(victim->hp < hp);
        CHECK(caster->sc.energy >= (125 << 8) && caster->sc.energy < (126 << 8));
    }

    /* No cast starts without energy or research. */
    clear_level();
    mobj_t *failed = spawn(MT_HIGH_TEMPLAR, FIXED2_LIT(8, 8), 0);
    CHECK(failed);
    level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 1;
    failed->sc.energy = 0;
    sound_count = 0;
    CHECK(!sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    CHECK(!failed->sc.script.active && failed->sc.order.kind == SC_ORDER_NONE && sound_count == 0);
    level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 0;
    failed->sc.energy = 200 << 8;
    CHECK(!sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    CHECK(!failed->sc.script.active && failed->sc.order.kind == SC_ORDER_NONE && sound_count == 0);

    level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 1;
    failed->sc.timers[SC_TIMER_STASIS] = 5;
    CHECK(!sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    failed->sc.timers[SC_TIMER_STASIS] = 0;
    failed->sc.flags |= SC_LOADED;
    CHECK(!sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    failed->sc.flags &= ~SC_LOADED;
    CHECK(!failed->sc.script.active && failed->sc.energy == (200 << 8) && !sound_count);

    /* A saved cursor resumes the pending release without repaying energy. */
    failed->sc.energy = 200 << 8;
    fixed2_t center = FIXED2_LIT(8, 8);
    mobj_t *saved_victim = spawn(MT_MARINE, fixed2_add(center, (fixed2_t){SC_PIXELS(32), 0}), 1);
    CHECK(saved_victim);
    int saved_victim_hp = saved_victim->hp;
    int start = leveltime;
    CHECK(sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, center));
    while (leveltime < tick_of_frame(start, 2)) step(failed);
    uint32_t saved_id = failed->id;
    uint32_t saved_victim_id = saved_victim->id;
    uint32_t saved_hash = G_Consistency();
    sc_script_t saved_cursor = failed->sc.script;
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *saved = NULL; size_t saved_length = 0;
    CHECK(saved_cursor.active && G_SaveGameBlob(&saved, &saved_length, "storm", &app, &ai, &hud));
    while (leveltime < tick_of_frame(start, 4)) step_world();
    CHECK(sound_count == 1 && sounds[0].row == 620 && saved_victim->hp == saved_victim_hp);
    while (leveltime < tick_of_frame(start, 11)) step_world();
    CHECK(saved_victim->hp < saved_victim_hp);
    uint32_t cast_hash = G_Consistency();
    P_FreeLevel(&level); P_InitThinkers();
    CHECK(G_DoLoadLevel(map, &level) && P_InitSight());
    CHECK(G_LoadGameBlob(saved, saved_length, &app, &ai, &hud));
    free(saved);
    failed = P_MobjById(saved_id);
    CHECK(failed && !memcmp(&failed->sc.script, &saved_cursor, sizeof(saved_cursor)) &&
          G_Consistency() == saved_hash);
    sound_count = 0;
    while (leveltime < tick_of_frame(start, 11)) step_world();
    saved_victim = P_MobjById(saved_victim_id);
    CHECK(sound_count == 1 && sounds[0].row == 620 &&
          sounds[0].tick == tick_of_frame(start, 4) && saved_victim &&
          saved_victim->hp < saved_victim_hp && G_Consistency() == cast_hash);

    /* Legality is checked again at the actual script event. */
    failed->sc.timers[SC_TIMER_SPELL_COOLDOWN] = 0;
    failed->sc.energy = 200 << 8;
    sound_count = 0;
    start = leveltime;
    CHECK(sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    while (leveltime < tick_of_frame(start, 2)) step_world();
    level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 0;
    while (leveltime < tick_of_frame(start, 11)) step_world();
    CHECK(sound_count == 0 && failed->sc.order.kind == SC_ORDER_NONE);

    /* An explicit interruption during the wind-up cannot emit later. */
    level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 1;
    failed->sc.timers[SC_TIMER_SPELL_COOLDOWN] = 0;
    failed->sc.energy = 200 << 8;
    start = leveltime;
    CHECK(sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    while (leveltime < tick_of_frame(start, 2)) step(failed);
    sc_interrupt(failed);
    while (leveltime < tick_of_frame(start, 4)) step(failed);
    CHECK(sound_count == 0 && failed->sc.order.kind == SC_ORDER_NONE &&
          !failed->sc.script.active);
    failed->sc.timers[SC_TIMER_SPELL_COOLDOWN] = 0;
    failed->sc.energy = 200 << 8;
    sound_count = 0;
    start = leveltime;
    CHECK(sc_cast(failed, SC_TECH_PSIONIC_STORM, NULL, FIXED2_LIT(8, 8)));
    while (leveltime < tick_of_frame(start, 4)) step(failed);
    CHECK(sound_count == 1 && sounds[0].row == 620 &&
          sounds[0].tick == tick_of_frame(start, 4));
    S_Shutdown();
    clear_level();
    return 0;
}

static bool heard_once(int row, int tick) {
    int count = 0;
    for (int i = 0; i < sound_count; ++i) if (sounds[i].row == row) {
        if (sounds[i].tick != tick) return false;
        ++count;
    }
    return count == 1;
}
static void spell_until_frame(int start, int frame) {
    while (leveltime < tick_of_frame(start, frame)) step_world();
}
static bool spell_landed(int tech, const mobj_t *target, int hp) {
    if (tech == SC_TECH_SPAWN_BROODLING || tech == SC_TECH_CONSUME)
        return !target || target->remove || target->hp <= 0;
    if (!target) return false;
    switch (tech) {
    case SC_TECH_LOCKDOWN: return target->sc.timers[SC_TIMER_LOCKDOWN] != 0;
    case SC_TECH_STASIS_FIELD: return target->sc.timers[SC_TIMER_STASIS] != 0;
    case SC_TECH_YAMATO_GUN: return target->hp < hp;
    case SC_TECH_EMP: return !target->sc.energy && !target->sc.shields;
    case SC_TECH_IRRADIATE: return target->sc.timers[SC_TIMER_IRRADIATE] != 0;
    case SC_TECH_PARASITE: return target->sc.parasite != 0;
    case SC_TECH_ENSNARE: return target->sc.timers[SC_TIMER_ENSNARE] != 0;
    case SC_TECH_PLAGUE: return target->sc.timers[SC_TIMER_PLAGUE] != 0;
    case SC_TECH_DARK_SWARM:
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            const mobj_t *mo = (const mobj_t *)th;
            if (th->function == P_MobjThinker && !mo->remove && mo->type_id == MT_DARK_SWARM) return true;
        }
        break;
    }
    return false;
}

/* OpenBW, facing east at 96 pixels. Consume needs a nearby friendly unit. */
static int spell_cast_events(void) {
    static const struct {
        int caster, tech, victim;
        bool targeted;
        int release, impact, launch_row, hit_row;
    } casts[] = {
        {MT_GHOST, SC_TECH_LOCKDOWN, MT_GOLIATH, true, 1, 12, 80, 9},
        {MT_ARBITER, SC_TECH_STASIS_FIELD, MT_MARINE, false, 1, 6, 548, 0},
        {MT_BATTLECRUISER, SC_TECH_YAMATO_GUN, MT_BATTLECRUISER, true, 44, 46, 179, 0},
        {MT_SCIENCE_VESSEL, SC_TECH_EMP, MT_HIGH_TEMPLAR, false, 3, 14, 0, 7},
        {MT_SCIENCE_VESSEL, SC_TECH_IRRADIATE, MT_MARINE, true, 3, 8, 0, 351},
        {MT_QUEEN, SC_TECH_PARASITE, MT_MARINE, true, 3, 11, 0, 921},
        {MT_QUEEN, SC_TECH_SPAWN_BROODLING, MT_MARINE, true, 3, 11, 0, 0},
        {MT_QUEEN, SC_TECH_ENSNARE, MT_MARINE, false, 3, 11, 0, 924},
        {MT_DEFILER, SC_TECH_DARK_SWARM, MT_MARINE, false, 4, 9, 0, 922},
        {MT_DEFILER, SC_TECH_PLAGUE, MT_MARINE, false, 4, 12, 816, 0},
        {MT_DEFILER, SC_TECH_CONSUME, MT_ZERGLING, true, 4, 36, 813, 0},
    };
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    CHECK(S_Init(root));
    sc_script_play = record;
    fixed2_t center = FIXED2_LIT(10, 10);
    for (unsigned i = 0; i < sizeof(casts) / sizeof(*casts); ++i) {
        clear_level();
        int tech = casts[i].tech, start = leveltime;
        bool consume = tech == SC_TECH_CONSUME;
        fixed2_t point = fixed2_add(center, (fixed2_t){SC_PIXELS(consume ? 32 : 96), 0});
        level.upgrades[SC_UPGRADES + tech][0].weapon = 1;
        mobj_t *unit = spawn(casts[i].caster, center, 0);
        mobj_t *target = spawn(casts[i].victim, point, consume ? 0 : 1);
        CHECK(unit && target);
        sc_start(unit);
        sc_start(target);
        unit->traits &= ~MF_ATTACK;
        unit->core.angle = 0;
        target->traits &= ~(MF_ATTACK | MF_MOBILE);
        P_UpdateSight();
        unit->sc.energy = 200 << 8;
        int paid = unit->sc.energy - (sc_techs[tech].energy << 8), hp = target->hp;
        uint32_t id = target->id;
        sound_count = 0;
        CHECK(sc_cast(unit, tech, casts[i].targeted ? target : NULL, point));
        CHECK(sc_cast_pending(unit) && unit->sc.energy == paid);
        if (tech == SC_TECH_LOCKDOWN) {
            mobj_t invalid = *unit;
            invalid.sc.order.target = 0;
            CHECK(!G_SavedObjectValid(&invalid));
        }
        if (tech == SC_TECH_YAMATO_GUN) CHECK(heard_once(178, start));
        spell_until_frame(start, casts[i].release - 1);
        CHECK(sc_cast_pending(unit) && !spell_landed(tech, P_MobjById(id), hp));
        spell_until_frame(start, casts[i].release);
        CHECK(unit->sc.order.kind == SC_ORDER_NONE && unit->sc.energy >= paid);
        int release = tick_of_frame(start, casts[i].release);
        if (tech == SC_TECH_LOCKDOWN) CHECK(heard_once(240, release));
        if (casts[i].launch_row) CHECK(heard_once(casts[i].launch_row, release));
        if (casts[i].impact > casts[i].release) {
            spell_until_frame(start, casts[i].impact - 1);
            CHECK(!spell_landed(tech, P_MobjById(id), hp));
        }
        app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
        void *save = NULL; size_t length = 0;
        uint32_t before = 0;
        if (tech == SC_TECH_EMP) {
            before = G_Consistency();
            CHECK(G_SaveGameBlob(&save, &length, "emp flight", &app, &ai, &hud));
        }
        spell_until_frame(start, casts[i].impact);
        CHECK(spell_landed(tech, P_MobjById(id), hp));
        if (casts[i].hit_row) CHECK(heard_once(casts[i].hit_row, tick_of_frame(start, casts[i].impact)));
        if (save) {
            uint32_t after = G_Consistency();
            CHECK(G_LoadGameBlob(save, length, &app, &ai, &hud));
            free(save);
            CHECK(G_Consistency() == before && !spell_landed(tech, P_MobjById(id), hp));
            sound_count = 0;
            spell_until_frame(start, casts[i].impact);
            CHECK(G_Consistency() == after && spell_landed(tech, P_MobjById(id), hp));
            CHECK(heard_once(casts[i].hit_row, tick_of_frame(start, casts[i].impact)));
        }
    }

    /* A unit removed while Irradiate waits must not produce an impact cue. */
    clear_level();
    mobj_t *vessel = spawn(MT_SCIENCE_VESSEL, center, 0);
    mobj_t *victim = spawn(MT_MARINE, fixed2_add(center, (fixed2_t){SC_PIXELS(96), 0}), 1);
    CHECK(vessel && victim);
    sc_start(vessel);
    vessel->sc.energy = 200 << 8;
    sound_count = 0;
    int start = leveltime;
    uint32_t id = victim->id;
    level.upgrades[SC_UPGRADES + SC_TECH_IRRADIATE][0].weapon = 1;
    P_UpdateSight();
    CHECK(sc_cast(vessel, SC_TECH_IRRADIATE, victim, fixed3_xy(victim->core.position)));
    spell_until_frame(start, 4);
    P_RemoveMobj(victim);
    spell_until_frame(start, 8);
    CHECK(!P_MobjById(id) && vessel->sc.order.kind == SC_ORDER_NONE);
    for (int i = 0; i < sound_count; ++i) CHECK(sounds[i].row != 351);
    S_Shutdown();
    clear_level();
    return 0;
}

/* A worker swing (the compiled harvest states) ends where its script's opcode 42 is. That
 * opcode is gotorepeatattk, as PyMS and OpenBW name it (engframe is 43); the SCV, Drone and
 * Probe attack scripts all end their blow with it, then ignorerest, and none uses engframe. */
static bool saw_engframe;
static void find_engframe(void *ctx, unsigned pc, unsigned op, const uint8_t *arg, unsigned len) {
    (void)ctx; (void)pc; (void)arg; (void)len;
    if (op == 43) saw_engframe = true;
}
static int worker_swings(void) {
    CHECK(!strcmp(sc_iscript_op_name(42), "gotorepeatattk") && !strcmp(sc_iscript_op_name(43), "engframe"));
    const blob_t bin = *sc_iscript_bin();
    static const struct { int type, waits; } workers[] = {{MT_SCV, 3}, {MT_DRONE, 1}, {MT_PROBE, 1}};
    for (unsigned i = 0; i < sizeof(workers) / sizeof(*workers); ++i) {
        int type = workers[i].type, script = sc_unit_script[type - 1];
        CHECK(script >= 0);
        /* The script: the first path of the repeating attack runs to gotorepeatattk after
         * the waits counted, then ignorerest; engframe is nowhere in it. */
        unsigned start = sc_iscript_animation(&bin, (unsigned)script, 5);
        CHECK(start);
        uint8_t *seen = calloc(bin.size, 1);
        CHECK(seen);
        saw_engframe = false;
        CHECK(sc_iscript_walk(&bin, start, seen, find_engframe, NULL));
        free(seen);
        CHECK(!saw_engframe);
        sc_script_t c;
        event_count = 0; frame_now = 0;
        sc_script_start(&bin, &c, (unsigned)script, 5, &host);
        for (frame_now = 1; frame_now < 30 && c.active; ++frame_now) sc_script_frame(&bin, &c, &host);
        int repeat_frame = -1;
        for (int k = 0; k < event_count; ++k) {
            if (events[k].value == 42 && events[k].kind == 'o' && repeat_frame < 0) repeat_frame = events[k].frame;
            if (events[k].value == 43 && events[k].kind == 'o') return 1;
        }
        CHECK(repeat_frame == workers[i].waits);
        /* The compiled swing: one state per wait before that opcode, then back to the idle state. */
        const mobjtype_t *info = P_ActorType((uint16_t)type);
        int head = info->harvest.state_id, idle = 1 + (type - 1) * 2, count = 0;
        CHECK(head > 0 && head < SC_STATES && states[head].group == 6);
        for (int s = head; s != idle && count <= 8; s = states[s].nextstate) {
            CHECK(s > 0 && s < SC_STATES && states[s].group == 6 && states[s].tics >= 1);
            ++count;
        }
        CHECK(count == workers[i].waits);
    }
    return 0;
}

/* A Mutalisk's Glave Wurm: row 91 when it bounces, 93 when the last hit lands. */
static int missile_sounds(void) {
    sc_script_play = record;
    clear_level();
    mobj_t *muta = spawn(MT_MUTALISK, FIXED2_LIT(5, 5), 0), *a = spawn(MT_MARINE, FIXED2_LIT(7, 5), 1),
           *b = spawn(MT_MARINE, FIXED2_LIT(8, 5), 1);
    CHECK(muta && a && b); P_UpdateSight();
    uint32_t id = level.next_mobj_id + 1;
    CHECK(sc_projectile_fire(muta, &muta->info->attack, a));
    mobj_t *shot = P_MobjById(id);
    CHECK(shot && !shot->sc.projectile.missed);
    sound_count = 0;
    int bounce_tick = 0, last_tick = 0;
    for (int t = 0; t < RTS_TICRATE * 8 && !shot->remove; ++t) {
        int phase = shot->missile.phase;
        step(shot);
        if (!bounce_tick && phase == 0 && shot->missile.phase == 1) bounce_tick = leveltime;
        if (!last_tick && shot->sc.projectile.weapon < 0) last_tick = leveltime;
    }
    CHECK(shot->remove && bounce_tick && last_tick > bounce_tick && sound_count == 2);
    CHECK(sounds[0].row == 91 && sounds[0].tick == bounce_tick && sounds[1].row == 93 && sounds[1].tick == last_tick);
    /* One target and no bounce: only the Death sound, on the tick the shot starts dying. */
    clear_level();
    muta = spawn(MT_MUTALISK, FIXED2_LIT(5, 5), 0); a = spawn(MT_MARINE, FIXED2_LIT(7, 5), 1);
    CHECK(muta && a); P_UpdateSight();
    id = level.next_mobj_id + 1;
    CHECK(sc_projectile_fire(muta, &muta->info->attack, a));
    shot = P_MobjById(id); CHECK(shot);
    sound_count = 0; last_tick = 0;
    for (int t = 0; t < RTS_TICRATE * 8 && !shot->remove; ++t) {
        step(shot);
        if (!last_tick && shot->sc.projectile.weapon < 0) last_tick = leveltime;
    }
    CHECK(sound_count == 1 && sounds[0].row == 93 && sounds[0].tick == last_tick);
    return 0;
}

/* The cursor survives a save in mid-wait and hashes with the game; a save with a
 * malformed cursor is refused. The header and record layouts are g_save.c's. */
typedef struct {
    char magic[8];
    uint32_t version, header_size, object_size, body_size, checksum, signature;
    saveinfo_t info;
    int width, height, time, speed, vents, objects;
    bool paused;
    fvec2_t camera;
    daylight_t daylight;
    int resources[8][RTS_MAX_RESOURCES];
    uint8_t random;
    uint32_t vision[8], next_id, next_order;
    uint16_t income_scale[8];
    uint8_t upgrades[sizeof(level.upgrades)];
    outcome_t outcome;
    uint8_t sides, foes;
    sidestats_t side_stats[8];
    size_t extra_size;
    AiContext ai;
    hudtext_t hud;
} save_header_t;
typedef struct {
    mobj_t object;
    uint32_t target, attack, base;
    bool production, removed;
    production_t queue;
} saved_mobj_t;
static uint32_t checksum(const void *data, size_t length) {
    const uint8_t *bytes = data;
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * UINT32_C(16777619);
    return hash;
}
/* Whether a save whose mobj id has script cursor bad still loads. */
static bool loads_with_cursor(const void *data, size_t length, uint32_t id, sc_script_t bad) {
    uint8_t *copy = malloc(length);
    if (!copy) return false;
    memcpy(copy, data, length);
    save_header_t *header = (save_header_t *)copy;
    size_t at = sizeof(*header) + (size_t)header->width * header->height * 5 +
                (size_t)header->vents * sizeof(resourcevent_t);
    bool patched = false;
    for (int i = 0; i < header->objects; ++i) {
        saved_mobj_t record;
        memcpy(&record, copy + at + (size_t)i * sizeof(record), sizeof(record));
        if (record.object.id != id) continue;
        record.object.sc.script = bad;
        memcpy(copy + at + (size_t)i * sizeof(record), &record, sizeof(record));
        patched = true;
    }
    header->checksum = 0;
    header->checksum = checksum(header, sizeof(*header)) ^ checksum(copy + sizeof(*header), header->body_size);
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    bool loaded = patched && G_LoadGameBlob(copy, length, &app, &ai, &hud);
    free(copy);
    return loaded;
}

/* Reload on the frame between the threshold check and SpecialState1.
 * Use a real map and graphics cache so the restored state must resolve. */
static int morph_save(void) {
    clear_level();
    ivec2_t cell = {8, 8};
    mobj_t *pool = spawn(MT_SPAWNING_POOL, P_BuildingPosition(MT_SPAWNING_POOL, cell), 0);
    const int *art = sc_construction_site_states[MT_SPAWNING_POOL - 1];
    CHECK(pool && art[0] && art[1]);
    pool->production = calloc(1, sizeof(*pool->production));
    CHECK(pool->production);
    *pool->production = (production_t){.actor_id = MT_SPAWNING_POOL, .product_type = MT_SPAWNING_POOL,
        .product_class = RTS_PRODUCT_BUILDING, .queue_count = 1, .placed = true,
        .cell = cell, .time_ms = 50000, .time_left_ms = (898 * 1000 + 23) / 24};
    pool->sc.construction = (sc_construction_t){.worker_hp = 17, .frames = 898};
    pool->hp = 244;
    CHECK(P_SetMobjState(pool, art[0]));
    P_SyncBuildingBlocking();
    uint32_t id = pool->id, hash = G_Consistency();
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *save = NULL; size_t length = 0;
    CHECK(G_SaveGameBlob(&save, &length, "morph", &app, &ai, &hud));
    uint32_t advanced = 0;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            CHECK(G_LoadGameBlob(save, length, &app, &ai, &hud));
            pool = P_MobjById(id);
            CHECK(pool && pool->core.state_id == art[0] && G_Consistency() == hash);
        }
        for (int i = 0; i < 2 && pool->sc.construction.frames == 898; ++i) {
            step(pool);
            G_ProductionTicker(RTS_TICK_MS);
        }
        CHECK(pool->sc.construction.frames == 897 && pool->core.state_id == art[1]);
        if (pass) CHECK(G_Consistency() == advanced);
        else advanced = G_Consistency();
    }
    free(save);
    return 0;
}

static int saves(void) {
    clear_level();
    sc_script_play = record;
    int hall = MT_COMMAND_CENTER - 1;
    mobj_t *cc = spawn(MT_COMMAND_CENTER, P_BuildingPosition(MT_COMMAND_CENTER, (ivec2_t){8, 8}), 0);
    CHECK(cc); P_SyncBuildingBlocking();
    uint32_t idle_hash = G_Consistency();
    int start = leveltime;
    sc_script_begin(cc, sc_unit_script[hall], SC_ANIM_LANDING);
    CHECK(cc->sc.script.active && cc->sc.script.wait && G_Consistency() != idle_hash);
    sound_count = 0;
    while (leveltime < tick_of_frame(start, 9)) step(cc);
    CHECK(cc->sc.script.active && sound_count == 0);
    sc_script_t cursor = cc->sc.script;
    uint32_t id = cc->id, hash = G_Consistency();
    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *saved = NULL; size_t length = 0;
    CHECK(G_SaveGameBlob(&saved, &length, "script", &app, &ai, &hud));
    CHECK(loads_with_cursor(saved, length, id, cursor));
    CHECK(!loads_with_cursor(saved, length, id, (sc_script_t){.pc = cursor.pc, .active = 2}));
    CHECK(!loads_with_cursor(saved, length, id, (sc_script_t){.pc = cursor.pc, .anim = 99, .active = 1}));
    CHECK(!loads_with_cursor(saved, length, id, (sc_script_t){.pc = 0, .active = 1}));
    CHECK(!loads_with_cursor(saved, length, id, (sc_script_t){.pc = 5}));
    sc_script_t malformed = cursor;
    malformed.wait = UINT16_MAX;
    CHECK(!loads_with_cursor(saved, length, id, malformed));
    if (sc_iscript_bin()->size <= UINT16_MAX) {
        malformed = cursor;
        malformed.pc = (uint16_t)sc_iscript_bin()->size;
        CHECK(!loads_with_cursor(saved, length, id, malformed));
        malformed = cursor;
        malformed.ret = (uint16_t)sc_iscript_bin()->size;
        CHECK(!loads_with_cursor(saved, length, id, malformed));
    }
    P_FreeLevel(&level); P_InitThinkers();
    CHECK(G_DoLoadLevel(map, &level) && P_InitSight());
    CHECK(G_LoadGameBlob(saved, length, &app, &ai, &hud));
    free(saved);
    cc = P_MobjById(id);
    CHECK(cc && !memcmp(&cc->sc.script, &cursor, sizeof(cursor)) && G_Consistency() == hash);
    sound_count = 0;
    while (leveltime < tick_of_frame(start, 18) - 1) step(cc);
    CHECK(sound_count == 0);
    step(cc);
    CHECK(sound_count == 1 && sounds[0].row == 472 && sounds[0].tick == tick_of_frame(start, 18));
    return 0;
}

static int signal_saves(void) {
    clear_level();
    sc_script_play = record;
    /* Native left-facing door row 205 reaches sigorder 1 at script frame 18. */
    mobj_t *door = spawn(206, FIXED2_LIT(5, 5), 0);
    CHECK(door);
    sc_door_init(door, false);
    CHECK(sc_door_order(door, true));
    uint32_t id = door->id;
    int signal_tick = tick_of_frame(leveltime, 18);
    while (leveltime < signal_tick - 1) step(door);
    CHECK(door->sc.script.active && !door->sc.order.time && !(door->traits & MF_NOBLOCKMAP));

    app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
    void *before = NULL, *latched = NULL;
    size_t before_size = 0, latched_size = 0;
    CHECK(G_SaveGameBlob(&before, &before_size, "door before signal", &app, &ai, &hud));
    step(door);
    CHECK(leveltime == signal_tick && !door->sc.script.active && door->sc.order.time == 1 &&
          !(door->traits & MF_NOBLOCKMAP));
    uint32_t latched_hash = G_Consistency();
    CHECK(G_SaveGameBlob(&latched, &latched_size, "door after signal", &app, &ai, &hud));
    while (door->sc.order.kind) step(door);
    CHECK(door->traits & MF_NOBLOCKMAP);
    uint32_t completed_hash = G_Consistency();
    CHECK(G_LoadGameBlob(before, before_size, &app, &ai, &hud));
    free(before);
    door = P_MobjById(id);
    CHECK(door);
    step(door);
    CHECK(G_Consistency() == latched_hash);
    CHECK(G_LoadGameBlob(latched, latched_size, &app, &ai, &hud));
    free(latched);
    door = P_MobjById(id);
    CHECK(door && G_Consistency() == latched_hash);
    while (door->sc.order.kind) step(door);
    CHECK(G_Consistency() == completed_hash);

    clear_level();
    mobj_t *zergling = spawn(MT_ZERGLING, FIXED2_LIT(5, 5), 0);
    CHECK(zergling);
    id = zergling->id;
    sound_count = 0;
    sc_burrow(zergling);
    CHECK(zergling->sc.script.active && !(zergling->sc.flags & SC_BURROWED));
    int dispatch_sounds = sound_count;
    before = NULL;
    CHECK(G_SaveGameBlob(&before, &before_size, "burrow dispatch", &app, &ai, &hud));
    int limit = leveltime + RTS_TICRATE * 2;
    while (leveltime < limit && zergling->sc.order.kind == SC_ORDER_BURROW) step(zergling);
    CHECK(zergling->sc.flags & SC_BURROWED);
    int completed_tick = leveltime;
    int completed_sounds = sound_count;
    completed_hash = G_Consistency();

    CHECK(G_LoadGameBlob(before, before_size, &app, &ai, &hud));
    free(before);
    zergling = P_MobjById(id);
    CHECK(zergling);
    sound_count = dispatch_sounds;
    while (leveltime < completed_tick - 1) step(zergling);
    CHECK(zergling->sc.order.kind == SC_ORDER_BURROW && !(zergling->sc.flags & SC_BURROWED));
    step(zergling);
    CHECK((zergling->sc.flags & SC_BURROWED) && sound_count == completed_sounds &&
          G_Consistency() == completed_hash);

    return 0;
}

/* The IScript fields w_assets.c compiles into a state rather than executing:
 * waitrand's roll, setfldirect's facing and setflipstate's flip. */
static int compiled_fields(void) {
    int rolls = 0, dirs = 0, flips = 0;
    for (int s = 0; s < SC_STATES; ++s) {
        if (states[s].action == A_WaitRand || states[s].action == A_WaitRandAction) ++rolls;
        if (states[s].dir1) ++dirs;
        if (states[s].flip) ++flips;
    }
    CHECK(rolls > 0 && dirs > 0 && flips > 0);
    /* ScourgeInit's `waitrand 1 5` (iscript.txt:31) counts native frames.
     * An idle wait keeps the group's own action to look for a target. */
    const state_t *scourge = &states[1 + (MT_SCOURGE - 1) * 2];
    CHECK(scourge->tics == 1 && scourge->wait_min == 1 && scourge->wait_max == 5);
    CHECK(scourge->group == SC_GROUP_IDLE && scourge->action == A_WaitRandAction);
    int death_cues=0;
    for(int type=1;type<=SC_TYPES;type++) {
        uint16_t rows[MAXSFXLINKS];
        int n=sc_iscript_sounds(sc_iscript_bin(),(unsigned)sc_unit_script[type-1],
                                SC_ANIM_DEATH,rows,MAXSFXLINKS);
        if(n>0) { ++death_cues; CHECK(sc_unit_death_has_script_cue(type)); }
    }
    CHECK(death_cues==180);
    return 0;
}

int main(int argc, char **argv) {
    CHECK(SDL_Init(SDL_INIT_TIMER) == 0);
    if (synthetic()) return 1;
    G_InitGame(); P_InitThinkers();
    CHECK(G_DoLoadLevel(map, &level) && P_InitSight());
    /* A headless game needs the same charge, overlay and bullet scripts
     * before any sprite sheets or visual states have been compiled. */
    CHECK(sc_iscript_load(root));
    CHECK(sc_yamato_cast_child_script == 314 && sc_fire_overlay_script == 312 &&
          sc_weapon_script[32] == 240 && sc_weapon_script[60] == 296);
    if (argc == 2 && !strcmp(argv[1], "--headless-spells")) {
        if (storm_castscripts() || spell_cast_events()) return 1;
        puts("PASS: headless spell scripts, impacts and save continuation");
        return 0;
    }
    CHECK(sc_fixture_load_states(root));
    if (compiled_fields()) return 1;
    if (argc == 2 && !strcmp(argv[1], "--audio-inventory")) return audio_inventory();
    if (opening_sounds() || delayed_attack_sound() || real_scripts() || storm_castscripts() || spell_cast_events() ||
        missile_sounds() || worker_swings() || morph_save() || saves() || signal_saves()) return 1;
    puts("PASS: IScript timing, branches, random draws, sounds and cursor saves");
    return 0;
}
