#ifndef __DR_ASSETS__
#define __DR_ASSETS__

#include "engine.h"

static inline bool DR_FileAvailable(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
}

bool DR_ExpansionMission(const char *path);
bool DR_ReadFtg(const char *path, const char *name, lumpview_t *out);

typedef struct {
    char select[4][32], reply[4][32], death[32];
} dr_voice_t;
bool DR_ReadVoices(const char *root, const char *map_path, dr_voice_t *voices);
extern const soundinfo_t dr_soundinfo;

#endif /* __DR_ASSETS__ */
