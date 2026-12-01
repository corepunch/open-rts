# Dune 2000 data

`games/dune2000/` builds as `build/bin/dune2000` against the shared C engine.
`w_map.c` reads the map dimensions and terrain indices, loads the 32×32 tile
pixels from `Bloxbase.r8`, and reads the VGA palette from `PALETTE.BIN`.
The scaffold uses a fixed tileset and a generic front end. Map objects, mission
scripts, unit sprites, and native menus and HUD are future work.

## Installation layout

The default root matches the existing local installation under the ignored
`data/DUNE2000` directory. From that root the loader expects these files:

```text
data/DUNE2000/Dune_2000_Long_Live_The_Fighters/Dune_2000/
  Data/Maps/2play1.map
  Data/Bloxbase.r8
  Data/Bin/PALETTE.BIN
```

For a different installation, pass its root (the directory containing `Data`)
as the first positional argument. Map paths are relative to that root.

```sh
make dune2000
build/bin/dune2000 /path/to/installation --map Data/Maps/2play1.map
```

## Smoke check

```sh
make build/bin/dune2000
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check
```

The default map loads as 64×64 with 800 terrain tiles and no units. This
checks the terrain scaffold with the default data set.

## Source references

Start with OpenD2K for executable-derived behavior and D2kEditor for file
layouts. Use CnCNet's symbols to locate routines in the corresponding executable
build. Confirm format and behavior details against the original data or
executable before adopting them. See the [pinned revisions and source
paths](../REFERENCES.md#dune-2000).
