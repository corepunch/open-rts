# Two Seats

A six-minute Dark Colony short about Eli Ward, the sole survivor of a patrol.
An outpost offers shelter, then Eli leads its evacuation back through the
ravine. He goes back for the rear guard when the aliens attack the outpost
from both approaches.

The film takes place on retail HUMAN07. The outpost uses the original
building positions. Eli begins with only his own sight. The film adds the
post and nearby allies to his field of view as he reaches them. The regular
Dark Colony fog pass runs on every frame, drawing over terrain and actors
before the dialogue bubbles. The bubbles use English text and a tail above
the speaker’s head.

`film.inc` contains the staging and continuity checks. `dialogue.tsv` has
the English script with time, duration, and speaker. `voices.tsv` selects
the LibriTTS speaker and pace for each role.

## Rebuild

Use the [macOS capture prerequisites and voice model](../right-side-clear/README.md#rebuild-on-macos)
for Right Side Clear. The two films share the native framebuffer capture,
Core Text glyph rasterization and Piper speech preparation. This film
renders its own 854×480 frame at 30 fps.

```sh
cinematics/eli-ward/render.sh check
mkdir -p build/videos
PIPER_MODEL="$PWD/build/voices/en_US-libritts-high.onnx" \
  cinematics/eli-ward/render.sh render 'build/videos/Dark Colony - Two Seats.mp4'
```

The check runs the entire timeline and saves proof frames under
`build/eli-ward/`. It checks that the opening and siege have live attack
animations, that each speaker is revealed when their cue begins, and that
the rescue party reaches the transport before it leaves. Output is a local
MP4 for review.

## Revised cut and combat proof

The [revised script](revision.md) is the plan for the next full cut. To
review the corrected combat and the raised bubbles while staging it, render
a 25-second excerpt with native effects and no TTS. This mode uses the same
fog and battle actors, puts the Human and Taar sides at war, and stops before
the original retreat choreography needs to be replaced.

```sh
cinematics/eli-ward/render.sh combat-preview 'build/videos/Two Seats - combat test.mp4'
```
