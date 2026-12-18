#include "engine.h"
#ifdef RTS_ROLLBACK
#include "i_platform.h"

/* command numbers are absolute. Keep more than two seconds at maximum
 * speed plus a checkpoint interval and the local command lead. The UDP
 * datagram size is independent of the number of entries retained. */
enum {
    HISTORY      = 256,
    WINDOW_MS    = 2000,
    MAX_AHEAD    = 2 * RTS_TICRATE * WINDOW_MS / 1000,
    INTERVAL     = RTS_TICRATE / 3,
    CHECKPOINTS  = MAX_AHEAD / INTERVAL + 2,
    PART_IDS     = 224,
    SEND_BUDGET  = BACKUPTICS,
    COMMAND_LEAD = BACKUPTICS / 2 - 1
};
_Static_assert(HISTORY > MAX_AHEAD + INTERVAL + COMMAND_LEAD, "history covers the oldest rollback");
_Static_assert(MAXCOMMANDUNITS <= 8 * PART_IDS, "fragment mask");

/* one command can carry a full Ctrl+A selection. Repeat its header on
 * each part, acknowledge the tic only when the whole selection is present */
typedef struct {
    ticcmd_t command;
    int      number;
    uint8_t  parts, total;
    bool     delivered;
} input_t;

typedef struct {
    void     *bytes;
    size_t    length;
    int       tic;
    uint32_t  sequence;
} checkpoint_t;

static struct {
    input_t      inputs[MAXPLAYERS][HISTORY];
    checkpoint_t saves[CHECKPOINTS];
    int          ack[MAXNETNODES];
    uint32_t     sack[MAXNETNODES];
    uint64_t     sent[HISTORY];
    uint64_t     retry[MAXNETNODES][HISTORY];
    uint64_t     round_trip[MAXNETNODES];
    uint32_t     hashes[HISTORY][CONSISTENCY_COUNT];
    uint32_t     remote[MAXPLAYERS][HISTORY];
    int          sample[MAXPLAYERS][HISTORY];
#ifdef RTS_ROLLBACK_DIAGNOSTICS
    uint8_t      source[MAXPLAYERS][HISTORY];
#endif
    int          base, dirty, replay_end, checked, latest, outcome;
    bool         predicting;
} logbook;

bool net_replaying, net_checkpoint, net_waiting;
int  net_predicted, net_rollbacks, net_replayed;

static bool     ready(const input_t *input, int tic) {
    return input->number == tic + 1 && input->total && input->parts == (1u << input->total) - 1;
}

static int      frontier(void) {
    int end = maketic;
    for (int n = 1; n < doomcom->numnodes; ++n) {
        if (nodeingame[n] && nettics[n] < end) {
            end = nettics[n];
        }
    }
    return end < logbook.dirty ? end : logbook.dirty;
}

bool            D_Confirmed(void) {
    return !netgame || (gametic <= frontier() * ticdup && !net_replaying);
}

/* the authority can rewind to an earlier checkpoint. The replacement
 * world already includes commands before base, never those at or after it */
void            D_PreserveInputs(int base) {
    for (int t = maketic - 1; t >= base && t >= maketic - HISTORY; --t) {
        const input_t *input = &logbook.inputs[consoleplayer][t % HISTORY];
        if (ready(input, t) && input->command.order != TC_NONE && !(input->delivered && input->command.order == TC_CHAT)) {
            G_PrependOrder(&input->command);
        }
    }
}

void            D_ClearHistory(int base) {
    for (int i = 0; i < CHECKPOINTS; ++i) {
        free(logbook.saves[i].bytes);
    }
    memset(&logbook, 0, sizeof(logbook));
    logbook.dirty   = INT_MAX;
    logbook.base    = base;
    logbook.checked = base;
    logbook.latest  = base;
    for (int n = 0; n < MAXNETNODES; ++n) {
        logbook.ack[n] = base;
    }
    net_replaying = net_checkpoint = net_waiting = false;
    if (!base) {
        net_predicted = net_rollbacks = net_replayed = 0;
    }
}

/* ack is the first missing command. The bitmap marks complete later
 * commands, so even a lost acknowledgement is repaired on the next send. */
void            D_ReceiveInputs(int node, int player) {
    uint32_t first = netbuffer->first;
    uint32_t ack   = netbuffer->ack;
    unsigned part  = netbuffer->starttic;
    unsigned total = netbuffer->retransmitfrom;
    ticcmd_t *cmd  = netbuffer->cmds;
    if (first >= INT_MAX - HISTORY || ack > (unsigned)maketic || !total || total > (MAXCOMMANDUNITS + PART_IDS - 1) / PART_IDS || part >= total || cmd->count > PART_IDS || part * PART_IDS + cmd->count > MAXCOMMANDUNITS) {
        return;
    }
    if ((part + 1 < total && cmd->count != PART_IDS) || (part && !cmd->count) || cmd->order == TC_RESYNC) {
        return;
    }
    if ((int)ack > logbook.ack[node]) {
        /* measure the newest acknowledged command, not the age of an
         * earlier hole which may have held back the cumulative ack */
        uint64_t *rtt   = &logbook.round_trip[node];
        uint64_t  delay = I_GetTicks64() - logbook.sent[(ack - 1) % HISTORY];
        if (delay < WINDOW_MS) {
            *rtt = *rtt ? (7 * *rtt + delay) / 8 : delay;
        }
        logbook.ack[node]  = (int)ack;
        logbook.sack[node] = netbuffer->received;
    } else if ((int)ack == logbook.ack[node]) {
        logbook.sack[node] |= netbuffer->received;
    }
    int tic   = (int)first;
    int floor = gametic / ticdup;
    if (tic < nettics[node] || tic >= nettics[node] + HISTORY || tic > floor + COMMAND_LEAD + MAX_AHEAD || tic >= frontier() + HISTORY - INTERVAL) {
        return;
    }
    input_t *input = &logbook.inputs[player][tic % HISTORY];
    if (input->number != tic + 1) {
        input->delivered     = false;
        input->number        = tic + 1;
        input->parts         = 0;
        input->total         = total;
        input->command       = *cmd;
        input->command.count = 0;
    }
    if (input->total != total || input->command.order != cmd->order || (input->parts & (1u << part))) {
        return;
    }
    memcpy(input->command.units + part * PART_IDS, cmd->units, cmd->count * sizeof(uint32_t));
    input->command.count += cmd->count;
    input->parts |= 1u << part;
    if (!ready(input, tic)) {
        return;
    }
    /* an absent input predicts no new order. Earlier orders stay active.
     * Merge all late commands in this receive pass into one rewind. */
    if (tic < floor && cmd->order != TC_NONE && tic < logbook.dirty) {
        logbook.dirty = tic;
    }
    if (tic + 1 > logbook.latest) {
        logbook.latest = tic + 1;
    }
    while (ready(&logbook.inputs[player][nettics[node] % HISTORY], nettics[node])) {
        ++nettics[node];
    }
    /* only confirmed, pre-command state travels with each packet */
    uint32_t sample = netbuffer->hash_tic;
    if (sample >= (unsigned)logbook.base && sample < (unsigned)(floor + MAX_AHEAD + COMMAND_LEAD) && sample <= first && (int)sample >= floor - MAX_AHEAD) {
        if ((int)sample < logbook.checked) {
            logbook.checked = (int)sample;
        }
        logbook.sample[player][sample % HISTORY] = (int)sample + 1;
        logbook.remote[player][sample % HISTORY] = cmd->consistancy;
#ifdef RTS_ROLLBACK_DIAGNOSTICS
        logbook.source[player][sample % HISTORY] = (uint8_t)(tic % HISTORY);
        /* a retransmitted fragment may carry a newer consistency sample */
        memcpy(input->command.subsystems, cmd->subsystems, sizeof(cmd->subsystems));
#endif
    }
}

static uint32_t folded(int tic) {
    uint32_t hash = UINT32_C(2166136261);
    for (int i = 0; i < CONSISTENCY_COUNT; ++i) {
        hash = G_HashValue(hash, logbook.hashes[tic % HISTORY][i]);
    }
    return hash;
}

static void     transmit(int node, int player, int tic) {
    const ticcmd_t *cmd   = &logbook.inputs[consoleplayer][tic % HISTORY].command;
    unsigned        count = cmd->count ? (cmd->count + PART_IDS - 1) / PART_IDS : 1;
    int             ack   = nettics[node];
    int             check = frontier();
    if (check >= gametic / ticdup) {
        check = gametic / ticdup - 1;
    }
    if (check > tic) {
        check = tic;
    }
    netbuffer->player         = consoleplayer;
    netbuffer->numtics        = 1;
    netbuffer->first          = tic;
    netbuffer->ack            = ack;
    netbuffer->received       = 0;
    netbuffer->hash_tic       = check >= logbook.base ? (uint32_t)check : UINT32_MAX;
    netbuffer->retransmitfrom = count;
    netbuffer->checksum       = NCMD_RETRANSMIT;
    for (int i = 0; i < 32; ++i) {
        int next = ack + 1 + i;
        if (ready(&logbook.inputs[player][next % HISTORY], next)) {
            netbuffer->received |= UINT32_C(1) << i;
        }
    }
    ticcmd_t *out = netbuffer->cmds;
    *out = *cmd;
    if (check >= logbook.base) {
        out->consistancy = folded(check);
        memcpy(out->subsystems, logbook.hashes[check % HISTORY], sizeof(out->subsystems));
    }
    for (unsigned part = 0; part < count; ++part) {
        netbuffer->starttic = part;
        out->count = cmd->count - part * PART_IDS;
        if (out->count > PART_IDS) {
            out->count = PART_IDS;
        }
        if (part) {
            memcpy(out->units, cmd->units + part * PART_IDS, out->count * sizeof(uint32_t));
        }
        doomcom->command    = CMD_SEND;
        doomcom->remotenode = node;
        I_NetCmd();
    }
}

void            D_ExchangeInputs(int elapsed) {
    if (elapsed < 1) {
        return;
    }
    uint64_t now   = I_GetTicks64();
    int      first = maketic;
    int      limit = frontier() + MAX_AHEAD + COMMAND_LEAD;
    for (int node = 1; node < doomcom->numnodes; ++node) {
        if (nodeingame[node] && logbook.ack[node] + MAX_AHEAD + COMMAND_LEAD < limit) {
            limit = logbook.ack[node] + MAX_AHEAD + COMMAND_LEAD;
        }
    }
    /* recover a slow local clock without running ahead of the fastest peer */
    if (maketic + elapsed < logbook.latest) {
        ++elapsed;
    }
    for (int i = 0; i < elapsed && maketic < limit && maketic < gametic / ticdup + COMMAND_LEAD; ++i) {
        int      slot  = maketic % HISTORY;
        input_t *input = &logbook.inputs[consoleplayer][slot];
        G_BuildTiccmd(&input->command);
        input->delivered   = false;
        input->number      = maketic + 1;
        input->parts       = input->total = 1;
        logbook.sent[slot] = now;
        for (int n = 1; n < doomcom->numnodes; ++n) {
            logbook.retry[n][slot] = 0;
        }
        nettics[0]         = ++maketic;
    }
    for (int node = 1; node < doomcom->numnodes && maketic > logbook.base; ++node) {
        if (!nodeingame[node]) {
            continue;
        }
        int      player = node <= consoleplayer ? node - 1 : node;
        int      ack    = logbook.ack[node];
        int      budget = SEND_BUDGET;
        uint64_t delay  = 2 * logbook.round_trip[node] + RTS_TICK_MS;
        /* a lost retry must not consume the entire prediction window on
         * a high-latency path. Allow six attempts within that window. */
        if (delay > WINDOW_MS / 6) {
            delay = WINDOW_MS / 6;
        }
        /* always send the newest input, even while the world is waiting.
         * Its acknowledgement can restart a stalled sender. Cover a single
         * loss with the previous input, then pace retries by the link RTT. */
        int fresh = first < maketic ? first : maketic - 1;
        for (int tic = fresh; tic < maketic; ++tic) {
            transmit(node, player, tic);
        }
        for (int tic = ack; tic < fresh && budget > 0; ++tic) {
            int      bit  = tic - ack - 1;
            uint32_t mask = logbook.sack[node];
            if (bit >= 0 && bit < 32 && (mask & (UINT32_C(1) << bit))) {
                continue;
            }
            uint64_t *retry = &logbook.retry[node][tic % HISTORY];
            bool      hole  = bit < 31 && (mask >> (bit + 1));
            bool      last  = tic == first - 1 && first < maketic;
            if (!last && (*retry ? now < *retry : !hole && now - logbook.sent[tic % HISTORY] < delay)) {
                continue;
            }
            transmit(node, player, tic);
            if (!last) {
                *retry = now + delay;
            }
            --budget;
        }
    }
}

static bool     save_point(const netresync_t *handlers, int tic) {
    /* retain the checkpoint preceding the first gap, plus more recent
     * checkpoints. A clean LAN only needs the current interval. */
    int end = frontier();
    for (int i = 0; i < CHECKPOINTS; ++i) {
        checkpoint_t *old = &logbook.saves[i];
        if (old->bytes && old->tic + 2 * INTERVAL <= end) {
            free(old->bytes);
            old->bytes = NULL;
        }
    }
    checkpoint_t *point = &logbook.saves[(tic / INTERVAL) % CHECKPOINTS];
    if (point->bytes && point->tic / INTERVAL == tic / INTERVAL) {
        return true;
    }
    free(point->bytes);
    *point = (checkpoint_t){.tic = tic, .sequence = P_PlanSequence()};
    net_checkpoint = true;
    bool ok        = handlers && handlers->save(&point->bytes, &point->length);
    net_checkpoint = false;
    return ok;
}

static bool     rewind_to(const netresync_t *handlers, int tic) {
    checkpoint_t *best = NULL;
    for (int i = 0; i < CHECKPOINTS; ++i) {
        checkpoint_t *point = &logbook.saves[i];
        if (!point->bytes) {
            continue;
        }
        if (point->tic > tic) {
            free(point->bytes);
            point->bytes = NULL;
        } else if (!best || point->tic > best->tic) {
            best = point;
        }
    }
    net_checkpoint = true;
    bool ok        = best && handlers && handlers->load(best->bytes, best->length);
    net_checkpoint = false;
    if (!ok) {
        return false;
    }
    P_RestorePlanSequence(best->sequence);
    gametic         = best->tic * ticdup;
    logbook.dirty   = INT_MAX;
    logbook.outcome = 0;
    ++net_rollbacks;
    return true;
}

bool            D_RestoreConfirmed(const netresync_t *handlers) {
    int end = frontier();
    return gametic / ticdup <= end || rewind_to(handlers, end);
}

/* only the interactive driver can replay the complete world loop. The
 * headless model remains a lockstep oracle for the same wire protocol. */
int             D_PredictTics(const netresync_t *handlers) {
    int tic = gametic / ticdup;
    logbook.predicting = handlers && ticdup == 1;
    if (logbook.dirty < tic) {
        logbook.replay_end = tic;
        if (!rewind_to(handlers, logbook.dirty)) {
            snprintf(neterror, sizeof(neterror), "Cannot restore local rollback checkpoint");
            return 0;
        }
        tic = gametic / ticdup;
    }
    net_replaying = tic < logbook.replay_end;
    int end = frontier();
    if (logbook.outcome && end >= logbook.outcome && !net_replaying && level.outcome) {
        G_ShowOutcome(level.outcome);
        logbook.outcome = 0;
    }
    /* bound both elapsed wall time and simulated time. Changing the
     * speed must not extend an existing gap beyond two real seconds. */
    int target = logbook.predicting ? maketic : end;
    net_waiting = false;
    if (target > end) {
        uint64_t age   = I_GetTicks64() - logbook.sent[end % HISTORY];
        int      limit = end + RTS_TICRATE * game_speed * WINDOW_MS / 100000;
        if (age >= WINDOW_MS || level.outcome) {
            limit = end;
        }
        if (target > limit) {
            target = limit;
            net_waiting = tic >= target;
        }
    }
    if (target < logbook.replay_end) {
        target = logbook.replay_end;
    }
    return target > tic ? (target - tic) * ticdup : 0;
}

const ticcmd_t *D_InputAt(int player, int tic) {
    if ((unsigned)player >= MAXPLAYERS || tic < 0 || tic == INT_MAX) {
        return NULL;
    }
    const input_t *input = &logbook.inputs[player][tic % HISTORY];
    return ready(input, tic) ? &input->command : NULL;
}

bool            D_Desync(void) {
    int end = frontier();
    if (end > gametic / ticdup) {
        end = gametic / ticdup;
    }
    while (logbook.checked < end) {
        int tic = logbook.checked++;
        for (int p = 0; p < doomcom->numplayers; ++p) {
            if (playeringame[p] && logbook.sample[p][tic % HISTORY] == tic + 1 && logbook.remote[p][tic % HISTORY] != folded(tic)) {
#ifdef RTS_ROLLBACK_DIAGNOSTICS
                const input_t *source = &logbook.inputs[p][logbook.source[p][tic % HISTORY]];
                D_ReportDesync(p, tic, gametic, &source->command, logbook.hashes[tic % HISTORY]);
#else
                netdesync = (struct netdesync_s){.tic = tic * ticdup, .detected = gametic, .player = p};
                snprintf(neterror, sizeof(neterror), "Player %d differs at confirmed tic %d", p + 1, tic);
#endif
                return true;
            }
        }
    }
    return false;
}

bool            D_PlayInputs(const netresync_t *handlers) {
    int tic = gametic / ticdup;
    if (tic >= maketic || logbook.dirty < tic) {
        return false;
    }
    net_replaying = tic < logbook.replay_end;
    if (tic >= frontier()) {
        if (!logbook.predicting || !save_point(handlers, tic)) {
            net_waiting = logbook.predicting;
            return false;
        }
        ++net_predicted;
    }
    if (net_replaying) {
        ++net_replayed;
    }
    G_ConsistencyVector(logbook.hashes[tic % HISTORY]);
    for (int p = 0; p < doomcom->numplayers; ++p) {
        input_t *input = &logbook.inputs[p][tic % HISTORY];
        if (playeringame[p] && ready(input, tic) && input->command.order != TC_NONE) {
            if (input->command.order != TC_CHAT || !input->delivered) {
                G_RunTiccmd(p, &input->command);
                input->delivered = true;
            }
        }
    }
    return true;
}

bool            D_DeferOutcome(void) {
    if (!logbook.predicting || (!net_replaying && gametic / ticdup < frontier())) {
        return false;
    }
    logbook.outcome = gametic / ticdup + 1;
    return true;
}
#endif
