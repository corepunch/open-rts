#include "dark-colony.h"
#include "dc_local.h"
#include "info.h"
#include <stdlib.h>

bool        DC_ArmingArtifact(const mobj_t *unit)  {
    int state = unit->core.state_id;
    return state >= S_LENS_ARM && state <= S_TEKT_ARM && state != S_MAKT_LOWER;
}

static void arm(mobj_t *unit)                      {
    DC_SetAnimation(unit, DC_ANIM_DEPLOY, DC_ANIM_ONCE);
    if (unit->anim.sequence == DC_ANIM_DEPLOY) {
        unit->core.tics = -1;
        DC_ShowAnimation(unit);
    }
}

// EXP 0x41f551 and 0x420c84 start the effect after the last deployment frame
bool        DC_StartArtifact(mobj_t *unit)         {
    static const int deploy[] = {S_LENS_ARM, S_MAKT_LOWER, S_LUNA_ARM, S_HYYK_ARM, S_TEKT_ARM};
    if (!(unit->traits & MF_MOBILE) || unit->capturable || unit->team >= DC_PLAYER_COUNT || !DC_CanDeploy(unit)) {
        return false;
    }
    P_ClearMove(unit);
    unit->attack.target = NULL;
    unit->waypoints     = (waypoints_t){0};
    unit->traits       &= ~(MF_MOBILE | MF_SELECTABLE | MF_SELECTED);
    S_ActorSound(unit, SE_DEPLOY);
    if (!P_SetMobjState(unit, deploy[unit->native_type_id - DC_TYPE_LENS])) {
        return false;
    }
    if (DC_ArmingArtifact(unit)) {
        arm(unit);
    }
    return true;
}

/* EXP 0x41f819 records direction and the L1 distance in native 8.8 units */
static void attract(mobj_t *unit, fixed3_t center) {
    if (!unit->speed || unit->type_id == MT_DROPSHIP || unit->special.distance) {
        return;
    }
    fixed3_t delta     = fixed3_sub(unit->core.position, center);
    int      vector[3] = {delta.x / 256, delta.y / 256, delta.z / 256};
    int      norm      = abs(vector[0]) + abs(vector[1]) + abs(vector[2]);
    P_ClearMove(unit);
    unit->attack.target  = NULL;
    unit->waypoints      = (waypoints_t){0};
    unit->harvest.target = -1;
    unit->harvest.phase  = HARVEST_PHASE_NONE;
    unit->traits         = MF_RENDERABLE | MF_NOBLOCKMAP;
    unit->special.distance = norm ? (uint16_t)norm : 1;
    if (norm) {
        for (int i = 0; i < 3; ++i) {
            unit->special.velocity[i] = (int16_t)(vector[i] * 256 / norm);
        }
    }
}

/* Tektara visits the region by X, Y, then ground before air. Avoid an
 * occupancy scan of the entire thinker list at each cell of a 257x257 box. */
static int  compare_cells(const void *lhs, const void *rhs) {
    const mobj_t *a     = *(mobj_t *const *)lhs;
    const mobj_t *b     = *(mobj_t *const *)rhs;
    ivec2_t       first = DC_OccupiedPosition(a);
    ivec2_t       last  = DC_OccupiedPosition(b);
    if (first.x != last.x) {
        return first.x - last.x;
    }
    if (first.y != last.y) {
        return first.y - last.y;
    }
    if ((a->traits ^ b->traits) & MF_FLY) {
        return a->traits & MF_FLY ? 1 : -1;
    }
    return (a->id > b->id) - (a->id < b->id);
}

static void recruit(const mobj_t *source) {
    ivec2_t    center = DC_OccupiedPosition(source);
    mobjlist_t fauna  = P_ListMobjs();
    int        count  = 0;
    for (int i = 0; i < fauna.count; ++i) {
        mobj_t *other = fauna.items[i];
        if (other->team == DC_TEAM_WILDLIFE && other->hp > 0 && !other->remove && !(other->traits & (MF_MISSILE | MF_NOBLOCKMAP))) {
            ivec2_t cell = DC_OccupiedPosition(other);
            if (abs(cell.x - center.x) <= 128 && abs(cell.y - center.y) <= 128) {
                fauna.items[count++] = other;
            }
        }
    }
    if (count > 1) {
        qsort(fauna.items, count, sizeof(*fauna.items), compare_cells);
    }
    for (int i = 0; i < count && !DC_TroopLimitReached(source->team); ++i) {
        mobj_t *animal = fauna.items[i];
        DC_AssignTeam(animal, source->team);
        P_ClearMove(animal);
        animal->attack.target = NULL;
    }
    P_FreeMobjList(&fauna);
}

void        A_DC_Artifact(mobj_t *source) {
    // a finished deployment must not overwrite the burst with an idle pose
    source->anim = (dc_animation_t){0};
    ivec2_t center = DC_OccupiedPosition(source);
    source->traits = MF_RENDERABLE | MF_NOBLOCKMAP;
    if (source->type_id == MT_LENS) {
        /* gun 46 and BOOMSTAT 11 share the mine's class and 7x7 kernel */
        mobj_t burst = {.info = actor_type_by_id(MT_MINE_BLAST), .core.position = source->core.position, .target = source, .owner = source->owner, .missile.damage = 8000};
        A_Explode(&burst);
        source->hp = 0;
        P_SetMobjState(source, S_LENS_BURST);
        return;
    }
    if (source->type_id == MT_HYYK) {
        /* the original and four copies each get their own bounce counter */
        for (int i = 0; i < 5; ++i) {
            mobj_t *ball = i ? P_SpawnMobj(source->core.position, MT_HYYK) : source;
            if (!ball) {
                break;
            }
            DC_AssignTeam(ball, source->team);
            ball->traits = MF_RENDERABLE | MF_NOBLOCKMAP;
            P_SetMobjState(ball, S_HYYK_BOUNCE);
            DC_SetAnimation(ball, DC_ANIM_FIRE, DC_ANIM_LOOP);
        }
        return;
    }
    if (source->type_id == MT_TEKT) {
        recruit(source);
    } else {
        for (int x = center.x - 7; x <= center.x + 7; ++x) {
            for (int y = center.y - 7; y <= center.y + 7; ++y) {
                if (!L_Contains(&level, x, y)) {
                    continue;
                }
                for (int layer = 0; layer < 2; ++layer) {
                    mobj_t *other = DC_Occupant((ivec2_t){x, y}, layer != 0, false);
                    if (!other || other->type_id == MT_DROPSHIP) {
                        continue;
                    }
                    if (source->type_id == MT_MAKT) {
                        attract(other, source->core.position);
                    } else if (source->type_id == MT_LUNA && other->team < DC_PLAYER_COUNT) {
                        other->special.confused = 25 + (P_DC_Random() & 31);
                        other->attack.target    = NULL;
                        other->move_only        = false;
                    }
                }
            }
        }
    }
    // object_deploying finishes the source's native death sequence.
    // Consuming an artifact must not award a combat kill.
    source->hp = 0;
    P_SetMobjState(source, mobjinfo[source->type_id].deathstate);
}

/* EXP 0x42058d changes heading every four or twelve steps and on impact.
 * A city module with 600 HP or less is immune to the next impact. */
static void bounce(mobj_t *ball) {
    dc_special_t *state  = &ball->special;
    bool          turn   = !state->wait;
    mobj_t       *victim = DC_Occupant(DC_OccupiedPosition(ball), false, false);
    if (!turn) {
        --state->wait;
    }
    if (victim) {
        bool city = (victim->type_id >= MT_EXCOPOD && victim->type_id <= MT_ALIEN_RSCHIVE) || victim->type_id == MT_CITY_TOWER || victim->type_id == MT_PIMPTOWR;
        if (!city || victim->hp > 600) {
            P_DamageMobj(victim, ball, 400);
        }
        turn = true;
    }
    fixed2_t at   = fixed3_xy(ball->core.position);
    fixed2_t next = fixed2_add(at, (fixed2_t){state->velocity[0] * 256, state->velocity[1] * 256});
    ivec2_t  cell = fixed2_cell(next);
    if (L_Contains(&level, cell.x, cell.y)) {
        ball->core.position = fixed3_with_xy(ball->core.position, next);
    } else {
        turn = true;
    }
    if (!turn) {
        return;
    }
    state->wait = 4 + (P_DC_Random() & 8);
    if (++state->rebounds > 32) {
        ball->hp = 0;
        P_SetMobjState(ball, S_HYYK_DIE);
        return;
    }
    int     sign    = P_DC_Random() & 1 ? -1 : 1;
    int     offset  = 48 + (P_DC_Random() & 31);
    uint8_t heading = (uint8_t)((ball->core.angle >> 24) + sign * offset);
    ivec2_t dir     = DC_Direction(heading);
    state->velocity[0] = (int16_t)(dir.x * DC_ARTIFACT_SPEED / 800);
    state->velocity[1] = (int16_t)(dir.y * DC_ARTIFACT_SPEED / 800);
    ball->core.angle   = (angle_t)heading << 24;
}

void        DC_TickArtifact(mobj_t *unit) {
    dc_special_t *state = &unit->special;
    if (state->distance) {
        if (state->distance < 256) {
            P_RemoveMobj(unit);
            return;
        }
        int scale   = 65536 / (state->distance > 1024 ? 1024 : state->distance);
        int step[3] = {0};
        for (int i = 0; i < 3; ++i) {
            step[i] = state->velocity[i] * scale / 512;
        }
        unit->core.position = fixed3_sub(unit->core.position, (fixed3_t){step[0] * 256, step[1] * 256, step[2] * 256});
        state->distance    -= abs(step[0]) + abs(step[1]) + abs(step[2]);
        return;
    }
    if (unit->core.position.z > 0) {
        fixed_t z = unit->core.position.z - 2 * DC_ARTIFACT_SPEED * DC_NATIVE_SCALE;
        unit->core.position.z = z > 0 ? z : 0;
    } else if (unit->core.state_id == S_MAKT_LOWER) {
        P_SetMobjState(unit, S_MAKT_ARM);
        arm(unit);
    } else {
        bounce(unit);
    }
}
