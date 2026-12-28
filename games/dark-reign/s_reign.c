#include "dr_assets.h"
#include "info.h"
#include "music.h"
#include <dirent.h>
#include <strings.h>

static dr_voice_t voices[NUMMOBJTYPES];
static int samples[NUMMOBJTYPES][9]; /* four selects, four replies, one death */
static char directory[1024];
static bool expanded;

#ifdef RTS_MUSIC_OGG
/* The GOG disc tracks are named TrackNN.ogg, with gaps in the sequence. */
static char tracks[100][12];
static int next_track;
static bool have_tracks;

void G_StopMusic(void) {
    S_StopTrack();
}

void G_UpdateMusic(const level_t *map) {
    (void)map;
    if (!have_tracks || S_StreamTrack()) return;
    for (int i = 0; i < 100; ++i) {
        const char *name = tracks[next_track];
        next_track = (next_track + 1) % 100;
        if (*name && S_PlayTrack(M_va("%s/music/%s", directory, name), false)) {
            S_StreamTrack();
            return;
        }
    }
    have_tracks = false;
}

static void scan_music(void) {
    have_tracks = false;
    next_track = 0;
    memset(tracks, 0, sizeof(tracks));
    DIR *dir = opendir(M_va("%s/music", directory));
    if (!dir) return;
    for (struct dirent *entry; (entry = readdir(dir)); ) {
        const char *name = entry->d_name;
        if (strlen(name) != 11 || strncasecmp(name, "track", 5) ||
            strspn(name + 5, "0123456789") != 2 || strcasecmp(name + 7, ".ogg")) continue;
        memcpy(tracks[atoi(name + 5)], name, 12);
        have_tracks = true;
    }
    closedir(dir);
}
#endif

static bool init(const char *root) {
    if (strlen(root) >= sizeof(directory)) return false;
    strcpy(directory, root);
    memset(samples, 0, sizeof(samples));
    memset(voices, 0, sizeof(voices));
#ifdef RTS_MUSIC_OGG
    scan_music();
#endif
    return true;
}

static void start_level(const level_t *map, const char *root) {
    for (int i = 0; i < NUMMOBJTYPES; ++i)
        for (int j = 0; j < 9; ++j)
            if (samples[i][j]) S_UnloadSound(samples[i][j]);
    memset(voices, 0, sizeof(voices));
    expanded = DR_ReadVoices(root, map->map_path, voices);
}

/* Decode only samples actually requested by this map. Use the same slot
 * again on subsequent maps so repeated play never exhausts the sfx table. */
static int sample(int *id, const char *name) {
    if (!*id) *id = S_AddSfx(&(sfxinfo_t){0});
    sfxinfo_t *sfx = S_Sfx(*id);
    if (!sfx) return 0;
    if (sfx->data) return *id;
    blob_t wav;
    if ((!expanded || !DR_ReadFtg(M_va("%s/sndfx/SOUNDSEX.FTG", directory), name, &wav)) &&
        !DR_ReadFtg(M_va("%s/sndfx/SOUNDS.FTG", directory), name, &wav)) return 0;
    bool ok = S_LoadSound(*id, wav.bytes, wav.size);
    W_FreeFile(&wav);
    return ok ? *id : 0;
}

static int actor_sound(const mobj_t *actor, soundevent_t event) {
    if (!actor->type_id || actor->type_id >= NUMMOBJTYPES) return 0;
    const dr_voice_t *voice = &voices[actor->type_id];
    int *ids = samples[actor->type_id];
    if (event == SE_DEATH) return voice->death[0] ? sample(&ids[8], voice->death) : 0;
    if (event != SE_SELECT && event != SE_ACK) return 0;
    const char (*names)[32] = event == SE_SELECT ? voice->select : voice->reply;
    if (event == SE_ACK) ids += 4;
    int count = 0;
    while (count < 4 && names[count][0]) ++count;
    if (!count) return 0;
    int first = S_Random() % count;
    for (int i = 0; i < count; ++i) {
        int n = (first + i) % count;
        int id = sample(ids + n, names[n]);
        if (id) return id;
    }
    return 0;
}

const soundinfo_t dr_soundinfo = {
    .init = init,
    .level_start = start_level,
    .actor_sound = actor_sound,
};
