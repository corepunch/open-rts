#include "engine.h"
#include "i_platform.h"
#include "i_udp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t insocket = -1;
static RtsAddress sendaddress[MAXNETNODES];
static doomcom_t communication;
doomcom_t *doomcom = &communication;

/* Explicit encoding: no host padding, pointers, enums or floats on the wire. */
/* Fixed part of one encoded command: scalars, then the consistency vector. */
#define CMD_HEADER (36 + 4 * CONSISTENCY_COUNT)
#define WIREMAX (8 + BACKUPTICS * TICCMD_WIRE_MAX)
static void put32(uint8_t *p, uint32_t v) {
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
           (uint32_t)p[2] << 8 | p[3];
}
uint32_t net_epoch;
/* Resync packets are the way out of a bad epoch, so they never depend on it. */
static uint32_t checksum(const uint8_t *p, size_t size, uint32_t flags) {
    uint32_t sum = 0x1234567 + (flags & NCMD_RESYNC ? 0 : net_epoch * UINT32_C(2654435761));
    for (size_t i = 4; i < size; ++i) sum += p[i] * (uint32_t)(i - 3);
    return sum & NCMD_CHECKSUM;
}

size_t G_EncodeTiccmd(uint8_t *wire, const ticcmd_t *c) {
    uint8_t *p = wire;
    put32(p, c->consistancy); put32(p + 4, c->order);
    put32(p + 8, (uint32_t)c->position.x); put32(p + 12, (uint32_t)c->position.y);
    put32(p + 16, (uint32_t)c->position.z);
    put32(p + 20, c->target); put32(p + 24, (uint32_t)c->product);
    put32(p + 28, c->count);
    for (int j = 0; j < CONSISTENCY_COUNT; ++j) put32(p + 32 + 4 * j, c->subsystems[j]);
    put32(p + 32 + 4 * CONSISTENCY_COUNT, c->queued);
    p += 4 + 4 * CONSISTENCY_COUNT;
    for (unsigned j = 0; j < c->count; ++j) put32(p + 32 + 4 * j, c->units[j]);
    size_t size = CMD_HEADER + 4 * c->count;
    if (c->order == TC_PATH) {
        p = wire + size;
        put32(p, c->path.count); put32(p + 4, c->path.mode);
        for (int j = 0; j < c->path.count; ++j) {
            put32(p + 8 + 8 * j, c->path.points[j].x);
            put32(p + 12 + 8 * j, c->path.points[j].y);
        }
        size += 8 + 8 * c->path.count;
    }
    if (c->order == TC_CHAT) {
        memcpy(wire + size, c->text, sizeof(c->text));
        size += sizeof(c->text);
    }
    return size;
}

size_t G_DecodeTiccmd(const uint8_t *wire, size_t size, ticcmd_t *c) {
    if (size < CMD_HEADER) return 0;
    const uint8_t *p = wire;
    if (get32(p + 4) > TC_MAX) return 0;
    c->consistancy = get32(p); c->order = get32(p + 4);
    c->position = (fixed3_t){ (int32_t)get32(p + 8), (int32_t)get32(p + 12), (int32_t)get32(p + 16) };
    c->target = get32(p + 20); c->product = (int32_t)get32(p + 24);
    c->count = get32(p + 28);
    if (c->order > TC_MAX || c->count > MAXCOMMANDUNITS ||
        c->count > (size - CMD_HEADER) / 4) return 0;
    for (int j = 0; j < CONSISTENCY_COUNT; ++j) c->subsystems[j] = get32(p + 32 + 4 * j);
    uint32_t queued = get32(p + 32 + 4 * CONSISTENCY_COUNT);
    if (queued > 1) return 0;
    c->queued = queued != 0;
    p += 4 + 4 * CONSISTENCY_COUNT;
    for (unsigned j = 0; j < c->count; ++j) c->units[j] = get32(p + 32 + 4 * j);
    size_t offset = CMD_HEADER + 4 * c->count;
    if (c->order == TC_PATH) {
        if (size - offset < 8) return 0;
        p = wire + offset;
        unsigned count = get32(p), mode = get32(p + 4);
        if (!count || count > MAXWAYPOINTS || mode > WP_ONCE ||
            count > (size - offset - 8) / 8) return 0;
        c->path.count = count; c->path.mode = mode;
        for (unsigned j = 0; j < count; ++j)
            c->path.points[j] = (ivec2_t){(int32_t)get32(p + 8 + 8 * j),
                                        (int32_t)get32(p + 12 + 8 * j)};
        offset += 8 + 8 * count;
    }
    if (c->order == TC_CHAT) {
        if (size - offset < sizeof(c->text) || !memchr(wire + offset, 0, sizeof(c->text))) return 0;
        memcpy(c->text, wire + offset, sizeof(c->text));
        offset += sizeof(c->text);
    }
    return offset;
}

static size_t encode(uint8_t *wire) {
    doomdata_t *packet = &doomcom->data;
    wire[4] = packet->retransmitfrom; wire[5] = packet->starttic;
    wire[6] = packet->player; wire[7] = packet->numtics;
    size_t size = 8;
#ifdef RTS_ROLLBACK
    if (packet->checksum & NCMD_RETRANSMIT) {
        put32(wire + 8,  packet->first);
        put32(wire + 12, packet->ack);
        put32(wire + 16, packet->received);
        put32(wire + 20, packet->hash_tic);
        size = 24;
    }
#endif
    for (int i = 0; i < packet->numtics; ++i) {
        size += G_EncodeTiccmd(wire + size, &packet->cmds[i]);
    }
    put32(wire, checksum(wire, size, packet->checksum) | (packet->checksum & ~NCMD_CHECKSUM));
    return size;
}

static bool decode(const uint8_t *wire, size_t size) {
    if (size < 8 || wire[7] > BACKUPTICS ||
        (get32(wire) & NCMD_CHECKSUM) != checksum(wire, size, get32(wire))) return false;
    doomdata_t packet = { .checksum = get32(wire), .retransmitfrom = wire[4],
        .starttic = wire[5], .player = wire[6], .numtics = wire[7] };
    size_t offset = 8;
#ifdef RTS_ROLLBACK
    if (packet.checksum & NCMD_RETRANSMIT) {
        if (size < 24 || packet.numtics != 1 || (packet.checksum & ~(NCMD_RETRANSMIT | NCMD_CHECKSUM))) {
            return false;
        }
        packet.first    = get32(wire + 8);
        packet.ack      = get32(wire + 12);
        packet.received = get32(wire + 16);
        packet.hash_tic = get32(wire + 20);
        offset          = 24;
    }
#endif
    for (int i = 0; i < packet.numtics; ++i) {
        size_t used = G_DecodeTiccmd(wire + offset, size - offset, &packet.cmds[i]);
        if (!used) return false;
        offset += used;
    }
    if (offset != size) return false;
    doomcom->data = packet;
    return true;
}


/* Session discovery is separate from Doom's tic protocol. The host relays
 * addressed tic packets so joiners only need one reachable UDP endpoint. */
enum { SESSION_MAGIC = 0x4f525453,
#ifdef RTS_ROLLBACK
       SESSION_VERSION = 11,
#else
       SESSION_VERSION = 9,
#endif
       JOIN = 1, WELCOME, REJECT, DATA, DISCOVER, OFFER, LEAVE, LOBBY,
       GAME_LENGTH = 32, MAP_LENGTH = 512,
       SETUP_LENGTH = 64, CHOICE_LENGTH = 8, CHAT_LENGTH = NETCHAT_LENGTH, CHAT_LINES = 32,
       CHAT_QUEUE = 4,
       /* join carries one name. Both replies carry the host's roster, even
        * when the last player joins just as the host starts the match. */
       ROSTER_SIZE = MAXPLAYERS * NET_NAME_SIZE,
       JOIN_SIZE = 8 + GAME_LENGTH + 1 + CHOICE_LENGTH + 8 + CHAT_LENGTH + NET_NAME_SIZE,
       /* lobby sends the next unread chat line (id 0 means none)
        * after the setup, map and chat acknowledgement, before the names. */
       LOBBY_SIZE = 10 + SETUP_LENGTH + MAP_LENGTH + 8 + CHAT_LENGTH + ROSTER_SIZE,
       WELCOME_SIZE = 10 + GAME_LENGTH + MAP_LENGTH + 1 + SETUP_LENGTH + ROSTER_SIZE + 1 };
char        player_name_utf8[65];
static char local_name[NET_NAME_SIZE];
static char player_names[MAXPLAYERS][NET_NAME_SIZE];
static bool hosting, joining, session_received;
static int joined;
static char session_game[GAME_LENGTH], session_map[MAP_LENGTH];
static char session_name[32];
/* Opaque game-defined lobby settings, relayed from host to joiners. */
static uint8_t session_setup[SETUP_LENGTH];
static size_t session_setup_size;
/* Each joiner's own lobby choice (e.g. race), resent with every JOIN until
 * the host launches. Index 0 is the joiner's local choice. */
static uint8_t session_choice[MAXNETNODES][CHOICE_LENGTH];
static size_t session_choice_size[MAXNETNODES];
static bool browsing, session_started, session_ready, menu_session;
/* A menu host launches explicitly; joiners wait in its lobby until then. */
static bool session_launched, session_lobby;
static int lobby_players;
/* Lobby chat: the host owns the log and relays it to joiners in LOBBY
 * replies. A joiner's lines go up with its JOIN retries until acknowledged. */
static char chat_log[CHAT_LINES][CHAT_LENGTH];
static uint32_t chat_total, chat_ack[MAXNETNODES], chat_sent;
static char chat_queue[CHAT_QUEUE][CHAT_LENGTH];
static int chat_queued;
static uint64_t session_time, session_retry, discovery_retry;
static uint64_t session_id;
static uint64_t joined_time[MAXNETNODES];
static netgame_t games[32];
static int numgames;

bool I_NetJoining(void) { return joining; }

static void copy_name(char *out, const char *name) {
    size_t n = 0;
    memset(out, 0, NET_NAME_SIZE);
    for (size_t i = 0; i < NET_NAME_SIZE - 1 && name[i]; ++i) {
        if ((unsigned char)name[i] >= 32 && (n || name[i] != ' ')) {
            out[n++] = name[i];
        }
    }
    while (n && out[n - 1] == ' ') {
        out[--n] = '\0';
    }
}

const char *G_PlayerName(void)                     {
    static char name[NET_NAME_SIZE];
    char        encoded[NET_NAME_SIZE];
    G_EncodeText(encoded, sizeof(encoded), player_name_utf8);
    copy_name(name, encoded);
    return name;
}

void        I_SetNetName(const char *name)         {
    copy_name(local_name, name ? name : G_PlayerName());
    if (hosting) {
        memcpy(player_names[0], local_name, NET_NAME_SIZE);
    }
}

const char *I_NetPlayerName(int player)            {
    return player >= 0 && player < MAXPLAYERS ? player_names[player] : "";
}

static void read_roster(const uint8_t *names)      {
    for (int i = 0; i < MAXPLAYERS; ++i) {
        copy_name(player_names[i], (const char *)names + i * NET_NAME_SIZE);
    }
}

static bool same_address(const RtsAddress *a, const RtsAddress *b) {
    return a->ipv4 == b->ipv4 && a->port == b->port;
}

static void send_wire(const uint8_t *wire, size_t size, const RtsAddress *to) {
    if (insocket >= 0) I_UdpSend(insocket, to, wire, (uint32_t)size);
}

static void session_header(uint8_t *wire, int kind, int player, int players) {
    put32(wire, SESSION_MAGIC);
    wire[4] = SESSION_VERSION; wire[5] = (uint8_t)kind;
    wire[6] = (uint8_t)player; wire[7] = (uint8_t)players;
}

static void reject_join(const RtsAddress *to, const char *reason) {
    uint8_t wire[264] = {0};
    session_header(wire, REJECT, 0, 0);
    snprintf((char *)wire + 8, sizeof(wire) - 8, "%s", reason);
    send_wire(wire, sizeof(wire), to);
}

/* fill the gap with the last joiner, including their name and choices. */
static void remove_joiner(int node) {
    if (node != joined) {
        sendaddress[node]         = sendaddress[joined];
        joined_time[node]         = joined_time[joined];
        session_choice_size[node] = session_choice_size[joined];
        chat_ack[node]            = chat_ack[joined];
        memcpy(session_choice[node], session_choice[joined], CHOICE_LENGTH);
        memcpy(player_names[node],   player_names[joined],   NET_NAME_SIZE);
    }
    memset(player_names[joined], 0, NET_NAME_SIZE);
    --joined;
}

static void append_chat(const char *line) {
    snprintf(chat_log[chat_total++ % CHAT_LINES], CHAT_LENGTH, "%.*s", CHAT_LENGTH - 1, line);
}

/* Returns a logical Doom node for DATA, or -1 for handled session traffic. */
static int session_packet(uint8_t *wire, size_t size, const RtsAddress *from) {
    if (size < 8 || get32(wire) != SESSION_MAGIC) return -1;
    if (wire[4] == SESSION_VERSION && wire[5] == DISCOVER && hosting &&
        session_started && !session_launched && size == 8 + GAME_LENGTH &&
        memchr(wire + 8, 0, GAME_LENGTH) && !strcmp((char *)wire + 8, session_game)) {
        uint8_t reply[16 + GAME_LENGTH + sizeof(session_name) + MAP_LENGTH] = {0};
        session_header(reply, OFFER, joined + 1, doomcom->numplayers);
        memcpy(reply + 8, session_game, GAME_LENGTH);
        memcpy(reply + 8 + GAME_LENGTH, session_name, sizeof(session_name));
        memcpy(reply + 8 + GAME_LENGTH + sizeof(session_name), session_map, MAP_LENGTH);
        put32(reply + sizeof(reply) - 8, (uint32_t)(session_id >> 32));
        put32(reply + sizeof(reply) - 4, (uint32_t)session_id);
        send_wire(reply, sizeof(reply), from);
        return -1;
    }
    if (browsing && wire[4] == SESSION_VERSION && wire[5] == OFFER &&
        size == 16 + GAME_LENGTH + sizeof(session_name) + MAP_LENGTH &&
        wire[7] >= 2 && wire[7] <= MAXPLAYERS && wire[6] >= 1 && wire[6] < wire[7] &&
        memchr(wire + 8, 0, GAME_LENGTH) && !strcmp((char *)wire + 8, session_game) &&
        memchr(wire + 8 + GAME_LENGTH, 0, sizeof(session_name)) &&
        memchr(wire + 8 + GAME_LENGTH + sizeof(session_name), 0, MAP_LENGTH)) {
        char address[64];
        snprintf(address, sizeof(address), "%u.%u.%u.%u:%u", from->ipv4 >> 24,
                 (from->ipv4 >> 16) & 255, (from->ipv4 >> 8) & 255, from->ipv4 & 255,
                 (unsigned)from->port);
        uint64_t id = (uint64_t)get32(wire + size - 8) << 32 | get32(wire + size - 4);
        if (!id) return -1;
        int i = 0;
        while (i < numgames && games[i].id != id) ++i;
        if (i == numgames && numgames == 32) return -1;
        /* Keep the first reachable endpoint when several host NICs reply. */
        if (i < numgames) strcpy(address, games[i].address);
        if (i == numgames) ++numgames;
        games[i] = (netgame_t){.players = wire[6], .capacity = wire[7], .id = id, .seen = I_GetTicks64()};
        strcpy(games[i].address, address);
        strcpy(games[i].name, (char *)wire + 8 + GAME_LENGTH);
        strcpy(games[i].map, (char *)wire + 8 + GAME_LENGTH + sizeof(session_name));
        return -1;
    }
    if (browsing) return -1;
    int node = 1;
    if (hosting) {
        while (node <= joined && !same_address(from, &sendaddress[node])) ++node;
        if (wire[5] == JOIN) {
            if (size != JOIN_SIZE || wire[4] != SESSION_VERSION ||
                !memchr(wire + 8, 0, GAME_LENGTH) ||
                strcmp((char *)wire + 8, session_game) || wire[8 + GAME_LENGTH] > CHOICE_LENGTH) {
                reject_join(from, "Network game or session version mismatch"); return -1;
            }
            if (node > joined) {
                if (joined == doomcom->numplayers - 1 || session_launched) {
                    reject_join(from, "Server is full; late joining is not supported"); return -1;
                }
                sendaddress[node] = *from;
                copy_name(player_names[node], (const char *)wire + JOIN_SIZE - NET_NAME_SIZE);
                session_choice_size[node] = 0;
                chat_ack[node] = 0;
                ++joined;
                printf("Player %d joined (%d/%d).\n", node + 1, joined + 1, doomcom->numplayers);
                fflush(stdout);
            }
            joined_time[node] = I_GetTicks64();
            /* Command-line hosts start as soon as the roster is full. */
            if (!menu_session && joined == doomcom->numplayers - 1) session_launched = true;
            if (!session_launched) {
                session_choice_size[node] = wire[8 + GAME_LENGTH];
                memcpy(session_choice[node], wire + 9 + GAME_LENGTH, CHOICE_LENGTH);
                const uint8_t *chat = wire + 9 + GAME_LENGTH + CHOICE_LENGTH;
                uint32_t seen = get32(chat), sequence = get32(chat + 4);
                char *text = (char *)chat + 8;
                if (sequence == chat_ack[node] + 1 && memchr(text, 0, CHAT_LENGTH) && text[0]) {
                    append_chat(text);
                    chat_ack[node] = sequence;
                }
                /* Nobody loads until the host launches the full roster. Until
                 * then a joiner sees its slot and the current lobby setup. */
                uint8_t reply[LOBBY_SIZE] = {0};
                session_header(reply, LOBBY, node, doomcom->numplayers);
                reply[8] = (uint8_t)(joined + 1);
                reply[9] = (uint8_t)session_setup_size;
                memcpy(reply + 10, session_setup, SETUP_LENGTH);
                memcpy(reply + 10 + SETUP_LENGTH, session_map, MAP_LENGTH);
                uint8_t *line = reply + 10 + SETUP_LENGTH + MAP_LENGTH;
                put32(line, chat_ack[node]);
                /* Lines older than the log are gone; resume at the oldest. */
                uint32_t next = seen + 1, oldest = chat_total > CHAT_LINES ? chat_total - CHAT_LINES + 1 : 1;
                if (next < oldest) next = oldest;
                if (seen < chat_total) {
                    put32(line + 4, next);
                    memcpy(line + 8, chat_log[(next - 1) % CHAT_LINES], CHAT_LENGTH);
                }
                memcpy(reply + LOBBY_SIZE - ROSTER_SIZE, player_names, ROSTER_SIZE);
                send_wire(reply, sizeof(reply), from);
                return -1;
            }
            /* Earlier joiners retry and receive the same assignment even
             * after the host has loaded. */
            uint8_t reply[WELCOME_SIZE] = {0};
            session_header(reply, WELCOME, node, doomcom->numplayers);
            reply[8] = (uint8_t)doomcom->ticdup; reply[9] = (uint8_t)doomcom->extratics;
            memcpy(reply + 10, session_game, GAME_LENGTH);
            memcpy(reply + 10 + GAME_LENGTH, session_map, MAP_LENGTH);
            reply[10 + GAME_LENGTH + MAP_LENGTH] = (uint8_t)session_setup_size;
            memcpy(reply + 11 + GAME_LENGTH + MAP_LENGTH, session_setup, SETUP_LENGTH);
            memcpy(reply + WELCOME_SIZE - 1 - ROSTER_SIZE, player_names, ROSTER_SIZE);
            reply[WELCOME_SIZE - 1] = (uint8_t)game_speed;
            send_wire(reply, sizeof(reply), from);
            return -1;
        }
        if (node > joined) return -1;
        if (!session_launched && wire[4] == SESSION_VERSION && wire[5] == LEAVE && size == 8) {
            remove_joiner(node);
            return -1;
        }
    } else if (!same_address(from, &sendaddress[1])) return -1;
    if (wire[4] != SESSION_VERSION) return -1;
    if (joining && !session_received && wire[5] == REJECT && size > 8 &&
        memchr(wire + 8, 0, size - 8)) {
        snprintf(neterror, sizeof(neterror), "%.*s", (int)sizeof(neterror) - 1, (char *)wire + 8);
        return -1;
    }
    if (joining && !session_received && wire[5] == LOBBY) {
        if (size != LOBBY_SIZE || wire[7] < 2 || wire[7] > MAXPLAYERS ||
            wire[6] < 1 || wire[6] >= wire[7] || wire[8] <= wire[6] || wire[8] > wire[7] ||
            wire[9] > SETUP_LENGTH || !memchr(wire + 10 + SETUP_LENGTH, 0, MAP_LENGTH)) return -1;
        doomcom->consoleplayer = wire[6];
        /* The host may open or close seats until it launches. */
        doomcom->numplayers = doomcom->numnodes = wire[7];
        memcpy(session_map, wire + 10 + SETUP_LENGTH, MAP_LENGTH);
        const uint8_t *line = wire + 10 + SETUP_LENGTH + MAP_LENGTH;
        uint32_t acked = get32(line), id = get32(line + 4);
        /* The host acknowledged the queued line: drop it, send the next. */
        if (chat_queued && acked == chat_sent) {
            memmove(chat_queue[0], chat_queue[1], (size_t)--chat_queued * CHAT_LENGTH);
            if (chat_queued) ++chat_sent;
            session_retry = 0;
        }
        if (id > chat_total && memchr(line + 8, 0, CHAT_LENGTH)) {
            chat_total = id - 1;
            append_chat((const char *)line + 8);
            session_retry = 0; /* More lines may follow. */
        }
        lobby_players = wire[8];
        read_roster(wire + LOBBY_SIZE - ROSTER_SIZE);
        session_setup_size = wire[9];
        memcpy(session_setup, wire + 10, SETUP_LENGTH);
        session_lobby = true;
        session_time = I_GetTicks64(); /* The startup timeout counts host silence. */
        return -1;
    }
    if (joining && !session_received && wire[5] == WELCOME) {
        if (size != WELCOME_SIZE || wire[7] < 2 || wire[7] > MAXPLAYERS ||
            wire[6] < 1 || wire[6] >= wire[7] || wire[8] < 1 || wire[8] > 9 || wire[9] > 1 ||
            !memchr(wire + 10, 0, GAME_LENGTH) || strcmp((char *)wire + 10, session_game) ||
            !memchr(wire + 10 + GAME_LENGTH, 0, MAP_LENGTH) ||
            wire[10 + GAME_LENGTH + MAP_LENGTH] > SETUP_LENGTH ||
            wire[WELCOME_SIZE - 1] < 10 || wire[WELCOME_SIZE - 1] > 200) return -1;
        memcpy(session_map, wire + 10 + GAME_LENGTH, MAP_LENGTH);
        session_setup_size = wire[10 + GAME_LENGTH + MAP_LENGTH];
        memcpy(session_setup, wire + 11 + GAME_LENGTH + MAP_LENGTH, SETUP_LENGTH);
        doomcom->consoleplayer = wire[6];
        doomcom->numplayers = doomcom->numnodes = wire[7];
        doomcom->ticdup = wire[8]; doomcom->extratics = wire[9];
        D_SetGameSpeed(wire[WELCOME_SIZE - 1]);
        read_roster(wire + WELCOME_SIZE - 1 - ROSTER_SIZE);
        session_received = true;
        return -1;
    }
    if (wire[5] != DATA || size < 16 || !decode(wire + 8, size - 8)) return -1;
    int player = doomcom->data.player, destination = wire[6];
    if (player >= doomcom->numplayers || destination >= doomcom->numplayers ||
        player == destination) return -1;
    if (hosting) {
        if (player != node) return -1;
        if (destination) {
            if (destination <= joined) send_wire(wire, size, &sendaddress[destination]);
            return -1;
        }
        return node;
    }
    if (!session_received || destination != doomcom->consoleplayer) return -1;
    return player < doomcom->consoleplayer ? player + 1 : player;
}

static bool begin_session(const char *game, const char *map) {
    if (strlen(game) >= GAME_LENGTH || strlen(map) >= MAP_LENGTH ||
        (hosting && !map[0])) {
        snprintf(neterror, sizeof(neterror), "Network game/map name is missing or too long");
        return false;
    }
    if (hosting && (map[0] == '/' || strstr(map, "..") || strchr(map, '\\'))) {
        snprintf(neterror, sizeof(neterror), "Network maps must be relative to the data root, without '..'");
        return false;
    }
    strcpy(session_game, game);
    I_SetNetName(NULL);
    strcpy(session_map, map);
    snprintf(session_name, sizeof(session_name), "%s", game);
    session_started = true;
    session_time = I_GetTicks64();
    session_id = I_UdpSessionId(insocket);
    if (!session_id) session_id = 1;
    session_retry = 0;
    return true;
}

int I_NetPlayerCount(void) {
    return hosting ? joined + 1 : session_received ? doomcom->numplayers : session_lobby ? lobby_players : 1;
}
bool I_NetLobby(void) { return joining && session_lobby && !session_received; }
const char *I_NetMap(void) { return session_map; }
bool I_NetMenuSession(void) { return menu_session; }

int I_PollNetGame(char *map, size_t capacity) {
    if (neterror[0]) return -1;
    uint64_t now = I_GetTicks64();
    if (joining && !session_received && now >= session_retry) {
        uint8_t wire[JOIN_SIZE] = {0};
        session_header(wire, JOIN, 0, 0);
        memcpy(wire + 8, session_game, GAME_LENGTH);
        wire[8 + GAME_LENGTH] = (uint8_t)session_choice_size[0];
        memcpy(wire + 9 + GAME_LENGTH, session_choice[0], CHOICE_LENGTH);
        memcpy(wire + JOIN_SIZE - NET_NAME_SIZE, local_name, NET_NAME_SIZE);
        uint8_t *chat = wire + 9 + GAME_LENGTH + CHOICE_LENGTH;
        put32(chat, chat_total);
        if (chat_queued) {
            put32(chat + 4, chat_sent);
            memcpy(chat + 8, chat_queue[0], CHAT_LENGTH);
        }
        send_wire(wire, sizeof(wire), &sendaddress[1]);
        session_retry = now + 250;
    }
    if (hosting && !session_launched)
        for (int i = 1; i <= joined; ) {
            if (now - joined_time[i] > 5000) remove_joiner(i);
            else ++i;
        }
    doomcom->command = CMD_GET;
    I_NetCmd();
    if (neterror[0]) return -1;
    if ((hosting && session_launched) || (joining && session_received)) {
        if (!session_map[0] || session_map[0] == '/' || strstr(session_map, "..") ||
            strchr(session_map, '\\') || strlen(session_map) >= capacity) {
            snprintf(neterror, sizeof(neterror), "Network maps must be relative to the data root, without '..'");
            return -1;
        }
        strcpy(map, session_map);
        session_ready = true;
        return 1;
    }
    now = I_GetTicks64(); /* A LOBBY just received may have advanced session_time. */
    if (session_started && !(hosting && menu_session) && now - session_time >= 60000) {
        snprintf(neterror, sizeof(neterror), "Network startup timed out waiting for %s", hosting ? "players" : "host");
        return -1;
    }
    return 0;
}

bool I_StartNetGame(const char *game, char *map, size_t capacity) {
    if (!hosting && !joining) return true;
    if (!session_started && !begin_session(game, map)) return false;
    if (session_ready) {
        if (strlen(session_map) >= capacity) {
            snprintf(neterror, sizeof(neterror), "Network map name is too long");
            return false;
        }
        strcpy(map, session_map);
        menu_session = false;
        return true;
    }
    if (hosting)
        printf("Hosting %s: %s; waiting for %d players on UDP.\n", game, map, doomcom->numplayers);
    else printf("Joining %s; waiting for the host's map.\n", game);
    fflush(stdout);
    while (!neterror[0]) {
        SDL_Event event;
        while (I_PollEvent(&event)) {
            if (event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) {
                if (event.type == SDL_QUIT) I_PushEvent(&event);
                snprintf(neterror, sizeof(neterror), "Network startup cancelled"); return false;
            }
        }
        int status = I_PollNetGame(map, capacity);
        if (status < 0) return false;
        if (status > 0) {
            menu_session = false;
            printf("Session ready: player %d/%d, map %s.\n",
                   doomcom->consoleplayer + 1, doomcom->numplayers, map);
            fflush(stdout);
            return true;
        }
        I_Delay(10);
    }
    return false;
}

static bool number(const char *s, int min, int max, int *out) {
    char *end;
    long value = strtol(s, &end, 10);
    if (!*s || *end || value < min || value > max) return false;
    *out = (int)value;
    return true;
}

static int default_port(void) {
    const char *value = getenv("OPEN_RTS_NET_PORT");
    int port;
    return value && number(value, 1, 65535, &port) ? port : 5029;
}

bool I_InitNetwork(int *argc, char **argv) {
    I_ShutdownNetwork();
    *doomcom = (doomcom_t){ .id = DOOMCOM_ID, .numnodes = 1, .numplayers = 1, .ticdup = 1 };
    neterror[0] = '\0';
    netgame = false;
    hosting = joining = session_received = false;
    session_launched = session_lobby = false;
    lobby_players = 0;
    chat_total = chat_sent = 0;
    chat_queued = 0;
    memset(chat_ack, 0, sizeof(chat_ack));
    memset(session_choice_size, 0, sizeof(session_choice_size));
    browsing = session_started = session_ready = menu_session = false;
    numgames = 0;
    discovery_retry = 0;
    session_name[0] = '\0';
    joined = 0;
    memset(player_names, 0, sizeof(player_names));
    memset(sendaddress, 0, sizeof(sendaddress));
    memset(session_game, 0, sizeof(session_game));
    memset(session_map, 0, sizeof(session_map));
    memset(session_setup, 0, sizeof(session_setup));
    session_setup_size = 0;
    const char *hosts[MAXPLAYERS - 1];
    int hostcount = 0, port = default_port(), output = 1, players = 2;
    bool port_set = false, players_set = false;
    for (int i = 1; i < *argc; ++i) {
        const char *arg = argv[i];
        if (arg[0] == '-' && arg[1] == '-') ++arg;
        if (!strcmp(arg, "-host")) {
            if (netgame) goto usage;
            netgame = hosting = true;
        } else if (!strcmp(arg, "-join")) {
            if (netgame || ++i == *argc || !argv[i][0]) goto usage;
            netgame = joining = true;
            hosts[hostcount++] = argv[i];
        } else if (!strcmp(arg, "-players")) {
            if (players_set || ++i == *argc || !number(argv[i], 2, MAXPLAYERS, &players)) goto usage;
            players_set = true;
        } else if (!strcmp(arg, "-net")) {
            int player;
            if (netgame || ++i == *argc || !number(argv[i], 1, MAXPLAYERS, &player)) goto usage;
            netgame = true;
            doomcom->consoleplayer = player - 1;
            while (i + 1 < *argc && argv[i + 1][0] != '-') {
                if (hostcount == MAXPLAYERS - 1) goto usage;
                hosts[hostcount++] = argv[++i];
            }
        } else if (!strcmp(arg, "-port") || !strcmp(arg, "-dup")) {
            bool isport = !strcmp(arg, "-port");
            if (isport) port_set = true;
            if (++i == *argc || !number(argv[i], 1, isport ? 65535 : 9,
                                       isport ? &port : &doomcom->ticdup)) goto usage;
        } else if (!strcmp(arg, "-extratic")) {
            doomcom->extratics = 1;
        } else {
            argv[output++] = argv[i];
        }
    }
    *argc = output; argv[output] = NULL;
    if (players_set && !hosting) goto usage;
    if (!netgame) return true;
#ifdef RTS_EMBEDDED
    if (!rts_host || !rts_host->network) {
        netgame = hosting = joining = false;
        snprintf(neterror, sizeof(neterror), "Networking is unavailable in this host");
        return false;
    }
#endif
    if (!hosting && (!hostcount || doomcom->consoleplayer > hostcount)) goto usage;
    doomcom->numplayers = doomcom->numnodes = hosting ? players : hostcount + 1;
    for (int i = 0; i < hostcount; ++i) {
        char host[256];
        if (strlen(hosts[i]) >= sizeof(host)) goto usage;
        strcpy(host, hosts[i][0] == '.' ? hosts[i] + 1 : hosts[i]);
        char *colon = strrchr(host, ':');
        int remoteport = joining ? default_port() : port;
        if (colon) { *colon++ = '\0'; if (!number(colon, 1, 65535, &remoteport)) goto usage; }
        RtsAddress *address = &sendaddress[i + 1];
        address->port = (uint16_t)remoteport;
        if (!I_UdpResolve(host, false, &address->ipv4)) return false;
        for (int j = 1; j <= i; ++j)
            if (same_address(&sendaddress[j], address)) goto usage;
    }
    if (joining && !port_set) port = 0; /* OS-assigned client port permits same-machine play. */
    insocket = I_UdpOpen((uint16_t)port);
    return insocket >= 0;
usage:
    snprintf(neterror, sizeof(neterror), "Usage: --host [--players 2..%d] [--port 5029] | --join host[:port] | --net <1..%d> <peer[:port]> ...; --dup 1..9 --extratic",
             MAXPLAYERS, MAXPLAYERS);
    return false;
}

bool I_HostNetGame(const char *game, const char *name, const char *map, int players) {
    char count[16];
    snprintf(count, sizeof(count), "%d", players);
    char *args[] = {"menu", "--host", "--players", count, NULL};
    int argc = 4;
    if (!I_InitNetwork(&argc, args) || !begin_session(game, map)) return false;
    snprintf(session_name, sizeof(session_name), "%s", name);
    menu_session = true;
    return true;
}

bool I_SetNetSetup(const void *data, size_t size) {
    if (!hosting || size > SETUP_LENGTH) return false;
    memcpy(session_setup, data, size);
    session_setup_size = size;
    return true;
}

bool I_SetNetPlayers(int players) {
    if (!hosting || !menu_session || session_launched || players < 2 || players > MAXPLAYERS ||
        players < joined + 1) return false;
    doomcom->numplayers = doomcom->numnodes = players;
    return true;
}

bool I_LaunchNetGame(void) {
    if (!hosting || !menu_session || joined != doomcom->numplayers - 1) return false;
    session_launched = true;
    return true;
}

bool I_SetNetChoice(const void *data, size_t size) {
    if (!joining || size > CHOICE_LENGTH) return false;
    memcpy(session_choice[0], data, size);
    session_choice_size[0] = size;
    session_retry = 0; /* Send it with the next poll. */
    return true;
}

bool I_SendNetChat(const char *line) {
    if (!line[0] || session_launched || session_received) return false;
    if (hosting && menu_session) { append_chat(line); return true; }
    if (!joining || !session_lobby || chat_queued == CHAT_QUEUE) return false;
    snprintf(chat_queue[chat_queued], CHAT_LENGTH, "%s", line);
    if (!chat_queued++) ++chat_sent;
    session_retry = 0;
    return true;
}

int I_NetChatCount(void) { return (int)chat_total; }

const char *I_NetChatLine(int id) {
    if (id < 1 || (uint32_t)id > chat_total || chat_total - (uint32_t)id >= CHAT_LINES) return NULL;
    return chat_log[(id - 1) % CHAT_LINES];
}

size_t I_NetChoice(int player, void *data, size_t capacity) {
    if (!hosting || player < 1 || player > joined) return 0;
    size_t size = session_choice_size[player] < capacity ? session_choice_size[player] : capacity;
    memcpy(data, session_choice[player], size);
    return size;
}

size_t I_NetSetup(void *data, size_t capacity) {
    size_t size = session_setup_size < capacity ? session_setup_size : capacity;
    memcpy(data, session_setup, size);
    return size;
}

bool I_JoinNetGame(const char *game, const char *address) {
    char *args[] = {"menu", "--join", (char *)address, NULL};
    int argc = 3;
    if (!I_InitNetwork(&argc, args) || !begin_session(game, "")) return false;
    menu_session = true;
    return true;
}

bool I_OpenNetBrowser(const char *game) {
    if (!I_JoinNetGame(game, "255.255.255.255")) return false;
    joining = session_started = netgame = menu_session = false;
    browsing = true;
    if (!I_UdpBroadcast(insocket)) {
        I_ShutdownNetwork();
        browsing = false;
        return false;
    }
    I_QueryNetGames(NULL);
    return true;
}

void I_QueryNetGames(const char *address) {
    if (!browsing) return;
    uint8_t wire[8 + GAME_LENGTH] = {0};
    session_header(wire, DISCOVER, 0, 0);
    memcpy(wire + 8, session_game, GAME_LENGTH);
    RtsAddress to = { .ipv4 = UINT32_MAX, .port = (uint16_t)default_port() };
    if (address) {
        char host[64];
        if (strlen(address) >= sizeof(host)) return;
        strcpy(host, address);
        char *colon = strchr(host, ':');
        int port = to.port;
        if (colon) { *colon++ = '\0'; if (!number(colon, 1, 65535, &port)) return; }
        to.port = (uint16_t)port;
        if (!I_UdpResolve(host, true, &to.ipv4)) return;
    }
    send_wire(wire, sizeof(wire), &to);
    discovery_retry = I_GetTicks64() + 1000;
}

const netgame_t *I_NetGames(int *count) {
    if (browsing) {
        uint64_t now = I_GetTicks64();
        if (now >= discovery_retry) I_QueryNetGames(NULL);
        doomcom->command = CMD_GET;
        I_NetCmd();
        /* An OFFER received above may have a later timestamp than the
         * start of this poll. Use the same clock after recording offers. */
        now = I_GetTicks64();
        for (int i = 0; i < numgames; ) {
            if (now - games[i].seen > 3000) {
                memmove(&games[i], &games[i + 1], (size_t)(--numgames - i) * sizeof(*games));
            } else ++i;
        }
    }
    *count = numgames;
    return games;
}

void I_CancelNetGame(void) {
    if (!session_ready && insocket >= 0) {
        if (hosting)
            for (int i = 1; i <= joined; ++i) reject_join(&sendaddress[i], "Host cancelled the session");
        if (joining) {
            uint8_t wire[8];
            session_header(wire, LEAVE, 0, 0);
            send_wire(wire, sizeof(wire), &sendaddress[1]);
        }
    }
    int argc = 1;
    char *args[] = {"menu", NULL};
    I_InitNetwork(&argc, args);
}

void I_NetCmd(void) {
    uint8_t wire[WIREMAX + 9];
    if (doomcom->command == CMD_SEND) {
        int node = doomcom->remotenode;
        size_t size;
        if (hosting || joining) {
            int player = node <= doomcom->consoleplayer ? node - 1 : node;
            session_header(wire, DATA, player, doomcom->numplayers);
            size = 8 + encode(wire + 8);
        } else size = encode(wire);
        send_wire(wire, size, &sendaddress[joining ? 1 : node]);
        return;
    }
    doomcom->remotenode = -1;
    if (insocket < 0) return;
    /* Bound work so unrelated traffic cannot starve input and rendering. */
    for (int attempt = 0; attempt < 64; ++attempt) {
        RtsAddress from;
        int32_t size = I_UdpReceive(insocket, &from, wire, sizeof(wire));
        if (!size) return;
        if (hosting || joining || browsing) {
            int node = session_packet(wire, (size_t)size, &from);
            if (node < 0) continue;
            doomcom->remotenode = node; doomcom->datalength = (int)size - 8;
            return;
        }
        for (int node = 1; node < doomcom->numnodes; ++node) {
            if (!same_address(&from, &sendaddress[node])) continue;
            if (!decode(wire, (size_t)size)) break;
            doomcom->remotenode = node; doomcom->datalength = (int)size;
            return;
        }
    }
}

void I_ShutdownNetwork(void) {
    if (insocket >= 0) I_UdpClose(insocket);
    insocket = -1;
}
