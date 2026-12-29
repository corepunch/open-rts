# StarCraft audio follow-up

## Rejected interpretation: SoundPriority is not bark priority

`arr/sfxdata.dat` stores 9-byte rows in column-major order. The local PyMS
format definition at `reference/PyMS/PyMS/FileFormats/DAT/SoundsDAT.py` lists
`sound_file`, `priority`, `flags`, `portrait_length_adjust`, and
`minimum_volume`; priority is the second column and flags the third. PyMS's
`reference/PyMS/PyMS/Data/Hints.txt:482` describes SoundPriority specifically
as allowing a higher-priority sound to override a lower-priority sound already
playing when StarCraft lacks free sound channels. PyMS defines the separate
`never_preempt` flag as bit 5 in the flags column.

An initial change incorrectly copied this value into `sfxinfo_t.priority`.
That field is used by shared `sound/s_sound.c::S_Bark` to pick the lowest
numeric bark priority, a distinct Dark Colony rule. That change and its test
were removed. SoundPriority now goes to its own field,
`sfxinfo_t.pool_priority`.

Confirmed from PyMS: a sound with a numerically higher SoundPriority replaces
a lower one. PyMS does not say which of several lower channels is replaced,
how ties resolve, or what a full set of never-preempt sounds does. The
[retail allocator trace](SC_EXE_FINDINGS.md#sound-channel-allocation)
settles the slot order. Eight logical StarCraft channels share the engine's
32 mixer channels with unpooled audio.

## Mute Unit Speech trigger actions

PyMS defines `Sound.Flag.unit_speech` as bit 1 (`0x02`) in the flags column of
`sfxdata.dat` (`reference/PyMS/PyMS/FileFormats/DAT/SoundsDAT.py:14-20`). Its
hint at `reference/PyMS/PyMS/Data/Hints.txt:490` explicitly says sounds carrying
this property are suppressed by the Mute Unit Speech trigger action. The
StarCraft loader now retains this bit per native SFX row. TRIG action 30 sets
and action 31 clears a mission-owned, local presentation flag, gated to the
trigger's current player matching `consoleplayer`; `sc_actor_sound` suppresses
flagged rows. For synthetic ranged SFX groups it builds/reuses a group of the
unflagged members. This is an engine approximation: it filters before the
random group member is selected, so a mixed group's probabilities differ from
selecting first and then suppressing a flagged sample. PyMS documents the
flag's suppression effect but does not establish when retail applies it
relative to group selection. Actor responses, barks, and other sounds routed
through the actor callback follow the native row metadata, while unflagged
callbacks remain audible.

The trigger's WAV actions 7/8 use `sc_brief_voice` and a dedicated briefing
sound slot, outside the SFX-row callback, so mute does not suppress scenario
audio. Ordinary UI/placement sounds also use their own direct sound calls and
remain unaffected. This local flag persists in engine save data. At the time
this audio finding was recorded, the save layout was 15; that version number
is historical. Later StarCraft state advanced the current save layout to 17;
see [SC_CONSTRUCTION_FINDINGS.md](SC_CONSTRUCTION_FINDINGS.md). The mute flag
is intentionally excluded from the consistency hash, and
resync keeps the receiving peer's value instead of importing the sender's
local presentation setting.

Evidence confirms the per-row flag and that Mute Unit Speech suppresses such
rows. Native mixed-group selection order remains unknown; no retail trace has
verified whether the flag is checked before or after random member selection.
The repository does not model the separate Unit Speech, Unit
Acknowledgements, or Building Sounds user preferences mentioned by the same
PyMS hint, nor does it reproduce retail portrait-length adjustment. Trigger
ownership/local-player presentation is the implementation boundary; this is
not a claim that every retail audio preference has been reproduced.

Focused regression coverage is in `tests/starcraft/test_sounds.c` (TRIG 30/31,
grouped Marine SELECT/ACK playback, unflagged SCV attack group playback, a
synthetic mixed group, a nonlocal trigger owner, ordinary placement sound, and
WAV actions while muted)
and `tests/starcraft/test_save.c` (ordinary save/load, peer-local resync, hash
exclusion, and save-layout version).

## Script-timed sounds (implemented)

The IScript runtime in `games/starcraft/p_iscript.c` (see
[SC_PROJECTILE_VISUALS.md](SC_PROJECTILE_VISUALS.md)) now plays sounds from the
script frame that carries them, with OpenBW's `playsnd`, `playsndrand` and
`playsndbtwn` semantics: a fixed row, `ids[r % n]` from `lcg_rand` source 4,
or `a + r % (b - a + 1)` from source 5. The draws come from `sc_random`, the
synchronized LCG OpenBW uses for them, and are made whether or not the sound
is audible. Wired animations: missile Death (impact) and bounce
(`SpecialState1`), Burrow, UnBurrow, Lift Off and Landing. Rows 471/472 are the
Terran lift-off (frame 0) and landing (frames 15 to 25) sounds, 354 a Spider
Mine's burrow, 91 or 92 a Glave Wurm's bounce, 93 its final impact, and 72, 79, 9, 66,
614 and others the impact sounds of the other bullets. Sound rows named by
these scripts are loaded with the bank (`mark_rows` in `sounds.c`). A script
sound honors Mute Unit Speech per chosen row (choose, then suppress) and the
fog rule of `S_ActorSound`, and goes through `sc_script_play` so tests can
observe it. Death still uses the first sound at the death event.

## Psionic Storm cast event (2026-12-29)

**Installed data.** The units.dat, flingy.dat, sprites.dat and images.dat
rows lead to two CastSpell entries in scripts/iscript.bin. The order
starts animation 7 and runs frame 0 immediately. High Templar and
Tassadar (engine types 68 and 80) use script 158 at 0x2caf. Its
`castspell` opcode 0x27 runs on frame 4. Infested Kerrigan (type 52)
uses script 20 at 0x455b and reaches it on frame 7. Weapon 84 follows
flingy 157 to sprite 339, image 525 and script 236. Its Init starts
with sound row 620 on frame 0.

**Engine.** The level loader and renderer resolve the same unit scripts.
The existing cursor advances at 24 Hz. A pending order pays once on
entry, starts its cooldown and emits the Storm and its sound at the
field location on 0x27. The first run with Tassadar acquired an enemy
and played attack sound 101 before the spell. A pending cast now blocks
normal targeting through release. [IScript checks](../tests/starcraft/test_iscript.c)
verify all three casters, the 75-energy cost, no early hit or sound,
interruption, restart, failed legality checks and a frame-2 save with
the same release and hash after reload. [Unloading](../tests/starcraft/test_transport.c)
holds the order without paying until the passenger cooldown ends. The
four script frames start then.

**Limits.** The dispatch follows pinned OpenBW `order_Spell` and
`opc_castspell`. The assets establish the release opcode and sound.
Exact damage onset and the order relative to other units still need a
live comparison. Other spell paths retain their existing timing.

## Unit attack and death sound timing (2026-12-28)

An unconditional fixed `playsnd` before the first wait now plays on entry
to the attack animation when its first state has no strike or random wait.
The asset compiler records the ground and air rows separately. Playback
uses the script sound path, including its fog and speech checks. The
ordinary strike event suppresses that row during the attack chain. Direct
attacks outside the chain retain their sound. No extra clock is required.

The installed Drone ground attack plays row 64 at frame 0, waits one
frame and uses `attackwith` at frame 1. Mutalisk ground and air attacks do
the same with row 113. `test_iscript` compares these script events with
the game, checks that the strike does not repeat the sound and reloads a
Drone between the two frames.

The optional inventory counts mapped unit-animation pairs in the supplied
`iscript.bin`. It runs frames 0 through 255 with random draws fixed to zero,
takes the idle path at `ignorerest`, declines target and flight branches
and stops on `sigorder`. A delayed sound is any sound after frame 0.
The final column counts entries with both a sound and a strike where their
first frames differ. It measures the script, independent of port playback.

| Animation | Mapped | Audible | Delayed | Multiple sounds | First sound and strike differ |
| --- | ---: | ---: | ---: | ---: | ---: |
| Death | 227 | 180 | 0 | 0 | — |
| Ground Attack Init | 109 | 38 | 23 | 4 | 18 |
| Air Attack Init | 78 | 16 | 11 | 0 | 4 |

The installed `scripts/iscript.bin` for the Ultralisk (script 29, Ground
Attack Init) places `playsndrand` rows 891–893 after `wait 1`, then
`attackmelee` rows 894–895 after two more waits of two frames each.
The interpreter records sounds at frames 1 and 5. At 30 Hz, rounding
each wait separately delayed the second cue and hit until tick 7.
Compiled attacks now carry the fractional tick across consecutive fixed
waits, placing the cues at ticks 1 and 6. A random wait starts a new
rounding interval. This is a compile-time conversion with no extra
per-unit timer.

For the Zealot, the windup selects row 662 or 663 at frame 1, then each
melee opcode plays row 664 at frames 4 and 6. These map to ticks 1, 5
and 8. Previously they played at ticks 1, 4 and 6.

OpenBW `bwgame.h` at revision `4b046d5f65302b10cb0a745f0fecd37ec85b20a8`,
lines 14707–14714 and 14883–14886, applies melee damage before selecting
the sound with random source 4. Compiled states now retain the opcode
offset and the original action. They use the interpreter's row selection
and suppress duplicate weapon sounds only for the matching target class.
`delayed_attack_sound` in `tests/starcraft/test_iscript.c` checks the two
Ultralisk draws in the interpreter, saves the compiled attack between cues,
checks the restored hash and impact, and verifies all three Zealot cues.

The four ground sequences with multiple sounds are Ultralisk and
Torrasque (script 29) and Zealot and Fenix (script 163). The inventory
counts repeated sounds in the same frame separately. None of the unit
or projectile paths sampled above played two sounds on the same frame.
The compiled path can retain one ordinary cue and one melee cue per wait.
The [melee dispatch](SC_EXE_FINDINGS.md#melee-hits-within-one-attack)
applies a hit before each of the Zealot and Fenix impact sounds. Separate
air animations, conditional branches and live retail playback still need
comparison.

Reproduce the inventory and the attack checks with the installed data.

```sh
make -sj3 build/bin/tests/starcraft/test_iscript
export SDL_VIDEODRIVER=dummy
build/bin/tests/starcraft/test_iscript --audio-inventory
build/bin/tests/starcraft/test_iscript
```

## Projectile sound inventory and bounce playback

For #101, the same `test_iscript --audio-inventory` command now also
walks the animations for weapons with compiled projectile states.
This counts weapon rows, including those sharing a script. Only bounce
weapons use SpecialState1. The deterministic path uses the 256-frame
bound and branch choices above.

| Projectile animation | Mapped | Audible | Delayed | Multiple sounds |
|---|---:|---:|---:|---:|
| Init | 37 | 33 | 0 | 0 |
| Ground Attack Init (flight) | 37 | 0 | 0 | 0 |
| Death | 37 | 16 | 0 | 0 |
| SpecialState1 (bounce) | 2 | 2 | 0 | 0 |

All sampled flight paths were silent. Weapon rows 48 and 49 both
use script 264. At frame zero of SpecialState1, draws 0 and 1 choose
rows 91 and 92. Death selects 93 on its first frame. The previous
interpreter test intercepted these calls before audio playback. In the
running sound bank, rows 91 and 92 had null data and empty names.
Only 93 had a sample. The loader walked Death and skipped SpecialState1.

The bank now walks SpecialState1 for bounce weapons. The same run
loaded `Bullet\ZQuHit00.wav`, `Bullet\ZQuHit01.wav` and
`Bullet\ZQuHit02.wav` in row order. The bank grew from 806 to 808
samples with 110 groups in both runs. [Sound bank checks](../tests/starcraft/test_sounds.c)
verify data and filenames. [Interpreter checks](../tests/starcraft/test_iscript.c)
exercise both choices and compare bounce and final hit ticks.
`make test-starcraft` passed all 39 tests with dummy video, dummy audio
and loopback access. `build/bin/starcraft --check` passed Terran01.
Retail playback and trajectories still need independent comparison.

## Channel priority and never_preempt

- `sfxdata.dat` has 968 rows here: SoundPriority (the second column) is 0 for
  12 rows, 1 for 825, 2 for 130 and 3 for one; `never_preempt` (flag bit 5,
  PyMS `Sound.Flag.never_preempt`) is set on 753 rows, `unit_speech` on 697,
  `one_at_a_time` on 27 (counted from the installed file).
- An earlier note here said OpenBW has no policy. That was wrong: the game
  core's `state_functions::play_sound` is an empty hook, but OpenBW's UI
  overrides it. Pinned `ui/ui.h` (`4b046d5f`, `play_sound` and
  `get_sound_channel`) runs sfxdata sounds on 8 channels:
  1. A `one_at_a_time` (0x10) sound is dropped while the same row plays.
     Otherwise a `unit_speech` (0x02) sound with a source unit is dropped
     while a speech sound from a unit of the same type plays.
  2. A free channel is taken if there is one.
  3. Otherwise the victim is the first channel, in channel order, with the
     lowest priority strictly below the new sound's. A playing
     `never_preempt` (0x20) sound is never a victim; the new sound's own
     flag does not matter. Equal priority never preempts.
  4. With no victim the new sound is dropped.
- Implemented as an opt-in pool in the shared sound layer (`sound/s_sound.c`
  `make_room`; `sfxinfo_t.pooled`, `pool_priority`, `never_preempt`,
  `speech`; `soundinfo_t.pool_channels`). StarCraft pools every sfxdata row
  on 8 channels. The briefing and trigger WAVs, the glue click and music are
  added outside the pool, so they stay independent, and so does the speech
  mute. `sfxinfo_t.priority` (Dark Colony's bark priority, lower wins) is
  untouched. Other games pool nothing. `tests/shared/test_sound.c::test_pool`
  covers the free channel, the first lowest victim, equal priority,
  `never_preempt`, same-type speech, and unpooled sounds not counting.
- Not adopted from OpenBW's UI: its 80 ms wall-clock repeat throttle per row
  and its `min_volume`/screen-distance volume, which this engine's own
  attenuation replaces.
- **Retail correction.** The previous mixer picked the first free channel.
  The executable keeps the **last** free slot as it scans and evicts the
  first eligible slot at the minimum priority when all eight are occupied.
  A two-slot test that starts A then B must evict B on a higher-priority
  arrival. The old code evicted A. Each playing sound now keeps a logical
  slot independent of its mixer handle. This also handles holes created by
  stopping a sound and reusing its mixer channel for unpooled audio.
- On the installed bank `test_sounds` filled all eight with row 2, rejected
  another row 2, and admitted row 4 in place of the eighth sound. The
  Terran01 trigger WAV continued to play. Eight copies of protected row
  24 blocked row 4. The capture mixer holds playback still during these
  assertions. The ordinary driver still exercises trigger mute and unmute.

## Installed race music filenames

Confirmed in the local retail installation under
`data/STARCRAFT/install/music/`: the race tracks are `terran1.wav` through
`terran3.wav`, `zerg1.wav` through `zerg3.wav`, and `protoss1.wav` through
`protoss3.wav`. The Stargus MPQ list also records unpadded names. A lookup
that only tries zero-padded numbers leaves this installation without race
music. The engine's sequential picker accepts both forms and retains
`title.wav` for the menu. The retail playback order remains unknown.
To reproduce, list that directory and run `test_sounds` with
`SDL_VIDEODRIVER=dummy`.

## Remaining gaps outside this package

Several broader audio omissions remain documented in
`docs/SC_EXE_FINDINGS.md` and require additional source work:

- Spells, conditional attack sounds and multiple ordinary sounds between
  consecutive waits still need broader script integration.
  Death uses the first sound at the death event.
- Arbitrary scripts' idle loops are not played, so their random draws are not
  made (retail draws them).
- Sfxdata minimum-volume behavior, positional falloff, music sequence fidelity,
  and exact retail option semantics remain outside this investigation.

Stargus references used for the gap review include
`reference/stargus/doc/iscript.txt` (for example, Siege Tank scripts reference
sound rows 317–319 and Terran lift/land scripts rows 471–472) and
`reference/stargus/scripts/sound.lua` (race playlists and button/placement
sound definitions). These provide implementation leads only; they do not
prove retail timing or complete behavior.
