#ifndef __SC_FIXTURE__
#define __SC_FIXTURE__

/* Compile gameplay and effect states from the original tables and GRP
 * headers. Only tests that inspect actual pixels need a sprite cache. */
static inline bool sc_fixture_load_states(const char *root) {
    if (!sc_compile_states(root, &level, NULL)) return false;
    mobjlist_t actors = P_ListMobjs();
    sc_bind_initial_states(actors.items, actors.count);
    P_FreeMobjList(&actors);
    return true;
}
static inline void sc_fixture_reset_level(uint32_t seed) {
    P_FreeThinkers();
    P_InitThinkers();
    memset(level.cell_solid, 0, (size_t)level.width * level.height);
    memset(level.blocked, 0, (size_t)level.width * level.height);
    if (level.mission) ((sc_mission_t *)level.mission)->rng = seed;
}

static inline mobj_t *sc_fixture_spawn(int type, fixed2_t at, int owner,
                                       int allegiance, bool initialize) {
    mobj_t *actor = P_SpawnMobj(fixed3_from_fixed2(at, 0), (uint16_t)type);
    if (actor) {
        actor->owner = actor->team = (uint8_t)owner;
        actor->allegiance = (uint8_t)allegiance;
        if (initialize) sc_start(actor);
    }
    return actor;
}

static inline mobj_t *sc_fixture_spawn_player(int type, fixed2_t at, int owner,
                                              bool initialize) {
    return sc_fixture_spawn(type, at, owner,
                            owner ? ALLEGIANCE_ENEMY : ALLEGIANCE_PLAYER,
                            initialize);
}

static inline void sc_fixture_update_visibility(void) { P_UpdateSight(); }

static inline void sc_fixture_step_world(void) {
    ++leveltime;
    P_RunThinkers();
}

static inline void sc_fixture_tick_mobj(mobj_t *actor) {
    ++leveltime;
    if (actor && !actor->remove) {
        P_TickMobjState(actor);
        if (!actor->remove) gameinfo->mobj_ticker(actor);
    }
}

static inline int sc_fixture_native_frame(int start, int frame) {
    int tick = start;
    for (int seen = 0; seen < frame;) {
        ++tick;
        /* Independent oracle. Walk each tick even across the 32-bit product limit. */
        seen += (int)((int64_t)tick * 24 / RTS_TICRATE - (int64_t)(tick - 1) * 24 / RTS_TICRATE);
    }
    return tick;
}

static inline bool sc_fixture_checkpoint_load(const void *blob, size_t length,
                                               app_t *app, AiContext *ai,
                                               hudtext_t *hud, uint32_t hash,
                                               const uint32_t *ids, size_t count) {
    if (!G_LoadGameBlob(blob, length, app, ai, hud) || G_Consistency() != hash)
        return false;
    for (size_t i = 0; i < count; ++i)
        if (!ids[i] || !P_MobjById(ids[i])) return false;
    return true;
}

#endif
