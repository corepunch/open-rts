# Dark Colony — The Council Wars audio

The combined installation keeps the original `SOUND/` bank and the expansion
overlay in `EXP/SOUND/`. The first level selected by `DC_CouncilMap` loads a
second set of groups. It uses expansion WAVs when present and shares the
remaining 187 samples with the original bank. Starting a standard map selects
the original groups again. UI sound IDs stay fixed.

## Briefing cues

The original briefing routine selects H and G mission audio at
[`0x402fb1` and `0x402fc1`](DC_EXE_FINDINGS.md#main-menu-screens-and-campaign-start-2026-09-14).
The expansion's
`HXSCENE.TXT` and `GXSCENE.TXT` list eight missions each. The corresponding
`EXP/MISSION/H1.WAV` through `H8.WAV` and `G1.WAV` through `G8.WAV` are all
44,100 Hz stereo 16-bit PCM. The expansion uses the same side and one-based
scene convention inferred from these files. Each campaign plays the matching briefing cue from its own bank. One mixer slot is reused and unloaded on exit.
Missing or undecodable files leave the briefing usable.

## Evidence from the supplied data

- After normalizing path separators and leading `.\`, `SOUND2.DAT` changes the
  filenames for objects 19, 20, 23, 25, 26, 57–60, 169, 180 and 181. Object 61
  uses `WATER.WAV` in both editions, but the samples differ. Their SHA-256
  prefixes are `cb9c516aa5e9d069` (base) and `9c67e702439f1f32` (expansion).
- `SLIST.DAT` assigns `DEA` sound object 80 to native IDs 106–117 and reduces `GUN`
  group 48 from objects 169 and 170 to 169. Neither table assigns a sound
  object to `GEASE.WAV` or `TURKEY.WAV`.
- The 16 campaign SCN headers select JUBJUB, ALTA or AREA52. Their expansion
  AMB files match byte for byte. Daytime water (block 3) uses objects
  20, 23, 61, 61. The night row uses 19, 170, 60, 61, 61, 61.

## Verification

Run `make test-dark-colony` with the combined files in `data/DCOLONY` for the
base sound checks. A temporary `S_InitCapture` probe alternated every AERO
and COUN mission with HUMAN01 in one session, checked the group members and
compared the first 32,768 stereo frames from each replacement. All 13 differed
from their originals, all base samples matched again on return, and switching
levels did not grow the sound table. The probe repeated a switch after
shutdown and reinitialization. A second probe visited all 16 briefings,
checked one successful playback per entry and verified release on Back or
To Battle. The earlier probe predates base campaign narration.
Retail loudspeaker timing remains unmeasured.

## Mixed-mode CD and expansion weapons

The English NRG contains four audio tracks after its data track. The
importer uses DAOX index 1 through the track end, excluding pregaps.
It emits stereo PCM16 at 44100 Hz in `MUSIC/TRACK02.WAV` through
`MUSIC/TRACK05.WAV`. The engine streams a bounded block, averages adjacent
frames per channel and queues 22050 Hz through the existing music mixer.
An absent CD soundtrack leaves effects and speech available. A level
change closes the source and clears the music queue.

The additional GAMESTAT rows use sparse weapon IDs. VATO and URUR fire
47, selecting SLIST GUN 36 and sound object 94. SNAK uses 48, selecting
GUN 48 and expansion object 169, COBRA.WAV. SCID weapon 55 selects group
15. Run `tests/dark-colony/test_sounds` with a combined installation to
check the two sample paths and the optional CD queue.

For the AVI timing probe and its host limitations, see
[edition comparison](DC_EXE_FINDINGS.md#edition-comparison-and-reproduction-2026-12-19).
