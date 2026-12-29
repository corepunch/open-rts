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
observe it. Unit deaths use the [compiled cue list](#unit-attack-and-death-sound-timing-2026-12-28).

## Spell cast events (2026-12-29)

The [headless OpenBW comparison](SC_PROJECTILE_VISUALS.md#headless-comparison-with-openbw)
used the twelve weapon-backed spell orders in the installed data. Frame 0
starts CastSpell (animation 7). The caster faces east with a target or
ordered point 96 pixels away. Consume uses a friendly Zergling and the
port places it 32 pixels away to meet the range check. The release column
marks [`castspell` (0x27)](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L14949-L14955).
The effect column marks [`bullet_hit`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L14131-L14186)
or Storm's first damage. All frames are at 24 Hz.

| Spell | Release | Effect | Sound rows and frames |
|---|---:|---:|---|
| Lockdown | 1 | 12 | 240 and 80 at 1, 9 at 12 |
| Stasis Field | 1 | 6 | 548 at 1 |
| Yamato Gun | 44 | 46 | 178 at 0, 179 at 44 |
| EMP | 3 | 14 | 7 at 14 |
| Irradiate | 3 | 8 | 351 at 8 |
| Parasite | 3 | 11 | 921 at 11 |
| Spawn Broodlings | 3 | 11 | No spell cue |
| Ensnare | 3 | 11 | 924 at 11 |
| Dark Swarm | 4 | 9 | 922 at 9 |
| Plague | 4 | 12 | 816 at 4 |
| Consume | 4 | 36 | 813 at 4 |
| Psionic Storm | 4 or 7 | 11 or 14 | 620 at release |

The Battlecruiser's child image 543 runs the charge on Init script 314.
The Ghost's cast and missile each supply a distinct launch cue. Plague
and Consume play their sounds when Death starts. Their damage opcodes
follow 8 and 32 frames later. The pending projectile retains its own
target and point so the caster can take another order.

High Templar and Tassadar use script 158 at `0x2caf` and release Storm
on frame 4. Infested Kerrigan uses script 20 at `0x455b` and releases it
on frame 7. Weapon 84 reaches image 525 and script 236 via flingy 157
and sprite 339. Init plays row 620 at the caster before the area moves
to the ordered point. Its four-frame Init precedes the
[60-frame lifetime](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L14331-L14338).
The first hit follows the cue by seven frames. The eight-frame status
update clears each victim's hit guard, so one pulse can be skipped.

In a full `next_frame` run, the order and first sprite update both ran
on frame 0. The High Templar cue consequently fell on frame 3. A
Battlecruiser lost 16 HP on frames 10, 17, 24, 31, 45, 52, 59 and 66,
taking it from 500 to 372 HP. The [unit tests](../tests/starcraft/test_units.c)
also check overlapping fields and the final pulse.

The [IScript tests](../tests/starcraft/test_iscript.c) check the release
and effect separately, including interruption, legality, removed targets,
a saved Storm windup and an EMP saved before impact. Reload produces the
same cues and simulation hashes. [Unloading](../tests/starcraft/test_transport.c)
holds the order until the passenger cooldown ends.

## Unit attack and death sound timing (2026-12-28)

An unconditional fixed `playsnd` before the first wait plays on entry
to the attack animation, including when that state also strikes or waits
for a random duration.
The asset compiler records the ground and air rows separately. Playback
uses the script sound path, including its fog and speech checks. The
ordinary strike event suppresses that row during the attack chain. Direct
attacks outside the chain retain their sound. No extra clock is required.

The installed Drone ground attack plays row 64 at frame 0, waits one
frame and uses `attackwith` at frame 1. Mutalisk ground and air attacks do
the same with row 113. `test_iscript` compares these script events with
the game, checks that the strike does not repeat the sound and reloads a
Drone between the two frames.

The compiler stores sound offsets for each attack or Death wait in a
shared list. The state action plays the ordinary cues in script order,
selects random rows at that frame and rolls the wait once. When a compiled
Death owns the cue, `SE_DEATH` skips the duplicate on the dying actor.
Direct lookups and deaths without a compiled cue keep the bank fallback.
`test_iscript` checks a Marine's single cue on the kill tick and a Scourge's
row 778 on an air target only.

The installed data had no delayed Death cues. A temporary compiler probe
fed two ordinary cues into one frame, a wait, a third cue, another wait
and a fourth cue followed immediately by `end`. The three state entries
emitted two, one and one cues in order. Separate probes played a no-wait
Death cue on entry and five ordinary cues before a single wait.

The optional inventory's reachable-opcode audit found 37 unit attack or Death
sequences containing both conditional control flow and sound opcodes. Running
each with the condition outcomes forced false and true, and `randcondjmp`
source 7 forced to 0 and 255, changed no sound rows or frames. This
compares script paths independently of target geometry. Of 52 units
with different ground and air entry offsets, two had audible scripts.
The Goliath and Alan Schezar turret images (unit IDs 4 and 18) both
played row 70 on the ground path and stayed silent on the air path.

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
The interpreter records sounds at frames 1 and 5. The old compiler
rounded those waits to ticks 1 and 6 regardless of the starting phase.
The [simulation clock](SC_TRACES.md#timing) now advances both compiled
and interpreted waits on native frame boundaries. Starting just after
tick 0, the cues fall on ticks 2 and 7.

For the Zealot, the windup selects row 662 or 663 at frame 1, then each
melee opcode plays row 664 at frames 4 and 6. From the same start these
map to ticks 2, 5 and 8. The test also starts on each of the other four
phases and reloads between impacts.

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
The [melee dispatch](SC_EXE_FINDINGS.md#melee-hits-within-one-attack)
applies a hit before each of the Zealot and Fenix impact sounds.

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
| Init | 43 | 35 | 0 | 0 |
| Ground Attack Init (flight) | 43 | 0 | 0 | 0 |
| Death | 43 | 17 | 0 | 0 |
| SpecialState1 (bounce) | 2 | 2 | 0 | 0 |

All sampled flight paths were silent. Weapon rows 48 and 49 both
use script 264. At frame zero of SpecialState1, draws 0 and 1 choose
rows 91 and 92. Death selects 93 on its first frame. The previous
interpreter test intercepted these calls before audio playback. In the
running sound bank, rows 91 and 92 had null data and empty names.
Only 93 had a sample. The loader walked Death and skipped SpecialState1.

The bank now walks SpecialState1 for bounce weapons. The same run
loaded `Bullet\ZQuHit00.wav`, `Bullet\ZQuHit01.wav` and
`Bullet\ZQuHit02.wav` in row order. Including spell impacts and the
[flame overlay](SC_PROJECTILE_VISUALS.md#flame-thrower-behavior-5-test_flames),
the current bank loads 819 samples and 110 groups. [Sound bank checks](../tests/starcraft/test_sounds.c)
verify data and filenames. [Interpreter checks](../tests/starcraft/test_iscript.c)
exercise both choices and compare bounce and final hit ticks.
`make test-starcraft` passed all 44 tests with dummy video, dummy audio
and loopback access. `build/bin/starcraft --check` passed Terran01.
The [OpenBW comparison](SC_PROJECTILE_VISUALS.md#headless-comparison-with-openbw)
records the projectile paths, cue frames and image lifetimes.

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

### OpenBW channel comparison

The [pinned channel picker](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/ui/ui.h#L612-L632)
ran with eight logical slots and a controlled mixer busy flag for each
slot. Eight priority-1 starts took slots 7 through 0. Another priority-1
start failed. A priority-2 start selected slot 0, or slot 1 when slot 0
was protected. Giving slot 4 priority 0 made it the victim. Protecting
every slot rejected priority 3. When playback ended in slots 1 and 5,
the next start took slot 5. This agrees with the installed bank and the
[shared channel tests](../tests/shared/test_sound.c). The
[StarCraft tests](../tests/starcraft/test_sounds.c) separately check the
trigger WAV and the local speech mute while the pool is in use.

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

- The [idle and walking audit](SC_PROJECTILE_VISUALS.md#idle-and-walking-after-sigorder)
  records which random draws depend on overlays outside the unit's own script.
- Sfxdata minimum-volume behavior, positional falloff, music sequence fidelity,
  and exact retail option semantics remain outside this investigation.

Stargus references used for the gap review include
`reference/stargus/doc/iscript.txt` (for example, Siege Tank scripts reference
sound rows 317–319 and Terran lift/land scripts rows 471–472) and
`reference/stargus/scripts/sound.lua` (race playlists and button/placement
sound definitions). These provide implementation leads only; they do not
prove retail timing or complete behavior.
