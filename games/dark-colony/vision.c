#include "dc_local.h"
#include "info.h"
#include <math.h>
#include <stdlib.h>

// EXP perv_register_building 0x475863. The low three bits select a
// team. The upper bits index the six stand poses in registration order.
enum {
    DC_SEEN_SHIFT = 10,
    DC_SEEN_TEAM  = DC_PLAYER_COUNT - 1,
    DC_SEEN_BITS  = 0xff << DC_SEEN_SHIFT,

    DC_SEEN_SITE  = 1,
    DC_SEEN_VENT,
    DC_SEEN_TURRET,
    DC_SEEN_XENO,
    DC_SEEN_EXPL,
    DC_SEEN_SLUG,
    DC_SEEN_CITY,
    DC_SEEN_HUMAN_TOWER = DC_SEEN_CITY + MT_ALIEN_RSCHIVE - MT_EXCOPOD + 1,
    DC_SEEN_GRAY_TOWER
};

static const uint16_t pictures[] = {
    [DC_SEEN_SITE]   = MT_RESEARCH_SITE,
    [DC_SEEN_VENT]   = MT_VENT,
    [DC_SEEN_TURRET] = MT_MOBILE_TOWER,
    [DC_SEEN_XENO]   = MT_XENO_TOWER,
    [DC_SEEN_EXPL]   = MT_EXPLOITER,
    [DC_SEEN_SLUG]   = MT_SLUG
};

static bool     research_bay(void)                                                                              {
    for (thinker_t *p = thinkercap.next; p && p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function == P_MobjThinker && !unit->remove && unit->hp > 0 && unit->owner == consoleplayer && (unit->type_id == MT_RSCHPOD || unit->type_id == MT_ALIEN_RSCHIVE)) {
            return true;
        }
    }
    return false;
}

static bool     city(unsigned type)                                                                             {
    return (type >= MT_EXCOPOD && type <= MT_ALIEN_RSCHIVE) || type == MT_CITY_TOWER || type == MT_PIMPTOWR;
}

// EXP building_visible 0x45f278 tests each square, including the
// tower's visual footprint. The tower itself does not block movement.
static uint32_t city_sight(const mobj_t *unit)                                                                  {
    irect_t bounds = DC_OccupiedBounds(unit);
    if (!bounds.w) {
        ivec2_t at = DC_OccupiedPosition(unit);
        bounds     = (irect_t){at.x - 1, at.y - 2, 2, 2};
    }
    uint32_t viewers = 0;
    for (int y = bounds.y; y < bounds.y + bounds.h; ++y) {
        for (int x = bounds.x; x < bounds.x + bounds.w; ++x) {
            if (L_Contains(&level, x, y)) {
                viewers |= level.sight.cells[L_Index(&level, x, y)];
            }
        }
    }
    return viewers;
}

bool            DC_TargetVisible(const mobj_t *unit, const mobj_t *target)                                      {
    if (!level.native_data || !level.sight.cells || unit->team >= DC_PLAYER_COUNT || (target->traits & MF_CLOAKED)) {
        return P_VisibleTo(unit, target);
    }
    uint32_t mask = level.sight.allies[unit->team];
    if (city(target->type_id)) {
        return (city_sight(target) & mask) != 0;
    }
    ivec2_t at = DC_OccupiedPosition(target);
    return L_Contains(&level, at.x, at.y) && (level.sight.cells[L_Index(&level, at.x, at.y)] & mask);
}

static bool     visible(const mobj_t *unit, bool in_sight)                                                      {
    if (city(unit->type_id)) {
        return (city_sight(unit) & level.sight.allies[consoleplayer]) != 0;
    }
    return in_sight && (unit->type_id != MT_RESEARCH_SITE || research_bay());
}

static unsigned picture(const mobj_t *unit)                                                                     {
    switch (unit->type_id) {
    case MT_VENT: {
        int index = unit->resource_vent_index;
        return (unsigned)index < (unsigned)level.resource_vent_count && level.resource_vents[index].active ? DC_SEEN_VENT : 0;
    }
    case MT_RESEARCH_SITE: return DC_SEEN_SITE;
    case MT_MOBILE_TOWER:  return DC_SEEN_TURRET;
    case MT_XENO_TOWER:    return DC_SEEN_XENO;
    case MT_EXPLOITER:     return unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED ? DC_SEEN_EXPL : 0;
    case MT_SLUG:          return unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED   ? DC_SEEN_SLUG : 0;
    default:               return 0;
    }
}

// EXP perv_set_ghost 0x475989 runs at the end of each visibility sweep.
// draw_sprites 0x44ff01 stores a city's last visible type separately
// at team +0xc24. Keep it with the module through unseen upgrades.
static void     observe(void)                                                                                   {
    // a lock reveals only the attacker's own cell (EXP do_object_vision,
    // slot +0x10). This is separate from sharing the attacker's sight.
    for (thinker_t *p = thinkercap.next; p && p != &thinkercap; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (!DC_DynamicSlot(unit) || unit->team >= DC_PLAYER_COUNT || unit->native_type_id == DC_TYPE_RESEARCH_SITE || !unit->special.spotted_for || unit->special.spotted_by >= DC_PLAYER_COUNT) {
            continue;
        }
        ivec2_t at = fixed2_cell(fixed3_xy(unit->core.position));
        if (L_Contains(&level, at.x, at.y)) {
            unsigned viewer = unit->special.spotted_by;
            level.sight.cells[L_Index(&level, at.x, at.y)] |= (DC_PLAYER_SIGHT >> viewer) | (viewer == (unsigned)consoleplayer ? SIGHT_EXPLORED : 0);
        }
    }
    for (thinker_t *p = thinkercap.next; p && p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || (unit->hp <= 0 && unit->type_id != MT_VENT)) {
            continue;
        }
        if (city(unit->type_id)) {
            uint32_t viewers = city_sight(unit);
            for (int team = 0; team < DC_PLAYER_COUNT; ++team) {
                if (viewers & level.sight.allies[team]) {
                    unit->special.seen_city[team] = unit->type_id;
                }
            }
            continue;
        }
        unsigned code = picture(unit);
        if (!code) {
            continue;
        }
        ivec2_t at = DC_OccupiedPosition(unit);
        if (!L_Contains(&level, at.x, at.y)) {
            continue;
        }
        uint32_t *cell = &level.sight.cells[L_Index(&level, at.x, at.y)];
        if (!(*cell & level.sight.allies[consoleplayer])) {
            continue;
        }
        if (code == DC_SEEN_VENT && (*cell & DC_SEEN_BITS)) {
            continue;
        }
        *cell = (*cell & ~DC_SEEN_BITS) | ((code * DC_PLAYER_COUNT + (unit->team & DC_SEEN_TEAM)) << DC_SEEN_SHIFT);
    }
}

static void     remember(sightmemory_t *image, unsigned type, unsigned team, fixed3_t position, ivec2_t offset) {
    int state = mobjinfo[type].spawnstate;
    if (type == MT_EXPLOITER || type == MT_SLUG) {
        state = type == MT_EXPLOITER ? S_EXPL_WORK1 : S_SLUG_WORK1;
    }
    *image = (sightmemory_t){
        .type_id = type, .team = team, .owner = team,
        .core = {.position = position, .render_offset = offset, .state_id = state, .sprite_id = states[state].sprite, .frame = states[state].frame, .render_intensity = 16}
    };
}

// EXP draw_sprites 0x44ff01 uses stand frame zero, never the current
// attack, animation, charge or remaining resource amount under fog.
static int      recall(sightmemory_t *images, int capacity)                                                     {
    if (!level.sight.cells || (unsigned)consoleplayer >= DC_PLAYER_COUNT) {
        return 0;
    }
    int count = 0;
    for (int i = 0; i < level.width * level.height && count < capacity; ++i) {
        uint32_t cell = level.sight.cells[i];
        if (!(cell & DC_SEEN_BITS) || !(cell & SIGHT_EXPLORED) || (cell & level.sight.allies[consoleplayer])) {
            continue;
        }
        unsigned key  = (cell & DC_SEEN_BITS) >> DC_SEEN_SHIFT;
        unsigned code = key / DC_PLAYER_COUNT;
        if (!code || code >= DC_SEEN_CITY || (code == DC_SEEN_SITE && !research_bay())) {
            continue;
        }
        ivec2_t at = {i % level.width, i / level.width};
        remember(&images[count++], pictures[code], key & DC_SEEN_TEAM, fixed3_from_fixed2(fixed2_cell_center(at), 0), (ivec2_t){0});
    }
    for (thinker_t *p = thinkercap.next; p && p != &thinkercap && count < capacity; p = p->next) {
        const mobj_t *unit = (const mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || !city(unit->type_id) || (city_sight(unit) & level.sight.allies[consoleplayer])) {
            continue;
        }
        unsigned type = unit->special.seen_city[consoleplayer];
        if (city(type)) {
            remember(&images[count++], type, unit->team, unit->core.position, unit->core.render_offset);
            continue;
        }
        // older ORTSDC1 saves encoded the city in the viewer's cell
        ivec2_t at = DC_OccupiedPosition(unit);
        if (!L_Contains(&level, at.x, at.y)) {
            continue;
        }
        unsigned key  = (level.sight.cells[L_Index(&level, at.x, at.y)] & DC_SEEN_BITS) >> DC_SEEN_SHIFT;
        unsigned code = key / DC_PLAYER_COUNT;
        type = code == DC_SEEN_HUMAN_TOWER ? MT_CITY_TOWER : code == DC_SEEN_GRAY_TOWER ? MT_PIMPTOWR : MT_EXCOPOD + code - DC_SEEN_CITY;
        if (code >= DC_SEEN_CITY && code <= DC_SEEN_GRAY_TOWER && city(type) && (key & DC_SEEN_TEAM) == unit->team) {
            remember(&images[count++], type, unit->team, unit->core.position, unit->core.render_offset);
        }
    }
    return count;
}

// EXP drawspritelist 0x474f5b adds layer three to the terrain light
// plane before drawing solid sprites. Allocate it only for lit views.
static uint8_t *light_plane;
static size_t   light_capacity;

void                  DC_FreeLighting(void)                                                                                            {
    free(light_plane);
    light_plane    = NULL;
    light_capacity = 0;
}

static void           add_light(const app_t *app, const level_t *map, const spritecache_t *cache, const mobjcore_t *core, bool *lit)   {
    const spritesheet_t *sheet = R_StateSprite(cache, gameinfo, core->sprite_id, core->sprite_name);
    if (!sheet || (unsigned)core->frame >= (unsigned)sheet->spritedef.numframes || !sheet->spritedef.spriteframes) {
        return;
    }
    const spriteframe_t *frame = &sheet->spritedef.spriteframes[core->frame];
    if (!frame->directions || !frame->rotations) {
        return;
    }
    int direction = angle_to_direction(core->angle, frame->rotations, ANG90, false);
    for (const spritelayer_t *part = frame->directions[direction].layers; part && part->sprite_name[0]; ++part) {
        if (part->layer != 3) {
            continue;
        }
        const spritesheet_t *source = part->sprite_name[0] == '.' ? sheet : R_CacheLookup(cache, M_va("SPRITES/%s.SPR", part->sprite_name));
        if (!source || (unsigned)part->cell >= (unsigned)source->numimages || !source->images || !source->cells || !source->images[part->cell].indices) {
            continue;
        }
        const spritecell_t *cell = &source->cells[part->cell];
        float sx, sy;
        R_MapPositionToScreen(app, map, core->position, &sx, &sy);
        bool flip   = (part->flags & RTS_FRAME_FLIP_X) != 0;
        int  left   = (int)lroundf(sx) + core->render_offset.x + part->offset.x + (flip ? 1 : cell->displacement.x);
        int  top    = (int)lroundf(sy) - core->render_offset.y + part->offset.y - cell->rect.h;
        int  right  = SDL_min(left + cell->rect.w, screens[0].w);
        int  bottom = SDL_min(top + cell->rect.h, screens[0].h);
        if (left >= right || top >= bottom || right <= 0 || bottom <= 0) {
            continue;
        }
        if (!*lit) {
            size_t bytes = (size_t)screens[0].w * screens[0].h;
            if (bytes > light_capacity) {
                uint8_t *pixels = realloc(light_plane, bytes);
                if (!pixels) {
                    return;
                }
                light_plane    = pixels;
                light_capacity = bytes;
            }
            memset(light_plane, 0, bytes);
            *lit = true;
        }
        for (int y = SDL_max(top, 0); y < bottom; ++y) {
            const uint8_t *src = source->images[part->cell].indices + (size_t)(y - top) * cell->rect.w;
            uint8_t       *dst = light_plane + (size_t)y * screens[0].w;
            for (int x = SDL_max(left, 0); x < right; ++x) {
                int i = flip ? cell->rect.w - 1 - (x - left) : x - left;
                dst[x] = SDL_min(255, dst[x] + src[i]);
            }
        }
    }
}

static const uint8_t *ground_lights(const app_t *app, const level_t *map, mobj_t *const *units, int count, const spritecache_t *cache) {
    if (!cache || gamesettings.detail < gameinfo->blend_detail_min) {
        return NULL;
    }
    bool                 lit    = false;
    const sightmemory_t *images = NULL;
    int                  known  = P_SightMemory(&images);
    for (int i = 0; i < known; ++i) {
        mobjcore_t core = images[i].core;
        core.position.y += FIXED_ONE / 32;
        add_light(app, map, cache, &core, &lit);
    }
    for (int i = 0; i < count; ++i) {
        const mobj_t *unit = units[i];
        if ((unit->traits & MF_RENDERABLE) && P_VisibleToPlayer(unit)) {
            mobjcore_t core = unit->core;
            core.position = gameinfo->draw_position(unit);
            add_light(app, map, cache, &core, &lit);
        }
    }
    return lit ? light_plane : NULL;
}

int        DC_TeamColor(unsigned team)    {
    return level.native_data && team < DC_PLAYER_COUNT ? level.player_colors[team] : (int)team;
}

static int palette(const mobj_t *unit)    {
    return DC_TeamColor(unit->type_id == MT_DROPSHIP ? unit->owner : unit->team);
}

void       DC_InitSight(gameinfo_t *game) {
    game->mobj_palette  = palette;
    game->sprite_colors = DC_SpriteColors;
    game->ground_lights = ground_lights;
    game->sight_history = DC_SEEN_BITS;
    game->observe_sight = observe;
    game->recall_sight  = recall;
    game->viewer_sight  = visible;
}
