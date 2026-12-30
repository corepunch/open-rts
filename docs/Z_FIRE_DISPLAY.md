# Z fire display and simulation boundary

The addresses and archived cursor probes for issue #100 are recorded
in [Z_FIRE_LIMITS.md](Z_FIRE_LIMITS.md).

## Native evidence

The recorded DOS `ZED.EXE` is SHA-256
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Frame start at `0x14193` resets the two display-list cursors. The first list
admits 400 entries of 8 bytes and the second 300 entries of 16 bytes. The
boundary probes seeded cursor values directly. A naturally saturated
screen remains unobserved. Those capacities belong to display lists.

The `0x4a677` effect update pass checks the shared sticky byte and both cursor
limits. A rejected record skips the rest of that update, including special
frame and duration/expiry helpers. This pass contains the persistent effects,
including fire effects. Full display lists can therefore suppress
simulation updates for those records. The probe did not measure which skipped
helpers can cause gameplay damage.

The `0x5a79d` cosmetic-flame path is separate. It visits 20 records, culls
against viewport bounds, then checks the sticky byte and the same output list
limits. When output is full, it jumps to `0x5a835`, where its cosmetic frame
advances and expiry is checked. This path suppresses cosmetic flame output
while preserving the cosmetic animation lifetime. It does not establish the
behavior of persistent gameplay fire in the `0x4a677` pass.

The sticky byte at `0x1d3cb0` is zero in the installed file image. Byte
`0x1d3cb1` begins the ASCII string `a_init.xmi`. Static analysis of the
matching executable found 22 compare-zero/set-one pairs for `0x1d3cb0`. No
explicit zero store appears in those references. Frame start `0x14193` resets
the two cursor starts but not this byte. The live chronology probe in
[Z_FIRE_LIMITS.md](Z_FIRE_LIMITS.md) seeded the byte to one before frame start,
then observed it still set at the next effect update. This supports a
process-local sticky state after the first capacity failure, with no observed
per-frame reset. It does not establish reset at other lifecycle boundaries or
whether overflow-induced effect updates diverge across native network peers.
The probe involved a single DOS4GW process.

The pinned open-source Zod reference is
`5ccb43ab76ee08c9f624906fb465dc3ba76a7a35`. Its `EFlame::Process` and
`EPyroFire::Process` advance visual effects from `ztime`. `DoRender` draws
them, and `EFlame::DoRender` selects a new image with `rand()`. This describes
Zod's remake behavior. It does not establish native ZED reset or multiplayer
behavior.

## Open RTS behavior and regression

Open RTS uses `MT_GROUND_FIRE` for persistent gameplay fire. `Z_RunProjectiles`
and `Z_AdvanceGroundFire` advance its frame, damage and lifetime from native
steps. `R_DrawThings` reads that state and applies viewport clipping. Open RTS
does not build the native 400/300 lists or use their capacities in simulation.

[`test_fire_display.c`](../tests/z/test_fire_display.c) retains a single-player
expiry check and compares two independent headless worlds in `netgame` mode.
Both load the default Z map and create the same fire and 400 shell actors at
the same positions. One world draws visible entries around the native list
boundaries. Its 401st and final entry is the fire. The other draws the same
401-entry list with the camera offscreen. Each world advances through native
steps 1 to 10 with `Z_AdvanceGroundFire`. The test compares `G_Consistency()`
after every step.

The pixel check renders the 400-shell baseline with no fire at its test area,
then renders the ordinary fire alone at a separate location, and finally
renders the fire as entry 401 after the 400 shells. The final 16×16 fire region
matches the ordinary-fire pixels (hash `3664853a`) and differs from the no-fire baseline. The
draw-count cases are 299, 300, 301, 399, 400 and 401 actual render-list entries.
This is a deterministic two-world lockstep comparison in Open RTS `netgame`
mode. It does not create a network session or prove native peer behavior.

## Reproduction

The following commands inspect the installed executable as data.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 24 @ 0x14193; pd 40 @ 0x5a79d; q' data/Z/ZED.EXE
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'aaa; axt @ 0x1d3cb0; q' data/Z/ZED.EXE
r2 -q -c 'px 16 @ 0x1d3cb0; q' data/Z/ZED.EXE
```

Run the headless regression from the repository root.

```sh
make -s -j2 build/bin/tests/z/test_fire_display
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/z/test_fire_display
```
