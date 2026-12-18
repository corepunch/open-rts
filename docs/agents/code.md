# Build: never list individual source files in the Makefile

Always use `find` to collect sources for a build target — never enumerate
individual `.c` files. Each engine subsystem directory and each game directory
is a self-contained unit; adding or removing a file should require no Makefile
edit.

```makefile
# correct
ENGINE_SOURCES := $(sort $(shell find driver render hud interface play -name '*.c'))
DC_GAME_SOURCES := $(sort $(shell find games/dark-colony -name '*.c'))

# wrong — add a new file and the build silently ignores it
ENGINE_SOURCES := driver/d_main.c render/r_draw.c ...
```

Use `$(sort ...)` to keep the list deterministic across platforms.

## Code style: keep the implementation small and direct

Prefer the shortest clear implementation of the behavior we actually need.
The sprite-loader cleanups (`992ad87` through `2eadb91`) show the approach:
decode into final storage, borrow checked native records, reuse existing
helpers, and delete intermediate representations and needless indirection.

- Remove unnecessary work and state before adding abstractions. Do not build
  wrappers, callbacks, configuration knobs, or fallback paths for hypothetical
  future uses. A helper should simplify its callers or centralize a real rule.
- Keep one owner and one representation for each piece of data. Decode only
  what needs conversion; avoid copying whole tables just to rename fields.
- Prefer named enum constants for numeric IDs, states, modes, and flags.
  Reuse the game's existing definitions. Write `observer->team == DC_TEAM_WILDLIFE`
  in place of `observer->team == 9`. Preserve the original numeric values in
  data files, saves, and network messages. When the meaning of an ID is
  unknown, use a domain-specific name such as `DC_TYPE_UNKNOWN_96` until the
  evidence supports a more precise name.
- Use native dimensions, ranges, names, and flags directly. Do not reconstruct
  information already present in the asset or scan pixels to guess metadata.
- Build sprite frame/rotation definitions from native assets at load time. Do
  not generate duplicate asset tables into `info.c`; it owns sprite names and
  state references. Load all FIN frames without an action-name whitelist.
- Keep UI, cursor, and encyclopedia SPR images out of gameplay sprite IDs and
  `sprnames[]`. Store them separately by path in the UI image cache, including
  selection markers drawn over world units.
- No asset-name exceptions, guessed aliases, compensating offsets, or visual
  hacks. Trace the native lookup when data appears inconsistent. Distinguish
  verified native behavior from an explicitly requested engine behavior.
- Reuse whole-value operations and standard string functions. Keep temporary
  values local; retain owned storage only when its lifetime requires it.
- Delete dead calculations, unused parameters/includes, and accessors that
  merely return a public field. Consolidate cleanup under the actual owner.
- Keep checks that protect file spans, allocations, and ownership. Short code
  must still handle real failures; do not compress it into clever expressions.
- Verify simplifications against existing behavior. For asset loaders, compare
  catalog pixels and metadata; document any intentional behavior correction
  separately with native evidence. Fewer lines alone is not proof of a fix.

## Code style: header include guards

Use classic C `#ifndef` guards in all header files — never `#pragma once`.
The guard symbol is `__FILENAME__` in uppercase with the extension replaced by
the uppercase suffix, e.g. `w_spr.h` → `__W_SPR__`, `dc_types.h` → `__DC_TYPES__`.

```c
/* correct */
#ifndef __W_SPR__
#define __W_SPR__
/* ... */
#endif

/* wrong */
#pragma once
```

## Code style: minimum headers

Do not add a header per `.c` file. Public headers live in `include/`; the
include path is `-Iinclude`, so no other folder is on it.

- **Engine**: `driver/`, `game/`, `play/`, `render/`, `hud/` and `interface/`
  are one module that include each other in a cycle, so they share one public
  header, `include/engine.h`. Add engine declarations there, in dependency
  order.
- **Games**: each `games/<id>/` has one public header, `include/<id>.h`
  (`dark-colony.h`, `dark-reign.h`, `7legion.h`, `kknd.h`, `warcraft-2.h`), for what the engine
  or tests call, and optionally one local header, `games/<id>/<prefix>_local.h`
  (`dc_local.h`), for declarations shared only between that folder's `.c` files.
  Nothing outside the folder includes a local header.
- **Tests**: shared helpers live in `tests/t_local.h`.
- Selected by `-I./games/<id>`, every game provides `info.h` and `mobj_data.h`
  (the plug-in contract). Generated data headers (`info.h`, `gamestat.h`,
  `play/p_sight_data.h`) and tool or test fixtures that carry non-inline code
  (`tools/info_gen.h`, `tests/*_regression.h`, `tests/loader_fixtures.h`) stay
  as they are.
- A declaration that only one `.c` file uses stays `static` or at the top of
  that file. Put data tables used by a single file in that file.
- Never include a local header from a public one, and keep header names unique
  across the tree: the include path is shared, so a duplicate silently shadows
  another.
- When a tool must build without SDL, do not include `engine.h` (it pulls in
  `SDL.h`); define the one constant it needs.

## Code style: prefer structs over loose fields

Work at the highest abstraction level the data supports. Group related scalars
into named structs and use those structs as the unit of work. Never manipulate
individual x/y or w/h components when a struct literal, assignment, or helper
function would be shorter and more expressive.

**Don't work with components; work with utility functions.** Operations on
`fvec2_t`, `fixed3_t`, `ivec2_t`, and `isize2_t` should use whole-value
helpers instead of open-coding arithmetic on their individual components.

**Canonical types** (in `driver/m_vec.h`):

| Type | Fields | Use for |
|---|---|---|
| `ivec2_t` | `int x, y` | integer 2-D point (mouse, tile coords) |
| `fvec2_t` | `float x, y` | float 2-D vector (camera position, velocity) |
| `fixed3_t` | `fixed_t x, y, z` | signed 32-bit 16.16 object position or momentum |
| `isize2_t` | `int w, h` | integer extent (window size, cell size) |

**Rules:**
- Use compound literals to initialize or assign whole structs:
  `app.win = (isize2_t){ 640, 480 };`  not two separate assignments.
- Use helper functions (`fvec2_add`, `fvec2_sub`) instead of per-component
  arithmetic where the intent is a vector operation.
- Keep simulation object positions and momentums as `fixed3_t`; convert to
  `fvec2_t` only at explicitly planar pathing, collision, UI, or render boundaries.
- When adding a new 2-D quantity, add it as `ivec2_t` / `fvec2_t` / `isize2_t`
  from the start, not as a pair of scalars.
- Same principle applies to any new struct in the codebase: group logically
  related fields, then write helpers that operate on the whole group.
