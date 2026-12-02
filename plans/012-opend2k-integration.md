# OpenD2K integration

The goal is to launch OpenD2K from this repository with an existing
Dune 2000 installation. Use its pinned upstream engine for campaign and
skirmish gameplay. The C target under `games/dune2000/` serves as the
shared engine's terrain reader.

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
