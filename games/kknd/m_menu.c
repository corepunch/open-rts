#define _DEFAULT_SOURCE
#include "engine.h"
#include <stdio.h>
#include <string.h>

/* The CD's two-player maps supplement the stock multiplayer setup. */
enum { PANEL, TITLE, START, FACTION, PREVIOUS, NEXT, MISSION, LAN, MLTI, PREV_CLIP, PLAY_CLIP, NEXT_CLIP, SKIRMISH, QUIT };
enum { MISSIONS = 15, MULTI_MAPS = 10 };
static char data_dir[1024], missions[2][MISSIONS][40], multiplayer[MULTI_MAPS][40];
static int mission_count[2], map_count, side, mission, clip_count;
static void action(menu_t *menu, menuitem_t *item, menuaction_t a);

#define BUTTON(id_, x_, y_, w_, title_, key_) \
    {.id = id_, .kind = MI_BUTTON, .visible = true, .enabled = true, .rect = {x_,y_,w_,30}, \
     .fill = 0xff18242du, .color = 0xffdce6dcu, .text = title_, .hotkey = key_, .align = MALIGN_CENTER, .routine = action}

static menuitem_t items[] = {
    {.kind = MI_STATIC, .visible = true, .rect = {190,98,260,324}, .fill = 0xff0c1216u},
    {.kind = MI_STATIC, .visible = true, .rect = {200,102,240,30}, .text = "KKND", .align = MALIGN_CENTER},
    BUTTON(START, 210, 216, 220, "START GAME", SDLK_s),
    BUTTON(FACTION, 210, 136, 220, "SURVIVORS", SDLK_c),
    BUTTON(PREVIOUS, 210, 176, 44, "PREV", SDLK_p),
    BUTTON(NEXT, 386, 176, 44, "NEXT", SDLK_n),
    {.kind = MI_STATIC, .visible = true, .rect = {254,176,132,30}, .align = MALIGN_CENTER},
    BUTTON(LAN, 210, 256, 220, "MULTIPLAYER", SDLK_m),
    BUTTON(MLTI, 330, 256, 100, "MLTI LAN 2P", SDLK_l),
    BUTTON(PREV_CLIP, 210, 296, 44, "PREV", SDLK_LEFTBRACKET),
    BUTTON(PLAY_CLIP, 262, 296, 116, "INTRO", SDLK_i),
    BUTTON(NEXT_CLIP, 386, 296, 44, "NEXT", SDLK_RIGHTBRACKET),
    BUTTON(SKIRMISH, 210, 336, 220, "SKIRMISH", SDLK_k),
    BUTTON(QUIT, 210, 376, 220, "QUIT GAME", SDLK_q),
};
#undef BUTTON
static menu_t gamemenu = {.items = items, .numitems = sizeof(items) / sizeof(*items)};

static const char *faction(int race) { return race ? "Evolved" : "Survivors"; }
static int maps(void) { return map_count; }
static const char *map_path(int i) { return multiplayer[i]; }
static const char *map_title(int i) { return M_FileName(multiplayer[i]); }
static void back(app_t *app) { gamemenu.app = app; M_SetupNextMenu(&gamemenu); }

static void labels(void) {
    snprintf(items[FACTION].text, sizeof(items[FACTION].text), "%s", faction(side));
    snprintf(items[MISSION].text, sizeof(items[MISSION].text), "%s", M_FileName(missions[side][mission]));
}

static bool available(const char *relative) {
    char path[1200];
    M_PathJoin(path, sizeof(path), data_dir, relative);
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

#ifdef RTS_VBC
static const char *const movies[] = {"FMV/INTRO.VBC", "FMV/SURVOUT.VBC", "FMV/EVOLVOUT.VBC", "FMV/MH_FMV.VBC"};
static const char *clips[sizeof(movies) / sizeof(*movies)];
static int clip;

static void select_clip(int step) {
    if (!clip_count) return;
    clip = (clip + step + clip_count) % clip_count;
    const char *name = M_FileName(clips[clip]);
    snprintf(items[PLAY_CLIP].text, sizeof(items[PLAY_CLIP].text), "%.*s", (int)strcspn(name, "."), name);
}

static int movie(app_t *app, const char *name) {
    char path[1200];
    M_PathJoin(path, sizeof(path), data_dir, name);
    int status = I_PlayVbc(app, path, nosound ? 0 : gamesettings.sound * 10);
    if (status < 0) app->running = false;
    return status;
}
#endif

static void action(menu_t *menu, menuitem_t *item, menuaction_t a) {
    if (a != MA_ACTIVATE) return;
    if (item->id == QUIT) { M_MenuQuitGame(menu, item, a); return; }
    if (level.width) { M_ClearMenus(); return; }
    switch (item->id) {
    case START:
        if (!mission_count[side]) { M_MenuBeginLevel(menu, item, a); break; }
#ifdef RTS_VBC
        {
            char name[64];
            const char *file = M_FileName(missions[side][mission]);
            snprintf(name, sizeof(name), "FMV/HEAD%c%.2s.VBC", side ? 'M' : 'S', file + 5);
            if (available(name) && movie(menu->app, name) < 0) return;
        }
#endif
        menumap = missions[side][mission];
        M_ClearMenus();
        break;
    case FACTION:
        if (mission_count[!side]) { side = !side; mission = 0; labels(); }
        break;
    case PREVIOUS:
    case NEXT:
        if (mission_count[side]) {
            mission = (mission + mission_count[side] + (item->id == NEXT ? 1 : -1)) % mission_count[side];
            labels();
        }
        break;
    case LAN:
        M_MenuMultiplayer(menu, item, a);
        break;
    case SKIRMISH:
    case MLTI: {
        if (!map_count) break;
        netui_t ui = {.back = back, .map_count = maps, .map_path = map_path, .map_title = map_title,
                      .max_players = 2, .race_count = 2, .race_name = faction};
        if (item->id == SKIRMISH) M_OpenSkirmish(menu, &ui);
        else M_NetOpen(menu->app, &ui);
        break;
    }
#ifdef RTS_VBC
    case PREV_CLIP:
    case NEXT_CLIP:
        select_clip(item->id == NEXT_CLIP ? 1 : -1);
        break;
    case PLAY_CLIP:
        if (clip_count && movie(menu->app, clips[clip]) == 0) M_StartMessage("Movie unavailable");
        break;
#endif
    }
}

bool G_InitMenus(app_t *app, const char *root) {
    (void)app;
    snprintf(data_dir, sizeof(data_dir), "%s", root && *root ? root : g_game_default_root);
    mission_count[0] = mission_count[1] = map_count = mission = 0;
    for (int set = 0; set < 3; ++set) {
        char (*list)[40] = set == 2 ? multiplayer : missions[set];
        int *count = set == 2 ? &map_count : &mission_count[set];
        int limit = set == 2 ? MULTI_MAPS : MISSIONS;
        const char *prefix = set == 2 ? "MLTI" : set ? "MUTE" : "SURV";
        for (int i = 1; i <= limit; ++i) {
            snprintf(list[*count], 40, "LEVELS/640/%s_%02d.LVL", prefix, i);
            if (available(list[*count])) ++*count;
        }
    }
    side = !mission_count[0] && mission_count[1];
    if (mission_count[side]) labels();
#ifdef RTS_VBC
    clip = clip_count = 0;
    for (size_t i = 0; i < sizeof(movies) / sizeof(*movies); ++i)
        if (available(movies[i])) clips[clip_count++] = movies[i];
    select_clip(0);
#endif
    return true;
}

menu_t *G_ControlPanel(app_t *app, bool inlevel) {
    (void)app;
    strcpy(items[START].text, inlevel ? "RESUME GAME" : "START GAME");
    bool selection = !inlevel && mission_count[side] > 0;
    for (int i = FACTION; i <= MISSION; ++i) items[i].visible = selection;
    items[FACTION].enabled = mission_count[!side] > 0;
    items[LAN].visible = !inlevel;
    items[LAN].rect.w = map_count ? 112 : 220;
    items[SKIRMISH].visible = items[MLTI].visible = !inlevel && map_count > 0;
    items[PLAY_CLIP].visible = !inlevel && clip_count > 0;
    items[PLAY_CLIP].rect = clip_count > 1 ? (irect_t){262,296,116,30} : (irect_t){210,296,220,30};
    items[PREV_CLIP].visible = items[NEXT_CLIP].visible = !inlevel && clip_count > 1;
    return M_SimpleControlPanel(&gamemenu);
}

void G_ShutdownMenus(void) {
}
