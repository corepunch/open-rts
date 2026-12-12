#include "z_local.h"
#include "info.h"
#include "music.h"
#include <stdio.h>
#include <string.h>

/* WinZ's 33-byte sound records carry the rate at name + 21. All members
 * used here are unsigned 8-bit mono RAW at 11025 Hz (docs/Z_EXPANSION.md). */
enum {
    CLICK = 1, BEEP, RIFLE, FLAMER, LASER, GATLING, JEEP, LIGHT, MEDIUM, HEAVY,
    LIGHT_GUN, MACHINE_GUN, EXPLOSION, NUM_SAMPLES
};

#ifdef RTS_MUSIC_MIDI
static char music_root[1024];
static bool attempted;

void G_StopMusic(void) {
    S_StopTrack();
    attempted = false;
}

static void level_start(const level_t *map, const char *root) {
    (void)map; (void)root;
    G_StopMusic();
}

void G_UpdateMusic(const level_t *map) {
    if (!attempted) {
        char path[1100];
        if (map && map->tileset_name[0])
            snprintf(path, sizeof(path), "%s/AUDIO/A%c1.MID", music_root, map->tileset_name[0]);
        else M_PathJoin(path, sizeof(path), music_root, "AUDIO/AOPTIONS.MID");
        S_PlayTrack(path, true);
        attempted = true;
    }
    S_StreamTrack();
}
#endif

static bool load_sound(const char *root) {
    static const char *const files[NUM_SAMPLES] = {
        NULL, "CLICK1L", "BEEP1L", "RIFLE3", "FLAMER", "LASERGUN", "GATTGUN", "JEEPMGUN",
        "LTANKGUN", "MTANKGUN", "HTANKGUN", "LTGUN", "MACHGUN2", "ZEXPLO3"
    };
    char path[1100];
    M_PathJoin(path, sizeof(path), root, "LEVELS.DAT");
    blob_t b;
    if (!W_ReadFile(path, &b)) return false;
    bool supported = Z_IsExpansionCatalog(&b);
    W_FreeFile(&b);
    if (!supported) return false;
#ifdef RTS_MUSIC_MIDI
    if (snprintf(music_root, sizeof(music_root), "%s", root) >= (int)sizeof(music_root)) return false;
#endif
    for (int id = 1; id < NUM_SAMPLES; ++id) {
        if (S_AddSfx(&(sfxinfo_t){0}) != id) return false;
        snprintf(path, sizeof(path), "%s/AUDIO/%s.RAW", root, files[id]);
        FILE *file = fopen(path, "rb");
        if (!file) continue;
        fclose(file);
        if (!W_ReadFile(path, &b)) continue;
        S_LoadPCM(id, b.bytes, b.size, 11025, 1, 8);
        W_FreeFile(&b);
    }
    return true;
}

static int actor_sound(const mobj_t *actor, soundevent_t event) {
    if (event == SE_SELECT || event == SE_READY) return BEEP;
    if (event == SE_ACK) return CLICK;
    if (event == SE_EXPLODE || event == SE_DEATH) return EXPLOSION;
    if (event != SE_ATTACK) return 0;
    switch (actor->type_id) {
    case MT_UNIT_GRUNT:
    case MT_UNIT_SNIPER: return RIFLE;
    case MT_UNIT_PSYCHO: return MACHINE_GUN;
    case MT_UNIT_PYRO: return FLAMER;
    case MT_UNIT_LASER: return LASER;
    case MT_UNIT_GATLING: return GATLING;
    case MT_UNIT_JEEP: return JEEP;
    case MT_UNIT_LIGHT_TANK: return LIGHT;
    case MT_UNIT_MED_TANK: return MEDIUM;
    case MT_UNIT_HEAVY_TANK: return HEAVY;
    case MT_UNIT_LIGHT_GUN: return LIGHT_GUN;
    default: return 0;
    }
}

const soundinfo_t z_soundinfo = {
    .init = load_sound,
    .actor_sound = actor_sound,
    .ui = {[UI_SOUND_CLICK] = CLICK},
#ifdef RTS_MUSIC_MIDI
    .level_start = level_start,
#endif
};
