#include "dc_local.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <dirent.h>

#include "info.h"

/* DOS resource names are case insensitive. Only walk directories on
 * a miss. Keep the requested path intact for saves and scenario IDs. */
static const char *case_path(const char *requested) {
    enum { PATH_CAPACITY = 1536 };
    static _Thread_local char resolved[PATH_CAPACITY];
    if (!requested || !*requested || strlen(requested) >= sizeof(resolved)) {
        return NULL;
    }
    char path[PATH_CAPACITY];
    strcpy(path, requested);
    char *start = path + (path[0] == '/');
    while (*start) {
        char *end = strchr(start, '/');
        if (end) {
            *end = 0;
        }
        if (access(path, R_OK) != 0) {
            size_t prefix = (size_t)(start - path);
            if (prefix) {
                memcpy(resolved, path, prefix);
                resolved[prefix] = 0;
            }
            DIR *dir = opendir(prefix ? resolved : ".");
            if (!dir) {
                return NULL;
            }
            int            matches = 0;
            struct dirent *entry;
            while ((entry = readdir(dir))) {
                if (!strcasecmp(entry->d_name, start)) {
                    memcpy(start, entry->d_name, strlen(start));
                    ++matches;
                }
            }
            closedir(dir);
            if (matches != 1) {
                return NULL;
            }
        }
        if (!end) {
            break;
        }
        *end  = '/';
        start = end + 1;
    }
    strcpy(resolved, path);
    return resolved;
}

/* an extracted installation keeps Council Wars below EXP. Only probe
 * shared lookup names here. The language-specific banks use explicit EXP paths. */
const char        *W_AlternatePath(const char *requested) {
    const char *found = case_path(requested);
    if (found || !requested) {
        return found;
    }
    const char *relative = NULL;
    for (const char *p = requested; p && *p;) {
        if (!strncasecmp(p, "SCENARIO/", 9) || !strncasecmp(p, "ANIMATE/", 8) || !strncasecmp(p, "SPRITES/", 8) || !strcasecmp(p, "GAMESTAT/HXSCENE.TXT") || !strcasecmp(p, "GAMESTAT/GXSCENE.TXT")) {
            relative = p;
            break;
        }
        const char *slash = strchr(p, '/');
        p = slash ? slash + 1 : NULL;
    }
    if (!relative) {
        const char *dot = strrchr(requested, '.');
        if (!dot || (strcasecmp(dot, ".RMP") && strcasecmp(dot, ".RGB") && strcasecmp(dot, ".GIF"))) {
            return NULL;
        }
        relative = strrchr(requested, '/');
        relative = relative ? relative + 1 : requested;
    }
    int prefix = (int)(relative - requested);
    if (prefix >= 4 && !strncasecmp(relative - 4, "EXP/", 4)) {
        return NULL;
    }
    char path[1536];
    int  length = snprintf(path, sizeof(path), "%.*sEXP/%s", prefix, requested, relative);
    return length > 0 && length < (int)sizeof(path) ? case_path(path) : NULL;
}

const char        *DC_AssetPath(const char *path) {
    if (path && access(path, R_OK) != 0) {
        const char *found = W_AlternatePath(path);
        if (found) {
            return found;
        }
    }
    return path;
}

static const char *dependency_name(const char *dependency) {
    char *stem = M_Upper(M_va("%.8s", dependency));
    stem[strcspn(stem, " \t\r\n\v\f")] = '\0';
    if (!*stem || strspn(stem, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != strlen(stem))
        return NULL;
    return M_va("SPRITES/%s.SPR", stem);
}

static bool asset_exists(const char *path) { return path && access(DC_AssetPath(path), R_OK) == 0; }

/* JUNGLE.BTS and ATLANTIS.BTS store the team slots 138..143 as a (0,63,0)
 * placeholder, whereas 225 SPR files and the retail JUNGLE/DESERT/PALETTE
 * GIF palettes hold the cyan team ramp there. The terrain light tables send
 * shadowed grass (index 232) and water to these slots, so the placeholder
 * would draw bright green speckles under every shadow. */
void DC_RuntimePalette(uint32_t colors[256]) {
    static const uint8_t cyan[6] = { 63, 50, 39, 29, 19, 9 };
    for (int i = 0; i < 6; ++i) {
        if ((colors[138 + i] & 0x00ffffffu) != 0x0003ff03u) continue;
        int c = clamp255((int)cyan[i] * 4 + 3);
        colors[138 + i] = 0xff000000u | (uint32_t)3 << 16 | (uint32_t)c << 8 | (uint32_t)c;
    }
}

static void decode_palette(const uint8_t palette[256][3], uint32_t colors[256]) {
    for (int i = 0; i < 256; ++i) {
        int r = clamp255((int)palette[i][0] * 4 + 3);
        int g = clamp255((int)palette[i][1] * 4 + 3);
        int b = clamp255((int)palette[i][2] * 4 + 3);
        colors[i] = i == 0 ? 0x00000000u :
            (0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b);
    }
    DC_RuntimePalette(colors);
}

typedef struct {
    bool     valid;
    uint32_t palette[256];
    uint8_t  selector5[256 * 256];
    uint8_t  shadowmap[256];
    uint8_t  light[256 * 256];
    uint8_t  teams[DC_PLAYER_COUNT][256];
} RenderTables;

static RenderTables render_tables;

static bool install_fin_frame(spritedirection_t *direction, const dc_fin_t *fin,
                               int frame, const char *stem) {
    if (!DC_FINFrame(fin, frame, direction)) return false;
    for (spritelayer_t *part = direction->layers; part->sprite_name[0]; ++part) {
        M_Upper(part->sprite_name);
        if (!strcmp(part->sprite_name, stem)) {
            memset(part->sprite_name, 0, sizeof(part->sprite_name));
            part->sprite_name[0] = '.';
        }
    }
    return true;
}

/* Raw SPR cells come first, followed by every native FIN frame. */
static bool install_sprite_frames(spritesheet_t *sheet, const dc_fin_t *fin,
                                   const char *stem) {
    int count = fin->header ? SDL_SwapLE16(fin->header->frame_count) : 0;
    if (!R_InitSpriteDef(sheet, count + sheet->numlumps, 1)) return false;
    for (int i = 0; i < sheet->numlumps; ++i)
        if (!R_InstallSpriteLump(sheet, i, 0, i, false)) return false;
    for (int i = 0; i < count; ++i)
        if (!install_fin_frame(&sheet->spritedef.spriteframes[sheet->numlumps + i].directions[0], fin, i, stem))
            return false;
    if (!fin->header) return true;
    for (int i = 0; i < SDL_SwapLE16(fin->header->label_count); ++i) {
        const dc_fin_label_t *label = &fin->labels[i];
        for (int f = SDL_SwapLE16(label->start); f <= SDL_SwapLE16(label->end) && f < count; ++f) {
            spriteframe_t *frame = &sheet->spritedef.spriteframes[sheet->numlumps + f];
            snprintf(frame->frame_name, sizeof(frame->frame_name), "%.16s", label->name);
        }
    }
    /* Like Doom's lump suffixes, FIN label suffixes identify rotations. */
    for (int i = 0; i < SDL_SwapLE16(fin->header->label_count); ++i) {
        const dc_fin_label_t *base = &fin->labels[i];
        char name[17];
        snprintf(name, sizeof(name), "%.16s", base->name);
        int length = (int)strlen(name);
        if (length < 2 || name[length - 1] != '0' ||
            isdigit((unsigned char)name[length - 2])) continue;
        name[--length] = '\0';
        int start = SDL_SwapLE16(base->start), end = SDL_SwapLE16(base->end);
        if (start > end || end >= count) continue;
        bool standing = length >= 5 && !strcmp(name + length - 5, "STAND");
        bool walking = length >= 4 && !strcmp(name + length - 4, "MOVE") && end > start;
        const dc_fin_label_t *directions[16] = {0};
        for (int d = 0; d < 16; ++d) {
            const dc_fin_label_t *label = DC_FINLabel(fin, M_va("%s%d", name, d));
            /* Complete stationary facings with SHUF, using the matching
             * singleton MOVE pose when authored: its placement belongs to
             * the standing/travel set. Animated MOVE stays a travel cycle. */
            if (!label && standing) {
                label = DC_FINLabel(fin, M_va("%.*sSHUF%d", length - 5, name, d));
                const dc_fin_label_t *pose = DC_FINLabel(fin,
                    M_va("%.*sMOVE%d", length - 5, name, d));
                if (label && pose && pose->start == pose->end &&
                    SDL_SwapLE16(pose->end) < count) label = pose;
            }
            if (label && walking && label->start == label->end) label = NULL;
            if (label && SDL_SwapLE16(label->start) <= SDL_SwapLE16(label->end) &&
                SDL_SwapLE16(label->end) < count)
                directions[d] = label;
        }
        int stride;
        for (stride = 1; stride <= 2; ++stride) {
            int d;
            for (d = 0; d < 16 && directions[d]; d += stride) {}
            if (d == 16) break;
        }
        if (stride > 2) continue;
        int rotations = 16 / stride;
        for (int f = start; f <= end; ++f) {
            spriteframe_t *frame = &sheet->spritedef.spriteframes[sheet->numlumps + f];
            if (!R_AllocSpriteDirections(frame, rotations)) return false;
            for (int r = 0; r < rotations; ++r) {
                int d = ((rotations / 2 - r + rotations) % rotations) * stride;
                int source = SDL_SwapLE16(directions[d]->start) + f - start;
                if (source > SDL_SwapLE16(directions[d]->end))
                    source = SDL_SwapLE16(directions[d]->end);
                if (!install_fin_frame(&frame->directions[r], fin, source, stem)) return false;
            }
        }
    }
    return true;
}

bool load_render_tables(const char *data_root, const char *tileset_name) {
    memset(&render_tables, 0, sizeof(render_tables));
    if (!data_root || !tileset_name || tileset_name[0] == '\0') return false;

    blob_t bts;
    if (!W_ReadFile(M_va("%s/SCENARIO/%s.BTS", data_root, tileset_name), &bts)) return false;
    if (bts.size < sizeof(dc_spr_header_t)) {
        W_FreeFile(&bts);
        return false;
    }
    const dc_spr_header_t *header = (const void *)bts.bytes;
    decode_palette(header->palette, render_tables.palette);
    W_FreeFile(&bts);

    // use the full eight-bit display palette when present. BTS stores
    // six bits per channel and cannot reproduce the individual ramps.
    spritesheet_t gif = {0};
    if (W_LoadGIFTexture(M_va("%s/%s.GIF", data_root, tileset_name), &gif)) {
        memcpy(render_tables.palette, gif.source_palette, sizeof(render_tables.palette));
        render_tables.palette[0] = 0;
        R_FreeSprite(&gif);
    }
    blob_t rmp;
    if (!W_ReadFile(M_va("%s/%s.RMP", data_root, tileset_name), &rmp)) return false;
    if (rmp.size < 3 * 256 * 256) {
        W_FreeFile(&rmp);
        return false;
    }
    // EXP drawspritelist selects bank two at ambient intensity 16
    memcpy(render_tables.light, rmp.bytes, sizeof(render_tables.light));
    memcpy(render_tables.teams, rmp.bytes + (2 * 256 + 16 * 8) * 256, sizeof(render_tables.teams));
    memcpy(render_tables.selector5, rmp.bytes + 256 * 256,
           sizeof(render_tables.selector5));
    // DC.EXE 0x45bb0b selects light row 0x48. The destination can already
    // contain cyan player pixels, which row zero would recolor as team red.
    enum { SHADOW = 0x48, CYAN = 7, FIRST = 138, SHADES = 6 };
    memcpy(render_tables.shadowmap, rmp.bytes + SHADOW * 256, sizeof(render_tables.shadowmap));
    memcpy(render_tables.shadowmap + FIRST, rmp.bytes + (SHADOW + CYAN) * 256 + FIRST, SHADES);
    W_FreeFile(&rmp);
    render_tables.valid = true;
    return true;
}

/* SPR is an 8-byte header, 256 RGB entries, 8-byte cell descriptors,
 * then consecutive raw pixels or length-prefixed skip/literal streams.
 * Read those spans directly from the file into the final indexed lumps. */
static bool decode_cell(uint8_t *dst, size_t pixels,
                        const uint8_t *src, size_t size, bool compressed) {
    if (!compressed) {
        memcpy(dst, src, size);
        return true;
    }
    size_t read = 0, write = 0;
    while (read < size && write < pixels) {
        int command = (int8_t)src[read++];
        size_t count = command < 0 ? (size_t)-command : (size_t)command + 1;
        if (count > pixels - write) return false;
        if (command >= 0) {
            if (count > size - read) return false;
            memcpy(dst + write, src + read, count);
            read += count;
        }
        write += count;
    }
    return true;
}

/* FIN supplies the anchor. Visit its command stream once, not once per cell. */
static bool install_ground_points(spritesheet_t *sheet, const dc_fin_t *fin, const char *stem) {
    if (!fin->command_count || !sheet->numlumps) return true;
    bool *installed = calloc((size_t)sheet->numlumps, sizeof(*installed));
    if (!installed) return false;
    for (int i = 0; i < fin->command_count; ++i) {
        spritelayer_t part;
        if (!DC_FINLayer(fin, i, &part) || part.layer != 1 ||
            part.lump >= sheet->numlumps || installed[part.lump] ||
            strcasecmp(part.sprite_name, stem) != 0) continue;
        spritecell_t *cell = &sheet->cells[part.lump];
        cell->ground_point = (ivec2_t){
            (part.flags & RTS_FRAME_FLIP_X) ? cell->rect.w + part.offset.x :
                                            -part.offset.x - cell->displacement.x,
            cell->rect.h - part.offset.y,
        };
        installed[part.lump] = true;
    }
    free(installed);
    return true;
}

typedef struct {
    blob_t file;
    const dc_spr_header_t *header;
    const dc_spr_cell_t *cells;
    blob_t pixels;
    size_t payload_left;
    bool compressed;
} dc_spr_t;

static bool open_spr(const char *path, dc_spr_t *spr) {
    if (!W_ReadFile(path, &spr->file)) return false;
    spr->pixels = spr->file;
    spr->header = DC_TakeRecords(&spr->pixels, 1, sizeof(*spr->header));
    if (!spr->header || !SDL_SwapLE16(spr->header->cell_count)) return false;
    spr->cells = DC_TakeRecords(&spr->pixels, SDL_SwapLE16(spr->header->cell_count),
                               sizeof(*spr->cells));
    spr->compressed = (SDL_SwapLE16(spr->header->flags) & 0x180) != 0;
    spr->payload_left = SDL_SwapLE32(spr->header->payload_size);
    return spr->cells != NULL;
}

static bool load_cell(dc_spr_t *spr, int index,
                      spritesheet_t *sheet) {
    const dc_spr_cell_t *record = &spr->cells[index];
    isize2_t size = { SDL_SwapLE16(record->size.w), SDL_SwapLE16(record->size.h) };
    size_t bytes = (size_t)size.w * (size_t)size.h;
    if (spr->compressed) {
        /* Chunk lengths need byte reads: the preceding RLE span can be odd. */
        const uint8_t *length = DC_TakeRecords(&spr->pixels, 1, sizeof(uint32_t));
        if (!length) return false;
        bytes = read_u32_le(length);
        if (bytes > spr->payload_left) return false;
        spr->payload_left -= bytes;
    }
    const uint8_t *source = DC_TakeRecords(&spr->pixels, bytes, 1);
    if (!source) return false;
    spritecell_t *cell = &sheet->cells[index];
    spritelump_t *lump = &sheet->lumps[index];
    /* SDL cannot create a zero-sized texture; empty native cells stay transparent. */
    cell->rect = (irect_t){ 0, 0, size.w ? size.w : 1, size.h ? size.h : 1 };
    cell->displacement = (ivec2_t){ SDL_SwapLE16(record->displacement.x),
                                   SDL_SwapLE16(record->displacement.y) };
    size_t pixels = (size_t)cell->rect.w * (size_t)cell->rect.h;
    lump->indices = calloc(pixels, 1);
    if (!lump->indices || (size.w && size.h &&
        !decode_cell(lump->indices, pixels, source, bytes, spr->compressed))) return false;
    cell->bounds = cell->rect;
    cell->ground_point = (ivec2_t){ cell->rect.w / 2, cell->rect.h };
    return true;
}

const uint8_t *DC_SpriteColors(unsigned team)         {
    return render_tables.valid && team < DC_PLAYER_COUNT ? render_tables.teams[team] : NULL;
}

void           DC_TerrainLighting(tileset_t *tileset) {
    memcpy(tileset->palette, render_tables.palette, sizeof(tileset->palette));
    memcpy(tileset->light_rows, render_tables.light + 16 * 8 * 256, sizeof(tileset->light_rows));
    tileset->light_row_count = 8;
    tileset->fog_rows        = render_tables.light;
}

static bool load_cells(dc_spr_t *spr, spritesheet_t *out, const uint32_t palette[256]) {
    int count = SDL_SwapLE16(spr->header->cell_count);
    if (!R_AllocSpriteCells(out, count)) return false;
    memcpy(out->source_palette, palette, sizeof(out->source_palette));
    out->palette_maps = calloc(8, sizeof(*out->palette_maps));
    if (!out->palette_maps) return false;
    out->palette_map_count = 8;
    for (int remap = 0; remap < out->palette_map_count; ++remap) {
        spritepalettemap_t *map = &out->palette_maps[remap];
        map->id = remap;
        for (int index = 0; index < 256; ++index)
            map->indices[index] = index >= 138 && index <= 143 ?
                index + (remap - 7) * 6 : index;
    }
    out->frame_size = (isize2_t){ 1, 1 };
    for (int i = 0; i < count; ++i) {
        if (!load_cell(spr, i, out)) return false;
        const spritecell_t *cell = &out->cells[i];
        isize2_t extent = { cell->displacement.x + cell->rect.w,
                           cell->displacement.y + cell->rect.h };
        out->frame_size = isize2_max(out->frame_size, extent);
    }
    return true;
}

static bool load_sprite(const char *path, spritesheet_t *out,
                         uint32_t palette_out[256], dc_fin_t *animation_out) {
    memset(out, 0, sizeof(*out));
    dc_spr_t spr = {0};
    dc_fin_t fin = {0};
    uint32_t palette[256] = {0};
    const char *sprite_path = path;
    char *other = M_va("%s", path);
    if (!other) goto fail;
    char *base = (char *)M_FileName(other), *extension = strrchr(base, '.');
    bool fin_file = extension && !strcasecmp(extension, ".FIN");
    char *folder = base - other >= 8 ? base - 8 : NULL;
    if (folder && (folder == other || folder[-1] == '/') && extension &&
        !strncasecmp(folder, fin_file ? "ANIMATE/" : "SPRITES/", 8) &&
        !strcasecmp(extension, fin_file ? ".FIN" : ".SPR")) {
        /* Directory names and extensions have equal lengths: swap in place. */
        memcpy(folder, fin_file ? "SPRITES/" : "ANIMATE/", 8);
        memcpy(extension, fin_file ? ".SPR" : ".FIN", sizeof(".SPR"));
    } else {
        other = NULL;
    }
    if (fin_file) {
        if (!other || !DC_LoadFIN(path, &fin)) goto fail;
        sprite_path = asset_exists(other) ? other : NULL;
    } else if (asset_exists(other)) {
        DC_LoadFIN(other, &fin);
    }
    if (sprite_path) {
        if (!open_spr(sprite_path, &spr)) goto fail;
        decode_palette(spr.header->palette, palette);
        if (!load_cells(&spr, out, palette)) goto fail;
    }
    if (palette_out) memcpy(palette_out, palette, sizeof(palette));
    char stem[9]; /* Retained while later M_va calls reuse their temporary strings. */
    snprintf(stem, sizeof(stem), "%.8s", M_FileName(path));
    stem[strcspn(stem, ".")] = '\0';
    M_Upper(stem);
    if (!install_sprite_frames(out, &fin, stem) ||
        !install_ground_points(out, &fin, stem)) goto fail;
    out->indexed = true;
    memcpy(out->palette, render_tables.valid ? render_tables.palette : palette,
           sizeof(out->palette));
    if (render_tables.valid) {
        out->indexed_blend_selector = 5;
        out->indexed_blend_table = render_tables.selector5;
        out->shadowmap = render_tables.shadowmap;
    }
    if (animation_out) {
        *animation_out = fin;
        memset(&fin, 0, sizeof(fin));
    }
    W_FreeFile(&spr.file);
    DC_FreeFIN(&fin);
    return true;
fail:
    W_FreeFile(&spr.file);
    DC_FreeFIN(&fin);
    R_FreeSprite(out);
    return false;
}

bool load_dark_colony_sprite(const char *path, spritesheet_t *out,
                             uint32_t palette_out[256]) {
    return load_sprite(path, out, palette_out, NULL);
}

/* Menu DAT lists own FINs separately; dependencies need only source images. */
bool DC_LoadSpriteImage(const char *path, spritesheet_t *out) {
    dc_spr_t spr = {0};
    uint32_t palette[256];
    memset(out, 0, sizeof(*out));
    bool ok = open_spr(path, &spr);
    if (ok) {
        decode_palette(spr.header->palette, palette);
        ok = load_cells(&spr, out, palette);
    }
    W_FreeFile(&spr.file);
    if (!ok) R_FreeSprite(out);
    else {
        out->indexed = true;
        memcpy(out->palette, palette, sizeof(out->palette));
    }
    return ok;
}

static const char *resolve_sprite_path(const char *root, const char *name) {
    if (*name == '/') return name;
    if (strchr(name, '/')) return M_va("%s/%s", root, name);
    static const char *const locations[] = {
        "ANIMATE", "SPRITES",
    };
    for (size_t i = 0; i < sizeof(locations) / sizeof(*locations); ++i) {
        const char *path = M_va("%s/%s/%s.%s", root, locations[i], name, i ? "SPR" : "FIN");
        if (asset_exists(path)) return path;
    }
    return NULL;
}

/* Loading SPRITES/X.SPR also loads ANIMATE/X.FIN, and conversely. Both
 * paths and the state-table name X therefore identify the same owned sheet.
 * UI directories remain distinct even when their basenames match. */
static void sprite_cache_key(const char *name, char key[32]) {
    if (!strncasecmp(name, "SPRITES/", 8) || !strncasecmp(name, "ANIMATE/", 8)) {
        snprintf(key, 32, "%s", name + 8);
        char *extension = strrchr(key, '.');
        if (extension && (!strcasecmp(extension, ".SPR") || !strcasecmp(extension, ".FIN")))
            *extension = '\0';
    } else {
        snprintf(key, 32, "%s", name);
    }
}

static bool sprite_cache_load_dark_colony(spritecache_t *cache,
                                          const char *data_root, const char *name) {
    if (!name || name[0] == '\0') return true;
    if (R_CacheFind(cache, name)) return true;
    if (cache->count >= MAX_DECORATION_SPRITES) {
        fprintf(stderr, "too many Dark Colony sprites; skipped %s\n", name);
        return false;
    }
    cachedsprite_t *entry = &cache->entries[cache->count];
    snprintf(entry->name, sizeof(entry->name), "%s", name);
    char key[32];
    sprite_cache_key(entry->name, key);
    for (int i = 0; i < cache->count; ++i) {
        char existing[32];
        sprite_cache_key(cache->entries[i].name, existing);
        if (!strcasecmp(key, existing)) {
            entry->alias = R_CacheLookup(cache, cache->entries[i].name);
            ++cache->count;
            return true;
        }
    }
    const char *sprite_path = resolve_sprite_path(data_root, name);
    if (!sprite_path) {
        fprintf(stderr, "failed to resolve Dark Colony sprite %s\n", entry->name);
        memset(entry, 0, sizeof(*entry));
        return false;
    }
    dc_fin_t animation = {0};
    if (!load_sprite(sprite_path, &entry->sprite, NULL, &animation)) {
        fprintf(stderr, "failed to load %s\n", entry->name);
        memset(entry, 0, sizeof(*entry));
        return false;
    }
    cache->count++;
    if (animation.command_count > 0) {
        for (int i = 0; i < SDL_SwapLE16(animation.header->dependency_count); ++i) {
            const char *dependency = dependency_name(animation.dependencies[i].name);
            if (!dependency || R_CacheFind(cache, dependency) ||
                !asset_exists(M_va("%s/%s", data_root, dependency))) continue;
            if (!sprite_cache_load_dark_colony(cache, data_root, dependency)) {
                DC_FreeFIN(&animation);
                return false;
            }
        }
    }
    DC_LoadSelectionOrigin(key, &animation, cache);
    DC_FreeFIN(&animation);
    return true;
}

static bool load_ui_sprites(const char *root, spritecache_t *cache) {
    /* These are the gameplay HUD's consumers. Fonts/background have their
     * own owners; encyclopedia and menu animations belong to those screens. */
    if (!sprite_cache_load_dark_colony(cache, root, "INTRFACE/MAINBUT.SPR") ||
        !sprite_cache_load_dark_colony(cache, root, "SPRITES/CLOC.SPR") ||
        !sprite_cache_load_dark_colony(cache, root, game_info.selection_marker.image)) return false;
    blob_t rmp;
    if (!W_ReadFile(M_va("%s/PALETTE.RMP", root), &rmp)) return false;
    if (rmp.size < 256 * 256) { W_FreeFile(&rmp); return false; }
    spritesheet_t *buttons = &R_CacheFind(cache, "INTRFACE/MAINBUT.SPR")->sprite;
    spritepalettemap_t *maps = calloc(256, sizeof(*maps));
    if (!maps) { W_FreeFile(&rmp); return false; }
    for (int i = 0; i < 256; ++i) {
        maps[i].id = i;
        memcpy(maps[i].indices, rmp.bytes + i * 256, 256);
    }
    free(buttons->palette_maps);
    buttons->palette_maps = maps;
    buttons->palette_map_count = 256;
    W_FreeFile(&rmp);
    return true;
}

bool load_dark_colony_unit_sprites(const char *data_root,
                                   const level_t *map, mobj_t *const *units, int unit_count,
                                   spritecache_t *cache) {
    bool ok = true;
    const gameinfo_t *defs = map && DC_CouncilMap(map->map_path) ? gameinfo : &game_info;
    for (int i = 0; i < defs->sprite_count; ++i)
        ok &= sprite_cache_load_dark_colony(cache, data_root, sprnames[i]);
    if (map) {
        for (int i = 0; i < map->decoration_count; ++i) {
            ok &= sprite_cache_load_dark_colony(cache, data_root, map->decorations[i].sprite_name);
            ok &= sprite_cache_load_dark_colony(cache, data_root, map->decorations[i].sprite2_name);
            ok &= sprite_cache_load_dark_colony(cache, data_root, map->decorations[i].shadow_name);
        }
    }
    for (int i = 0; i < unit_count; ++i) {
        const mobjtype_t *info = units[i]->info;
        ok &= sprite_cache_load_dark_colony(cache, data_root, units[i]->core.sprite_name);
        ok &= sprite_cache_load_dark_colony(cache, data_root, info ? info->shadow_name : NULL);
    }
    if (!cache->ui) cache->ui = calloc(1, sizeof(*cache->ui));
    if (!cache->ui) return false;
    ok &= load_ui_sprites(data_root, cache->ui);
    return R_BindSprites(cache, defs) && ok;
}
