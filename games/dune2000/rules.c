#include "engine.h"

static int faction_of(const level_t *map, int owner) {
    if (owner < 0 || owner >= 8) return -1;
    return map && map->player_teams ? map->player_colors[owner] : owner;
}

static const faction_t factions[] = {
    {.name = "Atreides"}, {.name = "Harkonnen"}, {.name = "Ordos"}, {.name = "Emperor"},
    {.name = "Fremen"}, {.name = "Smugglers"}, {.name = "Mercenaries"}, {.name = "Sandworm"},
};

const ruleset_t g_ruleset = {
    .game = "dune2000",
    .policy = { .input = INPUT_LEFT_SELECT_ORDER, .sight = SIGHT_OPEN },
    .factions = factions, .faction_count = sizeof(factions) / sizeof(*factions), .faction_of = faction_of,
};
