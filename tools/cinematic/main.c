#define _POSIX_C_SOURCE 200809L
#include "engine.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { WIDTH = 640, HEIGHT = 480, FPS = 24, MAX_ACTORS = 128 };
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
static FT_Library font_library;
static FT_Face font;
static uint32_t pixels[WIDTH * HEIGHT];
static uint8_t world[WIDTH * HEIGHT];
static bool *omitted;
static int duration, runtime;
static bool tracing;
static demofile_t recording, playback;
static int cue_tic, omit_until;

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
            for (int i = tic; i < tic + length; ++i) if (omitted[i]) ok = false;
            if (!ok) break;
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

static bool bind(const char *name, const mobj_t *mo) {
    if (!mo || !name || strlen(name) >= NAME_SIZE || find_cast(name) || cast_count == MAX_ACTORS)
        return false;
    cast_t *part = &cast[cast_count++];
    snprintf(part->name, sizeof(part->name), "%s", name);
    part->id = mo->id;
    part->origin = mo->core.position;
    if (!recording.file) return true;
    char note[96];
    snprintf(note, sizeof(note), "bind %s %" PRIu32, name, mo->id);
    return G_WriteDemoNote(&recording, cue_tic, 'N', note);
}

static bool stage(const char *event) {
    return (!recording.file || G_WriteDemoNote(&recording, cue_tic, 'S', event)) &&
        G_RunDemoStage(event);
}

static bool spawn(char **at) {
    const char *name = word(at);
    int type, owner;
    fvec2_t where;
    if (!name || strlen(name) >= NAME_SIZE || find_cast(name) || cast_count == MAX_ACTORS ||
        !integer(at, 1, UINT16_MAX, &type) || !P_ActorType((uint16_t)type) ||
        !point(at, &where) || !integer(at, 0, 7, &owner)) return false;
    fixed2_t point = fixed2_from_fvec2(where);
    char event[96];
    snprintf(event, sizeof(event), "spawn %d %d %" PRId32 " %" PRId32, type, owner, point.x, point.y);
    return stage(event) && bind(name, P_MobjById(level.next_mobj_id));
}

static bool bind_building(char **at) {
    const char *name = word(at);
    int type;
    fvec2_t position;
    if (!integer(at, 1, UINT16_MAX, &type) || !point(at, &position)) return false;
    fixed2_t where = P_BuildingPosition((uint16_t)type, (ivec2_t){(int)position.x, (int)position.y});
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *mo = (const mobj_t *)th;
        if (th->function == P_MobjThinker && !mo->remove && mo->hp > 0 && mo->type_id == type &&
            fixed2_equal(fixed3_xy(mo->core.position), where))
            return bind(name, mo);
    }
    return false;
}

static bool order(char **at, ticorder_t kind, bool optional) {
    mobj_t *mo = actor(at);
    ticcmd_t cmd = {.order = kind, .count = 1};
    if (kind == TC_MOVE || kind == TC_UNLOAD || kind == TC_SPELL || kind == TC_CONSTRUCT) {
        fvec2_t goal;
        if ((kind == TC_SPELL || kind == TC_CONSTRUCT) && !integer(at, 0, INT_MAX, &cmd.product)) return false;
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
    if (recording.file && !G_WriteDemoTiccmd(&recording, cue_tic, mo->owner, &cmd)) return false;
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
    if (!strcmp(check, "building")) return mo->production && mo->production->placed && mo->hp < mo->max_hp;
    if (!strcmp(check, "built")) return !mo->production && mo->hp == mo->max_hp;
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
    cue_tic = cue->tic;
    if (tracing) fprintf(stderr, "%6.2fs [%d] %s\n", cue->tic / (double)RTS_TICRATE, cue->line, cue->instruction);
    char *at = cue->instruction;
    if (recording.file &&
        (!strncmp(at, "cut ", 4) || !strncmp(at, "pan ", 4) || !strncmp(at, "follow ", 7) ||
         !strncmp(at, "say ", 4) || !strncmp(at, "title ", 6) || !strncmp(at, "expect ", 7)) &&
        !G_WriteDemoNote(&recording, cue->tic, 'N', at)) return false;
    char *op = word(&at);
    if (!op) return false;
    size_t length = strlen(op);
    bool optional = op[length - 1] == '?';
    if (optional) op[length - 1] = 0;
    bool ok;
    if (!strcmp(op, "spawn")) ok = spawn(&at);
    else if (!strcmp(op, "site")) ok = bind_building(&at);
    else if (!strcmp(op, "move")) ok = order(&at, TC_MOVE, optional);
    else if (!strcmp(op, "attack")) ok = order(&at, TC_ATTACK, optional);
    else if (!strcmp(op, "stop")) ok = order(&at, TC_STOP, optional);
    else if (!strcmp(op, "deploy")) ok = order(&at, TC_DEPLOY, optional);
    else if (!strcmp(op, "board")) ok = order(&at, TC_BOARD, optional);
    else if (!strcmp(op, "repair")) ok = order(&at, TC_REPAIR, optional);
    else if (!strcmp(op, "unload")) ok = order(&at, TC_UNLOAD, optional);
    else if (!strcmp(op, "cast")) ok = order(&at, TC_SPELL, optional);
    else if (!strcmp(op, "construct")) ok = order(&at, TC_CONSTRUCT, optional);
    else if (!strcmp(op, "cut") || !strcmp(op, "pan") || !strcmp(op, "follow"))
        ok = camera_cue(&at, op, cue->tic);
    else if (!strcmp(op, "say") || !strcmp(op, "title"))
        return caption_cue(&at, op, cue->tic);
    else if (!strcmp(op, "expect")) ok = expect(&at);
    else if (!strcmp(op, "stock")) {
        int owner, resource, amount;
        ok = integer(&at, 0, 7, &owner) && integer(&at, 0, RTS_MAX_RESOURCES - 1, &resource) &&
             integer(&at, 1, INT_MAX, &amount);
        if (ok) {
            char event[96];
            snprintf(event, sizeof(event), "stock %d %d %d", owner, resource, amount);
            ok = stage(event);
        }
    }
    else if (!strcmp(op, "damage")) {
        mobj_t *mo = actor(&at);
        int amount;
        ok = integer(&at, 1, 100000, &amount) && (mo || optional);
        if (ok && mo) {
            char event[96];
            snprintf(event, sizeof(event), "damage %" PRIu32 " %d", mo->id, amount);
            ok = stage(event);
        }
    } else if (!strcmp(op, "remove")) {
        mobj_t *mo = actor(&at);
        ok = mo || optional;
        if (mo) {
            char event[96];
            snprintf(event, sizeof(event), "remove %" PRIu32, mo->id);
            ok = stage(event);
        }
    } else return false;
    return ok && !word(&at);
}

static bool demo_note(const char *text, int tic, void *context) {
    (void)context;
    char name[NAME_SIZE], tail;
    uint32_t id;
    int length;
    if (sscanf(text, "bind %31s %" SCNu32 " %c", name, &id, &tail) == 2)
        return bind(name, P_MobjById(id));
    if (sscanf(text, "omit %d %c", &length, &tail) == 1 && length > 0 && length <= INT_MAX - tic) {
        omit_until = tic + length;
        return true;
    }
    if (!strncmp(text, "view ", 5)) return true;
    if (!strncmp(text, "cut ", 4) || !strncmp(text, "pan ", 4) || !strncmp(text, "follow ", 7) ||
        !strncmp(text, "say ", 4) || !strncmp(text, "title ", 6) || !strncmp(text, "expect ", 7)) {
        char instruction[512];
        snprintf(instruction, sizeof(instruction), "%s", text);
        return run_cue(&(cue_t){.tic = tic, .instruction = instruction});
    }
    return false;
}

static void move_camera(int tic) {
    fvec2_t center = camera_center(tic);
    app.cam = fvec2_sub((fvec2_t){WIDTH * .5f, HEIGHT * .5f},
                       (fvec2_t){center.x * app.cell.w, center.y * app.cell.h});
    R_ClampCamera(&app, &level, WIDTH, HEIGHT);
}

static bool load_font(void) {
    if (FT_Init_FreeType(&font_library)) return false;
    const char *path = getenv("OPEN_RTS_CINEMATIC_FONT");
    if (path && *path) return !FT_New_Face(font_library, path, 0, &font);
    static const char *const defaults[] = {
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
    };
    for (size_t i = 0; i < sizeof(defaults) / sizeof(*defaults); ++i)
        if (!FT_New_Face(font_library, defaults[i], 0, &font)) return true;
    return false;
}

static int clampi(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

static uint32_t blend(uint32_t below, uint32_t ink, unsigned alpha) {
    unsigned back = 255 - alpha;
    unsigned r = ((((below >> 16) & 255) * back + ((ink >> 16) & 255) * alpha + 127) / 255) << 16;
    unsigned g = ((((below >> 8) & 255) * back + ((ink >> 8) & 255) * alpha + 127) / 255) << 8;
    unsigned b = ((below & 255) * back + (ink & 255) * alpha + 127) / 255;
    return UINT32_C(0xff000000) | r | g | b;
}

static void caption_pixel(int x, int y, uint32_t ink, unsigned alpha) {
    if ((unsigned)x < WIDTH && (unsigned)y < HEIGHT)
        pixels[y * WIDTH + x] = blend(pixels[y * WIDTH + x], ink, alpha);
}

/* Cue text is UTF-8. FreeType's Unicode charmap expects one scalar at a time. */
static unsigned codepoint(const char **text) {
    const unsigned char *s = (const unsigned char *)*text;
    unsigned ch = *s++;
    int n = ch >= 0xf0 && ch <= 0xf4 ? 3 : ch >= 0xe0 && ch < 0xf0 ? 2 :
            ch >= 0xc2 && ch < 0xe0 ? 1 : 0;
    if (ch >= 128 && !n) ch = 0xfffd;
    if (n) ch &= (1u << (6 - n)) - 1;
    while (n--) {
        if ((*s & 0xc0) != 0x80) { ch = 0xfffd; break; }
        ch = (ch << 6) | (*s++ & 0x3f);
    }
    *text = (const char *)s;
    return ch;
}

static int caption_line(const char *text, int size, int x, int baseline, uint32_t ink) {
    if (FT_Set_Pixel_Sizes(font, 0, (FT_UInt)size)) return 0;
    int advance = 0;
    FT_UInt previous = 0;
    while (*text) {
        FT_UInt index = FT_Get_Char_Index(font, codepoint(&text));
        if (FT_Load_Glyph(font, index, baseline >= 0 ? FT_LOAD_RENDER : FT_LOAD_DEFAULT)) continue;
        FT_Vector offset;
        if (previous && index && !FT_Get_Kerning(font, previous, index, FT_KERNING_DEFAULT, &offset))
            advance += (int)(offset.x / 64);
        FT_GlyphSlot glyph = font->glyph;
        if (baseline >= 0 && glyph->bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
            const FT_Bitmap *mask = &glyph->bitmap;
            for (unsigned row = 0; row < mask->rows; ++row) {
                const uint8_t *line = mask->buffer + (ptrdiff_t)row * mask->pitch;
                for (unsigned col = 0; col < mask->width; ++col)
                    if (line[col]) caption_pixel(x + advance + glyph->bitmap_left + (int)col,
                        baseline - glyph->bitmap_top + (int)row, ink, line[col]);
            }
        }
        advance += (int)(glyph->advance.x / 64);
        previous = index;
    }
    return advance;
}

static void caption_box(int x, int y, int w, int h, uint32_t ink) {
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            pixels[row * WIDTH + col] = ink;
}

static void draw_caption(int tic) {
    if (tic >= caption.until) return;
    enum { MARGIN = 16, PADDING = 12, LABEL = 13, BODY = 18, LINE = 23, MAX_LINE = 460 };
    const uint32_t back = 0xff101928, label_ink = 0xffafc3d4, body_ink = 0xfff0f4fa;
    if (caption.title) {
        int w = caption_line(caption.text, BODY, 0, -1, 0);
        caption_box(0, HEIGHT - 75, WIDTH, 40, back);
        caption_line(caption.text, BODY, (WIDTH - w) / 2, HEIGHT - 49, body_ink);
        return;
    }
    char first[sizeof(caption.text)];
    snprintf(first, sizeof(first), "%s", caption.text);
    const char *second = NULL;
    int body_w = caption_line(first, BODY, 0, -1, 0);
    if (body_w > MAX_LINE) {
        for (size_t i = strlen(first); i > 0; --i) {
            if (first[i] != ' ') continue;
            first[i] = 0;
            if (caption_line(first, BODY, 0, -1, 0) <= MAX_LINE) {
                second = caption.text + i + 1;
                body_w = (int)fmax(caption_line(first, BODY, 0, -1, 0),
                                   caption_line(second, BODY, 0, -1, 0));
                break;
            }
            first[i] = ' ';
        }
    }
    int w = clampi((int)fmax(body_w, caption_line(caption.name, LABEL, 0, -1, 0))
                   + 2 * PADDING, 2 * PADDING, WIDTH - 2 * MARGIN);
    int h = 31 + (second ? 2 : 1) * LINE;
    mobj_t *speaker = P_MobjById(caption.speaker);
    float sx = WIDTH * .5f, sy = MARGIN + h + 20;
    if (speaker && !P_MobjIsHidden(speaker)) {
        R_MapPositionToScreen(&app, &level, speaker->core.position, &sx, &sy);
        sx = WIDTH / 2 + (sx - WIDTH / 2) * camera.zoom;
        sy = HEIGHT / 2 + (sy - HEIGHT / 2) * camera.zoom;
    } else speaker = NULL;
    int x = clampi((int)lroundf(sx) - w / 2, MARGIN, WIDTH - MARGIN - w);
    int y = clampi((int)lroundf(sy) - h - 32, MARGIN, HEIGHT - MARGIN - h - 24);
    caption_box(x, y, w, h, back);
    if (speaker && sx >= x && sx < x + w)
        caption_box((int)sx, y + h, 1, clampi((int)sy - y - h - 12, 0, 22), label_ink);
    caption_line(caption.name, LABEL, x + PADDING, y + 20, label_ink);
    caption_line(first, BODY, x + PADDING, y + 42, body_ink);
    if (second) caption_line(second, BODY, x + PADDING, y + 42 + LINE, body_ink);
}

static uint32_t *draw_frame(int tic) {
    app.ticks_ms = (uint32_t)((int64_t)tic * 1000 / RTS_TICRATE);
    renderer_begin_frame(&renderer, (SDL_Color){0, 0, 0, 255});
    R_DrawLevel(&app, &level, &tiles);
    mobjlist_t things = P_ListMobjs();
    R_RenderPlayerView(&app, &level, &tiles, things.items, things.count, &fallback, &sprites, gameinfo, app.ticks_ms);
    if (gameinfo->draw_fog) gameinfo->draw_fog(&app, &level, &tiles);
    else R_DrawFogTiles(&app, &level, &tiles);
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
    V_ReadPixels(pixels, WIDTH * (int)sizeof(*pixels));
    draw_caption(tic);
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
    int tic;
    for (tic = 0; playback.file || tic < duration; ++tic) {
        if (playback.file && !G_ReadDemoTic(&playback, tic, demo_note, NULL)) {
            if (!playback.finished) return false;
            break;
        }
        if (recording.file && omitted[tic] && (!tic || !omitted[tic - 1])) {
            int end = tic + 1;
            while (end < duration && omitted[end]) ++end;
            char note[32];
            snprintf(note, sizeof(note), "omit %d", end - tic);
            if (!G_WriteDemoNote(&recording, tic, 'N', note)) return false;
        }
        while (next < cue_count && cues[next].tic == tic) {
            if (!run_cue(cues + next)) {
                fprintf(stderr, "Cue line %d failed at %.2fs\n", cues[next].line, tic / (double)RTS_TICRATE);
                return false;
            }
            ++next;
        }
        move_camera(tic);
        if (recording.file && !(tic % (RTS_TICRATE / 4))) {
            fvec2_t center = camera_center(tic);
            char note[64];
            snprintf(note, sizeof(note), "view %.5f %.5f", center.x, center.y);
            if (!G_WriteDemoNote(&recording, tic, 'N', note)) return false;
        }
        if (wav) S_UpdateSounds(&app, &level);
        P_Ticker();
        mobjlist_t things = P_ListMobjs();
        G_UpdateProduction(&level, things.items, &things.count, RTS_TICK_MS);
        P_FreeMobjList(&things);
        ++gametic;
        move_camera(tic);
        bool skip = playback.file ? tic < omit_until : omitted[tic];
        if (!skip && video && (int64_t)picture * RTS_TICRATE / FPS == output_tic) {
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
            int sample_tic = skip ? tic : output_tic;
            int frames = (int)(((int64_t)sample_tic + 1) * rate / RTS_TICRATE - (int64_t)sample_tic * rate / RTS_TICRATE);
            if (!I_CaptureSound(stereo, frames)) return false;
            if (!skip && fwrite(stereo, sizeof(*stereo) * 2, (size_t)frames, wav) != (size_t)frames)
                return false;
        }
        if (!skip) ++output_tic;
        if (video && tic && !(tic % (RTS_TICRATE * 30))) fprintf(stderr, "Rendered %ds\n", tic / RTS_TICRATE);
    }
    fprintf(stderr, "%d simulated tics, %.2fs cut, %d frames, %zu cues, result %08x\n",
            tic, runtime / (double)RTS_TICRATE, picture, cue_count, G_Consistency());
    return still < 0 && output_tic == runtime;
}

static bool setup(const char *root, const char *map, bool video, bool audio) {
    G_InitGame();
    if (playback.file) D_SetGameSpeed(playback.speed);
    P_InitThinkers();
    if (!G_DoLoadLevel(map, &level) || !G_LoadLevelData(root, &level) || !P_InitSight() ||
        !W_LoadAssets(root, &level, g_game_default_sprite, &tiles, &fallback)) return false;
    P_LoadThings(map);
    mobjlist_t map_objects = P_ListMobjs();
    bool ok = R_InitSprites(root, &level, map_objects.items, map_objects.count, &sprites);
    P_FreeMobjList(&map_objects);
    if (!ok) return false;
    P_UpdateSight();
    app = (app_t){.win = {WIDTH, HEIGHT}, .cell = {g_cell_w, g_cell_h}, .cinematic_view = true,
                  .cinematic_fog = true};
    if (video) {
        if (!renderer_create(&renderer, sdl_renderer_backend(), "open-rts cinematic", WIDTH, HEIGHT, true, true)) return false;
        app.window = renderer.window;
        app.renderer = renderer.sdl;
        R_RefreshViewport(&app);
        if (screens[0].w != WIDTH || screens[0].h != HEIGHT) return false;
        R_SetLevelPalette(&tiles);
        if (!load_font()) {
            fprintf(stderr, "Could not load an outline font. Set OPEN_RTS_CINEMATIC_FONT.\n");
            return false;
        }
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
    bool replay = (argc == 6 && (!strcmp(argv[1], "--replay") || !strcmp(argv[1], "--demo-frame"))) ||
                  (argc == 4 && !strcmp(argv[1], "--verify-demo"));
    bool render = (argc == 7 && !strcmp(argv[1], "--render")) || (replay && !strcmp(argv[1], "--replay"));
    bool preview = (argc == 7 && !strcmp(argv[1], "--frame")) || (replay && !strcmp(argv[1], "--demo-frame"));
    bool record = argc == 6 && !strcmp(argv[1], "--record");
    if (!check && !render && !preview && !record && !replay) {
        fprintf(stderr, "Usage: %s --check DATA MAP CUES | --render DATA MAP CUES BGRA WAV | "
                        "--frame DATA MAP CUES SECONDS BMP\n"
                        "       --record DATA MAP CUES DEMO | --replay DATA DEMO BGRA WAV\n"
                        "       --verify-demo DATA DEMO | --demo-frame DATA DEMO SECONDS BMP\n", argv[0]);
        return 2;
    }
    tracing = getenv("OPEN_RTS_DEBUG_CINEMATIC") != NULL;
    int still = -1;
    FILE *video = NULL, *wav = NULL;
    int output = replay ? 4 : 5;
    bool sound = render && strcmp(argv[output + 1], "-");
    bool ok = replay ? G_OpenDemo(&playback, argv[3]) && playback.scene : read_cues(argv[4]);
    const char *map = argv[3];
    char map_path[2048];
    if (ok && replay) {
        int size = snprintf(map_path, sizeof(map_path), "%s/%s", argv[2], playback.map);
        ok = size > 0 && (size_t)size < sizeof(map_path);
        map = map_path;
        runtime = playback.runtime;
    }
    if (ok && preview) ok = seconds(argv[output], &still) && (replay || still < duration);
    if (ok && render) {
        if (!strcmp(argv[output], "-")) {
            int fd = dup(STDOUT_FILENO);
            if (fd >= 0 && dup2(STDERR_FILENO, STDOUT_FILENO) >= 0)
                video = fdopen(fd, "wb");
            if (!video && fd >= 0) close(fd);
        } else video = fopen(argv[output], "wb");
        if (sound) wav = fopen(argv[output + 1], "wb");
    }
    ok = ok && (!render || (video && (!sound || wav))) && setup(argv[2], map, render || preview, sound);
    if (ok && (record || replay)) {
        uint32_t signature;
        ok = G_NetSignature(map, &signature);
        if (ok && replay && signature != playback.signature) {
            fprintf(stderr, "Demo map or initial state differs (%08x versus %08x)\n", signature, playback.signature);
            ok = false;
        }
        if (ok && record) {
            size_t length = strlen(argv[2]);
            ok = !strncmp(map, argv[2], length) && map[length] == '/' &&
                 G_BeginRecording(&recording, argv[5], map + length + 1, true, runtime, signature);
        }
    }
    ok = ok && run(video, wav, still, preview ? argv[output + 1] : NULL);
    if (record && ok) ok = G_EndRecording(&recording, duration);
    G_CloseDemo(&recording);
    G_CloseDemo(&playback);
    if (video && fclose(video)) ok = false;
    if (wav && fclose(wav)) ok = false;
    S_Shutdown();
    if (font) FT_Done_Face(font);
    if (font_library) FT_Done_FreeType(font_library);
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
