#include "w2_local.h"

/* a team number creates two-way alliances and view grants at launch.
 * Both remain directional and independently editable during the game. */
static uint32_t team_bit(int player) {
    return UINT32_C(0x40000000) >> player;
}

const uint32_t *G_AllianceMasks(const level_t *map) {
    return map->w2_match.configured ? map->w2_match.allies : map->sight.allies;
}

/* Stratagus permits the ally and enemy bits to be set independently */
bool            W2_Hostile(const mobj_t *unit, const mobj_t *other) {
    if (unit->owner < 8 && other->team < 8) {
        uint32_t bit = team_bit(other->team);
        if (level.w2_match.crazy[unit->owner] & bit) {
            return true;
        }
        if (level.w2_match.neutral[unit->owner] & bit) {
            return false;
        }
    }
    return !P_IsAlly(unit, other);
}

void            W2_SetDiplomacy(int from, int to, int relation) {
    if ((unsigned)from >= 8 || (unsigned)to >= 8 || from == to || (unsigned)relation > 3) {
        return;
    }
    w2_match_t *match = &level.w2_match;
    if (!match->configured) {
        memcpy(match->allies, level.sight.allies, sizeof(match->allies));
        for (int i = 0; i < 8; ++i) {
            match->allies[i] |= team_bit(i);
            level.player_colors[i] = i;
        }
        match->configured = true;
    }
    level.player_teams = true;
    uint32_t bit = team_bit(to);
    match->allies[from]  &= ~bit;
    match->neutral[from] &= ~bit;
    match->crazy[from]   &= ~bit;
    if (relation == 1 || relation == 3) {
        match->allies[from] |= bit;
    } else if (relation == 2) {
        match->neutral[from] |= bit;
    }
    if (relation == 3) {
        match->crazy[from] |= bit;
    }
    if (relation == 1 || relation == 2) {
        for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
            mobj_t *unit = (mobj_t *)th;
            if (th->function == P_MobjThinker && unit->owner == from && unit->attack.target && unit->attack.target->owner == to) {
                unit->attack.target = NULL;
            }
        }
    }
}

void            W2_ShareVision(int from, int to, bool enabled) {
    if ((unsigned)from < 8 && (unsigned)to < 8 && from != to) {
        if (enabled) {
            level.sight.allies[to] |= team_bit(from);
        } else {
            level.sight.allies[to] &= ~team_bit(from);
        }
    }
}

bool            W2_ChangeRelation(int player, const ticcmd_t *cmd) {
    if (cmd->order != TC_ALLY && cmd->order != TC_SHARE_SIGHT) {
        return false;
    }
    if (netgame && !cmd->count && cmd->target < 8 && cmd->target != (unsigned)player && G_PlayerSide(cmd->target)) {
        if (cmd->order == TC_ALLY) {
            W2_SetDiplomacy(player, cmd->target, cmd->product);
        } else if ((unsigned)cmd->product < 2) {
            W2_ShareVision(player, cmd->target, cmd->product != 0);
        }
    }
    return true;
}

/* Stratagus starts the grace period only after losing the last main
 * facility. Beginning construction of a new one ends revelation. */
void            W2_UpdateBases(void) {
    if (!netgame || W2_Legacy()) {
        return;
    }
    w2_match_t *match = &level.w2_match;
    unsigned    halls = 0;
    for (thinker_t *th = thinkercap.next; th && th != &thinkercap; th = th->next) {
        const mobj_t *unit = (mobj_t *)th;
        if (th->function == P_MobjThinker && unit->owner < 8 && !unit->remove && unit->hp > 0 && unit->type_id <= W2_TYPE_COUNT && (mobjinfo[unit->type_id].w2.flags & W2_HALL)) {
            halls |= 1u << unit->owner;
        }
    }
    for (int i = 0; i < 8; ++i) {
        unsigned bit = 1u << i;
        if (halls & bit) {
            match->lost[i]   = 0;
            match->revealed &= ~bit;
        } else if (match->had_hall & bit) {
            match->lost[i] = leveltime + 30 * RTS_TICRATE;
            if (i == consoleplayer && hudview.messages && !net_replaying) {
                char message[128];
                G_EncodeText(message, sizeof(message), W2_Russian() ? "Постройте ратушу за 30 секунд, иначе враг увидит ваши войска" : "Rebuild your town hall within 30 seconds or your troops will be revealed");
                HU_PushMessage(&chat_text, message, 7000);
            }
        } else if (match->lost[i] && leveltime > match->lost[i] && !(match->revealed & bit)) {
            match->revealed |= bit;
            if (hudview.messages && !net_replaying) {
                char message[96];
                G_EncodeText(message, sizeof(message), M_va(W2_Russian() ? "Войска игрока %d видны на миникарте" : "Player %d has been revealed on the minimap", i + 1));
                HU_PushMessage(&chat_text, message, 5000);
            }
        }
    }
    match->had_hall = halls;
}

bool            W2_Revealed(const mobj_t *unit) {
    if (!unit || unit->owner >= 8 || unit->type_id > W2_TYPE_COUNT || !(level.w2_match.revealed & (1u << unit->owner))) {
        return false;
    }
    return !P_MobjIsHidden(unit) && !(unit->traits & MF_CLOAKED) && !unit->w2.buffs[W2_BUFF_INVISIBLE] && !(mobjinfo[unit->type_id].w2.attributes & W2_PERMANENT_CLOAK);
}

uint32_t        W2_MatchHash(uint32_t hash) {
    const w2_match_t *m = &level.w2_match;
    if (W2_Legacy()) {
        return hash;
    }
    hash = G_HashValue(hash, W2_Difficulty());
    const uint8_t *setup = (const uint8_t *)&m->setup;
    for (size_t i = 0; i < sizeof(m->setup); ++i) {
        hash = G_HashValue(hash, setup[i]);
    }
    /* only the eight shared exploration bits influence automatic scouting */
    if (level.sight.cells) {
        /* FNV-1a of a word with only its second byte set. Combine the two
         * trailing zero steps so large maps need no function call per tile. */
        const uint32_t prime = UINT32_C(16777619);
        for (int i = 0; i < level.width * level.height; ++i) {
            uint32_t explored = (level.sight.cells[i] >> 8) & 255u;
            hash = (hash * prime ^ explored) * (prime * prime * prime);
        }
    }
    hash = G_HashValue(hash, m->had_hall | m->revealed << 8);
    for (int i = 0; i < 8; ++i) {
        hash = G_HashValue(hash, m->allies[i]);
        hash = G_HashValue(hash, m->neutral[i]);
        hash = G_HashValue(hash, m->crazy[i]);
        hash = G_HashValue(hash, m->lost[i]);
        hash = G_HashValue(hash, level.sight.allies[i]);
    }
    return hash;
}

/* keep the original map/AI block intact for saves written before W2M2.
 * Positions and orders contain IDs, never pointers into the old world. */
typedef struct {
    char       magic[4];
    uint32_t   orders, sequence;
    w2_match_t match;
    uint8_t    difficulty, waiting;
} session_t;

size_t          W2_MatchSize(void) {
    size_t local = !netgame || net_checkpoint ? sizeof(uint32_t) + w2_save_memory(NULL) : 0;
    return sizeof(session_t) + local + W2_OrdersSize() + G_SaveExtraSize();
}

void            W2_SaveMatch(void *out) {
    const w2_mission_t *mission = level.mission;
    session_t           saved   = {.magic = {'W', '2', 'M', '2'}, .orders = W2_OrdersSize(), .sequence = P_PlanSequence(), .match = level.w2_match, .difficulty = W2_Difficulty(), .waiting = mission && mission->waiting_for_result};
    uint8_t            *next    = (uint8_t *)out + sizeof(saved);
    /* a shared resync never carries the host's private map observations */
    if (!netgame || net_checkpoint) {
        saved.magic[3] = '3';
        uint32_t bytes = (uint32_t)w2_save_memory(next + sizeof(bytes));
        memcpy(next, &bytes, sizeof(bytes));
        next += sizeof(bytes) + bytes;
    }
    memcpy(out, &saved, sizeof(saved));
    W2_SaveOrders(next);
    G_SaveExtra(next + saved.orders);
}

static bool     read_session(const void *data, size_t size, bool prepare) {
    session_t      saved = {.difficulty = 2};
    const uint8_t *next  = data;
    const uint8_t *seen  = NULL;
    uint32_t       bytes = 0;
    if (size >= 4 && (!memcmp(data, "W2M2", 4) || !memcmp(data, "W2M3", 4))) {
        if (size < sizeof(saved)) {
            return false;
        }
        memcpy(&saved, data, sizeof(saved));
        size -= sizeof(saved);
        next += sizeof(saved);
        if (saved.magic[3] == '3') {
            if (size < sizeof(bytes) || (G_Resyncing() && !net_checkpoint)) {
                return false;
            }
            memcpy(&bytes, next, sizeof(bytes));
            seen = next + sizeof(bytes);
            if (bytes > size - sizeof(bytes) || (!prepare && !w2_load_memory(seen, bytes, false))) {
                return false;
            }
            size -= sizeof(bytes) + bytes;
            next  = seen + bytes;
        }
        if (saved.orders > size || saved.difficulty < 1 || saved.difficulty > 5 || saved.waiting > 1 || saved.match.configured > 1 || !W2_ValidSetup(&saved.match.setup)) {
            return false;
        }
    }
    if (prepare) {
        /* the previous extra block starts with RNG, race and mission words */
        int story[2];
        if (size - saved.orders < sizeof(uint32_t) + sizeof(story)) {
            return false;
        }
        memcpy(story, next + saved.orders + sizeof(uint32_t), sizeof(story));
        if ((unsigned)story[0] > 1 || (unsigned)story[1] > W2_LAST_LEVEL) {
            return false;
        }
        W2_Configure(&saved.match.setup);
        W2_SetDifficulty(saved.difficulty);
        W2_SetCampaign(story[1], story[0] != 0);
        return true;
    }
    if (next == data) {
        if (!G_LoadExtra(data, size)) {
            return false;
        }
        W2_ClearOrders();
    } else if (!w2_restore_session(next, saved.orders, next + saved.orders, size - saved.orders)) {
        return false;
    }
    w2_mission_t *mission = level.mission;
    if (mission) {
        mission->difficulty         = saved.difficulty;
        mission->waiting_for_result = saved.waiting && (!netgame || net_checkpoint);
    }
    for (int i = 0; i < 8; ++i) {
        level.player_colors[i] = i;
    }
    level.w2_match     = saved.match;
    level.player_teams = saved.match.configured;
    P_RestorePlanSequence(saved.sequence);
    return !seen || w2_load_memory(seen, bytes, true);
}

bool            W2_LoadMatch(const void *data, size_t size) {
    return read_session(data, size, false);
}

bool            W2_PrepareMatch(const void *data, size_t size) {
    return read_session(data, size, true);
}
