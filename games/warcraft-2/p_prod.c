#define _DEFAULT_SOURCE
#include "engine.h"
#include "warcraft-2.h"
#include "info.h"
#include "w2_local.h"

#include <stdio.h>
#include <string.h>
#include <stdarg.h>

/* rebuild all three prices together after applying PUD overrides */
#define U RTS_PRODUCT_UNIT
#define R RTS_PRODUCT_UPGRADE
#define B RTS_PRODUCT_BUILDING
static int w2_product_count;
static StaticProductDefinition W2_PRODUCTS[256] = {
    { 1, 1, "Footman",    0, 0, U, MT_FOOTMAN, 0, {0}, 0, {MT_HUMAN_BARRACKS}, 1, {0}, false },
    { 2, 2, "Grunt",      0, 0, U, MT_GRUNT, 0, {0}, 0, {MT_ORC_BARRACKS}, 1, {0}, false },
    { 3, 3, "Peasant",    0, 0, U, MT_PEASANT, 0, {0}, 0, {MT_TOWN_HALL, MT_KEEP, MT_CASTLE}, 3, {0}, false },
    { 4, 4, "Peon",       0, 0, U, MT_PEON, 0, {0}, 0, {MT_GREAT_HALL, MT_STRONGHOLD, MT_FORTRESS}, 3, {0}, false },
    { 5, 5, "Archer",     0, 0, U, MT_ARCHER, 0, {MT_ELVEN_LUMBER_MILL}, 1, {MT_HUMAN_BARRACKS}, 1, {0}, false },
    { 6, 6, "Axethrower", 0, 0, U, MT_AXETHROWER, 0, {MT_TROLL_LUMBER_MILL}, 1, {MT_ORC_BARRACKS}, 1, {0}, false },
    { 7, 7, "Ballista",   0, 0, U, MT_BALLISTA, 0, {MT_HUMAN_BLACKSMITH, MT_ELVEN_LUMBER_MILL}, 2, {MT_HUMAN_BARRACKS}, 1, {0}, false },
    { 8, 8, "Catapult",   0, 0, U, MT_CATAPULT, 0, {MT_ORC_BLACKSMITH, MT_TROLL_LUMBER_MILL}, 2, {MT_ORC_BARRACKS}, 1, {0}, false },
    { 9, 9, "Knight",     0, 0, U, MT_KNIGHT, 0, {MT_STABLES, MT_HUMAN_BLACKSMITH}, 2, {MT_HUMAN_BARRACKS}, 1, {0}, false },
    { 10, 10, "Ogre",     0, 0, U, MT_OGRE, 0, {MT_OGRE_MOUND, MT_ORC_BLACKSMITH}, 2, {MT_ORC_BARRACKS}, 1, {0}, false },
    /* Research: the maker is the upgrade table's building. */
    { 11, W2_UI_SWORD1, "Upgrade sword", 0, 0, R, W2_UPGRADE_SWORD1, 0, {0}, 0, {MT_HUMAN_BLACKSMITH}, 1, {0}, false },
    { 12, W2_UI_SWORD2, "Upgrade sword", 0, 0, R, W2_UPGRADE_SWORD2, 0, {0}, 0, {MT_HUMAN_BLACKSMITH}, 1, {0}, false },
    { 13, W2_UI_AXE1, "Upgrade battle axe", 0, 0, R, W2_UPGRADE_AXE1, 1, {0}, 0, {MT_ORC_BLACKSMITH}, 1, {0}, false },
    { 14, W2_UI_AXE2, "Upgrade battle axe", 0, 0, R, W2_UPGRADE_AXE2, 1, {0}, 0, {MT_ORC_BLACKSMITH}, 1, {0}, false },
    { 15, W2_UI_ARROW1, "Upgrade arrows", 0, 0, R, W2_UPGRADE_ARROW1, 0, {0}, 0, {MT_ELVEN_LUMBER_MILL}, 1, {0}, false },
    { 16, W2_UI_ARROW2, "Upgrade arrows", 0, 0, R, W2_UPGRADE_ARROW2, 0, {0}, 0, {MT_ELVEN_LUMBER_MILL}, 1, {0}, false },
    { 17, W2_UI_THROWING_AXE1, "Upgrade throwing axe", 0, 0, R, W2_UPGRADE_THROWING_AXE1, 1, {0}, 0, {MT_TROLL_LUMBER_MILL}, 1, {0}, false },
    { 18, W2_UI_THROWING_AXE2, "Upgrade throwing axe", 0, 0, R, W2_UPGRADE_THROWING_AXE2, 1, {0}, 0, {MT_TROLL_LUMBER_MILL}, 1, {0}, false },
    { 19, W2_UI_HUMAN_SHIELD1, "Upgrade shield", 0, 0, R, W2_UPGRADE_HUMAN_SHIELD1, 0, {0}, 0, {MT_HUMAN_BLACKSMITH}, 1, {0}, false },
    { 20, W2_UI_HUMAN_SHIELD2, "Upgrade shield", 0, 0, R, W2_UPGRADE_HUMAN_SHIELD2, 0, {0}, 0, {MT_HUMAN_BLACKSMITH}, 1, {0}, false },
    { 21, W2_UI_ORC_SHIELD1, "Upgrade shield", 0, 0, R, W2_UPGRADE_ORC_SHIELD1, 1, {0}, 0, {MT_ORC_BLACKSMITH}, 1, {0}, false },
    { 22, W2_UI_ORC_SHIELD2, "Upgrade shield", 0, 0, R, W2_UPGRADE_ORC_SHIELD2, 1, {0}, 0, {MT_ORC_BLACKSMITH}, 1, {0}, false },
    /* Hall upgrades replace the maker in place (Wargus upgrade.lua dependencies). */
    { 23, W2_UI_KEEP, "Upgrade to keep", 0, 66, B, MT_KEEP, 0, {MT_HUMAN_BARRACKS}, 1, {MT_TOWN_HALL}, 1, {0}, false },
    { 24, W2_UI_CASTLE, "Upgrade to castle", 0, 68, B, MT_CASTLE, 0,
      {MT_STABLES, MT_HUMAN_BLACKSMITH, MT_ELVEN_LUMBER_MILL}, 3, {MT_KEEP}, 1, {0}, false },
    { 25, W2_UI_STRONGHOLD, "Upgrade to stronghold", 0, 67, B, MT_STRONGHOLD, 1, {MT_ORC_BARRACKS}, 1, {MT_GREAT_HALL}, 1, {0}, false },
    { 26, W2_UI_FORTRESS, "Upgrade to fortress", 0, 69, B, MT_FORTRESS, 1,
      {MT_OGRE_MOUND, MT_ORC_BLACKSMITH, MT_TROLL_LUMBER_MILL}, 3, {MT_STRONGHOLD}, 1, {0}, false },
    /* Structures a worker builds (Wargus upgrade.lua dependencies; a keep
     * or castle satisfies "keep"). Icons are the MAINDAT button pictures. */
#define SITE(ui, label, icon, type, side, maker, ...) \
    { ui, ui, label, 0, icon, B, type, side, {__VA_ARGS__}, \
      sizeof((int[]){0, __VA_ARGS__}) / sizeof(int) - 1, {maker}, 1, {0}, false }
    SITE(W2_UI_FARM, "Farm", 38, MT_FARM, 0, MT_PEASANT, 0),
    SITE(W2_UI_PIG_FARM, "Pig farm", 39, MT_PIG_FARM, 1, MT_PEON, 0),
    SITE(W2_UI_HUMAN_BARRACKS, "Barracks", 42, MT_HUMAN_BARRACKS, 0, MT_PEASANT, 0),
    SITE(W2_UI_ORC_BARRACKS, "Barracks", 43, MT_ORC_BARRACKS, 1, MT_PEON, 0),
    SITE(W2_UI_TOWN_HALL, "Town hall", 40, MT_TOWN_HALL, 0, MT_PEASANT, 0),
    SITE(W2_UI_GREAT_HALL, "Great hall", 41, MT_GREAT_HALL, 1, MT_PEON, 0),
    SITE(W2_UI_ELVEN_LUMBER_MILL, "Lumber mill", 44, MT_ELVEN_LUMBER_MILL, 0, MT_PEASANT, 0),
    SITE(W2_UI_TROLL_LUMBER_MILL, "Lumber mill", 45, MT_TROLL_LUMBER_MILL, 1, MT_PEON, 0),
    SITE(W2_UI_HUMAN_BLACKSMITH, "Blacksmith", 46, MT_HUMAN_BLACKSMITH, 0, MT_PEASANT, 0),
    SITE(W2_UI_ORC_BLACKSMITH, "Blacksmith", 47, MT_ORC_BLACKSMITH, 1, MT_PEON, 0),
    SITE(W2_UI_HUMAN_WATCH_TOWER, "Scout tower", 60, MT_HUMAN_WATCH_TOWER, 0, MT_PEASANT, 0),
    SITE(W2_UI_ORC_WATCH_TOWER, "Scout tower", 61, MT_ORC_WATCH_TOWER, 1, MT_PEON, 0),
    SITE(W2_UI_HUMAN_SHIPYARD, "Shipyard", 48, MT_HUMAN_SHIPYARD, 0, MT_PEASANT, MT_ELVEN_LUMBER_MILL),
    SITE(W2_UI_ORC_SHIPYARD, "Shipyard", 49, MT_ORC_SHIPYARD, 1, MT_PEON, MT_TROLL_LUMBER_MILL),
    SITE(W2_UI_HUMAN_FOUNDRY, "Foundry", 52, MT_HUMAN_FOUNDRY, 0, MT_PEASANT, MT_HUMAN_SHIPYARD),
    SITE(W2_UI_ORC_FOUNDRY, "Foundry", 53, MT_ORC_FOUNDRY, 1, MT_PEON, MT_ORC_SHIPYARD),
    SITE(W2_UI_HUMAN_REFINERY, "Refinery", 50, MT_HUMAN_REFINERY, 0, MT_PEASANT, MT_HUMAN_SHIPYARD),
    SITE(W2_UI_ORC_REFINERY, "Refinery", 51, MT_ORC_REFINERY, 1, MT_PEON, MT_ORC_SHIPYARD),
    SITE(W2_UI_INVENTOR, "Gnomish inventor", 58, MT_INVENTOR, 0, MT_PEASANT, MT_KEEP),
    SITE(W2_UI_ALCHEMIST, "Goblin alchemist", 59, MT_ALCHEMIST, 1, MT_PEON, MT_STRONGHOLD),
    SITE(W2_UI_STABLES, "Stables", 56, MT_STABLES, 0, MT_PEASANT, MT_KEEP),
    SITE(W2_UI_OGRE_MOUND, "Ogre mound", 57, MT_OGRE_MOUND, 1, MT_PEON, MT_STRONGHOLD),
    SITE(W2_UI_MAGE_TOWER, "Mage tower", 64, MT_MAGE_TOWER, 0, MT_PEASANT, MT_CASTLE),
    SITE(W2_UI_TEMPLE_OF_THE_DAMNED, "Temple of the damned", 65, MT_TEMPLE_OF_THE_DAMNED, 1, MT_PEON, MT_FORTRESS),
    SITE(W2_UI_CHURCH, "Church", 62, MT_CHURCH, 0, MT_PEASANT, MT_CASTLE),
    SITE(W2_UI_ALTAR_OF_STORMS, "Altar of storms", 63, MT_ALTAR_OF_STORMS, 1, MT_PEON, MT_FORTRESS),
    SITE(W2_UI_GRYPHON_AVIARY, "Gryphon aviary", 72, MT_GRYPHON_AVIARY, 0, MT_PEASANT, MT_CASTLE),
    SITE(W2_UI_DRAGON_ROOST, "Dragon roost", 73, MT_DRAGON_ROOST, 1, MT_PEON, MT_FORTRESS),
#undef SITE
};
#undef U
#undef R
#undef B

/* fallback costs and icons from Wargus. The unit lists follow the CD
 * eligibility bytes at 0x993cc and 0x98f92 and the checks at 0x210f7. */
/* Writable: a map's UGRD patch overlays it (see rules.c). */
static w2_upgrade_t W2_UPGRADES[W2_UPGRADE_COUNT] = {
    [W2_UPGRADE_SWORD1] = { "Upgrade Sword1", 117, 200, 800, 0, 0, false, 1, 2,
        MT_HUMAN_BLACKSMITH, {MT_FOOTMAN, MT_KNIGHT, MT_PALADIN, MT_DEMOLITION_SQUAD, MT_DANATH, MT_LOTHAR, MT_UTHER_LIGHTBRINGER, MT_TURALYON, MT_ALLERIA} },
    [W2_UPGRADE_SWORD2] = { "Upgrade Sword2", 118, 250, 2400, 0, 0, false, 2, 2,
        MT_HUMAN_BLACKSMITH, {MT_FOOTMAN, MT_KNIGHT, MT_PALADIN, MT_DEMOLITION_SQUAD, MT_DANATH, MT_LOTHAR, MT_UTHER_LIGHTBRINGER, MT_TURALYON, MT_ALLERIA} },
    [W2_UPGRADE_AXE1] = { "Upgrade Battle Axe1", 120, 200, 500, 100, 0, false, 1, 2,
        MT_ORC_BLACKSMITH, {MT_GRUNT, MT_OGRE, MT_OGRE_MAGE, MT_GOBLIN_SAPPERS, MT_KARGATH_BLADEFIST, MT_GROM_HELLSCREAM, MT_DENTARG, MT_CHOGALL, MT_ZULJIN} },
    [W2_UPGRADE_AXE2] = { "Upgrade Battle Axe2", 121, 250, 1500, 300, 0, false, 2, 2,
        MT_ORC_BLACKSMITH, {MT_GRUNT, MT_OGRE, MT_OGRE_MAGE, MT_GOBLIN_SAPPERS, MT_KARGATH_BLADEFIST, MT_GROM_HELLSCREAM, MT_DENTARG, MT_CHOGALL, MT_ZULJIN} },
    [W2_UPGRADE_ARROW1] = { "Upgrade Arrow1", 125, 200, 300, 300, 0, false, 1, 1,
        MT_ELVEN_LUMBER_MILL, {MT_ARCHER, MT_RANGER} },
    [W2_UPGRADE_ARROW2] = { "Upgrade Arrow2", 126, 250, 900, 500, 0, false, 2, 1,
        MT_ELVEN_LUMBER_MILL, {MT_ARCHER, MT_RANGER} },
    [W2_UPGRADE_THROWING_AXE1] = { "Upgrade Throwing Axe1", 128, 200, 300, 300, 0, false, 1, 1,
        MT_TROLL_LUMBER_MILL, {MT_AXETHROWER, MT_BERSERKER} },
    [W2_UPGRADE_THROWING_AXE2] = { "Upgrade Throwing Axe2", 129, 250, 900, 500, 0, false, 2, 1,
        MT_TROLL_LUMBER_MILL, {MT_AXETHROWER, MT_BERSERKER} },
    [W2_UPGRADE_HUMAN_SHIELD1] = { "Upgrade Human Shield1", 165, 200, 300, 300, 0, true, 1, 2,
        MT_HUMAN_BLACKSMITH, {MT_FOOTMAN, MT_KNIGHT, MT_PALADIN, MT_DANATH, MT_LOTHAR, MT_UTHER_LIGHTBRINGER, MT_TURALYON} },
    [W2_UPGRADE_HUMAN_SHIELD2] = { "Upgrade Human Shield2", 166, 250, 900, 500, 0, true, 2, 2,
        MT_HUMAN_BLACKSMITH, {MT_FOOTMAN, MT_KNIGHT, MT_PALADIN, MT_DANATH, MT_LOTHAR, MT_UTHER_LIGHTBRINGER, MT_TURALYON} },
    [W2_UPGRADE_ORC_SHIELD1] = { "Upgrade Orc Shield1", 168, 200, 300, 300, 0, true, 1, 2,
        MT_ORC_BLACKSMITH, {MT_GRUNT, MT_OGRE, MT_OGRE_MAGE, MT_KARGATH_BLADEFIST, MT_GROM_HELLSCREAM, MT_DENTARG, MT_CHOGALL} },
    [W2_UPGRADE_ORC_SHIELD2] = { "Upgrade Orc Shield2", 169, 250, 900, 500, 0, true, 2, 2,
        MT_ORC_BLACKSMITH, {MT_GRUNT, MT_OGRE, MT_OGRE_MAGE, MT_KARGATH_BLADEFIST, MT_GROM_HELLSCREAM, MT_DENTARG, MT_CHOGALL} },
#define DAMAGE(id, name, icon, time, gold, wood, oil, armor, tier, bonus, maker, ...) \
    [id] = {name, icon, time, gold, wood, oil, armor, tier, bonus, maker, {__VA_ARGS__}}
    DAMAGE(W2_UPGRADE_BALLISTA1, "Upgrade Ballista1", 140, 250, 1500, 0, 0, false, 1, 15, MT_HUMAN_BLACKSMITH, MT_BALLISTA),
    DAMAGE(W2_UPGRADE_BALLISTA2, "Upgrade Ballista2", 141, 250, 4000, 0, 0, false, 2, 15, MT_HUMAN_BLACKSMITH, MT_BALLISTA),
    DAMAGE(W2_UPGRADE_CATAPULT1, "Upgrade Catapult1", 138, 250, 1500, 0, 0, false, 1, 15, MT_ORC_BLACKSMITH, MT_CATAPULT),
    DAMAGE(W2_UPGRADE_CATAPULT2, "Upgrade Catapult2", 139, 250, 4000, 0, 0, false, 2, 15, MT_ORC_BLACKSMITH, MT_CATAPULT),
    DAMAGE(W2_UPGRADE_HUMAN_CANNON1, "Upgrade Human Ship Cannon1", 145, 200, 700, 100, 1000, false, 1, 5, MT_HUMAN_FOUNDRY, MT_HUMAN_DESTROYER, MT_BATTLESHIP),
    DAMAGE(W2_UPGRADE_HUMAN_CANNON2, "Upgrade Human Ship Cannon2", 146, 250, 2000, 250, 3000, false, 2, 5, MT_HUMAN_FOUNDRY, MT_HUMAN_DESTROYER, MT_BATTLESHIP),
    DAMAGE(W2_UPGRADE_ORC_CANNON1, "Upgrade Orc Ship Cannon1", 148, 200, 700, 100, 1000, false, 1, 5, MT_ORC_FOUNDRY, MT_ORC_DESTROYER, MT_OGRE_JUGGERNAUGHT),
    DAMAGE(W2_UPGRADE_ORC_CANNON2, "Upgrade Orc Ship Cannon2", 149, 250, 2000, 250, 3000, false, 2, 5, MT_ORC_FOUNDRY, MT_ORC_DESTROYER, MT_OGRE_JUGGERNAUGHT),
    DAMAGE(W2_UPGRADE_HUMAN_SHIP_ARMOR1, "Upgrade Human Ship Armor1", 154, 200, 500, 500, 0, true, 1, 5, MT_HUMAN_FOUNDRY, MT_HUMAN_DESTROYER, MT_BATTLESHIP, MT_HUMAN_TRANSPORT),
    DAMAGE(W2_UPGRADE_HUMAN_SHIP_ARMOR2, "Upgrade Human Ship Armor2", 155, 250, 1500, 900, 0, true, 2, 5, MT_HUMAN_FOUNDRY, MT_HUMAN_DESTROYER, MT_BATTLESHIP, MT_HUMAN_TRANSPORT),
    DAMAGE(W2_UPGRADE_ORC_SHIP_ARMOR1, "Upgrade Orc Ship Armor1", 151, 200, 500, 500, 0, true, 1, 5, MT_ORC_FOUNDRY, MT_ORC_DESTROYER, MT_OGRE_JUGGERNAUGHT, MT_ORC_TRANSPORT),
    DAMAGE(W2_UPGRADE_ORC_SHIP_ARMOR2, "Upgrade Orc Ship Armor2", 152, 250, 1500, 900, 0, true, 2, 5, MT_ORC_FOUNDRY, MT_ORC_DESTROYER, MT_OGRE_JUGGERNAUGHT, MT_ORC_TRANSPORT),
#undef DAMAGE
    /* Zero bonus denotes a distinct technology, not a weapon/armor tier. */
#define TECH(id, name, icon, time, gold, maker, unit) \
    [id] = {name, icon, time, gold, 0, 0, false, 1, 0, maker, {unit}}
    TECH(W2_UPGRADE_RANGER, "Upgrade Ranger", 6, 250, 1500, MT_ELVEN_LUMBER_MILL, MT_RANGER),
    TECH(W2_UPGRADE_BERSERKER, "Upgrade Berserker", 7, 250, 1500, MT_TROLL_LUMBER_MILL, MT_BERSERKER),
    TECH(W2_UPGRADE_PALADIN, "Upgrade Paladin", 10, 250, 1000, MT_CHURCH, MT_PALADIN),
    TECH(W2_UPGRADE_OGRE_MAGE, "Upgrade Ogre Mage", 11, 250, 1000, MT_ALTAR_OF_STORMS, MT_OGRE_MAGE),
    TECH(W2_UPGRADE_LONGBOW, "Upgrade Longbow", 132, 250, 2000, MT_ELVEN_LUMBER_MILL, MT_RANGER),
    TECH(W2_UPGRADE_LIGHT_AXES, "Upgrade Light Axes", 135, 250, 2000, MT_TROLL_LUMBER_MILL, MT_BERSERKER),
    TECH(W2_UPGRADE_RANGER_SCOUTING, "Upgrade Ranger Scouting", 133, 250, 1500, MT_ELVEN_LUMBER_MILL, MT_RANGER),
    TECH(W2_UPGRADE_BERSERKER_SCOUTING, "Upgrade Berserker Scouting", 136, 250, 1500, MT_TROLL_LUMBER_MILL, MT_BERSERKER),
    TECH(W2_UPGRADE_MARKSMANSHIP, "Upgrade Ranger Marksmanship", 134, 250, 2500, MT_ELVEN_LUMBER_MILL, MT_RANGER),
    TECH(W2_UPGRADE_REGENERATION, "Upgrade Berserker Regeneration", 137, 250, 3000, MT_TROLL_LUMBER_MILL, MT_BERSERKER),
    TECH(W2_UPGRADE_HEALING, "Upgrade Healing", 107, 200, 1000, MT_CHURCH, MT_PALADIN),
    TECH(W2_UPGRADE_EXORCISM, "Upgrade Exorcism", 110, 200, 2000, MT_CHURCH, MT_PALADIN),
    TECH(W2_UPGRADE_FLAME_SHIELD, "Upgrade Flame Shield", 100, 100, 1000, MT_MAGE_TOWER, MT_MAGE),
    TECH(W2_UPGRADE_SLOW, "Upgrade Slow", 94, 100, 500, MT_MAGE_TOWER, MT_MAGE),
    TECH(W2_UPGRADE_INVISIBILITY, "Upgrade Invisibility", 95, 200, 2500, MT_MAGE_TOWER, MT_MAGE),
    TECH(W2_UPGRADE_POLYMORPH, "Upgrade Polymorph", 115, 200, 2000, MT_MAGE_TOWER, MT_MAGE),
    TECH(W2_UPGRADE_BLIZZARD, "Upgrade Blizzard", 105, 200, 2000, MT_MAGE_TOWER, MT_MAGE),
    TECH(W2_UPGRADE_BLOODLUST, "Upgrade Bloodlust", 112, 100, 1000, MT_ALTAR_OF_STORMS, MT_OGRE_MAGE),
    TECH(W2_UPGRADE_RUNES, "Upgrade Runes", 97, 150, 1000, MT_ALTAR_OF_STORMS, MT_OGRE_MAGE),
    TECH(W2_UPGRADE_RAISE_DEAD, "Upgrade Raise Dead", 114, 100, 1500, MT_TEMPLE_OF_THE_DAMNED, MT_DEATH_KNIGHT),
    TECH(W2_UPGRADE_WHIRLWIND, "Upgrade Whirlwind", 104, 150, 1500, MT_TEMPLE_OF_THE_DAMNED, MT_DEATH_KNIGHT),
    TECH(W2_UPGRADE_HASTE, "Upgrade Haste", 96, 100, 500, MT_TEMPLE_OF_THE_DAMNED, MT_DEATH_KNIGHT),
    TECH(W2_UPGRADE_UNHOLY_ARMOR, "Upgrade Unholy Armor", 98, 200, 2500, MT_TEMPLE_OF_THE_DAMNED, MT_DEATH_KNIGHT),
    TECH(W2_UPGRADE_DEATH_AND_DECAY, "Upgrade Death And Decay", 108, 200, 2000, MT_TEMPLE_OF_THE_DAMNED, MT_DEATH_KNIGHT),
#undef TECH
};

bool W2_HasResearch(int owner, int id) {
    return owner >= 0 && owner < 8 && id > 0 && id < W2_UPGRADE_COUNT &&
        (level.w2_research[owner] & (UINT64_C(1) << id));
}

w2_upgrade_t *W2_UpgradeRW(int id) {
    return id > 0 && id < W2_UPGRADE_COUNT ? &W2_UPGRADES[id] : NULL;
}

const w2_upgrade_t *W2_Upgrade(int id) {
    return id > 0 && id < W2_UPGRADE_COUNT ? &W2_UPGRADES[id] : NULL;
}

/* The tier the owner has of this upgrade's line, read off its first type. */
int W2_UpgradeLevel(int owner, const w2_upgrade_t *upgrade) {
    if (!upgrade || owner < 0 || owner >= 8 || !upgrade->units[0]) return 0;
    if (!upgrade->bonus) return W2_HasResearch(owner, (int)(upgrade - W2_UPGRADES));
    return upgrade->armor ? level.upgrades[upgrade->units[0]][owner].armor :
                            level.upgrades[upgrade->units[0]][owner].weapon;
}

void W2_ApplyUpgrade(int owner, int id) {
    const w2_upgrade_t *upgrade = W2_Upgrade(id);
    if (!upgrade || owner < 0 || owner >= 8) return;
    level.w2_research[owner] |= UINT64_C(1) << id;
    if (!upgrade->bonus) {
        for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next)
            if (th->function == P_MobjThinker) W2_UpgradeUnit((mobj_t *)th);
        return;
    }
    /* Wargus assigns ranged heroes to the missile line. Submarines
     * gain cannon damage, and demolition units gain shield armour. */
    int extra[2] = {0};
    if (!W2_Legacy()) {
        switch (id) {
        case W2_UPGRADE_SWORD1:        case W2_UPGRADE_SWORD2:        extra[0] = MT_ATTACK_PEASANT;     break;
        case W2_UPGRADE_ORC_SHIELD1:   case W2_UPGRADE_ORC_SHIELD2:   extra[0] = MT_GOBLIN_SAPPERS;     break;
        case W2_UPGRADE_ARROW1:        case W2_UPGRADE_ARROW2:        extra[0] = MT_ALLERIA;            break;
        case W2_UPGRADE_THROWING_AXE1: case W2_UPGRADE_THROWING_AXE2: extra[0] = MT_ZULJIN;             break;
        case W2_UPGRADE_HUMAN_CANNON1: case W2_UPGRADE_HUMAN_CANNON2: extra[0] = MT_GNOMISH_SUBMARINE; break;
        case W2_UPGRADE_ORC_CANNON1:   case W2_UPGRADE_ORC_CANNON2:   extra[0] = MT_GIANT_TURTLE;       break;
        case W2_UPGRADE_HUMAN_SHIELD1: case W2_UPGRADE_HUMAN_SHIELD2:
            extra[0] = MT_DEMOLITION_SQUAD;
            extra[1] = MT_ATTACK_PEASANT;
            break;
        default: break;
        }
    }
    for (int i = -2; i < (int)(sizeof(upgrade->units) / sizeof(*upgrade->units)); ++i) {
        int type = i < 0 ? extra[i + 2] : upgrade->units[i];
        if (!type || (!W2_Legacy() && i >= 0 && (type == MT_ALLERIA || type == MT_ZULJIN))) {
            continue;
        }
        uint8_t *tier = upgrade->armor ? &level.upgrades[type][owner].armor : &level.upgrades[type][owner].weapon;
        if (*tier < upgrade->tier) {
            *tier = (uint8_t)upgrade->tier;
        }
    }
}

/* CD 0x1a0c3 and 0x450c7 carry the amount of damage across the upgrade */
bool W2_TransformUnit(mobj_t *unit, uint16_t type) {
    if (!unit || unit->remove || type == 0 || type >= NUMMOBJTYPES || !mobjinfo[type].name) return false;
    const mobjinfo_t *to     = &mobjinfo[type];
    int               damage = unit->max_hp > unit->hp ? unit->max_hp - unit->hp : 0;
    unit->type_id     = type;
    unit->info        = &actor_types[type - 1];
    unit->speed       = unit->info->speed;
    unit->w2.mana     = to->w2.mana.initial;
    unit->w2.recovery = 0;
    unit->traits      = (unit->traits & (MF_SELECTED | MF_DONTDRAW)) | unit->info->traits;
    if (unit->transport.boarded) {
        unit->traits &= ~(MF_RENDERABLE | MF_SELECTABLE | MF_MOBILE);
        unit->traits |= MF_NOBLOCKMAP;
    }
    unit->max_hp = to->spawnhealth > 0 ? to->spawnhealth : 1;
    unit->hp     = type == MT_CRITTER ? unit->max_hp : damage >= unit->max_hp ? 1 : unit->max_hp - damage;
    snprintf(unit->core.sprite_name, sizeof(unit->core.sprite_name), "%s", to->name);
    unit->core.state_id = 0;
    P_SetMobjState(unit, to->spawnstate);
    W2_EnsureUnitSprite(type - 1);
    return true;
}

uint16_t W2_TrainedType(int owner, uint16_t type) {
    static const struct { int research; uint16_t from, to; } conversions[] = {
        {W2_UPGRADE_RANGER, MT_ARCHER, MT_RANGER}, {W2_UPGRADE_BERSERKER, MT_AXETHROWER, MT_BERSERKER},
        {W2_UPGRADE_PALADIN, MT_KNIGHT, MT_PALADIN}, {W2_UPGRADE_OGRE_MAGE, MT_OGRE, MT_OGRE_MAGE},
    };
    for (size_t i = 0; i < sizeof(conversions) / sizeof(*conversions); ++i)
        if (type == conversions[i].from && W2_HasResearch(owner, conversions[i].research))
            return conversions[i].to;
    return type;
}

void W2_UpgradeUnit(mobj_t *unit) {
    if (!unit || unit->remove || unit->hp <= 0) return;
    uint16_t type = W2_TrainedType(unit->owner, unit->type_id);
    if (type != unit->type_id) W2_TransformUnit(unit, type);
}

/* CD 0x45264 and 0x45200 select range and sight independently */
fixed_t W2_AttackRange(const mobj_t *unit) {
    if (!unit || !unit->info) {
        return 0;
    }
    bool extra = (unit->type_id == MT_RANGER && W2_HasResearch(unit->owner, W2_UPGRADE_LONGBOW)) || (unit->type_id == MT_BERSERKER && W2_HasResearch(unit->owner, W2_UPGRADE_LIGHT_AXES));
    return unit->info->attack.range + FIXED_ONE * extra;
}

int     W2_SightRange(const mobj_t *unit) {
    if (unit->type_id == MT_W2_EFFECT) {
        return unit->w2.cast.spell == W2_SPELL_VISION ? 12 : 0;
    }
    if (W2_UnderConstruction(unit)) {
        return 3;
    }
    if (!W2_Legacy()) {
        int sight = mobjinfo[unit->type_id].w2.sight;
        if (unit->type_id == MT_RANGER) {
            sight += W2_HasResearch(unit->owner, W2_UPGRADE_LONGBOW);
            sight += 3 * W2_HasResearch(unit->owner, W2_UPGRADE_RANGER_SCOUTING);
        } else if (unit->type_id == MT_BERSERKER) {
            sight += 3 * W2_HasResearch(unit->owner, W2_UPGRADE_BERSERKER_SCOUTING);
        }
        return sight;
    }
    if ((unit->type_id == MT_RANGER && W2_HasResearch(unit->owner, W2_UPGRADE_RANGER_SCOUTING)) || (unit->type_id == MT_BERSERKER && W2_HasResearch(unit->owner, W2_UPGRADE_BERSERKER_SCOUTING))) {
        return 9;
    }
    int radius = mobjinfo[unit->type_id].w2.sight;
    return radius < 1 ? 1 : radius > 9 ? 9 : radius;
}

static int product_count(void) {
    return w2_product_count;
}

static const w2_upgrade_t *product_upgrade(const StaticProductDefinition *product) {
    return product && product->product_class == RTS_PRODUCT_UPGRADE ?
        W2_Upgrade(product->product_type) : NULL;
}

/* A structure a worker puts up, as opposed to a hall that upgrades in place. */
bool w2_product_is_site(const StaticProductDefinition *product) {
    return product && product->product_class == RTS_PRODUCT_BUILDING &&
        product->maker_count > 0 && (actor_types[product->makers[0] - 1].traits & MF_MOBILE);
}

/* A finished structure of the owner that counts as `type` (tier rules). */
bool W2_OwnerHas(int owner, uint16_t type) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->owner != owner || unit->remove || unit->hp <= 0 || W2_UnderConstruction(unit)) continue;
        if (W2_CountsAs(unit->type_id, type)) return true;
    }
    return false;
}

/* A structure without a catalog row (a wall) has no prerequisites; one with
 * a row is raised only by its own side's worker once the tree allows it. */
bool W2_SiteAllowed(int owner, uint16_t builder, uint16_t type) {
    if (!W2_Legacy() && (type == MT_HUMAN_WALL || type == MT_ORC_WALL)) {
        return netgame && builder == (type == MT_HUMAN_WALL ? MT_PEASANT : MT_PEON);
    }
    bool listed = false;
    for (int i = 0; i < product_count(); ++i) {
        const StaticProductDefinition *product = &W2_PRODUCTS[i];
        if (product->product_class != RTS_PRODUCT_BUILDING || product->product_type != type) continue;
        listed = true;
        for (int j = 0; j < product->maker_count; ++j)
            if (product->makers[j] == builder) return G_ModelProductAvailable(NULL, owner, product);
    }
    return !listed;
}

void w2_init_products(void) {
    w2_product_count = W2_UI_COUNT - 1;
    for (int id = W2_UPGRADE_BALLISTA1; id < W2_UPGRADE_COUNT; ++id) {
        const w2_upgrade_t *u = W2_Upgrade(id);
        W2_PRODUCTS[w2_product_count++] = (StaticProductDefinition){
            .ui_id = 100 + id, .label = u->label, .product_class = RTS_PRODUCT_UPGRADE,
            .product_type = id, .makers = {u->maker}, .maker_count = 1};
    }
    static const struct { uint16_t unit, maker, requires; int icon; } extra[] = {
        {MT_MAGE, MT_MAGE_TOWER, 0, 14}, {MT_DEATH_KNIGHT, MT_TEMPLE_OF_THE_DAMNED, 0, 15},
        {MT_DEMOLITION_SQUAD, MT_INVENTOR, 0, 12}, {MT_GOBLIN_SAPPERS, MT_ALCHEMIST, 0, 13},
        {MT_FLYING_MACHINE, MT_INVENTOR, MT_ELVEN_LUMBER_MILL, 28}, {MT_ZEPPELIN, MT_ALCHEMIST, MT_TROLL_LUMBER_MILL, 29},
        {MT_GRYPHON_RIDER, MT_GRYPHON_AVIARY, 0, 30}, {MT_DRAGON, MT_DRAGON_ROOST, 0, 31},
        {MT_HUMAN_OIL_TANKER, MT_HUMAN_SHIPYARD, 0, 18}, {MT_ORC_OIL_TANKER, MT_ORC_SHIPYARD, 0, 19},
        {MT_HUMAN_TRANSPORT, MT_HUMAN_SHIPYARD, MT_HUMAN_FOUNDRY, 20}, {MT_ORC_TRANSPORT, MT_ORC_SHIPYARD, MT_ORC_FOUNDRY, 21},
        {MT_HUMAN_DESTROYER, MT_HUMAN_SHIPYARD, 0, 22}, {MT_ORC_DESTROYER, MT_ORC_SHIPYARD, 0, 23},
        {MT_BATTLESHIP, MT_HUMAN_SHIPYARD, MT_HUMAN_FOUNDRY, 24}, {MT_OGRE_JUGGERNAUGHT, MT_ORC_SHIPYARD, MT_ORC_FOUNDRY, 25},
        {MT_GNOMISH_SUBMARINE, MT_HUMAN_SHIPYARD, MT_INVENTOR, 26}, {MT_GIANT_TURTLE, MT_ORC_SHIPYARD, MT_ALCHEMIST, 27},
        {MT_HUMAN_GUARD_TOWER, MT_HUMAN_WATCH_TOWER, MT_ELVEN_LUMBER_MILL, 75},
        {MT_ORC_GUARD_TOWER, MT_ORC_WATCH_TOWER, MT_TROLL_LUMBER_MILL, 77},
        {MT_HUMAN_CANNON_TOWER, MT_HUMAN_WATCH_TOWER, MT_HUMAN_BLACKSMITH, 76},
        {MT_ORC_CANNON_TOWER, MT_ORC_WATCH_TOWER, MT_ORC_BLACKSMITH, 78},
        {MT_HUMAN_OIL_PLATFORM, MT_HUMAN_OIL_TANKER, 0, 54},
        {MT_ORC_OIL_PLATFORM, MT_ORC_OIL_TANKER, 0, 55},
    };
    for (size_t i = 0; i < sizeof(extra) / sizeof(*extra); ++i) {
        int type = extra[i].unit;
        W2_PRODUCTS[w2_product_count++] = (StaticProductDefinition){
            .ui_id = 200 + type, .label = mobjinfo[type].label, .icon_frame = extra[i].icon,
            .product_class = (mobjinfo[type].w2.flags & W2_STRUCTURE) ? RTS_PRODUCT_BUILDING : RTS_PRODUCT_UNIT,
            .product_type = type, .makers = {extra[i].maker}, .maker_count = 1,
            .prerequisites = {extra[i].requires}, .prerequisite_count = extra[i].requires ? 1 : 0};
    }
    for (int i = 0; i < product_count(); ++i) {
        StaticProductDefinition *product = &W2_PRODUCTS[i];
        /* The SITE rows pad their prerequisite list with zero. */
        while (product->prerequisite_count > 0 && !product->prerequisites[product->prerequisite_count - 1])
            --product->prerequisite_count;
        const w2_upgrade_t *upgrade = product_upgrade(product);
        if (upgrade) product->icon_frame = upgrade->icon;
    }
    w2_rebuild_product_costs();
}

/* Gold prices come from the unit and upgrade tables: after a map's
 * overrides they are read again. */
void w2_rebuild_product_costs(void) {
    for (int i = 0; i < product_count(); ++i) {
        StaticProductDefinition *product = &W2_PRODUCTS[i];
        const w2_upgrade_t *upgrade = product_upgrade(product);
        product->cost           = upgrade ? upgrade->gold : mobjinfo[product->product_type].w2.costs.resources[0];
        product->extra_costs[0] = W2_ProductLumber(product);
        product->extra_costs[1] = W2_ProductOil(product);
    }
}

int G_ModelGetProducts(const RtsGameModel *model, int owner,
                       StaticProductDefinition *out, int max_products) {
    (void)model; (void)owner;
    if (!out || max_products <= 0) return 0;
    int count = product_count();
    if (count > max_products) count = max_products;
    memcpy(out, W2_PRODUCTS, (size_t)count * sizeof(StaticProductDefinition));
    return count;
}

const StaticProductDefinition *G_ModelProductByUIId(const RtsGameModel *model, int ui_id) {
    (void)model;
    for (int i = 0; i < product_count(); ++i)
        if (W2_PRODUCTS[i].ui_id == ui_id) return &W2_PRODUCTS[i];
    return NULL;
}

const StaticProductDefinition *G_ModelProductByClassType(const RtsGameModel *model,
                                                         int product_class,
                                                         int product_type) {
    (void)model;
    for (int i = 0; i < product_count(); ++i)
        if ((int)W2_PRODUCTS[i].product_class == product_class &&
            W2_PRODUCTS[i].product_type == product_type)
            return &W2_PRODUCTS[i];
    return NULL;
}

bool G_ModelProductAvailable(const RtsGameModel *model, int owner,
                             const StaticProductDefinition *product) {
    if (!product || W2_Banned(owner, product)) return false;
    /* Research goes one tier at a time and never repeats. */
    const w2_upgrade_t *upgrade = product_upgrade(product);
    if (upgrade && W2_UpgradeLevel(owner, upgrade) != upgrade->tier - 1) return false;
    if (upgrade) {
        int id = product->product_type;
        if (!R_RowsMet(owner, product)) return false;
        for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
            const mobj_t *maker = (const mobj_t *)th;
            if (th->function == P_MobjThinker && maker->owner == owner && maker->hp > 0 && !maker->remove &&
                maker->production && maker->production->queue_count &&
                maker->production->product_class == RTS_PRODUCT_UPGRADE &&
                maker->production->product_type == id) return false;
        }
    }
    for (int i = 0; i < product->prerequisite_count; ++i)
        if (!W2_OwnerHas(owner, (uint16_t)product->prerequisites[i])) return false;
    if (product->maker_count <= 0) return true;
    for (int i = 0; i < product->maker_count; ++i)
        if (G_ModelHasActorType(model, owner, (uint16_t)product->makers[i]))
            return true;
    return false;
}

/* Research is filed under the first type it improves. */
uint16_t G_ModelActorIdForProduct(const StaticProductDefinition *product) {
    const w2_upgrade_t *upgrade = product_upgrade(product);
    if (upgrade) return upgrade->units[0];
    return product ? (uint16_t)product->product_type : 0;
}

int G_ModelBuildingFrameForProduct(const StaticProductDefinition *product) {
    (void)product;
    return 0;
}

int G_ModelBuildingStateForProduct(const gameinfo_t *info,
                                  const StaticProductDefinition *product) {
    (void)info; (void)product;
    return -1;
}

/* scripts/ai.lua applies these percentages only to computer players.
 * Stratagus uses the full factor for building and extraction. Training,
 * research, upgrades and depot waits use max(1, rate / 100), always one
 * at these difficulty settings. */
int  W2_WorkRate(int owner) {
    if (W2_Legacy() || (unsigned)owner >= 8 || D_PlayerIsHuman(owner)) {
        return 100;
    }
    switch (W2_Difficulty()) {
    case 1: return 75;
    case 4: return 120;
    case 5: return 150;
    default: return 100;
    }
}

int  G_ModelProductTrainingTimeMs(const StaticProductDefinition *product) {
    if (!product) {
        return 0;
    }
    const w2_upgrade_t *upgrade = product_upgrade(product);
    int                 cost    = upgrade ? upgrade->time : mobjinfo[product->product_type].w2.costs.time;
    if (cost <= 0) {
        return 0;
    }
    int ticks = w2_product_is_site(product) ? (W2_Legacy() ? (cost + 1) * W2_SITE_STEP : cost * 6) : 1 + (cost - 1) * W2_PRODUCTION_INTERVAL;
    return ticks * RTS_TICK_MS;
}

int  w2_order_progress(const production_t *queue) {
    if (queue->time_left_ms <= 0 || queue->blocked) {
        return 255;
    }
    int ticks = (queue->time_ms - queue->time_left_ms) / RTS_TICK_MS;
    int total = 1 + (queue->time_ms / RTS_TICK_MS - 1) / W2_PRODUCTION_INTERVAL;
    int done  = ticks > 0 ? 1 + (ticks - 1) / W2_PRODUCTION_INTERVAL : 0;
    return 255 * done / total;
}

/* only the exact pre-CD and CD clocks are convertible. The generic save loader still
 * checks every result against the current map's prices and durations. */
void W2_RestoreQueueClock(production_t *queue) {
    for (int i = 0; i < queue->queue_count; ++i) {
        productionitem_t               item    = P_ProductionItem(queue, i);
        const StaticProductDefinition *product = G_ModelProductByClassType(NULL, item.product_class, item.product_type);
        if (!product || item.time_ms <= 0) {
            continue;
        }
        const w2_upgrade_t *upgrade   = product_upgrade(product);
        int                 cost      = upgrade ? upgrade->time : mobjinfo[product->product_type].w2.costs.time;
        int                 duration  = G_ModelProductTrainingTimeMs(product);
        int                 cd_time   = (W2_ORDER_START + 2 * cost * W2_ORDER_STEP) * RTS_TICK_MS;
        bool                legacy_cd = !w2_product_is_site(product) && item.time_ms == cd_time;
        if (duration == item.time_ms || (item.time_ms != 200 * cost && !legacy_cd)) {
            continue;
        }
        if (i) {
            queue->pending[i - 1].time_ms = duration;
        } else {
            if (!queue->blocked) {
                queue->time_left_ms = (int)(((int64_t)queue->time_left_ms * duration + item.time_ms - 1) / item.time_ms);
            }
            queue->time_ms = duration;
        }
    }
}

/* keep paid orders at full progress until supply returns. Only placement
 * failure sets blocked in the shared ticker, so it remains refundable. */
bool G_ModelStartProductionRelease(RtsGameModel *model, mobj_t *producer, const StaticProductDefinition *product, uint16_t actor_id) {
    (void)model;
    if (!producer || !product) {
        return false;
    }
    if (product->product_class == RTS_PRODUCT_UNIT) {
        production_t *queue = producer->production;
        if (!queue) {
            return false;
        }
        if (queue->blocked) {
            if (producer->owner == consoleplayer) {
                w2_production_notice(W2_NO_EXIT);
            }
            return W2_CancelProduction(producer);
        }
        if (w2_production_limit(producer->owner, actor_id)) {
            queue->time_left_ms = 0;
            return true;
        }
        return false;
    }
    if (product->product_class == RTS_PRODUCT_UPGRADE) {
        W2_ApplyUpgrade(producer->owner, product->product_type);
    } else {
        W2_TransformUnit(producer, (uint16_t)product->product_type);
    }
    S_Bark(&producer, 1, SE_RESEARCH_COMPLETE, false);
    G_RemoveProductionAt(producer,0);
    return true;
}

bool G_ModelSpecialReleaseSpawnPoint(const RtsGameModel *model, const mobj_t *producer, const StaticProductDefinition *product, const mobj_t *new_unit, fixed2_t *out) {
    (void)model;
    (void)product;
    return W2_ExitPoint(new_unit, producer, out);
}

static void append_ui_script(char *dst, size_t dst_size, const char *fmt, ...) {
    if (!dst || dst_size == 0) return;
    size_t len = strlen(dst);
    if (len >= dst_size - 1) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(dst + len, dst_size - len, fmt, args);
    va_end(args);
}

void G_ModelBuildUIScript(const RtsGameModel *model,
                          const RtsRenderSnapshot *snapshot,
                          char *dst, size_t dst_size) {
    if (!model || !snapshot || !dst || dst_size == 0) return;
    dst[0] = '\0';
    append_ui_script(dst, dst_size, "ui warcraft-2 1\n");
    append_ui_script(dst, dst_size, "x 630 y 3 text \"Gold %d\"\n",
                     snapshot->player_resources[consoleplayer][0]);
}

w2_food_t  w2_food(int owner) {
    w2_food_t food = {0};
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (th->function != P_MobjThinker || unit->owner != owner || unit->remove || unit->hp <= 0 || unit->type_id > W2_TYPE_COUNT) {
            continue;
        }
        const w2_stats_t *stats = &mobjinfo[unit->type_id].w2;
        if (stats->flags & W2_STRUCTURE) {
            ++food.buildings;
        } else {
            ++food.units;
            food.used += stats->food.demand;
        }
        if (W2_UnderConstruction(unit)) {
            food.planned += stats->food.supply;
        } else {
            food.supply += stats->food.supply;
        }
        if (unit->w2.build_phase == W2_BUILD_TO_SITE && unit->w2.build_type <= W2_TYPE_COUNT) {
            food.planned += mobjinfo[unit->w2.build_type].w2.food.supply;
        }
        const production_t *queue = unit->production;
        if (queue && queue->product_class == RTS_PRODUCT_UNIT) {
            for (int i = 0; i < queue->queue_count; ++i) {
                food.queued += mobjinfo[P_ProductionItem(queue, i).actor_id].w2.food.demand;
            }
        }
    }
    return food;
}

/* Stratagus counts demand on creation. Pending orders are useful to the
 * planner, but must never compete with their own delivery for food. */
int        w2_production_limit(int owner, int type) {
    const w2_stats_t *stats = &mobjinfo[type].w2;
    w2_food_t         food  = w2_food(owner);
    bool              site  = (stats->flags & W2_STRUCTURE) != 0;
    if (site && food.buildings >= W2_MAX_BUILDINGS) {
        return W2_BUILDING_LIMIT;
    }
    if ((!site && food.units >= W2_MAX_UNITS) || food.units + food.buildings >= W2_MAX_TOTAL) {
        return W2_UNIT_LIMIT;
    }
    return stats->food.demand && food.used + stats->food.demand > food.supply ? W2_NO_FOOD : 0;
}

static int training_error(int owner, const StaticProductDefinition *product) {
    int limit = product->product_class == RTS_PRODUCT_UNIT ? w2_production_limit(owner, product->product_type) : 0;
    if (limit) {
        return limit;
    }
    const int *stock = level.player_resources[owner];
    if (stock[0] < product->cost) {
        return W2_NO_GOLD;
    }
    if (stock[1] < product->extra_costs[0]) {
        return W2_NO_WOOD;
    }
    return stock[2] < product->extra_costs[1] ? W2_NO_OIL : 0;
}

bool       G_PlayerBuildProduct(mobj_t *producer, const StaticProductDefinition *product) {
    if (!producer || !product || producer->owner >= 8) {
        return false;
    }
    if (G_QueueProduct(producer, product)) {
        return true;
    }
    if (producer->owner == consoleplayer) {
        int error = training_error(producer->owner, product);
        w2_production_notice(error ? error : W2_QUEUE_FULL);
    }
    return false;
}

bool       G_QueueLocksProduct(const StaticProductDefinition *product) {
    return W2_Legacy() || !product || product->product_class != RTS_PRODUCT_UNIT;
}

bool       W2_CancelProductionAt(mobj_t *producer, int slot) {
    production_t *queue = producer ? producer->production : NULL;
    if (!queue || slot < 0 || slot >= queue->queue_count || producer->owner >= 8) {
        return false;
    }
    productionitem_t               item    = P_ProductionItem(queue, slot);
    const StaticProductDefinition *product = G_ModelProductByClassType(NULL, item.product_class, item.product_type);
    if (!product) {
        return false;
    }
    int *stock = level.player_resources[producer->owner];
    stock[0] += product->cost;
    stock[1] += W2_ProductLumber(product);
    stock[2] += W2_ProductOil(product);
    G_RemoveProductionAt(producer, slot);
    return true;
}

bool       W2_CancelProduction(mobj_t *producer) {
    return W2_CancelProductionAt(producer, 0);
}

int        W2_UnitLevel(const mobj_t *unit) {
    if (!unit || unit->type_id > W2_TYPE_COUNT) {
        return 0;
    }
    const w2_stats_t *stats = &mobjinfo[unit->type_id].w2;
    int               value = stats->level;
    if (W2_Legacy() || unit->owner >= 8) {
        return value;
    }
    value += level.upgrades[unit->type_id][unit->owner].weapon + level.upgrades[unit->type_id][unit->owner].armor;
    for (int id = W2_UPGRADE_LONGBOW; id < W2_UPGRADE_COUNT; ++id) {
        if (W2_UPGRADES[id].units[0] == unit->type_id && W2_HasResearch(unit->owner, id)) {
            ++value;
        }
    }
    return value;
}

int W2_ProductLumber(const StaticProductDefinition *product) {
    const w2_upgrade_t *upgrade = product_upgrade(product);
    if (upgrade) return upgrade->lumber;
    return product ? mobjinfo[product->product_type].w2.costs.resources[1] : 0;
}

int W2_ProductOil(const StaticProductDefinition *product) {
    const w2_upgrade_t *upgrade = product_upgrade(product);
    if (upgrade) return upgrade->oil;
    return product ? mobjinfo[product->product_type].w2.costs.resources[2] : 0;
}

/* A building researches or upgrades one thing at a time, and not while it
 * is training. Workers never queue structures: those go through a
 * construction order with a site (W2_ConstructOrder). */
bool G_ModelProducerHasTech(const mobj_t *producer, const StaticProductDefinition *product) {
    if (!producer || !product) return false;
    if (w2_product_is_site(product) || W2_UnderConstruction(producer)) {
        return false;
    }
    if (product->product_class == RTS_PRODUCT_UNIT) {
        for (int i = 0; i < product->maker_count; ++i) {
            if (product->makers[i] == producer->type_id) {
                return producer->owner < 8 && !w2_production_limit(producer->owner, product->product_type);
            }
        }
        return false;
    }
    return !producer->production || producer->production->queue_count <= 0;
}

int G_ModelRadarLevel(int owner) {
    (void)owner;
    return 2;
}

/* ── computer player ──────────────────────────────────────────────────── */

/* PUD AIPL scripts (Wargus pud.cpp AiTypeNames); the rest are campaign
 * scripts, played here as land attacks. */
int W2_AiScript(const level_t *map, int owner) {
    const w2_pud_t *pud = map ? map->native_data : NULL;
    return pud && owner >= 0 && owner < 16 ? pud->ai[owner] : W2_AI_LAND;
}

/* The console player is the human; in a network game every joined slot is.
 * Only the PUD's computer and player slots field an opponent, and a
 * passive one does nothing at all, as Wargus AiPassive. */
static int w2_ai_level(const level_t *map, int owner) {
    if (owner < 0 || owner >= 8) return AI_LEVEL_NONE;
    if (netgame ? D_PlayerIsHuman(owner) : owner == consoleplayer) return AI_LEVEL_NONE;
    const w2_pud_t *pud = map ? map->native_data : NULL;
    if (pud && pud->owners[owner] != 4 && pud->owners[owner] != 5) return AI_LEVEL_NONE;
    int script = W2_AiScript(map, owner);
    if (script == W2_AI_PASSIVE) return AI_LEVEL_NONE;
    return (script >= 2 && script < W2_AI_SEA) ? AI_LEVEL_PLUS : AI_LEVEL_NORMAL;
}

/* A cell the owner's land units stand on, if it has any. */
static bool land_cell(int owner, ivec2_t *out) {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (th->function != P_MobjThinker || unit->owner != owner || unit->remove || unit->hp <= 0 ||
            P_MobjMoveClass(unit) != 1 || !(unit->traits & MF_MOBILE)) continue;
        *out = fixed2_cell(fixed3_xy(unit->core.position));
        return true;
    }
    return false;
}

/* Whether some enemy stands on the owner's land mass; an island start
 * without one plays the sea game whatever script the map names. */
bool W2_EnemyByLand(const level_t *map, int owner) {
    ivec2_t from, near;
    if (!land_cell(owner, &from)) return true;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *unit = (const mobj_t *)th;
        if (th->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->owner >= 8 ||
            unit->owner == owner || unit->allegiance == ALLEGIANCE_NEUTRAL || unit->type_id > W2_TYPE_COUNT ||
            (mobjinfo[unit->type_id].w2.flags & (W2_SEA | W2_AIR))) continue;
        if (P_NavNearestReachable(map, 1, from, fixed2_cell(fixed3_xy(unit->core.position)), 3, &near))
            return true;
    }
    return false;
}

/* the planner may count future farms, the order may only use finished ones */
static bool w2_ai_supply(int owner, int *used, int *cap) {
    w2_food_t food = w2_food(owner);
    *used = food.used + food.queued;
    *cap  = food.supply + food.planned;
    return food.units < W2_MAX_UNITS && food.buildings < W2_MAX_BUILDINGS;
}

static int builders_bound_for(int owner, uint16_t type) {
    int count = 0;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->owner == owner && !unit->remove && unit->hp > 0 &&
            unit->w2.build_phase == W2_BUILD_TO_SITE && unit->w2.build_type == type) ++count;
    }
    return count;
}

static int queued_product(int owner, const StaticProductDefinition *product) {
    int count = 0;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->owner != owner || unit->remove || unit->hp <= 0 || !unit->production) continue;
        if (unit->production->product_class == (uint8_t)product->product_class &&
            unit->production->product_type == product->product_type) count += unit->production->queue_count;
    }
    return count;
}

/* Alive plus on the way: research by tier, structures by tier rules with
 * sites and walking builders, units with their training queues. */
static int w2_ai_owned(int owner, int ui) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    if (!product) return 0;
    const w2_upgrade_t *upgrade = product_upgrade(product);
    if (upgrade) return (W2_UpgradeLevel(owner, upgrade) >= upgrade->tier ? 1 : 0) + queued_product(owner, product);
    if (product->product_class == RTS_PRODUCT_UNIT) return G_CountPlannedActors(owner, (uint16_t)product->product_type);
    uint16_t type = (uint16_t)product->product_type;
    int count = queued_product(owner, product) + builders_bound_for(owner, type);
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->owner == owner && !unit->remove && unit->hp > 0 && W2_CountsAs(unit->type_id, type)) ++count;
    }
    return count;
}

/* Builders on their way pay on arrival; the computer keeps their price
 * aside so a peon never finds the gold spent when it gets there. */
static bool affordable(int owner, const StaticProductDefinition *product) {
    int committed[3] = {0, 0, 0};
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *unit = (const mobj_t *)th;
        if (unit->owner != owner || unit->remove || unit->hp <= 0 || unit->w2.build_phase != W2_BUILD_TO_SITE) continue;
        for (int r = 0; r < 3; ++r) committed[r] += mobjinfo[unit->w2.build_type].w2.costs.resources[r];
    }
    const int *stock = level.player_resources[owner];
    return stock[0] - committed[0] >= product->cost && stock[1] - committed[1] >= W2_ProductLumber(product) &&
           stock[2] - committed[2] >= W2_ProductOil(product);
}

/* A hall that upgrades in place also trains the workers: the computer
 * waits for its queue to run out, as if saving, rather than queue more. */
static bool training_maker(int owner, const StaticProductDefinition *product) {
    if (product->product_class == RTS_PRODUCT_UNIT) return false;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *maker = (const mobj_t *)th;
        if (th->function != P_MobjThinker || maker->owner != owner || maker->remove || maker->hp <= 0 ||
            maker->type_id != product->makers[0] || !maker->production ||
            maker->production->product_class != RTS_PRODUCT_UNIT) continue;
        return true;
    }
    return false;
}

static int w2_ai_can_purchase(const level_t *map, int owner, int ui) {
    (void)map;
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    if (!product || owner < 0 || owner >= 8 || !G_ModelProductAvailable(NULL, owner, product)) return AI_BUY_BLOCKED;
    if (w2_product_is_site(product)) {
        if (!G_ModelHasActorType(NULL, owner, (uint16_t)product->makers[0])) return AI_BUY_BLOCKED;
    } else if (!G_FindProducerBelow(owner, product, AI_QUEUE_DEPTH)) {
        return training_maker(owner, product) ? AI_BUY_NEED_CREDITS : AI_BUY_BLOCKED;
    }
    return affordable(owner, product) ? AI_BUY_OK : AI_BUY_NEED_CREDITS;
}

/* Idle workers first, then one chopping wood, never one inside a site
 * or one that cannot get to it. */
static mobj_t *pick_builder(int owner, uint16_t maker, uint16_t type, ivec2_t cell) {
    mobj_t  *best      = NULL;
    int      best_rank = 0;
    int64_t  nearest   = INT64_MAX;
    fixed2_t at        = fixed2_cell_center(cell);
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (th->function != P_MobjThinker || unit->owner != owner || unit->remove || unit->hp <= 0 || unit->type_id != maker) {
            continue;
        }
        if (unit->w2.build_phase != W2_BUILD_NONE || unit->w2.repair.target || unit->transport.carrier || unit->transport.boarded || unit->harvest.cargo || !(unit->traits & MF_MOBILE)) {
            continue;
        }
        int     rank = unit->harvest.phase == HARVEST_PHASE_NONE && !P_HasMoveOrder(unit) ? 3 : unit->harvest.resource_type == 1 ? 2 : 1;
        int64_t dist = fixed2_distance_squared64(at, fixed3_xy(unit->core.position));
        if ((rank > best_rank || (rank == best_rank && dist < nearest)) && w2_site_reachable(unit, cell, mobjinfo[type].w2.footprint)) {
            best_rank = rank;
            nearest   = dist;
            best      = unit;
        }
    }
    return best;
}

static bool w2_ai_purchase(level_t *map, int owner, int ui) {
    (void)map;
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    if (!product) return false;
    if (!w2_product_is_site(product)) {
        mobj_t *producer = G_FindProducerBelow(owner, product, AI_QUEUE_DEPTH);
        return producer && G_PlayerBuildProduct(producer, product);
    }
    uint16_t type = (uint16_t)product->product_type;
    ivec2_t cell;
    if (!W2_FindBuildSite(owner, type, &cell)) return false;
    mobj_t *builder = pick_builder(owner, (uint16_t)product->makers[0], type, cell);
    return builder && W2_ConstructOrder(builder, type, cell);
}

/* A town is a hall: shipyards and refineries take oil far from it. */
static bool w2_ai_is_town(const mobj_t *unit) {
    return unit->type_id < NUMMOBJTYPES && (mobjinfo[unit->type_id].w2.store_mask & 1);
}

/* A worker with a building job is spoken for, and so is a soldier
 * boarding or aboard a transport, and a transport on a ferry job. */
static bool w2_ai_busy(const mobj_t *unit) {
    return unit && (unit->w2.build_phase != W2_BUILD_NONE || unit->w2.repair.target || unit->transport.carrier || unit->transport.boarded || unit->w2.ferry.phase || w2_guarding(unit));
}

/* The depot the worker's trips will run from: its owner's nearest store
 * for the resource, or the worker itself without one. */
static fixed2_t depot_for(const mobj_t *unit, int resource) {
    fixed2_t at = fixed3_xy(unit->core.position), best = at;
    int64_t distance = 0;
    bool found = false;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *base = (const mobj_t *)th;
        if (base->owner != unit->owner || base->remove || base->hp <= 0 || W2_UnderConstruction(base)) continue;
        if (base->type_id >= NUMMOBJTYPES || !(mobjinfo[base->type_id].w2.store_mask & (1 << resource))) continue;
        fixed2_t here = fixed3_xy(base->core.position);
        int64_t d = fixed2_distance_squared64(at, here);
        if (!found || d < distance) { found = true; distance = d; best = here; }
    }
    return best;
}

/* look for an open deposit near the depot the worker will carry to */
static bool send_to_resource(mobj_t *unit, int resource) {
    enum { TRIES = 6 };
    int best[TRIES];
    int64_t dist[TRIES];
    int found = 0;
    fixed2_t from = depot_for(unit, resource);
    for (int i = 0; i < level.resource_vent_count; ++i) {
        const resourcevent_t *vent = &level.resource_vents[i];
        if (vent->resource_type != resource || !P_VentOpenTo(&level, vent, unit)) continue;
        int64_t d = fixed2_distance_squared64(from, vent->attachment);
        if (found == TRIES && d >= dist[TRIES - 1]) continue;
        int at = found < TRIES ? found++ : TRIES - 1;
        while (at > 0 && dist[at - 1] > d) { best[at] = best[at - 1]; dist[at] = dist[at - 1]; --at; }
        best[at] = i;
        dist[at] = d;
    }
    for (int i = 0; i < found; ++i)
        if (W2_HarvestOrder(unit, level.resource_vents[best[i]].attachment)) return true;
    return false;
}

static bool w2_ai_assign_harvester(level_t *map, int owner, mobj_t *unit) {
    (void)map;
    if (unit->type_id == MT_HUMAN_OIL_TANKER || unit->type_id == MT_ORC_OIL_TANKER) return send_to_resource(unit, 2);
    int workers = 0;
    int lumber  = 0;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *other = (const mobj_t *)th;
        if (th->function != P_MobjThinker || other->owner != owner || other->remove || other->hp <= 0 || (other->type_id != MT_PEASANT && other->type_id != MT_PEON)) {
            continue;
        }
        ++workers;
        if (other != unit && other->harvest.phase != HARVEST_PHASE_NONE && other->harvest.resource_type == 1) {
            ++lumber;
        }
    }
    /* CD 0x317e8 sets a target number of lumber workers, independent of tankers */
    const int *stock = level.player_resources[owner];
    int        quota = 0;
    if ((stock[0] >= 500 || workers >= 5) && stock[1] < 2000 && (stock[0] >= 1000 || stock[1] < 500)) {
        quota = stock[1] < 500 && stock[0] >= 1000 ? (3 * workers + 3) / 4 : workers / 2;
    }
    int first = lumber < quota ? 1 : 0;
    return send_to_resource(unit, first) || send_to_resource(unit, !first);
}

static int product_ui(int product_class, uint16_t type) {
    const StaticProductDefinition *product = G_ModelProductByClassType(NULL, product_class, type);
    return product ? product->ui_id : 0;
}

/* What the owner buys next on the way to `ui`: a missing prerequisite or
 * maker first, the deepest first; 0 while one of them is on the way. */
static int unlock(int owner, int ui, int depth) {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    if (!product || depth > 8) return 0;
    for (int i = 0; i < product->prerequisite_count; ++i) {
        uint16_t type = (uint16_t)product->prerequisites[i];
        if (W2_OwnerHas(owner, type)) continue;
        int need = product_ui(RTS_PRODUCT_BUILDING, type);
        return need && !w2_ai_owned(owner, need) ? unlock(owner, need, depth + 1) : 0;
    }
    if (product->maker_count <= 0) return ui;
    for (int i = 0; i < product->maker_count; ++i)
        if (W2_OwnerHas(owner, (uint16_t)product->makers[i])) return ui;
    uint16_t maker = (uint16_t)product->makers[0];
    int need = product_ui((mobjinfo[maker].w2.flags & W2_STRUCTURE) ? RTS_PRODUCT_BUILDING : RTS_PRODUCT_UNIT, maker);
    return need && !w2_ai_owned(owner, need) ? unlock(owner, need, depth + 1) : 0;
}

/* the fallback doctrine can research every spell its casters use */
static bool ai_skips(int id) {
    return id == W2_UPGRADE_RUNES || (W2_Legacy() && (id == W2_UPGRADE_INVISIBILITY || id == W2_UPGRADE_RAISE_DEAD || id == W2_UPGRADE_UNHOLY_ARMOR));
}

static bool upgrade_applies(const w2_upgrade_t *upgrade, uint16_t type) {
    for (size_t i = 0; i < sizeof(upgrade->units) / sizeof(*upgrade->units) && upgrade->units[i]; ++i)
        if (upgrade->units[i] == type) return true;
    return false;
}

/* The research ladder for a roster product: what unlocks it while it
 * cannot be bought, then its unit's lines tier by tier, including what
 * its research turns it into (a knight's paladin line, an ogre's mage). */
static int w2_ai_advance(const level_t *map, int owner, int ui) {
    (void)map;
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui);
    if (!product || product->product_class != RTS_PRODUCT_UNIT) return 0;
    if (!G_ModelProductAvailable(NULL, owner, product)) {
        int step = unlock(owner, ui, 0);
        return step == ui ? 0 : step;
    }
    static const uint16_t become[][2] = {
        {MT_ARCHER, MT_RANGER}, {MT_AXETHROWER, MT_BERSERKER}, {MT_KNIGHT, MT_PALADIN}, {MT_OGRE, MT_OGRE_MAGE},
    };
    uint16_t type = (uint16_t)product->product_type, better = type;
    for (size_t i = 0; i < sizeof(become) / sizeof(*become); ++i)
        if (become[i][0] == type) better = become[i][1];
    for (int tier = 1; tier <= 2; ++tier)
        for (int id = 1; id < W2_UPGRADE_COUNT; ++id) {
            const w2_upgrade_t *upgrade = &W2_UPGRADES[id];
            if (upgrade->tier != tier || ai_skips(id) || W2_UpgradeLevel(owner, upgrade) >= tier ||
                (!upgrade_applies(upgrade, type) && !upgrade_applies(upgrade, better))) continue;
            int research = product_ui(RTS_PRODUCT_UPGRADE, (uint16_t)id);
            if (!research || w2_ai_owned(owner, research)) continue;
            const StaticProductDefinition *row = G_ModelProductByUIId(NULL, research);
            if (G_ModelProductAvailable(NULL, owner, row)) return research;
            int step = unlock(owner, research, 0);
            if (step && step != research) return step;
        }
    return 0;
}

static const AiGameInterface w2_ai_interface = {
    .name = "warcraft-2",
    .features = AI_FEATURE_ALL,
    .player_level = w2_ai_level,
    .script = w2_script_tick,
    .owned = w2_ai_owned,
    .can_purchase = w2_ai_can_purchase,
    .purchase = w2_ai_purchase,
    .is_base = w2_ai_is_town,
    .is_anchor = G_AiIsStructure,
    .is_busy = w2_ai_busy,
    .assign_harvester = w2_ai_assign_harvester,
    .supply = w2_ai_supply,
    .advance = w2_ai_advance,
    .dispatch = w2_ai_dispatch,
    .tactics = w2_ai_tactics,
};

const AiGameInterface *G_AiInterface(void) { return &w2_ai_interface; }
