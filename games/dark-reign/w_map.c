#define _GNU_SOURCE
#include "engine.h"
#include "dark-reign.h"
#include "dr_assets.h"
#include "info.h"

#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define DEFAULT_DATA_ROOT "data/REIGN/dark"
#define DEFAULT_UNIT_SPR  "ucfcnst0.spr"

/* ── definition-file parser ─────────────────────────────────────────────── */

typedef struct { char *units; char *buildings; char *overlay; char *animate; char *effects; } Definitions;

static char *load_text_file(const char *path) {
    blob_t blob;
    if (!W_ReadFile(path, &blob)) return NULL;
    return (char *)blob.bytes;
}

static void replace_extension(char *dst, size_t dst_size, const char *path, const char *ext) {
    char copy[1024];
    /* snprintf destination and source must not overlap; glibc clears the output first. */
    snprintf(copy, sizeof(copy), "%s", path);
    char *dot = strrchr(copy, '.'), *slash = strrchr(copy, '/');
    if (dot && (!slash || dot > slash))
        snprintf(dot, sizeof(copy) - (size_t)(dot - copy), "%s", ext);
    else
        strncat(copy, ext, sizeof(copy) - strlen(copy) - 1);
    snprintf(dst, dst_size, "%s", copy);
}

static void copy_trimmed_token(char *dst, size_t dst_size, const char *src, size_t len) {
    while (len > 0 && isspace((unsigned char)*src)) { src++; len--; }
    while (len > 0 && isspace((unsigned char)src[len-1])) len--;
    if (len >= dst_size) len = dst_size - 1;
    memcpy(dst, src, len); dst[len] = '\0';
}

static const char *find_case_insensitive_n(const char *haystack, size_t haystack_len,
                                           const char *needle) {
    if (!haystack || !needle || !needle[0]) return haystack;
    size_t needle_len = strlen(needle);
    if (needle_len > haystack_len) return NULL;
    for (size_t i = 0; i + needle_len <= haystack_len; ++i)
        if (strncasecmp(haystack + i, needle, needle_len) == 0) return haystack + i;
    return NULL;
}

static bool is_commented_call(const char *body_start, const char *hit) {
    const char *p = hit;
    while (p > body_start && p[-1] != '\n' && p[-1] != '\r') p--;
    while (p < hit) { if (*p == ';') return true; p++; }
    return false;
}

static void scn_path_from_map(const char *map_path, char *scn_path,
                                         size_t scn_path_size) {
    if (!map_path || !scn_path || scn_path_size == 0) return;
    snprintf(scn_path, scn_path_size, "%s", map_path);
    size_t len = strlen(scn_path);
    if (len >= 4 && strcasecmp(scn_path + len - 4, ".SCN") == 0) return;
    if (len >= 11 && strcasecmp(scn_path + len - 11, "/TACTICS.MM") == 0) {
        char *slash = strrchr(scn_path, '/');
        if (!slash || slash == scn_path) {
            replace_extension(scn_path, scn_path_size, scn_path, ".SCN");
            return;
        }
        *slash = '\0';
        char *parent = strrchr(scn_path, '/');
        const char *stem = parent ? parent + 1 : scn_path;
        char rebuilt[1024];
        if (parent) {
            *parent = '\0';
            snprintf(rebuilt, sizeof(rebuilt), "%s/%s/%s.SCN", scn_path, stem, stem);
        } else {
            snprintf(rebuilt, sizeof(rebuilt), "%s/%s.SCN", stem, stem);
        }
        snprintf(scn_path, scn_path_size, "%s", rebuilt);
        return;
    }
    replace_extension(scn_path, scn_path_size, scn_path, ".SCN");
}

static void mm_path_from_map(const char *map_path, char *mm_path,
                                        size_t mm_path_size) {
    if (!map_path || !mm_path || mm_path_size == 0) return;
    snprintf(mm_path, mm_path_size, "%s", map_path);
    size_t len = strlen(mm_path);
    if (len >= 3 && strcasecmp(mm_path + len - 3, ".MM") == 0) return;
    char *slash = strrchr(mm_path, '/');
    if (!slash) return;
    slash[1] = '\0';
    strncat(mm_path, "TACTICS.MM", mm_path_size - strlen(mm_path) - 1);
}

static void map_path_from_scn(const char *scn_path, char *map_path,
                                         size_t map_path_size) {
    if (!scn_path || !map_path || map_path_size == 0) return;
    snprintf(map_path, map_path_size, "%s", scn_path);
    replace_extension(map_path, map_path_size, map_path, ".MAP");
}

static void root_from_map(const char *map_path, char *root, size_t root_size) {
    const char *scenario = strcasestr(map_path, "/scenario/");
    if (!scenario) { snprintf(root, root_size, "%s", DEFAULT_DATA_ROOT); return; }
    size_t len = (size_t)(scenario - map_path);
    if (len >= root_size) len = root_size - 1;
    memcpy(root, map_path, len); root[len] = '\0';
}

/* Shadowhand supplies separate tables. Do not apply their adjustments to
 * the base campaign or custom maps sharing the same installation. */
bool DR_ExpansionMission(const char *path) {
    const char *name = path ? strcasestr(path, "/scenario/FIXED/") : NULL;
    if (!name) return false;
    name += strlen("/scenario/FIXED/");
    if (!strncasecmp(name, "FGX", 3)) name += 3;
    else if (!strncasecmp(name, "SH", 2)) name += 2;
    else return false;
    return name[0] >= '1' && name[0] <= '7' && name[1] == '/';
}

/* SetSide(4) and SetSide(5) are the Xenite and Shadowhand definitions.
 * Some bonus and multiplayer scenarios use these teams outside FIXED. */
static bool expansion_scenario(const char *path, const char *text) {
    if (DR_ExpansionMission(path)) return true;
    for (const char *p = text; p && (p = strstr(p, "SetTeamSide(")); ++p) {
        const char *side = p + strlen("SetTeamSide(");
        if ((side[0] == '4' || side[0] == '5') && side[1] == ')' && !is_commented_call(text, p)) return true;
    }
    return false;
}

static char *definition_file(const char *root, const char *name, bool expansion) {
    char path[1024];
    if (expansion) {
        M_PathJoin(path, sizeof(path), root, M_va("deftxtex/%s", name));
        char *data = DR_FileAvailable(path) ? load_text_file(path) : NULL;
        if (data) return data;
    }
    M_PathJoin(path, sizeof(path), root, M_va("deftxt/%s", name));
    return load_text_file(path);
}

/* FGX3 and Tribewar define FGXGrendelRider2 and GrayGrendel only in
 * their own complete Units.txt. Leave the base missions' tables alone. */
static char *unit_definitions(const char *root, const char *map_path, bool expansion) {
    if (expansion && (DR_ExpansionMission(map_path) || strcasestr(map_path, "/scenario/MISSION/"))) {
        const char *slash = strrchr(map_path, '/');
        const char *path = M_va("%.*s/Units.txt", (int)(slash - map_path), map_path);
        char *data = path && DR_FileAvailable(path) ? load_text_file(path) : NULL;
        if (data) return data;
    }
    return definition_file(root, "UNITS.TXT", expansion);
}

static void load_definitions(const char *map_path, const char *text, Definitions *defs) {
    memset(defs, 0, sizeof(*defs));
    char root[1024];
    root_from_map(map_path, root, sizeof(root));
    bool expansion = expansion_scenario(map_path, text);
    defs->units = unit_definitions(root, map_path, expansion);
    defs->buildings = definition_file(root, "BUILD.TXT", expansion);
    defs->overlay = definition_file(root, "OVERLAY.TXT", expansion);
    defs->animate = definition_file(root, "ANIMATE.TXT", expansion);
    defs->effects = definition_file(root, "OVLEFF.TXT", expansion);
}

static void free_definitions(Definitions *defs) {
    free(defs->units); free(defs->buildings); free(defs->overlay); free(defs->animate);
    free(defs->effects);
    memset(defs, 0, sizeof(*defs));
}

static bool find_definition_block(const char *text, const char *define_call,
                                             const char *type_name, const char **body,
                                             size_t *body_len) {
    if (!text) return false;
    const char *cursor = text;
    while ((cursor = strcasestr(cursor, define_call)) != NULL) {
        const char *open  = strchr(cursor, '(');
        const char *close = open ? strchr(open + 1, ')') : NULL;
        if (!open || !close) { cursor += strlen(define_call); continue; }
        char candidate[96];
        copy_trimmed_token(candidate, sizeof(candidate), open + 1, (size_t)(close - open - 1));
        if (strcasecmp(candidate, type_name) == 0) {
            const char *brace = strchr(close + 1, '{');
            if (!brace) return false;
            int depth = 0;
            for (const char *p = brace; *p; ++p) {
                if (*p == '{') depth++;
                else if (*p == '}') { if (--depth == 0) { *body = brace + 1; *body_len = (size_t)(p - (brace+1)); return true; } }
            }
            return false;
        }
        cursor = close + 1;
    }
    return false;
}

static bool find_call_arg(const char *body, size_t body_len, const char *call,
                                     char *dst, size_t dst_size) {
    const char *cursor = body;
    size_t remaining = body_len;
    while (remaining > 0) {
        const char *hit = find_case_insensitive_n(cursor, remaining, call);
        if (!hit) return false;
        if (!is_commented_call(body, hit)) {
            const char *open = strchr(hit, '(');
            if (open && open < body + body_len) {
                const char *arg = open + 1;
                while (arg < body + body_len && isspace((unsigned char)*arg)) arg++;
                const char *end = arg;
                while (end < body + body_len && *end != ')' && !isspace((unsigned char)*end)) end++;
                if (end > arg) { copy_trimmed_token(dst, dst_size, arg, (size_t)(end-arg)); return dst[0] != '\0'; }
            }
        }
        const char *next = hit + strlen(call);
        remaining = (size_t)((body + body_len) - next);
        cursor = next;
    }
    return false;
}

static int find_call_args(const char *body, size_t body_len, const char *call,
                                     char args[][32], int max_args) {
    if (!body || !call || !args || max_args <= 0) return 0;
    const char *hit = find_case_insensitive_n(body, body_len, call);
    if (!hit) return 0;
    const char *end = body + body_len;
    const char *cursor = hit + strlen(call);
    while (cursor < end && *cursor != '(') cursor++;
    if (cursor >= end) return 0;
    cursor++;

    int count = 0;
    while (cursor < end && *cursor != ')' && count < max_args) {
        while (cursor < end && isspace((unsigned char)*cursor)) cursor++;
        if (cursor >= end || *cursor == ')') break;
        const char *start = cursor;
        while (cursor < end && *cursor != ')' && !isspace((unsigned char)*cursor)) cursor++;
        if (cursor > start) {
            copy_trimmed_token(args[count], 32, start, (size_t)(cursor - start));
            if (args[count][0] != '\0') count++;
        }
    }
    return count;
}

/* The retail definitions and info.c share the SetType / doomednum key.
 * Retain the actual filenames and order from each game's definition file. */
bool DR_ReadVoices(const char *root, const char *map_path, dr_voice_t *voices) {
    char scn_path[1024];
    scn_path_from_map(map_path, scn_path, sizeof(scn_path));
    char *scene = DR_FileAvailable(scn_path) ? load_text_file(scn_path) : NULL;
    bool expansion = expansion_scenario(map_path, scene);
    free(scene);
    for (int building = 0; building < 2; ++building) {
        const char *tag = building ? "DefineBuildingType" : "DefineUnitType";
        char *text = building ? definition_file(root, "BUILD.TXT", expansion) : unit_definitions(root, map_path, expansion);
        if (!text) continue;
        for (const char *p = text; (p = strcasestr(p, tag)); ) {
            char name[96], type[32];
            const char *body;
            size_t size;
            p += strlen(tag);
            if (is_commented_call(text, p) || sscanf(p, "(%95[^)]", name) != 1 ||
                !find_definition_block(text, tag, name, &body, &size) ||
                !find_call_arg(body, size, "SetType", type, sizeof(type))) continue;
            int id = atoi(type);
            if (id <= 0) continue;
            for (int i = 1; i < NUMMOBJTYPES; ++i) {
                if (mobjinfo[i].doomednum != id) continue;
                dr_voice_t *voice = &voices[i];
                find_call_args(body, size, "SetSelectSounds", voice->select, 4);
                find_call_args(body, size, "SetResponseSounds", voice->reply, 4);
                find_call_arg(body, size, "SetDeathSfx", voice->death, sizeof(voice->death));
            }
        }
        free(text);
    }
    return expansion;
}

static bool resolve_animation_sprite(const Definitions *defs,
                                                const char *animation_name,
                                                char *sprite_name, size_t sprite_name_size) {
    const char *body = NULL; size_t body_len = 0;
    if (!find_definition_block(defs->animate, "DefineAnimationType",
                                          animation_name, &body, &body_len)) return false;
    return find_call_arg(body, body_len, "SetSprite", sprite_name, sprite_name_size);
}

static bool load_mission(const char *path, const char *text, level_t *map) {
    dr_mission_t *mission = calloc(1, sizeof(*mission) +
        (size_t)gameinfo->mobj_type_count * sizeof(ivec2_t));
    if (!mission) return false;
    for (int i = 0; i < gameinfo->mobj_type_count; ++i)
        mission->bays[i] = (ivec2_t){-1, -1};
    const char *tech = strstr(text, "SetTechLevel(");
    if (tech) sscanf(tech, "SetTechLevel(%d", &mission->tech_level);
    Definitions defs;
    load_definitions(path, text, &defs);
    const char *sources[] = {defs.units, defs.buildings};
    for (int source = 0; source < 2; ++source) {
        const char *tag = source ? "DefineBuildingType" : "DefineUnitType";
        const char *p = sources[source];
        while (p && (p = strstr(p, tag))) {
            char name[96], type[32], required[32];
            const char *body;
            size_t size;
            p += strlen(tag);
            if (sscanf(p, "(%95[^)]", name) != 1 ||
                !find_definition_block(sources[source], tag, name, &body, &size) ||
                !find_call_arg(body, size, "SetType", type, sizeof(type))) continue;
            int id = atoi(type);
            char bay[2][32];
            if (source && find_call_args(body, size, "SetBay", bay, 2) == 2) {
                for (int i = 1; i < gameinfo->mobj_type_count; ++i)
                    if (gameinfo->mobjinfo[i].doomednum == id)
                        mission->bays[i] = (ivec2_t){atoi(bay[0]), atoi(bay[1])};
            }
            if (!G_ModelProductByUIId(NULL, id)) continue;
            if (mission->product_count == 64) continue;
            int i = mission->product_count++;
            mission->products[i].type = id;
            if (find_call_arg(body, size, "SetTechLevel", required, sizeof(required)))
                mission->products[i].tech_level = atoi(required);
        }
    }
    free_definitions(&defs);
    map->mission = mission;
    map->destroy_mission = free;
    return true;
}

typedef struct {
    const char *type_name, *sprite_name, *shadow_name;
    isize2_t footprint;
    bool solid;
} DecorationSpec;

#define DECORATION_SPEC(type, sprite, shadow, width, height, is_solid) \
    { type, sprite, shadow, { width, height }, is_solid }

static const DecorationSpec DARK_REIGN_DECORATION_SPECS[] = {
    DECORATION_SPEC("clif1", "aoclf000.spr", "aoclf0sh.spr", 1, 4, true),
    DECORATION_SPEC("clif2", "aoclf001.spr", "aoclf1sh.spr", 1, 3, true),
    DECORATION_SPEC("clif3", "aoclf002.spr", "aoclf2sh.spr", 1, 3, true),
    DECORATION_SPEC("clif4", "aoclf003.spr", "aoclf3sh.spr", 3, 4, true),
    DECORATION_SPEC("clif5", "aoclf004.spr", "aoclf4sh.spr", 3, 5, true),
    DECORATION_SPEC("clif6", "aoclf005.spr", "aoclf5sh.spr", 3, 3, true),
    DECORATION_SPEC("plnt1", "aopln000.spr", "aopln0sh.spr", 1, 1, false),
    DECORATION_SPEC("plnt2", "aopln001.spr", "aopln1sh.spr", 1, 1, false),
    DECORATION_SPEC("plnt3", "aopln002.spr", "aopln2sh.spr", 1, 1, false),
    DECORATION_SPEC("rock1", "aoroc000.spr", "aoroc0sh.spr", 1, 1, true),
    DECORATION_SPEC("rock2", "aoroc001.spr", "aoroc1sh.spr", 1, 1, true),
    DECORATION_SPEC("rock3", "aoroc002.spr", "aoroc2sh.spr", 1, 1, true),
    DECORATION_SPEC("rock4", "aoroc003.spr", "aoroc3sh.spr", 3, 3, true),
    DECORATION_SPEC("rock5", "aoroc004.spr", "aoroc4sh.spr", 3, 3, true),
    DECORATION_SPEC("rock6", "aoroc005.spr", "aoroc5sh.spr", 3, 3, true),
    DECORATION_SPEC("tree1", "aotre000.spr", "aotre0sh.spr", 1, 1, true),
    DECORATION_SPEC("tree2", "aotre001.spr", "aotre1sh.spr", 1, 1, true),
    DECORATION_SPEC("tree3", "aotre002.spr", "aotre2sh.spr", 1, 1, true),
    DECORATION_SPEC("tree4", "aotre003.spr", "aotre3sh.spr", 1, 1, true),
    DECORATION_SPEC("tree5", "aotre004.spr", "aotre4sh.spr", 1, 1, true),
    DECORATION_SPEC("tree6", "aotre005.spr", "aotre5sh.spr", 1, 1, true),
    DECORATION_SPEC("rubble1", "aorub000.spr", "aorub0sh.spr", 1, 1, false),
    DECORATION_SPEC("rubble2", "aorub001.spr", "aorub1sh.spr", 1, 1, false),
    DECORATION_SPEC("rubble3", "aorub002.spr", "aorub2sh.spr", 1, 1, false),
    DECORATION_SPEC("water1", "aowtr000.spr", "aowtr0sh.spr", 1, 1, false),
    DECORATION_SPEC("water2", "aowtr001.spr", "aowtr1sh.spr", 1, 1, false),
    DECORATION_SPEC("water3", "aowtr002.spr", "aowtr2sh.spr", 1, 1, false),
    DECORATION_SPEC("impww", "ncwel1l0.spr", "", 3, 3, false),
    DECORATION_SPEC("impmn", "ncmin1l0.spr", "", 3, 3, false),
};

#undef DECORATION_SPEC

typedef struct {
    char sprite_name[32], sprite2_name[32], sprite3_name[32], shadow_name[32];
    isize2_t footprint;
    bool solid;
    bool center_anchor;
    bool has_sprite_pivot;
    ivec2_t sprite_pivot;
    int frame_index;
    const char *effects; /* Borrowed, validated OVLEFF cell pairs. */
} VisualSpec;

static bool resolve_effects(const Definitions *defs, const char *sprite, VisualSpec *out) {
    const char *p = defs->effects;
    while (p && (p = strstr(p, "DefineOvlEffect("))) {
        char name[64];
        isize2_t size;
        int used = 0;
        p += strlen("DefineOvlEffect(");
        if (sscanf(p, "%63s %d %d) {%n", name, &size.w, &size.h, &used) != 3 ||
            !used || strcasecmp(name, sprite)) continue;
        if (size.w <= 0 || size.h <= 0 || size.w > 512 || size.h > 512) return false;
        const char *cells = p + used;
        p = cells;
        for (int i = 0; i < size.w * size.h; ++i) {
            int effect, altitude;
            used = 0;
            if (sscanf(p, "%d %d%n", &effect, &altitude, &used) != 2 || !used ||
                (effect != -1 && effect != 2 && effect != 3)) return false;
            p += used;
        }
        while (isspace((unsigned char)*p)) ++p;
        if (*p != '}') return false;
        out->footprint = size;
        out->effects = cells;
        return true;
    }
    return false;
}

static void apply_effects(level_t *map, const VisualSpec *spec, ivec2_t origin) {
    const char *p = spec->effects;
    for (int y = 0; y < spec->footprint.h; ++y)
        for (int x = 0; x < spec->footprint.w; ++x) {
            int effect = spec->solid ? 3 : -1;
            if (p) {
                int altitude, used;
                if (sscanf(p, "%d %d%n", &effect, &altitude, &used) != 2) return;
                p += used;
            }
            ivec2_t cell = ivec2_add(origin, (ivec2_t){x, y});
            if (effect != -1 && L_Contains(map, cell.x, cell.y)) {
                int index = L_Index(map, cell.x, cell.y);
                map->blocked[index] = effect == 3;
                if (map->cell_solid) map->cell_solid[index] = effect == 3;
                if (map->cell_effect) map->cell_effect[index] = effect >= 0 && effect < 8 ? (uint8_t)effect : 255;
            }
        }
}

static bool visual_from_static(const char *type_name, VisualSpec *out) {
    size_t count = sizeof(DARK_REIGN_DECORATION_SPECS) / sizeof(DARK_REIGN_DECORATION_SPECS[0]);
    for (size_t i = 0; i < count; ++i) {
        if (strcasecmp(DARK_REIGN_DECORATION_SPECS[i].type_name, type_name) == 0) {
            snprintf(out->sprite_name, sizeof(out->sprite_name), "%s", DARK_REIGN_DECORATION_SPECS[i].sprite_name);
            snprintf(out->shadow_name, sizeof(out->shadow_name), "%s", DARK_REIGN_DECORATION_SPECS[i].shadow_name);
            out->footprint = DARK_REIGN_DECORATION_SPECS[i].footprint;
            out->solid = DARK_REIGN_DECORATION_SPECS[i].solid;
            return true;
        }
    }
    return false;
}

static bool resolve_unit_visual(const Definitions *defs, const char *type_name,
                                           VisualSpec *out) {
    memset(out, 0, sizeof(*out));
    const char *body = NULL; size_t body_len = 0;
    if (!find_definition_block(defs->units, "DefineUnitType", type_name, &body, &body_len))
        return visual_from_static(type_name, out);
    if (!find_call_arg(body, body_len, "SetImage", out->sprite_name, sizeof(out->sprite_name)))
        return false;
    find_call_arg(body, body_len, "SetShadowImage", out->shadow_name, sizeof(out->shadow_name));
    out->footprint = (isize2_t){ 1, 1 };
    out->solid = false;
    return true;
}

static bool is_resource_node(const char *type_name) {
    return strcasecmp(type_name, "impmn") == 0 ||
           strcasecmp(type_name, "impww") == 0;
}

static bool resolve_building_visual(const Definitions *defs, const char *type_name,
                                                VisualSpec *out) {
    memset(out, 0, sizeof(*out));
    const char *body = NULL; size_t body_len = 0;
    if (!find_definition_block(defs->buildings, "DefineBuildingType", type_name, &body, &body_len))
        return visual_from_static(type_name, out);
    char images[3][32] = {{ 0 }};
    if (find_call_args(body, body_len, "SetBuildingImages", images, 3) < 2)
        return false;

    /* Completed Dark Reign buildings are composites. The terrain archive
       supplies the ground underlay while the shared archive supplies the body
       and top layer, even though the underlay and body reuse a basename. */
    snprintf(out->sprite_name, sizeof(out->sprite_name), "tileset|%s", images[0]);
    snprintf(out->sprite2_name, sizeof(out->sprite2_name), "base|%s", images[0]);
    snprintf(out->sprite3_name, sizeof(out->sprite3_name), "base|%s", images[1]);
    char shadow[32] = { 0 };
    if (find_call_arg(body, body_len, "SetShadowImage", shadow, sizeof(shadow)))
        snprintf(out->shadow_name, sizeof(out->shadow_name), "base|%s", shadow);

    if (!resolve_effects(defs, images[0], out)) return false;
    /* Resource nodes are vents, not garrisoned buildings: harvesters walk
       into them to reach the attachment point at the centre of the
       footprint. */
    out->solid = !is_resource_node(type_name);
    /* AddBuildingAt coordinates identify the top-left of Dark Reign's authored
       RSPR canvas.  They are not the top-left of a collision footprint.  The
       canvas sizes (for example 144x120 for the bridge and 120x144 for the FG
       HQ) deliberately include the structure's complete placement envelope. */
    out->has_sprite_pivot = true;
    out->sprite_pivot = (ivec2_t){ 0, 0 };
    out->frame_index = 1;
    return true;
}

static uint16_t building_actor(const Definitions *defs, const char *name) {
    const char *body;
    size_t size;
    char type[32];
    if (!find_definition_block(defs->buildings, "DefineBuildingType", name, &body, &size) ||
        !find_call_arg(body, size, "SetType", type, sizeof(type))) return 0;
    for (int i = 1; i < gameinfo->mobj_type_count; ++i)
        if (gameinfo->mobjinfo[i].doomednum == atoi(type)) return i;
    return 0;
}

bool DR_BuildingImages(const char *root, const char *sprite, char images[3][32]) {
    char path[1024];
    M_PathJoin(path, sizeof(path), root, "deftxt/BUILD.TXT");
    char *text = load_text_file(path);
    if (!text) return false;
    bool found = false;
    for (char *p = text; (p = strstr(p, "SetBuildingImages(")); ++p) {
        if (find_call_args(p, strlen(p), "SetBuildingImages", images, 3) == 3 &&
            !strcasecmp(images[0], sprite)) { found = true; break; }
    }
    free(text);
    return found;
}

static bool resolve_thing_visual(const Definitions *defs, const char *type_name,
                                            VisualSpec *out) {
    memset(out, 0, sizeof(*out));
    if (visual_from_static(type_name, out)) return true;
    const char *body = NULL; size_t body_len = 0;
    if (!find_definition_block(defs->overlay, "DefineThingType", type_name, &body, &body_len))
        return false;
    char animation[64] = { 0 };
    if (!find_call_arg(body, body_len, "SetThingImage", animation, sizeof(animation)) ||
        !resolve_animation_sprite(defs, animation, out->sprite_name, sizeof(out->sprite_name)))
        return false;
    char shadow_animation[64] = { 0 };
    if (find_call_arg(body, body_len, "SetThingShadowImage", shadow_animation, sizeof(shadow_animation)))
        resolve_animation_sprite(defs, shadow_animation, out->shadow_name, sizeof(out->shadow_name));
    out->footprint = (isize2_t){ 1, 1 };
    out->solid = find_case_insensitive_n(body, body_len, "IsCrater") == NULL &&
                 find_case_insensitive_n(body, body_len, "NoEdit") == NULL;
    return true;
}

static int compare_map_decorations(const void *a, const void *b) {
    const mapdecoration_t *da = a, *db = b;
    int ya = da->cell.y + da->footprint.h, yb = db->cell.y + db->footprint.h;
    if (ya != yb) return ya - yb;
    return da->cell.x - db->cell.x;
}

static void add_dark_reign_decoration(level_t *map, const VisualSpec *spec,
                                      ivec2_t cell) {
    if (!spec || cell.x < 0 || cell.y < 0 || cell.x >= map->width || cell.y >= map->height ||
        map->decoration_count >= MAX_DECORATIONS) return;
    mapdecoration_t *dec = &map->decorations[map->decoration_count++];
    dec->cell = cell;
    dec->footprint = spec->footprint;
    dec->solid = spec->solid;
    dec->center_anchor = spec->center_anchor;
    dec->has_sprite_pivot = spec->has_sprite_pivot;
    dec->sprite_pivot = spec->sprite_pivot;
    dec->frame_index = spec->frame_index;
    dec->frame2_index = spec->frame_index;
    dec->frame3_index = spec->frame_index;
    snprintf(dec->sprite_name, sizeof(dec->sprite_name), "%s", spec->sprite_name);
    snprintf(dec->sprite2_name, sizeof(dec->sprite2_name), "%s", spec->sprite2_name);
    snprintf(dec->sprite3_name, sizeof(dec->sprite3_name), "%s", spec->sprite3_name);
    snprintf(dec->shadow_name, sizeof(dec->shadow_name), "%s", spec->shadow_name);
    apply_effects(map, spec, cell);
}

static void load_dark_reign_decorations(const char *map_path, char *text, level_t *map) {
    Definitions defs;
    load_definitions(map_path, text, &defs);
    char *cursor = text;
    while (map->decoration_count < MAX_DECORATIONS) {
        char *thing_hit    = strstr(cursor, "AddThingAt(");
        char *building_hit = strstr(cursor, "AddBuildingAt(");
        bool building = false;
        char *hit = thing_hit;
        if (building_hit && (!hit || building_hit < hit)) { hit = building_hit; building = true; }
        if (!hit) break;
        int object_id = 0, gx = 0, gy = 0;
        char type_name[64] = { 0 };
        int parsed = building ?
            sscanf(hit, "AddBuildingAt(%d %63[^ )] %d %d", &object_id, type_name, &gx, &gy) :
            sscanf(hit, "AddThingAt(%d %63[^ )] %d %d",    &object_id, type_name, &gx, &gy);
        if (parsed == 4) {
            (void)object_id;
            VisualSpec visual;
            bool resolved = building ?
                resolve_building_visual(&defs, type_name, &visual) :
                resolve_thing_visual(&defs, type_name, &visual);
            /* Resource nodes are vents rather than garrisoned buildings, so
               they fall through to the passable decoration below instead of
               marking the pit footprint blocked. */
            if (resolved && building && !is_resource_node(type_name) &&
                building_actor(&defs, type_name)) {
                apply_effects(map, &visual, (ivec2_t){gx, gy});
            } else if (resolved) add_dark_reign_decoration(map, &visual, (ivec2_t){ gx, gy });
            else if (!resolved) fprintf(stderr, "warning: unresolved Dark Reign %s type %s\n",
                         building ? "building" : "thing", type_name);
        }
        cursor = hit + (building ? strlen("AddBuildingAt(") : strlen("AddThingAt("));
    }
    free_definitions(&defs);
    qsort(map->decorations, (size_t)map->decoration_count, sizeof(mapdecoration_t),
          compare_map_decorations);
}

/* Default taelon amount and harvest rate per mine.  The BUILD.TXT definition
   lists SetResource(1 1 500 40) but does not encode per-scenario deposits; we
   use a fixed baseline that matches the original game's economy pacing.
   Water extractors use the native SetResource(0 20 10000 10000) values. */
#define TAELON_MINE_AMOUNT 3000
#define TAELON_MINE_RATE   20
#define WATER_WELL_AMOUNT  10000
#define WATER_WELL_RATE    20

static void load_dark_reign_resource_vents(char *text, level_t *map) {
    const char *tag = "AddBuildingAt(";
    char *cursor = text;
    while (1) {
        char *hit = strstr(cursor, tag);
        if (!hit) break;
        int object_id = 0, gx = 0, gy = 0;
        char type_name[64] = { 0 };
        if (sscanf(hit, "AddBuildingAt(%d %63[^ )] %d %d",
                   &object_id, type_name, &gx, &gy) == 4 &&
            (strcasecmp(type_name, "impmn") == 0 ||
             strcasecmp(type_name, "impww") == 0) &&
            L_Contains(map, gx, gy)) {
            (void)object_id;
            resourcevent_t *vents = realloc(map->resource_vents,
                (size_t)(map->resource_vent_count + 1) * sizeof(resourcevent_t));
            if (vents) {
                map->resource_vents = vents;
                bool water = strcasecmp(type_name, "impww") == 0;
                /* attach to the centre of the 3x3 extractor with no initial occupant */
                vents[map->resource_vent_count++] = (resourcevent_t){
                    .cell          = {gx, gy},
                    .attachment    = {FIXED_FROM_INT(gx) + FIXED_LIT(1.5), FIXED_FROM_INT(gy) + FIXED_LIT(1.5)},
                    .footprint     = {3, 3},
                    .amount        = water ? WATER_WELL_AMOUNT : TAELON_MINE_AMOUNT,
                    .rate          = water ? WATER_WELL_RATE : TAELON_MINE_RATE,
                    .active        = true,
                    .resource_type = water ? 0 : 1
                };
            }
        }
        cursor = hit + strlen(tag);
    }
}

static void load_dark_reign_team_credits(char *text, level_t *map) {
    int current_team = -1;
    for (char *line = text; line && *line;) {
        char *next = strpbrk(line, "\r\n");
        if (next) {
            char nl = *next;
            *next++ = '\0';
            if (nl == '\r' && *next == '\n') next++;
        }
        while (isspace((unsigned char)*line)) line++;
        int team = -1;
        int credit = 0;
        if (sscanf(line, "SetTeam(%d", &team) == 1) {
            current_team = team;
        } else if (current_team >= 0 && current_team < 8 &&
                   sscanf(line, "SetCredit(%d", &credit) == 1) {
            map->player_resources[current_team][0] = credit;
        } else if (current_team == consoleplayer) {
            int world_x = 0, world_y = 0;
            if (sscanf(line, "SetStartLocation(%d %d", &world_x, &world_y) == 2) {
                /* Dark Reign stores scenario starts in world pixels. */
                map->has_camera = true;
                map->camera = (fvec2_t){
                    (float)world_x / 24.0f,
                    (float)world_y / 24.0f,
                };
            }
        }
        line = next;
    }
}

/* ── tileset detection ──────────────────────────────────────────────────── */

static void detect_tileset_from_mm(const char *map_path, char *tileset, size_t tileset_size) {
    strncpy(tileset, "BARREN", tileset_size - 1); tileset[tileset_size-1] = '\0';
    char mm_path[1024];
    mm_path_from_map(map_path, mm_path, sizeof(mm_path));
    blob_t blob;
    if (!DR_FileAvailable(mm_path) || !W_ReadFile(mm_path, &blob)) return;
    if (blob.size >= 28) {
        char raw[17]; memcpy(raw, blob.bytes + 12, 16); raw[16] = '\0';
        size_t n = strnlen(raw, sizeof(raw));
        while (n > 0 && isspace((unsigned char)raw[n-1])) raw[--n] = '\0';
        for (size_t i = 0; i < n; ++i) raw[i] = (char)toupper((unsigned char)raw[i]);
        if (n > 0) { strncpy(tileset, raw, tileset_size - 1); tileset[tileset_size-1] = '\0'; }
    }
    W_FreeFile(&blob);
}

static void detect_tileset_from_scn(char *text, char *tileset, size_t tileset_size) {
    const char *tag = "SetDefaultTerrain(";
    char *hit = strstr(text, tag);
    if (hit) {
        hit += strlen(tag);
        char *end = strchr(hit, ')');
        if (end && end > hit) {
            copy_trimmed_token(tileset, tileset_size, hit, (size_t)(end - hit));
            M_Upper(tileset);
        }
    }
}

/* ── edge transition renderer ───────────────────────────────────────────── */

typedef enum {
    EDGE_MATCH_BELOW,
    EDGE_MATCH_EQUAL,
} EdgeMatchType;

typedef struct {
    bool self_below;
    int set_type;
    EdgeMatchType northwest;
    EdgeMatchType north;
    EdgeMatchType west;
} EdgeMatchRule;

typedef struct {
    int layer;
    int frame;
} EdgeFrame;

static const EdgeMatchRule DARK_REIGN_EDGE_RULES[] = {
    { false, 36, EDGE_MATCH_BELOW, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL },
    { true,  37, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL },
    { true,  34, EDGE_MATCH_EQUAL, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW },
    { false, 35, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW },
    { false, 32, EDGE_MATCH_BELOW, EDGE_MATCH_BELOW, EDGE_MATCH_BELOW },
    { true,  33, EDGE_MATCH_BELOW, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL },
    { true,  31, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW },
    { true,  30, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW, EDGE_MATCH_BELOW },
    { false, 39, EDGE_MATCH_EQUAL, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW },
    { true,  38, EDGE_MATCH_EQUAL, EDGE_MATCH_EQUAL, EDGE_MATCH_EQUAL },
    { false, 40, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL, EDGE_MATCH_EQUAL },
    { false, 41, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL },
    { true,  43, EDGE_MATCH_BELOW, EDGE_MATCH_EQUAL, EDGE_MATCH_EQUAL },
    { false, 42, EDGE_MATCH_EQUAL, EDGE_MATCH_BELOW, EDGE_MATCH_BELOW },
};

static int terrain_type_from_frame(int frame) {
    if (frame < 8) return 15;
    if (frame < 128) return (frame - 8) / 8;
    return 0;
}

static int base_frame_for_type(int terrain_type, int variation) {
    variation &= 7;
    if (terrain_type == 15) return variation;
    return 8 + terrain_type * 8 + variation;
}

/* TRNEFF.TXT: DefineEffectType(Name speed slope) { SetEffect(terrain variant percent x) ... }.
 * Variant -1 is the terrain itself; terrain id 16 lists the overlay effects 0..7
 * (2 building bay, 3 solid, 5 slow passable...). The slope limit is kept for when
 * maps carry elevation; Dark Reign terrain here is flat. */
static int move_class_by_name(const char *name, size_t length) {
    static const struct { const char *name; int move_class; } classes[] = {
        {"Wheel", DR_MOVE_WHEEL}, {"Wheelf", DR_MOVE_WHEELF}, {"Wheela", DR_MOVE_WHEELA},
        {"Track", DR_MOVE_TRACK}, {"Foot", DR_MOVE_FOOT}, {"Hover", DR_MOVE_HOVER},
        {"Hovers", DR_MOVE_HOVERS}, {"Flying", DR_MOVE_FLYING},
        {"LeggedDroid", DR_MOVE_LEGGEDDROID},
    };
    for (size_t i = 0; i < sizeof(classes) / sizeof(*classes); ++i)
        if (strlen(classes[i].name) == length && !strncasecmp(classes[i].name, name, length))
            return classes[i].move_class;
    return 0;
}

static uint8_t clamp_percent(int value) { return (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value); }

static void load_terrain_speeds(const char *map_path, level_t *out) {
    char root[1024], path[1024];
    root_from_map(map_path, root, sizeof(root));
    M_PathJoin(path, sizeof(path), root, "deftxt/TRNEFF.TXT");
    char *text = load_text_file(path);
    if (!text) return;
    terrainspeeds_t *speeds = calloc(1, sizeof(*speeds));
    if (!speeds) { free(text); return; }
    speeds->class_count = DR_MOVE_COUNT;
    memset(speeds->terrain, 100, sizeof(speeds->terrain));
    memset(speeds->overlay, 100, sizeof(speeds->overlay));
    int current = 0;
    bool any = false;
    for (char *line = text; line && *line;) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        char *comment = strchr(line, ';');
        if (comment) *comment = '\0';
        char *call = strstr(line, "DefineEffectType(");
        if (call) {
            char *name = call + strlen("DefineEffectType(");
            size_t length = strcspn(name, " \t)");
            int base, slope;
            current = move_class_by_name(name, length);
            if (current && sscanf(name + length, "%d %d", &base, &slope) == 2) {
                speeds->max_slope[current] = clamp_percent(slope);
                any = true;
            }
        } else if (current && (call = strstr(line, "SetEffect("))) {
            int terrain, variant, percent, extra;
            if (sscanf(call, "SetEffect(%d %d %d %d", &terrain, &variant, &percent, &extra) >= 3) {
                if (terrain >= 0 && terrain < 16 && variant == -1)
                    speeds->terrain[current][terrain] = clamp_percent(percent);
                else if (terrain == 16 && variant >= 0 && variant < 8)
                    speeds->overlay[current][variant] = clamp_percent(percent);
            }
        }
        line = end ? end + 1 : NULL;
    }
    free(text);
    if (!any) { free(speeds); return; }
    out->speeds = speeds;
}

static bool terrain_is_blocked(int terrain_type) {
    /* The MAP record's third byte is the authored terrain/effect id.  In
       TRNEFF.TXT, 0 is liquid and 3 is impassable rock/wall.  Values 10..15
       are auto-ridge/rim variants; they are visual/elevation data, not
       blanket collision flags. */
    return terrain_type == 0 || terrain_type == 3;
}

static int edge_frame_for_template(int template_id) {
    if (template_id >= 226 && template_id <= 239) {
        return 1032 + (template_id - 226) * 4;
    }
    return template_id + 218;
}

static int neighbor_type(const level_t *map, int x, int y, int fallback) {
    if (!L_Contains(map, x, y)) return fallback;
    return terrain_type_from_frame(map->tile_ids[L_Index(map, x, y)]);
}

static bool rule_matches(EdgeMatchType match, int neighbor_type, int self_value) {
    if (match == EDGE_MATCH_BELOW) return neighbor_type < self_value;
    return neighbor_type >= self_value;
}

static void render_dark_reign_edges_for_cell(app_t *app, const level_t *map, const tileset_t *tileset,
                                             int x, int y, int dx, int dy) {
    int frame = map->tile_ids[L_Index(map, x, y)] % tileset->count;
    int self_type = terrain_type_from_frame(frame);
    int variation = frame < 8 ? frame : (frame - 8) & 7;
    int northwest_type = neighbor_type(map, x - 1, y - 1, self_type);
    int north_type = neighbor_type(map, x, y - 1, self_type);
    int west_type = neighbor_type(map, x - 1, y, self_type);
    int neighbor_types[3] = { northwest_type, north_type, west_type };
    int shim_type = -1;
    bool used[16] = { false };
    EdgeFrame edge_frames[32];
    int edge_frame_count = 0;

    irect_t whole = { 0, 0, tileset->tile_w, tileset->tile_h };
    irect_t dst = { dx, dy, tileset->tile_w, tileset->tile_h };

    for (size_t i = 0; i < sizeof(DARK_REIGN_EDGE_RULES) / sizeof(DARK_REIGN_EDGE_RULES[0]); ++i) {
        const EdgeMatchRule *rule = &DARK_REIGN_EDGE_RULES[i];
        EdgeMatchType matches[3] = { rule->northwest, rule->north, rule->west };
        int self_value = self_type;

        if (rule->self_below) {
            bool found_equal_neighbor = false;
            int lowest_equal = 256;
            for (int n = 0; n < 3; ++n) {
                if (matches[n] == EDGE_MATCH_EQUAL && neighbor_types[n] < lowest_equal) {
                    lowest_equal = neighbor_types[n];
                    found_equal_neighbor = true;
                }
            }
            if (found_equal_neighbor) {
                self_value = lowest_equal;
                if (self_value < 1 || self_value == self_type) continue;
            }
        }

        bool all_match = true;
        int lowest_match_value = -1;
        for (int n = 0; n < 3; ++n) {
            int neighbor_type = neighbor_types[n];
            if (!rule_matches(matches[n], neighbor_type, self_value)) {
                all_match = false;
                break;
            }
            if (matches[n] == EDGE_MATCH_BELOW) {
                if (!rule->self_below && (shim_type < 0 || neighbor_type < shim_type)) {
                    shim_type = neighbor_type;
                }
            } else if (neighbor_type >= 1 && (lowest_match_value < 0 || neighbor_type < lowest_match_value)) {
                lowest_match_value = neighbor_type;
            }
        }
        if (!all_match) continue;

        if (!rule->self_below && lowest_match_value > self_type) lowest_match_value = self_type;
        if (lowest_match_value < 0) lowest_match_value = self_type;
        if (lowest_match_value < 1 || lowest_match_value > 15 || used[lowest_match_value]) continue;
        used[lowest_match_value] = true;

        int template_id = rule->set_type + (lowest_match_value - 1) * 14;
        int edge_frame = edge_frame_for_template(template_id);
        if (edge_frame >= 0 && edge_frame < tileset->count &&
            edge_frame_count < (int)(sizeof(edge_frames) / sizeof(edge_frames[0]))) {
            edge_frames[edge_frame_count++] = (EdgeFrame){ lowest_match_value, edge_frame };
        }
    }

    if (shim_type >= 0 && shim_type != 15) {
        int shim_frame = base_frame_for_type(shim_type, variation);
        if (shim_frame >= 0 && shim_frame < tileset->count) {
            R_DrawTile(app, tileset, shim_frame, whole, dst);
        }
    }

    for (int i = 1; i < edge_frame_count; ++i) {
        EdgeFrame edge = edge_frames[i];
        int j = i - 1;
        while (j >= 0 && edge_frames[j].layer > edge.layer) {
            edge_frames[j + 1] = edge_frames[j];
            j--;
        }
        edge_frames[j + 1] = edge;
    }

    for (int i = 0; i < edge_frame_count; ++i) {
        R_DrawTile(app, tileset, edge_frames[i].frame, whole, dst);
    }
}

/* ── map loader ─────────────────────────────────────────────────────────── */

bool load_dark_map(const char *map_path, level_t *out) {
    memset(out, 0, sizeof(*out));
    blob_t blob;
    if (!W_ReadFile(map_path, &blob)) {
        char fallback_mm[1024];
        mm_path_from_map(map_path, fallback_mm, sizeof(fallback_mm));
        if (strcmp(fallback_mm, map_path) == 0 || !W_ReadFile(fallback_mm, &blob)) {
            return false;
        }
    }

    snprintf(out->map_path, sizeof(out->map_path), "%s", map_path);
    size_t map_len = strlen(map_path);
    if (map_len >= 4 && strcasecmp(map_path + map_len - 4, ".SCN") == 0) {
        char terrain_path[1024];
        map_path_from_scn(map_path, terrain_path, sizeof(terrain_path));
        blob_t map_blob;
        if (!W_ReadFile(terrain_path, &map_blob)) {
            fprintf(stderr, "failed to load sibling Dark Reign MAP terrain %s\n", terrain_path);
            W_FreeFile(&blob);
            return false;
        }
        W_FreeFile(&blob);
        blob = map_blob;
    }

    int width = 0;
    int height = 0;
    size_t record_count = 0;
    bool map_record_format = blob.size >= 20 && memcmp(blob.bytes, "MAP_", 4) == 0;
    if (map_record_format) {
        width  = read_i32_le(blob.bytes + 8);
        height = read_i32_le(blob.bytes + 12);
        record_count = (size_t)width * (size_t)height;
        if (width <= 0 || height <= 0 || width > 512 || height > 512 ||
            blob.size < 20 + record_count * 6) {
            fprintf(stderr, "%s has unsupported map dimensions\n", map_path);
            W_FreeFile(&blob); return false;
        }
    } else {
        if (blob.size < 12) {
            fprintf(stderr, "%s is not a supported Dark Reign map/MM file\n", map_path);
            W_FreeFile(&blob); return false;
        }
        width = read_i32_le(blob.bytes + 4);
        height = read_i32_le(blob.bytes + 8);
        record_count = (size_t)width * (size_t)height;
        if (width <= 0 || height <= 0 || width > 512 || height > 512 || record_count == 0) {
            fprintf(stderr, "%s has unsupported Dark Reign MM dimensions\n", map_path);
            W_FreeFile(&blob); return false;
        }
    }

    out->width  = width;
    out->height = height;
    out->tile_ids   = calloc(record_count, sizeof(uint16_t));
    out->blocked    = calloc(record_count, sizeof(uint8_t));
    out->cell_terrain = calloc(record_count, sizeof(uint8_t));
    out->cell_solid = calloc(record_count, sizeof(uint8_t));
    out->cell_effect = malloc(record_count);
    if (out->cell_effect) memset(out->cell_effect, 255, record_count);
    out->decorations = calloc(MAX_DECORATIONS, sizeof(mapdecoration_t));
    if (!out->tile_ids || !out->blocked || !out->decorations || !out->cell_terrain ||
        !out->cell_solid || !out->cell_effect) {
        W_FreeFile(&blob);
        P_FreeLevel(out);
        return false;
    }
    if (map_record_format) {
        const uint8_t *records = blob.bytes + 20;
        for (size_t i = 0; i < record_count; ++i) {
            const uint8_t *record = records + i * 6;
            uint8_t tile_byte = record[0], tile_variation = record[1];
            int terrain_type = record[2];
            uint8_t subindex  = (uint8_t)(tile_byte / 64);
            uint8_t variation = (uint8_t)(subindex * (tile_variation + 1));
            if (variation > 7) variation = 7;
            uint16_t frame = terrain_type == 15 ? variation :
                             (uint16_t)(8 + terrain_type * 8 + variation);
            out->tile_ids[i] = frame;
            out->blocked[i]  = terrain_is_blocked(terrain_type);
            out->cell_terrain[i] = (uint8_t)terrain_type;
            out->cell_solid[i] = terrain_type == 3;
        }
    } else {
        size_t terrain_offset = 0;
        if (blob.size >= 32) {
            int32_t maybe_offset = read_i32_le(blob.bytes + 28);
            if (maybe_offset >= 0 && (size_t)maybe_offset < blob.size) {
                terrain_offset = (size_t)maybe_offset;
            }
        }
        if (terrain_offset == 0) terrain_offset = 32;
        if (terrain_offset >= blob.size) terrain_offset = 0;
        const uint8_t *terrain = blob.bytes + terrain_offset;
        size_t terrain_bytes = blob.size - terrain_offset;
        size_t max_cells = terrain_bytes * 2;
        for (size_t i = 0; i < record_count; ++i) {
            uint8_t terrain_type = 15;
            if (i < max_cells) {
                uint8_t packed = terrain[i / 2];
                terrain_type = (i & 1u) == 0 ? (packed & 0x0fu) : ((packed >> 4) & 0x0fu);
            }
            uint8_t variation = (uint8_t)((i + (size_t)(i / width)) & 7u);
            uint16_t frame = terrain_type == 15 ? variation :
                             (uint16_t)(8 + terrain_type * 8 + variation);
            out->tile_ids[i] = frame;
            out->blocked[i]  = terrain_is_blocked(terrain_type);
            out->cell_terrain[i] = (uint8_t)terrain_type;
            out->cell_solid[i] = terrain_type == 3;
        }
    }
    load_terrain_speeds(map_path, out);
    detect_tileset_from_mm(map_path,  out->tileset_name, sizeof(out->tileset_name));
    out->render_capabilities |= MAP_RENDER_CAP_TERRAIN_TRANSITIONS;
    out->render_transitions = render_dark_reign_edges_for_cell;
    char scn_path[1024];
    scn_path_from_map(map_path, scn_path, sizeof(scn_path));
    char *text = load_text_file(scn_path);
    if (text) {
        if (!load_mission(map_path, text, out)) { free(text); W_FreeFile(&blob); return false; }
        detect_tileset_from_scn(text, out->tileset_name, sizeof(out->tileset_name));
        load_dark_reign_decorations(map_path, text, out);
        load_dark_reign_resource_vents(text, out);
        load_dark_reign_team_credits(text, out);
        free(text);
    }
    W_FreeFile(&blob);
    /* Game-setup teams ally their members (ChatPlayerTeamA..H). */
    dr_skirmish_t setup;
    if (DR_TakeSkirmish(map_path, &setup)) {
        out->player_teams = true;
        if (setup.credits > 0)
            for (int team = 0; team < 8; ++team) out->player_resources[team][0] = setup.credits;
        for (int a = 0; a < setup.count && a < 8; ++a) {
            out->sight.allies[a] |= UINT32_C(0x40000000) >> a;
            for (int b = 0; b < setup.count && b < 8; ++b)
                if (setup.slots[a].team && setup.slots[a].team == setup.slots[b].team)
                    out->sight.allies[a] |= UINT32_C(0x40000000) >> b;
        }
    }
    return true;
}

/* A side chosen in the game setup replaces the authored units with the
 * other faction's counterparts. */
static const char *side_unit(const char *type, int team) {
    static const char *const pairs[][2] = {
        {"FGConstructionCrew", "IMPConstructionCrew"}, {"FGFreedomFighter", "IMPStrikeMarine"},
        {"FGGroundTransporter", "ImpGroundTransporter"}, {"FGHoverTransporter", "ImpHoverTransporter"},
        {"FGMediumTank", "IMPPlasmaTank"},
    };
    const dr_skirmish_t *setup = DR_LevelSkirmish();
    if (!setup || team < 0 || team >= setup->count || setup->slots[team].side == DR_SIDE_DEFAULT) return type;
    int want = setup->slots[team].side == DR_SIDE_IMPERIUM;
    for (size_t i = 0; i < sizeof(pairs) / sizeof(*pairs); ++i)
        if (!strcasecmp(type, pairs[i][!want])) return pairs[i][want];
    return type;
}

/* Available and closed slots of a game setup start with nothing. */
static bool team_plays(int team) {
    const dr_skirmish_t *setup = DR_LevelSkirmish();
    if (!setup || team < 0 || team >= 8) return true;
    return team < setup->count && setup->slots[team].type != DR_SLOT_AVAILABLE &&
           setup->slots[team].type != DR_SLOT_CLOSED;
}

/* ── unit SCN parser ────────────────────────────────────────────────────── */

int load_dark_reign_initial_units(const char *map_path) {
    Definitions defs;
    char scn_path[1024];
    scn_path_from_map(map_path, scn_path, sizeof(scn_path));
    blob_t blob;
    if (!W_ReadFile(scn_path, &blob)) return 0;
    char *text = (char *)blob.bytes;
    load_definitions(map_path, text, &defs);

    int count = 0;
    bool has_player_unit = false;
    int current_team = 0;
    const char *team_tag = "SetDefaultTeam(";
    const char *unit_tag = "PutUnitAt(";
    char *cursor = text;
    while (true) {
        char *team_hit = strstr(cursor, team_tag);
        char *hit = strstr(cursor, unit_tag);
        char *building_hit = strstr(cursor, "AddBuildingAt(");
        bool building = building_hit && (!hit || building_hit < hit);
        if (building) hit = building_hit;
        if (team_hit && (!hit || team_hit < hit)) {
            int team = 0;
            if (sscanf(team_hit, "SetDefaultTeam(%d", &team) == 1) current_team = team;
            cursor = team_hit + strlen(team_tag);
            continue;
        }
        if (!hit) break;
        int object_id = 0, gx = 0, gy = 0;
        char unit_type[64] = { 0 };
        if (sscanf(hit, building ? "AddBuildingAt(%d %63[^ )] %d %d" :
                   "PutUnitAt(%d %63[^ )] %d %d", &object_id, unit_type, &gx, &gy) == 4) {
            (void)object_id;
            /* Resource nodes live in the vent list, not as building mobjs;
               spawning them would garrison neutral pits to whichever team
               the scenario parse happens to be tracking. */
            if (building && is_resource_node(unit_type)) {
                cursor = hit + strlen("AddBuildingAt("); continue;
            }
            uint16_t type = building ? building_actor(&defs, unit_type) : 0;
            if (building && !type) { cursor = hit + strlen("AddBuildingAt("); continue; }

            if (gx >= 0 && gy >= 0 && team_plays(current_team)) {
                mobj_t *unit = P_SpawnMobj(fixed3_zero(), type);
                if (!unit) break;
                unit->core.position = fixed3_from_fixed2(
                    building ? fixed2_from_cell((ivec2_t){ gx, gy }) : fixed2_cell_center((ivec2_t){ gx, gy }), 0);
                unit->owner = current_team >= 0 && current_team < 8 ?
                    (uint8_t)current_team : 1;
                unit->team = unit->owner;
                unit->allegiance = unit->owner == 0 ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
                if (!building && unit->owner == 0) has_player_unit = true;
                P_MobjSetSelected(unit, unit->owner == 0 && count == 0);
                if (!building) {
                    VisualSpec visual;
                    /* side_unit can return its input. Never pass the same
                     * buffer as source and destination of snprintf. */
                    const char *chosen = side_unit(unit_type, current_team);
                    if (resolve_unit_visual(&defs, chosen, &visual)) {
                        snprintf(unit->core.sprite_name,
                                 sizeof(unit->core.sprite_name), "%s", visual.sprite_name);
                    } else {
                        snprintf(unit->core.sprite_name,
                                 sizeof(unit->core.sprite_name), "%s", DEFAULT_UNIT_SPR);
                        fprintf(stderr, "warning: unresolved Dark Reign unit type %s\n", chosen);
                    }
                }
                count++;
            }
        }
        cursor = hit + strlen(building ? "AddBuildingAt(" : unit_tag);
    }

    /* Campaign maps may derive their opening freighter from a player's
       AssociatedUnit building declaration rather than PutUnitAt. Resolve that
       relationship through BUILD.TXT and place it at the scenario start. */
    if (!has_player_unit) {
        int team = -1;
        int start_x = 0, start_y = 0;
        bool have_start = false;
        char associated_type[64] = { 0 };
        for (char *line = text; line && *line;) {
            char *next = strpbrk(line, "\r\n");
            if (next) {
                char nl = *next;
                *next++ = '\0';
                if (nl == '\r' && *next == '\n') next++;
            }
            while (isspace((unsigned char)*line)) line++;
            int parsed_team = 0;
            if (sscanf(line, "SetTeam(%d", &parsed_team) == 1) team = parsed_team;
            if (sscanf(line, "SetStartLocation(%d %d", &start_x, &start_y) == 2)
                have_start = true;
            if (sscanf(line, "SetDefaultTeam(%d", &parsed_team) == 1) team = parsed_team;
            if (team == 0 && associated_type[0] == '\0') {
                int object_id = 0, gx = 0, gy = 0;
                char building_type[64] = { 0 };
                if (sscanf(line, "AddBuildingAt(%d %63[^ )] %d %d",
                           &object_id, building_type, &gx, &gy) == 4) {
                    (void)object_id; (void)gx; (void)gy;
                    const char *body = NULL;
                    size_t body_len = 0;
                    if (find_definition_block(defs.buildings, "DefineBuildingType",
                                                         building_type, &body, &body_len)) {
                        find_call_arg(body, body_len, "AssociatedUnit",
                                                 associated_type, sizeof(associated_type));
                    }
                }
            }
            line = next;
        }
        if (have_start && associated_type[0] != '\0') {
            mobj_t *unit = P_SpawnMobj(fixed3_zero(), 0);
            if (!unit) { W_FreeFile(&blob); free_definitions(&defs); return count; }
            unit->core.position = fixed3_from_fixed2((fixed2_t){
                (fixed_t)((int64_t)start_x * FIXED_ONE / 24),
                (fixed_t)((int64_t)start_y * FIXED_ONE / 24),
            }, 0);
            unit->speed = FIXED_LIT(4.5);
            unit->owner = 0;
            P_MobjSetSelected(unit, true);
            VisualSpec visual;
            if (resolve_unit_visual(&defs, associated_type, &visual)) {
                snprintf(unit->core.sprite_name, sizeof(unit->core.sprite_name),
                         "%s", visual.sprite_name);
                count++;
            } else {
                P_RemoveMobj(unit);
            }
        }
    }
    W_FreeFile(&blob); free_definitions(&defs);
    return count;
}
