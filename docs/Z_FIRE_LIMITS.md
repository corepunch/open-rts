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

**Separate ground-fire renderer.** `0x5a771` loops over 20 records and calls
`0x5a79d`. That function culls against viewport bounds, then applies the same
sticky flag and list limits at `0x5a7d5`. On a full list it jumps to
`0x5a835`, where the record frame still advances and expires normally. This
gate suppresses ground-fire list output while preserving that record's
animation/expiry work.

**Sticky reset and network behavior remain partly unknown.** Static xrefs to
`0x1d3cb0` in the supplied disassemblies show comparisons and writes of 1,
with no direct zero store found. Frame start `0x14193` resets the cursors but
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
`0x59da0`.

| Flight slot | EBP | Read address | Following-table byte | Ordinary initialized range established |
| ---: | ---: | ---: | --- | --- |
| 48 | `36d020` | `36d087` | record 1 `+5` countdown | 0–2 while active |
| 49 | `36d04c` | `36d0b3` | record 5 `+9` | no writer identified |

The first following-table byte is initialized to 1 at `0x59d36`, decremented
at `0x59e73`, and reset to 2 at `0x59e78`. Its active runtime values therefore
do not reach bit `0x80`. The `+9` byte for slot 49 is not written by the
observed initializer/update path. Whether its backing memory is always zero
or can retain stale data is unknown. For slots 0–47, `+0x0f` is the high byte
of the initial segment-count word written by `0x5a30d`. The possible natural
range of that word over all maps, speeds, and projectiles has not been
established. A high bit means an initialized word of at least `0x8000`, but
the debugger substitutions below do not show that normal play creates one.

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

### Reproduction

Use the authorized headless DOSBox-X LEVEL20 setup in
[`Z_EXE_FINDINGS.md`](Z_EXE_FINDINGS.md#level20-debugger-comparison-of-command-5-and-apc-gates)
through stop `160:2aa1e4`. The stable response probe starts at live EIP
`26891c` with `EBP` set to the chosen flight slot and `EDI=361aa8`, then uses
breakpoints `160:2688d1` and `160:268a0d`. Use a fresh candidate/seed for each
row and seed only the stated alias byte.

For capacity boundaries, stop at `160:2aa1e4`, clear breakpoints, set
`BP 160:2596b6` and `BP 160:2596c2`, clear live flag `3c3cb0`, write the test
cursor to `2f401c`, set `EDI` to the first cursor, and set `EIP=259695`.
`RUN` stops at `2596b6` for a failed capacity test and at `2596c2` when both
checks pass. Do not continue from this isolated gate. Its caller registers
and return address are not the real effect-pass context.
