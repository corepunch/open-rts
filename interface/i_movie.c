#include "engine.h"

#ifdef RTS_MOVIE_OUTPUT
#include "i_platform.h"
#include "movie/stream.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct movie_s {
#ifndef RTS_EMBEDDED
    SDL_Renderer *renderer;
    SDL_Texture *texture;
#endif
    unsigned width, height;
    double frame_us;
    SDL_AudioStream *stream;
    // HVAD6 has 29 repeated frames after its first picture, in addition to the AVI audio lead.
    uint8_t pcm[MOVIE_RATE * 4];
    size_t queued;
    unsigned volume;
    uint64_t start;
    bool started;
    unsigned tick;
    uint8_t pixels[];
};

#ifdef RTS_MOVIES
static inline uint8_t clamp_byte(int value) {
    return value < 0 ? 0 : value > 255 ? 255 : (uint8_t)value;
}

void Movie_Convert420(uint8_t *rgba, const uint8_t *y_plane, int pitch, const uint8_t *u_plane, int u_pitch,
                      const uint8_t *v_plane, int v_pitch) {
    for (int y = 0; y < MOVIE_HEIGHT; ++y) {
        const uint8_t *src = y_plane + y * pitch;
        uint8_t *dst = rgba + y * MOVIE_WIDTH * 4;
        // MPEG-4 Part 2 uses limited-range BT.601 for these clips.
        const uint8_t *cb = u_plane + y / 2 * u_pitch;
        const uint8_t *cr = v_plane + y / 2 * v_pitch;
        for (int x = 0; x < MOVIE_WIDTH; ++x) {
            const int luma = (src[x] - 16) * 298 + 128;
            const int u = cb[x / 2] - 128;
            const int v = cr[x / 2] - 128;
            const int r = (luma + 409 * v) >> 8;
            const int g = (luma - 100 * u - 208 * v) >> 8;
            const int b = (luma + 516 * u) >> 8;
            *dst++ = clamp_byte(r);
            *dst++ = clamp_byte(g);
            *dst++ = clamp_byte(b);
            *dst++ = 255;
        }
    }
}

bool Movie_QueuePCM(movie_t *movie, const uint8_t *data, size_t size) {
    if (!movie->volume || !size) return true;
    if (!data || size > sizeof(movie->pcm) - movie->queued) return false;
    memcpy(movie->pcm + movie->queued, data, size);
    movie->queued += size;
    return true;
}
#endif

uint8_t *Movie_Pixels(movie_t *movie) {
    return movie->pixels;
}

bool Movie_QueueAudio(movie_t *movie, const void *data, size_t size, int rate, int channels, int bits) {
    if (!movie->volume || !size) return true;
    if (!data || size > INT_MAX || (channels != 1 && channels != 2) ||
        (bits != 8 && bits != 16) || rate < 4000 || rate > 96000 || size % (channels * bits / 8))
        return false;
    if (!movie->stream) {
        movie->stream = SDL_NewAudioStream(bits == 8 ? AUDIO_U8 : AUDIO_S16LSB, channels, rate,
                                          AUDIO_S16SYS, 2, MOVIE_RATE * 2);
        if (!movie->stream) return false;
    }
    return SDL_AudioStreamAvailable(movie->stream) <= 4 * 4 * MOVIE_RATE * 2 &&
           SDL_AudioStreamPut(movie->stream, data, (int)size) == 0;
}

static bool present(movie_t *movie) {
#ifdef RTS_EMBEDDED
    rts_host->video_rgba(rts_host->userdata, movie->pixels, movie->width, movie->height, movie->width * 4);
#else
    SDL_Renderer *renderer = movie->renderer;
    int w, h;
    if (SDL_GetRendererOutputSize(renderer, &w, &h) < 0 ||
        SDL_UpdateTexture(movie->texture, NULL, movie->pixels, movie->width * 4) < 0)
        return false;
    int width = w, height = w * movie->height / movie->width;
    if (height > h) {
        width = h * movie->width / movie->height;
        height = h;
    }
    SDL_Rect rect = {(w - width) / 2, (h - height) / 2, width, height};
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    if (SDL_RenderCopy(renderer, movie->texture, NULL, &rect) < 0) return false;
    SDL_RenderPresent(renderer);
#endif
    return true;
}

static void movie_audio(movie_t *movie) {
    int16_t stereo[(MOVIE_RATE * 2 / 4) * 2];
    unsigned frames;
    if (movie->stream) {
        /* Accumulate at the source time base so fractional samples do not drift. */
        double step = movie->frame_us * (MOVIE_RATE * 2) / 1000000.0;
        frames = (uint64_t)((movie->tick + 1) * step) - (uint64_t)(movie->tick * step);
        if (frames > sizeof(stereo) / 4) return;
        int bytes = SDL_AudioStreamGet(movie->stream, stereo, (int)frames * 4);
        if (bytes <= 0) return;
        frames = (unsigned)bytes / 4;
        for (unsigned i = 0; i < frames * 2; ++i)
            stereo[i] = (int16_t)((int)stereo[i] * (int)movie->volume / 100);
    } else {
        size_t count = movie->queued < MOVIE_SAMPLES ? movie->queued : MOVIE_SAMPLES;
        if (!count) return;
        for (size_t i = 0; i < count; ++i) {
            int16_t sample = (int16_t)(((int)movie->pcm[i] - 128) * 256 * (int)movie->volume / 100);
            for (int j = 0; j < 4; ++j) stereo[4 * i + j] = sample;
        }
        movie->queued -= count;
        memmove(movie->pcm, movie->pcm + count, movie->queued);
        frames = (unsigned)count * 2;
    }
#ifdef RTS_EMBEDDED
    if (rts_host->audio) {
        RtsAudio audio = {stereo, frames, MOVIE_RATE * 2};
        rts_host->audio(rts_host->userdata, &audio);
    }
#else
    I_MovieSound(stereo, (int)frames);
#endif
}

static int wait_for_tick(movie_t *movie) {
    const uint64_t offset = (uint64_t)(movie->tick * movie->frame_us);
    for (;;) {
        SDL_Event event;
        while (I_PollEvent(&event)) {
            I_GraphicsEvent(&event);
            if (event.type == SDL_QUIT) {
                return -1;
            }
            if (event.type == SDL_MOUSEBUTTONDOWN ||
                (event.type == SDL_KEYDOWN && !event.key.repeat &&
                 (event.key.keysym.sym == SDLK_ESCAPE || event.key.keysym.sym == SDLK_SPACE ||
                  event.key.keysym.sym == SDLK_RETURN))) {
                return 1;
            }
        }
        const uint64_t now = I_GetTicks64() * 1000;
        if (!movie->started || now > movie->start + offset + 250000) {
            movie->start = now - offset;
            movie->started = true;
        }
        if (now >= movie->start + offset) {
            return 0;
        }
        const uint64_t delay = (movie->start + offset - now + 999) / 1000;
        I_Delay(delay > 8 ? 8 : (uint32_t)delay);
    }
}

/* Gaps in the AVI timeline hold the previous picture while PCM advances.
 * A negative timestamp means the next frame in file order. */
int Movie_Frame(movie_t *movie, int64_t due) {
    if (due > movie->tick + 10 * MOVIE_FPS) return MOVIE_ERROR;
    do {
        int stop = wait_for_tick(movie);
        if (stop) return stop;
        movie_audio(movie);
    } while (movie->tick++ < due);
    return present(movie) ? MOVIE_NEXT : MOVIE_ERROR;
}

int Movie_Finish(movie_t *movie, int64_t duration) {
    if (!movie->tick) return MOVIE_ERROR;
    while (duration > movie->tick && duration <= movie->tick + 10 * MOVIE_FPS) {
        int stop = wait_for_tick(movie);
        if (stop) return stop;
        movie_audio(movie);
        ++movie->tick;
    }
    return wait_for_tick(movie) < 0 ? MOVIE_QUIT : MOVIE_DONE;
}

bool I_CanPlayMovie(const app_t *app) {
#ifdef RTS_EMBEDDED
    return app && rts_host && rts_host->size >= offsetof(RtsHost, video_rgba) + sizeof(rts_host->video_rgba) && rts_host->video_rgba;
#else
    return app && app->renderer;
#endif
}

movie_t *Movie_Open(app_t *app, unsigned width, unsigned height, double frame_us, unsigned volume) {
    if (!I_CanPlayMovie(app) || !width || !height || width > 2048 || height > 2048 ||
        !(frame_us >= 1000 && frame_us <= 250000)) return NULL;
    movie_t *movie = calloc(1, sizeof(*movie) + (size_t)width * height * 4);
    if (!movie) return NULL;
    movie->width = width;
    movie->height = height;
    movie->frame_us = frame_us;
    movie->volume = volume > 100 ? 100 : volume;
#ifndef RTS_EMBEDDED
    movie->renderer = app->renderer;
    movie->texture = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                       width, height);
    if (!movie->texture) {
        free(movie);
        return NULL;
    }
#endif
    return movie;
}

void Movie_Close(movie_t *movie) {
    if (!movie) return;
    if (movie->stream) SDL_FreeAudioStream(movie->stream);
#ifndef RTS_EMBEDDED
    I_EndMovieSound();
    SDL_DestroyTexture(movie->texture);
#endif
    free(movie);
}

#ifdef RTS_MOVIES
/* Return 1 on completion or skip, 0 for missing or incompatible data, and
 * -1 for a quit event consumed while the normal event loop is suspended. */
int I_PlayMovie(app_t *app, const char *path, unsigned volume) {
    if (!path || !path[0]) return MOVIE_ERROR;
    movie_t *movie = Movie_Open(app, MOVIE_WIDTH, MOVIE_HEIGHT, 1000000.0 / MOVIE_FPS, volume);
    if (!movie) return MOVIE_ERROR;
    int result = Movie_Decode(movie, path, movie->pixels);
    Movie_Close(movie);
    return result;
}
#endif
#endif
