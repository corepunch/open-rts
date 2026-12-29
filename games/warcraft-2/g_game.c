#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static mobjtype_t actor_storage[NUMMOBJTYPES - 1];

const char *const g_game_id = "warcraft-2";
const char *const g_game_name = "Warcraft II";
const char *const g_game_default_root = "data/WAR2";
const char *const g_game_default_map = "ALAMO.PUD";
const char *const g_game_default_sprite = "footman";
const int g_cell_w = TILE_W;
const int g_cell_h = TILE_H;
const uint16_t g_debug_enemy_type = 2;
const gameinfo_t *gameinfo = &game_info;
const mobjtype_t *const actor_types = actor_storage;
const int num_actor_types = NUMMOBJTYPES - 1;

static void fill_actors(void) {
    for (int pud = 0; pud < W2_TYPE_COUNT; ++pud) {
        const mobjinfo_t *src = &mobjinfo[pud + 1];
        mobjtype_t *dst = &actor_storage[pud];
        memset(dst, 0, sizeof(*dst));
        int hp = src->spawnhealth > 0 ? src->spawnhealth : 1;
        int sight = src->w2.sight > 0 ? src->w2.sight : 1;
        if (sight > 10) sight = 10;
        uint32_t traits = MF_RENDERABLE;
        if (!(src->w2.flags & W2_CRITTER)) traits |= MF_SELECTABLE;
        if (src->w2.flags & W2_MOBILE) traits |= MF_MOBILE;
        if (src->w2.flags & W2_AIR) traits |= MF_FLY;
        if (src->w2.flags & W2_HARVEST) traits |= MF_HARVESTER;
        if (src->w2.store_mask) traits |= MF_RESOURCE_BASE;
        /* Fighters look for enemies; cowards (workers) hit only what they
         * are sent at. Towers stand and shoot like turrets. */
        if ((src->w2.attributes & W2_CAN_ATTACK) && src->damage > 0) {
            traits |= MF_ATTACK;
            if (src->w2.attributes & W2_COWARD) traits |= MF_NOAUTOTARGET;
        }
        uint8_t move = 0;
        if (!(src->w2.flags & W2_STRUCTURE)) {
            if (src->w2.flags & W2_AIR) move = 3;
            else if (src->w2.flags & W2_SEA) move = src->w2.transport_capacity ? 4 : 2;
            else if (src->w2.flags & W2_MOBILE) move = 1;
        }
        *dst = (mobjtype_t){
            .id = (uint16_t)(pud + 1),
            .name = src->name ? src->name : "empty",
            .sprite_name = src->name,
            .traits = traits,
            .speed = (src->w2.flags & W2_MOBILE) ? src->w2.speed * FIXED_ONE / W2_SPEED_DIVISOR : 0,
            .max_hp = hp,
            .sight = { .day = sight, .night = sight, .airborne = (src->w2.flags & W2_AIR) != 0 },
            .attack = { .range = src->w2.attack_range * FIXED_ONE, .damage = src->damage,
                        .targets = (uint8_t)(((src->w2.target_mask & (1 << W2_DOMAIN_AIR)) ? MOBJ_TARGET_AIR : 0) |
                            ((src->w2.target_mask & ((1 << W2_DOMAIN_LAND) | (1 << W2_DOMAIN_SEA))) ?
                             MOBJ_TARGET_GROUND : 0)) },
            .move_class = move,
            .transport_capacity = src->w2.transport_capacity,
            .footprint = src->w2.footprint,
            .damage_action = W2_Burning,
        };
        for (int resource = 0; resource < 3; ++resource)
            dst->harvest.resources[resource].capacity = src->w2.gather[resource].capacity;
    }
    actor_storage[MT_W2_EFFECT - 1] = (mobjtype_t){.id = MT_W2_EFFECT,
        .name = "warcraft-effect", .max_hp = 1, .traits = MF_RENDERABLE | MF_NOBLOCKMAP | MF_STATEONLY};
}

void w2_refill_actors(void) { fill_actors(); }

void G_InitGame(void) {
    w2_build_info();
    fill_actors();
    w2_init_products();
    W2_SeedCombat(0x9E3779B9u);
}

/* portable replays identify each archived map by its filename. A real
 * PUD in the data directory still takes priority. */
static const char *loadable_map(const char *path, char *extracted, size_t size, w2_campaign_t *campaign) {
    struct stat   st;
    w2_pud_info_t info;
    if (!path || (stat(path, &st) == 0 && S_ISREG(st.st_mode) && w2_pud_info(path, &info))) {
        return path;
    }
    const char *base  = M_FileName(path);
    int         entry = 0;
    char        tail  = 0;
    if (!base) {
        return path;
    }
    static const char prefix[] = "campaign-level";
    bool story = !netgame && !strncmp(base, prefix, sizeof(prefix) - 1);
    if (story) {
        const char *id = base + sizeof(prefix) - 1;
        if (id[0] < '0' || id[0] > '9' || id[1] < '0' || id[1] > '9' || (id[2] != 'h' && id[2] != 'o') || strcmp(id + 3, ".pud")) {
            return path;
        }
        entry = (id[0] - '0') * 10 + id[1] - '0';
        tail  = id[2];
    } else if (sscanf(base, "scenario-%d.pud%c", &entry, &tail) != 1 || entry < W2_FIRST_SCENARIO || entry >= W2_FIRST_SCENARIO + W2_SCENARIOS) {
        return path;
    }
    size_t dir_len = (size_t)(base - path);
    while (dir_len && path[dir_len - 1] == '/') {
        --dir_len;
    }
    char root[1100];
    if (!dir_len) {
        snprintf(root, sizeof(root), ".");
    } else if (dir_len >= sizeof(root)) {
        return path;
    } else {
        memcpy(root, path, dir_len);
        root[dir_len] = '\0';
    }
    if (story) {
        if (!w2_extract_campaign_level(root, entry, tail == 'o', extracted, size)) {
            return NULL;
        }
        *campaign = (w2_campaign_t){entry, tail == 'o'};
        return extracted;
    }
    return w2_extract_map(root, entry, base, extracted, size) ? extracted : path;
}

bool               G_DoLoadLevel(const char *path, level_t *out) {
    char          extracted[1200];
    w2_campaign_t campaign = {0};
    const char   *load     = loadable_map(path, extracted, sizeof(extracted), &campaign);
    if (!load || !w2_load_pud(load, out)) {
        return false;
    }
    /* the menu reuses the process across games and replays */
    W2_SeedCombat(0x9E3779B9u);
    P_RestorePlanSequence(0);
    if (campaign.number) {
        W2_SetCampaign(campaign.number, campaign.orc);
    }
    /* overlay this map's UDTA and UGRD on the checked-in tables */
    R_PatchApply(&g_rulepatch);
    w2_apply_net_seats(out);
    if (!w2_init_mission(out)) {
        P_FreeLevel(out);
        return false;
    }
    W2_BeginMatch(out);
    const w2_pud_t *pud = out->native_data;
    /* single player watches the OWNR 5 slot. Sight and allegiance both read
     * consoleplayer after this returns. */
    if (!netgame && pud && pud->view_player >= 0 && pud->view_player < 8) {
        consoleplayer = pud->view_player;
    }
    return true;
}

bool W_LoadAssets(const char *root, const level_t *map, const char *sprite,
                  tileset_t *tileset, spritesheet_t *unit_sprite) {
    return w2_load_assets(root, map, sprite, tileset, unit_sprite);
}

int P_LoadThings(const char *path) {
    (void)path;
    int                 count   = w2_spawn_units();
    const w2_mission_t *mission = level.mission;
    if (mission && mission->campaign.number) {
        w2_start_campaign(mission->campaign);
    }
    return count;
}

bool R_InitSprites(const char *root, const level_t *map,
                   mobj_t *const *mobjs, int count, spritecache_t *cache) {
    return w2_load_runtime_sprites(root, map, mobjs, count, cache);
}

bool G_UpdateProduction(level_t *map, mobj_t *const *units, int *unit_count, int dt_ms) {
    (void)map; (void)units; (void)unit_count;
    return G_ProductionTicker(dt_ms);
}
