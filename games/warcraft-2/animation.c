#include "w2_local.h"

/* CD 0x36a18 selects an action from the per-type directory in MAINDAT 278.
 * Collapse instructions between waits into one state frame. The ordinary
 * actor state index, frame and countdown then suffice for saves and replays. */
enum { FALL = 1, IDLE, WALK, ATTACK };
enum { TURN, WAIT, END, JUMP, POSE, MOVE, MOVE_POSE, SPEED, FAST, SLOW, SOUND, RELEASE, CARRY, DOUBLE_MOVE, DOUBLE_POSE, NEUTRAL };

/* CD 0x216c3 selects one of three decay sequences in the common corpse
 * sheet (PUD 105, MAINDAT 120). A zero leaves no persistent corpse. */
static const uint8_t remains[] = {
    1, 2, 1, 2, 0, 0, 1, 2, 1, 2, 0, 0, 1, 2, 0, 0,
    1, 2, 1, 2, 1, 0, 0, 0, 0, 2, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 0, 3, 3, 3, 3, 0, 0, 0, 0, 1, 0, 1, 2
};

typedef struct {
    uint16_t first;
    uint8_t  count;
    uint8_t  repeat;
} clip_t;

/* 0x109f1..0x10a71. Some waits respond only to Slow or only to Haste.
 * The loaded-worker penalty is applied before the spell modifier. */
int         W2_StepWait(const mobj_t *unit, const w2_step_t *step) {
    unsigned op   = step->flags & W2_STEP_WAIT;
    int      tics = step->wait;
    if (op == CARRY && unit->harvest.cargo) {
        ++tics;
    }
    if (op == SPEED || op == CARRY || op == FAST || op == SLOW) {
        if (unit->w2.buffs[W2_BUFF_SLOW] && op != FAST) {
            tics *= 2;
        } else if (unit->w2.buffs[W2_BUFF_HASTE] && op != SLOW && tics > 1) {
            tics /= 2;
        }
    }
    return tics;
}

static bool decode(const w2_blob_t *bank, unsigned pc, int slot, w2_step_t *steps, unsigned *used, clip_t *clip) {
    unsigned   start  = pc;
    unsigned   pixels = 0;
    uint8_t    row    = 0;
    uint8_t    events = 0;
    bool       loop   = false;
    clip->first = (uint16_t)*used;
    /* a corrupt branch or a sequence without waits cannot stall a level load */
    for (size_t budget = bank->size; budget && pc < bank->size; --budget) {
        unsigned op = bank->data[pc++];
        unsigned n  = op == JUMP || op == MOVE_POSE || op == DOUBLE_POSE ? 2 : op == TURN || op == SOUND || op == RELEASE || op == NEUTRAL ? 0 : 1;
        if (op > NEUTRAL || op == END || n > bank->size - pc) {
            return false;
        }
        const uint8_t *arg = bank->data + pc;
        pc += n;
        if (op == JUMP) {
            unsigned next = read_u16_le(arg);
            if (next >= bank->size || loop) {
                return false;
            }
            if (next >= pc) {
                /* idle and death sequences share a common tail */
                start        = next;
                clip->repeat = clip->count;
            } else if (slot == WALK && next == start) {
                /* the last displacement shares the marker of the next cell */
                loop         = true;
                clip->repeat = 1;
            } else {
                /* the worker jumps past the opening pose on the next swing */
                if (slot == ATTACK && next > start && next < bank->size && bank->data[next] == TURN && clip->count) {
                    steps[clip->first].flags |= W2_STEP_KEEP;
                }
                return next >= start && !pixels && !events && clip->count > clip->repeat;
            }
            pc = next;
            continue;
        }
        if (op == MOVE || op == MOVE_POSE || op == DOUBLE_MOVE || op == DOUBLE_POSE) {
            pixels += arg[0] * (op >= DOUBLE_MOVE ? 2u : 1u);
            if (slot != WALK || pixels > UINT8_MAX) {
                return false;
            }
        }
        if (op == POSE || op == MOVE_POSE || op == DOUBLE_POSE) {
            if (arg[n - 1] % 5) {
                return false;
            }
            row = arg[n - 1] / 5;
            continue;
        }
        if (op == MOVE || op == DOUBLE_MOVE || op == SOUND) {
            continue;
        }
        if (op == RELEASE || op == NEUTRAL) {
            events |= op == RELEASE ? W2_STEP_RELEASE : W2_STEP_NEUTRAL;
            continue;
        }
        if (slot == FALL && op == TURN) {
            return true;
        }
        unsigned wait = op == TURN ? 1 : arg[0];
        if (!wait || *used >= bank->size || clip->count == UINT8_MAX) {
            return false;
        }
        steps[(*used)++] = (w2_step_t){row, (uint8_t)pixels, (uint8_t)wait, (uint8_t)(op | events)};
        ++clip->count;
        pixels = 0;
        events = 0;
        if (loop) {
            return op == TURN && clip->count > clip->repeat;
        }
    }
    return false;
}

/* the Wargus attack rows put the one-cycle break after recovery.
 * Keep the CD frame indices so existing saves still refer to the same
 * poses. The already matching flier sequences have no initial TURN. */
static void wargus_attack(const mobjinfo_t *unit, w2_step_t *row, int count) {
    if (count < 2 || (row[0].flags & W2_STEP_WAIT) != TURN || row[count - 1].wait == UINT8_MAX) {
        return;
    }
    row[0].wait = 0;
    ++row[count - 1].wait;
    if (count != 6) {
        return;
    }
    switch (unit->w2.projectile) {
    case W2_FX_AXE:
        row[4].wait = 12;
        break;
    case W2_FX_SUB: case W2_FX_TURTLE:
        row[4].wait = 25;
        break;
    case W2_FX_NONE:
        if (row[3].row == 7 && (row[3].flags & W2_STEP_RELEASE) && row[4].row == 8) {
            /* the four ogre animations now land the blow on row eight */
            row[3].flags &= ~W2_STEP_RELEASE;
            row[4].flags |= W2_STEP_RELEASE;
            row[3].wait   = 3;
            row[4].wait   = 5;
        }
        break;
    default: break;
    }
}

/* the main order dispatcher is called on opcode 0. For a tower it fires
 * directly there (0x19a50). Mobile attackers use opcode 11 (0x10f3c). */
static void A_W2_Frame(mobj_t *unit) {
    const state_t   *state = &states[unit->core.state_id];
    const w2_step_t *step  = &state->steps[unit->core.state_frame];
    bool             turn  = (step->flags & W2_STEP_WAIT) == TURN;
    if (state->sprite == W2_CORPSE_SPRITE) {
        if (!unit->core.state_frame && (unit->type_id == MT_OGRE || unit->type_id == MT_OGRE_MAGE)) {
            static const uint8_t directions[] = {5, 5, 5, 7, 7, 1, 3, 3};
            int facing = angle_to_direction(unit->core.angle, 8, ANG90, true);
            unit->core.angle = direction_to_angle(directions[facing], 8, ANG90, true);
        }
        if (step->flags & W2_STEP_NEUTRAL) {
            unit->owner      = 15;
            unit->team       = 8;
            unit->allegiance = ALLEGIANCE_NEUTRAL;
        }
    } else if (state->group == W2_GROUP_ATTACK) {
        if ((step->flags & W2_STEP_RELEASE) || (turn && (mobjinfo[unit->type_id].w2.flags & W2_STRUCTURE))) {
            A_W2_Attack(unit);
        }
    } else if (state->group == W2_GROUP_WORK) {
        if (unit->w2.repair.target) {
            if (turn) {
                A_W2_Repair(unit);
            }
        } else if (step->flags & W2_STEP_RELEASE) {
            A_W2_Chop(unit);
        }
    } else if (turn) {
        A_Look(unit);
    }
}

static void bind_clip(int id, int sprite, int group, int next, const clip_t *clip, const w2_step_t *steps) {
    const w2_step_t *first = steps + clip->first;
    states[id] = (state_t){
        .sprite    = sprite,
        .frame     = first->row,
        .count     = clip->count,
        .tics      = first->wait,
        .action    = group == W2_GROUP_DEATH && sprite != W2_CORPSE_SPRITE ? NULL : A_W2_Frame,
        .nextstate = next,
        .group     = group,
        .steps     = first,
        .repeat    = clip->repeat
    };
}

void        w2_free_animations(w2_pud_t *pud) {
    if (pud->steps) {
        w2_build_info();
        free(pud->steps);
        pud->steps          = NULL;
        pud->animation_hash = 0;
    }
}

bool        w2_load_animations(w2_pud_t *pud, const w2_blob_t *bank) {
    if (!pud || !bank || !bank->data || bank->size < 2 * (W2_TYPE_COUNT + 1) || bank->size > UINT16_MAX) {
        return false;
    }
    w2_step_t *steps = calloc(bank->size, sizeof(*steps));
    if (!steps) {
        return false;
    }
    clip_t   clips[W2_TYPE_COUNT][ATTACK + 1] = {0};
    clip_t   corpses[4]                       = {0};
    unsigned used                             = 0;
    unsigned body                             = read_u16_le(bank->data + 2 * W2_TYPE_COUNT);
    for (int slot = 1; slot <= 3; ++slot) {
        if (body + sizeof(uint16_t) * 4 > bank->size || !decode(bank, read_u16_le(bank->data + body + 2 * slot), FALL, steps, &used, &corpses[slot]) || !corpses[slot].count) {
            free(steps);
            return false;
        }
    }
    for (int i = 0; i < W2_TYPE_COUNT; ++i) {
        const mobjinfo_t *unit   = &mobjinfo[i + 1];
        bool              mobile = (unit->w2.flags & W2_MOBILE) != 0;
        if (!unit->name || (!mobile && !unit->missilestate)) {
            continue;
        }
        unsigned table = read_u16_le(bank->data + 2 * i);
        if (table < 2 * W2_TYPE_COUNT || table + 2 * (ATTACK + 1) > bank->size) {
            free(steps);
            return false;
        }
        for (int slot = mobile ? FALL : ATTACK; slot <= ATTACK; ++slot) {
            if (slot == ATTACK && (!unit->missilestate || !(unit->w2.attributes & W2_CAN_ATTACK))) {
                continue;
            }
            unsigned pc = read_u16_le(bank->data + table + 2 * slot);
            if (!decode(bank, pc, slot, steps, &used, &clips[i][slot])) {
                free(steps);
                return false;
            }
        }
    }
    /* publish only after validating all programs needed by the roster */
    w2_free_animations(pud);
    pud->steps = steps;
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < bank->size; ++i) {
        hash = G_HashValue(hash, bank->data[i]);
    }
    pud->animation_hash = hash ? hash : 1;
    for (int i = 0; i < W2_TYPE_COUNT; ++i) {
        mobjinfo_t *unit  = &mobjinfo[i + 1];
        int         stand = unit->spawnstate;
        int         walk  = unit->seestate;
        if (clips[i][WALK].count) {
            bind_clip(stand, i, W2_GROUP_STAND, stand, &clips[i][IDLE], steps);
            bind_clip(walk,  i, W2_GROUP_WALK,  walk,  &clips[i][WALK], steps);
            int kind   = i < (int)sizeof(remains) ? remains[i] : 0;
            int corpse = kind ? W2_CORPSE_STATE(i) : 0;
            if (corpse) {
                bind_clip(corpse, W2_CORPSE_SPRITE, W2_GROUP_DEATH, 0, &corpses[kind], steps);
            }
            unit->deathstate = clips[i][FALL].count ? W2_DEATH_STATE(i) : corpse;
            if (clips[i][FALL].count) {
                bind_clip(unit->deathstate, i, W2_GROUP_DEATH, corpse, &clips[i][FALL], steps);
            }
        }
        if (clips[i][ATTACK].count) {
            if (!W2_Legacy()) {
                wargus_attack(unit, steps + clips[i][ATTACK].first, clips[i][ATTACK].count);
            }
            bind_clip(unit->missilestate, i, W2_GROUP_ATTACK, stand, &clips[i][ATTACK], steps);
        }
        if (i == MT_PEASANT - 1 || i == MT_PEON - 1) {
            if (W2_Legacy()) {
                bind_clip(W2_WORK_STATE(i),   i, W2_GROUP_WORK, stand, &clips[i][ATTACK], steps);
                bind_clip(W2_REPAIR_STATE(i), i, W2_GROUP_WORK, stand, &clips[i][ATTACK], steps);
            }
            for (int r = 0; r < 2; ++r) {
                int variant = 2 * (i - 2) + r;
                int carry   = W2_CARRY_STATE(variant) + 1;
                bind_clip(carry, W2_TYPE_COUNT + variant, W2_GROUP_WALK, carry, &clips[i][WALK], steps);
            }
        } else if (i == MT_HUMAN_OIL_TANKER - 1 || i == MT_ORC_OIL_TANKER - 1) {
            int side  = i - (MT_HUMAN_OIL_TANKER - 1);
            int carry = W2_TANK_CARRY_STATE(side) + 1;
            bind_clip(carry, W2_TANK_FULL_SPRITE + side, W2_GROUP_WALK, carry, &clips[i][WALK], steps);
        }
    }
    return true;
}

bool        G_SavedObjectValid(const mobj_t *unit) {
    if (!unit || (unsigned)unit->core.state_id >= W2_STATE_COUNT || unit->w2.build_left_tics < 0 || unit->w2.build_left_tics > unit->w2.build_tics) {
        return false;
    }
    int state_id = unit->core.state_id;
    if (unit->type_id == MT_W2_EFFECT) {
        if (unit->remove && state_id == 0) return true;
        /* The pre-sequence effect state did not identify a lifecycle phase. */
        int kind = unit->w2.fx.kind;
        if ((unsigned)kind >= W2_FX_COUNT || state_id < W2_FX_WAIT(kind) ||
            state_id >= W2_FX_WAIT(kind + 1) || !(unit->traits & MF_STATEONLY) ||
            (unsigned)unit->w2.fx.clock > UINT16_MAX || (unsigned)unit->w2.fx.age > UINT16_MAX ||
            (unsigned)unit->w2.ttl > UINT16_MAX) {
            return false;
        }
        const state_t *phase = &states[state_id];
        int frame = unit->core.state_frame;
        if ((unsigned)frame >= (unsigned)P_StateFrames(phase)) return false;
        int max_tics = state_id == W2_FX_WAIT(kind)
            ? (W2_FIELD_SHARDS - 1) * W2_BLIZZARD_SHARD_DELAY + 1
            : P_StateTics(phase, frame);
        if (unit->core.tics <= 0 || unit->core.tics > max_tics) {
            return false;
        }
        if (unit->missile.duration) {
            /* CD endpoints are signed pixel differences on a PUD map. */
            ivec2_t delta = unit->w2.fx.flight;
            if ((unsigned)unit->missile.duration > INT16_MAX || (unsigned)unit->missile.age > UINT16_MAX ||
                (unsigned)unit->missile.clock > UINT16_MAX || delta.x < -INT16_MAX || delta.x > INT16_MAX ||
                delta.y < -INT16_MAX || delta.y > INT16_MAX) {
                return false;
            }
        }
        return true;
    }
    if (state_id == W2_EFFECT_STATE || state_id >= W2_FX_BEGIN_STATE) return false;
    const state_t *state = &states[unit->core.state_id];
    return !state->steps || (unsigned)unit->core.state_frame < (unsigned)state->count;
}
