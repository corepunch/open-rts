#include "d2k_local.h"
#include <stdlib.h>
#include <string.h>

/* Templates.bin's fixed retail tables and DATA.R8's sequential image records. */
enum {
    UNIT_ANIMS = 44464, UNIT_DIRS = 44824,
    UNIT_ART_COUNT = 45184, BUILDING_ART_COUNT = 45711, BUILDING_DIRS = 45715,
    MAX_UNIT_ART = 90, MAX_BUILDING_ART = 120, FIRST_ART = 206, IMAGE_HEADER = 29,
};

typedef struct {
    size_t offset;
    int width, height, x, y;
} d2k_image_t;

typedef struct {
    int first, directions;
} d2k_art_t;

static bool image_index(const blob_t *data, d2k_image_t **images, int *count) {
    size_t at = 0;
    int used = 0, capacity = 0;
    d2k_image_t *list = NULL;
    while (at < data->size) {
        if (used == capacity) {
            int next = capacity ? capacity * 2 : 256;
            d2k_image_t *p = realloc(list, (size_t)next * sizeof(*p));
            if (!p) { free(list); return false; }
            list = p;
            capacity = next;
        }
        d2k_image_t image = { 0 };
        unsigned type = data->bytes[at];
        if (type == 0) {
            ++at;
        } else {
            if (data->size - at < IMAGE_HEADER) { free(list); return false; }
            const uint8_t *p = data->bytes + at;
            int w = read_i32_le(p + 1), h = read_i32_le(p + 5);
            int x = read_i32_le(p + 9), y = read_i32_le(p + 13);
            unsigned bpp = p[25];
            if ((type != 1 && type != 2) || w <= 0 || h <= 0 || w > 4096 || h > 4096 ||
                x < -4096 || x > 4096 || y < -4096 || y > 4096 || (bpp != 8 && bpp != 16)) {
                free(list); return false;
            }
            size_t bytes = (size_t)w * (size_t)h * (bpp / 8);
            size_t extra = type == 1 && read_u32_le(p + 21) && bpp == 8 ? 520 : 0;
            if (bytes + extra > data->size - at - IMAGE_HEADER) { free(list); return false; }
            if (bpp == 8) image = (d2k_image_t){at + IMAGE_HEADER, w, h, x, y};
            at += IMAGE_HEADER + bytes + extra;
        }
        list[used++] = image;
    }
    *images = list;
    *count = used;
    return true;
}

static bool art_starts(const blob_t *templates, d2k_art_t unit[MAX_UNIT_ART],
                       d2k_art_t building[MAX_BUILDING_ART], int *units, int *buildings) {
    if (templates->size < D2K_TEMPLATES_BYTES) return false;
    const uint8_t *p = templates->bytes;
    *units = read_i32_le(p + UNIT_ART_COUNT);
    *buildings = read_i32_le(p + BUILDING_ART_COUNT);
    if (*units < 0 || *units > MAX_UNIT_ART || *buildings < 0 || *buildings > MAX_BUILDING_ART)
        return false;
    int index = FIRST_ART;
    for (int i = 0; i < *units; ++i) {
        int frames = read_i32_le(p + UNIT_ANIMS + i * 4);
        int dirs = read_i32_le(p + UNIT_DIRS + i * 4);
        if (frames < 0 || frames > 256 || dirs < 0 || dirs > 256) return false;
        unit[i] = (d2k_art_t){index, dirs};
        index += frames * dirs;
    }
    for (int i = 0; i < *buildings; ++i) {
        int dirs = read_i32_le(p + BUILDING_DIRS + i * 4);
        if (dirs < 0 || dirs > 256) return false;
        /* The base precedes the normal and damaged building frames. */
        building[i] = (d2k_art_t){index + 1, dirs};
        index += dirs * 2 + 1;
    }
    return true;
}

static bool load_sprite(spritesheet_t *out, const blob_t *data, const d2k_image_t *images,
                        int image_count, const uint32_t palette[256], const uint8_t *record,
                        bool is_unit, d2k_art_t body, d2k_art_t barrel) {
    bool turret = !is_unit && barrel.directions;
    const uint8_t *directions = is_unit ? record + 60 : turret ? record + 100 : NULL;
    int art_height = is_unit ? 0 : record[134];
    int rotations = directions ? 32 : 1;
    if (!R_AllocSpriteCells(out, rotations)) return false;
    out->indexed = true;
    memcpy(out->palette, palette, sizeof(out->palette));
    memcpy(out->source_palette, palette, sizeof(out->source_palette));
    out->palette[0] = out->source_palette[0] = 0;
    out->palette_maps = calloc(8, sizeof(*out->palette_maps));
    if (!out->palette_maps) goto fail;
    out->palette_map_count = 8;
    for (int house = 0; house < 8; ++house) {
        spritepalettemap_t *map = &out->palette_maps[house];
        map->id = house;
        for (int i = 0; i < 256; ++i) map->indices[i] = (uint8_t)i;
        for (int i = 0; i < 16; ++i) map->indices[240 + i] = (uint8_t)(128 + house * 16 + i);
    }
    if (!R_InitSpriteDef(out, 1, rotations)) goto fail;
    for (int r = 0; r < rotations; ++r) {
        /* The native lookup is clockwise from north; engine rotations are counterclockwise. */
        int direction = directions ? directions[(32 - r) & 31] : 0;
        int frame = is_unit ? direction : 0;
        if (frame >= body.directions || body.first + frame >= image_count) goto fail;
        d2k_image_t layers[3] = {0};
        if (!is_unit) layers[0] = images[body.first - 1];
        layers[1] = images[body.first + frame];
        if (!layers[0].offset && !layers[1].offset) goto fail;
        if (barrel.directions) {
            if (direction >= barrel.directions || barrel.first + direction >= image_count) goto fail;
            layers[2] = images[barrel.first + direction];
        }
        /* The signed exit point shifts the turret body and barrel together.
         * Its foundation remains anchored to the building corner. */
        if (turret) {
            for (int i = 1; i <= 2; ++i) {
                layers[i].x -= (int8_t)record[96];
                layers[i].y -= (int8_t)record[97];
            }
        }
        const d2k_image_t *image = layers[1].offset ? &layers[1] : &layers[0];
        int left = -image->x, top = -image->y;
        int right = left + image->width, bottom = top + image->height;
        for (size_t layer = 0; layer < sizeof(layers) / sizeof(*layers); ++layer) {
            const d2k_image_t *src = &layers[layer];
            if (!src->offset) continue;
            if (-src->x < left) left = -src->x;
            if (-src->y < top) top = -src->y;
            if (-src->x + src->width > right) right = -src->x + src->width;
            if (-src->y + src->height > bottom) bottom = -src->y + src->height;
        }
        int width = right - left, height = bottom - top;
        uint8_t *indices = calloc((size_t)width * (size_t)height, 1);
        if (!indices) goto fail;
        out->images[r].indices = indices;
        for (size_t layer = 0; layer < sizeof(layers) / sizeof(*layers); ++layer) {
            const d2k_image_t *src = &layers[layer];
            if (!src->offset) continue;
            for (int y = 0; y < src->height; ++y) for (int x = 0; x < src->width; ++x) {
                uint8_t pixel = data->bytes[src->offset + (size_t)y * src->width + x];
                if (pixel) indices[(size_t)(y - src->y - top) * width + x - src->x - left] = pixel;
            }
        }
        out->cells[r].rect = (irect_t){0, 0, width, height};
        out->cells[r].bounds = out->cells[r].rect;
        out->cells[r].ground_point = (ivec2_t){-left, -top - art_height};
        if (!R_InstallSpriteCell(out, 0, r, r, false)) goto fail;
    }
    out->frame_size = (isize2_t){ out->cells[0].rect.w, out->cells[0].rect.h };
    return true;
fail:
    R_FreeSprite(out);
    return false;
}

bool R_InitSprites(const char *root, const level_t *map,
                   mobj_t *const *mobjs, int count, spritecache_t *cache) {
    (void)map;
    if (!count) return R_BindSprites(cache, &game_info);
    blob_t templates = { 0 }, data = { 0 };
    d2k_image_t *images = NULL;
    int image_count = 0, units, buildings;
    d2k_art_t unit[MAX_UNIT_ART], building[MAX_BUILDING_ART];
    uint32_t palette[256];
    bool ok = D2K_ReadAsset(root, "Data/Bin/Templates.bin", &templates) &&
              D2K_ReadAsset(root, "Data/DATA.R8", &data) &&
              D2K_LoadPalette(root, palette) && image_index(&data, &images, &image_count) &&
              art_starts(&templates, unit, building, &units, &buildings);
    if (!ok) goto done;
    for (int i = 0; i < count; ++i) {
        if (!mobjs[i]) continue;
        int type = mobjs[i]->type_id;
        if (type < 1 || type > num_actor_types) continue;
        const mobjtype_t *actor = &actor_types[type - 1];
        if (!(actor->traits & MF_RENDERABLE)) continue;
        const char *name = actor->sprite_name;
        if (!name || R_CacheFind(cache, name)) continue;
        if (cache->count >= MAX_DECORATION_SPRITES) { ok = false; break; }
        bool is_unit = type <= D2K_UNIT_TYPES;
        int index = is_unit ? type - 1 : type - 1 - D2K_UNIT_TYPES;
        if (!is_unit && index >= D2K_BUILDING_TYPES) continue;
        const uint8_t *record = templates.bytes + (is_unit ? index * D2K_UNIT_RECORD_BYTES :
            D2K_BUILDINGS_OFFSET + index * D2K_BUILDING_RECORD_BYTES);
        const d2k_art_t *arts = is_unit ? unit : building;
        int art_count = is_unit ? units : buildings;
        int art = read_i32_le(record + 20), barrel_art = read_i32_le(record + 24);
        if (art < 0 || art >= art_count || barrel_art < -1 || barrel_art >= art_count) {
            fprintf(stderr, "Dune 2000: invalid art %d/%d for %s\n", art, barrel_art, actor->name);
            ok = false;
            continue;
        }
        d2k_art_t barrel = barrel_art < 0 ? (d2k_art_t){0} : arts[barrel_art];
        cachedsprite_t *slot = &cache->entries[cache->count];
        memset(slot, 0, sizeof(*slot));
        if (!load_sprite(&slot->sprite, &data, images, image_count, palette, record,
                         is_unit, arts[art], barrel)) {
            fprintf(stderr, "Dune 2000: cannot load sprite for template %d\n", type - 1);
            ok = false;
            continue;
        }
        snprintf(slot->name, sizeof(slot->name), "%s", name);
        ++cache->count;
    }
    if (!R_BindSprites(cache, &game_info)) ok = false;
done:
    free(images);
    W_FreeFile(&templates);
    W_FreeFile(&data);
    return ok;
}
