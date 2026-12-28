#include "engine.h"

/* Engine fallback screen; native front-end reproduction is still pending. */
enum { PANEL, TITLE, START_GAME, SKIRMISH, MULTIPLAYER, QUIT_GAME };
static void open_skirmish(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_ACTIVATE) M_OpenSkirmish(menu, NULL);
}

static menuitem_t items[] = {
    {.kind = MI_STATIC, .visible = true, .rect = {200,165,240,180}, .fill = 0xff0c1216u},
    {.kind = MI_STATIC, .visible = true, .rect = {200,170,240,30}, .text = "7TH LEGION", .align = MALIGN_CENTER},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,205,200,30},
     .fill = 0xff18242du, .color = 0xffdce6dcu, .text = "START GAME", .align = MALIGN_CENTER, .routine = M_MenuBeginLevel},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,240,200,30},
     .fill = 0xff18242du, .color = 0xffdce6dcu, .text = "SKIRMISH", .align = MALIGN_CENTER, .routine = open_skirmish},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,275,200,30},
     .fill = 0xff18242du, .color = 0xffdce6dcu, .text = "MULTIPLAYER", .align = MALIGN_CENTER, .routine = M_MenuMultiplayer},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,310,200,30},
     .fill = 0xff18242du, .color = 0xffdce6dcu, .text = "QUIT GAME", .align = MALIGN_CENTER, .routine = M_MenuQuitGame},
};
static menu_t gamemenu = {.items = items, .numitems = sizeof(items) / sizeof(*items)};

bool G_InitMenus(app_t *app, const char *root) {
    (void)app; (void)root;
    return true;
}

menu_t *G_ControlPanel(app_t *app, bool inlevel) {
    (void)app;
    items[SKIRMISH].visible = !inlevel;
    return M_SimpleControlPanel(&gamemenu);
}

void G_ShutdownMenus(void) {
}
