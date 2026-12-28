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
    int slope = (b.x - a.x) * 256 / (b.y - a.y);
    return a.x + ((bias + slope * (y - a.y)) >> 8);
}

/* ZED.EXE 0x3d1b4. Rotate the padded source corners, then inverse-map
 * each visible row with the independently truncated reciprocal scale. */
static void draw_tracer(const uint8_t *pixels, ivec2_t center, int angle) {
    enum { SCALE = 17, HALF = 8, PAD = 2 };
    static const ivec2_t corners[] = {
        {-HALF, -HALF}, {HALF + PAD, -HALF},
        {HALF + PAD, HALF + PAD}, {-HALF, HALF + PAD}
    };
    double radians = angle * (acos(-1.0) / 128);
    int sine = (int)lround(256 * sin(radians)), cosine = (int)lround(256 * cos(radians));
    int s = sine * SCALE / 16, c = cosine * SCALE / 16;
    ivec2_t p[4];
    for (int i = 0; i < 4; ++i) {
        ivec2_t v = corners[(angle / 64 + i) & 3];
        p[i].x = (v.x * c + v.y * s + 128) >> 8;
        p[i].y = (v.y * c - v.x * s + 128) >> 8;
    }
    s = sine * 16 / SCALE;
    c = cosine * 16 / SCALE;
    /* 0x3cbc5 puts two rows and columns before the picture. 0x3d6d9
     * adds two fixed-point units after the half-pixel origin. */
    const int origin = (HALF - PAD) * 256 + 128 + 2;
    for (int y = p[1].y; y <= p[3].y; ++y) {
        int left = edge(y, p[1], p[0], p[3], 128);
        int right = edge(y, p[1], p[2], p[3], -127);
        if (left >= right) continue;
        int u = origin + left * c - y * s;
        int v = origin + y * c + left * s;
        for (int x = left; x <= right; ++x, u += c, v += s) {
            if ((unsigned)u >= 16 * 256 || (unsigned)v >= 16 * 256) continue;
            uint8_t color = pixels[(v >> 8) * 16 + (u >> 8)];
            if (color) V_DrawPoint((ivec2_t){center.x + x, center.y + y}, color);
        }
    }
}

bool Z_DrawLaser(const level_t *map, const mobj_t *effect, const spritecache_t *cache, ivec2_t center) {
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
    draw_tracer(sheet->images[frame].indices, center, laser_angle(effect));
    return true;
}
