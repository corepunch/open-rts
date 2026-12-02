# OpenD2K integration

## Shared C engine

Use the Warcraft II integration as the engine reference for map placements,
indexed sprite caches, and the table-driven front end. Read OpenD2K and
the installed data to cross-check the native formats.

- [x] Load mission-selected terrain, walking and driving permissions,
  house identities, and map object placements.
- [x] Spawn campaign units and structures through the shared thinker
  lifecycle and bind indexed art and house ramps to those objects.
- [x] Open campaign and skirmish maps through the shared menu and verify
  keyboard launch, movement, and building collision.

The in-engine target is `make dune2000`. Format checks, asset evidence
and implementation gaps are in the [data guide](../docs/D2K_DATA.md).

## Upstream comparison

The optional upstream targets run the pinned OpenD2K engine from this
repository with the same Dune 2000 installation for comparison.

- [x] Add optional targets to build and start the pinned upstream executable
  with the repository's existing game data root.
- [x] Check the CMake and SDL3 prerequisites and build without fetching
  dependency sources.
- [x] Exercise campaign and skirmish gameplay headlessly with isolated
  profiles, then rerun the C terrain smoke check.
- [x] Document the build, launch, test, source revision, and licensing
  for the two executables.

On macOS arm64, the Release build used CMake 3.31.6 and SDL3 3.4.18.
`make opend2k-check` simulated 1,000 ticks on `A1V1.MAP` and passed all
four lockstep cases on `4PLAY1.MAP`. The launch target rendered
`A1V1.MAP` with SDL's software renderer from an installation path
containing spaces. OpenD2K logged that the installation lacks the
`back.tga` menu backdrop and still started the mission. The C reader
passed smoke checks on `2play1.map` and `A1v1.map`.
