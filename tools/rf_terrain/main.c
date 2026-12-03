/* Repaint the packed Rustfront terrain and pack rock outcrops while
 * preserving the existing tile IDs and the shared palette. */
#include <SDL.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TILE_W = 48, TILE_H = 32, FIRST_ART_COLOR = 80, MASK_COUNT = 15 };

typedef struct { double r, g, b; } rgb_t;
typedef struct { int x, y; } point_t;
typedef struct {
    char name[16], ground[16];
    int base, variants, period, edges, corners;
} terrain_t;

static rgb_t palette[256];
static terrain_t terrains[32];
static int terrain_count;
static SDL_Surface *art;
static uint8_t *original, *painted;
static int used_tiles;

enum { OUTCROP_COLS = 4, OUTCROP_ROWS = 2, OUTCROPS = OUTCROP_COLS * OUTCROP_ROWS,
       OUTCROP_TILES = OUTCROPS + 4 * OUTCROPS, RESAMPLE_STEPS = 4,
       RIDGE_VARIANTS = 3, FOREGROUND_TILES = OUTCROP_TILES + MASK_COUNT * RIDGE_VARIANTS };
static int stride, columns, tile_count;

static int word(const uint8_t *p) { return p[0] | p[1] << 8; }

/* Rustfront's art packer emits PCX v5, a single 8-bit plane with row RLE.
 * Keep its header and palette verbatim so other indexed art shares its colors. */
static bool read_atlas(FILE *in, uint8_t header[128], uint8_t colors[769]) {
    if (fread(header, 1, 128, in) != 128 || memcmp(header, "\x0a\x05\x01\x08", 4) ||
        header[65] != 1 || fseek(in, -769, SEEK_END)) return false;
    long end = ftell(in);
    if (end < 128 || fread(colors, 1, 769, in) != 769 || colors[0] != 12 ||
        fseek(in, 128, SEEK_SET)) return false;
    int width = word(header + 8) - word(header + 4) + 1;
    int height = word(header + 10) - word(header + 6) + 1;
    stride = word(header + 66);
    if (width <= 0 || height <= 0 || width % TILE_W || height % TILE_H || stride != width) return false;
    columns = width / TILE_W;
    tile_count = columns * (height / TILE_H);
    size_t size = (size_t)stride * height;
    original = malloc(size);
    painted = malloc(size);
    if (!original || !painted) return false;
    for (size_t i = 0; i < size;) {
        if (end-- <= 128) return false;
        int value = fgetc(in), run = 1;
        if (value == EOF) return false;
        if (value >= 192) {
            run = value & 63;
            if (end-- <= 128 || !run || (value = fgetc(in)) == EOF) return false;
        }
        if (run > stride - (int)(i % stride)) return false;
        memset(original + i, value, (size_t)run);
        i += run;
    }
    memcpy(painted, original, size);
    for (int i = 0; i < 256; ++i)
        palette[i] = (rgb_t){colors[1 + 3*i], colors[2 + 3*i], colors[3 + 3*i]};
    return true;
}

static bool write_atlas(FILE *out, const uint8_t header[128], const uint8_t colors[769]) {
    if (fwrite(header, 1, 128, out) != 128) return false;
    int rows = tile_count / columns * TILE_H;
    for (int y = 0; y < rows; ++y) {
        const uint8_t *row = painted + (size_t)y * stride;
        for (int x = 0; x < stride;) {
            int run = 1, value = row[x];
            while (run < 63 && x + run < stride && row[x + run] == value) ++run;
            if (run > 1 || value >= 192) fputc(192 | run, out);
            fputc(value, out);
            x += run;
        }
    }
    return fwrite(colors, 1, 769, out) == 769 && !ferror(out);
}

static bool span(int first, int count) {
    return first >= 0 && count > 0 && first <= tile_count - count;
}

static bool read_table(FILE *in) {
    char line[512];
    while (fgets(line, sizeof(line), in)) {
        if (sscanf(line, "tiles %d", &used_tiles) == 1) continue;
        char *token = strtok(line, " \t\r\n");
        if (!token) continue;
        if (strcmp(token, "terrain")) continue;
        if (terrain_count == (int)(sizeof(terrains) / sizeof(*terrains))) return false;
        terrain_t *t = &terrains[terrain_count++];
        t->base = t->edges = t->corners = -1;
        token = strtok(NULL, " \t\r\n");
        if (!token || strlen(token) >= sizeof(t->name)) return false;
        strcpy(t->name, token);
        while ((token = strtok(NULL, " \t\r\n"))) {
            if (sscanf(token, "base=%d", &t->base) == 1 ||
                sscanf(token, "variants=%d", &t->variants) == 1 ||
                sscanf(token, "period=%d", &t->period) == 1 ||
                sscanf(token, "edges=%d", &t->edges) == 1 ||
                sscanf(token, "corners=%d", &t->corners) == 1 ||
                sscanf(token, "blend=%15s", t->ground) == 1) continue;
        }
        if (!span(t->base, t->variants) ||
            (t->edges >= 0 && !span(t->edges, MASK_COUNT)) ||
            (t->corners >= 0 && !span(t->corners, MASK_COUNT))) return false;
    }
    return terrain_count && used_tiles > 0 && used_tiles <= tile_count && !ferror(in);
}

static bool write_table(FILE *in, FILE *out) {
    char line[512];
    rewind(in);
    while (fgets(line, sizeof(line), in)) {
        if (!strncmp(line, "tiles ", 6)) fprintf(out, "tiles %d\n", used_tiles + FOREGROUND_TILES);
        else fputs(line, out);
    }
    fprintf(out, "foreground %d %d\n", used_tiles, FOREGROUND_TILES);
    return !ferror(in) && !ferror(out);
}

static terrain_t *find_terrain(const char *name) {
    for (int t = 0; t < terrain_count; ++t)
        if (!strcmp(terrains[t].name, name)) return &terrains[t];
    return NULL;
}

static size_t tile_pixel(int tile, point_t p) {
    return (size_t)(tile / columns * TILE_H + p.y) * stride + tile % columns * TILE_W + p.x;
}

static rgb_t mix(rgb_t a, rgb_t b, double t) {
    return (rgb_t){a.r + (b.r-a.r)*t, a.g + (b.g-a.g)*t, a.b + (b.b-a.b)*t};
}

static rgb_t difference(rgb_t a, rgb_t b) {
    return (rgb_t){a.r-b.r, a.g-b.g, a.b-b.b};
}

static double dot(rgb_t a, rgb_t b) {
    return a.r*b.r + a.g*b.g + a.b*b.b;
}

static uint8_t index_color(rgb_t color, point_t p) {
    int first = FIRST_ART_COLOR, second;
    double best = HUGE_VAL, weight = 0;
    for (int i = FIRST_ART_COLOR; i < 256; ++i) {
        rgb_t d = difference(color, palette[i]);
        double err = dot(d, d);
        if (err < best) { best = err; first = i; }
    }
    second = first;
    rgb_t d = difference(color, palette[first]);
    for (int i = FIRST_ART_COLOR; best > 0 && i < 256; ++i) {
        rgb_t v = difference(palette[i], palette[first]);
        double len = dot(v, v), toward = dot(d, v);
        if (len <= 0 || len > 36 * 36 || toward <= 0) continue;
        double t = fmin(1.0, toward / len);
        rgb_t e = difference(color, mix(palette[first], palette[i], t));
        double err = dot(e, e);
        if (err < best) { best = err; second = i; weight = t; }
    }
    static const uint8_t bayer[4][4] = {{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    return weight * 16 > bayer[p.y % 4][p.x % 4] + .5 ? second : first;
}

static rgb_t sample(const SDL_Surface *image, point_t p) {
    const uint8_t *rgb = (const uint8_t *)image->pixels + (size_t)p.y * image->pitch + 3 * p.x;
    return (rgb_t){rgb[0], rgb[1], rgb[2]};
}

/* Overlap the opposite edges of each swatch. On the wrap the sample
 * positions agree, and the smooth weight has zero slope at both ends. */
static rgb_t material(point_t panel, double u, double v) {
    point_t size = {art->w / 3, art->h / 2};
    point_t overlap = {size.x / 6, size.y / 6};
    point_t step = {size.x - 4 - overlap.x, size.y - 4 - overlap.y};
    point_t p = {panel.x * size.x + 2 + (int)(u * step.x),
                 panel.y * size.y + 2 + (int)(v * step.y)};
    double x = fmax(0, 1 - u * step.x / overlap.x);
    double y = fmax(0, 1 - v * step.y / overlap.y);
    x = x*x*(3-2*x);
    y = y*y*(3-2*y);
    rgb_t top = sample(art, p);
    if (x > 0) top = mix(top, sample(art, (point_t){p.x + step.x, p.y}), x);
    if (y == 0) return top;
    p.y += step.y;
    rgb_t bottom = sample(art, p);
    if (x > 0) bottom = mix(bottom, sample(art, (point_t){p.x + step.x, p.y}), x);
    return mix(top, bottom, y);
}

static bool paint_material(const char *name, point_t panel) {
    terrain_t *t = find_terrain(name);
    if (!t || t->period < 1 || t->period > 16 || t->variants != t->period * t->period) return false;
    int w = TILE_W * t->period, h = TILE_H * t->period;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            rgb_t a = material(panel, (x + .25) / w, (y + .25) / h);
            rgb_t b = material(panel, (x + .75) / w, (y + .25) / h);
            rgb_t c = material(panel, (x + .25) / w, (y + .75) / h);
            rgb_t d = material(panel, (x + .75) / w, (y + .75) / h);
            int tile = t->base + y / TILE_H * t->period + x / TILE_W;
            point_t p = {x % TILE_W, y % TILE_H};
            rgb_t color = mix(mix(a, b, .5), mix(c, d, .5), .5);
            if (panel.y == 0 && panel.x == 0) color = mix(color, (rgb_t){164, 129, 94}, .32);
            if (panel.y == 0 && panel.x == 1) color = mix(color, (rgb_t){127, 88, 65}, .38);
            painted[tile_pixel(tile, p)] = index_color(color, p);
        }
    return true;
}

/* Transplant the tint or shading of a legacy detail over the painted ground.
 * A full-color prop or crystal has its own artwork and keeps those pixels. */
static uint8_t detail(uint8_t pixel, uint8_t old_ground, uint8_t new_ground, point_t p, bool prop) {
    if (old_ground == new_ground) return pixel;
    if (!pixel || pixel == old_ground) return pixel ? new_ground : 0;
    rgb_t d = difference(palette[pixel], palette[old_ground]);
    double replace = prop ? fmax(0, 1 - dot(d, d) / (75 * 75)) : 1;
    if (replace == 0) return pixel;
    rgb_t color = mix(palette[old_ground], palette[new_ground], replace);
    return index_color((rgb_t){color.r + d.r, color.g + d.g, color.b + d.b}, p);
}

static void paint_details(void) {
    terrain_t *sand = find_terrain("sand");
    for (int i = 0; i < terrain_count; ++i) {
        terrain_t *t = &terrains[i], *ground = find_terrain(t->ground);
        if (!strcmp(t->name, "ore")) ground = sand;
        if (!ground) continue;
        for (int v = 0; v < t->variants; ++v)
            for (int y = 0; y < TILE_H; ++y)
                for (int x = 0; x < TILE_W; ++x) {
                    point_t p = {x, y};
                    size_t dst = tile_pixel(t->base + v, p);
                    size_t src = tile_pixel(ground->base + v % ground->variants, p);
                    painted[dst] = detail(original[dst], original[src], painted[src], p, true);
                }
    }
    for (int i = 0; i < terrain_count; ++i) {
        terrain_t *t = &terrains[i];
        const int base[] = {t->edges, t->corners};
        for (int group = 0; group < 2; ++group)
            for (int m = 0; base[group] >= 0 && m < MASK_COUNT; ++m)
                for (int y = 0; y < TILE_H; ++y)
                    for (int x = 0; x < TILE_W; ++x) {
                        point_t p = {x, y};
                        size_t src = tile_pixel(t->base, p);
                        size_t dst = tile_pixel(base[group] + m, p);
                        painted[dst] = detail(original[dst], original[src], painted[src], p, false);
                    }
    }
}

static const uint8_t *rgba_at(const SDL_Surface *image, int x, int y) {
    return (const uint8_t *)image->pixels + (size_t)y * image->pitch + 4 * x;
}

static SDL_Rect outcrop_bounds(const SDL_Surface *image, int variant) {
    int col = variant % OUTCROP_COLS, row = variant / OUTCROP_COLS;
    int x0 = col * image->w / OUTCROP_COLS, x1 = (col + 1) * image->w / OUTCROP_COLS;
    int y0 = row * image->h / OUTCROP_ROWS, y1 = (row + 1) * image->h / OUTCROP_ROWS;
    int left = x1, top = y1, right = x0 - 1, bottom = y0 - 1;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            if (rgba_at(image, x, y)[3] < 128) continue;
            left = SDL_min(left, x);
            right = SDL_max(right, x);
            top = SDL_min(top, y);
            bottom = SDL_max(bottom, y);
        }
    return (SDL_Rect){left, top, right - left + 1, bottom - top + 1};
}

/* Sample the cutout before indexing so pixels on either side of a tile join
 * use the same filter. Alpha-weighted RGB keeps transparent margins neutral. */
static uint8_t outcrop_pixel(const SDL_Surface *image, SDL_Rect crop, SDL_Rect dst, point_t p) {
    if (p.x < dst.x || p.x >= dst.x + dst.w || p.y < dst.y || p.y >= dst.y + dst.h) return 0;
    rgb_t color = {0};
    int alpha = 0;
    for (int y = 0; y < RESAMPLE_STEPS; ++y)
        for (int x = 0; x < RESAMPLE_STEPS; ++x) {
            double u = (p.x - dst.x + (x + .5) / RESAMPLE_STEPS) / dst.w;
            double v = (p.y - dst.y + (y + .5) / RESAMPLE_STEPS) / dst.h;
            const uint8_t *rgba = rgba_at(image, crop.x + (int)(u * crop.w), crop.y + (int)(v * crop.h));
            alpha += rgba[3];
            color.r += rgba[0] * rgba[3];
            color.g += rgba[1] * rgba[3];
            color.b += rgba[2] * rgba[3];
        }
    if (alpha < 128 * RESAMPLE_STEPS * RESAMPLE_STEPS) return 0;
    return index_color((rgb_t){color.r / alpha, color.g / alpha, color.b / alpha}, p);
}

static void paint_outcrop(const SDL_Surface *image, SDL_Rect crop, int first, int size) {
    int w = size * TILE_W, h = size * TILE_H;
    double scale = fmin((w - 4.0) / crop.w, (h - 3.0) / crop.h);
    int dst_w = (int)round(scale * crop.w);
    int dst_h = (int)round(scale * crop.h);
    SDL_Rect dst = {(w - dst_w) / 2, h - 2 - dst_h, dst_w, dst_h};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int tile = first + y / TILE_H * size + x / TILE_W;
            painted[tile_pixel(tile, (point_t){x % TILE_W, y % TILE_H})] =
                outcrop_pixel(image, crop, dst, (point_t){x, y});
        }
}

static double rock_lattice(int x, int y, int frequency, unsigned seed) {
    x = (x % frequency + frequency) % frequency;
    y = (y % frequency + frequency) % frequency;
    uint32_t hash = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ seed * 83492791u;
    hash = (hash ^ (hash >> 16)) * 0x45d9f3bu;
    return (double)(hash & 255) / 255.0 - .5;
}

/* Piecewise planar noise gives the rock fractured faces. Every octave wraps
 * across the tile. The variant-dependent detail fades inside its edge. */
static double rock_noise(double u, double v, int frequency, unsigned seed) {
    double x = (u + 1) * frequency / 2, y = (v + 1) * frequency / 2;
    int i = (int)floor(x), j = (int)floor(y);
    double a = x - i, b = y - j;
    double p = rock_lattice(i, j, frequency, seed);
    double q = rock_lattice(i + 1, j + 1, frequency, seed);
    return a > b ? p * (1 - a) + q * b + rock_lattice(i + 1, j, frequency, seed) * (a - b) :
                   p * (1 - b) + q * a + rock_lattice(i, j + 1, frequency, seed) * (b - a);
}

static double ridge_height(int mask, int variant, double u, double v) {
    double d = hypot(u, v);
    if ((mask & 1) && v < 0) d = fmin(d, fabs(u));
    if ((mask & 2) && u > 0) d = fmin(d, fabs(v));
    if ((mask & 4) && v > 0) d = fmin(d, fabs(u));
    if ((mask & 8) && u < 0) d = fmin(d, fabs(v));
    /* A corner follows a quarter arc tangent to both adjoining straights. */
    if (mask == 3 || mask == 6 || mask == 9 || mask == 12) {
        double x = mask & 2 ? u : -u;
        double y = mask & 4 ? v : -v;
        d = fabs(hypot(1 - x, 1 - y) - 1);
    }
    double interior = fmax(0, .90 - fabs(u)) * fmax(0, .90 - fabs(v));
    double facet = rock_noise(u, v, 4, 17) + interior * rock_noise(u, v, 3, 91 + variant);
    double chips = rock_noise(u, v, 11, 23);
    double width = fmin(.90, .70 + .52 * facet + .23 * chips);
    double cross = fmax(0, 1 - d / width);
    return pow(cross, .80) * (.77 + .71 * facet + .24 * chips);
}

static void paint_ridge(const SDL_Surface *image, SDL_Rect stone, SDL_Rect peak,
                        int mask, int variant, int tile) {
    const double du = 2.0 / (TILE_W - 1), dv = 2.0 / (TILE_H - 1);
    int sx = (mask & 2) != 0 ? 1 : -1;
    int sy = (mask & 4) != 0 ? 1 : -1;
    bool corner = mask == 3 || mask == 6 || mask == 9 || mask == 12;
    int cx = TILE_W / 2 + (corner ? sx * 6 : 0);
    int cy = TILE_H / 2 + (corner ? sy * 5 : 0);
    double scale = fmin((37.0 - 4 * variant) / peak.w, (25.0 - 2 * variant) / peak.h);
    int w = (int)round(scale * peak.w), h = (int)round(scale * peak.h);
    SDL_Rect boulders = {SDL_clamp(cx - w / 2, 2, TILE_W - w - 2),
                         SDL_clamp(cy - h / 2 - 2, 2, TILE_H - h - 2), w, h};
    for (int y = 0; y < TILE_H; ++y)
        for (int x = 0; x < TILE_W; ++x) {
            double u = x * du - 1, v = y * dv - 1;
            int profile = mask;
            /* A connected border uses its straight profile, including lighting. */
            if ((x == 0 && (mask & 8)) || (x == TILE_W - 1 && (mask & 2))) profile = 10;
            if ((y == 0 && (mask & 1)) || (y == TILE_H - 1 && (mask & 4))) profile = 5;
            double height = ridge_height(profile, variant, u, v);
            uint8_t index = 0;
            if (height > .025) {
                double dx = ridge_height(profile, variant, u + du, v) - ridge_height(profile, variant, u - du, v);
                double dy = ridge_height(profile, variant, u, v + dv) - ridge_height(profile, variant, u, v - dv);
                double light = (.34 * dx + .92 * dy + .028) / sqrt(dx * dx + dy * dy + .004);
                double cleft = rock_noise(u, v, 7, 37);
                double tone = fmax(0, fmin(1, .32 + .44 * light + .42 * cleft + .22 * height));
                double tex_x = .5 + .32 * rock_noise(u, v, 5, 51);
                double tex_y = .65 + .39 * rock_noise(u, v, 4, 83);
                const uint8_t *tex = rgba_at(image, stone.x + (int)(tex_x * stone.w),
                                                    stone.y + (int)(tex_y * stone.h));
                rgb_t color = mix((rgb_t){31, 16, 12}, (rgb_t){158, 85, 43}, tone);
                if (tex[3] >= 128)
                    color = mix(color, (rgb_t){tex[0], tex[1], tex[2]}, .16);
                index = index_color(color, (point_t){x % (TILE_W - 1), y % (TILE_H - 1)});
            }
            uint8_t rock = outcrop_pixel(image, peak, boulders, (point_t){x, y});
            if (rock) index = rock;
            painted[tile_pixel(tile, (point_t){x, y})] = index;
        }
}

/* The old outcrop IDs stay stable. Ridge IDs start at 41, with three
 * variants per N/E/S/W connection mask in ascending order. */
static bool append_foreground(const SDL_Surface *image, uint8_t header[128]) {
    if (image->w < OUTCROP_COLS || image->h < OUTCROP_ROWS || used_tiles > UINT16_MAX - FOREGROUND_TILES + 1)
        return false;
    tile_count = (used_tiles + FOREGROUND_TILES + columns - 1) / columns * columns;
    int bottom = tile_count / columns * TILE_H - 1 + word(header + 6);
    if (bottom > UINT16_MAX) return false;
    uint8_t *expanded = realloc(painted, (size_t)tile_count * TILE_W * TILE_H);
    if (!expanded) return false;
    painted = expanded;
    SDL_Rect sources[OUTCROPS];
    for (int variant = 0; variant < OUTCROPS; ++variant) {
        sources[variant] = outcrop_bounds(image, variant);
        if (sources[variant].w < 1 || sources[variant].h < 1) return false;
        paint_outcrop(image, sources[variant], used_tiles + variant, 1);
        paint_outcrop(image, sources[variant], used_tiles + OUTCROPS + 4 * variant, 2);
    }
    static const int horizontal[] = {0, 7, 3}, vertical[] = {2, 6, 5};
    for (int mask = 1; mask <= MASK_COUNT; ++mask)
        for (int variant = 0; variant < RIDGE_VARIANTS; ++variant) {
            int tile = used_tiles + OUTCROP_TILES + (mask - 1) * RIDGE_VARIANTS + variant;
            int shape = mask & 5 ? vertical[variant] : horizontal[variant];
            paint_ridge(image, sources[OUTCROP_COLS], sources[shape], mask, variant, tile);
        }
    for (int tile = used_tiles + FOREGROUND_TILES; tile < tile_count; ++tile)
        for (int y = 0; y < TILE_H; ++y)
            memset(painted + tile_pixel(tile, (point_t){0, y}), 0, TILE_W);
    header[10] = (uint8_t)bottom;
    header[11] = (uint8_t)(bottom >> 8);
    return true;
}

static SDL_Surface *load_art(const char *path, uint32_t format) {
    SDL_Surface *bmp = SDL_LoadBMP(path);
    if (!bmp) return NULL;
    SDL_Surface *rgb = SDL_ConvertSurfaceFormat(bmp, format, 0);
    SDL_FreeSurface(bmp);
    return rgb;
}

int main(int argc, char **argv) {
    if (argc != 7 || !strcmp(argv[1], argv[5]) || !strcmp(argv[2], argv[6])) {
        fprintf(stderr, "usage: rf_terrain BASE.pcx BASE.txt MATERIALS.bmp OUTCROPS.bmp OUTPUT.pcx OUTPUT.txt\n");
        return EXIT_FAILURE;
    }
    uint8_t header[128], colors[769];
    FILE *atlas = fopen(argv[1], "rb"), *table = fopen(argv[2], "r");
    art = load_art(argv[3], SDL_PIXELFORMAT_RGB24);
    SDL_Surface *outcrop_art = load_art(argv[4], SDL_PIXELFORMAT_RGBA32);
    bool ok = atlas && table && art && art->w >= 96 && art->h >= 64 &&
              art->w % 3 == 0 && art->h % 2 == 0 &&
              outcrop_art &&
              read_atlas(atlas, header, colors) && read_table(table);
    if (atlas) fclose(atlas);
    static const char *names[] = {"sand", "silt", "gravel", "grass", "stone", "water"};
    for (int i = 0; ok && i < 6; ++i) ok = paint_material(names[i], (point_t){i % 3, i / 3});
    if (ok) {
        paint_details();
        ok = append_foreground(outcrop_art, header);
    }
    if (ok) {
        FILE *out = fopen(argv[5], "wb"), *metadata = fopen(argv[6], "w");
        ok = out && metadata && write_atlas(out, header, colors) && write_table(table, metadata);
        if (out && fclose(out)) ok = false;
        if (metadata && fclose(metadata)) ok = false;
    }
    if (table) fclose(table);
    SDL_FreeSurface(art);
    SDL_FreeSurface(outcrop_art);
    free(original);
    free(painted);
    if (!ok) fprintf(stderr, "rf_terrain: could not produce %s from %s\n", argv[5], argv[1]);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
