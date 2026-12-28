#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "engine.h"
#include "dark-colony.h"
#include "t_local.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)

static void key(app_t *app, SDL_Keycode code, bool inlevel) {
    SDL_Event event = {.key = {.type = SDL_KEYDOWN, .keysym.sym = code}};
    CHECK(M_Responder(app, &event, inlevel));
    CHECK(app->running);
}

static void mouse_button(app_t *app, uint32_t type, int x, int y) {
    SDL_Event event = {.type = type};
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = x;
    event.button.y = y;
    bool taken = M_Responder(app, &event, false);
    CHECK(taken == (type == SDL_MOUSEBUTTONDOWN || menuactive));
    CHECK(app->running);
}

static void click(app_t *app, int x, int y) {
    mouse_button(app, SDL_MOUSEBUTTONDOWN, x, y);
    mouse_button(app, SDL_MOUSEBUTTONUP, x, y);
}

static void text_input(app_t *app, const char *value) {
    SDL_Event event = {.type = SDL_TEXTINPUT};
    snprintf(event.text.text, sizeof(event.text.text), "%s", value);
    CHECK(M_Responder(app, &event, false));
}

static uint64_t region_sum(const SDL_Surface *surface, irect_t rect) {
    uint64_t sum = 0;
    for (int y = rect.y; y < rect.y + rect.h; ++y) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)surface->pixels + y * surface->pitch);
        for (int x = rect.x; x < rect.x + rect.w; ++x) sum += (row[x] & 0x00ffffffu) * (uint64_t)(x + y * 640 + 1);
    }
    return sum;
}

static void render(app_t *app, SDL_Surface *surface) {
    V_AllocScreen(640, 480);
    V_BeginFrame(0xff000000u);
    M_Drawer(app);
    V_ReadPixels(surface->pixels, surface->pitch);
}

static void screenshot(app_t *app, SDL_Surface *surface, const char *name) {
    render(app, surface);
    CHECK(SDL_SaveBMP(surface, name) == 0);
}

static void check_globe(const SDL_Surface *surface) {
    spritesheet_t globe = {0}, background = {0};
    CHECK(DC_LoadSpriteImage("data/DCOLONY/INTRFACE/BLEW.SPR", &globe));
    CHECK(W_LoadGIFTexture("data/DCOLONY/INTRFACE/NET.GIF", &background));
    CHECK(globe.numimages == 61);
    bool matched = false;
    for (int frame = 1; frame < globe.numimages && !matched; ++frame) {
        const spritecell_t *cell = &globe.cells[frame];
        int compared = 0;
        bool same = true;
        for (int y = 0; y < cell->rect.h && same; ++y) {
            const uint32_t *row = (const uint32_t *)((const uint8_t *)surface->pixels +
                (24 + cell->displacement.y + y) * surface->pitch);
            for (int x = 0; x < cell->rect.w; ++x) {
                uint8_t index = globe.images[frame].indices[y * cell->rect.w + x];
                if (!index) continue;
                if (row[336 + cell->displacement.x + x] != background.source_palette[index]) {
                    same = false;
                    break;
                }
                ++compared;
            }
        }
        matched = same && compared > 1000;
    }
    CHECK(matched); /* Native position, cell loop and screen palette. */
    R_FreeSprite(&globe);
    R_FreeSprite(&background);
}

static void check_session_name(void) {
    fflush(NULL);
    pid_t browser = fork();
    CHECK(browser >= 0);
    if (!browser) {
        I_ShutdownNetwork();
        CHECK(I_OpenNetBrowser("dark-colony"));
        I_QueryNetGames("127.0.0.1");
        int count;
        const netgame_t *games;
        uint64_t deadline = SDL_GetTicks64() + 3000;
        do { games = I_NetGames(&count); SDL_Delay(1); } while (!count && SDL_GetTicks64() < deadline);
        CHECK(count == 1);
        char path[1024], line[128], title[128];
        M_PathJoin(path, sizeof(path), "data/DCOLONY", games[0].map);
        strcpy(strrchr(path, '.'), ".SCN");
        FILE *file = fopen(path, "r");
        CHECK(file && fgets(line, sizeof(line), file) && fgets(line, sizeof(line), file) &&
              fgets(title, sizeof(title), file));
        fclose(file);
        title[strcspn(title, "\r\n")] = '\0';
        title[sizeof(games[0].name) - 1] = '\0';
        CHECK(!strcmp(games[0].name, title));
        I_ShutdownNetwork();
        _exit(0);
    }
    int status;
    pid_t result;
    do { M_Ticker(); SDL_Delay(1); result = waitpid(browser, &status, WNOHANG); } while (!result);
    CHECK(result == browser && WIFEXITED(status) && !WEXITSTATUS(status));
}

static void join_lan_menu(app_t *app, SDL_Surface *surface) {
    int ready[2], done[2];
    CHECK(pipe(ready) == 0 && pipe(done) == 0);
    fflush(NULL);
    pid_t host = fork();
    CHECK(host >= 0);
    if (!host) {
        close(ready[0]); close(done[1]);
        CHECK(fcntl(done[0], F_SETFL, O_NONBLOCK) == 0);
        CHECK(I_HostNetGame("dark-colony", "Menu LAN test", "SCENARIO/MPLAYER/D2PLAY01.MAP", 2));
        I_SetNetName("SERVER");
        /* Lobby setup: eight seats, eight option bytes, then eight ready flags.
         * Human host, alien joiner. Ready lives at offset 48. */
        uint8_t setup[56] = {0};
        for (int i = 0; i < 8; ++i) {
            setup[i * 4] = i == 1;
            setup[i * 4 + 1] = i < 2 ? DC_PLAYER_HUMAN : DC_PLAYER_NONE;
            setup[i * 4 + 2] = setup[i * 4 + 3] = (uint8_t)i;
        }
        setup[34] = 1; setup[36] = setup[37] = 4;
        CHECK(I_SetNetSetup(setup, sizeof(setup)));
        CHECK(write(ready[1], "R", 1) == 1);
        char map[512], byte;
        uint64_t deadline = SDL_GetTicks64() + 10000;
        bool finished = false;
        while (SDL_GetTicks64() < deadline) {
            int status = I_PollNetGame(map, sizeof(map));
            CHECK(status >= 0);
            /* The joiner chats, picks the human race and readies; the host starts.
             * A choice is race, type, colour, team, then ready. */
            uint8_t choice[5];
            if (!status && I_NetPlayerCount() == 2 && I_NetChoice(1, choice, 5) == 5 &&
                choice[0] == 0 && choice[4] == 1) {
                CHECK(!strcmp(I_NetPlayerName(1), "GUEST"));
                CHECK(I_NetChatCount() == 1 && !strcmp(I_NetChatLine(1), "GUEST: GG"));
                setup[4] = choice[0];
                setup[48] = setup[49] = 1;
                CHECK(I_SetNetSetup(setup, sizeof(setup)) && I_LaunchNetGame());
            }
            if (read(done[0], &byte, 1) == 1) { finished = true; break; }
            SDL_Delay(1);
        }
        CHECK(finished && !strcmp(map, "SCENARIO/MPLAYER/D2PLAY01.MAP"));
        I_ShutdownNetwork();
        _exit(0);
    }
    close(ready[1]); close(done[0]);
    char byte;
    CHECK(read(ready[0], &byte, 1) == 1);
    click(app, 400, 325);
    click(app, 120, 150);
    SDL_Event name = {.text = {.type = SDL_TEXTINPUT, .text = "GUEST"}};
    CHECK(M_Responder(app, &name, false));
    click(app, 530, 420);
    I_QueryNetGames("127.0.0.1");
    int count;
    uint64_t deadline = SDL_GetTicks64() + 3000;
    do { M_Ticker(); I_NetGames(&count); SDL_Delay(1); } while (!count && SDL_GetTicks64() < deadline);
    CHECK(count > 0);
    click(app, 150, 110);
    screenshot(app, surface, "/private/tmp/dc-menu-lan-found.bmp");
    click(app, 440, 460);
    CHECK(menuactive && I_NetJoining());
    /* As in DC.EXE, the joiner enters the host's lobby rather than the game. */
    deadline = SDL_GetTicks64() + 3000;
    do { M_Ticker(); SDL_Delay(1); } while (!I_NetLobby() && SDL_GetTicks64() < deadline);
    for (int i = 0; i < 70; ++i) { SDL_Delay(17); M_Ticker(); }
    CHECK(menuactive && !menumap && I_NetLobby() && doomcom->consoleplayer == 1);
    CHECK(!strcmp(I_NetPlayerName(0), "SERVER") && !strcmp(I_NetPlayerName(1), "GUEST"));
    screenshot(app, surface, "/private/tmp/dc-menu-lan-lobby.bmp");
    click(app, 215, 30); /* The host's race gadget is not the joiner's. */
    for (int i = 0; i < 30; ++i) { SDL_Delay(5); M_Ticker(); }
    CHECK(menuactive && !menumap);
    click(app, 215, 50); /* Own race gadget: alien -> human. */
    click(app, 100, 458); /* Chat input line. */
    SDL_Event text = {.type = SDL_TEXTINPUT};
    strcpy(text.text.text, "GG");
    CHECK(M_Responder(app, &text, false));
    key(app, SDLK_RETURN, false);
    deadline = SDL_GetTicks64() + 3000;
    do { M_Ticker(); SDL_Delay(1); } while (I_NetChatCount() < 1 && SDL_GetTicks64() < deadline);
    CHECK(I_NetChatCount() == 1 && !strcmp(I_NetChatLine(1), "GUEST: GG"));
    screenshot(app, surface, "/private/tmp/dc-menu-lan-chat.bmp");
    CHECK(menuactive && !menumap); /* Not ready yet: the host waits. */
    click(app, 575, 465); /* READY. */
    deadline = SDL_GetTicks64() + 3000;
    do { M_Ticker(); SDL_Delay(1); } while (menuactive && SDL_GetTicks64() < deadline);
    CHECK(!menuactive && menumap && !strcmp(menumap, "SCENARIO/MPLAYER/D2PLAY01.MAP"));
    CHECK(doomcom->consoleplayer == 1 && doomcom->numplayers == 2 && I_NetMenuSession());
    dc_skirmish_t shared;
    CHECK(DC_TakeSkirmish(menumap, &shared) && shared.players[0].race == 0 && shared.players[1].race == 0);
    CHECK(!strcmp(shared.players[0].name, "SERVER") && !strcmp(shared.players[1].name, "GUEST"));
    char map[512] = "";
    CHECK(I_StartNetGame("dark-colony", map, sizeof(map)) && !I_NetMenuSession());
    CHECK(write(done[1], "Q", 1) == 1);
    int status;
    CHECK(waitpid(host, &status, 0) == host && WIFEXITED(status) && !WEXITSTATUS(status));
    close(ready[0]); close(done[1]);
    D_QuitNetGame();
    menumap = NULL;
    M_StartControlPanel(app);
}

int main(int argc, char **argv) {
    bool quick = argc == 2 && !strcmp(argv[1], "--quick");
    CHECK(argc == 1 || quick);
    CHECK(rts_test_net_port());
    char directory[] = "/private/tmp/open-rts-native-menu-XXXXXX";
    CHECK(mkdtemp(directory));
    CHECK(SDL_setenv("OPEN_RTS_USER_DIR", directory, 1) == 0);
    CHECK(SDL_setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 640, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    CHECK(surface);
    app_t app = {.win = {640, 480}, .running = true};
    V_AllocScreen(640, 480);
    G_InitGame();
    CHECK(M_Init(&app, "data/DCOLONY"));
    CHECK(!menuactive && !menumap && !level.mission);
    M_StartControlPanel(&app);
    CHECK(menuactive);
    if (!quick) {
        /* INTROE's banim plays LARGEBUTTON over each button in turn (0x425214):
         * a gadget starts when the previous one reaches its third frame, each
         * lasts 28 ticks, and the DCSS logo only starts once all eight are done. */
        const irect_t first_button = {138, 314, 179, 25}, last_button = {318, 392, 179, 25};
        const irect_t logo_rect = {130, 0, 378, 123};
        screenshot(&app, surface, "/private/tmp/dc-menu-main-entrance.bmp");
        uint64_t first_at_start = region_sum(surface, first_button);
        uint64_t last_at_start = region_sum(surface, last_button);
        for (int i = 0; i < 35; ++i) { SDL_Delay(17); M_Ticker(); }
        screenshot(&app, surface, "/private/tmp/dc-menu-main-midway.bmp");
        uint64_t first_midway = region_sum(surface, first_button);
        uint64_t last_midway = region_sum(surface, last_button);
        uint64_t logo_midway = region_sum(surface, logo_rect);
        for (int i = 0; i < 95; ++i) { SDL_Delay(17); M_Ticker(); }
        screenshot(&app, surface, "/private/tmp/dc-menu-main.bmp");
        CHECK(first_at_start != region_sum(surface, first_button));
        CHECK(first_midway == region_sum(surface, first_button));
        CHECK(last_at_start != region_sum(surface, last_button));
        CHECK(last_midway != region_sum(surface, last_button) && last_midway != last_at_start);
        CHECK(logo_midway != region_sum(surface, logo_rect));
        /* Catch the tempting world-ticker reset-to-zero rule: the native menu
         * must retain DCSS's terminal logo pose after the entrance finishes. */
        spritesheet_t logo = {0};
        uint32_t palette[256];
        CHECK(load_dark_colony_sprite("data/DCOLONY/SPRITES/DCSS.SPR", &logo, palette));
        spritesheet_t menu_background = {0};
        CHECK(W_LoadGIFTexture("data/DCOLONY/INTRFACE/INTRO.GIF", &menu_background));
        int compared = 0;
        const spritecell_t *cell = &logo.cells[28];
        for (int y = 0; y < cell->rect.h; ++y) {
            const uint32_t *row = (const uint32_t *)((const uint8_t *)surface->pixels +
                (y + cell->displacement.y) * surface->pitch);
            for (int x = 0; x < cell->rect.w; ++x) {
                uint8_t index = logo.images[28].indices[y * cell->rect.w + x];
                if ((logo.source_palette[index] >> 24) != 255) continue;
                CHECK(row[130 + x + cell->displacement.x] == menu_background.source_palette[index]);
                ++compared;
            }
        }
        CHECK(compared > 0);
        R_FreeSprite(&logo);
        R_FreeSprite(&menu_background);
    }
    key(&app, SDLK_ESCAPE, false);
    CHECK(menuactive); /* No level to resume on the title screen. */
    for (int race = 0; race < 2; ++race) {
        key(&app, SDLK_RETURN, false); /* New Campaign. */
        click(&app, race ? 390 : 230, 35);
        mouse_button(&app, SDL_MOUSEBUTTONDOWN, 220, 312);
        if (race) mouse_button(&app, SDL_MOUSEBUTTONUP, 220, 312);
        CHECK(menuactive && !menumap && currentmenu->items[5].kind == MI_TEXTFIELD);
        text_input(&app, "COMMANDER");
        CHECK(strstr(currentmenu->items[5].text, "COMMANDER"));
        screenshot(&app, surface, race ? "/private/tmp/dc-menu-gray.bmp" : "/private/tmp/dc-menu-human.bmp");
        if (race) click(&app, 470, 360);
        else {
            /* Enter confirms even when the mouse is still down in the name field. */
            key(&app, SDLK_RETURN, false);
            CHECK(!currentmenu->held && currentmenu->items[5].kind == MI_BUTTON);
            mouse_button(&app, SDL_MOUSEBUTTONUP, 220, 312);
        }
        CHECK(menuactive && !menumap && !level.mission);
        screenshot(&app, surface, "/private/tmp/dc-menu-story.bmp");
        click(&app, 580, 460); /* Next: mission briefing. */
        screenshot(&app, surface, "/private/tmp/dc-menu-briefing.bmp");
        click(&app, 310, 460);
        CHECK(currentmenu->items[37].kind == MI_SCROLLBAR);
        bool fargus = !strcmp(currentmenu->items[17].text, "Gbjyth");
        CHECK(fargus || !strcasecmp(currentmenu->items[17].text, "Trooper"));
        click(&app, 513, 400);
        CHECK(!strcasecmp(currentmenu->items[17].text, fargus ? "T\206br" : "Gray"));
        click(&app, 610, 225);
        CHECK(!strcasecmp(currentmenu->items[17].text, fargus ? "Rhjn" : "Atril"));
        click(&app, 512, 360);
        CHECK(!strcasecmp(currentmenu->items[17].text, fargus ? "Uk\211rfkj" : "Tektaara"));
        if (!quick && !race) {
            for (int section = 0; section < 3; ++section) {
                int button = section == 0 ? 1 : section == 1 ? 2 : 11;
                menuitem_t *item = &currentmenu->items[button];
                item->routine(currentmenu, item, MA_ACTIVATE);
                char first[128];
                snprintf(first, sizeof(first), "%.127s", currentmenu->items[17].text);
                for (int i = 0; i < (section == 2 ? 5 : 10); ++i) {
                    char previous[128];
                    snprintf(previous, sizeof(previous), "%.127s", currentmenu->items[17].text);
                    click(&app, 610, 225);
                    CHECK(currentmenu->items[17].text[0] && strcmp(previous, currentmenu->items[17].text));
                }
                CHECK(!strcmp(first, currentmenu->items[17].text));
            }
        }
        screenshot(&app, surface, "/private/tmp/dc-menu-encyclopedia.bmp");
        click(&app, 355, 458);
        click(&app, 450, 460); /* To Battle. */
        CHECK(!menuactive && menumap);
        CHECK(!strcmp(menumap, race ? "SCENARIO/ALIEN/ALIEN01.MAP" : "SCENARIO/HUMAN/HUMAN01.MAP"));
        CHECK(!level.mission); /* Loading belongs to the driver, not menu input. */
        menumap = NULL;
        M_StartControlPanel(&app);
    }
    key(&app, SDLK_DOWN, false);
    key(&app, SDLK_RETURN, false); /* Training. */
    click(&app, 390, 35); /* Gray. */
    click(&app, 220, 312); /* Focus the training leader field, not its submit button. */
    CHECK(menuactive && !menumap && currentmenu->items[5].kind == MI_TEXTFIELD);
    /* The campaign leader's name carries over into training. */
    for (size_t n = strlen(currentmenu->items[5].text); n; --n)
        key(&app, SDLK_BACKSPACE, false);
    text_input(&app, "CADET");
    CHECK(!strcmp(currentmenu->items[5].text, "CADET"));
    key(&app, SDLK_RETURN, false); /* Training field submits through button 2. */
    CHECK(menuactive && !menumap && currentmenu->items[2].kind == MI_BUTTON);
    click(&app, 450, 460);
    CHECK(!menuactive && menumap && !strcmp(menumap, "SCENARIO/TEST/ATRAIN1.MAP"));
    menumap = NULL;
    M_StartControlPanel(&app);
    if (quick) {
        M_Shutdown();
        V_FreeScreen();
        SDL_FreeSurface(surface);
        SDL_Quit();
        puts("Menu quick OK: native title, campaigns, training");
        return 0;
    }
    click(&app, 400, 325); /* Multi Player War. */
    for (int i = 0; i < 70; ++i) { SDL_Delay(17); M_Ticker(); }
    screenshot(&app, surface, "/private/tmp/dc-menu-network.bmp");
    check_globe(surface);
    uint64_t globe_before = region_sum(surface, (irect_t){336, 24, 250, 250});
    const irect_t gadgets[] = {{160,296,152,168}, {344,336,104,136}, {248,48,64,158},
                             {472,4,108,8}, {360,283,232,40}};
    uint64_t gadget_before[5];
    for (int i = 0; i < 5; ++i) gadget_before[i] = region_sum(surface, gadgets[i]);
    bool changed[5] = {0};
    for (int tick = 0; tick < 20; ++tick) {
        SDL_Delay(17); M_Ticker();
        render(&app, surface);
        for (int i = 0; i < 5; ++i) changed[i] |= gadget_before[i] != region_sum(surface, gadgets[i]);
    }
    screenshot(&app, surface, "/private/tmp/dc-menu-network-animated.bmp");
    check_globe(surface);
    CHECK(globe_before != region_sum(surface, (irect_t){336, 24, 250, 250}));
    for (int i = 0; i < 5; ++i) CHECK(changed[i]);
    CHECK(menuactive && !netgame);
    click(&app, 530, 390); /* Act as Server. */
    CHECK(!netgame && I_NetPlayerCount() == 1);
    /* Opens map/slot selection directly; the next clicks require MULTIE. */
    screenshot(&app, surface, "/private/tmp/dc-menu-lan-setup.bmp");
    click(&app, 110, 65); /* Three LAN slots. */
    click(&app, 110, 84); /* Four LAN slots. */
    click(&app, 150, 205); /* Select a map with enough slots. */
    click(&app, 570, 465); /* Create and advertise. */
    CHECK(menuactive && netgame && doomcom->numplayers == 4 && !menumap);
    CHECK(I_NetPlayerCount() == 1 && !I_NetPlayerName(1)[0]);
    check_session_name();
    M_Ticker();
    screenshot(&app, surface, "/private/tmp/dc-menu-lan-wait.bmp");
    key(&app, SDLK_ESCAPE, false);
    CHECK(menuactive && !netgame && !menumap);
    click(&app, 530, 390);
    click(&app, 110, 65);
    click(&app, 110, 65);
    click(&app, 110, 84);
    click(&app, 110, 84);
    click(&app, 150, 205);
    click(&app, 570, 465);
    CHECK(netgame && doomcom->numplayers == 2);
    CHECK(M_NetSeat(2)->type == DC_PLAYER_AI && M_NetSeat(3)->type == DC_PLAYER_AI_PLUS);
    key(&app, SDLK_ESCAPE, false);
    click(&app, 530, 390);
    for (int i = 2; i < 8; ++i) {
        click(&app, 110, 27 + 19 * i);
    }
    click(&app, 150, 205);
    click(&app, 570, 465);
    CHECK(netgame && doomcom->numplayers == 8);
    key(&app, SDLK_ESCAPE, false);
    click(&app, 530, 420); /* Browse LAN. */
    M_Ticker();
    screenshot(&app, surface, "/private/tmp/dc-menu-lan-browser.bmp");
    click(&app, 250, 460); /* Direct address. */
    screenshot(&app, surface, "/private/tmp/dc-menu-lan-address.bmp");
    key(&app, SDLK_RETURN, false); /* Join localhost asynchronously. */
    CHECK(menuactive && netgame && I_NetJoining() && !menumap);
    M_Ticker();
    key(&app, SDLK_ESCAPE, false);
    CHECK(menuactive && !netgame && !menumap);
    key(&app, SDLK_ESCAPE, false);
    join_lan_menu(&app, surface);
    /* The post-load error path must also reset the transport and native page. */
    CHECK(I_HostNetGame("dark-colony", "Failed match", "SCENARIO/MPLAYER/J2PLAY01.MAP", 2));
    netactive = true;
    netbuffer = &doomcom->data;
    menumap = "SCENARIO/MPLAYER/J2PLAY01.MAP";
    snprintf(neterror, sizeof(neterror), "Game speed mismatch: yours is 100%%, player 2 uses 150%%. Use the same --speed on every player.");
    D_NetGameError(&app);
    CHECK(app.running && menuactive && !menumap && !neterror[0]);
    CHECK(!netgame && !netactive && !netready && !consoleplayer && !I_NetMenuSession());
    CHECK(doomcom->numplayers == 1 && doomcom->numnodes == 1 && doomcom->ticdup == 1);
    screenshot(&app, surface, "/private/tmp/dc-menu-network-error.bmp");
    key(&app, SDLK_RETURN, false); /* Dismiss; do not activate New Campaign. */
    CHECK(menuactive && !menumap);
    CHECK(I_HostNetGame("dark-colony", "Failed lobby", "SCENARIO/MPLAYER/J2PLAY01.MAP", 2));
    CHECK(!netactive);
    snprintf(neterror, sizeof(neterror), "Network startup cancelled");
    D_NetGameError(&app);
    CHECK(app.running && menuactive && !netgame && !netactive && !I_NetMenuSession() && !neterror[0]);
    key(&app, SDLK_ESCAPE, false);
    CHECK(menuactive && !menumap);
    click(&app, 400, 350); /* Single Player War. */
    for (int i = 0; i < 70; ++i) { SDL_Delay(17); M_Ticker(); }
    screenshot(&app, surface, "/private/tmp/dc-menu-skirmish.bmp");
    CHECK(menuactive && !menumap);
    for (int i = 2; i < 8; ++i) click(&app, 110, 25 + i * 19);
    SDL_Event drag = {.type = SDL_MOUSEBUTTONDOWN};
    drag.button.button = SDL_BUTTON_LEFT;
    drag.button.x = 600;
    drag.button.y = 285;
    CHECK(M_Responder(&app, &drag, false));
    drag.type = SDL_MOUSEMOTION;
    drag.motion.x = 600;
    drag.motion.y = 180; /* Capture continues outside the scrollbar. */
    CHECK(M_Responder(&app, &drag, false));
    drag.type = SDL_MOUSEBUTTONUP;
    drag.button.button = SDL_BUTTON_LEFT;
    CHECK(M_Responder(&app, &drag, false));
    /* Eight active players filter the catalog to eight-player maps. */
    click(&app, 150, 205); /* Armageddon. */
    for (int i = 0; i < 25; ++i) {
        click(&app, 610, 405);
        click(&app, 610, 423);
        click(&app, 610, 441);
    }
    click(&app, 215, 25); /* Gray local player. */
    screenshot(&app, surface, "/private/tmp/dc-menu-skirmish-eight.bmp");
    /* Native fixed-width spacing preserves the catalog's padded columns. */
    bitmapfont_t font = {0};
    CHECK(DC_LoadFont("data/DCOLONY", "INTRFACE/MFONTO5.SPR", &font));
    CHECK(HU_TextWidth(&font, "A A", 1) == 24);
    /* Translation to palette index zero must produce opaque black glyphs
     * against the cyan selection, rather than making the letters disappear. */
    const spritecell_t *glyph = &font.sprite.cells['A' - 31];
    int ink = 0;
    for (int y = 0; y < glyph->rect.h; ++y)
        for (int x = 0; x < glyph->rect.w; ++x) {
            if (!font.sprite.images['A' - 31].indices[y * glyph->rect.w + x]) continue;
            const uint32_t *row = (const uint32_t *)((const uint8_t *)surface->pixels +
                (200 + y + glyph->displacement.y) * surface->pitch);
            CHECK(row[29 + x + glyph->displacement.x] == 0xff000000u);
            ++ink;
        }
    CHECK(ink > 0);
    HU_FreeFont(&font);
    /* Hovering another control must not hide player-name control zero. */
    int name_pixels = 0;
    for (int y = 21; y < 34; ++y) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)surface->pixels + y * surface->pitch);
        for (int x = 247; x < 303; ++x) name_pixels += (row[x] & 0x00ffffffu) != 0;
    }
    CHECK(name_pixels > 0);
    click(&app, 570, 465);
    CHECK(!menuactive && menumap);
    CHECK(!strcmp(menumap, "SCENARIO/MPLAYER/D8PLAY01.MAP"));
    dc_skirmish_t setup;
    CHECK(DC_TakeSkirmish(menumap, &setup));
    CHECK(setup.quantity == 20 && setup.flow == 20 && setup.rank == 3);
    CHECK(setup.players[0].race == 1 && setup.players[0].type == DC_PLAYER_HUMAN);
    for (int i = 1; i < 8; ++i) CHECK(setup.players[i].type == DC_PLAYER_AI);
    CHECK(!DC_TakeSkirmish(menumap, &setup));
    menumap = NULL;
    M_StartControlPanel(&app);
    key(&app, SDLK_ESCAPE, true);
    CHECK(!menuactive);
    DC_OpenQuitDialog(&app);
    CHECK(menuactive);
    screenshot(&app, surface, "/private/tmp/dc-menu-quit.bmp");
    click(&app, 360, 284); /* LQCE 57: continue. */
    CHECK(!menuactive && app.running);
    DC_OpenQuitDialog(&app);
    key(&app, SDLK_ESCAPE, true);
    CHECK(!menuactive);
    SDL_Event repeat = {.type = SDL_KEYDOWN};
    repeat.key.keysym.sym = SDLK_ESCAPE;
    repeat.key.repeat = 1;
    CHECK(M_Responder(&app, &repeat, true));
    CHECK(!menuactive && app.running);
    app.dragging_select = true;
    key(&app, SDLK_ESCAPE, true);
    CHECK(menuactive && !app.dragging_select);
    key(&app, SDLK_ESCAPE, true);
    /* LOPTE: arrows 40/41 speed, 42/43 sound; 56 stores, 55 and Escape cancel. */
    DC_OpenOptionsDialog(&app);
    CHECK(menuactive);
    screenshot(&app, surface, "/private/tmp/dc-menu-options.bmp");
    click(&app, 375, 199);
    click(&app, 375, 199);
    click(&app, 279, 231);
    CHECK(snd_volume == 90 && game_speed == 100); /* Volume previews, speed waits. */
    click(&app, 336, 348);
    CHECK(!menuactive && game_speed == 120 && snd_volume == 90);
    DC_OpenOptionsDialog(&app);
    for (int i = 0; i < 12; ++i) click(&app, 279, 231);
    for (int i = 0; i < 25; ++i) click(&app, 279, 199);
    CHECK(snd_volume == 0 && game_speed == 120);
    click(&app, 376, 348);
    CHECK(!menuactive && snd_volume == 90 && game_speed == 120);
    DC_OpenOptionsDialog(&app);
    click(&app, 375, 231);
    key(&app, SDLK_ESCAPE, true);
    CHECK(!menuactive && snd_volume == 90);
    netgame = true;
    consoleplayer = 1;
    DC_OpenOptionsDialog(&app);
    click(&app, 279, 199);
    click(&app, 375, 231);
    click(&app, 336, 348);
    CHECK(game_speed == 120 && snd_volume == 100); /* Clients leave speed to the host. */
    netgame = false;
    consoleplayer = 0;
    D_SetGameSpeed(100);
    DC_OpenQuitDialog(&app);
    SDL_Event confirm = {.type = SDL_MOUSEBUTTONDOWN};
    confirm.button.button = SDL_BUTTON_LEFT;
    confirm.button.x = 360;
    confirm.button.y = 236;
    CHECK(M_Responder(&app, &confirm, true));
    CHECK(!menuactive && !app.running);
    app.running = true;
    M_StartControlPanel(&app);
    SDL_Event quit = {.type = SDL_QUIT};
    CHECK(M_Responder(&app, &quit, true));
    CHECK(!app.running);
    M_Shutdown();
    V_FreeScreen();
    SDL_FreeSurface(surface);
    SDL_Quit();
    puts("Menu OK: native screens, campaigns, training, LAN create/browse/direct join/cancel, eight-player skirmish, resume, options, quit");
    return 0;
}
