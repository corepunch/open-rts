#ifndef OPEN_RTS_MOVIE_STREAM_H
#define OPEN_RTS_MOVIE_STREAM_H

#include "engine.h"
#include "player.h"

/* The buffer is owned by the player. A decoder fills it before Movie_Frame.
 * The sample format is fixed for the lifetime of a stream. */
movie_t *Movie_Open(app_t *app, unsigned width, unsigned height, double frame_us, unsigned volume);
void Movie_Close(movie_t *movie);
uint8_t *Movie_Pixels(movie_t *movie);
bool Movie_QueueAudio(movie_t *movie, const void *data, size_t size, int rate, int channels, int bits);

#endif /* OPEN_RTS_MOVIE_STREAM_H */
