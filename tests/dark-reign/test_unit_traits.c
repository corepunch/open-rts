#include "t_local.h"
#include "engine.h"
#include "info.h"
#include <string.h>

#define CHECK(c) RTS_CHECK(c, "Dark Reign traits", #c)

typedef struct {
    int id;
    const char *name;
    int owner_class;
    int owners[2];
    int owner_count;
    int links[2];
} internal_type_t;

static const internal_type_t internal_types[] = {
    {4100, "FGAntiAirSite", RTS_PRODUCT_BUILDING, {10012}, 1, {1}},
    {4101, "FGGuardTower", RTS_PRODUCT_BUILDING, {10013}, 1, {1}},
    {4102, "FGAdvancedGuardTower", RTS_PRODUCT_BUILDING, {10014}, 1, {2}},
    {1026, "IMPShieldedSPA", RTS_PRODUCT_UNIT, {1017}, 1, {1}},
    {11103, "IMPriftCreator", RTS_PRODUCT_BUILDING, {11021}, 1, {1}},
    {3006, "CameraTower", RTS_PRODUCT_BUILDING, {10010, 11011}, 2, {1, 1}},
};

enum { INTERNAL_COUNT = sizeof(internal_types) / sizeof(*internal_types) };

typedef struct {
    int definitions, mapped, attackers, vulnerable, rundown;
    int attack, defence;
    int seen[INTERNAL_COUNT], links[INTERNAL_COUNT][2];
} catalog_audit_t;

static int audit_link(catalog_audit_t *audit, int product_class, int owner, const char *name) {
    if (!G_ModelProductByClassType(NULL, product_class, owner)) return 0;
    for (int i = 0; i < INTERNAL_COUNT; ++i) {
        const internal_type_t *entry = &internal_types[i];
        if (SDL_strcasecmp(name, entry->name)) continue;
        CHECK(product_class == entry->owner_class);
        int j = 0;
        while (j < entry->owner_count && entry->owners[j] != owner) ++j;
        CHECK(j < entry->owner_count);
        ++audit->links[i][j];
    }
    return 0;
}

static const mobjtype_t *type_for_native(int id) {
    for (int i = 0; i < num_actor_types; ++i)
        if (mobjinfo[actor_types[i].id].doomednum == id) return &actor_types[i];
    return NULL;
}

static int check_definition(catalog_audit_t *audit, int id, const char *name, unsigned traits,
                            const char *alternate) {
    if (!*name) return 0;
    CHECK(id >= 0);
    if (id >= 40000 && id < 41000) return 0; /* Tutorial variants. */
    ++audit->definitions;
    /* The native test is strict. Missing pairs cannot be treated as zeros. */
    if (audit->attack != -1 || audit->defence != -1) {
        ++audit->rundown;
        CHECK(audit->defence == 20 || audit->defence == 100);
        if (id == 1015 || id == 1115) { /* Shredder and its decoy */
            CHECK(audit->attack == 50 && audit->defence == 100);
            ++audit->attackers;
        } else CHECK(audit->attack == 0);
        if (audit->defence < 50) ++audit->vulnerable;
    }
    if (id == 7) CHECK(audit->defence == 20);      /* Medic */
    if (id == 1008) CHECK(audit->defence == 100);  /* Amper */
    if (*alternate) CHECK(!audit_link(audit, RTS_PRODUCT_UNIT, id, alternate));
    const mobjtype_t *type = type_for_native(id);
    for (int i = 0; i < INTERNAL_COUNT; ++i) {
        if (internal_types[i].id != id) continue;
        CHECK(!strcmp(name, internal_types[i].name));
        ++audit->seen[i];
        if (!type) return 0;
    }
    CHECK(type);
    unsigned mask = MF_FLY | MF_HUMAN | MF_HARVESTER | MF_NOAUTOTARGET;
    if ((type->traits & mask) != traits ||
        (mobjinfo[type->id].flags & mask) != traits) {
        fprintf(stderr, "native=%d name=%s authored=%x generated=%x expected=%x\n",
                id, type->name, type->traits & mask, mobjinfo[type->id].flags & mask, traits);
        return 1;
    }
    ++audit->mapped;
    return 0;
}

static int audit_traits(void) {
    catalog_audit_t audit = {0};
    FILE *file = fopen("data/REIGN/dark/deftxt/UNITS.TXT", "r");
    CHECK(file);
    char line[512], name[64] = "", alternate[64] = "";
    unsigned traits = 0;
    int id = -1;
    while (fgets(line, sizeof(line), file)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == ';') continue;
        if (!strncmp(p, "DefineUnitType(", 15)) {
            CHECK(!check_definition(&audit, id, name, traits, alternate));
            CHECK(sscanf(p, "DefineUnitType(%63[^)])", name) == 1);
            id = -1; traits = 0; alternate[0] = 0;
            audit.attack = audit.defence = -1;
        }
        /* CanAlternate precedes the type field on the SCARAB. */
        if (sscanf(p, "CanAlternate(%63[^ )]", alternate) == 1) continue;
        if (sscanf(p, "SetType(%d)", &id) == 1) continue;
        if (sscanf(p, "SetAttack(%d)", &audit.attack) == 1) continue;
        if (sscanf(p, "SetDefence(%d)", &audit.defence) == 1) continue;
        if (!strncmp(p, "SetMoveMode(Fly)", 16)) traits |= MF_FLY;
        if (!strncmp(p, "IsHuman()", 9)) traits |= MF_HUMAN;
        if (!strncmp(p, "NoAutoTarget()", 14)) traits |= MF_NOAUTOTARGET;
        if (!strncmp(p, "SetResourceTransport(", 21)) traits |= MF_HARVESTER;
    }
    CHECK(!check_definition(&audit, id, name, traits, alternate));
    fclose(file);
    CHECK(audit.definitions == 71);
    CHECK(audit.rundown == 56 && audit.attackers == 2 && audit.vulnerable == 20);

    file = fopen("data/REIGN/dark/deftxt/BUILD.TXT", "r");
    CHECK(file);
    id = -1;
    while (fgets(line, sizeof(line), file)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (!strncmp(p, "DefineBuildingType(", 19)) id = -1;
        if (id < 0 && sscanf(p, "SetType(%d)", &id) == 1) continue;
        if (strncmp(p, "ActivePart(", 11)) continue;
        p += 11;
        for (int slot = 0; slot < 4; ++slot) {
            int length = 0;
            CHECK(sscanf(p, " %63s %*d %*d%n", name, &length) == 1 && length > 0);
            CHECK(!audit_link(&audit, RTS_PRODUCT_BUILDING, id, name));
            p += length;
        }
    }
    fclose(file);
    for (int i = 0; i < INTERNAL_COUNT; ++i) {
        CHECK(audit.seen[i] == 1);
        for (int j = 0; j < internal_types[i].owner_count; ++j)
            CHECK(audit.links[i][j] == internal_types[i].links[j]);
    }
    printf("PASS: %d of %d non-training definitions mapped, %d internal product links checked\n",
           audit.mapped, audit.definitions, INTERNAL_COUNT);
    return 0;
}

/* Each armed unit reaches what its WEAPON.TXT weapons can shoot:
 * CanShootGroundUnit and CanShootFlyer; both is the zero default. */
static int audit_reach(void) {
    static struct { char name[48]; uint8_t reach; } weapons[96];
    int weapon_count = 0, checked = 0;
    char line[512];
    FILE *file = fopen("data/REIGN/dark/deftxt/WEAPON.TXT", "r");
    CHECK(file);
    while (fgets(line, sizeof(line), file)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') ++p;
        if (weapon_count < 96 && sscanf(p, "DefineWeapon(%47[^)])", weapons[weapon_count].name) == 1)
            weapons[weapon_count++].reach = 0;
        else if (weapon_count && !strncmp(p, "CanShootGroundUnit()", 20))
            weapons[weapon_count - 1].reach |= MOBJ_TARGET_GROUND;
        else if (weapon_count && !strncmp(p, "CanShootFlyer()", 15))
            weapons[weapon_count - 1].reach |= MOBJ_TARGET_AIR;
    }
    fclose(file);
    CHECK(weapon_count > 30);
    file = fopen("data/REIGN/dark/deftxt/UNITS.TXT", "r");
    CHECK(file);
    int id = -1;
    uint8_t reach = 0;
    for (bool more = true; more;) {
        more = fgets(line, sizeof(line), file) != NULL;
        char *p = line, name[48];
        while (*p == ' ' || *p == '\t') ++p;
        if (!more || !strncmp(p, "DefineUnitType(", 15)) {
            const mobjtype_t *type = id >= 0 ? type_for_native(id) : NULL;
            if (type && reach && (type->traits & MF_ATTACK) && type->attack.damage > 0) {
                uint8_t want = reach == (MOBJ_TARGET_GROUND | MOBJ_TARGET_AIR) ? 0 : reach;
                if (type->attack.targets != want) {
                    fprintf(stderr, "native=%d name=%s targets=%d expected=%d\n",
                            id, type->name, type->attack.targets, want);
                    CHECK(!"weapon reach");
                }
                ++checked;
            }
            id = -1; reach = 0;
            continue;
        }
        if (*p == ';' || sscanf(p, "SetType(%d)", &id) == 1) continue;
        if (sscanf(p, "AddWeapon(%47[^ )]", name) == 1)
            for (int i = 0; i < weapon_count; ++i)
                if (!strcmp(weapons[i].name, name)) reach |= weapons[i].reach;
    }
    fclose(file);
    CHECK(checked > 25);
    printf("PASS: %d armed units reach what their WEAPON.TXT weapons shoot\n", checked);
    return 0;
}

static mobj_t *spawn(uint16_t type, fixed2_t position) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(position, 0), type);
    if (unit) {
        unit->owner = unit->team = 0;
        unit->allegiance = ALLEGIANCE_PLAYER;
    }
    return unit;
}

static int support(void) {
    RtsGameModel *model = rts_game_model_create();
    RtsGameModelConfig config = {0};
    CHECK(model && rts_game_model_load(model, &config));
    /* Isolate the thinker behavior from scenario units and fog. */
    P_FreeThinkers();
    P_InitThinkers();
    free(level.sight.cells); level.sight.cells = NULL;
    const uint16_t flyers[] = {MT_FG_SKY_BIKE, MT_FG_OUTRIDER,
        MT_IMP_RECON_SAUCER, MT_IMP_CYCLONE, MT_IMP_SKY_FORTRESS};
    for (unsigned i = 0; i < sizeof(flyers) / sizeof(*flyers); ++i) {
        mobj_t *flyer = spawn(flyers[i], FIXED2_LIT(40, 40));
        CHECK(flyer && (flyer->traits & MF_FLY));
    }
    mobj_t *medic = spawn(MT_FG_MEDIC, FIXED2_LIT(20, 20));
    mobj_t *human = spawn(MT_FG_RAIDER, FIXED2_LIT(20.5, 20));
    mobj_t *vehicle = spawn(MT_FG_FREIGHTER, FIXED2_LIT(20, 20.5));
    CHECK(medic && human && vehicle);
    human->hp = 50; vehicle->hp = 500;
    CHECK(!medic->attack.target && P_Attack(medic));
    CHECK(medic->attack.target == human && human->hp == 70 && vehicle->hp == 500);
    human->hp = 50; medic->attack.target = NULL; medic->attack.cooldown_left_ms = 0;
    ticcmd_t heal = {.order = TC_ATTACK,.target = human->id,.count = 1,.units = {medic->id}};
    G_RunTiccmd(0,&heal);
    CHECK(medic->attack.target == human);
    heal.target = vehicle->id;
    G_RunTiccmd(0,&heal);
    CHECK(medic->attack.target == human); /* An invalid support order preserves its target. */
    CHECK(P_Attack(medic));
    CHECK(human->hp == 70 && vehicle->hp == 500);
    CHECK(!P_Attack(medic)); /* Ten native cycles between pulses. */
    medic->attack.cooldown_left_ms = 0;
    human->hp = human->max_hp - 1;
    CHECK(P_Attack(medic) && human->hp == human->max_hp);
    medic->attack.cooldown_left_ms = 0;
    CHECK(!P_Attack(medic)); /* No vehicle healing or full-health targets. */
    human->hp = 50; human->owner = human->team = 1;
    human->allegiance = ALLEGIANCE_ENEMY;
    CHECK(!P_Attack(medic) && human->hp == 50);
    mobj_t *mechanic = spawn(MT_FG_MECHANIC, FIXED2_LIT(20, 20));
    CHECK(mechanic && P_Attack(mechanic));
    CHECK(vehicle->hp == 505 && human->hp == 50);
    mechanic->attack.cooldown_left_ms = 0;
    vehicle->traits |= MF_FLY;
    CHECK(!P_Attack(mechanic));
    vehicle->traits &= ~MF_FLY;
    human->owner = human->team = 0; human->allegiance = ALLEGIANCE_PLAYER;
    for (int i = 0; i < 35; ++i) P_RunThinkers();
    CHECK(human->hp == 70 && vehicle->hp == 510);
    P_RemoveMobj(medic);
    P_RemoveMobj(mechanic);
    human->hp = 50;
    vehicle->hp = 505;
    /* Karoch has no AddWeapon in UNITS.TXT. */
    mobj_t *karoch = spawn(MT_CIV_KAROCH, FIXED2_LIT(20, 20));
    CHECK(karoch && !(karoch->traits & (MF_HEAL | MF_ATTACK)) && !P_Attack(karoch));
    CHECK(!(mobjinfo[MT_CIV_KAROCH].flags & (MF_HEAL | MF_ATTACK)) &&
          mobjinfo[MT_CIV_KAROCH].damage == 0 && mobjinfo[MT_CIV_KAROCH].missilestate == S_NULL);
    for (int i = 0; i < 35; ++i) P_RunThinkers();
    CHECK(human->hp == 50 && vehicle->hp == 505);
    CHECK(!(type_for_native(11)->traits & MF_ATTACK));
    CHECK(!(type_for_native(1005)->traits & MF_ATTACK));
    mobj_t *sniper = spawn(MT_FG_SNIPER, FIXED2_LIT(20, 20));
    CHECK(sniper);
    human->owner = human->team = 1; human->allegiance = ALLEGIANCE_ENEMY;
    CHECK(!P_Attack(sniper));
    sniper->attack.target = human;
    CHECK(P_Attack(sniper));
    rts_game_model_destroy(model);
    puts("PASS: native support amounts, target classes, cooldown, cap, Karoch exclusion and thinker dispatch");
    return 0;
}

int main(void) {
    RTS_RUN(audit_traits());
    RTS_RUN(audit_reach());
    RTS_RUN(support());
    return 0;
}
