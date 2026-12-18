/* Blocking host interface for one statically selected Open RTS game. */
#ifndef OPEN_RTS_INCLUDE_RTS_EMBED_H
#define OPEN_RTS_INCLUDE_RTS_EMBED_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RTS_HOST_VERSION 1u
#define RTS_HOST_LOADING_PROGRESS 1

enum {
    RTS_LOAD_RESOURCES, RTS_LOAD_GRAPHICS, RTS_LOAD_AUDIO, RTS_LOAD_MENU
};

/* Buffers belong to the game and are valid only during the callback.
 * Each pixel is an index into 256 opaque 0xAARRGGBB palette entries. */
typedef struct {
    const uint8_t  *pixels;
    const uint32_t *palette;
    uint32_t width, height, pitch;
} RtsFrame;

typedef struct {
    const int16_t *samples; /* Interleaved left/right, two samples per frame. */
    uint32_t frames, sample_rate;
} RtsAudio;

enum {
    RTS_EVENT_KEY = 1, RTS_EVENT_TEXT, RTS_EVENT_MOTION,
    RTS_EVENT_BUTTON, RTS_EVENT_WHEEL, RTS_EVENT_QUIT
};

enum {
    RTS_MOD_SHIFT = 1, RTS_MOD_CTRL = 2, RTS_MOD_ALT = 4, RTS_MOD_GUI = 8
};

/* Keys use USB HID keyboard page 0x07. Text is a separate UTF-8 event.
 * Pointer coordinates are in framebuffer pixels, relative to the upper left. */
typedef struct {
    uint32_t type;
    union {
        struct { uint32_t scancode, modifiers; bool down, repeat; } key;
        char text[32];
        struct { int32_t x, y, dx, dy; } motion;
        struct { int32_t x, y; uint32_t button; bool down; } button; /* 1 left, 2 middle, 3 right */
        struct { int32_t x, y; } wheel;
    };
} RtsEvent;

/* IPv4 and port are in host byte order. */
typedef struct {
    uint32_t ipv4;
    uint16_t port;
} RtsAddress;

/* Nonblocking UDP. Open returns a nonnegative broadcast-capable handle or
 * -1. Port zero requests an ephemeral port. Send and receive return a byte
 * count, zero for would-block, or -1 on failure. */
typedef struct {
    int32_t (*open)(void *userdata, uint16_t port);
    void (*close)(void *userdata, int32_t socket);
    int32_t (*send)(void *userdata, int32_t socket, const RtsAddress *to, const void *data, uint32_t size);
    int32_t (*receive)(void *userdata, int32_t socket, RtsAddress *from, void *data, uint32_t capacity);
    bool (*resolve)(void *userdata, const char *hostname, uint32_t *ipv4);
} RtsNetwork;

typedef struct {
    uint32_t version, size; /* RTS_HOST_VERSION, sizeof(RtsHost) */
    void *userdata;
    void (*video)(void *userdata, const RtsFrame *frame);
    bool (*poll_event)(void *userdata, RtsEvent *event); /* false when empty */
    uint64_t (*time_us)(void *userdata); /* monotonic microseconds */
    void (*sleep_ms)(void *userdata, uint32_t ms);

    /* Optional. NULL audio/network disables that service. */
    void (*audio)(void *userdata, const RtsAudio *audio);
    void (*text_input)(void *userdata, bool enabled);
    void (*log)(void *userdata, const char *message);
    const RtsNetwork *network;

    /* Optional v1 extension for full-color movies. Each pixel is four
     * bytes R,G,B,A and pitch is in bytes. Storage is borrowed. */
    void (*video_rgba)(void *userdata, const uint8_t *pixels, uint32_t width,
                       uint32_t height, uint32_t pitch);

    /* optional v1 extension. Percent covers startup through menu preparation (0..100). */
    void (*loading_progress)(void *userdata, uint32_t stage, uint32_t percent);
} RtsHost;

typedef struct {
    const char *data_directory;
    const char *user_directory;
    uint32_t width, height; /* Both zero selects the game's default size. */
    int argc;               /* Optional game arguments, excluding argv[0]. */
    const char *const *argv;
} RtsConfig;

/* Calls the host on the calling thread until quit. Keep both structures
 * alive throughout the call. One active game per linked image. Return zero
 * on normal shutdown, nonzero on invalid configuration or game failure. */
int rts_run(const RtsHost *host, const RtsConfig *config);

#ifdef __cplusplus
}
#endif
#endif /* OPEN_RTS_INCLUDE_RTS_EMBED_H */
