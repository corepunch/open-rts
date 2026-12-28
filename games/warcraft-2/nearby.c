#include "engine.h"
#include "warcraft-2.h"

#include <string.h>

/* a bit is the position in the thinker list, independent of id and address.
 * Intersect bands on each axis before doing the exact fixed-point test.
 * Clamping the edges can only add candidates. The bands cover a 256-cell PUD. */
enum { BAND = 4 * FIXED_ONE, BANDS = 256 * FIXED_ONE / BAND };
static struct {
    thinker_t *units[MAXCOMMANDUNITS];
    uint64_t   rows[BANDS][W2_SCAN_WORDS];
    uint64_t   cols[BANDS][W2_SCAN_WORDS];
    uint64_t   loose[W2_SCAN_WORDS];
    ivec2_t    bins[MAXCOMMANDUNITS];
    fixed_t    radius;
    int        margin;
    int        count;
    bool       active;
} blocks;

static int band(fixed_t pos) {
    return pos < 0 ? 0 : pos >= BANDS * BAND ? BANDS - 1 : pos / BAND;
}

void       W2_Relink(int slot, thinker_t *th) {
    if (!blocks.active) {
        return;
    }
    int      word = slot / 64;
    uint64_t bit  = UINT64_C(1) << (slot % 64);
    ivec2_t *last = &blocks.bins[slot];
    if (!th) {
        blocks.rows[last->y][word] &= ~bit;
        blocks.cols[last->x][word] &= ~bit;
        blocks.loose[word]         &= ~bit;
        return;
    }
    const mobj_t *unit = (const mobj_t *)th;
    int           col  = band(unit->core.position.x);
    int           row  = band(unit->core.position.y);
    if (last->x != col) {
        if (last->x >= 0) {
            blocks.cols[last->x][word] &= ~bit;
        }
        blocks.cols[col][word] |= bit;
        last->x = col;
    }
    if (last->y != row) {
        if (last->y >= 0) {
            blocks.rows[last->y][word] &= ~bit;
        }
        blocks.rows[row][word] |= bit;
        last->y = row;
    }
    /* another thinker can unload a passenger or release a builder. Never
     * cull them for the rest of this pass, even after they become visible. */
    if (unit->transport.boarded || unit->w2.build_phase == W2_BUILD_WORKING) {
        blocks.loose[word] |= bit;
    }
}

void       W2_Track(thinker_t *th) {
    if (!blocks.active) {
        return;
    }
    if (blocks.count == MAXCOMMANDUNITS) {
        blocks.active = false;
        return;
    }
    const mobj_t *unit = (const mobj_t *)th;
    int           slot = blocks.count++;
    blocks.units[slot] = th;
    blocks.bins[slot]  = (ivec2_t){-1, -1};
    W2_Relink(slot, th);
    blocks.radius = fixed_max(blocks.radius, P_MobjRadius(unit));
    if (unit->info) {
        isize2_t foot = unit->info->footprint;
        int      side = foot.w > foot.h ? foot.w : foot.h;
        int      pad  = unit->info->corner_anchor ? side : (side + 1) / 2;
        if (pad > blocks.margin) {
            blocks.margin = pad;
        }
    }
    if (unit->info && (unit->traits & MF_FLY)) {
        blocks.radius = fixed_max(blocks.radius, unit->info->footprint.w * (FIXED_ONE / 2));
    }
}

void       W2_BeginScan(void) {
    memset(blocks.cols,  0, sizeof(blocks.cols));
    memset(blocks.rows,  0, sizeof(blocks.rows));
    memset(blocks.loose, 0, sizeof(blocks.loose));
    blocks.count  = 0;
    blocks.margin = 0;
    blocks.radius = 0;
    blocks.active = true;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap && blocks.active; th = th->next) {
        W2_Track(th);
    }
}

void       W2_EndScan(void) {
    blocks.active = false;
}

fixed_t    W2_MaxRadius(void) {
    return blocks.active ? blocks.radius : 0;
}

int        W2_TargetMargin(void) {
    return blocks.active ? blocks.margin : 0;
}

void       W2_Nearby(w2_scan_t *scan, fixed2_t at, fixed_t reach, int first, thinker_t *fallback) {
    scan->slot = first - 1;
    scan->next = fallback;
    if (!blocks.active) {
        return;
    }
    int left   = band(at.x - reach);
    int right  = band(at.x + reach);
    int top    = band(at.y - reach);
    int bottom = band(at.y + reach);
    scan->word = first / 64;
    for (int i = scan->word; i * 64 < blocks.count; ++i) {
        uint64_t cols = blocks.cols[left][i];
        uint64_t rows = blocks.rows[top][i];
        for (int x = left + 1; x <= right; ++x) {
            cols |= blocks.cols[x][i];
        }
        for (int y = top + 1; y <= bottom; ++y) {
            rows |= blocks.rows[y][i];
        }
        scan->bits[i] = (cols & rows) | blocks.loose[i];
    }
    if (scan->word * 64 < blocks.count) {
        scan->bits[scan->word] &= UINT64_MAX << (first % 64);
    }
}

thinker_t *W2_Next(w2_scan_t *scan) {
    if (!blocks.active) {
        thinker_t *th = scan->next;
        if (!th || th == &thinkercap) {
            return NULL;
        }
        scan->next = th->next;
        ++scan->slot;
        return th;
    }
    while (scan->word * 64 < blocks.count) {
        uint64_t bits = scan->bits[scan->word];
        if (bits) {
            scan->bits[scan->word] = bits & (bits - 1);
            scan->slot = scan->word * 64 + __builtin_ctzll(bits);
            return blocks.units[scan->slot];
        }
        ++scan->word;
    }
    return NULL;
}
