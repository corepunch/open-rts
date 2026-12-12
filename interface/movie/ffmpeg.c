#include "player.h"

#ifdef RTS_MOVIES_FFMPEG
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

static bool convert(uint8_t *rgba, const AVFrame *frame) {
    if (frame->width != MOVIE_WIDTH || frame->height != MOVIE_HEIGHT) return false;
    if (frame->format == AV_PIX_FMT_YUV420P) {
        Movie_Convert420(rgba, frame->data[0], frame->linesize[0], frame->data[1], frame->linesize[1],
                        frame->data[2], frame->linesize[2]);
    } else if (frame->format == AV_PIX_FMT_RGB24) {
        for (int y = 0; y < MOVIE_HEIGHT; ++y) {
            const uint8_t *src = frame->data[0] + y * frame->linesize[0];
            for (int x = 0; x < MOVIE_WIDTH; ++x, src += 3) {
                *rgba++ = src[0];
                *rgba++ = src[1];
                *rgba++ = src[2];
                *rgba++ = 255;
            }
        }
    } else return false;
    return true;
}

static int decode(movie_t *movie, uint8_t *rgba, AVFormatContext *input, AVCodecContext *decoder,
                  AVPacket *packet, AVFrame *frame, int video, int sound) {
    const AVRational timebase = input->streams[video]->time_base;
    const AVRational ticks = {1, MOVIE_FPS};
    for (;;) {
        int result = av_read_frame(input, packet);
        if (result < 0 && result != AVERROR_EOF) return MOVIE_ERROR;
        bool end = result == AVERROR_EOF;
        if (!end && packet->stream_index == sound && !Movie_QueuePCM(movie, packet->data, packet->size))
            return MOVIE_ERROR;
        if (end || packet->stream_index == video) {
            if (avcodec_send_packet(decoder, end ? NULL : packet) < 0) return MOVIE_ERROR;
            int status;
            while ((status = avcodec_receive_frame(decoder, frame)) == 0) {
                if (!convert(rgba, frame)) return MOVIE_ERROR;
                int64_t pts = frame->best_effort_timestamp;
                av_frame_unref(frame);
                int step = Movie_Frame(movie, pts == AV_NOPTS_VALUE ? -1 : av_rescale_q(pts, timebase, ticks));
                if (step != MOVIE_NEXT) return step;
            }
            if (status != AVERROR(EAGAIN) && status != AVERROR_EOF) return MOVIE_ERROR;
        }
        av_packet_unref(packet);
        if (end) return Movie_Finish(movie, av_rescale_q(input->streams[video]->duration, timebase, ticks));
    }
}

int Movie_Decode(movie_t *movie, const char *path, uint8_t *rgba) {
    AVFormatContext *input = NULL;
    AVCodecContext *decoder = NULL;
    AVFrame *frame = NULL;
    AVPacket *packet = NULL;
    int result = 0;
    if (avformat_open_input(&input, path, av_find_input_format("avi"), NULL) < 0) {
        return 0;
    }
    const int video = av_find_best_stream(input, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    int sound = av_find_best_stream(input, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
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
    if (!frame || !packet) goto done;
    if (sound >= 0) {
        const AVCodecParameters *pcm = input->streams[sound]->codecpar;
        if (pcm->codec_id != AV_CODEC_ID_PCM_U8 || pcm->sample_rate != MOVIE_RATE || pcm->ch_layout.nb_channels != 1)
            sound = -1;
    }
    result = decode(movie, rgba, input, decoder, packet, frame, video, sound);
done:
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&decoder);
    avformat_close_input(&input);
    return result;
}
#endif
