#define _POSIX_C_SOURCE 200809L
#include "t_local.h"
#include "starcraft.h"
#include "sc_local.h"
#include "sc_fixture.h"
#include <stdlib.h>
#include <SDL.h>
#include <unistd.h>

#define CHECK(c) RTS_CHECK(c, "StarCraft initial states", #c)

static char initial_map[128];
static void cleanup_initial_map(void) { if (initial_map[0]) remove(initial_map); }

static mobj_t *spawn(int type) {
    mobj_t *mo = P_SpawnMobj((fixed3_t){FIXED_FROM_INT(8), FIXED_FROM_INT(8), 0}, (uint16_t)type);
    if (mo) {
        mo->owner = mo->team = 0;
        mo->allegiance = ALLEGIANCE_PLAYER;
    }
    return mo;
}

static void put_u16(uint8_t *p, unsigned value) { p[0] = value; p[1] = value >> 8; }
static void put_u32(uint8_t *p, unsigned value) { put_u16(p, value); put_u16(p + 2, value >> 16); }
static int append_chunk(FILE *file, const char *tag, const void *data, size_t size) {
    uint8_t header[8]; memcpy(header, tag, 4); put_u32(header + 4, (unsigned)size);
    return fwrite(header, 1, sizeof(header), file) != sizeof(header) ||
           fwrite(data, 1, size, file) != size;
}

static int write_unit_map(const char *path) {
    FILE *file = fopen(path, "wb");
    if (!file) return 1;
    uint8_t header[8], dim[4], era[2] = {0}, owners[12] = {6, 5},
        terrain[32 * 32 * 2] = {0}, units[3 * 36] = {0};
    put_u16(dim, 32); put_u16(dim + 2, 32);
    const struct { const char *tag; const void *data; size_t size; } chunks[] = {
        {"DIM ", dim, sizeof(dim)}, {"ERA ", era, sizeof(era)},
        {"MTXM", terrain, sizeof(terrain)}, {"OWNR", owners, sizeof(owners)},
    };
    int failed = 0;
    for (size_t i = 0; i < sizeof(chunks) / sizeof(*chunks); i++) {
        memcpy(header, chunks[i].tag, 4); put_u32(header + 4, (unsigned)chunks[i].size);
        failed |= fwrite(header, 1, sizeof(header), file) != sizeof(header);
        failed |= fwrite(chunks[i].data, 1, chunks[i].size, file) != chunks[i].size;
    }
    uint8_t *ghost = units, *ling = units + 36, *wraith = units + 72;
    put_u16(ghost + 4, 160); put_u16(ghost + 6, 160); put_u16(ghost + 8, MT_GHOST - 1);
    put_u16(ghost + 12, 1); put_u16(ghost + 26, 1);
    put_u16(ling + 4, 256); put_u16(ling + 6, 160); put_u16(ling + 8, MT_ZERGLING - 1);
    put_u16(ling + 12, 2); put_u16(ling + 26, 2);
    put_u16(wraith + 4, 352); put_u16(wraith + 6, 224); put_u16(wraith + 8, MT_WRAITH - 1);
    put_u16(wraith + 12, 1); put_u16(wraith + 26, 1);
    failed |= append_chunk(file, "UNIT", units, sizeof(units));
    uint8_t trigger[2400] = {0}, property[20] = {0};
    trigger[15] = 22; trigger[2372 + 17] = 1;
    uint8_t *action = trigger + 320;
    put_u32(action + 16, 1); put_u32(action + 20, 1); put_u16(action + 24, MT_DEFILER - 1);
    action[26] = 11; action[27] = 1; action[28] = 28;
    put_u16(property, 2); put_u16(property + 14, 2);
    failed |= append_chunk(file, "TRIG", trigger, sizeof(trigger));
    failed |= append_chunk(file, "UPRP", property, sizeof(property));
    failed |= ferror(file);
    failed |= fclose(file) != 0;
    return failed;
}

int main(void) {
    CHECK(SDL_Init(SDL_INIT_TIMER) == 0);
    G_InitGame();
    P_InitThinkers();
    consoleplayer = 0;
    level.width = level.height = 32;
    level.blocked = calloc(32 * 32, 1);
    level.cell_solid = calloc(32 * 32, 1);
    level.mission = calloc(1, sizeof(sc_mission_t));
    CHECK(level.blocked && level.cell_solid && level.mission && P_InitSight());

    /* PyMS CHK UNIT and UPRP share valid-ability/state bits 0 and 1. */
    mobj_t *ghost = spawn(MT_GHOST);
    CHECK(ghost && !(ghost->traits & MF_CLOAKED));
    sc_initial_ability_state(ghost, 1, 1);
    CHECK((ghost->traits & MF_CLOAKED) && (ghost->sc.flags & SC_STARTED));
    CHECK(sc_energy(ghost) == 50);

    mobj_t *ling = spawn(MT_ZERGLING);
    CHECK(ling && (ling->traits & MF_MOBILE) && (ling->traits & MF_ATTACK));
    sc_initial_ability_state(ling, 2, 2);
    CHECK((ling->sc.flags & SC_BURROWED) && (ling->traits & MF_CLOAKED));
    CHECK(!(ling->traits & (MF_MOBILE | MF_ATTACK)) && ling->sc.order.kind == SC_ORDER_NONE);

    mobj_t *defiler = spawn(MT_DEFILER);
    CHECK(defiler);
    sc_initial_ability_state(defiler, 2, 2);
    for (int frame = 0; frame < 24; frame++) P_Ticker();
    CHECK((defiler->sc.flags & SC_BURROWED) && (defiler->traits & MF_CLOAKED));
    CHECK(sc_energy(defiler) >= 50); /* Passive burrow concealment does not drain. */

    mobj_t *marine = spawn(MT_MARINE);
    CHECK(marine);
    sc_initial_ability_state(marine, 3, 0); /* Ability allowed, state not active. */
    CHECK(!(marine->traits & MF_CLOAKED) && !(marine->sc.flags & SC_BURROWED));
    sc_initial_ability_state(marine, 0, 3); /* State without valid ability. */
    CHECK(!(marine->traits & MF_CLOAKED) && !(marine->sc.flags & SC_BURROWED));

    /* Retail CanUseTech (0x4019f0) gates Cloak, Decloak, Burrow and Unburrow alike:
     * research or hero, so CHK-granted states stay stuck without research. */
    CHECK(!sc_cast(ghost, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0})); /* Decloak refused. */
    CHECK(ghost->traits & MF_CLOAKED);
    CHECK(!sc_cast(ling, SC_TECH_BURROWING, NULL, (fixed2_t){0})); /* Unburrow refused. */
    CHECK(ling->sc.flags & SC_BURROWED);
    level.upgrades[SC_UPGRADES + SC_TECH_PERSONNEL_CLOAKING][0].weapon = 1;
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][0].weapon = 1;
    ghost->sc.timers[SC_TIMER_LOCKDOWN] = 100;
    CHECK(!sc_cast(ghost, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0})); /* Disabled. */
    ghost->sc.timers[SC_TIMER_LOCKDOWN] = 0;
    CHECK(sc_cast(ghost, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0}) && !(ghost->traits & MF_CLOAKED));
    ghost->sc.energy = 24 << 8; /* Cloak costs 25: one short fails, exactly 25 passes. */
    CHECK(!sc_cast(ghost, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0}) && !(ghost->traits & MF_CLOAKED));
    ghost->sc.energy = 25 << 8;
    CHECK(sc_cast(ghost, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0}) && (ghost->traits & MF_CLOAKED));
    CHECK(sc_cast(ghost, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0}) && !(ghost->traits & MF_CLOAKED)); /* Decloak is free. */
    CHECK(sc_cast(ling, SC_TECH_BURROWING, NULL, (fixed2_t){0}) && ling->sc.order.kind == SC_ORDER_UNBURROW);
    for (int i = 0; i < 2 && ling->sc.order.kind == SC_ORDER_UNBURROW; ++i) P_Ticker();
    CHECK(ling->sc.order.kind == SC_ORDER_NONE && !(ling->sc.flags & SC_BURROWED) && (ling->traits & MF_MOBILE));
    CHECK(sc_cast(ling, SC_TECH_BURROWING, NULL, (fixed2_t){0}) && ling->sc.order.kind == SC_ORDER_BURROW);
    for (int i = 0; i < 2 && ling->sc.order.kind == SC_ORDER_BURROW; ++i) P_Ticker();
    CHECK(ling->sc.order.kind == SC_ORDER_NONE && (ling->sc.flags & SC_BURROWED));
    level.upgrades[SC_UPGRADES + SC_TECH_PERSONNEL_CLOAKING][0].weapon = 0;
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][0].weapon = 0;
    mobj_t *hero = spawn(MT_SARAH_KERRIGAN);
    CHECK(hero);
    sc_initial_ability_state(hero, 1, 1);
    CHECK(sc_cast(hero, SC_TECH_PERSONNEL_CLOAKING, NULL, (fixed2_t){0}) && !(hero->traits & MF_CLOAKED)); /* Heroes need no research. */

    /* Exercise the retail UNIT parser and loaded Burrow iscript, not just the helper. */
    P_FreeThinkers(); P_InitThinkers(); P_FreeLevel(&level);
    char map_template[] = "/tmp/open-rts-sc-initial-XXXXXX";
    int map_fd = mkstemp(map_template);
    CHECK(map_fd >= 0);
    snprintf(initial_map, sizeof(initial_map), "%s", map_template);
    if (atexit(cleanup_initial_map) != 0) {
        remove(initial_map);
        initial_map[0] = 0;
        return rts_fail("StarCraft initial states", "register fixture cleanup");
    }
    CHECK(close(map_fd) == 0);
    const char *map = initial_map;
    CHECK(!write_unit_map(map));
    CHECK(G_DoLoadLevel(map, &level) && G_LoadLevelData("data/STARCRAFT", &level) &&
          sc_iscript_load("data/STARCRAFT") && P_InitSight());
    CHECK(P_LoadThings(level.map_path) == 3);
    mobj_t *placed_ghost = NULL, *placed_ling = NULL, *placed_wraith = NULL;
    mobjlist_t placed = P_ListMobjs();
    for (int i = 0; i < placed.count; i++) {
        if (placed.items[i]->type_id == MT_GHOST) placed_ghost = placed.items[i];
        if (placed.items[i]->type_id == MT_ZERGLING) placed_ling = placed.items[i];
        if (placed.items[i]->type_id == MT_WRAITH) placed_wraith = placed.items[i];
    }
    CHECK(sc_fixture_load_states("data/STARCRAFT"));
    CHECK(placed_ghost && placed_ling && placed_wraith && (placed_ghost->traits & MF_CLOAKED));
    CHECK((placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == 50);
    CHECK((placed_ling->sc.flags & SC_BURROWED) && (placed_ling->traits & MF_CLOAKED));
    int ling_head = sc_burrow_states[MT_ZERGLING - 1][0];
    int ling_final = sc_burrow_final_states[MT_ZERGLING - 1];
    CHECK(ling_head && ling_final && ling_head != ling_final);
    CHECK(placed_ling->core.state_id == ling_final && placed_ling->core.state_id != ling_head);
    P_FreeMobjList(&placed);
    for (int frame = 0; frame < 24; frame++) P_Ticker();
    CHECK((placed_ling->sc.flags & SC_BURROWED) && (placed_ling->traits & MF_CLOAKED));
    CHECK(sc_energy(placed_ghost) <= 50 && (placed_ghost->traits & MF_CLOAKED));
    hudtext_t hud = {0}; mobjlist_t all = P_ListMobjs(); int count = all.count;
    G_MissionTicker(&level, all.items, &count, &hud, RTS_TICK_MS); P_FreeMobjList(&all);
    all = P_ListMobjs(); mobj_t *trigger_defiler = NULL;
    for (int i = 0; i < all.count; i++)
        if (all.items[i]->type_id == MT_DEFILER) trigger_defiler = all.items[i];
    CHECK(trigger_defiler && (trigger_defiler->sc.flags & SC_BURROWED));
    CHECK(!(trigger_defiler->traits & (MF_MOBILE | MF_ATTACK)) && (trigger_defiler->traits & MF_CLOAKED));
    int defiler_head = sc_burrow_states[MT_DEFILER - 1][0];
    int defiler_final = sc_burrow_final_states[MT_DEFILER - 1];
    CHECK(defiler_head && defiler_final && defiler_head != defiler_final);
    CHECK(trigger_defiler->core.state_id == defiler_final && trigger_defiler->core.state_id != defiler_head);
    P_FreeMobjList(&all);
    uint32_t ling_id = placed_ling->id, ghost_id = placed_ghost->id;
    uint32_t wraith_id = placed_wraith->id, defiler_id = trigger_defiler->id;
    uint8_t defiler_owner = trigger_defiler->owner;
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][defiler_owner].weapon = 0;
    int wraith_energy = sc_energy(placed_wraith), defiler_energy = sc_energy(trigger_defiler);
    void *saved = NULL; size_t saved_size = 0;
    app_t app = {0}; AiContext ai = {0};
    CHECK(G_SaveGameBlob(&saved, &saved_size, "initial-states", &app, &ai, &hud));
    placed_ling->sc.flags &= ~SC_BURROWED;
    placed_ling->traits |= MF_MOBILE | MF_ATTACK;
    placed_ling->traits &= ~MF_CLOAKED;
    placed_wraith->traits &= ~MF_CLOAKED;
    trigger_defiler->sc.flags &= ~SC_BURROWED;
    trigger_defiler->traits |= MF_MOBILE | MF_ATTACK;
    trigger_defiler->traits &= ~MF_CLOAKED;
    CHECK(G_LoadGameBlob(saved, saved_size, &app, &ai, &hud));
    free(saved);
    placed_ling = P_MobjById(ling_id);
    placed_wraith = P_MobjById(wraith_id);
    trigger_defiler = P_MobjById(defiler_id);
    CHECK(placed_ling && (placed_ling->sc.flags & SC_BURROWED));
    CHECK(!(placed_ling->traits & (MF_MOBILE | MF_ATTACK)) && (placed_ling->traits & MF_CLOAKED));
    CHECK(placed_wraith && (placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == wraith_energy);
    CHECK(trigger_defiler && trigger_defiler->owner == defiler_owner &&
          (trigger_defiler->sc.flags & SC_BURROWED) &&
          !(trigger_defiler->traits & (MF_MOBILE | MF_ATTACK)) && (trigger_defiler->traits & MF_CLOAKED) &&
          sc_energy(trigger_defiler) == defiler_energy);
    /* Replay both manual commands on CHK units after the save round trip. */
    placed_ghost = P_MobjById(ghost_id);
    CHECK(placed_ghost && (placed_ghost->traits & MF_CLOAKED));
    ticcmd_t cloak = {.order = TC_SPELL, .product = SC_TECH_PERSONNEL_CLOAKING,
                      .count = 1, .units = {ghost_id}};
    ticcmd_t burrow = {.order = TC_SPELL, .product = SC_TECH_BURROWING,
                       .count = 1, .units = {ling_id}};
    ticcmd_t wraith_cloak = {.order = TC_SPELL, .product = SC_TECH_CLOAKING_FIELD,
                             .count = 1, .units = {wraith_id}};
    ticcmd_t defiler_burrow = {.order = TC_SPELL, .product = SC_TECH_BURROWING,
                               .count = 1, .units = {defiler_id}};
    level.upgrades[SC_UPGRADES + SC_TECH_PERSONNEL_CLOAKING][0].weapon = 0;
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][0].weapon = 0;
    G_RunTiccmd(0, &cloak);
    G_RunTiccmd(0, &burrow);
    G_RunTiccmd(0, &wraith_cloak);
    G_RunTiccmd(defiler_owner, &defiler_burrow);
    CHECK((placed_ghost->traits & MF_CLOAKED) && (placed_ling->sc.flags & SC_BURROWED));
    CHECK((placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == wraith_energy);
    CHECK((trigger_defiler->sc.flags & SC_BURROWED) && sc_energy(trigger_defiler) == defiler_energy);
    level.upgrades[SC_UPGRADES + SC_TECH_PERSONNEL_CLOAKING][0].weapon = 1;
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][0].weapon = 1;
    G_RunTiccmd(0, &cloak);
    /* Seed these two waitrand 1..5 rolls locally, independent of how many
     * unrelated units looked for targets during the map setup. */
    ((sc_mission_t *)level.mission)->rng = 80;
    G_RunTiccmd(0, &burrow);
    CHECK(!(placed_ghost->traits & MF_CLOAKED));
    CHECK((placed_ling->sc.flags & SC_BURROWED) && placed_ling->sc.order.kind == SC_ORDER_UNBURROW);
    G_RunTiccmd(0, &wraith_cloak);
    CHECK((placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == wraith_energy);
    CHECK(placed_wraith->traits & MF_MOBILE);
    CHECK(level.upgrades[SC_UPGRADES + SC_TECH_CLOAKING_FIELD][0].weapon == 0);
    level.upgrades[SC_UPGRADES + SC_TECH_CLOAKING_FIELD][0].weapon = 1;
    G_RunTiccmd(0, &wraith_cloak);
    CHECK(!(placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == wraith_energy);
    level.upgrades[SC_UPGRADES + SC_TECH_CLOAKING_FIELD][0].weapon = 0;
    G_RunTiccmd(0, &wraith_cloak);
    CHECK(!(placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == wraith_energy);
    level.upgrades[SC_UPGRADES + SC_TECH_CLOAKING_FIELD][0].weapon = 1;
    G_RunTiccmd(0, &wraith_cloak);
    CHECK((placed_wraith->traits & MF_CLOAKED) && sc_energy(placed_wraith) == wraith_energy - 25);
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][defiler_owner].weapon = 1;
    G_RunTiccmd(defiler_owner, &defiler_burrow);
    CHECK((trigger_defiler->sc.flags & SC_BURROWED) &&
          trigger_defiler->sc.order.kind == SC_ORDER_UNBURROW && sc_energy(trigger_defiler) == defiler_energy);
    CHECK(placed_ling->sc.script.wait == 1 && trigger_defiler->sc.script.wait == 0 &&
          ((sc_mission_t *)level.mission)->rng == UINT32_C(3186981894));
    uint16_t defiler_unburrow_pc = trigger_defiler->sc.script.pc;
    G_RunTiccmd(defiler_owner, &defiler_burrow);
    CHECK((trigger_defiler->sc.flags & SC_BURROWED) &&
          trigger_defiler->sc.order.kind == SC_ORDER_UNBURROW &&
          trigger_defiler->sc.script.active && trigger_defiler->sc.script.pc == defiler_unburrow_pc);
    sc_unburrow(trigger_defiler); /* Trigger-driven retries call this helper directly. */
    CHECK((trigger_defiler->sc.flags & SC_BURROWED) &&
          trigger_defiler->sc.order.kind == SC_ORDER_UNBURROW &&
          trigger_defiler->sc.script.active && trigger_defiler->sc.script.pc == defiler_unburrow_pc);
    for (int i = 0; i < 5; ++i) P_Ticker();
    CHECK(trigger_defiler->sc.order.kind == SC_ORDER_UNBURROW && trigger_defiler->sc.script.active);
    uint32_t unburrow_hash = G_Consistency();
    CHECK(G_SaveGameBlob(&saved, &saved_size, "defiler-unburrow", &app, &ai, &hud));
    trigger_defiler->sc.order = (sc_order_t){0};
    trigger_defiler->sc.script = (sc_script_t){0};
    CHECK(G_LoadGameBlob(saved, saved_size, &app, &ai, &hud));
    free(saved);
    trigger_defiler = P_MobjById(defiler_id);
    placed_ghost = P_MobjById(ghost_id);
    placed_ling = P_MobjById(ling_id);
    placed_wraith = P_MobjById(wraith_id);
    CHECK(trigger_defiler && trigger_defiler->owner == defiler_owner &&
          (trigger_defiler->sc.flags & SC_BURROWED) &&
          trigger_defiler->sc.order.kind == SC_ORDER_UNBURROW && trigger_defiler->sc.script.active &&
          placed_ling && (placed_ling->sc.flags & SC_BURROWED) &&
          placed_ling->sc.order.kind == SC_ORDER_UNBURROW && placed_ling->sc.script.active &&
          G_Consistency() == unburrow_hash);
    /* With one waitrand draw per cursor, the saved Defiler signals on
     * native frame 23. The Zergling has one more pose before frame 24. */
    P_Ticker();
    CHECK(trigger_defiler->sc.order.kind == SC_ORDER_NONE &&
          placed_ling->sc.order.kind == SC_ORDER_UNBURROW && placed_ling->sc.script.active);
    P_Ticker();
    uint32_t defiler_ready = trigger_defiler->info->traits & (MF_MOBILE | MF_ATTACK);
    CHECK(!(defiler_ready & MF_ATTACK) && trigger_defiler->sc.order.kind == SC_ORDER_NONE &&
          !(trigger_defiler->sc.flags & SC_BURROWED) &&
          (trigger_defiler->traits & MF_MOBILE) &&
          (trigger_defiler->traits & (MF_MOBILE | MF_ATTACK)) == defiler_ready);
    int defiler_energy_after_unburrow = sc_energy(trigger_defiler);
    CHECK(placed_ling->sc.order.kind == SC_ORDER_NONE && !(placed_ling->sc.flags & SC_BURROWED) &&
          (placed_ling->traits & (MF_MOBILE | MF_ATTACK)) ==
              (placed_ling->info->traits & (MF_MOBILE | MF_ATTACK)));
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][defiler_owner].weapon = 0;
    G_RunTiccmd(defiler_owner, &defiler_burrow);
    CHECK(trigger_defiler->sc.order.kind == SC_ORDER_NONE && (trigger_defiler->traits & MF_MOBILE));
    level.upgrades[SC_UPGRADES + SC_TECH_BURROWING][defiler_owner].weapon = 1;
    G_RunTiccmd(defiler_owner, &defiler_burrow);
    CHECK(trigger_defiler->sc.order.kind == SC_ORDER_BURROW);
    int defiler_burrow_ticks = 0;
    for (; defiler_burrow_ticks < 120 && trigger_defiler->sc.order.kind == SC_ORDER_BURROW; ++defiler_burrow_ticks) P_Ticker();
    CHECK(defiler_burrow_ticks == 7); /* Five native frames from 24 to 29. */
    CHECK(trigger_defiler->sc.order.kind == SC_ORDER_NONE &&
          (trigger_defiler->sc.flags & SC_BURROWED) &&
          !(trigger_defiler->traits & (MF_MOBILE | MF_ATTACK)) && (trigger_defiler->traits & MF_CLOAKED));
    level.upgrades[SC_UPGRADES + SC_TECH_PERSONNEL_CLOAKING][0].weapon = 1;
    placed_ghost->sc.energy = 50 << 8;
    G_RunTiccmd(0, &cloak);
    CHECK((placed_ghost->traits & MF_CLOAKED) && sc_energy(placed_ghost) == 25);
    int ghost_energy_after_paid_cloak = sc_energy(placed_ghost);
    G_RunTiccmd(0, &burrow);
    CHECK(placed_ling->sc.order.kind == SC_ORDER_BURROW);
    int ling_burrow_ticks = 0;
    for (; ling_burrow_ticks < 60 && placed_ling->sc.order.kind == SC_ORDER_BURROW; ++ling_burrow_ticks) P_Ticker();
    CHECK(ling_burrow_ticks == 6); /* Five native frames from 29 to 34. */
    CHECK(defiler_energy_after_unburrow == defiler_energy && wraith_energy - 25 == 24 &&
          ghost_energy_after_paid_cloak == 25);
    CHECK(placed_ling->sc.order.kind == SC_ORDER_NONE &&
          (placed_ling->sc.flags & SC_BURROWED) && (placed_ling->traits & MF_CLOAKED) &&
          !(placed_ling->traits & (MF_MOBILE | MF_ATTACK)));
    P_FreeLevel(&level); remove(map); initial_map[0] = 0;
    puts("PASS: initial CHK cloak and burrow state flags");
    return 0;
}
