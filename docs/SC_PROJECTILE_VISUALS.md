# StarCraft projectile IScript visuals

## Headless comparison with OpenBW

For [#101](https://github.com/corepunch/open-rts/issues/101) the reference
was [OpenBW at 4b046d5f](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h).
These measurements used the installed classic files and an open-source
simulation. There was no Windows executable or screen capture.

The temporary harness loaded the Challenger scenario with initial
processing off. Its input adapter widened the classic DAT columns to the
expansion row counts, translated missing-weapon and missing-tech values,
and supplied the classic IScript directory at the offset expected by the
reader. The script programs and OpenBW simulation code were unchanged.
Only the five installed tilesets were loaded. The sound hook recorded
row, frame and position without a device.

For isolated shots, place the attacker at (736, 800), face east, set the
order target, seed the LCG with 42 and call `fire_weapon` at frame 0.
Advance [bullets and effects](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L12980-L13011)
once per frame. Read integer X relative to the attacker's center. The
Guardian and Vulture targets were 128 pixels away. The Mutalisk targets
were at 64, 96 and 128 pixels. The three Y offsets stayed zero.

| Attacker and target | X from launch through final hit | Hit frames |
|---|---|---|
| Guardian against Zealot | 0, 2, 7, 15, 26, 39, 54, 72, 93, 117, 128 | 10 |
| Vulture against Marine | 20, 22, 27, 35, 46, 59, 74, 92, 113, 128 | 9 |
| Mutalisk against three Marines | 5, 7, 12, 20, 31, 44, 59, 64, 84, 96, 122, 128 | 7, 9, 11 |

Image 441 appeared once at the grenade muzzle. Each Glaive movement
step left image 513 at the previous position. Bounces added image 512
at the hit point. The missile remained visible through the last wait.
The [impact comparison](#impact-timing-from-installed-images) covers
the lifetime of images that survive the missile.

### Range branches and random waits

The classic weapon audit walked Init, Death, Ground Attack Init and
SpecialState1/2 for each mapped nonzero script, then the Init programs
of images and sprites they create. Across 279 mapped entries and 17
distinct child images, none contained `waitrand`, `randcondjmp` or
`turnrand`. The only conditional was `trgtrangecondjmp` in the ten
weapon rows sharing laser script 243. Random sound selection still
consumes its own draw. These counts concern the installed data.

OpenBW's [target range test](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L15064-L15074)
measures to the clipped impact point. With a Marine 44 pixels east
of a Wraith that point was 40 pixels away. The laser skipped
`tmprmgraphicend` and image 535 stayed hidden through its last wait.
At 45 pixels the point was 41 pixels away and 535 was visible. Both
cases played row 74 on launch, then row 77 and image 447 on frame 1.
The Marine went from 40 to 32 HP in both runs.

### Lift, landing and burrow

For isolated building and unit animations, run `sprite_run_anim` at
frame 0 and advance `iscript_execute_sprite` on each subsequent frame.
The Command Center played 471 at lift frame 0 and signalled 16 at 15.
Landing played 472 at 18 and signalled 16 at 38. A Zergling signalled
4 at burrow frame 5 and unburrow frame 8 with seed 42. Neither animation
played a sound. Unburrow drew once from source 3 on entry.

## Evidence

The pinned local Stargus IScript listing (`reference/stargus/doc/iscript.txt`)
provides concrete projectile examples:

- Fragmentation Grenade, image 532 / IScript 242: its ground-attack path
  spawns sprite 310 (the `Fragmentationgrenadesmoke` image 441), and Death spawns image 440
  (`Fragmentationgrenadehit`) before `domissiledmg`.
- Wraith Burst Lasers, images 535/534 / IScript 243: Death spawns image 447
  (`LaserHit`) before `domissiledmg`.
- Mutalisk Glaive Wurm, image 511 / IScript 264: the ground-attack path
  spawns sprite 367 (image 513, `SpoTrail`) across its ten-frame loop.
  Death spawns sprite 365 (image 512, `SporeHit`) before `domissiledmg`.

The `domissiledmg` opcode is not copied from IScript: the current projectile
simulation applies damage at its own native-signaled impact point. IScript is
used here as the source for the visual chain and trail image. Stargus and the
asset script are references, not independent traces of `STARCRAFT.EXE`.

## Implementation

`games/starcraft/w_assets.c` now compiles missile Death animations and their
`imgol`/sprite overlays alongside the existing projectile image animation.
It also recognizes the Init prefix `tmprmgraphicstart`,
`trgtrangecondjmp`, `tmprmgraphicend` and caches the encoded threshold by
weapon/flingy. At launch the moving laser compares that threshold with the
integer OpenBW distance from its source to the target's clipped impact point;
the shot keeps its actor and state while `MF_RENDERABLE` is cleared inside
the threshold. The 40/41 pixel edge cases above cover both sides.
It also compiles the first native ground-attack `sprol` sprite into an effect
state. Sprite creation commands are counted while the script path is compiled:
single-command trails such as the grenade's smoke spawn once, while the Glaive
Wurm's repeated command spawns on successive 24 Hz projectile frames. Duplicate
weapons sharing a flingy reuse the same visual states.

The game spawns trail images as ordinary nonblocking projectile actors
whose IScript states expire through `S_NULL`. On impact the actor enters
its Death state and can display a
[child hit image](#impact-timing-from-installed-images) alongside it. The selected death and trail
state IDs and trail flags are saved and included in consistency checks.

Appear-at-target bullets start their compiled Death visuals on Death entry,
while the separate native cursor advances to `domissiledmg`. The Tentacle's
image 506 therefore shows its windup poses before frame 5 deals damage. The
visual state continues after the hit instead of restarting at pose 0; a save
at pose 2 restores both the cursor and image pose.

Intermediate Glaive Wurm hits now spawn the compiled Init state for image 512
(`SporeHit`) when a following bounce target is acquired. This is sourced from
`GlaveWurmSpecialState1`, which emits `sprol 365` before `domissiledmg` and
returns to its ground-attack script. The visual state is located in the
already compiled projectile Death chain, so no projectile save fields or save
layout changes are added for this visual.

The presentation regression loads the native assets and compiles IScript,
then checks grenade/laser impact images, the Glaive trail, repeated versus
one-shot trail behavior, projectile death-state lifetime, and the intermediate
Glaive hit image's renderability, initial frame and eventual thinker removal.
It also retains flight and save/reload checks.

Run:

```sh
make build/bin/tests/starcraft/test_projectiles
env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_projectiles
```

## Opcode inventory

`tests/starcraft/test_iscript_inventory.c` walks the real `iscript.bin` from
every image the game draws: the 228 unit rows, every weapon's bullet flingy,
and, transitively, each image, sprite, flingy or weapon a reachable script
spawns (`imgol` family, `sprol` family, `uflunstable`, `useweapon`,
`imgulnextid`). It follows `goto`, `call` and both arms of every conditional
jump from all animation entry points, and counts each reachable instruction
site once: 431 images, 6799 instruction sites, 56 distinct opcodes. The same
test asserts that no `wait` is zero and no `waitrand` has `hi < lo` (the cases
where OpenBW's arithmetic leaves its defined range). `--table` prints the
table below; "w_assets.c" is how the visual state compiler treats the opcode,
"p_iscript.c" what the runtime added by this work does.

StarCraft IScript: 431 images, 6799 instruction sites, 56 opcodes in use
| Opcode | Name | Uses | w_assets.c (visual states) | p_iscript.c (runtime) |
|---|---|---|---|---|
| 0x00 | playfram | 2264 | yes | reported, not acted on |
| 0x01 | playframtile | 2 | mis-handled: frame without the tileset offset | reported, not acted on |
| 0x03 | setvertpos | 28 | ignored | reported, not acted on |
| 0x05 | wait | 2389 | yes | executed (OpenBW timing) |
| 0x06 | waitrand | 77 | mis-handled: compiled as a wait of its minimum | executed (OpenBW timing) |
| 0x07 | goto | 529 | yes | executed (OpenBW timing) |
| 0x08 | imgol | 175 | partial: first image of a death or bullet script | reported, not acted on |
| 0x09 | imgul | 121 | ignored | reported, not acted on |
| 0x0a | imgolorig | 1 | ignored | reported, not acted on |
| 0x0b | switchul | 5 | ignored | reported, not acted on |
| 0x0d | imgoluselo | 8 | partial: as imgol | reported, not acted on |
| 0x0f | sprol | 43 | partial: first sprite of a death, trail or impact | reported, not acted on |
| 0x11 | lowsprul | 18 | partial: as sprol | reported, not acted on |
| 0x13 | spruluselo | 1 | partial: as sprol | reported, not acted on |
| 0x14 | sprul | 1 | partial: as sprol | reported, not acted on |
| 0x15 | sproluselo | 2 | partial: as sprol | reported, not acted on |
| 0x16 | end | 191 | yes | executed (OpenBW timing) |
| 0x17 | setflipstate | 7 | ignored | reported, not acted on |
| 0x18 | playsnd | 135 | ignored: first sound only, in sounds.c | executed, plays its row |
| 0x19 | playsndrand | 2 | ignored: first sound only, in sounds.c | executed, plays its row |
| 0x1a | playsndbtwn | 12 | ignored: first sound only, in sounds.c | executed, plays its row |
| 0x1b | domissiledmg | 28 | yes: strike | reported, not acted on |
| 0x1c | attackmelee | 6 | yes: strike | executed, plays its row |
| 0x1d | followmaingraphic | 3 | ignored | reported, not acted on |
| 0x1e | randcondjmp | 17 | ignored: the jump is never taken | executed (OpenBW timing) |
| 0x1f | turnccwise | 38 | ignored | reported, not acted on |
| 0x20 | turncwise | 26 | ignored | reported, not acted on |
| 0x21 | turn1cwise | 1 | ignored | reported, not acted on |
| 0x22 | turnrand | 6 | ignored | executed, draws its roll |
| 0x23 | setspawnframe | 1 | ignored | reported, not acted on |
| 0x24 | sigorder | 97 | ignored | executed, ends the game cursor |
| 0x25 | attackwith | 31 | yes: strike | reported, not acted on |
| 0x26 | attack | 6 | yes: strike | reported, not acted on |
| 0x27 | castspell | 12 | ignored | reported, not acted on |
| 0x28 | useweapon | 3 | yes: strike | reported, not acted on |
| 0x29 | move | 200 | ignored | reported, not acted on |
| 0x2a | gotorepeatattk | 50 | partial: ends a worker swing | reported, not acted on |
| 0x2b | engframe | 4 | ignored | reported, not acted on |
| 0x2c | engset | 2 | ignored | reported, not acted on |
| 0x2e | nobrkcodestart | 51 | ignored | reported, not acted on |
| 0x2f | nobrkcodeend | 49 | ignored | reported, not acted on |
| 0x30 | ignorerest | 21 | partial: ends the path | branch answered by the game |
| 0x31 | attkshiftproj | 9 | ignored | reported, not acted on |
| 0x32 | tmprmgraphicstart | 23 | ignored | reported, not acted on |
| 0x33 | tmprmgraphicend | 23 | ignored | reported, not acted on |
| 0x34 | setfldirect | 27 | partial: frames stay unflipped | reported, not acted on |
| 0x35 | call | 6 | yes | executed (OpenBW timing) |
| 0x36 | return | 1 | yes | executed (OpenBW timing) |
| 0x37 | setflspeed | 2 | ignored | reported, not acted on |
| 0x38 | creategasoverlays | 22 | ignored | reported, not acted on |
| 0x39 | pwrupcondjmp | 12 | ignored: never taken | branch never taken |
| 0x3a | trgtrangecondjmp | 3 | ignored: never taken | branch never taken |
| 0x3b | trgtarccondjmp | 2 | ignored: never taken | branch never taken |
| 0x3c | curdirectcondjmp | 3 | ignored: never taken | branch never taken |
| 0x3d | imgulnextid | 1 | ignored | reported, not acted on |
| 0x3f | liftoffcondjmp | 2 | ignored: never taken | branch answered by the game |
PASS: iscript.bin opcode inventory

Statuses: "yes" is handled as OpenBW does for the visual; "partial" feeds only
the death, bullet or trail effect chain; "ignored" has no visual effect in the
compiled states; "mis-handled" compiles to something other than the opcode's
meaning (`playframtile` omits the tileset offset; `waitrand` waits its minimum).
The compiler's `op == 42` branch ends a worker's swing at `gotorepeatattk` (42;
`engframe` is 43). The branch was right and its comment wrong: the SCV, Drone
and Probe attack scripts (`GndAttkInit`, `GndAttkRpt`) end the blow with
`gotorepeatattk` (OpenBW clears movement flag 8 there) and then `ignorerest`,
which ends the compiled path anyway, and none of them uses `engframe`. The
comment is fixed and `worker_swings` in `test_iscript` pins it: the opcode
names, the call on which the real script reaches opcode 42 (SCV 3, Drone 1,
Probe 1 waits) and the compiled harvest chain having exactly that many states
before it returns to idle.

## Runtime (`games/starcraft/p_iscript.c`)

`sc_script_frame` runs one 24 Hz game frame of a program exactly as OpenBW's
`iscript_execute` does: opcodes execute until a `wait`/`waitrand` (resume `n`
frames later: OpenBW stores `n - 1` and counts it down) or an `end`. Opcode
lengths and operand types are PyMS `IScriptBIN.py` `OPCODES`; the old private
length table in `w_assets.c` is gone. `call` keeps a single return address, as
OpenBW does (the visual compiler's 16-deep stack was never needed: the inventory
test asserts that the six calls all enter one subroutine that holds none). Random opcodes, evidence `iscript_execute` in OpenBW:

| Opcode | Draw (OpenBW `lcg_rand` source) | Result |
|---|---|---|
| `waitrand a b` | 3 | wait `a + (r & 0xff) % (b - a + 1)` frames |
| `playsndrand n ...` | 4 | row `ids[r % n]` |
| `playsndbtwn a b` | 5 | row `a + r % (b - a + 1)` |
| `attackmelee n ...` | 4 | blow reported first, then as `playsndrand` |
| `turnrand n` | 6 | turn the other way when `r % 4 == 1` |
| `randcondjmp c t` | 7 | jump when `(r & 0xff) <= c` |

All of them use OpenBW's synchronized `lcg_rand`, the same LCG `sc_random`
already implements (triggers and launch rolls share it), so in the game every
draw goes through `sc_random` and is part of simulation state: no script
random is kept out of it. `playsnd` (fixed row) and the other opcodes draw
nothing. OpenBW draws for a sound opcode whether or not anything is audible;
so does this runtime. The 15-bit result and the call-site sources are
OpenBW's; the source index only labels the draw in OpenBW's statistics.

World-dependent conditions (`liftoffcondjmp`, `ignorerest`, `pwrupcondjmp`,
`trgtrangecondjmp`, `trgtarccondjmp`, `curdirectcondjmp`) ask the host. The
game host answers `liftoffcondjmp` (flying) and `ignorerest` (no target: take
the idle path) and never takes the others; no animation the game starts with a
cursor (below) contains them, but this is a stated approximation, not retail
behavior.

### Where the game uses it

A mobj carries an `sc_script_t` (`pc`, `ret`, `wait`, `anim`, `active`; hashed
with the mobj, saved with it). `sc_script_begin` starts an animation of the
unit's or bullet's image script and runs its first frame at once, as
`iscript_run_anim` does; `sc_mobj_ticker` then advances it by the engine's
24 Hz frame cadence. Started by: a bullet entering its Death
(`projectile_impact`), a bounce (`SpecialState1`), Burrow, UnBurrow, Lift Off
and Landing (`p_spell.c`, `p_order.c`), [spell casts](SC_AUDIO_FINDINGS.md#spell-cast-events-2026-12-29)
and Siege Tank or Duke transformations. The host stops the event cursor
at `sigorder` and leaves [idle poses and waits](#idle-and-walking-after-sigorder)
under the compiled state clock.

Verified timings from the real script (`test_iscript`): Lift Off plays row 471
on its first frame, Landing row 472 on frame 18 (frame 15 to 25 for the other
Terran buildings), a Spider Mine's Burrow and UnBurrow row 354 on frame 0, a
Glave Wurm's bounce row 91 or 92 and final Death row 93 on frame 0 of their
animations. Zerg burrow scripts contain no sound. The [projectile sound
inventory](SC_AUDIO_FINDINGS.md#projectile-sound-inventory-and-bounce-playback)
records the two previously unloaded bounce samples and the bank test.

Frame to tick mapping is the engine's existing one: script frame `k` after a
start runs on the `k`-th tick whose 24 Hz frame counter advances. Compiled
`waitrand a b` states keep the original byte bounds and use the same source-3
draw rule as the interpreter: `a + (draw & 255) % (b - a + 1)` frames. For
Lift Off, Landing, Burrow and UnBurrow, the active order animation owns that
draw and the compiled visual wait mirrors the interpreter's chosen duration;
this prevents two animation clocks from consuming two rolls. Fixed
attack and effect waits carry fractional ticks across adjacent poses.

### Siege and unsiege sounds

OpenBW `order_Sieging` morphs the tank into its sieged type, which runs that
type's Init; `order_Unsieging` runs SpecialState2 on the turret and then on
the base. In the installed scripts the sieged base's Init plays row 319 on its
frame 1 (`wait 1`, `playsnd 319`), its SpecialState2 plays 319 on frame 38, and
the turret's SpecialState2 plays 318 on frame 0. The deploy states in `info.c`
now run these: `A_SiegeMorph` (the old `A_Deploy` plus the new type's Init)
and, at the start of an unsiege, `A_SiegeBegin` (the base cursor, plus the
turret's first frame played on a throwaway cursor, which is all the turret
script's sounds need). Before this the transform was silent. Not changed: the
engine's fixed 48-frame transform time (the script's own run is 64 frames for
sieging, and OpenBW also waits for facing); `test_iscript` pins the timings.

## Weapon behaviors against OpenBW

Compared with OpenBW `initialize_bullet`, `bullet_state_*`, `bullet_hit` and
the Death scripts of the installed `iscript.bin`:

Evidence: OpenBW `fire_weapon`, `initialize_bullet`, `create_bullet`, `bullet_execute` and its `bullet_state_*`, `bullet_hit`, `bullet_deal_splash_damage`; weapons.dat names are PyMS's. Every bullet is created inside the attacker's script (`attackwith`, `attkshiftproj`, `useweapon`, `castspell`), then its Init script signals and it flies or dies as below; its damage runs when its Death script reaches `domissiledmg` (frame 0 for fly/follow/bounce weapons, 1 to 5 as listed for the rest).

| id | name (OpenBW state) | start position and target point | movement | Death/damage | users in the supported data |
|---|---|---|---|---|---|
| 0 | fly (`state_move`) | attacker position + `forward_offset` along heading, y - `upward_offset`; heading turned by `bullet_heading_offset` (random side, alternating per source); aimed at the target position; miss roll `lcg_rand(1)&255 <= miss chance` (only with a target unit and an owner) sets hit flag 1 and moves the aim 30 px back | flingy movement until position == target or `lifetime` runs out | Death frame 0; `bullet_hit` by hit type | Grenades, Gemini/Burst, ATS/ATA, Interceptor Pulse, trap/merc missiles, Yamato, EMP, Venom |
| 1 | follow (`state_follow`) | as 0 | re-aims at the target every frame unless missed; target gone -> `state_move` to the old point | Death frame 0 | Hellfire, Longbolt, Acid Spore, Seeker Spores, Phase Disruptor(s), Anti-matter, Photon Cannon, Lockdown, Parasite, Broodlings, Ensnare |
| 2 | appear on target unit | `get_bullet_appear_at_target_pos` (line from the target's quarter-shrunk box centre toward the attacker, clipped to the box); roll as 0 (miss: 30 px back toward the attacker) | none; Init -> `bullet_kill` | Death frame 0, 1 (Arclite Shock Cannon), 3 (Psionic Shockwave), 5 (Tentacle, Acid Spray) | Gauss, C-10, Twin Autocannons, Arclite, Needle Spines, Spines, Tentacle, Particle Beam, Psi Assault, Dual Blasters, Shockwave, Irradiate, Consume |
| 3 | persist on target site (`state_damage_over_time`) | the target unit's or order point | none; `bullet_hit` every 7 frames for `lifetime` | repeated | Psionic Storm (spell) |
| 4 | appear on target site | the order point (`fire_weapon`); roll as 0 | none | Death | Plague (spell) |
| 5 | appear on attacker | attacker position + `forward_offset` (an `attkshiftproj` operand replaces it), y - `upward_offset`; `useweapon` uses the order point instead; no roll | none | Death frame 5 for the placeholder flingy 172 | Flame Thrower (25, 26, 98), Spider Mines, Suicide (Infested Terran), Scarab, Nuclear Strike, Warp Blades (85, 86), Stasis Field, Dark Swarm; melee rows (Claws, Blades, Spores) have no flingy and strike on `attackmelee` |
| 6 | attack and self-destruct | as 5; `initialize_bullet` kills the owner at once | none | Death frame 5 | Suicide (Scourge) |
| 7 | bounce (`state_bounce`) | as 0; 3 arrivals | follows target, 96 px square search | Death frame 0 per arrival, divisors 1, 3, 9 | Glave Wurm |
| 8, 9 | attack nearby area, extend to max range | (table of 14 offsets; max range + 20) | | | no weapon row uses them |

What `bullet_hit` strikes: hit type 1 (normal) the bullet's target if it still has one and the roll did not miss (divisor 1; 3 and 9 for bounces). Types 2, 3 and 5 (radial, enemy, nuclear) run `bullet_deal_splash_damage` around the bullet's position: every unit except the bullet owner's unit that the weapon's target flags allow (air 1, ground 2, mechanical 4, organic 8, non-building 0x10, non-robotic 0x20, 0x80) whose box lies within the outer radius takes full damage inside the inner radius, and, unless burrowed, half inside the medium and a quarter inside the outer; an enemy splash (type 3) skips units of the bullet's own player except its target, a radial one does not. The remaining hit types are spells.

For behaviors 0, 1 and 7 every Death script deals damage on its first frame
(asserted for all weapons in `test_iscript_inventory`), so damage at the
impact tick matches OpenBW. Behavior 8 (3x3 area) and 9 (max range) have no
weapon with damage in this table. Behavior 2 is implemented below. Behavior 5
and 6 are not (see "Delayed damage").

## Delayed damage (behavior 2)

Evidence is OpenBW: `fire_weapon` and `create_bullet` make the bullet inside
the attacker's `iscript_execute` (an `attackwith` opcode); `process_frame` then
runs `update_units` and `update_bullets` in one frame, and `update_bullets`
executes the new bullet's sprite script (its Init, which is `wait 1` then
`sigorder 1`) and `bullet_execute`, whose `bullet_state_init` sees the signal
and calls `bullet_kill`, i.e. `sprite_run_anim(Death)`, which runs Death frame
0 at once. So Death frame 0 runs on the firing frame, not one frame later (the
"one-frame Init wait" of the first batch is absorbed in the same frame), and
`domissiledmg` (`bullet_hit`, via `bullet_deal_damage` or `bullet_deal_splash_damage`)
runs on Death frame k, k = 0, 1, 3 or 5 as in the table. The Death scripts of
the installed `iscript.bin` give k (from `test_iscript_inventory`): Gauss Rifle,
Needle Spines and the other single-frame bullets 0; Arclite Shock Cannon 1;
Psionic Shockwave 3; Subterranean Tentacle and Acid Spray 5.

The engine now fires an appear-on-target weapon (`immediate_fire` in
`p_combat.c`) by spawning the existing `MT_SC_PROJECTILE` mobj at the bullet
position with `sc_projectile_t.pending` set and starting its Death script
(`sc_script_begin`). The mobj carries the pending hit: its owner, team and
allegiance, the hallucination flag and the miss roll are taken at the firing
tick (OpenBW `initialize_bullet`, which rolls once per bullet); its source and
target are the mobj's own `target` and `attack.target`. `domissiledmg`
(`host_op` in `p_iscript.c`, opcode 27 or `dogrddamage` 68) calls
`sc_projectile_script_hit`, which deals the damage once. The image can
outlive the hit until its last wait expires. Script frame k runs on the
k-th tick whose 24 Hz counter advances
after the firing tick (the shot's own tick in the firing tick does not advance
the script), so frame 0 damage is still on the firing tick.

At the hit, as OpenBW does: upgrades are read then (`weapon_damage_amount` at
`bullet_hit`), not at the firing tick; a target removed before the frame has
been cleared from the bullet (`remove_target_references`), so a single-target
hit deals nothing, while a target that moved is still hit; a splash hit
(`bullet_deal_splash_damage`) is centred on where the bullet appeared and
measures each unit's distance now, so units that moved in or out count and a
removed target only drops out; an attacker removed before the frame no longer
excludes itself from splash, and the damage is credited to the bullet's
player. The shot's own sound rows are not played by the script (`host_sound`):
sounds.c already plays a weapon whose attack script is silent from its bullet's
sounds at the firing tick, and in the installed script those sounds sit on
frame 0 of Init or of Death (Tentacle: Init, the rest: Death), the firing frame.

If `iscript.bin` is not loaded or the weapon has no script, the hit is dealt at
the firing tick as before. A saved pending shot is validated against its weapon
row (`G_SavedObjectValid`).

Source-centered shots share the same pending-hit path. The unit handlers
use it for suicide attacks, Spider Mines and Scarabs. Nuclear Strike
keeps its own area damage handler.

## Flame Thrower (behavior 5, `test_flames`)

In isolated OpenBW attack runs, Firebat, Gui Montag and both wall Flame
Traps created image 421 on frame 1. The Firebat and hero use `imgol` in
script 69. The wall traps use `imgul` in scripts 350 and 351. Image 421
starts script 312 with `playsndbtwn 314 315`. The two installed rows
are `TFBFir00.WAV` and `TFBFir01.WAV`. The first shifted shot starts
this image at the attacker and consumes one source-5 draw for the whole
volley. [The flame tests](../tests/starcraft/test_flames.c) check all
four attackers, the heading, draw count, cue, lifetime and cancellation.

The damage carriers use sprite 370 and image 503 (`circle14.grp`).
Its [visibility flag](SC_FORMATS.md#spritesdat) is zero. In
[OpenBW](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L15323-L15326) the sprite had
`flag_hidden` and a zero visibility mask. None of the 14 mapped hidden
damage or spell rows used another sprite. Script 292 plays frame 0,
waits five frames, runs `domissiledmg` and ends one frame later without
a child image. The port skips the marker graphics and runs this script
even in headless play.

| Attack frame | Forward shift in pixels | Damage frame |
|---:|---:|---:|
| 1 | 24 | 6 |
| 3 | 52 | 8 |
| 4 | 80 | 9 |

Each `attkshiftproj` needs a live, enabled attacker and a living order
target. The three bullets use the attacker's heading at their creation
and the 15/20/25-pixel splash rings from weapons.dat. The shooter's own
player is immune to enemy splash. The weapon's target flags and the
inner ring for burrowed units also apply to behavior 2. A wall trap uses
the port's current facing for its shots. The separate `setfldirect`
picture does not turn its actor.

## Idle and walking after sigorder

The [loop tests](../tests/starcraft/test_script_loops.c) walk 357 installed
unit Init and Walking entries. Of these, 352 have no `sigorder`, 85 can
draw from the LCG, 256 create an image or sprite and 98 have neither
operation on the main image. A Marine creates image 240 on its first
Init frame. That child has no random draws. Archon image 136 starts
at offset 10088 with `waitrand 1..5` and consumes one source-3 draw.

For the isolated OpenBW run, place the unit at (736, 800) with a Marine
target at (832, 800) and seed 42. Record frame 0 after
`create_completed_unit` and call `iscript_execute_sprite` 260 times.
The port starts at the entry opcode, one update earlier. No main image
draws again between its signal and the next wait.

| Unit ID | Unit | Offset / signal mask | Next wait | OpenBW frame | Port frame |
|---:|---|---|---:|---:|---:|
| 25 | Edmund Duke | 29652 / 1 | 125 | 63 | 64 |
| 30 | Siege Tank | 29652 / 1 | 125 | 63 | 64 |
| 33 | Scanner Sweep | 29321 / 4 | 125 | 155 | 156 |
| 68 | Archon | 9821 / 4 | 2 | 17 | 18 |
| 76 | Tassadar/Zeratul | 9821 / 4 | 2 | 17 | 18 |

### Full order updates

A second run set `setup_info.create_no_units`, spawned each unit by
itself and recorded the change in `random_counts` after each
`next_frame`. Frame 0 includes the first update. With no unit there
were no draws over 261 frames. The seed was reset to 42 after setup.

* Duke and the tank drew source 29 on frame 0, signalled on frame 62
  and drew nothing else. Scanner Sweep signalled on 154 without a draw.
* Both Archons drew source 3 for image 136 on frame 16, when the signal
  arrived. [Guard](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L4231-L4234)
  then drew source 29 on frame 17.
* A Marine ordered to (1312, 800) drew nothing through frame 170.
  Returning to idle drew source 3 on 171. Guard drew 29 on 178. On 233
  the idle script drew source 7 twice, then source 6 on 235 and source 3
  on 237. With no move order the same sequence began on 74, 76 and 78.
* A Marine ordered to attack a Battlecruiser 78 pixels east drew source
  12 for its cooldown on frames 0, 11 and 24. Frame 0 also included
  a Guard draw and frame 2 a source-1 projectile roll.

[OpenBW stops on ComputerAI](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L8079-L8081).
The [AI replay check](../tests/starcraft/test_triggers.c) therefore
verifies the port's own shared LCG ordering. It cannot establish
the original game's AI draw order.

The port already advances compiled idle and walking poses and random
waits. Its event cursor stops at `sigorder`. Starting a second cursor
there could draw the wait twice or reorder the overlay and Guard draws.
The additional loop stays disabled until the two clocks can be reconciled.

## Glaive Wurm bounce target

OpenBW `bullet_state_bounce` calls `find_unit_noexpand(square_at(glaive position, 96), pred)`, which returns the first unit of `find_units_noexpand`: `unit_finder_search` walks `state.unit_finder_x`, the array of every non-turret unit's inner box (`unit_sprite_inner_bounding_box`: position minus and plus `dimensions`) inserted twice, at its left and its right x, sorted by that value (`unit_finder_insert`, `lower_bound`), over the entries with value in `[from.x, to.x)` of the square. An entry counts if its unit's box starts left of the square's east side and overlaps it in y (`in_bounds`), and a unit already seen through its other entry is skipped. The predicate is `unit_can_attack_target`, an enemy (`unit_target_is_enemy`), not the current or previous target. So the target is the qualifying unit with the smallest of: its box left edge if that is at or east of the square's west side, else its right edge.

`bounce_target` in `p_combat.c` computes exactly that key from `units.dat` boxes (`sc_unit_t.bounds`) instead of the old rule (first thinker whose centre is within 96 px on both axes), without a spatial finder. Test: `bounce_order` in `test_projectiles` (two candidates in either creation order, the box rather than the centre east and north, the square's edges, a unit west of the square whose right edge is inside it). Not established: units whose entries have the same x come out of OpenBW in the reverse of the order they entered the finder (`lower_bound` inserts before equal values), a history this engine does not keep; they stay in thinker order. The engine's own `P_CanTarget` and `P_VisibleTo` filters replace `unit_can_attack_target` (which has no fog test); that difference is unchanged.

## Impact timing from installed images

**Confirmed from the installed IScript on 2026-12-28.** A trace of
`animation` in `w_assets.c` recorded the following projectile Death
paths after resolving weapons, flingies, sprites and images. The rows
identify the first weapon for each distinct compiled flingy. The
rightmost column gives the resulting image after resolving sprite 365.

| Weapon rows | IScript | Hit image |
|---|---|---|
| 4 | 242 | 440 |
| 8, 15 | 240, 239 | 530 |
| 16, 19 | 243 | 447 |
| 46 | 260 | 510 |
| 48, 52 | 264, 266 | 512 |
| 66, 80 | 234, 235 | 427 |
| 74 | 232 | 442 |

All eleven issue the image or sprite command before their first wait.
None draws a new projectile pose in Death. Row 79, script 233, plays
sound 9 and deals damage without a hit image. For row 46, image 509,
the opcode sequence at 3962 decimal was `domissiledmg`, `playsnd 72`,
`imgol 510`, `wait 1`, `end`. Row 19 belongs to the laser program.

OpenBW's `bullet_kill` runs Death on the bullet's sprite. `imgol` creates a
child image above the missile and starts that image's Init cursor immediately;
it does not replace the main image. Each image advances its own script. The
missile's Death script waits one native frame and ends its main image, while
the hit image runs its twelve-pose Init and keeps the dying bullet sprite
alive until that child image ends. This establishes that the missile and hit
image overlap during the final wait and that the child outlives the missile
pose. The runtime keeps the base Death state on the shot and spawns one
ordinary visual mobj for the child image on the impact tick, preserving its
native image offset and draw order. The hit actor has no damage action; the
Death cursor remains the sole damage and sound owner. Compilation carries
fractional ticks between fixed effect waits, so twelve one-frame poses
at 24 Hz span fifteen engine ticks at 30 Hz. The
[projectile regression](../tests/starcraft/test_projectiles.c) checks
each starting image, the Guardian's single damage tick, simultaneous missile
and child image at impact, the missile's one-frame lifetime, the twelve child
poses, a save/hash replay at pose 3 and child removal at the end. The grenade
also displays image 440 on impact. The stationary Gauss test follows main
image 527 through its full lifetime and save/restore.

Pinned OpenBW `4b046d5f` headless captures with local classic data provide
independent lifetime checks: Guardian to Zealot impacts at frame 10 with main
image 509 and child 510; 509 ends one frame later and 510 twelve frames after
impact. Vulture to Marine impacts at frame 9 with main 532 and child 440; the
parent ends one frame later and 440 eighteen frames after impact. A Mutalisk's
three Glaive hits show images 511 at frames 7, 9 and 11. Gauss to Marine
impacts at frame 1 and image 527 is the main bullet image through frame 15;
there is no child image. The Gauss regression checks that actor's 19-engine-
tic lifetime (15 native frames at 24 Hz, rounded at 30 Hz), one damage event,
save and restore, and final removal. These are source-backed runtime captures,
not retail playback.

## Limits

The [branch audit](#range-branches-and-random-waits) covers the installed
projectile scripts. The compiler uses a single image path for effects
outside that set. A general branch-dependent child image renderer would
require another mechanism. The measurements here cover open-source
execution with the classic data. The [loop comparison](#full-order-updates)
explains the remaining differences in random draws.

## Verification

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make -j4 test-starcraft test-cinematic
build/bin/tests/starcraft/test_iscript --audio-inventory
build/bin/tests/starcraft/test_iscript_inventory --table
build/bin/starcraft --check
```

The StarCraft suite includes the IScript, loop, projectile, delayed
damage, flame, spell, trigger, save and sound checks. The cinematic
fixture records and verifies 18,000 ticks and rejects a truncated demo.

StarCraft save layout 39 replaces 38. The compiled state IDs and
Storm lifetime semantics changed. The loader rejects earlier saves.
