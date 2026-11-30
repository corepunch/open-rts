/* Stage directions for Two Seats. The map buildings keep their retail anchors. */
void CaptureFrame(const char *, int, int, const uint8_t *, const uint32_t *);
void CaptureFinish(void);
void CaptureDialogue(int);

typedef struct { const uint8_t *pixels; int width, height; } FilmGlyphs;
FilmGlyphs FilmText(const char *, int, int);

enum { ELI, WARDEN, GUARD, TRUCK, POST, MAIN_POST,
       SCOUT, FLANK, EAST_A, EAST_B, EAST_C, EAST_D,
       WEST_A, WEST_B, WEST_C, WEST_D, CAST };
enum { FILM_FPS = 30, FILM_SECONDS = 360, LINES = 25 };

typedef struct { int from, duration, speaker; char text[160]; } line_t;
static line_t dialogue[LINES];
static uint32_t cast[CAST];

static mobj_t *actor(int role) {
    return P_MobjById(cast[role]);
}

static bool alive(const mobj_t *mo) {
    return mo && !mo->remove && mo->hp > 0;
}

static ivec2_t cell_of(const mobj_t *mo) {
    return fixed2_cell(fixed3_xy(mo->core.position));
}

static bool close_to(const mobj_t *a, const mobj_t *b, int cells) {
    return alive(a) && alive(b) &&
        fixed2_length(fixed2_sub(fixed3_xy(a->core.position), fixed3_xy(b->core.position))) <= cells * FIXED_ONE;
}

static bool cast_unit(int role, int type, ivec2_t cell, int team) {
    const mobj_t *guide = actor(type == MT_EXPLOITER ? TRUCK : GUARD);
    int kind = guide ? P_MobjMoveClass(guide) : 0;
    fixed2_t requested = fixed2_cell_center(cell);
    ivec2_t node = P_NavNodeAt(&level, kind, requested);
    if (guide) {
        ivec2_t home = P_NavNodeAt(&level, kind, fixed3_xy(guide->core.position));
        if (!P_NavNearestReachable(&level, kind, home, node, 8, &node)) return false;
    }
    fixed2_t location = guide ? P_NavNodePoint(&level, kind, node) : requested;
    mobj_t *mo = P_SpawnMobj(fixed3_from_fixed2(location, 0), type);
    if (!mo) return false;
    mo->owner = mo->team = team;
    mo->allegiance = team == 0 ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    mo->traits |= MF_NOAUTOTARGET;
    mo->core.angle = team == 0 ? ANG180 : 0;
    cast[role] = mo->id;
    ivec2_t at = cell_of(mo);
    fprintf(stderr, "Cast %d entered at (%d,%d)\n", role, at.x, at.y);
    return true;
}

static bool move_cast(int role, ivec2_t cell) {
    mobj_t *mo = actor(role);
    if (!alive(mo)) return role >= SCOUT;
    int kind = P_MobjMoveClass(mo);
    ivec2_t from = P_NavNodeAt(&level, kind, fixed3_xy(mo->core.position));
    ivec2_t wanted = P_NavNodeAt(&level, kind, fixed2_cell_center(cell));
    ivec2_t goal;
    if (!P_NavNearestReachable(&level, kind, from, wanted, 10, &goal)) {
        ivec2_t at = cell_of(mo);
        fprintf(stderr, "No route for cast %d from (%d,%d) to (%d,%d)\n",
                role, at.x, at.y, cell.x, cell.y);
        return false;
    }
    fixed2_t destination = P_NavNodePoint(&level, kind, goal);
    if (fixed2_near(destination, fixed3_xy(mo->core.position), FIXED_LIT(0.5))) return true;
    bool ok = P_MoveUnitTo(&level, mo, destination);
    ivec2_t from_cell = cell_of(mo), to_cell = fixed2_cell(destination);
    fprintf(stderr, "Order %d: (%d,%d) to (%d,%d), resolved (%d,%d): %d\n",
            role, from_cell.x, from_cell.y, cell.x, cell.y, to_cell.x, to_cell.y, ok);
    return ok;
}

static bool fire_at(int from, int to) {
    mobj_t *a = actor(from), *b = actor(to);
    if (!alive(a) || !alive(b) || a->attack.cooldown_left_ms > 0 ||
        !P_InAttackRange(a, b) || !P_VisibleTo(a, b) ||
        gameinfo->states[a->core.state_id].group == 3) return false;
    int state = mobjinfo[a->type_id].missilestate;
    if (state <= S_NULL) return false;
    fixed2_t d = fixed2_sub(fixed3_xy(b->core.position), fixed3_xy(a->core.position));
    a->core.angle = angle_from_screen_vector_fixed(d.x, -d.y);
    a->attack.target = b;
    P_SetMobjState(a, state);
    return true;
}

static void first_target(int role, int first, int last) {
    for (int foe = first; foe <= last; ++foe)
        if (fire_at(role, foe)) break;
}

static const struct { int time, role, type; ivec2_t cell; } enemies[] = {
    {25, SCOUT, MT_GREY, {42,14}},
    {33, FLANK, MT_GREY, {42,17}},
    {142, EAST_A, MT_GREY, {34,15}}, {150, EAST_B, MT_GREY, {32,12}},
    {155, EAST_C, MT_REAPER, {35,12}}, {165, EAST_D, MT_GREY, {33,11}},
    {169, WEST_A, MT_GREY, {17,11}}, {180, WEST_B, MT_REAPER, {16,13}},
    {194, WEST_C, MT_GREY, {17,15}}, {222, WEST_D, MT_REAPER, {30,12}},
};

static const struct { int time, role; ivec2_t cell; } orders[] = {
    {3,ELI,{39,14}}, {17,ELI,{38,13}}, {27,SCOUT,{39,14}},
    {36,FLANK,{40,15}}, {45,ELI,{35,12}}, {52,FLANK,{37,14}},
    {55,ELI,{32,12}}, {63,ELI,{29,12}}, {72,ELI,{27,13}},
    {80,ELI,{26,12}}, {81,WARDEN,{25,12}},
    {92,GUARD,{24,13}}, {101,ELI,{25,14}}, {102,WARDEN,{26,13}},
    {124,TRUCK,{24,11}}, {127,ELI,{25,13}}, {135,ELI,{26,14}},
    {143,EAST_A,{29,15}}, {151,EAST_B,{28,13}}, {156,EAST_C,{29,14}},
    {157,ELI,{27,15}}, {162,TRUCK,{24,13}}, {166,EAST_D,{27,14}},
    {170,WEST_A,{21,11}}, {174,GUARD,{24,12}}, {176,WARDEN,{25,12}},
    {182,WEST_B,{21,13}}, {185,ELI,{27,16}}, {187,TRUCK,{25,14}},
    {195,WEST_C,{21,15}}, {201,WEST_A,{23,11}}, {204,WEST_B,{23,13}},
    {206,TRUCK,{26,16}}, {208,EAST_C,{27,13}}, {216,ELI,{28,17}},
    {222,TRUCK,{28,17}}, {224,WEST_D,{27,13}}, {226,WARDEN,{26,15}},
    {230,TRUCK,{31,18}}, {234,ELI,{30,17}}, {237,GUARD,{25,14}},
    {240,WARDEN,{29,17}}, {242,TRUCK,{34,18}}, {246,WARDEN,{33,18}},
    {248,ELI,{28,16}}, {253,ELI,{27,15}}, {259,ELI,{26,15}},
    {261,GUARD,{25,15}}, {266,WEST_C,{24,14}}, {271,GUARD,{26,16}},
    {276,ELI,{27,16}}, {284,GUARD,{29,17}}, {288,ELI,{30,18}},
    {291,WEST_D,{25,15}}, {294,GUARD,{31,18}}, {298,ELI,{32,17}},
    {307,ELI,{32,19}}, {312,GUARD,{33,19}},
    {323,ELI,{33,18}}, {330,WARDEN,{34,17}},
    {349,GUARD,{34,18}}, {350,ELI,{34,19}}, {353,TRUCK,{38,19}}
};

static bool stage_frame(int frame, int *opening_shots, int *siege_shots) {
    int second = frame / FILM_FPS, sub = frame % FILM_FPS;
    if (!sub) {
        for (size_t i = 0; i < sizeof enemies / sizeof *enemies; ++i)
            if (enemies[i].time == second && !cast_unit(enemies[i].role, enemies[i].type, enemies[i].cell, 7))
                return false;
        for (size_t i = 0; i < sizeof orders / sizeof *orders; ++i)
            if (orders[i].time == second && !move_cast(orders[i].role, orders[i].cell)) return false;
        if (second == 38 && alive(actor(SCOUT))) P_DamageMobj(actor(SCOUT), actor(ELI), actor(SCOUT)->hp + 1);
        if (second == 304 && alive(actor(POST))) P_DamageMobj(actor(POST), actor(WEST_D), actor(POST)->hp + 1);
        if (second == 352) {
            for (int role = ELI; role <= GUARD; ++role) {
                if (!close_to(actor(role), actor(TRUCK), 4)) {
                    fprintf(stderr, "Cast %d failed to reach the evac transport\n", role);
                    return false;
                }
                P_ClearMove(actor(role));
                P_MobjSetHidden(actor(role), true);
            }
            fprintf(stderr, "Eli, the sergeant and the rear guard reached the transport\n");
        }
    }
    if (sub != 10) return true;
    if (second >= 30 && second <= 37) {
        *opening_shots += fire_at(ELI, SCOUT);
        if (second == 32) fire_at(SCOUT, ELI);
    }
    if (second >= 41 && second < 56 && second % 4 == 1) fire_at(FLANK, ELI);
    const bool assault = (second >= 153 && second <= 171) ||
        (second >= 177 && second <= 198) || (second >= 204 && second <= 224) ||
        (second >= 230 && second <= 244) || (second >= 262 && second <= 302);
    if (assault) {
        if (alive(actor(POST))) {
            int count = 0;
            for (int foe = EAST_A; foe <= WEST_D; ++foe)
                if (fire_at(POST, foe)) { count = 1; break; }
            *siege_shots += count;
        }
        if (second % 3 == 1) first_target(GUARD, EAST_A, WEST_D);
        if (second % 4 == 0 || second == 270) first_target(ELI, EAST_A, WEST_D);
        if (second % 4 == 2)
            for (int foe = EAST_A; foe <= WEST_D; ++foe)
                fire_at(foe, (foe <= EAST_D && second < 220) ? MAIN_POST : POST);
    }
    return true;
}

#include "revised.inc"

static bool load_dialogue(int count) {
    const char *path = getenv("OPEN_RTS_FILM_CUES");
    FILE *file = path ? fopen(path, "r") : NULL;
    if (!file) return false;
    const char *keys[] = {"ELI", "WARDEN", "GUARD"};
    char row[256], key[12];
    bool ok = true;
    for (int i = 0; i < count; ++i) {
        line_t *line = &dialogue[i];
        if (!fgets(row, sizeof row, file) ||
            sscanf(row, "%d\t%d\t%11[A-Z]\t%159[^\r\n]", &line->from, &line->duration, key, line->text) != 4) {
            ok = false;
            break;
        }
        while (line->speaker < 3 && strcmp(keys[line->speaker], key)) ++line->speaker;
        if (line->speaker == 3 || (i && line->from < dialogue[i-1].from + dialogue[i-1].duration)) {
            ok = false;
            break;
        }
    }
    fclose(file);
    return ok;
}

static uint8_t palette_color(uint32_t rgb) {
    return V_NearestIndex(0xff000000u | rgb);
}

static ivec2_t screen_position(const app_t *app, const mobj_t *mo) {
    float x, y;
    R_MapPositionToScreen(app, &level, mo->core.position, &x, &y);
    return (ivec2_t){(int)lroundf(x), (int)lroundf(y)};
}

static void draw_bubble(const app_t *app, const line_t *line) {
    mobj_t *speaker = actor(line->speaker);
    if (!alive(speaker) || !P_VisibleToPlayer(speaker)) return;
    ivec2_t ground = screen_position(app, speaker);
    ivec2_t tip = ivec2_add(ground, (ivec2_t){0,-37});
    if (tip.x < 8 || tip.x >= app->win.w - 8 || tip.y < 56 || tip.y >= app->win.h) return;

    FilmGlyphs glyphs = FilmText(line->text, 17, 0);
    if (!glyphs.pixels) return;
    int w = glyphs.width + 18, h = glyphs.height + 8;
    int x = tip.x - w / 2;
    x = x < 6 ? 6 : x > app->win.w - 6 - w ? app->win.w - 6 - w : x;
    int base_y = tip.y - 16;
    irect_t box = {x, base_y - h, w, h};
    const uint8_t fill = palette_color(0x101920), edge = palette_color(0x819597);
    V_FillRect(box, fill);
    V_DrawRectOutline(box, edge);
    int base_x = tip.x < x + 8 ? x + 8 : tip.x > x + w - 9 ? x + w - 9 : tip.x;
    for (int offset = -6; offset <= 6; ++offset)
        V_DrawLine((ivec2_t){base_x + offset, base_y - 1}, tip, fill);
    V_DrawLine((ivec2_t){base_x - 6, base_y - 1}, tip, edge);
    V_DrawLine((ivec2_t){base_x + 6, base_y - 1}, tip, edge);
    const uint8_t white = palette_color(0xf7f8ee), dim = palette_color(0x8e9b97);
    for (int row = 0; row < glyphs.height; ++row) {
        uint8_t *dst = screens[0].pixels + (size_t)(box.y + 4 + row) * screens[0].w + x + 9;
        for (int col = 0; col < glyphs.width; ++col) {
            uint8_t alpha = glyphs.pixels[row * glyphs.width + col];
            if (alpha > 85) dst[col] = alpha >= 180 ? white : dim;
        }
    }
}

static void reveal_cast(int role, uint32_t mask, int radius) {
    mobj_t *mo = actor(role);
    if (!alive(mo)) return;
    int normal = (level.daylight.weight * mo->info->sight.night +
                 (256 - level.daylight.weight) * mo->info->sight.day) >> 8;
    P_RevealSight(cell_of(mo), radius ? radius : normal, mask, false);
}

static void reveal_scene(uint32_t *fog, int sec, bool revised) {
    const size_t n = (size_t)level.width * level.height;
    for (size_t i = 0; i < n; ++i) fog[i] &= SIGHT_EXPLORED;
    const uint32_t mask = level.sight.allies[consoleplayer];
    int approach = revised ? 16 : 56, meet = revised ? 21 : 76;
    int depart = revised ? 136 : 352, last_fire = revised ? 116 : 306;
    reveal_cast(sec < depart ? ELI : TRUCK, mask, 0);
    if (sec >= approach && sec < meet) reveal_cast(POST, mask, 1);
    if (sec >= meet && sec < last_fire) {
        reveal_cast(POST, mask, 0);
        reveal_cast(MAIN_POST, mask, 0);
    }
    if (!revised && sec >= 304 && sec < 306) P_RevealSight((ivec2_t){24,14}, 1, mask, false);
    if (sec >= meet && (revised || sec < depart)) {
        if (close_to(actor(ELI), actor(WARDEN), 8)) reveal_cast(WARDEN, mask, 0);
        if (close_to(actor(ELI), actor(GUARD), 8)) reveal_cast(GUARD, mask, 0);
        if (close_to(actor(ELI), actor(TRUCK), 8)) reveal_cast(TRUCK, mask, 0);
    }
}

static void post_light(const app_t *app, int frame) {
    mobj_t *post = actor(POST);
    if (!alive(post) || !P_VisibleToPlayer(post) || frame % 42 >= 10) return;
    ivec2_t p = ivec2_add(screen_position(app, post), (ivec2_t){-1,-34});
    const uint8_t amber = palette_color(0xffca62), glow = palette_color(0xb26b28);
    V_FillRect((irect_t){p.x-3,p.y-1,7,3}, glow);
    V_FillRect((irect_t){p.x-1,p.y-2,3,5}, amber);
}

static void follow_cast(app_t *app, int sec, const line_t *line, bool start, bool revised) {
    mobj_t *lead = actor(ELI);
    if (sec >= (revised ? 135 : 348)) lead = actor(TRUCK);
    mobj_t *subject = line ? actor(line->speaker) : lead;
    if (!alive(subject)) subject = lead;
    fvec2_t aim = fixed3_xy_to_fvec2(lead->core.position);
    if (subject != lead) {
        fvec2_t p = fixed3_xy_to_fvec2(subject->core.position);
        aim = fvec2_add(aim, fvec2_scale(fvec2_sub(p, aim), 0.48f));
    } else if (sec >= (revised ? 56 : 135) && sec < (revised ? 84 : 230) && alive(actor(POST))) {
        fvec2_t anchor = fixed3_xy_to_fvec2(actor(POST)->core.position);
        aim = fvec2_add(aim, fvec2_scale(fvec2_sub(anchor, aim), 0.33f));
    }
    const fvec2_t previous = app->cam;
    focus_camera_on_grid(app, &level, aim.x, aim.y);
    app->cam = fvec2_add(app->cam, (fvec2_t){0,44});
    R_ClampCamera(app, &level, app->win.w, app->win.h);
    if (!start) app->cam = fvec2_add(previous, fvec2_scale(fvec2_sub(app->cam, previous), 0.08f));
}

static bool film_record(app_t *app, renderer_t *renderer, const tileset_t *tileset,
                        const spritesheet_t *sprite, spritecache_t *cache,
                        const char *root, const char *path) {
    const char *proof = getenv("OPEN_RTS_FILM_PROOFS");
    bool combat_proof = getenv("OPEN_RTS_ELI_COMBAT_PROOF") != NULL;
    bool revised = getenv("OPEN_RTS_ELI_REVISED") != NULL;
    int lines = revised ? REVISED_LINES : LINES;
    enum { PREVIEW_FROM = 151, PREVIEW_UNTIL = 176, MIX_SAMPLES = 22050 / FILM_FPS };
    if (!level.sight.cells || !load_dialogue(lines)) return false;
    cast[WARDEN] = 23; cast[GUARD] = 24; cast[POST] = 25; cast[MAIN_POST] = 27;
    if (!alive(actor(WARDEN)) || !alive(actor(GUARD)) || !alive(actor(POST)) ||
        actor(POST)->type_id != MT_MOBILE_TOWER || !ivec2_equal(cell_of(actor(POST)), (ivec2_t){24,14}))
        return false;
    mobjlist_t native = P_ListMobjs();
    for (int i = 0; i < native.count; ++i) {
        native.items[i]->traits |= MF_NOAUTOTARGET;
        P_MobjSetSelected(native.items[i], false);
        if ((native.items[i]->traits & MF_MOBILE) && native.items[i]->id != cast[WARDEN] &&
            native.items[i]->id != cast[GUARD]) P_MobjSetHidden(native.items[i], true);
    }
    P_FreeMobjList(&native);
    cast[TRUCK] = 26;
    if (!cast_unit(ELI, MT_TROOPER, revised ? (ivec2_t){39,15} : (ivec2_t){41,14}, 0) ||
        !cast_unit(TRUCK, MT_EXPLOITER, (ivec2_t){22,11}, 0)) return false;
    if (revised && !revised_cast()) return false;

    uint32_t *simulation = level.sight.cells;
    uint32_t *fog = calloc((size_t)level.width * level.height, sizeof(*fog));
    if (!fog) return false;
    level.daylight.duration = 0;
    if (combat_proof) {
        /* HUMAN07 starts these slots at peace. Preview the siege with normal
         * hostile relationships and real projectiles, damage, and sound. */
        DC_SetAlliance(0, 7, 0, false);
    }
    int cue = 0, opening = 0, siege = 0, painted = 0;
    bool ok = true;
    S_SetMusicVolume(24);
    if (combat_proof || revised) S_SetVolume(36);

    int end = revised ? REVISED_SECONDS : combat_proof ? PREVIEW_UNTIL : FILM_SECONDS;
    for (int frame = 0; frame < end * FILM_FPS; ++frame) {
        int sec = frame / FILM_FPS;
        bool beat = frame % FILM_FPS == 0;
        level.daylight.weight = 110 + sec / 5;
        if (!(revised ? revised_stage(frame, &opening, &siege) : stage_frame(frame, &opening, &siege))) {
            ok = false; break;
        }
        P_Ticker();
        P_UpdateSight();
        if (!alive(actor(ELI)) || !alive(actor(TRUCK))) {
            fprintf(stderr, "Film lead or transport lost at %ds\n", sec);
            ok = false; break;
        }
        if (cue < lines && sec >= dialogue[cue].from + dialogue[cue].duration) ++cue;
        const line_t *line = cue < lines && sec >= dialogue[cue].from ? &dialogue[cue] : NULL;
        follow_cast(app, sec, line, frame == 0, revised);
        if (line && beat && sec == line->from && !proof && !combat_proof) CaptureDialogue(cue+1);

        level.sight.cells = fog;
        reveal_scene(fog, sec, revised);
        bool cue_start = line && beat && sec == line->from;
        if (cue_start) {
            if (P_VisibleToPlayer(actor(line->speaker))) ++painted;
            if (proof) fprintf(stderr, "Cue %d at %d: speaker visible %d, Eli at (%d,%d)\n",
                    cue+1, sec, P_VisibleToPlayer(actor(line->speaker)), cell_of(actor(ELI)).x, cell_of(actor(ELI)).y);
        }
        if (combat_proof && sec < PREVIEW_FROM) {
            int16_t discard[2 * MIX_SAMPLES];
            app->ticks_ms = (uint32_t)((uint64_t)frame * 1000 / FILM_FPS);
            S_UpdateSounds(app, &level);
            if (!I_CaptureSound(discard, MIX_SAMPLES)) { ok = false; break; }
            level.sight.cells = simulation;
            continue;
        }
        if (proof && (!beat || (!cue_start && sec % 15 && sec != 304 && sec != 352 && sec != 358))) {
            level.sight.cells = simulation;
            continue;
        }

        app->ticks_ms = (uint32_t)((uint64_t)frame * 1000 / FILM_FPS);
        if (beat || frame == 0) {
            mobjlist_t units = P_ListMobjs();
            if (!R_InitSprites(root, &level, units.items, units.count, cache))
                fprintf(stderr, "Incomplete sprite cache at %ds\n", sec);
            P_FreeMobjList(&units);
        }
        if (!proof) S_UpdateSounds(app, &level);
        renderer_begin_frame(renderer, (SDL_Color){0,0,0,255});
        V_SetClip((irect_t){0,0,app->win.w,app->win.h});
        R_DrawLevel(app, &level, tileset);
        mobjlist_t units = P_ListMobjs();
        R_RenderPlayerView(app, &level, tileset, units.items, units.count, sprite, cache, gameinfo, app->ticks_ms);
        P_FreeMobjList(&units);
        if (gameinfo->draw_fog) gameinfo->draw_fog(app, &level, tileset);
        else R_DrawFogTiles(app, &level, tileset);
        if (sec >= (revised ? 16 : 56) && sec < (revised ? 32 : 95)) post_light(app, frame);
        if (line) draw_bubble(app, line);
        if (!combat_proof && sec >= end - 2) {
            uint32_t opacity = (uint32_t)((frame - (end - 2) * FILM_FPS) * 255 / (2 * FILM_FPS - 1));
            V_FillRectTranslucent((irect_t){0,0,app->win.w,app->win.h}, opacity << 24);
        }
        level.sight.cells = simulation;
        V_SetClip((irect_t){0});
        if (proof) {
            char file[1024];
            if (snprintf(file, sizeof file, "%s/t%03d.bmp", proof, sec) >= (int)sizeof file ||
                !I_SaveScreenshot(file)) { ok = false; break; }
        } else CaptureFrame(path, screens[0].w, screens[0].h, screens[0].pixels, vpalette);
    }
    level.sight.cells = simulation;
    free(fog);
    if (!proof && ok) CaptureFinish();
    fprintf(stderr, "Two Seats: %d opening shots, %d tower shots, %d/%d visible dialogue anchors. Status %d.\n",
            opening, siege, painted, lines, ok);
    return ok && opening > 0 && siege > 0 && (combat_proof || painted == lines) &&
        (!revised || (!alive(actor(SCOUT)) && !alive(actor(POST)) &&
                      close_to(actor(ELI), actor(TRUCK), 6) &&
                      close_to(actor(GUARD), actor(TRUCK), 6)));
}
