#include "engine.h"
#include "p_sight_data.h"
#ifdef RTS_MODULE_WARCRAFT_2
#include "w2_local.h"
#endif
#include <stdlib.h>

/* MEMORY_STRUCTURES: the local player's picture of fogged enemy structures. */
enum { SIGHT_MEMORY_MAX = 1024 };
static sightmemory_t memory[SIGHT_MEMORY_MAX];
static int memory_count;

int P_SightMemory(const sightmemory_t **out) {
    if (gameinfo && gameinfo->recall_sight) {
        memory_count = gameinfo->recall_sight(memory, SIGHT_MEMORY_MAX);
    }
    if (out) {
        *out = memory;
    }
    return memory_count;
}

static bool is_structure(const mobj_t *mobj) {
#ifdef RTS_MODULE_WARCRAFT_2
    if (mobj->type_id > W2_TYPE_COUNT || !(mobjinfo[mobj->type_id].w2.attributes & W2_VISIBLE_UNDER_FOG)) {
        return false;
    }
#endif
    return mobj->info && mobj->info->footprint.w > 0 && !(mobj->traits & (MF_MOBILE | MF_MISSILE | MF_NOBLOCKMAP));
}

static bool cell_in_sight(fixed3_t position) {
    ivec2_t cell = {position.x >> FIXED_FRAC_BITS, position.y >> FIXED_FRAC_BITS};
    return L_Contains(&level, cell.x, cell.y) &&
        (level.sight.cells[L_Index(&level, cell.x, cell.y)] & level.sight.allies[consoleplayer]) != 0;
}

/* Forget what is in sight again, then remember every other side's structure in sight now. */
static void update_memory(void) {
#ifdef RTS_MODULE_WARCRAFT_2
    if (W2_Legacy() || consoleplayer < 0 || consoleplayer >= 8) {
#else
    if (R_Policy()->memory != MEMORY_STRUCTURES || consoleplayer < 0 || consoleplayer >= 8) {
#endif
        memory_count = 0;
        return;
    }
    int kept = 0;
    for (int i = 0; i < memory_count; ++i)
        if (!cell_in_sight(memory[i].core.position)) memory[kept++] = memory[i];
    memory_count = kept;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *mobj = (const mobj_t *)th;
        if (mobj->remove || mobj->hp <= 0 || !is_structure(mobj) || mobj->owner == consoleplayer ||
#ifndef RTS_MODULE_WARCRAFT_2
            (mobj->team < 8 && (level.sight.allies[consoleplayer] & (UINT32_C(0x40000000) >> mobj->team))) ||
#endif
            !P_VisibleToPlayer(mobj) || memory_count >= SIGHT_MEMORY_MAX) continue;
        memory[memory_count++] = (sightmemory_t){
            .id = mobj->id, .type_id = mobj->type_id, .owner = mobj->owner, .team = mobj->team,
            .hp = mobj->hp, .max_hp = mobj->max_hp, .aim = mobj->attack.aim, .core = mobj->core};
    }
}

#ifdef RTS_MODULE_WARCRAFT_2
/* only the last observed picture belongs to this viewer. No pointer,
 * live production state or amount of gold is part of the picture. */
typedef struct {
    fixed2_t position;
    uint32_t id;
    uint16_t type, sprite, frame;
    uint8_t  owner, team;
} remembered_t;

size_t w2_save_memory(uint8_t *out) {
    if (out) {
        for (int i = 0; i < memory_count; ++i) {
            const sightmemory_t *m    = &memory[i];
            remembered_t         item = {fixed3_xy(m->core.position), m->id, m->type_id, m->core.sprite_id, m->core.frame, m->owner, m->team};
            memcpy(out + i * sizeof(item), &item, sizeof(item));
        }
    }
    return memory_count * sizeof(remembered_t);
}

bool   w2_load_memory(const uint8_t *in, size_t bytes, bool apply) {
    if (bytes % sizeof(remembered_t) || bytes / sizeof(remembered_t) > SIGHT_MEMORY_MAX) {
        return false;
    }
    int count = (int)(bytes / sizeof(remembered_t));
    for (int i = 0; i < count; ++i) {
        remembered_t item;
        memcpy(&item, in + i * sizeof(item), sizeof(item));
        if (!item.id || !item.type || item.type > W2_TYPE_COUNT || !(mobjinfo[item.type].w2.attributes & W2_VISIBLE_UNDER_FOG) || item.owner >= 16 || item.team >= 16 || item.sprite >= W2_SPRITE_COUNT) {
            return false;
        }
        ivec2_t cell = fixed2_cell(item.position);
        if (!L_Contains(&level, cell.x, cell.y)) {
            return false;
        }
        if (apply) {
            memory[i] = (sightmemory_t){.id = item.id, .type_id = item.type, .owner = item.owner, .team = item.team,
                .core = {.position = fixed3_from_fixed2(item.position, 0), .sprite_id = item.sprite, .frame = item.frame, .angle = ANG270, .render_intensity = 16}};
        }
    }
    if (apply) {
        memory_count = count;
    }
    return true;
}

void   w2_refresh_memory(bool old) {
    if (old && !G_Resyncing()) {
        memory_count = 0;
        /* old saves have explored tiles but no enemy history. Restore only
         * known natural mines using the idle frame, never guess enemy bases. */
        if (!level.w2_match.setup.reveal && !W2_Legacy()) {
            for (thinker_t *th = thinkercap.next; th != &thinkercap && memory_count < SIGHT_MEMORY_MAX; th = th->next) {
                const mobj_t *unit = (const mobj_t *)th;
                if (th->function != P_MobjThinker || unit->type_id != MT_GOLD_MINE || unit->remove || unit->hp <= 0) {
                    continue;
                }
                ivec2_t cell = fixed2_cell(fixed3_xy(unit->core.position));
                if (P_SightBrightness(&level, cell) == 10) {
                    sightmemory_t *mine = &memory[memory_count++];
                    *mine = (sightmemory_t){.id = unit->id, .type_id = MT_GOLD_MINE, .owner = unit->owner, .team = unit->team, .core = unit->core};
                    mine->core.frame = 0;
                }
            }
        }
    }
    if (G_Resyncing() && !net_checkpoint) {
        int kept = 0;
        for (int i = 0; i < memory_count; ++i) {
            if (P_SightBrightness(&level, fixed2_cell(fixed3_xy(memory[i].core.position))) > 0) {
                memory[kept++] = memory[i];
            }
        }
        memory_count = kept;
    }
    if (old) {
        update_memory();
    }
}

static uint32_t known_by[8];
#endif

bool P_InitSight(void) {
#ifdef RTS_MODULE_WARCRAFT_2
    memset(known_by, 0, sizeof(known_by));
#endif
    memory_count = 0;
    if (level.width <= 0 || level.height <= 0 ||
        (size_t)level.width > SIZE_MAX / sizeof(uint32_t) / (size_t)level.height)
        return false;
    if (!level.sight.cells)
        level.sight.cells = calloc((size_t)level.width * level.height, sizeof(uint32_t));
    for (int team = 0; team < 8; ++team)
        level.sight.allies[team] |= UINT32_C(0x40000000) >> team;
    return level.sight.cells != NULL;
}

#ifdef RTS_MODULE_WARCRAFT_2
/* bits 8..15 retain every player's explored tiles. Bit 31 is the
 * local projection used by the renderer and by earlier saves. */
#define W2_KNOWN UINT32_C(0xff00)

bool W2_Explored(int owner, int x, int y) {
    return (unsigned)owner < 8 && L_Contains(&level, x, y) && level.sight.cells && (level.sight.cells[L_Index(&level, x, y)] & (UINT32_C(0x8000) >> owner));
}

void W2_RefreshExplored(void) {
    if (!level.sight.cells || (unsigned)consoleplayer >= 8 || W2_Legacy()) {
        return;
    }
    uint32_t mask = UINT32_C(0x8000) >> consoleplayer;
    for (int i = 0; i < level.width * level.height; ++i) {
        uint32_t bits = level.sight.cells[i] & ~SIGHT_EXPLORED;
        level.sight.cells[i] = bits | (bits & mask ? SIGHT_EXPLORED : 0);
    }
}
#endif

static void reveal_sight(ivec2_t origin, int radius, uint32_t mask, bool airborne, bool detector) {
    if (!level.sight.cells || radius < 1) return;
    uint32_t explored = mask & level.sight.allies[consoleplayer] ? SIGHT_EXPLORED : 0;
    /* Low eight bits hold this pass's detector teams. They share the cell
     * footprint, including near-only cells, without scanning every object
     * from every visited tile. Current sight remains in bits 23..30. */
    if (detector) explored |= mask >> 23;
#ifdef RTS_MODULE_WARCRAFT_2
    /* CD 0x82004 selects a square mask with zero, one or two corners
     * clipped per axis. The larger temporary vision spell uses the radial path. */
    if (!W2_Legacy()) {
        explored |= mask >> 15;
        for (int team = 0; team < 8; ++team) {
            if (mask & (UINT32_C(0x40000000) >> team)) {
                explored |= known_by[team];
            }
        }
    }
    if (W2_Legacy() && radius <= 9) {
        int clip = (radius >= 2) + (radius >= 5);
        for (int dy = -radius; dy <= radius; ++dy) {
            int cut  = abs(dy) + clip - radius;
            int span = radius - (cut > 0 ? cut : 0);
            for (int dx = -span; dx <= span; ++dx) {
                int x = origin.x + dx;
                int y = origin.y + dy;
                if (L_Contains(&level, x, y)) {
                    level.sight.cells[L_Index(&level, x, y)] |= explored | mask;
                }
            }
        }
        return;
    }
#endif
    if (R_Policy()->sight == SIGHT_RADIAL) {
        /* Stratagus ProceedSimpleRadial: a cell is inside when
         * dx^2 + dy^2 < (radius + 1)^2. The Dark Colony ray table stops at
         * radius^2 and keeps only (0, ±radius) and (±radius, 0) on each axis.
         * All four of that cell's shroud corners are hidden, TiledFogTable[15]
         * is the empty mask, and the cell stays fully lit. */
        int limit = (radius + 1) * (radius + 1);
        for (int dy = -radius; dy <= radius; ++dy) {
            int dy2 = dy * dy;
            for (int dx = -radius; dx <= radius; ++dx) {
                if (dx * dx + dy2 >= limit) continue;
                ivec2_t cell = {origin.x + dx, origin.y + dy};
                if (!L_Contains(&level, cell.x, cell.y)) continue;
                level.sight.cells[L_Index(&level, cell.x, cell.y)] |= explored | mask;
            }
        }
        return;
    }
    uint32_t forget = gameinfo && (explored & SIGHT_EXPLORED) ? gameinfo->sight_history : 0;
    if (radius > SIGHT_MAX_RADIUS) return;
    int distance = radius * radius;
    bool clipped = origin.x < radius || origin.y < radius ||
        origin.x >= level.width - radius || origin.y >= level.height - radius;
    int base = L_Index(&level, origin.x, origin.y);
    /* DC.EXE 0x4458d0: a blocked branch ends after revealing its own cell.
     * The near-only flag suppresses current sight at depth >= 2, but still
     * allows the local player to discover terrain. Flying sight skips pruning. */
    for (size_t i = 0; i < sizeof(sightnodes) / sizeof(*sightnodes);) {
        ivec2_t offset = sightnodes[i].offset;
        if (sightnodes[i].distance > distance) {
            i = sightnodes[i].end;
            continue;
        }
        if (clipped) {
            ivec2_t cell = ivec2_add(origin, offset);
            if (!L_Contains(&level, cell.x, cell.y)) { i = sightnodes[i].end; continue; }
        }
        int index = base + L_Index(&level, offset.x, offset.y);
        uint16_t flags = level.tile_flags ? level.tile_flags[index] : MAP_SIGHT_PASS;
        level.sight.cells[index] = (level.sight.cells[index] & ~forget) | explored;
        if (!(flags & MAP_SIGHT_NEAR) || sightnodes[i].depth < 2) {
            level.sight.cells[index] |= mask;
        }
        i = airborne || (flags & MAP_SIGHT_PASS) ? i + 1 : sightnodes[i].end;
    }
}

void P_RevealSight(ivec2_t origin, int radius, uint32_t mask, bool airborne) {
    reveal_sight(origin, radius, mask, airborne, false);
}

void P_UpdateSight(void) {
    if (!level.sight.cells) return;
    size_t count = (size_t)level.width * level.height;
#ifdef RTS_MODULE_WARCRAFT_2
    if (!W2_Legacy()) {
        for (int team = 0; team < 8; ++team) {
            known_by[team] = 0;
            for (int viewer = 0; viewer < 8; ++viewer) {
                if (level.sight.allies[viewer] & (UINT32_C(0x40000000) >> team)) {
                    known_by[team] |= UINT32_C(0x8000) >> viewer;
                }
            }
        }
        if (level.w2_match.setup.reveal == 2) {
            for (size_t i = 0; i < count; ++i) {
                level.sight.cells[i] = SIGHT_EXPLORED | W2_KNOWN | UINT32_C(0x7f800000);
            }
            memory_count = 0;
            return;
        }
    }
#endif
    if (R_Policy()->sight == SIGHT_OPEN) {
        for (size_t i = 0; i < count; ++i) level.sight.cells[i] = SIGHT_EXPLORED | UINT32_C(0x7f800000);
        memory_count = 0;
        return;
    }
#ifdef RTS_MODULE_WARCRAFT_2
    if (!W2_Legacy()) {
        uint32_t known = level.w2_match.setup.reveal ? W2_KNOWN | SIGHT_EXPLORED : 0;
        for (size_t i = 0; i < count; ++i) {
            level.sight.cells[i] = (level.sight.cells[i] & (SIGHT_EXPLORED | W2_KNOWN)) | known;
        }
    } else
#endif
    {
        uint32_t keep = SIGHT_EXPLORED | (gameinfo ? gameinfo->sight_history : 0);
        for (size_t i = 0; i < count; ++i) {
            level.sight.cells[i] &= keep;
        }
    }
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (actor->remove || (actor->hp <= 0 && !(actor->traits & MF_CORPSE_SIGHT)) || !actor->info || actor->team >= 8) {
            continue;
        }
        bool unfinished_foundation = false;
#ifdef RTS_MODULE_STARCRAFT
        const production_t *production = actor->production;
        unfinished_foundation = !(actor->traits & MF_FLY) && production &&
            production->placed && production->product_class == RTS_PRODUCT_BUILDING &&
            production->actor_id == actor->type_id;
        if (!G_ModelUnitReady(actor) && !unfinished_foundation) continue;
#endif
        int radius = (level.daylight.weight * actor->info->sight.night +
                      (256 - level.daylight.weight) * actor->info->sight.day) >> 8;
        /* Engine default for games whose sight stats have not yet been ported;
         * the game's hook may still set its own. */
        if (!actor->info->sight.day && !actor->info->sight.night &&
            (actor->traits & MF_SELECTABLE) && !(actor->traits & MF_NOBLOCKMAP)) radius = 7;
        if (!G_SightRadius(actor, &radius)) continue;
#ifdef RTS_MODULE_STARCRAFT
        if (unfinished_foundation) radius = 4;
#endif
        ivec2_t origin = {actor->core.position.x >> FIXED_FRAC_BITS, actor->core.position.y >> FIXED_FRAC_BITS};
#ifdef RTS_MODULE_WARCRAFT_2
        /* 0x44884 reveals from the mine centre instead of the worker's entry tile */
        if (actor->harvest.phase == HARVEST_PHASE_MINING && !actor->harvest.resource_type && (unsigned)actor->harvest.target < (unsigned)level.resource_vent_count) {
            origin = fixed2_cell(level.resource_vents[actor->harvest.target].attachment);
        }
#endif
        uint32_t mask = UINT32_C(0x40000000) >> actor->team;
        if (gameinfo && gameinfo->sight_teams) mask |= gameinfo->sight_teams(actor);
        bool airborne = actor->info->sight.airborne || (actor->traits & MF_FLY);
        bool detector = !unfinished_foundation && (actor->traits & MF_DETECTOR);
        isize2_t foot = actor->info->footprint;
        if (actor->info->sight_from_footprint && foot.w > 0 && foot.h > 0) {
            /* reveal from each cell for games that opt into footprint sight */
            fixed2_t centre = fixed3_xy(actor->core.position);
            ivec2_t corner = fixed2_footprint_corner(centre, foot);
            for (int y = 0; y < foot.h; ++y)
                for (int x = 0; x < foot.w; ++x) {
                    ivec2_t cell = {corner.x + x, corner.y + y};
                    if (L_Contains(&level, cell.x, cell.y))
                        reveal_sight(cell, radius, mask, airborne, detector);
                }
            continue;
        }
        reveal_sight(origin, radius, mask, airborne, detector);
    }
#ifdef RTS_MODULE_WARCRAFT_2
    if (level.w2_match.setup.fog && !W2_Legacy()) {
        for (size_t i = 0; i < count; ++i) {
            level.sight.cells[i] |= (level.sight.cells[i] & W2_KNOWN) << 15;
        }
    }
#endif
    if (gameinfo && gameinfo->observe_sight && (unsigned)consoleplayer < 8) {
        gameinfo->observe_sight();
    } else {
        update_memory();
    }
}

int P_SightBrightness(const level_t *map, ivec2_t cell) {
    if (!map->sight.cells) return 16;
    if (!L_Contains(map, cell.x, cell.y)) return 0;
    uint32_t bits = map->sight.cells[L_Index(map, cell.x, cell.y)];
    if (!(bits & SIGHT_EXPLORED)) return 0;
    return bits & map->sight.allies[consoleplayer] ? 16 : 10;
}

static uint32_t object_sight(const mobj_t *mobj) {
    ivec2_t cell = {mobj->core.position.x >> FIXED_FRAC_BITS, mobj->core.position.y >> FIXED_FRAC_BITS};
    return L_Contains(&level, cell.x, cell.y) ?
        level.sight.cells[L_Index(&level, cell.x, cell.y)] : 0;
}

uint32_t P_Detectors(const mobj_t *mobj) {
    return level.sight.cells ? (object_sight(mobj) & 255) << 23 : 0;
}

/* A cloaked mobj shows to its owner, to teams sharing its owner's sight
 * and to teams whose detectors cover it (Dark Colony mines, StarCraft cloaks). */
static bool cloaked_from(const mobj_t *mobj, int owner, int team) {
    if (!(mobj->traits & MF_CLOAKED) || mobj->owner == owner) return false;
    if (team < 0 || team >= 8) return true;
    if (mobj->team < 8 && (level.sight.allies[team] & (UINT32_C(0x40000000) >> mobj->team))) return false;
    return !(P_Detectors(mobj) & level.sight.allies[team]);
}

bool P_VisibleToPlayer(const mobj_t *mobj) {
    if (!mobj || mobj->remove || P_MobjIsHidden(mobj)) return false;
    if (!G_ViewerSees(mobj, consoleplayer, consoleplayer)) return false;
    if (cloaked_from(mobj, consoleplayer, consoleplayer)) return false;
    if (!level.sight.cells) return true;
    bool visible = (object_sight(mobj) & level.sight.allies[consoleplayer]) != 0;
    return gameinfo && gameinfo->viewer_sight ? gameinfo->viewer_sight(mobj, visible) : visible;
}

bool P_VisibleTo(const mobj_t *observer, const mobj_t *target) {
    if (!target || target->remove) return false;
    if (!G_ViewerSees(target, observer ? observer->owner : -1, observer ? observer->team : 8)) return false;
    if (observer && cloaked_from(target, observer->owner, observer->team)) return false;
    if (!level.sight.cells) return true;
    if (!observer || observer->team >= MAXPLAYERS) {
        return observer && G_NonPlayerSight(observer, target);
    }
    return (object_sight(target) & level.sight.allies[observer->team]) != 0;
}
