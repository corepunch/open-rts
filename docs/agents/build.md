# Build

All repository tools and generators must be implemented in C. Do not add or
retain Python-based build, extraction, conversion, or code-generation tools.

Use native game image assets. PNG loading and bundled PNG assets have been
removed; do not reintroduce them or a libpng build dependency.

```sh
make
```

## Running games

Use `--game <id>` to select a plugin.  Omit `--game` to default to Dark Reign.

```sh
# Dark Reign (default)
build/bin/open-rts --game dark-reign data/REIGN/dark scenario/FIXED/M01F/M01F.SCN ucfcnst0.spr

# Dark Colony
build/bin/open-rts --game dark-colony data/DCOLONY SCENARIO/HUMAN/HUMAN01.MAP SPRITES/TROOPER1.SPR

# 7th Legion
build/bin/open-rts --game 7legion data/7LEGION

# Warcraft II (per-game binary; defaults to data/WAR2/ALAMO.PUD)
build/bin/warcraft-2

# Dune 2000 (per-game binary; defaults to Data/Maps/2play1.map)
build/bin/dune2000
```

Makefile convenience targets fill in the default paths:

```sh
make dark-reign
make dark-colony
make 7legion
make warcraft-2
make dune2000
```

## Smoke tests (no display required)

Always set `SDL_VIDEODRIVER=dummy` so tests run headless.
`--check` exits 0 on success; `--screenshot` writes a BMP then exits.
Both flags enable the software renderer automatically.

```sh
# Dark Reign
env SDL_VIDEODRIVER=dummy build/bin/open-rts --check
env SDL_VIDEODRIVER=dummy build/bin/open-rts --screenshot /private/tmp/open-rts-dark-reign.bmp

# Dark Colony
env SDL_VIDEODRIVER=dummy build/bin/open-rts --check --game dark-colony
env SDL_VIDEODRIVER=dummy build/bin/open-rts --screenshot /private/tmp/open-rts-dark-colony.bmp --game dark-colony

# 7th Legion
env SDL_VIDEODRIVER=dummy build/bin/open-rts --check --game 7legion
env SDL_VIDEODRIVER=dummy build/bin/open-rts --screenshot /private/tmp/open-rts-7legion.bmp --game 7legion

# Warcraft II
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --screenshot /private/tmp/open-rts-warcraft-2.bmp

# Dune 2000
env SDL_VIDEODRIVER=dummy build/bin/dune2000 --check
```

## Software renderer workaround

If the map renders the same tile everywhere (Metal/GPU driver bug on some machines),
force software rendering with `--software`:

```sh
build/bin/open-rts --software
build/bin/open-rts --software --game dark-colony
build/bin/open-rts --software --game 7legion
```

## Data layout

```
data/REIGN/dark    — Dark Reign game files
data/DCOLONY       — Dark Colony game files
data/7LEGION       — 7th Legion game files (GFX/TILES*.BIM, GFX/*.COL, SFX/)
data/WAR2          — Warcraft II game files (DATA/MAINDAT.WAR, loose PUDs)
data/DUNE2000      — Dune 2000 game files (see docs/D2K_DATA.md for the installation root)
data/OpenDR        — Dark Reign reference (OpenDR)
data/OpenKrush     — KKnD reference (OpenKrush)
```

Use `data/OpenDR` as the Dark Reign reference implementation and
`data/OpenKrush` as the KKnD reference implementation. Consult them when
reproducing Reign or KKnD sequences, rules, UI, or asset layout. Native
retail data under `data/REIGN/dark` and `data/KKND` remains the source of
game files we load at runtime.

## Renderer notes

- The world, HUD, and menus draw into one 8-bit indexed framebuffer. Present
  uploads that buffer to a single streaming texture and scales it to the window.
- `--software` selects only the SDL present backend (`SDL_RENDERER_SOFTWARE`).
  It is not required for the map to show distinct tiles.
- `--check` and `--screenshot` use the software present backend automatically.
  `--screenshot` writes an 8-bit indexed BMP.

## Additional data paths

```
data/REIGN/dark    — Dark Reign game files
data/DCOLONY       — Dark Colony game files
data/WAR2          — Warcraft II game files (MAINDAT.WAR, loose PUDs)
data/Z             — Z game files (WARDATA.PAC, SPRITES.RSC, LEVELnn/)
data/DUNE2000      — Dune 2000 game files (extracted from RAR; root is
                     Dune_2000_Long_Live_The_Fighters/Dune_2000/)
games/rustfront    — Rustfront, an original game: its own art and maps live in the repo
                     (assets/, maps/), so it needs no data/ directory
```

## Per-game binaries

Each game has its own binary in `build/bin/`:
- `build/bin/dark-colony`  — Dark Colony
- `build/bin/dark-reign`   — Dark Reign
- `build/bin/7legion`      — 7th Legion
- `build/bin/kknd`         — KKnD
- `build/bin/warcraft-2`   — Warcraft II (`data/WAR2/ALAMO.PUD`)
- `build/bin/z`            — Z (`data/Z/LEVEL01/LEVEL01.MAP`; formats in `docs/Z_FORMATS.md`)
- `build/bin/rustfront`    — Rustfront, an original game vs. the engine AI (`games/rustfront/maps/skirmish.txt`; art pipeline in `games/rustfront/docs/SCENER.md`)
- `build/bin/dune2000`    — Dune 2000 (`data/DUNE2000/.../Data/Maps/2play1.map`; R8 tileset + VGA 6-bit palette)

No `--game` flag needed. No dynamic plugin loading.

## Other headless targets

```sh
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/open-rts-smoke.bmp
env SDL_VIDEODRIVER=dummy build/bin/kknd --check
env SDL_VIDEODRIVER=dummy build/bin/z --check
env SDL_VIDEODRIVER=dummy build/bin/rustfront --check
```
