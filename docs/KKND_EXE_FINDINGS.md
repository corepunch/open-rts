# KKnD loader evidence

## Unit stats from UNITS.CFG (2026-10-02)

**Confirmed from `data/KKND/UNITS.CFG`.** Its header documents the units:
speed is approximately pixels per second, reloads are sixtieths of a second,
tspeed is approximately quarter turns per second, range is pixels and i/v/b-dmg
are damage against infantry, vehicles and buildings. A volley fires `volley`
shots `reload` apart, then waits `reload2`; turretless units ignore both.
KKnD map tiles are 32 pixels (`w_map.c` rejects other sizes).

**Implementation.** Every `ACTOR_TYPES` row now uses its native row:
`max_hp` = hitpts, `speed` = px/32 cells/s, `turn_step` = tspeed quarter turns
per second, `attack.range` = px/32, `cooldown_ms` = reload*1000/60,
`shots`/`reload_ms` = volley/reload2 where present, and `attack.versus` =
i/v/b-dmg selected by victim `armor_class` (infantry 0, vehicle 1, structure
2). Shared `P_Attack` now applies `versus` and volley reloads to direct hits.
The former values were invented: HP and damage were one quarter of native,
speeds 4-14 cells/s instead of about 0.6-3.75, and cooldowns used 11 ms per
sixtieth.

**Consequence.** Riflemen and Berserkers both have 96-pixel range, so the
SURV_01 Berserker answers in place instead of advancing; the earlier
"outside the Berserker's range of 2.5" finding below came from invented data.

**Unknown / not ported.** Accuracy (acc) has no engine equivalent. Bomber and
Wasp have no native range or reload; their 3-cell range and 3000 ms delay remain
engine values. Whether tspeed turns the body or the turret is not traced.

Verification: `build/bin/tests/kknd/test_units_cfg` compares all 57 actors
with `UNITS.CFG`.

## Integration after PNG removal (2026-09-13)

The rebase onto `d09886c` retains the native indexed sprite representation and
the removal of PNG loaders, bundled OpenDR/OpenKrush images, and OpenKrush
production rows. Historical PNG and interface findings below remain evidence
of the former implementation; their runtime behavior and reproduction commands
are superseded. The research simulation still supports native Outpost/Clan
Hall radar and laboratory upgrades, but the removed category/research UI and
PNG-only Barracks/Warrior Hall are not restored. The historical C rules importer
now accepts only a source root and output `.inc`, with no icon copying.

Mission placement uses the linked CPLC decoder documented below, with main's
complete generated `cplc_names[]` lookup. The duplicate fixed-stride CPLC scan
and its separate map-owned placement array are removed. No new retail asset
or executable investigation was performed for this integration.

Verification: `env SDL_VIDEODRIVER=dummy make test` checks native mission counts,
combat attachments, all runtime state frames, tanker anchors, research, and an
empty production table. The obsolete PNG-building and category-UI fixtures are
removed. Loader fixtures now inspect retained indices and render through the
shared palette path instead of expecting a texture at load time. This preserves
main's BIM index-zero transparency contract, superseding the former fixture's
opaque span-zero expectation; retail span-zero semantics were not reverified.
The health-bar widths retain the previously documented infantry/vehicle/building
categories independently of the now-empty production table. Temporary AI
diagnostics confirmed missing product definitions are null; AI skips those
entries without creating units or spending oil.

## Representation cleanup (2026-09-09)

**Confirmed by asset-loader comparison to `46f826a`.** All 47 installed LVL map
candidates and MOBD members 0–99 match, including rejected candidates. There
are 44 successful maps and 57 successful MOBD members. Every map comparison
includes the terrain-atlas pixels as well as map metadata and initial mobjs.
Default screenshots are byte-identical. This task did not inspect KKND.EXE and
makes no new executable-address or retail-behavior claim. See
[loader verification](LOADER_REFACTOR_VERIFICATION.md) for commands and scope.

Representative SHA-256 fingerprints:

- `data/KKND/LEVELS/640/SPRITES.LVL`:
  `3e7dbe10624c706afd963e18f54f780052e6ee0b415fc8008add6e37de669ae6`.
- `data/KKND/LEVELS/640/SURV_01.LVL`:
  `66243cfff0f49e22684be6b7074a4bdf71d370f54e22a96d025b0fdcb7af85f7`.

The existing MAPD decoder reads the layer count, layer-offset table, palette
count and palette, then LRCS dimensions and tile offsets. It still skips the
four-byte Gen1 tile prefix and treats index zero as transparent only on upper
layers. Atlas frame numbering, including the gap before the first upper layer,
is unchanged. Palette conversion now writes the final terrain atlas directly;
upper-layer visibility is accumulated from those same pixels while decoding.
There is no need to retain expanded per-layer pixel images or scan them again.

MOBD animation ordering still follows the existing timing/offset traversal.
Only frame offsets are retained until cell allocation; each image then decodes
directly into its own texture. TRPS bit 0 still mirrors the decoded image.
Displacement remains `(width/2,height/2) - authored offset`. Raw and RLE images
retain index-zero transparency. Oversized transparent RLE runs now reject like
oversized literal runs; a fixture covers this malformed-input correction.

**Correction (2026-09-13):** preserving this formula did not establish correct
placement. It is OpenKrush's center-relative displacement, not our renderer's
ground point. See the anchor investigation below.

`MUTE_07.LVL`, `SPRITES.LVL`, and `SUPSPR.LVL` remain rejected as map candidates.
The manifest deliberately includes non-map containers and unsupported MOBD
members; these failures are not interpreted as corrupt retail assets. Animation
selection limits, member-name aliases, and the retail meaning of unsupported
members remain **unverified here** and were not changed.

## Native SURV_01 mission starts (2026-09-13)

**Confirmed from the shipped `SURV_01.LVL` asset; KKND.EXE was not inspected.**
The first CPLC member has a 20-byte header followed by four linked-list heads.
Each object record stores native pixel coordinates at offsets `+5` and `+9`,
linked-list pointers at `+16..+28`, a name pointer at `+52`, and the native
team at `+56`. The declared CPLC size covers the structured records but not the
string table; strings are bounded by the following MAPD asset.

Traversing all four lists with node cycle detection finds 33 mobile unit
records in `SURV_01.LVL`:

- Survivor team 1: 10 `UNIT_SURV_INFANTRY`, 2 `UNIT_SURV_BIKE`, and 1
  `UNIT_SURV_PICKUP`.
- Mutant team 2: 17 `UNIT_MUTE_BERSERKER` and 3 `UNIT_MUTE_WOLF`.

No starting building record was found in the CPLC unit names. The loader maps
these records to the common actor types and divides native pixel coordinates by
32 to obtain world cells. The initial camera is the centroid of the player
formation. This camera rule is **inferred** from the native player positions
and the expected first view; a distinct retail camera record has not yet been
identified. Starting credits remain the existing 5000 per side.
See the later CPLC oil survey for resource nodes. BOXD remains undecoded.

The old two-base setup was synthetic: it placed drill rigs, tankers, buildings,
units, and vents at map-quarter positions. It is removed. A focused check is:

```sh
env SDL_VIDEODRIVER=dummy build/bin/kknd --check
```

## Runtime sprite catalog and native animation channels (2026-09-12)

**Confirmed from assets**, using the SPRITES.LVL fingerprint above. No executable
was examined. `R_InitSprites` previously returned success without loading any
actor sheets, so the interactive renderer reused its fallback rifleman sheet.
It now loads each actor's catalog member once and binds the common sprite table;
subsequent calls retain existing textures when production introduces new types.

The native pointer table before the first image record has seven channels of
sixteen 32-bit animation offsets (448 bytes). Zero slots retain their position.
Compacting nonzero offsets and grouping the result into blocks of sixteen is
**disproven**: it combines different channels on sparse actors. Limiting the
result to four groups also loses authored frames. Complete sixteen-direction
sets now share logical temporal frames; sparse channels retain each sequence
individually. Image pixels, TRPS flip flags, and authored displacement formulas
are unchanged. No missing poses are synthesized.

Two reproducing cases (offsets relative to the MOBD segment):

- Survivor mobile Derrick, member 65: member at 4132641, pointer table at
  4133117, first image record at 4133565. Channel 4 contains sixteen one-frame
  idle sequences, channel 5 one simple frame, channel 6 sixteen two-frame move
  sequences. Logical movement starts at 2, corresponding to flat frame 17.
- Dire Wolf, member 19: member at 1661004, pointer table at 1662396, first image
  at 1662844. Sparse channel 3 contains separate 16- and 24-frame sequences;
  channel 4 has sixteen idle poses, channel 5 sixteen five-frame attacks, and
  channel 6 sixteen seven-frame moves. Logical idle/attack/move starts are
  40/41/46 (flat indices 40/56/136). Treating sparse channel 3 as one rotational
  sequence with maximum length 24 loses sixteen frames; that intermediate
  hypothesis was rejected. The resulting definition has 53 logical frames.

Pinned OpenKrush sequence definitions corroborate those movement/attack starts
and the following building idle selections. Native channel 4 begins at the
listed logical frame; the preceding simple frames include construction art.
Selecting frame zero displayed flags or incomplete buildings.

| Building | Member | Idle frame |
|---|---:|---:|
| Survivor drill rig | 75 | 7 |
| Survivor power station | 74 | 5 |
| Survivor outpost | 52 | 170 |
| Survivor machine shop | 37 | 5 |
| Survivor repair bay | 56 | 20 |
| Survivor research lab | 57 | 5 |
| Evolved drill rig | 50 | 5 |
| Evolved power station | 49 | 5 |
| Evolved clan hall | 13 | 132 |
| Evolved blacksmith | 8 | 5 |
| Evolved beast enclosure | 3 | 5 |
| Evolved menagerie | 42 | 1 |
| Evolved alchemy hall | 0 | 5 |

**Remaining limitations:** tower bases and turrets are distinct native
sequences. OpenKrush's base idle flat indices are guard tower 16, missile
battery 26, cannon tower 64, machinegun nest 16, grapeshot 32, rotary cannon 80;
their normalized indices are 1, 11, 4, 1, 2, 5 respectively. Changing the
single current state to those bases alone would discard the turret, so tower
composition remains unresolved. Air members 82/83 do not use channel 4 for
idle. OpenKrush contains asset-specific missing-frame patches and presentation
offsets; none were adopted. Retail timing and animation dispatch remain
**unknown**; sequence names are corroboration from that pinned port, not a new
executable trace.

Reproduce with `make kknd-info` and
`env SDL_VIDEODRIVER=dummy make test-kknd`. The runtime sprite regression loads
all 57 catalog sheets, checks distinct textures and cache retention, verifies
Derrick/Wolf frame counts and corrected idle selections, and checks every
generated state's frame bounds. `build/bin/kknd --screenshot /private/tmp/kknd.bmp`
under the same dummy video driver verifies initial building presentation.

## OpenKrush interface and production/research port (2026-09-13)

**Confirmed from the pinned OpenKrush source and PNGs**, with provenance in
`REFERENCES.md`. No original executable was examined in this task; consequently
there are no new retail function addresses or executable behavior claims.
The user explicitly requested OpenKrush's additional gameplay rules.

- `SidebarWidget` and `SidebarButtonWidget` use 48-pixel cells at the right
  edge, with a separate product column. Infantry, vehicles, buildings, towers,
  and walls use the faction's own six-frame `actors/<faction>/sidebar.png`.
  The buttons, palette, icons and frame assets are separate UI images, not
  entries in gameplay `sprnames[]`.
- The embedded palette in individual PNGs is **not the rendered palette**.
  `core/rules/palettes.yaml` selects `core/rules/palette.png`. Keeping palette
  indices and replacing the palette reproduces the authored colors;
  decoding directly into embedded-palette RGBA was a disproven approach.
  Transparent index is 0. The upstream player-color range is 8–13; custom
  building images currently use the base palette, without team translation.
- Infantry uses the new Barracks / Warrior Hall, not Outpost / Clan Hall.
  Outpost / Clan Hall produce structures. Evolved vehicle production is split
  between Blacksmith and Beast Enclosure. The old Drill Rig construction
  queue and Clan Hall infantry queue were incompatible with these rules.
- `games/kknd/products.inc` contains the 55 supported actor products as C
  literals: faction, category, cost, producer, normal-speed build duration,
  tech level, build limit, and label. Research Lab / Alchemy Hall have limit 1,
  including queued buildings. Normal OpenKrush speed is 25 tics per second,
  so authored production ticks convert to milliseconds by multiplying by 40.
  The importer reads only these explicit fields and a checked registry of
  existing actor identities; it is not a general YAML inheritance interpreter.
- `Researchable.NextTechLevel` chooses the next authored level that unlocks
  something for that specific producer. The default mode unlocks all products
  at that level. Rebuilding a destroyed producer starts at level 0. Labs can
  research themselves through level 5. Research is an ordinary state-entry
  action on the lab mobj, with the target's stable object ID, not an array index.
- `Researches.StartResearch` computes cost `250 + 500 * nextLevel * rate / 100`
  and time `400 + 300 * nextLevel * rate / 100`. Lab levels 0–5 have rates
  `{100,90,80,70,60,50}`. Only the per-level term is discounted. At our 30 Hz,
  an integer accumulator executes exactly 25 research steps per second.
  Incremental debits preserve the reference's rounding, including its initial
  zero-cost step. Insufficient cash pauses progress. Repeating the order
  cancels research without refund; a busy lab cannot accept another target.
  Destroyed/captured targets cancel; normal production can run concurrently.
- `ProvidesResearchableRadarInfo` enables the radar/friendly dots at level 1
  and visible enemy dots at level 2. These levels are included in the base's
  next-research calculation, even where no new product uses that level.
  Research fields participate in the network consistency checksum.
- Barracks sheet: 847×192, `FrameSize=121,96`, `FrameAmount=13`, idle frame 3,
  authored sequence offset (-5,0). Warrior Hall: 396×220, `FrameSize=130,110`,
  no FrameAmount; OpenRA's complete-cell rule yields 6 frames, idle frame 3.
  The remaining six columns of the Warrior Hall image are not an extra frame.
  The first loader attempt incorrectly required FrameAmount and rejected this
  valid sheet; the loader now follows OpenRA's metadata default.

Asset SHA-256:

- Barracks: `bea6942782ab61fdf16c9c65d563ddbcfc5a8c5bf9d843c1b4801e817fcca5ff`
- Warrior Hall: `643715dfcaec7a829e56ac2638b3876f2deb52007339701eda65f76691cf0cec`
- Shared palette: `a75ec48dca69a3f5bab08a3064b8c9c370daef861ea2124a197585c97fffc7d3`

Reproduce the committed economy and icons, then verify:

```sh
make build/kknd_rules_import
build/kknd_rules_import reference/OpenKrush games/kknd/products.inc games/kknd/ui
make kknd-info
env SDL_VIDEODRIVER=dummy make test-kknd test-info-gen
```

`test_research` checks exact debits, timing, per-producer unlocks, lab upgrades,
limits, radar, checksum changes, cancellation, destruction and ownership.
`test_research_ui` checks button-to-world targeting and both faction palettes.
`test_runtime_sprites` checks every runtime state frame, including both new
buildings. `test_production` checks AI progression through the tech gates.

**Port boundaries:** this adds OpenKrush production/research rules to the
existing simulation; it is not a complete OpenKrush engine port. Wall placement,
bombing, deconstruction selling, technician repair, auto-research, infinite
queues, full combat balance, mobile-building deployment and construction-stage
presentation remain unported. Corresponding unsupported sidebar actions are
visibly disabled. The new structures use their authored idle images; research
progress is shown for the selected structure. The existing scenario startup,
combat, harvesting and building placement remain engine behavior. The minimap
currently shows known decorations and unit markers, not a terrain thumbnail.

## Uncommanded human tanker movement (2026-09-13)

**Confirmed engine bug**, not retail behavior. Temporary
`OPEN_RTS_DEBUG_TRUCK` logging recorded human owner 0, tanker id 2 at
(10.50,10.00), receiving an AI harvest assignment to vent 5 at (44.00,34.50).
The logged distance-squared was about 210 rather than the actual 1722.5.
`vent->attachment` is already an `fvec2_t`; applying `fixed_to_float` to it
moved every candidate toward the origin during nearest-deposit selection.
Additionally, the AI ran for human owners, so it issued the movement without
player input. This disproves a sprite-facing or southeast movement-vector bug.

The fix skips human players, restricts orders to the AI's own owner, and uses
`fvec2_distance_squared(vent->attachment, position)`. The shared AI fix landed
in concurrent networking commit `89cfc04`; this task adds the specific KKnD
regression. `test_truck_orders` checks 1,800 untouched simulation ticks, a
subsequent explicit movement order, and a synthetic AI tanker whose nearest
vent is far from the origin. Diagnostic logging is removed from the code.

The committed companion `openkrush/{barracks,warriorhall}.yaml` files are the
unchanged upstream sequence definitions. The PNG loader reads their authored
idle Offset, which is shared by all frame sequences in these two sheets;
there is no filename-specific placement adjustment. Frame-count and offset
checks are part of `test_runtime_sprites`.

## Sprite anchors and tanker rotation (2026-09-13)

**Confirmed from native assets and OpenKrush source**, revision
`76c634d05984e48e1e474460c46607aee0bc78a1`. SPRITES.LVL SHA-256 remains
`3e7dbe10624c706afd963e18f54f780052e6ee0b415fc8008add6e37de669ae6`.
No KKND.EXE instructions were examined; this establishes agreement with the
requested OpenKrush reference, not an independently traced retail draw routine.

Evidence chain:

- `MobdFrame.cs` reads X/Y offsets at frame-record bytes +0/+4 and the TRPS
  pointer at +12. `MobdImage.cs` mirrors each decoded row for Gen1 TRPS bit 0.
- `MobdLoader.cs` converts those offsets to a center-relative sprite offset:
  `(width/2 - OffsetX, height/2 - OffsetY)`. The authored anchor describes the
  resulting mirrored image; the loader does not reflect the offset again.
- Our renderer subtracts `spritecell_t.ground_point` from the object position,
  and reflects its X component as `width - ground.x` when flipping pixels.
  Feeding the OpenKrush displacement into that field is **disproven**. It moves
  infantry below/right of their selection markers and makes vehicles swing
  around the object position as dimensions and flip flags change.
- The MOBD loader now stores the native offset directly for unflipped frames,
  or `(width - OffsetX, OffsetY)` for flipped frames. The shared renderer then
  produces `top_left = position - native_offset` for either case. This keeps
  the existing renderer contract and decoded pixels; no per-unit adjustment,
  guessed center, or shared-renderer change is needed. This also follows Doom's
  use of authored sprite offsets (`reference/DOOM/r_things.c`, `R_ProjectSprite`).

Survivor oil tanker (member 73) idle records are at MOBD-segment offsets
`4405007 + 28*n`, for native clockwise facing slots n=0..15:

| Slot | Image size | Native anchor | Flip |
| --- | --- | --- | --- |
| 0 | 29x55 | 14,26 | no |
| 1 | 37x55 | 21,26 | yes |
| 2 | 51x50 | 27,23 | yes |
| 3 | 63x45 | 31,20 | yes |
| 4 | 67x36 | 34,18 | yes |
| 5 | 62x45 | 31,22 | yes |
| 6 | 51x55 | 27,26 | yes |
| 7 | 37x57 | 22,26 | yes |
| 8 | 28x56 | 13,26 | no |
| 9 | 37x57 | 15,26 | no |
| 10 | 51x55 | 24,26 | no |
| 11 | 62x45 | 31,22 | no |
| 12 | 67x36 | 33,18 | no |
| 13 | 63x45 | 32,20 | no |
| 14 | 51x50 | 24,23 | no |
| 15 | 37x55 | 16,26 | no |

Temporary `OPEN_RTS_DEBUG_KKND_ANCHOR` logging showed slot 0 drawn at `(0,-1)`
instead of `(-14,-26)` relative to its object, and slot 4 at `(-68,0)` instead
of `(-34,-18)`. All 9,142 decoded frame instances across catalog members 0–99
now produce the negative authored offset. Before/after comparisons retain the
same 78 accepted members, pixel hashes, image sizes, native offsets, flip flags,
lump counts, and logical-frame counts. Ground-point metadata is intentionally
corrected. Diagnostic logging was removed after verification.

**Confirmed companion PNG bug:** the Barracks and Warrior Hall loader left
ground points at zero and used the sequence offset as displacement. These
centered sheets require `ground_point = frame_size/2 - sequence_offset`:
Barracks `(65,48)` for 121x96 with offset (-5,0), Warrior Hall `(65,55)` for
130x110 with offset (0,0). The loader now encodes the entire placement in that
anchor; no separate displacement remains. Sequence metadata and pixels are
unchanged.

`test_runtime_sprites` compares actual world rendering against direct placement
using the native table above for all 16 tanker facings, plus both PNG buildings.
It failed on tanker slot 0 before the fix. Loader fixtures check reflected and
unreflected anchors (including an anchor outside the image), untouched pixels,
malformed spans, and cleanup. Reproduce with:

```sh
make
env SDL_VIDEODRIVER=dummy make test-kknd test-loader-kknd
env SDL_VIDEODRIVER=dummy build/bin/kknd --screenshot /private/tmp/kknd-anchors.bmp
```

Verification passed: full build, KKND suite and loader fixtures, and headless
checks for KKND, Dark Colony, and Dark Reign. The corrected KKND screenshot was
visually inspected; Dark Colony and Dark Reign screenshots are byte-identical
to their before-fix baselines. Tags were regenerated.

## Selection health bars and native UI search (2026-09-13)

**Confirmed engine behavior:** the removed circle was drawn by the shared
renderer, explicitly selected by KKND's `SELECTION_STYLE_CIRCLE` configuration.
It was not a native KKND sprite. The user's supplied original-game screenshot
shows framed health bars above selected units, without ground circles.

**Confirmed OpenKrush implementation:** at the pinned revision above,
`Mechanics/Ui/Traits/AdvancedSelectionDecorations.cs` selects the status-bar
overlay and emits no additional selection outline. Its companion
`Mechanics/Ui/Graphics/StatusBar.cs` draws rectangles, not an image asset:
outer RGB (206,206,206), inset (16,16,16), green fill rows (0,255,0) and
(0,181,0). The empty lower fill is (49,49,49); the empty upper row is gray.
The health-only small variant is six pixels high, with a two-pixel inset;
the big variant is seven high. `mods/openkrush/rules/core.yaml` specifies
widths 16 for infantry, 32 for vehicles/towers, and 64 for buildings.

**Native asset search, bounded result:** a temporary C diagnostic walked each
animation's frame pointers and decoded its images using `decode_mobd_image`.
The following offsets are relative to the DATA segment (file offset +8), in
the same SHA-256 SPRITES.LVL documented above:

| Member | Name | Member start | Pointer table | First frame | Frame references |
| --- | --- | --- | --- | --- | --- |
| 10 | Buttons | 559712 | 561932 | 562672 | 185 |
| 17 | Cursors | 1548487 | 1549371 | 1549547 | 155 |
| 22 | Extras | 1741072 | 1743256 | 1743704 | 392 |
| 30 | Gui | 2377068 | 2377776 | 2377980 | 59 |

Buttons, Cursors, and Gui contact sheets were visually inspected. No matching
framed health-bar image was found there. Buttons frame references 167–170 are
32x8 colored strips, but lack the screenshot's light-gray enclosing frame;
reference 169 was also inspected enlarged. Cursors includes 82x18 segmented
meters, which likewise do not match. Gui contains interface panels and menu
labels. OpenKrush's Extras sequence definitions identify weapon effects,
explosions, craters, and death sequences. These observations do **not** prove
that no other native resource or executable drawing path exists; the original
executable's health-bar implementation remains **unknown**.

The gameplay loader rejects members 10, 17, and 30 because their pointer-table
spans (740, 176, and 204 bytes) are not multiples of a sixteen-facing channel.
That restriction must not be treated as absence of images. The diagnostic
enumerated the animation frame lists directly, without synthesizing gameplay
channels or registering UI images in `sprnames`. No runtime loader change was
needed for the procedural bar. To reproduce the header evidence on this
little-endian host, the first Buttons animation has timing 268435456, frame
offset 562672, and terminator 0:

```sh
od -An -tu4 -j 559720 -N 12 data/KKND/LEVELS/640/SPRITES.LVL
od -An -tu4 -j 562680 -N 28 data/KKND/LEVELS/640/SPRITES.LVL
```

**Implementation consequence:** KKND now overrides the engine overlay with a
procedural health bar using the confirmed OpenKrush border/fill geometry and
category widths. Selection alone enables it, including full health; dead and
unselected objects have no selection bar. The fill remains green and shrinks
with HP. Bars use the current sprite's screen bounds, as requested for this
engine's presentation; OpenRA's separate mouse bounds, YAML placement offsets,
damage-state colors, and extra oil/research/veterancy rows are not ported or
claimed as reproduced retail behavior. Existing product categories supply the
widths without authoring another per-unit mapping.

The engine default is now a green sprite-bounds rectangle plus a health bar;
7th Legion uses that default. Games can replace both through `draw_overlays`,
whose context now includes the sprite bounds. Dark Colony's native sprite
overlay and Dark Reign's configured brackets remain their game overrides.
Full/reduced-health previews and a selected KKND scene were inspected headlessly.

Verification: full build and generated-file consistency checks, all four game
test suites, all four headless smoke checks, and regenerated tags. Three
existing Dark Colony synthetic rendering fixtures omitted their FIN coordinate
mode; that omission was corrected so they exercise the intended renderer path.

## Opening combat: layered fire, retaliation and deaths (2026-09-13)

**Confirmed engine omissions:** a temporary `OPEN_RTS_DEBUG_COMBAT` trace of
SURV_01 recorded Berserker id 15, type 9, HP 80, damage 10, target id 0,
range 2.50, and death state 0. Riflemen stop within their range of 4, outside
the Berserker's range of 2.5. Damage did not record the shooter; generic AI
base defense requires a base, and this native opening force has none. Every
KKND death entry was S_NULL. The old combat test stopped at the first HP
reduction, so it missed both retaliation and presentation failures.

The fix is shared engine behavior, as requested: `P_DamageMobj` credits the
shooter (the originator for missile impacts), makes an idle combatant acquire
that enemy, and preserves an existing live hostile target. Shared thinker
movement pursues visible targets into the unit's data-defined range and
updates its path when a target changes cells. `A_Look` uses the same range,
visibility and target validation as moving combatants. Attack states stop
movement while their animation plays. There is no KKND AI callback, base
requirement, mission-specific trigger, or new balance value. This follows
Doom's `P_DamageMobj` source/target wake-up rule in `reference/DOOM/p_inter.c`;
flow-field movement and visibility remain this engine's existing RTS rules.

**Confirmed native assets and pinned reference sequences:** SPRITES.LVL has
SHA-256 `3e7dbe10624c706afd963e18f54f780052e6ee0b415fc8008add6e37de669ae6`.
A temporary C inspector followed the native animation lists, seven-channel
pointer tables, frame records, and point lists. Offsets below are relative
to the DATA segment (add 8 for file offsets). OpenKrush revision
`76c634d05984e48e1e474460c46607aee0bc78a1` supplies sequence names/timing;
links are in REFERENCES.md. No DOS executable instructions were traced.
`file` identifies the installed KKND.EXE as DOS/LE with embedded DOS4GW;
its SHA-256 is `92cc8440992620e91de596f266b6dd23e58650efd85ccdb1521ffab766393e21`.

| Sprite member | Member offset | Channel table | First frame record |
| --- | ---: | ---: | ---: |
| Extras (22) | 1741072 | 1743256 | 1743704 |
| Rifleman (34) | 2733128 | 2734216 | 2734664 |
| Pickup (54) | 3699753 | 3700393 | 3700841 |
| Monster Truck (47) | 3352575 | 3353215 | 3353663 |
| Dire Wolf (19) | 1661004 | 1662396 | 1662844 |

Extras channels 0 and 1 each contain sixteen two-frame sequences: flat starts
0 and 32, logical starts 0 and 2. Channel 4 contains sixteen eight-frame
sequences, flat start 64/logical start 4. Unreferenced simple animations
follow at flat 192/logical 12. Therefore:

| Presentation | Simple animation offset | Flat start | Logical start | Frames |
| --- | ---: | ---: | ---: | ---: |
| Medium vehicle explosion | 1741216 | 224 | 44 | 13 |
| Survivor infantry death | 1741640 | 308 | 128 | 15 |
| Evolved infantry death | 1741708 | 323 | 143 | 15 |

OpenKrush's `die` for Dire Wolf uses its own logical frames 2–14 (13 frames).
Death boundaries use its 120 ms per frame, rounded cumulatively to engine
30 Hz tics: 54 tics for infantry, 47 for the Wolf and vehicle explosion.
The complete sequences run on the dying mobj and end at S_NULL; there is no
separate effect/corpse lifetime. All infantry share their faction's death
sequence; the opening bikes and Pickup use the medium explosion. Other
vehicle-specific deaths are not newly inferred from this investigation.

**Layer composition, explicitly requested engine presentation:** preserve
every native frame, then append two complete firing poses to each supported
gun sprite. These share the first shooting body image with the two Extras
muzzle frames, using ordinary `spritelayer_t` layers and existing renderer
ownership. Native frame counts remain 11 (Rifleman), 4 (Bike), 53 (Wolf), and
4 (Pickup); runtime definitions add two composed frames. The state table
splits the old four-tic first attack pose into two two-tic states. Only the
first calls A_Attack, so damage and cooldown do not double. Later body attack
frames stay unchanged. Rifleman/Saboteur/Sniper/Shotgunner/Vandal/Crazy Harry
use the infantry flash; Bike/Wolf/Pickup use the vehicle flash. Berserker
throws a projectile and has no gun-muzzle layer in the reference. Porting its
projectile flight is outside these presentation changes.

Frame byte +24 points to optional 16-byte records `{id, x, y, z}` terminated
by id -1. Point 0 supplies the weapon or turret location. Signed x/y are
converted by arithmetic shift 8, exactly as `MobdPoint.cs`; absent points
mean no additional displacement, as in `OffsetsArmament.cs`. Sprite flip
flags do not reflect these already-authored points again. With native body
anchor B, point P, and flash anchor F, the flash's offset relative to our
body canvas is `B + P - F`. For a turret, P is the sum of body point 0 and
turret point 0. This is an anchor conversion, not a tuned visual offset.

For example, Rifleman north shooting frame 2736120 has point list 2740760:
point 0 is (3,-21), after point 2. Pickup north idle frame 3700841 has point
list 3702221, with point 0 (0,3). The actor's own channel-2 turret frames
3701737 onward have no point lists; using them produced a malformed north
pose and put flashes at the mount. That attempted composition is
**disproven as the intended turret selection** and is not retained.

**Confirmed decompiled reference lookup, corroborated by OpenKrush:** pinned
OpenKKnD revision `3702e29992d0abf5e3b0648a57858fd578afc991`,
`src/_unsorted_data.cpp`, gives `turret_4x4Pickup` the member
`MOBD_MUTE_MONSTER_TRUCK` (0x2f = 47), and the Pickup UnitStat references that
attachment. The companion handler is labeled `UNIT_AttachHandler_Turret`
at 0x4479d0 in this Extreme-version reconstruction. These addresses are
**not** mapped to the installed DOS executable. OpenKrush's Pickup sequence
independently selects MonsterTruck.mobd and comments on the broken native
Pickup north frame. Reusing member 47 is thus a documented table lookup,
not a guessed sprite-name alias. Applying that Extreme lookup to the DOS
assets is **corroborated/inferred**, not a new DOS instruction trace.

In the installed member 47, channel 1 is sixteen single-frame turret poses,
logical frame 0. Its north frame 3354559 points to 3356231 with point 0
(0,-14); east is (13,-5), south (0,5), west (-13,-5). Pickup bodies retain
their own point lists. The turret now aims on its own through the engine's
turret support: Pickup body pictures from the idle pose on carry their point 0
as the turret's mount (a mirrored picture's authored point is unmirrored for
storage, since the renderer mirrors mounts), and the Pickup decodes its own
copy of member 47, `UNIT_SURV_PICKUP_GUN`, whose frames 1 and 2 become the
turret firing with each flash at turret point 0. The body's fire poses are
bare. Native Pickup channel 2 is still preserved individually. UNITS.CFG has
no turret tspeed, so the turret's turn rate (twice the body's) is authored.
Full retail firing dispatch remains unported, as do exact DOS timing-word
semantics.

Verification:

```sh
make kknd-info
make
env SDL_VIDEODRIVER=dummy make test
# Optional eight-facing contact sheet of both flash phases and native deaths:
env SDL_VIDEODRIVER=dummy OPEN_RTS_TEST_COMBAT_BMP=/private/tmp/kknd-combat.bmp \
  build/bin/tests/kknd/test_combat_rendering
env SDL_VIDEODRIVER=dummy build/bin/kknd --check
env SDL_VIDEODRIVER=dummy build/bin/kknd --screenshot /private/tmp/kknd-opening.bmp
```

`test_combat` drives one native opening Rifleman into the first encounter,
requires enemy advance and return fire, then requires a visible death state.
It separately checks every frame and exact total duration for all five opening
unit types. `test_combat_rendering` compares actual world rendering with
direct native-anchor placement for both muzzle phases in all sixteen facings;
point arrays preserve the inspected values, and checks require nonempty pixels.
The muzzle and death contact sheet was visually inspected. The existing anchor
test's camera was corrected to place its test objects on screen; previously
its pixel comparisons could compare two empty offscreen renders. Shared
retaliation tests run against all four game data sets, without a mission or
base, and cover pursuit, return fire, moving targets, allies and removal.
Temporary diagnostic logging was removed.

Final checks passed: full build, `make test` (including all four game suites,
shared AI tests, generated-file consistency, layout, command and loader tests),
and all four headless smoke checks. The raw MOBD catalog was also compared
against a catalog binary built from the pre-change `w_spr.c`: all 100 member
candidates, including the same 78 accepted members, have identical hashes for
pixels, native frame definitions, flips and anchors. The intentional runtime
changes are the appended layered firing poses and Pickup turret composition.
The native parser refactoring does not change raw asset decoding. Tags were
regenerated, and the default mission screenshot was visually inspected.
The network regression also passed all seven modes, including packet loss,
setup mismatch, desync detection, peer quit and the model path. Its UDP bind
requires running outside the filesystem/network sandbox; the sandboxed attempt
failed at bind before the network scenarios could run.

## Placement footprints (2026-10-08)

No retail executable was examined in this addition. **Confirmed reference
metadata:** OpenKrush revision `76c634d05984e48e1e474460c46607aee0bc78a1`,
`mods/openkrush_gen1/actors/{survivors,evolved}/buildings/*/rules.yaml`, defines
Building Dimensions and Footprint rows. Shared towers inherit 2×2 `xx ==`
from `mods/openkrush/rules/core.yaml`. The actor catalog now carries these
masks, with `x` blocking and `=` a passable cell that must be clear to place.
These are reference-engine footprints, not newly verified retail bounds.
Native MOBD layers/pivots still supply all rendered building art.

The shared engine preview reserves a valid chosen site, charges only after
acceptance and completes the building at that location. Mobile derricks keep
the existing in-place drill-rig conversion. Their harvesting/navigation rules
are unchanged. An attempted reuse of all these placement masks as dynamic
path obstacles exposed incompatibility with the existing central drill-rig
and power-station docking model. That change was rejected to avoid
changing docking rules. Physical footprint blocking is enabled only for the
new 7th Legion buildings, whose construction support is introduced here.

Reproduce with `env SDL_VIDEODRIVER=dummy
build/bin/tests/kknd/test_building_placement` and `test_ai` (both computer-player
oil economies must still grow). Placement also ignores aircraft, rejects live
ground mobiles and occupied/reserved foundation cells, and frees reservations
when the producer's queue is removed.

`tests/kknd/test_derrick_deploy.c` checks the current engine conversion
for both factions. Products 55 and 56 take 75 × 40 ms. At 2,999 ms the
mobile unit has no active deposit. At 3,000 ms the same unit ID, owner
and team identify a rig at the patch center. This timing and identity
describe the engine's existing production model.

## Oil patches and rig deployment (issue #36)

**DOS map data.** Across the 15 SURV, 15 MUTE and 10 MLTI levels under
`data/KKND/LEVELS/640`, 36 maps contain 336 oil patches. Three have zero
stock. The four CPLC lists contain records with little-endian handler 123
at +0 and MOBD 51 at +32. All carry the name `UNIT_DUMMY`, also used for
multiplayer starts. Those starts use handler 84 and MOBD 20. TRPS supplies
image data. The reader needs neither TRPS nor BOXD to identify a deposit.

X and Y at +4 and +8 are 24.8 pixels. Shifting each right 13 bits yields
the 32-pixel cell. In `MLTI_01.LVL` the record at segment offset `0x538`
has raw coordinates 19456 and 241152, giving cell (2, 29). The unsigned
word at +60 is 100. At 500 oil per unit this gives 50,000 oil. The level
has 21 patches. `MUTE_02.LVL` has one with 10,000 at (14, 30).
`MUTE_13.LVL` includes an empty patch at (9, 12). The SHA-256 of
`MLTI_01.LVL` is
`1b20ae4cff60d9aa1bad52ea0e31a8a0ea2c157ccbc2a9f8adb15f88b13e9185`.

**Reference behavior.** The pinned OpenKKND Extreme reconstruction in
`REFERENCES.md` names MOBD 51 and the +60 parameter in `kknd.h`.
`kknd.cpp` lines 4706–4750 center patches and multiply the parameter by
500. Lines 4602–4664 and 4819–4827 distinguish same-cell lookup from
initial rig placement, which snaps to the nearest patch within ten cells
by Manhattan distance. Of 54 preplaced DOS rigs, 53 start on their patch.
A Survivor rig in `MUTE_11.LVL` starts in (22, 6) beside its 100,000-oil
patch in (23, 6). The loader binds all 54, including that rig.

**Simulation.** A mobile derrick must be stopped on an unclaimed, stocked
patch to start and finish planting. The AI sends it to the nearest
reachable free patch. The map retains the remaining oil when a rig dies.
Only the new rig's allies can draw it after rebuilding. The existing
save format for resource vents carries the patch and rig ID. The
consistency hash includes the rig binding.

**Display.** MOBD 51 is a centered, nonblocking decoration. The marker
reads its stock from the corresponding vent each frame, so exhaustion or
a restored save changes visibility without a second copy of the amount.
The reference signals the patch script on depletion (lines 4680–4702)
and hides the draw job after the wait (lines 4749–4751). The indexed
rendering test compares the stocked marker to a direct sprite draw and
checks that the depleted marker leaves the frame untouched.

**Limits.** The reference mobile derrick checks the patch cell, turns and
plants a new entity (lines 4472–4539). The engine still converts in place.
The engine's 3×3 docking footprint and AI distance policy also remain
adaptations. The DOS tanker loading routine is described below.

## Mobile bases and paid construction (issue #36)

**Reference behavior.** The Mobile Outpost and Clan Hall Wagon use a
separate command from building construction. The Extreme command
checks the target building footprint on a self-click, plants a new base
on the same side and copies HP. The successful path sets its next mode
to `427C30` and waits for an animation event. The two 30-tick waits in
`427BB0` and `427BF0` do not establish this path's duration. After spawning
the building, the script waits ten ticks before removing the vehicle.
The mobile command has no credit charge. The deployed base opens its
faction's construction group, including additional bases. See the pinned
OpenKKND source in `REFERENCES.md`, especially `kknd.cpp` lines 1648–1678,
22892–22927 and 33786–33815.

**DOS data.** In `UNITS.CFG` the two mobile base rows have dashes for
cost and build time. Their deployed forms each cost 1,000 and take 25
seconds. All four have 6,000 HP. The Extreme Machine Shop and Blacksmith
production lists enable mobile derricks but have no corresponding mobile
base offer. The engine dropped its free shop offers 34 and 35. Other
sources of vehicles in the original game remain unverified.

**Engine behavior.** A self-targeted order, the deploy command and the
build button all check the stationary footprint at the vehicle's position.
Terrain, reservations and other units can prevent deployment. The vehicle
itself vacates that space. Actions 57 and 58 consume the mobile base
immediately, preserving its ID, selection, owner, team, position and damage.
The engine uses the existing morph operation. The original sprite offsets,
animation delay and replacement entity timeline remain unverified in DOS.
Paid products 40 and 41 require an established base. The tech planner
uses deployment to start each faction's construction chain. KKnD save
layout 2 rejects older producer queues and the former per-rig oil model.

In the two-faction fixture the Mutant Blacksmith is at (74, 9) and the
second derrick is still moving at (71, 23) on tick 900. All four rigs
bind to their sites by tick 988. The test allows 45 seconds of movement
and checks all four positions, ownership and tanker income. Its production
clock runs faster than real time.

Run the map survey, save round trip, production boundary and AI cases with
the following commands.

```sh
make build/bin/tests/kknd/test_{oil_patches,derrick_deploy,mobile_base,ai,runtime_sprites}
export SDL_VIDEODRIVER=dummy
build/bin/tests/kknd/test_oil_patches --survey
build/bin/tests/kknd/test_oil_patches
build/bin/tests/kknd/test_derrick_deploy
build/bin/tests/kknd/test_mobile_base
build/bin/tests/kknd/test_ai
build/bin/tests/kknd/test_runtime_sprites
```

## DOS tanker loading (issue #36)

The installed `data/KKND/KKND.EXE` has SHA-256
`92cc8440992620e91de596f266b6dd23e58650efd85ccdb1521ffab766393e21`.
This identifies the file examined here separately from the disc hash in
[the setup notes](KKND_CD.md). The outer MZ ends at 0xf474. The BW
header's +0x1c link leads to the inner MZ at 0x26654, whose +0x3c
pointer locates LE at file offset 0x28fec. Code object 1 begins at
virtual 0x10000 and file offset 0x53454. With `scratch` pointing to an
empty directory, reproduce the listing from the repository root.

```sh
dd if=data/KKND/KKND.EXE of="$scratch/KKLE.EXE" bs=1 skip=157268
shasum -a 256 "$scratch/KKLE.EXE"
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
   -c 'pd 78 @ 0x48f40' -c 'pd 35 @ 0x474d0' \
   -c 'pd 31 @ 0x1a060' -c 'pd 35 @ 0x19efb' -c q "$scratch/KKLE.EXE"
```

The inner image has SHA-256
`9e4180b47ed95cdea618f71d934ea0cf35c9ea87e2a197c2cd9727b1d2e53696`.

- At 0x48f51–54 the loader reads the state at [esi+0x20] and compares
  its first 32 bits of cargo with 0x1f4. At 500 it switches to
  the return path through 0x48e70. Otherwise it follows state+0x0c
  through the rig's +0x20 record to the oil patch.
- At 0x48f84–8b it requests **one** oil from 0x474d0. The latter limits
  the withdrawal to the stock at patch+0x0c and subtracts it at
  0x4752b–32, or clears and unlinks the exhausted patch. Success increments
  cargo once at 0x48f98. The 5000 and 500 thresholds concern warnings.
- At 0x48ffc the loader reschedules 0x48f40. At 0x49019–26 it calls
  0x1a060 with EBX=1 and EDX=0x80000000. This stores the countdown at
  script+0x14 and wake mask at +0x28. The scheduler decrements at
  0x19f05, sets the high bit at 0x19f0f on zero and checks the mask at
  0x19f29. This gives one unit per loading update, consistent with the
  OpenKKND tanker at lines 32341–32392.

**Timing boundary.** The DOS wall clock remains unmeasured. The engine
uses the same 25 updates per second as the normal-speed OpenKrush
production conversion above. It accumulates 33 ms simulation steps
towards 40 ms draws. For both factions, `test_derrick_deploy` checks
cargo and stock after every step. Step 607 fills a tanker to 500 and
leaves seven of the original 507. A second tanker takes the last seven.
Save layout 3 rejects older saves that store the previous vent rate.
