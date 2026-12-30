# Z ambient callers and reachability

This audit uses the installed map data, static addresses in the
[recorded DOS image](Z_FIRE_DISPLAY.md) and the open-source Zod checkout
at `5ccb43ab`. The new scene measurements come from open-rts. No original
game or emulator ran during this audit.

## House residents

The level loader visits 150 ten-byte records per `OBJECTnn.DAT`, skipping
X words of `0xffff`. The raw type is byte 4. The engine adds one for the
object enum. Mixing the two numbering schemes changes the counts.
Startup at `0x13846` calls `0x87410`, which uses the world row at
`0x14c1dd` and creates residents through `0x8757d` and `0x875c7`.

Loading each installed `LEVELnn/LEVELnn.MAP` with the default engine seed
and counting `Z_HouseOrigin` matches and live `MT_INHABITANT` thinkers gives
the following level, house and resident counts. Each entry is
**level = houses / residents**. The actor table caps at 100.

| World | Raw / enum | Four choices | Installed levels |
| --- | --- | --- | --- |
| Desert | 11 / 12 | 2, 3, 11, 2 | 01=15/61, 02=7/30, 03=10/40, 04=14/56, 26=9/36, 33=17/68, 40=16/74 |
| Arctic | 19 / 20 | 15, 16, 42, 15 | 09=10/40, 10=10/40, 11=16/64, 12=18/73, 22=19/78, 24=18/72, 28=8/32 |
| City | 18 / 19 | 32, 32, 33, 41 | 17=13/52, 18=27/100, 19=18/73, 20=25/100, 21=16/65, 31=16/64, 32=12/49, 39=16/64 |
| Volcano | 17 / 18 | 8, 9, 10, 37 | 05=8/33, 06=16/66, 07=12/49, 08=15/60, 27=14/56, 35=18/72, 38=17/68 |
| Jungle | 12 / 13 | 18, 19, 20, 52 | 13=16/64, 14=12/50, 15=10/41, 16=18/74, 23=28/100, 29=21/85, 37=20/82 |

All 36 maps have houses and water. Levels 25, 30, 34 and 36 were absent.
Residents 41 and 42 have zero hit category. A Gophers Gaff opening
(descriptor 6) creates a Gopher (5). The [Gopher test](../tests/z/test_ambient.c)
starts with seed `0x1234` and a Gaff at (771,773). After 32 waiting
steps and ten opening steps the Gopher emerges at (768,768). With a
tank at (840,768) it turns home on walking step 48 and arrives on 66.
The fixture never sets its return flag. No ordinary caller
was established for 17 or 34.

## Water events

The startup scan at `0x87354` records terrain 9, 39 and 42 in descending
map order, capped at 16,383 entries. The engine stores one bit per cell
and a count per row. The installed maps range from 26 entries on LEVEL07
to 2,422 on LEVEL40. The regular pass calls `0x87756` at `0x151b7` after
resident updates and before bullets. With events enabled and N entries,
`0x70e0e` draws 1 through 100 inclusive. Only 1 through 10 continue.
Draws on 0 through 2N repeat until the result is below N. An existing
ambient record within 32 pixels inclusive rejects the location before
the world-specific draws.

An exhaustive check of the 65,536 engine seeds found 6,560 admissions.
The next draw never exceeded 16,382. Even at N = 1 the rejection threshold
is 21,846, the minimum over all allowed N. Thus no retry occurred. The
third draw masked by 3 gave 0 in 2,464 cases and 2 in 4,096. Both reach
Desert descriptor 38. The branches for 1 and 3 are visible in the static
code, with no example in this seeded stream.

Desert takes one extra draw and Volcano takes none. Arctic, City and
Jungle first draw a direction, then test mask 8, 8 or 2 respectively.
A clear bit selects the hittable family. The cardinal check at `0x88835`
accepts 9 or 39 immediately. Type 42 falls through in E, W, N, S order.
The other branches produce scenery. They include the separate Volcano
effect allocator at `0x2b717` and directional records 21–24 and 27–30.

| Map | Surface routine | Initial → active descriptor | Base sprite | Hit category |
| --- | --- | --- | --- | --- |
| LEVEL09 | `0x87ab5` | 36 → 35 | `0x10c3` | 6 |
| LEVEL17 | `0x8825f` | 44 → 43 | `0x10cc` | 6 |
| LEVEL13 | `0x88037` | 46 → 46 | `0x1855` | 1 |

The first two surface markers have exclusion class 6. The active animals
have class 0, distinct from their hit category. The Jungle animal can be
hit in its first pose. On all three maps [seed 1](../tests/z/test_ambient_water.c)
creates the initial pair. Two updates replace the surface record with a
new pose in the first free slot. The constructor stores X at `0x87602`
and the random heading at `0x87626`. The latter selects the sprite at
`0x876c7`. Twenty steps later a draw turns the actor by one octant.
The next turn comes after another 20 steps. On step 62 the actor
submerges. Arctic and City spawn a delayed swimmer after the final wake
at `0x87d1c` and `0x884c6`. The isolated Arctic check keeps (160,160)
through poses 0, 7 and 6, ending at seed 128. Save replay restores the same hashes.
Bullet and area hits use the normal [burst path](Z_AMBIENT_BURSTS.md).

The [scenery fixture](../tests/z/test_ambient_scenery.c) checks the
other branches sharing the 100 slots. Desert emits a moving pair and
two completion effects. Arctic and City swimmers create a second wake
on their fourth frame. Jungle creates two records which split into
45 and 47, repeat their four-frame sequences five times and end as 48.
These records affect subsequent placement even with hit category zero.

There are also direct calls to `0x88037` at `0x17f2c` and `0x87ab5` at
`0x6245b`. Their frequency, the separate Volcano visual effect and
long-run occupancy still need representative comparisons in #103.
The open-source reference in [Zod](../REFERENCES.md) manages hut occupants
in `src/ohut.cpp` and return movement in `src/ahutanimal.cpp`. Its client
visuals do not establish native descriptor timing or blast behavior.
