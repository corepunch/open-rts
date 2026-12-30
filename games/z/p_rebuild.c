#include "z_local.h"
#include "info.h"

/* The four death routines build their recorded layers at these pixel offsets.
 * ZED.EXE 0x3ef32, 0x3f158, 0x3f448 and 0x3f7bb. */
static const ivec2_t repair[] = {
    {61,16},{61,32},{18,5},{16,32},{6,16},{32,0},{16,0},{16,32},{0,16},{32,32}
};
static const ivec2_t tank[] = {
    {16,64},{14,48},{13,63},{12,70},{22,55},{10,15},{0,16},{8,32},
    {0,16},{0,16},{0,64},{0,48}
};
static const ivec2_t robot[] = {
    {13,29},{38,55},{14,47},{10,14},{16,64},{26,84},{23,84},{20,84},
    {17,84},{14,84},{11,84},{34,30},{38,30},{42,30},{46,30},{50,30},
    {54,30},{0,16},{16,48},{0,16},{0,16},{24,56},{0,48}
};
static const ivec2_t radar[] = {
    {18,14},{16,18},{41,0},{16,22},{32,0},{16,0},{16,32},{0,16}
};

static int kind(const mobj_t *mo) {
    switch (mo->type_id) {
    case MT_REPAIR: return 0;
    case MT_TANK_FACTORY: return 1;
    case MT_ROBOT_FACTORY: return 2;
    case MT_RADAR: return 3;
    default: return -1;
    }
}

static void collect_particle_slots(uint8_t used[Z_PARTICLE_SLOTS / 8]) {
    memset(used, 0, Z_PARTICLE_SLOTS / 8);
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *mo = (const mobj_t *)th;
        if (mo->remove || (mo->type_id != MT_BUILDING_DEBRIS &&
            mo->type_id != MT_INHABITANT_BURST && mo->type_id != MT_IMPACT_FRAGMENT)) continue;
        uint16_t slot = mo->z.debris.slot;
        if (slot && slot <= Z_PARTICLE_SLOTS) used[(slot - 1) >> 3] |= (uint8_t)(1u << ((slot - 1) & 7));
    }
}

static int take_particle_slot(uint8_t used[Z_PARTICLE_SLOTS / 8]) {
    for (int i = 0; i < Z_PARTICLE_SLOTS; ++i) {
        uint8_t mask = (uint8_t)(1u << (i & 7));
        if (used[i >> 3] & mask) continue;
        used[i >> 3] |= mask;
        return i + 1;
    }
    return 0;
}

void Z_BuildingDestroyed(mobj_t *building) {
    zmap_t *map = level.native_data;
    int k = kind(building);
    if (!map || k < 0) return;
    static const ivec2_t *const offsets[] = {repair, tank, robot, radar};
    static const size_t counts[] = {sizeof(repair)/sizeof(*repair), sizeof(tank)/sizeof(*tank),
                                    sizeof(robot)/sizeof(*robot), sizeof(radar)/sizeof(*radar)};
    ivec2_t origin = Z_BuildingOrigin(building);
    uint8_t used[Z_PARTICLE_SLOTS / 8];
    collect_particle_slots(used);
    for (size_t i = 0; i < counts[k]; ++i) {
        int slot = take_particle_slot(used);
        if (!slot) break;
        mobj_t *p = P_SpawnMobj((fixed3_t){0}, MT_BUILDING_DEBRIS);
        if (!p) break;
        p->z.debris.slot = (uint16_t)slot;
        uint16_t a = Z_NextRandom(&map->rebuild.seed);
        uint16_t b = Z_NextRandom(&map->rebuild.seed);
        (void)Z_NextRandom(&map->rebuild.seed); /* burst8 rotation */
        p->z.debris.kind = (uint8_t)k;
        p->z.debris.origin = ivec2_add(origin, ivec2_sub(offsets[k][i], (ivec2_t){160,92}));
        p->z.debris.velocity = (ivec2_t){(a & 31) - 16, ((a >> 8) & 31) - 16};
        p->z.debris.rise = -(int)(b & 3) - 4;
    }
}

/* 0x6e25f uses a fixed camera set by 0x6d3b2. SINCOS.DAT entries were
 * byte-swapped and shifted by 0x70c24 at level load. */
static ivec2_t project(const zmap_t *map, const mobj_t *p) {
    int x = (int16_t)((int16_t)p->z.debris.position.x - 1);
    int y = (int16_t)((int16_t)p->z.debris.position.y - 471);
    int z = (int16_t)((int16_t)p->z.debris.height + 256);
    int c = map->debris_trig[0], s = map->debris_trig[1];
    int depth = (int16_t)((z * s >> 10) + (y * c >> 10));
    int vertical = (int16_t)((y * s >> 10) - (z * c >> 10));
    if (!depth) depth = 1; /* 0x6e382..0x6e3a3 */
    ivec2_t result = ivec2_add((ivec2_t){(int16_t)p->z.debris.origin.x, (int16_t)p->z.debris.origin.y},
                               (ivec2_t){160 + x * 256 / depth, 100 + vertical * 256 / depth});
    return (ivec2_t){(int16_t)result.x, (int16_t)result.y};
}

/* 0x6e0f1 reserves a shared slot before any per-particle random draws.
 * The borrowed index lets children in later slots run in this pass. */
static mobj_t *new_particle(zambientview_t *view, int type, ivec2_t origin) {
    if (!view->particle_used_ready) {
        collect_particle_slots(view->particle_used);
        view->particle_used_ready = true;
    }
    int slot = take_particle_slot(view->particle_used);
    if (!slot) return NULL;
    mobj_t *p = P_SpawnMobj(fixed3_zero(), type);
    if (!p) {
        int i = slot - 1;
        view->particle_used[i >> 3] &= (uint8_t)~(1u << (i & 7));
        return NULL;
    }
    Z_SetTeam(p, Z_NEUTRAL);
    p->z.debris.slot = (uint16_t)slot;
    p->z.debris.origin = origin;
    p->traits &= ~MF_RENDERABLE;
    view->has_bursts = true;
    if (view->particles) {
        view->particles[slot - 1] = p;
        if (slot > view->particle_end) view->particle_end = slot;
    }
    return p;
}

/* 0x6b667, 0x6d14c and 0x6cbbd. Keep one deterministic detail level
 * across peers. Level 3 admits the rotating sprites at 0x6da3d. */
static void fragments(zambientview_t *view, ivec2_t origin, int kind, int sprite, int count) {
    zmap_t *map = level.native_data;
    uint16_t *seed = &map->combat_seed;
    for (int i = 0; i < count; ++i) {
        mobj_t *p = new_particle(view, MT_IMPACT_FRAGMENT, origin);
        if (!p) break;
        zdebris_t *d = &p->z.debris;
        d->kind = (uint8_t)kind;
        d->sprite = (uint16_t)sprite;
        d->samples = Z_NextRandom(seed) & 3;
        uint16_t v = Z_NextRandom(seed);
        if (kind == Z_FRAGMENT_CHIP) {
            uint16_t extra = Z_NextRandom(seed);
            d->velocity = (ivec2_t){(v & 15) + (extra & 7) - 12,
                                    ((v >> 8) & 15) + ((extra >> 8) & 7) - 12};
            d->rise = -(int)(Z_NextRandom(seed) & 7) - 4;
        } else if (kind == Z_FRAGMENT_SOIL || kind == Z_FRAGMENT_DROP) {
            d->velocity = (ivec2_t){(v & 15) - 8, ((v >> 8) & 15) - 8};
            d->rise = -(int)(Z_NextRandom(seed) & 7) - 4;
            d->lifetime = 47 + (Z_NextRandom(seed) & 15);
        } else {
            int x = v & 31, y = (v >> 8) & 31;
            d->velocity = (ivec2_t){x + (x >> 2) - 20, y + (y >> 2) - 20};
            int rise = (Z_NextRandom(seed) & 15) - 3;
            d->rise = rise < 3 ? -3 : -rise;
            d->rotation = (int8_t)((Z_NextRandom(seed) & 63) - 32);
        }
    }
}

void Z_BulletFragment(zambientview_t *view, ivec2_t at) {
    /* 0x5abfc: a blocked shot emits a single ordinary burst3 chip. */
    fragments(view, ivec2_sub(at, (ivec2_t){160,92}), Z_FRAGMENT_CHIP, 0xfa, 1);
}

/* 0x84974..0x84aee leaves the last tested address in 0x14c048. The
 * first pass gives cliffs and bridges priority. The second swaps E/W and
 * stops on terrain 0 or 7. A shoreline can therefore suppress a splash. */
static int impact_terrain(const zmap_t *map, ivec2_t origin, int damage) {
    static const ivec2_t offsets[] = {{0,0},{-1,0},{1,0},{0,-1},{0,1}};
    ivec2_t sample = ivec2_add(origin, (ivec2_t){12,32});
    if (sample.x < 0 || sample.y < 0) return -1;
    ivec2_t cell = {sample.x / Z_TILE, sample.y / Z_TILE};
    int terrain = -1;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 5; ++i) {
            ivec2_t delta = offsets[i];
            if (pass) delta.x = -delta.x;
            ivec2_t at = ivec2_add(cell, delta);
            if (!L_Contains(&level, at.x, at.y)) return -1;
            terrain = map->terrain[at.y * Z_MAP_STRIDE + at.x] & 0x7f;
            if (pass) {
                if (!terrain || terrain == 7) return terrain;
            } else if (terrain == 0x17) return terrain;
            else if ((terrain >= 1 && terrain <= 6) || terrain == 0x12) {
                mobj_t *cliff = damage ? Z_CliffAt(at) : NULL;
                if (cliff) P_DamageMobj(cliff, NULL, damage);
                return terrain;
            }
        }
    }
    return terrain;
}

/* 0x848d6..0x84969 precedes the special-area exit at 0x84b5a. The
 * terrain sample and the particle origin use different offsets. */
void Z_BlastFragments(zambientview_t *view, ivec2_t origin) {
    const zmap_t *map = level.native_data;
    ivec2_t sample = ivec2_add(origin, (ivec2_t){12,32});
    if (!map || sample.x < 0 || sample.y < 0 ||
        !L_Contains(&level, sample.x / Z_TILE, sample.y / Z_TILE)) return;
    int terrain = map->terrain[sample.y / Z_TILE * Z_MAP_STRIDE + sample.x / Z_TILE] & 0x7f;
    view->particle_used_ready = false; /* A destroyed building can have added debris. */
    fragments(view, ivec2_sub(origin, (ivec2_t){144,76}), Z_FRAGMENT_SOIL, terrain, 12);
    impact_terrain(map, origin, 10);
}

static bool water_terrain(int t) {
    return t == 9 || t == 38 || t == 39 || t == 40 || t == 42;
}

static const uint16_t splash_sprites[Z_WORLDS][2] = {
    {0x799,0x799}, {0xbf7,0xbff}, {0xbb5,0xbad}, {0xa83,0xa93}, {0xc32,0xc3a}
};

int Z_SplashWorld(const zdebris_t *d) {
    if (d->kind == Z_FRAGMENT_FOAM) return d->sprite == 0xdd1 ? 0 : -1;
    for (int i = 0; i < Z_WORLDS; ++i)
        if (d->sprite == splash_sprites[i][0] || d->sprite == splash_sprites[i][1]) return i;
    return -1;
}

static void land_burst(zambientview_t *view, mobj_t *p, ivec2_t at) {
    zmap_t *map = level.native_data;
    Z_AmbientLanding(view, at);
    /* 0x6c34b uses the unshifted projection after chained hits. The
     * lower comparison is strict, excluding the first terrain byte. */
    if (at.x < 0 || at.y < 0 || !L_Contains(&level, at.x / Z_TILE, at.y / Z_TILE)) return;
    int cell = at.y / Z_TILE * Z_MAP_STRIDE + at.x / Z_TILE;
    if (!cell) return;
    int terrain = map->terrain[cell] & 0x7f;
    if (water_terrain(terrain)) {
        /* 0x6c3ac releases the parent BEFORE the zero-strength splash.
         * 0x45a3a and 0x45a52 select words 6 and 9 of each world row. */
        P_RemoveMobj(p);
        view->particle_used_ready = false;
        int selected = impact_terrain(map, at, 0);
        if (selected != 0x1d && !water_terrain(selected)) return;
        ivec2_t origin = ivec2_sub(at, (ivec2_t){148,68});
        for (int i = 0; i < 2; ++i)
            fragments(view, origin, Z_FRAGMENT_SPLASH, splash_sprites[map->world][i], 8);
        if (map->world == 0) fragments(view, origin, Z_FRAGMENT_FOAM, 0xdd1, 8);
    } else {
        /* 0x6c42a takes the count draw even when every slot is full. */
        int count = 4 + (Z_NextRandom(&map->combat_seed) & 3);
        fragments(view, ivec2_sub(at, (ivec2_t){154,80}), Z_FRAGMENT_CHIP, 0xfa, count);
    }
}

static void record_step(zmap_t *map, mobj_t *p, zambientview_t *view) {
    zdebris_t *d = &p->z.debris;
    bool building = p->type_id == MT_BUILDING_DEBRIS;
    bool burst = p->type_id == MT_INHABITANT_BURST;
    bool fragment = p->type_id == MT_IMPACT_FRAGMENT;
    bool point = fragment && (d->kind == Z_FRAGMENT_SOIL || d->kind == Z_FRAGMENT_DROP);
    bool splash = fragment && (d->kind == Z_FRAGMENT_SPLASH || d->kind == Z_FRAGMENT_FOAM);
    if ((building && d->kind >= sizeof(map->rebuild.frames)) || (burst && d->kind != UINT8_MAX)) {
        P_RemoveMobj(p);
        return;
    }
    /* 0x6d43b decrements before projection and ends on underflow. */
    int lifetime = !fragment ? 400 : point ? d->lifetime : splash ? 500 : 200;
    if (d->ticks >= lifetime) {
        if (building) map->rebuild.frames[d->kind] = d->samples;
        P_RemoveMobj(p);
        return;
    }
    ivec2_t at = project(map, p);
    if (building && (d->ticks & 1)) ++d->samples;
    d->position = (ivec2_t){(int16_t)(d->position.x + d->velocity.x),
                            (int16_t)(d->position.y + d->velocity.y)};
    if (at.x < -32 || at.y < -32 || at.x >= (level.width / 2) * 32 || at.y >= (level.height / 2) * 32) {
        P_RemoveMobj(p); /* 0x6e0e6 bypasses killpix and its descriptor write. */
        return;
    }
    if (!building) {
        int frame = d->sprite;
        if (fragment && d->kind == Z_FRAGMENT_CHIP) {
            /* 0x6dc37 uses the low byte of the negated height. */
            int row = (uint8_t)-d->height >> 5;
            frame += 4 * (row > 4 ? 4 : row) + ((d->samples + d->ticks) & 3);
        } else if (splash) {
            frame += (d->samples + d->ticks) % (d->kind == Z_FRAGMENT_FOAM ? 11 : 8);
        }
        isize2_t size = {0};
        if (!point && !Z_SpriteSize(map, frame, &size)) {
            P_RemoveMobj(p);
            return;
        }
        /* 0x6da21 samples the height BEFORE advancing the trajectory.
         * The angle is derived from the completed step count at draw time. */
        if (burst || splash) d->scale = 16 + ((uint8_t)-d->height >> 3);
        p->core.frame = point ? 0 : frame;
        p->core.position = fixed3_from_fixed2(
            fixed2_scale(fixed2_from_cell(ivec2_add(at, (ivec2_t){size.w / 2, size.h / 2})),
                         FIXED_ONE / Z_TILE), 0);
        p->traits |= MF_RENDERABLE;
    }
    d->height = (int16_t)(d->height + d->rise);
    ++d->ticks;
    if (d->height > 0) {
        if (point && d->kind == Z_FRAGMENT_SOIL && d->rise > 1) {
            /* 0x6dd8a..0x6ddb3: only the initial dirt spray bounces. */
            d->height = 0;
            d->rise = 1 - d->rise;
        } else {
            if (burst && view) land_burst(view, p, at);
            if (splash && view)
                fragments(view, ivec2_sub(at, (ivec2_t){160,92}), Z_FRAGMENT_DROP, 9, 12);
            if (building) map->rebuild.frames[d->kind] = d->samples;
            if (!p->remove) P_RemoveMobj(p);
            return;
        }
    }
    /* 0x6ddd1 decrements the initial delay, then reloads on underflow. */
    bool decay = !fragment ? d->ticks % 5 == 0 : point ? d->ticks % 2 == 0 :
                 splash ? d->ticks >= 4 && d->ticks % 2 == 0 : d->ticks % 3 == 2;
    if (decay) {
        ivec2_t *v = &d->velocity;
        v->x -= (v->x > 0) - (v->x < 0);
        v->y -= (v->y > 0) - (v->y < 0);
        ++d->rise;
    }
}

void Z_StartAmbientBurst(zambientview_t *view, ivec2_t origin, int sprite) {
    zmap_t *map = level.native_data;
    if (!view || !map || sprite < 0 || sprite > UINT16_MAX ||
        origin.x < INT16_MIN || origin.x > INT16_MAX || origin.y < INT16_MIN || origin.y > INT16_MAX) return;
    mobj_t *p = new_particle(view, MT_INHABITANT_BURST, ivec2_sub(origin, (ivec2_t){160,92}));
    if (!p) return;
    uint16_t velocity = Z_NextRandom(&map->combat_seed);
    uint16_t rise = Z_NextRandom(&map->combat_seed);
    uint16_t rotation = Z_NextRandom(&map->combat_seed);
    p->z.debris.velocity = (ivec2_t){(velocity & 31) - 16, ((velocity >> 8) & 31) - 16};
    p->z.debris.rise = -(int)(rise & 3) - 4;
    p->z.debris.sprite = (uint16_t)sprite;
    p->z.debris.rotation = (int8_t)((rotation & 63) - 32);
    p->z.debris.kind = UINT8_MAX;
    p->core.frame = sprite;
}

void Z_AdvanceAmbientBursts(zambientview_t *view) {
    if (!view || !view->has_bursts) return;
    zmap_t *map = level.native_data;
    if (!map) return;
    mobj_t *particles[Z_PARTICLE_SLOTS] = {0};
    int end = 0;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        mobj_t *mo = (mobj_t *)th;
        if (mo->remove || (mo->type_id != MT_INHABITANT_BURST && mo->type_id != MT_IMPACT_FRAGMENT)) continue;
        int slot = mo->z.debris.slot;
        if (slot < 1 || slot > Z_PARTICLE_SLOTS) continue;
        particles[slot - 1] = mo;
        if (slot > end) end = slot;
    }
    view->particles = particles;
    view->particle_end = end;
    for (int i = 0; i < view->particle_end; ++i) {
        mobj_t *mo = particles[i];
        if (!mo || mo->remove) continue;
        record_step(map, mo, view);
        if (mo->remove && particles[i] == mo) view->particle_used[i >> 3] &= (uint8_t)~(1u << (i & 7));
    }
    view->has_bursts = false;
    for (int i = 0; i < view->particle_end; ++i)
        if (particles[i] && !particles[i]->remove) { view->has_bursts = true; break; }
    view->particles = NULL;
    view->particle_end = 0;
}

static bool valid_scale(const zdebris_t *d) {
    return d->ticks ? d->scale >= 16 && d->scale <= 47 : d->scale == 0;
}

bool Z_ValidFragment(const mobj_t *actor) {
    if (!actor || actor->type_id != MT_IMPACT_FRAGMENT) return false;
    const zdebris_t *d = &actor->z.debris;
    if (actor->z.ambient_slot || actor->z.object_slot || actor->team != Z_NEUTRAL || actor->owner != 7 ||
        actor->allegiance != ALLEGIANCE_NEUTRAL || actor->hp != 1 ||
        actor->core.state_id != S_IMPACT_FRAGMENT || d->kind > Z_FRAGMENT_FOAM ||
        d->slot < 1 || d->slot > Z_PARTICLE_SLOTS || d->samples > 3 ||
        d->origin.x < INT16_MIN || d->origin.x > INT16_MAX ||
        d->origin.y < INT16_MIN || d->origin.y > INT16_MAX ||
        d->position.x < INT16_MIN || d->position.x > INT16_MAX ||
        d->position.y < INT16_MIN || d->position.y > INT16_MAX ||
        d->height < INT16_MIN || d->height > INT16_MAX || d->ticks < 0 ||
        d->rise < -12 || d->rise > 14 || d->rotation < -32 || d->rotation > 31 ||
        d->velocity.x < -20 || d->velocity.x > 18 || d->velocity.y < -20 || d->velocity.y > 18) return false;
    if (d->kind == Z_FRAGMENT_SOIL || d->kind == Z_FRAGMENT_DROP)
        return (d->kind == Z_FRAGMENT_SOIL ? d->sprite < 128 : d->sprite == 9) &&
               d->velocity.x >= -8 && d->velocity.x <= 7 && d->velocity.y >= -8 && d->velocity.y <= 7 &&
               !d->rotation && d->lifetime >= 47 && d->lifetime <= 62 &&
               d->ticks <= d->lifetime && !actor->core.frame;
    if (d->kind == Z_FRAGMENT_CHIP) {
        if (d->sprite != 0xfa || d->rotation || d->lifetime || d->ticks > 200 ||
            d->velocity.x < -12 || d->velocity.x > 10 || d->velocity.y < -12 || d->velocity.y > 10)
            return false;
    } else if (!valid_scale(d) || d->ticks > 500 || Z_SplashWorld(d) < 0) return false;
    if (!d->ticks) return actor->core.frame == 0;
    int frames = d->kind == Z_FRAGMENT_CHIP ? 20 : d->kind == Z_FRAGMENT_FOAM ? 11 : 8;
    return actor->core.frame >= d->sprite && actor->core.frame < d->sprite + frames;
}

bool Z_ValidAmbientBurst(const mobj_t *actor) {
    if (!actor || actor->type_id != MT_INHABITANT_BURST || actor->z.ambient_slot || actor->z.object_slot ||
        actor->team != Z_NEUTRAL || actor->owner != 7 || actor->allegiance != ALLEGIANCE_NEUTRAL ||
        actor->hp != 1 || actor->core.state_id != S_INHABITANT_BURST) return false;
    return actor->z.debris.kind == UINT8_MAX && actor->z.debris.samples == 0 &&
        valid_scale(&actor->z.debris) &&
        actor->z.debris.slot >= 1 && actor->z.debris.slot <= Z_PARTICLE_SLOTS &&
        actor->z.debris.ticks >= 0 && actor->z.debris.ticks <= 400 &&
        actor->z.debris.origin.x >= INT16_MIN && actor->z.debris.origin.x <= INT16_MAX &&
        actor->z.debris.origin.y >= INT16_MIN && actor->z.debris.origin.y <= INT16_MAX &&
        actor->z.debris.position.x >= INT16_MIN && actor->z.debris.position.x <= INT16_MAX &&
        actor->z.debris.position.y >= INT16_MIN && actor->z.debris.position.y <= INT16_MAX &&
        actor->z.debris.height >= INT16_MIN && actor->z.debris.height <= INT16_MAX &&
        actor->z.debris.rise >= -7 && actor->z.debris.rise <= 8 &&
        actor->z.debris.velocity.x >= -16 && actor->z.debris.velocity.x <= 15 &&
        actor->z.debris.velocity.y >= -16 && actor->z.debris.velocity.y <= 15 &&
        actor->z.debris.rotation >= -32 && actor->z.debris.rotation <= 31 &&
        Z_BurstSpriteValid(actor->z.debris.sprite) &&
        actor->core.frame == actor->z.debris.sprite;
}

static void restore(mobj_t *building) {
    building->hp = building->max_hp;
    building->z.rebuild_stock = building->z.rebuild_setting == UINT16_MAX ? -1 : building->z.rebuild_setting * 1700;
    building->traits |= MF_SELECTABLE;
    building->z.gun_count = 0;
    P_FreeMobjProduction(building);
    P_SetMobjState(building, mobjinfo[building->type_id].spawnstate);
}

bool Z_RebuildSlotAvailable(void) {
    int active = 0;
    /* 0x24cc0 searches 64 shared slots. Bridge reconstruction is the other
     * implemented user of these effects; they remain ordinary mobjs. */
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *mo = (const mobj_t *)th;
        if (!mo->remove && (mo->type_id == MT_BUILDING_REBUILD || mo->core.state_id == S_BRIDGE_REBUILD)) ++active;
    }
    return active < 64;
}

bool Z_StartBuildingRebuild(mobj_t *building) {
    zmap_t *map = level.native_data;
    int k = kind(building);
    if (!Z_RebuildSlotAvailable()) return false;
    mobj_t *effect = map && k >= 0 ? P_SpawnMobj((fixed3_t){0}, MT_BUILDING_REBUILD) : NULL;
    if (!effect) return false;
    effect->z.debris.samples = map->rebuild.frames[k];
    effect->z.service = building->id;
    return true;
}

void A_ZBuildingRebuilt(mobj_t *effect) {
    mobj_t *target = Z_ServiceTarget(effect->z.service);
    if (!target) return;
    restore(target);
    if (netgame) {
        zmap_t *map = level.native_data;
        map->rebuild.owner = target->team < 4 ? target->team : 4;
    }
}

static void step_building_rebuild(mobj_t *effect) {
    /* The particle pass records the native sample count at destruction. */
    if (effect->z.debris.samples-- == 2) P_SetMobjState(effect, S_BUILDING_REBUILD_DONE);
}

void Z_RebuildTicker(void) {
    zmap_t *map = level.native_data;
    for (int n = Z_NativeSteps(leveltime, Z_NATIVE_HZ); n-- > 0;) {
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            if (th->function != P_MobjThinker) continue;
            mobj_t *mo = (mobj_t *)th;
            if (mo->remove || !mo->z.building) continue;
            if (mo->hp <= 0 && mo->z.rebuild_stock >= 0) {
                int total = 0, held = map->rebuild.owner < 4 ? Z_TerritoriesHeld(map->rebuild.owner, &total) : 0;
                int percent = total ? held * 100 / total : 0;
                int extra = percent - (netgame ? 12 : 25);
                if (extra < 0) extra = 0;
                if (extra > 75) extra = 75;
                mo->z.rebuild_stock -= 100 + extra;
                if (mo->z.rebuild_stock < 0) {
                    Z_StartBuildingRebuild(mo);
                    mo->z.rebuild_stock = mo->z.rebuild_setting * 1700;
                }
            }
            map->rebuild.owner = mo->team < 4 ? mo->team : 4;
        }
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            if (th->function != P_MobjThinker) continue;
            mobj_t *mo = (mobj_t *)th;
            if (mo->remove || mo->type_id != MT_BUILDING_REBUILD) continue;
            step_building_rebuild(mo);
        }
        for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
            if (th->function != P_MobjThinker) continue;
            mobj_t *mo = (mobj_t *)th;
            if (!mo->remove && mo->type_id == MT_BUILDING_DEBRIS) record_step(map, mo, NULL);
        }
    }
}
