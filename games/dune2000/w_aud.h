#ifndef __W_AUD__
#define __W_AUD__

#include "aud.h"
#include <stdio.h>

enum { D2K_AUD_SAMPLES = 1024 };
typedef struct {
    FILE *file;
    uint32_t remaining, decoded;
    aud_state_t state;
} d2k_aud_t;

bool D2K_OpenAUD(d2k_aud_t *stream, const char *root, const char *name);
int D2K_ReadAUD(d2k_aud_t *stream, int16_t pcm[D2K_AUD_SAMPLES]);

#endif /* __W_AUD__ */
