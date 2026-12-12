#ifndef OPEN_RTS_MOVIE_COMPAT_LOG_H
#define OPEN_RTS_MOVIE_COMPAT_LOG_H

/* The standalone PacketVideo decoder has no Android log service. */
#define ALOGE(...) ((void)0)
#define android_errorWriteLog(...) ((void)0)

#endif /* OPEN_RTS_MOVIE_COMPAT_LOG_H */
