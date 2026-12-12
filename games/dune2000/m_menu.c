#include "d2k_local.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

enum { MAX_MAPS = 512, PAGE_ROWS = 10, PICK_MOVIES = 2 };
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

static void scan_files(const char *directory, const char *extension, int campaign) {
    char path[1536];
    M_PathJoin(path, sizeof(path), data_root, directory);
    map_count = 0;
    if (!D2K_ResolvePath(path, true)) return;
    DIR *dir = opendir(path);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir)) && map_count < MAX_MAPS) {
        size_t len = strlen(entry->d_name);
        if (len < 5 || strcasecmp(entry->d_name + len - 4, extension) ||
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

static void scan_maps(const char *directory, int campaign) {
    scan_files(directory, ".map", campaign);
}

#ifdef RTS_VQA
static bool have_movies;

static void choose_movie(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE || item->id < 0 || item->id >= map_count) return;
    char path[1024];
    M_PathJoin(path, sizeof(path), data_root, maps[item->id].path);
    if (D2K_ResolvePath(path, false) && I_PlayVqa(menu->app, path, snd_volume) < 0)
        menu->app->running = false;
}

/* text.uib carries the localized movie names, with two length-prefixed
 * strings per record. Resolve only files named by this installation. */
static char intro[2][1024];

static bool movie_path(const char *key, char path[1024]) {
    M_PathJoin(path, 1024, data_root, "Data/UI_DATA/text.uib");
    blob_t text;
    if (!D2K_ResolvePath(path, false) || !W_ReadFile(path, &text)) return false;
    bool found = false;
    uint32_t rows = text.size >= 4 ? read_u32_le(text.bytes) : 0;
    size_t pos = 4;
    for (uint32_t i = 0; i < rows && pos + 2 <= text.size; ++i) {
        size_t k = read_u16_le(text.bytes + pos);
        pos += 2;
        if (!k || pos + k + 2 > text.size) break;
        const char *name = (const char *)text.bytes + pos;
        pos += k;
        size_t n = read_u16_le(text.bytes + pos);
        pos += 2;
        if (!n || pos + n > text.size) break;
        const char *value = (const char *)text.bytes + pos;
        pos += n;
        if (name[k - 1] || strcmp(name, key)) continue;
        if (n > 1 && n <= 9 && !value[n - 1] &&
            strspn(value, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == n - 1) {
            M_PathJoin(path, 1024, data_root, M_va("Movies/%s.VQA", M_Upper(M_va("%s", value))));
            found = D2K_ResolvePath(path, false);
        }
        break;
    }
    W_FreeFile(&text);
    return found;
}

static void replay_intro(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action == MA_ACTIVATE && I_PlayVqa(menu->app, intro[item->id], snd_volume) < 0)
        menu->app->running = false;
}
#endif

static void choose_map(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action != MA_ACTIVATE || item->id < 0 || item->id >= map_count) return;
    snprintf(launch_path, sizeof(launch_path), "%s", maps[item->id].path);
#ifdef RTS_VQA
    int side = D2K_CampaignSide(launch_path);
    if (!netgame && side >= 0) {
        static const char *const houses[] = {"atreides", "harkonnen", "ordos"};
        char path[1024];
        const char *key = M_va("mve_briefing_%s%c", houses[side], M_FileName(launch_path)[1]);
        if (movie_path(key, path) && I_PlayVqa(menu->app, path, snd_volume) < 0) {
            menu->app->running = false;
            return;
        }
    }
#endif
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
    static int mode;
    if (campaign >= 0) {
        mode = campaign;
        if (mode == PICK_MOVIES) scan_files("Movies", ".vqa", -1);
        else if (mode) {
            scan_maps("Missions", -1);
            if (!map_count) scan_maps("Data/Maps", 1);
        } else scan_maps("Data/Maps", 0);
        page = 0;
    }
    const char *title = mode == PICK_MOVIES ? "MOVIES" : mode ? "CAMPAIGN MISSIONS" : "SKIRMISH MAPS";
    memset(&picker, 0, sizeof(picker));
    picker.items = picker_items;
    picker.app = menu_app;
    picker.modal = true;
    picker.escape = show_title;
    add_item(MI_STATIC, (irect_t){120, 45, 400, 390}, "")->fill = 0xff241a11u;
    add_item(MI_STATIC, (irect_t){140, 55, 360, 28}, title);
    if (!map_count) add_item(MI_STATIC, (irect_t){140, 180, 360, 25}, mode == PICK_MOVIES ? "NO MOVIES FOUND" : "NO MAPS FOUND");
    for (int i = 0; i < PAGE_ROWS && page * PAGE_ROWS + i < map_count; ++i) {
        int index = page * PAGE_ROWS + i;
        menuitem_t *item = add_item(MI_BUTTON, (irect_t){155, 90 + i * 27, 330, 23}, maps[index].name);
        item->id = index;
        item->fill = 0xff49321du;
        item->color = 0xffd9a85fu;
        item->routine = choose_map;
#ifdef RTS_VQA
        if (mode == PICK_MOVIES) item->routine = choose_movie;
#endif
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

static void net_back(app_t *app) {
    menu_app = app;
    show_title(NULL);
}

static int net_count(void) { return map_count; }
static const char *net_path(int index) { return maps[index].path; }
static const char *net_title(int index) { return maps[index].name; }

static int net_players(int index) {
    const char *name = maps[index].name;
    return name[0] >= '2' && name[0] <= '8' && !strncasecmp(name + 1, "play", 4) ? name[0] - '0' : 2;
}

static const char *net_house(int index) {
    static const char *const houses[] = {"Atreides", "Harkonnen", "Ordos"};
    return (unsigned)index < 3 ? houses[index] : NULL;
}

static void multiplayer(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (level.width) { M_StartMessage("Leave the current game first."); return; }
    scan_maps("Data/Maps", 0);
    if (!map_count) {
        M_MenuMultiplayer(menu, item, action);
        return;
    }
    netui_t ui = {.back = net_back, .map_count = net_count, .map_path = net_path,
                  .map_title = net_title, .map_players = net_players, .max_players = MAXPLAYERS,
                  .race_count = 3, .race_name = net_house};
    M_NetOpen(menu->app, &ui);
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
     .align = MALIGN_CENTER, .routine = multiplayer},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,295,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "RESUME GAME",
     .align = MALIGN_CENTER, .routine = M_MenuBeginLevel},
    {.kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {220,335,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "QUIT GAME",
     .align = MALIGN_CENTER, .routine = M_MenuQuitGame},
#ifdef RTS_VQA
    {.kind = MI_BUTTON, .id = 0, .rect = {220,335,95,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "INTRO 1",
     .align = MALIGN_CENTER, .routine = replay_intro},
    {.kind = MI_BUTTON, .id = 1, .rect = {325,335,95,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "INTRO 2",
     .align = MALIGN_CENTER, .routine = replay_intro},
    {.kind = MI_BUTTON, .id = PICK_MOVIES, .rect = {220,375,200,30},
     .fill = 0xff49321du, .color = 0xffd9a85fu, .ink = 0xffffdda0u, .text = "MOVIES",
     .align = MALIGN_CENTER, .routine = pick_action},
#endif
};
static menu_t gamemenu = {.items = items, .numitems = sizeof(items) / sizeof(*items)};

bool G_InitMenus(app_t *app, const char *root) {
    menu_app = app;
    snprintf(data_root, sizeof(data_root), "%s", root && *root ? root : g_game_default_root);
#ifdef RTS_VQA
    scan_files("Movies", ".vqa", -1);
    have_movies = map_count != 0;
    for (int i = 0; i < 2; ++i)
        if (!movie_path(i ? "mve_intro2" : "mve_intro1", intro[i])) intro[i][0] = 0;
#endif
    return true;
}

menu_t *G_ControlPanel(app_t *app, bool inlevel) {
    menu_app = app;
    items[5].visible = items[5].enabled = inlevel;
    items[0].rect.h = inlevel ? 250 : 210;
    items[6].rect.y = inlevel ? 335 : 295;
#ifdef RTS_VQA
    for (int i = 0; i < 2; ++i) {
        items[7+i].visible = items[7+i].enabled = !inlevel && intro[i][0];
        if (items[7+i].visible) items[0].rect.h = 250;
    }
    items[9].visible = items[9].enabled = !inlevel && have_movies;
    if (items[9].visible) items[0].rect.h = 290;
#endif
    return M_SimpleControlPanel(&gamemenu);
}

void G_ShutdownMenus(void) {
}
