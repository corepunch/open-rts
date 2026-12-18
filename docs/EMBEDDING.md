# Embedding an Open RTS game

An embedded host runs the normal menus, campaign, HUD and multiplayer loop.
It supplies a surface, an event queue and a clock through the C interface in
[`rts_embed.h`](../include/rts_embed.h). For simulation without menus or pixels,
use the existing `RtsGameModel` interface.

## Startup progress

Set the optional trailing `RtsHost.loading_progress` callback to follow startup
from resource setup through graphics, sound and menu preparation. The callback
receives the current `RTS_LOAD_*` stage and the overall percentage from 0 to 100.
Stage weights are fixed. Sound progress counts processed table entries.
Switch to displaying the game on the first video callback. Hosts built with
either earlier v1 structure size can keep using their existing callbacks.

## Optional full-color cutscenes

The [Dark Colony movie player](DC_COUNCIL_WARS.md#movies) runs inside
the game. Build it with `make PLATFORM=embedded MOVIES=1 dark-colony`
and link `build/movies/lib/libopen-rts-dark-colony.a` with SDL2 and libm.
For external builds, define `RTS_MOVIES` and compile the interface C
sources recursively. Also compile `interface/movie/builtin.cpp` and
`third_party/pvdec/src/*.cpp` as C++17 with exceptions and RTTI disabled.
Add `interface/movie/compat`, `third_party/pvdec/include` and
`third_party/pvdec/src` to their include paths. The host API remains C.

Alternatively use `make PLATFORM=embedded RTS_MOVIES_FFMPEG=1 dark-colony`
and link `build/movies-ffmpeg/lib/libopen-rts-dark-colony.a` with SDL2,
libm and the libraries reported by `pkg-config --libs libavformat libavcodec libavutil`.
In this mode define both macros and omit the C++ decoder sources in an
external build. A minimal FFmpeg build needs the file protocol, AVI demuxer
and Cinepak and MPEG-4 Part 2 decoders.

Set `RtsHost.video_rgba` for direct color. Its buffer contains rows of
red, green, blue and alpha bytes with a byte stride. Consume the frame
before returning, just like indexed video. Fit the image into the display
while preserving the aspect ratio. The host can receive 320×180 RGBA
frames between two indexed game frames. The existing audio callback
receives stereo samples. Playback uses the normal host time, sleep and
input callbacks. No window, audio device or separate thread is opened by
the embedded player.

The field follows the original v1 structure. Set `size` to the size of the
structure used by the application and zero-initialize optional fields.
An earlier v1 host or a host with a null RGBA callback skips the movies.

## Build and link

Run `make PLATFORM=embedded rustfront` in the repository root. Omit the
game name to build all the archives. Each library links one game with the
engine. Use a single archive per application or separate module. The build
combines objects before archiving so the game's strong definitions override
weak engine hooks even when the host only references `rts_run`.

The public header needs only standard C headers. The library still uses SDL2
for in-memory operations including image decoding, surfaces and audio conversion.
It does not own the application's SDL event queue, window or audio device.
The normal `make` and Android builds select the SDL platform by default.

## First frame

This small host supplies a synthetic clock, prints information about one menu
frame and requests a clean shutdown. Save it as `preview.c`.

```c
#include <stdio.h>
#include "rts_embed.h"

typedef struct {
    uint64_t now;
    bool presented;
} Preview;

static void present(void *user, const RtsFrame *frame) {
    Preview *preview = user;
    printf("%u x %u, first color %08x\n", frame->width, frame->height,
           (unsigned)frame->palette[frame->pixels[0]]);
    preview->presented = true;
}

static bool poll_event(void *user, RtsEvent *event) {
    Preview *preview = user;
    if (!preview->presented) return false;
    preview->presented = false;
    event->type = RTS_EVENT_QUIT;
    return true;
}

static uint64_t time_us(void *user) { return ((Preview *)user)->now; }
static void advance(void *user, uint32_t ms) { ((Preview *)user)->now += (uint64_t)ms * 1000; }

int main(void) {
    Preview preview = {0};
    RtsHost host = {
        .version = RTS_HOST_VERSION, .size = sizeof(RtsHost), .userdata = &preview,
        .video = present, .poll_event = poll_event, .time_us = time_us, .sleep_ms = advance
    };
    RtsConfig config = {
        .data_directory = "games/rustfront", .user_directory = "build/profile",
        .width = 640, .height = 480
    };
    return rts_run(&host, &config);
}
```

```sh
make PLATFORM=embedded rustfront
mkdir -p build/profile
cc -std=c11 -Iinclude preview.c build/lib/libopen-rts-rustfront.a $(pkg-config --libs sdl2) -lm -o build/preview
build/preview
```

## Interactive hosts

- `rts_run` blocks until the game exits. Run it on a worker thread if the
  application owns a UI loop. The engine has global state. Serialize calls
  and never start another game from a callback. Keep the host, configuration
  and user data alive until return. All callbacks execute on the caller's thread.
  Use a separate process or sandboxed module if the application needs fault
  isolation. For example, the bundled StarCraft video decoder can exit the
  process on allocation failure.
- Pass paths to game data and an existing writable profile directory. The host
  owns filesystem permissions. A sandbox can preopen a read-only data tree and a
  writable directory for saves. `argc` and `argv` optionally pass game options
  such as `--map maps/skirmish.txt`, excluding the program name. Pass only
  trusted options. Explicit command-line paths and window sizes take precedence.
- Provide monotonic microseconds and a sleep function that yields to the host.
  Pace presentation in the video callback. The game advances fixed simulation
  ticks independently of presentation. Keep the clock and transport running
  during a network game. For a local pause, suspend the worker at a callback
  and exclude the pause interval from the reported clock.
- Copy video or audio buffers before returning if another thread consumes them.
  A scanline is `width` palette indices at `pixels + y * pitch`. The current
  frame carries its own 256-entry palette. Audio, when enabled, is interleaved
  signed stereo PCM at the rate in `RtsAudio`. The mixer carries fractional
  samples across frames and limits catch-up after long stalls.
- Return one event per successful poll, then false when the queue is empty.
  Use physical USB scancodes and `RTS_MOD_*` for shortcuts. Forward UTF-8 input
  separately when `text_input` requests it. On focus loss release held keys and
  mouse buttons. Map the pointer to framebuffer coordinates before dispatch.
  Enqueue `RTS_EVENT_QUIT` to stop. The optional log receives driver diagnostics.
- Leave `network` null for local play. Otherwise supply all five nonblocking
  UDP operations. Use host-order IPv4 addresses and ports. Allow broadcast
  for LAN discovery and support port zero for a joining player. Return zero
  for an empty receive queue. The engine owns discovery, lobby messages and
  lockstep. A transparent transport can exchange its datagrams with the SDL
  build. Hosts that add framing must agree on it between peers.

For an external build system, compile the usual engine and game sources plus
`platform/embedded/*.c` with `RTS_EMBEDDED`, the game's normal compile definitions
and `-ffp-contract=off`. Supply your own entry point. Desktop-only device
implementations and the engine's `main` are excluded in this mode.
