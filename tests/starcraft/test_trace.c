/* Test-only event capture. See docs/SC_TRACES.md for inputs and units. */
#include "t_local.h"
#include "sc_local.h"
#include "sc_fixture.h"
#include "../trace.h"

static const char *root = "data/STARCRAFT";
static const char *map = "data/STARCRAFT/install/campaign/terran/terran01/staredit/scenario.chk";
static const char *reference = "tests/starcraft/traces/openbw.tsv";
static const fixed2_t origin = { SC_PIXELS(736), SC_PIXELS(800) };

#define REQUIRE(c) do { if (!(c)) { fprintf(stderr, "trace setup failed: %s\n", #c); return false; } } while (0)

static uint32_t draw(void *ctx, int source) {
    trace_sample_t *sample = ctx;
    uint32_t value = sc_random();
    sample->rng_source = source;
    sample->rng_value = value;
    return value;
}

static void opcode(void *ctx, int op, const int *arg, int count) {
    trace_sample_t *sample = ctx;
    if (count && op == 0) sample->pose = arg[0];
    if (count && op == 36) sample->order = arg[0];
}

static void cue(void *ctx, int sound) {
    trace_sample_t *sample = ctx;
    sample->sound = sound;
}

static bool write_frame(FILE *out, trace_sample_t *sample, const mobj_t *actor) {
    sample->tick = leveltime;
    sample->pc = actor->sc.script.pc;
    sample->wait = actor->sc.script.wait;
    sample->x = (actor->core.position.x - origin.x) / SC_PIXELS(1);
    sample->y = (actor->core.position.y - origin.y) / SC_PIXELS(1);
    sample->hash = G_Consistency();
    return trace_write_sample(out, sample);
}

/* Isolate the native interpreter with its normal LCG and a recording host. */
static bool unburrow(FILE *out) {
    sc_fixture_reset_level(42);
    mobj_t *ling = sc_fixture_spawn_player(MT_ZERGLING, origin, 0, false);
    REQUIRE(ling);
    trace_sample_t sample = {.case_id = 1, .script = sc_unit_script[MT_ZERGLING - 1],
                             .animation = SC_ANIM_UNBURROW};
    sc_script_host_t host = {draw, opcode, NULL, cue, &sample};
    REQUIRE(sc_script_start(sc_iscript_bin(), &ling->sc.script, (unsigned)sample.script, SC_ANIM_UNBURROW, &host));
    REQUIRE(write_frame(out, &sample, ling));
    for (int frame = 1; frame <= 8; ++frame) {
        sample.frame = frame;
        leveltime = sc_fixture_native_frame(0, frame);
        sample.rng_source = sample.rng_value = sample.sound = sample.order = 0;
        sc_script_frame(sc_iscript_bin(), &ling->sc.script, &host);
        REQUIRE(write_frame(out, &sample, ling));
    }
    return true;
}

static int sound_row;
static void record_sound(const mobj_t *actor, int row) {
    (void)actor;
    sound_row = row;
}

/* Exercise simulation from the cast through the first pulse, including the
 * engine ticks with no native frame. Checkpoint before release on replay. */
static bool storm(FILE *out, bool reload) {
    sc_fixture_reset_level(42);
    level.upgrades[SC_UPGRADES + SC_TECH_PSIONIC_STORM][0].weapon = 1;
    mobj_t *caster = sc_fixture_spawn_player(MT_HIGH_TEMPLAR, origin, 0, true);
    fixed2_t at = {origin.x + SC_PIXELS(96), origin.y};
    mobj_t *target = sc_fixture_spawn_player(MT_BATTLECRUISER, at, 1, true);
    REQUIRE(caster && target);
    caster->traits &= ~MF_ATTACK;
    caster->core.angle = 0;
    target->traits &= ~(MF_ATTACK | MF_MOBILE);
    sc_fixture_update_visibility();
    caster->sc.energy = 200 << 8;
    sound_row = 0;
    REQUIRE(sc_cast(caster, SC_TECH_PSIONIC_STORM, NULL, at));
    int hp = target->hp;
    for (int tick = 0; tick <= sc_fixture_native_frame(0, 11); ++tick) {
        if (tick) sc_fixture_step_world();
        trace_sample_t sample = {.case_id = 2, .frame = SC_FRAME_AT(leveltime),
            .script = sc_unit_script[MT_HIGH_TEMPLAR - 1], .animation = caster->sc.script.anim,
            .pose = caster->core.frame, .order = caster->sc.order.kind, .sound = sound_row,
            .damage = hp - target->hp};
        REQUIRE(write_frame(out, &sample, caster));
        hp = target->hp;
        sound_row = 0;
        if (reload && tick == sc_fixture_native_frame(0, 2)) {
            app_t app = {0}; AiContext ai = {0}; hudtext_t hud = {0};
            const uint32_t ids[] = {caster->id, target->id};
            void *blob = NULL;
            size_t length = 0;
            REQUIRE(G_SaveGameBlob(&blob, &length, "trace", &app, &ai, &hud));
            bool ok = sc_fixture_checkpoint_load(blob, length, &app, &ai, &hud,
                                                  (uint32_t)sample.hash, ids, 2);
            free(blob);
            REQUIRE(ok);
            caster = P_MobjById(ids[0]);
            target = P_MobjById(ids[1]);
        }
    }
    return true;
}

static bool grenade(FILE *out) {
    sc_fixture_reset_level(42);
    mobj_t *source = sc_fixture_spawn_player(MT_VULTURE, origin, 0, true);
    fixed2_t at = {origin.x + SC_PIXELS(128), origin.y};
    mobj_t *target = sc_fixture_spawn_player(MT_MARINE, at, 1, true);
    REQUIRE(source && target);
    source->core.angle = 0;
    source->attack.target = target;
    sc_fixture_update_visibility();
    uint32_t id = level.next_mobj_id + 1;
    sound_row = 0;
    REQUIRE(sc_projectile_fire(source, &source->info->attack, target));
    mobj_t *shot = P_MobjById(id);
    REQUIRE(shot && !shot->sc.projectile.missed);
    int script = sc_weapon_script[shot->sc.projectile.weapon], hp = target->hp;
    gameinfo->mobj_ticker(shot); /* First visit is on the launch tick. */
    for (int frame = 0; frame <= 9; ++frame) {
        while (leveltime < sc_fixture_native_frame(0, frame)) sc_fixture_tick_mobj(shot);
        trace_sample_t sample = {.case_id = 3, .frame = frame, .script = script,
            .animation = shot->sc.script.anim, .pose = shot->core.frame,
            .sound = sound_row, .damage = hp - target->hp, .order = shot->sc.order.kind};
        REQUIRE(write_frame(out, &sample, shot));
        hp = target->hp;
        sound_row = 0;
    }
    return true;
}

static bool capture(FILE *out, bool reload) {
    REQUIRE(trace_write_header(out, "open-rts classic StarCraft, seed 42, see docs/SC_TRACES.md"));
    REQUIRE(unburrow(out) && storm(out, reload) && grenade(out));
    return fflush(out) == 0;
}

static bool compare_files(const char *left, const char *right) {
    FILE *a = fopen(left, "rb"), *b = fopen(right, "rb");
    if (!a) perror(left);
    if (!b) perror(right);
    bool ok = a && b && trace_compare(a, b, stderr);
    if (a) fclose(a);
    if (b) fclose(b);
    return ok;
}

static bool run(const char *output) {
    REQUIRE(SDL_setenv("SDL_AUDIODRIVER", "dummy", 1) == 0);
    REQUIRE(SDL_Init(SDL_INIT_TIMER) == 0);
    G_InitGame();
    P_InitThinkers();
    REQUIRE(G_DoLoadLevel(map, &level) && P_InitSight() && sc_iscript_load(root) && S_Init(root));
    sc_script_play = record_sound;
    FILE *actual = output ? fopen(output, "wbx") : tmpfile();
    if (!actual) { perror(output ? output : "tmpfile"); return false; }
    bool ok = capture(actual, false);
    if (ok && !output) {
        FILE *expected = fopen(reference, "rb");
        if (!expected) perror(reference);
        rewind(actual);
        ok = expected && trace_compare(expected, actual, stderr);
        if (expected) fclose(expected);
        if (ok) {
            FILE *replay = tmpfile();
            P_FreeThinkers();
            P_FreeLevel(&level);
            P_InitThinkers();
            ok = replay && G_DoLoadLevel(map, &level) && P_InitSight() && capture(replay, true);
            if (ok) {
                rewind(actual);
                rewind(replay);
                ok = trace_compare(actual, replay, stderr);
            }
            if (replay) fclose(replay);
        }
    }
    S_Shutdown();
    return fclose(actual) == 0 && ok;
}

int main(int argc, char **argv) {
    bool ok;
    if (argc == 1) ok = run(NULL);
    else if (argc == 3 && !strcmp(argv[1], "--record")) ok = run(argv[2]);
    else if (argc == 4 && !strcmp(argv[1], "--compare")) ok = compare_files(argv[2], argv[3]);
    else {
        fprintf(stderr, "Usage: %s [--record NEW.tsv | --compare EXPECTED.tsv ACTUAL.tsv]\n", argv[0]);
        return 2;
    }
    if (ok) puts("PASS: StarCraft headless trace");
    return ok ? 0 : 1;
}
