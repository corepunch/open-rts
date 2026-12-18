#include "engine.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#ifdef RTS_MODULE_WARCRAFT_2
static const char magic[] = "ORTSDEMO2";
static bool       legacy, playing;

bool W2_Playback(void) {
    return playing;
}

bool W2_Legacy(void)            {
    return legacy;
}

void W2_SetLegacy(bool enabled) {
    legacy = enabled;
}
#else
static const char magic[] = "ORTSDEMO1";
#endif
enum { DEMO_MAX_NOTE = 512 };
demofile_t *demorecording;

static bool put_uint(FILE *file, uint32_t value) {
    uint8_t bytes[] = {value, value >> 8, value >> 16, value >> 24};
    return fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
}

static bool get_uint(FILE *file, uint32_t *value) {
    uint8_t bytes[4];
    if (fread(bytes, 1, sizeof(bytes), file) != sizeof(bytes)) return false;
    *value = read_u32_le(bytes);
    return true;
}

static bool next_record(demofile_t *demo) {
    uint32_t tic;
    int record = fgetc(demo->file);
    if (record == EOF || !get_uint(demo->file, &tic) || tic > INT32_MAX ||
        tic < (uint32_t)demo->tic || !get_uint(demo->file, &demo->length))
        return false;
    demo->tic = (int)tic;
    demo->record = (uint8_t)record;
    return true;
}

bool G_BeginRecording(demofile_t *demo, const char *path, const char *map, bool scene, int runtime,
                      uint32_t signature) {
    size_t length = strlen(map) + 1;
    if (length > sizeof(demo->map) || runtime < 0) return false;
    *demo = (demofile_t){.scene = scene, .runtime = runtime};
    demo->file = fopen(path, "wb");
    if (!demo->file) return false;
    size_t id = strlen(g_game_id) + 1;
    if (fwrite(magic, 1, sizeof(magic), demo->file) == sizeof(magic) &&
        fwrite(g_game_id, 1, id, demo->file) == id &&
        fputc(RTS_TICRATE, demo->file) != EOF && fputc(scene, demo->file) != EOF &&
        put_uint(demo->file, (uint32_t)game_speed) && put_uint(demo->file, signature) &&
        put_uint(demo->file, (uint32_t)runtime) && put_uint(demo->file, (uint32_t)length) &&
#ifdef RTS_MODULE_WARCRAFT_2
        fwrite(&level.w2_match.setup, sizeof(level.w2_match.setup), 1, demo->file) == 1 &&
#endif
        fwrite(map, 1, length, demo->file) == length) return true;
    G_CloseDemo(demo);
    return false;
}

bool G_OpenDemo(demofile_t *demo, const char *path) {
    *demo = (demofile_t){0};
    demo->file = fopen(path, "rb");
    if (!demo->file) return false;
    char header[sizeof(magic)], game[64];
    uint32_t length, runtime, speed;
    size_t id = strlen(g_game_id) + 1;
    if (fread(header, 1, sizeof(header), demo->file) != sizeof(header) ||
#ifdef RTS_MODULE_WARCRAFT_2
        (memcmp(header, magic, sizeof(magic)) && memcmp(header, "ORTSDEMO1", sizeof(magic))) ||
#else
        memcmp(header, magic, sizeof(magic)) ||
#endif
        id > sizeof(game) ||
        fread(game, 1, id, demo->file) != id || memcmp(game, g_game_id, id) ||
        fgetc(demo->file) != RTS_TICRATE) goto invalid;
#ifdef RTS_MODULE_WARCRAFT_2
    bool       old   = header[sizeof(magic) - 2] == '1';
    w2_setup_t setup = {0};
#endif
    int scene = fgetc(demo->file);
    if ((scene != 0 && scene != 1) || !get_uint(demo->file, &speed) || speed < 10 || speed > 200 ||
        !get_uint(demo->file, &demo->signature) || !get_uint(demo->file, &runtime) ||
        runtime > INT32_MAX || !get_uint(demo->file, &length) ||
#ifdef RTS_MODULE_WARCRAFT_2
        (!old && (fread(&setup, sizeof(setup), 1, demo->file) != 1 || !W2_ValidSetup(&setup))) ||
#endif
        length < 2 || length > sizeof(demo->map) ||
        fread(demo->map, 1, length, demo->file) != length ||
        memchr(demo->map, 0, length) != demo->map + length - 1 ||
        !next_record(demo)) goto invalid;
#ifdef RTS_MODULE_WARCRAFT_2
    playing = true;
    W2_SetLegacy(old);
    W2_Configure(old ? NULL : &setup);
#endif
    demo->scene = scene != 0;
    demo->runtime = (int)runtime;
    demo->speed = (int)speed;
    return true;
invalid:
    G_CloseDemo(demo);
    return false;
}

static bool write_record(demofile_t *demo, int tic, int record, const void *data, size_t length) {
    if (!demo || !demo->file || demo->failed || tic < demo->tic) return false;
    demo->tic = tic;
    demo->failed = fputc(record, demo->file) == EOF || !put_uint(demo->file, (uint32_t)tic) ||
        !put_uint(demo->file, (uint32_t)length) || (length && fwrite(data, 1, length, demo->file) != length);
    return !demo->failed;
}

bool G_WriteDemoTiccmd(demofile_t *demo, int tic, int player, const ticcmd_t *cmd) {
    if (cmd->order == TC_NONE) return true;
    if (player < 0 || player >= RTS_MODEL_MAX_PLAYERS || cmd->internal ||
        (unsigned)cmd->order >= TC_MAX || cmd->count > MAXCOMMANDUNITS ||
        (cmd->order == TC_PATH && (cmd->path.count < 1 || cmd->path.count > MAXWAYPOINTS))) return false;
    uint8_t data[1 + TICCMD_WIRE_MAX];
    data[0] = (uint8_t)player;
    return write_record(demo, tic, 'C', data, 1 + G_EncodeTiccmd(data + 1, cmd));
}

bool G_WriteDemoNote(demofile_t *demo, int tic, char kind, const char *text) {
    size_t length = strlen(text) + 1;
    return (kind == 'N' || (kind == 'S' && demo->scene)) && length <= DEMO_MAX_NOTE &&
        write_record(demo, tic, kind, text, length);
}

static bool stage_values(const char *text, const char *verb, int64_t *values, int count) {
    size_t n = strlen(verb);
    if (strncmp(text, verb, n) || text[n] != ' ') return false;
    text += n;
    for (int i = 0; i < count; ++i) {
        if (*text != ' ') return false;
        char *end;
        errno = 0;
        values[i] = strtoll(text, &end, 10);
        if (text == end || errno) return false;
        text = end;
    }
    return *text == 0;
}

/* Scene setup and map events precede the same input-driven simulation.
 * No scenario event is accepted in a recorded ordinary game. */
bool G_RunDemoStage(const char *text) {
    int64_t values[4];
    if (stage_values(text, "spawn", values, 4)) {
        int64_t type = values[0], player = values[1];
        if (type < 1 || type > UINT16_MAX || !P_ActorType((uint16_t)type) ||
            player < 0 || player >= RTS_MODEL_MAX_PLAYERS ||
            values[2] < 0 || values[2] > INT32_MAX || values[3] < 0 || values[3] > INT32_MAX) return false;
        fixed2_t point = {(fixed_t)values[2], (fixed_t)values[3]};
        if (!L_Contains(&level, fixed_floor_int(point.x), fixed_floor_int(point.y))) return false;
        mobj_t *mo = P_SpawnMobj(fixed3_from_fixed2(point, 0), (uint16_t)type);
        if (!mo) return false;
        mo->owner = mo->team = (uint8_t)player;
        mo->allegiance = player == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
        mo->core.angle = ANG270;
        P_UpdateSight();
        return true;
    }
    if (stage_values(text, "stock", values, 3)) {
        int64_t player = values[0], resource = values[1], value = values[2];
        if (player < 0 || player >= RTS_MODEL_MAX_PLAYERS || resource < 0 ||
            resource >= RTS_MAX_RESOURCES || value < 0 || value > INT32_MAX) return false;
        P_AddResource(&level, (int)player, (int)resource, (int)value);
        return true;
    }
    bool damage = stage_values(text, "damage", values, 2);
    if (damage || stage_values(text, "remove", values, 1)) {
        if (values[0] < 1 || values[0] > UINT32_MAX) return false;
        mobj_t *mo = P_MobjById((uint32_t)values[0]);
        if (!mo) return false;
        if (!damage) P_RemoveMobj(mo);
        else if (values[1] > 0 && values[1] <= 100000) P_DamageMobj(mo, NULL, (int)values[1]);
        else return false;
        return true;
    }
    return false;
}

bool G_ReadDemoTic(demofile_t *demo, int tic, bool (*note)(const char *, int, void *), void *context) {
    if (!demo->file || demo->failed || demo->finished) return false;
    demo->hold = false;
    while (demo->tic <= tic) {
        uint8_t data[1 + TICCMD_WIRE_MAX];
        if (demo->tic != tic || demo->length > sizeof(data) ||
            fread(data, 1, demo->length, demo->file) != demo->length) break;
        if (demo->record == 'E' && demo->length == 4 && fgetc(demo->file) == EOF && !ferror(demo->file)) {
            uint32_t expected = read_u32_le(data), actual = G_Consistency();
            if (actual != expected) {
                fprintf(stderr, "Demo diverged at tic %d: expected %08x, got %08x\n", tic, expected, actual);
                demo->failed = true;
                return false;
            }
            demo->finished = true;
            return false;
        }
        if (demo->record == 'C') {
            ticcmd_t cmd = {0};
            if (demo->length <= 1 || data[0] >= RTS_MODEL_MAX_PLAYERS ||
                G_DecodeTiccmd(data + 1, demo->length - 1, &cmd) != demo->length - 1 ||
                cmd.order == TC_RESYNC) break;
            G_RunTiccmd(data[0], &cmd);
        } else if ((demo->record == 'N' || demo->record == 'S') && demo->length &&
                   demo->length <= DEMO_MAX_NOTE && memchr(data, 0, demo->length) == data + demo->length - 1) {
            const char *text = (const char *)data;
            if (demo->record == 'S') {
                if (!demo->scene || !G_RunDemoStage(text)) break;
            } else if (!demo->scene && !strcmp(text, "hold")) demo->hold = true;
            else if (note && !note(text, tic, context)) break;
        } else break;
        if (!next_record(demo)) break;
        if (demo->tic > tic) return true;
    }
    if (demo->tic > tic) return true;
    demo->failed = true;
    fprintf(stderr, "Invalid demo record at tic %d\n", tic);
    return false;
}

bool G_EndRecording(demofile_t *demo, int tic) {
    if (!demo->file) return false;
    uint32_t hash = G_Consistency();
    uint8_t bytes[] = {hash, hash >> 8, hash >> 16, hash >> 24};
    bool ok = write_record(demo, tic, 'E', bytes, sizeof(bytes));
    if (fclose(demo->file)) ok = false;
    demo->file = NULL;
    return ok;
}

void G_CloseDemo(demofile_t *demo) {
#ifdef RTS_MODULE_WARCRAFT_2
    if (demo->file && demo != demorecording) {
        playing = false;
        W2_SetLegacy(false);
        W2_Configure(NULL);
        W2_SetCampaign(0, false);
    }
#endif
    if (demo->file) fclose(demo->file);
    *demo = (demofile_t){0};
}
