#ifndef OPEN_RTS_MOVIE_CINEPAK_H
#define OPEN_RTS_MOVIE_CINEPAK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct cinepak_s cinepak_t;

cinepak_t *Cinepak_Create(void);
void Cinepak_Destroy(cinepak_t *decoder);
/* One nonempty cvid packet. Keep the 320 x 180 RGBA buffer between frames
 * for skipped blocks. Start each movie with a fresh decoder. */
bool Cinepak_Decode(cinepak_t *decoder, const uint8_t *data, size_t size, uint8_t *rgba);

#endif /* OPEN_RTS_MOVIE_CINEPAK_H */
