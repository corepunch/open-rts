#ifndef OPEN_RTS_MUSIC_H
#define OPEN_RTS_MUSIC_H

#include <stdbool.h>

/* Music is local presentation state, outside simulation ticks and saves. */
bool S_PlayTrack(const char *path, bool loop);
bool S_StreamTrack(void);
bool S_TrackPlaying(void);
void S_StopTrack(void);

#endif /* OPEN_RTS_MUSIC_H */
