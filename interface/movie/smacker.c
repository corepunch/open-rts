#include "stream.h"

#ifdef RTS_SMACKER
/* Use the bundled block and audio decoders directly. The public file reader
 * cannot handle the single-bit empty trees and palette copies in these CDs.
 * This translation unit also provides the public API for StarCraft glue. */
#include "../../third_party/libsmacker/smacker.c"

typedef struct {
    struct smk_video_t video;
    struct smk_audio_t audio;
    unsigned track, count, rows;
    double delay;
    uint8_t *index, *flags, *buffer;
} stream_t;

static bool read_header(stream_t *s, FILE *file, unsigned volume) {
    uint8_t h[104];
    if (fread(h, 1, sizeof(h), file) != sizeof(h) || (memcmp(h, "SMK2", 4) && memcmp(h, "SMK4", 4))) return false;
    struct smk_video_t *v = &s->video;
    v->v = h[3];
    v->w = read_u32_le(h + 4);
    v->h = read_u32_le(h + 8);
    s->count = read_u32_le(h + 12);
    int32_t timing = (int32_t)read_u32_le(h + 16);
    if (!v->w || v->w > 2048 || v->w % 4 || !v->h || v->h > 2048 || v->h % 4 ||
        !s->count || s->count > 1000000 || timing < -25000 || timing > 250) return false;
    s->delay = timing < 0 ? -10 * timing : timing ? 1000 * timing : 100000;
    s->rows = (h[20] & 6) ? 2 : 1;
    unsigned entries = s->count + (h[20] & 1);
    s->index = malloc(entries * 5);
    if (!s->index || fread(s->index, 5, entries, file) != entries) return false;
    s->flags = s->index + entries * 4;
    unsigned trees = read_u32_le(h + 52), largest = trees;
    for (unsigned i = 0; i < s->count; ++i) {
        unsigned size = read_u32_le(s->index + 4 * i) & ~3u;
        if (size > largest) largest = size;
    }
    if (!trees || largest > 16u * 1024 * 1024) return false;
    s->buffer = malloc(largest);
    v->frame = calloc(v->w, v->h);
    if (!s->buffer || !v->frame || fread(s->buffer, 1, trees, file) != trees) return false;
    struct smk_bit_t bits;
    smk_bs_init(&bits, s->buffer, trees);
    for (int i = 0; i < 4; ++i) {
        unsigned size = read_u32_le(h + 56 + 4 * i);
        if (size > 16u * 1024 * 1024) return false;
        /* StarCraft pre*.smk has a FULL tree with no nodes. Its only
         * bit is zero. The following bit belongs to the TYPE tree. */
        if (i == SMK_TREE_FULL && size == 12) {
            if (smk_bs_read_1(&bits) != 0) return false;
            v->tree[i].tree = calloc(1, sizeof(unsigned int));
            if (!v->tree[i].tree) return false;
        } else if (!smk_huff16_build(&v->tree[i], &bits, size)) return false;
    }
    s->track = 7;
    for (unsigned t = 0; volume && t < 7; ++t) {
        unsigned fmt = read_u32_le(h + 72 + 4 * t);
        if (!(fmt & 0x40000000) || (fmt & 0x0c000000)) continue;
        unsigned limit = read_u32_le(h + 24 + 4 * t);
        if (!limit || limit > 16u * 1024 * 1024) return false;
        s->track = t;
        s->audio.rate = fmt & 0xffffff;
        s->audio.channels = (fmt & 0x10000000) ? 2 : 1;
        s->audio.bitdepth = (fmt & 0x20000000) ? 16 : 8;
        s->audio.compress = fmt >> 31;
        s->audio.max_buffer = limit;
        s->audio.buffer = malloc(limit);
        if (!s->audio.buffer) return false;
        break;
    }
    return true;
}

/* A copy reads the previous palette even when its destination overlaps.
 * Split into disjoint commands for libsmacker without changing chunk sizes. */
static bool palette(struct smk_video_t *v, const uint8_t *src, unsigned size) {
    uint8_t commands[256 * 3];
    unsigned in = 1, out = 0, color = 0;
    while (color < 256 && in < size) {
        unsigned op = src[in++];
        if (op & 128) {
            commands[out++] = op;
            color += (op & 127) + 1;
        } else if (op & 64) {
            if (in == size) return false;
            unsigned from = src[in++], count = (op & 63) + 1;
            if (from + count > 256 || color + count > 256) return false;
            unsigned limit = from < color ? color - from : count;
            while (count) {
                unsigned part = count < limit ? count : limit;
                commands[out++] = 63 + part;
                commands[out++] = from;
                color += part;
                from += part;
                count -= part;
            }
        } else {
            if (in + 2 > size) return false;
            commands[out++] = op;
            commands[out++] = src[in++];
            commands[out++] = src[in++];
            ++color;
        }
    }
    return color == 256 && !smk_render_palette(v, commands, out);
}

static bool decode(stream_t *s, movie_t *movie, FILE *file, unsigned n) {
    uint8_t *p = s->buffer;
    unsigned flags = s->flags[n], size = read_u32_le(s->index + 4 * n) & ~3u;
    if (!size || fread(p, 1, size, file) != size) return false;
    if (flags & 1) {
        unsigned length = p[0] * 4u;
        if (!length || length > size || !palette(&s->video, p, length)) return false;
        p += length;
        size -= length;
    }
    for (unsigned t = 0; t < 7; ++t) {
        if (!(flags & (2 << t))) continue;
        if (size < 4) return false;
        unsigned length = read_u32_le(p);
        if (length < 4 || length > size) return false;
        if (t == s->track) {
            struct smk_audio_t *a = &s->audio;
            if (a->compress && length <= 8) return false;
            unsigned bytes = a->compress ? read_u32_le(p + 4) : length - 4;
            if (!bytes || bytes > a->max_buffer || bytes % (a->channels * a->bitdepth / 8)) return false;
            if (smk_render_audio(a, p + 4, length - 4) ||
                !Movie_QueueAudio(movie, a->buffer, a->buffer_size, a->rate, a->channels, a->bitdepth)) return false;
        }
        p += length;
        size -= length;
    }
    struct smk_video_t *v = &s->video;
    if (!size || smk_render_video(v, p, size)) return false;
    uint8_t colors[256][4];
    for (int i = 0; i < 256; ++i) {
        memcpy(colors[i], v->palette[i], 3);
        colors[i][3] = 255;
    }
    const uint8_t *src = v->frame;
    uint8_t *dst = Movie_Pixels(movie);
    for (unsigned y = 0; y < v->h; ++y) {
        for (unsigned x = 0; x < v->w; ++x) {
            memcpy(dst, colors[*src++], 4);
            dst += 4;
        }
        if (s->rows == 2) {
            memcpy(dst, dst - v->w * 4, v->w * 4);
            dst += v->w * 4;
        }
    }
    return true;
}

int I_PlaySmackerAt(app_t *app, const char *path, long offset, unsigned volume) {
    if (!I_CanPlayMovie(app) || !path || !path[0] || offset < 0) return MOVIE_ERROR;
    FILE *file = fopen(path, "rb");
    if (!file) return MOVIE_ERROR;
    stream_t s = {0};
    int result = MOVIE_ERROR;
    if (!fseek(file, offset, SEEK_SET) && read_header(&s, file, volume)) {
        movie_t *movie = Movie_Open(app, s.video.w, s.video.h * s.rows, s.delay, volume);
        if (movie) {
            for (unsigned n = 0; n < s.count; ++n) {
                if (!decode(&s, movie, file, n)) {
                    fprintf(stderr, "Smacker: stopping before damaged frame %u of %u\n", n, s.count);
                    result = n ? Movie_Finish(movie, n) : MOVIE_ERROR;
                    break;
                }
                result = Movie_Frame(movie, n);
                if (result != MOVIE_NEXT) break;
            }
            if (result == MOVIE_NEXT) result = Movie_Finish(movie, s.count);
            Movie_Close(movie);
        }
    }
    fclose(file);
    free(s.index);
    free(s.buffer);
    free(s.audio.buffer);
    free(s.video.frame);
    for (int i = 0; i < 4; ++i) free(s.video.tree[i].tree);
    return result;
}

int I_PlaySmacker(app_t *app, const char *path, unsigned volume) {
    return I_PlaySmackerAt(app, path, 0, volume);
}
#endif
