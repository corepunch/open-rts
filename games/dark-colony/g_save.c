#include "dark-colony.h"
#include "dc_local.h"
#include "i_platform.h"
#include "info.h"
#include <stddef.h>

/* Doom p_saveg.c: archive thinkers, reconstruct their functions and info from
 * tables, then link individually allocated mobjs. IDs preserve RTS references.
 * These versioned engine saves are deliberately distinct from retail saves. */

enum { SAVE_VERSION = 13 };

typedef struct {
    char          magic[8];
    uint32_t      version, header_size, object_size, body_size, checksum, signature;
    dc_saveinfo_t info;
    int           width, height, time, speed, vents, objects;
    bool          paused;
    fvec2_t       camera;
    daylight_t    daylight;
    int           resources[8][RTS_MAX_RESOURCES];
    uint8_t       offers[2][8], random;
    uint16_t      slot_end;
    uint32_t      peace[8], vision[8], next_id, next_order;
    uint16_t      income_scale[8];
    int           exo_income[8];
    uint8_t       upgrades[sizeof(level.upgrades)], purchases[sizeof(level.purchases)];
    size_t        mission_size;
    AiContext     ai;
    hudtext_t     hud;
} save_t;

// version 12 fills two padding bytes in the original ORTSDC1 header.
_Static_assert(offsetof(save_t, peace) == offsetof(save_t, random) + 4, "legacy save header layout");

typedef struct {
    mobj_t object;
    uint32_t target, attack, base;
    bool production, removed;
    production_t queue;
} savedmobj_t;

static uint32_t checksum(const void *data, size_t length) {
    const uint8_t *bytes = data;
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * UINT32_C(16777619);
    return hash;
}

static const mobjtype_t *type_info(uint16_t type) {
    for (int i = 0; i < num_actor_types; ++i)
        if (actor_types[i].id == type) return &actor_types[i];
    return NULL;
}

bool G_SavedObjectValid(const mobj_t *unit) {
    if (unit->type_id != MT_PRODUCTION_RELEASE && (unit->anim.sequence >= DC_ANIM_COUNT || unit->anim.mode > DC_ANIM_HOLD)) {
        return false;
    }
    const navpath_t *route = &unit->movement.path;
    if ((unsigned)route->current > (unsigned)route->count || (unsigned)route->count > NAV_MAX_WAYPOINTS || (unit->type_id == MT_VENT && unit->special.dock_ticks > DC_ATTACH_TICKS)) {
        return false;
    }
    if (unit->type_id == MT_DROPSHIP) {
        const dc_drop_t *drop = &unit->drop;
        return drop->stage <= DC_SHIP_BUILD_OUT && drop->vertical <= DC_SHIP_TURNS && (unsigned)drop->payload_count <= DROPSHIP_MAX_PAYLOAD_TYPES && (unsigned)drop->payload_index <= (unsigned)drop->payload_count && drop->released_count >= 0 && drop->released_count <= DROPSHIP_MAX_PAYLOAD_TYPES * UINT8_MAX;
    }
    if (DC_ModuleSlot(unit->type_id) >= 0 && unit->special.build_stage) {
        int stage = unit->special.build_stage;
        int turns = unit->special.build_turns;
        if (stage > DC_BUILD_UPGRADE || turns > DC_SHIP_TURNS + 1 || (stage != DC_BUILD_UPGRADE && (turns != 0) != (stage == DC_BUILD_APPROACH || stage == DC_BUILD_DEPART)) || (unsigned)unit->core.state_id >= NUM_DC_STATES) {
            return false;
        }
        const state_t *state = &states[unit->core.state_id];
        if (stage != DC_BUILD_DEPART && (state->group != DC_GROUP_BUILD || (unsigned)unit->core.state_frame >= (unsigned)state->count)) {
            return false;
        }
    }
    if (unit->special.slot >= MAX_OBJECTS) {
        return false;
    }
    if (unit->type_id == MT_RESEARCH_SITE) {
        return unit->special.artifact_count <= sizeof(unit->special.artifacts);
    }
    if (unit->special.spotted_for > DC_MAX_EXPOSURE || (unit->special.spotted_for && unit->special.spotted_by >= DC_PLAYER_COUNT)) {
        return false;
    }
    return unit->native_type_id == DC_TYPE_HYYK || unit->special.guard_order <= DC_GUARD_ARRIVING;
}

// the expansion images immediately followed the base set in each archive
static int  sprite_boundary(uint32_t version)                                       {
    return version == 1 ? SPR_ARTF : version < 7 ? SPR_SAWS : version < 8 ? NUM_DC_V7_SPRITES : version < 11 ? NUM_DC_V10_SPRITES : NUM_DC_V12_SPRITES;
}

static bool save_signature(const char *path, uint32_t version, uint32_t *signature) {
    blob_t file;
    if (!W_ReadFile(path, &file)) return false;
    uint32_t hash = checksum(file.bytes, file.size);
    W_FreeFile(&file);
    const int count = version >= 10 ? NUM_DC_STATES : version >= 9 ? NUM_DC_V9_STATES : version >= 8 ? NUM_DC_V8_STATES : version >= 7 ? NUM_DC_V7_STATES : version >= 3 ? NUM_DC_V6_STATES : version == 2 ? NUM_DC_V2_STATES : DC_CouncilMap(path) ? NUM_COUNCIL_STATES : NUMSTATES;
    for (int i = 0; i < count; ++i) {
        const state_t *state = &states[i];
        state_t legacy;
        if (version < 9 && (i == S_SLUG_WORK1 || i == S_BEAC_STAND1 || i == S_BEEK_IDLE)) {
            // reproduce the earlier frame ranges and delays when verifying an archive
            static const int16_t beacon_tics[] = {2, 4};
            legacy = *state;
            if (i == S_SLUG_WORK1) {
                legacy           = states[S_SLUG_RETRACT1];
                legacy.nextstate = S_SLUG_WORK1;
            } else if (i == S_BEAC_STAND1) {
                legacy.frame      = 2;
                legacy.tics       = 0;
                legacy.frame_tics = beacon_tics;
            } else {
                legacy.frame = 66;
            }
            state = &legacy;
        }
        if (version < 7 && i >= S_LENS_IDLE && i <= S_PORT_MOVE) {
            legacy            = *state;
            legacy.count      = 1;
            legacy.tics       = -1;
            legacy.action     = NULL;
            legacy.frame_tics = NULL;
            state             = &legacy;
        }
        if (version < 11 && i == S_ALIEN_RSCHIVE_STND) {
            // the old single picture was RSCHHIVDIE0 in ALBU
            legacy        = *state;
            legacy.sprite = SPR_ALBU;
            legacy.frame  = 40;
            legacy.count  = 1;
            legacy.tics   = -1;
            state         = &legacy;
        }
        int fields[] = {i, state->sprite, state->frame, state->count, state->tics,
                        state->nextstate, state->group};
        if (version < 10) {
            // old city rows selected the next module's art on ALBU.
            if (i == S_ALIEN_MINDHIVE_STND || i == S_ALIEN_MINDHIVE3_STND) {
                fields[2] = 33;
            } else if (i == S_ALIEN_MINDHIVE2_STND) {
                fields[2] = 35;
            }
        }
        if (version < 13 && fields[1] >= SPR_VATO) {
            fields[1] -= NUMSPRITES - sprite_boundary(version);
        }
        hash = (hash ^ checksum(fields, sizeof(fields))) * UINT32_C(16777619);
        for (int j = 0; j < P_StateFrames(state); ++j)
            hash = (hash ^ (uint32_t)P_StateTics(state, j)) * UINT32_C(16777619);
    }
    *signature = hash;
    return true;
}

static bool read_save(const char *path, blob_t *file, save_t *save) {
    if (!W_ReadFile(path, file)) return false;
    if (file->size < sizeof(*save)) goto fail;
    memcpy(save, file->bytes, sizeof(*save));
    if (memcmp(save->magic, "ORTSDC1", 8) || (save->version < 1 || save->version > SAVE_VERSION) || (save->version >= 12 && save->slot_end > MAX_OBJECTS) ||
        save->header_size != sizeof(*save) || save->object_size != sizeof(savedmobj_t) ||
        save->body_size != file->size - sizeof(*save) || save->width <= 0 ||
        save->height <= 0 || save->width > 4096 || save->height > 4096 ||
        save->objects < 0 || save->vents < 0 || save->speed < 10 || save->speed > 200 ||
        !memchr(save->info.map, 0, sizeof(save->info.map)) || !save->info.map[0] ||
        !memchr(save->info.name, 0, sizeof(save->info.name)) || save->ai.game) goto fail;
    size_t cells = (size_t)save->width * save->height;
    if ((size_t)save->objects > save->body_size / sizeof(savedmobj_t) ||
        (size_t)save->vents > save->body_size / sizeof(resourcevent_t) ||
        save->mission_size > save->body_size) goto fail;
    size_t expected = cells * (sizeof(uint32_t) + 1) +
        (size_t)save->vents * sizeof(resourcevent_t) +
        (size_t)save->objects * sizeof(savedmobj_t) + save->mission_size;
    if (save->version >= 6) {
        expected += sizeof(dc_history_t);
        if (expected != save->body_size) {
            goto fail;
        }
        dc_history_t history;
        memcpy(&history, file->bytes + file->size - sizeof(history), sizeof(history));
        if (history.count > DC_HISTORY_SIZE || history.cursor > history.count) {
            goto fail;
        }
        for (int i = 0; i < history.count; ++i) {
            if (history.items[i].color > 7) {
                goto fail;
            }
        }
    }
    if ((unsigned)save->hud.count > RTS_MAX_HUD_MESSAGES) {
        goto fail;
    }
    uint32_t stored = save->checksum;
    save_t checked;
    memcpy(&checked, save, sizeof(checked));
    checked.checksum = 0;
    /* The checksum covers header fields as well as object and mission data. */
    if (expected != save->body_size ||
        (checksum(&checked, sizeof(checked)) ^
         checksum(file->bytes + sizeof(*save), save->body_size)) != stored) goto fail;
    const bool council = DC_CouncilMap(save->info.map);
    const uint8_t *records = file->bytes + sizeof(*save) + cells * 5 +
        (size_t)save->vents * sizeof(resourcevent_t);
    for (int i = 0; i < save->objects; ++i) {
        savedmobj_t record;
        memcpy(&record, records + (size_t)i * sizeof(record), sizeof(record));
        const mobj_t *object = &record.object;
        if (save->version < 8 && object->type_id != MT_DROPSHIP) {
            // v7 had two alignment bytes in place of the simulation slot
            record.object.special.slot = 0;
            if (object->type_id == MT_VENT) {
                record.object.special.dock_ticks = 0;
            }
        }
        if (record.production && (unsigned)record.queue.queue_count > RTS_MAX_PRODUCTION_QUEUE) {
            goto fail;
        }
        if (!object->id || !type_info(object->type_id) || !G_SavedObjectValid(object) || object->info || object->target ||
            object->attack.target || object->harvest.base || object->production ||
            object->thinker.next || object->thinker.prev || object->thinker.function ||
            (object->owner >= DC_PLAYER_COUNT && (object->owner != DC_TEAM_WILDLIFE || object->team != DC_TEAM_WILDLIFE || object->type_id < MT_SALY || object->type_id > MT_SNAK)) || object->team >= DC_SCN_MAX_TEAMS || object->core.state_id < 0 ||
            object->core.state_id >= NUM_DC_STATES ||
            (!council && ((object->type_id >= MT_SNAK && object->type_id <= MT_CARD) || (object->type_id >= MT_VATO && object->type_id < MT_HUMAN_COMMANDER) || (object->core.state_id >= NUMSTATES && object->core.state_id < NUM_COUNCIL_STATES))) || object->waypoints.count < 0 ||
            object->waypoints.count > MAXWAYPOINTS || object->movement.path.count < 0 ||
            object->movement.path.count > NAV_MAX_WAYPOINTS) goto fail;
        for (int j = 0; j < i; ++j) {
            savedmobj_t previous;
            memcpy(&previous, records + (size_t)j * sizeof(previous), sizeof(previous));
            if (previous.object.id == object->id) goto fail;
        }
    }
    uint32_t signature;
    if (!save_signature(save->info.map, save->version, &signature) || signature != save->signature ||
        !DC_ValidateMissionArchive(records + (size_t)save->objects * sizeof(savedmobj_t),
                                  save->mission_size)) goto fail;
    return true;
fail:
    W_FreeFile(file);
    return false;
}

bool DC_SaveInfo(const char *path, dc_saveinfo_t *info) {
    blob_t file;
    save_t save;
    if (!read_save(path, &file, &save)) return false;
    *info = save.info;
    W_FreeFile(&file);
    return true;
}

bool DC_SaveGame(const char *path, const char *name, const app_t *app,
                 const AiContext *ai, const hudtext_t *hud) {
    if (netgame || !level.map_path[0] || !level.blocked || !level.sight.cells) return false;
    save_t save = {.magic = "ORTSDC1", .version = SAVE_VERSION, .header_size = sizeof(save),
        .object_size = sizeof(savedmobj_t), .width = level.width, .height = level.height,
        .time = leveltime, .speed = game_speed, .vents = level.resource_vent_count,
        .paused = paused, .camera = app->cam, .daylight = level.daylight,
        .random = level.random_index, .slot_end = level.slot_end, .next_id = level.next_mobj_id,
        .next_order = level.next_move_order_id, .ai = *ai, .hud = *hud};
    save.ai.game = NULL;
    snprintf(save.info.name, sizeof(save.info.name), "%s", name);
    snprintf(save.info.map, sizeof(save.info.map), "%s", level.map_path);
    if (!save_signature(level.map_path, save.version, &save.signature)) {
        return false;
    }
    const dc_skirmish_t *setup = DC_LevelSkirmish(&level);
    if (setup) { save.info.skirmish = true; save.info.setup = *setup; }
    memcpy(save.resources, level.player_resources, sizeof(save.resources));
    memcpy(save.income_scale, level.income_scale, sizeof(save.income_scale));
    memcpy(save.offers, level.alliance_offers, sizeof(save.offers));
    memcpy(save.peace, level.peace, sizeof(save.peace));
    memcpy(save.vision, level.sight.allies, sizeof(save.vision));
    memcpy(save.exo_income, level.exo_income, sizeof(save.exo_income));
    memcpy(save.upgrades, level.upgrades, sizeof(save.upgrades));
    memcpy(save.purchases, level.purchases, sizeof(save.purchases));
    const void *mission = DC_MissionArchive(&save.mission_size);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) ++save.objects;
    size_t cells = (size_t)level.width * level.height;
    size_t size = cells * 5 + (size_t)save.vents * sizeof(resourcevent_t) +
        (size_t)save.objects * sizeof(savedmobj_t) + save.mission_size + sizeof(dc_history_t);
    if (size > UINT32_MAX) return false;
    save.body_size = size;
    uint8_t *body = malloc(size);
    if (!body) return false;
    uint8_t *next = body;
    memcpy(next, level.blocked, cells); next += cells;
    memcpy(next, level.sight.cells, cells * 4); next += cells * 4;
    if (save.vents) memcpy(next, level.resource_vents, (size_t)save.vents * sizeof(resourcevent_t));
    next += (size_t)save.vents * sizeof(resourcevent_t);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *object = (mobj_t *)th;
        savedmobj_t record = {.object = *object, .removed = !th->function,
            .target = object->target ? object->target->id : 0,
            .attack = object->attack.target ? object->attack.target->id : 0,
            .base = object->harvest.base ? object->harvest.base->id : 0,
            .production = object->production != NULL};
        if (record.production) record.queue = *object->production;
        record.object.thinker = (thinker_t){0};
        record.object.info = NULL;
        record.object.target = record.object.attack.target = record.object.harvest.base = NULL;
        record.object.production = NULL;
        memcpy(next, &record, sizeof(record)); next += sizeof(record);
    }
    if (save.mission_size) memcpy(next, mission, save.mission_size);
    /* preserve elapsed presentation time across processes */
    dc_history_t history = DC_History() ? *DC_History() : (dc_history_t){0};
    history.start = (uint32_t)I_GetTicks() - history.start;
    memcpy(next + save.mission_size, &history, sizeof(history));
    save.checksum = checksum(&save, sizeof(save)) ^ checksum(body, size);
    char temporary[1280];
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *file = fopen(temporary, "wb");
    bool ok = file && fwrite(&save, sizeof(save), 1, file) == 1 && fwrite(body, size, 1, file) == 1;
    if (file && fclose(file)) ok = false;
    free(body);
    if (ok && !rename(temporary, path)) return true;
    remove(temporary);
    return false;
}

static mobj_t *reference(mobj_t **objects, int count, uint32_t id) {
    for (int i = 0; id && i < count; ++i) if (objects[i]->id == id) return objects[i];
    return NULL;
}

bool DC_LoadGame(const char *path, app_t *app, AiContext *ai, hudtext_t *hud) {
    blob_t file;
    save_t save;
    if (netgame || !read_save(path, &file, &save)) return false;
    bool ok = false;
    size_t cells = (size_t)save.width * save.height;
    const uint8_t *next = file.bytes + sizeof(save) + cells * 5;
    resourcevent_t *vents = save.vents ? malloc((size_t)save.vents * sizeof(*vents)) : NULL;
    mobj_t **objects = calloc((size_t)save.objects + 1, sizeof(*objects));
    if ((save.vents && !vents) || !objects || save.width != level.width ||
        save.height != level.height || strcmp(save.info.map, level.map_path)) goto done;
    if (save.vents) memcpy(vents, next, (size_t)save.vents * sizeof(*vents));
    next += (size_t)save.vents * sizeof(*vents);
    for (int i = 0; i < save.objects; ++i) {
        savedmobj_t record;
        memcpy(&record, next + (size_t)i * sizeof(record), sizeof(record));
        objects[i] = malloc(sizeof(*objects[i]));
        if (!objects[i]) goto done;
        *objects[i] = record.object;
        mobj_t *unit = objects[i];
        if (save.version < 12 && unit->type_id != MT_DROPSHIP && (unit->traits & MF_FLY)) {
            // the old direct-flight counter occupied the rejoin byte
            unit->special.rejoin = 0;
        }
        if (save.version == 1) {
            unit->trip_cell  = 0;
            unit->capturable = DC_CAPTURE_NONE;
        }
        if (save.version < 13) {
            int boundary = sprite_boundary(save.version);
            if (unit->core.sprite_id >= boundary) {
                unit->core.sprite_id += NUMSPRITES - boundary;
            }
            if (save.version < 11 && unit->core.state_id == S_ALIEN_RSCHIVE_STND) {
                const state_t *state = &states[S_ALIEN_RSCHIVE_STND];
                unit->core.sprite_id = state->sprite;
                unit->core.frame     = state->frame;
                unit->core.tics      = state->tics;
            }
        }
        if (save.version < 7 && unit->type_id != MT_DROPSHIP) {
            // v6 reserved these last eight bytes for dropships only
            memset((uint8_t *)&unit->special + offsetof(dc_special_t, guard_wait), 0, sizeof(dc_special_t) - offsetof(dc_special_t, guard_wait));
        }
        if (save.version < 7 && unit->core.state_id >= S_LENS_IDLE && unit->core.state_id <= S_PORT_MOVE) {
            unit->core.tics = P_StateTics(&states[unit->core.state_id], 0);
            unit->core.position.z = DC_FLIGHT_HEIGHT * DC_NATIVE_SCALE;
        }
        if (save.version == 1 && !save.info.skirmish && unit->team < DC_PLAYER_COUNT && unit->allegiance != ALLEGIANCE_NEUTRAL) {
            unit->owner = unit->team;
        }
        if (save.version == 1 && unit->native_type_id >= DC_TYPE_HUMAN_COMMANDER && unit->native_type_id <= DC_TYPE_GRAY_COMMANDER_MAX) {
            unit->type_id = unit->native_type_id < DC_TYPE_GRAY_COMMANDER ? MT_HUMAN_COMMANDER : MT_GRAY_COMMANDER;
            unit->speed   = type_info(unit->type_id)->speed;
        }
        unit->info = type_info(unit->type_id);
        if (save.version < 10) {
            // a scripted city replacement keeps the city slot's elevation.
            if (unit->type_id == MT_PIMPTOWR && ivec2_equal(unit->core.render_offset, (ivec2_t){0})) {
                unit->core.position.z = mobjinfo[MT_PIMPTOWR].spawnz;
            }
            if (unit->core.state_id == S_ALIEN_MINDHIVE_STND || unit->core.state_id == S_ALIEN_MINDHIVE2_STND || unit->core.state_id == S_ALIEN_MINDHIVE3_STND) {
                unit->core.frame = states[unit->core.state_id].frame + unit->core.state_frame % states[unit->core.state_id].count;
            }
        }
        if (save.version < 9 && unit->type_id == MT_DROPSHIP) {
            unit->team       = DC_TEAM_NEUTRAL;
            unit->allegiance = ALLEGIANCE_NEUTRAL;
        }
        if (save.version < 9 && unit->type_id != MT_DROPSHIP) {
            if (unit->native_type_id != DC_TYPE_FIELD) {
                unit->special.transition    = 0;
                unit->special.blood_pending = 0;
                unit->special.blood_wait    = 0;
                unit->special.active_x      = (uint16_t)(unit->movement.goal.x / DC_NATIVE_SCALE);
                unit->special.active_y      = (uint16_t)(unit->movement.goal.y / DC_NATIVE_SCALE);
            }
            if (unit->type_id == MT_SCOUT || unit->type_id == MT_ORTU || unit->type_id == MT_MEDI_CRAFT || unit->type_id == MT_ZISP || unit->type_id == MT_AVII || unit->type_id == MT_AIRD || unit->type_id == MT_SHRI || unit->type_id == MT_VATO || unit->type_id == MT_URUR) {
                unit->core.position.z = DC_FLIGHT_HEIGHT * DC_NATIVE_SCALE;
            }
            unit->special.rejoin     = 0;
            unit->movement.path.goal = unit->movement.goal;
            if (unit->core.state_id == S_SLUG_WORK1 || unit->core.state_id == S_BEAC_STAND1 || unit->core.state_id == S_BEEK_IDLE) {
                const state_t *state   = &states[unit->core.state_id];
                unit->core.state_frame = (unsigned)unit->core.state_frame % P_StateFrames(state);
                unit->core.frame       = state->frame + unit->core.state_frame;
                unit->core.tics        = P_StateTics(state, unit->core.state_frame);
            }
        }
        if (save.version < 8 && unit->type_id != MT_DROPSHIP) {
            unit->special.slot = 0;
            if (unit->type_id == MT_VENT) {
                unit->special.dock_ticks = 0;
            }
        }
        if (save.version < 7 && unit->type_id == MT_DROPSHIP) {
            unit->traits             = MF_RENDERABLE | MF_FLY | MF_NOBLOCKMAP;
            unit->speed              = unit->info->speed;
            unit->movement.order_id  = 0;
            unit->drop.stage         = unit->drop.payload_index < unit->drop.payload_count ? DC_SHIP_ALIGN : DC_SHIP_ASCEND;
            unit->core.state_id      = S_DROP_MOVE1;
            unit->core.state_frame   = 0;
            unit->core.tics          = P_StateTics(&states[S_DROP_MOVE1], 0);
        }
        if (unit->type_id == MT_EXPLOITER && unit->speed == FIXED_LIT(3.5)) {
            unit->speed = unit->info->speed;
        }
        if (save.info.skirmish && unit->waypoints.count) {
            DC_PreparePatrol(unit);
        }
        objects[i]->thinker.function = record.removed ? NULL : P_MobjThinker;
        if (record.production) {
            objects[i]->production = malloc(sizeof(record.queue));
            if (!objects[i]->production) goto done;
            *objects[i]->production = record.queue;
        }
    }
    for (int i = 0; i < save.objects; ++i) {
        savedmobj_t record;
        memcpy(&record, next + (size_t)i * sizeof(record), sizeof(record));
        objects[i]->target = reference(objects, save.objects, record.target);
        objects[i]->attack.target = reference(objects, save.objects, record.attack);
        objects[i]->harvest.base = reference(objects, save.objects, record.base);
    }
    next += (size_t)save.objects * sizeof(savedmobj_t);
    if (!DC_RestoreMission(next, save.mission_size)) goto done;
    dc_history_t *history = DC_History();
    if (history) {
        *history = (dc_history_t){0};
        if (save.version >= 6) {
            memcpy(history, next + save.mission_size, sizeof(*history));
            history->start = (uint32_t)I_GetTicks() - history->start;
        }
    }
    P_FreeThinkers();
    for (int i = 0; i < save.objects; ++i) P_AddThinker(&objects[i]->thinker);
    memcpy(level.blocked, file.bytes + sizeof(save), cells);
    memcpy(level.sight.cells, file.bytes + sizeof(save) + cells, cells * 4);
    free(level.resource_vents);
    level.resource_vents = vents; vents = NULL;
    level.resource_vent_count = save.vents;
    leveltime = save.time;
    paused = save.paused;
    D_SetGameSpeed(save.speed);
    app->cam = save.camera;
    level.daylight = save.daylight;
    level.random_index = save.random;
    level.slot_end     = save.version >= 12 ? save.slot_end : 0;
    level.next_mobj_id = save.next_id;
    level.next_move_order_id = save.next_order;
    P_NavFree(&level);
    memcpy(level.player_resources, save.resources, sizeof(save.resources));
    memcpy(level.income_scale, save.income_scale, sizeof(save.income_scale));
    memcpy(level.alliance_offers, save.offers, sizeof(save.offers));
    memcpy(level.peace, save.peace, sizeof(save.peace));
    memcpy(level.sight.allies, save.vision, sizeof(save.vision));
    memcpy(level.exo_income, save.exo_income, sizeof(save.exo_income));
    memcpy(level.upgrades, save.upgrades, sizeof(save.upgrades));
    memcpy(level.purchases, save.purchases, sizeof(save.purchases));
    *ai = save.ai;
    P_AiAttachGame(ai, G_AiInterface());
    *hud = save.hud;
    G_ClearTiccmds();
    ok = true;
done:
    if (!ok && objects) for (int i = 0; i < save.objects; ++i) {
        if (objects[i]) free(objects[i]->production);
        free(objects[i]);
    }
    free(objects); free(vents);
    W_FreeFile(&file);
    return ok;
}
