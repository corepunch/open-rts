# Z native effect phases

[Native executable findings](Z_EXE_FINDINGS.md) record the 70 Hz phase order.
The dispatcher collects temporary references indexed by native slots.
The actor holds its slot and the level clock determines the number of native
steps due on each engine tic. No derived slot view is serialized.

Each native step runs the stationary Fire Truck action, ground fires,
inhabitants, inhabitant bursts, bullets and then the flight slots. A paired
spray can add shots before the flight phase of that step. A bullet owns its
Bresenham travel and ordered hit checks. A flight owns its travel, terrain or
range test, and landing. The impact state owns the blast and its hit state
owns subsequent effects. The flight releases its slot after the landing
callback. The dispatcher enters newly landed ground fires into the object
slot view for the following step. Their actor clocks advance the animation
and damage pulse on the eligible alternating substep and enter the null
state at expiry.

Bridge segment pictures use the loaded script and the segment actor's
delayed native frame. A segment that crosses the final loaded picture enters
a zero-tic completion state. Its action consumes one pending segment on the
bridge, and the final one restores the bridge and removes its broken-deck
sprites. The segment chains to the null state. Building debris owns its
projection, sample recording and effect lifetime. Each rebuilding actor
counts down the recorded sample length and enters its own completion state,
which restores the building if the target is still present. Neither
completion state is a persistent save position.

The rebuilding phase retains three ordered passes per substep for building
stock, rebuild effects and debris. The stock scan depends on the preceding
owner and on shared effect allocation. Bridge timer dispatch still checks
AI and crane reservations. Boarding and crate pickup keep the shared
candidate pass. Alerts, detours and knockdown stay in their prior phases
because earlier target reservations, releases and collision results can affect
later actors in those passes.

The [projectile fixture](../tests/z/test_projectile_slots.c) checks ascending
slot dispatch, vacancy reuse, flight saves and duplicate-slot rejection.
[Ambient burst checkpoints](Z_AMBIENT_BURSTS.md) and their
[test fixture](../tests/z/test_ambient_burst.c) cover the LEVEL01 trajectory
and landing at (717, 778) on step 66, and child processing relative to a
reused slot. The [commander fixture](../tests/z/test_commander.c) compares the
completed bridge consistency hash across an uninterrupted run and a restored
in-progress rebuild, including timer reset and shared capacity.

A before/after probe against the unchanged Z sources in `82aa36be` produced
byte-identical records for 104 native updates, including 30 on LEVEL01 and 74
on LEVEL20. The probe logged phase boundaries, occupied slots, actor IDs,
positions, state frames, targets, HP, and combat and rebuild seeds. It used
the projectile-slot fixture and a 32-tic LEVEL20 flight probe.

The projectile-slot fixture also saves a fire immediately before its final
damage pulse and after expiry. It compares live and resumed consistency
hashes and checks that the slot can be reused after the resumed pulse and
after reloading the spent fire. The flight movement functions release the
slot themselves on impact or removal. The dispatcher drops the corresponding
borrowed pointer after the actor returns.
