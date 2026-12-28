#define _DEFAULT_SOURCE
#include "engine.h"
#include "i_platform.h"
#include "warcraft-2.h"
#include "w2_local.h"
#include "w_media.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* Native dialog geometry comes from REZDAT linked records; assets come from
 * its GFUs and bitmaps. Callback dispatch and dynamic contents belong here.
 *
 * Both campaigns offer a mission list. In-game popups are the REZDAT dialogs
 * named by the game menu's result switch. Screens are built when opened.
 * A popup over a level leaves the background empty so the map shows; the
 * front end uses the title, or the dimmed title behind a full-screen page.
 * A mission briefing uses that mission's MAINDAT introscreen. */

static void replay_intro(menu_t *menu, menuitem_t *item, menuaction_t action);
static void return_to_game(menu_t *menu, menuitem_t *item, menuaction_t action);
static void end_scenario(menu_t *menu, menuitem_t *item, menuaction_t action);
static void single_player(menu_t *menu, menuitem_t *item, menuaction_t action);
static void single_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void result_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void show_credits(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_options(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_help_menu(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_objectives(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_end_menu(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_save(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_load(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_multiplayer(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_briefing(void);
static bool return_to_net;
static void open_engine_net(void);

static w2_menu_art_t art;
/* The briefing button borrows the widget pixels and reads them in the
 * introscreen palette. art.widgets keeps palette 14 for the menus. */
static spritesheet_t brief_button;

static void replay_intro(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
#ifdef RTS_SMACKER
    if (!W2_Clip(menu->app, 0, true)) M_StartMessage("Introduction unavailable.");
#else
    (void)menu;
    M_StartMessage("The introduction is not played in this build.");
#endif
}

static void return_to_game(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_ACTIVATE && level.width) M_ClearMenus();
    (void)menu;
}

static void end_scenario(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu; (void)item;
    if (action != MA_ACTIVATE) return;
    menuleave = true;
    M_ClearMenus();
}

static void game_escape(menu_t *menu) {
    (void)menu;
    if (level.width) M_ClearMenus();
}

static int side(void) {
    const w2_pud_t *pud = level.native_data;
    if (!pud || consoleplayer < 0 || consoleplayer >= 16) return 0;
    return pud->sides[consoleplayer] == 1 ? 1 : 0;
}

/* A button's cells are runs of three equal-size frames: disabled, normal,
 * pressed. Menus take the last run, the chrome drawn for palette 14.
 * `first` takes the earliest run. On a 106×28 button that run is indices
 * 0x06–0x0e: a gray bevel in introscreen palettes 367 and 368, VGA blue
 * in palette 14. The briefing picture uses 367/368. */
static bool widget_cells(const spritesheet_t *sheet, isize2_t size, bool first,
                         int *normal, int *pressed) {
    if (!sheet) return false;
    int found = -1;
    for (int i = 0; i + 2 < sheet->numimages; ++i) {
        bool run = true;
        for (int k = 0; k < 3; ++k)
            run = run && sheet->cells[i + k].rect.w == size.w && sheet->cells[i + k].rect.h == size.h;
        if (!run) continue;
        found = i;
        if (first) break;
        i += 2;
    }
    if (found < 0) return false;
    *normal = found + 1;
    *pressed = found + 2;
    return true;
}

static void bind_widget(menuitem_t *item, const spritesheet_t *sheet, int normal, int pressed) {
    item->sheet = sheet && sheet->numimages > pressed ? sheet : NULL;
    item->opaque = true;
    item->disabled_look = true;
    item->release = true;
    item->font = art.font.sprite.numimages ? &art.font : NULL;
    /* Yellow text with a white hotkey letter; all white under the pointer,
     * and pressed text sits one pixel right and down. */
    item->ink = 0;
    item->hotkey_ink = 0xffffffffu;
    item->look[MS_NORMAL].palette = item->look[MS_DISABLED].palette = 1;
    item->look[MS_FOCUS].palette = item->look[MS_PUSHED].palette = 0;
    item->look[MS_PUSHED].shift = (ivec2_t){1, 1};
    item->align = MALIGN_CENTER;
    item->stretch = false;
    item->fill = item->sheet ? 0 : 0xff18242du;
    item->look[MS_NORMAL].cell = item->sheet ? normal : -1;
    item->look[MS_FOCUS].cell = item->sheet ? normal : -1;
    item->look[MS_PUSHED].cell = item->sheet ? pressed : -1;
    item->look[MS_DISABLED].cell = item->sheet && normal > 0 ? normal - 1 : -1;
    if (item->sheet) {
        irect_t r = item->sheet->cells[normal].rect;
        if (r.w != item->rect.w || r.h != item->rect.h) item->stretch = true;
    }
}

static void bind_button(menuitem_t *item, const spritesheet_t *sheet) {
    int normal = 0, pressed = 0;
    bool framed = widget_cells(sheet, (isize2_t){item->rect.w, item->rect.h}, false, &normal, &pressed);
    bind_widget(item, framed ? sheet : NULL, normal, pressed);
}

/* ── the front-end screens ───────────────────────────────────────────────── */

enum { SCREEN_ITEMS = 80, MAX_SCENARIOS = 128, MAX_SAVES = 64 };

typedef struct { menu_t menu; menuitem_t items[SCREEN_ITEMS]; } screen_t;

typedef struct { const char *text; int at, len; } label_t;
typedef struct { char path[1200]; saveinfo_t info; } saveentry_t;

static screen_t title_screen, game_screen, single_screen, campaign_screen, setup_screen, pick_screen, credits_screen, options_screen,
                result_screen, stats_screen, file_screen, dialog_screen, brief_screen;
static char data_root[1024];
static app_t *front_app;
static int        resources_mode, launch_resources;
static w2_setup_t custom_settings;
static bool       random_start;
static char launch_path[1200];
static struct { char file[1200]; char label[160]; w2_pud_info_t info; int archive; } entries[MAX_SCENARIOS];
static int entry_count;
/* The setup's scenario: a MAINDAT entry, or a file in the data directory. */
static struct { int archive; char file[1200]; char name[160]; } chosen;
static int scenario_type, size_filter;
static menu_t *options_return, *file_return;
static int button_race = 1; /* widget art of the screen being built; the front end is orc */
static saveentry_t saves[MAX_SAVES];
static int save_count, name_item;
static bool saving, picking_replay, record_games;
static char selected_replay[1200];

const char *W2_TakeReplay(void) {
    if (!selected_replay[0]) {
        return NULL;
    }
    static char path[sizeof(selected_replay)];
    memcpy(path, selected_replay, sizeof(path));
    selected_replay[0] = 0;
    return path;
}

const char *W2_RecordingPath(void) {
    if (!record_games || !D_UserDirectory()[0]) {
        return NULL;
    }
    static char path[1200];
    struct stat status;
    for (int i = 1; i <= 9999; ++i) {
        M_PathJoin(path, sizeof(path), D_UserDirectory(), M_va("game-%04d.ortsdemo", i));
        if (stat(path, &status) != 0 && errno == ENOENT) {
            return path;
        }
    }
    return NULL;
}
static char credits_text[3072], briefing_text[4096], objective_text[2048];
enum { NUM_RESOURCES = 4 };
/* local display and sound preferences never alter a peer's simulation */
static int saved_sound, saved_music, saved_speed, saved_cd, cd_volume = 10;
static int mouse_speed = 10, key_speed = 10;
static int speech_on = 1, ack_on = 1, building_on = 1, cd_music_on = 1;
static int mouse_style, fog_mode, map_info, show_tips = 1, key_page;
enum { CONFIRM_SURRENDER = 1, CONFIRM_RESTART, CONFIRM_MENU, CONFIRM_QUIT, CONFIRM_LOBBY, CONFIRM_CUSTOM };
bool  W2_ClassicMouse(void) {
    return mouse_style == 1;
}

bool  W2_MapTerrain(void)   {
    return !map_info;
}

bool  W2_Voice(int event) {
    if (event == SE_ACK || event == SE_ACK_ATTACK || event == SE_SELECT) {
        return ack_on;
    }
    return (event != SE_WORK_COMPLETE && event != SE_READY) || building_on;
}

float W2_ScrollSpeed(bool mouse) {
    return (mouse ? mouse_speed : key_speed) / 10.0f;
}

static int confirm_kind;
static bool brief_from_menu, brief_orc;
static int brief_level;

/* separate campaign progress from save slots. A missing or unwritable
 * directory leaves the current session playable. */
typedef struct {
    uint32_t version;
    int32_t  best[2][W2_LAST_LEVEL + 1];
    uint8_t  resume[2][2];
    uint8_t  difficulty;
    uint8_t  reserved[3];
} campaign_profile_t;

static campaign_profile_t profile;
static bool               russian;

static void load_profile(void) {
    profile = (campaign_profile_t){.version = 1, .difficulty = 2};
    if (!D_UserDirectory()[0]) {
        return;
    }
    char path[1200];
    M_PathJoin(path, sizeof(path), D_UserDirectory(), "campaign.bin");
    FILE *file = fopen(path, "rb");
    if (!file) {
        return;
    }
    campaign_profile_t saved;
    bool               valid = fread(&saved, sizeof(saved), 1, file) == 1 && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!valid || saved.version != 1 || saved.difficulty < 1 || saved.difficulty > 5) {
        return;
    }
    for (int race = 0; race < 2; ++race) {
        if (saved.resume[race][0] > W2_CAMPAIGN_LEVELS || saved.resume[race][1] > W2_PORTAL_LEVELS) {
            return;
        }
        for (int i = 1; i <= W2_LAST_LEVEL; ++i) {
            if (saved.best[race][i] < 0) {
                return;
            }
        }
    }
    profile = saved;
}

static void save_profile(void) {
    if (!D_UserDirectory()[0]) {
        return;
    }
    char path[1200], temporary[1200];
    M_PathJoin(path,      sizeof(path),      D_UserDirectory(), "campaign.bin");
    M_PathJoin(temporary, sizeof(temporary), D_UserDirectory(), "campaign.tmp");
    FILE *file = fopen(temporary, "wb");
    if (!file) {
        return;
    }
    bool ok = fwrite(&profile, sizeof(profile), 1, file) == 1;
    if (fclose(file) || !ok || rename(temporary, path)) {
        remove(temporary);
    }
}
static menu_t *dialog_return;
static char net_text[NETTEXT_COUNT][160];

/* Text comes from STRDAT when the data has it, and from the fallback if not. */
static label_t L(int entry, int index, const char *fallback) {
    static w2_text_t ring[16];
    static int next;
    w2_text_t *text = &ring[next++ & 15];
    if (w2_label(entry, index, text)) return (label_t){text->text, text->mark_at, text->mark_len};
    return (label_t){fallback, 0, 0};
}

static void apply_label(menuitem_t *item, label_t text) {
    snprintf(item->text, sizeof(item->text), "%s", text.text);
    item->mark_at = text.at;
    item->mark_len = text.len;
}

static const bitmapfont_t *large(void) { return art.font.sprite.numimages ? &art.font : NULL; }
static const bitmapfont_t *small(void) {
    return art.small_font.sprite.numimages ? &art.small_font : large();
}
static const bitmapfont_t *tiny(void) {
    return art.tiny_font.sprite.numimages ? &art.tiny_font : small();
}

static void show(menu_t *menu) {
    menu->app = front_app;
    M_SetupNextMenu(menu);
}

static void screen_begin(screen_t *screen, const spritesheet_t *background,
                         void (*escape)(menu_t *menu)) {
    memset(screen, 0, sizeof(*screen));
    screen->menu.items = screen->items;
    screen->menu.modal = true;
    screen->menu.itemOn = -1;
    screen->menu.escape = escape;
    screen->menu.drawitem = w2_draw_item;
    if (background && background->numimages) {
        screen->menu.background = background;
        screen->menu.palette = background->source_palette;
    }
}

static menuitem_t *screen_add(screen_t *screen, menuitemkind_t kind, irect_t rect) {
    int index = screen->menu.numitems < SCREEN_ITEMS ? screen->menu.numitems++ : SCREEN_ITEMS - 1;
    menuitem_t *item = &screen->items[index];
    memset(item, 0, sizeof(*item));
    item->kind = kind;
    item->rect = rect;
    item->visible = true;
    item->enabled = kind != MI_STATIC;
    item->link = -1;
    return item;
}

static bool append_scene(screen_t *screen, int entry, const spritesheet_t *panel) {
    int first = screen->menu.numitems, count;
    if (!w2_load_scene(data_root, entry, screen->items + first, SCREEN_ITEMS - first, &count)) {
        fprintf(stderr, "warcraft-2: cannot load native dialog %d\n", entry);
        return false;
    }
    screen->menu.numitems += count;
    for (int i = first + 1; i < screen->menu.numitems; ++i) {
        menuitem_t *item = &screen->items[i];
        unsigned rec = item->flags;
        for (int state = 0; state < MS_STATES; ++state) item->look[state].palette = 1;
        item->disabled_look = true;
        if (item->kind == MI_BUTTON) bind_button(item, &art.widgets[button_race]);
        else if (item->kind == MI_CHECK || item->kind == MI_SLIDER || item->kind == MI_LIST ||
                 item->kind == MI_DROPDOWN || item->kind == MI_SCROLLBAR || item->kind == MI_TEXTFIELD)
            item->sheet = &art.widgets[button_race];
        /* 0x0800 is MAINDAT 281, 0x0400 is 283, otherwise the dialog font 282. */
        item->font = rec & 0x0800 ? large() : rec & 0x0400 ? tiny() : small();
    }
    menuitem_t *window = &screen->items[first];
    window->sheet = panel && panel->numimages ? panel : NULL;
    window->opaque = true;
    for (int state = 0; state < MS_STATES; ++state) window->look[state].cell = window->sheet ? 0 : -1;
    return true;
}

static bool native_scene(screen_t *screen, int entry, const spritesheet_t *background,
                         const spritesheet_t *panel, void (*escape)(menu_t *)) {
    screen_begin(screen, background, escape);
    return append_scene(screen, entry, panel);
}

static void campaign_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void pick_action(menu_t *menu, menuitem_t *item, menuaction_t action);

static void open_title(void) {
    /* The front end's own first screen: G_ControlPanel builds it. */
    menu_t *title = G_ControlPanel(front_app, false);
    if (title) show(title);
}

static void open_single(void);
static void open_setup(void);
static void open_scenario(void);
static void open_file(bool save, menu_t *back);

static void escape_to_title(menu_t *menu) { (void)menu; open_title(); }
static void escape_to_single(menu_t *menu) { (void)menu; open_single(); }
static void escape_to_setup(menu_t *menu) { (void)menu; open_setup(); }

static const spritesheet_t *backdrop(void) { return &art.title; }

static void open_single(void) {
    button_race = 1;
    if (!native_scene(&single_screen, 6007, backdrop(), NULL, escape_to_title)) return;
    for (int i = 1; i < single_screen.menu.numitems; ++i) {
        menuitem_t *item = &single_screen.items[i];
        item->hotkey = item->id == 1 ? SDLK_n : item->id == 2 ? SDLK_l :
                       item->id == 3 ? SDLK_c : SDLK_ESCAPE;
        item->routine = single_action;
    }
    for (int i = 0; i < 2; ++i) {
        menuitem_t *item = screen_add(&single_screen, MI_BUTTON, (irect_t){208, 384 + 36 * i, 224, 28});
        item->id      = 20 + i;
        item->hotkey  = i ? SDLK_r : SDLK_p;
        item->routine = single_action;
        const char *en = i ? (record_games ? "Record games: On" : "Record games: Off") : "Replays";
        const char *ru = i ? (record_games ? "Запись игр: вкл" : "Запись игр: выкл") : "Повторы";
        G_EncodeText(item->text, sizeof(item->text), russian ? ru : en);
        bind_button(item, &art.widgets[1]);
    }
    show(&single_screen.menu);
}

static bool has_portal_campaign(void) {
    return art.expansion && w2_expansion_strings() && M_MenuFind(&campaign_screen.menu, 3) &&
           M_MenuFind(&campaign_screen.menu, 4);
}

static void open_campaign(void) {
    button_race = 1;
    if (!native_scene(&campaign_screen, 3043, backdrop(), NULL, escape_to_single)) return;
    for (int i = 1; i < campaign_screen.menu.numitems; ++i) {
        menuitem_t *item = &campaign_screen.items[i];
        if (item->kind != MI_BUTTON) continue;
        item->routine = campaign_action;
        if (item->id == 3 || item->id == 4) {
            item->enabled = has_portal_campaign();
            item->hotkey = item->id == 3 ? SDLK_r : SDLK_u;
        } else item->hotkey = item->id == 1 ? SDLK_o : item->id == 2 ? SDLK_h : SDLK_ESCAPE;
    }
    show(&campaign_screen.menu);
}

/* STRDAT keeps each campaign map's name: pairs of human then orc after the objectives. */
static void level_title(int level, bool orc, char *out, size_t size) {
    int first = w2_expansion_strings() ? 59 : 35;
    label_t title = L(STR_LEVELS, first + 2 * (level - 1) + (orc ? 1 : 0), "");
    snprintf(out, size, "%s", title.text[0] ? title.text : M_va("%d", level));
}

static int compare_entries(const void *a, const void *b) {
    return strcasecmp(((const char *)a), ((const char *)b)); /* file is the first member */
}

static const char *pick_row(const menuitem_t *item, int row) {
    (void)item;
    return row >= 0 && row < entry_count ? entries[row].label : "";
}

/* Dropdown choices: strings of one STRDAT table, in the native order. */
typedef struct { int entry, count; int index[8]; const char *fallback[8]; } choices_t;

static const char *choice_row(const menuitem_t *item, int row) {
    const choices_t *choices = item->userdata;
    if (!choices || row < 0 || row >= choices->count) return "";
    return L(choices->entry, choices->index[row], choices->fallback[row]).text;
}

/* Scenario picker contents (0x16ed4, 0x171bc, 0x173b4): single player offers
 * built-in and custom scenarios; Players is the multiplayer filter. */
static const choices_t scenario_types = {STR_SCENARIOS, 2, {0, 1}, {"Built-in scenario", "Custom scenario"}};
static const choices_t map_sizes = {STR_SCENARIOS, 5, {5, 6, 7, 8, 9},
                                    {"Any size", "32 x 32", "64 x 64", "96 x 96", "128 x 128"}};
/* Custom game setup dropdowns (0x14f70), by native control ID. */
static const choices_t setup_races = {STR_SETUP_VALUES, 3, {19, 20, 10}, {"Human", "Orc", "Map Default"}};
static const choices_t setup_opponents = {STR_SETUP_VALUES, 8, {10, 26, 27, 28, 29, 30, 31, 32},
    {"Map Default", "1 Opponent", "2 Opponents", "3 Opponents", "4 Opponents", "5 Opponents",
     "6 Opponents", "7 Opponents"}};
static const choices_t setup_resources = {STR_SETUP_VALUES, NUM_RESOURCES, {10, 11, 12, 13},
                                          {"Map Default", "Low", "Medium", "High"}};
static const choices_t setup_terrain = {STR_SETUP_VALUES, 4, {10, 21, 22, 23},
                                        {"Map Default", "Forest", "Winter", "Wasteland"}};
static const choices_t setup_units = {STR_SETUP_VALUES, 2, {10, 18}, {"Map Default", "One Peasant Only"}};
static const choices_t setup_placement = {STR_SETUP_VALUES, 2, {17, 16}, {"Random", "Fixed"}};

/* The native list and dropdown rows are REZDAT widget frames 45/46, one
 * frame high (0x5910c reads the row height from frame 45). */
static void native_rows(menuitem_t *item) {
    item->sheet = &art.widgets[1];
    item->disabled_look = true;
    item->row_height = art.widgets[1].numimages > 45 ? art.widgets[1].cells[45].rect.h : 18;
}

static void bind_choice(menuitem_t *item, const choices_t *choices, int value, menuroutine_t routine) {
    native_rows(item);
    item->routine = routine;
    item->row = choice_row;
    item->userdata = choices;
    item->rows = choices->count;
    item->value = value;
    item->popup_rows = 6;
}

static const char *difficulty_row(const menuitem_t *item, int row) {
    (void)item;
    static const char *const names[2][5] = {
        {"Easy", "Normal", "Hard", "Nightmare", "Hell"},
        /* легко, нормально, сложно, кошмар, ад in the CD's CP866 font */
        {"\x8b\xa5\xa3\xaa\xae", "\x8d\xae\xe0\xac\xa0\xab\xec\xad\xae", "\x91\xab\xae\xa6\xad\xae", "\x8a\xae\xe8\xac\xa0\xe0", "\x80\xa4"}
    };
    return (unsigned)row < 5 ? names[russian][row] : "";
}

static void        difficulty_change(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action == MA_CHANGE && (unsigned)item->value < 5) {
        profile.difficulty = (uint8_t)(item->value + 1);
        save_profile();
    }
}

static void        difficulty_choice(screen_t *s, irect_t caption, irect_t box) {
    menuitem_t *label = screen_add(s, MI_STATIC,   caption);
    menuitem_t *item  = screen_add(s, MI_DROPDOWN, box);
    snprintf(label->text, sizeof(label->text), "%s", russian ? "\x91\xab\xae\xa6\xad\xae\xe1\xe2\xec \x88\x88" : "AI Difficulty");
    native_rows(item);
    item->id         = 12;
    item->routine    = difficulty_change;
    item->row        = difficulty_row;
    item->rows       = 5;
    item->value      = profile.difficulty - 1;
    item->popup_rows = 5;
    item->font       = small();
}

/* Native player count: the slots a person plays (owner 5). */
static int scenario_players(const w2_pud_info_t *info) {
    int players = 0;
    for (int i = 0; i < 8; ++i) players += info->owners[i] == 5;
    return players;
}

/* 0x16e00: 32/64/96/128 are sizes 1..4; anything else matches every filter. */
static int size_index(const w2_pud_info_t *info) {
    return info->width == info->height && info->width % 32 == 0 && info->width <= 128 ? info->width / 32 : 0;
}

/* Built-in scenarios are MAINDAT 220..247 with names STRDAT 63/22..49
 * (0x17618). Custom ones are the data directory's *.PUD files, found as
 * plain files (0x177e8 searches with attribute 0) and named by their
 * lowercased file name (0x5f0d1). */
/* append keeps the scenarios already listed and adds only multi-person maps. */
static void scan_custom(bool append) {
    int base = entry_count;
    if (!append) entry_count = base = 0;
    DIR *dir = opendir(data_root);
    if (!dir) return;
    struct dirent *ent;
    while ((ent = readdir(dir)) && entry_count < MAX_SCENARIOS) {
        size_t len = strlen(ent->d_name);
        if (len < 5 || len >= sizeof(entries[0].file) || strcasecmp(ent->d_name + len - 4, ".pud")) continue;
        char path[1200];
        M_PathJoin(path, sizeof(path), data_root, ent->d_name);
        struct stat st;
        if (stat(path, &st) || !S_ISREG(st.st_mode)) continue;
        memset(&entries[entry_count], 0, sizeof(entries[0]));
        if (!w2_pud_info(path, &entries[entry_count].info)) continue;
        if (append && scenario_players(&entries[entry_count].info) < 2) continue;
        snprintf(entries[entry_count].file, sizeof(entries[0].file), "%s", ent->d_name);
        for (size_t i = 0; i <= len && i < sizeof(entries[0].label); ++i)
            entries[entry_count].label[i] = (char)tolower((unsigned char)ent->d_name[i]);
        ++entry_count;
    }
    closedir(dir);
    qsort(entries + base, (size_t)(entry_count - base), sizeof(entries[0]), compare_entries);
}

static void scan_builtin(void) {
    entry_count = 0;
    char path[1200];
    M_PathJoin(path, sizeof(path), data_root, "DATA/MAINDAT.WAR");
    w2_archive_t archive;
    if (!w2_archive_open(&archive, path)) return;
    for (int i = 0; i < W2_SCENARIOS; ++i) {
        w2_blob_t blob = {0};
        w2_pud_info_t info;
        bool ok = w2_archive_extract(&archive, W2_FIRST_SCENARIO + i, &blob) &&
                  w2_pud_info_bytes(blob.data, blob.size, &info);
        w2_blob_free(&blob);
        if (!ok) continue;
        memset(&entries[entry_count], 0, sizeof(entries[0]));
        entries[entry_count].info = info;
        entries[entry_count].archive = W2_FIRST_SCENARIO + i;
        snprintf(entries[entry_count].label, sizeof(entries[0].label), "%s",
                 L(STR_SCENARIOS, 22 + i, info.description).text);
        ++entry_count;
    }
    w2_archive_close(&archive);
}

static bool chosen_entry(int row) {
    return row >= 0 && row < entry_count &&
           (entries[row].archive ? entries[row].archive == chosen.archive :
                                   !chosen.archive && !strcasecmp(entries[row].file, chosen.file));
}

/* The setup's scenario line (0x13e84): the type, then the name. */
static void describe_choice(char *out, size_t size) {
    snprintf(out, size, "%s\n%s", L(STR_SETUP_VALUES, chosen.archive ? 0 : 1,
             chosen.archive ? "Built-in scenario" : "Custom scenario").text, chosen.name);
}

static void setup_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void pick_action(menu_t *menu, menuitem_t *item, menuaction_t action);

static const char *strategy_row(const menuitem_t *item, int row) {
    (void)item;
    return W2_OptionText(8, row);
}

/* MUDDAT 6001 uses race index 2 for the map default */
static void open_setup(void) {
    if (!chosen.name[0]) {
        scan_builtin();
        if (entry_count) {
            chosen.archive = entries[0].archive;
            snprintf(chosen.name, sizeof(chosen.name), "%s", entries[0].label);
        }
    }
    button_race = 1;
    screen_t *s = &setup_screen;
    if (!native_scene(s, 6001, backdrop(), NULL, escape_to_single)) return;
    difficulty_choice(s, (irect_t){400, 306, 180, 18}, (irect_t){404, 324, 180, 24});
    static const struct { int id; const choices_t *choices; } dropdowns[] = {
        {10, &setup_races}, {7, &setup_opponents}, {4, &setup_resources},
        {8, &setup_terrain}, {6, &setup_units}, {5, &setup_placement},
    };
    for (size_t i = 0; i < sizeof(dropdowns) / sizeof(dropdowns[0]); ++i) {
        menuitem_t *item = M_MenuFind(&s->menu, dropdowns[i].id);
        if (!item) continue;
        int value = 0;
        switch (dropdowns[i].id) {
        case 10: value = custom_settings.race ? custom_settings.race - 1 : 2; break;
        case  7: value = custom_settings.opponents; break;
        case  4: value = resources_mode; break;
        case  8: value = custom_settings.terrain; break;
        case  6: value = custom_settings.start; break;
        case  5: value = !random_start; break;
        }
        bind_choice(item, dropdowns[i].choices, value, setup_action);
        if (item->id == 5) {
            item->visible = true;
            item->rect    = (irect_t){44, 374, 124, 22};
            menuitem_t *caption = screen_add(s, MI_STATIC, (irect_t){40, 353, 154, 18});
            caption->font = small();
            G_EncodeText(caption->text, sizeof(caption->text), russian ? "Стартовые позиции" : "Start locations");
        }
        item->enabled = true;
    }
    menuitem_t *caption  = screen_add(s, MI_STATIC,   (irect_t){220, 353, 154, 18});
    menuitem_t *strategy = screen_add(s, MI_DROPDOWN, (irect_t){224, 374, 143, 22});
    caption->font = small();
    G_EncodeText(caption->text, sizeof(caption->text), russian ? "Стратегия ИИ" : "AI strategy");
    native_rows(strategy);
    strategy->id         = 14;
    strategy->routine    = setup_action;
    strategy->row        = strategy_row;
    strategy->rows       = 5;
    strategy->value      = custom_settings.strategy;
    strategy->popup_rows = 5;
    strategy->font       = small();
    menuitem_t *line = M_MenuFind(&s->menu, 11);
    if (line) describe_choice(line->text, sizeof(line->text));
    for (int i = 1; i < s->menu.numitems; ++i) {
        menuitem_t *item = &s->items[i];
        if (item->kind != MI_BUTTON) continue;
        item->routine = setup_action;
        item->hotkey = item->id == 2 ? SDLK_s : item->id == 3 ? SDLK_e : SDLK_ESCAPE;
    }
    show(&s->menu);
}

static void pick_changed(screen_t *s, int row) {
    for (int id = 5; id <= 7; ++id) M_MenuFind(&s->menu, id)->text[0] = '\0';
    bool live = row >= 0 && row < entry_count;
    if (live) {
        const w2_pud_info_t *info = &entries[row].info;
        snprintf(M_MenuFind(&s->menu, 5)->text, sizeof(s->items[0].text), "%s",
                 entries[row].archive ? entries[row].label : info->description);
        int size = size_index(info), players = scenario_players(info);
        if (size) snprintf(M_MenuFind(&s->menu, 6)->text, sizeof(s->items[0].text), "%s",
                           L(STR_SCENARIOS, size + 5, map_sizes.fallback[size]).text);
        if (players) snprintf(M_MenuFind(&s->menu, 7)->text, sizeof(s->items[0].text), "%s",
                              L(STR_SCENARIOS, players + 12, M_va("%d players", players)).text);
    }
    M_MenuFind(&s->menu, -2)->enabled = live;
}

/* REZDAT 89 over the setup screen, which stays visible and inert. */
static void open_scenario(void) {
    screen_t *s = &pick_screen;
    *s = setup_screen;
    s->menu.items = s->items;
    for (int i = 0; i < s->menu.numitems; ++i) {
        if (s->items[i].enabled) s->items[i].disabled_look = false;
        s->items[i].enabled = false;
        s->items[i].hotkey = 0;
        s->items[i].id = 0;
        s->items[i].routine = NULL;
    }
    s->menu.held = s->menu.keyheld = s->menu.dropdown = NULL;
    s->menu.escape = escape_to_setup;
    button_race = 1;
    if (scenario_type) scan_custom(false); else scan_builtin();
    if (size_filter) {
        int kept = 0;
        for (int i = 0; i < entry_count; ++i) {
            int size = size_index(&entries[i].info);
            if (!size || size == size_filter) entries[kept++] = entries[i];
        }
        entry_count = kept;
    }
    int panel_index = s->menu.numitems;
    if (!append_scene(s, 3089, &art.panel[1][W2_PANEL_SCENARIO])) return;
    s->items[panel_index].layer = true;
    menuitem_t *type = M_MenuFind(&s->menu, 2), *size = M_MenuFind(&s->menu, 3);
    menuitem_t *players = M_MenuFind(&s->menu, 4), *ok = M_MenuFind(&s->menu, -2);
    /* The expansion's Select Scenario dialog uses ID 13 for OK. */
    if (!ok && w2_expansion_strings()) {
        ok = M_MenuFind(&s->menu, 13);
        if (ok) ok->id = -2;
    }
    menuitem_t *cancel = M_MenuFind(&s->menu, -3), *bar = M_MenuFind(&s->menu, (int16_t)0x8001);
    menuitem_t *list = M_MenuFind(&s->menu, 1);
    if (!type || !size || !players || !ok || !cancel || !bar || !list ||
        !M_MenuFind(&s->menu, 5) || !M_MenuFind(&s->menu, 6) || !M_MenuFind(&s->menu, 7)) return;
    bind_choice(type, &scenario_types, scenario_type, pick_action);
    bind_choice(size, &map_sizes, size_filter, pick_action);
    /* Outside multiplayer 0x14bc8 hides the Players filter and its caption (ID 9). */
    players->visible = players->enabled = false;
    if (M_MenuFind(&s->menu, 9)) M_MenuFind(&s->menu, 9)->visible = false;
    /* 0x5ae28: whole rows two pixels inside the control; the scroll bar
     * (ID 0x8001) is the list's height, one arrow wide, against its right. */
    irect_t control = list->rect;
    native_rows(list);
    int rows = (control.h - 3) / list->row_height;
    control.h = rows * list->row_height + 4;
    list->rect = (irect_t){control.x + 2, control.y + 2, control.w - 4, rows * list->row_height};
    list->routine = pick_action;
    list->row = pick_row;
    list->value = -1;
    for (int i = 0; i < entry_count; ++i)
        if (chosen_entry(i)) list->value = i;
    int list_index = (int)(list - s->items);
    list->first_row = list->value < 0 ? 0 : list->value;
    M_MenuSetRows(list, entry_count);
    isize2_t arrow = {art.widgets[1].cells[28].rect.w, art.widgets[1].cells[28].rect.h};
    bar->visible = bar->enabled = true;
    bar->rect = (irect_t){control.x + control.w, control.y + arrow.h, arrow.w, control.h - 2 * arrow.h};
    bar->sheet = &art.widgets[1];
    bar->link = list_index;
    bar->thumb = (menulook_t){.cell = 40, .part = art.widgets[1].cells[40].rect};
    for (int i = 0; i < 2; ++i) {
        menuitem_t *step = screen_add(s, MI_BUTTON,
            (irect_t){bar->rect.x, control.y + (control.h - arrow.h) * i, arrow.w, arrow.h});
        bind_widget(step, &art.widgets[1], i ? 32 : 29, i ? 33 : 30);
        step->link = list_index;
        step->step = i ? 1 : -1;
    }
    ok->routine = cancel->routine = pick_action;
    ok->hotkey = SDLK_RETURN;
    cancel->hotkey = SDLK_ESCAPE;
    s->menu.itemOn = list_index;
    pick_changed(s, list->value);
    show(&s->menu);
}

static void set_launch_path(const char *path) {
    if (path == launch_path) return;
    size_t root = strlen(data_root);
    if (!strncmp(path, data_root, root) && path[root] == '/') path += root + 1;
    snprintf(launch_path, sizeof(launch_path), "%s", path);
}

static void start_level(const char *path, bool apply_resources) {
    w2_set_net_races(NULL);
    if (apply_resources) {
        custom_settings.stock      = resources_mode;
        custom_settings.fog        = fog_mode;
        custom_settings.shuffle    = random_start ? 1 + I_GetTicks64() % 255 : 0;
        custom_settings.difficulty = profile.difficulty;
    }
    W2_Configure(apply_resources ? &custom_settings : NULL);
    W2_SetDifficulty(profile.difficulty);
    set_launch_path(path);
    launch_resources = apply_resources ? resources_mode : 0;
    W2_SetStartResources(launch_resources);
    menumap = launch_path;
    M_ClearMenus();
}

static const spritesheet_t *game_panel(void) { return &art.panel[button_race][W2_PANEL_GAME]; }

static void wire(screen_t *s, menuroutine_t routine) {
    for (int i = 1; i < s->menu.numitems; ++i) {
        menuitem_t *item = &s->items[i];
        if (item->kind == MI_BUTTON || item->kind == MI_CHECK || item->kind == MI_SLIDER ||
            item->kind == MI_LIST || item->kind == MI_TEXTFIELD)
            item->routine = routine;
    }
}

static void hide_id(screen_t *s, int id) {
    menuitem_t *item = M_MenuFind(&s->menu, id);
    if (item) item->visible = item->enabled = false;
}

/* Grab width is two 20px caps plus the 17px knob, so the engine's drag
 * centre sits on the knob drawn between the caps. */
enum { SLIDER_GRAB = 57 };

static void bind_slider(menuitem_t *item, int min, int max, int value) {
    if (!item) return;
    if (value < min) value = min;
    if (value > max) value = max;
    item->range.min = min;
    item->range.max = max;
    item->value = value;
    item->thumb.cell = 40;
    item->thumb.part = (irect_t){0, 0, SLIDER_GRAB, 17};
}

static void link_bar(screen_t *s, menuitem_t *list, int bar_id) {
    menuitem_t *bar = M_MenuFind(&s->menu, bar_id);
    if (!list || !bar) return;
    bar->flags |= W2_ITEM_ARROWS;
    bar->sheet = &art.widgets[button_race];
    bar->link = (int)(list - s->items);
    if (art.widgets[button_race].numimages > 40)
        bar->thumb = (menulook_t){.cell = 40, .part = art.widgets[button_race].cells[40].rect};
}

static void set_radio(menu_t *menu, int group, int on_id, int off_id, bool on_first) {
    menuitem_t *on = M_MenuFind(menu, on_id), *off = M_MenuFind(menu, off_id);
    if (on) { on->group = group; on->value = on_first; }
    if (off) { off->group = group; off->value = !on_first; }
}

static void remember_settings(void) {
    saved_sound = gamesettings.sound;
    saved_music = gamesettings.music;
    saved_speed = game_speed;
    saved_cd = cd_volume;
}

static void restore_settings(void) {
    gamesettings.sound = saved_sound;
    gamesettings.music = saved_music;
    cd_volume = saved_cd;
    S_SetVolume(saved_sound * 10);
    S_SetMusicVolume(saved_music * saved_cd);
    if (!netgame && !demorecording) {
        D_SetGameSpeed(saved_speed);
    }
}

static void show_parent(menu_t *menu) {
    (void)menu;
    show(options_return);
}

static void show_dialog(menu_t *menu) {
    (void)menu;
    show(dialog_return);
}

/* retain free selection even when the profile has a later mission */
static void missions_escape(menu_t *menu) { (void)menu; open_campaign(); }

static void mission_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == -3) { missions_escape(menu); return; }
    if (item->id != 1 && item->id != -2 && item->id != 13) return;
    menuitem_t *list = M_MenuFind(menu, 1);
    if (!list || list->value < 0 || list->value >= list->rows) return;
    bool extra = brief_level > W2_CAMPAIGN_LEVELS;
    int  row   = item->id == 13 ? profile.resume[brief_orc][extra] - 1 : list->value;
    if (row < 0 || row >= list->rows) {
        return;
    }
    brief_level = (extra ? W2_CAMPAIGN_LEVELS + 1 : 1) + row;
    open_briefing();
}

static void open_missions(void) {
    screen_t *s = &pick_screen;
    button_race = 1;
    if (!native_scene(s, 3065, &art.dimmed, NULL, missions_escape)) return;
    menuitem_t *list  = M_MenuFind(&s->menu, 1);
    menuitem_t *title = M_MenuFind(&s->menu, -1);
    menuitem_t *ok    = M_MenuFind(&s->menu, -2);
    if (!list || !title || !ok) return;
    bool extra = brief_level > W2_CAMPAIGN_LEVELS;
    int first = extra ? W2_CAMPAIGN_LEVELS + 1 : 1;
    entry_count = extra ? W2_PORTAL_LEVELS : W2_CAMPAIGN_LEVELS;
    for (int i = 0; i < entry_count; ++i) {
        int    best   = profile.best[brief_orc][first + i];
        size_t prefix = best ? (size_t)snprintf(entries[i].label, sizeof(entries[i].label), "[%d] ", best) : 0;
        level_title(first + i, brief_orc, entries[i].label + prefix, sizeof(entries[i].label) - prefix);
    }
    native_rows(list);
    list->row = pick_row;
    list->value = brief_level - first;
    list->first_row = list->value;
    M_MenuSetRows(list, entry_count);
    link_bar(s, list, (int16_t)0x8001);
    s->menu.itemOn = (int)(list - s->items);
    apply_label(title, L(STR_CAMPAIGN, (extra ? 5 : 2) + !brief_orc, ""));
    apply_label(ok, L(STR_PICK, 1, "OK"));
    ok->hotkey = SDLK_RETURN;
    difficulty_choice(s, (irect_t){170, 172, 120, 18}, (irect_t){296, 168, 180, 24});
    menuitem_t *resume = screen_add(s, MI_BUTTON, (irect_t){208, 444, 224, 28});
    resume->id      = 13;
    resume->enabled = profile.resume[brief_orc][extra] != 0;
    resume->hotkey  = SDLK_c;
    bind_button(resume, &art.widgets[1]);
    snprintf(resume->text, sizeof(resume->text), "%s %d", russian ? "\x8f\xe0\xae\xa4\xae\xab\xa6\xa8\xe2\xec" : "Continue", resume->enabled ? profile.resume[brief_orc][extra] : 1);
    wire(s, mission_action);
    show(&s->menu);
}

static void begin_briefed_level(void) {
    char path[sizeof(launch_path)];
    if (!w2_extract_campaign_level(data_root, brief_level, brief_orc, path, sizeof(path))) {
        M_StartMessage("The campaign level could not be read.");
        return;
    }
    W2_SetCampaign(brief_level, brief_orc);
    bool extra = brief_level > W2_CAMPAIGN_LEVELS;
    profile.resume[brief_orc][extra] = (uint8_t)(brief_level - (extra ? W2_CAMPAIGN_LEVELS : 0));
    save_profile();
    start_level(path, false);
}

static void briefing_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action == MA_ACTIVATE && item->id == -2) begin_briefed_level();
}

static void briefing_escape(menu_t *menu) {
    (void)menu;
    if (brief_from_menu) open_missions();
    else show(&stats_screen.menu);
}

/* Five introscreens. The split is the Wargus campaign scripts' grouping:
 * orc 1–4, 5–7, 8–10, 11–12, 13–14 and human 1–4, 5–6, 7–10, 11–12, 13–14.
 * WAR2.EXE's briefing opener only selects scene 3082/3083. */
static int briefing_band(int level) {
    static const int last[2][5] = {{4, 6, 10, 12, 14}, {4, 7, 10, 12, 14}};
    const int *ends = last[brief_orc ? 1 : 0];
    if (level < 1 || level > W2_CAMPAIGN_LEVELS) level = 1;
    for (int band = 0; band < 5; ++band)
        if (level <= ends[band]) return band;
    return 4;
}

/* the CD names derricks at Crestfall. Match the Wargus goal in the
 * briefing and the in-game objectives, keeping the other localized lines. */
static void load_objectives(int index) {
    size_t length = w2_label_copy(STR_LEVELS, index, objective_text, sizeof(objective_text));
    if (!W2_Legacy()) {
        /* match the playable Wargus goals in both STRDAT languages */
        const char *text = NULL;
        switch (index) {
        case 2: text = russian ? "-\x8e\xe1\xa2\xae\xa1\xae\xa4\xa8\xe2\xec \xa2\xe1\xa5\xe5 \xe3\xe6\xa5\xab\xa5\xa2\xe8\xa8\xe5 \xab\xe3\xe7\xad\xa8\xaa\xae\xa2\n-\x84\xae\xe1\xe2\xa0\xa2\xa8\xe2\xec \xe1\xaf\xa0\xe1\xa5\xad\xad\xae\xa3\xae \xab\xe3\xe7\xad\xa8\xaa\xa0 \xaa \xaa\xe0\xe3\xa3\xe3" : "-Free all surviving archers\n-Bring a rescued archer to the circle"; break;
        case 15: text = russian ? "-\x93\xad\xa8\xe7\xe2\xae\xa6\xa8\xe2\xec \xa7\xa0\xac\xae\xaa\n-\x87\xa0\xe5\xa2\xa0\xe2\xa8\xe2\xec \xa8\xab\xa8 \xe3\xad\xa8\xe7\xe2\xae\xa6\xa8\xe2\xec \xe0\xe3\xad\xad\xeb\xa9 \xaa\xa0\xac\xa5\xad\xec" : "-Destroy the castle\n-Capture or destroy the Runestone"; break;
        case 18: text = russian ? "-\x91\xae\xa1\xe0\xa0\xe2\xec \xe3 \xaa\xe0\xe3\xa3\xa0 \xe1\xe0\xa0\xa7\xe3 \xe7\xa5\xe2\xeb\xe0\xa5\xe5 \xe1\xaf\xa0\xe1\xa5\xad\xad\xeb\xe5 \xaa\xe0\xa5\xe1\xe2\xec\xef\xad" : "-Gather four rescued peasants together at the circle"; break;
        case 37: text = russian ? "-\x87\xa0\xe5\xa2\xa0\xe2\xa8\xe2\xec \xab\xae\xa3\xae\xa2\xae \xa4\xe0\xa0\xaa\xae\xad\xae\xa2" : "-Capture the Dragon Roost"; break;
        case 41: text = russian ? "-\x8f\xae\xe1\xe2\xe0\xae\xa8\xe2\xec \xaf\xef\xe2\xec \xa2\xa5\xe0\xe4\xa5\xa9\n-\x8f\xae\xe2\xae\xaf\xa8\xe2\xec \xab\xa8\xad\xaa\xae\xe0\xeb\x2c \xed\xe1\xac\xa8\xad\xe6\xeb \xa8 \xe2\xe0\xa0\xad\xe1\xaf\xae\xe0\xe2\xeb \xaf\xe0\xae\xe2\xa8\xa2\xad\xa8\xaa\xa0" : "-Build five shipyards\n-Sink the enemy battleships, destroyers and transports"; break;
        case 46: text = russian ? "-\x90\xa0\xa7\xa3\xe0\xae\xac\xa8\xe2\xec \xa2\xe1\xa5 \xe2\xe0\xa8 \xa0\xe0\xac\xa8\xa8 \xa2\xe0\xa0\xa3\xa0\n-\x82\xe1\xa5 \xaf\xef\xe2\xec \xa3\xa5\xe0\xae\xa5\xa2 \xa4\xae\xab\xa6\xad\xeb \xa2\xeb\xa6\xa8\xe2\xec" : "-Destroy all three enemy forces\n-All five heroes must survive"; break;
        case 50: text = russian ? "-\x93\xad\xa8\xe7\xe2\xae\xa6\xa8\xe2\xec \xaf\xae\xe0\xe2\xa0\xab\n-\x8a\xa0\xa4\xa3\xa0\xe0 \xa4\xae\xab\xa6\xa5\xad \xa2\xeb\xa6\xa8\xe2\xec" : "-Destroy the Dark Portal\n-Khadgar must survive"; break;
        case 51: text = russian ? "-\x93\xad\xa8\xe7\xe2\xae\xa6\xa8\xe2\xec \xa2\xe1\xa5 \xe1\xa8\xab\xeb \xaf\xe0\xae\xe2\xa8\xa2\xad\xa8\xaa\xa0" : "-Defeat all enemy forces"; break;
        }
        if (text) {
            snprintf(objective_text, sizeof(objective_text), "%s", text);
            return;
        }
    }
    if (index != 2 * (12 - 1)) {
        return;
    }
    static const struct {
        const char *from;
        const char *to;
    } terms[] = {
        {"Oil Derricks", "Oil Refineries"},
        /* the Russian CP866 replacements are буровые вышки and очистные заводы */
        {"\xa1\xe3\xe0\xae\xa2\xeb\xa5 \xa2\xeb\xe8\xaa\xa8", "\xae\xe7\xa8\xe1\xe2\xad\xeb\xa5 \xa7\xa0\xa2\xae\xa4\xeb"}
    };
    for (size_t i = 0; i < sizeof(terms) / sizeof(*terms); ++i) {
        char  *name = strstr(objective_text, terms[i].from);
        size_t from = strlen(terms[i].from);
        size_t to   = strlen(terms[i].to);
        if (name && length - from + to < sizeof(objective_text)) {
            memmove(name + to, name + from, strlen(name + from) + 1);
            memcpy(name, terms[i].to, to);
            break;
        }
    }
}

static void open_briefing(void) {
    button_race = brief_orc ? 1 : 0;
    const spritesheet_t *backdrop = &art.briefing[button_race][briefing_band(brief_level)];
    if (!backdrop->numimages) backdrop = &art.dimmed;
    if (!native_scene(&brief_screen, brief_orc ? 3083 : 3082, backdrop, NULL, briefing_escape)) return;
    int index = 2 * (brief_level - 1) + (brief_orc ? 1 : 0);
    int base = w2_expansion_strings() ? 65 : 64;
    if (brief_level > W2_CAMPAIGN_LEVELS) base = 99 - 2 * W2_CAMPAIGN_LEVELS;
    w2_label_copy(base + index, 0, briefing_text, sizeof(briefing_text));
    menuitem_t *body = M_MenuFind(&brief_screen.menu, 1);
    if (body) { body->prose = briefing_text; body->text[0] = '\0'; }
    load_objectives(index);
    menuitem_t *goals = M_MenuFind(&brief_screen.menu, -4);
    if (goals) { goals->prose = objective_text; goals->text[0] = '\0'; }
    menuitem_t *title = M_MenuFind(&brief_screen.menu, -5);
    if (title) level_title(brief_level, brief_orc, title->text, sizeof(title->text));
    /* Colour 2 indexes 0xc8, a parchment brown in palettes 367/368 and the
     * menu's gold in palette 14. The reference lettering is white, which is
     * colour 4 (0xf6 on both). Captions take colour 4 when flag 0x8000 is set. */
    for (int i = 0; i < brief_screen.menu.numitems; ++i)
        if (brief_screen.items[i].kind == MI_STATIC) brief_screen.items[i].flags |= 0x8000;
    menuitem_t *cont = M_MenuFind(&brief_screen.menu, -2);
    if (cont) {
        int normal = 0, pressed = 0;
        isize2_t size = {cont->rect.w, cont->rect.h};
        if (widget_cells(&art.widgets[button_race], size, true, &normal, &pressed)) {
            brief_button = art.widgets[button_race];
            memcpy(brief_button.palette, backdrop->source_palette, sizeof(brief_button.palette));
            memcpy(brief_button.source_palette, backdrop->source_palette, sizeof(brief_button.source_palette));
            bind_widget(cont, &brief_button, normal, pressed);
        }
        /* Colour 2 is unreadable on the dark bevel, so the label stays hot. */
        cont->flags |= 0x0080;
        brief_screen.menu.itemOn = (int)(cont - brief_screen.items);
    }
    wire(&brief_screen, briefing_action);
    show(&brief_screen.menu);
    if (speech_on) W2_BriefingSpeech(&brief_screen.menu, brief_level, brief_orc);
}

static void start_campaign(int id) {
    brief_level = id > 2 ? W2_CAMPAIGN_LEVELS + 1 : 1;
    brief_orc = id == 1 || id == 3;
    brief_from_menu = true;
    open_missions();
}

/* Credits are REZDAT 84 over the title. The prose is STRDAT 57. */
static void credits_back(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_credits_screen(void) {
    button_race = 1;
    if (!w2_label_copy(STR_CREDITS, 0, credits_text, sizeof(credits_text)))
        snprintf(credits_text, sizeof(credits_text),
                 "open-rts\nAn open reimplementation of classic real-time strategy engines.\n\n"
                 "Warcraft II: Tides of Darkness was made by Blizzard Entertainment.");
    if (!native_scene(&credits_screen, 3084, &art.title, NULL, escape_to_title)) return;
    menuitem_t *body = M_MenuFind(&credits_screen.menu, 1);
    if (body) { body->prose = credits_text; body->text[0] = '\0'; }
    wire(&credits_screen, credits_back);
    show(&credits_screen.menu);
}

static void credits_back(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_ACTIVATE) escape_to_title(menu);
}

static void show_credits(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu; (void)item;
    if (action == MA_ACTIVATE) open_credits_screen();
}

/* ── in-game dialogs: the game menu's result switch ──────────────────────── */

static int playing(void) { return level.width != 0; }

static void options_escape(menu_t *menu) {
    (void)menu;
    D_SaveSettings(game_speed);
    show(options_return);
}

static void options_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void sound_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void speed_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void screen_action(menu_t *menu, menuitem_t *item, menuaction_t action);

static void sound_cancel(menu_t *menu) {
    (void)menu;
    restore_settings();
    show_dialog(menu);
}

static void open_sound(void) {
    remember_settings();
    dialog_return = &options_screen.menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&dialog_screen, 3048, playing() ? NULL : &art.dimmed, game_panel(), sound_cancel)) return;
    menu_t *m = &dialog_screen.menu;
    bind_slider(M_MenuFind(m, 1), 0, 10, gamesettings.music);
    bind_slider(M_MenuFind(m, 2), 0, 10, gamesettings.sound);
    bind_slider(M_MenuFind(m, 3), 0, 10, cd_volume);
    menuitem_t *cd = M_MenuFind(m, 7), *speech = M_MenuFind(m, 4);
    menuitem_t *ack = M_MenuFind(m, 5), *builds = M_MenuFind(m, 6);
    if (cd) cd->value = cd_music_on;
    if (speech) speech->value = speech_on;
    if (ack) ack->value = ack_on;
    if (builds) builds->value = building_on;
    wire(&dialog_screen, sound_action);
    show(m);
}

static void open_speed(void) {
    remember_settings();
    dialog_return = &options_screen.menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&dialog_screen, 3050, playing() ? NULL : &art.dimmed, game_panel(), sound_cancel)) return;
    menu_t *m = &dialog_screen.menu;
    menuitem_t *speed = M_MenuFind(m, 1);
    bind_slider(speed, 10, 200, game_speed);
    if (speed && netgame && consoleplayer != 0) {
        speed->enabled = false;
    }
    bind_slider(M_MenuFind(m, 2), 0, 10, mouse_speed);
    bind_slider(M_MenuFind(m, 3), 0, 10, key_speed);
    wire(&dialog_screen, speed_action);
    show(m);
}

static void open_screen_dialog(void) {
    dialog_return = &options_screen.menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&dialog_screen, 3049, playing() ? NULL : &art.dimmed, game_panel(), show_dialog)) return;
    menu_t *m = &dialog_screen.menu;
    set_radio(m, 1, 5, 4, mouse_style == 0);
    set_radio(m, 2, 1, 2, !level.w2_match.setup.fog);
    if (netgame || demorecording) {
        menuitem_t *on  = M_MenuFind(m, 1);
        menuitem_t *off = M_MenuFind(m, 2);
        if (on && off) {
            on->enabled = off->enabled = false;
        }
    }
    set_radio(m, 3, 7, 8, map_info == 0);
    wire(&dialog_screen, screen_action);
    show(m);
}

static void sound_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (item->kind == MI_SLIDER && action == MA_CHANGE) {
        if (item->id == 1) gamesettings.music = item->value;
        else if (item->id == 2) { gamesettings.sound = item->value; S_SetVolume(item->value * 10); }
        else if (item->id == 3) cd_volume = item->value;
        S_SetMusicVolume(gamesettings.music * cd_volume);
        return;
    }
    if (action != MA_ACTIVATE || item->kind == MI_CHECK) return;
    if (item->id == -2) {
        menuitem_t *cd = M_MenuFind(menu, 7), *speech = M_MenuFind(menu, 4);
        menuitem_t *ack = M_MenuFind(menu, 5), *builds = M_MenuFind(menu, 6);
        if (cd) cd_music_on = cd->value;
        if (speech) speech_on = speech->value;
        if (ack) ack_on = ack->value;
        if (builds) building_on = builds->value;
        D_SaveSettings(game_speed);
        show_dialog(menu);
    } else if (item->id == -3) sound_cancel(menu);
}

static void speed_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (item->kind == MI_SLIDER && action == MA_CHANGE && item->id == 1 && !netgame && !demorecording) {
        D_SetGameSpeed(item->value);
    }
    if (action != MA_ACTIVATE) return;
    if (item->id == -2) {
        menuitem_t *speed = M_MenuFind(menu, 1);
        if (speed && speed->enabled && speed->value != game_speed && (!netgame || !consoleplayer)) {
            if (!G_QueueTiccmd(&(ticcmd_t){.order = TC_SPEED, .product = speed->value})) {
                return;
            }
        }
        menuitem_t *mouse = M_MenuFind(menu, 2), *keys = M_MenuFind(menu, 3);
        if (mouse) mouse_speed = mouse->value;
        if (keys) key_speed = keys->value;
        D_SaveSettings(game_speed);
        show_dialog(menu);
    } else if (item->id == -3) sound_cancel(menu);
}

static void screen_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE || item->kind == MI_CHECK) return;
    if (item->id == -2) {
        menuitem_t *mouse = M_MenuFind(menu, 5), *fog = M_MenuFind(menu, 1), *info = M_MenuFind(menu, 7);
        if (mouse) mouse_style = mouse->value ? 0 : 1;
        if (fog && !netgame && !demorecording) {
            fog_mode = fog->value ? 0 : 1;
            level.w2_match.setup.fog = fog_mode;
            P_UpdateSight();
        }
        if (info) map_info = info->value ? 0 : 1;
    }
    if (item->id == -2 || item->id == -3) show_dialog(menu);
}

static void options_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == 1) open_sound();
    else if (item->id == 2) open_speed();
    else if (item->id == 3) open_screen_dialog();
    else if (item->id == -3) options_escape(menu);
}

static void open_options_screen(menu_t *back, bool inlevel) {
    options_return = back;
    button_race = inlevel ? side() : 1;
    if (!native_scene(&options_screen, 3047, inlevel ? NULL : &art.dimmed, game_panel(), options_escape)) return;
    wire(&options_screen, options_action);
    show(&options_screen.menu);
}

static void open_options(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_ACTIVATE) open_options_screen(menu, true);
}

/* Help menu 3045, then the key pages (3086) or the tips dialog (3077). */
static void fill_key_page(void) {
    screen_t *s = &dialog_screen;
    menuitem_t *lines[16];
    int n = 0, top = s->menu.numitems ? s->items[0].rect.y + 30 : 0;
    for (int i = 1; i < s->menu.numitems && n < 16; ++i) {
        menuitem_t *line = &s->items[i];
        if (line->kind != MI_STATIC || line->rect.y < top || line->rect.h > 24) continue;
        lines[n++] = line;
    }
    for (int a = 1; a < n; ++a) {
        menuitem_t *key = lines[a];
        int b = a;
        while (b > 0 && lines[b - 1]->rect.y > key->rect.y) { lines[b] = lines[b - 1]; --b; }
        lines[b] = key;
    }
    if (n > 13) n = 13;
    if (key_page < 0) key_page = 0;
    if (key_page > 3) key_page = 3;
    for (int i = 0; i < n; ++i) {
        int index = key_page * 13 + i;
        w2_text_t text;
        if (index < 42 && w2_label(STR_KEYS, index, &text))
            snprintf(lines[i]->text, sizeof(lines[i]->text), "%s", text.text);
        else lines[i]->text[0] = '\0';
    }
}

static void key_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action != MA_ACTIVATE) return;
    if (item->id == 1) { if (key_page > 0) --key_page; }
    else if (item->id == 2) { if (key_page < 3) ++key_page; }
    else { show_dialog(menu); return; }
    fill_key_page();
}

static void open_key_help(void) {
    dialog_return = &options_screen.menu;
    button_race = playing() ? side() : 1;
    key_page = 0;
    if (!native_scene(&dialog_screen, 3086, playing() ? NULL : &art.dimmed,
                      &art.panel[button_race][W2_PANEL_SCENARIO], show_dialog)) return;
    fill_key_page();
    wire(&dialog_screen, key_action);
    show(&dialog_screen.menu);
}

static void remember_tips(void) {
    menuitem_t *box = M_MenuFind(&dialog_screen.menu, 2);
    if (box && box->kind == MI_CHECK) show_tips = box->value;
}

static void tips_escape(menu_t *menu) {
    remember_tips();
    show_dialog(menu);
}

static void tips_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == 2) { show_tips = item->value; return; }
    if (item->id == -2 || item->id == -3) tips_escape(menu);
}

static void open_tips(void) {
    dialog_return = &options_screen.menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&dialog_screen, 3077, playing() ? NULL : &art.dimmed,
                      &art.panel[button_race][W2_PANEL_OPTIONS], tips_escape)) return;
    menuitem_t *box = M_MenuFind(&dialog_screen.menu, 2);
    if (box) box->value = show_tips;
    wire(&dialog_screen, tips_action);
    show(&dialog_screen.menu);
}

static void help_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == 1) open_key_help();
    else if (item->id == 2) open_tips();
    else if (item->id == -3) show_parent(menu);
}

static void open_help_menu(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    options_return = menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&options_screen, 3045, playing() ? NULL : &art.dimmed, game_panel(), show_parent)) return;
    wire(&options_screen, help_action);
    show(&options_screen.menu);
}

static void open_objectives(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    options_return = menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&options_screen, 3081, playing() ? NULL : &art.dimmed, game_panel(), show_parent)) return;
    const w2_mission_t *mission = level.mission;
    int index = mission && mission->campaign.number > 0
                    ? 2 * (mission->campaign.number - 1) + (mission->campaign.orc ? 1 : 0)
                    : w2_expansion_strings() ? 58 : 34;
    load_objectives(index);
    menuitem_t *body = M_MenuFind(&options_screen.menu, -4);
    if (body) { body->prose = objective_text; body->text[0] = '\0'; }
    wire(&options_screen, help_action);
    show(&options_screen.menu);
}

/* End Mission opens 3046. Bytes 0x8127a and 0x80331 choose which of the three
 * overlapping buttons stays; who writes them was not traced. A network game
 * shows the lobby return, a custom scenario its reload, otherwise restart. */
static void confirm_action(menu_t *menu, menuitem_t *item, menuaction_t action);
static void open_confirm(int resource);

static void end_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == -3) { show_parent(menu); return; }
    int resource = 0;
    switch (item->id) {
    case 1: resource = 3055; confirm_kind = CONFIRM_SURRENDER; break;
    case 2: resource = 3052; confirm_kind = CONFIRM_RESTART; break;
    case 3: resource = 3056; confirm_kind = CONFIRM_MENU; break;
    case 4: resource = 3051; confirm_kind = CONFIRM_QUIT; break;
    case 5: resource = 3053; confirm_kind = CONFIRM_LOBBY; break;
    case 6: resource = 3054; confirm_kind = CONFIRM_CUSTOM; break;
    default: return;
    }
    open_confirm(resource);
}

static void open_end_menu(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    options_return = menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&options_screen, 3046, playing() ? NULL : &art.dimmed, game_panel(), show_parent)) return;
    const w2_mission_t *mission = level.mission;
    int number = mission ? mission->campaign.number : 0;
    bool custom = chosen.file[0] && !chosen.archive && number == 0;
    if (netgame) { hide_id(&options_screen, 2); hide_id(&options_screen, 6); }
    else if (custom) { hide_id(&options_screen, 2); hide_id(&options_screen, 5); }
    else { hide_id(&options_screen, 5); hide_id(&options_screen, 6); }
    wire(&options_screen, end_action);
    show(&options_screen.menu);
}

static void reload_level(void) {
    const w2_mission_t *mission = level.mission;
    if (mission) W2_SetCampaign(mission->campaign.number, mission->campaign.orc);
    W2_Configure(&level.w2_match.setup);
    W2_SetDifficulty(W2_Difficulty());
    W2_SetStartResources(launch_resources);
    set_launch_path(level.map_path);
    menumap = launch_path;
    M_ClearMenus();
}

static void confirm_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == -3) { show_dialog(menu); return; }
    if (item->id != -2) return;
    if (confirm_kind == CONFIRM_SURRENDER) {
        if (!netgame) {
            G_EndLevel(OUTCOME_DEFEAT);
        } else if (G_QueueTiccmd(&(ticcmd_t){.order = TC_SUBMIT, .product = W2_SUBMIT_SURRENDER})) {
            M_ClearMenus();
        }
    } else if (confirm_kind == CONFIRM_QUIT) {
        M_MenuQuitGame(menu, item, action);
    } else if (confirm_kind == CONFIRM_RESTART || confirm_kind == CONFIRM_CUSTOM) {
        reload_level();
    } else {
        end_scenario(menu, item, action);
    }
}

static void open_confirm(int resource) {
    dialog_return = &options_screen.menu;
    button_race = playing() ? side() : 1;
    if (!native_scene(&dialog_screen, resource, playing() ? NULL : &art.dimmed, game_panel(), show_dialog)) return;
    wire(&dialog_screen, confirm_action);
    show(&dialog_screen.menu);
}

/* Score scene 3059. Escape continues, as 0x4822c closes that scene into the
 * same state change as its Continue control. */
static void open_stats(bool victory);
static void result_escape(menu_t *menu) {
    if (menu != &stats_screen.menu) return;
    menuitem_t *next = M_MenuFind(menu, -2);
    if (next) result_action(menu, next, MA_ACTIVATE);
}

static void same_briefing(int level, bool orc) {
    brief_level = level;
    brief_orc = orc;
    brief_from_menu = false;
    open_briefing();
}

static void leave_match(void) {
    return_to_net = netgame;
    W2_SetCampaign(0, false);
    menuleave = true;
    M_ClearMenus();
}

static void set_text(menu_t *menu, int id, const char *text) {
    menuitem_t *item = M_MenuFind(menu, id);
    if (item) snprintf(item->text, sizeof(item->text), "%s", text);
}

/* Score scene: 3059 for at most two participants, 3060 up to four, 3061 up
 * to six and 3062 beyond (0x48318, participant count inferred). Row p has its
 * name in control 4+p and statistic column c in control 12+8c+p. The native
 * records carry no text for these; the engine fills them from the per-player
 * counters in p_stats.c. */
static void open_stats(bool victory) {
    const w2_pud_t *pud = level.native_data;
    int owners[8], count = 0;
    for (int o = 0; pud && o < 8; ++o)
        if (G_PlayerSide(o)) owners[count++] = o;
    int resource = count <= 2 ? 3059 : count <= 4 ? 3060 : count <= 6 ? 3061 : 3062;
    int race = button_race = side();
    if (!native_scene(&stats_screen, resource, &art.results[race][victory ? 0 : 1], NULL, result_escape)) return;
    menu_t *menu = &stats_screen.menu;
    menuitem_t *result = M_MenuFind(menu, 1);
    if (result) {
        apply_label(result, L(STR_RANKS, victory ? 40 : 39, victory ? "Victory" : "Defeat"));
    }
    menuitem_t *next = M_MenuFind(menu, -2);
    if (!next && resource == 3062) {
        /* The eight-row record has no Continue control. Borrow the one from
         * 3059, at the same place on the same 640x480 canvas. */
        static screen_t donor;
        screen_begin(&donor, NULL, NULL);
        if (append_scene(&donor, 3059, NULL)) {
            const menuitem_t *button = M_MenuFind(&donor.menu, -2);
            if (button) {
                menuitem_t *copy = screen_add(&stats_screen, MI_BUTTON, button->rect);
                *copy = *button;
                next = copy;
            }
        }
    }
    if (next) { next->routine = result_action; next->hotkey = SDLK_RETURN; }

    const w2_mission_t *mission = level.mission;
    const w2_tally_t *own = W2_Tally(consoleplayer);
    int mine = own ? own->score + (victory ? 500 : 0) : 0;
    int rank_score = mine;
    int number = mission && !netgame ? mission->campaign.number : 0;
    if (number > 0 && number <= W2_LAST_LEVEL) {
        int first = number > W2_CAMPAIGN_LEVELS ? W2_CAMPAIGN_LEVELS + 1 : 1;
        for (int i = first; i < number; ++i) {
            int best = profile.best[mission->campaign.orc][i];
            rank_score = rank_score > INT32_MAX - best ? INT32_MAX : rank_score + best;
        }
    }
    int rank = W2_RankIndex(rank_score);
    set_text(menu, 2, L(STR_RANKS, 2 * rank + race, W2_RankName(race == 1, rank_score)).text);
    set_text(menu, 3, M_va("%d", rank_score));
    for (int row = 0; row < count; ++row) {
        int owner = owners[row];
        const w2_tally_t *t = W2_Tally(owner);
        bool        orc      = pud->sides[owner] == 1;
        bool        allied   = (G_AllianceMasks(&level)[consoleplayer] & (UINT32_C(0x40000000) >> owner)) != 0;
        bool        local    = owner == consoleplayer;
        label_t     relation = L(STR_MESSAGES, local ? 31 : allied ? 33 : 32, local ? "You" : allied ? "Ally" : "Enemy");
        label_t     faction  = L(STR_MESSAGES, orc ? 29 : 30, orc ? "Orc" : "Human");
        const char *name     = netgame && D_PlayerIsHuman(owner) ? I_NetPlayerName(owner) : "";
        set_text(menu, 4 + row, M_va("%s - %s", *name ? name : faction.text, relation.text));
        const int columns[7] = {t->units, t->buildings, t->resources[0], t->resources[1],
                                t->resources[2], t->kills, t->razings};
        for (int c = 0; c < 7; ++c) set_text(menu, 12 + 8 * c + row, M_va("%d", columns[c]));
    }
    button_race = 1;
    show(menu);
}

/* Acknowledgement 3057/3058, then the score scene. A network game skips the
 * acknowledgement: 0x46874 and 0x469b4 return before loading 3057/3058 when
 * byte 0x8127a is set. */
void W2_ShowResult(bool victory) {
    screen_t *s = &result_screen;
    int race = button_race = side();
    w2_mission_t *mission = level.mission;
    if (mission) { mission->done = true; mission->victory = victory; }
    if (!front_app) {
        return;
    }
    if (victory && !netgame && !W2_Playback() && mission && mission->campaign.number > 0 && mission->campaign.number <= W2_LAST_LEVEL) {
        int               number = mission->campaign.number;
        bool              orc    = mission->campaign.orc;
        bool              extra  = number > W2_CAMPAIGN_LEVELS;
        int               last   = extra ? W2_LAST_LEVEL : W2_CAMPAIGN_LEVELS;
        const w2_tally_t *own    = W2_Tally(consoleplayer);
        int               score  = own ? own->score + 500 : 0;
        if (score > profile.best[orc][number]) {
            profile.best[orc][number] = score;
        }
        profile.resume[orc][extra] = (uint8_t)(number + (number < last) - (extra ? W2_CAMPAIGN_LEVELS : 0));
        save_profile();
    }
    if (netgame) { open_stats(victory); return; }
    if (!native_scene(s, victory ? 3057 : 3058, NULL, &art.panel[race][W2_PANEL_DIALOG], NULL)) return;
    for (int i = 1; i < s->menu.numitems; ++i) {
        menuitem_t *item = &s->items[i];
        if (item->kind != MI_BUTTON) continue;
        item->routine = result_action;
        item->hotkey = item->id == -2 ? SDLK_RETURN : SDLK_F11;
    }
    button_race = 1;
    show(&s->menu);
}

static void result_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    w2_mission_t *mission = level.mission;
    if (!mission) return;
    if (menu == &result_screen.menu) {
        if (item->id == 1) { open_save(menu, item, action); return; }
        open_stats(mission->victory);
        return;
    }
    if (item->id != -2) return;
    /* 0x29794. Network (0x8127a) and custom (0x80331) go to state 4.
     * A campaign win advances unless it is the last mission (state 9).
     * A campaign loss keeps the mission id and returns through state 5. */
    w2_campaign_t campaign = mission->campaign;
    int last = campaign.number > W2_CAMPAIGN_LEVELS ? W2_LAST_LEVEL : W2_CAMPAIGN_LEVELS;
    if (!netgame && campaign.number > 0 && campaign.number <= last &&
        (!mission->victory || campaign.number < last)) {
        int next = mission->victory ? campaign.number + 1 : campaign.number;
        same_briefing(next, campaign.orc);
        return;
    }
    leave_match();
}

/* ── saved games (engine g_save.c, as Doom's) ────────────────────────────── */

static int compare_saves(const void *a, const void *b) {
    int result = strcasecmp(((const saveentry_t *)a)->info.name, ((const saveentry_t *)b)->info.name);
    return picking_replay ? -result : result;
}

static void scan_saves(void) {
    save_count = 0;
    DIR *dir = opendir(D_UserDirectory());
    if (!dir) return;
    struct dirent *ent;
    while ((picking_replay || save_count < MAX_SAVES) && (ent = readdir(dir))) {
        size_t len = strlen(ent->d_name);
        if (picking_replay) {
            if (len > 9 && !strcasecmp(ent->d_name + len - 9, ".ortsdemo")) {
                /* keep the latest numbered recordings even on an unsorted filesystem */
                int slot = save_count;
                if (slot == MAX_SAVES) {
                    slot = 0;
                    for (int i = 1; i < MAX_SAVES; ++i) {
                        if (strcasecmp(saves[i].path, saves[slot].path) < 0) {
                            slot = i;
                        }
                    }
                    if (strcasecmp(ent->d_name, M_FileName(saves[slot].path)) <= 0) {
                        continue;
                    }
                } else {
                    ++save_count;
                }
                saveentry_t *row = &saves[slot];
                M_PathJoin(row->path, sizeof(row->path), D_UserDirectory(), ent->d_name);
                snprintf(row->info.name, sizeof(row->info.name), "%.*s", (int)(len - 9), ent->d_name);
            }
            continue;
        }
        if (len < 5 || strcmp(ent->d_name + len - 4, ".sav")) continue;
        M_PathJoin(saves[save_count].path, sizeof(saves[0].path), D_UserDirectory(), ent->d_name);
        if (G_SaveInfo(saves[save_count].path, &saves[save_count].info)) ++save_count;
    }
    closedir(dir);
    qsort(saves, (size_t)save_count, sizeof(saves[0]), compare_saves);
}

static const char *save_row(const menuitem_t *item, int row) {
    (void)item;
    return row >= 0 && row < save_count ? saves[row].info.name : "";
}

static void file_escape(menu_t *menu) {
    (void)menu;
    picking_replay = false;
    if (playing() && file_return) show(file_return);
    else open_single();
}

static void file_action(menu_t *menu, menuitem_t *item, menuaction_t action);

/* Save is REZDAT 63. Load is 64 over a level and 65 on the front end. */
static void open_file(bool save, menu_t *back) {
    saving = save;
    file_return = back;
    scan_saves();
    bool inlevel = playing();
    button_race = inlevel ? side() : 1;
    int resource = save ? 3063 : inlevel ? 3064 : 3065;
    const spritesheet_t *panel = resource == 3065 ? NULL : &art.panel[button_race][W2_PANEL_FILE];
    screen_t *s = &file_screen;
    if (!native_scene(s, resource, inlevel ? NULL : &art.dimmed, panel, file_escape)) return;
    menuitem_t *list = M_MenuFind(&s->menu, 1);
    if (list) {
        native_rows(list);
        list->row = save_row;
        list->value = -1;
        M_MenuSetRows(list, save_count);
        link_bar(s, list, (int16_t)0x8001);
    }
    name_item = -1;
    if (save) {
        menuitem_t *field = M_MenuFind(&s->menu, 2);
        if (field) {
            field->maxchars = 32;
            name_item = (int)(field - s->items);
            s->menu.itemOn = name_item;
        }
    } else if (list) s->menu.itemOn = (int)(list - s->items);
    if (picking_replay) {
        menuitem_t *caption = M_MenuFind(&s->menu, -1);
        if (caption) {
            G_EncodeText(caption->text, sizeof(caption->text), russian ? "Повторы" : "Replays");
        }
    }
    wire(s, file_action);
    menuitem_t *ok = M_MenuFind(&s->menu, -2);
    if (ok) ok->hotkey = SDLK_RETURN;
    button_race = 1;
    show(&s->menu);
}

static int file_selection(void) {
    menuitem_t *list = M_MenuFind(&file_screen.menu, 1);
    return list ? list->value : -1;
}

static bool valid_save_name(const char *name) {
    if (!*name) return false;
    for (const char *p = name; *p; ++p)
        if (!(((*p | 32) >= 'a' && (*p | 32) <= 'z') || (*p >= '0' && *p <= '9') || *p == ' ' ||
              *p == '_' || *p == '-')) return false;
    return true;
}

static void file_activate(void) {
    int row = file_selection();
    if (picking_replay) {
        if (row >= 0 && row < save_count) {
            snprintf(selected_replay, sizeof(selected_replay), "%s", saves[row].path);
            picking_replay = false;
            menumap        = selected_replay;
            M_ClearMenus();
        }
        return;
    }
    if (saving) {
        if (name_item < 0) return;
        const char *name = file_screen.items[name_item].text;
        if (!valid_save_name(name)) {
            M_StartMessage("Use letters, numbers, spaces, hyphens or underscores.");
            return;
        }
        snprintf(g_savename, sizeof(g_savename), "%.32s", name);
        M_PathJoin(g_savefile, sizeof(g_savefile), D_UserDirectory(), M_va("%s.sav", g_savename));
        M_ClearMenus();
        return;
    }
    if (row < 0 || row >= save_count) return;
    saveinfo_t info;
    if (!W2_PrepareSave(saves[row].path, &info)) {
        M_StartMessage("The saved game is damaged or belongs to other game data.");
        return;
    }
    /* The driver loads the map first, then restores into it. */
    set_launch_path(info.map);
    snprintf(g_loadfile, sizeof(g_loadfile), "%s", saves[row].path);
    menumap = launch_path;
    M_ClearMenus();
}

static void open_save(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    if (netgame) { M_StartMessage("Saving is available in single-player games."); return; }
    open_file(true, menu);
}

static void open_load(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE) return;
    if (netgame) { M_StartMessage("Loading is available in single-player games."); return; }
    open_file(false, menu);
}

/* The campaign, the dice and the launch survive a save, so a loaded campaign level goes on. */
typedef struct { uint32_t dice; int campaign_orc, campaign_level, launch_resources; uint64_t research[8]; w2_tally_t tally[8]; } extra_t;

/* The changed map planes follow the fixed record. */
/* a tagged REGM block precedes the optional progress and AI data.
 * The former layout starts directly with one of those records. */
static size_t region_bytes(void) {
    const w2_pud_t *pud = level.native_data;
    return pud && pud->regions ? (size_t)level.width * level.height * sizeof(*pud->regions) : 0;
}

size_t        G_SaveExtraSize(void) {
    const w2_mission_t *mission = level.mission;
    size_t               bytes   = region_bytes();
    return sizeof(extra_t) + W2_MapStateSize() + (bytes ? 4 + bytes : 0) + (mission ? sizeof(w2_progress_t) : 0) + (mission && mission->scripts.signature ? sizeof(w2_scripts_t) : 0);
}

void          G_SaveExtra(void *out) {
    const w2_mission_t *mission = level.mission;
    extra_t extra = {W2_CombatState(), mission && mission->campaign.orc,
                    mission ? mission->campaign.number : 0, launch_resources, {0}, {{0}}};
    memcpy(extra.research, level.w2_research, sizeof(extra.research));
    memcpy(extra.tally, level.w2_tally, sizeof(extra.tally));
    memcpy(out, &extra, sizeof(extra));
    uint8_t *map = (uint8_t *)out + sizeof(extra);
    W2_MapStateSave(map);
    uint8_t *tail  = map + W2_MapStateSize();
    size_t   bytes = region_bytes();
    if (bytes) {
        const w2_pud_t *pud = level.native_data;
        memcpy(tail, "REGM", 4);
        memcpy(tail + 4, pud->regions, bytes);
        tail += 4 + bytes;
    }
    if (mission) {
        memcpy(tail, &mission->progress, sizeof(mission->progress));
        tail += sizeof(mission->progress);
    }
    if (mission && mission->scripts.signature) {
        memcpy(tail, &mission->scripts, sizeof(mission->scripts));
    }
}

bool          G_LoadExtra(const void *data, size_t size) {
    return w2_load_extra(data, size, true);
}

bool          w2_load_extra(const void *data, size_t size, bool migrate) {
    extra_t extra;
    if (size < sizeof(extra)) return false;
    memcpy(&extra, data, sizeof(extra));
    if (extra.campaign_level < 0 || extra.campaign_level > W2_LAST_LEVEL) return false;
    if (extra.campaign_level > W2_CAMPAIGN_LEVELS && (!art.expansion || !w2_expansion_strings())) return false;
    const uint8_t *map = (const uint8_t *)data + sizeof(extra);
    size_t map_size = W2_MapStateSize();
    if (size - sizeof(extra) < map_size || !W2_MapStateValid(map, map_size) || !level.mission) {
        return false;
    }
    size_t         tail     = size - sizeof(extra) - map_size;
    const uint8_t *regions  = NULL;
    w2_progress_t  progress = {.countdown = 2};
    if (tail >= 4 && !memcmp(map + map_size, "REGM", 4)) {
        size_t bytes = region_bytes();
        if (!bytes || tail < 4 + bytes) {
            return false;
        }
        regions   = map + map_size + 4;
        map_size += 4 + bytes;
        tail     -= 4 + bytes;
    }
    /* old skirmishes have no progress block. Preserve the same objective
     * tic on both peers when a running UDP match restores a snapshot. */
    if (tail == sizeof(progress) || tail == sizeof(progress) + sizeof(w2_scripts_t)) {
        memcpy(&progress, map + map_size, sizeof(progress));
        tail -= sizeof(progress);
        if (progress.countdown < 0 || progress.countdown > W2_OBJECTIVE_PERIOD || progress.circle_wait < 0 || progress.circle_wait > W2_CIRCLE_PERIOD) {
            return false;
        }
    } else if (extra.campaign_level && tail) {
        return false;
    }
    if (tail) {
        w2_scripts_t saved;
        if (tail != sizeof(saved)) {
            return false;
        }
        memcpy(&saved, (const uint8_t *)data + size - tail, sizeof(saved));
        if (migrate && extra.campaign_level == 8 && !extra.campaign_orc) {
            w2_migrate_rebels(&saved);
        }
        if (!w2_scripts_restore(&saved)) {
            return false;
        }
    } else if (!w2_scripts_restore(NULL)) {
        return false;
    }
    W2_SetCombatState(extra.dice);
    memcpy(level.w2_research, extra.research, sizeof(level.w2_research));
    memcpy(level.w2_tally, extra.tally, sizeof(level.w2_tally));
    w2_mission_t *mission = level.mission;
    mission->campaign = (w2_campaign_t){extra.campaign_level, extra.campaign_orc != 0};
    W2_VictoryReset();
    mission->progress = progress;
    launch_resources  = extra.launch_resources;
    W2_MapStateLoad(map);
    w2_restore_regions(regions);
    return true;
}

/* ── multiplayer: UDP create, join and lobby ───────────────────────────────
 * Retail opens a connection list (modem, direct link, IPX) before create and
 * join. This build uses UDP, so Multiplayer opens create and join at once.
 * A joined game waits in the shared lobby; the match starts when every player
 * has pressed Start. */

/* Built-in scenarios both peers can name, then loose maps with room for two. */
static void scan_net(void) {
    scan_builtin();
    int kept = 0;
    for (int i = 0; i < entry_count; ++i) {
        if (scenario_players(&entries[i].info) < 2) continue;
        entries[kept] = entries[i];
        snprintf(entries[kept].file, sizeof(entries[kept].file), "scenario-%d.pud", entries[kept].archive);
        ++kept;
    }
    entry_count = kept;
    scan_custom(true);
}

static int net_map_count(void) {
    scan_net();
    return entry_count;
}
static const char *net_map_path(int index) {
    return index >= 0 && index < entry_count ? entries[index].file : "";
}
static const char *net_map_title(int index) {
    return index >= 0 && index < entry_count ? entries[index].label : "";
}
static const char *net_race_name(int index) {
    return L(STR_SETUP_VALUES, index ? 20 : 19, index ? "Orc" : "Human").text;
}
static int net_map_players(int index) {
    return index >= 0 && index < entry_count ? scenario_players(&entries[index].info) : 0;
}
/* The seat-th person slot, in ascending slot order, and that slot's side. */
static int net_slot_race(int map_index, int player) {
    if (map_index < 0 || map_index >= entry_count || player < 0) return -1;
    int seen = 0;
    for (int i = 0; i < 16; ++i) {
        if (entries[map_index].info.owners[i] != 5) continue;
        if (seen++ == player) return entries[map_index].info.sides[i] == 1 ? 1 : 0;
    }
    return -1;
}
static void net_commit(void) {
    int races[8];
    for (int i = 0; i < 8; ++i) races[i] = M_NetPlayerRace(i);
    w2_setup_t settings = {0};
    M_NetOptions(&settings, offsetof(w2_setup_t, race));
    settings.difficulty = settings.difficulty < 5 ? settings.difficulty + 1 : 2;
    if (settings.stock > 3 || !W2_ValidSetup(&settings)) {
        settings = (w2_setup_t){.difficulty = 2};
    }
    for (int i = 0; i < 8; ++i) {
        const netseat_t *seat = M_NetSeat(i);
        settings.teams[i] = seat && seat->type ? seat->team : 0;
    }
    W2_Configure(&settings);
    w2_set_net_races(races);
}
static void net_style_button(menuitem_t *item) {
    /* A dropdown keeps the native list face. A button still takes the bevel
     * whose size matches its rectangle. */
    if (item->kind == MI_DROPDOWN) {
        native_rows(item);
        item->font = small();
        return;
    }
    bind_button(item, &art.widgets[1]);
    if (item->mark_len == 0) item->hotkey_ink = 0;
}
/* The network screens' lists take the native list's rows, rims and bar (0x5ae28). */
static void net_style_list(menuitem_t *list, menuitem_t *bar) {
    irect_t control = list->rect;
    native_rows(list);
    int rows = (control.h - 3) / list->row_height;
    control.h = rows * list->row_height + 4;
    list->rect = (irect_t){control.x + 2, control.y + 2, control.w - 4, rows * list->row_height};
    list->font = small();
    bar->sheet = &art.widgets[1];
    bar->flags = W2_ITEM_FLAGS(7, 0x0018) | W2_ITEM_ARROWS;
    bar->rect = (irect_t){control.x + control.w, control.y, art.widgets[1].cells[28].rect.w, control.h};
    bar->thumb = (menulook_t){.cell = 40, .part = art.widgets[1].cells[40].rect};
}
static void net_style_label(menuitem_t *item) {
    item->font = large();
}
const bitmapfont_t *W2_SessionFont(void) {
    return small();
}

bool                W2_Russian(void) {
    return russian;
}

static const char  *diplomacy_row(const menuitem_t *item, int row) {
    return W2_OptionText(item->id >= 8 ? 7 : 6, row);
}

static void         change_relation(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action == MA_ACTIVATE && item->id == -2) {
        M_ClearMenus();
    } else if (action == MA_CHANGE && item->kind == MI_DROPDOWN) {
        ticcmd_t cmd = {.order = item->id >= 8 ? TC_SHARE_SIGHT : TC_ALLY, .target = item->id % 8, .product = item->value};
        if (!G_QueueTiccmd(&cmd)) {
            M_StartMessage("Order queue full");
        }
    }
}

static void         close_relations(menu_t *menu) {
    (void)menu;
    M_ClearMenus();
}

void                W2_OpenDiplomacy(void) {
    if (!netgame || !front_app || (unsigned)consoleplayer >= 8) {
        return;
    }
    screen_t *s = &dialog_screen;
    screen_begin(s, NULL, close_relations);
    int count = 0;
    for (int i = 0; i < 8; ++i) {
        count += i != consoleplayer && G_PlayerSide(i);
    }
    int         height = 118 + 33 * count;
    int         top    = (480 - height) / 2;
    menuitem_t *panel  = screen_add(s, MI_STATIC, (irect_t){104, top, 432, height});
    panel->sheet   = &art.panel[side()][W2_PANEL_SCENARIO];
    panel->opaque  = true;
    panel->stretch = true;
    menuitem_t *title = screen_add(s, MI_STATIC, (irect_t){112, top + 14, 416, 26});
    title->font  = large();
    title->align = MALIGN_CENTER;
    G_EncodeText(title->text, sizeof(title->text), russian ? "Дипломатия" : "Diplomacy");
    int y = top + 48;
    for (int i = 0; i < 8; ++i) {
        if (i == consoleplayer || !G_PlayerSide(i)) {
            continue;
        }
        const char *name = I_NetPlayerName(i);
        menuitem_t *text = screen_add(s, MI_STATIC, (irect_t){118, y, 135, 24});
        text->font = small();
        text->rect.y += 4;
        snprintf(text->text, sizeof(text->text), "%s", name && *name ? name : M_va(D_PlayerIsHuman(i) ? "Player %d" : "AI %d", i + 1));
        for (size_t n = strlen(text->text); n && text->font && V_TextWidth(text->font, text->text) > 130; --n) {
            text->text[n - 1] = 0;
        }
        uint32_t mask = UINT32_C(0x40000000) >> i;
        int relation  = level.w2_match.crazy[consoleplayer] & mask ? 3 : G_AllianceMasks(&level)[consoleplayer] & mask ? 1 : level.w2_match.neutral[consoleplayer] & mask ? 2 : 0;
        for (int j = 0; j < 2; ++j) {
            menuitem_t *pick = screen_add(s, MI_DROPDOWN, (irect_t){258 + 132 * j, y, 126, 24});
            native_rows(pick);
            pick->id      = i + 8 * j;
            pick->row     = diplomacy_row;
            pick->routine = change_relation;
            pick->font    = small();
            pick->rows    = j ? 2 : 4;
            pick->value   = j ? !!(level.sight.allies[i] & (UINT32_C(0x40000000) >> consoleplayer)) : relation;
        }
        y += 33;
    }
    menuitem_t *back = screen_add(s, MI_BUTTON, (irect_t){208, top + height - 46, 224, 28});
    back->id      = -2;
    back->routine = change_relation;
    back->hotkey  = SDLK_RETURN;
    G_EncodeText(back->text, sizeof(back->text), russian ? "В игру" : "Back to game");
    bind_button(back, &art.widgets[1]);
    menuinlevel = true;
    show(&s->menu);
}

static void net_back(app_t *app) {
    (void)app;
    open_title();
}

static void net_word(int id, int entry, int index) {
    w2_text_t text;
    if (w2_label(entry, index, &text)) {
        snprintf(net_text[id], sizeof(net_text[id]), "%s", text.text);
    }
}

static void open_engine_net(void) {
    memset(net_text, 0, sizeof(net_text));
    net_word(NETTEXT_TITLE, STR_MAIN_MENU, 2);
    net_word(NETTEXT_CREATE, 38, 3);
    net_word(NETTEXT_JOIN, 38, 1);
    net_word(NETTEXT_PREVIOUS, STR_MULTIPLAYER, 2);
    net_word(NETTEXT_START, STR_CUSTOM_MENU, 2);
    net_word(NETTEXT_CANCEL, STR_PICK, 2);
    net_word(NETTEXT_SCENARIO, STR_PICK, 9);
    net_word(NETTEXT_PLAYERS, STR_PICK, 7);
    net_word(NETTEXT_CONNECT, STR_MULTIPLAYER, 1);
    net_word(NETTEXT_SESSIONS, 38, 5);
    netui_t ui = {
        .background = &art.dimmed, .font = large(), .panel = &art.panel[1][W2_PANEL_SCENARIO],
        .style_button = net_style_button, .style_label = net_style_label, .style_list = net_style_list,
        .back = net_back, .drawitem = w2_draw_item,
        .map_count = net_map_count, .map_path = net_map_path, .map_title = net_map_title,
        .max_players = 8, .race_count = 2, .race_name = net_race_name,
        .map_players = net_map_players, .slot_race = net_slot_race, .commit = net_commit,
    };
    for (int i = 0; i < NETTEXT_COUNT; ++i) ui.text[i] = net_text[i][0] ? net_text[i] : NULL;
    M_NetOpen(front_app, &ui);
}

static void open_multiplayer(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu; (void)item;
    if (action == MA_ACTIVATE) open_engine_net();
}

static void accept_pick(void) {
    menuitem_t *list = M_MenuFind(&pick_screen.menu, 1);
    int row = list ? list->value : -1;
    if (row < 0 || row >= entry_count) return;
    chosen.archive = entries[row].archive;
    snprintf(chosen.file, sizeof(chosen.file), "%s", entries[row].file);
    snprintf(chosen.name, sizeof(chosen.name), "%s", entries[row].label);
    open_setup();
}

/* Start Game: a built-in scenario is extracted first, as campaign maps are. */
static void start_chosen(void) {
    char path[1200];
    if (chosen.archive) {
        char name[64];
        snprintf(name, sizeof(name), "scenario-%d.pud", chosen.archive);
        if (!w2_extract_map(data_root, chosen.archive, name, path, sizeof(path))) {
            M_StartMessage("The scenario could not be read.");
            return;
        }
    } else snprintf(path, sizeof(path), "%s", chosen.file);
    W2_SetCampaign(0, false);
    start_level(path, true);
}

static void setup_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (item->kind == MI_DROPDOWN) {
        if (action == MA_CHANGE) {
            switch (item->id) {
            case 14: custom_settings.strategy  = item->value; break;
            case 10: custom_settings.race      = item->value == 2 ? 0 : item->value + 1; break;
            case  7: custom_settings.opponents = item->value; break;
            case  4: resources_mode            = item->value; break;
            case  8: custom_settings.terrain   = item->value; break;
            case  6: custom_settings.start     = item->value; break;
            case  5: random_start              = item->value == 0; break;
            }
        }
        return;
    }
    if (action != MA_ACTIVATE) return;
    if (item->id == 2) start_chosen();
    else if (item->id == 3) open_scenario();
    else if (item->id == 1 && menu->escape) menu->escape(menu);
}

static void single_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id == 1) open_campaign();
    else if (item->id == 2) open_file(false, &single_screen.menu);
    else if (item->id == 3) open_setup();
    else if (item->id == 20) {
        picking_replay = true;
        open_file(false, &single_screen.menu);
    } else if (item->id == 21) {
        record_games = !record_games;
        open_single();
    }
    else if (item->id == -3 && menu->escape) menu->escape(menu);
}

static void campaign_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id >= 1 && item->id <= 4) start_campaign(item->id);
    else if (item->id == -3 && menu->escape) menu->escape(menu);
}

static void pick_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE && action != MA_CHANGE) return;
    switch (item->id) {
    case 1:
        if (action == MA_ACTIVATE) accept_pick();
        else pick_changed(&pick_screen, item->value);
        break;
    case 2: scenario_type = item->value; open_scenario(); break;
    case 3: size_filter = item->value; open_scenario(); break;
    case -2: accept_pick(); break;
    case -3: if (menu->escape) menu->escape(menu); break;
    default: break;
    }
}

static void file_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (item->id == 1 && action == MA_CHANGE) {
        if (saving && name_item >= 0 && item->value >= 0 && item->value < save_count)
            snprintf(file_screen.items[name_item].text, sizeof(file_screen.items[0].text), "%s",
                     saves[item->value].info.name);
        return;
    }
    if (action != MA_ACTIVATE) return;
    if (item->id == -2 || item->id == 2 || (item->id == 1 && item->kind == MI_LIST)) file_activate();
    else if (item->id == 3) {
        int row = file_selection();
        if (saving && row >= 0 && row < save_count) {
            remove(saves[row].path);
            open_file(true, file_return);
        }
    } else if (item->id == -3) file_escape(&file_screen.menu);
}

static void single_player(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu; (void)item;
    if (action == MA_ACTIVATE) open_single();
}

#ifdef RTS_SMACKER
static screen_t movies;

static void movie_action(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (action != MA_ACTIVATE) return;
    if (item->id < 0) open_title();
    else W2_Clip(menu->app, item->id, true);
}

static void show_movies(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action != MA_ACTIVATE || netgame) return;
    screen_begin(&movies, &art.dimmed, escape_to_title);
    int rows = 0;
    for (int i = 0; i < 17; ++i) {
        const char *title = W2_Clip(menu->app, i, false);
        if (!title) continue;
        irect_t r = {88 + (rows % 2) * 240, 56 + (rows / 2) * 36, 224, 28};
        menuitem_t *button = screen_add(&movies, MI_BUTTON, r);
        button->id = i;
        button->routine = movie_action;
        snprintf(button->text, sizeof(button->text), "%s", title);
        bind_button(button, &art.widgets[1]);
        ++rows;
    }
    menuitem_t *back = screen_add(&movies, MI_BUTTON, (irect_t){208, 404, 224, 28});
    back->id = -1;
    back->routine = movie_action;
    snprintf(back->text, sizeof(back->text), "Back");
    bind_button(back, &art.widgets[1]);
    show(&movies.menu);
}
#endif

bool G_InitMenus(app_t *app, const char *root) {
    front_app = app;
    load_profile();
    snprintf(data_root, sizeof(data_root), "%s", root && root[0] ? root : g_game_default_root);
    W2_StartMedia(data_root, &cd_music_on);
    memset(&chosen, 0, sizeof(chosen));
    scenario_type = size_filter = 0;
    resources_mode = launch_resources = 0;
    picking_replay = record_games = false;
    selected_replay[0] = 0;
    custom_settings = (w2_setup_t){0};
    random_start = false;
    W2_SetCampaign(0, false);
    if (!w2_load_menu_art(root, &art))
        fprintf(stderr, "warcraft-2: menu art was not loaded\n");
    w2_dialog_art(&art);
    if (!w2_strings_load(root))
        fprintf(stderr, "warcraft-2: dialog text was not loaded; using built-in labels\n");
    russian = (unsigned char)L(STR_CAMPAIGN, 2, "").text[0] >= 128;
    return true;
}

menu_t *G_ControlPanel(app_t *app, bool inlevel) {
    front_app = app;
    /* State 4 with byte 0x8127a calls 0x1201c, which opens network scene
     * 3075. The UDP create/join page is that screen in this build. */
    if (!inlevel && return_to_net) {
        return_to_net = false;
        open_engine_net();
        return currentmenu;
    }
    button_race = inlevel ? side() : 1;
    screen_t *screen = inlevel ? &game_screen : &title_screen;
    if (!native_scene(screen, inlevel ? 3044 : 3041, inlevel ? NULL : &art.title,
                      inlevel ? &art.panel[button_race][W2_PANEL_GAME] : NULL,
                      inlevel ? game_escape : NULL)) return NULL;
    if (!inlevel) {
        const menuroutine_t routines[] = {NULL, single_player, open_multiplayer, replay_intro, show_credits};
        const SDL_Keycode keys[] = {0, SDLK_s, SDLK_m, SDLK_r, SDLK_h};
        for (int i = 1; i < screen->menu.numitems; ++i) {
            menuitem_t *item = &screen->items[i];
            if (item->id != -3 && (item->id < 1 || item->id > 4)) continue;
            item->routine = item->id == -3 ? M_MenuQuitGame : routines[item->id];
            item->hotkey = item->id == -3 ? SDLK_x : keys[item->id];
        }
#ifdef RTS_SMACKER
        if (W2_Clip(app, 0, false)) {
            menuitem_t *gallery = screen_add(screen, MI_BUTTON, (irect_t){208, 420, 224, 28});
            gallery->id = 5;
            gallery->routine = show_movies;
            gallery->hotkey = SDLK_v;
            snprintf(gallery->text, sizeof(gallery->text), "Movies");
            bind_button(gallery, &art.widgets[1]);
        }
#endif
        return M_SimpleControlPanel(&screen->menu);
    }
    const menuroutine_t routines[] = {NULL, open_save, open_load, open_options, open_help_menu,
                                     open_objectives, open_end_menu};
    const SDL_Keycode keys[] = {0, SDLK_F11, SDLK_F12, SDLK_F5, SDLK_F1, SDLK_o, SDLK_e};
    for (int i = 1; i < screen->menu.numitems; ++i) {
        menuitem_t *item = &screen->items[i];
        if (item->kind != MI_BUTTON) continue;
        if (item->id != -3 && (item->id < 1 || item->id > 6)) continue;
        item->routine = item->id == -3 ? return_to_game : routines[item->id];
        item->hotkey = item->id == -3 ? SDLK_ESCAPE : keys[item->id];
    }
    return &screen->menu;
}

void G_ShutdownMenus(void) {
    G_StopMusic();
    front_app = NULL;
    w2_free_menu_art(&art);
    w2_strings_free();
}
