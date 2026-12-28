#include "sc_local.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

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
 * The interpreter handles control flow and selected utility commands.
 * Production and attack waves still belong to the shared planner. Report
 * skipped instructions even when other parts of a script can run. */

/* random_jump has a separate stream. Its next draw affects the mission. */
static uint8_t ais_rand(sc_mission_t *m) {
    m->ai_rng = m->ai_rng * 1664525u + 1013904223u;
    return (uint8_t)(m->ai_rng >> 24);
}

/* Operand byte count per opcode (indices 0x00-0x4f).
 * 255 marks the debug opcode whose operands are a u16 followed by a
 * NUL-terminated string. */
static const uint8_t opsize[0x50] = {
/* 0x0_ */ 2, 4, 2, 0, 0, 3, 4, 4, 3, 3, 3, 0, 3, 0, 0, 0,
/* 0x1_ */ 0, 0, 0, 3, 3, 3, 3, 3, 3, 3, 3, 0, 0, 0, 0, 1,
/* 0x2_ */ 0, 0, 1, 0, 0, 0, 0, 255, 0, 0, 0, 0, 0, 1, 2, 0,
/* 0x3_ */ 3, 3, 0, 0, 0, 0, 0, 2, 0, 6, 3, 1, 2, 3, 3, 2,
/* 0x4_ */ 2, 0, 2, 1, 2, 3, 3, 0, 2, 3, 2, 3, 3, 0, 3, 1,
};

/* One AI-script tick at 24 Hz (retail ≈ 1/24 s). */
#define AIS_TICK_MS 42

typedef struct {
    blob_t   file;
    uint32_t table, limit, count, stride;
} script_bank_t;
static script_bank_t bin, bw;
static char bin_path[2048], bw_path[2048];
static bool bin_tried;

void sc_aiscript_root(const char *root) {
    char path[sizeof(bin_path)];
    sc_asset_path(path, sizeof(path), root && *root ? root : g_game_default_root, "scripts/aiscript.bin");
    if (bin_path[0] && !strcmp(bin_path, path)) return;
    W_FreeFile(&bin.file);
    W_FreeFile(&bw.file);
    bin = bw = (script_bank_t){0};
    bin_tried = false;
    strcpy(bin_path, path);
    sc_asset_path(bw_path, sizeof(bw_path), root && *root ? root : g_game_default_root, "scripts/bwscript.bin");
}

/* Brood War stores the table offset in the first word and terminates the
 * table with a zero id. In aiscript.bin a zero code offset selects the
 * same id in bwscript.bin, whose entries contain just id and offset. */
static bool indexed_bank(script_bank_t *bank, uint32_t stride) {
    const blob_t *b = &bank->file;
    if (b->size < 8 + stride || b->size > UINT32_MAX) return false;
    uint32_t end = (uint32_t)b->size - 4;
    uint32_t at  = read_u32_le(b->bytes);
    if (at < 4 || at >= end || (end - at) % stride || read_u32_le(b->bytes + end)) return false;
    for (uint32_t p = at; p < end; p += stride) {
        uint32_t start = read_u32_le(b->bytes + p + 4);
        if (!read_u32_le(b->bytes + p) || start >= at || (start < 4 && (start || stride == 8))) return false;
    }
    bank->table = bank->limit = at;
    bank->count = (end - at) / stride;
    bank->stride = stride;
    return true;
}

static void load_scripts(void) {
    if (!bin_path[0]) sc_aiscript_root(NULL);
    if (bin_tried) return;
    bin_tried = true;
    blob_t *b = &bin.file;
    if (!W_ReadFile(bin_path, b) || b->size < 32 || b->size > UINT32_MAX) return;
    if (indexed_bank(&bin, 16)) {
        if (!access(bw_path, R_OK) && W_ReadFile(bw_path, &bw.file)) indexed_bank(&bw, 8);
        return;
    }
    /* The original format has the same 16-byte entries before and after the code. */
    unsigned n = 0;
    while ((n + 1) * 16 <= b->size / 2 && read_u32_le(b->bytes + n * 16)) n++;
    uint32_t limit = (uint32_t)b->size - n * 16 - 4;
    if (!n || limit < n * 16 || memcmp(b->bytes + limit, b->bytes, n * 16)) return;
    bin.limit  = limit;
    bin.count  = n;
    bin.stride = 16;
}

/* Bound the code by the next higher script offset in its own file. */
static const uint8_t *script_bytes(uint32_t id, uint32_t *size, uint32_t *base) {
    load_scripts();
    const script_bank_t *bank = &bin;
    uint32_t start = 0;
    while (bank->count) {
        const uint8_t *row = bank->file.bytes + bank->table;
        uint32_t i = 0;
        for (; i < bank->count && read_u32_le(row) != id; ++i) row += bank->stride;
        if (i == bank->count) return NULL;
        start = read_u32_le(row + 4);
        if (start) break;
        if (bank == &bw) return NULL;
        bank = &bw;
    }
    if (!start || start >= bank->limit) return NULL;
    uint32_t end = bank->limit;
    for (uint32_t i = 0; i < bank->count; i++) {
        uint32_t next = read_u32_le(bank->file.bytes + bank->table + i * bank->stride + 4);
        if (next > start && next < end) end = next;
    }
    if (base) *base = start;
    *size = end - start;
    return bank->file.bytes + start;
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
    const uint8_t *code = script_bytes(id, &len, NULL);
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
        m->ai_thread[owner] = (sc_ai_thread_t){0};
    } else {
        /* Multi-command script: start the interpreter at PC 0. */
        m->ai_thread[owner] = (sc_ai_thread_t){ .id = id };
    }
}

/* Use one decoder for execution and save validation. A zero return
 * means the instruction is unknown or its operands were truncated. */
static uint32_t next_pc(const uint8_t *code, uint32_t len, uint32_t pc) {
    if (pc >= len || code[pc] >= sizeof(opsize)) return 0;
    unsigned size = opsize[code[pc++]];
    if (size != 255) return size <= len - pc ? pc + size : 0;
    if (len - pc < 3) return 0;
    const uint8_t *end = memchr(code + pc + 2, 0, len - pc - 2);
    return end ? (uint32_t)(end - code) + 1 : 0;
}

/* Return offsets must follow a call. A waiting thread must resume
 * immediately after a wait. Never treat an operand as an instruction. */
static bool valid_cursor(const uint8_t *code, uint32_t len, uint32_t pc, int previous) {
    if (pc >= len) return false;
    int last = -1;
    for (uint32_t pos = 0; pos < pc;) {
        last = code[pos];
        pos = next_pc(code, len, pos);
        if (!pos || pos > pc) return false;
    }
    return (previous < 0 || last == previous) && next_pc(code, len, pc);
}

bool sc_aiscript_valid(const sc_mission_t *m, int owner) {
    const sc_ai_thread_t *s = &m->ai_thread[owner];
    if (!s->id) return !s->pc && !s->wait_ms && !s->depth;
    if (s->id != m->ai_script[owner].id || !m->ai_script[owner].runs ||
        s->depth < 0 || s->depth > SC_AI_CALL_DEPTH ||
        s->wait_ms < 0 || s->wait_ms > UINT16_MAX * AIS_TICK_MS) return false;
    uint32_t len, base;
    const uint8_t *code = script_bytes(s->id, &len, &base);
    if (!code || !valid_cursor(code, len, s->pc, s->wait_ms ? 0x02 : -1)) return false;
    for (int i = 0; i < s->depth; ++i)
        if (s->stack[i] < base || !valid_cursor(code, len, s->stack[i] - base, 0x40)) return false;
    return true;
}

/* Preserve the per-tick instruction budget for scripts without waits. */
static void run_thread(sc_mission_t *m, int owner, int dt_ms) {
    sc_ai_thread_t *s = &m->ai_thread[owner];
    if (!s->id) return;
    if (s->wait_ms > 0) {
        s->wait_ms = s->wait_ms > dt_ms ? s->wait_ms - dt_ms : 0;
        return;
    }
    uint32_t len, base;
    const uint8_t *code = script_bytes(s->id, &len, &base);
    if (!code) goto invalid;
    for (int step = 0; step < 256; ++step) {
        uint32_t next = next_pc(code, len, s->pc);
        if (!next) goto invalid;
        unsigned op = code[s->pc];
        const uint8_t *arg = code + s->pc + 1;
        s->pc = next;
        uint32_t dest;
        switch (op) {
        case 0x00: /* goto */
        case 0x3c: /* groundmap_jump assumes a ground map */
            dest = read_u16_le(arg);
            break;
        case 0x02: /* wait */
            if (next >= len) goto invalid;
            s->wait_ms = (int)read_u16_le(arg) * AIS_TICK_MS;
            return;
        case 0x24: /* stop */
        case 0x28: /* fatal_error */
            *s = (sc_ai_thread_t){0};
            return;
        case 0x30: /* random_jump */
            if (ais_rand(m) >= arg[0]) continue;
            dest = read_u16_le(arg + 1);
            break;
        case 0x39: { /* race_jump */
            int race = sc_player_side(owner);
            if (race < 0 || race > 2) race = 0;
            dest = read_u16_le(arg + 2 * race);
            break;
        }
        case 0x40: /* call */
            if (next >= len || s->depth >= SC_AI_CALL_DEPTH) goto invalid;
            s->stack[s->depth++] = base + next;
            dest = read_u16_le(arg);
            break;
        case 0x41: /* return */
            if (!s->depth) goto invalid;
            dest = s->stack[--s->depth];
            s->stack[s->depth] = 0;
            break;
        default:
            if (!run_one(m, owner, m->ai_script[owner].location, op, op == 0x1f ? arg[0] : 0))
                sc_ai_script_fallback(m, s->id);
            continue;
        }
        if (dest < base || dest - base >= len) goto invalid;
        s->pc = dest - base;
    }
    if (s->pc < len) return;
invalid:
    sc_ai_script_fallback(m, s->id);
    *s = (sc_ai_thread_t){0};
}

void sc_aiscript_tick(sc_mission_t *m, int dt_ms) {
    if (!m || dt_ms <= 0) return;
    for (int owner = 0; owner < 8; ++owner) run_thread(m, owner, dt_ms);
}
