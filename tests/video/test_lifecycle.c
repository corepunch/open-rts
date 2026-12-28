#define _POSIX_C_SOURCE 200809L
#include "t_local.h"
#include <unistd.h>

#define CHECK(c) RTS_CHECK(c, "video lifecycle", #c)

static uint32_t pixel(SDL_Renderer *renderer) {
    uint32_t value = 0;
    SDL_Rect area = {0, 0, 1, 1};
    if (SDL_RenderReadPixels(renderer, &area, SDL_PIXELFORMAT_ARGB8888, &value, sizeof(value)))
        return 0;
    return value;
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

int main(void) {
    RTS_RUN(screenshot_bmp());
    app_t app = {.win = {64, 64}};
    CHECK(I_InitGraphics(&app, 64, 64, true, true));
    uint32_t palette[256];
    for (int i = 0; i < 256; ++i) palette[i] = 0xff000000u | (unsigned)i * 0x010101u;
    I_SetPalette(palette);
    memset(screens[0].pixels, 77, (size_t)screens[0].w * screens[0].h);
    I_FinishUpdate();
    CHECK(pixel(app.renderer) == palette[77]);

    SDL_Event event = {.type = SDL_APP_WILLENTERBACKGROUND};
    I_GraphicsEvent(&event);
    memset(screens[0].pixels, 88, (size_t)screens[0].w * screens[0].h);
    I_FinishUpdate();
    CHECK(pixel(app.renderer) == palette[77]);
    event.type = SDL_RENDER_DEVICE_RESET;
    I_GraphicsEvent(&event);
    event.type = SDL_APP_DIDENTERFOREGROUND;
    I_GraphicsEvent(&event);
    I_FinishUpdate();
    CHECK(pixel(app.renderer) == palette[88]);
    // A second reset must also recreate the texture from the indexed framebuffer.
    event.type = SDL_RENDER_DEVICE_RESET;
    I_GraphicsEvent(&event);
    I_FinishUpdate();
    CHECK(pixel(app.renderer) == palette[88]);
    I_ShutdownGraphics();
    puts("PASS: background blocks presentation; device reset preserves indexed pixels");
    return 0;
}
