#ifndef OPEN_RTS_WARCRAFT_2_W_MEDIA_H
#define OPEN_RTS_WARCRAFT_2_W_MEDIA_H
#include "engine.h"

void W2_StartMedia(const char *root, int *cd_enabled);
void W2_BriefingSpeech(const menu_t *screen, int number, bool orc);
#ifdef RTS_SMACKER
const char *W2_Clip(app_t *app, int index, bool play);
#endif
#endif /* OPEN_RTS_WARCRAFT_2_W_MEDIA_H */
