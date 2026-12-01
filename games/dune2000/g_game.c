#include "engine.h"
#include "info.h"

/* Forward declarations from w_map.c */
bool D2K_LoadMap(const char *path, tileset_t *tileset, level_t *out);
bool D2K_LoadAssets(const char *root, const level_t *map,
                    tileset_t *tileset, spritesheet_t *unit_sprite);

/* ── game identity ────────────────────────────────────────────────────────── */

const char *const g_game_id             = "dune2000";
const char *const g_game_name           = "Dune 2000";
const char *const g_game_default_root   =
    "data/DUNE2000/Dune_2000_Long_Live_The_Fighters/Dune_2000";
const char *const g_game_default_map    = "Data/Maps/2play1.map";
const char *const g_game_default_sprite = NULL;
const int g_cell_w = 32;
const int g_cell_h = 32;
const uint16_t g_debug_enemy_type = MT_NONE;
const gameinfo_t *gameinfo = &game_info;
const mobjtype_t *const actor_types = NULL;
const int num_actor_types = 0;

/* ── G_* / R_* interface ─────────────────────────────────────────────────── */

void G_InitGame(void) {
}

bool G_DoLoadLevel(const char *path, level_t *out) {
    memset(out, 0, sizeof(*out));
    if (!D2K_LoadMap(path, NULL, out)) return false;
    snprintf(out->map_path, sizeof(out->map_path), "%s", path);
    return true;
}

bool W_LoadAssets(const char *root, const level_t *map, const char *sprite,
                  tileset_t *tileset, spritesheet_t *unit_sprite) {
    (void)sprite;
    return D2K_LoadAssets(root, map, tileset, unit_sprite);
}

int P_LoadThings(const char *path) {
    (void)path;
    return 0;
}

void G_MissionTicker(level_t *map, mobj_t *const *mobjs, int *count,
                     hudtext_t *hud, int dt_ms) {
    (void)map; (void)mobjs; (void)count; (void)hud; (void)dt_ms;
}

menu_t *G_InitHUD(app_t *app, const char *data_root) {
    (void)app; (void)data_root;
    return NULL;
}

void G_ShutdownHUD(void) {
}

bool G_UpdateProduction(level_t *map, mobj_t *const *units, int *unit_count, int dt_ms) {
    (void)map; (void)units; (void)unit_count; (void)dt_ms;
    return false;
}

irect_t G_WorldViewport(const app_t *app) {
    return (irect_t){0, 0, app->win.w, app->win.h};
}
