#if defined(RTS_MOVIES) && !defined(RTS_MOVIES_FFMPEG)

#include "player.h"
#include <mp4dec_api.h>

extern "C" {
#include "avi.h"
#include "cinepak.h"
}

namespace {
    // PacketVideo stores each reference picture in whole 16x16 macroblocks.
    constexpr int stride = (MOVIE_WIDTH + 15) & ~15;
    constexpr int rows   = (MOVIE_HEIGHT + 15) & ~15;
    constexpr int plane  = stride * rows;

    struct Mpeg4 {
        VideoDecControls decoder = {};
        uint8_t*         frames  = {};
        unsigned         index   = {};

        ~Mpeg4() {
            if (frames) {
                PVCleanUpVideoDecoder(&decoder);
                free(frames);
            }
        }

        bool dimensions() {
            int32_t w, h, width, height;
            PVGetVideoDimensions(&decoder, &w, &h);
            PVGetBufferDimensions(&decoder, &width, &height);
            return w == MOVIE_WIDTH && h == MOVIE_HEIGHT && width == stride && height == rows && decoder.size == plane;
        }

        bool picture(const uint8_t *packet, size_t size, uint8_t *rgba) {
            if (size < 4 || size > INT32_MAX) return false;
            // AVI_Next owns a mutable, padded packet. The legacy API advances its cursor.
            auto *data = const_cast<uint8_t *>(packet);
            auto count = static_cast<int32_t>(size);
            if (!frames) {
                uint8_t *header = data;
                int32_t length = count;
                if (!PVInitVideoDecoder(&decoder, &header, &length, 1, stride, rows, MPEG4_MODE)) return false;
                if (PVGetDecBitstreamMode(&decoder) != MPEG4_MODE || !dimensions() ||
                    !(frames = static_cast<uint8_t *>(calloc(2, plane * 3 / 2)))) {
                    PVCleanUpVideoDecoder(&decoder);
                    return false;
                }
                PVSetReferenceYUV(&decoder, frames + plane * 3 / 2);
            }
            uint8_t *y = frames + (index & 1u) * (plane * 3 / 2);
            uint32_t timestamp = index++;
            unsigned external = 1;
            VopHeaderInfo info = {};
            if (!PVDecodeVopHeader(&decoder, &data, &timestamp, &count, &info, &external, y) ||
                !dimensions() || !PVDecodeVopBody(&decoder, &count)) return false;

            Movie_Convert420(rgba, y, stride, y + plane, stride / 2, y + plane + plane / 4, stride / 2);
            return true;
        }
    };

    int play(movie_t *movie, avi_t *avi, cinepak_t *cinepak, uint8_t *rgba) {
        Mpeg4    mpeg;
        unsigned tick    = 0;
        uint64_t samples = 0;
        bool     pending = false;
        for (;;) {
            const uint8_t *data;
            size_t size;
            avi_packet_t packet = AVI_Next(avi, &data, &size);
            // the Xvid muxer puts each PCM block after its picture. Read it before
            // presenting that picture, without keeping a second video buffer.
            if (pending && (packet == AVI_VIDEO || packet == AVI_END)) {
                int status = Movie_Frame(movie, tick++);
                if (status != MOVIE_NEXT) {
                    return status;
                }
                pending = false;
            }
            switch (packet) {
            case AVI_AUDIO:
                if (!Movie_QueuePCM(movie, data, size)) {
                    return MOVIE_ERROR;
                }
                samples += size;
                break;
            case AVI_VIDEO: {
                // A zero-size chunk holds the previous frame, including its skipped blocks.
                if (!size && !tick) {
                    return MOVIE_ERROR;
                }
                if (size && !(cinepak ? Cinepak_Decode(cinepak, data, size, rgba) : mpeg.picture(data, size, rgba))) {
                    return MOVIE_ERROR;
                }
                pending = true;
                break;
            }
            case AVI_END: {
                uint64_t audio_ticks = (samples + MOVIE_SAMPLES - 1) / MOVIE_SAMPLES;
                return Movie_Finish(movie, audio_ticks > tick ? audio_ticks : tick);
            }
            case AVI_ERROR: return MOVIE_ERROR;
            }
        }
    }
}

int Movie_Decode(movie_t *movie, const char *path, uint8_t *rgba) {
    avi_codec_t codec;
    avi_t *avi = AVI_Open(path, &codec);
    if (!avi) return MOVIE_ERROR;
    cinepak_t *cinepak = codec == AVI_CINEPAK ? Cinepak_Create() : nullptr;
    int result = (codec == AVI_CINEPAK && !cinepak) ? MOVIE_ERROR : play(movie, avi, cinepak, rgba);
    Cinepak_Destroy(cinepak);
    AVI_Close(avi);
    return result;
}
#endif
