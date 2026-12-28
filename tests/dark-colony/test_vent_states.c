#include "engine.h"
#include "info.h"
#include "dc_local.h"

#include <assert.h>

static void tick(int count) {
    while (count-- > 0) P_Ticker();
}

static bool active(const mobj_t *actor) {
    return actor->core.state_id == S_VENT_ACTIVE1;
}

static void draw(app_t *app, SDL_Surface *surface, const tileset_t *tiles,
                 const spritecache_t *cache, mobj_t *actor) {
    V_BeginFrame(0xff46505au);
    R_DrawLevel(app, &level, tiles);
    R_RenderPlayerView(app, &level, tiles, &actor, actor ? 1 : 0, NULL, cache, gameinfo, 0);
    V_ReadPixels(surface->pixels, surface->pitch);
}

static void check_harvester_attachment(uint16_t type, int harvest_state, int work_state,
                                       resourcevent_t *resource, mobj_t *vent) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(resource->attachment, 0), type);
    assert(unit && (unit->traits & MF_HARVESTER));
    assert(P_HarvestUnitTo(&level, unit, resource->attachment));
    int start = (int)((int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE));
    for (int tic = 0; tic < 120 && unit->harvest.phase != HARVEST_PHASE_MINING; ++tic) {
        P_Ticker();
        if (tic == 40) {
            assert(unit->harvest.phase == HARVEST_PHASE_TURNING);
            assert(P_HarvestUnitTo(&level, unit, resource->attachment));
        }
    }
    int end = (int)((int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE));
    assert(end - start == DC_ATTACH_TICKS);
    assert(unit->harvest.phase == HARVEST_PHASE_MINING);
    assert(unit->core.state_id == harvest_state);
    for (int tic = 0; tic < 30 && vent->core.state_id != S_VENT_ATTACHED; ++tic)
        P_Ticker();
    assert(vent->core.state_id == S_VENT_ATTACHED && P_MobjIsHidden(vent));
    int deploy_tics = 0;
    for (int frame = 0; frame < P_StateFrames(&states[harvest_state]); ++frame)
        deploy_tics += P_StateTics(&states[harvest_state], frame);
    for (int tic = 0; tic < deploy_tics && unit->core.state_id != work_state; ++tic)
        P_Ticker();
    const state_t *work = &states[work_state];
    assert(unit->anim.sequence == DC_ANIM_STAND && unit->anim.mode == DC_ANIM_LOOP);
    // a completed deployment switches to the worker's own FIN clock.
    // cover the wrap, including the one-turn GLIT frame on the Exploiter.
    int displayed = unit->anim.frame;
    int timer     = unit->anim.timer;
    int turn      = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    for (int step = 0; step < 2 * P_StateFrames(work); ++step) {
        assert(unit->core.frame == work->frame + displayed);
        assert(unit->anim.frame == displayed && unit->anim.timer == timer);
        turn += timer + 1;
        tick((turn * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000 - leveltime);
        displayed = (displayed + 1) % P_StateFrames(work);
        timer     = type == MT_EXPLOITER && !displayed ? 0 : 1;
    }
    // also verify the isolated state actions used without a loaded level.
    assert(P_SetMobjState(unit, work_state));
    for (int cycle = 0; cycle < 2; ++cycle) {
        for (int frame = 0; frame < P_StateFrames(work); ++frame) {
            assert(unit->harvest.phase == HARVEST_PHASE_MINING);
            assert(unit->core.state_id == work_state && unit->core.state_frame == frame);
            assert(unit->core.frame == work->frame + frame);
            assert(unit->core.tics == P_StateTics(work, frame));
            for (int tic = 0; tic < P_StateTics(work, frame); ++tic) {
                assert(P_TickMobjState(unit));
            }
        }
    }
    assert(unit->core.state_id == work_state && unit->core.state_frame == 0);
    assert(vent->core.state_id == S_VENT_ATTACHED && P_MobjIsHidden(vent));
    // a click cannot pull the extractor off the vent. A click during the
    // one-shot deployed strip waits for the final frame.
    const fixed3_t start_at = unit->core.position;
    const int      health   = unit->hp;
    const int      deployed = unit->native_type_id;
    ticcmd_t       cmd      = {.order = TC_ORDER, .count = 1, .units = {unit->id}, .position = start_at};
    cmd.position.x += 3 * FIXED_ONE;
    G_RunTiccmd(unit->owner, &cmd);
    tick(10);
    assert(unit->harvest.phase == HARVEST_PHASE_MINING && !P_HasMoveOrder(unit));
    G_RunTiccmd(unit->owner, &(ticcmd_t){.order = TC_DEPLOY, .count = 1, .units = {unit->id}});
    assert(unit->harvest.phase == HARVEST_PHASE_RETRACTING && unit->anim.mode == DC_ANIM_ONCE);
    int amount = resource->amount;
    int turns  = type == MT_EXPLOITER ? 3 : 7;
    turn = leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    G_RunTiccmd(unit->owner, &cmd);
    for (int step = 1; step <= turns; ++step) {
        tick(((turn + step) * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000 - leveltime);
        assert(unit->hp == health && amount == resource->amount);
        assert(fixed2_equal(fixed3_xy(unit->core.position), fixed3_xy(start_at)));
        if (step < turns) {
            assert(unit->native_type_id == deployed && unit->harvest.phase == HARVEST_PHASE_RETRACTING);
        }
    }
    assert(unit->harvest.phase == HARVEST_PHASE_NONE && unit->native_type_id == unit->info->native_type_id);
    assert(P_HasMoveOrder(unit) && !resource->occupant);
    tick(60);
    assert(!fixed2_equal(fixed3_xy(unit->core.position), fixed3_xy(start_at)));
    P_RemoveMobj(unit);
    tick(2);
    assert(active(vent) && !P_MobjIsHidden(vent));
}

int main(void) {
    const char *path = "data/DCOLONY/SCENARIO/HUMAN/HUMAN02.MAP";
    G_InitGame();
    P_InitThinkers();
    assert(G_DoLoadLevel(path, &level) && P_LoadThings(path) > 0);
    int count = 0;
    mobj_t *vent = NULL, *dormant = NULL, *beacon = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *actor = (mobj_t *)th;
        if (actor->type_id == MT_BEACON) beacon = actor;
        if (actor->type_id != MT_VENT) continue;
        count++;
        const resourcevent_t *resource = &level.resource_vents[actor->resource_vent_index];
        assert(fixed2_near(resource->attachment, fixed2_cell_center(resource->cell), FIXED_LIT(0.001)));
        assert(fixed2_near(fixed3_xy(actor->core.position),
                          resource->attachment, FIXED_LIT(0.001)));
        assert(active(actor) == resource->active);
        assert(P_MobjIsHidden(actor) == !resource->active);
        assert(actor->thinker.function == P_MobjThinker);
        assert(!(actor->traits & (MF_SELECTABLE | MF_MOBILE | MF_ATTACK)));
        P_ApplyActorTypeDefaults(actor, actor->info);
        P_InitMobj(gameinfo, actor);
        assert(P_MobjIsHidden(actor) == !resource->active);
        if (ivec2_equal(resource->cell, (ivec2_t){69, 48})) vent = actor;
        if (ivec2_equal(resource->cell, (ivec2_t){11, 68})) dormant = actor;
    }
    assert(count == level.resource_vent_count && vent && dormant && beacon);
    assert(beacon->thinker.function == P_MobjThinker && !P_MobjIsHidden(beacon));
    assert(fixed2_near(fixed3_xy(beacon->core.position), FIXED2_LIT(64.5, 52.5), FIXED_LIT(0.001)));
    assert(beacon->hp == 800 && beacon->native_type_id == 84);
    resourcevent_t *resource = &level.resource_vents[vent->resource_vent_index];

    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 640, 480, 32, SDL_PIXELFORMAT_ARGB8888);
    assert(surface);
    V_AllocScreen(640, 480);
    assert(screens[0].pixels);
    app_t app = { .win = {640, 480} };
    fvec2_t screen;
    R_MapPositionToScreen(&app, &level, vent->core.position, &screen.x, &screen.y);
    app.cam = fvec2_sub((fvec2_t){320, 240}, screen);
    tileset_t tiles = {0};
    spritesheet_t fallback = {0};
    assert(W_LoadAssets("data/DCOLONY", &level, "SPRITES/TROOPER1.SPR", &tiles, &fallback));
    spritecache_t *cache = calloc(1, sizeof(*cache));
    assert(cache && R_InitSprites("data/DCOLONY", &level, NULL, 0, cache));
    const spritesheet_t *sheet = R_StateSprite(cache, gameinfo, SPR_VENT, NULL);
    assert(sheet);
    dc_fin_t fin;
    assert(DC_LoadFIN("data/DCOLONY/ANIMATE/VENT.FIN", &fin));
    const dc_fin_label_t *label = DC_FINLabel(&fin, "VENTSTAND0");
    assert(label);
    int native = 0, elapsed = 0;
    size_t bytes = (size_t)surface->pitch * surface->h;
    void *first = malloc(bytes), *bare = malloc(bytes);
    assert(first && bare);
    draw(&app, surface, &tiles, cache, NULL);
    memcpy(bare, surface->pixels, bytes);
    for (int frame = SDL_SwapLE16(label->start); frame <= SDL_SwapLE16(label->end); ++frame) {
        assert(vent->core.frame == sheet->numimages + frame && !P_MobjIsHidden(vent));
        spritedirection_t expected = {0};
        assert(DC_FINFrame(&fin, frame, &expected));
        const spritelayer_t *layers = sheet->spritedef.spriteframes[vent->core.frame].directions[0].layers;
        int part = 0;
        for (; expected.layers[part].sprite_name[0]; ++part) {
            const spritelayer_t *a = &layers[part], *b = &expected.layers[part];
            assert(!strcasecmp(a->sprite_name, b->sprite_name) && a->cell == b->cell);
            assert(ivec2_equal(a->offset, b->offset) && a->flags == b->flags);
            assert(a->layer == b->layer && a->remap == b->remap && a->intensity == b->intensity);
        }
        assert(part >= 4 && !layers[part].sprite_name[0]);
        int raw = expected.ticks ? expected.ticks : 15;
        // the reset frame starts at zero. Later frames load their full delay.
        int duration = native ? (raw + 3) * 15 / 100 : 1;
        native += duration;
        int boundary = (native * WORLD_CLOCK_MS * RTS_TICRATE + 999) / 1000;
        assert(vent->anim.timer == duration - 1);
        draw(&app, surface, &tiles, cache, vent);
        assert(memcmp(bare, surface->pixels, bytes));
        if (frame == SDL_SwapLE16(label->start)) memcpy(first, surface->pixels, bytes);
        if (frame == 29) {
            assert(memcmp(first, surface->pixels, bytes));
            assert(!SDL_SaveBMP(surface, "/private/tmp/vent-active.bmp"));
        }
        for (int tic = elapsed; tic < boundary; ++tic) {
            assert(vent->core.frame == sheet->numimages + frame);
            tick(1);
        }
        elapsed = boundary;
        free(expected.layers);
    }
    assert(vent->core.state_id == S_VENT_ACTIVE1);
    assert(vent->core.frame == sheet->numimages + SDL_SwapLE16(label->start) && vent->anim.timer == 3);
    DC_FreeFIN(&fin);

    mobj_t *exploiter = P_SpawnMobj(fixed3_from_fixed2(resource->attachment, 0), MT_EXPLOITER);
    assert(exploiter);
    exploiter->harvest.target = vent->resource_vent_index;
    exploiter->harvest.phase = HARVEST_PHASE_MINING;
    tick(8);
    assert(vent->core.state_id == S_VENT_ATTACHED && P_MobjIsHidden(vent));
    draw(&app, surface, &tiles, cache, vent);
    assert(!memcmp(bare, surface->pixels, bytes));
    exploiter->harvest.phase = HARVEST_PHASE_NONE;
    exploiter->harvest.target = -1;
    tick(1);
    assert(active(vent) && !P_MobjIsHidden(vent));
    exploiter->harvest.target = vent->resource_vent_index;
    exploiter->harvest.phase = HARVEST_PHASE_MINING;
    tick(8);
    assert(vent->core.state_id == S_VENT_ATTACHED);
    P_RemoveMobj(exploiter);
    tick(1);
    assert(active(vent) && !P_MobjIsHidden(vent));

    // an ordinary move onto the vent starts docking. Replace the first
    // worker without an empty turn, then leave the site empty for a turn.
    tick(3);
    assert(!vent->special.dock_ticks);
    fixed3_t at = fixed3_from_fixed2(resource->attachment, 0);
    exploiter = P_SpawnMobj(at, MT_EXPLOITER);
    assert(exploiter);
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {exploiter->id}, .position = at});
    tick(42);
    int partial = vent->special.dock_ticks;
    assert(partial > 0 && partial < DC_ATTACH_TICKS);
    P_RemoveMobj(exploiter);
    mobj_t *replacement = P_SpawnMobj(at, MT_SLUG);
    assert(replacement);
    tick(3);
    assert(vent->special.dock_ticks > partial && replacement->harvest.target == vent->resource_vent_index);
    tick(2 * (DC_ATTACH_TICKS - partial));
    assert(replacement->native_type_id == DC_TYPE_BROZAAR_DEPLOYED && replacement->harvest.phase == HARVEST_PHASE_MINING);
    P_RemoveMobj(replacement);
    tick(3);
    assert(!vent->special.dock_ticks);

    check_harvester_attachment(MT_EXPLOITER, S_EXPL_DEPLOY1, S_EXPL_WORK1, resource, vent);
    check_harvester_attachment(MT_SLUG, S_SLUG_DEPLOY1, S_SLUG_WORK1, resource, vent);

    exploiter = P_SpawnMobj(fixed3_from_fixed2(resource->attachment, 0), MT_EXPLOITER);
    assert(exploiter);
    exploiter->harvest.target = vent->resource_vent_index;
    exploiter->harvest.phase = HARVEST_PHASE_MINING;
    exploiter->harvest.timer_ms = 999;
    exploiter->native_type_id   = DC_TYPE_EXPLOITER_DEPLOYED;
    assert(P_SetMobjState(exploiter, S_EXPL_WORK1));
    resource->amount = resource->rate;
    int initial_hp = exploiter->hp;
    tick(1);
    assert(!resource->active && DC_ExtractorFolding(exploiter));
    assert(exploiter->harvest.phase == HARVEST_PHASE_NONE && exploiter->harvest.target == -1);
    fixed3_t origin = exploiter->core.position;
    fixed3_t next   = origin;
    next.x += 3 * FIXED_ONE;
    G_RunTiccmd(0, &(ticcmd_t){.order = TC_MOVE, .count = 1, .units = {exploiter->id}, .position = next});
    tick(3);
    assert(DC_ExtractorFolding(exploiter) && fixed2_equal(fixed3_xy(origin), fixed3_xy(exploiter->core.position)));
    tick(6);
    assert(exploiter->native_type_id == DC_TYPE_EXPLOITER && !DC_ExtractorFolding(exploiter));
    assert(exploiter->hp == initial_hp - DC_VENT_DAMAGE);
    assert(resource->amount == 0 && !resource->active);
    assert(vent->core.state_id == S_VENT_EXHAUSTED && P_MobjIsHidden(vent));
    draw(&app, surface, &tiles, cache, vent);
    assert(!memcmp(bare, surface->pixels, bytes));
    assert(!SDL_SaveBMP(surface, "/private/tmp/vent-exhausted.bmp"));
    tick(100);
    assert(!vent->remove && vent->core.state_id == S_VENT_EXHAUSTED);

    /* Human02's actual newrate command must find the dormant SCN coordinate. */
    const char *script_path = "/private/tmp/open-rts-vent-test.TRO";
    FILE *file = fopen(script_path, "w");
    assert(file);
    fputs("1 norm 1 (c>0)\nnewrate 12 11 68\nend\n", file);
    fclose(file);
    ScriptState *script = DC_LoadScript(script_path);
    assert(script);
    int units = 0;
    DC_UpdateScript(script, &level, NULL, &units, NULL, 16 * WORLD_CLOCK_MS - 1);
    assert(!level.resource_vents[dormant->resource_vent_index].active);
    DC_UpdateScript(script, &level, NULL, &units, NULL, 1);
    tick(1);
    assert(active(dormant) && !P_MobjIsHidden(dormant));
    assert(level.resource_vents[dormant->resource_vent_index].rate == 12);
    assert(!resource->active && resource->amount == 0);
    DC_FreeScript(script);
    remove(script_path);

    assert(P_SetMobjState(beacon, S_BEAC_STAND1));
    assert(DC_LoadFIN("data/DCOLONY/ANIMATE/BEAC.FIN", &fin));
    sheet = R_StateSprite(cache, gameinfo, SPR_BEAC, NULL);
    assert(sheet);
    R_MapPositionToScreen(&app, &level, beacon->core.position, &screen.x, &screen.y);
    app.cam = fvec2_add(app.cam, fvec2_sub((fvec2_t){320, 320}, screen));
    label = DC_FINLabel(&fin, "BEACSTAND14");
    assert(label);
    for (int frame = 0; frame < 2; ++frame) {
        assert(beacon->core.frame == sheet->numimages + SDL_SwapLE16(label->start) + frame);
        spritedirection_t expected = {0};
        assert(DC_FINFrame(&fin, SDL_SwapLE16(label->start) + frame, &expected));
        const spritelayer_t *layers = sheet->spritedef.spriteframes[beacon->core.frame].directions[0].layers;
        for (int i = 0; i <= frame; ++i) {
            const spritelayer_t *a = &layers[i], *b = &expected.layers[i];
            assert(!strcmp(a->sprite_name, ".") && a->cell == b->cell);
            assert(ivec2_equal(a->offset, b->offset) && a->flags == b->flags);
            assert(a->layer == b->layer && a->remap == b->remap && a->intensity == b->intensity);
        }
        assert(!layers[frame + 1].sprite_name[0]);
        assert(beacon->core.tics == 4);
        draw(&app, surface, &tiles, cache, beacon);
        if (!frame) memcpy(first, surface->pixels, bytes);
        else {
            assert(memcmp(first, surface->pixels, bytes));
            assert(!SDL_SaveBMP(surface, "/private/tmp/beacon-lit.bmp"));
        }
        free(expected.layers);
        // advance this isolated FIN sequence independently of the map clock
        for (int tick = 0; tick < 4; ++tick) {
            assert(P_TickMobjState(beacon));
        }
    }
    assert(beacon->core.state_id == S_BEAC_STAND1);
    DC_FreeFIN(&fin);

    free(first);
    free(bare);
    R_FreeSpriteCache(cache);
    free(cache);
    R_FreeTileset(&tiles);
    R_FreeSprite(&fallback);
    V_FreeScreen();
    SDL_FreeSurface(surface);
    P_FreeLevel(&level);
    assert(thinkercap.next == &thinkercap);
    puts("PASS: vent/beacon FIN rendering and timing; harvester deploy/work cycles, vent attachment, depletion, reactivation and lifecycle");
    return 0;
}
