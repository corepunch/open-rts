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

/* the roster follows DEPEND row order. Scores are count times weight. */
static const faction_t factions[DC_RACE_COUNT] = {
    [DC_RACE_HUMAN] = { .name = "Human", OPENING(human_opening),
        .doctrine = {
            .roster = {{DC_UI_FIRESTORM, 2}, {DC_UI_TROOPER, 1}, {DC_UI_OSPREY, 2}, {DC_UI_REAPER, 1}, {DC_UI_BARRAGER, 2}, {DC_UI_SARGE, 4}, {DC_UI_MEDI_CRAFT, 4}},
            .roster_count = 7 } },
    [DC_RACE_GRAY]  = { .name = "Gray", OPENING(gray_opening),
        .doctrine = {
            .roster = {{DC_UI_XENOWORT, 2}, {DC_UI_GRAY, 1}, {DC_UI_ORTU, 2}, {DC_UI_SYDEMON, 1}, {DC_UI_ATRIL, 2}, {DC_UI_GORREM, 4}, {DC_UI_ZISP, 4}},
            .roster_count = 7 } },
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
