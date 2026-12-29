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
    uint8_t  sprite;
} strip_t;

_Static_assert(NUM_COUNCIL_SPRITES <= UINT8_MAX + 1, "FIN sheet index");

typedef struct {
    uint16_t frame;
    int16_t  x, y;
} point_t;

typedef struct {
    int      cells;
    int      rows;
    uint8_t *turns;
    point_t *points;
    unsigned count;
} sheet_t;

typedef struct {
    int      sprite;
    strip_t *sets[DC_ANIM_COUNT];
    strip_t  release;
} poses_t;

struct dc_animations_s {
    sheet_t sheets[NUM_COUNCIL_SPRITES];
    poses_t types[DC_TYPE_COUNCIL_COUNT];
};

// the EXP loader at 0x43451a converts hundredths to the 15 Hz clock.
static int            frame_turns(uint16_t ticks)                                                {
    int delay = SDL_SwapLE16(ticks);
    return ((delay ? delay : 15) + 3) * 15 / 100;
}

static const char    *prefix(unsigned type)                                                      {
    if (type < GAMESTAT_UNIT_COUNT) {
        return dc_gamestat_units[type].sprite;
    }
    const mobjtype_t *actor = actor_type_by_id(DC_CouncilActor(type));
    if (actor && actor->id == MT_TRANSMITTER) {
        return sprnames[SPR_SCID];
    }
    return actor ? actor->name : NULL;
}

static bool           collect(poses_t *poses, const dc_fin_t *fin, const char *stem, int sprite) {
    static const char *const actions[DC_ANIM_COUNT] = {
        NULL, "STAND", "MOVE", "DEPLOY", "FIRE", "FIREA", "FIREB", "FIREC",
        "DIE", "DIEA", "DIEB", "DIEC", "BURN", "SCRCH", "FUNK"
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
            if (strcmp(name, actions[action]) || (sprite != poses->sprite && action != DC_ANIM_BURN && action != DC_ANIM_SCORCH && action != DC_ANIM_DIE && action != DC_ANIM_FUNK && action != DC_ANIM_FIRE_A)) {
                continue;
            }
            if (!poses->sets[action]) {
                poses->sets[action] = calloc(FACINGS, sizeof(strip_t));
                if (!poses->sets[action]) {
                    return false;
                }
            }
            poses->sets[action][facing] = (strip_t){start, end - start + 1, sprite};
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

void                  DC_FreeAnimations(level_t *map)                                            {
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

bool                  DC_LoadAnimations(level_t *map, const char *root)                          {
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
    bool extra[NUM_COUNCIL_SPRITES] = {[SPR_GLOT] = true, [SPR_BLEED2] = true};
    for (int i = 0; i < gameinfo->state_count; ++i) {
        if ((states[i].group == DC_GROUP_BUILD || states[i].action == A_DC_ProjectileFrame) && (unsigned)states[i].sprite < NUM_COUNCIL_SPRITES) {
            extra[states[i].sprite] = true;
        }
    }
    for (int sprite = 0; sprite < gameinfo->sprite_count; ++sprite) {
        int type = 0;
        while (type < DC_TYPE_COUNCIL_COUNT && bank->types[type].sprite != sprite) {
            ++type;
        }
        // the damage labels can live on a different sheet from STAND.
        bool damage = sprite == SPR_BURN || sprite == SPR_BURN2 || sprite == SPR_BLEED || sprite == SPR_BLEED2;
        if (damage || sprite == SPR_EXPL || sprite == SPR_GLOT) {
            type = 0;
        }
        if (type == DC_TYPE_COUNCIL_COUNT && !extra[sprite]) {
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
        // SPR images precede the FIN rows. A FIN may itself have no SPR.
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
        sheet->rows  = count;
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
        // the unit's build strip belongs to the city artwork and shares its origin
        for (int i = 0; i < SDL_SwapLE16(fin.header->label_count); ++i) {
            const dc_fin_label_t *label                         = &fin.labels[i];
            char                  name[sizeof(label->name) + 1] = {0};
            memcpy(name, label->name, sizeof(label->name));
            char *build = strstr(name, "BUILD");
            if (!build || (strcmp(build, "BUILD0") && strcmp(build, "BUILDSTAND0"))) {
                continue;
            }
            *build = 0;
            int start = SDL_SwapLE16(label->start);
            int end   = SDL_SwapLE16(label->end);
            if (start > end || end >= count || end - start >= UINT8_MAX) {
                continue;
            }
            for (int row = 0; row < GAMESTAT_UNIT_COUNT; ++row) {
                if (!strcmp(dc_gamestat_units[row].sprite, name)) {
                    bank->types[row].release = (strip_t){start, end - start + 1, sprite};
                }
            }
        }
        for (; ok && type < DC_TYPE_COUNCIL_COUNT; ++type) {
            poses_t *poses   = &bank->types[type];
            bool     city    = (type >= DC_TYPE_EXO_CENTER && type <= DC_TYPE_RESEARCH_BAY) || (type >= DC_TYPE_MIND_HIVE && type <= DC_TYPE_NEUR_HIVE);
            bool     healing = sprite == SPR_GLOT && (type == DC_TYPE_MEDI_CRAFT || type == DC_TYPE_ZISP);
            bool     digging = sprite == SPR_EXPL && type == DC_TYPE_BROZAAR;
            if (poses->sprite == sprite || (damage && city) || healing || digging) {
                ok = collect(poses, &fin, prefix(type), sprite);
            }
        }
        DC_FreeFIN(&fin);
        if (!ok) {
            return false;
        }
    }
    return true;
}

// a reset shows the first image for one turn, then uses the authored FIN delays
static int            effect_frame(strip_t strip, int64_t elapsed)                                   {
    if (!strip.count || elapsed < 0) {
        return -1;
    }
    const sheet_t *sheet = &level.animations->sheets[strip.sprite];
    for (int i = 0; i < strip.count; ++i) {
        elapsed -= i ? sheet->turns[strip.start + i] : 1;
        if (elapsed < 0) {
            return strip.start + i;
        }
    }
    return -1;
}

static strip_t healing_strip(unsigned healer) {
    if (healer >= DC_TYPE_COUNCIL_COUNT) return (strip_t){0};
    const strip_t *strip = level.animations->types[healer].sets[DC_ANIM_FIRE_A];
    return strip ? *strip : (strip_t){0};
}

void DC_HealEffect(mobj_t *target, unsigned healer) {
    if (!level.animations || (healer != DC_TYPE_MEDI_CRAFT && healer != DC_TYPE_ZISP) ||
        !healing_strip(healer).count) return;
    uint32_t turn = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    if (!target->heal_source || effect_frame(healing_strip(target->heal_source), (int64_t)turn - target->heal_turn) < 0) {
        target->heal_turn = turn;
        target->heal_source = (uint8_t)healer;
    }
}

int                   DC_OverlayFrame(const mobj_t *unit, int *sprite, int *frame)               {
    if (!level.animations || unit->hp <= 0) {
        return DC_OVERLAY_NONE;
    }
    const production_t *q = unit->production;
    if (q && q->product_class == RTS_PRODUCT_UNIT && q->release_active && q->actor_id != MT_TROOPER && (unsigned)q->product_type < GAMESTAT_UNIT_COUNT) {
        strip_t strip = level.animations->types[q->product_type].release;
        *sprite = strip.sprite;
        *frame  = effect_frame(strip, (q->time_ms - q->time_left_ms) / WORLD_CLOCK_MS);
        if (*frame < 0) {
            return DC_OVERLAY_NONE;
        }
        // map Y increases toward the back. Use the same gate as the spawned unit.
        return q->cell.y > fixed_floor_int(unit->core.position.y) ? DC_OVERLAY_REAR : DC_OVERLAY_FRONT;
    }
    if (unit->heal_source) {
        strip_t strip = healing_strip(unit->heal_source);
        int turn = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
        *sprite = strip.sprite;
        *frame = effect_frame(strip, (int64_t)turn - unit->heal_turn);
        return *frame >= 0 ? DC_OVERLAY_FRONT : DC_OVERLAY_NONE;
    }
    return DC_OVERLAY_NONE;
}

static const strip_t *direction(const mobj_t *unit, const poses_t *poses)                        {
    int dir = (FACINGS - dc_angle_to_direction(unit->core.angle)) & (FACINGS - 1);
    return &poses->sets[unit->anim.sequence][dir];
}

static const poses_t *animation(const mobj_t *unit, unsigned sequence)                           {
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
void                  DC_SetAnimation(mobj_t *unit, int sequence, int mode)                      {
    if (unit->anim.sequence == sequence && unit->anim.mode == mode) {
        return;
    }
    if (animation(unit, sequence)) {
        unit->anim = (dc_animation_t){.sequence = sequence, .mode = mode};
    }
}

static int            variant(const mobj_t *unit, int base)                                      {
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
int                   DC_FireAnimation(mobj_t *unit, dc_launch_t shots[DC_LAUNCH_POINTS])        {
    DC_SetAnimation(unit, variant(unit, DC_ANIM_FIRE), DC_ANIM_ONCE);
    const poses_t *poses = animation(unit, unit->anim.sequence);
    int            count = 0;
    if (poses) {
        // EXP Probe_Animation 0x4355a3 reads channel seven of the
        // selected facing, including the delays preceding each point.
        const strip_t *strip = direction(unit, poses);
        const sheet_t *sheet = &level.animations->sheets[strip->sprite];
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

// EXP do_building 0x421d10 holds the primary channel during approach.
// only the world clock advances a purchased module. Other BUILD states
// include the independent production channel and keep their own timers.
void                  DC_StartConstruction(mobj_t *unit, const mobj_t *previous)                 {
    const state_t *state = &states[unit->core.state_id];
    if (!level.animations || state->group != DC_GROUP_BUILD || (unsigned)state->sprite >= NUM_COUNCIL_SPRITES) {
        return;
    }
    const sheet_t *sheet = &level.animations->sheets[state->sprite];
    if (!sheet->turns || state->frame < sheet->cells || state->frame - sheet->cells + state->count > sheet->rows || state->count <= 0) {
        return;
    }
    // in Sync_Building 0x45f677 an upgrade starts directly, keeping
    // the queue and skipping the foundation's transport reservation.
    unit->core.tics            = -1;
    unit->special.build_stage  = previous ? DC_BUILD_UPGRADE : DC_BUILD_WAITING;
    unit->special.build_turns  = previous ? previous->special.build_turns : 0;
    unit->anim                 = (dc_animation_t){.mode = previous ? DC_ANIM_ONCE : DC_ANIM_OFF};
    P_MobjSetHidden(unit, !previous);
}

static void           install(mobj_t *unit, int slot)                                            {
    if (unit->anim.timer) {
        --unit->anim.timer;
        return;
    }
    const state_t *state = &states[unit->core.state_id];
    const sheet_t *sheet = &level.animations->sheets[state->sprite];
    int            frame = unit->core.state_frame + 1;
    int            row   = state->frame - sheet->cells + frame;
    if (frame < state->count && (unsigned)row < (unsigned)sheet->rows && sheet->turns) {
        int turns = sheet->turns[row];
        P_SetMobjStateFrame(unit, unit->core.state_id, frame);
        unit->core.tics = -1;
        unit->anim.timer = turns > 0 ? turns - 1 : 0;
        return;
    }
    P_SetMobjState(unit, state->nextstate);
    unit->anim = (dc_animation_t){0};
    if (unit->special.build_stage == DC_BUILD_DIRECT || unit->special.build_stage == DC_BUILD_UPGRADE) {
        unit->special.build_stage = unit->special.build_turns ? DC_BUILD_DEPART : DC_BUILD_IDLE;
    } else {
        unit->special.build_stage = DC_BUILD_DEPART;
        unit->special.build_turns = DC_SHIP_TURNS + 1;
        DC_BuildShip(unit, slot, true);
    }
}

// team +0x19ae reserves one transport. At departure the building is
// ready for purchases, but only a later module slot can start a new
// approach on the turn that frees the transport.
void                  DC_TickConstruction(int64_t clock)                                         {
    mobj_t  *city[DC_PLAYER_COUNT][DC_CITY_MODULE_COUNT] = {0};
    bool     busy[DC_PLAYER_COUNT]                       = {0};
    unsigned pending                                     = 0;
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->team >= DC_PLAYER_COUNT || !unit->special.build_stage) {
            continue;
        }
        int slot = DC_ModuleSlot(unit->type_id);
        if (slot >= 0) {
            city[unit->team][slot] = unit;
            busy[unit->team]       |= unit->special.build_stage != DC_BUILD_WAITING && (unit->special.build_stage != DC_BUILD_UPGRADE || unit->special.build_turns);
            pending                |= 1u << unit->team;
        }
    }
    for (int team = 0; pending; ++team, pending >>= 1) {
        if (!(pending & 1)) {
            continue;
        }
        for (int slot = 0; slot < DC_CITY_MODULE_COUNT; ++slot) {
            mobj_t *unit = city[team][slot];
            if (!unit) {
                continue;
            }
            dc_special_t *state = &unit->special;
            switch (state->build_stage) {
            case DC_BUILD_WAITING:
                if (busy[team]) {
                    continue;
                }
                busy[team] = true;
                if (clock >= 4) {
                    state->build_stage = DC_BUILD_APPROACH;
                    state->build_turns = DC_SHIP_TURNS + 1;
                    DC_BuildShip(unit, slot, false);
                    continue;
                }
                state->build_stage = DC_BUILD_DIRECT;
                break;
            case DC_BUILD_APPROACH:
                if (--state->build_turns) {
                    continue;
                }
                state->build_stage = DC_BUILD_INSTALL;
                break;
            case DC_BUILD_INSTALL:
            case DC_BUILD_DIRECT:
                install(unit, slot);
                busy[team] = state->build_stage != DC_BUILD_IDLE;
                continue;
            case DC_BUILD_UPGRADE:
                if (state->build_turns && !--state->build_turns) {
                    busy[team] = false;
                }
                install(unit, slot);
                continue;
            case DC_BUILD_DEPART:
                if (!--state->build_turns) {
                    state->build_stage = DC_BUILD_IDLE;
                    busy[team]         = false;
                }
                continue;
            default:
                continue;
            }
            P_MobjSetHidden(unit, false);
            unit->anim.mode = DC_ANIM_ONCE;
        }
    }
}

// Update_Missiles (EXP 0x45be0e) advances new shots and impacts on
// their first turn, even while the muzzle delay is still counting down.
void                  A_DC_ProjectileFrame(mobj_t *unit)                                         {
    if (!level.animations || !DC_IsEffect(unit)) {
        return;
    }
    const state_t *state = &states[unit->core.state_id];
    const sheet_t *sheet = &level.animations->sheets[state->sprite];
    int            row   = state->frame - sheet->cells;
    if (!sheet->turns || row < 0 || state->count > sheet->rows - row) {
        return;
    }
    if (unit->core.tics >= 0) {
        unit->core.tics  = -1;
        unit->anim.timer = 0;
    }
    if (unit->anim.timer) {
        --unit->anim.timer;
        return;
    }
    int frame = unit->core.state_frame + 1;
    if (frame >= state->count) {
        if (state->nextstate == S_NULL) {
            P_RemoveMobj(unit);
            return;
        }
        frame = 0;
    }
    unit->core.state_frame = frame;
    unit->core.frame       = state->frame + frame;
    unit->anim.timer       = sheet->turns[row + frame] - 1;
}

// the unit loop (ENGEXP 0x41951c) updates the frame before executing orders.
// a new action shows frame zero immediately with a zero countdown.
void                  DC_AdvanceAnimation(mobj_t *unit)                                          {
    if (!level.animations) {
        return;
    }
    if (DC_IsEffect(unit)) {
        if (unit->core.tics == -1 && states[unit->core.state_id].action == A_DC_ProjectileFrame) {
            A_DC_ProjectileFrame(unit);
        }
        return;
    }
    if (unit->special.build_stage && states[unit->core.state_id].group == DC_GROUP_BUILD && DC_ModuleSlot(unit->type_id) >= 0) {
        return;
    }
    dc_animation_t *anim = &unit->anim;
    if (unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE && states[unit->core.state_id].group == DC_GROUP_STAND && anim->mode != DC_ANIM_ONCE) {
        int pose = DC_CityAnimation(unit);
        // MNDHIV2 has neither damage strip. EXP uses STAND for both.
        if (!animation(unit, pose)) {
            pose = DC_ANIM_STAND;
        }
        if (anim->sequence != pose) {
            DC_SetAnimation(unit, pose, DC_ANIM_LOOP);
            return;
        }
    }
    // a deploy order reaches the object on the next world turn.
    // object_deploying 0x420c84 waits until the finite strip ends.
    bool deploying = DC_IsDeploying(unit) || DC_ArmingArtifact(unit);
    if (deploying && anim->sequence != DC_ANIM_DEPLOY && animation(unit, DC_ANIM_DEPLOY)) {
        DC_SetAnimation(unit, DC_ANIM_DEPLOY, DC_ANIM_ONCE);
        unit->core.tics = -1;
        return;
    }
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
            if (DC_ExtractorFolding(unit) && unit->harvest.phase != HARVEST_PHASE_RETRACTING && unit->hp > 0) {
                unit->native_type_id = unit->info->native_type_id;
            }
            anim->mode = DC_ANIM_OFF;
            if (deploying) {
                return;
            }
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
        anim->timer = level.animations->sheets[strip->sprite].turns[strip->start + anim->frame];
    }
    --anim->timer;
    // do_heal_stuff leaves the flight cycle running until a repair.
    bool healer = unit->type_id == MT_MEDI_CRAFT || unit->type_id == MT_ZISP;
    if (anim->sequence == DC_ANIM_MOVE && !healer && unit->type_id != MT_DROPSHIP && !P_HasMoveOrder(unit) && !(unit->info && unit->info->attack.projectile_type)) {
        DC_SetAnimation(unit, DC_ANIM_STAND, DC_ANIM_LOOP);
    }
}

// a resolved FIN row already includes its direction. Select the original
// suffix-zero image in rows that also offer rotations to state actions.
angle_t               DC_SpriteAngle(const mobj_t *unit)                                         {
    return animation(unit, unit->anim.sequence) ? ANG270 : unit->core.angle;
}

void                  DC_ShowAnimation(mobj_t *unit)                                             {
    if (unit->type_id == MT_NAPALM || unit->type_id == MT_DISEASE) {
        bool napalm = unit->type_id == MT_NAPALM;
        const state_t *state = &states[napalm ? S_NAPALM : S_DISEASE];
        /* The existing field strips use four engine tics per visual row.
         * Their separate native pulse index is the ordered state frame. */
        int elapsed = leveltime - unit->missile.clock;
        unit->core.frame = state->frame + elapsed / 4 % (napalm ? 111 : 134);
        return;
    }
    const poses_t *poses = animation(unit, unit->anim.sequence);
    if (!poses) {
        return;
    }
    int  group    = states[unit->core.state_id].group;
    bool city     = group == DC_GROUP_STAND && unit->type_id >= MT_EXCOPOD && unit->type_id <= MT_ALIEN_RSCHIVE;
    bool worker   = (unit->traits & MF_HARVESTER) && unit->hp > 0;
    bool artifact = DC_ArmingArtifact(unit) || unit->core.state_id == S_HYYK_BOUNCE;
    if ((!city && !worker && unit->type_id != MT_DROPSHIP && unit->core.sprite_id != poses->sprite) || (group == DC_GROUP_ATTACK && !unit->info->attack.projectile_type) || group == DC_GROUP_BUILD || (group == DC_GROUP_DEPLOY && !worker && !DC_IsDeploying(unit) && !artifact)) {
        unit->anim = (dc_animation_t){0};
        return;
    }
    const strip_t *strip = direction(unit, poses);
    const sheet_t *sheet = &level.animations->sheets[strip->sprite];
    unit->core.sprite_id = strip->sprite;
    // a pivot can shorten the strip after Update_Animation.
    // Check_Animation at 0x43545f restores the full delay.
    if (unit->anim.mode == DC_ANIM_LOOP && unit->anim.frame >= strip->count) {
        unit->anim.frame = 0;
        unit->anim.timer = sheet->turns[strip->start];
    }
    unsigned frame = unit->anim.frame < strip->count ? unit->anim.frame : 0;
    unit->core.frame = sheet->cells + strip->start + frame;
}

// EXP start_rotting 0x41ef65 removes occupancy on impact. The slot's
// next turn consumes pending blood before rot 0x41f11e chooses DIE.
bool                  DC_TickCorpse(mobj_t *unit, bool start)                                    {
    bool alien    = unit->type_id >= MT_ALIEN_MINDHIVE && unit->type_id <= MT_ALIEN_RSCHIVE;
    bool consumed = !start && unit->native_type_id >= DC_TYPE_LENS && unit->native_type_id <= DC_TYPE_TEKTARA && !(unit->traits & MF_CORPSE_SIGHT);
    if ((alien || consumed) && animation(unit, DC_ANIM_DIE)) {
        if (start && alien) {
            unit->special.build_stage = DC_BUILD_IDLE;
            unit->traits             |= MF_NOBLOCKMAP;
            P_SetMobjState(unit, mobjinfo[unit->type_id].spawnstate);
        }
        if (start || unit->anim.sequence != DC_ANIM_DIE) {
            DC_SetAnimation(unit, DC_ANIM_DIE, DC_ANIM_ONCE);
        } else if ((int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE) != ((int64_t)leveltime + 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE)) {
            DC_AdvanceAnimation(unit);
            if (unit->anim.mode == DC_ANIM_OFF) {
                P_RemoveMobj(unit);
            }
        }
        return true;
    }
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
    if (state->transition == DC_ROT_TURNS) {
        P_RemoveMobj(unit);
        return true;
    }
    DC_TickBlood(unit);
    bool commander = unit->type_id == MT_HUMAN_COMMANDER || unit->type_id == MT_GRAY_COMMANDER;
    if (!state->transition) {
        P_SetMobjState(unit, mobjinfo[unit->type_id].deathstate);
        int death = variant(unit, DC_ANIM_DIE);
        if (commander && animation(unit, DC_ANIM_FUNK)) {
            DC_SetAnimation(unit, DC_ANIM_FUNK, DC_ANIM_HOLD);
        } else {
            DC_SetAnimation(unit, death, DC_ANIM_ONCE);
        }
    } else {
        DC_AdvanceAnimation(unit);
    }
    // rot 0x41f11e leaves a commander on the last frame for pickup
    if (commander) {
        state->transition = 1;
    } else if (++state->transition >= DC_ROT_TURNS) {
        P_RemoveMobj(unit);
    }
    return true;
}
