#define _DEFAULT_SOURCE
#include "d2k_local.h"

#include <dirent.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>

enum {
    MAP_HEADER = 4,
    MAP_TILE_MASK = 0xfff,
    MIS_SIZE = 68066,
    MIS_TILESET = 66968,
    MIS_ATTRIBUTES = 67168,
    MIS_NAME_BYTES = 200,
    MIS_CREDITS = 8,
    MIS_HOUSES = 80,
    MIS_DIPLOMACY = 60952,
    TILE_COUNT = 800,
    TILE_SIZE = D2K_CELL_SIZE,
    R8_HEADER = 29,
    R8_FRAME = R8_HEADER + TILE_SIZE * TILE_SIZE,
    TILE_DRIVE = 0x2000,
    TILE_WALK = 0x4000,
};

bool D2K_ResolvePath(char *path, bool directory) {
    struct stat st;
    if (stat(path, &st) == 0)
        return directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode);

    /* Installation file names originate on a case-insensitive filesystem. */
    char *component = path + (path[0] == '/');
    while (*component) {
        char *end = strchr(component, '/');
        if (end) *end = '\0';
        if (*component && stat(path, &st) != 0) {
            char first = *component;
            *component = '\0';
            DIR *dir = opendir(component == path ? "." : path);
            *component = first;
            if (!dir) return false;
            bool found = false;
            struct dirent *entry;
            while ((entry = readdir(dir)) != NULL) {
                if (strcasecmp(entry->d_name, component) != 0) continue;
                memcpy(component, entry->d_name, strlen(entry->d_name));
                found = true;
                break;
            }
            closedir(dir);
            if (!found) return false;
        }
        if (!end) break;
        *end = '/';
        component = end + 1;
    }
    return stat(path, &st) == 0 && (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
}

static bool find_asset(char path[1024], const char *dir, const char *name) {
    int length = snprintf(path, 1024, "%s/%s", dir, name);
    return length > 0 && length < 1024 && D2K_ResolvePath(path, false);
}

bool D2K_ReadAsset(const char *dir, const char *name, blob_t *out) {
    char path[1024];
    if (find_asset(path, dir, name)) return W_ReadFile(path, out);
    fprintf(stderr, "Dune 2000: missing %s/%s\n", dir, name);
    return false;
}

static bool read_mission(const char *root, const char *map, blob_t *out) {
    char dir[1024], mission[1024], path[1024];
    const char *slash = strrchr(map, '/');
    const char *name = slash ? slash + 1 : map;
    const char *ext = strrchr(name, '.');
    int stem = ext ? (int)(ext - name) : (int)strlen(name);
    if (slash) {
        snprintf(dir, sizeof(dir), "%.*s", (int)(slash - map), map);
    } else {
        strcpy(dir, ".");
    }
    int length = snprintf(mission, sizeof(mission), "_%.*s.MIS", stem, name);
    if (length <= 0 || (size_t)length >= sizeof(mission)) return false;
    if (find_asset(path, dir, mission) || find_asset(path, dir, mission + 1) ||
        find_asset(path, root, M_va("Data/Maps/%s", mission)) ||
        find_asset(path, root, M_va("Missions/%s", mission + 1)) ||
        find_asset(path, root, M_va("Missions/%s", mission)) ||
        find_asset(path, root, "Data/Maps/_SPAWN.MIS"))
        return W_ReadFile(path, out);
    return D2K_ReadAsset(root, "Data/Maps/_PRAC.MIS", out);
}

static bool read_mission_name(const uint8_t *field, char *out, size_t capacity) {
    const uint8_t *end = memchr(field, 0, MIS_NAME_BYTES);
    if (!end) return false;
    size_t size = (size_t)(end - field);
    if (!size || size >= capacity) return false;
    for (size_t i = 0; i < size; ++i) {
        if (field[i] < 32 || field[i] == '/' || field[i] == '\\' || field[i] == ':')
            return false;
    }
    memcpy(out, field, size + 1);
    return true;
}

bool G_DoLoadLevel(const char *path, level_t *out) {
    char resolved[sizeof(out->map_path)];
    int length = snprintf(resolved, sizeof(resolved), "%s", path);
    if (length <= 0 || (size_t)length >= sizeof(resolved) || !D2K_ResolvePath(resolved, false)) {
        fprintf(stderr, "Dune 2000: map not found: %s\n", path);
        return false;
    }

    blob_t map;
    if (!W_ReadFile(resolved, &map)) return false;
    if (map.size >= MAP_HEADER) {
        int width = read_u16_le(map.bytes);
        int height = read_u16_le(map.bytes + 2);
        if (width > 0 && height > 0 && width <= 512 && height <= 512 &&
            map.size >= MAP_HEADER + (size_t)width * height * D2K_MAP_CELL_BYTES) {
            out->width = width;
            out->height = height;
            strcpy(out->map_path, resolved);
            out->native_data = map.bytes;
            out->destroy_native_data = free;
            return true;
        }
    }
    fprintf(stderr, "Dune 2000: invalid MAP grid: %s\n", resolved);
    W_FreeFile(&map);
    return false;
}

static unsigned map_special(const uint8_t *cells, size_t cell) {
    return read_u16_le(cells + cell * D2K_MAP_CELL_BYTES + 2);
}

static int spice_at(const uint8_t *cells, size_t cell) {
    unsigned special = map_special(cells, cell);
    if (special >= D2K_SPECIAL_BLOOM_FIRST && special <= D2K_SPECIAL_BLOOM_LAST) return 1;
    return special == D2K_SPECIAL_THIN_SPICE || special == D2K_SPECIAL_THICK_SPICE ? (int)special : 0;
}

/* UpdateSpiceInRegion: mask bits go NW, N, NE, W, E, SW, S, SE. */
static int thin_spice_mask(const level_t *map, const uint8_t *cells, ivec2_t cell) {
    static const ivec2_t neighbors[] = {
        {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1},
    };
    int mask = 0;
    for (int i = 0; i < 8; ++i) {
        ivec2_t p = ivec2_add(cell, neighbors[i]);
        if (!L_Contains(map, p.x, p.y) || spice_at(cells, L_Index(map, p.x, p.y)))
            mask |= 1 << i;
    }
    return mask;
}

/* DUNE2000.DAT 0x4e0c18, indexed by the eight-neighbor spice mask. */
static const uint16_t thin_spice_tiles[256] = {
    794, 794, 765, 765, 794, 794, 765, 765,
    767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 752, 766, 766, 762, 762,
    792, 792, 757, 798, 792, 792, 799, 771,
    794, 794, 765, 765, 794, 794, 765, 765,
    767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 762, 766, 766, 762, 762,
    792, 792, 757, 798, 792, 792, 799, 771,
    764, 764, 791, 791, 764, 764, 791, 791,
    751, 751, 755, 777, 751, 751, 755, 777,
    750, 750, 754, 754, 750, 750, 776, 776,
    756, 756, 790, 780, 756, 756, 781, 788,
    764, 764, 791, 791, 764, 764, 791, 791,
    761, 761, 797, 769, 761, 761, 797, 769,
    750, 750, 754, 754, 750, 750, 776, 776,
    778, 778, 782, 784, 778, 778, 789, 775,
    794, 794, 765, 765, 794, 794, 765, 765,
    767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 752, 766, 766, 762, 762,
    792, 792, 757, 798, 792, 792, 799, 771,
    794, 794, 765, 765, 794, 794, 765, 765,
    767, 767, 753, 763, 767, 767, 753, 763,
    766, 766, 752, 752, 766, 766, 762, 762,
    792, 792, 757, 798, 792, 792, 799, 771,
    764, 764, 791, 791, 764, 764, 791, 791,
    751, 751, 755, 777, 751, 751, 755, 777,
    760, 760, 796, 796, 760, 760, 770, 770,
    779, 779, 783, 786, 779, 779, 787, 774,
    764, 764, 791, 791, 764, 764, 791, 791,
    761, 761, 797, 769, 761, 761, 797, 769,
    760, 760, 796, 796, 760, 760, 770, 770,
    768, 768, 785, 773, 768, 768, 772, 793,
};

static void init_thick_spice(uint16_t pattern[64]) {
    static const uint16_t tiles[] = {300, 301, 320, 321}; /* 0x4e0b10 */
    /* Graphics startup fills an 8x8 table using the executable's rand.
     * Use its CRT initial state so terrain rendering is repeatable. */
    uint32_t random = 1;
    for (int i = 0; i < 64; ++i) {
        random = random * 214013u + 2531011u;
        pattern[i] = tiles[(random >> 16) & 3];
    }
}

int D2K_CampaignSide(const char *path) {
    const char *name = M_FileName(path);
    if (strlen(name) != 8 || name[1] < '1' || name[1] > '9' ||
        (name[2] != 'V' && name[2] != 'v') || name[3] < '1' || name[3] > '9' ||
        strcasecmp(name + 4, ".map") != 0) return -1;
    if (name[0] == 'A' || name[0] == 'a') return 0;
    if (name[0] == 'H' || name[0] == 'h') return 1;
    if (name[0] == 'O' || name[0] == 'o') return 2;
    return -1;
}

bool G_LoadLevelData(const char *root, level_t *map) {
    blob_t mission;
    if (!read_mission(root, map->map_path, &mission)) return false;
    char attributes[MIS_NAME_BYTES];
    bool valid = mission.size >= MIS_SIZE &&
        read_mission_name(mission.bytes + MIS_TILESET, map->tileset_name, sizeof(map->tileset_name)) &&
        read_mission_name(mission.bytes + MIS_ATTRIBUTES, attributes, sizeof(attributes));
    if (valid) {
        map->player_teams = true;
        for (int side = 0; side < 8; ++side) {
            unsigned house = mission.bytes[MIS_HOUSES + side];
            map->player_colors[side] = house < 8 ? (uint8_t)house : (uint8_t)side;
            map->player_resources[side][0] = read_i32_le(mission.bytes + MIS_CREDITS + side * 4);
            for (int ally = 0; ally < 8; ++ally) {
                if (mission.bytes[MIS_DIPLOMACY + side * 8 + ally] == 0)
                    map->sight.allies[side] |= UINT32_C(0x40000000) >> ally;
            }
        }
    }
    W_FreeFile(&mission);
    if (!valid) {
        fprintf(stderr, "Dune 2000: invalid MIS metadata for %s\n", map->map_path);
        return false;
    }

    blob_t tileatr;
    if (!D2K_ReadAsset(root, M_va("Data/Bin/%s.BIN", attributes), &tileatr)) return false;
    if (tileatr.size < TILE_COUNT * 8) {
        fprintf(stderr, "Dune 2000: truncated tile attributes: %s\n", attributes);
        W_FreeFile(&tileatr);
        return false;
    }

    size_t count = (size_t)map->width * map->height;
    map->tile_ids = malloc(count * sizeof(*map->tile_ids));
    map->blocked = malloc(count * sizeof(*map->blocked));
    map->cell_terrain = malloc(count * sizeof(*map->cell_terrain));
    map->speeds = malloc(sizeof(*map->speeds));
    if (!map->tile_ids || !map->blocked || !map->cell_terrain || !map->speeds) {
        W_FreeFile(&tileatr);
        return false;
    }
    /* Index by the two movement permission bits in TILEATR. */
    *map->speeds = (terrainspeeds_t){
        .class_count = D2K_MOVE_CLASSES,
        .terrain = {[D2K_WALK] = {0, 0, 100, 100}, [D2K_DRIVE] = {0, 100, 0, 100}},
    };

    uint16_t thick_spice[64];
    init_thick_spice(thick_spice);
    const uint8_t *cells = (const uint8_t *)map->native_data + MAP_HEADER;
    for (int y = 0; y < map->height; ++y) {
        for (int x = 0; x < map->width; ++x) {
            size_t i = L_Index(map, x, y);
            unsigned tile = read_u16_le(cells + i * D2K_MAP_CELL_BYTES) & MAP_TILE_MASK;
            if (tile >= TILE_COUNT) {
                fprintf(stderr, "Dune 2000: invalid tile %u at (%d,%d) in %s\n",
                        tile, x, y, map->map_path);
                W_FreeFile(&tileatr);
                return false;
            }
            uint32_t flags = read_u32_le(tileatr.bytes + tile * 4);
            ivec2_t cell = {x, y};
            switch (spice_at(cells, i)) {
            case D2K_SPECIAL_THIN_SPICE:
                tile = thin_spice_tiles[thin_spice_mask(map, cells, cell)];
                flags = TILE_WALK | TILE_DRIVE;
                break;
            case D2K_SPECIAL_THICK_SPICE:
                tile = thick_spice[(y & 7) * 8 + (x & 7)];
                flags = TILE_WALK | TILE_DRIVE;
                break;
            default:
                if (!map->has_camera && map_special(cells, i) == D2K_SPECIAL_START) {
                    map->has_camera = true;
                    map->camera = fvec2_add((fvec2_t){x, y}, (fvec2_t){0.5f, 0.5f});
                }
                break;
            }
            map->tile_ids[i] = (uint16_t)tile;
            map->blocked[i] = !(flags & (TILE_WALK | TILE_DRIVE));
            map->cell_terrain[i] = (uint8_t)((flags & (TILE_WALK | TILE_DRIVE)) / TILE_DRIVE);
        }
    }

    W_FreeFile(&tileatr);
    if (!D2K_LoadThings(root, map, cells)) return false;
    if (!netgame) {
        int side = D2K_CampaignSide(map->map_path);
        consoleplayer = side < 0 ? 0 : side;
    }
    free(map->native_data);
    map->native_data = NULL;
    map->destroy_native_data = NULL;
    return true;
}

bool D2K_LoadPalette(const char *root, uint32_t palette[256]) {
    blob_t file;
    if (!D2K_ReadAsset(root, "Data/Bin/PALETTE.BIN", &file)) return false;
    if (file.size < 256 * 3) {
        fprintf(stderr, "Dune 2000: truncated VGA palette\n");
        W_FreeFile(&file);
        return false;
    }
    for (int i = 0; i < 256; ++i) {
        const uint8_t *rgb = file.bytes + i * 3;
        palette[i] = 0xff000000u | ((uint32_t)rgb[0] << 18) |
                     ((uint32_t)rgb[1] << 10) | ((uint32_t)rgb[2] << 2);
    }
    W_FreeFile(&file);
    return true;
}

bool W_LoadAssets(const char *root, const level_t *map, const char *sprite,
                  tileset_t *tileset, spritesheet_t *unit_sprite) {
    (void)sprite;
    (void)unit_sprite;
    if (!D2K_LoadPalette(root, tileset->palette)) return false;
    blob_t file;
    if (!D2K_ReadAsset(root, M_va("Data/%s.R8", map->tileset_name), &file)) return false;
    bool valid = file.size == TILE_COUNT * R8_FRAME;
    for (int i = 0; valid && i < TILE_COUNT; ++i) {
        const uint8_t *header = file.bytes + (size_t)i * R8_FRAME;
        valid = (header[0] == 1 || header[0] == 2) &&
            read_i32_le(header + 1) == TILE_SIZE && read_i32_le(header + 5) == TILE_SIZE &&
            header[25] == 8;
    }
    uint8_t *indices = NULL;
    if (valid) {
        indices = malloc(TILE_COUNT * TILE_SIZE * TILE_SIZE);
        if (indices) {
            for (int i = 0; i < TILE_COUNT; ++i)
                memcpy(indices + i * TILE_SIZE * TILE_SIZE,
                       file.bytes + i * R8_FRAME + R8_HEADER, TILE_SIZE * TILE_SIZE);
        }
    } else {
        fprintf(stderr, "Dune 2000: invalid terrain archive: %s.R8\n", map->tileset_name);
    }
    W_FreeFile(&file);
    if (!indices) return false;

    tileset->indices = indices;
    tileset->count = TILE_COUNT;
    tileset->atlas_cols = 40;
    tileset->tile_w = TILE_SIZE;
    tileset->tile_h = TILE_SIZE;
    return true;
}
