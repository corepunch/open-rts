#include "stream.h"

#ifdef RTS_VQA
#include "aud.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Dune 2000 uses Westwood's high-color VQA 2 variant. FINF gives the
 * absolute word offset of each packet, including any preceding codebook. */
enum { VQA_CODES = 8192, VQA_PACKET = 1024 * 1024 };
typedef struct {
    unsigned width, height, block_h, blocks;
    uint8_t *pixels;
    uint8_t *indices;
    uint8_t codebook[VQA_CODES * 4 * 4 * 2];
    unsigned codes;
    aud_state_t sound;
    bool audio, resume;
} vqa_t;

static uint32_t big32(const uint8_t *src) {
    return ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) | ((uint32_t)src[2] << 8) | src[3];
}

/* Format80. A zero prefix selects backward distances for long copies.
 * Short copies are always relative. Overlapping copies repeat a pattern. */
static size_t unpack(const uint8_t *src, size_t size, uint8_t *out, size_t capacity) {
    const uint8_t *end = src + size;
    bool relative = size && *src == 0;
    if (relative) ++src;
    size_t used = 0;
    while (src < end) {
        unsigned op = *src++, length, position;
        if (op == 0x80) return used;
        if (op < 0x80) {
            if (src == end) return 0;
            length = (op >> 4) + 3;
            unsigned back = (op & 15) * 256 + *src++;
            if (!back || back > used) return 0;
            position = (unsigned)used - back;
        } else if (op < 0xc0) {
            length = op & 63;
            if (length > capacity - used || (size_t)(end - src) < length) return 0;
            memcpy(out + used, src, length);
            src += length;
            used += length;
            continue;
        } else {
            length = (op & 63) + 3;
            if (op >= 0xfe) {
                if (end - src < 3) return 0;
                length = read_u16_le(src);
                src += 2;
                if (op == 0xfe) {
                    if (length > capacity - used) return 0;
                    memset(out + used, *src++, length);
                    used += length;
                    continue;
                }
            }
            if (end - src < 2) return 0;
            position = read_u16_le(src);
            src += 2;
            if (relative) {
                if (position > used) return 0;
                position = (unsigned)used - position;
            }
        }
        if (position >= used || length > capacity - used) return 0;
        for (unsigned i = 0; i < length; ++i) out[used++] = out[position++];
    }
    /* A chunk may end exactly at its last operation without a 0x80 byte. */
    return used;
}

static uint8_t expand5(unsigned color) {
    color &= 31;
    return (uint8_t)((color << 3) | (color >> 2));
}

static void draw_block(vqa_t *v, unsigned slot, unsigned code) {
    const uint8_t *src = v->codebook + code * 8 * v->block_h;
    unsigned columns = v->width / 4;
    uint8_t *dst = v->pixels + 4 * ((slot / columns) * v->block_h * v->width + (slot % columns) * 4);
    for (unsigned y = 0; y < v->block_h; ++y) {
        for (unsigned x = 0; x < 4; ++x, src += 2) {
            unsigned pixel = read_u16_le(src);
            dst[4 * x] = expand5(pixel >> 10);
            dst[4 * x + 1] = expand5(pixel >> 5);
            dst[4 * x + 2] = expand5(pixel);
            dst[4 * x + 3] = 255;
        }
        dst += v->width * 4;
    }
}

static bool pointers(vqa_t *v, const uint8_t *src, size_t bytes) {
    unsigned slot = 0;
    const uint8_t *end = src + bytes;
    while (end - src >= 2 && slot < v->blocks) {
        unsigned word = read_u16_le(src);
        src += 2;
        unsigned op = word >> 13, code = word & 8191, repeat = 1, extra = 0;
        switch (op) {
        case 0:
            if (code > v->blocks - slot) return false;
            slot += code;
            continue;
        case 1:
            repeat = 2 * (1 + (code >> 8));
            code &= 255;
            break;
        case 2:
            extra = 2 * (1 + (code >> 8));
            code &= 255;
            break;
        case 3: break;
        case 5:
            if (src == end) return false;
            repeat = *src++;
            break;
        default: return false;
        }
        if (code >= v->codes || repeat + extra > v->blocks - slot || (size_t)(end - src) < extra) return false;
        for (unsigned i = 0; i < repeat; ++i) draw_block(v, slot++, code);
        for (unsigned i = 0; i < extra; ++i) {
            if (*src >= v->codes) return false;
            draw_block(v, slot++, *src++);
        }
    }
    return slot == v->blocks;
}

static bool video(vqa_t *v, const uint8_t *src, size_t size, bool book_only) {
    while (size >= 8) {
        const uint8_t *tag = src;
        size_t bytes = big32(src + 4);
        size -= 8;
        src += 8;
        if (bytes > size) return false;
        if (!memcmp(tag, "CBFZ", 4)) {
            size_t length = unpack(src, bytes, v->codebook, sizeof(v->codebook));
            /* The size in VQHD is the addressable codebook. Delta frames
             * retain its untouched tail. G_MAPS_E even ends a CBFZ inside
             * a vector, so do not require a multiple of the vector size. */
            if (!length || length > v->codes * 8u * v->block_h) return false;
            if (book_only) return true;
        } else if (!memcmp(tag, "VPRZ", 4)) {
            size_t length = unpack(src, bytes, v->indices, v->blocks * 3);
            return length && pointers(v, v->indices, length);
        } else if (!memcmp(tag, "VPTR", 4)) {
            return pointers(v, src, bytes);
        } else return false;
        size_t padded = bytes + (bytes & 1);
        if (padded > size) return false;
        size -= padded;
        src += padded;
    }
    return false;
}

static bool packet(vqa_t *v, const uint8_t *src, size_t size, int16_t *samples) {
    while (size >= 8) {
        const uint8_t *tag = src;
        size_t bytes = big32(src + 4);
        size -= 8;
        src += 8;
        if (bytes > size) return false;
        if (!memcmp(tag, "VQFR", 4)) return video(v, src, bytes, false);
        if (!memcmp(tag, "VQFL", 4)) {
            if (!video(v, src, bytes, true)) return false;
        } else if (!memcmp(tag, "SN2J", 4)) {
            if (bytes != 6) return false;
            /* SN2J is a seek state. Preserve the running predictor during
             * normal playback. Its index is an offset in 32-byte rows. */
            if (v->resume) {
                v->sound.index = read_u16_le(src) >> 5;
                v->sound.predictor = (int32_t)read_u32_le(src + 2);
            }
        } else if (!memcmp(tag, "SND2", 4)) {
            if (!v->audio || bytes != MOVIE_SAMPLES ||
                !AUD_DecodeIMA(&v->sound, src, bytes, samples, MOVIE_SAMPLES * 2)) return false;
        } else return false;
        size_t padded = bytes + (bytes & 1);
        if (padded > size) return false;
        src += padded;
        size -= padded;
    }
    return false;
}

int I_PlayVqa(app_t *app, const char *path, unsigned volume) {
    if (!I_CanPlayMovie(app) || !path || !*path) return MOVIE_ERROR;
    FILE *file = fopen(path, "rb");
    if (!file) return MOVIE_ERROR;
    int result = MOVIE_ERROR;
    movie_t *movie = NULL;
    vqa_t *v = NULL;
    uint8_t header[62], *buf = NULL;
    uint32_t *offsets = NULL;
    if (fread(header, 1, sizeof(header), file) != sizeof(header) || memcmp(header, "FORM", 4) ||
        memcmp(header + 8, "WVQAVQHD", 8) || big32(header + 16) != 42 || read_u16_le(header + 20) != 2 ||
        header[30] != 4 || (header[31] != 2 && header[31] != 4) || header[32] != MOVIE_FPS ||
        read_u16_le(header + 34) || !read_u16_le(header + 24)) goto done;
    uint32_t length = big32(header + 4);
    if (length > INT32_MAX - 8 || fseek(file, 0, SEEK_END) || ftell(file) != (long)length + 8 ||
        fseek(file, sizeof(header), SEEK_SET)) goto done;
    v = calloc(1, sizeof(*v));
    if (!v) goto done;
    v->width = read_u16_le(header + 26);
    v->height = read_u16_le(header + 28);
    v->block_h = header[31];
    v->codes = read_u16_le(header + 36);
    if (!v->codes || v->codes > VQA_CODES) goto done;
    if (v->width % 4 || v->height % v->block_h) goto done;
    v->audio = read_u16_le(header + 44) != 0;
    if (v->audio && (read_u16_le(header + 44) != 22050 || header[46] != 1 || header[47] != 16)) goto done;
    unsigned count = read_u16_le(header + 24);
    offsets = calloc(count + 1, sizeof(*offsets));
    if (!offsets) goto done;
    for (;;) {
        uint8_t chunk[8];
        if (fread(chunk, 1, sizeof(chunk), file) != sizeof(chunk)) goto done;
        size_t size = big32(chunk + 4);
        if (size > length) goto done;
        if (!memcmp(chunk, "FINF", 4)) {
            if (size != 4 * count || fread(offsets, 4, count, file) != count) goto done;
            break;
        }
        if (fseek(file, (long)(size + (size & 1)), SEEK_CUR)) goto done;
    }
    offsets[count] = length + 8;
    unsigned max_packet = 0;
    for (unsigned i = count; i-- > 0;) {
        unsigned off = SDL_SwapLE32(offsets[i]);
        if (off >= (offsets[i + 1] + 1) / 2) goto done;
        offsets[i] = off * 2;
        unsigned bytes = offsets[i + 1] - offsets[i];
        if (bytes > VQA_PACKET) goto done;
        if (max_packet < bytes) max_packet = bytes;
    }
    if (ftell(file) != (long)offsets[0]) goto done;
    movie = Movie_Open(app, v->width, v->height, 1000000.0 / MOVIE_FPS, volume);
    if (!movie) goto done;
    v->blocks = (v->width / 4) * (v->height / v->block_h);
    v->pixels = Movie_Pixels(movie);
    v->indices = malloc(v->blocks * 3);
    buf = malloc(max_packet);
    if (!v->indices || !buf) goto done;
    unsigned damaged = 0;
    v->resume = true;
    for (unsigned i = 0; i < count; ++i) {
        size_t bytes = offsets[i + 1] - offsets[i];
        int16_t samples[MOVIE_SAMPLES * 2] = {0};
        if (fread(buf, 1, bytes, file) != bytes) { result = MOVIE_ERROR; break; }
        /* The supplied localized CD has damaged sectors in several movies.
         * FINF and SN2J let the next valid packet resume independently. */
        v->resume = !packet(v, buf, bytes, samples);
        if (v->resume) {
            if (!damaged++) fprintf(stderr, "VQA: damaged frame %u in %s\n", i, path);
            if (!i) { result = MOVIE_ERROR; break; }
        }
        if (v->audio && !Movie_QueueAudio(movie, samples, sizeof(samples), 22050, 1, 16)) {
            result = MOVIE_ERROR;
            break;
        }
        result = Movie_Frame(movie, i);
        if (result != MOVIE_NEXT) break;
    }
    if (result == MOVIE_NEXT) result = Movie_Finish(movie, count);
done:
    if (v) free(v->indices);
    free(v);
    free(buf);
    free(offsets);
    Movie_Close(movie);
    fclose(file);
    return result;
}
#endif
