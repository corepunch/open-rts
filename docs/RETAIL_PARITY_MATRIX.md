# Retail parity evidence and verification matrix

Scope: issue #103, "Validate full retail parity for Z and StarCraft with
reproducible comparisons". This file is a ledger of what this repository
records today. It is not a parity claim. A row marked "Implemented, unverified"
or "Reference-source only" says nothing about whether the retail game behaves
the same way.

Every status below is backed by a findings-doc section or a test name that was
read while writing this file. Where no backing was found, the status is
**Unknown**.

## Status legend

| Status | Meaning in this file |
|---|---|
| Verified against retail | A findings doc records a retail execution trace (DOSBox-X run and debugger) or observed retail output (a user-supplied retail screenshot) for that exact point. Narrow points only; the row says which. |
| Reference-source only | Evidence is retail data files, static disassembly of the retail executable, or pinned reference source (OpenBW, Stargus, PyMS, Zod). No retail run of that behaviour is recorded. |
| Implemented, unverified | open-rts code and tests exist for the area. No retail comparison is recorded. |
| Different (known) | A findings doc or completeness audit states that open-rts differs from retail or from the native rule for that area. |
| Unknown | The repository does not establish the native behaviour, or no evidence was found. |
| Out of scope | Excluded by an explicit scope statement in the repository. |

The issue column links each area to its specific issue in #96 through #102.
"none filed" means none of those issues covers the row. Issue #104 tracks
the overall effort, including the validation work in #103.

## Environment and reproducibility

- Host used for the repository tests: macOS (Darwin 27.0.0). Headless runs use
  `SDL_VIDEODRIVER=dummy`.
- Z retail execution: DOSBox-X 2026.10.01, build `f1c4414`, on a disposable
  copy of the game data. Recorded in
  [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md), section "Indirect writes and retail
  runtime follow-up".
- The [Z Pyro gates](Z_EXE_FINDINGS.md#pyro-phase-boundary-comparison-in-esil)
  and [StarCraft unloading](SC_EXE_FINDINGS.md#unload-fixtures-in-esil)
  comparisons execute individual blocks of the installed executables with
  controlled inputs in radare2 ESIL. Neither comparison exercises an entire
  mission. StarCraft also has user-supplied screenshot observations in
  the findings, with no full retail session recorded.
- Retail data and executables are proprietary. This file records only file
  names, sizes and SHA-256 values. It copies no game content.

## Fingerprints

Computed with `shasum -a 256` at this revision (`49b5bfc0`, 2026-11-13).

### Z

| File | Size (bytes) | SHA-256 | Reference |
|---|---|---|---|
| `data/Z/ZED.EXE` | 2320417 | `3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676` | Pinned in [ZOD_STARGUS_HANDOVER.md](ZOD_STARGUS_HANDOVER.md) "Native trace continuation" and repeated in [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md). Matches. |
| `data/Z/WARDATA.PAC` | 6959242 | `3a17f168f1b7231be3bac5d324afb1311451aeb4da224b998754851aa035e035` | Archive. Not pinned in the docs. |
| `data/Z/SPRITES.RSC` | 3893081 | `56b79cfaf489bdbcd9fd658c583d01ed31dd4e7b8575042b4fd8c216a3f5f6e8` | Matches the SPRITES.RSC fingerprint in [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md), section "Building windows and sidebar correction (2026-10-15)". |

The Z "Reference pins" in the handover (`reference/zod` at `5ccb43ab76ee08c9f624906fb465dc3ba76a7a35`,
`reference/stargus` at `2a4d54604949e4772f6638a8412c8ebd62444044`) are source
references only. They are not retail fingerprints.

### StarCraft

| File | Size (bytes) | SHA-256 | Reference |
|---|---|---|---|
| `data/StarCraft/StarCraft.iso` | 667961344 | `4f7455c8ea55ca3b7d49209bc25cf9edb62f40a7e06015701159ae47cbd0033b` | Matches [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md), section "Reproducible inputs". |
| `data/StarCraft/INSTALL.EXE` (identical to `data/StarCraft/disc/INSTALL.EXE`) | 601389682 | `ba155a30ca11a57a2ea917cb4f25715f79bee7397ebb16db4816e7725395e58d` | Installer. Contains the MPQ archives. |
| `data/StarCraft/install/files/starcraft.exe` | 979456 | `16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5` | Matches [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md), section "Reproducible inputs". |
| `data/StarCraft/install/files/stardat.mpq` | 60998354 | `4a503190f79289d827bb7ea99f06b8b9f18a120e360f8442e10933939eafb525` | Matches [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md), section "Reproducible inputs". |
| `data/StarCraft/disc/SETUP.EXE` | 25088 | `d82ad1081dfe2e318b6d888666acf1f5edde7d6dfbfebfc53ffaf52dcff90a0b` | Installer front end. Not referenced by the findings docs. |

`data/StarCraft/native/` and `data/StarCraft/maps/` hold extracted data. They
are not fingerprinted here.

## Z: evidence and coverage matrix

Findings docs are in `docs/`. Tests are in `tests/z/`. The `make test-z` target
runs every `tests/z/test_*.c` binary except `test_ai`, plus the applicable
shared suites under `tests/shared/`. `test_ai` runs
only in the soak target.

| Area | Retail evidence (doc + section) | Automated coverage (file: test name) | Status | Linked issue | Next check |
|---|---|---|---|---|---|
| Campaign missions and transitions | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Level loading"; "Native computer scoring and campaign settings (2026-10-18)", "Confirmed settings and clock" | [test_commander.c](../tests/z/test_commander.c): `all 20 campaign intelligence, reserve and territory settings`. [test_ai.c](../tests/z/test_ai.c) plays LEVEL01, LEVEL02 and LEVEL05 (soak only). | Reference-source only | none filed | Run LEVEL01 under DOSBox-X to victory and record the next level chosen. No retail progression is recorded. |
| Unit commands | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Units" (record fields, direction 0 to 7); "Flags, vehicles and grenades"; "Unit statistics" (in "Commander passes and unit statistics (2026-11-06)") | [test_units.c](../tests/z/test_units.c): `selects, walks and moves`, `vehicles compose eight directions and a wreck`. [test_squad.c](../tests/z/test_squad.c): `native eight-way formation rotation` (fail label; the file prints no PASS line). | Reference-source only | none filed | Trace the native move and stop handlers and compare one fixed move in DOSBox-X. Typed routes are a Zod reference, see the next Z row for routes. |
| Building commands | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Buildings" (74-byte type table); "Building windows and sidebar correction (2026-10-15)"; "Production window dragging (2026-11-13)" | [test_hud.c](../tests/z/test_hud.c): `native level-1 options, 17 product previews at 1x/2x, production and draggable window` | Reference-source only | none filed | Compare sidebar hit regions in DOSBox-X at the same resolution. |
| Production and construction | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Production availability thresholds (2026-10-15)"; "Native production timing for all units (2026-10-15)", which states "No original executable was run" | [test_production.c](../tests/z/test_production.c): `territory gun stock, production cap and mixed placement`. [test_commander.c](../tests/z/test_commander.c): `native initial manufacturing selector follows army strength, not unit counts` | Reference-source only | none filed | Time one Grunt and one Jeep in DOSBox-X at two territory counts and compare with the traced formula. |
| Building reconstruction and crane service (Task 7) | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Task 7, automatic bridge reconstruction and crane poses (2026-11-11)", subsection "Indirect writes and retail runtime follow-up". DOSBox-X runtime: a stock Crane assigned task 9 when its radar died; a Fire Truck fixture was skipped at `0x1843e`. The section says a gameplay trigger for task 7 "remains unverified". | [test_commander_service.c](../tests/z/test_commander_service.c): `native bridge timer, crane reservation, segment effects and save/load`, `task 7 retains damaged owned buildings and returns when healed`, `native building reconstruction and wreck state` | Verified against retail (narrow: damaged-list membership, task dispatch at radar death, Fire Truck skip; not the task 7 producer) | none filed | Find the code that produces task 7 with a DOSBox-X write watchpoint during a normal campaign turn. |
| Economy (territory capacity, flags, stored guns) | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Stored guns and territory capacity (2026-11-12)"; "Flags, vehicles and grenades"; "Confirmed territory scoring and allocation" | [test_capture.c](../tests/z/test_capture.c): `flags change hands with their buildings`. [test_production.c](../tests/z/test_production.c): `territory gun stock, production cap and mixed placement` | Reference-source only | none filed | Record territory-capacity effects in DOSBox-X at two territory counts. |
| Combat and projectiles | [LEVEL20 damage and slot order](Z_EXE_FINDINGS.md#damage-signs-and-slot-order-in-level20) and [lead and recovery](Z_EXE_FINDINGS.md#fixed-gun-lead-and-recovery-in-level20) confirm exact-zero survival, subsequent death, first-free callback order, cursor phase, accuracy draws, knockdown and order continuation. | [Damage](../tests/z/test_damage.c), [fixed guns](../tests/z/test_lead.c), [cursor replay](../tests/z/test_terrain_speed.c), [knockdown](../tests/z/test_knockdown.c) and [simultaneous hits](../tests/z/test_combat.c) pass with Z layout 35. | Different (known) | #96, #103 | Compare continuous movement and follower action 7, global RNG order, avoidance, group targets and robot damage scaling in real battles. |
| Laser presentation | [LEVEL20 tracer comparison](Z_EXE_FINDINGS.md#laser-tracer-comparison-in-level20) measured ten bearings and both VESA frames. | [Laser test](../tests/z/test_laser.c) matched 20,480 indexed pixels and checks redraw, clipping, slot reuse and hash isolation. | Verified against retail | #96 | The comparison covers individual draws. Compare continuous motion and the alternate drawing mode separately. |
| Projectiles (shells, grenades, missiles) | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Shell blast selection (2026-11-12)"; "Shell flight (2026-11-12)"; grenade launch and scatter in "Unit statistics" | [test_combat.c](../tests/z/test_combat.c): `shell blast hits enemies inside native bounds once`, `shell flight uses native major-axis speed`, `shells retain their aim when targets move or are removed`, `shell travels and survives save and shooter removal` | Reference-source only | #96 | Capture one Medium Tank shell in DOSBox-X and compare its flight frames with the test timing. |
| APC crews and ground fire | [LEVEL20 gates](Z_EXE_FINDINGS.md#level20-debugger-comparison-of-command-5-and-apc-gates), [Pyro](Z_EXE_FINDINGS.md#pyro-point-orders-in-level20) and [Fire Truck](Z_EXE_FINDINGS.md#fire-truck-spray-and-native-pass-order) establish the launch and spray paths. [Flight analysis](Z_FIRE_LIMITS.md) identifies the slot aliases, response gates and the two display limits. | [APC](../tests/z/test_apc_scan.c), [point orders](../tests/z/test_point.c), [flight capacity and arrival](../tests/z/test_projectile_slots.c), [flame response](../tests/z/test_flame_response.c) and [display](Z_FIRE_DISPLAY.md) check movement, expiry, hit order and replay. | Different (known) | #97, #100, #103 | The port keeps display pressure out of simulation. Compare natural native overflow reset, different peer views and moving salvos. |
| Ambient actors and bursts | [Controlled LEVEL01](Z_EXE_FINDINGS.md#level01-house-inhabitants-and-native-movement) gives 60 actors from seed 4D3C. [Particle landing](Z_EXE_FINDINGS.md#ambient-burst-landing-and-chained-damage) reaches chained damage after 46, 56, 66 or 76 in-bounds updates. | [Ambient](../tests/z/test_ambient.c) matches the ordered table through step 160. The [caller audit](Z_AMBIENT_CALLERS.md) covers 36 maps and Gopher and water callbacks. [Landing](Z_AMBIENT_BURSTS.md) includes object and unit probes, particle capacity, terrain, water and rotation. | Verified against retail for the recorded trace points only | #100, #103 | Compare long-run natural occupancy, unrepresented particle classes, Gopher timing and native rotation pixels. |
| Pathing and terrain | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Flags, vehicles and grenades" (terrain codes `0x23`, `0x24`); "Cliffs, vehicle objectives and per-level computer orders (2026-10-18)", "Confirmed: damageable cliff cells"; "Movement modifier investigation" | [test_cliffs.c](../tests/z/test_cliffs.c): `faces block movement`. [test_terrain_speed.c](../tests/z/test_terrain_speed.c): `native terrain modifiers, clamping and damaged vehicle speed`. [test_detour.c](../tests/z/test_detour.c): `moving units divert to flags, crates and empty vehicles` | Reference-source only | none filed | Trace the movement height-transition and path-node rules that the cliff section lists as unknown, then test a ramp crossing in DOSBox-X. |
| AI (scripted and autonomous) | [Commander findings](Z_EXE_FINDINGS.md) record native scoring and defensive responses. [Pyro point orders](Z_EXE_FINDINGS.md#pyro-point-orders-in-level20) trace the task 6 decision. | [Commander tests](../tests/z/test_commander.c) cover ranking and reserves. [Service tests](../tests/z/test_commander_service.c) check bridge search and repair. [Point tests](../tests/z/test_point.c) exercise task 6 robot and vehicle leaders. [AI soak](../tests/z/test_ai.c) runs separately. | Reference-source only | #97, #103 | Compare LEVEL01 choices, map-object targeting and the full command sequence in DOSBox-X. |
| Triggers and objectives | No trigger interpreter is documented in [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md). The task 7 section says its gameplay trigger "remains unverified". Fort capture is the only objective the docs describe ("Forts"). | [test_fort.c](../tests/z/test_fort.c): `the player takes the computer's fort and wins`, `the computer takes the player's fort and the player loses` | Unknown | none filed | Search ZED.EXE and LEVEL data for scripted objective records. If none exist, document fort capture as the only Z objective. |
| UI and HUD | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Building windows and sidebar correction (2026-10-15)", including "Confirmed: sidebar coordinates and portrait composition"; "Verification and remaining differences" (retail behaviour at viewport edges is unknown) | [test_hud.c](../tests/z/test_hud.c): `native level-1 options, 17 product previews at 1x/2x, production and draggable window`. [test_panel.c](../tests/z/test_panel.c): `panel and production portrait art decode from SHEADFX.PAC/HEADFX.PAC` | Reference-source only | none filed | Capture the level 1 HUD in DOSBox-X and diff it with the `--screenshot` BMP. Resolve the viewport-edge drag question. |
| Menus and front end | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Retail main menu and multiplayer setup (2026-10-18)"; "Implementation boundary and remaining unknowns"; "Not decoded yet" (T, D and Z buttons unported) | [test_menu.c](../tests/z/test_menu.c): `retail menus, native pixels, replay, load, scaling, LAN browse and 2/3/4-player launch` | Reference-source only | none filed | Trace the T, D and Z button handlers and compare the main menu in DOSBox-X at 640x480. |
| Audio | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet": "Audio sample rates and the front end ... remain unported". No audio section exists. | None in `tests/z/`. The shared engine suite `tests/shared/test_sound.c` (`engine sound loading, channels, barks, visibility and lifecycle without retail data`) runs under `test-z` but does not test Z retail audio. | Unknown | none filed | Trace the sound-driver calls and sample rates in ZED.EXE; use the DIG.INI settings from the DOSBox-X run. |
| Animation and assets | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Drawing"; "The sprite list" (8-byte entries sorted by y); "Not decoded yet" (per-sprite trailing byte, DOOR.PAC members, HEADFX BOTTOM members) | [test_units.c](../tests/z/test_units.c): `vehicles compose eight directions and a wreck`. [test_panel.c](../tests/z/test_panel.c): `panel and production portrait art decode from SHEADFX.PAC/HEADFX.PAC` | Reference-source only | none filed | Decode the per-sprite trailing byte and compare the sprite list drawn in DOSBox-X for one frame. |
| Save and load | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) records versioned save layouts in several sections (for example the APC section and the shell section). No retail save-file format is documented. | [test_commander_service.c](../tests/z/test_commander_service.c): `native bridge timer, crane reservation, segment effects and save/load`. [test_combat.c](../tests/z/test_combat.c): `shell travels and survives save and shooter removal`. [test_capture.c](../tests/z/test_capture.c) and [test_cliffs.c](../tests/z/test_cliffs.c) round-trip saves (fail labels `save flag and crate`, `load rubble`) | Implemented, unverified | none filed | Decide whether retail save interop is in scope. If it is, add a retail save round-trip check. |
| Multiplayer and determinism | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Random numbers" (network games reset the seed to `0x3039` at `0x49c77`; single player does not); "Retail main menu and multiplayer setup (2026-10-18)" | [test_menu.c](../tests/z/test_menu.c): `2/3/4-player launch`. Shared, run under `test-z`: [test_consistency.c](../tests/shared/test_consistency.c) `consistency vector names the diverging subsystem and ignores selection`; [test_net_menu.c](../tests/shared/test_net_menu.c) `shared network menu creates, browses, joins and starts`. Loopback protocol: [test_network.c](../tests/network/test_network.c) (`test-network`). | Unknown | none filed | Determine whether retail multiplayer can run as two DOSBox-X instances. If it cannot, record retail interop as out of scope. |
| Malformed input | No Z malformed-asset trace is documented. Handling is engine-level. | [test_capture.c](../tests/z/test_capture.c): `malformed crew records are rejected without changes`. [test_combat.c](../tests/z/test_combat.c): `malformed crews cannot affect combat`. [test_capture.c](../tests/z/test_capture.c): fail label `zero player count rejects without mutating level`. `tests/loader_catalog.c` has no Z entry. | Implemented, unverified | none filed | Add Z loader fixtures (truncated and corrupt ZED-derived data) to the loader catalog. |
| Restarts, ownership and cross-game regressions | None in the Z findings. `make test-model-commands` covers Dark Colony and Dark Reign only (Makefile). | Shared suites run under `test-z`: [test_retaliation.c](../tests/shared/test_retaliation.c) `shared retaliation, pursuit, return fire and target cleanup`; [test_waypoints.c](../tests/shared/test_waypoints.c) `shared route traversal, cancellation, ownership, checksums, atomic commands and editing` | Unknown | none filed | Add a Z load, quit and reload test and check object ownership after restart. |

Z detail for the Task 7 row: the doc's own conclusion is that the damaged-list
path is "consistent with a service path whose producer is absent or disabled in
this build". That is an inference, not an observed retail trigger.

## StarCraft: evidence and coverage matrix

`make test-starcraft` runs every `tests/starcraft/test_*.c` binary except
`test_ai`. `test_ai` runs only in the soak target. The shared
`tests/shared/` suites are not part of `test-starcraft`.

| Area | Retail evidence (doc + section) | Automated coverage (file: test name) | Status | Linked issue | Next check |
|---|---|---|---|---|---|
| Campaign missions and transitions | [Player selection](SC_EXE_FINDINGS.md#command-and-bring-player-selection) explains two incorrect opening defeats. Full retail sessions remain outstanding. | [Campaign inventory](../tests/starcraft/test_triggers.c) classifies action and condition IDs. [Mission checks](../tests/starcraft/test_mission.c) load all 35 installed CHKs, verify 32 tutorial or chapter routes, three terminal chapters and three explicit overrides, retry the Terran04 and Protoss06 hero losses, and check Zerg05 opening switches. [Campaign UI](../tests/starcraft/test_gameplay.c) loads Terran02 and retries Terran01 after [real TRIG outcomes](SC_EXE_FINDINGS.md#rescue-passive-units-and-terran01-outcomes) with controlled units. | Different (known) | #98, #103 | Exercise win, loss and transition for each mission and compare event order against retail playback. |
| Unit commands | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Core orders, first implementation (2026-10-11)"; "Queued player orders" (OpenBW `issue_order`); "Cloaked Ghost acquisition" (OpenBW). "Completeness recheck (2026-10-11)": exact retail semantics remain unverified. | [test_orders.c](../tests/starcraft/test_orders.c): RTS_CHECK label `StarCraft orders` (Hold, attack and move-only checks). [test_play.c](../tests/starcraft/test_play.c): `shared move/attack, mineral hauling, worker construction, unit training, fog and CHK economy`. [test_initial_states.c](../tests/starcraft/test_initial_states.c): `initial CHK cloak and burrow state flags` and [Arbiter fields](SC_INITIAL_STATE_FINDINGS.md#arbiter-fields-and-manual-cloak-controls) including mixed command cards and saved coverage. | Implemented, unverified | #99 | Compare queued orders, Hold, Patrol and the cloak field entry and exit frames against a retail run. |
| Building commands | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Production pipeline and building controls (2026-10-11)" (assets and reference layout; no executable instruction inspected); "Resource strip and command-card input (2026-10-11)" | [test_construction.c](../tests/starcraft/test_construction.c): `StarCraft Terran, Protoss and Zerg construction foundations`. [test_zerg.c](../tests/starcraft/test_zerg.c): `larvae and eggs, hatchery tiers, colonies, guardians, creep and psi`. [test_units.c](../tests/starcraft/test_units.c): `interceptors, scarabs, siege mode, add-ons, Bunkers, Archons, research, every spell` | Implemented, unverified | #99 (selectable construction sites) | Compare the command card for each building type with a retail screenshot series. |
| Production and construction | [Construction](SC_CONSTRUCTION_FINDINGS.md) and [readiness](SC_CONSTRUCTION_READINESS.md) describe per-frame HP and shields, service gates, target priority and creep spread. | [Construction frames](../tests/starcraft/test_construction_frames.c) cover the [Extractor and Spawning Pool phases](SC_CONSTRUCTION_FINDINGS.md#zerg-final-construction-phase), damage and cancellation. The suite also checks [add-ons](../tests/starcraft/test_addon_construction.c), [parent panel progress and cancellation](../tests/starcraft/test_gameplay.c), [creep](../tests/starcraft/test_creep.c), [target priority](../tests/starcraft/test_autotarget_priority.c) and [larvae](../tests/starcraft/test_larva.c). | Different (known) | #99 | Compare underlays, frame-by-frame worker poses, incomplete buildings and the edge of creep on partly walkable ground during a retail build and cancellation. |
| Economy (mining, gas, supply) | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Repair bounds, Follow, flight and gathering waits (2026-10-11)": "no retail executable was run"; inputs are DAT data and OpenBW and Stargus source. | [test_mining.c](../tests/starcraft/test_mining.c): RTS_CHECK label `StarCraft mining` (cargo and return checks; the file prints no PASS line). [test_play.c](../tests/starcraft/test_play.c): `mineral hauling` | Implemented, unverified | none filed | Time one mineral trip in a retail run (cargo count and walk time) and compare with the gathering waits. |
| Combat | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Combat model from the DATs (2026-10-09)" ("No executable was disassembled"); "Regenerating hit points (2026-11-12)"; "Terran building fire (2026-11-12)"; "Completeness recheck" says damage timing is not verified against the executable | [test_combat.c](../tests/starcraft/test_combat.c): `ground and air weapons, damage types, shields and Shield Battery, hits, splash, glaive bounces` | Reference-source only | none filed (timing gaps are in #101) | Record HP per tick for one Marine against one Zergling in a retail run and compare. |
| Projectiles | [Projectile visuals](SC_PROJECTILE_VISUALS.md) and [audio timing](SC_AUDIO_FINDINGS.md) cover the runtime interpreter. [Eleven weapon rows](SC_PROJECTILE_VISUALS.md#impact-timing-from-installed-images) emit the hit image before the first wait. [Melee attacks](SC_EXE_FINDINGS.md#melee-hits-within-one-attack) apply each Zealot and Fenix blade at its own script cue. | [Opcode inventory](../tests/starcraft/test_iscript_inventory.c), [interpreter](../tests/starcraft/test_iscript.c) and [projectiles](../tests/starcraft/test_projectiles.c). | Implemented, unverified | #101 | Record a retail Glaive Wurm bounce and compare flight, damage, effect and sound frames. |
| Abilities | [Initial state findings](SC_INITIAL_STATE_FINDINGS.md) record the research and disabled-unit gates for cloak and burrow. | [Initial state tests](../tests/starcraft/test_initial_states.c) exercise both toggles on CHK units after load, including the Unburrow animation lock. [Larvae](../tests/starcraft/test_larva.c) cover Egg refunds, Lair timer reset and survival on receding creep. | Implemented, unverified | #99 | Compare manual commands, order transitions and creep edges during live retail play. |
| Transport and unloading | [Retail instructions](SC_EXE_FINDINGS.md#unload-fixtures-in-esil) match the first three distinct Marine candidates, both exclusive map limits, the carrier delay write and its gating behavior. [OpenBW](SC_TRANSPORT_FINDINGS.md) supplies the passenger timers. | [Placement](../tests/starcraft/test_placement.c), [passengers](../tests/starcraft/test_transport.c) and [cooldowns](../tests/starcraft/test_cooldowns.c) pass. | Different (known) | #102, #103 | Capture mixed-blocker ties, terrain contours and first Reaver fire in live play. The controlled comparison supplies the finder response. |
| Pathing and terrain | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Simulation terrain and random rolls (2026-11-12)" (OpenBW source); "MTXM bit 15 and creep (2026-11-13)"; "CV5 terrain placement flags (2026-11-13)"; "Fog: shared semantics, unverified retail geometry" | [test_map.c](../tests/starcraft/test_map.c): `CV5 terrain flags, dynamic creep, refinery exceptions and partial VF4 constrain placement`, `MTXM bit 15 is masked for graphics without granting Zerg creep placement` | Different (known) | #99 (creep); fog geometry: none filed | Compare one Dragoon shot across cover and high ground in a retail run. Resolve the fog geometry question. |
| Campaign AI | [Concurrent scripts](SC_EXE_FINDINGS.md#concurrent-campaign-ai-scripts) run newest first, capture their rectangles and wait in native frames. [Child scripts and time jumps](SC_EXE_FINDINGS.md#ai-elapsed-time-branches-and-child-scripts) use the captured rectangle and elapsed mission seconds. The [SuiR comparison](SC_EXE_FINDINGS.md#suir-return-fire-and-target-retention) confirms stationary return range and the upgrade owner. | [Inventory](../tests/starcraft/test_aiscript_inventory.c), [utility effects and malformed saves](../tests/starcraft/test_triggers.c) and [Terran03 replay](../tests/starcraft/test_mission.c) cover the installed bank, a synthetic call stack, simultaneous scripts, pause and the 100-script limit. | Different (known) | #98 | Compare live town production, attack waves and AI regions for Suic, MvTe, VluA and ClrC. |
| Triggers and objectives | [Command and Bring](SC_EXE_FINDINGS.md#command-and-bring-player-selection) count the selected players. [THG2 loading](SC_EXE_FINDINGS.md#thg2-ownership-and-trap-initialization) establishes neutral door ownership and initial trap disable. | [Campaign segments](../tests/starcraft/test_mission.c) cover Terran04 and Protoss06 hero loss and Zerg05 speech and switches. [Triggers](../tests/starcraft/test_triggers.c) cover pause, leaderboard, Talking Portrait, saves and Doodad State. | Different (known) | #98 | [Door orders](SC_EXE_FINDINGS.md#door-signals-and-collision-in-the-installation-missions) now wait for IScript signals. Compare [displacement on closing](SC_EXE_FINDINGS.md#closing-door-overlap-and-movement), pathing and campaign result timing in live play. |
| UI and HUD | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Shared gameplay and single-player flow (2026-10-08)" (HUD tip position and multi-selection wireframes, from user-supplied retail screenshots) and "Selected-unit status, equipment and compact font (2026-10-11)" (Kerrigan and SCV panel layout, from user-supplied screenshots). These are narrow points. [BLIZZARD_COMPLETENESS_AUDIT.md](BLIZZARD_COMPLETENESS_AUDIT.md) "HUD/results/multiplayer": score, damaged wireframes and complete race panels are not exact. | [test_native.c](../tests/starcraft/test_native.c): `native dialogs, portraits, direction and movement verified` (the printed line includes "malformed assets rejected") | Different (known) | none filed | Compare each in-game panel with a retail screenshot set. Specify which narrow points are already matched. |
| Menus and front end | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Single-player glue screens (2026-10-09)"; "Native multiplayer screens (2026-10-09)" (Create screen matched to a user-supplied screenshot) and "Games browser versus map selection (2026-10-09)"; "Explicit remaining unknowns and limits" (race popup, Terran-only briefing art, synthetic score screen); "Options and saved-game dialogs (2026-11-12)" | [test_glue.c](../tests/starcraft/test_glue.c) (no PASS line; decodes `palnl/backgnd.pcx` and writes a BMP). [test_multiplayer.c](../tests/starcraft/test_multiplayer.c) includes [net_lobby_regression.h](../tests/net_lobby_regression.h): `native multiplayer discovery, map-title server, player count, race, speed, chat, readiness and map launch` | Different (known) | none filed | Compare each glue screen with a retail screenshot set, then implement the race popup and per-race briefing art. |
| Audio | [Retail channel trace](SC_EXE_FINDINGS.md#sound-channel-allocation) confirms eight slots, free order, strict ties and protection. The [projectile sound inventory](SC_AUDIO_FINDINGS.md#projectile-sound-inventory-and-bounce-playback) confirms both Glave Wurm bounce rows. | [Script timing](../tests/starcraft/test_iscript.c) checks the [Ultralisk and Zealot attack cues](SC_AUDIO_FINDINGS.md#unit-attack-and-death-sound-timing-2026-12-28) against cumulative script time and restores a swing. [Native bank](../tests/starcraft/test_sounds.c) and [shared pool](../tests/shared/test_sound.c) check sample loading, saturation, replacement, trigger WAVs and speech mute. | Different (known) | #101 | Compare random, multi-hit and spell cues against retail recordings. |
| Animation and assets | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Confirmed: UI assets and layout are external"; "Unit image chain and terrain" (native GRP, FNT, DAT, TBL chain); "Animations, research, triggers and the in-level screens (2026-10-09)" ("IScript compiler corrections"). [BLIZZARD_COMPLETENESS_AUDIT.md](BLIZZARD_COMPLETENESS_AUDIT.md) "Animation": the runtime skips sound, movement and most combat opcodes. | [test_native.c](../tests/starcraft/test_native.c): `228 units, %d GRPs, %u native frames; malformed assets rejected`. [test_gameplay.c](../tests/starcraft/test_gameplay.c): `native animations, gathering, construction, training, research, combat, deaths` | Different (known) | #101 | Compare one unit's IScript sequence (the `SCVWalking` moving-glow case in "2026-10-11: moving SCV engine glow") frame by frame with a retail capture. |
| Save and load | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Options and saved-game dialogs (2026-11-12)": Load Saved lists retail `.snx` files and loading is not implemented. [Z_STARGUS_WORKLIST.md](Z_STARGUS_WORKLIST.md) "StarCraft: interface, saves, audio and external compatibility": `G_SaveInfo` rejects `.snx`. [BLIZZARD_COMPLETENESS_AUDIT.md](BLIZZARD_COMPLETENESS_AUDIT.md) "Saves/options/audio" covers the engine `.sav` path. | [test_save.c](../tests/starcraft/test_save.c): `StarCraft mission save round trip and malformed runtime rejection` | Different (known) | none filed | Decide whether retail `.snx` import is in scope. If it is, add a parser fixture from a native save. |
| Multiplayer and determinism | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Native multiplayer screens (2026-10-09)": the session under those screens is the engine TCP lobby. "Establish retail network compatibility" is listed as Unknown in [Z_STARGUS_WORKLIST.md](Z_STARGUS_WORKLIST.md). | [test_multiplayer.c](../tests/starcraft/test_multiplayer.c) via [net_lobby_regression.h](../tests/net_lobby_regression.h): `native multiplayer discovery, map-title server, player count, race, speed, chat, readiness and map launch`. Loopback protocol: [test_network.c](../tests/network/test_network.c) `deferred orders, selection independence, owner checks, stable IDs and production` (`test-network`). | Unknown | none filed | Determine the retail network protocol path. Until then, retail interop is unverified and only the engine protocol is tested. |
| Malformed input | [SC_FORMATS.md](SC_FORMATS.md) (format reference "checked against the pinned schemas and current C readers"); [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Complete glue asset and shortcut audit (2026-10-09)" (a decoder defect was exposed by the scan). No retail malformed-input trace is recorded. | [test_map.c](../tests/starcraft/test_map.c): `reordered/unknown CHK chunks, truncated sections, invalid dimensions, missing MTXM and invalid tile IDs`. [test_save.c](../tests/starcraft/test_save.c): `StarCraft mission save round trip and malformed runtime rejection`. [test_native.c](../tests/starcraft/test_native.c): `malformed assets rejected`. [test_ruleset_patch.c](../tests/starcraft/test_ruleset_patch.c): `CHK UNIx, UPGx, TECx and PUNI overlay the checked-in tables` | Implemented, unverified | none filed | Run a headless pass over all installed campaign CHKs and record accepted and rejected counts. |
| Restarts, ownership and cross-game regressions | None in the StarCraft findings. `make test-starcraft` runs only `tests/starcraft/` binaries. | [test_play.c](../tests/starcraft/test_play.c): `fog and CHK economy`. No restart test. Cross-game: `make test-model-commands` covers Dark Colony and Dark Reign only. | Unknown | none filed | Add a load, quit and reload test to `test-starcraft`, with an ownership check after the reload. |

## Original test-file inventory

This historical inventory counts `PASS` output sites (`grep -c PASS`) in the
files reviewed for the original baseline. The coverage matrix above includes
later tests. Use the runner's count of completed binaries for current results.

### tests/z

| File | PASS sites | Areas covered |
|---|---|---|
| [test_ai.c](../tests/z/test_ai.c) | 2 | Soak: computer plays LEVEL01, LEVEL02, LEVEL05 (`test-ai` only, not in `test-z`) |
| [test_capture.c](../tests/z/test_capture.c) | 6 | Flags, Jeeps, grenades, crates, APC boarding and ejection, malformed crews |
| [test_cliffs.c](../tests/z/test_cliffs.c) | 1 | Cliff blockers, rubble, save and load |
| [test_combat.c](../tests/z/test_combat.c) | 11 | Pyro flame, Fire Trucks, shells, vehicle thresholds, robots, squads |
| [test_commander.c](../tests/z/test_commander.c) | 41 | AI settings, ranking, reserves, garrisons, defence, bridges, cranes, task 7, reconstruction |
| [test_detour.c](../tests/z/test_detour.c) | 1 | Diversion to flags, crates and empty vehicles |
| [test_fort.c](../tests/z/test_fort.c) | 3 | Forts, win and loss |
| [test_hud.c](../tests/z/test_hud.c) | 1 | HUD, product previews, production window drag |
| [test_menu.c](../tests/z/test_menu.c) | 1 | Front end, replay, load, LAN browse, 2/3/4-player launch |
| [test_panel.c](../tests/z/test_panel.c) | 1 | Panel and portrait art decode |
| [test_production.c](../tests/z/test_production.c) | 1 | Gun stock, production cap, mixed placement |
| [test_squad.c](../tests/z/test_squad.c) | 0 | Formation grids and rotation (fail-only labels; exit status is the result) |
| [test_terrain_speed.c](../tests/z/test_terrain_speed.c) | 1 | Terrain speed modifiers and damaged vehicle speed |
| [test_units.c](../tests/z/test_units.c) | 6 | Level 1 loading, selection and movement, Grunts, Medium Tank, vehicles, statistics |

### tests/starcraft

| File | PASS sites | Areas covered |
|---|---|---|
| [test_abilities.c](../tests/starcraft/test_abilities.c) | 1 | Stim, mines, burrow, Recall, Stasis, Infestation, Psionic Storm, status effects |
| [test_ai.c](../tests/starcraft/test_ai.c) | 2 | Doctrines, openings, Zerg tech (`test-soak` only, not in `test-starcraft`) |
| [test_combat.c](../tests/starcraft/test_combat.c) | 1 | Weapons, damage types, shields, splash, glaive bounces |
| [test_construction.c](../tests/starcraft/test_construction.c) | 1 | Construction foundations for the three races |
| [test_foundation_readiness.c](../tests/starcraft/test_foundation_readiness.c) | 1 | Incomplete buildings and operational readiness |
| [test_gameplay.c](../tests/starcraft/test_gameplay.c) | 1 | Animations, gathering, construction, training, research, combat, deaths |
| [test_glue.c](../tests/starcraft/test_glue.c) | 0 | Glue palette and dialog decode (exit status is the result) |
| [test_initial_states.c](../tests/starcraft/test_initial_states.c) | 1 | Initial cloak and burrow flags |
| [test_map.c](../tests/starcraft/test_map.c) | 5 | CHK loading, MTXM, CV5, malformed CHK, upgrade and tech levels |
| [test_mining.c](../tests/starcraft/test_mining.c) | 0 | Mining cycle (RTS_CHECK labels) |
| [test_mission.c](../tests/starcraft/test_mission.c) | 1 | Campaign advance, triggers, elimination, supply, Terran 01 |
| [test_multiplayer.c](../tests/starcraft/test_multiplayer.c) | 0 | Lobby launch (through the shared header `net_lobby_regression.h`) |
| [test_native.c](../tests/starcraft/test_native.c) | 1 | Native unit assets, GRPs, malformed assets, dialogs |
| [test_orders.c](../tests/starcraft/test_orders.c) | 0 | Hold, attack, move-only orders (RTS_CHECK labels) |
| [test_play.c](../tests/starcraft/test_play.c) | 1 | Move and attack, mineral hauling, construction, training, fog, CHK economy |
| [test_projectiles.c](../tests/starcraft/test_projectiles.c) | 1 | Projectile flight, aim, upgrades, dead shooter, save |
| [test_ruleset_patch.c](../tests/starcraft/test_ruleset_patch.c) | 1 | CHK UNIx, UPGx, TECx and PUNI overlays |
| [test_save.c](../tests/starcraft/test_save.c) | 1 | Mission save round trip and malformed saves |
| [test_sounds.c](../tests/starcraft/test_sounds.c) | 1 | sfxdata bank, unit responses, weapon and death sounds, advisors |
| [test_tech_path.c](../tests/starcraft/test_tech_path.c) | 0 | Terran tech paths (shared header [tech_path_regression.h](../tests/tech_path_regression.h)) |
| [test_tech_path_protoss.c](../tests/starcraft/test_tech_path_protoss.c) | 0 | Protoss tech paths (shared header) |
| [test_tech_path_zerg.c](../tests/starcraft/test_tech_path_zerg.c) | 0 | Zerg tech paths (shared header) |
| [test_units.c](../tests/starcraft/test_units.c) | 1 | Interceptors, scarabs, siege, add-ons, Bunkers, Archons, research, spells |
| [test_zerg.c](../tests/starcraft/test_zerg.c) | 1 | Larvae, eggs, hatchery tiers, colonies, creep, psi |

## Known differences without an issue

Only differences that no issue in #96 to #102 names are listed here. Each is
taken from the section named. None has an issue filed. Filing is not done by
this file.

| Difference | Source (doc + section) | One-line proposed investigation |
|---|---|---|
| StarCraft retail `.snx` load is not implemented | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Options and saved-game dialogs (2026-11-12)" | Build a parser fixture from a native `.snx` and compare its load with the engine path. |
| Race selection cycles a button instead of the retail popup; briefing always uses Terran art | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Explicit remaining unknowns and limits" | Capture the retail race popup and per-race briefing art and implement the popup. |
| Score screen is a synthetic engine result menu | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Explicit remaining unknowns and limits" | Capture the retail score screen after a campaign victory and compare its fields. |
| MRGN location count: open-rts accepts up to 256; OpenBW and PyMS maximums differ | [Z_STARGUS_WORKLIST.md](Z_STARGUS_WORKLIST.md) "Second audit, 2026-11-13" | Confirm the retail maximum from sample CHK files and the pinned sources before choosing a cap. |
| Upgrade rows 47 to 61 have no runtime definitions | [Z_STARGUS_WORKLIST.md](Z_STARGUS_WORKLIST.md) "Second audit, 2026-11-13" and "Completeness recheck (2026-10-11)" in [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) | Check which PUPx rows the installed campaign CHKs reference. |
| Z T, D and Z front-end buttons are unported | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet" | Trace each button's handler in ZED.EXE and compare the click result in DOSBox-X. |
| Z grenade tracked-scatter radius (`+0x67` bit `0x80`) is not modelled | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Unit statistics" | Trace the radius branch at `0x75d04` and compare a tracked grenade landing. Adjacent to #96 but not named there. |
| Z mobile missile type `0x18` secondary state is not modelled | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Unit statistics" | Trace the type-0x18 branch and record one volley in DOSBox-X. Adjacent to #96 but not named there. |
| Z robot hospital and ICBM launcher sprites are not used by any retail level | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet" | Confirm no LEVEL file places them, then record them as out of scope. |

## Unknowns needing an investigation plan

| Unknown | Source (doc + section) | One-line investigation |
|---|---|---|
| Meaning of CPUPLR setting byte `0x8a3` | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Cliffs, vehicle objectives and per-level computer orders" and "Native computer scoring and campaign settings" | Trace every reader of `0x8a3` in ZED.EXE with radare2 and test one changed value in DOSBox-X. |
| How the fort releases its starting robots (`do_fort_sequence`) and how CPUPLR groups are chosen | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet" | Break at the fort start in DOSBox-X on LEVEL01 and record the released robot groups. |
| Grenade burst sprites, radius and damage per unit; throw range limit | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet" | Decode the burst routine and compare one grenade hit against a Grunt in DOSBox-X. |
| Robot `+0x24`, weapon `+0x21`/`+0x24`, body `+0x18`/`+0x19` fields | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet" | Map each field's reads and writes in ZED.EXE and set one value in a fixture. |
| `BRIDGEnn.DAT`, `MULT.DAT`, the five unknown object-record bytes, and the Z `DOOR.PAC` members | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet"; MULT.DAT is covered in "Production availability thresholds" | Diff the files across two levels and correlate changes with the object list. |
| Source of the task 7 service request (the producer) | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Indirect writes and retail runtime follow-up" ("A gameplay trigger for task 7 remains unverified") | Set a DOSBox-X write watchpoint on the task byte during a full campaign turn. |
| Movement height transition and path-node rules | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Cliffs, vehicle objectives and per-level computer orders" | Trace the transition routine and test a ramp crossing for one unit in DOSBox-X. |
| Native missile reaction (action `0x2b`): displacement and damage immunity | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Commander passes and unit statistics" and [ZOD_STARGUS_HANDOVER.md](ZOD_STARGUS_HANDOVER.md) "Native trace continuation" | Trace action `0x2b` (`0x62cec`) and record a unit under a missile burst. |
| Retail view behaviour at viewport edges for the production window drag | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Verification and remaining differences" | Drag the window to each edge in DOSBox-X and record the clamp. |
| Z audio: sample rates and the sound-driver calls | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Not decoded yet" | Trace the audio calls in ZED.EXE and record the rates used with DIG.INI. |
| Z retail multiplayer and seed behaviour (`0x49c77`) | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Random numbers" | Decide if two DOSBox-X instances can run retail multiplayer; if not, mark interop out of scope. |
| Zero-survivor presentation of a captured fort | [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md) "Forts" ("native zero-survivor presentation is not established") | Empty a fort in DOSBox-X and record the screen. |
| Campaign AI production and attack scheduling | [Script checkpoints](SC_EXE_FINDINGS.md#campaign-ai-script-checkpoints) | Compare a retail town's build queue and first wave to the corresponding campaign script. Covered by #98. |
| Trigger action 42 on an occupied door | [Collision trace](SC_EXE_FINDINGS.md#closing-door-overlap-and-movement) | Raw state 0 toggles the first matching unit. Trace the exit search and subsequent path when two units overlap the door. Covered by #98. |
| StarCraft fog geometry | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Fog: shared semantics, unverified retail geometry" | Compare the fog boundary for one unit in a retail screenshot with the engine result. |
| Most and Least trigger conditions (score ranking) | [SC_EXE_FINDINGS.md](SC_EXE_FINDINGS.md) "Most Kills", "Most Resources" and "Highest/Lowest Score" sections | Compare one trigger's result with a retail run of the same map. |
| Retail network compatibility and cross-platform deterministic replay | [Z_STARGUS_WORKLIST.md](Z_STARGUS_WORKLIST.md) "StarCraft: interface, saves, audio and external compatibility" | Establish the retail protocol path and record one replay hash comparison. |

## Out of scope (stated in the repository)

- StarCraft Brood War gameplay and expansion campaigns. The completeness audit
  says catalog coverage "is not Brood War gameplay coverage"
  ([BLIZZARD_COMPLETENESS_AUDIT.md](BLIZZARD_COMPLETENESS_AUDIT.md) "Expansion").
- Z DOS demo and the Z95 replay edition. [Z_EXE_FINDINGS.md](Z_EXE_FINDINGS.md)
  analyses them, but the Replay file is not matched to a physical pressing and
  no parity claim is made for it.
- Native StarCraft `.snx` loading is listed as a known difference above, not as
  out of scope.

## Runnable commands and dated baseline

Commands from issue #103 (run from the repository root; the Z and StarCraft
suites need the native data under `data/`, and the network suite needs
loopback permission):

```sh
make
env SDL_VIDEODRIVER=dummy TEST_JOBS=8 TEST_BUDGET=30 make test-z
env SDL_VIDEODRIVER=dummy TEST_JOBS=8 TEST_BUDGET=30 make test-starcraft
make test-network
```

Other targets named in the docs: `make test-ai` (soak, long), `make test-model-commands`
(Dark Colony and Dark Reign), `make test-loaders`.

**Dated baseline, not parity evidence.** Issue #103 records that at commit
`49b5bfc0` on 2026-11-13, `make test-z` passed 27 test binaries and
`make test-starcraft` passed 23. These counts were taken from the issue text.
They were not re-run for this file. A passing headless test shows that the
open-rts path works. It does not show retail equivalence.

**Headless verification on 2026-12-28.** After the creep art change the
integrated run passed 360 of 373 cases, including all 35 Z, 39 StarCraft,
40 Dark Reign, 33 7th Legion and 38 KKnD checks. The four loader
checks passed separately.
The 13 failures were in Warcraft II. Nine cases could not load
`EARS.PUD`, `ARENA.PUD` or `3VS5.PUD`. The others failed an animation
digest, a combat hash, the computer program bank size and a research
label lookup. The separate network run passed 19 of 19. These counts
exclude the long soak target. With the dependency cache already built
and the Makefile unchanged, the integrated check used the following
commands with loopback access.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy TEST_BUDGET=30 TEST_JOBS=5
make -o Makefile -sj7 -k all test
make -o Makefile -sj4 test-network
```

After the subsequent Z slot change, the cliff save test caught a blast
retaining its flight slot. Releasing it at impact and exercising that
transition in the combat fixtures resolved the failure. With Z layout 34
all 36 cases passed in `make test-z` with loopback access. Both Z and
StarCraft passed their headless `--check` runs.

After the THG2 and layout 32 changes, `make test-starcraft` passed
all 38 cases again, including save, trigger and multiplayer checks.
The standalone `build/bin/tests/starcraft/test_ai` run passed in about
14 minutes, beyond the default 600-second soak budget. The Zerg,
Terran and Protoss simulations made 218, 161 and 121 purchases and
launched 17, 6 and 8 waves respectively. Both sides of the duel held
waves and retreated. The default `--check` smoke run passed in 7th
Legion, KKnD, Dark Reign, Z and StarCraft.
The [LEVEL20 comparisons](Z_EXE_FINDINGS.md#laser-tracer-comparison-in-level20)
used a running DOS executable. StarCraft unloading, sound allocation
and door overlap used controlled CPU state. Full retail playthroughs
remain outstanding.

**Door and supply verification on 2026-12-28.** With StarCraft layout
33, the combined command `make -o Makefile -sj7 -k all test test-network`
under the same headless environment passed 361 of 374 tests, all four
loader cases and all 19 network cases. The passing tests included all
39 StarCraft, 36 Z and 40 Dark Reign cases. The same 13 Warcraft II
failures listed above remain. Headless `--check` passed for all three
games. Dark Reign logged missing `SNOW/SPRITEEX.FTG`. This run excludes
the long soak and live retail playback.

**Concurrent AI, Extractor and attack timing verification.** The local
batch from `5fa40471` through `cfa3e0a6` passed the following checks with
`SDL_VIDEODRIVER=dummy`, `SDL_AUDIODRIVER=dummy`, `TEST_JOBS=5` and
`TEST_BUDGET=30`. Both build invocations reused the Makefile timestamp
override for the existing object cache.

| Command | Result |
| --- | --- |
| `make -o Makefile -sj7 -k all test-z test-dark-reign test-network` | Built all games. All 36 Z, 39 Dark Reign and 19 loopback checks passed. |
| `make -o Makefile -sj6 build/bin/starcraft test-starcraft` | All 39 passed after the attack timing change, including save, trigger and multiplayer cases. |
| `build/bin/tests/starcraft/test_iscript --audio-inventory` | The four multi-sound ground attacks used distinct frames on the sampled path. |
| `build/bin/tests/starcraft/test_triggers` | The added two-survivor queue check passed. Ter3 and VluA still report unsupported commands. |
| `build/bin/z --check`, `build/bin/dark-reign --check`, `build/bin/starcraft --check` | All passed. Dark Reign still reported missing `SNOW/SPRITEEX.FTG`. |

After the [random jump correction](SC_EXE_FINDINGS.md#campaign-ai-random-jumps),
the same StarCraft command passed all 39 checks again. The headless smoke
run also passed. StarCraft layout 35 rejects earlier saves.

The network target links the
Dark Colony engine and exercises shared networking. Game-specific tests
exercise local lockstep. Retail protocol and save interoperability remain
unverified. This batch did not repeat the broad suite, soak or complete
retail campaigns. The earlier Warcraft II failures remain open.

### Ground fire, Zerg construction, melee and AI verification on 2026-12-28

The local batch from `4f14ed4f` through `1a400b51` used the installed
assets above. The Makefile was unchanged. These commands reused the build
cache and local UDP loopback.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy TEST_BUDGET=30 TEST_JOBS=5
make -o Makefile -sj7 -k all test-z test-starcraft test-dark-reign test-network
build/bin/z --check
build/bin/starcraft --check
build/bin/dark-reign --check
```

All 36 Z, 39 StarCraft, 39 Dark Reign and 19 network tests passed.
All three headless smoke checks passed. Z layout 35 and StarCraft layout
36 reject earlier saves.

| Issue and fixture | Expected and observed | Remaining comparison |
|---|---|---|
| #100, LEVEL01 Pyro and controlled LEVEL20 retail call | [Retail and engine](Z_EXE_FINDINGS.md#ground-fire-allocation-in-level20) agreed on seeds 0xfa2f and 0xf103, a full table refusing fire, and reuse of slot 72 before 200. | Capture the native display limits and ambient interactions in a moving firefight. |
| #99, Extractor and Spawning Pool | [Main image transitions](SC_EXE_FINDINGS.md#zerg-construction-image-transitions) started at 447 and 297 frames remaining for the Extractor, 897 and 597 for the Pool. The Pool replay hash matched across the first transition. | Compare the main image and underlay together during retail construction. |
| #101, Zealot against a Marine | [Two blade cues](SC_EXE_FINDINGS.md#melee-hits-within-one-attack) changed HP from 40 to 32 to 24, including reload between hits. | Capture changes of target and orders between strikes. |
| #98, installed AI bank | [Time and child branches](SC_EXE_FINDINGS.md#ai-elapsed-time-branches-and-child-scripts) left ZMCu at 0x3467 before 20 minutes and 0x347f at the threshold. TMCu started a child at 0x09b8. | Replay full mission scripts. The installed campaigns do not directly launch the three custom scripts containing these branches. |

The AI diagnostics still reported unsupported commands in Suic, Ter3,
VluA, TMCu and ZMCu. The installed data lacks the Dark Templar ready
sample `PDTRdy00.WAV`, and Dark Reign reported missing
`SNOW/SPRITEEX.FTG`. This batch covered engine replay and local networking.
Full campaign playthroughs, live retail comparisons and interoperability
remain open in #103 and #104. The broader suite and soak were outside
this game-specific run. The 13 earlier Warcraft II failures remain open.

### Controlled comparisons on 2026-12-29

The base for this series is `b7792a9d` after PR #108. With installed
data, dummy SDL video and audio, five test jobs and a 30-second budget,
`make -sj6 -k -o Makefile all test` at `80badfc7` passed 360 of 375.
StarCraft passed 39 and Dark Reign passed 40. The same 13 Warcraft II
cases listed above failed. Two Z assertions assumed random history from
before the house pass. [Production](../tests/z/test_production.c) now
accounts for the 152 extra draws on LEVEL01. [Pyro](../tests/z/test_point.c)
checks four fixed seeds across the three available eight-pixel aims.
At `5f40b7e5`, all 37 Z tests passed across `make -sj5 -o Makefile test-z`
and a loopback-enabled retry of `test_menu` and `test_net_menu` after
the sandbox denied port allocation. The initial `make test-network`
passed 19 cases. Headless `--check` passed for all three games.

| Fixture | Compared result | Remaining work |
|---|---|---|
| #100, controlled LEVEL20 and LEVEL01 | [Fire Truck](Z_EXE_FINDINGS.md#fire-truck-spray-and-native-pass-order) reached eight shots through step 7. [Residents](Z_EXE_FINDINGS.md#level01-house-inhabitants-and-native-movement) matched the DOSBox-X checkpoints through step 160, ending at seed 9C71. Z layout 37 saves both additions. | Compare moving traffic and nozzle tracking, other generators, projectile interactions and display limits. |
| #98, TMCu | [Owner count](SC_EXE_FINDINGS.md#ai-notowns_jump-unit-count-branch) at 0x09d3 took the zero-count branch to 0x09c7. The test includes a restored script cursor. | Compare the death boundary and the unsupported campaign AI commands. |
| #99, Spawning Pool and Pylon | [Shadow](SC_CONSTRUCTION_FINDINGS.md#zerg-construction-underlay) pixels matched the active frame with Badlands row 18. [Warp In](SC_CONSTRUCTION_FINDINGS.md#pylon-warp-in-overlay) used native light rows on frames 23, 38 and 70. All 16 supported Warp In bodies passed the stage checks. | These are engine comparisons against the installed assets. Record the corresponding live StarCraft frames and creep boundaries. |

### Z flame and ambient checks on 2026-12-30

Issue #100 builds on `3e59592f`. The open-rts Z suite ran with the
installed Z data on macOS 27.2.1 arm64. The [DOS image fingerprint](Z_FIRE_LIMITS.md)
identifies the static source. The [pinned Zod implementation](../REFERENCES.md)
provided independent examples of dodge orders, hut residents and effect
drawing. The native observations are archived. This run used open-rts
with dummy SDL drivers and loopback networking.

| Scene | Expected and observed | Evidence limit |
| --- | --- | --- |
| [LEVEL20](Z_FLAME_RESPONSE.md) | At accuracy 64 the scan accepts 20 pixels and skips 21. The installed Psycho arrives after 100 further ticks with identical replay checksums. | The radius matches archived calls. Route timing is an engine result. |
| [Display](Z_FIRE_DISPLAY.md) | Fire as draw 401 gives the same crop as fire alone. Visible and culled worlds have identical state through native step 10. | Two engine worlds in network mode. No new original multiplayer trace. |
| [LEVEL01](Z_AMBIENT_BURSTS.md) | Step 66 lands at (717,778). Dry and water cases end at seeds `0x9a07` and `0x0521`. | The trajectory matches the archived original. The fragment counts test the static paths at fixed detail 3. |
| [Callers](Z_AMBIENT_CALLERS.md) | Gopher return begins on walking step 48 and ends on 66. LEVEL09, LEVEL17 and LEVEL13 replace their surface actors after two updates. | Engine scenes and static callbacks. Original timing outside the archived traces remains with #103. |

```sh
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy TEST_JOBS=3 make -sj5 test-z build/bin/z
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy TEST_JOBS=5 TEST_BUDGET=30 make -o Makefile -ksj6 test-network build/bin/z
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/z --check
```

All 44 Z tests and 19 networking tests passed. The LEVEL01 smoke check
loaded 512 tiles and 313 units. The 57 commander cases now run in two
groups. With eight workers the service group exceeded the five-second
timeout. With three workers the strategy and service groups passed in
3.0 and 2.7 seconds respectively under that same limit.

## Acceptance checklist for this file

- Every linked path exists (checked with `ls` before commit).
- Every test name in an "Automated coverage" cell appears in the named file
  (checked with `grep -F`).
- `git diff --check` is clean.
- The file contains no retail game content. Only names, sizes and hashes are
  recorded.
