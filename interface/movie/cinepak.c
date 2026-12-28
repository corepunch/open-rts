/* Council Wars cvid profile: two horizontal strips, color V1/V4 books.
 * The AVI reader deals with timing, audio and empty repeat packets. */
#include "cinepak.h"

#if defined(RTS_MOVIES) && !defined(RTS_MOVIES_FFMPEG)
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 320, HEIGHT = 180, STRIPS = 2, STRIDE = WIDTH * 4 };

typedef struct {
    uint8_t pixel[4][4];
} cinepak_quad_t;

typedef struct {
    cinepak_quad_t v4[256], v1[256];
} books_t;

struct cinepak_s {
    books_t strip[STRIPS];
    bool previous;
};

typedef struct {
    const uint8_t *data;
    size_t left;
} span_t;

static unsigned be16(const uint8_t *p) {
    return (unsigned)p[0] << 8 | p[1];
}

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)be16(p) << 16 | be16(p + 2);
}

/* Each record includes its own tag and three-byte length. */
static bool record(span_t *parent, unsigned *tag, span_t *body) {
    if (parent->left < 4) return false;
    size_t length = be32(parent->data) & 0xffffffu;
    if (length < 4 || length > parent->left) return false;
    *tag = parent->data[0];
    *body = (span_t){parent->data + 4, length - 4};
    parent->data += length;
    parent->left -= length;
    return true;
}

static uint8_t component(int n) {
    return (uint8_t)(n < 0 ? 0 : n > 255 ? 255 : n);
}

static bool codebook(span_t src, cinepak_quad_t *book, bool selective) {
    uint32_t mask = UINT32_MAX;
    for (int i = 0; i < 256; ++i) {
        if (selective && !(i % 32)) {
            if (src.left < 4) return false;
            mask = be32(src.data);
            src.data += 4;
            src.left -= 4;
        }
        if (!(mask & (UINT32_C(0x80000000) >> (i % 32)))) continue;
        if (!selective && !src.left) break;
        if (src.left < 6) return false;
        /* Four lumas share signed chroma. Halve U toward zero. */
        int u = (int8_t)src.data[4], v = (int8_t)src.data[5];
        for (int j = 0; j < 4; ++j) {
            int y = src.data[j];
            uint8_t *pixel = book[i].pixel[j];
            pixel[0] = component(y + 2 * v);
            pixel[1] = component(y - v - u / 2);
            pixel[2] = component(y + 2 * u);
            pixel[3] = 255;
        }
        src.data += 6;
        src.left -= 6;
    }
    return !src.left;
}

/* Flags are MSB first. Each new flag word follows the indices consumed
 * so far, even when it splits the two decisions for a single block. */
static int bit(span_t *src, uint32_t *flags, unsigned *left) {
    if (!*left) {
        if (src->left < 4) return -1;
        *flags = be32(src->data);
        src->data += 4;
        src->left -= 4;
        *left = 32;
    }
    --(*left);
    return (*flags >> *left) & 1;
}

static bool blocks(span_t src, unsigned tag, const books_t *books, uint8_t *rgba, unsigned lines) {
    uint32_t flags = 0;
    unsigned left = 0;
    for (unsigned y = 0; y < lines; y += 4) {
        for (unsigned x = 0; x < WIDTH; x += 4) {
            if (tag == 0x31) {
                int update = bit(&src, &flags, &left);
                if (update < 0) return false;
                if (!update) continue;
            }
            int detail = tag == 0x32 ? 0 : bit(&src, &flags, &left);
            size_t count = detail ? 4 : 1;
            if (detail < 0 || src.left < count) return false;
            uint8_t *block = rgba + y * STRIDE + 4 * x;
            for (int q = 0; q < 4; ++q) {
                uint8_t *dst = block + (q / 2) * 2 * STRIDE + (q % 2) * 8;
                if (detail) {
                    const cinepak_quad_t *tile = &books->v4[src.data[q]];
                    if (!tile->pixel[0][3]) return false;
                    memcpy(dst, tile->pixel, 8);
                    memcpy(dst + STRIDE, tile->pixel + 2, 8);
                } else {
                    const uint8_t *color = books->v1[src.data[0]].pixel[q];
                    if (!color[3]) return false;
                    memcpy(dst, color, 4);
                    memcpy(dst + 4, color, 4);
                    memcpy(dst + STRIDE, dst, 8);
                }
            }
            src.data += count;
            src.left -= count;
        }
    }
    return src.left <= 1; /* AVI encoder pads odd index streams. */
}

cinepak_t *Cinepak_Create(void) {
    return calloc(1, sizeof(cinepak_t));
}

void Cinepak_Destroy(cinepak_t *decoder) {
    free(decoder);
}

bool Cinepak_Decode(cinepak_t *decoder, const uint8_t *data, size_t size, uint8_t *rgba) {
    if (!decoder || !data || !rgba || size < 10 || data[0] > 1 ||
        (be32(data) & 0xffffffu) != size || be16(data + 4) != WIDTH ||
        be16(data + 6) != HEIGHT || be16(data + 8) != STRIPS) return false;
    span_t frame = {data + 10, size - 10};
    // some localized encoders insert a 24-byte metadata record before the two strips.
    if (frame.left && frame.data[0] == 0xfd) {
        span_t   metadata;
        unsigned tag;
        if (!record(&frame, &tag, &metadata) || metadata.left != 20) {
            return false;
        }
    }
    unsigned top = 0;
    for (int i = 0; i < STRIPS; ++i) {
        unsigned kind;
        span_t strip;
        if (!record(&frame, &kind, &strip) || (kind != 0x10 && kind != 0x11) ||
            strip.left < 8 || be32(strip.data) || be16(strip.data + 6) != WIDTH) return false;
        unsigned lines = be16(strip.data + 4);
        if (!lines || lines % 4 || lines > HEIGHT - top) return false;
        strip.data += 8;
        strip.left -= 8;

        /* A clear frame flag predicts each later strip from its predecessor.
         * Otherwise each strip keeps its own previous frame's books. */
        books_t *books = &decoder->strip[i];
        if (i && !data[0]) *books = decoder->strip[i - 1];
        bool drawn = false;
        while (strip.left) {
            unsigned tag;
            span_t src;
            if (!record(&strip, &tag, &src)) return false;
            if (tag >= 0x20 && tag <= 0x23) {
                if (!codebook(src, tag < 0x22 ? books->v4 : books->v1, tag & 1)) return false;
            } else if (tag >= 0x30 && tag <= 0x32) {
                if (strip.left || (tag == 0x31 && !decoder->previous) ||
                    !blocks(src, tag, books, rgba + top * STRIDE, lines)) return false;
                drawn = true;
            } else return false;
        }
        if (!drawn) return false;
        top += lines;
    }
    if (top != HEIGHT || frame.left) return false;
    decoder->previous = true;
    return true;
}
#endif
