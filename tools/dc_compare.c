/* headless observations only. Keep the synthetic media clock out of the game. */
#include "engine.h"
#include "dark-colony.h"
#include "dc_local.h"
#include "i_platform.h"
#include "info.h"
#include "../interface/movie/avi.h"
#include <inttypes.h>

enum { VIDEO_HZ = 15, PCM_HZ = 22050 };

typedef struct {
    uint64_t now;
    uint64_t frames;
    uint64_t samples;
    uint64_t clock_error;
    uint64_t audio_error;
    uint64_t audio_length;
    uint64_t pictures;
    uint32_t source_hash;
    uint32_t output_hash;
    bool     invalid;
} Capture;

static uint64_t stamp(void *data)                                                              {
    return ((Capture *)data)->now;
}

static void     delay(void *data, uint32_t ms)                                                 {
    ((Capture *)data)->now += (uint64_t)ms * 1000;
}

static bool     poll(void *data, RtsEvent *event)                                              {
    (void)data;
    (void)event;
    return false;
}

static void     audio(void *data, const RtsAudio *block)                                       {
    Capture *c = data;
    if (block->sample_rate != PCM_HZ || !block->samples) {
        c->invalid = true;
    }
    if (!block->samples || block->frames % 2) {
        c->invalid = true;
        return;
    }
    for (size_t i = 0; i < block->frames * 2; i += 4) {
        const int16_t *p = block->samples + i;
        if (p[0] != p[1] || p[0] != p[2] || p[0] != p[3] || p[0] % 256) {
            c->invalid = true;
        }
        c->output_hash = c->output_hash * 31 + (uint8_t)(128 + p[0] / 256);
    }
    c->samples += block->frames;
}

static void     video(void *data, const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t pitch) {
    Capture *c = data;
    if (w != 320 || h != 180 || !rgba || pitch < 4 * w) {
        c->invalid = true;
    }
    uint64_t elapsed = c->now - 1000000;
    uint64_t due     = c->frames * 1000000 / VIDEO_HZ;
    uint64_t error   = elapsed > due ? elapsed - due : due - elapsed;
    if (error > c->clock_error) {
        c->clock_error = error;
    }
    ++c->frames;
    uint64_t expected = c->frames * PCM_HZ / VIDEO_HZ;
    if (expected > c->audio_length) {
        expected = c->audio_length;
    }
    uint64_t delta = c->samples > expected ? c->samples - expected : expected - c->samples;
    if (delta > c->audio_error) {
        c->audio_error = delta;
    }
}

static int      probe(Capture *c, const char *path)                                            {
    *c = (Capture){.now = 1000000};
    const char *ext = strrchr(path, '.');
    bool        ok  = false;
    if (ext && !SDL_strcasecmp(ext, ".wav")) {
        sfxsample_t *sample = I_LoadSample(path);
        ok = sample != NULL;
        I_FreeSample(sample);
    } else {
        // measure against the actual PCM. Some dubs end early or continue over the last still.
        avi_codec_t  codec;
        avi_t       *avi = AVI_Open(path, &codec);
        avi_packet_t packet;
        do {
            const uint8_t *data;
            size_t         size;
            packet = AVI_Next(avi, &data, &size);
            if (packet == AVI_VIDEO) {
                ++c->pictures;
            } else if (packet == AVI_AUDIO) {
                c->audio_length += size * 2;
                for (size_t i = 0; i < size; ++i) {
                    c->source_hash = c->source_hash * 31 + data[i];
                }
            }
        } while (packet == AVI_VIDEO || packet == AVI_AUDIO);
        AVI_Close(avi);
        app_t app = {0};
        ok = packet == AVI_END && I_PlayMovie(&app, path, 100) == 1 && c->frames && c->samples && !c->invalid;
        ok = ok && c->frames == c->pictures && c->samples == c->audio_length && c->source_hash == c->output_hash && !c->audio_error && c->clock_error <= 1000;
    }
    printf("%s\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\n", ok ? "ok" : "failed", c->frames, c->samples, c->clock_error, c->audio_error, path);
    return !ok;
}

static bool     emit(FILE *reference, const char *line)                                        {
    if (!reference) {
        return fputs(line, stdout) >= 0;
    }
    char expected[512] = {0};
    if (!fgets(expected, sizeof(expected), reference) || strcmp(line, expected)) {
        fprintf(stderr, "first difference at %d\nexpected %sactual %s", leveltime, feof(reference) ? "end of trace\n" : expected, line);
        return false;
    }
    return true;
}

/* output canonical integer fields. No addresses, graphics state or wall time. */
static bool     snapshot(FILE *reference)                                                      {
    char line[512];
    snprintf(line, sizeof(line), "tick %d %u %u %u %08x\n", leveltime, level.random_index, level.daylight.phase, G_LevelOutcome(), G_Consistency());
    if (!emit(reference, line)) {
        return false;
    }
    for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
        snprintf(line, sizeof(line), "team %d %d %d %d\n", i, level.player_resources[i][0], G_SideStats(i)->kills, G_SideStats(i)->losses);
        if (!emit(reference, line)) {
            return false;
        }
    }
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *u = (const mobj_t *)th;
        if (th->function != P_MobjThinker || u->remove) {
            continue;
        }
        snprintf(line, sizeof(line), "actor %u %u %u %d %d %d %u %d %d %d %u %u\n", u->id, u->team, u->native_type_id, u->core.position.x, u->core.position.y, u->core.position.z, u->core.angle, u->hp, u->core.state_id, u->core.state_frame, u->attack.target ? u->attack.target->id : 0, u->ability_charge);
        if (!emit(reference, line)) {
            return false;
        }
    }
    return true;
}

// include hidden rows and rotting actors. Unlike the gameplay trace,
// a missing picture and a valid picture with no layers are distinct.
static bool frames(FILE *reference, int turn, const spritecache_t *cache) {
    char line[256];
    snprintf(line, sizeof(line), "tick %d %u\n", turn, level.random_index);
    if (!emit(reference, line)) {
        return false;
    }
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || DC_IsEffect(unit)) {
            continue;
        }
        int                   id    = unit->core.sprite_id;
        int                   index = unit->core.frame;
        const char           *stem  = id >= 0 && id < gameinfo->sprite_count ? gameinfo->sprnames[id] : NULL;
        const spritesheet_t  *sheet = R_StateSprite(cache, gameinfo, id, unit->core.sprite_name);
        const spriteframe_t  *frame = sheet && index >= 0 && index < sheet->spritedef.numframes ? &sheet->spritedef.spriteframes[index] : NULL;
        const dc_animation_t *anim  = &unit->anim;
        int                   row   = sheet ? index - sheet->numimages : -1;
        int                   dir   = frame && frame->directions && frame->rotations > 0 ? angle_to_direction(gameinfo->draw_angle(unit), frame->rotations, ANG90, false) : -1;
        snprintf(line, sizeof(line), "pose %u %u %u %d %d %d %d %u %s %d %d %s %u %u %u %u %d\n", unit->id, unit->team, unit->native_type_id,
                 unit->core.position.x / DC_NATIVE_SCALE, unit->core.position.y / DC_NATIVE_SCALE, unit->core.position.z / DC_NATIVE_SCALE, unit->hp, unit->core.angle >> 24,
                 stem ? stem : "-", row, dir, frame && frame->frame_name[0] ? frame->frame_name : "-", anim->sequence, anim->frame, anim->timer, anim->mode, P_MobjIsHidden(unit));
        if (!emit(reference, line)) {
            return false;
        }
        const spritelayer_t *parts = dir < 0 ? NULL : frame->directions[dir].layers;
        for (const spritelayer_t *part = parts; part && *part->sprite_name; ++part) {
            snprintf(line, sizeof(line), "layer %s %u %d %d %u %u %u %u\n", part->sprite_name, part->cell, part->offset.x, part->offset.y, part->remap, part->intensity, part->layer, part->flags);
            if (!emit(reference, line)) {
                return false;
            }
        }
    }
    return true;
}

/* compare no-input openings on the native clock. IDs are local to
 * each run. Pair initial actors by owner, type and 8.8 coordinates. */
static bool timeline(FILE *reference, int turn, bool detail)              {
    char line[256];
    snprintf(line, sizeof(line), "tick %d %d %d\n", turn, level.daylight.tics, level.daylight.phase);
    if (!emit(reference, line)) {
        return false;
    }
    if (detail) {
        snprintf(line, sizeof(line), "world %u %u %08x\n", level.random_index, G_LevelOutcome(), G_Consistency());
        if (!emit(reference, line)) {
            return false;
        }
    }
    for (int owner = 0; owner < DC_PLAYER_COUNT; ++owner) {
        snprintf(line, sizeof(line), "team %d %d\n", owner, level.player_resources[owner][0]);
        if (!emit(reference, line)) {
            return false;
        }
    }
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || unit->hp <= 0 || DC_IsEffect(unit)) {
            continue;
        }
        const dc_army_t *army  = DC_Army(&level, unit->owner);
        int              task  = -1;
        int              order = 0;
        if (army) {
            for (int i = 0; i < army->count; ++i) {
                if (army->members[i].id == unit->id) {
                    task  = army->members[i].task;
                    order = army->members[i].order;
                    break;
                }
            }
        }
        enum { SCALE = FIXED_ONE / 256 };
        int x = unit->core.position.x / SCALE;
        int y = unit->core.position.y / SCALE;
        snprintf(line, sizeof(line), "actor %u %u %u %d %d %d %u %d %d %d %d %u\n", unit->id, unit->team, unit->native_type_id, x, y, unit->hp, unit->ability_charge, unit->core.state_id, unit->core.state_frame, task, order, unit->core.angle >> 24);
        if (!emit(reference, line)) {
            return false;
        }
        if (!detail) {
            continue;
        }
        ivec2_t  cell = DC_OccupiedPosition(unit);
        fixed2_t goal = DC_ActiveGoal(unit);
        snprintf(line, sizeof(line), "motion %u %d %d %d %d %d %d %u %u %d %d %d %d\n", unit->id, unit->core.position.z / SCALE, cell.x, cell.y, goal.x / SCALE, goal.y / SCALE, unit->core.frame, unit->movement.order_id, unit->attack.target ? unit->attack.target->id : 0, unit->harvest.phase, unit->harvest.target, unit->harvest.timer_ms, unit->move_only);
        if (!emit(reference, line)) {
            return false;
        }
        const production_t *q = unit->production;
        if (q) {
            for (int i = 0; i < q->queue_count; ++i) {
                productionitem_t item = P_ProductionItem(q, i);
                snprintf(line, sizeof(line), "queue %u %d %d %d %d %d %d\n", unit->id, i, item.product_type, i ? item.time_ms : q->time_left_ms, q->blocked, q->cell.x, q->cell.y);
                if (!emit(reference, line)) {
                    return false;
                }
            }
        }
    }
    if (detail) {
        for (int owner = 0; owner < DC_PLAYER_COUNT; ++owner) {
            for (size_t type = 0; type < sizeof(level.upgrades) / sizeof(*level.upgrades); ++type) {
                unsigned weapon = level.upgrades[type][owner].weapon;
                unsigned armor  = level.upgrades[type][owner].armor;
                if (weapon || armor) {
                    snprintf(line, sizeof(line), "research %d %zu %u %u\n", owner, type, weapon, armor);
                    if (!emit(reference, line)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

// ENGEXP slots are independent of engine actor IDs. Compare the multiset
// of active troops at each sample. Require all sides and a continuous clock.
typedef struct {
    int owner;
    int type;
    int x;
    int y;
    int hp;
    int heading;
} Troop;

static int           compare_troop(const void *a, const void *b)                          {
    const Troop *x = a;
    const Troop *y = b;
    const int left[]  = {x->owner, x->type, x->x, x->y, x->hp, x->heading};
    const int right[] = {y->owner, y->type, y->x, y->y, y->hp, y->heading};
    for (size_t i = 0; i < sizeof(left) / sizeof(*left); ++i) {
        if (left[i] != right[i]) {
            return left[i] < right[i] ? -1 : 1;
        }
    }
    return 0;
}

static const mobj_t *troop_at(int slot)                                                   {
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (DC_DynamicSlot(unit) && unit->special.slot == slot) {
            return unit;
        }
    }
    return NULL;
}

static bool          retail(FILE *file, RtsGameModel *model, int limit, Capture *capture) {
    char  line[512];
    Troop expected[MAX_OBJECTS];
    Troop actual[MAX_OBJECTS];
    int     last        = -1;
    int     first       = -1;
    int     last_tick   = 0;
    int     rng_errors  = 0;
    int     bank_errors = 0;
    int     unit_errors = 0;
    int     orders      = 0;
    int     mismatches  = 0;
    int     inputs      = 0;
    int     grids       = 0;
    int     cells       = level.width * level.height;
    int64_t different   = 0;
    if (!fgets(line, sizeof(line), file)) {
        return false;
    }
    while (last < limit) {
        int turn;
        if (sscanf(line, "tick %d", &turn) != 1 || turn < 0 || turn > limit || (last >= 0 && turn != last + 1)) {
            fprintf(stderr, "missing or invalid retail sample following turn %d\n", last);
            return false;
        }
        if (first < 0) {
            first = turn;
        }
        // a move is a recorded player click, in native 8.8 coordinates.
        // issue it at the world boundary, through the ordinary command path.
        const char *move = strstr(line, " move ");
        if (move && !turn) {
            return false;
        }
        while ((int64_t)last_tick * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE) < turn) {
            if (move && ((int64_t)last_tick + 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE) == turn) {
                int slot, x, y;
                if (sscanf(move, " move %d %d %d", &slot, &x, &y) != 3 || slot < DYNAMIC_OBJECT_FIRST || x < 0 || y < 0 || !L_Contains(&level, x >> 8, y >> 8)) {
                    return false;
                }
                const mobj_t *unit = troop_at(slot);
                if (!unit || unit->owner != consoleplayer) {
                    return false;
                }
                G_RunTiccmd(consoleplayer, &(ticcmd_t){.order = TC_ORDER, .count = 1, .units = {unit->id}, .position = {x * DC_NATIVE_SCALE, y * DC_NATIVE_SCALE, 0}});
                ++inputs;
            }
            capture->now = 1000000 + (uint64_t)++last_tick * 1000000 / RTS_TICRATE;
            if (!rts_game_model_tick(model, RTS_TICK_MS)) {
                return false;
            }
        }
        int cell  = 0;
        int count = 0;
        int rng   = -1;
        int teams = 0;
        int money[DC_PLAYER_COUNT];
        while (fgets(line, sizeof(line), file) && strncmp(line, "tick ", 5)) {
            int side, value, slot;
            Troop unit;
            if (sscanf(line, "team %d %d", &side, &value) == 2 && (unsigned)side < DC_PLAYER_COUNT) {
                money[side] = value;
                teams |= 1 << side;
            } else if (sscanf(line, "world %d", &value) == 1) {
                rng = value;
            } else if (sscanf(line, "actor %d %d %d %d %d %d %*d %*d %*d %*d %*d %d", &slot, &unit.owner, &unit.type, &unit.x, &unit.y, &unit.hp, &unit.heading) == 7) {
                if (slot >= DYNAMIC_OBJECT_FIRST && unit.hp > 0 && unit.type != DC_TYPE_PETRA7_VENT) {
                    if (count == MAX_OBJECTS) {
                        return false;
                    }
                    expected[count++] = unit;
                }
            } else if (!strncmp(line, "order ", 6)) {
                int x, y;
                if (sscanf(line, "order %d %d %d", &slot, &x, &y) != 3 || slot < DYNAMIC_OBJECT_FIRST || !L_Contains(&level, x, y)) {
                    return false;
                }
                ++orders;
                const mobj_t *actor   = troop_at(slot);
                bool          matches = actor && ivec2_equal(fixed2_cell(actor->movement.goal), (ivec2_t){x, y});
                if (!matches && ++mismatches == 1) {
                    printf("first AI destination difference at turn %d slot %d expected %d %d\n", turn, slot, x, y);
                }
            } else if (!strncmp(line, "sight ", 6)) {
                int      run;
                uint32_t bits;
                if (sscanf(line, "sight %d %" SCNx32, &run, &bits) != 2 || run <= 0 || run > cells - cell || !level.sight.cells) {
                    return false;
                }
                // both map grids share the explored bit, eight current
                // observer bits and the native pervasive object byte
                const uint32_t mask = UINT32_C(0xff83fc00);
                for (int i = 0; i < run; ++i, ++cell) {
                    if (((level.sight.cells[cell] ^ bits) & mask) && ++different == 1) {
                        printf("first sight difference at turn %d cell %d %d expected %08" PRIx32 " actual %08" PRIx32 "\n", turn, cell % level.width, cell / level.width, bits & mask, level.sight.cells[cell] & mask);
                    }
                }
            } else if (strncmp(line, "goal ", 5)) {
                return false;
            }
        }
        if (cell == cells) {
            ++grids;
        }
        if ((cell && cell != cells) || teams != (1 << DC_PLAYER_COUNT) - 1 || (unsigned)rng > UINT8_MAX || (feof(file) && turn < limit)) {
            fprintf(stderr, "incomplete retail trace at turn %d\n", turn);
            return false;
        }
        if (rng != level.random_index && !rng_errors++) {
            printf("first RNG difference at turn %d expected %d actual %u\n", turn, rng, level.random_index);
        }
        for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
            if (money[i] != level.player_resources[i][0]) {
                if (!bank_errors++) {
                    printf("first balance difference at turn %d side %d expected %d actual %d\n", turn, i, money[i], level.player_resources[i][0]);
                }
                break;
            }
        }
        int size = 0;
        for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
            const mobj_t *unit = (const mobj_t *)p;
            if (!DC_DynamicSlot(unit) || unit->hp <= 0 || unit->type_id == MT_VENT) {
                continue;
            }
            if (size == MAX_OBJECTS) {
                return false;
            }
            actual[size++] = (Troop){unit->team, unit->native_type_id, unit->core.position.x / DC_NATIVE_SCALE, unit->core.position.y / DC_NATIVE_SCALE, unit->hp, (int)(unit->core.angle >> 24)};
        }
        qsort(expected, count, sizeof(Troop), compare_troop);
        qsort(actual,   size,  sizeof(Troop), compare_troop);
        int i = 0;
        while (i < size && i < count && !compare_troop(expected + i, actual + i)) {
            ++i;
        }
        if ((i != size || i != count) && !unit_errors++) {
            printf("first troop difference at turn %d (%d recorded, %d simulated)\n", turn, count, size);
            if (i < count && i < size) {
                Troop a = expected[i];
                Troop b = actual[i];
                printf("side/type/x/y/hp/heading expected %d %d %d %d %d %d actual %d %d %d %d %d %d\n", a.owner, a.type, a.x, a.y, a.hp, a.heading, b.owner, b.type, b.x, b.y, b.hp, b.heading);
            }
        }
        last = turn;
    }
    printf("retail turns %d..%d samples %d unequal turns RNG=%d balances=%d troops=%d\n", first, last, last - first + 1, rng_errors, bank_errors, unit_errors);
    if (orders || grids || inputs) {
        printf("player orders %d AI destinations %d mismatches %d sight grids %d cells %" PRId64 " unequal %" PRId64 "\n", inputs, orders, mismatches, grids, (int64_t)grids * cells, different);
    }
    return first >= 0 && !ferror(file) && !rng_errors && !bank_errors && !unit_errors && !mismatches && !different && (!grids || grids == last - first + 1);
}

int             main(int argc, char **argv) {
    Capture         capture = {.now = 1000000};
    const RtsConfig config  = {.data_directory = argc > 2 ? argv[2] : ".", .user_directory = "."};
    const RtsHost   host    = {.version = RTS_HOST_VERSION, .size = sizeof(host), .userdata = &capture, .poll_event = poll, .time_us = stamp, .sleep_ms = delay, .video_rgba = video, .audio = audio};
    rts_config = &config;
    rts_host   = &host;
    if (argc > 2 && !strcmp(argv[1], "--media")) {
        if (!I_InitSoundCapture()) {
            return 1;
        }
        int failures = 0;
        for (int i = 2; i < argc; ++i) {
            failures += probe(&capture, argv[i]);
        }
        I_ShutdownSound();
        return failures != 0;
    }
    bool measured = argc == 6 && !strcmp(argv[1], "--retail");
    bool detail   = argc > 1 && !strcmp(argv[1], "--detail");
    bool sprites  = argc > 1 && !strcmp(argv[1], "--frames");
    bool turns    = measured || detail || sprites || (argc > 1 && !strcmp(argv[1], "--turns"));
    if ((argc != 5 && argc != 6) || (!measured && !turns && strcmp(argv[1], "--trace"))) {
        fputs("dc-compare --retail ROOT MAP LAST_TURN RECORDING\ndc-compare --trace ROOT MAP TICKS [REFERENCE]\ndc-compare --turns|--detail|--frames ROOT MAP TURNS [REFERENCE]\ndc-compare --media AVI_OR_WAV ...\n", stderr);
        return 2;
    }
    char *end   = NULL;
    long  ticks = strtol(argv[4], &end, 10);
    if (!*argv[4] || *end || ticks < 0 || ticks > INT_MAX) {
        return 2;
    }
    FILE *reference = argc == 6 ? fopen(argv[5], "rb") : NULL;
    if (argc == 6 && !reference) {
        perror(argv[5]);
        return 2;
    }
    RtsGameModelConfig options = {.data_root = argv[2], .map_path = argv[3]};
    RtsGameModel      *model   = rts_game_model_create();
    int64_t limit = turns ? ((int64_t)ticks * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000 : ticks;
    int     last  = 0;
    bool    ok    = limit <= INT_MAX && model && rts_game_model_load(model, &options);
    if (measured) {
        ok = ok && retail(reference, model, (int)ticks, &capture);
        fclose(reference);
        rts_game_model_destroy(model);
        return ok ? 0 : 1;
    }
    spritecache_t *cache = NULL;
    if (ok && sprites) {
        cache = calloc(1, sizeof(*cache));
        ok    = cache && R_InitSprites(options.data_root, &level, NULL, 0, cache);
    }
    ok = ok && (sprites ? frames(reference, 0, cache) : turns ? timeline(reference, 0, detail) : snapshot(reference));
    for (int64_t i = 1; ok && i <= limit; ++i) {
        capture.now = 1000000 + (uint64_t)i * 1000000 / RTS_TICRATE;
        ok = rts_game_model_tick(model, RTS_TICK_MS);
        int turn = (int)(i * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE));
        if (ok && (!turns || turn != last)) {
            ok = sprites ? frames(reference, turn, cache) : turns ? timeline(reference, turn, detail) : snapshot(reference);
        }
        last = turn;
    }
    if (reference) {
        if (ok && (fgetc(reference) != EOF || ferror(reference))) {
            fprintf(stderr, "reference continues or failed to read after tick %d\n", leveltime);
            ok = false;
        }
        fclose(reference);
    } else {
        ok = ok && fflush(stdout) == 0;
    }
    if (cache) {
        R_FreeSpriteCache(cache);
        free(cache);
    }
    rts_game_model_destroy(model);
    return !ok;
}
