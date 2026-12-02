# Dune 2000 data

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

## Smoke checks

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
