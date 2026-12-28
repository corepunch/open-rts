#define _DEFAULT_SOURCE
#include "engine.h"
#include "dark-reign.h"
#include "info.h"

#include <stdio.h>
#include <string.h>
#include <stdarg.h>

typedef struct {
    StaticProductDefinition product;
    int training_seconds;
} dr_product_row_t;

static const dr_product_row_t DARK_REIGN_FG_PRODUCTS[] = {
#define BUILD(ui_, label_, cost_, type_, p0_, p1_, seconds_) \
    { { (ui_), (ui_), (label_), (cost_), 0, RTS_PRODUCT_BUILDING, (type_), 0, \
      { (p0_), (p1_) }, ((p1_) == 0 ? ((p0_) == 0 ? 0 : 1) : 2), { MT_FG_CONSTRUCTION_CREW }, 1, {0}, false }, (seconds_) }
#define UNIT(ui_, label_, cost_, type_, p0_, p1_, m0_, m1_, seconds_) \
    { { (ui_), (ui_), (label_), (cost_), 0, RTS_PRODUCT_UNIT, (type_), 0, \
      { (p0_), (p1_) }, ((p1_) == 0 ? ((p0_) == 0 ? 0 : 1) : 2), \
      { (m0_), (m1_) }, ((m1_) == 0 ? 1 : 2), {0}, false }, (seconds_) }
/* Three SetPrereqs (an HQ tier on top of a factory and a facility). */
#define UNIT3(ui_, label_, cost_, type_, p0_, p1_, p2_, m0_, m1_, seconds_) \
    { { (ui_), (ui_), (label_), (cost_), 0, RTS_PRODUCT_UNIT, (type_), 0, \
      { (p0_), (p1_), (p2_) }, 3, { (m0_), (m1_) }, 2, {0}, false }, (seconds_) }
/* An IsUpgradeOf building: bought on the building it replaces (SetMaker()
 * is empty in BUILD.TXT; the old tier stands in as maker). */
#define UPGRADE(ui_, label_, cost_, type_, p0_, p1_, from_, seconds_) \
    { { (ui_), (ui_), (label_), (cost_), 0, RTS_PRODUCT_BUILDING, (type_), 0, \
      { (p0_), (p1_) }, ((p1_) == 0 ? ((p0_) == 0 ? 0 : 1) : 2), { (from_) }, 1, {0}, false }, (seconds_) }
#define BUILD_IMP(ui_, label_, cost_, type_, p0_, p1_, seconds_) \
    { { (ui_), (ui_), (label_), (cost_), 0, RTS_PRODUCT_BUILDING, (type_), 0, \
      { (p0_), (p1_) }, ((p1_) == 0 ? ((p0_) == 0 ? 0 : 1) : 2), { MT_IMP_CONSTRUCTION_CREW }, 1, {0}, false }, (seconds_) }
    BUILD(10001, "FG HQ 1", 750, 10001, 0, 0, 22),
    UPGRADE(10002, "FG HQ 2", 1000, 10002, 10004, 10006, MT_FG_HQ1, 30),
    UPGRADE(10003, "FG HQ 3", 1250, 10003, 10005, 10007, MT_FG_HQ2, 37),
    BUILD(10004, "Barracks", 1500, 10004, 10001, 0, 45),
    UPGRADE(10005, "Advanced Barracks", 750, 10005, 10002, 0, MT_FG_BARRACKS, 23),
    BUILD(10006, "Vehicle Factory", 2200, 10006, 10001, 0, 66),
    UPGRADE(10007, "Advanced Vehicle Factory", 2500, 10007, 10002, 0, MT_FG_VEHICLE_FACTORY, 75),
    BUILD(10008, "Field Hospital", 500, 10008, 10004, 0, 15),
    BUILD(10009, "Repair Bay", 800, 10009, 10006, 0, 24),
    BUILD(10010, "Camera Tower", 200, 10010, 10002, 0, 6),
    BUILD(10011, "Rearming Deck", 1000, 10011, 10003, 0, 30),
    BUILD(10012, "Anti-Air Site", 1000, 10012, 10002, 0, 30),
    BUILD(10013, "Guard Tower", 500, 10013, 10001, 0, 22),
    BUILD(10014, "Advanced Guard Tower", 1700, 10014, 10002, 0, 51),
    BUILD(10015, "Phase Factory 1", 1200, 10015, 10001, 0, 36),
    UPGRADE(10016, "Phase Factory 2", 1200, 10016, 10002, 0, MT_FG_PHASE_FACTORY_1, 36),
    BUILD(10019, "Life Plant", 2500, 10019, 0, 0, 37),
    BUILD(10020, "Power Plant", 2000, 10020, 0, 0, 30),
    BUILD(10040, "Small Horizontal Bridge", 100, 10040, 0, 0, 3),
    BUILD(10041, "Small Vertical Bridge", 100, 10041, 0, 0, 3),
    BUILD(10042, "Small Centre Bridge", 150, 10042, 0, 0, 5),
    { { 11, 11, "Construction Rig", 300, 0, RTS_PRODUCT_UNIT, 11, 0,
      { 10001 }, 1, { MT_FG_HQ1, MT_FG_HQ2, MT_FG_HQ3 }, 3, {0}, false }, 9 },
    UNIT(9, "Raider", 150, 9, 10004, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 5),
    UNIT(10, "Mercenary", 300, 10, 10004, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 9),
    UNIT(8, "Sniper", 700, 8, 10005, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 21),
    UNIT(6, "Scout", 300, 6, 10004, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 9),
    UNIT(7, "Medic", 500, 7, 10004, 10008, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 15),
    UNIT(3, "Saboteur", 800, 3, 10005, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 24),
    UNIT(2, "Mechanic", 500, 2, 10004, 10009, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 15),
    UNIT(5, "Martyr", 600, 5, 10004, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 18),
    UNIT(4, "Spy", 1000, 4, 10005, 0, MT_FG_BARRACKS, MT_FG_ADV_BARRACKS, 30),
    UNIT(1, "Spider Bike", 500, 1, 10006, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 15),
    UNIT(15, "RAT", 450, 15, 10006, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 14),
    UNIT(20, "Skirmish Tank", 600, 20, 10006, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 18),
    UNIT(17, "Tank Hunter", 700, 17, 10006, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 21),
    UNIT(21, "Phase Tank", 600, 21, 10006, 10015, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 18),
    UNIT(12, "Flak Jack", 500, 12, 10002, 10006, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 15),
    UNIT(16, "Triple Rail Tank", 1300, 16, 10007, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 39),
    UNIT(19, "Hellstorm Artillery", 1100, 19, 10007, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 33),
    UNIT(23, "Sky Bike", 800, 23, 10006, 10011, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 24),
    UNIT(24, "Outrider", 1400, 24, 10006, 10011, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 42),
    UNIT3(18, "Shockwave", 4000, 18, 10006, 10003, 10016, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 120),
    UNIT(30, "Water Contaminator", 10000, 30, 10007, 10003, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 150),
    UNIT(13, "Freighter", 1000, 13, 10006, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 30),
    UNIT(14, "Hover Freighter", 1500, 14, 10007, 0, MT_FG_VEHICLE_FACTORY, MT_FG_ADV_VEHICLE_FACTORY, 45),
    /* --- Imperium buildings (BUILD.TXT costs/prereqs, maker = Imp rig) --- */
    BUILD_IMP(11001, "Imp HQ 1", 750, 11001, 0, 0, 22),
    UPGRADE(11002, "Imp HQ 2", 1000, 11002, 11004, 11006, MT_IMP_HQ1, 30),
    UPGRADE(11003, "Imp HQ 3", 1250, 11003, 11005, 11007, MT_IMP_HQ2, 37),
    BUILD_IMP(11004, "Imp Training Facility", 1500, 11004, 11001, 0, 45),
    UPGRADE(11005, "Imp Advanced Training", 750, 11005, 11002, 0, MT_IMP_BARRACKS, 23),
    BUILD_IMP(11006, "Imp Assembly Plant", 2200, 11006, 11001, 0, 66),
    UPGRADE(11007, "Imp Advanced Assembly", 2500, 11007, 11002, 0, MT_IMP_VEHICLE_FACTORY, 75),
    BUILD_IMP(11009, "Imp Field Hospital", 500, 11009, 11004, 0, 15),
    BUILD_IMP(11010, "Imp Repair Station", 800, 11010, 11006, 0, 24),
    BUILD_IMP(11011, "Imp Camera Tower", 200, 11011, 11002, 0, 6),
    BUILD_IMP(11012, "Imp Rearming Deck", 1000, 11012, 11003, 0, 30),
    BUILD_IMP(11013, "Imp Air Defense", 1000, 11013, 11002, 0, 30),
    BUILD_IMP(11014, "Imp Guard Tower", 500, 11014, 11001, 0, 22),
    BUILD_IMP(11015, "Imp Neutron Accelerator", 1700, 11015, 11002, 0, 51),
    BUILD_IMP(11008, "Imp Temporal Gate", 1800, 11008, 11002, 0, 54),
    BUILD_IMP(11021, "Imp Rift Creator", 8000, 11021, 11003, 11008, 240),
    BUILD_IMP(11040, "Imp Small Horizontal Bridge", 100, 11040, 0, 0, 3),
    BUILD_IMP(11041, "Imp Small Vertical Bridge", 100, 11041, 0, 0, 3),
    BUILD_IMP(11042, "Imp Small Centre Bridge", 150, 11042, 0, 0, 5),
    BUILD_IMP(11019, "Imp Launch Pad", 2500, 11019, 0, 0, 45),
    BUILD_IMP(11020, "Imp Power Generator", 2000, 11020, 0, 0, 30),
    { { 1005, 1005, "Imp Construction Rig", 300, 0, RTS_PRODUCT_UNIT, 1005, 0,
      { 11001 }, 1, { MT_IMP_HQ1, MT_IMP_HQ2, MT_IMP_HQ3 }, 3, {0}, false }, 9 },
    UNIT(1002, "Guardian", 150, 1002, 11004, 0, MT_IMP_BARRACKS, MT_IMP_ADV_BARRACKS, 5),
    UNIT(1003, "Bion", 350, 1003, 11004, 0, MT_IMP_BARRACKS, MT_IMP_ADV_BARRACKS, 11),
    UNIT(1004, "Exterminator", 500, 1004, 11005, 0, MT_IMP_BARRACKS, MT_IMP_ADV_BARRACKS, 15),
    UNIT(1001, "Imp Spy", 1000, 1001, 11005, 0, MT_IMP_BARRACKS, MT_IMP_ADV_BARRACKS, 30),
    UNIT(1010, "Scout Tank", 500, 1010, 11006, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 15),
    UNIT(1009, "Invader Transport", 600, 1009, 11006, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 18),
    UNIT(1011, "Plasma Tank", 700, 1011, 11006, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 21),
    UNIT(1008, "Amper", 500, 1008, 11006, 11009, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 15),
    UNIT(1013, "Imp MAD", 800, 1013, 11006, 11002, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 24),
    UNIT(1019, "Recon Drone", 400, 1019, 11006, 11002, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 12),
    UNIT(1015, "Shredder", 700, 1015, 11006, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 21),
    UNIT(1014, "Hostage Taker", 600, 1014, 11007, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 18),
    UNIT(1012, "Tachyon Tank", 1500, 1012, 11007, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 45),
    UNIT(1017, "S.C.A.R.A.B.", 1300, 1017, 11007, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 39),
    UNIT3(1020, "Cyclone", 1500, 1020, 11006, 11012, 11003, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 45),
    UNIT3(1018, "Sky Fortress", 2500, 1018, 11006, 11012, 11003, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 75),
    UNIT(1016, "Imp Contaminator", 10000, 1016, 11007, 11003, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 150),
    UNIT(1006, "Imp Freighter", 1000, 1006, 11006, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 30),
    UNIT(1007, "Imp Hover Freighter", 1500, 1007, 11007, 0, MT_IMP_VEHICLE_FACTORY, MT_IMP_ADV_VEHICLE_FACTORY, 45),
#undef BUILD
#undef BUILD_IMP
#undef UPGRADE
#undef UNIT
#undef UNIT3
};

static int product_count(void) {
    return (int)(sizeof(DARK_REIGN_FG_PRODUCTS) / sizeof(*DARK_REIGN_FG_PRODUCTS));
}

static const dr_product_row_t *product_row_for(const StaticProductDefinition *product) {
    if (!product) return NULL;
    for (int i = 0; i < product_count(); ++i) {
        const dr_product_row_t *row = &DARK_REIGN_FG_PRODUCTS[i];
        if (row->product.ui_id == product->ui_id &&
            row->product.product_type == product->product_type &&
            row->product.product_class == product->product_class) return row;
    }
    return NULL;
}

bool DR_ProductInTech(int type) {
    const dr_mission_t *mission = level.mission;
    if (!mission) return true;
    for (int i = 0; i < mission->product_count; ++i)
        if (mission->products[i].type == type)
            return mission->products[i].tech_level <= mission->tech_level;
    return false;
}

static uint16_t actor_for_native_type(int native_type) {
    /* The Imperium towers' BUILD.TXT types stand up as UNITS.TXT turrets. */
    switch (native_type) {
    case ACTOR_IMP_AA_BUILDING: native_type = ACTOR_IMP_AA_SITE; break;
    case ACTOR_IMP_GUARD_TOWER_BUILDING: native_type = ACTOR_IMP_GUARD_TOWER; break;
    case ACTOR_IMP_ADVANCED_GUARD_TOWER_BUILDING: native_type = ACTOR_IMP_ADVANCED_GUARD_TOWER; break;
    }
    for (int i = 1; i < NUMMOBJTYPES; ++i)
        if (mobjinfo[i].doomednum == native_type) return (uint16_t)i;
    return MT_NULL;
}

uint16_t G_ModelActorIdForProduct(const StaticProductDefinition *product) {
    return product ? actor_for_native_type(product->product_type) : MT_NULL;
}

int G_ModelBuildingFrameForProduct(const StaticProductDefinition *product) {
    (void)product;
    return 0;
}

int G_ModelBuildingStateForProduct(const gameinfo_t *game_info,
                                  const StaticProductDefinition *product) {
    (void)game_info; (void)product;
    return -1;
}

int G_ModelProductTrainingTimeMs(const StaticProductDefinition *product) {
    const dr_product_row_t *row = product_row_for(product);
    return row ? row->training_seconds * 1000 : 0;
}

int G_ModelGetProducts(const RtsGameModel *model, int owner,
                       StaticProductDefinition *out, int max_products) {
    (void)model; (void)owner;
    if (!out || max_products <= 0) return 0;
    int count = product_count();
    if (count > max_products) count = max_products;
    for (int i = 0; i < count; ++i) out[i] = DARK_REIGN_FG_PRODUCTS[i].product;
    return count;
}

const StaticProductDefinition *G_ModelProductByUIId(const RtsGameModel *model, int ui_id) {
    (void)model;
    int count = product_count();
    for (int i = 0; i < count; ++i) {
        if (DARK_REIGN_FG_PRODUCTS[i].product.ui_id == ui_id)
            return &DARK_REIGN_FG_PRODUCTS[i].product;
    }
    return NULL;
}

const StaticProductDefinition *G_ModelProductByClassType(const RtsGameModel *model,
                                                         int product_class,
                                                         int product_type) {
    (void)model;
    int count = product_count();
    for (int i = 0; i < count; ++i) {
        if ((int)DARK_REIGN_FG_PRODUCTS[i].product.product_class == product_class &&
            DARK_REIGN_FG_PRODUCTS[i].product.product_type == product_type)
            return &DARK_REIGN_FG_PRODUCTS[i].product;
    }
    return NULL;
}

/* OpenDR upgrades retain the producer's base prerequisite. Our upgraded
 * buildings have separate mobj types, so include their lower tiers here. */
static bool has_prerequisite(const RtsGameModel *model, int owner, int type) {
    if (G_ModelHasActorType(model, owner, actor_for_native_type(type))) return true;
    switch (type) {
    case 10001:
        if (G_ModelHasActorType(model, owner, MT_FG_HQ2)) return true;
        /* fall through */
    case 10002: return G_ModelHasActorType(model, owner, MT_FG_HQ3);
    case 10004: return G_ModelHasActorType(model, owner, MT_FG_ADV_BARRACKS);
    case 10006: return G_ModelHasActorType(model, owner, MT_FG_ADV_VEHICLE_FACTORY);
    case 10015: return G_ModelHasActorType(model, owner, MT_FG_PHASE_FACTORY_2);
    case 11001:
        if (G_ModelHasActorType(model, owner, MT_IMP_HQ2)) return true;
        /* fall through */
    case 11002: return G_ModelHasActorType(model, owner, MT_IMP_HQ3);
    case 11004: return G_ModelHasActorType(model, owner, MT_IMP_ADV_BARRACKS);
    case 11006: return G_ModelHasActorType(model, owner, MT_IMP_ADV_VEHICLE_FACTORY);
    default: return false;
    }
}

bool DR_PrerequisiteMet(int owner, int id) { return has_prerequisite(NULL, owner, id); }

bool G_ModelProductAvailable(const RtsGameModel *model, int owner,
                             const StaticProductDefinition *product) {
    if (!product || !DR_ProductInTech(product->ui_id)) return false;
    for (int i = 0; i < product->prerequisite_count; ++i) {
        if (!has_prerequisite(model, owner, product->prerequisites[i]))
            return false;
    }
    if (product->maker_count <= 0) return true;
    for (int i = 0; i < product->maker_count; ++i) {
        if (G_ModelHasActorType(model, owner,
                                (uint16_t)product->makers[i]))
            return true;
    }
    return false;
}

/* The product an IsUpgradeOf building becomes, bought on itself. */
static bool is_upgrade(const StaticProductDefinition *product) {
    return product && product->product_class == RTS_PRODUCT_BUILDING && product->maker_count == 1 &&
           product->makers[0] != MT_FG_CONSTRUCTION_CREW && product->makers[0] != MT_IMP_CONSTRUCTION_CREW;
}

bool DR_IsUpgrade(const StaticProductDefinition *product) { return is_upgrade(product); }

uint16_t DR_UpgradeOf(uint16_t type) {
    for (int i = 0; i < product_count(); ++i)
        if (is_upgrade(&DARK_REIGN_FG_PRODUCTS[i].product) &&
            DARK_REIGN_FG_PRODUCTS[i].product.makers[0] == type)
            return G_ModelActorIdForProduct(&DARK_REIGN_FG_PRODUCTS[i].product);
    return MT_NULL;
}

/* The building turns into its next tier where it stands, keeping the
 * share of hit points it had. */
bool DR_UpgradeBuilding(mobj_t *building, uint16_t type) {
    const mobjtype_t *to = P_ActorType(type);
    if (!building || building->remove || building->hp <= 0 || !to) return false;
    int old_max = building->max_hp > 0 ? building->max_hp : 1;
    unsigned selected = building->traits & MF_SELECTED;
    building->core.sprite_name[0] = '\0';
    building->max_hp = to->max_hp;
    P_ApplyActorTypeDefaults(building, to);
    building->traits |= selected;
    building->hp = (int)((int64_t)building->hp * building->max_hp / old_max);
    if (building->hp < 1) building->hp = 1;
    P_SetMobjState(building, gameinfo->mobjinfo[type].spawnstate);
    return true;
}

bool G_ModelStartProductionRelease(RtsGameModel *model, mobj_t *producer,
                                   const StaticProductDefinition *product,
                                   uint16_t actor_id) {
    (void)model;
    if (!is_upgrade(product) || (producer->traits & MF_MOBILE)) return false;
    G_RemoveProductionAt(producer, 0);
    if (DR_UpgradeBuilding(producer, actor_id)) G_UnitProduced(producer, producer);
    return true;
}

bool G_ModelSpecialReleaseSpawnPoint(const RtsGameModel *model, const mobj_t *producer,
                                     const StaticProductDefinition *product,
                                     const mobj_t *new_unit,
                                     fixed2_t *out) {
    (void)model; (void)producer; (void)product; (void)new_unit; (void)out;
    return false;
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

    append_ui_script(dst, dst_size, "ui dark-reign 1\n");
    append_ui_script(dst, dst_size, "x 216 y 5 text \"Taelon %d\"\n",
                     snapshot->player_resources[consoleplayer][0]);

    int selected_idx = -1;
    for (int i = 0; i < snapshot->unit_count; ++i) {
        if (snapshot->units[i].selected && snapshot->units[i].owner == consoleplayer) {
            selected_idx = i;
            break;
        }
    }
    if (selected_idx < 0) return;

    uint16_t producer_type = snapshot->units[selected_idx].type_id;
    int button_index = 0;
    int available_product_count = product_count();
    for (int i = 0; i < available_product_count; ++i) {
        const StaticProductDefinition *product = &DARK_REIGN_FG_PRODUCTS[i].product;
        bool is_maker = false;
        for (int m = 0; m < product->maker_count; ++m) {
            if (product->makers[m] == (int)producer_type) {
                is_maker = true;
                break;
            }
        }
        if (!is_maker) continue;

        int col = button_index % 3;
        int row = button_index / 3;
        /* The HUD's grid of 64x50 slots at (448,64). */
        int button_x = 448 + col * 64;
        int button_y = 64 + row * 50;
        button_index++;
        bool available = G_ModelProductAvailable(model, consoleplayer, product) &&
                         snapshot->player_resources[consoleplayer][0] >= product->cost;
        append_ui_script(dst, dst_size,
                         "x %d y %d btn %d enabled %d pic %d\n",
                         button_x, button_y, product->ui_id, available ? 1 : 0,
                         product->icon_frame);
    }
}

bool G_PlayerBuildProduct(mobj_t *producer, const StaticProductDefinition *product) {
    return G_QueueProduct(producer, product);
}

bool G_ModelProducerHasTech(const mobj_t *producer, const StaticProductDefinition *product) {
    (void)producer; (void)product;
    return true;
}

int G_ModelRadarLevel(int owner) {
    (void)owner;
    return 2;
}

/* A higher tier counts as the one it upgraded: an HQ 2 is still an HQ. */
static int owned(int owner, int ui_id) {
    int count = G_AiCatalogOwned(owner, ui_id);
    const StaticProductDefinition *p = G_ModelProductByUIId(NULL, ui_id);
    for (int depth = 0; p && depth < 4; ++depth) {
        uint16_t next = DR_UpgradeOf(G_ModelActorIdForProduct(p));
        p = NULL;
        for (int i = 0; next && i < product_count(); ++i)
            if (G_ModelActorIdForProduct(&DARK_REIGN_FG_PRODUCTS[i].product) == next) {
                p = &DARK_REIGN_FG_PRODUCTS[i].product;
                count += G_AiCatalogOwned(owner, p->ui_id);
                break;
            }
    }
    return count;
}

static const AiGameInterface dr_ai_interface = {
    .name = "dark-reign",
    .features = AI_FEATURE_ECONOMY | AI_FEATURE_PRODUCTION |
                AI_FEATURE_DEFENSE | AI_FEATURE_ATTACK | AI_FEATURE_DOCTRINE,
    .player_level = P_AiLevelNonHuman,
    .is_anchor = G_AiIsStructure,
    .owned = owned,
};

const AiGameInterface *G_AiInterface(void) { return &dr_ai_interface; }

bool DR_HarvestDropoffMatches(const mobj_t *unit,
                              int resource_type, const mobj_t *base,
                              fixed2_t *position) {
    (void)unit;
    const dr_mission_t *mission = level.mission;
    if (!mission || !base || base->type_id >= gameinfo->mobj_type_count) return false;
    ivec2_t bay = mission->bays[base->type_id];
    if (bay.x < 0 || bay.y < 0) return false;
    *position = fixed2_add(fixed3_xy(base->core.position), fixed2_cell_center(bay));

    switch (resource_type) {
        case 0:
            return base->type_id == MT_FG_LIFE_PLANT ||
                   base->type_id == MT_IMP_LIFE_PLANT;
        case 1:
            return base->type_id == MT_FG_POWER_PLANT ||
                   base->type_id == MT_IMP_POWER_PLANT;
        default:
            return false;
    }
}
