#include "dc_local.h"
#include "info.h"

/* EXP 0x468d78 runs capture, defense, two attack groups, then reconnaissance.
 * Transient pointers are reconstructed on each owner turn, never archived. */
typedef struct {
    AiContext        *ai;
    level_t          *map;
    const dc_zones_t *zones;
    dc_army_t        *army;
    dc_routes_t      *routes;
    int               owner;
    mobj_t           *units[DC_MAX_TROOPS];
    dc_influence_t    intel[DC_ZONES];
    int               roster[DC_TASKS][DC_AI_CLASSES];
    int               roster_only[DC_AI_CLASSES];
    int               counts[DC_ATTACK_GROUPS + DC_GUARD_GROUPS][DC_AI_CLASSES];
    int               sizes[DC_ATTACK_GROUPS + DC_GUARD_GROUPS];
} Turn;

enum {
    ASSAULT_SHARE = 192,
    SHARE_SCALE   = 256,
    DEFENSE_START = DC_ATTACK_GROUPS,
    SCOUT_RATIO   = 4,
    FRONTIER      = 3,
    STOP_LIMIT    = 60,
    DEPLOY_DELAY  = 3,
    CAPTURE_LIMIT = 11,
    MEDIC_SLOT    = 7,
    OTHER_SLOT    = 8,
};

static int      classify(const mobj_t *unit)                                                            {
    unsigned type = unit->native_type_id;
    if (type == DC_TYPE_FIRESTORM_TOWER || type == DC_TYPE_XENOWORT_TOWER) {
        return DC_TYPE_FIRESTORM;
    }
    if (!DC_ExtractorFolding(unit) && (type == DC_TYPE_EXPLOITER_DEPLOYED || type == DC_TYPE_BROZAAR_DEPLOYED)) {
        return OTHER_SLOT;
    }
    if ((unit->traits & (MF_HARVESTER | MF_MOBILE)) == (MF_HARVESTER | MF_MOBILE)) {
        return DC_TYPE_EXPLOITER;
    }
    if (type < DC_TYPE_EXO_CENTER) {
        return type % DC_TYPE_GRAY;
    }
    if (type == DC_TYPE_MEDI_CRAFT || type == DC_TYPE_ZISP) {
        return MEDIC_SLOT;
    }
    return OTHER_SLOT;
}

static int      choose(const Turn *t, int task, int slot)                                               {
    int first   = task == DC_ATTACK ? 0 : DEFENSE_START;
    int end     = task == DC_ATTACK ? DC_ATTACK_GROUPS : DEFENSE_START + DC_GUARD_GROUPS;
    int best    = first;
    int minimum = INT_MAX;
    for (int i = first; i < end; ++i) {
        int n = i - first;
        if (task == DC_DEFEND && !t->army->defense[n].destination) {
            continue;
        }
        // attack_choose_minor 0x47ad3b and defend_choose_minor 0x47b618
        int factor = task == DC_DEFEND ? (n ? 2 : 1) : (n + 1) * (t->army->attack[n].status == DC_REGROUP ? 1 : 4);
        int score  = t->counts[i][slot] * factor;
        if (score < minimum || (score == minimum && t->sizes[i] < t->sizes[best])) {
            best    = i;
            minimum = score;
        }
    }
    return best - first;
}

static void     account(Turn *t, const dc_member_t *m, const mobj_t *unit)                              {
    ++t->roster[m->task][m->slot];
    // a deployed tower only counts against the purchase goal if it
    // received a slot in this roster. It no longer matches the mobile product.
    if (unit->type_id == MT_MOBILE_TOWER || unit->type_id == MT_XENO_TOWER) {
        ++t->roster_only[m->slot];
    }
    if (m->task == DC_ATTACK || m->task == DC_DEFEND) {
        int group = m->group + (m->task == DC_DEFEND ? DEFENSE_START : 0);
        ++t->counts[group][m->slot];
        ++t->sizes[group];
    }
}

/* EXP ai_allocate_found_resources 0x478a46. Keep assignments through
 * casualties, reinforcements, alliances and changes in thinker order. */
static void     allocate(Turn *t, mobj_t *const *units, int count, bool first)                          {
    dc_army_t *a = t->army;
    int        n = 0;
    for (int i = 0; i < count && n < DC_MAX_TROOPS; ++i) {
        mobj_t *u = units[i];
        // EXP 0x478a46 counts unassigned team objects from the troop
        // pool. Stationary mission objects occupy class eight and
        // break ties between otherwise equally weighted platoons.
        if (u->team != t->owner || u->hp <= 0 || u->waypoints.count || u->capturable || P_MobjIsHidden(u) || !DC_DynamicSlot(u) || u->type_id == MT_VENT) {
            continue;
        }
        int pos = n++;
        while (pos && u->special.slot && t->units[pos - 1]->special.slot > u->special.slot) {
            t->units[pos] = t->units[pos - 1];
            --pos;
        }
        t->units[pos] = u;
    }
    int kept = 0;
    for (int i = 0; i < a->count; ++i) {
        dc_member_t m = a->members[i];
        int         before = kept;
        for (int j = kept; j < n; ++j) {
            mobj_t *u = t->units[j];
            if (u->id != m.id || (classify(u) != m.slot && m.task != DC_CAPTURE) || (m.task == DC_DEFEND && !a->defense[m.group].destination)) {
                continue;
            }
            // keep the unassigned tail in slot order when casualties open a hole
            memmove(t->units + kept + 1, t->units + kept, (size_t)(j - kept) * sizeof(*t->units));
            t->units[kept] = u;
            ivec2_t pos    = fixed2_cell(fixed3_xy(u->core.position));
            if (m.x != pos.x || m.y != pos.y) {
                m.x       = pos.x;
                m.y       = pos.y;
                m.stopped = 0;
            } else if (m.stopped < STOP_LIMIT) {
                ++m.stopped;
            }
            a->members[kept++] = m;
            account(t, &m, u);
            break;
        }
        if (kept == before && !P_MobjById(m.id)) {
            // general_run allocates reinforcements and totals the existing
            // rosters before each task unregisters its casualties.
            ++t->roster[m.task][m.slot];
            ++t->roster_only[m.slot];
        }
    }
    if (kept < a->count) {
        memset(a->members + kept, 0, (a->count - kept) * sizeof(*a->members));
    }
    a->count = kept;
    // 0x478a46 counts the whole batch before 0x478d26 distributes it.
    // 0x478c1f uses the two existing rosters for the infantry alternative.
    int pending[DC_AI_CLASSES]         = {0};
    int quota[DC_TASKS][DC_AI_CLASSES] = {0};
    for (int j = kept; j < n; ++j) {
        mobj_t *unit = t->units[j];
        if (unit->type_id != MT_MOBILE_TOWER && unit->type_id != MT_XENO_TOWER) {
            ++pending[classify(unit)];
        }
    }
    quota[DC_CAPTURE][DC_TYPE_EXPLOITER] = pending[DC_TYPE_EXPLOITER];
    pending[DC_TYPE_EXPLOITER]           = 0;
    if (t->ai->features & AI_FEATURE_ATTACK) {
        int id = DC_PlayerRace(t->owner) == DC_RACE_GRAY ? DC_UI_ORTU : DC_UI_OSPREY;
        if (!pending[DC_TYPE_OSPREY] && !G_ModelProductAvailable(NULL, t->owner, G_ModelProductByUIId(NULL, id))) {
            int scouts = t->roster[DC_SCOUT][DC_TYPE_TROOPER];
            int army   = t->roster[DC_ATTACK][DC_TYPE_TROOPER] + t->roster[DC_DEFEND][DC_TYPE_TROOPER];
            if (scouts * SCOUT_RATIO <= army) {
                quota[DC_SCOUT][DC_TYPE_TROOPER] = pending[DC_TYPE_TROOPER];
                pending[DC_TYPE_TROOPER]         = 0;
            }
        }
        quota[DC_SCOUT][DC_TYPE_OSPREY] = pending[DC_TYPE_OSPREY];
        pending[DC_TYPE_OSPREY]         = 0;
    }
    for (int slot = 0; slot < DC_AI_CLASSES; ++slot) {
        for (int k = 0; k < pending[slot]; ++k) {
            int defense = t->roster[DC_DEFEND][slot] + quota[DC_DEFEND][slot];
            int attack  = t->roster[DC_ATTACK][slot] + quota[DC_ATTACK][slot];
            bool send   = (t->ai->features & AI_FEATURE_ATTACK) && slot != DC_TYPE_FIRESTORM && (SHARE_SCALE - ASSAULT_SHARE) * attack < ASSAULT_SHARE * defense;
            ++quota[send ? DC_ATTACK : DC_DEFEND][slot];
        }
    }
    // the counting pass excludes deployed weapons. The assigning pass
    // includes them. At initialization ai_task_run and general_run each
    // allocate once, so a mobile unit can be left for the next pass.
    int passes = first ? 2 : 1;
    for (int pass = 0; pass < passes; ++pass) {
        int deferred = 0;
        for (int j = a->count; j < n; ++j) {
            mobj_t *unit = t->units[j];
            int     slot = classify(unit);
            int     task = DC_CAPTURE;
            while (task < DC_TASKS && !quota[task][slot]) {
                ++task;
            }
            if (task == DC_TASKS) {
                deferred += (unit->traits & MF_MOBILE) != 0;
                continue;
            }
            --quota[task][slot];
            int     group = task == DC_ATTACK || task == DC_DEFEND ? choose(t, task, slot) : 0;
            ivec2_t cell  = fixed2_cell(fixed3_xy(unit->core.position));
            int     pos   = a->count++;
            if (pos != j) {
                memmove(t->units + pos + 1, t->units + pos, (size_t)(j - pos) * sizeof(*t->units));
                t->units[pos] = unit;
            }
            // army_handle_minor counts the registration turn when
            // the actor still occupies its original square.
            bool stationary = task != DC_SCOUT && !P_HasMoveOrder(unit);
            a->members[pos] = (dc_member_t){.id = unit->id, .task = task, .group = group, .x = cell.x, .y = cell.y, .stopped = stationary, .slot = slot};
            account(t, &a->members[pos], unit);
        }
        if (!deferred) {
            break;
        }
        quota[DC_DEFEND][DC_TYPE_FIRESTORM] = deferred;
    }
}

static fixed2_t center(const dc_zones_t *zones, int zone)                                               {
    return fixed2_cell_center((ivec2_t){zones->x[zone], zones->y[zone]});
}

/* EXP capture_handle 0x47b8bd reserves a zone per worker. Only one
 * waiting worker gets a new destination on a given owner turn. */
static void     capture(Turn *t)                                                                        {
    bool taken[DC_ZONES] = {0};
    int  waiting         = -1;
    for (int i = 0; i < t->army->count; ++i) {
        dc_member_t *m = &t->army->members[i];
        if (m->task != DC_CAPTURE) {
            continue;
        }
        mobj_t *unit = t->units[i];
        if (unit->harvest.phase == HARVEST_PHASE_RETRACTING) {
            continue;
        }
        // EXP 0x47ba43 releases the zone on the eleventh stationary check.
        // An attached extractor is already a different native type.
        if (unit->harvest.phase == HARVEST_PHASE_TO_MINE && m->stopped >= CAPTURE_LIMIT) {
            P_ClearMove(unit);
            unit->movement.order_id = 0;
            unit->harvest.phase     = HARVEST_PHASE_NONE;
            unit->harvest.target    = -1;
            unit->harvest.timer_ms  = 0;
            unit->harvest.base      = NULL;
            m->stopped              = 0;
        }
        if (unit->harvest.phase == HARVEST_PHASE_NONE) {
            // the newest registration heads the native list. The
            // last waiting entry in that scan is our oldest member.
            if (waiting < 0) {
                waiting = i;
            }
            m->order = 0;
        } else if ((unsigned)unit->harvest.target < (unsigned)t->map->resource_vent_count) {
            int zone  = DC_ZoneAt(t->zones, t->map, t->map->resource_vents[unit->harvest.target].cell);
            int home  = t->army->defense[0].destination;
            int start = DC_ZoneAt(t->zones, t->map, fixed2_cell(fixed3_xy(unit->core.position)));
            if (unit->harvest.phase != HARVEST_PHASE_MINING && m->stopped < CAPTURE_LIMIT && DC_RouteThreat(t->zones, t->intel, t->owner, start, zone, NULL) > 0) {
                if (P_MoveUnitTo(t->map, unit, center(t->zones, home))) {
                    unit->harvest.phase  = HARVEST_PHASE_NONE;
                    unit->harvest.target = -1;
                    unit->harvest.base   = NULL;
                    m->order             = 0;
                    continue;
                }
            }
            m->order    = zone;
            taken[zone] = true;
        }
    }
    if (waiting < 0) {
        return;
    }
    mobj_t *worker = t->units[waiting];
    int     best   = -1;
    int     dest   = 0;
    for (int i = 0; i < t->map->resource_vent_count; ++i) {
        const resourcevent_t *vent = &t->map->resource_vents[i];
        // EXP capture_handle only considers an empty ground slot,
        // even when an allied army owns the existing extractor.
        if (!P_VentOpenTo(t->map, vent, worker) || DC_Occupant(vent->cell, false, false) || DC_ExitReserved(vent->cell, false)) {
            continue;
        }
        int zone = DC_ZoneAt(t->zones, t->map, vent->cell);
        if (!zone || taken[zone] || t->zones->distance[t->owner][zone] >= t->zones->distance[t->owner][dest]) {
            continue;
        }
        // capture_handle 0x47bc32 uses the body cell for route danger.
        // the next reserved step may already be in another zone.
        int start = DC_ZoneAt(t->zones, t->map, fixed2_cell(fixed3_xy(worker->core.position)));
        if (DC_RouteThreat(t->zones, t->intel, t->owner, start, zone, NULL) == 0) {
            best = i;
            dest = zone;
        }
    }
    if (best >= 0 && P_HarvestUnitTo(t->map, worker, t->map->resource_vents[best].attachment)) {
        t->army->members[waiting].order = dest;
        ++t->ai->teams[t->owner].stats.harvest_orders;
        P_AiEmit(t->ai, AI_EVENT_HARVEST_ASSIGNED, t->owner, best);
    }
}

/* EXP 0x47b2bb patrols near home on one draw in sixteen, then adds
 * or removes defense groups as the capture roster changes. */
static bool     defend(Turn *t)                                                                         {
    dc_group_t *groups = t->army->defense;
    bool        patrol = !(P_DC_Random() & 15);
    if (patrol) {
        int divisor = 1;
        for (int z = 1; z < DC_ZONES - 1; ++z) {
            if (t->zones->distance[t->owner][z] < 2 && P_DC_Random() % divisor == 0) {
                groups[0].destination = z;
                ++divisor;
            }
        }
    }
    bool protect[DC_ZONES] = {0};
    for (int i = 0; i < t->army->count; ++i) {
        const dc_member_t *m = &t->army->members[i];
        if (m->task == DC_CAPTURE && m->order) {
            protect[m->order] = true;
        }
    }
    for (int i = 1; i < DC_GUARD_GROUPS; ++i) {
        if (!protect[groups[i].destination]) {
            groups[i] = (dc_group_t){0};
        }
        protect[groups[i].destination] = false;
    }
    int free_group = 1;
    for (int z = 1; z < DC_ZONES; ++z) {
        if (!protect[z]) {
            continue;
        }
        while (free_group < DC_GUARD_GROUPS && groups[free_group].destination) {
            ++free_group;
        }
        if (free_group == DC_GUARD_GROUPS) {
            break;
        }
        groups[free_group++] = (dc_group_t){.zone = groups[0].zone, .destination = z};
    }
    return patrol;
}

/* EXP 0x47a3b3. The first highest score wins. No unobserved actor
 * position is consulted by the target or route search. */
static int      target_zone(const Turn *t, int start, int strength, int frontier, const bool *claimed, int index) {
    int      target = 0;
    int      best   = 0;
    uint8_t *plan   = t->routes->next[index];
    uint8_t  path[DC_ZONES];
    memset(plan, 0, DC_ZONES);
    for (int z = 1; z < DC_ZONES; ++z) {
        const dc_influence_t *intel    = &t->intel[z];
        int                   distance = t->zones->distance[t->owner][z];
        if (claimed[z] || (!intel->force && !intel->conflict && !intel->unarmed && !t->zones->links[z])) {
            continue;
        }
        if (distance > frontier && !intel->unarmed) {
            continue;
        }
        // EXP 0x47a423 evaluates the candidate alone. The second
        // call at 0x47a4ca measures the route to that candidate.
        int local  = DC_RouteThreat(t->zones, t->intel, t->owner, z, z, NULL);
        int weight = distance <= frontier && (local || intel->conflict) ? frontier + 1 - distance : 0;
        if (intel->unarmed) {
            weight += frontier / 2;
        }
        if (!weight) {
            continue;
        }
        int threat = DC_RouteThreat(t->zones, t->intel, t->owner, start, z, NULL);
        if (threat < 0) {
            continue;
        }
        bool alternate = strength < (int64_t)(threat ? threat : 1) * t->routes->threshold;
        if (alternate) {
            if (!DC_Detour(t->zones, t->intel, t->owner, start, z, strength, path)) {
                continue;
            }
            threat = DC_RouteThreat(t->zones, t->intel, t->owner, start, z, path);
            if (threat < 0 || strength < threat) {
                continue;
            }
        }
        int score = weight * strength / (threat ? threat : 1);
        if (score > best) {
            target = z;
            best   = score;
            if (alternate) {
                memcpy(plan, path, DC_ZONES);
            } else if (t->routes->threshold) {
                memset(plan, 0, DC_ZONES);
            }
        }
    }
    return target;
}

static void     attack(Turn *t)                                                                         {
    int  frontier          = 0;
    bool claimed[DC_ZONES] = {0};
    int  guards[DC_ZONES]  = {0};
    for (int i = 0; i < DC_GUARD_GROUPS; ++i) {
        unsigned z = t->army->defense[i].destination;
        if (z) {
            int distance = t->zones->distance[t->owner][z];
            if (distance > frontier) {
                frontier = distance;
            }
        }
    }
    frontier += FRONTIER;
    for (int i = 0; i < DC_ATTACK_GROUPS; ++i) {
        dc_group_t *g = &t->army->attack[i];
        if (g->status == DC_ADVANCE) {
            // krusty_attack_think marks an existing order by group
            // index. Only new choices below mark a destination zone.
            claimed[i] = true;
        } else if (g->status == DC_STATION) {
            ++guards[i];
        }
    }
    for (int i = 0; i < DC_ATTACK_GROUPS; ++i) {
        dc_group_t *g                    = &t->army->attack[i];
        int         ready[DC_AI_CLASSES] = {0};
        for (int j = 0; j < t->army->count; ++j) {
            const dc_member_t *unit = &t->army->members[j];
            if (unit->task == DC_ATTACK && unit->group == i && unit->joined) {
                ++ready[unit->slot];
            }
        }
        int strength = DC_ArmyStrength(ready);
        int dest     = g->destination;
        if (g->status == DC_ADVANCE) {
            const uint8_t *next   = t->routes->next[i];
            int            threat = DC_RouteThreat(t->zones, t->intel, t->owner, g->zone, dest, next[g->zone] ? next : NULL);
            // the call at 0x47abbe passes the platoon index to is_conflict.
            // only the subsequent unarmed count uses the destination.
            if (threat < 0 || (!threat && !t->intel[i].conflict && !t->intel[dest].unarmed) || strength * 2 <= threat) {
                g->status = DC_CHOOSE;
            }
            continue;
        }
        int target = strength ? target_zone(t, g->zone, strength, frontier, claimed, i) : 0;
        if (target) {
            claimed[target] = true;
            g->status       = DC_ADVANCE;
            g->destination  = target;
            ++t->ai->teams[t->owner].stats.waves;
            t->ai->teams[t->owner].stats.wave_units += t->sizes[i];
            P_AiEmit(t->ai, AI_EVENT_WAVE_LAUNCHED, t->owner, t->sizes[i]);
        } else if (g->status == DC_CHOOSE) {
            int distance = INT_MAX;
            int minimum  = INT_MAX;
            for (int j = 0; j < DC_GUARD_GROUPS; ++j) {
                unsigned z = t->army->defense[j].destination;
                // find_good_station 0x479fbe measures from the candidate
                // to the platoon. Reverse PTH routes can be longer.
                int      d = DC_ZoneDistance(t->zones, z, g->zone);
                if (d < UINT8_MAX && (guards[z] < minimum || (guards[z] == minimum && (d < distance || (d == distance && z < g->destination))))) {
                    minimum        = guards[z];
                    distance       = d;
                    g->destination = z;
                }
            }
            ++guards[g->destination];
            g->status = DC_STATION;
        }
    }
}

/* EXP 0x4867cd lets late arrivals catch up while joined troops wait
 * for each other. Stragglers eventually stop holding up the column. */
static void     march(Turn *t, int task, int index, dc_group_t *group, bool patrol)                     {
    if (!group->destination || !group->zone) {
        return;
    }
    bool deploying[DC_MAX_TROOPS] = {0};
    bool wait                     = false;
    for (int i = 0; i < t->army->count; ++i) {
        dc_member_t *m = &t->army->members[i];
        if (m->task != task || m->group != index) {
            continue;
        }
        mobj_t *unit     = t->units[i];
        ivec2_t cell     = fixed2_cell(fixed3_xy(unit->core.position));
        int     zone     = DC_ZoneAt(t->zones, t->map, cell);
        int     distance = DC_ZoneDistance(t->zones, zone, group->zone);
        if ((unit->native_type_id == DC_TYPE_FIRESTORM || unit->native_type_id == DC_TYPE_XENOWORT) && distance < 3 && m->stopped > DEPLOY_DELAY) {
            // army_handle_minor issues the order even when the city
            // exclusion radius will reject it on the next object pass
            deploying[i] = true;
            m->stopped   = 0;
            if (!P_Deploy(unit)) {
                unit->special.guard_wait = 0;
            }
            continue;
        }
        if (distance < 4 && !patrol) {
            m->joined = 1;
        } else if (m->joined && m->stopped < STOP_LIMIT) {
            wait = true;
        }
    }
    if (!wait && group->zone != group->destination) {
        int next = task == DC_ATTACK && group->status == DC_ADVANCE ? t->routes->next[index][group->zone] : 0;
        if (!next) {
            next = t->zones->file.bytes[group->zone * DC_ZONES + group->destination];
        }
        if (next && next != group->zone) {
            group->zone = next;
        }
    }
    int rallied = 0;
    for (int i = 0; i < t->army->count; ++i) {
        dc_member_t *m = &t->army->members[i];
        if (m->task != task || m->group != index) {
            continue;
        }
        mobj_t *unit = t->units[i];
        ivec2_t cell = fixed2_cell(fixed3_xy(unit->core.position));
        int     zone = DC_ZoneAt(t->zones, t->map, cell);
        if (task == DC_DEFEND && (t->intel[zone].conflict || (unit->attack.target && P_CanTarget(unit, unit->attack.target)))) {
            ++rallied;
        }
        if (deploying[i] || unit->waypoints.count) {
            continue;
        }
        // at 60 stationary checks the group may advance without
        // the straggler. An unchanged zone never issues a new order.
        if (m->order == group->zone || (wait && !patrol && DC_ZoneDistance(t->zones, zone, group->zone) < 4)) {
            continue;
        }
        if (!(unit->traits & MF_MOBILE) || unit->harvest.phase == HARVEST_PHASE_MINING) {
            // a stationary member accepts the destination but resumes
            // guarding in place when the order reaches its slot
            unit->movement.goal        = center(t->zones, group->zone);
            unit->special.guard_wait   = 0;
            unit->special.guard_checks = 0;
            m->order                   = group->zone;
        } else if (P_MoveUnitTo(t->map, unit, center(t->zones, group->zone))) {
            // EXP 0x486b00 and 0x486b22 use move-only to rejoin a waiting group.
            unit->move_only = wait && m->joined;
            m->order        = group->zone;
        }
    }
    if (rallied) {
        ++t->ai->teams[t->owner].stats.defense_rallies;
        P_AiEmit(t->ai, AI_EVENT_DEFENSE_RALLY, t->owner, rallied);
    }
}

/* the scout's order holds EXP ai_status (+0xcc). The same byte used by
 * marching troops to mark a join records a hit (+0xc9) until the next turn. */
void            G_UnitDamaged(mobj_t *unit, const mobj_t *source, int old_hp)                            {
    if (!source || unit->owner >= DC_PLAYER_COUNT || unit->hp >= old_hp || unit->hp <= 0) {
        return;
    }
    dc_army_t *army = DC_Army(&level, unit->owner);
    if (!army) {
        return;
    }
    for (int i = 0; i < army->count; ++i) {
        dc_member_t *m = &army->members[i];
        if (m->id == unit->id && m->task == DC_SCOUT && m->order == DC_BOMBING && !m->joined) {
            m->joined = 1;
            DC_ArmyChanged(&level, unit->owner);
            break;
        }
    }
}

static bool     unsafe_for_scout(const Turn *t, int zone, bool aircraft)                                 {
    const dc_influence_t *area = &t->intel[zone];
    return aircraft ? area->flying && area->flying_team != t->owner : area->air && area->air_team != t->owner;
}

static void     scout(Turn *t)                                                                          {
    enum { DRAW_COUNT = 256, VENT_DRAW = 4, BORDER = 5, RETARGET_MASK = 63, OFFSET_MASK = 15, OFFSET_ORIGIN = 8 };
    // scout_handle 0x47c0fe walks the list from its most recent
    // registration. This determines who receives each random waypoint.
    for (int i = t->army->count - 1; i >= 0; --i) {
        dc_member_t *m = &t->army->members[i];
        mobj_t      *u = t->units[i];
        if (m->task != DC_SCOUT) {
            continue;
        }
        if (m->order == DC_BOMBING) {
            bool leave = !(P_DC_Random() & RETARGET_MASK) || m->joined;
            m->joined = 0;
            if (!leave) {
                continue;
            }
        } else if (u->special.guard_order == DC_GUARD_ARRIVING || (P_HasMoveOrder(u) && u->special.guard_order != DC_GUARD_APPROACH && m->order && (!u->special.remaining || fixed2_equal(DC_ActiveGoal(u), u->movement.goal)))) {
            continue;
        } else if (m->order == DC_BOMB_RUN) {
            m->order = DC_BOMBING;
            continue;
        }
        ivec2_t goal = {-1, -1};
        int     mode = DC_SEARCH;
        if (!(P_DC_Random() & 1)) {
            int best = 0;
            for (int z = 1; z < DC_ZONES; ++z) {
                const dc_influence_t *intel = &t->intel[z];
                int value = (intel->team == t->owner ? 0 : intel->force) - (intel->flying_team == t->owner ? 0 : intel->flying) + !!intel->unarmed;
                if (value <= best || unsafe_for_scout(t, z, false)) {
                    continue;
                }
                bool unsafe = false;
                for (int j = 0; j < t->zones->links[z] && !unsafe; ++j) {
                    int n = t->zones->neighbors[z][j];
                    unsafe = unsafe_for_scout(t, n, false);
                    for (int k = 0; k < t->zones->links[n] && !unsafe; ++k) {
                        unsafe = unsafe_for_scout(t, t->zones->neighbors[n][k], false);
                    }
                }
                if (!unsafe) {
                    goal = (ivec2_t){t->zones->x[z], t->zones->y[z]};
                    mode = DC_BOMB_RUN;
                    best = value;
                }
            }
        }
        if (goal.x < 0 && !(P_DC_Random() % VENT_DRAW)) {
            unsigned samples = 0;
            for (int j = 0; j < t->map->resource_vent_count; ++j) {
                const resourcevent_t *vent = &t->map->resource_vents[j];
                if (P_DC_Random() % DRAW_COUNT < DRAW_COUNT / ++samples) {
                    goal = vent->cell;
                }
            }
        }
        int height = t->map->height > BORDER ? t->map->height - BORDER : t->map->height;
        if (mode == DC_SEARCH) {
            /* 0x47c98d tries nearby cells if enemy aircraft cover a
             * candidate. Bound retries to one cycle of the native table. */
            for (int j = 0; j < DRAW_COUNT / 2; ++j) {
                if (goal.x < 0) {
                    goal.x = P_DC_Random() % t->map->width;
                    goal.y = P_DC_Random() % height;
                }
                int z = t->zones->file.bytes[DC_ROUTE_BYTES + L_Index(t->map, goal.x, goal.y)];
                if (!z) {
                    goal.x = -1;
                    continue;
                }
                bool unsafe = unsafe_for_scout(t, z, true);
                for (int k = 0; k < t->zones->links[z] && !unsafe; ++k) {
                    unsafe = unsafe_for_scout(t, t->zones->neighbors[z][k], true);
                }
                if (!unsafe) {
                    break;
                }
                goal.x += (int)(P_DC_Random() & OFFSET_MASK) - OFFSET_ORIGIN;
                goal.y += (int)(P_DC_Random() & OFFSET_MASK) - OFFSET_ORIGIN;
                goal.x = goal.x < 0 ? 0 : goal.x >= t->map->width  ? t->map->width  - 1 : goal.x;
                goal.y = goal.y < 0 ? 0 : goal.y >= t->map->height ? t->map->height - 1 : goal.y;
            }
        }
        if (goal.x >= 0 && P_MoveUnitTo(t->map, u, fixed2_cell_center(goal))) {
            u->move_only = m->slot == DC_TYPE_OSPREY;
            if (u->move_only) {
                u->attack.target = NULL;
            }
            m->order = mode;
            ++t->ai->teams[t->owner].stats.scouts;
            P_AiEmit(t->ai, AI_EVENT_SCOUT, t->owner, u->id);
        }
    }
}

void            DC_KrustyTurn(AiContext *ctx, level_t *map, int owner, mobj_t *const *units, int count) {
    Turn t = {.ai = ctx, .map = map, .zones = DC_Zones(map), .army = DC_Army(map, owner), .routes = DC_Routes(map, owner), .owner = owner};
    if (!t.zones || !t.army) {
        if (ctx->features & AI_FEATURE_PRODUCTION) {
            DC_KrustyPurchase(ctx, map, owner, t.roster_only);
        }
        return;
    }
    bool first = !t.army->defense[0].zone;
    if (first) {
        int home = 1;
        while (home < DC_ZONES && t.zones->distance[owner][home] > 2) {
            ++home;
        }
        if (home == DC_ZONES) {
            return;
        }
        t.army->defense[0] = (dc_group_t){.zone = home, .destination = home};
        for (int i = 0; i < DC_ATTACK_GROUPS; ++i) {
            t.army->attack[i] = (dc_group_t){.zone = home, .destination = home, .status = DC_CHOOSE};
        }
    }
    DC_ObserveZones(t.zones, t.intel, t.army, owner, units, count);
    allocate(&t, units, count, first);
    if (ctx->features & AI_FEATURE_PRODUCTION) {
        DC_KrustyPurchase(ctx, map, owner, t.roster_only);
    }
    if (ctx->features & AI_FEATURE_ECONOMY) {
        capture(&t);
    }
    if (ctx->features & AI_FEATURE_DEFENSE) {
        bool patrol = defend(&t);
        for (int i = 0; i < DC_GUARD_GROUPS; ++i) {
            march(&t, DC_DEFEND, i, &t.army->defense[i], patrol && !i);
        }
    }
    if (ctx->features & AI_FEATURE_ATTACK) {
        attack(&t);
        for (int i = 0; i < DC_ATTACK_GROUPS; ++i) {
            march(&t, DC_ATTACK, i, &t.army->attack[i], false);
        }
        scout(&t);
    }
    DC_ArmyChanged(map, owner);
}
