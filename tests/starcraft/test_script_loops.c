/* Inventory and runtime checks for cyclic StarCraft unit scripts. */
#include "t_local.h"
#include "sc_local.h"
#include <stdlib.h>

#define CHECK(c) RTS_CHECK(c, "StarCraft IScript loops", #c)
static const char *root = "data/STARCRAFT";
typedef struct { unsigned frame; int source; } draw_event_t;
typedef struct { int entries, closed, random, images, plain, signals, mask; unsigned signal_pc; } inventory_t;
static void sound(void *ctx, int row);
static const struct { int type, mask, frame; } signals[] = {
    {26, 1, 64}, {31, 1, 64}, {34, 4, 156}, {69, 4, 18}, {77, 4, 18}
};
static bool image_op(int code) { return (code >= 8 && code <= 21) || code == 66; }
typedef struct {
    const blob_t *bin, *images;
    unsigned image_count, frame;
    int run_image136;
    draw_event_t events[12];
    uint32_t rng;
    unsigned draws;
    int signal_count, signal_frame, signal_mask, image136_source;
    unsigned image136_draws, image240_draws;
    bool overflow, failed;
} trace_t;
static uint32_t random_draw(void *ctx, int source) {
    trace_t *t = ctx; ++t->draws;
    if (t->draws <= sizeof(t->events) / sizeof(*t->events))
        t->events[t->draws - 1] = (draw_event_t){t->frame, source};
    else t->overflow = 1;
    t->rng = t->rng * UINT32_C(22695477) + 1;
    return (t->rng >> 16) & 32767;
}
static void op(void *ctx, int code, const int *arg, int n) {
    trace_t *t = ctx;
    if (code == 36) { ++t->signal_count; t->signal_frame = (int)t->frame; t->signal_mask = n ? arg[0] : 0; }
    if (image_op(code) && n && (arg[0] == 136 || arg[0] == 240)) {
        unsigned id = (unsigned)arg[0];
        if (id == 136 && !t->run_image136) return;
        unsigned script = read_u32_le(t->images->bytes + t->image_count * 10u + id * 4u);
        sc_script_t child; sc_script_host_t h = {random_draw, NULL, NULL, sound, t};
        unsigned before = t->draws;
        if (!sc_script_start(t->bin, &child, script, 0, &h)) { t->failed = 1; return; }
        /* sc_script_start executes Init's first frame on creation. */
        if (id == 136) {
            t->image136_draws = t->draws - before;
            if (!t->overflow && t->draws > before) t->image136_source = t->events[before].source;
        } else t->image240_draws = t->draws - before;
    }
}
static bool cond(void *ctx, int code, const int *arg) { (void)ctx; (void)code; (void)arg; return false; }
static void sound(void *ctx, int row) { (void)ctx; (void)row; }
static void visit(void *ctx, unsigned pc, unsigned code, const uint8_t *arg, unsigned len) {
    inventory_t *i = ctx;
    if (code == 6 || code == 25 || code == 26 || code == 28 || code == 30 || code == 34) ++i->random;
    if (image_op((int)code)) ++i->images;
    if (code == 36) { ++i->signals; i->mask = len ? arg[0] : 0; i->signal_pc = pc; }
}
static bool walk(const blob_t *bin, unsigned start, uint8_t *seen, inventory_t *i) {
    memset(i, 0, sizeof(*i));
    return sc_iscript_walk(bin, start, seen, visit, i);
}
static int trace_signal(const blob_t *bin, const blob_t *images, unsigned ni, unsigned script,
                         int type, int mask, int expected_frame) {
    trace_t t = {.bin = bin, .images = images, .image_count = ni, .run_image136 = 1};
    sc_script_host_t h = {random_draw, op, cond, sound, &t};
    sc_script_t c;
    bool archon = type == 69 || type == 77;
    CHECK(sc_script_start(bin, &c, script, 0, &h));
    for (t.frame = 1; t.frame < 261 && c.active && !t.signal_count; ++t.frame) sc_script_frame(bin, &c, &h);
    CHECK(t.signal_count == 1 && t.signal_frame == expected_frame && t.signal_mask == mask && !t.overflow);
    CHECK(c.wait == (archon ? 1 : 124));
    CHECK(t.draws == (unsigned)archon);
    for (; t.frame < 261 && c.active; ++t.frame) sc_script_frame(bin, &c, &h);
    CHECK(t.draws == (unsigned)archon && !t.failed && !t.overflow);
    if (archon) CHECK(t.events[0].frame == (unsigned)expected_frame && t.events[0].source == 3 &&
                      t.image136_draws == 1 && t.image136_source == 3 && !t.image240_draws);
    return 0;
}
static int trace_image_init(const blob_t *bin, const blob_t *images, unsigned ni, unsigned id) {
    trace_t t = {.bin = bin, .images = images, .image_count = ni, .rng = 42};
    sc_script_host_t h = {random_draw, op, cond, sound, &t}; sc_script_t c;
    unsigned script = read_u32_le(images->bytes + ni * 10u + id * 4u);
    CHECK(sc_script_start(bin, &c, script, 0, &h));
    CHECK(!t.failed && !t.overflow && (id == 240 ? t.draws == 0 : t.draws == 1 && t.events[0].frame == 0 && t.events[0].source == 3));
    return 0;
}
int main(void) {
    blob_t units = {0}, flingy = {0}, sprites = {0}, images = {0}, bin = {0};
    CHECK(sc_read(root, "arr/units.dat", &units) && sc_read(root, "arr/flingy.dat", &flingy) &&
          sc_read(root, "arr/sprites.dat", &sprites) && sc_read(root, "arr/images.dat", &images) &&
          sc_read(root, "scripts/iscript.bin", &bin));
    unsigned ni = (unsigned)(images.size / 38), nf = (unsigned)(flingy.size / 15);
    uint8_t *seen = calloc(bin.size, 1);
    CHECK(seen && units.size >= SC_TYPES && ni > 240 && nf);
    inventory_t total = {0}; unsigned main_script[SC_TYPES] = {0};
    for (int u = 0; u < SC_TYPES; ++u) {
        unsigned f = units.bytes[u]; CHECK(f < nf);
        unsigned sprite = read_u16_le(flingy.bytes + f * 2u); CHECK(sprite * 2u + 2u <= sprites.size);
        unsigned image = read_u16_le(sprites.bytes + sprite * 2u); CHECK(image < ni);
        unsigned script = main_script[u] = read_u32_le(images.bytes + ni * 10u + image * 4u);
        for (int a = 0; a < 2; ++a) {
            unsigned start = sc_iscript_animation(&bin, script, a ? 11 : 0); if (!start) continue;
            inventory_t item; memset(seen, 0, bin.size); CHECK(walk(&bin, start, seen, &item));
            ++total.entries; total.closed += !item.signals; total.random += !!item.random;
            total.images += !!item.images; total.plain += !item.random && !item.images;
            if (item.signals) {
                int found = 0;
                for (unsigned s = 0; s < sizeof(signals) / sizeof(*signals); ++s)
                    if (signals[s].type == u + 1) {
                        CHECK(a == 0 && item.signals == 1);
                        CHECK(item.mask == signals[s].mask);
                        CHECK(item.signal_pc == (u + 1 == 26 || u + 1 == 31 ? 29652 : u + 1 == 34 ? 29321 : 9821));
                        found = 1;
                    }
                CHECK(found);
            }
        }
    }
    CHECK(total.entries == 357 && total.closed == 352 && total.random == 85 &&
          total.images == 256 && total.plain == 98);
    for (unsigned s = 0; s < sizeof(signals) / sizeof(*signals); ++s)
        CHECK(!trace_signal(&bin, &images, ni, main_script[signals[s].type - 1], signals[s].type,
                           signals[s].mask, signals[s].frame));
    CHECK(!trace_image_init(&bin, &images, ni, 136) && !trace_image_init(&bin, &images, ni, 240));
    unsigned marine_script = main_script[0];
    trace_t t = {.bin = &bin, .images = &images, .image_count = ni, .rng = 42};
    sc_script_host_t h = {random_draw, op, cond, sound, &t}; sc_script_t c;
    CHECK(sc_script_start(&bin, &c, marine_script, 0, &h));
    for (t.frame = 1; t.frame <= 260 && c.active; ++t.frame) sc_script_frame(&bin, &c, &h);
    static const draw_event_t expected[] = {
        {0, 3}, {63, 7}, {63, 7}, {63, 3}, {134, 7}, {134, 7}, {134, 3},
        {203, 7}, {203, 7}, {203, 3}
    };
    CHECK(!t.overflow && t.draws == sizeof(expected) / sizeof(*expected));
    for (unsigned i = 0; i < sizeof(expected) / sizeof(*expected); ++i)
        CHECK(t.events[i].frame == expected[i].frame && t.events[i].source == expected[i].source);
    CHECK(t.image240_draws == 0 && !t.failed);
    free(seen); W_FreeFile(&units); W_FreeFile(&flingy); W_FreeFile(&sprites); W_FreeFile(&images); W_FreeFile(&bin);
    return 0;
}
