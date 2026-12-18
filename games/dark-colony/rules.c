#include "dark-colony.h"
#include "engine.h"
#include "info.h"

/* Dark Colony's ruleset: the Human and Gray (alien) computer players.
 * DC.EXE's decision code is not ported; each faction's opening ladder
 * reproduces the observable structure (economy first, tech up, steady army,
 * waves) through the retail purchase path, and the doctrine adds what the
 * ladder cannot: replacing losses, an army mix and when to attack or fall
 * back. The only verified AI versus AI+ difference is the credit multiplier
 * (see DC_ApplyAiIncome), so both levels share a doctrine. */

static const AiStep human_opening[] = {
    {DC_UI_EXPLOITER,1},{DC_UI_BARRACKS,1},{DC_UI_TROOPER,3},{DC_UI_EXPLOITER,2},{DC_UI_SCIPOD,1},{DC_UI_TROOPER,6},
    {DC_UI_ROBOFTR,1},{DC_UI_REAPER,3},{DC_UI_SENTINEL,2},{DC_UI_EXPLOITER,3},{DC_UI_SCIPOD2,1},{DC_UI_TROOPER,10},
    {DC_UI_REAPER,6},{DC_UI_ROBOFTR2,1},{DC_UI_BARRAGER,2},{DC_UI_FIRESTORM,2},{DC_UI_TROOPER,16},{DC_UI_REAPER,10},
    {DC_UI_SENTINEL,6},{DC_UI_BARRAGER,4},{DC_UI_FIRESTORM,4},{DC_UI_TROOPER,24},{DC_UI_REAPER,16},{DC_UI_SENTINEL,12},
    {DC_UI_BARRAGER,8},{DC_UI_FIRESTORM,8},{DC_UI_TROOPER,36},{DC_UI_REAPER,24},
};
static const AiStep gray_opening[] = {
    {DC_UI_BROZAAR,1},{DC_UI_WARFOLD,1},{DC_UI_GRAY,3},{DC_UI_BROZAAR,2},{DC_UI_BREEDPOD,1},{DC_UI_GRAY,6},
    {DC_UI_GENESAC,1},{DC_UI_SYDEMON,3},{DC_UI_SLOM,2},{DC_UI_BROZAAR,3},{DC_UI_GRAY,10},{DC_UI_SYDEMON,6},
    {DC_UI_PODUPGRADE,1},{DC_UI_GENEUPGRADE,1},{DC_UI_ATRIL,2},{DC_UI_XENOWORT,2},{DC_UI_GRAY,16},{DC_UI_SYDEMON,10},
    {DC_UI_SLOM,6},{DC_UI_ATRIL,4},{DC_UI_GRAY,24},{DC_UI_SYDEMON,16},{DC_UI_SLOM,12},{DC_UI_ATRIL,8},
    {DC_UI_XENOWORT,6},{DC_UI_GRAY,36},{DC_UI_SYDEMON,24},
};

#define OPENING(steps) .opening = steps, .opening_count = (int)(sizeof(steps) / sizeof(*steps))

/* Humans: troopers and walkers, patient and well supported. Grays: cheap
 * swarms of Grays and Sy-Demons that attack early and trade freely. */
static const faction_t factions[DC_RACE_COUNT] = {
    [DC_RACE_HUMAN] = { .name = "Human", OPENING(human_opening),
        .wave_interval_ms = 45000, .wave_min_size = 6, .wave_max_size = 16,
        .doctrine = { .workers = 4, .counter = 40, .attack_ratio = 90, .retreat_ratio = 50,
            .roster = { {DC_UI_EXPLOITER,0},{DC_UI_TROOPER,40},{DC_UI_SENTINEL,15},{DC_UI_REAPER,25},
                        {DC_UI_FIRESTORM,10},{DC_UI_BARRAGER,10} },
            .roster_count = 6 } },
    [DC_RACE_GRAY]  = { .name = "Gray", OPENING(gray_opening),
        .wave_interval_ms = 45000, .wave_min_size = 6, .wave_max_size = 16,
        .doctrine = { .workers = 4, .counter = 40, .attack_ratio = 75, .retreat_ratio = 40,
            .roster = { {DC_UI_BROZAAR,0},{DC_UI_GRAY,40},{DC_UI_SYDEMON,25},{DC_UI_SLOM,15},
                        {DC_UI_ATRIL,10},{DC_UI_XENOWORT,10} },
            .roster_count = 6 } },
};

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
