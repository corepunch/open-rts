#define _DEFAULT_SOURCE
#include "engine.h"
#include "info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Dune 2000 tileset (.r8) format, reverse-engineered from Bloxbase.r8:
 *   N frames × 1053 bytes each (N = file_size / 1053).
 *   Frame layout: 29-byte header + 32×32 = 1024 pixel bytes.
 *   Header bytes 26-27 carry width/height for variable-size sprite frames.
 *   Terrain tiles are always 32×32. */
#define D2K_R8_HEADER  29
#define D2K_TILE_W     32
#define D2K_TILE_H     32
#define D2K_TILE_PIX   (D2K_TILE_W * D2K_TILE_H)
#define D2K_FRAME_SIZE (D2K_R8_HEADER + D2K_TILE_PIX)  /* 1053 */

/* Dune 2000 .MAP format:
 *   uint16 width, uint16 height
 *   width × height uint32 tile cells (low 16 bits = frame index) */
#define D2K_MAP_HEADER 4

static bool load_d2k_palette(const char *root, uint32_t palette[256]) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/Data/Bin/PALETTE.BIN", root);
    blob_t blob;
    if (!W_ReadFile(path, &blob)) return false;
    if (blob.size < 768) { W_FreeFile(&blob); return false; }
    for (int i = 0; i < 256; ++i) {
        /* D2K uses a VGA 6-bit palette (0–63); scale to 8-bit by multiplying by 4. */
        uint8_t r = (uint8_t)(blob.bytes[i * 3]     * 4u);
        uint8_t g = (uint8_t)(blob.bytes[i * 3 + 1] * 4u);
        uint8_t b = (uint8_t)(blob.bytes[i * 3 + 2] * 4u);
        palette[i] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    }
    palette[0] = 0xff000000u;
    W_FreeFile(&blob);
    return true;
}

static bool load_d2k_tileset(const char *root, const uint32_t palette[256],
                              tileset_t *out) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/Data/Bloxbase.r8", root);
    blob_t blob;
    if (!W_ReadFile(path, &blob)) return false;

    int count = (int)(blob.size / D2K_FRAME_SIZE);
    if (count <= 0) { W_FreeFile(&blob); return false; }

    size_t total = (size_t)count * D2K_TILE_PIX;
    uint8_t *indices = malloc(total);
    if (!indices) { W_FreeFile(&blob); return false; }

    for (int i = 0; i < count; ++i) {
        const uint8_t *src = blob.bytes + (size_t)i * D2K_FRAME_SIZE + D2K_R8_HEADER;
        uint8_t *dst = indices + (size_t)i * D2K_TILE_PIX;
        memcpy(dst, src, D2K_TILE_PIX);
    }

    W_FreeFile(&blob);

    out->indices   = indices;
    out->count     = count;
    out->atlas_cols = 32;
    out->tile_w    = D2K_TILE_W;
    out->tile_h    = D2K_TILE_H;
    memcpy(out->palette, palette, sizeof(out->palette));
    return true;
}

bool D2K_LoadMap(const char *path, tileset_t *tileset, level_t *out) {
    memset(out, 0, sizeof(*out));
    blob_t blob;
    if (!W_ReadFile(path, &blob)) return false;

    if (blob.size < D2K_MAP_HEADER) { W_FreeFile(&blob); return false; }

    int width  = (int)read_u16_le(blob.bytes);
    int height = (int)read_u16_le(blob.bytes + 2);
    size_t cells = (size_t)width * height;

    if (width <= 0 || height <= 0 || width > 512 || height > 512 ||
        blob.size < D2K_MAP_HEADER + cells * 4) {
        W_FreeFile(&blob);
        return false;
    }

    out->tile_ids = calloc(cells, sizeof(*out->tile_ids));
    out->blocked  = calloc(cells, sizeof(*out->blocked));
    if (!out->tile_ids || !out->blocked) {
        free(out->tile_ids); free(out->blocked);
        W_FreeFile(&blob);
        return false;
    }

    const uint8_t *cells_ptr = blob.bytes + D2K_MAP_HEADER;
    int max_tile = tileset ? tileset->count - 1 : 0;
    for (size_t i = 0; i < cells; ++i) {
        uint32_t cell = read_u32_le(cells_ptr + i * 4);
        uint16_t tile = (uint16_t)(cell & 0xFFFFu);
        if (tileset && tile > (uint16_t)max_tile) tile = 0;
        out->tile_ids[i] = tile;
        out->blocked[i]  = 0;
    }

    out->width  = width;
    out->height = height;
    W_FreeFile(&blob);
    return true;
}

bool D2K_LoadAssets(const char *root, const level_t *map,
                    tileset_t *tileset, spritesheet_t *unit_sprite) {
    (void)map; (void)unit_sprite;
    uint32_t palette[256];
    if (!load_d2k_palette(root, palette)) return false;
    return load_d2k_tileset(root, palette, tileset);
}
