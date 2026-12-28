#define _DEFAULT_SOURCE
#include "engine.h"
#include "dark-colony.h"
#include "dc_local.h"
#include "i_platform.h"
#include "info.h"
#include "gamestat.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The HUD is the MAINE screen script. Its controls keep their native IDs,
 * after the chrome that draws under them and before the items that have no
 * control of their own. */
enum {
    COLUMN_REST, COLUMN, STRIP, FIRST_CONTROL,
    NUMCONTROLS = 207,
    MINIMAP = FIRST_CONTROL + NUMCONTROLS, STATUS, LABEL, MESSAGE, DAYS, ENTER, KP_ENTER, NUMITEMS
};

/* MAINE text fields: in_text 79 (the pointer's label above Build), 148 (the
 * message strip), 234 (days, set by 0x437824) and scount 75 (money). */
enum { PREVIOUS_MESSAGE = 147, NEXT_MESSAGE = 149 };
enum { FIELD_LABEL, FIELD_MESSAGE, FIELD_DAYS, FIELD_MONEY, NUMFIELDS };
static const int field_ids[NUMFIELDS] = {79, 148, 234, 75};
static const int field_items[NUMFIELDS] = {LABEL, MESSAGE, DAYS, STATUS};

typedef struct {
    irect_t rect;
    int palette;  /* PALETTE.RMP row: intens * 8 + remap */
    int picture;  /* scount: the frame of digit 0 */
    bool centered;
} hudfield_t;

typedef StaticProductDefinition ProductButton;

typedef struct {
    menuitem_t     items[NUMITEMS];
    menu_t         menu;
    char           labels[NUMCONTROLS][40]; /* textmsg: shown while the pointer is on the control */
    hudfield_t     fields[NUMFIELDS];
    bitmapfont_t   font;
    spritesheet_t  background;
    int            tab;
    bool           allies;
    uint8_t        recipients;
    waypoints_t    waypoints;
    controlgroup_t patrol;
    const mobj_t  *selected;
    bool           product_mode;
    uint32_t       inspected;
    uint32_t       pointed;
} dc_hud_t;

static dc_hud_t *hud;

static bool deployed(const mobj_t *unit)                                                              {
    return (unit->traits & MF_TURRET) || unit->native_type_id == DC_TYPE_EXPLOITER_DEPLOYED || unit->native_type_id == DC_TYPE_BROZAAR_DEPLOYED;
}

void        DC_Inspect(const mobj_t *unit)                                                            {
    if (hud) {
        hud->inspected = unit && unit->owner != consoleplayer ? unit->id : 0;
    }
}

void        DC_PointAt(const app_t *app, mobj_t *const *units, int count, const spritecache_t *cache) {
    if (!hud || hud->menu.app != app) {
        return;
    }
    hud->pointed = 0;
    if (!app->dragging_select && irect_contains(G_WorldViewport(app), app->mouse)) {
        int pick = R_PickUnit(app, &level, units, count, NULL, cache, gameinfo, app->mouse.x, app->mouse.y, -1);
        if (pick >= 0 && (deployed(units[pick]) || (units[pick]->owner != consoleplayer && DC_ModuleSlot(units[pick]->type_id) >= 0))) {
            hud->pointed = units[pick]->id;
        }
    }
}

bool        DC_Highlighted(const mobj_t *unit)                                                        {
    return hud && unit->id && unit->id == (hud->pointed ? hud->pointed : hud->inspected);
}

static menuitem_t *control(dc_hud_t *h, int id) {
    return &h->items[FIRST_CONTROL + id];
}

/* The sidebar column keeps its place at the top-right corner of a larger
 * screen; only the message strip below the world follows the bottom edge. */
static int anchor_at(irect_t rect) {
    return rect.x >= 516 ? MANCHOR_RIGHT : rect.y >= 455 ? MANCHOR_BOTTOM : 0;
}

static irect_t placed(const menu_t *menu, irect_t rect) {
    return M_MenuItemRect(menu, &(menuitem_t){.rect = rect, .anchor = anchor_at(rect)});
}

irect_t G_WorldViewport(const app_t *app) {
    int scale = R_UIScale(app);
    int w = app ? app->win.w - 124 * scale : 0, h = app ? app->win.h - 25 * scale : 0;
    return (irect_t){0, 0, w > 0 ? w : 1, h > 0 ? h : 1};
}

static void dc_ui_stroke(irect_t rect, uint32_t argb) {
    V_DrawRectOutline(rect, V_NearestIndex(argb));
}

static const mobj_t *dc_first_selected_unit(mobj_t *const *units, int unit_count) {
    if (!units) return NULL;
    for (int i = 0; i < unit_count; ++i) {
        if (P_MobjIsSelected(units[i]) && !units[i]->remove) return units[i];
    }
    return NULL;
}

static bool dc_selected_unit_is_player_building(const mobj_t *selected) {
    return selected && selected->owner == consoleplayer && !selected->remove && selected->hp > 0 &&
        !(selected->traits & MF_MOBILE) &&
        selected->type_id >= MT_EXCOPOD;
}

static int dc_available_products(mobj_t *const *units, int unit_count, int tab,
                                  const ProductButton *out[16]) {
    static ProductButton products[64];
    int count = 0;
    bool research = tab == 1;
    int source_count = G_ModelGetProducts(NULL, consoleplayer, products, 64);
    for (int i = 0; i < source_count && count < 16; ++i) {
        const ProductButton *product = &products[i];
        if ((product->product_class == RTS_PRODUCT_UPGRADE) != research) continue;
        if (!level.purchases[consoleplayer][product->row_id].selected &&
            !G_ModelProductAvailableForUnits(units, unit_count, product)) continue;
        if (product->product_class == RTS_PRODUCT_BUILDING) {
            bool exists = false;
            for (int j = 0; j < unit_count; ++j)
                if (units[j]->owner == consoleplayer && !units[j]->remove && units[j]->hp > 0 &&
                    DC_ProductActorMatches(units[j]->type_id, G_ModelActorIdForProduct(product))) exists = true;
            if (exists) continue;
        }
        out[count++] = product;
    }
    return count;
}

static const char *dc_selected_building_label(const mobj_t *selected) {
    if (!selected) return "";
    switch (selected->type_id) {
    case MT_EXCOPOD:         return DC_Caption("Exo-Ctr",    "ЭКЗО-ЦЕНТР");
    case MT_BRRKPOD:         return DC_Caption("Barracks",   "КАЗАРМА");
    case MT_ROBOPOD:         return DC_Caption("Robo-Ftr",   "РОБОЗАВОД");
    case MT_ROBOPOD2:        return DC_Caption("Robo-Ftr+",  "РОБОЗАВОД+");
    case MT_SCNCPOD:         return DC_Caption("Sci-Pod",    "ЛАБОРАТОРИЯ");
    case MT_SCNCPOD2:        return DC_Caption("Sci-Pod+",   "ЛАБОРАТОРИЯ+");
    case MT_RSCHPOD:         return DC_Caption("Rsch-Bay",   "ИССЛЕДОВАНИЯ");
    case MT_ALIEN_MINDHIVE:  return DC_Caption("Mind-Hive",  "УЛЕЙ РАЗУМА");
    case MT_ALIEN_WARHIVE:   return DC_Caption("War. Fold",  "БОЕВОЙ УЛЕЙ");
    case MT_ALIEN_BRDRHIVE:  return DC_Caption("Gene-Sac",   "ГЕННЫЙ МЕШОК");
    case MT_ALIEN_BRDRHIVE2: return DC_Caption("Gene-Upgrd", "ГЕННЫЙ МЕШОК+");
    case MT_ALIEN_MINDHIVE2: return DC_Caption("Breed-Pod",  "ИНКУБАТОР");
    case MT_ALIEN_MINDHIVE3: return DC_Caption("Pod-Upgrd",  "ИНКУБАТОР+");
    case MT_ALIEN_RSCHIVE:   return DC_Caption("Neur-Hive",  "НЕЙРОУЛЕЙ");
    default: return "";
    }
}

static int dc_commands(mobj_t *const *units, int count, int ids[6]) {
    const int primary[] = {-1,138,139,140,141,142,142,37};
    const int secondary[] = {-1,144,145,146,197,143,198};
    int first = 0, second = 0;
    ids[0] = 150; ids[1] = 33; ids[2] = 35; ids[3] = 36;
    for (int i = 0; i < count; ++i) {
        const mobj_t *actor = units[i];
        if (!P_MobjIsSelected(actor) || actor->owner != consoleplayer || actor->remove ||
            actor->hp <= 0 || actor->native_type_id >= GAMESTAT_UNIT_COUNT) continue;
        const DcGamestatUnit *type = &dc_gamestat_units[actor->native_type_id];
        unsigned flags = type->values[DC_COLUMN_PRIMARY]; /* DC type +0x104. */
        if (!(flags & 0x80) || ((flags & 0x40) && actor->ability_charge > DC_INSPIRATION_COST) || actor->ability_charge == DC_MAX_CHARGE) {
            int ability = flags & 0x3f;
            if (ability) first = !first || first == ability ? ability : 7;
        }
        flags = type->values[DC_COLUMN_SECONDARY]; /* DC type +0x108. */
        if ((actor->native_type_id == DC_TYPE_SARGE || actor->native_type_id == DC_TYPE_GORREM) && (actor->ability_charge != DC_MAX_CHARGE || DC_WeaponLevel(actor) != 2)) {
            continue;
        }
        if (!(flags & 0x80) || actor->ability_charge == DC_MAX_CHARGE) {
            int ability = flags & 0x3f;
            if (ability) second = !second || second == ability ? ability : 5;
        }
    }
    int n = 4;
    if (first > 0 && first < 8) ids[n++] = primary[first];
    if (second > 0 && second < 7) ids[n++] = secondary[second];
    return n;
}

/* ── routines ───────────────────────────────────────────────────────────── */

// keep the recipients stable while the player is marking points
static bool patrol_selection(dc_hud_t *h, bool begin) {
    int count = 0;
    for (int i = 0; i < hudview.unit_count; ++i) {
        const mobj_t *unit = hudview.units[i];
        if (!P_MobjIsSelected(unit) || unit->owner != consoleplayer || unit->remove || unit->hp <= 0 || !(unit->traits & MF_MOBILE) || !G_UnitCommandable(unit)) {
            continue;
        }
        if (count == MAXCOMMANDUNITS) {
            return false;
        }
        if (begin) {
            h->patrol.ids[count] = unit->id;
        } else if (count >= h->patrol.count || h->patrol.ids[count] != unit->id) {
            return false;
        }
        ++count;
    }
    if (begin) {
        h->patrol.count = count;
    }
    return count && count == h->patrol.count;
}

static void finish_waypoints(dc_hud_t *h, bool submit) {
    if (submit && h->waypoints.count && patrol_selection(h, false)) {
        h->waypoints.mode = WP_LOOP;
        G_PathOrder(hudview.units, hudview.unit_count, &h->waypoints);
    }
    h->waypoints    = (waypoints_t){0};
    h->patrol.count = 0;
    M_MenuTarget(&h->menu, NULL);
}

static void command(menu_t *menu, menuitem_t *item, menuaction_t action) {
    dc_hud_t *h = menu->owner;
    int id = item->id;
    if (action == MA_TARGET) {
        /* Waypoints: seven at most; clicking the first or last again ends
         * the route. Other orders keep waiting until the right button. */
        if ((id >= 143 && id <= 146) || id == 197 || id == 198) {
            cell_t cell = R_ScreenToMapGrid(menu->app, &level, menu->cursor.x, menu->cursor.y);
            if (L_Contains(&level, cell.x, cell.y) && G_SelectedTiccmd(id == 146 ? TC_ATTACK_GROUND : TC_SPELL, hudview.units, hudview.unit_count, fixed2_cell_center(cell), id == 146 ? 0 : (uint32_t)id)) {
                return;
            }
        } else if (id == 36) {
            cell_t cell = R_ScreenToMapGrid(menu->app, &level, menu->cursor.x, menu->cursor.y);
            int    count = h->waypoints.count;
            if (!L_Contains(&level, cell.x, cell.y)) {
                finish_waypoints(h, false);
                return;
            }
            if (count == 7 || (count && (ivec2_equal(cell, h->waypoints.points[0]) || ivec2_equal(cell, h->waypoints.points[count - 1])))) {
                finish_waypoints(h, true);
                return;
            }
            h->waypoints.points[h->waypoints.count++] = cell;
        }
        M_MenuTarget(menu, item);
        return;
    }
    if (id == 36 && (action == MA_CANCEL || action == MA_SECONDARY)) {
        finish_waypoints(h, action == MA_SECONDARY);
        return;
    }
    if (action != MA_ACTIVATE) return;
    if (menu->target == control(h, 36)) {
        finish_waypoints(h, false);
    }
    if (id == 204) {
        ticcmd_t chat = {.order = TC_CHAT, .target = h->recipients | (1u << consoleplayer)};
        snprintf(chat.text, sizeof(chat.text), "%s", item->text);
        if (!chat.text[0] || G_QueueTiccmd(&chat)) M_MenuEdit(menu, NULL);
        return;
    }
    switch (id) {
    case 0: case 1: case 2:
        h->tab = id;
        h->allies = false;
        M_MenuTarget(menu, NULL);
        break;
    case 19: G_QueueTiccmd(&(ticcmd_t){.order = TC_SUBMIT}); break;
    case 36:
        if (patrol_selection(h, true)) {
            M_MenuTarget(menu, item);
        }
        break;
    case 62: DC_OpenQuitDialog(menu->app); break;
    case 64: DC_OpenOptionsDialog(menu->app); break;
    case 63: DC_OpenSave(menu->app); break;
    case PREVIOUS_MESSAGE:
    case NEXT_MESSAGE:
        DC_Message(I_GetTicks(), id == PREVIOUS_MESSAGE ? -1 : 1, NULL);
        break;
    case 151: h->allies = true; break;
    case 202: DC_OpenObjectives(menu->app); break;
    case 196: G_QueueTiccmd(&(ticcmd_t){.order = TC_PAUSE}); break;
    case 150: case 138:
        G_SelectedTiccmd(TC_STOP, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    case 33: case 35:
        G_SelectedTiccmd(TC_MODE, hudview.units, hudview.unit_count, (fixed2_t){0}, id == 33);
        break;
    case 139: case 140: case 141: case 142: case 37:
        G_SelectedTiccmd(TC_DEPLOY, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
        break;
    default:
        if (id >= 154 && id <= 195) {
            int row = (id - 154) / 6, column = (id - 154) % 6;
            int player = row >= consoleplayer ? row + 1 : row;
            if (!DC_PlayerActive(player)) break;
            if (column < 2) {
                bool offer = !(level.alliance_offers[column][consoleplayer] & (1u << player));
                G_QueueTiccmd(&(ticcmd_t){.order = column ? TC_SHARE_SIGHT : TC_ALLY,
                    .target = player, .product = offer});
            } else if (column == 2) h->recipients ^= 1u << player;
            else if (column == 4) G_QueueTiccmd(&(ticcmd_t){.order = TC_GIVE, .target = player});
            break;
        }
        M_MenuTarget(menu, item);
        h->waypoints = (waypoints_t){0};
    }
}

/* Enter: Shift (or the Allies page) opens the chat line, a route being drawn
 * ends, otherwise the selection deploys. */
static void enter(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)item;
    dc_hud_t *h = menu->owner;
    if (action != MA_ACTIVATE) return;
    menuitem_t *chat = control(h, 204);
    if (menu->target == control(h, 36)) {
        finish_waypoints(h, true);
    } else if (h->allies || (menu->keymod & KMOD_SHIFT)) {
        chat->visible = chat->enabled = true;
        chat->text[0] = '\0';
        M_MenuEdit(menu, chat);
    } else {
        G_SelectedTiccmd(TC_DEPLOY, hudview.units, hudview.unit_count, (fixed2_t){0}, 0);
    }
}

/* A left click reserves one of the product; a right click gives one back.
 * Retail then needs Build (control 19) or Space; BUILD_IMMEDIATELY submits
 * on the click. Every netplay peer must be built with the same choice. */
static void purchase(menu_t *menu, menuitem_t *item, menuaction_t action) {
    (void)menu;
    if (action != MA_ACTIVATE && action != MA_SECONDARY) return;
    G_QueueTiccmd(&(ticcmd_t){.order = TC_PURCHASE,
        .product = item->id, .target = action == MA_SECONDARY});
#ifdef BUILD_IMMEDIATELY
    if (action == MA_ACTIVATE) G_QueueTiccmd(&(ticcmd_t){.order = TC_SUBMIT});
#endif
}

/* ── drawing ────────────────────────────────────────────────────────────── */

// EXP Compute_Overhead_Map 0x45177e uses the brightest team ramp
// entry except for color five. Resources and research sites use white.
static void minimap_marker(const level_t *map, irect_t clip, fixed3_t position, unsigned type, unsigned team)      {
    enum { FIRST_RAMP = 96, RAMP_LENGTH = 6, SPECIAL_COLOR = 5, SPECIAL_INDEX = 67 };
    ivec2_t cell = fixed2_cell(fixed3_xy(position));
    if (!L_Contains(map, cell.x, cell.y)) {
        return;
    }
    int color = DC_TeamColor(team);
    int index = color == SPECIAL_COLOR ? SPECIAL_INDEX : FIRST_RAMP + color * RAMP_LENGTH;
    if (type == MT_VENT || type == MT_RESEARCH_SITE) {
        index = V_NearestIndex(0xffffffffu);
    } else if (team >= DC_PLAYER_COUNT) {
        return;
    }
    int x = (cell.x * clip.w + map->width / 2) / map->width;
    int y = (L_ScreenY(map, cell.y) * clip.h + map->height / 2) / map->height;
    V_DrawPoint((ivec2_t){clip.x + (x < clip.w ? x : clip.w - 1),
                         clip.y + (y < clip.h ? y : clip.h - 1)}, index);
}

/* DC.EXE 0x43759e builds the cell lookup on the 96 by 84 overview grid.
 * At 0x436ca8 unexplored pixels are black. Sight selects one of two
 * authored palette indices, even when the map has more cells than pixels. */
void DC_DrawMinimapTerrain(const level_t *map, irect_t rect) {
    if (!map || map->width <= 0 || map->height <= 0 || rect.w <= 0 || rect.h <= 0) return;
    const uint8_t *overview = DC_Overview(map);
    if (!overview) {
        V_FillRect(rect, V_NearestIndex(0xff202820u));
        R_DrawMinimapFog(map, rect);
        return;
    }
    for (int py = 0; py < rect.h; ++py) {
        int y = py * DC_OVH_HEIGHT / rect.h;
        int gy = L_ScreenY(map, y * map->height / DC_OVH_HEIGHT);
        for (int px = 0; px < rect.w; ++px) {
            int x = px * DC_OVH_WIDTH / rect.w;
            int gx = x * map->width / DC_OVH_WIDTH;
            int sight = P_SightBrightness(map, (ivec2_t){gx, gy});
            int offset = y * DC_OVH_WIDTH + x;
            if (sight == 10) offset += DC_OVH_PLANE;
            V_DrawPoint((ivec2_t){rect.x + px, rect.y + py}, sight ? overview[offset] : 0);
        }
    }
}

static void dc_ui_draw_minimap(app_t *app, const level_t *map, mobj_t *const *units, int unit_count, irect_t clip) {
    if (!app || !map || map->width <= 0 || map->height <= 0 || clip.w <= 0 || clip.h <= 0) return;
    DC_DrawMinimapTerrain(map, clip);
    const sightmemory_t *images = NULL;
    int                  count  = P_SightMemory(&images);
    for (int i = 0; i < count; ++i) {
        minimap_marker(map, clip, images[i].core.position, images[i].type_id, images[i].team);
    }
    for (int i = 0; i < unit_count; ++i) {
        const mobj_t *unit = units[i];
        if (P_VisibleToPlayer(unit) && !DC_IsEffect(unit)) {
            minimap_marker(map, clip, unit->core.position, unit->type_id, unit->team);
        }
    }
    int world_right = G_WorldViewportWidth(app);
    cell_t tl = R_ScreenToGrid(app, 0, 0);
    cell_t br = R_ScreenToGrid(app, world_right, app->win.h);
    int vx = clip.x + tl.x * clip.w / map->width;
    int vy = clip.y + tl.y * clip.h / map->height;
    int vw = (br.x - tl.x) * clip.w / map->width;
    int vh = (br.y - tl.y) * clip.h / map->height;
    if (vw < 3) vw = 3;
    if (vh < 3) vh = 3;
    irect_t view = { vx, vy, vw, vh };
    dc_ui_stroke(view, 0xdca4eccbu);
}

/* The 96 by 84 input area starts at (519,7). The terrain blit starts at
 * byte 0x1107 of the 640-wide surface, one row higher (0x436c61). */
static void draw_minimap(const menu_t *menu, const menuitem_t *item, irect_t r) {
    (void)item;
    --r.y;
    dc_ui_draw_minimap(menu->app, &level, hudview.units, hudview.unit_count, r);
}

// the two darkest cyan shades mark unlit segments in MFONTO7 and MAINBUT
static void clear_unlit_segments(spritesheet_t *sheet, int first)                                                  {
    enum { SEGMENT_OFF = 142, SEGMENT_DIM = 143, DIGITS = 10 };
    if (!sheet->images || !sheet->cells || first < 0 || first > sheet->numimages - DIGITS) {
        return;
    }
    for (int digit = first; digit < first + DIGITS; ++digit) {
        irect_t  r      = sheet->cells[digit].rect;
        uint8_t *pixels = sheet->images[digit].indices;
        if (!pixels) {
            continue;
        }
        for (size_t i = 0; i < (size_t)r.w * r.h; ++i) {
            if (pixels[i] == SEGMENT_OFF || pixels[i] == SEGMENT_DIM) {
                pixels[i] = 0;
            }
        }
    }
}

/* The money (scount 75: right-aligned digit pictures) and the day dial. */
static void draw_status(const menu_t *menu, const menuitem_t *item, irect_t rect)                                  {
    (void)item; (void)rect;
    const dc_hud_t *h = menu->owner;
    const spritecache_t *images = hudview.sprites ? hudview.sprites->ui : NULL;
    char text[32];
    const hudfield_t *money = &h->fields[FIELD_MONEY];
    irect_t field = placed(menu, money->rect);
    const spritesheet_t *buttons = R_CacheLookup(images, "INTRFACE/MAINBUT.SPR");
    int resources = level.player_resources[consoleplayer][0];
    snprintf(text, sizeof(text), "%d", resources < 0 ? 0 : resources);
    if (buttons && money->picture >= 0 && money->picture + 9 < buttons->numimages) {
        int x = field.x + field.w;
        for (int i = (int)strlen(text) - 1; i >= 0; --i) {
            int frame = money->picture + text[i] - '0';
            irect_t src = buttons->cells[frame].rect;
            x -= src.w;
            if (x < field.x) break;
            irect_t dst = {x, field.y, src.w, src.h};
            R_DrawSprite(buttons, frame, money->palette, &src, &dst, 0, 16);
        }
    }
    const spritesheet_t *dial = R_CacheLookup(images, "SPRITES/CLOC.SPR");
    if (dial && dial->numimages >= 2 && level.daylight.duration > 0) {
        int half = dial->numimages / 2;
        int frame = (int)((int64_t)level.daylight.tics * half / level.daylight.duration);
        if (frame >= half) frame = half - 1;
        frame += level.daylight.phase * half;
        irect_t src = dial->cells[frame].rect;
        /* 0x4377e3–0x437806 cancels the SPR displacement at (608,450). */
        irect_t dst = placed(menu, (irect_t){608, 450, src.w, src.h});
        R_DrawSprite(dial, frame, -1, &src, &dst, 0, 16);
    }
}

/* ── the table ──────────────────────────────────────────────────────────── */

/* Show the controls of the open tab and of the selection, and the text of
 * the label, message and day fields. */
static void refresh(menu_t *menu)                                                                                  {
    static const int options[] = {62, 63, 64, 151, 196, 202};
    dc_hud_t *h = menu->owner;
    mobj_t *const *units = hudview.units;
    int unit_count = hudview.unit_count;
    const ProductButton *products[16] = {0};
    int product_count = dc_available_products(units, unit_count, h->tab, products);
    h->selected = dc_first_selected_unit(units, unit_count);
    if (menu->target == control(h, 36) && !patrol_selection(h, false)) {
        finish_waypoints(h, false);
        menu->lifted = false;
    }
    h->product_mode = h->tab == 1 || (h->tab == 0 &&
        (!h->selected || dc_selected_unit_is_player_building(h->selected)));
    for (int id = 3; id < NUMCONTROLS; ++id) control(h, id)->visible = false;
    control(h, 3 + h->tab)->visible = true; /* The tab strip's title picture. */
    control(h, 19)->visible = true;
    if (chat_text.count) {
        control(h, 203)->visible = true;
        snprintf(control(h, 203)->text, sizeof(control(h, 203)->text), "%.72s",
                 chat_text.messages[chat_text.count - 1].text);
    }
    control(h, 204)->visible = menu->editing == control(h, 204);
    if (h->allies) {
        control(h, 152)->visible = true;
        for (int row = 0; row < 7; ++row) {
            int player = row >= consoleplayer ? row + 1 : row;
            if (!DC_PlayerActive(player)) continue;
            int base = 154 + row * 6;
            for (int col = 0; col < 6; ++col) control(h, base + col)->visible = true;
            snprintf(control(h, base + 3)->text, sizeof(control(h, base + 3)->text),
                     "%.16s", DC_PlayerName(player));
            for (int col = 0; col < 2; ++col) {
                bool sent = level.alliance_offers[col][consoleplayer] & (1u << player);
                bool received = level.alliance_offers[col][player] & (1u << consoleplayer);
                int cell = sent && received ? 119 : sent || received ? 120 : 124;
                for (int state = 0; state < MS_STATES; ++state)
                    control(h, base + col)->look[state].cell = cell;
            }
            control(h, base + 2)->value = !!(h->recipients & (1u << player));
            for (int state = 0; state < MS_STATES; ++state)
                control(h, base + 5)->look[state].palette = 16 * 8 +
                    DC_TeamColor(player);
        }
    } else if (h->tab == 2) {
        for (int i = 0; i < 6; ++i) control(h, options[i])->visible = true;
    } else if (h->product_mode) {
        int money = level.player_resources[consoleplayer][0];
        for (int i = 0; i < product_count; ++i) {
            menuitem_t *item = control(h, products[i]->ui_id);
            int quantity = level.purchases[consoleplayer][products[i]->row_id].selected;
            item->visible = true;
            /* Engine behaviour: a product the player cannot pay for is dark. */
            item->light = money < products[i]->cost ? 9 : 16;
            for (int state = 0; state < MS_STATES; ++state)
                item->look[state].cell = products[i]->icon_frame;
            if (quantity) snprintf(item->text, sizeof(item->text), "%d", quantity);
            else item->text[0] = '\0';
        }
    } else {
        int ids[6];
        int count = dc_commands(units, unit_count, ids);
        for (int i = 0; i < count; ++i) control(h, ids[i])->visible = true;
    }
    const dc_history_t *history = DC_History();
    if (history && history->count) {
        control(h, PREVIOUS_MESSAGE)->visible = true;
        control(h, NEXT_MESSAGE)->visible     = true;
    }
    /* A hotkey works whether or not its control is on the open tab. */
    for (int id = 0; id < NUMCONTROLS; ++id) {
        menuitem_t *item = control(h, id);
        item->enabled = item->kind != MI_STATIC && (item->visible || item->hotkey);
    }
    // prepare the ten scount pictures once when binding the level's button sheet
    spritecache_t  *images  = hudview.sprites ? hudview.sprites->ui : NULL;
    cachedsprite_t *buttons = images ? R_CacheFind(images, "INTRFACE/MAINBUT.SPR") : NULL;
    if (buttons && control(h, 0)->sheet != &buttons->sprite) {
        clear_unlit_segments(&buttons->sprite, h->fields[FIELD_MONEY].picture);
        for (int id = 0; id < NUMCONTROLS; ++id) {
            control(h, id)->sheet = &buttons->sprite;
        }
    }

    /* in_text 79, above Build: the control last under the pointer, until
     * the pointer moves, else what the selected building is doing. */
    char *label = h->items[LABEL].text;
    const menuitem_t *hover = menu->itemOn >= 0 ? &menu->items[menu->itemOn] : NULL;
    label[0] = '\0';
    if (menu->target == control(h, 36)) {
        snprintf(label, 40, "SHIFT+W  %d/7", h->waypoints.count);
    } else if (hover && hover->tooltip && *hover->tooltip) {
        snprintf(label, 40, "%s", hover->tooltip);
    } else if (h->product_mode) {
        const production_t *making = h->selected ? h->selected->production : NULL;
        if (making && making->queue_count > 0 && making->time_ms > 0) {
            snprintf(label, 40, "%s%d %d%%", DC_Caption("Training x", "СБОРКА X"),
                     making->queue_count, HU_ProductionProgress(making, 100));
        } else {
            snprintf(label, 40, "%s", dc_selected_building_label(h->selected));
        }
    }
    /* in_text 148 shares the strip with transient order feedback */
    const hudtext_t  *messages = hudview.messages;
    const HudMessage *last     = messages && messages->count ? &messages->messages[messages->count - 1] : NULL;
    menuitem_t       *strip    = &h->items[MESSAGE];
    int               palette  = h->fields[FIELD_MESSAGE].palette;
    const char       *notice   = last && last->ttl_ms >= 0 ? last->text : DC_Message(I_GetTicks(), 0, &palette);
    if (menu->target == control(h, 36)) {
        notice = DC_Caption("Patrol - Enter or right click to finish, Esc to cancel", "ПАТРУЛЬ - ENTER ИЛИ ПКМ ДЛЯ ЗАВЕРШЕНИЯ, ESC ДЛЯ ОТМЕНЫ");
    } else {
        const mobj_t *inspect = h->inspected ? P_MobjById(h->inspected) : NULL;
        if (!inspect || inspect->hp <= 0 || !P_VisibleToPlayer(inspect)) {
            h->inspected = 0;
            inspect      = NULL;
        }
        const mobj_t *unit = h->pointed ? P_MobjById(h->pointed) : inspect;
        if (!unit && h->selected && deployed(h->selected) && !notice) {
            unit = h->selected;
        }
        if (unit && unit->hp > 0 && unit->max_hp > 0 && P_VisibleToPlayer(unit)) {
            int vent = unit->harvest.target;
            if (unit->harvest.phase == HARVEST_PHASE_MINING && (unsigned)vent < (unsigned)level.resource_vent_count) {
                notice = M_va("%s %d/%d   %s %d", DC_Caption("HP", "ЗДОРОВЬЕ"), unit->hp, unit->max_hp, DC_Caption("P7", "П7"), level.resource_vents[vent].amount);
            } else {
                notice = M_va("%s %d/%d", DC_Caption("HP", "ЗДОРОВЬЕ"), unit->hp, unit->max_hp);
            }
            palette = h->fields[FIELD_MESSAGE].palette;
        }
    }
    snprintf(strip->text, 62, "%.61s", notice ? notice : last ? last->text : "");
    for (int state = 0; state < MS_STATES; ++state) {
        strip->look[state].palette = palette;
    }
    /* in_text 234: days since the start, set by 0x437824. */
    uint64_t clock = (uint64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int days = level.daylight.duration > 0 ?
        (int)(clock / (uint64_t)level.daylight.duration / 2u) : 0;
    snprintf(h->items[DAYS].text, sizeof(h->items[DAYS].text), "%03d", days > 999 ? 999 : days);
}

/* The font draws through PALETTE.RMP's (intensity*8+remap) maps, like
 * MAINBUT, and its colours are matched into the level's palette. */
static bool load_font(dc_hud_t *h, const char *data_root)                                                          {
    lumpview_t rmp;
    if (!HU_LoadFont(data_root, &h->font) ||
        !W_GameFileView(M_va("%s/PALETTE.RMP", data_root), "RMP", &rmp)) return false;
    spritepalettemap_t *maps = rmp.size >= 256 * 256 ? calloc(256, sizeof(*maps)) : NULL;
    for (int i = 0; maps && i < 256; ++i) {
        maps[i].id = i;
        memcpy(maps[i].indices, rmp.bytes + i * 256, 256);
    }
    if (!maps) return false;
    free(h->font.sprite.palette_maps);
    h->font.sprite.palette_maps      = maps;
    h->font.sprite.palette_map_count = 256;
    h->font.own_palette              = true;
    clear_unlit_segments(&h->font.sprite, h->font.glyph_index['0']);
    return true;
}

static bool load_script(dc_hud_t *h, const char *data_root)                                                        {
    char path[1024], line[512];
    h->fields[FIELD_MONEY].picture = -1;
    M_PathJoin(path, sizeof(path), data_root, "INTRFACE/MAINE");
    FILE *file = fopen(DC_AssetPath(path), "r");
    if (!file) return false;
    int bright_pushed = 0, bright_highlight = 0;
    /* The brightness lines may follow a control that uses them. */
    typedef struct { int normal, pushed, textpalette; } controlframes_t;
    controlframes_t frames[NUMCONTROLS];
    for (int id = 0; id < NUMCONTROLS; ++id)
        frames[id] = (controlframes_t){-1, -1, -1};
    while (fgets(line, sizeof(line), file)) {
        char kind[16], label[40];
        int id, description;
        irect_t rect;
        sscanf(line, "bright_pushed %d", &bright_pushed);
        sscanf(line, "bright_highlight %d", &bright_highlight);
        if (sscanf(line, "textmsg %d %39[^\r\n]", &id, label) == 2) {
            if (id < 0 || id >= NUMCONTROLS) continue;
            size_t length = strlen(label);
            while (length > 0 && isspace((unsigned char)label[length - 1])) label[--length] = '\0';
            strcpy(h->labels[id], label);
            continue;
        }
        int normal = -1, pushed = -1;
        if (sscanf(line, "%15s %d %d %d %d %d %d %d %d", kind, &id, &description,
                   &rect.x, &rect.y, &rect.w, &rect.h, &normal, &pushed) < 7) continue;
        if (!strcmp(kind, "in_text") || !strcmp(kind, "scount")) {
            bool field = false;
            for (int f = 0; f < NUMFIELDS; ++f) {
                if (field_ids[f] != id) continue;
                field = true;
                const char *remap = strstr(line, "remap "), *intens = strstr(line, "intens ");
                int r = 7, light = 16;
                if (remap) sscanf(remap, "remap %d", &r);
                if (intens) sscanf(intens, "intens %d", &light);
                /* Retail draws in_text 79 (remap 2) and 234 (remap 0) in the
                 * default remap 7's cyan; the path that drops MAINE's text
                 * remap is not traced, so the screenshots decide. */
                if (kind[0] == 'i') r = 7;
                /* in_text sizes count characters and lines. */
                if (kind[0] == 'i') {
                    rect.w *= h->font.glyph_size.w + 1;
                    rect.h *= h->font.line_h;
                }
                h->fields[f] = (hudfield_t){
                    .rect = rect,
                    .palette = (light > 31 ? 31 : light) * 8 + r,
                    .picture = kind[0] == 's' ? normal : -1,
                    .centered = strstr(line, "align centre") != NULL,
                };
            }
            if (field) continue;
        }
        if (id < 0 || id >= NUMCONTROLS) continue;
        bool count = !strcmp(kind, "count"), check = !strcmp(kind, "checkb");
        bool text = !strcmp(kind, "in_text");
        bool picture = !strcmp(kind, "picture");
        if (!count && !check && !picture && !text && strcmp(kind, "pushb")) continue;
        if (text) {
            rect.w *= h->font.glyph_size.w + 1;
            rect.h *= h->font.line_h;
            int light = 16;
            const char *intens = strstr(line, "intens ");
            if (intens) sscanf(intens, "intens %d", &light);
            /* Like in_text 79/234, the supplied retail Allies screenshot
             * uses default remap 7's cyan, despite the script's remap 4. */
            frames[id].textpalette = (light > 31 ? 31 : light) * 8 + 7;
        }
        menuitem_t *item = control(h, id);
        *item = (menuitem_t){
            .kind    = picture || text ? MI_STATIC : check ? MI_CHECK : MI_BUTTON,
            .id      = id,
            .rect    = rect,
            .anchor  = anchor_at(rect),
            .routine = count ? purchase : command,
            .font    = &h->font,
            .ink     = text ? 0 : count ? 0xffffffffu : 0xffe7c25eu,
            .tooltip = description >= 0 && description < NUMCONTROLS ? h->labels[description] : NULL,
        };
        frames[id].normal = text ? -1 : normal;
        frames[id].pushed = text ? -1 : pushed;
        /* count N ... offset X Y: where the reserved quantity is written. */
        const char *offset = count ? strstr(line, "offset") : NULL;
        if (offset) sscanf(offset, "offset %d %d", &item->inset.x, &item->inset.y);
    }
    bool ok = !ferror(file);
    fclose(file);
    for (int id = 0; id < NUMCONTROLS; ++id)
        DC_ControlLooks(control(h, id), frames[id].normal, frames[id].pushed, 7,
                            bright_pushed, bright_highlight);
    for (int id = 0; id < NUMCONTROLS; ++id)
        if (frames[id].textpalette >= 0)
            for (int state = 0; state < MS_STATES; ++state)
                control(h, id)->look[state].palette = frames[id].textpalette;
    control(h, 204)->kind = MI_TEXTFIELD;
    control(h, 204)->maxchars = 72;
    return ok;
}

menu_t *G_InitHUD(app_t *app, const char *data_root) {
    if (!app || !data_root) return NULL;
    G_ShutdownHUD();
    dc_hud_t *h = calloc(1, sizeof(*h));
    if (!h) return NULL;
    hud = h;
    h->recipients = UINT8_MAX; /* 0x41d391..0x41d3a8: all seven chat checks start set. */
    char path[1024];
    M_PathJoin(path, sizeof(path), data_root, "INTRFACE/INTRFACE.GIF");
    if (!load_font(h, data_root) || !W_LoadGIFTexture(path, &h->background) ||
        !load_script(h, data_root)) {
        fprintf(stderr, "warning: failed to load the Dark Colony HUD\n");
        G_ShutdownHUD();
        return NULL;
    }
    h->menu = (menu_t){.items = h->items, .numitems = NUMITEMS, .size = {640, 480},
                       .itemOn = -1, .app = app, .refresh = refresh, .owner = h};
    /* The sidebar column keeps its 480 rows at the top-right corner; a taller
     * screen is black under it, not world. */
    h->items[COLUMN_REST] = (menuitem_t){.visible = true, .fill = 0xff000000u,
        .rect = {516, 480, 124, 0}, .anchor = MANCHOR_RIGHT | MANCHOR_GROW};
    h->items[COLUMN] = (menuitem_t){.visible = true, .opaque = true, .rect = {516, 0, 124, 480},
        .anchor = MANCHOR_RIGHT, .sheet = &h->background,
        .look = {{.part = {516, 0, 124, 480}, .palette = -1}}};
    h->items[STRIP] = (menuitem_t){.visible = true, .opaque = true, .rect = {0, 455, 516, 25},
        .anchor = MANCHOR_BOTTOM, .sheet = &h->background,
        .look = {{.part = {0, 455, 516, 25}, .palette = -1}}};
    h->items[MINIMAP] = (menuitem_t){.kind = MI_MINIMAP, .visible = true, .enabled = true,
        .rect = {519, 7, DC_OVH_WIDTH, DC_OVH_HEIGHT}, .anchor = MANCHOR_RIGHT, .ownerdraw = draw_minimap};
    h->items[STATUS] = (menuitem_t){.visible = true, .rect = {524, 456, 72, 17},
        .anchor = MANCHOR_RIGHT, .ownerdraw = draw_status};
    for (int f = 0; f < NUMFIELDS; ++f) {
        if (field_items[f] == STATUS) continue;
        const hudfield_t *field = &h->fields[f];
        menuitem_t *item = &h->items[field_items[f]];
        *item = (menuitem_t){.visible = true, .rect = field->rect, .anchor = anchor_at(field->rect),
            .font = &h->font, .align = field->centered ? MALIGN_HCENTER : 0};
        for (int state = 0; state < MS_STATES; ++state)
            item->look[state] = (menulook_t){.cell = -1, .palette = field->palette};
    }
    h->items[ENTER] = (menuitem_t){.kind = MI_BUTTON, .enabled = true, .quiet = true,
        .hotkey = SDLK_RETURN, .routine = enter};
    h->items[KP_ENTER] = h->items[ENTER];
    h->items[KP_ENTER].hotkey = SDLK_KP_ENTER;
    for (int id = 0; id < 3; ++id) control(h, id)->visible = true;
    static const struct { int id; SDL_Keycode key; } hotkeys[] = {
        {150, SDLK_s}, {33, SDLK_m}, {35, SDLK_a}, {36, SDLK_w}, {19, SDLK_SPACE}, {196, SDLK_t},
        {62, SDLK_q}, {63, SDLK_F11}, {64, SDLK_o}, {202, SDLK_j},
    };
    for (size_t i = 0; i < sizeof(hotkeys) / sizeof(*hotkeys); ++i) {
        int         id   = hotkeys[i].id;
        menuitem_t *item = control(h, id);
        item->hotkey         = hotkeys[i].key;
        item->shift_hotkey   = id == 150 || id == 33 || id == 35 || id == 36;
        item->confirm_target = id == 36;
    }
    /* Move Only and Move & Attack are one choice; units start in the second. */
    control(h, 33)->group = control(h, 35)->group = 1;
    control(h, 35)->value = 1;
    return &h->menu;
}

void G_ShutdownHUD(void) {
    hudview = (hudview_t){0};
    if (!hud) return;
    M_MenuEdit(&hud->menu, NULL);
    R_FreeSprite(&hud->background);
    HU_FreeFont(&hud->font);
    free(hud);
    hud = NULL;
}
