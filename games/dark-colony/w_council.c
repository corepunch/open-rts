#include "dark-colony.h"
#include "gamestat.h"
#include "info.h"
#include "dc_local.h"
#include <ctype.h>
#include <strings.h>

/* Keep the original table intact even in a combined installation. Only
 * expansion maps consume the additional rows of the DC_TYPE_COUNCIL_COUNT-entry retail file. */
static uint8_t gun_sound[DC_TYPE_COUNCIL_COUNT - GAMESTAT_UNIT_COUNT];
static uint8_t turn_speed[DC_TYPE_COUNCIL_COUNT - GAMESTAT_UNIT_COUNT];
static uint8_t exposure[DC_TYPE_COUNCIL_COUNT - GAMESTAT_UNIT_COUNT];
static bool    stationary[DC_TYPE_COUNCIL_COUNT - GAMESTAT_UNIT_COUNT];
static int     primary[DC_TYPE_COUNCIL_COUNT - GAMESTAT_UNIT_COUNT];

static const char *council_table(const char *path) {
    if (!path) return NULL;
    for (const char *dir = strchr(path, '/'); dir; dir = strchr(dir + 1, '/')) {
        if (!strncasecmp(dir, "/EXP/SCENARIO/", 14)) {
            return M_va("%.*s/EXP/GAMESTAT/GAMESTAT.TXT", (int)(dir - path), path);
        }
        if (!strncasecmp(dir, "/SCENARIO/AEROGEN/", 18) || !strncasecmp(dir, "/SCENARIO/COUNCIL/", 18)) {
            int length = (int)(dir - path);
            if (length >= 4 && !strncasecmp(dir - 4, "/EXP", 4)) {
                length -= 4;
            }
            return M_va("%.*s/EXP/GAMESTAT/GAMESTAT.TXT", length, path);
        }
    }
    return NULL;
}

bool     DC_CouncilMap(const char *path)   {
    const char *table = council_table(path);
    FILE *file = table ? fopen(DC_AssetPath(table), "r") : NULL;
    if (!file) return false;
    int count;
    bool ok = fscanf(file, "%d", &count) == 1 && count == DC_TYPE_COUNCIL_COUNT;
    fclose(file);
    return ok;
}

uint16_t DC_CouncilActor(int native_type)  {
    if (native_type < GAMESTAT_UNIT_COUNT || native_type >= DC_TYPE_COUNCIL_COUNT || !gameinfo || gameinfo->sprite_count != NUM_COUNCIL_SPRITES)
        return MT_NULL;
    for (int i = num_actor_types - 1; i >= 0 && actor_types[i].id >= MT_VATO; --i)
        if (actor_types[i].native_type_id == native_type) return actor_types[i].id;
    return MT_NULL;
}

int      DC_TurnSpeed(unsigned type)       {
    if (type < GAMESTAT_UNIT_COUNT) {
        return dc_gamestat_units[type].values[GAMESTAT_UNIT_TURN_SPEED];
    }
    return DC_CouncilActor(type) ? turn_speed[type - GAMESTAT_UNIT_COUNT] : 0;
}

bool     DC_CanIdleTurn(unsigned type)     {
    if (type < GAMESTAT_UNIT_COUNT) {
        return !dc_gamestat_units[type].values[DC_COLUMN_STATIONARY];
    }
    return DC_CouncilActor(type) && !stationary[type - GAMESTAT_UNIT_COUNT];
}

int      DC_Exposure(unsigned type)        {
    if (type < GAMESTAT_UNIT_COUNT) {
        return dc_gamestat_units[type].values[DC_COLUMN_EXPOSURE];
    }
    return DC_CouncilActor(type) ? exposure[type - GAMESTAT_UNIT_COUNT] : 0;
}

int      DC_CouncilWeapon(unsigned type)   {
    if (type < GAMESTAT_UNIT_COUNT || type >= DC_TYPE_COUNCIL_COUNT || !DC_CouncilActor(type)) {
        return -1;
    }
    return primary[type - GAMESTAT_UNIT_COUNT];
}

int      DC_CouncilGunSound(unsigned type) {
    if (type < GAMESTAT_UNIT_COUNT || type >= DC_TYPE_COUNCIL_COUNT || !gameinfo || gameinfo->sprite_count != NUM_COUNCIL_SPRITES) {
        return -1;
    }
    return (int)gun_sound[type - GAMESTAT_UNIT_COUNT] - 1;
}

bool DC_ConfigureCouncil(const char *path, gameinfo_t *game, mobjtype_t *actors, int count) {
    game->state_count = NUM_DC_STATES;
    game->sprite_count = NUMSPRITES;
    game->mobj_type_count = NUMMOBJTYPES;
    const char *table = council_table(path);
    if (!table) return true;
    FILE *file = fopen(DC_AssetPath(table), "r");
    if (!file) return errno == ENOENT;

    /* the last twelve actors follow the expansion table. Four prototypes
     * share CARR, and the stationary transmitter shares SCID with the robot. */
    char line[256];
    int row = 0, expected = 0;
    int index = count - (DC_TYPE_COUNCIL_COUNT - GAMESTAT_UNIT_COUNT);
    bool ok = index >= 0 && fgets(line, sizeof(line), file) &&
              sscanf(line, "%d", &expected) == 1 && expected == DC_TYPE_COUNCIL_COUNT;
    while (ok && fgets(line, sizeof(line), file)) {
        const char *start = line + strspn(line, " \t");
        if (!isalpha((unsigned char)*start)) continue;
        int native_type = row++;
        if (index >= count || actors[index].native_type_id != native_type) continue;
        mobjtype_t *actor = &actors[index++];
        char sprite[9];
        int turn, speed, day, night, weapon, layer, hp, seen, fixed;
        if (sscanf(start, "%8s %*d %d %d %d %d %d %*d %*d %*d %*d %d %d %*d %d %*d %*d %*d %*d %*d %d",
                   sprite, &turn, &speed, &day, &night, &weapon, &layer, &hp, &seen, &fixed) != 10 || turn < 0 || turn > UINT8_MAX || (unsigned)seen > DC_MAX_EXPOSURE ||
            strcasecmp(sprite, actor->id == MT_TRANSMITTER ? "SCID" : actor->name) ||
            speed < 0 || speed > 255 || day < 0 || day > 255 ||
            night < 0 || night > 255 || hp <= 0) {
            ok = false;
            break;
        }
        actor->armor_class   = layer;
        actor->max_hp        = hp;
        actor->speed         = DC_SPEED(speed);
        actor->traits        = MF_RENDERABLE | MF_SELECTABLE;
        actor->damage_action = A_DC_Damage;
        if (speed) actor->traits |= MF_MOBILE;
        if (layer == DC_ARMOR_AIR) {
            actor->traits |= MF_FLY;
        }
        // FUNKYTOWER retains the city tower's elevated line of sight.
        // It occupies a city slot and does not reserve a flight cell.
        if (native_type == DC_TYPE_PIMP_TOWER) {
            actor->traits = MF_RENDERABLE;
        }
        actor->sight.day      = day;
        actor->sight.night    = night;
        actor->sight.airborne = native_type == DC_TYPE_PIMP_TOWER;
        DC_ConfigureWeapon(actor, weapon);
        unsigned slot = native_type - GAMESTAT_UNIT_COUNT;
        turn_speed[slot] = (uint8_t)turn;
        exposure[slot]   = (uint8_t)seen;
        stationary[slot] = fixed != 0;
        primary[slot]    = weapon;
        gun_sound[slot]  = 0;
        for (int i = 0; i < GAMESTAT_WEAPON_COUNT; ++i) {
            if (dc_gamestat_weapons[i].id == weapon) {
                gun_sound[slot] = (uint8_t)(dc_gamestat_weapons[i].sound + 1);
                break;
            }
        }
    }
    ok = ok && !ferror(file) && row == expected && index == count;
    fclose(file);
    if (!ok) {
        fprintf(stderr, "Invalid Council Wars object table: %s\n", table);
        return false;
    }
    game->sprite_count = NUM_COUNCIL_SPRITES;
    game->mobj_type_count = NUMMOBJTYPES;
    return true;
}
