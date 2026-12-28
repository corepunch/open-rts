#include "sc_local.h"
#include <math.h>
#include <string.h>

/* Per-unit status overlays for active StarCraft spell effects.
 *
 * Each effect is identified by its SC_TIMER_* index; when a unit's timer
 * is positive its GRP is drawn on top of the sprite.  GRP files are found
 * by scanning images.dat for known case-insensitive filenames.  Missing
 * files are silently skipped — the overlay simply does not draw.
 *
 * Drawing follows the same anchor arithmetic as draw_glow in r_work.c:
 *   pixel = anchor + render_offset − cell.ground_point
 * Blended images (images.dat draw function 9) use V_DrawBlockTranslucent
 * with the tileset colour table; opaque images use R_DrawSprite.
 *
 * Animation cycles through all images at the 24 Hz game rate. */

typedef struct {
    spritesheet_t sheet;
    bool loaded;
} spell_overlay_t;

static spell_overlay_t overlays[SC_TIMERS];
static bool overlays_initialized;

/* Known images.dat GRP filenames for each timer slot that needs an overlay.
 * NULL means no overlay for that slot.  Comparison is case-insensitive. */
static const char * const overlay_names[SC_TIMERS] = {
    [SC_TIMER_LIFE]              = NULL,
    [SC_TIMER_MATRIX]            = "thingy\\DefensiveMatrixFront.grp",
    [SC_TIMER_IRRADIATE]         = "thingy\\Irradiate.grp",
    [SC_TIMER_PLAGUE]            = "thingy\\Plague.grp",
    [SC_TIMER_ENSNARE]           = "thingy\\Ensnare.grp",
    [SC_TIMER_LOCKDOWN]          = "thingy\\LockdownFlash.grp",
    [SC_TIMER_STORM]             = NULL,
    [SC_TIMER_STIM]              = NULL,
    [SC_TIMER_STASIS]            = "thingy\\StasisField.grp",
    [SC_TIMER_MAIN_ORDER]        = NULL,
    [SC_TIMER_SPELL_COOLDOWN]    = NULL,
    [SC_TIMER_GROUND_COOLDOWN]   = NULL,
    [SC_TIMER_AIR_COOLDOWN]      = NULL,
};

void sc_free_spell_overlays(void) {
    for (int i = 0; i < SC_TIMERS; i++) R_FreeSprite(&overlays[i].sheet);
    memset(overlays, 0, sizeof(overlays));
    overlays_initialized = false;
}

/* Scan images.dat for each named GRP and load it.  Failures are non-fatal;
 * a failed slot simply stays un-loaded (loaded == false). */
bool sc_load_spell_overlays(const char *root, const blob_t *images, const blob_t *names) {
    sc_free_spell_overlays();
    unsigned ni = (unsigned)images->size / 38;
    for (unsigned image = 0; image < ni; ++image) {
        const char *name = sc_tbl_string(names, read_u32_le(images->bytes + image * 4));
        if (!name) continue;
        for (int t = 0; t < SC_TIMERS; ++t) {
            if (!overlay_names[t] || overlays[t].loaded) continue;
            if (strcasecmp(name, overlay_names[t]) != 0) continue;
            char path[512];
            snprintf(path, sizeof(path), "unit/%s", name);
            blob_t file = {0};
            bool turns = images->bytes[ni * 4 + image] != 0;
            bool ok = sc_read(root, path, &file) &&
                      sc_decode_grp(&file, sc_palette, turns, &overlays[t].sheet);
            W_FreeFile(&file);
            if (ok) {
                overlays[t].sheet.indexed_blend_table =
                    sc_image_blend(images, image);
                overlays[t].loaded = true;
            }
            break;
        }
    }
    overlays_initialized = true;
    return true; /* Missing overlays are not fatal. */
}

static void draw_one_overlay(const unitoverlaycontext_t *ctx, int t) {
    const spell_overlay_t *ov = &overlays[t];
    if (!ov->loaded || ov->sheet.numimages <= 0) return;
    const mobj_t *unit = ctx->unit;
    int image_index = (leveltime * 24 / RTS_TICRATE) % ov->sheet.numimages;
    const spritecell_t *cell = &ov->sheet.cells[image_index];
    int ax = (int)lroundf(ctx->anchor.x) + unit->core.render_offset.x;
    int ay = (int)lroundf(ctx->anchor.y) + L_ScreenDY(unit->core.render_offset.y);
    ivec2_t at = {ax - cell->ground_point.x, ay - cell->ground_point.y};
    if (ov->sheet.indexed_blend_table) {
        V_DrawBlockTranslucent(at, ov->sheet.images[image_index].indices,
                               (isize2_t){cell->rect.w, cell->rect.h}, cell->rect.w,
                               ov->sheet.indexed_blend_table, 0);
    } else {
        irect_t dst = {at.x, at.y, cell->rect.w, cell->rect.h};
        R_DrawSprite(&ov->sheet, image_index, -1, NULL, &dst, 0, 16);
    }
}

void sc_draw_spell_overlays(const unitoverlaycontext_t *ctx) {
    if (!overlays_initialized) return;
    const mobj_t *unit = ctx->unit;
    if (!unit || !sc_unit(unit) || unit->hp <= 0 ||
        (unit->sc.flags & (SC_BURROWED | SC_LOADED))) return;
    static const int draw_timers[] = {
        SC_TIMER_MATRIX, SC_TIMER_IRRADIATE, SC_TIMER_PLAGUE,
        SC_TIMER_ENSNARE, SC_TIMER_LOCKDOWN, SC_TIMER_STASIS,
    };
    for (unsigned i = 0; i < sizeof(draw_timers) / sizeof(*draw_timers); i++) {
        if (unit->sc.timers[draw_timers[i]] > 0)
            draw_one_overlay(ctx, draw_timers[i]);
    }
}
