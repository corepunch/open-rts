# Two Seats

A 2:25 Dark Colony short about Eli Ward, the sole survivor of a patrol.
An outpost offers shelter, then Eli leads its evacuation back through the
ravine. He goes back for the rear guard when the aliens attack the outpost
from both approaches.

The film takes place on retail HUMAN07. The outpost uses the original
building positions. Eli begins with only his own sight. The film adds the
post and nearby allies to his field of view as he reaches them. The regular
Dark Colony fog pass runs on every frame, drawing over terrain and actors
before the dialogue bubbles. The bubbles use English text and a tail above
the speaker’s head.

`revised.inc` contains the new blocking and combat orders. Every combatant
is placed at the beginning, and attacks, casualties, and arrivals play
out in the engine. `revised-dialogue.tsv` has the English lines and their
timing. `voices.tsv` selects the LibriTTS speaker and pace for each role.

## Rebuild

Use the [macOS capture prerequisites and voice model](../right-side-clear/README.md#rebuild-on-macos)
for Right Side Clear. The two films share the native framebuffer capture,
Core Text glyph rasterization and Piper speech preparation. This film
renders its own 854×480 frame at 30 fps.

```sh
cinematics/eli-ward/render.sh check
mkdir -p build/videos
PIPER_MODEL="$PWD/build/voices/en_US-libritts-high.onnx" \
  cinematics/eli-ward/render.sh render 'build/videos/Dark Colony - Two Seats - Revised.mp4'
```

The check runs the entire timeline and saves proof frames under
`build/eli-ward/`. It checks that the scout and tower fall, that each
speaker is revealed when their cue begins, and that both escorts reach
the transport. The last shot shows the infantry escorting the transporter
on foot. Use `OPEN_RTS_FILM_VOICES` to supply prepared takes as `001.pcm`
through `010.pcm` in signed 16-bit little-endian mono at 22,050 Hz.

The review master uses [Kokoro ONNX](https://github.com/thewh1teagle/kokoro-onnx)
0.6.0 with the English v1.0 int8 model. Eli uses `am_michael`, the sergeant
`am_onyx` and Beck `am_fenrir`. The ten takes use speeds `0.92, 1.14, 1.00,
1.02, 1.06, 1.13, 1.10, 1.16, 0.90, 0.86` in order. The audio gives Beck’s
seventh cue two stressed commands and Eli’s last cue a hesitation. Mix
prepared takes at −19 LUFS with a −2 dB true-peak ceiling.

## Revised cut and combat proof

The [revised script](revision.md) describes the short cut. The original
timeline remains available as a 25-second combat proof with native effects
and no TTS. Its preview stops before the original retreat staging.

```sh
cinematics/eli-ward/render.sh combat-preview 'build/videos/Two Seats - combat test.mp4'
```
