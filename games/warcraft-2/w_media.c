#include "w2_local.h"
#include "w_media.h"
#include "music.h"

#include <stdio.h>
#include <string.h>

/* SNDDAT speech is a sequence of WAV records for each briefing. The
 * sentinel closes the last range. IDs are local to the sound bank. */
static const uint8_t speech[2][15] = {
    {4,6,8,10,12,14,15,17,19,20,21,23,24,26,27},
    {27,28,29,31,32,33,34,36,37,38,39,41,43,45,46},
};
static const uint8_t expansion[2][13] = {
    {55,57,59,61,64,66,69,72,74,76,79,81,83},
    {83,86,88,90,92,94,96,99,100,102,105,107,110},
};

static struct {
    char root[1024];
    const menu_t *briefing;
    int *cd_enabled;
    int next_voice, end_voice, voice, handle, next_track;
    bool in_level, playing, exhausted;
} media;

static void stop_voice(void) {
    if (media.voice) S_UnloadSound(media.voice);
    media.handle = 0;
    media.briefing = NULL;
}

void W2_BriefingSpeech(const menu_t *screen, int number, bool orc) {
    stop_voice();
    if (!I_SoundSampleRate() || number < 1 || number > 26) return;
    if (!media.voice) media.voice = S_AddSfx(&(sfxinfo_t){0});
    if (media.voice <= 0) return;
    const uint8_t *entries = number <= 14 ? speech[orc] : expansion[orc];
    int i = number <= 14 ? number - 1 : number - 15;
    media.next_voice = entries[i];
    media.end_voice = entries[i + 1];
    media.briefing = screen;
}

static void update_voice(void) {
    if (!media.briefing) return;
    if (currentmenu != media.briefing || !menuactive) {
        stop_voice();
        return;
    }
    if (media.handle && S_IsPlaying(media.handle)) return;
    S_UnloadSound(media.voice);
    while (media.next_voice < media.end_voice) {
        w2_blob_t blob = {0};
        bool have = w2_speech_blob(media.next_voice++, &blob) &&
                    S_LoadSound(media.voice, blob.data, blob.size);
        w2_blob_free(&blob);
        if (!have) continue;
        media.handle = S_StartLocalSound(media.voice);
        if (media.handle) return;
        S_UnloadSound(media.voice);
    }
    stop_voice();
}

void W2_StartMedia(const char *root, int *cd_enabled) {
    memset(&media, 0, sizeof(media));
    snprintf(media.root, sizeof(media.root), "%s", root);
    media.cd_enabled = cd_enabled;
}

void G_StopMusic(void) {
    stop_voice();
    S_StopTrack();
    memset(&media, 0, sizeof(media));
}

void G_UpdateMusic(const level_t *map) {
    if (!media.root[0]) return;
    update_voice();
    bool enabled = media.cd_enabled && *media.cd_enabled;
    if (media.in_level != (map != NULL) || enabled != media.playing) {
        S_StopTrack();
        media.in_level = map != NULL;
        media.playing = enabled;
        media.exhausted = false;
        media.next_track = map ? 2 : 1;
    }
    if (!enabled || media.exhausted || S_StreamTrack()) return;
    /* The optional disc rip starts with Fanfare. Play the remaining
     * numbered tracks as a playlist, independent of simulation RNG. */
    for (int attempts = 0; attempts < (map ? 15 : 1); ++attempts) {
        char path[1152];
        M_PathJoin(path, sizeof(path), media.root, M_va("MUSIC/TRACK%02d.MP3", media.next_track));
        if (map && ++media.next_track > 16) media.next_track = 2;
        if (S_PlayTrack(path, !map)) {
            S_StreamTrack();
            return;
        }
    }
    media.exhausted = true;
}

#ifdef RTS_SMACKER
/* An uncompressed WAR member starts with its length and an SMK signature.
 * Read just its directory word and header. Loading a whole CD archive for
 * each replay would need a second copy of the largest game resources. */
static long find_clip(const char *path, int bank, int id) {
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    long offset = -1;
    uint8_t bytes[8];
    if (fread(bytes, 1, 8, file) == 8 && read_u32_le(bytes) == 0x19 &&
        read_u16_le(bytes + 6) == bank && (unsigned)id < read_u16_le(bytes + 4) &&
        !fseek(file, 8 + id * 4, SEEK_SET) && fread(bytes, 1, 4, file) == 4) {
        uint32_t at = read_u32_le(bytes);
        if (at <= INT32_MAX - 8 && !fseek(file, at, SEEK_SET) && fread(bytes, 1, 8, file) == 8 &&
            !bytes[3] && read_u32_le(bytes) >= 104 && !memcmp(bytes + 4, "SMK", 3)) offset = (long)at + 4;
    }
    fclose(file);
    return offset;
}

static const struct { int entry; const char *name; } clips[] = {
    {6, "Introduction"}, {430, "Logo"}, {0, "Orc I"}, {2, "Orc II"}, {4, "Human finale"},
    {9, "Orc finale"}, {10, "Human III"}, {11, "Human I"}, {12, "Orc attack"},
    {14, "Human II"}, {16, "Beyond the Dark Portal"}, {17, "Alliance finale"}, {18, "Horde finale"},
    {3, "Human finale (alt)"}, {5, "Introduction (alt)"}, {8, "Orc finale (alt)"}, {15, "Portal (alt)"}
};

const char *W2_Clip(app_t *app, int index, bool play) {
    if ((unsigned)index >= sizeof(clips) / sizeof(*clips) || !I_CanPlayMovie(app) || netgame) return NULL;
    int id = clips[index].entry;
    char path[1152];
    M_PathJoin(path, sizeof(path), media.root, id == 430 ? "DATA/MAINDAT.WAR" : "DATA/MUDDAT.CUD");
    long offset = find_clip(path, id == 430 ? 1000 : 6000, id);
    if (offset < 0) return NULL;
    if (play && I_PlaySmackerAt(app, path, offset, nosound ? 0 : snd_volume) < 0) app->running = false;
    return clips[index].name;
}
#endif
