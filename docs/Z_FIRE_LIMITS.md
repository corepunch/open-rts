# Z fire display limits and flight response

This report records the #100 retail probes for the DOS `ZED.EXE` described in
[`Z_EXE_FINDINGS.md`](Z_EXE_FINDINGS.md). The executable SHA-256 is
`3635cb6960637eecd2298a84e8d6bdc4fe571ce88c716d3235151b7964184676`.
Static addresses below are executable offsets. The live LEVEL20 session used
CS `0160` with code relocation `+0x20f000` and DS `0168` with data relocation
`+0x1f0000`.

## Display-list capacity gates

**Confirmed from instructions and live boundary probes.** Frame start at
`0x14193` writes the display-list cursors to static values `0x104978` and
`0x1055fa`. The first list advances by 8 bytes per entry. The second advances
by 16. The live effect pass at `0x14e66` calls `0x4a642`, which walks 200
records and calls `0x4a677` for each active entry.

At `0x4a695`, the effect updater checks sticky byte `0x1d3cb0`, then checks
`EDI >= 0x1055f8`, then loads the second cursor (`[0x10401c]`) and checks it
against `0x1068ba`. Adding the DS relocation gives these live addresses and
limits.

| Check | Live cursor | First failing value | Last admitted entry start | Capacity |
| --- | ---: | ---: | ---: | ---: |
| first list | `2f4010` | `2f55f8` | `2f55f0` | 400 × 8 bytes |
| second list | `2f401c` | `2f68ba` | `2f68aa` | 300 × 16 bytes |

The first list span is `0x1055f8 - 0x104978 = 0xc80`, or 400 entries. The
second is `0x1068ba - 0x1055fa = 0x12c0`, or 300 entries. The final entry is
admitted while its start cursor is below the limit. The next record sees the
cursor at the limit and fails.

**Live boundary results.** In an isolated gate probe, the active record's
incoming `EDI` and `[0x10401c]` were set directly. The sticky byte was zero.

| Incoming first cursor | Incoming second cursor | Stop | Meaning |
| ---: | ---: | --- | --- |
| `2f55f8` | `2f55fa` | `2596b6` | first list full and sticky set |
| `2f55f0` | `2f68aa` | `2596c2` | both cursors below their limits |
| `2f55f0` | `2f68ba` | `2596b6` | second list full and sticky set |

`2596b6` is the relocated `mov byte [0x1d3cb0],1`. `2596c2` is the first
instruction after the capacity branch. The third probe with `2f68aa` also
reached `2596c2`. These were debugger-seeded cursor values, not a naturally
saturated screen.

**Simulation consequence.** `0x4a677` decrements its record animation timer
before the gate. If the gate fails, control jumps to `0x4a7ec` and skips the
rest of that record. This skips the special frame/update helper `0x4aa53`
(which enters `0x4ab23` and `0x868ef`) and the effect-duration/expiry helper
`0x4ab7b`. The gate is inside the effect update pass. It cannot be reduced to
a draw-list admission check without tracing those skipped effects.
The executable path establishes skipped state updates, but this probe did not
measure which skipped helper actions can cause gameplay damage.

**Separate cosmetic flames.** `0x5a771` loops over 20 records and calls
`0x5a79d`. That function culls against viewport bounds, then applies the same
sticky flag and list limits at `0x5a7d5`. On a full list it jumps to
`0x5a835`, where the frame still advances and expires. Persistent ground
fire uses the first gate. The [display regression](Z_FIRE_DISPLAY.md)
compares visible and culled worlds through expiry, including the 401st draw.

**Sticky reset and network behavior.** The installed image starts with a
zero byte at `0x1d3cb0`, between a word table and the `a_init.xmi` string.
All 44 direct code references are compare-zero/set-one pairs. No explicit
zero store was found. Frame start `0x14193` resets the cursors but
does not directly clear this byte. In a live chronology probe, the byte was
manually seeded to 1 before entering the frame-start path. A dummy active
effect then reached `0x4a695` at the next effect call and took the skip branch.
This is consistent with persistence across the frame start. Other display
builders can set the same byte, so this does not isolate a clear followed by a
re-set from uninterrupted persistence. It also does not establish whether an
ordinary overflow remains sticky across a naturally rendered next frame. The
probe did not establish whether network peers share this state or whether
different viewports can produce a lockstep divergence. The static coupling is
a risk because list occupancy follows viewport culling while the gate controls
effect updates.

## Flame response `+0x67` alias

**Confirmed by controlled live calls.** The flame response routine begins at
`0x59894`. Its threshold branch at `0x5997c` tests bit `0x80` in byte
`[EBP+0x67]`. This changes whether the candidate is accepted for movement
initialization. The flight records are 44 bytes. `0x5a30d` stores a word at
record `+0x0e`. Per-frame progress is reduced at `0x5a51f` from `+0x0c`, so
the initializer's `+0x0e` word remains the relevant field in these probes.

For zero-based flight slots 0 through 47,
`slot_base + 0x67 = slot_base + 2*0x2c + 0x0f`: the read lands on the high
byte of the `+0x0e` word in the record two slots later. For slots 48 and 49,
the read crosses into the following 400-record, 10-byte flame table at
`0x17d078`, allocated by `0x59da0`.

| Flight slot | EBP | Read address | Following-table byte | Ordinary initialized range established |
| ---: | ---: | ---: | --- | --- |
| 48 | `36d020` | `36d087` | record 1 `+5` countdown | 0–2 while active |
| 49 | `36d04c` | `36d0b3` | record 5 `+9` | no writer identified |

The first following-table byte is initialized to 1 at `0x59d36`, decremented
at `0x59e73`, and reset to 2 at `0x59e78`. Its active runtime values therefore
do not reach bit `0x80`. Slot 49 reads `0x17d0b3`, zero in the installed
image and the recorded LEVEL20 snapshot. Reset at `0x59dbf` stores
`0xffffffff` at offsets 0–3 and skips six bytes per row. Creation at
`0x59d29..0x59d55` writes offsets 0–8. Updates at `0x59dd5..0x59e8d`
touch the position, frame and countdown. None writes `+9`. Save and
restore at `0x1bcc4` and `0x1c88e` transfer all `0xfa0` bytes, including
that byte. Ordinary creation and reuse from zero therefore leave its
high bit clear. A modified retail save is outside that result.

For slots 0–47, `+0x0f` is the high byte
of the segment-count word written by `0x5a30d`. That store is reached by the
arc launch path after `0x5a39e` has set the flight's major-axis distance at
`+4`. The count is that distance divided by the first byte of one of five
arc sample tables. Each table starts with 16, so the initialized count is at
most the major-axis distance divided by 16. `0x84660` admits endpoints from
48 pixels before the map origin through 32 pixels past its far edge. The
largest 128-cell map is 2048 pixels wide or high, bounding the major-axis
distance by 2128 and the initialized count by 133 (`0x0085`). Therefore the
high byte is zero for naturally initialized arc records. The flight-slot
clear at `0x592c9` writes only `+0`, so `+0x0e` survives release and later
reuse by another projectile type. After an arc has occupied a slot, its
stale `+0x0e` remains in the same 0..133 range. Initial memory contents before
any arc has used a slot were not measured. For slot 0–47 aliases backed by
an initialized or previously used arc record, a unit with accuracy 64
gets a 20-pixel threshold. Its 16-pixel alternative requires a high alias
byte, which the traced arc initializer cannot produce.

**Controlled movement results.** Each case used the same selected unit at
`361aa8`, unit coordinates `(0x0130,0x0650)`, projectile current coordinates
`(0x011f,0x0650)`, target `(0x0138,0x0660)`, and random seed `0x1234`. The
candidate data was prepared as in the radius probe in
[`Z_EXE_FINDINGS.md`](Z_EXE_FINDINGS.md#flame-radius-and-destination). The
`+0x67` bytes listed here were manually written by the debugger.

| Slot | Manually written byte | Result |
| ---: | ---: | --- |
| 0 (`EBP=36c7e0`) | `36c847 = 00` | reached live `268a0d` and accepted movement |
| 0 (`EBP=36c7e0`) | `36c847 = 80` | returned to `2688d1` and skipped candidate |
| 48 (`EBP=36d020`) | `36d087 = 00` | reached `268a0d` and accepted movement |
| 48 (`EBP=36d020`) | `36d087 = 80` | returned to `2688d1` and skipped candidate |
| 49 (`EBP=36d04c`) | `36d0b3 = 00` | reached `268a0d` and accepted movement |
| 49 (`EBP=36d04c`) | `36d0b3 = 80` | returned to `2688d1` and skipped candidate |

These calls confirm the address arithmetic and that the bytes at both edge
aliases affect movement response. They do not show that ordinary slot reuse
produces `0x80` in those bytes. In particular, slots 48 and 49 are the two
cross-table edge cases and should not be modeled as fields in another flight
record.

### In-flight response call and represented state

The flight pass at `0x592df` updates records in ascending slot order. Its
per-record handler first updates the bin from current coordinates, then
dispatches by trajectory byte `+0x15`. In the flame branch at `0x595d5`,
`0x59c2b` advances the major-axis step, updates the shared current-coordinate
globals, checks the terrain height and writes the resulting coordinates back
to the flight record. Only on the carry-clear continuation does the caller
at `0x595e0` call `0x59894`. Thus candidate bin lookup uses the stored aim at
`+0x22/+0x24`, while the squared-distance gate uses the post-step current
position at `+0/+2`. A terrain-blocked step exits before the unit scan.

The candidate lists are the nine lists copied by `0x7911a`, in that table's
order, with up to 32 entries per list. The executable walks the returned
indices in order without ranking them. [Z_IndexUnitBins and Z_NearbyUnits](../games/z/p_knock.c)
share the 128-pixel bins and the 32-entry cap between contact and flame
scans. Within a bin the port uses thinker order as its unit-slot order.

The native response filter excludes a matching team low-two-bit value,
class byte `+0x79 == 2`, unit byte `+0x62` bit `0x40`, team/class byte `+0x31`
bit `0x40`, and action byte `+0x35` values 2, 7 and `0x12`. Class 2 is the
four fixed guns, initialized by `0x63afb..0x63b2f`. Class 1 is mobile
non-robot vehicles, and robot classes include 0, 3, `0x0f` and `0x10`.
Current `Z_UnitType` plus `Z_IsClassOneUnit` and `Z_IsRobot` can therefore
exclude the four guns while keeping the observed vehicle and robot classes.
Action 2 is the native move handler at `0x7a9e4`, so `P_HasMoveOrder` is the
corresponding predicate. The write of action 7 at `0x78dcc` follows the
formation goal tests at `0x78d7d` and dispatches to `0x77e15`. The port
uses the same `Z_FormationLeader` test as the follower tick. Action `0x12`
dispatches to an immediate return at `0x57d1c`. Its setter at `0x63746`
follows the body link at `+0x50`. The entry path at `0x58302..0x58332`
finds that linked robot and copies the body position before entry. The
port stores passengers inside the carrier, outside both candidate scans.
The native knockdown actions 0x17 and 0x2e already map to the per-unit
`KNOCK` and `RISE` states in `Z_Knocked`, but those are not this filter's
excluded values.

Candidate byte `+2` is accuracy, not the physical collision radius. Robot
construction at `0x5109c..0x510d1` clears the selected unit record and copies
accuracy from the ROBOTS.DAT record's `+0x1d` into unit `+2`. Damage scales
that byte at `0x86df0..0x86df7`, and repair-bay entry can restore it from
body accuracy. Open RTS uses `Z_UnitAccuracy` for robot records and
`z.body_accuracy` for tracked vehicle bodies. The scan's derived distance
threshold is still a radius in pixels, but it is a function of this accuracy
byte and the aliased flight byte.

The native byte `+0x89` is consumed by the unit movement-speed calculation
at `0x79882`, where it is added to the terrain/body level before the result
is clamped to 0..12 and passed to the movement pattern at `0x7bf10`. The
response helper `0x7ba32` sets it to 2 before `0x7ba9a` starts movement.
Other helpers set it to 4, conditionally clear it, or use other values for
object and flag interactions. The conditional clear at `0x7ba3a` tests
`+0x98` bit `0x10`. Normal path takeover at `0x7bd50`, formation
movement at `0x78dab` and attack setup at `0x7c8d5` can clear the term.
Open RTS applies two extra levels during the response move. The existing
object-detour bonus takes precedence. Special-mode lifetimes outside these
paths have no new timer in the port.

The response latch at unit `+0x62` bit `0x40` is checked before the distance
work and set before movement begins. Searching the relocated code for
`and byte [register + 0x62], 0xbf` finds eleven direct clears, including
arrival at `0x7ae6e`, stop at `0x7b2ae`, reroute at `0x58027` and
boarding at `0x57cbc`. The others are at `0x4addd`, `0x766fb`, `0x76766`,
`0x7680d`, `0x7699f`, `0x7b3bd` and `0x7b493`. Ordinary damage
at `0x86cda` clears a different bit, `0x04`. The port releases the
response on arrival, a replacement order, a stopped path or a team change.

The [LEVEL20 fixture](Z_FLAME_RESPONSE.md) runs the scan after the terrain
check and before final impact, including on the last clear step. The candidate
threshold is inclusive because `0x59999..0x5999b` skips only when the
threshold square is less than squared distance. With the alias high bit
clear it computes `((accuracy >> 2) + accuracy) >> 2`, saturating the
intermediate at 127. With the bit set it computes `accuracy >> 2`.

### Reproduction

The archived comparison used the LEVEL20 setup in
[`Z_EXE_FINDINGS.md`](Z_EXE_FINDINGS.md#level20-debugger-comparison-of-command-5-and-apc-gates)
through stop `160:2aa1e4`. The response probe started at live EIP
`26891c` with `EBP` set to the chosen flight slot and `EDI=361aa8`, then used
breakpoints `160:2688d1` and `160:268a0d`. Each row started with a fresh
candidate and seed, changing only the stated alias byte. The current
[headless checks](Z_FLAME_RESPONSE.md) run in open-rts.

For capacity boundaries, stop at `160:2aa1e4`, clear breakpoints, set
`BP 160:2596b6` and `BP 160:2596c2`, clear live flag `3c3cb0`, write the test
cursor to `2f401c`, set `EDI` to the first cursor, and set `EIP=259695`.
`RUN` stops at `2596b6` for a failed capacity test and at `2596c2` when both
checks pass. Do not continue from this isolated gate. Its caller registers
and return address are not the real effect-pass context.
