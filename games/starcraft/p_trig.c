#include "sc_local.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
enum { SC_UPGRADE_VENTRAL_SACS = 24 };
/* CHK triggers are 2400 bytes: 16 conditions, 64 actions, then a 28-byte
 * execution mask at +2372. Brood War can branch through Set Next Scenario. */

static sc_mission_t *mission(level_t *map) {
    return map && map->mission ? map->mission : NULL;
}

/* OpenBW's synchronized LCG; triggers and weapon launch rolls share it. */
uint32_t sc_random(void) {
    sc_mission_t *m = mission(&level);
    if (!m) return 0;
    m->rng = m->rng * UINT32_C(22695477) + 1;
    return (m->rng >> 16) & 0x7fff;
}

int sc_mission_result(void) {
    sc_mission_t *m = mission(&level);
    return m ? m->result : 0;
}

bool sc_take_camera(fvec2_t *cell) {
    sc_mission_t *m = mission(&level);
    if (!m || !m->view_pending || !cell) return false;
    m->view_pending = false;
    *cell = m->view;
    return true;
}

const char *sc_objectives_text(void) {
    sc_mission_t *m = mission(&level);
    return m ? m->objectives : "";
}

int sc_owner_kind(int owner) {
    sc_mission_t *m = mission(&level);
    return m && owner >= 0 && owner < 12 ? m->owners[owner] : -1;
}

int sc_player_side(int owner) {
    sc_mission_t *m = mission(&level);
    return m && owner >= 0 && owner < 12 ? m->side[owner] : 1;
}

bool sc_player_ai(int owner) {
    sc_mission_t *m = mission(&level);
    return m && owner >= 0 && owner < 8 && m->ai_on[owner];
}

uint8_t sc_allegiance_for(uint8_t owner) {
    sc_mission_t *m = mission(&level);
    if (!m || owner >= 8) return ALLEGIANCE_NEUTRAL;
    uint8_t kind = m->owners[owner];
    if (kind == 0 || kind == 3 || kind == 7) return ALLEGIANCE_NEUTRAL;
    return owner == consoleplayer ? ALLEGIANCE_PLAYER : ALLEGIANCE_ENEMY;
}

bool sc_campaign_next(const char *map_path, char *out, size_t size) {
    sc_mission_t *m = mission(&level);
    if (!out || !size) return false;
    out[0] = '\0';
    if (m && m->next_scenario[0] && access(m->next_scenario, R_OK) == 0) {
        snprintf(out, size, "%s", m->next_scenario);
        return true;
    }
    if (!map_path) return false;
    const char *camp = strstr(map_path, "campaign/");
    if (!camp) return false;
    const char *race = camp + 9, *slash = strchr(race, '/');
    if (!slash || slash == race) return false;
    char race_name[32];
    size_t rlen = (size_t)(slash - race);
    if (rlen >= sizeof(race_name)) return false;
    memcpy(race_name, race, rlen);
    race_name[rlen] = '\0';
    const char *folder = slash + 1, *folder_end = strchr(folder, '/');
    if (!folder_end) return false;
    bool expansion = !strcmp(race_name, "expterran") || !strcmp(race_name, "expzerg") || !strcmp(race_name, "expprotoss");
    const char *stem = expansion ? race_name + 3 : race_name;
    size_t len = strlen(stem);
    char next_folder[48];
    if (expansion && m && m->next_scenario[0]) {
        /* A trigger names e.g. Terran05b.scx. The extracted CHK is a
         * sibling folder, and the original branch choice is authoritative. */
        const char *name = m->next_scenario;
        size_t n = strlen(name);
        if (n <= 4 || n - 4 >= sizeof(next_folder) || strcasecmp(name + n - 4, ".scx")) return false;
        for (size_t i = 0; i < n - 4; ++i) {
            if (!isalnum((unsigned char)name[i])) return false;
            next_folder[i] = (char)tolower((unsigned char)name[i]);
        }
        next_folder[n - 4] = 0;
    } else if ((size_t)(folder_end - folder) == 8 && !memcmp(folder, "tutorial", 8))
        snprintf(next_folder, sizeof(next_folder), "%s01", stem);
    else if ((size_t)(folder_end - folder) > len && !memcmp(folder, stem, len)) {
        int num = atoi(folder + len);
        if (num < 1) return false;
        snprintf(next_folder, sizeof(next_folder), "%s%02d", stem, num + 1);
    } else return false;
    char rel[256], replaced[1024];
    snprintf(rel, sizeof(rel), "install/campaign/%s/%s/staredit/scenario.chk", race_name, next_folder);
    size_t prefix = (size_t)(folder - map_path);
    if (prefix >= sizeof(replaced)) return false;
    memcpy(replaced, map_path, prefix);
    if (snprintf(replaced + prefix, sizeof(replaced) - prefix, "%s%s", next_folder, folder_end) < 0)
        return false;
    char rooted[1024];
    snprintf(rooted, sizeof(rooted), "data/STARCRAFT/%s", rel);
    if (access(replaced, R_OK) && access(rel, R_OK) && access(rooted, R_OK)) return false;
    if (strlen(rel) >= size) return false;
    memcpy(out, rel, strlen(rel) + 1);
    return true;
}

static bool slot_active(const sc_mission_t *m, int p) {
    if (p < 0 || p >= 8) return false;
    if ((m->owners[p] == 5 || m->owners[p] == 6) && m->player_result[p] == 2) return false;
    switch (m->owners[p]) {
    case 3: /* Rescue Passive */
    case 4: /* Unused / rescue-active */
    case 5: /* Computer */
    case 6: /* Human */
    case 7: /* Neutral */
        return true;
    default: /* Inactive and invalid owner values, including Closed (8). */
        return false;
    }
}

static int trigger_alliance_status(const sc_mission_t *m, int current, int other) {
    uint32_t bit = UINT32_C(0x40000000) >> other;
    if (m->neutral_relations[current] & bit) return 1;
    return m->allies[current] & bit ? 2 : 0;
}

/* PyMS TRG.py player ids: 0..11 players, 13 Current Player, 14 Foes,
 * 15 Allies, 16 Neutral Players, 17 All Players, 18..21 Forces, 26 Non
 * Allied Victory Players. Each trigger runs once per owning player, so the
 * current player is always one slot. */
static bool in_group(const sc_mission_t *m, unsigned group, int p, int current) {
    if (!slot_active(m, p)) return false;
    if (group < 8) return p == (int)group;
    if (group == 13) return p == current;
    if (group == 17) return true;
    if (group >= 18 && group <= 21) return m->force[p] == (int)group - 18;
    if (group >= 14 && group <= 16) {
        if (p == current || current < 0 || current >= 8) return false;
        int status = group == 14 ? 0 : group == 15 ? 2 : 1;
        return trigger_alliance_status(m, current, p) == status;
    }
    if (group == 26) {
        if (p == current) return false;
        return trigger_alliance_status(m, current, p) != 2 ||
               trigger_alliance_status(m, p, current) != 2;
    }
    return false;
}

/* The players a trigger belongs to: its own bits and the groups it names. */
static bool owns_trigger(const sc_mission_t *m, const uint8_t *mask, int p) {
    /* Direct owner bits cannot start a trigger for an inactive slot. */
    if (mask[p] == 1) return slot_active(m, p);
    if (mask[17] == 1 && slot_active(m, p)) return true;
    for (int f = 0; f < 4; f++) if (mask[18 + f] == 1 && slot_active(m, p) && m->force[p] == f) return true;
    return false;
}

static int collect_players(const sc_mission_t *m, unsigned group, int current, int *out) {
    int n = 0;
    for (int p = 0; p < 8; p++) if (in_group(m, group, p, current)) out[n++] = p;
    return n;
}

/* Direct comparisons use the unit's owner byte. All Players iterates
 * active slots, then 8..11 (Command/Bring 0x4af8d0 and the Doodad
 * matcher 0x4b0ec6). A THG2 door belongs to slot 11. */
static int unit_players(const sc_mission_t *m, unsigned group, int current, int out[12]) {
    if (group < 12) {
        out[0] = (int)group;
        return 1;
    }
    int n = collect_players(m, group, current, out);
    if (group == 17) for (int p = 8; p < 12; ++p) out[n++] = p;
    return n;
}

/* Blizzard's StarEdit FAQ documents inactive slots as resource and score
 * variables. Keep that exception to direct selectors; groups retain their
 * ordinary active-slot rules. */
static int collect_variable_players(const sc_mission_t *m, unsigned group, int current, int *out) {
    if (group < 8) {
        if (slot_active(m, (int)group) || m->owners[group] == 0 || m->owners[group] == 8) {
            out[0] = (int)group;
            return 1;
        }
        return 0;
    }
    return collect_players(m, group, current, out);
}

static bool loc_box(const sc_mission_t *m, unsigned id, int *l, int *t, int *r, int *b) {
    if (id == 64 || id == 0) {
        *l = *t = 0;
        *r = level.width * 32;
        *b = level.height * 32;
        return true;
    }
    if (id > SC_LOCATION_COUNT) return false;
    int i = (int)id - 1;
    if (i >= m->loc_count) return false;
    *l = m->loc_left[i]; *t = m->loc_top[i];
    *r = m->loc_right[i]; *b = m->loc_bottom[i];
    return true;
}

/* Trigger location 64 uses its stored modified Anywhere record when present. */
static bool trigger_loc_box(const sc_mission_t *m, unsigned id, int *l, int *t, int *r, int *b) {
    if (id != 64 || m->loc_count < 64) return loc_box(m, id, l, t, r, b);
    *l = m->loc_left[63]; *t = m->loc_top[63];
    *r = m->loc_right[63]; *b = m->loc_bottom[63];
    return true;
}

static isize2_t trigger_max_unit_size(void) {
    static isize2_t size;
    if (size.w) return size;
    for (int i = 0; i < SC_TYPES; i++) {
        if (sc_units[i].bounds.w > size.w) size.w = sc_units[i].bounds.w;
        if (sc_units[i].bounds.h > size.h) size.h = sc_units[i].bounds.h;
    }
    return size;
}

static bool inside(const mobj_t *mo, int l, int t, int r, int b) {
    const sc_unit_t *type = sc_unit(mo);
    if (!type) return false;
    isize2_t max_size = trigger_max_unit_size();
    int64_t x = mo->core.position.x / SC_PIXELS(1);
    int64_t y = mo->core.position.y / SC_PIXELS(1);
    irect_t bounds = type->bounds;
    int64_t left = x + bounds.x, top = y + bounds.y;
    int64_t right = left + bounds.w - 1, bottom = top + bounds.h - 1;
    int64_t search_end_x = r, search_end_y = b;
    int64_t width = (int64_t)r - l + 1, height = (int64_t)b - t + 1;
    bool expand_x = width < max_size.w, expand_y = height < max_size.h;
    if (expand_x) search_end_x = (int64_t)l + max_size.w - 1;
    if (expand_y) search_end_y++;
    bool x_event_in_search =
        (left >= l && left < search_end_x) ||
        (right >= l && right < search_end_x);
    return x_event_in_search && left < (int64_t)r + expand_x &&
        top < search_end_y && bottom >= t;
}

static bool location_height_ok(const sc_mission_t *m, const mobj_t *mo, unsigned loc) {
    if (!loc || loc > (unsigned)m->loc_count || loc > SC_LOCATION_COUNT) return true;
    unsigned flags = m->loc_elevation[loc - 1];
    if (!flags) return true;
    if (!m->terrain || !L_Contains(&level, fixed_floor_int(mo->core.position.x),
                                   fixed_floor_int(mo->core.position.y))) return true;
    unsigned terrain = sc_terrain_flags(fixed3_xy(mo->core.position));
    int height = (terrain & SC_TERRAIN_HIGH) ? 2 : (terrain & SC_TERRAIN_MIDDLE) ? 1 : 0;
    return !(flags & (1u << (height + ((mo->traits & MF_FLY) ? 0 : 3))));
}

static bool kind_ok(const mobj_t *mo, unsigned id) {
    if (!mo->type_id || mo->type_id > SC_TYPES) return false;
    unsigned type = mo->type_id - 1;
    if (sc_units[type].flags & SC_UNIT_TURRET) return false;
    int race = sc_units[type].race;
    if (id == 229) return true;
    if (id == 228) return false;
    if (id == 230) return (race & 8) != 0;
    if (id == 231) return (race & 16) != 0;
    if (id == 232) return (race & 32) != 0;
    return type == id;
}

static bool count_kind_ok(const mobj_t *mo, unsigned id, bool completed) {
    if (!kind_ok(mo, id)) return false;
    if (id != 229) return true;
    const sc_unit_t *type = sc_unit(mo);
    return (type->race & (8 | 16)) || (!completed &&
           (mo->type_id == MT_EGG || mo->type_id == MT_COCOON));
}

static bool trigger_count_type(unsigned type, unsigned selector, bool groups) {
    if (!type || type > SC_TYPES) return false;
    if (selector == type - 1) return true;
    if (!groups) return false;
    unsigned flags = sc_units[type - 1].race; /* units.dat Staredit group flags */
    if (selector == 229) return (flags & (8 | 16)) != 0;
    if (selector == 230) return (flags & 8) != 0;
    if (selector == 231) return (flags & 16) != 0;
    if (selector == 232) return (flags & 32) != 0;
    return false;
}

static int command_hangar_count(const mobj_t *mo, unsigned selector, bool completed) {
    unsigned child = sc_hangar_type(mo->type_id);
    if (!child || !trigger_count_type(child, selector, true)) return 0;
    int count = mo->sc.hangar;
    const production_t *production = mo->production;
    if (!completed && production && production->queue_count > 0 &&
        production->product_class == RTS_PRODUCT_UNIT && production->product_type == (int)child)
        count++;
    return count;
}

static int command_nuke_order_count(const mobj_t *mo, unsigned selector) {
    if (mo->sc.order.kind != SC_ORDER_NUKE || mo->sc.order.tech != SC_TECH_NUCLEAR_STRIKE ||
        !trigger_count_type(MT_NUCLEAR_MISSILE, selector, true)) return 0;
    return 1;
}

static int bring_hangar_count(const mobj_t *mo, unsigned selector) {
    unsigned child = sc_hangar_type(mo->type_id);
    if (!child || !mo->sc.hangar) return 0;
    /* OpenBW's completed Reaver counter credits its stored Scarabs as Reavers. */
    if (child == MT_SCARAB) child = MT_REAVER;
    return selector == child - 1 ? mo->sc.hangar : 0;
}

static bool alive_unit(const mobj_t *mo) {
    return mo->hp > 0 && !mo->remove && !(mo->sc.flags & SC_HALLUCINATION);
}

static bool trigger_selects_owner(const int *players, int nplayers, int owner) {
    for (int i = 0; i < nplayers; i++) if (players[i] == owner) return true;
    return false;
}

static bool trigger_provides_space(const mobj_t *mo) {
    const sc_unit_t *type = sc_unit(mo);
    if (!type || !type->space_provided || (mo->sc.flags & SC_HALLUCINATION)) return false;
    return mo->type_id != MT_OVERLORD ||
        sc_upgrade_level(mo->owner, SC_UPGRADE_VENTRAL_SACS) > 0;
}

static bool remove_at_location_tree(mobj_t *mo, const sc_mission_t *m, const int *players,
                                    int nplayers, unsigned unit, unsigned loc,
                                    unsigned limit, unsigned *removed) {
    if (!mo || !location_height_ok(m, mo, loc)) return false;
    if (trigger_provides_space(mo)) for (int i = 0; i < SC_CARGO; i++) {
        mobj_t *passenger = P_MobjById(mo->sc.cargo[i]);
        if (!passenger || !(passenger->sc.flags & SC_LOADED) || passenger->sc.parent != mo->id) continue;
        if (remove_at_location_tree(passenger, m, players, nplayers, unit, loc, limit, removed)) return true;
    }
    if (mo->hp <= 0 || mo->remove || !kind_ok(mo, unit) ||
        !trigger_selects_owner(players, nplayers, mo->owner)) return false;
    if (mo->sc.flags & SC_LOADED) {
        mobj_t *carrier = P_MobjById(mo->sc.parent);
        if (carrier) for (int i = 0; i < SC_CARGO; i++)
            if (carrier->sc.cargo[i] == mo->id) carrier->sc.cargo[i] = 0;
        mo->sc.flags &= (uint8_t)~SC_LOADED;
        mo->sc.parent = 0;
    }
    G_UnitKilled(mo, NULL);
    P_RemoveMobj(mo);
    (*removed)++;
    return limit && *removed >= limit;
}

/* OpenBW clears completed status while Zerg units and buildings morph. */
static bool trigger_completed(const mobj_t *mo) {
    if (!mo->production || !mo->production->queue_count) return true;
    if (mo->type_id == MT_EGG || mo->type_id == MT_COCOON) return false;
    const sc_unit_t *type = sc_unit(mo);
    return !type || !(type->flags & SC_UNIT_BUILDING) || !(type->race & 1) ||
           mo->production->product_class != RTS_PRODUCT_BUILDING;
}

static int count_units(const int *players, int nplayers, unsigned unit, unsigned loc,
                       const sc_mission_t *m, int cargo, bool completed, bool command) {
    int l, t, r, b;
    bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
    if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) return 0;
    int n = 0;
    if (!thinkercap.next) return 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *mo = (const mobj_t *)th;
        if (th->function != P_MobjThinker || mo->hp <= 0 || mo->remove ||
            !sc_unit(mo) ||
            (cargo < 0 && (mo->sc.flags & SC_HALLUCINATION)) ||
            (completed && !trigger_completed(mo))) continue;
        int hangar_count = command ? command_hangar_count(mo, unit, completed) :
                           cargo > 0 ? bring_hangar_count(mo, unit) : 0;
        if (command) hangar_count += command_nuke_order_count(mo, unit);
        bool virtual_hangar = hangar_count > 0;
        if (!count_kind_ok(mo, unit, completed) && !virtual_hangar) continue;
        const mobj_t *position = mo;
        if (cargo >= 0 && (mo->sc.flags & SC_LOADED)) {
            if (!cargo) continue;
            position = P_MobjById(mo->sc.parent);
            if (!position || position->remove || position->hp <= 0) continue;
        }
        bool mine = false;
        for (int i = 0; i < nplayers; i++) if (players[i] == mo->owner) mine = true;
        if (!mine || !location_height_ok(m, position, loc) || (!anywhere && !inside(position, l, t, r, b))) continue;
        if (count_kind_ok(mo, unit, completed)) n++;
        n += hangar_count;
    }
    return n;
}

static bool cmp_num(uint8_t op, uint64_t value, uint32_t qty) {
    if (op == 0) return value >= qty;
    if (op == 1) return value <= qty;
    if (op == 10) return value == qty;
    return false;
}

static uint64_t player_kills(const sc_mission_t *m, int player, unsigned unit) {
    if (unit < SC_TYPES) return m->kills[player][unit];
    uint64_t total = 0;
    for (int t = 0; t < SC_TYPES; t++) total += m->kills[player][t];
    return total;
}

static uint64_t player_resource_total(int player, unsigned resource) {
    if (resource == 1) return (unsigned)level.player_resources[player][1];
    uint64_t total = (unsigned)level.player_resources[player][0];
    if (resource == 2) total += (unsigned)level.player_resources[player][1];
    return total;
}

/* Trigger score types use the same units/buildings/resources inputs as the
 * in-game score panel; Custom is the value written by Set Score. */
static int64_t player_score(const sc_mission_t *m, int player, unsigned type) {
    if (type > 7 || player < 0 || player >= 8) return 0;
    if (type == 7) return m->custom_score[player];
    if (m->owners[player] == 0 || m->owners[player] == 8) return m->score_variables[player][type];
    sc_stats_t stats;
    sc_player_stats(player, &stats);
    int64_t units = 0, buildings = 0, kills = 0, razings = 0;
    if (thinkercap.next) for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        const mobj_t *mo = (const mobj_t *)th;
        if (th->function != P_MobjThinker || mo->owner != player || mo->hp <= 0 ||
            !mo->type_id || mo->type_id > SC_TYPES) continue;
        const sc_unit_t *unit = &sc_units[mo->type_id - 1];
        if (unit->flags & SC_UNIT_BUILDING) buildings += unit->build_score;
        else units += unit->build_score;
    }
    for (int i = 0; i < SC_TYPES; i++) {
        const sc_unit_t *unit = &sc_units[i];
        bool building = (unit->flags & SC_UNIT_BUILDING) != 0;
        int64_t built = (int64_t)stats.lost[i] * unit->build_score;
        int64_t destroyed = (int64_t)stats.killed[i] * unit->destroy_score;
        if (building) {
            buildings += built + destroyed;
            razings += destroyed;
        } else {
            units += built + destroyed;
            kills += destroyed;
        }
    }
    int64_t resources = (int64_t)stats.gathered[0] + stats.gathered[1] + stats.spent;
    switch (type) {
    case 0: return units + buildings + resources;
    case 1: return units;
    case 2: return buildings;
    case 3: return units + buildings;
    case 4: return kills;
    case 5: return razings;
    case 6: return kills + razings;
    default: return 0; /* Invalid score selector. */
    }
}

static bool condition_ok(sc_mission_t *m, const uint8_t *c, int current) {
    uint8_t type = c[15], op = c[14];
    unsigned group = read_u32_le(c + 4), qty = read_u32_le(c + 8);
    unsigned unit = read_u16_le(c + 12), loc = read_u32_le(c);
    if (type == 22) return true;
    /* Mission Briefing (13) is retail's "never" stub 0x4aeaf0, the handler
     * Never (23) also uses: neither is ever satisfied. */
    if (type == 13 || type == 23) return false;
    if (type == 1) return cmp_num(op, m->countdown_ms / 1000, qty);
    if (type == 12) return cmp_num(op, m->elapsed_ms / 1000, qty);
    if (type == 11) {
        unsigned id = c[16];
        if (id > 255) return false;
        if (op == 2) return m->switches[id];
        if (op == 3) return !m->switches[id];
        return false;
    }
    if (type == 2 || type == 3) {
        unsigned where = type == 3 ? loc : 0;
        int players[12], n = unit_players(m, group, current, players);
        return cmp_num(op, count_units(players, n, unit, where, m,
                                       type == 3 ? op != 1 : -1, op != 1, type == 2), qty);
    }
    int players[8], n = collect_players(m, group, current, players);
    if (type == 4) {
        int resource_players[8], resource_count = collect_variable_players(m, group, current, resource_players);
        uint64_t total = 0;
        for (int i = 0; i < resource_count; i++) {
            if (c[16] == 0 || c[16] == 2) total += level.player_resources[resource_players[i]][0];
            if (c[16] == 1 || c[16] == 2) total += level.player_resources[resource_players[i]][1];
        }
        return cmp_num(op, total, qty);
    }
    if (type == 5 || type == 15) {
        uint64_t total = 0;
        for (int i = 0; i < n; i++) {
            if (unit < SC_TYPES) total += type == 15 ? m->deaths[players[i]][unit] : m->kills[players[i]][unit];
            else if (unit == 229) for (int t = 0; t < SC_TYPES; t++)
                total += type == 15 ? m->deaths[players[i]][t] : m->kills[players[i]][t];
        }
        return cmp_num(op, total, qty);
    }
    if (type == 8 || type == 18) {
        if (unit >= SC_TYPES && unit != 229) return false;
        uint64_t mine = player_kills(m, current, unit);
        bool most = type == 8;
        for (int p = 0; p < 8; p++) {
            if (p == current || !slot_active(m, p)) continue;
            uint64_t other = player_kills(m, p, unit);
            if (most ? other > mine : other < mine) return false;
        }
        return true;
    }
    if (type == 10 || type == 20) {
        if (c[16] > 2) return false;
        uint64_t mine = player_resource_total(current, c[16]);
        bool most = type == 10;
        for (int p = 0; p < 8; p++) {
            if (p == current || !slot_active(m, p)) continue;
            uint64_t other = player_resource_total(p, c[16]);
            if (most ? other > mine : other < mine) return false;
        }
        return true;
    }
    if (type == 9 || type == 19) {
        unsigned score_type = c[16];
        if (score_type > 7) return false;
        int64_t mine = player_score(m, current, score_type);
        bool highest = type == 9;
        for (int p = 0; p < 8; p++) {
            if (p == current || !slot_active(m, p)) continue;
            int64_t other = player_score(m, p, score_type);
            if (highest ? other > mine : other < mine) return false;
        }
        return true;
    }
    if (type == 21) {
        unsigned score_type = c[16];
        if (score_type > 7) return false;
        int score_players[8], score_count = collect_variable_players(m, group, current, score_players);
        int64_t total = 0;
        for (int i = 0; i < score_count; i++) total += player_score(m, score_players[i], score_type);
        return cmp_num(op, (uint64_t)total, qty);
    }
    if (type == 6 || type == 7 || type == 16 || type == 17) {
        players[0] = current;
        n = 1;
        unsigned where = (type == 7 || type == 17) ? loc : 0;
        int mine = count_units(players, n, unit, where, m, -1, false, false), others = 0;
        bool most = type == 6 || type == 7;
        for (int p = 0; p < 8; p++) {
            bool in = false;
            for (int i = 0; i < n; i++) if (players[i] == p) in = true;
            if (in || !slot_active(m, p)) continue;
            int one = p;
            int count = count_units(&one, 1, unit, where, m, -1, false, false);
            others++;
            if (most ? count >= mine : count <= mine) return false;
        }
        return others > 0 || mine > 0;
    }
    if (type == 14) {
        int foes = 0;
        for (int i = 0; i < n; i++) for (int p = 0; p < 8; p++)
            if (slot_active(m, players[i]) && in_group(m, 26, p, players[i])) foes++;
        return cmp_num(op, foes, qty);
    }
    return false;
}

static bool conditions_ok(sc_mission_t *m, const uint8_t *trig, int current) {
    bool any = false;
    for (int i = 0; i < 16; i++) {
        const uint8_t *c = trig + i * 20;
        if (!c[15]) break;
        any = true;
        if (c[17] & 2) continue;
        sc_trigger_note(m, false, c[15]);
        if (!condition_ok(m, c, current)) return false;
    }
    return any;
}

static const char *str_text(const sc_mission_t *m, unsigned id, char *buf, size_t n) {
    if (!n) return "";
    buf[0] = '\0';
    if (!m->str || m->str_size < 2 || !id) return buf;
    unsigned count = read_u16_le(m->str);
    if (id > count || 2u + count * 2u > m->str_size) return buf;
    unsigned off = read_u16_le(m->str + id * 2);
    if (off >= m->str_size) return buf;
    size_t w = 0;
    for (size_t i = off; i < m->str_size && m->str[i] && w + 1 < n; i++) {
        unsigned char ch = m->str[i];
        if (ch == '\r') continue;
        if (ch < 32 && ch != '\n') continue;
        buf[w++] = (char)ch;
    }
    buf[w] = '\0';
    return buf;
}

static void say(hudtext_t *hud, const char *text, int ttl) {
    if (text && text[0]) HU_PushMessage(hud, text, ttl);
}

static fixed2_t loc_center(const sc_mission_t *m, unsigned id) {
    int l, t, r, b;
    if (!loc_box(m, id, &l, &t, &r, &b)) return (fixed2_t){level.width * (FIXED_ONE / 2), level.height * (FIXED_ONE / 2)};
    return (fixed2_t){(l + r) * (FIXED_ONE / 64), (t + b) * (FIXED_ONE / 64)};
}

static fixed2_t trigger_loc_center(const sc_mission_t *m, unsigned id) {
    int l, t, r, b;
    if (!trigger_loc_box(m, id, &l, &t, &r, &b)) return loc_center(m, id);
    return (fixed2_t){(l + r) * (FIXED_ONE / 64), (t + b) * (FIXED_ONE / 64)};
}

static void look_at(sc_mission_t *m, unsigned id) {
    m->view = fvec2_from_fixed2(trigger_loc_center(m, id));
    m->view_pending = true;
    level.has_camera = true;
    level.camera = m->view;
}

static int gather(const sc_mission_t *m, const int *players, int nplayers, unsigned unit,
                  unsigned loc, int limit, mobj_t **out, int cap) {
    int l, t, r, b, n = 0;
    bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
    if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) return 0;
    if (!thinkercap.next) return 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap && n < cap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || mo->hp <= 0 || mo->remove || !sc_unit(mo) ||
            (sc_unit(mo)->flags & SC_UNIT_TURRET) || (mo->sc.flags & SC_LOADED) ||
            !location_height_ok(m, mo, loc) || (!anywhere && !inside(mo, l, t, r, b))) continue;
        bool matches = false;
        if (sc_unit(mo)->space_provided) for (int c = 0; c < SC_CARGO; c++) {
            mobj_t *passenger = P_MobjById(mo->sc.cargo[c]);
            if (!passenger || !(passenger->sc.flags & SC_LOADED) || passenger->sc.parent != mo->id ||
                !kind_ok(passenger, unit)) continue;
            for (int i = 0; i < nplayers; i++) if (players[i] == passenger->owner) matches = true;
        }
        if (kind_ok(mo, unit)) for (int i = 0; i < nplayers; i++) if (players[i] == mo->owner) matches = true;
        if (!matches) continue;
        out[n++] = mo;
        if (limit && n >= limit) break;
    }
    return n;
}

/* A quantity of zero means all matching units, including more than 256. */
static void modify_vitals(const sc_mission_t *m, const int *players, int nplayers,
                          unsigned unit, unsigned loc, unsigned limit, unsigned pct, int id) {
    int l, t, r, b;
    bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
    if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) return;
    if (!thinkercap.next) return;
    if (pct > 100) pct = 100;
    unsigned count = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || !alive_unit(mo) || !kind_ok(mo, unit)) continue;
        bool mine = false;
        for (int i = 0; i < nplayers; i++) if (players[i] == mo->owner) mine = true;
        if (!mine || (!location_height_ok(m, mo, loc) || (!anywhere && !inside(mo, l, t, r, b)))) continue;
        const sc_unit_t *type = &sc_units[mo->type_id - 1];
        if (id == 49) {
            if (!pct) P_DamageMobj(mo, NULL, mo->hp);
            else { mo->hp = mo->max_hp * (int)pct / 100; if (mo->hp < 1) mo->hp = 1; mo->sc.wound = 0; }
        } else if ((id == 50 && (type->flags & SC_UNIT_SPELLCASTER)) || (id == 51 && type->shields)) {
            sc_start(mo);
            if (id == 50) mo->sc.energy = sc_max_energy(mo) * (int)pct / 100;
            else mo->sc.shields = (type->shields << 8) * (int)pct / 100;
        }
        if (limit && ++count >= limit) break;
    }
}

/* Resource deposits are level vents linked to the native resource mobj. */
static void modify_deposits(const sc_mission_t *m, unsigned player, int current,
                            unsigned loc, unsigned amount, unsigned limit) {
    int l, t, r, b;
    bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
    if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) return;
    if (!thinkercap.next) return;
    unsigned changed = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || !alive_unit(mo)) continue;
        bool resource = (mo->type_id >= MT_MINERAL_FIELD1 && mo->type_id <= MT_MINERAL_FIELD3) ||
            mo->type_id == MT_VESPENE_GEYSER || mo->type_id == MT_REFINERY ||
            mo->type_id == MT_EXTRACTOR || mo->type_id == MT_ASSIMILATOR;
        if (!resource) continue;
        bool matches = mo->owner < 8 ? in_group(m, player, mo->owner, current) :
            player == mo->owner || (player == 17 && mo->owner < 12);
        if (!matches || (!location_height_ok(m, mo, loc) || (!anywhere && !inside(mo, l, t, r, b)))) continue;
        for (int i = 0; i < level.resource_vent_count; i++) {
            resourcevent_t *vent = &level.resource_vents[i];
            if (vent->source_id != mo->id) continue;
            vent->amount = amount > INT_MAX ? INT_MAX : (int)amount;
            vent->depleted = !vent->amount && vent->depleted_rate > 0;
            vent->rate = vent->depleted ? vent->depleted_rate : 8;
            vent->active = mo->type_id != MT_VESPENE_GEYSER &&
                (vent->amount > 0 || vent->depleted || vent->exhausts_source);
            changed++;
            break;
        }
        if (limit && changed >= limit) break;
    }
}

/* CHK action 53 adds fighters to selected hangars, up to their capacity. */
static void modify_hangars(const sc_mission_t *m, const int *players, int nplayers,
                           unsigned unit, unsigned loc, unsigned limit, unsigned add) {
    int l, t, r, b;
    bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
    if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) return;
    if (!thinkercap.next) return;
    unsigned changed = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || !alive_unit(mo) || !kind_ok(mo, unit) ||
            (sc_hangar_type(mo->type_id) != MT_INTERCEPTOR && sc_hangar_type(mo->type_id) != MT_SCARAB) ||
            (!location_height_ok(m, mo, loc) || (!anywhere && !inside(mo, l, t, r, b)))) continue;
        bool mine = false;
        for (int i = 0; i < nplayers; i++) if (players[i] == mo->owner) mine = true;
        if (!mine) continue;
        int room = sc_hangar_capacity(mo) - sc_hangar_count(mo);
        if (room > 0) mo->sc.hangar += add < (unsigned)room ? (int)add : room;
        if (limit && ++changed >= limit) break;
    }
}

/* Move Unit is an immediate teleport, not a movement order. The shared
 * Recall placement searches for an available spot near the target. */
static void move_units(const sc_mission_t *m, const int *players, int nplayers,
                       unsigned unit, unsigned loc, unsigned destloc, unsigned limit) {
    int l, t, r, b, dl, dt, dr, db;
    if (!loc || !destloc || !trigger_loc_box(m, loc, &l, &t, &r, &b) ||
        !trigger_loc_box(m, destloc, &dl, &dt, &dr, &db) || !thinkercap.next) return;
    fixed2_t dest = trigger_loc_center(m, destloc);
    if (!L_Contains(&level, fixed_floor_int(dest.x), fixed_floor_int(dest.y))) return;
    unsigned moved = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *mo = (mobj_t *)th;
        if (th->function != P_MobjThinker || !alive_unit(mo) || !kind_ok(mo, unit) ||
            (mo->sc.flags & SC_LOADED) || !location_height_ok(m, mo, loc) || !inside(mo, l, t, r, b)) continue;
        bool mine = false;
        for (int i = 0; i < nplayers; i++) if (players[i] == mo->owner) mine = true;
        if (!mine) continue;
        if (!(mo->traits & MF_MOBILE)) {
            const sc_unit_t *type = sc_unit(mo);
            bool addon = sc_addon_parent(mo->type_id) != MT_NONE;
            if (!mo->info || !(type->flags & SC_UNIT_BUILDING) || mo->production || (mo->sc.parent && !addon) ||
                mo->type_id == MT_NYDUS_CANAL ||
                mo->type_id == MT_REFINERY || mo->type_id == MT_EXTRACTOR || mo->type_id == MT_ASSIMILATOR) continue;
            mobj_t *parent = addon && mo->sc.parent ? P_MobjById(mo->sc.parent) : NULL;
            if (mo->sc.parent && (!parent || sc_addon_of(parent) != mo)) continue;
            bool linked = false;
            for (thinker_t *child = thinkercap.next; child != &thinkercap; child = child->next)
                if (child->function == P_MobjThinker && ((mobj_t *)child)->id != mo->sc.addon &&
                    ((mobj_t *)child)->sc.parent == mo->id) { linked = true; break; }
            if (linked) continue;
            ivec2_t cell = fixed2_cell(dest);
            cell = ivec2_sub(cell, (ivec2_t){mo->info->footprint.w / 2, mo->info->footprint.h / 2});
            unsigned traits = mo->traits;
            mo->traits |= MF_NOBLOCKMAP;
            P_SyncBuildingBlocking();
            bool clear = P_CanPlaceBuilding(mo->type_id, cell, mo);
            mo->traits = traits;
            if (clear) {
                if (addon && mo->sc.parent) {
                    sc_detach_addon(parent);
                } else if (!addon) sc_detach_addon(mo);
                mo->core.position = fixed3_with_xy(mo->core.position, P_BuildingPosition(mo->type_id, cell));
                if (!addon) sc_reconnect_addon(mo, cell);
            }
            P_SyncBuildingBlocking();
            if (!clear) continue;
        } else if (!sc_place_near(mo, dest)) continue;
        moved++;
        if (limit && moved >= limit) break;
    }
    if (moved) P_UpdateSight();
}

/* CHK Order applies to every matching mobile unit, not a limited group. */
static void order_units(const sc_mission_t *m, const int *players, int nplayers,
                        unsigned unit, unsigned loc, unsigned destloc, unsigned order) {
    int l, t, r, b, dl, dt, dr, db;
    if (order > 2 || !trigger_loc_box(m, loc, &l, &t, &r, &b) ||
        !trigger_loc_box(m, destloc, &dl, &dt, &dr, &db) || !thinkercap.next) return;
    fixed2_t dest = trigger_loc_center(m, destloc);
    ticcmd_t cmd = {.order = order == 0 ? TC_MOVE : order == 1 ? TC_PATH : TC_ATTACK,
                    .position = fixed3_from_fixed2(dest, 0), .count = 1};
    if (order == 1) cmd.path = (waypoints_t){.count = 1, .mode = WP_BACKTRACK,
                                             .points = {fixed2_cell(dest)}};
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        bool emerging = (mo->sc.flags & SC_BURROWED) || mo->sc.order.kind == SC_ORDER_UNBURROW;
        if (mo->hp <= 0 || mo->remove || !kind_ok(mo, unit) ||
            mo->type_id == MT_INTERCEPTOR || mo->type_id == MT_SCARAB || mo->type_id == MT_NUCLEAR_MISSILE ||
            (mo->owner < 8 && (m->owners[mo->owner] == 3 || m->owners[mo->owner] == 4)) ||
            ((sc_unit(mo)->flags & SC_UNIT_BUILDING) &&
             (mo->sc.order.kind == SC_ORDER_LIFT || mo->sc.order.kind == SC_ORDER_LAND)) ||
            (!((mo->traits & MF_MOBILE) || (emerging && mo->info &&
                                           (mo->info->traits & MF_MOBILE)))) ||
            (mo->sc.flags & SC_LOADED) || !location_height_ok(m, mo, loc) || !inside(mo, l, t, r, b)) continue;
        bool mine = false;
        for (int i = 0; i < nplayers; i++) if (players[i] == mo->owner) mine = true;
        if (!mine) continue;
        if (emerging) {
            if (mo->sc.flags & SC_BURROWED) sc_unburrow(mo);
            mo->sc.queue = (sc_order_queue_t){.active = TC_SPELL, .owner = mo->owner, .count = 1,
                .pending = {{.order = cmd.order, .position = cmd.position,
                             .point = cmd.path.points[0], .mode = cmd.path.mode}}};
            continue;
        }
        cmd.units[0] = mo->id;
        G_RunTiccmd(mo->owner, &cmd);
    }
}

static void apply_property(mobj_t *mo, const sc_mission_t *m, unsigned index) {
    if (!m->uprp || !index || index > m->uprp_size / 20) return;
    const uint8_t *p = m->uprp + (index - 1) * 20;
    unsigned special = read_u16_le(p), data = read_u16_le(p + 2), state = read_u16_le(p + 14);
    if ((data & 1) && p[4] < 8) {
        mo->owner = mo->team = p[4];
        mo->sc.sprite_owner = p[4];
        mo->allegiance = sc_allegiance_for(p[4]);
    }
    if (data & 2) sc_initial_hp(mo, p[5]);
    sc_initial_vitals(mo, data, p[6], p[7]);
    sc_initial_ability_state(mo, special, state);
    if (data & 0x20) sc_initial_hangar(mo, read_u16_le(p + 12));
    if ((special & 16) && (state & 16)) mo->sc.flags |= SC_INVINCIBLE;
    if ((special & 8) && (state & 8)) sc_initial_hallucination(mo);
}

/* Keep the native collision box inside the map, matching OpenBW's
 * restrict_unit_pos_to_bounds before its building-specific placement snap. */
static ivec2_t create_unit_position(ivec2_t pixel, unsigned unit) {
    irect_t bounds = sc_units[unit].bounds;
    int left = pixel.x + bounds.x;
    int right = left + bounds.w;
    int top = pixel.y + bounds.y;
    int bottom = top + bounds.h;
    int map_width = level.width * 32, map_height = level.height * 32;
    if (left < 0) pixel.x -= left;
    else if (right >= map_width) pixel.x -= right - map_width;
    if (top < 0) pixel.y -= top;
    else if (bottom >= map_height) pixel.y -= bottom - map_height;
    return pixel;
}

static void create_units(sc_mission_t *m, const uint8_t *a, int current) {
    unsigned player = read_u32_le(a + 16), loc = read_u32_le(a);
    unsigned unit = read_u16_le(a + 24), number = read_u32_le(a + 20);
    int players[8], n = collect_players(m, player, current, players);
    if (!n || unit >= SC_TYPES || !(sc_units[unit].availability & 2)) return;
    int l, t, r, b;
    if (loc ? !trigger_loc_box(m, loc, &l, &t, &r, &b) :
              !loc_box(m, 64, &l, &t, &r, &b)) return;
    bool props = (a[28] & 8) != 0;
    int count = a[27];
    for (int i = 0; i < n; i++) for (int c = 0; c < count; c++) {
        int col = c % 8, row = c / 8;
        ivec2_t pixel = {(l + r) / 2 + col * 32, (t + b) / 2 + row * 32};
        pixel = create_unit_position(pixel, unit);
        if (sc_units[unit].flags & SC_UNIT_BUILDING) {
            isize2_t foot = actor_types[unit].footprint;
            ivec2_t cell = {
                (pixel.x - foot.w * 16) / 32,
                (pixel.y - foot.h * 16) / 32,
            };
            if (cell.x < 0) cell.x = 0;
            if (cell.y < 0) cell.y = 0;
            if (cell.x + foot.w > level.width) cell.x = level.width - foot.w;
            if (cell.y + foot.h > level.height) cell.y = level.height - foot.h;
            if (!P_CanPlaceBuildingForOwner((uint16_t)(unit + 1), cell, players[i])) continue;
            fixed2_t snapped = P_BuildingPosition((uint16_t)(unit + 1), cell);
            pixel = (ivec2_t){snapped.x >> 11, snapped.y >> 11};
        }
        bool resource = (unit + 1 >= MT_MINERAL_FIELD1 && unit + 1 <= MT_MINERAL_FIELD3) ||
                        unit + 1 == MT_VESPENE_GEYSER;
        bool refinery = unit + 1 == MT_REFINERY || unit + 1 == MT_EXTRACTOR || unit + 1 == MT_ASSIMILATOR;
        int amount = unit + 1 >= MT_MINERAL_FIELD1 && unit + 1 <= MT_MINERAL_FIELD3 ? 1500 : 5000;
        if (props && number && m->uprp && number <= m->uprp_size / 20) {
            const uint8_t *p = m->uprp + (number - 1) * 20;
            if (read_u16_le(p + 2) & 16) {
                unsigned value = read_u32_le(p + 8);
                amount = value > INT_MAX ? INT_MAX : (int)value;
            }
        }
        mobj_t *mo = sc_spawn_actor(unit, pixel,
                                    resource || sc_addon_parent(unit + 1) ? 11 : (uint8_t)players[i]);
        if (mo && (resource || refinery) && !sc_add_resource_vent(mo, amount)) {
            P_RemoveMobj(mo);
            continue;
        }
        if (mo && props) apply_property(mo, m, number);
        if (mo && (sc_unit(mo)->flags & SC_UNIT_BUILDING) && !sc_addon_parent(mo->type_id)) {
            irect_t bounds = P_MobjCells(mo);
            ivec2_t cell = {bounds.x, bounds.y};
            if (fixed2_equal(fixed3_xy(mo->core.position), P_BuildingPosition(mo->type_id, cell)))
                sc_reconnect_addon(mo, cell);
        }
    }
}

static void alter_resource(int player, int which, int mod, uint32_t amount) {
    for (int r = 0; r < 2; r++) {
        if (which == r || which == 2) {
            int *slot = &level.player_resources[player][r];
            int64_t value = *slot;
            if (mod == 7) value = amount;
            else if (mod == 8) value += amount;
            else if (mod == 9) value -= amount;
            *slot = value < 0 ? 0 : value > INT_MAX ? INT_MAX : (int)value;
        }
    }
}

static void set_alliance(int a, int b, int status) {
    if (a < 0 || b < 0 || a >= 8 || b >= 8 || a == b) return;
    sc_mission_t *m = mission(&level);
    if (!m) return;
    uint32_t bit = UINT32_C(0x40000000) >> b;
    if (status < 0 || status > 2) return;
    m->neutral_relations[a] &= ~bit;
    if (status == 0) m->allies[a] &= ~bit;
    else m->allies[a] |= bit;
    if (status == 2) m->allied_victory[a] |= bit;
    else m->allied_victory[a] &= ~bit;
}

/* OpenBW give_unit_to grants each unit's native technologies and copies the
 * giver's higher unit-specific upgrade levels. Bits are DAT row numbers. */
#define SC_BIT(n) (UINT64_C(1) << (n))
static void give_abilities(const mobj_t *mo, uint8_t owner) {
    uint64_t upgrades = 0, techs = 0;
    switch (mo->type_id) {
    case MT_MARINE: upgrades = SC_BIT(16); techs = SC_BIT(SC_TECH_STIM_PACKS); break;
    case MT_FIREBAT: techs = SC_BIT(SC_TECH_STIM_PACKS); break;
    case MT_GHOST: upgrades = SC_BIT(20)|SC_BIT(21); techs = SC_BIT(SC_TECH_LOCKDOWN)|SC_BIT(SC_TECH_PERSONNEL_CLOAKING); break;
    case MT_VULTURE: upgrades = SC_BIT(17); techs = SC_BIT(SC_TECH_SPIDER_MINES); break;
    case MT_SIEGE_TANK: case MT_SIEGE_MODE: techs = SC_BIT(SC_TECH_SIEGE_MODE); break;
    case MT_WRAITH: upgrades = SC_BIT(22); techs = SC_BIT(SC_TECH_CLOAKING_FIELD); break;
    case MT_SCIENCE_VESSEL: upgrades = SC_BIT(19); techs = SC_BIT(SC_TECH_DEFENSIVE_MATRIX)|SC_BIT(SC_TECH_IRRADIATE)|SC_BIT(SC_TECH_EMP); break;
    case MT_BATTLECRUISER: upgrades = SC_BIT(23); techs = SC_BIT(SC_TECH_YAMATO_GUN); break;
    case MT_ZERGLING: upgrades = SC_BIT(27)|SC_BIT(28); techs = SC_BIT(SC_TECH_BURROWING); break;
    case MT_HYDRALISK: upgrades = SC_BIT(29)|SC_BIT(30); techs = SC_BIT(SC_TECH_BURROWING); break;
    case MT_DRONE: case MT_INFESTED_TERRAN: techs = SC_BIT(SC_TECH_BURROWING); break;
    case MT_OVERLORD: upgrades = SC_BIT(24)|SC_BIT(25)|SC_BIT(26); break;
    case MT_QUEEN: upgrades = SC_BIT(31); techs = SC_BIT(SC_TECH_INFESTATION)|SC_BIT(SC_TECH_PARASITE)|SC_BIT(SC_TECH_SPAWN_BROODLING)|SC_BIT(SC_TECH_ENSNARE); break;
    case MT_DEFILER: upgrades = SC_BIT(32); techs = SC_BIT(SC_TECH_BURROWING)|SC_BIT(SC_TECH_DARK_SWARM)|SC_BIT(SC_TECH_PLAGUE)|SC_BIT(SC_TECH_CONSUME); break;
    case MT_ZEALOT: upgrades = SC_BIT(34); break;
    case MT_DRAGOON: upgrades = SC_BIT(33); break;
    case MT_HIGH_TEMPLAR: upgrades = SC_BIT(40); techs = SC_BIT(SC_TECH_ARCHON_WARP)|SC_BIT(SC_TECH_PSIONIC_STORM)|SC_BIT(SC_TECH_HALLUCINATION); break;
    case MT_SHUTTLE: upgrades = SC_BIT(37); break;
    case MT_SCOUT: upgrades = SC_BIT(41)|SC_BIT(42); break;
    case MT_ARBITER: upgrades = SC_BIT(44); techs = SC_BIT(SC_TECH_RECALL)|SC_BIT(SC_TECH_STASIS_FIELD); break;
    case MT_CARRIER: upgrades = SC_BIT(43); break;
    case MT_REAVER: upgrades = SC_BIT(35)|SC_BIT(36); break;
    case MT_OBSERVER: upgrades = SC_BIT(38)|SC_BIT(39); break;
    default: break;
    }
    for (int i = 0; i < SC_UPGRADES; i++) if (upgrades & SC_BIT(i)) {
        int from = sc_upgrade_level(mo->owner, i);
        if (from > sc_upgrade_level(owner, i)) level.upgrades[i][owner].weapon = from;
    }
    for (int i = 0; i < SC_TECHS; i++) if (techs & SC_BIT(i))
        level.upgrades[SC_UPGRADES + i][owner].weapon = 1;
}
#undef SC_BIT

/* OpenBW resolves owner-11 targets through the retained sprite owner. */
static bool target_is_enemy_for_owner(const mobj_t *attacker, const mobj_t *target) {
    int target_owner = target->owner == 11 ? target->sc.sprite_owner : target->owner;
    if (attacker->owner >= 8 || target_owner >= 8) return false;
    if (attacker->owner == target_owner) return false;
    sc_mission_t *m = mission(&level);
    uint32_t target_bit = UINT32_C(0x40000000) >> target_owner;
    if (m && (m->neutral_relations[attacker->owner] & target_bit)) return false;
    const uint32_t *allies = G_AllianceMasks(&level);
    return !allies || !(allies[attacker->owner] & (UINT32_C(0x40000000) >> target_owner));
}

/* The target-enemy flag in native orders.dat is set for the targeted casts
 * represented by these tech IDs (Lockdown, Yamato, Parasite, Broodlings). */
static bool cast_targets_enemies(int tech) {
    return tech == SC_TECH_LOCKDOWN || tech == SC_TECH_YAMATO_GUN ||
           tech == SC_TECH_PARASITE || tech == SC_TECH_SPAWN_BROODLING;
}

/* OpenBW trigger_give_unit_to transfers cargo, launched fighters and attached
 * structures along with their owner. This representation stores them as mobjs. */
static void give_one(mobj_t *mo, uint8_t owner) {
    if (!mo || mo->owner == owner) return;
    if (owner < 8) give_abilities(mo, owner);
    /* A planned worker build is an order on the worker in this engine.
     * Neutralizing it must not create a new building later. */
    if (owner == 11 && (mo->traits & MF_HARVESTER) && mo->production && mo->production->placed)
        P_FreeMobjProduction(mo);
    if (mo->production && !mo->production->placed &&
        (((sc_unit(mo)->flags & SC_UNIT_BUILDING) && !(mo->traits & MF_FLY)) ||
         sc_hangar_type(mo->type_id) == MT_INTERCEPTOR || sc_hangar_type(mo->type_id) == MT_SCARAB))
        sc_cancel_production(mo, -1);
    P_MobjSetSelected(mo, false);
    if (!(mo->sc.flags & SC_LOADED) && mo->type_id != MT_INTERCEPTOR && mo->type_id != MT_SCARAB) {
        P_ClearMove(mo);
        mo->movement.goal = fixed3_xy(mo->core.position);
        mo->movement.order_id = 0;
        mo->movement.order_arrived = true;
        mo->core.momentum = fixed3_zero();
        mo->move_only = false;
        mo->attack.target = NULL;
        mo->harvest.target = -1;
        mo->harvest.base = NULL;
        mo->harvest.phase = mo->harvest.timer_ms = 0;
        mo->sc.order = (sc_order_t){0};
        mo->sc.queue = (sc_order_queue_t){0};
        mo->sc.flags &= (uint8_t)~SC_HOLD;
        mo->waypoints = (waypoints_t){0};
    } else mo->sc.queue.owner = owner;
    mo->owner = mo->team = owner;
    if (owner < 8) mo->sc.sprite_owner = owner;
    mo->allegiance = sc_allegiance_for(owner);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *attacker = (mobj_t *)th;
        if (th->function != P_MobjThinker) continue;
        if (attacker->attack.target == mo && !(attacker->traits & (MF_HEAL | MF_REPAIR)) &&
            !target_is_enemy_for_owner(attacker, mo)) attacker->attack.target = NULL;
        if (attacker->sc.order.kind == SC_ORDER_CAST && cast_targets_enemies(attacker->sc.order.tech) &&
            attacker->sc.order.target == mo->id && !target_is_enemy_for_owner(attacker, mo)) {
            /* The cast's target is no longer an enemy. Stop the approach too:
             * otherwise this runtime keeps walking toward its cached target. */
            attacker->sc.order = (sc_order_t){0};
            P_ClearMove(attacker);
            attacker->movement.goal = fixed3_xy(attacker->core.position);
            attacker->movement.order_id = 0;
            attacker->movement.order_arrived = true;
            attacker->core.momentum = fixed3_zero();
            attacker->move_only = false;
            attacker->waypoints = (waypoints_t){0};
        }
    }
    if (owner == 11 && (mo->type_id == MT_HATCHERY || mo->type_id == MT_LAIR || mo->type_id == MT_HIVE))
        mo->sc.larva_ms = INT_MIN; /* OpenBW make_unit_neutral clears the secondary order. */
    if (!(mo->sc.flags & SC_LOADED) && mo->type_id != MT_INTERCEPTOR && mo->type_id != MT_SCARAB &&
        !mo->production && gameinfo && mo->type_id < gameinfo->mobj_type_count) {
        mo->core.state_id = 0;
        P_InitMobj(gameinfo, mo); /* Spawn initialization does not execute an action. */
    }
}

static bool give_unit(mobj_t *mo, uint8_t owner) {
    if (!mo || mo->owner == owner || (mo->sc.flags & (SC_HALLUCINATION | SC_LOADED)) ||
        (mo->type_id >= MT_MINERAL_FIELD1 && mo->type_id <= MT_MINERAL_FIELD3) ||
        mo->type_id == MT_VESPENE_GEYSER || mo->type_id == MT_INTERCEPTOR ||
        mo->type_id == MT_SCARAB || sc_addon_parent(mo->type_id)) return false;
    uint32_t id = mo->id, addon = mo->sc.addon;
    uint32_t nydus = mo->type_id == MT_NYDUS_CANAL ? mo->sc.parent : 0;
    /* Our gas worker stays outside, but MINING on this vent corresponds to
     * OpenBW's hidden HarvestGas worker inside the refinery. */
    if ((!mo->production || !mo->production->placed) &&
        (mo->type_id == MT_REFINERY || mo->type_id == MT_EXTRACTOR || mo->type_id == MT_ASSIMILATOR)) {
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *worker = (mobj_t *)th;
            int vent = worker->harvest.target;
            if (th->function != P_MobjThinker || worker->remove || worker->hp <= 0 ||
                worker->owner != mo->owner || !(worker->traits & MF_HARVESTER) ||
                worker->harvest.phase != HARVEST_PHASE_MINING || vent < 0 || vent >= level.resource_vent_count ||
                level.resource_vents[vent].source_id != id) continue;
            if (level.resource_vents[vent].occupant == worker->id)
                level.resource_vents[vent].occupant = 0;
            give_one(worker, owner);
            break;
        }
    }
    give_one(mo, owner);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *child = (mobj_t *)th;
        if (th->function != P_MobjThinker || child->remove || child->hp <= 0 || child == mo) continue;
        if (child->id == addon || child->id == nydus ||
            (child->sc.parent == id && ((child->sc.flags & SC_LOADED) ||
             child->type_id == MT_INTERCEPTOR || child->type_id == MT_SCARAB)))
            give_one(child, owner);
    }
    return true;
}

/* switch_rescue (0x483e30): the player becomes Rescue Passive, is neutral to
 * every player in both directions of the relation table, and its units take
 * order 161 (Idle (Rescuable)) with their AI and target state cleared. */
void sc_ai_switch_rescue(sc_mission_t *m, int player) {
    if (!m || player < 0 || player >= 8) return;
    m->owners[player] = 3;
    for (int i = 0; i < 8; i++) {
        uint32_t bit = UINT32_C(0x40000000) >> i, own = UINT32_C(0x40000000) >> player;
        m->neutral_relations[player] |= bit;
        m->neutral_relations[i] |= own;
        m->allies[player] &= ~bit;
        m->allies[i] &= ~own;
    }
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->owner != player || mo->remove || mo->hp <= 0) continue;
        P_ClearMove(mo);
        mo->movement.goal = fixed3_xy(mo->core.position);
        mo->movement.order_id = 0;
        mo->movement.order_arrived = true;
        mo->core.momentum = fixed3_zero();
        mo->move_only = false;
        mo->attack.target = NULL;
        mo->sc.queue = (sc_order_queue_t){0};
        mo->waypoints = (waypoints_t){0};
        mo->sc.order = (sc_order_t){.kind = SC_ORDER_RESCUE};
    }
}

/* 0x489f85 copies the bounds into the thread. Moving a trigger
 * location after dispatch must not retarget an outstanding script. */
void sc_ai_snapshot_location(const sc_mission_t *m, sc_ai_thread_t *s) {
    if (!trigger_loc_box(m, s->location, &s->left, &s->top, &s->right, &s->bottom))
        s->location = 0;
}

/* player_enemy (0x483100) and player_ally (0x483170) update one
 * direction of the relation table for owners inside the rectangle. */
void sc_ai_relation(sc_mission_t *m, const sc_ai_thread_t *s, bool ally) {
    if (!s->location) return;
    int player = s->owner;
    uint32_t found = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->remove || mo->hp <= 0 || mo->owner == player || mo->owner >= 8) continue;
        if (inside(mo, s->left, s->top, s->right, s->bottom)) found |= UINT32_C(0x40000000) >> mo->owner;
    }
    for (int i = 0; i < 8; i++) {
        uint32_t bit = UINT32_C(0x40000000) >> i;
        if (!(found & bit)) continue;
        m->neutral_relations[player] &= ~bit;
        if (ally) m->allies[player] |= bit;
        else m->allies[player] &= ~bit;
    }
}

/* enter_bunker (0x4a7520): every unit of the trigger owner inside the
 * location rectangle walks into the nearest Bunker of the same owner that
 * 0x4326d0 (sc_can_board) allows. */
void sc_ai_enter_bunker(const sc_ai_thread_t *s) {
    if (!s->location) return;
    int player = s->owner;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *unit = (mobj_t *)th;
        if (unit->remove || unit->hp <= 0 || unit->owner != player ||
            (unit->sc.flags & SC_LOADED) || !inside(unit, s->left, s->top, s->right, s->bottom)) continue;
        mobj_t *bunker = NULL;
        int nearest = 0;
        for (thinker_t *bh = thinkercap.next; bh != &thinkercap; bh = bh->next) {
            if (bh->function != P_MobjThinker) continue;
            mobj_t *cand = (mobj_t *)bh;
            if (cand->type_id != MT_BUNKER || cand->owner != player ||
                cand->remove || cand->hp <= 0 || !sc_can_board(unit, cand)) continue;
            int d = sc_unit_distance(unit, cand);
            if (!bunker || d < nearest) { bunker = cand; nearest = d; }
        }
        if (bunker) sc_board(unit, bunker);
    }
}

/* SuiR calls 0x41ba50 with the rusher in ECX and a null override.
 * Its current target supplies the return weapon, vision and upgrades.
 * 0x41c390 compares the inclusive maximum with the collision-box gap. */
static bool rush_engaged(const mobj_t *unit) {
    const mobj_t *enemy = unit->attack.target;
    const sc_unit_t *type = sc_unit(enemy);
    if (!type || enemy->remove || enemy->hp <= 0 || !target_is_enemy_for_owner(unit, enemy)) return false;
    if (enemy->sc.flags & SC_HALLUCINATION) {
        int shields = enemy->sc.flags & SC_STARTED ? enemy->sc.shields >> 8 : type->shields;
        if (enemy->hp + shields != type->hp + type->shields) return false;
    }
    if (!P_CanTarget(enemy, unit) || (unit->sc.flags & SC_INVINCIBLE))
        return enemy->type_id == MT_BUNKER && sc_cargo_space(enemy) > 0;
    if (!P_VisibleTo(enemy, unit)) return false;

    if ((unsigned)type->subunit < SC_TYPES && (sc_units[type->subunit].flags & SC_UNIT_TURRET))
        type = &sc_units[type->subunit];
    const sc_weapon_t *weapon = sc_weapon(unit->traits & MF_FLY ? type->air_weapon : type->ground_weapon);
    if (!weapon) return true; /* 0x41bb40: can attack without a direct weapon. */
    int reach = weapon->max_range;
    /* This classic AI test adds 32 pixels for all three upgrades,
     * including Singularity Charge (0x41bb6a..0x41bbca). */
    if ((enemy->type_id == MT_MARINE && sc_upgrade_level(enemy->owner, SC_UPGRADE_U238)) ||
        (enemy->type_id == MT_HYDRALISK && sc_upgrade_level(enemy->owner, SC_UPGRADE_GROOVED_SPINES)) ||
        (enemy->type_id == MT_DRAGOON && sc_upgrade_level(enemy->owner, SC_UPGRADE_SINGULARITY)))
        reach += 32;
    return sc_unit_distance(enemy, unit) <= reach;
}

/* send_suicide with operand 1, the SuiR script (0x48aa88 -> 0x4a6e00). Each
 * unengaged mobile unit of the owner is released from the
 * AI and sent at the nearest attackable unit of a randomly chosen enemy
 * player: a random start index modulo the enemy count (0x46f200 with 54),
 * walking on to the next enemy player while the chosen one has no
 * attackable unit. A unit with a weapon takes attack-unit (0x419dc0);
 * without one it takes Move (order 6) to the target. Operand 0 (Suic) binds
 * the units to AI regions the engine does not have and is not run.
 * The attack arrays (0x479230), attack timer (0x479490) and optional
 * flingy stopping distance (0x405930) have no counterpart here. */
void sc_ai_suicide_rush(sc_mission_t *m, int player) {
    if (!m || player < 0 || player >= 8) return;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->owner != player || mo->remove || mo->hp <= 0 || (mo->sc.flags & SC_LOADED) ||
            mo->type_id == MT_INTERCEPTOR || mo->type_id == MT_SCARAB ||
            !(mo->traits & MF_MOBILE) || (sc_unit(mo)->flags & (SC_UNIT_BUILDING | SC_UNIT_TURRET))) continue;
        if (rush_engaged(mo)) continue;
        mobjtype_t weapons = {0};
        sc_unit_weapons(mo->type_id, &weapons);
        bool armed = weapons.attack.damage || weapons.air_attack.damage;
        int enemies[8], ne = 0;
        for (int p = 0; p < 8; p++) {
            if (p == player || !slot_active(m, p)) continue;
            for (thinker_t *oh = thinkercap.next; oh != &thinkercap; oh = oh->next) {
                const mobj_t *other = (const mobj_t *)oh;
                if (oh->function != P_MobjThinker || other->owner != p || other->remove || other->hp <= 0) continue;
                if (target_is_enemy_for_owner(mo, other)) { enemies[ne++] = p; }
                break;
            }
        }
        if (!ne) continue;
        unsigned start = sc_random() % (unsigned)ne;
        mobj_t *best = NULL;
        for (int k = 0; k < ne && !best; k++) {
            int p = enemies[(start + (unsigned)k) % (unsigned)ne];
            int64_t best_d = 0;
            for (thinker_t *oh = thinkercap.next; oh != &thinkercap; oh = oh->next) {
                mobj_t *other = (mobj_t *)oh;
                if (oh->function != P_MobjThinker || other->owner != p || other->remove || other->hp <= 0 ||
                    (other->sc.flags & SC_LOADED) || (armed && !P_CanTarget(mo, other))) continue;
                int64_t dx = (other->core.position.x - mo->core.position.x) / SC_PIXELS(1);
                int64_t dy = (other->core.position.y - mo->core.position.y) / SC_PIXELS(1);
                int64_t d = dx * dx + dy * dy;
                if (!best || d < best_d) { best = other; best_d = d; }
            }
        }
        if (!best) continue;
        ticcmd_t cmd = {.order = armed ? TC_ATTACK : TC_MOVE, .count = 1, .target = best->id,
                        .position = best->core.position, .internal = true};
        cmd.units[0] = mo->id;
        G_RunTiccmd(mo->owner, &cmd);
    }
}

/* Order 161 (0x483ec0) uses the trigger finder on a square centred on
 * the rescuable unit. A grounded, complete resource depot also releases
 * the owner's other live units (0x483f86). Hatchery upgrades keep their
 * old type until hand-over, so sc_foundation excludes only new sites. */
void sc_rescue_transfer(mobj_t *mo) {
    const sc_mission_t *m = mission(&level);
    const sc_unit_t *type = sc_unit(mo);
    if (!m || !type || mo->remove || mo->hp <= 0 || mo->owner >= 8) return;
    int x = mo->core.position.x / SC_PIXELS(1), y = mo->core.position.y / SC_PIXELS(1);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *human = (mobj_t *)th;
        if (human == mo || human->remove || human->hp <= 0 || human->owner >= 8 ||
            m->owners[human->owner] != 6 || (human->sc.flags & SC_LOADED) ||
            !inside(human, x - 64, y - 64, x + 64, y + 64)) continue;
        uint8_t owner = mo->owner, rescuer = human->owner;
        if ((type->flags & 0x1000) && !(mo->traits & MF_FLY) && !sc_foundation(mo)) {
            for (thinker_t *it = thinkercap.next; it != &thinkercap; it = it->next) {
                if (it->function != P_MobjThinker) continue;
                mobj_t *unit = (mobj_t *)it;
                if (unit->owner == owner && !unit->remove && unit->hp > 0 && sc_unit(unit))
                    give_one(unit, rescuer);
            }
        } else give_one(mo, rescuer);
        return;
    }
}

/* Pause Game (action 5, 0x4ac330) and Unpause Game (action 6, 0x4ac3a0). The
 * pause is one boolean, not a count; only a trigger owned by a human slot
 * takes effect, and never in a network game. Unpause clears only the
 * executing trigger's own mark, and a trigger that still holds its mark when
 * its action list ends runs Unpause itself. */
static bool pause_owner(const sc_mission_t *m, int owner) {
    return !netgame && owner >= 0 && owner < 12 && (m->owners[owner] == 2 || m->owners[owner] == 6);
}

static void trigger_pause(sc_mission_t *m, sc_trig_t *st) {
    if (m->trigger_paused || !pause_owner(m, st->current)) return;
    m->trigger_paused = true;
    st->pauser = true;
}

static void trigger_unpause(sc_mission_t *m, sc_trig_t *st) {
    if (!m->trigger_paused || !pause_owner(m, st->current)) return;
    st->pauser = false;
    m->trigger_paused = false;
}

bool sc_world_frozen(void) {
    const sc_mission_t *m = mission(&level);
    return m && m->trigger_paused;
}

/* Set Doodad State (action 42, 0x4ae7b0). Only a trigger with a location
 * acts, and only on the first matching unit in it. State 4 enables, 5
 * disables, 0 and 6 toggle; 1-3 and anything above 6 do nothing. "Disabled"
 * is the unit's disabled flag or a lockdown/stasis timer; Enable acts only on
 * a disabled unit, Disable only on an enabled one. Native doors 205–208
 * (local 206–209) run orders that wait for an animation signal. */
bool sc_doodad_disabled(const mobj_t *mo) {
    return mo && mo->sc.doodad_disabled;
}

static void set_doodad_state(sc_mission_t *m, const uint8_t *a, int current) {
    unsigned loc = read_u32_le(a), unit = read_u16_le(a + 24), state = a[27];
    if (!loc || state == 1 || state == 2 || state == 3 || state > 6) return;
    int players[12], n = unit_players(m, read_u32_le(a + 16), current, players);
    mobj_t *target;
    if (!n || gather(m, players, n, unit, loc, 1, &target, 1) < 1) return;
    bool off = sc_disabled(target);
    bool disable = state == 5 || (state != 4 && !off);
    if (disable == off) return;
    if (sc_door_type(target->type_id - 1)) {
        if (!sc_door_order(target, disable)) sc_doodad_door_note(m);
    } else target->sc.doodad_disabled = disable;
}

static void finish_trigger(sc_mission_t *m, sc_trig_t *st) {
    if (st->pauser) trigger_unpause(m, st);
    if (st->preserve) { st->cursor = 0; st->running = false; st->preserve = false; }
    else st->disabled = true;
}

/* OpenBW permits one outstanding Wait per trigger owner; other triggers
 * continue until they themselves reach a Wait. */
static bool player_waiting(const sc_mission_t *m, int owner) {
    for (int i = 0; i < m->trig_count; i++) {
        const sc_trig_t *other = &m->rt[i * 8 + owner];
        if (other->wait_ms <= 0 || other->cursor < 1 || other->cursor > 64) continue;
        const uint8_t *action = m->trig + (size_t)i * 2400 + 320 + (other->cursor - 1) * 32;
        if (action[26] == 4) return true;
    }
    return false;
}

/* Leaderboard actions 17-21, 32-37 and 40 (PyMS TRG.py parameter lists: a
 * string at +4, a location at +0, a quantity at +20 and a unit, resource or
 * score type in the unit field at +24). Each replaces the active
 * leaderboard. Each player's value is the quantity the matching condition
 * measures (Command, Bring, Accumulate, Kill and Score); the retail display
 * and any goal or Greed outcome are not evidenced and not applied.
 * 0x4b0fc0 lists in-game type 2 (CHK OWNR 6) players only, and every active
 * slot when the Computer Players flag (action 32) is set. */
static void leaderboard_refresh(sc_mission_t *m) {
    sc_leaderboard_t *lb = &m->leaderboard;
    if (!lb->kind) return;
    for (int p = 0; p < 8; p++) {
        int64_t value = 0;
        if (slot_active(m, p) && (m->leaderboard_computers || m->owners[p] == 6)) switch (lb->kind) {
        case SC_LB_CONTROL: value = count_units(&p, 1, lb->unit, 0, m, -1, true, true); break;
        case SC_LB_CONTROL_AT: value = count_units(&p, 1, lb->unit, lb->location, m, 1, true, false); break;
        case SC_LB_RESOURCES: value = lb->selector <= 2 ? (int64_t)player_resource_total(p, lb->selector) : 0; break;
        case SC_LB_KILLS: value = (int64_t)player_kills(m, p, lb->unit); break;
        case SC_LB_POINTS: value = player_score(m, p, lb->selector); break;
        default: break; /* Greed: the goal is stored; no value is evidenced. */
        }
        lb->value[p] = value;
    }
}

static bool leaderboard_action(sc_mission_t *m, const uint8_t *a, unsigned id) {
    static const uint8_t kind[SC_TRIG_ACTION_TYPES] = {
        [17] = SC_LB_CONTROL, [18] = SC_LB_CONTROL_AT, [19] = SC_LB_RESOURCES,
        [20] = SC_LB_KILLS, [21] = SC_LB_POINTS, [33] = SC_LB_CONTROL,
        [34] = SC_LB_CONTROL_AT, [35] = SC_LB_RESOURCES, [36] = SC_LB_KILLS,
        [37] = SC_LB_POINTS, [40] = SC_LB_GREED,
    };
    if (id >= SC_TRIG_ACTION_TYPES || !kind[id]) return false;
    sc_leaderboard_t *lb = &m->leaderboard;
    *lb = (sc_leaderboard_t){.kind = kind[id], .goal = id >= 33,
        .title = id == 40 ? 0 : read_u32_le(a + 4), .unit = read_u16_le(a + 24),
        .location = kind[id] == SC_LB_CONTROL_AT ? read_u32_le(a) : 0,
        .quantity = id >= 33 ? read_u32_le(a + 20) : 0};
    if (lb->kind == SC_LB_RESOURCES || lb->kind == SC_LB_POINTS) {
        lb->selector = lb->unit > 255 ? 255 : (uint8_t)lb->unit;
        lb->unit = 0;
    }
    leaderboard_refresh(m);
    return true;
}

static void run_actions(sc_mission_t *m, const uint8_t *trig, sc_trig_t *st, hudtext_t *hud, uint8_t pending[8]) {
    while (st->cursor < 64) {
        const uint8_t *a = trig + 320 + st->cursor * 32;
        uint8_t id = a[26];
        if (!id) { finish_trigger(m, st); return; }
        st->cursor++;
        if (a[28] & 2) continue;
        sc_trigger_note(m, true, id);
        unsigned player = read_u32_le(a + 16), number = read_u32_le(a + 20);
        unsigned loc = read_u32_le(a), unit = read_u16_le(a + 24), time = read_u32_le(a + 12);
        int players[8], n = collect_players(m, player, st->current, players);
        char text[256];
        /* Outcomes are synchronized; presentation is local. */
        bool local = st->current == consoleplayer;
        if ((id == 30 || id == 31) && local) {
            m->unit_speech_muted = id == 30;
            continue;
        }
        if (id == 1 || id == 2 || id == 56) {
            if (m->owners[st->current] == 5 || m->owners[st->current] == 6)
                pending[st->current] = id == 1 ? 1 : id == 2 ? 2 : 3;
            continue;
        }
        if (!local && (id == 8 || id == 9 || id == 10 || id == 12 || id == 28)) continue;
        if (id == 3) { st->preserve = true; continue; }
        if (id == 5) { trigger_pause(m, st); continue; }
        if (id == 6) { trigger_unpause(m, st); continue; }
        if (id == 42) { set_doodad_state(m, a, st->current); continue; }
        if (id == 4) {
            if (player_waiting(m, st->current)) { st->cursor--; return; }
            st->wait_ms = time > INT_MAX ? INT_MAX : time ? (int)time : 1;
            return;
        }
        if ((id == 7 && local) || id == 8) {
            char wav[512];
            str_text(m, read_u32_le(a + 8), wav, sizeof(wav));
            if (wav[0]) sc_brief_voice(level.map_path, wav);
            if (id == 8) continue;
        }
        if (id == 7 || id == 9 || id == 12) {
            if (local) {
                str_text(m, read_u32_le(a + 4), text, sizeof(text));
                if (id == 12) {
                    if (strcmp(m->objectives, text)) {
                        snprintf(m->objectives, sizeof(m->objectives), "%s", text);
                        say(hud, text, 12000);
                    }
                } else say(hud, text, id == 7 ? (time > INT_MAX ? INT_MAX : (int)(time ? time : 5000)) : 8000);
            }
            if (id == 7 && time) { st->wait_ms = time > INT_MAX ? INT_MAX : (int)time; return; }
            continue;
        }
        if (id == 10 || id == 28) {
            look_at(m, loc);
            if (id == 28) say(hud, "Ping", 2000);
            continue;
        }
        if (id == 11 || id == 44) { create_units(m, a, st->current); continue; }
        if (id == 13 && number < 256) {
            uint8_t bit = m->switches[number];
            if (a[27] == 4) bit = 1;
            else if (a[27] == 5) bit = 0;
            else if (a[27] == 6) bit = !bit;
            else if (a[27] == 11) bit = sc_random() & 1;
            m->switches[number] = bit;
            continue;
        }
        if (id == 14) {
            int64_t ms = (int64_t)time * 1000, value = m->countdown_ms;
            if (a[27] == 7) value = ms;
            else if (a[27] == 8) value += ms;
            else if (a[27] == 9) value -= ms;
            m->countdown_ms = value < 0 ? 0 : value > INT_MAX ? INT_MAX : (int)value;
            continue;
        }
        if (id == 15 || id == 16) {
            /* OpenBW +Vi and PyMS -Vi scripts change shared vision. They are
             * not in aiscript.bin and do not pass the retail owner gate. */
            if (id == 15 && ((number & 0x00ffffffu) == 0x0069562bu ||
                             (number & 0x00ffffffu) == 0x0069562du) &&
                (number >> 24) >= '0' && (number >> 24) <= '7') {
                int source = (int)(number >> 24) - '0';
                uint32_t bit = UINT32_C(0x40000000) >> source;
                if ((number & 0xff) == '+') level.sight.allies[st->current] |= bit;
                else if (source != st->current) level.sight.allies[st->current] &= ~bit;
                P_UpdateSight();
                continue;
            }
            /* Action 16 selects a location by its low byte. Zero does nothing. */
            if (id == 15 || (uint8_t)loc)
                sc_ai_script_start(m, st->current, number, id == 16 ? (uint8_t)loc : 0);
            continue;
        }
        if (id == 29) {
            if (local) {
                m->portrait_unit = time ? (uint16_t)unit : 0;
                m->portrait_ms = time > INT_MAX ? INT_MAX : (int)time;
            }
            continue;
        }
        if (id == 32) {
            if (a[27] == 4) m->leaderboard_computers = true;
            else if (a[27] == 5) m->leaderboard_computers = false;
            else if (a[27] == 6) m->leaderboard_computers = !m->leaderboard_computers;
            continue;
        }
        if (leaderboard_action(m, a, id)) continue;
        if (id == 26) {
            int resource_players[8], resource_count = collect_variable_players(m, player, st->current, resource_players);
            for (int i = 0; i < resource_count; i++)
                alter_resource(resource_players[i], (int)unit, a[27], number);
            continue;
        }
        if (id == 27) {
            /* Active score categories 0-6 are computed; Custom and inactive
             * player variables have stored values. */
            int score_players[8], score_count = collect_variable_players(m, player, st->current, score_players);
            if (unit <= 7) for (int i = 0; i < score_count; i++) {
                int owner = score_players[i];
                uint32_t *score = unit == 7 ? &m->custom_score[owner] :
                    (m->owners[owner] == 0 || m->owners[owner] == 8) ? &m->score_variables[owner][unit] : NULL;
                if (!score) continue;
                if (a[27] == 7) *score = number;
                else if (a[27] == 8) *score += number;
                else if (a[27] == 9) *score = *score > number ? *score - number : 0;
            }
            continue;
        }
        if (id == 38 && loc && number) {
            mobj_t *found[1];
            int dest_players[8], dn = collect_players(m, player, st->current, dest_players);
            int src = (int)loc - 1, dst = (int)number - 1;
            if (src >= 0 && src < m->loc_count && dst >= 0 && dst < m->loc_count) {
                int dx = 0, dy = 0;
                if (gather(m, dest_players, dn, unit, loc, 1, found, 1)) {
                    fixed2_t at = fixed3_xy(found[0]->core.position);
                    dx = (at.x >> 11) - (m->loc_left[src] + m->loc_right[src]) / 2;
                    dy = (at.y >> 11) - (m->loc_top[src] + m->loc_bottom[src]) / 2;
                }
                int l = m->loc_left[dst] + dx, r = m->loc_right[dst] + dx;
                int t = m->loc_top[dst] + dy, b = m->loc_bottom[dst] + dy;
                if (l < 0) { r -= l; l = 0; }
                if (t < 0) { b -= t; t = 0; }
                if (r >= level.width * 32) { l += level.width * 32 - 1 - r; r = level.width * 32 - 1; }
                if (b >= level.height * 32) { t += level.height * 32 - 1 - b; b = level.height * 32 - 1; }
                m->loc_left[dst] = l; m->loc_right[dst] = r;
                m->loc_top[dst] = t; m->loc_bottom[dst] = b;
            }
            continue;
        }
        if (id == 41) {
            str_text(m, read_u32_le(a + 4), m->next_scenario, sizeof(m->next_scenario));
            continue;
        }
        if (id == 45 && unit < SC_TYPES) {
            for (int i = 0; i < n; i++) {
                uint32_t *row = &m->deaths[players[i]][unit];
                if (a[27] == 7) *row = number;
                else if (a[27] == 8) *row += number;
                else if (a[27] == 9) *row = *row > number ? *row - number : 0;
            }
            continue;
        }
        if (id == 54) { m->countdown_paused = true; continue; }
        if (id == 55) { m->countdown_paused = false; continue; }
        if (id == 57) {
            int self[8], ns = 0;
            if (st->current >= 0 && st->current < 8) self[ns++] = st->current;
            else ns = collect_players(m, (unsigned)st->current, st->current, self);
            int status = (int)unit;
            for (int s = 0; s < ns; s++) for (int i = 0; i < n; i++)
                set_alliance(self[s], players[i], status);
            continue;
        }
        if (id == 46) {
            order_units(m, players, n, unit, loc, number, a[27]);
            continue;
        }
        if (id == 52) {
            modify_deposits(m, player, st->current, loc, number, a[27]);
            continue;
        }
        if (id == 53) {
            modify_hangars(m, players, n, unit, loc, a[27], number);
            continue;
        }
        if (id == 49 || id == 50 || id == 51) {
            modify_vitals(m, players, n, unit, loc, a[27], number, id);
            continue;
        }
        if (id == 43 && thinkercap.next) {
            int l, t, r, b;
            bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
            if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) continue;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *mo = (mobj_t *)th;
                if (th->function != P_MobjThinker || mo->hp <= 0 || mo->remove || !kind_ok(mo, unit) ||
                    (!location_height_ok(m, mo, loc) || (!anywhere && !inside(mo, l, t, r, b)))) continue;
                for (int i = 0; i < n; i++) if (players[i] == mo->owner) {
                    if (a[27] == 4) mo->sc.flags |= SC_INVINCIBLE;
                    else if (a[27] == 5) mo->sc.flags &= (uint8_t)~SC_INVINCIBLE;
                    else if (a[27] == 6) mo->sc.flags ^= SC_INVINCIBLE;
                    break;
                }
            }
            continue;
        }
        if (id == 25 && thinkercap.next) {
            int l, t, r, b;
            bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
            if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) continue;
            unsigned removed = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *mo = (mobj_t *)th;
                if (th->function != P_MobjThinker || mo->hp <= 0 || mo->remove ||
                    (mo->sc.flags & SC_LOADED) ||
                    (!anywhere && !inside(mo, l, t, r, b))) continue;
                if (remove_at_location_tree(mo, m, players, n, unit, loc, a[27], &removed)) break;
            }
            continue;
        }
        if ((id == 22 || id == 23 || id == 24) && thinkercap.next) {
            int l, t, r, b;
            bool at_location = id == 23;
            bool anywhere = !at_location || !loc || (loc == 64 && m->loc_count < 64);
            if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) continue;
            unsigned removed = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *mo = (mobj_t *)th;
                if (th->function != P_MobjThinker || mo->hp <= 0 || mo->remove || !kind_ok(mo, unit) ||
                    (id == 23 && !location_height_ok(m, mo, loc)) ||
                    (!anywhere && !inside(mo, l, t, r, b))) continue;
                for (int i = 0; i < n; i++) if (players[i] == mo->owner) {
                    if (id == 22 || id == 23) P_DamageMobj(mo, NULL, mo->hp);
                    else { G_UnitKilled(mo, NULL); P_RemoveMobj(mo); }
                    removed++;
                    break;
                }
                if (id == 23 && a[27] && removed >= a[27]) break;
            }
            continue;
        }
        if (id == 48 && (number < 8 || number == 13) && thinkercap.next) {
            int l, t, r, b;
            bool anywhere = !loc || (loc == 64 && m->loc_count < 64);
            if (!anywhere && !trigger_loc_box(m, loc, &l, &t, &r, &b)) continue;
            uint8_t owner = number == 13 ? (uint8_t)st->current : (uint8_t)number;
            unsigned given = 0;
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                mobj_t *mo = (mobj_t *)th;
                if (th->function != P_MobjThinker || mo->hp <= 0 || mo->remove || !kind_ok(mo, unit) ||
                    (!location_height_ok(m, mo, loc) || (!anywhere && !inside(mo, l, t, r, b)))) continue;
                for (int i = 0; i < n; i++) if (players[i] == mo->owner) {
                    if (give_unit(mo, owner)) given++;
                    break;
                }
                if (a[27] && given >= a[27]) break;
            }
            continue;
        }
        if (id == 39) {
            move_units(m, players, n, unit, loc, number, a[27]);
            continue;
        }
    }
    finish_trigger(m, st);
}

/* Computer and human slots take part in elimination (not rescuable or
 * neutral ones). A map that declares its own Victory action decides both
 * outcomes through its triggers; a melee map without one is eliminated. */
bool G_PlayerSide(int owner) {
    sc_mission_t *m = mission(&level);
    if (!m || owner < 0 || owner >= 8) return false;
    uint8_t kind = m->owners[owner];
    return kind == 1 || kind == 2 || kind == 5 || kind == 6;
}

bool G_UnitHoldsSide(const mobj_t *unit) {
    return unit->thinker.function == P_MobjThinker && unit->type_id && unit->type_id <= SC_TYPES;
}

void G_ShowOutcome(outcome_t outcome) {
    sc_mission_t *m = mission(&level);
    int result = outcome == OUTCOME_VICTORY ? 1 : outcome == OUTCOME_DEFEAT ? 2 : 3;
    if (m) m->result = result;
    sc_show_result(result);
}

unsigned G_LevelObjectives(mobj_t *const *units, int count) {
    (void)units; (void)count;
    sc_mission_t *m = mission(&level);
    if (!m) return 0;
    return m->has_victory ? 0 : ELIMINATE_ALL;
}

void sc_mission_tick(level_t *map, hudtext_t *hud, int dt_ms) {
    sc_mission_t *m = mission(map);
    if (!m) return;
    if (consoleplayer >= 0 && consoleplayer < 8 && !m->result && m->player_result[consoleplayer]) {
        int result = m->player_result[consoleplayer];
        G_EndLevel(result == 1 ? OUTCOME_VICTORY : result == 2 ? OUTCOME_DEFEAT : OUTCOME_DRAW);
    }
    int ms = dt_ms < 1 ? 1 : dt_ms;
    /* The world runs 24 AI frames per second. Trigger waits can also
     * tick during a scripted pause, while the world clock is stopped. */
    if (!m->trigger_paused) {
        m->ai_phase += 24;
        if (m->ai_phase >= RTS_TICRATE) {
            m->ai_phase -= RTS_TICRATE;
            if (m->ai_thread_count) sc_aiscript_frame(m);
        }
    }
    /* While a trigger holds the pause the retail executor (0x4b4120) keeps
     * evaluating triggers and counting Wait timers but skips the block that
     * advances elapsed game time and the countdown timer. */
    if (!m->trigger_paused) m->elapsed_ms += ms;
    if (m->portrait_ms > 0) {
        m->portrait_ms -= ms;
        if (m->portrait_ms <= 0) { m->portrait_ms = 0; m->portrait_unit = 0; }
    }
    /* Score: a rise in stock is income, a fall is spending. */
    for (int p = 0; p < 8; p++) for (int r = 0; r < 2; r++) {
        int now = map->player_resources[p][r], delta = now - m->stock[p][r];
        if (m->stock_seen && delta > 0) {
            int64_t total = (int64_t)m->gathered[p][r] + delta;
            m->gathered[p][r] = total > INT_MAX ? INT_MAX : (int)total;
        } else if (m->stock_seen && delta < 0) {
            int64_t total = (int64_t)m->spent[p] - delta;
            m->spent[p] = total > INT_MAX ? INT_MAX : (int)total;
        }
        m->stock[p][r] = now;
    }
    m->stock_seen = true;
    /* A melee map can omit TRIG. Campaign maps carry a Victory action, so
     * elimination applies only when the map never declares its own winner. */
    if (m->trig) {
        if (!m->trigger_paused && !m->countdown_paused && m->countdown_ms > 0) {
            m->countdown_ms -= ms;
            if (m->countdown_ms < 0) m->countdown_ms = 0;
        }
        /* All player wait timers advance before any trigger is revisited. */
        for (int i = 0; i < m->trig_count * 8; i++) {
            sc_trig_t *st = &m->rt[i];
            if (st->wait_ms > 0) {
                st->wait_ms -= ms;
                if (st->wait_ms <= 0) st->wait_ms = -1;
            }
        }
        uint8_t pending[8] = {0};
        for (int i = 0; i < m->trig_count; i++) {
            const uint8_t *trig = m->trig + (size_t)i * 2400, *mask = trig + 2372;
            for (int p = 0; p < 8; p++) {
                if (m->player_result[p] || !owns_trigger(m, mask, p)) continue;
                sc_trig_t *st = &m->rt[i * 8 + p];
                if (st->disabled) continue;
                st->current = p;
                if (st->wait_ms) {
                    if (st->wait_ms > 0) continue;
                    const uint8_t *last = st->cursor ? trig + 320 + (st->cursor - 1) * 32 : NULL;
                    if (last && last[26] == 4 && player_waiting(m, p)) continue;
                    st->wait_ms = 0;
                    run_actions(m, trig, st, hud, pending);
                    continue;
                }
                if (st->running) { run_actions(m, trig, st, hud, pending); continue; }
                if (!conditions_ok(m, trig, p)) continue;
                st->running = true;
                st->cursor = 0;
                run_actions(m, trig, st, hud, pending);
            }
        }
        for (int p = 0; p < 8; ++p) if (pending[p] && !m->player_result[p]) {
            m->player_result[p] = pending[p];
            if (pending[p] == 2) for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
                if (th->function != P_MobjThinker) continue;
                mobj_t *mo = (mobj_t *)th;
                if (!mo->remove && mo->owner == p) give_one(mo, 11);
            }
            if (p == consoleplayer)
                G_EndLevel(pending[p] == 1 ? OUTCOME_VICTORY : pending[p] == 2 ? OUTCOME_DEFEAT : OUTCOME_DRAW);
        }
        leaderboard_refresh(m);
    }
}

void G_UnitDamaged(mobj_t *mo, const mobj_t *source, int old_hp) {
    (void)old_hp;
    /* A lethal first hit must credit the current source in Kills triggers. */
    mo->sc.flags |= SC_HIT;
    mo->sc.attacker = source && source->owner < 8 ? source->owner : 255;
    if (mo->hp > 0) return;
    sc_mission_t *m = mission(&level);
    if (!m || mo->owner >= 8 || !mo->type_id || mo->type_id > SC_TYPES) return;
    unsigned type = mo->type_id - 1;
    if (m->deaths[mo->owner][type] < UINT32_MAX) m->deaths[mo->owner][type]++;
    if ((mo->sc.flags & SC_HIT) && mo->sc.attacker < 8 && m->kills[mo->sc.attacker][type] < 65535)
        m->kills[mo->sc.attacker][type]++;
}

bool sc_mission_bind(level_t *map) {
    sc_mission_t *m = mission(map);
    if (!m) return false;
    const uint8_t *bytes = m->file.bytes;
    size_t size = m->file.size;
    for (size_t at = 0; at + 8 <= size;) {
        const uint8_t *tag = bytes + at, *data = tag + 8;
        size_t n = read_u32_le(tag + 4);
        if (n > size - at - 8) return false;
        if (!memcmp(tag, "TRIG", 4)) { m->trig = data; m->trig_size = n; }
        else if (!memcmp(tag, "STR ", 4)) { m->str = data; m->str_size = n; }
        else if (!memcmp(tag, "UPRP", 4)) { m->uprp = data; m->uprp_size = n; }
        else if (!memcmp(tag, "OWNR", 4) && n >= 12) memcpy(m->owners, data, 12);
        else if (!memcmp(tag, "SIDE", 4) && n >= 12) memcpy(m->side, data, 12);
        else if (!memcmp(tag, "FORC", 4) && n >= 20) {
            memcpy(m->force, data, 8);
            memcpy(m->force_flags, data + 16, 4);
        } else if (!memcmp(tag, "MRGN", 4)) {
            if (n % 20 || n / 20 > SC_LOCATION_COUNT) return false;
            m->loc_count = (int)(n / 20);
            for (int i = 0; i < m->loc_count; i++) {
                const uint8_t *loc = data + (size_t)i * 20;
                m->loc_left[i] = (int)read_u32_le(loc);
                m->loc_top[i] = (int)read_u32_le(loc + 4);
                m->loc_right[i] = (int)read_u32_le(loc + 8);
                m->loc_bottom[i] = (int)read_u32_le(loc + 12);
                m->loc_elevation[i] = read_u16_le(loc + 18);
            }
        }
        at += 8 + n;
    }
    if (m->trig_size) {
        if (m->trig_size % 2400) return false;
        m->trig_count = (int)(m->trig_size / 2400);
        m->rt = calloc((size_t)m->trig_count * 8, sizeof(*m->rt));
        if (!m->rt) return false;
        for (int i = 0; i < m->trig_count; i++) {
            const uint8_t *trig = m->trig + (size_t)i * 2400;
            for (int a = 0; a < 64 && !m->has_victory; a++)
                if (trig[320 + a * 32 + 26] == 1) m->has_victory = true;
        }
    }
    map->player_teams = true;
    for (int a = 0; a < 8; a++) {
        uint32_t mask = UINT32_C(0x40000000) >> a, victory = mask, vision = mask;
        int force = m->force[a];
        bool allied = force < 4 && (m->force_flags[force] & 2);
        bool allied_victory = allied && (m->force_flags[force] & 4);
        bool shared = force < 4 && (m->force_flags[force] & 16);
        for (int b = 0; b < 8; b++) {
            if (allied && m->force[b] == force) mask |= UINT32_C(0x40000000) >> b;
            if (allied_victory && m->force[b] == force) victory |= UINT32_C(0x40000000) >> b;
            if (shared && m->force[b] == force) vision |= UINT32_C(0x40000000) >> b;
        }
        m->allies[a] = mask;
        m->allied_victory[a] = victory;
        for (int b = 0; b < 8; b++)
            if (m->owners[a] == 3 || m->owners[a] == 7 || m->owners[b] == 3 || m->owners[b] == 7)
                m->neutral_relations[a] |= UINT32_C(0x40000000) >> b;
        map->sight.allies[a] = vision;
    }
    m->rng = 1;
    return true;
}

/* The active leaderboard, or NULL. Values are per player slot. */
const sc_leaderboard_t *sc_leaderboard(void) {
    sc_mission_t *m = mission(&level);
    return m && m->leaderboard.kind ? &m->leaderboard : NULL;
}

/* The Talking Portrait unit and the milliseconds it has left. */
bool sc_talking_portrait(uint16_t *unit, int *ms) {
    sc_mission_t *m = mission(&level);
    if (!m || m->portrait_ms <= 0) return false;
    if (unit) *unit = m->portrait_unit;
    if (ms) *ms = m->portrait_ms;
    return true;
}

int sc_elapsed_ms(void) {
    sc_mission_t *m = mission(&level);
    return m ? m->elapsed_ms : 0;
}

void sc_player_stats(int owner, sc_stats_t *out) {
    memset(out, 0, sizeof(*out));
    sc_mission_t *m = mission(&level);
    if (!m || owner < 0 || owner >= 8) return;
    for (int t = 0; t < SC_TYPES; t++) {
        out->lost[t] = m->deaths[owner][t] > 65535 ? 65535 : (int)m->deaths[owner][t];
        out->killed[t] = m->kills[owner][t];
    }
    out->gathered[0] = m->gathered[owner][0];
    out->gathered[1] = m->gathered[owner][1];
    out->spent = m->spent[owner];
}
