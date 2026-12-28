#define _DEFAULT_SOURCE
#include "kknd.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
static uint32_t read_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

bool range_ok(size_t size, uint32_t offset, size_t length) {
    return (size_t)offset <= size && length <= size - (size_t)offset;
}

void map_data_destroy(void *opaque) {
    KkndMapData *data = opaque;
    if (!data) return;
    free(data->indices);
    free(data);
}

bool open_lvl(const char *path, const uint8_t **segment, size_t *segment_size) {
    lumpview_t blob;
    if (!W_GameFileView(path, "LVL", &blob)) return false;
    if (blob.size < 12 || memcmp(blob.bytes, "DATA", 4) != 0) {
        fprintf(stderr, "%s is not a KKnD DATA/LVL container\n", path);
        return false;
    }
    size_t declared = read_u32_be(blob.bytes + 4);
    size_t available = blob.size - 8;
    if (declared == 0 || declared > available) declared = available;
    *segment = blob.bytes + 8;
    *segment_size = declared;
    return true;
}

static bool lvl_file_list(const uint8_t *segment, size_t size, const char type[4],
                               uint32_t *list_start, uint32_t *list_end) {
    if (size < 4) return false;
    uint32_t types = read_u32_le(segment);
    if (!range_ok(size, types, 8)) return false;
    for (uint32_t pos = types; range_ok(size, pos, 16); pos += 8) {
        uint32_t list = read_u32_le(segment + pos + 4);
        if (list == 0) break;
        uint32_t next = read_u32_le(segment + pos + 12);
        if (memcmp(segment + pos, type, 4) == 0) {
            if (next == 0) next = types;
            if (list > next || !range_ok(size, list, (size_t)next - list)) return false;
            *list_start = list;
            *list_end = next;
            return true;
        }
    }
    return false;
}

bool lvl_asset(const uint8_t *segment, size_t size, const char type[4],
                    int index, uint32_t *asset_offset) {
    uint32_t start = 0, end = 0;
    if (index < 0 || !lvl_file_list(segment, size, type, &start, &end)) return false;
    size_t slot = (size_t)start + (size_t)index * 4;
    if (!range_ok(size, (uint32_t)slot, 4) || slot >= end) return false;
    uint32_t offset = read_u32_le(segment + slot);
    if (offset == 0 || offset >= size) return false;
    *asset_offset = offset;
    return true;
}

/* LVL directory entries give offsets, not lengths. The decoder may follow
 * references anywhere in the declared DATA segment, including before the
 * member. Keep its origin and bound the readable tail by the segment end. */
lumpnum_t KK_LevelLump(const char *path, const char *type, int index, size_t *segment_size) {
    const uint8_t *segment;
    uint32_t offset;
    if (!open_lvl(path, &segment, segment_size) ||
        !lvl_asset(segment, *segment_size, type, index, &offset)) return -1;
    return W_AddLumpFile(M_va("%s|%.4s:%d", path, type, index), path, W_SOURCE_GAME,
                         type, (size_t)offset + 8, *segment_size - offset, 8);
}

/* The oil handler is distinct from the multiplayer start markers, even
 * though both carry the UNIT_DUMMY name. Coordinates are 24.8 pixels. */
static bool add_oil_patch(level_t *map, const uint8_t *record, size_t *capacity) {
    ivec2_t centre = {(int)(read_u32_le(record + 4) >> 13),
                      (int)(read_u32_le(record + 8) >> 13)};
    if (!L_Contains(map, centre.x, centre.y)) return false;
    if ((size_t)map->resource_vent_count == *capacity) {
        size_t next = *capacity ? *capacity * 2 : 16;
        if (next > INT_MAX || next > SIZE_MAX / sizeof(resourcevent_t)) return false;
        resourcevent_t *sites = realloc(map->resource_vents, next * sizeof(*sites));
        if (!sites) return false;
        map->resource_vents = sites;
        *capacity = next;
    }
    map->resource_vents[map->resource_vent_count++] = (resourcevent_t){
        .cell = {centre.x - 1, centre.y - 1}, .attachment = fixed2_cell_center(centre),
        .footprint = {3, 3}, .amount = read_u16_le(record + 60) * 500,
        .rate = KK_DRILLRIG_RATE, .fixed_site = true,
    };
    return true;
}

/* Return the number of units written, or -1 on malformed input. Map load
 * collects oil sites. Thing placement later uses the same four CPLC lists. */
static int load_kknd_cplc(const char *path, KkndMapUnit *out, int max_units, level_t *map) {
    const uint8_t *segment;
    size_t size;
    if (!open_lvl(path, &segment, &size)) return -1;
    uint32_t cplc, mapd;
    if (!lvl_asset(segment, size, "CPLC", 0, &cplc)) return 0;
    if (!lvl_asset(segment, size, "MAPD", 0, &mapd) || cplc >= mapd ||
        !range_ok(mapd, cplc, 20)) return -1;
    size_t capacity = 0;
    uint32_t cplc_size = read_u32_le(segment + cplc);
    if (cplc_size < 20 || cplc_size > mapd - cplc) {
        return -1;
    }
    /* The header's file_size covers the structured data, but its strings are
       stored in the space before the following MAPD asset. */
    uint32_t cplc_end = mapd;

    size_t visited_size = (size_t)cplc_end;
    uint8_t *visited = calloc(visited_size, 1);
    if (!visited) {
        return -1;
    }

    int count = 0;
    /* Keep two-player starts out of the unit buffer so they cannot displace
     * authored units from another edition or from a custom map. */
    KkndMapUnit starts[7];
    int num_starts = 0;
    bool multiplayer = out && !strncmp(M_FileName(path), "MLTI_", 5);
    for (int list = 0; list < 4; ++list) {
        uint32_t node = read_u32_le(segment + cplc + 4 + (size_t)list * 4);
        while (node != 0) {
            if (node < cplc + 20 || !range_ok(cplc_end, node, 64)) {
                fprintf(stderr, "%s has an invalid CPLC node at 0x%x\n", path, node);
                free(visited);
                return -1;
            }
            size_t visit = node;
            if (visited[visit]) break;
            visited[visit] = 1;

            const uint8_t *record = segment + node;
            if (map && read_u32_le(record) == 123 && read_u32_le(record + 32) == 51 &&
                !add_oil_patch(map, record, &capacity)) {
                free(visited);
                return -1;
            }
            uint32_t name_offset = read_u32_le(record + 52);
            if (out && name_offset < cplc_end && name_offset >= cplc &&
                range_ok(size, name_offset, 1)) {
                size_t name_size = cplc_end - name_offset;
                size_t name_length = strnlen((const char *)segment + name_offset, name_size);
                if (name_length < name_size && name_length < sizeof(out[0].name) &&
                    name_length >= 5 &&
                    strncmp((const char *)segment + name_offset, "UNIT_", 5) == 0) {
                    KkndMapUnit *unit = NULL;
                    if (strcmp((const char *)segment + name_offset, "UNIT_DUMMY")) {
                        if (count < max_units) unit = &out[count];
                        ++count;
                    } else if (multiplayer && read_u32_le(record + 32) == 20 && !read_u32_le(record + 40)) {
                        if (num_starts < 7) unit = &starts[num_starts];
                        ++num_starts;
                    }
                    if (unit) {
                        memset(unit, 0, sizeof(*unit));
                        memcpy(unit->name, segment + name_offset, name_length);
                        unit->native_team = read_u16_le(record + 56);
                        /* Native pixels to 16.16 cells (32 px per cell). */
                        unit->position = (fixed2_t){
                            (fixed_t)((uint64_t)read_u32_le(record + 5) * (FIXED_ONE / 32)),
                            (fixed_t)((uint64_t)read_u32_le(record + 9) * (FIXED_ONE / 32)),
                        };
                    }
                }
            }
            node = read_u32_le(record + 16 + (size_t)list * 4);
        }
    }

    free(visited);
    if (multiplayer && count == 12 && (num_starts == 6 || num_starts == 7) && count + num_starts <= max_units) {
        for (int i = 0; i < count; ++i)
            if (out[i].native_team || strcmp(out[i].name, "UNIT_SURV_BARBEDWIRE")) return count;
        memcpy(out + count, starts, (size_t)num_starts * sizeof(*starts));
        count += num_starts;
    }
    return count > max_units ? max_units : count;
}

int load_kknd_map_units(const char *path, KkndMapUnit *out, int max_units) {
    if (!out || max_units <= 0) return 0;
    int count = load_kknd_cplc(path, out, max_units, NULL);
    return count > 0 ? count : 0;
}

bool load_kknd_map_vents(const char *path, level_t *out) {
    return out && load_kknd_cplc(path, NULL, 0, out) >= 0;
}
