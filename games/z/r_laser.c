#include "z_local.h"
#include "info.h"

#include <math.h>

/* 0x11ad5 truncates a positive atan in each quadrant before adding the
 * cardinal bearing. All four conversion constants at 0x155466 are 57. */
static int laser_angle(const mobj_t *shot) {
    double x = shot->z.water.vertical ? shot->z.water.minor : shot->z.water.major;
    double y = shot->z.water.vertical ? shot->z.water.major : shot->z.water.minor;
    x *= shot->z.water.direction.x;
    y *= shot->z.water.direction.y;
    int degrees;
    if (!x) degrees = y > 0 ? 180 : 0;
    else if (!y) degrees = x > 0 ? 90 : 270;
    else if (x > 0 && y < 0) degrees = (int)(57 * atan(-x / y));
    else if (x > 0) degrees = 90 + (int)(57 * atan(y / x));
    else if (y > 0) degrees = 180 + (int)(57 * atan(-x / y));
    else degrees = 270 + (int)(57 * atan(y / x));
    return 255 - degrees * 256 / 360;
}

/* 0x3d0e9 fills row extents in 8.8 fixed point. The second edge
 * overwrites the shared vertex. A horizontal edge contributes no rows. */
static int edge(int y, ivec2_t a, ivec2_t b, ivec2_t c, int bias) {
    if (y >= b.y && b.y < c.y) {
        a = b;
        b = c;
    }
    if (b.y == a.y) return b.x;
    int slope = (b.x - a.x) * 256 / (b.y - a.y);
    return a.x + ((bias + slope * (y - a.y)) >> 8);
}

/* ZED.EXE 0x3d1b4. Rotate the padded source corners, then inverse-map
 * each visible row with the independently truncated reciprocal scale. */
static void draw_rotated(const uint8_t *pixels, int w, int h, ivec2_t center, int angle, int scale) {
    enum { PAD = 2 };
    const ivec2_t corners[] = {
        {-w/2, -h/2}, {w-w/2 + PAD, -h/2},
        {w-w/2 + PAD, h-h/2 + PAD}, {-w/2, h-h/2 + PAD}
    };
    double radians = angle * (acos(-1.0) / 128);
    int sine = (int)lround(256 * sin(radians)), cosine = (int)lround(256 * cos(radians));
    int s = sine * scale / 16, c = cosine * scale / 16;
    ivec2_t p[4];
    for (int i = 0; i < 4; ++i) {
        ivec2_t v = corners[(angle / 64 + i) & 3];
        p[i].x = (v.x * c + v.y * s + 128) >> 8;
        p[i].y = (v.y * c - v.x * s + 128) >> 8;
    }
    s = sine * 16 / scale;
    c = cosine * 16 / scale;
    /* 0x3cbc5 puts two rows and columns before the picture. 0x3d6d9
     * adds two fixed-point units after the half-pixel origin. */
    const int ox = (w/2 - PAD) * 256 + 128 + 2, oy = (h/2 - PAD) * 256 + 128 + 2;
    irect_t clip = V_GetClip();
    int top = clip.y - center.y, bottom = top + clip.h - 1;
    if (top < p[1].y) top = p[1].y;
    if (bottom > p[3].y) bottom = p[3].y;
    for (int y = top; y <= bottom; ++y) {
        int left = edge(y, p[1], p[0], p[3], 128);
        int right = edge(y, p[1], p[2], p[3], -127);
        if (left >= right) continue;
        if (left < clip.x - center.x) left = clip.x - center.x;
        if (right >= clip.x + clip.w - center.x) right = clip.x + clip.w - center.x - 1;
        int u = ox + left * c - y * s;
        int v = oy + y * c + left * s;
        for (int x = left; x <= right; ++x, u += c, v += s) {
            if ((unsigned)u >= (unsigned)w * 256 || (unsigned)v >= (unsigned)h * 256) continue;
            uint8_t color = pixels[(v >> 8) * w + (u >> 8)];
            if (color) V_DrawPoint((ivec2_t){center.x + x, center.y + y}, color);
        }
    }
}

/* 0x81b12..0x81baf draws the terrain's three palette indices in a
 * two-by-two square. Factor equal rows of the five tables at 0x115e32. */
static void draw_grain(int world, unsigned terrain, ivec2_t at) {
    static const uint8_t row[] = {
         0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 7, 7,
         8, 7, 9, 6,10,10, 0,11,12,12,13,14,12,15,14,14,
        14,14,14, 6, 6,14,16,16,17,16,16,11,14, 6, 6,14,
        14, 6,14,18,18, 6, 6, 6,14,14,14,19,10,10,14,14,
        14,14,14
    };
    static const uint32_t colors[][Z_WORLDS] = {
        {0x8f8e8d,0x5f5d5b,0x8f8e8c,0xf4f2f0,0xd6d8dc},
        {0x595857,0x84dedc,0x575654,0xd6d8da,0x575654},
        {0x8f8e8d,0x5f5d5b,0x8f8e8c,0xf3e8f0,0xd6d8dc},
        {0x9f9e9c,0xfaf7f1,0xd8dc80,0x7d7a78,0xf2f102},
        {0x8f8e8d,0x8e8e8e,0x8e8e8e,0x8e8e8e,0x8e8e8e},
        {0x5f2d9e,0x5f2d9e,0x5f2d9e,0x5f2d9e,0x5f2d9e},
        {0x8e8e8e,0x8e8e8e,0x8e8e8e,0x8e8e8e,0x8e8e8e},
        {0x575757,0x575757,0x575757,0x575757,0x575757},
        {0x5c5a58,0x5c5a58,0xff0000,0xff0000,0xff0000},
        {0xc48f8d,0x9e9c9a,0xeae8e6,0x585654,0x8e8c8a},
        {0xff0000,0xff0000,0xff0000,0xff0000,0xff0000},
        {0xeceae8,0x84dedc,0x575554,0xf3f154,0xc6c8ca},
        {0xe8e8e8,0xe8e8e8,0xe8e8e8,0xe8e8e8,0xe8e8e8},
        {0x5c5a58,0xe8e8e8,0x5c5a58,0x5c5a58,0x5c5a58},
        {0x5c5a58,0x5c5a58,0x5c5a58,0x5c5a58,0x5c5a58},
        {0xd5d5d5,0xd5d5d5,0xd5d5d5,0xd5d5d5,0xd5d5d5},
        {0x9f9e9c,0xfaf7f1,0xd8dc80,0xd0d2d4,0xf2f102},
        {0x9f9e9c,0xfaf7f1,0xd8dc80,0x585654,0xf2f102},
        {0x8f8e8d,0x8f8e8d,0x8f8e8d,0x8f8e8d,0x8f8e8d},
        {0x8e8e8e,0x5f5d5b,0x8f8e8c,0xf4f2f0,0xd6d8dc}
    };
    if ((unsigned)world >= Z_WORLDS || terrain >= sizeof(row)) return;
    uint32_t c = colors[row[terrain]][world];
    if (c >> 16 == 0xff) return;
    V_DrawPoint(at, c >> 16);
    V_DrawPoint((ivec2_t){at.x + 1, at.y}, c >> 8);
    V_DrawPoint((ivec2_t){at.x, at.y + 1}, c >> 8);
    V_DrawPoint((ivec2_t){at.x + 1, at.y + 1}, c);
}

bool Z_DrawEffect(const level_t *map, const mobj_t *effect, const spritecache_t *cache, ivec2_t center) {
    if (effect->type_id == MT_INHABITANT_BURST || effect->type_id == MT_IMPACT_FRAGMENT) {
        const zdebris_t *d = &effect->z.debris;
        const zmap_t *native = map->native_data;
        if (!d->ticks || !native) return true;
        if (d->kind == Z_FRAGMENT_CHIP) return false;
        if (d->kind == Z_FRAGMENT_SOIL || d->kind == Z_FRAGMENT_DROP) {
            draw_grain(native->world, d->sprite, center);
            return true;
        }
        const spritesheet_t *sheet = R_CacheLookup(cache, sprnames[SPR_RSC]);
        int frame = effect->core.frame;
        if (!sheet || frame < 0 || frame >= sheet->numimages || !sheet->images[frame].indices ||
            d->scale < 16 || d->scale > 47) return true;
        irect_t r = sheet->cells[frame].rect;
        /* 0x47251 adds half the width to both top-left coordinates. */
        center.y += r.w / 2 - r.h / 2;
        draw_rotated(sheet->images[frame].indices, r.w, r.h, center,
                     (uint8_t)(d->ticks * d->rotation), d->scale);
        return true;
    }
    if (effect->type_id != MT_BULLET || effect->z.water.sprite != Z_LASER_FRAME) return false;
    zmap_t *native = map->native_data;
    int slot = effect->z.water.bullet_slot - 1;
    if (!native || slot < 0 || slot >= Z_BULLET_SLOTS) return true;
    irect_t clip = V_GetClip();
    if (center.x + 8 < clip.x || center.y + 8 < clip.y ||
        center.x - 8 > clip.x + clip.w || center.y - 8 > clip.y + clip.h) return true;
    const spritesheet_t *sheet = R_CacheLookup(cache, sprnames[SPR_RSC]);
    if (!sheet || sheet->numimages <= Z_LASER_FRAME + 1) return true;
    /* The constructor clears +0x19. Only a visible draw flips that byte.
     * Keep the phase outside saved or hashed simulation state. */
    bool phase = native->laser[slot].id != effect->id || !native->laser[slot].phase;
    int frame = Z_LASER_FRAME + phase;
    if (!sheet->images[frame].indices || sheet->cells[frame].rect.w != 16 ||
        sheet->cells[frame].rect.h != 16) return true;
    native->laser[slot].id = effect->id;
    native->laser[slot].phase = phase;
    draw_rotated(sheet->images[frame].indices, 16, 16, center, laser_angle(effect), 17);
    return true;
}
