#ifndef __AUD__
#define __AUD__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Westwood mono IMA ADPCM. Zero once per track and keep across chunks. */
typedef struct {
    int predictor;
    int index;
} aud_state_t;

/* Writes two signed samples per input byte. Capacity counts int16_t samples. */
bool AUD_DecodeIMA(aud_state_t *state, const uint8_t *src, size_t bytes,
                   int16_t *pcm, size_t capacity);

#endif /* __AUD__ */
