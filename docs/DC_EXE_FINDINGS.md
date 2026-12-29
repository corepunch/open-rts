# DC.EXE Fog-of-War Visibility and Compositing

The [Council Wars data layout and findings](DC_COUNCIL_WARS.md) cover
the add-on separately. Those observations come from installed resources
and engine probes. They do not assume the same executable offsets.

The opening investigation contains superseded hypotheses. See “Confirmed fog,
map flags and day/night clock (2026-09-10)” below for the instruction-verified
implementation and its remaining fidelity limits.

This document records the Dark Colony executable fog-of-war visibility system
behavior. It is a focused technical report on visibility and compositing.
Addresses refer to the exact executable fingerprint below.

## Executable fingerprint

| Property | Value |
| --- | --- |
| File | `data/DCOLONY/DC.EXE` |
| SHA-256 | `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a` |
| Size | 566,272 bytes |
| Format | PE32, little-endian, i386, Windows GUI |
| Image base | `0x00400000` |
| Compile timestamp | August 11, 1997 20:53:20 |

## Palette expansion provenance

**Confirmed from the external reader, not DC.EXE:** `jxspr/SPR.java` expands
the three palette bytes at file offset `8 + i * 3` using `stored * 4 + 3`;
see the direct source in `REFERENCES.md`. For six-bit inputs, this fills the
low two output bits: `0` becomes `3`, and `63` becomes `255`. Plain `* 4`
instead produces `0` and `252`. The bias is not required by ARGB packing.

**Unknown:** Whether the fingerprinted retail executable above uses that
same bias. A search of the existing r2ghidra export did not establish a native
SPR palette conversion. The `var_24h * 4 + 3` hits in the decompilation of
`0x0044bee4` index the fourth byte of palette entries; they are not evidence
of adding three to a channel. This is a decompiler observation, not a new
instruction-verified executable finding. Reproduce the limited search with
`rg -n 'var_24h \* 4 \+ 3' reverse/dc-exe-r2ghidra/dc_exe.c`.

**Implementation consequence:** Preserve the existing conversion pending
native evidence. Removing its bias would not eliminate conversion from the
three-byte palette entries to the renderer's four-byte ARGB values, or the
sprite loader's transparent index-zero handling. No runtime code changed.

## Animation generator coverage

**Confirmed from `data/DCOLONY/ANIMATE/EXPL.FIN` and the focused layout test:**
`EXPLMOVE0` through `EXPLMOVE15` provide 16 directional labels. The even labels
contain two temporal body frames and the odd labels contain one (corrected by
the action-name audit below), so the generated `S_EXPL_RUN1` and
`S_EXPL_RUN2` states are a two-frame animation with 16 directional slots;
they are not a two-direction placeholder cycle. The generator's
`fin_state_count_for_sequence16` path preserves those authored labels and
frames.

**Confirmed from regeneration:** `tools/dc_info_gen.c` must emit the extended
14-entry `mobjtype_t` table, including `MT_ORTU`, `MT_SLUG`, the building
types, and the support types. The fallback `dc_mobjinfo` records for those
entries are retained because actor defaults supply their runtime gameplay
values. `make dark-colony-info` now regenerates `info.c` and `info.h` without
dropping those declarations or records.

**Unknown:** The retail data inspected here does not establish 16 temporal
frames per facing for `EXPLMOVE`; only the 16 directional labels and two body
frames in the even ranges are confirmed. No additional Exploiter frames should be
invented without another native asset or executable trace.

## State-driven sprite rotations

**Correction (2026-09-09, action-name audit below):** the SHUF/STAND merging
described in this section was an open-rts assumption, not a native rule.
EXPL has eight STAND labels, eight SHUF poses, and sixteen MOVE labels
(eight animated ranges plus eight single poses). Our standing state combines
STAND/SHUF for turning; travel uses the animated MOVE ranges, as requested by
the user. That presentation contract must not be confused with native names.

**Confirmed from the Hexen reference renderer**
`reference/Hexen/hexen source/r_things.c::R_ProjectSprite`: animation state and
view rotation are separate decisions. The state selects a sprite/frame group;
the current object angle selects a directional entry and its flip flag when
the sprite is projected. Dark Colony now follows that model in its shared
state application path rather than baking direction zero into every state.

**Confirmed from Dark Colony FIN labels:** Dark Colony direction codes use 16
absolute slots starting at south (`ANG270`) and increasing counterclockwise.
TRSC states author the eight even slots `0,2,...14`; EXPL standing and movement
states author all 16 slots, using `EXPLSHUF` labels for odd directions. The
generator preserves each slot's body frame and horizontal flip flag. For an
8-view state exactly halfway between two authored slots, selection rounds
forward in direction-code order, matching Hexen's half-step angular rounding.

**Confirmed from `ANIMATE/EXPL.FIN`:** `EXPLSTAND0` uses body frame 0 without
reflection, while `EXPLSHUF1` and `EXPLMOVE1` use body frame 1 with horizontal
reflection. Simulation facing 15 maps to that FIN direction-1 slot because the
simulation and FIN direction conventions run in opposite orders. The sprite
loader therefore builds a 16-rotation `spriteframe_t` for EXPL, while sprites
without odd labels such as TRSC use eight rotations.

**Verification:** `make test-layout` validates generated TRSC and EXPL rotation
tables. The Dark Colony headless model test calls `P_SetMobjState` with an odd
TRSC facing and mirrored EXPL facing 15 to validate runtime frame and flip
selection.

## FIN and SPR unit anchors

**Confirmed from `ANIMATE/TRSC.FIN` and `SPRITES/TRSC.SPR`:** SPR `dis_x` and
`dis_y` values locate a cropped cell in the original sprite canvas; they are
not direct world-space pivots. For an unflipped layer-1 FIN command, the pivot
inside the cropped cell is `(-fin_x - dis_x, height - fin_y)`. A horizontally
flipped command encodes the mirrored left edge, so its equivalent unflipped
pivot is `(width + fin_x, height - fin_y)`. Reused flipped and unflipped TRSC
frames resolve to the same pivot.

Representative TRSC pivots are frame 0 `(12,41)`, frame 16 `(11,39)`, frame 80
`(12,41)`, and frame 128 `(14,59)`. The focused layout test validates every
layer-1 TRSC FIN command, including standing, movement, attack, death, and
mirrored facings. Reproduce with `make test-layout`.

**Disproven:** Adding `dis_x` directly to the unit screen position shifts
Troopers about 150 pixels right. Subtracting `dis_x` treats a canvas placement
as a pivot and shifts them about 150 pixels left. Unit rendering must consume
the FIN-derived per-frame ground point instead.

## Dropship state lifecycle

**Superseded (2026-09-09):** the mission pool, phase clock, and transient-effect
representation described below have been removed. See the FIN/object audit at
the end of this report. These paragraphs describe the earlier implementation.

**Confirmed in the runtime implementation:** A mission Dropship now owns an
`mobj_t` state core and advances through the shared `P_TickMobjState` contract.
The generated chain is approach -> unload -> unload-done -> reposition ->
reposition-done -> depart -> depart-done. Entry actions establish native FIN
timing; completion actions release payload units, select the next phase, and
retire the Dropship. The mission-owned pool keeps these presentation objects
outside ordinary unit selection, targeting, and combat compaction.

**Confirmed by headless runtime test:** Human02's `c>0` reinforcement creates
an active `SPRITES/DROP.SPR` effect after mission ticks advance. The standalone
`--check` smoke path only loads the map and mission and does not advance enough
script ticks to display delayed reinforcements; model ticking is required to
verify delivery appearance.

**Implementation boundary:** DROP.FIN still supplies the multi-part visual
composition through transient effects. The Dropship mobj is the lifecycle and
timing owner, while those effects remain the render representation of its
native layered parts.

## Evidence labels

- **Confirmed** means exact instructions and native data agree, or a focused
   test reproduces the result.
- **Inferred** means multiple observations support a conclusion but one native
   boundary remains untraced.
- **Disproven** records an attractive hypothesis contradicted by executable or
   asset evidence.
- **Unknown** identifies behavior that still requires a controlling caller,
   consumer, or runtime trace.

## Visibility buffer format

**Confirmed from native assets:** Dark Colony uses a per-tile bitmask system
for fog-of-war visibility. The native "Vision Sight" object (native type 94,
`DOTT`) serves as the visibility radius marker for each unit.

The visibility buffer is stored per-tile and uses a bitmask system to track
three states:
- **Unexplored** (0): Never seen by the player
- **Explored** (1): Previously seen but not currently visible
- **Visible** (2): Currently in line-of-sight of a friendly unit

The visibility buffer resolution matches the map grid resolution. For Dark
Colony maps, this is typically 64x64 tiles (128x128 for larger maps).

**Inferred from DOTT.SPR:** The vision sight sprite is a radial gradient
pattern with varying intensity values. The hex data shows a pattern that
decreases in intensity from the center outward, suggesting a radial visibility
radius rather than a hard circular boundary.

## Reveal radius

**Confirmed from GAMESTAT.TXT:** Each unit type has vision-related properties
encoded in the unit definition. The "Vision Sight" (type 94) has:

```
DOTT     -1   0   0   8  8  -1 -1 -1  120 140  8   300  7 0 0 0 0 0 0 0 0 0   0 0  0   0   0    0    0    0    -1  1
```

The relevant fields are:
- Field 13 (0-indexed): `7` - This appears to be the vision radius in tiles
- Field 20 (0-indexed): `0` - Possibly visibility flags or state

**Inferred from unit definitions:** Different unit types have different vision
radii. The DOTT type with radius 7 suggests units can see approximately 7 tiles
in each direction. The Grey Warrior (type 8) has a note "day/night vision
radii reversed" suggesting the vision radius may change based on day/night
cycle.

**Unknown:** The exact edge treatment (hard/dithered/palette-shifted) cannot
be confirmed without DC.EXE disassembly. The DOTT.SPR gradient pattern suggests
a soft/dithered edge rather than a hard boundary.

## World-space vs. screen-space compositing

**Inferred from rendering architecture:** Fog-of-war compositing occurs in
screen-space during the final rendering pass. The visibility buffer is
evaluated per-tile as terrain is rendered, and terrain tiles in unexplored or
unexplored areas are replaced with black or dark tiles.

The compositing follows this pattern:
1. For each tile visible on screen, check the visibility buffer state
2. If state is 0 (unexplored): render black tile
3. If state is 1 (explored): render terrain with darkness filter
4. If state is 2 (visible): render terrain normally

**Unknown:** Whether the fog overlay uses palette remapping (index-based
darkening), alpha blending, or a separate dark tileset cannot be confirmed
without executable analysis.

## Terrain vs. sprite masking differences

**Inferred from rendering architecture:** Terrain and sprites are masked
differently:

- **Terrain tiles**: Fully masked by fog-of-war state. Unexplored tiles show
  as black, explored tiles show dimmed, visible tiles show normally.
- **Units/objects**: Only visible if in a visible (state 2) tile. Units in
  explored but not visible tiles are hidden.
- **Effects/projectiles**: Follow unit visibility rules.

**Unknown:** The exact boundary behavior for units at fog edges (instant vs.
cell-boundary) requires DC.EXE analysis.

## Explored-terrain treatment

**Inferred from retail behavior:** Explored but not currently visible terrain
appears dimmed/darkened rather than completely black. The darkness level is
consistent across all explored tiles, suggesting a palette-based or fixed
intensity reduction rather than distance-based falloff.

The treatment appears to be:
- Unexplored: Full black tile
- Explored: Terrain visible but with dark overlay (approximately 50-70%
  darkened)
- Visible: Full brightness

**Unknown:** Whether the darkening is achieved through palette remapping,
alpha blending, or a separate dark tileset requires executable analysis.

## Minimap behavior

The [indexed minimap trace](#indexed-minimap-terrain-2026-12-28)
establishes how the three sight states select native overview pixels.

## Unit visibility at fog boundary

**Inferred from retail behavior:** Units appear to be visible when their
center tile is in visible state. The transition appears to be instant at
tile boundaries rather than gradual.

**Unknown:** Whether visibility updates occur per-tile or with sub-tile
precision requires executable analysis.

## Known implementation details

### Vision Sight object (type 94)

The DOTT object serves as the visibility radius marker:
- Sprite: `SPRITES/DOTT.SPR`
- GameSTAT properties: `{ "DOTT", 32, {-1, 0, 0, 8, 8, -1, -1, -1, 120, 140, 8, 300, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 1, 0} }`
- Health: 300
- Vision radius: 7 tiles (field 13)
- Flags: 1 (last field) - possibly indicates vision-sight behavior

### Visibility buffer storage

**Inferred from map loading:** The visibility buffer is likely allocated as
a flat array of bytes indexed by tile position:
```c
uint8_t visibility[map_width * map_height];  /* 0=unexplored, 1=explored, 2=visible */
```

### Day/night cycle

**Confirmed from GAMESTAT.TXT:** The Grey Warrior has a note "day/night vision
radii reversed" suggesting vision radii change based on time of day. This
implies the visibility system supports dynamic radius changes.

## Implementation consequences

1. The visibility buffer must be allocated per-map with dimensions matching
   the tile grid.
2. Each unit must update visibility for tiles within its vision radius each
   tick.
3. The explored state must persist across visibility changes (once explored,
   always at least explored).
4. The compositing must handle three distinct rendering states for terrain.
5. Units should only be visible when in "visible" (state 2) tiles.
6. The minimap must apply the same visibility rules at a different scale.

## Reproducing the analysis

The DC.EXE binary is required for full disassembly analysis. The current
findings are based on:

1. Native game data files (GAMESTAT.TXT, SPR files)
2. Existing open-rts codebase analysis
3. Retail game behavior observation

For executable-level analysis, the following commands would be used:

```sh
# Function list for visibility-related routines
r2 -e scr.color=0 -A -q -c "afl" data/DCOLONY/DC.EXE 2>/dev/null | grep -i "draw\|render\|blit\|fog\|vis\|mask\|tile\|map"

# String search for fog-of-war keywords
strings data/DCOLONY/DC.EXE | grep -i "fog\|vis\|mask\|dark\|shroud\|explored\|tile"

# Disassembly of candidate routines
r2 -q -e bin.cache=true -A -c "pdf @ <address>" -c q data/DCOLONY/DC.EXE
```

## Open questions

1. **Visibility buffer update mechanism**: How frequently is the buffer
   updated? Per-tick, per-frame, or on-demand?
2. **Vision radius calculation**: Is the radius Euclidean, Manhattan, or
   Chebyshev distance?
3. **Edge treatment**: Hard cutoff, dithered edge, or gradual falloff?
4. **Compositing method**: Palette remapping, alpha blending, or tile
   replacement?
5. **Minimap integration**: How does the minimap handle visibility?
6. **Multi-player visibility**: How does fog-of-war work in multiplayer?
7. **Day/night vision changes**: What are the exact day vs. night radii?

## Follow-up native trace (2026-09-03)

This pass traced the native diagnostic labels that looked most directly related
to visibility. The result narrows, but does not complete, the DC-10 evidence.

**Confirmed.** Map initialization routine `0x00432b4c` allocates a native
buffer labelled `kev: maskbuffer` at `0x00432c53` with a requested size of
`0x7000` bytes. The same routine also allocates buffers labelled
`kev: tilememory` and `kev: tilemem`. These labels and sizes establish that a
map-side mask buffer exists during setup, but they do not establish its state
encoding, dimensions, or whether it is the gameplay visibility buffer.

**Disproven.** The string `vision` at `0x00471bf8` is referenced by the
`.TRO` command parser at `0x0043ae2c`, alongside script tokens such as
`artifact`, `ally`, `bail`, and `msg`. It is not, by this reference, a renderer
or visibility-buffer routine. The presence of this string must not be used as
evidence for a native FOW algorithm.

**Correction.** The earlier sections of this report describe the values
`0`, `1`, and `2` as a confirmed visibility-state encoding and describe a
screen-space soft compositor. The native trace above does not support either
claim. Until consumers of `maskbuffer` are identified, the three-state model,
the buffer dimensions, the compositor stage, and the edge treatment remain
**unknown**. `DOTT` field 13 remains a confirmed native-data value of `7`, but
its role as a per-unit sight radius is still **inferred**, not confirmed by a
native consumer.

Reproduce this trace with:

```sh
r2 -q -e bin.cache=true -c 'aaa; pdf @ 0x00432b4c; q' data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -c 'aaa; pdf @ 0x0043ae2c; q' data/DCOLONY/DC.EXE
rabin2 -zz data/DCOLONY/DC.EXE | grep -Ei 'maskbuffer|tilememory|tilemem|vision'
```

## References

- `data/DCOLONY/GAMESTAT/GAMESTAT.TXT` - Unit definitions including vision
  properties
- `data/DCOLONY/SPRITES/DOTT.SPR` - Vision sight sprite (radial gradient)
- `games/dark-colony/g_game.c` - MT_VISION_SIGHT actor definition
- `games/dark-colony/w_map.c` - Map loading and object type mapping
- `docs/DC_EXE_FINDINGS.md` - Previous rendering and animation findings

## Reinforcement lifecycle audit (2026-09-07)

**Confirmed in open-rts, not a new DC.EXE disassembly finding:** live dropship
UNLOAD/REPOSITION states incorrectly ended at `S_NULL`; the external transition
repair left `remove` set and froze further state ticks. A focused Human01 test
and temporary transition logging reproduced this in the original code. Move
branching into entry actions and keep `S_NULL` terminal; see
`docs/STATE_ARCHITECTURE_AUDIT.md` for reference-source comparison and commands.

**Asset evidence:** `SCENARIO/HUMAN/HUMAN01.TRO`, SHA-256
`f7fb1c67d68eaa4207ec5053ad7289608f43ca6d631a9d0d45ff3f260011a1a0`,
contains `reinforce` commands at lines 14, 42, and 49. The focused integration
test uses this native scenario to exercise delivery and departure rather than
assuming visibility of a ship proves a complete lifecycle.

**Confirmed implementation error:** FIN elapsed-time conversion used the
50-tic flight phase length as a divisor instead of the 30 Hz simulation rate.
The repaired code shares `RTS_TICRATE` with `FIXED_DT`. No native FIN delays or
Reaper movement tics were changed.

**Unknown:** absolute retail dropship altitude and the provenance of the
existing one-cell altitude/50-tic flight policy. The supplied review's proposal
to use 70 pixels is not corroborated by executable instructions or a measured
retail trace and was not applied. Its claim that DROP.FIN offsets contain no
altitude was not independently established in this audit. Existing altitude
is preserved through common actor movement and whole-position effect copying.
The executable fingerprint at the top of this report is unchanged; no new
function address or binary offset was inferred from these source-level fixes.


## SPR direct-buffer loading audit (2026-09-09)

**Confirmed from the local native assets:** All 284 `data/DCOLONY/**/*.SPR`
files have an 8-byte header, 256 three-byte palette entries starting at byte 8,
and a cell-descriptor table starting at byte 776. Each descriptor has four
little-endian 16-bit words: width, height, displacement X, displacement Y.
The inspected files contain 9,730 cells. There are 42 files with flags `0x0001`
and 242 with flags `0x0081`.

For the raw files, pixel spans are consecutive `width * height` byte arrays.
For the compressed files, each cell starts with a 32-bit little-endian byte
length followed by that many skip/literal bytes. Negative signed command bytes
skip `-command` transparent pixels; nonnegative commands copy `command + 1`
bytes. Empty compressed cells retain the length prefix. Summed chunk lengths
fit the header payload field at offset 4; walking all descriptors and spans
ends exactly at EOF for every inspected file. No inspected run overruns its
source span or destination pixel count. Existing format provenance remains in
`REFERENCES.md` under the SPR viewer/parser references.

**Confirmed implementation redundancy, removed:** The loader formerly copied
every cell into a `JuiceCell`, assembled RGBA and index atlases, then extracted
those cells back into separate lumps/textures. Neither atlas was retained.
`SpriteNative`, `JuiceFile`, `JuiceCell`, their allocators/destructors, the
parallel frame/bounds/displacement/pivot arrays, and per-sheet translation
atlases are unnecessary. The replacement retains one file buffer while filling
final lump storage and converts one cell at a time for SDL. It also avoids
creating eight identical translations for cells with no indices in 138..143;
the renderer already falls back to the base texture for absent translations.
Failure cleanup now sees the allocated logical frame count immediately rather
than only after successful completion.

**Confirmed verification limits:** 282 files have identical pixel, palette,
placement, FIN metadata, and remapped output fingerprints before and after this
change. `INTRFACE/SCNE.SPR` (six cells, maximum width 640, maximum height 29) and
`SPRITES/CHAB.SPR` (29 cells, maximum width 607, maximum height 20) hit the existing
512-pixel cell-size limit in both loaders. That limit is an implementation
restriction, not a proven native format limit; this change preserves it.

**Unknown:** This audit does not establish that DC.EXE uses OS memory mapping.
The simplification uses `W_ReadFile` and direct views of that buffer, without
packed C casts or per-cell source ownership. No new executable instructions or
addresses were analyzed; the executable fingerprint at the top of this report
was reconfirmed unchanged. No FIN layout, palette rule, or placement formula was
retuned. See `docs/DC_ARCHITECTURE.md` for the reproducible catalog probe and
its fingerprint; `test_sprite_loading` independently checks raw/RLE fixtures,
empty cells, team translations, and rejected malformed spans.

## Sprite texture memory regression (2026-09-10)

**Confirmed engine allocation bug, not a retail behavior finding:** on HUMAN01,
temporary `OPEN_RTS_DEBUG_MEMORY` logging in `I_CreateTexture` counted more than
73,000 startup textures and 1,879,333,416 bytes of uploaded RGBA pixels by the
73,000th texture. `create_cell_textures` created a base texture for every loaded
SPR cell and eight more for every cell containing indices 138..143, including
animations, teams, and encyclopedia images never drawn. Renderer storage adds
to the pixel payload. This explains multi-gigabyte use without a per-tic leak.
The diagnostic logging was removed after verification.

`R_GetSpriteTexture` now creates and retains only requested cell/translation
textures. The loader owns decoded indexed cells, the SPR source palette and
ordinary index translation maps; world RMP palette data remains separate.
Frames, facings, FIN layers, anchors, and palette rules are unchanged. HUD,
fonts, shadows and world rendering all use the same cache, and `R_FreeSprite`
releases both source data and every created texture. This follows GZDoom's
`FHardwareTextureContainer` (pinned source linked in `REFERENCES.md`). The earlier
cell-at-a-time conversion described above is now deferred until drawing.

**Measured on macOS with SDL's dummy/software renderer:** the original
`4c61fe8` build's HUMAN01 screenshot run peaked at 2,696,141,888 bytes of memory
footprint; the fixed run peaked at 382,585,472 bytes. A sustained fixed run used
196,336 KiB RSS at 29 seconds and 204,128 KiB at 76 seconds. These are headless
measurements; they do not establish the exact Metal footprint or a universal
memory ceiling as additional animations and teams become visible.

**Confirmed preservation:** the 461-entry SPR/FIN catalog was byte-identical:
447 loadable entries matched the original build's pixel/translation, palette,
geometry and animation fingerprints. Both builds rejected the same 14 FIN
entries: ANIM, BUILDING, LIGHT1B, LIGHT1M, LIGHT2B, LIGHT2M, LIGHT3B, LIGHT3F,
LIGHT3M, LIGHT4B, LIGHT4F, LIGHT4M, LITE and TOP. Their rejection was not
investigated in this memory fix. The
HUMAN01 screenshots were byte-identical, SHA-1
`824e714d6402b2ea74e78502246716c056d93c0c`. This audit adds no new DC.EXE address,
native layout or timing claim; the executable fingerprint above is the existing
provenance, and no executable was reinterpreted for this fix.

Reproduce from the repository root (compare outputs against `4c61fe8`):

```sh
make -j8 all build/bin/tests/dark-colony/test_sprite_loading
rg --files data/DCOLONY | rg '\.(SPR|FIN)$' | sort > /private/tmp/dc-sprites.txt
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_loading /private/tmp/dc-sprites.txt
/usr/bin/time -l env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-memory.bmp
```

The sprite fixtures also check decoding without a renderer, allocation only on
first draw, cache reuse, all eight team colors, untranslatable-cell sharing,
invalid requests, and independence of the source and world palettes. Dark
Colony rendering/loader tests and all four game smoke checks pass. The broader
suite still has two failures reproduced on unmodified `4c61fe8` with the same
data: the Exploiter deployed-body assertion in `test_game_model_headless` and
the available-build-command assertion in `test_model_commands_dark-colony`.

## Direct FIN decoding regression check (2026-09-09)

**Confirmed by comparison with commit `c70a99c`:** the sprite loader can keep
FIN as one validated file buffer and decode commands directly into
`spritelayer_t` arrays owned by `spritedirection_t`. Allocated
`AnimationDependency`, `AnimationLabel`, `AnimationCommand`, and `AnimationFile`
representations are unnecessary. This is a loader implementation result, not a
new claim about DC.EXE's in-memory structures; the executable fingerprint above
is unchanged and no additional executable behavior was inferred.

The existing parser's file spans remain unchanged: an 8-byte header, 8-byte
dependency names, 20-byte labels (16-byte name followed by little-endian start
and end), 164-byte frame records, and 22-byte commands. Runtime C structures
have different widths and padding, so decoding reads those fields explicitly;
casting or reading the disk bytes wholesale into `spritelayer_t` would be wrong.
Labels and dependencies remain borrowed spans until the file buffer is freed.
Sprite layers own their decoded values. Normalize self-reference names to a
zero-padded `"."`; leaving bytes from the original name behind is unnecessary
and breaks byte-for-byte catalog comparison even though string comparisons
still see the same self reference.

**Verification:** `test_sprite_loading` catalog output matched `c70a99c` exactly
for all 461 local SPR/FIN paths: 389 successful loads and 72 unchanged failures.
The digest includes image pixels, palettes, translated texture pixels, cell
bounds and pivots, frame names, directional layers, and ticks. Some FIN paths
refer to absent same-stem SPR files; their existing load failures were preserved.
No missing-asset behavior or unknown animation semantics were filled in.

Reproduce by making a sorted manifest of `.SPR` and `.FIN` paths under
`data/DCOLONY`, then running both builds with:

```sh
rg --files --no-ignore data/DCOLONY | rg '\.(SPR|FIN)$' | sort > /private/tmp/spr-direct-manifest.txt
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_loading /private/tmp/spr-direct-manifest.txt
```

`test_fin_loading` additionally exercises fixed-width names, signed offsets,
layer ownership after freeing the file, frame bounds, truncated spans, invalid
part counts, and rejection of fields that do not fit runtime layer types.

## Native record views and sprite geometry (2026-09-09)

**Confirmed from native files and the existing extraction tool:** FIN word
`+0x02` counts 164-byte frame records. Word `+0x00` is `29` in the inspected
TRSC/EXPL files and is not their frame count. The previous runtime incorrectly
used that first word as a frame allocation count, then took the maximum with
SPR cell count. This truncated available FIN frame indices for large animations
and added empty placeholders to small sprites. The format/version interpretation
of the first word remains an inference; the extraction tool's `default_ticks`
name is not independent proof of a timing rule. This refactor does not apply
that word as a duration.

| Asset | SHA-256 | Native layout |
| --- | --- | --- |
| `SPRITES/TRSC.SPR` | `51092690d9700cecdcac5e7c53b7cffbd09cedcc582b509a9e16adc9f740d117` | 209 cells, 184,959 bytes |
| `SPRITES/EXPL.SPR` | `1eed4f57075ff91589caaba490079b58394ce9fad282a4a06648a1db8362a721` | 50 cells, 79,821 bytes |
| `ANIMATE/TRSC.FIN` | `eb94f6f3fff53b9f46f1540abf5287c11f83a7db7957d6288b2330b13e1f3b2a` | 472 frames; labels at 48, frames at 1,588, commands at 78,996; 596 commands |
| `ANIMATE/EXPL.FIN` | `6cd02d2153bf692155aaf31d73015eb7de89902ecccdc9a079af5a8a6ed2812c` | 232 frames; labels at 112, frames at 1,192, commands at 39,240; 392 commands |

**Correction to older terminology:** label start/end values index frame records,
not the flattened command array. Each frame's first word gives its part count;
the second gives its ticks. Summing preceding part counts locates its first
22-byte command. TRSC's 472 frame part counts sum to 596 commands; EXPL's 232
sum to 392. The new loader computes this relocation index once. The remaining
160 bytes of each frame are retained as unknown bytes, with no new semantic
interpretation.

**Implementation:** size- and offset-asserted native structures view the checked
file buffer directly. Header, descriptor, label, and command arrays are not
copied into intermediate decoded tables. Integer fields use explicit
little-endian conversion. SPR compressed lengths still use byte reads because
an odd-length preceding compressed stream need not preserve alignment. FIN
labels are collected into direction sequences once; repeated label-name
construction and prefix rescans of all preceding frame commands are removed.

Sprite-owned `spritecell_t` records hold source rectangles, native displacement,
visible bounds, and ground points. `spritelump_t` holds only indexed pixels and
texture resources. All game loaders and render/UI consumers use the same
separation. This is final sprite metadata, not the temporary duplicated arrays
removed in the earlier SPR loader audit.

Native SPR size/displacement and FIN offsets/ticks remain authoritative. Tight
opaque bounds for font/UI cropping, the aggregate canvas extent, and the
previously documented FIN-to-pivot coordinate conversion still require
calculation; those are not additional fields in the mapped records. Pivots now
visit the FIN command stream once per sheet. Empty cells still receive a
transparent minimum-size SDL backing texture. No native visual compensation
constant was added.

**Verification against `7311c76`:** all 461 local SPR/FIN paths were visited.
All 389 previously successful sheets have identical image/translation pixels,
cell geometry, indices, palettes, and canvas extents. All 14,971 animation-frame
records present in both versions match exactly. The 670 removed frame records
were all empty placeholders (catalog per-frame hash `6c9e8677411ce91f`). New frame
indices come from using the true FIN count. Removing the unsupported 512-pixel
cell cap admits `INTRFACE/SCNE.SPR` and `SPRITES/CHAB.SPR`, producing 391 successful
loads and 70 unchanged failures. The earlier audit's 512-pixel limitation is
superseded by checked native spans. The before/after Dark Colony headless BMP
screenshots are byte-identical.

Reproduce loading and layout checks with `make`, `make test-layout`, and
`SDL_VIDEODRIVER=dummy make test-dark-colony`. `test_fin_loading` checks that
record pointers borrow the file at their actual offsets and that frame command
pointers are relocated correctly. `test_sprite_definitions` asserts TRSC's 472
and EXPL's 232 frame counts alongside existing facing and multipart assertions.
`test_sprite_loading` includes a successful 640-pixel-wide native cell fixture
and its catalog mode can inspect every SPR/FIN path as documented above.
No additional DC.EXE instructions were interpreted; its fingerprint at the top
of this report and the existing anchor evidence remain the applicable reference.

## Sprite path and temporary-string cleanup (2026-09-09)

**Confirmed regression result:** replacing the verbose path assembly with
`M_va`, one shared companion-path transformation, bounded stem/dependency
formatting, and shorter sequence parsing preserves all 461 SPR/FIN catalog
results from `ad06099` exactly (391 successful loads, 70 existing failures).
The catalog covers pixels, palettes, translations, geometry, and animation
metadata. The Dark Colony before/after headless BMP screenshots are also
byte-identical. No native layout, placement formula, timing, or executable
interpretation changed; the existing executable fingerprint remains applicable.

Temporary format results are used immediately or copied into owned names before
recursive dependency loading. The sprite stem remains a small local string
while sequence parsing rotates through temporary buffers. `test_temp_strings`
checks nested formatting, the promised lifetime, and overflow rejection;
`test_sprite_loading` catalog mode and headless `--screenshot` reproduce the
asset/render comparison using the commands above.

The subsequent companion-path cleanup removes the generic transformation
helper entirely. `load_sprite` copies the input into temporary storage, checks
its immediate asset directory and suffix, and swaps the equal-length
`ANIMATE/`/`SPRITES/` and `.FIN`/`.SPR` strings in place. All 461 catalog outcomes
still match `81f043a` exactly; this changes no asset interpretation.


## Sprite bounds and frame-local rotations (2026-09-09)

**Correction to the direct-record loader audit:** tight opaque bounds are an
open-rts cropping policy, not required SPR metadata. The earlier statement that
they "still require calculation" described existing consumers, not a native
requirement. At the user's request, DC now uses the full SPR cell rectangle for
bounds and its bottom center as the fallback anchor. FIN-derived anchors remain
unchanged. Empty native cells retain the existing transparent 1x1 SDL backing.
Font advances and UI cropping now include authored transparent margins.

**Confirmed source comparison:** local Doom `r_defs.h` and `r_things.c` put
rotation behavior on individual frames, not on sprite definitions (fingerprints
and upstream provenance in REFERENCES.md). open-rts now follows that ownership,
using a count instead of Doom's boolean to support 1 through 32 directions.
The former DC action loop overwrote a shared sheet count; raw single-direction
frames on that sheet could consequently select empty direction slots.

Runtime direction slots start at north and increase counterclockwise. DC FIN's
south-zero clockwise slots are permuted once during loading:
`(count / 2 - source_slot + count) % count` for its 8/16-direction sequences.
KKND and 7th Legion reverse their north-zero clockwise slots; Dark Reign already
uses the runtime ordering. At exact half-sector boundaries the common
counterclockwise quantizer now chooses the counterclockwise neighbor, including
for formerly clockwise tables. No per-sheet angle origin or winding is retained.

**Scope/unknown:** this is an engine representation change, not a new DC.EXE
finding; no executable was inspected and no new retail geometry rule is claimed.
The DC headless screenshot was inspected for loading/rendering integrity, not
as proof of pixel equivalence to retail. Native size/displacement and FIN command
offsets are still preserved.

Reproduce with `env SDL_VIDEODRIVER=dummy make test-dark-colony test-layout`.
Focused `test_sprite_loading` covers transparent margins;
`test_sprite_definitions` checks normalized Trooper/Exploiter layers and mixed
one-/32-direction frames. Build and all four game smoke checks pass.
The full suite's build-command, muzzle-flash, sprite-catalog, and initial-state
failures also reproduce on the untouched parent checkout.

## Resolve FIN actions by their own names (2026-09-09)

**Confirmed from DC.EXE instructions:** the executable matches the SHA-256 at
the top of this report. Unit setup `0x004385f8`, at `0x0043895f..0x00438983`,
passes `STAND` (`0x0047182c`) to animation-set allocation `0x00423ee8` and
direction lookup `0x00423a50`. MOVE uses the same path immediately before it.
The allocator reserves a 160-byte set (32 pointer slots and a 32-byte name),
with an 800-set bound; it does not resolve aliases.

`0x00423a50` concatenates the supplied unit and action names with `%s%s`
at `0x00423acb..0x00423add`. For its 16 input slots it appends direction
`(12 - slot + 16) & 15` using `%s%d` at `0x00423ae7..0x00423b12`, then calls
name lookup `0x00422f24`. There is no unit-name branch or SHUF substitution.
It rejects a set with no matching labels. At `0x00423b98..0x00423bbe` it fills
32 output slots from those same results, trying offsets from `0x00474500`:
`0, +1, -1, +2, -2, ..., +15, -15, +16`. The candidate input index is
`((output_slot + offset + 32) & 31) / 2`. This confirms nearest available
angles within the requested action, not merging different action names.

**Confirmed native assets:** EXPL.FIN's labels start at byte 112, frame records
at 1192, and commands at 39240 (fingerprint above). Its STAND labels have only
even suffixes: suffixes `0,14,12,10,8,6,4,2` point to frames
`0,2,4,6,8,10,12,14`. Their body lumps are `0,2,4,6,8,6,4,2`; the final three
are flipped. Odd SHUF labels point to the intervening single frames.
Even MOVE labels span two frames each in `16..31`; odd MOVE labels span one
frame each in `102..109`. `EXPLMOVE1` at frame 109 draws lump 1, flipped, at
`(-28,23)`. The eight `NONAME` records in the inspected first frame's 160
auxiliary bytes supply no STAND/SHUF alias; their broader purpose stays unknown.
ANIM.DAT is a newline-delimited FIN filename index, not an action mapping.

TRSC, ORTU, SLUG, and TURR likewise contain even STAND and odd SHUF labels.
Their presence alone does not establish that native STAND selects SHUF.
Additional inspected file fingerprints and label-table offsets:

| File under `data/DCOLONY/` | SHA-256 | Labels at byte |
| --- | --- | --- |
| `ANIM.DAT` | `20e9cf988ed833236ca0687601ab32a2adeaae0d885b39a7507321166bdba3d0` | n/a |
| `ANIMATE/ORTU.FIN` | `410a683cfbafcc28cb2f6d6e569da8b5e595114692c4b92f65ccd79052ddd387` | 56 |
| `ANIMATE/SLUG.FIN` | `f1b813f0607aab425b57011f19f16110d8c5b33179691d08dd4b9558afb87d6b` | 72 |
| `ANIMATE/TURR.FIN` | `f0f25f1ae13cfcd6b53e3cdcae2e5efaca09e9e8290eb173bb8ce98a93d3a210` | 112 |

TRSC's fingerprint and label offset are recorded above. Each label is 20
bytes, with the 16-byte name followed by the inclusive start/end frame range.

**Correction after user clarification:** the user explicitly requires sixteen
stationary poses for smooth turning before travel, and eight animated travel
directions. The native literal STAND lookup alone does not establish the full
stationary/turning selection path. My initial proposal to reduce standing to
eight poses would have broken this behavior and was discarded.

The loader collects STAND, SHUF, and MOVE separately, then fills missing
stationary facings from SHUF. When MOVE direction zero contains an animated
range, its single-frame directional ranges are excluded from travel. These
are shared presentation rules based on names/ranges, with no EXPL-name branch
or new timing constants. The raw FIN records and raw SPR cells are unchanged.
For EXPL the result is sixteen stationary rotations and eight travel rotations.
"SHUF" plausibly abbreviates "shuffle"; this interpretation and its native
turning purpose remain inferred, not confirmed by the inspected instructions.

**Implementation scope/unknown:** the stationary/travel grouping above is the
user-requested open-rts behavior. It does not port the native 32-slot fallback
table or establish its exact angle/tie
equivalence to the common renderer's existing 8/16-slot quantizer. Native use
of SHUF outside this STAND setup remains unknown. Sparse actions lacking the
loader's complete eight/sixteen direction sets remain a separate limitation.

The generator's `f16_fin_state` also discarded fifteen calculated rotations
through the no-op `write_rotations`. It now computes only the direction-zero
fallback still consumed by `fin_logical_frame`, and no longer accepts an odd
action alias. Removing that fallback as well changed death states whose labels
lack direction zero; the fallback was retained and before/after generated
`info.c` and `info.h` match byte-for-byte. Checked-in state tables and Reaper
movement timing were not regenerated or changed.

Reproduce native evidence with:

```sh
r2 -q -e bin.cache=true -c 'pD 41 @ 0x43895f' \
  -c 'af @ 0x423a50' -c 'pdf @ 0x423a50' \
  -c 'af @ 0x423ee8' -c 'pdf @ 0x423ee8' \
  -c 'pxw 128 @ 0x474500' -c q data/DCOLONY/DC.EXE
make dc-fin-extract
build/dc_fin_extract data/DCOLONY/ANIMATE/EXPL.FIN /private/tmp/expl-actions.json
```

Temporary `OPEN_RTS_DEBUG_FIN` logging exposed the literal label ranges and
the intermediate eight-standing/sixteen-MOVE implementation, which was rejected
after the user clarified stationary turning. Logging was removed after use.
`test_sprite_definitions` checks all sixteen standing lumps/flips and both
phases of the eight travel directions. `test_flow_field_movement` checks that
EXPL remains stationary in its standing state through intermediate facings
before selecting RUN and translating. `test-layout` separately checks the
native eight STAND/sixteen MOVE labels and preserves Reaper timing checks.

**Additional bounded trace:** `0x00422f24` builds a name and queries the lookup
at `0x00422dc0`; no alias was established there. Searches of GAMESTAT.TXT
confirmed EXPL as the unit stem but established no shuffle-selection field.
The decompiler's `0x004384b4` inspects additional action sets; no conclusion
about their semantics is drawn without instruction/caller verification.
The existing `P_Ticker` already turns in place, keeps the standing state while
turning, and enters the run state on translation; simulation timing was left
unchanged.

**Verification:** `make`, headless DC `--check`, FIN/sprite loading and definition
tests, the turn-before-travel test, dropship test, and `make test-layout` pass.
The 461-entry SPR/FIN catalog retains 391 successful loads and the same 70
failures. 409 complete catalog fingerprints are identical; 52 change under
the shared stationary/travel grouping (the SPR and FIN paths for AIRD, ATRIL,
BARR, BEON, DROA, ENGI, EXPL, GRAY, GRUB, LUNA, MAKT, ORTU, PSYC, REAP, RNAT,
SALY, SARG, SCGM, SHRI, SLOM, SLUG, SPID, TRSC, TURR, XENO, and ZISP).
This explicitly affects every applicable FIN, not only EXPL. The HUMAN01
headless BMP is byte-identical to the parent and was visually inspected for
rendering integrity; it does not exercise every changed stationary pose.
The full DC suite retains the three previously documented muzzle-effect,
sprite-catalog, and initial-state failures. Tags were regenerated and
`git diff --check` passed.


## Build sprite definitions directly from FIN labels (2026-09-09)

**Confirmed source architecture:** Doom's `info.c` supplies sprite names and
state sprite/frame IDs. `R_InitSpriteDefs` in `r_things.c` constructs the runtime
frame/rotation table from lump suffixes; it does not classify animation actions.
`R_ProjectSprite` indexes the loaded table by sprite ID and frame. Local source
provenance and hashes are recorded in `REFERENCES.md`.

**Implementation:** Dark Colony now loads every FIN timeline frame, including
unlabelled frames, arbitrary action names, and frames containing only external
sprite layers. Raw SPR cells occupy indices `[0, numlumps)`; FIN frame `f` occupies
`numlumps + f`. This separates raw-cell state references from timeline references.
The generator emits the latter indices in states, without duplicating native
frame/rotation tables in `info.c`. `sprnames[]` stems resolve first to
`ANIMATE/{stem}.FIN`, with SPR fallback. UI and encyclopedia names retain their
relative paths to distinguish files with identical stems. The cache binds these
names once to an array indexed by state sprite ID; sheets retain their existing
single owner.

The loader groups labels by their literal prefix and numeric direction suffix.
Complete sixteen-direction groups use sixteen rotations; complete even-direction
groups use eight. Shorter directional ranges hold their final frame. All other
frames remain addressable individually. Sparse directional fallback remains an
unimplemented part of the native action lookup, not a reason to discard frames.

**Historical correction, superseded by “Stationary shuffle versus animated
travel” below:** no STAND/SHUF merging or MOVE
singleton filtering remains in the loader. The user's latest requirement is
general: use every authored facing, without unit-name or action-name exceptions.
STAND and SHUF remain distinct native labels. This means the earlier combined
sixteen-pose standing definition is no longer installed automatically. Choosing
between such actions for turning belongs in state/action code; the native
selection path remains unknown. Loading data does not establish that selection
behavior. No new DC.EXE behavior is claimed here.

**Confirmed asset evidence:** direction ranges can differ in length, for example
BARRMOVE0 has thirteen frames, BARRMOVE14 seven, and BARRMOVE12 eight. Requiring
equal lengths would incorrectly discard rotations. These are label-table range
words (20-byte labels after the 8-byte header and dependency records). Existing
asset fingerprints apply. Raw SPR cells, palette translations, anchors, and
pixels are unaffected by the new frame-index domain. A comparison using the
existing sprite catalog fingerprint through the cell/texture pass (before hashing
frame definitions) matches all 461 SPR/FIN paths: 391 successful loads and the
same 70 failures. Reproduce by running that pixel/placement portion of
`test_sprite_loading` against the parent and current loader.

**Reproduction/verification:** `test_sprite_definitions` loads a temporary FIN
whose MOVE labels are renamed to an unrelated WAVE prefix, checks its rotations,
and compares every nondirectional FIN frame's layers/ticks to the native decoder.
It also checks sixteen authored directions with unequal ranges, multipart layers,
raw-cell separation, ownership, and direct sprite-ID lookup. `test-layout` checks
native ranges and Reaper's `{4,3,3,4,1,3,3,1}` movement timing. The complete build,
focused sprite/FIN tests, and turn-before-travel simulation test pass. The HUMAN01
headless screenshot matches the parent byte-for-byte; this is a starting-scene
check, not coverage of every action. The complete DC suite still has its existing
muzzle-effect, obsolete sprite-catalog text expectation, and initial-state failures.


### Separate UI image storage

The gameplay registry is now generated only from `SPRITES/`. The 94 cursor,
encyclopedia, and interface SPR entries no longer receive gameplay sprite IDs.
They load by relative path into a separate owned UI cache discovered from those
three directories. `INTRFACE/CLIENT.SPR` remains a UI image even when its selection
marker is drawn over a world unit; its selection metadata now names the image
path. Sidebar rendering reads the same UI cache. This supersedes the preceding
implementation's inclusion of directory-qualified UI names in `sprnames[]`.
No native animation or pixel-format interpretation changes here.

Verification: the build, sprite storage/selection-marker tests, FIN tests, and
Reaper layout/timing checks pass. The HUMAN01 headless BMP is byte-identical to
the parent. The obsolete catalog-text assertion was replaced with registry
checks; the headless model test now reaches its troop-count assertion, which
also fails on the parent when the obsolete catalog assertion is bypassed.
The full suite retains the muzzle-effect and initial-state failures as well.

## Reaper death effect chains still use raw SPR cells (2026-09-09)

**Confirmed native asset:** `ANIMATE/REAP.FIN` SHA-256
`44d1e85d5a28bca0ca3e45b5bc8032544f16e1dc04fdfd655c3d70ec15ab540b`.
It contains 281 frames, 61 labels and 11 dependencies. Labels begin at byte 96,
frame records at 1,316, and the 364 draw commands at 47,400. No executable was
examined for this finding; it establishes asset content and current engine
behavior, not retail action selection.

| Label | Label byte offset | Inclusive FIN frames |
|---|---:|---:|
| `REAPDIEA10` | 816 | 130–143 |
| `REAPDIEA2` | 836 | 144–158 |
| `REAPDIEA14` | 1,276 | 228–254 |
| `REAPDIEA6` | 1,296 | 255–280 |

**Confirmed:** `REAPDIEA14` contains BLAM cells 0–17 in FIN frames 229–246,
with layer 5, flags 0, and offset `(-147,-7)`. `REAPDIEA6` contains BLAM cells
0–11 and 13–17 in FIN frames 256–272, with layer 5 and flags 1 (horizontal
flip). Its offsets vary, e.g. cell 0 uses `(-23,3)`, cell 11 `(-20,3)`, and
cell 13 `(-25,3)`. Command 345 at byte 54,990 contains cell 11; command 347
at byte 55,034 contains cell 13. The missing cell 12 and flip are authored
data, not generator mistakes. Each BLAM command shares its FIN frame with
the Reaper body. The opening frames 228/255 have tick word 100; the BLAM
frames have tick word 0; later body-only frames have tick word 250.

**Confirmed implementation limitation:** `write_fin_label_effect_chain()`
flattens those external commands into `S_REAP_DIEA14_FX*` and
`S_REAP_DIEA6_FX*`, retaining cell/flip but dropping command offsets and frame
boundaries and assigning a constant two simulation tics per effect state.
`A_DC_ReaperDeath()` spawns the chain at the unit position. This is legacy
raw-SPR presentation, not a faithful representation of the multipart timeline.

**Correction to the general FIN migration description above:** loading all FIN
frames does not mean every state references them. `fin_logical_frame()` looks
for `REAPDIEA0`, which does not exist, and returns raw-cell fallbacks. Temporary
`OPEN_RTS_DEBUG_FIN_STATE` logging confirmed death steps 0/1 use cells 61/62,
then later steps hold cell 97. The runtime loader retains the native multipart
frames, but the death states do not select them. Thus the separate effect chain
is still live; deleting it alone would remove the explosion.

**Unknown:** retail selection among these four sparse death directions. The
generator and death action use a nearest-direction search; that is current
engine behavior, not verified DC.EXE evidence. A complete replacement must
resolve native action selection and reference the combined FIN timeline before
removing the separate chain. The constant rename preserves current behavior.

Reproduce the asset evidence and generated raw-cell references:

```sh
make build/dc_fin_extract build/dc_info_gen
build/dc_fin_extract data/DCOLONY/ANIMATE/REAP.FIN /private/tmp/reap-death.json
build/dc_info_gen data/DCOLONY /private/tmp/dc-info.h /private/tmp/dc-info.c
rg 'REAPDIEA|sprite_frame|ticks' /private/tmp/reap-death.json
rg 'S_REAP_DIE|SPR_BLAM' /private/tmp/dc-info.c
```

**Rename verification:** regenerating `info.c`/`info.h` matches the previous
tables exactly after substituting `SPR_DC_`/`S_DC_`/`MT_DC_` with
`SPR_`/`S_`/`MT_`; all C/header diffs are identifier substitutions only.
`make`, `make tags`, headless `make test-layout`, and
`env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check` pass. The full
headless DC suite retains its three previously recorded failures: visible
muzzle effect, Human01 initial Trooper force, and spawn-state action invocation.

### Replace synthetic FX states with complete Reaper death timelines

**Correction/implementation:** `_FX1`, `_FX2`, etc. were generator-created state
names, never FIN labels. The user requested their removal. The generator now
emits one state per native FIN frame for each of `REAPDIEA14`, `REAPDIEA10`,
`REAPDIEA6`, and `REAPDIEA2`, followed by a corpse state using that timeline's
final frame. These states reference `REAP.SPR` cell count + FIN frame index;
the existing loader supplies all body and BLAM layers, offsets, remaps,
intensities, and flips together. There is no generated BLAM-only death chain,
external-command flattening, or separate `P_SpawnEffect()` call. The obsolete
`mobjtype_t.death_effect_action` hook, whose sole user was Reaper, is removed.

`A_DC_ReaperDeath` now clears live-unit traits and enters the selected complete
timeline. The preexisting nearest-direction/tie choice is retained explicitly
in action code, not moved into the loader or presented as newly verified retail
behavior. For engine direction codes 0–15 it selects suffixes
`{2,14,14,14,14,10,10,10,10,6,6,6,6,2,2,2}`. Native sparse-direction selection
remains unknown; no new DC.EXE investigation is claimed.

**Timing correction:** the synthetic death body/effect states previously used
fixed three/two-tic delays. Complete death frames now reuse the existing FIN
production-timeline conversion, including cumulative 19 Hz to 30 Hz boundaries.
The native conversion (`0` becomes `15`, then `((ticks + 3) * 19) / 100`) is
documented with instruction addresses in `REFERENCES.md` under Reaper movement
timing. The opening tick word 100 in A14/A6 becomes 19 native ticks / 30 engine
tics before BLAM appears. A14's later body frames include tick words **200 and
250**, correcting the preceding abbreviated description of them as 250.
The full timelines sum to 427/204/454/252 native ticks for A14/A10/A6/A2,
or 674/322/717/398 engine tics. Reaper movement timing remains unchanged.

**Verification:** `test_reaper_death` drives the actual death action and state
thinker for all sixteen engine directions. For every visited frame it checks
the FIN frame index and decoded layers, including offsets, flip, remap,
intensity, and layer order. It verifies the opening delay, total duration,
18/0/17/0 BLAM-bearing frames, no separate effects, and the final corpse frame.
Temporary `OPEN_RTS_DEBUG_REAPER_FIN` logging confirmed these values and was
removed afterward. Run headlessly:

```sh
make build/bin/tests/dark-colony/test_reaper_death
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_reaper_death
```

Every generated state outside Reaper death matches the parent by state name.
The build, Reaper layout/timing test, and headless DC smoke check pass. The
HUMAN01 screenshot was inspected and remains byte-identical to the parent;
death coverage comes from the focused test, not that starting-scene image.
The complete DC suite retains only the three previously recorded failures
(muzzle effect, initial Trooper force, and spawn-state action invocation).

## Audit custom attack and death actions against Doom (2026-09-09)

**Confirmed engine behavior, not new DC.EXE evidence:**
`A_DC_TrooperAttackStart` only used `rand() & 1` to choose between the six-state
FIREA and four-state FIREB attack chains. It did not initialize combat or fix
SPR decoding. The retail condition for choosing those animations remains
**unknown**. At the user's request to simplify state actions, Trooper now enters
`S_TRSC_ATK1` directly through `missilestate`; the selector and unreachable
ATKB states are removed from the generator. This intentionally removes the
unverified random variation, including its earlier damage frame and shorter
cycle. The loader still loads all FIN frames, including FIREB.

The local Doom reference enters `S_POSS_ATK1` through `missilestate`, faces its
target there, and fires `A_PosAttack` on `S_POSS_ATK2` (`reference/DOOM/info.c`).
Its `P_KillMobj` clears live-object flags before entering the death chain
(`reference/DOOM/p_inter.c`). Doom's later `A_Fall` clears `MF_SOLID`
(`reference/DOOM/p_enemy.c`); our `A_DC_Fall` instead duplicated the kill
branch's selection, movement and combat cleanup. That action is removed, with
its remaining attack/harvest resets consolidated in `P_Attack`'s lethal-damage
branch. Reaper's action now only selects the complete FIN timeline; its existing
sixteen-direction mapping and all frame timings remain unchanged.

**Disproven cleanup hypothesis:** neither remaining action is dead SPR code.
`A_DC_ReaperDeath` still selects four timelines of different lengths; replacing
it with a single death chain would lose authored frames. `A_DC_Corpse` still
copies the final visual into map decorations and releases the live-object slot.
Doom retains an object in a final `tics = -1` state, but our current
`MAXMOBJS == 128` array is also the storage used by production and reinforcements.
Retaining every corpse there would eventually block spawning. Keep the explicit
corpse handoff until object storage/lifetime changes; only its redundant momentum
reset is removed. This is an engine storage constraint, not a retail corpse rule.

**Verification:** `test_actor_lifecycle` checks direct Trooper attack entry,
damage after two windup frames, one shot per cycle, lethal cleanup for all nine
unit death chains, final corpse frame preservation, and slot release.
`test_reaper_death` now starts death through actual lethal damage and still checks
all sixteen facings against the complete FIN frames and native timing evidence
above. Temporary `OPEN_RTS_DEBUG_ACTION_CLEANUP` logging confirmed state, frame,
tics, health and trait transitions and was removed after verification. Reproduce:

```sh
make build/bin/tests/dark-colony/test_actor_lifecycle build/bin/tests/dark-colony/test_reaper_death
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_actor_lifecycle
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_reaper_death
env SDL_VIDEODRIVER=dummy make test-layout
```

The full build, generator reproducibility check, layout test (including Reaper
movement timing `{4,3,3,4,1,3,3,1}`), and all four game smoke checks pass.
The complete DC suite retains the same three failures observed before this
change: muzzle-effect expectations, Human01 initial Trooper force, and
spawn-state action expectations. No new suite failure was introduced.

## FIN layer flags and Doom misc fields (2026-09-09)

**Confirmed assets:** the BLAZ commands in TRSC/GRAY/REAP FIN carry flags **0**
and selector/layer **3**. The engine's `RTS_FRAME_ADDITIVE` (bit 1) and
`RTS_FRAME_TINT_YELLOW` (bit 2) were not native FIN flag values. The generator
invented those bits for three standalone muzzle states, and the renderer also
injected them whenever a FIN command selected layer 3.

| FIN | BLAZ command count | First BLAZ command byte offset | First command: cell, offset, remap, intensity, selector, flags |
|---|---:|---:|---|
| `TRSC.FIN` | 47 | 80,998 | `0, (-24,25), 0, 16, 3, 0` |
| `GRAY.FIN` | 49 | 77,298 | `0, (-24,24), 0, 16, 3, 0` |
| `REAP.FIN` | 24 | 50,942 | `0, (-23,26), 0, 16, 3, 0` |

TRSC and REAP hashes are recorded above. GRAY.FIN SHA-256 is
`077887b708009109740a518bf8cff9c547a21145617dbf5dde575342fe5a641a`;
its label/frame/command tables begin at bytes 56/1,716/75,516. Reproduce with
`build/dc_fin_extract data/DCOLONY/ANIMATE/GRAY.FIN /private/tmp/gray-flags.json`
(substitute TRSC/REAP to inspect those files).

**Disproven hypothesis:** the old additive-yellow constants are already encoded
as FIN flag bits. Selector metadata is native; the forced
SDL additive blend, RGB multiplier `(255,236,72)`, and alpha 230 were engine
approximations. The exact native selector-3 blend remains **unknown** in this
investigation. No new executable was examined, and no replacement blend formula
is claimed. The existing indexed blend path still uses the native selector and
available lookup table. Unsupported selectors receive ordinary sprite drawing.

**Implementation:** first disabled `state.misc2` rendering overrides and tested
that they were ignored, then removed the field, the three generated muzzle
states, their extraction/emission helpers, `mobjinfo.muzzleflash`, and the unused
actor muzzle sprite ID. FIN layers now supply their own flags, remap (including
same-sheet body layers), and intensity. The renderer no longer inherits actor
render flags into those commands or injects additive/yellow flags for selector
3. Both artificial constants and their SDL tint/blend handling are deleted.

**Doom comparison:** `P_SetPsprite` uses its two misc fields as optional player
weapon X/Y coordinates, gated by nonzero `misc1`; see the source hashes in
`REFERENCES.md`. Our `misc1` was unrelated gameplay metadata. It is retained as
`state.group`: movement/attack groups protect animation transitions, attack
group changes feed model events, and production group 6 bounds build chains.
FIN presentation data does not replace these simulation decisions. Remaining
generated state columns are sprite, frame, tics, action, nextstate, and group.

**Focused verification:** `test_sprite_layer_rendering` renders a two-pixel
fixture through the world renderer. Selector 3 preserves the source colors;
setting every actor render flag and conflicting actor remap/intensity leaves
the pixels unchanged. Native layer flip, remap, and intensity change pixels
as expected. Before deleting `misc2`, temporary `OPEN_RTS_DEBUG_STATE_FLAGS`
logging confirmed the old value 6 was ignored; the same pixel checks pass after
removal. The diagnostics were then removed. Run:

```sh
make build/bin/tests/dark-colony/test_sprite_layer_rendering
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_layer_rendering
```

All retained generated states have identical sprite/frame/timing/action/next
state/group values to the parent. Their removed flag columns were all zero;
only the three deleted muzzle states had nonzero overrides.
Generator output is reproducible; the build, tags, layout test, FIN/sprite
tests, Reaper death test, and headless DC smoke check pass. The HUMAN01
screenshot was inspected and is byte-identical to the parent. The full DC
suite retains its three documented muzzle-effect, initial-force, and
spawn-state-action failures. The generator also builds without its former
unused-muzzle-helper warnings.


## DROP FIN sequences and ordinary objects (2026-09-09)

**Confirmed asset evidence:** `ANIM.DAT` lines 32–34 load `drop.fin`,
`drop3.fin`, and `drop4.fin`. They do not list `drop2.fin`. Its SHA-256 is
`20e9cf988ed833236ca0687601ab32a2adeaae0d885b39a7507321166bdba3d0`.
The following hashes identify the inspected `ANIMATE/` files:

| File | SHA-256 | Frames / labels / draw commands |
|---|---|---|
| DROP.FIN | `66e8da41ff0a47229c1a33db4aae9e7f37307ec943f5bbd860acc832b07fc433` | 136 / 10 / 1307 |
| DROP2.FIN | `8ef09745fd963539295977e93e8fa91e701d9d731068c4a088826f3ca6a85a9b` | 178 / 11 / 1744 |
| DROP3.FIN | `be48d8c46444ee491e02462545ecb2153dafc63cd90fe58f2542f11f1b47d5f6` | 37 / 1 / 150 |
| DROP4.FIN | `3425eb26d3a47e571989feb82b1a1790d4fb41111f9cc90c0b7e75f63f9f1502` | 59 / 7 / 155 |
| DROA.FIN | `b41cf50cd59d8858d6f00d2777992f6ba0c6817496984177b73206a0a012848f` | 84 / 35 / — |

DROP's complete label ranges (inclusive, zero based) are `DROPTWO` 0–9,
`SCNCPOOPBUILD` 10–51, `SCNCBUILD` 52–57, `NOTDROP` 58–65, `GLINTER` 66–71,
`DROPSTAND0` 72–81, `RIGHTSPOTDROP` 82, `START` 83, `DROPMOVE0` 84–93,
`SCNCPODBUILD0` 94–135. Raw frame ticks are zero except within `GLINTER`,
which also contains 6 and 40.

DROP2's first five ranges have the same draw commands as DROP (its first label
is named `DROP2`). `DROPSTAND0`, `RIGHTSPOTDROP`, `START`, `DROPMOVE0`, and
`SCNCPODBUILD0` differ; it also has `TAKE2` 136–177. **Disproven:** DROP2 is
not simply an identical copy or the next flight phase. Its absence from the
native manifest establishes no reason to substitute its alternative sequences;
its original use, if any, remains **unknown**.

DROP3 contains `SCNCPOD2BUILD0` 0–36. DROP4 contains `ROBOPOD2BUILD0` 0–22,
`RIGHTROBOSPOT` 23–28, `SP1` 29–31, `SP2` 32–35, `SP3` 36–40, `GL1` 41–47,
and `KFIRO` 48–58. There are no matching DROP3.SPR/DROP4.SPR files: these are
FIN composites of other sprites. DROP3 depends on GLIT, HITA, HITC, HITE,
HITF, HITG, HITT, HUBU. The normal sprite loader now accepts such FIN-only
sources, loads every native frame, and resolves each layer's actual SPR source.
No asset-name exception or extra generated layer table is required.

DROA instead contains 16-direction STAND/MOVE ranges at frames 0–47, BLOODA
48–54, BLOODB 55–61, and DIE 62–83. **Disproven:** it is not a later human
DROP phase. This audit does not establish its original gameplay identity.

**Confirmed composition:** HUBU `SCNCPODSTAND0` (frame 22) draws HUBU cell 6
at (10,14). `SCNCPOD2STAND0` (24–25) adds HUBU 17 at (10,-36) and GLIT 13 at
(-79,-101). `ROBOPOD2STAND0` (68–87) contains HUBU 8 at (-10,-36), HUBU 10 at
(-10,-85), and BIGC layers. DROP's final `SCNCPODBUILD0` frame contains the
same HUBU 6 at (10,14), plus ship/glint/dust parts. DROP3's final build frame
contains HUBU 6 at (10,14), HUBU 17 at (10,-36), and HITA 6 at (-38,-29).
DROP4's final build frame contains HUBU 8 at (-10,-36), HUBU 10 at (-11,-85),
and GLIT 9 at (8,-141). The one-pixel difference in the last HUBU 10 placement
is native; no compensating offset was added.

**Confirmed executable timing:** same DC.EXE fingerprint as the report header:
SHA-256 `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
566272 bytes, PE32 base 0x400000, timestamp August 11, 1997. In the FIN loader,
0x423544 tests the frame word at +2; 0x42354b substitutes 15 for zero.
0x423563–0x42358f computes `((ticks + 3) * 19) / 100`. The focused disassembly
confirms 19; the broad decompiler's apparent multiply by 15 is incorrect.
The existing generator converts cumulative native 19 Hz boundaries to 30 Hz
rather than rounding every frame independently. Complete cycles now take:
DROPMOVE0 47 tics, DROPTWO 47, SCNCPODBUILD0 199, SCNCPOD2BUILD0 175,
ROBOPOD2BUILD0 109. The 0x4230ac loader opens `animate/%s` (string 0x46fad4)
in binary mode; this does not prove which gameplay callers select a label.

**Implementation correction, not newly verified retail gameplay:** normal
`MT_DROPSHIP` objects now own their copied cargo in `mobj_t.drop`. There is no
DropshipSystem, private array, animation clock, thinker callback, or borrowed
effect pointer. Native MOVE states call `A_DC_Fly` on entry, moving by speed
multiplied by the state's duration, in the same state-entry movement pattern
as Doom's `A_Chase` calling `P_Move` (`reference/DOOM/p_enemy.c:672,765`).
Arrival enters the native unload chain; its zero-tic release state calls
`A_DC_Drop`, which spawns cargo or retries if the common object array is full.
Departure ends at S_NULL and common compaction removes the ship. Compaction
also retains objects appended by state actions. Only mobile, order-driven
objects have their movement states switched automatically by the shared ticker.
The existing Dropship Link type (map type 89, CENT sprite) is now separate from
the flying ship instead of inheriting its flight states and altitude.

**Historical engine movement correction, 2026-09-09.** The current
[native turn implementation](DC_DROPSHIP_ANIMATION.md#runtime-phase-ownership)
supersedes this earlier per-tic movement experiment.
The state-entry movement described above is superseded. Diagnostic logging
confirmed that `A_DC_Fly` applied 4–5 tics of displacement every 133–167 ms,
producing visibly stepped flight. Dropships now have `MF_MOBILE | MF_FLY` and
receive ordinary `P_MoveUnitTo` orders for approach, repositioning after each
release, and departure. The shared `P_MobjThinker` movement advances each tic,
independently of FIN frame timing, as Doom's thinker separates momentum movement
from state timing (`reference/DOOM/p_mobj.c`, `P_MobjThinker`). Flying orders go
directly to their goal and bypass ground pathing, crowd arrival, and ground
separation. Arrival enters the unload spawnstate; `A_DC_Arrive` removes an empty
ship through `S_NULL` and deferred thinker removal. `A_DC_Fly` and its otherwise
unused `P_MoveMobjToward` helper are deleted. Native animation timing is unchanged.
Reproduce with `env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_dropship`:
it checks per-tic displacement, movement within a single animation frame, delivery,
departure, and the requested 50 px altitude.

The old renderer decomposed a FIN into a capped 16-frame/24-part table,
spawned effects per part, reset their ages each tick, and forced team remap on
all layers. Those paths and `w_drop.c/.h` are deleted. The normal object
renderer uses all native FIN offsets, selectors, flags, remap, and intensity.
The fixed 50-tic approach/reposition/depart clocks and distance-derived speed
overrides are removed. Movement now stops when it reaches the goal.

**Requested engine integration:** building products 20, 21, and 19 enter the
SCNCPODBUILD0, SCNCPOD2BUILD0, and ROBOPOD2BUILD0 chains respectively, then
transition to their matching HUBU stand sequences. Product placement and build
availability still follow the existing engine production model. **Inferred:**
matching native names and final body layers support these handoffs. **Unknown:**
the exact retail label-selection callers, build completion gameplay timing,
release frame, flight route, altitude, and speed. The retained one-cell altitude,
speed 1, origin-minus-one-cell entry/exit and formation offsets are existing
engine policy, not verified native values. No new tuned constants are claimed.

Reproduce asset inspection with `build/dc_fin_extract` on each file, and timing
with `r2 -q -e bin.cache=true -c 's 0x423544' -c 'pd 28' -c q data/DCOLONY/DC.EXE`.
`tests/dark-colony/test_drop_fin_states.c` compares every generated frame's
native layer metadata and complete rendered pixels, including FIN-only sheets
and team 7 without forced remap. It checks cumulative duration and construction
handoffs. `test_mission_ownership` covers copied mixed cargo, array compaction,
release during ticking, shared capacity and retry, with no effects.
`test_dropship` ticks HUMAN01 and observes the ordinary ship, delivery of all
five Troopers, and its eventual removal. Run with `SDL_VIDEODRIVER=dummy`.

Verification: all four game binaries build; sprite-layout/Reaper timing, FIN
pixel/timing, cargo ownership/capacity, Human01 delivery, Dark Colony `--check`,
and Dark Reign command/event checks pass. The full Dark Colony suite retains
its existing muzzle-flash, initial Human01 force, and spawn-action expectation
failures. Its cross-game command test also fails to accept a build with zero
resources; an isolated build of pre-change `f91e19d` reproduces that same failure.


## BLOO asset and inherited hit presentation (2026-09-09)

**Confirmed asset evidence:** `ANIMATE/BLOO.FIN`, SHA-256
`470e4e805de22c370888e9aabe613f4e6c95ada9d267b1dddb3438ded20217bb`,
has default ticks 29, 14 labels, 135 frames, and 135 draw parts. Its labels are
`MNDHIV2BLOODA0` through `MNDHIV2BLOODF0` (ranges 0–9, 10–18, 19–26,
27–35, 36–46, 47–56), `MNDHIVBLOODG0` (57–67), and
`BRDRHIV2BLOODA0` through `BRDRHIV2BLOODG0` (68–77, 78–86, 87–94,
95–103, 104–114, 115–124, 125–134). There is no Trooper-labelled sequence.
Frame 0 has ticks 0 and a `bloo` part, lump 0, offset (-30,-8), remap 0,
intensity 16, layer 1, flags 0.

**Unknown:** retail selection of a hit animation for Troopers and other units.
The existence of BLOO.FIN does not establish that a hive-labelled sequence is
an interchangeable generic hit animation. No executable was examined for this
finding, so no DC.EXE address or instruction is claimed.

**Implementation consequence:** the thinker migration keeps the already-authored
BLOO SPR presentation (400 ms lifetime, 50 ms frames) as `MT_BLOOD` with eight
ordinary states. At 30 Hz their cumulative boundaries are 2,3,5,6,8,9,11,12
tics. These values preserve the existing engine policy and must not be cited
as verified retail timing. No hive FIN sequence is guessed or aliased to a
Trooper hit. FIN metadata remains owned by the sprite loader.

Reproduce with `make dc-fin-extract`, then
`build/dc_fin_extract data/DCOLONY/ANIMATE/BLOO.FIN /private/tmp/bloo.json`.
`test_actor_lifecycle` and the combat portion of `test_combat_and_harvest`
exercise hit spawning; `test_mobj_allocation` checks the common lifetime.

## FIN-only multigen-style exporter (2026-09-09)

`dc_info_gen.c` now exports native animation/frame text, replacing its old
SPR scanning, layer/direction decoding, and hardcoded gameplay generation.
Earlier instructions to regenerate `info.c`/`info.h` with this tool are superseded.
Those checked-in tables retain their gameplay behavior and Reaper timing.

**Confirmed from asset bytes:** the standard layout uses an 8-byte header,
8-byte dependencies, 20-byte labels (inclusive range words at +16/+18), and
164-byte frames (raw duration word at +2). Across 177 ANIMATE FIN files, 166
have readable frame tables: 18,517 frames and 2,546 valid labels produce 18,822
unique state rows. Overlapping ranges produce separate chains; frames outside
valid labels are emitted separately. An independent Python struct comparison
checked every frame index, duration, label range, next-state link, and state-name
uniqueness. Empty tables and short headers were also checked.

**Confirmed exceptions under this layout:** ANIM.FIN has 23 frames but its four
label ranges decode to 69..0, 15..0, 20053..0, and 20302..16718. SPAC.FIN has
20 frames and a label range 0..20. Neither is clamped or interpreted as a new
format. LIGHT1B, LIGHT1M, LIGHT2B, LIGHT2M, LIGHT3B, LIGHT3F, LIGHT3M, LIGHT4B,
LIGHT4F, LIGHT4M, and LITE have tables extending beyond their file size under
this layout; all begin with the word 65533. **Unknown:** whether these represent
alternate formats or malformed/unused assets. No DC.EXE behavior was examined
or inferred. Unsupported tables and invalid labels are reported in stderr and
`; SKIPPED` output comments. Remaining readable frames are preserved.

SHA-256 asset fingerprints:

- ANIM.FIN: `9fd40d2e0bfbd05b9aea52471e827e63b71e0327481f3764fb43a248a7bd198c`
- SPAC.FIN: `f9fdb3dbe48600149b2ec91378f6c2ea9bf11756abe1b53a0c7536d45346fad3`
- LIGHT1B.FIN: `61c7a4d9a39ecc53b1719f686fca71c69b6be63ab6d0ef1ae3b4ee4aa22543a0`
- REAP.FIN: `44d1e85d5a28bca0ca3e45b5bc8032544f16e1dc04fdfd655c3d70ec15ab540b`

**Export convention, not native behavior:** numeric FIN frames replace Doom's
frame letters, durations stay raw rather than converted to engine tics, actions
are NULL, and the last state points to S_NULL. Label suffixes are preserved;
there is no direction grouping, layer extraction, action whitelist, or invented
animation selection. Native gameplay transitions remain unknown to this tool.

Reproduce with `make dark-colony-info` (writes `build/dc-animations.txt`), or
`build/dc_info_gen data/DCOLONY/ANIMATE/REAP.FIN`. `make`, `make test-layout`,
and `env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check` pass.

## MAP/SCN ownership cleanup (2026-09-09)

**Confirmed from implementation comparison, not new executable analysis.**
Against `46f826a`, all 100 installed MAP candidates produce identical final
terrain, flags, camera, team resources, and initial mobj records/order. The
HUMAN01 screenshot is byte-identical. Commands, coverage, and limitations are
in [loader verification](LOADER_REFACTOR_VERIFICATION.md).

Representative asset SHA-256 fingerprints:

- `SCENARIO/HUMAN/HUMAN01.MAP`:
  `09d712271c8deca56521a82988e75e44caa6c04dcff83e7e581bae61511f09f9`.
- `SCENARIO/HUMAN/HUMAN01.SCN`:
  `af82c538181ca182481562dfa75ff1f39038a58445b019cd6a52426b33e968e7`.

The loader still interprets MAP width/height at offsets 0/4, tile pairs at 8,
then 16-bit flags after `width * height * 4` tile bytes. Bits 5/6 choose the
background/foreground X transforms; bit 9 blocks movement. Rows convert once
into bottom-up level storage. The existing MTG blank-map fallback and OVH
RGB565 conversion are preserved. O16 and the MAP's MTG sidecar were loaded into
private staging data with no runtime consumer; deleting those reads changes no
rendered or simulated field. This does not establish their unused retail role.

The initial loader no longer stages native-size records in a temporary pool.
It preserves the 648 dynamic slots (`800 - 0x98`), city ordering, signed 8.8
coordinate narrowing, and the previously documented city formula at `0x4412d4`.
The `DcObject` layout/offset assertions remain for native investigation.

**Disproven during refactoring:** passing the scenario team's race through the
existing multiplayer bonus-Exploiter path is equivalent to the previous loader.
The previous path explicitly used human race 0, even when team 0's SCN race is
alien; changing that removed the Exploiter on six maps. D2PLAY02 isolated the
missing spawn through temporary per-object terminal logging. The explicit
race/owner inputs are preserved. A remaining apparent D8PLAY09 hash difference
was uninitialized struct padding in the comparison of resource vents; hashing
initialized fields removed it, with identical individual mobj diagnostics.

**Unknown / preserved:** the retail justification for synthesized multiplayer
starters, the first-AISlots fallback for city anchors, and synthesized city
towers was not re-established here. Removing staging arrays is not evidence
for changing these behaviors. Likewise, gameplay numbers still come from the
same checked-in tables; no runtime GAMESTAT parsing or rebalance was added.


## Restore requested flight ordering and layer-3 appearance (2026-09-09)

**Confirmed source-history regression:** `6067a66` introduced Z-aware sprite
projection and a one-cell dropship altitude. `85ec838` moved dropships from the
late effects pass into the ordinary object pass; `mobjinfo[MT_DROPSHIP].spawnz`
still supplies one world cell through `P_InitMobj`, and planar movement preserves
it. The ordinary draw comparator considered ground Y only, allowing released
Troopers to cover the ship. Temporary spawn logging confirmed Z = 1 after
initialization. This corrects the tempting diagnosis that the zero passed in
`DC_StartDropship` meant the initialized ship had zero altitude.

**Requested engine behavior:** dropships now spawn at `50 * FIXED_ONE / 32`,
exactly 50 screen pixels at Dark Colony's native 32-pixel cell scale. Draw commands
sort by world Z before ground Y, placing elevated objects above ground objects
regardless of their ground position. Existing `R_MapPositionToScreen` projects
Z upward and scales it with cell height; movement and cargo placement are
unchanged. This altitude and ordering are explicit user requirements, not newly
verified retail constants. Doom's `reference/DOOM/r_things.c:R_ProjectSprite`
likewise retains object Z in `vis->gz/gzt` and derives vertical sprite placement
from it; our top-down draw ordering serves the requested overhead view.

**Confirmed source-history removal:** `46376ba` explicitly removed selector-3
SDL additive/yellow rendering. Per the user's requested appearance, FIN layer 3
again uses the previous engine formula: additive blend, RGB modulation
`(255,236,72)` scaled by FIN intensity, and alpha 230. Other FIN flags, remaps
and intensities remain command-owned. This supersedes the earlier implementation
decision to leave selector 3 plain; it does not supersede the finding that
additive/yellow were not native flag bits. The exact DC.EXE selector-3 formula
remains **unknown**. No new executable or native-asset format was examined;
fingerprints and binary addresses above remain unchanged.

**Indexed implementation (not a new native trace):** the framebuffer is palette
indices, so layer 3 is a cached 256×256 table rather than `SDL_BLENDMODE_ADD`.
`additive_table` in `render/r_draw.c` uses the same numbers: intensity 1–16
becomes `(intensity * 255 + 8) / 16`, green is that factor times 236/255
(rounded `(n * 236 + 127) / 255`), blue times 72/255 the same way, then alpha
230/255, added to the destination palette entry and nearest-matched. The table
is an approximation of the old SDL blend, not a table recovered from DC.EXE.
Shadow drawing is the native destination-colormap rule (`screens[0][dst] =
shadowmap[dst]`), documented at DC.EXE 0x45c7b0 / 0x45cc04. Because those
tables land on index 0 for black, the BTS loader makes tileset entry 0 black
like the SPR palettes do; the file's key colour there was never displayed.
Palette alpha keeps its old meaning on the indexed screen: an entry with alpha
0 (index 0 and the BTS magenta key) is skipped, also on ground tiles.

**Verification:** `test_sprite_height` checks 50-pixel projection, scaling, and
occluding ground objects on either side of ground Y in either input order.
`test_dropship` checks that altitude survives every observed HUMAN01 flight and
unload tick while Troopers remain at ground Z. `test_sprite_layer_rendering`
checks additive pixels with the historical tint, remap/flip, full and half
intensity, and ordinary rendering after a layer-3 draw. Run these under
`build/bin/tests/dark-colony/` with `SDL_VIDEODRIVER=dummy`.

Build and visual checks: `make -j4`, `make tags`,
`build/bin/test_dark_colony_sprite_layout`, and `test_drop_fin_states` pass.
The headless Dark Colony `--check` and `--screenshot` pass. Software-rendered
previews of a ship overlapping five Troopers and the five Trooper attack frames
show the ship covering troops and yellow additive muzzle/light layers. These
are open-rts previews, not retail evidence.

## Trooper death placement and selection anchor (2026-09-09)

**Confirmed reproduction:** at screen anchor `(320,300)`, the old
`S_TRSC_DIE1` drew raw SPR cell 128 at `(465,241)`. Its generated raw-cell layer
had offset `(0,0)` and the SPR displacement was `(145,81)`. The native FIN
command supplies offset `(-159,0)`, giving destination `(306,241)`: the renderer
was missing 159 pixels of authored X placement, not an object-coordinate change.
The corpse similarly drew at X 474 instead of 315. Temporary
`OPEN_RTS_DEBUG_TRSC` logging captured state, logical frame, cell, FIN offset,
SPR displacement, destination, and object anchor; removed after verification.
Before/after software previews reproduced and corrected the separation.

**Native asset evidence:**

- `ANIMATE/TRSC.FIN`, SHA-256
  `eb94f6f3fff53b9f46f1540abf5287c11f83a7db7957d6288b2330b13e1f3b2a`:
  472 frames, 77 labels, 5 dependencies; label/frame/command tables at
  bytes 48/1,588/78,996. `TRSCDIEA14` label at byte 1,148 selects frames
  223–233, whose commands occupy bytes 86,256–86,476 in 22-byte records.
- `SPRITES/TRSC.SPR`, SHA-256
  `51092690d9700cecdcac5e7c53b7cffbd09cedcc582b509a9e16adc9f740d117`:
  209 cells, with descriptors at `776 + cell * 8`. Cell 128 has size `(32,59)`
  and displacement `(145,81)`; cell 137 has size `(41,38)` and displacement
  `(154,133)`. These displacements are crop metadata, not world offsets.

The selected FIN sequence is:

| FIN frame | SPR cell | Offset | Remap | Raw ticks |
|---|---|---|---|---|
| 223 | 128 | (-159,0) | 0 | 0 |
| 224 | 129 | (-159,0) | 0 | 0 |
| 225 | 130 | (-159,3) | 0 | 0 |
| 226 | 131 | (-159,9) | 0 | 0 |
| 227 | 132 | (-159,19) | 0 | 0 |
| 228 | 133 | (-159,21) | 0 | 0 |
| 229–230 | 134 | (-159,26) | 1 | 250 each |
| 231 | 135 | (-159,29) | 1 | 140 |
| 232 | 136 | (-159,29) | 1 | 140 |
| 233 | 137 | (-159,31) | 1 | 140 |

All these commands have flags 0, intensity 16, layer 1. The old ten raw-cell
states skipped the repeated cell 134 and lost offsets, remap and native delays.
The replacement uses complete logical FIN frames `209 + 223` through
`209 + 233`, with one state per frame and a persistent final corpse. The
previously documented native delay conversion at DC.EXE 0x423563–0x42358f
produces engine tics `{5,4,5,5,5,4,76,76,43,42,43}`, totaling 308, instead of
30 tics. This is an intentional timing correction, including the decay pauses.
Reaper's movement timing remains `{4,3,3,4,1,3,3,1}`.

**Unknown:** retail selection among alternate TRSC death labels remains
unresolved. The asset also has `TRSCDIEA10`, mirrored A2/A6 and B/C variants,
including later C sequences with SSSS layers and different decay remaps/layers.
The existing choice corresponding to cells 128–137 is preserved as DIEA14;
no new direction-selection or death-variant rule is inferred. No executable
was newly examined; the executable fingerprint and timing evidence above apply.
Like Doom's state-to-sprite/frame path (`reference/DOOM/r_things.c`), the state
selects a complete frame definition; it does not compensate object position.

**Confirmed selection cause:** `R_DrawSelectionMarkerSprite` used
`visible.x + (visible.w - marker.w) / 2`. At a fixed `(320,300)` anchor, the
walk-cycle marker X values were `{313,314,315,315,312,313,315,316}`. Its top Y
was `{252,251,251,251,251,251,251,251}`. These are frame-rectangle changes, not
simulation drift. Y was `visible.y - marker.h + top_offset_y`; DC config sets
`top_offset_y = -3`. `INTRFACE/CLIENT.SPR` healthy marker cell 0 is 12x5, with
zero displacement (SHA-256
`3f790667ec55fa6d982a3d9c9c5035ee892d6563f56bedc2d1b028e1d24c56f2`).

**Requested engine behavior:** marker X now centers on projected object X.
Its top Y uses projected object Y plus the canonical standing frame's top
(`bounds.y - ground_point.y`), minus marker height, retaining the configured
3-pixel gap. The standing frame and orientation stay fixed while animation and
facing change. This is an engine UI policy, not a claim about retail marker
placement; the existing world-Z projection also applies to the anchor.

**Reproduction/verification:** `build/dc_fin_extract
 data/DCOLONY/ANIMATE/TRSC.FIN /private/tmp/trsc-fin.json` exports the asset
metadata. `test_trooper_rendering` renders native-command reference pixels for
every death/decay frame, checks native timing and corpse persistence after lethal
damage, and verifies the selection pixel mask over all 16 facings and eight walk
frames plus XY/Z/camera translation. It writes death-frame BMPs under
`/private/tmp/trsc-death-*.bmp`. Run with `SDL_VIDEODRIVER=dummy`.
`test_actor_lifecycle`, the combat portion of `test_combat_and_harvest`, and
`test_dark_colony_sprite_layout` pass. The combat test now allows time for the
native decay pauses; its separate missing-player-Exploiter harvesting failure
also reproduced before rebuilding the changed tests.

## September 9 correction: FIN drawing mode, object team color, and Grey death

**Superseded conclusions:** earlier sections treated FIN `remap` as a palette
selector and validated that interpretation using references that repeated the
same mistake. The serialized field order was correct; its semantic name was
misleading. FIN owns the drawing mode, flags, layer, and intensity metadata;
object team selects the palette. The historical statements about command-owned
palette remaps, including the dropship team-7 check, are superseded here.

**Confirmed reproduction:** temporary `OPEN_RTS_DEBUG_FIN_COLOR` diagnostics in
`render_unit_sprite` printed object team, state/frame, source cell, FIN drawing
mode, selected translation, offsets, and SPR displacement. A red team-0 Trooper
changed to translation 1 at decay cell 134 because its FIN mode becomes 1. The
independent indexed-pixel death test failed at that transition before the fix.
Team-0 dropship movement selected translations 2 and 4 for its two body parts;
unload selected translation 0 for both. Grey death still selected raw SPR cell
262, discarding FIN's (-32,2) offset. Grey decay cell 286 similarly omitted
(-32,19). Diagnostics were removed after reproducing and verifying the fix.

**Confirmed executable evidence:** the DC.EXE SHA-256 remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`
(PE32, 566,272 bytes, image base 0x400000). The existing r2ghidra decompilation
was used for navigation; the following relationships were checked against x86
instructions, not inferred from decompiler parameter names:

- At `0x4236bc–0x423720`, seven signed words are read into the 20-byte runtime
  command at +4/+6/+8/+0xa/+0xc/+0xe/+0x10: cell, X, Y, drawing mode, intensity,
  layer, flags. The on-disk command is 22 bytes because its initial eight-byte
  sprite name becomes a four-byte pointer. Thus disk `remap` is +14 and flags
  are +20; they have not been swapped. The existing X*8/Y*-8 load conversion
  follows at `0x423745`.
- Object drawing at `0x4365c5–0x4365e7` reads byte +8 (team override); value 8
  uses team byte +7 instead. It masks the result with 7 and looks up the team's
  palette ID at game + team*0xe30 +0xc98. That result is retained in EDI.
- `0x436625` obtains the command's drawing mode from the high word at +8 and
  passes it on the stack. Layer and flags are separately pushed at
  `0x436646–0x436653`. `0x436689` puts the object-derived palette ID in ECX
  before calling the queue routine at `0x432dec`.
- Queue records have stride 0x1c at `0x4dc0ac`. Instructions
  `0x432e8d–0x432eb5` store `(global_light << 3) + (palette_id & 7)` at record
  +0x14. `0x432ec4–0x432ec7` independently store the FIN drawing mode at +0x15;
  layer is +0x17 and flags +0x18. Global light is at `0x474660`, initialized to
  16 for world drawing; this traced path does not derive that value from the
  command's intensity word. Full retail lighting behavior is not ported here.
- The queue renderer at `0x44fb53–0x44fb6f` sets word `0x511dac` according to
  whether drawing mode equals **2**. Nonzero queued Z also sets it at
  `0x44fb76–0x44fb7d`. In blitter `0x45c060`, instructions
  `0x45c1ec–0x45c24e` use that word to select alternate clipping: the zero path
  traverses 32-pixel columns, while the alternate path handles horizontal edge
  clipping for the span. It does not replace the palette ID.
- `0x44fb49–0x44fb56` copies queue flags to `0x4841d0`; tests of this word
  choose normal versus mirrored blitters. Blitter calls independently retrieve
  the palette/lighting byte at +0x14 (`0x44fbc9`, `0x44fbef`, `0x44fc23`,
  `0x44fc4d`). Flags are not the team-color selector either.

**Confirmed asset counterexamples:** TRSC hashes are recorded above. At FIN
command byte 78,996, standing cell 0 has mode 0 and flags 0. DIEA14 starts at
86,256 with cell 128, mode 0, flags 0. Command 86,388 has cell 134, offset
(-159,26), **mode 1**, intensity 16, layer 1, flags 0:

```text
74 72 73 63 00 00 00 00 86 00 61 ff 1a 00 01 00 10 00 01 00 00 00
```

Final corpse command 86,476 (cell 137) also has mode 1. Mirrored DIEA2 command
87,246 has cell 128, offset (-18,0), mode 0, **flags 1**. Therefore neither
“all TRSC remaps are zero” nor “flags is really remap” describes the bytes.

DROP.FIN SHA-256 is
`66e8da41ff0a47229c1a33db4aae9e7f37307ec943f5bbd860acc832b07fc433`;
label/frame/command tables begin at 112/312/22,616. `DROPTWO` (label byte 112,
frames 0–9) starts with body cells 0/1 at (-64,69)/(-64,34), both mode 0.
`DROPMOVE0` (label byte 272, frames 84–93) starts at command 39,160; body
commands 39,226/39,248 use the same cells and offsets with modes **2/4**.
Their flags remain 0 and intensity 16. Animation changes the drawing mode,
not ownership. Historical `d48c75a` forced ship team onto temporary effects;
the ordinary-object/FIN changes (`85ec838`, `46376ba`) exposed the erroneous
shared mode-to-palette rule. Restoring a ship-specific override is unnecessary.

**Confirmed Grey timeline and placement:** GRAY.FIN SHA-256 is
`077887b708009109740a518bf8cff9c547a21145617dbf5dde575342fe5a641a`;
label/frame/command tables start at 56/1,716/75,516. GRAY.SPR SHA-256 is
`95e71a6b19ecca1b77a9cba3b69b68f7b07b8fb927f99bcafdeba33030ebd620`,
flags 129, 292 cells, pixel payload at 67,202. `GRAYDIEB14`, label byte 1,416,
selects FIN frames 302–315, commands 84,338–84,624:

| FIN frames | SPR cells | FIN offsets | Raw ticks | Mode/layer |
| --- | --- | --- | --- | --- |
| 302–309 | 262–269 | X=-32; Y=2,1,-1,4,9,13,15,17 | 6 each | 0/1 |
| 310–312 | 270 repeated | (-32,17) | 250 each | 1/0 |
| 313–315 | 286,287,288 | (-32,19),(-32,16),(-32,11) | 140 each | 1/0 |

All have intensity 16 and flags 0. SPR descriptors at `776 + cell*8` give
cell 262 size29x41/displacement(20,5), cell270 size49x30/(5,31), cell286
size49x30/(5,33), cell288 size26x14/(21,41). The omitted FIN X explains the
32-pixel rightward error; the varying native Y offsets must also be retained.
The state chain now uses logical frames `292 + 302` through `292 + 315`,
including both previously omitted holds of cell 270. Existing native delay
conversion yields `{2,1,2,1,2,1,2,2,75,76,76,43,42,43}` (368 engine tics),
then a persistent corpse with the final FIN frame. No compensating offset is
added to the object.

**Unknowns preserved:** retail death-variant selection remains unresolved. The
chosen Grey label matches the old cell sequence; alternatives GRAYDIEA14,
GRAYDIE210 (that exact spelling), GRAYDIEA6/A2 cover frames 254–301, and
GRAYDIEB10/B6/B2 cover 316–356. Mirrored B2 has 13 frames,
unlike the other B variants' 14; sequences must not be reconstructed by assuming
identical lengths. Exact native column occlusion and complete mode semantics
are not implemented by this fix; the engine retains the raw field instead of
repurposing it as team color. Auxiliary decompilation at `0x44a7b0` suggests
special treatment of team 5 during palette-table generation; that detail was
not instruction-verified and the existing translation tables are unchanged.

**Implementation and verification:** the shared renderer now selects translated
textures from `mobj_t.team`, independently of FIN mode. Native frame offsets,
SPR displacement, flags, layers and intensity remain available through the
existing loader. Doom likewise selects translation from actor flags in
`reference/DOOM/r_things.c:R_DrawVisSprite`, independently of sprite/frame data.
`test_trooper_rendering` compares every Trooper/Grey death frame and final corpse
against original indexed pixels with independent team-slot translation for
teams 0/1, and checks timing and stable selection. `test_drop_fin_states`
compares full movement/unload sequences for all eight teams and preserves its
construction checks. Synthetic layer tests verify modes 0–7 cannot recolor an
object and retain flip/intensity/additive behavior. Reaper timing and lifecycle
checks also pass. Reproduce with:

```sh
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x4365c5' -c 'pd 75' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x432e8d' -c 'pd 25' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x44fb49' -c 'pd 100' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x45c1ec' -c 'pd 60' -c q data/DCOLONY/DC.EXE
build/dc_fin_extract data/DCOLONY/ANIMATE/GRAY.FIN /private/tmp/gray-fin.json
make -j4
make tags
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_trooper_rendering
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_drop_fin_states
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_layer_rendering
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_height
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_actor_lifecycle
env SDL_VIDEODRIVER=dummy build/bin/test_dark_colony_sprite_layout
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/open-rts-color-smoke.bmp
```

Full build and smoke checks passed. Visual previews confirmed red Trooper decay
and dropship movement/unload; Grey previews confirmed native placement. Death
tests now write `/private/tmp/{TRSC,GRAY}-team{0,1}-death-*.bmp`.


## Complete state-table audit after the Grey fix (2026-09-09)

**Scope and confirmed baseline:** `5d42ad9` already fixes Grey death using
logical FIN frames 594–607. Its other state rows still contained **246 raw SPR
references**: 237 visible non-blood states, eight generic blood frames, and the
zero-tic Reaper death selector. The raw references were not all in `info.c`:
`w_map.c:unit_frame_for_type` retained another hardcoded raw-cell table with
stale animation-name comments, but `P_InitMobj` immediately overwrote its result
from the selected state. That unused function and assignment are now removed.

The loader itself retains all FIN frames and parts. These defects were state
selection shortcuts, not missing asset metadata. `tools/dc_info_gen.c` is now
only a FIN-range exporter and does not regenerate `info.c`; the old raw-cell
rows survived in the authored gameplay table. No sprite-name exception or
pixel-derived offset is introduced by these corrections.

**Confirmed truncations and lost parts:** BARRDIE14 had 13 states for 15 FIN
frames and omitted decay cells 89/90. SARGDIE14 stopped at cell 139 after two
states, omitting 35 frames, including XENO, BLOO, HIT, GASY and TRSC parts.
SCGMDIE0 used FIN frames but stopped after 10 of 30 frames. EXPLDEPLOY14 kept
only the stationary body (cell 14) for its first 18 frames, dropping the arm
cells 15–30,32,33. TRSCBUILD0 changed the state's sprite from HUBU to TRSC when
it selected one command, discarding other commands and their placements.
TURR/TONG/CENT death did the same with GASY/BLAM effects. Building idle states
lost overlays or froze the first body cell. All corrected sequences below now
reference each entire FIN frame in order.

**Native evidence:** no executable was newly examined in this audit. DC.EXE's
fingerprint, command-layout evidence and delay conversion recorded above still
apply. Native durations are converted by accumulating
`floor(((ticks ? ticks : 15) + 3) * 19 / 100)` and rounding cumulative engine
boundaries as `floor((native_total * 30 + 9) / 19)`. Each state's duration is
the difference between successive boundaries. Reaper's authored movement tics
`{4,3,3,4,1,3,3,1}` are unchanged. The table gives native FIN indices, followed
by logical engine frames (SPR cell count + FIN index):

| FIN | Label | Native frames | Logical frames | Total engine tics |
| --- | --- | --- | --- | --- |
| HUBU | TRSCBUILD0 | 26–47 | 45–66 | 35 |
| BARR | BARRDIE14 | 140–154 | 246–260 | 398 |
| SARG | SARGDIE14 | 192–228 | 390–426 | 385 |
| ORTU | ORTUDIE14 | 126–132 | 212–218 | 44 |
| SLUG | SLUGDIE14 | 71–79 | 161–169 | 164 |
| SCGM | SCGMDIE0 | 72–101 | 102–131 | 47 |
| EXPL | EXPLDIE0 | 54–65 | 104–115 | 57 |
| EXPL | EXPLDEPLOY14 | 32–51 | 82–101 | 95 |
| SLUG | SLUGDEPLOY14 | 147–160 | 237–250 | 66 |
| SLUG | SLUGRETRACT14 | 161–174 | 251–264 | 66 |
| TURR | TURRDIE0 | 65–80 | 125–140 | 76 |
| TONG | TONGDIE0 | 19–38 | 29–48 | 95 |
| CENT | CENTDIE0 | 12–52 | 24–64 | 194 |
| TONG | TONGSTAND0 | 0–17 | 10–27 | 88 |
| CENT | CENTSTAND0 | 53–76 | 65–88 | 114 |
| HUBU | EXCOPODSTAND0 | 0–7 | 19–26 | 38 |
| HUBU | BRRKPODSTAND0 | 19–20 | 38–39 | 9 |
| ALBU | MINDHIVSTAND0 | 3–4 | 33–34 | 16 |
| ALBU | WARHIVESTAND0 | 13–16 | 43–46 | 19 |
| ALBU | BRDRHIVSTAND0 | 11–12 | 41–42 | 16 |
| ALBU | BRDRHIV2STAND0 | 17–20 | 47–50 | 28 |
| ALBU | MNDHIV2STAND0 | 5–6 | 35–36 | 16 |
| TOWR | TOWRSTAND0 | 0–0 | 1–1 | 5 |
| DOTT | DOTTSTAND0 | 0–0 | 1–1 | 5 |
| ALBU | RSCHHIVDIE0 | 10–10 | 40–40 | 76 |

Single-frame TOWR/DOTT presentations and the research-hive placeholder retain
infinite state durations; their table totals above describe the native frame
delay, not the engine's static-state policy. Existing death-variant choices,
corpse persistence/removal, and Slug deploy/retract exits are preserved. These
are not newly verified retail lifecycle rules. Exploiter death already used
complete FIN frames, but still used uniform three-tic durations; it now also
uses its native total of 57 tics.

**Fingerprints and locations:** each command is 22 bytes and each FIN frame
record is 164 bytes. The offsets below are label/frame/command-table starts.
The existing hashes for TRSC and DROP are unchanged. FIN-only DROP3/DROP4 have
no matching SPR file and correctly start their logical FIN numbering at zero;
they are not missing sprite loads.

| Asset | SHA-256 | Tables or SPR cell count |
| --- | --- | --- |
| HUBU.FIN | `b27b20282999188e37a74872b70a273b370cc1dd219f2f8fa84f5f2f2ca3a5a4` | 208/1368/80580 |
| HUBU.SPR | `d9132c612f12deda687feebc49ac5da9ab64e8faa9980001e2b134e7cf1aa474` | 19 cells |
| TOWR.FIN | `9e5637a26681eca10a02669545d4102f1d8f33e407dfeb7a95ab70d5d50bf9e7` | 16/36/200 |
| TOWR.SPR | `eb7622b6cc46236fd5833d32886409a0ec0200b525653a58eb92930ec2d8d84b` | 1 cells |
| BARR.FIN | `08ef8a38d3d0ba5629dcd58c91441569dde7c4ed09c60925b4a86d3d33c65894` | 104/1124/38680 |
| BARR.SPR | `446622924f43aefe33726a28b274d8c050e059cecee60fe47dc419acc848f28d` | 106 cells |
| SARG.FIN | `3c29f398dfdb315cf4399b2037f43a499a26e9156ef1bc6d8f20e7236c8803db` | 112/1492/106452 |
| SARG.SPR | `7e441aa49451d2419c8ca5506385ef769be29e5e17466040808b47fa0aa4610c` | 198 cells |
| ORTU.FIN | `410a683cfbafcc28cb2f6d6e569da8b5e595114692c4b92f65ccd79052ddd387` | 56/1116/44576 |
| ORTU.SPR | `d678fb53ce718956b88f88c2abd08587703144e3962beb57f8f7ca412f6f0a55` | 86 cells |
| SLUG.FIN | `f1b813f0607aab425b57011f19f16110d8c5b33179691d08dd4b9558afb87d6b` | 72/1172/53980 |
| SLUG.SPR | `15f8f25029981f001b9e963f0efeb27e25769a46801a986e544ea63f926c73cc` | 90 cells |
| SCGM.FIN | `5504da63bf95910593f909a259624a77e3c1d839cc68d751ef76d638769b8638` | 136/696/18408 |
| SCGM.SPR | `53c01854110ce1725bef4b99a7d06177536fb55de7221d818a5a2ccf4dc46471` | 30 cells |
| EXPL.FIN | `6cd02d2153bf692155aaf31d73015eb7de89902ecccdc9a079af5a8a6ed2812c` | 112/1192/39240 |
| EXPL.SPR | `1eed4f57075ff91589caaba490079b58394ce9fad282a4a06648a1db8362a721` | 50 cells |
| TURR.FIN | `f0f25f1ae13cfcd6b53e3cdcae2e5efaca09e9e8290eb173bb8ce98a93d3a210` | 112/1672/41360 |
| TURR.SPR | `3a4e753e4122149c28025a5325880da38ac09a164ed76362ed7007e16d7beb88` | 60 cells |
| TONG.FIN | `5c4510ba67675eb958d77d5b6e857b122d57ab8c6294205ace45e5081380902a` | 24/84/6480 |
| TONG.SPR | `7d93d55c7b49385e4e8b980f666849f65626d1bf14942fab069461953caf6940` | 10 cells |
| CENT.FIN | `58cac6fae5085fe6ee203b22eeaa05af9517cb0320267285159e464713288baf` | 64/124/12752 |
| CENT.SPR | `d0592944767b26860bc24f3c2f9f6371995fb398bc1813c3463e82382f3478b8` | 12 cells |
| DOTT.FIN | `005e22d43a95de00ab4099b4a51949cae7296807449cb4c80b8f30448f04b277` | 16/36/200 |
| DOTT.SPR | `5782fe0197c7c957686c65e2121bc96ae5b96396fc2d782b2312edbdfdeed977` | 1 cells |
| ALBU.FIN | `99c3d4e4fa0badeb2cd68361a6f1b57dcf9dfbdd027f820a68d806aa18773fa1` | 120/1140/80844 |
| ALBU.SPR | `eff81187b3379c7f215142c44173aa85089ffe89d0515a74d17b840daa35aa79` | 30 cells |

**Special cases and remaining unknowns, explicitly preserved:**

- Generic `MT_BLOOD` still uses eight raw cells. BLOO.FIN only supplies
  hive-labelled ranges; retail hit-animation selection remains unverified, as
  documented above. It is the sole visible raw-cell exception in the state
  coverage test. The zero-tic Reaper selector is never drawn on death entry.
- Exploiter WORK still shows only deployed SPR cell 34 for its existing 2/4-tic
  loop, now through full logical FIN frame 103 (native frame 53). EDPLYSTAND14
  frames 52/53 share body cell 34 at (-159,25); frame 52 additionally contains
  mirrored GLIT cell 10 at (-13,-39), layer 5. That is confirmed authored art,
  but its retail harvesting selection/lighting behavior is still unknown.
  No new work-light action or overlay is invented. Deployment now includes its
  verified native arm layers without changing the south-east facing rule.
- The alien research-hive standing placeholder previously selected ALBU cell
  13. That cell belongs to **RSCHHIVDIE0**, native frame 10, offset (-113,-38).
  Its state now retains that same art through complete logical FIN frame 40;
  it is still a corpse-art placeholder, not a verified research-hive stand.
  ALBU's `CROOP` frames 8/9 contain cells 11/12 at (-113,-43), but using that
  label as a standing animation requires the native object-to-label lookup.
- The third mind-hive state already reused the base mind-hive art. It now
  shares the complete MINDHIVSTAND0 sequence. Distinct retail third-tier art
  remains unverified; this change does not establish that alias as native.
- This audit validates declared state-to-FIN references, not every original
  game's animation choice. Movement/attack timing, shortened gameplay idle
  loops, death-variant selection, native clipping and special blend/lighting
  behavior retain the documented limits of the current implementation.

**Verification:** temporary `OPEN_RTS_DEBUG_FIN_AUDIT` logging printed state ID,
sprite, logical frame, raw-cell count and tics for all 710 non-null states, then
was removed. `test_drop_fin_states` now checks every declared frame is valid
and every visible non-blood state uses FIN. It additionally compares complete
native metadata, rendered pixels and cumulative timing for 23 restored
sequences, all eight dropship teams, and the three construction sequences.
The static work policy is checked separately. The old city-layout assertion
required raw-cell IDs; it now requires the corresponding FIN frame indices,
while retaining its SPR descriptor and placement checks.

Full build, native-sequence pixels/timing, Trooper/Grey death and selection,
actor lifecycle, sprite layout/Reaper timing, and Dark Colony screenshot smoke
checks pass. Preview BMPs (for example `/private/tmp/EXPLDEPLOY14.bmp` and
`/private/tmp/SARGDIE14.bmp`) show the restored parts. The broad
`test_game_model_headless` still fails its previously documented Human01
initial-force expectation (0 player Troopers versus 32 expected); its focused
Exploiter work-state checks pass. This audit does not alter mission startup.

Reproduce with `make -j4`, `make tags`, and these headless tests (build the test
targets explicitly before running):

```sh
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_drop_fin_states
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_trooper_rendering
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_actor_lifecycle
env SDL_VIDEODRIVER=dummy build/bin/test_dark_colony_sprite_layout
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-audit-smoke.bmp
```

To reproduce the original table inventory, inspect
`git show 5d42ad9:games/dark-colony/info.c` with its matching `info.h` and compare
each frame to the SPR header's cell count at byte 2. Count zero cells for FIN-only
assets. To inspect any native sequence, run `build/dc_fin_extract` on the FIN
file and find the exact label from the table above.


## Native BLOOD dispatch and shared effect sprites (2026-09-09)

**Correction to the earlier blood exception:** the retail selection path is now
identified. The old statement that Trooper hit selection is unknown is
superseded by the instruction trace below. Runtime implementation is still the
legacy `MT_BLOOD` eight-cell effect; this investigation records the replacement
contract and does not claim to have ported it.

**Confirmed current runtime:** `P_Attack` spawns `target->info->blood_type` at
the victim's position after subtracting HP, before the lethal-damage branch.
Troopers and several other types configure the same `MT_BLOOD`. Its states use
raw BLOO.SPR cells 0–7 for 12 engine tics (400 ms), regardless of the victim's
FIN blood labels. A temporary diagnostic harness performed a Trooper hit and
printed `hit=1 target_type=1 remaining_hp=700`, followed by
`blood type=15 sprite=BLOO frame=0 tics=2 state=703` on commit `471ac3b`.
The probe was kept outside repository source. No TRSCBLOOD state is selected.
All these FIN ranges are loaded and can render; the missing piece is dispatch.

**Confirmed TRSC assets:** the TRSC.FIN/SPR hashes and table offsets recorded
above apply. These seven labels are separate from the unit's main/death
animation, and each frame consists solely of a BLOO sprite command:

| Label | FIN frames | BLOO cells | First offset | Final offset |
| --- | --- | --- | --- | --- |
| TRSCBLOODA0 | 313–322 | 0,1,2,3,4,5,6,7,8,9 | (-81,-1) | (-81,31) |
| TRSCBLOODB0 | 323–330 | 10,11,12,13,14,15,16,17 | (-77,-14) | (-77,31) |
| TRSCBLOODC0 | 331–337 | 19,20,21,22,23,24,25 | (-84,-13) | (-84,11) |
| TRSCBLOODD0 | 338–346 | 27,28,29,30,31,32,33,34,35 | (-78,-9) | (-78,37) |
| TRSCBLOODE0 | 347–356 | 36,37,38,39,40,41,42,43,44,45 | (-79,-15) | (-79,26) |
| TRSCBLOODF0 | 357–365 | 47,48,49,50,51,52,53,54,55 | (-80,-5) | (-80,14) |
| TRSCBLOODG0 | 366–374 | 57,58,59,60,61,62,63,64,65 | (-79,1) | (-79,5) |

The inspected TRSC blood commands have mode 0, intensity 16, layer 1, flags 0,
and raw frame ticks 0. The active TRSCDIEA14 range 223–233 contains only TRSC
parts; it does not invoke these seven independent hit-effect labels. Reusing a
BLOO cell without the FIN command loses its authored position and trajectory.
For example, TRSCBLOODA0 begins at (-81,-1), GRAYBLOODA0 at (-82,5), and
MNDHIV2BLOODA0 in BLOO.FIN at (-30,-8), all using BLOO cell 0. Their later Y
offsets differ too. These are recipient-specific presentations of shared art.

**Confirmed native dispatch:** DC.EXE remains SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
566,272-byte PE32 at image base 0x400000. r2ghidra was used for discovery;
the decisive operations below were checked in x86 disassembly.

1. The `BLOOD%c` string is at file offset 0x6f288, VA `0x471888`.
   Type loading in `0x4385f8`, at `0x438df2–0x438e71`, enumerates letters
   **A through G**, checks available animations, and packs their animation
   pointers into the type record at +0xbc, with count at +0xd8. Type records
   have stride 0x118 at `0x4ec880`. This is not a global generic-blood choice.
2. Availability routine `0x4385a8` checks numeric suffixes 0,2,...30 through
   `0x422f24`. That lookup combines the type prefix and requested suffix at
   `0x422f3a/0x422f49`, then searches the common label table `0x4b7a38` via
   `0x422dc0` at `0x422f82–0x422f87`. The FIN filename is not the selection
   key: recipient-prefixed labels can live in another FIN file.
3. Damage routine `0x43de94` updates HP at object +0x0c and the pending-effect
   byte at object +0xc7 (`0x43df94–0x43dfb2`, addressed as level + object*0xdc
   +0x7def). The exact arithmetic of that byte is not treated as a damage
   amount here; importantly it is written in the damage path.
4. Object ticker `0x418394` checks the animation channel at object +0x1c and
   the pending-effect byte at +0xc7 (`0x418507–0x418528`). If that channel is
   inactive and a request is pending, it uses the type's available blood count.
   At `0x41852a–0x41854f` it increments the shared random-table index at
   `0x4741f8`, wraps it to 8 bits, reads table `0x473df8`, and takes the remainder
   modulo the type's blood count. This selects one of the packed pointers.
5. `0x41854c–0x41855b` installs the selected animation on **object +0x1c** via
   `0x423c34`, with mode argument 1. `0x423c49–0x423c54` reset that channel's
   frame/tick bytes and install its pointer. The ticker clears the pending
   request at `0x418560`, then advances the object's three channels at
   +0x14/+0x1c/+0x24 (`0x418567–0x418580`). It does not replace the main state
   or spawn an independently positioned generic blood actor in this path.
6. World drawing reads the main channel at +0x14 and the blood channel at
   +0x1c independently (`0x43645b–0x4364a9`), resolving the latter's current
   frame from its own frame byte at +0x20. This confirms simultaneous body and
   damage-effect presentation. The ticker waits for an existing effect to
   finish rather than restarting it for each pending request.

**Meaning of “BLOOD”:** it is the engine's type-specific damage-effect category,
not a promise of red fluid. TRSC/GRAY/hive variants use BLOO cells; BARRBLOODA0
(frames155–158) and REAPBLOODA0 (207–210) use HITC cells0–3, layer5, with
machine-specific offsets. Thus assigning the same red raw-cell effect to
organic units and machines is an engine placeholder, not the retail contract.
Some labels contain additional body/overlay parts: HUBU's EXCOPODBLOODA0 starts
at native frame87, which also belongs to the end of ROBOPOD2STAND0. That frame
has six HUBU/BIGC parts before subsequent HITC-only frames. Preserve exact
ranges; do not trim apparently misplaced parts or infer aliases from names.

**Other FIN files:** BLOO.SPR supplies shared pixels, whereas BLOO.FIN holds
MNDHIV2/BRDRHIV2-labelled sequences (plus the exact label MNDHIVBLOODG0).
ALBU.FIN holds other hive variants; WATC.FIN also holds TONG, TORT, FETU and
CENT-prefixed blood labels. Packaging a sequence in another FIN file does not
make it a universal hit effect. A scan of the supported 22-byte-command FIN
files finds 208 BLOOD-labelled ranges across these 23 files:

| FIN | BLOOD labels | SHA-256 |
| --- | --- | --- |
| ALBU | 28 | `99c3d4e4fa0badeb2cd68361a6f1b57dcf9dfbdd027f820a68d806aa18773fa1` |
| ATRIL | 7 | `84bc2c0a62db56cd2eed1316148d3f08a4d6d8d69a280ffaf46d7b55779e7455` |
| BARR | 5 | `08ef8a38d3d0ba5629dcd58c91441569dde7c4ed09c60925b4a86d3d33c65894` |
| BLOO | 14 | `470e4e805de22c370888e9aabe613f4e6c95ada9d267b1dddb3438ded20217bb` |
| DISH | 4 | `8c6977818f28b55d79b41c583dd47de30c8d80802e26f353dfad2d64507ecaf9` |
| DROA | 2 | `b41cf50cd59d8858d6f00d2777992f6ba0c6817496984177b73206a0a012848f` |
| EXPL | 8 | `6cd02d2153bf692155aaf31d73015eb7de89902ecccdc9a079af5a8a6ed2812c` |
| FILL | 1 | `9078654f34e89b50e7b3b422ca0929394cc032c021bc14c4de54aea623734ffc` |
| FUEL | 3 | `6b32818cf91788b6ad2fc1854f7a3cf9196f28716390c3d8129cd9725ea32284` |
| GRAY | 7 | `077887b708009109740a518bf8cff9c547a21145617dbf5dde575342fe5a641a` |
| HUBU | 35 | `b27b20282999188e37a74872b70a273b370cc1dd219f2f8fa84f5f2f2ca3a5a4` |
| HYYK | 3 | `96b317312d506b2fa5769af49bd6b3ca678ac1678b07c3bcaea7bf17ce41c0ce` |
| REAP | 5 | `44d1e85d5a28bca0ca3e45b5bc8032544f16e1dc04fdfd655c3d70ec15ab540b` |
| SALA | 4 | `b0a50e428b78d23300591162c086c2fc53f72b3f2302671165b4a45322ceb0a3` |
| SARG | 5 | `3c29f398dfdb315cf4399b2037f43a499a26e9156ef1bc6d8f20e7236c8803db` |
| SCGM | 1 | `5504da63bf95910593f909a259624a77e3c1d839cc68d751ef76d638769b8638` |
| SCYT | 3 | `a07924ca5d72d666ccf9266df0593cb77811f6ac3679a7a19e8a5b804dbd6f55` |
| SHRI | 3 | `1e8f9bf14946495a810f557121b7a2c1d91b1b61ae2ecf8385b78650119cde26` |
| SLUG | 11 | `f1b813f0607aab425b57011f19f16110d8c5b33179691d08dd4b9558afb87d6b` |
| TRSC | 7 | `eb94f6f3fff53b9f46f1540abf5287c11f83a7db7957d6288b2330b13e1f3b2a` |
| TURR | 12 | `f0f25f1ae13cfcd6b53e3cdcae2e5efaca09e9e8290eb173bb8ce98a93d3a210` |
| WATC | 30 | `ae16a77dd7f6523983935885065c4eb3564419355b3f7f2bc4281a1c04aea9aa` |
| XENO | 10 | `2c4c436d26db6a49d7b46ce12bcf55a46adcf7e6239a6c31dd772bbf0d6a6f84` |

**Limits:** asset presence alone still does not prove a particular label is
selected. For example, GRAY has BLOODH0 but the traced type loader enumerates
only A–G; malformed or differently prefixed labels also require exact native
lookup. The complete damage arithmetic, lethal-hit interaction and all special
type branches have not been ported. A faithful implementation must preserve
recipient-specific selection, complete FIN parts, the separate animation's
lifecycle, and deterministic random selection; choosing TRSCBLOODA0 for every
hit or substituting BLOO.FIN's first label would be another approximation.

Reproduction (radare2's missing dplayx SDB warnings are unrelated):

```sh
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x438df2' -c 'pd 50' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x4385a8' -c 'pd 30' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x422f24' -c 'pd 45' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x418507' -c 'pd 45' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x43de94' -c 'pd 130' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x436444' -c 'pd 45' -c q data/DCOLONY/DC.EXE
build/dc_fin_extract data/DCOLONY/ANIMATE/TRSC.FIN /private/tmp/trsc-blood.json
build/dc_fin_extract data/DCOLONY/ANIMATE/BLOO.FIN /private/tmp/hive-blood.json
```

## Native damage channel implementation (2026-09-09)

**Implemented, with explicit user steering:** the legacy eight-cell `MT_BLOOD`
path is replaced by exact native type-prefix/BLOODA–G selection and complete
FIN state playback. On each visible hit, `A_DC_Damage` calls `P_SpawnMobj` and
copies position, facing and team **once**. The ordinary mobj uses
`P_MobjThinker`, advances through `state_t` tics, and removes itself at terminal
`S_NULL`. It does not follow the recipient or disappear when the recipient is
removed. Repeated hits spawn independent mobjs.

The user explicitly requested “It shouldn't follow! just spawn-and-forget”.
This supersedes the initially implemented attachment/queued-channel design.
There is no attachment pointer, custom blood thinker, owner pending byte, or
separate effect lifecycle in the final implementation. Native pending-byte and
attachment evidence is retained below as retail behavior, not as a claim that
spawn-and-forget is what DC.EXE does. Hidden recipients retain the existing
engine suppression of independently visible blood; lethal visible hits spawn
normally. The damage formula/weapon balance is not changed.

**Executable provenance:** all addresses below refer to the same 566,272-byte
DC.EXE, image base 0x400000, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
Evidence combines the retained r2ghidra discovery dump, focused x86 disassembly,
FIN/SPR record inspection, and independent renderer pixel comparisons.

### Pending byte and random selection

**Confirmed, including the surprising arithmetic:** after computing remaining
HP in EDX, `0x43df92` clears ECX, `0x43df94` loads pending into CL, and
`0x43df9a` adds remaining HP. `0x43dfa2` compares the signed sum against 255.
If the sum is below 255, `0x43dfaa` **subtracts the low byte of remaining HP**
from pending; otherwise `0x43dfb2` stores 255. This is not an accumulation of
damage dealt. Examples `(pending, remaining HP) -> pending` are `(0,700)->255`,
`(0,254)->2`, `(0,255)->255`, `(4,250)->10`, `(4,251)->255`, `(0,0)->0`,
`(0,-1)->1`, `(0,-256)->0`. Exact-zero lethal HP with no earlier pending hit
therefore does not request a new effect; overkill can. Existing main death
states and HP clamping happen afterward. Repeated requests do not restart a
running blood animation.

**Confirmed:** `0x418507–0x418560` only selects while the channel is inactive;
it clears pending even if the type has no available families. The 256 dwords
at VA `0x473df8` (file `0x717f8`) start `16838,5758,10113,17515,31051`.
The initial index at `0x4741f8` is zero. The ticker increments, masks with 255,
reads that table, and takes `% count`. The committed table is extracted exactly
from those bytes. The engine uses Doom's increment/wrap approach and resets
its level-owned index on thinker initialization. This reproduces this path's
random selection, not the full retail game's random stream: unrelated retail
AI/weapon random consumers have not all been ported.

### Correction: FIN delay multiplication and mode-1 first frame

**Disproven earlier conclusion:** the statements above and in REFERENCES.md
that disassembly confirms a multiplier of **19**, and that the decompiler's
15 was wrong, were themselves wrong. At `0x42356b`, ESI becomes `4*(raw+3)`;
`0x423572` adds another `(raw+3)`; `0x423574` copies this **fivefold** value to
EAX; `0x423576` shifts ESI left twice; `0x42357e` subtracts EAX. The result is
`20*(raw+3) - 5*(raw+3) = 15*(raw+3)`, then signed division by 100 at
`0x42358d`. Zero raw delay is replaced by 15 at `0x42354b`. Thus raw zero
produces **two** native ticks; raw 100 produces **15**. This correction is
verified from instructions, not visual tuning.

**Confirmed clock:** initialization writes 66 (`0x42`) to level +0x970 at
`0x41a728`; +0x974 and subsequent entries receive 33. `0x41cb5a–0x41cb89`
consumes +0x970 as a millisecond interval, and `0x41cbc5` calls the world ticker
`0x418818`. Clock wrapper `0x40ab75` calls `WINMM.timeGetTime`. New damage
states use the default 66 ms cadence and cumulative boundaries
`floor((native_total * 66 * 30 + 500) / 1000)` on the engine's 30 Hz clock.
The retail variable-speed scheduling/network protocol is not implemented here.

**Confirmed startup/end behavior:** `0x423c49–0x423c54` initializes mode 1,
frame byte 0 and timer byte 0. The same object tick then invokes `0x423dd0`.
When the timer is zero, `0x423e0a–0x423e0c` increments the frame **before**
loading its delay. Label loading points +0x20 directly at `frames + start*72`
(`0x42337e–0x4233ab`) and stores `end-start+1` at +0x28
(`0x4233c5–0x4233d9`); there is no inserted sentinel. Therefore this channel
starts visibly at `start+1`, and a one-frame mode-1 label completes immediately.
When frame reaches count, `0x423e23–0x423e2f` resets frame and sets mode 2
(inactive). Timer consumption reads only the low byte at `0x423e59`; zero
underflows to 255 on decrement, giving a 256-tick interval. The catalog retains
all frames, including the skipped first one; this is channel behavior, not an
asset-name exception or a trimmed range. For example, HUBU's apparently stray
six-part first EXCOPODBLOODA0 frame is retained but skipped by this native
startup rule.

**Remaining timing scope:** existing non-damage state chains still have their
previous authored timing; the earlier 19-based conversions in them require a
separate audit. In particular the explicitly required Reaper movement cadence
`{4,3,3,4,1,3,3,1}` is preserved. This change does not claim that those older
chains or the retail whole-game tick scheduler now match the corrected formula.

### Attachment, rendering, and native type identity

**Confirmed:** drawing resolves the main and blood channel frames separately
at `0x43645b–0x4364a9`. It queues main FIN parts at `0x4365f2–0x436693`, then
blood parts starting at `0x436698/0x4366a7`, using the same owner transform and
team. The initial port represented
this as an attached ordinary mobj; that design was removed at the user's
request. The final renderer draws the spawned blood mobj through the same full
FIN layer path as other DC mobjs. `MF_NOBLOCKMAP` no longer forces FIN-based
mobjs into the raw-cell centered drawing path. Its own XYZ controls world sort
and placement; its copied team controls translation. No owner reference exists.

The old `blood_type` property and raw BLOO-cell states are gone. Actor defaults
now include canonical native type IDs for direct spawns; applying defaults a
second time preserves IDs loaded from native scenario records (including
commander variants). Damage dispatch reads **only the native type's prefix**
from the extracted GAMESTAT metadata, not its balance values or SPR basename.
Existing scenario/reinforcement type-to-actor approximation remains outside
this path; if that mapping disagrees with a retained native type, the native
type controls damage selection. No prefix alias repairs were added.

`dc_info_conv --blood-states` generates the shared state/label references from
all supported native FIN files, with 208 labels and 1,453 frame references.
Runtime availability still probes only A–G and even numeric suffixes. GRAY's H
is not selected; its absent F is not invented. SCGMBLOODA without a numeric
suffix remains unavailable. MNDHIV2 blood resolves from BLOO.FIN and TONG from
WATC.FIN. Machine types resolve HITC-bearing ranges. Every FIN command's source,
cell, offset, drawing mode, intensity, layer and flags stays in the existing
asset loader, rather than being duplicated in generated state data.

### Verification and reproduction

`test_blood_fin` checks selection gaps, cross-file lookup, native random values
and wrap, startup +1, ordinary `P_MobjThinker` playback, repeated independent
spawns, copied position/facing/team that remain fixed after recipient movement,
and survival after recipient removal. Its pixel reference draws decoded FIN
commands independently for TRSC, GRAY, BARR, REAP, HUBU and BLOO sequences across
changing spawn positions/facings/teams. Temporary logging in the initial port
confirmed the first Trooper random choice is BLOODE, starting at logical frame
557 (FIN 348), duration 4; that selection/playback is retained and diagnostics
were removed. `test_drop_fin_states` now permits **no** raw-cell exception for
persistent states. CLI tests compare JSON against raw FIN/SPR bytes, reject
malformed spans/ranges/selectors, and reproduce the catalog byte-for-byte.

```sh
make dc-info-conv
build/dc_info_conv --label TRSCBLOODA0 data/DCOLONY/ANIMATE/TRSC.FIN
build/dc_info_conv --cell 0 data/DCOLONY/SPRITES/BLOO.SPR
python3 tests/tools/test_dc_info_conv.py
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_blood_fin
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x423544' -c 'pd 29' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x423dd0' -c 'pd 65' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x41a728' -c 'pd 12' -c 's 0x41cb5a' -c 'pd 32' -c q data/DCOLONY/DC.EXE
```

Final verification: `make` builds all four games without warnings. The focused
blood, actor lifecycle, full FIN-state pixel coverage, Trooper rendering and
sprite-layout tests pass; Reaper's required movement cadence remains unchanged.
`make test-dc-info-conv` and `make dark-colony-info` pass. All four headless game
smoke checks pass; the final DC check and screenshot were repeated after the
spawn-and-forget correction. The blood reference screenshot and level screenshot
were inspected. `test_combat_and_harvest` passes its attack and hidden-target
checks, then retains its pre-existing failure to find a player Exploiter in the
initial mission fixture. `make tags` and `git diff --check` pass.


## September 9: projected sprite shadows

**Confirmed executable identity:** `data/DCOLONY/DC.EXE`, 566,272 bytes,
SHA-256 `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
Analysis used the existing broad `dc_exe.c` export followed by focused r2
`pdf`/`pd` and cross-references. PE linker version is 2.18; no Rich signature
occurs before the PE headers. Imports include DirectDraw, DirectSound,
DirectInput and Win32 APIs. **Inferred:** the EAX/EDX/EBX/ECX register argument
order, EBP established after saved registers, and `ret 8` for two additional
stack arguments in `0x45bf80` are consistent with Watcom register calling
conventions. Compiler version remains **unknown**; r2's generic `cdecl` label
and r2ghidra's argument names are not authoritative.

### FIN dispatch and ground anchoring

**Confirmed:** `0x44f95c` dispatches queue byte +0x17 through the jump table at
`0x44f944`. This is the FIN layer field, independent of the drawing mode:

| Layer | Native operation |
| --- | --- |
| 0 | Body only: `0x44fc62`, normal `0x45c060` or mirrored `0x45c41c` |
| 1 | Shadow immediately followed by body: `0x44fcd6`, shadow calls at `0x44fd13` / `0x44fd7b` |
| 2 | Shadow only: `0x44fea3`, calls `0x45cc04` / `0x45c7b0` |
| 3 | Separate prepass (`0x44f95c`); no projected shadow |
| 4, 5 | Other compositors; no projected shadow |

Shadow calls use the command's ground Y, while the body call adds the queued
Z word. The layer-2 subtraction reads queue word +0x10, explicitly cleared
at `0x44fb41`; this does not subtract the object's Z word at +0x12.
Layer 1 temporarily clears the alternate-clipping flag for its shadow.
Flags choose the mirrored routine; team color and intensity do not choose the
shadow colormap. `0x432ac0` enables shadows at `0x4e186d` only when its graphics
setting argument is 2. Both shadow entry points test that byte. open-rts uses
the enabled-shadow behavior; no new graphics setting was added.

**Disproven:** shadows are neither separate SPR assets nor black sprites with
an arbitrary alpha, ellipse, or hand-tuned positional offset. Layer 2 must not
also draw a colored body. Not every FIN layer casts a shadow: DROP's initial
movement body commands use layer 0. The initial HUMAN01/HUMAN02 screenshots
therefore show the arriving body without an invented dropship shadow.

### Integer projection and silhouette

**Confirmed:** normal shadow setup is `0x45c7b0`; mirrored setup is `0x45cc04`.
`0x45c7f0–0x45c84d` sets horizontal carry increment **128** and vertical repeat
increment **40**. Let `h`/`w` be the native SPR cell size, `B` the screen-space
ground bottom of its FIN command, and `X` the ordinary body left edge including
SPR displacement for the unmirrored command. For an unclipped cell:

- `H = h + floor(h * 40 / 256)` output rows;
- shadow top is `B - H`;
- first-row left is `X - floor(H / 2)`;
- each output row advances right by `floor(row / 2)`;
- mirrored drawing starts at `FIN_X + w - floor(H / 2)` and writes backwards.
  Thus its left edge is one pixel to the right of the unmirrored formula.
  This follows the endpoint stores at `0x460e62–0x460e76`, not a visual adjustment.

The span routines `0x45ba5a` / `0x463bc0` initialize byte accumulators to zero.
After consuming a source row, add 40 to the vertical accumulator. On carry,
reuse that row once; the reused row does not increment the accumulator. After
every output row, add 128 to the horizontal accumulator; carry advances the
destination by +1 in **both** reflected and unreflected paths. A 16-row source
produces source row sequence:

```
0 1 2 3 4 5 6 6 7 8 9 10 11 12 12 13 14 15
```

This is not identical to replacing the operation with floating-point scaling.
The control flow is at `0x45bb51–0x45bb9c` and `0x463cb7–0x463d02`.
For top clipping (`B < H`), setup uses `floor(B/2)` for the initial shear,
starts at screen row zero, skips `floor((H-B)*256/296)` source rows, and restarts
the byte accumulators. `0x45c8bb–0x45c8e2` verifies that divisor 296 is 256+40.

Negative RLE runs skip destination pixels. Literal runs ignore source colors
and process the covered destination pixels. The unrolled routine selected by
`0x457fa8` ends at `0x45681a`: load destination into AL, load `[EAX]`, store AL
back to the destination. Mirrored equivalents are selected by `0x462876`.
An audit of all 190 `SPRITES/*.SPR` files found **zero literal-zero bytes** in
compressed runs, so existing decoded nonzero indices preserve retail shadow
coverage without another mask allocation. Thirteen older raw files were
excluded from that compressed-run assertion; no new raw-format claim is made.

### Native palette lookup

**Confirmed:** `0x44a680` allocates and aligns the palette tables to 64 KiB;
`0x44a7c8–0x44a810` installs the base at `0x4841f0`, opens the terrain `.RMP`,
and reads **0x30000** bytes directly into it. `0x45bb00–0x45bb0b` loads this
base and forces AH to **0x48**, replacing the preceding palette/lighting byte.
The clipped and mirrored paths do the same at `0x45b460`, `0x4635cc`, and
`0x463c71`. For each covered pixel:

```
destination_index = RMP[0x4800 + destination_index]
```

Overlapping shadows apply this mapping again. The first bank's row 0x48 is
lighting level 9, team 0 in the native `(light*8 + team)*256` layout. This is
not a universal RGB multiplier: use the shipped terrain table.

| Asset | SHA-256 |
| --- | --- |
| DESERT.RMP | `450b62c07f54925f17b5e69bb26308f97d3237875b865e130451516e45478216` |
| JUNGLE.RMP | `386a427f1141f198f0d03abc9dae0fd76ae790cbaa478601002fe8069a4a1a56` |
| ATLANTIS.RMP | `5d7f64c5a62f1d9b171504993bffa9cf3300cb6208603c2cd1c2caf9c0225ce0` |
| HTRAIN.RMP | `f0bd17a7db3bf917154023b015f62e28c83ab9ff6a5dc284eadc8873e89629df` |
| PALETTE.RMP | `7b0fa7f515db2d5de1f13738d4d314047a66d56d9af86b9bd68d5075d35ca3b4` |
| FUEL.FIN | `6b32818cf91788b6ad2fc1854f7a3cf9196f28716390c3d8129cd9725ea32284` |
| DROP.FIN | `66e8da41ff0a47229c1a33db4aae9e7f37307ec943f5bbd860acc832b07fc433` |

Every inspected RMP is 196,608 bytes. Example DESERT row-0x48 mappings:
`0→0`, `1→23`, `32→54`, `64→180`, `96→98`, `128→130`, `138→98`,
`143→253`, `192→137`, `255→23`. FUEL.FIN byte 57,716 is a shadow-only
command: cell 0, offset (-43,22), mode 0, intensity 16, layer 2, flags 0.
The existing TRSC fingerprints apply; the native standing-frame render test
selects `TRSCSTAND0` through the loader's rotation definition (cell 2 in the
north-facing test view), with dimensions 21×41. Diagnostic output confirmed
47 shadow rows at ground bottom 56, top 9 and initial left 8.

A disk-command audit of FIN files with the current complete 22-byte command
layout counted layers 0/1/2/3/4/5 as 8858/10503/501/2591/2098/32058.
It excluded legacy/incomplete-layout files LIGHT2B, LIGHT3F, LIGHT1M, LIGHT3B,
LIGHT4B, LITE, LIGHT4F, LIGHT4M, ANIM, LIGHT3M, BUILDING, LIGHT2M and LIGHT1B.
These counts describe disk commands, not the number of visible runtime parts.

### Implementation, limits and reproduction

`w_spr.c` loads the 256-byte shadowmap with the existing terrain render tables.
`R_RenderSpriteShadow` uses the engine-owned indexed image, destination
colormap and native integer projection. FIN dispatch draws it immediately
before layer-1 bodies, draws only it for layer 2, and restores ground Z for
both. Other games have no shadowmap and retain their existing behavior.
The shared exact-RGB cache avoids repeated palette searches for both indexed
blending and shadows. Doom's `reference/DOOM/r_draw.c::R_DrawFuzzColumn` also
remaps destination indices through a colormap; DC's projection and source
coverage are concrete native requirements beyond that reference.

**Known renderer limits:** our framebuffer is RGBA. Destination colors are
converted to the nearest terrain palette entry before applying the exact RMP
row. Duplicate palette RGB values cannot recover the original index, and
colors produced by additive rendering/fog can be off-palette. Full byte-for-byte
retail framebuffer identity is therefore not claimed. The native shadow paths
also use 32-pixel column clipping from `0x45bf80`, deriving thresholds from
map-word bits 22–25, plus a per-pixel mask pointer at `0x4841e8`. The complete
producer/meaning of that mask remains **unknown** here and is not emulated by
this change. Shadows use our existing object order and SDL viewport clipping;
full native terrain occlusion and retail viewport edge conventions remain
separate renderer work. No retail runtime screenshot comparison was performed.

Reproduce instruction checks with:

```sh
r2 -q -e scr.color=0 -e bin.cache=true -A \
  -c 'pdf @ 0x44f95c' -c 'pdf @ 0x45c7b0' -c 'pdf @ 0x45cc04' \
  -c 'pdf @ 0x45ba5a' -c 'pdf @ 0x463bc0' -c 'pdf @ 0x44a7b0' \
  -c 'pd 12 @ 0x45680a' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --label TRSCSTAND0 data/DCOLONY/ANIMATE/TRSC.FIN
make build/bin/tests/dark-colony/test_sprite_shadows
env SDL_VIDEODRIVER=dummy OPEN_RTS_SHADOW_SCREENSHOT=/private/tmp/dc-shadow-trooper.bmp \
  build/bin/tests/dark-colony/test_sprite_shadows
```

Temporary `OPEN_RTS_DEBUG_SHADOW` diagnostics printed FIN layer/cell/table/Z,
ground coordinates, projection size, reflection and clipped source row during
verification; removed before commit. Focused tests cover projection, exact
row carries, reflection, transparency, overlap, top clipping, layer dispatch,
Z, all four terrain tables and an actual TRSC FIN standing-frame image.

Verification completed with `make` (all four binaries), `make tags`, all four
headless `--check` commands, Reaper/layout checks, the shadow test and the
existing sprite-layer, height, loading, Trooper and blood rendering tests.
Inspected HUMAN01/HUMAN02 screenshots and the native Trooper fixture BMP.
The full Dark Colony suite is not green: `test_combat_and_harvest` cannot find
its initial player Exploiter, and `test_game_model_headless` expects Human01's
initial Troopers immediately. Those mission-startup failures do not enter the
shadow renderer. A separate stale `test_thinker_level` reference to removed
`S_BLOOD1` was updated to explicitly enter the current ten-frame, four-tic
`S_TRSCBLOODA0_313` chain; that lifecycle test now passes.


## Grey blood uses body-only FIN layers

**Confirmed asset behavior (September 9, 2026):** every command in Grey's
BLOODA/B/C/D/E/G/H labels has layer **0**. Every command in Trooper's
BLOODA/B/C/D/E/F/G labels has layer **1**. The distinction is authored in FIN,
not selected by the BLOO source image, team, blood mobj type or renderer name
exceptions. The reason for the different authored values remains **unknown**.

The existing DC.EXE fingerprint applies:
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The previously verified queue dispatch at `0x44fc62` draws layer 0's body
only; layer 1 at `0x44fcd6` calls the shadow blitter at `0x44fd13` or
`0x44fd7b` before drawing its body. No new executable behavior is inferred
from the visual difference.

| FIN | SHA-256 |
| --- | --- |
| GRAY.FIN | `077887b708009109740a518bf8cff9c547a21145617dbf5dde575342fe5a641a` |
| TRSC.FIN | `eb94f6f3fff53b9f46f1540abf5287c11f83a7db7957d6288b2330b13e1f3b2a` |

First disk command offsets and command counts, in label order:

- GRAY A/B/C/D/E/G/H: offsets 85548/85768/85944/86120/86318/86538/86758;
  counts 10/8/8/9/10/10/9, all layer 0.
- TRSC A/B/C/D/E/F/G: offsets 88236/88456/88632/88786/88984/89204/89402;
  counts 10/8/7/9/10/9/9, all layer 1.

For example, GRAYBLOODA0 frames 357–366 and TRSCBLOODA0 frames 313–322
both use BLOO cells 0–9, mode 0, intensity 16 and flags 0. Their first
commands differ in placement (Grey -82,+5; Trooper -81,-1) and layer
(Grey 0; Trooper 1). The layer is the little-endian word at command +18.
The lack of Grey blood shadows is therefore consistent with the native
assets and verified dispatch, and no renderer override was added.

**Test correction:** `test_blood_fin` previously loaded sprites before calling
`load_render_tables`, leaving every cached sprite's shadowmap and indexed
blend table unset. Its passing pixel comparison did not exercise native
shadow composition. The fixture now loads tables first, asserts a valid
shadowmap, checks the two native blood-A layer values, and includes native
layer shadow/body dispatch in the direct-FIN reference rendering. The
separate shadow test remains responsible for projection/colormap correctness.
Temporary renderer diagnostics confirmed TRSC states 1706–1715 dispatch BLOO
cells 0–9 with layer 1/casts=1, while GRAY states 1259–1268 dispatch the same
cells with layer 0/casts=0; both use the same valid shadowmap. Diagnostics were
removed after verification.

Reproduce the asset observations and regression check:

```sh
build/dc_info_conv --label GRAYBLOODA0 data/DCOLONY/ANIMATE/GRAY.FIN
build/dc_info_conv --label TRSCBLOODA0 data/DCOLONY/ANIMATE/TRSC.FIN
make build/bin/tests/dark-colony/test_blood_fin
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_blood_fin
```

## Stationary shuffle versus animated travel (2026-09-09)

**Correction/user-required behavior:** interpreting every literal MOVE label as
a walking direction regressed the earlier turning fix. EXPL's standing state
was reduced to eight rotations, while both RUN states acquired sixteen rotations
and held the same body on every odd direction. The simulation already turns in
place in the standing state before translating in the run state. Its sprite
definitions must expose the stationary SHUF poses there. This supersedes the
no-merging/no-filtering presentation rule above; it does not undo loading every
FIN frame or separating states from renderer-owned resources.

**Confirmed asset data:** EXPL retains the fingerprint and offsets recorded
above. It has eight even STAND labels and eight odd SHUF labels (frames 0–15),
eight even MOVE ranges with two frames each (16–31), and eight odd singleton
MOVE labels (102–109). The extra MOVE labels do not supply additional two-frame
walk cycles. Sixteen stationary poses means STAND plus SHUF, not sixteen labels
literally named SHUF.

A label-table audit of retail 164-byte-frame FIN files found the following
STAND0 prefixes with SHUF labels. Ranges are inclusive; counts below come from
`end - start + 1`, not sprite-cell counts or guessed missing frames.

| Prefix | SHUF suffixes | MOVE ranges |
| --- | --- | --- |
| EXPL | All eight odd suffixes | Even: 2 frames; odd: 1 |
| TRSC | All eight odd suffixes | Eight even ranges, 8 frames each |
| TURR | All eight odd suffixes | Eight even ranges, 2 frames each |
| ENGI | All eight odd suffixes | Eight even ranges, 5 frames each |
| GRAY | All eight odd suffixes | Even 0/2: 7 frames; remaining even: 8 |
| XENO | All eight odd suffixes | Eight even ranges, 10 frames each |
| TRUK | Odd suffixes except 7 | Eight even ranges, 2 frames each |
| BARR | All eight odd suffixes | Even: 13,7,8,10,10,10,8,7 frames in suffix order; odd: 1 |
| ATRIL | All eight odd suffixes | Even: 10 frames except 12 has 9; odd 1/3/5: 1; other odd absent |
| REAP | All eight odd suffixes | Even: 8 frames; odd: 1 |
| SLOM | All eight odd suffixes | Eight even ranges, 2 frames each |
| ORTU | All eight odd suffixes | All sixteen animated: 7 frames except suffix 8 has 5 |
| SLUG | All eight odd suffixes | Even: 7 frames except 6 has 6; odd: 1 |

TRSC, EXPL, REAP, SLUG, ORTU, TURR, and GRAY fingerprints are recorded earlier.
Additional audited files under `data/DCOLONY/ANIMATE/`:

| File | SHA-256 | Label table byte offset |
| --- | --- | --- |
| BARR.FIN | `08ef8a38d3d0ba5629dcd58c91441569dde7c4ed09c60925b4a86d3d33c65894` | 104 |
| ENGI.FIN | `e2f29845b5dcc6d4063b734856eebca89fcce83682fa9ae96b3e16c0969ad375` | 40 |
| XENO.FIN | `2c4c436d26db6a49d7b46ce12bcf55a46adcf7e6239a6c31dd772bbf0d6a6f84` | 48 |
| TRUK.FIN | `6dc904c057dd02c87ce733e3a8e3b940b96b505cef6d850c0ce47ff6b65b32e2` | 24 |
| ATRIL.FIN | `84bc2c0a62db56cd2eed1316148d3f08a4d6d8d69a280ffaf46d7b55779e7455` | 32 |
| SLOM.FIN | `54b62a8a750695fcfb2076095ea7bd46c466da6b467bb2ee7fef74fcdce40984` | 32 |

**Implementation:** the shared FIN definition builder fills missing STAND
directions using that prefix's SHUF labels. If MOVE0 is animated, singleton
MOVE ranges are omitted from its walking rotations. Complete eight/sixteen
animated direction sets retain their native range lengths; shorter animations
hold their last frame. ORTU therefore keeps sixteen animated walking directions.
No unit names, new frames, timing constants, or state-table metadata are added.
All raw cells and individual FIN records, including SHUF and singleton MOVE,
remain addressable. Existing state selection chooses stationary versus travel.
The EXPL southeast deploy turn, harvesting presentation, and Reaper timings
remain unchanged.

**Unknown/limits:** this is the user's explicit open-rts presentation contract.
It does not establish DC.EXE's native SHUF dispatch, change the prior verified
literal-name lookup at `0x00423a50`, or port its 32-slot nearest-angle fallback.
No new executable trace was performed. The missing TRUK SHUF7 remains missing;
its incomplete sixteen-pose set still resolves to eight standing rotations.
Pathfinding/translation and turn timing are unchanged; the fix selects animation
facings, not a new grid movement algorithm.

**Diagnostics and verification:** temporary `OPEN_RTS_DEBUG_FIN` logging printed
prefix, range, stationary/travel classification, and installed rotations. It
confirmed EXPL STAND=16/MOVE=8, TRSC STAND=16/MOVE=8, and ORTU STAND=16/MOVE=16;
logging was removed. The definition regression compares every selected frame's
native command layers, offsets, flips, remap, intensity, and delay for TRSC,
EXPL, REAP, BARR, SLUG, and ORTU. The movement regression now loads EXPL.FIN and
checks actual SHUF bodies while stationary, then eight rotations on translation.

`make`, FIN/SPR loading, definition, movement, complete FIN-state rendering, and
sprite-layout tests pass, including Reaper timing. The DC headless check passes;
the HUMAN01 screenshot was visually inspected for rendering integrity (it is
not a turning demonstration). The before/after 461-path catalog has identical
pixels, team translations, palettes, geometry, and anchors for all 447 successful
loads, with the same 14 failures. Exactly 52 complete definition fingerprints
change, the SPR/FIN pairs of the same 26 stems listed in the earlier audit.
Tags were regenerated and `git diff --check` passed.

Reproduce the label evidence and focused regressions:

```sh
build/dc_info_conv --labels data/DCOLONY/ANIMATE/EXPL.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/ORTU.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/TRUK.FIN
make build/bin/tests/dark-colony/test_sprite_definitions \
     build/bin/tests/dark-colony/test_flow_field_movement
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_definitions
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_flow_field_movement
```

## Vent and beacon mobj states and vent origin (2026-09-09)

**Origin correction (September 12):** the `y-0.5` attachment described below
compensated for the old terrain-row transform. With the corrected terrain
rectangles it displaces the plume one row down. See “HUMAN02 sprite offsets
after terrain-row correction” below; attachment now uses the SCN cell center.

**Confirmed regression in open-rts:** the scenario object pass skipped types 40
and 84. Resource loading left both vent decoration indices at -1, and no code
created the referenced glow/smoke decorations. Human02 diagnostics reported
`(69,48), rate=22, amount=12000, active=1` and `(53,27), rate=15,
amount=7000, active=1`, both with `glow=-1, smoke=-1`. Only the crater already
present in the terrain remained visible. These are missing world objects, not
missing SPR pixels or a failure of TRSC/GRAY's shared FIN layer renderer.

**Confirmed native asset content:** `ANIMATE/VENT.FIN` SHA-256
`9f43206aba24f71a4a0cb7df841e09ebde2a243dc20310cd34644fed2c3ea84a`
contains 39 frames and two labels: NOTHIBAGAIN (0–18) and VENTSTAND0 (19–38).
The standing label contains PUFF, VENT2, GLIT and SMSP commands together; frame
23 has a second PUFF command. Frame 19/20 raw delays are 26, and subsequent
standing delays are zero. VENT2 cell 0 stays at (-40,12), layer 0, with intensity
15 on frame 31 and 16 elsewhere. There is no attached/exhausted FIN label, and
no VENT crater body command in this sequence. NOTHIBAGAIN has different offsets
and two simultaneous smoke streams; it is not evidence of a harvesting state.
`SPRITES/VENT.SPR` SHA-256
`dfb4454f2f19928a3c522db50a4f039c3677258df1b227ba6fc70b60a22b31c5`
has four raw cells, so VENTSTAND0 uses logical sprite frames 23–42.

**Confirmed engine origin error, corrected:** initially spawning the vent mobj
at `fvec2_cell_center(resource.cell)` put the whole animation one map row above
the crater. The existing resource record explicitly separates the SCN/script
key `cell` from its visual/harvesting `attachment = (x+0.5, y-0.5)`. The mobj now
uses that attachment as its position, just as harvesting does. No command,
SPR displacement, layer selector, sprite bounds, or render offset is modified.
The focused Human02 screenshot shows the VENT2 light inside the opening with
PUFF above it. This uses the existing engine attachment contract; the exact
retail relationship between editor stamp placement and animation origin has
not been established by this audit. Earlier REFERENCES notes applying disY or
negating FIN Y to this plume are superseded by the shared FIN placement contract.

**Requested engine behavior:** each vent is a persistent MT_VENT in thinkercap.
A_DC_Vent uses ordinary state entry actions to select the looping complete
standing FIN sequence, a hidden attached state, or a hidden exhausted/dormant
state. Hidden states retain the terrain crater and poll for renewed activity;
removal/death/departure of the harvester resumes an available vent. The attached
state suppresses the whole free-vent animation, without manufacturing a work
light or extracting a subset of FIN commands. Exact retail attachment visual
behavior remains unknown. Delays use the previously verified native conversion
and default 66 ms clock (see the damage-channel timing correction above), giving
87 engine tics for this loop. Active-state changes are checked at FIN frame
boundaries; inactive states check each tic. This is state-machine scheduling,
not a newly inferred retail transition delay.

**Confirmed beacon data:** BEAC.FIN SHA-256
`034a2fbe82bb7554b74952e735f038b77c2dfda5fc33889367236973cea24dac`
and BEAC.SPR SHA-256
`52b3185f84d793753ed5dc6fe9b33010f37e49028dd4cfe8e57ec23370d5a5e4`.
BEAC.FIN has BEACSTAND2 frames 0–1 (raw delays 6,0),
BEACSTAND14 frames 2–3, two DIE ranges, two SCRCH ranges, and BEEKSTAND2/14.
BEACSTAND2 frame 0 draws BEAC cell 0 at (-50,14), layer 1; frame 1 adds cell 1
at (-50,-42), layer 5. MT_BEACON loops the complete first standing sequence
(logical frames 2–3, 2/4 engine tics). Thus the base persists while its authored
light switches with the FIN frame; there is no decoration blink flag, separate
effect mobj, or renderer clock. Type-84 Human01/Human02 rows load through the
ordinary scenario object spawn path at cell centers. Retail choice between
the two authored facing labels was not established here; both remain loaded.

**Confirmed executable initialization:** executable SHA-256 remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The existing r2ghidra dump led to spawn routine 0x419d44. Exact instructions at
0x41a048 initialize object byte +0x2c to 1. At 0x41a08c–0x41a0a1, a supplied
health <= -1 selects the type table health at `0x4ec8c4 + type*0x118`, then
stores object +0x0c. Negative SCN health is a default-health sentinel, not a
hidden-object flag. The old `object.status < 0` visibility assignment is removed
from the common scenario spawn path; this matters for beacon rows ending
`84 0 -1 0`. Reapplying an unchanged ActorType also no longer overwrites live
mobj flags, which otherwise cleared a vent's state-selected hidden flag.
Doom's P_SpawnMobj initializes flags once and leaves subsequent state actions
in control; the same lifecycle is used here.

**Further native evidence / limits:** searching the assertion string at
0x46e3ac located the mining path at 0x412c5a. Instructions 0x412bfe–0x412c11
compare remaining amount at vent +0x0c against the signed rate at +0x32;
0x412c17–0x412c24 calls 0x4154c0 on the referenced vent on exhaustion.
0x412c2e–0x412c58 checks map bit 26 at the vent's integer x/z coordinates and
0x412c9d–0x412cd2 clears it. The full removal routine and rendering implications
of this map bit remain unknown; the requested persistent exhausted mobj does
not claim to duplicate native removal. The generic FIN loader at
0x423745–0x42375f still converts X*8 and Y*-8, and draw queue code
0x436660–0x436687 adds those offsets to the object's position. No new vent-only
FIN coordinate rule was found.

Reproduce with:

```sh
build/dc_info_conv --label VENTSTAND0 data/DCOLONY/ANIMATE/VENT.FIN
build/dc_info_conv --label BEACSTAND2 data/DCOLONY/ANIMATE/BEAC.FIN
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x41a048' -c 'pd 47' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 's 0x412bfe' -c 'pd 65' -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_vent_states
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_vent_states
```

The test checks every active vent frame's complete decoded commands and timing,
animated pixels against bare terrain, attached/exhausted pixels against the
unchanged terrain, harvester departure/removal, actual resource depletion,
persistence, native `newrate 12 11 68` reactivation, and beacon base/light frames.
It writes `/private/tmp/vent-active.bmp`, `vent-exhausted.bmp`, and `beacon-lit.bmp`.
The old script lookup incorrectly excluded dormant vents; newrate now searches
SCN identities including inactive vents and updates their active status.

**Verification:** `make`, `make tags`, the headless Human02 `--check` and
`--screenshot`, and `test_dark_colony_sprite_layout` pass. The full Dark Colony
suite passes the new vent/beacon test, complete FIN-state coverage and the
TRSC/GRAY pixel checks. Its two failures also reproduce using binaries rebuilt
from unmodified `ba5092f` against the same assets: `test_combat_and_harvest`
cannot find the player Exploiter, and `test_game_model_headless` counts zero
initial Human01 Troopers where it expects 32. These scenario-model failures
are not introduced by this change.

## Restore city FIN initialization and native slot positions (2026-09-09)

**Confirmed, executable and history:** the city geometry was not lost. The table
at VA `0x475b64` in `data/DCOLONY/DC.EXE` remains identical to
`city_slot_offset()` in `w_map.c`. Executable SHA-256:
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`
(566272 bytes). This restores findings recorded in `db463f4` (2026-08-31),
also checked against the pre-September-8 loader in `8aabd1b`.

| Slot | Native pixel offset | Human base module |
| --- | --- | --- |
| 0 | (-64, 15) | EXCOPOD |
| 1 | (0, 0) | BRRKPOD |
| 2 | (32, 64) | ROBOPOD |
| 3 | (64, 10) | SCNCPOD |
| 4 | (-32, 65) | RSCHPOD |
| 5 | (0, 32) | TOWR |
| 6–14 | (0, 0) | remaining city slots |

The constructor `0x4412d4` uses the second `%AISlots` pair, stored at team
`+0x2c/+0x30`. Instructions `0x44145a..0x4414b3` compute signed 8.8 object
coordinates as `anchor * 256 + slot_offset * 8`. Slot lookup uses two dwords
per pair (low signed words are consumed); native type lookup is at `0x475f9c`,
indexed by race, upgrade, and slot. At `0x4414f6`, slot 5 bypasses the occupancy
loop. Unlike mobiles (`0x419f1a..0x419f3e`), cities do not add `0x80` to center
their coordinates. Human02's anchor is `(56,55)`, giving EXCOPOD
`(54,55.46875)`, Barracks `(56,55)`, and TOWR `(56,56)`.

For city object indices below 120 and slots below six,
`0x43654f..0x436567` calls `0x441080` to recover `slot_offset * 8`.
Queue construction then uses:

```text
0x436662..0x436675: draw_z = object_z - slot_z * 8 + FIN.runtime_y
0x43667c..0x436687: draw_x = object_x - slot_x * 8 + FIN.runtime_x
```

Thus the scattered coordinates are intentional gameplay positions. FIN
commands use the common city origin. Ordinary depth-key setup at
`0x4365a7..0x4365c0` consumes object Z before this subtraction. One separate
branch, `0x43657b..0x4365a5`, tests team field `+0xbb8 == 1` and slot 2 and
subtracts `0x108` before sorting; its complete condition semantics remain
**unknown here**, and this correction does not claim to reproduce that branch.

**Confirmed source regression:** `23cbabb` replaced the loader's
`P_SetMobjState()` call with an authored state ID/tic assignment followed by
`P_InitMobj()`. City types are configured by `ActorType` with IDs 1000–1015,
outside `mobjinfo[]`; initialization returned before copying sprite/frame.
Temporary `OPEN_RTS_DEBUG_CITY` logging at spawn showed Human02 EXCOPOD,
Barracks and TOWR with the correct states (1, 9, 11), but all had sprite `-1`
and frame `0`, instead of `(SPR_HUBU,19)`, `(SPR_HUBU,38)`, `(SPR_TOWR,1)`.
TOWR's persistent state never transitioned to repair its visuals. Raw SPR
cell zero explained both the duplicate pod appearance and the misplaced tower.
The diagnostic was removed after confirming the corrected values.

Initialization now applies an explicitly supplied valid state even when no
`mobjinfo` defaults exist. It preserves tics and does not run actions, following
`reference/DOOM/p_mobj.c`'s `P_SpawnMobj` initialization contract. The loader
also retains native physical coordinates for sorting and cancels slot offsets
only through the object's render offset. In bottom-up projection this is
`(-slot.x, slot.y + g_cell_h)`; the existing terrain-row conversion now uses
DC's actual 32-pixel cell instead of the engine's stale 24-pixel `CELL_H`.
FIN command offsets themselves and terrain geometry are unchanged.

**Superseded September 12:** the extra `g_cell_h` was an engine terrain-row
compensation, not part of the native slot subtraction above. After `67d3c98`
corrected terrain rectangles it must be removed from loaded and produced
cities. The shared FIN origin is now exactly the city anchor.

Human TOWR now uses slot 5, as the type/geometry table specifies, rather than
copying EXCOPOD's slot-0 physical position. The existing synthesized-tower
policy is retained for both races, but an explicitly populated tower slot no
longer creates a second human tower. The retail justification for synthesizing
a missing tower, the first-AISlots fallback, and dynamic-object tower companions
was **unknown / preserved** at this point. The September 9 phantom-city
investigation below disproves the first-AISlots fallback and identifies the
native tower-enabling branch; dynamic-object tower companions remain unknown.

**Confirmed native assets:** the existing SCNCPOD, SCNCPOD2 and ROBOPOD2 idle
states were not selected for starting objects. They are now selected alongside
new ROBOPOD and RSCHPOD idle chains from `HUBU.FIN`:

| Exact FIN label | Native frames | Logical frames (19 SPR cells) |
| --- | --- | --- |
| ROBOPODSTAND0 | 48–67 | 67–86 |
| ROBOPOD2STAND0 | 68–87 | 87–106 |
| SCNCPODSTAND0 | 22 | 41 |
| SCNCPOD2STAND0 | 24–25 | 43–44 |
| RSCHPODSTAND0 | 9–17 | 28–36 |

The two new chains retain all FIN commands. ROBOPOD has raw delay zero in every
frame; RSCHPOD has zero except raw 80 in frame 17. Native delays are 2 and 12,
respectively; durations use cumulative 66 ms native-to-30 Hz boundaries, as
already established in the native damage timing findings. HUBU/TOWR asset
fingerprints are listed in the complete FIN-state findings above. TOWR's
single command supplies offset `(-36,-9)` relative to the common origin;
EXCOPOD's initial body command is `hubu/0 (-114,12)`, and Barracks is
`hubu/4 (-36,37)`, explaining why raw-cell fallback cannot position them.

**Disproven:** missing geometry table, a city-only half-cell adjustment, or
moving the terrain to assemble the base. The older mixed Human02 anchor
`(56,53.5)` and centered `(56,55.5)` both contradict the constructor. The user
screenshot and new local Human02/Human03 renders establish the visible
regression/correction; they are not retail screenshot equivalence evidence.

Reproduce the native evidence and regression:

```sh
r2 -q -e bin.cache=true -c 'pxw 120 @ 0x475b64' \
  -c 'af @ 0x4412d4' -c 'pdf @ 0x4412d4' \
  -c 'pd 42 @ 0x43654f' -c 'pd 25 @ 0x436650' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --label ROBOPODSTAND0 data/DCOLONY/ANIMATE/HUBU.FIN
build/dc_info_conv --label RSCHPODSTAND0 data/DCOLONY/ANIMATE/HUBU.FIN
make build/bin/tests/dark-colony/test_city_layout
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_city_layout
```

The city test loads Human02 and Human03, checks initial FIN visuals for human
and alien buildings, verifies the player's native slot positions and shared
projected origin, checks the two new FIN timelines, and writes
`/private/tmp/city-human02.bmp` and `/private/tmp/city-human03.bmp` for visual
inspection. `test_mobj_states` protects action-free authored-state initialization.
`make`, `make tags`, Dark Colony `--check`, and the game screenshot pass.
The full Dark Colony suite retains the two previously reproduced baseline
failures: missing Human01 initial Troopers (`test_game_model_headless`) and
missing player Exploiter (`test_combat_and_harvest`). City, sprite layout,
complete FIN states, Trooper/Grey rendering, and vent/beacon tests pass.

## Register building mobjs and restore Barracks production (2026-09-09)

**Implementation correction, superseding the compatibility part of the city
repair above:** all sixteen city/building types now live in the contiguous
`info.h` mobj enum and have designated `mobjinfo[]` entries. Their native type
numbers remain unchanged in `native_type_id`; engine building IDs 1000–1015
and the sidebar/production copies of those IDs are removed. `P_SpawnMobj`
selects their spawn states normally. The loader's separate building-state
switch and sprite reset, and the out-of-table initialization allowance in
`P_InitMobj`, are removed. Native city slot geometry remains unchanged. Human building ActorTypes also
name HUBU rather than the obsolete SHORTCIT placeholder. Starting objects retain the existing authored ActorType speed instead of overwriting it
from the GAMESTAT table; building health/flags match the authored ActorTypes.
This follows Doom's action-free spawn initialization in
`reference/DOOM/p_mobj.c`, rather than adding another city initialization path.

**Confirmed native asset addition:** `DISHSTAND0` is FIN frames 0–16. `DISH.SPR`
has three raw cells, so the complete logical frames are 3–19. All seventeen
frames have zero raw delay (two native ticks); their cumulative 66 ms timing
is 67 engine tics. The base command is `dish/0 (-19,17)`; subsequent commands
include GLAT and DISH parts. Even the distant parts in frames 13/14 remain
unaltered. This lets the communications building initialize through an ordinary
FIN state rather than a raw SPR fallback. SHA-256 fingerprints:

- `ANIMATE/DISH.FIN`: `8c6977818f28b55d79b41c583dd47de30c8d80802e26f353dfad2d64507ecaf9`.
- `SPRITES/DISH.SPR`: `6ae4521f43fa6e3b031704f847e1f7f1df53cd4cc24b3712aa47c75cbf45c80f`.

**Confirmed production regression from source/history:** `e80cf56` and
`51219fd` contain the earlier Barracks release and handoff work. The later
complete-FIN migration (`471ac3b`) made release frames logical HUBU frames
45–66, while both production callers still searched all group-6 states for
raw frame 12. This is not a valid identity lookup: unrelated DROP states also
contain frame 12. The handoff scan also still expected individual TRSC states
and had zeroed its command coordinates, so it could never recover the final
TRSC part from a complete HUBU FIN frame.

The Barracks now enters the named `S_BRRKPOD_BUILD_TRSC1` sequence. Returning to
its ordinary spawn state runs `A_DC_ProductionReady`, which signals the
production queue. Both the model and interactive-driver paths consume this
signal to spawn an ordinary `MT_TROOPER`, copy team/owner, emit model events
where applicable, and advance the queue once. The separate release millisecond
timer and raw frame/group searches are gone. If terrain blocks the native exit,
production waits and retries that exit; it does not spawn in an unrelated free
cell or replay the animation. Existing post-release unit-spacing orders remain.

**Confirmed FIN sequence and corrected timing:** `HUBU.FIN/TRSCBUILD0` has
22 inclusive frames (26–47), all raw delay 6. The multiplier-15 correction at
DC.EXE `0x42356b..0x42358d` and the default 66 ms clock at `0x41a728` apply:
one native tick per frame, 44 cumulatively rounded engine tics in total.
The previous 35-tic value inherited the disproven 19 Hz interpretation.
Executable fingerprint remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.

| Native frames | Authored commands |
| --- | --- |
| 26–28 | HUBU door cells 12, 13, 14 at (-36,27) |
| 29–34 | HUBU cell 15 and TRSC cells 72,16,24,32,40,48 at (-156,36..58) |
| 35–37 | HUBU cells 14,13,12 and TRSC cells 56,64,72 at (-156,57..59) |
| 38–43 | TRSC cells 16,24,32,40,48,56 at (-156,68..79) |
| 44–47 | TRSC cells 8,1,2,18 at (-155,78), (-154,80), (-153,79), (-143,79) |

**Confirmed presentation coordinates:** the ANG90 spawn facing resolves to
native `TRSCSTAND8`, whose command offset is `(-159,0)`. `TRSCSTAND0` and
`TRSCSTAND2` use `(-159,4)` and are not the standing pose selected at this
handoff. The final release part minus the selected standing command gives
`(16,79)` pixels. Include the producer's render offset before converting Y
back into bottom-up world coordinates:

```text
pixel_delta = producer.render_offset + (-143,79) - (-159,0)
spawn = producer.position + (pixel_delta.x / 32, -pixel_delta.y / 32)
```

For the Human02 Barracks this is `(56.5,51.53125)`, with pixel delta `(16,111)`.
The checked-in offsets are literal native FIN commands, not tuned constants;
`test_barracks_production` reads both FIN files independently and checks the
actual emitted mobjs against their command delta. Ignoring the producer's
32-pixel city-row render offset would create a one-cell jump at release.
Temporary production logs confirmed state 12 (`S_BRRKPOD_BUILD_TRSC1`), the
exact delta/position above, and one handoff per queued Trooper. Logs were removed.

**Coordinate correction September 12:** removal of the obsolete city-row
compensation changes HUMAN02's delta to `(16,79)` and handoff position to
`(56.5,52.53125)`. The formula and FIN commands remain unchanged; the release
animation and spawned Trooper move together. See the investigation below.

**Confirmed user flow:** the focused test loads Human02, waits for its native
Exploiter delivery, rejects a Trooper order below 350 Petra-7, issues a harvest
command, observes mining income, buys two queued Troopers for 700, and checks
all 44 release tics per unit and exact spawn positions. It additionally clicks
the actual sidebar Trooper button and ticks the interactive production path,
including a temporarily blocked exit. Mission combat is disabled after the
Exploiter arrives to isolate production: an initial test run retained a pointer
to a Barracks that enemy attacks had destroyed while it waited for more money.
That was a test-fixture lifetime error, not an ignored sidebar click.
The earlier combat/harvest test now identifies the Exploiter by its mobj type;
its obsolete `EXPL.SPR` substring check missed the normal `EXPL` state sprite.
It now passes without bypassing the mission or granting money.

**Unknown / preserved:** the retail caller-side distinction between construction
and troop release at `0x438c95..0x438d16` / `0x441430..0x441450` remains only
partially traced, as in the earlier report. This task preserves the full
22-frame Barracks presentation and its engine training-time policy (cost*10 ms).
It does not establish native training duration, animation startup mode, or
post-exit spacing behavior. In particular, the last ten FIN frames contain only
TRSC commands; no extra persistent closed-door layer is invented for them.

Reproduce asset inspection and verification:

```sh
build/dc_info_conv --label TRSCBUILD0 data/DCOLONY/ANIMATE/HUBU.FIN
build/dc_info_conv --label TRSCSTAND8 data/DCOLONY/ANIMATE/TRSC.FIN
build/dc_info_conv --label DISHSTAND0 data/DCOLONY/ANIMATE/DISH.FIN
make build/bin/tests/dark-colony/test_barracks_production
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_barracks_production
```

The test writes `/private/tmp/barracks-{closed,open,exit,released}.bmp` for visual
inspection. Building registration/initialization is covered by `test_city_layout`;
`test_drop_fin_states` compares every Barracks FIN frame's layers and pixels,
and `test_dark_colony_sprite_layout` checks the release duration and preserved
Reaper timing. The full suite's remaining pre-existing failure is Human01's
initial-Trooper assertion in `test_game_model_headless`.


### September 9: phantom cities at AI locations

**Confirmed bug:** the extra green human base left of Human02's player city
and alien base above it were spawned by the first-AISlots fallback, introduced
in commit `3f6665c`. They belong to teams 4 and 2 respectively. An active team
and populated `%City` values do not suffice to enable a city at its AI location.
The earlier assumption that this fallback restored allied cities is **disproven**.

Primary evidence: retail `data/DCOLONY/DC.EXE`, 566272 bytes, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`;
scenario loader `0x41a61c` and city constructor `0x4412d4`. Checked the cached
r2ghidra decompilation against fresh radare2 instruction disassembly.
Here `EDI` is the native team record, `level + 0xb98 + team * 0xe30`.

- `0x41abb7..0x41abce` reads the first `%AISlots` pair into team `+0x34/+0x38`.
  `0x41abe6..0x41abfa` reads the second pair into `+0x2c/+0x30`, the city anchor.
- `0x41ac1d..0x41ac32` copies the city pair into the first pair only when both
  first-pair components are zero. The native fallback runs in the opposite
  direction to the removed loader code; it never invents a city from an AI pair.
- After parsing a city slot, `0x41ad47..0x41ad52` tests city X at `+0x2c`.
  Zero branches to `0x41ac95`, clearing both the slot value at
  `+0x3c + slot*4` and upgrade at `+0xc4 + slot*4`. Constructor
  `0x441337..0x441341` rejects a zero slot value by clearing the object's
  active byte `+0x2c` and returning. Thus these are absent cities, not cities
  which should be spawned at world origin or shifted to the first pair.
- `0x41abff..0x41ac16` sets team bytes `+0xdb2/+0xda4` when either city
  component is zero. Their full gameplay meaning remains **unknown**.
- **Confirmed tower evidence:** `0x41acde..0x41ad25` requires both city
  components nonzero and applies mode/team conditions before writing slot 5
  value `+0x50 = 1`, upgrade `+0xd8 = 0`; otherwise both are cleared.
  This establishes native tower synthesis. The complete meaning of mode
  `level+0x14a0` and team flag `level+0x1524+team` remains **unknown**;
  this fix does not claim to port that entire policy.

Human02's active team records and diagnostic results:

| Team | First (AI) pair | Second (city) pair | City after correction |
| --- | --- | --- | --- |
| 0 | (61,53) | (56,55) | Present |
| 1 | (36,57) | (0,0) | Absent |
| 2 | (56,61) | (0,0) | Absent |
| 3 | (31,60) | (0,0) | Absent |
| 4 | (50,55) | (0,0) | Absent |

Temporary `OPEN_RTS_DEBUG_CITY_ANCHOR` logging confirmed that all four empty
city pairs selected their AI coordinates before the fix and were suppressed
after it. Logging was removed. Human03 independently preserves legitimate
cities for teams 0 `(75,6)`, 2 `(10,87)` and 7 `(14,7)`, while rejecting team 1's
empty city pair despite its AI location `(24,51)`. `test_city_layout` checks
these exact team sets, in addition to physical slot geometry and FIN origins.
Explicit scenario objects (including communications dishes) still load normally.
The corrected Human02 render was inspected: both pictured extra bases and their
towers are gone, while the player city remains assembled at its native anchor.

Reproduce:

```sh
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x41a61c' -c 'pdf @ 0x41a61c' -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_city_layout
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_city_layout
```

The test writes `/private/tmp/city-human02.bmp` and `/private/tmp/city-human03.bmp`.


### September 9: resolve the stale Human01 headless assertions

**Confirmed test error, not missing startup units:** `HUMAN01.SCN` places
30 native type-8 Greys: 15 for team 2, 12 for team 3, and 3 for team 4. It
places no player Troopers. `HUMAN01.TRO` block 8, condition `(c>0)`, issues
`reinforce 0 22 2 0 4 69 1 0 0 0 0 0 0` at line 49: four type-0 infantry and
one type-69 commander. The current engine maps both native types to
`MT_TROOPER`. The assertion requiring 32 player Troopers before the first tic
was introduced by `485a81a`; that commit replaced the prior 30-Grey assertion
without supporting scenario evidence. It was wrong, not an accepted mission
startup limitation. Earlier reports of this pre-existing failure are historical;
the failure is now resolved.

Asset SHA-256 fingerprints:

| Asset under SCENARIO/HUMAN | SHA-256 |
| --- | --- |
| HUMAN01.SCN | `af82c538181ca182481562dfa75ff1f39038a58445b019cd6a52426b33e968e7` |
| HUMAN01.TRO | `f7fb1c67d68eaa4207ec5053ad7289608f43ca6d631a9d0d45ff3f260011a1a0` |
| HUMAN02.SCN | `bed27b613d20fb8b2533369d949adb4e90b96922372e7df3e7957140d44c90ab` |

Temporary `OPEN_RTS_DEBUG_HEADLESS` logging printed every Human01 initial
mobj's type, owner, sprite and hidden flag: 30 enemy `MT_GREY`/GRAY objects,
three allied city parts and the player beacon, with zero player Troopers.
After correcting that expectation, the test advanced through the real mission
script and observed the dropship and all five opening infantry objects before
selecting a Trooper and issuing its move order. No runtime spawn code or
mission timing was changed. Retail distinctions for the commander beyond the
existing type-69 mapping were not investigated here.

**Additional stale checks uncovered:** the old test returned at Human01's
first failure and never checked Human02/03. Their snapshot sprite assertions
still compared `SPRITES/DISH.SPR`, `SPRITES/HUBU.SPR`, `SPRITES/TOWR.SPR` and
`SPRITES/ALBU.SPR`, while ordinary FIN-state mobjs expose stems `DISH`, `HUBU`,
`TOWR` and `ALBU`. These checks now follow the existing sprite registry contract.
Human02 has ten native type-8, team-2 records with health -1. The old test
mistook these for hidden placeholders. As established in “Confirmed executable
initialization” above, retail `0x419d44` sets active byte +0x2c at `0x41a048`
and resolves negative health from the type table at `0x41a08c..0x41a0a1`.
The executable SHA-256 remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
This task reuses that previously verified disassembly, rather than claiming a
new native discovery. Human02 diagnostics confirmed ten live enemy Greys,
GRAY sprite, hidden=0, HP=800. The test now checks their exact count, owner,
visibility and positive health. Diagnostics were removed before committing.

The three mission checks now run even if an earlier mission check fails;
each reloads its own level. Removed unused test helpers and an obsolete log
that counted the same mobj list twice as separate units and effects. Verification
includes the complete Dark Colony suite and sprite-layout tests, with no
remaining failures:

```sh
make
make tags
SDL_VIDEODRIVER=dummy make test-dark-colony test-layout
SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
```

## Human city damage, fire and explosions (2026-09-09)

**Confirmed executable:** 566,272-byte retail `DC.EXE`, image base 0x400000,
SHA-256 `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
Focused r2 disassembly of `0x413620`, `0x4385f8`, `0x4154c0`, `0x415618`,
`0x423c34` and `0x423dd0` establishes the following behavior.

### Health selection and persistent fire

**Confirmed:** city idle action `0x413620` reads the native type's maximum HP
at type-table +0x44 (`0x413679`), and remaining HP at object +0x0c. While main
animation mode at object +0x1a is 1, it leaves that animation running
(`0x413685–0x413688`), protecting production/release animations. Otherwise:

| Remaining HP | Type-table animation | Native label |
| --- | --- | --- |
| HP > `(maxHP * 11) >> 4` | +0x80 | STAND |
| `(maxHP * 5) >> 4` < HP <= `(maxHP * 11) >> 4` | +0x88 | BURN |
| HP <= `(maxHP * 5) >> 4` | +0x84 | SCRCH |

The apparently reversed BURN/SCRCH order is **confirmed**, not a typo:
`0x4136ad` branches on signed `HP <= high`; `0x4136d4` branches on signed
`low >= HP` to the +0x84 load at `0x4136de`. The intervening branch loads
+0x88 at `0x4136d6`. Loader `0x438d20–0x438d9e` associates SCRCH with +0x84
and BURN with +0x88. Missing SCRCH makes both entries use STAND
(`0x438dc3–0x438ddb`); missing BURN makes it use SCRCH
(`0x438da0–0x438dac`). Do not substitute HIT labels or assume names imply
increasing severity. Examples for the 2400-HP Barracks: 1651 -> STAND,
1650 -> BURN, 751 -> BURN, 750 -> SCRCH.

`0x4136e4–0x4136e6` selects mode 0 (loop), not a one-shot hit effect.
`0x423c39–0x423c47` preserves an unchanged label/mode's frame and timer.
**Consequence:** fire persists at damaged HP without another attacker or
another hit. FIN commands already combine the damaged body, fire, smoke and
other parts; no separately positioned generic flame mobj is necessary.

### Native assets and duplicate-label trap

**Confirmed:** `ANIM.DAT` lines 8 and 9 load `burn.fin` and `burn2.fin`.
`burn3.fin` is absent. Scanning every file without respecting the index finds
a tempting but wrong one-frame `BRRKPODDIE0` in BURN3. The indexed BURN2 label
is the actual 35-frame sequence. The committed exporter uses ANIM.DAT and
rejects duplicate selected labels.

| Building prefix | SCRCH FIN frames | BURN FIN frames | DIE FIN frames |
| --- | --- | --- | --- |
| EXCOPOD | BURN 170–185 | BURN 186–201 | HUBU 191–219 |
| BRRKPOD | BURN 301–320 | BURN2 57–76 | BURN2 112–146 |
| ROBOPOD | BURN 88–107 | BURN 386–405 | BURN2 147–181 |
| ROBOPOD2 | BURN2 0–19 | BURN 108–127 | BURN2 217–251 |
| SCNCPOD | HUBU 289–304 | BURN 72–87 | BURN 321–352 |
| SCNCPOD2 | HUBU 408–423 | HUBU 466–481 | BURN 353–385 |
| RSCHPOD | BURN 128–148 | BURN 149–169 | BURN2 182–216 |

SHA-256 fingerprints:

- ANIM.DAT: `20e9cf988ed833236ca0687601ab32a2adeaae0d885b39a7507321166bdba3d0`
- BURN.FIN: `26ed51a0e037f1fb3c05506d4d34c81fb80bdab34b13ae1711171b081bbafe55`
- BURN2.FIN: `b2dd6c3721245166f7b707c7b99add8d71cdbd2f944480478729dabdaa7d2f15`
- BURN3.FIN (excluded): `21c7282befda8704adb67ee6d29360a96d0760e34adbeb15e803d3651998c972`
- HUBU.FIN: `b27b20282999188e37a74872b70a273b370cc1dd219f2f8fa84f5f2f2ca3a5a4`

### Death, timing and implementation boundary

**Confirmed:** lethal damage in `0x43de94` enters `0x4154c0` and clears
occupancy through `0x431be8`. Death dispatch entry 10 at VA `0x47432c`
points to `0x415618`. It chooses one of the type's +0xac death labels using
the shared random table (`0x415671–0x4156bb`) and plays mode 1; the loader
tries DIE, then DIEA/B/C, falling back to STAND if absent
(`0x438a4f–0x438ba0`). The seven human city types above have DIE sequences
with complete explosion/fire/debris commands. There is no need to replace
the building with a guessed explosion asset. The special type +0x100 branch
instead uses FUNK/+0x9c mode 3; it is not used for these human city types.

The main channel is advanced before the state handler (`0x418567–0x418580`),
so selecting a new main animation exposes frame zero for one native tick.
At the next tick its reset zero timer increments the frame (`0x423e0c`).
Mode 0 wraps to zero; mode 1 becomes inactive at completion
(`0x423e23–0x423e2f`). The port shows this initial frame for rounded 66 ms,
then uses FIN delays and cumulative 66 ms -> 30 Hz conversion. Existing
healthy STAND timing remains authored as before. Death ends at S_NULL in the
shared Doom thinker lifecycle. Retail retains the inactive object until its
150-tick death counter expires (`0x4156d6–0x4156ee`); this port does not retain
that invisible slot or add a separate lifetime timer. Main drawing exits when
the channel is inactive (`0x436463–0x43646a`), confirming that this does not
truncate a visible retained frame. Full retail scheduling,
non-city special death modes and alien city transitions are outside this change.

### Spark alignment and verification

**Confirmed bug:** `A_DC_Damage` copied XYZ/angle/team but omitted
`core.render_offset`. Human02's Barracks has `(0,32)`, so its sparks were
32 pixels above their FIN placement; the Exco slot has `(64,47)` and loses
both components. Temporary `OPEN_RTS_DEBUG_BUILDING_DAMAGE` logging printed
owner and effect origins before and after the fix, then was removed. Native
main/blood drawing uses the same transform (`0x43645b–0x4366a7`, documented
above). Copying the complete offset once fixes this without attaching the
spawned effect or adjusting any native command offsets.

The headless Human02 regression captures the city with an actual P_Attack hit,
damaged fire continuing for 100 simulation ticks without further hits,
low-HP SCRCH, and a lethal-hit explosion. Screenshots were inspected at
640x480. `/private/tmp/building-sparks-before.png` shows the old displacement;
`building-sparks.png`, `building-burn-idle.png`, `building-scratch.png` and
`building-explosion.png` show the corrected FIN placement and state changes.
The tests cover all seven human city types, threshold boundaries, repeated-hit
phase preservation, repair selection, production handoff, copied offsets,
lethal cleanup, and FIN sequence lengths/delays.

Reproduce:

```sh
r2 -q -e bin.cache=true -c 'af @ 0x413620' -c 'pdf @ 0x413620' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -c 'af @ 0x415618' -c 'pdf @ 0x415618' -c q data/DCOLONY/DC.EXE
make dc-info-conv
python3 tools/dc_building_states.py > /private/tmp/building_states.inc
cmp /private/tmp/building_states.inc games/dark-colony/building_states.inc
make build/bin/tests/dark-colony/test_building_damage
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_building_damage
```

Verification completed: `make`, `make tags`, the full headless
`make test-dark-colony` suite, `test_dark_colony_sprite_layout` (including
Reaper's `{4,3,3,4,1,3,3,1}` movement timing), default headless `--check`,
Human02 headless `--screenshot`, deterministic state-export comparison, and
`git diff --check` all pass. The focused screenshot test also attacks both
native Human02 city buildings and preserves their shared FIN origin through
fire and explosions.

## Human02 petrovent guards and premature attack audit (2026-09-09)

**Confirmed assets:** HUMAN02.SCN places ten type-8, team-2 Greys at
X=51..55 on rows Y=28 and Y=26, around the type-40 petrovent at (53,27)
(rate 15, amount 7000). The city anchor is (56,55). HUMAN02.TRO block 0,
`c>0`, assigns a waypoint command to each of these exact starting cells:
the Y=28 row gets two destinations, (53,25) then its starting cell; the
Y=26 row gets (53,29) then its starting cell. These are local routes around
the vent, not orders toward the city. Block 17 separately contains
`reinforce 2 47 6 8 10 10 7 0 0 0 0 0 0` and `ai 2 3`, conditioned on
`((c>880)&&(s(0,10)==0))`. Do not confuse that later reinforcement with
the ten initial guards, or infer a seconds conversion from the counter alone.

SHA-256 fingerprints:

- DC.EXE: `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`
- HUMAN02.SCN: `bed27b613d20fb8b2533369d949adb4e90b96922372e7df3e7957140d44c90ab`
- HUMAN02.TRO: `0e5a6593768b4fff717be69609d8ed5eb2aea48d1bab68c30c8d5d621d7e080d`

**Confirmed executable:** parser `0x43ae2c`, at `0x43ba8a..0x43bc17`,
recognizes `waypoint` (string `0x471b78`) as action 10. The 28-byte action
record stores source cell X/Y at +4/+5, point count at +6, and byte X/Y
pairs from +7. `0x43bb47..0x43bbab` checks 1..8 points (native assertion
string `0x471b84`). Dispatcher `0x43a144`, case 10 at
`0x43a8d4..0x43a943`, searches the 800 objects of stride 0xdc at level
+0x7d28, comparing object coordinate words +0/+4 shifted right eight
against the source cell. It applies the command to the first matching object
through `0x43a094` (call at `0x43a8da`).

`0x43a094..0x43a0ea` copies each destination into object word pairs
+0xa6/+0xa8 with stride four, converting each cell component to
`(cell << 8) + 0x80`. It sets byte +0x36=1, +0x37=9 and +0xc6=point count.
The command dispatcher `0x4114a4` consumes +0x36/+0x37 through table
`0x4742ac`; entry 9 at `0x4742d0` is `0x415260`. That function checks
the native type table +4, then starts object action 9 through `0x4112b8`
with ECX=1 and initializes its returned word to zero, or returns through
`0x4114a4` when the type-table value is zero. This establishes a real
object waypoint order, not a decorative marker or a reinforcement command.

**Confirmed current-engine defects:** `p_script.c` neither parses nor
executes `waypoint` or `ai`. `OPEN_RTS_DEBUG_SCRIPT=1` on Human02 prints
all ten waypoint commands and `ai 2 3` as unknown. `p_ai.c:DC_UpdateAI`
orders every live non-player mobile attacker toward a target on its first
500-ms think. `ai_target` scans the whole mobj list with no detection,
visibility, or maximum-distance gate; distance only changes a score.
The 5000-ms wave timer selects a preferred target, not permission to attack.
`map_has_ai(map, 1)` reduces all active native teams' AI modes to one global
boolean; the actual owner argument is otherwise unused. Target selection
also uses owner inequality rather than the shared allegiance predicate.

**Confirmed runtime diagnostic:** temporary `OPEN_RTS_DEBUG_AI_AUDIT`
logging just before `P_MoveUnitTo`, with 35 extra Human02 model ticks in
`test_game_model_headless`, printed all ten Greys still at their initial
cell centers receiving a target at (63.57,48.57), `wave=-1`, attack range
4.00. Target type 14 is `MT_DROPSHIP`: in this trace they initially chase
the player's opening dropship from more than twenty cells away. This
disproves an attack gated by the five-second wave timer and confirms that
the targeting filter also admits dropships. The headless test passed;
temporary logging and extra ticks were removed after the audit.

**User-observed retail behavior:** these Greys remain around the petrovent
and engage when approached. The authored routes support that observation.
**Unknown:** exact native target-acquisition distance/visibility rules,
waypoint combat interruption and resumption, whether the route repeats,
and the full semantics of AI modes 2 and 3. This audit does not claim to
have ported Krusty AI or to have verified our scoring weights and timers
against retail, despite the existing source comment claiming a mirrored
policy. Do not fix this by inventing a guard radius or delaying a dropship.
The implementation needs native waypoint execution and order-aware local
engagement, together with faithful per-team AI handling. Runtime behavior
is unchanged by this investigation.

Reproduce the asset/parser evidence and focused disassembly:

```sh
env SDL_VIDEODRIVER=dummy OPEN_RTS_DEBUG_SCRIPT=1 build/bin/dark-colony --check data/DCOLONY SCENARIO/HUMAN/HUMAN02.MAP
r2 -q -e bin.cache=true -e scr.color=false -c 'pd 110 @ 0x43ba8a' -c 'af @ 0x43a144' -c 'pdf @ 0x43a144' -c 'af @ 0x43a094' -c 'pdf @ 0x43a094' -c 'pxw 48 @ 0x4742ac' -c 'af @ 0x415260' -c 'pdf @ 0x415260' -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_game_model_headless
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_game_model_headless
```

### Implement petrovent patrols and remove unconditional pursuit

**Correction to the audit's route-repetition unknown:** retail object action
table `0x474304`, entry 9 (`0x474328`), points to `0x415364`.
`0x41539d..0x4153aa` compares the current signed word index to the byte
point count at object +0xc6 and resets the index to zero at the end.
`0x4153af..0x4153d3` copies the indexed +0xa6/+0xa8 point to movement
destination +0x2e/+0x30 and increments the index. `0x4153d6..0x4153dd`
calls movement setup `0x413fc0` with EBX=1 and ECX=0. A pending command
at +0x36 instead dispatches through `0x4114a4`. **Confirmed:** these
waypoints repeat; they are not a one-time walk followed by a global attack.

**Visibility versus combat acquisition:** `0x432a30` resolves the object's
team-selected weapon and passes weapon-table dword `0x4eb214 + weapon*0x48`
to `0x4323bc` as the search bound (`0x432aa4..0x432aad`). The search walks
local cell offsets, stopping when its ring counter exceeds the passed bound;
it also checks team masks, alliances and target/type/weapon eligibility.
The native weapon records for Grey weapons 15/16/17 each have range 4.
This supports retaining local weapon-range combat, not an unlimited target
scan. The broader idle paths at `0x413e76`, `0x413e93` and `0x413ea3`
pass bounds 16, 9 and 4 under different conditions. Do not flatten these
into one universal visibility radius; their complete policy remains unported.

Separately, `0x446158` reads level +0x540 and its complement to 256;
`0x446240..0x44625e` computes
`(weight * type[0x4ec890] + (256-weight) * type[0x4ec894]) >> 8`, with
type stride 0x118, for the map-mask update. GAMESTAT's authored OBS_DAY /
OBS_NIGHT values are Grey 4/7 and Trooper 7/4. This is evidence of a
separate sight calculation, not proof that a Euclidean radius test alone
reproduces all native visibility or acquisition. Exact mask production,
occlusion, time-of-day evolution and its full relationship to every AI search
remain outside this fix. **Disproven lead:** `0x41203c` selects neighboring
movement cells through `0x411b1c`, `0x411c94`, `0x411ec4`; it is not the
general enemy acquisition routine.

**Implemented:** parse 1..8 waypoint destinations, assign the route by the
authored source cell, retain it on the stable mobj, and repeat it using the
existing movement system. Execute scripts before route updates. Combat
continues through ordinary `A_Look` / `P_MobjThinker` and pauses route
movement while a live hostile target remains in weapon range. Remove the
unverified 500-ms global attack selector, 5000-ms preferred-target timer,
threat weights, and averaged-base defense policy. Existing explicit movement
orders are no longer overwritten with globally selected attack targets.
This deliberately removes fabricated automatic offensive waves across DC
missions; native strategic attack dispatch and `ai` command semantics still
need implementation. The economy's existing vent assignment remains.
Do not describe this change as a complete Krusty AI or fog-of-war port.

The shared combat selectors now consistently exclude `MF_NOBLOCKMAP`
objects, matching the existing movement-time selector: dropships, beacons,
vents and visual effects must not attract these ordinary attacks. The Doom
reference `reference/DOOM/p_enemy.c` likewise separates `A_Look` /
`P_LookForPlayers` perception from `A_Chase`; the removed global policy
had bypassed that actor-owned acquisition boundary.

Temporary `OPEN_RTS_DEBUG_GUARDS` logging in the new headless regression
printed every guard's position, waypoint index/count, target and HP once per
second. All ten stayed near the vent for 60 simulated seconds with no target
and full HP. A group can crowd its shared waypoint destination under the
current collision/pathing implementation, so route repetition is additionally
tested with an isolated surviving guard; it visits the second point and wraps
to the first. Spawning a player Trooper beside it then causes combat damage.
Logging was removed before committing. Crowded-endpoint pathing remains an
existing limitation, not justification for adding an arrival-distance hack.

Reproduce the newly resolved native behavior and encounter regression:

```sh
r2 -q -e bin.cache=true -e scr.color=false -c 'pxw 48 @ 0x474304' -c 'af @ 0x415364' -c 'pdf @ 0x415364' -c 'af @ 0x432a30' -c 'pdf @ 0x432a30' -c 'af @ 0x446158' -c 'pdf @ 0x446158' -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_petrovent_guards
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_petrovent_guards
```

The executable fingerprint is unchanged from the audit above. Verification
uses `make`, `make tags`, the full headless Dark Colony suite, sprite-layout
tests and the Human02 headless smoke check. An isolated checkout was used
to separate this change from concurrent sidebar/production edits.

## Global build menu and native dependency configuration (2026-09-09)

**Confirmed from retail configuration:** `GAMESTAT/DEPEND.TXT` contains the
building/unit dependency graph; executable decompilation is unnecessary for
recovering these entries. SHA-256:
`9e5e5251d5196677aa96b690413ccf15b601b5e9a00892d393fc260798efc67d`.
Rows contain ID, cost, UI ID, class, then building slot/upgrade/race or unit
type, followed by prerequisite row IDs terminated by -1.

| Row | Product | Prerequisite rows |
|---|---|---|
| 0 | Exo-Ctr | none |
| 1 | Barracks | 0 |
| 2 | Sci-Pod | 0 |
| 3 | Robo-Ftr | 2, 1 |
| 4 | Sci-Pod+ | 2 |
| 5 | Robo-Ftr+ | 3, 2 |
| 6 | Rsch-Bay | 4 |
| 7 | Exploiter | 0 |
| 9 | Trooper | 1 |
| 29 | Sentinel | 1, 2 |
| 11 | Reaper | 3, 2 |
| 10 | Osprey IV | 0, 3, 4 |
| 8 | Firestorm | 5 |
| 12 | Barrager | 5, 4 |
| 13 | S.A.R.G.E | 1, 6 |
| 83 | Medi-craft | 4, 3, 6 |

**Correction:** the hand-authored Medi-craft prerequisites previously required
upgraded Robo-Ftr instead of Sci-Pod+, Robo-Ftr and Research Bay. Osprey omitted
its explicit Exo-Ctr prerequisite. Both now match DEPEND.TXT. Upgraded buildings
share their base module slot and satisfy the lower-tier requirement in the
interactive sidebar; they replace the earlier module rather than adding a
second building at another position.

**Confirmed layout:** `INTRFACE/MAINE`, SHA-256
`f8dc545cd8d2eae674dd7b1604a1f5d3f5aaf2c14416a31a1a40ac1305beeaad`,
controls 80–94, 135 and 206 specify fixed 59×41 buttons. Left x=518 has
Exploiter/Trooper/Sentinel/Osprey/Reaper/Firestorm/Barrager at
112/153/194/235/276/317/358. Right x=577 has S.A.R.G.E and Medi-craft in its
first two rows, then Exo-Ctr/Barracks/Sci-Pod/Robo-Ftr/Research Bay at
194/235/276/317/358. Science and factory upgrades reuse their base button.
Unavailable controls leave black space; there is no compacted product grid.
The sidebar now reads those rectangles directly from MAINE.

**User-provided retail screenshot:** the image attached to this request shows
Exploiter and Trooper in the first two left slots and the Sci-Pod icon (control
81, MAINBUT frame 21) in the right slot at y=276. This identifies the previously
unnamed building. The user explicitly specifies this menu when nothing is
selected. The initial Human02 base supplies Exo-Ctr and Barracks; owned modules
are omitted, leaving exactly those three controls. This is base-dependent
availability, not an unconditional unlock on every mission.

**Implementation:** clicks locate an owned producer without requiring its
selection. Units retain their existing queues. Building clicks create ordinary
mobjs at the native city module position, reusing the slot table already traced
to DC.EXE `0x441080` / `0x4412d4` in the city initialization audit above
(executable SHA-256 `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`).
Slot pixel deltas become 16.16 positions via *8*256; FIN render offsets keep
the shared city origin. Sci-Pod enters existing `S_SCNCPOD_BUILD1` and advances
through P_MobjThinker. Construction-group states do not unlock their dependents
until finished; a producer playing a unit-release animation remains available.
Already owned modules cannot be purchased again. Costs are deducted only when
the production/build request succeeds.

**Limits/unknowns:** the complete retail building-order/delivery scheduling,
construction cancellation/refunds and queue UI remain unverified. This change
uses the existing construction state table; entries without a registered build
chain use their spawn state. Exo-Ctr foundation placement is not implemented.
All listed human unit rows now resolve to runtime actors, including Sentinel and
Medi-craft; their production availability and spawn paths are covered by the
focused production test. The screenshot does not prove selection behavior for
every other menu/tab. No timing constant or new delivery effect was inferred
from it.

**Verification:** all 16 authored human cost/UI/prerequisite entries compared
exactly to DEPEND.TXT. Temporary `OPEN_RTS_DEBUG_PRODUCTS` logs confirmed initial
prerequisites and exposed a premature upgrade while Sci-Pod was constructing;
logging was removed after fixing it. `test_barracks_production` now clicks the
unselected Trooper and Exploiter slots, checks resource deduction and queues,
builds Sci-Pod at its native slot, checks its construction state, and prevents a
second purchase during construction. Reproduce with:

```
make build/bin/tests/dark-colony/test_barracks_production
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_barracks_production
```

The test writes `/private/tmp/dc-build-menu.bmp`; visual inspection confirmed
the three icons and empty slots match the supplied screenshot's menu layout.

## Keep the Barracks visible during Trooper release (2026-09-09)

**Confirmed correction:** production was incorrectly replacing the producer's
main FIN state with TRSCBUILD0. Its frames contain the door and Trooper only,
so this removed the building. The earlier statement that no persistent building
presentation was established is superseded; the FIN frames themselves remain
unchanged and complete.

Retail DC.EXE SHA-256:
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
At `0x4139e0` the city production handler loads the product animation from
`0x4ec918 + type*0x118`, adds **0x24** to the producer at `0x4139ef`, and
calls `0x423c34` with mode 1 at `0x4139f2`. This is distinct from the main
channel at +0x14. Drawing resolves +0x14 at `0x43645b`, then independently
resolves +0x24 at `0x4364b6–0x4364ef` and queues its commands after the main
and damage commands at `0x43678e–0x436807`. All three channels tick at
`0x418567–0x418580`. Construction startup at `0x44143a–0x44144b` is a
different caller; it does not justify replacing the producer during release.

**Implementation:** an ordinary MT_PRODUCTION_RELEASE mobj runs the existing
22-frame chain through P_MobjThinker and terminal S_NULL, following the same
ownership pattern as Doom's P_SpawnPuff (`reference/DOOM/p_mobj.c:812`). Copy
the producer's position, render offset, angle and team once. A zero-tic terminal
action resolves the producer by stable ID to mark its queue ready, avoiding a
dangling pointer if the building was removed. The building continues its own
standing/damage animation. No renderer exception or synthesized FIN layer is
needed. Native training duration and exit spacing remain **unknown**; the
existing engine timing and handoff policy are unchanged. Unlike retail attached
channels, this short-lived visual finishes independently if its producer dies.

Temporary diagnostics confirmed building state 9 and release state 12 coexist
at the same position with render offset (0,32); logs were removed after testing.
Tests assert both objects' states and renderability throughout all 44 release
tics, two queued units, the exact native handoff, blocked-exit retry, and damage
to the building while the release proceeds. Headless screenshots cover open-door
and late Trooper-only frames with the building still present.

Reproduce:

```sh
r2 -q -e bin.cache=true -c 'pd 14 @ 0x4139c6' -c 'pd 24 @ 0x4364b6' -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_barracks_production build/bin/tests/dark-colony/test_building_damage
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_barracks_production
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_building_damage
```

Screenshots: `/private/tmp/barracks-open.bmp`, `/private/tmp/barracks-exit.bmp`.

## Production-channel audit across all city buildings (2026-09-09)

**Scope:** follow-up to the Barracks disappearance fix. Checked the retail
executable, all FIN files in ANIM.DAT, all 106 GAMESTAT unit prefixes, and the
current production implementation. Executable SHA-256 remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The existing Watcom/register calling-convention evidence applies; addresses
below were checked with r2 disassembly, not just inferred decompiler arguments.

### Confirmed native channel contract

The native building owns three **eight-byte animation channels**:

| Object offset | Role | Runtime fields within each channel |
| --- | --- | --- |
| +0x14 | Main building, including standing/damage/construction | +0 pointer to direction array; +4 frame byte; +5 timer byte; +6 mode byte |
| +0x1c | Damage visual | Same layout |
| +0x24 | Produced unit's release presentation | Same layout |

`0x423c34` compares the animation pointer and mode, resetting frame and timer to
zero only when either changes (`0x423c39–0x423c54`). Mode 0 loops; mode 1 plays
once and becomes inactive mode 2 at the end; mode 3 holds the final frame
(`0x423e1e–0x423e3b`). The three channels advance independently, in the order
main, damage, release, at `0x418567–0x418580`, before the city action handler.
The timer-zero path advances the frame before loading its delay
(`0x423e03–0x423e65`). Since city release startup occurs after channel ticking,
reset frame zero is available for drawing until the next native tick; its raw
delay does not determine that initial interval. This does not establish all
caller timing policies or justify treating every BUILD sequence as 44 tics.

The city action at `0x413620` only suppresses its main standing/damage selection
when **main mode +0x1a** is 1 (`0x413685–0x413688`). Active **release mode
+0x2a** does not suppress the building's idle or HP-dependent animation.
This independently confirms the concurrent building-damage test in the fix.

Drawing requires an active main channel (`0x43645b–0x43646a`), resolves damage
at `0x436470–0x4364a9` and release at `0x4364b6–0x4364ef`, then submits their
native FIN commands using the owning object's transform. The release command
loop includes `0x43678e–0x436807`, after the main and damage loops. Retail does
**not** allocate a second gameplay object for this presentation. Our ordinary
release mobj preserves visible layering through the shared Doom thinker model,
but is not a literal port of the native three-channel storage/lifetime.

### Confirmed lookup and queue lifecycle

The type table starts at `0x4ec880`, stride `0x118`. Loader
`0x438c95–0x438d16` fills type **+0x98** by selecting:

1. `<type-prefix>BUILDSTAND<even facing>` if the family exists;
2. otherwise `<type-prefix>BUILD<even facing>`;
3. otherwise a null pointer.

Availability `0x4385a8` probes suffixes 0,2,...30. Selection is by the **produced
unit's prefix**, not its producer's sprite name, and not necessarily the file
with that prefix. This audit found no duplicate BUILD labels in the ANIM.DAT
load list. GRAY, ORTU and ZISP select BUILDSTAND families. RNAT and GRUB have
nonzero-facing BUILD labels; probing only BUILD0 would miss them.

The city queue lives in team state at `game + 0xb98 + team*0xe30`:
+0x108 holds four phase bytes, +0x10c four countdown bytes, +0x110 four queue
counts, and +0x118 four 800-byte type queues. In the phase-1 path, after checking
exit occupancy, countdown and unit capacity (`0x413752–0x413938`), a non-null
product +0x98 is started on **producer +0x24** with mode 1
(`0x4139d9–0x4139f2`), and the phase becomes zero. If +0x98 is null, the
immediate-spawn path is used (`0x413938–0x413a39`). In phase zero, the handler
waits while release mode +0x2a equals 1 (`0x413a63–0x413a6a`); after it ends,
`0x413ab7` calls the spawn routine, the queue shifts, its count decrements, and
phase returns to one (`0x413abc–0x413ae8`). The release is not a replacement
for the building and is not the queued unit already walking under simulation.

**Confirmed producer slots:** `0x419c9c` maps city slot to queue through the
15-dword table at `0x419c60`: `2,0,1,4,3,4,4,4,4,4,4,4,4,0,0`.
The handler exits when the result is 4 (`0x4136eb–0x4136f1`). Using the already
verified city type/slot table gives:

| City slot | Human / alien building family | Queue |
| --- | --- | --- |
| 0 | EXCOPOD / BIOHIV | 2 |
| 1 | BRRKPOD / WARHIVE | 0 |
| 2 | ROBOPOD, ROBOPOD2 / BRDRHIV, BRDRHIV2 | 1 |
| 3 | SCNCPOD, SCNCPOD2 / MINDHIV, MNDHIV2 | None (4) |
| 4 | RSCHPOD / RSCHIV | 3 |

In particular, do not infer a manufacturing queue from a science-building
prerequisite. The exact enqueue-side product-to-queue assignment is still
**unknown in this audit**; the current C maker lists are not native evidence.

**Confirmed exit lookup:** `0x41377f–0x4137a5` and `0x413a86–0x413ab7` use
`city_anchor + exit_table[queue][product_type.f0]`. GAMESTAT loader arguments
at `0x43873b` / `0x4387f3` map type +0xf0 to zero-based numeric column 22.
This is the `exit_variant` printed by `tools/dc_production_audit.py`.
The signed dword pairs at `0x419c00` are:

| Queue | Variant 0 | Variant 1 | Variant 2 |
| --- | --- | --- | --- |
| 0 | (0,-3) | (0,-3) | (0,-3) |
| 1 | (2,3) | (-5,-1) | (-4,-1) |
| 2 | (-4,0) | (-5,-1) | (-4,0) |
| 3 | (-4,3) | (-4,3) | (-4,3) |

These are native grid offsets used for occupancy/reservation and passed into
`0x41a478`, not guessed pixel deltas from the last FIN command. Downstream
spawn-position adjustment inside that routine was not traced here. The existing
Trooper last-frame/standing-frame delta is therefore an **engine handoff policy**,
not proof of retail's final exact position. No guessed generalized handoff has
been implemented from the new inventory.

### Confirmed unit release inventory

Inclusive native FIN ranges, before the engine's raw-SPR-cell prefix:

| Native type | Prefix | Selected label | FIN | Frames |
| --- | --- | --- | --- | --- |
| 0 | TRSC | TRSCBUILD0 | HUBU | 26–47 (22) |
| 1 | TURR | TURRBUILD0 | BURN | 285–300 (16) |
| 2 | REAP | REAPBUILD0 | HUBU | 402–407 (6) |
| 3 | BARR | BARRBUILD0 | HUBU | 382–401 (20) |
| 4 | SARG | SARGBUILD0 | BURN | 257–268 (12) |
| 5 | SCGM | SCGMBUILD0 | BURN | 202–228 (27) |
| 6 | EXPL | EXPLBUILD0 | BURN | 252–256 (5) |
| 8 | GRAY | GRAYBUILDSTAND0 | ALBU | 303–334 (32) |
| 9 | XENO | XENOBUILD0 | ALBU | 377–385 (9) |
| 10 | SCYT | SCYTBUILD0 | ALBU | 367–376 (10) |
| 11 | ATRIL | ATRILBUILD0 | ALBU | 348–366 (19) |
| 12 | PSYC | PSYCBUILD0 | PSYC | 301–320 (20) |
| 13 | ORTU | ORTUBUILDSTAND0 | ALBU | 465–485 (21) |
| 14 | SLUG | SLUGBUILD0 | ALBU | 432–445 (14) |
| 43 | ENGI | ENGIBUILD0 | BURN | 229–251 (23) |
| 44 | SLOM | SLOMBUILD0 | ALBU | 402–431 (30) |
| 49 | BEON | BEONBUILD0 | BURN | 269–284 (16) |
| 50 | ZISP | ZISPBUILDSTAND0 | ALBU | 446–464 (19) |

The extra ATRIL prefixes at native types 7,15,27,39 resolve the same family;
this does not establish that each type is trainable. Commander TRSC types
69–72 and GRAY types 73–76 also resolve their prefix's release family, without
proving a production UI entry. RNAT types 25,38 resolve RNATBUILD4 (120–126)
and RNATBUILD12 (113–119), both in RNAT.FIN; GRUB type 36 resolves GRUBBUILD6
(98–104) in GRUB.FIN. Their role is outside city troop production here.
DROP's `SCNCPOOPBUILD` and `SCNCBUILD` do not match a native type BUILD family;
they must not become guessed aliases for SCNCPOD.

**Asset consequences:** TRSC and ENGI start with the same HUBU door cell 12 at
(-36,27); GRAY and SLOM start with ALBU door cell 24 at (-65,8). Other releases
can consist solely of unit parts. SCGM, ORTU, BEON and ZISP end with multiple
commands, sometimes multiple copies of the same unit sprite, so “use the last
command's offset” is not a valid general spawn algorithm. The audit tool retains
all first/last commands and raw delays. REAP, SARG and EXPL use raw-zero delays;
TRSC/ENGI/BEON use raw 6; several others mix 0,6,13; RNAT and GRUB use 33.
Do not reuse the Trooper's frame count or delay for another product.

### Confirmed building construction inventory

Constructor `0x4413db–0x441413` initializes main to standing mode 0 and both
secondary channels to inactive mode 2. When the construction branch is taken,
`0x44143a–0x44144b` starts **the building type's +0x98 on main +0x14**, mode 1.
The pointer saved at `0x4413e4` is the main-channel address; it is not +0x24.
This intentional main replacement differs from releasing a unit. Native
construction frames include the developing building and delivery/effect parts;
adding an unconditional finished-building underlay would be incorrect.

| Native type | Building prefix / label suffix BUILD0 | FIN | Native frames |
| --- | --- | --- | --- |
| 16 | EXCOPOD | PART4 | 61–81 (21) |
| 17 | BRRKPOD | PART4 | 103–123 (21) |
| 18 | ROBOPOD | ROBO | 0–41 (42) |
| 19 | ROBOPOD2 | DROP4 | 0–22 (23) |
| 20 | SCNCPOD | DROP | 94–135 (42) |
| 21 | SCNCPOD2 | DROP3 | 0–36 (37) |
| 22 | RSCHPOD | PART2 | 61–83 (23) |
| 28 | BIOHIV | SAUC | 67–150 (84) |
| 29 | WARHIVE | SAUC | 151–206 (56) |
| 30 | BRDRHIV | SAUC2 | 78–152 (75) |
| 31 | BRDRHIV2 | SAUC2 | 207–229 (23) |
| 32 | MINDHIV | SAUC2 | 0–71 (72) |
| 33 | MNDHIV2 | SAUC2 | 167–188 (22) |
| 34 | RSCHIV | SAUC4 | 0–60 (61) |

Type 35 repeats RSCHIV. All listed construction sequences have raw-zero delays;
that is not a claim that they have zero displayed duration. First/last command
inspection confirms completed building parts within the FIN sequences, including
upgrades which retain their lower module as authored commands.

### Current implementation versus retail

**Confirmed from source:** `G_ModelStartProductionRelease` and the special exit
path are still restricted to Barracks/Trooper. The visibility fix correctly
preserves its building, but no other native release family is connected to
production. `G_ModelBuildingStateForProduct` selects native construction chains
only for types 19,20,21. Types 16,17 enter standing directly; 18,22 fall through
to their spawned standing states. Alien construction is not exposed by the
current product table. This audit does not silently turn those missing paths
into finished functionality.

Retail stores the release on the producer. Our release mobj copies the transform
once and may finish visually after producer destruction; terminal notification
uses its stable producer ID. Full native lifetime, death interaction, enqueue
routing, training countdown source, and final spawn placement need to be carried
through together before claiming an exact general production port. The original
visibility fix is narrower than that. This follow-up changes audit tooling and
records evidence, not production behavior.

### Reproduce and verify

```sh
make dc-info-conv
python3 tools/dc_production_audit.py > /private/tmp/dc-production-audit.json
r2 -q -e scr.color=false -e bin.cache=true -c 'pD 140 @ 0x438c95' -c 'pD 1263 @ 0x413620' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 'pD 130 @ 0x4413db' -c 'pD 300 @ 0x423dd0' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -e bin.cache=true -c 'pxw 96 @ 0x419c00' -c 'pxw 60 @ 0x419c60' -c q data/DCOLONY/DC.EXE
```

The audit reads native GAMESTAT, the actual ANIM.DAT list and FIN metadata via
`dc_info_conv`; it does not load extracted stats into gameplay. Its JSON includes
all 106 types, including null-family results, native executable fingerprint,
selected label ranges, delays and complete first/last commands. Selection was
cross-checked against the earlier generated GAMESTAT header and direct
`dc_info_conv --label` inspection for human and alien releases/construction.

Verification: the audit reports 48 types with a selected family (50 directional
sequences including repeated prefixes), and all 106 prefixes/exit variants
match the separately extracted `gamestat.h`. `make`, `make tags`, the Dark Colony
headless smoke check, `test_barracks_production`, and `test_building_damage` pass.

## Retail dropship unload timing correction (2026-09-10)

This section supersedes the earlier `DROP FIN sequences and ordinary objects`
claim that the unload cycle is 47 engine tics. That claim followed the wrong
multiplier in an earlier timing interpretation.

**Confirmed executable evidence:** the inspected `data/DCOLONY/DC.EXE` is the
same retail fingerprint recorded at the top of this report: SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5`, 566272
bytes, PE32 i386, image base `0x00400000`, timestamp August 11, 1997
20:53:20. In `fcn.004230ac`, the FIN loader:

- tests the frame delay word at `0x00423544`;
- writes 15 for a zero delay at `0x0042354b`;
- computes the converted count at `0x00423563`–`0x0042358f` using a 15x
  multiplier (`5x`, then `20x - 5x`), i.e. `((raw + 3) * 15) / 100`.

`DROP.FIN` frames 0–9, the `DROPTWO` label, all have raw delay 0. Therefore
each unload frame is 2 retail animation ticks, and the complete ten-frame
unload is 20 ticks. The retail animation ticker calls `fcn.00423dd0` from
`fcn.00418394` once per animation update, consuming that converted frame count.
At open-rts's 30 Hz simulation rate, the corresponding unload duration is
20/30 seconds, approximately 0.67 seconds. This matches the requested
near-continuous retail drop better than the previous 47-tic (1.57 second)
state chain.

**Implementation consequence:** `S_DROP_UNLOAD1` through `S_DROP_UNLOAD10`
now use 2 tics each; `A_DC_Drop` remains on the zero-tic `S_DROP_RELEASE` state.
The change is in the authored `tools/dc_states.txt` row and its checked-in
`games/dark-colony/animate/DROP.inc` output. Dropship flight speed remains an
independent `ActorType`/`mobjinfo` setting; this correction does not change
movement speed or reposition orders.

**Disproven/superseded:** the previous statement that the focused instruction
sequence computes `((raw + 3) * 19) / 100`, and the resulting 47-tic `DROPTWO`
cycle, are not supported by the retail bytes. `DROPMOVE0` remains on the
existing authored movement-frame timing in this change; its movement duration
is controlled independently by the dropship flying order and speed.

Reproduce the native conversion and focused state check with:

```sh
build/dc_info_conv --label DROPTWO data/DCOLONY/ANIMATE/DROP.FIN
build/bin/tests/dark-colony/test_drop_fin_states
```

## Replace macro state catalogs with per-FIN raw includes (2026-09-10)

**Implementation-only refactor:** supersedes the exporter commands and macro
consumer descriptions in earlier sections; their native behavior findings are
unchanged. `tools/dc_states.py` now emits `animate/<FIN>.inc` raw designated
state initializers, ordinary enum entries, a raw blood-label lookup and a raw
building-range table. The old blood/building macro catalogs and exporters are
removed. `tools/dc_states.txt` explicitly owns authored frames, tics, actions,
next states and groups; `FAMILY_RULES` explicitly assigns native damage-family
actions, including `A_DC_BuildingStand` for SCRCH/BURN, and terminal/timing policy.

**Confirmed local reference:** Doom's `multigen.txt` is the actual input opened
by `multigen.c:194–195`. Action names are authored per state, interned by the
parser, and emitted as declarations/function references, not generated function
bodies. Doom's `p_enemy.c` supplies A_Look/A_Chase/A_PosAttack; see REFERENCES.md.

**Verification:** before editing, expanded every row and enum in the old tables
into an independent snapshot. After exporting, all **2,719** numeric IDs and
all six state fields compare exactly, including NULL actions, complete FIN
references, Reaper `{4,3,3,4,1,3,3,1}` movement, static Exploiter WORK, production
completion and every damage/death chain. Blood retains 208 exact labels.
The comparison also distinguishes input sets: blood retains supported files
from the ANIMATE directory; human building families use ANIM.DAT membership.
Searching all supported FINs for building labels instead of respecting that
load set finds duplicate BRRKPODDIE0 labels and is not equivalent.
No native behavior, palette, frame geometry, timer or action assignment changes.

Regenerate with `make dark-colony-states`; validate generated output with
`python3 tools/dc_states.py --check`. Native metadata/pixel/timing coverage remains
in `test_drop_fin_states`, `test_building_damage`, `test_barracks_production`,
`test_dark_colony_sprite_layout`, and `tests/tools/test_dc_info_conv.py`.

## Indexed sprites and DirectDraw (2026-09-10)

**Confirmed native evidence:** the local `data/DCOLONY/DC.EXE` still hashes to
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The PE/toolchain fingerprint and Watcom calling-convention caveats above apply.
The broad r2ghidra export led to the functions below; conclusions were checked
against disassembly, including indirect-call arguments and byte loads/stores.

- `0x42bc80` calls the DirectDrawCreate import thunk at `0x46a1cc`, passing
  the object destination `0x4745ec`. `0x42bcd1–0x42bce5` passes **640, 480, 8**
  to vtable slot `+0x54` (`IDirectDraw::SetDisplayMode`). Failure text at
  `0x470900` is “Setting to 8 bit mode Failure”; assertions name `ddex4.c`.
- `0x42bdc4` creates the primary flip chain: descriptor size `0x6c`, flags
  `0x21` (CAPS | BACKBUFFERCOUNT), caps `0x4218` (PRIMARYSURFACE | FLIP |
  COMPLEX | VIDEOMEMORY), backbuffer count 1. `0x42be1f` calls CreateSurface
  (`+0x18`), writing the primary at `0x4745f0`. `0x42be49` requests its
  BACKBUFFER (`caps=4`) through GetAttachedSurface (`+0x30`), storing
  `0x4745f4`. The inspected sprite path below is a CPU byte blitter.
- `0x42be77–0x42beb7` creates a separate 640×480 offscreen surface at
  `0x4745f8`, with caps `0x840` (OFFSCREENPLAIN | SYSTEMMEMORY), set at
  `0x42be61` / `0x42be81`. `0x42bed2–0x42bee1` loads the initial palette from
  `intrface/load.bmp` using `0x44bee4`, storing the palette at `0x4745fc`.
  That helper reads BMP/resource palette records and calls CreatePalette
  (`+0x14`) with flag 4 (8BIT) at `0x44c1af–0x44c1b5`. This confirms an
  initial **BMP** palette path, not the still-unknown SPR six-bit RGB expansion.
- `0x42bf02` and `0x42bf1c` attach that same palette to the primary and
  offscreen surfaces with SetPalette (`+0x7c`). The loop at
  `0x42bf33–0x42bfdb` also loads 32 `cursor/cursor%d.bmp` surfaces and attaches
  the shared palette. Thus some UI images really are DirectDraw surfaces;
  this does not imply one surface per gameplay SPR cell or per team.
- Presentation routine `0x42b54c` uses BltFast (`+0x1c`) to copy the offscreen
  surface onto the attached backbuffer, optionally blits the color-keyed
  cursor (`0x42b6c6`), then calls primary Flip (`+0x2c`) at `0x42b6d5`.
- Normal FIN body dispatch `0x45c060` calls `0x45b990` / `0x45aec3` for
  compressed spans. At `0x45ba03–0x45ba08` and `0x45af36–0x45af3b`, EAX
  receives the aligned RMP base from `0x4841f0` and AH receives the queued
  palette/lighting byte from `0x4841e4`. `0x45ba24–0x45ba3c` reads a signed
  RLE control byte, skips negative runs, and dispatches nonnegative literal
  runs through `0x45a49b`. Its first entries are `0x459e71`, `0x459e69`,
  `0x459e61`. For example `0x459e71–0x459e75` does:

  ```text
  AL = source_byte[ESI]
  AL = lookup_byte[EAX]
  destination_byte[EDI] = AL
  ```

  Together with the earlier instruction-verified queue formula
  `(light << 3) + (team & 7)`, this establishes indexed source and destination
  with team/lighting applied during the blit:
  `dst = RMP[((light * 8 + team) << 8) | src]` for this normal lookup path.
  Transparent RLE spans preserve the destination. Native projected shadows
  use a different destination-index lookup, documented above.

**Disproven for the inspected path:** rendering each team requires storing an
RGB copy of every sprite, or switching a separate RGB display palette per
unit. Different teams coexist through index translation into the shared
palette. DirectDraw supplies surface/palette/presentation operations; these
sprite spans are written by the game's own CPU routines.

**Unknown / scope:** this is not a complete inventory of every video mode,
surface, palette update or special blitter. Decompiler output also exposes
other display/conversion routines (for example `0x406fb0`); their purpose and
mode selection were not established, so the 8-bit finding applies to the
verified gameplay setup above, not every possible executable path. Full
native terrain masks, blend modes and SPR channel expansion remain the
previously documented unknowns. No retail runtime capture was made here.

### Engine change and verification

**Supersedes the lazy-cache implementation in “Sprite texture memory
regression”:** indexed cells now remain indexed even after drawing.
`R_DrawSprite(renderer, sprite, cell, palette, src, dst, flip, color, blend)`
selects a source-index translation at draw time; it retains no per-cell or
per-team expanded image. The palette argument is a translation ID, with -1
or an unknown ID selecting source colors. `source_palette` remains separate
from the world palette used by blend/shadow tables. The SDL renderer owns
one streaming upload buffer, growing only to the maximum requested width
and height and released at renderer teardown. Crop, scaling, reflection,
modulation and draw order remain handled by SDL. The per-cell translation
cache, scan for team pixels, and now-unused RGBA slicing helper were removed.
World, HUD, font, selection-marker and direct FIN reference draws use the
same drawing API. Other games' existing RGBA source textures remain supported.

This storage requirement follows the user's request and Doom's
`reference/DOOM/r_draw.c::R_DrawTranslatedColumn` translation-at-draw model;
it replaces the previous GZDoom translation-specific texture cache. It does
not claim to implement DirectDraw or the native indexed framebuffer. SDL
still receives expanded ARGB pixels for the current draw. Updating the single
buffer serializes pending uses; GPU throughput has not been benchmarked.
Shadow/blend destination readback and temporary composite textures remain,
as do terrain textures. Those are separate from retained sprite/team copies.

Temporary `OPEN_RTS_DEBUG_SPRITE_BUFFER` logging on HUMAN01 reported upload
extents 13×36, 77×257, 116×257, then **127×257 (130,556 bytes)**. One upload
texture remains live; SDL may also own staging storage. This is the observed
scene's pixel payload, not the process footprint or a universal upper bound.
Diagnostics were removed before commit.

Compared against parent `233d95e`, the full 461-entry SPR/FIN catalog is
byte-identical: 447 loadable entries, the same 14 rejected entries documented
above. It hashes indices, all eight translated pixel outputs, source/world
palette data, geometry, layers, directions and timing. Manifest-output SHA-256:
`22966ed476bd8a86bf63287a25a9af0a989d74fc9f5d2ed60a276f661788a3dd`.
The HUMAN01 BMP is also byte-identical and visually inspected; SHA-256:
`d791c1fdb6914dcaf0cffc77a9f48250d4f276b081e9c38965fa8504c081910c`.
Focused tests cover two palettes queued before readback, live palette changes,
clipped/scaled/reflected crops, invalid spans/IDs, no textures after drawing,
FIN layers, shadows, height, blood, dropships, Trooper death and Reaper timing.
All four game builds and headless checks pass; tags were regenerated.

Reproduce the native and engine checks:

```sh
r2 -q -e scr.color=0 -e bin.cache=true -A \
  -c 'pdf @ 0x42bccc' -c 'pdf @ 0x42bdc4' -c 'pdf @ 0x44bee4' \
  -c 'pdf @ 0x42b54c' -c 'pdf @ 0x45c060' -c 'pdf @ 0x45b990' \
  -c 'pdf @ 0x45aec3' -c 'pxw 16 @ 0x45a49b' \
  -c 'pd 10 @ 0x459e61' -c q data/DCOLONY/DC.EXE
make -j8 all build/bin/tests/dark-colony/test_sprite_loading
rg --files data/DCOLONY | rg '\.(SPR|FIN)$' | sort > /private/tmp/dc-sprites.txt
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_loading
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_loading /private/tmp/dc-sprites.txt
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-indexed.bmp
```

### September 10: remaining memory after indexed sprite conversion

**Confirmed engine measurements**, HUMAN01 at the default 640x480, macOS arm64,
with Homebrew sdl2-compat 2.32.70 backed by SDL 3.4.12. The starting revision is
`33f932d`. These are open-rts measurements, not the retail executable's working
set. The retail evidence remains the preceding “Indexed sprites and DirectDraw”
section, for DC.EXE SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
No new executable routines were decoded during this memory investigation.

The retained images already were one byte per pixel, with eight small index
translation tables, rather than eight RGBA copies. Three independent costs
remained:

- Startup scanned every SPR in CURSOR, ENCYCLO, and INTRFACE, although gameplay
  only consumes MAINBUT and the CLIENT selection marker there. The font and GIF
  background have their own owners. The scan retained 32.36 MiB of encyclopedia
  pixels and 21.94 MiB of interface pixels, including unused EARTHG (5,398,614
  bytes) and GLOBES (4,599,665 bytes). This is an engine loading error; it does
  not establish the original executable's screen-specific loading order.
- The same gameplay image was loaded under its state-table stem, SPR path, and
  FIN dependency path. Our loader already pairs SPRITES/X.SPR and ANIMATE/X.FIN
  in either direction, so these keys must share one owner. UI paths stay
  distinct: ENCYCLO/BARR.SPR is not the gameplay BARR image. Alias entries now
  borrow the canonical sheet; freeing the cache only frees owners.
- Every logical frame reserved 32 direction records even for nondirectional
  raw cells and FIN frames. Frame definitions now allocate their actual
  authored rotation count (including genuine 16/32-direction definitions),
  retaining the same frame/layer ownership and renderer-independent source
  images. This avoids expanding Doom's fixed eight rotations into 32 unused
  slots for every frame.

Temporary loader counters showed 455 SPR loads, 90.52 MiB of indexed pixels,
20.35 MiB of frame/direction storage, and 2.78 MiB of layers before cleanup.
After sharing resource names and loading gameplay UI only: 198 SPR loads,
19.44 MiB of indexed pixels, 0.90 MiB of frame/direction storage, and 1.37 MiB
of layers. Counts include the separately owned default sprite and font. The
catalog itself is unchanged; unused screens' images remain loadable.

**Confirmed SDL allocation cause:** after asset cleanup the headless process
was around 63 MB resident after loading, but jumped above 230 MB on the first
terrain draw while live malloc bytes stayed around 39 MB. SDL's software
`SW_CreateTexture` enables surface RLE for `SDL_TEXTUREACCESS_STATIC`.
`SW_RenderCopyEx` locks an RLE source before accessing its pixels and unlocks
it afterward. Flipped atlas tiles therefore cause repeated decode/re-encode
of the entire 768x2976 ARGB atlas, leaving large freed allocations in the
allocator. Choosing `SDL_TEXTUREACCESS_STREAMING` for software textures keeps
those surfaces uncompressed and removes the spike. Accelerated renderers retain
static textures. This is SDL surface RLE, separate from native SPR compression.

Paired `/usr/bin/time -l` measurements, identical HUMAN01 screenshot:

| Measurement (bytes) | Starting revision | Final storage/software blits |
| --- | ---: | ---: |
| Maximum resident set | 337,002,496 | 66,912,256 |
| Peak physical footprint | 448,007,104 | 57,804,224 |

A normal Cocoa window with software rendering measured **70.2 MiB physical
footprint, 72.7 MiB peak** after three seconds; its pre-draw RSS included shared
macOS libraries and was about 130 MB. Do not equate RSS, physical footprint,
retained asset bytes, and virtual address space. A comparison using accelerated
scene rendering with the same cleaned assets measured 236.9 MiB footprint,
including about 166 MiB of IOAccelerator graphics allocations. Dark Colony now
selects software scene rendering by default.

**Disproven workaround:** `SDL_HINT_FRAMEBUFFER_ACCELERATION=0` did not affect
the headless RLE spike, and prevents SDL 3's Cocoa software renderer from
creating a window framebuffer. It is not retained. SDL may use a GPU texture
to present the completed software framebuffer on macOS; sprite/palette drawing
still runs on the CPU and needs no application OpenGL or palette shader. The
backbuffer and terrain atlas still use ARGB for SDL presentation/compositing.
This change does not claim a fully indexed destination surface or an exact
DirectDraw implementation. Retail's shared 8-bit destination and native RMP
lighting/blend dispatch remain the fidelity reference.

Reproduction (run the same commands at each revision):

```sh
make -j8 all
/usr/bin/time -l env SDL_VIDEODRIVER=dummy build/bin/dark-colony \
  --screenshot /private/tmp/dc-memory.bmp
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_loading
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_definitions
env SDL_VIDEODRIVER=dummy build/bin/test_dark_colony_sprite_layout
find data/DCOLONY -type f \( -iname '*.SPR' -o -iname '*.FIN' \) | sort \
  > /private/tmp/dc-sprites.txt
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_sprite_loading \
  /private/tmp/dc-sprites.txt > /private/tmp/dc-catalog.txt
```

All 461 catalog entries match (447 loads, the same 14 rejects), including
source/team pixels and frame/layer metadata. Catalog SHA-256:
`22966ed476bd8a86bf63287a25a9af0a989d74fc9f5d2ed60a276f661788a3dd`.
HUMAN01 BMP SHA-256 before/after:
`d791c1fdb6914dcaf0cffc77a9f48250d4f276b081e9c38965fa8504c081910c`.
Temporary allocation/stage logging was removed after measurement.

**Correction to the earlier Exploiter presentation contract:** the wider suite's
`test_game_model_headless` expected both WORK states to use frame 103, but
starting revision `33f932d` already has WORK1=102 in `animate/EXPL.inc`. The user
confirmed the current animation is correct and requested updating the test.
The intended cycle is now explicitly WORK1=102 for two tics (native FIN frame
52, deployed body plus GLIT), WORK2=103 for four tics (native FIN frame 53,
body only). The test now checks this cycle; the animation table is unchanged.
This supersedes the earlier body-only presentation requirement. It is user
confirmation of intended presentation, not new executable evidence for retail
harvesting dispatch, which remains unknown.

Final verification after correcting that test: all 28 Dark Colony model tests,
SPR/FIN layout, and headless smoke checks for Dark Colony, Dark Reign,
7th Legion, and KKND pass. All four game binaries build without new warnings;
`make tags` and `git diff --check` complete successfully.

### September 10: indexed terrain and palette-driven water

**Confirmed asset/storage finding:** the ARGB terrain atlas was unnecessary.
BTS already stores 32x32 indexed tiles: count at byte 4, the 256-entry RGB palette
at byte 8, then records starting at byte 776, each a four-byte key followed by
1024 pixel indices. Retain those native pixel bytes once per tile, with a
separate palette. Neither BTS loading nor SPR loading now needs a renderer.

**December 3 art reference:** Loading `SCENARIO/HUMAN/HUMAN01.MAP` in
open-rts with the default Dark Colony data selects `DESERT.BTS` (1382 tiles).
The startup view shows a low-contrast, rust-colored canyon floor inside
distinct shaded rock faces, with small plants and stones providing scale.
This is a visual observation of the engine rendering the native assets.
Rustfront borrows the contrast hierarchy and indexed tile technique for its
original terrain art. Its PCX keeps the Rustfront grid dimensions and palette.

**Confirmed from Human01 tile data:** in the 96×84 MAP's top-down row 34,
columns 38–41 reference `DESERT.BTS` background keys 771–774 with foreground
word 0. Adjacent columns 42–43 have background 2460 and foreground keys
353–354. The corresponding pieces are part of the same visible cliff run.
This confirms the run uses multi-cell prepainted pieces in the native tile
planes. In the composite, front-facing walls show a slim ochre crest, broad
red facets with deep cracks, and broken stone at the base. Back-facing
edges show mainly the crest. The art tools used to produce the original
tiles remain unknown. Rustfront's new source illustration is original and
its indexed pieces use the engine's ground and keyed foreground passes.

```sh
od -An -v -tu2 -j $((8+(34*96+38)*4)) -N 24 data/DCOLONY/SCENARIO/HUMAN/HUMAN01.MAP
```

Human01 MAP SHA-256 `09d712271c8deca56521a82988e75e44caa6c04dcff83e7e581bae61511f09f9`.

The curved outline in the composite of top-down cells (32,19)–(55,38)
crosses tile boundaries at varying heights and inclinations. The loader
uses the authored background and foreground IDs and their flip bits
directly. Rustfront can bake an original Bézier curve into its foreground
atlas before slicing it into cells. The curve is an authoring input for
Rustfront. The retail author's method remains unknown.

The foreground flank at map columns 42–43 spans top-down rows 34–37.
Its visible tile pairs are `353/354`, `363/364`, `373/374`, and `383/384`
from crest to foot. In the native composite the shoulder bends over several
32×32 cells and the toe projects into the surrounding substrate. This is
pixel coverage across tile cells. The movement obstacle is stored separately
in MAP flag bit 9 (see the map storage section below). Rustfront uses original
2×2 painted ridge sections to give its own shapes room for a broad face and apron.

```sh
for row in 34 35 36 37; do
  od -An -v -tu2 -j $((8+(row*96+42)*4)) -N 8 data/DCOLONY/SCENARIO/HUMAN/HUMAN01.MAP
done
```

```sh
env SDL_VIDEODRIVER=dummy build/bin/dark-colony \
  --map SCENARIO/HUMAN/HUMAN01.MAP --screenshot /private/tmp/dc-terrain-reference.bmp
```

The previous engine loader (`86ef7e8`) added synthetic keys and full pixel
copies for every water phase. DESERT had 1382 native tiles expanded to 2222
atlas entries, occupying 768x2976x4 = 9,142,272 bytes (8.72 MiB). The indexed
replacement retains 1382x1024 = 1,415,168 bytes (1.35 MiB), plus its palette,
key lookup and one water-selection byte per tile. No synthetic tiles or water
pixel copies remain. `R_DrawIndexed` is shared by sprites and terrain and
expands only the requested source rectangle into the existing reusable SDL
upload surface. The final framebuffer/upload format remains ARGB; terrain
source storage does not. No OpenGL or palette shader is required.

**Existing engine behavior preserved, not verified retail behavior:** the old
water heuristic accepts palette indices 201–211 with R<80, G>36, B>36 and
G+B>2R. A tile animates when at least 96 pixels qualify and they comprise at
least one quarter of its nontransparent pixels. The cycling subset is the
qualifying entries within 201–207, ascending, advancing every 180 ms. At draw
time, destination palette entry i selects cycle[(i+phase)%count]; static tiles
keep the base palette. The old wave ranking selected the top seven out of at
most seven candidates, so removing that ranking changes no selection.
ATLANTIS selects five cycling colors; the other three BTS files select seven.

These thresholds, palette ranges and 180-ms period were already in the engine.
This task does not establish them from DC.EXE, nor does it establish whether
retail cycles globally or restricts cycling to specific tiles. Preserve that
unknown; a future native palette investigation should replace the heuristic
from evidence rather than tune it visually. The confirmed retail 8-bit
DirectDraw surface/shared-palette evidence remains in the preceding section.

Asset fingerprints and native tile counts:

| BTS | Tiles | SHA-256 |
| --- | ---: | --- |
| ATLANTIS | 1313 | `61a2aed6ac8d36fcb6fe07f14dfe96ead9bedf5320d6f951cbedd7d381dc9420` |
| DESERT | 1382 | `3243b51139cb3cf71de9336ee282ba1502c90e2b12520ac1c349965c7f97fc6d` |
| HTRAIN | 749 | `af18c80699bc610997fb7cc83c16599fca5677ae867b2fa0728067f492751495` |
| JUNGLE | 1320 | `ab72a4cb1358de2e5ea4ad190fe634d43046d1320311e93e6ad3e15035d8b02e` |

`test_terrain_loading` checks all 4764 native tiles across seven 180-ms phases
and all four map flips against fingerprints captured from the old ARGB path.
It additionally checks byte-identical native indexed storage, absence of
terrain textures/synthetic animations, live palette edits, transparency,
cropping, scaling and clipping. Its single-row map uses camera Y=-32 because
`L_ScreenYF` maps world Y=0 to map height; an initial baseline harness without
that offset drew outside the output and was discarded, not used as a golden.
The retained camera value is test geometry, not a gameplay offset correction.

```sh
make -j8 all build/bin/tests/dark-colony/test_terrain_loading
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_terrain_loading
env SDL_VIDEODRIVER=dummy make test-dark-colony test-layout
env SDL_VIDEODRIVER=dummy build/bin/dark-colony \
  --screenshot /private/tmp/dc-indexed-terrain.bmp
```

HUMAN01's BMP remains byte-identical to `86ef7e8` (SHA-256
`d791c1fdb6914dcaf0cffc77a9f48250d4f276b081e9c38965fa8504c081910c`).
Temporary per-BTS allocation/palette diagnostics were removed after verification.
The old auxiliary multi-game loader catalog also needed to read only allocated
sprite directions after the preceding memory change; missing slots still hash
as zero, preserving its previous fingerprint format.

Final verification: all 29 Dark Colony tests and sprite layout pass; all four
binaries build and pass dummy-video smoke checks. The full SPR/FIN catalog
remains identical to the preceding revision. The same headless HUMAN01 run
measures 48,988,160 bytes maximum RSS and 39,847,232 bytes peak physical
footprint with `/usr/bin/time -l`; these are headless process measurements,
not a new windowed-game measurement. Tags were regenerated and the diff checked.

## Confirmed fog, map flags and day/night clock (2026-09-10)

This trace supersedes the opening report's unverified fog model and the
2026-09-03 audit's remaining unknowns where explicitly identified below.
Evidence: retail `data/DCOLONY/DC.EXE`, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
566272 bytes, PE32 image base `0x400000`. The local r2ghidra decompilation
was used to find candidates; fresh radare2 instruction listings established
addresses, register arguments, flags and integer operations. In particular,
Watcom register arguments must not be inferred from decompiler signatures.

### Map storage and visibility ownership

**Confirmed:** `0x44e720` reads 32-bit width and height, two 16-bit tile IDs
per cell, then a separate 16-bit flag plane. Runtime terrain packs
`background | (foreground << 11) | (flags << 22)` into one dword. Rows at
map `+4` are top-down; `+0x404` is a reversed row-pointer view of the same
storage. The visibility/occupancy rows are at `+0x804`; additional occupancy
planes are at `+0xc04` and `+0x1004`. These are distinct from terrain.

`0x44ea30` forces terrain bit 29 on when bit 31 is absent: in the on-disk
flag word, non-obstacles (bit 9 clear) always get sight-pass bit 7. Bit 8
means near-only current visibility. Bit 9 remains the movement obstacle.
The existing tile-flip interpretation (bits 5 and 6) is unchanged.

The engine now retains the full normalized flag word instead of discarding
all but movement and flips. Level cleanup owns this plane and the visibility
plane. It still decodes tile IDs into the common renderer arrays; it does not
copy DC's pointer aliases or impose its 11-bit tile-ID packing on other games.
As with Doom's level geometry and REJECT storage in
`reference/DOOM/p_setup.c`, visibility belongs to the active
level, independent of renderer resources. A tile grid is necessary here:
DC's authored traversal consumes cell flags, whereas Doom's REJECT bits
represent sector pairs.

**Confirmed engine bug:** bottom-up terrain rectangles were drawn using
`L_ScreenYF(height,y) = height-y`, the transform for continuous world points.
The first terrain row therefore started one cell below its proper rectangle.
Tile, overlay and blocked-cell drawing now use `L_ScreenY = height-1-y`,
already used by the minimap and tile sort keys. World points retain the
continuous transform. The two-row framebuffer test verifies the alignment;
the BTS catalog still produces identical pixels for every tile/flip/water
phase when its camera targets the corrected cell rectangle.

**Correction:** the `kev: maskbuffer` allocation at `0x432c53` is only
`0x7000` bytes, stored at `0x4e1844`; the references examined do not make it
the simulation visibility plane. `0x44ecd0` separately allocates the
viewport-sized light buffer at viewport `+0x1c`. Neither allocation's label
establishes a three-value simulation encoding.

### Sight traversal and bit layout

**Confirmed:** explored terrain uses bit 31, `0x80000000`. Current sight for
team `t` uses `0x40000000 >> t`, for teams 0 through 7. The local allied mask
is stored at game `+0x19c0` with team stride `0xe30`. The clear pass at
`0x441a20` removes current team visibility while preserving exploration and
native occupancy/memory metadata. The engine stores current team bits plus
persistent local exploration; SCN alliances initialize the team masks.

`0x446158` visits active objects (native stride `0xdc`), requires team < 8,
and skips object `+0xcb` values 1 and 2. It selects one of sixteen specialized
traversals according to flying sight, aircraft detection, local alliance and
whether clipping is necessary. `0x4447a0` and `0x4458d0` establish the ground
rules; `0x441d54` establishes flying sight:

- Reveal the current cell before pruning. If flag bit 7 is absent, stop its
  descendants for ground observers. Flying sight ignores this pruning.
- At tree depth >= 2, flag bit 8 suppresses current team visibility, but an
  allied observer still marks the terrain explored. This rule also applies
  to flying sight. It does not itself stop descendants.
- Clipped traversals stop an out-of-bounds branch.

The root pointer table starts at `0x483fbc`. Indices 1 through 10 point to
`0x477128`, `0x477364`, `0x477860`, `0x4780cc`, `0x478eb8`, `0x47a224`,
`0x47bbc0`, `0x47dd9c`, `0x480918`, and `0x483f94`. Nodes are 44 bytes:
signed X/Y offsets, `(child_count-1)*4`, and eight child pointers. The stack
visits children in reverse pointer order; `0x47608c` supplies depth increments.
Open-terrain counts are 5, 13, 29, 49, 81, 113, 149, 197, 253, 317. Each is
an integer Euclidean circle, but its parent branches determine occlusion.
A generic ray or distance test would not reproduce that pruning.

The new C extractor verifies that all ten trees are restrictions of the
largest tree with identical cells, parent coordinates and depths. It also
checks that squared distance strictly increases along every parent edge.
The engine therefore needs just 317 offsets/depths/subtree ends; skipping a
subtree preserves native occlusion without ten duplicate tables. Table index
0 is not one of these roots. Values at indices 11/12 are 1/15, not valid
pointers, despite the traversal's broader radius bound; the engine accepts
only the ten verified radii.

### Soft square brightness, not a DOTT overlay

**Confirmed:** `0x44ee68` samples brightness 16 for currently visible terrain,
10 for explored terrain and 0 for undiscovered terrain. The bypass flag
skips visibility masking. It replicates boundary samples, averages four
adjacent cells with `sum >> 2` at each tile corner, and interpolates across
each 32×32 tile. First interpolate left/right edges vertically with integer
division by 31, then interpolate horizontally with another division by 31.
Do not replace this with one floating-point bilinear interpolation: intermediate
truncation changes the stepped contour.

`0x44ecd0` constructs the 17×17×32 lookup table at `0x50f62c`:
`(((31-position)*a + position*b)/31) << 3`. Rendering ORs the selector into
the bottom three bits. Thus there are seventeen brightness levels, with
square/rectangular patches formed by quantized interpolation, not a fixed
2×2 alpha mask inside each terrain tile. The user's screenshots are visually
consistent with these patches; the algorithm and constants come from the
instructions, not tuning against a screenshot.

`0x44a7b0` generates the RMP light bank using intensity 0..31 and selector
0..7: channels are scaled by intensity/16 and clamped, then mapped back into
the palette. The selector also affects color remapping, including team slots
138..143. The engine implements the same 0/10/16 samples and integer light
field as its default, then multiplies the composed RGB world by light/16.
It does **not** yet reproduce every RMP nearest-palette choice or the native
per-layer light selector. UI is drawn afterward; the fog texture is clipped
to the world viewport and owned by the renderer. Terrain sampling is stable
under camera scrolling and independent of unit sprite dimensions.

**Disproven:** DOTT.SPR is not the source of this fog gradient. Its GAMESTAT
field with value 7 is not a seven-cell radius. The native radius is from
OBS_DAY/OBS_NIGHT; DOTT has 8/8. The previously inferred 0/1/2 cell encoding
and per-unit radial-sprite compositor are superseded by the bitfield and
light-buffer consumers above.

### Day/night timing, vision and HUD

**Confirmed:** GAMESTAT loader `0x4385f8`, specifically the destination
addresses near `0x4387bb–0x4387c5`, places OBS_DAY at type `+0x14`
(`0x4ec894`) and OBS_NIGHT at `+0x10` (`0x4ec890`), stride `0x118`.
Consequently game `+0x540` is a **night weight**, 0 by day and 256 at night.
`0x446240–0x44625e` computes
`(night_weight*night + (256-night_weight)*day) >> 8`.
Troopers have 7/4 sight and Greys 4/7; these are separately authored C stats,
not a runtime dependency on extracted GAMESTAT tables. Field 12, copied to
`0x4ec8e0` (type `+0x60`), selects the flying-sight traversal. Field 10 is a
movement category, despite the older generated enum naming it FLY. Scout,
Ortu and buildings bypass ground pruning; ordinary infantry does not.

SCN load `0x41a61c` writes starting phase to `+0x53c`, phase length to
`+0x534`, elapsed phase time to `+0x530`, and transition length to `+0x538`;
initial night weight is `phase << 8`. These are header values 2..5 in our
parser. HUMAN01 supplies day, 6750, 1500, 75. The ticker at
`0x418aba–0x418b46` increments elapsed time, flips phase and resets elapsed
to zero when elapsed **exceeds** phase length. During the transition:
night weight is `(elapsed<<8)/transition` entering night, or its complement
to 256 entering day. `0x418b54` refreshes sight every sixteen native tics;
`0x4189b8` supplies startup visibility. A full native tick is 66 ms at the
default speed (`0x41a728`, `0x41cb5a–0x41cbc5`, documented above). The engine
uses cumulative 66 ms boundaries on its 30 Hz thinker clock, avoiding a
cycle that runs twice as fast. This environment cadence is the shared
engine default; maps without a cycle duration stay in daylight.

HUD initialization `0x437630` loads `sprites/cloc`, divides its frame count
in half and divides phase duration by that half. `0x4376a8` chooses a frame
from the first half by day and the second half by night, clamping the exact
phase endpoint to its last frame. `0x4377e3–0x437806` subtracts the SPR
cell displacement from the (608,450) draw origin; the blitter reapplies it.
`0x437824` prints the total elapsed clock divided by phase length and by two.
The engine uses this native dial from its separate UI image cache and removes
CLOC from gameplay sprite IDs. Its day counter now uses the world clock,
not a parallel HUD timer. `SPRITES/CLOC.SPR` contains 36 28×28 cells with
(66,67) displacement; SHA-256
`99453d9544a3afbd64af760e9e1baf437127f30f7c9c4e848f70fbe1157fcb65`.
GAMESTAT.TXT SHA-256:
`ed13afe21ffea368a5892b49de40ef063014c0a9376c5d5bb5abf1396cb27629`.

**Superseded (2026-10-02):** this paragraph previously listed a night terrain
tint as unknown. The tint exists and is not a palette upload; see
[Night terrain selector and day/night direct-hit damage](#night-terrain-selector-and-daynight-direct-hit-damage-2026-10-02).
The pathfinding-stamp reading of `0x440ab4` stands.

### Remaining fidelity boundaries

The common renderer, picking, minimap, model snapshots and target acquisition
now use current sight; exploration survives losing sight and observer death.
Games whose authored sight is still absent use an explicit engine default of
seven cells for selectable actors. This is engine policy, not evidence about
Dark Reign, 7th Legion or KKND. Dark Reign now initializes `team` from `owner`
so enemy units cannot reveal the player's map by retaining team zero.

Native `0x450078` also remembers object/type metadata in visibility-cell bits
10..17; drawing at `0x4368c9–0x436a2b` uses remembered representations outside
current sight. That object-memory rendering is not yet ported. Other
unported details include detection updates at object `+0xca` (type `+0x6c`),
status-10 sight shrinking by `(radius*(150-object[+0x46]))/150`, and special
observer eligibility outside our live actors. Native super-unit types
69..76 have 10/8 or 8/10 sight, but the current engine maps them to the normal
Trooper/Grey actor types; they still inherit those normal stats. These limits
must not be mistaken for confirmed native equivalence.

### Reproduction and verification

```sh
make build/dc_sight_gen
build/dc_sight_gen data/DCOLONY/DC.EXE > /private/tmp/dc-sight.h
cmp play/p_sight_data.h /private/tmp/dc-sight.h
r2 -q -e bin.cache=true -e scr.color=false \
  -c 'af @ 0x44ecd0; pdf @ 0x44ecd0; af @ 0x44ee68; pdf @ 0x44ee68' \
  -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false \
  -c 'af @ 0x4458d0; pdf @ 0x4458d0; af @ 0x446158; pdf @ 0x446158' \
  -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false \
  -c 'af @ 0x418818; pdf @ 0x418818; af @ 0x437630; pdf @ 0x437630' \
  -c q data/DCOLONY/DC.EXE
build/dc_info_conv --cell 0 data/DCOLONY/SPRITES/CLOC.SPR
env SDL_VIDEODRIVER=dummy make test-dark-colony test-dark-reign test-7legion test-kknd
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-fog.bmp
```

`test_fog` checks all circle cells, branch occlusion, flying and near-only
rules, map edges, alliances, retained exploration, day/night sight reversal,
phase transitions, native clock cadence, exact interpolation samples,
software-rendered brightness, camera movement, HUD exclusion, bottom-up row
alignment, and real HUMAN01 flag/header decoding. The BTS render catalog
checks unchanged source pixels and metadata. The separate cross-game DC
command fixture still fails to earn its required build funds on the unchanged
revision as well; the Dark Reign command test now rejects unseen targets.

## Persistent commander rank and selection composition (2026-09-10)

**Provenance:** the user supplied two retail HUMAN01 screenshots, one with
unselected troops and one with the group selected. The first shows a persistent
blue chevron over the human commander; the second shows a green segmented meter,
a green star and the same blue chevron, vertically composed. These are local
conversation attachments, not external web images. Executable SHA-256 remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.

**Confirmed controlling routine:** `0x4333b4` iterates the 800 native objects,
rejecting inactive/destroyed (`+0x2c` = 0 or 10), team 8 and unseen objects before
examining selection byte `+0x13`. It reads presentation flags from native type
record `0x4ec880 + type * 0x118 + 0xf4`. The GAMESTAT loader `0x4385f8` reads
that field from numeric column 23 (zero based, excluding the sprite prefix).
The committed `dc_gamestat_units[].values[23]` contains that existing extracted
metadata; it is used for presentation only, not to load gameplay balance.

| Native types | Race | Flags, in rank order | Unselected badge cells |
| --- | --- | --- | --- |
| 69–72 (TRSC) | 0 | 12, 28, 44, 60 | CLIENT 35, 36, 37, 38 |
| 73–76 (GRAY) | 1 | 12, 28, 44, 60 | CLIENT 47, 48, 49, 50 |

At `0x43349e–0x433545`, bit 4 enables the persistent badge and rank is
`(flags & 0x70) >> 4`. Race comes from type `+4`, not team color. The selected
branch `0x433753–0x4337c1` draws the same badge and a star. Ordinary selected
units use cells 0–4; bit 2 uses 5–9; commanders use 10–14. The five health
colors are selected by **integer percentage** `hp * 100 / max_hp`, with tests
`>80`, `>60`, `>40`, `>20`, otherwise critical, at `0x4336d2–0x433725`.

**Confirmed asset:** `INTRFACE/CLIENT.SPR`, SHA-256
`3f790667ec55fa6d982a3d9c9c5035ee892d6563f56bedc2d1b028e1d24c56f2`,
has 51 cells. Cell 0 is 12x5. Cells 30–33 are explosion graphics, **not rank
badges**. The former `30 + (type - 69) % 4` lookup and imposed 30x15 rectangle
were therefore disproven. CLIENT stays a separately cached UI image and is drawn
at native cell dimensions without team palette translation.

### Shared native origin

`0x438972–0x4389f8` loads STAND, unions its directions with `0x4239f0`, and
asks `0x423ccc` for attachment slot **6 of STAND0's first frame**. The frame
records previously called `unknown_04[160]` are eight 20-byte records:
`char name[16]; int16_t x, y`. The FIN loader `0x4230ac` reads eight records per
164-byte frame. `0x422f4e` explicitly treats `NONAME` as no attachment.
`0x423ccc` negates file Y, and the type loader negates it again; the overlay's
screen offset is consequently the authored `(x,y)` directly.

Without that attachment, type `+0x58,+0x5c` is `(0, -standing_max_y / 8)` in
retail's scaled bounds. `0x4238c8` visits all commands in all standing frames,
uses SPR dimensions and FIN command offsets, and `0x4239f0` unions all 32
possible directions. For screen-space height this reduces to the minimum of
`FIN.offset.y - SPR.height`. It is not a scan of opaque pixels, the current
walking frame, or only the first standing facing. SHUF completion remains a
separate presentation rule and is not added to this native STAND union.

TRSC and GRAY STAND0 both have slot 6 `NONAME (0,0)`. Their standing tops are
respectively -43 and -34 pixels. Asset SHA-256 values:

- TRSC.FIN: `eb94f6f3fff53b9f46f1540abf5287c11f83a7db7957d6288b2330b13e1f3b2a`;
  frame 0 at file offset 1,588, attachment 6 at 1,712.
- GRAY.FIN: `077887b708009109740a518bf8cff9c547a21145617dbf5dde575342fe5a641a`.
- HUMAN01.SCN: `af82c538181ca182481562dfa75ff1f39038a58445b019cd6a52426b33e968e7`.
- GAMESTAT/GAMESTAT.TXT: `ed13afe21ffea368a5892b49de40ef063014c0a9376c5d5bb5abf1396cb27629`.

Let `P` be projected object XY/Z plus the native type offset and, for city
objects, the existing slot rendering offset. `0x4334e4–0x433509` and
`0x4336a0–0x4336cf` subtract half the first CLIENT cell width and its height,
giving `B = P - (6,5)`. All following offsets are from that one base:

| Part | Cell | Offset from B | Instruction evidence |
| --- | --- | --- | --- |
| Ordinary selection | health color 0–4 | (0,-2) | 0x433733, 0x4337e2 |
| Rank badge | human 35+rank / alien 47+rank | (0,-3*rank) | 0x43350b–0x433521, 0x433759–0x433775 |
| Commander selection star | 10+health color | (0,-8-3*rank) | 0x43379b–0x4337bc |
| Commander segmented meter | 15+min(9,charge*9/32) | (0,-12-3*rank) | 0x433857–0x4338bc |

Bit 8 enables the segmented meter. Its charge is native object byte `+0x0a`,
initialized to `0x40` by `0x419d44` (store immediately after `0x4114a4`). Thus
HUMAN01's newly delivered type-69 commander shows full cell 24. This is **not a
health bar**: health colors the star while charge controls the segments.

**Supersedes the earlier selection-anchor section:** the previous canonical
standing-pose height and configured 3-pixel gap were an engine policy. This
change replaces them with the now-traced retail origin and relative offsets;
the stability requirement is preserved. At projected `(128,110)`, the human
sergeant's badge/star/meter destinations are `(122,62)`, `(122,54)`, `(122,50)`.
The badge occupies the same position with selection off. The generic damaged
unit health rectangle is also suppressed for DC; native selection uses colors.

### Implementation and verification

`games/dark-colony/r_selection.c` owns origin extraction, rank/health lookup,
composition and drawing. The game loads a single origin per sprite from the
checked native FIN records after dependencies are cached. No native data or
callbacks are attached to renderer-owned sprite textures. Shared drawing invokes
the game's overlay pass **after all world bodies**, so another unit cannot paint
over a badge. This follows the late overlay separation of Doom's
`reference/DOOM/r_things.c:R_DrawMasked`, while retaining DC's native world-unit
UI semantics rather than treating it as a weapon psprite or simulation effect.
The old selected-only callback, shared sprite-marker positioning and guessed
badge rectangle are removed.

Temporary `OPEN_RTS_DEBUG_SELECTION` logging captured type, selected flag,
native presentation flags, rank, origin and charge. It confirmed HUMAN01 type 69
was initially unselected and had charge 64; logging was removed after diagnosis.
A first test exposed unresolved SPR path aliases during recursive cache loading:
origin calculation now uses the same native bare-name/SPRITES-path lookup as
FIN layer drawing. An initial overlay call in `R_DrawThings` alone did not reach
the sorted scene path; both scene paths now run the final overlay pass.

Reproduce with:

```sh
r2 -q -e scr.color=0 -e bin.cache=true -c 'af @ 0x4333b4' \
  -c 'pdf @ 0x4333b4' -c q data/DCOLONY/DC.EXE
make dc-spr-extract
build/dc_spr_extract data/DCOLONY /private/tmp/dc-interface
make build/bin/tests/dark-colony/test_selection_overlays
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_selection_overlays
```

The focused test compares indexed source pixels at independently specified
retail destinations for all eight commander types, both selection states,
all health thresholds, and charge boundaries. It checks ordinary troops and
suppresses dead actors. It also runs actual HUMAN01 until the initial infantry
arrive, confirms the type-69 commander's startup charge, and writes selected and
unselected scene previews to `/private/tmp/dc-human01-{selected,unselected}.bmp`.
Those previews were visually inspected against the supplied composition.
Existing Trooper tests verify stability through all walking frames/facings and
XY/Z/camera translation, along with unchanged native death pixels and timing.

**Remaining scope/unknowns:** commander charge consumption and regeneration are
not implemented by this rendering fix. The game-owned byte retains the native
startup value and the renderer responds to its value; it does not invent a
recharge timer. Retail bit 1 additionally draws cells 25–34 at `B+(-8,-7)`;
`+0xd6` can select a star for a noncommander; and bit 8 with native type `+0x110`
not -1 can draw cells 39–46 at `B+(0,-9-3*rank)` for special-ability readiness.
The readiness index is `max(0,(charge-32)*7/223)`, with the full index blinking
between cells 39 and 46 using client `+0xfc` bit 8. At `0x40a323–0x40a329`,
client `+0xfc` copies the native simulation counter at level `+0x94c`.
These additional ability
indicators and their gameplay dispatch remain outside this rank-badge fix;
HUMAN01's type-69 commander has `+0x110 == -1` and does not use the readiness row.
Native spawning also normalizes types 69–72 and 73–76 against the team's rank
byte at team `+0x19bc` in `0x419d44`; team promotion gameplay remains unchanged.

Final verification: `make`, all 31 Dark Colony tests, the standalone sprite
layout test (including Reaper timing), and all four games' headless `--check`
commands passed. `make tags` regenerated the checked-in symbol indexes.

## Projectile implementation evidence (2026-09-11)

**Confirmed:** `data/DCOLONY/ANIMATE/MISA.FIN` contains six authored
animations and 124 FIN frames. Its first animation uses FIN frames 0–23, and
`data/DCOLONY/SPRITES/MISA.SPR` contains 24 raw cells. Because runtime FIN
frames follow the raw SPR cells, the first complete MISA image is logical frame
24. The loader already combines this SPR/FIN pair into the common sprite
representation.

**Inferred implementation:** the Barrager (`MT_THUNDERBOLT`, native sprite
`BARR`) launches the first MISA animation as a cannonball. Its missile type,
speed (8 map cells per second), and damage (180) are authored in the C gameplay
tables so the behavior is deterministic. These are implementation choices, not
claimed retail constants.

**Unknown:** the retail executable's exact projectile type, speed, collision
timing, and whether MISA is specifically the Barrager projectile have not yet
been traced. Do not treat the Barrager-to-MISA mapping or speed as executable-
confirmed native behavior.

**Implementation consequence:** the runtime now follows Doom's
`P_SpawnMissile`/`P_MobjThinker`/`P_ExplodeMissile` model. A missile is an
ordinary thinker-linked mobj; its type supplies speed and damage through
`mobjinfo`, and `mobj->target` stores the originator. It has no separate
target, damage, speed, or range state. Each tic moves it, checks map collision,
and performs swept collision against the first eligible non-allied mobj. Impact
uses the missile's death state, just as Doom does. The intentional Dark Colony
adaptation is planar movement and no friendly fire, so allied mobjs are passed
through. Reproduce the behavior with
`build/bin/tests/dark-colony/test_projectiles`.

## HUMAN02 sprite offsets after terrain-row correction (2026-09-12)

**Confirmed regression and corrected attribution:** the user's city and vent
screenshots show sprite content one 32-pixel terrain row too low. A HUMAN02
city render from `86ef7e8^` and the same render after applying `86ef7e8` are
byte-identical. Shared SPR/FIN cache ownership, compact direction storage and
software texture access therefore do not explain this case. `67d3c98` later
changed terrain rectangles from `height-y` to `height-1-y`, moving terrain up
one row, but retained two compensations for the old terrain placement:

- Loaded and newly produced city buildings used
  `render_offset=(-slot.x, slot.y+g_cell_h)`. Remove the extra cell height;
  only native slot cancellation belongs in this offset.
- Vent visual/harvesting attachment used `(cell.x+0.5, cell.y-0.5)`. Use the
  cell center, so both the vent mobj and harvesting destination move together.

Terrain rectangles, continuous world projection, SPR geometry and FIN layer
commands are unchanged. This supersedes the old city-row and vent-attachment
justifications above; a global sprite shift would incorrectly move ordinary
actors whose positions were already cell-centered.

**Native evidence reconfirmed:** DC.EXE SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
At `0x419f1a..0x419f3e`, ordinary object construction stores each SCN coordinate
as `(cell<<8)+0x80`. At `0x436662..0x436687`, city rendering subtracts the
native slot offsets and adds FIN offsets, with no extra terrain-row term.
The city constructor and slot table remain documented above (`0x4412d4`,
`0x475b64`). No new asset format or special vent drawing rule was discovered.
The complete retail editor-stamp/vent-attachment path remains **unknown**;
cell-center placement is supported by the constructor, corrected map transform
and the HUMAN02 crater alignment, not a new claim about that untraced path.

**Diagnostics:** temporary `OPEN_RTS_DEBUG_SPRITE_OFFSETS` logging reported
HUMAN02 EXCOPOD anchor `(256,355)`, object offset `(64,47)`, FIN `(-114,12)`,
cell size `116x149` and draw position `(210,265)`. Slot cancellation should
produce offset `(64,15)` and draw position `(210,233)`. Barracks similarly
moves from `(288,334)` to `(288,302)` with the same camera and terrain.
The focused vent render now places VENT2's glow inside the crater rather than
below it. All temporary diagnostics were removed.

**Production consequence:** the corrected Barracks handoff is
`(56.5,52.53125)` instead of `(56.5,51.53125)`, derived from unchanged final
release/standing FIN offsets. Logging confirmed that its cell is walkable,
but the separate spawn bounding-box check rejected adjacent foundation cells.
Use the authored handoff point and test its cell with `L_IsWalkable` in both
model and interactive production. A blocked exit still waits and retries;
it never selects another location. Delete the two redundant bounding-box
helpers. This is an engine handoff rule, not a newly verified retail collision
algorithm. Doom's `reference/DOOM/p_mobj.c::P_SpawnMobj` similarly installs an
authored position directly; the caller controls whether spawning is allowed.
Generic free-space searches for other products remain unchanged.

**Regression coverage:** city-origin and vent-cell-center assertions fail on
the unfixed tree. City tests cover HUMAN02 and HUMAN03, model snapshots retain
native physical coordinates with corrected offsets, and production verifies
new Sci-Pod slot cancellation. The Barracks test covers two queued Troopers,
exact FIN-to-mobj continuity, sidebar production and blocked-exit retry.
The native FIN/SPR tests and terrain catalog guard against asset changes.
Reproduce the focused checks and images:

```sh
r2 -q -e scr.color=false -e bin.cache=true \
  -c 'pd 12 @ 0x419f1a' -c 'pd 25 @ 0x436650' -c q data/DCOLONY/DC.EXE
env SDL_VIDEODRIVER=dummy make -j8 all test-dark-colony test-layout
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_city_layout
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_vent_states
env SDL_VIDEODRIVER=dummy build/bin/dark-colony \
  --screenshot /private/tmp/dc-human02-fixed.bmp data/DCOLONY \
  SCENARIO/HUMAN/HUMAN02.MAP SPRITES/TROOPER1.SPR
```

City and vent tests write `/private/tmp/city-human02.bmp` and
`/private/tmp/vent-active.bmp`. These are engine regression previews, not
retail framebuffer captures.

Verification passed: all four game builds, all four per-game test suites,
Dark Colony sprite layout/Reaper timing, all four dummy-video smoke checks,
HUMAN02 screenshot inspection, regenerated tags and `git diff --check`.

## Barrager stationary pose placement (2026-09-12)

**Confirmed asset/layout defect in our selection:** BARR has eight even
STAND labels, eight odd singleton MOVE labels interleaved with them at native
frames 0–15, and eight later SHUF labels at frames 132–139. The old standing
definition already had sixteen rotations, but selected those later SHUF
commands for the odd directions. SHUF reuses the same SPR cells with different
placement. It is not an eight-frame temporal shuffle animation.

| FIN suffix | SPR cell | MOVE offset | SHUF offset |
| --- | --- | --- | --- |
| 1 | 1, mirrored | (-30,34) | (-38,45) |
| 3 | 3, mirrored | (-29,34) | (-37,44) |
| 5 | 5, mirrored | (-31,33) | (-39,44) |
| 7 | 7, mirrored | (-28,31) | (-35,41) |
| 9 | 7 | (-159,31) | (-159,41) |
| 11 | 5 | (-159,33) | (-159,44) |
| 13 | 3 | (-159,34) | (-159,44) |
| 15 | 1 | (-159,34) | (-159,45) |

The 10–11 pixel vertical alternation and 7–8 pixel mirrored horizontal
alternation are differences between complete native commands, not missing
SPR displacement or a renderer correction to estimate. For example, cell 1
is 68×63 with displacement (128,104): MOVE15 draws at (-31,-29) relative to
the object, while SHUF15 draws at (-31,-18).

**Implementation/presentation policy:** when completing an absent standing
direction from SHUF, prefer the same prefix/direction's singleton MOVE label
if present. Preserve that entire frame, not just its offset. Otherwise retain
SHUF, including animated SHUF where authored. This supersedes unconditional
SHUF selection in the September 9 stationary/travel section. All original
FIN records remain individually addressable; animated MOVE ranges and state
timing are unchanged. The standing set still contains sixteen rotations.
This implements the requested stationary turning presentation; it does not
claim that retail merges STAND, MOVE and SHUF in this way.

**Scope audit:** among readable retail FIN files, the only differing command
streams when both an absent STAND direction's SHUF and singleton MOVE exist
are BARR's eight odd directions, ATRIL's mirrored suffixes 1/3/5 (MOVE X is
two pixels less), and REAP's mirrored suffixes 1/3/5/7 (MOVE X is seven pixels
less). Other matching pairs, including EXPL and SLUG, retain their commands.
ORTU's animated MOVE is not substituted. The scan also found singleton MOVE
without SHUF in AIRD, BEON, GRND, GRUB, LUNA, MAKT, PSYC, RNAT, SALY, SARG,
SCGM, SCOU, SPID and ZISP; this change does not expand those standing sets.
TRUK's absent SHUF7 remains absent. No pixel data, palette, dimensions, or
native command bytes are changed.

**Executable reconfirmation:** the executable fingerprint below is unchanged.
At `0x438939–0x43895a`, type setup loads MOVE into type +0x7c; at
`0x43895f–0x438983` it loads STAND separately into +0x80.
`0x423acb–0x423b12` performs literal prefix/action/direction lookup.
There is no SHUF substitution in those paths. FIN loading at
`0x423745–0x42375f` multiplies command X/Y by eight and negates Y for native
world coordinates; it does not scale the Y offset by 3/4. Queue setup at
`0x432e61–0x432e9d` converts world eighth-pixels to screen coordinates.
The normal body blitter adds SPR displacement X at `0x45c0bd–0x45c0ca` and
subtracts cell height at `0x45c0df–0x45c0e3`. The mirrored path uses width
at `0x45c479–0x45c485` for its right-to-left draw and also subtracts height
at `0x45c49a–0x45c49e`. No additional vertical-displacement correction was
established. Native SHUF dispatch and any further retail turning behavior
remain **unknown**. Do not infer those from the similar-looking offsets.

**Evidence fingerprints (SHA-256):**

| Asset | SHA-256 |
| --- | --- |
| BARR.FIN | `08ef8a38d3d0ba5629dcd58c91441569dde7c4ed09c60925b4a86d3d33c65894` |
| BARR.SPR | `446622924f43aefe33726a28b274d8c050e059cecee60fe47dc419acc848f28d` |
| ATRIL.FIN | `84bc2c0a62db56cd2eed1316148d3f08a4d6d8d69a280ffaf46d7b55779e7455` |
| REAP.FIN | `44d1e85d5a28bca0ca3e45b5bc8032544f16e1dc04fdfd655c3d70ec15ab540b` |

BARR's label/frame/command file offsets are 104/1124/38680. Its labels are
20 bytes, frame records 164 bytes, and commands 22 bytes.

**Verification:** temporary `OPEN_RTS_DEBUG_TURN_POSES` diagnostics printed
the standing rotation count, selected FIN frame, cell, offset and flags.
They confirmed the eight odd selections changing from FIN 132–139 to the
interleaved frames 1,3,…15. Logging was removed after use.
`test_barrager_turning` compares every rendered pixel for all sixteen angles
against the independent native STAND/singleton MOVE command and SPR pixels;
it failed at exactly the eight odd angles before the fix. It writes a contact
sheet to `/private/tmp/barrager-turning.bmp`. This verifies native placement,
not retail animation dispatch or a subjective absence of all visual motion.
The flow-field test now checks Barrager as well as Exploiter: no translation
while turning, sixteen standing rotations including intermediate poses, then
eight animated travel directions. The definition test covers complete layer
metadata for BARR, ATRIL, REAP, EXPL, TRSC, SLUG and ORTU.

```sh
build/dc_info_conv --label BARRMOVE15 data/DCOLONY/ANIMATE/BARR.FIN
build/dc_info_conv --label BARRSHUF15 data/DCOLONY/ANIMATE/BARR.FIN
build/dc_info_conv --cell 1 data/DCOLONY/SPRITES/BARR.SPR
env SDL_VIDEODRIVER=dummy make -j8 all test-dark-colony test-layout
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_barrager_turning
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
```

## Complete human city construction animations (2026-09-12)

**Confirmed bug:** the first available Human02 module, Sci-Pod (type 20),
entered its DROP construction chain, but the next purchase, Robo-Ftr (type 18),
returned -1 from `G_ModelBuildingStateForProduct` and kept its finished spawn
state. Barracks and Exo-Ctr explicitly selected standing states; Research Bay
also returned -1. Temporary `OPEN_RTS_DEBUG_CONSTRUCTION` logging reproduced
Sci-Pod followed by Robo-Ftr; the new consecutive-purchase test failed before
registering the missing chains. Logging was removed after verification.

**Confirmed native assets:** all missing human construction labels exist in
FIN files included by retail `data/DCOLONY/ANIM.DAT`:

| Product type | FIN | Exact label | Inclusive native frames | Frames |
|---|---|---|---|---|
| 16, Exo-Ctr | PART4 | EXCOPODBUILD0 | 61–81 | 21 |
| 17, Barracks | PART4 | BRRKPODBUILD0 | 103–123 | 21 |
| 18, Robo-Ftr | ROBO | ROBOPODBUILD0 | 0–41 | 42 |
| 22, Research Bay | PART2 | RSCHPODBUILD0 | 61–83 | 23 |

Each frame's raw delay is zero. These FIN-only sources have no corresponding
SPR cells, so their logical frame numbers equal the native FIN indices. Their
commands reference DROP's two body parts together with the authored exhaust,
lighting and HUBU building cells. The ordinary complete-FIN renderer already
supports these files; no separate delivery object or placement compensation is
needed. Load PART2/PART4/ROBO as source images, register their state chains, and
finish in the corresponding HUBU standing state. Existing map buildings still
initialize in their standing states through `mobjinfo[].spawnstate`.

Asset SHA-256 fingerprints:

- ROBO.FIN: `7a4aa44ebb7b9a4d310b13e63e32d595f298f5f2cbe49f164fef4a47b4c54600`
- PART2.FIN: `65df874d78adfffc41701b43245027700ff7e96e13a222e1ac6557185425dee9`
- PART4.FIN: `726d14cb9347a393b854143b5239f7b5d3652ac69853e360fc73e081821e39d9`

**Executable cross-check:** retail DC.EXE SHA-256 remains
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
Construction startup at `0x44143a–0x44144b` loads the type's animation pointer
at +0x98 and calls `0x423c34` with mode 1, as recorded in the production-channel
audit. This inspection does not establish the complete caller-side type/label
binding or retail delivery scheduling. Matching exact labels and building
body cells support the implemented handoffs; those remain **inferred**.

**Disproven avenue:** a missing numbered DROP file is not the explanation.
DROP2 contains another SCNCPODBUILD0 (94–135), plus TAKE2 (136–177), and is
absent from ANIM.DAT. DROP5.FIN does not exist in these assets. The active
ROBO/PART2/PART4 names, rather than guessed DROP aliases, supply the missing
human construction sequences. The earlier note that unregistered building
products use spawn states describes the bug and is superseded by this fix.

**Preserved engine policy / unknowns:** use the existing construction timing
conversion, accumulating `floor(((raw ? raw : 15) + 3) * 19 / 100)` and rounding
cumulative boundaries to 30 Hz with `(native * 30 + 9) / 19`. This gives 99 tics
for Exo-Ctr/Barracks, 199 for Robo-Ftr, and 109 for Research Bay. No new retail
timing claim is made. Exo-Ctr foundation placement, retail scheduling and
cancellation/refunds remain outside this change. All seven human product
selectors now have construction chains, including the previously supported
science/factory upgrades. The four new chains are authored in `dc_states.txt`;
`dc_info_gen` generated the three new per-FIN includes in a temporary directory,
which were then copied into the repository. Existing state IDs and unrelated
animation tables were retained.

**Verification:** `test_drop_fin_states` compares every frame's complete layer
metadata and rendered pixels to the native FIN commands for all seven human
build sequences, including cumulative timing and final standing-state handoff.
`test_production_requirements` reproduces consecutive Human02 purchases through
the model command path and checks the factory upgrade stays locked during
construction. `test_barracks_production` clicks the real sidebar to construct
Robo-Ftr, both upgrades and Research Bay after Sci-Pod, checks costs and duplicate
purchase rejection, and ticks each module into its finished state. Its factory
and research construction screenshots show the authored dropships over the
native city slots. The full Dark Colony suite, sprite-layout/Reaper timing,
`make`, and headless check/screenshot are the verification commands:

```sh
build/dc_info_conv --label ROBOPODBUILD0 data/DCOLONY/ANIMATE/ROBO.FIN
build/dc_info_conv --label RSCHPODBUILD0 data/DCOLONY/ANIMATE/PART2.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/PART4.FIN
r2 -q -e bin.cache=true -c 'pd 5 @ 0x44143a' -c q data/DCOLONY/DC.EXE
make
SDL_VIDEODRIVER=dummy make test-dark-colony test-layout
SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-construction-smoke.bmp
```

Screenshots: `/private/tmp/dc-factory-construction.bmp` and
`/private/tmp/dc-research-construction.bmp`; the pixel test also writes a
mid-sequence BMP named for each exact construction label.

## Network owners and playable human map fixtures (2026-09-13)

**Confirmed from native SCN text and loaded objects, not newly traced executable
behavior:** `SCENARIO/MPLAYER/J2PLAY01.SCN` names “Pond Thing”, declares two
players, and activates teams 0 and 1. Both have `%Race` 0 and `%Money` 1500,
with Exco city modules and authored infantry. `J4PLAY01.SCN` names “4 Kingdoms”,
declares four players, and activates human teams 0–3 with 1500 each and Exco
city modules. SHA-256:

- `J2PLAY01.SCN`: `db4832373563be5cc612bbe8cdd91a7f738a18c5a8355a791a25d9e7dace5a10`
- `J4PLAY01.SCN`: `884a2e01228164dfc34bfc7d6913eff6278794eaf3eb5ca108eca5a117363705`

**Disproven engine assumption:** campaign allegiance (player, enemy, allied)
is sufficient ownership for multiplayer. `spawn_object` folded all enemy teams
into owner 1 and all allied teams into owner 2, despite preserving the original
team separately. This merges the third and fourth players' units. In network
games, objects now retain the SCN team as owner, including scripted dropships
and reinforcements; production already copies ownership from its producer.
Campaign ownership remains unchanged. The shared engine compares owners and
SCN-derived alliance masks for network combat and resource-base access, rather
than treating every non-player-zero object as the same enemy faction.

**Engine behavior requested for network play:** host/join sessions assign human
players to owners 0–3, preserve scenario starting money/forces, and focus each
camera on its own units. The new session protocol is engine-defined. No claim
is made that these lobby defaults or transport messages reproduce retail
DC.EXE (`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`).
The existing city slot formula traced at `0x4412d4` is unchanged.

**Known limits / unknown retail behavior:** `D2PLAY01.SCN` uses an alien second
team; the current human production UI is not a complete alien production UI,
so it is not the recommended end-to-end multiplayer fixture. The existing
synthesized bonus Exploiter/Slug path remains unchanged, including its
previously documented unknown retail justification. It is not evidence of
fair or symmetric retail lobby starting forces. Native multiplayer race
selection, initial-force options, menus and victory arbitration were not
traced in this task.

Reproduce with `make test-network` or `build/bin/test_network --hosted`, always
with `SDL_VIDEODRIVER=dummy`. Four separate UDP processes load J4PLAY01 without
injected units or money, verify independent bases and enemy relationships,
queue a Barracks purchase from each owner, assert four Barracks and 500 credits
per owner, and compare every simulation checksum. The command-line two-process
J2PLAY01 check reached tic 90 with matching checksum `b9d7b2de`. Temporary gated
spawn diagnostics recorded type, team, owner, native position and HP; they were
removed after verification. An offline J2PLAY01 screenshot also confirmed the
native terrain, starting force and HUD load correctly.

## Human/alien production parity for network players (2026-09-13)

This supersedes the incomplete-alien-production limitation in the previous
section. D2PLAY01 now supplies a playable human host (team/race 0) and alien
joiner (team/race 1), each starting with 1500 credits and an authored base.
The same MAINE sidebar parser, drawing and input handlers serve both races;
`DC_PlayerRace` reads the active SCN team rather than assuming local race 0.

**Confirmed native data:** DEPEND.TXT rows below give costs, GUI IDs, product
classes/types and prerequisites. Building rows encode city slot, upgrade and
race, rather than a direct object type. The existing native city-slot mapping
resolves the object types shown. MAINE supplies the fixed button rectangles
and icon cells. Alien prerequisites differ in some places from human ones;
they must not be made identical merely because the UI layout is shared.

| Row | UI ID | Display name | Cost | Object type | Icon | Prerequisite rows |
|---|---|---|---|---|---|---|
|14|205|Mind-Hive|2000|28|130|none|
|15|41|War. Fold|1000|29|24|14|
|16|42|Breed-Pod|2000|32|114|14|
|17|43|Gene-Sac|2000|30|25|16,15|
|18|97|Pod-Upgrd|2000|33|115|16|
|19|98|Gene-Upgrd|2000|31|39|17,14|
|20|44|Neur-Hive|3000|34|46|18|
|21|46|Brozaar|1500|14|15|14|
|22|47|Xenowort|900|9|17|19|
|23|48|Gray|350|8|13|15|
|24|49|Ortu|600|13|16|14,17,18|
|25|50|Sy-Demon|600|10|18|17,16|
|26|51|Atril|1000|11|14|19,18|
|27|52|Gorrem|1500|12|19|15,20|
|28|71|Slom|450|44|116|15,16|
|84|134|Zisp|900|50|36|18,15,20|

**Confirmed executable race gate:** focused disassembly of `0x4350ac` computes
DEPEND stride 0x34 and checks its enabled byte at base `0x4e1d70`. At
`0x435108` it requires class +0x10 == 1 (unit); `0x43511b` reads native type
+0x14. Instructions `0x43511e..0x435135` compute a 0x118-byte type record at
`0x4ec880`. The comparison at `0x43513a..0x435143` matches type +4 against
`game + 0xb98 + team*0xe30 + 0x20` (race). Only then does it walk up to five
prerequisites from dependency +0x20, calling `0x434f30`. This supports filtering
production by the scenario player's race. Cached decompilation of `0x434f30`,
`0x434920` and `0x451680` was also inspected while investigating availability;
no new queue-routing rule was established from those decompiler guesses.

**Confirmed FIN records:** native construction uses these complete sequences.
SAUC has nine raw SPR cells; SAUC2/SAUC4 are FIN-only containers whose layers
reference other SPR assets. Do not invent SAUC2.SPR or SAUC4.SPR files. Logical
frames are raw-cell count plus FIN index. Existing ALBU standing states provide
the finished module poses; the precise retail build-to-stand dispatch remains
untraced, so these runtime handoffs are **inferred** from the existing city
module mapping and authored sequences.

| Product type | FIN / label | FIN frames | Logical frames | 30 Hz tics |
|---|---|---|---|---|
|28|SAUC / BIOHIVBUILD0|67–150|76–159|333|
|29|SAUC / WARHIVEBUILD0|151–206|160–215|222|
|30|SAUC2 / BRDRHIVBUILD0|78–152|78–152|297|
|31|SAUC2 / BRDRHIV2BUILD0|207–229|207–229|91|
|32|SAUC2 / MINDHIVBUILD0|0–71|0–71|285|
|33|SAUC2 / MNDHIV2BUILD0|167–188|167–188|87|
|34|SAUC4 / RSCHIVBUILD0|0–60|0–60|242|

Six previously absent purchasable actors now use their own native sprite/FIN
sets. The following source ranges were inspected and authored in the state
DSL and per-FIN C includes; all native facing records remain in the loader.

| Native type / FIN | Raw cells | STAND0 | MOVE0 | Attack | Death |
|---|---|---|---|---|---|
|9 / XENO|114|0|16–25|none before deployment|DIE14:120–127|
|10 / SCYT|127|0|8–15|FIREA0:72–74|DIE14:168–176|
|11 / ATRIL|113|0|16–25|FIREA0:103–108|DIE14:156–164|
|12 / PSYC|123|0|16–25|FIRE0:96–102|DIE14:159–169|
|44 / SLOM|50|0|16–17|none|DIE0:82–93|
|50 / ZISP|72|0–3|40–43|none|DIE14:146–154|

New sequence timing follows the already-confirmed FIN delay multiplication at
`0x423544..0x42358f` and default 66 ms clock at `0x41a728`: substitute 15 for
zero raw delay, take `floor((raw+3)*15/100)`, retain its low byte, and count a
zero timer through 256 ticks. Round cumulative millisecond boundaries to
30 Hz with `(elapsed_ms*30+500)/1000`. This preserves every authored frame.
Movement totals for XENO/SCYT/ATRIL/PSYC/SLOM/ZISP are 40/32/48/40/20/16 engine
tics; death totals are 208/218/287/321/103/36. Attack actions on the first attack
state and standard A_Look/A_Chase loops remain **engine behavior**, not a claim
that retail fires at that precise FIN frame. Existing Reaper timing is intact.

GAMESTAT native types 9/10/11/12/44/50 give raw speeds 15/36/15/47/30/47,
HP 800/800/400/800/800/400, and day/night sight 4:7/4:7/4:7/10:10/4:6/3:5.
Their C ActorType entries preserve these values using the existing engine
speed conversion (/32), with Zisp marked flying. SCYT/ATRIL/PSYC weapons use
WEAPSTAT records 21/24/30 for range/damage/rate-of-fire; the existing engine attack
cooldown conversion is retained. This is authored C balance, not a runtime
GAMESTAT table binding. XENO has -1 weapon IDs before deployment; Slom and
Zisp likewise get no invented attack. Their specialist abilities, as with
existing human tower/engineer/healer units, remain incomplete.

**Disproven avenues / verification corrections:** INTRG.GIF was visually
inspected and contains the introductory starfield/planet and Take 2 logo;
it is not an alternate alien gameplay HUD. Both races use INTRFACE.GIF.
The pixel fixture initially failed at SAUC FIN frame 97, logical frame 106:
the expected-image helper omitted the engine's existing requested selector-3
glow, while that native frame contains ALBU cells 4 and 0 with selector 3.
Layer metadata matched. Extending the fixture to include the documented
selector-3 policy and shadow handling resolves the discrepancy; no renderer
change or claim of a newly discovered native blend formula was needed.

**Engine policy / remaining unknowns:** the shared queue model and cost-based
training time are retained. Maker routing mirrors existing human categories:
base for workers, warrior module for infantry, factory/gene module for other
units. Exact retail enqueue/release routing (including Zisp) remains unknown;
prerequisites alone do not establish it. Upgraded factories explicitly remain
eligible makers in both product tables, so both SDL clicks and model commands
continue to train earlier units after replacement. Additional foundation
placement, research, cancellation/refunds, lobby race selection and victory
arbitration are not implemented by this change. The seven product definitions
include each race's starting base; purchase tests construct the six extensions
and train all nine units, rather than claiming extra-base placement works.

The existing `dc_info_gen` automatic FIN path still chooses raw cells and
uniform timing; it must not replace these explicit complete-frame records.
New enum values were appended, and only the corresponding authored `.inc`
and `dc_states.txt` entries were added. Regeneration of unrelated states was
not used as evidence of correctness.

**Fingerprints (SHA-256):** DC.EXE is still
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.

| Native input | SHA-256 |
|---|---|
|GAMESTAT/DEPEND.TXT|9e5e5251d5196677aa96b690413ccf15b601b5e9a00892d393fc260798efc67d|
|GAMESTAT/GAMESTAT.TXT|ed13afe21ffea368a5892b49de40ef063014c0a9376c5d5bb5abf1396cb27629|
|INTRFACE/MAINE|f8dc545cd8d2eae674dd7b1604a1f5d3f5aaf2c14416a31a1a40ac1305beeaad|
|SCENARIO/MPLAYER/D2PLAY01.SCN|991842691ba44ff54f3da8da7b0d7ea9dc4f76ab6a8977c35f69a23eee7bafec|
|ANIMATE/SAUC.FIN|e3378e2f627df2550e899844e8e13e4b65c5e3c10db1d792f1479096a6d58dd7|
|ANIMATE/SAUC2.FIN|33fea87c7688d98a5832e8ad01c6cf4a41ae9511e039ab94ef0eef4e7b5160ef|
|ANIMATE/SAUC4.FIN|14ff0c939946a214d9622cfa942a01cbf1b733414ba6d7ce3db4039d8ddea6c7|
|ANIMATE/XENO.FIN|2c4c436d26db6a49d7b46ce12bcf55a46adcf7e6239a6c31dd772bbf0d6a6f84|
|ANIMATE/SCYT.FIN|a07924ca5d72d666ccf9266df0593cb77811f6ac3679a7a19e8a5b804dbd6f55|
|ANIMATE/ATRIL.FIN|84bc2c0a62db56cd2eed1316148d3f08a4d6d8d69a280ffaf46d7b55779e7455|
|ANIMATE/PSYC.FIN|24735b9d142797d337feada4dc4cc8e92ea51d3dba5ce6b575161bcf9d77db02|
|ANIMATE/SLOM.FIN|54b62a8a750695fcfb2076095ea7bd46c466da6b467bb2ee7fef74fcdce40984|
|ANIMATE/ZISP.FIN|de5990b2cc372c92831103f5bef7621b6c7282f507056c812dedb1971a67796c|
|GAMESTAT/WEAPSTAT.TXT|391e5603108b73cff4a5d2135ae751a0c8aebb934e6f3d6e5e09c5e807e520d0|

Reproduce native inspection and checks:

```sh
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x4350ac' -c 'pdf @ 0x4350ac' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --label BIOHIVBUILD0 data/DCOLONY/ANIMATE/SAUC.FIN
build/dc_info_conv --frame 97 data/DCOLONY/ANIMATE/SAUC.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/SAUC2.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/ZISP.FIN
SDL_VIDEODRIVER=dummy make test-dark-colony test-layout
SDL_VIDEODRIVER=dummy build/bin/test_network --hosted
```

`test_alien_production` validates all 32 human/alien product records against
native DEPEND and MAINE, clicks the real sidebar to buy both sets of modules,
checks duplicate charging and replacement upgrades, and trains all 18 unit
types. It writes `/private/tmp/dc-{human,alien}-production.bmp`.
`test_drop_fin_states` verifies all seven new construction chains against
native FIN layer metadata, independently drawn pixels and cumulative timing.
The hosted mixed-faction test loads D2PLAY01 in two UDP processes, purchases
Barracks/War. Fold from their native starting funds, verifies separate owners
and then trains a Trooper/Gray through the model command API once construction
finishes. Both players have 150 credits left, and every checksum matches
through tic 550. Two actual CLI processes also reach tic 300 on D2PLAY01 with
matching checksum `2591d80d`. Both faction sidebar screenshots were inspected:
each displays all nine native unit icons in the shared MAINE slots. A middle
BIOHIVBUILD0 frame shows the native saucer and forming module layers.

## D2PLAY01 starting units, blocked spawns and Osprey idle (2026-09-13)

**Confirmed native inputs:** D2PLAY01.SCN explicitly places human native type 4
(`SARG`, engine `MT_CYBORG`) at `(68,76)`, alongside types 0,0,2,3,5 at
`(60,76)` through `(70,76)` in two-cell steps. Sarge is not a synthesized
commander or a building. Type 5 is `SCGM`, Osprey. The alien side has type 0
at `(32,6)` (race-remapped to GRAY) and type 69 at `(30,11)`. The human type-69
commander is at `(61,71)`. City anchors are the second TEAM coordinate pairs,
`(67,74)` and `(25,5)`. The existing native slot formula places base objects at
`(65,74.46875)` and `(23,5.46875)`; FIN rendering still uses their city origins.

Neither an Exploiter nor a Brozaar/Slug occurs in this SCN. The old engine-only
MPLAYER path appended workers at `(72.5,76.5)` and `(27.5,5.5)`, deriving the
human location from the rightmost player object and the alien location from
`city_anchor+(2,0)`. **User-requested correction:** remove both bonus workers
on multiplayer maps and retain authored forces. This supersedes the earlier
preservation of this unverified bonus policy. D2PLAY01 now loads 21 mobjs rather
than 23, including eight vents. No retail lobby starting-force policy is claimed.

**Confirmed diagnostic reproduction:** Sarge had owner 0, `MF_SELECTABLE`,
`MF_MOBILE`, and HP; single-click body picking and SDL rectangle selection
worked. The user's later clarification confirmed selection and narrowed the
failure to movement. Its SCN position converts to `(68.5,76.5)` in native 8.8
coordinates, exactly as `0x419d44` initializes cell centers. That cell, the
Thunderbolt cell `(66,76)`, and the synthesized alien worker cell `(27,5)` all
have MAP flags `0x0280`, including obstacle bit 9. Their PTH region bytes are
also zero. Flipping coordinates, changing ownership, or moving the base is
not supported by these inputs.

**Confirmed path data and executable:** `0x43f07c` opens `.pth` at
`0x43f0e9..0x43f0f5`, reads a 0x10000-byte region-connection table at
`0x43f0fa..0x43f10c`, then reads one byte per cell into path-record `+0x0c`
(`0x43f18c..0x43f20e`, record stride 0x18). This cell plane is already bottom-up.
D2PLAY01.PTH is 73600 bytes: 65536 plus 96*84. At `(68,76)` the direct byte is
zero; reversing it gives 85, which is not the native path-row mapping. The
neighbor search `0x411ec4` checks destination occupancy and nonzero destination
region, not an unconditional current-cell obstacle rejection. `0x43f730` also
expands neighboring path records and applies occupancy separately. Ground and
air occupancy are distinct (`map+0x804`, `map+0xc04`).

**Engine implementation / fidelity limit:** the shared flow-field path now
allows a blocked starting cell to lead into an adjacent reachable free cell,
provided the segment does not encounter another obstruction. `P_TryMove`
commits the fixed-point position/momentum and permits only existing terrain
overlaps to stay equal or shrink during escape. `P_CheckPosition` remains a
strict placement predicate. This fixes Sarge's reported movement without
changing authored coordinates, terrain, radius, or flow-field ownership. It
is an engine implementation of escaping an invalid starting overlap, not a
literal port of the complete native region/path search. Completely enclosed
spawns still cannot cross new blocked cells; the authored Thunderbolt remains
an example requiring further retail investigation. The earlier diagnostic
also reproduced the stuck synthetic worker; removing that unlisted object
supersedes attempts to relocate it. Doom's `p_map.c` separates `P_CheckPosition`
and `P_TryMove`; its `p_inter.c` clears floating/flight flags on death. Flight
is now likewise cleared on death, as verified by the existing lifecycle test.

**Confirmed Osprey animation:** SCGM.SPR has 30 raw cells. SCGM.FIN STAND0 is
frames 32..35, logical frames 62..65. All eight even facings have four standing
frames. For native direction 0, body cell 15 has FIN Y offsets `23,24,23,22`;
the GLIT layers also change. This is authored bobbing, not a sine-wave offset
or an altitude guess. MOVE0 is frames 0..3, logical frames 30..33. Its raw
delays are `0,13,0,13`; STAND0 delays are all zero. Both decode to two retail
timer ticks per frame. The documented delay conversion and 66 ms clock give
four engine tics per frame, 16 per cycle. The runtime previously held STAND's
first frame forever and used three tics for each MOVE frame. Both loops now
use the complete native ranges and timing; existing Reaper timing is unchanged.

**Confirmed Ortu animation:** ORTU.SPR has 86 raw cells. ORTU.FIN STAND0 is
frames 154..160, logical frames 240..246, and MOVE0 is frames 0..6, logical
frames 86..92. Every even STAND direction and every odd SHUF direction is
authored, while all sixteen MOVE directions are animated; the native frame
records report two retail ticks each. Ortu now uses all seven STAND and MOVE
frames at four engine tics per frame, preserving the native hover bob and the
existing sixteen-direction travel definitions instead of freezing STAND0 or
shortening the movement cycle.

**Confirmed flight flag:** GAMESTAT numeric column 12 (zero-based after the
sprite token) is 1 for SCGM/type 5 and ORTU/type 13. The loader at
`0x438832..0x438835` writes this byte into type `+0x60`; spawning at
`0x41a11f..0x41a128` checks it and writes 600 to object word `+0x02`. Ground
and air occupancy then diverge at `0x41a188..0x41a1e0`. The existing
`GAMESTAT_UNIT_FLY` enum naming column 10 is misleading: that column is not
this flag (see the earlier sight findings). The C actor and mobj tables now
mark both aircraft with `MF_FLY`. Group commands dispatch aircraft before
creating a ground flow field, so an all-air group can fly to blocked terrain
and a mixed group keeps the aircraft's requested destination. Ground-unit
separation already excludes flying mobjs. **Unknown:** the complete retail
use/projection of object `+0x02 = 600` was not established here; no compensating
height was invented. The visible hover uses the FIN placement directly.

**Confirmed high Sarge marker, not building metadata:** STAND0 starts at FIN
465, logical 663, with SARG cell 0. The native selection-bounds computation
`0x4238c8` visits every command in every frame, and `0x4239f0` unions standing
directions; `0x4389af..0x4389f8` first tries attachment slot 6, then falls back
to this union. SARG's unlabelled attachment falls back. STAND includes GLIT and
SSSS electrical layers, even though the current Sarge state holds the first
body frame. Diagnostics found successive tops -48 (body), -90 (SSSS cell 7 in
STAND0 frame 475), -94 (STAND4 frame 527), and -95 (STAND6 frame 537). The
selection arrow is consequently high. Its offset remains native; neither
body-only bounds nor a guessed downward correction was introduced. Sarge's
full idle-effect dispatch remains outside this Osprey animation correction.

All temporary `OPEN_RTS_DEBUG_MP` spawn, movement, picking and marker logs were
removed after reproduction. Regression `test_multiplayer_units` loads the
actual map, checks authored counts and base positions, rectangle-selects Sarge,
queues/builds/applies a network ticcmd, verifies arrival and rejection of
re-entry into blocked terrain, checks all four Osprey idle poses and bob offsets,
and verifies mixed and all-air orders over blocked terrain.

SHA-256 fingerprints:

| Input | SHA-256 |
|---|---|
|DC.EXE|008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a|
|D2PLAY01.MAP|36f5a52bcd65480d33dab8f479d0a6a2e820b4beb4d7c9ccf5124bc79e73799a|
|D2PLAY01.SCN|991842691ba44ff54f3da8da7b0d7ea9dc4f76ab6a8977c35f69a23eee7bafec|
|D2PLAY01.PTH|965cac1ed2eecd947f15d1f95d0b7267ce85af6ea5f4c046aedeb5712d574d61|
|ANIMATE/SCGM.FIN|5504da63bf95910593f909a259624a77e3c1d839cc68d751ef76d638769b8638|
|ANIMATE/SARG.FIN|3c29f398dfdb315cf4399b2037f43a499a26e9156ef1bc6d8f20e7236c8803db|
|SPRITES/SSSS.SPR|339750af854e60c6c6cfa4a5157c1588920725c06f0ac8d0d8f553a3f50515ad|

Reproduce:

```sh
build/dc_info_conv --label SCGMSTAND0 data/DCOLONY/ANIMATE/SCGM.FIN
build/dc_info_conv --label SCGMMOVE0 data/DCOLONY/ANIMATE/SCGM.FIN
build/dc_info_conv --label SARGSTAND0 data/DCOLONY/ANIMATE/SARG.FIN
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x43f07c' -c 'pdf @ 0x43f07c' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x411ec4' -c 'pdf @ 0x411ec4' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'pd 45 @ 0x41a11c' -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_multiplayer_units
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_multiplayer_units
```

Verification: all 39 Dark Colony and 22 other-game test executables passed,
as did the two model-command regressions and sprite-layout check. The full
UDP suite passed its eleven modes, including D2PLAY01 human/alien production
for 550 synchronized tics, mismatch/desync detection, peer quit and packet
loss/duplication/reordering. The final hosted-suite rerun also covers D2PLAY01.
`make` succeeds; D2PLAY01 headless check and screenshot load 21 objects.
The four-pose Osprey strip `/private/tmp/dc-osprey-idle.bmp` is emitted by the
focused test and was visually inspected, along with
`/private/tmp/dc-multiplayer-fixed.bmp`. No image assets were changed.

## Brozaar harvest deploy state (2026-09-13)

**Confirmed runtime cause:** the alien Brozaar uses engine type `MT_SLUG` and
already carried `MF_MOBILE | MF_HARVESTER`, but its actor table did not provide
a harvest state. Exploiter uses `S_EXPL_DEPLOY1`; the shared harvest thinker
enters `HARVEST_PHASE_MINING` and the vent attachment thinker keys off that
phase and vent target. Without a Brozaar state, it could not follow the same
deploy/mining presentation path.

**Correction:** `MT_SLUG` now uses `S_SLUG_DEPLOY1`, with zero capacity matching
the existing Exploiter resource model. The focused vent regression issues a
real harvest order for both `MT_EXPLOITER` and `MT_SLUG`, verifies their
respective deploy states on mining entry, waits for `S_VENT_ATTACHED`, and
checks that the vent resumes after each harvester is removed. No asset or
balance data changed.

## Main-menu screens and campaign start (2026-09-14)

**Confirmed executable:** retail `data/DCOLONY/DC.EXE`, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
566272-byte PE32 i386 at image base 0x400000. Analysis used the existing r2
function/decompiler discovery plus fresh `pdf`/`pdg` on the addresses below.
Decompiler register arguments were checked against instructions, particularly
for filename selection, control IDs, picture windows, and animation modes.
No external screenshots or downloaded assets were used.

### Screens and native asset paths

- `0x404a84` is the main-screen routine. `0x404b45` passes the string at
  `0x46d454`, `intrface/intro.dat`, to `0x4240a0`; `0x404b54` passes
  `0x46d468`, `intrface/intro`, to screen loader `0x420f88`.
- `INTRFACE/INTROE` is the shipped English script: 640x480, background
  `intrface/intro`, pictures `intrface/knobe`, font `intrface/mfonto5`, character
  offset 31. `INTRO.GIF` is a 640x480 GIF87a planet/starfield background with
  an SSI footer. It does **not** contain the full logo or menu labels.
- `INTRO.DAT` lists `knobe.fin` and `dcss.fin`. Animation-list loader `0x4240a0`
  calls `0x4230ac` at `0x424169`; that loader formats `animate/%s` at
  `0x4230c3` and resolves dependency stems through `0x422dec` at `0x423152`.
  The dependency loader formats **`sprites/%s`** at `0x422e16`.
  Consequently menu FIN dependencies come from `SPRITES`, despite being UI.
  Keep those screen-owned images outside the gameplay sprite registry.
- **Disproven:** loading all menu animation images from `INTRFACE` because the
  backgrounds/fonts live there. Some same-named files exist in both directories,
  but `INTRFACE/CHOA.SPR` is absent whereas `SPRITES/CHOA.SPR` is present.
  Do not invent a fallback or alias: use the executable's `SPRITES` path.
- `BINTROE` is an alternate script selecting `INTRG.GIF`, with a Take-Two footer
  and DCUK/DCUT logo gadgets. `DINTROE` uses INTRO.GIF but exposes Play Demo,
  Ordering Information and Quit. **Unknown:** variant-selection logic; neither
  script is selected by the confirmed retail main-screen call above.
- `NEWGAMEE` selects CHOO.GIF. `STORYE` selects STORY.GIF. `SHUMANE` selects
  SHUMAN.GIF. Their DAT lists are CHOO.DAT, LOADG.DAT, and SHUMAN.DAT. These are
  front-end screens, separate from the gameplay INTRFACE.GIF/MAINE HUD.

Main INTROE controls, using native IDs and rectangles:

| ID | Label | x,y,w,h |
|---|---|---|
| 0 | NEW CAMPAIGN | 138,314,179,25 |
| 1 | TRAINING | 138,340,179,25 |
| 2 | LOAD GAME | 138,366,179,25 |
| 3 | MULTI PLAYER WAR | 318,314,179,25 |
| 4 | SINGLE PLAYER WAR | 318,340,179,25 |
| 5 | ENCYCLOPEDIA | 318,366,179,25 |
| 12 | QUIT | 318,392,179,25 |
| 16 | PLAY INTRO | 138,392,179,25 |

Gadget 14 is DCSS at (130,0), extent 378x123. KNOBE's LARGEBUTTON label is
FIN frames 0..11; its first command uses cell 28 at offset (0,26). That SPR
cell is 180x26, while the native control hit rectangle is 179x25. Preserve both
values; do not shrink the image to the hit rectangle. DCSS has frames 0..28,
with matching source cell numbers and offsets (0,123). The final cell is the
complete logo. A C atlas extraction confirmed that frame zero only shows the
edge of the entering logo, not the completed title. DCSS/CHOA inspected commands
have remap=0, intensity=16, layer=0, flags=0.

### Campaign dispatch

Main routine `0x404c20..0x404c37` accepts IDs 0..5, 12 and 16. At `0x404c95`
ID 0 sets the setup object's +0x14a0 to 0 and calls `0x401bc4`; ID 1 sets it
to 3 and calls the same wrapper. Other branches route to saved games
(`0x4038bc`), multiplayer (`0x405770`), skirmish (`0x405634`), encyclopedia
(`0x4025a0`), intro (`0x401028`) or shutdown (ID 12).

`0x401bc4` loops through setup routine `0x401db8`. The setup loads CHOO.DAT at
`0x401e01` and NEWGAME at `0x401e15`. Native controls:

- 0/1 select Human/Gray and store 0/1 at setup +0x1494. The name is at +0x862;
  NEWGAMEE input 5 allows 17 characters at (205,308).
- 2 is Start Training; 3 is Start Campaign. They share (399,349,179,26), and
  `0x401e24..0x401e5c` makes only the appropriate control visible.
- 4 is Back at (521,431,90,26).
- The script's HREZIN/HREZOUT/HLOOP and AREZIN/AREZOUT/ALOOP are separate native
  gadgets. Startup selects Human; the executable explicitly starts gadget 21
  at `0x401f07..0x401f26`. `0x401cb8` and `0x401d38` handle race transitions.
- Native decorative setup loops are started for IDs 13..16 and 29..35.

Start Campaign calls `0x402380` at `0x402359`. This loads STORY, chooses
HSTORY.TXT or ASTORY.TXT from race +0x1494, and exposes Back (4) and Next (5).
The text viewport supplied to `0x425c4c` is (10,13,579,420), at
`0x4023f8..0x40240f`. Story text contains `~digit` inline colour commands.
Next calls `0x403680`; training calls that wrapper directly. Its briefing
routine is `0x402f1c`.

`0x402f2f..0x402f6f` selects GAMESTAT/HSCENE.TXT or GSCENE.TXT for campaign,
and HTSCENE.TXT or GTSCENE.TXT for training, and calls `0x42710c`.
The shipped lists begin with eight faction-name lines and a mission count;
the first record then contains scenario filename, mission title, region,
map prefix, two AVI paths, three coordinates, a planet selector, and successor
mission information. This implementation consumes the first record's title,
region and map prefix for a fresh campaign; it does not author duplicate paths.

| List | First map prefix | Title | Region |
|---|---|---|---|
| HSCENE | scenario/human/human01 | RED LANDING | CHRYSE BASIN |
| GSCENE | scenario/alien/alien01 | FIRST STRIKE | CYDONIA REGION |
| HTSCENE | scenario/test/htrain1 | TRAINING 1 | AREA 51 |

The driver needs MAP, so the menu appends `.MAP` to the native prefix and
requests loading only after To Battle. `0x40360e..0x40364a` dispatches native
briefing control 2 into level startup. SHUMANE control 0 is Back, 1 is
**Encyclopedia**, and 2 is To Battle; control 10 is an alternate Menu control.
The briefing text viewport is (310,212,294,225), from `0x403028..0x40303f`.

**Disproven:** the briefing text is MISSION/H1.TXT or G1.TXT. Those stems at
`0x402fb1`/`0x402fc1` select spoken mission audio (the directory contains WAVs).
At `0x402ff2` the routine instead takes the setup object's scenario-prefix
field at +0x882, then appends `.txt` at `0x403002..0x40300d`. The shipped text
files are SCENARIO/HUMAN/HUMAN01.TXT and SCENARIO/ALIEN/ALIEN01.TXT.

### Menu animation is not world animation

`0x421e94` checks the wall-clock delta against 16 at `0x421ebd`, updates when
it is greater, and visits up to 300 controls. Each native control is 0x34 bytes,
starting at screen +0x88; gadget type is 10. The FIN delay conversion is the
already-confirmed `((raw ? raw : 15) + 3) * 15 / 100` in `0x4230ac`.
`0x422c48` selects a gadget animation/mode through `0x423c34`.

**Confirmed correction:** gadgets advance through `0x422828`, not the world
animation ticker `0x423dd0`. At `0x422897..0x4228b0`, a completed forward mode-1
one-shot sets mode 2 (stopped) and **keeps the final frame**. The world ticker's
`0x423e23..0x423e2f` instead resets the frame to zero on completion. Applying
that rule to a menu makes the completed title disappear. Mode 0 loops;
mode 2 stops. Gadget ticking also has a reverse-direction input. The current
menu implements forward animation and holds the terminal pose. A test compares
all opaque pixels of the settled logo against native DCSS SPR cell 28 at
INTROE's authored (130,0) position.

### Implementation scope, inferences, and remaining unknowns

The menu reads native screen dimensions, backgrounds, fonts, labels, rectangles,
FIN names/ranges and DAT dependency lists. Main menu, campaign/training setup,
overview, briefing, Back and To Battle work independently of any loaded level.
The first selected map is handed to the existing level loader. Other main-menu
branches remain explicit unimplemented actions rather than unrelated shortcuts.
Doom supplies M_* lifecycle and input/draw ordering, not DC's appearance.

`DC_LoadSpriteImage` reuses the checked SPR decoder to load only dependency
images; it does not load a second FIN or build gameplay frame/rotation tables.
The screen retains one copy of each DAT-listed FIN and one cached source image
per dependency. All commands in the thirteen inspected screen FINs use
remap=0, intensity=16 and layer=0; KNOBE additionally uses horizontal-flip
flag 1, which the menu preserves. This does not establish drawing rules for
other FIN modes or future screens.

The following are deliberately **not** claimed as full retail reproduction:

- Keyboard navigation, Escape pause/resume, direct `-map=` startup, resizing,
  and the requirement to enter a nonempty leader name are engine UI policies.
  Network startup and automated checks bypass the menu. Name length comes
  from NEWGAMEE; non-ASCII entry is excluded because the font loader is ASCII.
- Race selection currently uses authored HLOOP/ALOOP poses, without the full
  native REZIN/REZOUT transition handoff. Decorative menus use their native FIN
  layers but do not yet reproduce all control shading, reverse hover animation,
  push/release timing, sound, clipping/background-erase modes, or palette rules.
- `banim` entrances are ported (see "Button entrance sequencer" below),
  with their sounds (134 on screen open, 186 per gadget); see "Sound".
- Story/briefing prose is wrapped and scrollable; inline `~digit` commands are
  recognized and removed, but their per-span colour changes are not rendered.
- Briefing picture windows are separate from SHUMANE gadgets: `0x403052`
  selects GLOBEG/GLOBES versus EARTHG/EARTHS using setup +0x1488. Calls at
  `0x40307b`, `0x4030b1`, `0x4030d9` create them through `0x426168` at native
  (34,26); GLOBES cell 0 is 250x250. That helper retains a 0x60-byte picture
  record and the source's native size. Their rotation/coordinate selection and
  visibility/transition playback have not been ported; the briefing's globe
  pane remains empty. Rank/medal progression is also not implemented.
- Campaign progression, persistence/saved games, AVI/audio playback, multiplayer
  lobby, skirmish configuration and encyclopedia navigation are separate work.
  The start request and basic setup fields are not a savegame format.

No compensating logo offset or guessed asset alias was added. Temporary
`OPEN_RTS_DEBUG_MENU` logging confirmed the DCSS command (cell 0, offset 0,123,
rect 130,0,378,123, resulting destination 130,0,378,123) and native button
image/control extents; it was removed after diagnosing the wrong ticker.

### Fingerprints and reproduction

| Asset | SHA-256 |
|---|---|
| INTRFACE/INTROE | 1dcfd89f40c10e39253a6d763317a1a67586aab3e09b38f7c305b7dbb9e5006a |
| INTRFACE/INTRO.GIF | 89fb1e3cf6149831c4394285ad1eb6ec8890bdabe8aa2b8d15ad79162787784b |
| INTRFACE/NEWGAMEE | 15a24d2b7113b0d2bd4a8da8f532f57dda168c29a357624975631978395780b2 |
| INTRFACE/CHOO.GIF | 5cbc0043a694f899a2613ecf40cfdac6766a1e403b7e04f71052166d1961bc76 |
| ANIMATE/DCSS.FIN | 0757533a94df917e5b9fb7eb7dc07b7433c9699f17ed6c5ff9ce29f9462f9731 |
| SPRITES/DCSS.SPR | f6f59e3d1cc79ae214c57dae434dac956179591e5a5e862195277c818f6a8573 |
| GAMESTAT/HSCENE.TXT | 56740dba1f63d7e1523f8c7126eb8c268c698fa7c8a882c70dcbd391e0e68b0b |
| GAMESTAT/GSCENE.TXT | 6924a69e14be0148cbee2e88f8a3c3b9c6af3fad0c751928a0068134babd87fc |

```sh
r2 -q -e scr.color=0 -e bin.cache=true -A \
  -c 'pdf @ 0x404a84' -c 'pdf @ 0x401db8' -c 'pdf @ 0x402380' \
  -c 'pdf @ 0x402f1c' -c 'pdf @ 0x4240a0' -c 'pdf @ 0x422dec' \
  -c 'pdf @ 0x421e94' -c 'pdf @ 0x422828' -c 'pdf @ 0x423dd0' \
  -c 'pdf @ 0x426168' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --label DCSS data/DCOLONY/ANIMATE/DCSS.FIN
build/dc_info_conv --label LARGEBUTTON data/DCOLONY/ANIMATE/KNOBE.FIN
make build/bin/tests/dark-colony/test_menu
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_menu
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-menu.bmp
env SDL_VIDEODRIVER=dummy build/bin/dark-colony -map=SCENARIO/HUMAN/HUMAN01.MAP --check
env SDL_VIDEODRIVER=dummy build/bin/dark-colony -map=SCENARIO/ALIEN/ALIEN01.MAP --check
```

The focused test writes native-menu/setup/overview/briefing BMPs under
`/private/tmp/dc-menu-*.bmp`, checks both campaign map requests without loading
mission state, and covers menu input capture, Escape, drag cancellation and
quit, plus Gray training startup. It verifies the settled logo pixel-for-pixel against its native final
cell. This is an asset-based check, not a claim of whole-screen retail parity.

## Single Player War and native menu blitting (2026-09-27)

### Evidence and scope

**Confirmed executable:** the same 566,272-byte PE32/i386 `DC.EXE`, image base
`0x400000`, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The existing Watcom register-calling-convention fingerprint applies; an exact
compiler release has not been established. Broad discovery used the existing
r2ghidra function/C dumps; the addresses below were checked with fresh focused
`pdf`/`pdg` output, kept under ignored `reverse/dc-exe-r2ghidra/`.

The user supplied `Screen Recording 2026-09-27 at 13.27.04.mov` (30.687 seconds,
SHA-256 `6ed67deddd0af7a6d69e44b66bd2049a9011badf1552ce61f30fb92a74ce2152`).
Sampled frames show the Single Player War setup, then a battle. The later lobby
has local Human, seven Gray AI+ players, Circle of Friends, 500% quantity and
flow, and COL. This establishes the requested visual reference, not an unknown
executable instruction. A temporary C/AVFoundation decoder extracted JPEGs;
no image assets or video decoder were added to the repository.

### Lobby records, controls and map catalog

**Confirmed:** `0x405634` enters single-player war through the local transport
setup `0x40b624` (setup `+0x14a0 = 1`), then `0x401210`. The lobby routine
`0x40fb20` loads `TCPWAIT.DAT` at `0x40fec8` and the localized `MULTI` script
(`MULTIE` here) at `0x40fed2`.

The eight records at `0x485018` have stride `0x48`: race `+0x1c`, type `+0x20`,
color `+0x24`, team `+0x28`. Type values are AI=0, AI+=1, Human=2, None=3;
`0x410a3d` skips Human when cycling an AI slot. `0x410091` formats `Player%d`.
The native controls have these roles:

| IDs | Role |
|---|---|
| 0–7 | Player names (16 character columns) |
| 8–15 | Race gadgets |
| 16–23 | Ready checks |
| 26–30 | Selected map title, list, arrows, scrollbar |
| 32–47 | Color direction buttons |
| 72–87 | Type/race text |
| 88–95 | Player type gadgets |
| 96–103 | Color wheel gadgets |
| 105–108, 110–113 | Storage/artifact levels |
| 115–119 | Erupting/renewable choices |
| 121–131 | Quantity, flow, rank and their arrows |
| 132–135 | Menu/Ready buttons and animations |
| 142–165 | Team gadgets and direction buttons |

The defaults at `0x473db4` begin `{0,0,1,0,4,4,0}`: storage off, artifacts off,
erupting on, renewable off, flow/quantity 100%, first commander rank. They are
copied to setup `+0xa670..+0xa688`. Both multipliers clamp to 1..20 in 25% steps;
the launch globals `0x48f690/0x48f694` shift these steps left six bits for 8.8
scaling. Human rank messages 30..33 are LEUT., CAPT., MAJ., COL.; Gray messages
40..43 are XIMAL., IDRAC., SITRUC., REGLIA.

`0x4103fe..0x41050c` allocates each AI the first unused color `(slot+j)%8`,
reserving Human colors. Color/team directions add 1 or 7 modulo eight. Wheel
poses use two frames per value. The native wheel transition threshold is
`0x41` milliseconds; this implementation displays the settled native poses,
without claiming the transitional wheel timing has been reproduced.

`0x40f840` reads the SCN terrain name, third-line title and second integer of
its header for capacity. `0x40f744` filters capacity against occupied slots;
`0x43cf08` sorts the labels. Format string `0x46e14c` is
`%-43s (%d Player %s)`, with `Desert Map `, `Jungle Map ` or `Underground`.
The implementation enumerates the native SCN/MAP pairs, preserves the titles,
filters/sorts them and loads the selected MAP. Mouse selection, arrows, wheel,
keyboard selection and scrollbar position use the same visible catalog.

### Fonts, palettes and control composition

**Confirmed corrections to the September 14 menu implementation:** menu
rendering must not use gameplay FIN placement. At `0x4223c0`, particularly
`0x4224d7..0x4224ef`, a gadget passes the control origin, dependency SPR and cell
to its UI blitter (`+0x58`, `0x44b6c8`). `0x44b5e4` adds only the SPR cell's
stored X/Y displacement (`0x44b65d`, `0x44b665`). World FIN offsets, world
bottom-origin subtraction and flip flags do not position this UI draw.
`0x44b6c8` uses identity remap 8 and intensity 16. The former world formula
happened to align DCSS but put RACEFACE about 12 pixels too low: its 33×14 cell
and FIN offset `(1,26)` were being interpreted as a world object.

**Disproven:** this was not a different KNOBE asset or a compensating offset.
`INTRFACE/KNOBE.SPR` and `SPRITES/KNOBE.SPR` are byte-identical (SHA-256
`915d4c2edef29069144b664186159dacd5a9c25dac185d2df37d6932a1074240`).
MEDBUTTON FIN frames 33..40 use cells `{33,127,34,35,128,2,129,78}`, raw ticks 2;
the terminal cell 78's FIN offset `(15,10)` is likewise irrelevant to UI origin.
The previous menu findings about retaining FIN flip/world placement are
superseded by this direct call-chain evidence.

`0x420c8c` derives font extent from maximum raw SPR cell width/height.
`0x424350` uses fixed advance `max_width+1`, including spaces; labels use
`(strlen-1)*(max_width+1)` when centered, add max_width when left aligned, and
center vertically by max_height. SPR displacement is retained. MFONTO5 has
maximum extent 7×14 and stride 8. Its empty space cell is not a two-pixel
advance; the prior bounds-derived widths collapsed the map-description columns.
The list draw `0x427790` advances by max_height (14) at `0x427964`, not the
ordinary text line height (15). `0x4278c6` gives a selected row intensity zero;
ordinary rows retain intensity 16. `MULTIE` supplies the cyan selection fill.

The global menu palette comes from the background GIF, not the dependency SPR
palette. The full native background RMP contains the mapping at
`(intensity*8+remap)*256` (`0x44b2f0`, `0x44b45c`). Control initialization at
`0x4203e7` uses remap 7, intensity 16. Remap 5 has special neutral lookup data
at `0x477004` (`2f 3d 41 42 43 fe`, for source 138..143); `0x44a7b0` also builds
other shade mappings. A simple team-color shift is insufficient. The loader
now retains the GIF palette and uses all 256 native RMP rows, rather than
reconstructing this table. Source index zero is transparent **before** the
lookup: mapping an opaque glyph index to palette zero must draw opaque black.
The shared indexed renderer therefore preserves source alpha across translations.

`0x424638` interprets a negative normal image such as `-11` as brightness 11
for the other, positive image, not as a missing image or background restoration.
The script's pushed/highlight additions are 8/4. This restores dim arrows and
option frames without synthesizing graphics. `0x427ea0` draws a scroll track
and thumb from list start/end fractions; default color 1 corresponds to the
red track seen in the recording.

### Button entrance sequencer

**Confirmed:** `create_banim` (`0x4250bc`, button.c line 488..536) is control
type 12. It reads the gadget count, the button count, then both id lists into
one array, and keeps a pointer to the button half. `0x42530c` runs every type
12 control of a screen through `0x425214`, called by each screen constructor
right after the screen is shown and its open sound played, and **before** the
screen's own gadget animations start (main menu: `0x404b87` banim, then
`0x404b9c` DCSS mode 1; setup `0x401ed2` then `0x401f26..0x401f70`; briefing
`0x403334` then `0x403340..0x403386`).

`0x425214` is a modal loop that calls the menu ticker `0x421e94` until every
listed gadget has finished:

- `0x425257..0x425294`: while a later gadget remains, if the most recently
  started gadget's frame index (`0x422b48`, animation byte +4) equals 2, the
  next gadget is set to one-off mode 1 through `0x422c48` and sound 186 plays.
  Entrances therefore overlap rather than run strictly back to back. The first
  gadget is authored `anim_oneoff` in the scripts, so it starts on its own.
- `0x4252a5..0x4252be`: when the oldest unfinished gadget's mode (`0x422bc8`,
  byte +6) is 2 (stopped), it is hidden (`0x421f6c` with 0) and the next
  visible push button in the button list is redrawn (`0x41facc`), skipping
  buttons whose visible byte is zero (NEWGAMEE's alternate Start button).

KNOBE `LARGEBUTTON` (frames 0..11) alternates cells 28/122/29/123/30/124/31/125,
holds the plain plate cell 0 for 46 ticks, shows cell 126, and ends on the 1x1
cell 78, so the hidden gadget reveals the finished button beneath it. All
plate cells are 180x26 and cover the 179x25 push button and its label, which
is why the port draws a push button's label together with its image in id
order. `0x424638` draws a hovered button with `bright_highlight` added to its
intensity and never touches gadgets, so hovering does not replay the entrance.

open-rts runs the same state machine from `M_Ticker` instead of a modal loop,
so input stays live during the entrance, and defers each screen's decorative
`animate()` starts until the sequence completes (or immediately when the screen
has no banim). `test_menu` checks that the first button settles while the
last one is still animating and that the DCSS logo starts only afterwards.

### Match startup and option boundaries

**Confirmed:** `0x401507..0x401595` compacts occupied lobby slots, pads with -1,
then shuffles the map's available starts: for each `i`, swap with
`i + Random() % (capacity-i)`. The 256-dword table at `0x473df8` is the same
one already used by damage logic. `0x411284` stores the seed modulo 256;
`0x411294` increments/wraps the byte index before reading the table. The
launch seed is carried in `0x48f69c`; the original source of its time value is
still untraced. open-rts uses the low SDL tick byte. `0x41a61c` resets the
simulation RNG to this seed before SCN loading. The table now has one owner
in `m_random.c` and both menu/startup and simulation use it.

Retail reorders lobby records and the console-player index to SCN start slots.
open-rts keeps local player zero and remaps the authored start records and
object owners instead. This preserves starts, colors and ownership for the
engine's input model; it is an explicit engine integration difference. Script
operands that refer directly to a retail player index need auditing before
claiming full mission-script parity. A player in lobby slot seven must survive
on a two-player map. Invalid capacity/occupied-count combinations fail loading.

The `0x401210` launch routine sets native player AI type 0 for Human, 3 for AI/AI+, 4 for None,
color at player `+0x100`, rank at `+0x19bc`, and alliances from equal lobby
teams. AI+ receives multiplier `0x200` versus ordinary AI's `0x100`. The current
engine keeps distinct owners for all eight slots, colors independently from
owners, and alliance masks for skirmish targeting. The retail AI+ economic
multiplier and AI logic are not ported by this UI change.

Race conversion is native data, not an alias: `0x4385f8` loads zero-based
GAMESTAT column 30 into type `+0x114` (base `0x4ec880`, first counterpart at
`0x4ec994`); `0x41b158..0x41b179` uses it when the authored type's race differs
from the selected player race. D2PLAY01's Cyborg/Osprey become Atril/Ortu for a
Gray player. Commander native IDs 69..72 and 73..76 select Human/Gray rank.
Cities use the selected race and authored city slots. Armageddon (D8PLAY01)
has eight authored starts with 1500 credits and commander type 69.

Vent SCN type 40 stores flow in the team column and quantity in status.
`0x41b1af..0x41b1ce` scales quantity by `s(0,2)/256`;
`0x41b22a..0x41b24d` scales flow by `s(0,1)/256`. These multipliers are applied
at load time, preserving the native integer truncation. D8PLAY01 contains flow
0/25 and quantities 15000/25000. Selected setup is consumed once and retained
with the level's owned SCN data; it does not affect subsequent campaign loads.

**Disproven hypothesis:** `0x419288` is not a general mission-script array
setter. With reader `0x419458` it handles result/stat fields: type zero indexes
1 flow, 2 quantity, 3 eruption, 4 renewable, 5 storage, 6 artifacts.

**Remaining gameplay work:** the storage, artifact, eruption and renewable
choices are represented and retained but their complete retail effects are
not implemented here. `0x41b256` gates authored artifact type 37 on stat(0,6)>0
(or the campaign path). `0x41b34a` begins storage generation, uses a divisor
five, storage stat(0,5), types 85/90, dimensions `+0x9a4b0/+0x9a4b4` and site
helper `0x41a1f4`; the full spawn-count/site-selection rule is not established.
D8PLAY01.TRO reads `s(3,0)` and `s(4,0)` for eruption/renewal, with `r%210`
and 90..299 timing, counters, `setarray`, `setlifes`, `newrate2`, `setmoney`
and `m(x,y)`. The current interpreter lacks the complete expression/command
semantics. Do not replace these with guessed vent timers or spawn densities.
These options must not be described as verified gameplay features.

Other pre-existing gaps remain: save/load, campaign progression, encyclopedia,
network lobby, AVI/audio, briefing globe/medal progression. This investigation
implements the Single Player War screen shown in the recording and corrects
the shared native menu renderer; it is not evidence that every menu branch or
retail simulation subsystem is complete.

### Fingerprints and checks

| Asset | SHA-256 |
|---|---|
| INTRFACE/MULTIE | b52a6a61658da070462bd3edd78cf68248edfe01a141a9b77e72030418d8031c |
| INTRFACE/TCPWAIT.RMP | a21a5386076a0a02a45e3fb523f5dbd8f66fcfb7eced6b796605ef9a2c9fadb3 |
| INTRFACE/TCPWAIT.GIF | 8489cd28f689a6ccae847e1baaf2160f4734f1ffe4a5e1746af6a2203106b630 |
| SCENARIO/MPLAYER/D8PLAY01.SCN | 2f70631e6a07c9570243c521319d100ca67b4c0ae583c5e842fae927aac7ec4a |
| SCENARIO/MPLAYER/D8PLAY01.TRO | a4500557821d2d81ba705801dede74e34627d77e43dc32938b8a4e47ff443db5 |

```sh
r2 -q -e scr.color=0 -e bin.cache=true -A \
  -c 'pdf @ 0x405634' -c 'pdf @ 0x40fb20' -c 'pdf @ 0x40f840' \
  -c 'pdf @ 0x401210' -c 'pdf @ 0x411294' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=0 -e bin.cache=true -A \
  -c 'pdf @ 0x420c8c' -c 'pdf @ 0x424350' -c 'pdf @ 0x4223c0' \
  -c 'pdf @ 0x44b6c8' -c 'pdf @ 0x44b5e4' -c 'pdf @ 0x427790' \
  -c 'pdf @ 0x424638' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=0 -e bin.cache=true -A \
  -c 'pdf @ 0x4385f8' -c 'pdf @ 0x41a61c' -c 'pdf @ 0x419288' \
  -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_menu build/bin/tests/dark-colony/test_skirmish
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_menu
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_skirmish
```

`test_menu` emits `/private/tmp/dc-menu-skirmish*.bmp`, checks the native glyph
stride and opaque black selected-map glyph pixels, player-name visibility,
eight-player map filtering and clamped setup launch values. `test_skirmish`
checks ownership, race counterparts, alliances, colors, commander rank, resource
multipliers, a sparse two-player lobby and campaign isolation. These are focused
asset/behavior checks, not a claim of whole-screen or whole-game retail parity.

Additional scrollbar input trace: vtable `0x4745b0` is the scrollbar draw/input
pair `0x427ea0/0x427ff0`. The neighboring `0x4282f8` is a numeric-image widget
(renderer with `list.c` width assertion), not the scrollbar input handler.
Automatic analysis omitted these indirect targets; `af @ 0x427ff0` followed by
`pdf` exposes the handler. `0x428036..0x428038` captures the control on event 4;
`0x428022` releases on event 0x104. Event 5 at `0x42805f..0x4280d6` scales the
pointer through the track, subtracts half the visible range and converts it
back to a list offset. The implementation centers the thumb on that position,
clamps to list bounds and retains mouse capture while dragging outside the
track. The menu test drags below-to-above and verifies the first map afterward.

Verification for this change: 41 Dark Colony test executables passed, as did
the Dark Reign and 7th Legion suites and all four headless game smoke checks.
KKnD's `test_combat`, `test_playable` and `test_production` failed identically
in an isolated archive of unchanged parent `f540172`; they are baseline
failures, not regressions from these shared rendering changes.

## Artillery, tower rockets and deployed mines (2026-09-27)

**Fingerprint:** retail `data/DCOLONY/DC.EXE`, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
Evidence is instruction-level disassembly, cross-checked against local
`GAMESTAT/{GAMESTAT,WEAPSTAT,BOOMSTAT,MBULLET}.TXT`, FIN labels and the retail
encyclopedia. The earlier “Barrager launches MISA at speed 8, damage 180”
implementation above is **superseded and disproven** by the native lookup.

### Confirmed weapon lookup and data

`0x4381ac` loads weapons into 0x48-byte records at `0x4eb200`: class +0,
sound +4, rate of fire +8, damage +0xc, speed +0x10, range +0x14,
lifetime +0x18, boom +0x1c, shots +0x20, reload +0x24, magic +0x28,
bullet animation +0x2c, explosion variants +0x30, variant count +0x40,
and trajectory byte +0x44. At `0x438391` it probes prefix + `BULLET0`,
then resolves `BULLET`; `0x4383cf` probes `EXPLODE0` or `EXPL0`.
Labels are global: the file basename need not match the weapon prefix.

| Actor / native type | Base weapon | Damage / speed / range | ROF / trajectory / boom |
| --- | --- | --- | --- |
| Barrager, BARR / 3 | 10, BARR | 250 / 60 / 12 | 75 / 1 / 1 |
| Atril, ATRIL / 11 | 24, PUS | 250 / 60 / 12 | 75 / 1 / 9 |
| Deployed human tower, T / 41 | 34, TURR | 100 / 60 / 6 | 15 / 2 / 0 |
| Deployed Xenowort / 42 | 40, XENO | 100 / 60 / 6 | 15 / 0 / 0 |
| Deployed Sentinel / Slom, 45 / 46 | 38 | 1300 / 60 / 1 | 150 / 0 / 2 |
| Osprey / Ortu, 5 / 13 | 37, SPAK | 100 / 15 / 2 | 10 / 0 / 5 |

ROF is in the already established 66 ms native ticks; speed is 8.8 map-cell
units per tick. Native lifetime is `((range*256+1024)*2+1)/(speed*2)+1`.
Barrager upgrades 11/12 extend range to 14/16. Atril upgrades 25/26 also use
range 14/16 but ROF 150. Towers use weapons 34..36 / 40..42; human damage
upgrades are 125/150. Aircraft weapon 37 has three shots and reload 30;
SPAK has `SPAKEXPLODE0`, but no `SPAKBULLET0`. No missing SPR/FIN should be
invented for this absent bullet animation. These upgrade/burst paths are not
implemented by this change.

Both artillery actors have native HP 400, speed 15, damage class 3. Human
mobile TURR (1) and XENO (9) have HP 800, speed 15 and weapon IDs -1; only
the deployed forms (41/42) fire. Deployed forms have speed 0, turn speed 5,
class 6 and sight 9/5 (human) or 5/9 (alien). ENGI/SLOM (43/44) have HP 800,
speed 30, class 5; deployed HMINE (45/46) has speed 0 and class 7. Ordinary
infantry is class 0, Reaper/Sy-Demon 1, aircraft 2, artillery 3,
Sarge/Gorrem 4, workers 5, towers 6, mines 7, invulnerable objects 8 and
city buildings 9. `MBULLET.TXT` supplies damage percentages by this class.
The added missile definitions author their base values as C literals.

### Confirmed flight, impact and damage

`0x412174` resolves the firing team's weapon and obtains muzzle placement
through FIN channel 7 (`0x423d00`). Blast weapons choose aim scatter before
launch. Direction uses `0x43da94` and the native trig scale 2048, multiplied
by weapon speed. Timed flight derives duration from the dominant horizontal
axis delta/velocity; untimed same-height non-blast shots use -1.
`0x43dc74` creates the native 40-byte projectile record with source, velocity,
weapon, duration, trajectory and a random phase byte at +0x1f.

`0x43e92c` advances projectiles at the native cadence. Timed shots bypass
intervening object collisions and detonate when their flight counter expires.
Modes 1/4 use `duration * curve[remaining*16/duration] >> 6` for height in
8.8 cells. The 17 signed dwords at `0x4758b0` are:

```
25 150 280 390 480 550 600 630 640 630 600 550 480 390 280 150 25
```

In 16.16 cells the curve entries multiply by four. Mode 2 uses the table at
`0x4758f4` with index `(age*4 + random_byte)&31`:

```
0 19 38 55 70 83 92 98 99 98 92 83 70 55 38 19
0 -19 -38 -55 -70 -83 -92 -98 -99 -98 -92 -83 -70 -55 -38 -19
```

It adds `{dy,-dx,dz} * table[index]/100` after forward velocity and emits
weapon 43 (`SMOK`) through `0x43dde4`. Xenowort's trajectory 0 is straight.

`0x43e150` scans a ground blast square, with fallback to the other ground
occupancy layer, not aircraft. Boom 1 and 9 share this 5x5 weight matrix:

```
10 25  50 25 10
25 50  75 50 25
50 75 100 75 50
25 50  75 50 25
10 25  50 25 10
```

Boom 2 is a 7x7 mine blast:

```
 5 10 15  20 15 10  5
10 15 30  50 30 15 10
15 30 75  90 75 30 15
20 50 90 100 90 50 20
15 30 75  90 75 30 15
10 15 30  50 30 15 10
 5 10 15  20 15 10  5
```

Boom 5 is 3x3 with only its center at 100%, using SMAY. Artillery aim scatter
is a separate 3x3 matrix `3,10,3 / 10,48,10 / 3,10,3`; the mine scatter is
center-only. Do not confuse aim scatter with blast damage.

`0x4380f3..0x438106` converts blast percentages to 8.8. At
`0x43e645`, SAME OWNER damage is quartered (factor 64 versus 256); this
comparison is not an alliance check. `0x43de94` applies weapon-class damage,
blast weight and defense factors by successive `>>8` operations, with a
further race/daylight adjustment on its relevant branch. Weapon classes
3, 5 and 6 in MBULLET have respectively these percentages:

```
artillery: 100 35  0 25 70 180 15 50 0 10
 towers:   100 33 50 33 66  80 33 50 0 33
 mines:    164 25  0 25 50 130 13  2 0  2
 aircraft:   7 25  0  8 25  45  5 25 0  5
```

`0x43e501..0x43e521` randomly chooses ONE boom animation. Artillery boom
1/9 lists NUKE and GASY; this is not an instruction to spawn both effects.
Mine boom 2 lists NUKE only.

### Confirmed deployment and mine charges

`INTRFACE/BDF.TXT` assigns Enter to deployment (human tower 68, Xenowort
69, engineer/Slom 75). `ENCYCLO/ENGI.TXT` describes the Sentinel as a buried,
hidden proximity mine with three charges; the last destroys it. Native fire
at `0x412586..0x4125a1` subtracts 300 HP for types 45/46 and clamps negative
HP to 1 before spawning the shot. The mine's own quarter-strength splash
then consumes the final residual HP. A full-health, otherwise undamaged
mine therefore survives two charges, rather than disappearing on first use.
The 1-cell weapon range triggers against enemies; air must not trigger it.
`0x413af8` is a thin fire wrapper; it does not itself implement concealment.
`0x411570` turns using type +8's byte-sized rate and the shortest heading
change. The deployed tower rate 5 is converted to a per-engine-tic angle.

Retail README explicitly names Sarge/Gorrem as mine detectors and artillery
as a way to clear mines. **Unported/unknown:** the exact hidden/detection
lifecycle and range, including suspected object fields +0x68 and +0xca.
These field interpretations are not established by this weapon investigation.
Mines in the current engine are visible when ordinary team sight reveals
that cell. There is no invented concealment distance or detector threshold.
Retraction into mobile tower/mine forms also remains unimplemented.

### Confirmed FIN images and implementation

| File | Label | Native frames | Engine logical frames |
| --- | --- | --- | --- |
| BARR | BARRBULLET0 | 176 | 282 |
| ATRIL | PUSBULLET0 | 208..211 | 321..324 |
| TURR | TURRBULLET0 | 113..118 | 173..178 |
| XENO | XENOBULLET0 | 206..211 | 320..325 |
| TURR | SMOKEXPLODE0 | 184..191 | 244..251 |
| NUKE | NUKE | 0..26 | 21..47 |
| GASY | GASY | 20..39 | 41..60 |
| TURR | TURRDEPLOY0 | 32..48 | 92..108 |
| TURR | TSTAND0 | 81..82 | 141..142 |
| TURR | TDIE14 | 119..132 | 179..192 |
| XENO | XENODEPLOY0 | 150..161 | 264..275 |
| XENO | XDEPLOYSTAND0 | 174..175 | 288..289 |
| XENO | XDEPLOYDIE0 | 212..223 | 326..337 |
| ENGI | HMINESTAND0 | 56..57 | 85..86 |
| ENGI | ENGIDEPLOY0 | 58..90 | 87..119 |
| SLOM | SLOMDEPLOY0 | 40..60 | 90..110 |

PUS and HMINE are labels inside ATRIL/ENGI, not standalone FIN assets.
GASY also has a different `GHASY2` label at 0..19; boom's exact name selects
20..39. SMAY occupies native 0..12 (logical 13..25). Smoke's engine ticks
are `2,4,4,6,8,6,4,2`. The new animation delays use native 66 ms boundaries;
existing Reaper movement `{4,3,3,4,1,3,3,1}` is preserved.

The shared engine owns `MF_TURRET`, `MF_LANDMINE`, deployment commands,
fixed-point projectile motion, authored curve/weave, impact class factors
and blast matrices. DC enables them with C definitions and native FIN states.
Deployment changes the existing mobj's type after its animation: pointers and
ID remain stable. Tower/mine stand states acquire targets even when the native
pose has no A_Look action. Mines reject air; towers rotate before firing.
All projectiles, smoke and explosions remain ordinary allocated mobjs in
`thinkercap`, using death states and deferred removal. This follows Doom's
`p_mobj.c` missile ownership (`target = source`) and state lifecycle;
DC's measured square weights replace Doom's radial falloff for these weapons.
Native's separate projectile array is deliberately not copied into the engine.

**Limits of this port:** initial direction still uses the engine's planar
normalization instead of DC's quantized trig table; duration uses planar
distance/step instead of the exact dominant-axis computation. Muzzle-channel
placement, aim scatter, aircraft bursts,
native occupancy/terrain collision and exact RNG consumption remain unported.
Straight projectiles use the existing swept object collision. Consequently
these are native-authored weapon rules within the existing simulation, not
bit-exact retail trajectories. The audit also found that the older Sarge,
Osprey and Ortu definitions still lack attack-state entry points; Reaper's
held idle state does not autonomously acquire. Specialist healing, transports
and other abilities have not been certified. Do not describe all units as
correct because the artillery/tower/mine tests pass.

State-generation maintenance: the legacy C generator's unmarked-header
fallback searched past each enum's closing brace, so it could replace the
sprite enum when looking for S_NULL. The search is now bounded to its own
enum. Full native autogeneration still changes unrelated authored timings;
this change retains existing state rows and authors the new rows in
`tools/dc_states.txt`. No Python tooling was introduced.

Reproduce with:

```sh
shasum -a 256 data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -A -c 'pdf @ 0x4381ac' -c 'pdf @ 0x412174' -c 'pdf @ 0x43e92c' -c 'pdf @ 0x43e150' -c 'pdf @ 0x43de94' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --label BARRBULLET0 data/DCOLONY/ANIMATE/BARR.FIN
build/dc_info_conv --label PUSBULLET0 data/DCOLONY/ANIMATE/ATRIL.FIN
build/dc_info_conv --label SMOKEXPLODE0 data/DCOLONY/ANIMATE/TURR.FIN
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_projectiles
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_drop_fin_states
build/bin/test_dark_colony_sprite_layout
```

`test_projectiles` checks both artillery families' arc/flight, delayed area
impact, friendly quarter damage, air exclusion, intervening objects, tower
rocket collision, removed source/target lifetime, in-place deployment of all
four mobile forms, automatic tower fire and three mine charges.
`test_drop_fin_states` compares the new projectile, smoke and explosion FIN
layers, pixels and native timing and checks all visible state indices.

Verification of this change: all 41 Dark Colony model tests and the sprite
layout test pass; new FIN pixel checks cover PUS, TURR, XENO, smoke, NUKE and
GASY. All four game binaries build and pass headless `--check`. Dark Reign,
7th Legion and model-command regressions pass. Three KKnD tests (combat,
playable, production) and the UDP network setup suite fail identically in a
fresh export of the unchanged parent revision. Network diagnostics showed
matching initial simulation hashes; the existing wire codec drops position.z
although setup compares it to game_speed. This separate protocol defect is
not changed here, so multiplayer deployment is not certified end to end.

## Native path search and group movement (2026-09-29)

### Evidence and calling convention

This investigation uses the fingerprinted `data/DCOLONY/DC.EXE` above:
566,272 bytes, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
PE32 image base `0x400000`, linker 2.18. The Watcom compiler attribution remains
**inferred**. Register arguments EAX/EDX/EBX/ECX and callee-cleaned extra stack
arguments are **confirmed** in the path callers; e.g. `0x4409d8` ends in
`ret 8`. Ghidra's displayed parameter lists are not reliable C prototypes.
Broad r2ghidra discovery was followed by focused `pdf`/data reads and caller
inspection. Linear disassembly also found command handlers omitted by automatic
function discovery. Generated dumps remain under ignored `reverse/`.

### Confirmed terrain and search rules

- `0x43f07c` loads a PTH: the first 65,536 bytes are a family-to-family next-hop
  table, followed by `width * height` family bytes in native bottom-up world
  order. `0x43f0fa` reads the table; `0x43f18c..0x43f20e` puts each family at
  record `+0x0c`. Family zero is blocked; 255 is the padded outside sentinel.
  This is not the MAP tile-obstacle bit plane and must not be reconstructed
  from it. D2PLAY01's Sarge cell `(68,76)` really has family zero; reversing the
  PTH rows to make that spawn walkable is disproven.
- Native path cells are `0x18` bytes: search stamp at `+0`, signed score at
  `+4` (zero closed, -1 unseen), byte x/y at `+8/+9`, parent x/y at `+a/+b`,
  family at `+c`, adjustment at `+d`, and bucket next/previous pointers at
  `+10/+14`. The loaded adjustment is zero in the inspected search path.
- `0x440dc4` seeds the search at the **order destination** and searches back to
  the actor. It permits only the family chain obtained by repeatedly reading
  `table[current_family * 256 + actor_family]`. Both endpoint families are
  asserted nonzero in retail. Searching actor-to-goal changes the route.
- `0x43f730` uses the 81 signed dwords at `0x4759a8` as a 9-by-9 cost table.
  Both axes use raster 3-by-3 ordering. The row is
  `sign(actor.x-cell.x)+1 + 3*(sign(actor.y-cell.y)+1)`; the column identifies
  the neighbor. The literal table is preserved in `games/dark-colony/p_path.c`.
  This is a directional bucket search, not A* with 10/14 distances or a shared
  flow field. For example, unobstructed `(1,1)` to `(6,3)` produces
  `(2,1),(3,1),(4,1),(5,2),(6,3)`.
- Expansion order is E, NE, SE, W, SW, NW, N, S in world-y-up coordinates.
  A diagonal requires its destination and **either** orthogonal side to pass.
  Requiring both sides is disproven. The occupancy-aware search applies the
  occupancy predicate to those sides too.
- `0x43ef10` initializes 256 circular buckets; `0x44085c` pops/expands them.
  Insertion is at the head (LIFO). `0x43fd0d` replaces an existing parent on an
  **equal** score as well as on a better one. These ties matter: with `(4,3)`
  blocked, `(1,3)` to `(7,3)` selects `(4,2)`, not `(4,4)`, even though the
  latter is expanded first and both offer cost 13 to `(3,3)`.
- `0x43f4e8` measures the parent chain; `0x43f56c` encodes it using nibble
  direction table `0x475978`: `0,1,2,3,-1,4,5,6,7`. Order setup at `0x41434e`
  retains at most 32 steps and continues the route later.
- `0x413fc0` clamps the destination. For a blocked ground destination,
  `0x414133..0x4141e3` searches expanding squares, X outer/Y inner, taking the
  first nonzero family. It centers the result at `(cell << 8) + 0x80`.
- Aircraft use `0x440ac0`, which writes parents along the major axis and then
  diagonally **backwards**. Forward flight therefore goes diagonally first,
  then along the remaining axis. Aircraft ignore terrain families on the main
  route; order setup limits destination y to `height-3`.

### Confirmed multiple-unit orders and congestion

`0x41bdd0` reads a player byte and one pair of coordinate words, then scans
800 objects at stride `0xdc`. For selected objects (selection field `+0x12`),
`0x41be6e/0x41be72` copy the **same** destination to `+0x2e/+0x30`. The individual
handler `0x41bd78` writes those same fields. Assigning formation slots or
reserving distinct final destinations at order issue is **disproven** for this
command path. Each actor has its own route; a group does not share a flow field.

`0x414f8b..0x415017` claims the next cell before translation. The movement setup
call at `0x415089` enters `0x4117fc`, which releases the old cell before physical
movement completes. Thus occupancy follows the reserved step destination,
not the floor of the current drawn position. Ground occupancy uses map rows
at `+0x804` (32-bit cells), aircraft use `+0xc04` (16-bit cells); the low ten
bits hold the object index and `0x3ff` means empty. The two layers do not block
each other. `0x43f6e8` enables this occupancy filter; `0x43f720` disables it.

When blocked, `0x414680` walks the remaining packed route to its first empty
cell. `0x414418` requests a local occupancy-aware route to that cell and splices
back the remaining route if the total is below 32; otherwise it retains the
local portion. `0x4409d8` permits every nonzero non-sentinel family (including
family zero for aircraft), expands the seed, then allows up to 256 bucket pops.

When **all** remaining route cells are occupied, `0x414809..0x41487e` consumes
two entries from the native random table at `0x473df8`, shifting each destination
axis by `(random % 3 - 1) * 256` in 8.8 units. `0x414881..0x4148d4` corrects
one-cell edge overflow. If the destination differs from the current cell,
`0x414913` starts another main search. This explains a group's spread around
its common destination without invented spacing, arrival radii or slot grids.

### Implementation and explicit fidelity limits

The engine now uses these search costs, ties, family chains, step order, corner
rules, 32-cell routes, aircraft routes, local detours, shared group targets and
native random destination shifts. `level.paths` owns native PTH storage and
search scratch space; individual thinker-owned mobjs own routes. Bucket links
are 32-bit indices (preserving the `0x18` record layout on a 64-bit host);
routes store up to 32 cell coordinates instead of packed nibbles. Occupancy is
resolved through stable mobjs in Doom's thinker ring rather than duplicating
simulation objects into a flat native array. Level cleanup releases the search
storage. This follows the local Doom `p_map.c` movement ownership convention:
validate a step before committing the object's position.

The following are engine adaptations, not claims of a complete ticker port:

- Simulation retains the existing 16.16 mobj positions, configured speeds,
  thinker clock, turn-in-place presentation, attack and harvesting state
  machines. All locomotion deltas are now cardinal or exactly diagonal;
  off-center spawned/retargeted units first align to their current cell center.
  Exact harvesting attachment/bay coordinates are preserved, reached by
  diagonal then axial segments. Ordinary group move orders use cell centers.
- The existing authored blocked-spawn escape is retained for Sarge: a main
  route whose actor cell has family zero may reach that endpoint through
  adjacent traversable cells. Retail asserts on this case; this is not evidence
  that family zero is normally traversable. Enclosed units still fail to route.
- Procedural test maps without a PTH have one family derived from their blocked
  plane. Retail map loading requires the native PTH. Broken family chains,
  out-of-range endpoints and truncated files fail safely.
- Native blocked-object yielding also writes a direction to object byte `+0x35`
  at `0x41499b` for an allied blocker, then selects ticker state 4 through
  `0x4116e8`. `0x41203c` handles local evade modes and `0x411ec4` tries five
  direction candidates, requiring a free destination, nonzero family and either
  orthogonal side for diagonals. The complete idle-yield/state/timer protocol is
  **not ported** here. Failed local routes retry on the next engine tic; exact
  retail congestion timing and automatic displacement of idle blockers remain
  unverified. This does not change the confirmed search or shared order rules.

Temporary diagnostics exposed two engine interactions. The old post-thinker
radius-separation pass pushed an Exploiter from x=66.5 to x=66.500046 each tic,
preventing its route waypoint from completing and adding arbitrary-angle
movement. It is disabled for DC, as are axis sliding and radius-based group
arrival. Also, Human02 can release a Trooper into `(65,49)` after an Exploiter
has already claimed it; route execution rechecks occupancy and detours from
its current cell rather than discarding the harvesting order. The old patrol
test's rectangular movement envelope was an engine assumption: a native detour
can pass `(49,27)` outside it. The test now checks eight-direction deltas, live
noncombat guards, valid map cells and completion of a full patrol loop.
All temporary `OPEN_RTS_DEBUG_PATH` logging was removed after diagnosis.

**Facing regression (Bottlenecks, J2PLAY05).** Troopers ordered across the
retail multiplayer map rotated in place for most of every diagonal step and
took minutes to cross. The search was not at fault: the unconstrained shortest
eight-connected walk from the spawn block to the goal is 113 cells and the PTH
region corridor allows a 120-cell route, so the eastern loop through region
`(75,80)` is the map's topology. The defect was in shared
`angle_from_screen_vector`: the larger component was scaled to 2^30 and Doom's
`SlopeDiv` then shifted the numerator left by three, overflowing for every
ratio in `[0.5, 1)`. Exact diagonals returned `ANG90 - 1` and sub-cell rounding
flipped the desired heading between ~63 and ~90 degrees each tic, so
turn-in-place kept interrupting translation. Flow-field movement had hidden the
band error behind sixteen-way sprite quantization; eight-direction routes sit
exactly on the discontinuity. The scale is now 2^24. `tests/shared/test_facing.c`
checks every tenth of a degree against `atan2` for all games,
`test_native_pathfinding` asserts the heading of every eight-direction step, and
`tests/dark-colony/test_bottleneck_movement.c` moves twelve troopers across the
retail map asserting arrival, per-step headings, unique claimed cells, bounded
stalls and bounded travel.

### Reproduction and behavioral vectors

```sh
r2 -q -e bin.cache=true -e scr.color=false -A \
  -c 'pdf @ 0x43f730' -c 'pdf @ 0x440dc4' -c 'pdf @ 0x4409d8' \
  -c 'pxw 324 @ 0x4759a8' -c 'pdf @ 0x440ac0' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false \
  -c 'af @ 0x41bdd0' -c 'pdf @ 0x41bdd0' \
  -c 'af @ 0x414680' -c 'pdf @ 0x414680' \
  -c 'pd 100 @ 0x414f8b' -c 'af @ 0x4117fc' -c 'pdf @ 0x4117fc' \
  -c q data/DCOLONY/DC.EXE
make build/bin/tests/dark-colony/test_native_pathfinding
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_native_pathfinding
env SDL_VIDEODRIVER=dummy make test-dark-colony
```

The focused C test checks exact open-map and equal-cost routes, both corner
branches, reverse family chaining, invalid chains/files, route continuation,
ground/air motion in all octants, occupied-route detours and cell claiming
before translation. Sixteen-unit ground and aircraft orders verify identical
initial goals, distinct claimed cells and completed arrivals without any
arbitrary-angle tic. The blocked-destination vector checks random entries
5758 and 10113 produce offset `(0,-1)` and consume exactly two random draws.

Verification for this change: `make`, all 42 Dark Colony model/shared tests,
both model-command suites, sprite-layout and DC loader fixtures pass. The
loader fixture now authors a companion native-size PTH. Dark Reign's seven
and 7th Legion's six model/shared tests also pass. Headless Dark Colony `--check`
and a Human02 BMP screenshot pass; the latter was visually inspected. Symbols
were regenerated with `make tags`.

The broader KKnD run reports three failures in untouched expectations:
`test_combat` opening frames, `test_playable` expecting production to be
unimplemented, and `test_production` expecting zero products. The loopback
network suite initially needs permission to bind; with sockets available its
setup fails before simulation. Temporary diagnostics showed identical world
hashes (`5f9090cd` on all four peers), but received speed zero versus expected
one. `driver/d_net.c::SendSetup` stores speed in `position.z`, whereas the
existing `driver/i_net.c` packet codec transfers only x/y. That unrelated
protocol issue is not changed here, and the end-to-end network suite is not
claimed to pass. Its temporary diagnostics were removed.

## Bombs, flying units and artillery comparison (2026-09-30)

The readable baseline comparison is [DC_UNIT_BEHAVIORS.md](DC_UNIT_BEHAVIORS.md).
This section records additional native evidence and reproducible engine failures
at `ce24ce5`, before the requested follow-up implementation.

### Evidence and scope

DC.EXE remains 566,272 bytes, PE32/i386, image base `0x400000`, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
`rabin2 -I` reconfirmed the August 11, 1997 timestamp. The previously recorded
linker 2.18 and inferred Watcom attribution apply; register/stack arguments
were checked in instructions rather than accepted from Ghidra prototypes.
Existing broad r2ghidra discovery was followed by fresh disassembly of fire,
projectile spawn/tick, targeting, damage, blast and healing functions. This is
static retail analysis plus headless engine execution, not a retail playthrough.

| Input under data/DCOLONY | SHA-256 |
|---|---|
| GAMESTAT/GAMESTAT.TXT | ed13afe21ffea368a5892b49de40ef063014c0a9376c5d5bb5abf1396cb27629 |
| GAMESTAT/WEAPSTAT.TXT | 391e5603108b73cff4a5d2135ae751a0c8aebb934e6f3d6e5e09c5e807e520d0 |
| GAMESTAT/BOOMSTAT.TXT | b80addf8e43bacc66c0ab63f4852f0ef13341f3a914d7305743557968baac33a |
| GAMESTAT/MBULLET.TXT | 2244665ec4fc4f344b4ad32ec47e209c79a1a240d48f8f43a6035ceab0ae1d22 |
| ANIMATE/SCGM.FIN | 5504da63bf95910593f909a259624a77e3c1d839cc68d751ef76d638769b8638 |
| ANIMATE/ORTU.FIN | 410a683cfbafcc28cb2f6d6e569da8b5e595114692c4b92f65ccd79052ddd387 |
| ANIMATE/SPAK.FIN | fd1a26eb5be810e2f442ed36d4ed3e626faabc1adac8869b63f3ff9a9822a4d0 |
| ANIMATE/BARR.FIN | 08ef8a38d3d0ba5629dcd58c91441569dde7c4ed09c60925b4a86d3d33c65894 |
| ANIMATE/ATRIL.FIN | 84bc2c0a62db56cd2eed1316148d3f08a4d6d8d69a280ffaf46d7b55779e7455 |
| ANIMATE/BEON.FIN | eeb1966287f7f51ec9dd0633b6ba74014ef21d17a0915e017abe9959f5c41987 |
| ANIMATE/ZISP.FIN | de5990b2cc372c92831103f5bef7621b6c7282f507056c812dedb1971a67796c |

Retail `ENCYCLO/{SCGM,ORTU,BARR,ATRIL,ENGI,BEON,ZISP}.TXT` supplies unit roles
and descriptions. Its prose is not authority for numeric radii, altitude
conversion, persistent napalm, or attack timing when executable/data fields
say otherwise. No external source was needed.

### Confirmed bomber weapon and burst dispatch

GAMESTAT types 5/13 both select weapons 37/44/45. WEAPSTAT gives class 2,
damage 100/125/150, speed 15, range 2, boom 5, shots 3, reload 30, trajectory 0.
The base prefix is SPAK; both upgrades use SPIKE. Fire `0x412174` resolves the
team's upgrade byte at `0x4ec8b0 + type*0x118 + owner` and selects the weapon
from the three IDs beginning at type `+0x18` (`0x4ec898`).

At `0x4125f5..0x41261d`, weapon `+8` supplies the default delay. When weapon
`+0x20` is positive, object **byte +0x34** increments. Reaching the shot count
resets that byte and substitutes weapon **+0x24** as delay. `0x41164c` obtains
object timer/action slot 11 through `0x4112b8`, then stores the delay as a word.
For these bombers that means delays **10,10,30** after successive firing events,
not three simultaneous bombs and not a permanent 30-tick cooldown. At the
established default clock these fields represent 660/660/1,980 ms. Exact action
wake-up boundaries still need caller/ticker verification before promising
those wall-clock inter-shot intervals.

`0x41227a..0x412281` waits for `0x411570` turning to complete. FIN channel 7 is
queried at `0x4122da..0x4122eb`; no attachment produces one zero-offset record.
The loop at `0x41230d` processes attachment records, independently of the burst
counter increment after the loop. Per-attachment launch delay becomes a waiting
projectile state at `0x43dd99..0x43ddb1`: a nonzero argument is multiplied by four
and stored at projectile `+0x12`; state `+0x1c` starts at zero instead of one.
The waiting-state tick at `0x43e983..0x43e9a4` decrements this field before flight.
Ignoring attachment records can therefore change both origin and release time.

The 40-byte projectile layout is confirmed by stores in `0x43dc74`:

| Offset | Field |
|---|---|
| +00/+02/+04 | signed-word planar x/y and height (object uses x/height/y order) |
| +06/+08/+0a | word velocity x/y/height |
| +0c/+0e | weapon/source object indices |
| +10 | elapsed flight counter |
| +12 | initial wait counter |
| +14 | next projectile index |
| +16 | weapon sound value |
| +18 | remaining flight duration (-1 for untimed collision flight) |
| +1a | direction word, low byte retained at spawn |
| +1c | lifecycle state |
| +1e/+1f | trajectory/random phase bytes |
| +20 | animation state storage; can be null |

`0x43dd10` copies object `+2` to projectile `+4`. Fire computes target-height
minus source-height at `0x412455..0x412463`; it derives vertical velocity by
dividing that difference by flight duration. A nonzero boom requests timed
flight even for trajectory 0. `0x43e92c` adds velocity each tick; its curve
branch only accepts modes 1/4. **Confirmed consequence:** scout bombs descend
with linear vertical velocity and timed impact; they are not trajectory-1
artillery shells. They do not home after launch. Exact zero-distance launch
and out-of-range limiting behavior still require boundary tests.

Boom 5's 3×3 weight matrix is center=100 and all neighbors=0. Its scatter matrix
is also center-only, and its explosion name is SMAY. `0x43e150` uses the ground
occupancy row at map `+0x804`, falling back to `+0x1004`; it does not scan air
`+0xc04`. Thus this is an impact-cell ground blast, not radial splash or an
anti-air weapon. Weapon 37's computed lifetime limit is 103 ticks; artillery's
base weapon limit is 69, from the formula recorded in the earlier weapon report.

### Confirmed target eligibility and impact arithmetic

Common automatic target selection `0x4323bc` resolves the weapon class and
victim type's class at `0x4327e6..0x432856`. The word compare at **0x432856** and
jump at **0x43285a** reject a zero MBULLET multiplier before scoring the target.
This rejects aircraft (class 2) for artillery, bombs and mines, and rejects the
invulnerable class 8. Manual attack command validation was not fully traced by
this comparison; do not generalize this finding to every command path.

Untimed projectile collision separately checks the class-2 multiplier at
`0x43eaf6..0x43eb0d` before calling `0x431e00` with its aircraft-search flag.
That routine examines native occupancy and bounds; engine planar swept-radius
collision is not an equivalent port.

Blast owner reduction is confirmed again at `0x43e645..0x43e654`: equality of
owner bytes chooses 64 instead of 256. Weight is multiplied by this factor
before calling damage. An allied but differently owned unit does not qualify
for the same-owner quarter factor.

Damage `0x43de94` at `0x43df4c..0x43df61` performs three sequential products
and shifts: weapon damage × class factor >>8; result × passed impact factor
>>8; result × victim defense factor >>8. The defense selection uses the victim
owner's upgrade byte and the table beginning at type `+0x24` (`0x4ec8a4`).
At `0x43df64..0x43df73`, a nonzero flag then applies `(damage*3)>>2`.

**Correction to an overly broad reading of the earlier report:** the normal
area-blast call explicitly pushes **zero** for that last flag at **0x43e678**.
The direct-impact branch `0x43ecbd..0x43ece1` sets it for race/day combinations.
Do not apply a blanket daylight penalty to artillery, mine or bomber area
blasts merely because the shared damage function has such a branch.

Class-2 percentages are `7,25,0,8,25,45,5,25,0,5`; at damage 100, before defense
and owner reduction, native fixed-point conversion gives
`6,25,0,7,25,44,4,25,0,4`. Examples: `floor(7*256/100)=17`, then `100*17>>8=6`.
The earlier artillery/mine section preserves their complete class and blast
matrices; these were reconfirmed against the native text files.

The curve's **rounding order** is another baseline difference. Retail
`0x43ec31..0x43ec3c` calculates `(duration*curve[index])>>6` into an 8.8 word.
Converting that result to engine 16.16 requires a subsequent ×256. Baseline
`tick_missile` instead uses `duration*(curve[index]*4)`, retaining bits retail
truncates. At duration 17 and curve entry 25, retail converted height is 1,536;
baseline engine height is 1,700. The existing apex check (17 × 640 × 4) cannot
catch this because that product divides evenly. This is a numeric mismatch,
not justification for a visually tuned offset.

### Confirmed flight fields, specialist healing, and asset corrections

Fresh disassembly at `0x41a11f..0x41a128` confirms type `+0x60` causes object
word `+2=600`. Numeric GAMESTAT column 12 is the flight byte; column 10 is the
victim damage class. SCGM, ORTU, BEON and ZISP all have class 2 and flight 1.
BEON sight is 5/3, ZISP 3/5; both have HP 400 and no weapon. The existing engine
50 px altitude policy remains distinct from this native value; the screen
projection and death-altitude lifecycle were not established here.

The previously verified aircraft path algorithm is `0x440ac0`; see the
2026-09-29 path section for costs, diagonal-first routing, `height-3` clamp,
separate occupancy, and remaining local yielding differences. Earlier claims
that DC still uses a shared flow field are superseded by that implementation.
The configured speed conversion and complete retail turn/translation cadence
remain outside that path-algorithm proof.

Healing is no longer wholly unidentified: **0x413ccd..0x413cdf explicitly tests
native types 49/50 and dispatches to 0x412f74**. In that function:

- `0x413080..0x4130b6` reads ground/air occupancy; `0x4130fb..0x413101` requires
  equal owners. This is not established as healing all allied owners.
- `0x41311a..0x413164` obtains missing HP from native type maximum, reads MBULLET
  row 7 (pointer-table offset `+0x1c`) by victim class, and computes
  `36*factor/256` with signed truncation. A subsequent branch caps to missing HP.
  Row 7 percentages are `100,50,50,50,50,100,50,50,0,200`.
- Object charge byte `+0x0a` gates work; the scan checks it against 3, and healing
  paths clear it. Nested square scans advance through radii 0..7 (limit at
  `0x413329`), visiting air and ground. This alone is not a complete user-facing
  healing-radius or recharge-rate specification.
- A successful operation chooses the type's animation and writes 50 to action
  slot 13 at `0x4133bb..0x4133ca`; the no-work branch calls `0x4114a4`.

**Unknown:** full recharge cadence, activation orders, interruption semantics,
all eligibility cases, and how these action slots interact with the main tick.
The instruction-level portions above can guide implementation, but inventing a
periodic unconditional healing aura would not be supported by this evidence.

The C FIN inspector reconfirmed Osprey STAND0 32..35, MOVE0 0..3, DIE0 72..101;
SCGM also owns **SPIKEBULLET0 102..105**. ORTU owns **EGGBULLET0 264**,
STAND0 154..160 and MOVE0 0..6. **Correction:** ORTU direction 8 MOVE8 56..60
and STAND8 210..214 each have five frames; “seven frames in every direction”
is disproven. Its other MOVE directions remain genuinely animated, including
odd facings. Neither FIN has a FIRE label. SPAK.FIN contains only
SPAKEXPLODE0 0..11 and XENOEXPLODE0 12..23. A binary-string search over ANIMATE
found SPIKE/EGG bullet labels only in SCGM/ORTU and no SPAKBULLET label.
SPIKE.FIN does not exist. Global label lookup in `0x4381ac` explains why a weapon
prefix need not be a filename. Whether another runtime path substitutes EGG for
an alien bomber remains **unknown**, not permission to invent an alias.

The encyclopedia calls Osprey ammunition napalm, but the actual scout weapon
uses boom 5; separate weapon 50 has boom 10 and trajectory 4. **Disproven
inference:** that wording alone requires a persistent fire field from each
ordinary bomber shot. Mine concealment is likewise documented in retail prose,
but exact detector range, visibility fields and retraction state transitions
still need an instruction-level port.

### Baseline runtime diagnostics and validation

Temporary env-gated C diagnostics in `tests/dark-colony/test_behavior_audit_tmp.c`
spawned each subject at (10,10), an enemy Trooper at (11,10), disabled the target's
attack, set opposing ownership **and allegiance**, and ran 300 P_Ticker calls.
The initial probe accidentally retained common allegiance and neither artillery
unit fired; correcting the fixture produced these results. This was a diagnostic
setup error, not another combat finding.

| Actor | max HP | damage class | 16.16 Z | attack state | range / damage / cooldown ms | target HP after 300 tics |
|---|---:|---:|---:|---:|---|---:|
| Osprey | 600 | 2 | 102400 | 0 | 5 / 80 / 600 | 800 |
| Ortu | 800 | 2 | 102400 | 0 | 2 / 100 / 500 | 800 |
| Medi-craft | 400 | 0 | 102400 | 0 | 0 / 0 / 0 | 800 |
| Zisp | 400 | 0 | 102400 | 0 | 0 / 0 / 0 | 800 |
| Barrager | 400 | 3 | 0 | 208 | 12 / 250 / 4950 | 426 |
| Atril | 400 | 3 | 0 | 2885 | 12 / 250 / 4950 | 426 |

A separate Barrager-versus-Osprey probe, with the same placement/ownership and
20 tics, printed `acquired=1 cooldown=4422 air_hp=600`: artillery selects and
fires at an aircraft it cannot damage. `attack_target_in_range` lacks the
native zero-class-factor rejection. `A_Look` cannot enter bomber attacks because
both missilestate fields are S_NULL; adding an A_Attack call alone would use
their direct-damage fallback rather than a native bomb projectile.

The temporary source/logging is removed after diagnosis. Reproduce the core
baseline probe by placing this C source temporarily under
`tests/dark-colony/test_behavior_audit_tmp.c` and building the normal test target:

```c
#include "mobj_test.h"
#include "info.h"
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    gameinfo = &game_info;
    level = (level_t){0};
    const int types[] = {MT_SCOUT, MT_ORTU, MT_MEDI_CRAFT, MT_ZISP,
                         MT_THUNDERBOLT, MT_ATRIL};
    for (unsigned i = 0; i < sizeof(types)/sizeof(types[0]); ++i) {
        P_FreeThinkers();
        mobj_t *a = P_SpawnMobj(fixed3_from_fvec2((fvec2_t){10,10},0),types[i]);
        mobj_t *b = P_SpawnMobj(fixed3_from_fvec2((fvec2_t){11,10},0),MT_TROOPER);
        a->allegiance = ALLEGIANCE_PLAYER;
        b->owner = b->team = 1;
        b->allegiance = ALLEGIANCE_ENEMY;
        b->traits &= ~MF_ATTACK;
        a->attack.target = b;
        for (int tic = 0; tic < 300; ++tic) P_Ticker();
        if (getenv("OPEN_RTS_DEBUG_BEHAVIOR_AUDIT"))
            fprintf(stderr,"%s max=%d class=%u state=%d target_hp=%d\n",
                a->info->name,a->max_hp,a->info->armor_class,
                gameinfo->mobjinfo[types[i]].missilestate,b->hp);
    }
    P_FreeThinkers();
    return 0;
}
```

```sh
make build/bin/tests/dark-colony/test_behavior_audit_tmp
env SDL_VIDEODRIVER=dummy OPEN_RTS_DEBUG_BEHAVIOR_AUDIT=1 build/bin/tests/dark-colony/test_behavior_audit_tmp
shasum -a 256 data/DCOLONY/DC.EXE
rabin2 -I data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x412174' -c 'pdf @ 0x412174' -c 'af @ 0x41164c' -c 'pdf @ 0x41164c' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x43dc74' -c 'pdf @ 0x43dc74' -c 'af @ 0x43e92c' -c 'pdf @ 0x43e92c' -c 'pxw 68 @ 0x4758b0' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x4323bc' -c 'pdf @ 0x4323bc' -c 'af @ 0x431e00' -c 'pdf @ 0x431e00' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x43de94' -c 'pdf @ 0x43de94' -c 'af @ 0x43e150' -c 'pdf @ 0x43e150' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'pd 12 @ 0x413cc7' -c 'af @ 0x412f74' -c 'pdf @ 0x412f74' -c 'pd 48 @ 0x41a11c' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --labels data/DCOLONY/ANIMATE/SCGM.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/ORTU.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/SPAK.FIN
rg -a -l 'SPAKBULLET|SPIKEBULLET|EGGBULLET' data/DCOLONY/ANIMATE
```

Baseline verification: `test_projectiles`, `test_native_pathfinding`,
`test_multiplayer_units`, `test_actor_lifecycle`, `test_drop_fin_states`, and
`test_dark_colony_sprite_layout` passed headlessly. `build/bin/dark-colony --check`
passed for HUMAN01 (34 units). The malformed-PTH stderr message in the path test
is expected. These checks cover current engine behavior and selected FIN
pixels/timing, not all missing bomber/healing/upgrade/native collision behavior.

## Bomber, support and artillery implementation (2026-09-30)

This follow-up implements the verified gaps from the preceding audit. The
fingerprint remains DC.EXE SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
566,272 bytes, PE32 base `0x400000`, timestamp 1997-08-11, linker 2.18;
Watcom remains inferred. Evidence is static r2/r2ghidra analysis plus native
assets and headless engine tests, not a recorded retail gameplay session.

### Confirmed charge, healing and detection

- Object creation `0x419d44` initializes ability byte `+0x0a` to 64.
  At `0x41840c`, the native clock's low five bits gate replenishment: once per
  32 native ticks, type `+0xf8` is added and clamped to 255. BEON/ZISP's
  GAMESTAT field 24 supplies 1. The implementation uses the cumulative 66 ms
  clock rather than counting engine frames.
- Dispatch `0x413ccd` sends native types 49/50 to the `0x412f74` idle handler.
  It requires charge greater than three, scans expanding squares of radius
  0 through 7 (X outer, Y inner), and checks air before ground occupancy.
  Recipients must have the same owner and missing HP. MBULLET row 7 supplies
  fixed-point factors `256,128,128,128,128,256,128,128,0,512`; amount is
  `36*factor/256`, capped at missing HP. A successful repair clears charge;
  `0x4133ca` assigns a 50-native-tick recovery timer. One recipient is repaired
  per call. Four increments after discharge normally require 128 native ticks;
  the recovery timer alone is not the recharge period.
- The current port polls idle, non-moving healers on native clock boundaries.
  Complete retail order interruption, animation and sound dispatch are still
  **unknown/incomplete**. It does not claim exact action scheduling merely
  because the arithmetic and search order match.
- Type `+0x68` (GAMESTAT field 14) is concealment; `+0x6c` (field 15) is detector
  capability. Buried objects occupy map layer `+0x1004`. Sight refresh
  `0x446158` clears object `+0xca`; detector traversal `0x441d54` ORs the
  observing owner mask into this field at covered buried cells. SARG, PSYC,
  ENGI and SLOM have detector capability. Sentinel sight is **6/4**, correcting
  its previous engine 7/4. Medi-craft sight is **5/3** and both healers use
  aircraft damage class **2**.
- Engine `detected_by` stores that mask; visibility requires detector coverage
  for enemy mines. Ordinary friendly ownership is retained. Coverage resets
  each sight pass. Dead detectors lose the flag alongside combat/movement.
  Ground sight pruning and shared allied masks use the existing sight code.

### Confirmed launch placement, quantization and scatter

`0x423d00` extracts up to eight FIN channel-7 launch records, queried by common
fire `0x412174`. X is multiplied by 8 and Y by -8 in native 8.8 cells: with
32 px cells, the engine conversion is point pixels times 2048 in 16.16 cells.
Preceding FIN time is accumulated and `0x43ddae` multiplies the resulting wait
by four. Waiting projectiles do not advance position or projectile animation.

For **BARRFIREA0**, FIN frames 89..96 contain a channel-7 record at frame 90,
with label `BARRDIE10`, X 0, Y -19. This is an authored launch record, not a
reason to substitute a guessed muzzle point. Preceding raw time 0 loads as
2 native ticks; waiting time is **8**, position offset **(0,+19 px)** in the
bottom-up world. Fire is now started at Barrager attack-state entry so this
pending-projectile delay is not added after the old ATK3 trigger. BARR and ATRIL
FIN records are loaded with the level and freed by `P_FreeLevel`; no separate
projectile pool or lifetime owner is added. Procedural test levels without
native FINs use the native no-attachment zero-offset case.

**Timing correction retained:** raw loader instructions near `0x42356b` use
`((raw ? raw : 15)+3)*15/100`. A misleading intermediate multiplication was
previously read as 19; the saved value subtracted after the shift is five times
the input, giving 15. Do not restore the superseded 19/100 hypothesis.

`0x43d930` computes native heading using an integer ratio and atan table;
`0x411614` divides by 32 to obtain one of 256 headings. The quarter-sine table
at `0x4746ac` has scale 2048; atan words start at `0x4756ae` (not the low word
at `0x4756ac`). The committed `p_weapon_data.h` contains the required 65 sine
samples and 257 atan entries, extracted once as C literals. Fire's velocity
at `0x412420..0x412452` truncates native 8.8 components; duration at
`0x412478..0x4124c8` divides signed displacement by the dominant velocity
component (ties use Y). Example: delta `(4,2)` cells and speed 60 gives heading
18, velocity `(54,25)` in 8.8 cells/tick and duration **18**. It is not Euclidean
normalization followed by distance/step. The arc port truncates stored height
to 8.8 after sampling the established 17-entry curve.

BOOMSTAT loader `0x43813f..0x43816d` turns each scatter percentage into
`percent*256/100`. The artillery 3x3 aim weights `3,10,3 / 10,48,10 / 3,10,3`
become `7,25,7 / 25,122,25 / 7,25,7`, totaling **250**. Fire
`0x41237c..0x4123df` subtracts these from one random byte in row-major order.
**Confirmed edge case:** bytes 250..255 exhaust both loops with row=column=3,
so the aim offset is **(+2,+2)**. Clamping this to the center or last entry
would differ from the executable. Center-only bomb/mine rows still consume
one random byte. The common attack-animation selection also consumes a random
value even with one animation variant. Other unported native RNG consumers
mean full retail random-stream equivalence is **not certified**.

Source object `+0xd6` can force center aim; the field's complete meaning and
command path remain **unknown**, so no guessed user control was added. The
native range-limiting branch compares squared velocity components against
`range*range*65536` and reduces a local duration by 95 percent if it takes the
limit path. It cannot trigger for the presently supported speed <=60, range
>=1 native weapons; it is recorded but not ported as a general weapon feature.

### Confirmed blast occupancy and bomber presentation

Blast `0x43e150` resolves a ground occupant per weighted cell, with buried-layer
fallback only when that cell has no ground occupant. It does not damage every
mobj drawn in the square. Reservation follows the next path cell (`0x414f8b`
claims destination, `0x4117fc` releases origin). `DC_Occupant` now shares that
reservation rule with pathing; missiles/effects are not occupants. The engine
still resolves occupants through stable thinker-owned mobjs rather than owning
another object pool. Native multi-cell building representation and tower
projectile direct-hit bounds remain separate fidelity work.

The old mine regression stacked multiple ground units in one cell, which is
not a legal native occupancy arrangement. The corrected fixture has a buried
mine at (10.5,10.5), an enemy at (11.25,10.5), and no overlapping friendly ground
unit. Its self-cell has 90% weight: the three mine HP results are **495,190,0**,
not the old **494,188,0** values produced by firing from an overlapping fixture.
The existing 300 HP charge cost, clamp and friendly-owner splash attenuation
remain; damaged mines can still have fewer than three surviving discharges.

Bomber weapon selection and 10/10/30 burst delays are implemented in ordinary
missile/actor thinkers. Base SPAK has no global BULLET label and remains
invisible during flight; it detonates into complete SMAY FIN frames 0..12.
Weapons 44/45 resolve global **SPIKEBULLET0** in SCGM.FIN, including Ortu.
The implementation does not invent a SPIKE.FIN or race-specific EGG alias.
SCGM logical frames 132..135 are those complete projectile FIN frames.
SMAY logical frames 13..25 total 51 engine tics (26 native ticks).

The fixed-point bomb factors are `17,64,0,20,64,115,12,64,0,12`.
Base damage 100 against unarmored class-0 infantry gives **6 HP per bomb**,
center cell only; a three-event sequence gives 18, after flight. Osprey maximum
HP now agrees with the authored 800 in both actor defaults and scenario use.
Zero-factor recipients are rejected during projectile target acquisition.
Native turn-rate fields 5 for artillery and 10 for these aircraft are converted
to the engine's 30 Hz angle step. Exact retail state polling/first-shot latency
and the movement/attack interaction remain **incomplete**.

### Confirmed scenario upgrades and purchase data

SCN loading `0x41ad91..0x41ade9` reads eight five-column rows following `%City`.
Columns three and four are weapon and armor levels. Mapping `0x419bc0` gives
human native types `{0,2,3,6,43,5,1,4}` and alien
`{8,10,11,14,44,13,9,12}`. The implementation retains tiers 0..2 by native type
and owner in the active level and includes them in the deterministic checksum.
HUMAN03 is a useful fixture: owner 1 has weapon/armor 1 for every human row;
owner 2 has Ortu weapon 1, armor 0. Owner 0's rows are zero.

The upgrade command routine begins at **0x41b698** (the early discovery dump
missed this boundary; a decompile starting at 0x41b6c0 is misleading).
Kind 0 selects weapon bytes at `0x4ec8b0`; kind 1 selects defense bytes at
`0x4ec8b8`, indexed by `type*0x118+owner`. Writes occur at `0x41b79e` and
`0x41b761`, followed by UI rebuild `0x434920`. The routine distinguishes a
repeated tier from a new tier in owner counters `+0xbac`/`+0xbb0` and accounts
for `tier*1000`. The whole retail menu/queue lifecycle is not thereby proven.

DEPEND rows **63..66** (Osprey), **75..78** (Barrager), **45..48** (Ortu), and
**49..52** (Atril) define two weapon and two armor upgrades each. Tier costs
are 1000 and 2000, and second tiers require the corresponding first-tier row.
Native UI IDs/icons are read from MAINE in the regression tests; prerequisite
rows are read independently from DEPEND.TXT. The game authors these as C
products, not runtime balance-table extraction. Selecting the existing science
module exposes them in the sidebar and a deterministic build command applies
the purchased tier immediately. **Engine integration/inferred:** science-module
selection is a usable route into the existing UI, not a claim that the complete
retail research interaction or purchase scheduling has been reproduced.

Artillery range is 12/14/16 by weapon level. Barrager retains ROF 75; upgraded
Atril uses **150**, rather than copying Barrager's rate. Bomber damage becomes
100/125/150. Defense fields `+0x24/+0x28/+0x2c` hold factors: defenses
100/125/150 give `256/204/170`; 100/120/140 give `256/213/182`.
Damage applies these **after** class and impact truncation: a pre-defense
187 becomes **149** at tier 1 and **124** at tier 2 for the first family.
Defense is also applied to the existing immediate attack fallback, so bought
armor works against its attacks; that fallback's weapon-class/daylight accuracy
for other unit families is not certified by this task. Factors are currently
authored for the audited units and Trooper; the remaining roster needs its own
weapon/defense pass. Purchased tiers are owner-specific, require prerequisites
and funds, cannot be rebought for another charge, and create no training queue.

### Disproven assumptions and remaining boundaries

- **Correction to the audit:** “mine retraction incomplete” implied a verified
  feature. ENGI text establishes burial, concealment and three charges; this
  investigation has not established a native retract command or FIN sequence.
  Retraction remains **unknown**; reversing DEPLOY would be invention.
- Retail text also describes a city deployment exclusion. The controlling
  function and exact radius remain **unknown**, so no guessed radius is added.
- The current 50 px aircraft altitude policy is preserved. It is not proof of
  the correct conversion of retail spawn Z=600. Exact movement speed conversion,
  crash descent/corpse altitude and death facing remain **unknown/incomplete**.
- No permanent napalm, EGG substitution, or extra hover sine wave is inferred
  from encyclopedia prose or available sprite names.
- Healers, missiles and impact visuals remain ordinary mobjs in the shared
  Doom thinker lifecycle; FIN resources and upgrade state have the level as
  their sole owner. No renderer-native callbacks or effect pools were added.

### Additional asset provenance and reproduction

| Input under data/DCOLONY | SHA-256 |
|---|---|
| ANIMATE/SMAY.FIN | 68e7aaf1585837b01179a77e5d61cffa6dc8254d5c0607e447f9adffc8d1b3e4 |
| SPRITES/SMAY.SPR | 6c3ab23854931927ced1570aae6f1a446be2516b08a861ddff69a3245ca2d63a |
| GAMESTAT/DEPEND.TXT | 9e5e5251d5196677aa96b690413ccf15b601b5e9a00892d393fc260798efc67d |

The earlier table fingerprints BARR, ATRIL and SCGM FINs. Reproduce the static
reads with the same local executable (missing import-SDB warnings are harmless):

```sh
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x412f74' -c 'pdf @ 0x412f74' -c 'af @ 0x418394' -c 'pdf @ 0x418394' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x441d54' -c 'pdf @ 0x441d54' -c 'pd 32 @ 0x446158' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x423d00' -c 'pdf @ 0x423d00' -c 'pd 30 @ 0x42356b' -c 'af @ 0x43d930' -c 'pdf @ 0x43d930' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x412174' -c 'pdf @ 0x412174' -c 'pd 40 @ 0x43813f' -c q data/DCOLONY/DC.EXE
r2 -q -e bin.cache=true -e scr.color=false -c 'af @ 0x41b698' -c 'pdf @ 0x41b698' -c 'pd 32 @ 0x41ad91' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=false -c 'pxh 4098 @ 0x4746ac' -c 'pxh 514 @ 0x4756ae' -c q data/DCOLONY/DC.EXE
build/dc_info_conv --labels data/DCOLONY/ANIMATE/BARR.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/ATRIL.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/SMAY.FIN
```

The data section maps VA `0x46d000` to file offset `0x6aa00`. To reproduce the
committed trig literals with a C extractor, seek to
`VA-0x46d000+0x6aa00`, read two little-endian bytes, and print their unsigned
16-bit value. Sine sample `i=0..64` is at `0x4746ac+i*64`; atan entry `i=0..256`
is at `0x4756ae+i*2`. Do not regenerate using host floating-point `sin`/`atan`,
which need not reproduce retail truncation.

Focused behavioral commands:

```sh
make build/bin/tests/dark-colony/test_aircraft_combat build/bin/tests/dark-colony/test_support_combat build/bin/tests/dark-colony/test_alien_production
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_aircraft_combat
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_support_combat
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_alien_production
env SDL_VIDEODRIVER=dummy make test-dark-colony test-layout
make
make tags
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --screenshot /private/tmp/dc-combat.bmp
```

The projectile tests use legal per-layer occupancy; support tests assert the
native numeric launch vector, FIN muzzle wait, reservation-based blast, repair
selection/recharge and detector coverage loss. FIN tests compare complete SMAY
and SPIKE pixels/timing; production tests independently validate native data and
exercise real sidebar purchases for both factions and HUMAN03 starting tiers.

Verification outcome: `make` built all four games; all **44 Dark Colony test
executables** passed after the combat/path changes. Dark Reign and 7th Legion
suites, model commands, sprite layout and native loader fixtures passed.
`test_alien_production` was rerun after adding research-sidebar captures and
passed, including HUMAN03 tiers. `make tags` and `git diff --check` completed.
The Dark Colony smoke check loaded HUMAN01 with 34 units and 1,382 terrain
tiles. Startup and both faction research sidebars were captured and visually
inspected; the sidebar-only test intentionally leaves the world canvas black.
These captures establish UI integration, not visual equivalence to retail play.

The repository-wide `make test` is **not green**: KKnD `test_combat`,
`test_playable` and `test_production` fail. A separate clean `git archive` of
pre-implementation commit `a3492f6` reproduced all three exact failures (combat
sprite/frame assertion; two stale empty-production expectations), confirming
they predate this patch. They were not changed as part of Dark Colony work.
An initial aggregate run also encountered an incompatible `/usr/local/bin/cmp`;
rerunning with `/usr/bin` ahead of it resolved that tool error. The existing
signedness warning in `test_dropship.c` and intentional malformed-PTH diagnostic
are unrelated to these changes. No temporary combat diagnostic logging remains.

## Sidebar purchases, tabs and research audit (2026-09-30)

Executable examined: retail `DC.EXE`, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
This worktree's data subset lacks the executable; the inspected copy was
`/Users/igor/Developer/open-rts/data/DCOLONY/DC.EXE`. Its cached decompilation
is under that checkout's `reverse/dc-exe-r2ghidra/`. Instruction checks below
use the executable itself, not decompiler register/type guesses.

Native asset fingerprints:

| Asset | SHA-256 |
| --- | --- |
| INTRFACE/MAINE | 49c9f36817fbc3edbddbb8abc6e852cbc5677022d05464a55138a681d93ee718 |
| GAMESTAT/DEPEND.TXT | 1348daef307f7577d12c58c0e90067990596dda2f93d263ac52df9b9985ff314 |
| PALETTE.RMP | 7b0fa7f515db2d5de1f13738d4d314047a66d56d9af86b9bd68d5075d35ca3b4 |
| GAMESTAT/WEAPSTAT.TXT | 83f33375f74cdb1d908c489c0d3964d6c14fcf2fd734a5e40535fcf8c8e08122 |

### Confirmed purchase and tab dispatch

`0x43001c` dispatches native widget events. Left count event 4 checks fifty
at `0x430075`; class lookups at `0x43007c` and `0x430087` restrict buildings
(class 0) and research (class 2) to one selected purchase. Money is checked
and subtracted at `0x4300ab..0x4300bc` from the player's `+0xbac` account.
Right count event 5 decreases the count and refunds its cost at `0x430109`.
`0x434d90` reads cost from `0x4e1d78 + row*0x34`; `0x434edc` reads class from
`0x4e1d80 + row*0x34`; `0x434e48` maps the control ID to the dependency row.

**Disproven:** clicking a product immediately starts production. Count
controls reserve money first. Build control 19 calls `0x434c64`, which walks
DEPEND rows 0..109, submits enabled nonzero counts and clears those counts.
It dispatches buildings through `0x40bbbc`, units through `0x40bbe8` and
research through `0x40bc14`. `0x434920` rebuilds dependency availability:
state 0 hides purchased rows, state 1 enables a row, state 2 disables it for
prerequisites/busy state. Selecting a Science Pod is not the research-tab
switch.

`0x434bcc` resolves the presentation ambiguity: it first switches every
active DEPEND control off through `0x422028`, then switches on only rows with
state 1 (`0x434c24..0x434c37`). **Disproven:** state 2 means a visible gray
product button. Both unmet-prerequisite and already-purchased rows are absent
from the visible product list, although their internal reasons differ.

The table at `0x474634` has human groups `{84,96,65,153}` and alien groups
`{53,61,65,153}`. Controls 0/1/2 select building/research/options; control 151
selects the race's fourth, allies group. Selecting a unit on tab 0 exposes
command group 40. MAINE authors the tab hit rectangles at `(518,92,40,20)`,
`(557,92,41,20)`, `(598,92,40,20)` and title pictures 77/78/79 at
`(521,96,110,12)`. Build is `(516,422,86,27)`.

The implementation keeps reservation and submitted quantities in the active
level, separately for each owner and DEPEND row. Commands carry the owner
through the existing tic command path. Submitted mixed unit types wait until
their producer can accept them; reserved money is not charged again. This
waiting representation is an engine implementation choice, not a claim that
retail uses the same C queue representation. Single building/research orders
cannot accumulate duplicate submitted reservations. Producer destruction and
native queue cancellation/refund behavior still require further tracing.

### Confirmed research rows and combat consequences

DEPEND contains 24 research rows per race, four rows for each of six types:
weapon 1/2 and armor 1/2. Human group starts/types are
`{59,0},{63,5},{67,2},{71,41},{75,3},{79,4}`; alien groups are
`{30,8},{37,42},{41,10},{45,13},{49,11},{53,12}`. Costs, controls, icon frames
and prerequisites are authored as C literals from DEPEND and MAINE. The old
sixteen-row implementation covered only Osprey, Barrager, Ortu and Atril.
Purchased weapon/armor bytes are owner indexed at native type `+0x18/+0x20`
(`0x4ec8b0/0x4ec8b8`), and subsequent dependency rows read those tiers.

Additional WEAPSTAT primary damage triples are Trooper/Gray/Reaper/Sy-Demon
`100/125/150`, S.A.R.G.E. `200/250/250`, Gorrem `200/250/300`. Primary ranges
are respectively `4/4/2/1/8/9`, with native firing intervals 15 ticks except
Gorrem's 30. These are now authored in the C actor definitions; runtime unit
spawning does not read the extracted balance table. All these research
families use defense multipliers `256/204/170`, derived by integer division
from native defense values `100/125/150`. S.A.R.G.E.'s second weapon tier
does not increase primary damage again; its secondary Napalm behavior is a
separate path, not a reason to invent a third primary damage value.

### Confirmed controls, palette states and waypoint collection

MAINE commands are 150 Stop, 33 Move Only, 35 Move & Attack and 36 Waypoints.
Their native rectangles have X=518, width=59, height=41 and Y=112/153/194/235.
Primary abilities share Y=276: 37 Deploy, 138 Heal, 139 Turret, 140 Mine,
141 Inspire, 142 Steal. Secondary abilities share Y=317: 143 Second Attack,
144 Napalm, 145 Disease, 146 Ground Attack, 197 Drop Ship, 198 Saucer.

`0x4333b4`, specifically `0x4335ec..0x433685`, aggregates selected objects'
type `+0x104/+0x108` capability fields. Low six bits choose the ability;
primary bit 0x80 requires charge 255 unless bit 0x40 allows charge greater
than 32. Secondary bit 0x80 requires 255. Mixed primary abilities choose
enum 7; mixed secondary abilities choose enum 5. Tables `0x433310/0x433330`
map primary enums 1..7 to `{138,139,140,141,142,142,37}` and secondary enums
1..6 to `{144,145,146,197,143,198}`.

**Disproven:** the second number `-24` on these check/push/count records is an
alternate SPR frame. A negative value selects brightness, as in the already
traced menu widgets. MAINE specifies pushed/highlight increments of 4.
Normal intensity is 16; remap is 7. MAINBUT uses native PALETTE.RMP's 256
indexed maps, with `(intensity*8+remap)`, not gameplay team translations.
Controls draw native cell dimensions/displacement at their authored origin;
cropping transparent pixels and scaling to the control box is unnecessary.

KEYS.TXT provides S/M/A/W, Space Build, Enter Deploy/finish waypoints and T
Pause. The mode checkboxes change sidebar input byte `+0x46a7`. The current
engine also records the selected actors' move-only mode so deterministic
orders and automatic target acquisition respect it; this is an adaptation,
not evidence of a retail per-object mode field.

`0x40924c` and `0x4097f8` collect waypoint points locally until Enter/right
finish, a repeated first/last point, or a further click after seven points.
They do not start movement on the first point. The implementation collects
first and then emits the existing route commands. A network route currently
uses consecutive commands rather than retail's one route packet.
Minimap conversion in `0x4097f8` is
`width*((mouseX-519)*2+1)/192`,
`height*((90-mouseY)*2+1)/168`, in native 8.8 units with bottom-up Y.

### Additional confirmed dispatch and remaining work

Primary control dispatch calls `0x408fa0`, which sends packet 0x1a with the
player byte and no destination. The packet dispatcher `0x41c92c` uses the
28-entry table `0x474374`; slot 26 is `0x41bbc4`. It marks selected capable
objects `+0x36=1,+0x37=13`. The order table `0x4742ac` maps 13 to `0x41593c`;
that starts the native ability animation and stack state 13, with value 50.
Ticker `0x41840c` invokes stack table `0x474304`; stack 13 is `0x416cc4`.
That routine dispatches transforms, artifact special cases and charged
abilities. Thus Inspire/Steal are not ordinary targeted attacks.

`0x416320` consumes charge and scans around its source (radius counter 0..10,
tangent counter -20..20, four edge cases, air before ground), selecting same
owner weapon-bearing objects without their own charged ability. It sets
object `+0xd6=(random&15)+20` and source ID at `+0xd8`, stopping at its type's
`+0x100` count. `0x41840c` decrements `+0xd6` every 16 native ticks.
`0x412174` consumes the scatter random byte even when `+0xd6` is nonzero,
but then selects the center scatter cell. **Disproven:** this is an
unconditional attack-damage multiplier. The meaning of every command labeled
Steal still needs type-by-type tracing: `0x41698c`, reached by native type 66,
clones four objects and uses stack 16; interpreting that routine as stealing
money from its label would be wrong.

Secondary packet 0x1b uses `0x41bc88`: it reads destination X/Y, sets `+0xc6`,
marks order 18 and writes object `+0xa6/+0xa8`. Order table slot 18 points to
`0x417080`. Artillery selects its upgraded primary weapon there; other types
select native type `+0x110` secondary weapon. Range is checked before moving
toward the point, then stack 18 (`0x4171e0`) handles the actual attack.
The complete secondary effects and charged primary effects remain unported.
The current sidebar's pending secondary target state is not native parity.

Options group 65 contains 62 Quit, 63 Save, 64 Options, 151 Allies, 196 Pause,
202 Objectives. Dispatcher destinations are `0x42f928`, `0x42f528`,
`0x42fc70`, the race's fourth group, `0x409970`, and `0x42f858` respectively.
Quit/Options currently open the engine control panel, Pause works, and Save,
Allies and Objectives still require their native dialogs/behavior. LOPTE
and LOBJE author popup rectangles `(112,128,308,240)` and
`(112,96,304,272)`. This audit does **not** claim complete HUD fidelity.

Reproduce instruction checks with `r2 -q -e bin.cache=true -c
'af @ 0x43001c; pdf @ 0x43001c; pxw 112 @ 0x474374' data/DCOLONY/DC.EXE`.
Focused checks are `test_hud`, `test_alien_production`,
`test_barracks_production`, `test_support_combat` and `test_network`, all with
`SDL_VIDEODRIVER=dummy`. Purchase diagnostic logging was used during the
audit and removed after verification.

Network verification also exposed an unrelated existing transport omission:
the encoder discarded `ticcmd.position.z`, although setup uses it for game
speed. Temporary diagnostics showed identical signatures/version/player
counts and speed `0/1`. Encoding all three components corrects that loss;
both setup and session protocol versions are now 2. This is engine protocol
work, not reverse engineering of Dark Colony's network format.

Verification uses the full main-checkout native data for the aggregate suite:
this worktree omits MAP files used by the unchanged menu map browser and the
Dark Reign default smoke scenario. The rebuilt worktree binaries pass the
complete Dark Colony test suite against the full data, the sprite layout
check, all eleven UDP modes (including mixed races/loss/duplication), and
Dark Colony/Dark Reign/7th Legion smoke checks. The macOS network test children
also needed to avoid `SDL_Quit` before `_exit`: diagnostics showed every child
at tic 550 after freeing its level, blocked while trying to join SDL's timer
thread inherited across `fork`. The parent still performs normal SDL shutdown.

### Native quit confirmation and further options evidence

**Confirmed** against the same executable fingerprint above: dispatcher
`0x43001c` sends control 62 to `0x42f928`, which opens `INTRFACE/LQCE`.
The script's four-value size is the popup rectangle `(112,160,304,176)`,
while its controls remain in the full 640 by 480 coordinate space.
Controls 56 and 57 at `(344,220,32,32)` and `(344,268,32,32)` mean quit
and continue respectively. `POPP.SPR`, `MFONTO7.SPR`, and the shared
`PALETTE.GIF`/`PALETTE.RMP` supply its native presentation. The implementation
now opens this dialog over the game, accepts continue/Escape, and quits only
on its confirmation control. The menu test exercises cancel, Escape, and
confirmation and renders `/private/tmp/dc-menu-quit.bmp` for inspection.

**Confirmed** options behavior, not yet implemented: `0x42fc70` initializes
LOPTE's speed from `(6600 / native_tick_interval) / 10 * 10`; `0x42fa38`
handles speed decrement/increment controls 40/41 in steps of 10, bounded
10 through 200 percent. Sound controls 42/43 and CD controls 67/68 change
levels in steps of one, bounded zero through ten; preview changes call the
sound interface immediately. Detail controls 44/45 select zero through two,
shown as LOW/MED/HIGH by `0x42f97c`. Control 56 confirms and stores the
values, converting speed back to `6600 / percentage`; control 55 cancels.
This disproves the tempting interpretation that the cross and check controls
55/56 mean confirm/cancel in ascending order. **Intermediate implementation,
superseded by the native sidebar section below:** the HUD Options button opens
LOPTE (`DC_OpenOptionsDialog`): sound level N sets `snd_volume` to 10N percent
and is heard at once, the speed is stored as `game_speed` (the tic clock stays
continuous across the change) and its arrows are disabled in a netgame, where
peers agreed on the speed at session start. There is no CD audio or detail
level in the port, so those two values are kept but have no effect. Save,
objectives, alliance controls, and the remaining ability dispatch also remain
incomplete; native availability and visuals alone do not establish parity.

Reproduce the options evidence with `r2 -q -e bin.cache=true -c
'af @ 0x42fa38; pdf @ 0x42fa38; af @ 0x42f97c; pdf @ 0x42f97c' DC.EXE`
and compare the original `INTRFACE/LOPTE` and `INTRFACE/LQCE` scripts.

## Shared route ownership follow-up (2026-09-30)

The completed sidebar work in `05f753d` has been integrated with DR PATHS.
The earlier per-game `dc_waypoints_t`, AI traversal loop and consecutive
TC_WAYPOINT submission are superseded: `mobj_t.waypoints`, the ordinary shared
thinker and one atomic TC_PATH own route storage, progression and dispatch.
DC's eight-point capacity, loop patrols and existing sidebar completion controls
are preserved. Shared tests cover traversal/ownership/cancellation; DC's native
HUD and Petrovent guard tests cover the preserved gameplay interaction. This
is an engine ownership/command change, not new DC.EXE evidence.
## Engine item-table presentation (2026-10-01)

This changes engine ownership, not the native rules documented below. The
`INTRFACE/*E` controls and MAINE HUD now populate `menuitem_t` arrays directly;
there is no second runtime control array. Native FIN ranges, per-frame timing,
button brightness and script links retain their existing evidence. Generic
frame stepping, list selection, scrollbar dragging, radio groups, text input,
hover and click dispatch belong to `hud/m_menu.c`. FIN composition and the
banim entrance order remain game procedures.

**Requested engine behavior:** text fields draw a caret, story/briefing prose
scrolls in a fixed clip box, and unaffordable HUD products dim their existing
pixels instead of filling their rectangle black. The previous indexed fill
with `0x69000000` was opaque; the new light of 9/16 approximates its intended
retained brightness `(255 - 105) / 255`. This is presentation behavior, not
confirmed retail behavior. The executable's harvesting and SHUF unknowns
are unaffected.

Reproduce with `SDL_VIDEODRIVER=dummy` and the `test_menu`, `test_hud` and
shared `test_menu_items` binaries. The LAN portion of `test_menu` requires
permission to open local UDP sockets. No new executable investigation was
needed for the ownership conversion.

## Multiplayer menu assets and LAN session entry (2026-09-30)

**Confirmed native asset data:** `INTRFACE/NETOPTE` defines TCP/IP control 0,
IPX/modem/serial controls 1–3, server control 4 at `(454,377,178,24)`, connect
control 5 at `(454,409,178,24)`, and main-menu control 6 at
`(454,441,178,24)`. Its background is `NET.GIF`, with `KNOBE.SPR`, MFONTO5,
and the `NET.DAT` animation list (KNOBE, NET, NETD FINs).

`IPXNAMEE` provides a 24-character session-name field (control 1), NAME.GIF,
and OK control 0. `DPLAYSE` provides the session browser: list 0 at
`(122,104,388,252)`, scrollbar 1 at `(532,139,10,186)`, arrows 2/3, MENU 4,
OK 5, title 6, REFRESH 17, and native green selection background. Its LOADG
animation list owns KNOBE, CHOA, ENCA and SERA. `GETSVRE` provides address
field 3 at `(174,62)` with 35 character columns, CONNECT 0, MENU 1, and
label field 5 initialized through `init 3` to the IP ADDRESS message. It
declares three fonts (MFONTO2, MFONTO5, MFONTO8); the old two-font decoder
cannot load that script. SERVER.DAT lists KNOBE, SERA, MWIN and CHOA.

**Implementation consequence:** reuse these scripts and their native GIF,
SPR, FIN and RMP ownership through the existing M_* lifecycle. Decode text
`init` messages and all three declared fonts. MULTIE supplies host map and
player-slot selection. The ADDRESS button uses DPLAYSE's vacant interval
between REFRESH and MENU, deriving its rectangle from the existing buttons.
Only TCP/IP LAN is offered. Session names, two to four contiguous human
slots, and the native map are configurable. Native scenarios supply races,
colors, teams and game settings; their unused configuration controls are
hidden so they cannot imply settings that are not sent to other players.

**Confirmed catalog defect / disproven assumption:** this retail installation
has `SCENARIO/MPLAYER/*.SCN` and `*.MTG`, without `*.MAP`. The old menu
catalog checked only for physical MAP files and therefore displayed no maps.
The existing `map_file_load` resolves logical MAP paths to MTG. Catalog
validation now checks both files while retaining the same logical MAP path
used by existing callers and network tests. Reproduce with
`ls data/DCOLONY/SCENARIO/MPLAYER` and the menu regression below. Temporary
menu diagnostics showed screen 4 parsing successfully but `maps=0`; they
were removed after verification.

**Explicit engine behavior, not a retail protocol finding:** LAN discovery
and joining reuse open-rts's UDP host relay and Doom tic transport. Discovery
adds version-3 session packet types DISCOVER=5 and OFFER=6. Offers contain
the game ID, session name, map, occupied/capacity bytes and a 64-bit session
identity, encoded explicitly in network byte order. The identity deduplicates
offers arriving through multiple host interfaces while retaining the first
reachable endpoint. Broadcast queries use UDP 5029 every second; browser
offers expire after three seconds. These are engine network timings, not
DC.EXE animation constants. Pending joins retry at the existing 250 ms
cadence, expire after five seconds without retries, and release their slot
on LEAVE=7. Host cancellation rejects waiting clients. Menu polling remains
nonblocking and the match loads when every reserved slot is occupied.

A menu session belongs to the next level: the driver pauses the old world's
tic transport while it waits, preserves the new socket during old-level
teardown, and consumes the session at `I_StartNetGame`. Campaign/skirmish
requests retain their existing path. The map is distributed before loading;
normal initial-state checks and lock-step simulation still follow.

**Unknown:** DC.EXE's DirectPlay discovery, lobby chat, ready-message and
race/configuration synchronization procedures. Existing main-menu evidence
confirms multiplayer dispatch to `0x405770`; no new executable instructions
were interpreted. The report's existing DC.EXE fingerprint remains applicable.
This implementation does not claim interoperability with retail DirectPlay.

Native script/list SHA-256 fingerprints:

| Asset | SHA-256 |
|---|---|
| NETOPTE | `54a8c9078f025cf22d7fd71be34602b17773af19ed0ea59046d38c2c578e82c1` |
| IPXNAMEE | `5a7a420a402d7a7069bd9f28099810b29cb706406d08f97db9942751c9e9b161` |
| DPLAYSE | `16475ba49eff1d7810e7ea7927a220dede1e58a9094540ba4a6c773647743baa` |
| GETSVRE | `9e90d5953d50b5025201b35cb6ac171ae9d0c8993f4b1f12f7aeb92342beccc9` |
| NET.DAT | `17c2196fc48f10954c12f4ff31fd220b4560111b1c6f4719d86cf93d72e40bd7` |
| SERVER.DAT | `3fc77c9e89513459bf5cf838c4325b3b414651d35a8a9acff49ad1987562006a` |

Reproduce with `make build/bin/tests/dark-colony/test_menu
build/bin/test_network`, then run both tests with `SDL_VIDEODRIVER=dummy`;
`test_network --lan` isolates discovery/cancellation, while the complete
network suite also checks four-player play, native starting forces, mixed
faction production, loss/reordering, setup mismatch and desync detection.
The menu test writes `/private/tmp/dc-menu-network.bmp`, session-name,
lan-setup, lan-wait, lan-browser, lan-address and lan-found screenshots.
Its real host subprocess verifies that selecting a discovered row reaches
`SCENARIO/MPLAYER/D2PLAY01.MAP`, player 2/2, without loading a level in the
menu responder. The LAN suite then runs that native map through the menu
session API for 90 matching simulation tics, verifies both factions' starting
bases and Barracks/War Hive construction, and confirms 1500 to 500 resource
deductions for each player. No downloaded assets or external sources were used.

## Retail game speed setting and the port default (2026-09-30)

**Confirmed:** the only retail speed control is the in-game Options dialog
`INTRFACE/LOPTE` (label 2 "GAME SPEED", value text 46, controls 40/41).
`0x42fc70` initializes the displayed value as `(6600 / level+0x970) / 10 * 10`
and `0x42fa38` steps it by 10 within 10..200. Confirm (control 56) stores
`6600 / percentage` back into `level+0x970`, the millisecond interval that
`0x41cb5a–0x41cbc5` consumes before each world tick. Level initialization at
`0x41a728` writes 66, so the retail default is 100 percent and the maximum is
200 percent (33 ms per native tick). LOW/MEDIUM/HIGH (texts 10..12) belong to
GAME DETAIL, not speed.

**Confirmed no persistence:** DC.EXE imports no registry or profile API
(`RegisterClassA` is the only `Reg*` import; no `GetPrivateProfile*`), carries
no `.ini`/`.cfg` strings, and the confirmed values live on the interface object
(`+0x4690..+0x4698`) and the level. Every launch therefore starts at 100
percent; `MSREG.INI` is the installer's registration file and `FULL` is the
install-type marker, neither holds options.

**Port:** `game_speed` uses the retail percent unit, 10..200, with 100 as the
engine default because `WORLD_CLOCK_MS` of 66 already reproduces retail 100
percent. `gameinfo_t.game_speed` declares a per-game default that `d_main.c`
applies before parsing `--speed <10..200>`, so the flag still overrides it.
Dark Colony sets 150. The percentage scales only the tic clock; the
simulation and its consistency hash are identical at every speed
(`--net-check 120` reports `30c2b9e2` at 100, 150 and 200). `tests/shared/test_game_speed.c` checks each game's default.

## Retail movement speed (2026-09-30)

**Confirmed:** the GAMESTAT loader (`0x4385f8`) stores the Speed column unscaled
at type `+0x0c` (`0x4ec88c`, stride `0x118`); Turn is `+0x08`. Move setup
`0x4117fc` computes the step count `distance / speed` and a per-step vector
`(sin, cos) * speed >> 11` in 8.8 units (256 = one cell). The step action
`0x411a30` applies one step, decrements the count and returns 0, which ends the
object's turn in the `ticker.c` dispatch loop (`0x41863e`). The world tick runs
once per `level+0x970` = 66 ms at 100 percent. A Trooper (25) therefore moves
25/256 cell per 66 ms, about 1.48 cells/s, regardless of diagonal or axial
heading. No other speed modifier was found.

**Port:** `DC_SPEED(raw)` in `games/dark-colony/g_game.c` uses this conversion
for all GAMESTAT-derived speeds; the previous `raw/32` (0.78 cells/s for a
Trooper) was about 1.9x too slow. Game speed stays at the retail 100 percent.

## State runs replace per-frame state rows (2026-10-01)

**Port, not new retail evidence:** `state_t` rows became runs of consecutive
frames (`frame`, `count`, optional `TICS(...)` per-frame durations); see
[STATE_ARCHITECTURE_AUDIT.md](STATE_ARCHITECTURE_AUDIT.md#state-runs-2026-10-01).
Dark Colony's 3,574 per-frame rows are 396 rows authored directly in
`games/dark-colony/info.c`. `games/dark-colony/animate/*.inc`,
`tools/dc_states.txt` and `tools/dc_info_gen.c` are removed; earlier sections
that name them, `make dark-colony-states`, or numbered intermediate states
such as `S_TRSC_RUN3` describe the previous layout. The removed generator no
longer reproduced the checked-in tables (4,306 states against 3,574), so the
tables themselves were the source of truth.

**Preserved:** every frame, duration, action, group and transition. Expanding
the new rows reproduces the old table exactly, and per-tic simulation traces
(object id, type, position, HP, sprite, frame, tics, angle) of HUMAN01,
HUMAN02, ALIEN01 and two- and four-AI skirmishes are identical before and
after. State IDs are renumbered and intermediate names are gone; a frame
inside a run is `(state, mobjcore_t.state_frame)`. The building damage
sequences hold one state each instead of a first/last pair, and blood enters
its row at frame 1 through `P_SetMobjStateFrame`.

## Unit production time and exo income (2026-10-01)

**Confirmed: no build timer.** City ticker `0x413620` decrements the queue
countdown at team `+0x10c` (`0x4136f9..0x413707`); its only other writes reset
it to zero (`0x41ae07`, `0x44187f`). The 119 stored at `0x41392a` is the
unit-cap message timer `+0xe2c`, not a delay. A queued unit starts its type's
`+0x98` release (`<sprite>BUILDSTAND`/`BUILD<even facing>`, `0x438c95`) in
mode 1 and spawns when that ends; without one, `0x413938` spawns at once. The
release lasts one native tick plus `((raw ? raw : 15) + 3) * 15 / 100` ticks for
each later frame, 66 ms each. **Disproven:** the `cost*10 ms` engine policy
(15 s for an Exploiter). From the ANIM.DAT FINs, `EXPLBUILD0` (BURN.FIN, five
raw-zero frames) is 9 ticks, 594 ms; `TRSCBUILD0` is 22, matching the
Barracks release; the longest, `PSYCBUILD0`, is 39 (2.6 s). The literals are in
`G_ModelProductTrainingTimeMs`, and `test_production_release_times`
recomputes them from the FIN files. The Trooper keeps its existing 44-tic
release state as its only delay.

**Confirmed: exo income.** SCN load sets team `+0xe1c` (`game+0x19b4`) to 3
for all eight teams (`0x41ae71`). The world ticker, when `+0x94c & 15` is zero
(`0x418c52`, the same sixteen-tick cadence as the sight pass at `0x418b54`),
adds it directly to `+0xbac` for each team whose city slot 0 entry `+0xbd4`
is set (`0x418c67..0x418c9a`). That slot is the Exo-Ctr / Mind-Hive and is
cleared when it is destroyed (`0x41554a`). Trigger action 12 (`0x43a218`,
jump table `0x43a0ec`) is `exomoney <team> <amount>` and replaces the amount;
HUMAN01.TRO sets 0 for teams 0..4. The add does not go through the AI+
multiplier. `test_exo_income` checks the 3 credits per 16 ticks, the base
requirement and the script override.

## Options and allies screenshot verification (2026-10-01)

Sources: the user's `Screenshot 2026-10-01 at 19.42.00.jpg` (six-button
options column) and `Screenshot 2026-10-01 at 19.42.06.jpg` (allies/player
rows), native `INTRFACE/MAINE`, and current sidebar/menu code. MAINE SHA-256
is `49c9f36817fbc3edbddbb8abc6e852cbc5677022d05464a55138a681d93ee718`.
The previously traced retail executable is still SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`;
this verification reused the dispatch evidence above rather than deriving
new executable behavior.

**Confirmed:** screenshot two is MAINE group 65, reached by tab control 2.
The script names its controls Quit (62), Save Game (63), Options (64),
Allies Menu (151), Pause Button (196), and Objectives (202). A headless
render using the actual UI sprite cache reproduces these six native icons,
their order, and the sidebar chrome. This establishes presentation, not
complete functionality.

| Control | Current port behavior | Verification/remaining gap |
| --- | --- | --- |
| Quit, 62 | Opens native LQCE confirmation | Sidebar click/Escape in `test_hud`; continue/Escape/confirmed exit in `test_menu` |
| Save, 63 | No action | Explicit empty dispatcher case; no save dialog or persistence |
| Options, 64 | Opens the main control panel | Sidebar click/Escape in `test_hud`; native LOPTE settings popup remains absent |
| Allies, 151 | No action | Explicit empty dispatcher case; no transition to the allies group |
| Pause, 196 | Toggles the shared pause command | `test_hud` verifies that model ticks stop and resume |
| Objectives, 202 | No action | Explicit empty dispatcher case; no LOBJE popup |

**Confirmed:** screenshot one's player rows correspond to MAINE group 153.
Its header picture is control 152 at `(518,112,118,42)`. Seven player-row
sets cover controls 154..195, with name fields 157/163/169/175/181/187/193,
checkboxes 156/162/168/174/180/186/192, and right-hand buttons
158/164/170/176/182/188/194. The screenshot does not prove what each
per-player button does. The port's `refresh()` exposes only the three tabs,
products/unit commands and the six options controls. It never exposes group
153, and `load_script()` skips its `in_text` player-name fields. Configured
skirmish teams/alliances passing `test_skirmish` do not establish interactive
allies-menu support. The native per-player dispatch remains unverified here.

**Disproven:** visible native options icons mean the menu is fully working.
Temporary `OPEN_RTS_DEBUG_OPTIONS` logging recorded clicks on 63/151/202
while tab=2, menuactive=0 and paused=0; none opened a screen or changed that
state. Logging and temporary gap assertions were removed after verification.
The rendered sidebar title is also blank: native `in_text` control 79 is
skipped, so the screenshot's `Building Tab` caption is not reproduced.
These missing behaviors were audited, not implemented by this request.

**Superseded by the follow-up below:** the user subsequently requested that
the menus work. Options now opens LOPTE, Save opens LSGE, Objectives opens
LOBJE, and Allies exposes MAINE group 153. The original audit remains here
to distinguish the earlier placeholders from the completed implementation.

Reproduce the working-button checks and native icon capture:

```sh
make build/bin/tests/dark-colony/test_hud
env SDL_VIDEODRIVER=dummy \
  OPEN_RTS_HUD_OPTIONS_SCREENSHOT=/private/tmp/open-rts-dc-options.bmp \
  build/bin/tests/dark-colony/test_hud
```

The screenshot path is optional. The test loads native MAINBUT/CLOC images
through the level UI image cache, verifies sidebar Quit/Options entry and
Escape return, and retains the purchase/research/pause/order checks. The
aggregate suite's first LAN-menu failure was reproduced as `Network socket:
Operation not permitted` by `test_network`; UDP verification requires socket
access outside the restricted sandbox, not a gameplay change.

## Native sidebar dialogs and diplomacy (2026-10-01)

This follow-up implements the screenshot menus after the earlier audit. The
screenshots supplied on 2026-10-01 show MAINE group 65 (six vertical action
buttons) and group 153 (seven other-player slots). They establish appearance,
not hidden behavior. The behavior below is traced from native scripts and
DC.EXE, SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The existing cached r2/r2ghidra full instruction listing was compared against
PE section bytes: 137,889 complete instruction byte strings, zero mismatches;
truncated byte strings were excluded. Addresses below refer to that executable,
not decompiler-inferred types. No external web source was used.

Native source fingerprints (SHA-256):

| File under INTRFACE, unless stated | SHA-256 |
| --- | --- |
| MAINE | 49c9f36817fbc3edbddbb8abc6e852cbc5677022d05464a55138a681d93ee718 |
| LOPTE | c97e345cd10100255f83b9943e54738f0c8eb3eaa42d28611b37a5108e14092f |
| LOBJE | 86b0574f945d341bfa88be00d35d6e3718c01a7929aab6f71bb7055768613845 |
| LSGE | 715cbd0de08d3a295ea4739ea0bc382a9a4acab9f4b9fb91c23a085cd627d494 |
| LOADGE | a639161965783768b5c485549a0a4837b6daccc3d1146f6067d0b1bf12c1339a |
| SOUND/SOUND2.DAT | b4c1b0de870e87fb95884f7210ceb4555bff6935f854e45d7715bf0a2adbdc93 |
| KEYS.TXT (data root) | 1e6686694fc0b1fed86af8cdd0760691ed287bc9eef580e1ae8240529d711abd |

### Confirmed native layout and controls

MAINE group 65 dispatches 62 Quit, 63 Save, 64 Options, 151 Allies, 196 Pause,
and 202 Objectives. KEYS.TXT assigns Q, F11, O, and J respectively to Quit,
Save, Options, and Objectives. The screenshot caption is native `in_text` 79
at (520,404), fifteen characters, using the hovered control's description
index. Options has description 0, `Building Tab`. The executable
0x42f312..0x42f337 copies a nonempty hovered label, retaining the previous
caption otherwise. It is not a fixed Options title.

Group 153 has header 152, cell 92 at (518,112,118,42), followed by seven
non-compacted slots. For row r, controls start at 154+6*r: peace x540,
shared sight x564, chat checkbox x588, name at (520,172+35*r), gift x612,
and colour at x518, with button rows starting y154+35*r. Names use native
`in_text`, sixteen characters and authored remap 4. The supplied retail image
shows cyan names. As with HUD in_text 79/234, the renderer uses default remap
7's cyan and the authored intensity; the native path dropping the text remap
remains **unknown**. Mapping remap 4 through the shared font produced green
names, disproved by the supplied image. Startup 0x41d3d3..0x41d491 skips
the local player, hides all six controls of inactive players, and copies names
from team+0xb98. The colour widget uses **cell 99** and team+0xc98 through
0x421bf4, which validates colour 0..7 and stores its remap. **Disproven:**
selecting frame 97+colour is not the native colour-square mechanism. Keep
cell 99 and apply PALETTE.RMP's intensity/remap row.

LOPTE is the native Options popup (112,128,308,240), using POPP and MFONTO7.
0x42fc70 opens it, 0x42fa38 handles controls, and 0x42f97c formats fields.
Arrows 40/41 change speed by ten within 10..200; 42/43 sound and 67/68 CD
volume by one within 0..10; 44/45 detail within 0..2. Fields 46/47/69/48 show
speed percent, sound, CD, and messages 10+detail (LOW/MEDIUM/HIGH). Confirm
56 is at (320,332), Cancel 55 at (360,332). Sound changes preview through the
native audio interface; Cancel leaves committed settings unchanged. Confirm
stores sound/CD/detail at +0x4690/+0x4694/+0x4698 and transmits speed.
The engine previews mixer volume, restores it on Cancel/Escape, persists the
confirmed values, and sends host speed changes through tic commands.

Detail is a real rendering gate: 0x432ac0..0x432aee sets 0x4e186d for HIGH
and 0x4e186c/context+0x2a for any nonzero detail. Reads at 0x45c7e3 and
0x45cc34 gate shadows; 0x45d0c0 gates indexed translucency. Consequently
HIGH draws shadows and blending, MEDIUM draws blending without shadows,
and LOW skips those indexed blend layers. These are native flags, not tuned
visual offsets or replacement geometry.

LOBJE is (112,96,304,272). Text list 50 is (132,147,256,169), scrollbar 51
(398,160,10,144), arrows 52/53 at y144/y304, step three, and confirm 56 at
(376,328). 0x42f858 opens it, 0x42f820 closes it, and 0x42f5ec reads the
mission's companion TXT briefing. **Disproven:** the retail dialog is not
just the objective bullet subsection. The engine displays that same briefing,
using its existing tilde-code stripping and wrapped native font. Skirmish's
fallback objective is engine wording; coloured prose parity is not claimed.

LSGE is (112,48,304,386). List 50 is (132,147,256,217), scrollbar 51 and
arrows 52/53 advance three rows, name field 54 is (132,104), 32 characters.
Cancel 55 is at (376,392), Save 56 at (336,392). Callback 0x42f3b4 and opener
0x42f528 copy a selected row's name into field 54; Enter confirms a nonempty
name. LOADGE uses the full-screen LOADER background, KNOBE, MFONTO5 and
MFONTO2, list 0, scrollbar 1, arrows 2/3, Back 4 and Load 5. The engine uses
these authored dialogs and excludes unused save groups 17/18/21 from Load.

### Confirmed diplomacy and network dispatch

Native packet builder 0x40bc48 emits type 0x0d. Dispatch table 0x474374 entry
13 points to 0x41c190, decoding source, target, channel 0..1 and offer boolean.
0x41d138 stores directed offers through pointer arrays at game+0x471a0;
0x41d15c checks one direction and 0x41d180 requires **both** directions.
0x42f1a0..0x42f28f chooses cell 124 for neither offer, 120 for either pending
offer, and 119 for mutual acceptance. Peace is channel zero; shared sight is
channel one. 0x418a06 stores reciprocal peace at game+0x46f34; 0x418a36
independently ORs reciprocal sight into team+0x19c0. Sight does not require
peace. SCN initialization 0x41aae7..0x41aaf8 populates directed peace from
SCN rows; 0x41ab03..0x41ab57 initializes sight only for self. **Disproven:**
SCN peace rows do not automatically grant shared vision. The engine keeps
separate directed offers and effective peace/sight, applies them in lockstep,
and rebuilds fog when sight changes. The retail AI acceptance policy remains
**unknown**; no invented automatic AI acceptance is added.

MAINE dispatcher 0x43001c permits the gift column only when credits are
**strictly greater than 1000**, subtracts 1000 locally, and 0x40bd84 emits
packet 0x0f with the recipient. Table entry 15 -> 0x41c518 credits the local
recipient. The engine has a shared world, so TC_GIVE subtracts and adds exactly
once on all peers; it also prevents recipient integer overflow. This deliberately
adapts the retail peer-owned accounting while preserving the button's threshold.

Startup 0x41d391..0x41d3a8 selects all seven chat checkboxes. Column two edits
local recipient bits. 0x409a18 forms the selected-player mask plus self and
emits packet 0x0e; table entry 14 -> 0x41c394 handles it. The engine sends
bounded 128-byte text and a recipient mask with TC_CHAT, independently of
simulation checksums. Enter while Allies is open, or Shift+Enter elsewhere,
is an explicit engine input choice; native Enter is otherwise Deploy. The
native packet's string representation is not claimed to match engine UTF-8.
SOUND2.DAT maps object 97 to SOUND/BUTTON.WAV and 136 to SOUND/HLIGHT.WAV.
Installed data has effects under SOUND, MISSION and ENCYCLO, but no CD audio
tracks or CD image. CD volume persists; playback requires those absent tracks
and its native dispatch remains unverified.

### Engine save ownership and verification

The retail save serialization remains **unknown**. Saves here are deliberately
engine-owned ORTSDC1 version-one files, not retail interoperability. Doom's
P_ArchiveThinkers/P_UnArchiveThinkers model supplies allocation and lifecycle:
archive ordinary thinkers, allocate each restored mobj, reconnect stable ID
references, and restore state without firing entry actions. Native pointers,
thinker links, renderer images, and game-interface pointers are not persisted.
The file preserves world resources, fog, offers, RNG, production, AI, script
progress, HUD, clock and camera, checks map/state fingerprints and ABI sizes,
checksums its header/body, and atomically renames a temporary file. Corrupt or
incompatible files fail without replacing the active world. Saves are limited
to single-player; network continuation would require synchronized save loading.

Reproduce menu and diplomacy regressions with native assets:

```sh
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy make test-dark-colony test-network
# Set SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy for every test run.
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/dark-colony/test_menu_actions
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/dark-colony/test_diplomacy
# Optional native screenshots:
env SDL_VIDEODRIVER=dummy OPEN_RTS_HUD_ALLIES_SCREENSHOT=/private/tmp/dc-allies.bmp build/bin/tests/dark-colony/test_hud
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy OPEN_RTS_MENU_SCREENSHOT_DIR=/private/tmp build/bin/tests/dark-colony/test_menu_actions
```

The tests exercise authored hitboxes, Options limits/preview/cancel/persistence,
objective scrolling, save-name editing and Load selection, campaign save/restore
and subsequent deterministic ticks, script/AI/production/reference restoration,
corrupt-file rejection, absolute map-path handoff to the driver, independent
reciprocal offers, native gift boundaries,
chat filtering, and host-only speed commands. UDP regressions include chat and
mid-game speed changes with loss, duplication and reordering. Initial failures
exposed a mutable-world save fingerprint and a timer reset under SDL restarts;
these were corrected rather than relaxed. The building-damage fixture now uses
native HUMAN02's hostile team 2 instead of ally team 1. Native Reaper timing and
all FIN sprite layout regressions remain required and unchanged.

Executable traces can be repeated with the repository's documented r2 workflow:
`r2 -q -c 'pd 100 @ 0x42fa38' data/DCOLONY/DC.EXE`,
`r2 -q -c 'pd 80 @ 0x41c190' data/DCOLONY/DC.EXE`, and equivalent reads of
the addresses above. Read INTRFACE scripts directly to check geometry, IDs,
fonts, messages and cell numbers; screenshot similarity alone is insufficient.
## Sound (2026-10-01)

Sources: `DC.EXE` (`sound.c` assert strings at `0x470bec`) and the retail
`SOUND/` directory. Analysis used the existing `reverse/dc-exe-r2ghidra`
disassembly and decompilation; no new tool output was needed.

**Confirmed: sound objects.** `0x42d91c` reads `sound/sound2.dat` into 200
records of 0x74 bytes at `0x4c11b0` (`NUM_SOUND_OBJECTS`). Columns are index,
path, buffer count (+0x00), an always-1 byte (+0x41), DirectSound volume in
centibels (+0x44, e.g. `-600`) and a loop flag (+0x49). The loader creates one
buffer and duplicates it until there are `count` copies. Play (`0x42dea8`, and
`0x42e0f0` with pan) takes the first copy not playing; with every copy busy the
request is dropped, not stolen. A volume argument of 1 means the record's
own volume. The primary buffer is 11025 Hz, 8-bit stereo (`0x42dbbc..0x42dbec`).

**Confirmed: categories.** `0x42e2d0` reads `sound/slist.dat` into a 200 x 8
table of 13-byte entries at `0x4c6c54`: count, cursor, priority, and up to ten
sound objects (`SOUNDS_PER_CATEGORY`). Category indices are GUN 0, ACK 1,
SEL 2, DEA 3, AMB 4, DPY 5, EXP 6, XTR 7. Lines beginning `%` are comments; a
repeated row replaces the earlier one. Only ACK and SEL rows read the trailing
priority (`sc->priority<200`). GUN rows are keyed by the GAMESTAT weapon
`sound` value; ACK/SEL/DEA/DPY rows by native object type.

**Confirmed: playback rules.**

- `0x42ec44` plays a category for an object type: the entry's cursor sound,
  then `cursor = random % count`. With positional play, attenuation is
  `-((dx^2 + dy^2) >> 17)` centibels in 1/256-cell units (half the squared
  cell distance) from the view position at level `+0x108/+0x110`, pan has the
  same magnitude signed by side, and anything quieter than -8000 is skipped.
- `0x42edb8` wraps it for world events: it plays only if the event's map
  cell has the current-sight bit (cell byte 3, `0x80`). DEA, DPY and EXP use
  this path.
- `0x42ef5c` requests a bark: for ACK and SEL it keeps one pending sound per
  category, replacing it only with a lower priority number (200 = none), and
  re-rolls the entry's cursor until it differs. `0x42f0e0` plays the pending
  SEL then ACK without position and clears them.
- `0x42ee98` is the ambience clock: when 5000 ms have passed since timer A
  it plays (and resets A); otherwise after 7000 ms since timer B. `0x441c04`
  counts visible cells of the view by block type (count of type 0 divided by
  four) and returns the commonest; `0x42ee28` plays that type's next sound
  without position for the current time of day.
- `0x42e6ac` reads `sound/<tileset>.amb`: `tod btype ids... -1`, time of day
  0..1, block type 0..32, at most ten ids. `0x44e9e8` gives every tile id the
  block type (MAP cell flags `>> 10`) most of its cells have, counting overlay
  tiles too; a cell's type is its overlay's if it has one.
- Raw sounds: 97 BUTTON on gadget presses (`0x4225d8`, `0x4247db`, ...), 187
  MSG on message lines (`0x430aca`), 134 HUM on screen open and 186 ACTIVE per
  entrance gadget, 118 BASE behind 30000/3000 ms checks (`0x4361ff`), 45/82
  dropship loops chosen by type 92 (`0x4177e7`), 95 ARTDIG (`0x4127e0`), 63
  NAPALM (`0x43e772`).

**Port.** `games/dark-colony/sounds.c` loads all three tables into the
engine's `sound/` layer; `test_sounds` checks them. The port keeps the
distance curve, cutoff, buffer counts, bark priorities, fog gating, ambience
timing and block-type vote. Deliberate differences: pan follows the
horizontal offset from the view centre instead of DC's distance-sized pan;
a new bark stops the previous one rather than overlapping it; warnings
repeat at most every 30 s per kind (the exact 30000/3000 ms condition is
**unknown**); and the dropship race choice between 45 and 82 is
**inferred**. XTR, the AMB category rows (types 98/99), artifact digging and
napalm are not wired.

Final integration verification: the four-game aggregate runs 115 game/shared
regressions, plus loaders, generators, layout and model commands. All thirteen
UDP modes pass, including loss/duplication/reordering, chat and host speed
changes. The final Dark Colony rerun also passes the native sound, HUD,
war-harvester, diplomacy and save suites. A load handoff exposed a relative
path containing the data root twice; temporary diagnostics printed the input
and realpath at G_DoLoadLevel, and saves now retain the canonical absolute map
path. The Load regression requires that path to be absolute and readable.
Diagnostics were removed before committing.

## Multiplayer globe, decorative animation and TCP host entry (2026-10-02)

**Evidence:** the user's retail screenshot `Screenshot 2026-10-02 at
11.45.32.jpg` shows a blue wireframe Earth with orbit trails in NETOPTE's
right-hand window. `Screenshot 2026-10-02 at 11.46.36.jpg` shows open-rts's
extra session-name prompt. The inspected DC.EXE has SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`;
this is the previously fingerprinted Watcom executable. The primary evidence
is the existing r2/r2ghidra `skirmish-entry.txt`, `all-instructions.txt`, and
`dc_exe.c` in the reference checkout's ignored `reverse/dc-exe-r2ghidra/`,
cross-checked against the native SPR/FIN records with the C `dc_info_conv`.
The current environment has no r2 executable. Apple's objdump cannot read
this PE's import-table RVA, so its failure supplied no additional evidence.

**Confirmed globe source and placement:** `0x40578b` loads the filename
`intrface/blew` (string at `0x46d56c`) into ECX. The PIC-window constructor
call at `0x4057a6` passes X=336 in EDX, Y=24 in EBX, and interval=50 ms on
the stack, with mode=0 and background restore enabled. This happens outside
the NETOPTE script and before NET.DAT loading, explaining why parsing every
script gadget still missed the globe. `INTRFACE/BLEW.SPR` declares 61 cells;
cell 0 is 250x250 with displacement (0,0). It belongs in the UI image cache,
not gameplay sprite IDs.

**Confirmed playback:** `0x426168` owns PIC initialization. `0x426280–0x426292`
initializes the current cell to 1 and takes the cell limit from the loaded SPR
header. Mode 0 enters running mode 1 at `0x426373–0x426384`. In that mode,
`0x426497–0x4264bb` waits for elapsed time strictly greater than the interval;
`0x426571–0x4265b4` advances by `elapsed / interval` and resets to cell 1 when
the resulting cell reaches the SPR count. It then stores the current time
at `0x4265f5–0x426608`. Thus BLEW loops cells 1..60 at a 50 ms interval,
without including cell 0 or preserving overshoot at the loop boundary.
`0x40ab70` calls `timeGetTime`, confirming milliseconds. The rendering vtable
slot +0x58 is assigned `0x44b6c8` at `0x4298f4`; it draws the cell with
identity remap 8 and intensity 16 through `0x44b5e4`, which adds the native
SPR displacement at `0x44b65d/0x44b665`. Use the screen GIF palette as for
other native menu images.

**Confirmed decorative loops:** after the button entrance call at `0x4057eb`,
`0x4057f5–0x405828` starts gadgets 14..18 using `0x422c48` with mode 0.
That routine passes the mode to `0x423c34`. NETOPTE identifies the gadgets as
NETA, NETB, NETC, NETD, NETE. NET.FIN supplies ranges 0..12, 13..24, 25..34;
NETD.FIN supplies 0..29 and 30..43. Their authored zero tick values use the
already verified two-menu-tick default. No GIF playback is needed:
NET.GIF, INTRO.GIF and TCPWAIT.GIF are GIF87a, each with exactly one image
descriptor and no extension blocks. A temporary C block walker checked
those counts. **Disproven:** missing motion here means the GIF decoder needs
to become an animated-GIF player.

**Confirmed TCP host entry:** selected transport 0, server control 4 dispatches
from `0x405921–0x40592b` to `0x405600`, which creates the TCP network through
`0x42b414` and calls the lobby constructor `0x401210` at `0x405626`. There is
no IPXNAMEE call in that path. The September 30 description of IPXNAMEE is
correct as asset metadata but does not establish its use for TCP hosting;
using that prompt for TCP was an open-rts mistake. The selected SCN's title
now supplies the advertised LAN name, as explicitly requested by the user.
The existing LAN protocol stores up to 31 name bytes. The retail TCP name
assignment and retail wire protocol remain **unknown**; the map-title naming
rule is an explicit engine behavior, not a claim about retail networking.

**Confirmed implementation defect:** temporary environment-gated diagnostics
reported `entrance=0/1 started=6 finished=1 running=8 frame=0 mode=2 visible=0`.
The disabled IPX/modem/serial entrance gadgets were hidden before playback,
so they could not tick, but the entrance completion logic waited for their
one-shot mode to stop. That blocked the decoration startup indefinitely.
Skip invisible entrance gadgets when completing the sequence, then start
all five loops and the cached globe when the entrance finishes. Subsequent
diagnostics confirmed 61 globe cells, initial frame 1 and origin (336,24).
The LAN test initially reported `Network socket: Operation not permitted`;
rerun it with local UDP socket permission. Temporary logging was removed.

**Verification:** `test_menu` compares the visible globe's nonzero native
indices with NET.GIF's palette at the executable-derived position, checks
that the globe and each of five decoration regions change, and exercises
server entry without another Enter key. A forked browser queries the created
host and compares its advertised name with the selected map's SCN title.
The existing join, race, ready, chat and cancellation checks remain active.
Sampling NETC only at a 20-tick separation initially returned identical
pixels because its ten frames each last two ticks; this disproves that
single comparison as a test of stopped animation. The regression samples
intermediate frames instead.

```sh
make build/dc_info_conv build/bin/tests/dark-colony/test_menu
build/dc_info_conv --labels data/DCOLONY/ANIMATE/NET.FIN
build/dc_info_conv --labels data/DCOLONY/ANIMATE/NETD.FIN
build/dc_info_conv --cell 0 data/DCOLONY/INTRFACE/BLEW.SPR
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/dark-colony/test_menu
# With r2 installed and the fingerprinted executable available:
r2 -q -e bin.cache=true -A -c 'pdf @ 0x405770' -c 'pdf @ 0x426168' -c 'pdf @ 0x426310' -c q data/DCOLONY/DC.EXE
```

The menu regression writes `/private/tmp/dc-menu-network.bmp`,
`dc-menu-network-animated.bmp`, and `dc-menu-lan-setup.bmp` for visual review.

| Native input | SHA-256 |
| --- | --- |
| INTRFACE/BLEW.SPR | `3cf7fc1eb9dbd343d903bc3806291a909eba21ebce3c0c9b8538f523225979e6` |
| INTRFACE/NET.GIF | `873d4d694205c74687f5832cb1060bf7a93abb68acb25f59838491a70eae1e73` |
| INTRFACE/NETOPTE | `54a8c9078f025cf22d7fd71be34602b17773af19ed0ea59046d38c2c578e82c1` |
| ANIMATE/NET.FIN | `84befd6bb2bb7be0e5aee2d7d6c5752abbe2c3a11bd658ffd9c8e08557bfd2e6` |
| ANIMATE/NETD.FIN | `9195c68067c95f226ce072a8ee0f60ba69bc6f938329ae631886d1a39ba7180e` |

## Corner jitter in shared navigation (2026-10-02)

**Observed engine behavior:** the user's 16.352-second `Screen Recording
2026-10-02 at 11.51.02.mov` shows two selected Troopers repeatedly stopping
beside a rock spire. Their positions barely change over several seconds while
standing/travel poses alternate. The exact mission and order coordinates in
that recording are **unknown**; HUMAN01 below reproduces the same class of
failure independently. This investigation repairs open-rts's shared A* and
steering code, not a newly reverse-engineered DC.EXE movement cadence. The
older native-path port described above has since been replaced by that shared
planner; its confirmed retail search findings still stand.

**Native-data provenance:** `SCENARIO/HUMAN/HUMAN01.MAP` is 96x84, SHA-256
`09d712271c8deca56521a82988e75e44caa6c04dcff83e7e581bae61511f09f9`.
The loaded blocked plane around x=25..33, y=4..10 is:

```
y=4   ...######
y=5   ....#####
y=6   .....####
y=7   ......###
y=8   .......##
y=9   ........#
y=10  .........
```

The initial player beacon is at `(22.5,3.5)`; delivered infantry include
`(22.5,2.5)` and `(21.5,2.5)`. Runtime Troopers have radius 0.5 from the
existing mobjinfo definition. Reproduction spawns two Troopers at those latter
coordinates, retaining their configured speed/radius and disabling combat
traits to isolate navigation. Orders to `(30.5,7.5)` or `(24.5,11.5)` expose
stalls without requiring enemies or animation assets to be altered.

**Confirmed engine defects, diagnosed with temporary
`OPEN_RTS_DEBUG_PATH` logs at waypoint selection, replanning and movement:**

- The follower skipped a waypoint whenever it was within 0.3 cells, even when
  the segment to the next waypoint was blocked. A one-cell L-shaped corridor
  repeatedly switched between the blocked next leg and a replanned corner.
  Near-corner advancement now requires the same radius-aware line test as
  distant shortcuts. Distance affects check frequency, not collision safety.
- Crowd avoidance bent a valid heading into terrain. Axis sliding then made
  tiny displacements while the desired heading changed and movement sometimes
  exhausted its retries. Avoidance now checks the actual quantized 16.16 step
  against the existing terrain collision rule, including authored-spawn escape,
  and retains the route heading when that bend is blocked. It still bends
  around neighbours on open ground.
- The planner replaced the destination cell centre with the exact off-centre
  goal before smoothing. This could invalidate the last raw diagonal; smoothing
  then emitted the invalid leg without an intermediate safe centre. In HUMAN01,
  the group assigned `(29.975,7.5)` as one endpoint. Replanning could strand the
  actor at `(28.5,6.5)` with that same blocked segment indefinitely. Retaining the
  cell centre before appending the exact goal lets string pulling discard it
  only after validating the shortcut. A synthetic vector from `(4.5,4.5)` to
  `(5.975,5.5)`, radius 0.5, with blocked cell `(6,4)` reproduces this defect.

**Disproven for these reproductions:** changing turn speed or increasing
retry limits is not required. Replanned and order goals matched in the
instrumented HUMAN01 trace; a stale goal was not the cause. No new movement
threshold, avoidance strength, sprite offset or native timing was authored.
Doom's `p_enemy.c:P_Move` validates its proposed step with `P_TryMove`, and
`p_map.c:P_TryMove` commits position only after collision checks. The avoidance
change follows that existing engine ownership and preflight convention.

**Before/after verification:** against parent `1c3a14d`, the isolated HUMAN01
pair reached only one destination after 1,200 tics; the remaining actor spent
951 tics stopped. A broader diagnostic sweep also observed 90 separate stop
intervals in that order, depending on unit IDs/check timing. With the repair,
both arrive within 226 tics across all four check phases, with the first actor
stopped for only 1 or 4 tics. The `(24.5,11.5)` pair arrives within 307..313 tics
and its previously recurring stop intervals fall to five. The narrow-corridor
regression requires arrival without any replan. The shared planner regression
checks every segment of the off-centre route; a separate avoidance vector
checks a bend on open ground and rejection of that bend beside a wall.
Temporary diagnostics were removed.

```sh
make
make build/bin/tests/dark-colony/test_corner_movement
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_corner_movement
env SDL_VIDEODRIVER=dummy make test-dark-colony test-dark-reign test-7legion test-kknd test-layout
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --map SCENARIO/HUMAN/HUMAN01.MAP --screenshot /private/tmp/open-rts-corner-fix-map.bmp
```

All four games build and pass headless smoke checks. Across their model/shared
suites, 118 of 119 tests pass, including navigation, Bottlenecks, turning,
harvesting, patrols and sprite layout. The sole failure is the Dark Colony LAN
menu assertion at `test_menu.c:242`; an independently built export of parent
`1c3a14d` fails the identical assertion. The HUMAN01 map screenshot was visually
inspected. The two corner regressions also fail against that parent, verifying
that they detect the repaired behavior rather than merely exercising the path.

## Night terrain selector and day/night direct-hit damage (2026-10-02)

**Evidence:** the fingerprinted DC.EXE (SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`) via the
existing r2/r2ghidra `reverse/dc-exe-r2ghidra/all-instructions.txt` of the
reference checkout, plus the native RMP banks. Every reader of phase `+0x53c`
and night weight `+0x540` was enumerated; the two below were previously
unported.

**Confirmed night terrain selector:** `0x40a7b3–0x40a7cc` computes
`night_weight*7 >> 8` (0 by day, 7 at full night) and pushes it as the
first stack argument of the world draw `0x432f54`, which forwards it to the
light-buffer builder `0x44ee68` (read there as `[ebp+0x8a]` after its
`sub ebp,0x7a`). When it differs from the cached `0x477064`, `0x44eeb4–0x44ef03`
replicates it into each byte and rewrites the 289×32-byte table at `0x50f62c`
with `(entry & 0xf8) | selector`. The light value therefore remains in the high
five bits and the night level occupies the low three: terrain reads RMP bank 0
row `intensity*8 + selector`, the same layout already used by PALETTE.RMP
fonts. At intensity 16, DESERT rows 0..7 move the mean of indices 16..239 from
RGB (123,97,73) to (108,103,93); row 0 is identity for every index used by the
inspected daytime HUMAN01 frame. The same selector field remaps team slots
138..143 for sprites, so applying night rows to sprites would recolor teams.
**Disproven:** night needs a palette upload or a darkening constant.

**Implementation:** `tileset_t.light_rows` holds RMP bank 0 rows 128..135.
`R_DrawLevel` passes row `weight*7>>8` as the source-index remap for base and
overlay terrain; sprites are unchanged. The existing RGB fog pass still
supplies intensity, so composing row(16,selector) with fog approximates, but
does not copy, native rows of lower intensity.

**Confirmed direct-hit penalty:** in the projectile ticker, the branch for
weapon mode 1 (`cmp byte [type*0x88+0x4f40e0],1` at `0x43ec73`) reads the
shooter slot `[proj+0xc]>>16`, its type byte `+0x7d2e`, and type field
`+0x04`. GAMESTAT loader `0x4387d7` writes column 1 (race: 0 human, 1 alien)
there. `0x43ecbd–0x43ecdf` sets the flag when race 0 and phase 1, or race 1
and phase 0; `0x43ed6b` passes it to `0x43de94`, which applies
`(damage*3)>>2` after weapon class, impact and defense (`0x43df64–0x43df73`).
Thus human direct hits lose a quarter at night and alien hits by day: aliens
are relatively stronger at night. The test uses the phase flag, not the
blended weight, so it flips at the phase change, before the visual
transition. Area blasts still pass zero (`0x43e678`). `DC_DaylightDamage`
applies this after `DC_DefendedDamage` to non-timed missile hits and to the
engine's immediate attack fallback, which stands in for a direct projectile;
that fallback mapping is an engine choice. Heals are unaffected.

**Verification:** `test_fog` checks that terrain uses selector rows 0, 0, 1,
3 and 7 at weights 0, 36, 37, 128 and 256 without touching other indices.
`test_support_combat` checks Trooper 100/75 and Grey 75/100 damage by day/night
and keeps the research-tier expectations in each race's own phase. Screenshots
of ALIEN01 (night start) differ from the previous build in 188,004 pixels,
with the terrain's mean moving from RGB (72.5,36.4,23.7) to (54.8,41.1,38.5);
HUMAN01 (day start) is pixel-identical.

```sh
make build/bin/tests/dark-colony/test_fog build/bin/tests/dark-colony/test_support_combat
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_fog
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_support_combat
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --map SCENARIO/ALIEN/ALIEN01.MAP --screenshot /private/tmp/dc-night.bmp
# With r2 and the fingerprinted executable:
r2 -q -e bin.cache=true -A -c 'pd 40 @ 0x40a7a8' -c 'pd 60 @ 0x44ee68' -c 'pd 40 @ 0x43ecb6' -c q data/DCOLONY/DC.EXE
```

| Native input | SHA-256 |
| --- | --- |
| DESERT.RMP | `450b62c07f54925f17b5e69bb26308f97d3237875b865e130451516e45478216` |
| JUNGLE.RMP | `386a427f1141f198f0d03abc9dae0fd76ae790cbaa478601002fe8069a4a1a56` |
| ATLANTIS.RMP | `5d7f64c5a62f1d9b171504993bffa9cf3300cb6208603c2cd1c2caf9c0225ce0` |
| HTRAIN.RMP | `f0bd17a7db3bf917154023b015f62e28c83ab9ff6a5dc284eadc8873e89629df` |

## Sight radius audit and fast fog refresh (2026-10-03)

Evidence: retail DC.EXE SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`,
566272 bytes, read from `/Users/igor/Developer/open-rts/data/DCOLONY/DC.EXE`
because this worktree does not contain the executable. The previously captured
r2/r2ghidra `all-instructions.txt`, `fog-timing.txt`, and `dc_exe.c` were
cross-checked with a fresh C extraction of the executable's sight trees. No
fresh decompiler run was available in this worktree. The installed native data
at `data/DCOLONY/GAMESTAT/GAMESTAT.TXT` has SHA-256
`1ab3498ce5f3d7127f1d28acbd1a25e6ace97b248f3a0270e364a24d6944e34b`;
this differs from the earlier report's GAMESTAT fingerprint, so the two files
must not be described as byte-identical.

**Confirmed retail:** sight belongs to each unit type. GAMESTAT columns
OBS_DAY/OBS_NIGHT feed type `+0x14`/`+0x10`. Instructions at
`0x446240..0x44625e` multiply these by day/night weights, add, and shift right
by eight. Trooper is 7/4 cells, Grey is 4/7, Exploiter is 6/4, Scout is 8/8,
and Cyborg is 10/10. Thus a Trooper's full daytime diameter is fourteen cells;
seven is its radius. Ground terrain pruning can reduce visible coverage even
inside that circle. There is no confirmed extra retail doubling. The original
report's DOTT-based radius hypothesis remains disproven.

**Confirmed defect in engine commit `c7f6ad8`:** doubling the authored numbers
made a daytime Trooper request radius 14 and a Cyborg request 20, but
`reveal_sight()` rejected any radius above 10. These observers contributed no
sight, rather than enlarged sight. Restoring the native C literals makes all
nonzero authored day/night pairs agree with the committed GAMESTAT fixture;
`test_fog` checks every such actor type. The expanded footprint is now applied
explicitly after native interpolation: `2 * ((weight*night +
(256-weight)*day) >> 8)`. This is **requested engine behavior**, including its
integer rounding, rather than a claim about DC.EXE.

**Confirmed tree relationship:** a fresh extraction from root table `0x483fbc`
revalidates all ten native trees (5, 13, 29, 49, 81, 113, 149, 197, 253, 317
cells). All 316 edges of the largest tree match this rule: with
`depth = max(abs(x),abs(y))`, each parent component is
`sign(c) * floor((2*abs(c)*(depth-1)+depth)/(2*depth))`. Every smaller tree has
the same parent edges and depths. The extractor verifies this relationship
before generating a single traversal out to radius 20 (1257 cells), with
precomputed squared distances and subtree ends. Radii 1..10 retain the native
occlusion topology; applying the same rule to 11..20 is an **engine extension**.
The executable does not supply a radius-20 tree. The earlier 317-entry runtime
limit is superseded by this explicitly requested extension.

**Confirmed retail cadence:** `0x418b54` tests game `+0x94c` against `0x0f`,
then calls visibility clear `0x441a20` and reveal `0x446158`. At default
66 ms native ticks this is about 1.056 seconds between updates. Base income
independently tests the same mask at `0x418c55`; `0x418c79..0x418c8f` adds
team `+0x19b4` to credits `+0xbac` when city slot `+0xbd4` exists. Yesterday's
shared four-tick engine block accelerated both fog and income by four.
Dark Colony fog now refreshes each 30 Hz simulation tic (33.3 ms), while income
retains sixteen native ticks. This faster visibility is **requested engine
behavior**. Other plugins keep their existing refresh cadence.

**Optimization and rendering equivalence:** the sight loop computes its base
cell index once, avoids bounds checks for fully interior circles (as retail's
specialized traversals do), and uses generated squared distances. Detector
teams occupy the visibility cell's otherwise unused low eight bits for one
pass; mines resolve those bits once after all observers. This removes the
old detector-cell × object-list search while preserving near-only terrain,
blocked branches, flying detection, alliances, and loss of detection on death.
These low bits are engine storage, not retail occupancy metadata.

Fog drawing now writes palette indices directly into the composed framebuffer.
The native 17×17×32 integer interpolation table replaces per-pixel divisions;
fully clear tiles are skipped, black tiles use row fills with the palette's
actual black index, and other uniform tiles use one palette lookup. Partial
edges retain vertical truncation followed by horizontal truncation. There is
no viewport light-buffer allocation or full-buffer copy per frame. Regression
comparisons check every framebuffer pixel for four cell sizes (including
23×37), four camera offsets, map edges, alternating visible/explored/hidden
cells, HUD exclusion, and a palette whose black index is not zero. Existing
RMP tint behavior is unchanged.

**Source comparison:** the user-provided Warcraft 2000 checkout
`018cf4b7c7c502ebe51505ea3dd5588e8ae32e48` uses `fog.cpp:LoadFog`,
`ShowSuperFluentFog32_160`, and `ShowSuperFog` for indexed lookup tables,
flat-tile fast paths and direct screen writes. Those are the applicable speed
ideas. `ProcessFog` diffuses and quantizes a 256×256 scalar field, and
`Nation.cpp:OneObject::MakePreProcess` stamps selected vision spots. That is a
different visibility algorithm; importing it would lose DC terrain pruning
and discrete current/explored masks. No Warcraft assembly or coefficients
were copied.

**Measured locally, optimized C build:** the optional `test_fog` benchmark uses
800 observers on a 128×128 map and 200 warm passes. The original radius-10 pass
was 0.782 ms; the optimized equivalent footprint was 0.353 ms, and radius 20
(about four times the area) was 1.173 ms. Making all 800 radius-10 observers
detectors was also 0.353 ms. The mixed clear/explored/hidden 1920×1080 frame
(including the excluded sidebar) fell from 2.078 ms to 0.544 ms. These are
microbenchmark observations, not whole-game frame-rate promises. No timing
threshold is imposed by tests.

Reproduce the extraction and focused checks:

```sh
make build/dc_sight_gen build/bin/tests/dark-colony/test_fog
build/dc_sight_gen /Users/igor/Developer/open-rts/data/DCOLONY/DC.EXE 20 > /private/tmp/dc-sight-20.h
cmp play/p_sight_data.h /private/tmp/dc-sight-20.h
env SDL_VIDEODRIVER=dummy OPEN_RTS_BENCH_FOG=1 build/bin/tests/dark-colony/test_fog
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
env SDL_VIDEODRIVER=dummy build/bin/dark-colony data/DCOLONY SCENARIO/HUMAN/HUMAN01.MAP SPRITES/TROOPER1.SPR --screenshot /private/tmp/dc-fog-world.bmp
```

The explicit map argument is required for a world screenshot; without it the
current front end screenshots its startup/menu screen. Native object memory,
status-dependent sight shrinkage, and special observer eligibility retain the
fidelity boundaries documented above; this work does not establish those as
retail-equivalent.

**Final verification:** `make` builds all four game binaries without new
warnings; all four headless `--check` runs succeed, and the explicit HUMAN01
world screenshot was inspected. The four game test suites ran 119 binaries:
117 exited successfully (including intentional skips). Two Dark Colony tests
also fail when relinked with the original HEAD versions of `g_game.c`,
`p_sight.c`, `p_tick.c`, and `r_fog.c`: `test_drop_fin_states` expects
SLUGDEPLOY14 to finish at state 288 but receives 289 (remove=0, tics=5), and
`test_menu` fails to host its LAN lobby (menuactive=1, netgame=0, players=1,
no map). These are pre-existing failures, not fog regressions. Temporary
diagnostic logging was confined to scratch test copies and removed from the
runtime source. The final focused fog test and deterministic regenerated-header
comparison both pass after all edits.

### Human02 launch checkout and independent clocks (2026-10-03)

**Confirmed engine reproduction:** the user's black Human02 screenshot came
from the primary checkout's older build. At investigation time, primary
`/Users/igor/Developer/open-rts` was at `6c9fd45`, while this chat's worktree
contained the verified fog fix `b0405e9`. Running the primary binary with
`data/DCOLONY SCENARIO/HUMAN/HUMAN02.MAP SPRITES/TROOPER1.SPR --screenshot`
reproduces the black world. The same command in the fixed worktree shows the
base, terrain, beacon and approaching dropship. Primary still combined the
four-native-tick fog and income updates, and its doubled building/beacon
radii exceeded the old traversal's radius-10 bound. No additional fog-render
or simulation-clock defect was found in the fixed build.

Temporary logs in the fixed build show 1283 player-visible cells after Human02
load, rising to 1379 after its first scripted dropship spawn. The base at
(54,55) and beacon at (64,52) are visible immediately. At speed 100, a real
SDL-driver `--net-check 100` run logged base-income calls before completion of
simulation tics 32, 64 and 96, at wall times 1167, 2234 and 3300 ms. Each adds
three credits; successive calls are about 1066 ms apart. Process startup time
accounts for the first timestamp. Logging was removed after verification.

**Clock distinction:** `driver/d_net.c:I_GetTime/TryRunTics` schedules 30
simulation tics per second at speed 100; the simulation does not run once per
second. `play/p_tick.c` maps cumulative simulation tics to the existing 66 ms
native environment clock, which advances about 15.15 times per second. Base
income runs every sixteen of those native tics, about once per second. Fog
refresh runs each simulation tic independently. Neither RTS_TICRATE,
WORLD_CLOCK_MS nor the game-speed multiplier was changed to accelerate fog.
The user's conditional request for a ten-Hz simulation therefore requires no
clock change: the current simulation already runs at thirty Hz.

`test_fog:check_human02` now loads the actual scenario, checks the initial 1283
visible cells and both base/beacon cells, then runs 120 simulation tics. It
checks visibility, exactly one level-time advance per tic, the native
phase-clock advance, and all intermediate credit totals (three payouts,
nine credits over four simulated seconds). This catches both an entirely
black opening and income coupled to the faster fog cadence.

The verified fog commit and this regression were brought into the primary
checkout while preserving its separate production changes. Reproduce with:

```sh
cd /Users/igor/Developer/open-rts
make build/bin/dark-colony build/bin/tests/dark-colony/test_fog
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_fog
env SDL_VIDEODRIVER=dummy build/bin/dark-colony data/DCOLONY SCENARIO/HUMAN/HUMAN02.MAP SPRITES/TROOPER1.SPR --screenshot /private/tmp/dc-human02-fixed.bmp
make dark-colony-human02
```

### Superseded fog policy: retail distances and 10 Hz refresh (2026-10-03)

The refresh rate below was later corrected by the December 19 native-turn
measurements in “World turns, orders and fog in DC and The Council Wars.”
Retain this section only as the history of the earlier implementation.

**User-requested revision:** this supersedes the 2x radius and 30 Hz fog
refresh described above. Actor OBS_DAY/OBS_NIGHT values now reach traversal
without an additional scale. Trooper therefore sees seven cells by day and
four at night; Grey sees four/seven. Day/night interpolation, terrain
occlusion, flying and detector rules retain the established retail behavior.
The generated traversal is again the native radius-10 tree (317 nodes), with
precomputed squared distances. The unused radius-20 extension and its optional
generator argument were removed; regenerate with `build/dc_sight_gen DC.EXE`
without a radius argument. Earlier commands containing `20` document the
superseded implementation and do not apply to the current extractor.

Fog refresh now runs every third 30 Hz simulation tic, at completed tics
3, 6, 9 and so on: 10 Hz at normal game speed. Startup and explicit alliance
updates still rebuild visibility immediately. This changes neither the
simulation tic rate, the 66 ms native environment clock, nor base income's
sixteen-native-tic cadence. Palette/interpolation lookup tables, direct
framebuffer drawing, uniform-tile fast paths and linear detector resolution
remain in place.

**Verified engine observation:** Human02 initially reveals 411 cells at the
retail distances, with its Exo-Ctr and landing beacon visible. This replaces
the earlier engine observation of 1283 cells under doubled coverage; neither
number is claimed to be a separately measured retail screenshot count.
`test_fog` now checks delayed visibility on tics one/two and the refresh on
tic three, all subsequent refresh boundaries through tic 64, unscaled
Trooper/Grey sight reversal, all ten native circle counts and the actual
Human02 opening. Its 120-tic mission check still pays three three-credit
installments over four simulated seconds and advances the native day clock
by sixty ticks. Fog and support-combat tests, all-game build, Human02 smoke
check and a visually inspected world screenshot pass.

### Preserve the corrected Brozaar mining cycle in tests (2026-10-03)

**Confirmed engine regression:** `3e2ca75` changed the alien Brozaar/Slug
(`MT_SLUG`, faction 1 product row 21, UI ID 46) from an endlessly repeating
`S_SLUG_DEPLOY1` to `S_SLUG_DEPLOY1 -> S_SLUG_WORK1 -> S_SLUG_WORK1`.
The old FIN regression still expected deploy to return to itself. Temporary
logging reproduced state 289 (`S_SLUG_WORK1`), logical frame 251, five tics,
remove=0, against its obsolete expected state 288 (`S_SLUG_DEPLOY1`). The
failure reported in the fog verification above was a stale test expectation,
not a reason to restore the incorrect mining animation. The earlier commit's
message reverses the human/alien names; the product table identifies Slug as
the alien Brozaar and `MT_EXPLOITER` as the human Exploiter.

**Confirmed asset mapping:** `ANIMATE/SLUG.FIN` labels `SLUGDEPLOY14` as native
frames 147–160 and `SLUGRETRACT14` as 161–174. `SPRITES/SLUG.SPR` has 90 cells,
so these become logical frames 237–250 and 251–264. The corrected engine work
state deliberately uses the second range with its existing 14-frame, 66-tic
cycle; the separate retract state uses the same frames and ends at `S_NULL`.
The corrected regression independently compares all work-state FIN layers,
pixels and durations, as well as the deploy-to-work and work-to-work exits.
No runtime states, native assets, timing or harvesting behavior changed.
**Unknown:** this test does not establish that retail mining dispatch selects
the label named `SLUGRETRACT14`; it preserves the user's previously corrected
engine mining presentation.

Fingerprints remain unchanged: `SLUG.FIN` SHA-256
`f1b813f0607aab425b57011f19f16110d8c5b33179691d08dd4b9558afb87d6b`,
`SLUG.SPR` SHA-256
`15f8f25029981f001b9e963f0efeb27e25769a46801a986e544ea63f926c73cc`,
and retail `DC.EXE` SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
No new executable behavior was inferred.

The live vent regression now issues a real harvest order for each race,
waits for its deploy-to-work transition, then checks two complete work cycles
frame by frame through `P_Ticker`, including mining phase and vent attachment.
This protects both the Brozaar correction and the Exploiter's existing
logical frames 102–103 with two/four-tic timing. Reproduce:

```sh
make dc-info-conv build/bin/tests/dark-colony/test_drop_fin_states build/bin/tests/dark-colony/test_vent_states
build/dc_info_conv --labels data/DCOLONY/ANIMATE/SLUG.FIN
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_drop_fin_states
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_vent_states
```

**Confirmed test-environment issue:** the previously reported multiplayer
menu failure occurs without permission to create its local UDP sockets.
Running `test_menu` with local socket access passes LAN creation, browse,
direct join, cancellation and the four-player lobby check. This requires
appropriate test-runner permissions, not a game-code workaround or a skip.

**Verification:** `env SDL_VIDEODRIVER=dummy make -j4 test test-network`
passes with local socket access: 121 game test binaries (including intentional
skips), all 13 network modes, four loader fixtures, both model-command tests,
the sprite-layout check, and all three generated-state comparisons. The
Brozaar deploy/work FIN pixel check and both live harvester work cycles pass.
Temporary diagnostic logging was removed before the complete run.

## Mission end screens (2026-10-14)

After a level returns, DC.EXE chooses the screen by the game mode at +0x14a0
(the caller after 0x40b8c8): modes 1 and 2 (skirmish, network) call 0x404688, which loads
`intrface/multiwin.dat` and `intrface/multiwn` and writes `Victory` or
`Defeat` (0x46d408/0x46d410) into control 8. Campaign and training call
0x4039b0, which loads `intrface/wingame.dat` and `intrface/wingame`; its own
textmsg 20/21 carry the title. Both fill controls 0..7 with
`%s Money:%6.6d       Kills:%4.4d       Losses:%4.4d` (0x46d374) per side, counting
the numbers up. In WINGAMEE, NEXT MISSION (10) and SAVE (12) continue:
after a win the mission counter advances, and 0x403964 runs the next (or
the same) mission. MENU (9) leaves and LOAD (36) loads. `INTRFACE/WINE`, `WINUKE`,
`VICTORY.GIF` and `VICTORG.GIF` are not referenced by DC.EXE.

Mission scripts end a mission with `bail 0 <reason>` (won) or `bail 1 <reason>`
(lost); every campaign TRO uses both and the multiplayer TROs use neither.
The script parser stripped every parenthesis before matching `b(team,slot)`,
so no `b()` condition had parsed: no mission could be won or lost by
destroying buildings. `b()` also compared owners, though single-player owners
merge teams (an allied team 7 is owner 2). Both are fixed in `p_script.c`.

Implemented in `menu/m_menu.c` (`DC_ShowResult`): the engine's outcome
(`game/g_outcome.c`) opens WINGAMEE for a campaign map, found by its GAMESTAT
scene entry, so a restored game continues its campaign. Any other map opens
MULTIWNE. Maps without `bail` actions end by engine elimination.
**Not reproduced:** the counting animation, medals, rank and debrief
sprites (`intrface/mdl%c`), SAVE/LOAD on the debrief, the result AVIs and
the native money counter (on-hand credits are shown). Reproduce:

```sh
make build/bin/tests/dark-colony/test_results
env SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_results
```


## HUD unit portraits and commander art (2026-11-29)

**Confirmed asset mapping.** The native `INTRFACE/MAINE` HUD script names
`intrface/mainbut` as its picture sheet. Its production controls name and
select these zero-based SPR cells. The engine uses the same mapping in
`DARK_COLONY_PRODUCTS` and places `icon_frame` into the button look in
`games/dark-colony/sb_bar.c`.

| Native label | MAINE control | MAINBUT cell | SPR cell descriptor offset |
| --- | ---: | ---: | ---: |
| Trooper | 89 | 6 | `0x338` |
| Sentinel | 90 | 5 | `0x330` |
| Gray | 48 | 13 | `0x370` |

All three cells are 59×41 with displacement (0, 0). The sheet has 133 cells
and the cell descriptors are eight bytes each, starting at `0x308`.
`INTRFACE/HCOM.SPR` is separate commander art. The campaign result script
`INTRFACE/WINGAMEE` references HCOM in gadget 34 at 80×120. Cell 0 is a
solid fill, while cells 1–8 visibly contain the helmeted commander. The
*Signal at Post Seven* capture uses the three HUD button images as unit
portraits and HCOM cell 3 for its radio commander. This editorial choice
does not claim retail dialogue or HUD playback selects that cell.

**Disproven assumption.** Cell 0 of each of `ENCYCLO/TROOP.SPR`,
`ENCYCLO/ENGI.SPR`, and `ENCYCLO/GRAY.SPR` is an encyclopedia background
and does not depict the unit. In the exported atlases all 64,000 pixels of
each 320×200 first cell decode to ARGB `0xff67ff03` using the extractor's
palette expansion. All 9,600 pixels of HCOM cell 0 decode to
`0xffffdf9b`. These packed pixel values describe the extractor output.
The picture selection above derives from the authored HUD controls.

| Native input | SHA-256 |
| --- | --- |
| `INTRFACE/MAINE` | `f8dc545cd8d2eae674dd7b1604a1f5d3f5aaf2c14416a31a1a40ac1305beeaad` |
| `INTRFACE/MAINBUT.SPR` | `53f7f00a7dd93f652fb3f1b39ca191acba276c6910f2fb01d2d045579e04acfc` |
| `INTRFACE/WINGAMEE` | `6881c2aab402e8bee150a598ec3965c5b11c98edc76699e8a2d1c4b5054613ef` |
| `INTRFACE/HCOM.SPR` | `45373c190cb4dcc20f5186e55730cc3aa33b3baf110990ffcfb8e02cc4e1670c` |
| `ENCYCLO/TROOP.SPR` | `269ae4a6d4efb2325b199d24fe78119cb4294db261bf971dcf85800a52e7155b` |
| `ENCYCLO/ENGI.SPR` | `15decbd9452aca6fca7868dc58cf40669f15cad7f79a564bd6d1df408f2ceae8` |
| `ENCYCLO/GRAY.SPR` | `5d6f8c261355ae8c59e1b7a0e1f19df8f0faef1f32f854a7b9d6fca3fdd522c8` |

Reproduce the mapping and export only the relevant atlases with the existing
C tools. The render check compared the indexed HUD icons and commander image
against these source cells.

```sh
make dc-info-conv dc-spr-extract
rg -n '^count[[:space:]]+(48|89|90)[[:space:]]' data/DCOLONY/INTRFACE/MAINE
rg -n '^gadget[[:space:]]+34[[:space:]]' data/DCOLONY/INTRFACE/WINGAMEE
for cell in 5 6 13; do
    build/dc_info_conv --cell "$cell" data/DCOLONY/INTRFACE/MAINBUT.SPR
done
portraits=$(mktemp -d)
mkdir -p "$portraits/input/SPRITES" "$portraits/input/CURSOR" \
    "$portraits/input/ENCYCLO" "$portraits/input/INTRFACE"
for name in TROOP ENGI GRAY; do
    ln -s "$PWD/data/DCOLONY/ENCYCLO/$name.SPR" "$portraits/input/ENCYCLO/"
done
for name in MAINBUT HCOM; do
    ln -s "$PWD/data/DCOLONY/INTRFACE/$name.SPR" "$portraits/input/INTRFACE/"
done
build/dc_spr_extract "$portraits/input" "$portraits/atlases"
```

## HUMAN07 city foundations and authored convoy candidates (2026-11-29)

**Confirmed from the installed scenario and OpenRTS loader:** HUMAN07 uses a
112 × 98 DESERT map. The second `%AISlots` pair is `(24,8)` for Terran team 0
and `(49,23)` for allied Terran team 7. Their first `%City` rows enable slots
0–1 and 0–3, respectively. `load_dark_colony_initial_units` applies the
previously documented city slot formula to these anchors and sets the FIN
render offset in the same load pass. A headless startup frame shows the team 0
Exo-Ctr, Barracks and City Tower at their shared pentagonal foundation.
Placing those module mobjs as independent scene props bypasses both the
authored city anchor and the slot render offset and visibly detaches the
structures from the pad.

The dynamic object records on SCN lines 246–251 and 277–283 include these
starting placements. Coordinates below are the SCN cells, before the loader
applies the normal cell-centre conversion.

| Team | Native type | Object | SCN cells |
| --- | --- | --- | --- |
| 0 | 0 | Trooper | `(24,15)`, `(27,15)` |
| 0 | 6 | Exploiter | `(13,11)` |
| 0 | 41 | Mobile Tower | `(15,11)`, `(24,14)` |
| 0 | 84 | Beacon | `(17,10)` |
| 7 | 2 | Reaper | `(42,34)`, `(41,20)`, `(55,19)` |
| 7 | 6 | Exploiter | `(45,34)` |

The two Exploiters start 55 cells apart by Manhattan distance. For a film
using both as the convoy, issue movement orders from those positions to
bring them together. The convoy roles and radio dialogue are film
direction. HUMAN07 declares teams 0 and 7 as allies in `%TeamAllies`.

| Input | SHA-256 |
| --- | --- |
| `DC.EXE` in the installed data tree | `008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a` |
| `SCENARIO/HUMAN/HUMAN07.MAP` | `ecfd658ec7e89567e68f762c8c647941c1df64d658ba5355c2b734cad7a61928` |
| `SCENARIO/HUMAN/HUMAN07.SCN` | `8b1968c00cff131e8832bcbbff46e92e7945d3616fe9d15641ec94f346c09567` |

This check uses the scenario data and loader output. The executable fingerprint
records provenance. The address evidence for the city formula is recorded in
the D2PLAY01 investigation above.

```sh
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --window 1280x720 \
  --map SCENARIO/HUMAN/HUMAN07.MAP --screenshot /private/tmp/open-rts-human07-city.bmp
```

The headless load reported 66 objects and 13 resource vents.

### HUMAN07 Solaris sites and saucer sprite evidence (2026-11-30)

**Confirmed from native data:** `HUMAN07.SCN` lines 288–291 and 298–301
place a type-37 marker and three type-63 records on each of `(88,80)` and
`(5,32)`. The type-63 records share the extra field value 2.
`GAMESTAT/GAMESTAT.TXT` identifies type 37 by the `POOP` descriptor and type 63
by the `LENS` descriptor. The HUMAN07 briefing identifies the excavatable
artifacts on this map as Solaris and describes their star-shaped design.
This matches `SPRITES/LENS.SPR` cells 0–3, which depict the star with a
blue-green centre. Cell 0 is 46 × 34 pixels with raw SPR displacement
`(137,108)`. `ANIMATE/LENS.FIN` label `LENSSTAND0` covers frames 4–7. The
frames select SPR cells 0–3 and have `native_ticks = 2` and `ticks = 0`
as reported by `dc_info_conv`. How the retail renderer handles three
simultaneous bodies at a single site remains unknown, as does full retail
detection, digging, and deployment timing.

**Confirmed art identity:** `GAMESTAT/GAMESTAT.TXT` type 93 and
`ENCYCLO/SAUC.TXT` identify the Taar reinforcement saucer. The decoded
`SPRITES/SAUC.SPR` cell 0 contains the complete round hull, 241 × 171 pixels
with raw displacement `(3,7)`. Cells 1–8 contain partial layers.
`SPRITES/BITS.SPR` cells 7–10 show gray and teal panels. `SPRITES/CRYO.SPR`
cell 0 depicts a blue pod, 62 × 51 pixels with raw displacement `(10,10)`.
The film stages the hull with the pod and panel cells, using
`SPRITES/SMOK.SPR` cells 1–7 for smoke. The native HUMAN07 scenario has no
type-93 saucer placement.

| Input | SHA-256 |
| --- | --- |
| `SCENARIO/HUMAN/HUMAN07.TXT` | `77ea6fc947b14fcb08628d751b271e91c6ee8b0c774d2da66d85ad7da67b1d72` |
| `GAMESTAT/GAMESTAT.TXT` | `ed13afe21ffea368a5892b49de40ef063014c0a9376c5d5bb5abf1396cb27629` |
| `SPRITES/LENS.SPR` | `efeb69b6096b181dffd34632ad97a11c07685c9d05b1f779db9a9a808cbafaee` |
| `ANIMATE/LENS.FIN` | `70e330d9ecdcebcb4c052d457cae16e1a8cbdc35859fb52fa79433e2afac514b` |
| `SPRITES/SAUC.SPR` | `7ccd29b2aa8dc25b21a101d07a8834fd4c0312cd33aa93535e4ddc445d485d5c` |
| `SPRITES/BITS.SPR` | `d629c471cadd11e4cdc9dcc5832294fdced75c434470cb381e34b5cbc3d39ed2` |
| `SPRITES/CRYO.SPR` | `0b2a70105ab38e7aa2df728fdce6723fdbd57ca8446e4189811ff297cb1b0396` |
| `SPRITES/SMOK.SPR` | `eba1db778071b071b8e1acec6ca1051e3ca8d1ec4143a45c1c8fccd5e081d3a6` |
| `ENCYCLO/SAUC.TXT` | `9cfd2bf200bfefda3132ac588b8a1d6847b4eb6ea6b5d61e3838692396582e21` |

Reproduce with the data and executable hashes in the preceding entry. Read
the SCN cells and the type rows, and decode the SPR atlases with the same
C extractor used for the HUD cells.

```sh
rg -n '^(88 80|5 32) (37|63) ' data/DCOLONY/SCENARIO/HUMAN/HUMAN07.SCN
rg -n -e 'Lens artifact' -e 'Alien drop ship' data/DCOLONY/GAMESTAT/GAMESTAT.TXT
build/dc_info_conv --cell 0 data/DCOLONY/SPRITES/LENS.SPR
build/dc_info_conv --label LENSSTAND0 data/DCOLONY/ANIMATE/LENS.FIN
build/dc_info_conv --cell 0 data/DCOLONY/SPRITES/SAUC.SPR
build/dc_info_conv --cell 0 data/DCOLONY/SPRITES/CRYO.SPR
build/dc_info_conv --cell 1 data/DCOLONY/SPRITES/SMOK.SPR
```

### HUMAN07 ceasefire during cinematic combat

**Confirmed from native scenario data and engine trace:** both HUMAN07
slots are active. The directed alliance rows at SCN lines 21 and 224
respectively offer peace from slot 0 to 7 and from slot 7 to 0. The
HUMAN07.SCN fingerprint is recorded in the layout entry above. With
`DC_InitAlliances` these offers yield `0x40800000` for both effective peace
masks. This is the game behavior described under “Confirmed diplomacy and
network dispatch” at executable addresses `0x41aae7..0x41aaf8` and
`0x418a06`. This check used engine traces and the original map, with no new
executable trace.

For the first *Two Seats* cut, the director entered firing states with both
sides at peace. Instrumenting `P_Attack` showed targets in range and visible
but allied, so no weapon action executed. The combat proof revokes the
peace offer with `DC_SetAlliance(0, 7, 0, false)`. The retail scenario on
disk stays intact, and separate fog and sight still apply. Actual combat
changes the choreography: running the old timeline under hostility lost
Eli before the evacuation.

Run `OPEN_RTS_DEBUG_EFFECTS=1 cinematics/eli-ward/render.sh combat-preview
'build/videos/Two Seats combat proof.mp4'` to reproduce native firing and
projectile-launch traces in the proof's runtime log.

## Localized campaign fonts and mission loading (2026-12-12)

These observations come from installed resources and host I/O traces. They do
not depend on an executable revision. The Russian INTRFACE/MFONTO5.SPR has
SHA-256 a568d198e131d155a60d340069226b6166ecd7fc4f933c4a2e9e47c1a9b799e1.
The English comparison sheet from the Council Wars disc has SHA-256
31e63484d33f47babe7b3c2c167f1290418b435f4686a0f99210ed808fc78ba6.

STORYE and SHUMANE specify an offset of 31. The Russian sheet contains 123
cells, including valid byte indices 0x80 through 0x99. The former ASCII
limit replaced 462 letters in HSTORY.TXT and 354 in HUMAN01.TXT with question
marks. The two stories and 30 campaign texts end in whitespace and 0xff
markers. Ignore those markers only in the trailing whitespace run. Select
New Campaign, Human, enter COMMANDER, Start Campaign, then Next to compare
the story and briefing. The first four English screens, including the
English briefing, were byte-identical before and after mapping all present
glyphs at 640x480. The six checked font sheets retained their glyph sizes.

With WASI preview 1, use a read-only preopen for /data with path_open and
path_filestat_get but without path_readlink. Run --check against the first
human map. The trace showed successful MAP, PTH and SCN reads followed by
path_readlink(3, ".") returning ENOTCAPABLE during realpath. Granting just
path_readlink made the same image load. With the original permissions, the
driver can keep the already loaded absolute guest name for later saves,
provided it has no dot or empty components. Native canonicalization and other
failure modes are unchanged. HUMAN01 loaded 34 units and 1382 terrain tiles
under both sets of permissions.

## Russian multiplayer text and LAN names (2026-12-14)

Confirmed from installed resources and rendered menus. No executable was
examined for this change. The Russian MFONTO5 sheet identified above and
MFONTO7 (SHA-256
`52cdeb4a111b7c1fd190017d4a1071111557a19ca9b9274e677f2aa65ad16778`)
each contain 123 frames. DPLAYSE and MULTIE use offset 31. Latin capitals
remain in place. The capitals А through Я occupy 0x5b through 0x79 with
no separate Й or Ё in this run. Lowercase English letters therefore select
Cyrillic glyphs, as do the square brackets in the generated ALT suffix.
INTROE textmsg 1 contains `gh][y d[fi[gcy`, displayed as НОВАЯ КАМПАНИЯ.
This identifies the installed translation. Other Russian releases may use
different encodings.

Reproduce with the LAN browser and the skirmish map list. Compare the
generated description for 4 KINGDOMS with the native race labels. Only the
generated strings and new input need conversion. Applying the same conversion
to script text would corrupt the existing Cyrillic. For new input the port
uses И for Й and Е for Ё. It uses NETOPTE's unused connection rows for
the player name. These choices describe the port.

Run `SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_menu` with
the installed resources. It checks the unadvertised setup, one connected
player in four reserved slots, name entry, exchange of both names, chat and
the final roster. Initialize the keyboard event member in the SDL union
so that the repeat flag is zero for a fresh key press.

## Combined campaigns, combat and multiplayer (2026-12-18)

This section supersedes the earlier claims about unsupported script forms,
campaign owners, damage from direct fire and the menu placeholder. Earlier
addresses in this file can refer to a different executable.

### Evidence and reproduction

| Input | SHA-256 |
|---|---|
| Russian DC.EXE | `1d626eb67245aafe4f3bdb76f5ae806715db780472b97a3e6458b7a340810161` |
| English EXPENG/EXP/EXP.EXE | `9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9` |
| Base GAMESTAT/GAMESTAT.TXT | `06a2e12f569a49854f5c6543930e72a68cae374b2dcbab0a283cde4ac345bdba` |
| Expansion GAMESTAT/GAMESTAT.TXT | `2aed41af311514e9c1ac85394bc2b5eb91ef76a82195d3334d67a4e84d6b2334` |
| Russian SCENARIO/MPLAYER/D2PLAY01.SCN | `35cce0ca2041ec6b9686bd00ebf41cea5c022dce8420905c604780e4d451b6fe` |

Both inputs are 32-bit Windows executables. Addresses below are virtual
addresses. EXP retains Watcom debug information. The register arguments,
absolute table references and conditional branches were checked against
disassembly, including cases where decompilation loses the argument values.
The Russian build differs from the earlier `008052f5…` reference.

**Observed in Wine.** A disposable copy of the Russian installation reached
the menu and encyclopedia on a 640 by 480 Wine desktop inside Xvfb. The
plain display failed to switch to 8-bit DirectDraw. With the AVI directory
present the old player reported a missing codec at avi.c line 950. The menu
comparison used the temporary copy without that directory. EXP requested
the original CD. The expansion evidence below comes from static code, data
and tests of this engine. No original gameplay timing trace was obtained.

The combined installation has 30 campaign, 14 training and 16 expansion
missions, 55 MPLAYER maps, seven EXTRA variants and one demo. The first
106 declared GAMESTAT rows match the generated base table and the first
106 rows in the 118-type expansion. The expansion also defines types for
which the port has no actor. The Russian D2PLAY01 has infantry and leaders
at both starting positions, two cities with towers, eight vents and a type
37 research site. The previous 21-object fixture expected a Sarge and an
Osprey. The movement test retains the original blocked cell at (68,76)
and creates the test pair only on the edition without them.

### Trigger execution

**Confirmed.** Base `0x43aca4` and EXP `trigger_do 0x456977` scan 128
numbered slots. Kind zero runs only with a nonzero remaining life count.
An activation consumes one byte of lives after executing the commands
(`0x43acd5`, `0x4569fe`). EXP `trigger_trip_wire 0x456a12` does the
same for kind one (`0x456a8b`). Thus `norm 0` is dormant. Treating it as
negation or treating the ID as a file position is disproven by HUMAN05,
HUMAN11 and the two different completion orders in AERO06. HUMAN12 writes
two lives and ALIEN08 writes 99.

Base `0x43ae2c`, EXP `0x456b9f` and `0x458316` read the trigger
definitions. EXP `loadmap 0x47339d` reads a byte per cell, shifts it left
10 bits at `0x473cfc` and writes the reversed row at `0x473dc3–0x473de8`.
The two leading MTG bytes are width and height. Offset
`2 + (height - 1 - y) * width + x` gives the trigger ID. The movement
paths at base `0x415033–0x41503e` and EXP `0x41e909–0x41e93c` dispatch
that ID. A message, beacon or drop coordinate is insufficient to identify
the region. AERO04 ID 1 covers 32 cells and COUN04 ID 6 covers 30.
Of 127 trip definitions, 119 have cells. No cells were found for AERO01
7/8/9, AERO02 10, ALIEN01 7, ALIEN04 13, HUMAN03 20 and HUMAN14 2.
The port leaves those definitions inert until evidence of another source
is found. It samples cell changes after movement, so it has no first-frame
proximity activation.

Base `0x439a24` and EXP `evaluate 0x4548e3` use a word stack. EXP
reads object bytes +6 and +7 for type and side. The counter is game
clock +0x52c shifted right four bits. The implementation uses the same
16 by 66 ms boundary on the fixed 30 Hz clock. Comparisons are signed,
arithmetic wraps to 16 bits, conjunction and disjunction are bitwise.
Random draws use the simulation RNG. The native stat dispatches are
`0x454dfb` and `0x454e40`. Stat arrays use player strides 0x30 and
0x820. The latter has a 0x10 stride per type. EXP `0x455bd6` writes
team zero, type statistic 2 for `setarray`. EXP `0x45acbb–0x45ad4a`
increments the attacker's kills, victim losses and typed loss counter.
`0x423146–0x4231cb` counts active dynamic objects of sides 0–7, including
the training sight marker. `0x42349e` writes one minus the daylight
phase. Initial money, mining and base credits feed cumulative income
at `0x4266fd`, `0x41bd45/0x41bd91` and `0x423603`.

**Port decisions.** ALIEN02 block 8 omits the life count. Treat it as one.
HUMAN09 contains `b(1,3)&&==0`. Ignore the extra conjunction. The
retail error paths for those two inputs remain unverified. The interpreter
compiles expressions, validates argument counts, limits parser depth and
checks stack and index bounds. The single-argument multiplayer bail form
still delegates to multiplayer elimination.

Before this change six campaigns won within six simulation ticks
(HUMAN04/05/11 and ALIEN03/07/08). The old parser recorded 151 unsupported
conditions and 160 unknown commands in 722 campaign blocks. The multiplayer
scan also misread `newrate2` as `newrate` and dropped the random expressions.
All 60 campaign scripts now parse without rejected instructions. See
[the expansion cases](DC_COUNCIL_SCRIPTS.md) for separate outcome checks.

### Ownership, combat and production

**Confirmed.** EXP `mobiles_init 0x425ff8` stores the second AISlots pair
as the city origin. Each of five city entries contains the building level
and hit points. A negative-one health value selects the table default.
The level minus one selects the upgrade. The list terminated by -1 before
`%Depend` restricts products. The next list describes alliances. Campaign
objects keep their scenario team number. An enemy slot need not be Gray.
Native type 43 is a Sentinel, 49 a Medi-craft, and rows 69–76 are leaders.
Base `0x438838–0x438850` converts type +0xfc to an 8.8 multiplier.
EXP `0x41f398` checks Manhattan distance less than seven to each nonzero
city anchor for ordinary mobile deployments. Commanders and specialized
actions have exemptions. EXP `0x42a258` starts with 648 dynamic slots,
subtracts the registered wildlife budget, occupants without a city and
100 reserved slots, divides by producing cities and clamps to the per-game
ceiling. The initial ceiling is 150. The over-limit release path at
`0x41c6ce` returns the cost. The port counts its own active actors and
production releases, which can differ from the original slot allocation.

The weapon ID column is authoritative. WEAPSTAT has out-of-order rows.
Direct hits use the MBULLET class factor before impact, armor and the
daylight penalty. The older assumption that a 100-point infantry weapon
takes 100 HP off another infantry unit was wrong. Its class factor is
64/256 against infantry and 12/256 against buildings. Integer truncation
gives 25 and 4 HP before the later factors. A zero multiplier excludes a
target. Projectile splash retains its own factors.

EXP `0x422b14–0x422b34` replenishes ability charge on 32-tick boundaries.
`do_commander_effect 0x42014c` scans both layers, stores 20 plus the low
four random bits at +0xd6 and a commander reference at +0xd8. The effect
counts down at `0x422b6c`, bypasses scatter at `0x41ace3` and supplies
the impact factor at `0x45bcad`. The port stores the rank multiplier at
activation. `object_deploying 0x420c84` switches types 4/12 and 77/78.
Secondary fire uses `0x421194` and `0x42133e`. Artillery uses the
primary gun. The other actions require full charge. Sarge and Gorrem
also require their second weapon upgrade.

EXP `detonate_missile 0x45ae41` codes 5–7 give two Troopers, then add a
Reaper and a Barrager by rank. Codes 8–10 request four, six or eight
abductions from `get_close_guys 0x41fefe`. The original uses pickup flights
in batches of three. The port now stores the intended passenger IDs and
dispatches the same groups through the existing flight states. Blocking
effects run at `0x45b4d6` every fourth missile step and damage occupants
every 64 steps. `0x45be0e` calls the missile tick four times. Ground
reservations clear after 0x348 steps. The engine tracks overlapping
effects separately from permanent terrain. N1.FIN and HAZE.FIN are the
NAPALM and BEES banks listed in ANIM.DAT. Secondary launch animations,
exact waiting times and the original passenger animation remain incomplete.

### Economy, encounters and AI

EXP `0x401b2d–0x401b87` installs quantity, flow, eruptions, renewal,
storage and artifacts as statistic zero for indices 1 through 6. The
activation paths at base `0x43a144` and EXP `0x455786` find a type 40
vent by its exact SCN cell. The two rate commands have different argument
order. `setmoney` restores stock. Type 37 sites register by coordinate,
then accept ordered rewards at `0x45912a`, including `artifact` and
`reinforce2` for side eight. `0x4591ba` takes the oldest entry.
`research_check 0x41b0cc` tests a stationary 6/14 worker and city slot 4.
The interval resets to 0x1c2 ticks. ARTF.FIN label POOPSTAND0 borrows
LEFT.SPR cells 10–13. The merged campaign data has 241 artifact records
at research sites. Four actors of types 65/67 and one type 68 are outside
registered sites.

EXP `guard_stuff 0x41ce8f` dispatches the sixth SCN object value to
`do_capturable 0x41c466`. A 5-by-5 scan checks air before ground every
fourth tick. Mode 1 hands a captive to player zero, mode 2 credits the
collector with the object's HP and removes it. `0x45851f` increments a
capture-event counter. The separate event array, respawning wildlife,
exact cache placement, full artifact abilities and exceptional tower rules
are still open. `0x4586ba` stores registration data in 0x28-byte rows.
`0x458851` sums the fifth SCN value of the registered sources.

EXP `ai_type` at 0x49edd4 points to Bozo, Banzai, Krusty and Passive
(0x4a0d10, 0x4a0d3c, 0x4a0d90 and 0x4a0db4). `0x424c23` selects from
weighted tasks. `0x424da1` schedules owners. The observed campaign AI
modes are 0, 3 and 4. Mode 4 guards keep scripted routes. Mode 3 uses
the existing economy and army planner. `init_kai 0x468c13`,
`ai_krusty_msg 0x468e78`, `ai_get_type 0x4771ef` and
`done_troops 0x4775f3` establish the four production weights used by
the scripts. They multiply unit counts, and the lowest available score
wins. The shared opening plan, wave dispatch and attack target of a group
without a city are approximations. The original zone planner at 0x477bd9,
attack at 0x47a7e9, defense at 0x47b2bb, capture at 0x47b8bd and scout
at 0x47c0fe still need comparative traces.

### Interface, saves and test coverage

EXP `do_encyclopedia 0x402c24` reads three groups of 10, 10 and 5 entries.
The text viewport starts at (20,106), size 238 by 356. The picture starts
at (303,13) with a 33 ms step. Buttons 1, 2 and 11 choose the section,
7/8 change entries and 9/10 pause and play. The Russian CD uses its own
glyph encoding. Keep the text bytes and process color markers separately.

New saves keep a versioned progress record and reconstruct instructions
from the map's files. Version 1 archives contain 217300 bytes of parsed
script data, including 64 records of 3060 bytes. The old format did not
record all counters, conditional lives or activations. Migration can
recover only recorded values. A pre-change HUMAN02 save at tick 300 was
loaded, saved again and loaded successfully. The archived worker and AI
state remain part of the engine save. Cross-platform original CD saves
and original network sessions are outside this compatibility path.

Run from the repository root with combined resources under data/DCOLONY.
Set both SDL drivers to dummy. The quick suite checks starts, one defeat
condition per mission and both introductory tutorials for each race.
The full campaign test also issues
normal purchases, movement, deployment, harvest and attack commands
through victory on all 14 tutorials, HUMAN01, HUMAN02, HUMAN06, HUMAN11,
HUMAN14, ALIEN01, ALIEN02, ALIEN05, ALIEN09, ALIEN14 and COUN04.

A separate test injects events for the 20 other base missions and all
16 expansion missions. It checks losses, final city slots, disabled blocks,
timers and entry into MTG regions. COUN04 runs in both sets. These fixtures
do not count as played victories. Trial orders on AERO01 lost the commander.
The [later full run](#campaign-coverage-with-ordinary-orders) adds
playthroughs of the remaining 35 missions.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make test-dark-colony
make build/bin/tests/dark-colony/test_campaign build/bin/tests/dark-colony/test_lan_start
build/bin/tests/dark-colony/test_campaign
build/bin/tests/dark-colony/test_lan_start
make test-network
```

The multiplayer tests distinguish human nodes from the eight simulation
slots, including AI and AI+. The interactive UDP driver can predict empty
commands for at most two seconds, then waits. Confirmed late input restores
a checkpoint and replays the intervening ticks. The headless model remains
a lockstep comparison. Direct loopback, lost, duplicated, reordered and
delayed inputs are exercised separately. Neither a second physical host
nor original DirectPlay interoperability was used.

### COUN04 movement and abduction follow-up

**Observed and corrected.** Three Gorrem given the same route through
(35,55) left two actors oscillating between (35,56) and (35,57). The
next leg was traversable at the cell center. Lateral separation repeatedly
invalidated it, returning both walkers to their approach points. Reuse
the existing constrained-lane rule for Dark Colony movement class zero
only for moving pairs sharing an order or destination. Applying it to
unrelated orders also displaced the mine formation in training mission 3.

**Disproven.** The second argument to `abduct 5 0` does not transfer the
captured commander to side zero. EXP `activate 0x455786` uses team five's
commander ID and calls `start_dropship 0x4226aa` with the extracting side.
`do_drop_ship 0x421ff7` approaches to within one cell in Manhattan
distance. `start_abducting 0x41ee68` then sets object state +0x2c to ten
and the caller removes it from the map. The former transfer made the
second commander a player casualty. Block 1 ended COUN04 despite the
original commander being alive at (17,48) with 800 HP. The full
`test_campaign` route now checks all three walkers clear the turn and the
player's commander survives through the destruction of the 18 prototypes.

**Sarge firing.** The native SARG sheet has 198 cells. SARGFIREA0 spans
FIN frames 72 through 78, starting at logical frame 270. The port defined
the attack pose but had neither a transition to it nor a hit action.
`test_support_combat` now runs the ordinary ticker against a Gray at
range two. It checks the firing state and 200 damage. The exact muzzle
frame in the retail sequence remains unverified.

### Establishing the first base on ALIEN10

**Confirmed.** In ALIEN10.SCN (SHA-256
`8055810eaa2db00c6f07b64e806540f054514dfb616afad886d89f71ed8c00b7`),
team zero has an empty city at (119,6), a type 89 link and five type 90
energy stores with capture mode 2. ALIEN10.TRO (SHA-256
`fb00f5b2c26ae45cc3beacb86958b67161c6f5f215c6e0f4ccd86c03a32acda2`)
sends the commander after counter 20. Block 0 loses the mission if the
city is still empty after counter 180. DEPEND rows 0 and 14 each cost
2000, have no prerequisite and use controls 206 and 205 respectively.

EXP `make_building 0x427586` reads the building slot, level and team.
At 0x42760a–0x42763f it refunds a matching full-health slot. Otherwise
it updates the hit points and level, then calls `Sync_Building` at
0x4276ac. At 0x45f814–0x45f855 the slot location uses the team's
origin at +0x30/+0x34 and the offsets at 0x4a05d8. No producer object
is required for slot zero. See the base city constructor above for
the corresponding DC.EXE calculation.

**Reproduced.** After moving the commander to (124,6) the balance rose
from 1500 to 5500. Buying the hive left 3500 and one queued order, with
no producer to consume it. The game lost at the deadline. The purchase
now uses the scenario's own site and starts BIOHIVBUILD0 at (117,6.46875).
The test orders a worker, waits beyond the deadline and verifies active
play. It also checks the no-build defeat and rebuilds the destroyed Exo
Center in HUMAN02 via the model interface. Neither path permits double
charging. No repair of a damaged standing slot is asserted here.

## Wildlife, artifacts and resource extraction (2026-12-18)

This section uses the Russian DC.EXE and English EXP.EXE fingerprints
under [combined campaigns](#combined-campaigns-combat-and-multiplayer-2026-12-18).
The evidence comes from their supplied game files, the EXP Watcom symbols,
the disassembly and local engine tests. The earlier limits on creature
placement, tower selection, resource theft and artifact activation are
superseded below. Original DirectPlay and CD save formats remain outside
the open-rts save and LAN protocols.

### Wildlife and expansion objects

**Confirmed.** EXP `mobiles_init` at 0x42700a–0x42702b sends SCN records
with side -1 to `renat_source_register` at 0x4586ba. ECX holds the fifth
field. The last field is not the population. There are up to 25 records
of 40 bytes, each with a count under ten. `Tick` at 0x42347c and 0x4234d3
runs `renat_handle` at 0x4588d1 every eight native ticks. An uninitialized
source fills every slot using side 9. `set_troop_around` at 0x425bcf calls
`find_clear_spot` at 0x4259de, expanding by square, X then Y, checking the
ground and flight layers separately. A surviving wild creature rolls for
a destination with mask 3, then uses two low nibbles minus seven as
relative coordinates. A source rolls for one replacement with mask 127.
The replacement exits the whole handler. Recruitment preserves the
source reference. EXP `Acquire_Target_Range` at 0x44a817 has a separate
sight rule for side 9 and excludes sides 8 and 9 from automatic targeting.

**Implementation.** The actor retains a source ID in the previous fixed
dropship payload area. Restoring a game reconstructs counts from living
actors. The engine uses its own path planner and the animal's sight range.
It skips an out-of-bounds destination and preserves a current attack.
These details differ from the original retry and guard state machines.
COUN04 has 11 groups of 4, 3, 5, 8, 6, 5, 4, 4, 6, 7 and 5 snakes.
The campaign test checks each group, removes one creature and exercises
replacement across random table phases. A ground squad now has to cross
the northern corridor while the snakes are present.

All 12 extra GAMESTAT rows, 106 through 117, have engine types. EXP
`activate` at 0x455b2d sets team +0x28 relative to game +0xb98.
`Sync_Building` at 0x45f71a–0x45f72b replaces type 81 with 112 for those
teams. AERO08 marks teams 3, 6 and 4. The port updates a standing tower
when the script runs. The exact retail redraw boundary remains unknown.
PIMPTOWRSTAND0 starts at FIN frame 0. CARR.FIN contains the four stand
labels at 0, 16, 32, 48 and move labels at 64, 80, 96, 112. CARB.FIN
has their death labels at 16, 37, 58, 79. The SCN survey found no
original mission placing the final three variants.

### Five deployable artifacts

**Confirmed.** EXP `deploy_check` at 0x41f398 exempts types 63–65 from
the city distance check. Types 66–67 still use it. `start_deploying` at
0x41f551 and `object_deploying` at 0x420c84 dispatch these effects.

| Native row | Original behavior and evidence |
|---|---|
| 63 LENS | Gun 46 has 8000 damage, class 6 and BOOMSTAT row 11. Its 7 by 7 percentages match the mine kernel. LENSDIE0 spans FIN frames 81–117. |
| 64 MAKT | 0x41f22c lowers the source by twice the native speed before deployment. 0x41fb6e scans both layers within seven cells per axis. 0x41f819 and 0x41fa31 attract mobile objects using the 8.8 Manhattan norm. The step uses 65536 divided by the remaining distance capped at 1024, then divides the vector product by 512. Objects disappear below 256. |
| 65 LUNA | 0x41fcd2 writes 25 plus five random bits to object +0xd0 within the same square. 0x44ad63 bypasses alliance filtering during acquisition. 0x422b3b–0x422b6c decrements +0xd0 and the inspiration timer +0xd6 every 16 native ticks. |
| 66 HYYK | 0x42084e creates four copies alongside the source. 0x42058d descends before bouncing. Contact costs 400 HP, except for a city module with at most 600 HP. The next direction changes by 48–79 heading units after 4 or 12 steps or a collision. The 33rd bounce ends the flight. |
| 67 TEKT | 0x4203cf visits the square of radius 128, in X then Y order, ground before air. Creatures on side 9 join the deploying team. The budget reads the troop ceiling at game +0x528 and stat 6. |

**Port decisions.** The attack animation action fires on its first
image only. In particular SARGFIREA0 previously hit on every image.
The port uses standard damage and death processing for ricochets and
the map's actual bounds for motion. Maktor excludes transport flights.
LunaTek changes target acquisition. The exact native missile targeting,
corpse effects, angular variants and sound timing still need runtime
comparison. `test_support_combat` runs the five activations, checks allies,
edge distances, both layers, the building damage threshold and expiry.

### Extractors and siphons

**Disproven.** SARGSTL and PSYCSTL are resource siphon modes.
`get_close_mine` at 0x420a00 inspects offsets 0 through 11 and tangents
-22 through 22. It requires a visible extractor of a different owner.
`object_deploying` at 0x42107e–0x4210b3 binds types 77 and 78 to types
47 and 48. A second siphon cannot take the occupied slot.
`stealing_check` at 0x41bdc7 releases a missing or undeployed target.
The snapshots use the original SARGSTLSTAND14 and PSYCSTLSTAND14 poses.

`object_venting` at 0x41b86f scales the yield, splits it with integer
division when tapped, and deducts the full scaled yield. Both recipients
require their own city slot zero. At the final extraction threshold the
worker takes 270 damage. The port uses its live harvest phase as the
deployed indicator. The original passive attachment countdown in
`vent_check` at 0x41b4ab and the exact deploy and retract transitions
have not been matched frame for frame.

The ALIEN11 test frees the two Gorrem, uses the enemy's extractors to
finance the first Brozaar and then attacks the human base. The focused
economy test covers an odd flow of 25, two shares of 12, refusal of a
second link and restoration of production when the link is broken.

### Reproduction

Use the combined installation as `data/DCOLONY` and both SDL dummy drivers.
The ordinary route tests use scenario knowledge for targeting. They issue
movement, stance, deployment, harvesting, recruitment and purchase orders.
They never inject resources, delete objectives, alter AI or force outcomes.
The separate trigger fixtures inject events and stay out of the victory
count. Save version 3 appends state IDs while keeping the actor stride.
An original version 2 COUN04 snapshot at tick 150 loaded under version 3.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make test-dark-colony
make test-dark-colony-campaign TEST_JOBS=4
build/bin/tests/dark-colony/test_campaign --play=ALIEN11.MAP
```

### Approaches, armor and the combined campaign suite

**Reproduced.** A unit pursuing the Breed Pod on COUN08 asked for
(15,66.3125). This intersects the edge of a blocked cell. The path
finder resolved it to (15.5,65.5), inside the firing range. The mobile
thinker then discarded the route because the two cell indices differed.
On ticks 3153, 3156 and 3159 unit 44 was at the same fixed coordinates
(2879064,5403032) and repeated the same request. The test in
`test_campaign` checks the slot and the resolved firing point. The game
keeps such a route only for stationary targets, with the original goal
obstructed and the existing destination within weapon range. Warcraft II
uses its own existing siege approach through the same hook.

With no player input from the same five-second starting point on COUN08,
a local native run of 230 additional game seconds took about 46.7 CPU
seconds before this change and 3.8 afterwards. The final five-second
sample had 78 queued orders and approximately 44000 node expansions per
tick before the change, then zero queued orders and about 4300 expansions.
These measurements include the resulting changes to the course of battle.

**Confirmed.** EXP `vent_check` at 0x41b4ab switches worker types 6 and
14 to 47 and 48 while extracting. Both deployed rows use MBULLET column
6. The mobile column 5 receives ten times the damage from a class 1
weapon. On D2PLAY05 the first AI Brozaar at (67,31) consequently died
before a second purchase. Restoring the deployed class changed its HP
at second 20 from 50 to 740 and the AI completed four purchases within
five minutes. The test suite also checks the deployed class on a tapped
vent and the income ratio of AI and AI+.

The expanded ordinary-order suite combines 25 routes in `test_campaign`
and individually selectable `--play` cases in `test-dark-colony-campaign`.
The AERO01 route dispatches three starting scouts to separate hives and
uses the resulting scripted reinforcements. The player has no city there.
The order tests are native simulations. WASM startup coverage is measured
separately. The original CW CD runtime remains unverified.

### Krusty scheduling, task goals and sight

These results use the Russian DC.EXE and the English EXP.EXE identified
in [combined campaigns](#combined-campaigns-combat-and-multiplayer-2026-12-18).
The following addresses are EXP virtual addresses unless marked otherwise.

**Confirmed.** `ai_init` at 0x424b05 sets the owner cursor to zero.
`ai_tick` at 0x424da1 visits every enabled player on native clock 4.
Thereafter each multiple of four advances the cursor modulo eight,
including inactive slots. An enabled owner gets a turn every 32 native
clocks. This corrects the earlier assumption that every owner thinks
every four engine ticks. `ai_player_tick` at 0x424c23 makes a weighted
random draw per task. The Krusty descriptor at 0x4a0d90 points to the
single pair at 0x4a0d80, `ai_task_eval` (0x468b19, weight 1) and
`ai_task_run` (0x468d78). Initialization at 0x468c13 sets up attack,
defense, capture and scouting, then loads the default goals at 0x477894.

**Confirmed.** `dgoals` at 0x4aeaa0 (EXP file offset 0xac6a0) has
18 twelve-byte records, each with a predicate, action and argument.
The argument words in the Russian executable at file offset 0x81a30
match. Run these commands on the supplied files to inspect the two tables.

```sh
od -Ax -tx4 -j 0xac6a0 -N 216 EXP.EXE
od -Ax -tx4 -j 0x81a30 -N 216 DC.EXE
```

The arguments are `8 1 0 5 1 3 10 2 15 4 2 20 7 6 30 5 200 0`.
`general_run` at 0x478fa0 combines the four rosters and pending orders.
`satisfy_build_goals` at 0x478f18 runs the action for the first unsatisfied
goal. `is_exploiter` and `done_exploiter` at 0x47725f and 0x4772a6
request one and then two workers. `is_troops` at 0x477570 compares slots
0, 2, 3, 4 and 5 against 5, 10, 15, 20, 30 and 200, subject to the troop
limit. `ai_get_type` at 0x4771ef maps 8–15 to 0–7, 49/50 to 7, 41/42
to 1, and other types above 15 to 8. `done_troops` at 0x4775f3 uses
default weights 1, 2, 1, 2, 4, 2, excluded, 4 in slot order and selects
the first minimum by DEPEND row. Script messages at 0x468e78 change
individual weights.

`is_building` and `done_building` at 0x47735a and 0x477407 select a
race-specific DEPEND row using `building_depend` at 0x4aea58. The pairs
in table order are (1,15), (3,17), (5,19), (2,16), (4,18), (6,20),
(67,41), (69,43) and (0,14). The first goal uses index 8. Two pairs
are research in the installed data. `dep_check_building` at 0x44e4be
checks class zero and the slot flag at player +0xc14, also read by
`dep_building_exists` at 0x44e46a. The presence of those two indices
alone does not establish that the AI buys both upgrades.

**Confirmed.** `ai_compute_zones` at 0x477bd9 scans 800 actors. At
0x477eec–0x478041 it uses four bytes per actor at AI +0x1202 for the last
seen X, Y, type and team. Looking at the old location can clear a stale
entry. `init_zone_locations` at 0x47849a builds 18-byte zone records,
follows the PTH next hops at map +0x884a8 and searches around the integer
centroid, Y before X, up to radius 99. The PTH file has 256 by 256 next
hops followed by one zone byte per cell in simulation row order.

`get_threat` at 0x479b42 expands the route through neighboring zones.
`compute_army_strength` at 0x47a21d uses MBULLET class factors, a
multiplier of 25 and an air denominator of 50. `krusty_attack_think`
at 0x47a7e9 extends the station frontier by three zones. The comparison
at 0x47a3b3 weighs reachable threats, conflict and unarmed targets.
0x47af73 registers two attack groups. 0x47ad3b compares the per-class
counts multiplied by the one-based group number, then group sizes.
`scout_priority` at 0x47c083 gives an empty scouting group an extra
1000. `scout_handle` at 0x47c0fe uses a vent on a quarter of draws,
selecting among live vents with a low-byte threshold of 256 divided by
the running count. Another path searches passable random cells.

**Implemented and tested.** In a cityless campaign raid the team now
uses its own shared vision for mobile targets. Fixed type 47/48
installations remain objectives even when the actor carries a movement
flag. HTRAIN3 has one at (24,18). If no objective is known, one idle
attacker scouts. The choice of the fastest available attacker and the
retry bound of one random-table cycle are port decisions. The scout
samples native owner slots at the existing engine think cadence.
`test_campaign --quick` isolates the raid, checks that a second pass
does not consume another draw and then shares vision with the raiders.

**Limitations.** The faction openings, economic orders, defense and
ordinary waves still use the shared planner. A trial replacement using
the default goals and a partial zone planner changed training outcomes
and failed several established assault routes. Both a direct march
toward unseen actors and sending an entire wave to a randomly chosen
scouting cell are unreliable substitutes for the original group logic.
Full intelligence records, attack groups and retail dispatch timings
remain unverified in a live retail match.

### Campaign coverage with ordinary orders

**Observed in open-rts.** The combined installation above produced 60
distinct victories in a native run. The ordinary test runs 25 routes.
The other 35 run in separate processes selected by `--play`. The two
parts together cover HUMAN01–15, ALIEN01–15, HTRAIN1–7, ATRAIN1–7,
AERO01–08 and COUN01–08. Each map starts separately. The test player
knows the map, inspects the simulation to choose destinations and issues
normal commands. No scripted injection fixture counts toward this total.

| Map | Evidence and order sequence | Victory tick |
|---|---|---:|
| HUMAN08 | Send the starting aircraft to the captive groups, then research both infantry tiers. | 79800 |
| ALIEN10 | Recover supplies at (124,6), build the first hive and use ranged reinforcements when melee units cannot reach the remaining slot. | 59820 |
| ALIEN12 | Retain active extractors while new vents open and reserve funds for a second Brozaar. | 43500 |
| AERO03 | Use the vent at (151,58) when block 1 changes the flow. | 38400 |
| AERO04 | Visit the capture region and open new deposits without recalling working miners. | 99600 |
| HUMAN15 | The SCN record `67 72 68 0 1 0` places Toxx with one HP. Build the research bay and let Medi-Crafts repair it before sending it against the three cities. | 53700 |
| AERO08 | Block 4 awards Urur at (96,59) after the fall of team 6. Keep it on defense through the counterattack. | 76800 |
| COUN08 | Destroy team 3's transmitter at (8,6). Bring Vato back to protect the city while the field army attacks all five teams. | 79800 |

The times above describe one deterministic set of test orders. They
are not retail time requirements. The aircraft in the final three maps
use native types 68, 107 and 106, respectively. Their GAMESTAT entries
share weapon 47. The two expansion types have 3200 and 1600 base HP.

**Separate UI check.** `test_results` loads each of the 60 maps and
injects victory and defeat independently to exercise the actual debrief
buttons. All 60 defeats returned to the same map. Victories gave 54
successor maps and six campaign endings. The test is independent of the
battle results above. It cannot certify every manual click, original
movie transition or multiplayer game on separate computers.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make test-dark-colony-campaign TEST_JOBS=8
make build/bin/tests/dark-colony/test_results
build/bin/tests/dark-colony/test_results
```

## Edition comparison and reproduction (2026-12-19)

### Inputs and scope

The [local media fingerprints](../REFERENCES.md#dark-colony) identify the
images. The new executable comparisons used the following SHA-256 values.
The addresses below refer to the English EXP.EXE identified there.

| Source | SHA-256 of executable |
|---|---|
| UK DC.EXE | `65028ee7dca7db0fffd32160e282a5b360d8cf505fd55b53d1002063357a582b` |
| UK DC16.EXE | `3159a24c69b4299e668d981daca0a21f5a8c1ade7bcc48c9f89379450d27762f` |
| English ENGEXP.EXE | `2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92` |
| ReBuild English | `7c003f85d902dc025d05ab4c5b8f754cd7568bafdf60af6866e8dbcc9b2d57f1` |
| ReBuild CW, identical to ENGEXP16 | `3b930ba92cfd07ab4403c499d5251d604e660f4e8b092303691315e13a1737f4` |
| ReBuild New World Studio and Nasha Marka | `363558f8ccbf9e857b0deda0b4a4ba659c6eb563234689cd629250fbfd69623a` |
| ReBuild Fargus | `6828180cdcbd007020f0a591b0580c6d6df2230589e701b29eb966d49bf2e65b` |

**Confirmed by launch.** Original Russian and UK DC.EXE reached the Human
briefing, HUMAN01 landing and troop deployment in an isolated Wine desktop
at 640 by 480. English ENGEXP.EXE reached the AERO01 briefing and landing.
The expansion data disc was exposed as a CD drive. In these tests the base
game stopped in ddex4.c line 840 with the GDI renderer. Wine's GL renderer
and backbuffer mode worked. Intro files were omitted from temporary launch
copies during navigation checks. These observations supersede the earlier
CD prompt as a blocker to observing the first mission. They do not measure
an uninterrupted playthrough, drive audio, AI decisions or internal ticks.

**Confirmed by file comparison.** The 3556 Inno entries form five ordered
sets. Some have the same destination but distinct contents. Merging all
collisions would mix languages. The two Russian builds with identical
executables have different data. Packaging uses separate trees for the
installed RU game, UK, their combinations with English CW and five ReBuild
variants. ReBuild was unpacked without executing it. No Windows program
is required by the engine. A nested EXP tree also works without flattening.
For a missing name the DOS fallback requires a unique case-insensitive
match at each component. The extra scenario folders MULTI~13 and MULTI-~1
are aliases for EXTRA, distinct from MPLAYER.

Ignoring comments, final FF markers, case and whitespace gave identical
base GAMESTAT, WEAPSTAT, DEPEND, UNITID, MBULLET and BOOMSTAT rows on all
nine trees. No different balance rule was established for those tables.
The expansion retains its own 118-row GAMESTAT for expansion scenarios.
UK includes D8PLAY07. The two D4PLAY09 versions have different MAP and
PTH bytes. The UK and English ReBuild group includes their CW variants.
The five other variants agree with each other. SCN translations alone
are insufficient evidence for a gameplay fork.

At setup the engine hashes PTH, SCN gameplay lines, compiled TRO
instructions, trigger ranges and trip cells in addition to the existing
map and world state. SCN lines 2 and 3 hold a filename and a localized
title. Excluding them and MSG strings allowed compatible translations to
join. The packaged rule tag is derived from the six base tables. These
checks do not imply that arbitrary modded scripts or databases work.

### Campaign records and presentation

**Confirmed in code and tables.** EXP 0x401010 and 0x40101c (file offset
0x410) hold 10, 100, 400 and 5, 10, 15. The same threshold sequence occurs
in all 18 indexed executables. At 0x405548 the debrief combines stat 11
with carried experience at +0x1508 and advances at most one rank. At
0x45ad4f–0x45ae34 it is the first commander's proximity (Manhattan
distance below 20) that matters. The direct kill count at 0x45acb6
and the sum for types 69–72 or 73–76 at 0x40482c serve a different
purpose. Medal conditions include victory, 15 commander kills, 30 with
the earlier award, 80 cumulative kills, scene 14 and scene 7. The Gray
frames start six later. The rank frame at 0x403dd8 adds four for Humans.
The rank names reside at 0x49e70c and 0x49e71c. The player setup at
0x4014a6 writes rank at +0x19c0. The spawn path includes 0x4251f4.

**Engine behavior.** Award evaluation has no side effects on redraw.
Only starting the associated next map carries the result. A defeat
retries with the pre-mission record. The open-rts ORTSDC1 version is 4.
Earlier versions 1 to 3 remain readable. The new mission progress
record appends career and counters after the version 2 fields. Restoring
an older record clears the extension. Test with `test_results`,
`test_menu_actions` and an earlier open-rts save. Original binary save
files are outside this compatibility contract.

The first INTROE label distinguishes the three Cyrillic font layouts.
In hex the Fargus key starts with 59 4a 44 46 5a, Nasha Marka with
48 4f 42 41 51 and New World Studio with 67 68 5d 5b 79. Preserve the
encoded bytes of ENCYCLO.TXT titles. Converting them a second time
lost the high bytes in Fargus. Only generated and typed strings need
the appropriate conversion.

EXP do_scenario2 0x403852 uses the pair of planet sheets at (34,26)
at 0x403b21 and 0x403b2d. The sequence at 0x40408b–0x404137 forms the
planet, rotates to the scene frame, then animates EPIC at the recorded
position. The picture code at 0x43a553–0x43a5c4 uses 50 and 45 ms steps.
The training data also selects the Earth pair.

The earlier observation about stripped text colors is superseded.
`do_story_board` 0x4029d1 and `do_scenario2` create typewriter windows.
`create_tty` 0x43854e reads ~0 through ~7, wraps to a fixed grid and
keeps separate selectors. `do_tty` 0x4379ae advances when elapsed
milliseconds strictly exceed 1, starting at index 4. It calls
`ShowCharacter` 0x438d2a with brightness 31, 28, 24, 20 and 16.
The port advances from elapsed time in 2 ms cells and lets manual
scrolling take over. This reproduces the observed color changes and
rolling view. Hardware-dependent frame cadence, cursor and overlays
are still visibly different in some captures.

### Computer opponents

Historical snapshot at 1a84944c. The [field controller](#krusty-field-orders-and-mission-checks-2026-12-19)
replaced this choice of economy and the shared waves.

The [Krusty scheduling evidence](#krusty-scheduling-task-goals-and-sight)
now drives production in ordinary matches and LAN. The campaign setup
offers the same schedule. `ai_player_tick` 0x424c23 also calls `mrand`
0x4196b1 for the single-task descriptor. Omitting this draw changed the
battle trace. All active seats start on clock four, including seat one
again at clock eight. The scheduler uses cumulative native 66 ms clocks.
The first unsatisfied goal permits only one order. Count pending units,
map deployed towers to their slot, exclude workers from the combat draw,
and use DEPEND order to resolve equal products of count and weight.
The second worker follows ten combat units. The earlier purchase counts
at ten minutes depended on a different worker schedule. The regression
checks first orders and owner slots, then samples sustained production
at 16, 20 and 25 minutes. The sweep counts completed units lost in combat.
A custom ruleset still uses its own technology goals.

**Inferred and incomplete.** Skipping the two non-building dependencies
matches the class check. The complete defense, capture, scouting, PTH
station and two-group attack controller has not been validated. Keeping
the previous campaign opening plans as the default preserves the 60
verified order routes. Switching only the economics initially broke 12
routes. Eight were recovered with different orders or timing. In Krusty
mode the HUMAN15, ALIEN15, AERO01 and AERO08 routes still fail. These
are losses of the test player, not proof that a mission is impossible.
The shared planner still has different intelligence and target selection.
A full run in the default mode starts each map independently.

The headless Dark Colony world now runs the scenario and outcome checks
before AI, as in interactive play. Both paths use the same production
ticker. Other games keep their existing order.

### Audio and video

The supplied NRG's NER5 footer leads to DAOX. Track records start after
22 bytes and have stride 42. For audio tracks 2–5 the sector size is
2352 and mode is 7. The index 1 and end offsets are the following
half-open byte intervals.

| Track | Start | End |
|---|---:|---:|
| 2 | 532742688 | 558943968 |
| 3 | 559296768 | 597686112 |
| 4 | 598038912 | 631293840 |
| 5 | 631646640 | 668638896 |

EXP Win_Start_Scenario_Music 0x442de5 and Win_Do_Scenario_Music
0x442e73 start with 2. MCI SetTrack 0x470e70 seeks and starts play
without an end track. The scenario and ambient paths include 0x42ad82
and 0x446520. Continuous playback through the audio portion is inferred
from these calls. Restart latency and physical CD playback are unknown.
See [audio routing](DC_COUNCIL_AUDIO.md#mixed-mode-cd-and-expansion-weapons).

**Confirmed from packets.** Localized Cinepak streams also use 00db.
1508 pictures have a 24-byte record tagged FD before the two strips.
For example Fargus ATRAN4 frame 16 has the record after the ten-byte
picture header. Seven movies count a longer audio tail in avih. The
video strh count matches their actual video packets. A zero-length
packet repeats one picture. Some Xvid files store sound after a picture.
Reading through the following audio before presenting the pending
picture removed a 1470-frame output deficit. End playback after the
longer stream, preserving the audio tail or silent video ending.

For the nine tested sets, SHA-256 deduplication gave 241 AVI and 441 WAV.
The bundled decoder presented 74327 frame intervals and submitted
109777998 stereo PCM frames. The probe checked the duration, frame count,
channel duplication, content checksum and source-bounded PCM position
at each video callback. Maximum error was 667 microseconds with
millisecond test-clock sleeps, with zero missing PCM frames at that
boundary. This measures callback scheduling. ABI 3 cannot report the
physical output position. Host buffering and underflow remain unmeasured.
PP.AVI is absent across the tested editions and is skipped.

### Reproduction

Use SDL2 development headers and the bundled movie backend. Set ROOT
and OTHER to the roots of two prepared data trees. Write temporary
traces outside the source tree.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make PLATFORM=embedded MOVIES=1 dc-compare
tool=build/movies/dc-compare
map=SCENARIO/MPLAYER/D2PLAY01.MAP
"$tool" --trace "$ROOT" "$map" 240 > /tmp/colony.trace
"$tool" --trace "$OTHER" "$map" 240 /tmp/colony.trace
"$tool" --trace "$ROOT" SCENARIO/HUMAN/HUMAN02.MAP 240 > /tmp/krusty.trace
"$tool" --trace "$OTHER" SCENARIO/HUMAN/HUMAN02.MAP 240 /tmp/krusty.trace
"$tool" --media "$ROOT"/AVI/*.AVI "$ROOT"/SOUND/*.WAV
make test-dark-colony-campaign
build/bin/tests/dark-colony/test_campaign --play=HUMAN15.MAP
```

The trace contains open-rts ticks, RNG, daylight, outcome, consistency,
player credits, kills, losses and actor state including positions, targets
and animation frames. It compares two engine runs. The 969 startup
combinations covered 123 distinct paths, 240 ticks each. D4PLAY09 alone
split into two trace groups. This comparison does not expose a retail
process's internal simulation state.

## Krusty field orders and mission checks (2026-12-19)

This supersedes the economy switch in the earlier edition comparison.
The source is the supplied English Council Wars EXP.EXE, SHA-256
`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`.
Addresses below are VAs. The Russian DC and UK tables were compared in the
earlier sections. Equivalent machine code across every release has not
been established.

### Confirmed control flow

* `init_kai` at 0x468c13 sets the first-sighting markers to FF. Its calls
  at 0x468cc0–0x468cec assign task IDs 2, 1, 0 and 3 to attack, defense,
  capture and reconnaissance, respectively. Their call order differs
  from their numeric execution order. `ai_task_run` at 0x468d78 performs
  the first allocation, computes zones, runs the general planner and
  calls four task records with stride 0x12fc. `general_run` at 0x478fa0
  includes the pending DEPEND orders in troop totals.
* `ai_allocate_found_resources` at 0x478a46 checks owner and unassigned
  object slots. It handles worker class 6, tower carriers and scout
  aircraft separately. 0x478b86 and 0x478ba8 test DEPEND rows 10 and 24.
  In the infantry alternative, 0x478c1f compares four times the scout
  count to the sum in the other two rosters. At 0x478c78–0x478cfe the
  initial split is 192/256. Assign the next unit to attack when its
  class count times 64 is below the defense count times 192.
  `attack_choose_minor` at 0x47ad3b uses a one-based subgroup multiplier
  and a factor of four outside regrouping. `defend_choose_minor` at
  0x47b618 gives the first defense group weight one, the others two.
  Both use total membership to resolve ties.
* `init_zone_locations` at 0x47849a takes the first SCN AI coordinate
  pair at player +0xbc8, falling back to +0xbd0 when either component
  is zero. Start distance is zero, unreachable distance FF. The first
  65536 PTH bytes hold the next hop for each ordered pair. Further bytes
  hold per-cell zones with zero blocked. A centroid falling outside the
  zone is corrected by scanning expanding squares in Y then X order.
  0x486d60 starts at the first positive zone within two hops of home.
* `ai_compute_zones` at 0x477bd9 stores X, Y, type and team at
  KAI+0x1202 with stride four. An unseen contact retains the previous
  location until that cell is seen again. 0x478041 filters peace
  relationships. An unarmed opponent with armor class other than 8
  increments the soft target count. Armed strengths in an 18-byte zone
  record oppose each other, with conflict marks when sides meet.
  0x47a21d computes group strength from the class slot, multiplying
  its population by MBULLET column 1 and 25 before dividing by row 1
  at the armor column, or 50 for air. For three infantry and two walkers
  the two integer terms are 9 and 50.
* 0x479b42 marks the path and its immediate neighbors, then expands
  through two more rings. 0x47a3b3 scores reachable zones with the
  distance from home, conflict and unarmed targets, divided by route
  threat with a minimum denominator of one. 0x47a7e9 extends the
  defense frontier by three and reconsiders an attack when twice
  the remaining group strength is at most the threat. 0x47af73 registers
  two groups. 0x47b2bb picks a nearby patrol station on one draw in
  sixteen and maintains defense destinations at extraction zones.
* 0x47b8bd sends one free worker toward an unreserved, unthreatened
  deposit by zone distance. 0x47c0fe evaluates enemy concentrations
  before choosing a vent or random destination. 0x4867cd tracks member
  progress, stationary counts and the location of the group's vanguard.
  It can deploy tower carriers after more than three stationary turns
  within two hops and stops waiting at 60. Calls at 0x486b00 and
  0x486b22 use orders 7 and 2. 0x410e26 writes this order to the command
  stream. 0x41eaf3 starts moving and attacking with order 7.
* EXP `guard_stuff` at 0x41ce8f calls target acquisition independently
  of the sprite's idle frame. During AERO01 a stationary open-rts
  Reaper in range of a Mind Hive stayed in state S_REAP_STND (214),
  with -1 frame ticks, a target and no cooldown. It never received
  another look callback. A separate stationary fixture measured unchanged
  4800 HP after three seconds. Running acquisition on the environment
  clock for armed mobile units in indefinite idle poses reduced the
  same target to 4773 HP and continued firing during the next interval.
  The original state durations and previous save signatures are preserved.
* The ALIEN15 briefing mentions deploying Portalis. 0x41f398 accepts
  68 and 105 at the deployment check, but the transition at 0x41f551
  and effects at 0x420c84 do not put those types through the five
  deployable artifacts' effects. GAMESTAT gives both weapon 47. The
  successful routes use movement and ordinary fire with these aircraft.

### Engine decisions and limits

All shipped scenarios now use the same controller for active computer
seats. Scripted guards and waypoints retain their orders. The engine's
generic rules-override interface remains available to synthetic tech-tree
tests. No player-facing switch, command-line mode or save setting restores
the previous strategy. AI+ keeps the original double income.

The map owns immutable zone geometry. The mission owns task memberships,
group orders and sightings by stable actor ID. The engine uses per-owner
checksums refreshed on decisions and recomputed after restore. A level
without a tactical turn still uses the short progress record. ORTSDC1 v5
accepts v1–4 and clears the obsolete selector. A v4 save from mcview
was loaded in the new ABI 3 module. Save and rollback use the same tactical
extension. `test_ai_skirmish` checks route cycles, threat overlap, slot
strength, two-group assignment, the pre-allocation rollback and corrupt
task IDs. `test_lan_start` covers a two-human, two-bot rollback.

This is a partial behavioral reconstruction. The engine uses its own
formation and movement planner, a bounded search for a clear zone,
stable IDs in place of fixed retail object slots and its own handling of
blocked orders. The retail air and ground influence tables, optional
alternate-route policy, per-unit delays, exact scout bombing choices
and every possible script message have not been verified end to end.
The tested TRO sets supply troop-weight messages. A static disassembly
and deterministic open-rts tests cannot establish identical tactical
decisions in a running retail executable. Missing PP.AVI and physical
output latency are excluded from this comparison.

### Winning commands

The four cases below run from a fresh mission on the combined RU/EN
tree. No state was injected into their battles. The test player knows
the scenario objectives and approaches and issues game commands.
The timings are individual order traces, not records of human play or
of one continuous campaign.

| Map | Orders used by the player | Victory tick |
|---|---|---:|
| HUMAN15 | Repair Toxx, keep the escort close and clear armed defenders before attacking modules in side order 4, 2, 1. | 23400 |
| ALIEN15 | Let Portalis approach from outside the first city. Engage in range, prioritizing defenders. Attack sides 1, 2, 4. | 16500 |
| AERO01 | Send three scouts to separate hives. Direct reinforcements to the nearest surviving hive and stop the repair aircraft near the fight. Keep the commander safe. | 13110 |
| AERO08 | Secure two deposits, train Reapers and infantry. Attack side 6 first. Start recalling the ground force before block 12 lands three enemy groups at home. Use Urur against 3 and 4. | 83400 |

An earlier attempt to rush the next hive with the entire AERO08 group
lost the player city. Keeping the commander with the ground defense
around (4,5) let the aircraft finish. In COUN04 the three Gorrem have
to clear the Reaper corridor before crossing the abduction trigger.
The previous constant march lost the escort at that choke point.

Run from the root with a combined installation and SDL2 development files.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make build/bin/tests/dark-colony/test_campaign build/bin/tests/dark-colony/test_ai_skirmish
build/bin/tests/dark-colony/test_ai_skirmish
for map in HUMAN15 ALIEN15 AERO01 AERO08; do
    build/bin/tests/dark-colony/test_campaign --play="$map.MAP" || exit 1
done
```

The previous 60-map victory count belongs to an older controller.
An unsuccessful sequence of commands is a regression in test coverage.
It establishes neither an unwinnable mission nor parity with retail.
Keep those failures visible in the full campaign target.

## Scripted harvesters in ALIEN11 and HUMAN10 (2026-12-19)

**Confirmed.** The English Council Wars EXP.EXE (SHA-256
`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`)
clears the waypoint field at +0xc6 on completion in `move_way_point`
(0x41ecb6). The call from `guard_stuff` at 0x41cf99 to `vent_check`
(0x41b4ab) examines the ground occupant through the low ten bits of
the cell. The tests at 0x41b6a2 and 0x41b6ab recognize Exploiter (6)
and Brozaar (14). The deployment paths write 0x32 at 0x41b6bb and
0x41b720 and use the deployed types 47 and 48 described above.

**Reproduced.** ALIEN11.TRO block 1 sets player income to zero and
sends three Exploiters to (75,24), (63,21) and (23,6). They reached
all three cells in open-rts but looped on a single waypoint. The
allocator correctly ignored units on patrol. Between seconds 20 and
100 the workers stayed in HARVEST_PHASE_NONE, leaving no mining target
for either rescued Gorrem. Player funds stayed at 803, below the 1500
needed for a Brozaar. Increasing AI income or changing the rescue trigger
would leave the idle workers in place.

**Implementation and limits.** Hand an arrived single-point order on a
yielding deposit to the normal harvest command. Release the waypoint only
on success. Preserve multi-point patrols and stops away from vents such
as ALIEN06 (76,5). HUMAN10.TRO also sends three Brozaars to producing
vents at (67,100), (33,69) and (124,64). Two other stops there are on
initially inactive vents. The handoff can run when a deposit activates.
The engine uses its existing docking and extraction times. The exact
retail countdown and other waypoint modes remain unverified.

Run `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/dark-colony/test_campaign --quick`
with a local installation. It checks all six workers, their assigned
deposits and the end of their patrols after 20 seconds. The check passed
on all nine installed resource profiles.

## Full campaigns against Krusty (2026-12-19)

**Verified in open-rts.** The combined RU/EN installation completed 60
distinct fresh starts in a single run of the campaign target. This
supersedes the 37 wins recorded with the first Krusty-only build.
The standard test accounts for 25 victories and the 35 individual
`--play` invocations each account for one. The separate tests that
inject script events contribute zero victories to this count.

The 23 recovered routes below use normal purchases, research, harvest,
deployment, movement and attack orders. The test player knows the
scenario layout, checks the world state and acts every five seconds,
with one-second aircraft control during raids. These are repeatable
solutions in open-rts. They do not measure human difficulty, establish
carryover across a complete campaign or prove retail AI equivalence.
The opposing controller, map objectives, costs and combat rules stayed
unchanged.

**Test strategy.** Keep workers on productive deposits, reserve a
different destination for each idle worker, and wait for a basic
defense before buying the factory. The mixed force replaces missing
infantry alongside Reapers or Sy-Demons. Research armor before weapons.
The human walker upgrade buttons 118–121 map to DEPEND rows 67–70
and native unit 2 in the product and upgrade tables. For isolated slots
that Sy-Demons cannot reach, switch to ranged reinforcements. The switch
times describe when the test player places these orders.

| Mission | Target owners in order | Production | Victory tick |
|---|---|---|---:|
| HUMAN05 | 2, 1 | walkers | 58350 |
| HUMAN07 | 2, 3 | walkers | 48000 |
| HUMAN08 | 3, 2 | mixed | 54000 |
| HUMAN09 | 1, 2, 4 | walkers | 51300 |
| HUMAN12 | 2, 1 | walkers | 47100 |
| HUMAN13 | 3, 1, 2 | mixed | 40650 |
| ALIEN03 | 1 | walkers to 800 s | 49800 |
| ALIEN04 | 1, 2 | walkers to 1380 s | 78450 |
| ALIEN06 | 2 | mixed | 62550 |
| ALIEN07 | 7, 2, 1 | walkers to 1140 s | 56100 |
| ALIEN08 | 7 | walkers | 52650 |
| ALIEN10 | 1 | mixed | 51420 |
| ALIEN11 | 1 | walkers to 2100 s | 84300 |
| ALIEN13 | 2, 1 | mixed | 50700 |
| AERO03 | 2, 3 | walkers | 40800 |
| AERO04 | 5, 2 | walkers | 42900 |
| AERO05 | 2, 3 | walkers | 47250 |
| AERO06 | 2, 1, 7 | mixed | 56700 |
| AERO07 | 3, 4, 2 | mixed | 61950 |
| COUN02 | 1 | mixed | 67050 |
| COUN05 | 5, 2 | mixed | 75000 |
| COUN07 | 5, 7, 4 | mixed | 56850 |
| COUN08 | 3, 2, 1, 4, 7 | walkers | 31650 |

**Observed distinctions and failed approaches.**

* ALIEN11.TRO block 13 turns on the player's passive income only above
  1000 credits. Free the Gorrem near (40,10) and (118,42) and use their
  siphons on the workers at (23,6) and (75,24). In the successful run a
  Brozaar was already available at second 100.
* The early loss of the first worker in HUMAN13 and AERO04 was avoidable.
  The initial SCN deposits at (39,135) and (51,7) hold 60000 and 45000
  respectively. A guard at (41,134) or (53,8) protects extraction while
  the new deposits open. AERO04 also sends the commander to the crash site.
* ALIEN07.TRO block 12 removes the alliance with owner 1 after the other two
  opponents fall. Engage 7 and 2 before turning against 1.
* Counting native row zero as a Trooper also counted rocket smoke.
  An AERO07 trace first diverged at second 275 with MT_ROCKET_SMOKE
  (one HP, native row zero). Counting actual infantry actor types let
  the test player order the missing reinforcements.
* In COUN02 an immediate retreat won at tick 80401. Waiting three
  seconds before giving that order lost the fight. A second solution
  absorbs the opening battle, rebuilds with infantry and Sy-Demons,
  then attacks after 1150 seconds. The test uses the latter route,
  which requires no first-tick intervention.
* COUN08.TRO block 8 awards Vato for the transmitter. Blocks 10–14
  send drops to (7,66) when each control center falls. Return
  Vato for a minute after each loss of an enemy center, then resume
  the raid. The one minute is a choice by the test player.

**Edition checks.** HUMAN09.TRO in the English ReBuild sets has
`b(1,3)==0` where the other installations have `b(1,3)&&==0`.
Both forms worked with the existing parser. HUMAN09, HUMAN10 and
ALIEN11 finished at the same respective ticks on all nine profiles.
AERO04, AERO07, COUN02 and COUN08 did so on all three expansion
profiles. These 39 repeat runs are separate from the 60-map count.

Reproduce from the root with a combined installation in `data/DCOLONY`.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make test-dark-colony-campaign TEST_JOBS=8
build/bin/tests/dark-colony/test_campaign --play=ALIEN11.MAP
build/bin/tests/dark-colony/test_campaign --play=COUN08.MAP
```

## Campaign and skirmish fidelity audit (2026-12-19)

The following sections use the Russian base DC.EXE SHA-256
`1d626eb67245aafe4f3bdb76f5ae806715db780472b97a3e6458b7a340810161`
and English Council Wars EXP.EXE SHA-256
`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`.
Addresses are virtual addresses of those builds. Checks against their
instructions and data do not establish frame-by-frame runtime identity.

### Worker speed and troop accounting

**Confirmed.** Base 0x41187f and EXP 0x419f8e fetch the type's speed
for one movement step. All nine GAMESTAT sets and the three GXMESTAT
tables have 40 for EXPL and SLUG and 25 for TRSC. The earlier speed
note missed the literal 3.5 override for EXPL. At 66 ms per step, 40
means about 2.367 cells/s. The assertion that a Trooper moves at 5
cells/s and outpaces an Exploiter is also disproven. Correct the stale
override on load as well as at creation.

**Reproduced.** EXP Drop_Smoke calls Allocate_Missile at 0x45aa58,
using a 0x28 stride at +0x32cc8. The troop limit at 0x42a258 scans
the 0xdc object array instead. On D2PLAY01 with one free slot, a smoke
thinker flipped the port's cap test and refunded an Exploiter's 1500
credits. Without smoke the order succeeded. The production animation
in this fixture already had zero HP. Exclude effects from troop and
casualty counts, leaving the reservation for an actual unit intact.
Run `build/bin/tests/dark-colony/test_skirmish` with dummy SDL drivers
to exercise both sides of the limit.

### Simulation clocks, visibility and loss of the central module

**Confirmed.** Base 0x418b54 / EXP 0x42345b test the low four bits
of +0x94c for sight. Base 0x418b72 and EXP 0x42347c test three bits
for wildlife and regular trigger scans. EXP calls trigger_do at
0x4234db before the base income branch 0x4235a2. Trip wires dispatch
on cell entry. The former 10 Hz visibility policy is superseded.
Keep the renderer's per-frame interpolation independent of these turns.

Base 0x412d7c and EXP 0x41bb1e use +0x530, the elapsed day or night,
for extraction. The same field gates ability recharge (mask 31) and
effect durations (mask 15) at base 0x41840c / 0x41843c and EXP
0x422afa / 0x422b3b. EXP 0x426423 reads the phase offset from SCN.
58 of the 60 installed missions start off the global 16-tick boundary.
Base 0x418477–0x4184e3 and EXP 0x422b7b–0x422c3f check modes 1 and 2,
a missing city slot zero and the aerial type flag for live dynamic
objects and subtract five HP without awarding a combat kill. Campaigns
and training do not use this penalty.

**Verified.** D2PLAY01 starts at 225. With its center removed, an
Osprey previously stayed at 800 HP through phase tick 256. The tests
now require 795 at 240 and 790 at 256, no damage to ground troops,
no further damage after rebuilding and a commander charge at 256.
ALIEN11.TRO block 1 now leaves 800 instead of 803 on the first income
turn. Run test_exo_income, test_results, test_fog and test_skirmish.
The old COUN04 test player's timing failed after changing visibility.
Retest against the complete tactical changes before claiming a new win.

### Krusty task slots, sightings and movement

**Confirmed.** EXP ai_type at 0x49edd4 points to Passive at 0x4a0db4.
The descriptor at 0x4a0da4 has a weight function 0x46b80d returning
zero. 0x424d2b and 0x424d3f evaluate the descriptor and draw regardless
of weight. The 60 SCNs contain 87 active passive seats on 39 maps
(excluding DEMO). HUMAN01 consumes four draws at world turn 4 and
one at turn 8. This does not grant those players autonomous orders.

0x477bd9 retains separate owners and net strength for anti-air fire,
total firepower and flying units. Use the actual aerial flag (GAMESTAT
column 12) for the latter. 0x47c19e moves a scout from approach (5)
to bombing (6). 0x45ac83 sets the hit flag at +0xc9. 0x47c30b–0x47c32b
tests a random draw masked by 63 and the hit flag, clearing the flag
after use. 0x47c98d and 0x47c99e displace a reconnaissance destination
by the low nibble minus eight on each axis. A full table cycle bounds
blocked-map retries. Wildlife 0x4588d1 rolls both coordinates again
outside the map and issues order 7. Stock troop-weight messages work
independently of these decisions.

0x469af2 stores message 13 as (percent * 256) / 100. At 0x47a4e5
the product of the route threat and that value triggers the optional
search at 0x479479. Its edge cost is one plus ten times the adjacent
hostile strength divided by group strength (minimum denominator one).
Preserve selected next hops through saves and rollback only when the
option is used. No stock script was found to enable this branch.
The path test uses a synthetic fork and an unreachable destination.
The port still uses stable IDs and its own collision and formation
solver. Comparing final positions cannot establish identical per-unit
paths or timing of a blocked command.

**Harvesters.** EXP vent_check at 0x41b6bb and 0x41b720 resets the
counter to 50. Wait for 50 native turns at an active vent, keeping the
timer when the same order is repeated. The port tracks the docking
order on the worker. A worker swap during attachment and precise
retail retraction frames still need a live comparison.

### Trigger action order and the message strip

**Confirmed.** EXP get_trigger 0x456b9f prepends an action at 0x45824e
and stores the last head at 0x4582ff. Activation follows the link at
+0x18 at 0x456964 (base 0x43ac92). Reverse commands within each
trigger at load, keeping each operand expression intact. Otherwise
ALIEN09 block 2 begins with the exit instruction instead of the scan.
Of 430 msg actions, 60 blocks on 32 maps contain multiple messages.

Base 0x448fbc / EXP 0x46bb07 retain 16 entries. EXP 0x45590a loads
argument five, 0x448a5e multiplies by 1000 and compares against
gameGetTime (0x40ee88, timeGetTime). 0x448a7f marks a read message
with FF. 0x4489e7 uses brightness 31 or 10 and a 200 ms blink in each
second. 0x447e02 dispatches MAINE buttons 147 and 149 to 0x46bdec
and 0x46bd8c. The previous eight-entry generic HUD retained eight
permanent notices and exposed only the last. ORTSDC1 v6 appends local
history with relative time. IDs and display time stay outside the
lockstep state. Versions 1–5 remain readable.

Run test_ai_skirmish, test_vent_states, test_campaign, test_hud and
test_menu_actions. They cover the guard draws, route choice, delayed
docking, ALIEN09's twelve-entry countdown, navigation and history
restore. test_campaign without --play covers the first 25 routes.

### Disconnect, prediction and takeover

**Confirmed.** Base 0x41c5dc and EXP disconnect 0x429011 store AI
descriptor 3 for the departing seat. EXP 0x429035 accounts for the
reserved balance. Server_Tick 0x40f472 broadcasts the disconnect,
distinct from sc_disconnect 0x4154ee in setup. The SERVER LOST
reference at 0x417aa9 concerns setup. It does not prove a running
DirectPlay game elected a new server. No such election was observed.

**Implementation.** The host keeps the original player count, confirms
the common rollback frontier before detaching an input source and
announces a cumulative replacement mask on its reliable snapshot.
Apply the change once at the epoch boundary. Ignore later packets from
replaced players. The snapshot restores the last agreed purchases.
Paid sidebar selections become pending production without a second
deduction. The new AI has the normal income multiplier. A module without
the handoff callback keeps its existing protocol signature and exit
behavior. Old DC builds cannot join the new simulation. Players joining
a relay still require that host to stay connected.

**Verified.** Run `build/bin/test_network --handoff`. On J4PLAY01 the
last of three peers left at tic 40. The remaining peers agreed through
tic 180, the vacated seat purchased units and the remaining human did
not. In a separate local D4PLAY01 check the third client exited at
100 and both peers agreed at 360. Killing its process instead exercised
the two-second speculation limit and existing 30-second disconnect
timeout. Both peers agreed at 420 after a confirmed rewind. The first
normal-speed diagnostic ran out of grace time at 412 despite a successful
recovery. Resetting the diagnostic budget on a completed resync fixed
this. No gameplay timeout or prediction window changed.

### Live comparisons, placement and animation (2026-12-19)

**New measurements.** Run detached local copies on a 640 by 480 Wine
desktop, default speed, without player orders once the mission starts.
Use the UK language set for HUMAN01 and the English Council Wars
installation for AERO01. The executable fingerprints in this run were

| Build | SHA-256 | First actor | Player stride |
|---|---|---:|---:|
| UK DC.EXE | `65028ee7dca7db0fffd32160e282a5b360d8cf505fd55b53d1002063357a582b` | +0x7d28 | 0xe30 |
| ENGEXP.EXE | `2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92` | +0x7d48 | 0xe34 |

Read only the running game's world. Check the duration and transition
fields against SCN, require +0x530 minus the SCN phase offset to equal
+0x52c at startup and sample when +0x94c is unchanged across the read.
The first complete captures spanned turns 2–284 and 2–314. A second
pair also captured direction. UK 0x419a30 and 0x419a4e and ENGEXP
0x419d5a confirm the world clock tests. Compare credits at +0xbac
per player and live 0xdc-byte records (X +0, Y +4, type +6, side +7,
heading +9, charge +10, HP +12, state +44, order +55, AI status +204).
The two UK reads agreed on common fields at all 283 overlapping
turns. Two of 313 ENGEXP samples differed between reads (turns 4 and
20). A stable clock alone cannot guarantee an atomic snapshot within
that turn. No writes or executable patches were used.

**Corrections.** On both openings the synthesized city tower starts
with one HP. The 1600 in GAMESTAT row 81 is not the city slot's
initial health. EXP mobiles_init 0x426caf writes one into slot 5 at
player +0x54 for campaigns and training. Sync_Building (0x45f677)
reads that slot. Use the same presence value for the maximum of this
nonselectable tower, so it cannot waste a repair action. Starting city
modules have zero charge, while regular troops start at 64. After the
change, all 36 and 43 initial objects paired by side, type and 8.8
position also had matching HP. This comparison excludes vent records,
which use different representations.

**Reaper death.** The previous unverified nearest-pose rule is now
checked. EXP do_unit 0x422ac2 rounds the heading byte to an even slot
by adding eight, masking to a byte, shifting right four and doubling.
Load_Animation_Set 0x4351bc uses FIN suffix (28 - i) & 15. The offsets
at 0x49ef74 are 0, +1, -1, +2, -2 up through +16. At 0x43530e–0x435334
the masked 32-way index is halved before lookup. For REAPDIEA2, 6, 10
and 14 this yields 2,14,14,14,14,10,10,10,10,6,6,6,6,2,2,2 in engine
direction order. The earlier tie choice was correct. test_reaper_death
checks every timeline including its BLAM layers.

**Open differences.** An input-free run gives identical global timing
and day phase across both samples. All eight credit balances match
throughout HUMAN01. In AERO01 they match through turn 85. Side 3
has 30 credits in ENGEXP versus 15 in the port on turn 86. Its
Brozaar starts moving on turn 11 versus 13. At turn 30 its Y is
23216 versus 23208 in 8.8 units, with heading 192 in both. The
original reports the deployed type at turn 82. The port still uses
harvest phase internally. EXP start_moving_one_square 0x419f11
reserves the destination on the native grid. A fixed adjustment to
the countdown would also affect sides 2 and 4, whose balances still
agree at 86. Do not infer one global delay from this difference.

In HUMAN01 the first patrol at (41,12) moves on turn 26 versus 29.
The first four Troopers appear at 80, 89, 105, 112 and the commander
at 135. The corresponding engine samples are 32, 60, 98, 130, 147.
In AERO01 the commander and three troops appear at 82, 103, 119, 126
versus 32, 60, 98, 130. Both transports first appear at turn 16.
EXP start_dropship 0x4226aa draws two approach offsets. drop_start
0x421746 and drop_do 0x421845 maintain an independent vertical
trajectory with a counter initially at 50. do_drop_ship 0x421ff7
tests occupancy and calls find_clear_spot 0x4259de before moving
again. The port's fixed-height flight and FIN dispatch do not yet
reproduce these trajectories or all landing cells. Simply adding a
constant delay would move the final passengers even farther off time.

**Reproduction.** Build dc-compare as described above, then run

```sh
tool=build/movies/dc-compare
"$tool" --turns "$UK" SCENARIO/HUMAN/HUMAN01.MAP 284 > /tmp/uk.turns
"$tool" --turns "$UK" SCENARIO/HUMAN/HUMAN01.MAP 284 /tmp/uk.turns
"$tool" --turns "$CW" SCENARIO/AEROGEN/AERO01.MAP 314 > /tmp/cw.turns
```

The optional reference checks a second engine run byte for byte.
Retail comparison requires pairing actors across different ID spaces.
Each turn line records world turn, elapsed phase and day/night selector.
Team lines give seat and credits. Actor lines carry ID, team, type, X, Y,
HP, charge, state, frame, task, task order and heading. Coordinates use
8.8 units. The final state fields are engine-specific. The original
per-simulation-tic --trace mode remains available.

### Campaign continuity with the revised simulation

**Verified.** With the combined Russian base and English expansion, a
single fresh-start suite won 60 distinct scenarios. Six further runs
completed all 60 maps in series order with their returning commanders.
Only the career record is carried, through the same DC_Debrief and
DC_NextCareer functions used by To Battle. Check the previous record
after every load, including the failed-mission view used for retries.
The two base commanders finished at internal rank 3, with 43 and 51
personal kills. The expansion commanders finished at ranks 2 and 1,
with 38 and 31. Both training commanders finished at rank 1.

The earlier COUN04 timing failure is superseded by a winning route.
HUMAN04 and ALIEN03 exposed a genuine gap in the previous test player:
a promoted commander no longer matched the first native type of the
class. Select leaders by actor class. On ALIEN06 clear the two damaged
towers overlooking (5,73) to secure a second well. On AERO08 return
the ground force before the scripted landing and continue the raid
with Urur. Rank-specific staging, when needed, is confined to the test
player. No progression, resources or victories are injected into these
battles. This is a model-level playthrough with normal commands. The
test of debrief buttons and final screens remains separate.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
make test-dark-colony-campaign TEST_JOBS=8
make test-dark-colony-continuity TEST_JOBS=6
build/bin/tests/dark-colony/test_campaign --series=ALIEN
build/bin/tests/dark-colony/test_campaign --play=COUN04.MAP
```

All nine profiles passed the opening suite. The 39 cross-edition
replays of seven missions matched their respective victory ticks.
All 80 native tests, 80 sanitizer tests and 19 network checks passed.
The comparison of the other eight modules covered 275 tests with
identical exit status before and after, including 20 pre-existing
nonzero results.

## Gameplay comparisons and corrections (2026-12-19)

Addresses below refer to the English Council Wars EXP.EXE
(9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9).
The live samples are from UK DC.EXE and ENGEXP.EXE identified above.
A test of open-rts or a static instruction check alone does not establish
identical play on a running original.

### Firestorm, Xenowort and LunaTek

EXP make_upgrade 0x4276d8 stores tiers per type and owner. Lock_And_Fire
0x41ab79 selects the corresponding weapon. DEPEND rows 71–74 and 37–40
use deployed types 41 and 42. The SCN table at 0x425017 instead uses
carrier types 1 and 9 for the initial troop rows. Keep these separate.
The nine sets of DEPEND research rows and WEAPSTAT 34–36 and 40–42 agree.
The tower projectile damage is 100/125/150. Defense factors are 256/204/170.
Before correction, two D2PLAY01 purchases per tier spent 2000 then 4000
per side but the shots stayed at 100 and an incoming 187 stayed at 187.
The results now include 149 and 124 after armor. Use test_alien_production
for all 48 purchases and test_support_combat for all 36 combat combinations.

EXP tick_missiles 0x45b9d5 reads the shooter's +0xd0 at collision time.
The old engine allowed targeting a friendly unit under LunaTek but rejected
the shot using the projectile's own empty status. Check a bolt in flight
with and without the effect in test_projectiles.

### Production channels, city cells and research rewards

EXP Load_Object_Types 0x45307f/0x453097 reads the gate and queue selectors
(GAMESTAT columns 22 and 20, zero based). make_troop 0x427485 appends
product bytes to the chosen channel. get_que 0x4250f3 maps center,
barracks, factory and research bay to channels 2, 0, 1 and 3. Preserve
the menu tech tree independently of this dispatch. On D2PLAY01 an upgrade
lost two paid Reapers, and a Reaper, Firestorm, Reaper sequence delivered
both Reapers first. Sync_Building 0x45f677 clears the channel on creation
of a vacant slot, Del_Building 0x45fba3 on destruction. The upgrade
of a standing slot retains it. The original slot budget is larger than
the 50-order per-producer storage in this engine.

EXP 0x41c868/0x41c883 adds the 0x425057 table to the city anchor.
The gate must be empty (0x3ff) then reserved (0x3fe) on the appropriate
layer. At 0x41cc26 the occupying unit gets its +0x35 cleared. The port
asks only an idle friendly blocker to move. The exact reaction and
cancellation policy remain unverified. In both ENGEXP opening samples
of AERO01 the Sy-Demon and Gray appeared at turns 23 and 50 at cells
(14,90) and (12,84). Before the change the engine produced them at 22
and 49 at (14,89) and (14,85) despite the same charges at 4 and 12.

The 0x4a0650 table read at 0x45f90d has four distinct cells per slot,
followed by repeated entries. Slot 5 is excluded. Damage kernels,
research, abilities and placement query these cells. A center-only
lookup missed every barracks cell on AERO01.

EXP research_check 0x41b0cc requests the next item at 450 turns,
then calls set_troop_around 0x425bcf, which searches the proper
occupancy layer via 0x4259de. An empty FIFO removes the site at the
next completed interval. The legacy D2PLAY01 simulation stacked five
rewards at (56,43) through turn 2700. Reproduce the corrected order,
exhaustion and factory change in test_skirmish. The 35 of 55 MPLAYER
scripts that use research include both random and predefined rewards.

The first two AERO01 births now agree in turn and position in dc-compare
--turns. The next Sy-Demon was at 80 versus 64 in this intermediate
build. Do not equate release duration with time spent waiting for a gate.

### Cell steps, AI timing and live transport measurements

**Evidence.** Use the UK DC.EXE and ENGEXP.EXE fingerprints above for
the live recordings. For the new ENGEXP.EXE observation use the English
expansion overlay, the original data disc as a CD drive and a 640 by 480
Wine desktop. Select Human, New Campaign and To Battle, then give no
orders. The sampled world began at day offset 2250. For this build
the advancing random-table index is at 0x4792e4. Read the world turn
at +0x94c. The first transport is in slot 7, stride 0xdc, array +0x7d48.
Sample its X, Y, Z words at +0, +4, +2 and heading at +9. The original
leaves dormant records allocated after departure. Compare active turns.

**Confirmed.** EXP 0x419b24 pivots by the type's turn speed. At 0x419f11
the leg length is the displacement projected onto the integer sine and
cosine vector divided by 2048, then divided by speed. Each component of
velocity is truncated independently. 0x41a185 pops the movement state
on a separate turn. The direction routine 0x45a3c4 handles equal absolute
coordinates separately as an exact eighth turn (1024/8192), so the final zero in
the earlier atan table gave an incorrect horizontal direction on exact
diagonals. 0x45ea77 builds the return links straight then diagonal, giving
diagonal then straight travel forwards. 0x4258a3 initializes flight Z at
600 in 8.8 coordinates. The port had 400 for artifacts.

EXP 0x41d2df consumes a random value when guard acquisition fails and
another for a permitted random turn when the low nibble is zero.
0x41d334 and 0x41d346 request sleeps of 15 and 45, with a separate
zero-count pop at 0x419ddc. The 30 idle Gray soldiers in HUMAN01
consume the first 30 draws. EXP ai_tick 0x424da1 checks +0xbbc for all
eight slots. AERO01 seat 7 is inactive and has a passive descriptor.
Ignoring it left the index at 49 versus 50 on turn 4 despite identical
scout destinations (89,39), (5,34), (91,96). With guard draws and
that descriptor, indices at 4, 8, 12 and 16 match 50, 63, 65 and 86.
The first observed differing index is at turn 23. Its cause is still
unconfirmed. In capture_handle 0x47ba43 a stationary mobile worker
releases +0x11 after ten unchanged checks. Previously a stationary
AERO01 Brozaar kept zone 91 through 70 simulated decisions.

The same Brozaar in an unrestricted AERO01 now first translates at
turn 11, reaches Y 23216 at 30, and contributes to the balance of 30
at 86. The countdown includes the reserved vent on approach. Original
vent_check 0x41b4ab owns a timer at the deposit. In the port it travels
with the worker, so worker substitution mid-docking remains unverified.
In a D8PLAY01 four-seat test, alternating between a blocked axial leg
and the steering detour left one worker at (7,51) aiming for (3,49).
Keeping the detour for that route restored mining. It bought 32 products
in fourteen simulated minutes versus four when trapped.

**Transport.** EXP 0x4226aa has eight simultaneous slots per side and
draws X then Y approach signs. GAMESTAT rows 92/93 have initial angle
216, speed 50 and turn speed 10. The register arguments at 0x4229d7
and 0x4229fc give acceleration 6 and velocity zero. 0x421746 and
0x421845 evaluate base height plus 3 times the squared counter. The
bases are 600 and 1200. 0x421ff7 snaps to the target after a leg and
chooses the next clear cell around the original destination. The
saucer's SAUCMOVE0 is in SAWS.FIN at 479–484.

| Opening | Matched coordinates and heading | Passenger turns |
|---|---|---|
| UK HUMAN01 | 120 samples, 16–135 | 80, 89, 105, 112, 135 |
| ENGEXP AERO01 | 161 samples, 16–176, including Z | 82, 103, 119, 126 |

All nine landing types and cells matched. All eight balances matched
on both overlapping samples through turn 305. The first three hostile
releases on AERO01 matched turns 23, 50 and 64. The following Gray
was at 127 instead of 115. A matching opening is not evidence that
later guard decisions, congestion, collision bounds or every third-party
edition follow identical paths. Preserve the shared planner for terrain,
formations and local detours. The direct stepper handles aircraft and
individual clear ground legs. The original fixed-slot order, the exact
response to congestion and simultaneous air destinations remain partial.

### Artifact motion, archives and checks

All nine profiles have identical artifact FINs and speed 47 for types
63–67. At constant eastward speed the former model advanced 712/256
cells over 30 presentation tics but showed one pose. A flight with
displacement (19,9) headed straight to the goal. The new implementation
uses the ground-independent route above, separate reservations and
midpoint drawing. The first diagonal translation advances (33,33) in
native units. Unarmed craft can settle beside a stationary friendly.
The five MOVE0 sequences have 4, 4, 5, 23 and 4 frames respectively.
Toxx and Portalis have singleton MOVE0, twelve-frame standing cycles
and distinct attack sequences. Their two death labels reside in
TOXX.FIN. Maktor and HYYK descend by twice the type speed, 94, reaching
zero in seven reductions from 600. The previous five reductions followed
from the engine height override. Screen projection and angle-specific
animation timing have not been compared across every original build.

ORTSDC1 version 7 preserves the old object stride. The 60-byte payload
union carries either ship stages and leg counters or guard and cell
state. Hash the active fields and keep raw pointers out of saves.
Read old signatures with the previous pose counts and sprite numbers.
A native v6 save made at tick 53 by revision 43a3794f on AERO01
resumed for 500 tics with a single delivered commander. Old flights
resume at the saved goal because the prior format stored no descent
clock. No change was required to mcview ABI 3 or the wire protocol.

Reproduce with test_route_movement, test_dropship, test_drop_fin_states,
test_ai_skirmish, test_support_combat and the menu save round trip.
For a repeatable, address-free diagnostic including the random index,
motion, targeting, queue gates, upgrades and assignment order, run

```sh
make PLATFORM=embedded MOVIES=1 dc-compare
tool=build/movies/dc-compare
"$tool" --detail "$CW" SCENARIO/AEROGEN/AERO01.MAP 305 > /tmp/aero01.detail
"$tool" --detail "$CW" SCENARIO/AEROGEN/AERO01.MAP 305 /tmp/aero01.detail
```

A 90-turn comparison of the 55 MPLAYER maps from the combined and
UK + CW data sets matched on 54. D4PLAY09 differs in 54 MAP bytes and
six PTH bytes. Its SCN title also differs in case. Each data set matched
its own repeat. Keep the existing map compatibility check.

### Command-only campaign verification after flight and city changes

**Verified with the simulation.** All 60 scenarios were won from a fresh
start. The same 60 were won in six ordered runs with commander progress
from each preceding debrief. The test player knows the objectives and
the map and uses ordinary commands. An independent opening and defeat
suite still manipulates fixtures to isolate triggers. A victory in the
command runs does not rely on those fixtures. The game rules contain no
map-specific timing compensations for these routes.

* A three-second commander-loss fixture could run before a passenger
  arrived. Allow the initial landing to complete before testing defeat.
* In the third tutorials the final drone could cross the loss trigger
  before dying. Deploy mines along the approach. In COUN04 cross wire
  6 before stopping to shoot so the enemy commander can be picked up.
* In ALIEN04, AERO07 and COUN07 the test player trains artillery behind
  its initial screen and orders fire on the city within range. In COUN07
  the returning commander guards home while the line covers the well.
* AERO08 block 12 lands an artillery force by the player's base. Keep
  attacking side six until Urur appears, then cover the retreat. In
  COUN08 intercept the landings around (7,66) before resuming the raid.
  COUN07 and COUN08 completed at 61800 and 29550 tics with the returning
  commander. AERO08 completed at 61800 fresh and 51900 in series.

Reproduce with test_campaign --play=COUN04.MAP or --series=COUN, or
the test-dark-colony-campaign and test-dark-colony-continuity make targets
with the dummy SDL video driver. Opening and career runs use the combined
Russian base and English expansion. The nine edition smoke tests exercise
loading and 120 tics, not complete playthroughs of each localization.

The separate resync test once saw the client quit at tic 130 before the
host reached it. The host then correctly handed the slot to an AI,
counting an extra resync at tic 129. The test now coordinates completion
through a pipe and damages the building once even if the same gametic is
polled more than once. All 19 network checks and sixteen additional lossy
resync runs passed. Real loopback UDP between ABI 3 WASM instances reached
tic 240 with matching hashes in both two- and eight-peer sessions.

### Factory headings and the first guard draw

**Confirmed.** Compare the ENGEXP.EXE and EXP.EXE fingerprints above.
EXP mob_set_troop 0x4251f4 sets object +9 from the type heading.
In the recorded AERO01 opening the two products at turns 23 and 50
face 32 and 216. A generic ANG90 gave both 64. Their first movement
was at 51 and 85 versus 47 and 80. EXP 0x42369c visits the added
mobile slot during the city turn. Run its guard check at handoff.
Before this change random index 106 on turn 23 differed from 107.
With the two changes alone the indices agree through 63. The fourth
release improves from turn 127 to 123 but is still late. Heading
alone cannot account for occupancy while a unit is turning.

EXP do_building_code 0x41c6ce tests for an empty cell before the
population test at 0x41c9eb. A full roster with a blocked exit leaves
the purchase pending until the gate clears. Reproduce with test_skirmish,
test_dropship and test_alien_production.

## Native type inventory and external maps (2026-12-19)

**Confirmed from the data.** The nine base GAMESTAT.TXT files have
106 entries. The three English EXP/GAMESTAT/GAMESTAT.TXT files have
118 and share the first 106 rows with the base game. GXMESTAT.TXT
still has 106. Count excludes the engine's field marker 255 and
the capacity of script variable arrays. Keep the existing numbers
for SCN, trigger conditions, actor state and saved orders.

27 entries lacked individual DC_TYPE names. A scan of 941 installed
map/profile combinations, the additional SCNs including demo and extra,
POP files and literal reinforce, reinforce2 and newtype arguments found
direct placements for vent 40. The commanders already span 69..76.
The four missing names 70, 71, 74, 75 denote captain and major in the
respective armies. The other 22 entries still exist in the retail
loader. Expressions such as s(0,2,7) and s(0,2,15) read script variables.

**Runtime observations.** On isolated copies of the supplied English
ReBuild data with the original Council Wars disc, launch ENGEXP.EXE
(SHA-256 2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92).
Use a separate copy of EXP/SCENARIO/AEROGEN/AERO01.SCN. Append ordinary
object rows X Y TYPE TEAM -1 CAPTURE, on cells two tiles apart starting
at (11,10), seven per row. Repeat with team 0, team 2 and a separate
batch for 51..62. Read active records starting at slot 184 as described
in the live opening measurements above. The original assigns each row
its own record. These experiments never change the executable.

| Types | Observations and consequences |
|---|---|
| 7, 15 | Carry All becomes 7 for Humans or 15 for Grays, 800 HP, speed 28, ATRIL poses and no weapon. The Gray carriers moved under AI control. |
| 27, 39 | Escort and Defense Node 3 use ATRIL poses, speed 24, 800 HP and no weapon. |
| 35, 38 | Research Pod 2 has 400 HP and the upper occupancy layer. Defense Node 2 has 750 HP and weapon 35. The EXP city table at 0x4a0a10 retains row 34 on both tiers and uses 25 for its remaining defense slots. |
| 40 | The scenario registers a Petra-7 deposit. Keep the existing public constant as an alias. |
| 51..62 | All twelve LIGHT records exist with 300 HP. ONEFSTAND0 is in LIGHT1F.FIN at 0..25 with SIDE.SPR. TWOFSTAND0 is in LIGHT2F.FIN at 0..27 with LLLL.SPR. The first set is 51..53 and 57..59. |
| 70, 71, 74, 75 | Both sides chose their campaign starting rank for added commanders. Preserve skirmish ranks and career progression. |
| 77, 78, 93 | Both unattached thieves on the Gray side start as 78 and detach into 12. A directly placed 93 moves without the scripted carrier's cargo state. |
| 96, 99, 101, 102 | PCFORMAT uses PCFOSTAND0. Fuel and energy rows have 500, 5000 and 10000 HP. Capture 2 gives the credit state 10. EXP do_capturable at 0x41c466 credits current HP. |

**Unknown.** No evidence of a Carry All boarding command, purchase or
further tech tree options was found. The names alone do not enable
them. The source of the assertion at widget.c line 152 on the first
hand-combined UK + expansion installation remains unclear. The supplied
ReBuild resource layout worked with the same original English executable.

### Projectile contacts in Dark Colony and Council Wars

**Confirmed.** EXP.EXE 9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9
uses Check_Animation_Size at 0x434ed3 and Get_Sizeof_Animation_Set
at 0x435014 to union the directional poses. Load_Object_Types at
0x45353b enforces at least 96 in each direction for a ground actor.
The same limits do not apply to a flyer.

Read each type's four signed 32-bit bounds at +0x48..+0x54 with
stride 0x118 after starting the first mission. ENGEXP.EXE 2b07ba0d
uses base 0x4fb7e8. UK DC.EXE 65028ee7 uses 0x4f1880. The first
106 records agreed exactly. All values are divisible by eight, so
the table in p_weapon.c stores whole pixels. For example the Trooper
has bounds (-128,-96)..(96,344) in native 8.8 coordinates. Verify
the table location via race +4, flying +0x60, concealment +0x68
and the troop/Gray partner at +0x114.

EXP tick_missiles at 0x45b7cc samples after movement. Check_For_Hit
at 0x44a146 visits a 3 by 3 square in X then Y order, testing the air
layer when the weapon class allows, then ground and buried. Concealment
requires the observer bit at +0xca. The score starts at one, adds one
per aligned axis and three for a matching mobile rectangle. in_rect
at 0x44bbcb excludes the upper edges. City slots occupy the authored
cells to the left of their reference X and at that X. Using X and
X+1 blocked the factory gate on AERO01.

**Reproduced.** A Xenowort at (10.5,10.5) firing at a Trooper four
cells east used to take the intervening, undetected mine from 800 to
763 HP and leave the target intact. Exercise this with test_projectiles,
test_fog and test_support_combat. Timed area blasts retain their
own damage and impact rules.

### Type resolution, animation and saves

Use EXP mobiles_init 0x425ff8 and the type +0x114 partner for SCN
race conversion. HTRAIN7 has four type 46 mines at (63,32..35) on
a Human seat. The conversion was previously applied only to skirmishes.
The trigger operand and resulting race must agree for a type change.
Keep row identity for LIGHT objects sharing one animation, credits for
the three smaller or larger stores, and ranks sharing a commander pose.
Unsupported external actors report the map, source, ID and coordinates.

Both LIGHT FINs have a single six-tick entry in their front sequence,
at indices 1 and 14 respectively. The other entries have default time.
Apply the existing cumulative FIN frame conversion. The PCFO sheet
has one image before the stand pose. The saucer's SAWS.FIN stand and
move intervals are 475..478 and 479..484. Explicit EXP/SCENARIO paths
can request expansion actors outside the two campaign directories.
test_skirmish enumerates the base and expansion IDs, creates the
additional actors and resolves their complete visible state ranges.

ORTSDC1 v8 appends states after the v7 boundary. The two common LIGHT
sheets precede the expansion sprite bank. Restore the old numbering
when checking earlier state signatures, then translate saved sprite
IDs at load. The actor stride is unchanged. The new simulation slot
uses two alignment bytes before the field masks. A vent reuses the
site timer, since the two actor roles are disjoint. Both fields are
initialized on migration. Verified by saving at tick 200 with caddb09f,
loading in v8 and advancing to 230 on HUMAN02, AERO01 and COUN04.

### Restored cell routing, gates and site timers

**Confirmed and reproduced.** The path evidence under “Native path
search and group movement” applies again. Six Troopers commanded to
(20.5,20.5) on D2PLAY01 were assigned six different goals by the
common formation solver. The order handler at DC 0x41bdd0 supplies one
goal. Each ground unit now owns up to 32 reverse-search steps in its
existing navpath. The PTH and search scratch belong to the loaded level.
Stamp and bucket links have no effect on a subsequent search. Keep the
remaining points, reservation and wait state in saves and checksums.

Reuse the directional costs from the earlier path implementation at
09291a4b. The local search marks occupied cells once before the search
and allows 256 pops. Repeatedly querying the entire thinker list per
neighbour made long campaigns especially expensive. EXP Handle_Block
0x41dc42 and Muddle_To 0x41d8c4 distinguish an occupied tail from a
blocked route. A failed detour may push an allied blocker and requests
a four-turn sleep at 0x41e051. EXP We_Got_Pushed 0x41a8f8 uses
find_a_clear_spot 0x41a2b1. Direction, inverse polar, polar and preferred
offset tables are at 0x49ec70, 0x49ecb0, 0x49ecd0 and 0x49ecf0.
The city sends direction zero at 0x41cc26. Preserve active work,
patrol and attack orders when trying to yield. Exact attack-mode
displacement and the full sleep stack remain **partial**.

AERO01 slot 155 reserves (22,89) before crossing the boundary. Its
first moved position on turn 8 is (5529,22912). Slots 189 and 190
start from the measured release headings. The gate becomes available
on reservation, which brings the seven hostile releases to turns 23,
50, 64, 115, 127, 179 and 191. No mission-specific delay is used.
The additional CW units now consume column 1 of their expansion table.
Vato and Urur turn by 25, SCID by 10. Separate the 66 ms decision
clock from draw interpolation. Only sample stalls on world turns,
excluding the separate movement-state pop at 0x41a185. Retain the
travel bound, test completion, occupied cells and recurring stops.

**Mining.** EXP vent_check 0x41b4ab tracks the current ground occupant.
The countdown starts on reservation and belongs to the vent. Before
this change, three fresh D2PLAY01 wells tested with an idle worker, a
move and a harvest order retained 30000, 30000 and 29955 after 208
engine ticks. Support the first two approaches and retain elapsed
docking time across substitution without an empty turn. On AERO01
slot 160 becomes type 48 at turn 82 and side 3 reaches 30 credits at
86. Entry into the empty state resets the counter. This special state
also works on vent thinkers with zero hit points.

Exercise test_dropship, test_corner_movement, test_bottleneck_movement,
test_multiplayer_units, test_skirmish and test_vent_states.

### Krusty assignment and 3000 turns of original AERO01

**Confirmed.** EXP ai_allocate_found_resources 0x478a46 counts the
unassigned slots before the second pass at 0x478d26. It allocates
worker, carrier and scout quotas before dividing the remaining classes.
The infantry condition at 0x478c1f uses the two pre-existing rosters.
Subgroups are assigned while consuming the quotas in slot order.
The new slot is distinct from a stable engine ID. Removed members no
longer swap an arbitrary recruit ahead of the others. The slot is
included in the actor checksum and archive. EXP 0x4234d3 runs wildlife
before the mobile scan, which matters for the first step of slot 184.

**Measurement.** Record the English ENGEXP opening described above,
with no player orders at default speed. The new read-only trace has
continuous turn numbers 2 through 3010. Read world +0x94c before and
after each sample. Require the SCN duration and transition, +0x530
minus 2250 equal to +0x52c at startup, and active slots at +0x7d48.
As before a live read can catch a partial update within a turn.
Use the first 3000 consecutive observations for comparison.

The new dc-compare --retail mode consumes one tick line per native
turn followed by world RANDOM_INDEX, eight team OWNER CREDITS lines,
then active actor rows. The actor fields are slot, team, type, X, Y,
HP, charge, state, order, AI status, cell X and heading. Optional goal
rows contain slot, target X, target Y, push byte and Z. Positions are
8.8 words. Compare the multiset of live mobile-slot actors excluding
vents, effects and carriers. Compare owner, type, position, HP and
heading. Require complete teams, ordered turns and an RNG index.
Continue past mismatches, report the first difference in each category
and exit nonzero on any divergence.

```sh
make PLATFORM=embedded MOVIES=1 dc-compare
build/movies/dc-compare --retail "$CW" SCENARIO/AEROGEN/AERO01.MAP 3001 "$TRACE"
```

| Compared with the same original run | caddb09f | Revised simulation |
|---|---:|---:|
| First unequal troop sample | 5 | 11 |
| First unequal RNG index | 23 | 53 |
| First unequal balance | 2086 | 2166 |
| Equal eight-side balances | 2084 | 2164 |
| Equal complete troop samples | 3 | 9 |
| Equal random indices, including later coincidences | 76 | 51 |
| Exact XY pairs out of 30000 | 150 | 1322 |
| Median positional error in cells | 7.5752 | 1.5746 |

Pair the ten initially mobile units in order of owner, type and
initial X/Y. For this recording use slots 154, 155, 160, 161, 166,
167, 173, 176, 178, 179 with engine IDs lower by 136. Retain the same
pair through extractor transitions. Each unit contributes 3000 samples.
The first 305 turns from the rebuilt caddb09f matched its archived
--detail output byte for byte.

**Partial.** The first deviation is side 4 Atril 176. At turn 11 the
original has (23695,8832), heading zero. The current simulation has
(23680,8832), heading 253. Its earlier assigned destination differs
as well. At 53 the original RNG index is 191 versus 193. A local
debug run found a blocked wildlife route. At 2166 side 2 has 550
credits versus 568. The longer exact RNG prefix comes with fewer
equal indices over the entire run. No claim of identical decisions
or exact path overlap follows from the improved positional median.

**Ordinary games.** test_ai_skirmish now runs both available map
inventories. A2PLAY01 has no center anchors or vents and starts both
armies with zero credits. The correct test observes recon and losses
on both sides without purchases. D8PLAY07 exists in the UK sets.
All 55 common maps repeated deterministically over 90 turns. As before,
D4PLAY09 gave different results in the two installations and each
agreed with its own repeat. Keep the existing compatibility check.

### Campaign and multiplayer regression checks

The test player uses the scenario's objectives and issues ordinary
commands. The movement change invalidated routes which relied on
formation offsets. Change only the test orders to intercept the
incoming drones outside the third training wire, clear the longer
HUMAN06 approach and reach the HUMAN11 extraction cells. Use Ortu
for ALIEN04, ranged Gorrem for ALIEN11 and COUN07, and reserve the
aircraft for the transmitter and counterattacks on COUN08. Use the
returning commander's actual rank when choosing an assault. No mission
in the simulation receives special damage, orders, timing or resources.

**Verified in open-rts.** The 60 individual runs and the same 60 maps
in six ordered careers ended in victory. The latter runs hand off the
debrief records and check rank, kills, medals and experience. The two
base commanders finished at rank 3 and the two CW commanders at rank 1.
The checks exercise the simulation. Human input, cutscenes and routing
through each debrief screen require separate verification.

```sh
make test-dark-colony-campaign test-dark-colony-continuity
build/bin/tests/dark-colony/test_ai_skirmish
build/bin/tests/dark-colony/test_dropship
```

All nine WASM modules built with wasm-release. The nine edition sets
passed 941 map startups. Local ABI 3 hosts completed UDP sessions with
two, four and eight WASM instances and equal checksums within each
session at gametic 240. The 19 native network cases also passed,
including loss, duplicate packets, reordering and takeover. Run the
network menu test separately from unrelated simultaneous discovery
tests. During one instrumented run its first advertised session was
not the expected test session. Three isolated reruns and the complete
isolated sanitizer suite passed. No two-machine test was performed.
The other eight games retained their caddb09f results on 275 native
cases, including 20 pre-existing nonzero results.

## World turns, orders and fog in DC and The Council Wars (2026-12-19)

### Reference and scope

This section supersedes earlier timing estimates for the measured openings.
The UK DC.EXE SHA-256 is
`65028ee7dca7db0fffd32160e282a5b360d8cf505fd55b53d1002063357a582b`.
The English ENGEXP.EXE SHA-256 is
`2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92`.
The named EXP.EXE export used for function addresses has SHA-256
`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`.
Use addresses only with the corresponding image.

The two running games used their own executables and data under Wine.
A read-only recorder sampled the clock before and after the object table.
The conventional slot base is world +0x7d48 in ENGEXP and +0x7d28 in UK,
stride 0xdc. XY on the map are words +0 and +4. The height is +2, heading
is +9, charge is +10 and health is +12. The two 256-entry random tables
match every dword in m_random.c at file offsets 0x766e4 and 0x76a04
respectively. Read the one-byte running index at 0x4792e4 or 0x479204.
The index is sampled at turn boundaries. These samples cannot rule out
a full extra wrap or identify every consumer within a turn.

### Order and movement

* EXP Tick 0x423098 refreshes sight every 16 turns, then runs renat_handle
  and trigger_do on multiples of eight before do_unit, missiles and AI.
  On HUMAN01 the waypoint from (41,12) turns the Gray from 216 to 226
  on turn 16. The old script order gave it that heading on turn 17.
  Keep trip wires on completed movement and count the launch height once.
  Production releases and their first guard checks precede AI decisions.
  The ordering of those two random draws is visible at AERO01 turn 64.
* The command at +0xa6/+0xa8 and the active destination at +0x2e/+0x30
  have separate lifetimes. Stage the requested goal for routing and expose
  the active goal when the step handler consumes it. Atril 173 receives
  (121,17) on turn 84 but continues toward (116,17) through turn 102.
  Its active destination changes on turn 103. Reissuing the same order
  also discards the old route tail once its reserved step has finished.
* The northwest branch of probe_square 0x45cee0 reads the south cost
  when the western square is blocked. Muddle_To 0x41d8c4 revisits the join
  with the original route on subsequent steps. Handle_Block 0x41dc42 can
  issue another search on the same turn. Step completion 0x41a185 and
  route completion 0x41e070 are separate transitions. Flight retains the
  last integrated 8.8 coordinates. After returning to (3,3) the Osprey
  stopped at (911,900) in these units.
* EXP mobiles_init 0x4269ee writes peace between side 9 and each player
  in both directions. The diagonal entry for wildlife is clear.
  init_zone_locations 0x47849a uses the second AI coordinate pair (+0xbc8),
  falling back to the first (+0xbd0). The clear station depends on the
  initial occupants. ai_compute_zones 0x477bd9 stores the actual visible
  cell. In the flyby the scout was last seen at (16,9) on turn 300.
  By turn 332 this cell was visibly empty. Recording (15,8), already
  reserved but unseen, gave the AI a false contact through turn 1644.
* EXP get_threat 0x479b42 marks the path and one ring, then expands.
  The copy at 0x479e60 restores the input to the output, and 0x479e7c
  reads the original buffer again. This gives two rings in total.
  A third ring caused worker 218 to abandon a safe approach on turn 2900.
  capture_handle 0x47ba37 starts at the worker's current zone and admits
  empty ground slots. In army_handle_minor 0x4867cd a newly joined member
  waits for the group. The patrol flag applies to the first defense group.
* ai_get_type 0x4771ef places the special utility actors in class eight,
  including stationary members. A preplaced deployed worker does not claim
  another deposit. A stationary member receiving an order restarts its
  guard check without changing its active destination.

### Combat and object lifetime

* Acquire_Target_Range 0x44a817 walks cell rings in the table at 0x4491ba.
  The native guard uses a reserved target square when checking visibility.
  Lock_And_Fire 0x41aa8d pivots after a complete movement step. Infantry,
  scout bombers and both deployed towers now use that schedule. A human
  scout keeps a retreat order under fire. A weapon sleep includes the
  pop and the next decision. The three Osprey bombs launch at 2898, 2910
  and 2922 and damage their target at 2907, 2919 and 2931.
* Update_Missiles 0x45be0e runs four passes after the unit loop. Fire_Missile
  0x45a878 consumes the phase draw and tick_missiles 0x45b7cc selects an
  impact animation even for a single variant. The flyby took 37 damage
  on turns 269 and 286. do_unit 0x422a6b keeps damage pending at +0xc7.
  The hit on turn 2919 could start the next blood sequence only at 2927.
  Keep the resulting overlay as an independent ordinary mobj.
* mob_set_troop 0x4251f4 selects commander rank from player +0x19c0 even
  at rank zero. Preserve the skirmish setting and the player's earned rank.
  Aircraft receive height 600 at 0x4258a3. start_dropship 0x4226aa uses
  seat 8 and a manifest belonging to the receiving player. The first
  AERO01 ship occupied slot 7 on turns 16 through 176. At 177 the flag
  at world +0x19a8+7 was cleared in do_drop_ship 0x421ff7. Coordinates
  remain in the sleeping slot. Reclaim the engine object when the slot
  becomes available. Do not treat those bytes as another live transport.
* In a temporary AERO01 copy, put a Carry All at (11,9), three infantry
  at (8,9..11) and repeat for both factions. Types 7 and 15 remained
  unarmed ground units. Clicking the carrier moved a soldier to a nearby
  cell. Clicking a soldier with the carrier selected moved the carrier.
  All three troops were independently present after it departed. No
  boarding or unloading command was observed. Scripted aircraft can
  still deliver or extract passengers.
* stealing_check 0x41bdc7 starts deployment when a siphon loses its worker.
  object_deploying 0x420c84 restores type 12 after PSYCSTLSTAND14 finishes.
  Both added Gray actors 190 and 191 retained type 78 through turn 23,
  changed on 24 and began rotating on 25. An order can wait during release.
* do_capturable 0x41c466 samples the low two bits of the daylight clock,
  ground before air. The AERO01 phase starts at 2250. With type 99, 101
  and 102 stores at (11,12), (13,12) and (15,12), side 0 already has
  15500 credits at turn 2. State 10 releases collision immediately. The
  next turn runs rot 0x41f11e and draws one variant for each store. In
  a repeat with three initial commanders the stores vacated their slots
  at turn 152. With four initial commanders the original asserts when
  another arrives. Keep the four-commander comparison to turns 3..60.
  Reproducing the crash is outside the fidelity goal.
* ORTSDC1 version 9 reuses unused bytes of the fixed-size per-actor
  extension. Preserve earlier state signatures and the aircraft and
  mining pose migrations. A save from ee4f0d1e5af8 at engine tick 200
  loaded and ran through tick 600. A mid-fight save on the controlled
  flyby reproduced the same consistency value 200 engine ticks later.

### Sight and rendering

The native map pointer is world +0x46f4c in ENGEXP, +0x46f2c in UK.
Read the row pointers at map +0x804. Use mask `0xff83fc00` to compare
exploration, current sight of eight sides and the last-seen object field.
Ignore low occupancy bits, which have different meanings in open-rts.
In addition to full sweeps, the endpoints of a reserved move receive
immediate current sight. The neutral delivery ship provides no extra sight.

perv_register_building 0x475863 and perv_set_ghost 0x475989 assign
codes 1..6 to types 37, 40, 41, 42, 47, 48, in that order. Bits 10..17
hold (code times eight) plus the low three team bits. A fresh look
discards the previous picture. A depleted vent loses its marker on
rediscovery. An operating extractor takes precedence. draw_sprites
0x44ff01 draws the first standing pose under fog and gates type 37 on
the observer's research module. A remembered actor cannot be attacked
or selected. The minimap's remembered actor markers use the same history
and the team palette; this does not establish how the minimap terrain is fogged.
building_visible 0x45f278 tests each square of the city slot. Cache the
last observed type for that slot in the unused codes above six. These
additional city codes are a port representation of the separate original
+0xc24 cache. The grid comparisons below contain no observed city slot.
Corner visibility and unseen upgrades have a separate synthetic test.

Use the terrain GIF for full RGB precision. In the first RMP bank look
up intensity times eight plus the day/night selector directly. Both
horizontal pixels use the even sample. EXP drawspritelist 0x474f5b calls
gamelight 0x484bda before the terrain pass. The inner span at 0x47ea03
adds light bytes with saturation and mask FC. Selectors 0 and 1 use
the third bank at ambient 16. The team color follows the value before
the %TeamColour label. The native mirrored span includes its right-hand
pixel. Keep the FIN order within each signed depth band. This last
tie rule agrees with the beacon and tower, but complete queue ordering
for overlapping sprites has not been established.

ENGEXP animated the beacon with BEACSTAND14. The Brozaar in AERO01
slot 160 changes to type 48 at turn 82 and uses SDPLSTAND14 at 109.
The prior working loop used SLUGRETRACT14, which is the folding animation.
Keep the separate Exploiter working cycle.

### Repeating the measurements

Build dc-compare in embedded mode as above. In addition to the earlier
retail trace syntax, a tick line can end in `move SLOT X Y` to issue
a real player click at that world turn (coordinates in 8.8). Rows
`order SLOT X Y` check a newly commanded destination in cells. Rows
`sight COUNT HEX` run-length encode the grid in increasing map indices.
Supply the complete grid on every sampled turn if any are present.
The original `goal` rows remain accepted. In --detail the motion goal
is the active destination. An altered trace with a changed first sight
run and a changed slot 154 destination reported both differences and
exited nonzero.

Use UK HUMAN01 and English CW AERO01 without input. For the third run,
make a temporary AERO01 scenario copy, omit the opening reinforcement at
(9,9) and its first message, and add these SCN placement records.

```text
11 9 5 0 -1 0
18 11 40 15 15000
20 11 41 2 -1 0
21 8 37 0 -1 0
```

Issue moves for slot 184 on turn 221 to (4416,2576) and on 282 to
(904,984). The game selects team two's racial tower variant.
The original recorded the site, vent and tower as 8, 16 and 34.
They were in sight at turn 280 and remembered at 405. A research
building was absent, so only the vent and tower should be drawn.

| Recording | Turns | AI destinations | Compared cells | Unequal turns or cells |
|---|---:|---:|---:|---:|
| UK HUMAN01 | 2..3001 | 0 | 24192000 | 0 |
| ENGEXP AERO01 | 2..3001 | 228 | 43008000 | 0 |
| ENGEXP controlled flyby | 2..3001 | 370 | 43008000 | 0 |

All 598 recorded destinations matched. All three openings matched the
troop multiset, random index and balances on every turn. On the extended
AERO01 recording through 3010, compare 159215 pose/type/health rows,
24072 balances and 3009 indices. The seven mobile or deployed types
0, 8, 10, 11, 14, 48, 69 have 90038 paired observations. Height,
charge and active destination agree throughout. All 100 changes match
in cell and turn. The prior 15:40:21 comparison found 228 early
coordinates across 73 changes. The extra placement probes for the Human
and Gray teams ran on turns 3..60, lights on 0..60, with zero unequal
troop, balance or random-index samples.

The following counts compare exact RGB on the 512 by 448 battlefield
starting at screen (4,6). The port used the same camera and its own
simulated sight. The native desktop capture can straddle a render
boundary. The cursor and selection indicators within this rectangle
are included in the comparison. The port rendered without input overlays.

| Scene | Turn | Equal pixels | Total pixels |
|---|---:|---:|---:|
| HUMAN01 | 3158 | 229101 | 229376 |
| Scout under fire | 280 | 227150 | 229376 |
| Scout home | 405 | 228218 | 229376 |
| Scrolled back to the fog | 438 | 229361 | 229376 |

The vent rectangle at (387,77), size 34 by 22, and the tower at
(455,64), size 31 by 29, both matched completely at turn 438. Residual
differences include animation phase, palette cycling, selection and
cursor pixels. The combined 99.59957% measures these four rectangles
of battlefield only. It cannot certify every campaign, late battle,
UI, random consumer or AI decision.

Use test_fog, test_skirmish, test_dropship, test_support_combat,
test_projectiles, test_blood_fin, test_vent_states and test_ai_skirmish.
The command-only campaign test repositions the guards, covers landings
and staggers the COUN04 artillery crossing. Fresh starts and all six
series reached all 60 outcomes, including the 16 CW missions. This
tests winnability in the port. No full command stream for these wins
was replayed in the original. No transport changes or network session
are part of this comparison. The menu, save format and 22050 Hz mixer
remain engine choices. The separate CW packages include four 44100 Hz
tracks. Missing PP.AVI and output device latency are outside scope.

## Main FIN channel, motion and docking (2026-12-19)

### Evidence and timebase

The English ENGEXP.EXE and symbol-bearing EXP.EXE builds are the ones
fingerprinted under “World turns, orders and fog” above. These conclusions
concern world objects. The interface and movies have their own clocks.
The original recordings include an unmodified AERO01 opening and copies
with additional SCN rows. Read world +0x94c before and after the object
array and discard a torn sample. In each 0xdc-byte slot read the DWORD
set pointer at +0x14, frame at +0x18, timer at +0x19 and mode at +0x1a.
The other two channels start at +0x1c and +0x24.

**Confirmed.** EXP Load_Animation 0x43451a substitutes 15 for a zero
delay, then uses integer `15 * (delay + 3) / 100`. The timer is a byte
on the 66 ms world clock. ENGEXP Set_Animation 0x4262ac zeroes frame
and timer only on a change of set or mode. On the next call to
Update_Animation 0x426468 a zero timer advances the index *before*
loading and decrementing the new delay. End of strip wraps for mode 0,
disables mode 1 by selecting mode 2, or holds the last frame for mode 3.
A reset therefore displays frame zero for one turn, even when later
laps hold that frame for several turns. City slots become active in
their first turn. SCN mobile slots already have an active set on entry.
Converting a fixed chain to rounded 30 Hz delays lost this distinction.

**Confirmed.** Load_Animation_Set at ENGEXP 0x426054 looks up suffix
`(28 - facing) & 15` and fills 32 slots by searching offsets at 0x4795ec
in the order 0, +1, -1, +2, -2, etc. Ticker 0x41951c and renderer
0x439414 address even slots with
`2 * (((heading + 8) & 255) >> 4)`. On a tie the larger numeric suffix
modulo 16 wins. STAND never searches SHUF in this lookup. The standalone
sprite rotations for state actions remain available. On a level the
main channel selects the actual FIN row and the drawing and picking
paths use that authored row without applying a second heading change.
An eight-frame GRAYMOVE12 survives a seven-frame GRAYMOVE0. ATRILMOVE12
has nine frames versus ten at suffix 0. The stable cycles in world turns
are GRAYMOVE12 16, SLUGMOVE12 7, SCYTMOVE12 16, ATRILMOVE12 21,
SDPLSTAND14 8, WARHIVESTAND0 8, BRDRHIVSTAND0 8, DROPMOVE0 20,
URURSTAND12 16 and PIMPSTAND0 5.

The update uses the heading entering the turn. The draw uses the
heading after orders. EXP start_moving_one_square 0x419f11 selects MOVE
before rotation, move_one_square 0x41a185 keeps it through the pop and
Handle_Block 0x41dc42 selects STAND before a blocked wait. In AERO01
slot 155 enters GRAYMOVE14 at turn 5 without translation, reaches
GRAYMOVE12 frame 7 on turns 18–19 and wraps at 20. Slot 166 displays
ATRILMOVE12 frame 8 on 351 and wraps at 353. Saly 187 waits on 349
and resumes on 354. If a direction change leaves an index outside the
new range, the port displays its first safe row and lets the next
update test the actual index. The displayed pixels of those 297
out-of-label samples in the reference remain unknown.

### City, aircraft and workers

**Confirmed.** GAMESTAT prefixes for 28, 32 and 33 are BIOHIV, MINDHIV
and MNDHIV2. The corresponding ALBU.FIN STAND0 starts are 0, 3 and 5,
after 30 SPR cells. This corrects the switched spawn rows and the
old isolated layout assertions. In AERO01 the neutral drop ship uses
DROPSTAND0 on turns 16–73, DROPMOVE0 on 74–125 and DROPSTAND0 again
on 126–176. The initial heading and payload logic are independent of
this cycle. ENGEXP 0x41b5fd initializes height 600 from the flying
column, including an independently placed PIMPTOWR. A script replacing
the city tower keeps its city placement.

EXP vent_check 0x41b4ab primes its counter to 50 on a vacant turn,
copies the worker heading to the vent at 0x41b77c and selects the
worker's DEPLOY (mode 1) and the vent's disabled STAND (mode 2).
The earlier assumption of 50 turns for every placement was disproved.
On a copy of AERO01 append SCN rows `8 44 6 0 -1 0`, `8 44 40 15 15000`,
`14 44 14 2 -1 0` and `14 44 40 15 15000`. Initially the two counter
words at object +0x46 are 0xffff. At turn 1 both workers deploy at
headings 160 and 128. The Exploiter enters EDPLYSTAND2 at turn 40.
A worker later than the vent in slot order already advances the new
set on the attachment turn. In the stock opening Brozaar 160 has
frame 0 at turn 82 and enters SDPLSTAND14 on 109. Slot 209 has
frame 1 on turn 2171. For the authored EDPLYSTAND14 pose, the GLIT
and body-only frames last one and two world turns respectively.

### Checks

Run the headless test_animation, test_dropship, test_drop_fin_states,
test_multiplayer_units and test_vent_states with combined data, plus
`make test-layout`. The 12 supplemental placements in test_animation
use the same order as the SCN variant. The original SCID first draws
heading 89 on the third guard check and pivots by ten starting at turn
52. VATO and URUR draw the guard check but have the stationary flag.
Falling through the base GAMESTAT bound had suppressed these draws.

An independent FIN decode compared each layer by source, cell, offset,
remap, intensity, layer and flags, retaining duplicates. The identical
206647 usable primary-channel observations on turns 2–3010 went from
68332 unequal observations at 7ffd4f95 to zero. The 2388 expansion
observations on turns 2–200 went from 467 unequal to zero. The row
indices and countdowns match on these samples as well. This is a
check of the primary layer commands, not a whole-screen pixel score.
Version 10 of ORTSDC1 uses the previous producer-reference word for
the four cursor bytes on ordinary actors. The separate release effect
keeps its producer reference. Older city signatures are verified using
their original frame numbers.

## Combat and visibility on the FIN clock (2026-12-19)

The measurements below use the English ENGEXP.EXE SHA-256
`2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92`.
Function addresses refer to the symbol-bearing EXP.EXE SHA-256
`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`.
Use the 0xdc-byte slot layout above. A world turn is 66 ms. The timer
for an active row and the number of game ticks until the next movement
step are independent.

### Confirmed firing and death transitions

* Load_Firing_Animations 0x452ca2 checks the exact FIRE0 and FIREA0
  through FIREC0 names before filling missing headings. Lock_And_Fire
  0x41aa8d draws at 0x41abe2 even for a single variant, writes the
  selected set to +0x14 and calls Probe_Animation 0x4355a3 at 0x41ac45.
  A missing family falls back to STAND played once. A FIRE14 label by
  itself cannot enable that family. Vato illustrates this distinction.
* Probe channel seven of the selected strip for up to eight named
  launch points. Accumulate the duration of **preceding** FIN rows
  and convert the offset to (8x, −8y) in native units. SCYTFIREB0
  refers to SCYTDIE2 at (1,59) on frame index 2. That gives (8,−472)
  after four turns. The projectile launched on turn 53 has 12 of its
  16 wait substeps left at the end of that turn, zero on 56, and
  damages the Reaper on 57. Direct damage at the first firing frame
  failed this check.
* Fire_Missile 0x45a878 consumes a phase draw even without weave.
  Update_Missiles 0x45be0e and tick_missiles 0x45b7cc use four
  substeps per world turn. The ENGEXP missile list head is at world
  +0x4690a. The entries at +0x32cc8 have stride 0x28. Entries expose
  the delay independently of the visible bullet. Check point hits
  separately from artillery scatter and blast damage.
* missile_do_damage 0x45ab18 uses the signed post-hit HP in its update
  of the pending blood byte at +0xc7. When pending + HP is below 255,
  subtract HP modulo 256, otherwise store 255. A fatal −256 can leave
  zero pending, while −1900 leaves 108. A positive damage test alone
  incorrectly consumed the Barrager blood draw on turn 15.
* start_rotting 0x41ef65 removes occupancy on impact. The slot stays
  in state 10 for 150 turns. At its next update rot 0x41f11e consumes
  pending blood before selecting the DIE variant. In the facing rows
  below, SCID, Barrager and Gorrem die on 4, 14 and 125 and start the
  death animation on 5, 15 and 126. A finished pose can be hidden
  before the slot is free. The port exposes zero HP for a dead unit.
* set_visible_map 0x46704d still visits these dying slots. The sight
  radius on a normal sweep scales by (150 − counter at +0x46) / 150
  with a minimum of one for a positive radius. do_object_vision0101
  0x4647f7 also reads the shooting exposure at +0x10. The top three
  bits identify the target side and the low five hold the countdown
  from GAMESTAT column 13. Reveal only the shooter's cell. In the
  extended battle side two sees (20,44) on turn 420, neither lateral
  neighbour, and loses the cell by turn 448.

### Guards, movement and production

**Confirmed.** An incoming hit changes HP without issuing a pursuit
order. object_asleep 0x419ddc compares the saved HP before decrementing
the delay. The next guard check can therefore precede the sight sweep
that reveals a distant shooter. The separate reload delay survives a
target's death. guard_stuff 0x41ce8f calls Acquire_Target_Range 0x44a817
after a weapon-range miss. The approach radius is 4 for human ground
troops, 9 after HP loss and 16 for AI. The last ring in the table built
at 0x4491ba contains only the four axial cells. A human aircraft holds
position on a miss. A guard approach ends on contact. An explicit attack
retains its ordered target.

An unarmed mobile tower calls go_to_sleep 0x419d7d with 7 at 0x41d0e0.
An exit push at +0x35 does not interrupt that sleep. In AERO08 Xenowort
284 is requested to move on 49, leaves sleep on 53 and first turns on
54. In the range fixture below the Sy-Demon at (14,90) stays in STAND
through 39 and turns on 40. Clearing the gate immediately moved it
16 turns too early.

start_moving_many_squares 0x41d391 caps the flight trace at 32 steps.
move_many_squares 0x41e070 spends a turn popping the route. Handle_Block
0x41dc42 can choose the present cell by random displacement. In that case
the guard can resume immediately. If the terrain correction subsequently
maps a different request back onto this cell there is still a route
to pop. AERO07 slot 166 keeps SCYTMOVE14 row 18 on turn 232 and stands
on 233. Slot 222 stands immediately on 295. Using either timing for both
cases failed. A pending turn preserves raw +0xa6/+0xa8 until the adjusted
destination reaches +0x2e/+0x30. Saly in the range fixture requests
(38,105) on 56 and starts toward (36,103) on 57.

### Krusty

**Confirmed.** ai_tick 0x424da1 visits authored campaign descriptors even
on inactive seats. AERO08 seat 5 has an allocated Krusty state at team
+0xbc4. Dropping that seat misses two draws on turn 4 and again on 24.
Passive seats still consume the evaluation draw in ai_player_tick
0x424c23. Closed skirmish seats have no such campaign descriptor.

* ai_task_run 0x468d78 and general_run 0x478fa0 allocate on the first
  visit. ai_allocate_found_resources 0x478a46 excludes deployed 41/42
  in the counting pass but can assign them against a mobile quota.
  ai_get_type 0x4771ef maps them to class one. A stationary drop link
  belongs to class eight and can receive an order. On AERO08 turn 4
  links 185 and 263 receive (69,74) and (99,43). Including every
  unassigned tower in the purchase total selected a 600-credit unit
  instead of a 900-credit Xenowort. Sides 3 and 6 each retain 2100.
* general_run totals task rosters before the handlers unregister prior
  casualties. In the extended battle the fallen Gorrem still counts
  on turn 140. The next purchase on 172 produces a Gray on 210.
  set_troop_at 0x425d55 reuses vacant slots. Visit a reused lower slot
  before later occupants and retain stable player command IDs.
* compute_army_strength 0x47a21d uses joined units and the converted
  MBULLET 8.8 words. Three infantry and two walkers give 58. Three
  aircraft give 96 with the literal aircraft divisor 50. ai_compute_zones
  0x477bd9 retains intelligence on rotting slots. KAI +0x1202 indexes
  sightings by slot. Our own replacement suppresses the obsolete contact
  even when the previous enemy position is still hidden.
* krusty_attack_think 0x47a7e9 marks existing advances by group, new
  claims by zone. In find_a_good_target the first route probe at
  0x47a423 starts at the candidate itself and the second at 0x47a4ca
  checks the approach. scout_handle 0x47c0fe walks the list at +0x1faa
  from the newest assignment. In the range fixture scout 189 takes
  (123,21) before 155 takes (84,92). Reversing this order preserved
  the random index while exchanging the destinations.

### Reproduction and limits

Use copies of AERO01 with its existing objects. For the close battle
append six SCN rows for team 0 at y=44 with types 0,2,4,1,3,109 and
six rows for team 2 at y=47 with types 8,10,12,9,13,106. The x values
in both rows are 8,14,20,26,32,38. Finish each record with `-1 0`.
For the range fixture append these eight records in order to a clean copy.

```text
8 44 0 0 -1 0
8 52 12 2 -1 0
17 44 2 0 -1 0
17 52 12 2 -1 0
26 44 4 0 -1 0
26 52 8 2 -1 0
31 44 0 0 -1 0
31 55 11 2 -1 0
```

In tests that spawn the rows after loading, run the initial visibility
sweep again. Otherwise the first death occurs on the wrong turn.
The test uses ordinary map assets and no embedded retail recordings.

```sh
make PLATFORM=embedded MOVIES=1 dc-compare
build/dc-compare --frames data/DCOLONY SCENARIO/AEROGEN/AERO01.MAP 3010 > /tmp/aero01.frames
build/dc-compare --frames data/DCOLONY SCENARIO/AEROGEN/AERO01.MAP 3010 /tmp/aero01.frames
make build/bin/tests/dark-colony/test_animation
SDL_VIDEODRIVER=dummy build/bin/tests/dark-colony/test_animation
```

The frame trace gives turn and random index, then ID, team, type,
native X/Y/Z, HP, heading, sprite, FIN row, direction, label, sequence,
phase, timer, mode and hidden flag for each pose. Layer records follow
in draw order. A dot denotes the current sheet. Replay against the same
trace checks deterministic selection. To check the original independently,
decode the FIN records selected by the captured set pointers.

The close battle on turns 2–240 has 2704 paired slot samples, including
inactive animation modes. With postmortem HP normalized to zero, position,
HP, heading, phase, timer and mode all match. Comparable layer commands
also agree. FIRE turns by actor are Trooper 166, Reaper 123, Sarge 163,
Gray 175, Sy-Demon 96 and Gorrem 52. This gives 775 against the previous
248. The difference came from both combat and animation selection.

Independent Wine runs used the original executable with the AERO07 and
AERO08 scenario files in the opening mission slot to isolate initial
state from prior career progression. The gameplay and sight checks compare
the random index, balances, active actor multiset, AI destinations and
grid mask 0xff83fc00. There were zero mismatches on these samples.

| Scene | Turns | AI destinations | Sight cells |
|---|---:|---:|---:|
| Extended close battle | 3–1100 | 413 | 15740928 |
| Range | 3–320 | 366 | 4558848 |
| Docking | 2–170 | 224 | 2422784 |
| AERO07 | 2–360 | 155 | 8041600 |
| AERO08 | 3–420 | 143 | 9363200 |

The original city memory does not write a perv marker for the local
city. The expanded tower at (66,81) in AERO08 retains elevated sight.
Dropping the latter exposed a discrepancy at (75,81) on all sweeps from
turn 16 through 420. The four RGB comparisons above now match 912447
of 917504 battlefield pixels. The scout-home shot has 226835 matches,
1383 fewer than the earlier build. The changed pixels lie around the
aircraft and its shadow. The vent and tower samples still agree completely.

**Unknown.** A separate attempt to start COUN04 in the opening slot
requested the CD. No retail run of that setup was counted. A successful
test-player route only establishes reachability. It cannot certify the
original outcome under identical orders. These measurements do not cover
arbitrary late-game choices, every effect, the menu or movie presentation.

### AERO08 research hive and tower handoff

**Confirmed in the same ENGEXP capture.** On turns 3–420 the primary
set pointer of all three type 34 modules resolves to RSCHIVSTAND0.
The name is absent from ALBU.FIN. Its row 10 is RSCHHIVDIE0, a single
part drawing ALBU cell 13 at (−113,−38). BLEED2.FIN has the actual
standing strip at rows 134–141. The first frame draws ALBU cell 11 at
(−113,−43). Each frame lasts two world turns. The previous fallback
failed all 1254 observations of these modules. The 16-turn loop now
matches on all three. No BLEED2.SPR is needed. The FIN names its
source sheets in the layer commands.

Sync_Building 0x45f677 substitutes 0x70 for 0x51 when the side flag
at +0x28 is set. In AERO08 the three affected towers are still type
81 on turn 8 and become type 112 on 9, with unchanged city Z. Take
the mask before the periodic script runs. Immediate replacement
incorrectly advanced the change by one turn. Reproduce both cases
with the AERO08 section of test_animation.

For a second, independent check of draw order, pair slot, actor
type and native position, then dereference the set at slot +0x14
using the final heading. EXP compcode 0x474e64 maps the byte at
sprite +0x15 to signed depth bands. Even n maps to −3000 × (n / 2)
and odd n to 3000 × (1 + floor(n / 2)). Group the FIN parts by
descending band, preserving ties. Comparing unprocessed on-disk order
alone reported 2433 vent and 22 dropship differences in AERO01.
Using bands gave zero across the 206647 and 2388 original pairs.
This tests per-object drawing commands, excluding inter-object overlap.

Across AERO07, AERO08, the range fixture and the extended battle, the
additional check paired 201777 samples outside scripted dropships.
All 191203 active, in-range rows and ordered parts matched. There were
10399 inactive poses and 175 indices outside the newly selected strip.
The latter have matching cursors but unknown retail pixels. This check
overlaps the earlier gameplay and battle traces.

ORTSDC1 version 11 adds BLEED2 before the expansion sprite IDs.
Verify older state signatures using the old single frame and the
original expansion boundary, then translate loaded IDs. Loading
7ffd4f95 version 9 and pre-change version 10 archives succeeded.
On AERO01 a version 9 save at engine tick 200 resumed through tick 600
at random index 198. Versions 10 and 11 reached index 185. On AERO08
versions 10 and 11 both reached index 162. Format compatibility does
not imply historical simulation replay.

### Council Wars campaign openings, turns 3–750

The reference is ENGEXP.EXE (SHA-256
`2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92`).
Addresses marked EXP refer to the matching symbols in EXP.EXE
(`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`).
The 16 retail captures load each MAP, SCN and TRO in the first slot of
its own campaign with fresh progress and no player input. Compare with
`dc-compare --retail ROOT SCENARIO/AEROGEN/AERO02.MAP 750 AERO02.trace`.
The original traces start at world turn 3. Additional Wine samples of
the same setup include the earlier turns and the internal order stack.
The following checks also run in test_animation and test_fog.

**Confirmed.** EXP Tick at 0x423238 (ENGEXP 0x4199b8) writes 0xe6
to the charge of a registered commander before the initial strength
limit is calculated at 0x4232f5. Five preplaced commanders across
AERO02, AERO04 and COUN04 begin at 230 and reach 253 on turn 750.
The initial charge of later arrivals remains 64. The infantry release
adds the queue exit delta at EXP 0x425057 to the city cell and uses
the center (0x41c868, 0x41c883). In AERO02 the Trooper appears at
Y 1408 on turn 27. The two turn 31 exits in COUN03 and COUN06 use
30848 and 1664. The earlier inference from the 79-pixel FIN point
added 8 native units to the simulation coordinate. It places only art.

**Confirmed.** vent_check (EXP 0x41b4ab) pushes object_venting
(0x41b86f) onto the worker and returns. In AERO07 slot 208 precedes
worker 217, allowing that worker to mine immediately. On turn 366
the deposit at (52,18) falls to 11988 and side 4 has 417 credits.
On 750 these are 11700 and 307. Always paying on deployment was
disproved by COUN08. Workers 175 and 256 have already run when
vents 267 and 277 deploy them on 64. Both deposits still hold 40000.

**Confirmed.** The VISION instruction in AERO02 follows the sweep.
The viewer mask on turn 16 is 0x40000000 and changes to 0x60000000
on 17. Cell (61,8) holds 0x20000000 through 31 and 0xa0000000 on 32.
Refreshing immediately explored 8027 extra cells on seven maps at 16.
The city memory in draw_sprites (EXP 0x44ff01, side +0xc24) is separate
from the six perv markers. Store the last seen type per viewer in the
city slot whenever any part of its footprint is visible. Read the
old cell codes as a fallback for existing ORTSDC1 saves.
Interactive offers retain their immediate refresh. No packet changes.

### Construction, dispatch and Krusty's spending

**Confirmed in the same ENGEXP setup.** EXP start_building 0x42167c
sets the pending byte at side +0xc14 + slot. The primary channel at
actor +0x14 is off until installation. do_building 0x421d10 reserves
one transport per side (+0x19ae), independent of the manifest slots.
For orders processed before world turn 4 it skips the flight. Later
orders call start_do_approach 0x4219f1. The dedicated ship occupies
city slot 6. city_get_drop_offset 0x45f101 indexes 0x4a0560 by slot
and multiplies the offsets by eight. Its native Y deltas for center,
barracks, factory, science and research are 136, −256, 256, 176, 248.
Height is 900 (human) or 1412 (Gray) plus 3t². Arrival displays
t = 50 through 1 and retains the last height for one more turn.
Departure displays t = 0 through 49. Neither flight draws random
offsets from the normal landing stream.

**Confirmed.** approach 0x421be4 starts the module's BUILD strip at
frame zero with countdown zero. Subsequent frames use the same FIN
delays as normal poses. The stand strip starts and the prerequisite
becomes available on the turn that starts departure. The reservation
ends 51 turns later. Processing by city slot number explains the
one-turn difference between the two follow-up approaches below.

| Map and module | Paid | Ship arrives on screen | First BUILD | First STAND |
|---|---:|---:|---:|---:|
| AERO02 Science Pod | 8 | 9 | 60 | 143 |
| AERO03 War Fold | 4 | 5 | 56 | 167 |
| AERO03 Breed Pod | 172 | 218 | 269 | 412 |
| AERO05 Breed Pod | 4 | 5 | 56 | 199 |
| AERO05 Gene Sac | 204 | 251 | 302 | 451 |
| COUN02 Science Pod | 4 | 5 | 56 | 139 |
| COUN02 Robot Factory | 168 | 191 | 242 | 325 |

**Disproven.** Paying for a building does not complete the AI goal.
is_building 0x47735a, done_building 0x477407 and satisfy_build_goals
0x478f18 hold the current step while that slot is in progress. This
eliminates the early debits on AERO03, AERO05 and COUN02. The old
30 Hz timing also showed DROP row 115 instead of 94 on AERO02 turn 60.
Use test_animation for that transition and both AERO05 installations.
test_barracks_production and test_production_requirements exercise
sequential purchases. The original upper bound of 300 engine ticks
did not include departure and approach. The ALIEN10 foundation route
waits for the initial 219 world turns before ordering a Brozaar.

### Group allocation and simultaneous guard checks

**Confirmed.** Compare EXP ai_allocate_found_resources 0x478a46,
ai_get_type 0x4771ef and attack_choose_minor 0x47ad3b with the
ENGEXP army lists on turn 4. The list head is at AI +0x1faa +
task × 0x12fc + group × 300, followed by its tail and nine counts.
The next link at actor +0xd2 uses −2 for unassigned and −1 for end.
Class eight includes static mission units. Equal class scores favor
the smaller group including those units. In AERO06 side 2 has 26
members including eight FETU, six WATCH and one drop link. Sy-Demon
207 joins group 1 and receives (77,132). COUN07 includes the dish,
two SALA and the beacon for side 7. COUN08 side 3 includes four
cameras and the transmitter. A whitelist of mobile combatants
produced the right zones but assigned them to the wrong actors.
Reproduce the AERO06 decision in test_ai_skirmish.

**Confirmed.** At turn 35 in COUN03 the fresh Trooper in slot 250
executes guard_stuff (EXP 0x41ce8f) after the older guards. The
turns to headings 96, 103 and 33 belong to slots 204, 209 and 214.
Calling the guard on the intervening engine tick handed each draw to
the preceding actor, leaving the end-of-turn RNG index unchanged.
Their first visible difference was on 52. test_animation checks
both headings and the RNG cursor. The 748-turn retail comparison
now agrees on the entire COUN03 opening including the sight grid.

### Target selection, pushes and projectiles

The addresses here use the EXP image identified above. Reproduce the
observations with the same ENGEXP setup. In addition to the 750-turn
traces, read world +0x94c for the turn and +0x7d48 + slot × 0xdc for
each actor. Use the same slot number only within one lifetime.

**Confirmed.** Acquire_Target_Range (0x44a817) tests the occupant and
the observer mask at the reserved cell. The 797 positions at 0x4491ba
cover the circle through radius 16. The same 3256 bytes occur at file
offset 0x33490 in the UK DC executable, 296378 in EXP and 209744 in
ENGEXP. Equal squared distances have a fixed irregular order. Four
bits per cell hold the rank within its distance. Keep ground, air and
buried candidates separate. A WATCH, light, fuel marker, beacon or
drop link can occupy a cell without being a valid weapon target.
For AERO03 slot 230 at turn 269, team 2 sees (58,64) and cannot see
the victim's current (57,63). Gray fires GRAYFIREB4 at heading 151.
At turn 733 the patrol in 299 keeps its lock on 200 across a waypoint
because the occupied cells are adjacent.

**Confirmed.** The scoring branch at 0x44ae43 gives direct shots equal
priority. Area weapons start at 50, add 100 for an armed target and
200 for type +0x60. That flag also covers city modules. For each
occupied ground square in a 3 × 3 neighborhood add 10, or subtract
15 if the candidate is allied. The team test refers to the candidate
even for a neighboring square. On COUN07 turn 641 Osprey 220 selects
the War Hive at (56,128) via (55,126) over the Atril at (44,119).

**Confirmed.** Lock_And_Fire 0x41aa8d draws the scatter byte before
Fire_Missile 0x45a878 draws the phase. Inspiration still consumes
scatter. AERO05 Barrager 158 fires at 170 on turn 592 toward
(18816,23624), heading 153, velocity (−49,−34), duration 41. It
hits on 604. The mine guard wakes on 605–606. Guns 5 and 62 use the
infantry damage class at speed 50 and consume an extra impact draw
like gun 38. See AERO08 commander 289 on 599. detonate_missile
0x45ae41 visits X then Y. Even a rounded zero sets the hit flag at
+0xc7 in missile_do_damage 0x45ab18 (AERO03 slot 240 on 126).
The damaged Xenowort tower in AERO02 receives a hit on 526 before
the following turn advances its overlay.

**Confirmed.** Handle_Block 0x41dc42 sends the last junction probe
to +0x35. A yielding guard with a target tests offsets 0, +1, −1,
+2, −2 (attack_find_a_clear_spot 0x41a716). For an unarmed yield,
get_a_clear_spot 0x41a493 shuffles candidates after the ordered
search fails. See COUN02 slot 210 on turn 2. At 0x41e0b3 the
eleventh attempt sleeps seven turns plus one pop, compared with
four ticks for a normal obstruction. Slot 195 sleeps through 10.
object_asleep 0x419ddc wakes on damage. Replanning retains mode 2
for pursuit, so 184 stops on contact at 18 and pursues (37,72)
at 52. Repeated obstructions at a friendly vent must allow a retry
once the other unit leaves (J2PLAY03 at (30,7)).

**Confirmed.** A completed 32-step route pops before a new guard
check (AERO02 slot 171 on 447). path_fly 0x45ea77 advances diagonally
then straight. Muddle_To 0x41d8c4 can detour on the air layer as
well. In AERO08 Ortu 287 bypasses a blocker near (100,55) on 2282.
In COUN08 slot 161 cannot use its own occupied cell as a free
junction on 2473.

**Confirmed in COUN06.** general_run 0x478fa0 allocates before the
task handlers unregister casualties. On turn 1196 the dead scout in
214 still counts in the side 2 comparison at 0x478c1f. Reinforcement
182 joins attack group zero and goes to (36,90). Sending it to scout
at (80,110) consumed four extra draws. Later, move_one_square at
0x41a1e7 clears the previous push when a step pops. Slot 227 supplies
a fresh direction 7 on 2103. On 2104 move_many_squares 0x41e070
returns to guard upon contact with 181. We_Got_Pushed 0x41a8f8 now
reserves (47,87) before lock. At 2108 the heading is 17 and
GRAYMOVE12 shows row 38. These observations run in test_animation.

### Campaign tactics, releases and recovery

**Confirmed.** The conflict query at EXP 0x47abbe uses the platoon
index, independent of the destination (AERO02 turn 492 and COUN05
turn 684). find_good_station 0x479fbe measures from the candidate
toward the platoon. On AERO04 turn 2168 zones 97 and 185 are both
13 from 191 in that direction and 14 and 13 in reverse. The lower
zone wins a tie. army_handle_minor 0x4867cd includes registration in
the stopped counter at +0xcf. After 60 checks the others can advance.
A failed tower deployment also starts the wait again. Inspect AERO06
on 2220, 2568, 2604 and 2677.

**Confirmed.** capture_handle 0x47bc32 assigns using the body cell.
AERO02 worker 206 receives its job on 684, one decision after 652.
In COUN07 the earlier waiting worker 239 takes priority over 279 on
1952. ai_compute_zones 0x477bd9 forgets a former enemy once a visible
friendly occupies the same slot (COUN08 slot 153 on 1780).
The allocator at 0x425d55 retains the end of the troop pool even
after the last slot empties. At 1635 in COUN07 slot 291 is empty
and the end is 292. Reusing the wrong slot changes the order of
shots at 2309. ORTSDC1 version 12 stores this limit in two bytes
formerly padding after the random index. Older saves rebuild it
from the live slots. Their previous direct-flight byte is cleared
before an aircraft resumes on the new route planner.

**Confirmed.** do_building_code 0x41c6ce visits the city and its
transports before mobile slots. AERO03 side 3 pays on 176, waits for
a departure on 218 and starts on 219. The unit arrives on 256.
COUN05 releases commander 219 and Sy-Demon 220 on the same turn.
On COUN08 the Osprey reusing 176 rolls heading 197 on 2182.
Sync_Building 0x45f677 starts an upgrade immediately. Inspect
MNDHIV2 on AERO06 turns 172–214 and the upgraded Science Pod on
COUN07 turns 244–316.

**Confirmed.** A tower order issued on 688 for Xeno 284 leaves the
current pose for that turn. XENODEPLOY0 starts on 689 and the
type becomes 42 on 712. The guard keeps MOVE through a pivot
until a shot or a failed acquisition. Check_Animation 0x43545f
bounds the pose when selecting a shorter strip. The light transition
precedes the sight check (AERO02 turn 752). Repair at 0x41be6e runs
in slot order. On COUN08 healer 155 precedes 293 on 2682, then heals
from neighboring occupancy on 2683. Charging precedes healing on
AERO08 turn 2326 and COUN08 turn 2784. In COUN08 commander 290
falls on 2402. The pickup after the projectile pass respects NOPICKUP
at side +0xbb4 and the FUNK hold in start_rotting 0x41ef65 and rot
0x41f11e. Recovery uses ship slot 7 on 2469.

**Verification and limits.** Run test_animation with the combined
DC and CW data. The per-map checksums are from the ENGEXP traces.
They cover all 11968 world turns from 3 through 750, 95744 balances,
1164608 living troop records including charge, and 249987584 masked
sight cells. The independent full-record comparison also covers
1587 AI destination changes, 12705 commander charge observations
and 138380 deposit samples. No difference remains in these checks.
The inactive goal bytes of two reused slots retain older values in
ENGEXP (AERO03 slot 253 for 43 observations, COUN02 slot 328 for
297). Their new occupants have no such order. Keep new objects
initialized rather than inheriting a stale destination.

For animation use `dc-compare --frames ROOT MAP 750`. Pair by type,
side, position and heading, then resolve the primary FIN label and
phase independently using the original data. The 1405850 resolved
pairs agree in row, phase, timer and ordered layer commands. The
count excludes 118898 paired entries with playback off, 12824
transport entries without a unique pose match, and 2343 raw phases
outside their directional label. These exclusions and the actual
pixel output are separate from the comparison. No inference about
unseen combat or player-controlled games follows from the checksums.

### Full Council Wars opening sample through turn 3000

The same ENGEXP image ran all sixteen maps in Wine. The COUN04
opening slot worked with both of the user's disc trees available
to the original loader. Repeat captures filled missed turns. For
each map and turn the chosen capture supplied all fields. Overlaps
agreed on the turn, random index, light timer and mission clock.
Compare only world turns 3 through 3000 inclusive, with fresh careers
and no player commands. Do not extrapolate to all possible battles.

**Confirmed.** Across 47968 turns, all 4624338 living dynamic
records agree on team, type, 8.8 coordinates, health and heading.
So do the 383744 balances, 47968 random indices and 1001955584
visibility cells masked with 0xff83fc00. The turn-by-turn
comparison uses a multiset and counts unmatched entries on either
side, including spawns and removals.

**Correction to the exclusions above.** draw_sprites at 0x44ff01
calls Check_Animation at 0x43545f before drawing. The comparison
can resolve all 2343 raw phases beyond the shorter strip after
turning on the shorter sample. Reset the frame and load the first
delay without decrementing it. All 12824 unmatched transport
entries are switched off in the original. This gives 1408193
comparable visible or off-screen active poses through 750. The
longer run yields 5539527 such poses with 7530 phase resets.
There are 486459 paired entries with playback off and 63856
off entries for absent transports. They contribute no layer
matches. The comparison checks the primary channel against FIN,
independent of final compositing, lighting and input overlays.

**Confirmed.** guard_stuff calls do_heal_stuff at 0x41be6e.
A healer without a patient retains MOVE after its last leg.
See Zisp 294 at (99,54) on AERO08 turn 1367 and Medi-Craft 152
at (60,134) on COUN08 turn 1508. The recovery saucer spawned
on COUN08 turn 2402 shows SAUCSTAND0 row 475 immediately after
the missile pass. Deferring the final sprite selection by one
turn left SAUCMOVE0 on the first frame.

**Confirmed.** Compare type pointers +0x80, +0x84 and +0x88 in
the 0x118-byte ENGEXP table starting at 0x4fb7e8 with EXP
do_building_code at 0x41c746. Above 11/16 HP use STAND, above
5/16 use BURN, else SCRCH. A one-shot installation takes priority.
In COUN08 city slot 3 falls from 1668 to 1640 on turn 2943 and
switches to MINDHIVBURN0 in BLEED.FIN on 2944. The next frame is
row 79 with timer 1. Damage and standing strips can belong to
different sheets. All fourteen city rows have both damage pointers,
but type 33 points to MNDHIV2STAND0 for all three. The similarly
named MINDHIV2BURN0 is not the selected set.

Use test_animation for these late frames. All 5539527 primary
poses agree on FIN row, phase, timer, mode and ordered layers after
these changes. ORTSDC1 version 13 adds BLEED to the base sprite
catalog. Restore the previous expansion sprite offset for versions
11 and 12 and retain the earlier mappings. Tested old saves and
fresh round trips on AERO01, AERO08, COUN02 and COUN08.

### Barrager point orders and movement reservations

**Confirmed.** Use the ENGEXP image above with AERO01 in the
opening slot. Remove the first message and reinforcement at (9,9)
from a private copy and append `4 10 3 0 -1 0` to its SCN.
Select the Barrager, choose the crosshair button and click the
ground. Use the first changed target at actor +0xa6 and +0xa8 to
date the click. In EXP, do_sattack 0x42802e sets +0x36 and request
0x12. start_second_attack 0x421194 tests squared 8.8 distance against
the gun range squared times 65536. The route checks it between legs
in move_many_squares mode 4 (0x41e070). do_second_attack 0x42133e
then calls Lock_And_Fire 0x41aa8d. The pivot, FIN launch and reload
pop are the same as for an acquired target.

| Click turn | Target cell | Last body position in 8.8 | Heading | First shot | Second shot |
|---|---|---|---|---|---|
| 61 | (16,3) | (2151,2928) | 224 | 165 | 242 |
| 61 | (11,7) | (1152,2688) | 239 | 70 | 147 |
| 59 then 78 | (16,3) then (8,7) | (1407,2688) | 224 | 89 | 166 |

For the first run the old implementation fired on 104 at
(1537,2818). Treating point range like an occupied target released
the next square while still integrating that step. In the third
recording the request on 78 stays pending through 82. The pivot
toward (8,7) starts on 83. test_animation issues those orders.

The three samples contain 917 recorded turns. The cursor, shooter
position, heading, FIN phase, timer and mode all agree. For all 83
flight observations also compare XYZ, velocity, age, launch delay,
remaining flight and direction. Missile mode 2 is the effect after
impact, outside that flight count. For example, on turn 178 the
first shell switches to mode 2 at (4191,912) with no flight left.
The lifetime of that separate visual is not checked here.

### Selection projection in a synchronized flyby

**Confirmed.** EXP cl_draw_select at 0x44c0f4 reads the body X and
sums Y and Z. It calls cl_world_to_screen 0x40c685 at 0x44c253.
The signed distance to the viewport center is divided toward zero.
Only then are the CLIENT marker offsets added. draw_engine_sprite
0x44b55e instead quantizes absolute world positions. Reusing the
rounded sprite anchor therefore displaced a badge by one pixel.

For the AERO01 scout fixture above, read the ENGEXP turn before and
after a Wine desktop framebuffer grab. Use only grabs that retain
the same turn. This time the two recorded orders were accepted on
220 and 284, at (4416,2584) and (904,992). The pointer was parked
over the sidebar during the return. Select the Osprey and render
with camera (−60,−3130), cell size 32 and detail 2. Compare RGB
inside (4,6) through (515,453), without a nearest-turn search.

On 172 the marker's bright row is Y 40. On 380 the marker begins
one pixel to the right of the uncorrected result. On 405 the actor
at (911,900) has height 600 and health 726. The dozen bright pixels
begin at (50,231). All 229376 RGB samples on both 404 and 405
agree with the original after the marker change. The earlier picture
labeled 405 also had the pointer in the field and the pose and
beacon from a neighboring turn. For that older capture, changing
the simulation phase to fit the image would contradict the
animation trace. Use test_selection_overlays for the marker.
Impact sprites require a separate check on the outbound flight.

### Flight and impact frame clock

**Confirmed.** In EXP Update_Missiles 0x45be0e four calls to
tick_missiles 0x45b7cc precede an animation update for every
projectile with a set pointer, including the ones created on the
current turn. The linked list starts at world +0x4690a. Each
0x28-byte entry at +0x32cc8 stores mode at +0x1c, the animation
set at +0x20, phase at +0x24 and delay at +0x25. A mode 2 effect
retires when the animation at +0x26 switches off. draw_missile_sprites
0x450982 suppresses display during the launch delay.

In the synchronized ENGEXP scout flight above, a Xenowort shot
enters flight at 267 and impacts on 269 at (4480,2686,600).
XENOEXPLODE0 in SPAK.FIN has twelve rows, each lasting two world
turns. On 269 the phase and delay are already (1,1). They reach
(6,0) on 280 and (11,0) on 290. The effect disappears on 291.
The second impact starts at (1,1) on 286. The previous presentation
timer still showed phase 5 on 280. Test this in test_animation and
use test_drop_fin_states to check the individual authored frames.

**Measured.** Of 229376 RGB samples on turn 280, the change to the
effect clock reduces the mismatch count from 1716 to 62. The 176
desktop captures use the same world turn on both sides and include
the original cursor when it overlapped the field. Comparing against
the first presentation frame per turn gives 113201 mismatches out
of 40370176, down from 164740. Comparing against the last frame
of that same turn gives 35733. This second check lets the smooth
presentation reach the integrated body position. Both counts
include effects, occlusion, selection and palette changes. These
observations establish neither a full-screen pixel match nor an
exact display timestamp for the desktop capture.

### Rechecking the campaigns after the combat changes

**Confirmed in open-rts.** The command routes won 15 HUMAN, 15
ALIEN, 8 AERO, 8 COUN and both seven-part tutorials separately
and again in six consecutive series with debrief handoff. Run
`make test-dark-colony-campaign test-dark-colony-continuity` with
the DC and CW installation under data/DCOLONY. The full routes
inspect the scenario layout, use regular commands and check victory.
The separate objective fixtures do not count as playthroughs.

In ALIEN05 the commander frees the eastern squad and withdraws
before crossing the ridge to wires 17 and 18. ALIEN09 crosses the
first wire and draws the pursuit east while block 5 arms the exit.
In ALIEN11 the western approach to the Exploiter at (23,6) has a
long detour. The two Gorrem can siphon from the near side of the
ridge while the aircraft cover the retreat. In COUN04 staggering
three Gorrem through the batteries leaves enough strength to
cross wire 6 and clear the prototypes. Both starts won at 10900
engine ticks.

In AERO08 block 11 opens (44,37). The player secures it with a
second Exploiter and deployed Firestorms, upgrades the Barragers
using DEPEND rows 75 and 76 and reserves five guns for block 12.
The air route avoids the southern screen after the second hive
falls. A fresh start won at 63000 engine ticks. After AERO07 the
commander entered with rank 2 and nine kills. That route won at
64350. These timings describe test orders and do not constrain
the engine. No full command stream from these victories has been
executed in ENGEXP.

### Pickup ordering and late AI destinations

**Confirmed.** Compare changed 8.8 orders at actor +0xa6 and +0xa8
on active computer-controlled player slots, excluding wildlife.
The order marker at +0xc6 excludes stale bytes on slot reuse. The
first 748 turns reproduce all 1587 events in the shorter recordings.
The 16 longer traces include 4582 destination checks. Use
`dc-compare --retail ROOT SCENARIO/COUNCIL/COUN08.MAP 3000 COUN08.trace`
to compare each by slot on the same turn.

COUN08 revealed 14 incorrect slot associations even though all
observed trajectories agreed. On turn 2469 a saucer reaches the
fallen commander at slot 290. EXP do_drop_ship at 0x4223a8 writes
150 to the rot timer. Only the later troop pass (rot at 0x41f1fc)
releases the slot. Until then set_troop_at 0x425d55 must skip it.
The Barrager released on the same turn thus takes 299. A later
Reaper receives 290. Releasing immediately reversed the two slots,
first visible in the order to (53,116) on turn 2476.

test_animation now checks both the release and the order. The
extended comparison matches all 4582 destinations and the same
living troop multisets, balances, sight cells and random indices.
All 60 individual runs and the six full series retained the same
outcomes and completion ticks.

### Detaching a Petra-7 extractor (2026-12-21)

**Confirmed.** English ENGEXP.EXE, SHA-256
`2b07ba0d2c4f1ce47102efa289751354ddadd71c047ad26a463643a15e5fcb92`.
The corresponding named EXP.EXE functions are do_deploy at 0x427ee0,
object_venting at 0x41b86f and start_deploying at 0x41f551. Use the
separate fingerprints above. Observe the 0xdc-byte records at world
+0x7d48 on successive 66 ms turns. Read type +6, HP +12, the main
channel +0x14, frame +0x18, timer +0x19, mode +0x1a and command +0x37.

In a temporary AERO01.SCN append rows `6 11 6 0 -1 0` and
`6 11 40 15 50000`. Select the deployed worker and click open ground.
Command 7 leaves the worker attached. Stop also leaves it attached.
Enter or the exclamation button sends command 13. For the Human worker
the EDPLYSTAND2 set runs once, changing 47 to 6 after three turns
(1059 to 1062). A new move issued on 1061 starts turning on 1063.
The earlier click alone never moved the unit. Without a fresh order
a stationary worker reattached after 50 turns (766 to 816).
For a Gray seat, using type 14, SDPLSTAND2 runs once and 48 becomes
14 after seven turns (290 to 297). Both keep 800 HP. The existence
of SLUGRETRACT14 does not establish that it plays on this path.

With a separate worker and vent at (15,6), rate 15 and amount 150,
both workers went from 800 to 530 HP at turn 135. They returned to
their mobile types on 138 and 142. EXP object_venting checks whether
the next extraction exhausts the vent and subtracts 0x10e or takes
the fatal branch at 270 HP or below. No evidence of damage from manual
release was observed. Run tests/dark-colony/test_vent_states for the
two release timings, queued move, site release and depletion damage.

The port releases an exhausted site for task assignment immediately,
but retains the deployed pose and blocks physical movement until the
last FIN frame. In the 150-unit probes, turns 135–137 and 135–141
respectively use the original deployed rows. Pausing all thinker
processing instead changed late campaign behavior on ALIEN02, HUMAN10,
ALIEN12 and AERO08. Compare both workers with dc-compare --frames.

With the folding delay, the previous fresh COUN05 test squad lost at
tick 100500. The test player now uses the same home defense radius
as its returning commander, 25 cells. Victory still requires the
mission's own trigger and is checked using ordinary commands.

### Extractor deployment and capture sounds (2026-12-21)

**Confirmed** in DC.EXE (SHA-256
`1d626eb67245aafe4f3bdb76f5ae806715db780472b97a3e6458b7a340810161`)
and EXP.EXE (SHA-256
`9491f0ab90232d4ef8c17bd8c3b93b67af62210dee726df83a3b4db6bcacc7f9`).
In vent_check, DC 0x412add and EXP 0x41b7c5 compare owner +7 with the
local player. The calls at 0x412b08 and 0x41b806 pass category 5 (DPY)
and the worker's current type to the sight-gated positional player.
Only afterwards do the types change from 6/14 to 47/48. Both editions'
SLIST.DAT map 6 to EXPLDPLY (104) and 14 to SLUGDPY (98). The deployed
rows have no DPY entries. Docking bypasses the common deploy command.

In do_capturable, DC 0x413543 and 0x4135b7 and EXP 0x41c62b and
0x41c694 use non-positional XTR row 3 for both a transfer and a credit.
The worker's separate excavation loop uses ARTDIG (95) at DC 0x4127e0
and EXP 0x41b37c. A research reward uses XTR row 4 at DC 0x4128b5
and EXP 0x41b495. Rows 3 and 4 both resolve to CAPTURE (5). The loop
and research reward are separate from collecting a loose artifact.

Run tests/dark-colony/test_sounds on either edition. The offline mixer
retains a voice for each successful event. In a separate 4096-frame probe,
HUMAN02 at (69,48) went from silence to peak 3072 for the Exploiter and
16661 for the Brozaar. A visible opposing extractor stayed silent. Lens
transfer and fuel collection by a Trooper on HUMAN01 and AERO01 both
gave peak 6935 at full volume. Direct playback gave the same peaks.
These are port measurements. No retail waveform comparison was made.

### A congested factory gate on J2PLAY07 (2026-12-21)

**Confirmed port failure.** In a copy of a running 96 by 84 skirmish at
tic 43513, issue 50 purchases of one type with enough funds and submit.
At the barracks gate (11,68), 22 Troopers stayed queued after 1100 tics
with no progress. The occupant was yielding to an occupied destination
and kept a movement order. A new push could no longer move it. The same
probe stalled with 2 Exploiters, 22 Medi-craft and 19 Barragers left.
All 50 Reapers made it out in this setup.

The second pass of get_a_clear_spot (EXP 0x41a493, fingerprint above)
permits another push. Propagating the request to a stationary neighbor
instead of routing into it cleared all five queues. This is a tested
port recovery rule. Exact retail tie choices in a dense crowd remain
unverified. Reproduce without a saved game using test_production_queue_end.
The original path failed its Trooper check on both sets of game data.

**Scope correction.** Applying the extra push to every movement request
changed the scripted playthroughs. Even a single purchase can wait for
an ordinary guard check. Keep the unmodified second pass for walking
orders and short queues. A production run exceeding the eight adjacent
cells can spill into another ring. Enable the extra push on that run
when a stalled automatic sidestep drifts beyond its adjacent destination.
Flying units use their own occupancy layer. Leave explicit orders, patrols
and working extractors alone. Keep the flag through the final release.
Limiting it to a queue with more than one outstanding order stranded
the final Trooper and Reaper in separate runs. With the correction all
60 campaign and training maps completed in six consecutive series.

### Skirmish victory and commander recovery (2026-12-21)

**Confirmed port failure.** A J2PLAY07 save at tic 61187 had only three
records for the enemy. Type 81 had 1600 HP and only MF_RENDERABLE.
Type 73 had zero HP and type 90 was a collectible in capture mode 2.
Only the inaccessible city tower kept the side alive. Treat it like
the existing Pimp Tower. Loading the same state now returns victory on
the first outcome check, without attacking another target.

EXP.EXE 0x41f075 checks the commander field, 0x41f081 checks the world
mode and 0x41f09c checks the per-side pickup veto. The request at
0x41f0e8 uses the victim's cell. The port had disabled this flight for
every skirmish. Enable recovery for both sides in local skirmishes,
preserving NOPICKUP and the existing network rule. This is a requested
local behavior. Equivalence of the retail mode flag in every lobby
configuration is unverified. Run test_skirmish to exercise both pickups
and elimination with the city ornament still standing.

### Inspecting deployed units and their deposits (2026-12-21)

**Confirmed.** GAMESTAT prefixes T, XDEPLOY, EDPLY and SDPL refer to
STAND labels in TURR, XENO, EXPL and SLUG respectively. Looking them
up as file names discarded the marker entirely. EXPL and SLUG have
deployed facings 2 and 14. They have no deployed STAND0. Cache the
attachment or union of the standing extents by native type.

EXP.EXE 0x44d18c tests for a vent (40). The status path at 0x44d257
checks its rate, then uses the deposit at +0x0c and the rate at +0x32
in the numeric message at 0x44d29c. The port displays the selected
drill's remaining deposit next to its current and maximum HP. Exact
HP and the inspection behavior are user interface choices. Inspection
does not transfer selection or change the outgoing attack order.

**Confirmed palette issue.** JUNGLE.RMP row 0x48 turns already painted
index 138 (cyan) into 98 (red). The matching cyan row 0x4f produces
203 (dark cyan). Only the six indices in this team ramp change.
Terrain indices still use the original row. In the Russian MFONTO7
digits, inactive segments use shade 142 beside 143. Using the darkest
shade 143 for both improves contrast without dimming the lit segments.
Check test_hud, test_selection_overlays and test_sprite_shadows.

### Production, repair, research and activation frames (2026-12-21)

**Confirmed from the two binaries identified in the extractor sound
section and their FINs.** The original factory delay already matched the
BUILD or BUILDSTAND strip. The port rendered that channel only for
Troopers. The production overlay uses the existing remaining time,
the producer's common city origin and the authored layers. Examples
include BURN frames 252–256 for EXPL, 269–284 for BEON, HUBU 382–401
for BARR and 402–407 for REAP. The target unit enters the world once,
at the end. See test_production_release_times and test_production_queue_end.

EXP do_heal_stuff reads the healer's type at 0x41bed8 and starts its
+0xa0 animation on the recipient at +0x24 via 0x41c262 or 0x41c308.
The FIREA lookup at 0x452d0c supplies BEONFIREA0 and ZISPFIREA0 in
GLOT.FIN, frames 0–17 and 18–35. Each lasts 35 turns. The healer also
plays DPY at 0x41c42b. The effect follows the patient independently of
its movement. Rendering confirmed green lights on a Reaper for both.

EXP 0x41b339 reads the type's +0x9c FUNK strip for excavation. Both
EXPLFUNK and SLUGFUNK live in EXPL.FIN. Each has two eight-frame
directions, covering 200–215 and 216–231. The looping ARTDIG object
has two voices. Stop a site's voice on interruption or removal. XTR
row 4 plays on discovery. EXP 0x455c89 and 0x455e0e play XTR row 1
(ERUPT, 183) on reactivation. With renewable vents enabled, a J2PLAY07
probe at (20,72) went from 16000 to 0 at elapsed tic 25275 and back
to 20000 at 30554. See test_skirmish and test_sounds.

The alien city rows lacked the death states used by human buildings.
Their own DIE0 strips in BLEED and BLEED2 contain 26 to 32 frames.
The death sequence now finishes after losing occupancy. Run
test_building_damage for all seven modules and the human damage bands.

**Activation comparison.** Following the finite activation in EXP
object_deploying (0x420c84), count the initial frame once and apply the
FIN delays from the second frame. Use test_route_movement to compare
all five deployments. Maktor descends before opening. The last column
counts the effect after release, using one bounce cycle for Hyyk.

| Type | Deploy frames | World turns | Effect frames |
| --- | ---: | ---: | ---: |
| Lens | 7 | 13 | 37 |
| Maktor | 13 | 25 | 22 |
| LunaTek | 24 | 24 | 35 |
| Hyyk | 11 | 21 | 8 |
| Tektara | 17 | 17 | 27 |

In the previous J2PLAY07 probe the idle animation overwrote Maktor and
LunaTek with a single pose. Reset that channel before dispatching the
effect. The comparisons verify frame ranges and timing. Exact retail
framebuffer equivalence has not been measured.

### Production depth at the rear gate (2026-12-22)

**Confirmed port behavior.** With the J2PLAY07 city at (11,71) and the
upgraded factory at (12,73), the Reaper, Barrager and Firestorm use
(13,74). Their first frames covered the factory wall. The Osprey and
Medi-craft leave from (6,70). The Exploiter leaves at (7,71) beside
the center at (9,71). The map's larger Y coordinates project farther
back. Use the reserved cell to composite the rear release before the
producer. Keep the FIN origin and its existing frame clock.

The original command submission order at 0x43678e alone does not
establish final pixel order. This change follows the reported visual
behavior. Four sampled poses per unit and language showed the factory
occluding the rear releases. The other three units' images matched the
previous render byte for byte. Run test_production_queue_end for the
gate order, test_skirmish for the independent healing layer and
test_production_release_times for the native durations.

### Unlit HUD segments (2026-12-22)

**Confirmed on RU and EN.** The previous 142 to 143 substitution left
a faint outline in MFONTO7. Both shades also produce the checkerboard
behind the large MAINBUT resource digits. Clear only these two indices
in the ten small glyphs and the ten pictures beginning at the scount
75 base (104 in both MAINE files). Keep shades 138 through 141 and
the real zero glyph. Use the full font color for purchase quantities.
This is a contrast preference. Run test_hud to check both digit sets.

### Visibility checks for issue #13 (2026-12-28)

The December 19 EXP trace establishes a full sweep every 16 native turns
(about 1.056 seconds at 66 ms per turn). Each reserved move also marks
both endpoints immediately. A per-frame sweep as requested in #13 would
change the measured duration of sight around a departing actor.
`DC_SIGHT_PERIOD` and the movement step implement those two rules.

The world renderer submits visible actors before applying the fog
compositor. The HUD follows that pass. The same player sight check gates
picking, inspection, live minimap markers and world overlays. The AI
checks the observer's own team mask. A peace offer leaves sight unchanged,
accepting a sight offer adds the other team's bit, and withdrawing peace
preserves the separate sight agreement.

Reproduce with the following headless tests. The fog fixture checks enemy
picking with independent observer masks and the three minimap shades.
The diplomacy fixture checks the separate sharing agreements. The HUMAN03
model fixture checks the draw list for unseen aliens.

```sh
export SDL_VIDEODRIVER=dummy
make -sj3 build/bin/tests/dark-colony/test_fog \
  build/bin/tests/dark-colony/test_diplomacy \
  build/bin/tests/dark-colony/test_game_model_headless
build/bin/tests/dark-colony/test_fog
build/bin/tests/dark-colony/test_diplomacy
build/bin/tests/dark-colony/test_game_model_headless
```

### Indexed minimap terrain (2026-12-28)

**Confirmed.** The supplied `data/DCOLONY/DC.EXE` has SHA-256
`008052f5bc7fadfbf3809187256b000dd0115aaef1ab4fd0a9c26dfe93661f5a`.
The addresses here refer to this build. At `0x437533` the extension
string at `0x4713b8` is `ovh`. The loader at `0x437550` reads `0x3f00`
bytes. The generator at `0x437118` writes two 96 by 84 indexed images,
which the game caches through `0x437582`. The lookup at
`0x43759e..0x437621` maps each overview pixel (x,y) to the cell
`(x * width / 96, height - 1 - y * height / 84)` using integer division.
The pointers occupy the table at `0x4e33cc`.

With fog enabled the terrain blit at `0x436c61` starts at offset
`0x1107` on a 640-byte scanline, or (519,6). At `0x436ca8` a clear
exploration bit 31 yields index zero. With bit 31 set, the current sight
test at `0x436cb6` selects the top image for visible terrain and the
second image, 84 rows below, for remembered terrain. Both paths copy one
byte directly. The alternate path at `0x436ceb` copies the top image.
The calls to `0x4097f8` at `0x409c05` and `0x409c98` handle input.

**Reproduction.** The HUMAN03 map has 112 by 98 cells. Its OVH file
(SHA-256 `f48703577e72cc7a903197ac8bbfbc0b5d099019ea7e6bd63e374ba452905779`)
starts with four `e7` bytes in the visible plane and four `bf` bytes at
offset 8064. The following radare2 6.2.4 ESIL run supplies those samples,
four cell pointers, and a single observer bit to the original x86 loop.
The observed output for unseen, explored, seen by the observer and seen
only by another team was `00 bf e7 bf`. Adding the second team to the
observer mask (`0x03000000`) yields `00 bf e7 e7`.

```sh
r2 -q -c 'ps @ 0x4713b8' -c 'pd 72 @ 0x437550' -c 'pd 76 @ 0x436c4d' -c q data/DCOLONY/DC.EXE
r2 -q -e scr.color=0 -e bin.cache=true -e io.cache=true -e bin.relocs.apply=true \
  -c 'aei; aeim 0x7000000 0x10000; aer ebp=0x700f000; aer esi=0x7001000' \
  -c 'aer ecx=0x7004000; wv4 1 @ 0x700eff4; wv4 4 @ 0x700efec; wv4 640 @ 0x700eff0' \
  -c 'wx e7e7e7e7 @ 0x7001000; wx bfbfbfbf @ 0x7002f80; wv4 0x01000000 @ 0x700f018' \
  -c 'wx 0060000704600007086000070c600007 @ 0x4e33cc' \
  -c 'wx 00000000000000800000008100000082 @ 0x7006000' \
  -c 'aer eip=0x436c6f; aesu 0x436d1a; p8 4 @ 0x7004000' \
  -c q data/DCOLONY/DC.EXE
```

**Port.** The scenario owns the indexed data and releases it on unload.
The HUD uses the level palette directly. The original loader treated
pairs of bytes as RGB565 on MTG maps and skipped the file on MAP maps.
Of 99 supplied overviews, 97 contain the full two images. TEST/ATRAIN4
and TEST/ATRAIN7 are shorter than one image. Their encoding is unknown.
The port keeps its generic shaded background for missing or incomplete
images. Retail regeneration of absent data is outside this comparison.

`test_route_movement` checks both endpoints on the reservation turn.
Repeat the map smoke check with
`env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check data/DCOLONY SCENARIO/HUMAN/HUMAN03.MAP SPRITES/TROOPER1.SPR`.

## Bottlenecks software frame times and menu input (issue #34)

**Measured in open-rts.** The original software renderer at `3aa86b46`
took a median 7.35 ms per frame on Bottlenecks. The indexed version
at `7fc3482f` with the shared menu submission change took 5.29 ms.
The ranges of batch means were 6.51–8.54 and 4.55–7.29 ms respectively.
This is a fixed-scene comparison on Darwin arm64, Apple Clang 21.0.0
with the Makefile's optimized build and SDL 2.32.10. The next pre-refactor
revision `eb4af642` failed to compile its driver because it already calls
the changed HUD and drawing interfaces.

**Method.** Use a disposable build of each revision and the same data
root. `SCENARIO/MPLAYER/J2PLAY05.MAP` has SHA-256
`959bc4f72d1015ff07c70ba5b8c31bf4f663b61efd20d5b9f1d2f0ad8758fc15`.
Both runs loaded 112×98 JUNGLE with 14 units and six resource vents.
Inside the level screenshot branch of `driver/d_main.c`, immediately
after the last `P_UpdateSight()`, set `app.cam` to (-176,-128) and
clear selection on all units. Loop from `renderer_begin_frame` through
the HUD, appending `renderer_end_frame(&renderer)` on each iteration.
The screenshot write stays outside the loop. Warm 60 frames, then
measure five batches of 120 frames with `SDL_GetPerformanceCounter()`
and `SDL_GetPerformanceFrequency()`. Divide each batch by 120.
Run the two executables in old, new, new, old order and take the median
of ten batch means per executable. The timing instrumentation was confined
to the disposable drivers.

```sh
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/dark-colony \
  --window 640x480 --software --screenshot /private/tmp/bottlenecks.bmp \
  data/DCOLONY SCENARIO/MPLAYER/J2PLAY05.MAP
```

The versions have different window and camera defaults. A comparison of
their defaults would draw different areas. This measurement excludes
simulation and file I/O.

**Metal presentation.** On the arm64 macOS host with SDL 2.32.10, the
accelerated Metal renderer matched all 921,600 RGB values across three
640×480 presentations of that indexed BMP. The second frame pans by 37
pixels. The third pans by 74 after a simulated renderer reset. The video
test intercepts presentation only in its test build to read SDL's back
buffer before the swap, then calls the real present function. Each pixel
is compared with the palette entry for the corresponding framebuffer byte.
This exercises the single full-screen texture upload that replaced the
per-tile copies implicated in repeated tiles.

To repeat the check on a Mac with a display, generate the BMP above, then
run the following opt-in test. The default headless test uses SDL's dummy
driver and software renderer.

```sh
make build/bin/test_video_lifecycle
SDL_VIDEODRIVER=cocoa SDL_RENDER_DRIVER=metal build/bin/test_video_lifecycle \
  --accelerated /private/tmp/bottlenecks.bmp
```

**HUD tables.** The current shared widget definition is `menuitem_t`.
`hud/m_menu.c` draws the table and handles focus and input. `hud/hu_bar.c`
provides counters, the clock and product pages. Games supply their native
artwork and specific controls. These are the current names for the shared
HUD roles described in issue #34.

**Input.** A field used to check the currently held button to distinguish
a click from Enter. This suppressed Enter while the mouse was still down.
Fields and lists now name their submit targets in the page definition.
The shared responder checks visibility and eligibility, and page focus
changes clear pending pointer and key presses. `test_menu_items` exercises
this with a disabled target, chat field and list. `test_menu` verifies
campaign setup, training and the LAN pages. A carried leader name can
fill all 17 positions before training starts, so the test edits it with
Backspace before typing a new one.
