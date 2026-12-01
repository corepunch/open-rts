#include "engine.h"

static int faction_of(const level_t *map, int owner) {
    (void)map;
    return owner < 2 ? owner : -1;
}

static const faction_t factions[2] = {
    [0] = { .name = "Atreides",
        .doctrine = { .workers = 0, .defenses = 0, .army_cap = 20, .counter = 50,
            .attack_ratio = 110, .retreat_ratio = 50 } },
    [1] = { .name = "Harkonnen",
        .doctrine = { .workers = 0, .defenses = 0, .army_cap = 20, .counter = 50,
            .attack_ratio = 80, .retreat_ratio = 30 } },
};

const ruleset_t g_ruleset = {
    .game = "dune2000",
    .policy = { .input = INPUT_LEFT_SELECT_ORDER, .sight = SIGHT_OPEN },
    .factions = factions, .faction_count = 2, .faction_of = faction_of,
};
