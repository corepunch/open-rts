#define _DEFAULT_SOURCE
#include "kknd.h"
#include "info.h"
#include "music.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* The SOUN member of a DATA/SLV file starts with the sample count, rate,
 * bits, bytes per sample and an offset relative to the DATA segment. */
enum { CLICK = 1, SELECT, ACK, FIRE, SHOT, DEATH, BLAST, READY, BANK_SIZE };
static int bank[2][BANK_SIZE];

#if defined(RTS_MUSIC_MP3) || defined(RTS_MUSIC_SON)
static char soundtrack[1024];
static int next_track;
static bool silent;

void G_StopMusic(void) {
    S_StopTrack();
    next_track = 0;
    silent = false;
}

void G_UpdateMusic(const level_t *map) {
    if (silent || S_StreamTrack()) return;
    /* Use the installed CD playlist in the menu and the faction's native
     * SIFF tracks in a level. Missing music never blocks the game. */
    char path[1100];
#ifdef RTS_MUSIC_SON
    if (map) {
        const char *side = KK_OwnerFaction(consoleplayer) == 2 ? "MUTE" : "SURV";
        for (int attempt = 0; attempt < 3; ++attempt) {
            snprintf(path, sizeof(path), "%s/LEVELS/%s%d.SON", soundtrack, side, next_track + 1);
            next_track = (next_track + 1) % 3;
            if (S_PlayTrack(path, false)) return;
        }
    }
#else
    (void)map;
#endif
#ifdef RTS_MUSIC_MP3
    for (int attempt = 0; attempt < 10; ++attempt) {
        snprintf(path, sizeof(path), "%s/MP3/T%02d.MP3", soundtrack, next_track + 1);
        next_track = (next_track + 1) % 10;
        if (S_PlayTrack(path, false)) return;
    }
#endif
    silent = true;
}

static void level_start(const level_t *map, const char *root) {
    (void)map; (void)root;
    G_StopMusic();
}
#endif

static bool load_sound(const char *root) {
    static const char *const names[2][BANK_SIZE] = {
        {NULL, "tick.smp", "s-orders.smp", "s-okay.smp", "flame.smp", "machgun.smp", "groan1.smp", "expl.smp", "s-ready.smp"},
        {NULL, "tick.smp", "m-imwait.smp", "m-okay.smp", "flame.smp", "machgun.smp", "groan1.smp", "expl.smp", "m-doneit.smp"}
    };
#if defined(RTS_MUSIC_MP3) || defined(RTS_MUSIC_SON)
    if (snprintf(soundtrack, sizeof(soundtrack), "%s", root) >= (int)sizeof(soundtrack)) return false;
#endif
    for (int side = 0; side < 2; ++side) {
        for (int i = CLICK; i < BANK_SIZE; ++i)
            bank[side][i] = S_AddSfx(&(sfxinfo_t){0});
        char path[1100];
        M_PathJoin(path, sizeof(path), root, side ? "LEVELS/MUTE.SLV" : "LEVELS/SURV.SLV");
        FILE *file = fopen(path, "rb");
        if (!file) continue;
        fclose(file);
        blob_t blob;
        const uint8_t *data;
        size_t size;
        if (!open_lvl(path, &blob, &data, &size)) continue;
        for (int object = 0; object < 200; ++object) {
            uint32_t off;
            if (!lvl_asset(data, size, "SOUN", object, &off) || !range_ok(size, off, 72)) continue;
            const uint8_t *row = data + off;
            uint32_t samples = read_u32_le(row), rate = read_u32_le(row + 4);
            uint32_t bits = read_u32_le(row + 8), stride = read_u32_le(row + 12), start = read_u32_le(row + 16);
            if ((stride != 1 && stride != 2) || bits != stride * 8 || start > size ||
                !samples || samples > (size - start) / stride || start < off + 72) continue;
            for (int i = CLICK; i < BANK_SIZE; ++i) {
                if (!strncasecmp((const char *)row + 52, names[side][i], 20))
                    S_LoadPCM(bank[side][i], data + start, (size_t)samples * stride, rate, 1, bits);
            }
        }
        W_FreeFile(&blob);
    }
    return true;
}

static int actor_sound(const mobj_t *actor, soundevent_t event) {
    const char *name = (unsigned)actor->type_id < NUMMOBJTYPES ? cplc_names[actor->type_id] : NULL;
    const int *sounds = bank[name && !strncmp(name, "UNIT_MUTE_", 10)];
    switch (event) {
    case SE_SELECT: return sounds[SELECT];
    case SE_ACK: return sounds[ACK];
    case SE_READY: return sounds[READY];
    case SE_DEATH: return sounds[actor->type_id >= MT_SURV_RIFLEMAN && actor->type_id <= MT_MUTE_CRAZY_HARRY ? DEATH : BLAST];
    case SE_EXPLODE: return sounds[BLAST];
    case SE_ATTACK:
        if (actor->type_id == MT_SURV_FLAMER || actor->type_id == MT_MUTE_PYROMANIAC) return sounds[FIRE];
        if (actor->type_id == MT_SURV_RIFLEMAN || actor->type_id == MT_SURV_SWAT ||
            actor->type_id == MT_SURV_DIRT_BIKE || actor->type_id == MT_MUTE_BERSERKER) return sounds[SHOT];
        return 0;
    default: return 0;
    }
}

const soundinfo_t kk_soundinfo = {
    .init = load_sound,
    .actor_sound = actor_sound,
    .ui = {[UI_SOUND_CLICK] = CLICK},
#if defined(RTS_MUSIC_MP3) || defined(RTS_MUSIC_SON)
    .level_start = level_start,
#endif
};
