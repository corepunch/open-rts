# StarCraft headless traces

Run from the repository root with the installed classic data in
`data/STARCRAFT`. The [trace runner](../tests/starcraft/test_trace.c) and
[streaming comparator](../tests/trace.h) are test code. They add no gameplay
logging, callbacks or per-frame allocations to the shipping binaries.

```sh
make -j4 test-sc-traces test-sc-spells
```

The first target checks the format and compares three short captures with
[the checked-in reference](../tests/starcraft/traces/openbw.tsv). It repeats
the simulation from a clean level, saves during the Storm windup on frame 2,
reloads by stable actor ID and compares **every field** of the two runs,
including the consistency hashes. The second runs the spell cases before
state compilation or sprite initialization. The ordinary StarCraft suite
also runs these cases with compiled states.

To keep a capture and compare it with another run, choose a new output
path. Recording refuses to overwrite a file. Comparison alone requires
neither game data nor an SDL device.

```sh
trace=build/bin/tests/starcraft/test_trace
"$trace" --record build/starcraft-run.tsv
"$trace" --compare tests/starcraft/traces/openbw.tsv build/starcraft-run.tsv
```

A mismatch reports the first affected case, native frame, engine tick,
field and two values. Keep a failing capture separate from the reference.
Verify the input, reference revision, unit conversion and first different
event before changing a fixture.

## Timing

The simulation frame at engine tick `t` is `floor(24 * t / 30)`. A script
starts immediately on frame zero. An isolated start just after tick 0
resumes a one-frame wait on tick 2. A start just after tick 1 resumes
on the same tick 2. The phase repeats every five ticks. During a real
world tick a newly linked thinker may also receive its first visit before
the world increments `leveltime`. Preserve the firing-tick visit explicitly
when testing a projectile in isolation.

Compiled IScript states count native frames in `core.tics`. The interpreter
stores the remaining skipped frames in `script.wait`, so a wait of four
starts at three. A cursor that also owns a visual parks its ordinary
countdown at -1 until it hands the picture back. Authored engine states
keep their engine-tick durations. Rendering consumes simulation state.

## Reference inputs

The measurements come from [OpenBW revision 4b046d5f](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h)
using classic assets. See the [original harness setup](SC_PROJECTILE_VISUALS.md#headless-comparison-with-openbw)
and [spell event table](SC_AUDIO_FINDINGS.md#spell-cast-events-2026-12-29).
The TSV combines those observations with operand values from
`native/scripts/iscript.bin` and the tick mapping above. These assertions describe the open-source
simulation. The port loads
Terran 01, clears the world, seeds the LCG with 42 for each case and
uses (736, 800) pixels as its origin.

| Case | Setup | Expected events |
|---|---|---|
| 1 | Isolated Zergling UnBurrow, script 31, animation 26 | One source-3 draw of 14544 on entry. The `waitrand 1 5` at byte 18591 yields four frames. Poses 255, 238, 221 and 204 precede signal 4 on frame 8. |
| 2 | High Templar facing east, Storm on a Battlecruiser 96 pixels away | Script 158 starts at byte 11439. Sound 620 and release occur on frame 4. The first pulse deals 16 HP on frame 11. This isolated cast includes the engine ticks with no new native frame. |
| 3 | Vulture facing east, Marine 128 pixels away | Grenade script 242 starts at relative X 20. The [measured path](SC_PROJECTILE_VISUALS.md#headless-comparison-with-openbw) reaches X 128 on frame 9. The classic weapon deals 20 HP. |

## Format

Version 1 uses LF-terminated TSV. The first line contains
`open-rts-trace`, `1` and nonempty source information. The second names
the columns. Rows are ordered signed decimal integers. Only an expected
file can use a single dash for an unobserved field after the first three
columns. The comparator rejects malformed, missing and extra rows.

- `case_id`, `frame` and `tick` identify the scenario and sample time.
- `script`, `pc` and `wait` identify the selected script, byte offset and
  remaining skipped frames. An inactive cursor can have a zero PC.
- `rng_source` and `rng_value` record the interpreter's call site and
  15-bit result in case 1. Gameplay cases leave unrelated draws unobserved.
- `animation`, `pose`, `x` and `y` describe the animation number, image
  frame and position in pixels relative to the origin.
- `sound` records a script sound row, independent of mixer playback.
  `damage` is HP lost since the previous sample. `order` is the signal
  mask in case 1 and the actor's current order in gameplay cases.
- `hash` is the port's `G_Consistency()`. Compare it between port runs.

These cases have at most one observed event of each kind per sample.
For multiple same-frame events, write records in dispatch order with the
same time columns. Never overwrite an earlier event when extending a case.

## Adding a test

Use [sc_fixture.h](../tests/starcraft/sc_fixture.h) for seeded reset, actor
ownership, visibility, stepping, native-frame deadlines and save checks.
Set the seed immediately before the action whose draws matter.
Use `sc_fixture_load_states` for script-driven gameplay. It reads GRP frame
counts without decoding pixels. The [projectile test](../tests/starcraft/test_projectiles.c)
compares those states with the graphical loader before checking image data.
Test the tick just before the event, the event tick and the next tick.
For timing changes cover starts 0 through 4 and a save across the event.
