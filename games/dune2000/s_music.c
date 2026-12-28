#include "d2k_local.h"
#include "w_aud.h"
#include <strings.h>

/* Track keys in text.uib order, after the campaign's initial track. */
static const char *const tracks[] = {
    "ARAKATAK", "ATREGAIN", "ENTORDOS", "FIGHTPWR", "FREMEN",
    "HARK_BAT", "LANDSAND", "RISEHARK", "ROBOTIX", "SPICESCT",
    "UNDERCON", "WAITGAME", "SOLDAPPR", "PLOTTING", "AMBUSH"
};
enum { TRACKS = sizeof(tracks) / sizeof(tracks[0]) };
static char directory[1024];
static d2k_aud_t stream;
static bool in_level, missing;
static int next_track;

void G_StopMusic(void) {
    if (stream.file) fclose(stream.file);
    stream = (d2k_aud_t){0};
    I_ClearMusic();
}

/* campaign.uib: each house has ten 260-byte records. The eight-character
 * score at +244 precedes the two five-byte map names in the next record. */
static int campaign_track(const char *map) {
    int side = D2K_CampaignSide(map);
    if (side < 0) return 0;
    const char *name = M_FileName(map);
    blob_t campaign;
    char path[1024];
    M_PathJoin(path, sizeof(path), directory, "Data/UI_DATA/campaign.uib");
    if (!D2K_ResolvePath(path, false) || !W_ReadFile(path, &campaign)) return 0;
    int index = 0;
    size_t off = (size_t)(side * 10 + name[1] - '0') * 260;
    if (campaign.size >= off + 12) {
        const char *record = (const char *)campaign.bytes + off;
        if (!strncasecmp(record + 2, name, 4) || !strncasecmp(record + 7, name, 4)) {
            for (int i = 0; i < TRACKS; ++i)
                if (!strncasecmp(record - 16, tracks[i], 8)) index = i;
        }
    }
    W_FreeFile(&campaign);
    return index;
}

void D2K_MusicStart(const char *root, const level_t *map) {
    G_StopMusic();
    snprintf(directory, sizeof(directory), "%s", root);
    in_level = map != NULL;
    missing = false;
    next_track = map ? campaign_track(map->map_path) : 0;
}

static bool open_track(void) {
    if (!in_level) return D2K_OpenAUD(&stream, directory, "Music/OPTIONS.AUD");
    for (int i = 0; i < TRACKS; ++i) {
        const char *track = tracks[next_track];
        next_track = (next_track + 1) % TRACKS;
        if (D2K_OpenAUD(&stream, directory, M_va("Music/%s.AUD", track))) return true;
    }
    return false;
}

void G_UpdateMusic(const level_t *map) {
    if (in_level && !map) {
        G_StopMusic();
        in_level = missing = false;
    }
    int space = I_MusicSpace();
    if (missing || snd_music_volume == 0) return;
    if (!stream.file && !open_track()) { missing = true; return; }
    while (space >= D2K_AUD_SAMPLES) {
        int16_t mono[D2K_AUD_SAMPLES], stereo[2 * D2K_AUD_SAMPLES];
        int frames = D2K_ReadAUD(&stream, mono);
        if (frames <= 0) {
            if (frames < 0) fprintf(stderr, "Dune 2000: invalid AUD music block, advancing track\n");
            fclose(stream.file);
            stream.file = NULL;
            return;
        }
        for (int i = 0; i < frames; ++i) stereo[i * 2] = stereo[i * 2 + 1] = mono[i];
        if (I_QueueMusic(stereo, frames) != frames) return;
        space -= frames;
    }
}
