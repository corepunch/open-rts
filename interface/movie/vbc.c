/* KKnD SIFF/VBV1. Read one frame packet at a time; the two indexed
 * pictures also support whole-frame shifts and local 4x4 motion. */
#include "stream.h"

#ifdef RTS_VBC
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One 4x4 mask per two-color pattern, top-left in bit zero. Measured
 * by decoding a synthetic 32x32 test picture with selectors 0..63. */
static const uint16_t masks[64] = {
    0x0660, 0xff00, 0xcccc, 0xf000, 0x8888, 0x000f, 0x1111, 0xfec8,
    0x8cef, 0x137f, 0xf731, 0xc800, 0x008c, 0x0013, 0x3100, 0xcc00,
    0x00cc, 0x0033, 0x3300, 0x0ff0, 0x6666, 0x00f0, 0x0f00, 0x2222,
    0x4444, 0xf600, 0x8cc8, 0x006f, 0x1331, 0x318c, 0xc813, 0x33cc,
    0x6600, 0x0cc0, 0x0066, 0x0330, 0xf900, 0xc88c, 0x009f, 0x3113,
    0x6000, 0x0880, 0x0006, 0x0110, 0xcc88, 0xfc00, 0x00cf, 0x88cc,
    0x003f, 0x1133, 0x3311, 0xf300, 0x6ff6, 0x0603, 0x08c6, 0x8c63,
    0xc631, 0x6310, 0xc060, 0x0136, 0x136c, 0x36c8, 0x6c80, 0x324c,
};

typedef struct {
    const uint8_t *p;
    size_t left;
} span_t;

static const uint8_t *consume(span_t *s, size_t n) {
    if (n > s->left) return NULL;
    const uint8_t *p = s->p;
    s->p += n;
    s->left -= n;
    return p;
}

/* Subchunk sizes include the little-endian count itself. */
static bool chunk(span_t *packet, span_t *out) {
    const uint8_t *word = consume(packet, 4);
    if (!word) return false;
    size_t bytes = read_u32_le(word);
    if (bytes < 4) return false;
    out->left = bytes - 4;
    out->p = consume(packet, out->left);
    return out->p != NULL;
}

static int nibble(int value) {
    value &= 15;
    return value < 8 ? value : value - 16;
}

/* A tag byte describes four consecutive tiles, highest pair first. */
static bool image(span_t src, uint8_t *dst, const uint8_t *prev, int width, int height, int scroll) {
    const int pixels = width * height;
    for (int y = 0; y < height; y += 4) for (int x = 0; x < width; x += 16) {
        const uint8_t *tags = consume(&src, 1);
        if (!tags) return false;
        for (int i = 0; i < 4; ++i) {
            unsigned kind = (*tags >> (6 - i * 2)) & 3;
            int at = y * width + x + i * 4, from = at + scroll;
            const uint8_t *code = kind ? consume(&src, 1) : NULL;
            if (kind && !code) return false;
            if (kind == 3) {
                unsigned mode = *code >> 6;
                uint16_t mask = masks[*code & 63];
                const uint8_t *colors = consume(&src, mode ? 1 : 2);
                if (!colors || mode == 3) return false;
                for (int j = 0; j < 16; ++j) {
                    int offset = (j / 4) * width + j % 4;
                    int ref = from + offset;
                    unsigned bit = (mask >> j) & 1;
                    if (!mode) dst[at + offset] = colors[bit];
                    else if (bit == mode - 1 && ref >= 0 && ref < pixels) dst[at + offset] = prev[ref];
                    else dst[at + offset] = colors[0];
                }
                continue;
            }
            const uint8_t *literal = NULL;
            if (kind == 1) {
                if (*code) from += nibble(*code) + width * nibble(*code >> 4);
                else if (!(literal = consume(&src, 16))) return false;
            }
            for (int line = 0; line < 4; ++line, at += width, from += width) {
                if (kind == 2) memset(dst + at, *code, 4);
                else if (literal) memcpy(dst + at, literal + line * 4, 4);
                else if (from >= 0 && from <= pixels - 4) memcpy(dst + at, prev + from, 4);
                else memset(dst + at, 0, 4);
            }
        }
    }
    return true;
}

static bool recolor(span_t src, uint8_t palette[256][4]) {
    const uint8_t *range = consume(&src, 2);
    if (!range) return false;
    unsigned first = range[0], count = range[1] ? range[1] : 256;
    if (first + count > 256 || src.left != count * 3) return false;
    for (unsigned i = 0; i < count; ++i) {
        memcpy(palette[first + i], src.p + 3 * i, 3);
        palette[first + i][3] = 255;
    }
    return true;
}

int I_PlayVbc(app_t *app, const char *path, unsigned volume) {
    if (!app || !path) return MOVIE_ERROR;
    FILE *file = fopen(path, "rb");
    if (!file) return MOVIE_ERROR;
    uint8_t header[60], palette[256][4] = {0};
    uint8_t *pictures = NULL, *packet = NULL;
    movie_t *movie = NULL;
    int result = MOVIE_ERROR;
    /* The dubbed files have stale SIFF/BODY byte counts. Validate each
     * packet's own boundaries and use the VBHD frame count. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "SIFF", 4) || memcmp(header + 8, "VBV1VBHD\0\0\0\x20", 12) ||
        read_u16_le(header + 20) != 1 || memcmp(header + 52, "BODY", 4)) goto done;
    int width = read_u16_le(header + 22), height = read_u16_le(header + 24);
    int frames = read_u16_le(header + 30), rate = read_u16_le(header + 34);
    if (!frames || read_u16_le(header + 32) != 8 || rate != 22050 ||
        !((width == 640 && height == 240) || (width == 320 && height == 368))) goto done;
    size_t pixels = (size_t)width * height;
    size_t capacity = pixels * 2; /* Includes uncompressed tiles, sound and palette. */
    pictures = calloc(pixels, 2);
    packet = malloc(capacity);
    if (!pictures || !packet) goto done;

    for (int i = 0; i < frames; ++i) {
        uint8_t prefix[6];
        if (fread(prefix, 1, sizeof(prefix), file) != sizeof(prefix)) goto done;
        size_t length = read_u32_le(prefix);
        unsigned flags = read_u16_le(prefix + 4);
        if (length < sizeof(prefix) || length - sizeof(prefix) > capacity || !(flags & 8)) goto done;
        span_t payload = {packet, length - sizeof(prefix)};
        if (fread(packet, 1, payload.left, file) != payload.left) goto done;
        int scroll = 0;
        if (flags & 1) {
            const uint8_t *shift = consume(&payload, 4);
            if (!shift) goto done;
            scroll = (int16_t)read_u16_le(shift) + (int16_t)read_u16_le(shift + 2) * width;
        }
        span_t sound = {0}, video, colors, text;
        if ((flags & 4) && !chunk(&payload, &sound)) goto done;
        if (!chunk(&payload, &video)) goto done;
        if ((flags & 16) && (!chunk(&payload, &colors) || !recolor(colors, palette))) goto done;
        /* The frame period in ms follows the picture. The briefings carry
         * a short additional text chunk after the period. */
        const uint8_t *time = (flags & 32) ? consume(&payload, 2) : NULL;
        if (!time || ((flags & 64) && !chunk(&payload, &text)) || payload.left) goto done;
        int ms = read_u16_le(time);
        if (ms != 66 && ms != 67 && ms != 80) goto done;
        if (!movie) {
            double period = ms == 80 ? 80000.0 : 1000000.0 / 15;
            movie = Movie_Open(app, width, height, period, volume);
            if (!movie) goto done;
        }
        uint8_t *dst = pictures + (i & 1) * pixels;
        const uint8_t *prev = pictures + ((i + 1) & 1) * pixels;
        if (!image(video, dst, prev, width, height, scroll)) goto done;
        uint8_t *out = Movie_Pixels(movie);
        for (size_t j = 0; j < pixels; ++j) memcpy(out + j * 4, palette[dst[j]], 4);
        if (sound.left && !Movie_QueueAudio(movie, sound.p, sound.left, rate, 1, 8)) goto done;
        int step = Movie_Frame(movie, -1);
        if (step != MOVIE_NEXT) { result = step; goto done; }
    }
    result = Movie_Finish(movie, frames);
done:
    if (movie) Movie_Close(movie);
    free(packet);
    free(pictures);
    fclose(file);
    return result;
}
#endif
