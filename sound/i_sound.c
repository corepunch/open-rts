/* Platform sound: an SDL audio callback mixing samples in software, as the
 * SDL ports of Doom's i_sound.c do. Samples are converted once at load to
 * signed 16-bit mono at the device rate, so mixing is a scaled add. */
#include "engine.h"

#define NUMCHANNELS 32
/* Engine output rate; native WAV rates are converted during loading. */
#define MIXRATE 22050

struct sfxsample_s {
    int16_t *data;
    uint32_t length; /* Frames. */
};

typedef struct {
    const sfxsample_t *sample;
    uint32_t position;
    int left, right; /* 0..256. */
    bool loop;
    uint16_t generation;
} channel_t;

static SDL_AudioDeviceID device;
static SDL_AudioSpec spec;
static channel_t channels[NUMCHANNELS];
static int32_t *mixbuffer;
static int mixframes;

#ifdef RTS_EMBEDDED
/* The host pulls samples on the same thread that owns the mixer. */
static void lock_device(void) {}
static void unlock_device(void) {}
#else
static void lock_device(void) { if (device) SDL_LockAudioDevice(device); }
static void unlock_device(void) { if (device) SDL_UnlockAudioDevice(device); }
#endif

/* Single producer on the game thread. The mixer consumes an already
 * decoded half-second queue, with no callbacks into game code or file I/O. */
enum { MUSIC_CAPACITY = MIXRATE / 2 };
static struct {
    int16_t pcm[MUSIC_CAPACITY][2];
    int first, count, gain;
} music;

int I_MusicSpace(void) {
    if (!mixbuffer) return 0;
    lock_device();
    int space = MUSIC_CAPACITY - music.count;
    music.gain = snd_music_volume * 256 / 100;
    unlock_device();
    return space;
}

bool I_MusicPending(void) {
    lock_device();
    bool pending = music.count > 0;
    unlock_device();
    return pending;
}

int I_QueueMusic(const int16_t *stereo, int frames) {
    if (!mixbuffer || !stereo || frames <= 0) return 0;
    lock_device();
    if (frames > MUSIC_CAPACITY - music.count) frames = MUSIC_CAPACITY - music.count;
    int tail = (music.first + music.count) % MUSIC_CAPACITY;
    int span = MUSIC_CAPACITY - tail;
    if (span > frames) span = frames;
    memcpy(music.pcm + tail, stereo, (size_t)span * sizeof(music.pcm[0]));
    if (span < frames)
        memcpy(music.pcm, stereo + span * 2, (size_t)(frames - span) * sizeof(music.pcm[0]));
    music.count += frames;
    music.gain = snd_music_volume * 256 / 100;
    unlock_device();
    return frames;
}

void I_ClearMusic(void) {
    lock_device();
    music.first = music.count = 0;
    unlock_device();
}

#if defined(RTS_MOVIE_OUTPUT) && !defined(RTS_EMBEDDED)
/* The movie supplies one stereo block per picture. Keep room for
 * the previous block's tail when the next picture beats the SDL callback. */
enum { MOVIE_BLOCK = MIXRATE / 4, MOVIE_CAPACITY = 2 * MOVIE_BLOCK };
static struct {
    int16_t pcm[MOVIE_CAPACITY][2];
    int first, count;
    bool active;
} movie;

void I_MovieSound(const int16_t *stereo, int frames) {
    if (!device || !stereo || frames <= 0 || frames > MOVIE_BLOCK) return;
    lock_device();
    movie.active = true;
    /* A late decoder can deliver several pictures at once. Drop stale PCM
     * to keep audio latency bounded. */
    int tail = (movie.first + movie.count) % MOVIE_CAPACITY;
    int span = MOVIE_CAPACITY - tail;
    if (span > frames) span = frames;
    memcpy(movie.pcm + tail, stereo, (size_t)span * sizeof(movie.pcm[0]));
    if (span < frames)
        memcpy(movie.pcm, stereo + span * 2, (size_t)(frames - span) * sizeof(movie.pcm[0]));
    movie.count += frames;
    if (movie.count > MOVIE_CAPACITY) {
        movie.first = (tail + frames) % MOVIE_CAPACITY;
        movie.count = MOVIE_CAPACITY;
    }
    unlock_device();
}

void I_EndMovieSound(void) {
    lock_device();
    movie.active = false;
    movie.first = movie.count = 0;
    unlock_device();
}

static void mix_movie(Uint8 *stream, int bytes) {
    const int stride = sizeof(movie.pcm[0]);
    while (movie.count && bytes >= stride) {
        int span = MOVIE_CAPACITY - movie.first;
        if (span > movie.count) span = movie.count;
        if (span > bytes / stride) span = bytes / stride;
        memcpy(stream, movie.pcm + movie.first, (size_t)span * stride);
        movie.first = (movie.first + span) % MOVIE_CAPACITY;
        movie.count -= span;
        stream += span * stride;
        bytes -= span * stride;
    }
    if (bytes > 0) memset(stream, 0, (size_t)bytes);
}
#endif

static void mix(void *userdata, Uint8 *stream, int bytes) {
    (void)userdata;
#if defined(RTS_MOVIE_OUTPUT) && !defined(RTS_EMBEDDED)
    if (movie.active) {
        mix_movie(stream, bytes);
        return;
    }
#endif
    int frames = bytes / (int)(sizeof(int16_t) * 2);
    if (frames > mixframes) frames = mixframes;
    memset(mixbuffer, 0, (size_t)frames * 2 * sizeof(*mixbuffer));
    int queued = frames < music.count ? frames : music.count;
    for (int i = 0; i < queued; ++i) {
        mixbuffer[i * 2] = music.pcm[music.first][0] * music.gain;
        mixbuffer[i * 2 + 1] = music.pcm[music.first][1] * music.gain;
        if (++music.first == MUSIC_CAPACITY) music.first = 0;
    }
    music.count -= queued;
    for (int c = 0; c < NUMCHANNELS; ++c) {
        channel_t *channel = &channels[c];
        if (!channel->sample) continue;
        const int16_t *data = channel->sample->data;
        uint32_t length = channel->sample->length;
        for (int i = 0; i < frames; ++i) {
            if (channel->position >= length) {
                if (!channel->loop || !length) { channel->sample = NULL; break; }
                channel->position = 0;
            }
            int32_t value = data[channel->position++];
            mixbuffer[i * 2] += value * channel->left;
            mixbuffer[i * 2 + 1] += value * channel->right;
        }
    }
    int16_t *out = (int16_t *)stream;
    for (int i = 0; i < frames * 2; ++i) {
        int32_t value = mixbuffer[i] >> 8;
        out[i] = (int16_t)(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
    }
    if (frames * (int)(sizeof(int16_t) * 2) < bytes)
        memset(stream + frames * sizeof(int16_t) * 2, 0,
               (size_t)bytes - (size_t)frames * sizeof(int16_t) * 2);
}

bool I_InitSound(void) {
#ifdef RTS_EMBEDDED
    return I_InitSoundCapture();
#else
    if (device) return true;
    if (mixbuffer) return false; /* Capture owns the mixer until shutdown. */
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "warning: no audio: %s\n", SDL_GetError());
        return false;
    }
    SDL_AudioSpec want = {
        .freq = MIXRATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 512,
        .callback = mix,
    };
    device = SDL_OpenAudioDevice(NULL, 0, &want, &spec, 0);
    if (!device) {
        fprintf(stderr, "warning: no audio device: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    mixframes = spec.samples * 4;
    mixbuffer = calloc((size_t)mixframes * 2, sizeof(*mixbuffer));
    if (!mixbuffer) {
        SDL_CloseAudioDevice(device);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        device = 0;
        return false;
    }
    SDL_PauseAudioDevice(device, 0);
    return true;
#endif
}

bool I_InitSoundCapture(void) {
    if (mixbuffer) return !device;
    mixframes = MIXRATE;
    mixbuffer = calloc((size_t)mixframes * 2, sizeof(*mixbuffer));
    if (!mixbuffer) return false;
    spec.freq = MIXRATE;
    return true;
}

int I_SoundSampleRate(void) { return mixbuffer ? spec.freq : 0; }

bool I_CaptureSound(int16_t *stereo, int frames) {
    if (device || !mixbuffer || !stereo || frames < 0 || frames > mixframes) return false;
    mix(NULL, (Uint8 *)stereo, frames * (int)(2 * sizeof(*stereo)));
    return true;
}

void I_ShutdownSound(void) {
#if defined(RTS_MOVIE_OUTPUT) && !defined(RTS_EMBEDDED)
    I_EndMovieSound();
#endif
#ifndef RTS_EMBEDDED
    if (device) {
        SDL_CloseAudioDevice(device);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        device = 0;
    }
#endif
    I_ClearMusic();
    memset(channels, 0, sizeof(channels));
    free(mixbuffer);
    mixbuffer = NULL;
}

static sfxsample_t *convert_sample(const void *bytes, size_t size, SDL_AudioFormat format, int channels, int rate) {
    SDL_AudioCVT cvt;
    if (SDL_BuildAudioCVT(&cvt, format, channels, rate, AUDIO_S16SYS, 1, spec.freq) < 0) return NULL;
    if (!size || size > INT32_MAX / (unsigned)(cvt.len_mult > 0 ? cvt.len_mult : 1)) return NULL;
    cvt.len = (int)size;
    cvt.buf = malloc((size_t)size * (size_t)(cvt.len_mult > 0 ? cvt.len_mult : 1));
    sfxsample_t *sample = calloc(1, sizeof(*sample));
    if (!cvt.buf || !sample) {
        free(cvt.buf);
        free(sample);
        return NULL;
    }
    memcpy(cvt.buf, bytes, size);
    if (cvt.needed && SDL_ConvertAudio(&cvt) != 0) {
        free(cvt.buf);
        free(sample);
        return NULL;
    }
    sample->data = (int16_t *)cvt.buf;
    sample->length = (uint32_t)(cvt.needed ? cvt.len_cvt : cvt.len) / sizeof(int16_t);
    return sample;
}

static sfxsample_t *load_sample(SDL_RWops *source) {
    if (!source) return NULL;
    SDL_AudioSpec wav;
    Uint8 *bytes = NULL;
    Uint32 size = 0;
    if (!SDL_LoadWAV_RW(source, 1, &wav, &bytes, &size)) return NULL;
    sfxsample_t *sample = convert_sample(bytes, size, wav.format, wav.channels, wav.freq);
    SDL_FreeWAV(bytes);
    return sample;
}

sfxsample_t *I_LoadPCM(const void *bytes, size_t size, int rate, int channels, int bits) {
    if (!mixbuffer || !bytes || rate < 4000 || rate > 96000 || (channels != 1 && channels != 2) ||
        (bits != 8 && bits != 16) || size % (channels * bits / 8)) return NULL;
    return convert_sample(bytes, size, bits == 8 ? AUDIO_U8 : AUDIO_S16LSB, channels, rate);
}

sfxsample_t *I_LoadSample(const char *path) {
    if (!mixbuffer) return NULL;
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (!file) {
        const char *found = W_AlternatePath(path);
        if (found) {
            file = SDL_RWFromFile(found, "rb");
        }
    }
    sfxsample_t *sample = load_sample(file);
    if (!sample) fprintf(stderr, "warning: sound %s: %s\n", path, SDL_GetError());
    return sample;
}

sfxsample_t *I_LoadSampleMemory(const void *bytes, size_t size) {
    if (!mixbuffer || !bytes || !size || size > INT32_MAX) return NULL;
    return load_sample(SDL_RWFromConstMem(bytes, (int)size));
}

void I_FreeSample(sfxsample_t *sample) {
    if (!sample) return;
    if (mixbuffer) {
        /* The callback may be reading it; detach first. */
        lock_device();
        for (int c = 0; c < NUMCHANNELS; ++c)
            if (channels[c].sample == sample) channels[c].sample = NULL;
        unlock_device();
    }
    free(sample->data);
    free(sample);
}

/* A handle is the channel and its generation, so a stale one never touches
 * the sound now reusing the channel. */
static channel_t *channel_for(int handle) {
    if (handle <= 0) return NULL;
    int index = (handle & 0xff) - 1;
    if (index < 0 || index >= NUMCHANNELS) return NULL;
    channel_t *channel = &channels[index];
    return channel->generation == (uint16_t)(handle >> 8) ? channel : NULL;
}

static int clamp_volume(int volume) {
    return volume < 0 ? 0 : volume > 256 ? 256 : volume;
}

int I_StartSound(const sfxsample_t *sample, int left, int right, bool loop) {
    if (!mixbuffer || !sample || !sample->length) return 0;
    lock_device();
    int index = -1;
    for (int c = 0; c < NUMCHANNELS && index < 0; ++c)
        if (!channels[c].sample) index = c;
    int handle = 0;
    if (index >= 0) {
        channel_t *channel = &channels[index];
        channel->sample = sample;
        channel->position = 0;
        channel->left = clamp_volume(left);
        channel->right = clamp_volume(right);
        channel->loop = loop;
        channel->generation = (uint16_t)((channel->generation + 1) & 0x7fff);
        handle = (channel->generation << 8) | (index + 1);
    }
    unlock_device();
    return handle;
}

void I_UpdateSoundParams(int handle, int left, int right) {
    if (!mixbuffer) return;
    lock_device();
    channel_t *channel = channel_for(handle);
    if (channel && channel->sample) {
        channel->left = clamp_volume(left);
        channel->right = clamp_volume(right);
    }
    unlock_device();
}

void I_StopSound(int handle) {
    if (!mixbuffer) return;
    lock_device();
    channel_t *channel = channel_for(handle);
    if (channel) channel->sample = NULL;
    unlock_device();
}

bool I_SoundIsPlaying(int handle) {
    if (!mixbuffer) return false;
    lock_device();
    channel_t *channel = channel_for(handle);
    bool playing = channel && channel->sample;
    unlock_device();
    return playing;
}
