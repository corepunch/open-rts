#include "t_local.h"
#include "engine.h"
#include "../../games/rustfront/info.h"
#include "../../games/rustfront/rustfront.h"

#include <stdlib.h>
#include <string.h>

#define CHECK(c) RTS_CHECK(c, "rustfront terrain", #c)

static const char *const BADLANDS = "games/rustfront/maps/badlands.txt";
static tileset_t tiles;
static uint32_t pixels[640 * 480];
enum { RIDGE_FIRST = 41, RIDGE_LAST = 220, RIDGE_VARIANTS = 3, RIDGE_PIECES = 4,
       TILE_W = 48, TILE_H = 32, RIDGE_W = 2 * TILE_W, RIDGE_H = 2 * TILE_H,
       CURVE_FIRST = 221, CURVE_COLS = 8, CURVE_ROWS = 5 };
static const ivec2_t sides[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

static int ridge_mask(int tile) {
    int first = RF_ForegroundTile(RIDGE_FIRST), last = RF_ForegroundTile(RIDGE_LAST);
    int i = tile - first;
    return tile >= first && tile <= last && i % RIDGE_PIECES == 0 ?
           1 + i / (RIDGE_VARIANTS * RIDGE_PIECES) : 0;
}

/* Every letter of the badlands map is a terrain: water, rocks and wrecks block, and keep
 * blocking when the structures' footprints are synced; every cell's tile is in the atlas. */
static int test_map(void) {
    P_FreeLevel(&level);
    P_InitThinkers();
    CHECK(G_DoLoadLevel(BADLANDS, &level));
    spritesheet_t fallback = {0};
    CHECK(W_LoadAssets(g_game_default_root, &level, NULL, &tiles, &fallback));
    CHECK(level.cell_terrain && level.render_transitions == RF_DrawTransitions);
    CHECK(level.tile_overlay_count == 1 && level.tile_overlays[0]);
    int seen[256] = {0}, water = RF_TerrainOfLetter('~'), rocks = RF_TerrainOfLetter('R');
    CHECK(water >= 0 && rocks >= 0 && RF_TerrainBlocks(water) && RF_TerrainBlocks(rocks));
    CHECK(!RF_TerrainBlocks(RF_TerrainOfLetter(',')) && RF_TerrainHoldsOre(RF_TerrainOfLetter('*')));
    CHECK(RF_TerrainOfLetter('?') < 0);
    int foreground = 0;
    for (int i = 0; i < level.width * level.height; ++i) {
        seen[level.cell_terrain[i]]++;
        CHECK(level.tile_ids[i] < tiles.count);
        CHECK(level.tile_overlays[0][i] < tiles.count);
        if (level.tile_overlays[0][i]) ++foreground;
        CHECK(level.blocked[i] == RF_CellBlocks(&level, i));
    }
    CHECK(foreground > 60);
    for (const char *l = "~:.#,^*Rx="; *l; ++l) CHECK(seen[RF_TerrainOfLetter(*l)] > 0);
    int blockers = 0, passable_art = 0, ridge_count = 0;
    for (int i = 0; i < level.width * level.height; ++i) {
        if (level.cell_solid[i]) {
            CHECK(level.blocked[i] && level.tile_overlays[0][i]);
            ++blockers;
        } else if (level.tile_overlays[0][i] && !level.blocked[i]) {
            ++passable_art;
        }
    }
    CHECK(blockers > 30 && passable_art > 0);
    for (int y = 0; y < level.height; ++y)
        for (int x = 0; x < level.width; ++x) {
            int i = L_Index(&level, x, y);
            int tile = level.tile_overlays[0][i];
            int mask = ridge_mask(tile);
            if (!mask) continue;
            int neighbours = 0, rock = 0;
            CHECK(L_Contains(&level, x + 1, y + 1));
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx) {
                    int piece = L_Index(&level, x + dx, y + dy);
                    CHECK(level.tile_overlays[0][piece] == level.tile_overlays[0][i] + 2 * dy + dx);
                    rock += !!level.cell_solid[piece];
                }
            for (int side = 0; side < 4; ++side) {
                int nx = x + 2 * sides[side].x, ny = y + 2 * sides[side].y;
                if (L_Contains(&level, nx, ny) &&
                    ridge_mask(level.tile_overlays[0][L_Index(&level, nx, ny)]))
                    neighbours |= 1 << side;
            }
            CHECK(mask == neighbours && rock >= 2);
            ++ridge_count;
        }
    CHECK(ridge_count > 15);
    CHECK(level.tile_overlays[0][L_Index(&level, 17, 10)] == RF_ForegroundTile(450));
    CHECK(level.cell_solid[L_Index(&level, 17, 10)]);
    CHECK(!level.cell_solid[L_Index(&level, 20, 10)]);
    /* The open ground between the rock clusters connects both sides. */
    static int queue[64 * 64];
    static bool seen_cell[64 * 64];
    memset(seen_cell, 0, sizeof(seen_cell));
    int head = 0, tail = 0, start = L_Index(&level, 4, 15);
    queue[tail++] = start;
    seen_cell[start] = true;
    while (head < tail) {
        int c = queue[head++], cx = c % level.width, cy = c / level.width;
        static const int8_t step[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4; ++k) {
            int nx = cx + step[k][0], ny = cy + step[k][1];
            if (!L_Contains(&level, nx, ny)) continue;
            int n = L_Index(&level, nx, ny);
            if (seen_cell[n] || level.blocked[n]) continue;
            seen_cell[n] = true;
            queue[tail++] = n;
        }
    }
    CHECK(seen_cell[L_Index(&level, 55, 40)] && seen_cell[L_Index(&level, 20, 15)]);
    CHECK(P_LoadThings(BADLANDS) > 0);
    RF_SyncBlocking(&level);
    for (int i = 0; i < level.width * level.height; ++i)
        if (RF_CellBlocks(&level, i)) CHECK(level.blocked[i]);
    P_FreeLevel(&level);
    puts("PASS: every badlands letter is a terrain; foreground artwork and obstacle flags are independent");
    return 0;
}

static uint8_t ridge_pixel(int first, int x, int y) {
    int tile = first + 2 * (y / TILE_H) + x / TILE_W;
    return tiles.indices[((size_t)tile * TILE_H + y % TILE_H) * TILE_W + x % TILE_W];
}

static int test_curve(void) {
    int first = RF_ForegroundTile(CURVE_FIRST);
    CHECK(first > 0 && first + CURVE_COLS * CURVE_ROWS <= tiles.count);
    int first_y = -1, last_y = -1;
    for (int col = 1; col < CURVE_COLS; ++col) {
        int joined_y = -1;
        for (int y = 0; y < CURVE_ROWS * TILE_H; ++y) {
            int left = first + y / TILE_H * CURVE_COLS + col - 1;
            size_t row = ((size_t)left * TILE_H + y % TILE_H) * TILE_W;
            if (tiles.indices[row + TILE_W - 1] && tiles.indices[row + TILE_W * TILE_H]) {
                joined_y = y;
                break;
            }
        }
        CHECK(joined_y >= 0);
        if (first_y < 0) first_y = joined_y;
        last_y = joined_y;
    }
    CHECK(last_y - first_y > 2 * TILE_H);
    puts("PASS: curved ribbon crosses seven tile joins and bends over two rows");
    return 0;
}

static int test_rock_stamp(void) {
    uint16_t overlay[16] = {0};
    uint8_t solid[16] = {0};
    level_t map = {.width = 4, .height = 4, .tile_overlays = {overlay}, .cell_solid = solid};
    CHECK(!RF_PlaceRock(&map, "arc-south", (ivec2_t){1, 0}));
    CHECK(!RF_PlaceRock(&map, "arc-east", (ivec2_t){-1, 0}));
    CHECK(!RF_PlaceRock(&map, "unknown-rock", (ivec2_t){0, 0}));
    for (int i = 0; i < 16; ++i) CHECK(!overlay[i] && !solid[i]);
    overlay[2] = RF_ForegroundTile(1);
    solid[2] = 1;
    CHECK(RF_PlaceRock(&map, "arc-south", (ivec2_t){0, 0}));
    CHECK(overlay[0] == RF_ForegroundTile(466) && solid[0]);
    CHECK(overlay[1] == RF_ForegroundTile(467) && !solid[1]);
    CHECK(overlay[2] == RF_ForegroundTile(1) && solid[2]);
    CHECK(overlay[3] == RF_ForegroundTile(469) && !solid[3]);
    const uint8_t *empty = tiles.indices + (size_t)RF_ForegroundTile(468) * TILE_W * TILE_H;
    for (int i = 0; i < TILE_W * TILE_H; ++i) CHECK(!empty[i]);
    puts("PASS: named rock stamp stamps the footprint and leaves empty slots untouched");
    return 0;
}

static int test_ridge_joins(void) {
    int ew = RF_ForegroundTile(RIDGE_FIRST + (10 - 1) * RIDGE_VARIANTS * RIDGE_PIECES);
    int ns = RF_ForegroundTile(RIDGE_FIRST + (5 - 1) * RIDGE_VARIANTS * RIDGE_PIECES);
    CHECK(ew > 0 && ns > 0 && ew + RIDGE_PIECES <= tiles.count && ns + RIDGE_PIECES <= tiles.count);
    int width = 0;
    for (int y = 0; y < RIDGE_H; ++y) width += ridge_pixel(ew, 0, y) != 0;
    CHECK(width > TILE_H && ridge_pixel(ns, RIDGE_W / 2, 0));
    for (int id = RIDGE_FIRST; id <= RIDGE_LAST; id += RIDGE_PIECES) {
        int tile = RF_ForegroundTile(id);
        CHECK(tile > 0 && tile + RIDGE_PIECES <= tiles.count);
        int mask = ridge_mask(tile);
        for (int x = 0; x < RIDGE_W; ++x) {
            uint8_t edge = ridge_pixel(ns, x, 0);
            CHECK(ridge_pixel(tile, x, 0) == ((mask & 1) ? edge : 0));
            CHECK(ridge_pixel(tile, x, RIDGE_H - 1) == ((mask & 4) ? edge : 0));
        }
        for (int y = 0; y < RIDGE_H; ++y) {
            uint8_t edge = ridge_pixel(ew, 0, y);
            CHECK(ridge_pixel(tile, 0, y) == ((mask & 8) ? edge : 0));
            CHECK(ridge_pixel(tile, RIDGE_W - 1, y) == ((mask & 2) ? edge : 0));
        }
    }
    puts("PASS: all ridge straights, corners and ends share exact indexed joins");
    return 0;
}

/* The same foreground tile can be placed over blocking or walkable ground. */
static int draw_cliff(bool cliff) {
    P_FreeLevel(&level);
    level.width = 3;
    level.height = 4;
    level.tile_ids = calloc(12, sizeof(*level.tile_ids));
    level.blocked = calloc(12, 1);
    level.cell_terrain = calloc(12, 1);
    level.render_capabilities = MAP_RENDER_CAP_TERRAIN_TRANSITIONS;
    level.render_transitions = RF_DrawTransitions;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 3; ++x)
            RF_SetCellTerrain(&level, x, y, RF_TerrainOfLetter('.'));
    if (cliff) {
        level.tile_overlay_count = 1;
        level.tile_overlays[0] = calloc(12, sizeof(*level.tile_overlays[0]));
        level.cell_solid = calloc(12, 1);
        CHECK(level.tile_overlays[0] && level.cell_solid);
        int tile = RF_ForegroundTile(1);
        CHECK(tile > 0 && tile < tiles.count);
        level.tile_overlays[0][1] = level.tile_overlays[0][4] = (uint16_t)tile;
        level.cell_solid[1] = 1;
    }
    app_t app = {.win = {640, 480}, .cell = {48, 32}, .running = true};
    V_BeginFrame(0xff000000u);
    R_DrawLevel(&app, &level, &tiles);
    V_ReadPixels(pixels, 640 * 4);
    return 0;
}

/* How many pixels of cell (cx, cy) differ from `before`. */
static int cell_changed(const uint32_t *before, int cx, int cy) {
    float sx, sy;
    app_t app = {.win = {640, 480}, .cell = {48, 32}};
    R_GridToScreen(&app, cx, cy, &sx, &sy);
    int n = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 48; ++x) n += before[((int)sy + y) * 640 + (int)sx + x] != pixels[((int)sy + y) * 640 + (int)sx + x];
    return n;
}

/* A tile is drawn the same way regardless of the obstacle flag. */
static int test_cliff(void) {
    static uint32_t flat[640 * 480];
    CHECK(draw_cliff(false) == 0);
    memcpy(flat, pixels, sizeof(flat));
    CHECK(!RF_CellBlocks(&level, 1));
    CHECK(draw_cliff(true) == 0);
    CHECK(RF_CellBlocks(&level, 1) && !RF_CellBlocks(&level, 4));
    CHECK(cell_changed(flat, 1, 0) > 0 && cell_changed(flat, 1, 1) > 0);
    CHECK(cell_changed(flat, 1, 3) == 0);
    P_FreeLevel(&level);
    puts("PASS: identical cliff art draws over both blocked and walkable cells");
    return 0;
}

/* A 3 x 3 field of water, with `sand` cells set to sand, drawn as the game draws it. */
static void draw_field(const ivec2_t *sand, int count) {
    P_FreeLevel(&level);
    level.width = level.height = 3;
    level.tile_ids = calloc(9, sizeof(*level.tile_ids));
    level.blocked = calloc(9, 1);
    level.cell_terrain = calloc(9, 1);
    level.render_capabilities = MAP_RENDER_CAP_TERRAIN_TRANSITIONS;
    level.render_transitions = RF_DrawTransitions;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) RF_SetCellTerrain(&level, x, y, RF_TerrainOfLetter('~'));
    for (int i = 0; i < count; ++i) RF_SetCellTerrain(&level, sand[i].x, sand[i].y, RF_TerrainOfLetter('.'));
    app_t app = {.win = {640, 480}, .cell = {48, 32}, .running = true};
    V_BeginFrame(0xff000000u);
    R_DrawLevel(&app, &level, &tiles);
    V_ReadPixels(pixels, 640 * 4);
}

/* How many pixels of the middle cell's quarter (qx, qy in 0..1) differ from `before`. */
static int changed(const uint32_t *before, int qx, int qy) {
    float sx, sy;
    app_t app = {.win = {640, 480}, .cell = {48, 32}};
    R_GridToScreen(&app, 1, 1, &sx, &sy);
    int n = 0;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 24; ++x) {
            int px = (int)sx + qx * 24 + x, py = (int)sy + qy * 16 + y;
            n += before[py * 640 + px] != pixels[py * 640 + px];
        }
    return n;
}

/* Sand spills onto the water beside it: an edge from the north reaches into the cell's top
 * half only, and a lone diagonal neighbour reaches only into its corner. */
static int test_transitions(void) {
    static uint32_t water[640 * 480];
    V_AllocScreen(640, 480);
    R_SetLevelPalette(&tiles);
    draw_field(NULL, 0);
    memcpy(water, pixels, sizeof(water));
    draw_field((ivec2_t[]){{1, 0}}, 1);                    /* sand to the north */
    CHECK(changed(water, 0, 0) > 20 && changed(water, 1, 0) > 20);
    CHECK(changed(water, 0, 1) == 0 && changed(water, 1, 1) == 0);
    draw_field((ivec2_t[]){{2, 0}}, 1);                    /* sand to the north-east only */
    CHECK(changed(water, 1, 0) > 5);
    CHECK(changed(water, 0, 0) == 0 && changed(water, 0, 1) == 0 && changed(water, 1, 1) == 0);
    /* Sand never takes a spill from the water below it. */
    draw_field((ivec2_t[]){{1, 1}}, 1);
    memcpy(water, pixels, sizeof(water));
    draw_field((ivec2_t[]){{1, 1}, {0, 0}, {1, 0}, {2, 0}}, 4);
    CHECK(changed(water, 0, 0) == 0 && changed(water, 1, 0) == 0);
    P_FreeLevel(&level);
    puts("PASS: sand spills over the edges and corners of water, never the other way");
    return 0;
}

int main(void) {
    RTS_RUN(test_map());
    RTS_RUN(test_ridge_joins());
    RTS_RUN(test_curve());
    RTS_RUN(test_rock_stamp());
    RTS_RUN(test_transitions());
    RTS_RUN(test_cliff());
    return 0;
}
