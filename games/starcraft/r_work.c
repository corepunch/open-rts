#include "sc_local.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* The sparks a Terran worker throws off a mineral field. Every swing of the
 * cutter (SC_WORK_PERIOD tics, started in sc_unit_ticker) plays scvspark.grp
 * once, one picture per 24 Hz frame, where the beam meets the field. The
 * sparks are drawn from the swing's phase, so they cost the simulation and
 * saves nothing. */

enum { REACH_PX = 13, LIFT_PX = 5 };

static spritesheet_t spark;
static spritesheet_t glow;
static bool spark_loaded, glow_loaded;
static uint8_t warp_light[16 * 256];
static bool warp_light_loaded;

bool sc_extractor_underlay_visible(const mobj_t *unit) {
    if(!unit||unit->type_id!=MT_EXTRACTOR||!unit->production||
       !unit->production->placed||!unit->sc.parent)return false;
    int transition=sc_zerg_construction_first_transition(sc_unit(unit)->build_time);
    return unit->sc.construction.frames>=transition;
}

void sc_draw_extractor_underlay(const unitoverlaycontext_t *ctx) {
    const mobj_t *unit=ctx?ctx->unit:NULL;
    if(!sc_extractor_underlay_visible(unit)||!ctx->app||!ctx->cache||
       MT_VESPENE_GEYSER<=0||MT_VESPENE_GEYSER>ctx->cache->count)return;
    const cachedsprite_t *entry=&ctx->cache->entries[MT_VESPENE_GEYSER-1];
    const spritesheet_t *sheet=entry->alias?entry->alias:&entry->sprite;
    int frame=states[mobjinfo[MT_VESPENE_GEYSER].spawnstate].frame;
    if(!sheet->spritedef.spriteframes||frame<0||frame>=sheet->spritedef.numframes)return;
    sc_draw_shadow_sprite(ctx,MT_VESPENE_GEYSER-1,frame);
    sc_draw_image_layer(ctx,sheet,frame,(ivec2_t){0,0},NULL);
}

bool sc_load_warp_light(const char *root, const level_t *map) {
    warp_light_loaded = false;
    if (!map) return true;
    char path[2048];
    sc_asset_path(path, sizeof(path), root, M_va("tileset/%s/light.pcx", map->tileset_name));
    spritesheet_t sheet = {0};
    if (!W_LoadIndexedSheet(path, &sheet) || sheet.frame_size.w != 256 || sheet.frame_size.h < 63 ||
        !sheet.images || !sheet.images[0].indices) {
        R_FreeSprite(&sheet);
        return true; /* Optional effect art on reduced installs. */
    }
    memcpy(warp_light, sheet.images[0].indices + 47 * 256, sizeof(warp_light));
    R_FreeSprite(&sheet);
    warp_light_loaded = true;
    return true;
}

static void draw_warp_overlay(const unitoverlaycontext_t *ctx) {
    const mobj_t *unit = ctx->unit;
    if (!warp_light_loaded || !unit || !unit->production || !unit->production->placed ||
        unit->type_id < 1 || unit->type_id > SC_TYPES) return;
    int modifier;
    ivec2_t offset;
    if (!sc_warp_overlay(unit->type_id, unit->sc.construction.stage, &modifier, &offset)) return;
    int sprite_id = unit->type_id - 1;
    if (!ctx->cache || sprite_id < 0 || sprite_id >= ctx->cache->count) return;
    const cachedsprite_t *entry = &ctx->cache->entries[sprite_id];
    const spritesheet_t *sheet = entry->alias ? entry->alias : &entry->sprite;
    sc_draw_image_layer(ctx, sheet, 0, offset, warp_light + (modifier - 48) * 256);
}

/* images.dat names both the cutter sparks and SCVWalking's imgol 249.
 * The latter uses images.dat draw function 9 with the active tileset's
 * ofire.pcx as a source-over-destination indexed lookup. */
bool sc_load_worker_effects(const char *root, const blob_t *images, const blob_t *names) {
    R_FreeSprite(&spark);
    R_FreeSprite(&glow);
    spark_loaded = glow_loaded = false;
    unsigned ni = (unsigned)images->size / 38, glow_image = 249;
    if (ni <= glow_image || images->bytes[ni * 4 + glow_image] != 1 ||
        images->bytes[ni * 8 + glow_image] != 9 || images->bytes[ni * 9 + glow_image] != 1)
        return false;
    const char *name = sc_tbl_string(names, read_u32_le(images->bytes + glow_image * 4));
    if (!name || strcasecmp(name, "thingy\\tscGlow.grp")) return false;
    char path[512];
    blob_t file = {0};
    snprintf(path, sizeof(path), "unit/%s", name);
    glow_loaded = sc_read(root, path, &file) && sc_decode_grp(&file, sc_palette, true, &glow) &&
                  glow.numimages == 68;
    W_FreeFile(&file);
    if (!glow_loaded) return false;
    glow.indexed_blend_table = sc_image_blend(images, glow_image);
    for (unsigned image = 0; image < ni; ++image) {
        name = sc_tbl_string(names, read_u32_le(images->bytes + image * 4));
        if (!name || strcasecmp(name, "bullet\\scvspark.grp")) continue;
        snprintf(path, sizeof(path), "unit/%s", name);
        spark_loaded = sc_read(root, path, &file) && sc_decode_grp(&file, sc_palette, false, &spark);
        W_FreeFile(&file);
        break;
    }
    return spark_loaded;
}

static void draw_spark(const unitoverlaycontext_t *ctx) {
    const mobj_t *unit = ctx->unit;
    if (!spark_loaded || unit->type_id != MT_SCV || unit->hp <= 0) return;
    fixed2_t target;
    int frame;
    if (sc_mining(unit)) {
        /* The strike lands a frame into the swing. */
        int age = (leveltime + (int)unit->id) % SC_WORK_PERIOD - 1;
        if (age < 0) return;
        frame = age * 24 / RTS_TICRATE;
        target = level.resource_vents[unit->harvest.target].attachment;
    } else {
        /* SCVAlmostBuilt fires the cutter on playfram 0x22. */
        if (unit->core.state_id <= 0 || unit->core.state_id >= SC_STATES ||
            states[unit->core.state_id].group != SC_GROUP_CONSTRUCT || unit->core.frame != 0x22 / 17 ||
            !unit->target || !sc_foundation(unit->target)) return;
        frame = 0;
        target = fixed3_xy(unit->target->core.position);
    }
    if (frame >= spark.spritedef.numframes) return;
    fixed2_t to = fixed2_sub(target, fixed3_xy(unit->core.position));
    float dx = (float)to.x / FIXED_ONE, dy = (float)to.y / FIXED_ONE, length = hypotf(dx, dy);
    if (length < 0.01f) return;
    const spritecell_t *cell = &spark.cells[frame];
    int x = (int)lroundf(ctx->anchor.x) + unit->core.render_offset.x + (int)lroundf(dx / length * REACH_PX);
    int y = (int)lroundf(ctx->anchor.y) + L_ScreenDY(unit->core.render_offset.y) +
            (int)lroundf(L_ScreenDY((int)lroundf(dy / length * REACH_PX))) - LIFT_PX;
    irect_t dst = {x - cell->ground_point.x, y - cell->ground_point.y, cell->rect.w, cell->rect.h};
    R_DrawSprite(&spark, frame, 0, NULL, &dst, 0, 16);
}

static void draw_glow(const unitoverlaycontext_t *ctx) {
    const mobj_t *unit = ctx->unit;
    if (!glow_loaded || unit->type_id != MT_SCV || !ctx->game_info ||
        unit->core.state_id <= 0 || unit->core.state_id >= ctx->game_info->state_count ||
        ctx->game_info->states[unit->core.state_id].group != 2) return;
    /* engset 0/1 selects the parent's current frame or that frame plus the
     * parent's entire 51-picture GRP. SCVWalking holds parent frame set 0. */
    int frame = unit->sc.glow.phase ? 3 : 0;
    int facing = angle_to_direction(unit->core.angle, 32, ANG90, false);
    const spritelayer_t *part = glow.spritedef.spriteframes[frame].directions[facing].layers;
    if (!part || part->cell >= glow.numimages) return;
    const spritecell_t *cell = &glow.cells[part->cell];
    ivec2_t pivot = cell->ground_point;
    if (part->flags & RTS_FRAME_FLIP_X) pivot.x = cell->rect.w - pivot.x;
    ivec2_t at = {(int)lroundf(ctx->anchor.x) + unit->core.render_offset.x - pivot.x,
                  (int)lroundf(ctx->anchor.y) + L_ScreenDY(unit->core.render_offset.y) - pivot.y};
    V_DrawBlockTranslucent(at, glow.images[part->cell].indices,
                           (isize2_t){cell->rect.w, cell->rect.h}, cell->rect.w,
                           glow.indexed_blend_table, part->flags & RTS_FRAME_FLIP_X ? V_FLIP_X : 0);
}

void sc_draw_overlays(const unitoverlaycontext_t *ctx) {
    draw_warp_overlay(ctx);
    draw_glow(ctx);
    sc_draw_spell_overlays(ctx);
    sc_draw_status_bars(ctx);
    draw_spark(ctx);
}

void sc_draw_world_overlays(const unitoverlaycontext_t *ctx) {
    draw_warp_overlay(ctx);
    draw_glow(ctx);
    sc_draw_spell_overlays(ctx);
    draw_spark(ctx);
}
