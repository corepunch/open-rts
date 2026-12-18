#define _DEFAULT_SOURCE
#include "engine.h"
#include "i_platform.h"
#include "dark-colony.h"
#include "dc_local.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>

/* DC.EXE's screen scripts own layout; the engine runs the screens and the HUD.
 * Native control IDs and dispatch: docs/DC_EXE_FINDINGS.md, Main-menu screens. */
static char root[1024], leader[128], mapname[1024];
static int race;
static int bright_pushed, bright_highlight;
/* The native screen object has 300 controls (0x34 bytes each at +0x88); an
 * item's index is its native control ID. Prose, globe and campaign selector are extra
 * items outside the native screen controls. */
enum { NUMCONTROLS = 300, PROSE = NUMCONTROLS, GLOBE, COUNCIL_BUTTON, INTRO_BUTTON, AI_BUTTON, NUMITEMS };
static menuitem_t items[NUMITEMS];
typedef enum { ORIGINAL, TRAINING, COUNCIL_WARS } campaign_t;
static campaign_t  campaign;
static dc_career_t career;
static bool initialized, have_council, russian;
static enum { LATIN, NEW_WORLD, FARGUS, NASHA_MARKA } alphabet;
static struct {
    const spritesheet_t *intro;
    const spritesheet_t *spin;
    const spritesheet_t *beacon;
    ivec2_t              site;
    int                  stop;
    bool                 earth;
} planet;
static bitmapfont_t council_font;
static int first_scene, council_count[2];
static void menu_escape(menu_t *screen);
static int gadget_tics(const menuitem_t *item);
static void refresh(menu_t *screen);
static void menu_ticker(menu_t *screen);
static menu_t menu = {.items = items, .numitems = NUMITEMS, .modal = true, .escape = menu_escape,
                      .refresh = refresh, .ticker = menu_ticker, .frametics = gadget_tics};
static uint64_t menutime;
static uint64_t globetime;

/* EXP create_tty 0x43854e sets delay 1. do_tty 0x4379ae advances
 * after strictly more than that many milliseconds, through padded rows. */
static struct {
    uint64_t start;
    int      shown;
    int      first;
    bool     active;
} terminal;
static const char *notice;
static char mission_title[128], mission_region[128];
static char ending[2][64];
static char *prose;
static enum { MAIN, SETUP, STORY, BRIEFING, SKIRMISH, QUIT, NETWORK, BROWSE, CONNECT,
              OPTIONS, OBJECTIVES, SAVE, LOAD, DEBRIEF, RESULT, ENCYCLOPEDIA } page;
static int           article_section;
static int           article_index;
static int           article_return;
static bool          article_playing;
static uint64_t      article_time;
static spritesheet_t article;
/* The ended level (DC.EXE 0x4039b0 campaign debrief, 0x404688 result) and
 * the campaign mission it was: its GAMESTAT scene list and entry. */
static outcome_t outcome;
static int scene = -1;
static gamesettings_t editing;
static int editing_speed;
typedef struct { char path[1200]; dc_saveinfo_t info; } saveentry_t;
static saveentry_t *saves;
static int numsaves;
/* client: a joiner in the host's lobby. DC.EXE's join path 0x405670 enters
 * the same MULTI lobby 0x40fb20 as the host (both call 0x401210 with a
 * lobby argument); host-only controls assert player_number == 0 (0x410a53). */
static bool lan, waiting, client;
static char lan_name[NET_NAME_SIZE];
/* Ready checks 16..23 (DC.EXE message 'h', 0x41e3bc): control 133 toggles
 * the local player's own. A ready slot is locked (0x410a32). The match
 * starts once every human is ready; the engine applies that rule. */
static bool lobby_ready[8];
static char lobby_log[NETCHAT_LENGTH * 33 + 256];
static char server_address[128] = "127.0.0.1";
static char network_notice[128], selected_server[64];
static bitmapfont_t fonts[3];
static spritesheet_t background;
static spritesheet_t pictures;
static spritecache_t images;

/* A gadget is an item that plays one FIN sequence: userdata is its FIN and
 * the engine steps anim through the sequence's frames. */
static dc_fin_t animations[16];
static int numanimations;
/* Screen scripts are cheap to reparse; their decoded retail art is not.
 * Move each screen's owned art aside while another screen is active. */
typedef struct {
    bitmapfont_t fonts[3];
    spritesheet_t background, pictures;
    spritecache_t images;
    dc_fin_t animations[16];
    int numanimations;
    bool loaded;
} screenart_t;
static screenart_t *screenart[ENCYCLOPEDIA + 1];

static void move_art(screenart_t *art, bool save) {
    if (save) {
        memcpy(art->fonts, fonts, sizeof(fonts));
        art->background = background;
        art->pictures = pictures;
        art->images = images;
        memcpy(art->animations, animations, sizeof(animations));
        art->numanimations = numanimations;
        art->loaded = true;
        memset(fonts, 0, sizeof(fonts));
        background = pictures = (spritesheet_t){0};
        /* A compound literal creates a 1 MiB stack temporary in debug builds. */
        memset(&images, 0, sizeof(images));
        memset(animations, 0, sizeof(animations));
        numanimations = 0;
    } else {
        memcpy(fonts, art->fonts, sizeof(fonts));
        background = art->background;
        pictures = art->pictures;
        images = art->images;
        memcpy(animations, art->animations, sizeof(animations));
        numanimations = art->numanimations;
        art->loaded = false;
    }
}
/* A banim control (native type 12, button.c create_banim 0x4250bc) lists the
 * entrance gadgets and the push buttons they cover. 0x425214 plays the gadgets
 * one by one when the screen opens and hides each finished gadget so the
 * button beneath shows; hovering a button only brightens it (0x424638). */
typedef struct {
    int gadgets[300];
    int count, started, finished;
} menuentrance_t;
static menuentrance_t entrances[4];
static int numentrances, entrance;
static char messages[300][128];
static dc_skirmish_t skirmish;
typedef struct {
    char path[128], title[128], label[256];
    int players;
} skirmishmap_t;
static skirmishmap_t *maps;
static int nummaps, selectedmap = -1;

static void refresh_skirmish(void);
static bool load_skirmish_maps(void);
static void network_failure(void);
static void result_values(void);

/* the Russian MFONTO sheets put А..Я at 0x5b..0x79, sharing И/Й
 * and Е/Ё. Only convert generated and typed text, scripts already use
 * these slots. The Latin capitals are intact. */
void               G_EncodeText(char *out, size_t size, const char *utf8) {
    /* index by Cyrillic capital, with Ё sharing the Е glyph */
    static const uint8_t fargus[] = "F\203DULT\201PBQRKVYJGHCNEA\200WXIO\213SM\202\204Z";
    static const uint8_t nasha[]  = "AJBIGEN3UZK\202MHO\201PCT\203YXR\220FLVSD\200WQ";
    _Static_assert(sizeof(fargus) == 33 && sizeof(nasha) == 33, "each Russian glyph map covers А to Я");
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)utf8; *p && n + 1 < size; ++p) {
        unsigned ch = *p;
        if (russian && (ch == 0xd0 || ch == 0xd1) && (p[1] & 0xc0) == 0x80) {
            ch = ((ch & 31) << 6) | (*++p & 63);
            if (ch == 0x401 || ch == 0x451) {
                ch = 0x415;
            }
            if (ch < 0x410 || ch > 0x44f) {
                continue;
            }
            unsigned letter = (ch - 0x410) % 32;
            ch = alphabet == FARGUS ? fargus[letter] : alphabet == NASHA_MARKA ? nasha[letter] : 0x5b + letter - (letter >= 9);
        } else if (ch >= 32 && ch < 127) {
            if (russian) {
                ch = (unsigned)toupper((int)ch);
                if (ch >= 0x5b || ch == '#') {
                    ch = '-';
                }
            }
        } else if (ch != '\n') {
            continue;
        }
        out[n++] = (char)ch;
    }
    if (size) {
        out[n] = '\0';
    }
}

static const char *caption(const char *english, const char *translation)  {
    if (!russian) {
        return english;
    }
    char *text = M_va("%s", translation);
    G_EncodeText(text, strlen(text) + 1, text);
    return text;
}

static bool screen_palette(spritesheet_t *sprite, const blob_t *rmp) {
    if (!sprite->numlumps) return true;
    memcpy(sprite->palette, background.source_palette, sizeof(sprite->palette));
    sprite->palette[0] = 0;
    memcpy(sprite->source_palette, sprite->palette, sizeof(sprite->palette));
    free(sprite->palette_maps);
    sprite->palette_map_count = 0;
    sprite->palette_maps = calloc(256, sizeof(*sprite->palette_maps));
    if (!sprite->palette_maps) return false;
    sprite->palette_map_count = 256;
    for (int i = 0; i < 256; ++i) {
        sprite->palette_maps[i].id = i;
        memcpy(sprite->palette_maps[i].indices, rmp->bytes + i * 256, 256);
    }
    return true;
}

static void free_screen(void) {
    if (page == BRIEFING || page == ENCYCLOPEDIA) {
        DC_StopBriefing();
    }
    R_FreeSprite(&article);
    for (int i = 0; i < 3; ++i) HU_FreeFont(&fonts[i]);
    R_FreeSprite(&background);
    R_FreeSprite(&pictures);
    R_FreeSpriteCache(&images);
    for (int i = 0; i < numanimations; ++i) DC_FreeFIN(&animations[i]);
    numanimations = 0;
    free(prose);
    prose = NULL;
    free(maps);
    maps = NULL;
    nummaps = 0;
    free(saves);
    saves = NULL;
    numsaves = 0;
    memset(items, 0, sizeof(items));
    memset(messages, 0, sizeof(messages));
    numentrances = entrance = 0;
    bright_pushed = bright_highlight = 0;
    menu.held = NULL;
}

void G_ShutdownMenus(void) {
    if (waiting || page == BROWSE) M_NetStop();
    waiting = false;
    free_screen();
    for (unsigned i = 0; i < sizeof(screenart) / sizeof(*screenart); ++i) {
        if (!screenart[i]) continue;
        if (screenart[i]->loaded) {
            move_art(screenart[i], false);
            free_screen();
        }
        free(screenart[i]);
        screenart[i] = NULL;
    }
    HU_FreeFont(&council_font);
    initialized = have_council = false;
}

static const spritesheet_t *load_image(const char *name) {
    const spritesheet_t *cached = R_CacheLookup(&images, name);
    if (cached) return cached;
    if (images.count == MAX_DECORATION_SPRITES) return NULL;
    cachedsprite_t *image = &images.entries[images.count];
    char path[1024];
    M_PathJoin(path, sizeof(path), root, name);
    if (!DC_LoadSpriteImage(path, &image->sprite)) return NULL;
    snprintf(image->name, sizeof(image->name), "%s", name);
    ++images.count;
    return &image->sprite;
}

static bool load_animations(const char *name) {
    char path[1024], entry[128];
    M_PathJoin(path, sizeof(path), root, name);
    FILE *file = fopen(DC_AssetPath(path), "r");
    if (!file) return false;
    bool ok = true;
    while (fscanf(file, "%127s", entry) == 1) {
        if (numanimations == 16) { ok = false; break; }
        dc_fin_t *fin = &animations[numanimations++];
        M_PathJoin(path, sizeof(path), root, M_va("ANIMATE/%s", M_Upper(entry)));
        if (!DC_LoadFIN(path, fin)) { ok = false; break; }
        for (int i = 0; i < fin->header->dependency_count; ++i) {
            char key[32];
            snprintf(key, sizeof(key), "SPRITES/%.8s.SPR", fin->dependencies[i].name);
            M_Upper(key);
            if (!load_image(key)) { ok = false; break; }
        }
        if (!ok) break;
    }
    if (ferror(file)) ok = false;
    fclose(file);
    return ok;
}

static void animate(int id, menuanimmode_t mode) {
    if (items[id].userdata) M_MenuAnimate(&items[id], mode);
}

/* 0x4230ac: a FIN frame lasts this many menu ticks; a zero count means 15. */
static int gadget_tics(const menuitem_t *item) {
    const dc_fin_t *fin = item->userdata;
    int raw = fin->frames[item->anim.frame].ticks;
    return ((raw ? raw : 15) + 3) * 15 / 100;
}

static bool read_text(const char *name) {
    char path[1024];
    if (name[0] == '/') snprintf(path, sizeof(path), "%s", name);
    else M_PathJoin(path, sizeof(path), root, name);
    blob_t file;
    if (!W_ReadFile(path, &file)) return false;
    prose = malloc(file.size + 1);
    if (!prose) { W_FreeFile(&file); return false; }
    // keep the inline palette selectors until wrapping and drawing.
    size_t n = 0;
    for (size_t i = 0; i < file.size; ++i) {
        if (file.bytes[i] != '\r') {
            prose[n++] = (char)file.bytes[i];
        }
    }
    /* Some releases end a briefing with FF or FF CR LF FF. Only strip
     * markers in the final whitespace run, never bytes inside the text. */
    for (size_t i = n; i && (isspace((unsigned char)prose[i - 1]) || (uint8_t)prose[i - 1] == 0xff); --i)
        if ((uint8_t)prose[i - 1] == 0xff) n = i - 1;
    prose[n] = '\0';
    W_FreeFile(&file);
    return true;
}

static int compare_maps(const void *a, const void *b) {
    const skirmishmap_t *left = a, *right = b;
    int order = strcmp(left->label, right->label);
    return order ? order : strcmp(left->path, right->path);
}

static bool scan_skirmish_maps(const char *folder, bool variants) {
    char directory[1024];
    M_PathJoin(directory, sizeof(directory), root, folder);
    DIR *dir = opendir(DC_AssetPath(directory));
    if (!dir) return variants && errno == ENOENT;
    struct dirent *entry;
    bool ok = true;
    while ((entry = readdir(dir))) {
        const char *extension = strrchr(entry->d_name, '.');
        if (!extension || strcasecmp(extension, ".SCN")) continue;
        char path[1024], terrain[128], line[256];
        M_PathJoin(path, sizeof(path), directory, entry->d_name);
        FILE *file = fopen(DC_AssetPath(path), "r");
        if (!file) { ok = false; break; }
        skirmishmap_t map = {0};
        int mode;
        bool valid = fgets(terrain, sizeof(terrain), file) &&
            fgets(line, sizeof(line), file) && fgets(map.title, sizeof(map.title), file) &&
            fgets(line, sizeof(line), file) && sscanf(line, "%d %d", &mode, &map.players) == 2;
        fclose(file);
        if (!valid || map.players < 1 || map.players > 8) continue;
        terrain[strcspn(terrain, ".\r\n")] = '\0';
        map.title[strcspn(map.title, "\r\n")] = '\0';
        if (variants) {
            size_t end = strlen(map.title);
            while (end && map.title[end - 1] == ' ') --end;
            if (end + sizeof(" [ALT]") <= sizeof(map.title)) {
                strcpy(map.title + end, russian ? " (ALT)" : " [ALT]");
            }
        }
        const char *description = !strcasecmp(terrain, "desert") ? caption("Desert Map", "ПУСТЫНЯ") :
                                  !strcasecmp(terrain, "jungle") ? caption("Jungle Map", "ДЖУНГЛИ") :
                                  !strcasecmp(terrain, "atlantis") ? caption("Underground", "ПОДЗЕМЕЛЬЕ") : M_Upper(terrain);
        snprintf(map.label, sizeof(map.label), "%-43.43s (%d %s %s)", map.title, map.players, caption("Player", "ИГР."), description);
        int length = snprintf(map.path, sizeof(map.path), "%s/%.*s.MAP", folder,
                              (int)(extension - entry->d_name), entry->d_name);
        if (length < 0 || (size_t)length >= sizeof(map.path)) continue;
        M_PathJoin(path, sizeof(path), root, map.path);
        file = fopen(DC_AssetPath(path), "rb");
        /* The level loader also resolves logical .MAP names to retail .MTG. */
        if (!file) {
            strcpy(strrchr(path, '.'), ".MTG");
            file = fopen(DC_AssetPath(path), "rb");
        }
        if (!file) continue;
        fclose(file);
        skirmishmap_t *grown = realloc(maps, (size_t)(nummaps + 1) * sizeof(*maps));
        if (!grown) { ok = false; break; }
        maps = grown;
        maps[nummaps++] = map;
    }
    closedir(dir);
    return ok;
}

static bool load_skirmish_maps(void) {
    if (!scan_skirmish_maps("SCENARIO/MPLAYER", false)) return false;
    static const char *const extras[] = {"SCENARIO/EXTRA", "SCENARIO/MULTI~13", "SCENARIO/MULTI-~1"};
    int standard = nummaps;
    for (unsigned i = 0; i < sizeof(extras) / sizeof(*extras) && nummaps == standard; ++i) {
        if (!scan_skirmish_maps(extras[i], true)) {
            return false;
        }
    }
    if (nummaps) qsort(maps, nummaps, sizeof(*maps), compare_maps);
    return nummaps > 0;
}

static int active_players(void) {
    int count = 0;
    for (int i = 0; i < 8; ++i) count += skirmish.players[i].type != DC_PLAYER_NONE;
    return count;
}

/* UDP players occupy the first contiguous slots. AI slots travel in
 * the setup record and have no corresponding network node. */
static int human_players(void) {
    int count = 0;
    while (count < 8 && skirmish.players[count].type == DC_PLAYER_HUMAN) {
        ++count;
    }
    return count;
}

static int filtered_map(int row) {
    int count = active_players();
    for (int i = 0; i < nummaps; ++i)
        if (maps[i].players >= count && row-- == 0) return i;
    return -1;
}

static void gadget_pose(int id, int pose) {
    menuanim_t *anim = &items[id].anim;
    if (items[id].userdata && pose >= 0 && anim->first + pose <= anim->last) {
        anim->frame = anim->first + pose;
        anim->mode = MANIM_STOPPED;
    }
}

/* The engine owns the lobby record. These copy Dark Colony's screen into it
 * and back: a seat is race, type, colour and team; the eight option bytes are
 * the skirmish rules. */
static bool dc_net_bad;

static const char *dc_chat_name(void)        {
    return lan_name;
}

static void        push_lobby(void)          {
    for (int i = 0; i < 8; ++i) {
        const dc_skirmish_player_t *p = &skirmish.players[i];
        netseat_t seat = {.race = (uint8_t)p->race, .type = (uint8_t)p->type,
                          .color = (uint8_t)p->color, .team = (uint8_t)p->team, .ready = lobby_ready[i]};
        M_NetSetSeat(i, &seat);
    }
    uint8_t opt[8] = {(uint8_t)skirmish.storage, (uint8_t)skirmish.artifacts, (uint8_t)skirmish.erupting,
                      (uint8_t)skirmish.renewable, (uint8_t)skirmish.flow, (uint8_t)skirmish.quantity,
                      (uint8_t)skirmish.rank, skirmish.seed};
    M_NetSetOptions(opt, sizeof(opt));
}

static bool        pull_lobby(void)          {
    uint8_t opt[16];
    if (M_NetOptions(opt, sizeof(opt)) != sizeof(opt)) return true;
    if (opt[0] > 3 || opt[1] > 3 || opt[2] > 1 || opt[3] > 1 || opt[4] < 1 || opt[4] > 20 || opt[5] < 1 || opt[5] > 20 || opt[6] > 3) {
        return false;
    }
    const int     joined = I_NetPlayerCount();
    dc_skirmish_t shared = {.storage = opt[0], .artifacts = opt[1], .erupting = opt[2], .renewable = opt[3], .flow = opt[4], .quantity = opt[5], .rank = opt[6], .seed = opt[7]};
    for (int i = 0; i < DC_PLAYER_COUNT; ++i) {
        const netseat_t *seat = M_NetSeat(i);
        if (!seat || seat->race >= DC_RACE_COUNT || seat->type > DC_PLAYER_NONE || seat->color >= DC_PLAYER_COUNT || seat->team >= DC_PLAYER_COUNT) {
            return false;
        }
        if (!doomcom || (i < doomcom->numplayers) != (seat->type == DC_PLAYER_HUMAN)) {
            return false;
        }
        shared.players[i] = (dc_skirmish_player_t){.race = seat->race, .type = seat->type,
                                                   .color = seat->color, .team = seat->team};
        if (i < joined) {
            const char *name = I_NetPlayerName(i);
            if (!name[0]) {
                name = i ? M_va("%s %d", caption("Player", "ИГРОК"), i + 1) : caption("Host", "ХОСТ");
            }
            snprintf(shared.players[i].name, sizeof(shared.players[i].name), "%s", name);
        }
        lobby_ready[i] = seat->ready;
    }
    skirmish = shared;
    const char *map = I_NetMap();
    if (!map || !map[0]) map = M_NetLaunchMap();
    selectedmap = -1;
    for (int i = 0; map && i < nummaps; ++i)
        if (!strcmp(maps[i].path, map)) selectedmap = i;
    return true;
}

static void        dc_net_commit(void)       {
    dc_net_bad = !pull_lobby() || M_NetOptions(&(uint8_t){0}, 1) == 0;
    if (!dc_net_bad) DC_RequestSkirmish(M_NetLaunchMap(), &skirmish);
}

static void        use_net(void)             {
    netplay_t net = {.max_players = MAXPLAYERS, .race_count = 2, .joiner_fields = NET_FIELD_RACE, .commit = dc_net_commit, .chat_name = dc_chat_name};
    M_NetUse(&net);
    dc_net_bad = false;
}

static int         consoleplayer_slot(void)  { return client ? doomcom->consoleplayer : 0; }

/* EXP do_scenario2 0x403dd8 and do_win_game 0x404e36 */
static void service_record(dc_career_t stats, int field) {
    enum { FIRST_MEDAL = 25, RANK = 31 };
    static const char *const titles[][DC_COMMANDER_RANKS] = {
        [DC_RACE_HUMAN] = {"LEUT.",  "CAPT.",  "MAJ.",    "COL."},
        [DC_RACE_GRAY]  = {"XIMAL.", "IDRAC.", "SITRUC.", "REGLIA."}
    };
    bool trained = campaign != TRAINING;
    for (int i = 0; i < DC_MEDAL_COUNT; ++i) {
        items[FIRST_MEDAL + i].visible = trained && (stats.medals & (1u << i));
        if (items[FIRST_MEDAL + i].visible) {
            gadget_pose(FIRST_MEDAL + i, race * DC_MEDAL_COUNT + i);
        }
    }
    items[RANK].visible = trained;
    if (trained) {
        gadget_pose(RANK, (race == DC_RACE_HUMAN ? DC_COMMANDER_RANKS : 0) + stats.rank);
        char title[32];
        snprintf(title, sizeof(title), "%s", titles[race][stats.rank]);
        if (russian && race == DC_RACE_HUMAN) {
            static const char *const local[] = {"ЛЕЙТ.", "КАПТ.", "МАЙОР", "ПОЛК."};
            G_EncodeText(title, sizeof(title), local[stats.rank]);
        }
        snprintf(items[field].text, sizeof(items[field].text), "%s %.32s", title, leader);
    } else {
        snprintf(items[field].text, sizeof(items[field].text), "%.32s", leader);
    }
}

static void        refresh_skirmish(void)    {
    for (int i = 0; i < 8; ++i) {
        const dc_skirmish_player_t *p = &skirmish.players[i];
        snprintf(items[i].text, sizeof(items[i].text), "%s", p->type == DC_PLAYER_HUMAN ? p->name : "");
        strcpy(items[72 + i].text, messages[52 + p->type]);
        strcpy(items[80 + i].text, messages[50 + p->race]);
        gadget_pose(8 + i, p->race);
        gadget_pose(88 + i, p->type);
        gadget_pose(96 + i, p->color * 2);
        gadget_pose(142 + i, p->team * 2);
    }
    snprintf(items[121].text, sizeof(items[121].text), "%d%%", skirmish.quantity * 25);
    snprintf(items[125].text, sizeof(items[125].text), "%d%%", skirmish.flow * 25);
    strcpy(items[129].text, messages[(skirmish.players[consoleplayer_slot()].race ? 40 : 30) + skirmish.rank]);
    if (selectedmap >= 0 && maps[selectedmap].players < active_players()) selectedmap = -1;
    snprintf(items[26].text, sizeof(items[26].text), "%s", selectedmap < 0 ? "" : maps[selectedmap].title);
    if (lan) {
        int me     = consoleplayer_slot();
        int seats  = human_players();
        int joined = waiting ? I_NetPlayerCount() : 1;
        for (int i = 0; i < 8; ++i) {
            if (i >= joined && i < seats) {
                strcpy(items[i].text, caption("Open", "СВОБОДНО"));
                items[72 + i].text[0] = '\0';
            }
            items[16 + i].visible  = waiting && i < joined;
            items[16 + i].value    = lobby_ready[i];
            items[180 + i].visible = false;
            bool active = skirmish.players[i].type != DC_PLAYER_NONE;
            items[8 + i].visible   = items[80 + i].visible  = active;
            items[96 + i].visible  = items[142 + i].visible = active;
            items[32 + i].visible  = items[40 + i].visible  = active;
            items[150 + i].visible = items[158 + i].visible = active;
        }
        strcpy(items[72 + me].text, caption("You", "ВЫ"));
        items[137].visible = items[139].visible = items[140].visible = items[141].visible = false;
        strcpy(items[133].text, !waiting ? caption("CREATE", "СОЗДАТЬ") : lobby_ready[me] ? caption("UNREADY", "НЕ ГОТОВ") : caption("READY", "ГОТОВ"));
        /* Chat window 24 shows the log above the lobby status; 25 is the
         * input line (DC.EXE sends "<name>: <text>" as message 'e'). */
        const char *status = network_notice;
        if (!status[0] && !waiting) {
            status = caption("Choose a map and 2-8 players.\nClick slots 3-8 to add humans or AI.", "ВЫБЕРИТЕ КАРТУ НА 2-8 ИГРОКОВ.\nНАЖМИТЕ НА ТИП ИГРОКА В СТРОКАХ 3-8\nДЛЯ ВЫБОРА ЧЕЛОВЕКА ИЛИ КОМПЬЮТЕРА.");
        } else if (!status[0]) {
            const char *state = client ? caption("Connected", "ПОДКЛЮЧЕНО") : caption("Server online", "СЕРВЕР СОЗДАН");
            const char *hint  = joined < seats ? caption("Waiting for players.", "ОЖИДАНИЕ ИГРОКОВ.") : caption("Everyone must press READY to start.", "ДЛЯ СТАРТА ВСЕ НАЖИМАЮТ ГОТОВ.");
            status = M_va("%s. %s %d/%d\n%s", state, caption("Players", "ИГРОКОВ"), joined, seats, hint);
        }
        const char *log = waiting ? M_NetLog() : "";
        size_t used = (size_t)snprintf(lobby_log, sizeof(lobby_log), "%s", log);
        snprintf(lobby_log + used, sizeof(lobby_log) - used, "%s", status);
        menuitem_t *chat = &items[24];
        chat->text[0] = '\0';
        chat->prose = lobby_log;
        int lines = V_TextWrappedHeight(chat->rect.w, chat->font, lobby_log) / chat->font->line_h;
        int shown = chat->rect.h / chat->font->line_h;
        chat->first_row = lines > shown ? lines - shown : 0; /* Newest at the bottom. */
        items[25].visible = waiting;
    }
}

static void        send_chat(void)           {
    if (!items[25].text[0]) return;
    if (M_NetChat(items[25].text)) items[25].text[0] = '\0';
    else notice = "Chat is busy; try again";
}

static void        activate_skirmish(int id) {
    if (id >= 8 && id < 16) skirmish.players[id - 8].race ^= 1;
    else if (id >= 89 && id < 96) {
        dc_skirmish_player_t *p = &skirmish.players[id - 88];
        p->type = p->type == DC_PLAYER_NONE ? DC_PLAYER_AI :
            p->type == DC_PLAYER_AI ? DC_PLAYER_AI_PLUS : DC_PLAYER_NONE;
        /* The native host reserves human colours, then assigns AI colours
         * in slot order to the first free colour (0x4103fe..0x41050c). */
        bool used[8] = {false};
        used[skirmish.players[0].color] = true;
        for (int i = 1; i < 8; ++i) {
            dc_skirmish_player_t *ai = &skirmish.players[i];
            ai->color = 0;
            if (ai->type == DC_PLAYER_NONE) continue;
            for (int j = 0; j < 8; ++j) {
                int color = (i + j) % 8;
                if (!used[color]) { ai->color = color; used[color] = true; break; }
            }
        }
        items[27].first_row = 0;
    } else if ((id >= 32 && id < 48) && (id % 8 == 0 || lan)) {
        int slot = id & 7, oldcolor = skirmish.players[slot].color;
        int newcolor = (oldcolor + (id < 40 ? 1 : 7)) % 8;
        for (int i = 0; i < 8; ++i)
            if (i != slot && skirmish.players[i].type != DC_PLAYER_NONE && skirmish.players[i].color == newcolor)
                skirmish.players[i].color = oldcolor;
        skirmish.players[slot].color = newcolor;
    } else if (id >= 150 && id <= 165) {
        int player = id < 158 ? id - 150 : id - 158;
        skirmish.players[player].team = (skirmish.players[player].team + (id < 158 ? 1 : 7)) % 8;
    } else if (id >= 105 && id <= 108) skirmish.storage = id - 105;
    else if (id >= 110 && id <= 113) skirmish.artifacts = id - 110;
    else if (id == 115 || id == 116) skirmish.erupting = id - 115;
    else if (id == 118 || id == 119) skirmish.renewable = id - 118;
    else if (id >= 122 && id <= 127 && id != 124 && id != 125) {
        int *value = id < 124 ? &skirmish.quantity : &skirmish.flow;
        *value += id & 1 ? 1 : -1;
        if (*value < 1) *value = 1;
        if (*value > 20) *value = 20;
    } else if (id == 130 && skirmish.rank > 0) --skirmish.rank;
    else if (id == 131 && skirmish.rank < 3) ++skirmish.rank;
    else if ((id == 133 || id == 16) && selectedmap >= 0) {
        skirmish.seed = (uint8_t)I_GetTicks();
        snprintf(mapname, sizeof(mapname), "%s", maps[selectedmap].path);
        DC_RequestSkirmish(mapname, &skirmish);
        menumap = mapname;
        M_ClearMenus();
        I_StopTextInput();
    }
    refresh_skirmish();
}

/* Screens start their decorative gadgets only after the banim entrance:
 * 0x404b8c..0x404b9c (INTROE DCSS logo), 0x401f26..0x401f70 (NEWGAMEE),
 * 0x403340..0x403386 (SHUMANE). */
static void start_page_animations(void) {
    if (page == STORY || page == BRIEFING) {
        terminal.start = I_GetTicks64();
    }
    if (page == MAIN) animate(14, MANIM_ONCE);
    if (page == NETWORK) {
        /* NETOPTE constructor 0x405809..0x405828: loop gadgets 14..18. */
        for (int i = 14; i <= 18; ++i) animate(i, MANIM_LOOP);
        items[GLOBE].visible = true;
        globetime = I_GetTicks64();
    }
    if (page == SETUP) {
        animate(race ? 26 : 23, MANIM_LOOP);
        for (int i = 13; i <= 16; ++i) animate(i, MANIM_LOOP);
        for (int i = 29; i <= 35; ++i) animate(i, MANIM_LOOP);
    }
    if (page == BRIEFING) {
        for (int i = 15; i <= 24; ++i) animate(i, MANIM_LOOP);
        animate(39, MANIM_LOOP);
        animate(race ? 35 : 36, MANIM_LOOP);
    }
}

void DC_ControlLooks(menuitem_t *item, int normal, int pushed, int remap,
                     int pushed_light, int highlight) {
    for (int state = 0; state < MS_STATES; ++state) {
        bool down = state == MS_PUSHED;
        int frame = down ? pushed : normal;
        int light = (frame < 0 ? -frame : 16) +
            (down ? pushed_light : state == MS_FOCUS ? highlight : 0);
        item->look[state].cell = frame < 0 ? (down ? normal : pushed) : frame;
        item->look[state].palette = (light > 31 ? 31 : light) * 8 + remap;
    }
}

static void draw_gadget(const menu_t *screen, const menuitem_t *item, irect_t rect) {
    (void)screen;
    const dc_fin_t *fin = item->userdata;
    const dc_fin_frame_t *frame = &fin->frames[item->anim.frame];
    const dc_fin_command_t *parts = fin->frame_commands[item->anim.frame];
    for (int i = 0; i < frame->part_count; ++i) {
        const dc_fin_command_t *part = &parts[i];
        char key[32];
        snprintf(key, sizeof(key), "SPRITES/%.8s.SPR", part->sprite);
        const spritesheet_t *sprite = R_CacheLookup(&images, M_Upper(key));
        if (!sprite || part->cell < 0 || part->cell >= sprite->numlumps) continue;
        const spritecell_t *cell = &sprite->cells[part->cell];
        /* 0x4224d7..0x4224ef passes only the dependency and cell to the UI
         * blitter. World FIN offsets/flags do not position menu gadgets. */
        irect_t dst = {rect.x + cell->displacement.x,
                        rect.y + cell->displacement.y, cell->rect.w, cell->rect.h};
        R_DrawSprite(sprite, part->cell, -1, &cell->rect, &dst, 0, 16);
    }
}

static void draw_globe(const menu_t *screen, const menuitem_t *item, irect_t rect) {
    (void)screen;
    const spritecell_t *cell = &item->sheet->cells[item->anim.frame];
    irect_t dst = {rect.x + cell->displacement.x,
                  rect.y + cell->displacement.y, cell->rect.w, cell->rect.h};
    R_DrawSprite(item->sheet, item->anim.frame, -1, &cell->rect, &dst, 0, 16);
}

/* EXP 0x403b2d places the two 50 ms picture windows at the same
 * origin. The scene record stops the second sheet and starts EPIC. */
static void draw_briefing(const menu_t *screen, const menuitem_t *item, irect_t rect) {
    (void)screen;
    (void)item;
    enum { PLANET_MS = 50, MARKER_MS = 45 };
    const spritesheet_t *intro = planet.intro;
    const spritesheet_t *spin  = planet.spin;
    if (!intro || !spin || intro->numlumps < 2 || spin->numlumps < 2) {
        return;
    }
    uint64_t             elapsed = I_GetTicks64() - globetime;
    uint64_t             tick    = elapsed / PLANET_MS;
    const spritesheet_t *sheet   = intro;
    int                  frame   = 1;
    bool                 marked  = false;
    if (tick < (unsigned)intro->numlumps - 1) {
        frame += (int)tick;
    } else {
        sheet = spin;
        tick -= intro->numlumps - 1;
        if (planet.stop > 0 && planet.stop < spin->numlumps && tick >= (unsigned)planet.stop - 1) {
            frame  = planet.stop;
            marked = true;
        } else {
            frame += (int)(tick % (spin->numlumps - 1));
        }
    }
    const spritecell_t *cell = &sheet->cells[frame];
    irect_t             dst  = {rect.x + cell->displacement.x, rect.y + cell->displacement.y, cell->rect.w, cell->rect.h};
    R_DrawSprite(sheet, frame, -1, &cell->rect, &dst, 0, 16);
    if (marked && planet.beacon && planet.beacon->numlumps > 1) {
        uint64_t start = (uint64_t)(intro->numlumps + frame - 2) * PLANET_MS;
        frame          = 1 + (int)(((elapsed - start) / MARKER_MS) % (planet.beacon->numlumps - 1));
        cell           = &planet.beacon->cells[frame];
        dst            = (irect_t){planet.site.x + cell->displacement.x, planet.site.y + cell->displacement.y, cell->rect.w, cell->rect.h};
        R_DrawSprite(planet.beacon, frame, -1, &cell->rect, &dst, 0, 16);
    }
}

static void menu_routine(menu_t *screen, menuitem_t *item, menuaction_t action);
static const char *map_row(const menuitem_t *item, int row);
static const char *session_row(const menuitem_t *item, int row);

static bool popup(void) {
    return page == QUIT || page == OPTIONS || page == OBJECTIVES || page == SAVE;
}

static const char *save_row(const menuitem_t *item, int row) {
    (void)item;
    return row >= 0 && row < numsaves ? saves[row].info.name : "";
}

static int compare_saves(const void *a, const void *b) {
    return strcmp(((const saveentry_t *)a)->info.name, ((const saveentry_t *)b)->info.name);
}

/* ABI 3 mounts all editions of a game under one save root. Keep the
 * original names for the default package. The editor disallows @. */
static const char *save_prefix(void) {
    const char *id = getenv("MC_GAME_ASSETS");
    if (!id || !id[0] || !strcmp(id, "classic") || strlen(id) > 40 || strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-_") != strlen(id)) {
        return "";
    }
    return M_va("%s@", id);
}

static bool        load_saves(void) {
    char prefix[48];
    snprintf(prefix, sizeof(prefix), "%s", save_prefix());
    DIR *dir = opendir(D_UserDirectory());
    if (!dir) return false;
    struct dirent *entry;
    bool ok = true;
    while ((entry = readdir(dir))) {
        size_t n = strlen(entry->d_name);
        if (n < 5 || strcmp(entry->d_name + n - 4, ".sav") || (prefix[0] ? strncmp(entry->d_name, prefix, strlen(prefix)) != 0 : strchr(entry->d_name, '@') != NULL)) {
            continue;
        }
        saveentry_t save;
        M_PathJoin(save.path, sizeof(save.path), D_UserDirectory(), entry->d_name);
        if (!DC_SaveInfo(save.path, &save.info)) continue;
        saveentry_t *added = realloc(saves, (size_t)(numsaves + 1) * sizeof(*saves));
        if (!added) { ok = false; break; }
        saves = added;
        saves[numsaves++] = save;
    }
    closedir(dir);
    if (numsaves) qsort(saves, numsaves, sizeof(*saves), compare_saves);
    return ok;
}

/* the same ~digit ink selection applies to articles, story and mission text */
static int  prose_lines(const menuitem_t *item, irect_t rect, bool draw) {
    const bitmapfont_t *font = item->font;
    int                 row  = 0;
    int                 ink  = 0;
    int                 x    = 0;
    for (const char *p = prose; p && *p;) {
        if (*p == '~' && p[1] >= '0' && p[1] <= '7') {
            ink = p[1] - '0';
            p += 2;
            continue;
        }
        if (*p == '\n') {
            ++p;
            ++row;
            x = 0;
            continue;
        }
        char word[128];
        int  n = 0;
        do {
            word[n++] = *p++;
        } while (*p && *p != ' ' && *p != '\n' && *p != '~' && n < (int)sizeof(word) - 1);
        word[n] = 0;
        int width = V_TextWidth(font, word);
        if (x && x + width > rect.w) {
            ++row;
            x = 0;
            if (word[0] == ' ') {
                memmove(word, word + 1, n);
                width = V_TextWidth(font, word);
            }
        }
        int y = rect.y + (row - item->first_row) * item->row_height;
        if (draw && y >= rect.y && y + item->row_height <= rect.y + rect.h) {
            static const uint8_t brightness[] = {31, 28, 24, 20, 16};
            int stride = font->glyph_size.w + 1;
            int column = row * (rect.w / stride) + x / stride;
            int left   = terminal.active ? terminal.shown - column : INT_MAX;
            if (left <= 0) {
                break;
            }
            if (left >= (int)strlen(word) + 4) {
                V_DrawText((ivec2_t){rect.x + x, y}, font, word, R_PaletteMap(&font->sprite, 16 * 8 + ink));
            } else {
                for (int i = 0; word[i] && i < left; ++i) {
                    int  age      = left - 1 - i;
                    int  light    = brightness[age < 4 ? age : 4];
                    char glyph[2] = {word[i], 0};
                    V_DrawText((ivec2_t){rect.x + x + i * stride, y}, font, glyph, R_PaletteMap(&font->sprite, light * 8 + ink));
                }
            }
        }
        x += width;
    }
    return row + (x > 0);
}

static void draw_prose(const menu_t *screen, const menuitem_t *item, irect_t rect) {
    (void)screen;
    (void)prose_lines(item, rect, true);
}

static bool open_article(int section, int index) {
    char  path[1024];
    char  title[128];
    char  stem[64];
    int   count = 0;
    int   sound = 0;
    M_PathJoin(path, sizeof(path), root, "INTRFACE/ENCYCLO.TXT");
    FILE *file = fopen(DC_AssetPath(path), "r");
    if (!file) {
        return false;
    }
    bool ok = true;
    for (int i = 0; i <= section && ok; ++i) {
        ok = fscanf(file, "%d", &count) == 1 && count > 0 && count <= 10;
        if (ok && i == section) {
            index = (index + count) % count;
        }
        for (int j = 0; ok && j < (i == section ? index + 1 : count); ++j) {
            ok = fscanf(file, " %127[^:]: %63s %d", title, stem, &sound) == 3;
        }
    }
    fclose(file);
    if (!ok || !fonts[0].line_h || strncasecmp(stem, "encyclo/", 8) || strspn(stem + 8, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != strlen(stem + 8)) {
        return false;
    }
    M_Upper(stem);
    M_PathJoin(path, sizeof(path), root, M_va("%s.SPR", stem));
    spritesheet_t image = {0};
    if (!DC_LoadSpriteImage(path, &image) || image.numlumps <= 1) {
        R_FreeSprite(&image);
        return false;
    }
    char *old = prose;
    if (!read_text(M_va("%s.TXT", stem))) {
        R_FreeSprite(&image);
        prose = old;
        return false;
    }
    free(old);
    R_FreeSprite(&article);
    article         = image;
    article_section = section;
    article_index   = index;
    article_playing = true;
    article_time    = I_GetTicks64();

    /* EXP.EXE 0x402d65 and 0x402dab, native TTY and PIC rectangles */
    menuitem_t *text = &items[PROSE];
    *text = (menuitem_t){.visible = true, .kind = MI_LIST, .rect = {20, 106, 238, 356}, .font = &fonts[0], .row_height = fonts[0].line_h, .ownerdraw = draw_prose, .value = -1};
    M_MenuSetRows(text, prose_lines(text, text->rect, false));
    items[3].link   = PROSE;
    items[4].link   = PROSE;
    items[37].link  = PROSE;
    items[3].step   = -1;
    items[4].step   = 1;
    items[37].fill  = 0xff000000u;
    items[37].color = 0xffff0000u;
    items[GLOBE] = (menuitem_t){.visible = true, .sheet = &article, .rect = {303, 13, 0, 0}, .anim = {.frame = 1}, .ownerdraw = draw_globe};
    for (int i = 0; i < MS_STATES; ++i) {
        items[GLOBE].look[i].cell = -1;
    }
    snprintf(items[12].text, sizeof(items[12].text), "%s", caption("Earth", "ЗЕМЛЯ"));
    snprintf(items[13].text, sizeof(items[13].text), "%s", caption("Mars", "МАРС"));
    snprintf(items[16].text, sizeof(items[16].text), "%s", section == 0 ? caption("Gray Forces", "ВОЙСКА СЕРЫХ") : section == 1 ? caption("Human Forces", "ВОЙСКА ЛЮДЕЙ") : caption("Artifacts", "АРТЕФАКТЫ"));
    size_t n = strlen(title);
    while (n && isspace((unsigned char)title[n - 1])) {
        title[--n] = 0;
    }
    // ENCYCLO.TXT is already in the installed font encoding, including Fargus high bytes.
    snprintf(items[17].text, sizeof(items[17].text), "%s", title);
    DC_PlayNarration(root, M_va("%s.WAV", stem));
    return true;
}

static void step_article(int direction) {
    int frames = article.numlumps - 1;
    if (frames > 0) {
        items[GLOBE].anim.frame = 1 + (items[GLOBE].anim.frame - 1 + direction + frames) % frames;
    }
}

static void option_values(void) {
    snprintf(items[46].text, sizeof(items[46].text), "%d%%", editing_speed);
    snprintf(items[47].text, sizeof(items[47].text), "%d", editing.sound);
    snprintf(items[69].text, sizeof(items[69].text), "%d", editing.music);
    strcpy(items[48].text, messages[10 + editing.detail]);
}

static bool movie_player(void) {
#ifdef RTS_MOVIES
    return I_CanPlayMovie(menu.app);
#else
    return false;
#endif
}

static bool have_intro(bool expansion) {
    if (!movie_player()) return false;
    char path[1200];
    M_PathJoin(path, sizeof(path), root, expansion ? "EXP/AVI/INTRO.AVI" : "AVI/INTRO.AVI");
    FILE *file = fopen(DC_AssetPath(path), "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

static void play_movie(bool expansion, const char *name) {
#ifdef RTS_MOVIES
    if (!movie_player() || !menu.app || netgame || !name[0]) return;
    /* Only take a single AVI basename from the installed scene tables. */
    if (strncasecmp(name, "AVI/", 4) && strncasecmp(name, "AVI\\", 4)) return;
    name += 4;
    size_t n = strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
    if (!n || strcasecmp(name + n, ".avi")) return;
    char path[1200];
    M_PathJoin(path, sizeof(path), root, M_Upper(M_va("%sAVI/%s", expansion ? "EXP/" : "", name)));
    int status = I_PlayMovie(menu.app, DC_AssetPath(path), nosound ? 0 : gamesettings.sound * 10);
    if (status < 0) menu.app->running = false;
    else if (!status && page == MAIN) notice = "Movie unavailable";
#else
    (void)expansion;
    (void)name;
#endif
}

static void economy_choice(void) {
    menuitem_t *choice = &items[AI_BUTTON];
    *choice         = items[3];
    choice->visible = choice->enabled = true;
    choice->rect.x  = items[4].rect.x - items[4].rect.w - choice->rect.w - 2;
    choice->rect.y  = items[4].rect.y;
    snprintf(choice->text, sizeof(choice->text), "%s", career.krusty ? caption("AI KRUSTY", "ИИ КРАСТИ") : caption("AI OPEN-RTS", "ИИ ОБЫЧНЫЙ"));
}

static void council_choice(void) {
    menuitem_t *choice = &items[COUNCIL_BUTTON];
    *choice = items[3];
    choice->rect.x -= choice->rect.w + 1;
    choice->enabled = true;
    snprintf(choice->text, sizeof(choice->text), "MISSION %d/%d  >", first_scene + 1, council_count[race]);
}

static bool load_screen(int next) {
    static const char *const scripts[] = {"INTROE", "NEWGAMEE", "STORYE", "SHUMANE", "MULTIE", "LQCE", "NETOPTE", "DPLAYSE", "GETSVRE", "LOPTE", "LOBJE", "LSGE", "LOADGE",
                                          "WINGAMEE", "MULTIWNE", "ENCYCLOE"};
    static const char *const lists[] = {"INTRO.DAT", "CHOO.DAT", "LOADG.DAT", "SHUMAN.DAT", "TCPWAIT.DAT", NULL, "NET.DAT", "LOADG.DAT", "SERVER.DAT", NULL, NULL, NULL, "LOADG.DAT",
                                        "WINGAME.DAT", "MULTIWIN.DAT", "ENCY.DAT"};
    if (initialized) {
        if (!screenart[page]) screenart[page] = calloc(1, sizeof(*screenart[page]));
        if (!screenart[page]) return false;
        move_art(screenart[page], true);
    }
    free_screen();
    page = next;
    bool cached = screenart[page] && screenart[page]->loaded;
    if (cached) move_art(screenart[page], false);
    memset(&terminal, 0, sizeof(terminal));
    terminal.active = page == STORY || page == BRIEFING;
    terminal.start  = UINT64_MAX;
    menu.itemOn = page == STORY ? 5 : page == BRIEFING ? 2 : 0;
    notice = NULL;
    char path[1024], line[512], name[128], palette_path[1024] = "";
    if (!cached && lists[page] && !load_animations(M_va("INTRFACE/%s", lists[page]))) return false;
    if (page == BRIEFING) {
        planet.intro  = load_image(planet.earth ? "INTRFACE/EARTHG.SPR" : "INTRFACE/GLOBEG.SPR");
        planet.spin   = load_image(planet.earth ? "INTRFACE/EARTHS.SPR" : "INTRFACE/GLOBES.SPR");
        planet.beacon = load_image("INTRFACE/EPIC.SPR");
        items[GLOBE]  = (menuitem_t){.visible = true, .rect = {34, 26, 250, 250}, .ownerdraw = draw_briefing};
        for (int i = 0; i < MS_STATES; ++i) {
            items[GLOBE].look[i].cell = -1;
        }
        globetime = I_GetTicks64();
    }
    if (page == NETWORK) {
        const spritesheet_t *globe = load_image("INTRFACE/BLEW.SPR");
        if (!globe || globe->numlumps < 2) return false;
        /* PIC window 0x40578b..0x4057a6, outside NETOPTE's controls. */
        items[GLOBE] = (menuitem_t){.sheet = globe, .rect = {336, 24, 0, 0},
            .anim = {.frame = 1}, .ownerdraw = draw_globe};
        for (int i = 0; i < MS_STATES; ++i) items[GLOBE].look[i].cell = -1;
    }
    if (popup()) {
        spritesheet_t palette = {0};
        M_PathJoin(path, sizeof(path), root, "PALETTE.GIF");
        if (!cached && !W_LoadGIFTexture(path, &palette)) return false;
        if (!cached) memcpy(background.source_palette, palette.source_palette, sizeof(background.source_palette));
        R_FreeSprite(&palette);
        M_PathJoin(palette_path, sizeof(palette_path), root, "PALETTE.RMP");
    }
    M_PathJoin(path, sizeof(path), root, M_va("INTRFACE/%s", scripts[page]));
    FILE *file = fopen(DC_AssetPath(path), "r");
    if (!file) return false;
    /* Script fields that need the fonts, messages and brightness lines, which
     * may follow the control that uses them. */
    enum { PUSH = 1, CHECK, LABEL, TEXT, GADGET, PICTURE, LIST, SCROLL };
    typedef struct { int kind, message, font, remap, normal, pushed; } scriptcontrol_t;
    scriptcontrol_t controls[NUMCONTROLS] = {0};
    struct { char name[16]; uint32_t argb; } colours[8];
    int numcolours = 0;
    isize2_t screen = {0};
    bool ok = true;
    while (fgets(line, sizeof(line), file)) {
        char kind[32];
        int id, desc, red, green, blue;
        irect_t rect;
        if (sscanf(line, "size %d %d %d %d", &rect.x, &rect.y, &rect.w, &rect.h) == 4) {
            screen = (isize2_t){640, 480};
            continue;
        }
        if (sscanf(line, "size %d %d", &screen.w, &screen.h) == 2) continue;
        if (sscanf(line, "bright_pushed %d", &bright_pushed) == 1 ||
            sscanf(line, "bright_highlight %d", &bright_highlight) == 1) continue;
        if (sscanf(line, "colour %15s %d %d %d", name, &red, &green, &blue) == 4) {
            if (numcolours == 8) { ok = false; break; }
            snprintf(colours[numcolours].name, sizeof(colours[numcolours].name), "%.15s", name);
            colours[numcolours++].argb = 0xff000000u | (uint32_t)red << 16 |
                (uint32_t)green << 8 | (uint32_t)blue;
        } else if (sscanf(line, "background %127s", name) == 1) {
            M_PathJoin(path, sizeof(path), root, M_va("%s.GIF", M_Upper(name)));
            if (!cached && !W_LoadGIFTexture(path, &background)) ok = false;
            M_PathJoin(palette_path, sizeof(palette_path), root, M_va("%s.RMP", M_Upper(name)));
        } else if (sscanf(line, "pictures %127s", name) == 1) {
            M_PathJoin(path, sizeof(path), root, M_va("%s.SPR", M_Upper(name)));
            if (!cached && !DC_LoadSpriteImage(path, &pictures)) ok = false;
        } else if (sscanf(line, "font %d %127s", &id, name) == 2) {
            if (id < 0 || id >= 3 || (!cached && !DC_LoadFont(root,
                    M_va("%s.SPR", M_Upper(name)), &fonts[id]))) ok = false;
        } else if (sscanf(line, "textmsg %d %127[^\r\n]", &id, name) == 2) {
            if (id < 0 || id >= NUMCONTROLS) { ok = false; break; }
            strcpy(messages[id], name);
        } else if (sscanf(line, "%31s %d %d %d %d %d %d", kind, &id, &desc,
                           &rect.x, &rect.y, &rect.w, &rect.h) == 7 &&
                   (!strcmp(kind, "pushb") || !strcmp(kind, "checkb") ||
                    !strcmp(kind, "label") || !strcmp(kind, "in_text") || !strcmp(kind, "gadget") ||
                    !strcmp(kind, "picture") || !strcmp(kind, "list") || !strcmp(kind, "scroll"))) {
            if (id < 0 || id >= NUMCONTROLS || rect.w <= 0 || rect.h <= 0) { ok = false; break; }
            menuitem_t *item = &items[id];
            *item = (menuitem_t){.rect = rect, .visible = true, .link = -1,
                                 .routine = menu_routine};
            controls[id] = (scriptcontrol_t){.remap = 7, .normal = -1, .pushed = -1};
            int script = controls[id].kind = !strcmp(kind, "pushb") ? PUSH :
                !strcmp(kind, "checkb") ? CHECK : !strcmp(kind, "label") ? LABEL :
                !strcmp(kind, "in_text") ? TEXT : !strcmp(kind, "picture") ? PICTURE :
                !strcmp(kind, "list") ? LIST : !strcmp(kind, "scroll") ? SCROLL : GADGET;
            item->kind = script == PUSH ? MI_BUTTON : script == CHECK ? MI_CHECK :
                script == LIST ? MI_LIST : script == SCROLL ? MI_SCROLLBAR : MI_STATIC;
            if (script == PUSH || script == CHECK || script == PICTURE)
                sscanf(line, "%*s %*d %*d %*d %*d %*d %*d %d %d", &controls[id].normal, &controls[id].pushed);
            if (strstr(line, "align centre") || strstr(line, "align  centre")) item->align = MALIGN_CENTER;
            char *label = strstr(line, "label centre ");
            if (label) {
                sscanf(label, "label centre %d %d", &controls[id].message, &controls[id].font);
                item->align = MALIGN_CENTER;
            } else if ((label = strstr(line, " label "))) sscanf(label, " label %d", &controls[id].message);
            if ((label = strstr(line, "remap "))) sscanf(label, "remap %d", &controls[id].remap);
            if ((label = strstr(line, " font "))) sscanf(label, " font %d", &controls[id].font);
            if (script == TEXT) {
                item->maxchars = rect.w;
                sscanf(line, "%*s %*d %*d %*d %*d %*d %*d %d", &controls[id].font);
                if ((label = strstr(line, " init "))) sscanf(label, " init %d", &controls[id].message);
            }
            if (controls[id].message < 0 || controls[id].message >= NUMCONTROLS ||
                controls[id].font < 0 || controls[id].font >= 3) { ok = false; break; }
            if (script == GADGET) {
                char animation[32] = "";
                sscanf(line, "%*s %*d %*d %*d %*d %*d %*d %31s", animation);
                const dc_fin_label_t *sequence = NULL;
                for (int i = 0; i < numanimations && !sequence; ++i) {
                    item->userdata = &animations[i];
                    sequence = DC_FINLabel(&animations[i], animation);
                }
                if (!sequence) { ok = false; break; }
                item->anim.first = sequence->start;
                item->anim.last = sequence->end;
                animate(id, strstr(line, "anim_oneoff") ? MANIM_ONCE :
                            strstr(line, "anim_loop") ? MANIM_LOOP : MANIM_STOPPED);
                if (strstr(line, "read_write")) item->kind = MI_BUTTON;
                item->ownerdraw = draw_gadget;
            }
            /* list N ... selbg <colour>; scroll N ... list <id>;
             * pushb N ... list <id> <rows>. */
            if (script == LIST && (label = strstr(line, " selbg ")) &&
                sscanf(label, " selbg %15s", name) == 1)
                for (int i = 0; i < numcolours; ++i)
                    if (!strcmp(colours[i].name, name)) item->color = colours[i].argb;
            if ((script == SCROLL || script == PUSH) && (label = strstr(line, " list ")) &&
                sscanf(label, " list %d %d", &item->link, &item->step) >= 1) {
                if (item->link < 0 || item->link >= NUMCONTROLS) { ok = false; break; }
                if (script == SCROLL) {
                    item->fill = 0xff000000u;
                    item->color = 0xffff0000u; /* Native default colour 1. */
                }
            }
        } else if (!strncmp(line, "banim", 5)) {
            /* banim id desc ngadgets nbuttons gadget... button...: the gadgets
             * play in list order. Buttons are always drawn beneath their
             * gadget here, so only the gadget list is retained. */
            int values[300], count = 0;
            char *cursor = line + 5, *end;
            while (count < 300) {
                long value = strtol(cursor, &end, 10);
                if (end == cursor) break;
                if (value < 0 || value >= NUMCONTROLS) { ok = false; break; }
                values[count++] = (int)value;
                cursor = end;
            }
            if (count < 4 || values[2] <= 0 || values[3] < 0 || count != 4 + values[2] + values[3] ||
                numentrances == 4) { ok = false; break; }
            menuentrance_t *added = &entrances[numentrances++];
            added->count = values[2];
            added->started = added->finished = 0;
            memcpy(added->gadgets, values + 4, (size_t)values[2] * sizeof(int));
        }
    }
    if (ferror(file)) ok = false;
    fclose(file);
    blob_t rmp;
    if (!W_ReadFile(palette_path, &rmp)) return false;
    if (rmp.size < 0x10000) { W_FreeFile(&rmp); return false; }
    ok = screen_palette(&pictures, &rmp) && ok;
    for (int i = 0; i < 3; ++i) ok = screen_palette(&fonts[i].sprite, &rmp) && ok;
    bool expansion_text = ((page == STORY || page == BRIEFING) && campaign == COUNCIL_WARS) ||
                          (page == OBJECTIVES && DC_CouncilMap(level.map_path));
    if (expansion_text && council_font.sprite.numlumps)
        ok = screen_palette(&council_font.sprite, &rmp) && ok;
    const bitmapfont_t *prose_font = expansion_text && council_font.sprite.numlumps ? &council_font : &fonts[0];
    for (int i = 0; i < images.count; ++i) ok = screen_palette(&images.entries[i].sprite, &rmp) && ok;
    W_FreeFile(&rmp);
    for (int i = 0; i < NUMCONTROLS; ++i) {
        menuitem_t *item = &items[i];
        int script = controls[i].kind;
        const bitmapfont_t *font = item->font = &fonts[controls[i].font];
        if (controls[i].message) strcpy(item->text, messages[controls[i].message]);
        if (script == TEXT) {
            item->rect.w *= font->glyph_size.w + 1;
            item->rect.h *= font->line_h;
        }
        /* Centred text sits half a glyph right, except in text fields; a
         * left-aligned label is inset one glyph and centred vertically. */
        if (item->align) item->inset.x = script == TEXT ? 0 : (font->glyph_size.w + 1) / 2;
        else if (script == LABEL)
            item->inset = (ivec2_t){font->glyph_size.w, (item->rect.h - font->glyph_size.h) / 2};
        /* Only buttons and pictures have frames; other text is at full light. */
        item->sheet = &pictures;
        if (script == PUSH || script == CHECK || script == PICTURE)
            DC_ControlLooks(item, controls[i].normal, controls[i].pushed, controls[i].remap,
                            bright_pushed, bright_highlight);
        else
            for (int state = 0; state < MS_STATES; ++state)
                item->look[state] = (menulook_t){.cell = -1, .palette = 16 * 8 + controls[i].remap};
        if (script == LIST) {
            item->row_height = font->glyph_size.h;
            item->look[MS_PUSHED].palette = controls[i].remap;
        }
    }
    menu.background = &background;
    menu.palette = background.source_palette;
    if (page == MAIN && !have_intro(false)) items[16].visible = false;
    if (page == MAIN && have_council && items[0].visible && items[0].kind == MI_BUTTON) {
        /* Use the installed campaign button's own face and row spacing.
         * The expansion's INTROE replaces the whole menu, losing LAN and training. */
        menuitem_t *button = &items[COUNCIL_BUTTON];
        *button = items[0];
        button->enabled = true;
        button->rect.x = (screen.w - button->rect.w) / 2;
        button->rect.y -= items[1].rect.y > items[0].rect.y ? items[1].rect.y - items[0].rect.y : button->rect.h;
        strcpy(button->text, "THE COUNCIL WARS");
    }
    if (page == SETUP) {
        items[5].kind = MI_TEXTFIELD;
        economy_choice();
        items[campaign == TRAINING ? 3 : 2].visible = false;
        if (campaign == COUNCIL_WARS) {
            strcpy(items[3].text, "START COUNCIL WARS");
            council_choice();
            if (have_intro(true)) {
                /* The left portrait covers part of the Start row. Use the
                 * unobstructed space beside Back and its shorter button. */
                menuitem_t *intro = &items[INTRO_BUTTON];
                *intro = items[4];
                intro->visible = intro->enabled = true;
                intro->rect.x -= intro->rect.w + 1;
                strcpy(intro->text, "INTRO");
            }
        }
        items[19].visible = items[20].visible = false;
        for (int i = 21; i <= 26; ++i) items[i].visible = false;
        items[race ? 26 : 23].visible = true;
        snprintf(items[5].text, sizeof(items[5].text), "%s", leader);
        items[0].group = items[1].group = 1;
        items[race].value = 1;
    }
    /* Text viewport arguments at 0x4023f8/0x403030, separate from widgets.
     * Its two arrow buttons scroll it a line at a time. */
    if (page == STORY || page == BRIEFING) {
        items[PROSE] = (menuitem_t){.visible = true, .font = prose_font,
            .rect = page == STORY ? (irect_t){10, 13, 579, 420} : (irect_t){310, 212, 294, 225}};
        menuitem_t *up = &items[page == STORY ? 2 : 4], *down = &items[3];
        up->link = down->link = PROSE;
        up->step = -1;
        down->step = 1;
    }
    if (page == STORY) {
        const char *path = race ? "INTRFACE/ASTORY.TXT" : "INTRFACE/HSTORY.TXT";
        if (!read_text(campaign == COUNCIL_WARS ? M_va("EXP/%s", path) : path)) ok = false;
    }
    if (page == BRIEFING) {
        items[10].visible = false;
        items[race ? 36 : 35].visible = false;
        service_record(career, 5);
        snprintf(items[6].text, sizeof(items[6].text), "%s", mission_title);
        snprintf(items[7].text, sizeof(items[7].text), "%s", mission_region);
        if (!read_text(M_va("%.*s.TXT", (int)strlen(mapname) - 4, mapname))) ok = false;
    }
    if (page == ENCYCLOPEDIA) {
        if (!open_article(1, 0)) {
            notice = "Cannot open ENCYCLO.TXT";
        }
    } else if (page == STORY || page == BRIEFING) {
        menuitem_t *text = &items[PROSE];
        text->kind       = MI_LIST;
        text->row_height = text->font->line_h;
        text->ownerdraw  = draw_prose;
        text->value      = -1;
        M_MenuSetRows(text, prose_lines(text, text->rect, false));
    }
    if (page == SKIRMISH) {
        selectedmap = -1;
        if (!load_skirmish_maps()) ok = false;
        strcpy(items[120].text, caption(messages[5], "ЗАПАС РЕСУРСОВ"));
        strcpy(items[124].text, caption(messages[4], "СКОРОСТЬ ДОБЫЧИ"));
        items[0].kind = MI_TEXTFIELD;
        items[27].row = map_row;
        /* The four option rows are each one choice. 133 is a native check
         * box that this port uses as the start button. */
        for (int i = 105; i <= 119; ++i) items[i].group = i <= 108 ? 1 : i <= 113 ? 2 : i <= 116 ? 3 : 4;
        items[105 + skirmish.storage].value = items[110 + skirmish.artifacts].value = 1;
        items[115 + skirmish.erupting].value = items[118 + skirmish.renewable].value = 1;
        items[133].kind = MI_BUTTON;
        items[25].kind = MI_TEXTFIELD;
        items[25].text[0] = '\0';
        for (int i = 166; i <= 173; ++i) items[i].visible = i == 166;
        for (int i = 180; i <= 187; ++i) items[i].visible = i == 180;
        for (int i = 17; i <= 23; ++i) items[i].visible = false;
        refresh_skirmish();
    }
    if (page == NETWORK) {
        /* use the two unused transport rows for the local LAN name. */
        items[0].value    = items[0].group = 1;
        items[1].kind     = MI_STATIC;
        items[2].kind     = MI_TEXTFIELD;
        items[2].maxchars = NET_NAME_SIZE - 1;
        items[3].visible  = items[10].visible = false;
        strcpy(items[0].text, "LAN / UDP");
        strcpy(items[1].text, caption("Player name", "ИМЯ ИГРОКА"));
        strcpy(items[2].text, lan_name);
    }
    if (page == CONNECT) {
        menu.itemOn = 3;
        items[menu.itemOn].kind = MI_TEXTFIELD;
        snprintf(items[menu.itemOn].text, sizeof(items[menu.itemOn].text), "%s",
                 server_address);
    }
    if (page == BROWSE) {
        items[0].row = session_row;
        selected_server[0] = '\0';
        strcpy(items[6].text, caption("Select LAN Session", "СЕТЕВЫЕ ИГРЫ"));
        strcpy(items[5].text, caption("JOIN", "ВХОД"));
        snprintf(items[0].text, sizeof(items[0].text), "%s", caption("Searching for LAN games...\nChoose a map and press CREATE on the host.\nUse ADDRESS to connect directly.", "ПОИСК ИГР В СЕТИ...\nНА СЕРВЕРЕ ВЫБЕРИТЕ КАРТУ И НАЖМИТЕ СОЗДАТЬ.\nДЛЯ ВХОДА ПО IP НАЖМИТЕ АДРЕС."));
        /* Use the native button row's unused interval for direct connection. */
        items[18] = items[4];
        items[18].rect.x = items[17].rect.x + items[17].rect.w;
        strcpy(items[18].text, caption("ADDRESS", "АДРЕС"));
    }
    if (page == OPTIONS) {
        editing = gamesettings;
        editing_speed = game_speed;
        option_values();
    }
    if (page == OBJECTIVES) {
        char briefing[1024];
        snprintf(briefing, sizeof(briefing), "%s", level.map_path);
        char *dot = strrchr(briefing, '.');
        if (dot) strcpy(dot, ".TXT");
        const char *relative = briefing;
        size_t prefix = strlen(root);
        if (!strncmp(briefing, root, prefix) && briefing[prefix] == '/') relative += prefix + 1;
        if (!dot || !read_text(relative)) {
            const char *goal = DC_LevelSkirmish(&level) ? caption("Destroy the opposing colonies and protect your colony.", "УНИЧТОЖЬТЕ КОЛОНИИ ПРОТИВНИКА И ЗАЩИТИТЕ СВОЮ.") : caption("No mission briefing is available.", "НЕТ ОПИСАНИЯ МИССИИ.");
            prose = malloc(strlen(goal) + 1);
            if (prose) strcpy(prose, goal);
            else ok = false;
        }
        menuitem_t *list = &items[50];
        if (expansion_text) list->font = prose_font;
        list->row_height = list->font->line_h;
        list->ownerdraw  = draw_prose;
        M_MenuSetRows(list, prose_lines(list, list->rect, false));
        list->value = -1;
    }
    if (page == SAVE || page == LOAD) {
        if (!load_saves()) notice = "Cannot read the save directory";
        menuitem_t *list = &items[page == SAVE ? 50 : 0];
        list->row = save_row;
        list->value = -1;
        M_MenuSetRows(list, numsaves);
        strcpy(list->text, caption("No saved games", "НЕТ СОХРАНЕННЫХ ИГР"));
        list->prose = list->text;
        if (page == SAVE) { items[54].kind = MI_TEXTFIELD; menu.itemOn = 54; }
        else for (int i = 17; i <= 23; ++i) items[i].visible = false;
    }
    if (page == DEBRIEF || page == RESULT) result_values();
    entrance = 0;
    if (!numentrances) start_page_animations();
    menutime = I_GetTicks64();
    /* Screen constructors play the open sound before the entrances, and
     * 0x425214 plays sound 186 as each entrance gadget starts. */
    S_StartUISound(UI_SOUND_SCREEN);
    if (numentrances) S_StartUISound(UI_SOUND_GADGET);
    ok = ok && screen.w > 0 && screen.h > 0 &&
        (popup() || background.numlumps) && fonts[0].sprite.numlumps;
    if (ok && page == BRIEFING && campaign != TRAINING && scene >= 0) {
        DC_PlayNarration(root, M_va("%sMISSION/%c%d.WAV", campaign == COUNCIL_WARS ? "EXP/" : "", race ? 'G' : 'H', scene + 1));
    }
    return ok;
}

static bool council_installed(void) {
    /* A combined install retains the original scene tables, audio and menu.
     * Only advertise the add-on if both races can enter their first mission. */
    static const char *const required[] = {
        "EXP/INTRFACE/HSTORY.TXT", "EXP/INTRFACE/ASTORY.TXT",
        "SCENARIO/AEROGEN/AERO01.MAP", "SCENARIO/COUNCIL/COUN01.MAP"
    };
    char path[1200];
    for (int side = 0; side < 2; ++side) {
        M_PathJoin(path, sizeof(path), root, side ? "GAMESTAT/GXSCENE.TXT" : "GAMESTAT/HXSCENE.TXT");
        FILE *file = fopen(DC_AssetPath(path), "r");
        if (!file) return false;
        char line[256];
        int rows = 0;
        while (rows < 9 && fgets(line, sizeof(line), file)) ++rows;
        fclose(file);
        if (rows != 9 || sscanf(line, "%d", &council_count[side]) != 1 ||
            council_count[side] <= 0 || council_count[side] > 99) return false;
    }
    for (size_t i = 0; i < sizeof(required) / sizeof(*required); ++i) {
        M_PathJoin(path, sizeof(path), root, required[i]);
        FILE *file = fopen(DC_AssetPath(path), "rb");
        if (!file) return false;
        fclose(file);
    }
    return DC_CouncilMap(path);
}

bool G_InitMenus(app_t *app, const char *data_root) {
    menu.app = app;
    if (strlen(data_root) >= sizeof(root)) return false;
    strcpy(root, data_root);
    campaign = ORIGINAL;
    have_council = council_installed();
    menu.numitems = NUMITEMS;
    if (have_council) {
        /* Localized base games may use the Latin lowercase slots for another alphabet. */
        DC_LoadFont(root, "EXP/INTRFACE/MFONTO5.SPR", &council_font);
    }
    initialized = load_screen(MAIN);
    /* the first INTROE message spells НОВАЯ КАМПАНИЯ in this alphabet. */
    alphabet = LATIN;
    if (initialized) {
        if (!strcmp(messages[1], "gh][y d[fi[gcy")) {
            alphabet = NEW_WORLD;
        } else if (!strcmp(messages[1], "YJDFZ RFVGFYBZ")) {
            alphabet = FARGUS;
        } else if (!strncmp(messages[1], "HOBAQ KAM\201AHUQ", sizeof("HOBAQ KAM\201AHUQ") - 1)) {
            alphabet = NASHA_MARKA;
        }
    }
    russian = alphabet != LATIN;
    strcpy(lan_name, G_PlayerName());
    strcpy(leader, lan_name);
    if (!initialized) G_ShutdownMenus();
    return initialized;
}

menu_t *G_ControlPanel(app_t *app, bool in_level) {
    (void)in_level;
    if (!initialized) return NULL;
    if (page != MAIN && !load_screen(MAIN)) {
        fprintf(stderr, "Could not load Dark Colony main menu\n");
        menuerror = true;
        app->running = false;
        return NULL;
    }
    menu.itemOn = 0;
    notice = NULL;
    return &menu;
}

void DC_OpenQuitDialog(app_t *app) {
    if (!initialized || menuactive) return;
    if (!load_screen(QUIT)) {
        fprintf(stderr, "Could not load Dark Colony quit dialog\n");
        menuerror = true;
        return;
    }
    menu.itemOn = 57;
    menu.app = app;
    M_SetupNextMenu(&menu);
    app->dragging_select = false;
    app->selection_rect = (irect_t){0};
}

static void open_popup(app_t *app, int next, int focus) {
    if (!initialized || menuactive) return;
    if (!load_screen(next)) { menuerror = true; app->running = false; return; }
    menuinlevel = true;
    menu.app = app;
    M_SetupNextMenu(&menu);
    menu.itemOn = focus;
    app->dragging_select = false;
    app->selection_rect = (irect_t){0};
}

void DC_OpenOptionsDialog(app_t *app) { open_popup(app, OPTIONS, 56); }
void DC_OpenObjectives(app_t *app) { open_popup(app, OBJECTIVES, 56); }
void DC_OpenSave(app_t *app) {
    if (!netgame) open_popup(app, SAVE, 54);
    else M_StartMessage("Saving is available in single-player games");
}

/* GAMESTAT/<H|G|HT|GT>SCENE.TXT: eight faction names, the mission count,
 * then each mission's .scn, title, region and map prefix lines. Reads entry
 * `index`, or with `map` set finds the entry for that map; returns its
 * index or -1. */
static int read_scene(int side, campaign_t mode, int index, const char *map,
                      char factions[8][32]) {
    char path[1024], line[256], title[128] = "", region[128] = "", prefix[256] = "";
    const char *suffix = mode == COUNCIL_WARS ? "X" : mode == TRAINING ? "T" : "";
    M_PathJoin(path, sizeof(path), root, M_va("GAMESTAT/%c%sSCENE.TXT", side ? 'G' : 'H', suffix));
    FILE *file = fopen(DC_AssetPath(path), "r");
    if (!file) return -1;
    int found = -1, entry = -1;
    for (int i = 0; i < 9 && fgets(line, sizeof(line), file); ++i) {
        if (i == 8 || !factions) continue;
        size_t n = strcspn(line, "\r\n");
        while (n && (line[n - 1] == ' ' || line[n - 1] == '.')) --n;
        snprintf(factions[i], 32, "%.*s", (int)n, line);
    }
    while (found < 0 && fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = '\0';
        size_t n = strlen(line);
        if (n < 4 || strcasecmp(line + n - 4, ".scn")) continue;
        ++entry;
        if (!fgets(title, sizeof(title), file) || !fgets(region, sizeof(region), file) ||
            !fgets(prefix, sizeof(prefix), file)) break;
        prefix[strcspn(prefix, "\r\n")] = '\0';
        if (map) {
            size_t m = strlen(map), p = strlen(prefix);
            if (m >= p + 4 && !strncasecmp(map + m - p - 4, prefix, p) && !strcasecmp(map + m - 4, ".MAP") &&
                (m == p + 4 || map[m - p - 5] == '/')) found = entry;
        } else if (entry == index) found = entry;
    }
    if (found >= 0 && map && !factions) {
        /* Each entry ends its path group with victory and defeat movies. */
        for (int i = 0; i < 2; ++i) {
            ending[i][0] = 0;
            if (!fgets(line, sizeof(line), file)) continue;
            size_t len = strcspn(line, "\r\n");
            if (len < sizeof(ending[i])) {
                memcpy(ending[i], line, len);
                ending[i][len] = 0;
            }
        }
    }
    if (found >= 0 && !map) {
        /* load_scenario 0x43a553..0x43a5c4 follows the two movies */
        int earth = 0;
        planet.stop  = 0;
        planet.earth = false;
        if (fgets(line, sizeof(line), file) && fgets(line, sizeof(line), file) && fgets(line, sizeof(line), file) && sscanf(line, "%d %d %d", &planet.stop, &planet.site.x, &planet.site.y) == 3 && fgets(line, sizeof(line), file) && sscanf(line, "%d", &earth) == 1) {
            planet.earth = earth != 0;
            if ((unsigned)planet.site.x >= 640 || (unsigned)planet.site.y >= 480) {
                planet.stop = 0;
            }
        } else {
            planet.stop = 0;
        }
    }
    fclose(file);
    if (found < 0 || map) return found;
    title[strcspn(title, "\r\n")] = '\0';
    region[strcspn(region, "\r\n")] = '\0';
    snprintf(mission_title, sizeof(mission_title), "%s", title);
    snprintf(mission_region, sizeof(mission_region), "%s", region);
    snprintf(mapname, sizeof(mapname), "%s.MAP", M_Upper(prefix));
    return found;
}

static bool scene_mission(int index) {
    if (read_scene(race, campaign, index, NULL, NULL) != index) return false;
    scene = index;
    return true;
}

static void network_failure(void) {
    const char *why = M_NetNotice();
    if (why && why[0]) snprintf(network_notice, sizeof(network_notice), "%.127s", why);
    else if (neterror[0]) snprintf(network_notice, sizeof(network_notice), "%.127s", neterror);
    else if (!network_notice[0]) snprintf(network_notice, sizeof(network_notice), "The connection failed");
    if (russian) {
        M_Upper(network_notice);
    }
    M_NetStop();
    waiting = false;
    notice = network_notice;
    if (page == CONNECT) snprintf(items[3].text, sizeof(items[3].text), "%s", network_notice);
}

static bool join_session(const char *address) {
    network_notice[0] = '\0';
    memset(lobby_ready, 0, sizeof(lobby_ready));
    if (!M_NetJoinAddress(address)) { network_failure(); return true; }
    waiting = true;
    client = false;
    return load_screen(CONNECT);
}

/* DC.EXE 0x4043ae: each side's line on the debrief and result screens. */
static const char *side_name(int owner, char factions[8][32]) {
    const dc_skirmish_t *setup = DC_LevelSkirmish(&level);
    if (setup && setup->players[owner].name[0]) return setup->players[owner].name;
    if (owner == consoleplayer && leader[0]) return leader;
    /* keep the original team label on the debrief after its last unit dies */
    int team = G_SideStats(owner)->team - 1;
    if (team >= 0 && team < 8 && factions[team][0]) return factions[team];
    return M_va("%s%d", caption("Player", "ИГРОК"), owner); /* 0x410091 */
}

static void result_values(void) {
    bool won = outcome == OUTCOME_VICTORY;
    /* 0x404758: MULTIWNE's title; WINGAMEE has its own textmsg 20/21. */
    snprintf(items[8].text, sizeof(items[8].text), "%s", page == DEBRIEF ? messages[won ? 20 : 21] : won ? caption("Victory", "ПОБЕДА") : caption("Defeat", "ПОРАЖЕНИЕ"));
    char factions[8][32] = {{0}};
    if (scene >= 0) read_scene(race, campaign, -1, level.map_path, factions);
    for (int owner = 0, row = 0; owner < 8 && row < 8; ++owner) {
        const sidestats_t *stats = G_SideStats(owner);
        if (!(level.sides & (1u << owner)) && !stats->kills && !stats->losses) continue;
        snprintf(items[row++].text, sizeof(items[0].text), "%.16s %s%6.6d       %s%4.4d       %s%4.4d", side_name(owner, factions), caption("Money:", "ДЕНЬГИ "), level.player_resources[owner][0], caption("Kills:", "УБИТО "), stats->kills, caption("Losses:", "ПОТЕРИ "), stats->losses);
    }
    if (page != DEBRIEF) return;
    dc_career_t display = career;
    display.medals = DC_Debrief(won, scene).medals;
    service_record(display, 11);
    items[12].visible = items[36].visible = false;
    for (int i = 57; i <= 68; ++i) items[i].visible = false; /* award captions */
    items[race ? 34 : 33].visible = false; /* ACOM or HCOM portrait */
}

/* Shown over the ended level. A campaign mission resolves its race and
 * entry from the map, so a restored game also continues its campaign. */
void DC_ShowResult(outcome_t result) {
    if (!initialized) return;
    outcome = result;
    scene = -1;
    if (!DC_LevelSkirmish(&level) && !netgame)
        for (int side = 0; side < 2 && scene < 0; ++side)
            for (int mode = ORIGINAL; mode <= (have_council ? COUNCIL_WARS : TRAINING) && scene < 0; ++mode)
                if ((scene = read_scene(side, (campaign_t)mode, -1, level.map_path, NULL)) >= 0) {
                    race = side;
                    campaign = (campaign_t)mode;
                }
    if (scene >= 0) {
        career = DC_Debrief(false, scene);
        G_StopMusic();
        play_movie(campaign == COUNCIL_WARS, ending[result != OUTCOME_VICTORY]);
    }
    if (menuactive) M_ClearMenus();
    if (!load_screen(scene >= 0 ? DEBRIEF : RESULT)) {
        fprintf(stderr, "Could not load Dark Colony result screen\n");
        G_ResultScreen(result);
        return;
    }
    menuinlevel = true;
    M_SetupNextMenu(&menu);
    menu.itemOn = scene >= 0 ? 10 : 9;
    if (menu.app) menu.app->dragging_select = false;
}

static void leave_level(void) {
    menuleave = true;
    M_ClearMenus();
}

/* 0x4039b0: NEXT MISSION advances after a victory and replays a defeat.
 * DC.EXE loads no screen after the last mission (INTRFACE/WINE and WINUKE
 * are unreferenced), so the campaign ends at the main menu. */
static bool next_mission(void) {
    bool won = outcome == OUTCOME_VICTORY;
    if (won && campaign != TRAINING) {
        career = DC_Debrief(true, scene);
    }
    if (scene_mission(won ? scene + 1 : scene)) {
        return load_screen(BRIEFING);
    }
    leave_level();
    return true;
}

static void activate(app_t *app, int id) {
    bool ok = true;
    notice = NULL;
    if (page == QUIT) {
        if (id == 56) app->running = false;
        if (id == 56 || id == 57) M_ClearMenus();
    } else if (page == OPTIONS) {
        int *value = NULL, step = 1, maximum = 10, minimum = 0;
        if (id == 40 || id == 41) { value = &editing_speed; step = 10; minimum = 10; maximum = 200; }
        else if (id == 42 || id == 43) value = &editing.sound;
        else if (id == 67 || id == 68) value = &editing.music;
        else if (id == 44 || id == 45) { value = &editing.detail; maximum = 2; }
        if (value) {
            if ((id == 40 || id == 41) && netgame && consoleplayer) return;
            *value += (id == 40 || id == 42 || id == 44 || id == 67) ? -step : step;
            if (*value < minimum) *value = minimum;
            if (*value > maximum) *value = maximum;
            S_SetVolume(editing.sound * 10);
            option_values();
        } else if (id == 55) {
            S_SetVolume(gamesettings.sound * 10);
            M_ClearMenus();
        } else if (id == 56) {
            if ((!netgame || consoleplayer == 0) &&
                !G_QueueTiccmd(&(ticcmd_t){.order = TC_SPEED, .product = editing_speed})) {
                notice = "Command queue is full; try again";
                return;
            }
            gamesettings = editing;
            S_SetVolume(editing.sound * 10);
            if (!D_SaveSettings(editing_speed)) { notice = "Cannot save settings"; M_StartMessage(notice); return; }
            M_ClearMenus();
        }
    } else if (page == OBJECTIVES) {
        if (id == 56) M_ClearMenus();
    } else if (page == SAVE) {
        if (id == 55) M_ClearMenus();
        else if (id == 56) {
            const char *name = items[54].text;
            if (!*name) { notice = "Enter a save name"; M_StartMessage(notice); return; }
            for (const char *p = name; *p; ++p)
                if (!isalnum((unsigned char)*p) && *p != ' ' && *p != '_' && *p != '-' && !(russian && (unsigned char)*p >= 0x80 && (unsigned char)*p <= 0x99)) {
                    notice = "Use letters, numbers, spaces, hyphens or underscores";
                    M_StartMessage(notice);
                    return;
                }
            snprintf(g_savename, sizeof(g_savename), "%.32s", name);
            M_PathJoin(g_savefile, sizeof(g_savefile), D_UserDirectory(), M_va("%s%s.sav", save_prefix(), g_savename));
            M_ClearMenus();
        }
    } else if (page == LOAD) {
        if (id == 4) ok = load_screen(MAIN);
        else if (id == 5 && items[0].value >= 0 && items[0].value < numsaves) {
            saveentry_t *save = &saves[items[0].value];
            dc_saveinfo_t checked;
            if (!DC_SaveInfo(save->path, &checked)) {
                notice = "The saved game is damaged or incompatible"; M_StartMessage(notice); return;
            }
            snprintf(g_loadfile, sizeof(g_loadfile), "%s", save->path);
            snprintf(mapname, sizeof(mapname), "%s", checked.map);
            if (checked.skirmish) DC_RequestSkirmish(mapname, &checked.setup);
            menumap = mapname;
            M_ClearMenus();
        }
    } else if (page == MAIN) {
        if (id == 12) app->running = false;
        else if (id == 16 && !netgame && movie_player()) play_movie(false, "AVI/INTRO.AVI");
        else if (id == 5 && !netgame) {
            article_return = MAIN;
            ok             = load_screen(ENCYCLOPEDIA);
        } else if (id == 2 && !netgame) {
            ok = load_screen(LOAD);
        }
        else if ((id == 0 || id == 1 || (id == COUNCIL_BUTTON && have_council)) && !netgame) {
            campaign = id == COUNCIL_BUTTON ? COUNCIL_WARS : id == 1 ? TRAINING : ORIGINAL;
            first_scene = 0;
            race        = DC_RACE_HUMAN;
            career      = (dc_career_t){0};
            ok = load_screen(SETUP);
        } else if (id == 3 && !netgame) {
            lan = true;
            network_notice[0] = '\0';
            use_net();
            ok = load_screen(NETWORK);
        } else if (id == 4 && !netgame) {
            lan = false;
            skirmish = (dc_skirmish_t){.erupting = 1, .quantity = 4, .flow = 4};
            for (int i = 0; i < 8; ++i)
                skirmish.players[i] = (dc_skirmish_player_t){.race = i & 1,
                    .type = i ? (i == 1 ? DC_PLAYER_AI : DC_PLAYER_NONE) : DC_PLAYER_HUMAN,
                    .color = i == 1 ? 1 : 0, .team = i};
            const char *name = G_PlayerName();
            strcpy(skirmish.players[0].name, name[0] ? name : caption("Player0", "ИГРОК"));
            ok = load_screen(SKIRMISH);
        } else notice = menuinlevel ? "Escape resumes the current game" : "This menu is not implemented yet";
    } else if (page == SETUP) {
        if (id == 0 || id == 1) {
            race = id;
            if (campaign == COUNCIL_WARS) {
                first_scene %= council_count[race];
                council_choice();
            }
            items[23].visible = race == DC_RACE_HUMAN;
            items[26].visible = race == DC_RACE_GRAY;
            animate(race ? 26 : 23, MANIM_LOOP);
        } else if (id == AI_BUTTON) {
            career.krusty = !career.krusty;
            economy_choice();
        } else if (id == COUNCIL_BUTTON && campaign == COUNCIL_WARS) {
            first_scene = (first_scene + 1) % council_count[race];
            council_choice();
        } else if (id == INTRO_BUTTON && campaign == COUNCIL_WARS && movie_player()) {
            play_movie(true, "AVI/INTRO.AVI");
        } else if (id == 4) ok = load_screen(MAIN);
        else if (id == 2 || id == 3) {
            if (!leader[0]) { menu.itemOn = 5; notice = "Type a name for your leader"; }
            else ok = scene_mission(first_scene) && load_screen(campaign == TRAINING || first_scene ? BRIEFING : STORY);
        }
    } else if (page == STORY) {
        if (id == 4) ok = load_screen(SETUP);
        else if (id == 5) ok = load_screen(BRIEFING);
    } else if (page == NETWORK) {
        if (id == 6) ok = load_screen(MAIN);
        else if (id == 4) {
            skirmish = (dc_skirmish_t){.erupting = 1, .quantity = 4, .flow = 4};
            for (int i = 0; i < 8; ++i)
                skirmish.players[i] = (dc_skirmish_player_t){.race = i & 1, .color = i, .team = i,
                    .type = i < 2 ? DC_PLAYER_HUMAN : DC_PLAYER_NONE};
            strcpy(skirmish.players[0].name, lan_name[0] ? lan_name : caption("Host", "ХОСТ"));
            network_notice[0] = '\0';
            ok = load_screen(SKIRMISH);
        } else if (id == 5) {
            network_notice[0] = '\0';
            ok = load_screen(BROWSE);
            if (ok && !M_NetBrowse()) network_failure();
        }
    } else if (page == BROWSE) {
        if (id == 4) { M_NetStop(); ok = load_screen(NETWORK); }
        else if (id == 17) {
            network_notice[0] = '\0';
            if (!M_NetBrowse()) network_failure();
            selected_server[0] = '\0';
            items[0].first_row = 0;
        } else if (id == 18) { M_NetStop(); ok = load_screen(CONNECT); }
        else if (id == 5 && selected_server[0]) ok = join_session(selected_server);
    } else if (page == CONNECT) {
        if (id == 1) { M_NetStop(); waiting = false; ok = load_screen(NETWORK); }
        else if (id == 0 && !waiting) ok = join_session(server_address);
    } else if (page == SKIRMISH) {
        if (id == 132) {
            if (lan) M_NetStop();
            waiting = client = false;
            ok = load_screen(lan ? NETWORK : MAIN);
        } else if (lan && waiting && id == 25) {
            send_chat();
            refresh_skirmish();
        } else if (lan && waiting) {
            int me = consoleplayer_slot();
            if (id == 8 + me && !lobby_ready[me]) M_NetCycleRace(me);
            else if (id == 133) M_NetToggleReady();
            if (!pull_lobby()) {
                snprintf(network_notice, sizeof(network_notice), "Host sent an invalid game setup");
                network_failure();
            }
            refresh_skirmish();
        } else if (lan && !waiting) {
            if (id >= 90 && id < 96) {
                int  slot   = id - 88;
                int  humans = human_players();
                int *type   = &skirmish.players[slot].type;
                if (*type == DC_PLAYER_HUMAN) {
                    for (int i = slot + 1; i < humans; ++i) {
                        skirmish.players[i].type = DC_PLAYER_NONE;
                    }
                    *type = DC_PLAYER_AI;
                } else if (*type == DC_PLAYER_NONE && humans == slot) {
                    *type = DC_PLAYER_HUMAN;
                } else {
                    *type = *type == DC_PLAYER_NONE ? DC_PLAYER_AI : *type == DC_PLAYER_AI ? DC_PLAYER_AI_PLUS : DC_PLAYER_NONE;
                }
                items[27].first_row = 0;
            } else if ((id >= 8 && id < 16 && skirmish.players[id - 8].type != DC_PLAYER_NONE) ||
                       (id >= 32 && id < 48 && skirmish.players[id & 7].type != DC_PLAYER_NONE) ||
                       (id >= 150 && id <= 165 && skirmish.players[(id - 150) % 8].type != DC_PLAYER_NONE) ||
                       (id >= 105 && id <= 131)) {
                activate_skirmish(id);
            } else if (id == 133 && selectedmap >= 0) {
                skirmish.seed = (uint8_t)I_GetTicks();
                memset(lobby_ready, 0, sizeof(lobby_ready));
                push_lobby();
                const skirmishmap_t *map   = &maps[selectedmap];
                const char          *title = lan_name[0] ? M_va("%s - %s", lan_name, map->title) : map->title;
                network_notice[0] = '\0';
                if (M_NetHost(title, map->path, human_players())) {
                    waiting = true;
                } else {
                    network_failure();
                }
            }
            refresh_skirmish();
        } else if (!lan) activate_skirmish(id);
    } else if (page == DEBRIEF) {
        if (id == 9) leave_level();
        else if (id == 10) ok = next_mission();
    } else if (page == RESULT) {
        if (id == 9) leave_level();
    } else if (page == BRIEFING) {
        if (id == 0) ok = load_screen(campaign == TRAINING || (campaign == COUNCIL_WARS && scene > 0) ? SETUP : STORY);
        else if (id == 2) {
            DC_NextCareer(mapname, career);
            DC_StopBriefing();
            menumap = mapname;
            M_ClearMenus();
        }
        else if (id == 1) {
            article_return = BRIEFING;
            ok             = load_screen(ENCYCLOPEDIA);
        }
    } else if (page == ENCYCLOPEDIA) {
        if (!id) {
            ok = load_screen(article_return);
        } else if (id == 1 || id == 2 || id == 11 || id == 7 || id == 8) {
            int section = id == 1 ? 1 : id == 2 ? 0 : id == 11 ? 2 : article_section;
            int index   = id == 7 ? article_index - 1 : id == 8 ? article_index + 1 : 0;
            notice = open_article(section, index) ? NULL : "Cannot open encyclopedia entry";
        } else if (id == 5 || id == 6) {
            article_playing = false;
            step_article(id == 5 ? -1 : 1);
        } else if (id == 9 || id == 10) {
            article_playing = id == 10;
            article_time    = I_GetTicks64();
        }
    }
    if (!ok) {
        fprintf(stderr, "Could not load Dark Colony menu screen %d\n", page);
        menuerror = true;
        app->running = false;
    }
}

static bool selectable(int id) {
    const menuitem_t *item = &items[id];
    if (page == OPTIONS && netgame && consoleplayer && (id == 40 || id == 41)) return false;
    if (page == LOAD && id == 5) return items[0].value >= 0 && items[0].value < numsaves;
    if ((page == OBJECTIVES || page == SAVE || page == LOAD || page == ENCYCLOPEDIA) &&
        (item->kind == MI_LIST || item->kind == MI_SCROLLBAR)) return item->visible;
    if (page == CONNECT && waiting) return id == 1;
    if (page == CONNECT && id == 3) return !waiting;
    if (page == BROWSE) {
        if (id == 5) return selected_server[0] != '\0';
        if (id == 0 || id == 1) return true;
    }
    if (page == SKIRMISH) {
        if (lan && waiting) {
            int me = consoleplayer_slot();
            return id == 132 || id == 133 || id == 25 || (id == 8 + me && !lobby_ready[me]);
        }
        if (lan) {
            if (id >= 90 && id < 96) {
                return true;
            }
            if (id >= 8 && id < 16) return skirmish.players[id - 8].type != DC_PLAYER_NONE;
            if (id >= 32 && id < 48) return skirmish.players[id & 7].type != DC_PLAYER_NONE;
            if (id >= 150 && id <= 165) return skirmish.players[(id - 150) % 8].type != DC_PLAYER_NONE;
            if (id >= 105 && id <= 131 && id != 124 && id != 125 && id != 128 && id != 129) return items[id].visible;
            if (id == 132) return true;
            if (id == 133) return selectedmap >= 0;
            return id == 27 || id == 28 || id == 29 || id == 30;
        }
        if (id == 88 || (id > 32 && id < 40) || (id > 40 && id < 48)) return false;
        if (id >= 9 && id < 16 && skirmish.players[id - 8].type == DC_PLAYER_NONE) return false;
        if (id >= 150 && id <= 165 && skirmish.players[(id - 150) % 8].type == DC_PLAYER_NONE) return false;
        if ((id == 16 || id == 133) && selectedmap < 0) return false;
        if (item->kind == MI_LIST || item->kind == MI_SCROLLBAR) return item->visible;
    }
    return item->visible && (item->kind == MI_BUTTON || item->kind == MI_CHECK ||
                             item->kind == MI_TEXTFIELD);
}

static const char *map_row(const menuitem_t *item, int row) {
    (void)item;
    return maps[filtered_map(row)].label;
}

static const char *session_row(const menuitem_t *item, int row) {
    (void)item;
    static char label[128];
    int count;
    const netgame_t *games = I_NetGames(&count);
    if (row < 0 || row >= count) {
        return "";
    }
    snprintf(label, sizeof(label), "%.31s  %d/%d", games[row].name[0] ? games[row].name : games[row].map, games[row].players, games[row].capacity);
    return label;
}

/* Bring the items in line with the setup, the network and the catalog. */
static void refresh(menu_t *screen) {
    (void)screen;
    for (int i = 0; i < NUMCONTROLS; ++i) items[i].enabled = selectable(i);
    if (page == SKIRMISH) {
        menuitem_t *list = &items[27];
        int rows = 0;
        list->value = -1;
        for (; filtered_map(rows) >= 0; ++rows)
            if (filtered_map(rows) == selectedmap) list->value = rows;
        M_MenuSetRows(list, rows);
    }
    if (page == BROWSE) {
        menuitem_t *list = &items[0];
        int rows;
        const netgame_t *games = I_NetGames(&rows);
        list->value = -1;
        for (int i = 0; i < rows; ++i)
            if (!strcmp(games[i].address, selected_server)) list->value = i;
        M_MenuSetRows(list, rows);
        list->prose = network_notice[0] ? network_notice : list->text;
    }
    if (page == CONNECT) items[3].prose = notice == network_notice ? network_notice : NULL;
    if (page == OPTIONS) option_values();
}

static void menu_escape(menu_t *screen) {
    app_t *app = screen->app;
    if (popup()) {
        if (page == OPTIONS) S_SetVolume(gamesettings.sound * 10);
        M_ClearMenus();
    }
    else if (page == LOAD) { if (!load_screen(MAIN)) { menuerror = true; app->running = false; } }
    else if (page == DEBRIEF || page == RESULT) activate(app, 9);
    else if (page != MAIN) activate(app, page == SKIRMISH ? 132 : page == NETWORK ? 6 :
        page == CONNECT ? 1 : page == BROWSE || page == SETUP || page == STORY ? 4 : 0);
    else if (menuinlevel) M_ClearMenus();
}

static void menu_routine(menu_t *screen, menuitem_t *item, menuaction_t action) {
    app_t *app = screen->app;
    int id = (int)(item - items);
    if (action == MA_CHANGE && page == SAVE && id == 50) {
        snprintf(items[54].text, sizeof(items[54].text), "%s", save_row(item, item->value));
        return;
    }
    if (action == MA_CHANGE && item->kind == MI_TEXTFIELD) {
        if (page == NETWORK && id == 2) {
            snprintf(lan_name, sizeof(lan_name), "%.16s", item->text);
        } else if (page == CONNECT && id == 3 && !waiting) {
            snprintf(server_address, sizeof(server_address), "%s", item->text);
        } else if (page == SKIRMISH && id == 0 && !lan) {
            snprintf(skirmish.players[0].name, sizeof(skirmish.players[0].name), "%.16s", item->text);
            refresh_skirmish();
        } else if (page == SETUP && id == 5) snprintf(leader, sizeof(leader), "%s", item->text);
        else return;
        if (!(page == SKIRMISH && id == 0)) notice = NULL;
        return;
    }
    if (action == MA_CHANGE && page == BROWSE && id == 0) {
        int count;
        const netgame_t *games = I_NetGames(&count);
        if (item->value >= 0 && item->value < count) {
            strcpy(selected_server, games[item->value].address);
        }
        return;
    }
    if (action == MA_CHANGE && page == SKIRMISH && id == 27) {
        selectedmap = filtered_map(item->value);
        refresh_skirmish();
        return;
    }
    if (action != MA_ACTIVATE) return;
    /* Enter on a field or the session list confirms the screen. A mouse click
     * acts on the control it hit. */
    if (page == SKIRMISH && id == 25 && screen->held == item) return; /* A click only focuses. */
    if (screen->held != item) {
        if (page == SETUP && id == 5) id = campaign == TRAINING ? 2 : 3;
        else if (page == CONNECT && id == 3) id = 0;
        else if ((page == BROWSE || page == LOAD) && id == 0) id = 5;
        else if (page == SAVE && (id == 54 || id == 50)) id = 56;
    }
    activate(app, id);
}

static void step_entrances(void) {
    while (entrance < numentrances) {
        menuentrance_t *e = &entrances[entrance];
        if (e->started + 1 < e->count) {
            const menuitem_t *g = &items[e->gadgets[e->started]];
            /* 0x425257..0x425294: the next gadget starts when the running one
             * reaches its third frame, so the entrances overlap. */
            if (!g->visible || !g->userdata || g->anim.frame - g->anim.first == 2) {
                animate(e->gadgets[++e->started], MANIM_ONCE);
                S_StartUISound(UI_SOUND_GADGET);
            }
        }
        if (e->finished < e->count) {
            menuitem_t *g = &items[e->gadgets[e->finished]];
            /* 0x4252a5..0x4252be: hide completed gadgets. An omitted
             * transport's hidden gadget cannot tick or block the entrance. */
            if (!g->visible || g->anim.mode == MANIM_STOPPED) {
                g->visible = false;
                ++e->finished;
            }
        }
        if (e->finished < e->count) return;
        if (++entrance == numentrances) start_page_animations();
    }
}

static void menu_ticker(menu_t *screen) {
    if (page == ENCYCLOPEDIA && article_playing && I_GetTicks64() - article_time >= 33) {
        step_article(1);
        article_time = I_GetTicks64();
    }
    S_StartUISound(UI_SOUND_SCREEN);
    if (screen->app && screen->app->window)
        I_SetWindowTitle(screen->app->window, notice ? notice : "Dark Colony");
    if (waiting) {
        int status = M_NetPoll();
        if (status < 0) {
            bool joiner = client;
            network_failure();
            if (joiner) {
                /* The joiner returns to the address screen with the reason. */
                client = false;
                if (!load_screen(CONNECT)) { menuerror = true; return; }
                notice = network_notice;
                snprintf(items[3].text, sizeof(items[3].text), "%s", network_notice);
            } else if (page == SKIRMISH) refresh_skirmish();
            else if (page == CONNECT) snprintf(items[3].text, sizeof(items[3].text), "%s", network_notice);
        } else if (status > 0) {
            waiting = client = false;
            if (dc_net_bad) {
                menumap = NULL;
                snprintf(network_notice, sizeof(network_notice), "Host sent an invalid game setup");
                notice = network_notice;
                M_NetStop();
                if (page == SKIRMISH) refresh_skirmish();
            } else {
                M_ClearMenus();
                return;
            }
        } else if (!client && page == CONNECT && M_NetInLobby()) {
            uint8_t opt[16];
            if (M_NetOptions(opt, sizeof(opt)) != sizeof(opt)) {
                /* A command-line host has no lobby setup; its joiners just wait. */
                strcpy(items[3].text, caption("Joined. Waiting for the host", "ОЖИДАНИЕ СЕРВЕРА"));
            } else {
                /* Joined: enter the host's lobby (0x405670 -> 0x401210 -> 0x40fb20). */
                lan = client = true;
                if (!load_screen(SKIRMISH) || !pull_lobby()) {
                    snprintf(network_notice, sizeof(network_notice), "Host sent an invalid game setup");
                    network_failure();
                    client = false;
                    if (!load_screen(CONNECT)) menuerror = true;
                    notice = network_notice;
                    snprintf(items[3].text, sizeof(items[3].text), "%s", network_notice);
                    return;
                }
                refresh_skirmish();
            }
        } else if (page == SKIRMISH && (M_NetHosting() || M_NetInLobby())) {
            if (!pull_lobby()) {
                bool joiner = client;
                snprintf(network_notice, sizeof(network_notice), "Host sent an invalid game setup");
                network_failure();
                if (joiner) {
                    client = false;
                    if (!load_screen(CONNECT)) menuerror = true;
                    notice = network_notice;
                    snprintf(items[3].text, sizeof(items[3].text), "%s", network_notice);
                }
                return;
            }
            refresh_skirmish();
        } else if (page == CONNECT) {
            strcpy(items[3].text, caption("Connecting... Escape cancels", "ПОДКЛЮЧЕНИЕ... ESC - ОТМЕНА"));
        }
    }
    if (page == BROWSE) {
        int count;
        const netgame_t *games = I_NetGames(&count);
        bool found = false;
        for (int i = 0; i < count; ++i) found |= !strcmp(games[i].address, selected_server);
        if (!found) selected_server[0] = '\0';
        if (neterror[0]) network_failure();
    }
    uint64_t now = I_GetTicks64();
    if (terminal.active && items[PROSE].font) {
        menuitem_t *text    = &items[PROSE];
        int         columns = text->rect.w / (text->font->glyph_size.w + 1);
        if (text->first_row != terminal.first || !columns || !text->row_height) {
            terminal.active = false;
        } else if (now >= terminal.start) {
            enum { CHARACTER_MS = 2, TRAIL = 5 };
            uint64_t cells = (now - terminal.start) / CHARACTER_MS;
            int      rows  = text->rect.h / text->row_height;
            if (cells >= (uint64_t)text->rows * columns) {
                terminal.active = false;
                terminal.first  = text->rows - rows;
            } else {
                terminal.shown = (int)cells + TRAIL;
                terminal.first = terminal.shown / columns - rows + 1;
            }
            if (terminal.first > text->rows - rows) {
                terminal.first = text->rows - rows;
            }
            if (terminal.first < 0) {
                terminal.first = 0;
            }
            text->first_row = terminal.first;
        }
    }
    if (page == NETWORK && items[GLOBE].visible && now - globetime > 50) {
        /* PIC mode 1, 0x426497..0x426608: skip elapsed 50 ms frames,
         * wrap to cell 1 at the SPR count; cell 0 is not in this loop. */
        menuitem_t *globe = &items[GLOBE];
        uint64_t frame = globe->anim.frame + (now - globetime) / 50;
        globe->anim.frame = frame < (uint64_t)globe->sheet->numlumps ? (int)frame : 1;
        globetime = now;
    }
    if (now - menutime <= 16) return; /* DC.EXE 0x421ebd: menu cadence. */
    menutime = now;
    /* Gadget ticker 0x422828 holds the last one-off pose, as the engine's
     * MANIM_ONCE does; the world animation ticker 0x423dd0 resets to zero. */
    M_MenuTicker(&menu);
    step_entrances();
}
