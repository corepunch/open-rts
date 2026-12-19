#include "dc_local.h"
#include "gamestat.h"
#include "info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// an actor keeps the four bytes following the retail set pointer. Each
// level needs only the strip bounds and delays, including in headless play.
enum { FACINGS = 16 };

typedef struct {
    uint16_t start;
    uint8_t  count;
} strip_t;

typedef struct {
    uint16_t frame;
    int16_t  x, y;
} point_t;

typedef struct {
    unsigned cells;
    uint8_t *turns;
    point_t *points;
    unsigned count;
} sheet_t;

typedef struct {
    int      sprite;
    strip_t *sets[DC_ANIM_COUNT];
} poses_t;

struct dc_animations_s {
    sheet_t sheets[NUM_COUNCIL_SPRITES];
    poses_t types[DC_TYPE_COUNCIL_COUNT];
};

// the EXP loader at 0x43451a converts hundredths to the 15 Hz clock.
static int            frame_turns(uint16_t ticks)                                         {
    int delay = SDL_SwapLE16(ticks);
    return ((delay ? delay : 15) + 3) * 15 / 100;
}

static const char    *prefix(unsigned type)                                               {
    if (type < GAMESTAT_UNIT_COUNT) {
        return dc_gamestat_units[type].sprite;
    }
    const mobjtype_t *actor = actor_type_by_id(DC_CouncilActor(type));
    if (actor && actor->id == MT_TRANSMITTER) {
        return sprnames[SPR_SCID];
    }
    return actor ? actor->name : NULL;
}

static bool           collect(poses_t *poses, const dc_fin_t *fin, const char *stem)      {
    static const char *const actions[DC_ANIM_COUNT] = {
        NULL, "STAND", "MOVE", "DEPLOY", "FIRE", "FIREA", "FIREB", "FIREC",
        "DIE", "DIEA", "DIEB", "DIEC", "BURN", "SCRCH"
    };
    if (!stem) {
        return false;
    }
    size_t length = strlen(stem);
    for (int i = 0; i < SDL_SwapLE16(fin->header->label_count); ++i) {
        const dc_fin_label_t *label = &fin->labels[i];
        unsigned              start = SDL_SwapLE16(label->start);
        unsigned              end   = SDL_SwapLE16(label->end);
        if (length >= sizeof(label->name) || strncmp(label->name, stem, length) || start > end || end >= SDL_SwapLE16(fin->header->frame_count) || end - start >= UINT8_MAX) {
            continue;
        }
        char name[sizeof(label->name) + 1] = {0};
        memcpy(name, label->name + length, sizeof(label->name) - length);
        char *suffix = name + strcspn(name, "0123456789");
        if (!*suffix || strlen(suffix) > 2 || suffix[strspn(suffix, "0123456789")]) {
            continue;
        }
        int facing = atoi(suffix);
        if (facing >= FACINGS) {
            continue;
        }
        *suffix = 0;
        for (int action = 1; action < DC_ANIM_COUNT; ++action) {
            if (strcmp(name, actions[action])) {
                continue;
            }
            if (!poses->sets[action]) {
                poses->sets[action] = calloc(FACINGS, sizeof(strip_t));
                if (!poses->sets[action]) {
                    return false;
                }
            }
            poses->sets[action][facing] = (strip_t){start, end - start + 1};
            break;
        }
    }
    // the loader at ENGEXP 0x426054 searches 32 half-slots (0,+1,-1,+2,-2,...).
    // both the ticker and the renderer address even slots. The preceding
    // half-slot belongs to the previous facing, winning a tie.
    for (int action = 1; action < DC_ANIM_COUNT; ++action) {
        strip_t *set = poses->sets[action];
        if (!set) {
            continue;
        }
        // EXP 0x452ca2 probes FIRE0 and FIREA0 through FIREC0 before
        // filling the directions. A lone FIRE14 cannot enable a shot.
        if (action >= DC_ANIM_FIRE && action <= DC_ANIM_FIRE_C && !set[0].count) {
            free(set);
            poses->sets[action] = NULL;
            continue;
        }
        strip_t authored[FACINGS];
        memcpy(authored, set, sizeof(authored));
        for (int dir = 0; dir < FACINGS; ++dir) {
            for (int i = 1; !set[dir].count && i < FACINGS; ++i) {
                int offset = i & 1 ? (i + 1) / 2 : -i / 2;
                set[dir] = authored[(dir + offset) & (FACINGS - 1)];
            }
        }
    }
    return true;
}

void                  DC_FreeAnimations(level_t *map)                                     {
    struct dc_animations_s *bank = map->animations;
    if (!bank) {
        return;
    }
    for (int i = 0; i < NUM_COUNCIL_SPRITES; ++i) {
        free(bank->sheets[i].turns);
        free(bank->sheets[i].points);
    }
    for (int i = 0; i < DC_TYPE_COUNCIL_COUNT; ++i) {
        for (int j = 0; j < DC_ANIM_COUNT; ++j) {
            free(bank->types[i].sets[j]);
        }
    }
    free(bank);
    map->animations = NULL;
}

bool                  DC_LoadAnimations(level_t *map, const char *root)                   {
    struct dc_animations_s *bank = calloc(1, sizeof(*bank));
    if (!bank) {
        return false;
    }
    map->animations = bank;
    for (int type = 0; type < DC_TYPE_COUNCIL_COUNT; ++type) {
        int race  = type < GAMESTAT_UNIT_COUNT ? dc_gamestat_units[type].values[GAMESTAT_UNIT_RACE] : DC_RACE_HUMAN;
        int actor = type == DC_TYPE_PETRA7_VENT ? MT_VENT : DC_ScenarioActor(type, race);
        bank->types[type].sprite = actor ? states[mobjinfo[actor].spawnstate].sprite : -1;
    }
    for (int sprite = 0; sprite < gameinfo->sprite_count; ++sprite) {
        int type = 0;
        while (type < DC_TYPE_COUNCIL_COUNT && bank->types[type].sprite != sprite) {
            ++type;
        }
        if (type == DC_TYPE_COUNCIL_COUNT) {
            continue;
        }
        const char *stem = sprnames[sprite];
        dc_fin_t    fin;
        if (!DC_LoadFIN(M_va("%s/ANIMATE/%s.FIN", root, stem), &fin)) {
            if (sprite == SPR_BARR || sprite == SPR_ATRIL) {
                return false;
            }
            continue;
        }
        // SPR lumps precede the FIN rows. A FIN may itself have no SPR.
        sheet_t *sheet = &bank->sheets[sprite];
        FILE    *file  = fopen(DC_AssetPath(M_va("%s/SPRITES/%s.SPR", root, stem)), "rb");
        if (file) {
            dc_spr_header_t header;
            if (fread(&header, sizeof(header), 1, file) == 1) {
                sheet->cells = SDL_SwapLE16(header.cell_count);
            }
            fclose(file);
        }
        enum { LAUNCH_CHANNEL = 7 };
        int count    = SDL_SwapLE16(fin.header->frame_count);
        sheet->turns = calloc(count ? count : 1, 1);
        bool ok = sheet->turns != NULL;
        for (int frame = 0; ok && frame < count; ++frame) {
            sheet->turns[frame] = frame_turns(fin.frames[frame].ticks);
            const dc_fin_point_t *point = &fin.frames[frame].points[LAUNCH_CHANNEL];
            if (!point->name[0] || !strncmp(point->name, "NONAME", sizeof(point->name)) || !DC_FINLabel(&fin, M_va("%.16s", point->name))) {
                continue;
            }
            if (!sheet->points) {
                sheet->points = calloc(count, sizeof(*sheet->points));
                if (!sheet->points) {
                    ok = false;
                    break;
                }
            }
            sheet->points[sheet->count++] = (point_t){frame, (int16_t)SDL_SwapLE16(point->x), (int16_t)SDL_SwapLE16(point->y)};
        }
        for (; ok && type < DC_TYPE_COUNCIL_COUNT; ++type) {
            poses_t *poses = &bank->types[type];
            if (poses->sprite == sprite) {
                ok = collect(poses, &fin, prefix(type));
            }
        }
        DC_FreeFIN(&fin);
        if (!ok) {
            return false;
        }
    }
    return true;
}

static const strip_t *direction(const mobj_t *unit, const poses_t *poses)                 {
    int dir = (FACINGS - dc_angle_to_direction(unit->core.angle)) & (FACINGS - 1);
    return &poses->sets[unit->anim.sequence][dir];
}

static const poses_t *animation(const mobj_t *unit, unsigned sequence)                    {
    unsigned type = unit->native_type_id;
    if (!level.animations || type >= DC_TYPE_COUNCIL_COUNT || !sequence || sequence >= DC_ANIM_COUNT || DC_IsEffect(unit)) {
        return NULL;
    }
    if (sequence == DC_ANIM_DEPLOY && (type == DC_TYPE_BROZAAR_DEPLOYED || type == DC_TYPE_EXPLOITER_DEPLOYED)) {
        type = type == DC_TYPE_BROZAAR_DEPLOYED ? DC_TYPE_BROZAAR : DC_TYPE_EXPLOITER;
    }
    const poses_t *poses = &level.animations->types[type];
    return poses->sets[sequence] ? poses : NULL;
}

// the retail setter (ENGEXP 0x4262ac) keeps the cycle on a turn or a new leg.
void                  DC_SetAnimation(mobj_t *unit, int sequence, int mode)               {
    if (unit->anim.sequence == sequence && unit->anim.mode == mode) {
        return;
    }
    if (animation(unit, sequence)) {
        unit->anim = (dc_animation_t){.sequence = sequence, .mode = mode};
    }
}

static int            variant(const mobj_t *unit, int base)                               {
    int actions[3];
    int count = 0;
    for (int action = base + 1; action <= base + 3; ++action) {
        if (animation(unit, action)) {
            actions[count++] = action;
        }
    }
    uint32_t choice = P_DC_Random();
    return count ? actions[choice % count] : animation(unit, base) ? base : DC_ANIM_STAND;
}

// the lock (EXP 0x41abe2) draws even on the STAND fallback.
int                   DC_FireAnimation(mobj_t *unit, dc_launch_t shots[DC_LAUNCH_POINTS]) {
    DC_SetAnimation(unit, variant(unit, DC_ANIM_FIRE), DC_ANIM_ONCE);
    const poses_t *poses = animation(unit, unit->anim.sequence);
    int            count = 0;
    if (poses) {
        // EXP Probe_Animation 0x4355a3 reads channel seven of the
        // selected facing, including the delays preceding each point.
        const sheet_t *sheet = &level.animations->sheets[poses->sprite];
        const strip_t *strip = direction(unit, poses);
        int            frame = strip->start;
        int            delay = 0;
        for (unsigned i = 0; i < sheet->count && count < DC_LAUNCH_POINTS; ++i) {
            point_t point = sheet->points[i];
            if (point.frame < strip->start || point.frame >= strip->start + strip->count) {
                continue;
            }
            while (frame < point.frame) {
                delay += sheet->turns[frame++];
            }
            shots[count++] = (dc_launch_t){{point.x * 8, -point.y * 8}, delay};
        }
    }
    if (!count) {
        shots[count++] = (dc_launch_t){0};
    }
    return count;
}

// the unit loop (ENGEXP 0x41951c) updates the frame before executing orders.
// a new action shows frame zero immediately with a zero countdown.
void                  DC_AdvanceAnimation(mobj_t *unit)                                   {
    if (!level.animations || DC_IsEffect(unit)) {
        return;
    }
    dc_animation_t *anim = &unit->anim;
    if (!anim->sequence) {
        DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
        if ((unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE) || unit->type_id == MT_CITY_TOWER) {
            return;
        }
    }
    const poses_t *poses = animation(unit, anim->sequence);
    if (!poses || anim->mode == DC_ANIM_OFF) {
        return;
    }
    const strip_t *strip = direction(unit, poses);
    if (!anim->timer) {
        ++anim->frame;
    }
    if (anim->frame >= strip->count) {
        anim->frame = 0;
        if (anim->mode == DC_ANIM_ONCE) {
            anim->mode = DC_ANIM_OFF;
            if (unit->hp > 0) {
                DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
            } else {
                P_MobjSetHidden(unit, true);
            }
            return;
        }
        if (anim->mode == DC_ANIM_HOLD) {
            anim->frame = strip->count - 1;
            return;
        }
        anim->timer = 0;
    }
    if (!anim->timer) {
        anim->timer = level.animations->sheets[poses->sprite].turns[strip->start + anim->frame];
    }
    --anim->timer;
    if (anim->sequence == DC_ANIM_MOVE && unit->type_id != MT_DROPSHIP && !P_HasMoveOrder(unit)) {
        DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
    }
}

// a resolved FIN row already includes its direction. Select the original
// suffix-zero image in rows that also offer rotations to state actions.
angle_t               DC_SpriteAngle(const mobj_t *unit)                                  {
    return animation(unit, unit->anim.sequence) ? ANG270 : unit->core.angle;
}

void                  DC_ShowAnimation(mobj_t *unit)                                      {
    const poses_t *poses = animation(unit, unit->anim.sequence);
    if (!poses) {
        return;
    }
    int  group  = states[unit->core.state_id].group;
    bool worker = unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED || unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED;
    if (unit->core.sprite_id != poses->sprite || (group == DC_GROUP_ATTACK && !unit->info->attack.projectile_type) || group == DC_GROUP_BUILD || (group == DC_GROUP_DEPLOY && !worker)) {
        unit->anim = (dc_animation_t){0};
        return;
    }
    const strip_t *strip = direction(unit, poses);
    unsigned       frame = unit->anim.frame < strip->count ? unit->anim.frame : 0;
    unit->core.frame = level.animations->sheets[poses->sprite].cells + strip->start + frame;
}

// EXP start_rotting 0x41ef65 removes occupancy on impact. The slot's
// next turn consumes pending blood before rot 0x41f11e chooses DIE.
bool                  DC_TickCorpse(mobj_t *unit, bool start)                             {
    if (!level.animations || !unit->info || unit->type_id >= NUMMOBJTYPES || !DC_DynamicSlot(unit) || unit->type_id == MT_VENT || unit->capturable || !mobjinfo[unit->type_id].deathstate || (!animation(unit, DC_ANIM_DIE) && !animation(unit, DC_ANIM_DIE_A))) {
        return false;
    }
    dc_special_t *state = &unit->special;
    if (start) {
        // EXP set_visible_map 0x46704d tests slot presence, including
        // state 10. Death still removes the actor from the occupancy map.
        unit->traits |= MF_CORPSE_SIGHT | (unit->info->traits & (MF_DETECTOR | MF_FLY));
        state->transition = 0;
        return true;
    }
    if (!(unit->traits & MF_CORPSE_SIGHT)) {
        return false;
    }
    int64_t before = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t clock  = ((int64_t)leveltime + 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    if (before == clock) {
        return true;
    }
    DC_TickBlood(unit);
    if (!state->transition) {
        P_SetMobjState(unit, mobjinfo[unit->type_id].deathstate);
        DC_SetAnimation(unit, variant(unit, DC_ANIM_DIE), DC_ANIM_ONCE);
    } else {
        DC_AdvanceAnimation(unit);
    }
    if (++state->transition >= DC_ROT_TURNS) {
        P_RemoveMobj(unit);
    }
    return true;
}
