/* Dark Colony native sound tables. Shared playback rules are exercised by
 * tests/shared/test_sound.c, independently of these retail assets. */
#include "engine.h"
#include "info.h"
#include "dark-colony.h"
#include "dc_local.h"
#include "t_local.h"

#define REQUIRE(cond, msg) RTS_CHECK(cond, "sounds", msg)
#define DC_SFX(object) ((object) + 1)

static mobj_t unit_of(int native, int owner) {
    return (mobj_t){ .native_type_id = (uint16_t)native, .owner = (uint8_t)owner, .hp = 100,
                     .traits = MF_SELECTED };
}

static bool group_is(int id, const int *objects, int count) {
    const sfxinfo_t *sfx = S_Sfx(id);
    if (!sfx || sfx->numlinks != count) return false;
    for (int i = 0; i < count; ++i)
        if (sfx->links[i] != DC_SFX(objects[i])) return false;
    return true;
}

static int test_tables(void)         {
    const sfxinfo_t *button = S_Sfx(DC_SFX(97));
    REQUIRE(button && !strcmp(button->name, "SOUND/BUTTON.WAV") && button->data,
            "SOUND2.DAT object 97 is the loaded BUTTON.WAV");
    const sfxinfo_t *drop = S_Sfx(DC_SFX(45));
    REQUIRE(drop && drop->loop && drop->instances == 5, "DROPLP loops with five buffers");
    const sfxinfo_t *whale = S_Sfx(DC_SFX(19));
    REQUIRE(whale && whale->volume == -600, "WHALE plays 6 dB down");

    mobj_t trooper = unit_of(0, 0);
    int select = dc_soundinfo.actor_sound(&trooper, SE_SELECT);
    REQUIRE(group_is(select, (const int[]){81, 83}, 2) && S_Sfx(select)->priority == 4,
            "trooper SEL is TRP1SEL/TRP3SEL at priority 4");
    REQUIRE(group_is(dc_soundinfo.actor_sound(&trooper, SE_DEATH),
                     (const int[]){28, 90, 153, 154}, 4), "trooper DEA list");
    /* GAMESTAT unit 0 fires weapon 1, whose sound value is SLIST GUN 1. */
    REQUIRE(group_is(dc_soundinfo.actor_sound(&trooper, SE_ATTACK),
                     (const int[]){91, 92, 93, 92, 92, 92, 92}, 7), "trooper GUN list");
    mobj_t engineer = unit_of(43, 0);
    REQUIRE(group_is(dc_soundinfo.actor_sound(&engineer, SE_DEPLOY), (const int[]){100}, 1),
            "engineer DPY is ENGDPLY");
    mobj_t psychic = unit_of(12, 0);
    REQUIRE(S_Sfx(dc_soundinfo.actor_sound(&trooper, SE_ACK))->priority == 4 &&
            S_Sfx(dc_soundinfo.actor_sound(&psychic, SE_ACK))->priority == 3,
            "native ACK priorities come from SLIST");
    REQUIRE(dc_soundinfo.rolloff == 0.5f && dc_soundinfo.cutoff == 8000,
            "DC supplies its native distance attenuation and cutoff");
    return 0;
}

static int find_group(const int *objects, int count) {
    for (int id = 1; S_Sfx(id); ++id)
        if (group_is(id, objects, count)) return id;
    return 0;
}

static int test_ambience(void)       {
    /* JUNGLE.AMB: "%day water sounds" 0 3 26 25 23 61 61 61 -1. */
    static const int day_water[] = {26, 25, 23, 61, 61, 61};
    level_t map = {0};
    snprintf(map.tileset_name, sizeof(map.tileset_name), "JUNGLE");
    S_Start(&map, "data/DCOLONY");
    REQUIRE(find_group(day_water, 6), "the tileset's ambience is loaded per level");
    snprintf(map.tileset_name, sizeof(map.tileset_name), "NOSUCHSET");
    S_Start(&map, "data/DCOLONY");
    REQUIRE(!find_group(day_water, 6), "the next level replaces the ambience");
    return 0;
}

static int test_construction(void)   {
    P_InitThinkers();
    mobj_t *building = P_SpawnMobj(fixed3_zero(), MT_BRRKPOD);
    mobj_t *soldier  = P_SpawnMobj(fixed3_zero(), MT_TROOPER);
    REQUIRE(building && soldier, "construction actors");
    P_MobjSetSelected(soldier, true);
    app_t app = {.win = {640, 480}, .cell = {32, 32}};
    int   sfx = dc_soundinfo.actor_sound(building, SE_ACTIVE);
    REQUIRE(sfx && S_Sfx(sfx)->loop, "construction uses the transport loop");
    for (int i = 1; i < S_Sfx(sfx)->instances; ++i) {
        REQUIRE(S_StartLocalSound(sfx), "reserve other transport buffers");
    }
    // a selection bark must leave the last transport buffer in use
    const int stages[] = {DC_BUILD_APPROACH, DC_BUILD_INSTALL, DC_BUILD_DEPART};
    for (size_t i = 0; i < sizeof(stages) / sizeof(*stages); ++i) {
        building->special.build_stage = stages[i];
        S_UpdateSounds(&app, &level);
        S_Bark(&soldier, 1, SE_SELECT, true);
        REQUIRE(!S_StartLocalSound(sfx), "transport remains audible through all stages");
    }
    building->special.build_stage = DC_BUILD_IDLE;
    S_UpdateSounds(&app, &level);
    REQUIRE(S_StartLocalSound(sfx), "departure releases the transport buffer");
    S_StopAllSounds();
    mobj_t *site = P_SpawnMobj(fixed3_zero(), MT_RESEARCH_SITE);
    REQUIRE(site && S_Sfx(DC_SFX(95))->loop, "ARTDIG loops at the research site");
    site->special.research_ticks = 200;
    S_UpdateSounds(&app, &level);
    S_UpdateSounds(&app, &level);
    REQUIRE(S_StartLocalSound(DC_SFX(95)) && !S_StartLocalSound(DC_SFX(95)), "a running drill keeps just one of the two voices");
    site->special.research_ticks = 0;
    S_UpdateSounds(&app, &level);
    REQUIRE(S_StartLocalSound(DC_SFX(95)), "leaving the site releases its voice");
    S_StopAllSounds();
    P_FreeThinkers();
    return 0;
}

static int test_deploy_capture(void) {
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = "SCENARIO/HUMAN/HUMAN02.MAP"};
    RtsGameModel      *model  = rts_game_model_create();
    REQUIRE(model, "create sound test level");
    const int workers[] = {MT_EXPLOITER, MT_SLUG, MT_EXPLOITER};
    const int sounds[]  = {104,          98,      104};
    for (int i = 0; i < 3; ++i) {
        REQUIRE(rts_game_model_load(model, &config), "load HUMAN02");
        S_Start(&level, config.data_root);
        const fixed2_t at = fixed2_cell_center((ivec2_t){69, 48});
        mobj_t        *mo = P_SpawnMobj(fixed3_from_fixed2(at, 0), workers[i]);
        REQUIRE(mo, "spawn extractor over a yielding vent");
        DC_AssignTeam(mo, i == 2);
        REQUIRE(P_HarvestUnitTo(&level, mo, at), "order extractor");
        for (int tick = 0; tick < 120 && mo->native_type_id == mo->info->native_type_id; ++tick) {
            P_Ticker();
        }
        REQUIRE(mo->native_type_id != mo->info->native_type_id, "extractor deployed");
        int sfx = DC_SFX(sounds[i]);
        REQUIRE(S_Sfx(sfx) && S_Sfx(sfx)->data, "deployment sample loaded");
        // the offline mixer retains each voice until its samples are read
        for (int voice = 1; voice < S_Sfx(sfx)->instances; ++voice) {
            REQUIRE(S_StartLocalSound(sfx), "deployment played at most once");
        }
        REQUIRE(!!S_StartLocalSound(sfx) == (mo->owner != consoleplayer), "only local deployment uses one buffer");
    }

    config.map_path = "SCENARIO/HUMAN/HUMAN01.MAP";
    for (int mode = DC_CAPTURE_UNIT; mode <= DC_CAPTURE_CREDIT; ++mode) {
        REQUIRE(rts_game_model_load(model, &config), "load HUMAN01");
        S_Start(&level, config.data_root);
        mobj_t *trooper = DC_SpawnReinforcement(0, 22, 3, DC_TYPE_TROOPER);
        mobj_t *item    = DC_SpawnReinforcement(1, 23, 3, mode == DC_CAPTURE_UNIT ? DC_TYPE_LENS : DC_TYPE_FUEL);
        REQUIRE(trooper && item, "spawn trooper and pickup");
        item->capturable = mode;
        item->traits    &= ~(MF_ATTACK | MF_SELECTABLE);
        for (int tick = 0; tick < 12 && item->capturable == mode; ++tick) {
            P_Ticker();
        }
        REQUIRE(item->capturable != mode && !S_StartLocalSound(DC_SFX(5)), "both pickup paths play CAPTURE");
        S_StopAllSounds();
        REQUIRE(S_StartLocalSound(DC_SFX(5)), "capture buffer is available after stopping");
    }
    rts_game_model_destroy(model);
    return 0;
}

static int test_expansion(void)      {
    const char *path = "SCENARIO/AEROGEN/AERO01.MAP";
    if (!DC_CouncilMap("data/DCOLONY/SCENARIO/AEROGEN/AERO01.MAP")) {
        return 0;
    }
    RtsGameModelConfig config = {.data_root = "data/DCOLONY", .map_path = path};
    RtsGameModel      *model  = rts_game_model_create();
    REQUIRE(model && rts_game_model_load(model, &config), "load the expansion weapon table");
    S_Start(&level, config.data_root);
    mobj_t vato  = unit_of(DC_TYPE_VATO,  DC_TEAM_PLAYER);
    mobj_t snake = unit_of(DC_TYPE_SNAKE, DC_TEAM_WILDLIFE);
    REQUIRE(group_is(dc_soundinfo.actor_sound(&vato,  SE_ATTACK), (const int[]){ 94}, 1), "VATO gun 47 uses SLIST 36");
    const sfxinfo_t *group = S_Sfx(dc_soundinfo.actor_sound(&snake, SE_ATTACK));
    REQUIRE(group && group->numlinks == 1, "snake gun 48 uses SLIST 48");
    const sfxinfo_t *cobra = S_Sfx(group->links[0]);
    REQUIRE(cobra && cobra->data && !strcmp(cobra->name, "EXP/SOUND/COBRA.WAV"), "object 169 comes from the expansion bank");
    FILE *track = fopen("data/DCOLONY/MUSIC/TRACK02.WAV", "rb");
    if (track) {
        fclose(track);
        G_UpdateMusic(&level);
        REQUIRE(I_MusicPending(), "music starts with the expansion");
        G_StopMusic();
        REQUIRE(!I_MusicPending(), "no music leaks into the next level");
    }
    rts_game_model_destroy(model);
    return 0;
}

int        main(void) {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    G_InitGame();
    consoleplayer = 0;
    REQUIRE(S_Init("data/DCOLONY"), "sound starts on the dummy audio driver");
    RTS_RUN(test_tables());
    RTS_RUN(test_ambience());
    RTS_RUN(test_construction());
    RTS_RUN(test_expansion());
    S_Shutdown();
    REQUIRE(S_InitCapture("data/DCOLONY"), "start offline mixer");
    DC_PlayExtra(DC_XTR_ERUPT);
    REQUIRE(S_Sfx(DC_SFX(183))->data && !S_StartLocalSound(DC_SFX(183)), "XTR 1 plays the vent eruption");
    S_StopAllSounds();
    RTS_RUN(test_deploy_capture());
    S_Shutdown();
    puts("PASS: Dark Colony native sound tables, priorities, attenuation and ambience");
    return 0;
}
