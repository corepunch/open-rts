# Dune 2000 executable and data findings

These findings use the installed `DUNE2000.DAT` with SHA-256
`2f679f9c77333e297a3f2c09468dc67daa412ab645a449e1eec3a0ae4875d330`.
Addresses below are PE virtual addresses. The OpenD2K and D2kEditor
comparisons use the revisions in [REFERENCES.md](../REFERENCES.md#dune-2000).

## Map, mission, and terrain attributes

- **Confirmed in data and code.** MAP records are little-endian. The first
  two words give the width and height, followed by row-major pairs of
  `u16 tile, u16 special`. The tileset and attribute names are two
  NUL-terminated 200-byte MIS fields at offsets 66968 and 67168. The eight
  starting credit values at offset 8 are read as signed 32-bit cash by
  OpenD2K's `World::initSides`. The local `_prac.mis` selects
  `Bloxbgbs` / `tileatr3`. `_a1v1.mis` selects `BLOXTREE` /
  `TILEATR1` and sets side 0's initial credits to 2300. The fallback
  order follows OpenD2K's `src/platform/game_data.cpp` for installations
  with or without the community `_SPAWN.MIS`.
- **Confirmed.** `TILEATR*.BIN` contains 800 little-endian 32-bit flags
  followed by 800 32-bit tooltip entries. The native setup at
  `0x4697fe–0x469815` reads each cell's tile and loads its flag word from
  `0x786ff8 + 4*tile`. Walk and drive permissions are bits `0x4000`
  and `0x2000`, respectively. The engine's shared blocked overlay marks
  a cell when both permissions are clear. Unit-specific movement and tooltip
  behavior remain unimplemented.
- **Confirmed in data.** The installed terrain R8 archives have 800 1053-byte
  frames. Each starts with a 29-byte header with 32-bit width and height
  at offsets 1 and 5, and bit depth at offset 25. The 1024 bytes that follow
  are indices into `Data/Bin/PALETTE.BIN`. The loader uses the native 8-bit
  assets with the engine's indexed renderer. OpenD2K also supports RGB555
  R16 terrain. Community high bits in the MAP tile word are masked for
  lookup, following OpenD2K. The extended concrete and spice encoding
  remains unimplemented.

## Map specials and spice appearance

- **Confirmed.** `Setup_SpawnMapObjects` at `0x469790` dispatches the MAP
  special word. Specials 1 and 2 overwrite the tile and flags with
  `0x319 / 0x216000` and `0x2ed / 0x416000`, respectively
  (`0x469830–0x469865`). Specials 41–45 prepare a bloom and mark its
  underlying cell as thin spice with flags `0x217000`
  (`0x46991f–0x469a82`). The terrain port applies the spice underlay.
  Bloom objects and their lifecycles remain unimplemented.
- **Confirmed.** At `0x469887–0x4698ca` special 23 appends a cell's X/Y to
  the multiplayer start array at `0x6d7ba8`. Open-RTS uses the first
  marker to focus the camera because the scaffold has no skirmish spawn
  assignment.
- **Confirmed.** `UpdateSpiceInRegion` at `0x44ec50` assigns thin spice
  from the 256-word table at `0x4e0c18`. Its mask scans NW, N, NE, W, E,
  SW, S, SE in bit order, including off-map neighbors as spice. The
  committed table was read from the executable. Thick spice indexes the
  byte table at `0x790510 + 8*(y&7) + (x&7)`, then selects a word from
  `0x4e0b10` (300, 301, 320, 321).
- **Disproven for retail.** D2kEditor's fixed thick-spice pattern, also
  used by OpenD2K, is a reference implementation choice. Retail graphics
  setup at `0x4663d6–0x466403` fills all 64 entries with `rand() & 3`.
  The routine at `0x4b1810` advances the 32-bit state with multiplier
  214013 and addend 2531011, then returns bits 16–30. The port starts the
  terrain-only sequence at the executable's CRT initial state of 1 for
  deterministic loads. The RNG state on entry to retail graphics setup
  remains unverified.

## Reproduction

Set `root` to the installation directory containing `DUNE2000.DAT`.

```sh
shasum -a 256 "$root/DUNE2000.DAT"
od -An -tc -j 66968 -N 24 "$root/Data/Maps/_prac.mis"
od -An -tc -j 67168 -N 24 "$root/Data/Maps/_prac.mis"
r2 -q -c 'pD 220 @ 0x4697f1' -c 'pD 105 @ 0x44ee98' \
   -c 'pxh 512 @ 0x4e0c18' -c 'pD 48 @ 0x4663d6' \
   -c 'pD 42 @ 0x4b1810' -c q "$root/DUNE2000.DAT"
```

The headless check loaded all 79 MAP files under the local `Data/Maps` and
`Missions` directories, including duplicates distributed in both locations.
The [data guide](D2K_DATA.md) lists representative checks.

## Scenario objects and actor data

- **Confirmed in data and reference.** `TILEDATA.BIN` contains 1,000
  four-byte rows. An ordinary MAP special indexes the table, and its row
  holds a 16-bit group, an 8-bit side, and an 8-bit kind. Kind 0 is a unit
  and kind 128 is a building. The native setup at `0x469790` queues map
  objects after it copies the terrain flags. The shared-engine path spawns
  the imported placements as mobjs after level loading.
- **Confirmed in data.** The installed templates file is 133140 bytes
  with 30 unit and 62 building rows in use. Unit records are 256 bytes.
  Buildings begin at 15360 with 268-byte records. The group and house mask
  bytes are at 1 and 0 for units, and 136 and 4 for buildings. The first
  row for a group is the fallback, and the last row matching the current
  house mask wins. Cross-check OpenD2K's `computeHouseVersions` and
  `MyVersionOfUnit` / `MyVersionOfBuilding` at `0x46c570` / `0x46c450`.
  The patched MAP format's explicit unit and building placements carry
  template indices directly.
- **Confirmed in data.** The 8 MIS house bytes start at 80, and the
  directed 8×8 diplomacy table starts at 60952. Byte 0 is ally, 1 enemy,
  2 neutral. `_a4v1.mis` has house bytes `00 01 01 03 04 05 06 07`,
  with side 0 allied to side 4. The C engine uses the house for both art
  and faction, and stores the ally bits in its sight and alliance masks.
  The original campaign map stems select the local player slot. Custom
  mission INI side selection and neutral relationship semantics remain
  outside this import.
- **Confirmed in data and reference.** Unit hit points and speed are
  32-bit values at +4 and +8. Buildings store hit points at +0 and 4×4
  occupancy and solid masks at +80 and +84. Weapon selection is a byte
  at +12 in both records. The 28-byte weapon records start at 42160,
  with damage at +4 and range in pixels at +24. The port authors the
  roster in C and converts movement from 16.16 pixels per native
  20 Hz tick to 16.16 cells per second. It applies the primary damage
  and range through the shared attack action. Secondary weapons, armor
  multipliers, terrain speed percentages and special behaviors remain
  outside this implementation.

## Indexed world sprites

- **Confirmed in data.** The local `DATA.R8` archive scans to EOF with
  6555 entries. Empty entries are one byte and still consume a frame
  index. Nonempty entries begin with the 29-byte image header used by
  terrain, with signed x and y anchors at +9 and +13. The archive has
  optional 520-byte palette blocks, which the reader skips for framing.
- **Confirmed in data and reference.** World art starts at frame 206.
  Unit art counts and direction counts are at 44464 and 44824 of
  `Templates.bin`. Unit art advances by phases × directions and
  building art by 2 × directions + 1. The unit direction table starts at
  +60 of its template. Native blits place unit body and barrel on the
  same anchor and start the building base and normal layers at the
  building corner plus its +134 art height. The renderer composes those
  layers into indexed sheets. Imported barrels turn with their hull.
  The native sandworm template has art ID −1 and starts without body art.
- **Confirmed in data and OpenD2K.** Building rows 23–25 and 29–31
  have body/barrel art IDs 10/11 and 12/13 at +20/+24. Their normal
  body frames are 3124 and 3222. The barrel starts at 3157 or 3255,
  plus the facing byte from the 32-entry table at +100. The base stays
  at the corner plus art height. Both upper layers use the signed shift
  at +96/+97, which is (−8, 0) in all six rows. This follows the pinned
  OpenD2K `src/formats/templates.cpp` and `MapRenderer::drawBuilding`
  in `src/render/map_renderer.cpp`. The previous importer skipped the
  barrel and its shift for every building.
- **Extended maps only.** OpenD2K `World::spawnMapObjects` in
  `src/game/spawn.cpp` uses bits 10–11 of explicit turret placements
  for north, east, south and west. The same bits have different meanings
  on other buildings. This is a community format rule. No retail
  executable behavior is inferred from it.
- **Confirmed in data.** The 128 RGB555 shades in `COLOURS.BIN` match
  VGA palette entries 128–255 when the palette is converted to 5-bit
  channels. The port maps pixel indices 240–255 to the matching
  house ramp. The relationship between the R8 archive's optional
  embedded palettes and the retail VGA gameplay path remains unverified.
  The port uses the indexed terrain and sprite path with
  `Data/Bin/PALETTE.BIN`.

`make test-dune2000` checks both first campaign sides, 14 placements per
map, keyboard launch, sprite ramps, movement, and blocking removal. Its
two-cell turret fixture checks both barrel sets, all 32 rotations per
sheet, and cardinal frame bounds and anchors. For example, the medium
turret spans x = 1 through 36 facing east and −5 through 31 facing west.
All 79 local MAP files also passed headless terrain, placement, and
sprite initialization.
