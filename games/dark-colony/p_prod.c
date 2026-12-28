#define _DEFAULT_SOURCE
#include "engine.h"
#include "dark-colony.h"
#include "dc_local.h"
#include "info.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static const StaticProductDefinition DARK_COLONY_PRODUCTS[] = {
    /* Buildings — all built from the Exco Center */
    { 0, 206, "Exo-Ctr",   2000, 129, RTS_PRODUCT_BUILDING, 16, 0, { 0 }, 0, { MT_EXCOPOD }, 1, {0}, false },
    { 1,  80, "Barracks",  1000,  20, RTS_PRODUCT_BUILDING, 17, 0, { 0 }, 1, { MT_EXCOPOD }, 1, {0}, false },
    { 2,  81, "Sci-Pod",   2000,  21, RTS_PRODUCT_BUILDING, 20, 0, { 0 }, 1, { MT_EXCOPOD }, 1, {0}, false },
    { 3,  82, "Robo-Ftr",  2000,  22, RTS_PRODUCT_BUILDING, 18, 0, { 2, 1 }, 2, { MT_EXCOPOD }, 1, {0}, false },
    { 6,  83, "Rsch-Bay",  3000,  23, RTS_PRODUCT_BUILDING, 22, 0, { 4 }, 1, { MT_EXCOPOD }, 1, {0}, false },
    { 4,  85, "Sci-Pod+",  2000,  26, RTS_PRODUCT_BUILDING, 21, 0, { 2 }, 1, { MT_EXCOPOD }, 1, {0}, false },
    { 5,  86, "Robo-Ftr+", 2000,  30, RTS_PRODUCT_BUILDING, 19, 0, { 3, 2 }, 2, { MT_EXCOPOD }, 1, {0}, false },
    /* Exco Center units */
    { 7,  87, "Exploiter", 1500,   8, RTS_PRODUCT_UNIT,      6, 0, { 0 }, 1, { MT_EXCOPOD }, 1, {0}, false },
    /* Barracks units */
    { 9,  89, "Trooper",    350,   6, RTS_PRODUCT_UNIT,      0, 0, { 1 }, 1, { MT_BRRKPOD }, 1, {0}, false },
    { 29,  90, "Sentinel",   450,   5, RTS_PRODUCT_UNIT,     43, 0, { 1, 2 }, 2, { MT_BRRKPOD }, 1, {0}, false },
    { 13,  94, "S.A.R.G.E", 1500,  12, RTS_PRODUCT_UNIT,      4, 0, { 1, 6 }, 2, { MT_BRRKPOD }, 1, {0}, false },
    /* Robot Factory units */
    { 11,  91, "Reaper",     600,  11, RTS_PRODUCT_UNIT,      2, 0, { 3, 2 }, 2, { MT_ROBOPOD, MT_ROBOPOD2 }, 2, {0}, false },
    { 12,  93, "Barrager",  1000,   7, RTS_PRODUCT_UNIT,      3, 0, { 5, 4 }, 2, { MT_ROBOPOD2 }, 1, {0}, false },
    { 10,  92, "Osprey IV",  600,   9, RTS_PRODUCT_UNIT,      5, 0, { 0, 3, 4 }, 3, { MT_ROBOPOD, MT_ROBOPOD2 }, 2, {0}, false },
    /* Upgraded Robot Factory units */
    { 8,  88, "Firestorm",  900,  10, RTS_PRODUCT_UNIT,      1, 0, { 5 }, 1, { MT_ROBOPOD2 }, 1, {0}, false },
    { 83, 135, "Medi-craft", 900,  29, RTS_PRODUCT_UNIT,     49, 0, { 4, 3, 6 }, 3, { MT_ROBOPOD, MT_ROBOPOD2 }, 2, {0}, false },
    /* Alien rows: DEPEND.TXT owns cost/dependencies; MAINE owns IDs/icons. */
    { 14, 205, "Mind-Hive", 2000, 130, RTS_PRODUCT_BUILDING, 28, 1, { 0 }, 0, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 15,  41, "War. Fold", 1000,  24, RTS_PRODUCT_BUILDING, 29, 1, { 14 }, 1, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 16,  42, "Breed-Pod", 2000, 114, RTS_PRODUCT_BUILDING, 32, 1, { 14 }, 1, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 17,  43, "Gene-Sac",  2000,  25, RTS_PRODUCT_BUILDING, 30, 1, { 16, 15 }, 2, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 20,  44, "Neur-Hive", 3000,  46, RTS_PRODUCT_BUILDING, 34, 1, { 18 }, 1, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 18,  97, "Pod-Upgrd", 2000, 115, RTS_PRODUCT_BUILDING, 33, 1, { 16 }, 1, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 19,  98, "Gene-Upgrd",2000,  39, RTS_PRODUCT_BUILDING, 31, 1, { 17, 14 }, 2, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 21,  46, "Brozaar",   1500,  15, RTS_PRODUCT_UNIT, 14, 1, { 14 }, 1, { MT_ALIEN_MINDHIVE }, 1, {0}, false },
    { 23,  48, "Gray",       350,  13, RTS_PRODUCT_UNIT,  8, 1, { 15 }, 1, { MT_ALIEN_WARHIVE }, 1, {0}, false },
    { 28,  71, "Slom",       450, 116, RTS_PRODUCT_UNIT, 44, 1, { 15, 16 }, 2, { MT_ALIEN_WARHIVE }, 1, {0}, false },
    { 27,  52, "Gorrem",    1500,  19, RTS_PRODUCT_UNIT, 12, 1, { 15, 20 }, 2, { MT_ALIEN_WARHIVE }, 1, {0}, false },
    { 25,  50, "Sy-Demon",   600,  18, RTS_PRODUCT_UNIT, 10, 1, { 17, 16 }, 2, { MT_ALIEN_BRDRHIVE, MT_ALIEN_BRDRHIVE2 }, 2, {0}, false },
    { 26,  51, "Atril",     1000,  14, RTS_PRODUCT_UNIT, 11, 1, { 19, 18 }, 2, { MT_ALIEN_BRDRHIVE2 }, 1, {0}, false },
    { 24,  49, "Ortu",       600,  16, RTS_PRODUCT_UNIT, 13, 1, { 14, 17, 18 }, 3, { MT_ALIEN_BRDRHIVE, MT_ALIEN_BRDRHIVE2 }, 2, {0}, false },
    { 22,  47, "Xenowort",   900,  17, RTS_PRODUCT_UNIT,  9, 1, { 19 }, 1, { MT_ALIEN_BRDRHIVE2 }, 1, {0}, false },
    { 84, 134, "Zisp",       900,  36, RTS_PRODUCT_UNIT, 50, 1, { 18, 15, 20 }, 3, { MT_ALIEN_BRDRHIVE, MT_ALIEN_BRDRHIVE2 }, 2, {0}, false },
    /* Native research rows: six weapon/armor pairs per race. */
    { 30,56,"Alien weapon +1",1000,84,RTS_PRODUCT_UPGRADE,30,1,{15,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 31,100,"Alien weapon +2",2000,37,RTS_PRODUCT_UPGRADE,31,1,{30,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 32,99,"Alien armor +1",1000,55,RTS_PRODUCT_UPGRADE,32,1,{15,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 33,68,"Alien armor +2",2000,97,RTS_PRODUCT_UPGRADE,33,1,{32,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 37,55,"Alien weapon +1",1000,87,RTS_PRODUCT_UPGRADE,37,1,{19,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 38,77,"Alien weapon +2",2000,42,RTS_PRODUCT_UPGRADE,38,1,{37,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 39,66,"Alien armor +1",1000,59,RTS_PRODUCT_UPGRADE,39,1,{19,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 40,67,"Alien armor +2",2000,101,RTS_PRODUCT_UPGRADE,40,1,{39,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 41,58,"Alien weapon +1",1000,88,RTS_PRODUCT_UPGRADE,41,1,{17,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 42,103,"Alien weapon +2",2000,43,RTS_PRODUCT_UPGRADE,42,1,{41,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 43,72,"Alien armor +1",1000,60,RTS_PRODUCT_UPGRADE,43,1,{17,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 44,104,"Alien armor +2",2000,102,RTS_PRODUCT_UPGRADE,44,1,{43,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 45,57,"Alien weapon +1",1000,86,RTS_PRODUCT_UPGRADE,45,1,{17,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 46,101,"Alien weapon +2",2000,41,RTS_PRODUCT_UPGRADE,46,1,{45},1,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 47,69,"Alien armor +1",1000,58,RTS_PRODUCT_UPGRADE,47,1,{17,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 48,102,"Alien armor +2",2000,100,RTS_PRODUCT_UPGRADE,48,1,{47},1,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 49,59,"Alien weapon +1",1000,85,RTS_PRODUCT_UPGRADE,49,1,{18,19},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 50,105,"Alien weapon +2",2000,38,RTS_PRODUCT_UPGRADE,50,1,{49},1,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 51,73,"Alien armor +1",1000,56,RTS_PRODUCT_UPGRADE,51,1,{18,19},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 52,106,"Alien armor +2",2000,98,RTS_PRODUCT_UPGRADE,52,1,{51},1,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 53,60,"Alien weapon +1",1000,89,RTS_PRODUCT_UPGRADE,53,1,{20,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 54,78,"Alien weapon +2",2000,45,RTS_PRODUCT_UPGRADE,54,1,{53,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 55,74,"Alien armor +1",1000,61,RTS_PRODUCT_UPGRADE,55,1,{20,16},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 56,107,"Alien armor +2",2000,103,RTS_PRODUCT_UPGRADE,56,1,{55,18},2,{MT_ALIEN_MINDHIVE2,MT_ALIEN_MINDHIVE3},2, {0}, false },
    { 59,110,"Human weapon +1",1000,47,RTS_PRODUCT_UPGRADE,59,0,{1,2},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 60,111,"Human weapon +2",2000,27,RTS_PRODUCT_UPGRADE,60,0,{59,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 61,112,"Human armor +1",1000,48,RTS_PRODUCT_UPGRADE,61,0,{1,2},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 62,113,"Human armor +2",2000,90,RTS_PRODUCT_UPGRADE,62,0,{61,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 63,114,"Human weapon +1",1000,80,RTS_PRODUCT_UPGRADE,63,0,{3,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 64,115,"Human weapon +2",2000,31,RTS_PRODUCT_UPGRADE,64,0,{63},1,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 65,116,"Human armor +1",1000,51,RTS_PRODUCT_UPGRADE,65,0,{3,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 66,117,"Human armor +2",2000,93,RTS_PRODUCT_UPGRADE,66,0,{65},1,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 67,118,"Human weapon +1",1000,82,RTS_PRODUCT_UPGRADE,67,0,{3,2},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 68,119,"Human weapon +2",2000,33,RTS_PRODUCT_UPGRADE,68,0,{67,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 69,120,"Human armor +1",1000,53,RTS_PRODUCT_UPGRADE,69,0,{3,2},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 70,121,"Human armor +2",2000,95,RTS_PRODUCT_UPGRADE,70,0,{69,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 71,122,"Human weapon +1",1000,81,RTS_PRODUCT_UPGRADE,71,0,{2,5},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 72,123,"Human weapon +2",2000,32,RTS_PRODUCT_UPGRADE,72,0,{71,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 73,124,"Human armor +1",1000,52,RTS_PRODUCT_UPGRADE,73,0,{2,5},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 74,125,"Human armor +2",2000,94,RTS_PRODUCT_UPGRADE,74,0,{73,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 75,126,"Human weapon +1",1000,64,RTS_PRODUCT_UPGRADE,75,0,{5,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 76,127,"Human weapon +2",2000,28,RTS_PRODUCT_UPGRADE,76,0,{75},1,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 77,128,"Human armor +1",1000,49,RTS_PRODUCT_UPGRADE,77,0,{5,4},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 78,129,"Human armor +2",2000,91,RTS_PRODUCT_UPGRADE,78,0,{77},1,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 79,130,"Human weapon +1",1000,83,RTS_PRODUCT_UPGRADE,79,0,{2,6},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 80,131,"Human weapon +2",2000,35,RTS_PRODUCT_UPGRADE,80,0,{4,79},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 81,132,"Human armor +1",1000,54,RTS_PRODUCT_UPGRADE,81,0,{2,6},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
    { 82,133,"Human armor +2",2000,96,RTS_PRODUCT_UPGRADE,82,0,{4,81},2,{MT_SCNCPOD,MT_SCNCPOD2},2, {0}, false },
};

static uint8_t *upgrade_value(int owner, const StaticProductDefinition *product, int *tier) {
    if (owner < 0 || owner >= DC_PLAYER_COUNT || !product || product->product_class != RTS_PRODUCT_UPGRADE) return NULL;
    static const struct { int row, type; } groups[] = {
        {30,8},{37,42},{41,10},{45,13},{49,11},{53,12},
        {59,0},{63,5},{67,2},{71,41},{75,3},{79,4}
    };
    for (unsigned i=0; i<sizeof(groups)/sizeof(*groups); ++i) {
        int offset=product->row_id-groups[i].row;
        if (offset<0 || offset>=4) continue;
        *tier=1+offset%2;
        return offset<2 ? &level.upgrades[groups[i].type][owner].weapon :
                          &level.upgrades[groups[i].type][owner].armor;
    }
    return NULL;
}

static int product_count(void) {
    return (int)(sizeof(DARK_COLONY_PRODUCTS) /
                 sizeof(DARK_COLONY_PRODUCTS[0]));
}

static uint16_t actor_id_for_product_type(int product_type) {
    switch (product_type) {
    case 16: return MT_EXCOPOD;
    case 17: return MT_BRRKPOD;
    case 18: return MT_ROBOPOD;
    case 19: return MT_ROBOPOD2;
    case 20: return MT_SCNCPOD;
    case 21: return MT_SCNCPOD2;
    case 22: return MT_RSCHPOD;
    case 28: return MT_ALIEN_MINDHIVE;
    case 29: return MT_ALIEN_WARHIVE;
    case 30: return MT_ALIEN_BRDRHIVE;
    case 31: return MT_ALIEN_BRDRHIVE2;
    case 32: return MT_ALIEN_MINDHIVE2;
    case 33: return MT_ALIEN_MINDHIVE3;
    case 34: return MT_ALIEN_RSCHIVE;
    default: return 0;
    }
}

static uint16_t unit_actor_id_for_product_type(int product_type) {
    switch (product_type) {
    case 0: return MT_TROOPER;
    case 1: return MT_TURRET_CARRIER;
    case 2: return MT_REAPER;
    case 3: return MT_THUNDERBOLT;
    case 4: return MT_CYBORG;
    case 5: return MT_SCOUT;
    case 6: return MT_EXPLOITER;
    case 43: return MT_SENTINEL;
    case 49: return MT_MEDI_CRAFT;
    case 14: return MT_SLUG;
    case  8: return MT_GREY;
    case 13: return MT_ORTU;
    case 9: return MT_XENOWORT;
    case 10: return MT_SY_DEMON;
    case 11: return MT_ATRIL;
    case 12: return MT_GORREM;
    case 44: return MT_SLOM;
    case 50: return MT_ZISP;
    default: return 0;
    }
}

uint16_t G_ModelActorIdForProduct(const StaticProductDefinition *product) {
    if (!product) return 0;
    if (product->product_class == RTS_PRODUCT_UPGRADE) return product->makers[0];
    if (product->product_class == RTS_PRODUCT_BUILDING)
        return actor_id_for_product_type(product->product_type);
    if (product->product_class == RTS_PRODUCT_UNIT)
        return unit_actor_id_for_product_type(product->product_type);
    return 0;
}

int G_ModelBuildingFrameForProduct(const StaticProductDefinition *product) {
    (void)product;
    return 0; /* All DC buildings initialize through mobjinfo[].spawnstate. */
}

int G_ModelBuildingStateForProduct(const gameinfo_t *game_info, const StaticProductDefinition *product) {
    if (!game_info || !game_info->states || !game_info->sprnames || !product) {
        return -1;
    }
    switch (product->product_type) {
    case DC_TYPE_EXO_CENTER:       return S_EXCOPOD_BUILD1;
    case DC_TYPE_BARRACKS:         return S_BRRKPOD_BUILD1;
    case DC_TYPE_ROBOT_FACTORY:    return S_ROBOPOD_BUILD1;
    case DC_TYPE_ROBOT_FACTORY_2:  return S_ROBOPOD2_BUILD1;
    case DC_TYPE_SCIENCE_POD:      return S_SCNCPOD_BUILD1;
    case DC_TYPE_SCIENCE_POD_2:    return S_SCNCPOD2_BUILD1;
    case DC_TYPE_RESEARCH_BAY:     return S_RSCHPOD_BUILD1;
    case DC_TYPE_MIND_HIVE:        return S_BIOHIV_BUILD1;
    case DC_TYPE_WAR_FOLD:         return S_WARHIVE_BUILD1;
    case DC_TYPE_GENE_SAC:         return S_BRDRHIV_BUILD1;
    case DC_TYPE_GENE_SAC_2:       return S_BRDRHIV2_BUILD1;
    case DC_TYPE_BREED_POD:        return S_MINDHIV_BUILD1;
    case DC_TYPE_BREED_POD_2:      return S_MNDHIV2_BUILD1;
    case DC_TYPE_NEUR_HIVE:        return S_RSCHIV_BUILD1;
    default:                       return -1;
    }
}

int G_ModelProductTrainingTimeMs(const StaticProductDefinition *product) {
    if (!product || product->product_class != RTS_PRODUCT_UNIT) return 0;
    /* Retail has no build timer: city ticker 0x413620 plays the produced
     * type's +0x98 release (<sprite>BUILDSTAND/BUILD<even facing>, loader
     * 0x438c95) and spawns when it ends. Native ticks are 1 + the remaining
     * frames' ((raw ? raw : 15) + 3) * 15 / 100 delays, 66 ms each, read from
     * the ANIM.DAT FIN files (test_production_release_times checks them). */
    static const uint8_t release_ticks[] = {
        [0] = 22,  /* TRSC, played by the Barracks release state itself. */
        [1] = 18,  /* TURR */  [2] = 11,  /* REAP */  [3] = 24,  /* BARR */
        [4] = 23,  /* SARG */  [5] = 29,  /* SCGM */  [6] = 9,   /* EXPL */
        [8] = 37,  /* GRAY */  [9] = 13,  /* XENO */  [10] = 18, /* SCYT */
        [11] = 23, /* ATRIL */ [12] = 39, /* PSYC */  [13] = 25, /* ORTU */
        [14] = 18, /* SLUG */  [43] = 23, /* ENGI */  [44] = 34, /* SLOM */
        [49] = 16, /* BEON */  [50] = 23, /* ZISP */
    };
    int type = product->product_type;
    /* The Trooper's 44-tic release animation is the delay; don't add it twice. */
    if (type == 0) return 1;
    if (type < 0 || type >= (int)(sizeof(release_ticks) / sizeof(release_ticks[0])) || !release_ticks[type])
        return 1;
    return release_ticks[type] * 66;
}

int G_ModelAlienProducts(StaticProductDefinition *out, int max_products) {
    if (!out || max_products <= 0) return 0;
    int count = 0;
    for (int i = 0; i < product_count() && count < max_products; ++i)
        if (DARK_COLONY_PRODUCTS[i].faction == 1) out[count++] = DARK_COLONY_PRODUCTS[i];
    return count;
}

int G_ModelGetProducts(const RtsGameModel *model, int owner,
                       StaticProductDefinition *out, int max_products) {
    (void)model;
    if (!out || max_products <= 0) return 0;
    int count = 0, race = DC_PlayerRace(owner);
    for (int i = 0; i < product_count() && count < max_products; ++i)
        if (DARK_COLONY_PRODUCTS[i].faction == race) out[count++] = DARK_COLONY_PRODUCTS[i];
    return count;
}

const StaticProductDefinition *G_ModelProductByUIId(const RtsGameModel *model, int ui_id) {
    (void)model;
    int count = product_count();
    for (int i = 0; i < count; ++i) {
        if (DARK_COLONY_PRODUCTS[i].ui_id == ui_id)
            return &DARK_COLONY_PRODUCTS[i];
    }
    return NULL;
}

const StaticProductDefinition *G_ModelProductByClassType(const RtsGameModel *model,
                                                         int product_class,
                                                         int product_type) {
    (void)model;
    int count = product_count();
    for (int i = 0; i < count; ++i) {
        if ((int)DARK_COLONY_PRODUCTS[i].product_class == product_class &&
            DARK_COLONY_PRODUCTS[i].product_type == product_type)
            return &DARK_COLONY_PRODUCTS[i];
    }
    return NULL;
}

static const StaticProductDefinition *product_by_row_id(int row_id) {
    int count = product_count();
    for (int i = 0; i < count; ++i) {
        if (DARK_COLONY_PRODUCTS[i].row_id == row_id)
            return &DARK_COLONY_PRODUCTS[i];
    }
    return NULL;
}

bool DC_ProductActorMatches(int actor, int required) {
    return actor == required || (actor == MT_SCNCPOD2 && required == MT_SCNCPOD) ||
        (actor == MT_ROBOPOD2 && required == MT_ROBOPOD) ||
        (actor == MT_ALIEN_MINDHIVE3 && required == MT_ALIEN_MINDHIVE2) ||
        (actor == MT_ALIEN_BRDRHIVE2 && required == MT_ALIEN_BRDRHIVE);
}

static bool dc_unit_is_ready(const mobj_t *unit, int owner) {
    if (!unit || P_MobjIsHidden(unit) || unit->owner != owner || unit->remove || unit->hp <= 0) {
        return false;
    }
    return unit->special.build_stage == DC_BUILD_UPGRADE || !gameinfo || !gameinfo->states || (unsigned)unit->core.state_id >= (unsigned)gameinfo->state_count || gameinfo->states[unit->core.state_id].group != DC_GROUP_BUILD;
}

const StaticProductDefinition *DC_PrerequisiteProduct(int row_id) { return product_by_row_id(row_id); }

/* A prerequisite is a catalog row: a standing building or an upgrade level. */
bool DC_PrerequisiteMet(int owner, int row_id) {
    const StaticProductDefinition *prereq = product_by_row_id(row_id);
    if (!prereq) return false;
    if (prereq->product_class == RTS_PRODUCT_UPGRADE) {
        int tier;
        uint8_t *value=upgrade_value(owner,prereq,&tier);
        return value && *value>=tier;
    }
    if (prereq->product_class != RTS_PRODUCT_BUILDING) return false;
    uint16_t actor_id = G_ModelActorIdForProduct(prereq);
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        if (dc_unit_is_ready(unit, owner) && DC_ProductActorMatches(unit->type_id, actor_id)) return true;
    }
    return false;
}

bool G_ModelProductAvailable(const RtsGameModel *model, int owner,
                             const StaticProductDefinition *product) {
    (void)model;
    if (!product || !DC_DependencyAllowed(owner, product->row_id)) {
        return false;
    }
    if (product->product_class == RTS_PRODUCT_UPGRADE) {
        int tier;
        uint8_t *value=upgrade_value(owner,product,&tier);
        if (!value || *value+1!=tier) return false;
    }
    for (int i = 0; i < product->prerequisite_count; ++i)
        if (!DC_PrerequisiteMet(owner, product->prerequisites[i])) return false;
    return true;
}

bool G_ModelProductAvailableForUnits(mobj_t *const *units, int unit_count,
                                     const StaticProductDefinition *product) {
    if (!units || unit_count < 0 || !product || !DC_DependencyAllowed(consoleplayer, product->row_id)) {
        return false;
    }
    if (product->product_class == RTS_PRODUCT_UPGRADE)
        return G_ModelProductAvailable(NULL,consoleplayer,product);
    for (int i = 0; i < product->prerequisite_count; ++i) {
        const StaticProductDefinition *prereq =
            product_by_row_id(product->prerequisites[i]);
        if (!prereq || prereq->product_class != RTS_PRODUCT_BUILDING) return false;
        uint16_t actor_id = G_ModelActorIdForProduct(prereq);
        bool found = false;
        for (int j = 0; j < unit_count; ++j) {
            if (!dc_unit_is_ready(units[j], consoleplayer) ||
                !DC_ProductActorMatches(units[j]->type_id, actor_id)) continue;
            found = true;
            break;
        }
        if (!found) return false;
    }
    return true;
}

/* The retail release channel (+0x24) is independent of the building's
 * main channel (+0x14). An ordinary mobj owns its FIN state lifetime. */
void A_DC_ProductionReady(mobj_t *release) {
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *producer = (mobj_t *)th;
        if (!producer->remove && producer->id == release->producer_id &&
            producer->production && producer->production->release_active) {
            producer->production->release_ready = true;
            break;
        }
    }
}

bool G_ModelStartProductionRelease(RtsGameModel *model, mobj_t *producer,
                                   const StaticProductDefinition *product,
                                   uint16_t actor_id) {
    (void)model;
    if (!producer || !producer->production || !product || product->product_class != RTS_PRODUCT_UNIT) {
        return false;
    }
    if (producer->production->queue_count > 0 && DC_TroopLimitReached(producer->owner)) {
        int *money = &level.player_resources[producer->owner][0];
        *money = *money <= INT_MAX - product->cost ? *money + product->cost : INT_MAX;
        G_RemoveProductionAt(producer, 0);
        return true;
    }
    if (producer->type_id != MT_BRRKPOD || actor_id != MT_TROOPER) {
        return false;
    }
    mobj_t *release = P_SpawnMobj(producer->core.position, MT_PRODUCTION_RELEASE);
    if (!release) return false;
    release->producer_id = producer->id;
    release->core.render_offset = producer->core.render_offset;
    release->core.angle = producer->core.angle;
    release->owner = producer->owner;
    release->team = producer->team;
    producer->production->release_active = true;
    producer->production->release_ready = false;
    producer->production->time_left_ms = 0;
    return true;
}

// EXP 0x425057, indexed by GAMESTAT queue and gate. Both infantry
// types appear at the cell center. FIN offsets place the release art.
static fixed2_t release_point(const mobj_t *producer, int actor)                                                                                                                  {
    ivec2_t origin = fixed2_cell(fixed3_xy(producer->core.position));
    ivec2_t delta  = {0};
    fixed3_t base;
    if (DC_BasePosition(producer->owner, &base)) {
        origin = ivec2_sub(fixed2_cell(fixed3_xy(base)), (ivec2_t){-2, 0});
    }
    switch (actor) {
    case MT_TROOPER:   case MT_GREY:
    case MT_SENTINEL:  case MT_SLOM:                       delta = (ivec2_t){ 0, -3}; break;
    case MT_EXPLOITER: case MT_SLUG:                       delta = (ivec2_t){-4,  0}; break;
    case MT_SCOUT:     case MT_ORTU:
    case MT_MEDI_CRAFT:case MT_ZISP:                       delta = (ivec2_t){-5, -1}; break;
    case MT_CYBORG:    case MT_GORREM:                     delta = (ivec2_t){-4,  3}; break;
    default:                                               delta = (ivec2_t){ 2,  3}; break;
    }
    return fixed2_cell_center(ivec2_add(origin, delta));
}

bool            DC_ExitReserved(ivec2_t cell, bool airborne)                                                                                                                      {
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *maker = (const mobj_t *)th;
        if (th->function != P_MobjThinker || maker->remove || maker->hp <= 0 || !maker->production) {
            continue;
        }
        const production_t *q = maker->production;
        if (q->release_active && ivec2_equal(q->cell, cell)) {
            const mobjtype_t *type = actor_type_by_id(q->actor_id);
            if (type && !!(type->traits & MF_FLY) == airborne) {
                return true;
            }
        }
    }
    return false;
}

// keep explicit orders intact. A hostile occupant can still pin the queue.
static bool     clear_gate(int owner, ivec2_t cell, bool air, uint16_t *crowd)                                                                                                    {
    mobj_t *unit = DC_Occupant(cell, air, false);
    if (!unit) {
        return L_Contains(&level, cell.x, cell.y) && (air || L_IsWalkable(&level, cell.x, cell.y));
    }
    if (unit->owner == owner && (unit->traits & MF_MOBILE) && !unit->waypoints.count && unit->harvest.phase == HARVEST_PHASE_NONE) {
        // EXP 0x41cc26 sends direction zero. A failed automatic sidestep
        // can keep the occupant waiting on a route through its own neighbors.
        if (crowd && unit->special.guard_order == DC_GUARD_YIELD && !unit->special.remaining && unit->movement.stuck_tics > 0) {
            ivec2_t delta = ivec2_sub(fixed2_cell(unit->movement.goal), cell);
            if (abs(delta.x) > 1 || abs(delta.y) > 1) {
                *crowd = 1;
                P_ClearMove(unit);
                unit->special.push = 0;
            }
        }
        if (!P_HasMoveOrder(unit)) {
            if (crowd && air) {
                *crowd = 1;
            }
            DC_RequestPush(unit, crowd && *crowd ? DC_PUSH_GATE : 0);
        }
    }
    return false;
}

static bool     release_blocked(const mobj_t *maker)                                                                                                                              {
    return maker->special.build_stage != DC_BUILD_IDLE && (maker->special.build_stage != DC_BUILD_UPGRADE || maker->special.build_turns);
}

// do_building_code 0x41c6ce visits the city slots before troops.
// a reused slot must take its first guard turn at its actual position
// in the scan, including when it draws a new heading.
void            DC_ReleaseUnits(void)                                                                                                                                             {
    enum { FIRST_SHIP = DC_CITY_SLOT_COUNT + 1, SLOTS = FIRST_SHIP + DC_SHIP_LIMIT };
    mobj_t *releases[DC_PLAYER_COUNT][SLOTS] = {0};
    int     ships[DC_PLAYER_COUNT]           = {0};
    for (thinker_t *p = thinkercap.next; p != &thinkercap; p = p->next) {
        mobj_t *unit = (mobj_t *)p;
        if (p->function != P_MobjThinker || unit->remove || unit->hp <= 0 || unit->owner >= DC_PLAYER_COUNT) {
            continue;
        }
        int                 team = unit->owner;
        const production_t *q    = unit->production;
        if (unit->type_id == MT_DROPSHIP) {
            if (unit->drop.stage >= DC_SHIP_BUILD_IN) {
                releases[team][DC_CITY_SLOT_COUNT] = unit;
            } else if (ships[team] < DC_SHIP_LIMIT) {
                releases[team][FIRST_SHIP + ships[team]++] = unit;
            }
        } else if (q && q->release_active && q->actor_id != MT_TROOPER && q->time_left_ms <= WORLD_CLOCK_MS && !release_blocked(unit)) {
            int slot = DC_ModuleSlot(unit->type_id);
            if (slot >= 0) {
                releases[team][slot] = unit;
            }
        }
    }
    for (int team = 0; team < DC_PLAYER_COUNT; ++team) {
        for (int slot = 0; slot < FIRST_SHIP + ships[team]; ++slot) {
            mobj_t *unit = releases[team][slot];
            if (!unit) {
                continue;
            }
            if (slot < DC_CITY_SLOT_COUNT) {
                G_ReleaseProduct(unit);
            } else {
                fixed3_t before = unit->core.position;
                DC_AdvanceAnimation(unit);
                DC_TickDropship(unit);
                unit->core.momentum = fixed3_sub(unit->core.position, before);
            }
        }
    }
}

void            G_ProductionBegin(int elapsed_ms)                                                                                                                                 {
    DC_RunPurchases();
    int64_t clock  = (int64_t)leveltime * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    int64_t before = ((int64_t)leveltime - 1) * 1000 / (WORLD_CLOCK_MS * RTS_TICRATE);
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        mobj_t *maker = (mobj_t *)th;
        if (th->function != P_MobjThinker || maker->remove || maker->hp <= 0 || !maker->production) {
            continue;
        }
        production_t *q = maker->production;
        if (!q->queue_count || q->product_class != RTS_PRODUCT_UNIT) {
            continue;
        }
        if (q->queue_count == 1 && q->release_active) {
            maker->special.crowded_gate = 0;
        }
        // do_building owns this slot until its ship clears the exit.
        // orders are paid as soon as the prerequisite becomes available.
        if (release_blocked(maker)) {
            if (!q->release_active) {
                q->time_left_ms = q->time_ms + elapsed_ms;
            }
            continue;
        }
        if (!q->release_active) {
            // a batch larger than the eight neighbors cannot fit around the exit.
            // once a chain is needed, keep it through the last release.
            const mobjtype_t *type  = actor_type_by_id(q->actor_id);
            uint16_t         *crowd = q->queue_count > 8 || maker->special.crowded_gate ? &maker->special.crowded_gate : NULL;
            q->cell = fixed2_cell(release_point(maker, q->actor_id));
            if (!type || !clear_gate(maker->owner, q->cell, (type->traits & MF_FLY) != 0, crowd)) {
                q->blocked      = true;
                q->time_left_ms = q->time_ms + elapsed_ms;
                continue;
            }
            if (DC_TroopLimitReached(maker->owner)) {
                const StaticProductDefinition *product = G_ModelProductByClassType(NULL, q->product_class, q->product_type);
                G_ModelStartProductionRelease(NULL, maker, product, q->actor_id);
                continue;
            }
            q->blocked = false;
            if (q->actor_id == MT_TROOPER) {
                continue;
            }
            q->release_active = true;
            // the city sees a new command on its following world turn
            q->time_left_ms += WORLD_CLOCK_MS;
            if (elapsed_ms < WORLD_CLOCK_MS) {
                continue;
            }
        }
        if (q->actor_id != MT_TROOPER && !q->release_ready) {
            int advance = elapsed_ms >= WORLD_CLOCK_MS ? elapsed_ms : (int)(clock - before) * WORLD_CLOCK_MS;
            q->time_left_ms  = advance >= q->time_left_ms ? 0 : q->time_left_ms - advance;
            q->release_ready = !q->time_left_ms;
        }
    }
}

bool            G_ModelSpecialReleaseSpawnPoint(const RtsGameModel *model, const mobj_t *producer, const StaticProductDefinition *product, const mobj_t *new_unit, fixed2_t *out) {
    (void)model;
    if (!producer || !product || !new_unit || !out || product->product_class != RTS_PRODUCT_UNIT) {
        return false;
    }
    *out = release_point(producer, new_unit->type_id);
    return clear_gate(producer->owner, fixed2_cell(*out), (new_unit->traits & MF_FLY) != 0, NULL);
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

    append_ui_script(dst, dst_size, "ui dark-colony 1\n");
    append_ui_script(dst, dst_size, "x 520 y 464 text \"P-7 %d\"\n",
                     snapshot->player_resources[consoleplayer][0]);

    uint16_t selected_type = 0;
    for (int i = 0; i < snapshot->unit_count; ++i) {
        if (snapshot->units[i].selected && snapshot->units[i].owner == consoleplayer &&
            (snapshot->units[i].traits & RTS_RENDER_TRAIT_SELECTABLE) != 0 &&
            (snapshot->units[i].traits & RTS_RENDER_TRAIT_MOBILE) == 0 &&
            snapshot->units[i].type_id >= MT_EXCOPOD) {
            selected_type = snapshot->units[i].type_id;
            break;
        }
    }
    if (selected_type == 0)
        selected_type = DC_PlayerRace(consoleplayer) ? MT_ALIEN_MINDHIVE : MT_EXCOPOD;

    int slot = 0;
    int available_product_count = product_count();
    for (int i = 0; i < available_product_count; ++i) {
        const StaticProductDefinition *product = &DARK_COLONY_PRODUCTS[i];
        if (product->faction != DC_PlayerRace(consoleplayer)) continue;
        bool this_maker = false;
        for (int m = 0; m < product->maker_count; ++m) {
            if (product->makers[m] == (int)selected_type) {
                this_maker = true;
                break;
            }
        }
        if (!this_maker) continue;

        int col = slot % 3;
        int row = slot / 3;
        slot++;
        int button_x = 516 + col * 36;
        int button_y = 92 + row * 42;
        bool available = G_ModelProductAvailable(model, consoleplayer, product);
        append_ui_script(dst, dst_size,
                         "x %d y %d btn %d enabled %d pic %d\n",
                         button_x, button_y, product->ui_id, available ? 1 : 0,
                         product->icon_frame);
        append_ui_script(dst, dst_size,
                         "x %d y %d text \"%s %d\"\n",
                         button_x + 8, button_y + 34, product->label, product->cost);
    }
}

/* ── interactive production simulation (raw mobj_t arrays, not RtsGameModel) ── */

int         DC_ModuleSlot(int actor_id)                                                                               {
    switch (actor_id) {
    case MT_EXCOPOD:         case MT_ALIEN_MINDHIVE:  return DC_CITY_CENTER;
    case MT_BRRKPOD:         case MT_ALIEN_WARHIVE:   return DC_CITY_BARRACKS;
    case MT_ROBOPOD:         case MT_ROBOPOD2:
    case MT_ALIEN_BRDRHIVE:  case MT_ALIEN_BRDRHIVE2: return DC_CITY_FACTORY;
    case MT_SCNCPOD:         case MT_SCNCPOD2:
    case MT_ALIEN_MINDHIVE2: case MT_ALIEN_MINDHIVE3: return DC_CITY_SCIENCE;
    case MT_RSCHPOD:         case MT_ALIEN_RSCHIVE:   return DC_CITY_RESEARCH;
    default:                                          return -1;
    }
}

// all city modules share the authored FIN origin, including a new base
static bool dc_build_city_module(int owner, fixed3_t base, const StaticProductDefinition *product, uint16_t actor_id) {
    int slot = DC_ModuleSlot(actor_id);
    if (slot < 0) {
        return false;
    }
    mobj_t *previous = NULL;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) {
            continue;
        }
        mobj_t *obj = (mobj_t *)th;
        if (obj->team != owner || obj->remove || obj->hp <= 0) {
            continue;
        }
        if (DC_ProductActorMatches(obj->type_id, actor_id)) {
            return false;
        }
        if (actor_id != obj->type_id && DC_ProductActorMatches(actor_id, obj->type_id)) {
            previous = obj;
        }
    }
    ivec2_t  offset   = DC_CitySlotOffset(slot);
    ivec2_t  delta    = ivec2_scale(ivec2_sub(offset, DC_CitySlotOffset(DC_CITY_CENTER)), 8 * 256);
    fixed3_t position = fixed3_add(base, (fixed3_t){delta.x, delta.y, 0});
    mobj_t  *building = P_SpawnMobj(position, actor_id);
    if (!building) {
        return false;
    }
    DC_AssignTeam(building, owner);
    building->native_type_id     = product->product_type;
    building->core.render_offset = (ivec2_t){-offset.x, -offset.y};
    int state = G_ModelBuildingStateForProduct(gameinfo, product);
    if (state > 0) {
        P_SetMobjState(building, state);
        DC_StartConstruction(building, previous);
    }
    if (previous) {
        // Sync_Building only resets the queue when creating an empty slot.
        building->production = previous->production;
        previous->production = NULL;
        memcpy(building->special.seen_city, previous->special.seen_city, sizeof(building->special.seen_city));
        P_RemoveMobj(previous);
    }
    return true;
}

bool        G_ModelEnqueueProduction(mobj_t *producer, const StaticProductDefinition *product, uint16_t actor_id)     {
    if (!producer || !product || actor_id == 0) {
        return false;
    }
    if (product->product_class == RTS_PRODUCT_UPGRADE) {
        int tier;
        uint8_t *value = upgrade_value(producer->owner, product, &tier);
        if (!value || *value + 1 != tier) {
            return false;
        }
        *value = tier;
        return true;
    }
    if (product->product_class == RTS_PRODUCT_BUILDING) {
        return dc_build_city_module(producer->owner, producer->core.position, product, actor_id);
    }
    // DEPEND chooses the purchase prerequisites. GAMESTAT column 20 assigns
    // aircraft to the center's queue and heavy infantry to the research bay.
    int slot = -1;
    switch (actor_id) {
    case MT_SCOUT: case MT_ORTU: case MT_MEDI_CRAFT: case MT_ZISP: slot = DC_CITY_CENTER;   break;
    case MT_CYBORG: case MT_GORREM:                                 slot = DC_CITY_RESEARCH; break;
    default: break;
    }
    if (slot >= 0) {
        int type = DC_CityActor(DC_PlayerRace(producer->owner), slot);
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function == P_MobjThinker && unit->type_id == type && dc_unit_is_ready(unit, producer->owner)) {
                producer = unit;
                break;
            }
        }
        if (producer->type_id != type) {
            return false;
        }
    }
    production_t *production = P_EnsureMobjProduction(producer);
    if (!production) {
        return false;
    }
    if (production->queue_count > 0) {
        if (!G_QueueAllowsProduct(production, product)) {
            return false;
        }
        production->pending[production->queue_count - 1] = (productionitem_t){actor_id, RTS_PRODUCT_UNIT, product->product_type, G_ModelProductTrainingTimeMs(product)};
        production->queue_count++;
        return true;
    }
    producer->special.crowded_gate = 0;
    production->actor_id           = actor_id;
    production->product_class      = RTS_PRODUCT_UNIT;
    production->product_type       = product->product_type;
    production->queue_count        = 1;
    production->time_ms            = G_ModelProductTrainingTimeMs(product);
    production->time_left_ms       = production->time_ms;
    production->release_active     = false;
    production->release_ready      = false;
    return true;
}

static bool build_product(mobj_t *producer, const StaticProductDefinition *product, bool paid)                        {
    if (!producer || !product || producer->remove || producer->hp <= 0 || producer->owner >= RTS_MODEL_MAX_PLAYERS || !G_ModelProductAvailable(NULL, producer->owner, product) || (!paid && level.player_resources[producer->owner][0] < product->cost)) {
        return false;
    }
    for (int i = 0; i < product->maker_count; ++i) {
        if (!DC_ProductActorMatches(producer->type_id, product->makers[i])) {
            continue;
        }
        if (!G_ModelEnqueueProduction(producer, product, G_ModelActorIdForProduct(product))) {
            return false;
        }
        if (!paid) {
            level.player_resources[producer->owner][0] -= product->cost;
        }
        return true;
    }
    return false;
}

/* the EXP make_building handler at 0x427586 takes a team and a slot */
static bool build_base(int owner, const StaticProductDefinition *product)                                             {
    fixed3_t base = {0};
    return product->faction == DC_PlayerRace(owner) && G_ModelProductAvailable(NULL, owner, product) && DC_BasePosition(owner, &base) && dc_build_city_module(owner, base, product, G_ModelActorIdForProduct(product));
}

bool        G_PlayerBuildProduct(mobj_t *producer, const StaticProductDefinition *product)                            {
    if (producer) {
        return build_product(producer, product, false);
    }
    if (!product || (product->row_id != DC_DEPEND_EXO_CENTER && product->row_id != DC_DEPEND_MIND_HIVE) || (unsigned)consoleplayer >= DC_PLAYER_COUNT || level.player_resources[consoleplayer][0] < product->cost || !build_base(consoleplayer, product)) {
        return false;
    }
    level.player_resources[consoleplayer][0] -= product->cost;
    return true;
}

void        DC_SelectPurchase(int owner, int ui_id, bool refund)                                                      {
    const StaticProductDefinition *product = G_ModelProductByUIId(NULL, ui_id);
    if ((unsigned)owner >= DC_PLAYER_COUNT || !product || product->faction != DC_PlayerRace(owner) || (unsigned)product->row_id >= DC_DEPEND_ROWS) {
        return;
    }
    uint8_t *quantity = &level.purchases[owner][product->row_id].selected;
    int     *money    = &level.player_resources[owner][0];
    if (refund) {
        if (*quantity) {
            --*quantity;
            *money = *money <= INT_MAX - product->cost ? *money + product->cost : INT_MAX;
        }
        return;
    }
    /* 0x430075..0x4300bc: fifty units, one building/research purchase. */
    int limit = product->product_class == RTS_PRODUCT_UNIT ? 50 : 1;
    if (*quantity + level.purchases[owner][product->row_id].queued >= limit || *money < product->cost || !G_ModelProductAvailable(NULL, owner, product)) {
        return;
    }
    if (product->product_class == RTS_PRODUCT_BUILDING) {
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            const mobj_t *actor = (mobj_t *)th;
            if (th->function == P_MobjThinker && !actor->remove && actor->hp > 0 && actor->owner == owner && DC_ProductActorMatches(actor->type_id, G_ModelActorIdForProduct(product))) {
                return;
            }
        }
    }
    ++*quantity;
    *money -= product->cost;
}

void        DC_SubmitPurchases(int owner)                                                                             {
    if ((unsigned)owner >= DC_PLAYER_COUNT) {
        return;
    }
    for (int row = 0; row < DC_DEPEND_ROWS; ++row) {
        unsigned quantity = level.purchases[owner][row].selected;
        if (quantity + level.purchases[owner][row].queued > 50) {
            continue;
        }
        level.purchases[owner][row].queued   += quantity;
        level.purchases[owner][row].selected  = 0;
    }
    DC_RunPurchases();
}

void        DC_RunPurchases(void)                                                                                     {
    /* 0x434c64 consumes queued products in DEPEND row order. Most
     * ticks have no pending purchases, so skip empty rows before lookup. */
    for (int owner = 0; owner < DC_PLAYER_COUNT; ++owner) {
        for (int row = 0; row < DC_DEPEND_ROWS; ++row) {
            uint8_t *quantity = &level.purchases[owner][row].queued;
            if (!*quantity) {
                continue;
            }
            const StaticProductDefinition *product = product_by_row_id(row);
            if (!product) {
                continue;
            }
            if (row == DC_DEPEND_EXO_CENTER || row == DC_DEPEND_MIND_HIVE) {
                /* a paid order from a save can already have a matching city */
                if (!build_base(owner, product)) {
                    int *money = &level.player_resources[owner][0];
                    *money = *money <= INT_MAX - product->cost ? *money + product->cost : INT_MAX;
                }
                --*quantity;
                continue;
            }
            while (*quantity) {
                mobj_t *producer = G_FindProducer(owner, product);
                if (!producer || !build_product(producer, product, true)) {
                    break;
                }
                --*quantity;
            }
        }
    }
}

/* the driver and the headless model share the FIN release, occupancy
 * and retry paths. The caller refreshes its borrowed list after a spawn. */
bool G_ModelUpdateProduction(level_t *map, mobj_t *const *units, int *unit_count, int elapsed_ms) {
    return map == &level && units && unit_count && G_ProductionTicker(elapsed_ms);
}

bool G_ModelProducerHasTech(const mobj_t *producer, const StaticProductDefinition *product) {
    (void)producer; (void)product;
    return true;
}

int G_ModelRadarLevel(int owner) {
    (void)owner;
    return 2;
}
