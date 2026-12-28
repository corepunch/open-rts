#include "z_local.h"

/* Moving-target lead of the fixed-gun aim, ZED.EXE 0x640ff and the
 * speed-byte branch at 0x763ed..0x764e3 (see docs/Z_EXE_FINDINGS.md,
 * "Moving-target lead records"). Shooters of native type 0x16 (Gatling),
 * 0x21 and 0x22 take the speed-byte branch; every other gun takes the
 * movement-pattern branch at 0x7628f. */

/* The 13 circular records at 0x117e5c, in pixels per native step. */
static const struct { uint8_t length, pixels[5]; } patterns[] = {
    {5,{1,0,0,0,0}}, {4,{1,0,0,0}}, {3,{1,0,0}}, {5,{1,0,0,1,0}},
    {2,{1,0}}, {3,{1,1,0}}, {5,{1,1,1,1,0}}, {1,{1}},
    {3,{2,1,1}}, {2,{2,1}}, {1,{2}}, {3,{3,2,2}}, {2,{3,2}}
};

bool Z_ValidPattern(unsigned level, unsigned cursor) {
    return level < sizeof(patterns)/sizeof(patterns[0]) && cursor < patterns[level].length;
}

void Z_AdvancePattern(mobj_t *unit, int speed_level, int steps) {
    if (speed_level < 0) speed_level = 0;
    if (speed_level > 12) speed_level = 12;
    if (unit->z.pattern_level != speed_level) {
        unit->z.pattern_level = (uint8_t)speed_level;
        unit->z.pattern_cursor = 0;
    }
    if (steps > 0)
        unit->z.pattern_cursor = (unit->z.pattern_cursor + (unsigned)steps) % patterns[speed_level].length;
}

/* 0x640ff adds the quarter bonus in a byte. Shooter +0x67 bit 7, which
 * suppresses the bonus, has no corresponding port flag. */
static uint8_t lead_threshold(int accuracy) {
    uint8_t byte = (uint8_t)accuracy;
    return (uint8_t)(byte + (byte >> 2));
}

bool Z_LeadGate(int accuracy, unsigned roll) {
    return lead_threshold(accuracy) >= (roll & 0x7f);
}

bool Z_RollLead(int accuracy, uint16_t *seed) {
    /* 0x64110..13 returns before 0x70d37 for a negative signed sum. */
    return (lead_threshold(accuracy) & 0x80) || Z_LeadGate(accuracy, Z_NextRandom(seed));
}

/* 0x764a7 jump table 0x14a7a8: north, north-east, ... north-west, each
 * adding the whole step to both axes of a diagonal. */
static ivec2_t facing_step(int facing, int amount) {
    static const ivec2_t unit[8] = {{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1}};
    ivec2_t step = unit[facing & 7];
    return (ivec2_t){step.x * amount, step.y * amount};
}

/* Both branches index the root table with the squared low signed bytes
 * of the source-to-aim differences in tiles (imul al). */
static unsigned travel_steps(const uint8_t *roots, ivec2_t source, ivec2_t aim, int shot_speed) {
    int dx = (int8_t)(((int16_t)(source.x - aim.x)) >> 4);
    int dy = (int8_t)(((int16_t)(source.y - aim.y)) >> 4);
    int index = dx * dx + dy * dy;
    if (index > 0x3ff) index = 0x3ff;
    if (!shot_speed) shot_speed = 8;
    return ((roots[index] << 4) / shot_speed) & 0xff;
}

ivec2_t Z_LeadAim(const uint8_t *roots, ivec2_t source, ivec2_t aim, int target_speed, int facing, int shot_speed) {
    if (!roots) return aim;
    unsigned steps = travel_steps(roots, source, aim, shot_speed);
    return ivec2_add(aim, facing_step(facing, (steps * (target_speed & 0xff)) >> 3));
}

/* 0x76356 masks to six bits, then visits the current node even for zero.
 * Lead reads a local copy of the cursor and never moves the target. */
ivec2_t Z_PatternAim(const uint8_t *roots, ivec2_t source, ivec2_t aim, int level,
                     int cursor, int facing, int shot_speed) {
    if (!roots || !Z_ValidPattern(level, cursor)) return aim;
    unsigned steps = travel_steps(roots, source, aim, shot_speed) & 0x3f;
    if (!steps) steps = 1;
    int amount = 0;
    for (unsigned i = 0; i < steps; ++i)
        amount += patterns[level].pixels[(cursor + i) % patterns[level].length];
    return ivec2_add(aim, facing_step(facing, amount));
}
