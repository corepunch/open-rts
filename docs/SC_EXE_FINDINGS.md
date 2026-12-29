# StarCraft native data and UI findings

## Per-player trigger outcomes (2026-11-12)

Pinned OpenBW `bwgame.h` 18201–18209 records Victory and Defeat for the
executing human/computer player and continues the action list. Its trigger
pass at 12539–12560 finishes other players' triggers before applying outcomes;
12583–12595 neutralizes a defeated player's units and clears its triggers.
`player_slot_active` at 18123–18131 excludes defeated human/computer slots.
Open-rts records each player's result independently, applies results after its
trigger pass, neutralizes defeated units and stops that player's triggers and
AI. Only the local player's result opens the result screen. The per-player
state is saved and included in the consistency hash; the local screen result
is not a simulation stop condition. Network resync preserves the receiving
player's local screen state and local foe mask while importing synchronized outcomes; a newly
received local outcome opens its screen on the next mission tick.
`test_mission` checks a remote defeat,
the following action, neutral ownership and equal outcome hashes from both
local player perspectives; `test_save` checks serialization, hashing and
authority-to-peer resync with distinct local outcomes.
`make_unit_neutral` at 3217–3222 clears the secondary order; a neutralized
hatchery accordingly stops generating larvae. The engine also cancels a
neutralized worker's not-yet-placed building order. Transmission delays run
for every trigger owner while its sound and text remain local. Exact
neutralization of addons, incomplete eggs and hidden units remains an
approximation of OpenBW's `make_unit_neutral`, and draw
handling retains the engine's existing scenario policy. OpenBW winner
resolution around 12563–12582 uses prior player state; automatic winner
propagation is not inferred from it here.
Neutralized hatcheries keep the stopped-larva sentinel if subsequently
transferred back to a player. The current trigger player selector cannot
select owner 11, and no other implemented hatchery ownership path was found;
whether reactivation is required on a future transfer path remains unverified.

## CHK per-player research rules (2026-11-13)

This is source/format evidence, not a retail executable finding. PyMS defines
UPGR/PUPx as 46/61 upgrade rows and PTEC/PTEx as 24/44 tech rows, but its
reader/writer interleaves each player's two tables. That conflicts with
scmJS's offsets and OpenBW `bwgame.h` readers at 20517–20543, which read two
complete player-major tables; the decoder follows the latter evidence.
Stargus `src/Chk.cpp:327-373` checks payload lengths only and skips these
sections.

scmJS documents UPGR/PTEC as UMS sections for `VER` 59/63/64, and ignored in
Brood War `VER` 205/206 where PUPx/PTEx are used; PUPx/PTEx also overlay on
59/63/64. OpenBW's reader dispatch agrees for 59/63 and 205; 64/206 support
follows the scmJS format reference. OpenBW derives UMS from external setup,
not a CHK flag: map settings are enabled when `victory_condition`,
`tournament_mode`, and `starting_units` are all zero (`bwgame.h:18906-14,
20826`). The runtime does not represent those three setup fields. As an
explicit approximation, Campaign and explicit UMS modes decode these
sections; Melee does not. This lets campaign maps such as
`install/campaign/terran/terran01/staredit/scenario.chk` use their UPGR and
PTEC chunks. That file contains both sections. The exact retail/OpenBW campaign
setup values remain unverified. Campaign briefing launches set Campaign, the
local custom-map screen and host/join set Melee, and direct level loads default
to Campaign. No current UI selects explicit UMS. The mission saves and hashes
its mode, decoded marker, and pending single-player custom seat/race selection;
`G_LoadExtra` restores that state before later map loads and during resync, so
Restart Mission after loading a save can reapply the custom selection. Starting
a new mode explicitly clears stale custom selections. Network UMS is not
represented. TYPE
marks file flavor, and neither TYPE nor TRIG identifies the selected mode.

`w_chk.c` decodes revision-appropriate sections: UPGR/PTEC for 59/63/64,
PUPx/PTEx for 205/206, and extended overlays on classic/remastered rows.
Starting levels/research initialize the already saved
`level.upgrades` entries; mission-owned upgrade caps and research availability
are saved and included in the consistency hash. `p_prod.c::sc_upgrade_offered`
uses these rules to constrain offers. Since the game has only 46 upgrade
definitions, expanded upgrade rows 47–61 are length-validated but not
implemented. Exact retail interpretation of malformed/non-boolean bytes and
availability after research remains unverified. Reproduce with
`build/bin/tests/starcraft/test_map` and `build/bin/tests/starcraft/test_save`
under the dummy SDL video driver. Tests cover custom single-player Melee vs
Campaign, explicit UMS, revision gating, saved-mode restoration, custom-seat
save/load/restart and new-session cleanup. Campaign mode's UMS interpretation
is an approximation based on OpenBW's default setup values and the real
campaign map sections, not a retail setup trace.

## Any Unit trigger counts

Pinned OpenBW `bwgame.h` `trigger_command_count` at 17967–17981 defines the
Any Unit selector (229) as the sum of non-building and building counters.
`trigger_bring_count` at 18035–18042 populates those counters from units with
the `Men` or `Building` group flag, plus Egg, Cocoon, and Lurker Egg. The
completed-counter builder at 18014–18034 adds only Men and Building groups;
eggs are counted in the all-unit Bring counters, not completed counters.
Global completed counters use the same groups in `add_completed_unit` at
15949–15965, while `increment_unit_counts` at 14733–14763 adds Eggs to the
all-unit non-building count.
The existing Stargus unit catalog exposes the first two egg types but not Lurker
Egg. Its previous Any Unit predicate accepted every non-turret type, which
incorrectly made a player's Mineral Field satisfy Command/Bring Any Unit
counts. Counting now uses the native groups for selector 229 while preserving
the existing selector-specific behavior elsewhere. `test_mission` puts a
Marine and a rival Mineral Field on the map and checks that Exactly 1 Any Unit
fires. Separate Command and Bring tests verify an Egg satisfies At most 1,
fails At most 0, and does not satisfy At least 1 or Exactly 1. These cases
distinguish Egg's inclusion in all-unit counters from the completed-only
counters. The shared `count_units` path also supplies Most/Least Units
conditions 6/7/16/17, so selector 229 uses these same group rules there as an
inference; the checked OpenBW switch does not implement those conditions.
Retail executable behavior has not been independently traced. OpenBW also handles loaded units, carrier/reaver
hangars, nuclear silo state, and full BW Egg variants; those cases remain
outside this narrow correction.

## Cloaked Ghost acquisition

Pinned OpenBW `unit_target_acquisition_range` returns zero for a cloaked
Ghost unless its order is HoldPosition. `unit_is_ghost` includes Sarah
Kerrigan and the Brood War Ghost heroes; this classic catalog names the
Ghost and Sarah Kerrigan. `order_PlayerGuard` handles an existing
auto-target before scanning acquisition range, so explicit and retaliatory
targets remain usable. `play/p_mobj.c` suppresses only the new-target scan
for these cloaked classic types and preserves Hold, explicit targets and
retaliation. `test_orders` exercises each case and checks that a cloaked
Wraith still acquires. This is pinned OpenBW behavior, not an independent
retail-executable trace. It narrows Stargus/Stratagus's broader rule that
invisible units are not aggressive.

## Queued player orders

Pinned OpenBW `bwgame.h` `issue_order` permits eight
highlighted pending orders per unit, starts orders immediately from several
idle states and Patrol, and honors each order's queueable flag. Its global
1800-order allocation pool is not reproduced. Native classic `arr/orders.dat`
SHA-256 `b7e90406d9d7193d9294050d08d0e788b5bdb8e17882b3bc36d75c4d4093e815`
contains 176 records; PyMS's property layout puts interruptibility at
`7*176+id` and queueability at `9*176+id`. Stop (1), Move (6), AttackUnit (10),
AttackMove (14), Repair (34), Follow (49), EnterTransport (92), MoveUnload
(112), HoldPosition (107), and Patrol (152) are queueable. PlaceBuilding (30),
PlaceProtossBuilding (31), Unload (111), and classic cast orders inspected
at 113–148 are not. Inspect with e.g. `od -An -tu1 -j $((9*176+92)) -N 1
data/STARCRAFT/native/arr/orders.dat`. Shift is captured at player input and
the append bit travels in lockstep commands. Per-unit pending orders are
saved and checksummed; death and owner changes discard them. Internal
continuations do not travel on the wire.

OpenBW `order_HarvestGas` starts pending player work after
the current extraction rather than automatically returning gas. In contrast,
`order_MiningMinerals` issues ReturnMinerals through
`set_queued_order(true)`, which removes interruptible pending tail orders;
the native Move, AttackUnit, AttackMove, Repair and Follow entries all have
interruptible byte 1. ReturnMinerals then puts the next mineral approach at
the front. The current phase-based approximation and targeted tests cover
the ordinary move/attack/repair/follow queue and gas/mineral completion
boundaries; other internal worker orders and exact queued-order interruption
remain a separate fidelity question. `test_orders`, `test_mining`, and
`test_save` exercise the implemented behavior. Eighteen shared multiprocess
network cases passed, including validation of the queue bit and rejection of
internal state on the wire (`/tmp/open-rts-shift-network.log`).
**Confirmed OpenBW reference behavior; retail executable not independently
traced.** `set_unit_owner` clears an active target when its order has
`targets_enemies` and the new relationship is friendly; it does not inspect
pending orders. `activate_next_order` subsequently installs a pending order's
live target without checking allegiance. `order_AttackUnit` uses
`unit_can_attack_target`, which checks weapon eligibility, visibility and
other conditions but does not itself reject allies. Its reacquisition path
can still select another enemy according to target priority. Thus a queued
explicit attack can begin against a target transferred to an ally while the
order was pending; this differs from clearing the active target during the
transfer. See pinned OpenBW `bwgame.h` functions `set_unit_owner`,
`activate_next_order`, `attack_unit_reacquire_target`, and
`attack_unit_move_in_range` (search those names in the pinned source linked in
`REFERENCES.md`).

The engine records the target's owner at order activation and allows that
specific target to be attacked when a pending order starts after its transfer.
Automatic acquisition remains hostile. A subsequent owner change to an ally
invalidates the active order. `test_orders` covers both an active transfer and
a pending attack that damages the transferred unit; `test_save` exercises the
saved object representation. Invisibility, reacquisition, and retail
behavior remain unverified. The owner comparison is tick-based, so multiple
owner changes returning to the original owner between ticks are not detected.

## Simulation terrain and random rolls (2026-11-12)

**Confirmed native asset layout and reference behavior, not an executable trace.**
OpenBW at the pinned commit uses CV5 group word `+2` bit `0x10` for cover.
Its `get_ground_height_at` samples the unit's 8-pixel VF4 minitile: bit 4
means height 2, otherwise bit 2 means height 1. A megatile has sixteen
little-endian VF4 words. The CV5 megatile index is at `+20 + 2*(tile&15)`
in its 52-byte group. The Badlands asset SHA-256 fingerprints are
`b417ddd4523461159fce5357462bb2c9fe5c6f4536b10e0ddd1bdc84c56ae3ee` (CV5)
and `7bfa246f2bc9e8d9cc1323c968fb0a74c9ab7c7abe41daf110ad82fe05090d89` (VF4).

`G_LoadLevelData` now loads this simulation metadata independently of the
renderer. This also corrects headless levels previously missing the renderer's
wholly-unwalkable-cell mask. The mission owns the checked native flags; save
restoration retains the freshly loaded allocation. `sc_random` uses OpenBW's
LCG `state = state*22695477+1`, returning `(state>>16)&0x7fff`; triggers and
projectile launches share the saved, checksummed state. This replaces the
previous arbitrary trigger generator without claiming retail initial-seed parity.

Reproduce with `make build/bin/tests/starcraft/test_map` and
`SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_map`: it compares every
minitile's height and cover against raw CV5/VF4 across six campaign maps.

## Moving-weapon investigation (2026-11-12)

**Confirmed asset records, executable behavior not independently verified.**
The classic-disc `arr/weapons.dat` SHA-256 is
`03551df8800a01ec1e99e3648ece6deb83c054588f52967ba76c1d85c92be461`,
`arr/flingy.dat` is `74042e8a1f529117b79a93d8092bf41a0ad7eeee6df0a9743ddd399886d79baa`,
`arr/sprites.dat` is `ffa606093737b71d1eaaf30f05695b9de8beb9314f44e0db3dfbb11611c162a8`,
`arr/images.dat` is `03f596ed97f47ec7278af3633d73717ecbc59f729d99456a0a6df46be220e7e0`,
and `scripts/iscript.bin` is `e62ecef8b5f7785d937c3125b90d1164fdc09db6c0cd6ef5d0e5d0761bafd0ca`.
PyMS's DAT layouts give 100 weapon and 184 flingy records. Graphics is the
weapons column at `2*N + 4*row`; behavior is at `19*N + row`; flingy speed,
acceleration, turn and movement-control are at `2*F + 4*id`, `6*F + 2*id`,
`12*F + id` and `14*F + id` respectively. For example,
`od -An -tu4 -j 216 -N 4 data/STARCRAFT/native/arr/weapons.dat` prints 145,
the flingy for weapon 4, the Vulture grenade. Its speed is 8533/256 pixels
per 24 Hz frame, acceleration 667/256, turn 40/256 circle, behavior 0,
flingy 145 → sprite 343 → image 532 → IScript 242. Weapons 4 and 5 share it.
Wraith Burst Lasers 16/18 use flingy 149, speed 17067, acceleration 8533,
turn 127, sprite 348, image 535 and script 243; Battlecruiser lasers 19–24
use flingy 148, speed 25600, acceleration 8533, turn 127, sprite 347, image
534 and script 243. These speed/acceleration integers are 8.8 pixel units.
Mutalisk Glaive Wurm 48/49 is behavior 7, flingy 165, speed 8533,
acceleration 667, turn 127, lifetime 60 frames, sprite 358, image 511,
script 264. Firebat Flame Thrower 25/26 is behavior 5, flingy 172, zero DAT
speed and IScript-controlled movement, sprite 370, image 503, script 292;
the flame overlay is separately image 421. Stargus's moving Firebat flame is
therefore not a verified native weapon path.

**Confirmed in the pinned OpenBW source and Stargus IScript listing.**
`bwgame.h` `initialize_bullet`, `bullet_state_init` and `bullet_state_move`
use the weapon's initial target position for behavior 0; behavior 1 follows
the unit, and behavior 7 retargets up to three bounce hits. Spawn uses the
weapon's native forward/up offsets; a flingy starts with next speed zero and
uses its acceleration/turn settings. Init waits for IScript `sigorder 1`.
`reference/stargus/doc/iscript.txt` script 242 signals after one `wait 1` and
script 243 does likewise; their Death animations execute `domissiledmg`.
Script 264 executes that opcode in both Death and the intermediate bounce
state. `bwgame.h` dispatches `domissiledmg` to `bullet_hit` and does not
implement these shots as first-body collision. The corresponding weapon
graphics and damage timing are not represented by the generic `P_SpawnMissile`,
which uses physical first-body collision. The StarCraft path now uses ordinary
saved nonblocking mobjs for normal-damage behaviors 0, 1 and 7; it retains
owner/target references, native flingy speed and turn data, and the shield,
armor and 1/3/9 bounce damage rules. Homing missile IScript headers 232, 234,
235, 240, 260 and 266 likewise wait one frame before the signal and dispatch
damage in Death. Heading-offset column `35*N + row` alternates twin missile
headings per source. OpenBW rolls the synchronized random stream at launch,
including a one-in-256 miss on level ground; cover and uphill ground attacks
use threshold 119, Dark Swarm 255. The saved mission records the RNG and
previous heading choice. `test_projectiles` exercises launch, terrain miss,
flight, moving targets, twin headings, bounce and save/reload.

Movement uses the engine's fixed-point angle and distance helpers, so it is
an approximation of OpenBW's flingy math. Bounce candidates use thinker order
inside the native square rather than OpenBW's spatial lookup order.
OpenBW `attack_with_weapon` dispatches both projectiles consecutively when the
weapon bullet count is two; Goliath and Scout IScript each use one `attackwith 2`.
Trail and Death overlays and their sounds are not yet reproduced. These are
source-derived findings, not independently traced retail executable behavior.
For normal and splash weapons with behavior 2, the same roll is made at attack
dispatch. A normal miss deals no damage; radial splash still lands at the
30-pixel-shifted aim point. OpenBW chooses the intersection toward the attacker
on the target's quarter-inset inner bounds for the initial point. Splash
distance uses the nearest point on the native unit bounds and OpenBW's integer
`xy_length`. Behavior 5 appears at the source
and does not use the miss roll, including Firebat splash under Dark Swarm.
The instant implementation does not reproduce its separate impact animation.

**Spider Mine movement.** `units.dat` row 13 has the normal order field zero,
but flingy speed 4096 and turn 127. OpenBW `order_SpiderMine` sends an awakened
mine after its target, so the actor catalog must mark it mobile despite the
zero generic-order field. `test_abilities` checks the catalog speed and follows
an actual mine from burrow through pursuit and detonation.

## Options and saved-game dialogs (2026-11-12)

The retail `.bin` controls decoded by `test_glue` confirm that
`rez/spd_dlg.bin` contains sliders 1–3 for Game Speed, Mouse Scroll and Key
Scroll, and `rez/snd_dlg.bin` contains sliders 1–2 for Music Volume and Digital
Volume. Both use 65534 for OK and 65533 for Cancel. Their SHA-256 hashes are
`9d7cc3b5287d8b33ab4604d6c07227246b5c8b58202b286e46caa49b28acc932` and
`7bc6cf141979d8657af1e80c737511af530866030299d85ce97621e0a7e61b01`, respectively.
Stargus `scripts/menus/options.lua` applies speed and effects-volume changes
from slider callbacks. The engine uses its own 10–200% speed and 0–10 sound
settings; those ranges and rollback on Cancel are engine choices, not verified
retail formulas. Multiplayer speed changes are disabled to preserve lockstep.
Scroll speed and sound checkboxes remain unsupported and disabled.

`rez/savegame.bin` contains name field 2, list 1, Save 65534, Delete 3 and
Cancel 65533; `rez/loadgame.bin` has list 1 and Load 65534. Their SHA-256
hashes are `dbf0933fb22c4392016bab939b0c907b27cf217292443194d498705d720b4f94`
and `fa9f979ae8f4cecf0e0e5a31013647ec6d2d9045c24b0bb6d64d065efedb22bb`.
The controls now use the engine's `.sav` format; retail `.snx` files are still
listed but cannot be loaded. The engine save hooks preserve CHK trigger cursors
and waits, switches, death and kill counters, timers, AI enablement, objectives,
locations, statistics and RNG. The newly loaded level retains ownership of its
CHK blob and pointers; these are never restored from saved addresses. The hooks
follow the lifecycle in `game/g_save.c` and Warcraft II's `G_SaveExtra`.
`test_save` saves a full blob, frees and reloads the level, restores the blob,
and rejects malformed trigger counts and truncated extra data. The saved local
player and mission side are restored before HUD creation, including when the
custom lobby is absent in a new session; multiplayer resynchronization retains
the receiving player's identity. No executable
was examined, and retail save
format and exact option behavior remain unknown. Reproduce the control catalog
with `SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_glue` and verify the
menu actions with `SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_gameplay`.

**Music and shortcuts (Stargus behavior).** `scripts/sound.lua` plays title
music in the menu and selects a random track from three race tracks during
play; `scripts/commands.lua` maps F1/F5/F7/F8/F10/F11/F12 to Help, Options,
Sound, Preferences, Game Menu, Save and Load. These are Stargus behaviors,
not independently verified retail executable behavior. The native install has
`music/title.wav` and `music/{terran,zerg,protoss}{1,2,3}.wav`, 16-bit stereo
PCM at 22050 Hz. For example title and `terran1` SHA-256 are
`289d139f6d920a334f0dd1127be2d0a2cc00902565b008bbc9b7972add0fe64c` and
`c4aee48492dff7da213ff0afae28ae225d6a470828f69187e41084981806b45e`.
One decoded music sample is retained at a time, using independent music and
effects volume settings. A missing chosen track leaves that music mode silent
until the next mode change; music streaming and exact retail track sequence
are not established. The in-game shortcuts open the existing dialogs; F9
opens the diplomacy dialog described below.
`test_sounds`, `test_gameplay` and shared `test_sound` check track selection,
settings, shortcuts and mixer ownership. Dark Colony's ambience callback skips
front-end frames where no map is loaded.

**Diplomacy (native controls and Stargus behavior).** Native
`rez/allyfltr.bin`, SHA-256
`ddf79f900279113e732e921cb82a3ab03bdd2ee93bdcb5d7e1d438a0fbd343a7`, has
player names 65526–65518, alliance checks 1–9, shared-vision checks 13–21,
Allied Victory 25 and Accept/Cancel 65534/65533. Stargus
`scripts/menus/diplomacy.lua` applies each player's outgoing alliance and
shared-vision choices separately; its shared-vision checkbox initialization
has an upstream FIXME. `reference/PyMS/PyMS/FileFormats/CHK/Sections/CHKSectionFORC.py`
identifies force flags 0x02 as Allies and 0x10 as Shared Vision. This corrects
the old implementation, which used the Allies bit for both combat and sight.
The native dialog now submits directional `TC_ALLY` and `TC_SHARE_SIGHT`
commands; combat alliances live in the level-owned mission, sight grants in
the receiving player's sight mask. Both are saved and included in lockstep
consistency checks. The Allied Victory control remains disabled because that
rule is not implemented (Stargus comments out that checkbox, although its
help describes it). Blizzard's [StarEdit FAQ](https://classic.battle.net/scc/faq/triggers.shtml)
states that Set Alliance Status affects the current player's direction only;
this corrects our prior symmetric trigger implementation. `test_mission`
checks both directions and the two force bits separately;
`test_save` checks asymmetric changes, player validation, command queuing and
round-trip persistence; `test_gameplay` checks F9, Cancel and Accept. No
retail executable behavior was inferred from the dialog artwork.

**Placement sounds.** Native `arr/sfxdata.dat` and `arr/sfxdata.tbl` SHA-256
are `e9d28f58c9b78d933280d5534ab207e7f284dfd5a9b2c964cb529edddd298baa`
and `5d0aa1af9d8dfc3f2213639e8c60de5250758758f0b7a0871e26d8aab09b1b69`.
Rows 2 and 4–6 name `Misc\Buzz.wav` and the Zerg, Terran and Protoss
`*BldgPlc.wav` sounds. Stargus's `scripts/sound.lua` assigns placement-success
and placement-error sounds but uses the Terran placement sound for every race.
The engine plays the native race-named sound when a placement order is accepted
and Buzz when placement remains invalid; the race selection is inferred from
native names, not independently verified against the executable. `test_sounds`
checks the native rows and `test_gameplay` checks both placement paths with
dummy audio.

**Briefing sound observation.** Terran 01's extracted CHK (SHA-256
`4b0e5009c4ae80cfb4cb13ede30842db0aa05bb3be2eedad695fb093fa5786f6`)
contains the string `staredit\wav\T1B00tad.wav`. The extracted WAV exists
relative to that campaign mission directory as `staredit/wav/t1b00tad.wav`
(SHA-256 `8fa86646edde24a841f9295fffae61254ee7373c88c87cb70388b00830a5a8ec`).
Stargus `scripts/menus/campaign.lua` starts briefing voices and stops the
channel on Continue. The MBRF player now resolves the WAV relative to the
mission folder, normalizes native backslashes and case, and plays it for both
standalone WAV and transmission actions. One reusable engine sound slot bounds
sample ownership; Replay, Continue, Cancel, Escape and menu shutdown stop it.
Missing files leave the briefing running silently. Terran 02's CHK (SHA-256
`d8a7f6b70422ff32e4fd3f6293de4013f883e0761814d4496ffd18b7eb13dfce`)
contains standalone WAV actions 9 and 12; `test_gameplay` exercises action 9
and the transmission in Terran 01. `test_sounds` checks repeated reuse, missing
files and sound reinitialization; the shared `test_sound` checks unloading a
playing sample and loading another into the same slot. MBRF scheduling follows
the existing script player; exact retail audio overlap timing remains unknown.

## Repair bounds, Follow, flight and gathering waits (2026-10-11)

This follow-up supersedes the one-tile repair approximation and the missing
Follow/lift/land statements below. It inspected native DAT data and the pinned
Stargus, Stratagus, PyMS and OpenBW sources; **no retail executable was run or
disassembled**, so there are no new EXE addresses or fingerprint claims.

**Confirmed asset geometry.** Original-disc `arr/units.dat`, SHA-256
`dc7b8b59bb14a3ba67829926ad50e8d363032a351299e5087f790ed09616619d`,
column 38 starts at byte **12124** and contains 228 eight-byte records of
unsigned little-endian left/top/right/bottom extents. The C catalog now retains
all four extents. They are distinct from column 36 placement dimensions:
SCV is 11/11/11/11, Vulture 16/16/15/15, Command Center 58/41/58/41,
Barracks 48/40/56/32 and Bunker 32/24/32/16. The collision rectangle is
`position - (left,top)` through `position + (right,bottom) + (1,1)`.

**Confirmed in OpenBW, not independently EXE-verified.** `bwgame.h` at
`4b046d5f65302b10cb0a745f0fecd37ec85b20a8`, SHA-256
`5ee316ca2c008c9252f7fde7444ca5dc7f35440549be2576dc37fa228fb31ae6`:

- `unit_sprite_bounding_box`, `rect_difference`, `xy_length`,
  `unit_target_in_range` and `order_Repair` establish a five-pixel gap between
  these rectangles. For sorted nonnegative gaps x >= y, distance is x when
  x/4 >= y; otherwise it is `x-x/16+y*3/8-x/64+y*3/256`, with integer
  division at each term. At aligned SCV/Vulture centres, separation 33 pixels
  gives gap 5 and allows repair; 34 gives gap 6 and requires approach.
- `order_Follow` retains the target, checks distance periodically with a
  seven-frame timer, and stops within 96 pixels of its bounds. It remains
  active for a mobile target, resuming when that target moves away; a grounded
  building ends the order. Our friendly right-click and Move-on-unit use the
  existing stable target ID, thinker and Stop lifecycle. Following suppresses
  autonomous combat. Transport boarding and worker repair/drop-off take priority.
- `order_BuildingLiftoff` releases ground occupancy and enables flying movement.
  `order_LiftingOff` uses one pixel per 24 Hz frame and a 42-pixel rise for
  buildings; its building speed remains one pixel/frame. `order_BuildingLand`
  validates placement and restores occupancy on completion. `units.dat` flag
  0x20 identifies liftable types; no building-name whitelist is needed.
- `building_abandon_addon` calls `make_unit_neutral`, which transfers an add-on
  to owner 11 and cancels production/research through ownership transfer.
  `find_connecting_addon` and `connect_addon` reconnect a compatible neutral
  add-on at the parent's placement origin plus the add-on's DAT offset, and
  transfer ownership to the landing building. Our parent/child IDs, owner,
  team and allegiance follow this lifecycle. Detached neutral add-ons cannot
  accept production. Tests include reconnection after lift and landing.

**Implementation boundaries.** Repair's short final approach checks native
rectangles and authored terrain, allowing movement through empty placement
margins. Long paths still use the engine's existing grid planner. Trying native
rectangles for all movement exposed a mismatch with its circular clearance;
enclosing them in larger discs also disturbed repair separation. Both broad
changes were rejected. General pathfinding is not claimed to match OpenBW.
Repair startup/turning frames remain approximate; the HP and debit rules from
the first implementation are unchanged.

Flight uses the ordinary mobj's z for the vertical rise, keeps its ground
position stable during liftoff, and moves horizontally through shared flying
movement. Lift/land animations use native iscript entries 18/17. PyMS's icon
list names native command frames 282/283 as Lift off/Land; both use L in the
last command slot here. A flying building exposes Move, Stop and Land, cannot
produce or receive returned cargo, and regains those functions on landing.
A busy producer cannot lift. Invalid sites preserve the current order; a site
obstructed during travel aborts landing. **Remaining fidelity limits:** retail
iscript order-signal synchronization, dust/shadow subimages, landing-site
reservation during descent, and exact placement preview/UI details are not
reproduced. Engine vertical projection substitutes for OpenBW's image-offset
and sprite-position choreography. Follow's enemy/rescue/special-building
transitions and shift queues remain outside this implementation.

**Confirmed Stargus gathering waits.** SCV, Drone and Probe scripts all specify
capacity 8, `wait-at-resource` 150 for minerals and 50 for gas, and
`wait-at-depot` 50. Stratagus `settings.h` defines 30 cycles/second;
`action_resource.cpp` initializes and decrements `TimeToHarvest`, transfers
when it becomes negative, and waits for an unbreakable work animation to finish.
Thus the configured waits are five seconds at minerals and 1 2/3 seconds at
gas/depot, with extra cycle/animation-boundary delay in that reference.
Our former one-second shared collection tick was too short. StarCraft now
uses 5000/1667 ms gathering waits and a 1667 ms depot wait, rounded up to an
engine tick. These are an explicit **Stargus timing choice**, not a claim of
retail timing equivalence. Other games retain their previous default waits.
OpenBW's `order_MiningMinerals` instead installs a 75-frame timer at 24 Hz
(3.125 seconds before its order-dispatch details); this is further evidence
that Stargus's five seconds must not be described as a recovered retail timer.
The timer starts only after arrival/turning, resets on each visit and does not
accumulate during travel. Animation repetition remains independently authored.
Temporary logging measured 5016 ms for minerals and 1683 ms for gas at the
transfer tick; it was removed after tests passed.

**OpenBW gathering (2026-10-14), superseding the Stargus waits above.**
The [pinned OpenBW source](../REFERENCES.md#starcraft-core-order-implementation-2026-10-11)
sets the mineral timer to 75 frames in `order_MiningMinerals` (`bwgame.h`
4389) and the gas timer to 37 in `order_HarvestGas` (4890). At 24 frames
per second the local waits are 3125 and 1542 ms. `order_ReturnGas` calls
`order_ReturnMinerals` (4447–4449), whose arrival branch credits the
carried resources without another wait (4474–4497). The local depot
wait is zero. Exact tick alignment with the retail executable remains
unverified. Two related rules use shared data:
`harvestresource_t.exclusive` lets one worker work a field or refinery at a
time (others wait beside it or move to a free field within four cells), and
`resourcevent_t.depleted_rate` keeps an exhausted geyser yielding 2 gas a
trip. `test_mining` checks the waits, the queue and the depleted geyser.

The earlier switch to Stargus waits exposed an AI placement assumption on `(2)road war`:
the first Pylon, Gateway and Cybernetics Core could exhaust available powered
sites. Logged Stargate purchases repeatedly reported no site. An untouched
HEAD archive passed with the former worker timing, proving this was an exposed
placement dependency, not a general pre-existing test failure. The AI now treats
exhausted powered building space as a development need and constructs one
additional Pylon, waiting for any pending Pylon before starting another.
This is engine AI behavior, not an original-game finding.
The AI soak keeps all its advanced-unit and level-two upgrade assertions,
but runs for 30 simulated minutes instead of 14 to accommodate the slower
economy. The old duration reached only level-one upgrades for all three races.

**Computer construction budget.** At open-rts `ad693b09`, the Protoss
Road War run issued nine Fleet Beacon orders in the first 16 minutes.
All nine Probes reached legal sites with the prerequisite available.
Each needed 300 minerals and 200 gas. The first arrived with 908 and 78,
and none arrived with more than 146 gas. The computer spent the balance
on other orders during the walk.

`sc_ai_budget` now deducts outstanding worker orders from the computer's
spending decisions. Actual payment still occurs when the foundation starts.
Cancelling the order releases the budget. The foundation no longer counts
against it once paid. This is a local AI policy. `test_construction` checks
both resources, cancellation and payment against a subsequent Scout purchase.

The 30-minute `test_ai` matches then reached a peak of two Carriers and
observed Siege Mode. Before the budget correction, Terran researched
Siege Mode, but the closest tank stayed over 138 cells from a ground
enemy at the one-second samples. The changed purchase sequence also
changed base layouts and wave timing. This run does not isolate a
navigation defect or establish that every army can leave its base.

**Reproduce.** `build/sc_catalog data/STARCRAFT/native` emits the extents.
Run `test_orders`, `test_mining`, `test_gameplay`, and `test_tech_path_protoss`
under `SDL_VIDEODRIVER=dummy`. They check the 5/6-pixel repair boundary,
approach inside placement margins, Follow stop/resume/removal, flight and
ground occupancy, production/drop-off eligibility, add-on reconnection,
blocked landing, and two full gathering visits for each worker/resource pair.
The gameplay test exercises the native flight buttons and saves
`/private/tmp/starcraft-lifted-building.bmp`. Protocol version 6 prevents
older peers from interpreting the extended command enum as a resync packet.
The Follow click fixture supplies the native sprite cache and refreshes sight
after spawning its target; without that sight update the picker correctly
rejects a unit in unrevealed terrain. Catalog comparison after stripping the
four new bounds fields confirms all previous emitted fields are unchanged.

**Verification outcome.** `make -j4 all` passed without new warnings;
all 16 StarCraft and 41 Warcraft II quick tests passed with local socket access
for multiplayer. The 30-minute three-race AI soak and 15-minute duel passed,
including advanced rosters, all races reaching level-three upgrades, and
hold/retreat behavior. Dark Colony's `test_combat_and_harvest` and StarCraft/
Warcraft II `--check` passed. Every test used `SDL_VIDEODRIVER=dummy`.
The flight command-card BMP was rendered and visually inspected. Temporary
diagnostics are removed. Repair startup and the flight presentation limits
listed above remain explicitly unverified rather than implied complete.

## Core orders, first implementation (2026-10-11)

**Implemented and regression-tested:** Hold Position (H), attack-move through
Attack (A) on empty ground, Patrol (P), Return Cargo (C), and SCV Repair (R).
The audit below predates this implementation. Terran lift/land and Follow
remain absent; these changes do not establish complete retail order fidelity.

**Evidence.** No original executable was examined in this pass, so there is
no new EXE fingerprint or instruction-address claim. Blizzard's Unit Commands
and SCV guides establish hold without pursuit, movement without retaliation,
patrol resumption and ground patrols' air-target exception, and repair eligibility.
Stargus's pinned race `units.lua`, SCV script and `icons.lua` establish the
command icons, hotkeys and a one-tile repair range. PyMS `Data/Icons.txt` row
234 names zero-based native command-icon frame 233 as Return Resources.
Exact source URLs and revisions are in `REFERENCES.md`.

**Confirmed in the reference implementation, not independently EXE-verified:**
OpenBW `bwgame.h` at `4b046d5f65302b10cb0a745f0fecd37ec85b20a8`
(SHA-256 `5ee316ca2c008c9252f7fde7444ca5dc7f35440549be2576dc37fa228fb31ae6`),
`order_Repair`, `order_ReturnMinerals`, `order_Patrol`, and unit initialization:

- Repair requires a completed Terran mechanical target. Repair HP uses the
  construction rate at 24 Hz. With max HP expressed in 1/256 points, the rate
  is `(max - max/10 + build_time - 256) / build_time`; zero rate or zero build
  time uses 256. The target's mineral/gas costs determine a periodic debit
  using a factor of three, rather than a flat one-resource-per-HP charge.
  The timer is debited at zero and decremented on subsequent frames.
- Our Vulture fixture (80 HP, 450 frames, 75 minerals) gains 41/256 HP per
  reference frame, pays a mineral on frame one and every 20 frames thereafter,
  and repairing from 40 to 80 HP spends 13 minerals. An initial test expectation
  of 40/256 was disproven by logging the integer formula: rounding gives 41.
  Wraiths gain 31/256 at their 900-frame build time; two repairers contribute
  independently and each pays its own resource debit.
- Return Minerals/Gas honors a specified active depot or searches for one,
  delivers the carried resource and schedules harvesting again. We retain an
  existing resource target across explicit return, and can deliver even after
  Stop has discarded that target. An absent/destroyed depot preserves cargo.

**Implementation consequence.** Orders run through existing tic commands and
the ordinary Doom-style mobj thinker; there is no parallel order ticker or
object store. A one-point `TC_PATH` with `WP_BACKTRACK` expands at execution to
the clicked cell and each unit's own starting cell. `TC_ATTACK` without a
target ID becomes a one-point `WP_ONCE` route; a stale nonzero target ID cannot
become attack-move. Combat preserves the route and resumes it after pursuit.
Hold uses a checksummed unit flag. Repair uses the existing pending-order
target/timer and fractional damage remainder, and the compiled SCV AlmostBuilt
work animation. Ordinary Stop cancels it; spells, boarding, merging and siege
orders discard previous routes. Rejected move/attack commands preserve Hold.

Return Cargo shares the existing harvesting lifecycle. Returning is processed
before requiring a valid resource vent; only resuming harvest needs that vent.
SC depots must belong to the worker's owner. Right-click returns to the clicked
depot; damaged Terran mechanical targets instead accept SCV repair, except a
Refinery whose contextual command remains Gather. Explicit Repair works there.
Repair cannot convert a damaged Bunker click into boarding. Move and ground
right-click do not acquire or retaliate against enemies during travel.

**Remaining approximations/unknowns.** Repair currently uses Stargus's one-tile
reach, with our existing building footprints. OpenBW uses five pixels between
native collision bounds; placement dimensions and engine radii are not those
bounds, so substituting a tuned radius would be unjustified. Native repair
startup/turning frame timing, gathering-slot arbitration, acquisition ranges,
unarmed patrol fleeing, sub-cell patrol endpoints, and shift-order queues are
not implemented by this pass. With no remembered field, Return Cargo finishes
idle rather than searching for a new resource. Retry timing for a missing depot
uses the shared thinker, not OpenBW's 75-frame retry timer. The Return Cargo
button uses native frame 233 in the spare second-row slot; its precise retail
button replacement rules remain unverified. No new PNG assets are introduced.

**Reproduce:** `make -j4 build/bin/tests/starcraft/test_orders
build/bin/tests/starcraft/test_mining build/bin/tests/starcraft/test_gameplay`,
then run those binaries with `SDL_VIDEODRIVER=dummy`. The tests cover combat
interruption/resumption, two patrol legs, unarmed air patrol, forbidden air
pursuit, repair eligibility/debits/fractions/multiple SCVs, target removal,
explicit depot selection, missing-depot cargo retention and mining resumption.
The gameplay test drives the native command card and world clicks and writes
`/private/tmp/starcraft-core-orders.bmp` for visual inspection.

Verification completed: `make -j4 all`; all 16 StarCraft and 41 Warcraft II
quick regressions (including loopback menu/multiplayer checks); StarCraft's AI
soak; Dark Colony's `test_combat_and_harvest`; and both per-game `--check` smoke
tests passed. All test runs used the dummy SDL driver. The rendered command
card was inspected: all five Marine order icons occupy their expected slots.
Two existing unused-helper warnings in `test_mission.c` are unchanged.

## Completeness recheck (2026-10-11)

The [current source/regression audit](BLIZZARD_COMPLETENESS_AUDIT.md#starcraft)
supersedes older broad status statements while preserving their evidence below.
No new executable analysis or fingerprint is claimed. Confirmed source gaps
include core orders, six base abilities, full mobile transports and Nydus,
selectable construction sites, partial trigger/IScript/AI execution,
save/load/options and gameplay audio. Per-player CHK upgrade/technology
initialization has since been implemented for supported CHK revisions. The
current UI offers Campaign and Melee only; it does not select explicit UMS.
Campaign rules are applied as an approximation from OpenBW's default setup
values and the real campaign UPGR/PTEC sections. Offline custom Melee is
represented, while network UMS is not. Exact retail semantics remain
unverified.
`game_info.sound` is unset; sound event calls alone do not implement playback.
UPGR/PUPx/PTEC/PTEx restrictions remain distinct from cost patches and PUNI;
their base rows are now decoded, while PUPx upgrade rows 47–61 remain outside
the runtime upgrade catalog. `p_trig.c` silently skips unhandled actions and uses movement orders for
Move Unit; these require semantic tests before campaign completion claims.

Corrections: Shield Battery recharge, Zerg tiers, add-on research and selected
caster AI already exist. Bunker boarding code also accepts other capacity-bearing
units under Bunker restrictions, so transport is **partial**, not wholly absent.
Stargus itself comments out converted trigger logic and skips per-player tech
chunks; matching it is insufficient. The audit records exact code/reference
paths, remaining unknowns, test commands and prioritized completion work.

## 2026-10-11: moving SCV engine glow

**Confirmed from retail assets.** The original disc's `scripts/iscript.bin`
(SHA-256 `e62ecef8b5f7785d937c3125b90d1164fdc09db6c0cd6ef5d0e5d0761bafd0ca`)
defines `SCVWalking` as `playfram 0`, `imgol 249 0 0`, `setvertpos 0`, then
the normal loop. Image 249 is `thingy/tscGlow.grp` in `images.dat` (SHA-256
`03f596ed97f47ec7278af3633d73717ecbc59f729d99456a0a6df46be220e7e0`):
with 755 rows of 38 bytes, its `gfx_turns` at `4*755+249` is 1, draw function
at `8*755+249` is 9, and remapping at `9*755+249` is 1. Stargus's pinned
`doc/iscript.txt` labels its image script `Engines_GlowHeaderInit`, which
alternates `engset 0; wait 1` and `engset 1; wait 1` at 24 Hz. The retail
`unit/thingy/tscglow.grp` (SHA-256
`f083b78855434679dac1a4fe6f68ab16db76e22bd1d36103c18de08eeb16e7d9`)
has 68 pictures on a 72×72 canvas, four 17-facing sets. The parent SCV GRP
has 51 pictures, so the two glow phases are sets 0 and 3. Decoded glow
indices are at most 46.

**Confirmed lookup; inferred executable selection.** The Badlands
`tileset/badlands/ofire.pcx` (SHA-256
`841335964db2d3d186c4118587191576102af221adfb4f770390d5e75ae63276`)
is 256×63 indexed pixels. Stargus's palette notes identify it as a PCX2D
source-over-destination lookup. Source index 1 uses row 0 (the identity row),
source index 6 over destination index 64 gives 86, and source index 46 over
64 gives 63. Index 0 leaves the destination unchanged. The engine now loads
the active tileset's table, selects a phase per walking SCV, uses the SCV's
facing and the GRP's native crop pivot, and blends against the existing world
pixel. It hides the attachment when the walking state ends. The exact retail
EXE instruction that maps draw-function 9/remapping 1 to `ofire.pcx` was not
disassembled; that association is inferred from the DAT flags, asset shape,
and Stargus documentation. Other native remapping modes remain unknown.

Reproduce with `env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_gameplay`;
it writes `/private/tmp/starcraft-scv-glow.bmp` with the moving SCV, checks
both animation phases over a fixed background, and checks that the idle pose
does not emit the glow. The orange exhaust also appears beneath moving SCVs
in the user-provided retail screenshot from 2026-10-11.

Investigated 2026-10-08. This is the original StarCraft disc, not a Brood War
installation. No executable disassembly was used for the initial catalog.
Do not infer original executable behavior from the sandbox's engine behavior.

For the consolidated byte-level specification, lookup formulas, all 54 unit
columns, adapter limits and unresolved audit findings, read
[StarCraft classic format reference](SC_FORMATS.md). This file remains the
investigation journal and input fingerprint record. The initial implementation
sections describe commit `a23c42d`; later work should append dated findings
rather than silently treating these limits as permanent.

## Reproducible inputs

SHA-256 fingerprints:

| Local input | SHA-256 |
| --- | --- |
| `data/STARCRAFT/StarCraft.iso` | `4f7455c8ea55ca3b7d49209bc25cf9edb62f40a7e06015701159ae47cbd0033b` |
| `disc/INSTALL.EXE` | `ba155a30ca11a57a2ea917cb4f25715f79bee7397ebb16db4816e7725395e58d` |
| `install/files/stardat.mpq` | `4a503190f79289d827bb7ea99f06b8b9f18a120e360f8442e10933939eafb525` |
| `install/files/starcraft.exe` | `16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5` |

`bsdtar` extracts the ISO unchanged to `disc/`. Its `INSTALL.EXE` contains an
MPQ. The C `sc_import` tool uses StormLib with Stargus's listfile, extended
with the installer `files\` prefix. Enumeration extracts 782 installer
members, then 2,897 members from `files/stardat.mpq`, with zero extraction
failures. Unknown member names are retained as supplied by StormLib.
Output paths are lowercase and separator-normalized, with traversal rejected.
Fonts are in `install/files/font/`; most runtime assets are in `native/`.
The extraction retains all entries, including sounds, maps, movies, EXEs,
and files the initial implementation does not yet consume.

```
make starcraft-unpack
make build/sc_catalog
build/sc_catalog data/STARCRAFT/native > /tmp/sc-units.inc
cmp /tmp/sc-units.inc games/starcraft/units.inc
make test-starcraft
```

### Verified post-import layout (2026-12-13)

The root `INSTALL.EXE` and `disc/INSTALL.EXE` were byte-identical
(601,389,682 bytes each). Before cleanup, a read-only StormLib comparison
using the importer's listfiles matched all 782 installer members against
`install/` and all 2,897 game members against `native/`. Each of the 62 SCM
archives contained a `staredit/scenario.chk` identical to its copy in
`maps/`. The archives contain additional entries. For example,
`(2)challenger.scm` has three entries and only the CHK is extracted.

#### Paths to keep under `data/STARCRAFT/`

- `native/` and `install/` supply the two search paths in `sc_asset_path`.
  The latter includes campaigns, music and movies. The font loader opens
  `install/files/font/` directly. Keep `install/files/starcraft.exe` for
  executable research.
- `install/multimaps/` supplies the source archives for `make starcraft-maps`,
  also run by `make starcraft`, `make test-starcraft` and `make test`.
  The runtime opens the extracted scenarios under `maps/`.
- `demo1.ortsdemo` is the engine's attract demo.

Neither installer copy, the staged `disc/` tree, `install/setupdat/` nor
`install/files/stardat.mpq` is needed to play or test this layout. A fresh
`make starcraft-unpack` requires the original ISO. To check a fresh import,
run the commands above and compare the SHA-256 values before discarding
the staging files.

## Confirmed: UI assets and layout are external

The MPQ contains `rez/glumain.bin`, `rez/gamemenu.bin`, `rez/statdata.bin`,
`rez/statbtnt.bin`, `rez/statport.bin`, `rez/minimap.bin`, `rez/stat_f10.bin`,
and many more dialog resources. They are not IScript bytecode despite sharing
`.bin`. The original classic dialog record is 86 bytes. PyMS's independent
format definition and the retail bytes agree:

| Byte offset | Value |
| --- | --- |
| 0 | next control, u32 file offset |
| 4, 6 | x, y, u16 relative to dialog origin |
| 12, 14 | width, height, u16 |
| 20 | NUL-terminated text/path, u32 file offset |
| 24 | flags, u32 |
| 32 | identifier, u16 |
| 34 | control type, u32 |
| 54..60 | responsive rectangle, four u16 values |
| 66 | first child for root; SMK descriptor for a control |
| 70, 72 | text origin offset, u16 |

Flags include visible 8, disabled 2, hotkey prefixes 0x100/0x200, font
selection and text alignment. Text uses embedded color controls. The loader
retains hotkeys and highlighted spans and strips nonprinting color bytes.
The initial shared-menu adapter uses the visual bounding rectangle for input;
precise responsive subrectangles are not yet applied.

A SMK descriptor is 30 bytes: next overlay u32 at 0, flags u16 at 4, path
u32 at 10, and x/y u16 at 18/20. Flag 4 repeats and flag 8 restricts an
overlay to hover. Normal and hover files are layered; replacing the whole
normal movie with its smaller hover overlay was an incorrect early approach.
The movies retain each frame's palette and native dimensions/timing.

`glumain.bin` has ten controls. Single Player is id 3 at (0,0), 320x190,
with text offset (150,111); its hover overlay is at (46,66). Multiplayer is
id 4, type 14, at (78,190), 283x178. Campaign Editor is id 5 at (375,104).
Exit is id 2. Main menu background is `glue/palmm/backgnd.pcx`.
No invented logo or catalog buttons are inserted into this screen. Single
Player deliberately launches the catalog.

**Correction (2026-10-08):** id 4 opens the shared engine TCP lobby described
in "Multiplayer lobby" below. Retail connection dialogs are not used. The
remaining main-menu actions still open the unavailable dialog.

Native HUD geometry, after adding parent offsets:

- minimap (6,348), 128x128;
- nine command slots, first (505,358), 36x34;
- portrait (413,410), 60x56;
- Menu button (416,388), 64x20;
- selection dialog origin (138,388), 270x92.

`game/tconsole.pcx` supplies the full console. `dlgs/terran.grp` contains
widget artwork, including authored pressed states; `dlgs/tile.grp` supplies
nine dialog frame tiles. Compressed and raw GRPs both occur. Duplicate raw
frame offsets contribute once to the payload size, matching Stargus's
raw-layout discriminator. Button three-part frame indices 115..117 and
118..120 are documented by PyMS. The game uses these through shared menu
items and draw callbacks, not a separate menu responder or application loop.

Stargus's `scripts/guichan.lua` manually places animated buttons at different
coordinates (for example Single Player at 100,50). `UIConsole.cpp` slices
PCX graphics; it is not a native BIN layout decoder. The initial assumption
that Stargus already reproduced all original BIN layouts was disproven.
The executable still supplies control actions and gameplay-dependent state;
external layout is not a complete UI implementation. Warcraft II in this repo
also reads external dialog records from REZDAT.WAR, with some strings/resources
in its EXE; the distinction is not simply “StarCraft files versus Warcraft EXE.”

## Confirmed: fonts and palette indirection

`FONT` header bytes 4..7 give low/high glyph, maximum width/height, followed
by u32 glyph offsets. Each glyph begins width,height,x,y bytes. Payload byte
high five bits skip pixels, low three select ink; ink zero is transparent.
Treating ink zero as opaque produced magenta fringes and was corrected.
`glue/palmm/tfont.pcx` and `game/tfontgam.pcx` supply the actual font ramps.

Player colors remap indices 8..15 through eight-pixel rows of `game/tunit.pcx`.
Command images use the first 16 pixels of `unit/cmdbtns/ticon.pcx` as their
palette, not the console's embedded palette. Full-health wireframes remap
192/193 from twire pixels 3/4, 208..211 from pixel 1, and 216..219 from pixels
0/1/18/10. These are the Stargus author's published mappings, verified against
our extracted ramp pixels. Damaged-section randomization is not implemented.

## Confirmed: unit image chain and terrain

Classic table sizes in this disc are units 19,192, flingy 2,760, sprites 2,081,
and images 28,690 bytes. All 228 units follow units.graphics -> flingy.sprite
-> sprites.image -> images.grp -> images.tbl path, prefixed with `unit/`.
Shared images alias one engine-owned sheet; all 228 unit entries are retained,
including heroes, subunits, unused slots, resources, doors and map objects.
The result has 148 unique GRPs and 7,667 original physical frames.

The first 772 bytes of classic sprites.dat are **386** u16 image indices.
Stargus's expanded-table formula yields 353 for this classic file and wrongly
rejects door sprite IDs 381..385. The verified classic size has an explicit
386-entry image span. No interpretation of the remaining classic sprite
columns is claimed by this loader.

GRPs have six-byte headers and eight-byte cropped-frame descriptors. Crops,
pivots, RLE skip/repeat/literal runs, and every physical frame are retained.
Directional sets store 17 facings north through south clockwise. Shared
renderer slots run counterclockwise, with the other half mirrored. This is
sprite lookup, not a world-coordinate flip. Native unit subunit1 references
and images.dat special-overlay LOL offsets compose tank/Goliath turrets.

IScript Init/StarEditInit and Walking visual paths compile to shared states:
frame changes, waits, unconditional jumps, calls/returns. Conditional branches
are skipped, not evaluated. Only the bounded visual path is supported, not
the complete original VM or spawned effects. The adapter assumes
24 Hz for wait conversion to the engine's 30 Hz; this was not established by
a retail timing trace. The current import logs next-free state index 1,322
(including the reserved zero slot in that span). Missing visual paths retain
the first frame.
Shadows, construction/damage overlays, some special image draw modes, combat,
and exact original randomized animation behavior remain unimplemented.

Badlands WPE supplies RGBx colors. CV5 groups have 52-byte records and their
16 megatile references begin at byte 20. VX4 contains sixteen u16 minitile
references per 32x32 tile, with bit zero indicating horizontal reflection;
VR4 stores 8x8 indexed pixels. The extracted tileset decodes 4,844 megatiles.

## Explicit sandbox behavior and verification

The authored 128x128 catalog places every unit slot at native Y-down pixel
coordinates `(192 + column*240, 192 + row*240)`, 16 columns. Dirt is CV5 group
2. All cells are explored and visible. This layout and the common mobile
speed of three grid cells/sec are sandbox choices, not reverse-engineered
retail behavior. HP, costs, dimensions, flags and portrait IDs are generated
once into committed C literals; runtime balance does not depend on DAT tables.

Build uses `RTS_WORLD_Y_UP=0`, exactly as Warcraft II. No shared coordinate or
framebuffer transformation was changed. Navigation, thinker movement,
selection and menu input all use shared engine facilities. Original native
portraits follow units.portrait -> portdata.dat idle -> portdata.tbl, with the
first authored numbered `.smk` variant. Random talking/idle variation is not
implemented. The HUD currently uses the Terran console for the catalog.

`make test-starcraft` verifies 228 actors, all image references, the classic
sprite chain, decoded frame counts, malformed GRP/BIN rejection, representative
north/east/south/west facing/mirror relationships, movement toward increasing
native X/Y, full catalog visibility, native menu/HUD rectangles and selected
portrait availability. It saves main-menu, Marine, building and pause BMPs
under `/private/tmp/`. The visual review also checks palette remapping.

This is a basic catalog sandbox. Economy, combat, missions, saves, multiplayer,
intro playback, full retail resource/selection states, and race switching are
not implemented. Imported files remain available for that subsequent work.

**Correction (2026-10-08):** the catalog map is still that sandbox. Campaign
and melee CHK maps now run triggers, shared combat and economy, a computer
build order, supply, and a victory/defeat screen. See "Campaign triggers and
results" below. Multiplayer is the shared TCP lobby, not a retail Battle.net
dialog. The paragraph above records the earlier limit.

## Documentation audit (2026-10-08)

The detailed [format reference](SC_FORMATS.md) was checked against the pinned
schemas, current C readers and local data. Additional findings:

- **Confirmed locally:** unfiltered file counts remain 782 installer and 2,897
  native members. Ordinary `rg --files` reports only 771 installer files due
  to ignore rules; use `--hidden --no-ignore` for inventory counts.
- **Confirmed locally:** portdata.dat is 1,080 bytes, giving 90 classic portrait
  entries. Badlands has 1,665 CV5 groups, 4,844 VX4 megatiles and 26,247 VR4
  minitiles. The full 54-column units layout sums to 19,192 classic bytes;
  adding the three expanded byte columns gives the reference's 19,876 bytes.
- **Implementation limitation:** `race` in the imported unit struct is the
  original editor group bitfield and `orders` is the right-click action byte.
  These are not a race enum and complete order program respectively.
- **Disproven overstatement:** “branches supported” is too broad for IScript.
  Only unconditional jumps and calls/returns are followed; conditional jumps
  are skipped, and waitrand deterministically uses its first bound. The earlier
  summary is corrected above.
- **Correction to the earlier IScript audit:** the current table already has
  lengths 2, 1 and 4 for opcodes 0x3f, 0x41 and 0x42, matching PyMS and
  Stargus. The earlier note misread those entries as zero; see
  [SC_FORMATS.md](SC_FORMATS.md#6-iscript-animation-bin). A full opcode audit
  is still needed before claiming general animation correctness.
- **Unknown retail behavior:** exact timing, callback semantics, virtual-key
  mapping, damaged wireframe randomization and hover movie restart behavior
  have not been traced in STARCRAFT.EXE. Existing data and visual tests cannot
  substitute for that evidence.

No runtime code was changed by this documentation audit.

## Native CHK terrain and placements (2026-10-08)

**Confirmed cause of the repeated terrain screenshot:** the initial default
`catalog` never read a map. It allocated 128x128 cells and assigned
`32 + (linear_index % 16)` everywhere. Temporary loader diagnostics reproduced
IDs 32, 33, 34 at the beginning of every row. CV5/VX4/VR4 pixel composition was
already correct; changing its stride, palette, or flip direction would have
been a compensating error. The catalog remains an explicit inspection mode.
Single Player and the default check now load Terran 01's extracted CHK.

No executable was disassembled for this change; executable/MPQ fingerprints
are above. Additional SHA-256 inputs:

| Input under `data/STARCRAFT/` | SHA-256 |
| --- | --- |
| `install/campaign/terran/terran01/staredit/scenario.chk` | `4b0e5009c4ae80cfb4cb13ede30842db0aa05bb3be2eedad695fb093fa5786f6` |
| `native/tileset/badlands.cv5` | `b417ddd4523461159fce5357462bb2c9fe5c6f4536b10e0ddd1bdc84c56ae3ee` |
| `native/tileset/badlands.vx4` | `270663f0c17589b61193bdd0fb8a3e9bdac0931f9e92ee3e76373ed3423bd9ec` |
| `native/tileset/badlands.vr4` | `e3e96586ad1dca3678f0d0a0132e7c454b5c701e3dfd2299c93fcc45f036aaa7` |
| `native/tileset/badlands.vf4` | `7bfa246f2bc9e8d9cc1323c968fb0a74c9ab7c7abe41daf110ad82fe05090d89` |
| `native/tileset/badlands.wpe` | `37736f2f738384e0668d7ff8bd658e540d02138e00f660d59b75fb5c5cb5a3ea` |

**Confirmed format chain:** Stargus `src/Chk.cpp` reads `DIM ` as two u16s,
`ERA ` as the tileset selector, and `MTXM` as width*height row-major u16 CV5
indices. Its `TilesetHub.cpp`, `MegaTile.cpp` and Kaitai terrain schemas agree
with the local data. For MTXM value t, read CV5 at
`(t >> 4)*52 + 20 + (t & 15)*2` to obtain the VX4/VF4 megatile index. Both
VX4 and VF4 have 32-byte records; VF4 bit 0 marks each 8x8 minitile walkable.
Do not substitute the editor's `ISOM` or `TILE` chunk for runtime `MTXM`.

PyMS `CHKSectionERA.py` corroborates the low-three-bit tileset selector and
uses native basename `ice` for ERA 6; Stargus's CHK converter calls that era
`arctic`. This disc only supplies eras 0..4, so expansion terrain remains
unverified. The loader selects all terrain resources and the WPE palette from
ERA rather than hardcoding Badlands.

`UNIT` records are 36 bytes: pixel x/y at +4/+6, unit ID +8, valid property
bits +14, owner +16, HP percentage +17. IDs remain native and convert to
engine type ID +1 only when spawning. ID 214 is a start location, not an
actor. OWNR value 6 chooses the local human player. `THG2` records are ten
bytes: ID +0, pixel x/y +2/+4, owner +6, flags +8. PyMS's `CHKSectionTHG2.py`
distinguishes sprite records (flag 0x1000, ID indexes sprites.dat) from unit
records (ID indexes units.dat). Non-sprite THG2 records therefore spawn
ordinary actors; sprite records use the existing level decoration renderer.
GRP crop pivots minus pixel remainders preserve placement within a 32px cell.
Native records are kept in one level-owned blob, released by P_FreeLevel.

Terran 01: 64x64 Badlands, MTXM payload at CHK offset 1158, 8,192 bytes,
1,134 distinct tile references, 49 UNIT records including three starts,
46 actors, and 20 sprite doodads. The human is owner 1, starting at pixel
(128,176), grid (4,5.5). All coordinates stay top-left/Y-down.

Focused native-data verification:

| Map | Dimensions | Tileset | Distinct MTXM IDs | Actors including THG2 | Sprite doodads |
| --- | --- | --- | --- | --- | --- |
| Terran 01 | 64x64 | badlands | 1134 | 46 | 20 |
| Terran 04 | 128x128 | install | 1040 | 120 | 10 |
| Terran 05 | 96x96 | badlands | 1498 | 168 | 14 |
| Zerg 01 | 64x64 | jungle | 810 | 99 | 47 |
| Terran tutorial | 64x64 | platform | 856 | 44 | 16 |
| Zerg 03 | 64x96 | ashworld | 1034 | 129 | 18 |

`test_map` compares every MTXM value, each referenced tile's pixels (including
both flip branches), WPE colors, wholly unwalkable VF4 cells, unit types,
owners, exact fixed-point positions and camera coordinates. It rejects bad
chunk spans, missing MTXM, invalid dimensions and out-of-range tile IDs, and
accepts reordered/unknown chunks. The existing catalog test still checks all
228 unit slots. Reproduce with:

```sh
make
make test-starcraft
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check
env SDL_VIDEODRIVER=dummy build/bin/starcraft \
  --map install/campaign/terran/terran01/staredit/scenario.chk \
  --screenshot /private/tmp/starcraft-terran01.bmp
```

Verification completed: `make` and `make test-starcraft` pass, and all 35
extracted campaign CHKs pass `--check` without sprite-load warnings. The map
test saves `/private/tmp/starcraft-terran01-terrain.bmp`, a 2048x2048 terrain
and sprite-doodad overview without fog or actors. Visual inspection confirmed
continuous native road/cliff/river boundaries and authored bridge tiles;
the ordinary gameplay screenshot also preserves the native player start.

**Explicit engine limits, not claimed retail fidelity:** pathing remains at
32px resolution, with a cell blocked only when all sixteen VF4 minitiles are
unwalkable; mixed cliff/ramp cells need finer pathing. Sprite doodads currently
show their first GRP frame, without IScript animation or enabled/disabled
state evaluation. Creep, doodad special effects, mission triggers, rescue
rules/alliances, resource amounts, shields/energy and full campaign startup
are not implemented. Native UNIT placements are the initial map records;
triggers can change the retail opening state. Fog uses the existing engine
sight rules. SCM/SCX archives still require the existing import tool to extract
`staredit/scenario.chk`; no runtime MPQ dependency was introduced. These
limitations supersede the earlier catalog-only status without asserting that
loading a campaign map makes its mission playable.

## Shared gameplay and single-player flow (2026-10-08)

This section supersedes the initial inspection-only limitations above for basic
orders, harvesting, construction, training and front-end navigation. No new
retail executable disassembly or execution was performed; the executable
fingerprint remains `16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5`.

Additional SHA-256 inputs:

- `native/arr/units.dat`: `dc7b8b59bb14a3ba67829926ad50e8d363032a351299e5087f790ed09616619d`.
- `native/arr/weapons.dat`: `03551df8800a01ec1e99e3648ece6deb83c054588f52967ba76c1d85c92be461`.
- `install/rez/glucmpgn.bin`: `4f10cfbf9444c04be74de9cab223f46254ae76bd8cca99c1484af4c6550fa472`.
- `install/campaign/terran/terran01/staredit/scenario.chk`:
  `4b0e5009c4ae80cfb4cb13ede30842db0aa05bb3be2eedad695fb093fa5786f6`.

### Confirmed asset data

Stargus `src/kaitai/units_dat.ksy` defines the ground weapon in column 17,
build time in column 42 and worker/depot flags at `0x8`/`0x1000`. The weapons
file is 42 bytes per logical record, stored as parallel columns. With N records,
maximum range is u32 at `13*N + 4*id`, damage u16 at `28*N + 2*id`, and cooldown
u8 at `32*N + id`. Marine: 6 damage, 128 pixels, 15 frames; SCV: 5 damage,
10 pixels, 15 frames. Build/cooldown frame counts convert at 24 Hz, following
the existing visual compiler and Stargus `UnitsConverter.cpp`. These values
are extracted offline into `units.inc`, never loaded as runtime balance.
The engine's cell-footprint range rounds pixel ranges up to whole cells.

Stargus worker scripts specify an eight-unit cargo capacity for minerals and
gas. Native CHK UNIT resources are u32 at record +20; minerals are native types
176..178 and geysers 188. Refineries, extractors and assimilators are types
110, 149 and 157. The shared construction path replaces the geyser object,
retains its resource amount and transfers the vent to the completed building.
Raw geysers cannot be gathered. Exhausted mineral patches release their occupied
cells through ordinary deferred mobj removal. Gas buildings remain in place.

Terran 01 has 46 spawned objects. TRIG record 3 starts with condition type 12
(elapsed time), comparator 0 (at least), amount 0. Its Set Resources action is
type 26, player 1, amount 40, resource type 0 (minerals), modifier 7 (set).
The loader applies only direct-player Set Resources actions in unconditional
or zero-elapsed-time initialization triggers. This is not a general trigger
interpreter. The earlier assumption that an empty economy hook implied no
starting economy data is disproven.

The missing campaign dialog is in **install**, not native: `rez/glucmpgn.bin`.
Native assets retain precedence; asset lookup falls back to the installer tree.
The sequence now exposes Registry (`glulogin.bin`), New ID (`glunewch.bin`),
episode selection (`glucmpgn.bin`) and briefing (`glurdyt.bin`) before Start.
Registry names currently last for the session. Saved/custom games are not
implemented. Episode buttons choose their first CHK. The briefing currently
uses the Terran layout; race-specific layouts and playback remain work to do.

MBRF uses 2400-byte records, 16 20-byte conditions and 64 32-byte actions.
Action type is +26 and string ID +4; STR offsets are one-based u16 table entries.
Action 4 supplies objectives and action 8 transmission text. Terran 01's string
13 is Find Raynor / Build a Barracks / Train 10 Marines; strings 15, 16, 17 are
the three transmissions. Text is scrollable; Replay resets its scroll.
Portrait/voice timing, episode title cards and tutorial branching are not yet
played by a briefing interpreter.

Dialog flag `0x10` enables the responsive bounds at +54..60. They are
inclusive left, top, right, bottom (corrected 2026-10-09; an earlier reading
took the latter pair as an extent, which let Start reach 39px over Cancel). Example: briefing Start control 13 has artwork `(417,240,217,240)`,
response `(18,39,202,160)`, text offset `(60,140)`. Using artwork bounds for
hit testing lets Start intercept Cancel. The shared menu now has independent
hit bounds. Newlines in campaign labels must survive decoding. Explicit text
offsets are honored directly rather than adding whole-artwork centering again;
this interpretation is supported by the readable asset composition, but the
retail alignment routine has not been disassembled.

### Confirmed engine defects and implementation consequences

Terran 01's `OWNR` chunk identifies player slot 1 as the human (`consoleplayer`
is set to 1 from owner value 6). The shared single-player `D_PlayerIsHuman`
check previously treated only slot 0 as human. As a result, the generic AI
could assign economy orders to the local player's SCVs on this map. The check
now uses `consoleplayer` in single player and the network player range in
multiplayer. This corrects the observed immediate worker movement at startup.
The CHK `UNIT` records do not encode initial movement orders; workers remain
idle until the player orders them or game behavior gives them a target.

The Terran 01 `STR ` table also contains a `TIP` entry with the opening
selection instructions shown in the user-provided retail screenshot. The HUD
now finds that labeled string in the loaded map and displays it at startup.
The screenshot places the tip near logical screen coordinate (58, 190), which
is the HUD position used here. The precise retail trigger and lifetime for this
generic tip have not been established.

The retail multi-selection screenshot shows small green unit wireframes in the
selection panel. `unit/wirefram/wirefram.grp` has 228 64x64 frames, matching the
228 unit types, while `unit/cmdbtns/cmdicons.grp` has 365 36x34 command glyphs.
`rez/statdata.bin` includes twelve 33x34 selection slots at x=168, 204, 240,
276, 312 and 348, on rows y=396 and 433. The HUD now uses the unit's
`type_id - 1` wireframe frame for each small selection icon, lays the twelve
slots out left-to-right across those native positions, and keeps the command
glyph sheet for the command card. GRP frames store cropped pixels plus their
authored canvas offset; the GRP loader retains it on every frame, and shared
menu drawing applies it at native size or scales it with the frame canvas. This
keeps all GRP-backed menu pictures aligned, including command glyphs in their
36x34 slots and scaled wireframes in the selection list. A single selection
continues to use the full-size native wireframe and stats.

The console item covers 640x480. Temporary diagnostic output demonstrated
`world click consumed=1` with its original settings and `=0` with decorative
pass-through enabled. This was an input dispatch defect, not a sprite definition
or pathfinder defect. A shared menu flag fixes world clicks while retaining the
full native console image. Regression coverage includes actual selection and
right-click command dispatch through the HUD and world responders.

Combat uses ordinary `A_Look`/`A_Chase`/`A_Attack` state actions and the shared
thinker loop, consistent with Doom `p_mobj.c`'s entry-action and spawn contracts.
IScript GroundAttackInit (header slot 2) supplies visual frames. Finite attack
paths return to standing; damage currently occurs on the entry action rather
than interpreting IScript weapon opcodes. Native ground weapon damage/range/
cooldowns are available; independent air weapons, turret weapon routing,
projectiles, armor/shields, spells and many faction rules remain incomplete.
Movement retains the previously explicit three-cells/second engine pacing.

Construction and training use engine product queues, multi-resource payment,
prerequisites, footprint reservations and ordinary mobj spawning. Worker builds
must reach a free perimeter cell before the timer advances. The approach helper
is also used by Warcraft II harvesting, repair, transport and building callers.
Construction art/staged hit points and race-specific worker consumption/release
are not implemented by this shared queue path. Add-ons, hangars and research
leave the queue through the game's release hook (see Unit mechanics below).
Command cards cover worker structures, Terran and Protoss production and the
Zerg morphs (see below). These are
explicit engine capabilities, not claims of complete retail gameplay fidelity.

The initial sprite load already owns all 228 DAT slots. Reloading it after each
production would append another catalog and reset every object's state. Repeated
`R_InitSprites` now reuses the complete cache; a regression checks both count and
state preservation.

### Fog: shared semantics, unverified retail geometry

StarCraft and DC both need unexplored, explored and currently visible regions.
That does not establish identical retail visibility algorithms. The DC native
ray table ends at radius 10, while StarCraft DAT sight reaches 11; its old use
silently granted those units **no sight**. StarCraft now uses the engine radial
FOV path already used by Warcraft II, selected through game data, and retains
its full DAT radius. DC keeps its verified native ray/terrain rules. StarCraft
height, cliff and detector/cloak rules remain unverified. The catalog alone
intentionally reveals the whole map.

**Rendering correction (2026-10-08):** StarCraft had no `draw_fog` callback, so
the driver selected `R_DrawFogTiles`, whose procedural corner masks make
hard-edged tile transitions. The user-provided retail StarCraft screenshot
shows softly interpolated visibility boundaries over explored terrain. As
requested, StarCraft now selects the same `R_DrawFog` compositor used by Dark
Colony. This changes only rendering: StarCraft's sight bits and radial sight
rules remain in place. The screenshot supports the requested soft appearance;
it does not establish that retail StarCraft uses Dark Colony's exact
brightness samples, interpolation, or vision geometry. Those retail details
remain unverified pending executable evidence.

`R_DrawMinimapFog` applies shared visibility and palette darkening to each game's
native minimap terrain before markers. Unexplored is black, explored is dim,
visible is unchanged. Existing `P_VisibleToPlayer` suppresses hidden unit markers.
SC previously drew every marker and all terrain. WC2 previously masked shroud
but left explored terrain fully bright; it now dims explored terrain too. DC
uses the shared palette quantization instead of its separate RGB formula.
The pass converts menu coordinates and clipping to framebuffer pixels before
shading. A temporary diagnostic printed `scale=2 rect=6,348 128x128
screen=1280x960`: applying those logical coordinates directly to the framebuffer
left the minimap unshaded. The regression now checks every pixel in 2x blocks
as well as the unscaled output.
Stargus also explicitly configures minimap fog in `scripts/stratagus.lua`, but
its opacity values are not taken as evidence of Blizzard's renderer.

### Reproduce

```
make build/sc_catalog
build/sc_catalog data/STARCRAFT/native > /private/tmp/sc-units.inc
cmp /private/tmp/sc-units.inc games/starcraft/units.inc
env SDL_VIDEODRIVER=dummy make test-starcraft
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check
env SDL_VIDEODRIVER=dummy build/bin/starcraft --screenshot /private/tmp/starcraft.bmp
env SDL_VIDEODRIVER=dummy build/bin/starcraft --map install/campaign/terran/terran01/staredit/scenario.chk --screenshot /private/tmp/starcraft-game.bmp
```

`test_play` checks hauling/depletion, refinery/gas, costs, worker approach and
construction, training, attack/move commands, radius-11 sight and minimap fog.
`test_native` checks the real input route, menu sequence, native briefing strings,
repeat sprite initialization and screenshots under `/private/tmp/starcraft-*`.
Shared `test_menu_items` covers decorative input and responsive rectangles;
`test_minimap_fog` covers shroud, dimming, visibility, clipping and bounds.

Verification: `make all`, all three StarCraft test executables, and 17 focused
Warcraft II / Dark Colony / 7th Legion / KKnD / Dark Reign regressions passed.
The broader suites also exposed Warcraft II navigation, Dark Colony Human01
corner movement and LAN/menu failures. The same failures were reproduced in
an untouched `git archive HEAD` checkout; they are not claimed as repaired here.

## Campaign triggers and results (2026-10-08)

Stargus `src/Chk.cpp` `SaveTrigger` writes each TRIG record out as a Lua
comment. It does not execute it. `scripts/stratagus.lua` `SinglePlayerTriggers`
instead ends a game when the local player has no units, or when
`GetNumOpponents` is zero. `scripts/menus/results.lua` is the victory, defeat
and draw screen; Continue leaves that screen. `scripts/campaigns/campaign.lua`
advances `campaign_position` after a victory. The Terran campaign list is the
tutorial followed by numbered maps 01 through 12.

**Confirmed:** every install campaign `scenario.chk` has zero action 41
(Set Next Scenario). The next mission is the next numbered file in that race's
campaign directory. `tutorial` is followed by `<race>01`. `<race>12` has no
successor. A custom string from action 41 is kept and preferred when that
path can be opened, but the retail campaign files do not contain one.

**Confirmed trigger record, from PyMS `FileFormats/TRG.py` and the CHK
reader:** 2400 bytes. Sixteen 20-byte conditions, then sixty-four 32-byte
actions at offset 320, four unused bytes at 2368, and a 28-byte execution
mask at 2372. A mask byte of 1 means the trigger runs for that group. Groups
are players 0–7, current 12, foes 13, allies 14, neutral 15, all 16, and
forces 1–4 at 17–20. Condition byte 15 is the type and byte 14 is the
comparison. Action byte 26 is the type and byte 27 is the modifier. Disabled
is flags bit 1. Comparisons used by the campaign files are 0 (at least),
1 (at most), 2 (switch set), 3 (switch cleared) and 10 (exactly). Resource
modifiers are 7 set, 8 add and 9 subtract. Transmission and Wait times are
milliseconds. Countdown and elapsed quantities are seconds.

**Confirmed outcome rule:** Victory (action 1) and Defeat (action 2) are
results for the local human, including when the trigger's mask is another
force. Terran 01's win runs for Force 2 and requires player 2 to command at
least ten Marines, one Barracks and Jim Raynor (unit 19). Its losses also run
for Force 2. Terran 05's loss condition counts Foes relative to that force and
still means the human lost. Draw (action 58) is the third result. A map that
contains a Victory action does not also end when one side is wiped. A map
with no Victory action uses the Stargus rule: the human loses with no units,
and wins when every opponent slot is empty. Opponent slots are OWNR 1, 2, 5
and 6, excluding the human and allies. Inactive (0), rescue (3) and neutral
(7) are not opponents. No opponent slots means a lone human does not win on
the first tick.

**Confirmed alliances:** FORC is 20 bytes. `force[8]` is at 0 and `flags[4]`
is at 16. Flag bit 2 (allied) writes `sight.allies` and sets `player_teams`.
Without `player_teams`, every computer enemy is treated as allied to the
others. Terran 01's force flags are all zero, so the human in slot 1 is not
allied with the computer in slot 4. Flag bit 8 (shared vision) does not by
itself ally the players. Rescue is neutral and does not receive the build AI.
OWNR 1 and 5 do. Run AI Script (actions 15 and 16) marks that player as a
computer only when the retail owner gate 0x489eb0 lets the script run (see
"Run AI Script gate and the utility interpreter", 2026-11-16). The retail AI
bytecode is executed only for the single-command utility scripts that need no
planner state.

**Confirmed UPRP:** 64 records of 20 bytes. Special-valid and data-valid are
u16s, then player, hit-point percent, shield percent, energy percent, resource
u32, hangar u16 and state u16. Applied bits are owner, hit points, invincible
(special bit 16 with state bit 16) and hallucination (special bit 8 with
state bit 8). Burrow, cloak, shields, energy, hangar and resource amounts are
stored and not simulated.

**Confirmed supply:** `units.dat` columns 45 and 46 are bytes in halves
(2 is one supply). The committed `SC_UNIT` rows carry both bytes. The cap is
200 supply, which is 400 halves. Queued training counts. A depot or command
center has no supply cost, so it can still be built at the cap. `units.inc`
gained these two columns; an older byte-for-byte `cmp` against a pre-supply
`units.inc` no longer applies.

**Inferred presentation:** Pause and Unpause (actions 5 and 6) are ignored.
The shared pause flag skips both the world tick and the mission tick, so an
Unpause inside a trigger could never run. Leaderboard actions and doodad
state are ignored. Transmission text is shown; its WAV is not played.
Center View requests a camera move, which the driver applies after the
mission tick. Objectives replace the map's start tip on the HUD. Minerals,
gas and supply are the resource line.

Zerg production morphs in place (`games/starcraft/p_zerg.c`, `p_prod.c`).
A Hatchery, Lair or Hive grows a larva every 342 frames up to three; each
larva is its own producer. An order turns it into an Egg (units.dat 36) that
carries the order, reserves its supply and hatches into the unit, two for
units with flag 0x400 (Zergling, Scourge) at one price. A killed egg loses
the order. A Mutalisk becomes a Cocoon and then a Guardian. Hatchery to
Lair to Hive, Spire to Greater Spire and Creep Colony to Sunken or Spore
Colony morph the building itself: it works and counts as the old type until
the morph ends, then keeps its share of hit points. A Lair or Hive satisfies
"Hatchery" and a Greater Spire "Spire". The hatchery's command card shows
what its larvae can become and gives the order to a free larva.

Buildings with units.dat flag 0x20000 must stand wholly on creep and those
with 0x80000 must have their centre in one of the owner's psi fields. Creep
is a fixed radius of 10 cells around a Hatchery tier and 5 around a colony,
present at once and gone with its source; retail creep grows and recedes
tile by tile, and map-placed creep is not read. The psi field is OpenBW's
16 by 10 cell mask around a Pylon. A Protoss building outside power keeps
its order but does not release it until power returns. Creep is not drawn.
Nydus Canals can be built but do not transport.

The computer build order is a short race ladder (workers, supply, production
buildings, the first combat unit, gas), not the scenario's AI script.
Burrow is not simulated.

The result screen is a modal menu. Victory with a following campaign file
offers Continue, which opens that mission's briefing and then loads it.
Restart reloads the current map (`install/` kept relative to the data root,
an absolute path kept whole). Defeat offers Restart and Quit. Draw, the last
campaign mission, a multiplayer game, and a victory with no next file end
the session. Escape does not resume play. A multiplayer result hides Restart.

### Reproduce

```
make build/sc_catalog
build/sc_catalog data/STARCRAFT/native > games/starcraft/units.inc
env SDL_VIDEODRIVER=dummy make test-starcraft
```

`test_mission` checks one-shot Victory, a non-preserved resource add, melee
elimination, a lone player, Terran 01's starting minerals and alliances, the
200-supply cap, and numbered campaign advance. `test_play` still requires the
load-time mineral set of 40 before any mission tick.

## Multiplayer lobby (2026-10-08)

Superseded for the screen flow by "Native multiplayer screens (2026-10-09)"
below. The CHK list, SIDE, OWNR and melee-spawn notes in this section stay
in force. The paragraph that follows describes the previous front end: id 4
opened `hud/m_net.c`, and an empty map list said that no maps were found.

No executable was disassembled for this. `glumain.bin` control id 4
(Multiplayer) opens the engine lobby in `hud/m_net.c`. The game supplies the
map list, the three race names, and a commit callback that stores the lobby
races. Browse, join, host, chat, seats, ready and launch stay in the engine.
Retail `gluconn`, `glujoin`, `gluchat` and the create/custom/load dialogs are
not opened. Modem and Battle.net are out of scope.

**Confirmed from the installed files:** every `install/multimaps/*.scm` begins
with the MPQ signature. The runtime does not parse MPQ; `tools/sc_import`
remains the way to extract `scenario.chk`. The lobby lists `.chk` files under
the data root, skips directory names `campaign` and names that start with `.`,
and keeps at most 64 maps. `scenario.chk` is titled from the folder above a
parent named `staredit` (so `mapname/staredit/scenario.chk` is "mapname"). Any
other `.chk` uses its filename without the extension. The player cap is the
count of OWNR bytes 5 or 6 in the first eight of the first OWNR chunk when
that count is at least 2; otherwise a `(2)` through `(8)` prefix on the
filename or the title. Maps below two players are omitted. With no extracted
multiplayer CHK, Create stays disabled and the screen says no maps were found.
The 35 campaign `scenario.chk` files stay out of that list.

**Confirmed SIDE bytes** on the three episode-01 campaign maps: the human slot
(OWNR 6) is Terran 1 on Terran 01, Zerg 0 on Zerg 01, and Protoss 2 on Protoss
01. Lobby index 0 is Terran, 1 is Zerg, 2 is Protoss. An unset race is stored
as Terran.

**Explicit engine behavior on a network load** (`netgame`, at least two
players): the first OWNR chunk's playable slots (5 computer or 6 human), in
slot order, are moved onto seats 0..n-1, where n is the smaller of that count
and `doomcom->numplayers`. OWNR, SIDE and the first eight FORC bytes are
permuted with those slots. Seats 0..n-1 become human (OWNR 6) and take the
lobby SIDE byte. Extra playable slots become neutral (OWNR 0). UNIT and THG2
owners below 8 follow the same permutation. TRIG Set Resources actions (byte
26 equals 26, player below 8) follow it too. Player group 13 is left as 13.
Single-player loads do not permute, and they clear a previous lobby race list.
Continuing from a campaign briefing clears that list as well.
`consoleplayer` in a network game stays the seat assigned before the map loads.

A network seat whose only placement is a start location (UNIT or THG2 id 214)
receives that race's town hall and four workers: Command Center 106 and SCV 7,
Hatchery 131 and Drone 41, or Nexus 154 and Probe 64. Those buildings are
128 by 96 in `units.inc` and have the building bit set, so the existing spawn
centres the footprint on the start pixel. The workers are placed on the row
below that pixel. This is not traced to an executable address. `D_CheckNetGame` rejects a seat
with no selectable unit, and a start location alone does not spawn an actor.
Campaign maps already place units on those slots, so this fill does not run
for them. No melee `scenario.chk` is in the tree; the `.scm` archives are not
opened at runtime. A network seat whose minerals are still 0 after
the initial Set Resources pass receives 50. Maps that already set minerals
keep that amount. Group 13 resource actions are not applied by the loader, so
the 50 is written on the seat directly.

## Native multiplayer screens (2026-10-09)

No executable was disassembled. `glumain.bin` control id 4 (Multiplayer) now
opens the retail dialog chain instead of `hud/m_net.c`. The session under
those screens is still the engine TCP lobby: browse, join, host, seats, ready
and launch. Other games keep `hud/m_net.c`.

**Confirmed from the dialog files.** `native/rez/gluconn.bin` is 640×480 with
11 controls. List id 5 is the provider list. This build puts one row in it,
the retail LAN label "IPX network" (`rez/gluall.tbl` index 94). Id 6 is that
same label, id 7 is "Supports up to 8 players" (index 100 with `%d` = 8), and
id 8 is the local-area-network paragraph (index 101), not the IPX-install
paragraph (index 98). Id 9 is Ok and id 10 is Cancel. Modem, direct cable and
Battle.net are not listed. Calling that row "IPX network" while the socket
under it is TCP is engine behaviour, the same stand-in Warcraft II uses. It
is not a traced `STARCRAFT.EXE` choice.

`native/rez/glujoin.bin` (21 controls) is the game list. Id 5 lists advertised
names only. Id 13 joins the selected game's address and stays on this screen
until the lobby is up, then opens chat. Id 15 is Create Game. Id 14 is Cancel
and returns to the connection screen. Id 6 carries a connection error. The
detail lines are id 7 title, id 8 "Melee", id 10 map, id 11 size (`gluall.tbl`
index 31, `%ux%u`) and id 12 "Normal" (index 84). There is no address field
and no "Searching the LAN..." line.

`install/rez/glucreat.bin` (25 controls) is Create Game. Id 5 is the map list.
Id 17 is a one-row Melee dropdown. `native/templates/templates.lst` names
`Melee(1).got` among the scenario templates. Subtype id 14, the empty id 15,
slider id 16, subtype dropdown id 18, and the "-" / "+" labels are hidden.
Map Settings, Greed, Slaughter and the other types are not offered. Id 19
`glue\create\pSlots.pcx` stays not visible; the file is
`install/glue/create/pslots.pcx`. Id 12 Ok is enabled only when a map is
selected and opens `native/rez/glupedit.bin` (360×200, centred on 640×480).
That dialog's id 2 asks "Please enter a game name to continue." (`gluall.tbl`
index 140). Id 4 is the name, at most 31 characters because the session name
is 32 bytes, prefilled with the map title. An empty name does not host. Id 3
returns to create without hosting. The game-name default is the map title,
not a traced "Player's game".

The create screen reads one CHK pass for the selected map: DIM width and
height, ERA masked with 7, SPRP name and description through STR (the same
offset rule as the mission tip reader), OWNR and SIDE. Tileset labels for
ERA 0–4 are `gluall.tbl` indices 38–42 (Badlands, Space, Installation,
Ashworld, Jungle). ERA 5–7 are labelled Desert, Ice and Twilight; those three
names are not in that table. Playable OWNR bytes (5 computer or 6 human) in
the first eight of the first OWNR chunk, in slot order, supply the seat
races. SIDE 0 becomes lobby Zerg (1), SIDE 2 becomes Protoss (2), and every
other byte, including user-select 5 and random 6, becomes Terran (0). The
hosted player count is that playable count clamped to 2..8. There is no
close-slot call, so the count cannot be reduced after the game is published.
With no extracted multiplayer CHK, Ok stays disabled and the description line
stays empty. `.scm` archives are still not opened.

**Correction (2026-10-09), bundled multiplayer map import:** the empty Create
screen was an import omission, not an absent map-list widget. Before the fix,
temporary `OPEN_RTS_DEBUG_SC_MAPS` logging reported zero extracted maps under
`data/STARCRAFT`; the only CHKs there were excluded campaign missions. The
62 installed `install/multimaps/**/*.scm` archives had not been opened by the
import workflow. `sc_import --maps` now walks that directory and uses StormLib
to extract each archive's exact `staredit\\scenario.chk` member to
`maps/<relative SCM name>/staredit/scenario.chk`. The `.scm` filename remains
in the directory name, so the Create list can show filenames independently of
the CHK's SPRP title. The source archives remain intact. The runtime continues
to read native CHKs and has no MPQ dependency. SCX files use the same member
lookup, but this classic disc contains only SCM inputs; SCX import is unverified
against a retail expansion map.

**Confirmed native data:** all 62 archives extract successfully. Excluding the
five `campaign/` maps leaves 57 playable entries in the current Create list;
the list remains flat, including the `ladder/` and `scenario/` subdirectories.
The `(2)road war.scm` CHK has SPRP title `Road War`, description containing
`Suggested Players: 2` and `Battle on the highway.`, DIM 128×128, ERA 0
(Badlands), and two playable OWNR slots. SHA-256 of that SCM is
`25a43d4b28bbc5a3e1d7f00f51353b4870b6541bc7be27a78c92b004aba6d190`;
its extracted CHK is
`f2976dc0cff5138b9ac4f67c7ff1967ad721381e808700541482bcef9df948a5`.
`native/rez/gluall.tbl` also contains `Map Size:%c%s`, `Tileset:%c%s` and
`Number of Players:%c%s`; the Create detail lines now include those labels.

The user's retail reference screenshot (`Screenshot 2026-10-09 at 13.25.28.jpg`)
corroborates filenames on the left and the Road War details on the right.
It also shows directory/file icons, a scrollbar, Free For All and local player
settings. Those controls and the translucent panel treatment are not reproduced
by this map-import change; the current network Create screen offers Melee and
uses the existing native dialog artwork. No executable was examined for this
correction, so it establishes asset contents and engine behavior only.

`make starcraft-unpack`, `make starcraft` and `make test-starcraft` now import
the installed maps; `make starcraft-maps` imports them without re-extracting
the disc. With no CHKs available, Create explains how to import them and keeps
Ok disabled. `test_native` now requires all 57 bundled non-campaign entries,
selects `(2)road war.scm`, checks every detail and the game-name default, and
writes `/private/tmp/starcraft-create-road-war.bmp`. Previously its conditional
map check accepted an empty list, which concealed this omission.

Reproduce with `make starcraft-maps && make test-starcraft`, then
`env SDL_VIDEODRIVER=dummy build/bin/starcraft --check --map 'maps/(2)road war.scm/staredit/scenario.chk'`.

**Correction (2026-10-09), Create scrollbar and dropdown chrome:** populating
the list did not supply the type-12 scrollbar or the type-13 combobox artwork.
Those are separate pictures in `native/glue/palnl/dlg.grp`, not baked into
`install/glue/create/plistmap.pcx`. The scrollbar and closed dropdown outline
and arrow are now rendered from that GRP. Icons, directory browsing, other
game modes and translucent panels remain outside this correction.

**Confirmed asset metadata:** `dlg.grp` SHA-256 is
`446ab6727c423989be92747c4f7385eb1613d2a53291e0b98398200c2e39b212`.
It contains 139 frames on a 256×128 canvas. Temporary
`OPEN_RTS_DEBUG_SC_WIDGETS` logging recorded these tight frame dimensions:

| Zero-based frames | PyMS names / artwork | Dimensions |
| --- | --- | --- |
| 16, 17, 18 | scroll up disabled, normal, pressed | 16×16 |
| 19, 20, 21 | scroll down disabled, normal, pressed | 16×16 |
| 28 | scrollbar thumb | 14×14, displacement (1,1) |
| 29, 30, 31 | vertical track top, middle, bottom | 16×8 |
| 50, 51, 52 | combobox arrow normal, hover, disabled | 13×7 |
| 53, 54, 55 | combobox left, middle, right | 16×16 |
| 56, 57, 58 | combobox left, middle, right hover | 16×16 |

The disabled down frame has displacement (0,2); the other listed arrow frames
have displacement (0,0). The source records are retained unchanged by the
GRP loader. Widget pictures use their tight image rectangles, as PyMS's
`PyBIN/PyBIN.py::dialog_asset` does, rather than stretching the GRP canvas.
Their palette comes from `glue/palnl/backgnd.pcx`.

**Corroborating source and implementation choice:** pinned PyMS
`FileFormats/DialogBIN.py` names those frame indices.
`PyBIN/WidgetNode.py::update_dialog` places a vertical scrollbar inside the
list's right edge, with two pixels between each arrow and the track, and
centres the combobox artwork vertically with its arrow five pixels inside
the right edge. open-rts follows that editor preview layout and the user's
retail reference screenshot. Those two spacing values are confirmed in the
reference source; their exact retail executable instructions remain unknown.
No executable was examined for this correction. PyMS source is read only;
no Python tool was added or executed.

Create id 5 keeps its original (60,130,288,118) control extent, reserving the
rightmost native arrow width for three added shared menu items: two linked
step buttons and an `MI_SCROLLBAR`. The list's content width is 272; arrow
clicks, wheel/keyboard scrolling and thumb dragging remain shared engine
behavior. Native track and combobox pieces use the menu picture callback;
the engine draws and positions the thumb. The dropdown's font uses the button
ramp, while its normal/hover border and normal/hover/disabled arrow use the
authored frames directly. Text placement inside the border is not traced to
retail instructions; its existing native text offset is retained.

Verification: `test_native` compares rendered nontransparent pixels for the
normal and pressed scrollbar arrows, dropdown border rims, and normal/hover
dropdown arrows against the source GRP. It clicks both arrows, drags to the
last page without changing selection, selects Road War with the keyboard,
and opens/accepts the dropdown. It writes Create screenshots at 640×480 and
1280×960 to `/private/tmp/starcraft-create-road-war{,-scaled}.bmp`.
Run `make test-starcraft` to reproduce.

**User-requested text inset (2026-10-09):** add four logical pixels to the
native horizontal text offset for type-8 text inputs and type-13 dropdowns.
This is an explicit presentation choice, not a newly traced retail constant.
It covers the player-name, game-name and chat inputs and the Game Type
dropdown, including its popup rows. Native vertical offsets and control
rectangles are retained. `test_native` also writes `starcraft-new-player.bmp`
and `starcraft-game-name.bmp` under `/private/tmp/` for visual verification.

`native/rez/gluchat.bin` has 79 controls, which is why the dialog adapter now
keeps 96 controls rather than 64. Id 6 Ok toggles ready; its text stays "Ok".
Ready names use font ramp 1 (the button ramp; corrected to the screen's
`glue/palnl/tfont.pcx` by the complete glue audit below).
Id 9 is the chat field and id 10 is the log. Id 8 is the 1×1 Send button.
Slots are ids 28+i*4 (name) and 29+i*4 (race) for i in 0..7, shown only for
seats inside `doomcom->numplayers`. An empty seat says "Open" (`gluall.tbl`
index 129). The local name is the registry name. A remote joined seat is
"Player %d". The local race is a button and calls the lobby race cycle;
other seats are not. Race names are `rez/network.tbl` indices 7, 6 and 8
(Terran, Zerg, Protoss), which is lobby order 0, 1, 2. Ids 27+i*4 and
30+i*4, the rows from id 59 up, the password, the observer lines and the
"Starting in" countdown stay at their native hidden flags. `gluchatpopup.bin`
is not used.

Backgrounds are `glue/palnl/backgnd.pcx`. The panel PCX files are the type-5
children of each dialog (`glue/selconn`, `glue/gamesel`, `glue/create`,
`glue/chatroom`, and `glue/PalNl`).

**Still unknown**, because no function in `STARCRAFT.EXE` was traced: the
retail control callbacks, whether Ok's label changes when a player is ready,
the countdown, closed and computer slots, game-type parameters, and the
subtype control. Random is not a fourth lobby race.

### Reproduce

```
env SDL_VIDEODRIVER=dummy make test-starcraft
```

`tests/starcraft/test_native.c` walks Single Player through the briefing,
then Multiplayer through connection, the game list and create, and back to
the main menu, without hosting. It requires `gluchat.bin` to decode to 79
controls. Screenshots of the three lobby screens are written under
`/private/tmp`.

## Runtime identifier audit (2026-10-09)

This is an implementation audit against the committed native DAT catalog
`games/starcraft/units.inc`, not new executable analysis or a new Stargus source
comparison. Native fingerprints and reference provenance above are unchanged.
No Lua is loaded by the game.

The existing Stargus-referenced command-card recipes and AI plans already used
numbers rather than script-name lookup, but their bare unit IDs hid which
types a row meant. Seventy-two gameplay types now have named MT_* enum values
in the existing info.h. As with mobjinfo and Warcraft II, each value is the
native units.dat/CHK ID plus one, with MT_NONE zero. The other native slots
remain loadable; this does not restrict the 228-type catalog.

Production recipes now carry typed actor IDs for the product, maker and
prerequisite. Catalog and icon access subtract one at the native-index boundary;
product/actor IDs pass through unchanged. The 65 resulting recipe triples and
27 AI product/count steps were compared with the previous numeric tables and
are identical. Resource classification, gas-building replacement, melee
start buildings/workers, Start Location handling and the SCV command-card
selection use the same named IDs. CHK decoding still reads native IDs, and
sc_spawn_actor performs the existing conversion to engine actor IDs.

The remaining string comparisons handle actual paths, native chunk tags,
mission text and the explicit catalog input. Unit labels come from the native
stat_txt.tbl-derived C catalog; sc-NNN keys serve the shared sprite cache.
This audit found no Stargus script-name gameplay dispatch to retain or port.

Verification: all four StarCraft test binaries pass (map, mission, native,
play), including 228 catalog entries, 148 unique GRPs and 7,667 decoded native
frames. The first Terran mission smoke check still loads 46 units, 20
decorations, 10 resource vents and 2,079 visual states.
The in-game BMP is byte-identical to the baseline with the previous numeric
unit IDs. No catalog values, native asset pixels or animation timing changed.

Run:

```sh
env SDL_VIDEODRIVER=dummy make test-starcraft
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check
```

## Complete glue asset and shortcut audit (2026-10-09)

This is an asset/runtime audit, not executable disassembly. The original EXE
fingerprint remains `16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5`.
No new retail function addresses are claimed. Sources are the original-disc
files above, pinned PyMS `DialogBIN.py`, `WidgetNode.py`, `FNT.py`, and the
pinned libsmacker decoder; see `REFERENCES.md` for provenance. The user's two
Create-screen images show the missing scrollbar, dropdown outline and arrow.
They establish the requested presentation, not the meanings of unknown BIN
fields or atlas frames.

### Confirmed complete resource coverage

`tests/starcraft/test_glue.c` walks both `native/glue` and `install/glue`,
using native-first precedence, and decodes every file. There are no other
extensions in these trees. All frames are decoded, including localized and
inactive-screen movies. Loading support does not mean every screen's game
logic is implemented or that every file should be resident simultaneously.

| Format | Files | Coverage |
| --- | ---: | --- |
| PCX | 331 | Indexed pixels, native dimensions and embedded palette |
| GRP | 44 | All 2,176 original frames, tight extents and displacement |
| SMK | 53 | All 1,758 indexed frames and per-frame palettes |
| Classic dialog BIN in `rez/` | 76 | 1,049 children; maximum 79 in `gluchat.bin` |

Observed control counts by type 1..14 are respectively
29, 106, 16, 50, 72, 10, 0, 9, 465, 161, 30, 13, 21, 67.
Type 7 is not present in this installation. The existing 96-control/four-movie
caps accept every observed dialog; they remain engine bounds, not retail limits.

The twelve complete themes are `palmm`, `palcs`, `palrt`, `palrz`, `palrp`,
`paltd`, `paltv`, `palzd`, `palzv`, `palpd`, `palpv`, `palnl`. Each has
`dlg.grp` (139 frames, 256×128 canvas), `tile.grp` (nine 8×8 frames), and
`arrow.grp` (five frames, 128×128 canvas). The other eight GRPs are six
`score{td,tv,zd,zv,pd,pv}/iscore.grp` (54 frames each), `chatroom/ichat.grp`
(11), and `create/icreate.grp` (5). These retain native frame numbers; they
are not deduplicated or converted into replacement artwork.

PCX families include screen panels, the Battle.net artwork, race briefing and
score panels, title images, theme backgrounds, popup pictures, `tfont` and
`teffect` lookup images. Auxiliary `pal{t,z,p}{a,b,c}` contain three PCXs each;
they are not complete dialog themes. Theme `tfont.pcx` files are 48×1;
`title/tfont.pcx` is 40×1. PyMS names the first five eight-pixel font ramps.
The adapter interprets those five; the sixth theme block's role is unknown.
`palcs/arrhot` is a PCX, not a second SMK.

### `glue/palnl/dlg.grp` working frame map

SHA-256: `446ab6727c423989be92747c4f7385eb1613d2a53291e0b98398200c2e39b212`.
The following meanings come from pinned PyMS's named constants and agree
with the original frame artwork. Unnamed ranges stay unknown.

| Frames | Role |
| --- | --- |
| 0–5 | Blank and terrain HUD buttons, disabled/normal/pressed |
| 6–10 | Radio: disabled, off, off pressed, on, on pressed |
| 11–15 | Checkbox: disabled, off, off pressed, on, on pressed |
| 16–27 | Up/down/left/right arrows, each disabled/normal/pressed |
| 28 | Scroll thumb, 14×14, displacement (1,1) |
| 29–34 | Vertical top/middle/bottom and horizontal left/middle/right track |
| 35–43 | Dropdown popup nine-piece panel |
| 44–49 | Combo pieces while dropped upward/downward |
| 50–52 | Closed combo arrow: normal, hover, disabled |
| 53–58 | Closed combo left/middle/right, normal and hover |
| 59–82 | Unknown; visually alternate white/blue combo artwork |
| 83–85 | Alliances HUD button states |
| 86–90 | Unknown icon roles |
| 91–98 | Slider disabled/normal left/middle/right and stop artwork |
| 99–102 | Slider dot: disabled, yellow, green, red |
| 103–129 | Left/center/right button styles, disabled/normal/pressed, three pieces each |
| 130–132 | Messaging HUD button states |
| 133–138 | Unknown; red outline and solid three-piece artwork |

The GRP header canvas is not a control's visible extent. Compose widgets
from their tight native frame rectangles. The numbered contact sheet keeps
each raw frame separate; it does not infer new states or recolor them.
`palnl/tile.grp` SHA-256 is
`ec3f606893190763212b5242e09574edfb4201c6437bd5f08a64c119e16d4a36`;
its frames run top-left to bottom-right in a 3×3 grid.

### Shortcuts found and corrected

- Every front-end screen used `palmm/tfont.pcx`. Themes now own their native
  background palette, widget atlas, tile atlas and four fonts, and screens
  borrow these resources. `sc_font_colors` now uses native/install lookup,
  so the installer-only `palcs` theme works. The main menu uses the same
  loading path instead of duplicating image/movie setup.
- Only Create had a scrollbar, manually appended in multiplayer wiring.
  Every loaded native type-12 list now gets the native track, arrows and
  thumb through the dialog adapter. Shared menu code still owns input.
- `as_list` and `as_drop` inserted the guessed color `0xff203040` as a
  selection/focus fill. This was not native evidence and is removed.
  Selected list labels use authored font ramps instead.
- Row spacing added two guessed pixels to the font height; the registry
  separately hardcoded 20, and lists replaced the native text offset with 2.
  These overrides are removed. Rows use the FONT header's native height,
  and lists retain the BIN text offset. `font16.fnt` header bytes 4..7 are
  32,255,17,19; `font14.fnt` has 32,255,15,16. The 118-pixel Create list now
  fits six 19-pixel rows, agreeing with six visible rows in the user's
  original-game reference. The +2 rule previously fitted only five. PyMS
  `StringPreview.get_positions` likewise advances lines by font height;
  exact retail list-spacing instructions are still not traced.
- Types 3, 4 and 6 were plain static text, and 8/12/13 were patched into
  widgets by individual screens. Known glue types now map during loading.
  Types 1/2 use native center-style button pieces; type 14 remains a distinct
  highlighted/movie button. Radio/check artwork uses authored on/off and
  pressed/disabled frames. Slider chrome uses the native bar and dot, but
  game callbacks must supply its range; no retail slider limits are invented.
  Current observed radio dialogs each contain one exclusive group; assigning
  that group is an adapter policy, not a decoded group-number field.
- New-player and game-name dialogs had separate hardcoded 220×100 and 360×200
  centering loops and no panel. The loader derives placement from the BIN
  root and composes the native `tile.grp` panel as PyMS does. Centering small
  glue roots is an engine presentation policy inferred from their zero root
  origin, not traced retail placement. The exact retail choice between tile
  art and the theme's `p*popup.pcx` pictures is still unknown.
- Chat replaced a native list with static prose, and refreshed its scroll
  position every frame. It now uses the shared list with wrapped-line count,
  a native scrollbar, and follows the end only when new text arrives. Shared
  list rendering honors the prose scroll position and font palette.

The explicit user-requested four-pixel textbox/dropdown inset is preserved.
The prior 2-pixel track clearance and 5-pixel combo-arrow inset are backed by
the PyMS preview described above, not newly verified retail instructions.
The underscore editing caret and game/player-name character limits remain engine choices.
They must not be cited as discovered original-game constants.

### Decoder defect exposed by the complete scan

`install/glue/palcs/arrow.smk`, SHA-256
`a4be4faf6e197e4ae3a0ec078fe8b897baac780a23b02a56b5a83e81bc9c5ed8`,
failed although the 52 previously encountered movies decoded. Gated diagnostic
logging showed Huffman capacities/populated counts 7/7, **2/1**, 81/81, 45/45.
The old `limit == tree.size` check rejected a complete one-node tree because
the header allocated two nodes. The FFmpeg primary decoder likewise checks
capacity rather than exact filling. Removing that equality preserves bounds
and end-bit validation. All five 32×32 frames at 100 ms now decode, with
concatenated indexed-pixel FNV-1a `82fe4404e591d1f9`.

Error cleanup also asserted when freeing a not-yet-allocated video buffer.
NULL cleanup now follows C `free` semantics; a 104-byte truncated copy returns
failure without aborting. The corrected LGPL decoder and its license are
tracked in `third_party/libsmacker`, so rebuilding no longer silently relies
on an ignored reference-tree edit. Temporary diagnostic logging was removed.

### Explicit remaining unknowns and limits

Decoding all assets is verified. Full retail glue behavior is not. Unknown
BIN flags/fields, exact responsive/virtual-key semantics, transparency
`0x2000`, translucency `0x40000`, and `teffect.pcx` rendering remain unresolved.
Movie fade/dark flags, audio and original start-time scheduling are not
implemented. Embedded font color commands are still stripped rather than
fully interpreted. Dropdown popup artwork 35–49 is decoded and catalogued,
but open-popup composition still uses the shared menu list, not retail chrome.
`arrow.grp`, `icreate.grp`, `ichat.grp` and score icons decode completely;
not all are connected to screen behavior. Sliders' discrete stops/ranges and
unused dialog callbacks require further evidence. Race-specific briefing,
score, Battle.net, modem and other inactive screens remain outside the mapped
front-end flow. The current briefing always uses Terran art, and lobby race
selection cycles a button rather than opening the original popup; these are
known feature gaps. The synthetic in-game result menu is an engine screen,
not the native score screen. None of these gaps is hidden by replacement
PNG assets, guessed alpha values, renamed atlas states or pixel tuning.

### Reproduce

```sh
make build/bin/tests/starcraft/test_glue
env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_glue
env SDL_VIDEODRIVER=dummy make test-starcraft
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_menu_items
```

The C audit emits `/private/tmp/starcraft-glue-assets.tsv` with every file's
decoded dimensions/frame count/pixel hash and every GRP frame/control layout,
plus `/private/tmp/starcraft-glue-dlg.bmp`, a numbered native contact sheet.
`test_native` checks theme-specific font pixels including installer-only
`palcs`, native scrollbar/dropdown pictures and interaction, and exports menu
screenshots at 640×480 and 1280×960. The shared menu test verifies that wrapped
log content actually moves with its scroll position.

### Games browser versus map selection (2026-10-09)

**Superseded navigation advice:** this paragraph records the earlier adapter
flow. The map-first behavior requested by the user is implemented below.

The user's later screenshot shows `glujoin.bin`, titled Games, rather than
`glucreat.bin`, titled Create. Runtime id 5 on Games reads advertised sessions
from `I_NetGames`; id 15, Create Game, opens the separate map selector. Gated
diagnostics on the same navigation path report zero hosted sessions and 57
maps under `data/STARCRAFT`. This is not a map-import failure. The empty Games
list now says "No hosted games found. Select Create Game to choose a map."
This is an intentional engine usability message, not a discovered retail
string. The native navigation regression verifies the empty message and the
57-map Create list. Temporary diagnostics were removed after verification.

### User-requested map selection before Create Game (2026-10-09)

**Superseded intermediate flow:** the subsequent user clarification removes
both the second map selector and the game-name dialog, as recorded below.

The user clarified that maps must already be visible before pressing Create
Game. `glujoin.bin` now lists the local map catalog alongside advertised
sessions: session rows first, followed by map filenames. A local map selection
fills the native detail fields with its title, Melee, filename, dimensions
and Normal speed. Create Game is enabled for a local map; Ok is enabled for
an advertised session. Activating a local map or Create Game opens the native
Create setup with that same map selected and visible, then its Ok proceeds
to the existing name dialog. This is explicitly requested engine navigation,
not a newly traced retail callback sequence.

The browser scans maps on entry, independent of whether discovery finds
sessions. Discovery refreshes preserve a selected local map and its viewport
as session rows appear or disappear. Remove the previous empty-state advice
to press Create Game before choosing a map; the empty message applies only
when neither maps nor sessions are available. Gated diagnostics verified
57 maps, zero sessions, 57 visible list entries and selection preservation.
The temporary logging was removed after verification.

`test_native` now selects Road War in Games, verifies its filename and
128×128 preview, checks Create Game/Ok availability, and verifies the same
selected row and title after Create Game. It then runs the existing native
scrollbar, dropdown and game-name checks. The updated Games screenshot is
`/private/tmp/starcraft-join.bmp`.

### Single map selection, automatic server title and working lobby (2026-10-09)

**User-requested engine behavior, not a retail callback finding:** Games is
the only map selector. Create Game (or activating a local map) hosts it and
opens the lobby directly. The CHK title becomes the advertised server name
(within the transport's 31-byte name limit). Remove the runtime `glucreat`
and `glupedit` screens and their name-entry/second-selection callbacks; the
native decoders and exhaustive glue audit still cover both assets.

Dark Colony's `SKIRMISH` host path is the behavioral reference: the selected
map supplies `M_NetHost`'s title/path, configured player count sets the lobby
capacity, and all joined players ready before launch. StarCraft now exposes
2..map capacity in a Players dropdown, defaults to two, and exposes engine
speed percentages (10..200 in steps of 10). It previously demanded every
map slot and displayed a hardcoded Normal speed. Speed travels through the
existing WELCOME packet, not a second game-specific option record. Discovery
does not advertise speed, so an unjoined server's speed field stays blank.

**Confirmed native layout:** `glujoin.bin` id 9 is the unused 206×20 detail
field at (404,183); id 12 is the 90×18 speed value at (536,278). These are
reused as the two dropdown rectangles without invented placement offsets.
`gluchat.bin` ids 29+4n are the native 96×16 race fields at (224,35+18n).
Their shared dropdown behavior uses the native `palnl/dlg.grp` outline and
arrow, plus the user's requested four-pixel text inset. Race selection now
lists Terran/Zerg/Protoss, publishes the selected seat through `M_NetSetSeat`,
and becomes disabled while ready. Ready/Unready names the actual action.
Only the local joined player's race is editable. Chat, cancel and connection
errors use the common multiplayer lifecycle; lobby failures keep their error
message when returning to Games. Screen entry refreshes lobby values before
the first input event.

The adapter remains Melee-only; this change does not implement the other
retail game types, computer/observer slots or Random race. The former one-row
Melee dropdown is now a static game-type value rather than a false choice.

Verification: `test_native` checks direct hosting of Road War, native list
scrolling, dropdown artwork/interaction, four-pixel insets, readiness and
cancel. `test_multiplayer` drives two real native menus over loopback: select
four-slot Lost Temple, choose four then two players, set 120% speed, discover
the map-title server, choose Zerg/Protoss, exchange chat, ready/unready and
launch. Both peers load the same CHK and spawn exactly five chosen-race
objects per active player. Temporary gated host diagnostics confirmed the
map, title, player count and speed, then were removed. Screenshot outputs:
`/private/tmp/starcraft-create-road-war.bmp` and `/private/tmp/starcraft-lobby.bmp`.

```sh
make -j8
env SDL_VIDEODRIVER=dummy make test-starcraft
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check
```

Socket tests require loopback permission even with SDL's dummy video driver.

## Single-player glue screens (2026-10-09)

Asset/runtime audit only; no executable disassembly. Screen to dialog and
theme, as now loaded:

| Screen | Dialog | Theme |
| --- | --- | --- |
| Main menu | `glumain.bin` | `palmm` |
| Registry, new ID | `glulogin.bin`, `glunewch.bin` | `palnl` |
| Campaign select | `install/rez/glucmpgn.bin` | `palcs` |
| Terran, Zerg, Protoss briefing | `glurdyt.bin`, `glurdyz.bin`, `glurdyp.bin` | `palrt`, `palrz`, `palrp` |
| Load Saved | `install/rez/gluload.bin` | `palnl` |
| Play Custom | `install/rez/glucustm.bin` | `palnl` |
| Ok / Ok-Cancel popups | `glupok.bin`, `glupokcancel.bin` | the covered screen's theme |

The briefing was previously always `glurdyt`; the campaign folder now picks
the race. The three share control ids. `glurdyz` adds an unlabelled button 1.

Responsive areas are inclusive LTRB. Every type-14 button with flag `0x10`
stores `0,0,w-1,h-1`, and the field at +74/+76 repeats right/bottom for those
buttons but not for the campaign races, so it is not used. Lists, fields and
comboboxes set flag `0x10` with all zeros and answer on their whole rect.

Popups are 360×200 and the theme folders each hold three 360×200 PCXs:
`pOPopup` (Ok), `pDPopup` (Ok/Cancel, by elimination) and `pEPopup` (entry,
for `glupedit`). The size match is the evidence; the retail selection routine
was not disassembled.

Play Custom lists the same extracted melee CHKs as Create Game, flat. The
first playable OWNR slot is the player; the rest are Computer or Closed
(gluall.tbl 129/131), each with a Zerg/Terran/Protoss/Random race. The CHK
loader rewrites OWNR to 6/5/0 and SIDE in place, so slot numbers, start
locations and the console player are unchanged, then spawns a melee start
for every open slot. OWNR 5 owners get the shared computer player. The info
rows use gluall.tbl 36/38 (Computer Slots, Human Slots). gluall.tbl 54 refuses
a game with no computer opponent.

Load Saved lists engine `.sav` files from the user directory and any retail
`.snx` under `save/`. Loading is not implemented and says so; Delete asks
gluall.tbl 22 first.

The briefing script's portrait and timing actions are still not played. The
transmission text holds five seconds and then rises a line every 2.5 s;
Replay restarts it.

Glue not yet used at runtime: the `pal{t,z,p}{a,b,c}` loading pictures,
every theme's `arrow.grp` cursor, `iscore.grp` and `scorebox.pcx`, and the
Battle.net, modem and chatroom families. (The score and title screens are
covered below.)
`test_glue.c` still decodes all of them.

## Animations, research, triggers and the in-level screens (2026-10-09)

Asset and reference audit; no executable disassembly. References: pinned
PyMS `IScriptBIN.py` (opcode table, `ENTRY_TYPES`), `TRG.py` (player ids,
briefing actions), and Stargus's decompiled `doc/iscript.txt` and unit Lua.

### IScript compiler corrections

- Header entry counts follow PyMS `ENTRY_TYPES` (type 15 has 16 entries, 21
  has 22, 23 has 24, ...). The previous table, from Stargus's Kaitai spec, was
  one short and dropped AlmostBuilt (SCV mining), WarpIn and StarEditInit.
- Opcode lengths: `sproluselo` (0x15) is 3 bytes; 0x3F..0x44 are 2, 2, 1, 4, 0, 0.
- A turning image's playfram is a set of 17 plus the facing slot. After
  `setfldirect`, or off a multiple of 17, it names one picture. Turning GRPs
  now carry one single-direction frame per picture after the turning sets, so
  the Marine's death (0xdd..0xe4) shows its own eight pictures.
- A script that waits before its first playfram keeps the idle pose (Marine
  walking, SCV mining start in set 4 / set 0).
- Attack scripts put A_Attack on the frame after their first attack opcode
  (`attack`, `attackwith`, `useweapon`, `attackmelee`, `domissiledmg`,
  `dogrddamage`); scripts with none strike on their first frame as before.
- Death (entry 1) compiles body frames and remnant sprites, such as Marine
  `tmaDeath`, Drone corpse and Terran rubble. The chain ends in `S_NULL`.
  The earlier implementation ran a death's explosion and remnant in sequence
  on the same object. See the correction below.
- Workers mine with AlmostBuilt (entry 15), set as the engine's harvest state.

### Native ground shadows and overlapping deaths

**Confirmed in asset data.** Marine IScript 78 initializes with
`imgul 240 0 0` (`terran/tmaShad.grp`). Dropship IScript 68 initializes with
`imgul 224 0 42`; its shadow reuses the same GRP as the body. Image DAT draw
function 10 identifies both images as shadows. OpenBW applies the 18th
zero-based row of the tileset's 256×32 `dark.pcx` as a destination-index
lookup under each nontransparent GRP pixel.
[OpenBW shadow blitter](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/ui/ui.h#L887-L892)

The loader resolves the Init image and offsets from DAT and IScript, and the
ground pass draws the GRP mask using the unit's frame and facing. It uses the
ground position for aircraft, plus the authored shadow offset. The previous
loader kept only the body picture and omitted this image entirely.

**Confirmed in asset data.** The Bunker uses the shared `AcademyDeath` sequence
at `iscript.bin:0x7923`. It starts image 334 (`thingy/tBangX.grp`), waits
3 native frames, skips the rubble on the airborne branch, otherwise starts
sprite 273 and waits one frame before ending the body script. Sprite 273's
DAT entry at `0x222` selects image 335 (`thingy/RubbleS.grp`). The explosion
therefore starts over the building and continues over the rubble.

The compiler now starts the death overlay on an independent visual mobj at
the state corresponding to its IScript wait. The dying unit runs its own
chain into the remnant. The remnant is still represented as the last portion
of the body chain, so it starts when that chain leaves the native one-frame
wait. The compiler still follows the ground branch in this sequence.

The asset set used here has SHA-256 `03f596ed97f47ec7278af3633d73717ecbc59f729d99456a0a6df46be220e7e0`
for `arr/images.dat`, `e62ecef8b5f7785d937c3125b90d1164fdc09db6c0cd6ef5d0e5d0761bafd0ca`
for `scripts/iscript.bin` and `bf3177595dad0c9ee353a618e4490fdf27f6a409ca69037d9300c5b296a68db8`
for `tileset/platform/dark.pcx`. Run the StarCraft projectile test to check
that the Bunker body and explosion initially coexist and rubble appears before
the explosion ends. In Zero Manifest, inspect simulation times 51.73, 51.80
and 51.93 for the transition and 224.6 for airborne shadows.

### Terran construction art

**Confirmed in asset data.** The installed `units.dat` (19,192 bytes, SHA-256
`dc7b8b59bb14a3ba67829926ad50e8d363032a351299e5087f790ed09616619d`)
stores 228 32-bit construction image IDs starting at `0x534`. Bunker row
125 at `0x728` refers to image 330. IScript 140's Init, SpecialState1 and
SpecialState2 select frames 0, 1 and 2 of `terran/TBldSml.grp`; Init adds
shadow image 331. Bunker body image 304's AlmostBuilt uses frame 1 and Built
uses frame 0. The SCV's AlmostBuilt script cycles frame set `0x22` with the
Fusion Cutter, then holds set `0x11` for its native random wait.

**Local implementation.** The SCV now travels from the initial approach to a
work point within the site's sprite bounds, faces the site and plays its
cutter cycle. The Terran site changes to its authored intermediate poses above
one fifth and two fifths HP, then to the body AlmostBuilt pose above three
fifths. Completion restores the normal idle state. Local movement and worker
animation are implemented in [`p_builder.c`](../games/starcraft/p_builder.c),
principally in `sc_builder_worker_tick` and its work-target helpers. OpenBW's
[`order_ConstructingBuilding`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L4642-L4738)
also moves the SCV around the footprint and supplies the reference for the
order states and art thresholds. The local work-point sequence and cutter
timing remain approximations. The construction states follow the previously
compiled states, preserving their indices for saves.

Reproduce the lookup with `xxd -s 0x728 -l 4 data/STARCRAFT/native/arr/units.dat`
and the gameplay animation test. The Zero Manifest demo asserts that Nera's
site is incomplete at simulation time 355 and complete by 382.

### Research

`tools/sc_catalog native upgrades` writes `upgrades.inc` from upgrades.dat
(46 rows: base and per-level costs and times, icon, race, maximum level).
`units.inc` gains armor, armor upgrade, weapon upgrade, weapon damage bonus
and the build and destroy scores. Researching buildings are not in the DAT
files and follow Stargus's command cards; add-on and Brood War research are
left out. Each level is its own product (ui id 1000 + upgrade×4 + level). A
hit deals weapon damage + bonus × weapon level − (armor + armor level), at
least 1, through a new optional `gameinfo_t.hit_damage`. Levels live in
`level.upgrades[upgrade][owner].weapon`, so they are saved and hashed.

### Triggers

Player ids now follow PyMS: 13 Current Player, 14 Foes, 15 Allies, 16 Neutral
Players, 17 All Players, 18..21 Forces, 26 Non Allied Victory Players. The
runtime used ids one lower. Each trigger also runs once per owning player
with that player as the current player, as retail copies triggers per owner.
Blizzard's default melee triggers ("current player commands at most 0
buildings: Defeat") had fired at once on Road War. Outcomes, messages and
camera actions apply only to the local player's copy.

### Screens

- In level: gamemenu, options, spd_dlg, snd_dlg, video, savegame, loadgame,
  objctdlg, helpmenu, help (help_txt.tbl or tips.tbl), abrtmenu, restart,
  quit2mnu, quit — on `dlgs/<race>.grp` with tiled `dlgs/tile.grp` panels.
  Restart, Quit Mission and Exit work; Save, Load and the option controls are
  visual only.
- Result: wmission (Victory / Continue Playing, or the draw line) or lmission,
  then gluscore on `pal<race><v|d>` with `score<race><v|d>/pmain.pcx` and
  `pinset.pcx` rows. A campaign win briefs the next mission, a campaign loss
  briefs the same one, other games end. Score inputs are the mission's death
  and kill counters, units.dat scores and stock changes (rises are income,
  falls are spending); "produced" includes starting units. This is not the
  retail formula, which has not been disassembled.
- Title: titledlg over `title/title.pcx` with `title/tfont.pcx`, once, for
  three seconds or until a key or click.
- Briefing: the MBRF script runs (Wait, Show/Hide Portrait, Transmission,
  Talking Portrait, Text Message). Portraits are portdata.dat's idle (`fid`)
  and talking (`tlk`) SMKs at twice their 60×56 size in frames 15..18; the
  voice WAVs are not played.

`tests/starcraft/test_gameplay.c` plays Road War against a Zerg computer slot
and checks the compiled animations, mining, construction, training, research
costs and effect, combat damage, death and removal, structure cells freed,
victory and defeat dialogs, the score screen, every in-level dialog route,
the campaign result flow and the Terran 01 briefing timeline.


## Combat model from the DATs (2026-10-09)

No executable was disassembled. Sources are the retail DATs (fingerprints
above), PyMS's DAT and IScript layouts, and OpenBW's rules, used as a
reference rather than copied.

```sh
make build/sc_catalog
build/sc_catalog data/STARCRAFT/native > games/starcraft/units.inc
build/sc_catalog data/STARCRAFT/native weapons > games/starcraft/weapons.inc
build/sc_catalog data/STARCRAFT/native techs > games/starcraft/techs.inc
build/sc_catalog data/STARCRAFT/native upgrades > games/starcraft/upgrades.inc
make build/bin/tests/starcraft/test_combat && build/bin/tests/starcraft/test_combat
```

**Confirmed from the data.**
- `units.dat` is the classic 19,192-byte table: no Brood War max-hits columns
  and no Lurker. Units now keep their ground (column 17) and air (19) weapon
  rows, their size (26) and a speed; weapon damage, range and cooldown come
  from `weapons.inc`. 100 is "no weapon" in this 100-row `weapons.dat`.
- `weapons.dat` columns (x N=100): target flags 7, minimum and maximum range
  9/13, damage upgrade 17, damage type 18, behavior 19, explosion 21, splash
  radii 22/24/26, damage 28, bonus 30, cooldown 32, damage factor 33.
  Damage types: 1 explosive, 2 concussive, 3 normal, 4 ignore armor.
  Explosions: 1 normal, 2 radial splash (Arclite Shock Cannon 10/25/40,
  spider mine, Psionic Storm 48), 3 enemy splash (Flame Thrower 15/20/25,
  Psionic Shockwave 3/15/30, Scarab 20/40/60), 24 air splash (unused here).
  Behavior 7 is the Glave Wurm bounce.
- Damage factor is 2 only for the Hellfire Missile Pack and Anti-matter
  Missiles. Psi Blades and Flame Thrower are 1: the Zealot's attack script
  (ZealotGndAttkRpt) has two `attackmelee`, and the Firebat's has three
  `attkshiftproj`. The engine counts one attack of `hits` hits, using
  Brood War's max ground hits (2) for Zealot, Firebat and their heroes; the
  original compiler struck only on the first attack opcode of a pass.
  The [melee correction](#melee-hits-within-one-attack) separates the blade
  impacts in a compiled attack.
- `units.dat` flags: 0x200 cloakable (Ghost, Wraith, their heroes),
  0x400000 permanent cloak (Observer, Dark Templar, Zeratul), 0x8000
  detector, 0x200000 spellcaster (energy).
- `flingy.dat` (N=184) top speed is 1/256 pixel per frame. Flingies with
  movement control 2 store 1 there and move by their Walking script's
  `move` opcodes; the catalog sums `move` over `wait` frames once round that
  loop. Marine 1024 (4.0 px), Zergling 1426, Hydralisk 950, Dragoon 1344,
  Goliath 1203, Ultralisk 1382, Vulture 1707, Overlord 213. At 24 frames a
  second on 32-pixel cells, cells/s = speed × 3 / 1024: a Marine keeps 3.0.
- `techdata.dat` (24 rows of 18 bytes): minerals, gas, time and energy
  (u16), an unknown u32, icon and label (u16), race, unused byte. Cloaking
  Field (9) and Personnel Cloaking (10) cost 25 energy.

**Inferred from OpenBW, not verified against the executable.**
- Hit order: damage plus bonus × upgrade level, split for splash, then
  shields less Plasma Shields (upgrade 15) without damage-type scaling, then
  armor, then the damage type against size (explosive 50/75/100%,
  concussive 100/50/25%), at least half a point; hit points keep the 1/256
  remainder (`sc.wound`).
- Splash rings are measured from the target's position to each unit's edge,
  and ground splash stays on the target's layer. Bounces reach the nearest
  enemy within 96 pixels other than the last two targets, three targets in
  all, each a third of the previous damage.
- Shields regenerate 7/256 and energy 8/256 per frame, to 200 energy;
  casters start with 50. A switched-on cloak drains 13/256 energy per frame
  instead of regenerating and drops at zero.

**Shield Battery (pinned OpenBW behavior; retail trace unverified).** OpenBW's
`unit_can_use_shield_battery` (`bwgame.h` 2472–2485) accepts only completed,
damaged, mobile Protoss units that are not grounded buildings, Interceptors or
Scarabs, with the same owner as a completed, enabled battery with energy.
`order_Follow` (4503–4507) converts a right-click follow into the recharge
order; `order_RechargeShieldsUnit` (7126–7170) restores up to five shield
points per update and charges half as much energy. Open-rts now applies those
eligibility checks, requires an explicit Follow/right-click order to that
battery, uses the five-point rate and uses the same collision-box distance for
the 128-pixel stop and recharge bounds. A producer's nonempty queue does not
mean its Carrier or Reaver is incomplete, so the recharge predicate does not
use `production.queue_count` as a completion flag. Retail execution has not been traced;
movement timing, recharge animation and the native battery's multi-unit
dispatch remain incomplete.
`tests/starcraft/test_combat.c::shields_and_hits` checks that proximity alone
does not recharge, a real right-click starts and completes charging, and a
grounded Nexus is not a valid recharge target. It also right-clicks before the
first ticker initializes the battery, and checks a queued Carrier whose centers
are 140 pixels apart but whose collision-box distance is under 128. A queued
Shift-Move resumes after full shields, battery energy depletion and battery
death; recharge completion uses an internal stop while retaining the pending
queue. No new save field was needed; the order uses the existing saved
`SC_ORDER_FOLLOW` target.

**Other engine choices, not retail.** Cloaking requires its research, and the
sieged tank's 64-pixel minimum range is enforced (`weapondef_t.min_range`).

This supersedes two statements of the Research section above: weapon upgrade
and bonus now come from each weapons.dat row (so the Goliath's turret weapons
upgrade too), and the minimum hit is half a point carried in `sc.wound`
rather than one whole point.

## Unit mechanics and spells

`games/starcraft/p_units.c` (hangars, add-ons, Bunkers, Archons, nukes),
`p_spell.c` (techdata abilities) and `p_tactics.c` (the computer player's use
of them); `tests/starcraft/test_units.c` checks each.

**Confirmed from the data.**
- `units.dat` add-on position (column 37, buildings 106..201): 128, 32 pixels
  for every add-on, its top-left from its building's, so it sits right of a
  4-by-3 building, level with its lower edge.
- Transport space required and provided (47, 48): Marine, Firebat, Ghost and
  SCV take 1, a Vulture 2, a Siege Tank 4; a Bunker offers 4. Retail Bunkers
  take only infantry, so here only organic Terran walkers of one slot that
  do not gather.
- `techdata.dat` icon (u16 at 288) is the command-icon frame; the ability's
  energy, research cost and time are its other columns.
- Spell reaches come from their weapons.dat rows (Lockdown, EMP 256 pixels;
  Irradiate, Ensnare, Dark Swarm, Plague, Psionic Storm 288; Parasite 512;
  Yamato 320). Psionic Storm: 16 ignore-armor damage in 48 pixels; EMP: 64
  pixels; Nuclear Strike: 600 in 128/192/256-pixel rings; Scarab: 100 (+25)
  normal with enemy splash 20/40/60.

**Inferred from OpenBW and retail behavior, not verified.**
- Capacities: 4 interceptors (8 with Carrier Capacity), 5 scarabs (10 with
  Reaver Capacity), one nuke per silo. Reaver cooldown 60 frames. Retail
  melee grants Scanner Sweep, Defensive Matrix, Dark Swarm, Parasite and
  Archon Warp; heroes know every ability.
- Timers (frames): Defensive Matrix 250 points for 1344, Lockdown 1048,
  Ensnare 600 at half speed, Hallucination 1350, Broodlings 1800, Dark Swarm
  900, Scanner Sweep 262, a Ghost paints a nuke for 336. Irradiate deals 250
  over 37 beats of 8 frames to organic units within 32 pixels of its host;
  Plague 300 over 75 beats and never kills. Storms strike every 9 frames,
  seven times, and a unit hurt by one storm is spared by the others until
  the next strike. Reactor upgrades raise a caster's 200 energy by 50; U-238
  Shells, Grooved Spines and Singularity Charge add 1, 1 and 2 cells.
- An Archon warps for its units.dat build time (300 frames) and has full
  shields. Units in a Bunker have one more cell of reach.

**Engine choices, not retail.** An interceptor strikes once a pass, timed
here at 30 frames (weapons.dat's cooldown of 1 is its script's repeat); a
docked interceptor is whole again at once. A scarab is a ground unit that
fizzles after 90 frames. The siege transform takes 48 frames each way.
Ensnare and Plague cover 2 cells around the spot (weapons.dat leaves them
0). Under Dark Swarm every hit from a weapon reaching more than one cell
misses. Lingering areas are neutral mobjs: storms and sweeps are Map
Revealers (units.dat 101), the swarm its own unit (202). The AI storms clumps
of three enemies with none of its own, shields wounded fighters with a
Defensive Matrix, EMPs 150 shields, irradiates the biggest organic unit,
sieges within 12 cells and unsieges with none in 13. Not simulated: Stim
Packs, Spider Mines, Burrow, Recall, Stasis Field, Infestation, Dropship
and Shuttle transport.

## Resource strip and command-card input (2026-10-11)

**Confirmed native assets.** This investigation used the same original-disc
`stardat.mpq` fingerprint recorded above; it did not inspect or execute
`starcraft.exe`. The extracted files have these SHA-256 fingerprints:

| File | SHA-256 |
| --- | --- |
| `rez/statres.bin` | `00220598238d8f702fa41a80faa4043ed3f2973c91fdc96b57945fdbfd8b98c1` |
| `game/icons.grp` | `cb81835f98201c12dcacbee820ab47fcf6eb561ec2ffc74856f7e1790889a881` |
| `unit/cmdbtns/cmdicons.grp` | `966a89921788e7f3305c06bba64b924c187275f566bc045633daff6648b787d0` |

`statres.bin` starts at `(220,0)` with a `420×20` root. Six numeric
controls occupy the top row, with 66-pixel fields starting at x=300, 368,
436, 504 and 572 (the leftmost is 69 pixels at x=229). `game/icons.grp`
contains twelve frames on a `64×64` canvas; frames 0, 2 and 5 are `14×14`
mineral, gas and supply pictures. The pinned Stargus
`scripts/gameui.lua` independently places those frames at x=436, 504 and
572, y=3, and their numbers at x=452, 520 and 588. The HUD now draws those
native frames and values in one top row. The earlier separate “Minerals”,
“Gas” and “Supply” strings were an engine placeholder, not retail layout.

**Confirmed command input.** `statbtnt.bin` supplies nine `36×34` slots.
`cmdicons.grp` has 365 frames on the same canvas; its Move frame 228 has a
`27×28` visible crop and Build Structure frame 234 a `22×20` crop. A trace
at `M_MenuResponder` showed the build-page press and release hitting slot 7,
the Supply Depot press and release hitting slot 2, then a world click at a
valid cell dispatching `TC_CONSTRUCT`. `test_gameplay` now sends SDL mouse
events through the real HUD at both 640×480 and 1280×960: three Command
Center clicks queue three SCVs, and an SCV build-page/product/world-click
sequence starts a Supply Depot and spends 100 minerals. This disproves the
hypothesis that the shared menu responder drops all StarCraft build clicks.
The old test had invoked button routines directly and missed this path.

**Engine behavior chosen from the native geometry.** The UI copy of each
command glyph now centers its cropped pixels within the `36×34` slot.
Gameplay GRP ground points remain untouched. A Command Center with a queued
unit now shows its queue count, and the card displays only products that the
selected maker can currently accept and afford. This removes bright buttons
that previously ignored clicks because prerequisites, supply, queue state or
resources rejected the order. The exact retail dimming or visibility of an
unavailable command remains **unknown**; no executable drawing path was
traced, and the current hide rule is an explicit engine UI choice.

## Production pipeline and building controls (2026-10-11)

**Confirmed native assets and reference layout.** No executable instruction
was inspected in this investigation. The original-disc assets and the pinned
Stargus checkout (`2a4d54604949e4772f6638a8412c8ebd62444044`) are the
evidence. `scripts/gameui.lua` sets one active training icon at `(240,396)`
and four pending icons at `(240,434)`, `(278,434)`, `(316,434)`, `(354,434)`
on the 640×480 console. `scripts/ui.lua` draws the progress track at x=278
and shows five blue frame slots. `scripts/menus/help.lua` says five units may
be queued and a queued unit may be cancelled by clicking its pipeline icon.
Blizzard's [SCV guide](https://classic.battle.net/scc/Terran/uscv.shtml)
independently confirms five SCVs per Command Center. The queue caption position
`(316,410)` and progress y=422 are **inferred from the user-supplied retail
screenshot and Stargus panel placement**, not an executable trace.

| Native file | SHA-256 | Finding |
| --- | --- | --- |
| `unit/cmdbtns/tcmdbtns.grp` | `dc5fbfca0065af2ac2fddc05b2708502363c39fd4503b53f6636d89b219f2945` | 37 frames on a 72×72 canvas; frame 2 is a 36×36 blue queue border, frames 6–10 are the blue numerals 1–5 |
| `unit/cmdbtns/zcmdbtns.grp` | `dc5fbfca0065af2ac2fddc05b2708502363c39fd4503b53f6636d89b219f2945` | Same bytes as the Terran file in this extraction |
| `unit/cmdbtns/pcmdbtns.grp` | `ff087333f0924e1934b2b5fcfc2fff42329afd0c2c20ce8611770575363e4315` | Race-specific queue border and numerals |
| `game/tpbrempt.pcx` | `270572ff03cb265affd815b097ec5e82beb22f6e042f27853bbef048f9a8c07c` | 108×9 empty progress track |
| `game/tpbrfull.pcx` | `d92e0567711375e155c0b8fdd2073a8844584ef7ce3d66265e22ea40b92fa74c` | 108×9 progress fill |

The native GRPs were decoded through `sc_decode_grp`, drawn as a temporary
37-frame contact sheet, and inspected at native palette colors. This disproved
the first assumption that Stargus's converted `pcmdbtns.png` frame numbers
could be used directly: its panel names frame 6 for a box, whereas retail GRP
frame 2 is the 36×36 blue box and frames 6–10 contain numerals. The temporary
diagnostic drawing was removed after the mapping was established. Reproduce
the dimensions with `od -An -t u2 -N6` on the GRP and the visible layout with
`SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_gameplay`, which writes
`/private/tmp/starcraft-queue.bmp`.

**Confirmed commands.** Stargus `scripts/icons.lua` maps Rally Point to native
command icon 286 and Cancel to 236. Its `scripts/terran/units.lua` places Rally
Point in command slot 6 (zero-based slot 5); `scripts/buttons.lua` places
Cancel Unit Training in slot 9 (zero-based slot 8). The user-supplied screenshot
shows these same two glyphs on the selected Terran Command Center. The panel
now sends `TC_SET_RALLY` with a world target and `TC_CANCEL_PRODUCTION` with a
pipeline slot index. A selected building stores its rally point on its mobj;
the production completion hook sends each newly trained mobile unit there.
Cancellation removes one queued unit, refunds its catalog cost, and restarts
the next unit only when the active slot was cancelled. **Unknown:** the exact
retail refund and active-slot timer rules were not traced from the executable;
these are current engine behaviors, not claimed native findings.

**Engine queue representation.** The first panel pass exposed a separate
limitation: the engine had only one product type plus a count, so a Barracks
could not retain the order Marine, Firebat, Marine. `production_t` now keeps
the active product and a bounded array of pending products. StarCraft accepts
different unit products on the same maker; non-unit products and games that
lock unit queues retain their existing single-product rule. Completing or
cancelling an active product promotes the next entry with its own build time;
cancelling a pending slot shifts only those later entries. The UI draws each
slot's catalog glyph, and supply reservations sum the actual pending types.
`test_units` reproduces the Marine/Firebat/Marine sequence, removes the middle
Firebat, then verifies release order and refund. This is a necessary engine
representation correction, not a claim that an executable queue structure was
recovered.

The prior `Training %` text in the HP field was a temporary engine substitute;
the HP value is again shown under the wireframe while native queue icons,
caption and progress occupy their own status widgets. The queue widget owns
its assets and callbacks in `m_status.c`; `m_menu.c` retains the screen table
and command-card refresh. The gameplay test verifies the rendered bar changes
with time, queue-slot and Cancel clicks change resources and depth, and a
completed SCV receives its building's rally movement order. `test_zerg`
also verifies that a larva's Zergling morph inherits its hatchery's rally
target.

## Selected-unit status, equipment and compact font (2026-10-11)

**Scope and evidence.** This pass examined the original-disc assets and the
user-supplied retail screenshot of Sarah Kerrigan, not `starcraft.exe`.
Blizzard's [original manual](https://ftp.blizzard.com/pub/misc/StarCraft.PDF)
calls the two bottom boxes **Equipment** (armor and weapon upgrade status),
not carried-item inventory. Stargus at pinned commit
`2a4d54604949e4772f6638a8412c8ebd62444044` maps armor to
`cmdicons.grp` frame 292 and piercing damage to frame 290 in
`scripts/ui.lua`; `dataset/palettes.json` selects the native `ticon-0`
palette for these command icons. The retail screenshot confirms the two
blue-framed boxes, unit rank, personal kills, and a second number under HP.
The subsequent user-supplied SCV screenshot confirms that ordinary workers
also show “Private”, “Kills: 0”, and both equipment boxes.

| Native file | SHA-256 | Confirmed finding |
| --- | --- | --- |
| `rez/statdata.bin` | `9ef01fd2900787518642b496ce1199253ba96ff205176f462410a8340a65d41f` | Wireframe ID 1 at (168,388), name ID 65531 at (240,388), HP ID 65529 at (160,452), second status ID 65528 at (160,464), label slots 65516/65515 at (244,404)/(244,418), equipment slots 9/10 at (242,439)/(281,439), all relative to the 640×480 console |
| `arr/units.dat` | `dc7b8b59bb14a3ba67829926ad50e8d363032a351299e5087f790ed09616619d` | Column 11, byte offset 4524, is a unit's rank/sublabel selector; Sarah Kerrigan row 16 has value 17 |
| `rez/stat_txt.tbl` | `e1f4144bbe26383f93e37f694de5d92126cf5de793f21c41e6a0c08f7930b1a1` | This disc has 1185 strings; one-based label `550 + rank` resolves Kerrigan's 17 to label 567, “Lieutenant” |
| `install/files/font/font10.fnt` | `10dcf7cf3ee78f29f20992d4608e4f6c9b1c8f26d502b2e70794b437033c27f9` | Native compact game font, line height 13, fits the status rows |
| `unit/cmdbtns/ticon.pcx` | `13aafd5f42546f35518bb375f8a38ae3bd82dfb74366061cfde874bb0b9d197b` | Supplies the command icon palette and first-16-color mapping |

**Implementation consequence.** The C catalogue now emits the rank text
from each `units.dat` row and this disc's `stat_txt.tbl`; `m_status.c` owns
the native status controls and uses `font10` for their centered text. A
StarCraft mobj keeps its own kill count, incremented at the common lethal-hit
point when an enemy unit is credited as killer. The screenshot's `221/250`
confirms Kerrigan's 250 maximum energy; applying that maximum to the other
spellcaster heroes is an **inference** pending an executable or retail-data
trace.
Armor and weapon badges show the current upgrade level for the selected
owner's catalog upgrade IDs. The exact retail icon tint remains **unknown**
without an executable palette trace. The current `ticon-0` translation is
native-source based, not a visual color correction.

**Disproved assumption.** Newer PyMS tables place rank strings at a different
base. Applying their `1302 + rank` index to this original-disc 1185-string
table yields no label; the checked disc gives Kerrigan's “Lieutenant” at 567.
Likewise the prior 16-pixel game status font produced oversized labels in
the available 14-pixel control rows.

**Correction (2026-10-11, user-reported Command Center label).** `font10`
still makes “Terran Command Center” 141 pixels wide inside the native
152-pixel name control. The user-provided retail screenshot shows a noticeably
narrower label. The original disc's `install/files/font/font8.fnt` (SHA-256
`33b56e39c0bde96834b3c1ad8e8b90e91e7f518e6209dcd1124c43399907ed01`)
has an 11-pixel line height and renders that name 119 pixels wide. The status
panel now uses this native font for its name and other selected-unit labels;
the game palette still comes from `game/tfontgam.pcx`. This supersedes the
`font10` implementation statement above. The `statdata.bin` name record's
flag word is `0x00010000` at control ID 65531. PyMS labels that flag as
font14, which conflicts with the observed retail label size; the original
EXE's status-specific font dispatch is **unknown**, so that flag alone is not
treated as a rendered-size rule. The earlier 16-pixel choice and the later
13-pixel choice were both too large for the supplied screenshot.

Reproduce the measured widths and selected-building screenshot with
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_gameplay`:
`/private/tmp/starcraft-command-center-status.bmp`. The test checks the
11-pixel font height and 119-pixel name width.

Reproduce with `build/sc_catalog data/STARCRAFT/native` (Kerrigan is row 16)
and `SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_gameplay` (writes
`/private/tmp/starcraft-hero-status.bmp` and
`/private/tmp/starcraft-scv-status.bmp`). The test checks rank, personal
kills, energy, compact font and both equipment controls.

**Weapon-icon correction from the SCV screenshot.** Stargus's fixed frame
290 was a simplified panel mapping, not the retail icon rule. The original
`arr/weapons.dat` (SHA-256
`03551df8800a01ec1e99e3648ece6deb83c054588f52967ba76c1d85c92be461`)
has 100 parallel records and a 16-bit `icon` column at byte offset
`40 × 100`. Weapon 13, the SCV's Fusion Cutter, points to `cmdicons.grp`
frame **329**; weapon 3, Kerrigan's C-10 Canister Rifle, points to frame
**324**. The worker and hero screenshots visibly have different weapon
pictures. `sc_catalog` now carries that native icon ID into each weapon row,
and the status box selects it from the selected unit's ground weapon (or air
weapon when ground is absent). The armor picture comes from the unit's
`upgrades.dat` armor-upgrade icon, frame 292 for these Terran units. Temporary
`OPEN_RTS_DEBUG_SC_EQUIPMENT` logging confirmed SCV 292/329 and Kerrigan
292/324 before the logging was removed. The gameplay test asserts those
frame IDs and verifies “Kills: 0” on the SCV. It also checks that a worker's
construction progress caption does not cover the rank and kills lines;
production progress belongs to the selected building's panel.

## Stargus HUD availability and interaction audit (2026-10-11)

**Scope/provenance.** This investigation used the pinned local Stargus
`2a4d54604949e4772f6638a8412c8ebd62444044` and Stratagus
`3d87c93f7fd8c0b62ee1be5df0a6d9efc72ca6cc` sources. No retail executable
was examined or run; there is no new executable fingerprint or address claim.
The user's `Screenshot 2026-10-11 at 13.59.36.jpg` shows **open-rts**, with
zero minerals, one SCV training, and no SCV command icon. It is evidence of
our defect, not evidence of retail visibility rules. Native artwork and file
fingerprints remain those recorded in the preceding HUD sections.

**Confirmed cause, disproven earlier choice.** Temporary
`OPEN_RTS_DEBUG_CARD` logging in `product_ready` printed maker/product IDs,
minerals, gas, cost, affordability and queue depth. The card refresh was
using both `R_CanAfford` and producer acceptance to decide visibility.
Spending the last 50 minerals on an SCV therefore removed the button.
The earlier section's deliberate "accept and afford" hide rule is
superseded: it does not match the Stargus behavior requested by the user.
The diagnostic was removed after regression coverage reproduced the failure.

**Confirmed reference behavior.**

- Stratagus `src/ui/botpanel.cpp::IsButtonAllowed` checks dependencies for
  train/build/research, not funds or supply. `DoClicked_Build`,
  `DoClicked_Train`, and `DoClicked_Research` check costs/limits at activation.
  Training remains visible while training when queues are enabled.
- Each Stargus `DefineButton` supplies a fixed `Pos`, `Level`, and `Key`.
  Command Center SCV is position 1 with S; Barracks Marine/Firebat/Ghost
  use positions 1/2/3 and M/F/G. Unavailable products must not shift later
  products into their positions. SCV Engineering Bay/Missile Turret/Academy
  occupy positions 5/6/7, correcting our old Academy-first order.
  Drone basic construction has six products with a gap at position 6;
  Hydralisk Den is position 7. Its advanced page starts with Spire, not the
  ninth entry of a shared worker catalog.
- `DoClicked_SelectTarget` and `DoClicked_Build` switch to level 9,
  which `scripts/buttons.lua` defines as Cancel only. Selection changes
  invalidate the pending command. Our target copies the menu item outside
  the nine displayed slots so refreshing Cancel cannot overwrite the order.
- `UpdateButtonPanelMultipleUnits` checks group commands against all units;
  same-type selections use their type's card. `DoClicked_Train` chooses the
  same-type producer with the shortest training queue. Our implementation
  additionally skips a maker that cannot currently accept that product.
- `DoClicked_CancelTrain` sends slot -1. In
  `src/action/command.cpp::CommandCancelTraining`, -1 cancels **all** training;
  a nonnegative slot cancels just that entry. The three action files
  `action_train.cpp`, `action_research.cpp`, and `action_upgradeto.cpp` use
  100-percent cancellation refunds. Our previous command-card Cancel of
  slot zero is superseded; pipeline icon clicks still cancel one slot.
- Research/upgrading switches to a cancel-only card in
  `UpdateButtonPanelSingleUnit`; `mainscr.cpp::DrawUnitInfo_single_selection`
  uses one icon rather than a five-place training queue for those orders.
  `gameui.lua` places eight cargo icons at x=240/276/312/348 and y=396/433;
  `mainscr.cpp` draws boarded passengers. Clicking our cargo icon now sends
  the passenger's stable ID with `TC_UNLOAD`; the simulation verifies it
  belongs to the selected transport before unloading that passenger.
- `IsButtonAllowed(Unload)` requires passengers. Hatchery/Lair/Hive scripts
  provide Select Larva at position 1 (S), rally at position 2 (R), and
  building morph at position 7. Their larva card belongs to selected larvae,
  avoiding the collisions created by our previous combined building/larva
  card. We select the hatchery's live free larvae as a group; the reference
  callback repeatedly selects a single nearby larva.
- `DrawPopup`/`DrawPopupCosts` and the status-line code in `botpanel.cpp`
  expose command names, resource/supply costs and spell energy. Our tooltips
  now show those values from the same catalog and supply calculation used
  for purchases (including two-per-egg products and morph supply deltas).
  `gameui.lua` places its status line at (172,350), used here for the latest
  engine message. The previous StarCraft HUD never displayed `chat_text`,
  making purchase failures and chat invisible despite their engine lifetime.

**Implementation consequences and explicit engine choices.** Visibility now
uses tech prerequisites; funds, supply, power, queue capacity and local
producer restrictions are checked on click. Failed purchases display a
message without charging resources or changing the queue. All commands use
existing menu input and ticcmd dispatch. Production/status data is read from
the selected mobj; enemy queues are not shown. Switching between two objects
of the same type resets targeting, build pages and held input. Reinitializing
the HUD also clears this UI state.

Stargus has unfinished/conflicting definitions: its Starport Science Vessel
and Battlecruiser both claim position 3, multiple Protoss products share the
same key, and Terran Liftoff is wired to the ordinary move action. We do not
copy those defects: Battlecruiser uses position 4; the C product table assigns
unique mnemonic keys to the overlapping/unfinished cards. The new tooltip
box above the command panel is an engine layout, not a claimed retail popup
rectangle. Notification lifetime follows the existing engine five-second
message convention. Native GRP/PCX artwork is unchanged; no assets are generated.

Our Zerg runtime temporarily changes a larva/mutalisk into an egg/cocoon.
Cancelling a newly exposed morph status icon restores the product's original
maker type before removing its order; otherwise it leaves an inert egg.
Buildings already retain their original type until completion. This is a
required correction to our representation, not an executable-derived rule.

**Remaining gaps/unknowns.** This is broader HUD interaction coverage, not
complete Stargus or retail parity. Repair, Hold Position, attack-move,
Patrol, worker Return Cargo, and building Liftoff need corresponding
simulation behavior before their controls can be exposed correctly. Research
and spell cards retain numeric hotkeys where there is no mapped command;
research positions are stable by upgrade family. Exact disabled icon colors,
retail popup appearance, damaged wireframes, full shield/energy/equipment
panels and race-specific details are not established by this investigation.
Construction sites still live on workers in this engine rather than as
selectable unfinished buildings, so their separate cancel-construction panel
cannot yet follow the reference lifecycle. These limitations must not be
reported as complete HUD fidelity.

**Reproduction.** `make` and `make test-starcraft` rebuild and exercise all
StarCraft tests with `SDL_VIDEODRIVER=dummy`. `test_gameplay::command_card`
reproduces spending the final 50 minerals and checks that a further click
preserves queue depth and resources while showing "Not enough minerals".
It writes `/private/tmp/starcraft-zero-minerals.bmp`, with the SCV button
still visible. `hud_contract` covers mouse and S hotkey activation, full
queues, supply and gas rejection, shortest-queue selection, same-type target
reset, mixed selections, fixed worker slots, research, individual unloading,
empty transports, enemy queue privacy, larva selection/morph cancellation,
and the Zerg advanced Spire page. Existing tests retain scaled mouse input,
queue progress, per-slot refunds, rally, spell and status coverage.

**Verification outcome.** Final `make -j4`, focused `test_gameplay`, and
headless `starcraft --check` passed (64×64 Terran 01, 46 units, 10 vents,
4,844 terrain tiles). All 16 StarCraft test programs passed across the suite
run and its continuation: sandbox networking stopped `test_multiplayer`,
then both it and `test_native` passed with local socket access; the remaining
seven programs passed afterward. The last selection/no-larva and stale-cargo
checks passed in the final gameplay rerun. Zero-mineral and startup BMPs
were rendered and visually inspected. Only the existing unused-helper
warnings in `test_mission.c` appeared during the suite relink.

### Regenerating hit points (2026-11-12)

**Confirmed in OpenBW, not independently executable-verified.** At OpenBW
`4b046d5f65302b10cb0a745f0fecd37ec85b20a8`, `bwgame.h`
`update_unit_values` checks the completed unit's `units.dat` regenerate
flag, positive health and its maximum, then adds 4/256 hit points per 24 Hz
frame, capped at the type maximum. The visible and hidden unit update paths
both call it; the check does not exclude invincible or disabled units.
Stargus also sets `RegenerationRate` on its Zerg unit/building definitions,
but its value is not used as the retail timing evidence.

The engine uses `units.dat` flag `0x80` and its existing fractional damage
(`sc.wound`), so regeneration heals both fractional and whole wounds without
a second HP representation. In-progress building morphs are excluded as the
engine's representation of an incomplete building; ordinary research does not
stop regeneration. This is an OpenBW-based implementation, not a claim that
all construction, stasis, or damage timing is verified against the executable.

Reproduce: `make build/bin/tests/starcraft/test_combat`, then
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_combat`.

### MTXM bit 15 and creep (2026-11-13; supersedes the 2026-11-12 finding)

**Correction: gameplay creep from MTXM bit 15 is not supported by the checked
evidence.** The earlier finding claimed pinned OpenBW decoded this bit into a
per-tile creep flag and used it for building placement. That reading was
incorrect. In pinned OpenBW
`game_types.h::tile_id::has_creep`, `raw_value` is `uint16_t` and the
expression is `((raw_value >> 4) & 0x8000)`. A 16-bit value shifted right by
four is at most `0x0fff`, so this test is always false; the loader's branch
which would set `flag_has_creep` is unreachable. The documentation in scmJS's
“How terrain is drawn” likewise says the high bit is drawn as the plain tile
and grants no Zerg building placement. Neither source is a retail executable
trace, so retail behavior remains unverified.

Open-rts still masks MTXM with `0x7fff` before CV5 lookup and normalizes
renderer tile IDs, but no longer retains bit 15 as gameplay state or lets it
satisfy creep-required placement. Creep from nearby Hatchery tiers and
colonies remains the separate existing approximation. CV5 flags are retained,
but now drive the separate CV5 placement rules below. VF4 walkability and
elevation remain independent terrain data. The
`test_map` fixture marks one map half with bit 15 and checks that graphics IDs
are masked on both halves while a Hydralisk Den is denied on both; the same
result is checked after repeated terrain loading and save/load reconstruction.
Reproduce with `make build/bin/tests/starcraft/test_map` and
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_map`.

### CV5 terrain placement flags (2026-11-13)

**Confirmed in pinned OpenBW and checked-in Badlands assets; not retail-trace
verified.** OpenBW `bwgame.h::load_tile_stuff` retains CV5 group's `+2` flag
word, and MTXM loading merges its unmasked terrain flags into each tile
(`bwgame.h` 20175–20195, 20393–20402). `game_types.h` assigns tile flag
`0x40` to `flag_has_creep` and `0x80` to `flag_unbuildable`. In
`can_place_building` (2347–2445), ordinary buildings reject `flag_unbuildable`
and `flag_partially_walkable`; non-Zerg buildings also reject `flag_has_creep`.
The separate Zerg creep-required branch instead requires `flag_has_creep` for
each footprint tile. `load_tile_stuff` derives `flag_partially_walkable` from
VF4 when a megatile has between 1 and 15 walkable minitiles out of 16
(20138–20164). This is distinct from the MTXM bit-15 check in
`tile_id::has_creep`, which is always false for its `uint16_t` input.

Open-rts now uses CV5 `0x40` and live Hatchery/Colony creep for Zerg
creep-required placement, and rejects both static and dynamic creep for
non-Zerg buildings. Zerg race is tested as the race bit (`race & 1`), because
the `units.dat` race field is a bit group and Hatchery/Lair/Hive have value 49.
Ordinary placement rejects CV5 unbuildable `0x80` and partially walkable VF4
megatiles. Refineries skip these terrain tests, matching OpenBW's early
refinery branch; open-rts still checks its existing exact build-on resource and
occupancy requirements. The `test_map` fixture uses Badlands CV5 group 1
(`0x40`) and group 12 (`0x80`); their tested megatiles are fully walkable in
VF4, so placement results isolate CV5 flags. It also checks a Hatchery on
creep, a non-Zerg building on dynamic creep, a refinery over a geyser on an
unbuildable CV5 group (all three race-specific refineries), and mutates a plain
VF4 record to one walkable minitile to verify ordinary placement is rejected.
It reloads the same map without `G_LoadLevelData` to verify dynamic creep still
blocks non-Zerg placement when terrain metadata is absent.

This is a terrain-rule subset, not full OpenBW placement parity: visibility and
exploration checks and special non-flag-beacon handling are not modeled. The
shared `P_BuildingCellClear` also rejects wholly unwalkable VF4 cells, including
for creep-required Zerg buildings, while OpenBW's partial-walkability mask
alone does not reject a fully unwalkable megatile. No retail executable trace
establishes these rules. Reproduce with
`make build/bin/tests/starcraft/test_map` and
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_map`.

### Terran building fire (2026-11-12)

**Confirmed in OpenBW, not independently executable-verified.** Pinned OpenBW's
[`update_unit_values`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L1209-L1252)
applies 20/256 HP direct damage per 24 Hz frame to completed grounded or
flying Terran buildings when the visible rounded-up HP percentage, truncated
to an integer, is at most 33. The check is inside the completed-unit branch.
Its `unit_deal_damage` does not check invincibility. Weapon damage has its own
invincibility check. Stargus's Terran building definitions also implement
burning with their own 30% threshold and `BurnDamageRate`.

Locally, foundations already have building mobjs. The burn predicate in
[`p_combat.c`](../games/starcraft/p_combat.c) requires a Terran building with
positive maximum HP and `hp * 100 / max_hp <= 33`. It excludes a placed
construction record whose product class is building and whose actor id matches
the unit type. Local `mo->hp` is the rounded-up integer representation of raw
HP, retained as `mo->hp * 256 - mo->sc.wound`. OpenBW's `unit_hp_percent` also
rounds raw HP up before computing the integer percentage
([`bwgame.h:1203–1207`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L1203-L1207)).
Burn damage accumulates in `sc.wound` and each
whole HP point goes through `P_DamageMobj`. Repair can stop burn by raising HP
above the threshold. Weapon and spell target filters retain their invincibility
checks. Direct effects, including fire and explicit scenario kills, can bypass
them. The unused saved `guard_hp` field was removed, so the save signature
rejects prior incompatible StarCraft saves. Fire visuals and native audio are
not established by this change.

Reproduce with `make build/bin/tests/starcraft/test_combat` and run
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_combat`.

### Trigger energy and shield actions (2026-11-12)

**Superseded field conclusion:** the checked-in PyMS `FileFormats/TRG.py` normal-action
catalog assigns 50 to Modify Unit Energy and 51 to Modify Unit Shield Points.
Both use the same player, quantity, unit, location and percentage arguments as
Modify Unit Hit Points (49). `action_percentage` stores a value from 0 to 100
in the third action field, at byte +8 of the 32-byte CHK action. The quantity
is the modifier byte at +27. PyMS's `action_percentage` is inconsistent: its
compile path writes field 2 (+8), while its decompile validation reads field 5
(+20). The earlier +8 conclusion followed the former and was wrong.

**Corrected format, reference-defined:** eudplib `stockact.py` constructs
actions 49–51 with `percent` as the sixth dword, at +20, and `action.py`
documents the action layout. open-rts now reads +20. Mission fixtures put
different values at +8 and +20 to verify the correction. This is tool-source
evidence, not a retail executable trace; source links are in `REFERENCES.md`.

**Inferred implementation:** these actions set the selected units' energy or
shields to the specified percentage of their current maximum, initializing
unit combat state first. Energy uses the existing reactor-aware maximum and
shields use the native unit definition; values above 100 are clamped. The
retail handling of malformed percentages, fractional rounding, and upgraded
energy maxima has not been verified. Reproduce the selected-unit/count and
percentage checks with `env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_mission`.
PyMS defines Location fields for actions 49–51. Open-rts now uses a stored
modified Anywhere MRGN record for those actions, retaining whole-map behavior
when the 64th location is absent. This remains a CHK-field inference because
the checked OpenBW action switch does not implement 49–51. `test_mission`
checks inside and outside units for hit points, energy and shields.
PyMS `action_qnumber` encodes All as zero and finite quantities as 1–255;
All is not restricted to 256 objects. The checked OpenBW revision
`4b046d5f65302b10cb0a745f0fecd37ec85b20a8` has no action 50 or 51 case in
`bwgame.h::execute_trigger_action`, so it does not establish their semantics.
The engine starts combat state only on selected units that have the relevant
energy or shields; the native handling of ineligible units when a finite
quantity is specified remains unknown.

### Trigger resource amounts (2026-11-12)

**Confirmed reference behavior:** pinned OpenBW `bwgame.h` action 52 iterates
units in the chosen location, matches their owner and location elevation, then
calls `set_unit_resources` with the second group field (CHK action +20). That
setter affects resource units and changes mineral animation at resource
thresholds. PyMS identifies this action as Modify Unit Resource Amount and
encodes player, quantity, location and amount; a zero quantity means All.
OpenBW's case does not apply the quantity field, so retail finite-count
behavior remains unknown. **Superseded:** open-rts previously followed that
case and ignored the count. The eudplib `stockact.py` constructor instead
encodes a count at +27 and describes a bounded quantity; open-rts now honors
that field, with zero meaning All. This is a tool-reference choice rather than
a retail executable finding. It supports explicit neutral player 12 (slot 11)
and changes deposit stock rather than player stock. The existing runtime
filters by the selected location's elevation exclusions, matching OpenBW; the
new regression test verifies that path. Its mineral threshold animation
remains unmodeled. Amounts above INT_MAX are clamped to the engine's signed
deposit range.
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_mission` exercises
neutral selection, one-unit and All counts, elevation filtering, and a decoy
value at +8.
The action has no unit-type selector: only resource unit types qualify. All
Players includes neutral slot 11. Location 64 uses its stored MRGN bounds when
present, as OpenBW's one-based location lookup does; without the record it
retains the whole-map fallback. A built refinery takes over the geyser's vent
source in `game/g_game.c`; selection therefore uses the refinery owner's slot.
Restoring a refinery's stock reopens an inactive vent, while an unbuilt geyser
remains inactive. This vent transition is an engine representation of
resource-unit state, not a traced retail instruction.

### Bring condition uses modified Anywhere bounds (2026-11-12)

Pinned OpenBW `bwgame.h::test_trigger_condition` sends Bring (condition 3) to
`trigger_bring_count(st.locations.at(c.location - 1))`; this includes MRGN
slot 64, so modified Anywhere uses that stored box. `count_units` now uses the
shared trigger-location lookup for location-bearing comparisons, including
Bring and Most/Least-at variants. Location 0 retains the runtime's whole-map
fallback, while out-of-range IDs produce no match. `test_mission` checks
location 0, ordinary location 1, modified Anywhere 64 with inside/outside
Marines using Exactly 1 and At Least 2, and invalid location 65.

### Move Unit uses modified source and destination Anywhere (2026-11-12)

PyMS `FileFormats/TRG.py` identifies action 39 as `MoveUnit` with both a
source `Location` and a `DestLocation`. The checked-in MRGN format stores the
modified Anywhere region at location64, so `move_units` now uses that record
for source membership and destination centering. This is a format-based
inference: the pinned OpenBW `execute_trigger_action` does not implement action
39, so it does not confirm Move Unit runtime behavior. `test_mission` checks
modified Anywhere independently as source and destination, plus the existing
whole-map fallback when no MRGN location table is present. Other location
actions retain their existing handling unless separately supported and tested.

### Center View uses modified Anywhere bounds (2026-11-12)

PyMS `FileFormats/TRG.py` maps action 10 to Center View with a Location field.
`look_at` uses the trigger-specific location center, so location64 centers on
its stored MRGN bounds and falls back to the whole-map center when no full
location table exists. This follows the CHK location-field convention; the
pinned OpenBW trigger action switch does not implement Center View.
`test_mission` checks both modified and missing-record locations.

### Kill/Remove at Location uses modified Anywhere (2026-11-12)

PyMS `FileFormats/TRG.py` defines action 23 as Kill Unit At Location and action
25 as Remove Unit At Location, each with a Location parameter. The runtime now
uses the MRGN-backed location64 box for these two location-specific actions.
Pinned OpenBW reads the stored location for action 25; action 23 follows the
CHK field layout as an inference. Actions 22 and 24 remain global Kill/Remove
actions and keep their whole-map selection. `test_mission` verifies that
modified Anywhere affects only the inside Marine for actions 23 and 25, while
actions 22 and 24 affect both Marines.

### Set Invincibility and Create Unit use modified Anywhere (2026-11-12)

PyMS `FileFormats/TRG.py` maps action 43 to `SetInvincibility`, and
`PyTRG/HelpText.py` states that it applies to the selected unit and player at a
Location. Pinned OpenBW does not implement action 43, so using location64's
stored MRGN bounds here is a format-based inference. The test places two
Marines on opposite sides of modified Anywhere and confirms only the inside
Marine becomes invincible.

PyMS maps action 11 to `CreateUnitWithProperties` and action 44 to `CreateUnit`;
both carry a Location field. Pinned OpenBW `bwgame.h::execute_trigger_action`
case 44 reads the stored location's center when creating units. The shared
creation path therefore uses the stored MRGN bounds for location64 in both
actions. Applying that behavior to action 11 follows its matching CHK location
field and common center placement, but is not independently implemented by
OpenBW. Tests verify both actions create at modified Anywhere's center and
that location 0 retains its whole-map center.

Pinned OpenBW `bwgame.h::trigger_create_unit` clamps creation positions, snaps
building positions to the placement footprint's 32-pixel tile grid, then calls
`can_place_building` before spawning (18073–18084). Open-rts applies snapping
and its shared `P_CanPlaceBuilding` checks to building units created through
actions 11 and 44; action 44 is directly shown calling the OpenBW helper, while
action 11's shared-path behavior is an inference. `test_mission` checks an
off-grid Supply Depot center and rejects occupied, blocked, and creep-less
footprints. The shared placement check covers modeled footprint, terrain,
occupancy, creep, psi, and build-on-type rules, but does not reproduce OpenBW's
owner visibility or all special refinery/resource-depot rules. Trigger
creation still does not charge resources or run construction side effects.
Before the building-specific path, OpenBW clamps every created unit's collision
box to map bounds with `restrict_unit_pos_to_bounds` (698–704, 18073–18079).
Open-rts uses the existing units.dat-derived collision bounds for that clamp;
`test_mission` checks mobile creation at both map corners.
The owner is passed into the placement rule: OpenBW's psionic-matrix check
filters Pylons by that owner (2340–2345, 2378–2380). The trigger path now
checks the selected recipient's psi rather than accepting any player's Pylon;
`test_mission` contrasts an owned and an enemy Pylon.
OpenBW's trigger helper creates a new unit and initializes resource units
afterward (18104–18112); unlike the separate worker `build_refinery` path
(2845–2858), it does not morph the geyser. The resource fixture therefore
keeps the underlying geyser vent and the trigger-created refinery's independent
resource vent. Its native owner-visibility exception for refinery placement
is still not modeled.
OpenBW rejects trigger-created types whose `staredit_availability_flags`
omit bit `0x02` (`trigger_create_unit`, 18073–18074). The SC catalog now carries
the complete DAT u16 column 53 for all 228 rows by `tools/sc_catalog`: byte
offset 18736 in classic DAT and 19420 in expanded Brood War DAT. Action 11
shares the action 44 implementation here as a format inference. Tests check
DAT rows Marine=207, Interceptor=196, and Vespene Geyser=2, then confirm that
both creation actions reject Interceptor. This static editor/listing flag is
separate from per-player PUNI build availability.

### Give Units and Modify Hangar Count use modified Anywhere (2026-11-13)

PyMS `TRG.py` assigns action 48 (`GiveUnitstoPlayer`) and action 53
(`ModifyUnitHangerCount`) a Location field; `HelpText.py` describes both as
selecting units at a location. Neither action is implemented in OpenBW's
trigger action switch, so use of the stored 64th MRGN record for modified
Anywhere is a CHK-field inference. Open-rts retains whole-map selection when
the 64th record is absent. `test_mission` puts matching units on opposite
sides of the modified bounds and verifies only the inside Marine transfers
owner or the inside Carrier receives hangar units.

### Trigger Order and Comment (2026-11-12)

**Confirmed reference:** pinned OpenBW `bwgame.h::execute_trigger_action`
case 46 selects matching player, unit type and source location and orders
mobile units to the destination location's center. Modifier 0 is Move, 1 is
Patrol and 2 is Attack Move. PyMS `TRG.py` identifies action 47 as Comment,
not Order. The previous engine treated 47 as an order and ignored 46. The
engine now dispatches those orders through its existing player-order path and
ignores Comment. This does not yet reproduce OpenBW's location elevation
filter, burrowed-unit unburrowing, or all of its special unit exclusions; patrol
uses the engine's tile waypoint representation. Run `env
SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_mission` for all three
order modes, unit selection and the Comment regression.
The trigger patrol test runs through the destination and back to its starting
cell. Action 46 uses the stored MRGN bounds for location 64 (modified Anywhere)
when that record exists; the general `loc_box` helper retains its whole-map
handling of IDs 0 and 64 for its other callers. The order path also applies
location elevation exclusions and unburrows selected burrowed units. Patrol
still uses the engine's tile waypoint representation; other special-unit
exclusions and exact retail order behavior remain unverified.

### Most Kills trigger condition (2026-11-12)

**Confirmed format mapping:** PyMS `FileFormats/TRG.py` maps condition type 8
to `MostKills`, and `PyTRG/HelpText.py` describes it as the current trigger
owner having the most kills of the selected unit. Its encoder in eudplib's
`stockcond.py` writes type 8 and the selected unit ID; it does not define
runtime comparison behavior. Pinned OpenBW `bwgame.h::test_trigger_condition`
does not implement type 8 and falls through to its unknown-condition error.

**Implemented reference behavior:** open-rts compares the trigger owner's
stored kill count for the requested unit against every other active modeled
slot (0–7). Equal counts qualify as Most Kills, following Staredit Network's
mapmaker documentation that tied players both have the most. `Any Unit` (ID
229) sums the per-unit counters. The zero-kill case treats every tied zero as
the maximum; this is an explicit inference from the maximum comparison, not a
verified retail rule. Neutral/rescuable owners within slots 0–7 participate
when active; players 8–11 are outside the current runtime model. No retail
executable trace established tie, zero, or neutral-slot details.

The synthetic CHK cases in `test_mission` cover a sole leader, tie, lower
count, zero tie, inactive-slot decoy, active neutral slot, and Any Unit total.
Reproduce with `env SDL_VIDEODRIVER=dummy
build/bin/tests/starcraft/test_mission`.

### Least Kills trigger condition (2026-11-12)

**Confirmed format mapping:** PyMS `FileFormats/TRG.py` maps condition type 18
to `LeastKills`, and `PyTRG/HelpText.py` describes it as the current player
having the least kills of the selected unit. This identifies the CHK condition
and intended owner but does not establish runtime ranking details.

**Implemented behavior:** open-rts compares the trigger owner's stored kills
for the selected unit against other active modeled slots (0–7). `Any Unit`
(ID 229) sums the per-unit counters. Equal counts qualify as least, including
zero; this is an explicit inference from the minimum comparison, not verified
retail behavior. Neutral/rescuable owners in active slots participate, while
slots 8–11 are outside the runtime model. No retail executable trace confirms
the tie, zero, or eligibility rules.

The synthetic `test_mission` cases cover sole least, tie, higher count, zero
tie, Any Unit totals, inactive-slot exclusion, and an active neutral slot.

### Most Resources trigger condition (2026-11-12)

**Confirmed format mapping:** PyMS `FileFormats/TRG.py` maps condition type 10
to `MostResources`, and its condition parameter encoder stores `ResType` in
byte 16. The checked-in `resource_types` table maps selector 0 to Ore, 1 to
Gas, and 2 to Ore and Gas. `PyTRG/HelpText.py` describes type 10 as the current
player having most of the selected resource. These references establish the
CHK encoding and editor meaning, not retail runtime comparison details.

**Implemented behavior:** open-rts compares the trigger owner against each
other active modeled slot (0–7). Selector 2 compares the sum of Ore and Gas,
matching the existing Accumulate condition's combined-resource behavior.
Ties, including zero balances, qualify as most. The tie and zero rules are
inferences; the available mapmaker tie note concerns Most Kills and does not
verify Most Resources specifically. Neutral/rescuable owners in active slots
0–7 participate. Players 8–11 are outside the current runtime model. No
retail executable trace confirms these ranking details.

`test_mission` covers Ore, Gas, combined Ore and Gas, tie, zero tie, lower
balance, inactive-slot exclusion, and an active neutral slot.

### Least Resources trigger condition (2026-11-12)

**Confirmed format mapping:** PyMS `FileFormats/TRG.py` maps condition type 20
to `LeastResources` and uses the same `ResType` byte and 0/1/2 Ore, Gas, and
Ore and Gas selectors as Most Resources. `PyTRG/HelpText.py` describes it as
the current player having least of the selected resource. This confirms the
CHK/editor meaning, not retail tie or player eligibility behavior.

**Implemented behavior:** open-rts compares the trigger owner with all other
active modeled slots (0–7), with selector 2 summing Ore and Gas as in the
existing Accumulate condition. Equal balances, including all-zero balances,
qualify as least; this tie rule is an inference applied consistently with the
Most Resources comparison, not verified retail behavior. Active neutral slots
participate, and slots 8–11 remain outside the runtime model. No retail
executable trace confirms the comparison details.

`test_mission` covers all three selectors, tie and zero tie, a non-qualifying
higher/lower case, and an active neutral slot.

### Non Allied Victory Players trigger group (2026-11-12)

**Confirmed format mapping:** PyMS `FileFormats/TRG.py` names player group 26
`Non Allied Victory Players`. In pinned OpenBW `bwgame.h`,
`player_slot_active` includes neutral, rescue-passive, and unused-rescue-active
slots (18123–18131); `trigger_players_pred` accepts group 26 when the candidate
is not the owner and both directed alliance statuses are not 2
(18133–18148). In that source, status 2 is also the status used by the Allies
group; group 26 does not read a separate Allied Victory flag.

**Implemented behavior:** group 26 considers modeled active slots (OWNR 3–7)
except the current owner and excludes mutually allied slots. It excludes OWNR
0 (Inactive) and OWNR 8 (Closed, marked invalid by the checked-in PyMS CHK
definition), as well as other unsupported owner values. This includes active
neutral and rescue owners. Defeated human and computer controllers are excluded
using the per-player mission outcome state.
The runtime uses status 2 for a directed ally bit, so group 26 excludes a
candidate only when that status is present in both directions. The separate
Allied Victory mask does not affect this predicate. Neutral relation status 1
takes precedence over a coincident force-derived combat mask, following the
OpenBW neutral initialization; the source applies this initialization after
reset and before calling setup_f (20801–20818). The callback's possible
force-specific alliance changes are external to this header and remain
unverified. This group mapping is OpenBW reference behavior, not a retail
executable trace.

`test_mission` checks inclusion of active neutral and rescue slots, exclusion
of a closed slot with a deliberately higher matching kill count, and exclusion
of a mutually allied neutral slot.

### Directed Enemy, Ally and Neutral trigger groups (2026-11-12)

Pinned OpenBW `bwgame.h::trigger_players_pred` classifies groups 14, 15 and 16
from the current owner's directed alliance entry: Enemy is status 0, Allies is
status 2, and Neutral Players is status 1 (18133–18148). All groups exclude
the current owner and inactive slots. During load OpenBW sets status 1 in both
directions between every Rescue Passive or Neutral controller and all 12
slots (20805–20809); these are CHK OWNR 3 and 7. The runtime keeps this
three-state relation separate from combat alliance, Allied Victory and shared
vision, and stores the modeled directed edges in `neutral_relations`.

PyMS `TRG.py` maps Set Alliance Status values to Enemy, Ally and Allied
Victory (action 57). OpenBW does not implement action 57 directly; replacing
the directed neutral edge when this action selects a state is a format-based
inference. Tests cover normal and neutral current owners, status transitions
to Ally and Enemy in action selectors, all three groups in Accumulate
conditions, and a neutral target transferred by Give Units. Save/hash tests
cover the relation state. This is pinned OpenBW plus format-tool evidence,
not a retail executable trace.

### Highest/Lowest Score trigger conditions (2026-11-12)

**Confirmed format mapping:** checked-in PyMS `FileFormats/TRG.py` maps
conditions 9, 19 and 21 to `HighestScore`, `LowestScore` and `Score`, and
byte 16 to the `ScoreType` selector. Selectors 0–7 are Total, Units,
Buildings, Units and Buildings, Kills, Razings, Kills and Razings, and Custom.
PyMS help text says highest/lowest compare the current player's score type and
Score compares a selected player's score with a number.

**Implemented bounded behavior:** conditions 9 and 19 rank the current
owner's score against active modeled slots; condition 21 sums the selected
player group and applies its comparison with the requested quantity. Unit and
building values reuse the checked-in score panel formula: positive-HP mobjs
contribute their units.dat build score, recorded lost units contribute build
score, and kills contribute destroy score. The live-mobj filter matches
`m_menu.c:tally` (including its lack of a separate `remove` check). Resources
use gathered plus spent totals. Custom reads the per-player unsigned score
state written by Set Score action 27. Blizzard's FAQ also documents all score
types as variables for inactive players; direct Score and Set Score selectors
use saved per-type values for fixed non-player slots, while active players
retain the computed score categories. Direct Set Resources and Accumulate
selectors likewise operate on non-player slots. Strict
ranking lets ties qualify for both Highest and Lowest, an implementation
inference based on the Most/Least comparison rule and still unverified against
retail. PyMS defines action 27's Player/Modifier/Number/ScoreType fields and
Set/Add/Subtract operation codes. The implementation handles the Custom
selector for any eligible player and selectors 0–6 as variables for fixed
non-player slots. Unsigned 32-bit score Add wraps and Subtract floors at zero;
these are inferred from the stored representation and matching SetDeaths
arithmetic because OpenBW does not implement this action and retail score
overflow behavior is unverified. Resource Add/Subtract use a 64-bit
intermediate and clamp to `[0, INT_MAX]`, matching the engine's signed
resource storage; retail overflow behavior is also unverified. These are bounded model
formulas, not a retail executable score trace. `test_mission` covers
leader/tie/laggard comparisons for both ranking conditions, condition 21's
score selectors, and Set/Add/Subtract on Custom. `test_save` checks that the
custom score survives save/load and affects the consistency hash.

Blizzard's StarEdit [trigger FAQ](https://classic.battle.net/scc/faq/triggers.shtml)
explicitly says minerals, gas and all score types can be used as variables for
players who are not active in the game. Set Resources, Set Score and the direct
player forms of Accumulate and Score condition address OWNR Inactive (0) and
Closed (8) slots. The FAQ describes the general non-active case; PyMS marks
OWNR 8 as `Closed (Invalid)`, so including it as a variable slot is an
implementation inference, not a separate retail executable finding. Defeated
Human/Computer slots remain distinct: their OWNR value stays 5/6, and direct
variable selectors reject them even though `slot_active` excludes them.
Ordinary unit selectors continue to use `slot_active`; score groups do too,
since the FAQ does not define group membership. The runtime stores fixed
non-player categories 0–6 separately while active players keep computed scores;
Set Score on active categories 0–6 is not modeled because the FAQ only confirms
their use as non-player variables. Highest/Lowest Score has no player argument
and the FAQ does not state which inactive slots participate in ranking, so
ranking retains the active-player comparison pending stronger evidence. Mission
tests exercise OWNR 0 and 8 direct score reads/writes, defeated OWNR 5
exclusion, and inactive resource access.

### Scenario alliance and victory relationships (reference evidence)

PyMS `FileFormats/TRG.py` lists action 57's encoded statuses as Enemy (0),
Ally (1), and Allied Victory (2); its `CHKSectionFORC.py` defines separate
force bits 0x02 (allies) and 0x04 (allied victory). OpenBW's
`bwgame.h` `trigger_players_pred` treats group 26 as players for whom either
directional relationship is not status 2; this is the ordinary directed
alliance relation, separate from the CHK Allied Victory flag. Its unit code
treats nonzero relationships as allied. This is reference implementation
evidence, not an executable trace. The mission also retains a directional
victory mask alongside the combat mask, initializes it for forces with both
flags, and action 57 sets or clears it with the corresponding combat
relationship. The mask is saved with the mission and included in the lockstep
consistency hash. A diplomacy command that breaks an alliance also clears its
victory bit. The exact retail handling of a force with victory enabled but
allies disabled and of manual alliance changes remains unknown. Enemy, Ally
and Neutral trigger groups use the separate directed relation state described
above.

Reproduce with `make build/bin/tests/starcraft/test_mission` followed by
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_mission`; the fixture
covers statuses 0–2, force flags, bilateral plain Ally, and neutral-controller
overlap for group 26. OpenBW source:
https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h
OpenBW's `trigger_opponent_count` sums group 26 for each selected source
player, so Opponents now uses that same predicate, including active neutral
and rescue slots. The mission test exercises plain mutual allies, a one-way
ally, and neutral status overlapping force masks; `test_save` checks the
victory bit survives an engine save and that breaking and reforming an
alliance clears it.

### Direct selectors distinguish units from variables (2026-11-13)

Pinned OpenBW `trigger_players_pred` calls `player_slot_active(n)` before
matching any group, including direct player selectors 0–7 (18123–18135).
Ordinary unit selectors continue to follow this rule. Blizzard's official
StarEdit FAQ separately documents minerals, gas and every score type as
variables for players who are not active in the game, so direct
resource/score-variable selectors have a dedicated path for OWNR 0. OWNR 8
(`Closed (Invalid)` in PyMS) is also treated as a non-player variable slot;
that extension is an inference from the FAQ's non-active-player wording and
the CHK owner definition, not retail executable evidence. Defeated playable
slots retain OWNR 5/6 and are not variable slots. Tests cover OWNR 0, OWNR 8,
and defeated OWNR 5. This exception is limited to direct resource/score
selectors; ordinary unit lookups still skip inactive slots. The separate
resource-deposit path continues to handle owners 8–11 outside `in_group`.

Reproduce with `make build/bin/tests/starcraft/test_mission` followed by
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_mission`.

### Inactive slots do not own running triggers (2026-11-13)

Pinned OpenBW's TRIG loader registers running instances for slots whose
controller is occupied after setup, then checks direct player, force and
all-player enable bits (20769–20777). Its controller enum identifies Inactive
as value 0 and Open as value 6 (`game_types.h` 109–123). This confirms that an
inactive controller is excluded, but does not establish parity for every
controller that this runtime models as active. The runtime now rejects a
direct owner bit for a slot that `slot_active` classifies inactive, while
retaining its existing active neutral and rescue behavior. `test_mission`
compares a trigger enabled only for player 2 when OWNR marks that slot Human
versus Inactive; the action targets active player 0, so the test detects an
inactive owner executing it independently of player-group filtering. Bounded
OpenBW loader evidence, not a retail executable trace or a claim of full
controller parity.

Reproduce with `make build/bin/tests/starcraft/test_mission` followed by
`env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_mission`.

### Trigger coverage, leaderboards, portrait and AI script state (2026-11-13)

**Inventory.** `games/starcraft/p_trigops.c` classifies every TRIG action
(0-59) and condition (0-23) type, with names from PyMS `FileFormats/TRG.py`.
A type whose status is UNSUPPORTED is skipped, reported once per mission on
stderr (`starcraft: trigger action 5 (Pause Game) is not implemented and was
skipped`) and recorded in `sc_mission_t.warned_action/warned_condition`, which
`sc_trigger_reported` exposes to tests. A disabled action or condition is
skipped before this check and never reported. Occurrences count every record
in the 35 installed campaign `scenario.chk` files (tutorial plus 12 or 10
missions per race, including disabled records). Reproduce with
`tests/starcraft/test_triggers.c::inventory`, which rescans the files and
fails if the unsupported set in the campaigns differs from actions 5, 6 and 42.

| ID | Action | Occurrences | Status |
| ---: | --- | ---: | --- |
| 1 | Victory | 37 | supported |
| 2 | Defeat | 75 | supported |
| 3 | Preserve Trigger | 33 | supported |
| 4 | Wait | 236 | supported |
| 5 | Pause Game | 81 | supported (2026-11-13) |
| 6 | Unpause Game | 23 | supported (2026-11-13) |
| 7 | Transmission | 233 | supported |
| 8 | Play WAV | 144 | supported |
| 9 | Display Text Message | 120 | supported |
| 10 | Center View | 67 | supported |
| 11 | Create Unit with Properties | 452 | supported |
| 12 | Set Mission Objectives | 49 | supported |
| 13 | Set Switch | 152 | supported |
| 14 | Set Countdown Timer | 6 | supported |
| 15 | Run AI Script | 9 | partial |
| 16 | Run AI Script At Location | 89 | partial |
| 17 | Leaderboard Control | 1 | stored (saved, hashed; no presentation) |
| 18 | Leaderboard Control At Location | 0 | stored (saved, hashed; no presentation) |
| 19 | Leaderboard Resources | 1 | stored (saved, hashed; no presentation) |
| 20 | Leaderboard Kills | 0 | stored (saved, hashed; no presentation) |
| 21 | Leaderboard Points | 0 | stored (saved, hashed; no presentation) |
| 22 | Kill Unit | 11 | supported |
| 23 | Kill Unit At Location | 18 | supported |
| 24 | Remove Unit | 1 | supported |
| 25 | Remove Unit At Location | 4 | supported |
| 26 | Set Resources | 85 | supported |
| 27 | Set Score | 0 | supported |
| 28 | Minimap Ping | 27 | supported |
| 29 | Talking Portrait | 0 | stored (saved, hashed; no presentation) |
| 30 | Mute Unit Speech | 121 | supported |
| 31 | Unmute Unit Speech | 119 | supported |
| 32 | Leaderboard Computer Players | 2 | stored (saved, hashed; no presentation) |
| 33 | Leaderboard Goal Control | 0 | stored (saved, hashed; no presentation) |
| 34 | Leaderboard Goal Control At Location | 0 | stored (saved, hashed; no presentation) |
| 35 | Leaderboard Goal Resources | 0 | stored (saved, hashed; no presentation) |
| 36 | Leaderboard Goal Kills | 0 | stored (saved, hashed; no presentation) |
| 37 | Leaderboard Goal Points | 0 | stored (saved, hashed; no presentation) |
| 38 | Move Location | 25 | supported |
| 39 | Move Unit | 16 | supported |
| 40 | Leaderboard Greed | 0 | stored (saved, hashed; no presentation) |
| 41 | Set Next Scenario | 0 | supported |
| 42 | Set Doodad State | 69 | partial (traps; doors untraced) |
| 43 | Set Invincibility | 6 | supported |
| 44 | Create Unit | 0 | supported |
| 45 | Set Deaths | 0 | supported |
| 46 | Order | 0 | supported |
| 47 | Comment | 0 | no effect by definition |
| 48 | Give Units to Player | 0 | supported |
| 49 | Modify Unit Hit Points | 0 | supported |
| 50 | Modify Unit Energy | 0 | supported |
| 51 | Modify Unit Shield Points | 0 | supported |
| 52 | Modify Unit Resource Amount | 0 | supported |
| 53 | Modify Unit Hangar Count | 0 | supported |
| 54 | Pause Timer | 0 | supported |
| 55 | Unpause Timer | 0 | supported |
| 56 | Draw | 0 | supported |
| 57 | Set Alliance Status | 0 | supported |
| 58 | Disable Debug Mode | 0 | UNSUPPORTED (reported once) |
| 59 | Enable Debug Mode | 0 | UNSUPPORTED (reported once) |


| ID | Condition | Occurrences | Status |
| ---: | --- | ---: | --- |
| 1 | Countdown Timer | 15 | supported |
| 2 | Command | 206 | supported |
| 3 | Bring | 163 | supported |
| 4 | Accumulate | 7 | supported |
| 5 | Kill | 5 | supported |
| 6 | Command the Most | 0 | supported |
| 7 | Commands the Most At | 1 | supported |
| 8 | Most Kills | 0 | supported |
| 9 | Highest Score | 0 | supported |
| 10 | Most Resources | 0 | supported |
| 11 | Switch | 126 | supported |
| 12 | Elapsed Time | 75 | supported |
| 13 | Mission Briefing | 0 | supported; never true (retail never-stub, 2026-11-16) |
| 14 | Opponents | 0 | supported |
| 15 | Deaths | 7 | supported |
| 16 | Command the Least | 0 | supported |
| 17 | Command the Least At | 1 | supported |
| 18 | Least Kills | 0 | supported |
| 19 | Lowest Score | 0 | supported |
| 20 | Least Resources | 0 | supported |
| 21 | Score | 0 | supported |
| 22 | Always | 0 | supported |
| 23 | Never | 0 | supported |

Action 0 and condition 0 end a record's list. Action 47 Comment has no game
effect by definition. Condition 13 (Mission Briefing) and actions 58/59
(debug mode) do not occur in the campaigns; condition 13 is now classified
supported because it is retail's never-stub (see "Run AI Script gate" below),
not a missing handler. Actions 5 and 6 occur 81 and 23
times, so every campaign mission that uses them now logs the report; the
unsupported set in the campaigns is exactly actions 5, 6 and 42.

**What OpenBW establishes.** The pinned `execute_trigger_action` implements
only actions 1, 2, 3, 4, 15 (the `+Vi0` to `+Vi7` shared-vision scripts; any
other ID reaches `error("unknown ai script")`), 22, 24, 25, 26, 38, 44, 46
and 52. Everything else, including 5, 6, 17-21, 29, 32-37, 40 and 42, reaches
`error("unknown trigger action %d")`. `test_trigger_condition` implements
only conditions 2, 3, 12, 14 and 22. OpenBW's order executor errors on
`OpenDoor`, `CloseDoor`, `HideTrap`, `RevealTrap` and `EnableDoodad`, the
orders a doodad state change would issue. So OpenBW is not evidence for
the semantics of Pause Game, the leaderboards, Talking Portrait, Set Doodad
State or any AI script other than shared vision; the retail
`starcraft.exe` trigger executor was not traced in this pass (an attempt to
locate its action dispatch by jump-table and string scans found only the AI
bytecode interpreters and UI code).

**Pause Game / Unpause Game (5, 6): not implemented.** The reasons are the
missing evidence, not difficulty. Unknown and needing a retail trace: whether
triggers, Wait timers, the countdown and elapsed-time conditions keep running
while a trigger has paused the game, whether players can still issue commands
or unpause, and how it interacts with the player pause command
(`TC_PAUSE`). The shared driver skips the whole tic, mission tick included,
while `paused` is set, so a faithful implementation also needs a shared-loop
change. The trace that would settle it is the retail handlers of actions 5 and
6 and the main-loop use of the flag they set.

**Leaderboards (17-21, 32-37, 40): state stored, not displayed.** Parameter
fields follow PyMS: text at +4, location at +0, quantity at +20 and the unit,
resource type or score type in the unit field at +24; action 32 takes its
state from the modifier byte (4 set, 5 clear, 6 toggle). Each leaderboard
action replaces the active `sc_leaderboard_t`; the Computer Players flag
is separate. Every mission tick the per-player value is recomputed from the
measure of the matching condition: Control is Command (completed units),
Control At Location is Bring, Resources is Accumulate's current stock
(ore, gas or both), Kills is Kill, Points is the Score condition's value. Goal
variants and Greed store their quantity; the retail goal/Greed outcome and
the display are not applied. The state, values and flag are saved, validated
on load and hashed. Unverified inferences: that one leaderboard is active at a
time, and that each value is the same measure as the like-named condition.
Occurrences: action 17 once, 19 once, 32 twice.

**Talking Portrait (29): state stored, not drawn.** The action stores the unit
and its duration; the remaining time counts down by the elapsed milliseconds
and the portrait clears at zero (`sc_talking_portrait`). It does not occur in
the campaign TRIG records (only in briefing scripts). The in-game HUD has no
transmission portrait path, so there is no presentation yet.

**Run AI Script (15) and At Location (16).** The four script characters and
the raw location field (zero for action 15) are kept per trigger owner with a
run count (`sc_mission_t.ai_script`), saved and hashed. `+Vi0-7` and `-Vi0-7`
keep their native shared-vision behavior. Superseded 2026-11-16: the retail
owner gate and a native single-command interpreter now run before this
record is kept; see "Run AI Script gate and the utility interpreter" at the
end of this file. The rest of this paragraph describes what the engine did
before that change. Every other script still enables
the shared planner and is reported once per script ID
(`sc_mission_t.ai_fallback`, up to 64 IDs). Installed campaigns use 9
action-15 and 89 action-16 records over these IDs: Suic 5, SuiR 2, Rscu 2 (no
location); MvTe 6, EnBk 6, VluA 13, ClrC 1 (with locations); and 63 town build
scripts. The local `native/scripts/aiscript.bin` shows that the simple scripts
are single commands followed by `stop`: Suic is `send_suicide 0`, SuiR
`send_suicide 1`, Rscu `switch_rescue`, Enmy `player_enemy`, Ally
`player_ally`, MvTe `move_dt`, ClrC `clear_combatdata`, VluA `value_area`,
EnBk `enter_bunker`. Their effects are named only by PyMS descriptions and
the engine has no AI model for them (OpenBW has no AI), so none was
implemented: for example switching a computer slot to Rescue Passive would
change slot kind, allegiance and AI ownership without evidence of the retail
result. The trace needed is the retail AI command handlers for opcodes 0x1F,
0x25, 0x20, 0x21, 0x26, 0x29, 0x2A and 0x2F.

**Set Doodad State (42): not implemented.** PyMS defines its state as the
modifier byte 4 (Set), 5 (Clear) or 6 (Toggle), like Set Invincibility.
The campaign records carry 62 with raw state 0, which is outside that domain,
two with 5 and five with 6 (Terran04 20 of state 0; Zerg05 24 of 0, 2 of 5,
5 of 6; Protoss06 18 of 0), all with group 17 (All Players), no location, and
units 203 and 205-209 (the THG2 door and trap units). OpenBW ignores the
field and cannot execute the door/trap orders. No meaning is assigned to
0, and 4-6 are left unimplemented too: enabling or disabling a door has
effects on animation, collision, vision and selection that no source here
specifies. Evidence needed: the retail doodad handler and the door/trap
iscript animations.

**Save layout 17 to 18.** `sc_mission_t` gained the warning bitmaps, the
leaderboard, Computer Players flag, portrait, AI script and fallback tables.
The leaderboard and AI script state participate in `G_ConsistencyExtra`.
Action 29 runs for the local player. The save retains its unit and timer,
while the consistency check excludes both so clients with different
portraits agree. Zero duration clears the unit as required by the loader.
Malformed leaderboard kinds, negative or inconsistent portrait times and an
oversized fallback count are rejected on load.

**Verification.** `tests/starcraft/test_triggers.c` (new): campaign inventory,
once-per-ID reports for unsupported, unknown, disabled and supported actions
and for conditions, fourteen leaderboard fixtures with values for both
players and live updates, replacement and Computer Players set/clear/toggle,
portrait timing, AI script ID/location/fallback reporting, and a save
round-trip with hash sensitivity and malformed-record rejection.

```
make build/bin/starcraft
env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_triggers
env SDL_VIDEODRIVER=dummy TEST_JOBS=4 TEST_BUDGET=60 make -o starcraft-maps test-starcraft   # 24 tests, 0 failed (2026-11-13: 30 tests, 0 failed)
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check
```

### Retail trigger dispatchers (2026-11-13)

`data/STARCRAFT/install/files/starcraft.exe` (sha256 `16cd8f0d...b2f5`,
image base 0x400000, `.text` 0x401000-0x4d7000, `.rdata` 0x4d7000, `.data`
0x4db000). It is the original StarCraft trigger set: the action table has 45
live entries (0-44, entry 45 is null) and the condition table 24, so actions
45-59 (Set Deaths, Order, Comment, Give Units, the Modify actions, Pause Timer
and later) do not exist in this executable at all; they come from a later
build and are not evidenced here.

**How they were found.** The earlier jump-table scan looked only for
`jmp [reg*4+table]`; the dispatchers are `call [reg*4+table]` through arrays of
plain function pointers. A pointer-run scan of `.rdata`/`.data` (runs of
pointers into `.text`, file offsets 0xd5a00 and 0xd8e00, vaddr = 0x4d7000 +
(off-0xd5a00) and 0x4db000 + (off-0xd8e00)) found a 46-entry run at 0x4e9ff0
and a 24-entry run at 0x4ea0a8 (the only run of 24 distinct-looking entries
whose entries 22 and 23 are the "always true" and "always false" stubs). A raw
byte search of `.text` for the little-endian table address then found the
single user of each (`python -I` over the extracted bytes; r2 `/x` did not
search the mapped image). r2 was used only for `pd`/`pxw`:

```
r2 -q -e bin.relocs.apply=true -c 'pxw 0x200 @ 0x4e9fe0' starcraft.exe
r2 -q -e bin.relocs.apply=true -c 'e asm.bytes=false;pd 110 @ 0x4b43f0' starcraft.exe
```

**Per-tick trigger executor 0x4b4120** (`ecx` = tick length in milliseconds,
`byte [0x4d764c + game speed]`; called once per game tick from 0x4418eb).
Trigger records are 0x948+ bytes in a list per player (`0x690f10 + player*12`;
`[edi+0x948]` is the trigger flag dword: bit0 started, bit2 Preserve, bit3
finished, bit4 skipped, bit5 paused-the-game). The condition loop at 0x4b4375
walks 16 20-byte conditions, type at record byte 15, byte 17 bit1 = disabled,
and calls `[type*4 + 0x4ea0a8]`; the action loop 0x4b43f0 walks up to 64
32-byte actions (record at trigger+0x148, type at byte 26 = record +0x1a,
`[ptr+0x967]` is the action cursor, 0x40 = finished), skipping an action whose
byte 28 bit1 is set, and calls `[type*4 + 0x4e9ff0]`. There is no bounds
check on the type byte, only a null test (`je` to "finished").

Action table at 0x4e9ff0 (index: function). Every entry takes the 32-byte
record in `ecx` and returns 1 to continue or 0 to stop the list (Wait, Defeat
when the player already lost):

| Index | Action | Address |
| ---: | --- | --- |
| 0 | No Action | 0x4ac220 (`mov eax,1`) |
| 1 | Victory | 0x4ac230 |
| 2 | Defeat | 0x4ac260 |
| 3 | Preserve Trigger | 0x4ac2c0 |
| 4 | Wait | 0x4ac2d0 |
| 5 | Pause Game | 0x4ac330 |
| 6 | Unpause Game | 0x4ac3a0 |
| 7 | Transmission | 0x4ac490 |
| 8 | Play WAV | 0x4ac910 |
| 9 | Display Text Message | 0x4ac9b0 |
| 10 | Center View | 0x4aca50 |
| 11 | Create Unit with Properties | 0x4acc00 |
| 12 | Set Mission Objectives | 0x4acda0 |
| 13 | Set Switch | 0x4acdc0 |
| 14 | Set Countdown Timer | 0x4ace30 |
| 15 | Run AI Script | 0x4ace90 |
| 16 | Run AI Script At Location | 0x4aceb0 |
| 17-21 | Leaderboard Control, Control At Location, Resources, Kills, Points | 0x4acef0 (one function) |
| 22 | Kill Unit | 0x4ad010 |
| 23 | Kill Unit At Location | 0x4ad4b0 |
| 24 | Remove Unit | 0x4ad4e0 |
| 25 | Remove Unit At Location | 0x4ad510 |
| 26 | Set Resources | 0x4ad540 |
| 27 | Set Score | 0x4ad9a0 |
| 28 | Minimap Ping | 0x4acf60 |
| 29 | Talking Portrait | 0x4acfd0 |
| 30 | Mute Unit Speech | 0x4ac400 |
| 31 | Unmute Unit Speech | 0x4ac430 |
| 32 | Leaderboard Computer Players | 0x4ac450 |
| 33-37 | Leaderboard Goal Control, Control At Location, Resources, Kills, Points | 0x4acef0 |
| 38 | Move Location | 0x4ae120 |
| 39 | Move Unit | 0x4ae2d0 |
| 40 | Leaderboard Greed | 0x4acef0 |
| 41 | Set Next Scenario | 0x4ae780 |
| 42 | Set Doodad State | 0x4ae7b0 |
| 43 | Set Invincibility | 0x4ae8a0 |
| 44 | Create Unit | 0x4acc00 (same function as 11) |
| 45 | (null) | 0 |

Condition table at 0x4ea0a8 (24 entries, called with the 20-byte record in
`ecx`, returns nonzero for true): 0 No Condition 0x4ac220, 1 Countdown Timer
0x4aeb00, 2 Command 0x4aeba0, 3 Bring 0x4aebf0, 4 Accumulate 0x4aec40, 5 Kill
0x4aec80, 6 Command the Most 0x4aed90, 7 Commands the Most At 0x4aee70, 8 Most
Kills 0x4aef70, 9 Highest Score 0x4af050, 10 Most Resources 0x4af130, 11 Switch
0x4aeb60, 12 Elapsed Time 0x4aeb30, 13 Mission Briefing 0x4aeaf0 (the "never"
stub, also entry 23), 14 Opponents 0x4aed00, 15 Deaths 0x4aecc0, 16 Command the
Least 0x4aee00, 17 Command the Least At 0x4aeef0, 18 Least Kills 0x4aefe0, 19
Lowest Score 0x4af0c0, 20 Least Resources 0x4af1a0, 21 Score 0x4aed50, 22
Always 0x4ac220, 23 Never 0x4aeaf0. The table reproduces the PyMS condition
numbering exactly.

The tick executor also shows the scheduling that the engine already models
(`sc_mission_tick`): triggers are evaluated on a 30-tick counter
(`[0x690f68]`, reloaded to 30; a finished Wait sets it to 1), Wait timers are
per player (`0x690f80 + player*4`, active flag `0x690fa8 + player`) and are
decremented by the tick milliseconds, and the countdown timer (`[0x4fe40c]`)
and elapsed game time (`[0x4fe410]`) are advanced once per 15 ticks inside a
block that the game-paused flag skips (below).

#### Pause Game (5, 0x4ac330) and Unpause Game (6, 0x4ac3a0)

Pause Game, in order:

1. If `byte [0x633dbc]` (multiplayer game) is set, return, no effect.
2. If `byte [0x690fa0]` (the trigger-pause flag) is already set, return.
   So the representation is one boolean: pausing twice is one pause.
3. Let `p` = the trigger owner (`[0x690fb4]`) and `t` = its in-game player type
   (`byte [0x633bc0 + p*36]`). If `t` is 1 (Computer), 3 (Rescue Passive), 4
   (Unused) or 7 (Neutral) (function 0x46f910), return. In CHK OWNR terms the
   in-game 1 is OWNR 5 (Computer) and 2 is OWNR 6 (Human): action 1 Victory
   sets the result only for types 1 and 2 (0x4b3fc0), the same 5/6 test
   `sc_mission_tick` applies. Only a trigger owned by a human slot pauses.
4. If trigger flag bit4 (the "skipped" flag, set by 0x4b4050 when the local
   player skips a cutscene wait; read by 0x4b40d0) is set, return.
5. Otherwise: 0x43aa20 and 0x43aaa0 swap the cursor handler
   (`[0x620d58] = 0x43ff20`) and 0x439d00 hides the cursor
   (`byte [0x695db0] = 0`, the cursor update in `cur.cpp`); 0x4734b0 sets the
   global game-paused flag `[0x635918] = 1` and, through 0x4b3910, cancels a
   drag-select in progress; 0x4b4030 sets bit5 (0x20) of the current trigger's
   flag dword; `[0x690fa0] = 1`. Return 1.

Unpause Game: returns unless `[0x633dbc]` is clear and `[0x690fa0]` is set and
the owner's type passes the same 0x46f910 test. It then clears the current
trigger's bit5 (0x4b4040), `[0x690fa0] = 0`, clears `[0x635918]` (0x4734c0),
restores the cursor (0x439d10, 0x43aa40 and a 320-unit init 0x4c80a0). Any
trigger may unpause; only the executing trigger's own bit5 is cleared.

Unpause is also called by the engine itself: when an action list finishes
(0x4b447f) and the trigger's bit5 is still set, the executor calls the
Unpause function (`call [0x4ea008]`, table entry 6) before finishing or
re-arming the trigger. A trigger that paused the game therefore unpauses it
when its own list ends, unless another trigger has paused in the meantime
(that trigger's pause is then ended by the first trigger's exit).

Readers of the pause. `[0x635918]` has one accessor each in 0x473480 (get),
0x4734b0 (set), 0x4734c0 (clear), 0x473490 (test). The frame at 0x4418aa runs
`if (paused) { for each node of list [0x620a54] call 0x433fc0 } else call
0x4419d0` (the full simulation step: 0x4aae30, 0x482fb0, 0x433940, 0x4024e0,
0x404840, 0x411d30); then, unconditionally, 0x4b4120. 0x4b4120 starts with
`if (paused && !trigger_paused) return`, so while a trigger has paused the
game, triggers keep running, Wait timers keep counting, and only the block
that advances the countdown timer and elapsed game time (and the 15-tick
counters) is skipped (`call 0x473480; jne` at 0x4b41c9). The list walked by
0x433fc0 while paused is per-sprite iscript-level updating (it tests a sprite
flag and calls 0x410420 or 0x4103f0); it was not traced further, so which
visual animations continue during a trigger pause is not established.
Multiplayer pause by a player goes through the same flag
(0x465e2b/0x4696c5 call 0x4734b0) and is not the trigger pause. Whether the
local player can still issue commands while a trigger holds the pause was not
traced (the input path was not followed beyond the cursor handler swap).

#### Set Doodad State (42, 0x4ae7b0)

Record fields: +0 location (1-based, 0 = no location; every campaign record
carries one, 1 to 62), +0x10 player group, +0x18 unit type, +0x1b state.
The earlier note that the records have "no location" was wrong: the location
is the u32 at +0, with values 1-62 in Terran04, Zerg05 and Protoss06.

1. Location 0: return without effect.
2. The location rectangle (20-byte table at 0x4fe458: left +0, top +4, right
   +8, bottom +0xc) and the unit/group pair (+0x18 type, +0x10 group) go to
   the shared find-first-unit-in-rectangle helper 0x43eba0 with the shared
   match callback 0x4ac7a0 (the unit and player matcher used by the other
   unit actions). Only the FIRST matching unit is affected.
3. The state byte is switched through a 7-entry table at 0x4ae880:
   0 -> toggle (0x424090), 1, 2, 3 -> no effect, 4 -> enable (0x423f50),
   5 -> disable (0x423f90), 6 -> toggle. The raw state 0 used 62 times by the
   campaigns is Toggle, the same as 6; values 1-3 and above 6 do nothing.
4. "Is disabled" is: unit status flag 0x400 (`[unit+0xdc]`), or a nonzero
   byte at +0x10f, or a nonzero byte at +0x111 (OpenBW's `unit_is_disabled`
   tests the disabled flag, lockdown, stasis and maelstrom; the byte
   identities were not confirmed).
   - Enable: if disabled, clear flag 0x400 and issue order 172
     (Enable Doodad) with `0x424b50`; otherwise nothing.
   - Disable: if NOT disabled, issue order 173 (Disable Doodad); the order
     handler sets the flag. Otherwise nothing.
   - Toggle: if disabled, as Enable; otherwise as Disable.
   `0x424b50(order)` sets `[unit+0x93] |= 1` and replaces the unit's order
   (0x424820 then 0x4242e0).
5. The order dispatcher (0x43504e: `[unit+0x4d]-1` through byte table 0x435768
   and jump table 0x4355a8) sends order 167 Idle (Trap) to 0x423b20, 168 Open
   Door to 0x423e90, 169 Close Door to 0x423ef0, 170 Stop (Trap) to 0x423a20,
   171 Attack (Trap) to 0x4239c0, 172 Enable Doodad to 0x423c80 and 173
   Disable Doodad to 0x423d80.
   - Enable (0x423c80), unit not disabled: if status bit 0x2000 is clear, run
     iscript animation 27 (Enable) on the sprite's images (0x40fd40); for
     types 203, 205-209 restore the sprite elevation `[sprite+0xd]` from the
     units.dat elevation table (0x690698). For the four door types 205-208 it
     then closes the door (order 169 through 0x425960 and 0x442890 positions
     from per-type tables 0x68cd00); for the rest it issues the type's idle
     order from the table at 0x68fbd8 (0x424b50), which for traps 203 and 209
     is Idle (Trap).
   - Disable (0x423d80): run iscript animation 24 (Disable) on the sprite;
     for 203, 205-209 set the sprite elevation `[sprite+0xd]` to 1; for door
     types open the door (order 168); for the rest run 0x4177e0(unit, 3), set
     status flag 0x400, set `[unit+0xe4] = 0x80000000` and clear `[unit+0x91]`.
   - Orders 168/169 (0x423e90/0x423ef0) toggle `[unit+0x4f]` bit0 and status
     bit 0x200000, set the sprite elevation, and run the Open/Close
     animation. The iscript animation numbers are the PyMS header indices
     (24 Disable, 27 Enable); the door and trap animation scripts themselves
     were not decoded here.
   Not traced: how the engine's open door affects ground pathing (the
   0x200000 flag and the `[unit+0x4f]` bit are set; their readers were not
   followed), and the collision footprint.

#### Leaderboards (17-21, 32-37, 40)

All of 17-21, 33-37 and 40 are ONE function, 0x4acef0, so the inference that
a single leaderboard is active at a time is confirmed: it stores a global
descriptor (type byte = the action type at 0x4fe424; location-1 at 0x4fe425
for the At-Location kinds 18 and 34; unit/type word +0x18 at 0x4fe426;
quantity +0x14 at 0x4fe428; title string +4 at 0x4fe42c) and a later action
overwrites it; Greed (40) stores only its quantity. It then sets the 15-tick
counter `[0x690f00] = 1`, so 0x4b0fc0 recomputes the values on the next tick.
That function switches on the kind (jump table 0x4b141c, byte table 0x4b144c)
and, for each player of in-game type 2 (human) or any player when the
Computer Players flag `[0x4fe420]` is set, stores a value computed by the
same helper as the like-named condition: Control 0x4af8d0 with a cleared
location (condition 2 Command, 0x4aeba0), Control At Location 0x4af8d0 with
the location set (condition 3 Bring), Resources 0x4afcb0 (condition 4
Accumulate), Kills 0x4affa0 (condition 5 Kill), Points 0x4b0980 (condition 21
Score). So the second inference (value equals the matching condition's
measure) is confirmed. Correction: only human players are listed unless the
Computer Players flag is on; `leaderboard_refresh` now applies exactly that
gate (2026-11-16), so a skipped slot keeps value 0 instead of the previous
measure. Action 32 (0x4ac450) sets
`[0x4fe420]` from the state byte: 4 = 1, 5 = 0, 6 = xor 1, other = unchanged.

#### Talking Portrait (29, 0x4acfd0) and Run AI Script (15, 16)

Talking Portrait runs only for the local player's trigger, and not when the
skip flag is set. It calls 0x49e090 with the unit type word (+0x18) and the
duration (+0xc). No installed campaign TRIG record uses action 29.
The trigger runtime applies that local-owner gate before changing the stored
portrait and timer. `tests/starcraft/test_triggers.c::portrait` covers the
local timing/expiry path and verifies that a player 1 action leaves player 0's
presentation inactive. The HUD now draws the active speaker's native talking
movie through the `portdata.dat` mapping and `sc_movie`. On expiry it restores
the selected unit's idle portrait, or clears the portrait when nothing is
selected. Both clips use the `I_GetTicks()` presentation clock, so the exact
action-start frame is not preserved across load. The gameplay fixture
compares rendered SCV pixels to the decoded talking and idle frames.

Run AI Script 0x4ace90 and At Location 0x4aceb0 call 0x489eb0(player, script
id = u32 at +0x14, location rectangle or none). 0x489eb0 gates on the
in-game player type: type 1 (Computer) may run any script; type 7 (Neutral)
only 'Rscu' and 'EnBk'; every other type, human slots included, does nothing.
It then searches the 16-byte entries of the loaded aiscript.bin
(`[0x662278]`, id u32 at +0, offset at +4) for the id, does nothing if it is
absent, and otherwise starts a script thread (0x489f20) at that offset with
the location. The bytecode interpreter is 0x48a0b0 with an 80-entry jump
table at 0x48af5c (opcode byte 0-0x4f). The traced single-command scripts are:

| Script | Opcode | Handler | What it does |
| --- | --- | --- | --- |
| Rscu | 0x25 switch_rescue | 0x483e30 | player type := 3 (Rescue Passive); both directions of the 12x12 relation table (0x4fe34c) set to 1 for that player; every unit of the player has its AI and target state cleared and gets order 161 (Idle (Rescuable)) |
| Ally | 0x21 player_ally | 0x483170 | relation [player][owner] := 2 for the owner of every unit in the thread's location rectangle |
| Enmy | 0x20 player_enemy | 0x483100 | the same walk, relation set to enemy |
| Suic | 0x1f send_suicide | 0x48aa88 | 0x479230(player,1), 0x4a6e00(player, byte), 0x479490(player,5) (AI attack-wave state; not decoded) |
| MvTe, ClrC, VluA, EnBk | 0x26, 0x29, 0x2a, 0x2f | 0x483de0, 0x4a4140, 0x4a74c0, 0x4a7520 | AI planner state; not decoded |

Of these, only Rscu has an effect that does not need the retail AI planner,
and it needs a rescue mechanism (a Rescue Passive owner whose units become
the rescuer's on approach) that this engine does not have; see "Run AI
Script" above. Superseded 2026-11-16: the gate, the lookup and the four
effects that need no planner are implemented; see "Run AI Script gate and
the utility interpreter" at the end of this file.

#### Implemented: Pause Game and Unpause Game (2026-11-13)

`games/starcraft/p_trig.c` now executes actions 5 and 6 as traced: one
boolean `sc_mission_t.trigger_paused` (no count), a per-trigger-owner mark
`sc_trig_t.pauser` (retail flag bit 0x20), no effect in a network game
(`netgame`) or when the trigger owner is not a human slot (OWNR 2 or 6),
Unpause clearing only the executing trigger's mark, and a trigger that still
holds its mark when its action list ends running Unpause itself. While the
pause is in force `sc_mission_tick` still evaluates triggers and counts Wait
timers but does not advance `elapsed_ms` or the countdown timer, as the
retail executor 0x4b4120 skips that block.

The only shared-code change is an optional hook, `G_WorldFrozen()` (weak
default `false` in `game/g_hooks.c`, declared in `include/engine.h`), used by
`driver/d_main.c` and `rts_game_model_tick` (`game/g_game.c`): when it is true
`P_Ticker`, `P_AiTick` and `G_UpdateProduction` do not run for that tick while
the mission ticker and `G_OutcomeTicker` still do. The value is read before
the mission ticker, so a pause takes effect from the next tick, matching the
retail order (simulation step 0x4419d0, then 0x4b4120). For every game other
than StarCraft the hook is a constant false.

Save layout 21 to 22 (`sc_trig_t.pauser` and `trigger_paused`, both hashed,
both validated as raw bytes on load). Not done: the paused-mode cursor, and
whichever sprite-level updates retail keeps running while paused (0x433fc0
list), because neither was traced to its effect; the local player's ability to
issue commands during a trigger pause was not traced either.
Tests: `tests/starcraft/test_triggers.c::pausing` (freeze, elapsed time and
countdown stop with Wait still counting, nesting, computer owner, network,
foreign unpause leaving the pauser mark, end-of-list unpause, save/load and
malformed records) and the updated campaign inventory (only action 42 remains
unsupported).

#### Implemented: Set Doodad State for traps (2026-11-13)

`set_doodad_state` in `games/starcraft/p_trig.c` follows the trace above: no
location does nothing; the first matching unit in the location (unit type and
player group through the shared `gather`) is the target; state 4 enables, 5
disables, 0 and 6 toggle, 1-3 and above 6 do nothing; Enable acts only on a
disabled unit and Disable only on an enabled one, where disabled is the
existing `sc_disabled` (lockdown, stasis) or the new trigger flag. The flag is
a list of unit ids in `sc_mission_t.doodad_off` (128 entries, saved, hashed,
validated, in the layout 22 bump) read by `sc_disabled`, so a disabled Floor
Gun or Missile Trap (or any non-door unit) stops firing through the engine's
existing "a disabled unit fires on nobody" rule. State 0 toggles the
unit just like state 6. The door trace below confirms Open and Close orders,
signal-driven animations and status changes. The port now executes the
[door orders](#door-signals-and-collision-in-the-installation-missions).
Disabled traps still lack native IScript animations and elevation changes.
Tests: `tests/starcraft/test_triggers.c::doodads` (disabled trap does not
hurt an adjacent marine and an enabled one does, every state value, no
location, wrong type, outside the location, doors, first match only,
lockdown, save/load and malformed counts) and `doodads_terran04` (the first
real Terran04 Set Doodad State record on a trap, raw state 0, run against the
mission's own locations and placed units: toggles twice to enabled, once to
disabled).

Verification of this batch:

```
make build/bin/starcraft
env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_triggers        # PASS
env SDL_VIDEODRIVER=dummy TEST_JOBS=4 TEST_BUDGET=60 make -o starcraft-maps test-starcraft   # 30 tests, 0 failed
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check                     # Smoke check OK
```

#### Door and trap state machine trace (2026-11-13, third batch; no code)

All addresses are in data/STARCRAFT/install/files/starcraft.exe.

- Unit fields: `[unit+0x4f]` is the order signal byte (OpenBW `order_signal`);
  iscript `sigorder 1` ORs bit0 in. Status `0x2000` is iscript_nobrk (Enable and
  Disable skip the animation while it is set); `0x200000` is no_collide;
  `0x400` is disabled; `0x40000` is the collision flag; `0x4177e0(unit, n)`
  stores n in status bits 8-9 (`0x300`: cloaked and requires-detector), so a
  disabled trap is made cloaked (hidden) with n = 3. The `[unit+0xe4]` write is
  0x80000000 and `[unit+0x91]` is cleared for traps.
- Disable Doodad (0x423d80) on a door (205-208): iscript anim 24 on the
  sprite, sprite elevation `[sprite+0xd]` = 1, sound from the u16 table at
  0x68d988 through 0x442890 (a distance-attenuated sound call, not state), then
  order 168 Open Door queued with 0x425960. Enable (0x423c80): anim 27,
  elevation restored from the units.dat table 0x690698, sound from table
  0x68cd00, order 169 Close Door. The disabled flag 0x400 is NOT set by the
  action for doors; Open Door sets it, and the Set Doodad State Enable clears it.
- Open Door (0x423e90): does nothing until `[unit+0x4f]` bit0 is set; then
  clears the bit, sets 0x200000 (no_collide), elevation 1, issues the type's
  idle order (table 0x68fbd8), sets 0x400, calls 0x4253e0 and 0x482f10 (sets
  the AI-side refresh flag `[0x65bdcc]`, which the periodic 0x482fb0 uses to
  clear status bit 0x80 on a unit list). Close Door (0x423ef0): same wait for
  bit0; clears the bit and 0x200000, restores the elevation, issues idle, calls
  0x4253e0, then 0x429e40.
- 0x429e40 (close): visits every unit whose box overlaps the door's box (table
  0x68fcc0, left, top, right, bottom; callback 0x429df0). Callback: if the
  visited unit is a grounded building (status 2) the DOOR gets 0x40000;
  else a ground (not flying) unit, unless it is a gathering unit and the door
  is not a building, for which 0x4133a0(unit, door) reports overlap gets
  0x40000 set on it. So units in a closing door are only FLAGGED; what 0x40000
  does to them (push-out in the movement code, OpenBW lines using
  `u_collision`) was not traced.
- The [installed animations](#door-signals-and-collision-in-the-installation-missions)
  have different opening times for scripts 340 and 341. At 0x434030
  the order dispatcher 0x434e50 runs before the sprite/image step
  (0x411d00 to 0x40f9c0). The handler consumes bit 0 one frame after
  the script executes `sigorder 1`.
- Initial state: THG2 loader 0x460790 (records of 10 bytes). Door types 205-208
  are forced to owner 11. A record whose u16 flags (+8) has 0x8000 set creates
  the unit and then calls 0x423fc0: sets 0x400, runs iscript anim 15 (open
  frame), sets 0x200000 and elevation 1 at once (no animation wait), and for
  traps 203 and 209-213 the 0x4177e0(3) cloak and the 0xe4/0x91 writes. So the
  disabled doodad is an open door. The [campaign inventory](#thg2-ownership-and-trap-initialization)
  gives the initial states for each row and mission.

The later [overlap trace](#closing-door-overlap-and-movement) follows
0x40000 through the movement handler. The full exit search remains open.
Other open questions at this stage included the paused-mode sprite update
list at 0x620a54, input during trigger pauses, the Rescue and AI planner
calls (0x483e30 and 0x4796b0/0x4796f0), leaderboard display, Goal/Greed
outcomes and Talking Portrait presentation (0x49e090). The later script
sections describe which planner calls now have implementations.

Superseded 2026-11-16: the gate is applied and the fixture reworked. The
paragraph below is kept because it explains why the old fixture used a
human-owned trigger.

Known divergence, not changed (2026-11-13, superseded): `p_trig.c` still
enables the shared planner for
whichever owner runs an unrecognized AI script, while retail runs a script
only for a Computer-type owner (and Rscu/EnBk for a Neutral one) and ignores
it for human slots and for ids missing from aiscript.bin. The gate is traced
(0x489eb0) but the existing scenario fixtures run scripts from a human-owned
trigger, so applying it needs those fixtures reworked together with a native
script interpreter; it was left for that change.

### AI script inventory and opcode traces (third batch, 2026-11-13)

Inventory by `tests/starcraft/test_aiscript_inventory.c` (`--table` prints the
table below; no Python). `native/scripts/aiscript.bin` is the original-SC
layout: a 16-byte table (id, file offset, string, flags; 83 entries, zero id
ends it) at the file start, the bytecode, and a second copy of the table at the
end. The retail interpreter 0x48a0b0 has 80 opcodes (0-0x4f, jump table
0x48af5c), so Brood War opcodes (patrol, junkyard dog, transports, 0x50+) do
not exist in this executable or this file. The 35 installed campaign CHKs hold
9 action-15 and 89 action-16 records (zerg11, zerg12, protoss11 and protoss12 do
not exist). "Owner types" counts the OWNR kinds of the players each record
runs for (direct slot bytes, All Players, forces). Rscu has two unreferenced
trailing opcodes (fatal_error, stop). +Vi0-7 / -Vi0-7 are not in this file.

| ID | Uses | Opcodes | First opcode | Owner types (OWNR runs) | Class |
| --- | ---: | ---: | --- | --- | --- |
| Ter3 | 1 | 127 | start_campaign | Computer 1 | campaign build script |
| Ter5 | 1 | 103 | start_campaign | Computer 1 | campaign build script |
| Te5H | 1 | 9 | start_campaign | Computer 1 | campaign build script |
| Ter6 | 1 | 94 | start_campaign | Computer 1 | campaign build script |
| Te6b | 1 | 94 | start_campaign | Computer 1 | campaign build script |
| Te6c | 0 | 20 | start_campaign | - | campaign build script |
| Ter7 | 1 | 133 | start_campaign | Computer 1 | campaign build script |
| Te7s | 1 | 23 | start_campaign | Computer 1 | campaign build script |
| Te7m | 1 | 133 | start_campaign | Computer 1 | campaign build script |
| Ter8 | 1 | 124 | start_campaign | Computer 1 | campaign build script |
| Tr9L | 1 | 57 | start_campaign | Computer 1 | campaign build script |
| Tr9H | 1 | 84 | start_campaign | Computer 1 | campaign build script |
| Te10 | 3 | 41 | start_campaign | Computer 3 | campaign build script |
| T11z | 1 | 86 | start_campaign | Computer 1 | campaign build script |
| T11a | 1 | 11 | start_campaign | Computer 1 | campaign build script |
| T11b | 1 | 90 | start_campaign | Computer 1 | campaign build script |
| T12N | 1 | 115 | start_campaign | Computer 1 | campaign build script |
| T12P | 1 | 137 | start_campaign | Computer 1 | campaign build script |
| T12T | 0 | 57 | start_campaign | - | campaign build script |
| Zer1 | 1 | 58 | start_campaign | Computer 1 | campaign build script |
| Zer2 | 1 | 71 | start_campaign | Computer 1 | campaign build script |
| Zer3 | 1 | 92 | start_campaign | Computer 1 | campaign build script |
| Zer4 | 1 | 115 | start_campaign | Computer 1 | campaign build script |
| Ze4S | 1 | 14 | start_campaign | Computer 1 | campaign build script |
| Zer6 | 1 | 89 | start_campaign | Computer 1 | campaign build script |
| Zr7a | 1 | 90 | start_campaign | Computer 1 | campaign build script |
| Zr7g | 1 | 82 | start_campaign | Computer 1 | campaign build script |
| Zr7s | 2 | 9 | start_campaign | Computer 2 | campaign build script |
| Zer8 | 1 | 100 | start_campaign | Computer 1 | campaign build script |
| Ze8T | 1 | 60 | start_campaign | Computer 1 | campaign build script |
| Zer9 | 1 | 58 | start_campaign | Rescue 1, Computer 1, Neutral 1 | campaign build script |
| Z9ly | 1 | 9 | start_campaign | Computer 1 | campaign build script |
| Z9ry | 1 | 40 | start_campaign | Computer 1 | campaign build script |
| Z9lo | 1 | 10 | start_campaign | Computer 1 | campaign build script |
| Z9ro | 1 | 59 | start_campaign | Computer 1 | campaign build script |
| Z10a | 1 | 122 | start_campaign | Computer 1 | campaign build script |
| Z10b | 1 | 9 | start_campaign | Computer 1 | campaign build script |
| Z10c | 1 | 9 | start_campaign | Computer 1 | campaign build script |
| Z10d | 1 | 84 | start_campaign | Computer 1 | campaign build script |
| Z10e | 1 | 83 | start_campaign | Computer 1 | campaign build script |
| Pro1 | 2 | 93 | start_campaign | Computer 2 | campaign build script |
| Pro2 | 1 | 80 | start_campaign | Computer 1 | campaign build script |
| Pr3R | 1 | 81 | start_campaign | Computer 1 | campaign build script |
| Pr3G | 1 | 78 | start_campaign | Computer 1 | campaign build script |
| Pro4 | 1 | 102 | start_campaign | Computer 1 | campaign build script |
| Pr5I | 1 | 105 | start_campaign | Computer 1 | campaign build script |
| Pr5B | 1 | 102 | start_campaign | Computer 1 | campaign build script |
| Pro7 | 1 | 59 | start_campaign | Computer 1 | campaign build script |
| Pr7B | 1 | 35 | start_campaign | Computer 1 | campaign build script |
| Pr7S | 1 | 109 | start_campaign | Computer 1 | campaign build script |
| Pro8 | 1 | 115 | start_campaign | Computer 1 | campaign build script |
| Pr8B | 1 | 11 | start_campaign | Computer 1 | campaign build script |
| Pr8D | 1 | 97 | start_campaign | Computer 1 | campaign build script |
| Pro9 | 1 | 82 | start_campaign | Computer 1 | campaign build script |
| Pr9W | 1 | 92 | start_campaign | Computer 1 | campaign build script |
| Pr9Y | 1 | 90 | start_campaign | Computer 1 | campaign build script |
| Pr10 | 3 | 10 | start_campaign | Computer 3 | campaign build script |
| P10C | 1 | 103 | start_campaign | Computer 1 | campaign build script |
| P10o | 1 | 74 | start_campaign | Computer 1 | campaign build script |
| TMCu | 0 | 956 | start_town | - | expansion |
| ZMCu | 0 | 819 | start_town | - | expansion |
| PMCu | 0 | 776 | start_town | - | expansion |
| TLOf | 0 | 149 | start_campaign | - | campaign build script |
| TMED | 0 | 153 | start_campaign | - | campaign build script |
| THIf | 0 | 203 | start_campaign | - | campaign build script |
| TARE | 0 | 10 | start_campaign | - | campaign build script |
| ZLOf | 0 | 147 | start_campaign | - | campaign build script |
| ZMED | 0 | 143 | start_campaign | - | campaign build script |
| ZHIf | 0 | 163 | start_campaign | - | campaign build script |
| ZARE | 0 | 10 | start_campaign | - | campaign build script |
| PLOf | 0 | 113 | start_campaign | - | campaign build script |
| PMED | 0 | 134 | start_campaign | - | campaign build script |
| PHIf | 0 | 164 | start_campaign | - | campaign build script |
| PARE | 0 | 10 | start_campaign | - | campaign build script |
| Suic | 5 | 2 | send_suicide | Computer 5 | single-opcode utility |
| SuiR | 2 | 2 | send_suicide | Computer 2 | single-opcode utility |
| Rscu | 2 | 4 | switch_rescue | Rescue 2, Neutral 2 | single-opcode utility |
| MvTe | 6 | 2 | move_dt | Computer 6 | single-opcode utility |
| ClrC | 1 | 2 | clear_combatdata | Computer 1 | single-opcode utility |
| Enmy | 0 | 2 | player_enemy | - | single-opcode utility |
| Ally | 0 | 2 | player_ally | - | single-opcode utility |
| VluA | 13 | 2 | value_area | Computer 13 | single-opcode utility |
| EnBk | 6 | 2 | enter_bunker | Rescue 1, Computer 5, Neutral 1 | single-opcode utility |

Opcode map (corrects the table above in "Run AI Script"): 0x1f send_suicide
0x48aa88, 0x20 player_enemy 0x483100, 0x21 player_ally 0x483170, 0x25
switch_rescue 0x483e30, 0x26 move_dt 0x483de0, 0x29 enter_bunker 0x4a4140,
0x2a value_area 0x4a74c0, 0x2f clear_combatdata 0x4a7520 (the earlier note
swapped 0x29/0x2f). The thread (0x489f20) stores the script PC at +8,
the wait at +0x0C, the player at +0x10, the rectangle at +0x14 and its center at
+0x24/+0x28; action 15 gives an all-zero rectangle, and action 16 reads only
the low byte of the location (0 = nothing runs; rectangle = table 0x4fe458 +
(n-1)*20). Units in the rectangle come from 0x41c980 (the same sweep finder as
trigger locations). Relation table 0x4fe34c is [player*12 + owner]: 0 enemy,
1 neutral, 2 ally.

Traced effects:

| Script | Effect | Status |
| --- | --- | --- |
| Rscu | owner type := 3; both relation row and column of the player := 1 for all 12 owners; every unit of the player gets AI and target state cleared (0x4a3900, 0x47c330, 0x4a8dd0, +0x11c := 0) and order 161. Order 161 handler 0x483ec0: when a unit of a human (type 2) player is within 64 px, the unit changes owner (0x420ed0) to that player and takes its default order | traced; implemented 2026-11-16 (`sc_ai_switch_rescue`, order `SC_ORDER_RESCUE`, `sc_rescue_transfer`) |
| Enmy / Ally | for each unit in the rectangle with owner != player: relation[player][owner] := 0 / 2 (one direction) | traced; implemented 2026-11-16 (`sc_ai_relation`) |
| EnBk | for each unit of the player in the rectangle: if the player owns a Bunker (0x40e4a0 type 125), take the nearest same-owner Bunker by approximate distance 0x4b58eb (0x42e4d0 via 0x43ec70, callback 0x42e500, no range limit, completed or not); if 0x4326d0 allows it (bunker complete and enabled, same owner, Terran infantry with space 1, room left) issue order 92 (Enter Transport) at it; mirrors `sc_can_board` | traced; implemented 2026-11-16 (`sc_ai_enter_bunker` over `sc_board`) |
| SuiR (byte 1) | 0x479230(player,1) clears the AI attack arrays, then 0x4a6e00 per unit of the player (alive, not a subunit, sprite not hidden, can move, and 0x41ba50 = not already inside its current target's weapon range): pick a random enemy player (0x46f200, 54) among players whose first unit is an enemy, nearest attackable enemy unit of that player (0x418390 can-attack); then 0x483070 releases the unit from AI and it gets attack-unit (0x419dc0) if it has a weapon, otherwise Move (order 6) to the target; then 0x479490(player,5) sets the attack timer | [Stationary return-fire check](#suir-return-fire-and-target-retention) and ordinary rush orders implemented. Native AI array resets and movement effects remain open. |
| Suic (byte 0) | same wrapper, but the units are bound to AI regions as guard nodes (0x4a4f40, 0x479690, 0x4a5dd0) | AI region planner state; effect not traced |
| MvTe | each living Dark Templar (type 74): released from AI (0x483070), bound as a guard node of the AI region containing the rectangle center (0x4a4f40) and sent there with order 157 (0x4a5030) | needs AI regions; not implemented |
| VluA | AI region at the center: if its byte +5 < 5, 0x4a1330, then region words +0xc and +0xe raised to at least 200 | AI region data; not implemented |
| ClrC | for every AI region whose center lies in the rectangle: 0x4a1330(region, 0) | AI region data; not implemented |

Retail gate (0x489eb0) as before: Computer owners run any ID present in the
table, Neutral owners only Rscu and EnBk, ids missing from the table do
nothing. Superseded 2026-11-16: the gate is applied in
`sc_ai_script_start`, and the four rows above that need no planner state run.

Superseded 2026-11-16: `p_aiscript.c`, the owner gate and the four
non-planner effects are implemented; `ai_scripts()` and `save_state()` now
use Computer-owned triggers and the mission fixture runs `EnBk` instead of
the absent id `0x74657374`. Still open: the campaign segments (Rscu 2
records, EnBk 6, in the zerg and protoss CHKs the table lists) and the
range test later covered in the [SuiR trace](#suir-return-fire-and-target-retention).
The save layout is 27, not 25: no field was
added for this change, but `owners[]` became runtime-mutable and is now
hashed and validated.

Commands run: `make build/bin/tests/starcraft/test_aiscript_inventory`;
`build/bin/tests/starcraft/test_aiscript_inventory` (ok);
`build/bin/tests/starcraft/test_aiscript_inventory --table`.

#### Run AI Script gate and the utility interpreter (2026-11-16)

Issue #98. `games/starcraft/p_aiscript.c` now owns the retail path for
actions 15 and 16, and `sc_local.h` declares the entry point
`sc_ai_script_start(m, owner, id, location)`.

**Gate 0x489eb0 (confirmed).** `m->owners[owner]` is the CHK OWNR type read
at load: type 5 (Computer, in-game type 1) may run any id; type 7 (Neutral,
in-game type 7) may run only `Rscu` (`0x75637352`) and `EnBk` (`0x6b426e45`);
every other type, human slots included, does nothing at all. The gate runs
before the table lookup, so a gated-out owner gets no `ai_script[]` record,
no `ai_on[]` and no report. The `+Vi0-7`/`-Vi0-7` shared-vision branch is
handled before the gate (it is not in aiscript.bin) and still records
nothing.

**Table lookup (confirmed).** `aiscript.bin` (`data/STARCRAFT/native/scripts/`,
30228 bytes) keeps its retail layout: 16-byte entries `{id u32, offset u32,
string, flags}`, 83 of them, terminated by a zero id, then the bytecode, then
a second copy of the table and four bytes. The scan bound is
`(n+1)*16 <= size/2`, the limit is `size - n*16 - 4` = 28896, and the copy at
the limit must equal the first `n*16` bytes. A script runs from its offset to
the next higher offset, or to the limit for the last one. An id absent from
the table does nothing to game state; unlike retail's silence it is reported
once through `sc_ai_script_fallback`, so a renamed or missing asset is
visible instead of the trigger silently succeeding.

**Interpreter.** The short utility scripts share the same schedule
as longer scripts. The [ordered script list](#concurrent-campaign-ai-scripts)
executes them on the next AI pass. Utility commands include 0x20
`player_enemy`, 0x21 `player_ally`, 0x25 `switch_rescue`, 0x29
`enter_bunker` and operand 1 of 0x1f `send_suicide`. Unknown effects
are reported once per script ID. The region and attack-wave effects
of operand 0, `move_dt` (0x26), `value_area` (0x2a),
`clear_combatdata` (0x2f) and the campaign towns remain open.

**Effects.**
- `sc_ai_switch_rescue` (0x483e30): `m->owners[player] = 3`, both directions
  of `allies`/`neutral_relations` written for all 8 players, and every live
  mobj of the player gets its move, target and queue cleared and
  `sc.order = SC_ORDER_RESCUE` (appended to the order-kind enum so persisted
  kinds keep their numbers). `sc_rescue_transfer` then runs from
  `sc_order_ticker` on the same 7-frame cadence as Follow: the first live
  mobj of a player whose `m->owners[]` is 6 (CHK OWNR 6, human) within 64
  `sc_unit_distance` pixels takes the unit with `give_one`, which restores the
  default order. `ai_on[]` is set only for a Computer owner, so a Neutral slot
  that Rscu converts does not start building (`sc_ai_level`).
- `sc_ai_relation` (0x483100 / 0x483170): walks the action's location
  rectangle (`trigger_loc_box`, so location 0 and Anywhere behave like the
  rest of the trigger code) and writes one direction of the table for the
  owner of every unit standing in it. It does not touch `allied_victory`, so
  `set_alliance` (action 57) keeps its own semantics.
- `sc_ai_enter_bunker` (0x4a7520): every live unit of the owner inside the
  rectangle without `SC_LOADED` boards the nearest same-owner Bunker that
  `sc_can_board` allows, through the existing `sc_board` (approach, then
  load), which is the engine equivalent of retail's order 92.

**Related fixes in the same change.**
- Condition 13 Mission Briefing is retail's never-stub `0x4aeaf0`, the same
  handler Never (23) uses (findings, condition inventory): `condition_ok`
  returns false for 13 and 23 together. It is classified supported, so it is
  no longer reported as missing.
- `leaderboard_refresh` now lists only in-game type 2 players unless the
  Computer Players flag is set, matching 0x4b0fc0; a skipped slot keeps value
  0 because `value` starts at 0 each refresh.
- Action 42 originally reported all door targets once per mission.
  The [door handlers](#door-signals-and-collision-in-the-installation-missions)
  now report a missing animation if the order cannot start.
- `sc_mission_t.owners[]` is rewritten by Rscu at run time, so it is part of
  the saved state: `G_ConsistencyExtra` hashes all 12 bytes and
  `G_LoadExtra` rejects `owners[i] > 8`. The save layout stays 27.

**Unknowns.** Moving SuiR targets, the AI region and attack-wave state
behind 0x1f, 0x26, 0x2a and 0x2f, reporting an absent script ID and the
destination search when a door closes over units.

**Verification.**

```
make
env SDL_VIDEODRIVER=dummy make test-starcraft        # 36 tests, 0 failed
```

`tests/starcraft/test_triggers.c` gained `ai_effects` (Rscu relations,
order-161 transfer to a human unit within 64 px, Ally and Enmy one-direction
relations, EnBk boarding two Marines into a Bunker) and reworked `reports`
(condition 13 vs an unknown type), `leaderboards` (flag on at index 0 with
both players measured, flag off leaves the computer value 0),
`ai_scripts` (Computer-owned `+Vi1`/VluA/Suic, human-owned does nothing,
absent id reports with no record or `ai_on`, ClrC keeps its location) and
`save_state` (Computer owner, `owners[]` hash and `owners[i] > 8` rejection).
`tests/starcraft/test_mission.c` now runs `EnBk` (`0x6b426e45`) instead of
the absent id `0x74657374`, because the gate is applied.

#### SuiR: send_suicide operand 1 (2026-11-19)

Issue #98. `sc_ai_suicide_rush` (`p_trig.c`, called from `p_aiscript.c`
through `run_one`, opcode 0x1f with operand byte 1) implements the traced
0x4a6e00 path. After the [return-fire check](#suir-return-fire-and-target-retention)
excludes units already engaged, each remaining eligible mobile unit
goes at the nearest attackable unit (squared center distance)
of an enemy player chosen as `random % enemy_count` (retail `0x46f200(54)`),
trying the following enemy player while the chosen one has no attackable
unit. An armed unit takes attack-unit (a `TC_ATTACK` ticcmd through
`G_RunTiccmd`, which checks `P_CanTarget`); an unarmed one takes Move to the
target position (retail order 6). Operand 0 (`Suic`) is still reported and
skipped because it binds units to AI regions. The engine has no equivalent
of the AI attack array and timer resets at `0x479230` and `0x479490`.
Enemy players are those
with a live unit that `target_is_enemy_for_owner` accepts (retail tests the
first unit of the player's list with `0x422f00`).
Test: `tests/starcraft/test_triggers.c::ai_effects` (nearest of two enemy
marines targeted; an allied player's unit is left alone).
The AI region effects and town scripts remain open in #98.

## StarCraft indexed projectile and death effects

**Confirmed from extracted classic data.** In the 755-row `images.dat`
(fingerprint under “moving SCV engine glow”), rows 213–215 and 332–334 refer
to the same three `thingy/tBang*.grp` files. Draw-function column
`8*755 + image` is 9 for both ranges. Remapping column `9*755 + image` is
4 for the former range and 1 for the latter. Row 10 (`zbgExplo.grp`) is
9/2, row 429 (`tmnExplo.grp`) is 9/1 and row 444 (`psaExplo.grp`) is 9/3.
This rules out selecting a blend by GRP filename, and plain palette/team
drawing produces conspicuous opaque blue and red areas with these images.

**Implementation.** The pin under `reference/PyMS/Docs/pydat.txt`, Images.DAT
“Remapping” and “Draw Types”, identifies function 9 and maps values 1–4 to
`ofire`, `gfire`, `bfire`, and `bexpl` PCX2D tables. The Platform copies
are 256×63, 256×32, 256×40, and 256×63, respectively. Extra sheets for
IScript projectiles and death sequences borrow the active tileset table
selected by their image row. Source 0 preserves the destination and source
1 uses the identity first row, consistent with the verified SCV glow
lookup. The renderer uses the same lookup whether a state belongs to a
projectile thinker or to a dying unit/building. The SCV glow reuses that
table. Unknown modes still use the previous draw path. No retail executable
routine was disassembled for this change.

Reproduce with `env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_projectiles`.
The test compares both `tBangL.grp` image rows with their corresponding
native PCX2D data. To see the effect on Platform, use the Zero Manifest
cue sheet at 504.3 seconds as documented in `cinematics/README.md`.

## Transport unload and placement trace (2026-12-28)

**Static comparison.** The supplied PE32 `data/STARCRAFT/install/files/starcraft.exe`
has image base `0x400000` and SHA-256
`16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5`.

The dispatcher at `0x434e50` reads order byte `+0x4d`. For order 111
(Unload), the table at `0x435768` selects case 68. The jump table at
`0x4355a8` sends it through `0x435387` to `0x432c40`. That routine scans
eight 16-bit slots beginning at unit `+0xb0`, resolves each slot through
`0x422f90` and calls `0x432a50` for a passenger.

At `0x432a5c..0x432a6a`, a nonzero byte at `[parent+0x54]` blocks unloading
unless `[parent+0xdc] & 2` is set. The parent comes from passenger `+0x80`.
The next checks reject status bit `0x400` and nonzero bytes at `+0x10f` or
`+0x111`. If placement succeeds, `0x432ae1` writes 15 to `[parent+0x54]`.
This agrees with the local mobile delay value. The bypass matches the shape
of OpenBW's grounded-building check. Its unit categories and the number of
elapsed frames still need a runtime comparison.

Placement at `0x473540` excludes the last 32 pixels of map height, constructs
the passenger box from `0x68fcc0` and checks the origin. Displaced candidates
use the 8-pixel grid at `0x473920`. The caller advances rings by 16 pixels.
Blocker lookup at `0x43eba0` returns the first callback match in a list
from `0x41cb70`. The retail order for mixed-width blockers remains unknown.

The local Marine/Dragoon fixture exits at `(976,976)` in both spawn orders.
The local mobile fixtures exercise 30-frame passenger and 15-frame carrier
delays. Bunker passengers have no such delay. No 30-frame write was seen in
`0x432a50` or the immediate slot-removal routine `0x432900`. A live retail
run is still needed to compare the Reaver's first shot and Bunker exits.

```sh
shasum -a 256 data/STARCRAFT/install/files/starcraft.exe
r2 -q -c 'pd 24 @ 0x434e50' -c 'pd 60 @ 0x432c40' -c 'pd 90 @ 0x432a50' -c 'pd 80 @ 0x432900' -c 'pd 80 @ 0x473540' -c 'pd 36 @ 0x473920' -c q data/STARCRAFT/install/files/starcraft.exe
env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_placement
env SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_transport
```

### Unload fixtures in ESIL

**Method.** Run the retail instructions above using the ESIL emulator
in radare2 6.2.4. Use only the fingerprinted executable. The commands
write fixture data into cached memory and leave the file untouched.
The passenger and parent live at `0x7001000` and `0x7002000`. The placement
fixture uses an open 4096 by 4096 pixel map and the Marine dimensions
8, 9, 8, 10 from the local unit data. Each candidate is the box passed to
the real finder call. Add (8,9) to the top left to recover the center.

The fixture supplies the return value of the collision lookup at
`0x43eba0`, which pops four bytes. A zero result means no blocker.
The center case supplies one Marine blocker at the origin and then
one at each successive candidate. The same corner is probed twice as
the scan changes edges. Only the displacement and candidate arithmetic
run here. The finder, terrain and region queries are outside this sample.

| Input | Retail candidate centers in order | Local result on open ground |
| --- | --- | --- |
| Marine at (1000,1000), with successive blockers | (1000,1024), (1024,1024), (1024,1024), (1024,1000) | `ring_order` exits at the first, second and fourth probe as blockers are added |
| No blocker, rightmost pixel equals 4096 | (4080,1008) | `edges` exits at (4080,1008) |
| No blocker, bottom pixel equals 4064 | (1008,4047) | `edges` exits at (1008,4047) |

At `0x473658` and `0x473679`, equality sends the search to `0x4736ea`.
This caught an off-by-one error in the original local center check.
The local test repeats both limits on an 8192-pixel map.

```sh
exe=data/STARCRAFT/install/files/starcraft.exe
for origin in e803e803 f80fe803 e803d60f
do
  blocker=0
  stop=0x473a81
  extra='aer eip'
  case "$origin" in
    e803e803)
      blocker=0x7004000
      extra='wv4 0x7005000 @ 0x700400c; wx e8030004 @ 0x7005014;
        aer esp=0x700ef8c; aer eax=0x7004000; aer eip=0x473a86;
        aesu 0x473a81; pxh 8 @ ecx; wx 00040004 @ 0x7005014;
        aer esp=0x700ef8c; aer eax=0x7004000; aer eip=0x473a86;
        aesu 0x473c03; pxh 8 @ ecx;
        aer esp=0x700ef8c; aer eax=0x7004000; aer eip=0x473c08;
        aesu 0x473c03; pxh 8 @ ecx' ;;
    e803d60f) stop=0x473c03 ;;
  esac
  r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
    -c 'aei; aeim 0x7000000 0x10000; aer esp=0x700f000; aer ecx=0x7001000' \
    -c 'wv2 4096 @ 0x50a074; wv2 4096 @ 0x50a03c; wx 0800090008000a00 @ 0x68fcc0' \
    -c "wx $origin @ 0x7003000; aer edx=0x7003000; aer eip=0x473540" \
    -c 'aesu 0x47362c; pxh 8 @ esi; pxh 8 @ ecx' \
    -c "aer esp=0x700efd4; aer eax=$blocker; aer eip=0x473631" \
    -c "aesu 0x473920; pxw 24 @ esp; aesu $stop; pxh 8 @ ecx" \
    -c "$extra" -c q "$exe"
done
```

**Unload gate.** Each probe starts with a fresh zeroed parent. With the
gate open, simulate a successful placement return at `0x432ad7` and read
back the actual byte written by `0x432ae1`. The other probes run until
the refusal or the start of position lookup. The comparison covers a
timer write and its gating behavior. It cannot measure elapsed frames.

| Delay byte | Status | Retail result | Corresponding local behavior |
| --- | --- | --- | --- |
| 0 | 0 | Reaches `0x432a70` then `0x432a9b`, success writes `0f` | Mobile unload sets 15 |
| 15 | 0 | Refuses at `0x432b52` | Mobile unload waits |
| 15 | 2 | Reaches `0x432a9b` | Grounded Bunker can unload immediately |
| 15 | 0x402 | Refuses at `0x432b52` | Disabled Bunker refuses |

```sh
exe=data/STARCRAFT/install/files/starcraft.exe
for probe in \
  'aes 7; aer eip; aes 9; aer eip; aer eax=1; aer eip=0x432ad7; aes 4; p8 1 @ 0x7002054' \
  'wv1 15 @ 0x7002054; aes 9; aer eip' \
  'wv1 15 @ 0x7002054; wv2 2 @ 0x70020dc; aes 18; aer eip' \
  'wv1 15 @ 0x7002054; wv2 0x402 @ 0x70020dc; aes 12; aer eip'
do
  r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
    -c 'aei; aeim 0x7000000 0x10000; aer esp=0x700f000; aer ecx=0x7001000' \
    -c 'wv4 0x7002000 @ 0x7001080; aer eip=0x432a50' \
    -c "$probe" -c q "$exe"
done
```

Local comparisons use `test_placement`, `test_transport` and the disabled
Bunker in `test_units`. Both the status-bit interpretation and passenger
cooldown rules are cross-checked against the pinned
[OpenBW unload path](SC_TRANSPORT_FINDINGS.md#evidence-and-scope).

## Command and Bring player selection

For #98 the retail dispatchers above take different inputs to the same
counter routine. Command at `0x4aeba0` calls `0x4af2a0` to populate
counter banks. Bring at `0x4aebf0` prepares the location at `0x4af2f0`.
Both load ECX from condition +4 and DX from +12, then call `0x4af8d0`.
For At Most the flag supplied on the stack is zero. The specific-unit
path at `0x4af9dd` reads `0x686488 + 48 * unit + 4 * player`.
The completed bank at `0x4af968` uses the same indexing at `0x688f50`.

The jump table at `0x4afc4c` distinguishes Current Player (13,
`0x4af8eb`) from All Players (17, `0x4afb8b`). The latter gets each
player from `0x4a9c60` / `0x4a9b70`, passes the returned index in ECX
to the recursive call at `0x4afba8`, adds the result and then includes
slots 8 through 11 at `0x4afbbd`. Reproduce against the installed EXE.

```sh
r2 -q -e bin.relocs.apply=true -c 'pd 70 @ 0x4aeba0' -c 'pd 24 @ 0x4af2a0' \
  -c 'pxw 56 @ 0x4afc4c' -c 'pd 105 @ 0x4af8d0' -c 'pd 33 @ 0x4afb8b' \
  -c q data/STARCRAFT/install/files/starcraft.exe
```

**Observed in the engine.** The old specific-unit At Most rule counted
the trigger owner's units repeatedly. On the first tick of Terran04,
trigger 22 for player 0 started a 1,000 ms defeat wait even though
player 2 (Rescue Passive) held a living Raynor, unit 20 with 200 HP.
Protoss06 trigger 7 for player 7 did the same with unit 79 at 80 HP,
also owned by player 2. Both reported defeat by tick 240. Using the
selected owners, both remained active through that checkpoint.
`tests/starcraft/test_mission.c` exercises both installed CHKs, removes
the protected hero and checks both waits, the Terran-only pause and
defeat. It also exercises Zerg05 trigger 1 for player 3. After the
7,719 ms transmission, speech resumes and switch 1 is set at tick 235.
These are controlled trigger runs. Live retail outcome and event order
comparisons remain open.

## Campaign AI script checkpoints

The former per-process interpreter array survived mission changes with
the same asset root. Only the last requested script ID, location and
run count were part of the mission. Layout 31 introduced saves of the PC, wait,
absolute return offsets and depth for the active script of each owner.
The mission owns the branch random stream. It and AI enablement enter
the consistency hash. Restore checks script identity, wait range,
instruction boundaries and return sites before applying the mission.
Old layouts are rejected.

The installed `native/scripts/aiscript.bin` contains 23 occurrences of
`set_attacks` (0x4f, one operand byte) and no `wait_train` (0x4e,
three operand bytes) in a linear scan using the inventory widths.
Both widths were zero in the interpreter. `test_triggers` uses stop
bytes as operands to catch accidental execution, a random jump,
a call and a two-tick wait. At the checkpoint the relative PC is 18,
the return address is 7, the remaining wait is two frames and the mission
random state is 22695478. The test replays the return, tries malformed
cursors and restores a running thread before starting a fresh mission.

On Terran03, owner 4 starts `Ter3` at location 6. The installed script
begins at offset 6698 and spans 320 bytes. The mission test saves at
tick 2 (PC 4, one frame left) and reaches the same consistency value
at tick 60 after restore (PC 82, 707 frames left). The original
millisecond approximation and one-thread limit have been replaced
by the [ordered script list](#concurrent-campaign-ai-scripts). The
planner still supplies production and waves. The [branch test](#campaign-ai-random-jumps)
checks the random operation in isolation. Draw order over a complete
mission still needs retail comparison.

```sh
SDL_VIDEODRIVER=dummy make test-starcraft
build/bin/tests/starcraft/test_aiscript_inventory --table
```

## Native `start_campaign` AI flag (2026-12-29)

Ter3 begins with a previously unsupported command on Terran03. Owner 4 runs
Ter3 at location 6 in
`data/STARCRAFT/install/campaign/terran/terran03/staredit/scenario.chk`.
The installed `aiscript.bin` entry is offset 6698 (`0x1a2a`), PC 0. Its bytes
begin `38 02 01 00 03`, which decode as `start_campaign`, `wait 1`, then
`start_town`. Opcode `0x38` has no operands. The opcode table at `0x48af5c`
dispatches entry `+0xe0` to `0x48abc4`. The handler reads the thread owner at
`+0x10`, calls `0x479930`, then returns to the interpreter. That helper
computes `0x63db80 + owner * 0x4d4` and ORs the first byte with `0x20`.
`0x479950` reads the same byte and masks `0x20`. Thread allocation at
`0x489f20` stores the owner, PC and rectangle and links the thread. It does
not call either flag helper. The flag transition belongs to the opcode.

The engine stores this observed byte separately as `native_ai_flags[8]` and
implements the confirmed `0x20` transition at `0x38`. This byte is not
equated with `ai_on`, which controls planner eligibility for some
non-Computer owners. One native consumer appears in the Suic-related routine
`0x4a6e00`. At `0x4a702c` it tests a unit flag `+0xdc & 0x20`, then at
`0x4a7037` calls `0x479950` and skips that unit's AI-region update when the
owner bit is clear. The matching unit-region consumer is not represented in
the engine and remains open. `start_town` dispatches through
`0x47ab60`/`0x47ad00` and has its own owner-state checks.

`tests/starcraft/test_triggers.c::campaign_start_flag` uses the installed
Ter3 bank, an independent second-owner flag, the PC 4 / wait 1 checkpoint,
save/hash replay, a second thread start, a fresh mission reset, and rejection
of an unknown flag bit. `tests/starcraft/test_mission.c` checks the real
Terran03 CHK and replay. `tests/starcraft/test_save.c` checks layout 38,
persistence, hashing and malformed-state rejection. Reproduce with the
focused StarCraft trigger, mission and save test binaries after integration
builds.

## Sound channel allocation

The installed `data/STARCRAFT/install/files/starcraft.exe` has SHA-256
`16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5`.
At 0x494fe0 the `arr/sfxdata.dat` loader passes the table at 0x4e5710
to 0x440f00. Its 968-row priority and flags arrays are at 0x667488
and 0x667850. The start path at 0x493d95 checks flag 0x10 against the
playing row ID. Otherwise it checks flag 2 for a speaker of the same
unit type (+0x64). At 0x493e4b–51 the request's priority goes to
0x493f20 in CL. The immediate start path at 0x493ee5–fa reaches the same
allocator via 0x494020. The channel writes at 0x4940fd–12c confirm the
buffer pointer, type, flags, priority and row at +0, +4, +6, +7 and +12.

**Confirmed.** Eight 24-byte records span 0x668c60 through 0x668d1f.
The first pass at 0x493f33 skips reserved channels (flag 8) and checks
buffer status. Every free slot overwrites EBP at 0x493f66, so the **last**
one wins. On saturation, 0x493f7d–af scans from slot zero. It skips flag
8, absent buffers and flag 0x20, then uses unsigned `jae` to skip priorities
at or above the current minimum. The **first** minimum strictly below the
incoming priority wins. EBP=8 means rejection and produces EAX=−1.

**Reproduction in radare2 ESIL.** These commands exercise the free pass,
then start the saturation pass with eight nonzero synthetic buffer pointers
to isolate the comparison from DirectSound calls. No audio files are needed.

```sh
r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
 -c 'aei; aeim 0x7000000 0x10000; aer esp=0x700f000; aer ecx=2; aer eip=0x493f20' \
 -c 'aesu 0x493f74; aer ebp' \
 -c 'wv1 8 @ 0x668d0e; aer eip=0x493f20; aesu 0x493f74; aer ebp' \
 -c 'wx 0100000000000001 @ 0x668c60; wx 0200000000000001 @ 0x668c78; wx 0300000000002000 @ 0x668c90' \
 -c 'wx 0400000000000003 @ 0x668ca8; wx 0500000000000003 @ 0x668cc0; wx 0600000000000003 @ 0x668cd8' \
 -c 'wx 0700000000000003 @ 0x668cf0; wx 0800000000000003 @ 0x668d08' \
 -c 'aer ebp=8; aer ebx=2; aer eip=0x493f7d; aesu 0x493faf; aer ebp' \
 -c 'wv1 0 @ 0x668c7f; aer ebp=8; aer eip=0x493f7d; aesu 0x493faf; aer ebp' \
 -c 'wv1 1 @ 0x668c7f; aer ebp=8; aer ebx=1; aer eip=0x493f7d; aesu 0x493faf; aer ebp' \
 -c q data/STARCRAFT/install/files/starcraft.exe
```

The measured EBP values were 7 (empty), 6 (7 reserved), 0 (equal lows
at 0 and 1, protected 2), 1 (lower priority there), then 8 (equal to
request, no victim). These instructions establish allocation and tie
order. DirectSound timing, volume and the asynchronous loader remain
outside the experiment. See [the audio tests](SC_AUDIO_FINDINGS.md#channel-priority-and-never_preempt)
for the native sample and trigger checks.

## THG2 ownership and trap initialization

**Confirmed in the installed executable** with SHA-256
`16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5`.
At 0x46080d, flag 0x1000 selects a sprite. For unit records, 0x460834–4c
forces the owner byte to 11 for native rows 205–208 before the spawn
call at 0x460875. At 0x46087e the loader tests the +8 flags word against
0x8000, then calls 0x423fc0. At 0x423ff1–f8 that handler sets status
0x400. It also starts animation 15, sets 0x200000 and, for traps 203
and 209–213, calls 0x4177e0 with 3. No opening trigger is needed to
turn off a trap with this flag.

A scan of the installed 10-byte THG2 unit records, excluding sprites,
gave the following counts. Parentheses give native row numbers.

| Mission | Neutral doors | With 0x8000 | Disabled traps |
|---|---:|---|---|
| Terran04 | 14 | 0 | 1 missile (203), 1 gun (209) |
| Zerg05 | 16 | 2 left pit (207), 1 right pit (208) | 3 missiles (203), 6 guns (209) |
| Protoss06 | 12 | 3 left upper (205) | 0 |

All 69 action-42 records in these three missions select group 17.
Matcher 0x4ac7a0 calls 0x4b0d10 at 0x4ac81a. Direct selectors compare
the unit owner byte (+0x4c) at 0x4b0d31–38. The jump table 0x4b0f70
maps 17 to 0x4b0ec6. After active players, 0x4b0ef4–09 explicitly visits
owners 8–11. A scan limited to eight active players misses neutral doors.
The command and Bring conditions share this selector logic in the engine.

**Engine checks.** `test_map` compares the original owner and flags
against spawned actors. `test_mission` checks the counts of neutral
doors and disabled traps above before processing triggers. The older
Terran04 test assumed zero disabled traps. Two are disabled initially.
`test_triggers` exercises raw state 0 on the actual campaign traps.
Initial and triggered disable now share a saved, hashed byte per actor.
Layout 32 rejects saves containing the old 128-ID mission list.

**Limits.** Trap elevation and cloak presentation still need comparison.
See [door signals and collision](#door-signals-and-collision-in-the-installation-missions)
for the later passability and animation work.

```sh
r2 -q -e bin.cache=true -c 'pd 96 @ 0x460790' -c 'pd 66 @ 0x423fc0' \
   -c 'pd 52 @ 0x4ac7a0' -c 'pd 22 @ 0x4b0d10' -c 'pxw 20 @ 0x4b0f70' \
   -c 'pd 28 @ 0x4b0ec6' -c q data/STARCRAFT/install/files/starcraft.exe
make build/bin/tests/starcraft/test_{map,mission,triggers}
export SDL_VIDEODRIVER=dummy
build/bin/tests/starcraft/test_map
build/bin/tests/starcraft/test_mission
build/bin/tests/starcraft/test_triggers
```

## Closing-door overlap and movement

**Confirmed on the same StarCraft executable.** The 0x429df0 callback
calls 0x4133a0 for a candidate ground unit. Fields +0x124, +0x128,
+0x12c and +0x130 index the two endpoints on each axis in the sorted
tables at 0x58e82c and 0x595274, stride eight. Comparisons at 0x4133b9,
0x4133e3, 0x413408 and 0x413430 accept equal endpoints. A shared
corner counts. A gap of one pixel on either axis fails. The callback
sets 0x40000 in the overlapping unit's status word at +0xdc.

Movement checks both 0x40000 and 0x100000 at 0x426158 and 0x4266eb.
With both present it selects movement state 12 at +0x97. Dispatch
table 0x425de0 maps state 12 to 0x425b80, where the 0xfffbffff
mask from 0x425a3f clears 0x40000 before calling 0x4284f0. That routine
rechecks the current sprite position via 0x429eb0. The latter examines
units from 0x41cb70 and skips a candidate with status 0x200000 at
0x429fa0. On a remaining collision, 0x428eb0 computes a candidate
position. Its branches include 0x4294e0 and 0x428f40. If the clamped
candidate equals the original position, 0x4285f3 reasserts 0x40000.
Success returns 1 at 0x428697 and leads to state 13 at 0x425b9f.
The overlap callback itself never teleports or kills the occupant.

The separate 0x4253e0 order helper clears status bit 0x10. With a queued
order at +0x74 it sets bit 0 at +0x93 and calls 0x4242e0. Otherwise
it considers +0x11c and the idle order table at 0x68fbd8 and calls
0x424820 before 0x4242e0. The AI refresh at 0x482f10 is a separate
call. These calls do not establish a change to the path-region graph.

**ESIL reproduction.** Both axes use intervals [10,20] and [20,30].
The final call moves the second left edge to 21. The movement probes
run selected instruction blocks with the indicated register inputs.

```sh
r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
 -c 'aei; aeim 0x7000000 0x10000; aer esp=0x700f000' \
 -c 'wx 00000000010000000000000001000000 @ 0x7001124; wx 02000000030000000200000003000000 @ 0x7002124' \
 -c 'wx 0a00000000000000140000000000000014000000000000001e000000 @ 0x58e82c' \
 -c 'wx 0a00000000000000140000000000000014000000000000001e000000 @ 0x595274' \
 -c 'wv4 0x100000 @ 0x70010dc; aer ecx=0x7001000; aer edx=0x7002000; aer eip=0x429df0; aesu 0x429e3c; pxw 4 @ 0x70010dc' \
 -c 'aer esi=0x7001000; aer eip=0x4266e5; aesu 0x426702; p8 1 @ 0x7001097' \
 -c 'aer ebp=0xfffbffff; aer eip=0x425b80; aesu 0x425b90; pxw 4 @ 0x70010dc' \
 -c 'wv4 21 @ 0x58e83c; aer ecx=0x7001000; aer edx=0x7002000; aer eip=0x429df0; aesu 0x429e3c; pxw 4 @ 0x70010dc' \
 -c q data/STARCRAFT/install/files/starcraft.exe
```

Measured status and state values were 0x140000, 0x0c, 0x100000 and
0x100000. The separate branch conditions for grounded buildings and
gatherers in the earlier trace still apply.

**Unknown.** The full destination search, occupied exits and retail
path-region changes still need comparison. The engine now uses the
asymmetric 70×38 pixel door box separately from the generic 5×5 or
5×4 placement cells. The next comparison needs two units near the
same door and the candidate coordinates from 0x428eb0 through 0x428676.

## SuiR return fire and target retention

For #98, `0x4a6e4e` pushes zero and calls `0x41ba50` with the rushing
unit in ECX. A nonzero result at `0x4a6e57` skips the order and the
random draw at `0x4a6ed0`. EDI holds the rusher. ESI comes from the
rusher's current target at +0x5C. After `0x422f00` checks the enemy
relation, a hallucination must still have full combined health. At
`0x41bac5` HP rounds up, while the shield value rounds down.

The direction of the test matters. `0x418390` checks whether the target
can attack the rusher. On failure, a Bunker is checked separately for
occupants at `0x4322a0`. On success, `0x41d550` checks the rusher's
detection and sprite visibility for the target owner. The weapon comes
from the target or its turret at +0x70, indexed by the rusher's air flag.
After these gates, weapon 100 returns true directly at `0x41bb46`.

For a direct weapon, `0x41bb59..0x41bbdd` adds 64 for status 0x20
and 32 for a nonzero upgrade byte on type 0, 38 or 66. The upgrade
table uses the target owner's 46-byte stride. In particular a Dragoon
receives 32 pixels here. The ordinary attack path's bonus is 64.
`0x41c390` resolves a turret to its parent, computes gaps between
units.dat boxes using right and bottom plus one, and accepts equality
with the maximum reach. The distance at `0x4b58eb` matches
`sc_unit_distance`. For larger gap X and smaller gap Y it returns X if
`X / 4 >= Y`. Otherwise it evaluates
`X - X / 16 - X / 64 + 3 * Y / 8 + 3 * Y / 256` with integer division.

### Controlled execution

Run these commands in `r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true data/STARCRAFT/install/files/starcraft.exe`.
The supplied records represent two stationary Marines. The rusher belongs
to player 1 at (160,160), the current target to player 0 at (305,160).

```text
aei; aeim 0x7000000 0x10000; aer esp=0x700f000
wv4 0x7003000 @ 0x700100c; wv4 0x7004000 @ 0x700200c; wv4 0x7002000 @ 0x700105c
wx a000a000 @ 0x7003014; wx 3101a000 @ 0x7004014
wx 0800090008000a00 @ 0x68fcc0; wv4 0 @ 0x690780; wx 00 @ 0x68e928; wv4 128 @ 0x691a10; wx 00 @ 0x4fdfd8
wx 01 @ 0x700104c; wx 00 @ 0x4fe358; wx 01 @ 0x700300c
aer esp=0x700f000; aer ebp=0x7001000; aer eip=0x4a6e4e; aesu 0x4a6e57; aer eax
```

Repeat the final line after each cumulative edit. EAX was measured on
return to the caller, before the branch that skips reassignment.

| Edit | Gap in pixels | EAX |
|---|---:|---:|
| Initial records | 128 | 1 |
| `wx 3201a000 @ 0x7004014` | 129 | 0 |
| `wx 01 @ 0x4fe006` (rusher upgrade) | 129 | 0 |
| `wx 01 @ 0x4fdfd8` (target upgrade) | 129 | 1 |
| `wx 5101a000 @ 0x7004014` | 160 | 1 |
| `wx 5201a000 @ 0x7004014` | 161 | 0 |
| `wx 00 @ 0x700300c` and `wx 3101a000 @ 0x7004014` | 128, hidden | 0 |
| `wx 01 @ 0x700300c` and `wx 01 @ 0x4fe358` | 128, allied | 0 |

For a hallucination repeat from the initial records with status
0x40000000 at 0x70020dc, 0x2800 at 0x68c330 and byte 0 at 0x68c248.
HP at 0x7002008 of 0x2800, 0x2701 and 0x2700 returned 1, 1 and 0.
For the other two range upgrades use the following replacements on
fresh records. Each input names a type byte at 0x7002064, four bounds
words at `0x68fcc0 + 8 * type`, ground weapon byte at `0x68e928 + type`,
range dword 128 at `0x691a10 + 4 * weapon` and the indicated upgrade
byte set to 1. Clear the flags at `0x690780 + 4 * type`.

| Type and weapon | Bounds | Upgrade byte | Target X returning 1 / 0 |
|---|---|---|---|
| Hydralisk 38 | 10,10,10,12 | 0x4fdfe6 | 339 / 340 |
| Dragoon 66 | 15,15,16,16 | 0x4fdfe9 | 344 / 345 |

### Engine coverage and limits

Before the change a visible Marine at gap 128 lost its current target
to a closer enemy and changed the mission RNG from 0 to 1.
[Trigger tests](../tests/starcraft/test_triggers.c) now confirm retention
and unchanged RNG at 128, reassignment and one draw at 129, both
upgrade boundaries for all three types, ownership of the upgrade, a
longer-ranged Ghost, and the health gate on a hallucination.
`make test-starcraft` passed all 39 cases with dummy video, dummy audio
and loopback access. `build/bin/starcraft --check` passed Terran01.

The measured range cases are stationary. If the target's movement
flags at +0x20 contain mask 0x02 and the rusher is stationary or their
headings differ by more than 32, `0x41bc0a` adds the stopping distance
from `0x405930` shifted right by eight. It uses movement type, speed,
acceleration and the flingy stopping table. The engine does not model
this term or the +0xDC status 0x20 range bonus here. For a current target
that fails the skip, `0x4a6e6f` can seed the search with the target itself
and follow +0x6C. The engine still searches owners in its usual order.
Exact list history, moving engagements and the AI attack arrays remain
open.

## Door signals and collision in the installation missions

**Installed data, 2026-12-28 (#98 and #101).** Following the unit,
flingy, sprite and image rows in the local DAT files gives two IScript
programs. [test_iscript](../tests/starcraft/test_iscript.c) runs each
one from its native entry point. Init shows frame 0, AlmostBuilt shows
frame 9 and script 341 sets the horizontal flip. Each transition advances
every two frames, counting the first pose as frame zero.

| Unit rows | Program | Disable (24) poses | Opening signal | Closing signal |
|---|---|---|---:|---:|
| 205, 207 | 340 | 0 1 2 3 4 4 6 7 8 9 | 18 | 18 |
| 206, 208 | 341 | 1 2 3 4 5 6 7 8 9 | 16 | 18 |

Enable (27) shows poses 9 through 0 in both programs. The repeated 4 in
340 and the first pose of 341 explain why a uniform ten-pose animation
gave the wrong result. The order sees `sigorder 1` on the next 24 Hz
update. See 0x423e90, 0x423ef0 and the call order at 0x434030 above.

**Reproduction.** [test_triggers](../tests/starcraft/test_triggers.c)
isolates the first door action from each mission, preserving the original
location, selector 17, THG2 actors and action bytes. These three raw
state 0 actions each open one closed door through the world ticker.

| Scenario | Location | Unit row | Selected pixel position |
|---|---:|---:|---|
| Terran04 | 26 | 206 | 3104, 656 |
| Zerg05 | 21 | 205 | 2208, 560 |
| Protoss06 | 1 | 207 | 1696, 1072 |

Synthetic actions 0, 4, 5 and 6 exercise both directions. Repeating an
explicit request leaves the pending order running. The tests compare
collision one pixel across the edge, checkpoint after seven frames and
replay through the signal. Layout 33 rejects earlier saves. The order,
pending bit, script cursor, frame and collision state live on the actor.
The loader rebuilds blocking before the next movement query.

**Limits.** Pathfinding samples cell centers in the collision box.
Ground movement tests the unit and door boxes directly. A unit already
inside can move without increasing its overlap. The native destination
search for a trapped unit, region changes, AI refresh, elevation,
visibility and sound still need comparison. The three isolated actions
do not establish full campaign outcomes.

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy TEST_BUDGET=30 make test-starcraft
```

## Concurrent campaign AI scripts

**Confirmed from the installed executable (#98).** The previous notes
transposed owner and PC. The bank lookup at 0x489F08–0x489F0F passes
the owner in ECX and the bank offset in EDX. At 0x489F76–0x489F82 the
new record receives owner at +0x10, PC at +8 and a zero wait at +0x0C.
The interpreter reads the opcode at bank[PC] and advances +8 at
0x48A0BC–0x48A0CD. Action 16 reads just the location byte at 0x4ACEB3
and skips dispatch on zero. The constructor copies the four bounds
at +0x14 before computing the center. A later Move Location cannot
redirect that request.

Records from 0x662288 to the free-list head at 0x6636D8 occupy 0x1450
bytes. The stride at 0x489E15 is 0x34, giving 100 records. The allocator
at 0x489F20 pops a free record and links it in front of [0x662284].
The empty branch at 0x489F6E returns zero. There is no per-player
replacement. The pass at 0x48A080 follows the list from newest to
oldest and caches the successor before dispatch. It tests the old wait
and decrements it. Only a previous value of zero enters the interpreter.
Opcode 2 stores its unsigned 16-bit operand at +0x0C at 0x48AE54.

The unpaused world path 0x4418CE → 0x4419D0 → 0x482FB0 → 0x48A080
runs before the trigger pass at 0x4418EB. A scripted pause skips this
world path while CHK trigger waits continue. The engine converts 30
world ticks to 24 AI frames using a saved remainder. This removes
per-wait millisecond rounding. The first AI step after a request runs
short utilities and town scripts in the same order.

**Verification.** [The trigger regression](../tests/starcraft/test_triggers.c)
queues Ter3, Ally and Enmy for one owner, moves the target location,
and replays the saved queue. The earlier Ally runs last and wins.
Ter3 keeps its cursor through the two stops. Filling the list rejects
the 101st request and stopped scripts release space on the next pass.
Layout 34 stores the ordered threads, captured rectangles, waits, call
stacks and frame remainder. Earlier saves are rejected. The checks
include invalid count, phase, owner, program and return addresses.
The [campaign fixture](../tests/starcraft/test_mission.c) verifies the
Ter3 checkpoint at engine ticks 2 and 60. All 39 StarCraft checks and
the headless smoke run passed. AI region logic, town production,
attack waves and full campaign comparison are still outstanding.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 24 @ 0x4ace90' -c 'pd 24 @ 0x489de1' -c 'pd 68 @ 0x489f20' \
  -c 'pd 15 @ 0x48a080' -c 'pd 16 @ 0x48a0b0' -c 'pd 12 @ 0x48ae3d' \
  -c 'pd 24 @ 0x4418aa' -c 'pd 8 @ 0x4419d0' -c 'pd 4 @ 0x482fb0' \
  -c q data/STARCRAFT/install/files/starcraft.exe
```

## Campaign AI random jumps

**Confirmed from starcraft.exe.** The dispatch table at `0x48af5c`
selects `0x48a39c` for opcode `0x30`. After reading the threshold and
destination, `0x48a3c4` calls `0x46f200` with source 52. With the
simulation gate at `0x634654` enabled, that function increments the
source and total draw counters, advances the common state at `0x634648`
by `state * 22695477 + 1` modulo 2³² and returns bits 16–30. The
comparison at `0x48a3d8` falls through only for a low byte greater
than the threshold. Equality takes the jump.

**Controlled check.** In ESIL, enable the gate, set the state to 1 and
ECX to 52, then step from `0x46f200` to its return. With 90 at
`[esp+0x2c]`, step five instructions from `0x48a3c9` after each draw.

| Draw | State | Result | Low byte | Next instruction |
| --- | ---: | ---: | ---: | --- |
| First | 22695478 | 346 | 90 | `0x48a3e0` masks the destination before the write at `0x48a3e6` |
| Second | 2156045615 | 130 | 130 | `0x48a0bc` reads the next opcode |

The [trigger test](../tests/starcraft/test_triggers.c) saves after the
first branch, replays the second and checks that the next simulation
draw gives 10982. Layout 35 drops the separate AI seed. Earlier saves
are rejected. This matches the individual draw and comparison. Full
mission draw order depends on other consumers, including unimplemented
AI commands.

**Other branch limits.** The race branch at `0x48a4bc` passes the
pointer at thread +0x2c to `0x47d800`. That routine looks up an actor
and uses the owner's race, returning 1 on lookup failure. The ground
branch at `0x48a381` calls `0x47dc70`, which filters actors and calls
`0x4852b0` with coordinates from the thread. The engine's owner race
and unconditional ground assumption still require work. Trace the
selection and reachability checks in a mission with separated land
masses before treating either branch as verified.

## Melee hits within one attack

**Confirmed from the installed executable.** The dispatch at
`0x409a65` indexes `0x40aecc`. Entry `0x1c` at `0x40af3c` points to
`0x40a4b7`. In the executing path, each `attackmelee` calls `0x418c20`
for the current unit before entering the random sound handler at
`0x40a4cd`. That routine uses random source 4. The hit reads the
current target pointer at +0x5c and returns on a null pointer. The
ordinary damage path adds weapon base damage to the upgrade contribution,
shifts left eight bits and calls `0x419530` once. There is no search
for another victim or new cooldown draw in this path.

**Engine check.** The [IScript test](../tests/starcraft/test_iscript.c)
exercises the two melee opcodes in script 163 at frames 4 and 6.
Previously, native weapon 64 did both eight-point hits at engine tick 5.
The Marine had 40 HP at tick 4 and 24 at both ticks 5 and 8. Now its
health goes from 40 to 32 to 24. A save between hits retains the state
and target. The last cue consumes exactly one random draw. Fenix shares
this script. When the first blade kills a Marine, the second leaves a
neighboring Marine unharmed. Direct attacks outside compiled animations
still resolve the aggregate damage. The native playback comparison for
targets changing orders between hits remains open.

```sh
r2 -q -c 'pd 6 @ 0x409a5a' -c 'pxw 4 @ 0x40af3c' -c 'pd 20 @ 0x40a4b7' \
   -c 'pd 77 @ 0x418c20' -c q data/STARCRAFT/install/files/starcraft.exe
SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_iscript
```

## AI elapsed-time branches and child scripts

**Confirmed from starcraft.exe.** Opcode `0x31` at `0x48a3ee` reads a
byte and an absolute word destination. It multiplies the byte by 60
and jumps when the elapsed seconds at `0x4fe410` reach that value.
The trigger clock at `0x4b41c9..0x4b421e` skips the increment during
pause. The engine uses its existing elapsed mission clock, which now
participates in the consistency hash. The exact relation between that
clock and retail wall time at each game speed remains unverified.

Opcode `0x48` at `0x48ace2` passes the owner, absolute destination and
parent rectangle to the ordinary allocator at `0x489f20`. It copies the
pointer at +0x2c on success. The parent continues in either case. The
outer pass at `0x48a08e` has already cached its successor, so a newly
linked child first runs on the next AI frame. The engine copies the
captured rectangle and owner and starts with an empty wait and stack.
It can reuse a slot released earlier in the pass. There is no native
town representation for the +0x2c pointer yet.

**Installed data.** The [bank inventory](../tests/starcraft/test_aiscript_inventory.c)
found nine child launches in TMCu, seven in ZMCu and ten in PMCu.
All 26 destinations and the single time branch lie within their own
script. None of the 35 installed campaign maps directly requests these
three melee scripts. There is no installed Brood War script bank here.

The [trigger test](../tests/starcraft/test_triggers.c) enters the ZMCu
branch at file offset `0x3460`. Just before 20 minutes it waits 1,500
frames with PC `0x3467`. At the threshold the loop takes the jump to
`0x346a` and reaches the next wait at PC `0x347f`. TMCu at `0x079e`
starts a child at `0x09b8`. A separate synthetic bank checks independent
return stacks and waits, moved locations, a full pool, invalid child
addresses and save replay. Both real scripts still report other
unsupported commands.

```sh
r2 -q -c 'pd 20 @ 0x48a3ee' -c 'pd 14 @ 0x48ace2' -c 'pd 16 @ 0x48a080' \
   -c 'pd 24 @ 0x4b41c9' -c q data/STARCRAFT/install/files/starcraft.exe
```

## AI notowns_jump unit-count branch

**Confirmed from the installed executable.** The opcode table at `0x48af5c`
selects handler `0x48a444` for opcode `0x01`. It reads a units.dat row and an
absolute destination, then passes that row and the thread owner to
`0x40e4d0`. That helper returns the owner/type counter at
`0x4f303c + row * 48 + owner * 4`. A nonzero count falls through; zero stores
the destination in the thread PC. The table update at `0x40dc40` excludes
hallucinations (`unit+0xdc & 0x40000000`) and unit types with units.dat flag
`0x10` (turret). It applies a signed count delta and clamps negative results
to zero. It has no completion or loaded-state check, so incomplete placed
buildings and loaded units remain counted. Wrapper `0x40ddd0` supplies the
negative delta; the precise order between a unit reaching zero health and
that decrement remains open.

The installed TMCu script starts at `0x0534`. At file offset `0x09d3`
(relative PC `0x049f`) it contains `01 74 00 c7 09`: test the executing
owner's count of units.dat row 116 and jump to file offset `0x09c7` if empty.
The next command at the branch destination is a native `define_max` sequence.
TMCu has no direct Run AI Script action in the 35 installed campaign CHKs,
but is present in the retail bank as a computer melee script. Other planner
commands in that script remain unsupported and are not replaced with guessed
behavior.

`p_aiscript.c` checks live, non-hallucinated units of the exact native row and
executing owner, excluding turret rows. It includes incomplete and loaded
units. The trigger regression validates the real TMCu cursor and bytes, then
uses short script segments to check empty and present counts, foreign owners,
hallucinations, incomplete and loaded units, zero-health units, turret
exclusion and save replay. The real TMCu branch reaches its 4,500-frame
wait and reports unsupported commands on that path. The local liveness
check ignores zero-health and removed actors. Malformed fixtures reject
an out-of-range unit row, a destination outside the script and a jump
into an operand whose byte would otherwise decode as a stop.

```sh
r2 -q -e bin.cache=true -c 'pxw 2 @ 0x48af5c; pd 20 @ 0x48a444' \
  -c 'pd 40 @ 0x40e4d0' -c 'pd 46 @ 0x40dc40' -c q \
  data/STARCRAFT/install/files/starcraft.exe
```

## Zerg construction image transitions

The installed `starcraft.exe` units.dat descriptors at `0x4ea188` and
`0x4ea338` point to the construction image dwords at `0x68d510` and build
time words at `0x68ddd8`. At `0x436b3d` unit 149 takes the Extractor path.
Both that path (`0x436ba4`) and ordinary construction (`0x436c31`) pass 1
to `0x41dd20`. The image lookup at `0x41dd75` leads through `0x410650`
and `0x409010` to animation 0 at `0x4090d2..0x4090da`.

The order dispatch at `0x4370f0` uses the seven entries at `0x437340`.
States 0 and 2 compare the remaining word at +0xac strictly below
floor(3 × build time / 4) and floor(build time / 2) respectively
(`0x437148`, `0x437210`). The order then ticks construction via
`0x43716b` and `0x415cf0`, which decrements the word at `0x415d26`.
States 1 and 3 start animations 13 and 14 on the following order update
(`0x437201`, `0x437236`). State 1 also removes image 345 on the Extractor.
State 4 observes zero, state 5 starts animation 15 at `0x437262`, and
state 6 waits for order signal bit 4.

The installed images.dat and iscript.bin give these decimal byte offsets.

| Image | Script | Init | SpecialState1 | SpecialState2 | AlmostBuilt |
|---|---|---|---|---|---|
| 102 | 64 | 22117 | 22044 | 22044 | 22097 |
| 103 | 63 | 21928 | 21991 | 22044 | 22097 |
| 104 | 62 | 21702 | 21775 | 21775 | 21828 |
| 105 | 61 | 21568 | 21588 | 21588 | 21641 |

Image 102 shows frames 1–3 with two-frame waits before jumping to its
first loop. AlmostBuilt shows frames 28–30 and signals bit 4. The
[construction fixtures](SC_CONSTRUCTION_FINDINGS.md#zerg-final-construction-phase)
check the main construction image. The [Zerg construction underlay](SC_CONSTRUCTION_FINDINGS.md#zerg-construction-underlay)
fixture now verifies image 106 against the indexed framebuffer. Other
overlay transitions are covered by the focused construction frame regression.
Live retail frame comparison remains unverified.

```sh
r2 -q -c 'pd 85 @ 0x436b3d' -c 'pd 32 @ 0x41dd5b' -c 'pd 13 @ 0x4090c0' \
   -c 'pxw 28 @ 0x437340' -c 'pd 110 @ 0x4370f0' -c 'pd 19 @ 0x415cf0' \
   -c q data/STARCRAFT/install/files/starcraft.exe
```

## Rescue Passive units and Terran01 outcomes

**Confirmed from the installed executable and CHK, 2026-12-29.**
At unit completion, `0x4207d0` sets the completed bit. At `0x4208ac`
it reads the controller at `0x633bc0 + 36 * owner`. Controller 3 gets
order 161 via `0x424b50`. The branch for controller 7 gets 162.
A preplaced unit can therefore receive 161 without an Rscu AI action.

This refines the earlier description of order 161. `0x483ec0` builds a
rectangle from the sprite's center plus and minus 64 pixels in each
axis and calls the unit finder at `0x41c980`. It looks for a human
controller (runtime type 2), represented here by CHK owner type 6.
`0x484002` gives the rescuable actor to that player. For a completed,
grounded depot (units.dat bit 0x1000), `0x483f58..0x483ffa` instead walks
the owner's list and gives each live unit. The special completion test at
`0x4370a0` covers upgrades of Hatchery-family depots. The engine already
keeps the previous building type during these upgrades.

The installed Terran01 UNIT records contain five Marines for player 1
and Raynor (row 19) at (1014,1031) for Rescue Passive player 2. TRIG
index 1 requires player 1 to command at least ten Marines, one Barracks
and one Raynor. In [the gameplay test](../tests/starcraft/test_gameplay.c)
add a Barracks, four Marines and then one Marine at (1046,1031). With
the former loader Raynor stayed with owner 2 in order 0 and result 0
after 16 tics. The same setup now starts him in the rescue order,
transfers him to player 1 and reaches result 1. The score and briefing
load Terran02. Removing player 1's units on a fresh Terran01 activates
TRIG index 0 and reloads Terran01 through the defeat route.

[Trigger tests](../tests/starcraft/test_triggers.c) cover a corner overlap,
a loaded passenger, a distant unit and a lifted depot. The port uses
thinker order for competing human rescuers. The native finder ordering,
exact poll cadence, simultaneous transfers and complete retail mission
playthroughs remain open. The tests arrange actors and run the installed
triggers, without simulating the intervening economy.

```sh
r2 -q -c 'pd 24 @ 0x4208ac' -c 'pd 110 @ 0x483ec0' -c 'pd 21 @ 0x4370a0' -c q data/STARCRAFT/install/files/starcraft.exe
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/starcraft/test_gameplay
SDL_VIDEODRIVER=dummy build/bin/tests/starcraft/test_triggers
```
