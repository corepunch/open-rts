/* StarCraft IScript runtime. iscript.bin (PyMS IScriptBIN.py) holds one
 * program per image; an animation is an entry point into it. The control
 * flow and timing here follow OpenBW's iscript_execute: one call runs one
 * 24 Hz game frame, executing opcodes until a wait or an end; a wait of n
 * resumes n frames later; call keeps a single return address; every random
 * opcode draws from the synchronized LCG (OpenBW lcg_rand, here sc_random),
 * each with its own source index, in the order the script executes them.
 * Opcodes that act on the world are reported to the host in script order. */
#include "sc_local.h"
#include <stdlib.h>
#include <string.h>

/* Operand letters: H 16-bit, b signed byte, B byte, L label (16-bit file
 * offset), V a byte count and that many 16-bit sound rows. Names and operand
 * types are PyMS's OPCODES; the order is the opcode number. */
static const struct { const char *name, *args; } ops[SC_ISCRIPT_OPS] = {
    {"playfram","H"},{"playframtile","H"},{"sethorpos","b"},{"setvertpos","b"},{"setpos","bb"},
    {"wait","B"},{"waitrand","BB"},{"goto","L"},{"imgol","Hbb"},{"imgul","Hbb"},
    {"imgolorig","H"},{"switchul","H"},{"__0c",""},{"imgoluselo","Hbb"},{"imguluselo","Hbb"},
    {"sprol","Hbb"},{"highsprol","Hbb"},{"lowsprul","Hbb"},{"uflunstable","H"},{"spruluselo","Hbb"},
    {"sprul","Hbb"},{"sproluselo","HB"},{"end",""},{"setflipstate","B"},{"playsnd","H"},
    {"playsndrand","V"},{"playsndbtwn","HH"},{"domissiledmg",""},{"attackmelee","V"},{"followmaingraphic",""},
    {"randcondjmp","BL"},{"turnccwise","B"},{"turncwise","B"},{"turn1cwise",""},{"turnrand","B"},
    {"setspawnframe","B"},{"sigorder","B"},{"attackwith","B"},{"attack",""},{"castspell",""},
    {"useweapon","B"},{"move","B"},{"gotorepeatattk",""},{"engframe","B"},{"engset","B"},
    {"__2d",""},{"nobrkcodestart",""},{"nobrkcodeend",""},{"ignorerest",""},{"attkshiftproj","B"},
    {"tmprmgraphicstart",""},{"tmprmgraphicend",""},{"setfldirect","B"},{"call","L"},{"return",""},
    {"setflspeed","H"},{"creategasoverlays","B"},{"pwrupcondjmp","L"},{"trgtrangecondjmp","HL"},
    {"trgtarccondjmp","HHL"},{"curdirectcondjmp","HHL"},{"imgulnextid","bb"},{"__3e",""},
    {"liftoffcondjmp","L"},{"warpoverlay","H"},{"orderdone","B"},{"grdsprol","Hbb"},{"__43",""},
    {"dogrddamage",""},
};

const char *sc_iscript_op_name(unsigned op) { return op < SC_ISCRIPT_OPS ? ops[op].name : "?"; }

/* Operand bytes of the opcode at p, or -1 when it is unknown or runs past end. */
int sc_iscript_op_length(unsigned op, const uint8_t *p, size_t left) {
    if (op >= SC_ISCRIPT_OPS) return -1;
    int len = 0;
    for (const char *a = ops[op].args; *a; ++a) {
        if (*a == 'V') { if (left < 1) return -1; len += 1 + p[0] * 2; }
        else len += *a == 'H' || *a == 'L' ? 2 : 1;
    }
    return (size_t)len <= left ? len : -1;
}

/* Decode fixed operands into out (V yields its count alone); returns how many. */
static int decode(unsigned op, const uint8_t *p, int *out) {
    int n = 0;
    for (const char *a = ops[op].args; *a; ++a) {
        if (*a == 'V') { out[n++] = p[0]; break; }
        if (*a == 'H' || *a == 'L') { out[n++] = read_u16_le(p); p += 2; }
        else out[n++] = *a == 'b' ? (int8_t)*p++ : *p++;
    }
    return n;
}

/* A compiled cue and an interpreted sound draw from the same random source. */
static void sound_opcode(unsigned op, const uint8_t *raw, const sc_script_host_t *h) {
    int row = 0;
    if (op == 24) {
        row = read_u16_le(raw);
    } else if (op == 26) {
        unsigned lo = read_u16_le(raw), hi = read_u16_le(raw + 2);
        unsigned r = h->random(h->ctx, 5);
        row = (int)(lo + (hi >= lo ? r % (hi - lo + 1) : 0));
    } else if ((op == 25 || op == 28) && raw[0]) {
        unsigned r = h->random(h->ctx, 4);
        row = read_u16_le(raw + 1 + (r % raw[0]) * 2);
    }
    if ((row || op == 24) && h->sound) h->sound(h->ctx, row);
}

/* Header layout is PyMS's: an offset table of (id, offset) pairs ending at
 * id 65535, each pointing at "SCPE", the animation-set type, and a table of
 * entry points whose length depends on the type. */
unsigned sc_iscript_animation(const blob_t *s, unsigned id, int anim) {
    if (s->size < 6) return 0;
    size_t table = read_u32_le(s->bytes + 2) == 0 ? read_u16_le(s->bytes) : 0;
    for (size_t at = table; at + 4 <= s->size; at += 4) {
        unsigned key = read_u16_le(s->bytes + at), off = read_u16_le(s->bytes + at + 2);
        if (key == 65535) break;
        if (key != id) continue;
        if (off + 8u > s->size || memcmp(s->bytes + off, "SCPE", 4)) return 0;
        unsigned type = s->bytes[off + 4];
        unsigned count = type <= 1 ? 2 : type == 2 ? 4 : type <= 13 ? 14 : type <= 15 ? 16 : type <= 21 ? 22 :
                         type == 23 ? 24 : type == 24 ? 26 : type <= 29 ? 28 : 0;
        if (anim < 0 || (unsigned)anim >= count || off + 8u + count * 2 > s->size) return 0;
        return read_u16_le(s->bytes + off + 8 + anim * 2);
    }
    return 0;
}

bool sc_iscript_walk(const blob_t *bin, unsigned start, uint8_t *seen, sc_iscript_visit_t visit, void *ctx) {
    unsigned stack[256];
    int sp = 0;
    if (start && start < bin->size) stack[sp++] = start;
    while (sp) {
        unsigned at = stack[--sp];
        for (;;) {
            if (at >= bin->size || seen[at]) break;
            seen[at] = 1;
            unsigned op = bin->bytes[at];
            int len = sc_iscript_op_length(op, bin->bytes + at + 1, bin->size - at - 1);
            if (len < 0) return false;
            const uint8_t *arg = bin->bytes + at + 1;
            if (visit) visit(ctx, at, op, arg, (unsigned)len);
            unsigned next = at + 1 + (unsigned)len;
            const char *a = ops[op].args;
            bool label = a[0] && a[strlen(a) - 1] == 'L';
            unsigned target = label ? read_u16_le(arg + len - 2) : 0;
            if (op == 22 || op == 54) break; /* end, return */
            if (op == 7) { at = target; continue; }
            if (label) { /* call, randcondjmp and the conditional jumps */
                if (sp == 256) return false;
                stack[sp++] = target;
            }
            at = next;
        }
    }
    return true;
}

/* A signal can stop this animation or install a different one. The old
 * frame must yield before it can write its next wait into the new cursor. */
static bool dispatch_script_op(sc_script_t *cursor, const sc_script_host_t *h, int op, const int *args, int count) {
    if (!h->op) return true;
    sc_script_t before = *cursor;
    h->op(h->ctx, op, args, count);
    return cursor->active == before.active && cursor->anim == before.anim &&
        cursor->pc == before.pc && cursor->ret == before.ret && cursor->wait == before.wait;
}

/* The wait opcode yields even for a duration of zero. Both execution
 * paths consume exactly one low-byte roll on entry to waitrand. */
static int random_wait(int lo, int hi, uint32_t draw) {
    int span = hi - lo + 1;
    int frames = lo + (span > 0 ? (int)((draw & 255) % (unsigned)span) : 0);
    return frames > 0 ? frames : 1;
}

bool sc_script_frame(const blob_t *bin, sc_script_t *c, const sc_script_host_t *h) {
    if (!c->active) return false;
    if (c->wait) { --c->wait; return true; }
    unsigned pc = c->pc;
    for (int steps = 0; steps < 4096; ++steps) {
        if (pc >= bin->size) break;
        unsigned op = bin->bytes[pc++];
        int len = sc_iscript_op_length(op, bin->bytes + pc, bin->size - pc);
        if (len < 0) break;
        const uint8_t *raw = bin->bytes + pc;
        int a[4] = {0};
        int n = decode(op, raw, a);
        pc += (unsigned)len;
        switch (op) {
        case 5: /* wait */
            c->wait = (uint16_t)(a[0] > 1 ? a[0] - 1 : 0);
            c->pc = (uint16_t)pc;
            return true;
        case 6: { /* waitrand: a + (rand & 0xff) % (b - a + 1) frames */
            c->wait = (uint16_t)(random_wait(a[0], a[1], h->random(h->ctx, 3)) - 1);
            c->pc = (uint16_t)pc;
            return true;
        }
        case 7: pc = (unsigned)a[0]; break;
        case 22:
            if (dispatch_script_op(c, h, op, a, n)) *c = (sc_script_t){0};
            return false;
        case 24: case 25: case 26: case 28:
            if (op == 28 && !dispatch_script_op(c, h, op, a, n)) return false;
            sound_opcode(op, raw, h);
            break;
        case 30: /* randcondjmp: jump when (rand & 0xff) <= chance */
            if ((h->random(h->ctx, 7) & 0xff) <= (unsigned)a[0]) pc = (unsigned)a[1];
            break;
        case 34: { /* turnrand: one draw in four turns the other way */
            int other = h->random(h->ctx, 6) % 4 == 1;
            int arg[2] = {a[0], other};
            if (!dispatch_script_op(c, h, op, arg, 2)) return false;
            break;
        }
        case 53: c->ret = (uint16_t)pc; pc = (unsigned)a[0]; break;
        case 54: pc = c->ret; break;
        case 48: /* ignorerest: waits ten frames at a time while the unit has a target */
            if (h->cond && h->cond(h->ctx, op, a)) {
                if (!dispatch_script_op(c, h, op, a, n)) return false;
                break;
            }
            c->wait = 10;
            c->pc = (uint16_t)(pc - 1);
            return true;
        case 57: case 58: case 59: case 60: case 63:
            if (h->cond && h->cond(h->ctx, op, a)) pc = (unsigned)a[n - 1];
            break;
        default:
            if (!dispatch_script_op(c, h, op, a, n)) return false;
        }
    }
    *c = (sc_script_t){0}; /* ran off the file or never waited: a malformed program stops */
    return false;
}

bool sc_script_start(const blob_t *bin, sc_script_t *c, unsigned script, int anim, const sc_script_host_t *h) {
    unsigned pc = sc_iscript_animation(bin, script, anim);
    *c = (sc_script_t){0};
    if (!pc || pc > UINT16_MAX || anim < 0 || anim > UINT8_MAX) return false;
    *c = (sc_script_t){.pc = (uint16_t)pc, .anim = (uint8_t)anim, .active = 1};
    return sc_script_frame(bin, c, h);
}

/* A cursor resumes after the opcode that set its wait. When the asset is
 * present, reject offsets that cannot even decode the next instruction. */
static bool saved_opcode(const blob_t *bin, unsigned pc) {
    return pc < bin->size &&
        sc_iscript_op_length(bin->bytes[pc], bin->bytes + pc + 1, bin->size - pc - 1) >= 0;
}

bool sc_script_valid(const sc_script_t *c) {
    if (!c->active) return !c->pc && !c->ret && !c->wait && !c->anim;
    if (c->active != 1 || c->anim >= 29 || !c->pc || c->wait > 254) return false;
    const blob_t *bin = sc_iscript_bin();
    return !bin || (saved_opcode(bin, c->pc) && (!c->ret || saved_opcode(bin, c->ret)));
}

/* The engine asks each saved mobj (game/g_save.c parse_save). */
bool G_SavedObjectValid(const mobj_t *mo) {
    if (mo->sc.doodad_disabled > 1 || (mo->sc.doodad_disabled && !sc_unit(mo))) return false;
    if (!sc_door_valid(mo)) return false;
    if (mo->sc.order.kind == SC_ORDER_CAST && mo->sc.order.time &&
        !sc_spell_script_valid(mo)) return false;
    if (mo->sc.field_cloak > SC_FIELD_OVER_CLOAK ||
        (mo->sc.field_cloak && (!sc_unit(mo) || !(mo->traits & MF_CLOAKED)))) return false;
    /* A pending hit needs a weapon row to deal it from. */
    if (mo->type_id == MT_SC_PROJECTILE && mo->sc.projectile.pending && !sc_weapon(mo->sc.projectile.weapon)) return false;
    /* A shot waiting for its attacker's script (a flame) is at most four frames from being made. */
    if (mo->type_id == MT_SC_PROJECTILE && (mo->sc.projectile.delay > 4 || mo->sc.projectile.shift > 80 ||
        (mo->sc.projectile.delay && (!mo->sc.projectile.pending || sc_weapon(mo->sc.projectile.weapon)->behavior != 5)))) return false;
    return sc_larva_state_valid(mo) && sc_script_valid(&mo->sc.script);
}

/* The retained program, and which unit and bullet image scripts play. */
static blob_t program;
static char program_path[2048];
int sc_unit_script[SC_TYPES];
int sc_weapon_script[SC_WEAPONS];
const blob_t *sc_iscript_bin(void) { return program.size ? &program : NULL; }

bool sc_iscript_load(const char *root) {
    char path[sizeof(program_path)];
    sc_asset_path(path, sizeof(path), root, "scripts/iscript.bin");
    if (program.size && !strcmp(program_path, path)) return true;
    W_FreeFile(&program);
    program = (blob_t){0};
    if (!W_ReadFile(path, &program)) return false;
    strcpy(program_path, path);
    sc_handover_load(root, &program);
    return true;
}

static uint32_t host_random(void *ctx, int source) { (void)ctx; (void)source; return sc_random(); }

/* waitrand's compiled wait keeps the original script-frame bounds. */
static const state_t *wait_state(const mobj_t *unit) {
    if (!gameinfo || !gameinfo->states || unit->core.state_id < 0 ||
        unit->core.state_id >= gameinfo->state_count) return NULL;
    return &gameinfo->states[unit->core.state_id];
}
/* A transition enters its compiled pose just before starting its cursor.
 * The cursor owns the random wait for that pose, including the first roll. */
static bool cursor_wait(const mobj_t *unit, const state_t *st) {
    int order = unit->sc.order.kind;
    if (unit->type_id == MT_SC_PROJECTILE)
        return st->group == SC_GROUP_DEATH && unit->sc.projectile.pending;
    return (st->group == SC_GROUP_HOLD && (order == SC_ORDER_BURROW || order == SC_ORDER_UNBURROW)) ||
           (st->group == SC_GROUP_WORK && (order == SC_ORDER_LIFT || order == SC_ORDER_LAND));
}
void A_WaitRand(mobj_t *unit) {
    const state_t *st = wait_state(unit);
    if (!st || cursor_wait(unit, st)) return;
    unit->core.tics = random_wait(st->wait_min, st->wait_max, sc_random());
}
/* The group's own action, so a random wait still looks and acts like the wait
 * it replaces. w_assets.c names this only where that action exists. */
void A_WaitRandAction(mobj_t *unit) {
    A_WaitRand(unit);
    const state_t *st = wait_state(unit);
    if (!st) return;
    if (st->group == SC_GROUP_IDLE) A_Look(unit);
    else if (st->group == SC_GROUP_WALK) A_Chase(unit);
    else if (st->group == SC_GROUP_ATTACK) A_Attack(unit);
}
/* A pending hit's sound is the weapon's own, played when it fires (sounds.c). */
static void host_sound(void *ctx, int row) {
    const mobj_t *mo = ctx;
    if (mo->type_id == MT_SC_PROJECTILE && mo->sc.projectile.pending &&
        !sc_weapon_spell(sc_weapon(mo->sc.projectile.weapon))) return;
    sc_script_play(ctx, row);
}

void sc_script_play_sound_at(mobj_t *mo, unsigned pc) {
    const blob_t *bin = sc_iscript_bin();
    if (!mo || !bin || pc >= bin->size) return;
    unsigned op = bin->bytes[pc++];
    if (sc_iscript_op_length(op, bin->bytes + pc, bin->size - pc) < 0) return;
    sc_script_host_t host = {host_random, NULL, NULL, host_sound, mo};
    sound_opcode(op, bin->bytes + pc, &host);
}

static bool host_cond(void *ctx, int op, const int *arg) {
    const mobj_t *mo = ctx;
    (void)arg;
    /* The host has no target-aim, image or power-up state to test: only the
     * building's flight and the unit's idle path (ignorerest) are answered. */
    return op == 63 ? (mo->traits & MF_FLY) != 0 : op == 48;
}
/* The cursor supplies signals; the receiving order owns completion. */
static void script_signal(mobj_t *mo, int mask) {
    /* The compiled unit state path owns its post-sigorder idle/walk waits and
     * frame changes. This cursor only carries order events; keeping it alive
     * would create a second animation clock and can repeat waitrand draws. */
    int anim = mo->sc.script.anim;
    sc_order_t *order = &mo->sc.order;
    if ((mask & 1) && sc_door_type(mo->type_id - 1)) order->time = 1;
    if ((mask & 4) &&
        ((order->kind == SC_ORDER_BURROW && anim == SC_ANIM_BURROW) ||
         (order->kind == SC_ORDER_UNBURROW && anim == SC_ANIM_UNBURROW)))
        order->time |= 4;
    mo->sc.script = (sc_script_t){0};
}

static void host_op(void *ctx, int op, const int *arg, int n) {
    mobj_t *mo = ctx;
    switch (op) {
    case 0: /* playfram: the door's loaded state delegates its pose to IScript */
        if (n && sc_door_type(mo->type_id - 1)) mo->core.frame = arg[0];
        break;
    case 36: /* sigorder */
        script_signal(mo, n ? arg[0] : 0);
        break;
    case 0x27: /* castspell */
        sc_spell_iscript_cast(mo);
        break;
    case 27: case 68: /* domissiledmg, dogrddamage */
        sc_projectile_script_hit(mo);
        break;
    }
}
static const sc_script_host_t mobj_host_template = {host_random, host_op, host_cond, host_sound, NULL};

/* The cursor counts down for both the event and the picture. Disable the
 * ordinary countdown while it owns a transition or a pending impact. */
static void hold_cursor_pose(mobj_t *mo) {
    const state_t *st = wait_state(mo);
    if (mo->sc.script.active && st && cursor_wait(mo, st)) mo->core.tics = -1;
}

void sc_script_pose(mobj_t *mo, int state) {
    if (P_SetMobjState(mo, state)) hold_cursor_pose(mo);
}

void sc_script_begin(mobj_t *mo, int script, int anim) {
    const blob_t *bin = sc_iscript_bin();
    sc_script_host_t host = mobj_host_template;
    host.ctx = mo;
    mo->sc.script = (sc_script_t){0};
    if (bin && script >= 0) sc_script_start(bin, &mo->sc.script, (unsigned)script, anim, &host);
    if (!mo->remove) hold_cursor_pose(mo);
}

/* The Siege Tank turret and flame overlay play their sounds before the
 * first wait. Use a separate cursor so the unit keeps its own animation. */
void sc_script_first_frame(mobj_t *mo, int script, int anim) {
    const blob_t *bin = sc_iscript_bin();
    if (!bin || script < 0) return;
    sc_script_host_t host = {host_random, NULL, NULL, host_sound, mo};
    sc_script_t cursor;
    sc_script_start(bin, &cursor, (unsigned)script, anim, &host);
}

/* Siege and unsiege (OpenBW order_Sieging and order_Unsieging): the morph into
 * the sieged type runs that type's Init, whose frame 1 plays row 319; the
 * unsiege starts SpecialState2 on the base (row 319 on frame 38) and on the
 * turret (row 318 on frame 0), and the unit morphs back when it ends. The
 * engine's fixed deploy time stays; only the sounds follow the scripts. */
void A_SiegeBegin(mobj_t *mo) {
    sc_script_begin(mo, sc_unit_script[mo->type_id - 1], SC_ANIM_SPECIAL2);
    int sub = sc_units[mo->type_id - 1].subunit;
    if ((unsigned)sub < SC_TYPES) sc_script_first_frame(mo, sc_unit_script[sub], SC_ANIM_SPECIAL2);
}
void A_SiegeMorph(mobj_t *mo) {
    A_Deploy(mo);
    if (mo->type_id >= 1 && mo->type_id <= SC_TYPES) sc_script_begin(mo, sc_unit_script[mo->type_id - 1], SC_ANIM_INIT);
}

void sc_script_tick(mobj_t *mo, int frames) {
    const blob_t *bin = sc_iscript_bin();
    if (!mo->sc.script.active || !bin) return;
    sc_script_host_t host = mobj_host_template;
    host.ctx = mo;
    while (frames-- > 0 && mo->sc.script.active) {
        const state_t *pose = !mo->sc.script.wait && mo->core.tics < 0 ? wait_state(mo) : NULL;
        if (pose && !cursor_wait(mo, pose)) pose = NULL;
        int anim = mo->sc.script.anim;
        bool running = sc_script_frame(bin, &mo->sc.script, &host);
        /* Dispatch may remove the actor or replace its script or state.
         * A finished windup enters the next pose on this same frame. */
        if (mo->remove || (mo->sc.script.active && mo->sc.script.anim != anim)) return;
        if (pose && pose == wait_state(mo)) sc_script_pose(mo, pose->nextstate);
        if (!running || mo->remove) return;
    }
}
