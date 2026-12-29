# open-rts

Use C for repository tools and generators. Use native game images without PNG or libpng.
Keep gameplay and networking in the shared Doom-style architecture. Reuse verified
findings and preserve new evidence in the owning reference.

## Plan and hand off

- Confirm the repository root, branch and base before editing or building. Read
  the owning reference and existing tests first. Turn the remaining uncertainty
  into a small observable case with an expected result and a source.
- For issue work, finish one issue at a time. Use a small team of inexpensive
  workers for independent investigations and tests. Assign exactly one writer
  per file and one integration owner. Share the worktree path, known findings,
  acceptance criteria and check commands before work starts.
- Run potentially blocking integration checks on the base revision first.
  Workers return a verified patch, exact commands, observed values and gaps.
  Review each patch against its criteria once. Finish isolated checks and
  verify the combined tree before opening a PR. Repeat only failed checks or
  checks affected by later edits.

## Work by scope

- For docs, check affected links and the scoped diff. For code, run affected checks
  once. Set `SDL_VIDEODRIVER=dummy` for headless smoke tests and screenshots.
- For bugs, capture the first divergent value. Prefer a seeded headless fixture
  with a short trace, reference revision, inputs and units. Keep reusable probes
  in tests. Remove temporary logging before committing.
- For StarCraft timing, use the [trace and fixture guide](docs/SC_TRACES.md).
  Check all five start phases and save/reload across the event. Advance the
  native clock in simulation only. Render the resulting state.
- For lifecycle changes, wait for observable milestones and verify ten
  consecutive emulator cycles without retries. For build selection changes,
  test game-only and shared paths, deletions, renames and release coverage.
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
