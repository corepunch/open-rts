#define _DEFAULT_SOURCE
#include "engine.h"
#include "rustfront.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sprites.inc"

/* ── terrain ───────────────────────────────────────────────────────────────
 * assets/terrain.txt (written by art/pack8.py from art/terrain.txt) names every ground type:
 * its map letter, its layer, its tiles in assets/terrain.pcx, and whether it blocks, holds
 * ore or is a solid model tile. A cell shows one of its terrain's variants, picked by a hash
 * of its position, or for a terrain painted as a sheet of period x period cells, its slice of
 * the sheet (x mod period, y mod period); and then the transitions: every higher-layer terrain among its eight
 * neighbours spills over its edges, lowest layer first, as an edge tile (the sides that
 * terrain touches: N 1, E 2, S 4, W 8) and a corner tile (the diagonals it touches alone:
 * NE 1, SE 2, SW 4, NW 8). A model terrain with a blend= ground spills as that ground.
 *
 * Ground paint is sampled in world pixels across tile boundaries. */

#define RF_MAX_TERRAINS 32

typedef struct {
    char name[16];
    char letter;
    int layer, base, variants, period, edges, corners, blend;
    bool blocked, ore, solid;
} rfterrain_t;

static rfterrain_t terrains[RF_MAX_TERRAINS];
static int terrain_count, default_terrain = -1;
static int by_layer[RF_MAX_TERRAINS]; /* terrains that spill, lowest layer first */
static int spill_count;

static int foreground_first, foreground_count;
enum { RF_ROCK_LIMIT = 64, RF_ROCK_SIDE = 4 };
typedef struct {
    char name[24], mask[RF_ROCK_SIDE * RF_ROCK_SIDE + 1];
    int first;
    isize2_t size;
} rf_rock_t;
static rf_rock_t rocks[RF_ROCK_LIMIT];
static int rock_count;

static const rf_rock_t *find_rock(const char *name) {
    for (int i = 0; i < rock_count; ++i)
        if (!strcmp(rocks[i].name, name)) return &rocks[i];
    return NULL;
}

static bool parse_rock(const char *line) {
    if (rock_count == RF_ROCK_LIMIT) return false;
    rf_rock_t rock;
    char extra;
    if (sscanf(line, "template %23s %d %d %d %16s %c", rock.name, &rock.first,
               &rock.size.w, &rock.size.h, rock.mask, &extra) != 5 ||
        rock.size.w < 1 || rock.size.w > RF_ROCK_SIDE ||
        rock.size.h < 1 || rock.size.h > RF_ROCK_SIDE) return false;
    int cells = rock.size.w * rock.size.h;
    if (rock.first < 1 || rock.first > foreground_count - cells + 1 ||
        strlen(rock.mask) != (size_t)cells || strspn(rock.mask, ".+#") != (size_t)cells ||
        !strchr(rock.mask, '#') || find_rock(rock.name)) return false;
    rocks[rock_count++] = rock;
    return true;
}

static int find_name(const char *name) {
    for (int i = 0; i < terrain_count; ++i)
        if (!strcmp(terrains[i].name, name)) return i;
    return -1;
}

static bool parse(char *text, const char *path) {
    char blends[RF_MAX_TERRAINS][16] = {{0}};
    char fallback[16] = "";
    terrain_count = spill_count = rock_count = 0;
    default_terrain = -1;
    foreground_first = foreground_count = 0;
    int n = 0;
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        n++;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = '\0';
        if (!len || line[0] == '#') continue; /* whole-line comments: '#' is also a map letter */
        if (sscanf(line, "default %15s", fallback) == 1) continue;
        if (sscanf(line, "foreground %d %d", &foreground_first, &foreground_count) == 2) {
            if (foreground_first < 1 || foreground_count < 1 ||
                foreground_first > UINT16_MAX - foreground_count + 1) return false;
            continue;
        }
        if (!strncmp(line, "template ", 9)) {
            if (!parse_rock(line)) {
                fprintf(stderr, "rustfront: %s:%d: invalid rock template\n", path, n);
                return false;
            }
            continue;
        }
        if (strncmp(line, "terrain ", 8)) continue; /* "tiles N" and anything newer */
        if (terrain_count == RF_MAX_TERRAINS) {
            fprintf(stderr, "rustfront: %s has more than %d terrains\n", path, RF_MAX_TERRAINS);
            return false;
        }
        rfterrain_t *t = &terrains[terrain_count];
        memset(t, 0, sizeof(*t));
        t->edges = t->corners = t->blend = -1;
        t->variants = 1;
        char letter[2];
        int used = 0;
        if (sscanf(line, "terrain %15s %1s%n", t->name, letter, &used) != 2) {
            fprintf(stderr, "rustfront: %s:%d: bad terrain line\n", path, n);
            return false;
        }
        t->letter = letter[0];
        bool has_base = false;
        /* key=value words and flags after the letter */
        for (char *p = line + used; *p;) {
            while (*p == ' ' || *p == '\t') p++;
            if (!*p) break;
            char word[48];
            int wl = 0;
            while (p[wl] && p[wl] != ' ' && p[wl] != '\t') wl++;
            snprintf(word, sizeof(word), "%.*s", wl, p);
            p += wl;
            int v;
            if (sscanf(word, "layer=%d", &v) == 1) t->layer = v;
            else if (sscanf(word, "base=%d", &v) == 1) { t->base = v; has_base = true; }
            else if (sscanf(word, "variants=%d", &v) == 1 && v > 0) t->variants = v;
            else if (sscanf(word, "period=%d", &v) == 1 && v > 0) t->period = v;
            else if (sscanf(word, "edges=%d", &v) == 1) t->edges = v;
            else if (sscanf(word, "corners=%d", &v) == 1) t->corners = v;
            else if (!strncmp(word, "blend=", 6)) snprintf(blends[terrain_count], sizeof(blends[0]), "%s", word + 6);
            else if (!strcmp(word, "blocked")) t->blocked = true;
            else if (!strcmp(word, "ore")) t->ore = true;
            else if (!strcmp(word, "solid")) t->solid = true;
        }
        if (!has_base) {
            fprintf(stderr, "rustfront: %s:%d: terrain %s has no base tile\n", path, n, t->name);
            return false;
        }
        terrain_count++;
    }
    for (int i = 0; i < terrain_count; ++i) {
        terrains[i].blend = blends[i][0] ? find_name(blends[i]) : i;
        if (terrains[i].blend < 0) {
            fprintf(stderr, "rustfront: %s: %s blends as unknown terrain %s\n", path, terrains[i].name, blends[i]);
            return false;
        }
    }
    default_terrain = find_name(fallback);
    if (!terrain_count || default_terrain < 0) {
        fprintf(stderr, "rustfront: %s needs terrains and a 'default NAME' line\n", path);
        return false;
    }
    for (int i = 0; i < terrain_count; ++i)
        if (terrains[i].edges >= 0 && terrains[i].corners >= 0) by_layer[spill_count++] = i;
    for (int i = 1; i < spill_count; ++i)
        for (int j = i; j > 0 && terrains[by_layer[j]].layer < terrains[by_layer[j - 1]].layer; --j) {
            int k = by_layer[j];
            by_layer[j] = by_layer[j - 1];
            by_layer[j - 1] = k;
        }
    return true;
}

static bool load_from(const char *path) {
    blob_t file;
    if (!W_ReadFile(path, &file)) return false;
    char *text = malloc(file.size + 1);
    if (!text) { W_FreeFile(&file); return false; }
    memcpy(text, file.bytes, file.size);
    text[file.size] = '\0';
    W_FreeFile(&file);
    bool ok = parse(text, path);
    free(text);
    return ok;
}

/* The table beside a map's game: <root>/assets/terrain.txt for a map in <root>/maps/, else
 * the default root's. */
bool RF_LoadTerrain(const char *map_path) {
    /* The game root is the map's directory's parent (maps/x.txt), or one further up for a
     * campaign mission (maps/campaign/x.txt). */
    char path[1024], file[1100];
    snprintf(path, sizeof(path), "%s", map_path);
    for (int up = 0; up < 3; ++up) {
        char *slash = strrchr(path, '/');
        if (!slash) break;
        *slash = '\0';
        if (up == 0) continue;
        snprintf(file, sizeof(file), "%s/assets/terrain.txt", path);
        FILE *probe = fopen(file, "r");
        if (probe) {
            fclose(probe);
            if (load_from(file)) return true;
        }
    }
    snprintf(file, sizeof(file), "%s/assets/terrain.txt", g_game_default_root);
    if (load_from(file)) return true;
    fprintf(stderr, "rustfront: cannot load the terrain table for %s\n", map_path);
    return false;
}

int RF_TerrainOfLetter(char letter) {
    for (int i = 0; i < terrain_count; ++i)
        if (terrains[i].letter == letter) return i;
    return -1;
}

int RF_DefaultTerrain(void) { return default_terrain; }
bool RF_TerrainBlocks(int terrain) { return terrain >= 0 && terrain < terrain_count && terrains[terrain].blocked; }
bool RF_TerrainHoldsOre(int terrain) { return terrain >= 0 && terrain < terrain_count && terrains[terrain].ore; }

uint16_t RF_TerrainTile(int terrain, int x, int y) {
    if (terrain < 0 || terrain >= terrain_count) return 0;
    /* A sheet of period x period cells: each cell shows its own slice, so the sheet wraps. */
    int p = terrains[terrain].period;
    if (p > 1 && p * p <= terrains[terrain].variants)
        return (uint16_t)(terrains[terrain].base + (y % p) * p + x % p);
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
    h ^= h >> 13;
    return (uint16_t)(terrains[terrain].base + (int)(h % (uint32_t)terrains[terrain].variants));
}

void RF_SetCellTerrain(level_t *map, int x, int y, int terrain) {
    if (!L_Contains(map, x, y) || terrain < 0 || terrain >= terrain_count) return;
    int i = L_Index(map, x, y);
    if (map->cell_terrain) map->cell_terrain[i] = (uint8_t)terrain;
    map->tile_ids[i] = RF_TerrainTile(terrain, x, y);
}

int RF_ForegroundTile(int id) {
    return id == 0 ? 0 : id > 0 && id <= foreground_count ? foreground_first + id - 1 : -1;
}

bool RF_SetForeground(level_t *map, ivec2_t cell, int tile, bool blocked) {
    if (!map->tile_overlays[0]) {
        size_t cells = (size_t)map->width * map->height;
        map->tile_overlays[0] = calloc(cells, sizeof(*map->tile_overlays[0]));
        map->cell_solid = calloc(cells, 1);
        if (!map->tile_overlays[0] || !map->cell_solid) {
            free(map->tile_overlays[0]);
            free(map->cell_solid);
            map->tile_overlays[0] = NULL;
            map->cell_solid = NULL;
            return false;
        }
        map->tile_overlay_count = 1;
    }
    int i = L_Index(map, cell.x, cell.y);
    map->tile_overlays[0][i] = (uint16_t)tile;
    map->cell_solid[i] = blocked;
    return true;
}

bool RF_PlaceRock(level_t *map, const char *name, ivec2_t origin) {
    const rf_rock_t *rock = find_rock(name);
    if (!rock || !L_Contains(map, origin.x, origin.y) ||
        rock->size.w > map->width - origin.x || rock->size.h > map->height - origin.y)
        return false;
    for (int y = 0; y < rock->size.h; ++y)
        for (int x = 0; x < rock->size.w; ++x) {
            int i = y * rock->size.w + x;
            if (rock->mask[i] != '.' &&
                !RF_SetForeground(map, (ivec2_t){origin.x + x, origin.y + y},
                                  RF_ForegroundTile(rock->first + i), rock->mask[i] == '#'))
                return false;
        }
    return true;
}

bool RF_CellBlocks(const level_t *map, int i) {
    return (map->cell_solid && (map->cell_solid[i] & 1)) ||
           (map->cell_terrain && RF_TerrainBlocks(map->cell_terrain[i]));
}

enum { TILE_PIXELS = RF_TILE_W * RF_TILE_H, PAINT_STEP = 4, SHADE_RANGE = 12 };

static const uint8_t *tile_pixels(const tileset_t *tileset, int tile) {
    return tile >= 0 && tile < tileset->count ? tileset->indices + (size_t)tile * TILE_PIXELS : NULL;
}

/* Preserve the baked edge's shade where it differs from its original source. Sample the
 * interior from the world-aligned sheet so neighbouring spills carry the same texture. */
static void spill_mask(uint8_t pixels[TILE_PIXELS], const tileset_t *tileset, int tile, int terrain, int x, int y) {
    const uint8_t *mask = tile_pixels(tileset, tile);
    const uint8_t *old = tile_pixels(tileset, terrains[terrain].base);
    const uint8_t *texture = tile_pixels(tileset, RF_TerrainTile(terrain, x, y));
    if (!mask || !old || !texture) return;
    for (int i = 0; i < TILE_PIXELS; ++i)
        if (mask[i]) pixels[i] = mask[i] == old[i] ? texture[i] : mask[i];
}

/* Spills onto a cell showing terrain `own` on `level`. */
static void paint_spills(uint8_t pixels[TILE_PIXELS], const level_t *map, const tileset_t *tileset,
                         int x, int y, int own) {
    if (own >= terrain_count || terrains[own].solid) return;
    int layer = terrains[terrains[own].blend].layer;
    static const int8_t ring[8][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
    int around[8];
    bool higher = false;
    for (int i = 0; i < 8; ++i) {
        int nx = x + ring[i][0], ny = y + ring[i][1];
        int terrain = L_Contains(map, nx, ny) ? map->cell_terrain[L_Index(map, nx, ny)] : -1;
        around[i] = terrain >= 0 && terrain < terrain_count ? terrains[terrain].blend : -1;
        higher |= around[i] >= 0 && terrains[around[i]].layer > layer;
    }
    if (!higher) return;
    for (int s = 0; s < spill_count; ++s) {
        int t = by_layer[s];
        if (terrains[t].layer <= layer) continue;
        int edges = 0, corners = 0;
        for (int side = 0; side < 4; ++side) edges |= (around[side] == t) << side;
        /* A corner counts only where neither side beside it is the same terrain: the side's
         * edge already covers it. Corner c lies between sides c and c + 1. */
        for (int c = 0; c < 4; ++c)
            if (around[4 + c] == t && around[c] != t && around[(c + 1) & 3] != t) corners |= 1 << c;
        if (edges) spill_mask(pixels, tileset, terrains[t].edges + edges - 1, t, x, y);
        if (corners) spill_mask(pixels, tileset, terrains[t].corners + corners - 1, t, x, y);
    }
}

static int lerp(int a, int b, int t, int span) {
    return (a * (span - t) + b * t) / span;
}

static int noise_sample(int x, int y, unsigned seed) {
    uint32_t h = (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu ^ seed;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return (int)((h ^ (h >> 16)) & 255) - 128;
}

static int value_noise(int x, int y, isize2_t span, unsigned seed) {
    int u = x / span.w, v = y / span.h;
    int fx = x % span.w, fy = y % span.h;
    int a = lerp(noise_sample(u, v, seed), noise_sample(u + 1, v, seed), fx, span.w);
    int b = lerp(noise_sample(u, v + 1, seed), noise_sample(u + 1, v + 1, seed), fx, span.w);
    return lerp(a, b, fy, span.h);
}

static int channel(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

typedef struct { uint8_t second, weight; } paint_t;
static paint_t shade[2 * SHADE_RANGE + 1][256];

static void prepare_paint(const uint32_t palette[256]) {
    static uint32_t source[256];
    if (!memcmp(source, palette, sizeof(source))) return;
    memcpy(source, palette, sizeof(source));
    for (int step = -SHADE_RANGE; step <= SHADE_RANGE; ++step)
        for (int i = 1; i < 256; ++i) {
            uint32_t c = palette[i];
            int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
            int dr = channel(r + step * 3) - r;
            int dg = channel(g + step * 3) - g;
            int db = channel(b + step * 2) - b;
            int best = dr*dr + dg*dg + db*db;
            paint_t paint = {(uint8_t)i, 0};
            /* Keep the source as an anchor. Pick the palette color whose mix with that
             * anchor gets closest to the desired shade, avoiding hard palette contours. */
            for (int j = RF_TEAM_BASE + RF_TEAM_COUNT * RF_TEAM_SHADES; best && j < 256; ++j) {
                uint32_t q = palette[j];
                int qr = (int)((q >> 16) & 255) - r, qg = (int)((q >> 8) & 255) - g, qb = (int)(q & 255) - b;
                int len = qr*qr + qg*qg + qb*qb, toward = dr*qr + dg*qg + db*qb;
                /* Nearby shades keep the grain quiet even on small pale patches. */
                if (!len || len > 30 * 30 || toward <= 0) continue;
                int weight = toward < len ? toward * 255 / len : 255;
                int er = dr - qr * weight / 255, eg = dg - qg * weight / 255, eb = db - qb * weight / 255;
                int err = er*er + eg*eg + eb*eb;
                if (err < best) {
                    best = err;
                    paint.second = (uint8_t)j;
                    paint.weight = (uint8_t)weight;
                }
            }
            shade[step + SHADE_RANGE][i] = paint;
        }
}

static void overpaint(uint8_t pixels[TILE_PIXELS], ivec2_t origin) {
    int field[RF_TILE_H / PAINT_STEP + 1][RF_TILE_W / PAINT_STEP + 1];
    for (int v = 0; v <= RF_TILE_H / PAINT_STEP; ++v)
        for (int u = 0; u <= RF_TILE_W / PAINT_STEP; ++u) {
            int x = origin.x + u * PAINT_STEP, y = origin.y + v * PAINT_STEP;
            field[v][u] = value_noise(x, y, (isize2_t){256, 176}, 315) / 21 +
                          value_noise(x, y, (isize2_t){79, 45}, 237) / 32;
        }
    for (int y = 0; y < RF_TILE_H; ++y)
        for (int x = 0; x < RF_TILE_W; ++x) {
            int i = y * RF_TILE_W + x;
            if (!pixels[i]) continue;
            int u = x / PAINT_STEP, v = y / PAINT_STEP;
            int a = lerp(field[v][u], field[v][u + 1], x % PAINT_STEP, PAINT_STEP);
            int b = lerp(field[v + 1][u], field[v + 1][u + 1], x % PAINT_STEP, PAINT_STEP);
            int tone = lerp(a, b, y % PAINT_STEP, PAINT_STEP);
            paint_t paint = shade[tone + SHADE_RANGE][pixels[i]];
            if (paint.weight && noise_sample(origin.x + x, origin.y + y, 19) + 128 < paint.weight)
                pixels[i] = paint.second;
        }
}

void RF_DrawTransitions(app_t *app, const level_t *map, const tileset_t *tileset, int x, int y, int dx, int dy) {
    (void)app;
    if (!map->cell_terrain || !terrain_count || !tileset->indices ||
        tileset->tile_w != RF_TILE_W || tileset->tile_h != RF_TILE_H) return;
    int index = L_Index(map, x, y), own = map->cell_terrain[index];
    const uint8_t *base = tile_pixels(tileset, map->tile_ids[index]);
    if (!base || own >= terrain_count) return;
    uint8_t pixels[TILE_PIXELS];
    memcpy(pixels, base, sizeof(pixels));
    if (!terrains[own].solid) {
        paint_spills(pixels, map, tileset, x, y, own);
        prepare_paint(tileset->palette);
        overpaint(pixels, (ivec2_t){x * RF_TILE_W, y * RF_TILE_H});
    }
    V_DrawBlock((ivec2_t){dx, dy}, pixels, (isize2_t){RF_TILE_W, RF_TILE_H}, RF_TILE_W, NULL, V_OPAQUE);
}
