#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "engine.h"
#include "music.h"

#if defined(RTS_MUSIC_MP3) || defined(RTS_MUSIC_OGG) || defined(RTS_MUSIC_SON) || defined(RTS_MUSIC_MIDI)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef RTS_MUSIC_MP3
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_SIMD
#include "../third_party/dr_libs/dr_mp3.h"
#endif
#ifdef RTS_MUSIC_OGG
#if defined(__wasi__) || defined(__unix__) || defined(__APPLE__)
#include <alloca.h>
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_COMMENTS
#include "../third_party/stb/stb_vorbis.c"
#endif
#ifdef RTS_MUSIC_MIDI
#define TML_IMPLEMENTATION
#include "../third_party/tml/tml.h"
#define OPL_IMPLEMENTATION
#include "../third_party/opl/opl.h"
#endif

/* The producer owns file and decoder state. Only the bounded 22050 Hz
 * stereo queue is shared with the audio callback. */
enum { TRACK_BLOCK = 1024, OUTPUT_RATE = 22050, OPL_RATE = 49716 };
static struct {
    SDL_AudioStream *stream;
    bool loop, done;
    int channels;
#ifdef RTS_MUSIC_MP3
    drmp3 mp3;
    bool mp3_open;
#endif
#ifdef RTS_MUSIC_OGG
    stb_vorbis *ogg;
#endif
#ifdef RTS_MUSIC_SON
    FILE *son;
    uint32_t samples, remaining;
    int bytes_per_sample;
#endif
#ifdef RTS_MUSIC_MIDI
    tml_message *events, *next;
    opl_t *synth;
    uint64_t position;
#endif
} track;

static void close_track(void) {
    if (track.stream) SDL_FreeAudioStream(track.stream);
#ifdef RTS_MUSIC_MP3
    if (track.mp3_open) drmp3_uninit(&track.mp3);
#endif
#ifdef RTS_MUSIC_OGG
    if (track.ogg) stb_vorbis_close(track.ogg);
#endif
#ifdef RTS_MUSIC_SON
    if (track.son) fclose(track.son);
#endif
#ifdef RTS_MUSIC_MIDI
    if (track.synth) opl_destroy(track.synth);
    if (track.events) tml_free(track.events);
#endif
    memset(&track, 0, sizeof(track));
}

void S_StopTrack(void) {
    close_track();
    I_ClearMusic();
}

bool S_TrackPlaying(void) { return track.stream != NULL; }

static int open_track(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    uint8_t header[36];
    bool ok = fread(header, 1, sizeof(header), file) == sizeof(header);
#ifdef RTS_MUSIC_SON
    if (ok && !memcmp(header, "SIFF", 4) && !memcmp(header + 8, "SOUNSHDR", 8) &&
        !memcmp(header + 28, "BODY", 4) && read_u16_le(header + 24) == OUTPUT_RATE &&
        ((header[26] == 16 && header[27] == 1) || (header[26] == 8 && !header[27]))) {
        uint32_t bytes = ((uint32_t)header[32] << 24) | ((uint32_t)header[33] << 16) |
                         ((uint32_t)header[34] << 8) | header[35];
        track.bytes_per_sample = header[26] / 8;
        if (bytes && bytes % track.bytes_per_sample == 0 && !fseek(file, 0, SEEK_END) && ftell(file) == 36ll + bytes &&
            !fseek(file, 36, SEEK_SET)) {
            track.son = file;
            track.samples = track.remaining = bytes / track.bytes_per_sample;
            track.channels = 1;
            return OUTPUT_RATE;
        }
    }
#endif
    fclose(file);
    if (!ok) return 0;
#ifdef RTS_MUSIC_OGG
    if (!memcmp(header, "OggS", 4)) {
        track.ogg = stb_vorbis_open_filename(path, NULL, NULL);
        if (!track.ogg) return 0;
        stb_vorbis_info info = stb_vorbis_get_info(track.ogg);
        track.channels = info.channels;
        return (int)info.sample_rate;
    }
#endif
#ifdef RTS_MUSIC_MP3
    if (!memcmp(header, "ID3", 3) || (header[0] == 255 && (header[1] & 0xe0) == 0xe0)) {
        track.mp3_open = drmp3_init_file(&track.mp3, path, NULL);
        if (!track.mp3_open) return 0;
        track.channels = track.mp3.channels;
        return (int)track.mp3.sampleRate;
    }
#endif
#ifdef RTS_MUSIC_MIDI
    if (!memcmp(header, "MThd", 4)) {
        track.events = track.next = tml_load_filename(path);
        if (!track.events || !(track.synth = opl_create())) return 0;
        track.channels = 2;
        return OPL_RATE;
    }
#endif
    return 0;
}

bool S_PlayTrack(const char *path, bool loop) {
    if (!path || !*path || !I_SoundSampleRate()) return false;
    S_StopTrack();
    int rate = open_track(path);
    if (rate >= 4000 && rate <= 96000 && (track.channels == 1 || track.channels == 2))
        track.stream = SDL_NewAudioStream(AUDIO_S16SYS, track.channels, rate, AUDIO_S16SYS, 2, OUTPUT_RATE);
    if (!track.stream) {
        close_track();
        return false;
    }
    track.loop = loop;
    return true;
}

static bool restart(void) {
#ifdef RTS_MUSIC_MP3
    if (track.mp3_open) return drmp3_seek_to_pcm_frame(&track.mp3, 0);
#endif
#ifdef RTS_MUSIC_OGG
    if (track.ogg) return stb_vorbis_seek_start(track.ogg);
#endif
#ifdef RTS_MUSIC_SON
    if (track.son) {
        track.remaining = track.samples;
        return fseek(track.son, 36, SEEK_SET) == 0;
    }
#endif
#ifdef RTS_MUSIC_MIDI
    if (track.synth) {
        opl_clear(track.synth);
        track.next = track.events;
        track.position = 0;
        return true;
    }
#endif
    return false;
}

#ifdef RTS_MUSIC_MIDI
static void message(const tml_message *m) {
    if (m->channel >= 16) return;
    unsigned ch = m->channel, key = (unsigned char)m->key, value = (unsigned char)m->velocity;
    if (m->type == TML_PITCH_BEND) {
        opl_midi_pitchwheel(track.synth, ch, ((int)m->pitch_bend - 8192) / 64);
        return;
    }
    if (key >= 128 || value >= 128) return;
    switch (m->type) {
    case TML_NOTE_ON:
        if (value) { opl_midi_noteon(track.synth, ch, key, value); break; }
        /* fall through */
    case TML_NOTE_OFF: opl_midi_noteoff(track.synth, ch, key); break;
    case TML_PROGRAM_CHANGE: opl_midi_changeprog(track.synth, ch, key); break;
    case TML_CONTROL_CHANGE: opl_midi_controller(track.synth, ch, key, value); break;
    }
}
#endif

static int decode(int16_t *pcm) {
#ifdef RTS_MUSIC_MP3
    if (track.mp3_open) return (int)drmp3_read_pcm_frames_s16(&track.mp3, TRACK_BLOCK, pcm);
#endif
#ifdef RTS_MUSIC_OGG
    if (track.ogg)
        return stb_vorbis_get_samples_short_interleaved(track.ogg, track.channels, pcm, TRACK_BLOCK * track.channels);
#endif
#ifdef RTS_MUSIC_SON
    if (track.son) {
        size_t count = track.remaining < TRACK_BLOCK ? track.remaining : TRACK_BLOCK;
        size_t got = fread(pcm, track.bytes_per_sample, count, track.son);
        track.remaining -= (uint32_t)got;
        if (track.bytes_per_sample == 1) {
            for (size_t i = got; i > 0; --i) pcm[i - 1] = (int16_t)((((uint8_t *)pcm)[i - 1] - 128) * 256);
        } else {
            for (size_t i = 0; i < got; ++i) pcm[i] = (int16_t)SDL_SwapLE16((uint16_t)pcm[i]);
        }
        return (int)got;
    }
#endif
#ifdef RTS_MUSIC_MIDI
    while (track.next) {
        uint64_t due = (uint64_t)track.next->time * OPL_RATE / 1000;
        if (due > track.position) {
            uint64_t gap = due - track.position;
            int frames = gap < TRACK_BLOCK ? (int)gap : TRACK_BLOCK;
            opl_render(track.synth, pcm, frames, 1.0f);
            track.position += frames;
            return frames;
        }
        message(track.next);
        track.next = track.next->next;
    }
#endif
    return 0;
}

bool S_StreamTrack(void) {
    if (!track.stream) return false;
    int16_t pcm[TRACK_BLOCK * 2];
    for (int blocks = 0; blocks < 16; ++blocks) {
        int frames = I_MusicSpace();
        if (!frames) return true;
        if (frames > TRACK_BLOCK) frames = TRACK_BLOCK;
        int bytes = SDL_AudioStreamGet(track.stream, pcm, frames * 4);
        if (bytes < 0) goto finish;
        if (bytes > 0) {
            I_QueueMusic(pcm, bytes / 4);
            continue;
        }
        if (track.done) {
            if (I_MusicPending()) return true;
            goto finish;
        }
        int got = decode(pcm);
        if (!got && track.loop && restart()) got = decode(pcm);
        if (got > 0) {
            if (SDL_AudioStreamPut(track.stream, pcm, got * track.channels * 2)) goto finish;
        } else {
            SDL_AudioStreamFlush(track.stream);
            track.done = true;
        }
    }
    return true;
finish:
    close_track();
    return false;
}
#endif
