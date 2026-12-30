# ZED.EXE findings

Notes on reading `data/Z/ZED.EXE` and what it showed. File formats are in
`Z_FORMATS.md`; this file covers the executable itself.

## Reading the executable

`ZED.EXE` is a Watcom DOS/4GW program: an MZ stub with an LE header at file
offset 0x28b8. It has three objects:

| Object | Base | Size | Contents |
|---|---|---|---|
| 1 | 0x10000 | 0xb0254 | Code; entry point 0x90144 |
| 2 | 0xd0000 | 0x103c | Small data |
| 3 | 0xe0000 | 0x130390 | Data and tables |

Load each object at its base and apply the LE fixup records (types 7,
32-bit offset, and 8, 32-bit relative) to get the addresses used throughout
these notes. A Python loader and a Capstone disassembler were enough. They
are not kept in the repository, which keeps tools in C.

There is no symbol table, but many routines name themselves. Two inline
markers occur:

- `pushad; jmp short past "name\0"; mov dword [0x67f87], name; popad`
- `mov edx, name; jmp short past "name\0"`

0x67f87 holds the current routine's name for the game's error handler.
About 320 routines carry a marker, mostly buildings, effects and the
computer player: `do_robot_factory`, `draw_forts`, `attack_that_fort` and so
on. A linear disassembler must jump over the string instead of decoding it.

Many routines are reached through dispatch tables of pointers in object 3
rather than direct calls, so look for the routine's address as data as well.

## Level loading

| Address | What it does |
|---|---|
| 0x4f71a | Loads `levels.dat` to 0xe2394 |
| 0x4f740 | Copies the current level's file names (level number at 0x103d63) |
| 0x4f7ee | Picks `desert.blk` etc. by world (+0x6e) from 0x14510e |
| 0x4f453 | Level load sequence: CPU player, robots, map, objects, buildings, bridges |
| 0x4f40a | `CPUplr00.dat` to 0x18cadc |
| 0x56fc5 | `robots.dat` to the buffer at [0x103f94] |
| 0x73fdc | `map.map`: version-dependent block copies, then the fort scan |
| 0x4f6f9 | `objects1.dat` to 0xe5364 (1500 bytes) |
| 0x4f694 | `multiply.dat` to 0x152b10 |
| 0x4f6b2 | `building.dat` to 0x18ad2c (2800 bytes) |
| 0x4f6d8 | `bridges.dat` to 0x10f3d4 (312 bytes) |
| 0x4ec1c | Fort scan (positions at 0x103d1b, two u16 per fort) |
| 0x182d3 | Per-world fort sprites from 0x117de2 into 0x117dd2 |
| 0x45953 | Per-world building and terrain tables (world in 0x1178bc and 0x142f09) |
| 0x458c2 | Per-world cliff tiles to 0xe797d |
| 0x136aa | Level start: calls 0x452f2 to build the cliffs |

### Where the retail commander gets its data (2026-11-11)

The local DOS build runs the commander as native x86 code in `ZED.EXE`
(SHA-256 `3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`).
At `0x9b1e4` the dispatcher calls intelligence adjustment (`0x982c8`).
Its branches call scoring (`0x987a4`), allocation (`0x9b679`), offensive
orders (`0x98d58`), building and bridge responses (`0x9c58d` and `0x9c68b`),
recapture (`0x9c174`), repair orders (`0x9bc08`) and defence (`0x9d115`).
These are direct calls inside the executable. The installed loose-file
inventory and all 175 member names in `WARDATA.PAC`, `DOOR.PAC`,
`HEADFX.PAC` and `SHEADFX.PAC` yielded no separate AI script or module.
This check covers the local DOS installation.

Retail files supply inputs the port already reads in `games/z/w_lvl.c`:

- `LEVELS.DAT` selects the CPU-player, roster and multiplier files at
  descriptor offsets `0x2e`, `0x21` and `0x6f` (`0x4f740`). All 36 installed
  `CPUPLRnn.DAT` files are 2217 bytes. `0x4f40a` loads the selected file to
  `0x18cadc`. It supplies territory geometry, flags and importance, starting
  squads and their initial destinations, intelligence, force allocation and
  production settings. In LEVEL01, intelligence is 55, allocation is 40,
  and the enabled squads' destination bytes are `1,3,0,0`. At `0x9da1a`
  the code converts a nonzero destination byte to a territory index and
  `0x9da41` calls the native order routine. These records encode opening
  assignments. The full meaning of `CPUPLR` byte `0x8a3` remains unknown.
- `ROBOTS.DAT` supplies squad, robot and weapon records. `MULT.DAT` supplies
  the 628-byte valuation and production weight block loaded by `0x4f694`.
  `WARDATA.PAC` contains the 2048-byte `SQROOT.BIN` loaded at `0x70bf5`.
  Territory distance ranking uses its first 1024 divisors (`0x9a29c`).
- `LEVELnn.MAP`, `BUILDnn.DAT`, `OBJECTnn.DAT` and `BRIDGEnn.DAT` supply
  the world the commander evaluates. The two `preset*.wal` names in
  `LEVELS.DAT` are absent from the local install and its archives. The
  calls passing those names at `0x56d74`, `0x56d8c` and `0x56db9` reach
  `0x56dd7` (which copies 12 starting group bytes from descriptor `+0x55`)
  or `0x56dfc` (an immediate return).

Recheck the executable and archive directories without executing retail code:

```sh
shasum -a 256 data/Z/ZED.EXE
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 24 @ 0x4f740' -c 'pD 0x495 @ 0x9b1e4' \
  -c 'pd 22 @ 0x56dd7' -c q data/Z/ZED.EXE
find data/Z -iname 'cpuplr*.dat' -exec wc -c {} +
for pac in data/Z/*.PAC; do
  count=$(tail -c 8 "$pac" | od -An -N4 -tu4)
  printf '%s (%d members)\n' "$pac" "$count"
  tail -c "$((count * 24 + 8))" "$pac" | strings -n 5
done
```

The existing C commander is the starting point for completing the missing
passes documented under [Commander passes and unit statistics](#commander-passes-and-unit-statistics-2026-11-06).

## Drawing

| Address | What it does |
|---|---|
| [0x1042ec] | Draws sprite `cx` at screen `ax`, `bx` (top-left) |
| 0x125be, 0x126d9 | Forts: the six pieces; 0x12742 the fort's light |
| 0x3e4db | Per-frame building pass over the 35 building records |
| 0x40e04 | `do_robot_factory`; sprite from 0x1426e4 by world |
| 0x4248d | `do_tank_factory`; 0x1426f8 |
| 0x3fa65 | `do_repair_facility`; 0x1426d0 |
| 0x40723 | `do_radar_station`; 0x14270c |
| 0x5fd39..0x5fd9d | Team colour: fill the 16-entry remap at 0xe0018 with 0x10, 0x20, 0x30, 0x40 or 0x50 onwards (0x5fd27: 0x50) |
| 0x10e950 | Team to colour index, set at run time |

## Buildings

The building type table at 0xe6120 has 74-byte entries: name (46 bytes with
padding), footprint at +0x30, then handler and draw pointers. 0x3ded8 turns
type 2 (fort) records into type 0xff when it sets up a level; forts live
in the map. 0x3ed17 links a building to its territory through 0x9dc69.

## Units

- Unit records are 0xb8 bytes, 240 of them at 0x171aa8, 60 per side.
  Known fields: +0x2c, +0x2e position (top-left pixel), +0x30 unit type,
  +0x32 animation frame, +0x35 action, +0x39 direction (0 north, clockwise
  through 7), +0x5d group, +0x79 unit class.
- A unit's terrain table pointer is at +0x18, set by 0x64bf6 from its type
  (+0x30) and team; see the terrain tables in `Z_FORMATS.md`.
- 0x603cc (`do_robots`) runs each unit's action through the table at
  0x149038; 0x7d2c4 adds it to the sprite list (see SPRITES.RSC in
  `Z_FORMATS.md`).
- Level start (0x56d2e): 0x56dd7 copies LEVELS.DAT's twelve groups to
  0x10e98b, 0x503dc mirrors them for each side, and 0x505ec spawns them.
  The player's groups stand at fort-relative offsets from a per-level table
  (pointers at 0x145e60, 0x145f2c for the second side; ported as
  `games/z/starts.inc`); a group's later members stand four pixels apart
  in rows of four. Guns (classes 2, 4, 5, 6) skip that table and take the
  fort emplacements at 0x145088 in the order the level's six letters at
  0x11d0ad give, remapped through 0x11d299 (0x50988); classes 4..6 sit 2
  pixels left and 8 up of the slot. Player units start facing north
  (0x51019).

## Flags, vehicles and grenades

Robots react to the terrain under their centre ((x + 8) / 16, (y + 8) / 16,
0x796cd) through the handler table at 0x1157ea; level setup marks flag
cells with terrain 0x23 and grenade crates with 0x24.

| Address | What it does |
|---|---|
| 0x2a89f | Plants a flag per territory (table at 0x18e828) and an Invisible flag object (type 28) on it, visible only to the other teams (+0x13, 0x2aa44), which is how robots find flags to walk to (0x61293) |
| 0x2aade | `draw_flags`: sprite 480 + [0x103d07] over shadow 484 + [0x103d07] with their top-left on the flag cell, team colour by remap; [0x103d07] steps every second tick (0x19e81); sorted 32 px lower (see the sprite list below) |
| 0x79ddc | Terrain 0x23: a robot on the flag cell, or a vehicle (class 1) with the flag in its 2x2 cells (0x79936), takes the territory unless its lockout is above 0x1d3; buildings follow through their territory pointer |
| 0x62e3c | The robot that took a flag turns south and cheers (action 0x21, sprites 1959..1962, seven times) |
| 0x61022 | Robots walk to the empty vehicle or gun they are sent to; 0x7af62 deletes the object within 20 px and turns the robot's record into the vehicle (type kept at +0x8a) |
| 0x61821 | A vehicle whose driver dies with hit points left goes back to an empty object; a destroyed one leaves its wreck |
| 0x79b25 | Terrain 0x24: a Grunt, Sniper, Psycho, Pyro or Laser (runtime classes 0, 0xf, 0x10) within 16 px of a crate, whose squad holds no grenades, takes 10 (type 9) or 20 (type 10) for the squad, the remainder to the first member (0x79bea), at most 127 |
| 0x75939 | A robot with grenades throws at vehicles and guns (Lasers and Tough use their own weapons), action 0x31 (0x6360e: 2522 + direction * 4 + frame); class-0 and Laser building attacks use grenades (0x753bb), while Tough uses its launcher (0x752bc) |
| 0x636a0 | The grenade leaves on the throw's last frame; 0x5a205 launches it, drawn as 1336..1339 (0x59538); it bursts through 0x8476c with strength 0x32 for a Grunt |

**Flag sampling correction:** `0x796cb..0x796f1` chooses the map cell at
native unit origin +(8,8). For runtime class 1, `0x79936..0x79964` also
checks the cells to its right, below and diagonally below-right. The engine
previously started that 2x2 window at the loaded sprite centre. Composed
vehicles use a 16x16 spawn extent, but Fire Truck uses its 32x32 native
sprite, so its centre is eight pixels farther right and down than the native
sample. `on_flag` now derives the sample from the native origin for all
mobile units. `test_capture` checks the exclusive 7-pixel and inclusive
8-pixel boundary for a Grunt, Jeep and Fire Truck. Inspect with `r2 -q -e
bin.cache=true -c 'pd 12 @ 0x796cb' -c 'pd 25 @ 0x79936' -c q
data/Z/ZED.EXE`.

**Stationary guns can capture:** the common active-unit pass
`0x6040c..0x60412` reaches `0x60568` and calls the terrain dispatcher unless
unit +0x67 bit 0x40 is set. `0x7983f` applies the four-cell extension only
to class 1; terrain 0x23 maps through `0x11580d` to table entry 6 at
`0x14ad30`, the flag handler `0x79ddc`. That handler has no mobile-only
gate, and its helper `0x79f5f` explicitly recognizes a class-2 taker. The
prior engine mobile-only gate therefore incorrectly excluded all manned
guns. All four gun types now capture from their single native sampled cell,
not the vehicle's 2x2 probe; neutral unoccupied guns remain ineligible.
`test_capture` checks each gun at both sides of the sample boundary and
verifies the neutral case. Ordinary gun placement restricts flag terrain, so
this principally matters when a later terrain or flag rebuild places 0x23
under an existing gun. The engine still approximates native +0x67 bit 0x40
with its existing live/team/traits eligibility. Reproduce with `r2 -q -e
bin.cache=true -c 'pd 16 @ 0x6040c' -c 'pd 18 @ 0x60552' -c 'pd 16 @
0x79833' -c 'px 1 @ 0x11580d' -c 'pxw 4 @ 0x14ad30' -c 'pd 38 @ 0x79f3f'
-c q data/Z/ZED.EXE`.

**Flag terrain and territory dispatch, confirmed and implemented:** `0x2a89f` writes
terrain 0x23 at each active flag location, preserving bit 7, and is called
again during capture at `0x79e7b`. A subsequent map effect can overwrite
that terrain until a later flag rebuild or restoration. In addition,
`0x79df1..0x79dfe` resolves the territory from the capturing unit's native
origin, not from the specific neighboring 0x23 cell. Open-rts now stamps
flags before loading OBJECT effects, dispatches from sampled terrain, selects
the origin territory and restamps active flag markers after capture. A crate
on a flag saves 0x23 and temporarily replaces it with 0x24; picking it up
restores 0x23, while capturing elsewhere can first overwrite its marker again.
The territory owns the current team and capture hold even if it has no flag;
its team, hold and mutable options are saved and hashed. `0x2a950` creates
a flag and clears the low option bits for a fallen fort territory; the engine
now creates an ordinary flag mobj in that case. The native unit pass at
`0x14be5` runs before the `0x9cb40` decrement called through `0x14c3e`, so
the capture frame reduces the newly set 510 to 509. There are then 42 more
native decrements before the threshold reaches 467; 42/70 seconds is exactly
18/30 seconds at any phase. The engine blocks the next 18 tics and permits
capture on the following tic, matching this boundary when the engine capture
is aligned to the final native frame of its tic. Capture timing within the
coarser engine tic remains approximate, and terrain rebuilt over a cliff
remains subject to the existing cliff reconstruction limit.
`test_capture` covers an adjacent-territory vehicle,
a flagless captured territory, overlapping crate restoration, another capture
restamping over a crate, save/load and real ticker cooldown; `test_fort` checks flag creation.
Inspect with `r2 -q -e bin.cache=true -c 'pd 40 @ 0x2a89f' -c 'pd 45 @
0x79ddc' -c 'pd 55 @ 0x2a950' -c q data/Z/ZED.EXE`.

**Multiplayer flag availability:** `0x2a8c7..0x2a8ef` skips a territory's
flag when option bits 0 or 1 are set; it also skips bit 2 in matches with
more than two players, and bit 3 in matches with more than three. The word
at `0x103d7f` supplies the participant count; `0x49e3e` stores it and enables
that many player slots. Open-rts now applies the same gate when creating
flags, rebuilding their terrain and checking flag destinations for detours.
It retains the configured match count in saved and hashed level state, so a
reload or later player departure does not silently change the marker set.
`test_capture` checks the actual 2/3/4-player initialization, startup
objects and terrain, rebuild after a capture, and save/load for all four
option cases. Inspect with `r2 -q -e bin.cache=true -c 'pd 36 @ 0x2a8bc'
-c 'pd 16 @ 0x49e3e' -c q data/Z/ZED.EXE`.

In level 1 each fort's flag cell is its entrance: the computer's fort has
its gate cells (terrain 0x15, 0x9e, 0x3f) on its south side and the flag on
the cell below them, while the player's fort has them (0x1e, 0x3e) on its
north side under the flag. The second fort is drawn without a gate, so its
flag stands on its north wall.

## Forts

A fort has no hit points: 0x3ded8 drops the fort records from the
building list, and nothing else counts damage to one. A fort falls to the
first unit of another team inside it. Its state byte at 0x11d43d + team is
0xff while it stands (0x139ea), 2 while it falls and 0 once it is gone.

| Address | What it does |
|---|---|
| 0x7985d | `check_win`: terrain under a unit with a handler index of 0x64 or more (0x1157ea) goes through the table at 0x14ad18 |
| 0x79c41 | Fort entrances: terrain 0x14, 0x15, 0x3c or 0x3d marks the 4x4 cells in the middle of the fort of team 0, 1, 2 or 3 (the computer's forts have two more cells below); a unit of another team on one, while that fort stands, calls the fort's routine with its own team |
| 0x11fb1, 0x120b4, 0x121b9, 0x122b7 | The fall of the fort of team 0..3: state 2, the falling fort + 1 at 0x10e933, the fall's step count at 0x103f68 set to 1, a record queued at 0x11d4d4; with more than two players its territory goes to the taker (0x9dc69, 0x2a950) |
| 0x1241f | In a single player game no fort falls while another's fall runs (0x103f68 nonzero); in a network game, none with fewer than two players left |
| 0x11dfa | `do_fort_sequence` (0x15634), in the per-step routine list, steps each queued fall through 0x127a6; when one ends a single player game, the level ends (0x1e4b45, then 0x198fe) |
| 0x127a6 | The fall, by step: on step 2, if the fort was the local player's, 0x4611b, else 0x46089; steps 15 and 16 run 0x129c6 and 0x12ab6 (effects, not traced); step 17 the fort is gone (state 0, 0x10e932 = fort + 1); step 170 the end |
| 0x4613e | After 0x4611b: one of the local player's units dies (0x60fe6) each step, until step 169 |
| 0x460ac | After 0x46089: 0x470f5 runs for the winner's units one at a time (a sample, not traced) |
| 0x123e0 | The fort's wall terrain 0x10 becomes 0x13 |

**Network fort falls:** `0x11ea5` allocates a per-fall record and
`0x11dfa` advances up to four independently. On its first update, the
multiplayer branch at `0x1284b` calls `0x19d9a`, which marks the defeated
team inactive, decrements the active-player word at `0x11d436` once, and
calls `0x60fe6` for every active unit of that team. A fall started with
more than two active players locates the fort territory with `0x9dc69`
and `0x2a950` plants a flag owned by the entering team. `0x1241f` rejects
new falls once fewer than two remain; `0x11dfa` ends the game when a queued
fall finishes and fewer than two remain. Open-rts queues concurrent
fort-owned fall timers, transfers the territory for a capture with more
than two standing forts, eliminates each defeated team on the following
fall update, and delays its local outcome until a fall finishes. It uses
the existing saved fort state and assigns a draw when simultaneous falls
leave no standing fort; native zero-survivor presentation is not established.
Counting forts assumes one fort per active team and does not model a team
without a fort. The original four-record capacity, ordering of simultaneous
captures and the exact flag allocation failure path are not reproduced.
`test_fort` covers cross-captures, parallel falls, territory transfer,
continuation with two survivors, local victory/defeat and save/load.
Inspect with `r2 -q -e bin.cache=true -c 'pd 55 @ 0x11dfa' -c 'pd 40 @
0x11ea5' -c 'pd 40 @ 0x19d9a' -c 'pd 15 @ 0x1241f' -c 'pd 35 @
0x12024' -c 'pd 45 @ 0x2a950' -c q data/Z/ZED.EXE`.
| 0x12606 | A gone fort draws from the world's second set of pieces (0x117de2 entries at +10: 1675, 2148, 2431, 2845, 2725) in the standing fort's layout |

The game steps at most 70 times a second, so a fall takes about 2.4
seconds. `games/z/p_fort.c` ports the single player rule.

## The computer player

Historical discovery notes; the marker/implementation distinction,
vehicle search and per-level destinations are corrected and traced in
[the 2026-10-18 findings](#cliffs-vehicle-objectives-and-per-level-computer-orders-2026-10-18).

These routines name themselves but are not traced: `attack_that_fort`
(0x9b26f), `send_robots_to_flags` (0x9b295), `recapture_lost_territories`
(0x9b513) and `check_defend_territories` (0x9b64c). The forts also build
robots (`ffacchoose_fort_unit_to_build`, 0x41627).

## Robots knocked down and killed

| Address | What it does |
|---|---|
| 0x58745 | Vehicle contact with opposing robots: one with +0x3a above 10 loses 10 and is knocked down (0x58910), the rest are killed (0x60fe6, then 0x61560 and 0x777d9 take it off the map and out of its group). Previously described as a blast; corrected by the action-9/10 dispatch trace below. |
| 0x58910 | Knockdown: action 0x17 (sprite 315) facing directions 6, 7, 0 and 1, else 0x2e (316); direction and frame reset |
| 0x61f43 | Actions 0x17 and 0x2e hold while a class-1 vehicle in the list at 0x18b81c is within 0x18 px, then become 0x18 (319..329) or 0x2f (365..375); the previous identification as an explosion list was wrong (see vehicle contact trace) |
| 0x61f94 | Actions 0x18 and 0x2f step a frame every second update; at frame 11 0x79049 stands the robot up in action 1 (ported in `games/z/p_knock.c`) |

The action table's 0x1a (304..314) is the robot sitting idle; 0x1b..0x1f
(2445, 2457, 2496, 2462, 2500) and 0x23..0x29 look like other idle antics.
Which routine draws a robot shot dead is not traced; `games/z` uses 290..295,
a robot bursting into bits and sparks, the only death-like run beside the
burning 167..183.

## The sprite list

Things to draw are 8-byte entries (u16 x, u16 y, u16 sprite, u8 palette and
draw routine, s8 y offset) at 0x24978, sorted by y (0x7d97e). The draw loop
(0x7da5d) adds the signed byte at +7 to y before drawing, so an entry sorts
by its y and draws at y plus that offset: `draw_flags` gives the flag
y + 32 and -32, and the shadow y - 16 and +16, which draws both on the flag
cell.

The game steps at most once per tick of a 70 Hz PIT (divisor 0x4295 at
0x702f5; main loop 0x49322), and many animations every second step.

## Random numbers

0x70d37 steps a 16-bit shift register at 0x103cdf with `rcr`/`rcl` (ported
as `next_random` in `games/z/w_cliff.c`). The game also records each call
for its network desync log. Network games reset the seed to 0x3039 at
0x49c77; single player does not reset it.

## Strings worth knowing

| Address | Contents |
|---|---|
| 0xe5976 | Object type names ("Land Mine", "Jeep", "Cactus (Des)"...) |
| 0xe6120 | Building type names |
| 0x117b7e | `sprites.rsc` plus `fsprites`, `gsprites`, `ssprites`, `isprites` (probably the French, German, Spanish and Italian sets) |
| 0x117c14 | Level file name templates (`map.map`, `robots.dat`, `CPUplr00.dat`...) |
| 0x1263ca | Unit names in several languages |

## Not decoded yet

- How the fort releases the starting robots (`do_fort_sequence`), and how
  the computer's CPUPLRnn.DAT groups are chosen and owned.
- The grenade burst's sprites, radius and damage per unit; the throw's
  range limit; driver ejection (0x7d0a2, 0x648e2).
- The crane's hook (0x7eaad reads its second offset through a pointer
  scaled as an index), the tank drivers' heads (0x7eccf, sprites from
  1464), fire truck and truck drawing, the robots' other actions (the shot
  death among them) and how robots notice enemies. Most unit and
  ROBOTS.DAT combat fields are now decoded ("Unit statistics" below);
  robot +0x24, weapon +0x21/+0x24 and body +0x18/+0x19 remain unknown.
- Per-team terrain rows and the other unit classes' tables.
- The byte per sprite after the SPRITES.RSC offsets, and each sprite's row
  bytes.
- `BRIDGEnn.DAT`, the computer player settings in CPUPLRnn.DAT, `MULT.DAT`,
  the five unknown bytes of each object record.
- `DOOR.PAC` members and the `BOTTOM` members of `HEADFX.PAC`.
- Robot hospital and ICBM launcher sprites (no retail level uses them).
- What each fort and factory manufactures and how long it takes
  (`do_robot_factory`, `do_tank_factory` and the fort's sequence);
  `games/z/products.inc` is authored, as is the speed-up from held
  territories.
- Audio sample rates and the front end. The T, D and Z buttons' handlers,
  the face animation sequences and the native production catalog/timing
  remain unported. The window drawing and panel coordinates were traced
  below; the earlier layout-by-eye is superseded.

## Building windows and sidebar correction (2026-10-15)

Static analysis only; the retail executable was not run. Fingerprints (SHA-256):

```
ZED.EXE      3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676
SPRITES.RSC  56b79cfaf489bdbcd9fd658c583d01ed31dd4e7b8575042b4fd8c216a3f5f6e8
SHEADFX.PAC  b923bc9460b1b60a138b83e810332b63c6c05ad893300d0302661e321ee91710
```

The Watcom/LE fingerprint and mapping above still apply. `r2` was unavailable
on this host. A scratch C loader applied the LE type 7/8 relocations and used
Apple's `libLTO` disassembler (`lto_initialize_disassembler`, `LLVMCreateDisasm`
with `i386-unknown-unknown`). The analysis output stays under ignored
`reverse/z-ui/`. No Python tooling was introduced. Addresses below are relocated
image addresses, not file offsets. With an LE-aware disassembler, inspect
`0x24ce0`, `0x25d89`, `0x25edd`, `0x25fbf`, `0x2638c`, `0x2cc7f`, `0x2c880`,
`0x32713`, `0x345b0` and their callees to reproduce the instruction evidence.

### Confirmed: the production window

The named per-frame `draw_building_box` marker at `0x161e6` calls `0x24ce0`.
The routine requires the active building pointer at `0x12e9a8`, checks that
the linked territory's team is the local player, and draws production controls
for building types 1 (robot factory), 2 (fort) and 4 (vehicle factory).
This corroborates showing the window only for the player's live producers.

`0x25fbf` draws **SPRITES.RSC 4694**, a 112x80 frame; this is independent of
the HEADFX/SHEADFX sidebar picture lists. All offsets here are relative to
that frame's top-left:

| Routine | Native artwork | Position / behavior |
|---|---|---|
| `0x25edd` | 4695 robot / 4696 fort / 4697 vehicle factory title | (8,6) |
| `0x25ffd` | 4699 select / 4700 building / 4701 placing status backgrounds; 4712..4714 their lettered versions | (64,19); the original alternates versions using its tick bit |
| `0x25e3c` | 4702/4703 Cancel, 4704/4705 OK; 4718/4719 Place when placing | (67,47), (67,62) |
| `0x25e8e` | 4706/4707 up, 4708/4709 down | (50,21), (50,64); only while no product is running |
| `0x25d89` | 4710 green meter, 4711 yellow overdraw | (53,21), clipped from its top by elapsed production's 37-pixel travel |
| `0x25fbf` | 1889 preview background | (6,22), 48x37 |
| `0x2572b` | Product name from the word table at `0x12eccd` | (3,62), 48x8 |
| `0x26129`, `0x2638c` | RSC small font 4722 onwards | Time at (92,35), `m:ss`, saturating at 9:59 |
| `0x25f1a` | Same small font | Building health at (89,6) when full; (91,6) when damaged, plus native damage shading |

The health field uses palette index 121 to shade its top `10 - health/10`
rows over a 19-pixel width, exactly as `0x25f1a`. The small-font renderer
at `0x5c684` subtracts 32 from the requested font base 4722 and adds
the character code; English uppercase/numeric advances are bytes at `0x148c46`.
This is a separate font from CHARS.BIN. Its advances keep the time inside the
small space following the frame's authored “Time” label.

`0x12ecb9` lists production group IDs; parallel u16 entries at `0x12eccd`
give the name sprites. Resolve groups through ROBOTS.DAT's 82-byte records
and their first robot's weapon type, rather than treating group IDs as unit
types. In weapon-type order 0..18 the verified labels are
`803,808,792,791,796,800,802,793,805,787,807,801,799,798,806,804,unknown,795,789`.
The unlisted Truck is not a product in our catalog.

`0x25977` tests Cancel at (67,47), OK at (67,62), arrows at (53,21)/(53,65),
and the preview box at (6,22). Cancel's `0x25c5f` sends a stop command when
production is running; otherwise it closes. OK's `0x25b3d` starts the chosen
product or closes an already-running window. Arrow routines `0x25ceb` and
`0x25d3a` refuse changes while running. Our widget hitboxes use the complete
authored button extents, and closing clears the building selection so a
second world click can reopen it.

`0x24ffc` anchors the window at the building's native (x,y) minus (96,48).
`0x24e72` recomputes its screen location as the camera moves. Retail can
leave the window partially outside the viewport; our resizable-window policy
clamps it to keep controls reachable. This clamp is engine behavior, not a
retail coordinate correction. The original supports dragging the frame
(`0x25a74`); the input bounds and button exclusions are traced below. The Z
HUD now routes clicks in the remaining frame area to its drag behavior. It
still keeps the moved window inside the viewport under the engine's resizable-
window policy.

### Confirmed: sidebar coordinates and portrait composition

The high-resolution branch at `0x2cc7f` initializes byte offsets into the
96-wide sidebar and 544-wide bottom bar. Dividing by the native row stride
gives these positions:

- Clock: one hours digit (26,4), minutes (50,4), seconds (74,4).
  `0x2f490` draws the hours remainder only; `0x2f45a` draws two digits with
  ten-pixel advance, even though each source cell is twelve pixels wide.
- Weapon / vehicle hardware panel: (0,144); grenade (26,186), grenade count
  (56,188); name (0,122), weapon label (0,228).
- T/D/Z buttons: (6,262), (36,262), (66,262), from `0x32713` onwards.
  `0x32513` draws directly into the panel; extra black slot pictures should
  not be placed behind these authored button images.
- Bottom percentages: (130,10)/(278,10) for two sides;
  (130,10)/(232,10)/(334,10) for three; and
  (130,10)/(204,10)/(278,10)/(352,10) for four.
  Bars start 22 pixels after each number. `0x31fc2` saturates at 99;
  wrapping 100 to 00 is wrong. Sources 67..69 are 80 pixels wide, 70..73
  are 54, 74..78 are 40 (team colors in order, then the empty bar).
  Do not crop an 80-wide team's
  artwork to stand in for a different-sized authored bar.
- Radar: `0x345b0` uses 86x104, at (6,288), and shrinks/centers the map
  preserving aspect ratio. The old (4,296), 92-square viewport overwrote
  the frame and distorted the map. The native output does not establish
  our current radar terrain sampling, tint or fog rules; those remain
  reimplementation behavior.

`0x2c880` decodes the packed portrait pose. `0x2c30c` gives the neutral pose
as **0x000f**: head 1, mouth 4, eyes 20, shoulders 0, no hands. The x/y
tables start at `0x1311fa`; each coordinate doubles with SHEADFX. In face
order Grunt, Tough, Pyro, Sniper, Psycho:

| Piece | Half-resolution coordinates |
|---|---|
| Head 1 | (4,3) for all |
| Shoulders 0 | (2,26), (2,21), (2,23), (2,21), (2,23) |
| Mouth 4 | (15,16), (15,16), (15,15), (15,16), (15,17) |
| Eyes 20 | (11,8), (11,8), (11,7), (11,8), (11,9) |

`0x2c131` copies the composed buffer from source row 4 to panel (2,42).
Do not center head cell 2 alone: it is a complete alternate face but omits
the shoulders. **Disproven during this investigation:** cells 31/32 are
helmet tops; the assets show hands, and pose bits 2..3 >= 2 suppress them.
Swapping the mouth/eye tables also creates an obvious hole and misaligned
eyes. Static neutral portraits are now used; native speech/blink/reaction
pose sequences remain unported. Friendly vehicles without an explicit
recorded driver use a Grunt portrait (an engine fallback), while known
drivers retain their own face type.

`0x2dbc6` and the high-resolution table at `0x13eb0c` place vehicle art
98..109 in the **lower hardware panel**, over background 113, with the
driver's portrait above. In picture order the top margins are
`8,8,10,4,10,2,16,6,2,10,8,2`. The previous implementation put these
96-wide hardware pictures into the portrait window. Blank/non-unit
selection no longer draws invented ownership or building-name labels.

### Verification and remaining differences

```
make
env SDL_VIDEODRIVER=dummy make test-z
env SDL_VIDEODRIVER=dummy build/bin/z --check
env SDL_VIDEODRIVER=dummy build/bin/z data/Z LEVEL01/LEVEL01.MAP --screenshot /private/tmp/z-hud.bmp
env SDL_VIDEODRIVER=dummy OPEN_RTS_Z_UI_SHOTS=/private/tmp build/bin/tests/z/test_hud
```

`test_panel` checks native artwork dimensions. `test_hud` checks both 1x
and 2x layouts, pressed artwork, aspect ratio, production/cancellation,
same-building reopening, enemy selection, all five portrait sets and the
vehicle panel. Its optional BMPs show idle/running windows and sidebars.
The final full build passed, all 23 Z tests passed, and the headless smoke
check loaded LEVEL01's 512 terrain tiles and 99 units. The network-menu
test required permission to bind a temporary localhost port; it passed
outside the restricted network sandbox.
Temporary diagnostic logging printed producer ID, chosen product, queue
state, popup bounds and radar bounds; it was removed after verification.

This ports the retail window artwork/layout and its basic control flow,
not the complete factory simulation. Product availability, manufacturing
times, territory acceleration and the preview's animation/orientation
still follow the existing engine implementation. Repair/radar structures
do not acquire invented production controls. Gun placement, star ratings,
UI status flashing and speech animation remain unported.

### Production window dragging (2026-11-13)

The retail mouse dispatcher `0x695b7` first bounds a click against the
production frame at `0x1f3d4c/0x1f3d50`, with inclusive offsets `x=0..0x70`
and `y=0..0x4e`, through `0x28369`. The nested handler `0x25977` subtracts
that origin and checks Cancel/Stop at `(67..105,47..61)`, the two arrows at
`(53..61,21..28)` and `(53..61,65..72)`, and the preview at `(6..49,22..59)`.
Clicks in the frame that do not take one of those handlers fall through to
`0x25a74`. That routine records the initial pointer and starts the drag; the
in-level pass calls it again while drag flag `0x12ec75` is set (`0x68c20`), and
`0x25a5a` clears the flag after the mouse button is released. The traced
left/top/right/bottom offsets are therefore sufficient to derive the frame's
drag hit region; the remaining uncertainty is how retail behaves at viewport
edges, where open-rts applies its existing clamp.

The Z HUD models the inclusive native bounds in its half-open rectangle
representation, sends the native controls and preview region to their own
handlers, and uses the unclaimed frame area as the drag target. A click inside
the preview keeps its existing start/place action. Dragging moves the frame
and all control hitboxes together; its displacement is kept relative to the
producer anchor recomputed by `0x24e72`, so camera movement continues to move
the window with its producer. The viewport clamp remains engine UI policy.

`tests/z/test_hud.c` sends mouse down, motion, and up at both 1x and 2x UI scale
from unclaimed frame area, confirms a click-and-drag over a hidden product arrow
does not move the frame while production is busy, and checks that controls move
by the same logical offset. Reproduce with
`make build/bin/tests/z/test_hud` and `env SDL_VIDEODRIVER=dummy
build/bin/tests/z/test_hud`.

## Production preview portraits and complete vehicles (2026-10-15)

Static analysis used the same ZED.EXE and SPRITES.RSC fingerprints and
Watcom/LE mapping recorded above; retail execution was not needed. The
additional native portrait archive is:

```
HEADFX.PAC  ae4c3eb0c2bc5999b19fab62c207e1b5b5b8e5a6fb7384810dc87edff5bc9a27
```

**Confirmed:** `0x257b7` resolves the chosen production group through the
82-byte group, 44-byte robot and 42-byte weapon records. The table at
`0x12e9cc` selects the hardware preview path (`0x26452`) when nonzero;
otherwise `0x258d5` takes the first robot's face byte at robot offset 35
and renders a portrait. Robot previews are not standing world sprites.
`0x258d5` temporarily selects the low-resolution head set through
`0x2bf7c`, calls `0x60307`, then draws its generated sprite at popup
**(5,21)**. `0x60307` reads the 48-wide composed HEADFX buffer starting
at **row 1** and packs **48x38** pixels into the native planar format.
The frame strip **SPRITES.RSC 4717** follows at **(50,20)**. HEADFX.PAC's
HEADBIT0..4.DAT supply the five face sets and HEADBACK.DAT the six
48x40 backgrounds. The neutral pose uses the same head, mouth, eyes and
shoulder coordinates as the sidebar, without SHEADFX's doubling.

**Confirmed:** hardware preview routine `0x26452` prepares a temporary
unit, applies coordinate pairs from `0x12ea2c`, and dispatches through
`0x7e2d7`/`0x7da4f`. Its vehicle path thus uses the native multipart
unit rendering, including turrets. It does not draw a hull image alone.
The earlier popup implementation's use of only the spawn-state sprite
was incomplete. Its centering also used the shared all-directions,
animation-and-wreck canvas rather than the current pose's native parts.

**Implementation consequence:** the HUD now owns both native portrait
resolutions and shares neutral-pose composition. Vehicle loaders retain
each composed pose's rectangle union from native source dimensions and
part offsets; pixels, ground points and turret mounts are unchanged.
The popup combines hull and turret using that mount, then centers the
union in its 48x37 viewport. This centering is the requested engine
behavior, not a claim to reproduce the retail offset table. Native
preview rotation, animation and speech remain unported; the current
engine keeps its static south-facing vehicle and neutral face policy.
Laser retains the existing Grunt-face fallback; no separate Laser face
set was discovered.

Verification: `test_hud` checks reviewed LEVEL01 indexed-pixel fixtures
for all 13 products at 1x and 2x, including all six robot products and
all three tanks. `test_panel` checks both archives' dimensions. Optional
`OPEN_RTS_Z_UI_SHOTS=/private/tmp` writes each product popup for review.
Temporary diagnostics confirmed the old hull canvas/ground/mount values
(Light 36x32 / (19,14) / (5,0); Medium 34x32 / (16,15) / (2,7);
Heavy 34x34 / (16,16) / (2,2)); they were removed after verification.
Reproduce the instruction evidence with an LE-aware disassembler at
`0x257b7`, `0x258d5`, `0x26452`, `0x60307` and `0x2c880`.
The full `make` passed without warnings, all 23 Z tests passed (the
localhost network-menu check needed an unrestricted retry), and the
headless check/screenshot loaded LEVEL01's 512 tiles and 99 units.
All 13 captured product popups and the full-level screenshot were
visually inspected.

## Production availability thresholds (2026-10-15)

This investigation answers why "Virgin Soldiers" offers only Grunt,
Gattling (the native spelling) and Jeep. Static disassembly used the same
Watcom/LE mapping, ZED.EXE fingerprint and C/libLTO fallback described
above. No original executable was run. Additional SHA-256 fingerprints:

```
ROBOTS.DAT           7a9e251c02178c270a5723614e9432506d359a0ca7cd85bb04240005c42026be
LEVELS.DAT           7a934e1dd7872ad0ac86d29551e6fbff133bf0a71c3d5a86f7803afeeecd00e7
LEVEL01/BUILD01.DAT  aa786c00888ec671d3c4fe75d9b5df27a97288c05cf6cd0d4dbd2d8c1038688b
```

### Confirmed: product requirements and a producer's rating

There is no bitmask in the controlling single-player selection path.
Availability is determined from each producer's live u32 rating at building
record **+0x0c**, compared with the chosen ROBOTS.DAT group's minimum.
The popup's forward/backward selectors are:

| Producer native type | Forward / backward routine | Group byte read |
|---|---|---|
| 1, tank factory | 0x25231 / 0x252ee | +73 (0x49) |
| 4, robot factory | 0x253af / 0x25464 | +74 (0x4a) |
| 2, fort | 0x25622 / 0x25519 | +75 (0x4b) |

The choice of routine is visible at `0x25d09` and `0x25d58`. A group
record starts at `ROBOTS.DAT + 18000 + group * 82`. The selectors:

1. Reject a zero minimum byte.
2. Multiply that minimum by **1000** and reject it when greater than the
   producer's u32 at +12.
3. Require the group's byte 0 to be nonzero and its first u16 member at
   +28 to differ from 0xffff.
4. Resolve that member through the 44-byte robot record, weapon index
   at robot +34, then the 42-byte weapon record at file offset 22000.
   Weapon +1 is the class used to restrict the producer family.

Tank factories accept weapon classes `{2,1,8,7,4,9,5,6,11,10,12,13}`;
robot factories accept `{0,17,18,3,15,16,2,4,5,6}`. Forts accept their
union. In particular, a robot factory can produce guns: it is not a
robots-only producer. The common chooser at `0x2512c` / `0x25194` walks
the group list at **0x12ecb9**; in single player the valid indices are
0..16, giving these group IDs in order:

```
10, 0, 14, 8, 2, 6, 3, 4, 17, 18, 11, 13, 7, 1, 5, 9, 16
```

Fire Truck follows at index 17 and is outside that single-player cycle;
Truck is absent and has all three requirement bytes zero. Neither should
be added to the single-player options merely because its group is active.
The chooser also has a separate multiplayer bound; multiplayer policy was
not fully traced in this investigation.

Verified retail requirements, in threshold units (multiply by 1000;
**0 means unavailable**, not free access):

| Group | Product | Weapon index | Tank factory | Robot factory | Fort |
|---|---|---|---|---|---|
| 10 | Gattling | 11 | 1 | 1 | 1 |
| 0 | Gun | 0 | 2 | 3 | 2 |
| 14 | Howitzer | 12 | 3 | 5 | 4 |
| 8 | Missile | 9 | 5 | 0 | 5 |
| 2 | Grunt | 2 | 0 | 1 | 1 |
| 6 | Psychos | 7 | 0 | 2 | 2 |
| 3 | Tough | 3 | 0 | 3 | 2 |
| 4 | Sniper | 4 | 0 | 3 | 3 |
| 17 | Flamer / Pyros | 17 | 0 | 4 | 4 |
| 18 | Laser | 18 | 0 | 5 | 5 |
| 11 | Jeep | 13 | 1 | 0 | 1 |
| 13 | APC | 10 | 3 | 0 | 3 |
| 7 | Light | 8 | 1 | 0 | 2 |
| 1 | Medium | 1 | 2 | 0 | 3 |
| 5 | Heavy | 5 | 4 | 0 | 5 |
| 9 | M. Missile | 6 | 5 | 0 | 5 |
| 16 | Crane | 15 | 5 | 0 | 5 |

### Confirmed: ordinary factories versus forts

The ordinary factory's rating comes directly from its 80-byte BUILDnn.DAT
record at **+12**. Every active robot factory in BUILD01.DAT (record
indices 0, 2, 5 and 6) contains **1000**. BUILD02.DAT already demonstrates
variation within a level: robot factory record 4 contains **2000**, while
its other robot factories and tank factories contain 1000. Thus a single
level-wide allowed-product mask would lose real differences between
capturable factories.

Forts are different. `0x136c1` / `0x136d3` call `0x4ee67` to construct
fort building records from the map markers. At `0x4ee94`, that routine
reads the low byte of the u16 at **0x12d789 + level_number * 2**,
multiplies it by 1000 and writes building +12. The startup code at
**0x4735a..0x4751b** initializes this table. Reading only its on-disk
image is misleading: entries 1..20 initially contain zero and are
assigned by startup instructions. Their zero image contents do not mean
those forts lack production.

The initialized table, indices 0..50, is:

```
0,
1,1,1,1, 2,2,2,2, 3,3,3,3, 4,4,4,4, 5,5,5,5,
5,4,5,4,5,3,4,4,5,5,5,5,3,3,4,5,5,4,5,3,2,3,4,5,5,5,5,2,2,3
```

For the regular first twenty campaign missions this means fort ratings
1000 in missions 1..4, 2000 in 5..8, 3000 in 9..12, 4000 in 13..16,
and 5000 in 17..20. This is an executable-owned campaign table;
LEVELS.DAT's twelve starting groups are an army roster, not the build
catalog. The 10000 values at LEVELS.DAT +0x7c/+0x80 instead feed
`0x4ec4a..0x4ecc2` and fort hit-point globals; they are not technology
ratings (the arithmetic rounds their low-word values to multiples of 9).

### Verification, implementation consequence and remaining work

A focused scratch C check read the original ROBOTS.DAT and BUILD01.DAT,
walked the 17 verified production groups, and asserted:

- Fort rating 1000: exactly groups **10, 2, 11**, weapon indices
  **11, 2, 13** — Gattling, Grunt, Jeep.
- All four level-1 robot factories have rating 1000 and accept exactly
  groups **10, 2** — Gattling, Grunt.

The check passed. Raw values can be reproduced without the scratch tool:

```sh
# First factory's u32 rating (1000); repeat at 80*record + 12.
od -An -t u4 -j 12 -N 4 data/Z/LEVEL01/BUILD01.DAT
# Grunt group: bytes +73..75 are tank=0, robot=1, fort=1.
od -An -t u1 -j 18237 -N 3 data/Z/ROBOTS.DAT
# Gattling: tank=1, robot=1, fort=1.
od -An -t u1 -j 18893 -N 3 data/Z/ROBOTS.DAT
# Jeep: tank=1, robot=0, fort=1.
od -An -t u1 -j 18975 -N 3 data/Z/ROBOTS.DAT
```

Reproduce the control flow using an LE-aware disassembler at `0x2512c`,
`0x25231`, `0x253af`, `0x25622`, `0x4735a`, `0x4ee67` and the data
at `0x12ecb9`. Discovery outputs remain under ignored `reverse/z-ui/`;
the useful results and rejected hypotheses are preserved here.

**Engine mismatch at the time of investigation (corrected below):** `Z_ProductsFor` used a hardcoded family mask
without the native thresholds, and `G_ModelProducerHasTech` always returns
true. `products.inc` omitted all four guns and incorrectly excluded them
from robot factories. Correct implementation must carry each producer's
rating, read the appropriate group requirement, and enforce the same check
in UI, direct production orders and computer-player decisions. It must
also expose the four gun products. This investigation changes documentation
only; runtime availability is not corrected yet.

Gun manufacturing must retain its separate placement behavior: `0x42044`
checks the weapon class through `0x142de6` and branches to the
`bnrplace_made_gun` path at `0x4209f`, calling `0x430b2`. Treating a
finished gun as an ordinary vehicle leaving a factory door would be a
separate, unverified behavior change. That placement path remains unported.

Timing was examined only far enough to reject another tempting shortcut:
`0x98acc` computes a group's stock value from its members and weapon
properties, using weight tables selected through `0x152a78` and
`0x152ac4`. The pointed-to weights are zero in the static image and
require runtime initialization; static zero weights do not establish
instant production. `0x41a69` / `0x41afc` scale the stock by 221 and the
speed setting at `0x103d81`; `0x422a7` incorporates health and territory
rate. `0x42405` computes that territory rate as
`floor(floor(100 * held / total) / 4) + 1`, which differs from the engine's
current linear double-speed-at-all-territories rule. These timing formulas
and weight initialization need a dedicated port; no new delay constant or
runtime balance change was introduced here. Live rating upgrades, gun
placement details and multiplayer availability remain unverified.

### Implementation: native availability and the missing gun products

The runtime now carries building +12 in `mobj_t.z.rating`, includes it in
the game-field consistency hash/save record, and preserves the loaded
ROBOTS.DAT under the active level's native-data owner. Starting armies
and production borrow the same checked records. There is no second
requirements table or second roster read. BUILDnn.DAT supplies ordinary
factory ratings; the verified campaign table supplies fort ratings.

The catalog follows the 17 native single-player group IDs in order.
`G_ModelProducerHasTech` enforces group enablement, checked first-member
resolution, native weapon classes, a nonzero requirement and the exact
`minimum * 1000 <= rating` boundary. Popup enumeration, model availability,
direct build commands and the existing AI all reach this one check.
Fire Truck and Truck remain outside the single-player catalog. Capturing
an ordinary factory preserves that particular factory's rating.

The four missing gun products are selectable and manufacturable. A
completed gun waits in the producer's existing production record using
the shared release lifecycle. The authored Place button (4718/4719)
and placing status (4714) become visible, and the shared menu target
mechanism requests a world location. Escape cancels targeting while
retaining the gun; Cancel discards the producer's production. A validated
TC_CONSTRUCT command consumes the stored gun, allocates an ordinary mobj
and restarts the producer. Other players, incorrect product IDs, occupied
mounts and foreign-territory targets cannot bypass the checks.

**Confirmed additional placement evidence:** `0x4e6b7` aligns the target
to a 16-pixel cell and compares its territory with the selected producer
territory. Its fort area is 144x144; `0x4e676` chooses a mount with the
x=64 split and y<31 / y<=80 / y>80 bands. Left top/middle/bottom use slots
3/5/0; right top/middle/bottom use 1/4/2. The coordinates are the existing
six native offsets at 0x145088 (already used for starting guns). Turning
guns subtract (2,8), whereas the Light Gun does not. `0x4e8be` rejects
overlap with existing guns; `0x4e99c` checks building rectangles. The
normal-ground branch also calls terrain/occupancy checks before returning
an acceptable location. The terrain table at 0x11582d allows IDs
`0,8,10,22,30,31,45,53,54,55,59,62,63,64,65,66`; other entries are nonzero.

The implementation uses those fort sectors/mounts, the terrain table's
allowed IDs over a 2x2 placement and checked overlap with live engine
footprints/native unit rectangles. Roof positions use the same raised
representation as starting guns. A robot factory can place on a friendly
fort in the same territory. The existing computer-player scheduler places
finished guns with these same checks; its later native-priority correction
is described below. No branch depends on the local console player,
preserving lock-step behavior.

**CPU placement priority, implemented with engine validation:** `0x430b2` calls
`0x9df4f` for the single-player CPU. When the territory record +0x18 bit 0
is set, that routine first probes six fort mounts using the level-indexed
six-byte sequence at `0x11d1a3`, the permutation at `0x11d299`, the mount
offsets at `0x145088`, and `0x4e8be`. This order is a separate table from
the player starting-gun table at `0x11d0ad`. Otherwise, or if all six
mounts fail, `0x9e1ab` scans the territory's min-inclusive/max-exclusive
rectangle in row-major order for the first usable terrain marker, checking
classes 0x2d, 0x35, 0x36 and 0x37 in that order. A successful search
clears that marker to its high bit immediately, even when the caller later
continues to another marker class. After each success `0x9e048..0x9e0d9`
uses `(0x70d37() & 127) < [0x208120]` to stop; otherwise the last successful
candidate wins. `0x982c8..0x982ff` sets that threshold to the CPU's
effective intelligence, including its separately documented boost. No
successful candidate makes the routine return carry instead of falling back
to arbitrary ground. `0x9e13c..0x9e14a` subtracts (12,12) from the chosen
point, then another (4,4) for weapon classes other than 2. The marker scan
validates the marker point through `0x4e6b7`, which has a separate fort
snapping path, before the final spawn conversion.

The engine now uses the level's CPU mount order, then searches and consumes
the four classes in that sequence using its saved and hashed AI random
stream. It validates the marker point with its existing `Z_GunPosition`,
then applies the native sub-cell origin to the spawned ground gun. The
random stream is separate from retail's global stream. The engine uses an
owned fort object in the producer territory and its existing placement and
collision checks; their exact native equivalents and marker points that snap
to a fort are not fully reproduced. It also rejects a ground gun whose
post-conversion sprite footprint leaves the map or overlaps another selectable
object; native behavior for the shifted footprint has not been established.
Its product handoff timing is also an
approximation. `test_production` covers level-1 fort order, missing markers,
all four marker classes, early stopping, Light Gun and turning-gun origins,
and a save/load before placement. Inspect with `r2 -q -e bin.cache=true
-c 'pd 110 @ 0x9df4f' -c 'pd 36 @ 0x9e1ab' -c 'pd 30 @ 0x9e0f7' -c
'pd 25 @ 0x982c8' -c 'px 36 @ 0x11d1a3' -c q data/Z/ZED.EXE`.

**Explicit engine policy:** production holds one completed gun at the
head of the shared queue until placement. Retail `0x4317f` instead shifts
four built-list bytes at building +75..78, and retail AI `0x9df4f` has
additional placement priorities and random choices. At the time of this
investigation the engine did not reproduce that four-gun storage or those
AI priorities; storage is now implemented as described below. Mobile-unit
manufacturing times and their existing linear territory acceleration are
preserved; only the newly introduced gun timers use the native stock/rate
calculation described next. Live technology upgrades and multiplayer
catalog bounds remain outside this availability change.

#### Corrected: zero static weights are loaded from MULT.DAT

The previous unknown about zero stock weights is resolved. `0x4f694`
loads the file selected by LEVELS.DAT +0x6f (MULT.DAT in the retail levels)
into **0x152b10..0x152d83**, exactly **628 bytes**. The pointer tables at
0x152a78 (robot weights) and 0x152ac4 (weapon weights) point inside this
loaded block. The zero executable image is not the active weight data.
Additional SHA-256 fingerprints:

```
MULT.DAT              b71e60b739b512697c9eb95f91f23443724945bfacbe865a4a916a7729b1d396
LEVEL01/CPUPLR01.DAT  f745ecbe54147c82fc1d6edd2251113d395949e00161f4197d0f5debf92f8a3b
```

A scratch C evaluator applied those pointers after copying MULT.DAT to
0x152b10 and followed the unsigned integer arithmetic of `0x98acc`:
for every member of a production group, average the applicable weighted
robot fields (+28,+29,+30,+31,+32,+33,+36); average applicable weighted
weapon fields (u16 +2, byte +4, +5*25, +32,+34,+35,+36*8,+37,+38,+39),
skipping any weight 0xff; multiply the weapon average by weight +10,
then add the robot average. Sum those member values for the group.
The resulting new gun stock literals are:

| Native group | Product | Stock |
|---|---|---|
| 10 | Gattling | 1468 |
| 0 | Gun | 1746 |
| 14 | Howitzer | 2610 |
| 8 | Missile | 3451 |

These are authored C configuration literals, consistent with the project's
rule against loading native unit balance tables at runtime. Inspect
0x98acc..0x98d55 and the two pointer tables against the original ROBOTS.DAT
and MULT.DAT to reproduce them. Scratch evaluation of the remaining groups
also produced 1062 for Grunt, 1826 for Tough, 2244 for Sniper, 1482 for
Psychos, 2436 for Flamer and 2716 for Laser; those values do not replace
the existing engine's mobile-unit timers in this change.

**Confirmed speed correction:** global 0x103d81 initially contains 8,
but `0x9d81b` replaces it from CPUPLR offset **0x8a2** (2210). LEVEL01's
value is **10**. Using the static initial 8 would therefore give the wrong
mission timing. The new gun timer's base is
`floor(stock * 221 / level_speed)` native ticks, converted to milliseconds
at **17 Hz**. `0x41a69` / `0x41afc` establish the stock scaling and
`0x26129` the 17-tick time conversion. Territory rate is
`floor(floor(100 * held / total) / 4) + 1`; `0x422a7` multiplies that by
`floor(100 * hp / max_hp)` and divides by 100. The timer and popup time
estimate apply the same rate. A near-destroyed building whose rounded
rate is zero stalls rather than continuing at full speed.

Reproduce the raw speed value with:

```sh
od -An -t u1 -j 2210 -N 1 data/Z/LEVEL01/CPUPLR01.DAT
wc -c data/Z/MULT.DAT
```

Focused verification now covers exact level-1 fort/factory choices;
level-2 factories with different ratings; tier boundaries at 1999/2000;
zero minimums and inactive groups; fort ratings and unlock counts in
missions 1,5,9,13,17,22,26,33; blocked model/direct build commands;
Gatling's stock/speed timer; stored-gun cancellation, owner/product/territory
validation, occupied mounts, native roof placement and AI placement.
`test_hud` checks all 17 preview pixel fixtures at 1x/2x and the Place,
Escape and world-target flow. Temporary diagnostics printed producer ID,
rating, group, resolved type, minimum and permission result, and were
removed after confirming the exact first-level restrictions.

Final verification: full `make` completed without warnings; all 23 Z tests
passed, with the network-menu test retried outside the network sandbox to
bind its temporary localhost port. A final focused production rerun also
verified that a zero rounded health rate stalls the new gun timer. Headless
`--check` and `--screenshot` loaded LEVEL01's 512 tiles and 99 units.
All 17 preview captures, the completed-gun Place window and the full-level
screenshot were visually inspected.

## Native production timing for all units (2026-10-15)

This follow-up supersedes the earlier implementation decision to preserve
mobile-unit timers and linear territory acceleration. Robots, vehicles and
guns now use the same verified native stock, level-speed and health/territory
calculation. The earlier gun-only timing implementation also missed flagless
territories; that denominator is corrected for every product.

**Provenance:** the same local ZED.EXE, ROBOTS.DAT, MULT.DAT and
LEVEL01/CPUPLR01.DAT fingerprints recorded above. ZED.EXE SHA-256 remains
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
No original executable was run. The documented scratch C LE relocation loader
and Apple libLTO instruction decoder were used because r2 is unavailable;
C evaluation of ROBOTS.DAT with the loaded MULT.DAT weights reproduced the
following stock values. The native algorithm, weight tables, field offsets
and loaded weight-block span are documented in the preceding section.

| Group | Engine product | Native stock |
|---|---|---|
| 10 | Gatling | 1468 |
| 0 | Light Gun | 1746 |
| 14 | Howitzer | 2610 |
| 8 | Missile Gun | 3451 |
| 2 | Grunt | 1062 |
| 6 | Psycho | 1482 |
| 3 | Tough | 1826 |
| 4 | Sniper | 2244 |
| 17 | Pyro | 2436 |
| 18 | Laser | 2716 |
| 11 | Jeep | 1250 |
| 13 | APC | 1820 |
| 7 | Light Tank | 2152 |
| 1 | Medium Tank | 3380 |
| 5 | Heavy Tank | 4124 |
| 9 | Mobile Missile | 4780 |
| 16 | Crane | 2011 |

**Confirmed common timer:** `0x41a69` and `0x41afc` call `0x98acc`, multiply
its stock by 221 and divide by global `0x103d81`. The latter is installed
from CPUPLR +0x8a2, so LEVEL01 uses 10 rather than the executable's initial
8. The resulting timer units use the display's divisor of 17 (`0x26164` to
`0x2616c`). In the shared engine, the base duration is therefore
`floor(floor(stock * 221 / speed) * 1000 / 17)` milliseconds. Preserve that
order: at speed 20 Jeep is 812470 ms, rather than half its speed-10 value
of 1625000 ms. Balance values are authored C literals in `products.inc`;
there is no runtime extraction of unit statistics or a second seconds table.

**Confirmed territory denominator:** `0x42405..0x42437` walks all 64
30-byte records at `0x18cadc`. Each record whose signed first word is
nonnegative contributes to the denominator, regardless of options +0x18
or whether a flag was planted. Matching team byte +8 contributes to the
numerator. It calculates `floor(100 * held / total)`, shifts right two,
then adds one. LEVEL01 has **nine** active records but **eight** flags:
record zero has team 4 and options 0x83 (no flag). The initial teams have
one territory each, with seven neutral. The healthy player rate is thus
**3**, not the **4** produced by counting only flags. Capturable territories
use their flag's current owner in the engine; flagless ones use the native
record's owner. Counts are a temporary borrowed view, with no new persistent
ownership or timer state.

**Confirmed health rounding and common use:** `0x422a7..0x422ce` and
`0x422cf..0x422f6` first calculate `floor(100 * hp / max_hp)` using building
+28/+26, select the territory's team's rate through building +30 and team
byte +8, then calculate `floor(health_percent * territory_rate / 100)`.
Robot factory `0x41206`, fort `0x417d0` and tank factory `0x428fa` all call
`0x422cf`, explicitly skipping work when it returns zero. With one of nine
territories, full health gives rate 3; 999/1000 health gives 2; 670/1000 gives
2; 669/1000 gives 1; 340/1000 gives 1; 339/1000 gives 0. These two integer
rounding steps must not be replaced by a single fractional multiplier.
Eight of nine territories gives rate 23 at full health and 11 at half;
all nine gives 26. Neither a capture nor a health change resets work already
done. A zero rounded rate stalls; regaining health or territory resumes it.

**Confirmed popup behavior:** `0x26129` divides remaining timer units by
rate and then 17, truncating seconds. Busy timers no longer round up a
partial second. A zero rate branches to `0x2619a`, drawing the bytes
`$:$$` from `0x12ecaf` with font 4722 at window (88,35), rather than a
9:59 saturation. Numeric time uses (92,35) and the existing native 9:59
clamp. A completed gun follows `0x26240`, with zero remaining time even
when the building's health would stall further work. The native glyphs
and their placement were inspected in both normal and stalled HUD captures.

**Implementation boundary:** the engine advances the converted timer in
its shared deterministic millisecond ticker, with the same effective integer
rate used by the popup estimate. Completion is serviced on the next engine
tick; no separate retail clock or game-specific queue is introduced. Gun
storage/placement remains the explicit serial engine policy documented above;
classification now uses the actor's mobile trait rather than nonzero stock,
since every product has stock. All thirteen mobile products still leave the
producer, vehicles retain their driver and repeat production still queues the
same product. The excluded Truck and Fire Truck remain outside the native
single-player catalog; scratch stock evaluation returned 1257 and 1511
respectively, with no runtime consequence.

Reproduce the asset inputs and focused behavioral checks:

```sh
shasum -a 256 data/Z/ZED.EXE data/Z/ROBOTS.DAT data/Z/MULT.DAT data/Z/LEVEL01/CPUPLR01.DAT
od -An -t u1 -j 2210 -N 1 data/Z/LEVEL01/CPUPLR01.DAT
od -An -t u1 -N 30 data/Z/LEVEL01/CPUPLR01.DAT
make -j4 build/bin/tests/z/test_production build/bin/tests/z/test_capture build/bin/tests/z/test_hud
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_production
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_capture
env SDL_VIDEODRIVER=dummy OPEN_RTS_Z_UI_SHOTS=/private/tmp build/bin/tests/z/test_hud
```

`test_production` checks all 17 base durations at speeds 10 and 20, the
millisecond before and at each completion deadline, and 15 rate/health
boundary cases on forts, robot factories and tank factories. It verifies
idle/active estimates, capture changes without resetting progress, stall
and recovery, rate 26 with a flagless owned territory, completed-gun timing,
and correct mobile release versus gun storage. `test_capture` verifies the
production share changes on actual capture and recapture. `test_hud` checks
native truncation across the one-second boundary at both UI scales and
captures the busy/stalled windows. Temporary diagnostics printed producer
ID, product type, base/remaining work, territory counts, health, rate and
elapsed time; they were removed after matching these boundaries.

Final verification: `make -j4` completed without warnings; all **23 Z tests
passed** in the complete headless suite (localhost access enabled for its
network-menu test). Headless `--check` and explicit LEVEL01 `--screenshot`
passed with 512 terrain tiles and 99 units. The full level plus normal and
stalled production popups were visually inspected. No diagnostic logging
remains in the committed implementation.

## Cliffs, vehicle objectives and per-level computer orders (2026-10-18)

Static inspection of the retail files; the executable was not run. ZED.EXE
SHA-256 remains
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
LEVEL01/CPUPLR01.DAT SHA-256 is
`f745ecbe54147c82fc1d6edd2251113d395949e00161f4197d0f5debf92f8a3b`.
The Watcom DOS/4GW LE object mapping above still applies. `r2` remains
unavailable on this host; the same scratch C LE-fixup loader and Apple's
libLTO i386 disassembler were used. Ignored discovery output is under
`reverse/z-ui/` (`ai-dis.txt`, `board-ai.txt`, `cliffs-dis.txt`,
`cliff-impact.txt`, `cpu-refs.txt`, `level-fields.txt`). No Python tools or
new external sources were used.

### Confirmed: damageable cliff cells

- Startup `0x4541e` gives each set mask bit an eight-byte runtime record:
  tile-plane address at +0, cliff block index at +4, **durability copied
  from block byte +5** at runtime +5, and an inside-tile random variant
  at +6. `0x45321` counts the set cells to size this storage.
- `0x8476c` is an explosion/impact handler, not a movement routine. Its
  terrain checks at `0x8498f` and `0x84a26` classify terrain **1..6** and
  **0x12** as cliff. At `0x84b4d` it calls `0x44e28` with the impact
  strength in DL. It checks the impact cell and nearby cells; the
  `0x14c05d` flag can suppress cliff damage. That flag's full weapon
  dispatch has not been decoded.
- `0x44e28` resolves a face cell upward to its top, finds that top's
  runtime record among at most 5000 records, and subtracts DL from
  the signed durability byte at `0x44e93`. **Zero survives; negative
  destroys** (`jns` at `0x44e96`). It removes the runtime entry and clears
  the corresponding native mask bit through `0x4589e`.
- `0x4529a` replaces the top plus its height of face rows with rubble:
  terrain **0x16**, keeping the bank bit. It chooses one of eight native
  rubble entries with RNG & 7. `0x4592b` constructs these entries from
  byte offsets at `0x1faa74`: 178,180,182,184,186,188,188,188, i.e.
  cliff-table indices **89,90,91,92,93,94,94,94**. Assuming eight distinct
  consecutive cliff-table entries would overrun the 95-word table.
- The destruction path calls `0x44f11` to protect overlapping cliffs and
  `0x45352` to redraw surviving edges and faces. It also spawns debris
  through `0x450a5`. Native debris sprites and full overlap/shadow repair
  are not yet ported.

LEVEL01 has 153 set cliff cells: blocks 1 and 2 contain 77 and 76, each
height 2 and durability 5. The stamped plane has 153 top cells and 120
visible face cells. Across campaign levels 1..20, all occupied cliff
blocks have height 2; durability is 5 in level 1 and 0 in levels 2..20.
The static neutral robot row at `0x116c00` has **zero** for heights 1..6
and face 0x12. It therefore cannot by itself describe ground movement
through the stamped cliff volume. The earlier assumption that this one
row was sufficient is **disproven**. This does not prove that native
robots can never occupy an elevated surface: the complete native
movement/height transition and path-node rules remain **unknown**.

Implementation: the engine's planar blocked grid now excludes the native
cliff terrain range as a whole for ground units, so path planning and
collision agree. Each destructible mask bit is an ordinary stable mobj;
its HP is durability + 1 to express the native zero-survives boundary.
The native tile planes own its picture. Contextual orders on the top or
face target that cell; robots require grenades, and shell/missile guns
can attack it. Ordinary gunfire cannot target it. Grenade blast damage
also reaches nearby cliff mobjs. Destruction edits the native mask and
rubble ground, then rebuilds visible tiles, collision and nav inputs.
Destroyed masks and rubble are saved and included in consistency checks.
Z's loader now retains its map path, required by the shared save writer.

Engine limits, explicitly **not claims of native equivalence**: some direct
weapons still use the existing engine instant-hit path; exact native
projectile/cliff interception, damage strength selection and per-weapon
suppression are unported. Rebuild uses the existing deterministic network
seed 0x3039 and rerolls equivalent interior tiles; rubble selection uses
that same fixed seed locally. It does not retain the native per-cell
random variant, and rebuilt shadows follow the current stamp routine.
The engine's existing weapon damage and grenade blast weights remain the
authoritative port balance until native dispatch is traced completely.

### Confirmed: the computer does more than take flags

The strings previously listed as routine addresses are **inline debug
markers**, not the strategic implementations. The dispatcher around
`0x9b1e3` calls:

| Marker | Implementation |
|---|---|
| attack_that_fort (`0x9b26f`) | `0x99086` |
| send_robots_to_flags (`0x9b295`) | `0x9b816` |
| aggressive_opponent (`0x9b3fc`) | `0x98d58` |
| check_CPU_player_units (`0x9b56e`) | `0x9cc83` |
| check_units_homes (`0x9b59a`) | `0x9cb5e` |
| check_for_repairable_vehicles (`0x9b5c1`) | `0x9c272` |

`0x98d58` dispatches twelve further strategy passes, including `0x98ee1`.
That pass considers robot classes 0,3,15,16 and calls `0x98f32` to find
empty vehicles/guns. It enumerates 200 forty-byte world object records
at `0x1c04d0`, rejects invalid/ineligible/reserved objects, recognizes
native object types 5,8,21,22,23,24,25,29,31,33,35,37, checks the
containing territory, and selects the nearest by squared distance.
`0x99a69` checks existing computer task **5** for the same territory;
`0x99074` records the territory and `0x99077` sets task 5 before sending
an ordinary order through `0x475d5`. Territory byte +29 bit 0 bypasses
a random gate; otherwise `0x98fe3` uses RNG & 1 to sometimes skip the
candidate. These territorial eligibility/probability rules have not been
ported as a complete strategic system.

The computer keeps 240 task records of 22 bytes at `0x18d388`. Their
+17 task and +21 active byte are separate from the actual unit record.
The corrected conclusion is that flags are one objective family among
vehicle acquisition, fort assault, territorial defense/recapture,
repairs and building/bridge responses. The old nearest-flag commander
was an authored approximation, not behavior recovered from ZED.EXE.

### Confirmed: CPUPLR contains per-level starting destinations

`0x9d985` reads exactly **26** ten-byte records from CPUPLR +0x792,
using **bit 0** of record byte +1 to enable a starting group. The previous
27-record limit and any-nonzero test were incorrect; file length must not
be used to include trailing settings as placements.

`0x9d9c7` associates enabled records with computer tasks. A nonzero
record **byte +7** selects territory **byte - 1**, stored as both the
initial and destination territory; it sets task 0 and calls `0x9d42c`.
That order routine derives its destination from territory flag coordinates,
with special fort-territory destinations. LEVEL01's four enabled groups
are 2,2,2,10 and their +7 values are **1,3,0,0**. LEVEL02 uses 2,4,0,0,0;
LEVEL03 uses 0,0,3,4,5,1. Thus the level really does direct particular
starting groups. Record bytes +6,+8,+9 remain **unknown**.

CPUPLR +**0x89f** is also a strategic weight: `0x9882f`, `0x9cd3d` and
`0x9d40d` multiply it by territory byte +9 and 16 for value/balance
calculations. LEVEL01's tail +0x89f..0x8a3 is 10,2,11,10,10; level 2
has 10,2,11,8,10. `0x9d7de` installs +0x8a0,+0x8a1,+0x8a3,+0x8a2
in globals 0x103d79,0x103d7b,0x103d7d,0x103d81 respectively. Only
+0x8a2's production-speed meaning was previously fully decoded. The
other settings' complete semantics and the intelligence-delay control
are still **unknown**; no difficulty scaling was guessed from them.

Implementation: starting groups retain +7 in mobj state and get their
initial territory order. Computer robots choose reachable empty
vehicles/guns and reserve them with their ordinary boarding orders;
currently these reservations are per object, rather than native task
records per territory. Idle remaining squad members can still take flags.
Flags, forts and vehicles must be in the unit's reachable nav component.
Computer marches/boarding can yield to nearby hostile units, and squads
join a member's fight; human explicit travel/boarding is preserved.
The existing authored notice radius and nearest-flag/fort scoring remain;
this change does not claim a complete port of native strategic AI.

### Verification and reproducibility

Inspect relocated instructions at `0x4541e`, `0x44e28`, `0x4529a`,
`0x4592b`, `0x8476c`, `0x98ee1`, `0x98f32`, `0x99a69`, `0x9d985`,
`0x9d9c7`, `0x9d42c`, `0x9882f` and `0x9d7de`; compare the MAP mask
blocks and CPUPLR placement/tail fields above. No retail execution is
needed. Focused engine reproductions:

```
make build/bin/tests/z/test_cliffs build/bin/tests/z/test_commander
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_cliffs
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander
```

These cover the 153 tops/120 faces, blocked collision, the exact
zero-survives boundary, grenade spending/blast, tank damage, walkable
rubble, intact/destroyed save restoration, initial territory destinations,
exclusive vehicle assignments and boarding, hostile vehicle interception,
flag/fort acquisition and squad retaliation. Capture/fort unit fixtures
now isolate those rules from commander decisions and incidental flag
cheering on a cliff detour. Full `make`, all 24 Z suites (network menu
requires a local socket), smoke loads in all five worlds, and a native
level-1 screenshot were checked. Temporary diagnostic logs printed cliff
counts/blocked cells, placement destinations, boarding IDs and fort-entry
route positions, and were removed after diagnosis.

## Native computer scoring and campaign settings (2026-10-18)

This continues the cliff/commander investigation above. It supersedes that
section's **authored nearest-flag/fort commander and per-object vehicle
reservations**, and resolves the intelligence/allocation fields previously
left unknown. It is a port of the scoring and initial offensive-allocation
paths, not a claim that every branch of the retail commander is implemented.

The executable is the same local DOS/4GW LE image, SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Addresses below are relocated image addresses. Radare2 remains unavailable
in this environment; the existing scratch C LE relocation loader and Apple's
libLTO i386 disassembler were used, checking instructions and relocated
pointers rather than assigning meaning from strings alone. No retail code
was executed and no external implementation was substituted. MULT.DAT's
fingerprint is recorded above. The existing native PAC decoder reads
WARDATA.PAC's **SQROOT.BIN**; entries 0,4,1023 are **1,2,32**. Its first
1024 bytes are nonzero divisors, rather than a floating-point square-root
calculation reconstructed by the engine.

### Confirmed settings and clock

`0x9d7de` calls the intelligence adjustment and initializes phase to 1;
`0x9b1e4` recalculates intelligence before every commander dispatch.
CPUPLR fields and their runtime destinations are:

| File offset | Runtime | Meaning established by consumers |
|---|---|---|
| 0x780 | 0x18d25c | Base intelligence, 0..127 |
| 0x781 | 0x18d25d | Reserve/allocation percentage in `0x9b679` |
| 0x89f | 0x18d37b | Multiplier for territory importance byte +9 |
| 0x8a0 | 0x103d79 | Default robot/fort manufacturing group (loaded by `0x410cd`, `0x41662`, `0x26e44`) |
| 0x8a1 | 0x103d7b | Default tank manufacturing group (`0x42785`, `0x26e5b`) |
| 0x8a2 | 0x103d81 | Previously verified production speed |
| 0x8a3 | 0x103d7d | Loaded setting; complete consumers/meaning still unknown |

Calling +0x781 "aggression" from the file alone was a disproven hypothesis:
**lower values make more of the army available for offensive tasks**.
The campaign pairs (intelligence, allocation), read from all 20 files, are:

```
01 55,40   02 50,50   03 60,40   04 60,50   05 70,50
06 70,50   07 75,40   08 70,40   09 75,40   10 80,40
11 90,40   12 80,50   13 95,50   14 85,50   15 90,40
16 90,40   17 110,30  18 127,40  19 127,40  20 127,50
```

All twenty have zero at 0x782..0x791. Territory weight is 10 except
LEVEL14 and LEVEL16, which use **0**. LEVEL01's CPU fort territory has
importance **40**; its other territories have zero importance.

`0x98280` computes `floor(100 * cpu_owned / (cpu_owned + human_owned))`;
neutral territories do **not** enter that denominator. At a share <=40,
`0x982c8` uses `min(127, base + floor(base/2))`, otherwise base.
`0x9d700` sets the heavy-pass countdown to `2*(127-I)`. Dispatch decrements
it and runs the heavy passes when it becomes negative, so their cadence is
**2*(127-I)+1 native frames**, not a guessed think interval. The existing
70 Hz PIT/main-loop evidence applies. Between heavy passes the native
commander still updates territory membership, local flag/fort orders,
observed force and some scores.

`0x980e2..0x98136` queues group orders with delay `2*(127-I)+tail`, then
increases tail by `127-I`. `0x9821d` replaces an existing queued order for
the same group; `0x9b335` resets tail at each heavy batch. The engine keeps
one pending order in each task and a native-frame clock, with an integer
70/RTS_TICRATE accumulator. The AI scheduler's new optional interval is 1
for Z and retains the existing default for other games. No millisecond
rounding or extra authored reaction delay is introduced.

### Confirmed estimates and strength values

`0x9830b` is a **pure estimate of a value**, not a new draw from the global
random stream. It saves the global 16-bit seed, temporarily replaces it
with the input's low word, draws twice through `0x70d37`, and restores the
seed. Intelligence 127 returns the input unchanged. Otherwise:

```
seed = low16(value)
sign = next(seed) & 0x100
roll = next(seed) / (floor(65535/(128-I)) + 1)
delta = floor(uint64(roll) * uint32(value) / 128)
estimate = value + (sign ? -delta : delta)
```

The inclusive random-range helper is `0x70e0e`. Known vectors are
`estimate(1000,55)=969`, `(1000,110)=993`, `(32768,55)=47360`,
`(65535,0)=45568`. `0x9836a` applies a second estimate when a territory's
+29 bit 0 is clear; radar-known territories skip this second distortion.

`0x983e0` differs from manufacturing-stock evaluator `0x98acc`.
The relocated robot and weapon weight-pointer tables at
**0x152a78/0x152ac4** select rows inside the file loaded to **0x152b10**.
Robot-row byte offsets are:

```
7,14,21,7,21,21,21,14,14,14,14,14,14,14,14,7,7,7,7
```

Weapon-row offsets are:

```
1c,3b,5a,79,c2,e1,100,11f,13e,15d,a3,17c,19b,1ba,1d9,1f8,217,236,255
```

The class index comes from runtime unit +157. Weight 255 omits a field
**and its denominator**; weight zero still counts in the denominator.
The seven human fields are runtime offsets **0,2,4,7,58,62,119**.
Spawn `0x5108c` maps ROBOTS record +28,+29,+30,+31,+32,+36 to these,
but **+29 supplies both runtime +2 and +62**. Weapon initialization replaces
runtime +4 with twice the byte-sized `(u16 weapon[2] >> 3)`.
Copying production's +33 into combat's +62 would be wrong.

For robot bodies (runtime categories 0,3,15,16), ten weapon fields are
`{8*range_byte,0,0,damage99,field117,field118,0,0,0,0}`. The six absent
properties still count when their weights are not 255. For vehicles/guns
these fields read the separate 44-byte driven-body record:

| Index | Body offset | Initial weapon source |
|---|---|---|
| 0 | +5, times 8 | low8(u16 +2 >>3), times 8 |
| 1 | +7 | +4 |
| 2 | u16 +8 | 25 * +5 |
| 3 | +6 | +32 |
| 4 | +32 | +34 |
| 5 | +33 | +35 |
| 6 | +38, times 8 | +36, times 8 |
| 7 | +35 | +37 |
| 8 | +36 | +38 |
| 9 | +37 | +39 |

**Disproven during this trace:** an incomplete read suggested body +35
retained the allocator's 255 fill. `0x50c23..0x50c26` explicitly copies
weapon +37 there. Boarding also copies object +27 to body +35 at
`0x63a73..0x63a76`. Neither path justifies an artificial 255 property.
`0x63a1d` copies the other empty-object properties into a driven body;
`0x6375a` dispatches vehicle initialization, rather than initializing a
world object. The earlier `0x5969f` lead is an object/effect allocation path,
not the weapon-property copier; that copier is **0x4a28a**.

The human component is the integer average. The weapon component
**multiplies by weapon weight +10 before dividing by the field count**
(`0x985fe..0x98613`), then adds **25 per runtime +149 grenade**.
A full-health level-1 Grunt is `floor(1045/6)+floor(270*2/3)=354`;
Gatling is **1469**, distinct from manufacturing stock **1468**.
Borrowing the stock literals for combat would change the algorithm.
The engine retains the native robot-record identity through spawning,
manufacturing and boarding. AI reads this metadata; gameplay HP, damage,
speed and cooldown remain the existing C configuration. Current body HP
is mapped proportionally to native initial health for scoring. APC driver
range/fire swaps and selected damaged body fields are represented as described
below; native experience/stat changes and every combat mutation of the raw
retail fields are not yet represented by engine mobjs.

Empty objects use `0x9890b`, not a fake driver. Native object -> weight class:
`5->2,8->1,35->12,26->8,29->9,31->10,21->4,22->5,23->6,33->11,24->7`.
Its ten fields read object offsets
`{8*14,16,25*15,17,24,25,8*30,27,28,29}`; `0x4a28a` populates these from
weapon +2,+4,+5,+32,+34,+35,+36,+37,+38,+39. Unrecognized object types
return their type from the early exit (including Fire Truck 37), rather
than going through weights. A level-1 crewless Jeep has value **1138**.

`0x986dc` clears per-territory four-team u16 strength, visits every live
unit except Fire Truck/native type 38 and Crane/type 36, sums its entire
squad (`0x98376`), estimates it, locates that member's territory, applies
the radar-dependent second estimate, caps at 65535 and adds as a **word**.
The surprising result is confirmed by the loop: **the whole squad's value
is added once per member**, not once per squad. Nine full-health human
Grunts in three squads contribute **9558**, not 3186; the initial Gatling
adds 1469, giving 11027 at perfect intelligence. Task strength is instead
an estimate of the squad sum once (`0x9b69c`).

### Confirmed territory scoring and allocation

The 30-byte territory's runtime fields include strength words at +10..16,
flag coordinates +18/+19, scratch group index +20, alert +21,
lockout word +22, flags +24, signed value dword +25, radar bits +29.
`0x9d8a7` retains flags &0xe0, then sets bit 1 for the **first fort**,
bit 2 for the **second fort**, and other fort bits for multiplayer.
`0x4ec1c..0x4ed7c` establishes the mapping: first fort is the upper CPU
fort (blue entrance 0x15), second is the lower human fort (0x14).
An initial interpretation of bit 1 as the human fort was disproven by
this scan. `0x9da79` supplies building-related flag 0x10.

`0x987a4` refreshes a territory's value when phase bit 0 is set or radar
knows it. The heavy dispatcher toggles phase after its first observation
pass and can observe again. Value is:

```
sign_extend16(-human_strength)
+ 16 * CPUPLR[0x89f] * territory.importance
+ sum(estimate(empty_object_value))
+ sum(estimate(building_rating_at_+12))
```

Building and object membership use native top-left coordinates via
`0x9dc69`, with exclusive rectangle maxima. Buildings are included
regardless of side. Ratings are not inferred from sprite size or maker type.

`0x9a1dd` builds non-CPU, unreserved candidates (`0x9a33c`), adjusts distance,
stably sorts descending (`0x9a263`), then clears low six score bits
(`0x9a245`). Distance (`0x9a29c`) is from the **CPU fort territory's flag**,
not the acting unit or the player's fort. It subtracts flag coordinates
as signed bytes, arithmetic-shifts by 2, sums their squares, clamps the
index to 1023, and divides **only the score's low word** by SQROOT.BIN[index].
The high word survives unchanged. Emergency global 0x209d9e suppresses
that adjustment; emergency retargeting is not ported here.

The initial attack pass `0x99e3f` visits the whole stable ranking; it does
not call the tie selector for its first target. `0x9a126` gathers usable,
offensive, idle tasks, excluding tasks 4/5. `0x9a080` stably orders squads
by squared top-left distance to that territory. Required force (`0x9a054`)
is **1 when human strength is zero**, otherwise
**2*human_strength + territory_value**. `0x9a027` requires enough combined
squad strength before ordering any of that pool. `0x99f46` writes task 0
and the target/destination territory. Existing tasks 0,2,1,3 reserve their
destinations. Territory flag 0x20 bars vehicles; 0x40 bars Jeeps/APCs and
requires grenades for Grunt, Sniper, Psycho, Pyro and Laser (the native APC cargo-class-3
exception is now supported as described below). This replaces the former 8-cell fort
penalty and 2-cell proximity claim heuristic; neither was a retail rule.

**Restricted-territory commander correction:** the idle attack pool at
`0x9a165..0x9a1bb` rejects vehicles when territory +0x18 bit 0x20 is set.
For bit 0x40 it rejects Jeeps and rejects APCs unless their +0x8b is class 3.
APC setup `0x638ac..0x638af` copies the boarding robot's class +0x79 into
that byte; class 3 is Tough. For classes 0, 0x0f and 0x10, the same attack
pool calls `0x7a776`, which totals grenade bytes of occupied squad slots,
and rejects a zero total. The general dispatch guard `0x9956a`, used by
`0x9d42c` and frontier selection, applies the grenade test but does not
apply the attack pool's APC/Jeep exclusion. The engine now follows these
distinct checks, using its saved driver type and live same-team squad
members. **Correction:** an earlier conclusion treated weapon types 17 and
18 as runtime classes and incorrectly excluded Snipers and Psychos from this
gate. The constructor branches `0x50e1a..0x50e2e` assign both runtime class
0, so both require a squad grenade just like a Grunt. `test_commander` runs actual territory decisions for an
empty squad, a grenade held by a follower, an enemy with the same squad
number, Tough- and Grunt-driven APCs, Sniper and Psycho, and the separate
vehicle prohibition. It also checks initial general dispatch with a Jeep,
APC, Grunt, Sniper and Psycho, including both empty and armed specialists.
When `0x9956a` rejects a mobile unit, `0x9d42c` branches to `0x9d4c2`:
it queues a command at that unit's current native origin instead of leaving
its previous order active. Class-2 guns return before this branch. The
engine queues a stop at its corresponding current position; the commander
test checks both the queued point and cancellation of a pre-existing move.
Reproduce with `r2 -q -e bin.cache=true -c 'pd 45 @ 0x9a165'
-c 'pd 32 @ 0x9956a' -c 'pd 18 @ 0x9d4c2' -c 'pd 20 @ 0x7a776' -c 'pd 8 @ 0x638ac'
-c q data/Z/ZED.EXE`.

The same distinction applies to grenade pickup: `0x79b9e..0x79bae` accepts
runtime class 0, 0x0f or 0x10. Sniper and Psycho therefore can order, collect
and throw grenades; Tough is class 3 and cannot collect them. The pinned Zod
`zrobot.h` and `rsniper.cpp`/`rpsycho.cpp` also allow their grenade pickup
and throwing, whereas `rtough.h` disables it. Open-rts now uses the corrected
class mapping for crate commands, automatic pickup and both commander gates.
`test_capture` exercises each specialist's actual pickup and vehicle throw,
and confirms Tough cannot collect; `test_commander` covers both specialist
types with and without grenades. A Tough can still receive grenades when a
mixed squad shares a crate, but `0x7594f..0x75953` selects its launcher
action before the vehicle-target grenade check; the test verifies a shell
and unchanged ammunition in that case. Its separate building-order path is
unchanged. Inspect `r2 -q -e bin.cache=true -c
'pd 16 @ 0x50e1a' -c 'pd 30 @ 0x79b8b' -c 'pd 24 @ 0x9a19e' -c
'pd 24 @ 0x9957c' -c q data/Z/ZED.EXE`.

**Tough structure attacks:** `0x75297..0x752bc` dispatches a coordinate
attack by runtime class: class 0 and Laser reach the grenade path at
`0x753bb`, whereas class 3 (Tough) proceeds to launcher action 0x13 at
`0x752c3` without checking its grenade count. Action table entry 0x13 at
`0x149084` points to `0x60c2a`, which calls the Tough launcher path
`0x60c9d`. The former engine gate incorrectly required grenades for every
robot to attack a building, bridge or cliff, and could send a Tough holding
a shared grenade through the grenade action. Tough now uses its shell for
those targets regardless of grenade count. `test_capture` runs a launcher
shot into an enemy factory with no grenades and checks the case where one
is held; `test_cliffs` orders and flies a Tough shell into a cliff, then
restores a save containing that cliff. Reproduce with `r2 -q -e bin.cache=true
-c 'pd 28 @ 0x75297' -c 'pxw 4 @ 0x149084' -c 'pd 38 @ 0x60c2a'
-c 'pd 35 @ 0x60c9d' -c q data/Z/ZED.EXE`.

The nearby Pyro branch is distinct: `0x752ff..0x7537c` tests the target's
terrain through `0x193f0`. With no squad grenades, that routine indexes
`0x117214`, whose entries for terrain 0..66 contain no value 2; the branch
therefore selects flame action 0x41 rather than the grenade path. Ground fire
and its building damage are still incomplete in the engine, so this finding
does not by itself justify treating its existing full-damage instantaneous
hit as equivalent building damage. Inspect with `r2 -q -e bin.cache=true -c
'pd 50 @ 0x752ff' -c 'pd 30 @ 0x193f0' -c 'px 67 @ 0x117214'
-c q data/Z/ZED.EXE`.

The mobile budget (`0x97f50`, `0x97fad`, `0x9b679`) uses these integer rules:

```
if cpu_total >= human_total and cpu_total != 0:
    imbalance = (cpu_total-human_total)/2
# Otherwise the native absolute imbalance global is retained.
if home_human >= home_cpu:
    diff = home_human-home_cpu
    credit = diff + trunc((allocation-50)*diff/100)
    deficit = 0
else:
    credit = 0
    deficit = home_human + trunc((allocation-50)*home_human/100)
mobile = clamp(total*(100-allocation)/100 + imbalance-credit, 0,total)
mobile = max(0, mobile-max(0, deficit-(total-mobile)))
```

Home strengths sum territories with **asset flag 0x80**, not just a fort
(`0x98060`). Guns contribute to the candidate total only in first-fort
territory and cannot receive the usable/mobile flag. Native group order
is retained; a group gets flag 16 only if its strength fits the remaining
budget and flag 8 says usable. A group that does not fit is skipped, without
stopping examination of later groups. `0x9b9a1` returns former offensive
tasks 0..3 to CPU-fort staging when they become reserves; task 1 already
in the player's fort territory is kept offensive. That state and the
retained absolute imbalance are saved rather than recomputed from a
nearest-target order after loading.

### Confirmed observations and local objectives

`0x9b9fd` clears known bits and checks CPU-owned radar stations. Radius is
`min(25, building_effective_rate)*80` pixels; effective rate uses the
previously verified health/territory production formula. Flag **origins**
are compared by squared distance and fort territories are excluded.
There is a native stride peculiarity: `0x9ba72` advances **30 bytes**, while
`0x9ba0c..0x9ba1e` only accepts alignment to an **80-byte** building.
Within 35 iterations, only original building slots **0,3,6,9,12** are
examined as actual buildings. The runtime preserves original BUILD slot
identity and this checked behavior, instead of silently scanning all radars.

`0x98ee1/0x98f32` sends usable, offensive, idle robots to the nearest
eligible empty object. Discovery outside radar coverage requires a set
random low bit. A **task 5 reserves the entire territory** (`0x99a69`),
not each object independently. Native eligibility compares object IDs
5,8,21..25,29,31,33,35,37 and checks object flags; its list notably names
25 rather than 26. The engine applies that ID list together with its shared
Z_Enterable admission rule, which rejects wrecks; exact dead-object/property
flag handling remains a fidelity boundary.
The squad receives the normal boarding order and the new driven unit
retains the robot's identity for valuation.

`0x9b816` retries a local flag order when its signed-byte counter underflows,
then resets it to **100 native frames** after an order. It excludes forts,
CPU-held territory, Sniper/native type 4, and gun category 2. Its distance
test is **<16384 square pixels** from unit top-left to flag origin. The
`0x9b8d3..0x9b8da` path sets that counter after the direct order call without
a reachability-result test. The engine now starts the same countdown even
when its own navigation rejects the destination. It retains the current
movement in that case; native failed-path effects are not established.
`test_blocked_flag_retry` verifies the blocked node, opens it, checks the
remaining wait and observes a real retry after the countdown. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 60 @ 0x9b816'
-c q data/Z/ZED.EXE` and `SDL_VIDEODRIVER=dummy
build/bin/tests/z/test_commander`.
`0x9a49a` sends offensive mobile units in the player's fort territory to
fort origin +(80,72). Normal territory orders `0x9d42c` stage outside the
CPU fort at +(80,220) or the player fort at +(80,-80). `0x9d4f4` tries eight
**48-pixel** offsets clockwise from a random start, rejecting blocked or
already targeted cells. These authored native offsets replace no guessed
visual compensation. The engine uses its existing nav reachability and
formation helpers to execute orders; its movement, tactical notice radius
and combat animation behavior are not claimed to be instruction-level ports.
Further trace of `0x9a49a`: it excludes task flag 4 and state 5, checks
`0x9cde8` for an existing destination in the current territory, and otherwise
issues the fort order before setting task state 5, target=current territory,
and task flag 4 at `0x9a523..0x9a52c`. The engine instead uses FLAG state 1
and its pending/path checks. Native state 5 is also used for empty-object
selection; `0x993c7` clears it unless `0x9da79` finds a qualifying object in
the target territory. Independently, `0x9cac0..0x9cb3f` checks flag 4 on
active tasks and clears it when `0x9cde8` cannot resolve a destination and
the leader's +0x31 bit 0x40 is clear. The complete mapping of these native
order and combat gates to engine movement remains unverified, so this
distinction is not yet ported.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 70 @
0x9a49a' -c 'pd 30 @ 0x993c7' -c 'pd 100 @ 0x9da79' -c 'pd 55 @
0x9cac0' -c q data/Z/ZED.EXE`.

### Confirmed initial manufacturing choice

`0x9e33a` enumerates enabled groups by ascending requirement*1000, then
ascending group ID. After each append, `0x9e3e4` exchanges the last pair
if the new group's stock is lower; this is **not a full sort**. Fort choice
then fully sorts by stock (`0x9e435`). Initial class lists at
0x152ec9/0x152ed0/0x152ed6 are robot {0,3,15,16,17,18}, vehicle
{1,7,8,9,11}, and their union. The gun-selector list at 0x152ee2 is
{2,4,5,6}. `0x9e235/275/2b5/2f5` select:

```
index = floor(cpu_total * available_count / (cpu_total+human_total))
index += floor(index/4)
index = min(index, available_count-1)
```

The engine uses the native initial-family selector when an idle producer
needs a product, replacing fewest-owned-unit choice. It guards the empty
list/zero-strength denominator, which the native code assumes valid.
Later retail gun selection at `0x9de4a/9de9b/9def5` depends on the
producer's first-selection flag, reserve-adjusted territory value >=500,
existing gun count (<2 for factories, <4 for forts), and planned/stored
gun count (<4). `0x999e5` computes the reserve-adjusted territory value,
not raw army strength. `0x26ae5` counts territory guns and gun production;
`0x26b82` also counts stored guns and placement records. Those later
branches were subsequently implemented as described below; retail random
placement remains unported.

### Additional traced branches and explicit remaining scope

The following useful results are preserved for subsequent ports, rather
than being replaced with numeric approximations:

- `0x9a1f2` finds equal quantized top scores; for >1 it calls the inclusive
  random helper with **[1,tie_count]**, then uses that result as a zero-based
  index. This appears to skip the first tied entry and can select beyond
  the candidate count. It is **not** a normal [0,count-1] tie roll. Safe
  behavior for the native out-of-range case and the later retargeting
  passes remains unimplemented; the initial ranked attack pass needs no roll.
- `0x9a9f9` chooses an adjacent non-CPU territory by raw value (later index
  wins ties), gives the player's fort candidate score -10000, and falls
  back through `0x9aaf1` to nearest non-CPU flag if no adjacent candidate
  exists. Adjacency `0x9d61e` uses touching rectangle edges with inclusive
  overlap, including corners. A successful march installs lockout **1020**
  at `0x9aae7`. This native *local fallback* is distinct from the removed
  global nearest-flag commander and is not substituted for native scoring.
  **Correction (2026-11-06):** its only callers, `0x9a3c3` and `0x9a433`,
  are never called or referenced as data. The fallback and its 1020
  lockout are dead code in the retail executable and stay unported.
- `0x9c174` recaptures a non-CPU territory with nonzero lockout, positive
  CPU strength and zero human strength, selecting a usable local reserve
  not marked with task flags 2/4. `0x9cb5e` returns reserves to assigned
  home territories. Both are ported as of 2026-11-06 (below).
- The stray-reserve pass at `0x9cc83` visits 20 unit slots per pass. For
  a qualifying unit outside its owner's territory, `0x9cf33` scans 64
  territory records for the same owner, excluding the current record, and
  selects the smallest squared distance from the unit origin to the flag
  coordinates (+0x12/+0x13 multiplied by 16). Its `jae` comparison keeps
  the first equal-distance record. This confirms the distance and tie
  ordering in `nearest_own`; the engine's live-object cursor is still an
  approximation of native fixed unit-slot iteration. `0x9cde8` recognizes
  an existing destination only under specific action/group conditions,
  whose mapping to all engine movement states remains unconfirmed.
  Correction: `0x9cf33` first stores the current territory in `0x104134`.
  When `0x9cde8` reports an already matching order, `0x9cd83` skips the
  write of the chosen territory, so `0x9cdb4` retains the current home.
  Neither `0x9cde8` nor its `0x9dc69` lookup writes that global. Otherwise
  `0x9cd85` stores the chosen territory before calling `0x9d42c`, and
  `0x9cd95..0x9cdb4` replaces a home equal to the current territory even
  if dispatch fails. The engine models both branches using its existing
  movement-order approximation. `test_stray_home_reassignment` checks an
  existing order and rejected staging point through the normal AI pass.
  Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
  -c 'pd 100 @ 0x9cc83' -c 'pd 45 @ 0x9cf33' -c 'pd 35 @ 0x9cde8'
  -c q data/Z/ZED.EXE`.
- `0x99f46` calls `0x99f95` after assigning an attack. When the target
  has territory +0x18 bit 1 (the human fort), `0x9d61e` enumerates adjacent
  territories in record order. `0x99fc5..0x9a013` scans their active task
  records for both +0x10 bits 3 and 4, skips tasks already in state 3 with
  this destination, and sets every other qualifying task to state 3 with
  target and destination set to the fort before calling `0x9d42c`. The
  `0x99f46..0x99f89` records each selected initial task as marching before
  attempting its order, then invokes this pass regardless of order success.
  The engine now follows the same assignment and follow-up order, using its
  existing path, destination-reservation and delayed-order validation.
  It now records the assault assignment before attempting dispatch as native
  does, even if no represented staging point passes that validation. Native
  and engine path validation remain different.
  This follow-up uses the ordered edge-equality branches of `0x9d641`:
  nested or partially overlapping rectangles without a matching edge are
  excluded, while touching edges and corners qualify. The same native
  function is called for frontier selection at `0x98dc6`, staged-attack
  handling at `0x99733`/`0x99780`, and defence at `0x9d166`; these engine
  paths now share the corrected predicate. `test_frontier_overlap` checks
  a normal AI pass with an enemy territory nested inside a friendly one.
  `test_fort_followup` exercises nearby occupied, remote, nonmobile and
  already assigned tasks, an unreachable staging point, and starts an attack
  through the normal heavy AI pass. `test_unreachable_initial_staging` checks
  initial assignment and fort follow-up when both dispatches fail. Inspect
  with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
  -c 'pd 70 @ 0x99f46' -c 'pd 65 @ 0x9d61e' -c q data/Z/ZED.EXE` and
  `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander`.
- For an idle inland mobile force, `0x98e4b` selects the first eligible
  friendly frontier and calls `0x475d5` for its flag; `0x98e2f..0x98e37`
  then clears the quiet-pass counter and records task 10 and destination.
  The engine now records that assignment even when its navigation rejects
  the flag. It does not queue the rejected order, so native delayed-command
  timing and later idle cleanup may still differ. `test_unreachable_frontier`
  exercises the normal AI pass with a verified blocked flag node. Inspect
  with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @
  0x98d95' -c 'pd 55 @ 0x98e4b' -c q data/Z/ZED.EXE` and run
  `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander`.
- The direct assault helper `0x99df0` first calls `0x99ca9`, then removes
  the group's old delayed command via `0x9820c/0x9821d` before issuing its
  direct flag order. The guard calls `0x7c0aa`: `0x646f9` detects any squad
  member with unit +0x87 mask 0x20, and `0x6474b` detects any member without
  it; if both exist, the guard rejects the order. It also rejects leader
  +0x98 mask 0x04. The complete meaning and lifecycle of these unit bits are not
  mapped to engine squad state, so a failed engine path check does not yet
  imply that the native helper would have reached its queue cancellation.
  Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
  'pd 35 @ 0x99df0' -c 'pd 12 @ 0x99ca9' -c 'pd 16 @ 0x7c0aa'
  -c 'pd 16 @ 0x646f9' -c 'pd 16 @ 0x6474b' -c q data/Z/ZED.EXE`.
- Additional evidence for +0x87 bit 0x20: `0x64517..0x64542` sets it
  at the end of a transition animation, sets action 0x3e, clears unit
  +0x67 bit 2 and moves unit X to 10000. The reverse transition at
  `0x64549..0x6457b` clears the bit. The group routine `0x6476e` invokes
  `0x60fe6` only for members carrying it. Startup paths `0x50795..0x507a6`
  also set the bit and place those members at (10000,10000). This supports
  an off-map/embedded member interpretation, but does not establish every
  producer and cancellation case. Open-rts immediately transfers all APC
  squad members into its crew on boarding, so native partial boarding is
  not represented; equating this bit solely with the engine vehicle type
  would be incorrect. Inspect with `r2 -q -e bin.cache=true -e
  bin.relocs.apply=true -c 'pd 55 @ 0x64517' -c 'pd 30 @ 0x6476e'
  -c 'pd 20 @ 0x5078e' -c q data/Z/ZED.EXE`.
- For the separate unit +0x98 bit 0x04, `0x3ff66` sets the bit and
  action byte +0xa5 to 0x66 in the repair-facility path; `0x7bfec` also
  sets it when bits 0x20 and 0x10 are set, changes action to 0x22 and
  clears bit 0x10. `0x7b2c6` and `0x7b320` clear bit 0x04 during unit
  transitions. These writes narrow the guard's lifecycle but do not prove
  a complete mapping to the engine's facility or order states. Reproduce
  with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
  'pd 30 @ 0x3ff5f' -c 'pd 35 @ 0x7bfd1' -c 'pd 30 @ 0x7b2e2'
  -c q data/Z/ZED.EXE`.
- `0x991cb..0x991e1` applies the three-pass idle-task cleanup only to active,
  usable tasks that are mobile, with an explicit exception for task 7.
  Ordinary reserve tasks do not enter that cleanup. The engine now applies
  the same usable/mobile gate; its existing state exclusions and busy-order
  approximations remain. `test_reserve_task_not_expired` checks a stationary
  usable reserve over five normal AI passes, then confirms a mobile task
  still expires. Inspect with `r2 -q -e
  bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @ 0x991c4' -c q
  data/Z/ZED.EXE` and run `SDL_VIDEODRIVER=dummy
  build/bin/tests/z/test_commander`.
- `0x99502..0x99538` releases an offensive task after first checking the
  current territory with `0x9956a`. If allowed, it calls `0x9d42c`; when
  `0x9d4f4` finds no staging point, `0x9d4ab` returns without dispatching a
  replacement command, then the task fields are cleared. If the territory is
  restricted, `0x99539..0x99568` instead dispatches a stop at the unit origin.
  The engine now preserves an existing queued order in the failed-staging
  case and still queues the stop for the restricted case. Its path and
  reservation validation remain approximations of `0x9d4f4`.
  `test_retreat_without_staging` checks both branches through a normal AI
  retreat pass. Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
  -c 'pd 40 @ 0x99502' -c 'pd 40 @ 0x9d42c' -c q data/Z/ZED.EXE` and
  run `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander`.
- For a march that must wait for another force, `0x997a9..0x997d4` calls
  `0x9d42c` for the current territory and then writes task state 2 and its
  current-territory target without checking the dispatch result. The engine
  now retains the same staged assignment when its own staging-point
  validation fails. `test_unreachable_staging` exercises two active groups
  through the normal heavy AI pass with an unreachable staging point; the
  engine's path and reservation validation remain approximations. Native code
  temporarily sets global `0x152dbc` around dispatch; its effect on staging
  selection remains unverified. Inspect
  with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 40 @
  0x997a9' -c q data/Z/ZED.EXE` and run
  `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander`.
- On arrival in the target territory, `0x99894..0x998a1` issues its flag
  order and then records state 1 and the destination as target, without a
  dispatch-result test. The engine now records the assignment even when its
  own reachability check rejects the flag point. `test_unreachable_flag`
  exercises this transition through the normal heavy AI pass; existing
  engine path validation and its pending-order gate still apply. Inspect
  with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @
  0x9984c' -c q data/Z/ZED.EXE` and run
  `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander`.
- `0x9d390` values a potential donor squad, caps it at 65535, and requires
  the donor territory's remaining own strength to be at least
  `16*weight*importance` with native word/sign checks. `0x9d330` chooses
  the largest eligible donor; `0x9d115` compares defending strength and
  adjacent donors. Defence and reinforcement are ported as of 2026-11-06
  (below); priority territories, alerts for attacked buildings, repairs,
  cranes, bridges and APC cargo remain unported.
- Native strategy is disabled by multiplayer dispatcher gates at
  `0x9b21b..0x9b23d`; the engine now schedules this single-player commander
  for team 1 only. It does not create new computer teams in multiplayer.
- The single-player front end leaves an incidental RNG seed. Engine AI
  deliberately starts from the retail network seed **0x3039** (previously
  established at `0x49c77`) for repeatability; there is no attempt to guess
  the front end's random history or share the cliff-decoration RNG stream.

Task records persist only stable unit IDs, squad IDs and territory indices,
not retail addresses or duplicate simulation objects. Save extra data and
consistency hashes include native clocks, phase, estimates, allocation,
RNG seed, task targets and pending orders. The expanded Z extra record
rejects older incompatible Z saves by its existing size check.

Reproduce the settings and numeric vectors with:

```
make build/bin/tests/z/test_commander
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander
```

The test also checks native radar slot behavior, the disadvantaged intelligence
boost, delayed-command save/replay, farther valuable territory preference,
force gating, initial manufacturing selection and boarding with one reservation
per territory. The previous test requiring the authored AI to take every flag
within 90 seconds was removed: its deadline and all-out allocation were not
native evidence. Full-suite/build verification is recorded with the commit.

Final verification: full `make -j4` succeeds without compiler warnings;
`env SDL_VIDEODRIVER=dummy make -j4 test-z` passes all **24 suites**.
Headless `--check` succeeds on LEVEL01/05/09/13/17, covering desert,
volcano, arctic, jungle and city. A LEVEL01 BMP was rendered and visually
checked after conversion to a temporary PNG; no converted runtime asset
or new image dependency was introduced.

## Retail main menu and multiplayer setup (2026-10-18)

### Provenance and method

The installed executable is still the Watcom DOS/4GW LE image described at
this document's start. SHA-256 fingerprints for this investigation:

- `ZED.EXE`: `3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`
- `WARDATA.PAC`: `3a17f168f1b7231be3bac5d324afb1311451aeb4da224b998754851aa035e035`
- `SPRITES.RSC`: `56b79cfaf489bdbcd9fd658c583d01ed31dd4e7b8575042b4fd8c216a3f5f6e8`

No retail execution or web reference was used. The previous temporary radare2
installation recorded in REFERENCES.md was absent, and no `r2` was available
on PATH. The existing ignored C LE/fixup reader `reverse/z-ui/examine.c` and
Apple LLVM's disassembler were the local fallback. Both code addresses and
fixed-up data pointers below use the relocated image addresses. Focused dumps
are `frontend.txt`, `main-draw.txt`, `multi-render.txt`, `multi-maps.txt` and
`net-render.txt` under ignored `reverse/z-ui/`; the durable conclusions follow.

### Confirmed image layout (and correction)

`WARDATA.PAC/MANE.LBM`, `MULTI.LBM`, `NET.LBM`, `HSCORE.LBM`, `DIRECT.LBM`
and `MODEM.LBM` all decode to 320x200 pictures with their own 256-entry CMAP.
These six members are **uncompressed eight-plane FORM ILBM**, 64850 bytes
apiece, not the chunky compressed PBM previously claimed in Z_FORMATS.md.
Their BMHD has width 320, height 200, planes 8, masking 0 and compression 0;
the BODY stores eight 40-byte planes for each scanline. This disproves the
old blanket PBM/ByteRun1 description; it must not be used to decode this UI.

The complete backgrounds already contain labels, frame furniture and dim
buttons. RSC overlays contain substantial surrounding background, rather than
just glyphs or button faces. Draw them at their native origins and restrict
input with independent hitboxes. Sampling artwork to guess a button's bounds,
recoloring states or centering overlays by their image dimensions is wrong.
Native font sprites must use the active screen's CMAP, as must the overlays.
The main-menu CMAP applied to multiplayer artwork produces visible noise.

### Confirmed main-menu controls

Entry `0x51d1e` sets the front-end clip to 320x200. `0x56896` loads
`MANE.LBM` through the string at `0x1487c9`; `0x565e0` is the shared screen
loader. `0x549c4` draws the base menu sprite 1129 at (16,24), and the two
Quit pieces 1134/1135 at (24,128)/(144,128).

The English control table begins at `0x146232`: each record contains four
u16 bounds (inclusive), then hover, left-click and secondary function pointers.
The labels are New Game, Load Game, Replay Level, Multi-Player and High Score.

| Control | Inclusive native bounds | Highlight image and origin |
|---|---|---|
| New Game | (35,58)..(100,69) | 1118 at (16,24) |
| Load Game | (35,72)..(98,83) | 1119 at (16,32) |
| Replay Level | (34,86)..(105,99) | 1120 at (16,48) |
| Multi-Player | (34,99)..(108,113) | 1121 at (16,64) |
| High Score | (34,113)..(91,127) | 1133 at (16,80) |
| Quit | (56,154)..(121,168) | hover: 2869/2870 at (24,136)/(144,136); pressed: 1136/1137 at (24,128)/(144,128) |

The one-pixel shared edges in the original table are retained through table
order. `0x54b58` onwards sets hover flags; `0x54c3c` onwards commits clicks.
`0x52062` dispatches New Game; `0x520a3` dispatches High Score;
`0x520b0` Load Game; `0x520bd` Replay Level. New Game reaches `0x566b1`,
then the level-start path `0x569c6`. The main menu is not a fabricated
"Single Player / Multiplayer" splash: New Game is its single-player entry.
`0x521be` loads `HSCORE.LBM`, with the dismissible OK control in the artwork.

`0x57002` draws the proportional front-end font: ASCII 33..90 starts at RSC
830; lower-case a..z starts at 888. `0x571c2` selects this bright set, and
`0x571d1` selects the corresponding set 84 images later. The 91 advance
bytes for ASCII 32..122 live at `0x11cc84`; space is explicitly handled as
an eight-pixel advance. They are committed as C literals in the menu loader.
This is different from the HUD's CHARS.BIN font.

Space needs a valid blank font cell as well as its advance. Leaving its
glyph index at -1 made the shared text renderer substitute `?` (confirmed by
temporary logging: index -1, advance 8, 84 cells). The menu font now has an
empty 85th cell for space, reproducing the native advance-without-drawing
branch; the regression test checks that it is valid and has no pixels.

### Confirmed multiplayer layout and map lists

`0x52411` loads `MULTI.LBM` via the pointer at `0x11cd66`; `0x52abf`
draws it. The English multiplayer controls start at `0x146310`. The four
rows are Link Type, Level Name, Number of Players and Player Name.
The displayed values start at (200,63), (200,79), (200,97), (200,112).
The map arrow hitboxes are (281,79)..(288,90) and (291,79)..(298,90);
player-count arrows are the same x ranges at y=95..106. The count wraps
2..4 in `0x55663`/`0x556f6`. Cancel, Configure, and Connect have bounds
(18,168)..(60,182), (114,168)..(167,182), (223,168)..(274,182).
Disconnect uses (205,144)..(274,159).

Base overlays: 3591/3592 at (24,24)/(144,24); Cancel 3597 at (0,152);
Configure 3768 at (80,136); connection-status pieces 6647/6648 at
(168,120)/(288,120); Connect 3762/3763 at (168,144)/(288,144); arrow-bank
3598 at (264,48); value-field 6653 at (197,59). The instruction at
`0x52b18` places 3769 at (80,256), outside the 200-line clip. It is **not**
evidence to move a right-hand cap to a guessed onscreen position. The
background already supplies the normal right-hand art.

Map and player hover overlays are 3040/3041 at (24,32)/(144,32), and
3042/3043 at (24,48)/(144,48). Their arrows have their own authored images
3602..3607. Cancel hover/pressed are 3595/3596. Connect hover is
3764/3765 at (184,144)/(304,144), pressed is 3766/3767 at those origins.
After connecting, `0x52f67` draws disabled Start 6912/6913 at
(176,144)/(296,144); enabled hover is 6640/6641, pressed is 6642/6643.

`0x55134` indexes three pointer-selected eight-byte map lists at `0x11cd35`.
The lists themselves start at `0x11cd41`, `0x11cd49`, `0x11cd51`:

- Two players: levels **26, 27, 28, 29, 31, 32**.
- Three players: levels **40, 38, 22, 37, 39**.
- Four players: levels **33, 35, 24, 23, 21**.

0xff terminates each list. `0x53102` uses the same selection and indexes
LEVELS.DAT with a 240-byte stride to display the level name. These are the
16 maps exposed by the implementation, in native order. Showing every map
folder or silently using LEVEL01 for multiplayer would be incorrect.
`0x53247` opens `NET.LBM`, whose native options are Battle Group and Network
Type. Native serial/modem/IPX/NetBIOS transports are separate paths, not the
engine's UDP LAN protocol.

### Implementation boundary and remaining unknowns

The game's menu is an ordinary `menuitem_t` table driven by the engine,
following Dark Colony's ownership and lifecycle. Native RSC pictures are
loaded into menu-owned sheets, outside gameplay sprite IDs. IFF decoding and
integer scaling/centering live in the engine; no PNG asset, generated icon,
Python tool, native-format renderer callback or extra input loop was added.
The fit/letterbox policy is an explicit engine presentation choice, not a
claim about DOS pixel aspect correction.

New Game starts LEVEL01. Replay exposes installed campaign levels 1..20;
retail progress-based unlocking remains **unknown** and is not claimed.
Load Game reads verified open-rts `.sav` metadata in the user's Z directory
and schedules the driver's existing load operation; retail SAVE*.Z conversion
is not implemented. The High Scores background can be opened and dismissed;
retail HISC.DAT score rows remain undecoded and are not synthesized.
In-level Escape retains the existing engine Resume/Quit panel; native pause
and option screens are outside this front-end change.

The Multiplayer screen retains the retail fields, art and map/count lists.
Connect hosts the selected map and becomes Start when the roster fills;
Disconnect and Escape cancel the session. **Engine adaptation:** Configure
opens LAN discovery in the same native shell, with the level field offering
discovered host names and Connect joining the chosen game. Configure refreshes
discovery there. The transport, setup publication, peer count, launch and
error handling use `hud/m_net.c`; no retail modem, IPX or NetBIOS protocol is
emulated. Tests verify menu-driven host launches at all three player counts;
this is not evidence that Z's multiplayer simulation already matches retail.

### Reproduction

```sh
make
make build/bin/tests/z/test_menu build/bin/tests/z/test_menu_items build/bin/tests/z/test_images
env SDL_VIDEODRIVER=dummy OPEN_RTS_Z_UI_SHOTS=/private/tmp build/bin/tests/z/test_menu
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_menu_items
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_images
env SDL_VIDEODRIVER=dummy build/bin/z --check
env SDL_VIDEODRIVER=dummy build/bin/z --screenshot /private/tmp/z-main-menu.bmp
# Explicit map bypasses the front end:
env SDL_VIDEODRIVER=dummy build/bin/z data/Z LEVEL01/LEVEL01.MAP --screenshot /private/tmp/z-level01.bmp
```

The menu test checks original background/palette pixels at 2x, 4x rendering,
retail mouse hitboxes, keyboard navigation, replay/load selection, pause
resumption, LAN browsing, cancellation and multi-process host launch. The
shared image test covers uncompressed/ByteRun1 planar and chunky rows,
padding, palettes, truncated files, oversized chunks and runs crossing rows.

Final verification: full `make -j8` completed without warnings; all **24 Z
suites passed**. Native menu tests exercised save selection, LAN discovery
and joining, and two-, three- and four-player host launch. Dark Colony's
`test_menu --quick` and shared menu-item suite passed. Z `--check` loaded
252 objects and 512 terrain tiles. The game-generated main-menu screenshot
and the menu-test multiplayer, Start, join-browser and 4x views were inspected,
including a final rerun after correcting the blank space glyph.

## Commander service and defensive responses (2026-11-11)

Static disassembly of the DOS LE image with SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Radare2 was used with LE fixups applied. The heavy dispatcher at `0x9b1e4`
orders these passes after the offensive pass and before the final defence
pass. `0x4772d` routes ordinary CPU commands through the delayed order
queue (`0x98098`). The port uses that queue for service dispatch and return.

### Cranes, buildings and bridges

- `0x3e892` lists dead buildings in CPU territory. `0x9c58d` gives usable
  cranes (`0x9c880`, runtime type `0x24`) the nearest unassigned building
  by squared distance to `origin + footprint_cells * 8 - (8,8)`. It
  reserves the building at `0x9c948` and puts the crane on task 9. The
  ordered point is the signed offset at building type `+0x34/+0x35`.
  `0x9c948..0x9c9a4` reserves the building and assigns task 9 around the
  command dispatch, without a path-result check. The engine now keeps the
  reservation in its saved AI task when its own approach search fails,
  preventing another crane from claiming that building; it releases the
  reservation when the building is repaired, removed, or no longer owned.
  A failed approach discards a superseded pending AI command, while an
  already active movement is retained; native command/path failure timing
  is not established. `test_unreachable_crane_assignment` isolates a crane
  with blocked navigation, checks a competing crane, save/load and hash,
  and release after repair. Native reservation and invalidation can be
  inspected with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
  'pd 40 @ 0x9c948' -c 'pd 75 @ 0x9bc14' -c q data/Z/ZED.EXE`.
  `BUILDnn.DAT +0x1a` holds maximum HP and `+0x1c` holds current HP
  (`0x3e838`, `0x422a7`). The port retains a destroyed building in its
  native wreck state, then restores it and clears its old production
  queue once work completes. `0x24770` accumulates the crane's work at
  building `+0x39` until it reaches maximum HP.
- `0x299b5` clears the dead-bridge list. `0x29a3c..0x29a65` appends a
  collapsed bridge in CPU territory only when record `+0x0f` bit 0 is
  set. `0x9c68b` visits these after the buildings. Its ranking point is
  the bridge midpoint plus `(8,-8)` for horizontal bridges or `(0,-8)`
  for vertical ones. An assigned bridge can pass to a crane at equal or
  shorter squared distance. `0x9c9ae` installs the assignment and checks
  four points for terrain `0x2b`, in the order `(0,0)`, `(16,0)`, `(0,16)`,
  `(16,16)`. The port uses a reachable end of the span when that point
  cannot be routed to on the engine's cell grid. On takeover,
  `0x9c815..0x9c85a` assigns the displaced crane task 8 and dispatches its
  return before `0x9c86c` installs the new crane. The engine clears the
  displaced task's pending command and service reservation even if its fort
  return point is unreachable; otherwise the superseded bridge order could
  execute later. `test_bridge_takeover_unreachable_return` exercises this
  ordering and verifies the old crane does not reclaim that bridge.
- `0x24675` uses the high nibble of vehicle body `+6`, copied from weapon
  record `+0x20` at `0x50c1d`. The Crane's byte is 120, so the work rate
  is seven HP per 70 Hz frame. A collapsed bridge starts at signed HP -1.
  `0x24893`/`0x24946` restore the deck when work finishes. `0x9c4f2` sends
  idle cranes and Fire Trucks outside the CPU fort territory to fort
  origin plus `(80,200)` on task 8. `0x9bc08` uses the same return order
  when a crane's work is complete or its assignment is invalidated.
  `0x9c538` writes task 8 before `0x475d5` dispatches the order, without
  a path-result check, and does not clear task target or destination. The
  engine now preserves those fields and the assignment when its reachability
  check rejects the point. `test_unreachable_service_return` checks an idle
  Fire Truck through the normal AI pass with reachable and unreachable forts.
  CPU command dispatch `0x98098` calls `0x9821d` to remove an existing
  queued command for the same group before queuing the replacement. The
  engine likewise discards a superseded pending command even if its return
  point is unreachable; `test_task_seven` checks that path with stale
  service and enemy IDs. Engine path validation remains an approximation. Inspect with
  `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 55 @ 0x9c4f2'
  -c 'pd 35 @ 0x98098' -c 'pd 20 @ 0x9821d' -c q data/Z/ZED.EXE`.
- `0x13855` calls `0x29768` during startup. It copies BRIDGE record
  `+0x0a` (max HP) to `+8` (live HP), so LEVEL14 slot 0 starts at 600
  despite the file's 300 in `+8`. Zero at `+0x0a` initializes a collapsed
  bridge with a 600 HP maximum. `0x2a096` marks both inner lanes `0x2f`
  with `0x32` on the ends. `0x2a16d` restores those lanes to `0x17` with
  `0x07` on the ends and stamps both outer edges `0x2b`. Both preserve
  the tile-bank bit. `0x29a65` draws one broken-deck sprite per interior
  segment using the per-world pair copied to `0x117dd8` by `0x182d3`.

The engine uses persistent mobjs for bridges and buildings, stable IDs for
orders and ordinary sprite mobjs for bridge debris. The bridge receives
explicit terrain attack orders through the existing engine combat path. Its
HP, debris and terrain survive save/load. The follow-up below traces the
arm, crane egress, bridge effects and automatic rebuild.

### Vehicle repair and order validation

`0x9c39b` selects usable idle reserve vehicles whose HP is strictly below
`floor(max_HP/2)`. `0x9c42c` scans the 35 building slots for live CPU repair
facilities. `0x9c335` ranks them by squared distance to the footprint
ranking point and rejects distances of 256 pixels or more. `0x9c485`
orders the vehicle toward the type's `(31,28)` entry and writes task 11.
`0x79cf9` tests the repair facility and `0x79d08` admits one vehicle at a
time. The engine plans to a reachable cell outside the footprint and holds
the vehicle there while it is in the bay.

`0x9c4de..0x9c4e8` writes task 11 after dispatch without testing whether the
destination is reachable. Native `0x991c4` skips general idle-task cleanup
for non-mobile reserve groups (except task 7), so an unreachable order is
not immediately cleared by that path. Correction: retaining that failed
assignment indefinitely could prevent repair after the route or facilities
change. The engine now holds task 11 until the next heavy AI pass, then
releases it for another search, using the existing saved AI clock; this retry
is engine policy, as native cancellation and failed-path lifecycle remain
unknown. For a successful approach it retains the existing saved service ID
until active service ends, so a cancelled or completed bay visit releases the
task. `test_unreachable_vehicle_repair` checks save/load and hash, a newly
opened route, capture and destruction of the old facility, and replacement
with another; `test_repair_facility` checks reachable entry, bay loss and repair.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 45 @ 0x9c485' -c 'pd 45 @ 0x991c4' -c q data/Z/ZED.EXE`.

`0x7a065..0x7a091` calls `0x41ae1` with `max(1, missing_HP / 20)`.
The admission path `0x79cf0..0x79d1a` checks for a free bay and
`0x79f7d..0x7a03f` checks ownership, but neither rejects full-health
vehicles. Open-rts now accepts an explicit immediate or queued repair
order for a full-health friendly vehicle and continues an existing approach
if health reaches maximum on the way. `test_full_health_repair` executes
both command forms through entry and release and checks a health change
during approach. Automatic AI repair retains its separately traced
below-half-health selection rule.
The initial stock is `floor((1 + max(1, missing_HP / 20)) * 880 / speed)`.
`0x3fd5c` uses the ordinary production accelerator. Every 17 facility
ticks, `0x3fe09` computes `remaining_seconds = stock / rate / 17`; for a
nonzero result the vehicle gains `1 + missing_HP / remaining_seconds`.
The bay releases the unit at full HP when stock runs out. A change of
ownership releases it at current HP (`0x3fdaa`, `0x3fe67`). The port uses
the same 17 Hz time conversion as existing Z production.

### Other dispatcher passes

- `0x9be16` picks the first owned fort or territory with importance >32.
  With enemy strength present it directs reserve units at an enemy
  there. `0x5969a` records a building's attacker in territory `+0x15`.
  `0x9bf90` finds the first owned territory with an active enemy record
  and consumes the alert when a local unit is ordered to engage.
  The port records the actual damage source and uses normal attack targets
  for the resulting pursuit.
- `0x9cc83` scans 20 unit slots per heavy pass. Flag `+0x6f & 0x10` is
  set on CPU manufacture by `0x5103e`. Eligible reserves outside CPU land
  return to the nearest owned territory, unless a live lockout and
  `cpu_strength - human_strength - 16 * weight * importance >= 0`
  justify holding. The engine scans live unit IDs with a saved cursor.
- `0x9bba5` checks mobile groups' target territories through `0x9ce49`.
  A target outside CPU land without a capture lockout sends a group with
  a home back there. The port checks the territory of the group's active
  enemy target or movement goal. Native path-order and targeting sentinels are
  represented by the engine's ordinary movement and attack orders.

Recheck the native disassembly and the focused regression cases with:

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pD 0x7c0 @ 0x9c272' -c 'pD 0x1e5 @ 0x9bc08' \
  -c 'pd 35 @ 0x7a03f' -c 'pd 13 @ 0x41ae1' -c q data/Z/ZED.EXE
xxd -g 1 -l 26 data/Z/LEVEL14/BRIDGE14.DAT
make build/bin/tests/z/test_commander
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander
```

## Zod reference: factory rally routes (2026-11-12)

**Confirmed remake behavior, not a retail executable finding.** Zod revision
`5ccb43ab76ee08c9f624906fb465dc3ba76a7a35`, `zserver_events.cpp` rally
messages and `zserver.cpp` manufactured-unit setup supply factory waypoint
lists. A selected open-rts producer now accepts a map-click rally point or
the shared waypoint route; Stop clears it. New mobile units inherit the
route. Existing units keep their previous orders. The shared produced-unit
hook runs after exit spacing, so the exit order cannot erase the rally.
`test_production` verifies ownership, invalid paths, replacement, travel and
clearing; StarCraft's gameplay test verifies its existing rally destination
survives the same hook ordering. Rally markers and target-object rally orders
are not implemented by this change. In Zod's separate factory-window branch,
`zplayer.cpp:4244..4255` explicitly creates `MOVE_WP` with `ref_id = -1`;
the preceding selected-unit branch chooses pickup and other target-specific
actions. Thus the factory-window code alone does not establish that clicking
a crate should create a pickup rally order.

## Zod reference: APC crew and ejection (2026-11-12)

**Zod cannon re-entry policy:** pinned Zod `zserver_events.cpp` sets
`just_left_cannon` on every robot released from a cannon; its idle and
`CheckOpportunisticGrab` searches in `zobject.cpp` exclude cannons while
that flag is set. An explicit enter waypoint clears it, and
`CloneMinionWayPoints` propagates the leader's value to followers. This is
fork behavior for the already-adopted voluntary ejection command, not a
confirmed retail rule. Open-rts now saves and hashes the per-robot flag,
retains it across ordinary movement, and clears it for the squad when a
board order begins, including a queued board when it reaches the front.
The internal AI board path shares that clearing rule. Its detour continues
to use native candidate ranking before this eligibility check, rather than
Zod's separate candidate-list ranking; idle auto-entry is not introduced.
APC ejection does not set the flag. Z save layout 21 records it.
`test_detour` exercises movement suppression, save/load and consistency,
direct and queued board orders, resumption of automatic entry, and squad
isolation; `test_capture` checks the APC exception.

**Voluntary ejection and empty-hull damage:** pinned Zod `exit_vehicle_event`
clears the drivers and leaves the same hull at its position with neutral
ownership; its `ProcessMissileDamage` also considers neutral objects. The
engine now registers a voluntarily abandoned APC or gun as an empty object
with the native effect-health units used by `0x61bb9..0x61bd5` (body HP
divided by 25, at least one), so its shell-impact pass can damage it and a
subsequent boarding releases its slot. The voluntary command is Zod policy,
not a traced retail conversion: it keeps the existing hull position and HP
until the next impact. It uses the first free represented native effect slot;
if all 200 are occupied, the ejected hull remains as an unslotted object and
is considered after slotted effects, preserving Zod's damageable hull rather
than claiming native allocation parity. Unrepresented native effects also
make the represented slot order approximate. `test_combat` covers all five
ejectable types, free and full slots, shell damage without a duplicate unit
hit, save/load and reboarding.

**Ordered boarding reach correction:** `0x7afc9..0x7aff4` squares the
differences between the empty effect's origin (+0/+2) and robot's origin
(+0x2c/+0x2e), and allows boarding at a sum at most 400. Explicit boarding
orders now use the same native-origin test as opportunistic detours; the
former centre-to-centre test could board too early from one side and too
late from the other. `test_capture` exercises an explicit order through
`Z_Ticker` at origin offsets +21 and -20 pixels. Reproduce with `r2 -q -e
bin.cache=true -c 'pd 35 @ 0x7afb1' -c q data/Z/ZED.EXE` and
`SDL_VIDEODRIVER=dummy build/bin/tests/z/test_capture`.

**Confirmed in the Zod remake, not yet confirmed in ZED.EXE.** At pinned
revision `5ccb43ab76ee08c9f624906fb465dc3ba76a7a35`,
`src/zserver.cpp:RobotEnterObject` gives an entered object the robot's driver
type and health. For an APC it also absorbs each member of the leader's minion
list, with no distance check. `src/vapc.cpp:ResetDamageInfo` takes the driver's
weapon and multiplies its damage by the crew count. `src/zserver_events.cpp`
`eject_vehicle_event` restores the drivers' individual health and neutralizes
the vehicle; `src/zcannon.cpp` and `src/vapc.cpp` permit ejection, but
`src/zserver.cpp:MakeAllFortTurretsUnEjectable` excludes fort turrets.

The engine represents Zod minions by its existing live same-team squad and
stores the members' type, health, robot record and grenade count while aboard.
Squad IDs are eight-bit and can wrap, so they are an approximation of Zod's
explicit minion membership, not permanent unique group identities.
The U key and sidebar EJECT button submit `TC_UNLOAD`; ejection restores those
members and leaves an empty APC or gun. Starting APCs and guns without a stored
crew use a Grunt driver, as in Zod's cannon setup. APC bullets and Tough shells
now resolve separately per stored crew member. APC projectile effects and exact retail
cargo/driver mutation remain **unknown or unported**; separately traced
driver-dependent reload and range are described below.
The save layout is versioned for the added crew state. Reproduce with:

```sh
make build/bin/tests/z/test_capture build/bin/tests/z/test_hud
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_capture
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_hud
```

**Native APC reload (ZED.EXE SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`):**
`0x6375a` saves the boarding robot's fire-rate byte +0x75, and APC setup
`0x638ac..0x638c3` restores it, using 80 only when that byte is zero. The APC
action dispatch entry 0x38 points to `0x1e9dc`; `0x1ea4a..0x1ea59` loads
`100 - rate` plus half that value, with a signed overflow fallback. For the
shipped robot rates this is 30 native frames for Grunt, Tough, Sniper and
Laser, and 3 for Psycho and Pyro. `G_WeaponCooldown` now uses the authored
driver stats and that formula, including when the body has been damaged.
`test_combat` covers all six driver types through actual attack dispatch,
boarding, save/load, and real ticker intervals. In its stationary fixture
the engine fires at 18-tic intervals with a Grunt and 6 with a Psycho;
the shared attack animation and 30 Hz quantization affect those intervals,
so the 70 Hz native reload alone does not prove full firing-timing parity.
This does not establish the native APC's projectile or damage dispatch.
Inspect with `r2 -q -e bin.cache=true -c 'pd 12 @ 0x6375a' -c 'pd 22 @
0x638ac' -c 'pd 30 @ 0x1ea0d' -c q data/Z/ZED.EXE`.

**Native APC range:** `0x50df7..0x50e04` stores the robot weapon's range
in +0x71 and doubles it into the unit's +4 range. On APC conversion,
`0x63900..0x63917` copies that saved robot +0x71 through body +0x27 to
body +5 and the APC's +0x71, then doubles it into +4. The engine now uses
the authored C range of the current driver: 120 pixels for Grunt, Tough,
Psycho or Pyro, 144 for Sniper and 136 for Laser; none of the six shipped
robot types has a shorter range than the APC's 120-pixel baseline.
`test_combat` checks each exact boundary, live target selection, boarding
and save/load. Its general centre-distance comparison remains an
engine approximation; this does not prove native target acquisition parity.
Inspect with `r2 -q -e bin.cache=true -c 'pd 20 @ 0x50df1' -c 'pd 18 @
0x638fc' -c q data/Z/ZED.EXE`.

**APC projectile dispatch, partial trace:** `0x1ea5c..0x1eb02` iterates
group member slots and caps a salvo at 12 port attempts. The branch at
`0x1f037..0x1f0d1` dispatches the stored driver class: Tough (3) calls shell
creation `0x59ed1`, Pyro (15) uses flame creation `0x5a099`, and other
classes including Laser (16) use bullet creation `0x5af81`. The scanner loop
at `0x1eacd..0x1eaed` retries a port while CH is unchanged; in its normal
mode a successful shot increments CH and moves on to the next group member.
Target choice among four scanned targets and skipped or blocked ports are
not yet implemented.

The separate coordinate-target path `0x1eb04..0x1ec12`, called at
`0x58090` and `0x58cc7`, sets mode +0x12dd2b and loops once per group
member at `0x1eb86..0x1ebfd`. For each Tough it dispatches a separate shell
through `0x1ed92` and `0x1eeb4`; unlike the scanner loop, this path has no
12-port-attempt cap. It adds independent random offsets -8..7 pixels to
the target coordinates at `0x1ebc1..0x1ebdd`. Open-rts applies those
pixel bounds to the existing target selection anchor, using its deterministic
Z combat coin keyed by each projectile ID; that is not the native random
stream and the engine's anchor is an approximation of the native coordinates.
Its reload at `0x1ec07`
also differs from the scanner reload at `0x1ea4a`. Open-rts now spawns a
separate Tough shell with individual damage per stored crew member, matching
the coordinate-target path's multiplicity. It applies that rule to all APC
attacks with a common target: native mode selection, port acquisition, native
random sequencing and the alternate reload remain unmodeled.
The single-target implementation therefore does not establish complete APC
combat parity. Bullet-equipped APCs also apply the driver's single-shot damage
and vehicle armor separately for each crew member, rather than multiplying
damage before one armor and driver-hit roll. Each roll uses the existing
deterministic Z coin with a per-shot salt, not the retail random stream;
the engine applies all shots to its single current target and stops if that
target is removed or changes team. For a Pyro driver, the coordinate-target
loop `0x1eb94..0x1ebb3` increments each member's byte +0xb0 modulo 16 for
every driver class and dispatches Pyro flame only when the resulting phase
is below 4. The scanner loop
`0x1eab2..0x1eacb` instead uses a threshold of 10. Open-rts applies the
coordinate-target gate to its single-target attacks, retaining each member's
phase through boarding, ejection and save/load. At the time of this trace,
solo Pyro still used an immediate hit; the 2026-11-13 implementation below
adds the native flight and area-fire core for solo Pyros. APC Pyro remains an
immediate-hit approximation, and native APC mode selection remains unknown. The robot
record is initially zeroed at `0x5109c..0x510a3`. Correction: constructor
`0x5117d..0x51185` then assigns byte +0xb0 to `0x70d37() & 15`, so zero
is not its final initialization. Open-rts initializes each newly placed or
manufactured unit's phase using its saved and hashed combat RNG, including
each produced squad member; crew transfers retain the saved member phase.
The combat RNG is a separate deterministic stream rather than retail's
global stream, and direct test-created mobjs do not pass through the normal
Z unit creation paths. Other possible uses of +0xb0 remain untraced.
`test_production` checks startup and produced squad phases and save/load;
`test_combat` covers per-crew advancement. Reproduce with `r2 -q -e
bin.cache=true -c 'pd 90 @ 0x5108c' -c q data/Z/ZED.EXE`.

**APC Pyro mode selection and firing boundary (2026-11-13):** The two native
Pyro dispatch modes are now traced to separate callers. The coordinate-target
mode starts at `0x1eb04`, called from the APC unit-update branch at `0x58090`
and the direct coordinate handler at `0x58cc7`. In the first caller,
`0x58054..0x58073` reads the APC's stored `+0x50/+0x52` destination; it invokes
`0x1eb04` only when reload `+0x78` is zero. `0x1eb04` sets global mode
`0x12dd2b`, advances each crew member's +0xb0 phase modulo 16, uses Pyro's
phase `<4` gate, perturbs the supplied destination by independent
`(rand & 15) - 8` coordinates, and sends each eligible slot through
`0x1ec13`. Its Pyro branch at `0x1ef4a` launches `0x5a099` from the APC's
`+0x2c/+0x2e` origin toward the randomized global destination. The APC
scanner is separate: `0x1ea0d` enters `0x1ea5c` when reload is zero and the
four scan masks find a target; it advances phases, applies Pyro's different
`<10` gate and sends accepted ports through `0x1ec13`. Its Pyro branch
`0x1f0d1` computes a target from the selected scan port and calls the same
`0x5a099` creator. The scanner has its own 12-port-attempt cap and reload
calculation. These traces prove both modes create traveling flames, and that
the mode changes phase gating, target acquisition/aim and dispatch cadence.

The engine attack callback cannot yet select either native mode faithfully.
`P_Attack` calls `Z_Attack` with a single target mobj after
`find_attack_target`; `attack.target` does not preserve whether the target
came from an explicit command or automatic acquisition. `Z_Attack` has no
coordinate target argument or command provenance. Reusing its mobj anchor for
the native coordinate mode would substitute an object target for APC
destination +0x50/+0x52; using its one target for scanner mode would bypass the
four native scan masks and selected port. The shared native flame projectile
creator is confirmed, but invoking it from the current callback would require
inventing which mode, target point, scan port, and phase gate apply. Therefore
this pass intentionally leaves APC Pyro's current immediate-hit approximation
unchanged and adds no partial firing state. The unresolved implementation
boundary is the missing Z attack-origin/mode distinction and coordinate attack
dispatch; once that is represented, both native modes can share projectile
initialization while retaining their separate target and phase logic.

The pinned Zod classes `reference/zod/src/vapc.cpp`, `rpyro.cpp`, and
`eflame.cpp` confirm APC and Pyro visuals and a flame visual that creates
`EPyroFire`, but provide no authoritative native mode-selection or area-damage
rule. They are not used to fill this native gap. Reproduce the native trace
with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 48 @ 0x58040'
-c 'pd 48 @ 0x58c80' -c 'pd 40 @ 0x1ea0d' -c 'pd 55 @ 0x1eb04' -c 'pd 42
@ 0x1f0d1' -c 'pd 18 @ 0x1ef4a' -c q data/Z/ZED.EXE`; inspect the engine
boundary with `rg -n 'find_attack_target|Z_Attack\(' play/p_mobj.c
games/z/p_capture.c`.

**Flame impact detail:** `0x5a099` creates the projectile with +0x2a set
to 1. Impact `0x593b5..0x593c6` checks that byte and calls `0x595e6`,
then `0x59678`; it bypasses the ordinary `0x8476c` blast call at
`0x593d3`. In `0x595e6`, the loop counter starts at one and is saved while
the random effect ID is formed: `(rand & 7)`, with zero changed to one,
plus 70. Thus it attempts one effect of ID 71..77, not 70..77 effects.
The subsequent effect and damage lifecycles remain to be traced before
replacing the current instantaneous flame approximation. Inspect with
`r2 -q -e bin.cache=true -c 'pd 35 @ 0x5a099' -c 'pd 45 @ 0x593aa'
-c 'pd 45 @ 0x595e6' -c q data/Z/ZED.EXE`.

**Fire Truck immunity to ground fire:** In ZED.EXE SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
the flame area pass sets global 0x14c05f before the unit scan at
`0x86946..0x8694d` and clears it afterward. During that pass,
`0x86cc4..0x86ce7` protects unit type 0x26 (Fire Truck) from health damage,
clears its unit +0x62 bit 2, sets +0x87 mask 2, and sets word +0x8e to 2. The engine now
applies the health exemption to its current immediate Pyro and APC Pyro
flame approximations, while preserving APC member-phase advancement.
It does not yet model those native state effects or the fire projectile
and persistent area. Grenades and other explosion damage remain separate.
`test_flame_fire_truck` uses ordinary attack dispatch for both Pyro and APC,
checks a vulnerable control unit, and verifies a Pyro grenade still damages
the truck. Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
-c 'pd 50 @ 0x868ef' -c 'pd 35 @ 0x86ca4' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_combat`.

**Flame effect lifecycle, partial:** `0x5969f` allocates a 40-byte effect
record via `0x4a5d7` (200 slots), places its coordinates, selects the
25-byte descriptor at `0xe5974 + 25 * effect ID`, stores terrain-derived
DL in effect +0x22 and copies projectile +0x1e into effect +0x26. The
descriptors 71..77 name the flame art. On alternating global steps,
`0x4a677..0x4a6fc` dispatches those seven sprite IDs to `0x4aa53`.
That routine advances a four- or six-frame cycle depending on sprite ID;
at each wrap, it calls `0x4ab23` and then `0x868ef`. The latter invokes
terrain damage and selects units in a 24-by-24 coordinate box, filtering
the stored team. Unless effect +0x22 is 127, each wrap subtracts 8 and
removes the effect when the signed result is negative. `0x4ab23` can alter
damage and lifetime behavior according to terrain/object checks. The
damage byte comes from global `0x144d9b`, set to 20 at `0x472b0` and also
written from a data byte at `0x50dc9`. Ground fire is a recurring area effect,
not a single immediate hit. Reproduce with `r2 -q -e bin.cache=true -c
'pd 45 @ 0x5969f' -c 'pd 45 @ 0x4a677' -c 'pd 75 @ 0x4aa53' -c 'pd 45
@ 0x868ef' -c q data/Z/ZED.EXE`.

**Flame initialization and terrain lookup:** spawn dispatch
`0x50cbc..0x50ccd` selects `0x50dc6` for class `0x0f` (Pyro), which copies
its weapon record +0x20 into both global `0x144d9b` and the unit's +0x63.
Startup `0x472b0` supplies 20 before such a spawn; the global may therefore
change when a Pyro is created, rather than being stored per flame.
`0x595e6` looks up the 16-pixel map cell with `0x5fcdd`, reads its terrain
byte at cell storage +0x4000 masked by 0x7f, and indexes table `0x1157a7`
for the effect's initial +0x22. For example table entries 0, 8, 16, 40,
and 51 are 6, 50, 12, 100, and 127 respectively; these are terrain indices,
not a random lifetime. The special +0x22 value 127 avoids lifetime
decrement at the normal damage wrap. In `0x4ab23`, if the coordinate checks
at `0x281da`/`0x29fd8` find an active building or an eligible bridge, damage
is scaled by global `0x11d4cd` as `max(1, damage * factor / 100)`.
`0x281da` scans 35 BUILD records with nonzero health and inclusive descriptor
footprints; flag `0x14aa50` would permit type 2, but startup `0x3ded8` converts
type-2 Fort records to type `0xff`, which `0x281f2` skips. Forts therefore do
not participate in this lookup. If no building covers the point, `0x29fd8`
scans 12 bridge rectangles, skipping records whose flags +0x0f contain bit 2.
Startup at `0x4734c` writes factor 24 (the
executable's static byte is 50); direct xrefs show this as the only write
instruction to the factor, though indirect or dynamically generated writes
are not excluded. Correction:
although `0x4aafb` contains a decrement-by-one path based on a flag set by
these checks, `0x4aaf9` unconditionally jumps past it to the subtract-eight
path. No incoming branch to `0x4aafb` was found in the linear disassembly,
so the one-step path is not claimed reachable. Inspect with `r2 -q -e bin.cache=true -c 'pd 30 @ 0x50cbc' -c
'pd 15 @ 0x50dc6' -c 'pd 12 @ 0x5fcdd' -c 'px 64 @ 0x1157a7' -c
'pd 45 @ 0x4ab23' -c q data/Z/ZED.EXE`.

**Ground-fire BUILD/bridge damage scaling (2026-11-13):** the complete
damage route confirms `0x4ab23` runs immediately before `0x868ef` on every
flame animation wrap. It performs `0x281da` at the fire's exact coordinates;
if a live BUILD record matches, it scales DL by 24 percent (integer division,
minimum 1). Otherwise it calls `0x29fd8`; an intact bridge rectangle uses the
same scaled value. The subsequent `0x8476c` pass receives that adjusted DL,
calls `0x3edc2` to damage the matching BUILD record, then calls separate
effect and tile paths (`0x8523f`, `0x84f9d`, `0x27e0f`). Thus a BUILD under
the fire both scales area damage and itself loses the scaled amount. A bridge
is only used as the scale gate in this traced route: `0x29fd8` has no HP write,
and the following `0x8476c` passes contain no bridge HP update. Fort type 2 is
normalized to `0xff` during startup and is not a BUILD hit. The engine models
this by scaling recurring unit damage and damaging a matching non-Fort
building; an eligible bridge remains undamaged. The test
`test_pyro_building_bridge_damage_scale` checks unscaled 20
damage without a match, 4 damage with BUILD or intact bridge, direct 4 damage
to BUILD, Repair Facility scaling in its lower half and at the inclusive
64-pixel edge (but not at 65), no bridge HP damage, and scaling off after
destroying that same registered bridge. This does not claim the unrelated
native effect-object / tile pass at
`0x84f9d` is fully reproduced. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 45 @ 0x4ab23' -c 'pd 65 @ 0x8476c'
-c 'pd 90 @ 0x3edc2' -c 'pd 40 @ 0x29fd8' -c 'axt @ 0x11d4cd' -c q
data/Z/ZED.EXE`.

**Pyro travel and ground-fire implementation (2026-11-13):** native
`0x19e72` toggles global `0x10e91b` on each main update; `0x4a617` walks the
200 effect records on each top-level pass. `0x4a677` checks available
display-list capacity before it reaches each record. At `0x4a6c2`, a
nonzero global skips the flame-frame, damage and lifetime branch but still
allows the record traversal and timer work to continue. When the value is
zero, sprites 557, 469, 5836, 5840, 5844, 5848 and 5854 dispatch to
`0x4aa53`. Open-rts models the alternating gate using native 70 Hz steps.
The projectile records the exact impact step; the newly linked fire thinker
can then consume only later native steps in that same engine tic. The cursor
is saved and hashed, so save/load retains the correct gate phase. It does not
model capacity-driven suppression because presentation list occupancy is
renderer-dependent here.

`Z_Attack` now creates an invisible, nonblocking projectile mobj for a solo
Pyro. The authored eight-facing muzzle offsets and 0x60ed5 launch lookup are
used; projectile speed accelerates 1, 2, 3, then 4 pixels per native update,
and the flight stops on the traced terrain-height threshold. Arrival creates
one ground-fire mobj at impact minus (3,3), with one effect ID 71..77 selected
by `(combat_rng & 7)`, remapping zero to one. The lifetime lookup is the full
128-entry table at `0x1157a7`, indexed by the impact terrain ID masked with
0x7f. Each selected 4- or 6-frame cycle follows the corresponding native
sprite count; on wrap, the implementation applies the inclusive +24,+24
team-filtered damage box and subtracts 8 lifetime, preserving 127 as
permanent. Fire Truck health immunity remains active for this area pass.
Area candidates use their native anchor: +8,+8 for robot and gun classes,
+16,+16 for class-1 mobile vehicles. Byte lifetime decrements wrap at 8 bits;
the native signed test removes a flame when bit 7 becomes set. Thus terrain
76's authored lifetime 246 expires on its first cycle wrap, unlike an
unbounded integer decrement. The Z save layout is now 27; new state IDs are
appended after the prior `S_BULLET` value so existing state IDs stay stable.
Class selection reads the actor type's immutable traits, not transient
runtime movement flags such as the ones cleared while a vehicle is being
serviced. If an otherwise valid unit lacks its actor descriptor, the native
unit-kind table supplies the class fallback.
The engine combat RNG is deterministic and separate from ZED.EXE's global
random stream, so random effect choices are structurally equivalent but not
sequence-identical. The regular native source-attribution semantics have
not been recovered; damage currently has no retained attacker pointer.

The pinned Zod remake (`reference/zod/src/eflame.cpp` and
`epyrofire.cpp`) independently confirms a traveling Pyro visual effect that
creates `EPyroFire` at arrival, and 4/6-frame fire variants. Zod advances
those visuals every 0.06 seconds and has no native area-damage model in these
classes. Its timing is not used for this native implementation. A focused
`test_pyro_flame_lifecycle` verifies no immediate hit, delayed damage and a
save taken immediately after impact. `test_pyro_fire_geometry_and_byte_lifetime`
checks robot, vehicle and gun anchors at the inclusive boundary, Fire Truck
immunity, terrain 76's high-bit expiry, class-one tanks with `MF_MOBILE`
cleared and missing actor metadata, two native update phases and impact
save/load. `test_pyro_cadence` verifies firing cadence and recovery save/load.
Reproduce with `make build/bin/tests/z/test_combat` and
`env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_combat`.

Still unknown or partial: exact projectile art selection/rotation;
display-list exhaustion effects; active-building and bridge checks in
`0x4ab23`; the separate 100-record map-object damage pass; native source/kill
attribution; and the flame-specific unit movement reaction at `0x59894`,
whose bounds and register anomalies are described above. APC Pyro attacks
still use their existing crew-phase immediate-hit approximation. No claim is
made that these paths match retail yet.

**Flame sprites and area geometry:** descriptors 71..77 at `0xe6063`
select base sprite IDs 5836, 557, 469, 5840, 5844, 5848 and 5854,
respectively. `0x4aa74..0x4aaa5` wraps IDs 557, 5848 and 5854 after six
advances; the other four wrap after four. Frame begins at zero. The effect
pass is gated by global `0x10e91b` at `0x4a6c2`, but also by display-list
limit checks at `0x4a695..0x4a6bd`; these calls alone do not prove a fixed
offscreen simulation period. The unit candidate rectangle starts at the
effect coordinates and ends at +24,+24, with both edges inclusive.
`0x64364..0x643bd` tests each unit's top-left +8,+8, or +16,+16 for class 1,
against those edges. Separately `0x88a7f` scans 100 other object records
within absolute coordinate differences <=24 on each axis; it is not the
unit rectangle. The implementation now uses ordinary mobjs for the flight
and persistent fire, and applies the traced unit-area geometry. Native
display-list-capacity coupling, map-object damage, building/bridge scaling,
and the flame-specific in-flight unit response remain unimplemented.
Inspect with `r2 -q -e bin.cache=true -c 'px 175 @ 0xe6063' -c 'pd 65 @
0x4a677' -c 'pd 30 @ 0x4aa74' -c 'pd 35 @ 0x868ef' -c 'pd 40 @ 0x64364'
-c 'pd 45 @ 0x88a7f' -c q data/Z/ZED.EXE`.

**Flame flight and impact, partial:** `0x5a099` uses the common projectile
initializer `0x5a39e`, which allocates one of 50 44-byte records through
`0x592a8`, retains launch and aim coordinates, owner/team and a Bresenham-like
major-axis movement state. `0x592df` iterates these records and `0x592ff`
dispatches movement through the direction table at `0x148bb0`. At arrival
`0x593aa` subtracts (12,24), then flame creator `0x595e6` adds (9,21):
the effect origin is impact minus (3,3) pixels. Although `0x59637..0x59655`
calls the random generator twice and shifts the results, subsequent `mov
ax,0` instructions discard both values, so this routine adds no random
offset to the effect origin. Earlier aim selection/scatter and projectile
speed still need tracing. The separate `0x88a7f` callback scans 100 64-byte
map-object records, excludes unused and several flagged/state cases, and
for eligible objects within ±24 pixels sets state fields and calls
`0x8790a`; that routine dispatches visual/audio and object-specific work.
The semantics of these object fields and resulting gameplay changes remain
partly unknown. Further trace: `0x88a7f..0x88b12` invalidates each selected
record's x word before calling `0x8790a`. That function starts the animation
whose embedded debug name is `burst_an` (`0x6c292..0x6c2b8`), and its
subsequent `an_shrap` callback at `0x6c2ee..0x6c32c` calls `0x86963`
with strength 10. The latter calls `0x8476c`, invokes another `0x88a7f`
pass, and selects nearby units for damage through `0x64309` and `0x86ca4`.
This is a potential secondary and chained gameplay effect, not merely a
visual callback. The record-type mapping, animation callback timing, and
complete damage flags and ordering remain unresolved; do not apply a
generic immediate second blast to ordinary map objects. Reproduce with
`r2 -q -e bin.cache=true -c 'pd 55 @ 0x88a7f' -c 'pd 50 @ 0x8790a'
-c 'pd 45 @ 0x6c292' -c 'pd 80 @ 0x86963' -c q data/Z/ZED.EXE`.
`0x6d093` additionally suppresses that animation when global `0x10f33a`
is nonzero and returns if its animation allocator fails; successful setup
installs `0x6c2ee` as its later callback and a 400-unit field at +0x12.
Consequently the secondary blast is conditional on successful animation
allocation, and that field alone does not establish its delay. The scanned
64-byte records are constructed at `0x875c7`; their +0x20/+0x21 and +0x3d
come from a 16-byte type descriptor at `0x14c309`. Their semantic types
are not yet identified.
The Pyro firing action calls `0x60ed5`, which supplies its +0x76
weapon speed and derives a facing-dependent launch position; object targets
pass through `0x75cc1`, while the alternate coordinate branch at `0x60f54`
computes an accuracy-dependent spread via `0x64250`. Flame creation forces
projectile +0x17 to 16 while retaining the original speed in +0x16; each
`0x59c2b` update adds 16 to +0x17, and movement `0x5a4c8` uses the smaller
of +0x17 shifted right four and +0x16. Thus a speed-4 Pyro flame accelerates
through major-axis steps of 1, 2, 3, then 4 pixels, limited by remaining
distance. This is separate from the existing constant-speed shell model.
`0x59c71..0x59ca0` also stops flight when the terrain-height table exceeds
the projectile's recorded launch threshold. Reproduce with `r2 -q -e bin.cache=true -c 'pd 55 @ 0x5a39e' -c
'pd 30 @ 0x592a8' -c 'pd 55 @ 0x593aa' -c 'pd 45 @ 0x595e6' -c 'pd 55
@ 0x88a7f' -c 'pd 45 @ 0x8790a' -c 'pd 75 @ 0x60ed5' -c 'pd 40 @
0x5a4c8' -c 'pd 45 @ 0x59c2b' -c q data/Z/ZED.EXE`.

**Flame in-flight unit response:** while still traveling, the flame branch
`0x595d5` invokes `0x59894` after the terrain check. It looks up candidates
around the stored aim, excludes same-team units, class 2 and several state
flags/actions, requires each candidate's +8,+8 position to be within 32
pixels of the aim on both axes, and compares squared distance from the
projectile's current position with a threshold derived from unit byte +2.
For a passing candidate it derives a destination using two random -8..7
values, sets unit +0x62 bit 0x40, calls `0x7ba32` (sets speed modifier +0x89
to 2), and `0x7ba9a` (starts movement toward that destination where permitted).
This is a flame-specific movement reaction and does not establish that the
previously traced generic missile reaction action 0x2b displaces units.
One test in this routine reads `[ebp+0x67]` while EBP refers to the 44-byte
projectile record. The [LEVEL20 radius probe](#flame-radius-and-destination)
confirms its effect for a supplied candidate with unit byte +2 set to 40. Given
the 44-byte stride, for projectile slots 0..47 that address is byte +0x0f
of the slot two positions later; for slots 48 and 49 it is beyond the
50-record array. It is not the candidate unit's +0x67. Another apparent
register anomaly at `0x599f0` adds the second random value to AX while the
following sign test and y-coordinate arithmetic use BX. A literal port
would preserve those reads and register effects; treating them as intended
unit flags or symmetric scatter would be an unsupported correction.
Inspect with `r2 -q -e bin.cache=true -c 'pd 12 @ 0x595d5' -c 'pd 105 @
0x59894' -c 'pd 45 @ 0x7ba9a' -c q data/Z/ZED.EXE`.

**Further mode investigation:** the wrapper at `0x1e9dc` calls the ordinary
vehicle pass `0x57dd6`, then calls the scanner at `0x1ea0d`; that scanner
returns without a salvo when all four scanned target bytes are `0xff`
(`0x1ea17..0x1ea44`). The coordinate path at `0x58090` instead receives
unit words +0x50/+0x52 after temporarily copying them to the body coordinates;
the call at `0x58cc7` receives coordinates returned by `0x764e8` after its
carry check. These call sites establish distinct acquisition paths, but do
not establish a reliable mapping to open-rts automatic versus ordered attacks.
More precisely, the `0x58cc7` caller is reached from `0x58b03`: it passes
body words +0x0e/+0x10 into `0x764e8`, rotates body facing +0x15 towards the
result, and only enters dispatch `0x58bc5` once aligned and unit +0x78 is
zero. After successful APC dispatch, `0x58bab..0x58bb0` reloads from the
unit's +0x75, overwriting the body-based reload in `0x1ec07`. This differs
from the scanner's 1.5-times unit reload and from the independent coordinate
call at `0x58090`; selection between these paths remains unproven.
The path through `0x58b03` is also reached when unit +0x67 bit 0x80 is set
(`0x58040..0x58044`). `0x771f9..0x7723b` encodes an object reference in
body +0x0e/+0x10 using sentinel `0xef1f` and the target's unit-record offset,
then sets unit +0x62 bit 8 and +0x67 bit 0x80. This establishes an
object-target route into that firing path, but does not establish whether
the target arose from a player order, automatic response, or both. The
scanner wrapper executes the vehicle pass before checking its own cooldown,
so a coordinate shot in that pass can suppress the scanner in the same pass.
Do not infer such a mapping solely from their names. Inspect with `r2 -q -e
bin.cache=true -c 'pd 20 @ 0x1e9dc' -c 'pd 25 @ 0x1ea0d' -c 'pd 30 @
0x58040' -c 'pd 80 @ 0x58b03' -c 'pd 28 @ 0x58c80' -c 'pd 28 @
0x771f9' -c q data/Z/ZED.EXE`.
`test_combat` checks three Grunt bullets against infantry, three Sniper
bullets against tank armor, individual driver/body hit outcomes and the
three-Pyro firing phases, independent crew phases, and save/load. `test_capture`
checks phase preservation through boarding and ejection. `test_combat`
also checks scatter bounds and variation, identical
aims and consistency hash after restoring the same state, independent shell
impacts, save/load and a full 21-member salvo. Inspect with `r2 -q -e bin.cache=true
-c 'pd 90 @ 0x1ea5c' -c 'pd 65 @ 0x1eb64' -c 'pd 65 @ 0x1effd' -c q
data/Z/ZED.EXE`.

## Task 7, automatic bridge reconstruction and crane poses (2026-11-11)

The DOS LE image is `data/Z/ZED.EXE`, SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Addresses below are relocated virtual addresses. The code object starts at
VA `0x10000`, file offset `0x62a00`, with size `0xb0254`.

### Task 7

- **Confirmed.** The table at `0x18d388` has 240 records of 22 bytes.
  `0x9c125` resolves the CPU lead through the parallel 72-byte records at
  `0x1943f8`. `0x9bc34` admits task 7 to the service validation pass.
  Its target is the lead unit's `+0x28` pointer, with `0x2084` skipped.
  `0x9bc89` checks the building's territory owner, and `0x9bdb9`
  keeps the assignment while signed building HP at `+0x1c` is strictly
  between zero and maximum HP at `+0x1a`. Otherwise `0x9bcc9` queues
  the CPU fort approach at `(+80,+200)` and `0x9bd14` writes task 8.
  Task 7 bypasses task 9's reservation cleanup at `0x9bc9e`.
  `0x991d7` also recognizes task 7 and allows it into the idle cleanup
  even without the ordinary mobile-task flag.
- **Assignment unknown.** Auditing table references, immediate and
  register stores to the task byte, and wider stores covering that byte
  identified direct assignment values `-1,0,1,2,3,4,5,6,8,9,10,11`.
  The indexed access at `0x9de1a` tests `+0x10`, and the register
  store at `0x9c9e5` writes a crane index into a **bridge** record.
  `0x98798` is a wider store in the territory table. `0x9a996`
  explicitly assigns **6**. Native save/load writes/reads the entire
  `0x14a0`-byte task table at `0x1c378`/`0x1cf06`. The ten installed
  `SAVE?.Z` files are 43-byte empty slots and contain no task snapshot.
- **Disproven lead.** `0x431a8` initializes the damaged-building list
  at `0x1fa9e4`. `0x3e8af` appends living buildings below maximum HP
  through cursor `0x1426c8`. The references traced for these addresses
  only initialize or append. The dead-building list at `0x1fa958` does
  have a reader, `0x9c58d`, which assigns task 9. The Fire Truck's
  action at `0x24c14` does not assign the commander task. The port
  handles task 7 with an existing unit target and leaves its dispatch
  unresolved.

#### Indirect writes and retail runtime follow-up

**Confirmed statically.** The LE fixup audit found 61 targets in
`[0x18d388,0x18e828)`. Sixty target the table base. The one interior
reference targets `0x18d398`, the indexed flag test at `0x9de1a`.
`0x9c0fc`, `0x9cc29` and `0x9cd1c` derive rows with a stride of
22. Their accesses use the active or flags bytes. The pointer calculation
at `0x7789a` is discarded by `pop eax`. `0x4f248` initializes row
offset 0 and flag offset `+0x10`. `0x9d9eb` writes `0xff` to the task
byte of each valid CPU lead before applying any opening order. The save
writer at `0x1c378` and loader at `0x1cf06` are the confirmed bulk
copies covering `+0x11`. A save could restore a previously stored 7.
These paths establish no gameplay source for that value.

**Retail runtime.** The fingerprint above ran unmodified in DOSBox-X
2026.10.01, build `f1c4414`, on a disposable copy of the game data.
`0x10227` checks for the native `/CD` argument. The emulator used a
Sound Blaster Pro 2 at IRQ 5/DMA 1 to match `DIG.INI`. Breakpoints in
New Game selected LEVEL20 through the normal level loader. In this run,
CS was `0x160` and DS was `0x168`, both with base zero. Code loaded
at static VA plus `0x1af000`. The task table relocated to `0x31d388`,
buildings to `0x31ad2c`, units to `0x301aa8`, and the damaged list
to `0x38a9e4`. Data objects have different relocation deltas. Confirm
addresses from the loaded operands on a new launch.

- **Confirmed.** Setting `BUILD20.DAT` record 6 to 750/1500 HP on disk
  still produced a full-health CPU radar at startup. `0x3ec33` copies
  max HP to current during building initialization. Setting current HP
  to 750 after that pass put the radar pointer `0x31af0c` in the
  damaged-building list. With CPUPLR group 15 at slot 0, 64 consecutive
  hits at the heavy-pass call `0x9b4a4` sampled all 240 rows. All 64
  samples showed the radar on the list at 750/1500 HP. The 14 active
  rows yielded 896 observations of tasks 0, 1, 3 and `0xff`. No
  active row held 7 at that checkpoint.
- **Disproven Fire Truck fixture.** `ROBOTS.DAT` group 15 resolves to
  Fire Truck weapon 14, category `0x0d`. Replacing group 16 with 15
  at `CPUPLR20.DAT +0x792` spawned infantry at `(1568,384)` in
  unit slot 16, type `0x04`, category `0x0d`, CPU squad 120.
  `0x50fd0` initializes the infantry. Its conversion switch at
  `0x50cbc..0x50d1b` has a Crane case (`0x0c`) and no Fire Truck
  case (`0x0d`). A second trial placed an empty Fire Truck at
  `(1568,400)` using unused `OBJECT20.DAT` record 14. The ten
  fixture bytes appeared in the loaded object data, and the
  instantiated world table contained no object at those coordinates.
  `0x1843b..0x1843e` explicitly skips placed object type 37
  (`0x25`), the Fire Truck, before the object initializer at
  `0x4a184`.
- **Stock Crane control.** With the original LEVEL20 files restored,
  unit 16 was an occupied CPU Crane (type `0x24`, squad 120).
  The radar stayed on the damaged list at 750/1500 HP for 32
  consecutive samples at `0x9b4a4`. The Crane's row stayed
  `0xff` throughout. The 14 active rows yielded 448 observations
  of tasks 0, 1, 3 and `0xff`, with no 7 at this checkpoint.
  Setting the radar's HP to zero put its pointer on the dead
  list at `0x38a958`. A memory breakpoint on the Crane's task
  byte caught `ff -> 09` at linear EIP `0x24b9a8`, immediately
  after the store at `0x9c9a4`. The debugger changed HP and the
  retail dispatcher assigned task 9.
- **Debugger positive control.** At the validator call `0x9b645`,
  the debugger seeded task 7 into row 120 and set the lead's
  `+0x28` target to the radar. `0x9bdb9` ran with EBP on the
  row and EAX on the lead. It retained 7 at 750/1500 HP. With
  HP restored to 1500 and the call replayed, a linear memory
  breakpoint on the task byte recorded `07 -> 08` at the
  instruction immediately after the native store at `0x9bd14`.
  The debugger supplied the 7.

**Inferred.** The damaged list, Fire Truck handlers and task 7 validator
are consistent with a service path whose producer is absent or disabled
in this build. The two adjacent return instructions at `0x9c58b` and
`0x9c58c` provide no evidence of a producer by themselves. Breakpoint
samples cover the tested campaign state at a specific point in the heavy
pass. A gameplay trigger for task 7 remains unverified.

Reproduce the relocation audit and relevant disassembly with:

```sh
rabin2 -R data/Z/ZED.EXE | perl -ne '
  if (/(0x[0-9a-f]+)\s*$/i) {
    $va = hex($1);
    $refs{$va}++ if $va >= 0x18d388 && $va < 0x18e828;
  }
  END { printf "%x %u\n", $_, $refs{$_} for sort {$a <=> $b} keys %refs }
'
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 20 @ 0x18418' -c 'pd 26 @ 0x3ec07' \
  -c 'pd 25 @ 0x50cb3' -c 'pd 12 @ 0x9bdb9' -c q data/Z/ZED.EXE
```

For the fixtures, use a copied game directory. Set
`CPUPLR20.DAT +0x792` to `0f` and `BUILD20.DAT +0x1fc` to
`ee 02`. In the placed-object trial, set `OBJECT20.DAT +0x8c`
to `20 06 90 01 25 0e ff ff ff ff`. Mount the copy as the DOS
drive and run `ZED.EXE /CD`. In the DOSBox-X debugger with the
relocation layout above:

1. Break at `160:201062` and use `SMV 2D61D9 02` for New Game.
   Break at `160:205739` and use `SMV 293D63 14` for LEVEL20.
   At the first gameplay AI update (`160:24A1E4`), use
   `SMV 31AF28 EE 02` to damage the radar.
2. Break at `160:24A4A4` for each passive sample. Use
   `MEMDUMPBIN 168:31D388 14A0 TASKS.BIN` and
   `MEMDUMPBIN 168:38A9E4 8 LIST.BIN`, then continue. In the
   task dump the value and active bytes are at `22 * row + 0x11`
   and `22 * row + 0x15`. Check the placed-object trial with
   `MEMDUMPBIN 168:2753F0 A OBJECT.BIN` and
   `MEMDUMPBIN 168:3504D0 1F40 WORLD.BIN`.
   For the stock Crane trial, restore the original files and
   repeat with runtime HP 750. At the final sample, set
   `SMV 31AF28 00 00` and arm `BPLM 31DDE9`. On the first
   `00 -> FF` initialization stop, resume to catch `FF -> 09`.
3. For the positive control, break at `160:24A645` and use
   `SMV 302650 0C 0AF 31 00` and `SMV 31DDE9 07`. Prefix
   `AF` with zero so the debugger treats it as a number. Check
   the retained task at `160:24A64A`. Set `SMV 31AF28 DC 05`,
   clear the execution breakpoints and arm `BPLM 31DDE9`. Use
   `SR EIP 24A645` and `RUN`. The newly armed watchpoint may
   report `00 -> 07` from its initial comparison. Resume to
   observe the native `07 -> 08` at linear EIP `0x24ad18`.

#### DOS demo and other retail editions

The five Renegade language archives and the DOS Games Archive package all
contain the same `ZED.EXE`. The Virgin archive contains a second build.
Both are 32-bit x86 DOS/4GW LE executables. Their first code object starts
at VA `0x10000`, file offset `0x58000`, with size `0xa1a04`.
The embedded assembly stamps agree with the ZIP entry timestamps.

| Demo | Version | Timestamp | Bytes | Executable SHA-256 |
| --- | --- | --- | ---: | --- |
| Renegade, five languages | `0.013071HS` | 1996-08-13 13:39 | 2,190,905 | `03af8dae03838e4037e6bd19b7ac4b9979cffb25fe6d43adc3442a9b5f40b720` |
| Virgin | `0.013062HS` | 1996-08-12 19:51 | 2,190,937 | `96990c3f583c62a253119943c10701b72406e56158e7973e9b97d3b154c7c0b9` |

- **Confirmed.** The two demos have identical bytes in the commander
  interval `[0x8bae5,0x90d75)` after masking the same 877 four-byte LE
  fixup locations. The task table bases are `0x17accc` (Renegade)
  and `0x17acec` (Virgin), with 240 rows of 22 bytes. Both have 56
  fixups to the table base and one to `+0x10`, the flag test at
  `0x90b6a`. The two references outside the commander interval
  initialize row offsets 0 and `+0x10` (`0x4a58b`) or discard the
  computed pointer (`0x6d6ba`). The installed retail build has four
  additional save/load references to the task table.
- **Confirmed.** Both demos read task 7 in the idle cleanup at
  `0x8bf27` and the service validator at `0x8e984`. The validator
  tests signed current and maximum building HP at `0x8eb09` and
  changes a finished or invalid order to 8 at `0x8ea64`. The native
  return-home pass recognizes occupied Fire Truck type `0x26` at
  `0x8f280` and assigns **8** at `0x8f288`. The neighboring
  `0x8f2db` and `0x8f2dc` return immediately. No LE fixup or
  relative near call or jump to either stub was found in the
  demos or at their retail counterparts. The dead-building
  dispatcher starts at `0x8f2dd` and the Crane assignment writes
  **9** at `0x8f6f4`. No task 7 store was identified.
- **Disproven lead.** The damaged-building pointer list
  (`0x1e49fc` in Renegade, `0x1e4a1c` in Virgin) has one fixup
  into its 35-entry span, at its initializer `0x3f116`. The three
  fixups to its cursor (`0x131a4c` or `0x131a6c`) initialize it
  at `0x3f121` or append through it at `0x3bebc` and `0x3bec5`.
  No consumer was identified.
- **Confirmed.** Both demo placement loops skip Fire Truck object
  type `0x25` at `0x1881f`. The opening-squad conversion
  `0x4c00a..0x4c069` includes Crane category `0x0c` and omits
  Fire Truck category `0x0d`. Both `ROBOTS.DAT` versions retain
  group 15 with robot 15, weapon 14, and category `0x0d` at weapon
  offset `+1`. The bundled `LEVEL06` placement and CPU files are
  byte-identical across the six publisher archives. None of the 86
  active object records has type `0x25` or Crane type `0x24`.
  No active CPU starting group is group 15. The 36 loose retail
  `OBJECTnn.DAT` files also contain no active type `0x25` and
  the corresponding `CPUPLRnn.DAT` files contain no active group 15.
  The demo compare against `0x25` at `0x9d41c` belongs to a
  format-string parser. Its branch calls the field parser at
  `0x9d60d`, which reads decimal widths and `*`.
- **Confirmed.** Fire Truck group 15 is at zero-based index 17 in
  the retail manual production cycle at `0x12ecb9`. The forward
  chooser at `0x2515e..0x25175` wraps before index 17 when the mode
  byte `0x10e91e` is zero and before index 16 when it is nonzero.
  The reverse chooser at `0x251c5..0x251db` wraps to index 16 or 15,
  respectively. Neither mode's ordinary product cycle reaches Fire
  Truck. The same forward bounds appear in the demo at `0x2265e`.
- **Retail copy and scope.** The `ZED.EXE` in the RetroGames.cz
  DOS FAT16 image matches the installed retail fingerprint
  `3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`
  byte for byte. The executable's embedded version is `0.011862MM`.
  Regional DOS v1.00 pressings and the 1998 native
  Windows `Z and Z Expansion Kit` are cataloged. No independently
  verified executable from those pressings was available for this
  comparison. The indexed Windows rip advertises a fan patch.
  The Bitmap Brothers' 1996 single-player guide omits Fire Truck
  from its vehicle roster on page 4 and its multiplayer guide does
  not mention it. Both guides predate Z95.
- **Retail save.** The same image contains a populated 576,590-byte
  `SAVE0.Z`, SHA-256
  `3d1769461c185d0b2c7981007e70b778f29f78f9ce7df049629b0066b6facecc`.
  Its eight-byte tag at file offset `0x2b` is `0.011862`, the
  version prefix written by `0x1bb7f`. The 58 write lengths from
  `0x1bb1c` through `0x1c367` total `0x3ce8a` bytes, locating
  the task table copied by `0x1c389` and restored by `0x1cf17`.
  The save-time pointer fixup at `0x1d895` changes row dwords at
  `+0`, `+4` and `+0x0c`. Task and active bytes retain their
  in-memory offsets. Only rows 120–123 are active. Their task bytes
  are `00 00 ff ff`, and none of the 240 rows contains task 7.
  This is one saved state from the matching DOS build.

**Unknown.** These static comparisons establish no gameplay assignment
of task 7 and no build with an enabled Fire Truck. The existing validator
port has no verified trigger to add.

Reproduce with the `ZED.EXE` extracted from each publisher ZIP. For
`base`, use `0x17accc` for Renegade or `0x17acec` for Virgin.

```sh
unzip -p "$zip" ZED.EXE > "$exe"
shasum -a 256 "$exe"
rabin2 -R "$exe" | perl -ane '
  BEGIN { $base = hex shift @ARGV }
  next unless $F[-1] =~ /^0x/;
  $va = hex $F[-1];
  print if $va >= $base && $va < $base + 0x14a0;
' "$base"
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 18 @ 0x18801' -c 'pd 26 @ 0x4c001' \
  -c 'pd 20 @ 0x8e958' -c 'pd 13 @ 0x8eb09' \
  -c 'pd 17 @ 0x8f262' -c 'pd 8 @ 0x8f2da' \
  -c 'pd 12 @ 0x3f111' -c 'pd 8 @ 0x3bebc' -c q "$exe"
```

With `SAVE0.Z` extracted from the FAT16 partition at LBA 63 in
`z.img`, reproduce the saved task check with:

```sh
perl -e '
  local $/;
  $save = <>;
  for $row (0 .. 239) {
    ($task, $active) = unpack("x17Cx3C", substr($save, 0x3ce8a + 22 * $row, 22));
    printf "%d %02x\n", $row, $task if $active || $task == 7;
  }
' SAVE0.Z
```

#### Z95 Replay Expansion Kit (2026-11-12)

The Replay edition archived by Abandonware France contains a
387,500,032-byte `ZAndZExpansionKit.ISO` with volume label `Z95VOLUME`
and a volume creation stamp of 1998-03-02 18:51:12 UTC. Its SHA-256 is
`9fc5aaa9b7f3c3bb787ebf4b679137abe162aa9b0dd65ea3254793c1e2d93634`.
The analysis used `Z/WINZ.EXE` directly from the disc image. No installer
or fan patch was run. The disc image was not independently matched to
a physical pressing.

`WINZ.EXE` is 2,016,256 bytes with SHA-256
`feab885dd04f5ee76a53d89e14f73847049e7bfa335cbdcb4e9ba26c233bf22e`.
Its PE32 header has timestamp `0x34fae468` (1998-03-02 16:55:04 UTC),
Microsoft linker version 5.10, a preferred image base of `0x400000`,
and no base relocation directory. The Rich header includes
`Cvtomf510` and the image imports DirectDraw, DirectInput and
DirectSound. The commander code retains the DOS register and table
conventions, with extra DS prefixes on EBP accesses. The `.text`
section starts at VA `0x401000`, file offset `0x400`, and has
`0x9e400` bytes on disk. Addresses here use the preferred image base.

- **Confirmed task 7 consumer.** The heavy dispatcher calls the
  validator at `0x477b31 -> 0x47810c`. It iterates 240 task rows of
  22 bytes at `0x524b80` alongside 72-byte lead records at
  `0x52bbf0`. Task is row `+0x11` and active is `+0x15`.
  The idle cleanup at `0x45478c` and validator at `0x478139`,
  `0x4781a5` and `0x47822b` compare the task against 7.
  The validator resolves the lead's target at unit `+0x28`.
  After the ownership check, `0x4782c4` retains the order
  only if signed current building HP `+0x1c` is positive and below
  maximum `+0x1a`. The return path queues the fort approach
  `(+80,+200)` and stores **8** at `0x47821c`.
- **Assignment unverified.** Scanning every little-endian 32-bit
  window in `.text` found 60 operands equal to the task table base.
  The only genuine interior references are the active and flags
  tests at `0x47a485` and `0x47a48e`. Two other interior
  matches are bytes from relative calls at `0x42b35a` and
  `0x493f79`. Row-derived stores assign `ff,00,01,02,03,04,05,06,08,09,0a,0b`.
  The opening pass at `0x47a04e` initializes the task to `ff`.
  The apparent register writer at `0x478f78` stores a Crane index
  in a **bridge** record. Save and load at `0x46f1b6` and
  `0x46fd65` copy all `0x14a0` bytes, so the loader can restore a 7
  from an existing save. No gameplay writer of 7 was identified.
- **Confirmed damaged-building and service paths.** The damaged
  list at `0x5a4820` is initialized at `0x446663`. Its cursor at
  `0x5a3ed8` has only the initializer and the append accesses
  at `0x44314f` and `0x443158`. The dead-building list at
  `0x5a4794` has a dispatcher at `0x478b03` that reaches the
  task **9** store at `0x478f33`. The two preceding `ret`
  instructions at `0x478b01` and `0x478b02` have no identified
  caller. The idle return pass recognizes runtime Fire Truck type
  `0x26` at `0x478aa5` and assigns **8** at `0x478aad`.
  The Fire Truck action at `0x48aa13` still exists.
- **Fire Truck availability.** The 25-byte object-name table places
  `Fire Truck` at VA `0x4b873b`, index 37. The 150-record
  map-object loop at `0x42cb62` explicitly skips type `0x25` at
  `0x42cb80`. The opening-group conversion at
  `0x44a2a5..0x44a304` handles Crane category `0x0c` and
  omits Fire Truck category `0x0d`. The manual product table
  at `0x5b3899` places Fire Truck group 15 at index 17.
  The forward and reverse bounds at `0x44ce0d` and `0x44ce7f`
  cap the cycle at index 16 or 15, depending on mode and level.
  The initial CPU production chooser at `0x47a9b2` also excludes
  category `0x0d` from each family list at `0x5d3988..0x5d39a5`.
- **Shipped maps.** All 92 loose `OBJECTnn.DAT` files retain
  150 ten-byte records. None places type `0x25` or wreck type
  `0x26`, and none of the 1,153 boardable object records uses
  weapon byte 14. `ROBOTS.EXP` (SHA-256
  `d1a2bc5f88f1fb66be9e47b79cd39dafb8c471bf8650d2e2bb3f72268c49c168`)
  maps group 15 at `0x4b1e` through robot 15 to weapon 14 at
  `0x583c`, category `0x0d` at weapon `+1`. No active entry
  in the 92 `CPUPLRnn.DAT` starting-group lists references it.
  The embedded object-name list in `ZEDITOR.EXE` includes Crane and
  omits Fire Truck. Dynamic editor options were not traced.

The Replay comparison was static. It establishes no shipped Fire Truck
map or gameplay assignment of task 7. The existing port retains the
verified validator without a new dispatch trigger.

The executable can be extracted from the verified archive by streaming
its ISO member. The on-disc executable starts at ISO sector 183814.

```sh
bsdtar -xOf jeu-01043-z-pcwin.7z ZAndZExpansionKit.ISO 2>/dev/null |
  dd iflag=fullblock bs=2048 skip=183814 count=985 |
  head -c 2016256 > WINZ.EXE
shasum -a 256 WINZ.EXE
objdump -d --x86-asm-syntax=intel WINZ.EXE |
  rg '0x524b(80|90|95)|0x5a(3ed8|4820)|0x11\], 0x7\b'
r2 -q -c 'pd 17 @ 0x42cb62' -c 'pd 26 @ 0x44a29a' \
  -c 'pd 22 @ 0x47810c' -c 'pd 13 @ 0x4782c4' \
  -c 'pd 14 @ 0x44665e' -c 'pd 16 @ 0x443126' \
  -c 'pd 18 @ 0x44ce0d' -c 'px 30 @ 0x5d3988' -c q WINZ.EXE
```

### Bridge timer and segment effects

- **Confirmed.** `0x29803` initializes bridge runtime stock at
  `record+0x140` to `BRIDGEnn.DAT[+0x12] * 17 * 100`, or `-1` for
  `0xff`. `0x1440d` calls `0x299b5` in the gameplay update. Its
  timer branch requires a collapsed bridge (`+0x0f & 2`), no crane
  reservation (`& 4` clear) and the automatic rebuild flag (`& 0x10`).
  `0x29a2f` subtracts 100 per 70 Hz frame and starts rebuilding only
  after stock goes negative. The displayed time at `0x298d2` uses 17
  decrements per displayed count. LEVEL31 slot 0 starts collapsed
  (`+0x0a = 0`) with flag `0x10` and input 58, for 987 updates
  before the deck opens. LEVEL32 has a distinct input of 105.
- **Confirmed.** `0x29bed` opens the deck with `0x2a16d` and queues
  one effect per interior segment. `0x4f57a` loads the four
  `VSHWING?.DAT` and four `HSHWING?.DAT` scripts from `WARDATA.PAC`.
  The chosen variant advances modulo four with each segment. The delays
  at `0x12dd9c` and `0x12dda4` are respectively `{0,4,4,10}`
  (horizontal) and `{0,4,4,6}` (vertical). The script header is 12
  bytes with layer count at `+0`, the pivot at `+6/+8` and the
  initial countdown at `+0xb`. `0x3e005` draws frames from
  countdown minus one down through 1. Each 10-byte layer starts with
  `u16 x, y, sprite`, with an all-zero triple skipped. Sprite IDs 0–16
  add the world base from `0x1430b0` via `0x45ae5`. `0x3e2ff`
  restores HP and resets the timer on the last segment's completion.
- **Confirmed.** If no segment effect can be allocated, `0x29d60..0x29d9f`
  immediately restores the bridge and resets its timer. Both this fallback
  and the last-segment path use record +0x0a as HP, falling back to 300 if
  it is zero. This does not make initially collapsed bridges 300 HP:
  initialization at `0x29783` first replaces their +0x0a with 600. The
  port's zero-effect fallback and initial 600 HP therefore match that path.
  Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
  'pd 15 @ 0x29783' -c 'pd 25 @ 0x29d60' -c 'pd 22 @ 0x3e2ff' -c q
  data/Z/ZED.EXE`.
- The port keeps the remaining ticks and the segment count on the bridge
  and plays the scripts on ordinary effect mobjs. A queued or active
  crane pauses the timer. The segment variant's first choice uses a
  deterministic local seed. The original effect-pool limit, script
  drawing flags and sound cues are outside the port.

### Crane animations

- **Confirmed.** `0x797ce` starts arm deployment at pose 0 on terrain
  `0x32` (bridge) or `0x3a` (ruin), retaining the anchor in
  `unit+0x8e/+0x90`. `0x79771` starts the hook at 1 on `0x2f`
  (bridge) or `0x38` (ruin). `0x24a2c` reads twelve 8-byte records
  per layer (`s16 x, y; u16 sprite, terminator`). The layer pointer list
  for buildings starts at `0x12ddcc`. `0x12dde8` points to four
  bridge lists in south, west, north, east order, indexed by the
  approaching hull direction divided by two. A pointer of `-1`
  ends a layer list. In the final pose, the last layer's terminator is
  `0xffff`. The frame records occupy `0x12de68..0x12e9a7`.
- **Confirmed.** `0x2454f` advances deployment every native frame.
  `0x2452c` reverses it on every other frame and `0x24ad0`
  swaps sprites 5930 and 5932 in reverse. `0x24aa8` applies the
  two flicker nibbles to 5922 and 5924. `0x245d4` turns the arm
  opposite the hull. `0x24615` rocks the hook through `1..7..2`
  while `0x24675` adds seven work HP per native frame. `0x7ea2b`
  queues hull 5794 + direction × 3 + track frame, arm 5818 + arm
  direction, and hook 5826 + hook frame. The arm offsets are at
  `0x14b454`, with `(+6,-3)` applied. The extra hook offsets are
  at **`0x14b464`**, a valid adjacent table. Rear hull directions
  3–5 queue the hook before the hull, using the unadjusted arm offset.
- **Confirmed egress.** When work stock reaches maximum, `0x2469d`
  sends a crane south to bottom + 16, west to left − 48, north to top
  − 48, or east to right + 48. `0x24770` sends it south of a building.
  Retail starts that movement during retraction and finishes restoration
  once it leaves the work area (`0x245df..0x24807`). The port plays
  deployment, work and reverse poses at the engine's reachable service
  point and issues the egress after retraction. Building sparks and
  crane sound cues remain unported. The work sheet and the ordinary
  vehicle layers both apply the rear hook occlusion, including in the
  factory preview.

The open-rts Z save signature changes with the added states. Saves created
with these states retain the in-progress timer, segment effects and crane
phase. This is static executable tracing with engine regression checks.

```sh
r2 -q -e scr.color=0 -e asm.lines=false -e asm.bytes=false \
  -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pD 0x5d00 @ 0x9821d' -c 'pd 30 @ 0x70251' \
  -c 'pd 36 @ 0x299b5' -c 'pxh 0x10 @ 0x12dd9c' \
  -c 'pxw 0x9c @ 0x12ddcc' -c 'pxh 0xb40 @ 0x12de68' \
  -c 'pd 70 @ 0x244cb' -c 'px 0x20 @ 0x14b454' -c q data/Z/ZED.EXE
xxd -g 1 -l 26 data/Z/LEVEL31/BRIDGE31.DAT
strings data/Z/WARDATA.PAC | rg '[HV]SHWING[0-3]'
make build/bin/tests/z/test_commander build/bin/tests/z/test_units
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_commander
env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_units
```

## Commander passes and unit statistics (2026-11-06)

Static reading of the same ZED.EXE (SHA-256 above) with a scratch Python
LE loader (fixups) and Capstone; nothing retail was executed. This adds the
heavy-pass branches the previous section left unported and replaces the
authored unit statistics.

### The heavy pass, in order

`0x9b1e3` runs every native frame: lockouts count down (`0x9cb40`), then
`set_unit_territories`, `attack_that_fort` (`0x99086`) and
`send_robots_to_flags`; everything after `reset_intel_delay` only runs when
the intelligence countdown (`0x152f24`) goes negative. That heavy part is,
in order: observations, `monitor_home_territories`/`adjust_for_unit_balance`
/`split_units` (ported before), `aggressive_opponent` (`0x98d58`), then
dead buildings and bridges, bored cranes, priority territories, buildings
under attack, `recapture_lost_territories`, `clear_recapture_flags`,
`check_CPU_player_units`, `check_units_homes`, repairable vehicles, unit
targets, repair orders and `check_defend_territories`.

Task record fields (22 bytes at `0x18d388`): +0 current territory, +4 target
territory, +8 strength, +0xc destination, +0x10 flags (1 cleared each
frame by `0x9dc00`, 2 recapturing, 4, 8 usable, 16 mobile), +0x11 task,
+0x12 frontier counter, +0x14 idle counter, +0x15 active. Task *i* goes
with group *i* (72 bytes at `0x1943f8`; +0xc is the group's home
territory, -1 until a defence donation or a stray-unit reroute sets it).
Task values established by their writers:

| Task | Meaning | Writer |
|---|---|---|
| -1 | idle | many |
| 0 | marching on a destination | `0x99f46`, `0x9959d` |
| 1 | at the destination, taking its flag (or entering the human fort) | `0x9989a`, `0x99d42` |
| 2 | waiting in a territory beside the destination | `0x997cb` |
| 3 | assaulting the destination | `0x99751`, `0x996f0`, `0x99813` |
| 4 | holding (garrisoning) a territory, target in +4 | `0x999c2` |
| 5 | going for an empty vehicle or gun | `0x99077` (ported before) |
| 10 | moving up to the frontier | `0x98e33` |

`aggressive_opponent` calls, in order: `0x9a1dd`+`0x99e3f` (ranking and the
first attack, ported before), then:

- `0x993ff`: for each marching task, if the strength bound for its
  destination (`0x995de`: usable+mobile tasks not idle/4/5) is below the
  required force (`0x9a054`), all of them become task 0 and `0x99e60` looks
  for more: the idle pool (`0x9a126`/`0x9a080`) must reach the *whole*
  requirement alone, or with the one garrison whose territory has the
  lowest value (`0x9937f`, last of equals) if that value is no more than
  the target's. Failing that, every task bound there falls back
  (`0x994d3` → `0x99502`: re-stage in its current territory, or stop where
  it is if barred there, and clear). An attack that has enough lets go of
  the tasks beyond the requirement, in table order (`0x9942a`), except
  against the human fort.
- `0x998c5`: a garrison leaves when its territory is lost or its
  reserve-adjusted value (`0x999e5`, below) drops under **500**.
- `0x9962c`, per offensive task: `0x99818` notices a captured destination
  (task -1, then `0x99910` garrisons it with idle forces standing there when
  its value is >= 500 and nobody holds it, assigning until the
  reserve-adjusted value is used up) or an arrival (task 1 and an order onto
  the flag at flag*16+4, one task per territory). `0x99abd` is the fort
  entry ported before. `0x99708`: a marching task waits next to the
  destination (task 2, staged in its own territory) while another task is
  still marching on or taking it; once the waiting strength reaches the
  requirement, everyone marching or waiting assaults together (`0x996c1`);
  a lone task beside the destination assaults at once; waiting tasks go in
  as they are once nobody is still marching (`0x997d5`). Adjacency is
  `0x9d61e`. `0x9a534` and `0x9a801` (buildings in the territory) are not
  ported.
- `0x993c7` drops a vehicle task whose territory has nothing left to board;
  `0x991c4` retires tasks idle for three heavy passes — tasks 2 (waiting)
  are exempt, which the port previously got wrong.
- `0x99149`: the first CPU-owned non-fort territory whose reserve-adjusted
  value is >= 500 and above its guards (`0x99976`) must have enough idle
  offensive force to make up the difference. It assigns only the first group
  as task 4 per pass; only that territory is considered in the pass.
  `0x99976` counts task-4 guards of the territory **and every gun anywhere**
  (the class-2 test skips the territory check); the port keeps that.
- `0x98ee1` vehicles (ported before), then `0x98d95`: an idle offensive task
  whose territory borders only CPU territories, with its group still and no
  queued order, after two such passes marches to the flag (+8) of the first
  CPU non-fort territory that borders someone else's (task 10).

`0x999e5`: `value * (100 - 100 * mobile / (mobile + reserve)) / 100`,
with the mobile budget at `0x152f3c` and the rest at `0x152f34`
(`0x9b775..0x9b79a`). Correction: the original multiplication is unsigned;
negative dword values are not clamped to zero (see the later reserve-value trace).

Lockout: a taken flag sets territory +0x16 to **510** (`0x79e69`); `0x9cb40`
counts it down once a frame and `0x79e04` refuses a capture while it is above
467. `0x9c174` recaptures while it is nonzero (above). The port counts it
from observed ownership changes; the existing 18-tic flag hold already
covers the capture refusal.

`0x9cb5e`: a reserve with a home, outside it, whose territory holds no other
team's strength, goes home through `0x9d42c`. Cranes (36), Fire Trucks (38)
and units in some actions are skipped; guns go through `0x651e2` (not
ported, they cannot move).

`0x9d115`: `0x9dc25`, called when a robot acquires a target in reach
(`0x581e1`, `0x782d4`, `0x758a9`...), lists the target if the robot is a
computer unit whose task is not mobile; `0x9dc00` clears the list each frame
before the robots update. For each listed enemy in a territory not its
team's where human strength >= CPU strength: the adjacent territory with
the most CPU surplus (CPU - human, signed 16) that can spare a squad
(`0x9d330`: the most valuable squad, by unestimated `0x983e0`, capped 65535,
whose loss leaves at least `16 * weight * importance` there) sends it
(`0x9d23c`, recording the donor's home); failing that any reserve in a
territory of no greater importance and enough surplus; failing that the
reserves in the threatened territory fall back to their home, or to the
nearest other own territory (`0x9cf33`). The port rebuilds the list from
computer reserves' current targets on the heavy pass.

The service and defensive response passes listed here were still missing
on 2026-11-06. See [Commander service and defensive responses](#commander-service-and-defensive-responses-2026-11-11).

### Destroyed-building automatic restoration

**Confirmed**, DOS `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
the 80-byte BUILD record's u16 +0x49 is a restoration setting, not the
Zod 600–660-second constant. `0x3e251..0x3e280` and `0x3ec90..0x3ecc1`
initialize runtime dword +0x45 to -1 for 0xffff, otherwise setting * 17 *
100. The per-building update `0x3e566..0x3e697` requires current HP
+0x1c == 0 and an enabled timer. It subtracts 100 each step, increased by
up to 75 for a team's held-territory percentage above 12 or 25 depending on
global 0x10e91e (`0x680b9`, `0x45e80`);
on negative stock it calls `0x3ece7` and reloads the timer. That call
queues a restoration effect if an effect slot is available. The effect
pool has 64 slots (`0x3dfb5`, `0x24cc0`); exhaustion skips the effect even
though the timer is reloaded. The runner `0x3dfb5` decrements slot byte
+0x0c, and when its pre-decrement value is 2 (`0x3e005..0x3e00b`,
`0x3e225`) calls `0x24ba3`, where `0x24bbb..0x24bbf` copies max
HP to current HP and `0x24bf1` clears the stored gun slots. The counter
wraps as a byte: a zero count becomes 255, while the separate 16-bit
comparison value becomes 0xffff; completion occurs when the byte later
reaches 2. The engine's unsigned byte decrement preserves this behavior.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 15 @
0x3dffc' -c 'pd 8 @ 0x3e225' -c q data/Z/ZED.EXE`. Active building
records in LEVEL01, LEVEL07 and LEVEL14 use 0xffff; LEVEL31 and LEVEL32
include 117 and 176. The separate live auto-mend paths at `0x3e7aa` and
`0x3e832` are skipped for zero-HP buildings. Global owner selector 0x125e58
is assigned later in this pass at `0x3e6d2`, so the previous selector is
used. The effect completion path can also write that selector at `0x3e2e0`,
and another conditional path writes it at `0x3e919`. The main loop calls
the building pass at `0x1452f`, before the effect runner at `0x156d8`, so
an effect completion can change the selector inherited by the next pass;
the conditional path's mode and full ordering remain unknown. The descriptor frame count is produced dynamically during
destruction: `0x3ee87` calls `0x6be75`, `0x6d89f..0x6d8a5` counts recorded
particle frames, and `0x6df39..0x6df44` writes the count to descriptor
bytes +0x0a/+0x0b without comparison, so the last completed recorded
particle wins. Boundary exit is a distinct path: `0x6e0e6` marks the
particle slot free directly, bypassing the descriptor write at `0x6df39`.
The upper bounds come from `(map_dimension / 2) * 32` at
`0x13621..0x13635`; lower bounds are -32 at `0x6dcdd`/`0x6dd30`.
The
`burst8` initializer `0x6be9b` calls `0x6b8e6`: a random word supplies
independent horizontal velocities in -16..15, a second supplies initial
vertical velocity -4..-7, and a third supplies rotation. `0x6d817..0x6d8b6`
records on alternating particle updates. Lifetime starts at 400 at
`0x6beab` and decrements before processing at `0x6d43b`; the decay counters
start at 4, so `0x6ddd1..0x6deaa` reduces horizontal speed toward zero and
increments vertical velocity every five particle updates. Ground contact
calls `killpix`. `0x6d3b2` sets projection inputs (1, 471, -256) and angle
0x352 before the particle pass. `0x6e25f..0x6e3ba` applies signed 16-bit
inputs, shifted matrix products and perspective division; its zero-depth
fallback of 1 is explicit at `0x6e382..0x6e3a3`. `0x70c0d..0x70c3b` loads
and byte-swaps `SINCOS.DAT` from WARDATA.PAC, shifting signed words right
by five; bytes at offsets 0x352 and 0x452 produce coefficients -898 and
493 for this projection. Installed `data/Z/WARDATA.PAC` SHA-256:
`3a17f168f1b7231be3bac5d324afb1311451aeb4da224b998754851aa035e035`.
Multiple buildings of the same kind reuse
the same descriptor (`kill_vrf` at `0x3ef32`, `kill_tmf` at `0x3f158`,
`kill_rmf` at `0x3f448`). The descriptor's layer counts are not durations. At
`0x3ed0f` EDI points to that descriptor, so its +0x14 write does not clear
the effect slot's +0x14 delay. The bridge paths share allocator `0x24cc0`
and explicitly set that slot field at `0x24911`, `0x249c0`, `0x29ca1`,
and `0x29d4f`; slot completion `0x3e3d7` clears its descriptor pointer
only. Thus reused slot state and allocator ordering are relevant. The engine
loads the BUILD timer and records the four building kinds' burst particles
as ordinary invisible thinkers, using the native 70 Hz gravity, alternating
sample count, fixed projection and SINCOS.DAT coefficients. Crane and timer
both start reconstruction effects; completion restores HP, clears gun stock
and production, and reloads the timer. Bridge and building effects share a
64-effect limit. The per-kind descriptor count, previous owner, timer and
particle state are saved and hashed. The engine seeds a dedicated native-RNG
stream with 0x3039, so its draws need not match retail's global stream; its
effect count excludes unimplemented effect kinds and does not reproduce stale
slot delays. The conditional selector write at `0x3e919` is unimplemented.
It tests global byte `0x1eb263` at `0x3e8e2`; the same byte is tested by
building paths `0x3fcb0`, `0x41026`, `0x41534` and `0x426e5`, where a nonzero value
skips normal production or display work. Direct absolute references found
in the executable are reads; its initialization and meaning remain
unknown, so this does not establish when to reset the selector. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 40 @ 0x3e8c0'
-c 'pd 20 @ 0x4100d' -c 'pd 20 @ 0x426e0' -c '/x 63b21e00' -c q data/Z/ZED.EXE`.
The debris pictures themselves are not drawn. Reproduce via
`r2 -q -e bin.cache=true -c 'pd 100 @ 0x3e551' -c 'pd 35 @ 0x3e678'
-c 'pd 30 @ 0x3ec90' -c q data/Z/ZED.EXE` and inspect each 80-byte
`BUILDnn.DAT` record at +0x49. Run
`SDL_VIDEODRIVER=dummy build/bin/tests/z/test_production` for timer boundaries,
slot contention, descriptor overwrite, projection bounds and saved state;
`test_commander` exercises the crane path.

### Moving-unit object search (2026-11-12)

**Confirmed** in `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
action-table entry 2 at `0x149040` points to `0x7a9e4`, the movement handler
that advances unit position at `0x7aa61..0x7aaa2`. On action 2, with unit
byte +0x5b zero, its `0x7ab0c..0x7ab36` branch searches for an object via
`0x78fed` on nonzero `0x10e91b`, checks `2*DL <= unit[+4]`, calls the
`0x78bfb` guard and dispatches the selected record to `0x61022`. That global
is a parity byte: initialized to zero at `0x4f0f0`, complemented each step
at `0x19e72`; it is not a user preference or 0.5-second timer. The +4 field
is twice the weapon range in eight-pixel units (see unit-stat findings below).

The search uses direction-indexed region and sector tables (`0x78fff`,
`0x79174`, `0x791cd`), the object's +0x13 team visibility mask, signed
coordinate deltas shifted by three, and SQROOT.BIN to rank candidates;
`0x6e491` checks the terrain line between the unit and object. Selection
precedes the type/eligibility dispatch in `0x61022`; its sprite 0x1e0 branch
is the invisible flag marker (`0x61293`), and other accepted records enter
the separate interaction branches. Eligible interactions reserve unit/object
flags, set the interaction target and temporarily change movement speed
modifier +0x89 to 3 (`0x61259..0x612c6`). The marker branch invokes
`0x7ba9a` without replacing the existing waypoint-chain pointer at unit +0x14;
on capture, `0x79e91` starts the robot's cheer and `0x79e96..0x79ec7`
clears the marker reservation and interaction target, then clears the route
only when unit +0x5c is not 0xff. Independent tracing identifies 0xff as
squad leader, 1..20 as follower slot and 0 as ungrouped. Cheer action 0x21
ends through `0x62adb` and `0x79049`; the latter resumes an existing path
only under the signed +0x5a condition. A leader's `0x7d053` copies group
command +0x3a through `0x772bf` into +0x5a. The exact sign lifecycle and
continuation for every other object type remain **unknown**.

This confirms an opportunistic movement-time object search, but does not
establish equivalence to Zod `CheckOpportunisticGrab`: that fork scans every
0.5 seconds, combines separate flag, vehicle and grenade lists and applies
its own eligibility rules. The native direction cones, object reservation,
line-of-sight gates and continuation must be preserved before implementing a
retail detour. Reproduce with `r2 -q -e bin.cache=true -c 'pxw 12 @
0x149038' -c 'pd 45 @ 0x7aaf2' -c 'pd 55 @ 0x791cd' -c 'pd 75 @ 0x61022'
-c 'pd 25 @ 0x61293' -c 'pd 15 @ 0x19e4b' -c q data/Z/ZED.EXE`.

Additional **confirmed** selection details: `0x2a9fb..0x2aa3e` allocates an
invisible object type 28 at the flag's native cell origin. `0x2aa44..0x2aa75`
sets its +0x13 team mask to the complement of `1 << territory owner`, so
the owner's own search excludes its marker. This is distinct from the drawn
flag; the current visible `MT_FLAG` alone is not that native object record.
The direction predicates at `0x79275..0x7931f` select north/east/south/west
45-degree cones and the intervening diagonal quadrants, with signed boundary
tests. `0x791cd..0x79272` performs the visibility and cone tests first, ranks
signed pixel differences shifted by three using SQROOT.BIN, and accepts an
equal rank later in the sector list. It tests line of sight before replacing
the candidate. `0x6e491` rejects a target on nonzero terrain height from the
table at `0x11714b`; `0x6e5b7..0x6e61f` steps a 3-D line and rejects
any intervening cell whose terrain height exceeds the line height. The source
height lookup uses the unit's native terrain cell; `0x6e928` obtains the line
start from native position +8, adding another 8 for unit class 1. This is not
the blocked-cell test used by pathfinding. `0x7ba32` sets the temporary speed
modifier to 2 and each successful interaction increments it to 3. The
vehicle/crate path `0x61337` through `0x612da..0x61336` prepends a route node, unlike the direct
flag correction. On release, `0x7b1c7` clears both reservation bits and sets
object +0x1f to 85; `0x4a677` decrements this timer to zero, and the flag
branch refuses a nonzero timer. This is separate from territory lockout.
Reproduce with `r2 -q -e bin.cache=true -c 'pd 45 @ 0x2a9fb'
-c 'pd 95 @ 0x791cd' -c 'pd 100 @ 0x6e491' -c 'pd 40 @ 0x6131a'
-c 'pd 5 @ 0x7ba32' -c 'pd 6 @ 0x7b1c7' -c 'pd 8 @ 0x4a677'
-c q data/Z/ZED.EXE`.

`0x79174` concatenates the object IDs in nine direction-dependent sectors,
not global object order. The signed word offsets are eight rows of nine at
`0x1047ca`; the sector number is `(x >> 7) + 16 * (y >> 7)`, and each
sector has a 32-byte list and count at `0x1c4b34` / `0x1c6b34`. Native object
allocation `0x4a5d7` reuses the first free one of 200 records. `0x4abc4`
rebuilds the sector lists by scanning those records in ascending native slot
order, appending no more than 32 objects per sector. At `0x4a354`,
ordinary object types start with visibility mask 1, types 9 and 10 use 0xf,
and types 11, 12 and 17 use zero; special vehicle classes have their own
initialization. Therefore iterating every world mobj as visible would not
preserve the native candidate set or equal-distance ordering. In particular,
the engine currently uses `SIGHT_OPEN`, which is not by itself evidence that
the original object's separate search mask may be discarded. Reproduce with
`r2 -q -e bin.cache=true -c 'pd 40 @ 0x79174' -c 'px 144 @ 0x1047ca'
-c 'pd 85 @ 0x4a354' -c 'pd 15 @ 0x4a5d7' -c 'pd 30 @ 0x4abc4'
-c q data/Z/ZED.EXE`.
**Unified represented slot order:** during the traced level setup,
`0x13562` creates flag markers through `0x2a89f`/`0x2a9fb`, and
`0x13835` subsequently calls the OBJECT-record pass at `0x18418`.
That pass checks 150 ten-byte records, skips x = 0xffff and type 0x25,
and calls `0x4a184`, which uses the same first-free allocator `0x4a5d7`
as flag markers and later empty vehicles. Holes in OBJECT files therefore
do not reserve effect slots. Open-rts now stores one represented effect
slot on each thinker for both detour ordering and shell selection; loaded
flag markers and all represented OBJECT records allocate in this order,
and removal or boarding releases their slot. It no longer uses OBJECT
record index as the shell-selection slot or a second independent detour
slot. Z save layout 20 records this field once. Native transient effects
that the engine does not represent can still occupy slots and alter retail
ordering; an unslotted represented object, including a Zod-ejected hull,
can acquire a released represented slot on a later detour scan.
`test_detour` covers flags, sparse records,
the type-0x25 skip and slot reuse; combat tests cover shell ordering,
pool exhaustion and save/load. Inspect `r2 -q -e bin.cache=true -c
'pd 18 @ 0x1354c' -c 'pd 12 @ 0x13821' -c 'pd 25 @ 0x18418'
-c 'pd 25 @ 0x4a184' -c 'pd 15 @ 0x4a5d7' -c q data/Z/ZED.EXE`.
`0x603d8` rebuilds those lists before the unit pass at `0x6040c`. The
leader-only guard at `0x78bfb` invokes `0x64473`, which for group command
+0x3a equal to 1 resolves an object at the group's +0x2c/+0x2e destination,
or a flag there via `0x2aa76`; its result and unit +0x99 control whether the
selected object may divert the leader. This is a separate gate after candidate
selection, not merely a group-membership check.
For the flag lookup, `0x2aa8b..0x2aa94` constructs a rectangle extending
eight pixels from the group destination, and `0x2aaa3..0x2aaaf` tests the
stored flag origin + (4,8). The shared point-in-rectangle function `0x28369`
rejects only values below the low edge or above the high edge, so both edges
are inclusive. For candidate ranks, `0x7923b..0x79241` branches when the
squared index is at least 1024 to `0x7926e`, which sets the rank to 0x30 (48).
Reproduce with `r2 -q -e bin.cache=true -c 'pd 30 @ 0x28369' -c 'pd 45 @
0x2aa76' -c 'pd 30 @ 0x7921b' -c q data/Z/ZED.EXE`.
For continuation, `0x7d053..0x7d09d` copies the group's positive command and
destination into the leader's +0x5a/+0x50..+0x54; `0x7c780` and `0x7c949`
negate +0x5a after particular command dispatches. On reaching a movement
destination with no interaction in progress, `0x7ae93..0x7aea8` negates
the special value -5 back to 5 only when no path node remains and +0x31 bit
0x20 is clear. Other negative commands enter the branches at `0x790a2` after
the cheer. `0x7c027..0x7c037` dispatches the magnitude of +0x5a through the
table at `0x14b088`; entry 1, `0x7c560`, places the stored destination in a
path node before negating the command. `0x7bd1f` subtracts (8,8) from a node's
stored centre to produce native top-left coordinates; `0x7bde1` consumes the
node only at that exact top-left. `0x7cdaf` treats magnitude 1 as complete
when native position +8,+8 equals the unit destination +0x50/+0x52; the leader
clears group command +0x3a when this point also equals group destination
+0x2c/+0x2e. These observations do not prove a complete mapping for every
command or failed path.

**Confirmed and implemented:** crate collection at `0x79b25..0x79b9e` scans
objects and tests `abs(unit.x-object.x) < 16` and `abs(unit.y-object.y) < 16`
for eligible robot classes, using native sprite origins rather than sprite
centres. Thus an offset of (15,15) is accepted and either axis at 16 is not.
`games/z/p_capture.c` uses the native robot and crate origins and this strict
square; the focused `env SDL_VIDEODRIVER=dummy build/bin/tests/z/test_capture`
covers all four exclusive boundaries, the diagonal corner and existing squad
sharing. The current engine still invokes collection from its per-tic robot
pass; this does not establish exact native terrain-dispatch timing.

**Terrain-dispatch correction, confirmed and implemented:** The
strict square above is the test *inside* the pickup handler, not by itself a
sufficient condition for a pickup. `0x796cb..0x796f1` samples the terrain
cell containing the robot's native origin plus (8,8). At `0x7984a` terrain
0x24 maps through `0x1157ea` to 0x6b; `0x79924..0x7992a` dispatches table
entry 7 at `0x14ad34` to pickup handler `0x79b25`. Thus the earlier statement
that (15,15) is accepted describes only the handler's geometric check: if
that robot's sampled cell does not contain terrain 0x24, this path does not
run. Conversely, a nearby 0x24 cell belonging to a different effect may
dispatch the handler, which then scans all crate slots.

Map effect creation `0x4a1f1..0x4a276` saves the previous terrain byte in
effect +0x14 and writes 0x24, retaining bit 7, for descriptors with neither
flag 4 nor low two flag bits >= 2. This includes the two crate descriptors
and other map objects. Flag 4 instead writes 0x2e, at y+16 when flag 2 is
also set; effect types 0x47..0x4d skip the final terrain write. On pickup,
`0x79bbe..0x79bd5` restores the selected crate's saved byte at its origin
before freeing its effect slot. Overlapping effects therefore depend on
creation and removal order; simply treating every living crate as an
independent 0x24 overlay would not reproduce this behavior. Inspect with
`r2 -q -e bin.cache=true -c 'pd 12 @ 0x796cb' -c 'pd 13 @ 0x7983f' -c
'pd 6 @ 0x79924' -c 'px 1 @ 0x11580e' -c 'pxw 4 @ 0x14ad34' -c 'pd 55 @
0x4a1f1' -c 'pd 12 @ 0x79bbe' -c q data/Z/ZED.EXE`.

Open-rts stamps represented map objects in native record order, saves and
hashes effect +0x14, gates pickup on the sampled tile and restores the saved
byte on pickup. Crate destruction still follows its separately traced 0x16
terrain change. `test_capture` checks a neighboring unmarked tile, overlapping
crate order and saved bytes across reload, restoration across reload, and
non-crate 0x24/0x2e markers. Objects which the existing loader cannot
represent or cannot load a sprite for do not stamp terrain. Its cliff rebuild
reconstructs terrain from the saved ground plane and may overwrite object
marks on cliff cells; the exact interaction of subsequent native cliff
rebuilding and effect removal remains unknown. The once-per-tic handler
dispatch also remains an approximation of native update timing.

**Vehicle effect scan is not established as active:** `0x57d6a..0x57dd5`
contains a 200-slot scan that would remove the first nearby bit-0x80 effect
and restore its saved terrain byte. However, the vehicle update at `0x57de2`
calls `0x57d69`, which is an immediate RET, not `0x57d6a`. The broad linear
disassembly has no direct call or jump to `0x57d6a`; indirect entry remains
unverified. Do not infer that vehicles destroy nearby crates from the scan
alone. Reproduce with `r2 -q -e bin.cache=true -c 'pd 55 @ 0x57d69' -c
'pd 10 @ 0x57dd6' -c q data/Z/ZED.EXE` and search direct references in
`reverse/z-ui/service-code.txt`.

**Confirmed slot-order correction:** `0x79bea..0x79c38` divides the crate
total by group +0x12, then traverses the 21 member slots beginning at +0x13.
The remainder is applied to slot zero and cleared before the next slot. For
a valid group slot zero is its leader, including a promoted leader. The
prior open-rts code instead gave the remainder to the first matching thinker,
which can be a follower after promotion or a different allocation order.
`test_capture` creates followers before their leader and checks an exact
8/6/6 split for 20 grenades. Inspect with `r2 -q -e bin.cache=true -c
'pd 30 @ 0x79bea' -c q data/Z/ZED.EXE`.

**Overlapping crate order:** `0x79b53..0x79bdc` walks effect slots from
zero upward and consumes the first eligible crate within the strict pickup
square. Open-rts now selects the lowest represented slot, with unslotted
engine fixtures following slotted objects, rather than relying on thinker
creation order. `test_capture` creates overlapping 20- and 10-grenade crates
in the opposite order to their slots, saves and reloads, and verifies that
the lower-slot 10-grenade crate is collected. Inspect with `r2 -q -e
bin.cache=true -c 'pd 65 @ 0x79b53' -c q data/Z/ZED.EXE`.

**Correction, native non-crate interaction (confirmed instructions; runtime
address unknown):** The strict-square description above holds until the scan
reaches a nearby active effect with +0xd bit 0x80 that is not a grenade box.
At `0x79b8b` the handler overwrites EDI with that effect's descriptor pointer;
`0x79b9c` and `0x79bdd..0x79be1` continue scanning without restoring it, so
the following signed distance comparisons at `0x79b75` and `0x79b86` use the
pointer's low word as DI. Default effect initialization sets bit 0x80 at
`0x4a41a`, while the empty-gun/vehicle branches and object types 0x0b, 0x0c
and 0x11 do not retain it. Terrain 0x24 still has to invoke the handler first.
The descriptor table is shown at image address `0xe5974` with 25-byte entries,
but its references are relocated: the actual low word at runtime has not
been established. Consequently no fixed enlarged radius can be justified from
the static image address. Open-rts continues to apply the 16-pixel check to
represented crates, and therefore does not reproduce this native register
reuse. Reproduce with `r2 -q -e bin.cache=true -c 'pd 65 @ 0x79b25' -c
'pd 80 @ 0x4a354' -c q data/Z/ZED.EXE`.

**Implemented with stated engine scope:** `games/z/p_detour.c` applies the
native sector ordering, initial object visibility masks, direction predicates,
SQROOT ranking, terrain line and flag-destination guard to ordinary ground
`TC_ORDER` movement. The chosen object is dispatched after ranking; eligible
flag markers, grenade crates and empty vehicles reserve their target. A flag
diversion preserves the leader's destination through the capture cheer;
followers and ungrouped robots clear that native path. Crates resume the
interrupted movement; boarding ends it, matching `0x7b257..0x7b264`, which
clears group command +0x3a, unit command +0x5a and the path. New commands,
ownership changes, death and removed or already-captured targets release
reservations. The stable IDs, slot, interrupted destination and interaction
state are saved and included in consistency checks.

The restriction to ordinary orders is **Zod policy**, not a proven mapping of
native action 2: Zod `CheckOpportunisticGrab` excludes `FORCE_MOVE_WP`, so
engine `TC_MOVE` remains forced movement. The engine samples at its 30 Hz
tick; retail checks on alternate 70 Hz frames. Its open-sight policy and
initial object masks do not implement the full native changing-visibility
lifecycle, and the native object allocation/sector view is reconstructed from
the loaded thinker-owned objects. The one-shot formation rejoin after a
follower's flag cheer is Zod-derived engine behavior, not a proven direct
native flag-capture branch. The focused `env SDL_VIDEODRIVER=dummy
build/bin/tests/z/test_detour` exercises the three object classes, forced
movement, range and destination boundaries, direction and height, selection
order/ties, save/restore and queued order continuation, ownership changes and
the different ungrouped flag outcome.

### Native squad leadership

**Confirmed**, DOS `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
`0x77fd6..0x78079` attaches a unit to a 72-byte group at
`0x1943f8 + 0x48 * unit[+0x5d]`. Group +0x12 counts members; +0x13
stores the leader unit index and +0x14 onward holds follower indices.
The first member receives unit +0x5c = 0xff; later members receive their
slot number 1..20. Zero means no group. The removal path
`0x77821..0x77870` clears the departing member's slot and decrements the
count. When the removed unit was leader and members remain, `0x77b97`
scans the follower slots in ascending order, promotes the first non-0xff
entry to group +0x13, sets its unit +0x5c to 0xff and transfers the former
leader's path pointer +0x14 and unit bytes +0x5a/+0x5f and words
+0x50/+0x52/+0x54. `0x77c61` also updates references to the old leader.
This establishes native first-survivor promotion, but not the semantics of
every transferred order field or the complete movement formation policy.
When a group becomes empty, `0x77880..0x77888` writes 200 to its byte at
`0x11d567 + group index`. `0x775f5..0x77619` decrements each nonzero byte
once per pass. The first allocation scan at `0x77d25` prefers empty group
records with a zero byte; its fallback at `0x77d49` accepts any empty
group, so this is a delayed-reuse preference rather than a capacity limit.
`0x775e4` clears all 240 cooldown bytes. In the production spawn loop,
failure from `0x50fc9` or `0x50c5c` returns carry immediately at `0x506f0`
or `0x5078c`; no rollback of earlier members appears on those exits.
Zod's leader-held grenade transfer remains distinct from the native
member distribution traced at `0x79bea`. Reproduce with
`r2 -q -e bin.cache=true -c 'pd 45 @ 0x77fd6' -c 'pd 50 @ 0x77821'
-c 'pd 50 @ 0x77b97' -c q data/Z/ZED.EXE`.

**Additional confirmed field uses:** when +0x50 equals `0xd80`,
`0x756b7..0x756d5` compares +0x52/+0x54 to the unit's +0x2c/+0x2e
position as coordinates. The different `0x7bf4e` path instead tests
+0x54 for 2 and passes +0x50/+0x52 as coordinates. These words are
state-dependent; they cannot all be given one universal coordinate meaning.
Reproduce with `r2 -q -e bin.cache=true -c 'pd 50 @ 0x756a1' -c
'pd 25 @ 0x7bf4e' -c q data/Z/ZED.EXE`.

The current implementation stores a group ID and native-style slot on each
member, promotes the lowest live slot on death, boarding or team departure,
and replans the transferred movement goal from the new leader's position.
It replaces the survivor's old movement, boarding and service work and
transfers the engine route and attack target. This translates the observed
promotion into existing engine orders; exact retail state-field mapping,
boarding continuation and follower formation movement remain **unknown**.
`SDL_VIDEODRIVER=dummy build/bin/tests/z/test_squad` exercises selection,
slot promotion, route transfer, stale work cleanup, lethal damage, ownership
change, crew slot normalization, a save/load checksum round trip and travel
after load; it does not establish exact retail formation behavior.
When the new leader cannot replan, shared navigation discards the old follower
path and the old leader's path is not copied. No retry timing is inferred;
the blocked-promotion case is covered by the same test.

**Follower formation confirmed, dispatch incomplete:** `0x506c2` copies byte
+1 of the ROBOTS.DAT 82-byte group record into group +8 and +0x3c.
Startup `0x77f62..0x77fd5` converts five 15-by-15 grids beginning at
`0xe63d4` (225 bytes each) into five 20-pair tables at `0x1582a0`, using
signed grid positions −7..7 shifted left by the five values at `0x14aa75`
(all 4 in this executable). Missing numbered cells leave zero entries.
`0x78e21` uses positive unit +0x5c minus one as a table index, group +8
plus one as the pointer-table index at `0xe63bc`, rotates its signed pair
using native trig scaled by 1024 (`0x642ec`), and adds the leader's
+0x2c/+0x2e position. It refuses ordinary following without group +9 bit 0.
The angle is quantized to eight directions by `0x61eed`; the native
SINCOS.DAT (sine, cosine) coefficients after byte swap and signed >>5 are
`(0,1023), (724,724), (1023,0), (724,-725), (0,-1024),
(-725,-725), (-1024,0), (-725,724)`. `Z_FormationOffset` stores these and
the five derived grids as C literals; `test_squad` compares all eight
rotations with the decoded asset. Each product is shifted separately before
addition or subtraction, including the negative rounding: `x' = (x*cos >>
10) + (y*sin >> 10)` and `y' = (y*cos >> 10) - (x*sin >> 10)`. This is
the register order at `0x78eef..0x78f2b`; it corrects a first investigation
that had interchanged sine and cosine.
`0x78d7d` calls it and uses a 32-pixel squared-distance boundary at
`0x78df3`; `0x7aefb` temporarily sets the group bit to calculate a rejoin
target. `0x7815e` temporarily sets the bit while refreshing each follower,
called when group +0x3f counts down to zero at `0x60517`. Leader movement
sets the group bit at `0x7bb24` and `0x7aabe` when group +0x3f is zero;
the leader's `0x7ae44..0x7ae6a` path clears it. The complete unit-state
gates, other enable/disable transitions, and individual-order interaction
remain **unknown**. Do not substitute Zod's replan cadence or
force a follower away from a player order based on this partial trace.
The current implementation dispatches a grouped player order once to the
leader, rotates native slot offsets using the leader's current path leg,
and replans an idle follower when its slot is at least 32 pixels away while
the leader has an active movement order. Active diversions are not
interrupted. Following a flag diversion, the explicitly adopted Zod rejoin
behavior requests one formation plan even if the leader has stopped; group
Stop or a new group order cancels it. Native `0x7bd39` sets +0x62 bit 0x80
for an alternative path and `0x7aee5..0x7af0a` consumes it to refresh the
formation once with group +9 bit 0 temporarily set. Whether the native flag
capture path always establishes that bit is **unknown**; its use here to
connect flag diversion to stopped-leader rejoin is an engine adaptation.
The engine's path planner and moving-leader gate are not a complete port of
native +9/+0x3f state transitions. Both player and AI group orders use one
leader route. `test_squad` compares the grids against file offset `0x11bdd4`
in ZED.EXE and tests turns, route deduplication, diversion, stopped-leader
rejoin, cancellation and save/load; `test_commander` covers AI following.
The player-order path `0x47aec..0x47b52` writes the selected unit's +0x5a
and, whenever its +0x5c is nonzero, also writes the command and operands
to group +0x3a/+0x2c/+0x2e/+0x30; `0x7d053` copies those group fields to
the leader. Group rotation `0x61eed` transforms the eight-way result of
`0x5a648` into 0..1023 in steps of 128, clearing each member's +0x31 bit
0x80 when the direction changes. This confirms group propagation on that
path, not every possible individual-order exception.
Inspect with `r2 -q -e bin.cache=true -c 'px 1125 @ 0xe63d4' -c
'pd 45 @ 0x77f62' -c 'pd 90 @ 0x78e21' -c 'pd 60 @ 0x78d7d' -c
'pd 35 @ 0x7aec2' -c q data/Z/ZED.EXE`.

### Movement modifier investigation

**Confirmed instruction behavior**, `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
`0x79882` computes the terrain and body-speed terms separately, adds 3
when unit +0x5c is nonzero and the record at global 0x103f84 has a
nonzero byte +0x3d, then adds unit byte +0x89 and clamps the result to
0..12. The same routine sometimes substitutes terrain term 10 based on
unit and group flags. `0x7ba2a`, `0x7ba32` and `0x7ba3a` set +0x89 to 4,
2, or conditionally 0; `0x6126b..0x61270` and `0x612bb..0x612c0` set it
to 2 and increment it while scheduling an object or flag interaction.
`0x7c5a8..0x7c5ff` has additional assignments 12 and 2 based on unit
state. Reproduce with `r2 -q -e bin.cache=true -c 'pd 65 @ 0x79882' -c
'pd 20 @ 0x7ba2a' -c 'pd 45 @ 0x7c58c' -c q data/Z/ZED.EXE`.

`0x796cc..0x796f1` samples the native terrain byte at unit top-left +8,+8,
masks off bit 7 and indexes the signed table at `0x1157ea`. Fixed entries
are +20 for terrain 7, 17, 23; -20 for 8, 22, 39, 59; -10 for 9; -30
for 42; +90 for 31; other ordinary entries are zero. Values 100..112
dispatch interactions at `0x14ad18` and return a zero terrain term. The
two signed divisions at `0x798c3..0x798cf` occur separately before addition,
so e.g. body speed 39 and terrain -20 give level 1. `Z_MobjTicker` now
applies these independent terrain terms and clamps through `Z_LevelSpeed`;
vehicle body degradation uses its mutable speed byte. Other conditional
movement terms described here remain unmodeled. `test_terrain_speed` checks
positive/negative terrain, high-bit masking, clamp, interaction terrain,
vehicle damage, and return to plain ground. The shared movement engine uses
average speeds, not the executable's whole-pixel-per-frame pattern.

**Confirmed countdown correction:** the record at `0x103f84` is the active
72-byte squad record. Its +0x3d byte is a countdown, not a rechargeable
stamina value. Player command dispatch sets unit +0x98 bit 0x20 at
`0x47af6`. The leader's route setup (`0x7c6ba..0x7c6e1`) tests that bit
and excludes unit +0x6f bit 0x10, then sets squad +0x3d to 120, or 30 when
squad +0x10 is zero, and clears the command bit. The group pass
`0x780b3..0x78108`, called before the unit pass at `0x603f1`, decrements
+0x3d with saturation at zero; it also clears +0x3d when the group's
+0x10 countdown is zero or expires. Target-response paths `0x759b3`,
`0x759d6` and `0x75cb9` load +0x10 with 75. Nonzero +0x3d both adds the
three movement levels above and suppresses the walking unit's enemy scan
at `0x7ab3d..0x7ab41`. This is coupled order/target state, so merely giving
every move order a 30- or 120-frame speed boost would be incorrect.
Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
-c 'pd 50 @ 0x780b3' -c 'pd 20 @ 0x7c6ba' -c 'pd 20 @ 0x47aec'
-c 'pd 35 @ 0x759a7' -c q data/Z/ZED.EXE`.

**Unknown:** the precise semantics and all entry conditions for the other
modifiers and the complete squad target-state lifecycle. They do not establish
Zod's 1.8 speed multiplier or its stamina recharge and exhaustion policy;
those remain fork behavior, not confirmed native mechanics. The earlier
unqualified base-speed formula below omitted these conditional modifiers.

**Confirmed projectile reaction dispatch:** the per-unit update at
`0x60579..0x6058d` dispatches action through dword table `0x149038`;
entry `0x2b` points to `0x62cec`. With global `0x10e91b` clear, this
handler calls `0x61fac`, advances frame byte +0x32 toward a value derived
from facing, decrements +0x7d, then calls `0x79049`, which returns the
eligible robot to idle action 1. `0x61fac` checks group flags and nearby
target eligibility, not position or damage. `0x79049` may also re-evaluate
an existing order when unit +0x5a is negative. The handler itself writes
no position or waypoint. The proximity caller admits only actions 0 and 1,
so an attack already in progress is not interrupted. No explicit action
0x2b damage-immunity comparison was found. This supports an animation/state
reaction to nearby projectiles, not Zod's random displacement waypoint;
possible indirect effects outside this handler have not been ruled out.
Reproduce the table and handler with
`r2 -q -e bin.cache=true -c 'pxw 4 @ 0x1490e4' -c 'pd 18 @ 0x62cec'
-c 'pd 24 @ 0x79049' -c q data/Z/ZED.EXE`.

### Unit statistics

Spawn `0x5108c` copies a robot record's +0x1c strength (melee damage
>> 3, `0x613a4`), +0x1d accuracy (aim scatter, driver kills), +0x1f speed
factor and **+0x20 hit points** (runtime +0x3a/+0x3b; damage `0x86d04`).
Weapon setup `0x50df1` gives robots damage (+0x20), range (u16 +2 >> 3, in
8-pixel units), fire rate (+0x22) and shot speed (+0x23). Vehicles and guns
get a 44-byte body (`0x50bfb`): hit points **25 * weapon +5** (u16 +8),
speed weapon +4 (+7), damage (+6), fire rate (+0x20), shot speed (+0x21).

- Range in pixels is 8 * (u16 weapon +2 >> 3); `0x75a0a` compares squared
  pixel distance, acquisition uses SQROOT.BIN.
- Unit +0x78 counts down once a step (`0x6056d`); every fire routine fires
  at 0 and reloads **100 - fire rate** steps (`0x60c4a`, `0x75ec2`,
  `0x58bb8`, `0x26ea6`). The fire animation can make the real interval
  longer: Grunt and Sniper about 4 steps at least, rate >= 92 (Psycho)
  uses action 0x39 (2 steps). The Pyro pauses 16 steps after 4 bursts.
  Specifically, action `0x76098` fires at frame 2 when unit +0x78 is zero;
  after the animation cycle `0x760d5..0x760f0` increments unit +0x9c modulo
  four and, on zero, loads the frame timer with eight times `(100 - +0x75)`,
  saturated at 127. The shipped Pyro's fire-rate byte gives 16. The frame-2
  shot normally repeats after four native frames; on the fourth cycle the
  signed timer must decrement past zero, giving a 21-frame shot interval.
  A grenade uses a different action: `0x63628..0x6362f` loads twice
  `(100 - +0x75)` into +0x78, four steps for a Pyro, and does not increment
  the flame cycle counter. Dispatch table `0x149038` entry 0x41 points to
  `0x76098`; its drawing record at `0x14b210` specifies base sprite 6022
  with three pictures per facing. The shot displays frame 2, and the cycle
  resets to frame 0 before its recovery wait. Dedicated Pyro shot/recovery states now advance
  the existing saved and hashed shot counter at recovery entry; the shared
  robot grenade action preserves it and sets twice the firing delay, four
  native steps for Pyro and 40 for Grunt or Laser. `test_combat` exercises
  each through normal targeting and throw animation. The Pyro flame action
  resolves the engine's current valid target before choosing whether to
  throw, so a retargeted grenade does not advance its flame cycle. This is
  an engine integration rule, not a recovered retail retargeting sequence. With the
  engine's 30 Hz tic quantization, a stationary test observes firing gaps
  of 2, 2, 2 and 9 tics. The separately traced 70 Hz animation does not map
  exactly to 30 Hz, and its frame timing remains an engine approximation. The
  later native projectile and flame-area core is documented below. The prior
  shared-reload attempt was discarded: its generic attack animation produced
  shots every 12 engine tics regardless of the intended reload. Inspect with
  `r2 -q -e bin.cache=true -c 'px 4 @ 0x14913c' -c 'px 4 @ 0x14b210' -c 'pd 65 @ 0x76098' -c 'pd 20 @ 0x6360e'
  -c q data/Z/ZED.EXE`; run `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_combat`.
- Base speed level = terrain term / 10 + unit speed / 10, with additional
  modifiers before clamping to 0..12 (`0x79882`; see the movement modifier
  investigation below; terrain bytes at `0x1157ea`, not decoded per terrain). Each
  level walks a repeating pixels-a-step pattern (`0x7bf10`, table
  `0x117e5c`) averaging 1/5, 1/4, 1/3, 2/5, 1/2, 2/3, 4/5, 1, 4/3, 3/2, 2,
  7/3, 5/2.
- Bullets (`0x5af81`) lose **5** (`0x103f49`) against anything that is not
  a robot class, leaving 0 or 1 at random when nothing is left
  (`0x5ae44`). A bullet that hits a gun or a Jeep rolls
  `rand & 0x7f` against the shooter's accuracy (halved against guns); on
  success the driver takes the shot and an emptied vehicle stands for
  anyone to take (`0x5ad72..0x5ae0d`, `0x860fd`). Correction: this includes
  all four guns, not just the Light Gun. Setup `0x63afb..0x63b2f` assigns
  runtime class +0x79 = 2 to Light Gun, Gatling, Howitzer and Missile Gun;
  `0x5ad74` accepts class 2 and sets the accuracy shift to one. The native
  subtract at `0x86d39` and signed return to `0x5ae0d` empty the gun when
its driver's health becomes negative; a result of exactly zero remains
occupied until a further driver hit. `test_combat` checks that boundary on
a Jeep as well as the subsequent neutralization. Open-rts uses this gun set and
  half-accuracy rule; its deterministic hit coin and impact timing remain
  approximations. `test_combat` checks driver hits and neutralization for
  all four guns and the ordinary tank exclusion. Reproduce with `r2 -q -e
  bin.cache=true -c 'pd 45 @ 0x63aa6' -c 'pd 55 @ 0x5ad72' -c 'pd 20 @
  0x86d1f' -c q data/Z/ZED.EXE`. Type 0x1b and bodies with
  +0x19 = 3 are also eligible; neither is identified.

  **Disproven armor hypothesis:** the bullet test at `0x5ae2c..0x5ae42`
  compares the runtime class byte +0x79, not the weapon type byte. Although
  Sniper and Psycho use weapon types 0x11 and 0x12, their constructor branches
  `0x50e25..0x50e2e` and `0x50e1a..0x50e23` explicitly write runtime class
  zero. Both therefore bypass the five-point reduction alongside Grunt,
  Tough, Pyro and Laser. The existing `Z_IsRobot` exclusion is consistent
  with those branches; changing Sniper/Psycho to armored targets would be
  incorrect. Reproduce with `r2 -q -e bin.cache=true -c 'pd 16 @ 0x5ae29'
  -c 'pd 10 @ 0x50e1a' -c q data/Z/ZED.EXE`.

  **Additional instruction-level finding:** vehicle setup at
  `0x637e7`, `0x63838`, `0x63889`, `0x638f4` and `0x6399b` initializes
  body +0x19 to -1. `0x58454..0x5847b` starts an ascending sequence when
  +0x19 is below 3; `0x584e9..0x58531` advances or reverses it using
  body +0x1a/+0x1b, and `0x58531..0x58580` invokes a secondary firing
  path when +0x19 reaches 3. `0x5adb0..0x5adbb` tests that same body byte
  for driver-hit eligibility. This links the driver vulnerability to an
  animated secondary-weapon state. The call at `0x58214` passes the acquired
  target in ESI and the attacking vehicle in EBP to `0x583b2`: target types
  Jeep 0x22, Gatling 0x16, and class 0 run an accuracy-dependent pair of
  `0x640ff` tests under a +0x97 countdown, target classes 1 and 2 otherwise
  request closure, and other classes request opening. `0x58454` starts
  opening with a five-frame timer; the animated update and secondary-fire
  path run from `0x57dec` every vehicle pass. Exact player/AI triggers,
  probabilities and per-type behavior remain **unknown**. Mobile missile type 0x18 has an
  additional facing and half-accuracy check at `0x5add9..0x5adfb` if it
  reaches that eligibility branch; its ordinary setup is `0x63955`.
  Open-rts does not yet model that secondary state, so do not grant all
  vehicles permanent driver vulnerability. Reproduce with `r2 -q -e
  bin.cache=true -c 'pd 45 @ 0x6392b' -c 'pd 90 @ 0x58454' -c 'pd 55 @
  0x5ad72' -c q data/Z/ZED.EXE`.
- Shells, rockets and grenades (`0x59ed1`/`0x5a205`/`0x5a39e`) use the
  explosion path (`0x85ce4..0x85e9f`); class-0 robots throw strength 50
  (`0x103f47`). Correction: its selection point is not the unit top-left;
  see the projectile impact analysis below.
- A hit taking a body to or below 3/4, 1/2 or 1/4 of its hit points scales its
  mutable speed and fire-rate bytes by 90%, 85% or 80% (`0x86d55`). A moving vehicle
  knocks down robots in a [-8, +16] pixel box (`0x586a0`).

Decoded values (plain ground; cooldown in 70 Hz steps):

| T | Type | HP | Dmg | Range px | Cooldown | Speed level | Accuracy |
|---|---|---|---|---|---|---|---|
| 0 | Light Gun | 100 | 75 | 120 | 40 | - | 60 |
| 1 | Medium Tank | 200 | 80 | 120 | 30 | 4 | 80 |
| 2 | Grunt | 30 | 5 | 120 | 20 | 4 | 60 |
| 3 | Tough | 100 | 40 | 120 | 20 | 3 | 40 |
| 4 | Sniper | 50 | 10 | 144 | 20 | 5 | 120 |
| 5 | Heavy Tank | 300 | 120 | 144 | 40 | 3 | 80 |
| 6 | Mobile Missile | 300 | 120 | 160 | 80 | 2 | 80 |
| 7 | Psycho | 50 | 2 | 120 | 2 | 4 | 50 |
| 8 | Light Tank | 100 | 50 | 120 | 20 | 5 | 80 |
| 9 | Missile Launcher | 100 | 100 | 160 | 70 | - | 60 |
| 10 | APC | 200 | 5 | 120 | 20 | 5 | 60 |
| 11 | Gatling | 50 | 6 | 120 | 3 | - | 50 |
| 12 | Howitzer | 75 | 100 | 200 | 90 | - | 60 |
| 13 | Jeep | 50 | 4 | 120 | 2 | 6 | 40 |
| 14 | Fire Truck | 200 | 20 | 120 | 2 | 5 | 60 |
| 15 | Crane | 300 | (120, never fired, `0x58bea`) | 120 | - | 5 | 60 |
| 16 | Truck | 75 | 0 | 0 | - | 6 | 60 |
| 17 | Pyro | 80 | 20 | 120 | 2 (+16 every 4) | 4 | 80 |
| 18 | Laser | 60 | 15 | 136 | 20 | 5 | 40 |

Accuracy is the first robot's (drivers' for vehicles). `games/z/units.inc`
now holds these values in native units and `g_game.c` converts them; the
bullet armour and the Jeep/Light Gun driver kill are in `Z_HitDamage`
(`p_capture.c`). The random coin is a deterministic hash of the tic and the
two units, not the native stream.

Engine boundaries, **not** native equivalence: shells apply their existing engine damage over the candidate box below;
vehicle crush, the tanks' apparent
secondary gun (weapon +0x25..+0x27: 4 damage, rate 80; inferred only),
terrain speed terms and residual Pyro flame paths remain incomplete. The
Fire Truck path is now implemented in the bounded form below.

**Bullet travel trace:** `0x5af81` rejects equal endpoints
and zero speed before allocating; `0x5b021` chooses the first free one of 200
28-byte records. `0x5b055..0x5b1a5` stores the source and target, owner/team,
damage, range and speed, and initializes a signed Bresenham error and major/
minor distance. Robot weapon +0x23 supplies unit +0x76 at `0x50e0d`, which
the normal robot firing call passes as speed; this is not the cooldown byte.
The main loop's `0x15387` calls the bullet pass at `0x5a8e6`, which visits
active slots in order. Its step functions at `0x5b1a6..0x5b2e1` advance at
most the speed byte in major-axis pixels. `0x5a90d..0x5aab6` checks the
resulting point against units, range and terrain, rather than checking every
intermediate pixel. A completed initial segment makes two more collision
checks: at its endpoint and after an extra step with remaining distance
increased by 16; those checks' return flags are not used to skip the second
check. `0x5acca..0x5ad64` scans nearby spatial bins, skips same-team units,
and uses inclusive native-origin rectangles of ±8 pixels for nonvehicles
and ±16 for class-1 vehicles after subtracting (8,8) from the bullet point.
`0x64138..0x64198` builds the unit bins before the unit pass, visiting native
unit slots 0..239 in ascending order, excluding units whose group byte is 0xff
or whose group +9 has bit 0x20, and accepting at most 32 indices per bin.
`0x7a7c4` derives
the byte bin index as `(origin.x >> 7) + 16 * (origin.y >> 7)`; the bullet
search starts at `((bullet.x-8) >> 7) + 16 * ((bullet.y-8) >> 7)` and adds
the signed table at `0x1047b8`: {0, -1, 1, -17, -16, -15, 15, 16, 17}.
The index is checked against 0..255 after addition, rather than checking
each neighbor's x coordinate independently. Before the normal range and unit
tests, `0x5aa49` also calls `0x88b13` on the old bullet position minus (1,1).
That routine can remove the first qualifying record in the separate
100-entry, 64-byte map-object array at `0x191ba8` within an inclusive ±16
square. This shares the `0x8790a` burst-animation path with the separately
traced flame scan above; its precise record types and complete lifecycle
remain unknown. All six shipped ROBOTS.DAT weapon records for Grunt, Sniper,
Psycho, Gatling, Jeep and Laser have byte +0x23 equal to 15. The scan order,
terrain rejection and endpoint extension matter when another
unit intercepts the shot or a target moves; a delayed hit on the original
target would not reproduce them. The game loop is capped at one step per
70 Hz PIT tick (above), but the timing of a newly spawned bullet within the
engine's 30 Hz thinker pass still needs verification. Spawn muzzle and aim
for every bullet weapon, representation of native reusable unit-slot ordering,
and all collision cases remain to be resolved before replacing the existing
instantaneous paths for the other weapons. Inspect with
`r2 -q -e bin.cache=true -c 'pd 45 @ 0x5af81' -c 'pd 110 @ 0x5b055' -c
'pd 120 @ 0x5a8e6' -c 'pd 85 @ 0x5acca' -c 'pd 45 @ 0x64138' -c
'pd 40 @ 0x88b13' -c 'pxh 18 @ 0x1047b8' -c q data/Z/ZED.EXE`. For the
speed bytes, run `for n in 2 4 7 11 13 18; do od -An -tu1 -j
$((0x55f0+n*42+35)) -N 1 data/Z/ROBOTS.DAT; done`.

**Implemented subset:** Grunt, Sniper, Psycho and Laser fire against units launch an ordinary
`MT_BULLET` thinker. It snapshots the aim, uses the 15-pixel
Bresenham step, the shooter's 120/144/120/136-pixel range and launch-height comparison, tests represented
enemy units using the nine native bin offsets and 8/16-pixel rectangles, and
performs the two endpoint checks. It shares the saved and hashed trajectory
fields already used by water projectiles. Terrain, a moving target, another
enemy, or removal of the shooter can therefore affect a shot after launch;
`test_combat` covers real attack dispatch, interception, terrain, source
removal, moving targets and mid-flight save/load. The bullet uses thinker order
as an approximation of reusable native unit slots and omits the native group
bit and 100-record map-object interactions. It applies the existing
deterministic combat RNG to one launch-time tracked-aim sample, rather than
the native cached aim and its additional 0x773bd scatter; impact after the
source has been removed uses the recorded damage with a simplified armor
fallback. Laser drawing, exact
unit-slot and cross-projectile update order remain unimplemented.
Sniper and Psycho use the same `0x77364..0x773cd` firing path as Grunt;
Laser's `0x77542..0x77577` also adds (2,2), scatters and calls `0x5af81`,
with additional visual flags. The engine draws the normal tracer for the
first three; Laser's native drawing is not implemented. `test_combat`
checks each specialist's muzzle, speed, damage and range, real thinker flight,
and save/load before impact. Inspect with `r2 -q -e bin.cache=true -c
'pd 45 @ 0x77364' -c 'pd 45 @ 0x77512' -c q data/Z/ZED.EXE`.

Gatling also fires an ordinary bullet: `0x783d7..0x783e6` selects type 0x16
and `0x784b5..0x784f3` calls `0x5af81` using the facing-dependent pivot
selected by `0x64227`. The engine uses that eight-entry pivot and the
existing fixed-gun tracked-aim scatter, 15-pixel speed, 120-pixel range and
6 damage. `test_combat` checks all eight muzzle origins, normal attack
dispatch, saved flight and a target hit by both native endpoint checks.
The same slot, terrain and RNG approximations
described above remain. Inspect with `r2 -q -e bin.cache=true -c 'pd 105 @
0x783d7' -c 'pd 14 @ 0x64227' -c q data/Z/ZED.EXE`.

Jeep type 0x22 follows `0x58bc5..0x58be4` to `0x58d20`. Its muzzle at
`0x59116..0x5915e` adds the signed byte pair indexed by hull facing at
`0x14b484` and the signed word pair indexed by weapon facing at `0x148b60`
to the vehicle origin. The firing path scatters the aim at `0x58d87`, calls
`0x5af81` at `0x58dea`, and increments the resulting bullet's range byte at
`0x58e00`; its 120-pixel body range therefore becomes 128 for flight. The
engine implements those offsets, 15-pixel speed and 4 damage using the same
ordinary bullet thinker. `test_combat` verifies all 64 hull/weapon facing
combinations, normal attack dispatch, saved flight, and impact after source
removal. Its moving-target prediction, input-mode aim, native RNG,
native slot order and chain effects remain approximate
or unimplemented as described above. Inspect with `r2 -q -e bin.cache=true
-c 'pd 45 @ 0x58bc5' -c 'pd 85 @ 0x58d20' -c 'pd 30 @ 0x59116' -c
'px 16 @ 0x14b484' -c 'pxh 32 @ 0x148b60' -c q data/Z/ZED.EXE`.

Reproduce: `make build/bin/tests/z/test_units build/bin/tests/z/test_commander
build/bin/tests/z/test_ai`, then run each with `SDL_VIDEODRIVER=dummy`
(`AI_TRACE=1` on `test_ai` prints the computer's course each minute).

### Shell blast selection (2026-11-12)

**Confirmed** in `data/Z/ZED.EXE`, SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
`0x592ff` reads the projectile's current x/y, and ordinary impact at
`0x593aa` subtracts `(12,24)` before `0x8476c`; `0x84c4e` copies those
coordinates into the explosion record. `0x85ce4..0x85cfe` selects bounds
record x−6 through x+38 and y+10 through y+42. `0x64384..0x643bd`
compares inclusive bounds with unit x/y plus 8, or plus 16 for class-1
vehicles. Thus the bounds relative to the projectile impact are x−18..+26,
y−14..+18. `0x85d33..0x85d43` filters active units and the shooter's team;
`0x85d7a..0x85e9f` calls `0x86ca4` to damage the selected bodies. The
separate robot-knockdown routine `0x58745` described above is not this call
site; its relationship to other effects and complete combat remains unported.

**Implementation boundary:** shells now travel to a snapshot of the target's
selection anchor; native scatter remains incomplete.
The delayed third-frame unit pass is approximated as described below.
`Z_BlastAnchor` recovers the spawn
origin from its sprite size, then applies the native selection offset;
composed vehicles are initialized with a 16×16 spawn extent. The shell types
are the missile-bearing units in pinned Zod `src/zsettings.cpp`; their exact
retail class dispatch is not fully traced. The engine applies existing direct
weapon damage once to each enemy unit in the box. At impact, building damage
uses a separate native point lookup: `0x593aa` passes impact minus (12,24)
to `0x8476c`, which calls `0x3edc2`; with `0x14c05f` clear, that adds
(16,16) and calls `0x281da`. The ordinary shell path does not set this
flag; the flame-area routine sets it temporarily at `0x86904` and clears
it at `0x86919`. This port assumes it is clear for ordinary shell impacts.
The latter selects the first live BUILD record whose descriptor footprint
contains impact plus (4,-8), with inclusive edges, and `0x3ee3f` subtracts
the damage without a team test. Open-rts shares this native bounds lookup
between shell/grenade/water and ground-fire damage.

**Correction to the Repair Facility footprint trace (2026-11-13):** the
earlier claim that native `0x2824f..0x28258` subtracts two cells from BUILD
type 0 was incorrect. At `0x28238..0x2823b`, EBP is changed from the BUILD
record pointer to the descriptor pointer at `0xe6120 + 74 * type`; therefore
the later compare at `0x2824f` reads descriptor byte +4, not the type ID.
For Repair Facility descriptor 0, that byte is ASCII `c` (`0x63`) from
"Vehicle Repair Facility", so the compare with zero fails and `sub bl,2`
is skipped. Its tested bounds use the full 5-by-4-cell descriptor. The
earlier implementation and two-cell boundary test are superseded. The shell
and ground-fire tests now cover the Repair Facility lower half, the inclusive
64-pixel bottom edge, and rejection at 65 pixels. Reproduce the correction
with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 50 @ 0x28233'
-c 'px 16 @ 0xe6120' -c q data/Z/ZED.EXE`.

Open-rts
selects the lowest native building index in that footprint and permits
friendly building damage. Forts remain
excluded by their native separate lifecycle. `test_combat` checks a friendly
non-target factory, both inclusive edges and an outside point. Terrain and
other object damage and retail knockdown remain incomplete. Grenades use the
same rectangular explosion path, as confirmed by `0x5a280..0x5a288` clearing
projectile flags then setting bit 4, and `0x59363..0x593d0` taking the
ordinary non-water branch to `0x8476c`. This supersedes the earlier authored
3×3 weighted blast. Open-rts uses
the actual landing position for the explosion. Z save layout 15 distinguished
the new in-progress blast lifecycle. `test_combat` exercises real flight,
pending-impact save/load, the inclusive rectangle, ally exclusion and a
single delayed hit. Inspect with `r2 -q -e bin.cache=true -c 'pd 30 @
0x5a26d' -c 'pd 70 @ 0x59363' -c q data/Z/ZED.EXE`.
Zod instead applies radial distance falloff in
`src/zserver.cpp:ProcessMissileDamage`; that is not the retail rectangle.

**Grenade flight trace, partial:** `0x636cc..0x636f8` adds the signed
facing-indexed dword pair at `0x149174` to the robot's +0x2c/+0x2e before
calling `0x5a205`; it derives ESI from robot byte +0 divided by eight, with
zero replaced by one. The call's earlier branches select target coordinates,
including +8,+8 at `0x63689..0x63694`, or an accuracy-dependent adjustment
through `0x64250` at `0x63699..0x636c7`. That helper skips scatter when
the SQROOT.BIN distance from `0x60be8` is at most 6; otherwise it derives a
radius from a `0x70d37` random value divided by `65535 / max(1, DI)`,
draws a second random value masked with 0x3fe for SINCOS.DAT lookup, and
adds signed products shifted by 10 to the target coordinates. The caller's DI
is `(128 - adjusted unit accuracy) / 2`; exact RNG and aim branch parity are
not established in the engine. For a tracked unit, `0x75cc1..0x75d3a`
reads the target unit's top-left into CX/DX, adds eight to CX when target
class +0x79 is 2, applies `0x64250`, and writes the resulting point into
attacker +0x42/+0x44 with +0x46 = -1. The grenade action adds (8,8) to
that point, so its pre-scatter destination is target top-left +(16,8) for
class-2 guns and +(8,8) otherwise. If +0x46 names an indexed target with
high byte 0x55, the throw first refreshes those coordinates through the
same helper; other nonnegative high bytes reject the throw. The direct
coordinate branch instead uses +0x52/+0x54 when the low word of +0x50 is
0x0d80. `0x7ce72..0x7ce86` and `0x7d089..0x7d09d` copy command-record
words +0x2c/+0x2e/+0x30 into unit +0x50/+0x52/+0x54, and `0x7ce98..0x7cebe`
distinguishes the sentinel to resolve the latter as map coordinates. The
exact command producers and complete automatic targeting sequence remain
unresolved. Open-rts uses these unit aim points, the eight signed muzzle
pairs, the native tracked-unit distance gate and scatter formula, and the
SINCOS.DAT words preprocessed as at `0x70c24..0x70c3b`. It draws from a
saved/hashed combat seed using the native `0x70d37` generator. This stream is
separate from retail's global RNG and is sampled at throw time; retail caches
tracked aim and refreshes it on its own schedule, and its +0x93 flag doubles
the tracked scatter radius at `0x75d10..0x75d19`, which is not yet modeled.
`0x7dc90..0x7dceb` updates +0x93 one unit toward the terrain-dependent value
at `0x11742c`, sampled at unit origin +(5,11), unless global 0x12ec7e is
nonzero. Nonzero values are used to offset and clip the unit drawing at
`0x7ddbf..0x7de06`; at values at least 16 `0x7e0f8` sometimes creates an
effect. This routine is reached from `0x7d2e3` in the unit drawing path;
`0x2666f` also calls that drawing routine for the hardware preview but sets
0x12ec7e to 1 around the call (`0x26668..0x26674`), so preview does not
mutate depth. For terrain IDs 0..66, table `0x11742c` contains nonzero
targets only at IDs 9 → 7, 38 → 4, 39 → 11 and 42 → 16. Therefore the
timing, simulation/render coupling and any other consumers need tracing
before a lock-step depth ticker or a direct terrain test can replace it.
The engine always applies the 25% accuracy bonus; retail skips it when unit
+0x67 bit 0x80 is set (`0x75cf4..0x75d04`), a flag not yet modeled.
`0x77237..0x7723b` sets this bit with unit +0x62 bit 3 during an enemy-unit
engagement path; `0x77031..0x7707f` clears both after a failed range/target
check. This ties the flag to a tracked engagement, but the full entry and
exit lifecycle has not been mapped to engine orders, so treating every
grenade attack as engaged would be an unverified substitution.
Direct-coordinate mode invokes separate scatter at `0x636c7` with radius
`(128 - adjusted accuracy) / 2` and no final (8,8) offset. Open-rts applies
that formula to non-unit targets using their existing target position as a
stand-in for native command coordinates; it does not retain the original
clicked point. Mapping non-unit targets to direct mode and unit targets to
tracked mode is an inference: retail dispatches on the +0x50 sentinel,
whose command producers are not yet fully traced. `test_combat` checks all eight launch facings, both tank and
gun aim anchors and the wider direct-coordinate scatter. `0x5a205` initializes the common
Bresenham record via `0x5a39e`, then `0x5a2b1..0x5a314` derives an arc-table
index from squared coordinate differences shifted by seven, capped at 1023,
and the runtime lookup at `0x104028`; its five table pointers at `0x148b9c`
are 0x148bc0, 0x148bc2, 0x148bc6, 0x148bcc and 0x148bd4. The first byte
of the chosen table divides the major-axis distance and the rest supply arc
samples. Correction: `0x104028` is the allocated address of WARDATA.PAC's
SQROOT.BIN; `0x6fb6c` assigns it and `0x70bf5..0x70c06` loads that asset.
The level already loads the same native table, so its contents are available.
The ESI value from the robot's +0 byte survives the call into `0x5a39e` and
is popped into EDX at `0x5a3d5`; DL is stored as both projectile speed bytes
at `0x5a3fc..0x5a403`. Thus grenade speed is max(1, robot byte +0 / 8).
`0x510b7..0x510fd` resolves the manufactured member's 44-byte robot record
and copies record +0x1c (strength) to unit +0 and +1; unit allocation at
`0x7a66b..0x7a670` initially sets +0 to 40 before record setup. The shipped
first robot records for Grunt, Tough, Sniper, Psycho, Pyro and Laser have
strength 25, 100, 40, 30, 50 and 50, giving grenade speeds of 3, 12, 5, 3,
6 and 6 pixels per native update. Open-rts authors those speed values and runs
native updates within its 30 Hz simulation. A scan of the 48 group records and their 21 member slots finds only
robot identities 2, 3, 4, 6, 17 and 18 for those weapon types in the shipped roster;
custom robot identities and runtime strength changes remain unmodeled. Recheck
the shipped group records with `od -An -v -tu1 data/Z/ROBOTS.DAT | awk
'{for(i=1;i<=NF;i++) a[n++]=$i} END {for(g=0;g<48;g++) for(j=0;j<21;j++)
{p=18000+g*82+28+2*j; r=a[p]+256*a[p+1]; if(r<400 &&
(a[r*44+34]==2 || a[r*44+34]==3 || a[r*44+34]==4 || a[r*44+34]==7 ||
a[r*44+34]==17 || a[r*44+34]==18))
c[a[r*44+34] ":" a[r*44+28] ":" r]++} for(k in c) print k,c[k]}'`.
`0x594a8..0x59518`
advances that sample based on traveled distance,
adds launch-terrain height +1, and can terminate flight when a terrain height
exceeds the resulting threshold. The sample pointer advances only once per
native update when the signed segment counter is negative, resetting that
counter to its initial quotient; `0x5a4c8` subtracts actual major-axis pixels
from it. The five tables contain respectively {16}, {16,12,16},
{16,12,8,12,16}, {16,12,8,4,8,12,16}, and {16,12,8,4,0,4,8,12,16};
their leading bytes are the sample counts. Before the terrain test,
`0x59440..0x59484` also terminates the projectile once squared distance
from its stored launch point reaches the square of projectile +0x29 times
eight; `0x5a419` initializes +0x29 from robot +0x71, which `0x50df7..0x50dff`
initializes from weapon record u16 +2 shifted right three. The existing
authored attack range represents this same value. `0x5a4c8` steps the major axis by projectile
speed. Open-rts now uses an ordinary grenade mobj with native 70 Hz integer
major-axis stepping, the five sampled arcs, range and terrain checks in this
order; its saved/hashed flight state requires Z save layout 16, and the
combat RNG added in layout 17 is also saved/hashed. Target refresh,
direct-coordinate selection and strength mutation remain approximate, as do launch-update
phase and other projectile/unit interactions. Grenade sprite phase is per
projectile; native `0x59554..0x59559` instead uses global animation counter
`0x103d07`. `test_combat` checks all six speeds, actual flight, sampled arc,
range and terrain boundaries, saved flight and invalid saved arc. Inspect with `r2 -q -e bin.cache=true -c 'pd 55
@ 0x63650' -c 'pd 55 @ 0x5a2b1' -c 'pd 45 @ 0x594a8' -c 'pd 30 @ 0x5a4c8'
-c 'pd 15 @ 0x6fb62' -c 'pd 10 @ 0x70bf5' -c 'pd 35 @ 0x5108c'
-c 'pd 15 @ 0x7a660' -c 'pd 60 @ 0x64250' -c 'px 32 @ 0x148b9c' -c q data/Z/ZED.EXE`.

**Impact effect-object path, partial:** `0x8476c` also calls `0x8523f` at
the same impact-minus-(12,24) coordinates. Unless global +0x14c05a blocks
it, `0x85257..0x852a9` probes four points in order: offsets (4,16),
(20,16), (4,32), (20,32) from that argument, or impact-relative
(-8,-8), (8,-8), (-8,8), (8,8). Each uses `0x28646`/`0x2853d` to find
the first matching record in the 200-slot 40-byte effect table, subject to
effect +0x0d flags and descriptor-dependent inclusive bounds. At the first
match `0x85347` subtracts damage from effect byte +0x0f and branches on
zero/sign into destruction handling. `0x4a3d2..0x4a414` routes native object
IDs 8, 24, 26, 29, 31, 33, 35 and 37 (empty vehicles in `objects.inc`) to
`0x4a4cb`, which sets effect +0x0d bits 0x30 and copies word `0x103f2d`
into byte +0x0f; its static executable value is 8. IDs 22 and 23 (empty
Gatling and Howitzer) instead use `0x4a472`, copying word `0x103f21` (static
value 5). `0x2853d` accepts their bit 0x10/0x40 for impact probes. Other
creation paths can initialize +0x0f from weapon data (`0x4a28a`) or the
default 50 (`0x4a41a`); this prevents treating all matched effects alike.
On destruction, `0x853ee` branches on descriptor flags; an eligible flag-4
object modifies the terrain byte at `0x85431..0x85447`, while other selected
descriptor IDs enter the four-cell handler at `0x8551a`; it finally removes
the effect at `0x85558`. The runtime writers of the global values, ownership
and exact empty-to-occupied health transfer, and the complete destruction
consequences remain unverified. In particular, the engine represents empty
vehicles and guns as ordinary neutral unit mobjs rather than this effect
record, so the field cannot be directly substituted for body HP. This is not evidence
that all scenery mobjs can receive ordinary unit damage. `0x8476c` also calls
the separate `0x84f9d` path and a tile-based lookup at `0x27e0f`. Reproduce
with `r2 -q -e bin.cache=true -c 'pd 35 @ 0x84822' -c 'pd 55 @ 0x8523f'
-c 'pd 50 @ 0x2853d' -c q data/Z/ZED.EXE`.

**Empty-object transfer and grenade-box destruction:** when a robot enters
an empty object, `0x63a1d..0x63a9d` allocates its body record and sets
current body HP +8 to `25 * effect[+0x0f]`, and maximum body HP +0x0a to
`25 * effect[+0x27]`. The `0x4a184` creation path calls `0x4a28a`, which
copies weapon +5 to both effect +0x0f and +0x27; damage to the empty object
therefore survives boarding in 25-HP increments while maximum uses the
original value. The separate `0x4a30e`/`0x4a4cb` default-object path copies
global `0x103f2d` to +0x0f but no +0x27 initialization was observed there;
the interaction with prior slot contents remains unknown. Likewise, the
globals' runtime writers were not found in the linear disassembly, which
does not exclude indirect writes. On effect destruction, `0x8563a` checks
base sprite 350/351 (the two grenade boxes), writes terrain value 0x16 at
their location and calls `0x8476c` with damage 127 under flags that suppress
recursive effect damage. This proves a box-explosion path, but its damage
allocation, tile effects, and interaction with pickup/removal still need
an end-to-end trace before representing it as an ordinary missile blast.
Inspect with `r2 -q -e bin.cache=true -c 'pd 50 @ 0x63a1d' -c 'pd 30 @
0x4a184' -c 'pd 35 @ 0x4a28a' -c 'pd 38 @ 0x4a4cb' -c 'pd 48 @ 0x8563a'
-c q data/Z/ZED.EXE`.

**Driver-loss conversion:** when a bullet kills an exposed driver,
`0x5ae13..0x5ae1f` sets `0x148be0` while calling `0x860fd`. The latter
reaches the unit-removal path `0x61560`, whose `0x617f1..0x6182b` branch
allows a surviving body to become an empty object. At `0x61bb9..0x61be3`
the new effect gets `floor(max body HP / 25)` at +0x27 and
`max(1, floor(current body HP / 25))` at +0x0f. Boarding converts those
bytes back to body units through `0x63a85`; a remainder below 25 is lost,
and a surviving body below 25 becomes 25. Open-rts applies that quantization
on fatal driver loss while retaining the same neutral mobj; its separate
Zod-derived voluntary ejection path is not claimed to be this retail path.
`test_combat` checks 499/500 becomes 475/500. Inspect with `r2 -q -e
bin.cache=true -c 'pd 24 @ 0x5adfb' -c 'pd 32 @ 0x617ed' -c 'pd 55 @
0x61b4e' -c 'pd 45 @ 0x63a1d' -c q data/Z/ZED.EXE`.

**Grenade-box blast geometry:** `0x8567e..0x85699` calls `0x8476c` at
box origin minus (16,16). Its building lookup consequently tests the box
origin (assuming `0x14c05f` clear). `0x84c58..0x84c65` sees the box's
`0x14c05b` flag and stores team and source as `0xff`; the later frame-3
unit pass at `0x85ce4` therefore filters no team and tests inclusive unit
anchors in box-origin-relative bounds x -22..+22, y -6..+26. The immediate
`0x8523f` effect lookup is disabled by `0x14c05a`, so this nested call does
not itself trigger another effect object; the delayed unit pass is separate.
Both flags are cleared after the nested call. Its explosion record is
allocated by the common path, so allocation exhaustion and exact pass timing
also matter. The impact probes' eligible effect instances and initial health
still need mapping to each map-loaded grenade box before implementing the
trigger. Inspect with `r2 -q -e bin.cache=true -c 'pd 48 @ 0x8563a' -c
'pd 24 @ 0x84c38' -c 'pd 48 @ 0x85ce4' -c 'pd 25 @ 0x8523f' -c q
data/Z/ZED.EXE`.

**Map-loaded box trigger:** the OBJECT loader `0x18427..0x18443` passes
the ten-byte map record's type +4 and weapon index +5 into `0x4a184`.
That calls `0x4a28a`: index `0xff` initializes effect +0x0f to zero;
otherwise it copies the selected 42-byte ROBOTS.DAT weapon record +5.
Grenade box descriptors 9/10 have flag 0x31, and `0x4a1e4..0x4a1ed` sets
effect +0x0d bit 0x40 for descriptor bit 0x10, making them eligible for the
ordinary `0x2853d` shell probe. For example `OBJECT01.DAT` has both `0xff`
and 13 in box record +5; shipped weapon 13 has +5 = 2. At `0x85347` a
positive shell hit therefore destroys a zero-health box immediately, while
a 2-health box survives one point and explodes at zero or below. Boxes are
removed by the outer effect destruction after the nested blast is scheduled;
the separate collection path does not invoke this destruction handler.
Open-rts retains the per-crate effect health and OBJECT slot, using authored
C values for weapon +5. A shell probes crates in native point order, applies
damage to the first matching crate, and on destruction creates an ordinary
saved mobj for the delayed teamless unit blast. It applies the nested building
hit and saves the terrain change at the box origin; pickup removes a box
without exploding it. The engine approximates frame-3 delay with three 30 Hz
tics, and does not reproduce native explosion-pool exhaustion. Map-loaded
unoccupied vehicles and guns also participate in that lookup in OBJECT order,
using the native 24-pixel inclusive extent for descriptor flag 0x32, raw
effect health and 25:1 conversion to body health on boarding. Destroying one
removes its empty mobj without triggering the box explosion. `test_combat`
checks an empty Jeep and an unboardable Truck preempting a box, damage and boarding, save/load,
destruction and a following shot reaching the box. Native object-destruction
visual effects, complete native effect-slot occupancy, and dynamic eligible
effects remain unmodeled, so a
crate can still be hit when retail would select another effect. Shell interception, remaining terrain
effects and complete native ordering are likewise unmodeled. `test_combat`
checks damage, non-chaining, delayed all-team damage and save/load; `test_capture`
checks pickup without an explosion.

**Map-loaded wreck preemption:** descriptor flag 0x10 causes the loader
`0x4a1e4..0x4a1ed` to set runtime effect +0x0d bit 0x40, so `0x2853d`
selects the five map-object wreck types 59 and 63..66 in addition to crates
and empty vehicles. Their descriptor low bits yield an inclusive 24-pixel
square, and the loader's weapon-index byte supplies effect health through
`0x4a28a` even for these ordinary object types. If the selected wreck has
descriptor flag 4, `0x853ee..0x85447` replaces the terrain attribute at its
origin, adding 16 to y when flag 2 is set, with `(old & 0x80) | 0x16`;
otherwise these five wrecks remove without that terrain write. The compare
with 7 follows masking to bit 0x80, so it does not suppress this write.
Open-rts now includes represented eligible wrecks in the same first-slot
probe, initializes their saved health from the authored weapon values,
removes them on a fatal hit, and saves/rebuilds the terrain attribute. Native
debris animation remains unported. `test_detour` checks map-loaded weapon
and 0xff health; `test_combat` covers all five wrecks, a noneligible earlier
object, 24/25-pixel bounds, preemption, subsequent crate hit and save/load
of health and terrain. Reproduce with `r2 -q -e bin.cache=true -c
'pd 42 @ 0x4a1df' -c 'pd 35 @ 0x4a28a' -c 'pd 48 @ 0x2853d'
-c 'pd 52 @ 0x853ee' -c q data/Z/ZED.EXE`.

**Driver-loss allocation constraint:** `0x61b4e` calls `0x6140f` before
transferring the body health into a new empty effect. Except for effect IDs
5 and 0x15..0x17, `0x6140f` first calls `0x6147d`: it rounds the position
using `(coordinate + 7) & 0xfff0`, then checks four terrain bytes at
offsets 0, 1, 0x80 and 0x81 through the table at `0x11ceae`. Any nonzero
table entry rejects placement. `0x4a5d7` then scans 200 40-byte effect
records in order for a negative first word, failing if none is free. Both
failures reach `0x61c7f`, which frees the original unit record. Thus giving
a driverless unit an arbitrary free slot among only the effects currently
modeled would miss terrain rejection and competition with other effects.
`0x5fcdd` maps the rounded position to the 128-wide native attribute plane;
after `0x6147d` adds 0x4000 this is the terrain plane represented by
`zmap_t.terrain`. For the shipped terrain IDs 0..66, the table permits only
0, 7, 8, 10, 22, 23 and 59. The four gun IDs skip this terrain check;
the exposed-driver Jeep does not. The Jeep unit type 0x22 selects signed
offset (0,-7) at `0x14b01c`; the subsequent subtraction of four from x
places the object at unit origin +(-4,-7). `0x6147d` rounds both coordinates
to `(coordinate + 7) & 0xfff0` and returns those rounded coordinates to
`0x61440..0x61443`, which stores the empty effect there. Open-rts converts
its unit center back to native origin and applies this placement and terrain
test on Jeep driver loss. On gun driver loss open-rts uses the first
free represented effect slot, transfers quantized health and changes to the
empty sprite, allowing shell damage and subsequent boarding; if all represented
slots are occupied it removes the gun. Unrepresented native effects can occupy
slots, so allocation and collision ordering are approximations. The engine
converts the unit center to its native origin before applying the offsets at
`0x14af94` and the common x−4 at `0x617ed`. The resulting gun effect offsets
are Light Gun (−4,0), Missile (0,0), Gatling (−4,−1), and Howitzer (−1,−6).
Unlike the Jeep, these gun IDs bypass `0x6147d` and retain unrounded origins.
`test_combat` checks all four origins, save/load, a shell hit,
boarding, represented pool exhaustion, and Jeep placement on permitted and
blocked terrain. Reproduce the table with `r2 -q -e bin.cache=true -c
'pxj 67 @ 0x11ceae' -c q data/Z/ZED.EXE`; reproduce the control flow with
`r2 -q -e bin.cache=true -c 'pd 30 @ 0x6140f' -c 'pd 35 @ 0x6147d' -c
'pd 15 @ 0x4a5d7' -c 'pd 10 @ 0x61c7f' -c 'px 96 @ 0x14afa8' -c q data/Z/ZED.EXE`.
Inspect with `r2 -q -e bin.cache=true -c 'pd 25 @ 0x18418' -c 'pd 35 @
0x4a184' -c 'pd 35 @ 0x4a28a' -c 'pd 15 @ 0x85338' -c q data/Z/ZED.EXE`,
and `xxd -g1 -c10 data/Z/LEVEL01/OBJECT01.DAT`.

Reproduce the trace with `r2 -q -e bin.cache=true -c 'pd 72 @ 0x592ff' -c
'pd 20 @ 0x84c38' -c 'pd 25 @ 0x85ce4' -c 'pd 30 @ 0x64384' -c q
data/Z/ZED.EXE`, and run `make build/bin/tests/z/test_combat
build/bin/tests/z/test_cliffs build/bin/tests/z/test_commander` followed by
each binary with `SDL_VIDEODRIVER=dummy`.

### Shell flight (2026-11-12)

**Fire Truck water:** unit type 0x26 dispatches `0x59ffb` at `0x58c60`.
Its ROBOTS.DAT weapon 14 has damage 20 and shot-speed byte 8; the created
projectile sets +0x21 to 0x42 and +0x17 to 16. `0x59498` selects
`0x59b63`, whose +0x17 increment and common `0x5a4c8` step produce
successive major-axis speeds 1 through 8 pixels per 70 Hz update; its
drawn pictures are SPRITES.RSC 1622..1625. The unit-target branch
`0x76849`/`0x76aa3` aims at target unit top-left +(12,8). At arrival,
`0x59363..0x59385` halves projectile damage and calls `0x8476c` with the
impact coordinates unchanged. Thus the common explosion's unit bounds are
x−6..+38, y+10..+42 relative to water impact, and its building point is
impact +(16,16), assuming `0x14c05f` clear. This differs from the shell
branch's (−12,−24) adjustment. In particular, these bounds do not by
themselves guarantee that the chosen target anchor is hit.

Open-rts launches an ordinary saved water mobj through normal attacks. Its
state action runs the native integer major-axis movement and acceleration
in 70 Hz substeps, cycles the four projectile pictures, checks the native
terrain-height table against the launch tile's height plus one, and stops
at the first higher in-flight sample. The arrival check precedes that sample
as in `0x59349`; equal height passes. The water effect uses the shared shell
explosion handling with the corresponding offset. Its launch point now uses
the native Fire Truck hull and nozzle offsets: `0x590a1..0x590bc` adds the
signed byte pair at `0x14b474` indexed by unit facing to unit top-left;
`0x59197..0x591a7` adds the signed word pair at `0x148966` indexed by body
+0x15. `0x58b24..0x58b92` computes the nozzle's desired bearing from unit
top-left +(14,12), rotates body +0x15 one direction on alternate updates,
and fires only after it reaches that bearing. `0x5a648` uses integer half-axis
tests with asymmetric equality. Open-rts uses the native offset tables and
bearing at shot time; it does not separately animate or time the nozzle turn.
In the tracked-target branch, `0x58b0f..0x58b18` decrements the signed
unit +0x3c timer and reaches the aiming calculation only after it becomes
negative. `0x58b71..0x58b8d` changes one heading on the appropriate global
phase and resets that timer to 2, so a subsequent attempt requires three
branch visits. This is not a universal firing gate: a distinct path at
`0x58040..0x58114` can write heading directly at `0x580ad..0x580b4`.
Its unit +0x67/+0x78 gates and target mode are not fully mapped to engine
orders, and the engine's 30 Hz attack-state lock introduces separate timing.
Waiting for a turn on every engine attack would therefore assert an
unverified correspondence. Inspect `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 100 @ 0x57f8b' -c 'pd 65 @ 0x58040'
-c 'pd 55 @ 0x58acb' -c q data/Z/ZED.EXE`.
The common explosion applies object and building damage immediately at
`0x8476c`; `0x85b2f` advances its animation on alternating native updates and
calls the unit-damage pass `0x85ce4` at frame 3. The explosion loop at
`0x14ec2` precedes projectile updates at `0x154a0`, so a new explosion first
advances on a subsequent update. Open-rts applies the unit pass three 30 Hz
tics after impact, an approximation of the native five or six 70 Hz updates
depending on phase. The saved water mobj carries this pending action; Z save
layout 13 distinguishes the changed impact lifecycle. Non-unit aim, complete
terrain/effect interactions, native effect-pool exhaustion, and exact update
phase remain approximations. Shells use the same immediate object/building
and delayed unit passes; Z save layout 14 distinguishes their changed impact
lifecycle. When a shell destroys a grenade box, the engine's thinker order
may differ from native explosion-slot allocation order, affecting attribution
when both blasts kill the same unit. The existing direct non-unit target
fallback (such as bridges) remains immediate; its native terrain path has
not been traced. `test_combat` covers normal attack dispatch, real accelerating substeps,
sprite/height boundaries, interception, terminal-tile order, save/load,
all eight hull/nozzle headings, bearing ties, immediate building damage,
delayed unit damage across save/load and an inclusive damage boundary with
ally exclusion.
Inspect with `r2 -q -e bin.cache=true -c 'pd 40 @ 0x58c3a' -c 'pd 55 @
0x59ffb' -c 'pd 30 @ 0x59b87' -c 'pd 35 @ 0x5934f' -c 'pd 20 @
0x76849' -c 'pd 10 @ 0x76aa3' -c 'pd 40 @ 0x58b24' -c 'pd 20 @
0x5909b' -c 'pd 20 @ 0x5915f' -c 'pd 75 @ 0x5a648' -c 'px 16 @
0x14b474' -c 'pxw 8 @ 0x148966' -c q data/Z/ZED.EXE`, and inspect weapon 14
with `dd if=data/Z/ROBOTS.DAT bs=1 skip=22588 count=42 2>/dev/null | od -An -tu1`.

**Confirmed** on the same executable: the shot-speed byte from weapon
record +0x23 is copied into the projectile at `0x5a3fc..0x5a403`.
`0x5a4c8..0x5a523` and `0x5a528..0x5a57f` step a Bresenham major axis
by up to projectile +0x16 pixels per native update; for the shipped shell
weapons that byte is 4, 5, 8, 10 or 12. Correction: ordinary shell creation
`0x59fa2..0x59faa` sets flags 3 and accumulator +0x17 to 16. `0x5948a`
therefore selects `0x59a35`, which advances the accumulator by 16 after
each step, giving major-axis speeds 1, 2, 3 and so on up to +0x16. This
ordinary branch draws SPRITES.RSC 1622..1625 at `0x59b04`, not 1634: the
earlier 1634 conclusion described the different arc branch at `0x59538`.
It checks terrain height at `0x59a87..0x59ac3` and the shared range gate
at `0x59440..0x59484`; destination arrival precedes both. Open-rts now
uses an ordinary saved mobj and its state action for 70 Hz integer stepping,
acceleration, range and terrain stops; Z save layout 18 stores this flight
state. The explosion animation remains the earlier stand-in.
**Dispatch correction:** the preceding conclusion applies to the
`0x59ed1` initializer, not every shell-bearing unit. Vehicle firing dispatch
`0x58bcc..0x58c71` sends native type 0x18 (Mobile Missile) to the special
multi-shot `0x58e2f`/`0x59ed1` path, while ordinary tank types 0x06, 0x19
and 0x1e use `0x5a205` at `0x58c71`; the direct firing path `0x580da..0x580ee`
does the same. `0x5a205` stores the weapon speed in +0x16 and +0x17 through
`0x5a39e`, leaves flags 4 at `0x5a280..0x5a288`, and uses the same sampled
arc/terrain path as grenades. Since +0x17 is less than 16 for the shipped
tank speeds, `0x5a4d8..0x5a4e5` selects +0x16 directly on every update:
those tank shells move at constant native speed. With flag 8 clear they draw
SPRITES.RSC 1634 at `0x59538`, not the 1622..1625 sequence used by the
accelerating `0x59ed1` branch. Open-rts now selects the saved arc state for
Light, Medium and Heavy Tank shells; Tough/APC shells retain the confirmed
`0x59ed1` path. Fixed-gun dispatch `0x783d7..0x78539` sends type 0x05
(Light Gun) and 0x17 (Howitzer) to `0x5a205` as well; type 0x16 (Gatling)
uses bullets, while type 0x15 (Missile Gun) takes two `0x59ed1` calls at
`0x7843d` and `0x78499`. Those two missiles use facing-indexed origin tables
`0x14ac10`/`0x14ac50` and target-offset tables `0x14ac90`/`0x14acb0`.
Their selector 0x2a produces flags 0x15 at `0x59f54` and fixed RSC sprite
5345 at `0x59af0`. Mobile Missile type 0x18 takes three `0x59ed1` calls at
`0x58ebb`, `0x58f7b` and `0x5903b`: `0x59053` forms the first origin from
body-facing `0x1489c8`, turret-facing `0x148a48` and y−8; the next two add
the turret-facing offsets at `0x148b08`/`0x148b28` to both the first origin
and target. Selector 0x29 produces flags 0x25 and fixed RSC sprite 5425 at
`0x59afd`. Open-rts now emits the two/three independently damaging saved
mobjs with those tables, using the engine's current turret facing and target
anchor; target acquisition, smoke and exact retail turret timing remain
approximations. Z save layout 19 stores their sprite selection. `test_combat`
checks all tank and fixed-gun arc speeds, salvo counts, all eight fixed-gun
and 64 body/turret direction combinations, flight save/load and independent
impacts. The former statement
that all shells accelerate was an overgeneralization and is superseded here.
The range gate compares 32-bit squared displacement from launch against
`(+0x29 * 8)^2` by high word then low word, and detonates on equality or
greater. `0x5a419` copies +0x29 from unit +0x71; `0x50df7..0x50dff` derives
that byte from weapon u16 range shifted right three. `test_combat` exercises
both an exact range boundary and a distant target beyond it.

Missiles retain their firing team and snapshotted damage if the shooter is
removed. The existing thinker and save lifecycle preserve their originator,
target and aim point; removing either mobj clears its borrowed pointer.
Unit movement can evade a projectile because its impact point does not
follow the target. Tank targeting `0x76849` reads the target unit origin and
`0x76aa3` adds (12,8); `0x58c13..0x58c40` then calls `0x64250` with the
actual muzzle and radius `(128 - adjusted accuracy) / 4` (Fire Truck skips
this call). Open-rts now applies that target anchor and native distance,
SINCOS and RNG math for tank attacks on units, using the saved combat RNG.
The separate retail global RNG stream, +0x67 accuracy flag and cached target
lifecycle remain approximations; structure targeting is unchanged.
`test_combat` checks the no-scatter distance-six boundary, native trig result,
two RNG draws and save/load reproduction. Some other weapon scatter and muzzle positions
remain approximations. Tank muzzle placement is now traced:
`0x590c9..0x59111` temporarily puts body +0x15 (turret facing) in unit
+0x39, calls `0x64227` to add the signed word pair at `0x1492c8` to unit
origin, then adds the signed byte pair at `0x14b283` and (6,-9).
`0x5915f..0x591c9` adds the turret-facing word pair from `0x148946` for
Medium Tank type 0x06, `0x1489a6` for Heavy Tank type 0x19, or `0x148986`
for Light Tank type 0x1e. Open-rts uses these native tables and its current
absolute turret facing; retail turret acquisition and timing remain separate
approximations. `test_combat` checks all eight turret facings for all three
tanks, including a hull direction different from turret direction. Reproduce
with `r2 -q -e bin.cache=true -c 'pd 50 @ 0x590c9' -c 'pd 35 @ 0x5915f'
-c 'pd 12 @ 0x64227' -c 'px 32 @ 0x1492c8' -c 'px 16 @ 0x14b283'
-c 'px 32 @ 0x148946' -c 'px 32 @ 0x1489a6' -c 'px 32 @ 0x148986'
-c q data/Z/ZED.EXE`.
The fixed-gun firing paths call `0x64227` at `0x7822d` and `0x78302`
before dispatching Light Gun and Howitzer through `0x783d7`, so those two
use the same `0x1492c8` pivot indexed by unit facing. The Tough action
`0x60c9d..0x60cc6` instead adds its facing-indexed signed word pair from
`0x14aa54` directly to robot origin before launching via `0x59ed1`. Open-rts
now uses both offsets; `test_combat` checks all eight directions for Light
Gun, Howitzer and Tough. Reproduce with `r2 -q -e bin.cache=true -c 'pd 45
@ 0x7820b' -c 'pd 45 @ 0x782f2' -c 'pd 25 @ 0x60c9d' -c 'px 32 @
0x1492c8' -c 'px 32 @ 0x14aa54' -c q data/Z/ZED.EXE`.
For automatically targeted units, `0x78302..0x78351` uses that fixed-gun
pivot as the source, the target origin +(0,12) as the initial aim, calls
`0x7628f` for a possible moving-target lead, then calls `0x64250` with
radius `(128 - adjusted accuracy) / 4`. `0x7837f` dispatches the resulting
single aim to `0x783d7`, which applies its two port offsets if the weapon is
a Missile Gun. Open-rts now applies the anchor and native scatter once per
unit-target salvo using its saved combat RNG; both rockets share the result.
It does not yet model the moving-target lead, flag-dependent accuracy,
exact retail random stream or the explicit-coordinate branch at `0x78201`,
which takes its target from the gun body and does not run this scatter call.
`test_combat` verifies shared two-rocket scatter, native trig and save/load
reproduction. Reproduce with `r2 -q -e bin.cache=true -c 'pd 55 @ 0x782f2'
-c 'pd 40 @ 0x7628f' -c 'pd 45 @ 0x78201' -c q data/Z/ZED.EXE`.

**Further explicit-aim trace:** the command dispatch at `0x7c027..0x7c037`
indexes the table at `0x14b088` by the absolute value of unit +0x5a; entry 2
points to `0x7cc9d`. Player dispatch `0x47aec..0x47af3` writes that byte
from AL. At `0x7480f..0x74844`, the class-2 branch sets command 2 and
copies AX/BX into its first two argument words before calling the common
dispatcher; `0x74862..0x74896` similarly issues command 2 after its target
check. The surrounding UI selection and all coordinate/target validity
gates are not yet mapped to the engine's input actions. This path is reached
from `0x7471b` after `0x7a7ff` fails to resolve a unit under the pointer. For
class 2, the `0x74752..0x747af` branch first applies `0x591ca`, then checks
`0x193f0` and `0x4a03b`; a different outcome selects command 4 instead of
the command-2 route. A resolved unit takes the separate `0x74980` branch,
which calls `0x74a3a` to encode group or unit sentinels before sending 2.
These tests prevent treating every empty map click as a valid attack order.
`0x7cc9d..0x7cd5b` copies unit words +0x50/+0x52 into the gun body at
+0x0e/+0x10 before entering action 4.
Action 4's `0x78540..0x786de` separately checks those coordinates with
`0x764e8`, rotates the gun and, after further line-of-sight and reload
checks, calls `0x64250` for accuracy scatter at `0x786b4` before the same
shell dispatch. Thus the no-scatter call at `0x78201` does not prove that
every explicit-coordinate attack omits scatter. `0x764e8` also recognizes
the sentinel words 0xfb2e and 0xef1f as special group and unit references;
their handlers can replace the coordinates. Open-rts attack commands require
a target mobj (`game/g_cmd.c`), and a target's category alone does not
establish which native action or command supplied its aim. Do not equate all
non-unit targets with this action-4 coordinate path without tracing command
producers and target resolution. Inspect with `r2 -q -e bin.cache=true -c
'pd 70 @ 0x747e1' -c 'pd 50 @ 0x7cc9d' -c 'pd 100 @ 0x78540' -c 'pd 35 @ 0x764e8' -c
'pxw 12 @ 0x14b088' -e bin.relocs.apply=true -c q
data/Z/ZED.EXE`.

**Moving-target lead refinement:** for the fixed-gun caller above, the
ordinary branch of `0x7628f..0x763ec` admits target actions 2 and 7,
action 8 outside vehicle class 1, or a class-1 vehicle whose body +0x17
bit 0 is set (`test 1` at `0x762db`). The call to `0x640ff` gates
extrapolation using a random accuracy test; its threshold conditionally includes a 25% bonus when the
shooter +0x67 bit 0x80 is clear. It quantizes the source/target delta by
arithmetic shift 4, indexes the square-root table with the clamped sum of
squares, multiplies the table byte by 16, divides by shooter byte +0x76
(default 8 if zero), and masks the quotient with 0x3f. Starting from the
target's movement-pattern pointer +0x20, it consumes that many pattern
entries and adds their word values along the target-facing directions in
the eight-entry jump table at `0x14a788`. The loop executes at least one
pattern entry even when the masked count is zero. `0x7bec6..0x7bf05` chooses
the cycle head using the speed-indexed pointer table at `0x117e5c`;
`0x7bf10..0x7bf31` advances the current pointer when it matches +0xa6 and
its next pointer is nonzero, otherwise dispatching through `0x65087`. Target action, movement
pattern position, and the shooter flag are not presently equivalent to the
engine's velocity and route state; applying a simple velocity-times-distance
lead would not reproduce this branch. Reproduce with `r2 -q -e
bin.cache=true -c 'pd 90 @ 0x7628f' -c 'pd 30 @ 0x640ff' -c 'pxw 32 @
0x14a788' -c q data/Z/ZED.EXE`.
A zero period for timed missiles
now means one simulation step per tic, including flights longer than 99
tics; other missile periods keep their existing millisecond clock.
A failed shell allocation consumes the attack
instead of silently falling back to an immediate hitscan shot.
`tests/z/test_combat.c` checks cardinal and diagonal acceleration, native
sprite, terrain and range boundaries, moving and removed targets, shooter
removal and in-flight save/load; `test_cliffs` and `test_commander` cover
impact on the two terrain targets. Reproduce with `r2 -q -e bin.cache=true
-c 'pd 35 @ 0x59fa2' -c 'pd 60 @ 0x59440' -c 'pd 65 @ 0x59a35'
-c 'pd 30 @ 0x5a4c8' -c q data/Z/ZED.EXE`.

The native projectile's nearby-robot pass at `0x59707` is separate from
the remake's `DodgeMissile` waypoint: `0x59736..0x59740` accepts only
actions 0 or 1 and `0x59766` checks squared distance at most 64 before
calling `0x63465`. The intervening `0x5976d` comparison against action
`0x2b` cannot succeed after that action filter; the apparent `+0x7d = 2`
branch is therefore **disproven as reachable through this path**. The
called action has now been traced as described above; it has not been ported.
`0x63465` first calls `0x62db2`, which checks terrain at unit top-left
`(+5,+11)` and rejects terrain 0x09, 0x26, 0x27 and 0x2a. It then calls
`0x61fac`, which can reject based on group state and a `0x78f61` search,
before setting action 0x2b. These gates do not establish equivalence to
Zod's idle missile-dodge waypoint.

Further trace of this reaction in `ZED.EXE` (SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`):
the projectile update calls the proximity pass at `0x59318` before the
projectile-type movement dispatch at `0x59342`. On entry, `0x63473..0x63491`
sets action 0x2b, frame `(facing & 0x0e) * 3 / 2`, and timer 4. The action
table at `0x14b1b8` gives sprite base 2075; four facing groups each have
three consecutive frames. On updates where `0x10e91b` is zero,
`0x62cec..0x62d24` rechecks eligibility, advances twice, holds the last
frame for four updates, and exits on the next update. No position write
occurs in that action.

The eligibility gate is materially more than a nearby-distance test:
`0x61fac..0x62023` rejects absent or invalid squad identifiers, group
flag +9 bit 1, nonzero group +0x3d, conditional group +0x3a, and a
combination of group +0x10 and +0x12. Otherwise it calls `0x78f61`;
if that returns a candidate, twice its returned distance must exceed the
unit's +4 byte for the reaction to proceed. That search has its own unit
and group flag filters and selects directions through `0x104558` and
`0x104578`; it can also mutate the searcher's +0x6f and +0x74. The engine
does not yet represent this complete eligibility/search lifecycle, so a
simple all-idle-robots radius scan would change behavior and is not
implemented. Reproduce with `r2 -q -e bin.cache=true -c 'pd 95 @ 0x61fac'
-c 'pd 65 @ 0x78f61' -c 'pd 45 @ 0x62cec' -c 'pd 45 @ 0x63465'
-c 'px 16 @ 0x14b1b8' -c q data/Z/ZED.EXE`.

### Vehicle body degradation (2026-11-12)

**Confirmed** for `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
`0x86d55` compares health before and after a hit against `(max/2)/2`,
`max/2`, and `max/2 + (max/2)/2`. On a downward crossing it multiplies
the current body +7 speed and +0x20 fire-rate bytes by 80, 85 or 90,
then integer-divides by 100. One hit crossing multiple levels applies
only the lowest reached scale; separate crossings compound. `0x86ded`
retains the fire byte for unit types `0x22` and `0x16`, assigned to the
Jeep at `0x6378f..0x639a3` and Gatling at `0x50b8c..0x50b91`.
The vehicle firing path `0x58bb8` uses body +0x20, while paths including
`0x60c4c` use unit +0x75. The existing C unit table provides plain-ground
speed levels and reload durations; the shipped vehicle/gun speed bytes are
exactly ten times those levels, so the port compiles the initial bytes from
those literals and quantizes scaled speed through the existing native level
table. Unit HP before the hit is supplied by the common damage lifecycle.

The Z save-layout version is 3 and includes mutable speed, fire and accuracy
bytes and their
initialization flag in the lockstep checksum. Correction: the repair bay
also restores selected bytes on entry, as documented below. On the direct
completion path, `0x3fe59..0x3fe6d` clears
unit +0x67 bit 0x40 and copies body max HP +0x0a to HP +8 unless ownership
changed. The subsequent visible call `0x57ce9` writes the unit and group
orders/coordinates, rather than restoring body speed or fire bytes. This
narrows the search but does not exclude other repair callbacks. Inspect with
`r2 -q -e bin.cache=true -c 'pd 45 @ 0x3fe40' -c 'pd 15 @ 0x57ce9' -c q
data/Z/ZED.EXE`. The currently selected body-based firing path covers Light,
Medium, Heavy and Mobile Missile vehicles; other paths retain their existing
cooldown pending further tracing. `0x86df0..0x86e01` also scales unit +2
(accuracy) and unit +6. Accuracy now affects the driver-hit roll; unit +6's
meaning remains **unknown**, and the earlier interpretation of it as weapon
damage was incorrect. Focused
threshold, multi-threshold, Jeep, healing and save/load checks run with
`make build/bin/tests/z/test_combat` and `SDL_VIDEODRIVER=dummy
build/bin/tests/z/test_combat`.

**Repair bay restores speed and accuracy on entry:** In the same executable,
the owned-bay branch at `0x7a03f..0x7a09f` copies body +0x0c into +7
and unit +3 into +2. This happens on entry, before repair stock is spent,
and does not restore body fire +0x20. `0x50c14..0x50c1a` initializes the
speed baseline from weapon +4; after boarding, `0x63a64..0x63a6a` initializes
both current and baseline speed from the empty effect's +0x10. Boarding a
previously damaged hull therefore makes its retained speed the new baseline.
Open-rts now keeps that baseline in saved and hashed mobj state (Z save
layout 25), restores it and configured driver accuracy on owned-bay entry,
and retains the damaged fire byte. Accuracy uses the existing authored
per-type configuration; native experience and mutable robot identity remain
approximations. `test_repair_facility` checks real damage, approach, entry
before health recovery, save/load, ownership loss and completed repair.
`test_apc_driver_value` checks a damaged, ejected and reboarded APC baseline
and save/hash continuity. Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 40 @ 0x7a03f' -c 'pd 18 @ 0x50c0e'
-c 'pd 20 @ 0x63a50' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Repair occupants and projectile selection remain unresolved:** bay entry
`0x7a03f` sets unit +0x67 bit 0x40, while the bullet/explosion spatial-bin
builder `0x64138..0x64190` skips units whose group +9 has bit 0x20. The
direct writes inspected include `0x3ff8f` on bay exit and the separate
transition at `0x7c00d`, with clears at `0x7b2d8`/`0x7b31b`; entry itself
does not establish when that group bit is set. The latter transition also
depends on unit +0x98 bit 0x10; `0x7c5a8..0x7c5f6` sets that bit for
native order +0x54 equal to 3, or equal to 4 for class-1 vehicle types 0x18/0x19.
Those order values are not mapped to every engine route. Thus the native occupant's
complete projectile immunity cannot be inferred from its hidden state alone.
The engine's shared target selector excludes its `MF_NOBLOCKMAP` bay
occupant, while Z's custom bullet and blast scans have separate eligibility;
their exact relationship to native occupancy remains unverified. Inspect
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @ 0x64138'
-c 'pd 40 @ 0x7a03f' -c 'pd 25 @ 0x3ff66' -c 'pd 35 @ 0x7c5a8'
-c q data/Z/ZED.EXE`.

**Terrain-speed command override:** `0x7988e..0x798c1` replaces the
terrain modifier with +10 before its signed division by ten when a vehicle
has unit +0x31 bit 0x10 or unit +0x6f bit 0x20; for robots, group +9 bit 8
when a group exists, or unit +0x6f bit 0x20, has the same effect. The latter unit bit is set at
`0x750b0`, and is cleared then conditionally set according to unit +0x54
at `0x7c85c..0x7c866` and `0x7cd6b..0x7cd75`. These are distinct native
order/target paths, so a nonnull engine attack target alone does not prove
the override applies. Its full lifecycle remains unmodeled. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @ 0x79882'
-c 'pd 25 @ 0x75090' -c 'pd 20 @ 0x7c83e' -c 'pd 15 @ 0x7cd5b'
-c q data/Z/ZED.EXE`.

**Campaign empty-vehicle record check:** scanning active ten-byte
OBJECT01–20 records for descriptors with flag 0x32 found only the matching
weapon index for each descriptor (for example Jeep 33→13 and APC 31→10).
No active empty Truck, Fire Truck, or weapon index 0xff occurred in those
records. This establishes the loader's input for these campaign files only;
it does not establish retail behavior for malformed or custom mismatches.
Reproduce by inspecting each `data/Z/LEVELnn/OBJECTnn.DAT` record's u16 X,
type byte +4 and weapon byte +5 against `games/z/objects.inc`.

**Accuracy configuration.** The 32 ROBOTS.DAT group records at `0x4650`
contain up to 21 little-endian robot indices at +0x1c; each 44-byte robot
record names its weapon at +0x22 and accuracy at +0x1d. All references in
the shipped active groups agree on one accuracy for each weapon, so the C
table in `g_game.c` preserves the previous record lookup for those groups.
`test_units` compares every referenced record with the C literals, without
using game data as runtime stat authority. On boarding, the new driver's
configured accuracy replaces that of an empty vehicle; its subsequent body
damage scales the mutable value. Dynamic experience or changes to robot
records beyond the shipped groups are not represented by the C configuration.

### Stored guns and territory capacity (2026-11-12)

**Confirmed** on `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
`0x4317f..0x4318f` shifts the building's four built-list bytes at
`+0x4b..+0x4e` and inserts the newly manufactured group at the front.
`0x26aad..0x26ad6` temporarily excludes the queried building's current
product, calls `0x26b82`, and rejects a count of four or more. That count
includes active same-team class-2 guns in the territory, another building's
gun in production, every building's four nonempty built-list slots, and
pending placement records. `0x9de4a` also uses the territory count while
choosing the CPU's production. This corrects the earlier notes that treated
the four-slot list and its territory limit as unimplemented.

The engine stores up to four product types on each producer, newest first;
the shared production record continues to own the active product. It
enforces the territory limit for player and CPU selection, preserves stock
through capture and destruction, and can place any stored type via the
production window. Placing does not free a territory slot because the gun
then counts as deployed. A queued gun which finishes after another producer
reserved the last slot waits until a slot becomes free; pending placement
records do not exist because placement commands here are atomic. The Zod
`ZBuilding::AddBuildingQueue`/`ResetProduction` behavior supports mixed
upcoming unit products; ordinary Start with no stored gun and a running
product still closes the window without enqueueing a duplicate. The retail
ordering of an arbitrary mixed queue and exact destroyed-factory stock
lifecycle remain **unknown**. Zod `ProcessKillObject` leaves the cannon
list in place; the implementation follows it for factory destruction. Zod
limits its upcoming queue to five (`zbuilding.h:8`); the engine retains its
existing Z queue capacity of nine total slots as a documented policy difference.

Zod `BuildingCreateUnit`/`CannonsInZone` also impose a four-cannon zone cap,
counting stored and placed cannons. Retail's count is not identical: its
deployed-unit pass filters by team and it includes in-progress production
and pending placements. The tests follow the retail selection rule.
`tests/z/test_production.c` exercises mixed stock, cross-producer reservation,
retry after capacity is freed, the cap with deployed guns, capture and
destruction/rebuild, invalid serialized counts, save/load and checksum;
`tests/z/test_hud.c` covers product selection while stock exists and placing
stock when no products are offered. Run both with `SDL_VIDEODRIVER=dummy`.

**Later CPU product selection:** `0x410bd`/`0x42775` choose the first
robot/tank product, while `0x41336`/`0x42a2c` choose again after production.
The corresponding selectors `0x9de4a`, `0x9de9b` and `0x9def5` use gun
class list `0x152ee2` after their first selection when the reserve-adjusted
territory value is at least 500, deployed guns number below two (four for a
fort), and the combined gun capacity `0x26ab4` is below four. Robot
factories and forts also require rating strictly greater than 1000; tank
factories have no such extra test. `0x42044`/`0x42e91` set the temporary
flag at `0x20a448` on the gun placement path, forcing the following
selection back to the normal unit list. Open-rts selects the CPU's next
product in its existing production callbacks and uses its existing
reserve and territory counts; its immediate stored-gun handoff approximates
retail placement timing, and generic producer-availability checks still
apply. Player factories retain their existing repeat behavior.
`test_production` covers the reserve threshold, rating boundary and a
fourth gun followed by mobile production. Inspect with `r2 -q -e
bin.cache=true -c 'pd 90 @ 0x9de4a' -c 'pd 35 @ 0x9def5' -c 'pd 30 @
0x26ab4' -c 'pd 40 @ 0x42044' -c 'pd 30 @ 0x42b64' -c q data/Z/ZED.EXE`.

### Typed player routes and factory rallies

**Reference-derived, not a claim of retail parity.** Pinned Zod
`5ccb43ab76ee08c9f624906fb465dc3ba76a7a35` defines waypoint action,
position and target reference in `zobject.h:82..86,162..170` and processes
move, attack, enter and crane/unit repair at `zobject.cpp:2853`, `3140`,
`3286`, `3577` and `3756`. `zserver.cpp:1889..1892` copies every factory
rally waypoint to a newly produced unit. The engine keeps one Z route per
unit or producer, storing stable target IDs, and dispatches actions through
its ordinary move, attack, boarding and service code. Shift appends actions;
STOP, death and ownership changes clear the relevant route. Attack target
death or ownership change ends that attack step. A crane ground click on a
wreck resolves its ID using the building or bridge footprint, since wrecks
are not selectable in the shared picker. Enemy-fort attack orders use the
previously traced native entrance tiles and the existing fort-fall path.

`MAXWAYPOINTS` is an engine limit of eight pending actions. A queued
`TC_PATH` with `WP_ONCE` appends all its points atomically; if they do not
fit, or the requested queued mode is loop/backtrack, the existing route is
retained. An unqueued `TC_PATH` keeps its existing engine mode. Factory
rallies are one-shot templates. Zod's internal dodge and aggression policies
are not inferred from these player commands. Route state participates in
save/load and consistency hashing. Headless `tests/z/test_production`,
`test_capture`, `test_commander` and `test_fort` cover mixed routes, Shift,
target loss, bounded paths, boarding, wreck service and fort entry.

### Manufactured robot groups

**Confirmed**, DOS `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`:
fort and factory completion call `0x5060c` at `0x42131` and `0x42f8f`.
With manufacture flag `0x10f37b` set, `0x50a83` selects the production's
82-byte ROBOTS.DAT group and `0x50665..0x50683` walks up to 21 member words
at group +0x1c. `0x508cc` gives every manufactured member the same factory
origin; the initial-map four-pixel stagger at `0x50757..0x50770` is skipped.
`0x51044..0x51071` makes a leader with `0x77cc6` and attaches later
members through `0x77fd6`; `0x506c2` copies group +1 as formation selector.
Failures return carry at `0x506f0`/`0x5078c` without observed rollback of
already allocated members. Zod `zserver.cpp:1124..1157,2212..2251` also
creates a group at a common origin and gives its leader the factory route.

The port spawns each authored robot member as an ordinary mobj, retains its
ROBOTS.DAT record and leader/follower identity, and applies the factory route
once to the leader. Non-robot production and the production queue remain
unchanged. The shared group-ID allocator scans 240 live slots deterministically
and gives single-player CPU groups the upper half first, following
`0x77cc6..0x77d6d`. Native also prefers slots whose 200-pass reuse cooldown
has expired (`0x77880`, `0x775f5`), then falls back to any empty slot; that
preference is modeled as described below. If the engine cannot allocate a follower, already
spawned members remain and the engine's completed production is not retried;
native carry propagation beyond the caller remains unverified. Inspect with
`r2 -q -e bin.cache=true -c 'pd 70 @ 0x50665' -c 'pd 45 @ 0x77cc6' -c q data/Z/ZED.EXE`;
run `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_production` for authored
members, group identity and save/load allocation checks.

**Confirmed reuse preference detail:** `0x77888` writes 200 to the indexed
byte in the table at `0x11d567`; `0x77608..0x77617` decrements its 240
nonzero entries. The allocator's first scan at `0x77d25` requires both an
empty 72-byte group record and a zero table byte. If that scan fails,
`0x77d4a..0x77d69` scans all 240 records for an empty one without checking
the table. This confirms a preference, not a prohibition on reuse. Group
removal at `0x777d9` clears the departing member's slot and decrements the
count at group +0x12; it loads the cooldown when the count reaches zero, or
when a departing leader has no occupied follower slot to promote at
`0x77b97`. Calls also occur during group reassignment (`0x77671`, `0x77710`),
so this is not limited to death. The update at `0x14b8d` runs before the
unit pass `0x14be5`, while level initialization `0x4f041` clears the table.
Open-rts stores the 240 timers in level data, saves and hashes them, loads
200 when its last live squad member leaves, and advances them by native-frame
steps. This approximates the native group record and reassignment paths: the
Z ticker runs after thinkers in coarser tics, so a departure during a tic can
be decremented at that tic's end instead of on the next native pass. The
engine does not represent the native exceptional failed-promotion case
independently of its live member list. `test_production` checks release,
preference, fallback, expiry, save/load and consistency. Reproduce with `r2 -q -e bin.cache=true -c
'pd 90 @ 0x777d9' -c 'pd 65 @ 0x77b97' -c 'pd 20 @ 0x775e4' -c
'pd 45 @ 0x77d25' -c 'pd 35 @ 0x14b75' -c q
data/Z/ZED.EXE`.

**Boarding distinction:** `0x7b225..0x7b232` removes a boarding non-APC
unit from its former group and allocates a new group for the converted unit;
the APC branch skips those calls. Open-rts instead transfers the existing
squad ID to its separate vehicle mobj, so that mobj reserves the ID until
it is destroyed or transfers its crew. `test_capture` checks boarding,
continued reservation beyond 200 native frames, and release on destruction.
This reservation preserves current engine identity and is not claimed to
reproduce the native non-APC allocation sequence. Inspect with `r2 -q -e
bin.cache=true -c 'pd 35 @ 0x7b1e9' -c q data/Z/ZED.EXE`.

**Countdown boundaries and command ownership:** for ZED.EXE SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x603f1` runs the group pass before iterating the 240 unit slots. In
`0x780b3`, the +0x3d decrement saturates at zero for the reachable 0..120
range; its signed-byte `jns` sequence is not general unsigned saturation for
128..255. When group +0x10 is zero or decrements to zero, the same pass
clears both +0x3d and +0x40. If group +9 bit 0x40 is set at expiration,
`0x7810e` compacts member slots and the pass clears that bit. A 30 loaded by
route setup while +0x10 is zero is therefore cleared on the next group pass,
not sustained for 30 frames. It may affect work during the current unit pass;
the exact intervening calls remain **unknown**. For example, `(countdown,
target timer) = (120, 1)` becomes `(0, 0)` on the next group pass, while
`(120, 75)` becomes `(119, 74)`; target events can refresh the latter timer.

The player dispatcher sets +0x98 bit 0x20 on the selected unit. It skips the
group command copy for command codes 8, 9, 11 and 12; for other commands it
copies the group fields when +0x5c is nonzero. Leader dispatch `0x7d053`
copies the command and operands under its own gates but does not copy +0x98
bit 0x20. Whether another path sets that bit on the leader after a follower
selection remains **unknown**. Route setup clears the bit even when unit
+0x6f bit 0x10 prevents loading +0x3d.

Additional command lifecycle check: `0x7d053` copies squad command and
operands only to a unit with leader slot `0xff`, and `0x772bf` invoked by
both the direct dispatcher and this copy does not propagate the command bit
for ordinary robot classes. Separately `0x7d0a2` clears unit +0x98 bit
0x20 before clearing the squad command byte +0x3a and unit order +0x5a.
These observations do not rule out another writer setting the leader bit;
they do show that copying an order to the leader is not itself sufficient
to establish the 120-frame countdown. A faithful implementation still needs
the selected-unit iteration, all bit writers, and target-timer lifecycle
mapped to the engine's normalized squad commands. The command-replay entry
`0x478f6..0x47937` now supplies a further distinction: nonnegative command
codes index the 72-byte group using the event byte at +2, reject an empty
group or leader slot `0xff`, and resolve group +0x13 to the leader's unit
record before setting `0x104048`. Thus that event path sets +0x98 bit 0x20
on the resolved leader at `0x47af6`, regardless of which squad member led
to the group event. Negative command codes bypass this group resolution and
have separate handling. This establishes the replay/event resolution, not
yet every local UI selection and event-generation path. A search of the
linear service disassembly finds only the direct +0x98 bit-0x20 OR at
`0x47af6`; indirect or bulk writes are not excluded. Inspect with `r2 -q -e
bin.cache=true -c 'pd 35 @ 0x47aec' -c 'pd 8 @ 0x772bf' -c 'pd 38 @
0x7d053' -c 'pd 18 @ 0x7d0a2' -c 'pd 28 @ 0x478f6' -c q data/Z/ZED.EXE`.

The preceding statement that nonzero +0x3d suppresses the walking unit's
enemy scan is too broad: `0x7ab38..0x7ab5d` checks it only in the branch
where global `0x10e91b` is zero. The other alternating branch calls `0x78fed`
without that check. Do not suppress both scans based on this countdown.
Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 35 @ 0x603cc' -c 'pd 50 @ 0x780b3' -c 'pd 25 @ 0x7c6ba' -c
'pd 45 @ 0x47aec' -c 'pd 35 @ 0x7d053' -c 'pd 35 @ 0x7ab0c' -c q
 data/Z/ZED.EXE`.

**Additional target-timer writes:** `0x58219..0x58237` and
`0x5859f..0x585bf` call `0x75ca3`, which reloads the other unit's squad
+0x10 to 75 whenever that unit has a nonzero +0x5c. If the other group's
+0x3b is `0xff`, those callers also populate +0x3b/+0x44 and +0x3e and
reload the timer. Separately, `0x58745..0x587d0` walks unit indices,
excludes same-team units and several unit types/actions, tests position
against a rectangle, and reloads +0x10 to 75 for each qualifying grouped
unit. This is an additional event source, so modeling timer refresh only on
individual target acquisition would be incomplete. The event that invokes
that rectangle traversal and its complete gates remain **unknown**.

At the robot attack transition `0x759a7..0x759da`, the attacker's current
group always receives the selected target in both +0x3b and +0x44 and a
75-frame +0x10 timer. The call to `0x75ca3` independently refreshes the
target's group when its unit has a nonzero group slot; only if that group's
+0x3b is `0xff` does this caller also install the attacker as its target.
Thus refresh is symmetric across two groups, but target replacement is not.
The route path `0x7c6c6` clears the current group's +0x3b whenever unit
+0x6f bit 0x10 is clear, before checking the player's +0x98 bit or deciding
whether to load +0x3d. This target clear must not be modeled as conditional
on a countdown being loaded. Inspect `r2 -q -e bin.cache=true -c 'pd 38 @
0x759a7' -c 'pd 16 @ 0x75ca3' -c 'pd 18 @ 0x7c6ba' -c q data/Z/ZED.EXE`.

Damage supplies another refresh source: both `0x86ca4` (ordinary unit/body
damage) and `0x86d1f` (driver damage) converge on `0x75ca3` with ESI set to
the damaged unit at `0x86d0a` and `0x86d3f`. The common refresh follows the
body-survival and protected-flag branches as well as unit-health subtraction;
do not limit it to lethal hits or infer that every refresh implies a new
target. The helper only updates grouped units (+0x5c nonzero). This is
separate from the earlier acquisition and vehicle-contact refreshes. Inspect
with `r2 -q -e bin.cache=true -c 'pd 45 @ 0x86ca4' -c 'pd 25 @ 0x86d1f'
-c 'pd 16 @ 0x75ca3' -c q data/Z/ZED.EXE`.

**Engine integration boundary:** `Z_RouteTick` runs both player route steps
and producer-inherited rally templates through the same internal `issue()`
and `G_RunTiccmd` path, while `Z_SquadOrder` also serves internal commands.
Consequently neither call by itself proves native player command bit +0x98
was set. Similarly the engine's current attack target pointer can be assigned
before native attack-transition timing and does not encode vehicle-contact
refreshes. Loading +0x3d on every route execution or refreshing +0x10 on
every nonnull pointer would therefore add unsupported speed boosts. A port
needs explicit player-command provenance and group target/response state,
including save/load and squad reuse, together with tests of player, AI,
factory rally, acquisition and damage paths. These are unresolved here.

A broad linear disassembly search found `0x47af6` as the only direct
`or byte [ebp + 0x98], 0x20` write; `0x7c059..0x7c0a9` iterates squad
members but only clears specific +0x5a orders and does not set that bit.
This search does not exclude indirect or whole-byte writes, so it is not
proof that player selection never sets a leader's bit through another path.
Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 35 @ 0x58214' -c 'pd 30 @ 0x58592' -c 'pd 65 @ 0x58745' -c
'pd 35 @ 0x7c059' -c q data/Z/ZED.EXE` and search the broad disassembly
for writes to `+ 0x98`.

**Rectangle event and command dispatch refinement:** action table `0x149038`
entries 9 and 10 both point to `0x57dd6`, which calls `0x58679` at
`0x57df1`. That routine returns if global `0x10e91b` is nonzero or source
unit +0x6f bit 2 is set; otherwise `0x7911a` collects up to 288 indices
from nine spatial bins, and the inner rectangle tested at `0x58783` is
inclusive source x−8..x+16, y−8..y+16. Qualifying opposing units outside
classes +0x79 = 1 or 2 and actions +0x35 = 0x12, 0x17 or 0x2e refresh
their own group's +0x10 before `0x60fe6` or `0x58910`. The latter changes
the unit to action 0x17 or 0x2e; the wider rectangle can issue an avoidance
order. This is the vehicle contact/knockdown path, not an ordinary enemy
acquisition timer. Its full interaction behavior remains unported; do not
invent proximity timer refresh on all units.

**Vehicle avoidance rectangle:** `0x586ac..0x5872b` expands the inner
rectangle x−8..x+16, y−8..y+16 by 10 on the left, right and top and 6 on
the bottom. If the source's sampled terrain is neither 7 nor 0x33 it expands
all four edges another 5, yielding outer bounds x−23..x+31, y−23..y+27;
on terrain 7 or 0x33 the bounds are x−18..x+26, y−18..y+22. An eligible
unit outside the inner rectangle but inside the outer one receives destination
`2 * unit_origin - outer_rectangle_centre` at `0x588aa..0x588eb`, then
`0x7ba2a` and `0x7ba9a`. The preceding same-team exclusion at
`0x5877a..0x58781` means the same-team-only path in `0x5897c..0x589c8`
is unreachable from this scan: `0x104154` retains the source unit, and
`0x58948` returns carry clear for the opposing team. This supersedes any
inference that its terrain-7 group-speed gate protects these opponents.
Complete porting remains blocked on the `0x7ba9a` movement/order gates and
the inner knockdown/get-up action lifecycle, which must interrupt and resume
existing orders correctly. In particular `0x7ba9a` returns carry if the
destination equals the current unit origin, clears +0x6f bit 2 otherwise,
rejects classes 2, 4, 5 and 6 unless action 2 is already active, and starts
action 2 for other classes. A knocked-down robot waits in action 0x17/0x2e
while a vehicle record is within strictly 24 pixels on each axis; absent
one, `0x61f43` changes it to get-up action 0x18/0x2f, and `0x61f94` advances
11 frames before calling `0x79049`. **Correction:** an earlier trace called
this an explosion list. `0x575a3` rebuilds the list at `0x18b81c` from
active unit records with class +0x79 equal to 1 and +0x6f bit 2 clear,
recording their unit pointers and top-left positions. `0x575fa` refreshes
those positions; the hold test does not compare team. `0x79049` sets robot
action 1 and conditionally re-evaluates negative command +0x5a, so it does
not simply restore the old action byte saved at +0x72. A byte-pattern search
for direct EBP-relative byte reads of +0x72 (`8a4572`, `807d72`,
`0fb64572`) found none; this does not rule out indirect or wider reads.
The exact lifecycle
of unit +0x6f bit 2 and mapping of pending native commands into engine route
state remain necessary for a faithful port. The bit is not simply a
stationary-vehicle flag: `0x57b1c..0x57b7f` sets it for class-1 vehicles
while saving a 2×2 terrain patch into body +0x1c/+0x1e and stamping terrain
0x13 there. `0x57b94` conditionally clears both low bits of +0x6f and
restores that patch when body +0x17 bit 2 is set; `0x7baaf` also clears bit
2 when starting movement. This temporary path/occupancy state is not
currently represented by a matching vehicle flag in open-rts. Calls at
`0x577de` and `0x57a47` follow collision-resolution paths that record
another unit in +0x6e and set +0x6f bit 1; `0x7b33c` invokes the same
occupancy placement on path completion if that bit is still set. While
waiting, `0x57a61` clears the relationship when the other vehicle becomes
inactive, moves more than 48 pixels away on either axis, or the +0x70
counter expires. These are connected-unit and occupancy lifecycles, not a
single motion-state predicate. Inspect with `r2 -q -e bin.cache=true -c
'pd 60 @ 0x58679' -c 'pd 75 @ 0x5883f' -c 'pd 50 @ 0x58948'
-c 'pd 35 @ 0x575a3' -c 'pd 20 @ 0x575fa' -c 'pd 45 @ 0x61f43'
-c 'pd 55 @ 0x57b1c' -c 'pd 35 @ 0x57b94'
-c 'pd 40 @ 0x57a61' -c 'pd 20 @ 0x7b31f'
-c 'pd 55 @ 0x79049' -c q data/Z/ZED.EXE`.

For a queued ordinary command, `0x4767f..0x47692` serializes the unit's
+0x5d group ID. On receipt `0x4790d..0x47937` validates group +0x12 and
resolves group +0x13 into a unit pointer, then `0x47988` calls the dispatcher
which sets that unit's +0x98 bit 0x20. Thus this path selects the current
leader by group, even if a different member supplied the queued command.
The immediate path `0x476ed..0x47720` uses the existing pointer at
0x104048 instead. In one selection path `0x69cbf` obtains the unit from
one-based selection index `0x103ce1` through `0x68498`, then puts that
pointer in 0x104048; unlike the queued path this call does not itself
normalize it to group +0x13. Selection normalization and the full set of
command paths remain **unknown**, so the preceding direct-write search
alone cannot determine every local command's recipient. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 60 @ 0x58679'
-c 'pd 45 @ 0x58745' -c 'pd 35 @ 0x7911a' -c 'px 48 @ 0x149038'
-c 'pd 40 @ 0x47674' -c 'pd 40 @ 0x478f3' -c 'pd 25 @ 0x69cbf'
-c 'pd 12 @ 0x68498' -c q data/Z/ZED.EXE`.

**Later CPU gun selection boundary:** `0x9de4a`, `0x9de9b` and `0x9def5`
choose the regular family when global `0x20a448` is nonzero or building
+6 bit 2 is initially clear; they set that bit on the regular path. Otherwise
they call `0x999e5` and require its result >=500, require fewer than two
existing territory guns for a factory or four for a fort (`0x26ae5`), and
require `0x26ab4` to accept the four-slot territory capacity before choosing
the gun family through `0x9e235`. Robot factories and forts additionally
require building +0xc >1000; tank factories do not. `0x20a448` is cleared
at `0x42051`/`0x42e9e`, set after successful `0x430b2` at
`0x420ca`/`0x42f17`, and reset after selection at `0x414e8`/`0x42b98`.
Thus it is not safe to replace the initial selector with an unconditional
periodic gun choice. The precise building update lifecycle, initial/reset
state of +6 bit 2 on ownership changes, and mapping of the placement result
to `0x20a448` remain **unknown**. Correction: subsequent mobile-product
completion now calls `next_ai_product`, which applies the represented
reserve, rating, deployed-gun and capacity checks described above. Gun
completion uses the regular selector. The native flag and placement-result
transitions are not represented, so selection timing still differs. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 90 @ 0x9de4a'
-c 'pd 35 @ 0x999e5' -c 'pd 25 @ 0x26ab4' -c 'pd 45 @ 0x420a2'
-c 'pd 35 @ 0x42eef' -c 'pd 15 @ 0x414d8' -c q data/Z/ZED.EXE`.
The robot-factory first selection at `0x410bd` and the subsequent selection
at `0x41336` both call `0x9de9b`: the first normal-list path there sets
building +6 bit 2. A scan of active 80-byte BUILD records in LEVEL01–20
finds that bit clear initially. This supports allowing a gun on a later
selection after the initial normal choice; it does not resolve the bit's
ownership-change lifecycle or the global placement flag. The scan can be
repeated by reading byte 6 of each active record whose type byte +4 is not
0xff; no runtime extraction is required by the implementation.

**APC bullet salvo:** In the coordinate-target loop `0x1eb04..0x1ebee`,
each crew member dispatches through `0x1ec13` with port index zero.
For bullet drivers `0x1ed92` reads the first facing-indexed word pair from
`0x12db1e` and subtracts (6,6); Laser additionally subtracts (7,7) at
`0x1f05d`. `0x1effd` calls tracked-target aim `0x75cc1`, and `0x1f086`
increments the spawned bullet's range byte by one (eight pixels). The
bullet record stores the firing damage on creation. The engine now launches
one ordinary saved bullet per crew member for Grunt, Sniper, Psycho and
Laser against unit targets, with that port and the driver's damage and
range. A later driver change therefore does not alter a bullet in flight.
`tests/z/test_combat.c` checks all eight facings and four drivers, actual
flight, interception, and save/load before changing driver. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 100 @ 0x1eb04'
-c 'pd 110 @ 0x1ed92' -c 'pd 75 @ 0x1effd' -c 'px 192 @ 0x12db1e'
-c q data/Z/ZED.EXE` and `make build/bin/tests/z/test_combat`.

The engine maps its current unit target to the native tracked-target input
and samples its deterministic scatter independently at launch. Native
`0x1ee09` reads the global tracked slot even in the coordinate path; its
lifecycle and cached-aim refresh are not represented. Scanner mode's
separate 12-port-attempt selection, non-unit target dispatch, native random
stream and exact unit-slot update order remain approximations or unknown.

**Bullet terrain gate:** Before checking unit bins, `0x5ac67` calls
`0x5abad` with the bullet's current pixel position. That function indexes
the 128-byte terrain table at `0x11662f` using the tile attribute masked
with `0x7f`; `0xff` marks the stopping case. For y bit 3 clear it tests
the current tile. For y bit 3 set it tests the tile below first and stops
only if both tiles are marked `0xff`. It returns carry and invokes the
`0x6b641` effect on a stop; `0x5ac67` then returns without scanning units.
The engine implements the confirmed gate for represented map tiles before
bullet-unit collision; the effect itself and native behavior beyond the map
edge remain unimplemented. `test_bullet_terrain_gate` covers both halves,
both combinations of adjacent tile attributes, the high attribute bit and
collision ordering. Reproduce with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 45 @ 0x5abad' -c 'pd 30 @ 0x5ac67'
-c 'px 128 @ 0x11662f' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_combat`.

The omitted terrain-hit effect is not an immediate damage operation:
`0x6b641` dispatches a `burst3` particle constructor via `0x6d093`.
At `0x6b667..0x6b6c7` it samples a four-way variant, randomized signed
horizontal velocities, and a vertical velocity from -4 through -11; it
sets a 200-step field and selects a callback, with a special callback when
the global sprite word is 0x76f. The constructor iterates the caller's
count, obtaining the first free 44-byte particle through `0x6e0f1`; the
pool is initialized with 2000 records at `0x6e10f`, while the active scan
count is the runtime value at `0x1d4458`. The ordinary callback `0x6d23e`
frees the record. The special callback `0x6b759` can invoke explosion
`0x8476c` for terrain types 9, 0x26, 0x27, 0x28 and 0x2a, and otherwise
tries to create a separate effect record. The circumstances that supply
sprite 0x76f elsewhere, particle motion and update timing still need tracing before
an ordinary mobj can reproduce the effect. Reproduce with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 55 @ 0x6b641' -c 'pd 50 @ 0x6d093'
-c 'pd 65 @ 0x6b7c8' -c 'pd 30 @ 0x6e0f1'
-c q data/Z/ZED.EXE`.
The bullet terrain-hit caller `0x5ac2e..0x5ac3c` supplies sprite 0xfa and
count 1, so it selects the ordinary freeing callback, not the special 0x76f
explosion path. The particle update at `0x6d43b` decrements its +0x12 word
and enters the termination branch only when the result becomes negative;
the relation of this update pass to simulation tics is still unconfirmed.
On a surviving pass `0x6dd79` adds signed byte +0x0c to vertical word
+0x04; crossing above zero clamps it and normally terminates, while +0x18
bit 0 selects a bounce. The bullet caller sets +0x18 to 4, so its particle
takes the termination branch on that crossing. Bounds can also end the
particle before its timer expires. Projection and velocity decay still
require tracing.

**Ordinary bullet tracer:** `0x5ab34..0x5ab3d` constructs palette index
`0x17 + 16 * (bullet +4 high nibble)` and calls the function pointer at
`0x104378`, whose initialized target is `0x81aba`. That VGA routine draws
four pixels at the bullet position as `(index+3, index; index, index-3)`.
The engine builds this native 2x2 indexed picture directly, using its
existing team palette translations, and draws it with the bullet mobj.
`test_units` checks the indices and palette mappings; `test_combat` checks
ordinary bullets are renderable across save/load. The separate Laser path
at `0x5ab44..0x5abac` uses sprites 1364 and 1365 with a continuous angle;
the [LEVEL20 comparison](#laser-tracer-comparison-in-level20) below
covers that path. Simulation and
render frame timing still differ from the 70 Hz native pass. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 35 @ 0x5ab04'
-c 'pxw 4 @ 0x104378' -c 'pd 28 @ 0x81aba' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_units build/bin/tests/z/test_combat`.

**Laser tracer rotation details:** The Laser firing path sets `0x148be1`
before `0x5af81`; the bullet constructor `0x5b0b1..0x5b0f5` computes an
angle from launch and aim through `0x11ad5`, scales its integer degrees by
256/360 and stores the low byte at bullet +0x18. `0x11ad5` returns north 0,
east 90, south 180 and west 270. After passing screen clipping, the display
path `0x5ab44..0x5abac` flips bullet +0x19 on each visible draw, chooses
`1364 + phase`, and passes `255 - angle`
to `0x47208` with scale word `0xe052c = 1`; `0x47232` adds 16 to that
scale. Both native pictures are 16x16 in `SPRITES.RSC`. The caller subtracts
(8,8) from the bullet position; `0x47251` then adds half the source width
to both coordinates before the rotation routine. `0x3d814` uses a 256-step
trigonometric table at `0x1422c4` for the transformation; `0x3d1b4` is an
alternate drawing-mode branch. LEVEL20 selects that second branch.
The [VESA implementation](#laser-tracer-comparison-in-level20) uses
draw-time phase independently of the simulation. Reproduce the earlier
static trace with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 35 @ 0x5ab44' -c 'pd 45 @ 0x5b0b1'
-c 'pd 45 @ 0x11ad5' -c 'pd 30 @ 0x47208' -c 'pd 100 @ 0x3d814'
-c q data/Z/ZED.EXE`; `Z_SpriteSize` confirms both source dimensions.

**Bullet launch height:** `0x5afab` saves the firing unit's +0x10 terrain
pointer before bullet allocation; `0x5afc5..0x5afd7` reads its masked
terrain byte through height table `0x11714b` and stores height plus one in
the projectile. Unit position update `0x796c7..0x796ec` computes that
pointer from the native unit origin plus (8,8), not from its muzzle.
The engine uses that shooter-relative cell for the saved bullet height.
`test_bullet_launch_height` puts the muzzle and shooter in different tiles
with both height arrangements, and exercises real bullet travel across
equal-height terrain. The native pointer's update scheduling may differ
from recomputing the cell at firing time. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 32 @ 0x5af81'
-c 'pd 16 @ 0x796c7' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_combat`.

**Bullet armour with a removed shooter:** `0x5ae44..0x5ae5a` subtracts
the armour byte and, if the signed result is nonpositive, draws a random
bit to choose zero or one damage. This branch does not check the shooter's
unit slot. The engine now retains its deterministic zero-or-one roll after
the bullet's source mobj is removed as well. Its roll is not the native RNG
stream; the separate exposed-driver check still depends on a live engine
source, while native `0x5adc1..0x5add6` reads the bullet's stored source slot
and the accuracy currently in that slot. Slot reuse and its exact lifecycle
remain unmodeled. In the unit-removal helper `0x61d0a`, the active flag at
unit +0x31 is cleared without directly clearing +2. The later four-byte write
at `0x61d6f..0x61d78` is to an independently allocated eight-byte record
returned by `0x61df8`, not to the unit slot; it cannot be used as evidence
that removal overwrites source accuracy. Other removal callbacks and the
complete reuse lifecycle still need tracing before replacing the engine's
missing-source rule.
The robot constructor `0x5109c..0x510d1` does clear all 184 bytes of a
selected slot and writes the new robot's accuracy to +2, so a reused slot
can make an already-flying native bullet use the replacement's accuracy.
`test_orphan_bullet_armour` exercises both armour outcomes
through travelling bullets after source removal. Inspect with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 25 @ 0x5adbd' -c 'pd 18 @
0x5ae29' -c 'pd 40 @ 0x61d0a' -c 'pd 25 @ 0x61df8' -c 'pd 25 @ 0x5108c'
-c q data/Z/ZED.EXE`.

**Target-notification gate, partial:** the bullet launch helper
`0x5afdc..0x5b01a` locates a unit at the aim coordinates and calls
`0x75a73` with that unit in ESI. The latter returns early for unit types
0x24 (Crane) and 0x26 (Fire Truck), as well as same-team units and units
with +0x87 bit 8. For an eligible robot that passes further group and mode
gates, `0x75b67..0x75b92` cancels its current route, writes order 0xfb and
the opponent's slot at +0x50, and sets +0x67 bit 0x80. Vehicles and fixed
guns take separate branches at `0x75be7`/`0x75bf5`. The combat path at
`0x758f9..0x75918` calls the same
routine in both directions, swapping ESI and EBP. Body and driver damage
instead call `0x75ca3`, which refreshes a group timer when the unit has a group. These gates alone
do not establish whether a Fire Truck can later acquire an attacker through
another path, or how to map the native notification to the engine's shared
retaliation and alert logic. The vehicle/gun notification routine `0x77088`
also rejects Crane at `0x7709d` and Fire Truck at `0x77113`. The vehicle
scan calls it in both directions at `0x58204`/`0x5820d` but continues to
`0x583b2` afterward, so the rejection alone does not establish that the
vehicle cannot fire at an independently scanned target. No gameplay change
follows from this partial trace. Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 35 @ 0x5afdc' -c 'pd 35 @ 0x75a73' -c 'pd 20 @ 0x758e1' -c 'pd 12 @
0x75ca3' -c 'pd 70 @ 0x77088' -c q data/Z/ZED.EXE`.

**Bullet range ordering:** On an unfinished step `0x5aa57..0x5aa9b`
compares squared displacement from the stored launch point against the
square of the range byte times eight; equality or greater exits through
`0x5a986` before `0x5ac67` scans terrain and units. An initial segment
that completes instead takes `0x5a941..0x5a985`, performing its two collision
passes without that range check. The engine now preserves this ordering;
`test_bullet_range_order` checks a target one pixel inside the range,
exactly at it, at a completed segment's endpoint, and only at the extended
second point beyond range. The separate native pre-range ambient-record
scan at `0x5aa49` is still unimplemented (see correction below). Reproduce
with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 100 @ 0x5a90d'
-c 'pd 35 @ 0x5aa57' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_combat`.

**Correction — pre-range scan addresses ambient records:** `0x5aa39..0x5aa49`
passes the bullet's previous position less (1,1) to `0x88b13`, which scans
100 records of 64 bytes at `0x191ba8`, not the map's 200 effect slots.
The same record allocator `0x889fc` is used by the house-inhabitant
constructor `0x875c7`. A candidate must be active, have the low byte at +0x27 zero,
neither +0x36 bit 0x10 nor 0x20, type +0x3d other than 6, and +0x20
neither zero nor 255; its X and Y distances must each be at most 16.
The first match sets several state bytes, frees its position, and calls
`0x8790a`; its caller invokes `0x5ac55` and frees the bullet at `0x5aa32`. The
engine does not represent these inhabitants, so applying this test to
ordinary crate or vehicle effects would be unsupported. The meanings and
full lifecycle of the ambient fields remain unknown. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 70 @ 0x88b13'
-c 'pd 25 @ 0x875c7' -c 'pd 30 @ 0x5aa39' -c q data/Z/ZED.EXE`.

**Possible ambient house inhabitants (inferred):** `0x87410` scans the 200 effect records;
`0x87591` compares each live record's first sprite against 16 entries at
`0x14c205`. The five populated entries are 2937, 2938, 2939, 2935 and
2936, the Desert, Jungle, Volcano, Arctic and City house pictures in
`objects.inc`. For a match `0x874c5..0x87585` clears the effect record's
flag 0x80, creates a linked record through `0x889e4`, then makes up to six
calls to `0x875c7`; each call selects one of four types from `0x14c1d5`.
Correction: the static bytes at `0x14c1d5` are overwritten by world setup
`0x45a62..0x45a77` from `0x14c1dd`, so the earlier interpretation of
2, 3, 5 and 11 as the fixed runtime choices was incorrect. In world order
Desert, Arctic, City, Volcanic and Jungle the rows are respectively
`{2,3,11,2}`, `{15,16,42,15}`, `{32,32,33,41}`, `{8,9,10,37}` and
`{18,19,20,52}`. Zod calls comparable hut occupants animals and has
world-dependent species in `reference/zod/src/ahutanimal.cpp` and
`ohut.cpp`; its independent implementation is not proof of native identity.
Before each allocation `0x87578` calls `0x873f0`, which writes terrain
`0x11` at the house's pixel origin and preserves attribute bit 7; loop
counts 6 through 3 always execute this path. The normal startup call is
`0x13846`, after the placed-object pass. Open-rts reproduces this terrain
stamp after all placed objects, including crates, have been loaded; it
stores the changed ground attribute for consistency and saves. The shipped
level-one houses and save/rebuild behavior are checked in
`test_terrain_speed`. `test_capture` exercises all five types, attribute
bit 7, a flag and crate sharing a house cell, suppression of crate pickup
under the later house mark, and restoration of the crate's saved flag mark.
The native effect record's separate flag 0x80 clear at `0x874cd` is not
modeled; it is distinct from the preserved terrain attribute bit.
Desert types 2, 3 and 11 have descriptors at `0x14c309` with nonzero high byte at offset 3,
which the constructor stores in the spawned 64-byte record +0x20 at
`0x876a0..0x876ac`. `0x8752e..0x8753b` sets a random 32..42 delay,
stored at record +0x27; `0x88c5c..0x88c68` decrements that word before
processing, while the bullet filter `0x88b26` rejects a nonzero low byte.
That distinction also matters for the later 160..287 delay: at exactly 256
the bullet test sees a zero low byte even though the full delay is nonzero.
Once the delay clears, these records pass both the +0x27 and +0x20 parts
of the bullet's `0x88b13` eligibility gate. This establishes one source of relevant native
dynamic effects, not their complete movement, lifetime, position update,
or gameplay semantics. Open-rts does not yet create these inhabitants, so
it cannot faithfully reproduce bullet preemption against them. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 110 @ 0x87475'
-c 'pd 25 @ 0x87591' -c 'pxh 64 @ 0x14c205' -c 'pxh 8 @ 0x14c1d5'
-c 'pd 16 @ 0x873f0' -c 'pd 55 @ 0x875c7' -c 'pd 20 @ 0x88c43' -c 'pd 45 @ 0x88b13'
-c q data/Z/ZED.EXE`.

**House-animal lifecycle trace:** `0x889fc` allocates the first free of
100 records; `0x88c43` decrements a nonzero +0x27 delay and skips the rest of
that update even when the decrement reaches zero. Processing resumes on the
next pass. `0x8924b` gates animation
and movement on the byte timer +0x2f; `0x89219` selects a direction's frame
run from the descriptor, and `0x88f1f` advances position using signed pairs
at `0x14c1a0`. At `0x88d72` the routine selects a turn and probes terrain
through table `0x1172dd`; it removes the record after ten failed attempts
(`0x88dae..0x88dbc`). A return-home path (`0x88fed..0x8908f`) uses the
saved creation coordinates and chooses the eight-way bearing; on its
arrival `0x88d1d..0x88d40` sets a 160..287 native-step delay. `0x8953e`
also searches for nearby units and affects its state. The exact fear and
avoidance thresholds, successful movement state transitions, recreation
policy after a bullet or flame burst, and representation of the shared
100-slot priority are not yet fully mapped. Zod's `OHut::Process` maintains
and periodically changes a preferred population, and `AHutAnimal::Process`
has walking, looking and return-home states, but those rules differ in shape
and timing from this native trace. Do not infer a native implementation from
the Zod timers. Reproduce with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 160 @ 0x88c43' -c 'pd 60 @ 0x88f1f'
-c 'pd 75 @ 0x88fed' -c 'pd 80 @ 0x8953e' -c 'px 32 @ 0x14c1a0'
-c q data/Z/ZED.EXE`.

The nearby-unit branch `0x8953e..0x89653` is more specific than generic
fear: for effect class +0x3d equal to 0, 1 or 2, it scans the unit list
returned by `0x7911a`. A class-1 vehicle or unit in action 0x12 whose
origin lies inclusively within `[effect.x-8,effect.x+16]` and
`[effect.y-8,effect.y+16]` sets effect +0x36 bit 0x20, resets +0x2e,
and sets +0x2f to 127. On subsequent passes `0x89280` chooses descriptor
sprite +0x18 and `0x88c76` skips the remaining effect update. The full
duration and cleanup of that state are still unknown. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 100 @ 0x8953e'
-c 'pd 24 @ 0x88c43' -c 'pd 24 @ 0x89280' -c q data/Z/ZED.EXE`.

**Issue 100 trace: ambient records, flame side effects and list gating
(2026-11-13, trace only, no gameplay change):** Evidence labels are
**confirmed** (read from ZED.EXE disassembly), **inferred** or **unknown**.
All addresses are in the SHA-256 `3635cb69...4676` image.

*Naming correction (confirmed).* The "100-record map-object table" at
`0x191ba8` is not the placed-object table. Placed `OBJECTnn.DAT` records
(including types 39..57 trees/rocks/cacti and the houses) go through
`0x18418..0x1844d` and `0x4a184` into the 40-byte effect/object slots
(`0x4a5d7`, 200 slots, descriptors at `0xe5974`), which open-rts already
models as ordinary mobjs. The 64-byte table is a separate sprite-object
pool (saved as `0x1900` bytes at `0x1c549`) allocated by `0x889fc`
(first record whose x word is `0xffff`) and filled by `0x875c7` from the
52 16-byte type descriptors at `0x14c309`. Descriptor fields: word +0 sprite
base (record +0x1c), high byte of word +2 (record +0x20, the "hit class")
and low byte (+0x21, frames per direction), words +4/+6/+8 (+0x1e/+0x18/+0x1a),
+0xa nonzero sets +0x37, +0xc low byte is the class +0x3d, +0xe is +6.
Record +0 and +2 hold x and y (word `0xffff` = free); +0x27 is a start delay,
+0x35/+0x36 flag bytes (`0x36 & 0x10` = bursting, `0x20` = frightened).
**Confirmed:** only descriptors whose +0x20 is nonzero can be hit: types
2, 3, 5, 8..11, 15..20, 32..37, 43, 44, 52 (+0x20 = 6 or 8) and 46
(+0x20 = 1); all other types of the 0..52 table have +0x20 = 0 (types 36 and 44
also have class 6 and are skipped). The house-inhabitant rows use types 2, 3,
8..11, 15, 16, 18..20, 32, 33, 37 and 52, all eligible, and 41 and 42, which are
not; **unknown:** which callers create the remaining eligible types
5, 17, 34, 35, 43 and 46 (they are among the 54 `0x875c7` call sites at
`0x87a1c..0x88788`, none of which was identified as a house).

*Scanners (confirmed).* Three scans share one body shape. For each of the
100 records in ascending order they skip a free record, a nonzero low byte
of +0x27, `+0x36 & 0x30`, class +0x3d = 6 and +0x20 = 0, then compare
|record.x - ax| and |record.y - ay| with an inclusive limit:
- `0x88b13` (bullet, called from `0x5aa49` with the bullet's previous
  position minus (1,1)): limit 16, additionally skips +0x20 = 0xff, stops at
  the first hit and returns carry set; the caller then clears the bullet
  (`0x5ac55`, `0x5aa32`). One record dies per bullet and the bullet is
  consumed before the unit and terrain scans in `0x5ac67`.
- `0x88a7f` (area): limit 24, no 0xff test, continues through all 100
  records and bursts every match. Its two callers are the flame unit pass
  (`0x86934..0x86995`, after setting `0x14c05f`; box origin = flame origin)
  and the common explosion's unit pass `0x85ce4..0x85d02` (ax = x-6,
  bx = y+10, the shell, grenade and water blast, ahead of the unit damage
  call `0x64309`), plus the animation callback `0x86963..0x86995`
  (ax-10, bx-5).
- A hit writes +0x2e = 0, +0x35 = 0, +0x36 = 0x10, +0x3a = 0, sets x to
  `0xffff`, and calls `0x8790a(ax = old x, bx = y, cx = |+0x16|, edx = +0x21)`.
  `0x8790a` plays sounds 7 and 0x73 only when `0x84660` says the point is
  within 32 pixels of the viewport, then always starts the `burst_an`
  animation (`0x6c292`), whose `an_shrap` callback `0x6c2ee` runs the
  strength-10 chained blast `0x86963` (which itself rescans these records and
  damages units through `0x64309/0x86ca4`). `0x6d093` suppresses the animation
  when `0x10f33a` is nonzero.
**Ordering (confirmed):** in both explosion and flame passes the
record scan precedes the unit-box damage call, so a record is burst before
units in the same blast are damaged. A bullet consumes the first record
before any unit hit test.

*Why not implemented.* **Unknown/not confirmed:** the lifecycle needed to
have records at all (creation timing at world start, the 32..42 and
160..287 delays, movement, return-home, recreation) is only partly traced
(see the house-animal notes above). The [chained blast probe](#ambient-burst-landing-and-chained-damage)
isolates the landing branch. Its timing relative to world updates remains
unknown. The engine has no corresponding actors. Placed objects such as
houses, rocks and trees are excluded from these scans, so applying
the 16/24-pixel tests to ordinary map
objects, crates or vehicles would invent behavior. No bullet/flame
map-object damage was added. The bullet scan at `0x5aa49` and the chained
blast remain the first pieces to port once inhabitants exist.

*Fire Truck and flame side effects (`0x86ca4`, the common damage routine).*
**Confirmed:** every damage call first sets unit +0x62 bit 4 and +0x94 = 7
(`0x86ca9`, `0x86cad`). If +0x98 & 0x14 is clear, +0x87 bit 1 is cleared
(`0x86cbd`); while flame global `0x14c05f` is set, +0x87 bit 1 is set
again (`0x86ccd`), and for type 0x26 the routine also clears +0x62 bit 4,
writes word +0x8e = 2 and skips the health subtraction (`0x86cda..0x86ce7`).
Non-truck units keep the normal health path and therefore end a flame hit with
+0x87 bit 1 set and +0x62 bit 4 set; any later ordinary damage clears
+0x87 bit 1. **Confirmed readers:** +0x62 bit 4 is tested and cleared only in
the robot animation handlers (`0x7e486`, `0x7e5c6`, `0x7e700` ... `0x7ef4b`,
`0x7d46f..0x7ddff`), i.e. a robot hit reaction; no vehicle code reads it, so
clearing it on a Fire Truck has no further observable effect. The only
reader of +0x87 bit 1 is `0x24c21`, inside the handler `0x24c14` that
dispatch table `0x149038` entries 0x3c and 0x3f point to; `0x74f79` selects
action 0x3c for type 0x26. When the bit is set that handler, once per
update, increments the body byte +0x15 of the record at unit +8 modulo 8,
builds the Fire Truck nozzle position (`0x5909b` hull offset plus `0x5915f`
nozzle offset, as for normal water), takes a target at nozzle + the pair
`0x12ddac[dir]` ({0,-10},{10,-10},{10,0},{10,10},{0,10},{-10,10},{-10,0},
{-10,-10} as word x,y), and calls the water launcher `0x59ffb` twice with
speed byte +0x76 (`0x24c6e`, `0x24c75`). Then, if byte +0x8e is negative, the
bit is cleared; otherwise +0x8e is decremented (`0x24c82..0x24c94`). A
flame hit therefore makes a Fire Truck spray two water shells per native
update for four updates in a rotating eight-way pattern (2, 1, 0, then
0xff clears; byte semantics inferred from `jns`).
**Not implemented, because unconfirmed:** the initial value of the nozzle
byte +0x15 (open-rts keeps no nozzle state and derives the bearing at shot
time), whether the handler runs on every native update for a truck that is
carrying out another order, and the damage and friendly-fire consequences
of the 8 resulting shells have not been verified on retail. The word at
+0x8e is also read by an unrelated handler (`0x244e4`, table entry 0x3d)
and by the net/snapshot code (`0x2d66e`), so it is a shared field. Applying
only the bit and counter without the spray would be unobservable in the
port, so no state was added and the existing health immunity stays the only
modeled effect. Reproduce with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 36 @ 0x86ca4' -c 'pd 70 @ 0x24c14' -c 'pd 18 @
0x74f40' -c 'pxw 32 @ 0x149120' -c 'pxh 32 @ 0x12ddac' -c q data/Z/ZED.EXE`.

*Display-list capacity gating (`0x4a677`).* **Confirmed:** frame start
(`0x14193`, `0x2647d`) resets two list pointers, `0x104010` = `0x104978` and
`0x10401c` = `0x1055fa`. The list at `0x104010` advances by 8 bytes per
entry (`0x40587`) and the one at `0x10401c` by 16 (`0x2b3f4`). In the effect
loop (`0x4a655` loads `0x104010` into EDI), an effect record is processed
only if sticky flag `0x1d3cb0` is zero, EDI < `0x1055f8` and
`0x10401c` < `0x1068ba`; otherwise `0x4a6b6` sets the flag and skips the
whole record. The capacities are therefore (0x1055f8-0x104978)/8 = 400 and
(0x1068ba-0x1055fa)/16 = 300 entries, filled by the on-screen sprite builders
(`0x2aae7..0x2b275`, `0x40539..0x405e0`) before effects are reached.
**Not implemented:** occupancy is the number of sprites the native
renderer has queued this frame, which depends on the viewport and drawing
order; open-rts builds no such lists, and the point where `0x1d3cb0` is
cleared was not found (no explicit store of 0 exists, so a bulk clear is
inferred). Inventing an occupancy would make fire lifetime depend on an
unrelated renderer number. The later [flight probe](#flame-radius-and-destination)
measures the radius, destination and movement start at `0x59894`.

Verification this pass: `git diff --check` only; no code or test changed.
Reproduce the list pass with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
-c 'pd 75 @ 0x4a64b' -c 'pd 22 @ 0x40539' -c 'p8 832 @ 0x14c309' -c q
data/Z/ZED.EXE`.

**Issue 100 follow-up (2026-11-13, still trace only):**
*Fire Truck reaction (`0x24c14`), unknowns re-examined.* **Confirmed:** the
"body +0x15" the handler rotates is not a field of the unit record. It is
byte +0x15 of the record at unit +8 (`mov edi,[ebp+8]` at `0x24c31`; the same
pointer the aim code at `0x58b7a..0x58b89` and `0x5915f` use), which the
unit initializers at `0x26531`, `0x637d3..0x639d8` and the copy loops at
`0x32d5a..0x34148` treat as a generic sprite/effect record. Of its writers
the truck-relevant ones are the aim rotation (`0x58b81..0x58b89`), the
handler's own increment and `0x7a239`, which copies the byte from the
shared terrain-side buffer at `0x7a231`. **Unknown, so action A stops:**
the initial value for a freshly created truck (no constructor writing type
0x26's +0x15 was isolated among those writers), and therefore the first
nozzle bearing of the spray. Items (2) and (3) were not pursued because this
one blocks any faithful implementation; the open-rts port keeps no nozzle
state, and inventing an initial bearing would change every spray shot.
*Ambient pool creators.* **Confirmed:** the callers of `0x875c7` at
`0x87a1c..0x88653` are blast-debris spawners, each loading the type in ECX
(0x19, 0x1a, 0x1f, 0x23 = 35, 0x24 = 36, 0x2b = 43, 0x2c = 44, 0x2e = 46,
0x2d..0x33) with a random direction byte and a per-frame callback (for
example `0x87b83`, `0x882de`, `0x8832d`). So eligible types 35, 43 and 46
(and the class-6 types 36 and 44, which scans skip) are transient explosion
debris, not things on the map. **Inferred:** types 5, 17 and 34 have no
direct creator (no ECX immediate or world-row entry selects them) and appear
unused. None of these corresponds to anything open-rts spawns as a mobj, so
no scan was applied and no code changed.

**Issue 100 Fire Truck reaction, batch two (2026-11-13, trace only, no
gameplay change):** the three unknowns of the `0x24c14` handler were traced
independently. Labels: **confirmed** (ZED.EXE disassembly), **inferred**,
**unknown**.

*(1) The nozzle byte.* **Confirmed:** `unit +8` is a 42-byte body record from
the pool at `0x186bc8` (240 records, first word `0xffff` = free; allocator
`0x5a892`, which writes only the first word, so it does not clear `+0x15`).
The pool is filled with `0xffff` words once, by `0x5a8d4`, whose only caller
is `0x4efe7`. `+0x15` of this record is the unit's weapon facing, the same byte
for every user: the aim routine `0x58b65..0x58b89` takes the wanted direction
from `0x5a648`, compares it with `[edi+0x15]` and, if different, moves one
octant (`dec`/`inc`, `and 7`) and otherwise fires (`0x58b92`); `0x580b4`
snaps it to the wanted direction; `0x5909b/0x5915f` read it for the muzzle.
So a normal Fire Truck shot only happens when the nozzle already equals the
direction the port derives at shot time (`water_direction`), and `0x24c34`
rotates the very same byte (it is the nozzle, not extra state). The writers
`0x32d9f`, `0x32ea5`, `0x335cf`, `0x33882`, `0x33f48` and `0x3414f` are whole-record
save/net-snapshot byte copies, not initialisers. Initialisers that write 0 are
the vehicle constructors `0x637b9`, `0x6380a`, `0x6385b`, `0x638ac`, `0x6392b`,
`0x6396d`, `0x639be` (types 6, 0x19, 0x1e, 0x20, 0x18, 0x22, 0x24; type 0x24
gets 2 at `0x26531`). **No constructor exists for type 0x26.** A Fire Truck is
made by a unit entering a vehicle object: `0x7b0bd` (and `0x646d2`) replace
unit `+0x30` with the object descriptor type ((`descriptor - 0xe5974`) / 25)
and, unless the type is 5, 0x15, 0x16 or 0x17 (`0x7b0dc` calls `0x63aa6`, a
new record), return keeping the driver's existing body record untouched
(`0x7b124`). **Therefore the first nozzle octant of a truck is the driver
record's last weapon facing**: unknown for a record that never aimed (stale
contents of a recycled pool slot, or `0xff` from the initial fill, which would
make the first nozzle 0 after `inc`/`and 7`, whereas a stored 0 would give 1).
**Not resolved, and where knowledge ends:** the value of `[record+0x15]` at
the moment a driver boards, i.e. what the driver-robot constructors
(`0x50ba3` -> `0x63aa6`, `0x50d20..0x50f85`, the factory spawn path) and the
freeing of body records leave there; the body-record free routine was not
found. The port also has no gradual nozzle turn for trucks (retail rotates
one octant per update toward the target before firing, `0x58b6c`), so the
byte between shots cannot be reproduced; no state was added.

*(2) Cadence.* **Confirmed:** the per-unit update at `0x604d8..0x6058d` runs
for every unit each native update and calls `[0x149038 + action*4]` with
`action = [ebp+0x35]`. Table entries 0x3c and 0x3f are both `0x24c14`
(`pxw @ 0x149120`). The stop routine `0x74eb7` (also called from the movement
completion sites `0x7c8e8`, `0x7c944`, `0x7cb16`) sets the per-type idle
action in `0x74f35..0x74f79`: 0x35, 0x36, 0x37, 0x38, 0x3a, 0x3c, ... for
types 0x18, 0x19, 0x1e, 0x20, 0x22, 0x26; nothing in the dump sets action
0x3f. So `0x24c14` is the Fire Truck's stationary action: it first runs the
common pass `0x57dd6` with action temporarily 9 (`0x24c14`, `0x24c18`),
restores 0x3c and then applies the flame check. **Confirmed consequence:**
the spray runs once per native (70 Hz) update only while the truck is in
action 0x3c. A truck that is moving or executing a service order dispatches a
different handler; the `+0x87` bit and `+0x8e` stay as set and the countdown
does not advance until the truck stops. **Inferred:** that every other truck
order leaves action 0x3c; the movement and service action numbers were not
enumerated. Countdown (confirmed): `+0x8e` = 2 at the hit; sprays happen at
2, 1, 0 and 0xff (the `jns` at `0x24c89` decrements 0 to 0xff and the next
update clears the bit), four updates, eight shells.

*(3) The launcher `0x59ffb`.* **Confirmed:** it is the SAME launcher as the
normal water cannon: the only other caller is `0x58c60`, inside the
firing routine (`0x58bc5`, type 0x26 branch, muzzle `0x5909b` plus `0x5915f`,
speed byte `+0x76`, shot counter `inc [ebp+0x1f]`). Both calls of `0x24c14`
pass the same registers (origin in ax/bx, target in cx/dx, speed in esi) around
a `pushal`/`popal`, so the two shells of one update are identical; `0x59ffb`
returns carry when the endpoints are equal or the speed is 0 (the port's
`0x59ffb rejects equal endpoints` case). It builds a straight Bresenham
record through `0x5a39e` (owner byte from `+0x62`/`+0x31`, shooter index
`0x10e980` = the current unit number set at `0x60405`), type bytes `+0x21` and
`+0x17`, then provokes a unit found at the target point (`0x5a12f`). The
normal path differs only by the line/range gate `0x764e8` and the shot counter,
which the reaction skips. The reaction target is nozzle position +
`0x12ddac[dir]` for the incremented nozzle, i.e. 10 pixels from the muzzle.
Impact and damage are the common water bullet, which the port already models
(`MT_WATER`, `A_ZWater`, `A_ZBlastImpact`, damage half the weapon value, team
filtered). **Unknown (not traced):** whether a water impact changes ground fire
or any other effect record; no reader was seen in the `0x59369` water branch
of the common explosion, but it was not searched exhaustively.

**Decision:** items (2) and (3) resolve, item (1) does not (first nozzle
octant and nozzle drift between shots), so the reaction is still not
implemented; the port's only modelled effect remains the health immunity.
Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 70 @
0x24c14' -c 'pd 40 @ 0x58b40' -c 'pd 24 @ 0x7b0a8' -c 'pd 40 @ 0x74f00' -c
'pd 30 @ 0x5a892' -c 'pxw 32 @ 0x149120' data/Z/ZED.EXE`. No code or test
changed; verification: `git diff --check`.

*Robot-side follow-up (same day).* **Confirmed:** robots (classes 2, 4, 5, 3:
types 5, 0x15, 0x16, 0x17) are built by `0x50b77..0x50ba3` -> `0x63aa6` ->
`0x63a1d` (allocates the body record, `0x5a892`) and `0x50bfb`; none of them
writes `+0x15`, so a robot's weapon byte is pool contents (0xff from the
`0x5a8d4` fill, or a stale octant). Writers of `+0x15` afterwards (masked
0..7): `0x58b81/0x58b86` aim, `0x580b4` snap, `0x58180`, `0x245d8`. The
vehicle constructors `0x637b9..0x639be` (reached from `0x6375a`, descriptor
types 0x18, 0x1a, 0x1d, 0x1f, 0x21, 0x23) write 0, and boarding through
`0x646d2 -> 0x646e4 -> 0x7b1e9` calls `0x6375a` (new record) and then sets
hull facing 6 and `[record+0x15] = 6` (`0x7b21a..0x7b221`, skipped for type
0x20). **Where it ends:** the descriptor of the Fire Truck object is index
0x25 (names in the `0xe5974` table: Light 0x1d, A.P.C. 0x1f, Jeep 0x21, Crane
0x23, Fire Truck 0x25), which `0x6375a` does not list; its default branch
`0x637a3 -> 0x637b9` would write unit type 6, contradicting type 0x26. Whether
a Fire Truck passes through `0x6375a`/`0x7b1e9` (nozzle 6) or only through
`0x7b0bd` (driver record kept, nozzle = driver's stale byte) is not settled,
and the pre-crewed map-loader path was not found. No state was added.

**CPU building attack task 6, partial trace:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
heavy-pass routine `0x9a801` checks active usable mobile tasks 1 and 3 whose
current and destination territories match. It excludes fort territories,
requires the territory owner to be team 0 and importance nonzero, and
filters the unit's class/type; runtime classes 0 and 0x10 also require a
nonzero group grenade count. It searches the 128-by-128 square centred on
the flag for any non-CPU unit, first using the 0x64309 bin scan with unit
anchors and then checking native unit top-left against the same inclusive
bounds (`0x9a8d8..0x9a962`). On a hit, `0x9a96f..0x9a996` selects the first
valid BUILD record linked to that territory, without checking its HP, calls
`0x9a9ae` and sets task 6 regardless of the command result. The latter
uses building origin plus descriptor bytes +0x32/+0x33 as a coordinate
target (repair 31,28; tank factory 32,60; robot factory 40,48; radar 23,9),
and sends command 5 with target sentinel 0x0d80. `0x99818` includes task 6
when checking destination capture. The current engine's structure attacks
require a live target mobj and aim at its centre; its attack-ground command
and task-6 completion are not modeled. Therefore neither a destroyed first
building nor the native target point can be represented faithfully yet.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 110 @
0x9a801' -c 'pd 75 @ 0x9a90f' -c 'pd 30 @ 0x9a9ae' -c 'pd 45 @ 0x99818'
-c 'px 740 @ 0xe6120' -c q data/Z/ZED.EXE`.

**Task-6 command-dispatch refinement (2026-11-13):** The attack order is a
native coordinate-target command, not a command to attack the selected BUILD
record as an object. `0x9a9ae` resolves the structure descriptor using its
BUILD type byte (`record +4`), reads the descriptor's signed/byte offsets at
+0x32/+0x33, adds them to the BUILD origin, writes selected unit `EBP` to
`0x104048`, command 5 to `0x10f210`, target sentinel `0x0d80` to
`0x103e0f`, and the resulting coordinates to `0x103e11/+0x103e13`, then
calls `0x475d5`. This uses the descriptor data directly: repair facility
(31,28), tank factory (32,60), robot factory (40,48), radar (23,9).
`0x475d5` allocates and fills the delayed command record with these operands;
the queued event later reaches the unit command dispatcher at `0x7c037`,
whose command table entry 5 is `0x7c560`. That handler copies the command's
coordinates into the unit destination, installs path state and follows the
coordinate-target branches; it is not equivalent to native `P_CanTarget` on
the BUILD object. The movement update uses the direct-target sentinel
`0x0d80` at `0x7c83e`; `0x756a1` also branches on that sentinel when evaluating
the direct-point case. Task 6 is included in the destination-capture test at
`0x99818`, so capturing its strategic destination retires it through that
existing check.

The engine still cannot execute this command faithfully. `G_GameUnitCommand`
maps `TC_ATTACK` to Z boarding, `TC_ORDER` without an object target to ordinary
movement, and `Z_Attack`/`P_Attack` require a live mobj target. No existing Z
order stores and executes a fixed attack point through facing, range, weapon
dispatch, projectile launch and impact. A task-6 record that only stores the
coordinate or moves units there would therefore be inert as an attack (or
change it into a move order); neither was added. First-building selection,
including a destroyed first BUILD record, the descriptor aim point, and
capture completion are confirmed, but full task-6 combat remains open until
the `0x7c560`/unit update firing continuation and a Z-only coordinate-attack
path can be represented together. This trace does not establish the complete
failure/completion lifecycle when the command is rejected or the destination
cannot be reached. Reproduce with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 50 @ 0x9a9ae' -c 'pd 100 @ 0x475d5'
-c 'pxw 20 @ 0x14b088' -c 'pd 150 @ 0x7c560' -c 'pd 90 @ 0x7c83e'
-c 'pd 55 @ 0x756a1' -c q data/Z/ZED.EXE`.

**Task-6 command continuation boundary (2026-11-13):** A closer trace of the
queued direct-point command confirms that it becomes a native path command,
but does not reveal the later firing call. `0x7c560` reads the two queued
coordinate words, allocates an 8-byte path record from the 0x12c0-record
queue at `0xe7adb`, writes the destination, and calls the path/collision
helpers `0x7c7cd` and `0x7c7f5`. In the unit update, `0x7c83e` distinguishes
target sentinel `0x0d80`; its direct-point branch at `0x7cb27` loads +0x52/+0x54
into the shared coordinate globals, checks bridge rectangles through
`0x29fd8`, checks map-effect occupancy through `0x4a03b`, then evaluates the
native group strength helper `0x7a776` before it can rebuild a command/path.
The point is therefore carried through movement and interaction checks as a
coordinate; that alone does not prove a shot is issued at the BUILD record.
The recovered task-6 caller `0x9a9ae` and this receiver trace still do not
expose which routine turns a reached/blocked direct point into a weapon
projectile, or whether the commander observes another task outcome beyond
destination capture. This is the concrete unresolved seam for implementation:
trace the point-mode unit firing/update continuation and its success/failure
return before adding a Z point-target API. Files likely affected after that
trace are `games/z/p_ai.c`, `games/z/p_capture.c`, `games/z/z_local.h`,
`games/z/mobj_data.h`, `game/g_cmd.c`, `game/g_save.c`, and focused Z AI/combat
tests; do not create an attack-point state until it can share the traced
native firing and completion lifecycle. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 55 @ 0x7c560' -c 'pd 45 @ 0x7c83e' -c
'pd 85 @ 0x7cb27' -c 'pd 45 @ 0x29fd8' -c 'pd 35 @ 0x4a03b' -c 'pd 35
@ 0x7a776' -c q data/Z/ZED.EXE`.

**Command 5 is the attack handler, and APC scanner/coordinate modes
(2026-11-13, issue 97; SHA-256 `3635cb69...4676`):** This corrects the two
paragraphs above, which routed command 5 to `0x7c560`. The dispatcher
`0x7c027..0x7c037` computes `jmp [|cmd|*4 + 0x14b088]`, so command N uses
table entry N (0-based): 0 `0x7c55c`, 1 `0x7c560` (move), 2 `0x7cc9d`,
3 `0x7cbdb`, 4 `0x7cd86`, **5 `0x7c817`**, 6 `0x7c55e`, 7 `0x7cdac`,
12 `0x7c506`. `0x7c560` is the ordinary move command. The unit command record
for 5 is `+0x50` target word (positive: unit index, negative: building
index via `0x74d84`, `0x0d80`: no object), `+0x52`/`+0x54` the point;
command 1 instead reads `+0x50/+0x52` as the point and `+0x54` as a mode.

*Task-6 handoff, as far as it is now traced.* `0x7c817` with `+0x50 ==
0x0d80` jumps to `0x7cb27`: it loads the point from `+0x52/+0x54` into
`0x104138/0x10413c`, runs the bridge-rectangle (`0x29fd8`), map-effect
(`0x4a03b`) and `0x193f0` checks and the group strength helper `0x7a776`
(non-zero strength rejects into the generic attack setup at `0x7c872`). Then
`0x7cb93..0x7cbb5` branches on unit class `+0x79`:
- class `0` or `0x10` (numerically the classes that need grenades in the task-6
  filter): the attack is **rewritten into command 1 to the point with mode
  `+0x54 = 2`** (`mov [+0x5a],1; jmp 0x7c560`). Mode 2 is consumed in the
  movement update at `0x7bf4e`: when the unit is within `+0x71 * 8` pixels of
  the point (`0x7bf85`, squared compare), `0x7b2a1`, `0x57ce9` (destination
  := own position + 8, group `+0x3a := 1`, `0x7cdaf` completion) and `0x79049`
  stop it and return carry. No weapon call is made there: for these robots
  task 6 is "move to weapon range of the aim point and stop"; any shot then
  has to come from the generic acquisition code, not from this command.
- every other class: `0x7c872` completes the generic attack setup (random
  jitter if within 32 pixels, `0x7ba3a`, `0x74eb7`), negates `+0x5a` and
  `0x7c962..0x7ca7c` picks a per-vehicle-type action id in EBX with the
  point copied into the unit record `+0xe/+0x10`: type 0x18 -> 0x35,
  0x19 -> 0x36, 0x1e -> 0x37, 0x20 (APC) and 0x22 -> 0x38, 0x24 -> 0x3b,
  0x26 -> 0x3c, `0x7ca42` -> 0x3a, anything else -> 9.
- completion: `0x7cdaf` calls `0x7ce8c` for command 5; for the point case
  (`0x7ceb5`) it re-checks `0x29fd8`, `0x4a03b`, `0x193f0` at `+0x52/+0x54`,
  carry meaning "still attackable". The commander task-6 retire condition
  remains the territory capture test at `0x99818`.
The per-type action bodies (0x35, 0x36, 0x37, 0x3a, 0x3b, 0x3c, 9) were not
traced, so how a non-APC vehicle turns the stored point into a shot is still
unknown; neither is the failure return into the commander (task 6 is set
"regardless of the command result" by `0x9a9ae`).

*APC action 0x38 is the scanner.* `0x1e9dc` (action 0x38) sets state 9,
calls `0x57dd6`, then `0x1ea0d` (scanner mode), restores the tracked-target
words `+0x42/+0x46` and sets state 0x38. So an APC given command 5 (explicit
unit target OR point) runs the *scanner*, never `0x1eb04`. The coordinate mode
`0x1eb04` is only reached from the unit update `0x58040` (called at `0x58090`
for type 0x20, `+0x78 == 0`), which is entered from `0x57fac` when unit flag
`+0x67 & 0x20` is set. That flag is set only at `0x7c515` (command 12,
`0x7c506`, any type except 4) and `0x580bd` (type 0x18). The engine has no
command 12 equivalent (an attack-ground order), so APC coordinate mode has no
trigger in open-rts, and nothing in the task-6 path reaches it.

*Scanner mode details verified (`0x1ea0d..0x1eb03`).* Reload `+0x78` must be 0.
`0x1f158/0x1f16f/0x1f186/0x1f19d` run four sector scans via `0x1f1b4`
(`0x78f61` acquisition, then `0x591ca`, `0x9bded`, `0x9de02` filters) with
direction offsets al = 2, 0xfe, 0, 4 relative to facing `+0x39`, storing the
chosen unit (or 0xff) in `0x12da59`, `0x12da5a`, `0x12da5b`, `0x12da5c`. If
all four are 0xff the action returns with no shot and no reload. Otherwise
the reload `(100 - [+0x75]) * 3/2` is written first (`0x1ea4a`), even if no
port later fires. The group's 21 member slots (`0x19440a` count, list at
`0x19440b`, unit records `0x171aa8 + 0xb8 * index`) are walked in order; each
member's `+0xb0` phase is incremented mod 16 (`0x1eaac`), a Pyro driver
(`+0x8b == 0xf`) with phase >= 10 skips the member, otherwise port attempts
run through `0x1ec13` with the **global** attempt counter `0x1d448f` (reset
at `0x1ea73`): each attempt increments it, a successful port (CH changed;
`0x1ec13` does `inc ch`) moves to the next member, an unsuccessful one retries
the next port, and the loop ends when the counter reaches 12 (`0x1eae2`,
`0x1eaf1`). The 12 ports are 4 groups by `port % 4` x 3 sub-ports `port / 4`:
0,4,8 use scan result `0x12da5b` (facing+0), 1,5,9 `0x12da59` (facing+2),
2,6,10 `0x12da5c` (facing+4), 3,7,11 `0x12da5a` (facing-2); a port whose scan
result is 0xff returns without incrementing CH. The port origin is the
facing-indexed table pair (`0x12dabe`, `0x12da5e`, `0x12db1e`, `0x12db7e` by
group) minus (6,6) added to `+0x2c/+0x2e`. For a Pyro the scanner branch
(`0x1f047 -> 0x1f0d1`) adds the facing pair at `0x12dbfe` (x,y: (-3,-16),
(-6,-16), (-3,-16), (-8,-16), (-3,-16), (-3,-16), (-3,-16), ...) and aims at
the tracked target (`0x75cc1`, target `+0x2c/+0x2e` plus 8 for class 2) before
calling `0x5a099`. Bullets and Tough shells use `0x5af81` and `0x59ed1`.

*Coordinate mode details verified (`0x1eb04..0x1ec12`).* Same `+0x78 == 0`
gate; global mode `0x12dd2b = 1`; the facing is derived with `0x5a648` from
the point (a small search over four candidates stores the matching sector
index in `0x12dd2a`, but the Pyro branch does not use it); every group
member advances `+0xb0` mod 16, a Pyro with phase >= 4 skips, the target
point is jittered `(rand & 15) - 8` on each axis and sent through
`0x1ec13` with port 0 (no 12-attempt cap, no per-port scan lookup). The Pyro
branch `0x1ef4a` calls `0x5a099` from the raw `+0x2c/+0x2e` (no port or
facing offset) at the jittered point; it does not `inc ch`. Reload is
written afterwards at `0x1ec00..0x1ec0f` as `100 - [object + 0x20]`, where
the object is the movement record at `+8`, not the scanner's `+0x75`.
Both modes therefore create travelling flames through `0x5a099`
(`0x1ef84` coordinate, `0x1f111` scanner), confirming that fact; the
12-port cap, per-crew phase gates (10 versus 4), distinct reloads and
distinct origins are all confirmed.

*Why nothing was implemented.* (1) Scanner target acquisition is the
sector scan `0x78f61 -> 0x7911f -> 0x79320`: nine bin lists selected by the
direction table at `0x104558`, per-octant half-plane tests dispatched through
`0x104578`, a range grid at `0x104028`, team, visibility and `0x6e583`
checks, and the follow-up `0x591ca/0x9bded/0x9de02`. Selecting which of the
four port groups owns a target, and therefore which ports fire and how many
flames each crew member makes, depends on it; the engine's single
`find_attack_target` result cannot reproduce it without inventing sector
geometry. (2) Coordinate mode is reachable only by command 12 / flag `+0x67
& 0x20`, which open-rts does not model, and is not reached by task 6.
(3) For robot classes 0 and 0x10 the retail task-6 order is a ranged move,
not a point attack; for vehicles the per-type action bodies are untraced.
The next traces that would settle this: `0x57dd6`, `0x7911f/0x79320` tables
(`px` of `0x104558`, `0x104578`, `0x1c4a34`, `0x1c2a34`), `0x591ca`, `0x9bded`,
`0x9de02`, the action bodies for ids 0x35..0x3c, the producer of command 12,
and a dynamic run of `0x9a9ae` to read the return value. Reproduce with `r2 -q
-e bin.cache=true -e bin.relocs.apply=true -c 'pxw 24 @ 0x14b088' -c 'pd
110 @ 0x7c817' -c 'pd 95 @ 0x7cb27' -c 'pd 30 @ 0x7bf4e' -c 'pd 30 @
0x57ce9' -c 'pd 12 @ 0x1e9dc' -c 'pd 75 @ 0x1ea0d' -c 'pd 70 @ 0x1eb04' -c
'pd 130 @ 0x1ec13' -c 'pd 60 @ 0x1f158' -c 'pd 50 @ 0x78f61' -c 'pd 28 @
0x1ef4a' -c 'pd 40 @ 0x1f0d1' -c 'pd 45 @ 0x58040' -c q data/Z/ZED.EXE`.
The APC scanner Pyro salvo was subsequently implemented (next paragraph); task 6 and scanner target acquisition were not.

**Follow-up: scanner Pyro salvo implemented, task 6 and sector scan still open
(2026-11-13, issue 97).** *Implemented* (`games/z/p_apc.c`, `Z_APCScannerPyro`,
`test_apc_scanner_pyro`): an APC with a Pyro driver now runs the traced
scanner salvo instead of an immediate hit. Reload: every Z_Attack that
reaches the salvo returns true, so the normal reload starts even if all
members are gated (retail writes `+0x78` at `0x1ea4a` before any port).
Phases: each member advances `+0xb0` mod 16 and a Pyro member whose new phase is
`>= 10` is skipped (previously the coordinate-mode value, `< 4`, was used). Ports:
one attempt counter for the salvo, 12 attempts, 4 groups (`port % 4`) by
3 sub-ports (`port / 4`); a port fires only if its group's scan sector
holds the target; a successful port moves to the next member, otherwise the
next port is tried. Consequently one target yields at most three flames per
salvo, whatever its group. Flame start: APC top-left + port pair - (6,6) +
Pyro facing pair `0x12dbfe` (tables copied verbatim from the exe: ports at
`0x12db1e`, `0x12dabe`, `0x12db7e`, `0x12da5e`). The flame is the ordinary
solo-Pyro projectile (`Z_FireFlameFrom`, shared with `fire_pyro_flame`),
with the Pyro driver's damage. The group test uses the sector shapes decoded
from `0x793e6..0x7948c`: direction d is a cone (0, 2, 4, 6: `|dx| <= -dy`, `dx >= |dy|`,
`|dx| <= dy`, `-dx >= |dy|`) or a quadrant (1: dx>=0,dy<0; 3: dx>=0,dy>=0; 5:
dx<0,dy>=0; 7: dx<0,dy<0), scanned at facing+0 (port group 0), +2 (1), +4 (2), +6 (3),
boundaries inclusive. Provenance (scanner versus coordinate) is not stored:
every engine APC attack is a scanner pass, and coordinate mode has no
trigger (command 12 / flag `+0x67 & 0x20`). Non-Pyro APC drivers keep the
old per-attack phase advance only. The engine keeps choosing the single target
(`find_attack_target`), so sectors only decide which ports fire.

*Sector scan (C), how far it got.* `0x78f61` rejects when `+0x67 & 0x40`, `+0xa5`
non-zero, `+0x87 & 0x10`, `+0x62 & 0x20` or the group's `+9 & 0x20`; for classes
1 and 2 the direction is `(al + facing) & 7`. `0x7911f/0x79174` gather up to 288
unit bytes from nine bin lists around the unit's bin `+0x38` using the word offsets
at `0x104558[direction]`, and `0x79320` walks them: candidates of the other team
(`+0x31 & 3`), `+0xa5 == 0`, `+0x67 & 0x40` clear, own `+0x93 < 0x10`, own `+0x67 & 4`
set, candidate action `+0x35 != 0x12`, inside the direction sector, with
squared distance in 8-pixel cells `< 0x400` indexing the table pointed to by
`0x104028` (the loaded square-root table); the lowest table value wins, equal values
go to the later candidate, then `0x6e583` may veto it. Not resolved: the bin geometry
(`0x1c2a34..0x1c8c34`, built at run time), `0x6e583`, and the post-filters `0x591ca`,
`0x9bded`, `0x9de02`. Scanner target acquisition was therefore not
implemented; its sector tests are used only for port selection above.

*Task 6 (A), what changed in the picture.* The `0x7cb85` call to the grenade sum
`0x7a776` branches to `0x7c872` (a real coordinate attack) when it is non-zero;
only with zero grenades do classes 0 and 0x10 reach the rewrite into a ranged move
(mode 2). The `0x9a801` filter demands a non-zero grenade count for exactly
those classes, so the rewrite is reachable from task 6 only if the
count drops between the selection and the delayed command. The normal
class 0/0x10 path is robot action 8 (`0x75046`, table `0x149038`), whose point branch
`0x751d0` checks `0x29fd8`, `0x4a03b`, `0x193f0` at `+0x52/+0x54`, then
`0x75297` dispatches Pyro (class 0xf) to `0x752ff`, Laser/class 0 to the grenade carrier
choice `0x7545c` and action 0x31 (`0x75432`, aimed with `0x5a648`), and class 3
(Tough) to launcher action 0x13. Those bodies (`0x7527a`, `0x752ff`, `0x7545c`, action
0x31 at `0x6360e`, action 0x13 at `0x60c2a`) are traced only to their entries. Vehicle
classes use action ids 0x35..0x3c, untraced. Since task 6 is set "regardless of the
result", adding the task without a working order would park the army, so task 6
was not added; nothing in the commander changed.
**Robot coordinate attack and CPU task 6, fully traced and implemented
(2026-11-13, issue 97, SHA-256 `3635cb69...4676`).** *Receiver.* `0x7c817` ->
`0x7cb27` stops the unit (`0x7bd72`), copies the point into `0x104138/0x10413c`,
and accepts it only if the bridge rectangle (`0x29fd8`), the terrain class
(`0x193f0`, table `0x1171d1` for robots) or a map effect (`0x4a03b`) holds it;
`0x7cb85` then sums grenades over the group (`0x7a776`, byte +0x95 of the 21
slots). Non-zero, or any class but 0/0x10, goes to `0x7c872`: a point within 32
pixels is jittered, otherwise the 1.25 x range test (`0x7c906`, `al*4 + al` against
unit +4) decides whether a path to the point is built (`0x74eb7`); `+0x5a` is
negated (-5) and action 8 returned in EBX. Zero grenades and class 0/0x10 rewrite
the order into command 1, mode +0x54 = 2, `+0x5a = 1`.

*Action 8, point branch (`0x75046` -> `0x751d0`).* Leader (+0x5c negative)
clears group +9 bit 0. A CPU unit (`+0x31 & 3 == 1`) whose point lies in a team-1
BUILD (`0x281da`, `+8 & 3`) ends at `0x75423` (stop, `+0x5a = 0`). Then
`0x29fd8`, `0x4a03b`, `0x193f0` store the class in `0x200e03`; class 0 with no
effect ends at `0x75254` (`0x46d37` speech, stops, `0x7cdaf`, `0x79049`,
`0x62e3c`). Range (`0x7527a`): `0x60bb2` squares the 16-pixel cell offsets
(`sar 4`, **8-bit** `imul al`), fails at or above 0x400 (carry -> out of range), else
returns SQROOT.BIN[sum]; the throw starts only when `4 * root < [+4]` (`jae`
rejects), `+4` being twice `(range >> 3)`. Out of range the action runs the
generic move step `0x75547` toward the destination (0x75090..0x750f4); a unit
that did not move (`+0x60`, same position) is flagged `+0x5a = 5` (`0x75189`),
and a path that ends short is not re-planned: the engine ends the order there.

*Throw.* Class 0/0x10 (`0x75297`..`0x753bb`): a leader holding grenades
(`+0x95 != 0`) enters action 0x31 itself (`0x75432`: frame 0, delay +0x3c = 3,
facing `0x5a648`). Otherwise `0x7a776` == 0 stops the order (`0x75423`);
non-zero calls the carrier choice `0x7545c`: the **first of the 21 slots**
holding grenades whose action is 7 or 1, else (carry) `0x75411` (`+0x66 = 10`,
`0x7bd72`, action 8 stays, so the leader polls again next step). A carrier
receives `+0x50/+0x52/+0x54` and `+0x42/+0x44`, runs `0x75432`, and the leader
stays in action 8. Because carrier actions leave 1/7, **every** standing holder
is picked on consecutive steps, and each re-enters the pool after its throw.
Action 0x31 (`0x6360e`): +0x3c counts 3 steps per frame; frame 3 loads
`+0x78 = 2 * (100 - [+0x75])` and throws (`0x63639`: `0x84660`, direct point
branch `0x63699`: aim = point, scatter `0x64250` with DI = `(128 - acc') / 2`,
`acc' = acc + acc/4` capped at 127 unless +0x67 bit 0x80, muzzle pair
`0x149174`, `0x5a205`; carry clear -> `dec +0x95`); frame 4 calls `0x79049`.
**No `+0x78` test exists on this path**; the cooldown only gates later
automatic fire. `0x79049` puts the unit in action 1; if `+0x5a == 0xfb` it
reaches `0x790c9`, where group +0x3b == 0xff (always, for a point order) sets
`+0x5a = 0`. So a leader that throws itself ends the order after exactly **one**
grenade; a grenade-less leader keeps issuing carriers until the group sum is zero.
Class 3 (Tough, `0x752bc`): action 0x13 (`0x60c2a`): wind-up from global
`0x103ec7`, a launcher shell via `0x60c9d` -> `0x59ed1` (same scatter, no +12 on
a point) at frame 1 when `+0x78 == 0`, reload `100 - [+0x75]`; the first cycle ends
turning `+0x5a` from 0xfb into 5, the second shell fires after the reload, then the group
scans (`0x78f61`) and, finding nothing, stops (`0x79049`): **two shells**, no
grenade needed. The commander never reads a result (`0x9a9ae` ends `clc`).

*Commander (`0x9a801`, run right after `0x9962c`).* Per task with `+0x15`, flags
8 and 0x10, type 1 or 3, current == destination (`+0xc`), territory `+0x18 & 3`
clear, owner 0 (`+8`), word +0xa non-zero; lead class 0/0x10 needs a non-zero
group grenade sum (Pyro 0xf, Tough 3 and vehicle types 0x1e, 6, 0x1a, 0x19,
0x1b, 0x18 do not). A non-CPU unit's top-left inside the flag +- 64 square
(inclusive), then the **first** BUILD record (x >= 0, type >= 0, territory
pointer +0x1e equal) **without any HP test**, so a destroyed one counts. The
aim point is origin + descriptor +0x32/+0x33 (repair 31,28; tank 32,60; robot
40,48; radar 23,9); the order is delayed like every command (`0x475d5`) and the
task becomes 6. `0x99818` handles 6 like 0/1/2/3: a captured destination retires it;
with current == destination and no other flag taker it sends the force to the
flag (task 1), which `0x9a801` reissues next pass. Terrain under all 270
shipped aim points is 31 or 32 (attackable, table value 1), also for a destroyed
BUILD, whose terrain the engine does not change.

*Implemented* (`games/z/p_point.c`, `p_capture.c` `Z_ThrowAtPoint`,
`Z_ShellAtPoint`, `p_ai.c` `building_attacks`, `tests/z/test_point.c`): the
order for Grunt, Sniper, Psycho, Laser and Tough leaders as traced above (squad
leader only, followers stay in formation; per-step polling is the engine tic),
the no-grenade rewrite with the inclusive squared stop test (`0x7bf85`), and
task 6 with its filters. State is `z.point_mode/phase/shots/throw/point`
and `zaitask_t.point`; all hashed; saved (layout **29**) and validated in
`G_SavedObjectValid` / `G_LoadExtra`. *Approximations, stated:* any other order
cancels it (`Z_SquadOrder`); a live attack target pauses it, where retail
re-acquires at the end of `0x75547`; carrier "action 1 or 7" is "standing,
no move order"; 0x4a03b (a point on a destructible map effect) is not accepted;
the 1.25 x pre-test and the 32-pixel jitter are not modeled; a Pyro leader
(`0x752ff`, flame action 0x41 or grenades by `0x11729a`) and every vehicle class
are skipped by task 6, since their orders are not implemented (see below), which
retail would send.
Reproduce: `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 150 @
0x75046' -c 'pd 150 @ 0x751d0' -c 'pd 60 @ 0x60bb2' -c 'pd 60 @ 0x7545c' -c 'pd 50
@ 0x6360e' -c 'pd 70 @ 0x60c2a' -c 'pd 70 @ 0x9a801' -c 'pd 40 @ 0x9a9ae' -c 'pd 40
@ 0x79049' -c 'px 67 @ 0x1171d1' -c q data/Z/ZED.EXE`.

**Vehicle point-attack actions 0x35..0x3c and 9, and the scanner's target
acquisition: how far the traces got (2026-11-13, issue 97, not implemented).**
*Per action id* (table `0x149038`, entry = id; `0x7c962..0x7ca7b` picks the id and
copies the point into **body** `+0xe/+0x10` with unit `+0x62 |= 8`):
- **9** (`0x57dd6`) is the generic vehicle update: `0x57a61`, `0x57d69`, `0x5842e`,
  `0x5849e`, `0x58679`, the move step through the class table `0x149164`, and the
  weapon/aim block at `0x57f8b`.
- **0x35** (`0x244af`, Mobile Missile `0x18`), **0x36** (`0x244bd`, Heavy Tank `0x19`),
  **0x37** (`0x244a1`, Light Tank `0x1e`) are three identical stubs: set action 9, call
  `0x57dd6`, restore the id. There is **no per-class firing difference** in the action
  body; the id only selects the picture set. Medium Tank (`6`), Gatling (`0x16`),
  Howitzer (`0x17`), Light Gun (`5`) and Missile Gun (`0x15`) fall through to id 9.
- **0x3a** (`0x24490`) clears `+0x98` bit 0 then runs `0x57dd6`; its setter at `0x7ca42`
  has no caller in the executable (no jump or call reaches it), so it is not used.
- **0x38** is the APC scanner (`0x1e9dc`, documented above); **0x3b** (`0x244cb`) is the
  Crane (reads `+0x83/+0x8e/+0x90`, crane work); **0x3c** (`0x24c14`, Fire Truck) runs
  `0x57dd6` then, when `+0x87` bit 1 is set, fires two water shells through `0x59ffb`
  from the nozzle (`0x5909b`, `0x5915f`) and ends the order at `0x57ce9` when the
  target's health word `+0x1a == +0x1c`. The Fire Truck belongs to the flame-reaction
  work and was not touched.
- The point is consumed at `0x58128..0x58166`: with `+0x62` bit 3 set the update calls
  `0x764e8(ax,bx = unit, cx,dx = body point)` before the target scan (`0x5819b`,
  `0x78f61`). `0x764e8`'s coordinate branch runs the reach test `0x591ca` (squared
  distance from unit +(12,8) to the point against the weapon range byte), the
  effect/bridge tests `0x4a03b`/`0x2a01c`/`0x281da`, the obstacle search `0x76af2`
  (offset table `0x14a7c8`) and, when done, clears `+0x62` bit 3, `+0x31` bit 4, calls
  `0x7cdaf` and returns carry (`0x76816..0x76847`). **Knowledge ends** at `0x7628f`: a
  line trace stepping through the facing jump table `0x14a788`; no call to the tank
  shot (`0x5a205`, `0x58cd2`, `0x58e2f`) was found below `0x764e8`. The only direct
  shots at a stored point are `0x580da..0x580ee` and `0x58e2f`, reached solely through
  `0x58040` when `+0x67 & 0x20` is set (command 12 / `0x580bd`), the same flag as the APC
  coordinate mode. Whether a vehicle given command 5 on a point fires at all, or only
  turns and approaches until the generic scan finds a target, is therefore **unknown**;
  nothing was implemented for vehicles, and the commander's task 6 skips them.
  Next trace: `0x764e8` from `0x7660b` to its returns, `0x77031`, `0x76abe`.

*Scanner target acquisition* (`0x78f61` -> `0x7911f`/`0x79174` -> `0x79320`). Resolved
now: the run-time bin lists are 256 counters at `0x1c4a34` and 32-byte lists at
`0x1c2a34`, rebuilt by `0x64138` each pass over the 240 unit slots (ascending slot
order): only units with `+0x31 & 4`, a group `+0x5d != 0xff` whose record `+9 & 0x20`
is clear, appended to bin `+0x38` unless it already holds 32. The bin is
`(x >> 7) + (y >> 7) * 16` of the top-left (`0x7a7c4`), so 16 x 16 bins of 128 pixels.
`0x104558[direction]` points to nine signed word offsets (18 bytes each, from
`0x1047ca`): direction 0 is {0,-1,1,-17,-16,-15,-32,-33,-31} and direction 1
{0,1,2,-16,-15,-14,-32,-31,-30}; each is added to the unit's bin (bounds
0..255 only), and a list is copied into the 288-byte candidate buffer only while the
running total stays <= 288. So the candidate order is bin-offset order, then native unit
slot order, which fixes the "later candidate wins ties" rule; open-rts mobjs have no
native slot order, so that tie could be reproduced only by creation order. `0x9bded`
accepts a candidate only if it has `+0x31 & 4` and its team differs; `0x591ca` is the
squared range test above. **Still unknown:** `0x6e583` (a line-of-sight check that calls
through the pointer `0x104070`, patched to `0x6e7ba`, `0x6e834` or `0x6e8ae` by the slope
setup at `0x6e74c..0x6e7af`; the variants step a Bresenham line using terrain height words
whose source was not traced) and `0x9de02` (CPU-only territory/task protection test:
`0x10e91e == 0`, task record flag 8, `0x9dc69`, territory `+0x18 & 2`, group `+0x3d`).
Without them the four-sector acquisition cannot be reproduced exactly, so
`find_attack_target` still chooses the APC scanner's single target. Next trace: the
height lookup in `0x6e7ba..0x6e8ae` and `0x9dc69`. Reproduce with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pxw 12 @ 0x149104' -c 'pd 14 @ 0x244a1' -c 'pd 95 @
0x7c962' -c 'pd 60 @ 0x58128' -c 'pd 100 @ 0x764e8' -c 'pd 60 @ 0x76774' -c 'pd 70 @
0x24c14' -c 'pd 40 @ 0x64138' -c 'pd 8 @ 0x7a7c4' -c 'px 180 @ 0x1047ca' -c 'pd 30 @
0x9bded' -c 'pd 30 @ 0x9de02' -c 'pd 40 @ 0x6e74c' -c q data/Z/ZED.EXE`.

**Local flag follower:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
the heavy-pass call `0x99651` runs `0x99abd` for active mobile tasks even
when the preceding `0x99818` returns for a missing strategic destination.
`0x99abd` then applies its own task and territory gates; it does not require
that destination except for its task-3 strength comparison. For
an unowned non-fort current territory it excludes tasks -1, 1, 4 and 5,
checks other task-1 groups, an existing member mark, territory restrictions,
and a strict 160-pixel distance (`0x99bce`). Task 3 additionally requires
its own strength to equal all strength bound to its destination. `0x99cbd`
uses `0x77f32` to select the highest occupied follower slot, falling back
to the leader if none exists. The individual follower gets a route toward
flag origin +(4,4) and unit +0x87 bit 4; the leader fallback records task 1.
When a friendly unit touches a flag, `0x79f07` clears that mark on matching
units in the territory and calls `0x99d97` to restore their formation path,
except when the touching unit is class 2. The heavy pass `0x99d4d` also
clears it and restores the path when the marked unit's territory becomes
computer-owned. `0x99d97` has additional native path-state gates.

The engine stores the follower mark on its mobj (Z save layout 26), hashes
it, and uses ordinary movement and formation destinations for the two return
paths. Existing group flag correction is suppressed while a marked follower
is away. Engine path reachability, pending-order exclusion, map ownership
and thinker iteration approximate native path-list and slot behavior; a
failed engine path does not set the mark. The engine processes a capture
before restoring its follower so its cheer action cannot clear the restored
route. A new group command or leader promotion clears the mark when this
engine cancels the follower's independent route; the examined native direct
writes do not show a mark clear on a new group command, and `0x7b581` instead
tests the mark while the follower is moving. This cleanup is an engine
lifecycle policy. For a leader fallback, `0x99d42` stores current territory
in task +4 without changing strategic destination +0xc; `0x99818` continues
to check that destination even for task 1. Actual flag capture also calls
`0x99aa7`, which changes every usable mobile task 1 whose +4 names that
territory to task 0, preserving its other fields. The engine applies that
release in the capture event. `test_flag_follower` and
`test_flag_solo_and_promotion` cover cancellation, redispatch, promotion,
distinct current/destination, save/load and real flag capture; the former
also exercises a task 8 with no strategic destination. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 95 @ 0x99abd' -c 'pd 65 @ 0x99cbd' -c 'pd 40 @ 0x99d4d' -c 'pd 45 @
0x79f07' -c q data/Z/ZED.EXE`.

**Reserve recapture mark after failed routing:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9c174..0x9c1a5` selects a recently lost territory with CPU strength and
no enemy strength. `0x9c1bd..0x9c253` selects its first eligible reserve and
prepares the flag-centre order; after calling `0x475d5`, `0x9c25c` sets
its task flag 0x02 unconditionally. Open-rts now sets RECAPTURE even when
its pathfinder cannot route to the flag. As with frontier orders, the engine
omits the native delayed order when the destination is unreachable, so its
later timing can differ. `test_unreachable_recapture` blocks the flag node,
checks the mark without a queued order, and checks that retaking clears it;
`test_recapture` covers the reachable path. Reproduce with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 90 @ 0x9c174' -c q
 data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Vehicle selection precedes routing:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98f32..0x99029` scans eligible empty objects, applies territory and radar
rules, and chooses the shortest squared distance without a route check.
`0x99074..0x9907b` records task 5 and its territory before dispatching the
boarding order through `0x475d5`. Open-rts no longer substitutes a farther
reachable vehicle for an unreachable nearer candidate. Native
`0x991e3..0x99235` includes task 5 in the three-pass idle cleanup, but the
native treatment of a failed boarding route remains unknown. As an engine
policy, an AI group that has finished its route without reaching boarding
distance releases the boarding retry, permitting that idle cleanup; the
ordinary player boarding retry remains unchanged. If the candidate remains,
the AI can select it again, so this does not establish native retry timing.
`test_unreachable_vehicle_choice` isolates the nearer vehicle with a 5x5
blocked area, confirms the farther one is reachable, executes the order and
checks that boarding retry and the idle task clear. `test_vehicles` covers
successful boarding. Inspect with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 140 @ 0x98f32' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Assault pool and blocked flag:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9a126..0x9a1c6` collects idle offensive groups after the territory's class
and ammunition gates, without a route query. `0x9a0c2..0x9a118` calculates
squared distance to the flag for sorting. The subsequent dispatch chooses
staging points separately. Open-rts no longer excludes a group just because
the flag cell itself is blocked. `test_blocked_assault_flag` verifies that
an eligible force receives the assault and starts moving to a staging point
while its target flag cell is unreachable. Exact native staging pathfinding
remains an approximation. Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 65 @ 0x9a126' -c 'pd 40 @ 0x9a0c2' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Vehicle search stops on a miss:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98ee1..0x98f29` visits eligible offensive groups and calls `0x98f32`.
When that routine finds no vehicle or fails to resolve the destination task,
`0x99083..0x99085` returns carry set and `0x98f29` exits the entire search;
a successful dispatch returns carry clear and continues to the next group.
The engine now stops the current vehicle-search pass when its first eligible
group sees no candidate. `test_vehicle_scan_stops` uses two groups and a
seed whose first outside-radar observation fails and second succeeds: it
checks that only the first random value is consumed and the second group is
not assigned, then confirms a later pass can discover the vehicle. The
engine's candidate and task-resolution approximations remain as documented
above. Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 35 @ 0x98ee1' -c 'pd 27 @ 0x9902f' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Queued idle force in the assault pool:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9a126..0x9a1c6` collects usable, mobile, idle task records and applies
territory restrictions without checking the group's delayed command queue.
Open-rts now includes idle tasks with a pending order in this pool; a
successful staging dispatch replaces the previous pending order using the
existing queue behavior. If staging cannot dispatch, the existing pending
order remains, as documented for `0x9d4f4`. `test_pending_assault_force`
checks that an idle group with a later queued command is assigned to an
assault and its command is replaced. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 65 @ 0x9a126' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Frontier countdown and delayed commands:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98e0e` first skips groups whose +0x3a byte is nonzero without changing
their frontier counter. Otherwise `0x98e17` calls `0x9823f`, which scans
active delayed-command records for the group, and a match branches to
`0x98e3c` to reset task +0x12. A clear result increments it and the second
pass attempts frontier dispatch. Open-rts resets `passes` for a pending
command after its existing movement check; the mapping from native group
+0x3a to engine movement remains an approximation. The extended
`test_unreachable_frontier` checks pending reset, moving preservation, and
the two subsequent quiet passes. Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 48 @ 0x98df5' -c 'pd 20 @ 0x9823f' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**One garrison per heavy pass:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x99149..0x99181` selects the first qualifying owned non-fort territory;
`0x9918f..0x991b4` builds and sorts an idle force pool and tests whether it
contains enough strength. On success, `0x991b8..0x991be` loads only the
first pool entry and calls `0x999c2` once. The earlier finding above that
the whole sufficient set is assigned in that pass was incorrect. Open-rts
now assigns one group per heavy pass. `test_garrison_one_per_pass` sets a
required strength larger than one group but achievable with two, checks one
assignment, then checks the next pass adds a second group. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 48 @ 0x99149'
-c 'pd 20 @ 0x999c2' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Reinforcement requires an idle pool:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x99e60` calls `0x9a126` to collect eligible idle groups and `0x99e67`
returns failure immediately when the pool is empty. Only a nonempty pool
reaches the strength test and the possible garrison borrowing at
`0x99e9b..0x99ec4`. Open-rts now observes that gate; previously a garrison
alone could reinforce an attack. `test_reinforce_requires_idle` creates an
understrength attack, no idle pool, and a garrison strong enough on its
own, and checks that the attack retreats. Other later AI passes can still
reassign the garrison. Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 45 @ 0x99e60' -c 'pd 65 @ 0x9a126' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Unsigned garrison-value selection:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x99386..0x993bf` initializes the cheapest value to `0xffffffff`, scans
eligible garrisons and uses unsigned `jb` at `0x993ae`, keeping the last
of equal values. A final value of `0xffffffff` is the no-candidate sentinel.
`0x99ea4..0x99ead` compares the candidate territory value to the attack
territory using unsigned `ja`. Open-rts now uses the same dword comparison
and sentinel. A negative signed territory value therefore ranks above a
positive value instead of being treated as cheaper. The normal AI test
`test_reinforce_negative_garrison` supplies a negative-value garrison,
positive-value attack and insufficient idle force, and checks that the
attack retreats; it fails with the previous signed comparison. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 35 @ 0x9937f'
-c 'pd 35 @ 0x99e9b' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Vehicle search with a delayed order:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98eeb..0x98f24` checks active, usable, mobile, idle tasks and the leader
class before calling the vehicle selector; it does not check the delayed
command queue. After choosing a vehicle, `0x99074..0x9907b` records task 5
and dispatches its order. Open-rts now includes an idle group with a pending
command in vehicle discovery, replacing that command through its existing
queue behavior. The extended `test_unreachable_vehicle_choice` installs a
later pending order, checks vehicle assignment and replacement, then executes
and clears the isolated boarding attempt; it fails with the old pending
filter. Native candidate visibility and failed-route behavior remain subject
to the approximations described above. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 30 @ 0x98ee1' -c 'pd 25 @ 0x9902f'
-c q data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Repair candidate with a delayed order:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9c3c8..0x9c407` collects active, usable, reserve idle vehicle tasks
whose body health is below half, without checking for a delayed command.
`0x9c272..0x9c387` chooses a nearby friendly repair facility and calls
`0x9c485`, whose `0x9c4de..0x9c4e8` dispatches the order and sets task 11.
Open-rts now includes an idle damaged reserve with a pending command and
uses the existing service dispatch to replace it. The extended
`test_repair_facility` installs a later pending order, verifies the repair
assignment and actual bay entry, and still tests save/load and capture;
the former pending filter fails this test. Existing failed-approach retry
policy and native pathfinding limitations remain as documented above.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 45 @ 0x9c39b' -c 'pd 35 @ 0x9c485' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Idle service return with a delayed order:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9c4f2..0x9c536` checks an active idle task, group bytes +0x12/+0x13,
its territory and Crane/Fire Truck class without scanning delayed commands.
`0x9c538` writes task 8 before `0x9c574` dispatches the fort return.
Open-rts no longer excludes an idle service unit solely for a pending order.
The existing return implementation replaces or clears that pending order,
retains the task's target/destination fields and, when its path check fails,
omits the native delayed command; group-byte and path-check mappings remain
approximations. The extended `test_unreachable_service_return` starts with
an old pending command and exercises both reachable and unreachable forts;
the former pending filter fails it. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 48 @ 0x9c4f2' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Reserve home order with a delayed command:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9cb5e..0x9cc5b` checks a reserve's home/current territories, unit action,
recapture flag and enemy strength; this branch does not scan the delayed
command queue. When eligible, `0x9cc68..0x9cc73` calls `0x9d42c` for the
home territory. Open-rts no longer blocks this return solely because the
reserve has a pending command; successful staging replaces that command,
while a failed staging attempt preserves it. The engine's unit-action and
pathfinding checks remain approximations of the native gates.
`test_pending_reserve_home` uses a stationary reserve outside home, an older
pending command and a quiet current territory; it verifies the new home
order and fails under the former pending filter. Inspect with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 100 @ 0x9cb5e' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Repeated reserve return and queue backlog:** `0x98098..0x980bd` removes the
first existing delayed command for a group via `0x9821d`, then allocates a
new one. `0x98117..0x98130` assigns its delay as twice `(127-intelligence)`
plus the current queue tail, and increments that tail by `(127-intelligence)`;
`0x98137..0x98157` decrements active records and executes them once negative.
The engine likewise replaces its single pending group order, but repeated
home dispatches can keep postponing a backlogged order past each heavy pass.
As an explicit engine policy, `go_home` preserves an already pending plain
move to one of the eight staging points for the current home. Other pending
orders, including another point within that territory, remain replaceable.
This uses existing saved and hashed fields; a separately issued command to an
identical staging point is indistinguishable from a return. Native action
and path gates may prevent some re-dispatches, so exact native starvation
behavior remains unknown. `test_home_order_backlog` uses low intelligence
and four real reserve orders so the last delay exceeds the next heavy pass,
then verifies that it executes; the prior implementation fails the test.
`test_pending_reserve_home` also confirms replacement of a different pending
point in the same territory. Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 40 @ 0x98098' -c 'pd 20 @ 0x98117'
-c 'pd 20 @ 0x98137' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Repair pass stops at an out-of-range vehicle:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9c39b` collects damaged idle reserve vehicles in task order and
`0x9c42c` collects friendly facilities. For each vehicle, `0x9c2d8..0x9c366`
searches for the nearest facility strictly within squared distance 0x10000;
if none is found, `0x9c373` branches to the return at `0x9c39a`, leaving later
vehicles for a future pass. Open-rts now stops this pass at the first vehicle
without a candidate. `test_repair_scan_stops` places one damaged vehicle past
256 pixels and a later vehicle beside the bay, checks neither is assigned,
then heals the first and checks that the second is serviced on the next pass.
The test fails with the previous continue behavior. Native fixed-slot ordering
and the engine's thinker-based task order remain approximations. Inspect with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 90 @ 0x9c2c4'
-c 'pd 45 @ 0x9c39b' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Crane target search stops on the first miss:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9c880` collects eligible cranes in task order. Both the ruined-building
pass (`0x9c58d`, branch `0x9c663`) and the bridge pass (`0x9c68b`, branch
`0x9c7f2`) return immediately when the current crane has no eligible target.
The bridge selector can reject a bridge already assigned to a closer crane,
while a later, still closer crane would be eligible. Open-rts now stops each
pass on that first miss. `test_bridge_scan_stops` supplies an assigned crane,
a farther first candidate and a closer second candidate; it verifies the
first miss preserves the assignment, then removes the farther candidate and
checks takeover on the next pass. The former continue behavior fails this
test. Native fixed-slot and engine thinker ordering remain approximations.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 28 @ 0x9c652' -c 'pd 30 @ 0x9c7dc' -c 'pd 38 @ 0x9c880' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Fixed gun as a defence donor:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9d330..0x9d38e` ranks active tasks in a donor territory by the value
computed for their live group members at `0x9d390..0x9d42a`, without a
leader-class or mobile test. After selection `0x9d23c..0x9d255` records a
missing home, then calls `0x9d42c`, which returns immediately for native
class 2 at `0x9d42c..0x9d430`. A fixed gun can therefore be selected as
strongest donor without receiving a move order. Open-rts now includes fixed
guns in donor ranking and rejects their staging dispatch based on the
immutable unit-type traits; the existing service and pathing restrictions
remain approximations. `test_fixed_gun_defence_donor` runs the normal AI
pass with a Gatling and infantry in a neighboring territory and a threatened
reserve: the gun's home is recorded, neither donor is moved, and the former
mobile-only donor filter fails the test. Inspect with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 95 @ 0x9d330' -c
'pd 32 @ 0x9d23c' -c 'pd 10 @ 0x9d42c' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Signed defence importance comparison:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9d1c5..0x9d225` searches other territories for reserve defence donors.
`0x9d203..0x9d209` compares the candidate and threatened territory's +9
importance bytes using signed `jg`; a candidate is rejected when its signed
importance exceeds the threatened area's. Open-rts now casts both bytes to
`int8_t` at this comparison. `test_defence_signed_importance` constructs two
nonadjacent territories with importances 1 and 128, a stronger enemy and a
reserve in each: the distant candidate is rejected and the threatened
reserve falls back. The previous unsigned comparison fails this test. These
values are a synthetic boundary case, and other native target-acquisition and
pathing differences remain as documented. Inspect with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @ 0x9d1c5' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Defence sighting capacity:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x9dc25..0x9dc63` deduplicates observed enemy unit-slot bytes and appends
new sightings to the list; `0x9d115..0x9d165` processes the stored count.
The native unit table contains 240 slots. Open-rts had an unrelated limit of
84 (`MEMBERS * 4`) in its temporary sighting list; it now uses the existing
240-task limit. This does not change the engine's approximate use of attack
targets as sightings or its thinker ordering. `test_defence_many_sightings`
creates 84 earlier distinct sightings in enemy land and a final sighting in
threatened CPU land, then checks that a reserve reacts to the last one; the
previous 84-entry bound fails the test. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 30 @ 0x9dc25' -c 'pd 25 @ 0x9d115'
-c q data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Unsigned reserve-value arithmetic:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x999e5..0x99a1f` computes the reserve percentage then uses unsigned `mul`
and `div` on the territory value dword. For example, value -354 with a 50%
reserve share yields 2147483471, not zero. `0x998f4..0x998f9` compares the
result to 500 with signed `jl`, while `0x99171..0x9917b` and
`0x9de72..0x9de77` use unsigned comparisons; `0x99958..0x9995b` tests
the sign bit of the subtraction while holding a captured territory.
Open-rts now represents the result as a uint32 dword and applies the
respective signed/unsigned tests without signed overflow. The sufficient-force
accumulator uses unsigned dword arithmetic as in `0x9a027..0x9a04a`.
`test_arithmetic` covers negative and zero-share boundaries, while
`test_negative_garrison_value` runs an actual contested territory and checks
that a mobile garrison is retained when the native result is signed-positive.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 40 @ 0x999e5' -c 'pd 18 @ 0x998ed' -c 'pd 18 @ 0x99167'
-c 'pd 18 @ 0x99952' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Destroyed building territory value:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x987ee..0x9882c` walks the 35 BUILD records, skips an invalid type byte
at +4, resolves the building's territory, and adds an estimate of its rating
at +0x0c. The loop has no building-health test. The engine retains a
building mobj in its wreck state and now includes its rating in AI territory
value until the mobj is removed; empty-object eligibility remains unchanged.
`test_destroyed_building_value` compares the same territory before and after
actual factory destruction and checks that its rating remains; the previous
live-only filter fails the test. Native BUILD-slot ordering and cached
territory membership may differ from the engine's thinker iteration and
recomputed position. Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 32 @ 0x987ee' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Empty-object strategic value and effect slots:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98840..0x98904` scans the 200 active effect records and accepts descriptor
IDs 5, 8, 21, 22, 23, 24, 26, 29, 31, 33, 35 and 37 before adding the
estimated `0x9890b` value to the territory. Open-rts now applies that list
and requires a represented effect slot when scoring an empty vehicle. This
matters for the documented engine policy that leaves a boardable but unslotted
hull if the effect pool is full: that hull no longer creates an effect score.
The existing shared `Z_Enterable` gate remains an approximation for unusual
native records whose descriptor and weapon/unit type disagree. The engine
uses the unit origin for territory lookup; the native path uses the effect
position, so membership can differ at territory boundaries.
`test_empty_object_value_slots` checks the same boardable hull slotted,
unslotted, with an unlisted descriptor and restored; the prior unconditional
boardability score fails. Pool-full ejection itself remains covered by the
combat tests. Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
-c 'pd 70 @ 0x98840' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Empty-object health in strategic value:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98a7a..0x98a95` takes the active effect record's byte +0x0f, multiplies
it by 25 and the authored weight, and adds it to the `0x9890b` value.
Open-rts now reads its saved `z.object_hp` field directly instead of
reconstructing that byte from unit HP and maximum HP. This also handles
our documented ejection policy where a hull with 1–24 HP has object_hp 1
but retains its unit HP. `test_ejected_object_health_value` performs an
actual low-HP APC ejection, checks AI territory scoring against the stored
byte while varying hull HP, then changes the byte and checks the score;
the former reconstruction fails the test. The ejection policy itself is
an engine/Zod choice, not a claim about native voluntary ejection. Inspect
with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 20 @ 0x98a7a'
-c q data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Damaged empty-body strategic value:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x61b89..0x61b92` transfers the damaged body's speed +7 and fire byte
+0x20 into the empty effect at +0x10 and +0x18. The evaluator reads those
effect bytes at `0x989a9` and `0x989d7`. Open-rts now values its saved and
hashed body speed and fire bytes when body tracking is active; map-loaded
objects without tracked damage retain their weapon defaults. The extended
`test_ejected_object_health_value` checks an actually damaged APC after the
Zod voluntary-ejection path and verifies the normal territory score; it
also kills a damaged Light Gun's driver through the native-modeled hit path
and checks its fire contribution and save/load. Voluntary APC ejection is
Zod policy, not an assertion of native conversion. Reproduce with
`r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 20 @ 0x61b89'
-c 'pd 55 @ 0x9899c' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

**Damaged accuracy in strategic strength:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x983e0..0x9842a` weights the current unit bytes +0 and +2; the latter is
accuracy, reduced at body-damage thresholds by `0x86df0..0x86df7`. The
separate +0x3e input is read at `0x98475..0x9848c` and is not the same
mutable byte. Open-rts now uses its already saved/hashed `body_accuracy`
for the +2 contribution when body tracking is active, retaining the robot
record for the separate +0x3e input. `test_damaged_accuracy_value` damages
a driven Medium Tank across a real threshold, then changes only its tracked
accuracy at fixed HP and checks both `Z_AIUnitValue` and the AI territory's
strength; the old static-accuracy valuation fails. Other native experience,
crew-stat and weapon mutations remain approximations as described above.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 32 @ 0x983e0' -c 'pd 14 @ 0x98475' -c 'pd 8 @ 0x86df0' -c q
data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Driven unit health in strategic strength:** In the same executable,
`0x9845e..0x9846f` weights the current unit byte +0x3a; the driver-hit
path subtracts damage from this byte at `0x86d39`. Open-rts now uses the
saved first crew member's HP minus accumulated driver damage for driven
vehicles, scaled to the robot record's health using the configured robot
maximum, as it already does for infantry. This scaling is an engine
approximation; an unrepresented crew uses the configured full health, as
the existing driver-hit path does. `test_driver_health_value` boards a
wounded robot and applies a driver hit without damaging the Jeep body.
Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c
'pd 12 @ 0x9845e' -c 'pd 12 @ 0x86d30' -c q data/Z/ZED.EXE` and run
`make build/bin/tests/z/test_commander`.

**Unit zero-health boundary (superseded below by the implemented representation):** In the same ZED.EXE,
`0x86ca4..0x86d15` subtracts the damage from the driven body's 16-bit
HP at +8 when present, after the unit +0x98 mask 0x14 protection check;
a nonnegative body result returns without subtracting
driver HP. For a robot with no body, or after body HP becomes negative, it
subtracts from the unit's byte +0x3a. The bullet caller `0x5af53..0x5af58`
and the explosion caller `0x85e9f..0x85ea4` branch past death when the
result's sign flag is clear, including exactly zero. This is distinct from
the already modeled driver-only `0x86d1f` boundary. Open-rts's shared
`P_DamageMobj` and many live-unit checks treat zero as dead; neither changing
only the impact call nor forcing one HP would represent native zero across
subsequent hits, repair, selection, AI, save and hash. The byte/word
subtraction also wraps before the sign test. A complete representation and
its downstream conversions remain to be designed; no blanket +1 HP change
is justified by this trace. In particular the shared damage function also
serves the forced elimination of a defeated team's units in `p_fort.c`,
which currently passes exactly their HP; rescuing every such zero result
would leave those units alive. Crew transfer and service repair also need
the distinction between native zero and the engine's positive live HP.
Inspect with `r2 -q -e bin.cache=true -e
bin.relocs.apply=true -c 'pd 45 @ 0x86ca4' -c 'pd 20 @ 0x5af4d'
-c 'pd 15 @ 0x85e9f' -c q data/Z/ZED.EXE`.

**Unit zero-health boundary implemented (issue #96, item 1):** The exact
native branch, re-inspected in ZED.EXE SHA-256 `3635cb69...4676`: `0x86ca4`
runs `sub word [edi + 8], ax` at `0x86cfa` on the driven body, and `jns
0x86d16` at `0x86cfe` leaves through `mov eax, 1; add eax, eax` (SF clear) for
any result of zero or more; only a negative body clears unit +0x3a (`0x86d00`)
and does `sub byte [ebp + 0x3a], dh` (`0x86d04`), whose flags `pushfd` at
`0x86d07` carries to the callers. The bullet pass at `0x5af53` (`jns` at
`0x5af58`) and the explosion unit pass at `0x85e9f` (`jns` at `0x85ea4`)
branch past the death code on a clear sign flag. A zero result therefore
survives and the next positive hit makes it negative. Open-rts keeps the
shared liveness rule `hp > 0` and adds the explicit state `z.zero_hp`
(`games/z/p_damage.c`): native zero is stored as engine hp 1 plus the flag,
set only when a bullet (`bullet_hit`) or explosion unit pass (`blast_units`,
via `Z_NativeDamage`) lands exactly on zero. Every other hp is stored
unchanged, so no other unit's threshold moves, and because the stored engine
hp is 1 any later damage drives it to zero or below and kills it, exactly as
native zero minus a hit is negative. `Z_NativeHp()` (engine hp minus the
flag) is the retail value and is used by the panel health bar, AI unit value,
repair-bay stock and ticks, and the boarded-driver value; `Z_SetNativeHp()`
stores a retail value (repair clears the flag). The shared pieces are two
weak hooks consulted by `P_DamageMobj` and the save loader
(`G_DamageSurvives`, asked only when a hit lands on exactly zero, and
`G_SavedObjectValid`); other games keep the defaults (die at zero, accept all
objects) and are unchanged. Forced elimination (`p_fort.c`) still kills with
`P_DamageMobj(mo, NULL, mo->hp)`, which kills a flagged unit too. A zero-health
robot that boards keeps its marker in `zcrew_t.zero` (crew hp stays the engine
value, so the earlier rule that crew hp 0 is dead is untouched) and is
restored on ejection; the existing refusal to eject a driver worn to zero by
bullets (`crew_hurt >= health`) is retained, except that an unhurt crew at
native zero may leave. Save layout is now 28; saves with a malformed marker
(flag with hp other than 1, a non-unit, or a crew marker without hp 1) are
rejected. Not modelled and not verified: the byte/word wrap before the sign
test (a 16-bit subtraction cannot wrap for shipped HP, but the byte +0x3a
subtraction of a damage byte larger than the unit byte can), the `0x86cbb`
protection mask 0x14 and `0x14c05f` ground-fire exemptions in this branch,
and the zero rule for other damage producers (Pyro flame, ground fire,
grenades, `0x86d1f` driver damage, run-over and box blasts), which keep the
engine rule until their callers are traced. Buildings are untouched.
Tests: `tests/z/test_damage.c` (exact zero, negative result, next hit,
non-bullet damage, a real bullet and shell, selection and a move order,
save/load and hash, malformed markers, crew boarding and ejection, team
elimination, repair from zero in a bay). Reproduce with `r2 -q -e
scr.color=0 -e bin.cache=true -e bin.relocs.apply=true -c 'pd 45 @ 0x86ca4'
-c 'pd 12 @ 0x5af4d' -c 'pd 14 @ 0x85e9f' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_damage && build/bin/tests/z/test_damage`.

**Issue #96 items 2-4 not implemented (state of evidence):** Vehicle knockdown:
entry is traced (`0x58679`/`0x58910` set action 0x17 or 0x2e under the
inclusive rectangle and class/action filters above) and the hold/get-up lifecycle
is traced in part (`0x61f43` to 0x18/0x2f, `0x61f94` eleven frames then
`0x79049`), but `0x79049` re-evaluates a negative command +0x5a rather than
restoring the saved +0x72, and the order interrupted at entry, the `0x7ba9a`
movement gates and which commands survive are not traced, so continuation is
unconfirmed; skipped. Moving-target lead: the `0x7628f..0x763ec` / `0x640ff`
chain and the 0x14a788 direction table are described above, but the
movement-pattern record layout behind target +0x20 / +0xa6 and its cycle
heads (`0x117e5c`, `0x65087`), and the native bullet slot order (200 records,
first free slot at `0x5b021`, visited in slot order by `0x5a8e6`) versus open-rts
thinker order are not reproduced; skipped until the pattern records are
decoded. Laser tracer: no image, frame or direction table for the Laser bullet
was traced in this pass; skipped.

**Complete caller table of the damage routine `0x86ca4` (issue #96, batch two):**
In ZED.EXE SHA-256 `3635cb69...4676` an r2 `aaa` + `axt 0x86ca4` lists seven
call sites, and an independent raw scan of every executable page for `e8`/`e9`
rel32 targets, absolute dwords and short or near jumps to `0x86ca4`, `0x86ca9`,
`0x86cbd`, `0x86ce9`, `0x86d04`, `0x86d07` and `0x86d16` finds the same seven
and no other entry (the only entries are the internal branches inside the
routine itself). Every site tests only the sign flag that `0x86d07` `pushfd`
and `0x86d0f` `popfd` carry back (SF clear for any result of zero or more),
so none kills at exactly zero:

| Call | In | Retail path | After the call | Local path |
|---|---|---|---|---|
| `0x5af53` | bullet pass `0x5acca` | bullet unit hit | `jns 0x5af58`; negative: class +0x79 not 0/3/0xf/0x10 calls `0x85f5e`, then `0x60fe6` | `bullet_hit` via `Z_NativeDamage` (batch one) |
| `0x85dfa` | explosion unit pass `0x85b2f` (+0x79 = 1, class-1 vehicles) | shell, grenade, water and grenade-box blast unit pass | `jns 0x85d1f`; negative: `0x85f5e` + `0x60fe6` | `blast_units`, `A_ZBoxBlast` |
| `0x85e9f` | same pass, other classes (robots, guns) | same | `jns 0x85d1f`; negative: `0x860fd` (class 2: `0x85f5e` with `0x1d4482`) + `0x60fe6` | `blast_units` (batch one), `A_ZBoxBlast` (damage 127, team filter `0xff`, converted here) |
| `0x86a3e` | flame/shrapnel pass `0x86995`, class-1 vehicles | ground fire (`0x868ef` from the fire effect wrap `0x4aa53`, `0x14c05e`/`0x14c05f` set, same team skipped); also the chained `burst_an` blast `0x86963` (strength 10, flags clear) | `jns 0x869ae`; negative: `0x86a75`, `0x60fe6` | `damage_ground_fire` via `Z_NativeDamage` (converted here) |
| `0x86c71` | same pass, other classes | same | `jns 0x869ae`; negative: `0x60fe6` (flame) or `0x860fd` | `damage_ground_fire` (converted here) |
| `0x60fcb` | loop at `0x60fa3` over the unit list `0x1bfbd9` skipping the caller's team | unknown | `jns 0x60fb0`; negative and +0x31 bit 4: `0x60fe6` | none: no static reference |
| `0x61009` | loop `0x60ff0` over the same list, damage byte DH = `0x50` from `0x5a865` (box x-6..x+38, y+10..y+36 via `0x64309`) | unknown | `jns 0x60ff7`; negative and +0x31 bit 4: `0x61dab` | none: no static reference |

`0x60fa3` has no caller, jump or immediate reference in the executable, and
`0x5a865` (the only caller of `0x60ff0`, so of `0x61009`) has none either:
no `e8`/`e9`/short/near-conditional rel displacement, no dword in any page
(code, tables or relocated immediates searched with r2 `/x` on the relocated
image) names them. They are not reachable by any static route and are treated as
dead code; a runtime breakpoint would be needed to rule out a computed jump.
The pyro "flame" is the same ground-fire path: the projectile only spawns the
fire effect, and the unit damage is the `0x868ef` call at each animation wrap.
`0x86d1f` (driver damage, one caller `0x5ae08` in the bullet pass) is a
separate routine already modeled with the same sign rule (`test_combat`).
Not callers of `0x86ca4`, and therefore not covered by the zero rule: robot
contact with a vehicle (`0x58745`: +0x3a above 10 loses 10 and is knocked
down, otherwise `0x60fe6` kills without `0x86ca4`, i.e. the run-over path),
the Crane, repair, and the fort or building guns (they fire the ordinary bullet
and shell paths above). No caller kills at zero, so no kill-at-zero test exists.
Local changes: `damage_ground_fire` and `A_ZBoxBlast` in `games/z/p_capture.c`
now call `Z_NativeDamage` (a one-line change each; building damage, the
fort-elimination kill, the APC hitscan fallback and non-unit targets keep
`P_DamageMobj`). Tests `test_ground_fire` and `test_box_blast` in
`tests/z/test_damage.c` cover robot and class-1 vehicle: exact zero survives,
the next pass kills, one over kills, one under keeps one health. Both fail
without the change. Not modelled: the `burst_an` chained blast (`0x86963`,
callers `0x6c327`, `0x6c5c2`, `0x6c82b`), because open-rts has no map-object
records. Reproduce with `r2 -q -e scr.color=0 -e bin.cache=true -e
bin.relocs.apply=true -c aaa -c 'axt 0x86ca4' data/Z/ZED.EXE` and
`pd` at each call site.

**Byte wrap in `0x86ca4` (issue #96, batch two):** `sub byte [ebp + 0x3a], dh`
(`0x86d04`) sets SF from bit 7 of the 8-bit result, and `sub word [edi + 8], ax`
(`0x86cfa`) from bit 15 of the body word. A byte-health unit h (0..255) hit by
damage d wraps to a nonnegative result only when `(h - d) mod 256 < 128` while
`h - d < 0`, that is d >= h + 129; a vehicle whose body went negative first
stores 0 at `0x86d00`, so it needs d >= 129. The word cannot wrap (it would need
a difference beyond 32768). With the retail data the wrap is unreachable: the
largest weapon damage in ROBOTS.DAT (+0x20 of the 71 weapon records at file
offset 22000) is 120, ground fire uses the weapon byte (20), the grenade box is
127, every named robot health byte (+0x20 of the 44-byte records) is one of 30,
40, 50, 60, 80, 100, and every damage byte reaching `0x86ca4` is a single weapon
or box value (never a sum or a crew multiple; the local APC crew multiplication
applies to the engine's hitscan fallback, not to a native damage byte).
Consequently `h - d` stays within -127..100 and the sign is the plain sign.
No code change; `test_byte_wrap_unreachable` re-derives the maxima from
`units.inc` (120 and 100) and checks the sign equivalence for every h up to
100 and d up to 127 and that the spent-body byte path cannot survive.

**Knockdown and get-up, continuation trace (issue #96, batch two):** *Entry,
confirmed.* `0x58745` (via `0x58679` from the action 9/10 handler `0x57dd6`)
visits opposing units that are not class 1 or 2 and not already in action
0x12/0x17/0x2e inside the vehicle rectangle (`0x58783`); it sets that unit's
group +0x10 timer to 75, then for +0x3a above 10 calls `0x58910`, otherwise
kills it through `0x60fe6` (with `0x10f334` set) and, when +0x67 bit 4 is set,
stores a position record through `0x4a0b5` (purpose not traced). `0x58910` subtracts 10 from +0x3a (a negative result is
clamped to 10, which cannot happen after the above-10 gate), copies the current
action +0x35 to +0x72, sets action 0x17 or 0x2e (0x2e when `(facing+2)&7` has
bit 2, i.e. facings 2..5 after the +2 rotation), frame +0x32 = 0, facing +0x39 =
0, +0x73 = 0xe0. It does not write +0x5a, +0x14 or any path or group field.
*Hold and get-up, confirmed.* `0x61f43` holds while any class-1 record in
`0x18b81c` is strictly within 24 pixels on both axes, else switches to 0x18 or
0x2f and clears +0x73; `0x61f94` advances +0x32 once per update (when
`0x10e91b` is clear) and at 11 calls `0x79049`. *Why +0x72 is not restored:* a
scan of every executable page for byte or word reads of displacement 0x72
(all `8a`/`0f b6`/ALU modrm forms with mod 01) finds exactly one use of unit
+0x72, the write at `0x58921`, and a read at `0x2d644` inside the network
snapshot packer, which copies every fourth byte of the unit record; the
saved action is only snapshot payload and nothing resumes it. For a robot
(class not 1 or 2) `0x79049` always sets action 1, frame 1, +0x3d = 8,
a random facing step `0x70d37 & 3` and a random timer (`0x70e0e`), then
looks at the command byte +0x5a: nonnegative returns (the robot is simply idle),
negative continues. For -5 it jumps straight to `0x790c9`; for any other
negative value it requires a path pointer +0x14 and `0x7bd1f` (re-issues
`0x7ba9a` toward the next path node, or +0x0c with +0x31 bit 0x20) and
`0x7bde1` (the node is consumed only when the unit stands on its exact top-left)
before reaching `0x790c9`. There it reads group +0x3b (0xff: clears +0x5a and
returns), calls the target search `0x78f61` (candidate scan via `0x7911f` and
table `0x104558`, `0x79320`), and either starts an attack through `0x7585a`,
or negates +0x5a back to positive. Movement gates in `0x7ba9a`: returns carry
when the destination equals the unit's top-left; clears +0x6f bit 2; rejects
classes 2, 4, 5 and 6 unless action 2 is current; otherwise sets action 2.
*Verdict:* the order is KEPT through a knockdown (no field of it is written at
entry), and after the 11-frame get-up a robot with an in-progress command
(+0x5a negative) resumes its path or re-queues the command; one with a
nonnegative +0x5a idles. *Where the trace ends:* the continuation after
`0x790c9` depends on `0x78f61`/`0x79320`/`0x7911f` target scanning and the native path
node and command-sign model (+0x5a magnitude table `0x14b088`, `0x7c027`),
which open-rts represents with different route state; the sign lifecycle of
+0x5a for each command type, the construction of +0x14 nodes, and `0x7bde1`'s
tail are not traced to their end, and the run-over decision (kill at +0x3a <= 10)
and vehicle avoidance rectangle are not represented locally either.
Entry plus continuation are therefore not both fully traced and nothing was
implemented. The trace that would settle it: follow `0x790c9..0x7910a` and
`0x78f61` with a robot whose +0x5a is each of 1 (move), 5 (attack point) and -5,
and decode `0x7bde1`'s tail (`0x7be16..0x7be6d`). Reproduce with `r2 -q -e
bin.cache=true -e bin.relocs.apply=true -c 'pd 20 @ 0x58910' -c 'pd 45 @
0x61f43' -c 'pd 60 @ 0x79049' -c 'pd 45 @ 0x7bd1f' -c 'pd 30 @ 0x7bde1' -c 'pd 55
@ 0x7ba9a' -c 'pd 30 @ 0x2d630' -c q data/Z/ZED.EXE`.

**Knockdown, get-up and run-over implemented (issue #96, batch six):**
Re-traced in `ZED.EXE` SHA-256 `3635cb69...4676` and implemented in
`games/z/p_knock.c` (`tests/z/test_knockdown.c`).
*Who runs the contact pass.* Action table `0x149038` entries 9 and 10 are
`0x57dd6`; the per-type vehicle actions 0x35, 0x36, 0x37, 0x38 (APC,
`0x1e9e7`), 0x3a, 0x3b (Crane), 0x3c (Fire Truck, `0x24c18`) and
`0x245c9` all call it (r2 `axt 0x57dd6`), and `0x74f2f..0x74f83` puts every
class-1 vehicle in one of these when it moves. `0x57dd6` calls `0x58679` at
`0x57df1` before its moving/standing test (`0x57e45`), so a standing vehicle
knocks robots down too. Guns are not sources: their actions 0x32..0x34
(`0x26e7c`, `0x26e90`, `0x26ebb`, set by `0x63afb..0x63b1f` with class 2)
run `0x78198` instead. `0x58679` returns when `0x10e91b` is set (every other
native update) or when the source's +0x6f has mask 2 (the collision wait of
`0x57b1c`, which also stamps a 2x2 terrain patch); open-rts has no such
wait, so the mask is always clear here.
*Candidates.* `0x7911a` copies the bins of `0x1047b8` {0, -1, 1, -17, -16,
-15, 15, 16, 17} around the source's bin +0x38, as filled by `0x64138`
(active, grouped, at most 32 a bin, ascending slot order). The filter at
`0x5875c..0x58781` skips class 1 and 2, actions 0x12, 0x17 and 0x2e, and the
source's team (`+0x31 & 3`); the inclusive rectangle is
x-8..x+16, y-8..y+16 of the source's top-left (`0x586ac..0x586b8`,
`0x58783..0x587b9`, `jl`/`jg`). In open-rts the sources are live manned
class-1 units (team below neutral), the victims grouped robots.
*Decision.* `0x587d5..0x587db`: `cmp byte [+0x3a], 10; jle` (signed), so a
robot with more than 10 health calls `0x58910`; one with 10 or less (native
zero included) is killed by `0x60fe6` (`0x61560`) with `0x10f334` set, with
no call to `0x86ca4` and no zero-health survival. Open-rts kills it with
`P_DamageMobj(robot, vehicle, hp)`. `0x58910` subtracts 10 (the negative clamp
to 10 at `0x5891a` is unreachable after the gate), saves +0x35 in +0x72
(never read back, see above), picks 0x17 or 0x2e by `(facing + 2) & 4`
(0x2e for facings 2..5), and zeroes frame +0x32 and facing +0x39; +0x73 =
0xe0. No order, path or target field is written. Health is set directly, so
the `0x86d55` speed/fire thresholds are not applied (they live in `0x86ca4`).
*Hold and get-up.* `0x61f43` (actions 0x17 and 0x2e) runs on every native
update: it holds while any record of `0x18b81c` (`0x575a3`: active class-1
units without +0x6f mask 2, positions refreshed by `0x575fa`; no team test)
has |dx| < 24 and |dy| < 24 against the robot's top-left, else sets 0x18 or
0x2f and clears +0x73. `0x61f94` (0x18, 0x2f) increments +0x32 only when
`0x10e91b` is clear and calls `0x79049` at 11. The pictures are table
`0x14b10c` entries 0x17 = 315, 0x18 = 319, 0x2e = 316, 0x2f = 365, all with
stride 0, so the rise shows 319..329 or 365..375, one frame every second
update (frame 0 first, frame 11 never drawn). The engine state and frame
carry the native action and frame (`S_*_KNOCK` frames 0/1, `S_*_RISE` frames
0..10 and 11..21, tics -1, state group 3 so the engine neither walks nor
fires), so no unit field was added; the save layout is 30 because the state
table was renumbered.
*Continuation, `0x79049..0x7910d`.* For class 0/3/0xf/0x10 it sets action 1,
frame word 1, +0x3d = 8, a random +0x3c and +0x7a; first, a squad leader
(+0x5c = 0xff, `0x79056..0x7905c`) gets group +0x3b = 0xff. Command +0x5a
nonnegative: idle. Negative and not -5: with a path +0x14, `0x7bd1f`
re-issues `0x7ba9a` toward the next node (top-left = node - (8,8)) and
returns when that starts a move (carry clear); otherwise `0x7bde1` consumes
a node reached exactly and, when one remains (al = 1), `0x7bd1f` runs again
before falling into `0x790c9`. -5 (coordinate attack) goes straight to
`0x790c9`: group +0x3b = 0xff clears +0x5a and returns; else `0x78f61` with
AL = 0 (the facing, which the knockdown set to 0) scans, `2 * rank <= unit
+4` and `0x9bded` gate it, and `0x7585a` attacks, or +0x5a is negated back
to positive. Open-rts: the robot stands (`S_*_STND`); a move order in
progress is kept by the engine and walked on (the path re-issue case); a
leader's coordinate attack (`point_mode` attack, native -5) ends at once
(`Z_PointGetUp`), since its own `0x7905c` has just cleared the group target;
a robot interrupted mid-throw loses the throw (`point_throw` cleared). While
knocked down a robot does not run the coordinate-attack tick, board a
vehicle, start the flag cheer (`0x62e70` only queues it in +0x85/+0x86) or
take a detour.
*Not modelled, unknown:* the group target timer refresh (`0x587c5..0x587d0`:
victim group +0x10 = 75, group records at `0x1943f8`) and every group +0x3b
consumer, because open-rts keeps no group target; therefore the `0x790c9`
target scan for a follower with a negative command, and a -5 command on a
robot that is not its group's leader (it reads the stale `0x103f84` group
when +0x5c is 0), are not reproduced, and such a robot keeps its engine
target instead. The +0x5a sign of attack and service commands, and the
`0x7bde1` cases where the robot stands exactly on a path node, have no
engine route equivalent. The run-over death differs from the ordinary one
(`0x617f8..0x6180d` and `0x61d3d..0x61d44` branch on `0x10f334`, to
`0x61c84` and past `0x61df8`), and with victim +0x67 bit 4 `0x4a0b5` stores
a 6-byte record (x, negated for lying picture 0x2e; y; +0x62 & 3) in the
50-entry list at `0x189508`, drawn by `0x4a0ce`, presumably the remains;
neither visual is traced, so the ordinary death plays. The outer avoidance
rectangle (`0x5883f..0x588ff`) stays unported. Whether an emptied vehicle is
still an active class-1 record is not settled; here it is neutral and does
nothing. The thinker order stands in for slot order. As in `0x64138` and
`0x575a3`, the bins and the vehicle list are rebuilt once per native update
before the units run; the rectangle and hold tests read current positions. Reproduce with
`r2 -q -e scr.color=0 -e bin.cache=true -e bin.relocs.apply=true -c 'pd 75 @
0x58679' -c 'pd 70 @ 0x587fd' -c 'pd 30 @ 0x58910' -c 'pd 60 @ 0x61f43' -c
'pd 90 @ 0x79049' -c 'pd 50 @ 0x7bd1f' -c 'pd 40 @ 0x7bde1' -c 'pd 45 @
0x575a3' -c 'pd 45 @ 0x64138' -c 'pxw 0x120 @ 0x149038' -c 'pxw 16 @
0x14b168' -c 'pxw 16 @ 0x14b1c4' data/Z/ZED.EXE` and
`make build/bin/tests/z/test_knockdown && build/bin/tests/z/test_knockdown`.

**APC driver range in strategic strength:** For ZED.EXE SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x638ac..0x638c3` copies the driver's fire byte to the APC body +0x20,
using 80 when it is zero; `0x63900..0x63917` puts the driver's range/8 in
body +5 and unit +0x71, and its doubled byte (with wrap) in unit +4.
`0x98438` weights unit +4, and `0x9853d` weights body +0x20. Open-rts
now uses the driver's weapon range in APC value and initializes the saved
body fire byte from the driver, including when another driver boards a
previously damaged APC. Damage still scales the saved body byte at the
existing native thresholds. In the shipped APC weights the human range
weight is 10 and body fire weight is zero, so the range change affects
strategic strength while the fire-byte correction preserves the native
state for other consumers. `test_apc_driver_value` exercises boarding,
Sniper/Laser/Grunt range scoring, damage, ejection and replacement by a
Psycho. Robot identity is held constant in the controlled score comparison.
Native experience and other unmodeled mutable driver stats remain outside
this change. Inspect with `r2 -q -e bin.cache=true -e bin.relocs.apply=true
-c 'pd 40 @ 0x638ac' -c 'pd 20 @ 0x98430' -c 'pd 10 @ 0x98535'
-c q data/Z/ZED.EXE` and `make build/bin/tests/z/test_commander`.

**Damaged body speed in strategic strength:** In `ZED.EXE` SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`,
`0x98507..0x98518` weights the current driven-body byte +7, while
`0x86dc7..0x86dce` reduces that byte at body-damage thresholds. Open-rts now
uses its already saved/hashed `body_speed` for that contribution when body
tracking is active. The extended `test_damaged_accuracy_value` crosses an
actual Medium Tank damage threshold, then restores only its speed byte at
fixed HP and accuracy and verifies both unit value and territory strength;
the old static weapon-speed calculation fails the test.

**Correction — damaged fire rate is another weighted field:** The earlier
claim that changing `body_fire` leaves AI value unchanged overlooked the
separate `0x9853d` read of driven-body +0x20. That byte starts from weapon
+0x22 (`0x50c39..0x50c43`) and is reduced by `0x86dd1..0x86dda` at damage
thresholds, except for the traced Jeep/Gatling cases. The engine's existing
`body_fire` is this byte (100 minus the authored wait), so it now supplies
weighted index 4 when body tracking is active. The previous weighted index 3
remains the distinct body +6 read at `0x98526`; `0x86df0..0x86e01` modifies
unit +2 and +6 after EBP has been restored to the unit, and does not establish
a body +6 mutation. The Medium Tank's MULT.DAT index-4 weight is 2. The test
restores its body fire byte from weapon +0x22 at fixed HP, accuracy and speed,
and independently verifies unit value and territory strength; the earlier
static fire-rate value fails this test. Inspect with `r2 -q -e bin.cache=true
-e bin.relocs.apply=true -c 'pd 26 @ 0x98504' -c 'pd 38 @ 0x86dbe'
-c 'pd 12 @ 0x50c39' -c q data/Z/ZED.EXE` and
`make build/bin/tests/z/test_commander`.

## Target scan: sight pointer, terrain ray and veto traced (2026-11-13, fid3/z-scan)

*Pointer `0x104070`.* Nine references in the code object; all stores are immediate:
`0x6e74c` installs `0x6e7ba`, `0x6e780` installs `0x6e834`, `0x6e7af` installs `0x6e8ae`
(all inside the setup `0x6e64b`, run at the start of every line check). Calls through it:
`0x6e419` (path-free 2-D variant `0x6e400`), `0x6e5df` (the ray loop) and `0x2702b`
(a separate map routine whose own stores at `0x27157/0x2718b/0x271ba` install
`0x271c5/0x2723f/0x272b9`, not used by the scan). The three scan variants are one
3-D Bresenham step: `0x6e7ba` x-major, `0x6e834` y-major, `0x6e8ae` z-major.

*Terrain ray (`0x6e583` unit/unit, `0x6e491` unit/object, `0x6e509` unit/effect pool,
`0x6e45e` point/point; common body `0x6e5b7`).* Endpoint builder `0x6e928`: x and y are
`(pos + 8 + (class +0x79 == 1 ? 8 : 0)) & 0xfff0` of unit +0x2c/+0x2e (top-left pixels);
z is table `[0x149648]` (= `0x11714b`, the terrain height class, 67 bytes; the alternate
`0x11718e` is only installed around the robot grenade check at `0x75325..0x75354`)
indexed by the terrain byte `& 0x7f` of the unit's own cell pointer `+0x10`, which
`0x796c7` sets to the 128-wide plane `0x10a910` at (top-left + 8, + 8) (so z uses the +8 cell,
not the class-1 extra cell). `0x6e64b`: nonzero z is incremented, coordinates `>> 4` (cells), the
endpoints are swapped when `x1 <= x0`, step counts are |dx|, |dy|, |dz| with signs for y and z,
count = the largest (z major only when dz is strictly larger than both), error terms start at
count/2. The loop (`0x6e5de..0x6e61c`) steps first and then compares: the start cell is not tested,
the end cell is; the ray is blocked when the signed height class of the plane cell (`0x10a910`,
`& 0x7f`, through `[0x149648]`) is greater than the interpolated z. Blocking inputs are therefore
only the terrain plane (cliff classes 3..8 and 1..5, building and fort terrain ids with class 1),
there is no building list or map-cell blocked test. Count zero is clear. `0x6e491` additionally
rejects a target whose own cell class (plane `0x10a910` via `0x5fcdd`, base `0x106910` + `0x4000`)
is nonzero and uses z = 0 for the target. `0x6e620` is a debug draw gated on `0x10f356`.
Open-rts `Z_TerrainHeight` (p_detour.c) is the same table and plane.

*Scan body.* `0x79320` ranks by `table[(int8)(dx>>3)^2 + (int8)(dy>>3)^2]` (48 when the sum is
`>= 1024`), `jbe`-style acceptance (equal rank replaces), then calls `0x6e583` with al = the
scanning unit's index (`0x10e980`) and ah = the candidate; carry (blocked) skips. Four scans:
`0x1f158` (al 2 -> `0x12da59`, port group 1), `0x1f16f` (al 0xfe -> `0x12da5a`, group 3),
`0x1f186` (al 0 -> `0x12da5b`, group 0), `0x1f19d` (al 4 -> `0x12da5c`, group 2); each
runs `0x1f1b4`: `0x78f61`, then `0x591ca`, `0x9bded`, `0x9de02`, and only the single
best candidate is tested (a failing post-filter leaves that scan empty). `0x1ea0d` returns
without arming the reload when all four are empty (`0x1ea44`). Reach `0x591ca`: squared
distance of top-left positions (the +12,+8 offsets cancel through `0x76aa3`) `<=` `((body+5 + 1) * 8)^2`
for classes 1/2 (body +5 = the boarded robot's range byte, `0x63906`). `0x9bded`: candidate
`+0x31 & 4` and team differs. `0x9de02`: veto only when `0x10e91e == 0`, then a read of
`[22 * group + 0x15]` WITHOUT the table base (a retail bug: it reads low memory; the intended
row `+0x15` test is at `0x98d9f` with base `0x18d388`), task row flag `+0x10 & 8` (set only by
commander code, `0x9d5fc`, `0x9da13`, `0x9da69`, `0x99eec`, `0x9a695`), unit inside a
`0x18cadc` rectangle with `+0x18 & 2` and group `+0x3d != 0`. The low-memory byte is not
reproducible statically.

*Knockdown (item 3).* Implemented later; see "Knockdown, get-up and run-over
 implemented (issue #96, batch six)" above.

Reproduce: `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 140 @ 0x6e491' -c 'pd 40 @ 0x6e928' -c 'pd 120 @ 0x79320' -c 'pd 70 @ 0x1f158' -c 'pd 45 @ 0x591ca' -c 'pd 50 @ 0x9de02' data/Z/ZED.EXE`.

### Open-rts Pyro APC scanner acquisition (issue #97)

`p_apc.c` uses the bin offsets at `0x1047ca`, the native 32-entry bin cap
and nine-list walk (at most 288 candidates), the sector tests at
`0x793e6..0x7948c`, and the loaded `SQROOT.BIN` to select one target per
port group. Equal ranks replace earlier candidates that passed the terrain
ray. Range is checked only on the winner, with the inclusive unit reach
from `0x1f1b4` (128 pixels for a Pyro driver). The shared terrain-ray body
uses the traced unit/unit endpoints and height plane for this path.

The engine builds transient bins from live, grouped, non-neutral unit thinkers in
creation order. The save and resync archive restores that order. Native
reusable unit slots and native group/action eligibility flags lack exact
engine counterparts. The scan uses the engine's targetability and visibility
checks alongside the native team, sector, and terrain tests. The engine
keeps the tracked order target separate from the four transient port targets.
An empty scan starts neither the reload nor the crew phase cycle. Projectile
dispatch for other drivers stays on its existing path.

The `0x9de02` CPU veto remains open. Its instruction sequence reads low
memory without the group-table base. Static evidence establishes the
following task and territory tests, but does not establish the byte value
supplied by the DOS runtime or which candidates it vetoes in practice.
The implementation does not substitute the apparent intended lookup.
Recheck with the disassembly command above and
`SDL_VIDEODRIVER=dummy build/bin/tests/z/test_apc_scan`.

### Bullet allocation and update order (issue #96, 2026-12-28)

**Confirmed.** In `data/Z/ZED.EXE` (SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`),
`0x5b021` scans 200 records from `0x18e9a8` in strides of 28 bytes.
The first word equal to `0xffff` marks the first free record. Exhaustion
returns carry set. The update loop at `0x5a8ec..0x5a90a` walks the same
table in ascending order, calling `0x5a90d` once per occupied record.

**Implemented.** Each bullet thinker keeps its one-based slot. At the end
of each world tic the port builds a temporary index and visits all live
slots once per 70 Hz step. The slot is hashed. Z save layout 31 rejects
earlier layouts and duplicate, missing or out-of-range live slots before
replacing the world. A removed thinker can share its successor's slot.

**Observed locally.** After slot 1 is released and reused, simultaneous hits
consume the newer shot in slot 1 while the older shot in slot 2 remains in
flight. Moving the first shot back by 15 pixels reverses the result, because
slot 2 takes its first step before slot 1 takes a second. Save and replay
produce the same consistency value. A full table refuses shot 201.
This resolves the ordering question above. Actor and effect ordering, the
phase of shots within a world tic and live retail playback remain open.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 17 @ 0x5b021' -c 'pd 15 @ 0x5a8e6' -c q data/Z/ZED.EXE
SDL_VIDEODRIVER=dummy build/bin/tests/z/test_combat
```

### Moving-target lead records (issue #96, batch three)

**Confirmed** in `ZED.EXE` (SHA-256 `3635cb69...4676`). `0x7628f` has five callers
(`0x78325`, `0x785be`, `0x78678` in the fixed-gun paths; `0x7695b`, `0x769b7` inside
`0x764e8`). Shooter type (+0x30) 0x16 (Gatling), 0x21 and 0x22 take the speed-byte branch
`0x763ed`; every other gun takes the pattern branch `0x7628f..0x763e5`.

- Pattern records: a movement pattern is a circular singly linked list of 8-byte nodes
  `{dword pixels_this_step, dword next}`. `0x117e5c` is 13 head pointers, one per speed level
  (unit +0x88, set by `0x7bec6`, which also resets +0x20/+0xa6/+0xb2 to the head when the level
  changes). Cycles (values): 0 [1,0,0,0,0]; 1 [1,0,0,0]; 2 [1,0,0]; 3 [1,0,0,1,0]; 4 [1,0];
  5 [1,1,0]; 6 [1,1,1,1,0]; 7 [1]; 8 [2,1,1]; 9 [2,1]; 10 [2]; 11 [3,2,2]; 12 [3,2].
  `0x7bf10` consumes the node at +0x20 once per native step, advancing +0x20/+0xa6 to the next
  node. `0x65087` is not a pattern routine: it is the cooperative yield into the scheduler
  (saves registers, switches stack, code 0x14), reached when +0x20 != +0xa6.
- Lead (pattern branch): admits target action 2, 7, or 8 (non-vehicle), or a class-1 vehicle
  with body +0x17 bit 0 (set by `0x7baef`, cleared by `0x7bd72`). Action table `0x149038`:
  2 = move handler `0x7a9e4`, 7 = `0x77e15` (a standing scan state), 8 = robot order handler
  `0x75046`, 1 = idle `0x788fb`. Then `0x640ff` gate, steps = (sqrt[min(0x3ff, sum of squares
  of the signed low bytes of (source-aim)>>4)] * 16 / shot speed(+0x76, 8 if zero)) & 0x3f
  (note the `imul al`: only the low byte survives), then max(steps,1) nodes from the
  target's current +0x20 node are summed along facing +0x39 (table `0x14a788`; whole value on
  both axes for diagonals), without modifying the target's cursor.
- Lead (speed-byte branch): same gate and quotient but 8 bits (`& 0xff`), amount =
  (quotient * speed byte) >> 3 along facing (`0x14a7a8`, same direction order), speed byte =
  unit +6 >> 2 for a robot (+6 is the robot record +0x1f, copied at `0x510e0`; `0x86df0`
  scales it with +2) or body +7 >> 2 for a vehicle.
- RNG: `0x70d37` is the global 16-bit LFSR. With shooter +0x67 bit 7 clear,
  `0x640ff` forms the accuracy plus a quarter as an 8-bit sum. A negative signed
  sum returns immediately with carry clear at `0x64112`, before any draw.
  Otherwise one draw masked by 0x7f must be at most that threshold. With the
  flag set, the routine draws against bare accuracy. Any gate draw precedes
  the two draws for long-range scatter.

**Implemented.** The [LEVEL20 comparison](#fixed-gun-lead-and-recovery-in-level20)
establishes how to advance the next-node cursor even during idle updates.
Light Gun, Howitzer and Missile Gun use this cursor. Gatling uses the speed
byte. See `games/z/p_lead.c`, `lead_aim` in `games/z/p_capture.c` and
`tests/z/test_lead.c`. The current limits and the save layout are recorded
with the comparison.

**Follow-up.** The layout 31 regression above now covers first-free bullet
slot reuse and its effect on simultaneous hits. See the later
[Laser comparison](#laser-tracer-comparison-in-level20) for sprites 1364/1365.

Verification: `env SDL_VIDEODRIVER=dummy TEST_JOBS=4 TEST_BUDGET=120 make test-z` -> 30 tests,
0 failed. Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 90 @
0x7628f' -c 'pd 60 @ 0x763ed' -c 'pd 30 @ 0x640ff' -c 'pxw 52 @ 0x117e5c' -c 'pxw 400 @
0x117e90' -c 'pd 60 @ 0x7bec6' -c q data/Z/ZED.EXE`.

**Vehicle point order: traced to its end and implemented (2026-11-13, issue 97, SHA-256 `3635cb69...4676`).**
*Result: a tank given command 5 on a point never fires at it; it moves into weapon reach and stops.*
- `0x7cb27` sends every class but 0/0x10 to `0x7c872`: a point within 32 pixels is jittered
  (not modeled; such a unit is always in reach), otherwise `0x7c906` plans a path unless
  `5 * root` (8-bit, `0x60bb2`) is below unit `+4` (twice range>>3). Then action id 0x35/0x36/0x37/9.
- `+0x67` bit 0x80 (the aim-and-fire path `0x58acb..0x58b92`, which does fire at body `+0xe/+0x10`)
  is set only by object orders (`0x75b92`, `0x7723b`) and cleared for command 5 (`0x47b6e`, `0x47bf4`),
  so a point order never enters it. The `0x58040` coordinate shot needs `+0x67 & 0x20` (command 12).
- `0x58128..0x58166` (on the steps where `0x10e91b` is non-zero, it toggles per update) calls `0x764e8`
  and ignores its result; the code then runs the ordinary scan (`0x58388`, `0x78f61`).
- `0x764e8`, point branch: reach test `0x591ca` (carry = out of reach, body `+5` range byte * 8 pixels,
  squared, inclusive, from unit `+0x2c+12`, `+0x2e+8`); out of reach returns clc, nothing changes.
  In reach: `+0x31 |= 0x10`; then either end the order (`0x76698`: `+0x31` bit 4, `+0x62` bit 3 and
  `+0x5a` cleared: bridge rectangle `0x2a01c`, own-team repair facility `0x27f1b`, no valid spot
  `0x76af2`/`0x282ab`) or `0x76737`: a moving unit (`body +0x17` bit 0) is stopped (`0x7bd72`, clc).
  `0x76af2`/`0x7700b` = terrain `0x193f0` plus reach, carry = valid. `0x7628f` belongs to the
  unit-target branch only (moving-target lead), not this one. No call to `0x5a205`, `0x58cd2`,
  `0x58e2f` or any launcher exists on this path.
- Implemented (`p_point.c`): Light, Medium, Heavy tank and Mobile Missile (`0x9a801` types 0x1e, 6, 0x19,
  0x18), `point_mode` 3: accept on attackable terrain (`0x1171d1`, vehicles use it), plan a path
  unless deep inside reach, stop and end as soon as `Z_PointReach` holds, end if the path ends short.
  Task 6 still skips tanks: with the grenade filter relaxed, a CPU Heavy Tank task reached the queue
  and `Z_PointAttackOrder` returned true, yet after the same `tactics` pass the task was back to -1 and
  `point_mode` 0 (cause not found: something else cancels the order in that pass); not committed. Approximations: the order record
  is retired at the stop (retail leaves `+0x62` bit 3 set, no consumer found); a live attack target
  pauses it; the every-second-step polling and `0x58483` turret timer are not modeled. Save layout unchanged (29).
- Tests: `test_vehicle_reach`, `test_vehicle_order`, `test_vehicle_save`, `task_six` with tanks.
- Fire Truck (0x26), Crane, APC/Jeep (0x38) unchanged.
- **Task 6 with tanks (resolved).** The earlier "cancelled within the same tactics pass" was a fixture
  artefact, not an engine or retail cause: a vehicle without a driver has Z_AIUnitValue 0, so
  `observations` gives the task strength 0, drops MOBILE (`task->flags`), and the task is reset to -1.
  A crewed tank (driver, crew record, `z.robot`) keeps its task. `building_attacks` now admits the
  `0x9a801` vehicle leaders (types 0x1e, 6, 0x19, 0x18, via `Z_PointVehicle`) without a grenade
  sum, as retail does (only classes 0/0x10 need one); their command 5 is the vehicle branch above.
  Test: `task_six_tank` in `tests/z/test_point.c`. Pyro (class 0xf) and type 0x1a/0x1b leaders stay
  excluded (no port order for them).
- **Pattern lead follow-up.** The [LEVEL20 dispatch trace](#fixed-gun-lead-and-recovery-in-level20)
  below resolves the idle cursor phase. The port now advances that cursor for targeting
  independently of the shared route interpolation.

**Earlier Pyro command 5 trace.** `0x7c872` always plans a path for class 0xf
(`0x756a1` clc). Action 8: after the range gate (`4*root < +4`) `0x752ff` runs the line trace `0x6e45e`
(from +8,+8 to point +8, flame terrain heights `0x11714b`, or `0x11718e` over a BUILD); blocked means keep
moving (`0x75090`); clear and point terrain (table `0x117214`, with grenades `0x11729a`) not 2 starts
flame action 0x41 (`0x76098`), whose frame-2 shot `0x60ed5` calls `0x76c3e` (valid spot, jitter table
`0x14a930`), scatters with `0x64250` (divisor 2 like grenades) and calls the flame creator `0x5a099`;
the order ends at the cycle end when `0x76c3e` reports no valid spot.
See [Pyro point orders in LEVEL20](#pyro-point-orders-in-level20) for the
completed terrain walk, fire search and task 6 tests.

**Map objects `0x4a03b` and the 1.25 pre-test.** The 1.25 pre-test (`0x7c906`) is now ported for vehicles
only. `0x4a03b` (200 records at `0x1c04d0`, 40 bytes, flag `+0x12 & 0x10`, box test) is not ported: the
port has no equivalent destructible-object list; unit `+0xad` records its hit for commands 2/5 (`0x47b72`).

### Pyro APC ground fire and scanner separation (issue #97)

**Confirmed by static inspection.** ZED.EXE SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Command 12 sets unit +0x67 bit 5 at `0x7c515`. At `0x7cdcb..0x7cdd5`
the dispatcher retires command byte +0x5a while leaving that bit set.
A replacement order clears the bit at `0x47bf4`. With bit 7 clear and
reload +0x78 zero, `0x58040..0x580a8` passes the point at +0x50/+0x52
to `0x1eb04` for an APC (type 0x20). The ordinary scanner and the CPU's
task 6 are separate paths.

The loop at `0x1eb86` advances each crew member's +0xb0 modulo 16. For
class 15 it skips phases 4 through 15. Each accepted member consumes two
`0x70d37` draws, applies signed offsets from -8 through 7 to the original
point and restores both coordinates after its shot. `0x1ef4a..0x1ef84`
launches from the APC's unadjusted +0x2c/+0x2e. `0x1ec07` writes 100
minus body +0x20 as reload even when every phase skipped. This differs
from the scanner's twelve port attempts, phase cutoff of ten, port origins
and unit-based reload.

**Implemented.** Z maps the shared `TC_ATTACK_GROUND` command to this
Pyro APC path. The current point mode and coordinates, crew phases,
reload, projectiles and random state use the existing save and consistency
fields. A damaged APC with body fire 76 reloads in 24 native steps.
The focused fixture issues the command without a target, verifies fourteen
shots from fifteen members, follows a flame to impact, replays a save and
checks the effect of Stop. No retail mouse gesture is inferred. Other driver
types and a live retail session comparison remain open.

Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 7 @
0x7c506' -c 'pd 17 @ 0x7cdaf' -c 'pd 33 @ 0x58040' -c 'pd 79 @ 0x1eb04'
-c 'pd 14 @ 0x1ef4a' -c q data/Z/ZED.EXE` and
`SDL_VIDEODRIVER=dummy build/bin/tests/z/test_apc_scan`.

#### Pyro phase boundary comparison in ESIL

ZED.EXE SHA-256 `3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
With APC driver type 15, radare2 6.2.4 executed the seven instructions
from each crew increment through the conditional jump. The crew phase
is incremented before comparison. The following values are decimal.

| Entry | Input phases | Stored phases | Next instruction |
| --- | --- | --- | --- |
| Scanner `0x1eaac` | 8, 9, 15, 0 | 9, 10, 0, 1 | fire, skip, fire, fire |
| Ground `0x1eb94` | 2, 3, 15, 0 | 3, 4, 0, 1 | fire, skip, fire, fire |

The scanner continued at `0x1eacd` or skipped to `0x1eaef`. Ground fire
continued at `0x1ebb5` or skipped to `0x1ebf8`. The separate reload block
at `0x1ec07` wrote 24 for a body fire byte of 76. These blocks access
register-relative fields and immediate constants. The loader's warnings
about unsupported LE type 48 relocations do not affect those operands.

```sh
for entry in 0x1eaac 0x1eb94; do
  for phase in 0 2 3 8 9 15; do
    r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
      -c "aei; aeim 0x7000000 0x10000; aer esp=0x700f000; aer ebp=0x7001000; aer eax=0x7002000; wv1 15 @ 0x700108b; wv1 $phase @ 0x70020b0; aer eip=$entry; aes 7; aer eip; p8 1 @ 0x70020b0; wv4 0x7003000 @ 0x7001008; wv1 76 @ 0x7003020; aer eip=0x1ec07; aes 4; p8 1 @ 0x7001078" \
      -c q data/Z/ZED.EXE
  done
done
```

The port's `test_point` also splits the map with an impassable column
ten tiles beyond the BUILD aim. The squad retires the order out of
range with both grenades intact and no damage. This checks local path
failure. The ESIL fixture isolates the firing gates and reload, leaving
retail navigation and whole-session outcomes unverified.

#### Command 5 throw range comparison in ESIL

For a Grunt at (400,400) with range field +4 set to 30, the original
`0x7527a` call through `0x60bb2` and the jump at `0x75291` agree with
`test_range_rule` on all six probes. An instrumented read of the installed
`WARDATA.PAC` member `SQROOT.BIN` gave 7, 8, 7 and 9 at indices 49, 64,
50 and 72. The fixture supplies those four bytes at a scratch table
address. Each row uses ECX and EDX as the point coordinates.

| Aim | Index | Four times the root | Next EIP |
| --- | ---: | ---: | --- |
| (273,400) | 49 | 28 | `0x75297` throw branch |
| (272,400) | 64 | 32 | `0x75090` approach |
| (512,400) | 49 | 28 | `0x75297` throw branch |
| (513,400) | 64 | 32 | `0x75090` approach |
| (320,320) | 50 | 28 | `0x75297` throw branch |
| (304,304) | 72 | 36 | `0x75090` approach |

```sh
steps=$(printf 'aes; %.0s' $(seq 1 26))
for xy in '273 400' '272 400' '512 400' '513 400' '320 320' '304 304'; do
  r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
    -c "aei; aeim 0x7000000 0x10000; aer esp=0x700f000; aer ebp=0x7001000; wv2 400 @ 0x700102c; wv2 400 @ 0x700102e; wv1 30 @ 0x7001004; wv4 0x7003000 @ 0x104028; wv1 7 @ 0x7003031; wv1 8 @ 0x7003040; wv1 7 @ 0x7003032; wv1 9 @ 0x7003048; aer ecx=${xy% *}; aer edx=${xy#* }; aer eip=0x7527a; $steps aer eip; aer eax" \
    -c q data/Z/ZED.EXE
done
```

#### LEVEL20 debugger comparison of command 5 and APC gates

On 2026-12-28 DOSBox-X 2026.10.01 loaded the same ZED.EXE from a
disposable copy of the supplied game. The checks below enter the actual
routines with controlled inputs at the first LEVEL20 AI update. They
exercise the loaded tables, stack and allocator. The debugger supplies
the order and registers, so they do not measure autonomous task choice,
elapsed wall time, or a full mission.

Launch from a scratch directory with the copy mounted as C. Keep debugger
dumps in that directory. All debugger numbers below are hexadecimal.

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy dosbox-x -defaultconf -nogui \
  -nolog -fastlaunch -break-start -set 'sdl output=surface' \
  -set 'sbtype=sbpro2' -set 'irq=5' -set 'dma=1' \
  -set 'cpu core=normal' -set 'cpu cycles=fixed 50000' \
  -c "MOUNT C $PWD/zdos" -c 'C:' -c 'ZED.EXE /CD' -c 'EXIT'
```

1. Set `BPINT 31`, then `RUN`. At the protected-mode stop use
   `BPDEL *`, `BPINT 21 3D` and `RUN` until CS is 0160 and DS is 0168.
   After `BPDEL *`, check the code relocation before using any address.
   In this session `MEMDUMPBIN 168:100000 300000 LIVE.BIN` followed by
   `r2 -n -q -c '/x 803d........020f8442460000803d' -c q LIVE.BIN`
   located the New Game test at dump offset 161062. Its linear address
   261062 is static 52062 plus 20F000. Its operand points to 3361D9.
2. Set `BP 160:261062`, `BP 160:265739` and `BP 160:2AA1E4`. At the
   first stop use `SMV 3361D9 02`, then `RUN`. At the second use
   `SMV 2F3D63 14`, then `RUN`. At the third clear the breakpoints.
   The first unit at 361AA8 has +4 = 1E and +2C/+2E = 0130/0650.
3. Set `SR EBP 361AA8`, `BP 160:284297` and `BP 160:284090`.
   For each pair below set `SR ECX x`, `SR EDX y`, `SR EIP 28427A`
   then `RUN`. Pairs 0B1/650, 1A0/650 and 0E0/600 stopped at 284297
   with AX 071C. Pairs 0B0/650, 1A1/650 and 0D0/5F0 stopped at 284090
   with AX 0820, 0820 and 0924. All six agree with the relative offsets
   in `test_range_rule` and the ESIL table above.
4. To follow the leader throw, clear breakpoints and use
   `SMV 361AF8 80 0D 0B1 00 50 06`, `SMV 361B02 0FB` and
   `SMV 361B3D 02` for the sentinel, aim, command and grenade count.
   Set `BP 160:28445B` and repeat the 0B1/650 probe. At that return
   set breakpoints at 160:272638, 160:272637, 160:272627 and 160:269205.
   For each action step use `SR EIP 27260E` and `RUN`. On step nine
   resume once from the grenade creator at 269205 to the return at
   272637. Read `MEMDUMPBIN 168:361AA8 B8 UNIT.BIN` at each checkpoint.

| Action steps | +35 action | +32 frame | +5A command | +95 grenades |
| ---: | --- | --- | --- | --- |
| 0 | 31 | 00 | FB | 02 |
| 9 | 31 | 03 | FB | 01 |
| 12 | 01 | 01 | 00 | 01 |

This confirms one grenade and command retirement. In the port's
`task_six` fixture a sighting at the flag triggers the command and
then leaves the area. At (112,960), the leader aims at (152,960) and
spends one of two grenades. The live first BUILD drops from 2000 to
1950 HP and the destroyed first BUILD stays at zero. Both orders end,
then capture retires the task. Keeping the sighted opponent nearby can
let automatic targeting interrupt the point order. The independent
`test_leader_throw` checks that the follower retains its grenades.
These tests use engine tics and do not assert native frame timing.

For the APC gates, stop at the same first AI update and use scratch
fields in the disposable session. Set `SR EBP 361AA8`, `SMV 361B33 0F`
and `SR EAX 361C00`. Break at 160:22DBB5 and 160:22DBF8 for ground,
160:22DACD and 160:22DAEF for scanner. Use `SMV 361CB0 phase` before
each `SR EIP 22DB94` (ground) or `SR EIP 22DAAC` (scanner) and `RUN`.
Inputs 02/03/0F yielded fire/skip/fire for ground. Inputs 08/09/0F
yielded fire/skip/fire for scanner. The last phase byte wrapped to 00.
With `SMV 361AB0 00 1C 36 00`, `SMV 361C20 4C`, `BP 160:22DC12`,
`SR EIP 22DC07` and `RUN`, the byte at 361B20 was 18 (24 decimal).
These results confirm the threshold and reload checks in
`test_apc_scan`. Port targeting, flight and impact have local tests.
A complete retail salvo against a moving target remains unverified.

#### Tough APC ground salvos and other drivers

In the same ZED.EXE, the increment at `0x1eb94` applies to every member.
The jump at `0x1ebaa` skips the phase cutoff for every driver except
class 15. The dispatcher compares +0x8b to 3 at `0x1edef` and sends
a Tough to `0x1eeb4`. This branch loads the APC top left at +0x2c/+0x2e,
loads the adjusted point from `0x12dc22/0x12dc26`, and calls the shell
creator `0x59ed1` at `0x1ef3e`. No second accuracy scatter occurs here.
The common loop restores the original aim before processing the next
member. The same test occurs at `0x1eccd`, `0x1ed5c` and `0x1ee82`
for the other port groups.

`test_apc_scan` previously rejected the Tough order. Now all 15 crew
launch a shell, including phase 4, with 30 random draws in order.
The test checks the launch position, replay hash, body reload, impact
position, Stop and rejection of a Grunt driver on a saved point order.
The ordinary Tough unit-target path is unchanged. For bullet drivers
`0x1ee09` instead enters `0x1ef90`, calls `0x75cc1` and reads +0x42/+0x44
at `0x1f010` with an eight-pixel adjustment. The controlled slot test below
identifies the source of those fields.

Reproduce with `r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 34 @ 0x1eb94' -c 'pd 15 @ 0x1ede6' -c 'pd 37 @ 0x1eeb4' -c 'pd 31 @ 0x1effd' -c q data/Z/ZED.EXE`
and `SDL_VIDEODRIVER=dummy build/bin/tests/z/test_apc_scan`.

#### Pyro point orders in LEVEL20

Executable SHA-256 `3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Use the [LEVEL20 debugger setup](#level20-debugger-comparison-of-command-5-and-apc-gates)
through the first AI stop at 160:2AA1E4. The following measurements use that
session's relocation of 20F000, with hexadecimal debugger arguments. Each
case enters a loaded game routine directly. Static addresses below omit the
relocation.

**Decision and line of sight.** Task 6 at `0x9a855..0x9a897` admits a Pyro
(+0x79 = 0x0f) without a grenade, like a Tough. `0x19433` checks squad
grenades via `0x7a776` and chooses the 67-byte terrain table at `0x117214`
(none) or `0x11729a` (some). At `0x752ff` class 2 branches directly to the
grenade check at `0x753bb`. Classes 1 and 3 can start flame action 0x41
via `0x75375`. The ray at `0x75317..0x75354` checks a live BUILD via
`0x281da`. The flag at `0x14aa50` selects `0x11718e` for that target and
`0x11714b` otherwise. Add eight pixels to each coordinate at both ends.
`0x6e45e` zeros both heights. The walker at `0x6e64b..0x6e8ae` swaps
endpoints for x1 <= x0 and steps before comparing, including the end cell.

**Fire and retirement.** On frame 2 of `0x60ed5`, `0x60f4b` calls
`0x76c3e` to find a fire position. Scatter at `0x64250` uses divisor 2
and the accuracy bonus. `0x60f9c` calls the flame creator `0x5a099`.
At cycle end `0x76113` repeats the search. Failure retires the order at
`0x76128`. The search accepts an intact bridge (`0x29fd8`) or live BUILD
(`0x281da`) before rejecting a destroyed bridge (`0x2a01c`) or BUILD
(`0x282ab`).

For open ground `0x76fe4` calls `0x76f2d` to check the corners and centre
of an eight-pixel candidate against 16-pixel effects. `0x2837d` includes
the edges. The table at `0x1c04d0` has 200 records of 40 bytes. The seven
fire descriptors 71 through 77 at `0xe6063..0xe60f9` have stride 25 and
byte +0x12 = 1, so none have bit 0x10 set. A clear candidate also needs
nonzero terrain classification from `0x193f0`. Try the original point,
then one draw at `0x70e0e` divided by (65535 / 36 + 1), then the entire
36-pair table at `0x14a930`. Offsets run from -16 to +24 in steps of
eight, x first. For nonzero offsets the routine decrements +0x71 around
the check and restores it. No read of that field was found in the covered
checks. The final map-object path at `0x4a03b` remains part of #100.

**Controlled radar run.** BUILD record 6 at 37AF0C is a type 08 radar
with origin 0720/0210 and HP 05DC. With the earlier breakpoints cleared,
enter the following debugger commands one per line.

```text
SR EBP 361AA8
SMV 361B21 0F
SMV 361AD4 0F 07 19 02
SMV 361AF8 80 0D 37 07 19 02
SMV 361B02 0FB
SMV 3F0E03 01
BP 160:284090
BP 160:2843B8
BP 160:2843BB
BP 160:284375
SR EIP 2842FF
RUN
```

Stops were 284375 and, after another `RUN`, 2843B8. Set breakpoints
in segment 160 at 285108, 285127, 285128, 269099 and 285140. Re-enter
`SR EIP 285098` and `RUN` once per action step. Step four reached 269099,
the flame creator. Resume the call, then two further steps reached 285127,
continuing against the intact radar. With `SMV 37AF28 00 00`,
`SR EIP 28510B` and `RUN`, the stop changed to 285128, retirement.
Restore HP with `SMV 37AF28 0DC 05`.

**APC driver comparison.** Keep EBP at 361AA8 and clear breakpoints.
Set `SMV 361B33 03`, `SMV 361CB0 03` and `SR EAX 361C00`. Break at
160:22DBB5 and 160:22DBF8. `SR EIP 22DB94` then `RUN` reached 22DBB5
even at phase 4 for Tough. Enter the port dispatcher as follows.

```text
SMV 361AB0 00 1C 36 00
SMV 361C27 0F
SMV 361C23 0A
SMV 31DD2B 01
SMV 31DC22 37 07 00 00 19 02 00 00
BP 160:268ED1
BP 160:22DE09
SR EIP 22DDE6
RUN
```

Tough reached shell creation at 268ED1. For a bullet driver, set
`SMV 361B33 00`, `SMV 361ADD 38`, `SMV 31DA5B 01`,
`SMV 361B8C 2F 07 19 02`, `SMV 361BD9 00` and `BP 160:269F81`.
Enter 22DDE6 again. The first stop was 22DE09 and the next was 269F81.
Dump `MEMDUMPBIN 168:361AEA 4 AIM1.BIN`. Change only slot 1's position
with `SMV 361B8C 1F 07 11 02` and repeat for AIM2.BIN. The two aim
words changed from 072F/0219 to 071F/0211. In both runs
`MEMDUMPBIN 168:31DC22 8 GROUND.BIN` held 0737/0219.

Command 12's receiver (`0x14b0b8` → `0x7c506`) has no driver gate.
But `0x1ee09..0x1ee1c` reads the scanner slot at `0x12da5b` with a
184-byte unit stride. `0x1ef90` calls `0x75cc1` to read +0x2c/+0x2e and
write +0x42/+0x44 at `0x75d32/36`. `0x1f010..0x1f01b` adds (8,8)
before bullet creation at `0x5af81`. The port accepts ground orders for
Pyro and Tough. Bullet driver order sources and invalid scanner slots are
unverified. The task 6 tests cover mapped leaders. Native +0x30 values
0x1a and 0x1b pass `0x9a879/0x9a88b` and fall through to action 9 at
`0x7c962..0x7c994`. Their mapping to playable leaders is unknown.

**Local comparison.** `tests/z/test_point.c` exercises task 6 with a
ROBOTS.DAT Pyro leader (strength 609, task 6, flags 0x18), both terrain
tables, blocked and clear rays, occupied spots, travel and retirement.
A save with a flame in flight reproduced all 65 simulation hashes,
ending at BFF85D58 with combat seed 8588 and BUILD HP 2000 → 1936.
Restoring the enabled AI features matters here. Previously load changed
the mask from 0 to 8 and diverged on the first tick. The engine uses its
shared 30 Hz clock. Native action-step counts and engine tics measure
different things. `test_apc_scan` checks scanner and ground volleys,
including phase 4, stop, reload and replay.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 48 @ 0x752ff' -c 'pd 33 @ 0x60f43' -c 'pd 56 @ 0x76098' \
  -c 'pd 87 @ 0x76c3e' -c 'pd 64 @ 0x76f2d' -c 'px 288 @ 0x14a930' \
  -c 'px 402 @ 0x11714b' -c 'pd 40 @ 0x7c506' -c 'pd 45 @ 0x1ef90' \
  -c 'pd 36 @ 0x75cc1' -c q data/Z/ZED.EXE
SDL_VIDEODRIVER=dummy make test-z
```

## Laser tracer comparison in LEVEL20

For #96, use the [LEVEL20 debugger setup](#level20-debugger-comparison-of-command-5-and-apc-gates)
through step 2. All debugger addresses below are hexadecimal, with CS
0160 and DS 0168. This copy of `ZED.EXE` has SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
`SPRITES.RSC` has SHA-256
`56b79cfaf489bdbcd9fd658c583d01ed31dd4e7b8575042b4fd8c216a3f5f6e8`.
Code in this session relocated by 20F000 and these data addresses by
1F0000. Check the operands at 269B44 and 256208 before reusing them.

**Bearing and frame.** Static `0x5b0ad` clears the draw phase at bullet
+19. The constructor writes the bearing at +18 and the Laser flag at +1A.
`0x11ad5` takes the positive acute arctangent in the current quadrant.
All four doubles starting at `0x155466` are 57. The x87 conversion
at `0x9f430` truncates before the cardinal bearing is added. Thus the
northeast diagonal gives 44 degrees. The stored byte is the integer
quotient of degrees times 256 divided by 360.

To run the constructor alone, clear the breakpoints, set `BP 160:26A0FA`
and `SMV 338BE1 01`. For each direction put four little-endian dwords
at 3ED20C using SMV. Their decimal values are 64, 64, 64 + 16 dx and
64 + 16 dy. Use `SR EBP 37E9A8`, `SR EIP 26A0B1`, `RUN` and
`MEMDUMPBIN 168:37E9C0 3 ANG.BIN`. The table gives the measured
first byte in decimal. The flag byte was 1.

| Direction | N | NNE | NE | ENE | E | SE | S | SW | W | NW |
|---|---|---|---|---|---|---|---|---|---|---|
| (dx,dy) | 0,-1 | 1,-2 | 1,-1 | 2,-1 | 1,0 | 1,1 | 0,1 | -1,1 | -1,0 | -1,-1 |
| +18 | 0 | 18 | 31 | 44 | 64 | 95 | 128 | 159 | 192 | 223 |

**Drawing mode.** The viewport at 2F40FC was (0,0,544,368). The draw
path at static `0x5ab44` clips a 16×16 box before flipping +19 and
selecting 1364 + phase. The first draw selects 1365. Pointers at 39CF0C
were 45D6E4 and 45D7F8. Both 16×16 pictures have row flags 02 throughout
at RSC offsets 505529 and 505805. The rotation angle passed to
`0x47208` is 255 minus the stored byte. Mode byte 2 at 2FF352 selects
the VESA row rasterizer `0x3d1b4`. Using the column path `0x3d814` in
the comparison produced one wrong pixel each for north and west on 1364.

The 256 signed dwords at `0x1422c4` match the rounded values of
256 sin(2πi/256). Cosine starts 64 entries later. The scale byte 1
gives 17/16 forward and 16/17 inverse. Truncate each scaled coefficient
toward zero. The padded corners range from -8 to 10 on both axes.
The forward transform rounds (xc + ys, yc − xs) by adding 128 before
shifting right eight. `0x3d0e9` skips horizontal edges, truncates
256 Δx / Δy and biases the left and right extents by 128 and −127.
`0x3cbc5` pads by two rows and columns. `0x3d6d9` and `0x3d6fd` add two
fixed-point units to the inverse origin 8 × 256 + 128. Palette index
zero leaves the destination unchanged at `0x3cc92`.

**Indexed comparison.** Clear breakpoints and prime the VESA bank with
the following commands. Save dumps in the debugger's working directory.

```text
BP 160:269BAC
SMV 37E9C0 00 00 01
SR EBP 37E9A8
SR EAX 40
SR EBX 30
SR EIP 269B44
RUN
MEMDUMPBIN 168:A0000 10000 BEFORE.BIN
```

For each direction index i from 0 to 9, run once for each prior phase q
of 0 and 1. Set the three bytes at 37E9C0 to the bearing, q and 1.
For example, the last bearing is `0DF` in the debugger. Set EBP to
37E9A8. Set EAX to 52 + 48i and EBX to 32 + 40q, converting those
decimal coordinates to hexadecimal. Set EIP to 269B44 and run to the
breakpoint each time. Finally use `MEMDUMPBIN 168:A0000 10000 AFTER.BIN`.
From the repository root, pass the two local dumps to the engine test.

```sh
make build/bin/tests/z/test_laser
SDL_VIDEODRIVER=dummy build/bin/tests/z/test_laser /path/to/BEFORE.BIN /path/to/AFTER.BIN
```

All 20 crops matched, including transparent pixels over the original
background. The test compares 20,480 palette indices through
`R_DrawThings` at a bank pitch of 640. With no dumps it checks both
decoded image hashes, the 20 rendered hashes over zero, offscreen phase
retention, slot reuse and an unchanged simulation hash. The draw phase
is local to a slot and thinker ID. Layout 32 records the Laser identity
for a robot or APC shot, rejects older layouts and never stores the
alternating frame. The comparison covers individual VESA draws. Full
mission timing, the alternate mode and pattern-based lead remain open.

### Damage signs and slot order in LEVEL20

**Damage.** Using the same setup, clear the breakpoints and set EBP to
361AA8. Set the four bytes at 361AB0 to FF, clear bytes 361B40 and
33C05F and put 0A at 361AE2. Break at 269F7E, 269F5A, 294D1F and
294EAA in segment 160. Run the bullet call at EIP 269F53 with EDX
0A00, then again with EDX 0100. Restore 0A HP and repeat at the blast
call 294E9F. The stops and byte at 361AE2 were as follows.

| Call | First hit, surviving branch | Follow-up, death branch |
|---|---|---|
| Bullet | 269F7E, 00 | 269F5A, FF |
| Blast | 294D1F, 00 | 294EAA, FF |

For the body path, set `SMV 361AB0 0C8 6B 37 00`,
`SMV 376BD0 0A 00 0A 00` and `SMV 361AE2 1E`. The same two bullet
calls stopped at 269F7E and 269F5A. Body HP went to 0000 then FFFF.
The unit byte stayed 1E on the first hit and became FF on the second.
These isolated branches agree with the zero and follow-up checks in
`tests/z/test_damage.c`. No death animation was run.

**Allocation and visitation.** Clear breakpoints. Set the first words
of 37E9A8, 37E9C4 and 37E9E0 to FFFF, 0222 and FFFF. Break at 26A03A
and 26A05B. Start at 26A021. At the first stop redirect EIP to 26A055
to store EBP at 2F4154 and read that dword at the second stop. It was
37E9A8. Replace the first word of the selected slot with 0111 and repeat.
The allocator now selected 37E9E0. Clear the stops and break at 269917.
Run from 2698EC, record the word at 2F3DBB, then return early from the
callback through 26990C and run to the breakpoint again. The sequence
was 0111 then 0222. This verifies first-free reuse and callback order.
The simultaneous impacts and save replay in `tests/z/test_combat.c`
are engine checks. This probe stopped before collision handling.

## Fire Truck flame reaction in LEVEL20

For #100, use steps 1 and 2 of the [LEVEL20 setup](#level20-debugger-comparison-of-command-5-and-apc-gates)
with the [same executable](#laser-tracer-comparison-in-level20).
This experiment supplies a body record and a starting direction.
The 36 loose `data/Z/LEVELnn/OBJECTnn.DAT` files checked here contain
5,400 ten-byte records. No record has byte 4 equal to 25 or 26 hex.
None of the 506 boardable entries has weapon byte 14 decimal. The
earlier 92-file inventory covered a larger set.

Clear the breakpoints. The following debugger commands configure the
first unit, provide a body at 376BC8 and enter the common damage call.
The two facing bytes are both 6. The speed is 5.

```text
SMV 361AD8 26
SMV 361AB0 0C8 6B 37 00
SMV 376BDD 06
SMV 361AE1 06
SMV 361B1E 05
SMV 361B0A 04
SMV 361B2F 00
SMV 361B36 00 00
SMV 361B40 00
SMV 33C05F 01
SR EBP 361AA8
BP 160:295D16
SR EIP 295CA4
RUN
```

At the stop, `MEMDUMPBIN 168:361B0A 33 HIT.BIN` gave 00 at unit
+62, 02 at +87, 0002 at +8E and 07 at +94. The call took the branch
around health subtraction. Clear breakpoints and the flame global
with `SMV 33C05F 00`. Set `BP 160:233C9A`. Repeat `SR EIP 233C1D`
and `RUN` five times. This isolates the reaction immediately after
the common pass. Do not advance the shell simulation between stops.

The nozzle at 376BDD first read 07. After the fifth pass it was 02,
the flag had cleared and the low countdown byte was FF. The allocator
at 2682A8 used 44-byte records at 36C7E0. The first eight records
in `MEMDUMPBIN 168:36C7E0 18C SHELLS.BIN` formed four identical
pairs. The ninth started with FFFF. The coordinates below are the
decimal word pairs at +0 and +22 hex. Unit top left was (304,1616).

| Slots | Nozzle | Launch | Target |
|---|---|---|---|
| 1–2 | 7 | (300,1605) | (290,1595) |
| 3–4 | 0 | (307,1601) | (307,1591) |
| 5–6 | 1 | (317,1604) | (327,1594) |
| 7–8 | 2 | (322,1609) | (332,1609) |

For a second run use `SMV 376BDD 0FF`, `SMV 361B2F 02` and
`SMV 361B36 02 00`. After each pass dump one byte at 376BDD and
nine bytes at 361B2F. The following values were observed in hex.

| Pass | Nozzle | +87 | +8E |
|---|---|---|---|
| 1 | 00 | 02 | 01 |
| 2 | 01 | 02 | 00 |
| 3 | 02 | 02 | FF |
| 4 | 03 | 00 | FF |
| 5 | 03 | 00 | FF |

This confirms the signed countdown, paired launches and dependence on
the previous facing. It leaves the boarding path, nozzle initialization
and intervening turn steps unresolved. The engine's existing flame
immunity test does not cover this spray. Neither controlled starting
direction supplies a justified default for the simulation.

## Fixed-gun lead and recovery in LEVEL20

For #96, repeat the [LEVEL20 debugger setup](#level20-debugger-comparison-of-command-5-and-apc-gates)
with the [same executable](#laser-tracer-comparison-in-level20).
Addresses and values in the debugger instructions and table are hexadecimal.
Use a fresh stop at the first AI update for each experiment. Only the first
experiment below follows normal dispatch. The others enter the retail
routines with controlled inputs.

### Movement pattern

The four near calls to `calc_map_pos_and_speed` (static 0x79694) are at
0x60568, 0x646b2, 0x7a0db and 0x7b09d. The main call precedes the action
table at 0x6058d. After the off-map and inactive checks the routine calls
0x7bec6 then 0x7bf10 at 0x798f5 and 0x798fa. There is no intervening
move-order or turning test. The level 6 head in the relocated table at
307E5C is 307F40. Its four one-pixel nodes and one zero at 307F60 wrap
back to 307F40. This corrects the earlier four-node transcription.

Break at 160:26F568 and 160:26F56D. At each stop use
`MEMDUMPBIN 168:EBP C0 UNIT.BIN`. The first actor at 361AA8 was idle
(+35 = 1), level 4 (+88), at (130,650). Its +20, +A6 and +B2 all changed
from 307F18 to 307F20 and +60 changed from zero to one. Clear the stops,
break at 160:2AA1E4 and dump 168:361AA8 on five successive returns. The
actor stayed idle at the same coordinates. The next nodes alternated
307F20, 307F18, 307F20, 307F18, 307F20 and +60 was 1,0,1,0,1.

### Aim and random draws

Use EBP = 361CA8 and ESI = 361AA8. Set byte 361CD8 to 17, 361D0F to
zero and 361CAA to the accuracy. Put the target action at 361ADD,
direction at 361AE1, level at 361B30 and the little-endian next-node
pointer at 361AC8. Set 2FF302 to shot speed and 2F3CDF to bytes 34 12.
Set AX to D0, BX and DX to 65C and CX to 130. Run 160:28528F to the
return at 2853E8 or 2853EC. Read CX, DX and the word at 2F3CDF. For
binary register readback, single-step the existing PUSHAD at 28869D to
28869E and dump 20 bytes from SS:ESP. CX and DX are at +18 and +14.
Reset the inputs per row. The next-node pointer never changed.

| Action | Level, node | Direction | Speed | Accuracy | Returned CX,DX | Seed |
|---|---|---|---|---|---|---|
| 1 | 4, 307F18 | 2 | A | 64 | 130,65C | 1234 |
| 2 | 4, 307F18 | 2 | A | 64 | 135,65C | 32EA |
| 7 | 4, 307F20 | 2 | A | 64 | 134,65C | 32EA |
| 8 | 6, 307F60 | 3 | 5 | 64 | 13F,66B | 32EA |
| 2 | 4, 307F18 | 2 | A | 1 | 130,65C | 32EA |
| 2, AX = 90 | 4, 307F20 | 2 | A | 7F | 138,65C | 1234 |
| 2, AX = 130 | 4, 307F18 | 2 | A | 7F | 131,65C | 1234 |

For the vehicle comparison repeat row two with action 9, class byte
361B21 = 1 and body pointer at 361AB0 = 376BC8. With byte 376BDF zero,
CX stayed 130 and the seed stayed 1234. With bit 0 set CX reached 135
and the seed reached 32EA. The engine uses an active path leg for that
body flag. All mobile non-robots in the roster are class 1.

### Knockdown and order continuation

Use EBP = 361AA8 at (130,650). Start at 2677D4 with breakpoints at
2677E2 and 2677E7. Health 0A at 361AE2 took the kill branch at 2677E7.
With health 0B, facing 2, action 8, +5A = FB and +5C = FF, execution
reached 2677E2. Health became 1, action 2E, facing and frame zero,
+72 = 8, +73 = E0. The order byte stayed FB.

Set 2FF358 to one and the two dwords at 37B820 to 147 and 650.
Run 270F43 to 270F93. The actor stayed down. Changing 147 to 148
released it into action 2F at 270F8A and cleared +73. Run 270F94 to
270FAB with 2FE91B set to one. Frame +32 stayed zero. Clear that
byte and repeat with the group pointer at 2F3F84 set to 3843F8 and
384433 set to one. After ten passes the frame was A. On the eleventh,
2880DA returned with action 1 and command zero.

For a move, use facing 0, health 1E, action 2 and +5A = FF. Point +14
at 361CA8 holding words 1A8 and 658. The same contact reduced health
to 14, entered 17 and retained the order. The 24-pixel separation
released it into 18. Starting the last rise step with frame A returned
at 28810D in action 2 facing east (+39 = 2), with command FF and the
same path pointer. This checks both entry and the re-issue decision.

### Coverage and limits

`tests/z/test_lead.c` checks the measured offsets and draws, moving
and stopped targets, the robot point order, all four fixed guns and
the two-missile shared aim. The per-actor cursor advances by native
clock crossings (2,2,3 per three engine tics). It resets on level
changes. `test_terrain_speed` checks the saved cursor, malformed states
and consistency hash. Z layout 33 rejects earlier saves. The shared
route planner still interpolates position using the pattern's mean.
The comparison covers lead at the sampled state, without establishing
frame-exact path interpolation or global RNG interleaving. The engine
models active move legs and the action 8 coordinate order. The separate
follower scan action 7, shooter +67 bit 7 and damage scaling of the robot
speed byte remain outside those represented states. Action 7 is written
at 0x78dcc after the [formation checks](#native-squad-leadership).
The outer avoidance rectangle and follower group-target scans also remain
open for broader scenario comparison.

`test_knockdown` checks contact, hold, release, the two order outcomes
and replay. The existing [damage and slot checks](#damage-signs-and-slot-order-in-level20)
and [Laser frame comparisons](#laser-tracer-comparison-in-level20)
cover the other combat boundaries. Verification with dummy SDL video
and audio passed all 35 cases of `make test-z` and `build/bin/z --check`.

## Shared flight slots and flame response in LEVEL20

For #100, repeat the [LEVEL20 setup](#level20-debugger-comparison-of-command-5-and-apc-gates)
with the [Laser comparison executable and relocation](#laser-tracer-comparison-in-level20).
Addresses without a prefix are hexadecimal live offsets in CS 0160 or DS
0168. These are isolated calls with supplied records, separate from a
continuous mission playback.

### Flight capacity and processing order

Static calls at `0x59f3e` (straight shot), `0x5a030` (water),
`0x5a0ca` (flame) and `0x5a274` (arc) reach `0x5a39e`. Its call
at `0x5a3d7` enters `0x592a8`. The allocator walks 50 records of
44 bytes from 36C7E0, looking for a first word of FFFF. The clear
at `0x592c9` writes only that word. The update calls at `0x15387`
and `0x154a0` run the separate 200 bullets (`0x5a8e6`) first and
these 50 flights (`0x592df`) second, in ascending address order.

Set the first word of each record to 0034 with `SMV 36C7E0 34 00`
and repeat at intervals of 2C through 36D04C. Clear prior breakpoints.
Set `BP 160:2682C5` and `BP 160:2682C8`, then `SR EIP 2682A8`
and `RUN`. Repeat from that entry after each edit below.

| Edit | Return address | Carry | EBP | Meaning |
|---|---|---|---|---|
| All occupied | 2682C5 | Set | 36D078 | One past the table, launch refused |
| `SMV 36D04C FF FF` | 2682C8 | Clear | 36D04C | Last record, index 49 |
| Also `SMV 36C838 FF FF` | 2682C8 | Clear | 36C838 | First free record, index 2 |

On failure `0x5a3df` preserves carry. The arc caller propagates it via
`0x5a20f`. The grenade handler branches at `0x636fd` to return at
`0x63711`, skipping the inventory decrement at `0x6370b`. There is
no ordinary weapon shot on this path.

The engine stores one-based slots on the existing projectile thinkers.
At each native step the two passes use temporary indexes. Entering a
blast releases the slot even when the impact occurs outside that pass.
New ground fire advances only through steps after impact in the same tic.
For terrain 76, impacts on steps 1 and 8 ended on steps 2 and 9 with
frames 1 and 0 respectively and lifetime 246 in both cases. These are
engine measurements. The flight limit is independent of the renderer's
400/300 sprite lists and the 100 ambient records.

[Projectile slot tests](../tests/z/test_projectile_slots.c) fill all
50 records, reject a throw with ammunition intact, allow an ordinary
bullet, reuse a flame slot for a shell and order simultaneous impacts
when slot 3 was created after slot 4. They also check invalid slots,
the consistency hash and replay after loading. The cliff and combat
fixtures save during the blast. Z save layout 34 rejects older layouts.

### Flame radius and destination

The caller `0x59894` scans nine bins around the aim. This probe begins
at 26891C with a candidate already selected. It measures the distance
and response branches only. Set EBP to 36C7E0, EDI to 361AA8 and write
the following bytes before the first run.

```text
SMV 361AAA 40
SMV 361AD4 30 01 50 06
SMV 36C802 38 01 60 06
SMV 36C7E0 1F 01 50 06
SMV 36C847 00
SMV 361B0F 00
SMV 2F3CDF 34 12
BP 160:2688D1
BP 160:268A0D
SR EIP 26891C
RUN
```

Reset both registers and the seed for each row. Change the X word at
36C7E0, the bytes at 36C847 and 361B0F and the seed at 2F3CDF as shown.
The unit is at (0130,0650), the aim at (0138,0660) and the projectile
Y at 0650. Read AX and BX at 268A0D or EAX at 2688D1. Columns are hex
except for distance in pixels.

| X | Distance | Flight +67 | Unit +67 | Seed in | Result | Seed out |
|---|---:|---|---|---|---|---|
| 011F | 17 | 00 | 00 or 80 | 1234 | Accept 0150,0688 | 5B52 |
| 011F | 17 | 80 | 00 | 1234 | Skip, threshold squared 0100 | 1234 |
| 0120 | 16 | 80 | 00 | 1234 | Accept | 5B52 |
| 011C | 20 | 00 | 00 | 1234 | Accept 0150,0688 | 5B52 |
| 011B | 21 | 00 | 00 | 1234 | Skip, threshold squared 0190 | 1234 |
| 011C | 20 | 00 | 00 | 0001 | Accept 010A,0688 | 0004 |

The read at `0x5997c` really uses EBP. Changing the unit byte alone
had no effect here. Equality passed at both radii. For seed 1234
the draws 32EA and 5B52 give offsets +2 and −6. The second offset
at `0x599f0` changes AX. Its sign controls the branch for BX even
though the candidate's Y plus eight is below the aim Y. The observed
destinations rule out symmetric jitter in this case.

For the first row with both +67 bytes clear, also set unit +35 to 01,
+62, +89, +5C and class +79 to 00. Continue to `BP 160:268A2C`.
The unit now has +35=02, +39=03, +62=40, +89=02, with words
0038,0038,001C,0020 at +48,+4A,+4C,+4E. This confirms movement
initialization for the supplied candidate.

For zero-based flight indices 0 through 47 the read aliases byte +0F
of the record two slots later. The arc path at `0x5a30d` stores a
segment length at +0E. For indices 48 and 49 the read lands at 36D087
and 36D0B3, in records 1 and 5 of the following 10-byte table at
36D078 (`0x59da0`). A dump with `MEMDUMPBIN 168:36C7E0 8F0 PRJ.BIN`
had zero at all 50 offsets before editing. A single snapshot cannot
establish that those bytes stay zero after reuse. The engine does not
yet reproduce this reaction. Outstanding evidence includes the lifetime
of those bytes, the clearing of +62, normal candidate selection in play,
Fire Truck boarding direction and the renderer's ground-fire limit.

With dummy SDL video and audio and local UDP access,
`TEST_JOBS=5 TEST_BUDGET=30 make -o Makefile -sj6 test-z` passed all
36 cases. `build/bin/z --check` passed the LEVEL01 smoke check.

## Ambient burst landing and chained damage

**Confirmed from ZED.EXE, 2026-12-28 (#100).** After a hit frees an
ambient slot, 0x8796B sets 0x10F32D to 0x0C and 0x10F32E to zero.
It passes a particle count of one to 0x6C292 at 0x879A9. Suppression at
0x6D093 or failure to allocate a 44-byte particle at 0x6E0F1 can end
the path here. This particle belongs to a different table from the 100
ambient records and the 50 projectile slots.

The initializer zeros height at +4 and copies 0x0C into +0x18. At
0x6B91A–0x6B925 a random low pair of bits produces a vertical speed
of −2 through −5. The subtraction at 0x6C2BF shifts it to −4 through
−7. The same initializer writes the callback 0x6C2EE at +0x14, lifetime
400 at +0x12 and both decay bytes at +0x0D and +0x0E to 4.

Each vertical update adds signed speed to the height word at 0x6DD79.
Height zero continues. A positive value with bounce bit 0 clear takes
0x6DEFE. Decay decrements +0x0E at 0x6DDD1 and reloads 4 on underflow.
With bit 6 clear at +0x18, 0x6DEAA increments speed every fifth update,
after the height change. The callback comparison at 0x6DFF4 selects
the indirect call at 0x6E060. The handler at 0x6C2EE calls 0x86963
with strength 10 at 0x6C327.

**Isolated ESIL results.** For initial speed −k, the sum of five steps
each at speeds −k through +k is zero. At that boundary the next speed
is k + 1 and the next step takes the landing branch.

| Initial speed | Last update at height zero | Next speed | Landing update |
|---:|---:|---:|---:|
| −4 | 45 | 5 | 46 |
| −5 | 55 | 6 | 56 |
| −6 | 65 | 7 | 66 |
| −7 | 75 | 8 | 76 |

**Reproduction.** This isolates the arithmetic and callback dispatch.
It advances the speed instruction on the five-update cadence established
above and omits the horizontal, rendering and map-boundary paths.

```sh
probe='aei; aeim 0x7000000 0x10000; aer esp=0x700f000; aer ebp=0x7001000; wv1 12 @ 0x7001018; wv4 0x6c2ee @ 0x7001014;'
for k in 4 5 6 7; do
    probe="$probe wv2 0 @ 0x7001004; wv1 $((256-k)) @ 0x700100c;"
    for ((i=1; i<=5*(2*k+1); ++i)); do
        probe="$probe aer eip=0x6dd79; aes 4;"
        if ((i%5==0)); then probe="$probe aer eip=0x6dea4; aes 3;"; fi
    done
    probe="$probe aer eip; p8 2 @ 0x7001004; p8 1 @ 0x700100c; aer eip=0x6dd79; aes 7; aer eip;"
done
r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
   -c "$probe aer eip=0x6dff4; aes; aes; aer eip; aes; aer eip" -c q data/Z/ZED.EXE
```

All four runs printed 0x6DEAD, height 0000, the listed next speed and
0x6DEFE. The separate dispatch printed 0x6E060 then 0x6C2EE. Radare2
warned about relocation type 48. The compared bytes at 0x6DFF4 were
`81 7D 14 EE C2 06 00 74 63`.

**Unknown.** These counts assume a surviving in-bounds particle.
Boundary removal at 0x6E0E6 can bypass the callback. A live comparison
still needs to establish which particle pass first visits the new slot,
the cadence relative to simulation updates, the landing coordinates and
which ambient inhabitants exist at that time. The engine does not yet
spawn these records or apply the chained damage.

## House occupant attempts at world start

**Confirmed from ZED.EXE.** The placed-object pass at `0x18418..0x1844d`
reads 150 ten-byte records, skipping absent X coordinates (`0xffff`) and
type `0x25`. The type at +4 selects a descriptor via `0x4a184` and
`0xe5974`. The allocator at `0x4a5d7` takes the first free 40-byte record
at `0x1c04d0` and stores the descriptor pointer at +4. The later call at
`0x13846` scans all 200 slots in order. The first-sprite check at `0x87591`
selects types 11, 12, 17, 18 and 19 (Desert, Jungle, Volcano, City and
Arctic). The [terrain fixture](../tests/z/test_terrain_speed.c) checks
all 15 LEVEL01 Desert Houses against their original OBJECT01.DAT pixel
origins, sprite 2937 and increasing runtime slots.

After linking the house, `0x874ee` initializes the word at `0x14c1ce` to
1. Counts 6 through 3 always take the attempt path. Each attempt advances
the mask to `(mask << 1) | 1` at `0x8751b`, yielding 3, 7, 15 and 31.
For counts 2 and 1, the draw from `0x70d37` must have zero bits in common
with the mask. Skipping leaves the mask alone. Thus the last check uses
31 after a skip or 63 after an attempt. A separate draw selects the
32–42 delay before the species draw at `0x87553`.

To check the branches with ESIL, step the initialization and four mask
updates in `data/Z/ZED.EXE`, then enter `0x8750a` with EAX set to 16
and 32 in turn. The first reaches the skip at `0x87516`, the second the
update at `0x8751b`. Stepping that update changes the mask from 31 to 63
and replaying 32 now reaches the skip.

**Limits.** LEVEL01 therefore makes 60–90 constructor calls. The gate at
`0x103f17` and availability of a free slot in the 100-record table at
`0x191ba8` also constrain the live population. Matching a specific
playthrough still requires the preceding RNG state, movement and return
timing, and the order of ambient and projectile updates.

## Ground fire and shared effect capacity

**Confirmed in ZED.EXE.** After the lifetime lookup at `0x595e6`, the
call to `0x70d37` at `0x59623` picks the sprite. Mask the result with 7,
replace zero with 1 and add 70. Two further calls at `0x59637` and
`0x5964a` advance the generator. Clearing AX at `0x59643` and `0x59655`
discards both offsets, so the origin stays three pixels left and above
the impact. All three draws precede allocation.

The call at `0x5966e` reaches `0x5969f`, which calls the shared allocator
`0x4a5d7` at `0x596a5`. It scans 200 records of 40 bytes at `0x1c04d0`
for the first negative leading word. With no free record, carry is set
and `0x596af` branches to the return at `0x59705`.

**Engine check.** The [projectile fixture](../tests/z/test_projectile_slots.c)
fills the remaining LEVEL01 slots and lands a two-pixel Pyro shot. Starting
from seed `0x1234`, the former implementation created a slotless fire and
stopped at `0x32ea`. The corrected impact releases the flight slot, leaves
no fire and reaches `0xfa2f`. Releasing the first filler lets the next
impact reuse one-based slot 72 and reach `0xf103`. Removing the fire frees
72 again. The [combat fixture](../tests/z/test_combat.c) checks identity
across a save. Layout 35 requires every live fire to have a slot and rejects
duplicate or out-of-range occupied slots.

The engine counts represented actors using their existing object slots.
Native effects without actors can still change capacity. The 400/300
display limits, separate 100-record ambient table, Fire Truck nozzle
initialization and live retail scene comparisons remain open in #100.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 35 @ 0x595e6' \
   -c 'pd 16 @ 0x5969f' -c 'pd 13 @ 0x4a5d7' -c q data/Z/ZED.EXE
SDL_VIDEODRIVER=dummy build/bin/tests/z/test_projectile_slots
SDL_VIDEODRIVER=dummy build/bin/tests/z/test_combat
```

### Ground fire allocation in LEVEL20

A controlled DOSBox-X comparison on 2026-12-28 used the
[LEVEL20 setup](#level20-debugger-comparison-of-command-5-and-apc-gates)
through step 2 and the [same executable](#laser-tracer-comparison-in-level20).
The immediate at 2595D7 was 3B04D0, followed by a count of C8.
The routine at 2685E6 stored AX at 2F3E93. Check these addresses before
repeating the experiment. Debugger arguments below are hexadecimal.

1. Clear the breakpoints, then set `BP 160:268677`. Dump
   `MEMDUMPBIN 168:3B04D0 1F40 START.BIN`. For each of the 200 records
   at stride 28 hex whose first word is negative, use `SMV address 34 00`.
   There were 115 free slots in this run. Verify a second dump contains
   no negative first words. Set `SMV 36C7FE 03` for the supplied
   projectile byte at +1E and `SMV 2F3CDF 34 12` for the initial seed.
2. Enter these commands for each row. AX and BX are the impact at
   (028A,0288) minus the caller's (0C,18) adjustment.

```text
SR EBP 36C7E0
SR EAX 27E
SR EBX 270
SR ECX 0
SR EDX 0
SR EIP 2685E6
RUN
```

3. At the return, dump the table again and read the seed with
   `MEMDUMPBIN 168:2F3CDF 2 RNG.BIN`. For row two only, free slot 72
   with `SMV 3B0FE8 FF FF`. For row three, free 72 again, free 200
   with `SMV 3B23E8 FF FF` and reset the seed to 1234.

| Free slots before call (one-based decimal) | Seed in → out | Effect observed |
|---|---|---|
| None | 1234 → FA2F | All 8,000 table bytes unchanged |
| 72 | FA2F → F103 | Only 72 changed, descriptor 2D6063 (sprite 71) |
| 72 and 200 | 1234 → FA2F | 72 received descriptor 2D607C (sprite 72), 200 stayed free |

Both allocated records had origin (0287,0285) and +26 equal to 03.
The sprite index is the descriptor pointer minus 2D5974 divided by
19 hex. The [engine fixture](../tests/z/test_projectile_slots.c)
uses LEVEL01 with matching input coordinates and occupancy. It checks
the measured seeds, sprites, origins and next free slots directly.
This comparison isolates the constructor. Display admission, movement,
damage and later animation updates need their own comparisons.

## Fire Truck spray and native pass order

**Confirmed on 2026-12-29.** In the [LEVEL20 executable](#laser-tracer-comparison-in-level20),
the unit pass at `0x14be5` calls `0x603cc`. The effects call at `0x14e66`
enters `0x4a642`, walks 200 slots and reaches the per-effect gate at
`0x4a677`. **Correction** to the earlier Pyro notes above, `0x4a617` is
the table clear. The live walk starts at `0x4a64b`. This places a flame
hit after the unit actions for that step. The ambient pass at `0x150a4`
calls `0x88c17`. The bullet and flight calls follow at `0x15387` and
`0x154a0`.

The [controlled Fire Truck run](#fire-truck-flame-reaction-in-level20)
gives the eight start and aim pairs. In the engine a westward cannon shot
establishes nozzle 6 from the aim at `0x58b6c`. With a west-facing hull
at (304,1616) a flame pulse on step 2 left 200 HP but previously produced
zero water shots through step 4. The [projectile regression](../tests/z/test_projectile_slots.c)
now observes four shots through step 4 and all eight through step 7.
All starts and aims match the controlled run. Reloading after two pairs
reaches the same consistency hash. Tests also cover a fresh nozzle, one
free flight slot, a second flame hit, ordinary damage, movement and service.

**Representation.** The next nozzle is the low three bits of the previous
octant plus one. The fresh-body fill of FF at `0x5a8d4` and the normal
cannon's aim both feed that same increment. The four remaining pairs
encode the active bit at +87 and signed countdown at +8E. Ordinary
damage cancels it at `0x86cbd`. The reaction uses the installed water
speed (weapon 14, +23 hex), the regular water launcher and the shared
50-slot limit. Layout 36 saves both bytes and rejects older Z saves.
The ordered pass borrows thinker pointers for one tic. It advances
each fire before that step's projectiles, so an impact cannot cause
earlier actions in the same tic to see a future hit.

**Limits.** No installed mission produced a natural Fire Truck in the
earlier inventory. For the engine's existing vehicle entry path the
nozzle follows its west-facing boarding pose at `0x7b221`. Whether an
original mission could ever take that path with this vehicle type
remains unverified. The stationary test uses move and service orders
to defer the spray. Native tracking between ordinary shots, recycled
body bytes and other movement actions remain open.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 3 @ 0x14be5' \
   -c 'pd 3 @ 0x14e66' -c 'pd 28 @ 0x4a617' -c 'pd 3 @ 0x150a4' \
   -c 'pd 55 @ 0x24c14' -c 'pd 26 @ 0x86ca4' -c q data/Z/ZED.EXE
SDL_VIDEODRIVER=dummy build/bin/tests/z/test_projectile_slots
```

## LEVEL01 house inhabitants and native movement

**Confirmed on 2026-12-29.** This supersedes the earlier missing-actor
notes for the five house families. In the [DOSBox-X setup](#level20-debugger-comparison-of-command-5-and-apc-gates),
select LEVEL01 at `160:265739` with `SMV 2F3D63 01`. Use the same
executable and relocations. The following are **hex** debugger addresses.
Read the word at `168:2F3CDF` and dump the array with
`MEMDUMPBIN 168:381BA8 1900 OCC.BIN` at each stop.

| Breakpoint in CS 160 | Purpose | Seed | Occupants |
|---|---|---|---:|
| 222846 | Before calling 87410 | 4628 | 0 |
| 296475 | Start of the placed-object pass | 4D3C | 0 |
| 22284B | Return from that pass | FCE4 | 60 |
| 2240A4 | First ambient update after LEVEL01 loads | E752 | 60 |

The first 20 attempts at `0x8741f` call a separate routine at `0x8969c`.
They left the 100 slots empty. The constructor gate at `0x103f17` is set
to 1 by `0x472fc` and read as 1 on this run. The world-indexed copy at
`0x45a62` selects four words from `0x14c1dd`. In order from Desert to
Jungle the rows are (2,3,11,2), (15,16,42,15), (32,32,33,41),
(8,9,10,37), (18,19,20,52). The [attempt mask](#house-occupant-attempts-at-world-start)
operates per house. The 15 LEVEL01 houses provided four occupants each
in this run. The first four have pixel origin (688,208), sprite bases
2181, 2181, 3451 and 3451, and delays 40, 38, 40 and 32. No owner/team is
assigned by this constructor. The port gives the actors neutral ownership.

**Controlled comparison.** Stop at `160:2240A9` after the first call. For
each further step reset the display pointer to its pre-call value with
`SMV 2F4010 38 4A 2F 00`, then `SR EIP 2240A4` and `RUN`. This advances
only `0x88c17`, keeping the unit bins, terrain and all other callers of
the random stream fixed. The [fixture](../tests/z/test_ambient.c) supplies
the observed two entry seeds, checks all 60 slots at creation and 11
subsequent updates and compares the ending seed. Engine world creation
normally uses its deterministic start seed. Single-player menus can
advance the retail seed before the first breakpoint.

| Native step | Hidden by delay | Returning | Looking | Seed | Field checksum |
|---:|---:|---:|---:|---|---|
| 0 | 60 | 0 | 0 | E752 | DEBE09CF |
| 42 | 0 | 0 | 0 | E752 | 483CF18C |
| 48 | 0 | 2 | 1 | 1793 | 05272573 |
| 60 | 7 | 9 | 12 | 14A9 | D47D6AAA |
| 74 | 16 | 8 | 11 | 3B3D | DEB18A7E |
| 160 | 25 | 0 | 7 | 9C71 | EF882459 |

Starting at zero, multiply the unsigned 32-bit accumulator by 33 and add
each value in slot order. Use the one-based index, x, y, home x, home y,
delay, descriptor number from the base at +1C, heading (+2D >> 5),
pose ((word +16 minus base) divided by byte +21), frame +2E, timer +2F,
distance +39, grace +10 and pause +3A. Finally add one flags value after
the same multiplication. Its bits 0, 1 and 2 correspond to +35 bit 0,
+36 bit 6 and +36 bit 5. All 60 slots stayed allocated. Offsets are hex.

**Update order and corrections.** `0x88c43` decrements a nonzero delay
and skips drawing even on the last decrement. `0x89280` submits the
current frame before motion. The first record shows sprite 2197 at
step 41, moves south by two pixels on step 42 and is back home with
delay 203 on step 74. Movement here is `0x89102`, using the octant pairs
at `0x14c1a0` and optional double stride. Distance counts down from 16.
The look path at `0x88f63` consumes a 2–4 roll before installing a literal
distance of six. At `0x8926d` an odd look frame skips both the increment
and the 16-step timer reload. Advancing it again produced a different
checksum on step 74. The ninth rejected heading at `0x88dae` is the
last terrain probe. The tenth counter increment removes the record
before probing. A passable candidate must also stay strictly within 80
pixels of its home in each axis.

When distance resets, `0x89655` checks the nine bins at `0x1047b8` after
any grace period. A unit sends the actor home along the dominant axis
or an exact diagonal. Landing on a linked house triggers a 160–287 step
delay with the low four bits as grace. The +36 flag 20 hex is a flattened
pose. The contact path at `0x89643` stores 127 and the immediate timer
check decrements it to 126. Further passes keep the flattened sprite and
skip movement. The fixture checks the inclusive vehicle corner, the pose
and replay across a save, then the 100-actor cap on LEVEL18.

**Representation and limits.** Layout 38 saves each occupant as a
normal thinker. Its small state shares the mutually exclusive debris
storage. Only a temporary slot index and linked origins are assembled
for the ordered pass. This comparison uses stationary units, the
engine's grouped-unit order and the original Desert assets. Other worlds,
moving traffic, action 12 hex, other non-house callers and the exact
single-player random history remain separate comparisons.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 24 @ 0x87410' \
   -c 'pd 42 @ 0x88c43' -c 'pd 34 @ 0x88dae' -c 'pd 20 @ 0x8924b' \
   -c 'pd 26 @ 0x89655' -c q data/Z/ZED.EXE
SDL_VIDEODRIVER=dummy build/bin/tests/z/test_ambient
```

## Gophers Gaff cycle

**Confirmed from the supplied ZED.EXE** (SHA-256 prefix
`3635cb69...4676`). The placed object type is byte +4 of each 10-byte
`OBJECTnn.DAT` record. The game enum is that byte plus one. The post-pass at
`0x87496` frees type 20 Gophers Gaff records and draws a delay in the
inclusive 20..80 range. `0x879b0` accepts the opening only when the terrain
byte at the original pixel coordinate has `(byte & 0x7f) == 0`, then rounds
both coordinates down to 16-pixel boundaries. A negative y passed to
`0x875e9` reverses the selected descriptor.

The opening descriptor 6 at `0x14c309` uses sprite 2282, five frames,
stationary timer/reload 2 and no hit class. At `0x8917d..0x891ec` its final
frame releases the current slot before callback `0x879ef`. That callback
allocates descriptor 5 Gopher (base 3419, stride 1, four frames, initial
timer 3) and descriptor 12 OPEN_HOLE at y-5. The hole uses sprite 2285,
one frame, timer 2 and repeat count 16. Expiry of repeat 0 calls `0x87a51`
to create descriptor 13 CLOSING, reversed from sprite 2285. The returning
Gopher calls `0x879b0` before release and becomes reversed descriptor 14
DIVING from sprite 2286. CLOSING and DIVING have four frames and timer 2.
Their last frame removes them. Descriptors 12..14 have hit class 6 and are
excluded from traffic. Descriptor 6 is class 0 and descriptor 5 is class 1.

**Controlled comparison.** With an opening at (768,768), the delay reaches
zero but remains hidden at step 2. Because `0x89280` submits the current
graphic before the timer update, steps 4 and 10 submit sprites 2282 and
2285 while storing frames 1 and 4. At step 12 slot 0 is the Gopher at
(768,768), timer 3, and slot 1 is the hole at (768,763), timer 1 with 16
repeats because the new slot is processed in the same pass. Steps 44, 45,
47, 50 and 52 observe repeat 0, CLOSING timer 2 in first-free slot 0,
reversed frame 1, frame 2 timer 1 and frame 3 timer 1. Both effects are gone
at step 53. A separately
controlled return to home after step 16 gives DIVING in slot 0 and allocates
a new opening in slot 2 while slot 1 remains occupied. The controlled seed
0x1234 produces first draw 0x32ea, initial delay 38, and stored delay 37
after slot 2 is updated in the same pass. These injections are test controls,
not evidence that the game naturally forces that return.

**Shipped placement observations.** The fixture reads raw placement records
and checks the exact accepted count. LEVEL02 has one Gaff at (656,288) over
terrain 0xa0, so its opening is rejected. LEVEL40 has nine placements, all
on terrain bytes 0x00 or 0x80; all nine pass the low-seven-bit predicate.
The fixture checks the rejected mask case 0x81, first-free slot reuse, hidden
missing flat graphics, Gopher movement/timing and repeat-state save/reload
hashing. A separate opening in slot 2 with slot 0 empty and slot 1 occupied
expires into a Gopher in slot 0 and a hole in the vacated slot 2. Their
timers remain at 3 and 2 because neither new record is advanced in that pass.
The removed opening retains frame 4 and timer 1 and saves immediately.
Synthetic opening and descriptor-52 house occupants verify the class-0 crush path
and a displayed flattened graphic. Removed terminal effects retain valid
frame/timer values. `game/g_save.c` serializes and individually validates
removed thinkers at lines 174–180 and 269. Save/reload also passes immediately
after the hole changes to closing and after both effects expire. The
actual retail destruction caller and natural Gopher return timing remain
unknown.

Use these commands to reproduce the disassembly slice and focused checks.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true -c 'pd 24 @ 0x87475' \
   -c 'pd 30 @ 0x87496' -c 'pd 28 @ 0x879b0' -c 'pd 26 @ 0x879ef' \
   -c 'pd 24 @ 0x87a51' -c 'pd 36 @ 0x8917d' -c q data/Z/ZED.EXE
make -o Makefile -sj3 build/bin/tests/z/test_ambient build/bin/tests/z/test_knockdown
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/z/test_ambient
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/z/test_knockdown
```

## Inhabitant hit scans and burst landing

The scan at `0x88a7f` uses inclusive 24-pixel bounds and visits every eligible
record in ascending slot order. After a hit, `0x88ae5..0x88aed` replaces AX/BX
with the hit record's coordinates, so the next bound is centered on that hit.
The bullet caller at `0x5aa39` instead scans once at the previous bullet
position minus `(1,1)`, with inclusive 16-pixel bounds, before range, terrain,
or unit collision. It consumes the bullet on the first eligible record.

Eligibility uses an occupied record, low byte of `+0x27` equal to zero,
`+0x36 & 0x30` clear, class `+0x3d` other than 6, and hit category `+0x20`
nonzero. Bullets also reject category `0xff`. The installed house descriptors
have categories 0, 6, or 8; none has `0xff`. Descriptors 41 and 42 have zero
category, while 36 and 44 have class 6. The scan does not compare teams.
`0x8790a` destroys a matched record and attempts one particle allocation.

Implemented calls preserve the native ordering. Ground fire damages its
building, scans ambient records, then checks units. `A_ZBlastHit` scans around
impact minus `(18,14)` before its unit pass. `A_ZBoxBlast` scans around origin
minus `(22,6)` before its box. The scheduled projectile runner shares one
borrowed ambient view for fire and bullets, and advances burst actors after
ambient inhabitants and before bullets. Direct wrappers collect a view once
per operation.

At burst landing `0x86963` sets strength 10 and the special area flag, calls
`0x8476c`, scans around `(x-10,y-5)` with the rolling 24-pixel rule, then calls
`0x64309` with an inclusive unit box from `(x-10,y-5)` through `(x+54,y+41)`.
The latter selects active unit records (`+0x31 & 4`) by the class-dependent
`+8` or `+16` anchor. The landing caller has no team filter. Its class-1 path
damages directly, while the other class path skips action `+0x35 == 0x12`.
The local landing path requires a live, non-neutral unit and uses
`Z_NativeDamage`, retaining area-before-unit order. Open-rts does not preserve
the retail action byte as a direct field, so the action-0x12 exclusion remains
unresolved; no equivalent is inferred from animation states. The exact broader
particle and terrain side effects of `0x8476c` remain only partially
represented. Neutral crewless vehicles and structures are outside the current
landing unit pass.

Focused regression `ambient_hit_scan` covers bullet radius 16 and its excluded
17-pixel neighbor, area radius 24, delay 256 eligibility, nonzero delay,
flattened records and zero-category records. It also checks that a competing
unit remains undamaged when a bullet consumes an ambient record first, and
that the landing unit box hits an ordinary unit and Fire Truck but skips a
neutral truck. The supplied disassembly has no
house descriptor with category `0xff`, so that bullet-only exclusion remains
documented rather than represented by a fabricated actor. Reproduce the native
calls with `r2 -q -e scr.color=0 -e bin.cache=true -e bin.relocs.apply=true
-c aaa -c 'pd 24 @ 0x5aa39' -c 'pd 22 @ 0x88a7f' -c 'pd 18 @ 0x86963'
-c 'pd 28 @ 0x64309' data/Z/ZED.EXE`.

## Flame response and ambient callbacks (2026-12-30)

The [LEVEL20 response](Z_FLAME_RESPONSE.md) links the archived native
calls to ordinary selection in open-rts. A terrain pass precedes the
unit scan, including the last step before impact. The formation and
passenger setters, latch clears, speed term and both cross-table bytes
are listed in the [flight analysis](Z_FIRE_LIMITS.md). The [display
comparison](Z_FIRE_DISPLAY.md) distinguishes a skipped persistent effect
update from a cosmetic flame which still ages. A direct scan found 22
compare/set pairs for the overflow byte and no explicit zero store.
The native per-frame reset and multiplayer consequences remain unverified.

The earlier inference about absent Gophers and blast-only actors is
superseded by the [caller audit](Z_AMBIENT_CALLERS.md). Gaff openings
produce type 5. The regular water dispatcher at `0x151b7` can produce
35, 43 and 46. Native callers for 17 and 34 remain unidentified.
The [landing analysis](Z_AMBIENT_BURSTS.md) records the unshifted
projection used by `0x6c327`, the shared particle allocator, the terrain
probes, the order of the random draws and the rotation transform.

These updates combine static inspection of the same DOS image with
archived observations, [Zod source](../REFERENCES.md) and seeded open-rts
scenes. No new original-game runs were made. See the [comparison
matrix](RETAIL_PARITY_MATRIX.md) and #103 for the remaining measurements.
