#include "dark-colony.h"
#include "engine.h"
#include "info.h"
#include "dc_local.h"

/* EXP 0x4aeaa0, in predicate order. A basic infantry goal counts the
 * combined force. The two class-2 research rows fail the building check.
 * Both difficulty levels run the same goals with different income. */
static const AiStep human_opening[] = {
    {DC_UI_EXO_CENTER, 1}, {DC_UI_EXPLOITER, 1}, {DC_UI_BARRACKS, 1}, {DC_UI_TROOPER, 5},
    {DC_UI_ROBOFTR,    1}, {DC_UI_SCIPOD,    1}, {DC_UI_TROOPER, 10}, {DC_UI_EXPLOITER, 2},
    {DC_UI_TROOPER,   15}, {DC_UI_SCIPOD2,   1}, {DC_UI_ROBOFTR2, 1}, {DC_UI_TROOPER, 20},
    {DC_UI_TROOPER,   30}, {DC_UI_RSCHBAY,   1}, {DC_UI_TROOPER, 200},
};

static const AiStep gray_opening[] = {
    {DC_UI_MIND_HIVE,  1}, {DC_UI_BROZAAR,    1}, {DC_UI_WARFOLD,     1}, {DC_UI_GRAY, 5},
    {DC_UI_GENESAC,    1}, {DC_UI_BREEDPOD,   1}, {DC_UI_GRAY,       10}, {DC_UI_BROZAAR, 2},
    {DC_UI_GRAY,      15}, {DC_UI_PODUPGRADE, 1}, {DC_UI_GENEUPGRADE, 1}, {DC_UI_GRAY, 20},
    {DC_UI_GRAY,      30}, {DC_UI_NEURHIVE,   1}, {DC_UI_GRAY,      200},
};

#define OPENING(steps) .opening = steps, .opening_count = (int)(sizeof(steps) / sizeof(*steps))

/* the roster follows DEPEND row order. Scores are count times weight.
 * wave and retreat policy still belongs to the shared planner. */
static const faction_t factions[DC_RACE_COUNT] = {
    [DC_RACE_HUMAN] = { .name = "Human", OPENING(human_opening),
        .wave_interval_ms = 45000, .wave_min_size = 6, .wave_max_size = 16,
        .doctrine = { .attack_ratio = 90, .retreat_ratio = 50,
            .roster = {{DC_UI_FIRESTORM, 2}, {DC_UI_TROOPER, 1}, {DC_UI_OSPREY, 2}, {DC_UI_REAPER, 1}, {DC_UI_BARRAGER, 2}, {DC_UI_SARGE, 4}, {DC_UI_MEDI_CRAFT, 4}},
            .roster_count = 7 } },
    [DC_RACE_GRAY]  = { .name = "Gray", OPENING(gray_opening),
        .wave_interval_ms = 45000, .wave_min_size = 6, .wave_max_size = 16,
        .doctrine = { .attack_ratio = 75, .retreat_ratio = 40,
            .roster = {{DC_UI_XENOWORT, 2}, {DC_UI_GRAY, 1}, {DC_UI_ORTU, 2}, {DC_UI_SYDEMON, 1}, {DC_UI_ATRIL, 2}, {DC_UI_GORREM, 4}, {DC_UI_ZISP, 4}},
            .roster_count = 7 } },
};

/* preserve the campaign balance of earlier open-rts releases while
 * the two native attack groups and zone defenses remain incomplete. */
static const AiStep human_campaign[] = {
    {DC_UI_EXPLOITER,1},{DC_UI_BARRACKS,1},{DC_UI_TROOPER,3},{DC_UI_EXPLOITER,2},{DC_UI_SCIPOD,1},{DC_UI_TROOPER,6},
    {DC_UI_ROBOFTR,1},{DC_UI_REAPER,3},{DC_UI_SENTINEL,2},{DC_UI_EXPLOITER,3},{DC_UI_SCIPOD2,1},{DC_UI_TROOPER,10},
    {DC_UI_REAPER,6},{DC_UI_ROBOFTR2,1},{DC_UI_BARRAGER,2},{DC_UI_FIRESTORM,2},{DC_UI_TROOPER,16},{DC_UI_REAPER,10},
    {DC_UI_SENTINEL,6},{DC_UI_BARRAGER,4},{DC_UI_FIRESTORM,4},{DC_UI_TROOPER,24},{DC_UI_REAPER,16},{DC_UI_SENTINEL,12},
    {DC_UI_BARRAGER,8},{DC_UI_FIRESTORM,8},{DC_UI_TROOPER,36},{DC_UI_REAPER,24},
};
static const AiStep gray_campaign[] = {
    {DC_UI_BROZAAR,1},{DC_UI_WARFOLD,1},{DC_UI_GRAY,3},{DC_UI_BROZAAR,2},{DC_UI_BREEDPOD,1},{DC_UI_GRAY,6},
    {DC_UI_GENESAC,1},{DC_UI_SYDEMON,3},{DC_UI_SLOM,2},{DC_UI_BROZAAR,3},{DC_UI_GRAY,10},{DC_UI_SYDEMON,6},
    {DC_UI_PODUPGRADE,1},{DC_UI_GENEUPGRADE,1},{DC_UI_ATRIL,2},{DC_UI_XENOWORT,2},{DC_UI_GRAY,16},{DC_UI_SYDEMON,10},
    {DC_UI_SLOM,6},{DC_UI_ATRIL,4},{DC_UI_GRAY,24},{DC_UI_SYDEMON,16},{DC_UI_SLOM,12},{DC_UI_ATRIL,8},
    {DC_UI_XENOWORT,6},{DC_UI_GRAY,36},{DC_UI_SYDEMON,24},
};

/* Humans: troopers and walkers, patient and well supported. Grays: cheap
 * swarms of Grays and Sy-Demons that attack early and trade freely. */
static const faction_t campaign[DC_RACE_COUNT] = {
    [DC_RACE_HUMAN] = { .name = "Human", OPENING(human_campaign),
        .wave_interval_ms = 45000, .wave_min_size = 6, .wave_max_size = 16,
        .doctrine = { .workers = 4, .counter = 40, .attack_ratio = 90, .retreat_ratio = 50,
            .roster = { {DC_UI_EXPLOITER,0},{DC_UI_TROOPER,40},{DC_UI_SENTINEL,15},{DC_UI_REAPER,25},
                        {DC_UI_FIRESTORM,10},{DC_UI_BARRAGER,10} },
            .roster_count = 6 } },
    [DC_RACE_GRAY]  = { .name = "Gray", OPENING(gray_campaign),
        .wave_interval_ms = 45000, .wave_min_size = 6, .wave_max_size = 16,
        .doctrine = { .workers = 4, .counter = 40, .attack_ratio = 75, .retreat_ratio = 40,
            .roster = { {DC_UI_BROZAAR,0},{DC_UI_GRAY,40},{DC_UI_SYDEMON,25},{DC_UI_SLOM,15},
                        {DC_UI_ATRIL,10},{DC_UI_XENOWORT,10} },
            .roster_count = 6 } },
};

bool       DC_AiPlan(const level_t *map, int owner, int difficulty, AiPlan *out) {
    if (DC_KrustyEconomy(map) || R_Rules() != &g_ruleset) {
        return R_OwnerPlan(map, owner, difficulty, out);
    }
    int race = DC_PlayerRace(owner) == DC_RACE_GRAY;
    return R_FactionPlan(&campaign[race], difficulty, out);
}

static int faction_of(const level_t *map, int owner) {
    if (!map || owner < 0 || owner >= DC_PLAYER_COUNT) {
        return -1;
    }
    return DC_PlayerRace(owner) == DC_RACE_HUMAN ? DC_RACE_HUMAN : DC_RACE_GRAY;
}

const ruleset_t g_ruleset = {
    .game = "dark-colony",
    .policy = { .input = INPUT_LEFT_SELECT_ORDER, .stance = STANCE_MOVE_ONLY_STICKY },
    .prerequisite_product = DC_PrerequisiteProduct, .prerequisite_met = DC_PrerequisiteMet,
    .factions = factions, .faction_count = DC_RACE_COUNT, .faction_of = faction_of,
};
