#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include <stdio.h>
#include <string.h>

#define CHECK(c) RTS_CHECK(c,"StarCraft creep art",#c)

static const char *const tilesets[] = {"badlands", "platform", "install", "ashworld", "jungle"};
static const struct { uint8_t mask, frame; } reference[] = {
    {2,7}, {8,16}, {16,5}, {64,1}, {255,37}, {170,20}, {3,18}, {6,12},
    {96,3}, {192,2}, {0xa5,0}
};

/* A single patch surrounded by bare terrain. Build the expected composite
 * from the GRP's own crop headers, independently of sprite pivots. */
static int pixels(const tileset_t *tiles, const blob_t *grp) {
    static sc_mission_t mission;
    sc_terrain_t terrain[12] = {0};
    uint16_t ids[12];
    for (int i = 0; i < 12; ++i) ids[i] = 32;
    mission.terrain = terrain;
    mission.rng = 12345;
    level.width = 3;
    level.height = 4;
    level.tile_ids = ids;
    level.mission = &mission;
    terrain[4].cv5 = SC_TERRAIN_CREEP;
    terrain[10].cv5 = SC_TERRAIN_CREEP; /* The bottom strip stays bare. */
    sc_init_creep_art(&level);
    int slot = sc_creep_tile(&level, 1, 1);
    CHECK(slot >= 16 && slot <= 28 && sc_creep_tile(&level, 1, 3) == -1);
    CHECK(sc_creep_tile(&level, -1, 1) == -1 && sc_creep_tile(&level, 0, 0) == -1);
    app_t app = {.win={96,96}, .cell={32,32}};
    V_AllocScreen(96,96);
    V_BeginFrame(0xff000000);
    R_DrawLevel(&app, &level, tiles);
    uint8_t full[96*96], clipped[96*96];
    CHECK(I_ReadScreen(full));
    CHECK(!mission.creep && mission.rng == 12345);
    const int frames[] = {0,7,0,16,0,5,0,1,0};
    for (int i = 0; i < 9; ++i) {
        const uint8_t *base = tiles->indices + 1024 * tiles->tile_lookup[i == 4 ? slot : 32];
        int frame = frames[i] - 1;
        const uint8_t *crop = frame >= 0 ? grp->bytes + 6 + frame * 8 : NULL;
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            uint8_t expected = base[y*32+x];
            if (crop && x >= crop[0] && x < crop[0]+crop[2] &&
                y >= crop[1] && y < crop[1]+crop[3]) {
                int offset = (y-crop[1])*crop[2] + x-crop[0];
                uint8_t color = tiles->transitions->images[frame].indices[offset];
                if (color) expected = color;
            }
            CHECK(full[(i/3*32+y)*96+i%3*32+x] == expected);
        }
    }
    /* The simulation state supersedes initial CV5 flags. Panning clips
     * the same pixels and cannot advance creep. */
    CHECK(sc_creep_at((ivec2_t){1,1}));
    terrain[4].cv5 = 0;
    uint32_t hash = sc_creep_hash(0);
    app.cam = (fvec2_t){-9,-11};
    V_BeginFrame(0xff000000);
    R_DrawLevel(&app, &level, tiles);
    CHECK(I_ReadScreen(clipped));
    for (int y = 0; y < 85; ++y) CHECK(!memcmp(clipped+y*96, full+(y+11)*96+9, 87));
    CHECK(sc_creep_hash(0) == hash && mission.rng == 12345);
    sc_creep_reset(&mission);
    CHECK(sc_creep_tile(&level, 1, 1) == -1);
    V_FreeScreen();
    level.tile_ids = NULL;
    level.mission = NULL;
    mission.terrain = NULL;
    return 0;
}

int main(void) {
    uint8_t frames[256], seen[38] = {0};
    sc_creep_frames(frames);
    for (int mask = 0; mask < 256; ++mask) {
        CHECK(frames[mask] <= 37);
        seen[frames[mask]] = 1;
    }
    for (int frame = 0; frame <= 37; ++frame) CHECK(seen[frame]);
    for (size_t i = 0; i < sizeof(reference) / sizeof(reference[0]); ++i)
        CHECK(frames[reference[i].mask] == reference[i].frame);

    for (size_t n = 0; n < sizeof(tilesets) / sizeof(tilesets[0]); ++n) {
        level_t map = {0};
        tileset_t tiles = {0};
        uint16_t tile = 16; /* CV5 group 1, slot 0. */
        map.width = map.height = 1;
        map.tile_ids = &tile;
        snprintf(map.tileset_name, sizeof(map.tileset_name), "%s", tilesets[n]);
        CHECK(sc_load_tiles("data/STARCRAFT", &map, &tiles));
        CHECK(tiles.transitions != NULL);
        spritesheet_t *sheet = tiles.transitions;
        CHECK(sheet->numimages == 37);
        CHECK(sheet->frame_size.w == 32 && sheet->frame_size.h == 32);
        char path[64];
        blob_t grp = {0};
        snprintf(path, sizeof(path), "tileset/%s.grp", tilesets[n]);
        CHECK(sc_read("data/STARCRAFT", path, &grp));
        CHECK(grp.size >= 6 + 37 * 8 && read_u16_le(grp.bytes) == 37);
        for (int frame = 0; frame < 37; ++frame) {
            const uint8_t *header = grp.bytes + 6 + frame * 8;
            CHECK(sheet->images[frame].indices != NULL);
            CHECK(sheet->cells[frame].bounds.w == header[2]);
            CHECK(sheet->cells[frame].bounds.h == header[3]);
            CHECK(sheet->cells[frame].ground_point.x == 16 - header[0]);
            CHECK(sheet->cells[frame].ground_point.y == 16 - header[1]);
        }
        CHECK(!pixels(&tiles, &grp));
        W_FreeFile(&grp);
        CHECK(tiles.tile_lookup_count >= 29);
        for (int slot = 0; slot <= 12; ++slot)
            CHECK(tiles.tile_lookup[16 + slot] >= 0 && tiles.tile_lookup[16 + slot] < tiles.count);
        R_FreeTileset(&tiles);
    }
    puts("PASS: native creep transition art loads for all five tilesets; all masks map to covered frame set");
    return 0;
}
