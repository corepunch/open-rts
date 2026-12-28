#include "sc_local.h"

static uint8_t edge_frames[256];

enum {
    CREEP_SE = 1u << 0,
    CREEP_S  = 1u << 1,
    CREEP_SW = 1u << 2,
    CREEP_E  = 1u << 3,
    CREEP_W  = 1u << 4,
    CREEP_NE = 1u << 5,
    CREEP_N  = 1u << 6,
    CREEP_NW = 1u << 7,
};

static uint8_t creep_key(uint8_t neighbors) {
    uint8_t key = 0;
    if (neighbors & CREEP_S) key |= 0x10;
    if (neighbors & CREEP_E) key |= 0x24;
    if (neighbors & CREEP_W) key |= 0x09;
    if (neighbors & CREEP_N) key |= 0x02;
    if ((neighbors & (CREEP_N | CREEP_NW)) == (CREEP_N | CREEP_NW)) key |= 0x01;
    if ((neighbors & (CREEP_N | CREEP_NE)) == (CREEP_N | CREEP_NE)) key |= 0x04;
    if ((neighbors & (CREEP_S | CREEP_SE)) == (CREEP_S | CREEP_SE)) key |= 0x20;
    if ((neighbors & (CREEP_S | CREEP_SW)) == (CREEP_S | CREEP_SW)) key |= 0x08;
    if ((key & 0x21) == 0x21 || (key & 0x0c) == 0x0c) key |= 0x40;
    return key;
}

/* OpenBW ui/ui.h stores the distinct edge keys in ascending GRP order.
 * Rank zero is the blank mask, with no picture in the sheet. */
void sc_creep_frames(uint8_t frames[256]) {
    uint8_t rank[128] = {0}, next = 0;
    for (int mask = 0; mask < 256; ++mask) rank[creep_key(mask)] = 1;
    for (int key = 0; key < 128; ++key) if (rank[key]) rank[key] = next++;
    for (int mask = 0; mask < 256; ++mask) frames[mask] = rank[creep_key(mask)];
}

static unsigned art_random(uint32_t *state) {
    *state = *state * 22695477u + 1;
    return (*state >> 16) & 0x7fff;
}

int sc_creep_tile(const level_t *map, int x, int y) {
    const sc_mission_t *m = map->mission;
    if (!m || !m->terrain || !sc_visible_creep(map, x, y)) return -1;
    return 16 + m->terrain[L_Index(map, x, y)].creep_variant;
}

static void draw_creep(app_t *app, const level_t *map, const tileset_t *tiles,
                       int x, int y, int dx, int dy) {
    (void)app;
    if (!map->mission || !tiles->transitions) return;
    int tile = sc_creep_tile(map, x, y);
    if (tile >= 0) {
        const uint8_t *pixels = tiles->indices + (size_t)tiles->tile_lookup[tile] * 1024;
        irect_t dst = {dx, dy, 32, 32};
        R_DrawIndexed(pixels, (isize2_t){32,32}, tiles->palette, NULL, NULL, &dst, V_OPAQUE);
        return;
    }
    static const ivec2_t dirs[] = {
        {1,1}, {0,1}, {-1,1}, {1,0}, {-1,0}, {1,-1}, {0,-1}, {-1,-1}
    };
    unsigned mask = 0;
    for (int i = 0; i < 8; ++i)
        if (sc_visible_creep(map, x + dirs[i].x, y + dirs[i].y)) mask |= 1u << i;
    int frame = edge_frames[mask] - 1;
    if (frame < 0) return;
    const spritecell_t *cell = &tiles->transitions->cells[frame];
    irect_t dst = {dx + 16 - cell->ground_point.x, dy + 16 - cell->ground_point.y,
                   cell->rect.w, cell->rect.h};
    R_DrawSprite(tiles->transitions, frame, -1, NULL, &dst, 0, 16);
}

void sc_init_creep_art(level_t *map) {
    sc_mission_t *m = map->mission;
    sc_creep_frames(edge_frames);
    /* Seed the independent display sequence from the map so reloading or
     * moving the camera never changes the art or consumes simulation RNG. */
    size_t cells = (size_t)map->width * map->height;
    uint32_t seed = 2166136261u;
    for (size_t i = 0; i < cells; ++i) seed = G_HashValue(seed, map->tile_ids[i]);
    for (size_t i = 0; i < cells; ++i) {
        bool rare = art_random(&seed) % 100 < 4;
        m->terrain[i].creep_variant = rare ? 6 + art_random(&seed) % 7 : art_random(&seed) % 6;
    }
    map->render_capabilities |= MAP_RENDER_CAP_TERRAIN_TRANSITIONS;
    map->render_transitions = draw_creep;
}
