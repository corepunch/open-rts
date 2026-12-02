# Dune 2000 data

## Open-RTS

Run `make dune2000` to choose a campaign mission or skirmish map from the
shared Open-RTS menu. Pass a map path to enter a scenario directly.

```sh
make dune2000
build/bin/dune2000 --map Missions/A1v1.map
```

The C target loads mission-selected terrain, walking and driving permissions,
spice, house colors, and preplaced units and structures. Campaign actors use
the same selection, movement, combat and thinker systems as the other
Open-RTS games. Unit stats live in the C actor table. Installed image archives
supply directional body and barrel art, building layers, and house palettes.

The map picker can open skirmish terrain and placements. Lobby starting units,
mission events, production, economy, and gameplay animations remain outside the
implementation documented here.

## Installation layout

The default root matches the local installation under the ignored
`data/DUNE2000` directory. The default map uses the following files.

```text
data/DUNE2000/Dune_2000_Long_Live_The_Fighters/Dune_2000/
  Data/Maps/2play1.map
  Data/Maps/_prac.mis
  Data/Bloxbgbs.r8
  Data/DATA.R8
  Data/Bin/TILEATR3.BIN
  Data/Bin/TILEDATA.BIN
  Data/Bin/PALETTE.BIN
  Data/Bin/Templates.bin
  Missions/
```

Campaign maps use their own `_NAME.MIS` or `NAME.MIS`. Maps without
a companion use `Data/Maps/_SPAWN.MIS` when available and `_PRAC.MIS`
otherwise. Native paths are matched case-insensitively.

For another installation, pass its root, the directory containing `Data`,
as the first positional argument. Map paths are relative to that root or
absolute.

```sh
build/bin/dune2000 /path/to/installation --map Missions/A1v1.map
```

## Verification

```sh
make test-dune2000
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check --map Missions/A1v1.map
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check --map Missions/H5v1.map
```

The regression test covers keyboard map selection, the initial Atreides and
Harkonnen objects, cached sprite art and palette ramps, building collision,
and a movement order. See [format and executable findings](D2K_EXE_FINDINGS.md).

## Upstream comparison

The optional OpenD2K targets use the pinned checkout at
`reference/opend2k`. They require CMake 3.24 or newer, a C++20 toolchain,
and an SDL3 3.4 or newer CMake package. Use the same game installation
with either engine. [Pinned checkout and provenance](../REFERENCES.md#dune-2000)

```sh
make opend2k
make opend2k-check
```

Set `DUNE2000_ROOT` to use another installation and `CMAKE` to select
a CMake executable outside `PATH`. The check probes `A1V1.MAP` for 1,000
ticks and runs the upstream offline lockstep suite on `4PLAY1.MAP`.

The upstream executable is GPL-3.0-or-later, with asset and third-party
notices in its checkout. [OpenD2K license and notices](https://github.com/OpenD2K/opend2k/tree/3442f92642d1c95e8de5d60d63c8e602cb837edb#licence) · [Open-RTS license](../LICENSE)
