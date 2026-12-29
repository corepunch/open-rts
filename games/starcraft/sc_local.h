#ifndef __SC_LOCAL__
#define __SC_LOCAL__
#include "engine.h"
#include "starcraft.h"
#include "info.h"
#include "sc_trigops.h"
typedef struct {
    const char *name, *rank;
    int hp;
    uint32_t flags;
    isize2_t placement;
    int sight, orders, race, minerals, gas, portrait;
    int build_time;
    int supply_provided, supply_required; /* units.dat halves; 2 is one supply */
    int armor, armor_upgrade; /* upgrades.dat id; 255 none */
    int build_score, destroy_score;
    int shields;   /* 0 without units.dat shield enable */
    int subunit;   /* Turret row whose weapons the unit fires; SC_TYPES for none */
    int ground_weapon, air_weapon; /* weapons.dat rows; no row (100 here) for none */
    int size;      /* SC_SIZE_* */
    int speed;     /* Top speed, 1/256 pixel per 24 Hz frame (flingy.dat or walking script) */
    int space, space_provided; /* Transport slots taken and offered; 255 cannot board */
    ivec2_t addon; /* An add-on's top-left from its parent's, in pixels */
    irect_t bounds; /* units.dat collision box, relative to the centre, pixels. */
    int turn;       /* flingy.dat turn rate, 1/256 of a circle per 24 Hz frame */
    uint16_t availability; /* units.dat staredit_availability_flags. */
} sc_unit_t;
extern sc_unit_t sc_units[SC_TYPES];
/* Native pixel extent of an SCV-built building sprite, or false for other types. */
bool sc_scv_sprite_size(uint16_t type_id,isize2_t *size);
/* Types info.h does not name: units.dat rows plus one. */
enum { MT_SPIDER_MINE = 14, MT_MAGELLAN = 23, MT_DUKE_TANK = 24, MT_DUKE_SIEGE = 26, MT_HYPERION = 29, MT_NORAD_II = 30,
       MT_MEDIC = 35,       /* Brood War: Terran Medic (units.dat row 34). */
       MT_MATRIARCH = 50, MT_INFESTED_TERRAN = 51, MT_INFESTED_KERRIGAN = 52, MT_UNCLEAN_ONE = 53,
       MT_DARK_ARCHON = 56, /* Brood War: Protoss Dark Archon (units.dat row 55). */
       MT_CORSAIR = 61,     /* Brood War: Protoss Corsair (units.dat row 60). */
       MT_TASSADAR = 80, MT_WARBRINGER = 82,
       MT_GANTRITHOR = 83, MT_LURKER_EGG = 98, MT_INFESTED_COMMAND_CENTER = 131,
       MT_FLOOR_HATCH = 205 };
enum { SC_SIZE_INDEPENDENT, SC_SIZE_SMALL, SC_SIZE_MEDIUM, SC_SIZE_LARGE };
/* units.dat special ability flags. */
enum {
    SC_UNIT_BUILDING = 0x1, SC_UNIT_WORKER = 0x8, SC_UNIT_TURRET = 0x10, SC_UNIT_FLYING_BUILDING = 0x20, SC_UNIT_HERO = 0x40,
    SC_UNIT_REGENERATES = 0x80, SC_UNIT_CLOAKABLE = 0x200, SC_UNIT_POWERUP = 0x800,
    SC_UNIT_ROBOTIC = 0x4000, SC_UNIT_ORGANIC = 0x10000, SC_UNIT_BURROWABLE = 0x100000, SC_UNIT_SPELLCASTER = 0x200000,
    SC_UNIT_PERMANENT_CLOAK = 0x400000, SC_UNIT_MECHANICAL = 0x40000000,
};
/* Map pixels (32 to a cell) as 16.16 cells. */
#define SC_PIXELS(px) ((fixed_t)((px) * (FIXED_ONE / 32)))
/* The 24 Hz frames this engine tic spans (0 or 1 at 30 tics a second). */
static inline int sc_tic_frames(void) {
    return SC_TIC_FRAMES;
}
/* Whether a mobj is a units.dat type, and its row. */
static inline const sc_unit_t *sc_unit(const mobj_t *mo) {
    return mo && mo->type_id >= 1 && mo->type_id <= SC_TYPES ? &sc_units[mo->type_id - 1] : NULL;
}
/* Native units.dat rows, before the mobj type offset. */
enum { SC_DOOR_OPEN_FRAME = 9, SC_ANIM_DISABLE = 24, SC_ANIM_ENABLE = 27 };
void sc_door_init(mobj_t *door, bool open);
bool sc_door_order(mobj_t *door, bool open);
void sc_door_tick(mobj_t *door, int frames);
bool sc_door_valid(const mobj_t *door);
static inline bool sc_trap_type(unsigned row) { return row == 203 || (row >= 209 && row <= 213); }
/* weapons.dat (PyMS names). Ranges and radii are pixels, cooldown 24 Hz
 * frames; factor is the hits of one attack. Rows past the DAT have no name. */
enum { SC_WEAPONS = 130, SC_WEAPON_YAMATO = 30, SC_WEAPON_LOCKDOWN = 32, SC_WEAPON_STASIS = 83 };
enum { SC_DAMAGE_INDEPENDENT, SC_DAMAGE_EXPLOSIVE, SC_DAMAGE_CONCUSSIVE, SC_DAMAGE_NORMAL, SC_DAMAGE_IGNORE_ARMOR };
enum { SC_EXPLOSION_RADIAL = 2, SC_EXPLOSION_ENEMY = 3, SC_EXPLOSION_AIR = 24 };
/* OpenBW bullet types that never fly: 2 appears at the target, rolls once per
 * bullet and damages from its Death script; 5 appears at the attacker and 6
 * does too and kills it as the bullet is made. */
enum { SC_BEHAVIOR_APPEAR_TARGET = 2, SC_BEHAVIOR_APPEAR_SOURCE = 5, SC_BEHAVIOR_SELF_DESTRUCT = 6 };
enum { SC_BEHAVIOR_BOUNCE = 7 };
/* Engine groups 2 and 3 move and attack; 4 and 6 are only this game's. A work
 * swing (6) plays once and returns to idle, like an attack without the blow. */
enum { SC_GROUP_IDLE=0, SC_GROUP_WALK=2, SC_GROUP_ATTACK=3, SC_GROUP_DEATH=4, SC_GROUP_WORK=6, SC_GROUP_HOLD=7,
       SC_GROUP_CONSTRUCT=8 };
typedef struct {
    const char *name;
    int damage, bonus, cooldown, factor, upgrade, type, explosion, behavior, min_range, max_range;
    int splash[3];
    unsigned targets;
    int icon;
    int flingy, speed, acceleration, turn, movement, lifetime, spin, forward, upward;
} sc_weapon_t;
extern sc_weapon_t sc_weapons[SC_WEAPONS];
extern int sc_projectile_states[SC_WEAPONS];
int sc_projectile_death_state(int weapon);
int sc_projectile_hit_state(int weapon);
int sc_projectile_hidden_range(int weapon);
bool sc_projectile_weapon(int id);
bool sc_projectile_fire(mobj_t *source, const weapondef_t *weapon, mobj_t *target);
void sc_fire_spell(mobj_t *source, int weapon, mobj_t *target, fixed2_t at);
int sc_weapon_spell(const sc_weapon_t *weapon);
void sc_spell_impact(mobj_t *shot, int tech);
/* A bullet of weapons.dat row weapon that appears on source (behavior 5 or 6),
 * made now (delay 0) or after delay 24 Hz frames of its attacker's script;
 * shift replaces the weapon's forward offset. Returns the pending shot. */
mobj_t *sc_source_bullet(mobj_t *source, int weapon, mobj_t *target, int delay, int shift);
/* A bullet script reached domissiledmg: deal a pending hit (p_combat.c). */
void sc_projectile_script_hit(mobj_t *shot);
/* techdata.dat: research cost and time, and the energy a use costs. The
 * Nuclear Strike is an order past the DAT that shares the spell command. */
enum {
    SC_TECHS = 44, SC_TECH_STIM_PACKS = 0, SC_TECH_LOCKDOWN = 1, SC_TECH_EMP = 2, SC_TECH_SPIDER_MINES = 3,
    SC_TECH_SCANNER_SWEEP = 4,
    SC_TECH_SIEGE_MODE = 5, SC_TECH_DEFENSIVE_MATRIX = 6, SC_TECH_IRRADIATE = 7, SC_TECH_YAMATO_GUN = 8,
    SC_TECH_CLOAKING_FIELD = 9, SC_TECH_PERSONNEL_CLOAKING = 10, SC_TECH_BURROWING = 11,
    SC_TECH_INFESTATION = 12, SC_TECH_SPAWN_BROODLING = 13,
    SC_TECH_DARK_SWARM = 14, SC_TECH_PLAGUE = 15, SC_TECH_CONSUME = 16, SC_TECH_ENSNARE = 17,
    SC_TECH_PARASITE = 18, SC_TECH_PSIONIC_STORM = 19, SC_TECH_HALLUCINATION = 20, SC_TECH_RECALL = 21,
    SC_TECH_STASIS_FIELD = 22, SC_TECH_ARCHON_WARP = 23,
    SC_TECH_NUCLEAR_STRIKE = SC_TECHS,
    SC_TECH_NYDUS_EXIT = SC_TECHS + 1, /* A canal's other end, placed like a spell. */
};
typedef struct { const char *name; int minerals, gas, time, energy, race, icon; } sc_tech_t;
extern sc_tech_t sc_techs[SC_TECHS];
/* NULL for a row past the DAT. */
const sc_weapon_t *sc_weapon(int id);
/* Fills a type's attack and air_attack from its weapons.dat rows. */
void sc_unit_weapons(int type, mobjtype_t *out);
/* Sets the combat hooks: damage types, shields, energy and cloaking. */
void sc_init_combat(void);
/* upgrades.dat: cost and time are base plus factor per level already held.
 * Rows 0-44: vanilla StarCraft. Row 45: unused. Rows 46-51: Brood War only.
 * Rows 52-60: unused/reserved. */
enum { SC_UPGRADES = 61 };
typedef struct {
    const char *name;
    int minerals, mineral_factor, gas, gas_factor, time, time_factor, icon, race, max_level;
} sc_upgrade_t;
extern sc_upgrade_t sc_upgrades[SC_UPGRADES];
/* Catalog ui id of upgrade research: SC_UPGRADE_UI + upgrade * 4 + the level it starts from. */
enum { SC_UPGRADE_UI = 1000 };
enum { SC_UPGRADE_U238 = 16, SC_UPGRADE_GROOVED_SPINES = 30, SC_UPGRADE_SINGULARITY = 33 };
int sc_upgrade_level(int owner, int upgrade);
int sc_upgrade_product(int upgrade, int level);
/* False for an upgrade level other than the owner's next one. */
/* Whether owner has a building of type, or one that counts as it. */
bool sc_owner_has(int owner, uint16_t type);
bool sc_upgrade_offered(int owner, const StaticProductDefinition *product);
bool sc_tech_available(int owner, int tech);
typedef enum { SC_LOCK_OPEN, SC_LOCK_GREYED, SC_LOCK_HIDDEN } sc_lock_t;
/* How a command card shows a product: usable, greyed with what it needs
 * written to `why`, or not at all. */
sc_lock_t sc_product_lock(int owner, const mobj_t *maker, const StaticProductDefinition *product,
                          char *why, size_t n);
/* The "Requires ..." line of a greyed command-card button, or "". */
const char *sc_command_note(const menuitem_t *item);
bool sc_cancel_production(mobj_t *producer, int slot);
/* Restore the native geyser after an unfinished Extractor is cancelled or dies. */
void sc_restore_extractor_vent(mobj_t *site);
void sc_extractor_source_killed(mobj_t *source);
int sc_zerg_construction_first_transition(int build_time);
/* An unfinished placed building; OpenBW gates unit services on u_completed. */
bool sc_foundation(const mobj_t *unit);
void sc_cancel_pending_construction(mobj_t *worker, bool preserve_move);
bool sc_resume_construction(mobj_t *worker, const StaticProductDefinition *product,
                            ivec2_t cell);
bool sc_status_init(menu_t *menu, menuitem_t *items, int capacity, int stat_first, int stat_end,
                    const char *root, const uint32_t *palette,
                    spritesheet_t *wireframe, const spritesheet_t *cmdicons);
void sc_status_refresh(const mobj_t *selected, int selection_count);
void sc_status_shutdown(void);
extern char sc_names[SC_TYPES][16];
extern uint32_t sc_palette[256];
bool sc_read(const char *root, const char *name, blob_t *out);
/* An images.tbl string, or NULL past the table. */
const char *sc_tbl_string(const blob_t *tbl, unsigned index);
/* sprites.dat selection circles and status bars: loaded with the unit
 * graphics, drawn as the world underlay and overlay hooks. */
bool sc_load_selection(const char *root, const blob_t *units, const blob_t *flingy,
                       const blob_t *sprites, const blob_t *images, const blob_t *names);
void sc_free_selection(void);
void sc_draw_selection_circle(const unitoverlaycontext_t *ctx);
void sc_draw_status_bars(const unitoverlaycontext_t *ctx);
/* Terran workers cutting minerals: the swing every SC_WORK_PERIOD tics and the
 * sparks it throws (bullet\scvspark.grp), drawn over the world. */
enum { SC_WORK_PERIOD = 19 };
bool sc_mining(const mobj_t *unit);
extern int sc_construction_site_states[SC_TYPES][4], sc_construction_worker_state;
bool sc_load_worker_effects(const char *root, const blob_t *images, const blob_t *names);
void sc_draw_overlays(const unitoverlaycontext_t *ctx);
void sc_draw_world_overlays(const unitoverlaycontext_t *ctx);
void sc_draw_shadow(const unitoverlaycontext_t *ctx);
void sc_draw_shadow_sprite(const unitoverlaycontext_t *ctx, int sprite, int frame);
void sc_draw_extractor_underlay(const unitoverlaycontext_t *ctx);
bool sc_extractor_underlay_visible(const mobj_t *unit);
/* SCV construction drill/order; phase lives in the worker's saved work state. */
void sc_builder_worker_tick(mobj_t *worker, int frames);
void sc_builder_detach(mobj_t *worker, mobj_t *site);
void sc_builder_site_killed(mobj_t *site);
bool sc_builder_adjacent(const mobj_t *worker, const mobj_t *site);
void sc_draw_image_layer(const unitoverlaycontext_t *ctx, const spritesheet_t *sheet,
                        int frame, ivec2_t offset, const uint8_t *map);
/* Spell/ability status overlays (Defensive Matrix, Irradiate, Ensnare, Plague,
 * Lockdown, Stasis): load once from images.dat; draw per-unit when timer > 0. */
bool sc_load_spell_overlays(const char *root, const blob_t *images, const blob_t *names);
void sc_free_spell_overlays(void);
void sc_draw_spell_overlays(const unitoverlaycontext_t *ctx);
bool sc_load_shadows(const char *root, const level_t *map, const blob_t *images, const blob_t *names,
                     const blob_t *script, const unsigned *body, int count, spritecache_t *cache);
const uint8_t *sc_image_blend(const blob_t *images, unsigned image);
void sc_spawn_visual(fixed3_t position, int state);
void sc_spawn_oriented_visual(fixed3_t position, int state, angle_t angle);
void sc_asset_path(char *out, size_t size, const char *root, const char *name);
bool sc_briefing(const char *path, char *text, size_t text_size, char *objectives, size_t objectives_size);
/* MBRF actions in order (PyMS TRG.py briefing table). Text and wav are
 * offsets into strings, or -1. Times are milliseconds. */
enum {
    SC_BRIEF_WAIT = 1, SC_BRIEF_WAV, SC_BRIEF_TEXT, SC_BRIEF_OBJECTIVES, SC_BRIEF_SHOW_PORTRAIT,
    SC_BRIEF_HIDE_PORTRAIT, SC_BRIEF_TALK, SC_BRIEF_TRANSMISSION, SC_BRIEF_SKIP_TUTORIAL,
};
typedef struct { uint8_t op, slot; uint16_t unit; int time, text, wav; } sc_brief_action_t;
typedef struct {
    sc_brief_action_t actions[64];
    int count;
    char strings[8192];
} sc_briefing_t;
bool sc_briefing_script(const char *path, sc_briefing_t *out);
/* The open briefing: advance its clock; whether a portrait frame shows a
 * speaker and whether that speaker is talking. */
void sc_briefing_advance(unsigned ms);
bool sc_briefing_slot(int slot, bool *talking);
/* units.dat portrait index to its idle (fid) or talking (tlk) movie. */
bool sc_portrait_movie(const char *root, int id, bool talking, char *path, size_t size);
/* A null cache compiles the same simulation states from GRP headers alone. */
bool sc_compile_states(const char *root, const level_t *map, spritecache_t *cache);
void sc_bind_initial_states(mobj_t *const *mobjs, int count);
/* The script a worker plays while it mines (iscript AlmostBuilt). */
void sc_set_harvest_state(int type, int state);
bool sc_load_tiles(const char *root, const level_t *map, tileset_t *out);
bool sc_load_chk(const char *path, level_t *out);

/* Map stat overrides (CHK UNIx/UNIS, UPGx/UPGS, TECx/TECS, PUNI) as ruleset
 * patch entries. */
enum { SC_PATCH_UNIT = 1, SC_PATCH_UPGRADE, SC_PATCH_TECH, SC_PATCH_UNAVAILABLE, SC_PATCH_WEAPON };
enum { SC_WEAPON_DAMAGE, SC_WEAPON_BONUS };
enum { SC_UNIT_HP, SC_UNIT_SHIELDS, SC_UNIT_ARMOR, SC_UNIT_BUILD_TIME, SC_UNIT_MINERALS, SC_UNIT_GAS };
enum { SC_UPGRADE_MINERALS, SC_UPGRADE_MINERAL_FACTOR, SC_UPGRADE_GAS, SC_UPGRADE_GAS_FACTOR,
       SC_UPGRADE_TIME, SC_UPGRADE_TIME_FACTOR };
enum { SC_TECH_MINERALS, SC_TECH_GAS, SC_TECH_TIME, SC_TECH_ENERGY };
/* Scenario section payloads; for research rules, x sections overlay base rows. */
typedef struct {
    const uint8_t *unis, *unix_, *upgs, *upgx, *tecs, *tecx, *puni;
    const uint8_t *upgr, *pupx, *ptec, *ptex;
    size_t unis_size, unix_size, upgs_size, upgx_size, tecs_size, tecx_size, puni_size;
    size_t upgr_size, pupx_size, ptec_size, ptex_size;
} sc_rule_sections_t;
typedef enum { SC_MAP_CAMPAIGN, SC_MAP_USE_MAP_SETTINGS, SC_MAP_MELEE } sc_map_mode_t;
void sc_set_map_mode(sc_map_mode_t mode);
void sc_restore_map_session(sc_map_mode_t mode, bool custom_slots_set,
                            const uint8_t kinds[8], const uint8_t races[8]);
sc_map_mode_t sc_current_map_mode(void);
/* Adds an entry for every value the scenario overrides: a unit, upgrade or
 * tech whose "use defaults" byte is clear, and each unit a player may not
 * build (row = player, field = unit). Returns the entries added. */
int sc_decode_rules(const sc_rule_sections_t *sections, rulepatchset_t *out);
/* Owner may not build this unit (PUNI). */
bool sc_unit_unavailable(int owner, int type);
void sc_refresh_actors(void);
void sc_rebuild_products(void);
/* Lobby races for the match about to load. NULL clears them. Index 0 is
 * Terran, 1 Zerg, 2 Protoss. Single-player loads ignore the list. */
void sc_set_net_races(const int *races);
/* Single-player custom game, one entry per playable CHK slot in order.
 * NULL clears it; campaign and network loads leave the map's own slots. */
enum { SC_SLOT_HUMAN, SC_SLOT_COMPUTER, SC_SLOT_CLOSED };
void sc_set_custom_slots(const int *kinds, const int *races);
bool sc_start_tip(const level_t *map, char *text, size_t size);
int sc_spawn_things(void);
bool sc_portrait(const char *root,int id,char *path,size_t size);
bool sc_dialog(const char *root,const char *path,sc_dialog_t *out);
bool sc_font_colors(const char *root,const char *path,bitmapfont_t *font);
void sc_init_info(void);
bool sc_font(const char *root, const char *name, bitmapfont_t *font);
/* CHK mission: level.mission begins with the map blob so existing readers
 * keep working. The rest is the trigger runtime. */
typedef struct {
    int cursor, wait_ms, current;
    bool running, preserve, disabled;
    bool pauser; /* This trigger holds the game pause (retail trigger flag 0x20). */
} sc_trig_t;
typedef struct { uint16_t vf4[16], cv5; uint8_t creep_variant; } sc_terrain_t;
enum { SC_LOCATION_COUNT = 256 };
typedef struct sc_creep sc_creep_t;
enum {
    SC_TERRAIN_MIDDLE = 2, SC_TERRAIN_HIGH = 4, SC_TERRAIN_COVER = 0x10,
    SC_TERRAIN_CREEP = 0x40, SC_TERRAIN_UNBUILDABLE = 0x80
};
unsigned sc_terrain_flags(fixed2_t position);
uint32_t sc_random(void);
enum { SC_AI_CALL_DEPTH = 8, SC_AI_THREADS = 100 };
enum { SC_NATIVE_AI_CAMPAIGN_STARTED = 0x20 };
typedef struct {
    uint32_t id, pc; /* PC is relative to the script. */
    int left, top, right, bottom; /* Snapshot the rectangle on start. */
    uint32_t stack[SC_AI_CALL_DEPTH]; /* Absolute offsets in a bank with 32-bit entry points. */
    uint16_t wait_frames;
    uint8_t owner, location, depth;
} sc_ai_thread_t;
typedef struct {
    blob_t file;
    sc_terrain_t *terrain; /* Native minitile heights and megatile cover. */
    bool has_doors; /* Skip door probes on maps without installation doors. */
    sc_creep_t *creep;     /* Creep tiles and recession (p_creep.c); saved apart from this record. */
    const uint8_t *trig, *str, *uprp;
    size_t trig_size, str_size, uprp_size;
    int loc_left[SC_LOCATION_COUNT], loc_top[SC_LOCATION_COUNT];
    int loc_right[SC_LOCATION_COUNT], loc_bottom[SC_LOCATION_COUNT];
    uint16_t loc_elevation[SC_LOCATION_COUNT]; /* MRGN exclusion flags, low/mid/high air then ground. */
    int loc_count;
    uint8_t owners[12], side[12], force[8], force_flags[4];
    uint8_t map_mode;
    uint8_t research_rules_loaded;
    uint8_t custom_slots_set;
    uint8_t custom_slot_kind[8], custom_slot_race[8];
    uint8_t upgrade_max_level[8][SC_UPGRADES];
    uint8_t tech_available[8][SC_TECHS];
    uint32_t allies[8], allied_victory[8], neutral_relations[8];
    /* Directional OpenBW relation states; neutral is separate from combat ally and shared vision. */
    sc_trig_t *rt;
    int trig_count;
    uint8_t switches[256];
    uint32_t deaths[8][SC_TYPES];
    uint16_t kills[8][SC_TYPES];
    uint32_t custom_score[8];
    uint32_t score_variables[8][7];
    int elapsed_ms, countdown_ms;
    bool trigger_paused; /* Pause Game (5) is in force: the world is frozen. */
    bool countdown_paused, has_victory, ai_on[8];
    uint8_t native_ai_flags[8]; /* Native aiscript per-player flag byte, observed bit 0x20. */
    uint8_t player_result[8]; /* Synchronized trigger outcomes. */
    int result;
    char objectives[512], next_scenario[256];
    uint32_t rng;
    uint32_t previous_bullet_source;
    bool previous_bullet_clockwise;
    bool view_pending;
    fvec2_t view;
    int stock[8][2], gathered[8][2], spent[8];
    bool stock_seen;
    bool unit_speech_muted; /* Local presentation state from TRIG actions 30/31. */
    /* TRIG coverage and unimplemented-operation reports (p_trigops.c). */
    uint8_t warned_action[32], warned_condition[32];
    uint32_t trigger_warnings;
    /* Leaderboard actions, Talking Portrait and Run AI Script state. */
    sc_leaderboard_t leaderboard;
    bool leaderboard_computers;
    uint16_t portrait_unit;
    int portrait_ms;
    sc_ai_script_t ai_script[8];
    sc_ai_thread_t ai_thread[SC_AI_THREADS]; /* Oldest first, executed in reverse. */
    uint8_t ai_thread_count, ai_phase;
    uint32_t ai_fallback[SC_AI_FALLBACK_LOG];
    int ai_fallback_count;
} sc_mission_t;
/* Trigger coverage (p_trigops.c). sc_trigger_note reports an unsupported type
 * once per mission; sc_trigger_reported tells a test whether it did. */
void sc_trigger_note(sc_mission_t *m, bool action, unsigned id);
bool sc_trigger_reported(const sc_mission_t *m, bool action, unsigned id);
void sc_ai_script_fallback(sc_mission_t *m, uint32_t id);
/* Report a missing door script once per mission. */
void sc_doodad_door_note(sc_mission_t *m);
/* Run AI Script (p_aiscript.c): the retail owner gate 0x489eb0, the
 * aiscript.bin lookup and the bytecode the engine can carry out.
 * sc_aiscript_root binds the asset root before the first script runs. */
void sc_aiscript_root(const char *root);
void sc_ai_script_start(sc_mission_t *m, int owner, uint32_t id, uint32_t location);
void sc_aiscript_frame(sc_mission_t *m);
bool sc_aiscript_valid(const sc_mission_t *m);
void sc_ai_snapshot_location(const sc_mission_t *m, sc_ai_thread_t *thread);
/* The Rscu, Enmy, Ally and EnBk effects and order 161 (p_trig.c). */
void sc_ai_switch_rescue(sc_mission_t *m, int player);
void sc_ai_relation(sc_mission_t *m, const sc_ai_thread_t *thread, bool ally);
void sc_ai_enter_bunker(const sc_ai_thread_t *thread);
void sc_ai_suicide_rush(sc_mission_t *m, int player);
void sc_rescue_transfer(mobj_t *mo);
/* Score inputs: deaths and kills by type, income and spending since the start. */
typedef struct { int lost[SC_TYPES], killed[SC_TYPES], gathered[2], spent; } sc_stats_t;
void sc_player_stats(int owner, sc_stats_t *out);
int sc_elapsed_ms(void);
const sc_leaderboard_t *sc_leaderboard(void);
bool sc_talking_portrait(uint16_t *unit, int *ms);
bool sc_mission_bind(level_t *map);
/* p_creep.c: creep as per-map tile state. sc_creep_at is the tile flag every
 * consumer reads; sc_creep_ticker runs each engine tic (native frames derived
 * from leveltime); sc_creep_initial gives a pre-placed building OpenBW's
 * create_initial_unit creep; sc_creep_reset drops the state so it is rebuilt
 * from the terrain. */
bool sc_creep_at(ivec2_t cell);
bool sc_visible_creep(const level_t *map, int x, int y);
void sc_creep_frames(uint8_t frames[256]);
void sc_init_creep_art(level_t *map);
int sc_creep_tile(const level_t *map, int x, int y);
bool sc_creep_receding(ivec2_t cell);
int sc_creep_receding_count(void);
void sc_creep_ticker(void);
void sc_creep_initial(mobj_t *mo);
void sc_creep_reset(sc_mission_t *m);
void sc_creep_free(sc_creep_t *c);
size_t sc_creep_save_size(void);
void sc_creep_save(void *out);
sc_creep_t *sc_creep_parse(const void *data, size_t size);
uint32_t sc_creep_hash(uint32_t hash);
void sc_mission_tick(level_t *map, hudtext_t *hud, int dt_ms);
/* True while a trigger has paused the game: the world does not advance. */
bool sc_world_frozen(void);
/* A unit that Set Doodad State has disabled (a trap that no longer fires). */
bool sc_doodad_disabled(const mobj_t *mo);
mobj_t *sc_spawn_actor(unsigned type, ivec2_t pixel, uint8_t owner);
bool sc_add_resource_vent(mobj_t *source, int amount);
uint8_t sc_allegiance_for(uint8_t owner);
int sc_owner_kind(int owner);
int sc_player_side(int owner);
bool sc_player_ai(int owner);
bool sc_supply_ok(int owner, const StaticProductDefinition *product, const mobj_t *maker);
int sc_supply_cost(const StaticProductDefinition *product, const mobj_t *maker);
void sc_supply_counts(int owner, int *used, int *provided);
/* Zerg: the egg (or cocoon) a larva (or mutalisk) turns into when it is
 * given an order, MT_NONE for other makers. */
uint16_t sc_egg_for(uint16_t maker);
mobj_t *sc_spawn_larva(mobj_t *hatchery);
void sc_larva_ticker(void);
bool sc_larva_state_valid(const mobj_t *mo);
/* order_ReturnCargo's delivery: the hatchery's larva spawn side values. */
void sc_harvest_deposited(mobj_t *base, const mobj_t *worker);
/* Retail tech tree: a Lair or Hive counts as a Hatchery, a Hive as a
 * Lair, a Greater Spire as a Spire. */
bool sc_counts_as(uint16_t type, uint16_t as);
/* False for a Protoss building outside its owner's psi fields. */
bool sc_powered(const mobj_t *mo);
const char *sc_objectives_text(void);
void sc_show_result(int result);

/* Researched techs live in level.upgrades[SC_UPGRADES + tech][owner].weapon,
 * saved and hashed with the level. Scanner Sweep, Defensive Matrix, Dark
 * Swarm, Parasite and Archon Warp need no research, as in retail melee. */
bool sc_has_tech(int owner, int tech);
bool sc_unit_has_tech(const mobj_t *caster, int tech);
/* The cloak a unit type casts (Cloaking Field or Personnel Cloaking), or -1. */
int sc_cloak_tech(uint16_t type);
/* Whether tech is researched rather than given. */
bool sc_tech_researched(int tech);
/* A unit type's abilities (the techs it casts), for its command card. */
int sc_unit_techs(uint16_t type, int *out, int cap);
/* Whether a tech is aimed at a unit or a spot, rather than cast at once. */
bool sc_tech_aimed(int tech);
/* Spell upkeep each engine tic: timers, damage over time, effect areas,
 * disabled units and pending casts. frames is the 24 Hz frames passed. */
void sc_spell_ticker(mobj_t *mo, int frames);
void sc_spell_iscript_cast(mobj_t *caster);
bool sc_spell_script_valid(const mobj_t *caster);
enum { SC_CAST_SCRIPT_PENDING = 1 };
static inline bool sc_cast_pending(const mobj_t *mo) {
    return mo->sc.order.kind == SC_ORDER_CAST && mo->sc.order.time == SC_CAST_SCRIPT_PENDING;
}
void sc_cloak_fields(void);
/* Dark Swarm is checked at launch; hallucination and Matrix affect hits. */
bool sc_dark_swarm_protects(const mobj_t *target);
int sc_projectile_spell_hit(const mobj_t *attacker, mobj_t *target, int dealt);
uint32_t sc_sight_teams(const mobj_t *mo);
/* A weapons.dat hit of damage by owner's weapon on target, through shields,
 * armor and size, as hit_damage takes it; for spells with no attacker. */
int sc_hit(int owner, const sc_weapon_t *weapon, mobj_t *target, int damage, int divisor);
int sc_max_energy(const mobj_t *mo);
/* Shields and energy take their spawn values on first use. */
void sc_start(mobj_t *mo);
void sc_initial_vitals(mobj_t *mo, unsigned valid, unsigned shields, unsigned energy);
void sc_initial_hp(mobj_t *mo, unsigned percent);
/* Interceptors, scarabs and a silo's nuke: what a maker keeps in its
 * hangar (MT_NONE for none) and how many it holds. */
uint16_t sc_hangar_type(uint16_t maker);
int sc_hangar_capacity(const mobj_t *maker);
void sc_initial_hangar(mobj_t *maker, unsigned count);
void sc_initial_hallucination(mobj_t *mo);
void sc_initial_ability_state(mobj_t *mo, unsigned valid, unsigned state);
void sc_initial_broodling(mobj_t *mo);
/* Docked plus launched (interceptors, scarabs in flight). */
int sc_hangar_count(const mobj_t *maker);
/* Unit upkeep each engine tic: loaded units, interceptors and scarabs,
 * boarding and archon merges. */
void sc_unit_ticker(mobj_t *mo, int frames);
bool sc_core_order(int player, const ticcmd_t *cmd, mobj_t *const *units, int count, mobj_t *target);
int sc_point_distance(const mobj_t *unit, fixed2_t at);
int sc_distance_xy(int dx,int dy);
bool sc_queue_order(int player, const ticcmd_t *cmd, mobj_t *const *units, int count);
void sc_repair_ticker(mobj_t *mo, int frames);
bool sc_can_recharge_shields(const mobj_t *unit, mobj_t *battery);
void sc_finish_recharge_order(mobj_t *unit, uint32_t battery_id);
void sc_order_ticker(mobj_t *mo, int frames);
extern int sc_flight_states[SC_TYPES][2];
bool sc_launch(mobj_t *attacker, const weapondef_t *weapon, mobj_t *target);
int sc_modified_cooldown_frames(const mobj_t *unit, int frames);
int sc_acid_spores(const mobj_t *unit);
void sc_add_acid_spore(mobj_t *unit);
void sc_acid_tick(mobj_t *unit, int frames);
/* Where a passenger leaves its container (OpenBW find_unit_placement): true
 * with the unit moved to the spot, false when there is none. The counters
 * tally the work of the last searches for tests. */
bool sc_unload_position(mobj_t *unit, const mobj_t *container, fixed2_t at);
typedef struct { int searches, candidates, blocker_scans, reach_tests, fit_tests; } sc_placement_stats_t;
extern sc_placement_stats_t sc_placement_stats;
fixed_t sc_range_bonus(const mobj_t *attacker, const weapondef_t *weapon);
/* Add-ons: the building that builds an add-on type (MT_NONE if it is not
 * one), the add-on attached to a building, and attaching a new one at
 * units.dat's add-on position. */
uint16_t sc_addon_parent(uint16_t type);
mobj_t *sc_addon_of(const mobj_t *building);
/* The linked add-on once complete (what tech checks need), or the one still
 * under construction beside its building (OpenBW current_build_unit). */
mobj_t *sc_addon_ready(const mobj_t *building);
mobj_t *sc_addon_building(const mobj_t *building);
/* Turns a queued add-on order into an incomplete add-on site (p_prod.c). */
void sc_addon_ticker(void);
void sc_detach_addon(mobj_t *building);
void sc_reconnect_addon(mobj_t *building, ivec2_t cell);
bool sc_addon_site(const mobj_t *building, uint16_t type, ivec2_t *cell);
/* The cells the first add-on of a building of type with its top-left at
 * cell would take, and that add-on; false for a type without add-ons. */
bool sc_addon_place(uint16_t type, ivec2_t cell, uint16_t *addon, irect_t *out);
mobj_t *sc_attach_addon(mobj_t *building, uint16_t type);
/* Bunkers: slots in use, boarding (walks there first) and unloading. */
int sc_cargo_space(const mobj_t *bunker);
bool sc_can_board(const mobj_t *unit, const mobj_t *bunker);
bool sc_board(mobj_t *unit, mobj_t *bunker);
void sc_unload(mobj_t *bunker);
/* Dropships, Shuttles and Overlords (with Ventral Sacs) as well. */
bool sc_carries(const mobj_t *carrier);
void sc_unload_at(mobj_t *carrier, fixed2_t at);
void sc_transport_killed(mobj_t *carrier);
/* Nydus Canals: place the exit, the other end, walk through. */
bool sc_nydus_exit(mobj_t *canal, ivec2_t cell);
mobj_t *sc_nydus_other(const mobj_t *canal);
bool sc_enter_nydus(mobj_t *unit, mobj_t *canal);
/* Locked down or in stasis: no orders, no fire. */
bool sc_disabled(const mobj_t *mo);
/* Burrow (iscript Burrow/UnBurrow states loaded with the graphics). */
extern int sc_burrow_states[SC_TYPES][2];
extern int sc_burrow_final_states[SC_TYPES];
void sc_burrow(mobj_t *mo);
void sc_unburrow(mobj_t *mo);
void sc_lay_mine(mobj_t *vulture, fixed2_t at);
/* The nearest open spot to at; false leaves the unit where it was. */
bool sc_place_near(mobj_t *unit, fixed2_t at);
/* Top speed after Stim Packs, speed upgrades and Ensnare. */
fixed_t sc_unit_speed(const mobj_t *mo);
/* Two High Templar walk together and become an Archon. */
bool sc_merge(mobj_t *a, mobj_t *b);
/* A silo of owner with a nuke ready, or NULL. */
mobj_t *sc_armed_silo(int owner);
/* Computer players: spells, sieging, Bunkers, hangars and research. */
AiBuyStatus sc_ai_budget(const level_t *map, int owner, const StaticProductDefinition *product);
void sc_ai_tactics(level_t *map, int owner, mobj_t *const *units, int count);
/* Product ids: research of techdata row t is SC_TECH_UI + t. */
enum { SC_TECH_UI = 2000 };
/* p_iscript.c: the IScript runtime (OpenBW iscript_execute). */
enum { SC_ISCRIPT_OPS = 69 };
typedef struct {
    uint32_t (*random)(void *ctx, int source);          /* OpenBW lcg_rand, 15 bits; source is its call-site index */
    void (*op)(void *ctx, int op, const int *arg, int n); /* an opcode that acts on the world, in script order */
    bool (*cond)(void *ctx, int op, const int *arg);     /* a world-dependent jump or ignorerest: whether it is taken */
    void (*sound)(void *ctx, int row);                   /* an sfxdata row to play */
    void *ctx;
} sc_script_host_t;
typedef void (*sc_iscript_visit_t)(void *ctx, unsigned pc, unsigned op, const uint8_t *arg, unsigned len);
const char *sc_iscript_op_name(unsigned op);
int sc_iscript_op_length(unsigned op, const uint8_t *p, size_t left);
unsigned sc_iscript_animation(const blob_t *bin, unsigned script, int anim);
bool sc_iscript_walk(const blob_t *bin, unsigned start, uint8_t *seen, sc_iscript_visit_t visit, void *ctx);
bool sc_script_start(const blob_t *bin, sc_script_t *c, unsigned script, int anim, const sc_script_host_t *host);
bool sc_script_frame(const blob_t *bin, sc_script_t *c, const sc_script_host_t *host);
bool sc_script_valid(const sc_script_t *c);
bool sc_iscript_load(const char *root);
/* Frames after a foundation's timer ends until the IScript signals that complete it (p_handover.c), or 0 when unknown. */
enum { SC_HAND_OVER_MAX = 255 };
int sc_hand_over(int type_id);
void sc_handover_load(const char *root, const blob_t *bin);
bool sc_warp_overlay(int type_id, int stage, int *modifier, ivec2_t *offset);
bool sc_load_warp_light(const char *root, const level_t *map);
const blob_t *sc_iscript_bin(void);
/* IScript IDs resolved at program load, including in headless matches. */
extern int sc_unit_script[SC_TYPES], sc_weapon_script[SC_WEAPONS];
extern int sc_fire_overlay_state, sc_fire_overlay_image, sc_fire_overlay_script;
extern int sc_yamato_cast_child_script;
/* Animations the game starts on a running mobj (PyMS HEADER order). */
enum { SC_ANIM_INIT = 0, SC_ANIM_DEATH = 1, SC_ANIM_GROUND_ATTACK = 2, SC_ANIM_CAST = 7,
       SC_ANIM_SPECIAL1 = 13, SC_ANIM_SPECIAL2 = 14, SC_ANIM_LANDING = 17, SC_ANIM_LIFT_OFF = 18,
       SC_ANIM_BURROW = 25, SC_ANIM_UNBURROW = 26 };
void sc_script_begin(mobj_t *mo, int script, int anim);
void sc_script_pose(mobj_t *mo, int state);
void sc_script_tick(mobj_t *mo, int frames);
void sc_script_play_sound_at(mobj_t *mo, unsigned pc);
void sc_script_first_frame(mobj_t *mo, int script, int anim);
/* Where script sounds go; sounds.c plays them (tests replace it). */
extern void (*sc_script_play)(const mobj_t *actor, int row);
void sc_spell_impact_sound(const mobj_t *actor, int tech);
/* sfxdata.dat ids of the first sound of an iscript animation; see w_assets.c. */
int sc_iscript_sounds(const blob_t *script, unsigned id, int anim, uint16_t *out, int max);
bool sc_attack_has_script_sound(const mobj_t *unit);
bool sc_unit_death_has_script_cue(int type_id);
bool sc_script_melee_hit(mobj_t *unit, const weapondef_t *weapon, mobj_t *target);
actionf_p1 sc_attack_action(int id);
/* waitrand's compiled wait (w_assets.c names it on the state): the roll, and
 * the roll plus the animation group's own action where one would otherwise
 * have run. Only assigned where that action exists. */
void A_WaitRand(mobj_t *unit);
void A_SiegeBegin(mobj_t *unit); /* unsiege start: SpecialState2 sounds */
void A_SiegeMorph(mobj_t *unit); /* deploy swap, then the new type's Init */
void A_WaitRandAction(mobj_t *unit);
/* sounds.c: native sfx; a dialog button's press sound, 0 while silent. */
extern const soundinfo_t sc_soundinfo;
void sc_brief_voice(const char *scenario, const char *wav);
void sc_stop_brief_voice(void);
bool sc_brief_voice_playing(void);
int sc_placement_sound(bool success, int owner);
int sc_weapon_sound(int weapon_id);
bool sc_unit_speech_muted(void);
extern int sc_dialog_click;
#endif
