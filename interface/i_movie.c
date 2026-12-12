#include "engine.h"

#ifdef RTS_MOVIES
#include "i_platform.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

#include <stdlib.h>
#include <string.h>

// Both Dark Colony editions use 320x180 at 15 fps with unsigned mono PCM.
enum {
    MOVIE_WIDTH = 320,
    MOVIE_HEIGHT = 180,
    MOVIE_FPS = 15,
    MOVIE_RATE = 11025,
    MOVIE_SAMPLES = MOVIE_RATE / MOVIE_FPS,
};

typedef struct {
#ifndef RTS_EMBEDDED
    SDL_Renderer *renderer;
    SDL_Texture *texture;
#endif
    uint8_t pixels[MOVIE_WIDTH * MOVIE_HEIGHT * 4];
    // HVAD6 has 29 repeated frames after its first picture, in addition to the AVI audio lead.
    uint8_t pcm[MOVIE_RATE * 4];
    size_t queued;
    unsigned volume;
    uint64_t start;
    unsigned tick;
} movie_t;

static inline uint8_t clamp_byte(int value) {
    return value < 0 ? 0 : value > 255 ? 255 : (uint8_t)value;
}

static bool convert(movie_t *movie, const AVFrame *frame) {
    if (frame->width != MOVIE_WIDTH || frame->height != MOVIE_HEIGHT ||
        (frame->format != AV_PIX_FMT_YUV420P && frame->format != AV_PIX_FMT_RGB24)) {
        return false;
    }
    for (int y = 0; y < MOVIE_HEIGHT; ++y) {
        const uint8_t *src = frame->data[0] + y * frame->linesize[0];
        uint8_t *dst = movie->pixels + y * MOVIE_WIDTH * 4;
        if (frame->format == AV_PIX_FMT_RGB24) {
            for (int x = 0; x < MOVIE_WIDTH; ++x, src += 3) {
                *dst++ = src[0];
                *dst++ = src[1];
                *dst++ = src[2];
                *dst++ = 255;
            }
        } else {
            // MPEG-4 Part 2 uses limited-range BT.601 for these clips.
            const uint8_t *cb = frame->data[1] + y / 2 * frame->linesize[1];
            const uint8_t *cr = frame->data[2] + y / 2 * frame->linesize[2];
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
    return true;
}

static bool present(movie_t *movie) {
#ifdef RTS_EMBEDDED
    rts_host->video_rgba(rts_host->userdata, movie->pixels, MOVIE_WIDTH, MOVIE_HEIGHT, MOVIE_WIDTH * 4);
#else
    SDL_Renderer *renderer = movie->renderer;
    int w, h;
    if (SDL_GetRendererOutputSize(renderer, &w, &h) < 0 ||
        SDL_UpdateTexture(movie->texture, NULL, movie->pixels, MOVIE_WIDTH * 4) < 0)
        return false;
    int width = w, height = w * MOVIE_HEIGHT / MOVIE_WIDTH;
    if (height > h) {
        width = h * MOVIE_WIDTH / MOVIE_HEIGHT;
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
    const size_t count = movie->queued < MOVIE_SAMPLES ? movie->queued : MOVIE_SAMPLES;
    if (!count) {
        return;
    }
    // Keep the 22050 Hz game mixer rate across movie transitions.
    int16_t stereo[MOVIE_SAMPLES * 4];
    for (size_t i = 0; i < count; ++i) {
        const int16_t sample = (int16_t)(((int)movie->pcm[i] - 128) * 256 * (int)movie->volume / 100);
        for (int j = 0; j < 4; ++j) {
            stereo[4 * i + j] = sample;
        }
    }
#ifdef RTS_EMBEDDED
    if (rts_host->audio) {
        RtsAudio audio = {stereo, count * 2, MOVIE_RATE * 2};
        rts_host->audio(rts_host->userdata, &audio);
    }
#else
    I_MovieSound(stereo, (int)count * 2);
#endif
    movie->queued -= count;
    memmove(movie->pcm, movie->pcm + count, movie->queued);
}

static int wait_for_tick(movie_t *movie) {
    const uint64_t offset = (uint64_t)movie->tick * 1000000 / MOVIE_FPS;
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
        if (!movie->start || now > movie->start + offset + 250000) {
            movie->start = now - offset;
        }
        if (now >= movie->start + offset) {
            return 0;
        }
        const uint64_t delay = (movie->start + offset - now + 999) / 1000;
        I_Delay(delay > 8 ? 8 : (uint32_t)delay);
    }
}

static int decode(movie_t *movie, AVFormatContext *input, AVCodecContext *decoder, AVPacket *packet,
                  AVFrame *frame, int video, int sound) {
    const AVRational timebase = input->streams[video]->time_base;
    bool shown = false;
    for (;;) {
        const int result = av_read_frame(input, packet);
        if (result < 0 && result != AVERROR_EOF) {
            return 0;
        }
        const bool end = result == AVERROR_EOF;
        if (!end && packet->stream_index == sound && movie->volume) {
            // The Cinepak files start with roughly 0.7 seconds of audio.
            if ((size_t)packet->size > sizeof(movie->pcm) - movie->queued) {
                return 0;
            }
            memcpy(movie->pcm + movie->queued, packet->data, packet->size);
            movie->queued += packet->size;
        }
        if (end || packet->stream_index == video) {
            if (avcodec_send_packet(decoder, end ? NULL : packet) < 0) {
                return 0;
            }
            int status;
            while ((status = avcodec_receive_frame(decoder, frame)) == 0) {
                // Empty AVI frames repeat the previous image. Keep the audio clock running.
                const int64_t pts = frame->best_effort_timestamp;
                const int64_t due = pts == AV_NOPTS_VALUE
                                        ? movie->tick
                                        : av_rescale_q(pts, timebase, (AVRational){1, MOVIE_FPS});
                if (due > movie->tick + 10 * MOVIE_FPS || !convert(movie, frame)) {
                    return 0;
                }
                av_frame_unref(frame);
                for (;;) {
                    const int stop = wait_for_tick(movie);
                    if (stop) {
                        return stop;
                    }
                    movie_audio(movie);
                    if (movie->tick++ >= due) {
                        break;
                    }
                }
                if (!present(movie)) return 0;
                shown = true;
            }
            if (status != AVERROR(EAGAIN) && status != AVERROR_EOF) {
                return 0;
            }
        }
        av_packet_unref(packet);
        if (end) {
            if (!shown) {
                return 0;
            }
            const int64_t duration =
                av_rescale_q(input->streams[video]->duration, timebase, (AVRational){1, MOVIE_FPS});
            while (duration > movie->tick && duration <= movie->tick + 10 * MOVIE_FPS) {
                const int stop = wait_for_tick(movie);
                if (stop) {
                    return stop;
                }
                movie_audio(movie);
                ++movie->tick;
            }
            return wait_for_tick(movie) < 0 ? -1 : 1;
        }
    }
}

bool I_CanPlayMovie(const app_t *app) {
#ifdef RTS_EMBEDDED
    return app && rts_host && rts_host->size >= sizeof(*rts_host) && rts_host->video_rgba;
#else
    return app && app->renderer;
#endif
}

/* Return 1 on completion or skip, 0 for missing or incompatible data, and
 * -1 for a quit event consumed while the normal event loop is suspended. */
int I_PlayMovie(app_t *app, const char *path, unsigned volume) {
    if (!I_CanPlayMovie(app) || !path || !path[0]) return 0;
    AVFormatContext *input = NULL;
    AVCodecContext *decoder = NULL;
    AVFrame *frame = NULL;
    AVPacket *packet = NULL;
    movie_t *movie = NULL;
    int result = 0;
    if (avformat_open_input(&input, path, av_find_input_format("avi"), NULL) < 0) {
        return 0;
    }
    const int video = av_find_best_stream(input, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    const int sound = av_find_best_stream(input, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (video < 0) {
        goto done;
    }
    const AVCodecParameters *track = input->streams[video]->codecpar;
    const AVCodec *codec = avcodec_find_decoder(track->codec_id);
    if (!codec || track->width != MOVIE_WIDTH || track->height != MOVIE_HEIGHT ||
        (track->codec_id != AV_CODEC_ID_CINEPAK && track->codec_id != AV_CODEC_ID_MPEG4)) {
        goto done;
    }
    decoder = avcodec_alloc_context3(codec);
    if (!decoder || avcodec_parameters_to_context(decoder, track) < 0) {
        goto done;
    }
    decoder->thread_count = 1;
    // Include the decoder's motion compensation borders (384x280 for XviD).
    decoder->max_pixels = 384 * 280;
    if (avcodec_open2(decoder, codec, NULL) < 0) {
        goto done;
    }
    frame = av_frame_alloc();
    packet = av_packet_alloc();
    movie = calloc(1, sizeof(*movie));
    if (!frame || !packet || !movie) {
        goto done;
    }
    if (sound >= 0) {
        const AVCodecParameters *pcm = input->streams[sound]->codecpar;
        if (pcm->codec_id == AV_CODEC_ID_PCM_U8 && pcm->sample_rate == MOVIE_RATE &&
            pcm->ch_layout.nb_channels == 1) {
            movie->volume = volume > 100 ? 100 : volume;
        }
    }
#ifndef RTS_EMBEDDED
    movie->renderer = app->renderer;
    movie->texture = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                       MOVIE_WIDTH, MOVIE_HEIGHT);
    if (!movie->texture) goto done;
#endif
    result = decode(movie, input, decoder, packet, frame, video, sound);
#ifndef RTS_EMBEDDED
    I_EndMovieSound();
    SDL_DestroyTexture(movie->texture);
#endif
done:
    free(movie);
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&decoder);
    avformat_close_input(&input);
    return result;
}

#endif
