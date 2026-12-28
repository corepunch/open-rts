#include "t_local.h"

#define CHECK(c) RTS_CHECK(c,"7th Legion menu",#c)

static menuitem_t *find_text(menu_t *menu,const char *text) {
    for(int i=0;menu&&i<menu->numitems;i++)
        if(menu->items[i].visible&&menu->items[i].text[0]&&!strcmp(menu->items[i].text,text))
            return &menu->items[i];
    return NULL;
}

static bool click_text(app_t *app,const char *text) {
    menuitem_t *item=find_text(currentmenu,text);
    if(!item||!item->enabled)return false;
    irect_t r=M_MenuItemRect(currentmenu,item);
    SDL_Event event={.type=SDL_MOUSEBUTTONDOWN};
    event.button.button=SDL_BUTTON_LEFT;event.button.x=r.x+r.w/2;event.button.y=r.y+r.h/2;
    M_Responder(app,&event,false);
    event.type=SDL_MOUSEBUTTONUP;M_Responder(app,&event,false);
    return true;
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_TIMER)==0);
    G_InitGame();
    P_InitThinkers();
    app_t app={.win={640,480},.running=true};
    CHECK(M_Init(&app,g_game_default_root));
    M_StartControlPanel(&app);
    menu_t *main=currentmenu;
    CHECK(menuactive&&main&&find_text(main,"START GAME")&&find_text(main,"SKIRMISH")&&
          find_text(main,"MULTIPLAYER")&&find_text(main,"QUIT GAME"));
    menuitem_t *start=find_text(main,"START GAME"),*skirmish=find_text(main,"SKIRMISH");
    menuitem_t *multiplayer=find_text(main,"MULTIPLAYER"),*quit=find_text(main,"QUIT GAME");
    CHECK(start->routine==M_MenuBeginLevel&&multiplayer->routine==M_MenuMultiplayer&&quit->routine==M_MenuQuitGame);
    CHECK(start<skirmish&&skirmish<multiplayer&&multiplayer<quit);
    irect_t panel=main->items[0].rect;
    for(menuitem_t *it=start;it<=quit;it++)
        CHECK(it->rect.x>=panel.x&&it->rect.y>=panel.y&&it->rect.x+it->rect.w<=panel.x+panel.w&&
              it->rect.y+it->rect.h<=panel.y+panel.h);
    for(menuitem_t *it=start;it<quit;it++)CHECK(it->rect.y+it->rect.h<=(it+1)->rect.y);

    /* A pause panel keeps Resume and Multiplayer while hiding Skirmish. */
    level.width=1;
    menu_t *pause=G_ControlPanel(&app,true);
    CHECK(find_text(pause,"RESUME GAME")&&!find_text(pause,"SKIRMISH")&&find_text(pause,"MULTIPLAYER"));
    level.width=0;
    main=G_ControlPanel(&app,false);
    M_SetupNextMenu(main);

    CHECK(click_text(&app,"SKIRMISH"));
    CHECK(currentmenu!=main&&find_text(currentmenu,"SKIRMISH SETUP")&&
          find_text(currentmenu,"START")&&find_text(currentmenu,"BACK"));
    currentmenu->escape(currentmenu);
    CHECK(currentmenu==main&&!menumap);

    /* Multiplayer remains reachable from the main menu and opens its LAN-capable screen. */
    CHECK(click_text(&app,"MULTIPLAYER"));
    CHECK(currentmenu!=main&&find_text(currentmenu,"Create Game")&&find_text(currentmenu,"Join Game"));
    currentmenu->escape(currentmenu);
    CHECK(currentmenu==main&&!menumap);

    CHECK(click_text(&app,"SKIRMISH"));
    menuitem_t *difficulty=NULL;
    for(int i=0;i<currentmenu->numitems;i++)
        if(currentmenu->items[i].kind==MI_DROPDOWN&&currentmenu->items[i].rows==2)
            difficulty=&currentmenu->items[i];
    CHECK(difficulty&&difficulty->row&& !strcmp(difficulty->row(difficulty,1),"Plus"));
    CHECK(difficulty->row_height>0 && difficulty->value==0);
    irect_t row=M_MenuItemRect(currentmenu,difficulty);
    SDL_Event event={.type=SDL_MOUSEBUTTONDOWN};
    event.button.button=SDL_BUTTON_LEFT;
    event.button.x=row.x+row.w/2;
    event.button.y=row.y+row.h/2;
    M_Responder(&app,&event,false);
    event.type=SDL_MOUSEBUTTONUP;
    M_Responder(&app,&event,false);
    CHECK(currentmenu->dropdown==difficulty);
    event.type=SDL_MOUSEBUTTONDOWN;
    event.button.y=row.y+row.h+difficulty->row_height+difficulty->row_height/2;
    M_Responder(&app,&event,false);
    event.type=SDL_MOUSEBUTTONUP;
    M_Responder(&app,&event,false);
    CHECK(!currentmenu->dropdown&&difficulty->value==1);
    CHECK(click_text(&app,"START"));
    CHECK(!menuactive&&menumap&&!strcmp(menumap,g_game_default_map));
    char path[256];
    snprintf(path,sizeof(path),"%s/%s",g_game_default_root,menumap);
    menumap=NULL;
    CHECK(G_DoLoadLevel(path,&level)&&P_LoadThings(path)>0);
    CHECK(G_AiInterface()->player_level(&level,0)==AI_LEVEL_NONE);
    CHECK(G_AiInterface()->player_level(&level,1)==AI_LEVEL_PLUS);
    CHECK(P_ScaleIncome(&level,1,25)==50);
    P_FreeLevel(&level);
    P_InitThinkers();
    CHECK(G_DoLoadLevel(path,&level)&&P_LoadThings(path)>0);
    CHECK(G_AiInterface()->player_level(&level,1)==AI_LEVEL_NORMAL);
    P_FreeLevel(&level);

    M_Shutdown();
    SDL_Quit();
    puts("PASS: 7th Legion main menu, skirmish setup, pause visibility and multiplayer entry");
    return 0;
}
