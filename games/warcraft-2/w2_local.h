#ifndef OPEN_RTS_GAMES_WARCRAFT_2_W2_LOCAL_H
#define OPEN_RTS_GAMES_WARCRAFT_2_W2_LOCAL_H

#include "engine.h"
#include "warcraft-2.h"
#include "info.h"

#include <stddef.h>
#include <stdint.h>

/* Stratagus GetNextOrder counts the active task in the limit */
enum { W2_ORDER_LIMIT = 127 };
bool     W2_AutoCast(mobj_t *unit, int spell, bool computer);
uint32_t w2_order_hash(uint32_t hash);
size_t   w2_save_memory(uint8_t *out);
bool     w2_load_memory(const uint8_t *in, size_t bytes, bool apply);
void     w2_refresh_memory(void);
bool     w2_restore_session(const void *data, size_t size, const void *extra, size_t extra_size);
void     w2_apply_rally(mobj_t *unit, const mobj_t *producer);
bool     w2_scout(const mobj_t *unit);
bool     w2_idle(const mobj_t *unit);
bool     w2_producer(const mobj_t *unit);
int      w2_destinations(const mobj_t *unit, fixed2_t points[W2_ORDER_LIMIT]);
void     w2_ready_event(const mobj_t *unit);
void     w2_camera_event(const SDL_Event *event);
void     w2_camera_move(app_t *app, float dt, const Uint8 *keys);
bool     w2_control_key(app_t *app, mobj_t *const *units, int count, const SDL_KeyboardEvent *key);
mobj_t  *w2_selection_base(mobj_t *const *units, int count);
void     w2_filter_selection(mobj_t *const *units, int count, const mobj_t *base);
void     w2_select_all(mobj_t *const *units, int count);
bool     w2_additive_click(mobj_t *const *units, int count, const mobj_t *picked);
void     w2_select_type(app_t *app, mobj_t *const *units, int count, const mobj_t *picked, bool toggle);
/* contextual orders from the CD selection dispatcher */
void     w2_order_slots(mobj_t *const *units, int count, ivec2_t goal, bool wall, ivec2_t *slots);
void     w2_move_order(const ticcmd_t *cmd, mobj_t *const *units, int count, mobj_t *target);
void     w2_end_march(mobj_t *unit, ticorder_t next);
void     w2_tick_follow(mobj_t *unit);
bool     w2_return_to(mobj_t *unit, mobj_t *depot);
ivec2_t  w2_line_step(ivec2_t delta, int *error);
ivec2_t  w2_landing_cell(const mobj_t *ship, ivec2_t goal);
fixed2_t w2_transport_goal(const mobj_t *ship, fixed2_t goal);
bool     w2_exit_toward(const mobj_t *unit, const mobj_t *source, ivec2_t toward, fixed2_t *out);
bool     w2_landing_bay(const mobj_t *ship, ivec2_t node, const mobj_t *passenger, ivec2_t *cell);

/* CD 0x4340c, 0x44fc0 and MAINDAT 278 slots 2 and 5 */
enum { W2_SITE_STEP = 12, W2_ORDER_STEP = 5, W2_ORDER_START = 3 + 10 };
/* Stratagus executes at once, then waits five cycles between increments */
enum { W2_PRODUCTION_INTERVAL = RTS_TICRATE / 6 + 1 };
int  w2_order_progress(const production_t *queue);
void w2_advance_build(mobj_t *site, int ticks);
bool w2_site_reachable(const mobj_t *walker, ivec2_t cell, isize2_t foot);
/* Whether a footprint stands on the way between one of the owner's halls and its gold mine. */
bool w2_blocks_mining(int owner, ivec2_t cell, isize2_t foot);

#define W2_TILE_LOOKUP 0x9E0
/* Native special megatiles have no PUD slots. Append runtime slots. */
enum {
    W2_TILE_REMOVED_TREE = W2_TILE_LOOKUP,
    W2_TILE_TREE_TOP, W2_TILE_TREE_MIDDLE, W2_TILE_TREE_BOTTOM,
    /* Wargus "removed-rock" and "top/mid/bot-one-rock" specials; megatile numbers differ per era. */
    W2_TILE_REMOVED_ROCK, W2_TILE_ROCK_TOP, W2_TILE_ROCK_MIDDLE, W2_TILE_ROCK_BOTTOM,
    W2_TILE_COUNT,
};
/* Stratagus Speed is not cells per second. This divisor is an engine
 * presentation choice so a footman (Speed 10) walks at 1.25 cells/s. */
#define W2_SPEED_DIVISOR 8
#define W2_WALK_TICS 4
#define W2_ENTRY_LIMIT (16u * 1024u * 1024u)

typedef struct {
    uint8_t *data;
    size_t size;
} w2_blob_t;

typedef struct {
    uint8_t *file;
    size_t file_size;
    int count;
    uint32_t *offsets;
} w2_archive_t;

typedef struct {
    uint16_t x, y;
    uint8_t type, player;
    uint16_t data;
} w2_pud_unit_t;

typedef struct {
    int            era;
    int            ver;
    uint8_t        owners[16];
    uint8_t        sides[16];
    uint8_t        ai[16];
    w2_pud_unit_t *units;
    int            unit_count;
    int            view_player;
    w2_blob_t      programs;
    w2_step_t     *steps;
    uint32_t       animation_hash;
    uint16_t      *regions;
    uint32_t       region_digest;
    int            circle_cell;
} w2_pud_t;

bool w2_load_animations(w2_pud_t *pud, const w2_blob_t *bank);
void w2_free_animations(w2_pud_t *pud);
void w2_build_info(void);
extern const soundinfo_t w2_soundinfo;
void A_W2_Chop(mobj_t *actor);
void A_W2_Platform(mobj_t *actor);
void w2_init_products(void);

typedef struct {
    int used;
    int supply;
    int queued;
    int planned;
    int units;
    int buildings;
} w2_food_t;

enum { W2_MAX_UNITS = 200, W2_MAX_BUILDINGS = 200, W2_MAX_TOTAL = 400 };
enum { W2_NO_FOOD = 0x1b6, W2_NO_GOLD, W2_NO_WOOD, W2_NO_OIL, W2_UNIT_LIMIT = -1, W2_NO_EXIT = -2, W2_QUEUE_FULL = -3, W2_BUILDING_LIMIT = -4 };
enum { W2_SUBMIT_SURRENDER = 1 };

/* request the next synchronised roll only when the hit can do damage */
#define W2_ROLL_HIT UINT32_MAX
int       w2_hit_damage(int basic, int piercing, int armor, uint32_t roll);
w2_food_t w2_food(int owner);
int       w2_production_limit(int owner, int type);
void      w2_production_notice(int error);

/* MAINDAT 277 has eight conditions and byte variables at offsets 9..34 */
enum { W2_SCRIPT_COUNT = 83, W2_AI_VARIABLES = 26, W2_AI_DOMAINS = 3, W2_AI_ORDERS = 64 };
enum { W2_AI_GROUP_SIZE = 4, W2_AI_GROUP_COUNT = 5, W2_AI_WORKERS = 10, W2_AI_BUILD_LIMIT = 25 };
typedef struct {
    uint32_t wait;
    uint16_t pc;
    uint8_t  vars[W2_AI_VARIABLES];
} w2_script_t;

typedef struct {
    uint32_t    signature;
    w2_script_t player[AI_MAX_TEAMS];
} w2_scripts_t;

typedef struct {
    int  workers;
    int  forces[W2_AI_DOMAINS];
    bool yard;
    bool keep;
    bool castle;
    bool enemy_workers;
} w2_census_t;

void w2_scripts_load(w2_archive_t *archive, level_t *map);
bool w2_script_start(const w2_blob_t *bank, int id, w2_script_t *script);
bool w2_script_step(const w2_blob_t *bank, w2_script_t *script, const w2_census_t *census);
bool w2_script_tick(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count, bool think);
void w2_script_production(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count, bool think);
bool w2_scripts_restore(const w2_scripts_t *saved);
bool w2_product_is_site(const StaticProductDefinition *product);
void w2_ai_repairs(int owner, mobj_t *const *units, int count);
bool w2_flame_shielded(const mobj_t *unit);
int w2_area_priority(const mobj_t *caster, const mobj_t *target);

/* only fighters use this word as a one-based PUD cell index */
static inline bool w2_guarding(const mobj_t *unit) {
    return (unit->traits & (MF_MOBILE | MF_HARVESTER | MF_ATTACK)) == (MF_MOBILE | MF_ATTACK) && unit->w2.guard_post > 0;
}

/* fallback plans for data without the CD programs */
enum { W2_AI_LAND = 0, W2_AI_PASSIVE = 1, W2_AI_SEA = 25, W2_AI_AIR = 26 };
enum { W2_VARIANT_SEA, W2_VARIANT_AIR };
int  W2_AiScript(const level_t *map, int owner);
bool W2_EnemyByLand(const level_t *map, int owner);
bool w2_ai_dispatch(level_t *map, int owner, mobj_t *const *wave, int count, mobj_t *goal);
void w2_ai_tactics(level_t *map, int owner, mobj_t *const *units, int count);
enum {
    W2_FIELD_SHARDS = 11,
    W2_BLIZZARD_SHARD_DELAY = 16,
    W2_DECAY_SHARD_DELAY = 8,
};

typedef enum {
    W2_FX_ANIMATION,
    W2_FX_FLIGHT,
    W2_FX_RUNE_FIELD,
    W2_FX_ORBIT,
    W2_FX_WANDER,
    W2_FX_BURN,
    W2_FX_DECAY_FIELD,
    W2_FX_SPELL_LIGHT,
} w2_effect_run_t;

typedef struct {
    const char *name;
    int frames, sleep, speed, range, splash, impact, bounces;
    bool directional;
    w2_effect_run_t run;
    bool hit_strip;
    bool cd_hit_strip;
} w2_effect_t;
extern const w2_effect_t w2_effects[W2_FX_COUNT];
void w2_init_effect_states(void);
void w2_delay_effect(mobj_t *effect, int delay);
mobj_t *w2_spawn_effect(mobj_t *source, int kind, fixed3_t position);
bool w2_fire_projectile(mobj_t *source, mobj_t *target, int drain);
bool w2_fire_ground(mobj_t *source, fixed3_t point);
extern const int w2_spell_sounds[W2_SPELL_COUNT];
void w2_build_states(int pud, int phases);
int w2_pud_named(const char *name);

bool w2_archive_open(w2_archive_t *arc, const char *path);
void w2_archive_close(w2_archive_t *arc);
bool w2_archive_extract(const w2_archive_t *arc, int index, w2_blob_t *out);
void w2_blob_free(w2_blob_t *blob);

bool w2_decode_palette(const w2_blob_t *entry, uint32_t palette[256]);
bool w2_decode_tileset(const w2_archive_t *arc, int era, tileset_t *out);
bool w2_decode_grp(const w2_blob_t *entry, const uint32_t palette[256],
                   spritesheet_t *out, bool directional, int *phases);
int w2_grp_entry(const mobjinfo_t *unit, int era, int archive_count);
int w2_install_team_colors(spritesheet_t *sprite, const uint32_t palette[256]);

bool w2_load_pud(const char *path, level_t *out);

/* Map stat overrides (PUD UDTA and UGRD) as ruleset patch entries. */
enum { W2_PATCH_UNIT = 1, W2_PATCH_UPGRADE, W2_PATCH_ALLOW };
/* ALOW entries: row is the player, field is kind * 256 + index. */
enum { W2_ALLOW_UNIT, W2_ALLOW_UPGRADE };
/* Whether the player's map bans the unit or research (the product's actor or upgrade). */
bool W2_Banned(int owner, const StaticProductDefinition *product);
/* Decodes an ALOW section into ban entries; returns how many were added. */
void w2_rebuild_product_costs(void);
int w2_decode_allow(const uint8_t *alow, size_t size, rulepatchset_t *out);
enum { W2_UNIT_SIGHT, W2_UNIT_HP, W2_UNIT_BUILD_TIME, W2_UNIT_GOLD, W2_UNIT_LUMBER, W2_UNIT_OIL,
       W2_UNIT_RANGE, W2_UNIT_ARMOR, W2_UNIT_BASIC, W2_UNIT_PIERCING, W2_UNIT_POINTS,
       W2_UNIT_AI_RANGE, W2_UNIT_HUMAN_RANGE, W2_UNIT_PRIORITY, W2_UNIT_REPAIR, W2_UNIT_TARGETS };
enum { W2_UPGRADE_FIELD_TIME, W2_UPGRADE_FIELD_GOLD, W2_UPGRADE_FIELD_LUMBER, W2_UPGRADE_FIELD_OIL };
enum { W2_UDTA_SIZE = 5696, W2_UGRD_SIZE = 782 };
/* Either section may be NULL or short. A section that says "use default data"
 * adds nothing. Returns the entries added. */
int w2_decode_rules(const uint8_t *udta, size_t udta_size, const uint8_t *ugrd, size_t ugrd_size,
                    rulepatchset_t *out);
void w2_refill_actors(void);
w2_upgrade_t *W2_UpgradeRW(int id);
/* Eight lobby races, -1 for an empty seat. NULL clears them. */
void w2_set_net_races(const int *races);
/* In a net game, move person slots onto seats 0..numplayers-1 and apply races. */
void w2_apply_net_seats(level_t *map);

/* What a scenario's header says, read without loading the map. */
typedef struct {
    char description[33];
    int width, height, era;
    uint8_t owners[16], sides[16];
} w2_pud_info_t;
bool w2_pud_info_bytes(const uint8_t *data, size_t size, w2_pud_info_t *out);
bool w2_pud_info(const char *path, w2_pud_info_t *out);
/* Campaign levels are MAINDAT entries 192.. (human even, orc odd). */
enum {
    W2_CAMPAIGN_ENTRY = 192, W2_CAMPAIGN_LEVELS = 14,
    W2_PORTAL_ENTRY = 446, W2_PORTAL_LEVELS = 12,
    W2_LAST_LEVEL = W2_CAMPAIGN_LEVELS + W2_PORTAL_LEVELS
};
/* The built-in (skirmish) scenarios, MAINDAT 220..247. */
enum { W2_FIRST_SCENARIO = 220, W2_SCENARIOS = 28 };
enum { W2_OBJECTIVE_PERIOD = 201, W2_CIRCLE_PERIOD = 50 };
typedef struct { int number; bool orc; } w2_campaign_t;
typedef struct {
    uint32_t rescued;
    uint32_t escorted;
    int32_t  circle_wait;
    int32_t  countdown;
} w2_progress_t;

typedef struct {
    w2_campaign_t campaign;
    w2_progress_t progress;
    w2_scripts_t  scripts;
    uint32_t      prisoners[8]; /* stable spawn IDs from the original UNIT records */
    bool          done;
    bool          victory;
    bool          waiting_for_result; /* local HUD only, recomputed at the elimination check */
    uint8_t       difficulty;
} w2_mission_t;

irect_t   w2_target_area(const mobj_t *unit);
int       w2_target_distance(irect_t from, irect_t to);
bool      w2_work_range(const mobj_t *unit, irect_t area);
bool      w2_region_touches(const uint16_t *regions, uint16_t wanted, irect_t area);
mobj_t   *w2_depot(mobj_t *unit, mobj_t *chosen, irect_t origin, fixed2_t *bay);
bool      w2_prisoner(const w2_mission_t *mission, const mobj_t *unit);
bool      w2_in_circle(const mobj_t *unit, const mobj_t *circle);
bool      w2_in_region(const mobj_t *unit);
outcome_t w2_tides_objectives(w2_mission_t *mission, mobj_t *const *units, int count, bool sample, outcome_t battle);
outcome_t w2_portal_objectives(w2_mission_t *mission, mobj_t *const *units, int count, bool sample, outcome_t battle);
void      w2_start_campaign(w2_campaign_t campaign);
/* Result-scene counters, score and rank (p_stats.c). */
const w2_tally_t *W2_Tally(int owner);
void W2_TallyProduced(const mobj_t *unit);
void W2_TallyKill(const mobj_t *victim, const mobj_t *killer);
void W2_TallyResource(int owner, int resource, int amount);
uint32_t W2_TallyHash(uint32_t hash);
int W2_RankIndex(int score);
const char *W2_RankName(bool orc, int score);
bool w2_init_mission(level_t *map);
/* One archive read for the whole campaign; a level that is absent has width 0. */
bool w2_campaign_infos(const char *root, bool orc, w2_pud_info_t infos[W2_CAMPAIGN_LEVELS]);
bool w2_extract_campaign_level(const char *root, int level, bool orc, char *path, size_t size);
bool w2_extract_map(const char *root, int entry, const char *name, char *path, size_t size);
/* The next level load starts every playing side with this much (0 keeps the map's). */
void W2_SetStartResources(int mode);
/* The end-of-scenario screen (m_menu.c). Continue then follows WAR2.EXE
 * state 0x8fe18: the next briefing, the same briefing, the title, or
 * the network screen. There is no replay prompt. */
void W2_ShowResult(bool victory);
int w2_spawn_units(void);
bool w2_init_resources(level_t *map);
void w2_open_region(ivec2_t cell, uint16_t region);
void w2_restore_regions(const uint8_t *saved);
void w2_fell_tree(ivec2_t cell, const mobj_t *worker);
void w2_remove_tree(ivec2_t cell);
void w2_remove_rock(ivec2_t cell);
/* cell_terrain value of a rock cell: impassable like forest, but no lumber. */
#define W2_TERRAIN_ROCK 4

/* Tile walls and rocks (p_wall.c). Wargus/Stratagus keep a wall as a map
 * tile whose Value is its hit points, not as a unit. */
void w2_finish_wall(mobj_t *site);
void w2_walls_init(const level_t *map);   /* Scan map->tile_ids once the tiles are set. */
bool w2_wall_tile(uint16_t tile);         /* A standing wall tile (intact or broken). */
bool w2_rock_tile(uint16_t tile);
bool W2_WallAt(ivec2_t cell);             /* A standing wall (intact or broken). */
int W2_WallHp(ivec2_t cell);
int W2_WallRace(ivec2_t cell);            /* 1 human, 2 orc, 0 none. */
void W2_HitWall(ivec2_t cell, int damage); /* CMap::HitWall */
uint32_t W2_WallHash(uint32_t hash);
/* Tiles, terrain, solidity and wall hit points, saved after the W2 record. */
size_t W2_MapStateSize(void);
void W2_MapStateSave(uint8_t *out);
bool W2_MapStateValid(const uint8_t *in, size_t size);
void W2_MapStateLoad(const uint8_t *in);
void W2_ClearTile(ivec2_t cell);          /* CMap::ClearTile: wall, rock or tree. */
void w2_strike_wall(ivec2_t cell, int damage);
/* Stratagus Spell_Demolish terrain effect: wall, rock and forest inside `range`. */
void w2_demolish_terrain(ivec2_t centre, int range);
bool w2_load_shared_sprites(const w2_archive_t *arc, const uint32_t palette[256], int era,
                            spritecache_t *cache);
/* A free cell beside a footprint that the unit can reach (p_harvest.c). */
bool w2_load_assets(const char *data_root, const level_t *map, const char *sprite_name,
                    tileset_t *tileset, spritesheet_t *unit_sprite);
bool w2_load_runtime_sprites(const char *data_root, const level_t *map,
                             mobj_t *const *units, int unit_count, spritecache_t *cache);
int w2_era_palette(int era);
int w2_map_palette(const w2_archive_t *arc, int era);
bool w2_can_board(const mobj_t *passenger, const mobj_t *carrier);
void w2_on_carrier_lost(mobj_t *passenger, mobj_t *carrier);
void w2_mark_footprint(int x, int y, isize2_t foot);
void w2_clear_footprint(int x, int y, isize2_t foot);
bool w2_cache_unit_sprite(const char *root, spritecache_t *cache, int pud);

enum { W2_PANEL_GAME, W2_PANEL_OPTIONS, W2_PANEL_FILE, W2_PANEL_DIALOG, W2_PANEL_SCENARIO, W2_PANELS };

/* Dialog text (w_str.c): STRDAT entries that the menus read. */
enum {
    STR_TITLE = 3, STR_MAIN_MENU = 4, STR_MULTIPLAYER = 5, STR_CAMPAIGN = 6, STR_GAME_MENU = 7,
    STR_HELP_MENU = 8, STR_CUSTOM_MENU = 9, STR_OPTIONS = 10, STR_SOUND = 11, STR_SPEED = 13,
    STR_QUIT = 14, STR_RESTART = 15, STR_WIN = 20, STR_LOSE = 21, STR_SAVE = 26, STR_LOAD = 27,
    STR_MESSAGES = 40, STR_SETUP = 44, STR_SETUP_VALUES = 45, STR_HELP_SCREEN = 47,
    STR_OBJECTIVES = 52, STR_LEVELS = 53, STR_DISPATCH = 54, STR_CREDITS_BUTTON = 56,
    STR_CREDITS = 57, STR_RANKS = 58, STR_KEYS = 59, STR_CONNECTION = 60, STR_PICK = 62, STR_SCENARIOS = 63
};
typedef struct { char text[160]; int mark_at, mark_len; } w2_text_t;
bool w2_strings_load(const char *root);
void w2_strings_free(void);
bool w2_expansion_strings(void);
bool w2_speech_blob(int entry, w2_blob_t *out);
bool w2_label(int entry, int index, w2_text_t *out);
bool w2_resource_label(int resource, int index, w2_text_t *out);
/* One string, without w2_text_t's 160-byte limit. Briefings and credits need it. */
size_t w2_label_copy(int entry, int index, char *out, size_t size);
size_t w2_label_lines(int entry, int first, int last, char *out, size_t size);

/* REZDAT dialogs are linked 72-byte records. Decode directly into the engine
 * table; item zero is the window, children retain signed native control IDs.
 * Rendering art, radio groups, ranges, contents and callbacks are bound by
 * the caller: those runtime values are absent from the serialized records. */
bool w2_decode_scene(const w2_blob_t *blob, menuitem_t *items, int capacity, int *count);
bool w2_load_scene(const char *root, int resource, menuitem_t *items, int capacity, int *count);

/* Menu chrome is REZDAT. The in-game panel is MAINDAT. Each screen owns a font. */
typedef struct {
    spritesheet_t widgets[2]; /* 0 human, 1 orc */
    /* REZDAT 3..12 pairs: game menu 256x288, options 288x256, save/load
     * 384x256, message 288x128, scenario 352x352. */
    spritesheet_t panel[2][W2_PANELS];
    spritesheet_t title, dimmed; /* REZDAT 13 and the darker 15 behind popups */
    /* Five mission introscreens per race. Human palette 367, images
     * 369/375/376/377/378. Orc palette 368, images 370–374. Orc image 370
     * is the Zul'Dare scroll. */
    spritesheet_t briefing[2][5];
    spritesheet_t results[2][2]; /* race; victory/defeat images and their native palettes */
    bitmapfont_t font, small_font, tiny_font; /* MAINDAT 281, 282, 283 */
    bool ready, expansion;
} w2_menu_art_t;

typedef struct {
    spritesheet_t menu_button, minimap, info, buttons, resource, status, filler, icons, resource_icons;
    spritesheet_t menu_widgets, spell_icons;
    bitmapfont_t font, small_font;
    bool orc;
    bool ready;
} w2_hud_art_t;

bool w2_load_menu_art(const char *root, w2_menu_art_t *art);

/* A dialog item's flags: the native record's u16 flags, its native kind above. */
#define W2_ITEM_FLAGS(kind, flags) ((unsigned)(kind) << 16 | ((flags) & 0xffffu))
#define W2_ITEM_KIND(flags) ((int)((flags) >> 16 & 0xffu))
/* A scroll bar that draws its own arrows (no arrow buttons beside it). */
#define W2_ITEM_ARROWS 0x01000000u
/* Draws a menu item as WAR2.EXE does; the menus' menu_t.drawitem. */
void w2_dialog_art(const w2_menu_art_t *art);
bool w2_draw_item(const menu_t *menu, const menuitem_t *item, menustate_t state, irect_t rect);
void w2_free_menu_art(w2_menu_art_t *art);
bool w2_load_hud_art(const char *root, int era, bool orc, w2_hud_art_t *art);
void w2_free_hud_art(w2_hud_art_t *art);
void w2_draw_selection(const unitoverlaycontext_t *ctx);
void w2_draw_buffs(const unitoverlaycontext_t *ctx);

#endif /* OPEN_RTS_GAMES_WARCRAFT_2_W2_LOCAL_H */
