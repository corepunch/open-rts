/* Repaint the packed Rustfront terrain and append extra cliff pieces while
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
static int cliff_count, used_tiles;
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
        if (!strncmp(line, "tiles ", 6)) fprintf(out, "tiles %d\n", used_tiles + cliff_count);
        else fputs(line, out);
    }
    fprintf(out, "foreground %d %d\n", used_tiles, cliff_count);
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

/* Slot zero is the empty tile. Preserve the authored order so map-local tile
 * numbers survive palette and ground-atlas rebuilds. Magenta keys out the sky
 * between silhouettes and the gaps in the broken rock. */
static bool append_cliffs(const SDL_Surface *image, uint8_t header[128]) {
    int cols = image->w / TILE_W;
    int rows = image->h / TILE_H;
    int slots = cols * rows;
    if (cols < 1 || rows < 1 || image->w % TILE_W || image->h % TILE_H ||
        slots > UINT16_MAX - used_tiles + 1) return false;
    tile_count = (used_tiles + slots - 1 + columns - 1) / columns * columns;
    int bottom = tile_count / columns * TILE_H - 1 + word(header + 6);
    if (bottom > UINT16_MAX) return false;
    size_t tile_size = TILE_W * TILE_H;
    uint8_t *expanded = realloc(painted, (size_t)tile_count * tile_size);
    if (!expanded) return false;
    painted = expanded;
    for (int tile = 1; tile < slots; ++tile) {
        bool nonempty = false;
        point_t origin = {tile % cols * TILE_W, tile / cols * TILE_H};
        for (int y = 0; y < TILE_H; ++y)
            for (int x = 0; x < TILE_W; ++x) {
                point_t p = {x, y};
                rgb_t color = sample(image, (point_t){origin.x + x, origin.y + y});
                bool clear = color.r == 255 && color.g == 0 && color.b == 255;
                painted[tile_pixel(used_tiles + tile - 1, p)] = clear ? 0 : index_color(color, p);
                nonempty |= !clear;
            }
        if (nonempty) cliff_count = tile;
    }
    tile_count = (used_tiles + cliff_count + columns - 1) / columns * columns;
    for (int tile = used_tiles + cliff_count; tile < tile_count; ++tile)
        for (int y = 0; y < TILE_H; ++y)
            memset(painted + tile_pixel(tile, (point_t){0, y}), 0, TILE_W);
    bottom = tile_count / columns * TILE_H - 1 + word(header + 6);
    header[10] = (uint8_t)bottom;
    header[11] = (uint8_t)(bottom >> 8);
    return cliff_count > 0;
}

static SDL_Surface *load_art(const char *path) {
    SDL_Surface *bmp = SDL_LoadBMP(path);
    if (!bmp) return NULL;
    SDL_Surface *rgb = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_RGB24, 0);
    SDL_FreeSurface(bmp);
    return rgb;
}

int main(int argc, char **argv) {
    if (argc != 7 || !strcmp(argv[1], argv[5]) || !strcmp(argv[2], argv[6])) {
        fprintf(stderr, "usage: rf_terrain BASE.pcx BASE.txt MATERIALS.bmp CLIFF_TILES.bmp OUTPUT.pcx OUTPUT.txt\n");
        return EXIT_FAILURE;
    }
    uint8_t header[128], colors[769];
    FILE *atlas = fopen(argv[1], "rb"), *table = fopen(argv[2], "r");
    art = load_art(argv[3]);
    SDL_Surface *cliff_art = load_art(argv[4]);
    bool ok = atlas && table && art && art->w >= 96 && art->h >= 64 &&
              art->w % 3 == 0 && art->h % 2 == 0 &&
              cliff_art &&
              read_atlas(atlas, header, colors) && read_table(table);
    if (atlas) fclose(atlas);
    static const char *names[] = {"sand", "silt", "gravel", "grass", "stone", "water"};
    for (int i = 0; ok && i < 6; ++i) ok = paint_material(names[i], (point_t){i % 3, i / 3});
    if (ok) {
        paint_details();
        ok = append_cliffs(cliff_art, header);
    }
    if (ok) {
        FILE *out = fopen(argv[5], "wb"), *metadata = fopen(argv[6], "w");
        ok = out && metadata && write_atlas(out, header, colors) && write_table(table, metadata);
        if (out && fclose(out)) ok = false;
        if (metadata && fclose(metadata)) ok = false;
    }
    if (table) fclose(table);
    SDL_FreeSurface(art);
    SDL_FreeSurface(cliff_art);
    free(original);
    free(painted);
    if (!ok) fprintf(stderr, "rf_terrain: could not produce %s from %s\n", argv[5], argv[1]);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
