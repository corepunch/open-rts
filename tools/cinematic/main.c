#define _POSIX_C_SOURCE 200809L
#include "engine.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { WIDTH = 768, HEIGHT = 432, FPS = 24, MAX_ACTORS = 128 };
enum { NAME_SIZE = 32 };

typedef struct {
    char name[NAME_SIZE];
    uint32_t id;
    fixed3_t origin;
} cast_t;

typedef struct {
    int tic, line;
    char *instruction;
} cue_t;

typedef struct {
    fvec2_t from, to;
    uint32_t follow;
    int start, end;
    float zoom;
} camera_t;

typedef struct {
    uint32_t speaker;
    int until;
    char name[NAME_SIZE], text[128];
    bool title;
} caption_t;

static cue_t *cues;
static size_t cue_count;
static cast_t cast[MAX_ACTORS];
static size_t cast_count;
static camera_t camera = {.zoom = 1};
static caption_t caption;
static app_t app;
static renderer_t renderer;
static tileset_t tiles;
static spritesheet_t fallback;
static spritecache_t sprites;
static bitmapfont_t font;
static uint32_t pixels[WIDTH * HEIGHT];
static uint8_t world[WIDTH * HEIGHT];
static bool *omitted;
static int duration, runtime;
static bool tracing;

static char *word(char **at) {
    while (isspace((unsigned char)**at)) ++*at;
    if (!**at) return NULL;
    char *start = *at;
    while (**at && !isspace((unsigned char)**at)) ++*at;
    if (**at) *(*at)++ = 0;
    return start;
}

static bool number(const char *text, double min, double max, double *value) {
    if (!text) return false;
    char *end;
    errno = 0;
    double parsed = strtod(text, &end);
    if (end == text || *end || errno || !isfinite(parsed) || parsed < min || parsed > max)
        return false;
    *value = parsed;
    return true;
}

static bool integer(char **at, int min, int max, int *out) {
    double value;
    if (!number(word(at), min, max, &value) || value != trunc(value)) return false;
    *out = (int)value;
    return true;
}

static bool seconds(const char *text, int *tic) {
    double value;
    if (!number(text, 0, 3600, &value)) return false;
    *tic = (int)lround(value * RTS_TICRATE);
    return true;
}

static bool point(char **at, fvec2_t *out) {
    double x, y;
    if (!number(word(at), 0, level.width, &x) || !number(word(at), 0, level.height, &y))
        return false;
    *out = (fvec2_t){(float)x, (float)y};
    return L_Contains(&level, (int)x, (int)y);
}

static bool read_cues(const char *path) {
    FILE *file = fopen(path, "r");
    if (!file) { perror(path); return false; }
    char row[512];
    int line = 0, previous = 0;
    bool ok = true;
    while (fgets(row, sizeof(row), file)) {
        ++line;
        if (!strchr(row, '\n') && !feof(file)) { ok = false; break; }
        row[strcspn(row, "\r\n")] = 0;
        char *at = row;
        const char *time = word(&at);
        if (!time || *time == '#') continue;
        if (!strcmp(time, "duration")) {
            if (duration || cue_count || !seconds(word(&at), &duration) ||
                duration < RTS_TICRATE || duration % RTS_TICRATE || word(&at)) {
                ok = false;
                break;
            }
            omitted = calloc((size_t)duration, sizeof(*omitted));
            if (!omitted) { ok = false; break; }
            runtime = duration;
            continue;
        }
        int tic;
        if (!seconds(time, &tic) || tic < previous || tic >= duration || !*at) {
            ok = false;
            break;
        }
        previous = tic;
        while (isspace((unsigned char)*at)) ++at;
        if (!strncmp(at, "omit", 4) && isspace((unsigned char)at[4])) {
            at += 4;
            int length;
            if (!seconds(word(&at), &length) || !length || length > duration - tic ||
                tic * FPS % RTS_TICRATE || length * FPS % RTS_TICRATE ||
                omitted[tic] || word(&at)) { ok = false; break; }
            for (int i = tic; i < tic + length; ++i) omitted[i] = true;
            runtime -= length;
            continue;
        }
        cue_t *next = realloc(cues, (cue_count + 1) * sizeof(*next));
        if (!next) { ok = false; break; }
        cues = next;
        char *instruction = strdup(at);
        if (!instruction) { ok = false; break; }
        cues[cue_count++] = (cue_t){tic, line, instruction};
    }
    if (ferror(file) || !cue_count || !runtime) ok = false;
    fclose(file);
    if (!ok) fprintf(stderr, "%s:%d: expected a duration and ordered cues inside it\n", path, line);
    return ok;
}

static const cast_t *find_cast(const char *name) {
    if (name) for (size_t i = 0; i < cast_count; ++i)
        if (!strcmp(name, cast[i].name)) return cast + i;
    return NULL;
}

static mobj_t *actor(char **at) {
    const cast_t *part = find_cast(word(at));
    return part ? P_MobjById(part->id) : NULL;
}

static bool spawn(char **at) {
    const char *name = word(at);
    int type, owner;
    fvec2_t where;
    if (!name || strlen(name) >= NAME_SIZE || find_cast(name) || cast_count == MAX_ACTORS ||
        !integer(at, 1, UINT16_MAX, &type) || !P_ActorType((uint16_t)type) ||
        !point(at, &where) || !integer(at, 0, 7, &owner)) return false;
    mobj_t *mo = P_SpawnMobj(fixed3_from_fixed2(fixed2_from_fvec2(where), 0), (uint16_t)type);
    if (!mo) return false;
    mo->owner = mo->team = (uint8_t)owner;
    mo->allegiance = owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
    mo->core.angle = ANG270;
    cast_t *part = &cast[cast_count++];
    snprintf(part->name, sizeof(part->name), "%s", name);
    part->id = mo->id;
    part->origin = mo->core.position;
    P_UpdateSight();
    return true;
}

static bool order(char **at, ticorder_t kind, bool optional) {
    mobj_t *mo = actor(at);
    ticcmd_t cmd = {.order = kind, .count = 1};
    if (kind == TC_MOVE || kind == TC_UNLOAD || kind == TC_SPELL) {
        fvec2_t goal;
        if (kind == TC_SPELL && !integer(at, 0, INT_MAX, &cmd.product)) return false;
        if (!point(at, &goal)) return false;
        cmd.position = fixed3_from_fixed2(fixed2_from_fvec2(goal), 0);
    } else if (kind == TC_ATTACK || kind == TC_BOARD || kind == TC_REPAIR) {
        mobj_t *target = actor(at);
        if (!target && !optional) return false;
        if (!target) return true;
        cmd.target = target->id;
    }
    if (!mo || !G_UnitCommandable(mo)) return optional;
    cmd.units[0] = mo->id;
    G_RunTiccmd(mo->owner, &cmd);
    return true;
}

static fvec2_t camera_center(int tic) {
    mobj_t *subject = P_MobjById(camera.follow);
    if (subject) {
        camera.to = fixed3_xy_to_fvec2(subject->core.position);
        return camera.to;
    }
    if (tic >= camera.end) return camera.to;
    float t = (tic - camera.start) / (float)(camera.end - camera.start);
    t = t * t * (3 - 2 * t);
    return fvec2_add(camera.from, fvec2_scale(fvec2_sub(camera.to, camera.from), t));
}

static bool camera_cue(char **at, const char *op, int tic) {
    if (!strcmp(op, "follow")) {
        mobj_t *subject = actor(at);
        if (!subject) return false;
        camera.follow = subject->id;
        camera.start = camera.end = tic;
        return true;
    }
    fvec2_t goal;
    double zoom = camera.zoom;
    int period = 0;
    if (!strcmp(op, "pan") && (!seconds(word(at), &period) || !period)) return false;
    if (!point(at, &goal)) return false;
    char *scale = word(at);
    if (scale && !number(scale, 1, 3, &zoom)) return false;
    camera = (camera_t){.from = camera_center(tic), .to = goal, .start = tic, .end = tic + period, .zoom = (float)zoom};
    return true;
}

static bool caption_cue(char **at, const char *op, int tic) {
    bool title = !strcmp(op, "title");
    const char *name = title ? NULL : word(at);
    int hold;
    if (!seconds(word(at), &hold) || !hold) return false;
    caption_t next = {.until = tic + hold, .title = title};
    if (!next.title) {
        const cast_t *part = find_cast(name);
        if (part && P_MobjById(part->id)) next.speaker = part->id;
        else if (!name || strcmp(name, "-")) return false;
        char *label = strchr(*at, '|');
        if (!label || label == *at || label - *at >= NAME_SIZE) return false;
        memcpy(next.name, *at, (size_t)(label - *at));
        *at = label + 1;
    }
    while (isspace((unsigned char)**at)) ++*at;
    if (!**at || strlen(*at) >= sizeof(next.text)) return false;
    snprintf(next.text, sizeof(next.text), "%s", *at);
    caption = next;
    return true;
}

static bool expect(char **at) {
    const char *name = word(at);
    const cast_t *part = find_cast(name);
    if (!part) return false;
    mobj_t *mo = P_MobjById(part->id);
    const char *check = word(at);
    if (!check) return false;
    if (!strcmp(check, "dead")) return !mo;
    if (!mo) return false;
    if (!strcmp(check, "alive")) return true;
    if (!strcmp(check, "loaded")) return P_MobjIsHidden(mo);
    if (!strcmp(check, "visible")) return !P_MobjIsHidden(mo);
    if (!strcmp(check, "damaged")) return mo->hp < mo->max_hp;
    if (!strcmp(check, "healthy")) return mo->hp == mo->max_hp;
    if (!strcmp(check, "moved")) return !fixed2_equal(fixed3_xy(mo->core.position), fixed3_xy(part->origin));
    if (!strcmp(check, "idle")) {
        int index = mo->core.state_id;
        if (!gameinfo->states || index < 0 || index >= gameinfo->state_count) return false;
        const state_t *state = &gameinfo->states[index];
        return !P_HasMoveOrder(mo) && state->group != 2 && state->group != 3;
    }
    if (!strcmp(check, "near")) {
        fvec2_t where;
        double radius;
        return point(at, &where) && number(word(at), 0, 30, &radius) &&
            fixed2_length(fixed2_sub(fixed3_xy(mo->core.position), fixed2_from_fvec2(where))) <=
                fixed_from_float((float)radius);
    }
    return false;
}

static bool run_cue(cue_t *cue) {
    if (tracing) fprintf(stderr, "%6.2fs [%d] %s\n", cue->tic / (double)RTS_TICRATE, cue->line, cue->instruction);
    char *at = cue->instruction;
    char *op = word(&at);
    if (!op) return false;
    size_t length = strlen(op);
    bool optional = op[length - 1] == '?';
    if (optional) op[length - 1] = 0;
    bool ok;
    if (!strcmp(op, "spawn")) ok = spawn(&at);
    else if (!strcmp(op, "move")) ok = order(&at, TC_MOVE, optional);
    else if (!strcmp(op, "attack")) ok = order(&at, TC_ATTACK, optional);
    else if (!strcmp(op, "stop")) ok = order(&at, TC_STOP, optional);
    else if (!strcmp(op, "deploy")) ok = order(&at, TC_DEPLOY, optional);
    else if (!strcmp(op, "board")) ok = order(&at, TC_BOARD, optional);
    else if (!strcmp(op, "repair")) ok = order(&at, TC_REPAIR, optional);
    else if (!strcmp(op, "unload")) ok = order(&at, TC_UNLOAD, optional);
    else if (!strcmp(op, "cast")) ok = order(&at, TC_SPELL, optional);
    else if (!strcmp(op, "cut") || !strcmp(op, "pan") || !strcmp(op, "follow"))
        ok = camera_cue(&at, op, cue->tic);
    else if (!strcmp(op, "say") || !strcmp(op, "title"))
        return caption_cue(&at, op, cue->tic);
    else if (!strcmp(op, "expect")) ok = expect(&at);
    else if (!strcmp(op, "stock")) {
        int owner, resource, amount;
        ok = integer(&at, 0, 7, &owner) && integer(&at, 0, RTS_MAX_RESOURCES - 1, &resource) &&
             integer(&at, 1, INT_MAX, &amount);
        if (ok) P_AddResource(&level, owner, resource, amount);
    }
    else if (!strcmp(op, "damage")) {
        mobj_t *mo = actor(&at);
        int amount;
        ok = integer(&at, 1, 100000, &amount) && (mo || optional);
        if (ok && mo) P_DamageMobj(mo, NULL, amount);
    } else if (!strcmp(op, "remove")) {
        mobj_t *mo = actor(&at);
        ok = mo || optional;
        if (mo) P_RemoveMobj(mo);
    } else return false;
    return ok && !word(&at);
}

static void move_camera(int tic) {
    fvec2_t center = camera_center(tic);
    app.cam = fvec2_sub((fvec2_t){WIDTH * .5f, HEIGHT * .5f},
                       (fvec2_t){center.x * app.cell.w, center.y * app.cell.h});
    R_ClampCamera(&app, &level, WIDTH, HEIGHT);
}

static int text_width(const char *text) {
    return font.sprite.lumps ? V_TextWidth(&font, text) : (int)strlen(text) * 6;
}

static void draw_text(ivec2_t at, const char *text) {
    if (font.sprite.lumps) {
        V_DrawText(at, &font, text, font.own_palette ? V_RemapPalette(font.sprite.source_palette) : NULL);
    } else {
        V_DrawSmallText((irect_t){at.x, at.y, text_width(text), 7}, text, 0xffeff4f6,
                        (isize2_t){WIDTH, HEIGHT});
    }
}

static int clampi(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

static void draw_caption(int tic) {
    if (tic >= caption.until) return;
    enum { MARGIN_X = 12, MARGIN_Y = 10, PADDING = 10 };
    uint8_t back = V_NearestIndex(0xff0a1421), rule = V_NearestIndex(0xff87aabb);
    int line_height = font.sprite.lumps ? font.line_h : 10;
    if (caption.title) {
        int y = HEIGHT - 54;
        V_FillRectTranslucent((irect_t){0, y - 10, WIDTH, line_height + 20}, 0xe00a1421);
        draw_text((ivec2_t){(WIDTH - text_width(caption.text)) / 2, y}, caption.text);
        return;
    }
    int w = clampi((int)fmax(text_width(caption.name), text_width(caption.text)) + 2 * PADDING,
                   2 * PADDING, WIDTH - 2 * MARGIN_X);
    int body_width = w - 2 * PADDING;
    int body_height = font.sprite.lumps ?
        V_TextWrappedHeight(body_width, &font, caption.text) : line_height;
    int h = 12 + line_height + body_height;
    mobj_t *speaker = P_MobjById(caption.speaker);
    float sx = WIDTH * .5f, sy = MARGIN_Y + h + 18;
    if (speaker && !P_MobjIsHidden(speaker)) {
        R_MapPositionToScreen(&app, &level, speaker->core.position, &sx, &sy);
        sx = WIDTH / 2 + (sx - WIDTH / 2) * camera.zoom;
        sy = HEIGHT / 2 + (sy - HEIGHT / 2) * camera.zoom;
    } else speaker = NULL;
    int x = clampi((int)lroundf(sx) - w / 2, MARGIN_X, WIDTH - MARGIN_X - w);
    int y = clampi((int)lroundf(sy) - h - 28, MARGIN_Y, HEIGHT - MARGIN_Y - h - 10);
    V_FillRect((irect_t){x, y, w, h}, back);
    V_FillRect((irect_t){x, y, 2, h}, rule);
    if (speaker) {
        int stem = clampi((int)sx, x + 7, x + w - 7);
        ivec2_t end = {clampi((int)sx, MARGIN_X, WIDTH - MARGIN_X), clampi((int)sy - 12, y + h, y + h + 22)};
        V_DrawLine((ivec2_t){stem, y + h - 1}, end, rule);
    }
    draw_text((ivec2_t){x + PADDING, y + 4}, caption.name);
    ivec2_t body = {x + PADDING, y + 6 + line_height};
    if (font.sprite.lumps)
        V_DrawTextWrapped((irect_t){body.x, body.y, body_width, body_height}, &font, caption.text,
                          font.own_palette ? V_RemapPalette(font.sprite.source_palette) : NULL, 0);
    else {
        V_SetClip((irect_t){body.x, body.y, body_width, body_height});
        draw_text(body, caption.text);
        V_SetClip((irect_t){0});
    }
}

static uint32_t *draw_frame(int tic) {
    app.ticks_ms = (uint32_t)((int64_t)tic * 1000 / RTS_TICRATE);
    renderer_begin_frame(&renderer, (SDL_Color){0, 0, 0, 255});
    R_DrawLevel(&app, &level, &tiles);
    mobjlist_t things = P_ListMobjs();
    R_RenderPlayerView(&app, &level, &tiles, things.items, things.count, &fallback, &sprites, gameinfo, app.ticks_ms);
    P_FreeMobjList(&things);
    if (camera.zoom != 1) {
        uint8_t *screen = screens[0].pixels;
        memcpy(world, screen, sizeof(world));
        int columns[WIDTH];
        for (int x = 0; x < WIDTH; ++x) columns[x] = (int)((x - WIDTH / 2) / camera.zoom + WIDTH / 2);
        for (int y = 0; y < HEIGHT; ++y) {
            int row = (int)((y - HEIGHT / 2) / camera.zoom + HEIGHT / 2);
            for (int x = 0; x < WIDTH; ++x) screen[y * WIDTH + x] = world[row * WIDTH + columns[x]];
        }
    }
    /* The camera resamples the world. Glyphs are written once at output resolution. */
    draw_caption(tic);
    V_ReadPixels(pixels, WIDTH * (int)sizeof(*pixels));
    return pixels;
}

static void little(FILE *file, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) fputc((int)((value >> (i * 8)) & 255), file);
}

static bool wave_header(FILE *file, int rate) {
    uint32_t size = (uint32_t)((int64_t)runtime * rate * 4 / RTS_TICRATE);
    fputs("RIFF", file); little(file, 36 + size, 4);
    fputs("WAVEfmt ", file); little(file, 16, 4);
    little(file, 1, 2); little(file, 2, 2); little(file, rate, 4);
    little(file, rate * 4, 4); little(file, 4, 2); little(file, 16, 2);
    fputs("data", file); little(file, size, 4);
    return !ferror(file);
}

static bool run(FILE *video, FILE *wav, int still, const char *bmp) {
    size_t next = 0;
    int picture = 0, output_tic = 0, rate = wav ? I_SoundSampleRate() : 0;
    int16_t stereo[(rate > 0 ? rate / RTS_TICRATE + 1 : 1) * 2];
    if (wav && !wave_header(wav, rate)) return false;
    for (int tic = 0; tic < duration; ++tic) {
        while (next < cue_count && cues[next].tic == tic) {
            if (!run_cue(cues + next)) {
                fprintf(stderr, "Cue line %d failed at %.2fs\n", cues[next].line, tic / (double)RTS_TICRATE);
                return false;
            }
            ++next;
        }
        move_camera(tic);
        if (wav) S_UpdateSounds(&app, &level);
        P_Ticker();
        mobjlist_t things = P_ListMobjs();
        G_UpdateProduction(&level, things.items, &things.count, RTS_TICK_MS);
        P_FreeMobjList(&things);
        ++gametic;
        move_camera(tic);
        if (!omitted[tic] && video && (int64_t)picture * RTS_TICRATE / FPS == output_tic) {
            if (fwrite(draw_frame(tic), sizeof(pixels), 1, video) != 1) return false;
            ++picture;
        }
        if (tic == still) {
            SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(draw_frame(tic), WIDTH, HEIGHT,
                32, WIDTH * (int)sizeof(*pixels), SDL_PIXELFORMAT_ARGB8888);
            if (!surface) return false;
            bool saved = SDL_SaveBMP(surface, bmp) == 0;
            SDL_FreeSurface(surface);
            return saved;
        }
        if (wav) {
            int sample_tic = omitted[tic] ? tic : output_tic;
            int frames = (int)(((int64_t)sample_tic + 1) * rate / RTS_TICRATE - (int64_t)sample_tic * rate / RTS_TICRATE);
            if (!I_CaptureSound(stereo, frames)) return false;
            if (!omitted[tic] && fwrite(stereo, sizeof(*stereo) * 2, (size_t)frames, wav) != (size_t)frames)
                return false;
        }
        if (!omitted[tic]) ++output_tic;
        if (video && tic && !(tic % (RTS_TICRATE * 30))) fprintf(stderr, "Rendered %ds\n", tic / RTS_TICRATE);
    }
    fprintf(stderr, "%d simulated tics, %.2fs cut, %d frames, %zu cues, result %08x\n",
            duration, runtime / (double)RTS_TICRATE, picture, cue_count, G_Consistency());
    return true;
}

static bool setup(const char *root, const char *map, bool video, bool audio) {
    G_InitGame();
    P_InitThinkers();
    if (!G_DoLoadLevel(map, &level) || !G_LoadLevelData(root, &level) || !P_InitSight() ||
        !W_LoadAssets(root, &level, g_game_default_sprite, &tiles, &fallback)) return false;
    P_LoadThings(map);
    mobjlist_t map_objects = P_ListMobjs();
    bool ok = R_InitSprites(root, &level, map_objects.items, map_objects.count, &sprites);
    P_FreeMobjList(&map_objects);
    if (!ok) return false;
    P_UpdateSight();
    app = (app_t){.win = {WIDTH, HEIGHT}, .cell = {g_cell_w, g_cell_h}, .cinematic_view = true};
    if (video) {
        if (!renderer_create(&renderer, sdl_renderer_backend(), "open-rts cinematic", WIDTH, HEIGHT, true, true)) return false;
        app.window = renderer.window;
        app.renderer = renderer.sdl;
        R_RefreshViewport(&app);
        if (screens[0].w != WIDTH || screens[0].h != HEIGHT) return false;
        R_SetLevelPalette(&tiles);
        HU_LoadFont(root, &font);
    }
    if (audio) {
        if (!S_InitCapture(root)) return false;
        S_SetVolume(32);
        S_SetMusicVolume(0);
        S_Start(&level, root);
    }
    return true;
}

int main(int argc, char **argv) {
    bool check = argc == 5 && !strcmp(argv[1], "--check");
    bool render = argc == 7 && !strcmp(argv[1], "--render");
    bool preview = argc == 7 && !strcmp(argv[1], "--frame");
    if (!check && !render && !preview) {
        fprintf(stderr, "Usage: %s --check DATA MAP CUES | --render DATA MAP CUES BGRA WAV | "
                        "--frame DATA MAP CUES SECONDS BMP\n", argv[0]);
        return 2;
    }
    tracing = getenv("OPEN_RTS_DEBUG_CINEMATIC") != NULL;
    int still = -1;
    FILE *video = NULL, *wav = NULL;
    bool sound = render && strcmp(argv[6], "-");
    bool ok = read_cues(argv[4]) && (!preview || (seconds(argv[5], &still) && still < duration));
    if (ok && render) {
        if (!strcmp(argv[5], "-")) {
            int fd = dup(STDOUT_FILENO);
            if (fd >= 0 && dup2(STDERR_FILENO, STDOUT_FILENO) >= 0)
                video = fdopen(fd, "wb");
            if (!video && fd >= 0) close(fd);
        } else video = fopen(argv[5], "wb");
        if (sound) wav = fopen(argv[6], "wb");
    }
    ok = ok && (!render || (video && (!sound || wav))) &&
        setup(argv[2], argv[3], render || preview, sound) &&
        run(video, wav, still, preview ? argv[6] : NULL);
    if (video && fclose(video)) ok = false;
    if (wav && fclose(wav)) ok = false;
    S_Shutdown();
    HU_FreeFont(&font);
    R_FreeSpriteCache(&sprites);
    R_FreeSprite(&fallback);
    R_FreeTileset(&tiles);
    P_FreeLevel(&level);
    if (renderer.window) renderer_destroy(&renderer);
    for (size_t i = 0; i < cue_count; ++i) free(cues[i].instruction);
    free(cues);
    free(omitted);
    if (!ok) fprintf(stderr, "Cinematic failed. Use OPEN_RTS_DEBUG_CINEMATIC=1 to trace cues. %s\n", SDL_GetError());
    return ok ? 0 : 1;
}
