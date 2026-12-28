#define _DEFAULT_SOURCE
#include "kknd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One marker for each oil patch, in CPLC order. The stock lives on the
 * vent so loading a save immediately restores the marker's visibility. */
static bool add_fixed_site_decorations(level_t *map) {
    if (!map->resource_vent_count) return true;
    map->decorations = calloc((size_t)map->resource_vent_count, sizeof(*map->decorations));
    if (!map->decorations) return false;
    map->decoration_count = map->resource_vent_count;
    for (int i = 0; i < map->decoration_count; ++i) {
        const resourcevent_t *vent = &map->resource_vents[i];
        map->decorations[i] = (mapdecoration_t){
            .cell = vent->cell, .footprint = vent->footprint, .center_anchor = true,
            .resource_site = i + 1, .sprite_name = "51",
        };
    }
    return true;
}

static bool decode_mapd(const uint8_t *segment, size_t size, uint32_t mapd_offset,
                         level_t *out, KkndMapData *native) {
    if (!range_ok(size, mapd_offset, 12)) return false;
    uint32_t layers = read_u32_le(segment + mapd_offset);
    if (!layers || layers > MAX_LAYERS ||
        !range_ok(size, mapd_offset + 4, (size_t)layers * 4 + 4)) return false;
    const uint8_t *offsets = segment + mapd_offset + 4;
    uint32_t colors = read_u32_le(offsets + layers * 4);
    uint32_t palette_offset = mapd_offset + 8 + layers * 4;
    if (!colors || colors > 256 || !range_ok(size, palette_offset, (size_t)colors * 4)) return false;
    for (uint32_t i = 0; i < colors; ++i) {
        const uint8_t *color = segment + palette_offset + i * 4;
        native->palette[i] = 0xff000000u | ((uint32_t)color[0] << 16) |
                              ((uint32_t)color[1] << 8) | color[2];
    }
    native->palette[0] = 0xff000000u;
    for (uint32_t layer = 0; layer < layers; ++layer) {
        uint32_t offset = read_u32_le(offsets + layer * 4);
        if (!range_ok(size, offset, 20) || memcmp(segment + offset, "LRCS", 4) != 0) return false;
        isize2_t tile = { read_i32_le(segment + offset + 4), read_i32_le(segment + offset + 8) };
        isize2_t grid = { read_i32_le(segment + offset + 12), read_i32_le(segment + offset + 16) };
        if (tile.w != 32 || tile.h != 32 || grid.w <= 0 || grid.h <= 0 ||
            grid.w > 512 || grid.h > 512) return false;
        size_t cells = (size_t)grid.w * grid.h;
        if (!range_ok(size, offset + 20, cells * 4)) return false;
        if (layer == 0) {
            if (cells * layers + 1 > UINT16_MAX) return false;
            out->width = grid.w;
            out->height = grid.h;
            out->tile_ids = calloc(cells, sizeof(*out->tile_ids));
            out->blocked = calloc(cells, sizeof(*out->blocked));
            native->tile_count = (int)(cells * layers + 1);
            native->indices = calloc((size_t)native->tile_count * 32u * 32u, 1);
            if (!out->tile_ids || !out->blocked || !native->indices) return false;
        } else {
            /* MUTE_07 stores a 50x42 map with a 52x42 overlay. Only the
             * source rows are padded. Never discard an authored tile. */
            if (grid.w < out->width || grid.h != out->height) return false;
            if (grid.w > out->width) {
                for (int y = 0; y < grid.h; ++y)
                    for (int x = out->width; x < grid.w; ++x)
                        if (read_u32_le(segment + offset + 20 + ((size_t)y * grid.w + x) * 4)) return false;
                cells = (size_t)out->width * out->height;
            }
            out->tile_overlays[layer - 1] = calloc(cells, sizeof(*out->tile_overlays[layer - 1]));
            if (!out->tile_overlays[layer - 1]) return false;
            out->tile_overlay_count++;
        }
        for (size_t cell = 0; cell < cells; ++cell) {
            int frame = layer == 0 ? (int)cell : (int)(cells * layer + 1 + cell);
            if (layer == 0) out->tile_ids[cell] = (uint16_t)frame;
            size_t index = cell;
            if (grid.w != out->width) index += cell / out->width * (grid.w - out->width);
            uint32_t source = read_u32_le(segment + offset + 20 + index * 4);
            if (!source) continue;
            if (!range_ok(size, source, 4 + 32 * 32)) return false;
            const uint8_t *src = segment + source + 4;
            uint8_t *frame_px = native->indices + (size_t)frame * 32u * 32u;
            memcpy(frame_px, src, 32u * 32u);
            if (layer) {
                bool visible = false;
                for (int i = 0; i < 32 * 32; ++i)
                    if (frame_px[i]) { visible = true; break; }
                if (visible) out->tile_overlays[layer - 1][cell] = (uint16_t)frame;
            }
        }
    }
    return true;
}

bool load_kknd_map(const char *map_path, level_t *out) {
    memset(out, 0, sizeof(*out));
    size_t size;
    lumpnum_t member = KK_LevelLump(map_path, "MAPD", 0, &size);
    if (member < 0) return false;
    KkndMapData *native = calloc(1, sizeof(*native));
    out->native_data = native;
    out->destroy_native_data = map_data_destroy;
    bool ok = native && decode_mapd(W_CacheLumpParent(member), size,
                                   (uint32_t)W_LumpOffset(member), out, native);
    if (ok) ok = load_kknd_map_vents(map_path, out) && add_fixed_site_decorations(out);
    if (!ok) {
        fprintf(stderr, "%s has an invalid or unsupported KKnD MAPD asset\n", map_path);
        P_FreeLevel(out);
        return false;
    }
    /* Bridges and cliff faces compose in the world-object pass. */
    out->render_capabilities = MAP_RENDER_CAP_ZERO_TILE_EMPTY |
                               MAP_RENDER_CAP_DEPTH_SORTED_TILE_LAYERS;
    const char *name = M_FileName(map_path);
    snprintf(out->tileset_name, sizeof(out->tileset_name), "%.*s MAPD", (int)strcspn(name, "."), name);
    return true;
}
