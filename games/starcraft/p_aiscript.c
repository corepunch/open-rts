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
 * the copy for the last one. Utility and town scripts share the same
 * ordered list. A newly queued script runs on the next AI pass.
 *
 * The interpreter handles control flow and selected utility commands.
 * Production and attack waves still belong to the shared planner. Report
 * skipped instructions even when other parts of a script can run. */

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

static bool run_one(sc_mission_t *m, const sc_ai_thread_t *s, unsigned op, unsigned arg) {
    int owner = s->owner;
    switch (op) {
    case 0x38: m->native_ai_flags[owner] |= SC_NATIVE_AI_CAMPAIGN_STARTED; break;
    case 0x1f:
        if (arg != 1) return false; /* Suic binds AI regions. */
        sc_ai_suicide_rush(m, owner);
        break;
    case 0x20: sc_ai_relation(m, s, false); break;
    case 0x21: sc_ai_relation(m, s, true); break;
    case 0x25: sc_ai_switch_rescue(m, owner); break;
    case 0x29: sc_ai_enter_bunker(s); break;
    default: return false;
    }
    return true;
}

/* notowns_jump (0x48a444) reads one units.dat row and the thread owner,
 * then tests that owner's unit counter (0x40e4d0). The native counter does
 * not count hallucinations or turret types; it counts a placed building
 * before completion and keeps loaded units in the owner's count. */
static bool owns_unit_type(const sc_ai_thread_t *s, unsigned row) {
    if (sc_units[row].flags & SC_UNIT_TURRET) return false;
    for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next) {
        if (th->function != P_MobjThinker) continue;
        const mobj_t *mo = (const mobj_t *)th;
        if (mo->owner == s->owner && mo->type_id == row + 1 && mo->hp > 0 && !mo->remove &&
            !(mo->sc.flags & SC_HALLUCINATION)) return true;
    }
    return false;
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
    /* 0x489f20 links a new record at the head. Exhaustion leaves the
     * existing list intact, even for multiple scripts of one player. */
    if (m->ai_thread_count >= SC_AI_THREADS) return;
    sc_ai_thread_t *s = &m->ai_thread[m->ai_thread_count++];
    *s = (sc_ai_thread_t){.id = id, .owner = owner, .location = location};
    if (location) sc_ai_snapshot_location(m, s);
    sc_ai_script_t *script = &m->ai_script[owner];
    script->id = id;
    script->location = location;
    script->runs++;
    if (kind == 5) m->ai_on[owner] = true;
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

static bool valid_thread(const sc_ai_thread_t *s) {
    if (!s->id || s->owner >= 8 || s->depth > SC_AI_CALL_DEPTH) return false;
    uint32_t len, base;
    const uint8_t *code = script_bytes(s->id, &len, &base);
    if (!code || !valid_cursor(code, len, s->pc, s->wait_frames ? 0x02 : -1)) return false;
    for (int i = 0; i < s->depth; ++i)
        if (s->stack[i] < base || !valid_cursor(code, len, s->stack[i] - base, 0x40)) return false;
    return true;
}

bool sc_aiscript_valid(const sc_mission_t *m) {
    if (m->ai_thread_count > SC_AI_THREADS || m->ai_phase >= RTS_TICRATE) return false;
    uint8_t active[8] = {0};
    for (int i = 0; i < m->ai_thread_count; ++i) {
        const sc_ai_thread_t *s = &m->ai_thread[i];
        if (!valid_thread(s) || ++active[s->owner] > m->ai_script[s->owner].runs) return false;
    }
    return true;
}

/* A stopped, newer script has already returned its slot to the native
 * pool. Reclaim one now only when an in-frame launch needs the space. */
static void multirun(sc_mission_t *m, const sc_ai_thread_t *parent, uint32_t pc) {
    if (m->ai_thread_count == SC_AI_THREADS) {
        int i = SC_AI_THREADS - 1;
        while (&m->ai_thread[i] != parent && m->ai_thread[i].id) --i;
        if (&m->ai_thread[i] == parent) return;
        memmove(&m->ai_thread[i], &m->ai_thread[i + 1], (SC_AI_THREADS - i - 1) * sizeof(*parent));
        --m->ai_thread_count;
    }
    /* 0x48ace2 passes the parent's rectangle. The child's call stack
     * and wait start empty. The outer pass has cached its next thread. */
    m->ai_thread[m->ai_thread_count++] = (sc_ai_thread_t){
        .id = parent->id, .pc = pc, .owner = parent->owner, .location = parent->location,
        .left = parent->left, .top = parent->top, .right = parent->right, .bottom = parent->bottom
    };
    ++m->ai_script[parent->owner].runs;
}

/* 0x48a08b tests the previous wait. Reaching zero consumes this frame. */
static void run_thread(sc_mission_t *m, sc_ai_thread_t *s) {
    if (s->wait_frames) {
        --s->wait_frames;
        return;
    }
    uint32_t len, base;
    const uint8_t *code = script_bytes(s->id, &len, &base);
    if (!code) goto invalid;
    for (int step = 0; step < 256; ++step) {
        uint32_t pc = s->pc;
        uint32_t next = next_pc(code, len, pc);
        if (!next) goto invalid;
        unsigned op = code[pc];
        const uint8_t *arg = code + pc + 1;
        s->pc = next;
        uint32_t dest;
        switch (op) {
        case 0x00: /* goto */
        case 0x3c: /* groundmap_jump assumes a ground map */
            dest = read_u16_le(arg);
            break;
        case 0x01: { /* notowns_jump */
            unsigned row = read_u16_le(arg);
            if (row >= SC_TYPES) goto invalid;
            if (owns_unit_type(s, row)) continue;
            dest = read_u16_le(arg + 2);
            if (dest < base || !valid_cursor(code, len, dest - base, -1)) goto invalid;
            break;
        }
        case 0x02: /* wait */
            if (next >= len) goto invalid;
            s->wait_frames = read_u16_le(arg);
            return;
        case 0x24: /* stop */
        case 0x28: /* fatal_error */
            *s = (sc_ai_thread_t){0};
            return;
        case 0x30: /* random_jump */
            /* 0x48a3c4 uses the shared simulation draw, inclusive at equality. */
            if ((sc_random() & 0xff) > arg[0]) continue;
            dest = read_u16_le(arg + 1);
            break;
        case 0x31: /* time_jump compares elapsed mission seconds with minutes * 60. */
            if (m->elapsed_ms / 1000 < arg[0] * 60) continue;
            dest = read_u16_le(arg + 1);
            break;
        case 0x39: { /* race_jump */
            int race = sc_player_side(s->owner);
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
        case 0x48: /* multirun */
            dest = read_u16_le(arg);
            if (dest < base || !valid_cursor(code, len, dest - base, -1)) goto invalid;
            multirun(m, s, dest - base);
            continue;
        default:
            if (!run_one(m, s, op, op == 0x1f ? arg[0] : 0))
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

void sc_aiscript_frame(sc_mission_t *m) {
    /* 0x48a080 visits newest first. Keep survivor order stable while
     * freeing stopped scripts, including consecutive completions. */
    for (int i = m->ai_thread_count; i; --i) run_thread(m, &m->ai_thread[i - 1]);
    int kept = 0;
    for (int i = 0; i < m->ai_thread_count; ++i) {
        if (!m->ai_thread[i].id) continue;
        if (kept != i) m->ai_thread[kept] = m->ai_thread[i];
        ++kept;
    }
    if (kept < m->ai_thread_count)
        memset(m->ai_thread + kept, 0, (m->ai_thread_count - kept) * sizeof(*m->ai_thread));
    m->ai_thread_count = kept;
}
