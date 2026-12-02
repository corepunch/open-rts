# Dune 2000 data

## OpenD2K gameplay

The optional OpenD2K targets use the pinned checkout at
`reference/opend2k`. They require CMake 3.24 or newer, a C++20 toolchain,
and SDL3 3.4 or newer with its CMake package installed. If you need the
checkout, follow the [pinned checkout instructions](../REFERENCES.md#dune-2000).

```sh
make opend2k-build
make opend2k
make opend2k OPEND2K_ARGS='--map A1V1.MAP'
make opend2k-check
```

Set `DUNE2000_ROOT` to the installation directory containing `Data`
when using a different installation. Set `CMAKE` to the CMake executable
if it is installed outside `PATH`. The launch target runs from the upstream
checkout so OpenD2K can find its own assets and campaigns. Pass absolute
paths for file arguments in `OPEND2K_ARGS`.

`make opend2k-check` simulates 1,000 ticks on `A1V1.MAP` and runs the
offline skirmish lockstep suite on `4PLAY1.MAP`. Check profiles live
under the OpenD2K build directory. [Integration plan](../plans/012-opend2k-integration.md)

OpenD2K runs as a standalone GPL-3.0-or-later executable. Its upstream
checkout carries the asset and third-party notices. The shared C engine
uses the license at the repository root. Both read game data from the
local installation. [OpenD2K license and notices](https://github.com/OpenD2K/opend2k/tree/3442f92642d1c95e8de5d60d63c8e602cb837edb#licence) · [Open-RTS license](../LICENSE)

## Shared C terrain reader

The C engine builds the Dune 2000 target as `build/bin/dune2000`. It
loads campaign and multiplayer terrain from an installed copy of the game.
The map's companion mission selects the tileset and tile attributes and
supplies initial credits. Terrain setup reads movement flags, draws thin and
thick spice, and uses the first multiplayer start marker as the initial
camera target when present.

Map objects, mission events, unit art and gameplay, and the native interface
are outside the current terrain implementation.

## Installation layout

The default root matches the local installation under the ignored
`data/DUNE2000` directory. From that root the default map uses these files:

```text
data/DUNE2000/Dune_2000_Long_Live_The_Fighters/Dune_2000/
  Data/Maps/2play1.map
  Data/Maps/_prac.mis
  Data/Bloxbgbs.r8
  Data/Bin/TILEATR3.BIN
  Data/Bin/PALETTE.BIN
```

Campaign maps use their own `_NAME.MIS` or `NAME.MIS`. Maps without
a companion use `Data/Maps/_SPAWN.MIS` when available and `_PRAC.MIS`
otherwise. Native paths are matched case-insensitively. Terrain assets use
indexed `.R8` archives and the installed VGA palette.

For another installation, pass its root (the directory containing `Data`)
as the first positional argument. Map paths are relative to that root or
absolute.

```sh
make dune2000
build/bin/dune2000 /path/to/installation --map Missions/A1v1.map
```

## C terrain smoke checks

```sh
make build/bin/dune2000
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check --map Missions/A1v1.map
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check --map Missions/O1v1.map
```

The default map loads 64×64 cells and 800 `Bloxbgbs` tiles. The campaign
examples load 28×24 cells each with `BLOXTREE` and `BLOXICE`, respectively.

See [terrain findings](D2K_EXE_FINDINGS.md) for executable addresses and
[reference revisions](../REFERENCES.md#dune-2000) for source provenance.
