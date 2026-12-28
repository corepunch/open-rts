#include "dark-colony.h"
#include "dc_local.h"
#include "info.h"
#include "gamestat.h"

#include <math.h>
#include <limits.h>
#include <string.h>
#include <strings.h>

// a FIN can contain several native types with distinct standing poses
static ivec2_t selection_origins[GAMESTAT_UNIT_COUNT];

static ivec2_t standing_origin(const char *stem, const dc_fin_t *fin, const spritecache_t *cache)        {
    // 0x4389af uses attachment 6 when present. Otherwise 0x4239f0
    // unions the native cell extents across all standing directions.
    int top = INT_MAX;
    for (int d = 0; d < 32; ++d) {
        const dc_fin_label_t *label = DC_FINLabel(fin, M_va("%sSTAND%d", stem, d));
        if (!label) {
            continue;
        }
        int start = SDL_SwapLE16(label->start);
        int end   = SDL_SwapLE16(label->end);
        if (start > end || end >= SDL_SwapLE16(fin->header->frame_count)) {
            continue;
        }
        const dc_fin_point_t *point = &fin->frames[start].points[6];
        if (!d && strncmp(point->name, "NONAME", sizeof(point->name))) {
            return (ivec2_t){(int16_t)SDL_SwapLE16(point->x), (int16_t)SDL_SwapLE16(point->y)};
        }
        for (int f = start; f <= end; ++f) {
            for (int p = 0; p < SDL_SwapLE16(fin->frames[f].part_count); ++p) {
                const dc_fin_command_t *part   = &fin->frame_commands[f][p];
                const spritesheet_t    *source = R_CacheLookup(cache, M_va("%.8s", part->sprite));
                if (!source) {
                    source = R_CacheLookup(cache, M_va("SPRITES/%.8s.SPR", part->sprite));
                }
                int cell = (int16_t)SDL_SwapLE16(part->cell);
                if (!source || cell < 0 || cell >= source->numimages) {
                    continue;
                }
                int y = (int16_t)SDL_SwapLE16(part->offset.y) - source->cells[cell].rect.h;
                if (y < top) {
                    top = y;
                }
            }
        }
    }
    return (ivec2_t){0, top == INT_MAX ? 0 : top};
}

void           DC_LoadSelectionOrigin(const char *stem, const dc_fin_t *fin, const spritecache_t *cache) {
    if (!fin->header) {
        return;
    }
    for (int type = 0; type < GAMESTAT_UNIT_COUNT; ++type) {
        const DcGamestatUnit *row   = &dc_gamestat_units[type];
        int                   actor = DC_ScenarioActor(type, row->values[GAMESTAT_UNIT_RACE]);
        if (actor && !strcasecmp(stem, sprnames[states[mobjinfo[actor].spawnstate].sprite])) {
            selection_origins[type] = standing_origin(row->sprite, fin, cache);
        }
    }
}

static void    draw_marker(const spritesheet_t *client, int frame, ivec2_t position)                     {
    if (frame < 0 || frame >= client->numimages) {
        return;
    }
    irect_t cell = client->cells[frame].rect;
    irect_t dst  = {position.x, position.y, cell.w, cell.h};
    R_DrawSprite(client, frame, -1, NULL, &dst, 0, 16);
}

void           DC_DrawUnitOverlays(const unitoverlaycontext_t *ctx)                                      {
    const mobj_t *unit = ctx->unit;
    if (!(unit->traits & MF_SELECTABLE) || unit->hp <= 0 || unit->max_hp <= 0 || !ctx->cache || !ctx->cache->ui) {
        return;
    }
    const DcGamestatUnit *type     = unit->native_type_id < GAMESTAT_UNIT_COUNT ? &dc_gamestat_units[unit->native_type_id] : NULL;
    unsigned              flags    = type ? type->values[23] : 0;
    bool                  selected = P_MobjIsSelected(unit) || DC_Highlighted(unit);
    if (!selected && !(flags & 4)) {
        return;
    }
    const spritesheet_t *client = R_CacheLookup(ctx->cache->ui, ctx->game_info->selection_marker.image);
    if (!client || !client->numimages) {
        return;
    }
    ivec2_t anchor = {(int)lroundf(ctx->anchor.x), (int)lroundf(ctx->anchor.y)};
    if (level.native_data && ctx->game_info->draw_position && ctx->app) {
        // cl_world_to_screen 0x40c685 truncates the signed distance
        // from the view center before adding the CLIENT origin.
        irect_t view   = G_WorldViewport(ctx->app);
        ivec2_t center = {view.x + view.w / 2, view.y + view.h / 2};
        fvec2_t at;
        R_MapPositionToScreen(ctx->app, &level, DC_ViewPosition(unit), &at.x, &at.y);
        anchor.x = center.x + (int)(at.x - center.x);
        anchor.y = center.y + (int)(at.y - center.y);
    }
    ivec2_t offset = {unit->core.render_offset.x, L_ScreenDY(unit->core.render_offset.y)};
    ivec2_t origin = type ? ivec2_add(ivec2_add(anchor, selection_origins[unit->native_type_id]), offset) : (ivec2_t){anchor.x, ctx->bounds.y};
    irect_t first  = client->cells[0].rect;
    origin = ivec2_sub(origin, (ivec2_t){first.w / 2, first.h});
    int rank = (flags & 0x70) >> 4;
    /* 0x43349e / 0x433753: the rank badge persists independently of selection. */
    if (flags & 4) {
        draw_marker(client, (type->values[GAMESTAT_UNIT_RACE] == 0 ? 35 : 47) + rank, ivec2_add(origin, (ivec2_t){0, -3 * rank}));
    }
    if (!selected) {
        return;
    }
    int     health = (int)((int64_t)unit->hp * 100 / unit->max_hp);
    int     color  = health > 80 ? 0 : health > 60 ? 1 : health > 40 ? 2 : health > 20 ? 3 : 4;
    int     frame  = color + ((flags & 2) ? 5 : (flags & 4) ? 10 : 0);
    ivec2_t marker = {0, (flags & 4) ? -8 - 3 * rank : -2};
    draw_marker(client, frame, ivec2_add(origin, marker));
    /* 0x433857: commander ability meter above the star and rank badge. */
    if (flags & 8) {
        int meter = unit->ability_charge * 9 / 32;
        draw_marker(client, 15 + SDL_min(meter, 9), ivec2_add(origin, (ivec2_t){0, -12 - 3 * rank}));
    }
}
