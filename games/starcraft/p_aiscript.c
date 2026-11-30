#include "sc_local.h"
#include <stdio.h>
#include <string.h>

/* Run AI Script (15) and At Location (16) reach the retail gate 0x489eb0: it
 * checks the in-game player type, searches the loaded aiscript.bin for the
 * id, and only then starts a script thread (0x489f20). A gated-out owner and
 * an absent id do nothing at all.
 *
 * aiscript.bin keeps the original layout: a table of 16-byte entries (id,
 * file offset, string, flags) ended by a zero id, the bytecode, a second copy
 * of the table and four bytes. A script runs to the next higher start, or to
 * the copy for the last one. The utility scripts the campaigns run are one
 * command followed by stop (0x24) or fatal_error (0x28); the interpreter
 * 0x48a0b0 would stop there too, so running the command when the action
 * fires is the same sequence.
 *
 * Multi-command scripts (campaign AI, melee AI) are interpreted here.
 * Production commands (build/train/upgrade/tech) are NOOP: the shared
 * planner's faction opening already encodes the retail build order.
 * Attack-wave commands (attack_clear/prepare/do) are also NOOP because the
 * wave scheduler runs independently. Control flow (goto/wait/call/return/
 * random_jump/race_jump/groundmap_jump) and utility side-effects
 * (player_enemy/ally, switch_rescue, enter_bunker, send_suicide) execute
 * fully. */

/* Per-owner multi-command interpreter state.  Reset on asset-root change. */
typedef struct {
    uint32_t id;         /* Script id (0 = idle). */
    uint32_t pc;         /* Byte offset inside the script. */
    int      wait_ms;    /* Remaining wait in ms; blocked while > 0. */
    uint32_t stack[8];   /* Return-address stack (absolute file offsets). */
    int      depth;      /* Call-stack depth. */
} ais_interp_t;
static ais_interp_t interp[8];

/* LCG for random_jump; kept separate from the game RNG so it does not enter
 * the consistency hash. */
static uint32_t ais_rng;
static uint8_t ais_rand(void) {
    ais_rng = ais_rng * 1664525u + 1013904223u;
    return (uint8_t)(ais_rng >> 24);
}

/* Operand byte count per opcode (indices 0x00-0x4f).
 * 255 marks the debug opcode whose operands are a u16 followed by a
 * NUL-terminated string. */
static const uint8_t opsize[0x50] = {
/* 0x0_ */ 2, 4, 2, 0, 0, 3, 4, 4, 3, 3, 3, 0, 3, 0, 0, 0,
/* 0x1_ */ 0, 0, 0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 1,
/* 0x2_ */ 0, 0, 1, 0, 0, 0, 0, 255, 0, 0, 0, 0, 0, 1, 2, 0,
/* 0x3_ */ 3, 3, 0, 0, 0, 0, 0, 2, 0, 6, 3, 1, 2, 3, 3, 2,
/* 0x4_ */ 2, 0, 2, 1, 2, 3, 3, 0, 2, 3, 2, 3, 3, 0, 0, 0,
};

/* One AI-script tick at 24 Hz (retail ≈ 1/24 s). */
#define AIS_TICK_MS 42

static blob_t bin;
static char bin_root[1024];
static bool bin_tried;

void sc_aiscript_root(const char *root) {
    const char *want = root && *root ? root : g_game_default_root;
    if (bin_root[0] && !strcmp(bin_root, want)) return;
    W_FreeFile(&bin);
    bin = (blob_t){0};
    bin_tried = false;
    snprintf(bin_root, sizeof(bin_root), "%s", want);
    memset(interp, 0, sizeof(interp));
}

static const blob_t *aiscript_bin(void) {
    if (!bin_tried) {
        bin_tried = true;
        if (!bin_root[0]) snprintf(bin_root, sizeof(bin_root), "%s", g_game_default_root);
        sc_read(bin_root, "scripts/aiscript.bin", &bin);
    }
    return bin.size ? &bin : NULL;
}

/* The bytes of one script, or NULL when the id is absent. */
static const uint8_t *script_bytes(uint32_t id, uint32_t *size) {
    const blob_t *b = aiscript_bin();
    if (!b || b->size < 32) return NULL;
    unsigned n = 0;
    while ((n + 1) * 16 <= b->size / 2 && read_u32_le(b->bytes + n * 16)) n++;
    uint32_t limit = (uint32_t)b->size - n * 16 - 4;
    if (!n || limit < n * 16 || memcmp(b->bytes + limit, b->bytes, n * 16)) return NULL;
    uint32_t start = 0;
    for (unsigned i = 0; i < n; i++) if (read_u32_le(b->bytes + i * 16) == id) {
        start = read_u32_le(b->bytes + i * 16 + 4);
        break;
    }
    if (!start || start >= limit) return NULL;
    uint32_t end = limit;
    for (unsigned i = 0; i < n; i++) {
        uint32_t next = read_u32_le(b->bytes + i * 16 + 4);
        if (next > start && next < end) end = next;
    }
    *size = end - start;
    return b->bytes + start;
}

/* True when the script is one command the engine can carry out followed by
 * stop or fatal_error. send_suicide (0x1f) is the only one of them with an
 * operand byte; 1 (SuiR) runs, 0 (Suic) needs AI regions. */
static bool one_command(const uint8_t *code, uint32_t len, unsigned *op, unsigned *arg) {
    if (!len) return false;
    *op = code[0];
    *arg = 0;
    uint32_t at = 1;
    if (*op == 0x1f) {
        if (len < 3) return false;
        *arg = code[1];
        at = 2;
    } else if (*op != 0x20 && *op != 0x21 && *op != 0x25 && *op != 0x26 &&
               *op != 0x29 && *op != 0x2a && *op != 0x2f) return false;
    return at < len && (code[at] == 0x24 || code[at] == 0x28);
}

/* player_enemy (0x483100) and player_ally (0x483170) walk the location and
 * write one direction of the relation table; send_suicide, move_dt,
 * value_area and clear_combatdata need planner state the engine does not
 * have. */
static bool run_one(sc_mission_t *m, int owner, uint32_t location, unsigned op, unsigned arg) {
    switch (op) {
    case 0x1f:
        if (arg != 1) return false; /* Suic binds AI regions. */
        sc_ai_suicide_rush(m, owner);
        break;
    case 0x20: sc_ai_relation(m, owner, location, false); break;
    case 0x21: sc_ai_relation(m, owner, location, true); break;
    case 0x25: sc_ai_switch_rescue(m, owner); break;
    case 0x29: sc_ai_enter_bunker(m, owner, location); break;
    default: return false;
    }
    return true;
}

void sc_ai_script_start(sc_mission_t *m, int owner, uint32_t id, uint32_t location) {
    if (!m || owner < 0 || owner >= 8) return;
    int kind = m->owners[owner];
    /* Type 1 (Computer) may run any id; type 7 (Neutral) only Rscu and
     * EnBk; every other type, human slots included, does nothing. */
    bool may = kind == 5 || (kind == 7 && (id == UINT32_C(0x75637352) || /* Rscu */
                                           id == UINT32_C(0x6b426e45))); /* EnBk */
    if (!may) return;
    uint32_t len = 0;
    const uint8_t *code = script_bytes(id, &len);
    if (!code) { sc_ai_script_fallback(m, id); return; }
    sc_ai_script_t *script = &m->ai_script[owner];
    script->id = id;
    script->location = location;
    script->runs++;
    /* The shared planner follows the thread only for a Computer owner; a
     * Neutral one that Rscu converts must not start building. */
    if (kind == 5) m->ai_on[owner] = true;
    unsigned op = 0, arg = 0;
    if (one_command(code, len, &op, &arg)) {
        /* Utility script: run the single command and stop. */
        if (!run_one(m, owner, location, op, arg)) sc_ai_script_fallback(m, id);
        interp[owner] = (ais_interp_t){0};
    } else {
        /* Multi-command script: start the interpreter at PC 0. */
        interp[owner] = (ais_interp_t){ .id = id };
    }
}

/* Advance the script interpreter for all owners by dt_ms milliseconds.
 * Called once per game tick from sc_mission_tick. */
void sc_aiscript_tick(sc_mission_t *m, int dt_ms) {
    if (!m) return;
    const blob_t *b = aiscript_bin();
    for (int owner = 0; owner < 8; owner++) {
        ais_interp_t *s = &interp[owner];
        if (!s->id) continue;
        if (s->wait_ms > 0) { s->wait_ms -= dt_ms; continue; }
        uint32_t len = 0;
        const uint8_t *code = script_bytes(s->id, &len);
        if (!code) { s->id = 0; continue; }
        /* Absolute file offset of the script start (for jump-target arithmetic). */
        uint32_t base = b ? (uint32_t)(code - b->bytes) : 0;
        uint32_t location = m->ai_script[owner].location;

        /* Execute up to 256 opcodes this tick (prevents hanging on tight loops
         * that have no wait). */
        for (int steps = 0; steps < 256; steps++) {
            if (s->pc >= len) { s->id = 0; break; }
            unsigned op = code[s->pc];
            uint32_t at = s->pc + 1; /* Position after the opcode byte. */

            switch (op) {

            /* ---- control flow ---- */

            case 0x00: { /* goto(addr:u16) */
                if (at + 2 > len) { s->id = 0; goto next_owner; }
                uint32_t abs = (uint32_t)read_u16_le(code + at);
                if (abs < base || abs - base > len) { s->id = 0; goto next_owner; }
                s->pc = abs - base;
                break;
            }
            case 0x02: { /* wait(ticks:u16) */
                if (at + 2 > len) { s->id = 0; goto next_owner; }
                uint16_t ticks = (uint16_t)read_u16_le(code + at);
                s->wait_ms = (int)ticks * AIS_TICK_MS;
                s->pc = at + 2;
                goto next_owner; /* Pause; resume next tick. */
            }
            case 0x24: /* stop */
            case 0x28: /* fatal_error */
                s->id = 0;
                goto next_owner;
            case 0x30: { /* random_jump(prob:u8, addr:u16) */
                if (at + 3 > len) { s->id = 0; goto next_owner; }
                uint8_t prob = code[at];
                uint32_t abs = (uint32_t)read_u16_le(code + at + 1);
                if (ais_rand() < prob) {
                    if (abs < base || abs - base > len) { s->id = 0; goto next_owner; }
                    s->pc = abs - base;
                } else {
                    s->pc = at + 3;
                }
                break;
            }
            case 0x39: { /* race_jump(zerg:u16, terran:u16, protoss:u16) */
                if (at + 6 > len) { s->id = 0; goto next_owner; }
                int race = sc_player_side(owner); /* 0=Zerg, 1=Terran, 2=Protoss */
                if (race < 0 || race > 2) race = 0;
                uint32_t abs = (uint32_t)read_u16_le(code + at + race * 2);
                if (abs < base || abs - base > len) { s->id = 0; goto next_owner; }
                s->pc = abs - base;
                break;
            }
            case 0x3c: { /* groundmap_jump(addr:u16) — melee maps are ground maps */
                if (at + 2 > len) { s->id = 0; goto next_owner; }
                uint32_t abs = (uint32_t)read_u16_le(code + at);
                if (abs < base || abs - base > len) { s->id = 0; goto next_owner; }
                s->pc = abs - base;
                break;
            }
            case 0x40: { /* call(addr:u16) */
                if (at + 2 > len || s->depth >= 8) { s->id = 0; goto next_owner; }
                /* Push absolute return address (instruction after call). */
                s->stack[s->depth++] = (at + 2) + base;
                uint32_t abs = (uint32_t)read_u16_le(code + at);
                if (abs < base || abs - base > len) { s->id = 0; goto next_owner; }
                s->pc = abs - base;
                break;
            }
            case 0x41: { /* return */
                if (s->depth <= 0) { s->id = 0; goto next_owner; }
                uint32_t abs = s->stack[--s->depth];
                if (abs < base || abs - base > len) { s->id = 0; goto next_owner; }
                s->pc = abs - base;
                break;
            }

            /* ---- utility side-effects ---- */

            case 0x1f: { /* send_suicide(arg:u8) */
                if (at + 1 > len) { s->id = 0; goto next_owner; }
                if (code[at] == 1) sc_ai_suicide_rush(m, owner);
                s->pc = at + 1;
                break;
            }
            case 0x20: /* player_enemy */
                sc_ai_relation(m, owner, location, false);
                s->pc = at;
                break;
            case 0x21: /* player_ally */
                sc_ai_relation(m, owner, location, true);
                s->pc = at;
                break;
            case 0x25: /* switch_rescue */
                sc_ai_switch_rescue(m, owner);
                s->pc = at;
                break;
            case 0x29: /* enter_bunker */
                sc_ai_enter_bunker(m, owner, location);
                s->pc = at;
                break;

            /* ---- debug opcode (special: u16 + NUL-terminated string) ---- */
            case 0x27: {
                if (at + 2 > len) { s->id = 0; goto next_owner; }
                uint32_t p = at + 2;
                while (p < len && code[p]) p++;
                if (p < len) p++; /* Skip the NUL. */
                s->pc = p;
                break;
            }

            /* ---- all other opcodes: advance PC past operands (NOOP) ---- */
            default: {
                if (op >= 0x50) { s->id = 0; goto next_owner; }
                uint8_t sz = opsize[op];
                if (sz == 255) {
                    /* debug already handled above; fall back gracefully. */
                    if (at + 2 > len) { s->id = 0; goto next_owner; }
                    uint32_t p = at + 2;
                    while (p < len && code[p]) p++;
                    if (p < len) p++;
                    s->pc = p;
                } else {
                    if (at + sz > len) { s->id = 0; goto next_owner; }
                    s->pc = at + sz;
                }
                break;
            }
            } /* switch */
        } /* steps */
        next_owner:;
    } /* owner */
}
