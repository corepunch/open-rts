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
