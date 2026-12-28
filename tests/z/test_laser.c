#include "t_local.h"
#include "engine.h"
#include "z_local.h"
#include "info.h"

#define CHECK(c) RTS_CHECK(c, "Z Laser", #c)

static uint32_t digest(const uint8_t *pixels, int size) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < size; ++i) h = (h ^ pixels[i]) * 16777619u;
    return h;
}

static spritecache_t cache;
static void render(mobj_t *shot, int camera_x) {
    app_t app = {.win = {32,32}, .cell = {16,16}, .cam = {camera_x,0}, .cinematic_view = true};
    R_DrawThings(&app, &shot, 1, NULL, &cache, gameinfo, 0);
}

static uint32_t draw(mobj_t *shot, int camera_x) {
    memset(screens[0].pixels, 0, 32 * 32);
    render(shot, camera_x);
    return digest(screens[0].pixels, 32 * 32);
}

static mobj_t *tracer(void) {
    mobj_t *shot = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(1,1), 0), MT_BULLET);
    if (!shot) return NULL;
    shot->traits |= MF_RENDERABLE;
    shot->z.water.bullet_slot = 1;
    shot->z.water.sprite = Z_LASER_FRAME;
    return shot;
}

static void aim(mobj_t *shot, int x, int y) {
    shot->z.water.direction = (ivec2_t){(x > 0) - (x < 0), (y > 0) - (y < 0)};
    shot->z.water.vertical = abs(y) > abs(x);
    shot->z.water.major = shot->z.water.vertical ? abs(y) : abs(x);
    shot->z.water.minor = shot->z.water.vertical ? abs(x) : abs(y);
}

/* Optional LEVEL20 VESA bank captures. Transparent pixels retain the
 * original background, including any pixels under the priming draw. */
static int compare_bank(mobj_t *shot, int sample, const blob_t *before, const blob_t *after) {
    for (int phase = 0; phase < 2; ++phase) {
        int start = (32 + 40 * phase - 16) * 640 + 52 + 48 * sample - 16;
        for (int y = 0; y < 32; ++y)
            memcpy(screens[0].pixels + 32 * y, before->bytes + start + 640 * y, 32);
        render(shot, 0);
        for (int y = 0; y < 32; ++y) {
            if (memcmp(screens[0].pixels + 32 * y, after->bytes + start + 640 * y, 32)) {
                fprintf(stderr, "Retail Laser mismatch at sample %d phase %d row %d\n", sample, phase, y);
                return 1;
            }
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    blob_t before = {0}, after = {0};
    CHECK(argc == 1 || argc == 3);
    if (argc == 3) {
        CHECK(W_ReadFile(argv[1], &before) && before.size == 65536);
        CHECK(W_ReadFile(argv[2], &after) && after.size == 65536);
    }
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {.data_root = "data/Z"};
    CHECK(model && rts_game_model_load(model, &config));
    CHECK(R_InitSprites(config.data_root, &level, NULL, 0, &cache));
    const spritesheet_t *rsc = R_CacheLookup(&cache, "SPRITES.RSC");
    CHECK(rsc && rsc->numimages > 1365);
    for (int f = 1364; f <= 1365; ++f)
        CHECK(rsc->cells[f].rect.w == 16 && rsc->cells[f].rect.h == 16 && rsc->images[f].indices);
    CHECK(digest(rsc->images[1364].indices, 256) == 0x86124805u);
    CHECK(digest(rsc->images[1365].indices, 256) == 0x0d634b85u);
    V_AllocScreen(32, 32);
    CHECK(screens[0].pixels);
    I_SetPalette(rsc->source_palette);
    mobj_t *shot = tracer();
    CHECK(shot);

    /* Row spans from 0x3d1b4 checked against 20 retail VESA draws.
     * Each FNV-1a covers the centered 32x32 indexed frame over zero. */
    static const struct { int dx, dy; uint32_t first, second; } samples[] = {
        { 0,-1, 0x3feb6b3f, 0xf56d599b}, { 1,-2, 0xb9ee15fa, 0xc9484820},
        { 1,-1, 0xd7c2dff5, 0xc0943786}, { 2,-1, 0xaec7aa41, 0xa4adc3b0},
        { 1, 0, 0xecce9211, 0xd7c1edc9}, { 1, 1, 0xc983dcf5, 0x56498474},
        { 0, 1, 0x6fb2264b, 0x5516222f}, {-1, 1, 0x766a1ecd, 0x49724afa},
        {-1, 0, 0xa1c9a511, 0xc0c43448}, {-1,-1, 0xfed26efd, 0x21b9a730},
    };
    for (size_t i = 0; i < sizeof(samples) / sizeof(*samples); ++i) {
        aim(shot, samples[i].dx, samples[i].dy);
        uint32_t hash = G_Consistency();
        CHECK(draw(shot, 0) == samples[i].first);
        CHECK(draw(shot, 64) == 0x1f116dc5u); /* Empty frame. Phase must hold. */
        CHECK(draw(shot, 0) == samples[i].second);
        if (argc == 3) RTS_RUN(compare_bank(shot, (int)i, &before, &after));
        CHECK(G_Consistency() == hash);
    }
    if (argc == 3) {
        W_FreeFile(&before);
        W_FreeFile(&after);
        puts("PASS: 20 retail VESA crops, 20480 indexed pixels");
    }
    aim(shot, 0, -1);
    CHECK(draw(shot, 0) == samples[0].first);
    P_RemoveMobj(shot);
    shot = tracer();
    CHECK(shot);
    aim(shot, 0, -1);
    CHECK(draw(shot, 0) == samples[0].first);
    V_FreeScreen();
    R_FreeSpriteCache(&cache);
    rts_game_model_destroy(model);
    puts("PASS: Z Laser native frames, rotation, clipping, slot reuse and simulation isolation");
    return 0;
}
