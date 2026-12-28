#ifndef OPEN_RTS_MOVIE_AVI_H
#define OPEN_RTS_MOVIE_AVI_H

#include <stddef.h>
#include <stdint.h>

typedef struct avi_s avi_t;
typedef enum { AVI_ERROR = -1, AVI_END, AVI_VIDEO, AVI_AUDIO } avi_packet_t;
typedef enum { AVI_CINEPAK, AVI_XVID } avi_codec_t;

avi_t *AVI_Open(const char *path, avi_codec_t *codec);
void AVI_Close(avi_t *avi);

/* The packet belongs to the reader until the next call or close.
 * A zero-byte video packet repeats the previous picture for one tick. */
avi_packet_t AVI_Next(avi_t *avi, const uint8_t **data, size_t *size);

#endif /* OPEN_RTS_MOVIE_AVI_H */
