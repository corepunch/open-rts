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
 * Relief (tools/rf_relief). The map gives each cell a level; a grid corner takes the lowest
 * level of the cells around it, and a cell whose corners differ is a cliff (or a ramp where
 * the map marks one) whose shape is its high corners. Such a cell shows the low ground's tile,
 * its own terrain through the shape's top mask, and the rock: piece k of a cliff hangs over
 * the cell k rows south of it, drawn last so the nearer rock covers the farther. Spills only
 * pass between cells on one level. Ground paint is sampled in world pixels,
 * across tile boundaries. The relief atlas supplies the finished rock and track. */

#define RF_MAX_TERRAINS 32

typedef struct {
    char name[16];
    char letter;
    int layer, base, variants, period, edges, corners, blend, tops;
    bool blocked, ore, solid;
} rfterrain_t;

static rfterrain_t terrains[RF_MAX_TERRAINS];
static int terrain_count, default_terrain = -1;
static int by_layer[RF_MAX_TERRAINS]; /* terrains that spill, lowest layer first */
static int spill_count;

/* relief tiles: pieces for the cliff cell and the two cells south of it, -1 where empty */
#define RF_MAX_RELIEF_VARIANTS 8
#define RF_CLIFF_SHAPES 14
enum { RF_FLAT, RF_CLIFF, RF_RAMP };
static int relief_variants, relief_height;
static int16_t cliff_pieces[16][RF_MAX_RELIEF_VARIANTS][3];
static int16_t ramp_pieces[4][4][3];
static const uint8_t ramp_shapes[4] = {9, 3, 6, 12}; /* high side N, E, S, W */

typedef struct {
    uint8_t level, low_level, kind, shape, variant, dir, sides, ramp;
    uint8_t low; /* the low ground's terrain under a cliff or ramp */
} rfcell_t;
static rfcell_t *relief;
static int relief_w, relief_h;

static int find_name(const char *name) {
    for (int i = 0; i < terrain_count; ++i)
        if (!strcmp(terrains[i].name, name)) return i;
    return -1;
}

static bool parse(char *text, const char *path) {
    char blends[RF_MAX_TERRAINS][16] = {{0}};
    char fallback[16] = "";
    terrain_count = spill_count = 0;
    default_terrain = -1;
    relief_variants = relief_height = 0;
    memset(cliff_pieces, 0xff, sizeof(cliff_pieces));
    memset(ramp_pieces, 0xff, sizeof(ramp_pieces));
    int n = 0;
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        n++;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = '\0';
        if (!len || line[0] == '#') continue; /* whole-line comments: '#' is also a map letter */
        if (sscanf(line, "default %15s", fallback) == 1) continue;
        int a, b, k0, k1, k2;
        if (sscanf(line, "relief height=%d variants=%d", &a, &b) == 2) {
            relief_height = a;
            relief_variants = b < 1 ? 1 : b > RF_MAX_RELIEF_VARIANTS ? RF_MAX_RELIEF_VARIANTS : b;
            continue;
        }
        if (sscanf(line, "cliff %d %d %d %d %d", &a, &b, &k0, &k1, &k2) == 5) {
            if (a >= 1 && a <= RF_CLIFF_SHAPES && b >= 0 && b < RF_MAX_RELIEF_VARIANTS) {
                cliff_pieces[a][b][0] = (int16_t)k0;
                cliff_pieces[a][b][1] = (int16_t)k1;
                cliff_pieces[a][b][2] = (int16_t)k2;
            }
            continue;
        }
        if (sscanf(line, "ramp %d %d %d %d %d", &a, &b, &k0, &k1, &k2) == 5) {
            if (a >= 0 && a < 4 && b >= 0 && b < 4) {
                ramp_pieces[a][b][0] = (int16_t)k0;
                ramp_pieces[a][b][1] = (int16_t)k1;
                ramp_pieces[a][b][2] = (int16_t)k2;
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
        t->edges = t->corners = t->blend = t->tops = -1;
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
            else if (sscanf(word, "tops=%d", &v) == 1) t->tops = v;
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

static const rfcell_t *relief_at(const level_t *map, int x, int y) {
    if (!relief || relief_w != map->width || relief_h != map->height || !L_Contains(map, x, y)) return NULL;
    return &relief[L_Index(map, x, y)];
}

void RF_SetCellTerrain(level_t *map, int x, int y, int terrain) {
    if (!L_Contains(map, x, y) || terrain < 0 || terrain >= terrain_count) return;
    int i = L_Index(map, x, y);
    if (map->cell_terrain) map->cell_terrain[i] = (uint8_t)terrain;
    const rfcell_t *r = relief_at(map, x, y);
    /* A cliff or ramp shows its low ground's tile; its own terrain is drawn through a mask. */
    map->tile_ids[i] = RF_TerrainTile(r && r->kind != RF_FLAT ? r->low : terrain, x, y);
}

/* ── relief ─────────────────────────────────────────────────────────────── */

bool RF_BeginRelief(level_t *map) {
    size_t cells = (size_t)map->width * map->height;
    free(relief);
    relief = calloc(cells, sizeof(*relief));
    relief_w = relief ? map->width : 0;
    relief_h = relief ? map->height : 0;
    if (!relief) return false;
    uint16_t *foreground = calloc(cells, sizeof(*foreground));
    if (!foreground) {
        free(relief);
        relief = NULL;
        relief_w = relief_h = 0;
        return false;
    }
    free(map->tile_overlays[0]);
    map->tile_overlays[0] = foreground;
    map->tile_overlay_count = 1;
    return true;
}

void RF_SetCellLevel(const level_t *map, int x, int y, int level, bool ramp) {
    rfcell_t *r = (rfcell_t *)relief_at(map, x, y);
    if (!r) return;
    r->level = (uint8_t)(level < 0 ? 0 : level > 9 ? 9 : level);
    r->ramp = ramp;
}

int RF_CellLevel(const level_t *map, int x, int y) {
    const rfcell_t *r = relief_at(map, x, y);
    return r ? r->level : 0;
}

int RF_CellRelief(const level_t *map, int x, int y) {
    const rfcell_t *r = relief_at(map, x, y);
    return !r ? RF_RELIEF_FLAT : r->kind == RF_CLIFF ? RF_RELIEF_CLIFF : r->kind == RF_RAMP ? RF_RELIEF_RAMP : RF_RELIEF_FLAT;
}

bool RF_CellBlocks(const level_t *map, int i) {
    if (relief && relief_w == map->width && relief_h == map->height && relief[i].kind == RF_CLIFF) return true;
    return map->cell_terrain && RF_TerrainBlocks(map->cell_terrain[i]);
}

/* The lowest level of the cells that meet at grid corner (cx, cy). */
static int corner_level(const level_t *map, int cx, int cy) {
    int low = 255;
    for (int y = cy - 1; y <= cy; ++y)
        for (int x = cx - 1; x <= cx; ++x)
            if (L_Contains(map, x, y) && relief[L_Index(map, x, y)].level < low) low = relief[L_Index(map, x, y)].level;
    return low;
}

static uint32_t cell_hash(int x, int y) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
    return h ^ (h >> 13);
}

/* Shapes every cell from the levels RF_SetCellLevel gave: a ramp stands at the level of its
 * highest plain neighbour, a cell with uneven corners is a cliff or a ramp, and a cliff takes
 * the lowest-layer terrain of its low neighbours for the ground under its rock, which the
 * others then spill over as they would on a flat cell. */
void RF_BuildRelief(level_t *map) {
    if (!relief || relief_w != map->width || relief_h != map->height) return;
    static const int8_t side[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    for (int y = 0; y < map->height; ++y)
        for (int x = 0; x < map->width; ++x) {
            rfcell_t *r = &relief[L_Index(map, x, y)];
            if (!r->ramp) continue;
            int top = 0;
            for (int s = 0; s < 4; ++s) {
                int nx = x + side[s][0], ny = y + side[s][1];
                if (L_Contains(map, nx, ny) && !relief[L_Index(map, nx, ny)].ramp && relief[L_Index(map, nx, ny)].level > top)
                    top = relief[L_Index(map, nx, ny)].level;
            }
            r->level = (uint8_t)top;
        }
    int cw = map->width + 1;
    uint8_t *corners = malloc((size_t)cw * (map->height + 1));
    if (!corners) return;
    for (int cy = 0; cy <= map->height; ++cy)
        for (int cx = 0; cx < cw; ++cx) corners[cy * cw + cx] = (uint8_t)corner_level(map, cx, cy);
    for (int y = 0; y < map->height; ++y)
        for (int x = 0; x < map->width; ++x) {
            rfcell_t *r = &relief[L_Index(map, x, y)];
            int c[4] = {corners[y * cw + x + 1], corners[(y + 1) * cw + x + 1],
                        corners[(y + 1) * cw + x], corners[y * cw + x]}; /* NE SE SW NW */
            int lo = c[0], hi = c[0];
            for (int k = 1; k < 4; ++k) {
                if (c[k] < lo) lo = c[k];
                if (c[k] > hi) hi = c[k];
            }
            r->kind = RF_FLAT;
            r->shape = r->sides = r->dir = 0;
            r->low_level = (uint8_t)lo;
            if (lo == hi) {
                r->level = (uint8_t)lo; /* a lone raised cell has no corner up: it stays low */
                continue;
            }
            r->level = (uint8_t)hi;
            for (int k = 0; k < 4; ++k)
                if (c[k] > lo) r->shape |= (uint8_t)(1 << k);
            r->kind = RF_CLIFF;
            r->variant = (uint8_t)(cell_hash(x, y) % (uint32_t)(relief_variants ? relief_variants : 1));
            if (r->ramp)
                for (int d = 0; d < 4; ++d)
                    if (ramp_shapes[d] == r->shape) { r->kind = RF_RAMP; r->dir = (uint8_t)d; }
        }
    free(corners);
    for (int y = 0; y < map->height; ++y)
        for (int x = 0; x < map->width; ++x) {
            rfcell_t *r = &relief[L_Index(map, x, y)];
            if (r->kind == RF_RAMP) { /* rock flanks where a cliff runs on beside the ramp */
                int a = r->dir & 1 ? 0 : 3, b = r->dir & 1 ? 2 : 1; /* N/S ramps: W, E; E/W: N, S */
                const rfcell_t *na = relief_at(map, x + side[a][0], y + side[a][1]);
                const rfcell_t *nb = relief_at(map, x + side[b][0], y + side[b][1]);
                r->sides = (uint8_t)((na && na->kind == RF_CLIFF) | ((nb && nb->kind == RF_CLIFF) << 1));
            }
            if (r->kind == RF_FLAT) continue;
            int best = -1; /* the lowest ground beside it: the others spill onto it */
            for (int ny = y - 1; ny <= y + 1; ++ny)
                for (int nx = x - 1; nx <= x + 1; ++nx) {
                    const rfcell_t *n = relief_at(map, nx, ny);
                    if (!n || n->kind != RF_FLAT || n->level != r->low_level) continue;
                    int t = map->cell_terrain[L_Index(map, nx, ny)];
                    if (t >= terrain_count) continue;
                    t = terrains[t].blend;
                    if (best < 0 || terrains[t].layer < terrains[best].layer) best = t;
                }
            r->low = (uint8_t)(best >= 0 ? best : default_terrain);
            RF_SetCellTerrain(map, x, y, map->cell_terrain[L_Index(map, x, y)]);
        }
}

/* The terrain a cell spills as (a model tile's ground) to a cell on `level`, or -1: off the
 * map, or on another level. A cliff shows its own terrain on its high side, its low ground's
 * on its low side. */
static int blend_at(const level_t *map, int x, int y, int level) {
    if (!L_Contains(map, x, y)) return -1;
    int t = map->cell_terrain[L_Index(map, x, y)];
    const rfcell_t *r = relief_at(map, x, y);
    if (r && r->level != level) {
        if (r->kind == RF_FLAT || r->low_level != level) return -1;
        t = r->low;
    }
    return t < terrain_count ? terrains[t].blend : -1;
}

/* The terrain whose tops= tiles show a plateau of `t`: its own, its ground's, or the default's. */
static int top_terrain(int t) {
    if (terrains[t].tops >= 0) return t;
    if (terrains[terrains[t].blend].tops >= 0) return terrains[t].blend;
    return terrains[default_terrain].tops >= 0 ? default_terrain : -1;
}

enum { TILE_PIXELS = RF_TILE_W * RF_TILE_H, PAINT_STEP = 4, SHADE_RANGE = 12 };

static const uint8_t *tile_pixels(const tileset_t *tileset, int tile) {
    return tile >= 0 && tile < tileset->count ? tileset->indices + (size_t)tile * TILE_PIXELS : NULL;
}

static void paint_mask(uint8_t pixels[TILE_PIXELS], const uint8_t *mask, const uint8_t *texture) {
    if (!mask) return;
    for (int i = 0; i < TILE_PIXELS; ++i)
        if (mask[i]) pixels[i] = texture ? texture[i] : mask[i];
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
                         int x, int y, int own, int level) {
    if (own >= terrain_count || terrains[own].solid) return;
    int layer = terrains[terrains[own].blend].layer;
    static const int8_t ring[8][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
    int around[8];
    bool higher = false;
    for (int i = 0; i < 8; ++i) {
        around[i] = blend_at(map, x + ring[i][0], y + ring[i][1], level);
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

static int relief_piece(const rfcell_t *r, int k) {
    if (r->kind == RF_CLIFF) return cliff_pieces[r->shape][r->variant][k];
    if (r->kind == RF_RAMP) return ramp_pieces[r->dir][r->sides][k];
    return -1;
}

/* Collapse overlapping stamp pieces once at load time. The renderer sees one
 * indexed foreground tile per cell, just as it does for Dark Colony's MAP. */
bool RF_BakeRelief(const level_t *map, tileset_t *tileset) {
    if (!map || !map->tile_overlays[0]) return true;
    uint16_t *foreground = map->tile_overlays[0];
    const int atlas_count = tileset->count;
    if (atlas_count > UINT16_MAX + 1) return false;
    int capacity = atlas_count;
    for (int y = 0; y < map->height; ++y)
        for (int x = 0; x < map->width; ++x) {
            int pieces[3], count = 0;
            for (int k = 2; k >= 0; --k) {
                const rfcell_t *r = relief_at(map, x, y - k);
                int tile = r ? relief_piece(r, k) : -1;
                if (tile > 0 && tile < atlas_count) pieces[count++] = tile;
            }
            int i = L_Index(map, x, y);
            foreground[i] = count ? (uint16_t)pieces[0] : 0;
            if (count < 2) continue;
            if (tileset->count > UINT16_MAX) return false;
            if (tileset->count == capacity) {
                capacity = SDL_min(capacity + 32, UINT16_MAX + 1);
                uint8_t *indices = realloc(tileset->indices, (size_t)capacity * TILE_PIXELS);
                if (!indices) return false;
                tileset->indices = indices;
            }
            int tile = tileset->count++;
            uint8_t *dst = tileset->indices + (size_t)tile * TILE_PIXELS;
            memcpy(dst, tile_pixels(tileset, pieces[0]), TILE_PIXELS);
            for (int p = 1; p < count; ++p) paint_mask(dst, tile_pixels(tileset, pieces[p]), NULL);
            foreground[i] = (uint16_t)tile;
        }
    return true;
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
    const rfcell_t *self = relief_at(map, x, y);
    bool solid = terrains[own].solid;
    if (self && self->kind != RF_FLAT) {
        solid = false;
        paint_spills(pixels, map, tileset, x, y, self->low, self->low_level);
        int t = top_terrain(own);
        int variants = relief_variants ? relief_variants : 1;
        int mask = self->kind == RF_CLIFF ? (self->shape - 1) * variants + self->variant :
                   RF_CLIFF_SHAPES * variants + self->dir * 4 + self->sides;
        if (t >= 0) paint_mask(pixels, tile_pixels(tileset, terrains[t].tops + mask),
                               tile_pixels(tileset, RF_TerrainTile(t, x, y)));
    } else {
        paint_spills(pixels, map, tileset, x, y, own, self ? self->level : 0);
    }
    if (!solid) {
        prepare_paint(tileset->palette);
        overpaint(pixels, (ivec2_t){x * RF_TILE_W, y * RF_TILE_H});
    }
    V_DrawBlock((ivec2_t){dx, dy}, pixels, (isize2_t){RF_TILE_W, RF_TILE_H}, RF_TILE_W, NULL, V_OPAQUE);
}
