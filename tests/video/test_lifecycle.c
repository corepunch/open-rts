#define _POSIX_C_SOURCE 200809L
#include "t_local.h"
#include <unistd.h>

#define CHECK(c) RTS_CHECK(c, "video lifecycle", #c)

static int frames;
static bool matched;

/* The video test build redirects only i_video.c's present call here. */
void SDLCALL CaptureFrame(SDL_Renderer *renderer) {
    int w, h;
    matched = false;
    ++frames;
    if (!SDL_GetRendererOutputSize(renderer, &w, &h) && w == screens[0].w && h == screens[0].h) {
        size_t count = (size_t)w * h;
        uint32_t *pixels = malloc(count * sizeof(*pixels));
        if (pixels && !SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, pixels, w * 4)) {
            matched = true;
            for (size_t i = 0; i < count; ++i) {
                uint32_t expected = vpalette[screens[0].pixels[i]];
                if ((pixels[i] ^ expected) & 0xffffff) {
                    fprintf(stderr, "Pixel %zu,%zu: got %08x, expected %08x\n",
                            i % w, i / w, pixels[i], expected);
                    matched = false;
                    break;
                }
            }
        }
        free(pixels);
    }
    SDL_RenderPresent(renderer);
}

/* Opt in on a real display with an indexed screenshot from the game. */
static int accelerated(const char *path) {
    SDL_Surface *bmp = SDL_LoadBMP(path);
    CHECK(bmp && bmp->format->format == SDL_PIXELFORMAT_INDEX8);
    app_t app = {.win = {bmp->w, bmp->h}};
    CHECK(I_InitGraphics(&app, bmp->w, bmp->h, true, false));
    SDL_RendererInfo info;
    CHECK(!SDL_GetRendererInfo(app.renderer, &info) && (info.flags & SDL_RENDERER_ACCELERATED));
    uint32_t palette[256] = {0};
    for (int i = 0; i < bmp->format->palette->ncolors; ++i) {
        SDL_Color color = bmp->format->palette->colors[i];
        palette[i] = 0xff000000u | (color.r << 16) | (color.g << 8) | color.b;
    }
    I_SetPalette(palette);
    for (int frame = 0; frame < 3; ++frame) {
        if (frame == 2) {
            SDL_Event event = {.type = SDL_RENDER_DEVICE_RESET};
            I_GraphicsEvent(&event);
        }
        /* Pan across tile boundaries to catch stale or repeated uploads. */
        int shift = (frame * 37) % bmp->w;
        for (int y = 0; y < bmp->h; ++y) {
            uint8_t *dst = screens[0].pixels + (size_t)y * bmp->w;
            const uint8_t *src = (uint8_t *)bmp->pixels + (size_t)y * bmp->pitch;
            memcpy(dst, src + shift, bmp->w - shift);
            memcpy(dst + bmp->w - shift, src, shift);
        }
        I_FinishUpdate();
        CHECK(frames == frame + 1 && matched);
    }
    printf("PASS: %s, %d accelerated %dx%d frames matched every indexed pixel\n",
           info.name, frames, bmp->w, bmp->h);
    SDL_FreeSurface(bmp);
    I_ShutdownGraphics();
    return 0;
}

static int screenshot_bmp(void) {
    char path[] = "/tmp/open-rts-indexed-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    uint32_t palette[256];
    for (unsigned i = 0; i < 256; ++i)
        palette[i] = 0xff000000u | (i << 16) | ((255 - i) << 8) | (i ^ 0x55);
    I_SetPalette(palette);
    V_AllocScreen(3, 2);
    uint8_t bmp[54 + 256 * 4 + 8];
    bool ok = screens[0].pixels != NULL;
    if (ok) {
        memcpy(screens[0].pixels, (uint8_t[]){1,2,3,4,5,6}, 6);
        ok = I_SaveScreenshot(path);
    }
    V_FreeScreen();
    FILE *file = ok ? fopen(path, "rb") : NULL;
    ok = file && fread(bmp, 1, sizeof(bmp), file) == sizeof(bmp) && fgetc(file) == EOF;
    if (file) fclose(file);
    CHECK(unlink(path) == 0);
    CHECK(ok && bmp[0] == 'B' && bmp[1] == 'M');
    CHECK(read_u32_le(bmp + 2) == sizeof(bmp) && read_u32_le(bmp + 10) == 54 + 256 * 4);
    CHECK(read_u32_le(bmp + 18) == 3 && read_u32_le(bmp + 22) == 2);
    CHECK(read_u16_le(bmp + 28) == 8 && read_u32_le(bmp + 30) == 0);
    for (int i = 0; i < 256; ++i)
        CHECK(read_u32_le(bmp + 54 + i * 4) == (palette[i] & 0xffffff));
    CHECK(!memcmp(bmp + 54 + 256 * 4, (uint8_t[]){4,5,6,0,1,2,3,0}, 8));
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--accelerated")) return accelerated(argv[2]);
    CHECK(argc == 1);
    RTS_RUN(screenshot_bmp());
    app_t app = {.win = {64, 64}};
    CHECK(I_InitGraphics(&app, 64, 64, true, true));
    uint32_t palette[256];
    for (int i = 0; i < 256; ++i) palette[i] = 0xff000000u | (unsigned)i * 0x010101u;
    I_SetPalette(palette);
    memset(screens[0].pixels, 77, (size_t)screens[0].w * screens[0].h);
    I_FinishUpdate();
    CHECK(frames == 1 && matched);

    SDL_Event event = {.type = SDL_APP_WILLENTERBACKGROUND};
    I_GraphicsEvent(&event);
    memset(screens[0].pixels, 88, (size_t)screens[0].w * screens[0].h);
    I_FinishUpdate();
    CHECK(frames == 1);
    event.type = SDL_RENDER_DEVICE_RESET;
    I_GraphicsEvent(&event);
    event.type = SDL_APP_DIDENTERFOREGROUND;
    I_GraphicsEvent(&event);
    I_FinishUpdate();
    CHECK(frames == 2 && matched);
    // A second reset must also recreate the texture from the indexed framebuffer.
    event.type = SDL_RENDER_DEVICE_RESET;
    I_GraphicsEvent(&event);
    I_FinishUpdate();
    CHECK(frames == 3 && matched);
    I_ShutdownGraphics();
    puts("PASS: background blocks presentation; device reset preserves indexed pixels");
    return 0;
}
