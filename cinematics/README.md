# Cinematics

A cinematic runs an open-rts level with its map geometry, doodads and placed
objects. A cue sheet supplies scenario events and issues the same tic
commands used during play. The recording stores those commands in a demo,
with camera, cuts and speech bubbles as presentation records. Replaying the
demo advances live engine objects. Player fog and visibility stay active
with the HUD hidden. Scene demos substitute their authored scenario events
and orders for campaign triggers and computer-player orders.

Follow the [video production guide](../docs/VIDEO_PRODUCTION.md) for gameplay
continuity, framing and dialogue. See [Right Side Clear](right-side-clear/README.md)
for the Dark Colony film's staging, voice settings, and macOS rebuild command.

## Zero Manifest

The 5:57 English cut uses the original StarCraft map **Tarsonis Orbital**. The cast
has three named civilian passengers representing the larger evacuation group.
They board and leave the same Dropship as live units. Scheduled damage to
structures stages the off-screen battery strikes through the engine's death
and effect states. The tighter edit retains a continuous simulation and cuts
forward between orders, contact, repairs, boarding, and the escape. Buildings
already present are part of the starting scene. Nera builds the guard bunker
from an ordinary SCV order, with the native construction poses and cutter.
This existing cut uses omitted intervals to stage some arrivals. Follow the
continuous gameplay rules below when authoring new scenes. Speech bubbles
use antialiased text at 1:1 in the 640×480 frame.

```sh
make build/bin/cinematic-starcraft build/bin/starcraft
map='data/STARCRAFT/maps/(4)tarsonis orbital.scm/staredit/scenario.chk'
cues=cinematics/zero-manifest.cue
demo=/tmp/zero-manifest.ortsdemo
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --record data/STARCRAFT "$map" "$cues" "$demo"
SDL_VIDEODRIVER=dummy build/bin/starcraft --demo-check "$demo"
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --demo-frame data/STARCRAFT "$demo" 348.5 /tmp/bunker.bmp
```

Building the cinematic runner requires FreeType via `pkg-config`. It uses a
system outline font at render time. Set `OPEN_RTS_CINEMATIC_FONT` to a font
file if the default Helvetica Neue or DejaVu Sans is unavailable.

For video, stream 640×480 BGRA at 24 fps to an encoder and write the engine's
stereo WAV separately. The standalone tool can link against other game plugins
with `make build/bin/cinematic-<game>`. Game-specific commands still require
support from the selected plugin.

```sh
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --replay data/STARCRAFT "$demo" - /tmp/manifest.wav |
  ffmpeg -f rawvideo -pixel_format bgra -video_size 640x480 -framerate 24 -i - \
    -c:v libx264 -pix_fmt yuv420p /tmp/manifest-picture.mp4
ffmpeg -i /tmp/manifest-picture.mp4 -i /tmp/manifest.wav \
  -c:v copy -c:a aac -movflags +faststart manifest.mp4
```

`OPEN_RTS_DEBUG_CINEMATIC=1` prints each gameplay or camera cue before it runs.
Use `-` for the WAV argument to omit audio. `--demo-frame` uses simulation time
even if the requested frame falls in a segment omitted from the film.

## Play demos in the game

With StarCraft data installed, `build/bin/starcraft --play-demo "$demo"`
plays the simulation and camera in the game window. It runs the full simulation
timeline. The cinematic exporter reads the same file and adds the speech
bubbles and editorial cuts.

Use `build/bin/starcraft --attract-demo "$demo"` to play it after ten seconds
of inactivity on the main menu. A key press, click, or the end of the demo
returns to the menu. The game also looks for `demo1.ortsdemo` under its data
root on normal menu startup. With the retail map installed, run
`make starcraft-attract` to generate the 24-second Tarsonis Orbital demo
from `starcraft-attract.cue` and install it there.

To record a normal offline match, start it with `--map` and
`--record-demo path/to/match.ortsdemo`. Exit the match to finish the file,
then open it with `--play-demo`. Demos carry the game ID, map, speed, initial
state signature and final state hash. Use the same engine and retail data
when replaying a recording.

Doom records startup settings and player tic commands in its demo stream.
Its title sequence defers playback of DEMO1, DEMO2 and later demos to the
game loop, then advances when a demo ends. OpenRTS uses the same command
lifecycle with its RTS command codec and optional scene records.
[Doom demo commands](https://github.com/id-Software/DOOM/blob/master/linuxdoom-1.10/g_game.c#L1491-L1565)
[Doom title sequence](https://github.com/id-Software/DOOM/blob/master/linuxdoom-1.10/d_main.c#L441-L529)

## Cue sheet

Start with `duration <whole seconds>`. Cues begin with an elapsed time in
seconds and may use decimals. Cues at the same time run in file order. Lines
starting with `#` are comments. Map coordinates are in cells, with the same axes
as the selected game. Actors use fixed IDs assigned by the engine. Use a
different name for each spawn.

For films, use `spawn` to establish the starting scene. After play starts,
have actors arrive and depart through gameplay. Use `move` and `attack` for
approaching enemies and their defenders, and let the engine resolve combat
and deaths. Use `construct` with a worker to build and `site` to name the
resulting construction site. Reserve `remove` for staging tests. Direct
`damage` is a scenario tool. Use normal attack orders and weapon effects to
resolve fights. Camera cuts and `omit` ranges edit the presentation while
the simulation continues. Stage the actions themselves as gameplay.

| Cue | Arguments |
| --- | --- |
| `spawn` | name, engine unit type ID, x, y, player slot |
| `move` | actor, x, y |
| `attack`, `board`, `repair` | actor, target actor |
| `stop`, `deploy` | actor |
| `unload` | transport, x, y |
| `cast` | actor, game ability ID, x, y |
| `construct` | builder, building product ID, top-left cell x and y |
| `site` | name, building type ID, top-left cell x and y, for naming an actual construction site |
| `damage` | actor, hit points of environmental damage |
| `stock` | player slot, resource index, amount to add |
| `remove` | actor, for staging tests |
| `cut` | x, y, optional zoom from 1 to 3 |
| `pan` | seconds, x, y, optional zoom from 1 to 3 |
| `omit` | seconds to leave out of the video and audio export |
| `follow` | actor |
| `say` | actor or `-` for radio, seconds, `SPEAKER|Line of dialogue` |
| `title` | seconds, text |
| `expect` | actor, `alive`, `dead`, `moved`, `idle`, `loaded`, `visible`, `damaged`, `healthy`, `building`, `built`, or `near x y radius` |

Append `?` to an order, damage, or removal cue if a prior encounter can kill
its actor or target. Use `expect` to verify movement or arrival (`moved`,
`near`), construction (`building`, `built`), transport (`loaded`), and combat
damage and the outcome (`damaged`, `dead`, `alive`) at the intended beats.
Review the rendered shots to confirm the viewer can follow those events.

`omit` ranges must be disjoint and begin and end on both a simulation tic and
a video frame boundary. Whole and half seconds work. Orders, movement, camera
and sound continue through those intervals, and the exported tracks cut
together when recording resumes.
