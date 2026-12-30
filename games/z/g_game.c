#include "engine.h"
#include "z_local.h"
#include "info.h"

/* 0x7bf10 walks a repeating pattern of whole pixels a step from 0x117e5c,
 * one per speed level 0..12; on average 1/5, 1/4, 1/3, 2/5, 1/2, 2/3, 4/5,
 * 1, 4/3, 3/2, 2, 7/3 and 5/2 pixels a native 70 Hz step. Speeds here are
 * cells a second. */
#define Z_LEVEL_NUM(l) ((l) == 0 ? 1 : (l) == 1 ? 1 : (l) == 2 ? 1 : (l) == 3 ? 2 : (l) == 4 ? 1 : \
    (l) == 5 ? 2 : (l) == 6 ? 4 : (l) == 7 ? 1 : (l) == 8 ? 4 : (l) == 9 ? 3 : (l) == 10 ? 2 : (l) == 11 ? 7 : 5)
#define Z_LEVEL_DEN(l) ((l) == 0 ? 5 : (l) == 1 ? 4 : (l) == 2 ? 3 : (l) == 3 ? 5 : (l) == 4 ? 2 : \
    (l) == 5 ? 3 : (l) == 6 ? 5 : (l) == 7 ? 1 : (l) == 8 ? 3 : (l) == 9 ? 2 : (l) == 10 ? 1 : (l) == 11 ? 3 : 2)
#define Z_LEVEL_SPEED(l) \
    ((fixed_t)((int64_t)FIXED_ONE * Z_LEVEL_NUM(l) * Z_NATIVE_HZ / (Z_LEVEL_DEN(l) * Z_TILE)))

fixed_t Z_LevelSpeed(int level) {
    if (level < 0) level = 0;
    if (level > 12) level = 12;
    return Z_LEVEL_SPEED(level);
}

/* First authored robot record for each weapon type, ROBOTS.DAT +0x1d.
 * As with the other gameplay stats, these are C configuration. */
int Z_UnitAccuracy(int type) {
    static const uint8_t accuracy[] = {
        60, 80, 60, 40, 120, 80, 80, 50, 80, 60,
        60, 50, 60, 40, 60, 60, 60, 80, 40,
    };
    return type >= 0 && (size_t)type < sizeof(accuracy) ? accuracy[type] : 0;
}

/* Objects and buildings stand still; units (units.inc) walk and fight. */
static const mobjtype_t ACTOR_TYPES[] = {
#define Z_OBJECT(native, type, label, sprite, flags, w, h, dead) \
    {.id = MT_##type, .name = label, .sprite_name = "SPRITES.RSC", .traits = MF_RENDERABLE, \
     .max_hp = 100, .native_type_id = native},
#include "objects.inc"
#undef Z_OBJECT
    {.id = MT_FORT, .name = "Fort", .sprite_name = "FORT",
     .traits = MF_SELECTABLE | MF_RENDERABLE, .max_hp = 2000, .footprint = {10, 11},
     .damage_action = Z_FortUnharmed},
#define Z_BUILDING(native, type, label, w, h, ...) \
    {.id = MT_##type, .name = label, .sprite_name = #type, \
     .traits = MF_SELECTABLE | MF_RENDERABLE, .max_hp = 2000, .footprint = {w, h}, \
     .native_type_id = native},
#include "buildings.inc"
#undef Z_BUILDING
#define Z_UNIT(t, type, label, kind, mobile, hp, dmg, lvl, reach, wait, sprite, turn, frames, idle, \
               dead, gun) \
    {.id = MT_UNIT_##type, .name = label, .sprite_name = Z_SHEET_##kind(type), \
     .traits = MF_SELECTABLE | MF_RENDERABLE | ((mobile) ? MF_MOBILE : MF_TURRET) | \
               ((dmg) ? MF_ATTACK : 0), \
     .turret = {.sprite_name = (gun) ? #type "_TURRET" : NULL, .turn_step = Z_TURRET_TURN, .frame = 0, \
                .fire_frame = 1}, \
     .speed = Z_LEVEL_SPEED(lvl), .max_hp = hp, .native_type_id = t, \
     .attack = {.range = FIXED_ONE * (reach) / Z_TILE, .damage = dmg, .cooldown_ms = (wait) * 1000 / Z_NATIVE_HZ}},
#include "units.inc"
#undef Z_UNIT
    {.id = MT_FLAG, .name = "Flag", .sprite_name = "FLAG", .traits = MF_RENDERABLE | MF_NOBLOCKMAP,
     .max_hp = 1},
    {.id = MT_CLIFF, .name = "Cliff", .max_hp = 1, .damage_action = Z_CliffDamage},
    {.id = MT_BRIDGE, .name = "Bridge", .max_hp = 1, .damage_action = Z_BridgeDamage},
    {.id = MT_BRIDGE_DEBRIS, .name = "Bridge debris", .max_hp = 1,
     .sprite_name = "SPRITES.RSC", .traits = MF_RENDERABLE | MF_NOBLOCKMAP},
    {.id = MT_BUILDING_DEBRIS, .name = "Building debris", .max_hp = 1, .traits = MF_NOBLOCKMAP},
    {.id = MT_BUILDING_REBUILD, .name = "Building reconstruction", .max_hp = 1, .traits = MF_NOBLOCKMAP},
    /* Its state action advances the native grenade flight and impact. */
    {.id = MT_GRENADE, .name = "Grenade", .sprite_name = "SPRITES.RSC",
     .traits = MF_RENDERABLE | MF_MISSILE, .max_hp = 1,
     .missile = {.step = FIXED_ONE / 6, .period_ms = RTS_TICK_MS, .timed = true}},
    {.id = MT_SHELL, .name = "Shell", .sprite_name = "SPRITES.RSC",
     .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_WATER, .name = "Water", .sprite_name = "SPRITES.RSC",
     .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_BULLET, .name = "Bullet", .traits = MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_PYRO_PROJECTILE, .name = "Pyro flame projectile", .traits = MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_GROUND_FIRE, .name = "Pyro ground fire", .sprite_name = "SPRITES.RSC",
     .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1},
    /* The native pass advances these actors in slot order. They never
     * need unit orders, steering or combat targeting in tick_actor. */
    {.id = MT_INHABITANT, .name = "Ambient actor", .sprite_name = "SPRITES.RSC",
     .traits = MF_STATEONLY | MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_INHABITANT_BURST, .name = "Inhabitant burst", .sprite_name = "SPRITES.RSC",
     .traits = MF_STATEONLY | MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_IMPACT_FRAGMENT, .name = "Impact fragment", .sprite_name = "SPRITES.RSC",
     .traits = MF_STATEONLY | MF_NOBLOCKMAP, .max_hp = 1},
    {.id = MT_BOX_BLAST, .name = "Grenade box blast", .sprite_name = "SPRITES.RSC",
     .traits = MF_RENDERABLE | MF_NOBLOCKMAP, .max_hp = 1},
};

/* ── game identity (Doom-style externs) ─────────────────────────────────── */

const char *const g_game_id            = "z";
const char *const g_game_name          = "Z";
const char *const g_game_default_root  = "data/Z";
const char *const g_game_default_map   = "LEVEL01/LEVEL01.MAP";
const char *const g_game_default_sprite = "SPRITES.RSC";
const int g_cell_w = Z_TILE;
const int g_cell_h = Z_TILE;
const uint16_t g_debug_enemy_type = MT_UNIT_GRUNT;
const gameinfo_t *gameinfo = &game_info;
const mobjtype_t *const actor_types = ACTOR_TYPES;
const int num_actor_types = (int)(sizeof(ACTOR_TYPES) / sizeof(ACTOR_TYPES[0]));

/* ── G_* / R_* interface ────────────────────────────────────────────────── */

void G_InitGame(void) {
}

bool G_DoLoadLevel(const char *path, level_t *out) {
    return Z_LoadLevel(path, out);
}

bool W_LoadAssets(const char *root, const level_t *map, const char *sprite,
                  tileset_t *tileset, spritesheet_t *unit_sprite) {
    (void)sprite;
    return Z_LoadAssets(root, map, tileset, unit_sprite);
}

int P_LoadThings(const char *path) {
    (void)path;
    return Z_LoadThings();
}

bool R_InitSprites(const char *root, const level_t *map,
                   mobj_t *const *mobjs, int count, spritecache_t *cache) {
    (void)root; (void)mobjs; (void)count;
    return Z_InitSprites(map, cache);
}

void G_MissionTicker(level_t *map, mobj_t *const *mobjs, int *count,
                     hudtext_t *text, int dt_ms) {
    (void)map; (void)mobjs; (void)count; (void)text; (void)dt_ms;
}

bool G_UpdateProduction(level_t *map, mobj_t *const *units, int *unit_count, int dt_ms) {
    (void)map; (void)units; (void)unit_count;
    return G_ProductionTicker(dt_ms);
}
