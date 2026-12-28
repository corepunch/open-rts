#include "engine.h"
#include "kknd.h"
#include "info.h"
#include "t_local.h"

#define CHECK(c) RTS_CHECK(c, "KKnD skirmish", #c)

static int start(int map, int race, int difficulty) {
    char path[128];
    snprintf(path, sizeof(path), "data/KKND/LEVELS/640/MLTI_%02d.LVL", map);
    P_InitThinkers();
    M_CommitSkirmish(path + strlen("data/KKND/"), !race, race, difficulty);
    CHECK(G_DoLoadLevel(path, &level));
    snprintf(level.map_path, sizeof(level.map_path), "%s", path);
    CHECK(P_LoadThings(path) == 12 && P_InitSight());
    menumap = NULL;
    CHECK(!M_TakeSkirmish(path, &level, NULL));
    const AiGameInterface *game = G_AiInterface();
    CHECK(game->player_level(&level, 0) == AI_LEVEL_NONE);
    CHECK(game->player_level(&level, 1) == difficulty);
    CHECK(P_ScaleIncome(&level, 0, 100) == 100);
    CHECK(P_ScaleIncome(&level, 1, 100) == (difficulty == AI_LEVEL_PLUS ? 200 : 100));
    mobj_t *wagons[2] = {0};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *u = (mobj_t *)th;
        if (u->type_id == MT_SURV_MOBILE_OUTPOST || u->type_id == MT_MUTE_CLANHALL_WAGON) {
            CHECK(u->owner < 2 && !wagons[u->owner]);
            wagons[u->owner] = u;
        }
    }
    for (int p = 0; p < 2; ++p) {
        int faction = p ? race : !race;
        CHECK(wagons[p] && wagons[p]->type_id == (faction ? MT_MUTE_CLANHALL_WAGON : MT_SURV_MOBILE_OUTPOST));
        const StaticProductDefinition *deploy = G_ModelProductByUIId(NULL, faction ? 58 : 57);
        CHECK(deploy);
        CHECK(G_ModelProducerHasTech(wagons[p], deploy));
    }
    if (map == 1) {
        static AiContext ai;
        P_AiInit(&ai);
        P_AiAttachGame(&ai, game);
        for (int tick = 0; tick < RTS_TICRATE && wagons[1]->info->deploy.type; ++tick) {
            P_Ticker();
            mobjlist_t units = P_ListMobjs();
            P_AiTick(&ai, &level, units.items, units.count, gameinfo, RTS_TICK_MS);
            P_FreeMobjList(&units);
            G_ProductionTicker(RTS_TICK_MS);
        }
        CHECK(wagons[1]->type_id == (race ? MT_MUTE_CLANHALL : MT_SURV_OUTPOST));
        CHECK(wagons[0]->info->deploy.type && ai.teams[1].level == difficulty);
        static app_t app;
        static hudtext_t hud;
        void *bytes = NULL;
        size_t length = 0;
        uint32_t hash = G_Consistency();
        CHECK(G_SaveGameBlob(&bytes, &length, "skirmish", &app, &ai, &hud));
        level.income_scale[1] = difficulty == AI_LEVEL_PLUS ? 0 : AI_PLUS_INCOME;
        CHECK(G_Consistency() != hash);
        bool loaded = G_LoadGameBlob(bytes, length, &app, &ai, &hud);
        free(bytes);
        CHECK(loaded && G_Consistency() == hash && game->player_level(&level, 1) == difficulty);
    }
    P_FreeLevel(&level);
    return 0;
}

static menuitem_t *button(menu_t *menu, const char *name) {
    for (int i = 0; i < menu->numitems; ++i)
        if (menu->items[i].visible && !strcmp(menu->items[i].text, name)) return &menu->items[i];
    return NULL;
}

static int lobby(void) {
    app_t app = {.win = {640,480}, .running = true};
    CHECK(M_Init(&app, g_game_default_root));
    M_StartControlPanel(&app);
    menu_t *main = currentmenu;
    CHECK(main && button(main, "SKIRMISH") && button(main, "MLTI LAN 2P"));
    menuitem_t *open = button(main, "SKIRMISH");
    open->routine(main, open, MA_ACTIVATE);
    menu_t *menu = currentmenu;
    CHECK(menu != main && button(menu, "MLTI_01.LVL"));
    menuitem_t *next = button(menu, ">");
    CHECK(next);
    next->routine(menu, next, MA_ACTIVATE);
    CHECK(button(menu, "MLTI_02.LVL"));
    int dropdowns = 0;
    for (int i = 0; i < menu->numitems; ++i) {
        menuitem_t *item = &menu->items[i];
        if (!item->visible || item->kind != MI_DROPDOWN) continue;
        CHECK(item->rows == 2 && item->row_height > 0 && item->value == (dropdowns == 1));
        item->value ^= 1;
        item->routine(menu, item, MA_CHANGE);
        ++dropdowns;
    }
    menuitem_t *launch = button(menu, "START");
    CHECK(dropdowns == 3 && launch);
    launch->routine(menu, launch, MA_ACTIVATE);
    CHECK(!menuactive && menumap && !strcmp(menumap, "LEVELS/640/MLTI_02.LVL"));
    int races[2];
    CHECK(M_TakeSkirmish(menumap, &level, races) && races[0] == 1 && races[1] == 0);
    CHECK(G_AiInterface()->player_level(&level, 1) == AI_LEVEL_PLUS);
    M_Shutdown();
    P_FreeLevel(&level);
    return 0;
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    RTS_RUN(lobby());
    for (int map = 1; map <= 10; ++map)
        for (int race = 0; race <= 1; ++race)
            RTS_RUN(start(map, race, race ? AI_LEVEL_PLUS : AI_LEVEL_NORMAL));
    puts("PASS: KKnD local lobby, both factions on ten maps, deployment, income and save replay");
    return 0;
}
