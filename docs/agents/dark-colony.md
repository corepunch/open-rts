# Dark Colony unit notes

- **Worker speed** — use `DC_SPEED(40)` for both Exploiter and Brozaar.
  GAMESTAT rows 6 and 14 use 40 units of 8.8 displacement per 66 ms turn.
  Trooper uses 25.
- **Sprite directions**: load every FIN frame and use each sequence's authored
  facings. For stationary turning, complete STAND's missing directions with
  the same prefix's SHUF poses; where a matching singleton MOVE exists, use
  that complete pose's authored placement (SHUF offsets can differ, as in BARR).
  Animated MOVE uses animated directional ranges;
  singleton MOVE poses do not become frozen walking directions. These are
  shared presentation rules for every unit, never unit-name exceptions. Retain
  all native frames individually, including singleton MOVE and SHUF records.
  Preserve genuinely animated sixteen-direction MOVE sets, such as ORTU.
  State/action code chooses standing versus travel; the loader builds their
  frame/rotation definitions from FIN names and ranges.
- **Exploiter walk cycle**: EXPL.FIN's even MOVE ranges contain two temporal
  frames and its odd MOVE ranges contain one. RUN1/RUN2 does not imply fourteen
  missing temporal frames. Use eight two-frame travel directions and sixteen
  stationary poses (eight STAND plus eight SHUF). This is the user's explicit
  presentation contract; the original executable's SHUF selection path remains
  unknown (see `docs/DC_EXE_FINDINGS.md`).
- **Reaper animation after regeneration**: after regenerating `info.c` or `info.h`, always restore
  and verify the native Reaper movement timing `{4, 3, 3, 4, 1, 3, 3, 1}` for `S_REAP_RUN1`
  through `S_REAP_RUN8`; run `build/bin/test_dark_colony_sprite_layout` before finishing.
- **Exploiter deploy orientation**: when ordered to harvest, the unit first rotates to face
  south-east (code 6), then plays the DEPLOY1-20 animation. Code already does this; preserve it.
- **Exploiter work (harvesting) animation**: the WORK1-15 data (frames 25-33) was incorrectly
  interpreted as a probe-arm animation. The user confirmed the current cycle:
  WORK1 uses logical frame 102 for two tics (native FIN frame 52, deployed body
  plus GLIT); WORK2 uses logical frame 103 for four tics (native FIN frame 53,
  body only). Preserve this cycle and test both frames. This supersedes the
  earlier body-only requirement. Retail harvesting dispatch remains unknown;
  do not infer a spawned visual effect from the authored FIN layers.

## Dark Colony direction

Treat Dark Colony as the first game to reproduce faithfully, not as a plugin
architecture exercise. The current `games/dark-colony/` location is only a
practical code organization boundary; if plugin purity conflicts with matching
DC.EXE behavior, matching DC.EXE wins. Once one game works well, the codebase can
be refactored around the real multi-game needs discovered from that implementation.

Prefer DC-shaped runtime data and procedures over generic engine abstractions
while reproducing Dark Colony. For example, keep object data layout-compatible
with DC.EXE (`DC_MAX_OBJECTS == 800`, `DC_OBJECT_SIZE == 0xdc`) and fill unknown
fields by offset until their meaning is known. Decompiled routines may be ported
near-literally when that preserves startup flow, object storage, rendering, or
animation behavior.
