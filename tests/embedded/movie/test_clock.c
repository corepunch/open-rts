#include "engine.h"
#include "i_platform.h"
#include "movie/stream.h"

#include <assert.h>
#include <inttypes.h>

/* A host clock is monotonic, but its epoch may legitimately be zero. No
 * retail movie or wall-clock sleeps are needed to check the real presenter. */
typedef struct {
    uint64_t now;
    uint64_t shown[4];
    unsigned frames;
} Clock;

static uint64_t time_us(void *user) {
    return ((Clock *)user)->now;
}

static void sleep_ms(void *user, uint32_t ms) {
    ((Clock *)user)->now += (uint64_t)ms * 1000;
}

static bool poll_event(void *user, RtsEvent *event) {
    (void)user;
    (void)event;
    return false;
}

static void present(void *user, const uint8_t *pixels, uint32_t width,
                    uint32_t height, uint32_t pitch) {
    Clock *clock = user;
    assert(pixels && width == 4 && height == 4 && pitch == 16);
    assert(clock->frames < 4);
    clock->shown[clock->frames++] = clock->now;
}

static void check_clock(uint64_t epoch) {
    Clock clock = {.now = epoch};
    RtsHost host = {
        .version = RTS_HOST_VERSION, .size = sizeof(host), .userdata = &clock,
        .poll_event = poll_event, .time_us = time_us, .sleep_ms = sleep_ms,
        .video_rgba = present,
    };
    app_t app = {0};
    rts_host = &host;
    movie_t *movie = Movie_Open(&app, 4, 4, 100000, 0);
    assert(movie);
    for (unsigned i = 0; i < 3; ++i) {
        assert(Movie_Frame(movie, -1) == MOVIE_NEXT);
    }
    assert(clock.frames == 3);
    for (unsigned i = 0; i < 3; ++i) {
        if (clock.shown[i] != epoch + (uint64_t)i * 100000) {
            fprintf(stderr, "Movie clock epoch=%" PRIu64 " frame=%u presented at %" PRIu64 " us, expected %" PRIu64 " us\n",
                    epoch, i, clock.shown[i], epoch + (uint64_t)i * 100000);
            assert(false);
        }
    }
    /* A delayed host must not replay a long backlog at once. */
    clock.now += 400000;
    uint64_t resumed = clock.now;
    assert(Movie_Frame(movie, -1) == MOVIE_NEXT);
    assert(clock.shown[3] == resumed);
    assert(Movie_Finish(movie, 4) == MOVIE_DONE);
    assert(clock.now == resumed + 100000);
    Movie_Close(movie);
    rts_host = NULL;
}

int main(void) {
    check_clock(0);
    check_clock(700000);
    puts("PASS: embedded movie presentation follows zero and nonzero clock epochs and resumes after a host stall");
    return 0;
}
