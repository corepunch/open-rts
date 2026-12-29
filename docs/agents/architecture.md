# Game and Network Architecture

We base our game loop, object thinker model, and network architecture on the
Doom/Heretic/Hexen engine family (id Software / Raven Software, 1993–1996).
Reference source code lives in `reference/` (git-ignored):

```
reference/DOOM/      — Doom / Doom II source (id Software)
reference/Heretic/   — Heretic source (Raven Software)
reference/Hexen/     — Hexen source (Raven Software)
reference/GZDoom/    — primary modern sprite/texture/rendering reference
reference/DOOM95/source/ — Doom95 source reconstruction (reference only)
reference/DOOM95/dump/   — Doom95 debug info and decompilation evidence
reference/wargus/        — Wargus (GPL-2); Warcraft II format reference, not copied
reference/warcraft2000/  — Warcraft 2000; behavioral reference, map format not used
reference/opend2k/       — Dune 2000 executable-derived behavior
reference/d2keditor/     — Dune 2000 map, mission and tileset formats
reference/d2k-patches/   — Dune 2000 executable symbols and structure declarations
```

Use GZDoom as the main reference for modern rendering architecture, especially
sprite images, texture ownership, palette translations, materials, and GPU
resource caching. The pinned checkout and relevant source paths are documented
in `REFERENCES.md`. Follow its separation between engine-owned source images,
sprite frame/rotation definitions, and renderer-owned hardware textures: game
loaders convert native formats into the common image representation and do not
leave format callbacks or opaque native sprite data in renderer structures.

Use the original Doom/Heretic/Hexen sources as the primary reference for game
simulation, state machines, thinkers, fixed-point math, and lock-step timing.

Key patterns to follow from that lineage:
- **Thinker/action system** — objects advance via per-tick `thinker_t` callbacks
- **Fixed-point math** — use integer fixed-point for deterministic simulation
- **Gametic / ticrate** — decouple simulation tics from render frames
- **Lock-step networking** — exchange input commands per tic, never game state

### Game-specific logic

Prefer keeping each game's rules in `games/<game>/`. Use existing game
hooks, state actions, and data tables to keep shared engine code independent
of individual games. Minimize branches such as `#ifdef RTS_MODULE_DARK_COLONY`
and `#ifdef RTS_MODULE_WARCRAFT_2` in shared code.

When a rule cannot be isolated in the game's directory, or doing so would
make development substantially more difficult, keep the conditional in
the shared code as small as practical. Leave the rest of the rule in the
game's directory.

### Menus and HUD (data-driven tables)

Full design is in `ARCHITECTURE.md` ` "HUD and sidebar architecture"; the
quick rules are:

- **`hud/`** owns all widget behaviour: `m_menu.c` (input, focus, text
  editing, map targets, lists, minimap, drawing), `m_main.c` (the `M_*`
  front-end lifecycle) and `hu_bar.c` (shared counters, clock, product list,
  route book). BMP/PCX decoding belongs in engine code (`driver/w_image.c`).
- **Games describe screens as `menuitem_t` tables** with routines, and expose
  `G_InitMenus`/`G_ControlPanel`/`G_ShutdownMenus` and
  `G_InitHUD`/`G_ShutdownHUD`. They never implement their own responder,
  ticker or drawer loop; `menu->refresh`, `menu->ticker` and `menu->drawtip`
  cover per-screen updates.
- Native looks go through item fields first (`look[].font`, `align`,
  `anchor`, `own_palette` fonts, `tooltip`); use `ownerdraw` only for native
  pictures the table cannot express.
- New engine-wide widget behaviour: add it to `hud/m_menu.c` and a field or
  item kind to `menuitem_t`, with a case in `tests/shared/test_menu_items.c`.
  Never put generic widget logic in a per-game file.

### Standing refactoring rule: move closer to Doom at every opportunity

Whenever work exposes a difference between our code and Doom, treat it as an
opportunity to adopt Doom's approach. Read the reference implementation, then
bring the relevant code closer in naming, data structures, ownership, control
flow, and lifecycle. Apply this proactively during implementation, review,
debugging, and cleanup; do not wait for the user to request each convergence.
Carry the change through its callers and tests, rather than merely renaming
an existing abstraction. The default response is: “Doom stores objects
differently? Let's store them the way Doom does.”

Our existing architecture is not a constraint to preserve: it is what we are
refactoring. Extra wrappers, pools, contexts, and parallel representations must
justify their existence against the reference. Do not defend a difference
merely because the current implementation depends on it, because this is an
RTS, or because the map is principally 2-D. First establish whether Doom's
approach can do the job. Depart from it only when verified game behavior or a
concrete requirement proves necessary, and document that reason. Preserve the
native-game fidelity and modern-rendering reference priorities stated above.

The replacement of the flat object array, effect pool, and per-action context
machinery is the model for future refactors. The excuse “Our flat object array
and effect pool still need storage that original Doom doesn't have” described
the structures to remove, not a reason to retain them. This rule applies to
every architectural difference encountered, not only object storage.

Use one global active level, Doom-named state/type tables, individually allocated
mobjs linked through the global `thinkercap`, and the shared thinker lifecycle.
Visual effects are ordinary mobjs, as Doom's puffs, blood, and missiles are;
there must be no separate effect array or effect lifetime system. Object
references must remain stable through other objects' creation/removal.
Actions take only `mobj_t *` and use shared level globals, with no context stack.
The map is principally 2-D here; that is not a reason to replace Doom's object
storage, spawning, thinker ticking, or deferred removal model.

### How the object/unit system maps to Doom

| Doom | open-rts |
|---|---|
| `state_t.action` — func ptr on the *state*, not the entity | `state_t.action` — same |
| `P_SetMobjState` chains zero-tic states immediately | `P_SetMobjState` does the same |
| `mobjinfo_t` with `spawnstate/seestate/missilestate/deathstate` | `mobjinfo_t` with identical fields |
| `mobj->tics` counts down per tick; on 0 → `nextstate` | `unit->tics` — same |
| Single `P_MobjThinker` drives all objects | `P_RunThinkers()` dispatches `P_MobjThinker` |
| Action functions fire **on state entry** (e.g. `A_Chase`, `A_PosAttack`) | `state_t.action` fires on entry in `P_SetMobjState` |
| Doubly-linked `thinker_t` ring (polymorphic: doors, lights, mobjs) | Global `thinkercap` ring with individually allocated objects and deferred removal |

The attack cooldown (`attack_cooldown_left_ms`) is the one remaining non-tic timer. It serves as
the rate-of-fire gate between attack cycles. In pure Doom style this would be encoded as a
recovery-state chain with specific tics. Until that refactor is done, `attack_cooldown_left_ms`
is decremented in ms and is set from `ActorType.attack_cooldown_ms`.

Attack *animation* locking is done via the state group: a unit in a `group == 3` state (attack
group) will not interrupt its animation to walk or start a new attack. No separate
`attack_anim_left_ms` ms-timer is needed or used in the state-machine path.

### Current state/action contract

`state_t` is intentionally compact: sprite, frame, tics, action, next state,
and a gameplay `group`. FIN layers own rendering flags, remap, and intensity;
FIN `remap` is a native drawing mode, not a team-color ID. Choose palette
translations from the object's team, independently of animation commands;
do not reintroduce state rendering overrides or generic `misc` fields.
Visible Dark Colony states must select complete FIN frames, including damage
mobjs. `test_drop_fin_states` checks the entire state table. Blood uses native
per-type BLOODA–G lookup and ordinary spawn-and-forget mobjs: copy position,
facing and team once, then use P_MobjThinker and terminal S_NULL. Do not attach
or follow the recipient; this is explicitly requested engine behavior. See
`docs/DC_EXE_FINDINGS.md`, “Native damage channel implementation”.
Use `build/dc_info_conv` to inspect FIN/SPR metadata; see `docs/DC_INFO_CONV.md`.
Directional frame arrays, overlay state
fields, and `state_userdata` are not part of the runtime contract. Basic
sprite/frame selection is the current presentation target; do not reintroduce
parallel directional or overlay metadata without verified game evidence.

World state actions use the Doom/Hexen-style `void action(mobj_t *actor)`
signature and shared level globals. Do not introduce a context struct, getter,
stack, or per-action save/restore. Spawning initializes an unlinked object's
state without invoking its action, as in Doom.

Hexen's psprite actions are a separate family: weapon actions receive
`player_t *` and `pspdef_t *` because they operate on the player's view weapon,
not a world mobj. Do not use that signature for ordinary actor or dropship
states.

### Level-owned mission state

The active `level_t` owns game-specific mission state through its opaque
`mission` pointer and `destroy_mission` callback. The game implementation
attaches mission state during `G_DoLoadLevel()`. `G_MissionTicker(level_t *map,
...)` resolves the mission from the active level, and `P_FreeLevel()` releases
it. Drivers and `RtsGameModel` must not keep a parallel `void *mission` owner or
pass mission objects separately through the simulation.

Dark Colony dropships and ground fields are ordinary mobjs in
`thinkercap`. Ordered state dispatch ticks native flights in the early
city-slot pass. Synthetic flights and ground fields tick in the late
support pass. Both flight passes enter the same descent, pivot, travel,
release and ascent actions. These ordered actors skip the default
thinker state tick and use deferred removal. Cargo and field occupancy
belong to the actor. Release ordering indexes temporary actor
references and preserves the native troop-slot reuse pass.

See [Dark Colony animation and turn order](../DC_DROPSHIP_ANIMATION.md)
for the relationship between state entry, the world-turn FIN clock and
display facing.

### Unit balance configuration

Unit stats (speed, HP, damage, range, cooldown) are **hardcoded in C** inside each plugin, not
loaded from game data files at runtime. This mirrors Doom's `mobjinfo[]` table in `info.c`.

Each plugin has two config layers:
- `ActorType[]` — gameplay stats: speed, HP, attack damage/range/cooldown, effect names.
  Lives in `games/<Game>/plugin.c`.
- `MobjInfo[]` + `State[]` — state-machine entry points and animation.
  Lives in `games/<Game>/info.c` (generated by `tools/*_info_gen`).

Do **not** wire `dc_gamestat_units[]` (or any equivalent binary-extracted table) directly into
unit spawning. Extract those values once, author them as C literals in the plugin's `ActorType`
table, and commit. A separate extraction tool can help, but the authoritative source is the C
array, not the binary.
