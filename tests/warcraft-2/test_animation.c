#include "t_local.h"
#include "w2_local.h"

#define CHECK(c) RTS_CHECK(c, M_va("Warcraft II animation line %d", __LINE__), #c)

/* compare state transitions against CD 0x36a18 and 0x10b8c. The caller in
 * the reference run recorded the release marker without spawning a missile. */
static int     trace(int slot, int speed, bool cargo, uint32_t expected) {
    const int ticks[] = {0, 520, 72, 256, 512};
    uint32_t  digest  = UINT32_C(2166136261);
    for (int type = 1; type <= MT_ORC_CANNON_TOWER; ++type) {
        const mobjinfo_t *info = &mobjinfo[type];
        if (!info->name || (type >= MT_FARM && (slot != 4 || type < MT_HUMAN_GUARD_TOWER)) || (slot == 4 && !(info->w2.attributes & W2_CAN_ATTACK))) {
            continue;
        }
        int id = slot == 1 ? info->deathstate : slot == 2 ? info->spawnstate : slot == 3 ? info->seestate : info->missilestate;
        if (slot == 1 && (!id || states[id].sprite == W2_CORPSE_SPRITE)) {
            continue;
        }
        CHECK(id && states[id].steps);
        mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(FIXED2_LIT(10, 10), 0), type);
        CHECK(unit);
        unit->traits |= MF_NOAUTOTARGET;
        unit->harvest.cargo           = cargo ? 100 : 0;
        unit->w2.buffs[W2_BUFF_SLOW]  = speed < 0;
        unit->w2.buffs[W2_BUFF_HASTE] = speed > 0;
        /* keep issuing this animation as in the isolated CD runner */
        int next = states[id].nextstate;
        int x    = 0;
        if (slot == 4) {
            states[id].nextstate = id;
        }
        for (int t = 0; t < ticks[slot]; ++t) {
            bool enter = t == 0 || unit->core.tics == 1;
            if (t == 0) {
                CHECK(P_SetMobjState(unit, id));
            } else if (!P_TickMobjState(unit)) {
                CHECK(slot == 1);
                break;
            }
            if (slot == 1 && unit->core.sprite_id == W2_CORPSE_SPRITE) {
                break;
            }
            CHECK(unit->core.state_id == id);
            const w2_step_t *step   = &states[id].steps[unit->core.state_frame];
            bool             turn   = enter && (step->flags & W2_STEP_WAIT) == 0;
            bool             strike = enter && (step->flags & W2_STEP_RELEASE);
            if (enter) {
                x += step->pixels;
            }
            digest = (digest ^ x)                * UINT32_C(16777619);
            digest = (digest ^ unit->core.frame) * UINT32_C(16777619);
            digest = (digest ^ unit->core.tics)  * UINT32_C(16777619);
            digest = (digest ^ turn)             * UINT32_C(16777619);
            digest = (digest ^ strike)           * UINT32_C(16777619);
        }
        states[id].nextstate = next;
        P_FreeThinkers();
        P_InitThinkers();
    }
    printf("CD slot %d, speed %+d, cargo %d, digest %08x\n", slot, speed, cargo, digest);
    CHECK(digest == expected);
    return 0;
}

static int     timings(void) {
    static const uint32_t expected[4][3][2] = {
        {{0x82d35000, 0x82d35000}, {0x82d35000, 0x82d35000}, {0x82d35000, 0x82d35000}},
        {{0x6d9f6003, 0x6d9f6003}, {0xd7bdde0b, 0xd7bdde0b}, {0x2d0f9d83, 0x2d0f9d83}},
        {{0x3ba22336, 0x93c06e56}, {0x2ac3f41b, 0x0dc2ffb3}, {0x5e490a27, 0x5e490a27}},
        {{0x66c5c9ed, 0x66c5c9ed}, {0x8e1ff2b8, 0x8e1ff2b8}, {0x3ef0babc, 0x3ef0babc}}
    };
    for (int slot = 1; slot <= 4; ++slot) {
        for (int speed = -1; speed <= 1; ++speed) {
            for (int cargo = 0; cargo <= 1; ++cargo) {
                RTS_RUN(trace(slot, speed, cargo, expected[slot - 1][speed + 1][cargo]));
            }
        }
    }
    return 0;
}

/* timestamps of the 128th pixel, counting the opening order marker as
 * tic zero. Exercise both straight and diagonal movement through P_Ticker. */
static int     routes(void) {
    static const struct {
        int type;
        int cargo;
        int ticks[3];
    } cases[] = {
        {MT_FOOTMAN,          0, {124,  64, 48}},
        {MT_PEASANT,          0, {124,  64, 48}},
        {MT_PEON,           100, {172,  88, 48}},
        {MT_BALLISTA,         0, {252, 128, 68}},
        {MT_KNIGHT,           0, { 92,  48, 40}},
        {MT_OGRE,             0, { 92,  48, 48}},
        {MT_MAGE,             0, {140,  72, 48}},
        {MT_HUMAN_OIL_TANKER, 0, {126,  64, 64}},
        {MT_ORC_OIL_TANKER, 100, {126,  64, 64}},
        {MT_HUMAN_TRANSPORT,  0, {126,  64, 64}},
        {MT_ORC_TRANSPORT,    0, {126,  64, 64}},
        {MT_BATTLESHIP,       0, {210, 106, 64}},
        {MT_GNOMISH_SUBMARINE,0, {170,  86, 64}},
        {MT_DRAGON,           0, { 94,  48, 26}},
        {MT_FLYING_MACHINE,   0, { 78,  40, 40}},
        {MT_EYE_OF_KILROGG,   0, { 30,  16, 16}},
        {MT_DAEMON,           0, { 94,  48, 30}}
    };
    size_t cells = (size_t)level.width * level.height;
    memset(level.cell_terrain, 0, cells);
    memset(level.cell_solid,   0, cells);
    memset(level.blocked,      0, cells);
    level.speeds->terrain[2][0] = 100;
    level.speeds->terrain[4][0] = 100;
    P_NavFree(&level);
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        for (int diagonal = 0; diagonal <= 1; ++diagonal) {
            for (int speed = 0; speed < 3; ++speed) {
                int      type  = cases[i].type;
                bool     sea   = mobjinfo[type].w2.domain == W2_DOMAIN_SEA;
                fixed2_t start = sea ? FIXED2_LIT(10, 10) : FIXED2_LIT(10.5, 10.5);
                fixed2_t end   = fixed2_add(start, (fixed2_t){4 * FIXED_ONE, diagonal * 4 * FIXED_ONE});
                mobj_t  *unit  = P_SpawnMobj(fixed3_from_fixed2(start, 0), type);
                CHECK(unit);
                unit->harvest.cargo           = cases[i].cargo;
                unit->harvest.resource_type   = sea ? 2 : 0;
                unit->w2.buffs[W2_BUFF_SLOW]  = speed == 0 ? 500 : 0;
                unit->w2.buffs[W2_BUFF_HASTE] = speed == 2 ? 500 : 0;
                CHECK(P_MoveUnitTo(&level, unit, end));
                int elapsed = -1;
                while (P_HasMoveOrder(unit) && elapsed < 400) {
                    P_Ticker();
                    ++elapsed;
                }
                if (elapsed != cases[i].ticks[speed]) {
                    fprintf(stderr, "type %d diagonal %d speed %d elapsed %d expected %d\n", type, diagonal, speed, elapsed, cases[i].ticks[speed]);
                }
                CHECK(elapsed == cases[i].ticks[speed] && fixed2_equal(fixed3_xy(unit->core.position), end));
                P_FreeThinkers();
                P_InitThinkers();
            }
        }
    }
    puts("PASS: 102 CD travel times through the world ticker");
    return 0;
}

/* 0x43790 advances actor-local counters even when another actor was
 * created or spent mana on a different tic */
static int     recovery(void) {
    mobj_t   mage      = {.type_id = MT_MAGE,                .hp = 60, .max_hp = 60};
    mobj_t   paladin   = {.type_id = MT_PALADIN,             .hp = 90, .max_hp = 90};
    mobj_t   berserker = {.type_id = MT_BERSERKER,           .hp = 30, .max_hp = 50};
    mobj_t   hero      = {.type_id = MT_ZULJIN,              .hp = 30, .max_hp = 40};
    uint32_t hash      = UINT32_C(2166136261);
    mage.w2.mana                          = 85;
    paladin.w2.mana                       = 255;
    berserker.w2.buffs[W2_BUFF_INVISIBLE] = 2000;
    berserker.w2.buffs[W2_BUFF_ARMOR]     = 500;
    berserker.w2.buffs[W2_BUFF_BLOODLUST] = 1000;
    berserker.w2.buffs[W2_BUFF_SLOW]      = 500;
    hero.w2.buffs[W2_BUFF_HASTE]          = 801;
    hero.info                             = &actor_types[MT_ZULJIN - 1];
    berserker.info                        = &actor_types[MT_BERSERKER - 1];
    berserker.max_hp                      = mobjinfo[MT_BERSERKER].spawnhealth;
    W2_ApplyUpgrade(0, W2_UPGRADE_REGENERATION);
    for (int t = 1; t <= 8000; ++t) {
        if (t == 113) {
            paladin.w2.mana = 145;
        }
        W2_TickSpells(&mage);
        W2_TickSpells(&paladin);
        W2_TickSpells(&berserker);
        W2_TickSpells(&hero);
        const int *buff = berserker.w2.buffs;
        int values[] = {mage.w2.mana, paladin.w2.mana, berserker.hp, hero.hp, buff[W2_BUFF_INVISIBLE], buff[W2_BUFF_ARMOR], buff[W2_BUFF_BLOODLUST], (uint16_t)-buff[W2_BUFF_SLOW], hero.w2.buffs[W2_BUFF_HASTE]};
        for (size_t j = 0; j < sizeof(values) / sizeof(*values); ++j) {
            hash = (hash ^ values[j]) * UINT32_C(16777619);
        }
        if (t == 1000) {
            CHECK(hash == 0x3289f53a);
        }
    }
    CHECK(hash == 0x08294791);
    return 0;
}

static mobj_t *actor(int type, int x, int y) {
    mobj_t *unit = P_SpawnMobj(fixed3_from_fixed2(fixed2_cell_center((ivec2_t){x, y}), 0), type);
    assert(unit);
    unit->traits |= MF_NOAUTOTARGET;
    return unit;
}

/* 0x1d17c and 0x1d354 with seed 7 and a grunt target. Fold the centre
 * coordinates, directional row and RNG after every tic before impact. */
static int     flights(void) {
    static const struct {
        int      type;
        int      power;
        int      ticks[3];
        uint32_t hash[3];
    } cases[] = {
        {MT_ARCHER,              8, {13, 14, 12}, {0xe38a4ff5, 0x42d4ed13, 0x8702fb46}},
        {MT_AXETHROWER,          8, {13, 14, 12}, {0xe75611a1, 0x3afd0407, 0x171d0862}},
        {MT_MAGE,                5, {21, 21, 20}, {0x80c04af2, 0x313f5552, 0xc51972fb}},
        {MT_DEATH_KNIGHT,        5, {28, 29, 27}, {0x2a06a11b, 0xb49b80a4, 0xfd6696eb}},
        {MT_BALLISTA,           80, {18, 21, 17}, {0x71a50e76, 0xe515cd01, 0xe3832e2d}},
        {MT_CATAPULT,           80, {22, 25, 21}, {0x8160cadf, 0xc7ba89b3, 0xe59e0558}},
        {MT_HUMAN_DESTROYER,    35, {10, 12, 10}, {0x91ba0ecf, 0x054d1a1f, 0x5c974eb5}},
        {MT_BATTLESHIP,        130, {13, 15, 12}, {0x565f8e3a, 0x7d820d45, 0x055db16c}},
        {MT_GNOMISH_SUBMARINE,  48, {11, 11, 10}, {0xb8964fca, 0x1c34ff2a, 0x3d9757df}},
        {MT_GIANT_TURTLE,       48, {11, 11, 10}, {0xb8964fca, 0x1c34ff2a, 0x3d9757df}},
        {MT_DAEMON,              8, {17, 18, 16}, {0xb587103d, 0x3934a027, 0x39639a26}},
        {MT_HUMAN_GUARD_TOWER,   7, {13, 14, 12}, {0xafc540ed, 0xf1095ffd, 0xaab18548}},
        {MT_HUMAN_CANNON_TOWER, 50, {11, 11, 10}, {0x1e4ea236, 0xebf4bff3, 0x53231beb}},
        {MT_ORC_CANNON_TOWER,   50, {11, 11, 10}, {0x1e4ea236, 0xebf4bff3, 0x53231beb}}
    };
    static const ivec2_t offsets[] = {{128, 0}, {-143, 68}, {37, -117}};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        for (int j = 0; j < 3; ++j) {
            mobj_t  *source = actor(cases[i].type, 12, 12);
            mobj_t  *target = actor(MT_GRUNT,      12, 12);
            uint32_t hash   = UINT32_C(2166136261);
            target->owner = 1;
            target->core.position.x += offsets[j].x * (FIXED_ONE / TILE_W);
            target->core.position.y += offsets[j].y * (FIXED_ONE / TILE_H);
            W2_SetCombatState(7);
            CHECK(w2_fire_projectile(source, target, 0));
            mobj_t *shot = (mobj_t *)thinkercap.prev;
            CHECK(shot->type_id == MT_W2_EFFECT && shot->missile.damage == cases[i].power);
            for (int t = 1; t < cases[i].ticks[j]; ++t) {
                CHECK(P_TickMobjState(shot));
                CHECK(shot->core.sprite_id == W2_EFFECT_SPRITE + shot->w2.fx.kind);
                CHECK(target->hp == target->max_hp);
                hash = (hash ^ (shot->core.position.x / (FIXED_ONE / TILE_W))) * UINT32_C(16777619);
                hash = (hash ^ (shot->core.position.y / (FIXED_ONE / TILE_H))) * UINT32_C(16777619);
                hash = (hash ^ shot->core.frame)                               * UINT32_C(16777619);
                hash = (hash ^ W2_CombatState())                               * UINT32_C(16777619);
            }
            if (hash != cases[i].hash[j]) {
                fprintf(stderr, "type %d flight %d digest %08x expected %08x\n", cases[i].type, j, hash, cases[i].hash[j]);
            }
            CHECK(hash == cases[i].hash[j]);
            CHECK(!P_TickMobjState(shot));
            CHECK(target->hp < target->max_hp);
            P_FreeThinkers();
            P_InitThinkers();
        }
    }
    puts("PASS: 42 CD projectile traces including delay, position, row and RNG");
    return 0;
}

/* 0x1d778 at both damage boundaries, including multi-tile buildings */
static int     blasts(void) {
    static const struct {
        int      kind;
        int      power;
        uint32_t hash;
    } cases[] = {
        {W2_FX_BIG_CANNON, 130, 0xf6c4cfaa},
        {W2_FX_ROCK,        80, 0xe7ac8fb1},
        {W2_FX_BOLT,        80, 0xe7ac8fb1},
        {W2_FX_CANNON,      35, 0xf5022fc2}
    };
    static const int types[] = {MT_GRUNT, MT_FARM, MT_TOWN_HALL};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        uint32_t hash = UINT32_C(2166136261);
        W2_SetCombatState(7);
        for (size_t j = 0; j < sizeof(types) / sizeof(*types); ++j) {
            for (int d = -45; d <= 45; ++d) {
                mobj_t *unit = actor(types[j], 12, 12);
                mobj_t *shot = w2_spawn_effect(NULL, cases[i].kind, unit->core.position);
                CHECK(shot);
                unit->core.position.x += d * (FIXED_ONE / TILE_W);
                unit->core.position.y -= d * (FIXED_ONE / TILE_H);
                unit->hp               = 500;
                unit->max_hp           = 500;
                shot->missile.damage   = cases[i].power;
                shot->missile.duration = 128;
                shot->missile.age      = 136;
                shot->w2.fx.age        = 20;
                shot->w2.fx.clock      = 4;
                CHECK(!P_TickMobjState(shot));
                hash = (hash ^ (500 - unit->hp)) * UINT32_C(16777619);
                hash = (hash ^ W2_CombatState()) * UINT32_C(16777619);
                P_FreeThinkers();
                P_InitThinkers();
            }
        }
        CHECK(hash == cases[i].hash);
    }
    puts("PASS: 1092 CD blast samples including armour, footprint and roll order");
    return 0;
}

static int     remains(void) {
    mobj_t *caster = actor(MT_DEATH_KNIGHT,  8, 10);
    mobj_t *centre = actor(MT_FOOTMAN,      10, 10);
    mobj_t *edge   = actor(MT_GRUNT,        16, 10);
    mobj_t *outer  = actor(MT_GRUNT,        16, 11);
    mobj_t *mage   = actor(MT_MAGE,         11, 10);
    caster->w2.mana = 255;
    W2_ApplyUpgrade(0, W2_UPGRADE_RAISE_DEAD);
    P_DamageMobj(centre, NULL, centre->hp);
    P_DamageMobj(edge,   NULL, edge->hp);
    P_DamageMobj(outer,  NULL, outer->hp);
    P_DamageMobj(mage,   NULL, mage->hp);
    CHECK(W2_CastOrder(caster, W2_SPELL_RAISE_DEAD, NULL, centre->core.position));
    A_W2_Cast(caster);
    CHECK(caster->w2.mana == 255 && !centre->remove);
    for (int i = 0; i < 106; ++i) {
        P_Ticker();
    }
    CHECK(centre->core.sprite_id == W2_CORPSE_SPRITE && centre->core.frame == 0);
    CHECK(edge->core.sprite_id == W2_CORPSE_SPRITE && edge->core.frame == 1);
    CHECK(W2_CastOrder(caster, W2_SPELL_RAISE_DEAD, NULL, centre->core.position));
    A_W2_Cast(caster);
    CHECK(caster->w2.mana == 155 && centre->remove && edge->remove && !outer->remove);
    int raised = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        mobj_t *unit = (mobj_t *)th;
        if (unit->type_id == MT_SKELETON) {
            CHECK(unit->w2.ttl == 25500 && unit->owner == 0);
            ++raised;
        }
    }
    CHECK(raised == 2);
    for (int i = 0; i < 200; ++i) {
        P_Ticker();
    }
    CHECK(outer->core.frame == 2 && outer->owner == 15);
    for (int i = 0; i < 600; ++i) {
        P_Ticker();
    }
    CHECK(outer->remove);
    P_FreeThinkers();
    return 0;
}

static int     spells(void) {
    mobj_t *paladin = actor(MT_PALADIN,  7,  7);
    mobj_t *knight  = actor(MT_KNIGHT,   7,  8);
    mobj_t *centre  = actor(MT_SKELETON, 9,  9);
    mobj_t *first   = actor(MT_SKELETON, 8, 10);
    mobj_t *last    = actor(MT_SKELETON, 8,  8);
    mobj_t *outside = actor(MT_SKELETON, 9, 13);
    W2_ApplyUpgrade(0, W2_UPGRADE_HEALING);
    W2_ApplyUpgrade(0, W2_UPGRADE_EXORCISM);
    knight->hp       = 1;
    paladin->w2.mana = 255;
    CHECK(W2_CastOrder(paladin, W2_SPELL_HEAL, knight, knight->core.position));
    A_W2_Cast(paladin);
    CHECK(knight->hp == 43 && paladin->w2.mana == 3);
    centre->hp       = 3;
    paladin->w2.mana = 33;
    CHECK(!W2_CastOrder(paladin, W2_SPELL_EXORCISM, NULL, centre->core.position));
    CHECK(!W2_CastOrder(paladin, W2_SPELL_EXORCISM, knight, knight->core.position));
    CHECK(W2_CastOrder(paladin, W2_SPELL_EXORCISM, centre, centre->core.position));
    A_W2_Cast(paladin);
    CHECK(centre->hp == 0 && first->hp == first->max_hp && last->hp == last->max_hp && paladin->w2.mana == 21);
    CHECK(W2_CastOrder(paladin, W2_SPELL_EXORCISM, first, first->core.position));
    A_W2_Cast(paladin);
    CHECK(first->hp == first->max_hp - 5 && last->hp == last->max_hp);
    CHECK(outside->hp == outside->max_hp && paladin->w2.mana == 1);
    mobj_t *mage = actor(MT_MAGE,         8, 6);
    mobj_t *dk   = actor(MT_DEATH_KNIGHT, 9, 6);
    W2_ApplyUpgrade(0, W2_UPGRADE_HASTE);
    W2_ApplyUpgrade(0, W2_UPGRADE_UNHOLY_ARMOR);
    W2_ApplyUpgrade(0, W2_UPGRADE_FLAME_SHIELD);
    knight->w2.buffs[W2_BUFF_SLOW] = 900;
    dk->w2.mana = 255;
    CHECK(W2_CastOrder(dk, W2_SPELL_HASTE, knight, knight->core.position));
    A_W2_Cast(dk);
    CHECK(knight->w2.buffs[W2_BUFF_HASTE] == 1000 && !knight->w2.buffs[W2_BUFF_SLOW]);
    CHECK(W2_CastOrder(dk, W2_SPELL_UNHOLY_ARMOR, knight, knight->core.position));
    A_W2_Cast(dk);
    CHECK(knight->hp == 22 && knight->w2.buffs[W2_BUFF_ARMOR] == 500);
    mage->w2.mana = 255;
    CHECK(W2_CastOrder(mage, W2_SPELL_FLAME_SHIELD, knight, knight->core.position));
    A_W2_Cast(mage);
    CHECK(mage->w2.mana == 205 && w2_flame_shielded(knight));
    CHECK(W2_CastOrder(mage, W2_SPELL_FLAME_SHIELD, knight, knight->core.position));
    A_W2_Cast(mage);
    CHECK(mage->w2.mana == 155);
    for (int i = 0; i < 627; ++i) {
        P_Ticker();
    }
    CHECK(w2_flame_shielded(knight));
    P_Ticker();
    CHECK(!w2_flame_shielded(knight));
    P_FreeThinkers();
    return 0;
}

static int     wargus_attacks(void) {
    static const struct {
        int type;
        int duration;
        int release;
    } attacks[] = {
        {MT_FOOTMAN,             25,  9}, {MT_GRUNT,               25,  9},
        {MT_PEASANT,             25,  9}, {MT_PEON,                25,  9},
        {MT_KNIGHT,              25,  9}, {MT_OGRE,                25,  9},
        {MT_PALADIN,             25,  9}, {MT_OGRE_MAGE,           25,  9},
        {MT_ARCHER,              65, 10}, {MT_AXETHROWER,          74,  9},
        {MT_RANGER,              65, 10}, {MT_BERSERKER,           74,  9},
        {MT_MAGE,                40, 10}, {MT_DEATH_KNIGHT,        40, 10},
        {MT_BALLISTA,           200, 25}, {MT_CATAPULT,           200,  0},
        {MT_GNOMISH_SUBMARINE,  115, 35}, {MT_GIANT_TURTLE,       115, 35},
        {MT_HUMAN_DESTROYER,    120,  0}, {MT_ORC_DESTROYER,      120,  0},
        {MT_BATTLESHIP,         230,  0}, {MT_OGRE_JUGGERNAUGHT,  230,  0},
        {MT_GRYPHON_RIDER,      190, 37}, {MT_DRAGON,             190, 25},
        {MT_HUMAN_GUARD_TOWER,   60,  0}, {MT_ORC_GUARD_TOWER,     60,  0},
        {MT_HUMAN_CANNON_TOWER, 151,  0}, {MT_ORC_CANNON_TOWER,   151,  0},
        {MT_SKELETON,            35,  8}, {MT_DAEMON,              42, 33}
    };
    W2_SetLegacy(false);
    G_InitGame();
    P_InitThinkers();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level) && G_LoadLevelData(g_game_default_root, &level));
    for (size_t i = 0; i < sizeof(attacks) / sizeof(*attacks); ++i) {
        const mobjinfo_t *info    = &mobjinfo[attacks[i].type];
        const state_t    *attack  = &states[info->missilestate];
        int               elapsed = 0;
        int               release = -1;
        CHECK(attack->steps);
        for (int j = 0; j < attack->count; ++j) {
            const w2_step_t *step = &attack->steps[j];
            if ((step->flags & W2_STEP_RELEASE) || ((info->w2.flags & W2_STRUCTURE) && !(step->flags & W2_STEP_WAIT))) {
                CHECK(release == -1);
                release = elapsed;
            }
            elapsed += step->wait;
        }
        if (elapsed != attacks[i].duration || release != attacks[i].release) {
            fprintf(stderr, "type %d releases on %d of %d cycles\n", attacks[i].type, release, elapsed);
            return 1;
        }
    }
    P_FreeLevel(&level);
    puts("PASS: 30 Wargus attack clocks and release frames on ALAMO.PUD");
    return 0;
}

int            main(void) {
    /* these digests describe the CD programs embedded in ORTSDEMO1 */
    W2_SetLegacy(true);
    G_InitGame();
    P_InitThinkers();
    CHECK(G_DoLoadLevel("data/WAR2/ALAMO.PUD", &level) && G_LoadLevelData(g_game_default_root, &level));
    const w2_pud_t *pud = level.native_data;
    CHECK(pud->steps && pud->animation_hash);
    CHECK(gameinfo->game_speed == 125);
    /* invalid offsets and a non-yielding walk must leave the active table intact */
    uint8_t   bad[320]   = {0};
    w2_blob_t short_bank = {bad, sizeof(bad)};
    w2_pud_t  invalid    = {0};
    CHECK(!w2_load_animations(&invalid, &short_bank));
    bad[210] = 220;
    bad[222] = 250;
    bad[250] = 3;
    bad[251] = 250;
    CHECK(!w2_load_animations(&invalid, &short_bank) && !invalid.steps);
    const w2_step_t *walk  = states[mobjinfo[MT_FOOTMAN].seestate].steps;
    spritecache_t    cache = {0};
    CHECK(w2_cache_unit_sprite(g_game_default_root, &cache, MT_FOOTMAN - 1));
    CHECK(walk && states[mobjinfo[MT_FOOTMAN].seestate].steps == walk);
    R_FreeSpriteCache(&cache);
    /* Run the projectile comparisons even when a unit-animation digest fails. */
    int result = flights();
    P_FreeThinkers();
    P_InitThinkers();
    result |= blasts();
    P_FreeThinkers();
    P_InitThinkers();
    result |= timings();
    RTS_RUN(routes());
    RTS_RUN(recovery());
    RTS_RUN(remains());
    RTS_RUN(spells());
    P_FreeLevel(&level);
    CHECK(!states[mobjinfo[MT_FOOTMAN].seestate].steps);
    RTS_RUN(wargus_attacks());
    return result;
}
