#include "d2k_local.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

enum { MAX_MAPS = 512, PAGE_ROWS = 10 };
typedef struct { char path[512], name[128]; } mapentry_t;
static mapentry_t maps[MAX_MAPS];
static int map_count, page;
static char data_root[1024], launch_path[512];
static app_t *menu_app;
static menu_t picker;
static menuitem_t picker_items[PAGE_ROWS + 7];

static void open_picker(int campaign);

static void show_title(menu_t *menu) {
    (void)menu;
    menu_t *title = G_ControlPanel(menu_app, level.width > 0);
    title->app = menu_app;
    M_SetupNextMenu(title);
}

static int compare_maps(const void *a, const void *b) {
    return strcasecmp(((const mapentry_t *)a)->name, ((const mapentry_t *)b)->name);
}

static void scan_maps(const char *directory, int campaign) {
    char path[1536];
    M_PathJoin(path, sizeof(path), data_root, directory);
    map_count = 0;
    if (!D2K_ResolvePath(path, true)) return;
    DIR *dir = opendir(path);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir)) && map_count < MAX_MAPS) {
        size_t len = strlen(entry->d_name);
        if (len < 5 || strcasecmp(entry->d_name + len - 4, ".map") ||
            len >= sizeof(maps[0].name)) continue;
        if (campaign >= 0 && (D2K_CampaignSide(entry->d_name) >= 0) != (campaign != 0)) continue;
        char file[1536];
        M_PathJoin(file, sizeof(file), path, entry->d_name);
        struct stat st;
        if (stat(file, &st) || !S_ISREG(st.st_mode)) continue;
        int n = snprintf(maps[map_count].path, sizeof(maps[0].path), "%s/%s", directory, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(maps[0].path)) continue;
        snprintf(maps[map_count].name, sizeof(maps[0].name), "%s", entry->d_name);
        ++map_count;
    }
    closedir(dir);
    qsort(maps, (size_t)map_count, sizeof(maps[0]), compare_maps);
}

static void choose_map(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action != MA_ACTIVATE || item->id < 0 || item->id >= map_count) return;
    snprintf(launch_path, sizeof(launch_path), "%s", maps[item->id].path);
    menumap = launch_path;
    M_ClearMenus();
}

static void page_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action != MA_ACTIVATE) return;
    page += item->id;
    open_picker(-1);
}

static void back_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_ACTIVATE) show_title(menu);
}

static menuitem_t *add_item(menuitemkind_t kind, irect_t rect, const char *text) {
    menuitem_t *item = &picker_items[picker.numitems++];
    *item = (menuitem_t){.kind = kind, .rect = rect, .visible = true,
        .enabled = kind == MI_BUTTON, .align = MALIGN_CENTER,
        .ink = 0xffffdda0u, .link = -1};
    snprintf(item->text, sizeof(item->text), "%s", text);
    return item;
}

static void open_picker(int campaign) {
    static bool is_campaign;
    if (campaign >= 0) {
        is_campaign = campaign != 0;
        scan_maps(is_campaign ? "Missions" : "Data/Maps", is_campaign ? -1 : 0);
        if (is_campaign && !map_count) scan_maps("Data/Maps", 1);
        page = 0;
    }
    memset(&picker, 0, sizeof(picker));
    picker.items = picker_items;
    picker.app = menu_app;
    picker.modal = true;
    picker.escape = show_title;
    add_item(MI_STATIC, (irect_t){120, 45, 400, 390}, "")->fill = 0xff241a11u;
    add_item(MI_STATIC, (irect_t){140, 55, 360, 28}, is_campaign ? "CAMPAIGN MISSIONS" : "SKIRMISH MAPS");
    if (!map_count) add_item(MI_STATIC, (irect_t){140, 180, 360, 25}, "NO MAPS FOUND");
    for (int i = 0; i < PAGE_ROWS && page * PAGE_ROWS + i < map_count; ++i) {
        int index = page * PAGE_ROWS + i;
        menuitem_t *item = add_item(MI_BUTTON, (irect_t){155, 90 + i * 27, 330, 23}, maps[index].name);
        item->id = index;
        item->fill = 0xff49321du;
        item->color = 0xffd9a85fu;
        item->routine = choose_map;
    }
    menuitem_t *prev = add_item(MI_BUTTON, (irect_t){150, 375, 95, 25}, "PREVIOUS");
    prev->id = -1; prev->enabled = page > 0; prev->routine = page_action;
    prev->fill = 0xff49321du; prev->color = 0xffd9a85fu;
    menuitem_t *next = add_item(MI_BUTTON, (irect_t){395, 375, 95, 25}, "NEXT");
    next->id = 1; next->enabled = (page + 1) * PAGE_ROWS < map_count; next->routine = page_action;
    next->fill = 0xff49321du; next->color = 0xffd9a85fu;
    menuitem_t *back = add_item(MI_BUTTON, (irect_t){265, 400, 110, 25}, "BACK");
    back->fill = 0xff49321du; back->color = 0xffd9a85fu; back->routine = back_action;
    M_SimpleControlPanel(&picker);
    picker.escape = show_title;
    M_SetupNextMenu(&picker);
}

static void pick_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action == MA_ACTIVATE) open_picker(item->id);
}

static menuitem_t items[] = {
    {.kind = MI_STATIC, .visible = true, .rect = {190,125,260,250}, .fill = 0xff241a11u},
    {.kind = MI_STATIC, .visible = true, .rect = {200,135,240,30}, .text = "DUNE 2000",
     .ink = 0xffffdda0u, .align = MALIGN_CENTER},
    {.kind = MI_BUTTON, .id = 1, .visible = true, .enabled = true, .rect = {220,175,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "CAMPAIGN MISSIONS",
     .align = MALIGN_CENTER, .routine = pick_action},
    {.kind = MI_BUTTON, .id = 0, .visible = true, .enabled = true, .rect = {220,215,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "SKIRMISH MAPS",
     .align = MALIGN_CENTER, .routine = pick_action},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,255,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "MULTIPLAYER",
     .align = MALIGN_CENTER, .routine = M_MenuMultiplayer},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,295,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "RESUME GAME",
     .align = MALIGN_CENTER, .routine = M_MenuBeginLevel},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,335,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "QUIT GAME",
     .align = MALIGN_CENTER, .routine = M_MenuQuitGame},
};
static menu_t gamemenu = {.items = items, .numitems = sizeof(items) / sizeof(*items)};

bool G_InitMenus(app_t *app, const char *root) {
    menu_app = app;
    snprintf(data_root, sizeof(data_root), "%s", root && *root ? root : g_game_default_root);
    return true;
}

menu_t *G_ControlPanel(app_t *app, bool inlevel) {
    menu_app = app;
    items[5].visible = items[5].enabled = inlevel;
    items[0].rect.h = inlevel ? 250 : 210;
    items[6].rect.y = inlevel ? 335 : 295;
    return M_SimpleControlPanel(&gamemenu);
}

void G_ShutdownMenus(void) {
}
