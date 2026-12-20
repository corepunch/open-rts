#include "dc_local.h"
#include "gamestat.h"
#include "info.h"

/* EXP 0x47849a builds the station grid once. The second PTH section uses
 * simulation rows. Its zero family is impassable even on otherwise clear ground. */
uint8_t     DC_ZoneAt(const dc_zones_t *zones, const level_t *map, ivec2_t cell)                                                         {
    if (!zones || !L_Contains(map, cell.x, cell.y)) {
        return 0;
    }
    const uint8_t *cells = zones->file.bytes + DC_ROUTE_BYTES;
    int            index = L_Index(map, cell.x, cell.y);
    if (cells[index]) {
        return cells[index];
    }
    // a city, aircraft or deposit can cover blocked cells
    for (int r = 1; r < map->width || r < map->height; ++r) {
        for (int y = cell.y - r; y <= cell.y + r; ++y) {
            for (int x = cell.x - r; x <= cell.x + r; ++x) {
                if (y != cell.y - r && y != cell.y + r && x == cell.x - r + 1) {
                    x = cell.x + r;
                }
                if (L_Contains(map, x, y) && cells[L_Index(map, x, y)]) {
                    return cells[L_Index(map, x, y)];
                }
            }
        }
    }
    return 0;
}

void        DC_BuildZones(dc_zones_t *zones, const level_t *map, const ivec2_t *starts)                                                  {
    const uint8_t *cells            = zones->file.bytes + DC_ROUTE_BYTES;
    unsigned       size[DC_ZONES]   = {0};
    unsigned       sum_x[DC_ZONES]  = {0};
    unsigned       sum_y[DC_ZONES]  = {0};
    unsigned       radius[DC_ZONES] = {0};
    for (int i = 0; i < map->width * map->height; ++i) {
        unsigned zone = cells[i];
        ++size[zone];
        sum_x[zone] += i % map->width;
        sum_y[zone] += i / map->width;
    }
    for (int zone = 1; zone < DC_ZONES; ++zone) {
        if (!size[zone]) {
            continue;
        }
        sum_x[zone] /= size[zone];
        sum_y[zone] /= size[zone];
        radius[zone] = UINT_MAX;
        for (int dest = 1; dest < DC_ZONES; ++dest) {
            if (dest != zone && size[dest] && zones->file.bytes[zone * DC_ZONES + dest] == dest && zones->links[zone] < DC_LINKS) {
                zones->neighbors[zone][zones->links[zone]++] = dest;
            }
        }
    }
    // minimizing square radius in row order is the retail expanding square,
    // including the Y then X tie break, with a single pass over the cells.
    for (int i = 0; i < map->width * map->height; ++i) {
        int zone = cells[i];
        if (!zone) {
            continue;
        }
        ivec2_t  cell = L_Cell(map, i);
        unsigned dx   = abs(cell.x - (int)sum_x[zone]);
        unsigned dy   = abs(cell.y - (int)sum_y[zone]);
        unsigned r    = dx > dy ? dx : dy;
        if (r < radius[zone]) {
            radius[zone]   = r;
            zones->x[zone] = cell.x;
            zones->y[zone] = cell.y;
        }
    }
    memset(zones->distance, UINT8_MAX, sizeof(zones->distance));
    for (int owner = 0; owner < DC_PLAYER_COUNT; ++owner) {
        uint8_t  queue[DC_ZONES];
        uint8_t *dist = zones->distance[owner];
        int      tail = 0;
        int      home = DC_ZoneAt(zones, map, starts[owner]);
        if (!home) {
            continue;
        }
        dist[home]    = 0;
        queue[tail++] = home;
        for (int i = 0; i < tail; ++i) {
            int from = queue[i];
            for (int j = 0; j < zones->links[from]; ++j) {
                int next = zones->neighbors[from][j];
                if (dist[next] == UINT8_MAX) {
                    dist[next]    = dist[from] + 1;
                    queue[tail++] = next;
                }
            }
        }
    }
}

/* EXP krusty_get_distance 0x46842c. Reject broken paths and loops in
 * external maps instead of indexing the path table past its end. */
int         DC_ZoneDistance(const dc_zones_t *zones, int start, int end)                                                                 {
    for (int i = 0; start && end && i < DC_ZONES; ++i) {
        if (start == end) {
            return i;
        }
        start = zones->file.bytes[start * DC_ZONES + end];
    }
    return UINT8_MAX;
}

// EXP get_threat 0x479b42 counts each hostile zone once.
int         DC_RouteThreat(const dc_zones_t *zones, const dc_influence_t *intel, int owner, int start, int end, const uint8_t *next)     {
    // the copy at 0x479e60 restores the first ring to the output.
    // 0x479e7c reads the original input again, repeating the second ring.
    enum { RINGS = 2 };
    bool    seen[DC_ZONES] = {0};
    uint8_t near[DC_ZONES];
    int     count          = 0;
    for (int z = start; ; z = next ? next[z] : zones->file.bytes[z * DC_ZONES + end]) {
        if (!z || seen[z]) {
            return -1;
        }
        seen[z]       = true;
        near[count++] = z;
        if (z == end) {
            break;
        }
    }
    int head = 0;
    for (int ring = 0; ring < RINGS; ++ring) {
        int limit = count;
        while (head < limit) {
            int z = near[head++];
            for (int i = 0; i < zones->links[z]; ++i) {
                int n = zones->neighbors[z][i];
                if (!seen[n]) {
                    seen[n]       = true;
                    near[count++] = n;
                }
            }
        }
    }
    int threat = 0;
    for (int i = 0; i < count; ++i) {
        const dc_influence_t *area = &intel[near[i]];
        if (area->team != owner) {
            threat += area->force;
        }
    }
    return threat;
}

/* EXP find_new_path 0x479479. Visiting the open list in insertion
 * order resolves equal costs the same way as scanning its byte links. */
bool        DC_Detour(const dc_zones_t *zones, const dc_influence_t *intel, int owner, int start, int end, int strength, uint8_t *next)   {
    enum { WEIGHT = 10, UNREACHED = 0xfffe, CLOSED = 0xffff };
    uint16_t cost[DC_ZONES];
    uint8_t  previous[DC_ZONES] = {0};
    uint8_t  link[DC_ZONES]     = {0};
    if (start <= 0 || start >= DC_ZONES || end <= 0 || end >= DC_ZONES) {
        return false;
    }
    for (int i = 0; i < DC_ZONES; ++i) {
        cost[i] = UNREACHED;
    }
    int head    = start;
    cost[start] = 0;
    while (head) {
        int      from = head;
        uint8_t *best = NULL;
        for (int i = head; link[i]; i = link[i]) {
            if (cost[link[i]] < cost[from]) {
                best = &link[i];
                from = link[i];
            }
        }
        if (from == end) {
            memset(next, 0, DC_ZONES);
            for (int i = end; i != start; i = previous[i]) {
                next[previous[i]] = i;
            }
            return true;
        }
        if (best) {
            *best = link[from];
        } else {
            head = link[from];
        }
        int base   = cost[from];
        cost[from] = CLOSED;
        for (int i = zones->links[from]; i > 0; --i) {
            int z = zones->neighbors[from][i - 1];
            if (!z || cost[z] == CLOSED) {
                continue;
            }
            int danger = 0;
            for (int j = 0; j < zones->links[z]; ++j) {
                const dc_influence_t *area = &intel[zones->neighbors[z][j]];
                if (area->team != owner) {
                    danger += area->force;
                }
            }
            int score = base + 1 + WEIGHT * danger / (strength > 0 ? strength : 1);
            if (score >= cost[z]) {
                continue;
            }
            if (cost[z] == UNREACHED) {
                link[z] = head;
                head    = z;
            }
            cost[z]     = score;
            previous[z] = from;
        }
    }
    return false;
}

/* EXP 0x47a21d multiplies before division and uses the class slot,
 * not the faction-specific type, for the attacking group's roster. */
static int  strength(int type, int count, int *air)                                                                                      {
    int gun = type < GAMESTAT_UNIT_COUNT ? dc_gamestat_units[type].values[GAMESTAT_UNIT_WEAPON0] : DC_CouncilWeapon(type);
    if (gun < 0) {
        return -1;
    }
    int armor = type < GAMESTAT_UNIT_COUNT ? dc_gamestat_units[type].values[GAMESTAT_UNIT_FLY] : (int)actor_type_by_id(DC_CouncilActor(type))->armor_class;
    if ((unsigned)armor >= GAMESTAT_MBULLET_COLS) {
        return 0;
    }
    for (int i = 0; i < GAMESTAT_WEAPON_COUNT; ++i) {
        const DcGamestatWeapon *weapon = &dc_gamestat_weapons[i];
        if (weapon->id == gun && (unsigned)weapon->weapon_class < GAMESTAT_MBULLET_ROWS) {
            // ai_compute_zones reads the converted 8.8 table. The
            // special aircraft divisor remains the literal 50.
            int factor = dc_gamestat_mbullet.values[weapon->weapon_class][1] * 256 / 100;
            int target = armor == DC_ARMOR_AIR ? 50 : dc_gamestat_mbullet.values[1][armor] * 256 / 100;
            if (air) {
                *air = dc_gamestat_mbullet.values[weapon->weapon_class][DC_ARMOR_AIR] * 256 / 100;
            }
            return target ? count * factor * 25 / target : 0;
        }
    }
    return 0;
}

int         DC_ArmyStrength(const int *counts)                                                                                           {
    int total = 0;
    for (int slot = 0; slot < DC_AI_CLASSES; ++slot) {
        if (counts[slot]) {
            int value = strength(slot, counts[slot], NULL);
            if (value > 0) {
                total += value;
            }
        }
    }
    return total;
}

/* EXP 0x477bd9 maintains independent winners for firepower, aircraft
 * and anti-aircraft fire. An equal exchange leaves the newcomer at zero. */
static void oppose(dc_influence_t *area, uint8_t *side, int *power, int team, int value)                                                  {
    if (value <= 0) {
        return;
    }
    if (!*power || *side == team) {
        *side   = team;
        *power += value;
        return;
    }
    area->conflict = true;
    if (*power > value) {
        *power -= value;
    } else {
        *side  = team;
        *power = value - *power;
    }
}

static void observe(dc_influence_t *area, int type, int team, int owner)                                                                 {
    int air   = 0;
    int value = strength(type, 1, &air);
    if (value < 0) {
        if (team != owner && area->unarmed < UINT8_MAX && (type >= GAMESTAT_UNIT_COUNT || dc_gamestat_units[type].values[GAMESTAT_UNIT_FLY] != DC_ARMOR_IMMUNE)) {
            ++area->unarmed;
        }
        return;
    }
    bool flying = type < GAMESTAT_UNIT_COUNT ? dc_gamestat_units[type].values[DC_COLUMN_FLYING] != 0 : (actor_type_by_id(DC_CouncilActor(type))->traits & MF_FLY) != 0;
    oppose(area, &area->team,        &area->force,  team, value);
    oppose(area, &area->air_team,    &area->air,    team, air);
    oppose(area, &area->flying_team, &area->flying, team, flying ? value : 0);
}

/* KAI+0x1202 is keyed by original slot. An observed replacement
 * suppresses the old sighting even if the old cell is still hidden. */
void        DC_ObserveZones(const dc_zones_t *zones, dc_influence_t *intel, dc_army_t *army, int owner, mobj_t *const *units, int count) {
    const uint32_t slot_bit         = UINT32_C(1) << 31;
    const mobj_t   eye              = {.owner = owner, .team = owner};
    uint32_t       seen             = level.sight.allies[owner];
    int            kept             = 0;
    bool           own[MAX_OBJECTS] = {0};
    for (int i = 0; i < army->sightings; ++i) {
        dc_contact_t c = army->contacts[i];
        if (!L_Contains(&level, c.x, c.y) || !level.sight.cells || (level.sight.cells[L_Index(&level, c.x, c.y)] & seen) || (level.peace[owner] & (DC_PLAYER_SIGHT >> c.team))) {
            continue;
        }
        army->contacts[kept++] = c;
    }
    memset(army->contacts + kept, 0, (army->sightings - kept) * sizeof(*army->contacts));
    army->sightings = kept;
    for (int i = 0; i < count; ++i) {
        const mobj_t *u = units[i];
        // EXP 0x477bd9 counts a visible rotting slot until it is released.
        // The acquisition path independently requires a live occupant.
        if (u->remove || u->team >= DC_PLAYER_COUNT || u->native_type_id >= DC_TYPE_COUNCIL_COUNT || (u->traits & (MF_MISSILE | MF_NOBLOCKMAP)) || (u->hp > 0 && P_MobjIsHidden(u)) || DC_IsEffect(u)) {
            continue;
        }
        int type = u->native_type_id;
        if (u->team != owner && !P_VisibleTo(&eye, u)) {
            continue;
        }
        // EXP ai_compute_zones 0x477bd9 records the visible position.
        // The reserved step may already be outside this observer's sight.
        ivec2_t cell = fixed2_cell(fixed3_xy(u->core.position));
        if (!L_Contains(&level, cell.x, cell.y)) {
            continue;
        }
        unsigned slot = DC_DynamicSlot(u) ? u->special.slot : 0;
        if (u->team == owner || (level.peace[owner] & (DC_PLAYER_SIGHT >> u->team))) {
            // ai_compute_zones observes a reused slot before checking
            // diplomacy. A visible ally replaces a former enemy too.
            if (slot < MAX_OBJECTS) {
                own[slot] = true;
            }
            if (u->team == owner) {
                observe(&intel[DC_ZoneAt(zones, &level, cell)], type, owner, owner);
            }
            continue;
        }
        uint32_t key = slot ? slot_bit | slot : u->id;
        int      j   = 0;
        while (j < kept && army->contacts[j].id != key && army->contacts[j].id != u->id) {
            ++j;
        }
        if (j == kept) {
            if (army->sightings == MAX_OBJECTS) {
                continue;
            }
            j = army->sightings++;
        }
        army->contacts[j] = (dc_contact_t){key, cell.x, cell.y, type, u->team};
    }
    kept = 0;
    for (int i = 0; i < army->sightings; ++i) {
        const dc_contact_t *c    = &army->contacts[i];
        ivec2_t             cell = {c->x, c->y};
        unsigned            slot = c->id ^ slot_bit;
        if (slot < MAX_OBJECTS && own[slot]) {
            continue;
        }
        army->contacts[kept++] = *c;
        observe(&intel[DC_ZoneAt(zones, &level, cell)], c->type, c->team, owner);
    }
    memset(army->contacts + kept, 0, (army->sightings - kept) * sizeof(*army->contacts));
    army->sightings = kept;
}
