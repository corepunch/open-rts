# Cinematics

A cinematic runs an open-rts level with its map geometry, doodads and placed
objects. A cue sheet gives additional actors names and issues the same tic
commands used during play. The engine handles pathfinding, turning, movement
and idle states, attacks, projectile and death effects, transport and sound.
Campaign triggers and computer-player orders are omitted so they cannot
compete with the cue sheet. The spectator camera sees the live world while
normal player visibility still applies to combat. It draws no selection,
status, memory or fog overlays.

Follow the [video production guide](../docs/VIDEO_PRODUCTION.md) for framing
and dialogue. See [Right Side Clear](right-side-clear/README.md) for the Dark Colony
film's staging, voice settings, and independent macOS rebuild command.

## Zero Manifest

The 5:54 English cut uses the original StarCraft map **Tarsonis Orbital**. The cast
has three named civilian passengers representing the larger evacuation group.
They board and leave the same Dropship as live units. Scheduled damage to
structures stages the off-screen battery strikes through the engine's death
and effect states. The tighter edit retains a continuous simulation and cuts
forward between orders, contact, repairs, boarding, and the escape. Camera
zoom applies to the world. Speech bubbles are antialiased and drawn at 1:1
in the final frame. Late arrivals are staged during omitted intervals and
revealed on new shots.

```sh
make build/bin/cinematic-starcraft
map='data/STARCRAFT/maps/(4)tarsonis orbital.scm/staredit/scenario.chk'
cues=cinematics/zero-manifest.cue
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --check data/STARCRAFT "$map" "$cues"
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --frame data/STARCRAFT "$map" "$cues" 504.3 /tmp/strike.bmp
```

Building the cinematic runner requires FreeType via `pkg-config`. It uses a
system outline font at render time. Set `OPEN_RTS_CINEMATIC_FONT` to a font
file if the default Helvetica Neue or DejaVu Sans is unavailable.

For video, stream 1280×720 BGRA at 24 fps to an encoder and write the engine's
stereo WAV separately. The standalone tool can link against other game plugins
with `make build/bin/cinematic-<game>`. Game-specific commands still require
support from the selected plugin.

```sh
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --render data/STARCRAFT "$map" "$cues" - /tmp/manifest.wav |
  ffmpeg -f rawvideo -pixel_format bgra -video_size 1280x720 -framerate 24 -i - \
    -c:v libx264 -pix_fmt yuv420p /tmp/manifest-picture.mp4
ffmpeg -i /tmp/manifest-picture.mp4 -i /tmp/manifest.wav \
  -c:v copy -c:a aac -movflags +faststart manifest.mp4
```

`OPEN_RTS_DEBUG_CINEMATIC=1` prints each gameplay or camera cue before it runs.
Use `-` for the WAV argument to omit audio. `--frame` uses simulation time
even if the requested frame falls in a segment omitted from the film.

## Cue sheet

Start with `duration <whole seconds>`. Cues begin with an elapsed time in
seconds and may use decimals. Cues at the same time run in file order. Lines
starting with `#` are comments. Map coordinates are in cells, with the same axes
as the selected game. Actors use fixed IDs assigned by the engine. Use a
different name for each spawn.

| Cue | Arguments |
| --- | --- |
| `spawn` | name, engine unit type ID, x, y, player slot |
| `move` | actor, x, y |
| `attack`, `board`, `repair` | actor, target actor |
| `stop`, `deploy` | actor |
| `unload` | transport, x, y |
| `cast` | actor, game ability ID, x, y |
| `damage` | actor, hit points of environmental damage |
| `stock` | player slot, resource index, amount to add |
| `remove` | actor, for clearing an off-camera object |
| `cut` | x, y, optional zoom from 1 to 3 |
| `pan` | seconds, x, y, optional zoom from 1 to 3 |
| `omit` | seconds to leave out of the video and audio export |
| `follow` | actor |
| `say` | actor or `-` for radio, seconds, `SPEAKER|Line of dialogue` |
| `title` | seconds, text |
| `expect` | actor, `alive`, `dead`, `moved`, `idle`, `loaded`, `visible`, `damaged`, `healthy`, or `near x y radius` |

Append `?` to an order, damage, or removal cue if a prior encounter can kill
its actor or target. Add an `expect` cue to verify movement, combat or transport
outcomes at the intended beat.

`omit` ranges must be disjoint and begin and end on both a simulation tic and
a video frame boundary. Whole and half seconds work. Orders, movement, camera
and sound continue through those intervals, and the exported tracks cut
together when recording resumes.
