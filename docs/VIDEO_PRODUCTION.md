# OpenRTS video production

OpenRTS videos are rendered directly from the engine’s framebuffer before it
reaches a display. We run the game headless with `SDL_VIDEODRIVER=dummy` and
record the engine’s audio mixer on the same timeline. This lets us render a
match or a film without occupying the desktop or driving it with a mouse.

## Plan the recording

- For **gameplay**, choose a retail mission or a skirmish the engine can run.
  Record the game ID, retail data and map paths, factions, match mode, and
  capture start and end. Use the computer player for AI matches and follow the
  action with the spectator camera. Show enough of the match to make the
  opening, the battle, and the result understandable. Label excerpts and AI
  matches accurately in the video description.
- For **short films**, write the script and show it for approval before
  rendering the full cut. Plan the opening, the event that changes the
  situation, and the outcome. Give characters names. Keep orders and reactions
  short during combat. Stage the action as it would play in the game and add
  speech bubbles for the story.
- Start on the retail map with its authored units, buildings and terrain.
  Preserve anchor positions, such as Dark Colony’s pentagonal city pads. Use
  original sprites for props and establish them in the story. In *Right Side
  Clear*, Solaris is shown at its authored HUMAN07 site, and the wreck uses
  the retail saucer, debris and pod sprites as film scenery. See the
  [Dark Colony asset findings](DC_EXE_FINDINGS.md#human07-solaris-sites-and-saucer-sprite-evidence-2026-11-30).

## Stage continuous gameplay

- **Keep every actor and object accounted for.** Establish the starting cast,
  buildings and props in the scenario. After play starts, show where arrivals
  come from. Have units travel from an established position, emerge from fog
  along a route, leave a production building or unload from a transport. Follow
  departures through movement, boarding or the game's normal death sequence.
  A cut can shorten travel while the simulation continues. Keep positions and
  outcomes consistent across the edit. Off-camera spawns, removals and
  teleports break continuity even when the edit hides them.
- **Build with a worker.** Bring a valid builder to the site, issue the game's
  construction order and show the builder and the game's construction stages
  through completion. If the game uses a foundation, scaffolding or a building
  animation, show it in sequence. Place buildings that already exist in the
  starting scenario.
- **Play out combat.** Give an invading force a point of origin and a route
  into the base. Have it engage a target and have the defending units return
  fire through the engine's combat rules. Show attacks connect, damage take
  effect and the fight resolve. Units killed in the fight go through the game's
  death animation and leave whatever wreckage or remains the game produces.
  Survivors continue their objective or make a visible retreat. An invader
  left idle inside the base is an unfinished encounter. Use a scene the chosen
  game can play through its normal mechanics.

## Record and export

Record the simulation as a demo before rendering the film. The
[cinematic runner](../cinematics/README.md) records commands from a cue sheet
and embeds presentation records for the camera, cuts and dialogue. Replay
that file to render frames and a separate stereo WAV. During scripted films,
the demo's authored events and commands drive the scenario. Build
`build/bin/cinematic-<game>` for the game and use its supported orders.

The existing macOS match captures used local drivers that passed engine
frames and mixer audio to AVFoundation for H.264 and AAC encoding.
[*Right Side Clear*](../cinematics/right-side-clear/README.md) has a separate
rebuild script with its pinned engine revision, original staging, English
dialogue cues, and voice settings. *Zero Manifest* is the example for the
general-purpose cinematic runner.

From the repository root, with legally obtained and unpacked StarCraft data,
run the cue and demo checks and inspect a frame. Use simulation time for `--demo-frame`,
including when the corresponding interval is omitted from the edit.

```sh
make test-cinematic
map='data/STARCRAFT/maps/(4)tarsonis orbital.scm/staredit/scenario.chk'
demo=/tmp/zero-manifest.ortsdemo
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --record \
  data/STARCRAFT "$map" cinematics/zero-manifest.cue "$demo"
SDL_VIDEODRIVER=dummy build/bin/cinematic-starcraft --demo-frame \
  data/STARCRAFT "$demo" 504.3 /tmp/strike.bmp
```

Match the game and the requested framing. The Zero Manifest demo cut uses
StarCraft's 640×480 4:3 frame at 24 fps, native world pixels and player fog
of war. For other productions, set the output to fit the source. Stream frames into
the encoder as they are rendered. Use the [MP4 export commands](../cinematics/README.md#zero-manifest)
for the BGRA stream and WAV. Budget for the final MP4, separate audio and
picture files, model files and caches before starting. Use cloud execution for
jobs expected to use more than 500 MB when they can run there. Keep unique
masters and source recordings in persistent storage and record how to find
and reproduce them.

## Dialogue, voices and review

Open directly on the scene. Leave the video title in the listing metadata
and omit opening title cards and title overlays. Frame the action by moving
the camera. Start at the game's native scale and keep close shots at or below
1.5×.

Render speech bubbles at 1:1 in the final output raster, after all camera
zoom and resizing. Use a legible antialiased outline font for film dialogue.
Keep the bubble clear of the action and check wrapped lines in a phone-size
preview. For films with portraits, use the game's native HUD portrait aligned
to the top left.

For the English cuts, use English for both the text and voices. We used local
Piper with an English LibriTTS voice model. Keep a cue list with the start
time, display duration, character name and exact line. Give each recurring
character a consistent voice. Mix cues into the engine recording on that
timeline. Check that the spoken line matches the bubble, fits its display
time, and can be heard over music and effects. Record model and dataset
credits with the production files.

Watch the exported MP4 and check that the video and stereo audio play from
opening to end. Check both sides of every cut for actor and object continuity.
Verify building anchors and construction stages, follow each fight from
approach to outcome, and inspect destruction frame by frame. Check portrait
alignment, speech legibility and voice timing. Preview the finished film with
the owner and get approval before uploading it.

## Publish to YouTube

1. Put the game name and a specific mission, matchup or story hook in the
   English title. Add the original release year when it helps identify the
   game. Use platform terms such as `DOS` only when they describe the video.
2. Lead the English description with what viewers will see. Include the
   following lines in every description and keep applicable chapters and
   credits. Describe Rustfront as our own original RTS built on OpenRTS.

   ```text
   OpenRTS is an open-source engine for classic real-time strategy games.
   Source code and build instructions: https://github.com/corepunch/open-rts
   ```

3. Put tags in the Studio Tags field. Use the game’s name and common spelling
   variants, the actual map or mode, `OpenRTS`, and `open source RTS engine`.
4. Choose a frame with a clear subject, such as a large unit, and check the
   thumbnail at small size. Add links from relevant older videos through end
   screens when those edits are in scope.
5. Verify the saved metadata and intended visibility in Studio. For a title
   test, keep the thumbnail fixed and compare impressions, click-through rate
   and watch time in Studio.
