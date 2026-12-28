#include "engine.h"
#include "i_platform.h"

/* The front end is the game's screens and the engine's loop over them: the
 * game builds the screen Escape opens; the engine routes input to whichever
 * screen is open, ticks and draws it. */
bool menuactive;
bool menuerror;
bool menuleave;
bool menuinlevel;
const char *menumap;
menu_t *currentmenu;

/* A local setup is consumed once, when the chosen map spawns its sides.
 * The match then owns its factions (actors) and difficulty (income scale). */
static struct {
    const char *path;
    int races[2], ai_level;
} pending_skirmish;

void M_CommitSkirmish(const char *path, int human_race, int ai_race, int ai_level) {
    pending_skirmish.path = menumap = path;
    pending_skirmish.races[0] = human_race;
    pending_skirmish.races[1] = ai_race;
    pending_skirmish.ai_level = ai_level;
}

bool M_TakeSkirmish(const char *path, level_t *map, int races[2]) {
    const char *selected = pending_skirmish.path;
    pending_skirmish.path = NULL;
    if (!selected || !map || !path || netgame || strcmp(M_FileName(path), M_FileName(selected))) return false;
    if (races) memcpy(races, pending_skirmish.races, sizeof(pending_skirmish.races));
    map->income_scale[1] = pending_skirmish.ai_level == AI_LEVEL_PLUS ? AI_PLUS_INCOME : 0;
    return true;
}

void M_SetupNextMenu(menu_t *menu) {
    if (currentmenu) {
        currentmenu->dropdown = NULL;
        currentmenu->held = currentmenu->keyheld = NULL;
    }
    currentmenu = menu;
    menuactive = menu != NULL;
}

void M_ClearMenus(void) {
    menuactive = false;
    if (currentmenu) {
        currentmenu->dropdown = NULL;
        currentmenu->held = currentmenu->keyheld = NULL;
    }
    I_StopTextInput();
}

bool M_Init(app_t *app, const char *root) {
    menuactive = menuerror = false;
    pending_skirmish.path = NULL;
    M_StopMessage();
    menumap = NULL;
    currentmenu = NULL;
    return G_InitMenus(app, root);
}

void M_StartControlPanel(app_t *app) {
    if (menuactive) return;
    menuinlevel = level.width > 0;
    menu_t *menu = G_ControlPanel(app, menuinlevel);
    if (!menu || menuerror) return;
    menu->app = app;
    M_SetupNextMenu(menu);
    app->dragging_select = false;
    app->selection_rect = (irect_t){0};
}

bool M_Responder(app_t *app, const SDL_Event *event, bool inlevel) {
    if (event->type == SDL_QUIT) { app->running = false; return true; }
    if (event->type == SDL_WINDOWEVENT) return false;
    if (!menuactive) {
        if (event->type != SDL_KEYDOWN || event->key.keysym.sym != SDLK_ESCAPE) return false;
        if (!event->key.repeat) M_StartControlPanel(app);
        return true;
    }
    menuinlevel = inlevel;
    return !currentmenu || M_MenuResponder(currentmenu, app, event);
}

void M_Ticker(void) {
    if (!menuactive || !currentmenu) {
        /* Dark Colony loops a hum while a screen is open. */
        S_StopUISound(UI_SOUND_SCREEN);
        return;
    }
    if (currentmenu->ticker) currentmenu->ticker(currentmenu);
    else M_MenuTicker(currentmenu);
}

void M_Drawer(const app_t *app) {
    (void)app;
    if (menuactive && currentmenu) M_MenuDrawer(currentmenu);
}

void M_Shutdown(void) {
    if (currentmenu) M_ClearMenus();
    G_ShutdownMenus();
    M_StopMessage();
    menuactive = false;
    menumap = NULL;
    currentmenu = NULL;
}

/* ── the fallback front end ─────────────────────────────────────────────── */

static void close_menu(menu_t *menu) {
    (void)menu;
    M_ClearMenus();
}

static void menu_escape(menu_t *menu) {
    if (level.width) close_menu(menu);
}

void M_MenuBeginLevel(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    if (!level.width && !netgame) menumap = g_game_default_map;
    close_menu(menu);
}

void M_MenuQuitGame(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    menu->app->running = false;
    close_menu(menu);
}

/* Local two-seat skirmish setup. */

enum {
    SK_PANEL, SK_TITLE, SK_HUMAN, SK_HUMAN_RACE, SK_COMPUTER, SK_COMPUTER_RACE,
    SK_LEVEL_LABEL, SK_LEVEL, SK_MAP_LABEL, SK_MAP_PREV, SK_MAP_NAME, SK_MAP_NEXT,
    SK_START, SK_BACK, SK_ITEM_COUNT
};

static menu_t skirmish_menu;
static menuitem_t skirmish_items[SK_ITEM_COUNT];
static menu_t *skirmish_parent;
static netui_t skirmish_maps;
static bool skirmish_default_map;
static int skirmish_map, skirmish_human_race, skirmish_ai_race, skirmish_level;

static void skirmish_action(menu_t *menu, menuitem_t *item, menuaction_t action);

static const char *skirmish_level_row(const menuitem_t *item, int row) {
    (void)item;
    return row == 1 ? "Plus" : "Normal";
}

static const char *skirmish_race_row(const menuitem_t *item, int row) {
    (void)item;
    if (skirmish_maps.race_name && row >= 0 && row < skirmish_maps.race_count) {
        const char *name = skirmish_maps.race_name(row);
        if (name && name[0]) return name;
    }
    return "Faction";
}

static int skirmish_map_count(void) {
    if (skirmish_default_map) return 1;
    int count = skirmish_maps.map_count ? skirmish_maps.map_count() : 0;
    return count > 0 ? count : 1;
}

static const char *skirmish_map_path(int index) {
    if (skirmish_default_map || !skirmish_maps.map_path || !skirmish_maps.map_count ||
        index < 0 || index >= skirmish_maps.map_count()) return g_game_default_map;
    const char *path = skirmish_maps.map_path(index);
    return path && path[0] ? path : g_game_default_map;
}

static void skirmish_refresh_map(void) {
    int count = skirmish_map_count();
    if (skirmish_map < 0) skirmish_map = 0;
    if (skirmish_map >= count) skirmish_map = count - 1;
    const char *title = NULL;
    if (!skirmish_default_map && skirmish_maps.map_title && skirmish_maps.map_count &&
        skirmish_map < skirmish_maps.map_count())
        title = skirmish_maps.map_title(skirmish_map);
    if (!title || !title[0]) title = M_FileName(skirmish_map_path(skirmish_map));
    snprintf(skirmish_items[SK_MAP_NAME].text, sizeof(skirmish_items[SK_MAP_NAME].text), "%s",
             title && title[0] ? title : "Default Map");
}

static menuitem_t *skirmish_add(int id, menuitemkind_t kind, irect_t rect, const char *text) {
    menuitem_t *item = &skirmish_items[id];
    memset(item, 0, sizeof(*item));
    item->id = id;
    item->kind = kind;
    item->rect = rect;
    item->visible = item->enabled = true;
    item->fill = kind == MI_STATIC ? 0 : 0xff18242du;
    item->color = 0xffdce6dcu;
    item->ink = 0xffffe84au;
    item->align = kind == MI_STATIC ? MALIGN_LEFT | MALIGN_VCENTER : MALIGN_CENTER;
    if (text) snprintf(item->text, sizeof(item->text), "%s", text);
    return item;
}

static menuitem_t *skirmish_dropdown(int id, irect_t rect,
                                     const char *(*row)(const menuitem_t *, int),
                                     int rows, int value) {
    menuitem_t *item = skirmish_add(id, MI_DROPDOWN, rect, "");
    item->row = row;
    item->rows = rows;
    item->value = value;
    item->row_height = rect.h;
    item->popup_rows = rows > 8 ? 8 : 0;
    item->routine = skirmish_action;
    return item;
}

static menuitem_t *skirmish_button(int id, irect_t rect, const char *text, SDL_Keycode key) {
    menuitem_t *item = skirmish_add(id, MI_BUTTON, rect, text);
    item->hotkey = key;
    item->routine = skirmish_action;
    return item;
}

static void skirmish_back(void) {
    if (skirmish_parent) M_SetupNextMenu(skirmish_parent);
    else M_ClearMenus();
}

static void skirmish_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action == MA_CHANGE) {
        if (item->id == SK_HUMAN_RACE) skirmish_human_race = item->value;
        else if (item->id == SK_COMPUTER_RACE) skirmish_ai_race = item->value;
        else if (item->id == SK_LEVEL) skirmish_level = item->value;
        return;
    }
    if (action != MA_ACTIVATE) return;
    switch (item->id) {
    case SK_MAP_PREV:
        skirmish_map = (skirmish_map + skirmish_map_count() - 1) % skirmish_map_count();
        skirmish_refresh_map();
        break;
    case SK_MAP_NEXT:
        skirmish_map = (skirmish_map + 1) % skirmish_map_count();
        skirmish_refresh_map();
        break;
    case SK_START:
        M_CommitSkirmish(skirmish_map_path(skirmish_map), skirmish_human_race,
                         skirmish_ai_race, skirmish_level ? AI_LEVEL_PLUS : AI_LEVEL_NORMAL);
        M_ClearMenus();
        break;
    case SK_BACK:
        skirmish_back();
        break;
    default:
        (void)menu;
        break;
    }
}

static void skirmish_escape(menu_t *menu) {
    (void)menu;
    skirmish_back();
}

void M_OpenSkirmish(menu_t *parent, const netui_t *maps) {
    skirmish_parent = parent;
    skirmish_default_map = maps == NULL;
    memset(&skirmish_maps, 0, sizeof(skirmish_maps));
    if (maps) skirmish_maps = *maps;
    skirmish_map = 0;
    skirmish_human_race = 0;
    skirmish_ai_race = skirmish_maps.race_count > 1 ? 1 : 0;
    skirmish_level = 0;

    memset(&skirmish_menu, 0, sizeof(skirmish_menu));
    memset(skirmish_items, 0, sizeof(skirmish_items));
    skirmish_menu.items = skirmish_items;
    skirmish_menu.numitems = SK_ITEM_COUNT;
    skirmish_menu.modal = true;
    skirmish_menu.size = (isize2_t){640, 480};
    skirmish_menu.app = parent ? parent->app : NULL;
    skirmish_menu.escape = skirmish_escape;
    skirmish_menu.itemOn = SK_START;
    skirmish_menu.palette = parent ? parent->palette : NULL;

    skirmish_add(SK_PANEL, MI_STATIC, (irect_t){94, 72, 452, 336}, "")->fill = 0xff0c1216u;
    skirmish_items[SK_PANEL].border = 0xff5a3c14u;
    menuitem_t *title = skirmish_add(SK_TITLE, MI_STATIC, (irect_t){118, 94, 404, 38}, "SKIRMISH SETUP");
    title->align = MALIGN_CENTER;
    title->ink = 0xffffe84au;

    skirmish_add(SK_HUMAN, MI_STATIC, (irect_t){126, 158, 120, 30}, "Human");
    skirmish_add(SK_COMPUTER, MI_STATIC, (irect_t){126, 208, 160, 30}, "Computer");
    skirmish_add(SK_LEVEL_LABEL, MI_STATIC, (irect_t){126, 258, 160, 30}, "Computer level");
    skirmish_add(SK_MAP_LABEL, MI_STATIC, (irect_t){126, 308, 80, 30}, "Map");

    bool races = skirmish_maps.race_count >= 2 && skirmish_maps.race_name;
    if (races) {
        skirmish_dropdown(SK_HUMAN_RACE, (irect_t){292, 158, 222, 30}, skirmish_race_row,
                          skirmish_maps.race_count, skirmish_human_race);
        skirmish_dropdown(SK_COMPUTER_RACE, (irect_t){292, 208, 222, 30}, skirmish_race_row,
                          skirmish_maps.race_count, skirmish_ai_race);
    } else {
        skirmish_add(SK_HUMAN_RACE, MI_STATIC, (irect_t){292, 158, 222, 30}, "Player 1");
        skirmish_add(SK_COMPUTER_RACE, MI_STATIC, (irect_t){292, 208, 222, 30}, "Player 2");
    }
    skirmish_dropdown(SK_LEVEL, (irect_t){292, 258, 222, 30}, skirmish_level_row, 2, skirmish_level);
    if (skirmish_map_count() > 1) {
        skirmish_button(SK_MAP_PREV, (irect_t){222, 308, 38, 30}, "<", SDLK_LEFTBRACKET);
        skirmish_button(SK_MAP_NEXT, (irect_t){476, 308, 38, 30}, ">", SDLK_RIGHTBRACKET);
    }
    skirmish_add(SK_MAP_NAME, MI_STATIC, (irect_t){266, 308, 204, 30}, "")->align = MALIGN_CENTER;
    skirmish_button(SK_START, (irect_t){224, 354, 92, 32}, "START", SDLK_RETURN);
    skirmish_button(SK_BACK, (irect_t){324, 354, 92, 32}, "BACK", SDLK_ESCAPE);

    skirmish_items[SK_MAP_NAME].fill = 0xff18242du;
    skirmish_items[SK_MAP_NAME].ink = 0xffffe84au;
    skirmish_refresh_map();
    M_SetupNextMenu(&skirmish_menu);
}

/* A table with a Begin Level button: it resumes inside a level. */
menu_t *M_SimpleControlPanel(menu_t *menu) {
    /* Before any level loads there is no palette to match the menu's colours
     * into, so boot uses a 6x7x6 colour cube with a grey tail. */
    static uint32_t boot_palette[256];
    if (!boot_palette[255]) {
        for (int i = 0; i < 252; ++i)
            boot_palette[i] = 0xff000000u | (uint32_t)(i / 42 * 51) << 16 |
                              (uint32_t)(i / 6 % 7 * 255 / 6) << 8 | (uint32_t)(i % 6 * 51);
        for (int i = 252; i < 256; ++i)
            boot_palette[i] = 0xff000000u | (uint32_t)(i - 251) * 0x333333u;
    }
    if (!level.width && !menu->palette) menu->palette = boot_palette;
    else if (level.width && menu->palette == boot_palette) menu->palette = NULL;
    menu->modal = true;
    menu->escape = menu_escape;
    menu->held = NULL;
    menu->itemOn = -1;
    for (int i = 0; i < menu->numitems; ++i) {
        menuitem_t *item = &menu->items[i];
        if (item->routine == M_MenuBeginLevel)
            snprintf(item->text, sizeof(item->text), "%s", level.width ? "RESUME GAME" : "START GAME");
        if (menu->itemOn < 0 && item->visible && item->enabled && item->kind != MI_STATIC)
            menu->itemOn = i;
    }
    return menu;
}
