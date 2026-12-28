#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "t_local.h"
#include "dc_local.h"
#include <stdio.h>
#include <string.h>

/* A mission's end: its script, or elimination on a skirmish map, ends the
 * level through the engine; the native WINGAMEE debrief or MULTIWNE result
 * opens over it, and its buttons continue the campaign or leave. */

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static RtsGameModel *model;
static SDL_Surface *surface;
static app_t app = {.win = {640, 480}, .running = true};

static void screenshot(const char *name) {
    V_BeginFrame(0xff000000u);
    M_Drawer(&app);
    V_ReadPixels(surface->pixels, surface->pitch);
    SDL_SaveBMP(surface, name);
}

/* Let the screen's entrance gadgets play out and uncover the buttons. */
static void settle(void) {
    for (int i = 0; i < 70; ++i) { SDL_Delay(17); M_Ticker(); }
}

static void press(int id) {
    menuitem_t *item = &currentmenu->items[id];
    item->routine(currentmenu, item, MA_ACTIVATE);
}

static bool load(const char *map) {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = map};
    menuleave = false;
    menumap = NULL;
    M_ClearMenus();
    return rts_game_model_load(model, &config);
}

/* Remove every unit of a team (or owner), then let the model run. */
static void wipe(int team, bool by_owner) {
    mobjlist_t all = P_ListMobjs();
    for (int i = 0; i < all.count; ++i) {
        mobj_t *unit = all.items[i];
        if ((by_owner ? unit->owner : unit->team) == team && unit->type_id != MT_VENT)
            P_RemoveMobj(unit);
    }
    P_FreeMobjList(&all);
    int scan = (DC_TRIGGER_PERIOD * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000;
    for (int tic = 0; tic < scan && !menuactive; ++tic) {
        rts_game_model_tick(model, RTS_TICK_MS);
    }
}

static bool starts_with(const char *text, const char *prefix) {
    return !strncmp(text, prefix, strlen(prefix));
}

/* the first commander arrives by transport. Separate direct kills from
 * nearby experience and carry a promotion through a real level load. */
static int  career_progression(void) {
    const char *map = "SCENARIO/HUMAN/HUMAN01.MAP";
    DC_NextCareer(map, (dc_career_t){.kills = 65, .experience = 9});
    CHECK(load(map));
    for (int tick = 0; tick < 12 * RTS_TICRATE; ++tick) {
        CHECK(rts_game_model_tick(model, RTS_TICK_MS));
    }
    mobj_t *commander = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && unit->native_type_id == DC_TYPE_HUMAN_COMMANDER && unit->team == DC_TEAM_PLAYER) {
            commander = unit;
            break;
        }
    }
    CHECK(commander);
    mobj_t victim  = {.native_type_id = DC_TYPE_GRAY, .team = 1, .core.position = commander->core.position};
    mobj_t trooper = {.team = DC_TEAM_PLAYER};
    G_UnitKilled(&victim, &trooper);
    dc_career_t promoted = DC_Debrief(true, 0);
    CHECK(promoted.rank == 1 && promoted.kills == 65 && !promoted.experience && promoted.medals == 1);
    for (int kill = 0; kill < 15; ++kill) {
        G_UnitKilled(&victim, commander);
    }
    dc_career_t retry = DC_Debrief(false, 0);
    dc_career_t next  = DC_Debrief(true, 0);
    CHECK(!retry.rank && !retry.medals && retry.experience == 9 && retry.kills == 65);
    CHECK(next.rank == 1 && next.medals == 11 && next.kills == 80);
    DC_NextCareer(map, next);
    CHECK(load(map));
    CHECK(DC_CommanderType(DC_TEAM_PLAYER, DC_TYPE_HUMAN_COMMANDER) == DC_TYPE_HUMAN_COMMANDER + 1);
    CHECK(DC_CommanderType(1, DC_TYPE_GRAY_COMMANDER) == DC_TYPE_GRAY_COMMANDER);
    CHECK(DC_Debrief(true, 9).rank == 2);
    CHECK(load(map));
    CHECK(!DC_Debrief(false, 0).rank);
    return 0;
}

/* isolate debrief routing from the order-driven test_campaign battles.
 * resolve the scene from the loaded map, as after restoring a save. */
static int  progression(const char *victory, const char *defeat) {
    enum { TO_BATTLE = 2, RESULT_TITLE = 8, NEXT_MISSION = 10 };
    static const struct {
        const char *path;
        int         missions;
        bool        expansion;
    } lists[] = {
        {"SCENARIO/HUMAN/HUMAN%02d.MAP",  15, false},
        {"SCENARIO/ALIEN/ALIEN%02d.MAP",  15, false},
        {"SCENARIO/TEST/HTRAIN%d.MAP",     7, false},
        {"SCENARIO/TEST/ATRAIN%d.MAP",     7, false},
        {"SCENARIO/AEROGEN/AERO%02d.MAP",  8, true},
        {"SCENARIO/COUNCIL/COUN%02d.MAP",  8, true}
    };
    bool council = DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP");
    int  tested  = 0;
    for (size_t i = 0; i < sizeof(lists) / sizeof(*lists); ++i) {
        if (!council && lists[i].expansion) {
            continue;
        }
        for (int n = 1; n <= lists[i].missions; ++n) {
            char map[80];
            snprintf(map, sizeof(map), lists[i].path, n);
            for (int won = 0; won <= 1; ++won) {
                CHECK(load(map));
                G_EndLevel(won ? OUTCOME_VICTORY : OUTCOME_DEFEAT);
                CHECK(menuactive && !strcmp(currentmenu->items[RESULT_TITLE].text, won ? victory : defeat));
                press(NEXT_MISSION);
                if (won && n == lists[i].missions) {
                    CHECK(menuleave && !menuactive && !menumap);
                } else {
                    CHECK(menuactive && !menuleave && !menumap);
                    char expected[80];
                    snprintf(expected, sizeof(expected), lists[i].path, n + won);
                    press(TO_BATTLE);
                    if (menuactive || !menumap || strcmp(menumap, expected)) {
                        fprintf(stderr, "%s after %s expected %s, got %s\n", map, won ? "victory" : "defeat", expected, menumap ? menumap : "(none)");
                        return 1;
                    }
                }
            }
            ++tested;
        }
    }
    printf("PASS: %d debriefs checked for both replay and advance or campaign end\n", tested);
    return 0;
}

int main(void) {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    surface = SDL_CreateRGBSurfaceWithFormat(0, 640, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    CHECK(surface);
    V_AllocScreen(640, 480);
    model = rts_game_model_create();
    CHECK(model);
    CHECK(M_Init(&app, "data/DCOLONY"));

    /* read the on-disc encoding directly. Localized menu and story text
     * need not use the game's uppercase keyboard alphabet. */
    char  messages[22][128] = {{0}};
    char  factions[3][64]   = {{0}};
    char  titles[2][128]    = {{0}};
    char  line[512];
    FILE *file              = fopen("data/DCOLONY/INTRFACE/WINGAMEE", "r");
    CHECK(file);
    while (fgets(line, sizeof(line), file)) {
        int id, start;
        if (sscanf(line, "textmsg %d %n", &id, &start) == 1 && (unsigned)id < 22) {
            line[strcspn(line, "\r\n")] = 0;
            snprintf(messages[id], sizeof(messages[id]), "%.127s", line + start);
        }
    }
    fclose(file);
    CHECK(messages[20][0] && messages[21][0] && messages[1][0] && messages[2][0]);
    file = fopen("data/DCOLONY/GAMESTAT/HSCENE.TXT", "r");
    CHECK(file);
    for (int i = 0; i < 8; ++i) {
        CHECK(fgets(line, sizeof(line), file));
        if (i == 0 || i == 2 || i == 7) {
            size_t len = strcspn(line, "\r\n");
            while (len && (line[len - 1] == ' ' || line[len - 1] == '.')) {
                --len;
            }
            CHECK(len && len < sizeof(factions[0]));
            memcpy(factions[i == 0 ? 0 : i == 2 ? 1 : 2], line, len);
        }
    }
    while (fgets(line, sizeof(line), file)) {
        int number;
        if (sscanf(line, "human/human%d.scn", &number) == 1 && (number == 3 || number == 4)) {
            CHECK(fgets(titles[number - 3], sizeof(titles[0]), file));
            titles[number - 3][strcspn(titles[number - 3], "\r\n")] = 0;
        }
    }
    fclose(file);
    bool russian = strcmp(messages[20], "Victory") != 0;
    char money[32], kills[32], losses[32], player[32], win[32], lose[32];
    G_EncodeText(money,  sizeof(money),  russian ? "ДЕНЬГИ"    : "Money:");
    G_EncodeText(kills,  sizeof(kills),  russian ? "УБИТО"     : "Kills:");
    G_EncodeText(losses, sizeof(losses), russian ? "ПОТЕРИ"    : "Losses:");
    G_EncodeText(player, sizeof(player), russian ? "ИГРОК1"    : "Player1");
    G_EncodeText(win,    sizeof(win),    russian ? "ПОБЕДА"    : "Victory");
    G_EncodeText(lose,   sizeof(lose),   russian ? "ПОРАЖЕНИЕ" : "Defeat");
    CHECK(money[0] && kills[0] && losses[0] && titles[0][0] && titles[1][0]);

    /* HUMAN03 block 1: team 2's buildings gone, bail 0 1. */
    CHECK(load("SCENARIO/HUMAN/HUMAN03.MAP"));
    for (int tic = 0; tic < 30; ++tic) rts_game_model_tick(model, RTS_TICK_MS);
    CHECK(!menuactive && G_LevelOutcome() == OUTCOME_NONE);
    wipe(2, false);
    CHECK(G_LevelOutcome() == OUTCOME_VICTORY && menuactive && menuinlevel);
    CHECK(!strcmp(currentmenu->items[8].text, messages[20]));
    for (int i = 0; i < 3; ++i) {
        const char *row = currentmenu->items[i].text;
        CHECK(starts_with(row, factions[i]));
        CHECK(strstr(row, money) && strstr(row, kills) && strstr(row, losses));
    }
    CHECK(!strcmp(currentmenu->items[10].text, messages[2]) && !strcmp(currentmenu->items[9].text, messages[1]));
    CHECK(!currentmenu->items[12].visible && !currentmenu->items[36].visible);
    CHECK(!currentmenu->items[33].visible && currentmenu->items[34].visible); /* human commander */
    settle();
    screenshot("/private/tmp/dc-debrief-victory.bmp");
    rts_game_model_tick(model, RTS_TICK_MS);
    CHECK(G_LevelOutcome() == OUTCOME_VICTORY); /* shown once */
    press(10); /* NEXT MISSION: the next entry's briefing */
    CHECK(menuactive && !strcmp(currentmenu->items[6].text, titles[1]));
    press(2); /* To Battle */
    CHECK(!menuactive && menumap && !strcmp(menumap, "SCENARIO/HUMAN/HUMAN04.MAP"));

    /* HUMAN03 block 2: the player's buildings gone, bail 1 2. A defeat
     * replays the same mission; MENU leaves the level. */
    CHECK(load("SCENARIO/HUMAN/HUMAN03.MAP"));
    wipe(0, false);
    CHECK(G_LevelOutcome() == OUTCOME_DEFEAT && menuactive);
    CHECK(!strcmp(currentmenu->items[8].text, messages[21]));
    screenshot("/private/tmp/dc-debrief-defeat.bmp");
    press(10);
    CHECK(menuactive && !strcmp(currentmenu->items[6].text, titles[0]));
    press(2);
    CHECK(menumap && !strcmp(menumap, "SCENARIO/HUMAN/HUMAN03.MAP"));
    CHECK(load("SCENARIO/HUMAN/HUMAN03.MAP"));
    wipe(0, false);
    press(9);
    CHECK(menuleave && !menuactive && !menumap);

    /* DC.EXE has no screen after the last mission: the campaign ends at the
     * main menu. */
    CHECK(load("SCENARIO/HUMAN/HUMAN15.MAP"));
    G_EndLevel(OUTCOME_VICTORY);
    CHECK(menuactive && !strcmp(currentmenu->items[8].text, messages[20]));
    press(10);
    CHECK(menuleave && !menuactive && !menumap);

    CHECK(!career_progression());
    CHECK(!progression(messages[20], messages[21]));

    /* A skirmish has no bail actions: elimination decides it and MULTIWNE
     * lists each side. */
    dc_skirmish_t setup = {.quantity = 4, .flow = 4};
    for (int i = 0; i < 8; ++i)
        setup.players[i] = (dc_skirmish_player_t){.type = DC_PLAYER_NONE, .team = i};
    setup.players[0] = (dc_skirmish_player_t){.type = DC_PLAYER_HUMAN, .name = "Igor", .team = 0};
    setup.players[1] = (dc_skirmish_player_t){.type = DC_PLAYER_AI, .race = 1, .color = 1, .team = 1};
    for (int round = 0; round < 2; ++round) {
        DC_RequestSkirmish("SCENARIO/MPLAYER/D2PLAY01.MAP", &setup);
        CHECK(load("SCENARIO/MPLAYER/D2PLAY01.MAP") && DC_LevelSkirmish(&level));
        for (int tic = 0; tic < 30; ++tic) rts_game_model_tick(model, RTS_TICK_MS);
        CHECK(!menuactive);
        wipe(round ? 0 : 1, true);
        CHECK(G_LevelOutcome() == (round ? OUTCOME_DEFEAT : OUTCOME_VICTORY) && menuactive);
        CHECK(!strcmp(currentmenu->items[8].text, round ? lose : win));
        CHECK(starts_with(currentmenu->items[0].text, "Igor ") && strstr(currentmenu->items[0].text, money));
        CHECK(starts_with(currentmenu->items[1].text, player) && strstr(currentmenu->items[1].text, money));
        CHECK(!strcmp(currentmenu->items[9].text, messages[1]));
        screenshot(round ? "/private/tmp/dc-result-defeat.bmp" : "/private/tmp/dc-result-victory.bmp");
        press(9);
        CHECK(menuleave && !menuactive);
    }

    rts_game_model_destroy(model);
    M_Shutdown();
    V_FreeScreen();
    SDL_FreeSurface(surface);
    SDL_Quit();
    puts("PASS: campaign debrief victory/defeat, next mission, campaign end, skirmish results");
    return 0;
}
