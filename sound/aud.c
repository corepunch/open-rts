#include "aud.h"

/* IMA/DVI ADPCM step sizes and changes in step index. */
static const int steps[] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
    1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

bool AUD_DecodeIMA(aud_state_t *state, const uint8_t *src, size_t bytes,
                   int16_t *pcm, size_t capacity) {
    static const int change[] = {-1, -1, -1, -1, 2, 4, 6, 8};
    enum { LAST = sizeof(steps) / sizeof(*steps) - 1 };
    if (!state || !src || !pcm || bytes > capacity / 2 || (unsigned)state->index > LAST ||
        state->predictor < INT16_MIN || state->predictor > INT16_MAX) return false;
    int value = state->predictor, index = state->index;
    for (size_t i = 0; i < bytes; ++i) {
        /* Westwood uses the low nibble first and rounds the complete delta once. */
        for (int shift = 0; shift <= 4; shift += 4) {
            unsigned code = src[i] >> shift;
            int delta = (steps[index] * (2 * (int)(code & 7) + 1)) >> 3;
            value += code & 8 ? -delta : delta;
            if (value > INT16_MAX) value = INT16_MAX;
            if (value < INT16_MIN) value = INT16_MIN;
            index += change[code & 7];
            if (index > LAST) index = LAST;
            if (index < 0) index = 0;
            *pcm++ = (int16_t)value;
        }
    }
    state->predictor = value;
    state->index = index;
    return true;
}
