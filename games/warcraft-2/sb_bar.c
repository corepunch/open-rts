#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"
#include "i_platform.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Left column from the retail 640x480 layout: menu, minimap, info, commands,
 * then the resource and status bars over the map. Coordinates match the
 * measured MAINDAT pieces. */

enum {
    IT_MENUBACK, IT_MAPFRAME, IT_MAP, IT_INFO, IT_PANEL,
    IT_RESOURCE, IT_STATUS, IT_FILLER, IT_MENU, IT_GOLD, IT_LUMBER, IT_OIL, IT_TRAIN,
    IT_CMD, IT_SLOT = IT_CMD + 9, IT_PAGES = IT_SLOT + 9, IT_COUNT
};

enum {
    CK_NONE, CK_MOVE, CK_STOP, CK_ATTACK, CK_PATROL, CK_STAND,
    CK_REPAIR, CK_HARVEST, CK_RETURN, CK_PAGE, CK_CANCEL, CK_TRAIN, CK_PLACE, CK_CANCEL_BUILD, CK_SPELL,
    CK_BOARD, CK_UNLOAD, CK_CANCEL_PRODUCTION, CK_GROUND, CK_EXPLORE
};

typedef struct {
    int kind, icon, arg, gold, wood, oil;
    SDL_Keycode key;
    const char *tip;
} cmd_t;

typedef struct {
    int pud, icon;
    SDL_Keycode key;
    const char *tip, *tip_orc;
} bld_t;

static const uint8_t unit_icon[W2_TYPE_COUNT] = {
    2, 3, 0, 1, 16, 17, 8, 9, 4, 5,
    14, 15, 10, 11, 12, 13, 0, 1, 6, 7,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 18, 19, 20, 21,
    22, 23, 24, 25, 0xff, 0xff, 0xff, 0xff, 26, 27,
    28, 29, 30, 31, 0xff, 0xff, 0xff, 0xff, 0xff, 36,
    32, 33, 34, 35, 0xff, 0xff, 37, 0xff, 38, 39,
    42, 43, 62, 63, 60, 61, 56, 57, 58, 59,
    72, 73, 48, 49, 40, 41, 44, 45, 52, 53,
    64, 65, 46, 47, 50, 51, 54, 55, 66, 67,
    70, 71, 74, 79, 0xff, 0xff, 75, 77, 76, 78,
    81, 80, 82, 92, 93,
};
_Static_assert(sizeof(unit_icon) == W2_TYPE_COUNT, "unit icon table");

/* Pos 6 of the basic page is empty; prices come from mobjinfo[].
 * Orc buildings are the next PUD type and the next icon. */
static const bld_t basic_page[9] = {
    { 58, 38, SDLK_f, "Build farm", "Build pig farm" },
    { 60, 42, SDLK_b, "Build barracks", "Build barracks" },
    { 74, 40, SDLK_h, "Build town hall", "Build great hall" },
    { 76, 44, SDLK_l, "Build lumber mill", "Build lumber mill" },
    { 82, 46, SDLK_s, "Build blacksmith", "Build blacksmith" },
    { -1, -1, 0, NULL, NULL },
    { 64, 60, SDLK_t, "Build tower", "Build tower" },
    { 103, 92, SDLK_w, "Build wall", "Build wall" },
    { -1, 91, SDLK_ESCAPE, "Cancel", NULL },
};
static const bld_t advanced_page[9] = {
    { 72, 48, SDLK_s, "Build shipyard", "Build shipyard" },
    { 78, 52, SDLK_f, "Build foundry", "Build foundry" },
    { 84, 50, SDLK_r, "Build refinery", "Build refinery" },
    { 68, 58, SDLK_i, "Build inventor", "Build alchemist" },
    { 66, 56, SDLK_a, "Build stables", "Build ogre mound" },
    { 80, 64, SDLK_m, "Build mage tower", "Build temple" },
    { 62, 62, SDLK_c, "Build church", "Build altar of storms" },
    { 70, 72, SDLK_g, "Build gryphon aviary", "Build dragon roost" },
    { -1, 91, SDLK_ESCAPE, "Cancel", NULL },
};

static menuitem_t    items[IT_COUNT];
static menu_t        hud = {.items = items, .numitems = IT_COUNT, .itemOn = -1, .size = {640, 480}};
static w2_hud_art_t  art;
static cmd_t         shown[9];
static char          note[96];
static int           production_error;
static uint32_t      production_started;
static char          root_copy[1024];
static mobj_t       *slot_unit[9];
static const mobj_t *portrait;
static int           portrait_count;
static int           portrait_page;
static int           page;
static uint32_t      command_id;
static bool          laid_out;
/* A single selected transport lists its passengers in the status slots. */
static uint32_t cargo_ship;
static int      cargo_count;
static uint32_t cargo_id[9];
static char     cargo_tip[9][48];

void w2_draw_selection(const unitoverlaycontext_t *ctx) {
    const mobj_t *unit = ctx->unit;
    if (!(unit->traits & MF_SELECTABLE) || !P_MobjIsSelected(unit) || unit->hp <= 0) return;
    isize2_t footprint = mobjinfo[unit->type_id].w2.footprint;
    fvec2_t corner = fvec2_sub(fixed3_xy_to_fvec2(unit->core.position),
                              (fvec2_t){footprint.w * 0.5f, footprint.h * 0.5f});
    fvec2_t screen;
    R_MapToScreen(ctx->app, &level, corner.x, corner.y, &screen.x, &screen.y);
    V_DrawRectOutline((irect_t){(int)lroundf(screen.x), (int)lroundf(screen.y),
                               footprint.w * ctx->app->cell.w, footprint.h * ctx->app->cell.h},
                      V_NearestIndex(0xff00fc00u));
    if (unit->owner == consoleplayer && !W2_Legacy()) {
        fixed2_t points[W2_ORDER_LIMIT];
        int      count = w2_destinations(unit, points);
        uint8_t  color = count ? V_NearestIndex(0xfffcfc00u) : 0;
        for (int i = 0; i < count; ++i) {
            fvec2_t at = fvec2_from_fixed2(points[i]);
            R_MapToScreen(ctx->app, &level, at.x, at.y, &screen.x, &screen.y);
            int size = ctx->app->cell.w / 4;
            V_DrawRectOutline((irect_t){(int)screen.x - size / 2, (int)screen.y - size / 2, size, size}, color);
        }
    }
}

void w2_draw_buffs(const unitoverlaycontext_t *ctx) {
    const mobj_t *unit = ctx->unit;
    if (unit->hp <= 0 || unit->type_id > W2_TYPE_COUNT || !art.spell_icons.numimages) return;
    isize2_t foot = mobjinfo[unit->type_id].w2.footprint;
    fvec2_t corner = fvec2_sub(fixed3_xy_to_fvec2(unit->core.position),
                              (fvec2_t){foot.w * 0.5f, foot.h * 0.5f});
    fvec2_t screen;
    R_MapToScreen(ctx->app, &level, corner.x, corner.y, &screen.x, &screen.y);
    /* Wargus ui.lua sprite-spell offsets, scaled with the world tile. */
    static const int columns[W2_BUFF_COUNT] = {0, 1, 1, 2, 3};
    for (int i = 0; i < W2_BUFF_COUNT; ++i) if (unit->w2.buffs[i]) {
        irect_t rect = {(int)screen.x + (columns[i] * 16 + 1) * ctx->app->cell.w / TILE_W,
            (int)screen.y + ctx->app->cell.h / TILE_H,
            16 * ctx->app->cell.w / TILE_W, 16 * ctx->app->cell.h / TILE_H};
        R_DrawSprite(&art.spell_icons, i, -1, NULL, &rect, 0, 16);
    }
}

static void on_menu(menu_t *menu, menuitem_t *item, menuaction_t action);
static void on_command(menu_t *menu, menuitem_t *item, menuaction_t action);
static void on_slot(menu_t *menu, menuitem_t *item, menuaction_t action);
static void on_map(menu_t *menu, menuitem_t *item, menuaction_t action);
static void on_pages(menu_t *menu, menuitem_t *item, menuaction_t action);
static void on_training(menu_t *menu, menuitem_t *item, menuaction_t action);
static void draw_minimap(const menu_t *menu, const menuitem_t *item, irect_t rect);
static void draw_info(const menu_t *menu, const menuitem_t *item, irect_t rect);
static void draw_resources(const menu_t *menu, const menuitem_t *item, irect_t rect);
static void draw_status(const menu_t *menu, const menuitem_t *item, irect_t rect);
static void draw_slot(const menu_t *menu, const menuitem_t *item, irect_t rect);
static void draw_placement(const menu_t *menu, const menuitem_t *item, irect_t rect);

irect_t G_WorldViewport(const app_t *app) {
    int scale = R_UIScale(app);
    int w = app ? app->win.w - 192 * scale : 1;
    int h = app ? app->win.h - 32 * scale : 1;
    return (irect_t){176 * scale, 16 * scale, w > 0 ? w : 1, h > 0 ? h : 1};
}

/* Art for a type that first appears mid-game, such as an upgraded hall. */
void W2_EnsureUnitSprite(int pud) {
    if (hudview.sprites && root_copy[0])
        w2_cache_unit_sprite(root_copy, (spritecache_t *)hudview.sprites, pud);
}

static int icon_of(int pud) {
    if (pud < 0 || pud >= W2_TYPE_COUNT || unit_icon[pud] == 0xff) return -1;
    return unit_icon[pud];
}

static bool orc_side(void) {
    const w2_pud_t *pud = level.native_data;
    return pud && consoleplayer >= 0 && consoleplayer < 16 && pud->sides[consoleplayer] == 1;
}

static int *stock(void) {
    if (consoleplayer < 0 || consoleplayer >= 8) return NULL;
    return level.player_resources[consoleplayer];
}

static void set_note(const char *text) {
    production_error = 0;
    snprintf(note, sizeof(note), "%s", text ? text : "");
}

static void production_message(int error, char *text, size_t size) {
    static const char *const fallback[] = {
        "Not enough food. Build more farms.", "Not enough gold.", "Not enough lumber.", "Not enough oil."
    };
    if (error == W2_NO_EXIT) {
        snprintf(text, size, "No free exit. Training refunded.");
    } else if (error == W2_UNIT_LIMIT) {
        snprintf(text, size, "Unit limit reached.");
    } else if (error == W2_BUILDING_LIMIT) {
        snprintf(text, size, "Building limit reached.");
    } else if (error == W2_QUEUE_FULL) {
        snprintf(text, size, "Cannot queue this order.");
    } else if (error >= W2_NO_FOOD && error <= W2_NO_OIL && !w2_label_copy(1, error - 1, text, size)) {
        snprintf(text, size, "%s", fallback[error - W2_NO_FOOD]);
    }
}

void        w2_production_notice(int error) {
    production_error   = error;
    production_started = hud.app ? hud.app->ticks_ms : 0;
    production_message(error, note, sizeof(note));
}

static void draw_ink(int x, int y, const char *text) {
    if (!text || !text[0]) return;
    if (art.font.sprite.numimages > 0) {
        V_DrawText((ivec2_t){ x, y }, &art.font, text, V_RemapPalette(art.font.sprite.source_palette));
        return;
    }
    V_DrawSmallText((irect_t){ x, y, 180, 8 }, text, 0xffffe84au,
                    V_DrawSize());
}

/* the game table uses one-based IDs, unlike the dialog API */
static const char *hud_label(int id, const char *fallback) {
    static char text[64];
    if (w2_expansion_strings() && w2_label_copy(1, id - 1, text, sizeof(text))) {
        return text;
    }
    return fallback;
}

static void        draw_stat(ivec2_t anchor, int id, const char *fallback, const char *value) {
    const char *label = hud_label(id, fallback);
    int         width = V_TextWidth(&art.font, label);
    draw_ink(anchor.x - width, anchor.y, label);
    draw_ink(anchor.x + V_TextWidth(&art.font, " "), anchor.y, value);
}

static void pretty_name(const char *src, char *dst, size_t n) {
    bool cap = true;
    size_t o = 0;
    if (!src) src = "unit";
    for (const char *p = src; *p && o + 1 < n; ++p) {
        unsigned char c = (unsigned char)(*p == '-' ? ' ' : *p);
        if (c == ' ') cap = true;
        else if (cap) { c = (unsigned char)toupper(c); cap = false; }
        dst[o++] = (char)c;
    }
    dst[o] = '\0';
}

static void use_sheet(menuitem_t *item, const spritesheet_t *sheet) {
    item->sheet = sheet && sheet->numimages ? sheet : NULL;
    item->opaque = true;
    int cell = item->sheet ? 0 : -1;
    for (int s = 0; s < MS_STATES; ++s) item->look[s].cell = cell;
}

static void layout(void) {
    memset(items, 0, sizeof(items));
    static const irect_t chrome[] = {
        { 0, 0, 176, 24 }, { 0, 24, 176, 136 }, { 24, 26, 128, 128 },
        { 0, 160, 176, 176 }, { 0, 336, 176, 144 },
        { 176, 0, 448, 16 }, { 176, 464, 448, 16 }, { 624, 0, 16, 480 },
    };
    for (int i = 0; i < 8; ++i) {
        items[i].visible = true;
        items[i].rect = chrome[i];
        for (int s = 0; s < MS_STATES; ++s) items[i].look[s].cell = -1;
    }
    items[IT_MENU].kind = MI_BUTTON;
    items[IT_MENU].visible = true;
    items[IT_MENU].enabled = true;
    items[IT_MENU].rect = (irect_t){24, 2, 128, 20};
    items[IT_MENU].routine = on_menu;
    snprintf(items[IT_MENU].text, sizeof(items[IT_MENU].text), "Menu (F10)");
    items[IT_MENU].align = MALIGN_CENTER;
    items[IT_MENU].ink = 0xffffe84au;
    items[IT_PANEL].anchor = MANCHOR_GROW;
    items[IT_PANEL].stretch = true;
    items[IT_RESOURCE].anchor = MANCHOR_WIDE;
    items[IT_RESOURCE].stretch = true;
    items[IT_STATUS].anchor = MANCHOR_BOTTOM | MANCHOR_WIDE;
    items[IT_STATUS].stretch = true;
    items[IT_FILLER].anchor = MANCHOR_RIGHT | MANCHOR_GROW;
    items[IT_FILLER].stretch = true;
    for (int i = 0; i < 3; ++i) {
        menuitem_t *icon = &items[IT_GOLD + i];
        icon->visible = true;
        icon->rect = (irect_t){176 + i * 75, 0, 14, 14};
        for (int s = 0; s < MS_STATES; ++s) icon->look[s].cell = i;
    }
    items[IT_MAP].kind = MI_MINIMAP;
    items[IT_MAP].enabled = true;
    items[IT_MAP].routine = on_map;
    items[IT_MAP].ownerdraw = draw_minimap;
    items[IT_INFO].ownerdraw = draw_info;
    items[IT_INFO].routine = on_pages;
    items[IT_PAGES] = (menuitem_t){.kind = MI_BUTTON, .routine = on_pages, .rect = {9, 326, 158, 10}, .align = MALIGN_CENTER, .tooltip = "Change selection page"};
    items[IT_RESOURCE].ownerdraw = draw_resources;
    items[IT_STATUS].ownerdraw = draw_status;
    items[IT_TRAIN].rect = (irect_t){110, 241, 46, 38};
    items[IT_TRAIN].kind = MI_BUTTON;
    items[IT_TRAIN].routine = on_training;
    items[IT_TRAIN].frame.outer = 0xff000000u;
    items[IT_TRAIN].frame.inner = 0xfffcfcfcu;
    static const int col_x[3] = { 9, 65, 121 };
    static const int cmd_y[3] = { 340, 387, 434 };
    static const int slot_y[3] = { 169, 223, 277 };
    for (int i = 0; i < 9; ++i) {
        menuitem_t *cmd = &items[IT_CMD + i];
        menuitem_t *slot = &items[IT_SLOT + i];
        *cmd = (menuitem_t){
            .kind = MI_BUTTON, .routine = on_command,
            .drawtarget = draw_placement,
            .rect = { col_x[i % 3], cmd_y[i / 3], 46, 38 },
            .frame = {0xff000000u, 0xfffcfcfcu}, .color = 0xff00fc00u,
        };
        *slot = (menuitem_t){
            .kind = MI_BUTTON, .id = i, .routine = on_slot,
            .ownerdraw = draw_slot,
            .rect = { col_x[i % 3], slot_y[i / 3], 46, 38 },
            .frame = {0xff000000u, 0xfffcfcfcu}, .color = 0xff00fc00u,
        };
        for (int s = 0; s < MS_STATES; ++s) {
            cmd->look[s].cell = -1;
            slot->look[s].cell = -1;
        }
    }
}

static bool advanced_ok(void) {
    static const uint16_t need[] = { 77, 78, 89, 90, 91, 92 };
    for (int i = 0; i < 6; ++i)
        if (G_ModelHasActorType(NULL, consoleplayer, need[i])) return true;
    return false;
}

static void put_cmd(int slot, int kind, int icon, int arg, int gold, int wood, int oil,
                    SDL_Keycode key, const char *tip) {
    if (slot < 0 || slot >= 9) return;
    shown[slot] = (cmd_t){ kind, icon, arg, gold, wood, oil, key, tip };
}

/* A structure appears once the tech tree allows it, as in Wargus. */
static void fill_page(const mobj_t *builder, const bld_t *page_in, bool orc) {
    for (int i = 0; i < 9; ++i) {
        const bld_t *bld = &page_in[i];
        if (bld->pud < 0 && bld->icon < 0) continue;
        if (bld->pud < 0) {
            put_cmd(i, CK_CANCEL, bld->icon, 0, 0, 0, 0, bld->key, "Cancel");
            continue;
        }
        int pud = bld->pud + (orc ? 1 : 0);
        int icon = bld->icon + (orc ? 1 : 0);
        if (!W2_Buildable(pud + 1) || !W2_SiteAllowed(builder->owner, builder->type_id, (uint16_t)(pud + 1))) {
            continue;
        }
        const char *tip = orc && bld->tip_orc ? bld->tip_orc : bld->tip;
        const int *cost = mobjinfo[pud + 1].w2.costs.resources;
        put_cmd(i, CK_PLACE, icon, pud, cost[0], cost[1], cost[2], bld->key, tip);
    }
}

/* A catalog product as a command, priced from the catalog. */
static void put_product(int slot, int ui, SDL_Keycode key, const char *tip) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    if (!product) return;
    put_cmd(slot, CK_TRAIN, product->icon_frame, ui, product->cost,
            W2_ProductLumber(product), W2_ProductOil(product), key, tip ? tip : product->label);
}

static void fill_train(const mobj_t *unit) {
    if (W2_UnderConstruction(unit)) {
        put_cmd(8, CK_CANCEL_BUILD, 91, 0, 0, 0, 0, SDLK_ESCAPE, "Cancel construction");
        return;
    }
    StaticProductDefinition products[256];
    int count = G_ModelGetProducts(NULL, unit->owner, products, 256), slot = 0;
    bool busy = unit->production && unit->production->queue_count;
    for (int i = 0; i < count && slot < 9; ++i) {
        const StaticProductDefinition *p = &products[i];
        bool maker = false;
        for (int j = 0; j < p->maker_count; ++j) maker |= p->makers[j] == unit->type_id;
        if (!maker || (busy && p->product_class != RTS_PRODUCT_UNIT) ||
            !G_ModelProductAvailable(NULL, unit->owner, p)) continue;
        SDL_Keycode key = SDLK_1 + slot;
        if (p->ui_id == 3 || p->ui_id == 4) key = SDLK_p;
        if (p->ui_id >= W2_UI_KEEP && p->ui_id <= W2_UI_FORTRESS) key = SDLK_u;
        if (p->product_class == RTS_PRODUCT_UPGRADE && p->product_type < W2_UPGRADE_BALLISTA1) {
            const w2_upgrade_t *u = W2_Upgrade(p->product_type);
            key = u->armor ? SDLK_a : u->maker == MT_ELVEN_LUMBER_MILL || u->maker == MT_TROLL_LUMBER_MILL ? SDLK_u : SDLK_w;
        }
        /* After the elite research the barracks offers the elite unit. */
        uint16_t trained = p->product_class == RTS_PRODUCT_UNIT ?
            W2_TrainedType(unit->owner, (uint16_t)p->product_type) : 0;
        put_product(slot, p->ui_id, key, trained && trained != p->product_type ? mobjinfo[trained].label : NULL);
        if (trained) shown[slot].icon = icon_of(trained - 1);
        ++slot;
    }
    if (w2_producer(unit)) {
        bool sea = unit->type_id == MT_HUMAN_SHIPYARD || unit->type_id == MT_ORC_SHIPYARD;
        bool orc = orc_side();
        if (sea || (mobjinfo[unit->type_id].w2.flags & W2_HALL)) {
            put_cmd(sea ? 5 : 4, CK_HARVEST, 86, 0, 0, 0, 0, SDLK_h, "Set harvest");
        }
        put_cmd(6, CK_MOVE,   sea ? (orc ? 156 : 157) : orc ?  84 :  83, 0, 0, 0, 0, SDLK_m, "Set move");
        put_cmd(7, CK_STOP,   sea ? (orc ? 150 : 153) : orc ? 167 : 164, 0, 0, 0, 0, SDLK_z, "Clear rally point");
        put_cmd(8, CK_ATTACK, sea ? (orc ? 147 : 144) : orc ? 119 : 116, 0, 0, 0, 0, SDLK_e, "Set attack");
    }
    if (busy) {
        put_cmd(w2_producer(unit) && !shown[5].kind ? 5 : 8, CK_CANCEL_PRODUCTION, 91, 0, 0, 0, 0, SDLK_ESCAPE, "Cancel current production");
    }
}

/* Wargus buttons.lua: Stop shows the unit's armor and Attack its weapon,
 * each at the tier its research has reached (icons.lua frames). */
static int stop_icon(const mobj_t *unit, bool orc) {
    int tier = level.upgrades[unit->type_id][unit->owner].armor;
    if (mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_SEA) return (orc ? 150 : 153) + tier;
    return (orc ? 167 : 164) + tier;
}

static int attack_icon(const mobj_t *unit, bool orc) {
    int tier = level.upgrades[unit->type_id][unit->owner].weapon;
    switch (unit->type_id) {
    case MT_ARCHER: case MT_RANGER: case MT_ALLERIA: return 124 + tier;
    case MT_AXETHROWER: case MT_BERSERKER: case MT_ZULJIN: return 127 + tier;
    case MT_MAGE: case MT_KHADGAR: return 99;
    case MT_DEATH_KNIGHT: case MT_TERON_GOREFIEND: case MT_GULDAN: return 102;
    case MT_BALLISTA: return tier ? 139 + tier : 116;
    case MT_CATAPULT: return tier ? 137 + tier : 119;
    }
    if (mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_SEA) return (orc ? 147 : 144) + tier;
    return (orc ? 119 : 116) + tier;
}

/* Wargus buttons.lua attack-ground sits at position 6 (slot 5), the place
 * of the spell page, which only casters have. Icons are 182 human, 183 orc. */
static void put_ground(const mobj_t *unit, bool orc) {
    if (W2_CanAttackGround(unit))
        put_cmd(5, CK_GROUND, orc ? 183 : 182, 0, 0, 0, 0, SDLK_g, "Attack ground");
}

static void fill_mobile(const mobj_t *unit, bool orc) {
    bool harvest = (unit->traits & MF_HARVESTER) != 0;
    bool sea = mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_SEA;
    put_cmd(0, CK_MOVE, sea ? (orc ? 156 : 157) : orc ? 84 : 83, 0, 0, 0, 0, SDLK_m, "Move");
    put_cmd(1, CK_STOP, stop_icon(unit, orc), 0, 0, 0, 0, SDLK_s, "Stop");
    if (w2_scout(unit)) {
        put_cmd(2, CK_EXPLORE, orc ? 185 : 184, 0, 0, 0, 0, SDLK_x, "Explore");
        return;
    }
    if (unit->traits & MF_ATTACK)
        put_cmd(2, CK_ATTACK, attack_icon(unit, orc), 0, 0, 0, 0, SDLK_a, "Attack");
    if (harvest) {
        if (mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_SEA) {
            put_cmd(4, CK_HARVEST, 86, 0, 0, 0, 0, SDLK_h, "Harvest oil");
            if (unit->harvest.cargo)
                put_cmd(5, CK_RETURN, orc ? 90 : 89, 0, 0, 0, 0, SDLK_g, "Return oil");
            int type = orc ? MT_ORC_OIL_PLATFORM : MT_HUMAN_OIL_PLATFORM;
            const int *cost = mobjinfo[type].w2.costs.resources;
            put_cmd(6, CK_PLACE, orc ? 55 : 54, type - 1, cost[0], cost[1], cost[2], SDLK_b, "Build oil platform");
            return;
        }
        put_cmd(3, CK_REPAIR, 85, 0, 0, 0, 0, SDLK_r, "Repair");
        put_cmd(4, CK_HARVEST, 86, 0, 0, 0, 0, SDLK_h, "Harvest");
        if (unit->harvest.cargo)
            put_cmd(5, CK_RETURN, orc ? 90 : 89, 0, 0, 0, 0, SDLK_g, "Return goods");
        put_cmd(6, CK_PAGE, 87, 1, 0, 0, 0, SDLK_b, "Build basic structure");
        if (advanced_ok())
            put_cmd(7, CK_PAGE, 88, 2, 0, 0, 0, SDLK_v, "Build advanced structure");
        put_cmd(8, CK_BOARD, orc ? 21 : 20, 0, 0, 0, 0, SDLK_o, "Board transport");
        return;
    }
    put_cmd(3, CK_PATROL, orc ? 179 : 178, 0, 0, 0, 0, SDLK_p, "Patrol");
    put_cmd(4, CK_STAND, orc ? 181 : 180, 0, 0, 0, 0, SDLK_t, "Stand ground");
    put_ground(unit, orc);
    if (mobjinfo[unit->type_id].w2.transport_capacity)
        put_cmd(6, CK_UNLOAD, orc ? 163 : 162, 0, 0, 0, 0, SDLK_u, "Unload");
    else if (mobjinfo[unit->type_id].w2.domain == W2_DOMAIN_LAND)
        put_cmd(6, CK_BOARD, orc ? 21 : 20, 0, 0, 0, 0, SDLK_b, "Board transport");
    if (!W2_Legacy() && W2_CanCast(unit, W2_SPELL_DEMOLISH)) {
        const w2_spell_t *def = &w2_spells[W2_SPELL_DEMOLISH];
        put_cmd(8, CK_SPELL, def->icon, W2_SPELL_DEMOLISH, 0, 0, 0, SDLK_d, def->label);
        return;
    }
    for (int spell = 1; spell < W2_SPELL_COUNT; ++spell) if (W2_CanCast(unit, spell)) {
        put_cmd(5, CK_PAGE, w2_spells[spell].icon, 3, 0, 0, 0, SDLK_c, "Spells");
        break;
    }
}

static void apply_commands(void) {
    for (int i = 0; i < 9; ++i) {
        menuitem_t *item = &items[IT_CMD + i];
        const cmd_t *cmd = &shown[i];
        if (!cmd->kind) {
            item->visible = item->enabled = false;
            item->hotkey = 0;
            item->tooltip = NULL;
            item->sheet = NULL;
            for (int s = 0; s < MS_STATES; ++s) item->look[s].cell = -1;
            continue;
        }
        int frame = cmd->icon;
        item->visible = item->enabled = true;
        item->sheet = art.icons.numimages ? &art.icons : NULL;
        if (!item->sheet || frame < 0 || frame >= item->sheet->numimages) frame = -1;
        for (int s = 0; s < MS_STATES; ++s) item->look[s].cell = frame;
        item->hotkey = cmd->key;
        item->tooltip = cmd->tip;
        item->opaque = false;
        int spell = cmd->kind == CK_REPAIR ? 0 : cmd->kind == CK_SPELL ? cmd->arg : -1;
        item->border = spell >= 0 && portrait && W2_AutoEnabled(portrait, spell) ? 0xfffcfc00u : 0;
    }
}

static int living_selected(mobj_t **own) {
    int count = 0;
    *own = NULL;
    portrait = NULL;
    memset(slot_unit, 0, sizeof(slot_unit));
    for (int i = 0; i < hudview.unit_count; ++i) {
        mobj_t *unit = hudview.units ? hudview.units[i] : NULL;
        if (!unit || !P_MobjIsSelected(unit) || unit->remove || unit->hp <= 0) continue;
        if (!count && command_id != unit->id) {
            portrait_page = 0;
        }
        int index = count - portrait_page * 9;
        if ((unsigned)index < 9) {
            slot_unit[index] = unit;
        }
        if (count == 0) portrait = unit;
        if (!*own && unit->owner == consoleplayer) *own = unit;
        count++;
    }
    portrait_count = count;
    return count;
}

static void refresh(menu_t *menu) {
    mobj_t *own = NULL;
    int count = living_selected(&own);
    if (portrait_page && portrait_page * 9 >= count) {
        portrait_page = 0;
        count = living_selected(&own);
    }
    if (!count && menu->target && menu->placement.builder) {
        mobj_t *builder = P_MobjById(menu->placement.builder);
        if (builder && builder->owner == consoleplayer && builder->w2.build_phase) {
            own = builder;
        }
    }
    uint32_t id = own ? own->id : 0;
    if (id != command_id) {
        command_id = id;
        set_note("");
        page = 0;
        M_MenuTarget(menu, NULL);
    }
    if (page == 2 && !advanced_ok()) page = 0;
    memset(shown, 0, sizeof(shown));
    if (own && page == 3) {
        int slot = 0;
        for (int spell = 1; spell < W2_SPELL_COUNT && slot < 8; ++spell) if (W2_CanCast(own, spell)) {
            const w2_spell_t *def = &w2_spells[spell];
            put_cmd(slot, CK_SPELL, def->icon, spell, 0, 0, 0, SDLK_1 + slot, def->label);
            ++slot;
        }
        put_cmd(8, CK_CANCEL, 91, 0, 0, 0, 0, SDLK_ESCAPE, "Cancel");
    }
    else if (own && page == 1) fill_page(own, basic_page, orc_side());
    else if (own && page == 2) fill_page(own, advanced_page, orc_side());
    else if (own && !(own->traits & MF_MOBILE)) {
        fill_train(own);
        put_ground(own, orc_side());
    }
    else if (own) fill_mobile(own, orc_side());
    apply_commands();
    int info_frame = count == 1 ? 1 : 0;
    bool training = count == 1 && portrait->production && portrait->production->queue_count;
    bool multiple = training && portrait->production->queue_count > 1;
    items[IT_INFO].enabled  = count > 9;
    items[IT_PAGES].visible = count > 9;
    items[IT_PAGES].enabled = count > 9;
    if (count > 9) {
        items[IT_PAGES].font = &art.small_font;
        snprintf(items[IT_PAGES].text, sizeof(items[IT_PAGES].text), "<  %d / %d  >", portrait_page + 1, (count + 8) / 9);
    }
    if (training || (count == 1 && W2_UnderConstruction(portrait))) info_frame = 3;
    for (int s = 0; s < MS_STATES; ++s) items[IT_INFO].look[s].cell = info_frame;
    items[IT_TRAIN].visible = training && !multiple;
    items[IT_TRAIN].enabled = training && !multiple && own;
    items[IT_TRAIN].tooltip = own ? "Cancel current production" : NULL;
    items[IT_TRAIN].sheet = &art.icons;
    int train_icon = -1;
    if (training) {
        const production_t *prod = portrait->production;
        const StaticProductDefinition *product = G_ModelProductByClassType(
            NULL, prod->product_class, prod->product_type);
        train_icon = prod->product_class == RTS_PRODUCT_UNIT ? icon_of(prod->actor_id - 1) :
                     product ? product->icon_frame : -1;
    }
    for (int s = 0; s < MS_STATES; ++s) items[IT_TRAIN].look[s].cell = train_icon;
    cargo_ship = 0;
    cargo_count = 0;
    if (count == 1 && own && mobjinfo[own->type_id].w2.transport_capacity) {
        cargo_ship = own->id;
        cargo_count = W2_PassengerIds(own, cargo_id, 9);
    }
    for (int i = 0; i < 9; ++i) {
        menuitem_t *slot = &items[IT_SLOT + i];
        slot->rect.y  = 169 + (i / 3) * (multiple ? 47 : 54);
        slot->routine = multiple ? on_training : on_slot;
        if (multiple) {
            slot->visible = i < portrait->production->queue_count;
            slot->enabled = slot->visible && own;
            slot->tooltip = NULL;
            if (slot->visible) {
                productionitem_t item = P_ProductionItem(portrait->production, i);
                int              type = W2_TrainedType(portrait->owner, item.actor_id);
                slot->sheet = &art.icons;
                for (int s = 0; s < MS_STATES; ++s) {
                    slot->look[s].cell = icon_of(type - 1);
                }
                snprintf(cargo_tip[i], sizeof(cargo_tip[i]), "Cancel %s", mobjinfo[type].label);
                slot->tooltip = cargo_tip[i];
            }
            continue;
        }
        bool cargo = i < cargo_count;
        const mobj_t *shown_unit = cargo ? P_MobjById(cargo_id[i]) : slot_unit[i];
        bool show = shown_unit != NULL;
        slot->visible = show;
        slot->enabled = show;
        slot->tooltip = NULL;
        if (cargo && show) {
            const mobjinfo_t *type = &mobjinfo[shown_unit->type_id];
            char name[40];
            if (type->label) snprintf(name, sizeof(name), "%s", type->label);
            else pretty_name(type->name, name, sizeof(name));
            snprintf(cargo_tip[i], sizeof(cargo_tip[i]), "Unload %s", name);
            slot->tooltip = cargo_tip[i];
        }
        int frame = -1;
        if (show) frame = icon_of((int)shown_unit->type_id - 1);
        slot->sheet = show && art.icons.numimages ? &art.icons : NULL;
        if (!slot->sheet || frame < 0 || frame >= slot->sheet->numimages) frame = -1;
        for (int s = 0; s < MS_STATES; ++s) slot->look[s].cell = frame;
    }
    /* use the five seconds of display time from Wargus UI.MessageScrollSpeed */
    if (production_error && menu->app && menu->app->ticks_ms - production_started >= 5000) {
        set_note("");
    } else if (production_error == W2_NO_FOOD || production_error == W2_UNIT_LIMIT || production_error == W2_BUILDING_LIMIT) {
        w2_food_t food      = w2_food(consoleplayer);
        bool      can_train = production_error == W2_NO_FOOD && food.used < food.supply;
        bool      unit_room = production_error == W2_UNIT_LIMIT && food.units < W2_MAX_UNITS && food.units + food.buildings < W2_MAX_TOTAL;
        bool      site_room = production_error == W2_BUILDING_LIMIT && food.buildings < W2_MAX_BUILDINGS;
        if (can_train || unit_room || site_room) {
            set_note("");
        }
    }
}

static void    on_pages(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (portrait_count <= 9 || (action != MA_WHEEL && item != &items[IT_PAGES])) {
        return;
    }
    irect_t r     = M_MenuItemRect(menu, item);
    int     pages = (portrait_count + 8) / 9;
    bool    back  = action == MA_WHEEL ? menu->wheel > 0 : menu->cursor.x < r.x + r.w / 2;
    portrait_page = (portrait_page + pages + (back ? -1 : 1)) % pages;
}

static void    on_training(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action != MA_ACTIVATE || !portrait || portrait->owner != consoleplayer || !portrait->production || (unsigned)item->id >= (unsigned)portrait->production->queue_count) {
        return;
    }
    productionitem_t               current = P_ProductionItem(portrait->production, item->id);
    const StaticProductDefinition *product = G_ModelProductByClassType(NULL, current.product_class, current.product_type);
    if (product) {
        G_QueueTiccmd(&(ticcmd_t){.order = TC_CANCEL_PRODUCTION, .count = 1, .units = {portrait->id}, .product = item->id, .target = product->ui_id});
    }
}

static fvec2_t cursor_goal(const menu_t *menu) {
    irect_t map = M_MenuItemRect(menu, &items[IT_MAP]);
    if (irect_contains(map, menu->cursor)) {
        int x = (menu->cursor.x - map.x) * level.width  / map.w;
        int y = (menu->cursor.y - map.y) * level.height / map.h;
        return (fvec2_t){x + 0.5f, L_ScreenY(&level, y) + 0.5f};
    }
    cell_t cell = R_ScreenToMapGrid(menu->app, &level, menu->cursor.x, menu->cursor.y);
    return (fvec2_t){cell.x + 0.5f, cell.y + 0.5f};
}

static int     cursor_unit(const menu_t *menu, fvec2_t goal) {
    if (!irect_contains(M_MenuItemRect(menu, &items[IT_MAP]), menu->cursor)) {
        return R_PickUnit(menu->app, &level, hudview.units, hudview.unit_count, NULL, hudview.sprites, &game_info, menu->cursor.x, menu->cursor.y, -1);
    }
    for (int i = hudview.unit_count - 1; i >= 0; --i) {
        const mobj_t *unit = hudview.units[i];
        if (unit && unit->hp > 0 && (unit->traits & MF_SELECTABLE) && P_VisibleToPlayer(unit) && irect_contains(P_MobjCells(unit), fvec2_cell(goal))) {
            return i;
        }
    }
    return -1;
}

static void    on_map(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_SECONDARY) {
        fvec2_t point = cursor_goal(menu);
        int     hit   = cursor_unit(menu, point);
        G_SelectedTiccmd(TC_ORDER, hudview.units, hudview.unit_count, fixed2_from_fvec2(point), hit >= 0 ? hudview.units[hit]->id : 0);
    }
}

/* Selective unload: the transport sails to the clicked shore and drops
 * only this passenger there. The unload-all button is unchanged. */
static void unload_one(const menu_t *menu, uint32_t passenger) {
    if (!cargo_ship || !passenger) return;
    ticcmd_t order = {.order = TC_UNLOAD, .count = 1, .units = {cargo_ship}, .target = passenger, .position = fixed3_from_fixed2(fixed2_from_fvec2(cursor_goal(menu)), 0), .queued = (I_GetModState() & KMOD_SHIFT) != 0};
    G_QueueTiccmd(&order);
}

static void order_at(const menu_t *menu, int kind) {
    fvec2_t goal = cursor_goal(menu);
    if (kind == CK_REPAIR || kind == CK_BOARD || kind == CK_MOVE) {
        int hit = cursor_unit(menu, goal);
        if (kind == CK_MOVE) {
            uint32_t target = hit >= 0 && hudview.units[hit]->owner == consoleplayer ? hudview.units[hit]->id : 0;
            G_SelectedTiccmd(TC_MOVE, hudview.units, hudview.unit_count, fixed2_from_fvec2(goal), target);
        } else if (hit >= 0) {
            G_SelectedTiccmd(kind == CK_REPAIR ? TC_REPAIR : TC_BOARD, hudview.units, hudview.unit_count, fixed2_from_fvec2(goal), hudview.units[hit]->id);
        }
        return;
    }
    if (kind == CK_GROUND) {
        G_SelectedTiccmd(TC_ATTACK_GROUND, hudview.units, hudview.unit_count, fixed2_from_fvec2(goal), 0);
        return;
    }
    if (kind == CK_PATROL) {
        /* each peer takes the return point from each unit at command time */
        waypoints_t route = {.count = 1, .mode = WP_BACKTRACK, .points = {fvec2_cell(goal)}};
        G_PathOrder(hudview.units, hudview.unit_count, &route);
        return;
    }
    if (kind == CK_ATTACK) {
        int hit = cursor_unit(menu, goal);
        if (hit >= 0 && hudview.units[hit]->hp > 0) {
            G_SelectedTiccmd(TC_ATTACK, hudview.units, hudview.unit_count, fixed2_from_fvec2(goal), hudview.units[hit]->id);
            return;
        }
        G_SelectedTiccmd(TC_ATTACK, hudview.units, hudview.unit_count, fixed2_from_fvec2(goal), 0);
        return;
    }
    G_SelectedTiccmd(kind == CK_HARVEST ? TC_HARVEST : kind == CK_UNLOAD ? TC_UNLOAD : TC_MOVE,
                     hudview.units, hudview.unit_count, fixed2_from_fvec2(goal), 0);
}

static mobj_t *selected_builder(void) {
    if (hud.placement.builder) {
        mobj_t *worker = P_MobjById(hud.placement.builder);
        if (worker && worker->owner == consoleplayer && (worker->traits & MF_HARVESTER)) {
            return worker;
        }
    }
    for (int i = 0; i < hudview.unit_count; ++i) {
        mobj_t *unit = hudview.units[i];
        if (unit && P_MobjIsSelected(unit) && unit->owner == consoleplayer && unit->hp > 0 &&
            !unit->remove && (unit->traits & MF_HARVESTER)) return unit;
    }
    return NULL;
}

/* Native art is cached here; targeting and footprint drawing are shared. */
static void draw_placement(const menu_t *menu, const menuitem_t *item, irect_t rect) {
    (void)rect;
    const cmd_t *cmd = &shown[item - &items[IT_CMD]];
    uint16_t type = (uint16_t)(cmd->arg + 1);
    if (cmd->kind != CK_PLACE || !W2_Buildable(type)) return;
    mobj_t *builder = selected_builder();
    if (!builder) return;
    if (type != MT_HUMAN_WALL && type != MT_ORC_WALL) {
        W2_EnsureUnitSprite(type - 1);
    }
    HU_DrawPlacement(menu, type, builder);
}

/* The selected worker is sent to build; the price is paid when it arrives
 * (W2_ConstructOrder). The cursor cell is the footprint's top-left. */
static void place_building(menu_t *menu, menuitem_t *item, const cmd_t *cmd) {
    int pud = cmd->arg;
    if (pud < 0 || pud >= W2_TYPE_COUNT || !W2_Buildable((uint16_t)(pud + 1))) {
        set_note(hud_label(443, "Cannot build there."));
        M_MenuTarget(menu, NULL);
        return;
    }
    int *res = stock();
    if (!res || res[0] < cmd->gold || res[1] < cmd->wood || res[2] < cmd->oil) {
        w2_production_notice(!res || res[0] < cmd->gold ? W2_NO_GOLD : res[1] < cmd->wood ? W2_NO_WOOD : W2_NO_OIL);
        M_MenuTarget(menu, NULL);
        return;
    }
    mobj_t *builder = selected_builder();
    cell_t cell = fvec2_cell(cursor_goal(menu));
    if (!builder || !W2_CanPlace((uint16_t)(pud + 1), (ivec2_t){cell.x, cell.y}, builder) ||
        !G_ConstructOrder(builder, pud + 1, (ivec2_t){cell.x, cell.y})) {
        set_note(hud_label(443, "Cannot build there."));
        M_MenuTarget(menu, item);
        return;
    }
    S_Bark(&builder, 1, SE_ACK, true);
    set_note("");
    SDL_Keymod mods = I_GetModState();
    if ((mods & KMOD_ALT) && (mods & KMOD_SHIFT)) {
        menu->placement.builder = builder->id;
        M_MenuTarget(menu, item);
        return;
    }
    page = 0;
    M_MenuTarget(menu, NULL);
}

static void train_product(mobj_t *producer, const cmd_t *cmd) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, cmd->arg);
    set_note("");
    if (!producer || !product || !G_BuildOrder(producer, product->ui_id)) {
        set_note("Cannot train.");
    }
}

static void on_menu(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    if (action == MA_ACTIVATE && menu->app) M_StartControlPanel(menu->app);
}

static void on_slot(menu_t *menu, menuitem_t *item, menuaction_t action) {
    if (item->id < 0 || item->id >= 9) return;
    if (item->id < cargo_count) {
        if (action == MA_ACTIVATE) M_MenuTarget(menu, item);
        else if (action == MA_TARGET) unload_one(menu, cargo_id[item->id]);
        return;
    }
    if (action != MA_ACTIVATE) return;
    mobj_t *unit = slot_unit[item->id];
    if (!unit || unit->remove || unit->hp <= 0) return;
    if (portrait_count == 1) {
        M_CentreView(menu->app, fixed3_xy_to_fvec2(unit->core.position));
        return;
    }
    SDL_Keymod mods = I_GetModState();
    if (mods & KMOD_CTRL) {
        w2_select_type(menu->app, hudview.units, hudview.unit_count, unit, (mods & KMOD_SHIFT) != 0);
        return;
    }
    if (mods & KMOD_SHIFT) {
        P_MobjSetSelected(unit, false);
        return;
    }
    for (int i = 0; i < hudview.unit_count; ++i) {
        P_MobjSetSelected(hudview.units[i], false);
    }
    P_MobjSetSelected(unit, true);
}

static void on_command(menu_t *menu, menuitem_t *item, menuaction_t action) {
    int slot = (int)(item - &items[IT_CMD]);
    if (slot < 0 || slot >= 9) return;
    const cmd_t *cmd = &shown[slot];
    if (action == MA_CANCEL) {
        menu->placement.builder = 0;
        return;
    }
    if (action == MA_ACTIVATE && (I_GetModState() & KMOD_CTRL) && (cmd->kind == CK_SPELL || cmd->kind == CK_REPAIR)) {
        int      spell = cmd->kind == CK_REPAIR ? 0 : cmd->arg;
        ticcmd_t order = {.order = TC_AUTO, .product = spell};
        for (int i = 0; i < hudview.unit_count && order.count < MAXCOMMANDUNITS; ++i) {
            mobj_t *unit = hudview.units[i];
            if (P_MobjIsSelected(unit) && unit->owner == consoleplayer && W2_AutoAvailable(unit, spell)) {
                order.units[order.count++] = unit->id;
                order.target |= !W2_AutoEnabled(unit, spell);
            }
        }
        if (order.count) {
            M_MenuTarget(menu, NULL);
            G_QueueTiccmd(&order);
        }
        return;
    }
    bool demolish = cmd->kind == CK_SPELL && cmd->arg == W2_SPELL_DEMOLISH && !W2_Legacy();
    if (action == MA_TARGET || (action == MA_ACTIVATE && demolish)) {
        if (cmd->kind == CK_SPELL) {
            fvec2_t  goal  = demolish ? (fvec2_t){0} : cursor_goal(menu);
            int      hit   = demolish ? -1 : cursor_unit(menu, goal);
            ticcmd_t order = {.order = TC_SPELL, .product = cmd->arg, .position = fixed3_from_fixed2(fixed2_from_fvec2(goal), 0), .target = hit >= 0 ? hudview.units[hit]->id : 0, .queued = (I_GetModState() & KMOD_SHIFT) != 0};
            for (int i = 0; i < hudview.unit_count && order.count < MAXCOMMANDUNITS; ++i) {
                mobj_t *unit = hudview.units[i];
                if (P_MobjIsSelected(unit) && unit->owner == consoleplayer && W2_CanCast(unit, cmd->arg)) {
                    order.units[order.count++] = unit->id;
                }
            }
            G_QueueTiccmd(&order);
        }
        else if (cmd->kind == CK_PLACE) place_building(menu, item, cmd);
        else if (cmd->kind == CK_MOVE || cmd->kind == CK_ATTACK || cmd->kind == CK_HARVEST ||
                 cmd->kind == CK_REPAIR || cmd->kind == CK_PATROL || cmd->kind == CK_BOARD || cmd->kind == CK_UNLOAD ||
                 cmd->kind == CK_GROUND)
            order_at(menu, cmd->kind);
        return;
    }
    if (action != MA_ACTIVATE || !cmd->kind) return;
    switch (cmd->kind) {
    case CK_EXPLORE:
        G_SelectedTiccmd(TC_EXPLORE, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    case CK_CANCEL_PRODUCTION:
        G_SelectedTiccmd(TC_CANCEL_PRODUCTION, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    case CK_MOVE: case CK_ATTACK: case CK_HARVEST: case CK_PLACE: case CK_REPAIR: case CK_PATROL: case CK_SPELL:
    case CK_BOARD: case CK_UNLOAD: case CK_GROUND:
        M_MenuTarget(menu, item);
        break;
    case CK_STOP:
        G_SelectedTiccmd(TC_STOP, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    case CK_RETURN: {
        G_SelectedTiccmd(TC_RETURN_GOODS, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    }
    case CK_PAGE:
        page = cmd->arg;
        M_MenuTarget(menu, NULL);
        break;
    case CK_CANCEL:
        page = 0;
        M_MenuTarget(menu, NULL);
        break;
    case CK_CANCEL_BUILD: {
        mobj_t *own = NULL;
        living_selected(&own);
        if (own && !G_CancelConstructionOrder(own)) set_note("Cannot cancel.");
        break;
    }
    case CK_TRAIN: {
        mobj_t *own = NULL;
        living_selected(&own);
        train_product(own, cmd);
        break;
    }
    case CK_STAND:
        G_SelectedTiccmd(TC_STAND_GROUND, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    default: break;
    }
}

static void draw_minimap(const menu_t *menu, const menuitem_t *item, irect_t rect) {
    (void)item;
    if (!menu->app || level.width <= 0 || level.height <= 0 || rect.w <= 0 || rect.h <= 0) return;
    const tileset_t *tiles = W2_MapTerrain() ? hudview.tileset : NULL;
    uint8_t unseen = V_NearestIndex(0xff000000u);
    uint8_t own = V_NearestIndex(0xff00ff00u);
    uint8_t neutral = V_NearestIndex(0xffc0c0c0u);
    int scale_x = rect.w * 100 / level.width;
    int scale_y = rect.h * 100 / level.height;
    if (scale_x < 1) scale_x = 1;
    if (scale_y < 1) scale_y = 1;
    irect_t clip = V_GetClip();
    V_SetClip(rect);
    for (int py = 0; py < rect.h; ++py) {
        int gy = L_ScreenY(&level, py * level.height / rect.h);
        for (int px = 0; px < rect.w; ++px) {
            int gx = px * level.width / rect.w;
            uint8_t color = unseen;
            if (tiles && tiles->indices && L_Contains(&level, gx, gy) &&
                P_SightBrightness(&level, (ivec2_t){ gx, gy }) > 0) {
                int tile = level.tile_ids[L_Index(&level, gx, gy)];
                if (tiles->tile_lookup)
                    tile = tile < tiles->tile_lookup_count ? tiles->tile_lookup[tile] : -1;
                /* Wargus/Stratagus GetTileGraphicPixel: native tile samples,
                 * not hand-picked colors for grass, water and trees. */
                int x = 7 + ((px * 100) % scale_x) / 100 * 8;
                int y = 6 + ((py * 100) % scale_y) / 100 * 8;
                if (tile >= 0 && tile < tiles->count && x < tiles->tile_w && y < tiles->tile_h)
                    color = tiles->indices[((size_t)tile * tiles->tile_h + y) * tiles->tile_w + x];
            }
            V_DrawPoint((ivec2_t){ rect.x + px, rect.y + py }, color);
        }
    }
    R_DrawMinimapFog(&level, rect);
    /* last seen buildings go below live units. Never inspect a hidden
     * actor to decide whether it is still standing. */
    const sightmemory_t *memory = NULL;
    int                  known  = P_SightMemory(&memory);
    for (int i = -known; i < hudview.unit_count; ++i) {
        fixed3_t at;
        int      type;
        int      owner;
        if (i < 0) {
            const sightmemory_t *seen = &memory[i + known];
            at    = seen->core.position;
            type  = seen->type_id;
            owner = seen->owner;
            if (P_SightBrightness(&level, fixed2_cell(fixed3_xy(at))) != 10) {
                continue;
            }
        } else {
            const mobj_t *unit = hudview.units[i];
            if (!unit || unit->remove || unit->hp <= 0 || (!P_VisibleToPlayer(unit) && !W2_Revealed(unit))) {
                continue;
            }
            at    = unit->core.position;
            type  = unit->type_id;
            owner = unit->owner;
        }
        if (type <= 0 || type > W2_TYPE_COUNT || (mobjinfo[type].w2.flags & W2_CRITTER)) {
            continue;
        }
        isize2_t footprint = mobjinfo[type].w2.footprint;
        fvec2_t  pos       = fvec2_sub(fixed3_xy_to_fvec2(at), (fvec2_t){footprint.w * 0.5f, footprint.h * 0.5f});
        int      x         = rect.x + (int)(pos.x * (float)rect.w / (float)level.width);
        int      y         = rect.y + (int)(L_ScreenYF(&level, pos.y) * (float)rect.h / (float)level.height);
        uint8_t  color     = owner == consoleplayer ? own : owner >= 8 ? neutral : 208 + owner * 4;
        if (type == MT_GOLD_MINE) {
            color = V_NearestIndex(0xffffff00u);
        }
        V_FillRect((irect_t){x + 1, y + 1, footprint.w * rect.w / level.width + 1, footprint.h * rect.h / level.height + 1}, color);
    }
    irect_t world = G_WorldViewport(menu->app);
    cell_t tl = R_ScreenToGrid(menu->app, world.x, world.y);
    cell_t br = R_ScreenToGrid(menu->app, world.x + world.w - 1, world.y + world.h - 1);
    int vx = rect.x + tl.x * rect.w / level.width;
    int vy = rect.y + L_ScreenY(&level, tl.y) * rect.h / level.height;
    int vw = (br.x - tl.x) * rect.w / level.width;
    int vh = (br.y - tl.y) * rect.h / level.height;
    if (vw < 2) vw = 2;
    if (vh < 2) vh = 2;
    V_DrawRectOutline((irect_t){ vx, vy, vw, vh }, V_NearestIndex(0xffffffffu));
    V_SetClip(clip);
}

static void draw_info(const menu_t *menu, const menuitem_t *item, irect_t rect) {
    if (portrait_count != 1 || !portrait) return;
    int pud = (int)portrait->type_id - 1;
    if (pud < 0 || pud >= W2_TYPE_COUNT) return;
    char name[64], hp[80];
    const mobjinfo_t *type = &mobjinfo[portrait->type_id];
    bool              site = W2_UnderConstruction(portrait);
    const production_t *prod = portrait->production;
    if (portrait->owner == consoleplayer && (site || (prod && prod->queue_count))) {
        int         completed = site ? W2_BuildProgress(portrait) : 100 * w2_order_progress(prod) / 255;
        const char *label     = hud_label(434, "% Complete");
        int scale = V_GetDrawScale();
        if (irect_contains(M_MenuItemRect(menu, item), (ivec2_t){menu->cursor.x / scale, menu->cursor.y / scale})) {
            int ticks   = site ? portrait->w2.build_left_tics : prod->time_left_ms / RTS_TICK_MS;
            int seconds = (ticks + RTS_TICRATE - 1) / RTS_TICRATE;
            snprintf(hp, sizeof(hp), "%d:%02d", seconds / 60, seconds % 60);
            label = hp;
        }
        V_FillRect((irect_t){rect.x + 12, rect.y + 153, 152 * completed / 100, 14}, V_NearestIndex(0xff306404u));
        draw_ink(rect.x + 12 + (152 - V_TextWidth(&art.font, label)) / 2, rect.y + 154, label);
        if (prod && prod->queue_count > 1) {
            return;
        }
    }
    if (!w2_label_copy(1, portrait->type_id, name, sizeof(name))) {
        if (type->label) {
            snprintf(name, sizeof(name), "%s", type->label);
        } else {
            pretty_name(type->name, name, sizeof(name));
        }
    }
    char *second = NULL;
    if (V_TextWidth(&art.font, name) > 110) {
        second = strrchr(name, ' ');
        if (second) *second++ = '\0';
    }
    draw_ink(rect.x + 114 - V_TextWidth(&art.font, name) / 2, rect.y + 11, name);
    if (second)
        draw_ink(rect.x + 114 - V_TextWidth(&art.font, second) / 2, rect.y + 25, second);
    if (portrait->owner >= 8) {
        for (int i = 0; i < level.resource_vent_count; ++i) {
            if (level.resource_vents[i].source_id != portrait->id) continue;
            snprintf(hp, sizeof(hp), "%s: %d", level.resource_vents[i].resource_type == 2 ? "Oil" : "Gold",
                     level.resource_vents[i].amount);
            draw_ink(rect.x + 88 - V_TextWidth(&art.font, hp) / 2, rect.y + 86, hp);
        }
        return;
    }
    if (portrait->owner != consoleplayer) return;
    snprintf(hp, sizeof(hp), "%d/%d", portrait->hp, portrait->max_hp);
    V_DrawText((ivec2_t){rect.x + 35 - V_TextWidth(&art.small_font, hp) / 2, rect.y + 61},
               &art.small_font, hp, V_RemapPalette(art.small_font.sprite.source_palette));
    int bar = 50;
    int filled = portrait->max_hp > 0 ? portrait->hp * bar / portrait->max_hp : 0;
    if (filled < 0) filled = 0;
    if (filled > bar) filled = bar;
    V_FillRect((irect_t){ rect.x + 8, rect.y + 51, bar, 7 }, V_NearestIndex(0xff000000u));
    if (filled > 0)
        V_FillRect((irect_t){ rect.x + 9, rect.y + 52, filled > 2 ? filled - 2 : 0, 5 },
                   V_NearestIndex(0xff00fc00u));
    if (site) {
        return;
    } else if (prod && prod->queue_count) {
        int         kind  = prod->product_class;
        const char *label = kind == RTS_PRODUCT_UNIT ? hud_label(422, "Training:") : kind == RTS_PRODUCT_UPGRADE ? hud_label(425, "Researching:") : hud_label(423, "Upgrading:");
        draw_ink(items[IT_TRAIN].rect.x - V_TextWidth(&art.font, label) - 8, items[IT_TRAIN].rect.y + 6, label);
    } else if (type->w2.flags & W2_MOBILE) {
        snprintf(hp, sizeof(hp), "%s %d", hud_label(411, "Level"), W2_UnitLevel(portrait));
        draw_ink(rect.x + 164 - V_TextWidth(&art.font, hp), rect.y + 41, hp);
        snprintf(hp, sizeof(hp), "%d", W2_Armor(portrait));
        draw_stat((ivec2_t){rect.x + 100, rect.y + 71}, 412, "Armor:", hp);
        if (type->damage) {
            int basic    = W2_BasicDamage(portrait);
            int piercing = W2_PiercingDamage(portrait);
            int maximum  = basic + piercing;
            snprintf(hp, sizeof(hp), "%d-%d", (piercing + 1) / 2, maximum > 255 ? 255 : maximum);
            draw_stat((ivec2_t){rect.x + 100, rect.y + 86}, 413, "Damage:", hp);
        }
        snprintf(hp, sizeof(hp), "%d", fixed_floor_int(W2_AttackRange(portrait)));
        draw_stat((ivec2_t){rect.x + 100, rect.y + 102}, 414, "Range:", hp);
        snprintf(hp, sizeof(hp), "%d", W2_SightRange(portrait));
        draw_stat((ivec2_t){rect.x + 100, rect.y + 118}, 415, "Sight:", hp);
        snprintf(hp, sizeof(hp), "%d", type->w2.mana.max ? portrait->w2.mana : type->w2.speed);
        draw_stat((ivec2_t){rect.x + 100, rect.y + 133}, type->w2.mana.max ? 417 : 416, type->w2.mana.max ? "Mana:" : "Speed:", hp);
    } else if (type->w2.flags & W2_HALL) {
        draw_ink(rect.x + 16, rect.y + 71, hud_label(427, "Production"));
        int gold = W2_ResourceIncome(portrait->owner, 0) - 100;
        snprintf(hp, sizeof(hp), "100%s", gold ? (gold == 20 ? "+20" : "+10") : "");
        draw_stat((ivec2_t){rect.x + 85, rect.y + 86}, 428, "Gold:", hp);
        draw_stat((ivec2_t){rect.x + 85, rect.y + 102}, 429, "Lumber:", W2_ResourceIncome(portrait->owner, 1) > 100 ? "100+25" : "100");
        draw_stat((ivec2_t){rect.x + 85, rect.y + 118}, 430, "Oil:", W2_ResourceIncome(portrait->owner, 2) > 100 ? "100+25" : "100");
    } else if (pud == 58 || pud == 59) {
        w2_food_t food = w2_food(consoleplayer);
        const char *usage = hud_label(419, "Usage");
        draw_ink(rect.x + 100 - V_TextWidth(&art.font, usage), rect.y + 71, usage);
        snprintf(hp, sizeof(hp), "%d", food.supply);
        draw_stat((ivec2_t){rect.x + 100, rect.y + 86}, 420, "Supply:", hp);
        snprintf(hp, sizeof(hp), "%d", food.used);
        draw_stat((ivec2_t){rect.x + 100, rect.y + 102}, 421, "Demand:", hp);
    } else if (pud == 76 || pud == 77) {
        draw_ink(rect.x + 16, rect.y + 86, hud_label(427, "Production"));
        draw_stat((ivec2_t){rect.x + 85, rect.y + 102}, 429, "Lumber:", "100+25");
    }
}

static void draw_resources(const menu_t *menu, const menuitem_t *item, irect_t rect) {
    (void)item;
    int      *res      = stock();
    w2_food_t food     = w2_food(consoleplayer);
    char      text[32];
    int       width    = menu->app ? menu->app->win.w / R_UIScale(menu->app) : 640;
    snprintf(text, sizeof(text), "%d", res ? res[0] : 0);
    draw_ink(rect.x + 18, rect.y + 1, text);
    snprintf(text, sizeof(text), "%d", res ? res[1] : 0);
    draw_ink(rect.x + 93, rect.y + 1, text);
    snprintf(text, sizeof(text), "%d", res ? res[2] : 0);
    draw_ink(rect.x + 168, rect.y + 1, text);
    snprintf(text, sizeof(text), "%d/%d", food.used, food.supply);
    draw_ink(width - 16 - 154 + 18, rect.y + 1, text);
}

static void draw_status(const menu_t *menu, const menuitem_t *item, irect_t rect) {
    (void)item;
    const w2_mission_t *mission = level.mission;
    if (netgame && (net_waiting || (mission && mission->waiting_for_result && !level.outcome))) {
        /* the Russian CD uses CP866 for "Вы выбыли. Игра продолжается." */
        char caption[32];
        bool ru = w2_label_copy(STR_RANKS, 39, caption, sizeof(caption)) && !strcmp(caption, "\x90\xa0\xa7\xa3\xe0\xae\xac");
        if (net_waiting) {
            /* ожидание игрока */
            draw_ink(rect.x + 2, rect.y + 2, ru ? "\x8e\xa6\xa8\xa4\xa0\xad\xa8\xa5\x20\xa8\xa3\xe0\xae\xaa\xa0\x2e\x2e\x2e" : "Waiting for player...");
            return;
        }
        draw_ink(rect.x + 2, rect.y + 2, ru ? "\x82\xeb \xa2\xeb\xa1\xeb\xab\xa8. \x88\xa3\xe0\xa0 \xaf\xe0\xae\xa4\xae\xab\xa6\xa0\xa5\xe2\xe1\xef." : "You are out. The match is still in progress.");
        return;
    }
    /* derive a waiting order's reason from the world, even after reselect or load */
    const production_t *queue   = portrait_count == 1 && portrait && portrait->owner == consoleplayer ? portrait->production : NULL;
    const menuitem_t   *hover   = M_MenuHover(menu);
    const char         *message = note;
    char                reason[96] = {0};
    if (queue && queue->product_class == RTS_PRODUCT_UNIT && !queue->time_left_ms) {
        int error = w2_production_limit(consoleplayer, queue->actor_id);
        if (error) {
            production_message(error, reason, sizeof(reason));
            message = reason;
        }
    }
    if (!hover || !hover->tooltip || !hover->tooltip[0]) {
        draw_ink(rect.x + 2, rect.y + 2, message);
        return;
    }
    draw_ink(rect.x + 2, rect.y + 2, hover->tooltip);
    if (hover < &items[IT_CMD] || hover >= &items[IT_CMD + 9]) {
        return;
    }
    const cmd_t *cmd     = &shown[hover - &items[IT_CMD]];
    const int    costs[] = {cmd->gold, cmd->wood, cmd->oil};
    int          x       = rect.x + 2 + V_TextWidth(&art.font, hover->tooltip);
    for (int i = 0; i < 3; ++i) {
        if (!costs[i]) {
            continue;
        }
        irect_t icon = {x + art.font.glyph_width[' '], rect.y + 1, 14, 14};
        R_DrawSprite(&art.resource_icons, i, -1, NULL, &icon, 0, 16);
        char value[16];
        snprintf(value, sizeof(value), "%d", costs[i]);
        draw_ink(icon.x + 18, rect.y + 2, value);
        x = icon.x + 18 + V_TextWidth(&art.font, value);
    }
    /* keep the reason beside the price when both fit in the status bar */
    if (production_error || message == reason) {
        int right = rect.x + rect.w - 2 - V_TextWidth(&art.font, message);
        if (right >= x + art.font.glyph_width[' ']) {
            draw_ink(right, rect.y + 2, message);
        }
    }
}

static void draw_slot(const menu_t *menu, const menuitem_t *item, irect_t rect) {
    (void)menu;
    const mobj_t *unit = slot_unit[item->id];
    if (portrait_count == 1 || !unit || unit->owner != consoleplayer || unit->max_hp <= 0) return;
    irect_t bar = {rect.x - 1, rect.y + 42, 50, 7};
    V_FillRect(bar, V_NearestIndex(0xff000000u));
    int fill = unit->hp * (bar.w - 2) / unit->max_hp;
    V_FillRect((irect_t){bar.x + 1, bar.y + 1, fill, bar.h - 2}, V_NearestIndex(0xff00fc00u));
}

menu_t  *G_InitHUD(app_t *app, const char *data_root) {
    const w2_pud_t *pud = level.native_data;
    portrait_page = 0;
    page          = 0;
    command_id    = 0;
    hud.lifted    = false;
    hud.held      = NULL;
    M_MenuTarget(&hud, NULL);
    set_note("");
    if (!laid_out) {
        layout();
        hud.refresh = refresh;
        laid_out = true;
    }
    snprintf(root_copy, sizeof(root_copy), "%s", data_root && data_root[0] ? data_root : "data/WAR2");
    w2_load_hud_art(root_copy, pud ? pud->era : 0, orc_side(), &art);
    use_sheet(&items[IT_MENUBACK], &art.menu_button);
    use_sheet(&items[IT_MENU], &art.menu_widgets);
    use_sheet(&items[IT_MAPFRAME], &art.minimap);
    use_sheet(&items[IT_INFO], &art.info);
    use_sheet(&items[IT_PANEL], &art.buttons);
    use_sheet(&items[IT_RESOURCE], &art.resource);
    use_sheet(&items[IT_STATUS], &art.status);
    use_sheet(&items[IT_FILLER], &art.filler);
    items[IT_MENU].font = art.font.sprite.numimages ? &art.font : NULL;
    items[IT_MENU].ink = 0;
    for (int s = 0; s < MS_STATES; ++s) {
        items[IT_MENU].look[s].cell = s == MS_PUSHED ? 5 : 4;
        items[IT_MENU].look[s].palette = 1;
    }
    for (int i = IT_GOLD; i <= IT_OIL; ++i) items[i].sheet = &art.resource_icons;
    items[IT_MENU].fill = items[IT_MENU].sheet ? 0 : 0xff18242du;
    hud.app = app;
    return &hud;
}

void     G_ShutdownHUD(void) {
    hud.app = NULL;
    hudview = (hudview_t){0};
    w2_free_hud_art(&art);
}
