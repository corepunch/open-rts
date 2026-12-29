#include "sc_local.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const spritesheet_t *sheet;
    ivec2_t offset;
} shadow_t;

typedef struct {
    const blob_t *images;
    size_t rows;
    int image;
    ivec2_t offset;
} shadow_search_t;

static shadow_t shadows[SC_SPRITES];
static uint8_t darken[256];
static bool shadows_loaded;

static void find_shadow(void *opaque, unsigned pc, unsigned op, const uint8_t *arg, unsigned len) {
    (void)pc;
    (void)len;
    shadow_search_t *search = opaque;
    if (op != 9 || search->image >= 0) return; /* imgul */
    unsigned image = read_u16_le(arg);
    if (image >= search->rows || search->images->bytes[search->rows * 8 + image] != 10) return;
    search->image = (int)image;
    search->offset = (ivec2_t){(int8_t)arg[2], (int8_t)arg[3]};
}

bool sc_load_shadows(const char *root, const level_t *map, const blob_t *images, const blob_t *names,
                     const blob_t *script, const unsigned *body, int count, spritecache_t *cache) {
    memset(shadows, 0, sizeof(shadows));
    shadows_loaded = false;
    char path[2048];
    sc_asset_path(path, sizeof(path), root, M_va("tileset/%s/dark.pcx", map->tileset_name));
    spritesheet_t shade = {0};
    if (!W_LoadIndexedSheet(path, &shade) || shade.frame_size.w != 256 || shade.frame_size.h != 32 ||
        !shade.images || !shade.images[0].indices) {
        R_FreeSprite(&shade);
        return true; /* Missing optional light table on older installs. */
    }
    /* OpenBW ui/ui.h selects dark.pcx row 18 for draw modifier 10. */
    memcpy(darken, shade.images[0].indices + 18 * 256, sizeof(darken));
    R_FreeSprite(&shade);

    uint8_t *seen = malloc(script->size);
    if (!seen) return false;
    size_t rows = images->size / 38;
    bool ok = true;
    for (int type = 0; type < count; ++type) {
        unsigned script_id = read_u32_le(images->bytes + rows * 10 + body[type] * 4);
        unsigned init = sc_iscript_animation(script, script_id, SC_ANIM_INIT);
        if (!init) continue;
        shadow_search_t search = {.images = images, .rows = rows, .image = -1};
        memset(seen, 0, script->size);
        if (!sc_iscript_walk(script, init, seen, find_shadow, &search) || search.image < 0) continue;
        unsigned image = (unsigned)search.image;
        unsigned grp = read_u32_le(images->bytes + image * 4);
        const spritesheet_t *sheet = NULL;
        if (grp == read_u32_le(images->bytes + body[type] * 4))
            sheet = cache->entries[type].alias ? cache->entries[type].alias : &cache->entries[type].sprite;
        else {
            const char *key = M_va("sc-shadow-%u", image);
            sheet = R_CacheLookup(cache, key);
            if (!sheet) {
                const char *name = sc_tbl_string(names, grp);
                if (!name || cache->count >= MAX_DECORATION_SPRITES) { ok = false; break; }
                cachedsprite_t *slot = &cache->entries[cache->count];
                snprintf(slot->name, sizeof(slot->name), "%s", key);
                blob_t file = {0};
                bool decoded = sc_read(root, M_va("unit/%s", name), &file) &&
                    sc_decode_grp(&file, sc_palette, images->bytes[rows * 4 + image] != 0, &slot->sprite);
                W_FreeFile(&file);
                if (!decoded) continue;
                sheet = &slot->sprite;
                ++cache->count;
            }
        }
        shadows[type] = (shadow_t){sheet, search.offset};
    }
    free(seen);
    shadows_loaded = ok;
    return ok;
}

void sc_draw_shadow_sprite(const unitoverlaycontext_t *ctx, int sprite, int frame) {
    if (!shadows_loaded || sprite < 0 || sprite >= SC_SPRITES) return;
    const shadow_t *shadow = shadows + sprite;
    if (!shadow->sheet) return;
    sc_draw_image_layer(ctx, shadow->sheet, frame, shadow->offset, darken);
}

void sc_draw_shadow(const unitoverlaycontext_t *ctx) {
    const mobj_t *mo = ctx->unit;
    unsigned sprite = (unsigned)mo->core.sprite_id;
    if (shadows_loaded && sprite < SC_SPRITES && sc_unit(mo) &&
        !(mo->sc.flags & (SC_BURROWED | SC_LOADED)))
        sc_draw_shadow_sprite(ctx, (int)sprite, mo->core.frame);
    sc_draw_extractor_underlay(ctx);
}

void sc_draw_image_layer(const unitoverlaycontext_t *ctx, const spritesheet_t *sheet,
                        int frame, ivec2_t offset, const uint8_t *map) {
    if (!sheet || !sheet->spritedef.spriteframes || sheet->spritedef.numframes <= 0) return;
    const mobj_t *mo = ctx->unit;
    if (frame < 0 || frame >= sheet->spritedef.numframes) frame = 0;
    const spriteframe_t *pose = &sheet->spritedef.spriteframes[frame];
    if (!pose->rotations) return;
    int dir = angle_to_direction(mo->core.angle, pose->rotations, ANG90, false);
    const spritelayer_t *part = pose->directions[dir].layers;
    if (!part || part->cell >= sheet->numimages) return;
    const spritecell_t *cell = &sheet->cells[part->cell];
    bool flip = (part->flags & RTS_FRAME_FLIP_X) != 0;
    ivec2_t pivot = cell->ground_point;
    if (flip) pivot.x = cell->rect.w - pivot.x;
    ivec2_t anchor = {(int)lroundf(ctx->anchor.x),
        (int)lroundf(ctx->anchor.y + fixed_to_float(mo->core.position.z) * ctx->app->cell.h)};
    ivec2_t at = ivec2_sub(ivec2_add(anchor, offset), pivot);
    if (map) V_DrawSilhouetteColormap(at, sheet->images[part->cell].indices,
                                      (isize2_t){cell->rect.w, cell->rect.h}, cell->rect.w,
                                      map, flip ? V_FLIP_X : 0);
    else V_DrawSpriteCell(at, sheet, part->cell, NULL, flip ? V_FLIP_X : 0);
}
