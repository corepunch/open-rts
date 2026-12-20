# open-rts

Use C for repository tools and generators. Use native game images without PNG or libpng.
Keep gameplay and networking in the shared Doom-style architecture. Reuse verified
findings and preserve new evidence in the owning reference.

## Work by scope

- For docs, check affected links and the scoped diff. For code, run affected checks
  once. Set `SDL_VIDEODRIVER=dummy` for headless smoke tests and screenshots.
- For bugs, capture the relevant runtime values. Reuse existing diagnostics or add
  a targeted temporary trace guarded by a debug define or environment variable.
  Remove investigative logging before committing.
- Commit each verified change following the [message format](docs/agents/commits.md).
  Leave unrelated work untouched. Push only on explicit request.

## On-demand guides

- [Build, binaries, data paths, renderer and smoke tests](docs/agents/build.md)
- [Build rules, C style, headers and data structures](docs/agents/code.md)
- [Game architecture, networking, unit behavior, balance and HUD](docs/agents/architecture.md)
- [Dark Colony units and direction](docs/agents/dark-colony.md)
- [Reverse engineering, original data and evidence](docs/agents/research.md)

## Icon generation

Never draw icons separately. Generate every icon in a set together as a single
strip or atlas in one ImageGen call. Derive pressed, hover and disabled states
by deterministic post-processing of that shared artwork. Native game assets
remain the source for retail-game UI.
