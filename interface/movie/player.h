#ifndef OPEN_RTS_MOVIE_PLAYER_H
#define OPEN_RTS_MOVIE_PLAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* AVI profile of the supported Dark Colony editions. Other formats
 * supply their own geometry and time base in Movie_Open. */
enum {
    MOVIE_WIDTH = 320,
    MOVIE_HEIGHT = 180,
    MOVIE_FPS = 15,
    MOVIE_RATE = 11025,
    MOVIE_SAMPLES = MOVIE_RATE / MOVIE_FPS,
};

enum { MOVIE_QUIT = -1, MOVIE_ERROR, MOVIE_DONE, MOVIE_NEXT };

typedef struct movie_s movie_t;

/* Exactly one backend defines Movie_Decode. The player owns the clock,
 * controls, sound queue and display for both decoders. */
int Movie_Decode(movie_t *movie, const char *path, uint8_t *rgba);
bool Movie_QueuePCM(movie_t *movie, const uint8_t *data, size_t size);
void Movie_Convert420(uint8_t *rgba, const uint8_t *y, int pitch, const uint8_t *u, int u_pitch,
                      const uint8_t *v, int v_pitch);
int Movie_Frame(movie_t *movie, int64_t due);
int Movie_Finish(movie_t *movie, int64_t duration);

#ifdef __cplusplus
}
#endif
#endif /* OPEN_RTS_MOVIE_PLAYER_H */
