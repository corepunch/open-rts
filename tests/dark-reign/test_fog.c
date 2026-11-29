#include "t_local.h"

#define CHECK(c) RTS_CHECK(c, "Dark Reign fog", #c)

int main(void) {
    G_InitGame();
    level.width = level.height = 5;
    CHECK(P_InitSight());
    uint32_t visible = SIGHT_EXPLORED | level.sight.allies[consoleplayer];

    uint32_t palette[256] = {0};
    palette[1] = 0xffffffffu;
    I_SetPalette(palette);
    uint8_t black = V_NearestIndex(0xff000000u);
    CHECK(black != 1);

    app_t app = {.win = {640, 480}, .cell = {24, 24}, .cam = {16, 40}};
    V_AllocScreen(app.win.w, app.win.h);
    CHECK(screens[0].pixels && gameinfo->draw_fog);
    tileset_t tiles = {0};
    ivec2_t center = {64, 88};
    const ivec2_t corners[] = {{0, 0}, {22, 0}, {0, 22}, {22, 22}};

    for (int fog = 1; fog <= 2; ++fog) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                for (int i = 0; i < 25; ++i) level.sight.cells[i] = visible;
                level.sight.cells[L_Index(&level, 2 + dx, 2 + dy)] =
                    fog == 1 ? SIGHT_EXPLORED : 0;
                memset(screens[0].pixels, 1, (size_t)app.win.w * app.win.h);
                gameinfo->draw_fog(&app, &level, &tiles);

                for (int i = 0; i < 4; ++i) {
                    int corner_dx = corners[i].x ? 1 : -1;
                    int corner_dy = corners[i].y ? 1 : -1;
                    int expected = (dx == 0 || dx == corner_dx) &&
                                   (dy == 0 || dy == corner_dy) ? fog * 2 : 0;
                    ivec2_t sample = ivec2_add(center, corners[i]);
                    int covered = 0;
                    for (int py = 0; py < 2; ++py)
                        for (int px = 0; px < 2; ++px)
                            covered += screens[0].pixels[(size_t)(sample.y + py) *
                                                        screens[0].w + sample.x + px] == black;
                    if (covered != expected)
                        fprintf(stderr, "fog=%d neighbor=(%d,%d) corner=(%d,%d) black=%d expected=%d\n",
                                fog, dx, dy, corner_dx, corner_dy, covered, expected);
                    CHECK(covered == expected);
                }
            }
        }
    }

    V_FreeScreen();
    P_FreeLevel(&level);
    puts("PASS: Dark Reign fog and shroud match all neighboring directions");
    return 0;
}
