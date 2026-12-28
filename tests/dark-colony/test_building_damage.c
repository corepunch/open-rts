#include "engine.h"
#include "info.h"
#include "dc_local.h"
#include <assert.h>

static void screenshot(app_t *app, SDL_Surface *surface, tileset_t *tiles,
                       spritecache_t *cache, const char *name) {
    mobjlist_t actors = P_ListMobjs();
    R_DrawLevel(app, &level, tiles);
    R_RenderPlayerView(app, &level, tiles, actors.items, actors.count, NULL, cache, gameinfo, 0);
    P_FreeMobjList(&actors);
    V_ReadPixels(surface->pixels, surface->pitch);
    assert(!SDL_SaveBMP(surface, name));
}

static void hit(mobj_t *building, int remaining_hp) {
    mobj_t attacker = {0};
    P_ApplyActorTypeDefaults(&attacker, actor_type_by_id(MT_TROOPER));
    attacker.allegiance = ALLEGIANCE_ENEMY;
    attacker.owner = attacker.team = 2; /* Human02's team 1 allies with team 0; team 2 does not. */
    attacker.attack.target = building;
    attacker.core.position = building->core.position;
    /* MBULLET class zero against a city has a five percent 8.8 factor */
    assert(DC_DirectFactor(&attacker, building) == 12);
    building->hp = remaining_hp + (attacker.info->attack.damage * 12 >> 8);
    // isolate the health transition from flight past other city slots
    assert(P_CanTarget(&attacker, building));
    thinker_t *before = thinkercap.prev;
    P_DamageMobj(building, &attacker, attacker.info->attack.damage * DC_DirectFactor(&attacker, building) >> 8);
    assert(building->hp == remaining_hp);
    if (level.native_data && !remaining_hp) {
        assert(!building->special.blood_pending && thinkercap.prev == before);
        return;
    }
    for (int step = 0; step < 256 && building->special.blood_pending; ++step) {
        DC_TickBlood(building);
    }
    assert(!building->special.blood_pending);
    mobj_t *sparks = (mobj_t *)thinkercap.prev;
    assert(sparks->type_id == MT_BLOOD);
    assert(!memcmp(&sparks->core.position, &building->core.position, sizeof(fixed3_t)));
    assert(!memcmp(&sparks->core.render_offset, &building->core.render_offset, sizeof(ivec2_t)));
}

static void check_fin_sequence(const char *name, int id) {
    const state_t *state = &states[id];
    dc_fin_t fin;
    assert(DC_LoadFIN(M_va("data/DCOLONY/ANIMATE/%s.FIN", sprnames[state->sprite]), &fin));
    const dc_fin_label_t *label = DC_FINLabel(&fin, name);
    assert(label);
    int start = SDL_SwapLE16(label->start), end = SDL_SwapLE16(label->end);
    assert(P_StateFrames(state) == end - start + 1);
    bool death = state->group == 4;
    assert(state->nextstate == (death ? S_NULL : id));
    int native = 0, elapsed = 0;
    for (int i = 0; i <= end - start; ++i) {
        spritedirection_t frame = {0};
        assert(DC_FINFrame(&fin, start + i, &frame));
        int ticks = (uint8_t)(((frame.ticks ? frame.ticks : 15) + 3) * 15 / 100);
        native += death && i == 0 ? 1 : ticks ? ticks : 256;
        int boundary = (native * 66 * 30 + 500) / 1000;
        assert(P_StateTics(state, i) == boundary - elapsed);
        elapsed = boundary;
        free(frame.layers);
    }
    DC_FreeFIN(&fin);
}

static void check_states(void) {
    for (int type = 0; type < 7; ++type)
        for (int band = 0; band < 3; ++band) {
            const dc_building_sequence_t *seq = &dc_building_sequences[type][band];
            check_fin_sequence(seq->name, seq->state);
        }
    /* Boundaries come from DC.EXE comparisons, independently of state selection. */
    const int scratch[] = {S_EXCOPODSCRCH0_170, S_BRRKPODSCRCH0_301, S_ROBOPODSCRCH0_88,
        S_ROBOPOD2SCRCH0_0, S_SCNCPODSCRCH0_289, S_SCNCPOD2SCRCH0_408, S_RSCHPODSCRCH0_128};
    const int burn[] = {S_EXCOPODBURN0_186, S_BRRKPODBURN0_57, S_ROBOPODBURN0_386,
        S_ROBOPOD2BURN0_108, S_SCNCPODBURN0_72, S_SCNCPOD2BURN0_466, S_RSCHPODBURN0_149};
    for (int type = MT_EXCOPOD; type <= MT_RSCHPOD; ++type) {
        mobj_t *building = P_SpawnMobj(fixed3_zero(), type);
        assert(building);
        building->allegiance = ALLEGIANCE_PLAYER;
        building->core.render_offset = (ivec2_t){64, 47};
        int index = type - MT_EXCOPOD;
        hit(building, (building->max_hp * 11 >> 4) + 1);
        assert(building->core.state_id == mobjinfo[type].spawnstate);
        hit(building, building->max_hp * 11 >> 4);
        assert(building->core.state_id == burn[index]);
        int ticks = building->core.tics;
        P_MobjThinker(building);
        hit(building, (building->max_hp * 5 >> 4) + 1);
        assert(building->core.state_id == burn[index] && building->core.tics == ticks - 1);
        hit(building, building->max_hp * 5 >> 4);
        assert(building->core.state_id == scratch[index]);
        for (int tic = 0; tic < 200; ++tic) P_MobjThinker(building);
        assert(!building->remove && states[building->core.state_id].sprite == states[scratch[index]].sprite);
        building->hp = building->max_hp;
        A_DC_BuildingStand(building);
        assert(building->core.state_id == mobjinfo[type].spawnstate);
        if (type == MT_BRRKPOD) {
            assert(P_EnsureMobjProduction(building));
            const StaticProductDefinition *product = G_ModelProductByUIId(NULL, 89);
            assert(G_ModelStartProductionRelease(NULL, building, product, MT_TROOPER));
            mobj_t *release = (mobj_t *)thinkercap.prev;
            assert(release->type_id == MT_PRODUCTION_RELEASE);
            hit(building, building->max_hp / 2);
            assert(building->core.state_id == burn[index]);
            for (int tic = 0; tic < 200 && !building->production->release_ready; ++tic)
                P_MobjThinker(release);
            assert(building->production->release_ready && release->remove);
        }
        hit(building, 0);
        assert(!building->remove && building->core.state_id == mobjinfo[type].deathstate);
        assert(!(building->traits & MF_SELECTABLE));
        for (int tic = 0; tic < 600 && !building->remove; ++tic) P_MobjThinker(building);
        assert(building->remove && building->core.state_id == S_NULL);
    }
    P_FreeLevel(&level);
}

int main(void) {
    G_InitGame();
    P_InitThinkers();
    check_states();
    const char *map = "data/DCOLONY/SCENARIO/HUMAN/HUMAN02.MAP";
    assert(G_DoLoadLevel(map, &level) && P_LoadThings(map) > 0);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 640, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    assert(surface);
    V_AllocScreen(surface->w, surface->h);
    assert(screens[0].pixels);
    app_t app = {.win = {640, 480}, .cell = {32, 32}};
    fvec2_t center;
    R_MapPositionToScreen(&app, &level, fixed3_from_fixed2(FIXED2_LIT(56, 55), 0), &center.x, &center.y);
    app.cam = fvec2_sub((fvec2_t){320, 370}, center);
    tileset_t tiles = {0};
    spritesheet_t fallback = {0};
    assert(W_LoadAssets("data/DCOLONY", &level, "SPRITES/TROOPER1.SPR", &tiles, &fallback));
    spritecache_t *cache = calloc(1, sizeof(*cache));
    assert(cache && R_InitSprites("data/DCOLONY", &level, NULL, 0, cache));
    mobj_t *building = NULL, *exco = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (actor->type_id == MT_BRRKPOD && actor->team == 0) building = actor;
        if (actor->type_id == MT_EXCOPOD && actor->team == 0) exco = actor;
    }
    assert(building && exco);
    hit(building, building->max_hp - 100);
    screenshot(&app, surface, &tiles, cache, "/private/tmp/building-sparks.bmp");
    hit(building, building->max_hp / 2);
    hit(exco, exco->max_hp / 2);
    screenshot(&app, surface, &tiles, cache, "/private/tmp/building-burn.bmp");
    for (int tic = 0; tic < 100; ++tic) {
        P_MobjThinker(building);
        P_MobjThinker(exco);
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *actor = (mobj_t *)th;
            if (actor->type_id == MT_BLOOD && !actor->remove) P_MobjThinker(actor);
        }
    }
    screenshot(&app, surface, &tiles, cache, "/private/tmp/building-burn-idle.bmp");
    hit(building, building->max_hp / 4);
    hit(exco, exco->max_hp / 4);
    screenshot(&app, surface, &tiles, cache, "/private/tmp/building-scratch.bmp");
    hit(building, 0);
    hit(exco, 0);
    for (int tic = 0; tic < 30; ++tic) {
        P_MobjThinker(building);
        P_MobjThinker(exco);
    }
    screenshot(&app, surface, &tiles, cache, "/private/tmp/building-explosion.bmp");
    // the seven alien modules draw their death frames from BLEED and BLEED2
    for (int type = MT_ALIEN_MINDHIVE; type <= MT_ALIEN_RSCHIVE; ++type) {
        mobj_t *module = P_SpawnMobj(exco->core.position, type);
        assert(module);
        DC_AssignTeam(module, 1);
        P_DamageMobj(module, NULL, module->hp);
        assert(!module->remove && module->hp == 0 && !(module->traits & MF_SELECTABLE));
        DC_ShowAnimation(module);
        int first = module->core.frame;
        int sheet = module->core.sprite_id;
        assert(sheet == SPR_BLEED || sheet == SPR_BLEED2);
        for (int tic = 0; tic < 20 && !module->remove; ++tic) {
            P_MobjThinker(module);
            DC_ShowAnimation(module);
            ++leveltime;
        }
        assert(!module->remove && module->core.frame > first);
        for (int tic = 0; tic < 400 && !module->remove; ++tic) {
            P_MobjThinker(module);
            ++leveltime;
        }
        assert(module->remove);
    }
    R_FreeSpriteCache(cache);
    free(cache);
    R_FreeSprite(&fallback);
    R_FreeTileset(&tiles);
    V_FreeScreen();
    SDL_FreeSurface(surface);
    P_FreeLevel(&level);
    puts("PASS: native building damage thresholds, persistent fire, production handoff, sparks and death");
    return 0;
}
