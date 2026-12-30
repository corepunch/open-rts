# Z ambient bursts and landing effects

## Hit and motion

A qualifying bullet hits the first eligible record within 16 pixels on each
axis. A blast uses 24 pixels and moves its scan center to each match. Each
victim immediately frees its ambient slot. The [caller notes](Z_AMBIENT_CALLERS.md)
identify the house, Gopher and water actors that enter this scan.

The first free particle slot is reserved before any launch draws. Velocity,
rise and rotation then come from the combat stream. A burst starts hidden,
projects its old position, advances velocity and height, and lands when the
height becomes positive. The unshifted projection is the hit anchor. The
renderer uses the native `SPRITES.RSC` dimensions for the centered actor.

The [archived LEVEL01 observation](Z_EXE_FINDINGS.md#ambient-burst-landing-and-chained-damage)
and [engine test](../tests/z/test_ambient_burst.c) start at (768,768)
with seed `0x1234`. Launch gives origin (608,676), velocity (−6,2), rise −6,
rotation 15, lifetime 400 and seed `0xfa2f`.

| Update | Projected top left | Event |
| ---: | --- | --- |
| 1 | (768,776) | First visible frame |
| 5 | (756,767) | Position (−30,10), height −30 |
| 20 | (722,739) | Position (−90,15), height −90 |
| 45 | (712,736) | Position (−105,15), height −90 |
| 65 | (716,776) | Position (−105,15), height 0 |
| 66 | (717,778) | Landing callback |

At `0x6da21` the scale is 16 plus the low byte of negated pre-step height
shifted right three bits. It reaches 19 on step five. The rotation at
`0x6da5f` is the completed step count times the signed rotation modulo 256.
The pivot at `0x47251` adds half the width to both coordinates. The indexed
[effect renderer](../games/z/r_laser.c) shares the laser rasterizer.
A headless pixel test varies angle and scale separately and checks the same
image after reload. Native particle pixels have no new live capture.

## Landing order and slots

The pass updates inhabitants and water events, then particles, bullets and
flights. The 2,000 slots are shared with building debris, chips, grains,
splashes and foam. A child in a later slot advances in the same pass.
Reusing an earlier or current slot defers its first update. With slots
1 and 3 occupied a burst takes 2. A full table leaves seed `0x1234`
unchanged on attempted launch. A failed allocation still consumes the
victim. Actor state and slots are saved and hashed. Layout 40 rejects
older saves, duplicate live slots and invalid trajectories or sprites.
The [model event test](../tests/z/test_ambient_burst.c) lands a burst
on a five-health Grunt while a chip expires. Only the Grunt produces a
casualty event. The Z effect predicate keeps transient records out of the
shared unit-death queue.

1. `0x6c327` passes the projected point to `0x86963` and the strength-10
   blast. The object probes use X offsets 4 and 20 at Y offsets 16 and
   32. The BUILD probe is at (+16,+16). A shell has a different anchor.
2. `0x84969` starts the soil spray. Terrain comes from (+12,+32).
   The first search checks center, west, east, north and south for cliffs
   or bridge terrain. The second swaps east and west, stopping on 0 or 7.
   A cliff face resolves to its owner above. The ambient scan starts at
   (−10,−5). The independent unit box ends at (+54,+41), inclusive.
   Carried robots (native action `0x12`) are stored crew and cannot take
   a second direct hit. The [interaction fixture](../tests/z/test_ambient.c)
   covers the object, building, passenger and unit boundaries.
3. `0x6c334..0x6c443` samples the original projection. Water types 9,
   38, 39, 40 and 42 release the parent before a strength-zero secondary
   effect. Its displaced terrain probe must also qualify for splashes.
   Dry land keeps the parent until after a count draw of 4 plus the
   low two bits. That draw occurs even with a full table.

## Fragments

All peers use the same detail profile 3, independent of the camera.
Profiles 1–3 give 12 grains at `0x6d14c`. Profile 0 would draw a different
count and change the combat stream. Each admitted fragment takes four draws.

| Kind | Origin relative to the projected point | Motion and display |
| --- | --- | --- |
| Soil | (−144,−76) | Lifetime 47–62, two-step damping and bounce at positive height. Three terrain palette indices fill a 2×2 square at `0x81b12`. |
| Chip | (−154,−80) | Lifetime 200, first damping at step 2 then every 3. Height selects one of five four-frame rows from `0xfa`. A blocked bullet uses one chip at (−160,−92). |
| Splash and foam | (−148,−68) | Two sets of eight from world-row words 6 and 9 at `0x143146`. Desert adds eight foam sprites from `0xdd1`. |
| Drop | (−160,−92) | A landing splash emits 12 grains with palette 9 and no bounce. |

The [fragment fixture](../tests/z/test_impact_fragments.c) follows the
same LEVEL01 trajectory with controlled terrain. Dry type 8 gives 12 soil
and four chips, seed `0x9a07`. Type 9 gives 12 soil, 16 splashes and eight
foam, seed `0x0521`. Water with a dry displaced probe gives just 12 soil,
seed `0x9a53`. The first splash reuses slot 1 at tick zero while slots
14 and 29 already have their first frame. The isolated splash emits drops
on update 18 at origin (645,762). The five world sprite pairs in map order
01, 09, 17, 05 and 13 are `799/799`, `bf7/bff`, `bb5/bad`, `a83/a93` and
`c32/c3a` in hexadecimal.

The fragment counts above are engine results checked against static
instructions. Native pressure from other particle classes and the separate
50-entry explosion allocator at `0x8414c` still need comparison in #103.
