# StarCraft construction lifecycle

## Implemented model

Construction now creates a selectable, damageable StarCraft building object
after the worker reaches the chosen approach position. The object carries its
remaining build time in the existing `production_t`, and its frame countdown,
race-specific construction stage and Zerg Drone return HP in `sc.construction`.
The latter is saved and hashed with StarCraft's mobj state. The current
StarCraft save layout is 38.

The shared game layer exposes construction lifecycle hooks, but their weak
defaults preserve other plugins' existing worker-build behavior. StarCraft
revalidates placement, requirements and resources when the worker arrives; it
debits costs only when construction starts. A now-invalid site or unavailable
resources ends the pending order without charging, following the order paths
in OpenBW. A site reserves its footprint by existing building collision and
remains incomplete until its build timer reaches zero.

Terran construction keeps the SCV linked to the site. Construction pauses if
the SCV dies, leaves, or loses its construction order. A new SCV can resume a
same-owner unfinished site by issuing the construction order at the same cell.
Right-clicking an unfinished same-owner foundation with an SCV also resumes
it. An accepted immediate replacement order cancels a worker's pending order
before the foundation starts; invalid commands leave it intact. An explicit
repair order is accepted while an SCV has a pending placement, and an invalid
Harvest on an empty cell leaves the placement and its Shift queue intact.
Harvest requests are committed per worker only after that worker passes vent,
reachability and approach checks; a failed member of a mixed selection keeps
its construction order. A successful direct Harvest proceeds through travel
to mining, becomes the active queue order, and keeps subsequent Shift orders
pending. If a Terran SCV leaves an active foundation to harvest, the SCV and
site links are cleared immediately and the site pauses at its current progress.
A Terran SCV that finishes a Refinery is handed to the remapped gas vent, as
OpenBW's `order_ConstructingBuilding` completion path does. A failed arrival-time
placement or resource check discards the active build but keeps queued orders.
Queued orders remain behind an active construction and resume after completion.
A queued order added while the SCV walks to the site survives foundation
creation. A Protoss Probe is released with its queued orders as soon as the
foundation appears. If a foundation dies, its linked SCV immediately loses the
stale target and construction order. Incomplete buildings do not contribute
supply until completion.
Protoss releases the Probe immediately after placing the foundation. Zerg
morphs the Drone in place and restores its saved integer HP if the unfinished
building is cancelled. The fractional wound is discarded, matching OpenBW's
saved integer Drone HP with a one-point minimum (`bwgame.h:2947`, restored at
`2352` and `2376`). Cancelling an incomplete building refunds 75 percent
of its mineral and gas cost, matching OpenBW's `partially_refund_unit_costs`.
Cancelling a worker's pending order before a foundation exists charges nothing.

## Per-frame HP and shield update (OpenBW, implemented)

Confirmed in the pinned OpenBW source (function names, not line numbers):

- `initialize_unit_type`: a new unit starts at `hitpoints/10` (raw 1/256 HP
  truncating division; `create_unit` and `zerg_building_start_construction`
  set the same value). `hp_construction_rate = (hp - hp/10 + build_time - 1) /
  build_time` in raw 1/256 HP (a round-up division, minimum 1 raw). For grounded
  buildings with shields the start is `shield/10` and
  `shield_construction_rate = (shield - shield/10) / build_time` (truncating,
  floor of one whole point). Build time 0 uses one remaining frame, an HP rate
  of 1 raw unit (1/256 HP) and a shield rate of 256 raw units (1 HP).
- Terran, `resume_building_unit` (called from `order_ConstructingBuilding`
  while the SCV is in its building states 4 and up): `set_unit_hp(hp + rate)`,
  then if time remains decrement it and return, otherwise `finish_building_unit`
  and `complete_unit`. So a Terran building takes `build_time + 1` steps.
- Protoss, `order_IncompleteWarping`: state 0 moves to state 1 on the frame that
  sees remaining time 0, and every state 0 frame then decrements remaining time and
  adds HP and shield steps (`build_time + 1` steps). States 1 to 3 add nothing and
  wait on IScript signals before `finish_building_unit`/`complete_unit`.
- Zerg, `order_IncompleteMorphing` (also used for the Extractor): remaining time and
  HP step together while time remains, plus the two frames of states 4 and 5
  (`build_time + 2` steps); state 6 waits for IScript signal 4. Building morphs
  (`unit_type_is_morphing_building`, Hatchery to Lair and so on) skip the HP step,
  and on completion add the new type's HP minus the old type's.
- `set_unit_hp` and `set_unit_shield_points` clamp at the maximum, so a step never
  overfills. `finish_building_unit` fills HP and shields only when time remains,
  which none of the three normal paths reach: a building completes with whatever it
  holds. Damage (`unit_deal_damage`) has no special case for incomplete units; it
  just subtracts. Early damage is therefore not healed, apart from the rounding
  overshoot of the last steps being clamped at the maximum.
- Shields also regenerate by 7 raw per frame in `update_unit_values`, for incomplete
  buildings too (HP regeneration and Terran burning need `u_completed`).

Local implementation: `G_ModelUpdateConstruction` in `games/starcraft/p_prod.c`
runs the steps once per 24 Hz frame the tic covers, using raw 1/256 HP held as
`hp` and `sc.wound`. Authoritative build progress is `sc.construction.frames`
(frames left). For an SCV-made Terran foundation, `sc.construction.stage` is the
saved 0–6 incomplete-building order state. For Protoss and Zerg, it counts
hand-over frames after the timer.
`production->time_left_ms` is rewritten from the frame count each tic so the
status bar and the saved-duration validation keep working. Both fields are hashed
and saved with the mobj (save layout 38). The shared ticker still subtracts the
tic from `time_left_ms` before the hook, which is why the frame count is kept
separately. A cancelled Zerg building returns its Drone with a zero wound;
cancelling an Extractor returns a fresh full-HP Drone, as `cancel_building_unit`
does (its previous HP is the geyser's, capped at a Drone's maximum).

### Script-signalled completion (Protoss warp-in and Zerg final state)

`sc.construction.stage` now counts the frames since T, the first frame on which
OpenBW's state machine sees the build timer at zero, and the foundation
completes after `sc_hand_over(type)` such frames (`games/starcraft/p_handover.c`,
read from `iscript.bin` when it loads). Each number below is a script wait count
combined with OpenBW's frame order: a unit's order runs first and its sprite's
image scripts after, in every frame; `sprite_run_anim` and `create_image` run
call 0 of a script at once, the sprite pass of the same frame runs call 1, and
call j (j >= 1) runs in the frame start + j - 1; an order sees a signal one
frame after the sprite pass that set it.

- Zerg (`order_IncompleteMorphing`): T is state 4 (timer zero), state 5 at T + 1
  runs AlmostBuilt on the construction image (units.dat `construction_animation`
  column, PyMS `UnitsDAT`), which signals `sigorder 4` on call 6 (every Zerg
  construction image 102 to 105 has it, the Extractor's 102 included; 101, the Infested Command Center's, has no animations). State 6 sees it
  in frame T + 1 + 6 = T + 7 and completes without a step (it returns). Steps stay
  on T and T + 1: `build_time + 2`. The first batch took the signal as instant and
  completed on T + 2: five frames early.
- Protoss (`order_IncompleteWarping`): the foundation sprite holds the Warp Anchor
  image (211, script 191). State 0 at T runs its SpecialState1, `sigorder 1` on
  call 4, which state 1 takes on T + 4. State 1 then starts the Warp Texture script
  193 Init (two calls in that frame; `sigorder 1` on call 19), which state 2 sees
  18 frames later, T + 22, when it runs WarpIn on the building. WarpIn overlays
  the warp-flash image (draw function 17: `image_update_warpin`, data1 48 to 63,
  data2 2 reloading to 2: increments on frames 2, 5, ... 44 after creation, the
  signal on frame 47, seen by state 3 on frame 48): T + 22 + 48 = T + 70 for
  every warped-in building (Nexus, Pylon, Assimilator, Gateway and so on; types
  whose WarpIn overlays nothing, such as the Stasis Cell and the Khaydarin
  Crystal, have none). States 1 to 3 return without a step, but state 3 falls
  through to the HP and shield step after `complete_unit`, so the completing frame
  steps once more: `build_time + 2` steps, not `build_time + 1`. The first batch
  completed on T + 1 and without that last step.

Without `iscript.bin` the table is empty and the first batch's instant signals
remain (Protoss T + 1, Zerg T + 2, no step on completion). Terran
(`resume_building_unit`) needs no signal. The existing `stage` field stores
either these Protoss/Zerg hand-over frames or the separate Terran order state.

### Terran foundation art and SCV loop

OpenBW's pinned
[`order_IncompleteBuilding`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L4620-L4640)
uses strict HP checks above 20%, 40% and 60%. Each check advances the order
state. The next 24 Hz update runs SpecialState1, SpecialState2 or AlmostBuilt.
The `order_ConstructingBuilding` worker loop
([source](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L4642-L4738))
repeats the stages in order states 4–8. Its compiled worker loop runs
AlmostBuilt for `30 + (lcg_rand(10) & 63)` native frames, then runs
GndAttkToIdle and returns to state 4.

`G_ModelCanProgressConstruction` advances the Terran site's saved order state
once per native frame before checking whether its SCV can progress. Thus a
threshold crossed just before the SCV leaves still gets its next-frame art
transition while build time remains paused. `tests/starcraft/test_construction_stages.c`
loads the tutorial CHK and native art, checks the Supply Depot's authored frames
0, 1, 2 and 1, and exercises strict thresholds with 351 maximum HP, including
70.199 HP versus 70.2 at the 20% boundary. It also checks pause, replacement,
save/hash and completion. `tests/starcraft/test_save.c` checks that the saved
pending stage 1 action becomes stage 2 after four native updates.

The AlmostBuilt IScript body loops independently of the construction order. The
local SCV order moves to a point sampled from the native building sprite extent,
faces the site, then starts `SC_TIMER_MAIN_ORDER` for 30–93 native frames. The
timer loses exactly one count per 24 Hz frame. `test_scv_work.c` saved the burst
at 89 frames and replayed its remaining 89 frames to the same consistency hash,
including 22 zero-frame 30 Hz tics. Its native tutorial run measured a maximum
worker step of 5 pixels, raw site HP from 13,184 to 31,616 and build time from
24,917 to 20,917 ms.

Sprite sampling covers the full GRP rectangle, so the first chosen point can be
outside the placement footprint. The test waits for a real blocked work point
before interrupting. At pixel (1708,219), ordinary position checks rejected the
SCV while the linked work check allowed it. A nearby move to (1648,208) reached a
legal position. The site paused on detachment and accepted a second SCV while
the first kept its move order and exited. Terrain, door and other-building cell
checks use one temporary test cell and restore its previous map values.

An immediate second build can arrive while the SCV still stands in the old
foundation and its home navigation region is zero. `P_ApproachFootprint` now
uses a validated egress bay only to choose the route region. It keeps the SCV's
actual position for distance and movement. `test_gameplay` completes a Barracks
and immediately orders the same SCV to place an Engineering Bay.

The loaded SCV script is 84. AlmostBuilt starts at PC 29501. It sets vertical
position to zero, waits one frame, shows frame 34, uses weapon 14, waits one
frame, shows frame 17, waits 8–10 frames and loops to frame 34. GndAttkToIdle
starts at PC 29541. It shows frame 0, then jumps to WalkingToIdle at PC 31162.
That script waits 125 frames and loops. Direct Init at PC 29466 also shows
frame 0 before entering the same idle wait. Walking at PC 29488 shows frame 0,
sets its side graphic and enters that wait. OpenBW starts the worker drill
timer when it reaches the required facing, then starts GndAttkToIdle when the
timer expires. The local order returns through the SCV Init state. Init and
GndAttkToIdle both show frame 0 and enter the same PC 31162 wait, so their
visible idle pose and following wait match. Their entry PCs differ. The worker
test checks the idle state group and frame after the burst, not a hidden PC match.

CHK UNIS rows with `use_default` clear patch `sc_unit_t.build_time`, including
zero. OpenBW treats zero as one remaining frame with an HP construction rate of
one raw fp8 unit, or 1/256 HP. Its shield rate is one whole HP. The pinned
[`operator ""_fp8`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/util.h#L715-L717)
uses `from_raw`, which establishes those units. Locally, a zero-time
worker-built or add-on construction now gets one frame and a 42 ms queue. Its
HP step is one raw unit. The shield step is 256 raw units. The regression
`tests/starcraft/test_construction_zero_time.c` decodes zero-time UNIS rows for
a Supply Depot and Pylon. It preserves their other unit values and applies the
decoded rules through the regular patch path.

The SCV Depot starts at 12,800 raw HP. After one point of damage it has 12,544
raw HP, then finishes at 12,546 after two one-raw construction steps. The
Probe Pylon has already taken its first step when the same-tic production pass
exposes it. It starts at 7,681 raw HP and 7,936 shield raw, then finishes at
7,682 HP raw and 8,206 shield raw. The shield total includes one remaining
256-raw construction step and two native frames of 7-raw regeneration. Save
and reload preserves the Depot's 42/42 ms queue, one remaining frame, damaged
HP and consistency hash.

Build time 1 gets a 42 ms queue. Its first Zerg phase thresholds do not match
remaining frame 1, so that build skips SpecialState1 and SpecialState2. A C
probe scanned all 35 installed campaign `scenario.chk` files. It found 31
importer-usable unit-rule sections, all `UNIS`, and four files without a usable
`UNIS` or `UNIx` section. The 31 sections had zero explicit unit rows, so no
zero or one build-time override appeared among the 45 worker-built building
and add-on recipe rows or any other unit row. The four files without usable
rules were not inspected for unit overrides.

The probe follows the importer's `UNIx`-before-`UNIS` precedence and 3,648-byte
minimum in [`sc_decode_rules`](../games/starcraft/w_chk.c#L447-L448). It reads
the `use_default` byte at each row and the little-endian build time at
`1824 + 2 * row`, matching [`decode_units`](../games/starcraft/w_chk.c#L393-L403).
Custom map overrides remain outside this campaign survey. For a custom Zerg
building with build time 0 or 1, pinned OpenBW's
[`order_IncompleteMorphing`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L6508-L6577)
tests `remaining_build_time < build_time * 3 / 4` in state 0. The threshold is
zero for both values, so after remaining time reaches zero the strict check
stays false and the order does not advance. The local model keeps its finite
Zerg handover for this hypothetical custom data.

The [Zerg final construction phase](#zerg-final-construction-phase)
now uses the construction image. Worker timing, linked-cell movement and legal
exit have focused runtime coverage. Random placement follows the sprite rectangle
and LCG, so tests verify collision and reachable exit behavior instead of one
fixed work point across maps. The order and sprite-pass timing comes from `update_unit`,
`iscript_execute_sprite` and `sprite_run_anim` in the pinned OpenBW.

### Pylon Warp In overlay

**Confirmed from installed files.** Pylon's unit row 156 resolves through
units.dat, flingy.dat and sprites.dat to body image 189 (script 181). Its
WarpIn entry at iscript.bin byte 13299 is `imgol 190 0 0; goto ...`. Image
190 is `protoss/pylon.grp`, draw function 17, not turning, with script 192.
That GRP has one 64 by 64 frame and shares the body GRP pointer. Its image
offset is (0,0), so the renderer reuses the cached body sheet. The loader
derives the first stage from the two script signals independently of GRP
availability. The existing hand-over counter starts at data1 48 and reaches
63. On all 16 tested Protoss building types the flash first appears at
stored construction stage 23 and remains through stage 70. This gives T+22
through the frame before T+70 completion.

**Compositor evidence.** OpenBW's pinned
[`ui/ui.h` draw function switch, lines 965–973](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/ui/ui.h#L965-L973)
selects `tileset_img.light_pcx.at(0).data` and advances by
`256 * (modifier_data1 - 1)`. It maps each nontransparent source pixel to the
destination pixel's value through that selected row; the source color is
ignored. In the installed tileset assets, `light.pcx` is a 256 by 63 indexed
sheet, so modifier values 48–63 select rows 47–62. The renderer reuses
`V_DrawSilhouetteColormap` with those rows and caches only the 16 required
rows (4096 bytes). The focused test compares framebuffer output against an
independent silhouette draw using the installed `light.pcx` row at start,
midpoint and final stage, and checks that cancellation and completion remove
the effect.

This establishes the OpenBW behavior and the port's matching implementation.
The retail executable's draw-function-17 compositor has not been independently
traced, so retail equivalence remains unverified.

The command card status panel shows the site's queue and progress bar and
offers cancellation for the site. Incomplete sites are excluded from
`G_ModelHasActorType`, so building prerequisites only become available once
construction finishes. `sc_start` runs before construction shields are
reduced to their initial partial value, preventing the first unit tick from
restoring full shields.

## Evidence and limits

The pinned OpenBW reference is documented in `REFERENCES.md` and its source is
[`bwgame.h`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h).

- `order_PlaceBuilding` rechecks location, affordability and placement after
  movement. On success it creates an incomplete building and links the SCV
  (`bwgame.h:4569–4640`). `order_ConstructingBuilding` maintains the SCV
  connection and calls `resume_building_unit` while construction is active
  (`bwgame.h:4642–4738`). On completion, it sends an SCV that built a Refinery
  into gas harvesting. The local model keeps a linked SCV, advances site art at
  the 20/40/60% thresholds, repositions through its own foundation cells, and
  runs the timed drill cycle. `test_scv_work.c` covers timer save replay, pause,
  replacement, collision checks and a legal interrupted exit.
- `order_Repair` rejects incomplete, Stasis, loaded, non-mechanical, and
  non-Terran targets (`bwgame.h:4925–4948`). Local repair checks construction
  readiness and Stasis again while the order is active.
- `order_PlaceProtossBuilding` revalidates after movement, spends resources,
  creates the incomplete foundation, then releases the Probe (`bwgame.h:6937–6995`).
  `order_IncompleteWarping` advances remaining time, HP, and shields
  (`bwgame.h:6997–7046`).
- `order_DroneLand`/`order_DroneBuild` revalidate after movement and charge
  only after a valid site is reached. Then the Drone morphs into the building
  (`bwgame.h:6391–6506`). Ordinary Zerg buildings morph the Drone in place.
  The Extractor keeps its original geyser actor and inactive vent during
  construction, hides the actor, and draws the installed equivalent of image
  345 below the foundation. The underlay disappears on the native 448 to 447
  frame boundary (`bwgame.h:3034–3045`, `bwgame.h:6490–6496`,
  `bwgame.h:6514–6521`). Cancellation and site death restore the same geyser
  actor and vent. Completion transfers the existing vent to the Extractor and
  removes the geyser. Image 345 is an `images.dat` row whose first column
  indexes `images.tbl`. It resolves to `neutral\\geyser.grp`. Its Init uses
  script 202 and `playframtile 0`, so the compiled geyser spawn state selects
  the ERA frame.
  The local implementation preserves the Drone mobj and restores saved integer
  HP on cancellation except for the Extractor, which returns a full-health
  Drone. The final Zerg transition uses the native image. Unit birth art from
  `order_ZergBirth` is a separate egg-to-unit path and is not part of building
  construction.
- `cancel_building_unit` and `cancel_morphing_building` handle unfinished
  objects, including the 75-percent refund and Drone restoration
  (`bwgame.h:2333–2439`).

These are OpenBW behavioral references, not a new retail executable trace.
The per-frame arithmetic is OpenBW's; presentation gaps are listed above.

## Verification

`tests/starcraft/test_construction_frames.c` pins exact integer values: Barracks
(start 25600 raw, +192 per frame) at frames 100 and 600 and over its whole life
(1201 frames), early and late damage (final 951 HP plus 64/256 and 1000 HP plus
64/256), SCV leave and replacement, 75 percent refund; Pylon (HP +154, shields
+153 and regeneration, 452 frames, Probe released at once, refund); Spawning Pool
(+144, 1203 frames, damaged-Drone restoration, refund) and Extractor cancel.
The Pylon completes on frame 521 (T + 70; 452 steps) and the Spawning Pool
1100 frames after the 100th step plus 8 (T + 7; steps unchanged), `hand_over_table`
checks 70 and 7 for every warped-in and Zerg building and none for Terran types,
`protoss_hand_over` checks the step on T, none on T + 1 to T + 69 and one on the
completing frame, and cancelling during the hand-over; `unmodelled` checks the
first batch's numbers without script data.
Commands run: `make build/bin/starcraft`; `env SDL_VIDEODRIVER=dummy
TEST_JOBS=4 TEST_BUDGET=60 make -o starcraft-maps test-starcraft` (31 passed,
0 failed).

`tests/starcraft/test_construction.c` covers Terran SCV attachment, damage,
pause on builder loss or movement, contextual and explicit resume, queued Move
before foundation creation for Terran and Protoss, right-click ground/mineral
replacement, empty-cell Harvest preserving a pending placement, accepted
repair replacing a pending placement, pending-order Stop/Move/cancel, mixed
reachable and isolated SCV Harvest selection, empty-cell Harvest preserving
Shift orders, direct Harvest reaching the mining phase and retaining a queued
Move, direct Harvest detaching a Terran SCV from a paused foundation, queued
Move surviving a failed site revalidation, refinery gas handoff after
completion, site death cleanup, Terran refund,
supply exclusion and invalidated placement without charge. It also
covers Protoss Probe release, partial shields and cancellation, plus Zerg
Drone morph/cancel with damaged-worker HP restoration. `tests/starcraft/test_save.c`
verifies construction production, builder references, progress fields and
construction HP survive save/load and contribute to the consistency hash.
`tests/starcraft/test_orders.c` checks that repair orders reject unfinished
mechanical foundations and Stasis targets and stop if a target enters Stasis.

## Zerg final construction phase

The units.dat construction-image column starts at byte 1332.
[The order dispatch and script offsets](SC_EXE_FINDINGS.md#zerg-construction-image-transitions)
show when to start Init, SpecialState1, SpecialState2 and AlmostBuilt.
The order checks each threshold before decrementing the timer and starts
the new loop on the next update. In the engine the timer then reads two
below the threshold. No extra per-site counter is needed.

The [construction test](../tests/starcraft/test_construction_frames.c)
builds an Extractor on a geyser and a Spawning Pool from a Drone. The first
loop changes at 448 → 447 remaining frames for the Extractor and 898 → 897
for the Pool. The second starts at 297 and 597 respectively. Damage leaves
these boundaries intact. After reaching zero, the Extractor starts
AlmostBuilt on the second update and returns to the regular body on the
eighth. Cancellation restores the Drone art and full HP.
[Save replay](../tests/starcraft/test_iscript.c) crosses the Pool's first
transition from 898 frames and compares the consistency hash.

Units sharing an image reuse its sequences. Identical adjacent animation
offsets also share a sequence. On the installed data the additional
loops raise the state count from 4,135 to 4,235 with 67 effect sprites
in both builds. Save layout 38 rejects earlier saves because construction
stage and geyser visibility state affect rendered output. Native retail frame
comparison, including any Windows-specific differences, remains unverified.

## Zerg construction underlay

**Confirmed in the installed native data.** Construction images 103, 104 and
105 each begin Init with `imgul 106 0 0`, then show frame 1 and wait two
frames. Their script entries are 63, 62 and 61; the Init byte offsets are
21928, 21702 and 21568. Image 106 names `zerg/ZBShad.grp`, uses draw function
10, and has script 275. Its Init is `wait 1; followmaingraphic; goto Init`.
The ZBShad and ZBuild GRPs both have 31 frames and a 160 by 192 canvas, so the
underlay follows the construction body's frame directly. The authored IMGUL
offset is zero in both axes.

Draw function 10 is the native shadow modifier: the installed tileset's row 18
of `dark.pcx` supplies the destination-index colormap (also used by ordinary
unit shadows). The existing shadow loader already walks Init for extra image
sprites as well as unit bodies. It finds IMGUL 106 on construction images
103–105, caches the ZBShad sheet as `sc-shadow-106`, and binds that sheet to
each extra construction sprite. The shadow pass selects the binding with the
current state's sprite ID and uses the body's current frame. Completion
returns to the building body state and cancellation restores the Drone, so
the construction sprite (and its underlay) is no longer drawn. No per-site or
saved animation state is needed: IScript's `followmaingraphic` selects the
same frame as the parent image.

`tests/starcraft/test_construction_frames.c` checks the loaded 31-frame,
160-by-192 shared shadow sheet, then compares `sc_draw_shadow` pixel-for-pixel
with an independent `V_DrawSilhouetteColormap` draw of the active frame using
the installed tileset row 18. It confirms the Pool's construction sprite
stays in the 103–105 range through all three phases, the Extractor uses
image 102, and the Pool leaves its construction sprite on cancellation and
completion. For Extractor construction it checks the script 202 geyser frame
and shadow pixel-for-pixel on platform ERA 1, plus visibility at 448 and
invisibility at 447, save/reload, cancellation, death and completion. Live
retail frame comparison remains unverified.

## Native campaign construction scenarios

`tests/starcraft/test_construction_scenarios.c` runs the loaded Terran tutorial,
Protoss02 and Zerg01 CHKs. It keeps their CHK actors, terrain, and initial
balances, advances one complete `G_SimulationTick` so original trigger resource
actions take effect, then issues `TC_CONSTRUCT` through `G_RunTiccmd` to the
loaded human player’s worker. No stock or production fields are overridden.
Construction uses loaded `scripts/iscript.bin` handover values. The Supply
Depot needs no IScript handover, the Pylon uses 70 frames, and the Creep Colony
uses 7 frames.

| Installed scenario | Human player and worker | Product at cell | Minerals before first tick → after trigger tick → after build | Supply provided delta | 30 Hz order-to-foundation / foundation-to-ready tics |
| --- | --- | --- | --- | ---: | ---: |
| `campaign/terran/tutorial` | P2, SCV id 16 | Supply Depot at (52, 5) | 150 → 150 → 50 after 100 spent | +16 | 6 / 750 |
| `campaign/protoss/protoss02` | P8, Probe id 25 | Pylon at (14, 15) | 0 → 170 → 70 after 100 spent | +16 | 5 / 651 |
| `campaign/zerg/zerg01` | P4, Drone id 79 | Creep Colony at (7, 55) | 200 → 200 → 125 after 75 spent | +0 | 6 / 385 |

The mid-build checkpoint is taken after 48 simulation tics beyond foundation.
Remaining production time, HP, and the native construction frame counter
(24 Hz) are Terran 23,334 ms / 80 HP / 560 frames, Protoss 17,125 ms / 54 HP /
411 frames, and Zerg 10,875 ms / 87 HP / 261 frames. The test saves there,
completes the site, reloads and checks the mid-build consistency hash
immediately, then replays the same number of tics and checks the completed
hash. `P_InitThinkers` resets `leveltime` for each scenario, so the recorded
elapsed values are per-map simulation tics, not 24 Hz construction frames.

The real first tick starts the Protoss `Pro2` AI script. Its loader reports
skipped unsupported commands. The human construction, trigger grant, handover,
supply delta, and replay checks pass.

## Native SCV sprite extents

`sc_scv_sprite_size` returns the width and height from each SCV-buildable
building's native GRP header. `tools/sc_catalog` follows the units.dat graphics
index through flingy.dat, sprites.dat, images.dat, and images.tbl, then reads
the six-byte GRP header. It selects ordinary Terran buildings with the
build-availability bit and without units.dat's add-on flag. This yields the 12
SCV-made building products in `p_prod.c::recipes`. The six add-ons are built by
their parent buildings, and campaign-only Norad II and Ion Cannon are excluded.
The table spans type IDs 107–126 with unused and non-SCV IDs left empty.
Refinery uses the Refinery GRP extent after the geyser morph replaces the
original sprite type.

The recorded dimensions are Command Center 128×160, Supply Depot 96×128,
Refinery 192×192, Barracks 192×160, Academy 96×128, Factory 128×160, Starport
128×160, Science Facility 128×96, Engineering Bay 192×160, Armory 160×128,
Missile Turret 128×128, and Bunker 96×128. Each matches the dimensions the
native asset decoder reads into `spritesheet_t.frame_size` in
`w_assets.c::sc_decode_grp`. OpenBW's
`create_sprite` likewise takes its sprite extent from the main image GRP and
caps each axis at 255 (`bwgame.h:15306–15330`). Its construction approach
order uses that sprite extent (`bwgame.h:4686–4710`).

For Refinery, the native geyser GRP is `unit/neutral/geyser.grp` at 128×64.
The refinery GRP is `unit/terran/refinery.grp` at 192×192. OpenBW's
`build_refinery` (`bwgame.h:3034–3045`) morphs the geyser using `morph_unit`.
`reinitialize_unit_type` destroys the old sprite and initializes a new one
from the target unit type (`bwgame.h:2926–2954`). The new main image therefore
sets the sprite extent to the Refinery's 192×192, after which OpenBW adds
`IMAGEID_Vespene_Geyser2` as a separate image below it. The generator's type
111 lookup correctly records 192×192.

Reproduce the table by compiling `tools/sc_catalog/main.c` with the repository's
C11 flags, then running `sc_catalog data/STARCRAFT/native scv-sizes`. The
output is committed in `games/starcraft/scv_sprite_sizes.inc`. Runtime lookup
performs no file access and does not require the renderer.
