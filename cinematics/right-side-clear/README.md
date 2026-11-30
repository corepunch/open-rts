# Right Side Clear

This is the six-minute Dark Colony film with the Solaris site and crashed
Taar saucer. The cut has English speech and captions, with no opening title
card. It loads the original HUMAN07 scenario and directs the cast already
on the map. `stage.inc` holds the choreography and continuity checks,
`film.inc` holds the shots and screen treatment, and `artifact-props.inc`
stages the wreck and Solaris. [`dialogue.tsv`](dialogue.tsv) gives the start
time and display duration in seconds, speaker key, and caption for each line.

## Story beats

| Time | Scene |
| --- | --- |
| 0:00 | Mara and Ivo set out to check the bend as two transports head for the loading yard. The patrol passes the Solaris site. |
| 0:55 | The checkpoint gives the same all-clear twice. The patrol finds a smoking saucer, then loses the antenna and takes fire. |
| 1:50 | Under cover, they realize the wreck relayed a recorded all-clear and the convoy is heading into the ambush. |
| 2:30 | At the loading yard, the patrol frees the driver from the disabled lead truck and sends him out in the second truck. |
| 3:45 | They escort the truck through the gate and hold fire until it is clear of the turret’s line. More lights appear in the ravine. |
| 5:30 | The medic treats Ivo. The checkpoint’s recorded voice returns once more. |

## Rebuild on macOS

Use Xcode Command Line Tools, Make, Git, `pkg-config`, and SDL2. Keep the
history containing engine commit `9d857148778e75c014e265ab72d3957c67934f22`
available in the clone. The script extracts and patches that engine revision
in a fresh directory under `build/right-side-clear/`. This preserves the
film's simulation and leaves the current engine sources alone.

Supply retail Dark Colony files in `data/DCOLONY` or set `DARK_COLONY_DATA`.
The [HUMAN07 notes](../../docs/DC_EXE_FINDINGS.md#human07-solaris-sites-and-saucer-sprite-evidence-2026-11-30)
identify the native artifacts and their file fingerprints. From the repository
root, run the simulated cut and write the proof frames:

```sh
cinematics/right-side-clear/render.sh check
```

To render the MP4, use Piper 1.8.0 and FFmpeg with `libx264` and AAC support.
Download `en_US-libritts-high.onnx` and its `.onnx.json` from the
[LibriTTS high model directory](https://huggingface.co/rhasspy/piper-voices/tree/main/en/en_US/libritts/high).
Keep both files together. The render script verifies both SHA-256 hashes.
Set `PIPER_BIN` or `FFMPEG_BIN` if the corresponding executable is outside
`PATH`. The verification run used ONNX Runtime 1.32.0 and FFmpeg 7.1.

```sh
mkdir -p build/videos
PIPER_MODEL="$PWD/build/voices/en_US-libritts-high.onnx" \
  cinematics/right-side-clear/render.sh render 'build/videos/Right Side Clear.mp4'
```

The example assumes the model files went into `build/voices`. Generated
voices, logs, and proof frames live under `build/right-side-clear/`. Set
`RIGHT_SIDE_CLEAR_BUILD` to place that workspace elsewhere. The BGRA video
streams directly from the engine framebuffer. Engine audio and the voices
are mixed at 22,050 Hz stereo. The final MP4 is 1280×720 at 30 fps with H.264
and AAC. The original master used AVFoundation. This recipe uses FFmpeg, and
fresh Piper synthesis can vary slightly, so the rebuilt file can differ at
the byte level. The repository contains no model weights, rendered voices,
retail game files, or finished video.

## Voices

[`voices.tsv`](voices.tsv) maps each speaker to a LibriTTS voice ID, pace,
and local or radio treatment. `synthesize.sh` applies the original combat
pace adjustments and fits each spoken line within its caption duration. It
repeats the exact same synthesized radio clip at both checkpoints and uses
its final phrase in the closing scene. `voice.c` generates the repeating
cough and applies the radio filter and level normalization.

The production used [Piper](https://pypi.org/project/piper-tts/1.8.0/) and
the [LibriTTS dataset](https://www.openslr.org/60/) (CC BY 4.0).
