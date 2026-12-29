# Warcraft II gathering and HUD evidence (2026-10-04)

For the newer 2X 1.3 executable and the current training, movement and
campaign checks, see the December 15 and 16 entries below. Older addresses
and statements about missing objectives refer to earlier builds.

## Completeness recheck (2026-10-11)

The [current source/regression audit](BLIZZARD_COMPLETENESS_AUDIT.md#warcraft-ii)
rechecks the dated feature lists against the current implementation and pinned
Wargus. No retail executable was run or newly disassembled; existing native
fingerprints remain applicable. **Confirmed:** naval/air waves, transport
ferrying, research and selected combat spell AI now exist in `p_ai.c`; the
October 7 description of wholly missing naval/air/spell AI is superseded.

**Still incomplete:** `W2_CheckVictory` returns for campaign missions other than
1. Wargus Human/Orc mission 2 rescue conditions and Orc mission 3 shipyard/oil
objectives remain useful implementation references, not implemented objectives.
Attack-ground, wall/rock destruction, passenger UI, full results and campaign
restrictions remain open. The ALOW decoder's recalled layout is explicitly
**unverified** by native editor data and does not establish those restrictions.
The audit records reference paths, current test outcomes and fidelity limits;
later naval and hero corrections below remain in force.

## Static DOS executable analysis toolchain (2026-10-07)

**Confirmed / boundary.** Retail Warcraft II was not executed. The user
explicitly prohibits it because no CD key is available. Static analysis uses
radare2 6.2.2 (`ad27058877024389292fddf12e1db6e13824ba34`) and r2ghidra
6.2.2 (`1b5cba403c4c8751db8434f6790d5e0f132038f4`). The matching versions
were built for macOS arm64 under `/private/tmp/war2-analysis-tools`, installed
only to its `prefix` directory. r2ghidra embeds the native Ghidra decompiler;
Java and a full Ghidra installation are unnecessary. Its packaged dependency
is ghidra-native `483ae94bcbc661a77667e52f1eff75928cb6aa2e`, with the
r2ghidra distribution patches, and zlib 1.3.1
`51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf`. x86 Sleigh specifications and
the plugin are installed in that prefix. Configure alone does not fetch its
dependencies: run `make -C subprojects` before `make`.

**Confirmed executable chain.** Original `data/WAR2/WAR2.EXE` is 878,119
bytes, SHA-256
`a2b4b2118ec6355371b58134be8c7331d1facc5989e7188a1d1bb68fd1f26671`.
The first MZ belongs to the bound DOS loader. Its page count 123 and final
page length 116 locate the first BW header at
`(123 - 1) * 512 + 116 = 0xf474`. The Open Watcom DOS/16M structure
defines the 32-bit `next_header_pos` at BW `+0x1c`. Native links are:

| Original file offset | Header / next link |
|---|---|
| `0x000000` | bound loader MZ; extent `0xf474` |
| `0x00f474` | BW; next header `0x1e0c4` |
| `0x01e0c4` | BW; next header `0x352a4` |
| `0x0352a4` | game MZ; `e_lfanew = 0x2a50` |
| `0x037cf4` | game LE header |

The first MZ's bytes at `+0x3c` are not the game's LE pointer. Directly
using them misses the game image. Initial P3/compression speculation from
incidental signature matches is **disproven as the required extraction
path**: following the actual header links exposes the LE image without
decompression, header edits or execution. No general claim about every
bound-loader component's encoding is made.

An unchanged copy starting at `0x352a4` has 660,355 bytes and SHA-256
`8ee7971db360e2d3b5bc8089a80e75acb979473f06360bce0a5982a472f7d4f0`.
radare2 identifies it as little-endian LE, x86/80386, 32 bits, two objects,
124 pages of 4096 bytes. The LE OS field says OS/2; this is header metadata,
not evidence that the bound DOS game must run under OS/2. Object one starts
at virtual `0x10000`, object two at `0x80000`; entry EIP `0x501f8` in
object one therefore maps to virtual `0x601f8`. Stack object two has ESP
`0x2b300`. Data pages start at inner-file `0x25400`. For file-backed pages:

- Code original-file offset = virtual address + `0x4a6a4`.
- Data original-file offset = virtual address + `0x476a4`.
- Data from virtual `0x8f000` through `0xab300` is zero-filled and has no
  corresponding original-file bytes.

The LE header has a `0x226a6`-byte fixup section. Although `iI` summarizes
`relocs false`, applying fixups in the analysis cache produces relocated
data/code pointers and `RELOC 32` annotations. That summary is therefore
**disproven as evidence that this binary has no relocation information**.
Addresses below refer to the relocated virtual image, not file offsets.

**Confirmed first UI traces.** A broad static pass identifies 2,033 functions.
The assembly and successful focused r2ghidra output establish:

| Virtual routine / instruction | Native behavior |
|---|---|
| `0x4ccc4`, resource instruction `0x4ccdd` | Main Menu loads 3041, confirming REZDAT 41 |
| `0x4d1f0`, instruction `0x4d1f7` | New Campaign loads 3043, confirming REZDAT 43 |
| `0x4928d` | Game Menu resource immediate 3044 |
| `0x1755c`, instruction `0x175b4` | Scenario picker loads 3089, confirming REZDAT 89 |
| `0x58bec` | loads a resource via `0x5f7d0` / `0x5f788`, resolves root string resource `+0x3c`, then calls `0x58ad4` |
| `0x58ad4` | relocates sibling links `+0x00`, root child link `+0x40`, resolves string slot `+0x14`, installs handlers `+0x24` / `+0x28`, stores child's root pointer `+0x2c` |
| `0x59060` | runs the dialog event loop and returns the result from virtual global `0xa7e34` |

`0x58ad4` reads the **16-bit** kind at `+0x1c` (the catalog's upper
halfword is zero). Handler tables are at `0x595c0` and `0x5dd70`, indexed
by native kind. Positive picture IDs at `+0x10` go through `0x5b810`;
negative values refer to another record relative to the resource root and
set flag `0x20`. It sets root flag `0x04` and initialized-record flags
`0x41`. This confirms linked layout/string fields independently of the
archive-only inference. It does not yet prove all drawing/input flag meanings.

**Confirmed geometry mutation / unresolved effect.** At `0x58b03`,
`0x58b16`, `0x58b29`, `0x58b3c`, loading kinds 3, 4, 6, 7 respectively
sets bottom = top + global word `0xa7e42`, bottom = top + `0xa7e3a`,
bottom = top + `0xa7e40`, or right = left + `0xa7e4a`. The globals'
initialization and their relationship to explicit width/height remain
untraced. Do not use the serialized 38×38 scrollbar placeholder as final
retail geometry or introduce guessed constants for these values.

**Single Player path / confirmed additional archive.** Main Menu result 1 calls
`0x4cb8c`, then `0x4ce2c`. At `0x4ce31` the latter loads resource
**6007**, not a discovered REZDAT 33–90 record. Results 1/2/3 lead to
`0x4d1f0` (native race choice), `0x4a194`, and `0x123dc` / `0x16068`.
The resource lookup at `0x5fb24` selects an archive by resource number,
then indexes its offset table after subtracting that bank's native base.
Wargus's archive declarations identify bank 6000 as MUDDAT.CUD, bank 2000
as SNDDAT.WAR. Local headers confirm those types. MUDDAT entry 7 is the
actual SinglePlayer dialog, not a movie. This supersedes treating absence
from REZDAT as absence of the retail screen.

MUDDAT SHA-256 is
`e009678457408b593c5705e505b50dc2be518a7097999f2a8da98dcb6811f473`;
SNDDAT SHA-256 is
`a1015e38f45ac58578f2979164c603912c7ef501750e46e0c0389e4aa3dbddba`.
MUDDAT has 19 entries; SNDDAT has 49. Entry 7 at MUDDAT file offset
`0x11b9a8` is a raw 360-byte dialog (five 72-byte records), root
(0,0), 640×480, string resource **2047**, child IDs 1/2/3/-3, each
kind 2 and flag `0x0218`. Buttons are 224×28 at x208,
y240/276/312/348. SNDDAT entry 47's root string is `SinglePlayer`;
its four CP866 captions decode to «Новая кампания», «Прочитать игру»,
«Миссия пользователя», «Предыдущее меню». open-rts now loads these
records and captions directly, preserving native IDs. The engine's existing
navigation actions and keyboard bindings remain engine behavior; every
retail callback and key-binding rule has not been ported.

Entry 13 at MUDDAT file offset `0x11bb14` is a raw 4392-byte dialog,
61 records, root (0,0), 640×480, string resource **2048** (root name
`dialog`). Its localized title is «Установки сетевой игры». At
`0x15dd3` the executable loads resource 6013. The native control groups are:

| Controls | Native rectangle / flags |
|---|---|
| Text fields IDs 12–19 | x200, y48 + 24×row, 388×18; `0x0018` |
| Player label ID20 / dropdowns IDs21–27 | x36, first label y48 then dropdowns y68 + 24×row, 156×18; `0x8008` / `0x8018` |
| Checkboxes IDs36–42 | x10, y72 + 24×row, 18×20; `0x0018` |
| Scenario / Start / Cancel buttons IDs3/2/1 | x400, y368/404/440, 224×28; `0x0218` |
| Dropdown IDs10/7/9 | x44, y274/324/374, 124×24; `0x0018` |
| Dropdown IDs4/8/5 | x224, same y positions, 144×24; `0x0018` |
| Dropdown ID6 | (404,274), 180×24; `0x0018` |
| Scenario description ID11 | (8,424), 380×52; `0x8008` |
| Title / Ready captions, ID-1 | (160,8), 320×20 / (4,26), 480×14; `0x8808` / `0x8008` |
| Race / Fog / Cheats captions, ID-1 | x40, y256/306/356, 128×18; `0x8008` |
| Resources / Terrain / Placement captions, ID-1 | x220, same y positions, 160×18; `0x8008` |
| Units / Scenario captions, ID-1 | (400,256), 160×18 / (16,402), 106×18; `0x8008` |
| Runtime text IDs28–35 / 43–50 | x616 / x596, y48 + 24×row, 18×18; `0x0008` |

This adds two confirmed dialogs and 64 children to the earlier REZDAT
catalog: **60 dialogs, 700 child controls**. The adapter accepts resource
IDs in banks 3000/6000 and captions in banks 4000/2000. Strings decode on
first use so movie/music entries are not needlessly decoded as text. Both
MUDDAT dialogs pass native record/string tests; resource 6013's runtime
player and option bindings remain unported. Temporary env-gated C logging
printed all IDs, kinds, flags, rectangles and captions, then was removed.

**Calling convention / decompiler limitation.** At `0x175b4` / `0x175bf`
the scenario resource enters in EAX, the dialog argument in EDX and callback
address `0x17530` in EBX. `0x58bec` preserves EBX/EDX for the following
event-loop call. Register passing and preserved-register returns are
confirmed at these sites; a Watcom register convention is **inferred**, not
a proven compiler version. The stock decompiler labels routines
`__fastcall`, loses several call arguments, reports artificial 64-bit
`CONCAT44` returns and sometimes indexes halfword fields through int
pointers. These are analysis artifacts. Reconcile every proposed port
with exact instructions; the C-like dump is a discovery aid, not compilable
or authoritative source. Font/color selection and button baseline formulas
still require tracing the native draw-handler table.

**Reproduction / verification.** The original hash remained unchanged. Only
analysis copies and in-memory fixup caches were modified. Dumps remain in
ignored `reverse/war2-exe-r2ghidra/`, never committed:

```sh
mkdir -p reverse/war2-exe-r2ghidra
dd if=data/WAR2/WAR2.EXE of=reverse/war2-exe-r2ghidra/war2-inner.mz bs=217764 skip=1
rabin2 -I -S -e reverse/war2-exe-r2ghidra/war2-inner.mz
r2 -q -e scr.color=0 -e bin.cache=true -e bin.relocs.apply=true -A \
  -c 'afl' -c 'pdf @ 0x58ad4' -c q reverse/war2-exe-r2ghidra/war2-inner.mz
r2 -q -e scr.color=0 -e bin.cache=true -e bin.relocs.apply=true \
  -e r2ghidra.sleighhome=/private/tmp/war2-analysis-tools/prefix/lib/radare2/6.2.2/r2ghidra_sleigh \
  -A -c 'pdg @ 0x58ad4' -c q reverse/war2-exe-r2ghidra/war2-inner.mz
```

Use the disposable prefix's `bin` on PATH for these commands. Focused
decompilation of the loader, record initializer and Single Player dispatcher
completed successfully; no retail launch or runtime trace was involved.
The complete function dump also completed, with two decompiler failures
reporting unresolved instructions at `r0x80010101` and `r0x00000716`.
These are unresolved analysis boundaries, not valid game routine addresses;
the three focused UI routines decompiled without those errors. `make`, all
25 headless Warcraft II tests (with localhost UDP enabled), and the game
`--check` passed. The native Single Player BMP was rendered by the engine
and visually inspected after conversion to a temporary PNG; no runtime PNG
asset or loader was introduced. The restricted first menu test failed at
its localhost-hosting assertion, then passed with localhost networking
enabled; this was a test environment restriction rather than a menu defect.

## Native dialog resources and button text bounds (2026-10-07)

**Correction of the absence hypothesis.** The assertion that Warcraft II has
only UI pictures in WAR archives and all layout in the executable is
disproven for the installed DOS data. REZDAT entries 33–90 contain 58 linked
dialog resources, comprising 636 child controls. Wargus's extractor catalog
does not extract these entries, and its Lua menus construct their own
layouts. Absence from that extractor is not absence from the game data.
This finding supersedes earlier statements here that native scene records
had not been identified. It does not establish the Battle.net MPQ format.

**Provenance / investigation boundary.** The same WAR2.EXE and MAINDAT
fingerprints recorded below apply. REZDAT SHA-256 is
`d0fe7edd4f89f60c64bca786a944387578635d8483bc2ff165d06306bb432246`;
STRDAT SHA-256 is
`5ba75d38613852be7137c5ec4035578977eb75ce5adc37d219875ba308ce2c26`.
Only archive bytes and reference sources were examined in this correction;
the retail executable was neither launched nor disassembled. The user's
instruction prohibits further retail execution. C probes printed every
resource's size, record words, child kinds and dialog strings. The retained
`tests/warcraft-2/test_ui_scenes.c` reproduces the catalog and decoder checks.

**Confirmed serialized structure.** Every identified dialog is a multiple
of 72 (`0x48`) bytes. Record zero is kind zero; its child link is 72. Each
child's sibling link visits the next record, and the last is zero. Rectangles,
kind numbers, signed IDs, picture IDs and string references are stored in
these records, independently of executable callbacks.

| Record offset | Native value / observed role |
|---|---|
| `+0x00` | u32 next sibling offset, relative to resource start |
| `+0x04`, `+0x06` | u16 left/top; child coordinates are relative to window |
| `+0x08`, `+0x0a` | u16 right/bottom; do not reconstruct extents from these |
| `+0x0c`, `+0x0e` | u16 explicit width/height |
| `+0x10` | u32 picture resource; scenario window has 3012, matching REZDAT 12 |
| `+0x14` | u32 one-based string slot; root slot 1 is the internal dialog name |
| `+0x18`, `+0x1a` | u16 flags and signed 16-bit control ID |
| `+0x1c` | u32 native kind |
| `+0x30` | duplicate window extent in the root |
| `+0x3c` | root string resource; 4004 selects STRDAT 4, for example |
| `+0x40` | root first-child offset |

The remaining fields' complete runtime meanings are unknown. Most serialized
callback/state fields are zero. Some root right/bottom values are local
extents despite nonzero origins; using the explicit size avoids the wrong
width. Visibility bit `0x0008` and enable bit `0x0010` are working
interpretations consistent across the catalog, not executable-proven flags.
The adapter copies those bits; tests check that copy against raw records.

Kind interpretation, inferred from strings and geometry across dialogs:
1 default button, 2 button, 3 radio, 4 checkbox, 6 horizontal slider,
7 scrollbar companion, 8 text field, 9 left text, 10 centered text,
11 right text, 12 list, 13 dropdown. Type 5 does not occur in this data.
Radio grouping, slider ranges/current values, list rows, dropdown choices,
default activation, font/colour flags, palette switching and picture-resource
dispatch still require runtime configuration or static executable tracing.
Do not promote the likely font flags `0x0400` / `0x0800` to verified rules.

**Concrete native layouts.** Main Menu is REZDAT 41, WAR file offset
`0x003c2bb0`, decoded size 432. It references STRDAT 4 and contains five
224×28 buttons at x208, y240/276/312/348/384, with IDs 1/2/3/4/-3 and
string slots 2–6. NewCampaign is entry 43, file offset `0x003c2f18`, size
288: three buttons of that size at x208, y240/276/312, IDs 1/2/-3, STRDAT
6 slots 2–4. No four-button New Campaign/Load/Custom/Previous dialog was
identified among these 58 resources. Its absence here does not prove that
the executable never composes or changes a screen.

Game Menu entry 44 places its 256×288 window at (272,96), not (0,96).
Its controls retain local positions, e.g. Save (16,40), Options (16,74),
Help (16,108), Objectives (16,142), End (16,176), Return (16,248).
These correct both the previous horizontal placement and guessed row gaps.

Scenario entry 89 is at WAR file offset `0x003cd890`, decoded size 1080.
Its window is (144,64), 352×352, picture resource 3012, STRDAT resource
4062. Local controls include OK (-2) at (44,318), Cancel (-3) at
(188,318), both 106×28; list (1) at (22,122), 300×112; dropdowns
type (2) at (138,38), players (4) at (138,66), size (3) at (138,94),
all 204×24. The text in STRDAT 62 slots 6–8 identifies Type, Players,
Map. The middle control is therefore bound to player-count choices in
open-rts, rather than the earlier BNE-derived directory selector. The exact
retail filtering callback remains untraced. Custom directories and a parent
entry are engine filesystem behavior through the list.

The hidden kind-7 record has ID `0x8001`, flags zero, and a 38×38
placeholder rectangle. Our adapter builds its scrollbar from the list's
explicit rectangle and native GFU arrow dimensions. This is an inferred
composite, not confirmation of the retail construction formula. The BNE
JPEG places/orders controls differently and does not override DOS resource
geometry. In particular, the previous y50 panel shift, widened directory
dropdown, reordered OK/Cancel and combined detail label were authored
approximations; they are removed for the DOS picker.

**Complete discovered catalog.** Counts include the root. STR column is
the zero-based STRDAT entry; a dash means no serialized string resource.

| REZDAT | STR | Dialog | Origin; size | Records |
|---|---|---|---|---|
|33|0|TEXTBOX|176,464; 448×16|8|
|34|–|Top text|176,0; 448×16|4|
|35|43|INFOBOX|176,0; 448×16|6|
|36|–|Right text|624,0; 16×480|2|
|37|–|Unit info|0,160; 176×176|28|
|38|–|Command buttons|0,336; 176×144|10|
|39|2|STAT_F10_DLG|0,0; 176×24|5|
|40|3|Title|0,0; 640×480|2|
|41|4|MainMenu|0,0; 640×480|6|
|42|5|MultiPlayer|0,0; 640×480|6|
|43|6|NewCampaign|0,0; 640×480|4|
|44|7|GameMenu|272,96; 256×288|9|
|45|8|HelpMenu|272,96; 256×288|5|
|46|9|GameMenu|272,96; 256×288|9|
|47|10|Options|272,96; 256×288|6|
|48|11|SND_DLG|272,96; 256×288|20|
|49|12|Screen|272,96; 256×288|13|
|50|13|Speed|272,96; 256×288|16|
|51–56|14–19|Quit / Restart|272,96; 256×288|6 each|
|57|20|Win_Mission|256,176; 288×128|5|
|58|21|Lose_Mission|256,176; 288×128|4|
|59–62|22–25|Mission_Stats|0,0; 640×480|31/47/63/78|
|63|26|Savegame|208,112; 384×256|8|
|64|27|Loadgame|208,112; 384×256|6|
|65|28|Loadgame|0,0; 640×480|6|
|66|29|Ally_Filters|272,132; 256×224|19|
|67|30|Message_Filters|272,132; 256×224|20|
|68|31|Ok_Cancel_Dialog|256,176; 288×128|4|
|69|32|BigOK|192,88; 288×256|3|
|70|33|Ok_Cancel_Dialog|256,176; 288×128|3|
|71|34|Cancel_Dialog|256,176; 288×128|3|
|72|35|DirectLink|0,0; 640×480|13|
|73|36|Modem|0,0; 640×480|16|
|74|37|ModemConfig|0,0; 640×480|14|
|75|38|Viewgame|0,0; 640×480|10|
|76|39|dialog|0,0; 640×480|3|
|77|41|Tips_Dialog|256,112; 288×256|6|
|78|48|Connect|176,176; 288×128|6|
|79|49|CMsg|144,64; 352×352|5|
|80|44|Custom setup|0,0; 640×480|51|
|81|52|Objectives|272,96; 256×288|5|
|82–83|54–55|Human / Orc_Dispatch|0,0; 640×480|6 each|
|84|56|Credits|0,0; 640×480|3|
|85|46|dialog|192,96; 256×288|12|
|86|47|HelpScreen|224,64; 352×352|18|
|87|51|Game_Name_Dialog|256,176; 288×128|5|
|88|–|Two centered texts|0,0; 640×480|3|
|89|62|Scenario picker|144,64; 352×352|15|
|90|–|Text|0,0; 640×480|2|

Dispatch 82/83 also stores Continue at (456,448), 106×28; prose area
(72,80), 320×200; objectives (372,330), 252×108; level title
(12,28), 480×20; Objectives caption (372,306), 252×18. The serialized
background resource is zero; its runtime assignment/narration is unknown.

**Button centering.** FONT 281 has a 17-pixel canvas. `M`'s descriptor is
14×14 at (0,0), but its RLE emits only 12 occupied rows; the last two
descriptor rows are skipped. `p` has descriptor height 13 at y4 and emits
12 rows. The previous loader gave every glyph the full 17-pixel bounds,
which placed button text above its visual center. The intermediate
hypothesis “descriptor height equals occupied height” was also disproven.
Temporary `OPEN_RTS_DEBUG_W2_ALIGN` logging printed descriptor and RLE span
values; it was removed after verification.

The decoder now records vertical bounds while consuming native RLE commands,
without scanning pixels or introducing an offset. Shared `V_TextBounds`
unions those bounds across the actual caption, including native displacement
and newlines. Shared menu vertical/bottom alignment uses that result;
top-aligned text keeps its native origin, and authored pressed shifts follow
alignment. This is the user's requested centering behavior; the retail
text-placement formula is not executable-proven. A native `M` in a 28-high
button occupies rows 8–19, leaving eight rows above and below.

Decoded font pixels, cell rectangles, advances and palettes are unchanged.
An FNV byte comparison against the pre-change loader gave matching hashes
`7e61c028e244c6ad` (281) and `e6492cfdf472397b` (282), each with 209
cells. Hash input: glyph indices, advances, source palette, each cell
rectangle and its indexed pixel storage; seed 1469598103934665603, multiplier
1099511628211. Bounds metadata is intentionally excluded because that is
the corrected value. A distinct-background pixel test disproved the concern
that black shadows were merely hidden by a black test background.

**Implementation and remaining fidelity.** `w_scene.c` validates record
spans/links before decoding directly into the final engine item table. It
retains native IDs, geometry and label slots; no retained parallel scene
graph or new per-game input/drawing loop is introduced. Main, race choice,
in-game menu and picker consume these records. `MI_SLIDER` adds the missing
shared control with bounded drag/key input and authored track/thumb art.
All present native kinds have an engine representation. Loading all records
is not a pixel-identity certificate for all scenes, and Wargus rendering its
own Lua menus cannot supply one.

**Correction.** The sentence that left the other front-end screens authored
is superseded by “Retail dialog screens” below. Font and colour flags, the
default-button rim, and the checkbox, radio, slider and field drawers are
traced there. Single Player, setup, options, save/load, briefings, credits
and the connection list now open their own REZDAT or MUDDAT records.

Reproduce with `make`, `env SDL_VIDEODRIVER=dummy make test-warcraft-2`
(local UDP permitted for network-menu tests), and `env SDL_VIDEODRIVER=dummy
W2_MENU_SHOTS=/private/tmp build/bin/tests/warcraft-2/test_menu`. The native
catalog test checks all 58 imports plus malformed lengths, links and
capacity; shared tests exercise slider endpoints, dragging, keyboard input,
disabled input, authored drawing and text alignment.

Verification at this checkpoint: `make` and all 25 Warcraft II regression
executables pass without new warnings, as do shared menu-item tests for
Dark Reign, Dark Colony, 7th Legion and KKnD. Open-rts `--check` passes.
The imported picker was rendered at 640×480 and 1280×960 and inspected,
including custom/built-in filters and directory navigation. These are
engine/data-contract checks, not comparison against an executed retail game.

## Forest borders after harvesting (2026-10-07)

**Confirmed engine defect:** the user screenshot `Screenshot 2026-10-07 at
09.41.45.jpg` shows a square stump tile inside unchanged winter tree art.
This is an open-rts screenshot, not evidence from a retail executable.
`p_harvest.c::exhaust` replaced only the harvested cell with megatile 126.
A temporary diagnostic on a solid forest fixture printed unchanged `0070`
in all eight neighboring cells after the center became runtime slot `09e0`.

**Confirmed reference behavior:** Wargus defines forest solid PUD slots
`0x70..0x7f`, mixed slots `0x700..0x7df`, and special graphic tiles 121
(top of a narrow tree), 122 (middle), 123 (bottom), 126 (removed tree).
Its Stratagus engine's `CMap::ClearWoodTile` clears the harvested field and
calls `FixNeighbors`. That routine visits E, W, S, N, NW, SW, NE, SE in
order, so diagonal corrections see the updated cardinal borders.
`FixTile` selects art with `CTileset::getTileBySurrounding`; a field with no
valid tree shape loses forest/blocking flags and its resource value.

The corner mask uses SW=1, SE=2, NE=4, NW=8. Forest/ground group masks in
ascending PUD group order are `{8,4,12,1,9,5,13,2,10,6,14,3,11,7}`; solid
forest has mask 15. The current tile's NW corner requires the north tile's
SW and west tile's NE; the other corners use the corresponding touching
pairs. Off-map neighbors supply mask 15. Narrow top/middle/bottom trees
have masks `3|32`, `15|32|16`, `12|16`. A bottom tree below or top tree above
can connect to adjoining side corners. With no corner intersections, tree
art above/below selects a narrow bottom/top/middle, or neither clears the
fragment. These are reference-derived rules, not pixel-shape guesses.

**Native data:** the existing MAINDAT fingerprint below applies; no
WAR2.EXE instructions were examined. All four supported era decoders expose
the mixed forest groups and special megatiles above. The native 42-byte
mapping records continue to choose each era's art; the new runtime slots
`0x9e1..0x9e3` expose megatiles 121..123 which have no ordinary PUD slots.
`0x9e0` remains the removed-tree slot. No generated tile pictures or inferred
pixel masks are used.

**Warcraft 2000 comparison:** `Nature.cpp::TakeResource` calls
`CreateSurface` on the four surfaces sharing a depleted resource corner.
`CreateSurface` forms a four-bit mask from `ramap`, looks up
`RDS[rk].Tiles[mask][variant]`, unlocks empty ground and calls `ClearRender`
when its tile changes. This corroborates rebuilding neighboring surfaces,
but its corner-resource grid and random tile variants are not Warcraft II's
tile-resource model and were not adopted.

**Implementation and checks:** `w2_remove_tree` updates the eight neighbors
using their current forest corners. Cleared fragments also deactivate and
zero their lumber deposits and clear terrain blocking (preserving separate
solid blockers). Valid edge tiles retain their remaining lumber. The
harvesting tests now use an actual two-column grove: a bottom cut also
removes its unsupported top; a neighboring column remains harvestable.
The existing navigation snapshot detects the changed blocked grid.

`test_forest` fails before the fix and checks the exact eight replacement
slots, unchanged distant tiles, narrow columns, repeated cuts, resource
deactivation, all four map corners, and native tile lookup in every era.
Reproduce a winter old/new BMP (single-cell replacement on the left,
corrected neighbors on the right) with:

```
make build/bin/tests/warcraft-2/test_forest
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_forest /private/tmp/w2-forest.bmp
```

Verification: `make`, the forest and harvest tests, headless Warcraft II
`--check`, and ALAMO screenshot passed. The native winter comparison was
visually inspected: the square cut becomes a continuous forest boundary.
23/25 Warcraft II test binaries passed; the same pre-existing `test_menu`
and `test_net_menu` failures recorded above remain.

**Disproven:** changing only the harvested tile, or basing the replacement
solely on neighboring forest occupancy, suffices; corner shape matters.
**Unknown:** the exact retail WAR2.EXE update order, variant selection and
fragment-resource accounting. The implementation follows the named reference
engine, without claiming an executable trace or retail pixel equivalence.

## Vehicle movement frames (2026-10-07)

The MAINDAT and WAR2.EXE fingerprints recorded below still apply. This
investigation decoded native GRPs and compared the pinned Wargus and Warcraft
2000 sources; WAR2.EXE was not disassembled or run.

**Confirmed reference behavior:** Wargus `scripts/human/anim.lua` and
`scripts/orc/anim.lua` select these `Move` pictures. Divide Wargus frame
operands by five to obtain our logical frame (five facings per row):

| Units | Wargus Move operands | Logical movement frames |
|---|---|---|
| Ballista, catapult | 0, 5 | 0, 1 |
| Both tankers, transports, destroyers, battleship, juggernaught | 0 | 0 |
| Gnomish submarine, giant turtle | 0 | 0 |
| Flying machine (`animations-balloon`) | 5, 0 | 0, 1, repeating |
| Zeppelin, Eye of Kilrogg (`animations-eye-of-vision`) | 0 | 0 |

Siege movement uses the same poses in both EnhancedEffects branches; the
enhanced branch adds a turn wait. Surface ships use operands 5 and 10 for
**death**, while submarines/turtles use those operands for **attack**.
Ballista/catapult attack uses operands 10 and 15. None belongs in movement.

**Confirmed defect:** `w2_limit_walk` assumed frame 1 followed by
`min(phases - 1, 4)` pictures was a walk cycle. Temporary diagnostics on the
native ALAMO asset load printed `ballista: phases=4 frame=1 count=3`.
Thus a rolling siege unit showed rows 1, 2, 3 (including firing art) and a
three-row ship showed rows 1, 2 (sinking/attack art) instead of row 0.
Before loading art, every mobile type incorrectly had four frames starting
at 1. **Disproven:** GRP row count determines movement sequence semantics.
Native examples are MAINDAT entries 49/50 (ballista/catapult), 59 (human
tanker), and 41 (battleship). The five-facing decode itself was unchanged.

**Implementation:** `w2_build_states` authors the vehicle movement ranges
above both at initialization and after GRP loading. Single-pose vehicles
retain a looping movement state with `A_Chase`, separate from standing.
Native frame counts bound ranges but no longer define vehicle animation.
Infantry retains its existing rows 1–4. The flying machine uses a cyclic
0/1 sequence; Wargus starts at 1 and has uneven waits within its move script.

**Warcraft 2000 comparison:** `Nation.cpp::OneObject::LoadAnimation` selects
`MoreAnimation` by `WhatFor` and `Kind`; land movement in `Nation.cpp` and
water movement in `Water.cpp` call `LoadAnimation(1, AnmGoKind, 0)`.
`LoadCurAnm` then selects one of five directions and mirrors the other
three. This confirms purpose-specific movement selection in that reference,
but its different asset format does not establish Warcraft II frame numbers.

**Remaining limits:** exact retail movement timing and speed conversion are
unknown. This correction preserves the existing four-tic presentation cadence
and movement speed; it does not reproduce Wargus's move/wait script timing,
enhanced turning pauses, or bobbing. The existing combat builder also groups
three-row surface ships with submarines and four-row scouts with siege;
those attack/death classifications remain a separate known limitation.

**Reproduce:** `env SDL_VIDEODRIVER=dummy make test-warcraft-2` includes
`test_movement`: 17 types, three complete state cycles and return to stand,
before and after native GRP loading, plus eight-direction availability for
every selected movement row. The new test failed on the old frame selection.
Verification: `make`, the movement regression, headless `--check`, and an
ALAMO world screenshot passed. Of 24 Warcraft II test binaries, 22 passed;
`test_menu` (`find(S(38, 5))`) and `test_net_menu` (English LAN labels)
failed identically when relinked with the original pre-fix state builder.

## Button decorations and footprint selection correction (2026-10-04)

The MAINDAT and WAR2.EXE fingerprints below still apply. WAR2.EXE was not
disassembled in this correction. REZDAT.WAR SHA-256:
`d0fe7edd4f89f60c64bca786a944387578635d8483bc2ff165d06306bb432246`.
The three supplied 640×480 JPEGs are recorded in `REFERENCES.md`; their
distribution/version is unknown and JPEG compression prevents exact palette
identification from their pixels.

**Confirmed native records:** MAINDAT GFUs 354/355 contain four full
176×176 frames at origin (0,0). Frame 0 starts at decoded entry offset 38
and is plain stone. Frames 1/2 alias offset 31014 and carry the surrounding
info-panel rim. Frame 3 at offset 61990 also contains the progress-bar
surround. The previous first-frame-only plate decoder discarded these
authored decorations. Decode all frames with the existing GFU decoder;
choose 0 for empty/group selection, 1 for single selection, and 3 for
training. The separate max-box composition is unnecessary for these full
native frames and has been removed.

REZDAT human/orc GFUs 0/1 contain the blue/red 128×20 thin button in frames
4/5 (normal/pressed), at decoded offsets 6342/8902. Palette 14 supplies
their colors. The supplied screenshots place the Menu control at (24,2);
the MAINDAT 293/294 stone backing is a separate 176×24 image. Previously
we drew only that backing and the text. Draw the REZDAT button on it, with
the existing indexed palette remapping and shared menu state dispatch.

**Confirmed screenshot geometry:** command icons occupy 46×38 rectangles
at the existing (9/65/121,340/387/434) positions. A bright one-pixel rim
lies one pixel outside the icon: the first command's upper-left rim is
(8,339). The surrounding dark edge adds another pixel, yielding a 50×42
decoration extent at (7,338). Group/single portraits and the training
icon use the same surround. The screenshots show a green active-command
rim. open-rts draws these rims in shared `hud/m_menu.c` from table fields,
including focus, press, and a command waiting for a world target. It uses
native-palette black/white/green; exact pre-compression RGB values and
retail hover/press dispatch remain unknown. All icon pixels remain native
GRP pixels, and native Menu pressed artwork is used directly.

**Disproven sprite placement:** the former GRP pivot `(width/2,height)`
shifted each sprite above the simulation footprint by half its native
canvas height. A 72×72 worker's selection then appeared below its body.
Stratagus `src/unit/unittype.cpp::DrawUnitType` centers its sprite canvas
on the occupied tiles: subtract `(sprite_size - tile_size)/2` from the
tile origin. With our object already stored at the footprint center,
the equivalent pivot is `(width/2,height/2)`. This is a reference-derived
placement correction, checked against the supplied centered building
selection; it is not a WAR2.EXE instruction trace. Native canvas and
frame pixel data, bearings, and team remaps are unchanged. Carrier GRPs
use the same loader and pivot rule.

**Explicit user presentation contract:** draw selection before all world
sprites, using `mobjinfo[type].w2.footprint * app.cell`, centered on the
object's planar position. Do not use the GRP canvas, opaque bounds, or
the reference `BoxSize`. Thus a Ballista still selects 1×1 tiles despite
its 63×63 reference box; ships select 2×2, barracks 3×3, and halls 4×4.
This overrides any reference selection-size differences. The shared
renderer runs the existing overlay callback family in a ground pass before
world sprites; Warcraft II supplies the native footprint rule there.
Sprite rectangles and floating health bars are suppressed for this game,
matching the supplied HUD-only health presentation. Hidden/invisible
objects do not draw marks. The global thinker/object ownership is unchanged;
DOOM `r_things.c` was consulted for its sorted sprite drawing separation.

Reproduction (headless):

```sh
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_hud /private/tmp/w2-human.bmp /private/tmp/w2-orc.bmp
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_selection
```

HUD tests cover both races, native menu states, all four info frames,
single/group portraits, and training decorations. The selection regression
independently checks 1×1/2×2/3×3/4×4 extents, camera/cell scaling, hidden
objects, and sprite occlusion through both world draw entry points. The
PUD test checks the native Footman's 72×72 canvas pivot at (36,36).

This investigation uses the retail DOS data in `data/WAR2`. It does **not**
claim an instruction trace of WAR2.EXE or a complete pixel comparison against
a running retail game. The executable is DOS4GW/LE; no r2 installation or
retail runtime was available during this work. Function addresses, movement
conversion, exact gathering delays and the original minimap renderer remain
unknown. See `REFERENCES.md` for source URLs and pinned reference versions.

## Inputs and fingerprints

- `DATA/MAINDAT.WAR`: 10,403,193 bytes, SHA-256
  `791bae4480d564f017122a82c9481dabd952424151f2b5d20245793e654ad3bb`.
- `WAR2.EXE`: 878,119 bytes, SHA-256
  `a2b4b2118ec6355371b58134be8c7331d1facc5989e7188a1d1bb68fd1f26671`.
- `reference/wargus`, commit
  `cde1a0718a0058cc651ecd56ff8149fc39f624e9`: format and behavior reference,
  not copied source. `reference/DOOM/p_tick.c` supplies the shared thinker
  ownership and deferred-removal model already used by Dark Colony.
- `reference/warcraft2000`, commit
  `4d12ad3e62ba03c59b2dbec2a989f58d744018ee`: gathering and interface
  comparison only. Its formats, resource multipliers and HUD are not DOS
  Warcraft II rules.

## Resource records and worker behavior

**Confirmed native records.** PUD `UNIT` records are eight bytes: x/y at
0/2, type/player at 4/5, data at 6. Gold mine type 92 becomes actor 93.
`ALAMO.PUD` has 11 mines and 2,787 forest cells (`SQM & 0x0080`). The
loader now creates a level-owned deposit for each. Mine reserves use
`UNIT.data * 2500`, independently checked against `wargus/pud.cpp`.
`test_pud` matches every mine back to its PUD coordinate and reserve.
The format interpretation is supported by Wargus, not a WAR2.EXE trace.

**Confirmed published behavior.** Blizzard's Peasant/Peon guide specifies
51 chops per tree, with progress belonging to each worker. The first worker
to finish takes the wood; a competing worker loses its progress and starts
another tree. The guide's worker stats are HP 30, damage 1–5, armor 0, sight
4, speed 10 and range 1. The general resource guide specifies 100 gold per
trip and increased yield after hall upgrades. These are authored C values;
neither unit stats nor timing are loaded from Lua or retail balance tables.

**Reference-derived implementation.** One tree contributes 100 wood.
Workers finish an axe state chain 51 times, carry one load, enter the nearest
reachable owned hall or (wood only) lumber mill, then resume gathering.
Reserves decrease at pickup; the player's stock increases at delivery.
Gold and wood cargo remain typed when retargeting. Manual Return Goods,
Stop, Move, routes and context clicks use the shared tic-command pipeline.
No owner-15 mine is treated as an enemy attack target when the selected
worker can harvest it. Invalid moves preserve the current gathering state.

Mine/depot entry waits are 150 state tics, from Wargus worker `units.lua`.
The axe chain uses logical frames `{5,6,7,8,9,5,5}` and tics
`{3,3,3,5,3,7,1}`, from its worker animations. **Unknown:** these delays
have not been traced in the DOS executable; our engine runs at its shared
tic rate. Wargus animation numbers alone do not prove retail elapsed time.

Wargus `ImproveProduction` describes player income improvements: gold
10/20 from Keep/Stronghold or Castle/Fortress, wood 25 from a lumber mill,
oil 25 from a refinery. We use the greatest living owned improvement,
never sum duplicate buildings. It applies when unloading at any eligible
depot and disappears when the improving building is removed. **Inferred:**
bonus credit and rounding are derived from the reference model; the exact
retail pickup/depletion accounting is untraced. Oil extraction is not
implemented by this change. Missing or removed depots preserve cargo and
workers retry when an owned reachable depot becomes available.

**Confirmed GRP metadata / corrected hypothesis.** Entries 124/122 are
human gold/wood carriers; 125/123 are orc gold/wood carriers. All four
native entries decode to **65 records / 13 temporal frames**, with five
authored facings mirrored into eight directions. They are not 25-record
strips: wartool.h's trailing `25` describes its repair-frame combination,
not the native GRP header count. We retain every record and use the first
five temporal frames for stationary/carried walking poses. `test_pud`
checks all four counts and direction definitions.

Wargus tileset tables designate megatile 126 as `removed-tree` in summer,
winter, wasteland and swamp. Our tileset lookup adds one internal slot
pointing to that native megatile; felling a tree clears its forest collision
and uses the stump. **Unknown:** retail neighboring forest-edge updates
are not reproduced. Exhausted mines release their footprint and use normal
deferred mobj removal; native collapse/rubble animation is unimplemented.

## Warcraft 2000 comparison

**Confirmed reference behavior, not retail Warcraft II evidence.**
`Nature.cpp:203` (`TakeResource`) depletes cells and rebuilds neighboring
surfaces; `TakeResFromCell` at 229 visits a 2×2 group of native cells.
`FindNearestBase` at 446 filters by country and accepted resource and uses
Manhattan distance. `TakeResLink` at 492–611 switches between gathering and
return phases, uses work animation 2 and the resource's portion capacity,
retries a missing/dead base, and credits
`RAmount * RDS.Multi + RESADD[owner][rtype]` plus taxation before resetting
cargo. This supports typed loads, owned depots and recoverable delivery,
but its distances, capacities and numeric rules were not adopted.

**Rejected reference shortcuts.** `OneObject::TakeResource` at 466 changes
the resource type even with an existing load; its rejection is commented
out. We preserve the old load's type on retargeting instead. `Build.cpp:42`
withdraws resources before checking building placement; a failed placement
can therefore lose resources. Our training commands check both gold and
wood before either is withdrawn. Construction still needs the separate
tic-command correction listed below.

`Interface.cpp:1525` (`GSSetup800`) uses a 160-pixel column and 48×40 icons,
with the map starting at (160,0). `Nature.cpp:1017` (`ShowRMap`) displays
three text resource rows. These are disproven candidates for the native
DOS Warcraft II HUD, whose assets use 176 pixels and 46×38 icons.
`mapa.cpp:827` (`CreateMiniMap`) samples native 32×32 terrain at byte 33
(pixel 1,1), reducing 2×2 cells; its marker at 924 uses yellow brackets
and health. Only the native-pixel sampling idea applies here; our sampling
and green owned markers use the Wargus/Blizzard references below.

## Native HUD loading and layout

**Confirmed native assets.** MAINDAT entries 293/294 (menu), 295/296
(minimap frame), 297/298 (command panel), 287/288 (resource strip), 291/292
(status strip), 289/290 (right filler), 354/355 (info GFU) provide the human
and orc chrome. Existing 640×480 geometry uses a 176-pixel left column,
16-pixel top/bottom strips and a 16-pixel right filler. Viewport:
`{176,16,448,448}`. GFU 187 supplies native 14×14 resource icons; command
and portrait icons come from native GRP 356/357/358. No generated or PNG
art is bundled. The HUD test compares more than 10,000 untouched panel
pixels per race and every nontransparent gold/wood/oil icon pixel against
the decoded native entries. This proves asset use, not full retail layout.

FONT 282 is the game font; 283 is the smaller HP font. A native FONT pixel
stores an ink category `control & 7`; transparency comes from skipped
pixels, not ink category zero. We store categories as indices 1–8 so the
engine's transparent index zero remains separate. Native glyph x/y
bearings are preserved; advance is `xoff + width`. For `M`, width 10 and
xoff 1 give advance 11. **Disproven:** dropping the x bearing and treating
category zero as transparent loses native spacing and dark/shadow ink.

**Reference-derived color/layout.** Wargus `scripts/fonts.lua` maps white
ink categories to `{239,246,246,246,104,239,239,239}`, yellow to
`{246,200,199,197,192,239,104,239}` in the native palette. Game counters
and stats use white, Menu uses yellow. The old synthetic grayscale/gold
tint was not native. These mappings are tested against the retail palette;
the executable's ink dispatch is untraced.

`scripts/human/ui_pandora.lua` and `scripts/ui.lua` supply reference
coordinates for the resource icons (x 176/251/326), portrait (9,169),
centered name (114,171), 50×7 HP bar (8,211), small HP text (35,221),
three command columns (9/65/121) and rows (340/387/434), multiple selected
portraits, training icon (110,241) and progress bar (12,313,152,14).
Larger windows anchor/stretch the existing chrome via the shared menu
table, including a tested width anchor in `hud/m_menu.c`.
Stratagus `src/ui/contenttype.cpp:60` resolves `~|` as a prefix-width
anchor: the text starts at `Pos.x - font.Width(prefix)`. Stat labels end
at x 100 before their colon, production at 85, and `Level ` at 154.
**Disproven:** placing every stat label at x 60 loses that alignment.

Armor and minimum/maximum damage text now comes from the C unit catalog
rather than displaying armor zero and minimum damage one for every unit.
Blizzard's published stats override mismatches in the reference, notably
Footman 2–9/armor 2, Catapult/Ballista 25–80/armor 0, Destroyer 2–35,
Battleship 50–130 and Submarine 10–50. Remaining catalog values and hero
labels are reference-derived, not an executable table extraction.

**Reference-derived minimap.** Stratagus `src/map/minimap.cpp`,
`GetTileGraphicPixel`, samples native terrain at x `7 + phase * 8`,
y `6 + phase * 8`, with scale precision 100. The HUD borrows the driver's
tileset and applies these samples rather than selecting artificial colors
for terrain categories. Unexplored cells are black. `DrawUnitOn` supplies
native footprint scaling, a one-pixel inset, green owned markers and bright
player colors; mines are yellow. Tests compare terrain samples and every
pixel of a single worker footprint independently of the world rendering.
Blizzard's DOS manual also explicitly identifies owned minimap units and
buildings as green. It lists gold, lumber, oil and food in the resource
bar; the previous synthetic score zero was removed. Wargus `widgets.lua`
uses 46×38 command icons with a black border and the same artwork through
hover/click. The supplied retail screenshots now supersede that reference
for icon rims; see the correction below.

**Still unverified / incomplete 1:1 claim.** The original executable's
minimap sampling and viewport marker remain untraced. Food alignment,
hover/pressed command treatment, exact stat text pixels, health color
thresholds and world selection/cursor overlays have not been compared
pixel-for-pixel against this DOS retail build. Wargus layouts can contain
enhancements. The current HUD uses native artwork and reference placement,
but a complete 1:1 retail match must not be claimed from these tests.

## Code review against Dark Colony

| Finding | Result |
| --- | --- |
| Neutral mines had no runtime resource reserve; forests were only collision | Added level-owned deposits, ordinary worker thinker state chains, depletion and delivery tests. |
| Right-clicking a mine dispatched Attack because its owner is 15 | Context picking now recognizes accessible resource sources; native HUD test exercises an actual right mouse event and tic command. |
| Lumber was spent in a HUD callback, while gold was spent through production | Both costs are checked and withdrawn when the training tic command executes; insufficient gold or wood changes neither stock. |
| Warcraft hid its state/type tables behind static game-prefixed storage | Uses `states`, `mobjinfo`, `sprnames` and shared stable mobj ownership, as Dark Colony/Doom do. Carrier definitions are built from native GRPs by the loader. |
| Empty `VER`/`ERA` sections could read payload byte zero without a span | Both now require nonempty payloads. |
| Building placement still directly spawns/spends from the HUD | **Remaining P1:** move construction into deterministic tic commands before Warcraft multiplayer is supported. Dark Colony queues simulation work separately from HUD input. |
| Combat flags/actions and campaign AI remain absent | Fighters carry `MF_ATTACK` and attack/death state rows built from the retail GRP phase layout with the Wargus waits; damage is Stratagus' `CalculateDamageStats` roll with research applied; range is Warcraft's tile distance to the target footprint (shared `mobjtype_t.footprint`); destroyed buildings free their cells. Research (sword/axe, arrow/throwing axe, shield lines) and hall upgrades (keep/castle, stronghold/fortress) run through the shared production queue with the pinned Wargus costs, times and dependencies. `test_combat`, `test_research`, the shared retaliation suite and HUD button checks cover it. **Remaining P1:** no skirmish AI features; AI shared suites stay excluded. |
| Patrol, stand ground, repair, save/load/options are visible placeholders | **Remaining P2:** no retail behavior is claimed; Dark Colony has real native menu actions and mission state. |
| Exact retail delays, minimap and several HUD states lack original-runtime evidence | **Remaining P2:** native asset tests and a Wargus layout are insufficient to certify complete 1:1 fidelity. |

## Reproduction

```sh
make
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy make test-dark-colony test-layout test-network
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_hud \
    /private/tmp/w2-human-hud.bmp /private/tmp/w2-orc-hud.bmp
```

Harvest regressions cover both races, partial/depleted gold, 51-chop wood,
stumps, repeat gathering, cargo retargeting, orders, invalid moves, missing
or destroyed depots, tree competition, multiple miners, enclosed deposits,
player-wide bonuses and atomic
training costs. The Warcraft target also runs shared facing, speed,
image, menu-item, navigation, retaliation, video and waypoint tests. Tests
that require Warcraft skirmish AI or the engine fallback menu are excluded
explicitly.
LAN tests require permission to bind local sockets in restricted runners.

## Complete base unit catalog audit (2026-10-04)

The WAR2.EXE and MAINDAT fingerprints at the start of this report still
apply. This audit read reference definitions, not executable instructions;
WAR2.EXE behavior remains untraced. Wargus is pinned to
`cde1a0718a0058cc651ecd56ff8149fc39f624e9`; Warcraft 2000 to
`4d12ad3e62ba03c59b2dbec2a989f58d744018ee`.

**Confirmed in reference:** Wargus `pud.cpp::UnitScriptNames` enumerates
105 PUD slots, 100 defined and five empty (native 34, 36, 37, 48, 54).
Every defined entry resolves in `scripts/human/units.lua`,
`scripts/orc/units.lua` or `scripts/units.lua`. This covers both races'
regular and upgraded units, all named heroes, summons, naval and flying
units, buildings, tower variants, neutral resources, special structures,
start markers and walls. Extra Wargus corpse/dead-vision/super-unit types
are not PUD slots and were not added to the native roster.

`info.h` now names every slot. `info.c::mobjinfo[]` is the sole authored
balance catalog, replacing the separate small `w_units.c` table and its
partially populated runtime copy. Numeric and capability fields include:

- HP, armor, raw speed, basic/piercing and displayed damage range;
  sight, attack minimum/maximum and person/computer reaction ranges.
- Footprint/box dimensions; gold, lumber, oil and time costs; repair HP,
  cost, range and automatic range; food supply/demand; mana maximum,
  initial value and regeneration; points, priority, AI annoyance and level.
- Decay, transport capacity, movement domain, targets, storage and resource
  provision, income improvements and each resource's capacity/step/waits
  and gathering flags.
- Organic/undead/hero/volatile, cloak/detection, indestructible, coward,
  ground/side attacks, selection/fog, shore construction, builder-outside,
  elevated, attack, neutral, teleporter and harvestable flags; projectile
  and spell identifiers. The native GRP lookup remains with the definition.

HP and maximum damage remain in Doom's `spawnhealth` and `damage`; they
are not duplicated in `w2_stats_t`. Existing ActorType projections and
state/rotation views are derived from this catalog. Zero-HP resource
markers preserve authored zero although the current engine projects HP 1.
The engine's speed divisor and sight clamp remain presentation choices.
The HUD reads base levels, food and prices from the table; training reads
`Costs.time` as seconds rather than deriving a duration from gold cost.
**Superseded by the 2026-10-07 audit:** that seconds conversion was incorrect;
the pinned reference uses six cycles per cost unit, now implemented below.
Gathering reads capacity and entry waits; depot choice reads storage masks;
income reads living owned structures' catalog improvements.

**Corrections and explicit differences:**

- Wargus gives Ballista armor 5. Blizzard's Catapult/Ballista guide gives
  armor 0; the authored table preserves 0. Published damage minima already
  in the catalog remain the HUD values; they are not guessed from a random
  damage formula or claimed to have been traced in the executable.
- `scripts/spells.lua::DefineVariables` defaults Level to 1 and Mana to
  `{Max=255, Value=84, Increase=1}`. Paladin, Ranger and Berserker set Level
  2. Ogre Mage uses a variable table with `Value=2`, rather than a scalar;
  treating that table as a number would incorrectly import 0. All are now
  parsed and authored correctly.
- Blizzard's Mage and Death Knight guides give initial mana 85, maximum
  255. Enabled mana uses 255/85/1 rather than Wargus's 84; applying the
  initial-value override to other enabled casters is an inference from
  the shared variable. Spell identifiers are metadata, not spell execution.
- Wargus Critter has BasicDamage 80, Demand 1, a critter-explosion missile,
  random movement and click-to-explode behavior. The existing engine choice
  keeps damage/demand 0 and leaves that special behavior unimplemented.
  The reference projectile and targeting metadata are preserved.
- **Disproven assumption:** a land-looking Daemon sprite does not establish
  movement domain. Wargus explicitly specifies `Type="fly"`, `AirUnit=true`;
  the old unsupported land classification is replaced with that reference
  rule. Retail dispatch remains unknown.
- Walls are buildings even though this engine skips wall object spawning.
  Numeric `Indestructible=1` is equivalent to `true` in the reference:
  oil patches, circle of power and both start markers now retain that flag.
  Domain is separate from `SeaUnit`: naval resource structures can have
  `Type="naval"` without being ship units.
- The original set left Deathwing (HP 800) without a native GRP lookup.
  The [expansion tables](WAR2_PORTAL.md#deathwing-graphics) identify
  resource 1036 for this unit.

**Warcraft 2000 comparison:** `MapDiscr.h::GeneralObject` groups capability
flags, `cost`, `delay`, `capMagic`, `ResourceID[]` and `ResAmount[]`;
`Visuals` adds life, shield, damage and productivity. This supports storing
related rules together, but Warcraft 2000's numerical rules and object
storage are not Warcraft II data and were not imported. Doom remains the
object/state ownership reference.

**Verification:** the C `test_catalog` independently parses the pinned PUD
mapping and balanced unit tables, then compares every defined type's base
numeric fields, dimensions, resources, capabilities, projectile and spell
list, with the explicit overrides above. No reference is loaded by the
game. Without the ignored reference checkout only that comparison skips;
105-slot coverage, five reserved slots, all 96 object spawns, persistent
authored stats across initialization, hero/mana/transport checks and
stat-backed production still run. Reproduce with:

```sh
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_catalog
env SDL_VIDEODRIVER=dummy make test-warcraft-2
```

The reference audit covers base definitions, not upgrade effects or a
completed simulation of combat, spellcasting, repair, transport or oil.
Original attack/recovery, mana timing and training clock fidelity remain
unknown until retail runtime or executable evidence establishes them.

**Audit outcome:** `make all`, all eleven headless Warcraft tests and the
Warcraft game `--check` passed. The independent reference audit checked
all 100 defined types; the roster test spawned all 96 object definitions.
ALAMO still loads 64 units and 2,798 resource deposits. Native human/orc
HUD captures and pixel regressions passed after routing stats to this table.

**Verification outcome (2026-10-04):** `make all`, all ten Warcraft tests,
the complete Dark Colony suite, native SPR/FIN layout and network suite
passed. All five game binaries passed `--check` with the dummy SDL driver.
The final lossy/reordered network run completed 550 tics with 296 packets
dropped, 145 duplicated and 130 reordered. Human/orc HUD captures were
rendered and inspected at 640×480. These outcomes verify this engine's
implementation; they do not remove the original-runtime unknowns above.

## Native sound playback (2026-10-07)

**Evidence and scope.** WAR2.EXE SHA-256 remains
`a2b4b2118ec6355371b58134be8c7331d1facc5989e7188a1d1bb68fd1f26671`;
this task did not disassemble or execute it. The reference pins in
`REFERENCES.md` apply. These are confirmed archive facts and reference
assignments, not a claim of verified retail sound dispatch.

**Confirmed native data.** `DATA/SFXDAT.SUD` is 6,809,845 bytes, SHA-256
`05645c6efb4f38acbff955b20bfd06a6da42942434f37f771f7c792f1e62fb95`.
Its header is WAR magic 0x19 at offset 0, 293 entries at offset 4 and
archive type 5000 at offset 6; its first record starts at 0x49c.
The existing WAR extractor handles these records unchanged once type 5000
is accepted. All 184 referenced SFX records decode as RIFF WAVs, as does
MAINDAT entry 432 (the 1,524-byte UI click). The sample bytes are read from
the native archive, decoded in memory, and freed after conversion to the
shared mixer's mono signed-16 representation. There are no extracted
runtime files or reference-checkout dependencies.

**Disproven initial assumption.** SNDDAT.WAR is not the gameplay sound
bank. Wargus `wartool.h` places gameplay effects/voices in SFXDAT.SUD,
UI click/highclick/statsthump at MAINDAT entries 432/435/436, and campaign
speech in SNDDAT.WAR. `wartool.cpp::ConvertWav` preserves the extracted
WAV bytes; no additional codec or guessed raw-PCM header is required.

**Confirmed reference assignments.** Wargus `wartool.h`,
`scripts/sound.lua`, and `scripts/{human,orc}/units.lua` establish the
entry identities, group membership and type/event assignments authored in
`games/warcraft-2/sounds.c`. Examples (zero-based native entry indices):

- Human selection: 5,7,9,11,13,15; orc selection: 6,8,10,12,14,16.
  Human acknowledgements: 32,34,36,38; orc: 33,35,37,39.
- Peasant selection: 271–274, acknowledgements: 275–278, ready: 263.
  Peon selection/acknowledgements share the grunt voice, but ready is 115.
- Swords: 60–62; bow throw: 66; axe throw: 77; peasant attack: 81;
  lightning: 111; touch of darkness: 112; catapult/ballista: 55.
- Building destruction: 52–54; chopping: 56–59; ship sinking: 51.
  Dragon/Deathwing deaths use explosion 31, not orc infantry death 50.
  Eye of Kilrogg has selection click but no assigned acknowledgement/death.
- Buildings retain their distinct selection samples (e.g. farm 74,
  pig farm 75, blacksmith 69). Worker construction completion uses human
  peasant 42 or orc 41; research completion uses player-side 40 or 41.
- The base bank ends at 292; it lacks expansion hero voices. The authored
  hero assignments use Wargus's explicit non-expansion mappings, including
  Teron selection sharing basic orc voices and acknowledgement using the
  death knight. No guessed sound aliases are used.
- `scripts/{human,orc}/anim.lua` puts tree-chopping on source frame 40,
  which is logical frame 8 after the five-direction GRP conversion. The
  fourth state of the existing seven-state work cycle now invokes
  `A_W2_Chop`; attack audio uses the existing attack action event.

**Reference comparison / implementation policy.** Warcraft 2000
`GameSound.cpp::LoadSounds` and `PlayEffect` group WAV alternatives and
keep playback state separate from game simulation. `AddWarEffect` and
`AddWorkEffect` check visibility and pan relative to the viewport. Its
DirectSound buffers, fog thresholds, pan/attenuation constants and RNG
are not Warcraft II rules and were not imported. Dark Colony's shared
`sound/s_sound.c` and `sound/i_sound.c` provide sample ownership, channel
handles, stereo positioning, volume, ownership-filtered barks, fog checks
for enemy world sounds, origin unlinking and level/shutdown cleanup.
Original Doom `s_sound.c` was consulted for the sound/channel ownership
boundary. No second mixer, simulation storage or sound RNG was added.

Native samples live only in the engine sfx table. Initialization failures
free partially loaded samples before closing the audio device, so a retry
starts with a clean table. Training, construction and research completion
use the shared single-voice bark channel; level start stops old playback.

**Unknown / deliberately not inferred.** Retail annoyance thresholds,
under-attack warning cooldowns, distance attenuation, per-sample limits,
hero expansion dispatch, and tower attack assignments remain unknown.
The existing engine group randomization/no-repeat and voice interruption
are engine policy, not proven Warcraft II behavior. Warcraft retains shared
stereo panning with no new distance curve. Wargus itself marks ship attack
assignments uncertain; its fireball-throw assignment is used as reference
behavior, not retail proof. Music, campaign narration, annoyance escalation,
alerts, and sounds for unimplemented spells/transport are not implemented.

**Reproduction.** Build and run `build/bin/tests/warcraft-2/test_sounds`
with SDL video/audio dummy drivers. It checks 185 loaded WAVs and 35 groups,
plays/stops every loaded sample, checks voice/weapon/building assignments,
volume, fog, ownership, unchanged combat RNG, level cleanup, malformed WAV
rejection, partial-load failure/retry, shutdown/reinitialization and nosound.
Temporary `OPEN_RTS_DEBUG_W2_SOUND` logging recorded archive name, entry,
extracted size, RIFF signature and decode result; it was removed after
verification. The native menu screenshot also renders correctly.

**Verification outcome.** `make -j4 all` passed without compiler warnings;
all 22 `test-warcraft-2` executables passed (the network menu tests require
local UDP socket permission). Warcraft II and Dark Colony dummy-audio sound
tests passed, as did both games' headless `--check`. The Warcraft native
menu BMP was rendered and visually inspected. Playback validation used the
SDL dummy audio driver; this does not constitute a listening comparison
against the original game.

### Engine audio ownership clarification (2026-10-07)

The playback system belongs to the engine's `sound/` directory. Dark Colony
is a client of it, as is Warcraft II; there is no cross-game implementation
dependency. Warcraft's native loader now passes WAV bytes to `S_LoadSound`
instead of calling `I_LoadSampleMemory` and assigning a mixer sample pointer.
The engine validates the sfx slot and owns decoding, caching and cleanup.
This follows the `S_`/`I_` split in the local Doom reference. The sound
behavior and native assignments above are unchanged.

Generic channel, bark, visibility, attenuation, invalid-WAV and lifecycle
tests now live in `tests/shared/test_sound.c`, using a synthetic WAV with
no retail assets. They run for all five game builds through Makefile source
discovery. Native Dark Colony tests retain SOUND2/SLIST/GAMESTAT/AMB evidence;
Warcraft tests retain archive playback, event mappings and partial-bank
failure recovery. Run `build/bin/tests/<game>/test_sound` with dummy SDL
video/audio drivers for the shared ownership checks.

**Ownership refactor verification:** all five game binaries build, the
shared synthetic-WAV suite passes under every game, all 23 Warcraft II and
68 Dark Colony regression executables pass, and both games' headless smoke
checks pass. No game source calls the I_ sound/sample API.
## Scenario picker controls and screenshot comparison (2026-10-07)

**Sources.** The user supplied `/Users/igor/Desktop/Screenshot 2026-10-07 at
12.00.30.jpg`, 1290x968, SHA-256
`1a2bd92f8884822c589b62995f55527b68d1b13bcd1e4dfeb4967e3784a0a7fb`.
Its logo identifies Battle.net Edition; the installed localized DOS data is a
different edition. WAR2.EXE retains fingerprint
`a2b4b2118ec6355371b58134be8c7331d1facc5989e7188a1d1bb68fd1f26671`;
it was not disassembled or run for this change. REZDAT.WAR SHA-256 is
`d0fe7edd4f89f60c64bca786a944387578635d8483bc2ff165d06306bb432246`;
STRDAT.WAR is `5ba75d38613852be7137c5ec4035578977eb75ce5adc37d219875ba308ce2c26`.
MAINDAT's fingerprint and the pinned Wargus provenance remain as recorded
below and in REFERENCES.md.

**Confirmed native records.** REZDAT's header at offsets 4/6 reports 91
entries, type 3000. Native GFUs 0/1 contain 50 widgets in this distribution.
Orc frame 46 is a 300x18 red list/pulldown bar; 45 is its disabled artwork.
Frames 29/30 are normal/pressed up arrows, 32/33 down arrows (19x20),
28/31 their disabled states, 40 the 17x17 knob, and 41/42 the disabled/normal
19x124 vertical track. No folder-up frames 50–52 exist in this GFU, although
the pinned Wargus catalog describes them for other distributions. REZDAT 12
is the 352x352 orc scenario panel. MAINDAT FONT 281 is 17x17, with M advance
14; FONT 282 is 14x14, with M advance 11. The front end previously used 282
as its large font. Gameplay HUD fonts are separate and unchanged.

**Confirmed scenario data.** MAINDAT entries 220–247 are 28 valid PUDs,
matching the pinned `wartool.h` skirmish range. Entry 220's DESC is
"Gold separates east from west", matching the map description behind the
reference dialog. Header DIM/OWNR supply dimensions and playing-slot count
(owners 4/5); extracted archive scenarios load through the ordinary PUD
path. The eight loose scenarios remain available under Custom scenario.

**Screenshot-derived layout, not executable-derived behavior.** Normalizing
the supplied image to 640x480 gives the centered 352-pixel panel at roughly
(144,50). The picker now uses that placement, type/size/directory selectors,
six 18-pixel list rows at (166,186), native arrows and knob, dimensions/player
count, Cancel on the left and OK on the right. Setup remains visible behind
the modal panel and cannot receive clicks or hotkeys. Directory names carry
a slash because no verified folder icon was found in these DOS widgets.
Directories are listed even under a size filter, so filtering cannot trap
navigation. Built-in maps and custom directories are distinct functional
sources; empty directories disable OK. These are implemented engine behavior,
not a claim about the retail executable's dispatch or sorting.

The shared engine now owns dropdown popup drawing, hit testing, pending
selection, keyboard/wheel input, Escape/outside-click cancellation, native
list-row pictures, authored disabled states, fixed-size scrollbar knobs,
Home/End/Page navigation, and double-click list activation. A dropdown draws
over the complete screen, clips its label before the arrow, and consumes
outside clicks. Menu transitions discard popup/pressed input. This keeps
games as tables and action routines, consistent with the existing Doom menu
lifecycle; `reference/DOOM/m_menu.c` was consulted for selection, Enter,
Escape, and menu transitions, not Warcraft widget layout.

**Disproven assumptions.** Native chrome alone did not make the old generic
list faithful: its brown selection fill and bare rectangular scrollbar
replaced artwork already present in REZDAT. Using the game font as the menu
font also reduced text size. The localized multiplayer test failure seen
during the initial run was caused by denied UDP socket creation in the
sandbox, not a missing STRDAT label; it passes with local sockets allowed.

**Unknown / incomplete fidelity.** No Battle.net MPQ or executable exists
in the inspected data tree. No verified native scene-layout record was
identified or imported. This change loads native graphics/fonts and PUDs at
runtime but authors the control layout in C. REZDAT records beyond the
identified graphics were not comprehensively classified. English Battle.net
logo, localization, folder artwork, cursor placement, exact RGB/geometry,
race/opponent setup controls, and retail dropdown/scroll dispatch still need
the corresponding edition's files and further verification. The parent
setup is the current engine setup, not a pixel-exact Battle.net scene. Do not
replace these unknowns with screenshot-generated assets or tuned constants.

**Verification.** `make` builds all five binaries without new warnings.
All 24 `test-warcraft-2` executables pass with SDL's dummy driver and local
UDP permitted. Shared menu tests also pass for the other four games.
`test_menu` compares 4,320 unlettered list pixels against decoded GFU 46,
including the selected row, and checks native font dimensions, 128x128
filtering, empty DATA-directory browsing, all 28 built-in maps, archive-map
selection, and normal launch/campaign behavior. Shared tests cover popup
overlap, cancel-without-commit, outside-click consumption, disabled input/art,
upward opening, and keyboard/double-click list activation. The picker also
renders and accepts popup input at 1280x960 (UI scale two); multiplayer still
lists only the original eight loose PUDs, independent of picker filters.
Headless check and
gameplay BMP generation pass. Picker, open size popup, built-in list and
empty-folder BMPs were rendered and visually inspected. These checks certify
native asset rendering and engine controls, not whole-screen equivalence to
the supplied JPEG.

Reproduce:

```sh
make
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy W2_MENU_SHOTS=/private/tmp build/bin/tests/warcraft-2/test_menu
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
```

## Single-player campaign entry correction (2026-10-07)

**Source and correction.** The user's second screenshot,
`Screenshot 2026-10-07 at 13.10.15.jpg`, SHA-256
`cab6de19f435ec47d0e906f0ffc25bbf6cefb31ebb32df457ac1d644e76bbb6f`,
shows our Orc campaign list, not a retail reference. Its native panel and
font did not establish native behavior: `open_pick(PICK_ORC)` authored a
14-mission browser with a generic brown highlight and rectangular scrollbar.
The previous scenario-picker change did not correct that screen. The
comment claiming other front-end screens followed Wargus was particularly
misleading for retail fidelity. Wargus's pinned `RunCampaignSubmenu` is its
own campaign/unlock selector and cannot establish the retail entry flow.

**Confirmed published behavior.** Blizzard's Battle.net Edition manual,
printed page 6 (PDF page index 5, URL recorded in REFERENCES.md), specifies
Single Player Game → New Campaign → race selection → assignment briefing →
first mission. It does not direct the player to a campaign mission browser.
This establishes the target flow for the Battle.net Edition reference;
exact DOS/Battle.net screen differences and button positions remain unknown.

**Confirmed native text/data.** The same WAR2.EXE/STRDAT/REZDAT/MAINDAT
fingerprints recorded above apply. Temporary `OPEN_RTS_DEBUG_W2_SINGLE`
logging printed decoded dialog labels. STRDAT entry 6 string 0 is the
internal name `NewCampaign`; strings 1/2/3 are the localized Orc Campaign,
Human Campaign and Previous Menu labels. STRDAT 27/3 is the load-screen
label; 27/1 is only its Load action, which the previous single-player screen
incorrectly reused. STRDAT 9/4 supplies the localized custom-scenario label.
No visible New Campaign label was identified in these dialog records.
The engine uses the manual's English label as an explicit fallback and
retains native localized labels for the other controls. It does not display
the internal `NewCampaign` identifier as a caption or invent a translation.

Static investigation also found STRDAT entry 1 to be an 8,828-byte general
string table with native u16 count 428, including unit names and orders.
The current loader's 96-string limit rejects it; temporarily raising that
limit decoded it but did not reveal the missing New Campaign caption.
That temporary change and all diagnostic logging were removed. Supporting
that general table is separate work; its exclusion is not evidence of a
missing dialog scene. STRDAT entries 64/65 contain the two first-mission
briefing texts, and the pinned wartool catalog corroborates alternating
human/orc briefing records. The existing 160-byte `w2_text_t` would truncate
long briefings. No briefing layout or narration dispatch was verified.

**Runtime investigation boundary.** Before the user instructed us not to
run retail, DOSBox was launched against a disposable copy of the installed
DOS data. Only the animated Blizzard introduction was observed; no retail
menu was reached or captured. Both retail emulator processes were confirmed
absent after the user's instruction. No further retail execution, CD-key
entry, or licensing workaround was performed. Introduction observations
supply no evidence about single-player layout. Subsequent verification runs
only open-rts and its own headless tests.

**Implementation.** Single Player now has New Campaign, Load Game, Custom
Scenario and Previous Menu. New Campaign opens only the three native race
choice/back buttons. Selecting either race extracts its first campaign PUD
through the existing loader and records campaign level 1. The campaign
browser, pick-mode enum and campaign-specific scenario-list branches were
removed. The true scenario picker retains its native dropdown/list controls.
Menus use the existing engine-owned Doom-style menu transitions and escape
callbacks; no per-game responder or drawer was introduced.

**Unknown / incomplete fidelity.** These screens reuse the existing native
REZDAT title and full-button column geometry; their final placement/order,
English fallback localization and complete Battle.net artwork were not
verified against retail pixels. Native scene records are still not imported.
Race selection currently starts mission one directly: the manual's briefing
and campaign chapter screens/narration remain unimplemented. This is a
correction of the known wrong browser and entry structure, not certification
of full retail equivalence. Do not replace the missing briefing with another
invented screen or present the open-rts screenshot as retail proof.

**Verification.** `make` completes without new warnings; all 24 Warcraft II
regression executables pass with `SDL_VIDEODRIVER=dummy` and local UDP
permitted. The focused menu regression asserts four single-player controls,
three race-selection buttons, no list/scrollbar on either screen, both back
paths, mission-one extraction for both races with native 32x32 dimensions
and player side, and subsequent human mission-two progression. Existing
scenario controls, save/load, results and shared widget tests still pass.
Open-rts headless `--check` passes. The two corrected front-end screens were
rendered as BMPs and inspected; this verifies engine output, not pixel
identity to retail. Reproduce with `make`, `env SDL_VIDEODRIVER=dummy make
test-warcraft-2` (allow local UDP), and `env SDL_VIDEODRIVER=dummy
W2_MENU_SHOTS=/private/tmp build/bin/tests/warcraft-2/test_menu`.
## Campaign startup, native units and result transition (2026-10-07)

**Evidence boundary.** The user's `Screenshot 2026-10-07 at 13.29.41.jpg`
(SHA-256 `c6408ce3e98f350f7aac65cbb056ce75b2bfeee681499798964242d9914fabc8`)
shows open-rts, not retail Warcraft II. Its premature victory and oversized
dialog are engine defects, not evidence of retail behavior. Retail was not
executed. Static findings use the same 878,119-byte WAR2.EXE fingerprint
`a2b4b2118ec6355371b58134be8c7331d1facc5989e7188a1d1bb68fd1f26671`
and unchanged inner LE image/toolchain documented below. Native archive
fingerprints recorded elsewhere in this document continue to apply.

**Confirmed defects.** The old `p_victory.c::alive` counted buildings and
harvesters only. Mission one's enemies consist of infantry, so it reported
victory while the enemies were alive. It also applied elimination to a
construction objective. The old result popup was an authored 288x256 options
panel and skipped the actual result screen. Its next-level action passed
`launch_path` as both source and destination of `snprintf`; this overlap is
undefined and can destroy the queued filename. The driver independently
created six invented actors whenever native startup spawned zero objects.
That fallback is now removed, including for other games using the driver.
Defeat restart also used the last menu launch buffer, which could refer to a
different map after direct loading. It now queues the active `level.map_path`
using the same data-root normalization as ordinary launches and save loading.

**Confirmed native map contents.** MAINDAT 192/193 are human/Orc mission one;
194/195 are human/Orc mission two, corroborated by pinned Wargus `wartool.h`.
Each PUD `UNIT` record is eight bytes: u16 tile x/y at +0/+2, type at +4,
owner at +5, u16 data at +6. Start locations 94/95 are markers, not actors.
Coordinates below are the record's top-left tile, before footprint centring.

Orc mission one is a native winter 32x32 map with 14 records and 12 actors:

| Owner | Native type | Positions |
|---|---|---|
| 0 (player) | Peon 3 | (25,18) |
| 0 | Great Hall 75 | (22,22) |
| 0 | Grunt 1 | (18,23), (28,24), (20,27) |
| 0 | Pig Farm 59 | (27,26) |
| 1 | Footman 0 | (22,2), (2,17) |
| 1 | Archer 8 | (11,6), (2,29) |
| 15 | Gold Mine 92 | (5,3), (26,13), data 2 and 4 |
| 1 / 0 | Human / Orc start markers 94 / 95 | (13,7) / (22,21) |

Orc mission two is also winter: 40 records, 37 actors, nine player-owned
grunts (UNIT indices 23–29, 34, 38), one peon at (50,58), Great Hall at
(41,56), farms at (48,54)/(40,54). Sharp Axe type 53, owner 2, is at
(51,14); the Circle of Power type 100, owner 15, is at (2,40). Other
infantry belong to opposing/rescuable owners. Thus a larger army in mission
two is native placement, not justification to remove or replace actors.
Human mission one has 14 records/12 actors; human mission two 46/44.
The regression compares the complete actor multiset of all 28 campaign maps
against native records, with exact type, owner and footprint-centred position.
No startup actor is synthesized. A derived test fixture with an empty UNIT
section also remains empty through both the loader and real engine driver.

**Confirmed objective evidence; implementation consequence.** STRDAT 53
indices 0/1 both require four farms and a barracks. Pinned Wargus
`campaigns/{human,orc}/level01*_c.sms` tests the corresponding type counts
against 4/1 and defeats the player at total unit count zero. Its generic
`SinglePlayerTriggers` likewise counts all units, not only buildings/workers.
The engine now counts surviving owned non-neutral actors and checks the
first campaign's race-specific building objective. It requires construction
to finish before satisfying that objective; that completion detail is an
implementation interpretation, not a traced retail instruction. Campaign
identity and outcome belong to `level.mission`, freed by the level owner;
the queued next campaign is consumed on load. Save extras retain their
existing 16-byte representation and restore the active mission identity.
The objectives menu now selects STRDAT 53 at `2*(mission-1)+orc`, instead
of displaying generic objective 34 for every campaign mission.

**Reference comparison.** Wargus's Orc mission two uses rescue/return-to-circle
conditions, and mission three requires a shipyard and four oil platforms.
These disprove a universal campaign elimination condition. Wargus loads the
converted campaign map; its separate custom-game `CreateUnit` wrapper can
add peasant-start units and is not copied into our native startup.
Warcraft 2000's `mapa.cpp::PostLoadExtendedMap` (line 641 in the pinned tree)
reads its own unit count, then type/owner/x/y and calls `CreateUnit` once per
record. Its MPF format is different and supplies no Warcraft II PUD layout
or campaign-objective evidence. `Nation.cpp::WinnerControl` (3262) counts
existing non-UFO objects on both sides; `mapa.cpp::ShowWinner` (1509) displays
an outcome when either count is zero. This is a comparison of ownership and
counting behavior only. No reference source was copied.

**Confirmed native result scenes.** REZDAT 57/resource 3057 is the victory
acknowledgement, linked to STR resource 4020. Root (256,176), 288x128;
Congratulations and You Won occupy (288,192)/(288,212), each 224x18.
Save button ID 1 is (288,234), 224x28; default Victory button ID -2 is
(288,268), 224x28. REZDAT 58/resource 3058 supplies defeat. Both now use
the matching native 288x128 dialog panel rather than the options panel.

REZDAT 59/resource 3059 supplies the 640x480 two-row result scene, 31
records, STR resource 4022. Its Continue ID -2 is (456,448), 106x28.
Result/rank/score headings are at y60; runtime result ID 1 is (12,80),
192x50. Player slots IDs 4/5 are (40,236)/(40,340), 560x36. Seven native
column headings IDs 71–77 are at x=`4+90*column`, y180, 90x18; runtime
statistics start at x=`10+90*column`, y212/y316, 80x24. These rectangles
are loaded from native records, not recreated by an authored table.

Static result routine VA **0x48318** loads byte **0x8032d** at **0x48354**
and selects resources 3059/3060/3061/3062 at **0x4835e/0x4836a/0x48376/
0x4837d**, for values <=2/<=4/<=6/larger. It calls scene loader **0x58bec**
at **0x48382**, then **0x59060** at **0x48391** with handler **0x4822c**.
Interpreting that byte as participant count is inferred from the row counts;
the exact producer of the byte is not yet traced. Code VA maps to original
file offset `VA + 0x4a6a4` as documented in the static-analysis section.

MAINDAT images 359/360/361/362 and palettes 363/364/365/366 are respectively
human victory, Orc victory, human defeat and Orc defeat, corroborated by
the pinned extractor catalog. The engine decodes these native images with
their own palettes. Acknowledgement now opens the result scene; only its
Continue action queues mission two or a restart/return. Next-level extraction
uses a separate local path buffer. Engine screenshots of both victory
backgrounds were inspected; they establish engine rendering, not exact
retail pixel identity.

**Unknown / incomplete.** Mission 2–14 rescue, region and target objectives
are not implemented; they deliberately cannot fall through to generic
victory, though losing all owned actors still causes defeat. Briefings,
chapter transitions and final campaign ending remain incomplete. Runtime
result fields are bound by the engine from Wargus rules, not traced from the
executable (see "Result statistics" below). Whether retail names, counts and
scores the same way is unverified.
Retail palette composition for controls over the result artwork and full
result callback behavior are unverified. Do not claim that native scene
decoding alone implements all scene behavior or proves pixel equivalence.

**Verification / reproduction.** `make` succeeds; all 25 Warcraft II
regression executables pass headlessly with local UDP allowed. `test_menu`
checks both first missions stay active at startup, unfinished barracks do
not win, completed 4-farm/1-barracks objectives win, acknowledgement opens
native stats, and Continue loads the correct second mission for each race.
It also checks skirmish victory/defeat transitions. `test_pud` checks all
28 native campaign actor multisets and creates the empty-map fixture.
Headless checks of the per-game Dark Reign, Dark Colony and 7th Legion
binaries also pass after removing the shared driver's empty-map fallback.

```sh
make
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy W2_MENU_SHOTS=/private/tmp build/bin/tests/warcraft-2/test_menu
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check --map "$PWD/build/test-user/empty-campaign.pud"
# With the unchanged inner image and disposable r2 toolchain prepared:
/private/tmp/war2-analysis-tools/prefix/bin/r2 -q -e bin.cache=true -e bin.relocs.apply=true -A -c 'pdf @ 0x48318' -c q reverse/war2-exe-r2ghidra/war2-inner.mz
```

## Native dialog drawing, scenario picker and custom setup (2026-10-07)

**Evidence.** Static analysis only of the unchanged inner LE image
(`reverse/war2-exe-r2ghidra/war2-inner.mz`, WAR2.EXE fingerprint above) with
the disposable r2 toolchain; retail was not run. Addresses are code VAs.
User reference: Battle.net Edition screenshots of Custom Game Setup and the
scenario picker; the installed data is the localized DOS edition.

**Confirmed: one text routine for every control.** Draw handlers are table
`0x5dd70`, indexed by native kind: buttons `0x5e83c`, left/centre/right
captions `0x5ed78`/`0x5eda4`/`0x5ede8`, scroll bar `0x5ebd8`, list `0x5a9ec`,
dropdown `0x5b5e8`→`0x5b4d0`. All call `0x5e148(item, x, y)` with an alignment
byte at `0x995c6` (low nibble 1 left / 2 centre / 4 right, high nibble 1 top /
2 centre). Layout `0x4fee8`: block width is the widest line, height is
`lines × (FONT byte 7 + 3)`; horizontal centre subtracts width/2, vertical
centre subtracts `(height − 3)/2`. Every line starts at the block's left x.
Glyph walk `0x50108` / widths `0x4fbcc`: advance = glyph width + x offset + 1,
space = FONT byte 6 / 2 + 1. Our decoder's advances lack that one pixel.
Glyph pixel n writes colour map[n]; n = 0 writes palette index 0.

| Control | Native placement |
|---|---|
| Button | mode `0x22` at `left + s + (w+1)/2`, `top + s + (h+1)/2`; s = 1, pressed (`0x4000`) 3 (`0x88cf8`/`0x88cf4`). Kind 1 (default) adds a `0xf7` rim (`0x5e77c`) |
| Caption 9/10/11 | top-aligned at left / `left+(w−1)/2` / `left+w−1` |
| List | rims `0x5dfa8`: outer `0xf8`, inner `0xfb` focused (`0x1000`) else 0; rows of frame 46 from `left+2, top+2`, cropped not stretched; text mode `0x11` at row `+2,+2`, cut until it fits the control width; selected colour 4, normal 2 |
| Dropdown (closed) | frame 46/45 at `+2,+2` cropped to `w−4 × row`; arrow frame 32/31 at `left+w−1−arrowW, top+1`; rims on `w × (row+4)`; text at `+4,+4` |
| Scroll bar | arrows 29/30 (28 disabled) and 32/33 (31); track 42/41 (frame y offset 20); knob 40. Knob position routine `0x64548` untraced |

Row height and widget metrics are the widget frames' sizes (`0x5910c`):
row = frame 45 height (18), arrow = frame 28 (19×20), knob = frame 40.
Lists keep `(h − 3)/row` whole rows and their scroll bar (ID `id ^ 0x8000`)
spans the list at `right+1` (`0x5ae28`).

**Confirmed fonts and colours.** Dialog redraw `0x58e8c` selects MAINDAT 282
for every control; flag `0x0800` picks 281 and `0x0400` 283 (`0x5e148`,
fonts loaded at `0x2913c`). Colour: flag `0x0002` (disabled) → 5, `0x0080`
→ 4, else 2; captions with `0x8000` → 4. Maps (`0x10c20`, front-end mode):
2 = c8 c7 c5 c0 ef, 4 = f6 f6 6c 68 ef, 5 = 6c 6c 69 66 ef, 3 = bf bf a8 a7 ef.
Flag `0x0008` is visibility: `0x5a568` clears `0x0008`/`0x4000` to hide.

**Superseded.** The earlier glyph-bounds centring (`V_TextBounds`, "M at rows
8–19 with FONT 281") was an authored rule, not the executable's. Using 281 as
the front-end font came from the Battle.net screenshot; the DOS executable
uses 282 unless a record sets `0x0800`. Measured Battle.net button text
matches 281 (132 px "Select Scenario") while its dropdown text matches 282:
that edition's records differ and do not describe the DOS game.

**Confirmed picker contents (`0x1755c`, REZDAT 89).** Type table `0x812a8`:
built-in (fill `0x1768c`, ≤28), custom (`0x177e8`, ≤512), saved (`0x178bc`,
≤32). Dropdown strings are STRDAT 63 (`0x173b4`): type 0..1 (single player;
multiplayer adds 2), size 5..9, players 10..12. Built-in names are STRDAT
63/22..49 for MAINDAT 220..247 (`0x17618`; players/size pairs table
`0x16dc0`). Custom scenarios come from `findfirst("*.PUD")` with attribute 0
(`0x4c5bc`, `0x5f0f0`) — plain files, **no directories** — named by the
lowercased file name (`0x5f0d1`). Players = slots with owner 5. The size
filter (`0x16e00`) keeps unknown sizes; the players filter applies only in
multiplayer (`0x1714c`). Outside multiplayer, handler `0x14bc8` hides control
4 and caption 9. Info lines (`0x16ed4`): ID 5 = PUD description (custom) or
name, ID 6 = 63/(size+5), ID 7 = 63/(players+12); OK disabled without a pick.

**Confirmed custom setup.** Single player loads **MUDDAT 6001** (`0x15d58`,
`0x1771`); multiplayer loads 3080 or 6013. Dropdown contents are STRDAT 45
(`0x14f70`): race 19/20/10 (default 2, Map Default), opponents 10 + 26..32,
resources 10..13, terrain 10 + 21..23, units 10/18, placement 17/16 (hidden).
ID 11 is `"%s\n%s"` of 45/type and the scenario name (`0x13e84`). The initial
scenario is built-in 0.

**Implementation.** `menu_t.drawitem` lets a game draw each item; the engine
keeps input and layout. `games/warcraft-2/w_dialog.c` ports the handlers above
and is installed on every Warcraft II screen, including the shared network
screens. `menuitem_t.flags` carries the record flags and native kind
(`W2_ITEM_FLAGS`). Setup is MUDDAT 6001; only Resources is applied by the
engine, so race, opponents, terrain and units are shown disabled at Map
Default. Custom files are sorted by name (findfirst order is directory order).
Multiplayer's host, browse and lobby pages are the engine screens, not
3080/6013. Retail reaches them through 3042 then 3075, recorded below.
This build skips that connection list: Multiplayer opens TCP create and
join directly. The lobby's per-player race and Start press are an
implementation choice shared with Dark Colony's lobby, not a trace of 6013.
`netui_t.style_list` gives its lists the native rows, rims and a scroll bar
drawing its own arrows (`W2_ITEM_ARROWS`).

**Verification.** `make`; `env SDL_VIDEODRIVER=dummy make test-warcraft-2`
(25 pass); shared menu tests for the other four games; `--check` for all five
binaries. `test_menu` checks the 6001/89 geometry and labels, built-in names,
custom file-only listing, info lines, cropped row frames and a button's text
at rows 8–19 / columns 49–58 per `0x5e83c`. Picker, setup and popup BMPs from
`W2_MENU_SHOTS` were inspected.

## Retail dialog screens (2026-10-07)

**Evidence.** Static analysis of the same inner LE image. Retail was not
run. Dialog geometry below was decoded from this install's REZDAT with
`w2_load_scene` (windows are absolute; children are window-relative in the
file and stored absolute). Widget frames were read from the drawers. This
is not a claim of pixel identity with a running DOS session.

**Confirmed widget frames.** Checkbox `0x5e8cc`: flag `0x0002` selects
frame 18; flag `0x4000` selects `state*2+20`, otherwise `state*2+19`.
Unchecked rest is 19, checked rest is 21, disabled is 18. Radio `0x5e990`:
disabled is 23; pressed adds `0x19` to `state*2` (25 off, 27 on) and the
rest path adds `0x18` (24 off, 26 on). Caption x is the width of frame 22
(checkbox) or 27 (radio) plus 4, mode `0x21`. Horizontal slider `0x5ea8c`
uses caps 34/35/36 and 37/38/39 (`0x22`/`0x25` plus enabled plus pressed),
track 43 disabled / 44 enabled at x plus the cap width, and knob 40. The
sheet's track x-offset of 20 is not stored by the GRP loader, so the drawer
adds the cap width itself. Text field `0x5ed24` draws rim `0xfb` only when
flag `0x8000` is set and the control is focused. Save's field is `0x0018`,
so it has no rim; the caret is an underscore while that field is focused.

**Confirmed, then untraced: knob travel `0x64548`.** For kind 6 the prefix
is `(right−left) − knob_width − 1 − 2×cap_width` (globals `0xa7e44` and
`0xa7e3e`). The multiply that turns a value into a pixel was not traced.
The grab width of 57 is an implementation choice: two 20px caps plus the
17px knob, so the engine drag centre matches a knob drawn inside that grab.
It is not a constant from the executable. Focus rims are the control rect
in `0xf7` (check) or `0xfb` (slider); the rest of `0x5de94` was not traced.

**Confirmed text.** Long strings (credits STRDAT 57, briefings 64+,
objectives 53) do not fit `w2_text_t`. `w2_label_copy` keeps the same
hotkey strip and writes a caller buffer. Wrapped prose uses the dialog
advance (glyph width + 1) and the dialog colour map, and honours
`first_row`. Briefing index is `64 + 2*(level−1) + (orc ? 1 : 0)`, string
0. Human chrome is REZDAT 82 (prose at 72,80 320×200; title 12,28 480×20);
orc chrome is 83 (prose 264,80 320×200; title 224,28 400×20). Objectives
caption is at 372,306 and the body at 372,330 252×108. Continue uses
the chosen side's widget sheet. The picture behind that chrome is the
mission introscreen, recorded below. The dimmed title was a stand-in.

**Confirmed navigation, from the result switches.** Game menu 3044
(`0x48dfc`, window 272,96 256×288, panel GAME): 1 save 3063, 2 load 3064
in a level and 3065 when no level is loaded (retail tests a front-end
dword; `level.width == 0` is the stand-in), 3 options 3047, 4 help 3045,
5 objectives 3081, 6 end 3046, −3 closes. Options 3047 (`0x48f6c`): 1
sound 3048, 2 speed 3050, 3 screen 3049. Help 3045 (`0x48ec4`): 1 key
pages 3086, 2 tips 3077, −3 back. End 3046 (`0x49014`): 1 confirm 3055,
3 confirm 3056, 4 confirm 3051. Results 2, 5 and 6 share `0x49380`, which
picks 3053, 3054 or 3052 from bytes `0x8127a` and `0x80331`. Init
`0x490f4` hides the two overlapping y=136 buttons that do not apply.
Who writes those bytes was not traced. A network game shows id 5, a
custom file shows id 6, otherwise id 2. That mapping is inferred from
the labels.

**Inferred confirm actions.** The openers are confirmed; the OK handlers
past them were not. OK on 3055, 3056 and 3053 leaves the match. OK on
3052 and 3054 reloads the current map. OK on 3051 quits. Cancel returns
to 3046.

**Record layouts that the menus now open.** Sound 3048 and speed 3050 are
212×18 sliders (ids 1/2/3) with tiny min/max captions (`0x0400`). Sound
checks 7, 4, 5, 6 have flags `0x0218` and no group. Screen 3049 radios
have flags `0x0a18` in three groups (5/4, 1/2, 7/8). Flag `0x0200` is on
those radios; it is not a font bit and not the checked state. Sound and
speed sliders apply on change and revert on cancel. Screen radios, mouse
speed and keyboard speed are stored on OK and are not applied: there is
no fog toggle, mouse-style switch or minimap-info switch in the engine.
CD volume is stored the same way. Tips 3077 (256,112 288×256, OPTIONS
panel, STRDAT 41) has a checkbox and an empty body id −10; entry 41 has
five short strings and no tip pages, so Next does nothing and no tip is
shown at startup. Key help 3086 (224,64 352×352, SCENARIO panel) has
thirteen caption lines filled from STRDAT 59, 13 per page. Objectives
3081 fills id −4 from STRDAT 53; a skirmish uses index 34. Save 3063
(208,112 384×256, FILE panel) has a disabled scrollbar (`0x0008`, id
−32767). In-level load 3064 enables that bar (`0x0018`). Front-end load
3065 is the full 640×480 screen with no file panel. Credits 3084 (opener
`0x4c570`) is the title plus STRDAT 57 in id 1 at 140,80 360×280.

**Connection entry.** Retail Multiplayer opens 3042 (loaded at `0x4d107`):
list id 1 at 28,274 240×96 and description id 2. STRDAT 60 supplies the
three method names at indices 2/3/4 and the descriptions at 5/6/7. Modem
opens 3073, direct link opens 3072, and IPX opens viewgame 3075. That
branch is inferred from the strings and the child layouts; the list-fill
routine itself was not disassembled. COM, baud and IRQ tables are not in
STRDAT and were not found as ASCII in the inner image. Retail setup
3080/6013 and name dialog 3087 are not used.

**Superseded as the menu path.** Those connection screens were opened, and
Connect on 3072/3073 reported that the link was unavailable. Modem config
3074 stored three fields and a tone/pulse pair and returned to 3073. That
path is not the TCP game. Multiplayer now opens the engine create/join
page. Create still chooses the map and the player count; Join browses the
LAN or takes an address. Escape from those pages returns to create/join,
and Previous Menu returns to the title. The engine pages are not restyled
into 3075 or 6013.

**Implementation choice: the shared lobby.** This is not a WAR2.EXE
instruction trace. Create still offers a map and a player count; Join
still browses the LAN. The player count and each seat's race are engine
dropdowns (`MI_DROPDOWN`): Warcraft II supplies the native widget face,
and the engine opens, hits and cancels the list. Retail dialog 6013 is
still not this screen. Once both are in the lobby, each joined player
owns that seat's race and presses Start, the same split Dark Colony uses
for its ready check. The host publishes the engine's 56-byte setup
(eight seats, sixteen option bytes, eight ready flags) with `I_SetNetSetup`.
A joiner publishes a five-byte choice; Warcraft II uses the race and the
ready flag. The host calls `I_LaunchNetGame`
when every reserved seat has joined and every joined player has pressed
Start. There is no second host-only Start. Warcraft II names the two
races from STRDAT 45 indices 19 and 20 (Human, Orc). The Start label is
STRDAT 9 index 2. Map Default stays on the single-player setup. The host list is MAINDAT
220–247, every one of which has at least two person slots (owner 5),
then loose `*.PUD` files with two or more person slots. A built-in map
is offered as `scenario-<entry>.pud`. `G_DoLoadLevel` reads that name
back: a path that is already a PUD loads directly, and `scenario-N.pud`
extracts MAINDAT entry N when it is not. The player count starts at the
map's person-slot count and cannot go past that count or the engine's
eight seats. A seat's first race is
that person slot's SIDE byte, person slots taken in ascending order.
When the lobby launches, the game copies `M_NetPlayerRace` before the
transport wipes the session. On a net load those races are applied after
the PUD is read: person slot p moves onto seat p, a person slot past
the player count becomes a computer (owner 4), and a paired unit type
swaps when the seat's race is Human or Orc and differs from the type.
Gold mines, critters, heroes without a pair, and the other unpaired
types stay. Fog, cheats, resources, terrain, units and placement from
record 6013 are not in this lobby.

**Still not these records.** HUD dialogs 3033–3039. The in-game panel
keeps its current command buttons; 3037/3038 were not aligned and icons
were not resized. Message filters 3066/3067, message boxes 3068–3071,
3076, 3078, 3079, 3085 and 3088/3090 are not opened. Serial and modem
transfer was not implemented.

**Unknown.** The rest of `0x64548`'s multiply. The rest of focus-rim
`0x5de94`. Whether fog, mouse style and minimap info exist beyond the
dialog. Writers of `0x8127a` and `0x80331`. Confirm OK past the openers.
3042's list filler. Which instruction selects a mission's introscreen.
Baud, COM and IRQ tables.
Which of 3059–3062 a given participant count selects. HUD command-chrome
frames.

## Mission briefing picture (2026-10-07)

**Evidence.** Static analysis of the same inner image, plus the installed
MAINDAT/REZDAT bytes and the user's Zul'Dare reference. Retail was not run.
The reference is an English capture of the orc mission-1 scroll (table,
candle, unrolled scroll, knuckle-guard dagger, white lettering, dark
Continue button with a yellow rim). This install's strings stay the Russian
STRDAT text.

**Confirmed: the opener does not name a picture.** `0x4c364` runs when
`word[0x80004] − 1192` is below 28. It adds the race byte `0x8032f` to
`0xC0A` (scene 3082 human, 3083 orc), sets the callback to `0x4c2fc` and
`edx` to 4, then calls `0x58bec` and `0x59060`. Both scenes' serialized
picture id at `+0x10` is 0, so `0x58ad4` does not call `0x5b810` for the
root. `0x4c2fc` is a message handler, not a loader: message 9 with control
id ≤ 0 calls `0x4c13c`, id 1 calls `0x4c270`, and message 8 calls `0x58ff8`
only after two globals pass a threshold. Campaign flow `0x296c8` calls
`0x29dcc` (the act-map selector, REZDAT 3019–3026) and only then `0x4c364`.
`0x21b84` writes `word[0x802da]` after the briefing returns. None of those
is the scroll.

**Disproven as the image table.** Dword immediates 369–378 around `0x3b4e0`
through `0x3b952` are dialog control and string ids (`0x3ca30`, `0x596b0`,
`0x39e70`). There is no packed table of 370,371,372,373,374 or
369,375,376,377,378 in the inner image.

**Confirmed picture for orc mission 1.** MAINDAT image 370 decoded with
palette 368 is that scroll. Palette 368 index `0xf6` is `#fcf8f0` and index
`0xc8` is `#601810`. Human mission 1 is the paired book, image 369 with
palette 367 (`0xc8` is `#c4a06c`, `0xf6` is the same white). The other
eight images are 371–374 (orc, palette 368) and 375–378 (human, palette
367), the same pairs wartool names `introscreen2`–`introscreen5`.

**Inferred level bands.** The Wargus campaign scripts, not an instruction
in this executable, assign the five pictures: orc missions 1–4, 5–7, 8–10,
11–12, 13–14 and human 1–4, 5–6, 7–10, 11–12, 13–14. The engine uses that
grouping. A traced retail rule would replace it.

**Confirmed button pixels.** The first 106×28 run in REZDAT widget sheets
0 and 1 (frames 0–2) uses indices `0x06`–`0x0e`. In palettes 367 and 368
those indices are a gray ramp (`0x06` `#989898` down to `0x0e` `#0c0c0c`).
In menu palette 14 the same indices are VGA colours and `0x0e` is
`#0000fc`. The last 106×28 run is the menu chrome, which is correct on
palette 14 and wrong on 367/368. The reference Continue button is the gray
bevel plus the focus rim. `0x5e77c` draws colour `0xf7` when the kind is 1,
then colour `0xfb` when flag `0x1000` is set (`0x5e810`). Both `0xf7`
(`#a0a0a4`) and `0xfb` (`#fcfc00`) match across palettes 14, 367 and 368.
The briefing button is frames 0–2, read in the introscreen palette so those
indices are not nearest-mapped out of palette 14. Menus keep the last run.

**Confirmed text colour on this picture.** Front-end colour 2 is
`c8 c7 c5 c0 ef`. On palette 368 that is dark parchment, and those indices
are used by the scroll, so they cannot be recoloured. Colour 4 is
`f6 f6 6c 68 ef`; `0xf6` is `#fcf8f0` on palettes 14, 16, 367 and 368.
Sampled reference lettering is that white. Briefing records do not carry
flag `0x8000` (the caption bit that selects colour 4). The briefing sets
it on its static controls, and sets `0x0080` on Continue, because colour 2
is unreadable on the bevel. The prose and title rectangles stay the DOS
records. The dotted line in the reference is one moment of a longer string;
the screen draws the whole STRDAT briefing.

**Confirmed shadow index.** `0x67768` writes `map[ink]`, and colour 4's last
byte is `0xef`. FONT 282 (the prose and Continue label) puts its drop shadow
in ink 5: the bottom rows of a glyph are that ink. Palettes 2, 10, 14, 16
and 18 store black at `0xef`. Palette 368 stores `#806c50` there (2 pixels
in image 370) and palette 367 stores `#989824` (0 pixels in image 369).
Index 0 is `#000000` on both. `0x68` and `0x6c` are `#6c6c6c` and `#9c9c9c`
on the menu palette and wood colours on 367/368, and the pictures use those
indices, so the palette slots stay. Text matches the menu RGB into the
screen palette: black lands on index 0, the two greys on `0x08` and `0x04`.
FONT 281 (title and objectives) has almost no ink 5; its edge is ink 4, the
grey, not a second black.

**Superseded.** "The portrait resource is unknown; both briefings use the
dimmed title." The dimmed title is REZDAT 15, the menu parchment, and it
was only a stand-in.

Reproduce the screens with `env SDL_VIDEODRIVER=dummy make test-warcraft-2`
and `env SDL_VIDEODRIVER=dummy W2_MENU_SHOTS=/private/tmp/w2-ui-shots
build/bin/tests/warcraft-2/test_menu`. `build/bin/warcraft-2 --check`
passes. The menu test opens Multiplayer onto create and join, then the
host page, the lobby Start button, and the session browser. It also walks
both briefings, options, screen, sound, speed, help, key pages, tips,
objectives, end-mission, the restart confirm, and both load layouts.

## In-game feature audit against pinned Wargus (2026-10-07)

**Scope and evidence boundary.** This is an implementation audit, not a
certification of complete Warcraft II or Wargus parity. The native roster's
105 PUD slots and its populated capability fields did **not** mean those
capabilities were implemented. Before this change, ranged attacks applied
instant damage, spell names had no casting implementation, repairs and
patrol/stand-ground buttons were unavailable, only twelve combat researches
were actionable, tankers did not gather oil, and transports did not carry
units. Campaign objectives after mission one still require implementation.

No retail executable was executed or newly disassembled in this audit.
The WAR2.EXE and MAINDAT fingerprints recorded above still identify the
installed edition; no new executable function address is claimed. Behavior
below is **confirmed in the pinned reference source**, independently
implemented in C, and tested against the installed native assets. It is not
therefore confirmed as DOS executable behavior. Wargus commit
`cde1a0718a0058cc651ecd56ff8149fc39f624e9` and Stratagus commit
`3d87c93f7fd8c0b62ee1be5df0a6d9efc72ca6cc` were inspected locally.

### Coverage and remaining work

| System | Implemented and checked in this change | Remaining parity gaps |
|---|---|---|
| Combat | Traveling native projectiles, delayed impact, splash, bouncing fireballs/gryphon hammers/dragon breath, target-domain masks, minimum ranges, cloak detection, invulnerability, bloodlust damage | Catapult parabolic presentation, attack-ground orders, tile-wall/rock destruction, exact missile pixel anchors and obstruction rules |
| Spells | All 19 base spell/action entries have player cast orders, release-frame dispatch, mana/research checks and their effects; native sound and buff artwork | Wargus AI/autocast policies, exact summoned-unit dropout placement, exact area-selection/pixel trajectories, retail timings |
| Research | 48 paid research entries: 24 weapon/armor tiers and 24 distinct technologies; archer/knight transformations, range/sight/marksmanship/regeneration, spell unlocks, siege and naval bonuses, hero combat modifiers | Campaign-specific allowed/researched technology initialization; detailed upgraded-unit panel/training presentation |
| Training | 28 trainable land/air/naval base types plus four research conversions, prerequisites, food at release, 200 mobile-unit limit, research/upgrade cancellation/refunds, tower transformations, six-cycle time-cost conversion | Total/building limits, native producer exit placement under congestion, production-clock rounding and first-cycle phase |
| Buildings | Damage fire, paid allied repair, extra-worker construction assistance, tic-based construction, building/tower upgrades, platform placement/cancellation/destruction | Native oil-well construction stages, all shoreline separation/placement rules |
| Economy | Gold/lumber behavior retained; oil reserves from PUD, tanker/platform/depot cycle, refinery bonus, typed cargo, exhausted reserves, restored oil patches | Tanker loaded sprite variants and platform pumping animation; naval AI economy |
| Transports | Six land passengers, movement to a nearby carrier, hide while aboard, unload to free shore cells, sinking kills passengers, saveable carrier references | Automatic choice of a landing shore from an inland unload click, passenger portraits/selective unloading, allied-owner boarding |
| Orders/UI | Repair, patrol, stand ground, spell selection, board/unload, cancel production, mana/current research damage display, native status decorations | Complete native command layout/hotkeys, richer failed-order feedback, attack-ground, autocast toggles |
| Persistence/network | New commands go through ticcmd; research, buffs, mana, casts, repairs, cargo links, effects and RNG survive saves and enter consistency hashes | Multiplayer end-of-match/diplomacy parity and cross-platform determinism certification |
| Campaigns | Existing mission-one construction objectives retained | Later mission triggers, rescues, regions, mission tech restrictions, scripted reinforcements/AI, expansion campaign support |
| Computer players | Existing land economy/attack planner continues passing its ten-minute regression | Naval/air forces and spell research/casting strategies; campaign AI scripts |

The table deliberately does not equate a working manual spell or a complete
catalog with full game parity. Existing findings about native menu/result
layout and untraced retail timing remain applicable.

### Native effects: indices and disproven frame-count assumption

`wartool.h` maps MAINDAT entries 324–351 to the following effects. Native GRP
headers, decoded by `w2_decode_grp`, establish these temporal frame counts:

| Entry | Effect | Frames | Stored facings |
|---|---|---:|---:|
| 324 | Lightning | 6 | 5 |
| 325 | Gryphon hammer | 3 | 5 |
| 326 | Dragon breath | 1 | 5 |
| 327 | Fireball | 1 | 5 |
| 328 | Flame shield | 6 | 1 |
| 329 | Blizzard | 4 | 1 |
| 330 | Death and decay | 8 | 1 |
| 331 | Big cannon | 4 | 5 |
| 332 | Exorcism | 6 | 1 |
| 333 | Healing | 6 | 1 |
| 334 | Touch of death / death coil | 6 | 5 |
| 335 | Rune | 4 | 1 |
| 336 | Whirlwind | 4 | 1 |
| 337 | Catapult rock | 3 | 5 |
| 338 | Ballista bolt | 1 | 5 |
| 339 | Arrow | 1 | 5 |
| 340 | Axe | 3 | 5 |
| 341 | Submarine missile | 1 | 5 |
| 342 | Turtle missile | 1 | 5 |
| 343 | Small fire | 6 | 1 |
| 344 | Big fire | 10 | 1 |
| 345 | Impact | 6 | 1 |
| 346 | Normal spell | 6 | 1 |
| 347 | Explosion | 16 | 1 |
| 348 | Small cannon | 3 | 5 |
| 349 | Cannon explosion | 4 | 1 |
| 350 | Cannon-tower explosion | 4 | 1 |
| 351 | Daemon fire | 3 | 5 |

**Disproven:** copying exported Wargus `Frames` blindly is safe for all
native effects. Its scripts specify ten frames for exorcism/healing/impact
and twenty for explosion, while the installed GRPs have 6/6/6/16. The
implementation uses native bounds and tests every entry; five authored
facings use the existing loader's mirrored rotation definitions. No PNG,
new renderer-native callback, or duplicate pixel storage is introduced.
MAINDAT GFU 323 supplies five 16x16 bloodlust/haste/slow/invisibility/armor
icons, in that order (`wartool.h`, `scripts/ui.lua`). These remain HUD-owned
images; world decorations use the reference offsets 0/16/16/32/48 plus the
sprite's (1,1) offset, scaled with the world tile size.

Each projectile, fire, rune, shield segment and vision marker is an ordinary
allocated `MT_W2_EFFECT` mobj in `thinkercap`. Its source is Doom's ordinary
`target` reference, its destination/subject is saved mobj data, and one
one-tic action advances it. Native unit IDs remain unchanged. No effect pool
or separate ticker owns effects. Shooter removal clears the borrowed source
pointer safely; a stored damage snapshot keeps an in-flight weapon harmful.

`missiles.lua` establishes speeds in pixels/cycle: arrows/axes 32, siege
rock/bolt 8, small cannon 22, most other moving shots 16. These are divided
by the native 32-pixel tile size at the planar movement boundary. Range-zero
shots hit the selected target at arrival; range-positive shots use footprint
distance and splash divisors from the table. `missile_pointotpointwithhit.cpp`
(the filename has that spelling) keeps lightning/blizzard/touch on frame
zero in flight, plays the hit frames on arrival, and deals damage at the
end. Bounce continuation is `(tile_width + tile_height) * 3 / 4`, or 1.5
tiles here. Exact parabolic trajectories remain unimplemented.

### Damage fire and repair

`scripts/missiles.lua` and `unit.cpp::HitUnit_Burning` establish the fire
thresholds: at least 75% HP has no fire; 50% through below 75% uses small
fire; below 50% uses big fire. Integer percent is HP*100/maxHP. The source
places fire at the building center minus one tile vertically; the engine
represents this with world z=1 so depth sorting remains tied to the building.
The animation rechecks its size/removal at cycle boundaries. Repeated hits
reuse the same fire mobj; healing or destruction ends it. Unfinished sites
are excluded.

`action_repair.cpp::RepairUnit` uses the **target's** RepairHp/RepairCosts and
the worker's player resources. Worker repair follows the authored seven
poses `{5,6,7,8,9,5,5}` and waits `{3,3,3,5,3,7,1}`, totaling 25 cycles.
The final pose applies four HP for the catalog's gold/wood/oil cost. Range,
ownership, depletion, destruction and command interruption are checked.
The final partial repair is still a paid cycle. Assistance to a building
under construction uses `ProgressHp(100 * RepairCycle)`: helpers accumulate
time spent working and contribute it at their animation boundary. This
advances the same tic counter as the primary builder and preserves damage
already taken. Stratagus's default `ResourcesMultiBuildersMultiplier=0`
(`unit.cpp`) makes this assistance free. Whichever worker finishes the
site releases its primary builder and restores its finished state once.
New build, harvest, repair, board and spell orders cancel incompatible jobs.

### Spell behavior

| Spell | Mana | Range | Implemented effect / reference duration in cycles |
|---|---:|---:|---|
| Holy vision | 70 | unlimited | 12-tile sight/detection revealer, TTL 25 |
| Healing | 6/HP | 6 | Bulk healing up to missing HP and available mana |
| Exorcism | 4/HP | 10 | Bulk damage to an undead unit |
| Eye of Kilrogg | 70 | 6 | Owned eye, TTL 765 |
| Bloodlust | 50 | 6 | Doubles basic and piercing damage before armor, 1000 |
| Runes | 200 | 10 | Five cross-shaped traps, 50 damage, TTL 2000 |
| Fireball | 100 | 8 | 20 damage, five bounce segments |
| Slow | 50 | 10 | Half movement speed / doubled state waits, 1000 |
| Flame shield | 50 | 6 | Five orbiting effects, one damage, TTL 600/607/614/621/628 |
| Invisibility | 200 | 6 | Hidden from opponents, ends on attack/cast, 2000 |
| Polymorph | 200 | 10 | Stable object becomes neutral critter; orders/buffs cleared |
| Blizzard | 25 | 12 | Repeating five fields with eleven delayed shards each |
| Death coil | 100 | 10 | Split 50 damage over nearby organic enemies, heal caster at impact |
| Haste | 50 | 6 | Double movement speed / halved state waits, cancels slow, 1000 |
| Raise dead | 50 | 6 | Repeating corpse consumption, owned skeleton TTL 3600 |
| Whirlwind | 100 | 12 | Wandering damage effect, TTL 800 |
| Unholy armor | 100 | 6 | Sacrifice half current HP, invulnerability 500; volatile units die |
| Death and decay | 25 | 12 | Repeating five fields with eleven delayed effects each |
| Demolish | 0 | 1 | 400 damage in footprint range three, self destruction, clears forest |

Costs, ranges and status durations come from `scripts/spells.lua`. Mana
regeneration follows `action/actions.cpp`; the previously documented native
initial 85 overrides Wargus's 84. `spell_adjustvital.cpp` confirms mana per
restored/damaged hit point: this is not six mana for a whole heal.
`spell_spawnmissile.cpp` selects death-coil enemies in a 5x5 area, nearest
the caster first, distributes a total 50 damage, and gives the remainder
to the final target. `missile_deathcoil.cpp` returns the missile's damage
amount to a surviving caster. `spell_summon.cpp` searches a 3x3 square for
non-building corpses; an initial circular/organic-only interpretation was
corrected. Corpse consumption and summon expiry use normal thinker removal;
unholy armor cannot make a temporary summon permanent.

Runes can hurt their owner as well as allies (`CanHitOwner=true`); they
check at Sleep=5. Flame shield uses `missile_flameshield.cpp`'s 36 authored
circle positions and one hit every eight TTL cycles, excluding its bearer.
Whirlwind uses the reference TTL damage and 100-cycle direction-change
conditions, though its exact pixel-center selection remains a parity gap.
Blizzard/decay use five fields, eleven shards, delays 16/8, and synchronous
0–9 damage rolls. Retail RNG and exact area sampling are still untraced.
Effects honor target domains and invulnerability; manually cast healing and
buffs can affect valid enemies, as the reference's cast conditions permit.

Native spell sound IDs are SFXDAT 98–114 (`wartool.h` / `sound.lua`), plus
existing fireball/explosion samples. Impact sounds use 64 (fireball), 67
(arrow), and 31 (explosion). The sound regression now verifies 202 decoded
samples and the unchanged 35 voice groups.

### Research, production, oil and transports

The paid research table now covers all 48 priced technologies in the pinned
human/orc upgrade tables. Free baseline spell permissions are available on
the corresponding caster; the 24 distinct technology bits coexist with the
existing numerical weapon/armor tiers. Research transforms living archers,
axethrowers, knights and ogres in place and converts newly produced ones,
preserving object addresses. Numerical combat modifiers include the exact
hero/demolition/attack-peasant apply-to lists from the reference, rather than
silently restricting a research to regular infantry.

Training checks the authored dependencies (including both smith and mill
for siege engines, and stables/mound plus smith for cavalry). Stratagus
`action_train.cpp` checks food **at completed-unit release**, not at queue
purchase: the paid queue waits for supply, without banking negative elapsed
time to release later units instantly. Unfinished farms do not supply food.
`stratagus.lua` sets a 200-mobile-unit limit and 100% train/research/upgrade
refunds; these are implemented. The existing full construction refund is a
separately documented retail choice, not silently changed to Wargus's 75%.

**Disproven and corrected:** the old catalog note that treats
`Costs.time` as seconds describes our engine, not the pinned Stratagus
conversion. `action_train.cpp`, `action_research.cpp` and
`action_upgradeto.cpp` advance their counters after `Wait=30/6` plus the next
execution cycle; `action_built.cpp` uses cost*600 and progress 100 per cycle
at speed factor 100. A baseline cost unit is therefore roughly six cycles,
not thirty. Construction now counts those cycles directly: the cost-100
farm takes exactly 600 unassisted tics, with the 25% stage at tic 150.
Training, research and upgrade costs convert to 200 milliseconds per cost
unit at 30 Hz. Their shared production clock still rounds each tick to
milliseconds; exact reference first-cycle/retry phase remains a gap.
The construction regression now uses siege attackers: the previous three
grunts do not overcome the corrected farm growth before it completes.
This is an intentional time-basis correction, not a combat damage change.

PUD UNIT types 86/87 (platforms), 92 (mine) and 93 (oil patch) all use
`data*2500` reserves (`pud.cpp` lines 324–326). Tankers have resource-2
capacity 100, resource/depot waits 100, and use the common hidden-entry
state path. Platforms can only replace a live oil patch at its 3x3 origin;
a land worker cannot build one and a tanker cannot build land structures.
The deposit slot/remaining amount stays level-owned while its source id
changes from patch to platform or back. Cancellation/destruction restores
a patch with its remaining oil, per `BuildingRules.ontop` ReplaceOnDie /
ReplaceOnBuild. Exhaustion removes the source without restoring oil.
Owned completed shipyards/refineries accept the cargo; a completed refinery
raises oil income to 125. The completed platform's builder begins gathering.

Wargus `MaxOnBoard=6` and `CanTransport={LandUnit,only}` establish capacity
and passenger domain. This implementation currently boards the owner's own
units. Passengers remain individually allocated mobjs with carrier IDs,
stop revealing independent sight, are hidden/non-colliding while aboard,
and die if the carrier disappears. Unloading checks walkable, unoccupied
cells adjacent to the ship. A blocked passenger stays aboard; no arbitrary
teleport to a distant free cell is used. Transport and cast command fields
are serialized/checksummed along with research and combat RNG. Old save
layouts are rejected by the existing engine size/version checks.

### Reproduction and verification

Run all tests with `SDL_VIDEODRIVER=dummy`:

```sh
make
make build/bin/tests/warcraft-2/test_features
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_features
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --screenshot /private/tmp/open-rts-warcraft-2.bmp
```

`test_features` checks fire thresholds and lifetime, paid repairs and
interruption, free construction assistance, delayed/surviving-shooter
projectiles, domain/detector rules,
research conversion/hero bonuses/cancellation, the 19 spell branches,
transport capacity/unloading/sinking, platform construction/restoration,
oil income, and all 28 native effect GRP frame counts. `test_save` checks
research, mana, buffs, cast/repair/carrier IDs and an in-flight projectile
alongside prior state. Catalog/research tests compare native unit metadata
and all priced reference research rows. HUD checks include the five native
16x16 status icons; sound tests decode the additional spell/impact samples.
The existing AI test runs ten simulated minutes. LAN-menu tests require
permission to bind local UDP sockets; their sandbox failure is independent
of the gameplay assertions and passes when socket access is allowed.

Verification on 2026-10-07: all 29 Warcraft II regression programs passed;
the ten-minute AI simulation made 24 purchases, launched four waves and
completed 13 harvest assignments. All five game binaries built, and the
Dark Colony/Dark Reign command regressions passed. AddressSanitizer and
UndefinedBehaviorSanitizer reported no errors in `test_features`. Headless
ALAMO smoke verification loaded 64 units, 2,798 resource vents, 372 terrain
tiles and 60 footman frames. Human/orc HUD captures and an in-game ALAMO
capture were visually checked. These checks cover the implementations
listed above, not the unimplemented features in the coverage matrix.

## Naval launch, coast and oil corrections (2026-10-08)

This is a comparison against the pinned Wargus and Stratagus sources plus
native asset decoding, not a new WAR2.EXE trace. The executable fingerprint
above is unchanged; the retail program was not executed. Source revisions:
Wargus `cde1a0718a0058cc651ecd56ff8149fc39f624e9`, Stratagus
`3d87c93f7fd8c0b62ee1be5df0a6d9efc72ca6cc`.

Native input SHA-256:

- `data/WAR2/CHANNEL.PUD`:
  `ae6bc5015d50225b096700049e0fd613611985775dc70759f3a2f96f15bd5389`.
- `data/WAR2/DATA/MAINDAT.WAR`:
  `791bae4480d564f017122a82c9481dabd952424151f2b5d20245793e654ad3bb`.

### Confirmed reference rules and reproduced defects

- Wargus `doc/pud-specs.txt`, section 14: SQM `0x0002` and `0x0082`
  mean coast; `0x0040` means water. **Disproven:** testing `0x80` first
  does not identify forest: it turns `0x0082` shoreline into harvestable
  trees, while `0x0002` becomes land. Coast now has a separate terrain
  class and creates no lumber deposits. `test_pud` compares every coast
  entry in CHANNEL against the loaded terrain and resource table.
  Its land/water counts are 3,857/3,609. SQM's shared forest/mountain
  encoding remains a separate classification limitation.
- Stratagus `src/unit/unittype.cpp::UpdateUnitStats`: normal naval units
  cannot enter coast or land; transports can enter water and coast.
  Transport movement now has its own terrain-speed row. Air can cross coast.
- `src/unit/build.cpp::HasAtLeastOneCoastTile` and `CanBuildHere`, together
  with the shore-building movement mask, require water/coast under a shore
  building, including at least one coast cell. **Disproven:** an entirely
  land footprint beside water is not the reference shipyard placement rule.
  Human/orc shipyards, foundries and refineries now use the coast rule.
  The shipyard/refinery `BuildingRules` in each faction's `units.lua` also
  require footprint distance greater than three from patches/platforms.
  Boundary, land-only, open-water-only, occupied and too-close sites are rejected.
- **Reproduced engine defect:** shared production used `L_IsWalkable`, the
  land-only blocked grid. The new naval fixture logged a tanker launched at
  `(8.5,8.5)` on land while rejecting `(13.5,5.5)` water with movement speed
  100. Production now tests the spawned unit's movement class through
  `L_MoveSpeed`. Ordinary allocated mobjs, ownership, collision occupancy
  and deferred removal remain on the existing Doom lifecycle.
- Wargus human/orc `anim.lua`: destroyers fire in frame 0, wait 119+1 cycles;
  battleship/juggernaught wait 127+102+1. Their rows 1 and 2 (native operands
  5 and 10) are sinking poses, with waits 50 and 50+1. **Disproven:** these
  rows are surface-ship attack art. Both factions now fire using frame 0
  and sink through those two poses. Submarine/turtle attack poses are
  1,2,2,1,0, with waits 10,25,25,25,29+1 and the projectile at the third
  pose. They use otherwise unused death-state slots for the recovery poses.
  This corrects the reference pose/timing sequence; it does not claim exact
  retail movement speed, bobbing or side-attack turning.

### Native oil and construction presentation

Wargus `wartool.h` maps empty tankers to MAINDAT 59/60 and loaded tankers to
126/127. Each loaded GRP has three logical rows and five stored facings
(decoded into eight rotations). Carrying tankers now use that shared native
sheet for standing/travel, returning to the empty sheet after unloading.
There are no generated or PNG runtime assets.

`anim.lua::animations-oil-platform` uses frame 0 while idle and frame 2 when
`ResourceActive >= 1`. A five-tic state action now selects the matching pose
by checking live mining tankers against the platform's level-owned vent.
Construction and pumping are distinct states; unfinished platforms reject
harvest orders. Wargus faction `constructions.lua` chooses construction
frames 0/1 at 0/25%, then the building's main frame 1 at 50%.

The native construction entries now loaded for both factions are:

| Kind | Summer/wasteland | Winter | Swamp |
|---|---|---|---|
| Shipyard | 253/254 | 263/264 | 253/254 |
| Oil well | 255/256 summer, 271/272 wasteland | 265/266 | 271/272 |
| Refinery | 257/258 | 267/268 | 257/258 |
| Foundry | 259/260 | 269/270 | 259/260 |

**Confirmed asset correction:** entry 263, the winter human shipyard site,
has three frames; the other listed construction entries have two. Requiring
exactly two frames was an invalid test assumption. Both authored construction
stages exist and the extra native frame is retained. Platforms have three
frames in all four loaded eras. Shore buildings now leave water rubble,
matching their Wargus `Corpse` definitions even though their domain is land.
The visual contact sheet also shows the existing swamp platform art fallback
has blue water whereas its wasteland construction sheet has dark water.
That fallback is preserved; no palette compensation was introduced.

### Verification and remaining limits

`test_naval` exercises both factions' paid launch, water-only tanker movement,
platform construction and automatic gathering, pumping/loaded poses, the
100-unit cargo cycle, unfinished/completed refinery bonuses, final partial
cargo and depletion reopening the footprint. It trains transports,
destroyers, capital ships and submarines, checks oil spending, hits enemy
ships, and checks sinking. Its coast fixture constructs an actual shipyard
from a land worker and boards/unloads a transport at the coast. Existing
`test_features` checks destruction/cancellation restores the patch and
remaining reserves, and sinking kills passengers.

Reproduce with:

```sh
make -s build/bin/tests/warcraft-2/test_naval build/bin/tests/warcraft-2/test_pud
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_naval /private/tmp/war2-naval.bmp
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_pud
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 data/WAR2 CHANNEL.PUD --screenshot /private/tmp/war2-channel.bmp
```

The optional contact sheet has eight rows (summer, winter, wasteland, swamp;
human then orc), and six columns (empty, loaded, construction 0, construction
1, idle, pumping). All four eras' construction/carrier assets are decoded
and checked even without a screenshot path. This and the CHANNEL gameplay
capture were visually inspected. Temporary investigation logging was removed.
The new state-table size makes older saves fail the existing signature check;
new saves use the existing serialization without a parallel oil owner.

This supersedes the prior audit's loaded-tanker, platform-pumping and native
naval-construction-art gaps. Naval AI economy, automatic inland-click landing
selection, exact rectangular ship collision/pathing and full DOS retail
movement/animation cadence remain unverified or unimplemented. Wargus source
behavior is not presented as independently verified DOS executable behavior.

Final verification: all 30 Warcraft II regression programs passed (the two
LAN-menu programs require local sockets outside the sandbox). `make` built
all five game binaries. Dark Reign/7th Legion production regressions and
Dark Colony's native Barracks release regression passed. ALAMO and CHANNEL
headless checks passed with 64/17 units and 2,798/1,394 resource vents.

## Five original Tides of Darkness heroes (2026-10-08)

The original game already includes Cho'gall, Lothar, Gul'dan, Uther and
Zul'jin; they are not expansion-only units. The native PUD IDs and existing
base-game archive mappings are:

| Hero | PUD ID | Wargus identifier | MAINDAT GRP | Logical frames |
|---|---|---|---|---|
| Cho'gall | 0x31 | double-head | 52 | 14 |
| Lothar | 0x32 | wise-man | 51 | 14 |
| Gul'dan | 0x33 | ice-bringer | 58 | 13 |
| Uther | 0x34 | man-of-light | 51 | 14 |
| Zul'jin | 0x35 | sharp-axe | 54 | 12 |

**Confirmed native asset facts:** all five mappings decode from the installed
base-game `DATA/MAINDAT.WAR`, SHA-256
`791bae4480d564f017122a82c9481dabd952424151f2b5d20245793e654ad3bb`.
Each logical frame exposes eight directions from five stored views. The
native-art contact sheet was visually checked for standing, walking, attack
and death poses. Existing portraits, voice mappings and hero roster records
were already present; no replacement art or trainable hero products were added.

**Confirmed Wargus reference behavior:** the pinned `doc/pud-specs.txt` unit
appendix identifies the five consecutive PUD slots. Faction `units.lua`,
`buttons.lua`, `anim.lua` and `spells.lua` establish their stats, abilities
and sequences. Cho'gall starts with 85 mana and can use Eye of Kilrogg,
Bloodlust and Runes without research. Uther and Gul'dan also start with 85
mana but retain the ordinary spell research gates. Lothar and Zul'jin have
no mana or spells. These rules already existed and are now exercised through
actual movement and spell commands, research and projectile impacts.

**Disproven implementation assumption:** native frame count alone cannot
select a hero's attack/death sequence. Gul'dan's 13-frame death-knight sheet
was being treated as generic melee, with the wrong strike and death rows.
Zul'jin inherited the melee recovery time instead of the axe-thrower sequence.
Temporary logging also showed Cho'gall restarting at tic 24 because the final
one-tic wait was omitted. The logging was removed after reproduction.

The corrected logical-frame schedules use the ordinary state table:

- Cho'gall, Lothar and Uther: frames 5/6/7 for three tics each, frame 8 for
  five, frame 0 for eleven (10+1): 25 tics total.
- Gul'dan: frames 5/6 for five tics each, frame 7 for seven, frame 8 for five,
  then frame 0 for eighteen (17+1): 40 tics. Death uses frames 9/10/11 for
  five each, then frame 12 for six (5+1), before removal.
- Zul'jin: frames 5/6/7 for three tics each, frame 8 for twelve, then frame 0
  for fifty-three (52+1): 74 tics total.

The projectile families select the death-knight and axe-thrower rules, so
their ordinary units share the corrections. Death knights need only two
death states; their unused third slot holds the final attack recovery pose.
State-table size is unchanged. State entry actions, next-state transitions
and deferred removal retain the lifecycle in `reference/DOOM/p_mobj.c`.
These timings reproduce Wargus source waits, not independently measured DOS
retail cadence. No original executable was run or newly disassembled.
Campaign-specific rescue/victory triggers and initial mission research are
outside this unit-level verification.

Reproduce with:

```sh
make -s build/bin/tests/warcraft-2/test_heroes
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_heroes /private/tmp/war2-heroes.bmp
env SDL_VIDEODRIVER=dummy make test-warcraft-2
```

`test_heroes` checks all five native-format PUD records, selection/render/
combat traits, native GRPs and directions, movement commands, every attack
frame and wait, melee/projectile damage, death, mana, spell availability,
casting and research bonuses. Optional contact-sheet rows follow the table
above; columns are stand, walk, windup, strike, death 9 and death 11.
All 31 Warcraft II regression programs passed, including naval/oil tests
and exact native-unit spawning for all 28 base campaign maps.
`make` built all game binaries without warnings; the ALAMO headless smoke
check passed with 64 units and 2,798 resource vents.

## Shared placement preview reference (2026-10-08)

This work examined reference source and the user's screenshot, not the retail
executable. The screenshot `Screenshot 2026-10-08 at 07.59.53.jpg` shows native
building artwork under a translucent green footprint during "Select Location".
It does not establish whether other units may overlap a site.

**Confirmed reference behavior:** Stratagus `src/video/cursor.cpp`,
`DrawBuildingCursor` (revision `3d87c93f7fd8c0b62ee1be5df0a6d9efc72ca6cc`),
snaps to the top-left tile, draws the type's StillFrame and player colors,
clips to the viewport, then marks each footprint cell green/red at opacity
95/255. Whole-site restrictions use CanBuildHere; cell checks use the movement
mask and ignore the selected builder. Warcraft 2000 (`mapa.cpp`, revision
`4d12ad3e62ba03c59b2dbec2a989f58d744018ee`) draws the building at a snapped
32-pixel position (16 when zoomed), and applies RedBar/WhiteBar stippling
according to CheckGold, ManualFogCheck and CheckBuilding (build-mode sites
around lines 1258, 1741 and 2162; stipple helpers around 174 and 224).

The requested engine feature follows the Stratagus presentation: native art
and a per-cell translucent green/red overlay. A global-only restriction makes
an otherwise clear footprint entirely red. It reuses W2_CanPlace, preserving
existing land/shore/oil-patch and mine-distance rules. Ground mobiles block a
cell, the builder and flying units do not. Previewing has no simulation side
effects. Right click/Escape, selection loss and leaving placement remove it;
sidebar hover hides it, and rendering is clipped to the world view. Fog and
resource restrictions have not been added to W2_CanPlace by this change.

Reproduce with `env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_hud`;
`OPEN_RTS_PREVIEW_BMP=/private/tmp/war2-preview.bmp` saves the native preview.
The test checks distinct valid/blocked tint pixels and an unchanged simulation
checksum, then executes the existing worker construction flow.

## Post-game destination (2026-10-08)

This corrects the earlier result-scene note that Continue "queues mission
two or a restart/return." A finished custom game does not reload the map.
Retail was not executed. Addresses are code VAs in the unchanged inner LE
image `reverse/war2-exe-r2ghidra/war2-inner.mz`. There is no replay prompt
anywhere in this state machine. Wargus `scripts/menus/results.lua` adds
"Save Replay"; that button is Stratagus-only and is not copied.

**Confirmed: acknowledgement, then the score scene.** Victory opener
`0x46874` returns immediately, with state word `0x8fe18` set to 6, when
byte `0x8127a` is nonzero. Otherwise it loads dialog 3057 (`0xbf1`) and
sets state 6 when the modal result is `-2` (Victory) or `1` (Save, unless
dword `0xa7e34` is `-3`). Defeat opener `0x469b4` sets state 7 before the
dialog. The same network byte skips dialog 3058 (`0xbf2`); the state is
already 7, and the modal result is not inspected. Score opener `0x48318`
still selects scenes 3059–3062. Its handler `0x4822c` treats a control id
`<= 0` as Continue: Continue is `-2`, and that path calls `0x48078` and
closes the scene. Control id 1 does not. Escape on the score scene is the
same close. The body of `0x48078` was not re-read.

**Confirmed: where Continue goes.** The main loop is `0x29840`. State 6
calls `0x29794(1)` and state 7 calls `0x29794(0)`. `0x29794` shows the
score scene unless byte `0x8196f` bit `0x20` is set. No writer of that bit
was found; the engine leaves it unset, so the score scene is shown.

- Byte `0x8127a` (network) or byte `0x80331` (custom scenario) sends both
  a win and a loss to state 4. Neither counter is incremented.
- A campaign victory compares word `0x80004` with byte `0x8032f` + 1218.
  Equal selects state 9. Otherwise it selects state 5. Both campaign-victory
  arms then add 2 to words `0x80326` and `0x80004`.
- A campaign defeat calls `0x34668` and selects state 5. The counters stay
  put. `0x34668` only copies dword `0x80812` to `0x80602`, and only when
  the game is not network, not custom, and the state word is 7.

State 5 stores 3 and returns to the loop. State 3 is `0x296c8`: unless
byte `0x8196f` bit `0x20`, byte `0x8127a`, byte `0x81f55`, or byte
`0x80331` is set, it calls `0x29dcc` and then briefing `0x4c364`. State 9
calls `0x21a48` and then stores state 4. State 4 is `0x4069c`. It clears
byte `0x80331`. While the state word remains 4 it calls `0x1201c` when
byte `0x8127a` is set, and otherwise calls `0x4ccc4`, which loads main
menu 3041.

`0x1201c`, while byte `0xa71b5` is clear, loads dialog 3075 (`0xc03`).
The modal result is left in `eax`. Result 4 clears byte `0x8127a`, sets
byte `0xa71b5` to 1, and returns. The state-4 loop then sees the network
byte clear and calls `0x4ccc4`. Other 3075 results stay inside `0x1201c`.
Which on-screen control produces result 4 was not mapped. Byte `0x81f55`
was not identified.

**Inferred.** Fourteen campaign maps per race and a counter step of 2 make
`word 0x80004 == byte 0x8032f + 1218` the last mission of that race. The
initializer of `0x80004` was not re-traced, so the engine keeps its
existing mission index and treats mission 14 as last. The two-row scene
3059 is still the only score scene the engine loads.

**Engine adaptation, distinct from the executable.** Retail `0x46048`
sets state 7 at once when `0x45fc8` returns 0 for the local slot in byte
`0x8032c` (unless byte `0x8196d` bit 1 is set). Byte `0x8196c` bit `0x80`
also forces state 7. The rest of `0x46048` walks eight slots and the
16-byte table at `0x804ba`; that table was not fully traced. Lockstep
cannot drop one machine and keep the others simulating. A network match
therefore stays up on every machine until fewer than two person or
computer sides still have a unit. Each machine then shows victory when
the local player is one of the survivors, and defeat otherwise. Nobody
left alive is a defeat for every machine. A two-player game ends when one
side is gone, which is the retail moment. A free-for-all waits until one
side remains. Single-player local defeat is still immediate. The score
scene stays up while a network game keeps simulating. The first Continue
quits that session, so the other machines take the existing network-error
path back to the title. They can open Multiplayer again from there.

**Implementation.** Single-player still shows 3057 or 3058, then 3059.
Network games skip the acknowledgement. Continue then does one of:

- campaign win before mission 14: the next mission's briefing, then that
  map. The chapter map `0x29dcc` is not implemented.
- campaign loss, including mission 14: the same mission's briefing, then
  that map. The mission index does not advance.
- campaign win on mission 14: the title. The ending `0x21a48` is not
  implemented: the only evidence is that state 9 calls it and then enters
  state 4, and its body was not read, so no ending is invented.
- custom or skirmish win or loss, including ALAMO: the title. This
  replaces the old defeat reload.
- network win or loss: the finished session is torn down and the TCP
  create/join page opens. That page is dialog 3075 in this build.
  Previous Menu there returns to the title, which is the result-4 exit.
  There is no replay of the match.

Campaign missions 2–14 still have no win condition, so a win cannot be
reached on those maps. Losing every owned unit still opens the defeat
path. The in-game End Mission dialog 3046 is a different path and was
not changed: it restarts, reloads a custom map, or leaves, and it does
not show the score scene.

```sh
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_menu
```

## Runtime identifier audit (2026-10-08)

This is a C implementation and pinned reference-source audit, not a new
WAR2.EXE trace. The executable/native archive fingerprints above are unchanged;
the retail program was not executed. Reference revision remains Wargus
`cde1a0718a0058cc651ecd56ff8149fc39f624e9`.

- **Confirmed source provenance:** `scripts/{human,orc}/units.lua::Missile`
  supplies names such as `missile-none`, `missile-arrow` and
  `missile-touch-of-death`; `CanCastSpell` supplies the spell names previously
  retained in the C unit rosters. These are Wargus script identifiers, not
  identifiers read from native PUD UNIT records or MAINDAT GRPs. The C runtime
  loads neither Lua nor the reference catalog; optional regression tests parse
  the pinned source as an independent audit.
- **Confirmed implementation change:** all 100 defined C unit records now
  store `w2_effect_id_t` projectile IDs. `W2_FX_NONE` preserves the melee/no-shot
  case. Existing effect IDs remain 0..27, with their current MAINDAT entry
  mapping `324 + id`; lightning remains ID zero. Firing indexes the effect
  directly, and death-knight, axe-thrower and large-cannon attack timing selects
  the same families by ID. No asset pixels, native indices or waits changed.
- **Preserved limitation:** `scripts/missiles.lua::missile-critter-explosion`
  is a distinct Wargus definition sharing `missiles/explosion.png`. Our old
  string scan found no corresponding runtime effect. Its catalog-only enum
  value remains outside the decoded effect range, so requesting it still
  produces neither a shot nor a fallback melee hit. This audit does not infer
  a native critter death effect or add a guessed sprite/timing alias; retail
  behavior remains **unknown**.
- **Confirmed additional unnecessary lookup:** runtime unit sprite loading
  scanned names to rediscover PUD types already present in `mobj_t.type_id`.
  It now uses that type and the canonical catalog name for the existing shared
  sprite cache. Name-to-type lookup remains at the external sprite-name input.
  Research command formatting now selects catalog-derived labels by numeric
  product class and upgrade range, rather than an `upgrade-` label prefix.
  Explicitly authored labels retain their spelling and case. Research ownership,
  prerequisites and completion already use enum IDs.
- **Remaining text fields:** unit/effect names serve the shared sprite cache,
  diagnostics and source audit; spell names serve the optional source audit;
  upgrade names also supply display labels. Display strings, archive chunk
  tags and file paths remain text. None dispatches spell/projectile/research
  gameplay by string identity.

Reproduce the catalog mapping, effect-zero/no-projectile cases, projectile
impacts, attack/death rows, hero casting, sprite loading and HUD checks with:

```sh
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
```

Verification passed for the 100-definition reference audit, combat, gameplay
effects, heroes, movement, research, HUD and save tests. The ALAMO smoke check
still reports 372 terrain tiles and 60 footman frames; its BMP is byte-identical
to the unchanged baseline capture. The menu, shared-nav and shared-net-menu
failures previously reproduced on unchanged source remain separate limitations.

## Finish the runtime identifier audit (2026-10-09)

This extends the 2026-10-08 C implementation audit, without new WAR2.EXE or
native-asset analysis. The previously recorded fingerprints and Wargus source
revision remain applicable.

The remaining 19 Wargus spell-name strings existed only to let the optional
catalog test match CanCastSpell rows. They now live in that test, indexed by
W2_SPELL_*; w2_spell_t retains its display label and gameplay fields only.
Likewise, the 48 upgrade script names now live in the optional research audit.
w2_upgrade_t owns a display label rather than a script identifier. The command
bar uses that label directly, deleting its temporary per-slot label buffers and
the numeric-range branch formerly needed to format script names. Explicit
labels reproduce the previous visible wording, including the independently
authored sword/axe tooltips.

This supersedes the earlier statement that spell reference names and upgrade
script names remain in runtime definitions. Spell ownership, projectile choice,
research ownership and production completion use enum IDs. Effect/unit names
still meet the shared sprite-cache interface; filenames, displayed text,
native file tags and the CLI sprite-name input remain text. This audit found
no remaining Wargus name-based gameplay dispatch.

Verification: warning-free build, 100-definition catalog audit, all 48 upgrade
source rows, spell/combat/hero/HUD/save tests and headless ALAMO smoke check pass.
The in-game BMP is byte-identical to the pre-refactor baseline.
The complete Warcraft II suite retains the previously reproduced menu, shared
navigation and network-menu failures. Run:

```sh
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --check
```

## Multiplayer integration audit (2026-10-09)

This is an engine integration check, not a new executable finding. The native
Warcraft II menus already use the common Dark Colony-derived session code.
`tests/warcraft-2/test_multiplayer.c` now drives two processes through those
menus: choose a built-in PUD and two players, advertise its title, discover
and join it, select Orc/Human, toggle readiness, exchange chat, synchronize
the host's 120% speed and launch. Both peers load the selected native PUD;
its remapped OWNR seats are human-controlled (5), SIDE values are 1/0, the
view player matches the network console player, and both seats own units.
The existing menu cancellation and shared network-menu tests also pass.

The full Warcraft II suite reports 32/33 executables passing. The remaining
pre-existing `tests/shared/test_nav.c` crowd test leaves 11/12 units arrived:
temporary gated diagnostics locate unit 9 at (23.930603,12.605881), beside
the synthetic wall/door at x=24. This is a shared movement issue, independent
of lobby options; diagnostics were removed and the failure was not hidden.
An earlier sandbox run also failed menu socket checks; rerunning with local
network permission resolves those failures. Reproduce with:

```sh
env SDL_VIDEODRIVER=dummy make test-warcraft-2
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_multiplayer
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_nav
```

## Result statistics (engine adaptation)

The native score scene records carry only static headings; every runtime
value is filled by the engine (`open_stats` in `m_menu.c`, counters in
`p_stats.c`). The rules are Stratagus/Wargus
(`reference/wargus/scripts/menus/results.lua`, `reference/stratagus/src/unit/unit.cpp`),
not decoded from WAR2.EXE.

- Scene: 3059, 3060, 3061 or 3062 for at most 2/4/6/more participants,
  matching the static selector at `0x48318` (participant byte inferred, here
  the person and computer slots of the map). Row `p` has its name in control
  `4+p` and statistic column `c` (units, buildings, gold, lumber, oil, kills,
  razings, the headings 71-77) in control `12+8c+p`. Control 1 is the outcome,
  2 the rank and 3 the score. Scene 3062 has no Continue record, so the
  engine borrows the one from 3059.
- Counters (`level.w2_tally[8]`, in the lockstep checksum and in saved games
  through the game extra block): units and buildings count when produced or
  finished (walls and neutrals excluded; map-start units are not counted);
  gold, lumber and oil count as banked after the income percentage; a kill
  credits the killer's player (not the owner, no credit without a killer) with
  `kills` or, for a structure, `razings`, and adds the victim type's Points
  (`.points`, from Wargus unit definitions).
- Score is the sum of those Points, plus 500 on the local player's victory.
  Campaign missions add the best victory score of each earlier mission of
  that race, kept for the session only (Wargus persists them). Rank is the
  Wargus table (Servant..Designer, Slave..Designer): the highest floor the
  score strictly exceeds (0, 2000, 5000, 8000, 18000, ... 280000). Rank and
  player-row names are English engine strings, "Human - You", "Orc - Enemy".
- Not done: retail strings for ranks and names, the animated count-up, the
  Save Replay button, and the mission 14 ending (`0x21a48`).

```sh
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_stats
```

## Network signatures for archive scenarios (2026-12-14)

Confirmed in the port with the Russian data set. No retail executable was
examined. The third built-in multiplayer scenario, «Битвы на мостах», names
MAINDAT entry 222 as `scenario-222.pud`. Its DESC is `Bridge to bridge combat`.
The extracted file has 121902 bytes and SHA-256
`1b128b333d73c5517747d1ac2f08f81cfbc59506e1ae54c09cab3e39c4f16514`.

The loader extracts the PUD to each player's user directory and records
that file in `level.map_path`. The driver previously reopened the logical
name under the data root for the network signature. That open returned
ENOENT even when both extracted files matched. Keep the logical name in
the session and read the loaded file for the signature. A changed PUD on
one peer still triggers a setup mismatch.

Run these commands in two terminals with different writable user directories.
Both peers reached tic 120 with consistency `26758a3c` in this data set.

```sh
env SDL_VIDEODRIVER=dummy OPEN_RTS_USER_DIR="$(mktemp -d)" build/bin/warcraft-2 --nosound --host --players 2 --map scenario-222.pud --net-check 120
env SDL_VIDEODRIVER=dummy OPEN_RTS_USER_DIR="$(mktemp -d)" build/bin/warcraft-2 --nosound --join 127.0.0.1 --net-check 120
```

## CD 2X 1.3 training and release (2026-12-15)

The supplied WAR2ENG and WAR2RUS copies share SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
Addresses in this section use the supplied Ghidra export with LE code at
0x10000 and data at 0x80000. The older address map differs.

**Confirmed.** 0x1a52c dispatches through 0x8133c before charging the
three resources at 0x1a5bb. Slot zero is 0x19f94. For PUD types below 58,
it requires 0x90280[owner] > 0x90640[owner] - 0x90480[owner]. These are
word arrays. The type counters at 0x819c4 identify the subtracted group
as skeletons, daemons and critters. The callbacks at 0x81d34 select
0x206c8 for 58/59 (+4) and 0x20740 for 74/75/88–91 (+1). Failure returns
message 0x1b6 via 0x3e360. 0x3f36e loads resource 4001 and 0x5c4cc converts
one-based message IDs to indices. Both CD sets have the food message at
index 437. Gold, lumber and oil follow. The Russian first Human mission in
DOSBox under Wine charged 400 gold on accepting a worker, from 1000 to 600.

**Disproven.** Paid units must wait forever for a farm at completion.
At 0x1a4ef the repeated check's return value is discarded before calling
the second table (0x8134c). The unit handler 0x1a124 calls 0x44274 and
refunds on failed placement (0x1a1c9). Some instructions are in the
export's unassigned listing. Check the disassembly and relocated tables.
The early open-rts queue reserved food across all producers. The later
[reference rules](#production-and-campaign-reference-rules-2026-12-16)
change this behavior. A failed placement refunds at the next delivery check.

Run `test_research` and `test_match --full` with SDL_VIDEODRIVER=dummy
from a working directory containing data/WAR2. The former covers unfinished
farms, loss of a farm, shared supply, cancellation and a sealed exit. The
latter uses two UDP peers, real training durations and per-tic comparisons.

## Direction changes on straight segments (2026-12-15)

**Confirmed in open-rts.** The move from (4.5, 4.5) to (24.5, 12.5)
on a clear field alternated east, southeast, east on tics 16–18. Snapping
each displacement to octants changed the remaining slope every tic.
Keep fixed-point steering and face along the route. The GRP renderer
already quantizes the heading to eight facings. In the 450-tic crossing
test one walker went from 43 immediate reversals of facing to zero.
Crowded units can still turn to follow a new waypoint. Retail path geometry
and speed equivalence remain unverified. Run test_movement and
PRINT_SIM_HASH=1 test_determinism_fixed. The new position/angle hash on
x86-64 is 88ee8e1d and consistency is 071ece69.

## CD field check and open-ground turns (2026-12-15)

**Confirmed by playback of the same 2X 1.3 image.** In WAR2RUS under the
disc's DOSBox 0.74 in Wine, start the first Human mission. Order one more
worker and let it emerge. Ordering another leaves gold at 600 and displays
the build-more-farms warning. The earlier order costs 400. The production
panel substitutes the training label and portrait for the hall's income.

A worker walking northeast on the snowfield at the initial game speed
(speed=6, 40,000 DOSBox cycles) moved the top-left pixel of its selection
box from (400,304) through (432,272), (478,226), (499,208), (510,208)
to (528,208). The 96-pixel diagonal component finished before the final
32-pixel horizontal component. Roughly 1.4 seconds elapsed in this capture.
This single measurement does not establish a general speed conversion.
For unobstructed land routes between cell centres, preserve that turn
when both segments fit. The shared planner still handles irregular paths
and local avoidance. Test all eight off-axis variants with test_movement.
The elapsed time on every speed setting, naval turning and crowded paths
remain unverified against the CD.

## CD campaign dispatch, restrictions and rescues (2026-12-15)

The following addresses use the same CD 2X SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
Check the relocated data in linear/obj2.bin at address minus 0x80000.
For code without a recovered function use the full assembly listing.

**Confirmed.** Index 0..51 alternates Human and Orc. The map IDs
0x4a8..0x4c3 and 0x5a6..0x5bd map to entries 192..219 and 446..469.
0x22948 reads the objective and escort requirement as the low word
of four-byte records at 0x8202c and 0x820fc. The dispatcher at 0x48d4c
chooses the handler in 0x981a0. 0x49254 and 0x4939c are the successful
and failed result paths. The generic handler 0x47c08 tests elimination
with flag 0x100 and escort counts with 0x200. The counter table at
0x819c4 maps native PUD IDs to word arrays indexed by player.

0x2c44d loads three 32-bit masks per index from 0x821cc, 0x8229c and
0x8236c into 0x80008, 0x80108 and 0x80088 per player. Unit pairs share
predicates. Compare 0x3a6f8 (workers), 0x3a7b0 (infantry), 0x3a914
(tankers), the building table at 0x848f8 and the final 52 dwords in
a CD UGRD section. The opening unit mask 0x04030003 enables workers,
infantry, farms, barracks and halls. The campaign UI and issued orders
share these restrictions. Custom PUD ALOW rules remain separate. The
existing ALOW interpretation is still unverified.

0x4493c increments the receiving player's transfer counter and re-registers
the unit. 0x44af0 checks the town attribute before transferring remaining
units. The circle handler at 0x218e2 consumes an eligible arrival and
increments 0x802e2. Hero requirements carry bit 0x1000. Map 194 includes
friendly archers in addition to the six prisoners in slot 6. 210 uses eight
ordinary PUD type 2 peasants in slot 4. Checking only attack peasants
made the mission impossible. Orc 8's 0x47f8c requires a surviving captured
runestone and the loss of the opposing castle. Destroying the runestone
loses the objective.

**Expansion dispatch.** The following rows identify the branch selected
for each PUD pair. The generic handler is shared by several missions.
STRDAT 54 and actual PUD slots were checked against the predicates.

| Episode | Human handler and objective | Orc handler and objective |
| --- | --- | --- |
| 1 | 48590, three heroes to circle | 480b4, Grom survives, enemy death knights and temple gone |
| 2 | 48640, Danath and elimination | 4814c, Dentarg and Kargath and elimination |
| 3 | 486cc, clear strongholds and fortresses then escort Turalyon | 47c08, elimination |
| 4 | 487b0, castle and clear active enemies except slot 7 | 481c4, Teron and elimination |
| 5 | 48808, three shipyards and no opposing yards | 48234, secure the dragon roost and dragons |
| 6 | 48858, clear slot 4 then escort two heroes | 481c4, Teron and elimination |
| 7 | 48988, Deathwing, lair and three surviving heroes | 4828c, five yards and no enemy fleet or yards |
| 8 | 47c08, elimination | 47c08, elimination |
| 9 | 48a80, slot 5 fortress and slot 4 stones | 4833c, the daemon in slot 1 |
| 10 | 48ac0, survive siege | 48384, rescue mage, clear enemies and reach circle |
| 11 | 48bdc, three heroes and elimination | 48448, eliminate slot 3 |
| 12 | 48c88, Khadgar survives and portal falls | 484e8, capture portal and eliminate opponents |

0x48a4c assigns 400 HP to the stones. 0x48b64 compares enemy gold
to 400. The Human siege handler scans for four hero types even though
five are present on the map. 0x48cf0 checks the neutral portal counter.

**Adaptations and remaining uncertainty.** The engine uses footprint contact,
stable IDs and saved escort bits in place of DOS object flags. Per-type
restrictions apply to the campaign player. The CD program comparison below
describes the computer. The siege check considers surviving enemy slots, portal
capture uses adjacent friendly units, and the final Human mission enforces
the Khadgar-only objective given in STRDAT. Exact CD eligibility, timing,
scripted alliances and campaign AI have not all been traced. Run
`test_campaign data/WAR2 --soak`, `test_obj_human` and `test_orc_objectives`.
See WAR2_PORTAL.md for the difference between playable and staged checks.

## CD panel strings, results and multiplayer (2026-12-15)

**Confirmed.** In the same CD 2X banks, resource 4001 uses zero-based
index PUD type + 1 for unit names. Its one-based IDs 411–421 cover the
stat labels, 422–425 the production verbs and 427–434 the resource and
progress labels. REZDAT has 104 records, including non-dialog entries
91, 93, 94 and 96–103. Scene 3043 has eight records and the race buttons
follow a static title. Scene 3089 uses text table 4063 and root y=50.
The widget sheets have 53 lumps and the icon sheets 196.
Check test_ui_scenes, test_pud, test_hud and test_menu on the supplied data.

**Disproven.** STRDAT 21 index 1 is the defeat caption. It is the OK
button of the defeat dialog. On the result screen use table 59 indices
39/40 for defeat/victory and 2 times rank plus race for titles. Table
40 indices 29–33 describe the factions and local/enemy/allied players.
The score formula still follows the engine's existing rules.

**Engine behaviour.** An exit on the surrender button alone left the host
playing after its opponent returned to the title. A Warcraft-specific
TC_SUBMIT action now retires the issuing seat on the same simulation tic.
Use matching engine versions. This does not turn a connection loss into
surrender. In two mcview instances (Linux and Windows in Wine), EARS.PUD
gave both sides a worker, accepted moves and showed complementary outcomes.
On ARENA.PUD each player with 3/1 food retained 2,000 gold and saw the
localized food warning. Run native test_match --full and test_match --opening
for the UDP equivalents. The second uses HOURGLAS.PUD with medium stock,
including hall, barracks and farm construction, rejected purchases, both
training paths, movement, surrender and a digest over every simulation tic.

## CD 2X 1.3 simulation comparisons (2026-12-16)

The DOS image used here has SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
The supplied English and Russian MAINDAT archives have different hashes
([archive identification](WAR2_PORTAL.md)). Three decoded entries used
here were byte-identical across the two installations.

| Entry | Bytes | SHA-256 | Use |
| --- | ---: | --- | --- |
| 1 | 780 | `3bf231d1a79bf1347dfe9f3a7d8b90c664d87df7a6a7f9a0194f2d5722274667` | Upgrade defaults |
| 277 | 22377 | `407811faadc7bc9093b74a37fa92dd574223e6ad68e0a6bf2823f307fccfe911` | AIPL programs |
| 472 | 5948 | `4d301ad842d4cdb784de8ab1ac0d130eda49fa75f887618f33bf9c64bab718c1` | Unit defaults |

The two differential tests use measurements from the original x86
routines, executed under qemu-i386 with the relocated code at 0x10000,
data at 0x80000, BSS through 0xac43f and a freestanding caller. Only the
digests are checked in. The engine executes C code and reads the player's
data archives. It needs no emulator, Wine or DOS executable.

### Unit records, combat and sight

**Confirmed.** 0x2c4b7 selects 1472 and 1001 independently when UDTA
or UGRD requests defaults. Their records omit the PUD's leading u16.
The descriptor pairs at 0x88980 give the destination and length for
each unit array. Of particular interest are the two reaction ranges
(0x992f0, 0x99214), target priority (0x99282), repair priority (0x99516),
and target mask (0x994a8). A guard tower has target priority 40 and
repair priority 50. 0x2be72 converts the low byte of a mine, oil patch
or platform record to lots of 2,500 and substitutes 120 for zero.

0x1889c scores candidates using priority minus the integer square of
distance divided by four, with a minimum score of one. Armed opponents
receive 0x10000 outside reach, 0x20000 in reach or 0x30000 in reach for
flyers and submarines. 0x18a50 can search farther than attack range.
Footmen have a reaction range of four for people and six for computers.
Engine visibility and pathfinding still govern the resulting pursuit.

0x21050, 0x21134 and 0x211f8 return basic damage, piercing damage and
armor. The upgrade increments at 0x81f5c give +2 basic for melee, +15
for siege and +5 for ships. Bows and thrown axes gain +1 piercing.
Marksmanship transfers a ranger's basic damage to piercing. Bloodlust
doubles both components before armor. 0x21260 uses
`total = max(0, basic - armor) + piercing`. Zero consumes no roll.
For positive totals let `half = (total + 1) / 2` with integer division.
The result is `min(255, half + roll % (half + 1))`. The top of this
interval can exceed an odd total by one. The 0x59afc generator advances
`state = 0x015a4e35 * state + 1` modulo 2^32 and returns bits 16–30.
The in-game seed, call order for other activities, projectile motion,
splash and recovery timing still require separate comparison.

**Differential check.** For each of nine attack/armor tier pairs, run
Bloodlust off/on crossed with Marksmanship off/on. Set owner zero,
seed 7 at 0xa82dc for each combination, attacker +0x40 to the Bloodlust
flag, 0x80856 to the Marksmanship flag and all corresponding tier bytes
at 0x80248, 0x80258, 0x80298, 0x80816 and 0x80278, 0x80288. Use type
byte +0x1f in ascending PUD order 0–104 excluding the five unbound IDs
34, 36, 37, 48, 54. Call the three stat routines with the attacker in
EAX, then 0x21260 with the same attacker in EAX and each of the 100
receivers in EDX. `test_combat` hashes three little-endian words then
100 result bytes per attacker using FNV-1a. Nine digests match over
360,000 arithmetic cases. This includes pairs that cannot acquire one
another in play. The comparison measures the arithmetic only.

**Sight.** 0x2340c resolves ten indices through 0x82004. Indices 0 and
1 map to the same function. The nine functions 0x2c67c–0x2c93c select
square word grids. 0x2c606 skips code 16 for visibility. For radius 1–9
the visible cell counts are 9, 21, 45, 77, 109, 157, 213, 277 and 349.
`test_sight` compares the full bitmaps at (16,16) on a 32 by 32 map.
0x447cc uses the footprint centre, 0x44884 uses the mine centre for an
inside worker, and 0x45200 selects 3 during construction or 9 for elite
archers with scouting. 0x45264 independently adds one attack cell for
Longbow or Light Axes. Holy Vision remains a radial engine effect.

### Scenario programs

**Confirmed.** 0x26858 opens 1277. An AIPL byte selects a little-endian
word offset. The first two words there locate a 255-terminated order
list and a table of building delays. Instructions follow at +4.
The 52 campaign maps use 78 different indices across 110 computer slots,
including 12 passive slots. Skirmish profiles 25 and 26 cover sea and air play.

0x267fc decrements a nonzero countdown and returns. Otherwise it executes
until a wait. The dispatch table at 0x833b0 has four entries.

| Opcode | Handler | Action |
| --- | --- | --- |
| 0 | 0x265e0 | Assign a byte at record offset 9–34 |
| 1 | 0x2660c | Jump to an absolute little-endian u16 offset |
| 2 | 0x267e8 | Wait a little-endian u32 number of tics |
| 3 | 0x267b8 | Test one condition, wait one tic, retry on false |

The eight entries at 0x83390 test shipyard, keep, castle, worker quota,
land, sea and air group quotas, then hostile workers. The three pairs at
13–18 specify group size and count. Offsets 19–32 specify role quotas and
34 limits the active prefix of the order list. 0x283ec selects the human
with the largest mobile force. 0x2845c services requests every 50 tics.

**Differential check.** Point 0x915e0 at entry 277, start with a zeroed
48-byte slot at 0x912d0, +4 pointing to the first instruction and +34
set to 255. Call 0x267fc with EAX zero on every tic. Run 200,000 tics per
profile for each of three inputs. Use zero counts, then 30 workers with
30/20/15 available land/sea/air units and all boolean conditions true,
then alternate those states every 1,000 tics starting empty. The CD
count inputs are at 0x90260, 0x90020, 0x90000 and 0x8ffe0, building
flags at 0x903c0, 0x90340 and 0x90440. Set hostility at 0x804bb and
switch player one's worker count at 0x90262 between 0 and 8.

`test_programs` folds the countdown and relative instruction offset each
tic, and the 26 variables every 256 tics including tic zero and at the
last tic. Each value is one XOR and one multiplication by 16777619
modulo 2^32, starting at 2166136261. Fold the 83 profile digests in
index order the same way. All three comparisons match over 49.8 million
tics. They verify the interpreter under controlled inputs. A full battle
also depends on the units counted, their availability and order execution.

**Applying orders.** 0x318f0 consults pending buildings and reopens lost
slots. 0x2199c compares the previous production timer with a per-type
word. 65535 disables that producer. 0x319a0 considers planned supply
and a three-food buffer. 0x1c980 looks for a mine with at least 50 loads
and 0x1c8e0 excludes nearby halls. 0x317e8 varies lumber work with the
stock of gold and lumber. 0x3157c and 0x31700 send at most half the
workers rounded up to accessible finished structures below three quarters
HP. Oil platforms are excluded. Both gold below 200 and lumber below
100 restrict repairs to halls. 0x31460 tests a nine-cell square for
opposing attackers. 0x2be9c, 0x20798 and 0x28ee0 distinguish posted
fighters from the forces available for recruitment and waves.

**Engine adaptations.** Producers sharing a type can contend for the
same decision. Workers reconsider jobs between trips. The engine reserves
a price while a builder walks, then charges it on arrival. Site search,
rally and return paths, transport boarding, spell choices and the
availability of troops already fighting still use open-rts decisions.
Generic plans remain the fallback for absent resources or custom factions.
A program bank signature, the per-slot countdown, instruction pointer and
variables participate in saves and network checks. The existing per-actor
word for lumber progress holds a producer delay or a guard post for those
mutually exclusive roles. A legacy save without script state starts the
program at its entry point. Use matching module versions on every peer.

### Scope of the checks

- `test_ai` runs LAND_SEA, ISLANDS and DRAGON for 40, 30 and 25 simulated
  minutes. It checks land research, ship movement, landing and air raids.
  Profile 26 requests three roosts and no spell research.
- `test_match --full`, `--opening` and `--computers` use two independent
  UDP processes on EARS, HOURGLAS and ARENA. The peers compare a digest of
  every simulation tic and reject a resync. On ARENA the first surrender
  keeps both peers connected. The eliminated player sees a waiting message.
  Once the last human side falls, both peers show defeat, even when two
  computer players are still fighting. This is a lockstep UI decision.
  Two local Linux mcview instances also trained workers and infantry of
  both races on scenario 220 and moved the four newly trained units.
- `test_campaign data/WAR2 --soak` runs 1,800 tics and round-trips the
  save on each of 52 maps. Both languages gave identical digests.
  Both first missions reach victory by normal orders. Later objective
  checks stage the relevant conditions. In a separate unattended run
  51 missions lasted 9,000 tics and Human 25 ended in defeat at tic 8,011
  after Turalyon died. These observations cannot establish a full
  campaign completion rate or a percentage of overall fidelity.

## CD 2X 1.3 clocks, actor programs and missiles (2026-12-16)

The DOS executable is the 0x10000 image identified above, SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
MAINDAT entry 278 is 4,998 bytes in both the English and Russian sets,
SHA-256 `9367b3f61ea1e5691d7ff1b84bac17509edf6141eb4f3a4702588ae01a2e7a77`.
The original routines below ran independently in the same qemu-i386
layout used for the combat checks. Pointers to the artwork, sound and
order callbacks were replaced with data or probes in the test process.
Only the measurements, the tests and the C implementation belong in
the engine. All time values here count simulation tics.

### Time and movement

**Confirmed.** 0x11102 sets a 100 Hz timer, 0x6b6a8 converts the rate to
a period and 0x11098 counts pulses. 0x11290 consumes the three successive
delays for each speed at 0x10f90. The seven triples are (6,6,6), (5,5,6),
(4,5,5), (4,4,4), (3,3,4), (2,3,3) and (2,2,2). 0x16056 selects index
five by default. This gives 37.5 tics per second, represented by 125%
on the open-rts 30 Hz clock. The slider, saved preferences and explicit
speed overrides still use engine percentages. This matches the mean
rate. The individual DOS timer pulses are not simulated.

0x369ae opens resource 0x4fe. 0x36a18 indexes the first 110 little-endian
words by PUD type and then the action table by slot. Both offsets count
bytes from the beginning of entry 278. 0x36a5c uses the next directory
at byte 220 for effects. Actor offsets +4, +7, +8, +9 and +0xa hold the
program counter, wait, slot, frame and direction. 0x10b8c decrements
the wait before dispatch through 0x81166. Slots 1 through 5 select
fall, idle, walk, attack or work, and production.

| Opcode | Observed action |
| --- | --- |
| 0, 1, 2, 3 | Yield to the order dispatcher for one tic, wait a byte count, stop, jump to an absolute word offset |
| 4, 5, 6 | Set pose, advance pixels, or advance and set pose. Five stored facings make one row |
| 7, 8, 9 | Adjust the wait for both speed effects, Haste only, or Slow only |
| 10, 11 | Sound event and action release through 0x10f3c and 0x84554 |
| 12 | Add one to the wait when carrying goods before applying speed modifiers |
| 13, 14, 15 | Double displacement with optional pose, or transfer to neutral |

0x109f1 applies Slow by doubling and Haste by halving with a minimum
of one. 0x44c65 derives the cargo flag from bit 0x20 at +0x6d.
The direction tables start at 0x81146. Diagonal steps advance the same
pixel count on both axes. Attack recovery and release are independent.
A footman hits at 10 and repeats after 25, an ogre hits at 7 and
repeats after 25. An axe thrower repeats after 65, a submarine after 100.

**Correction.** The HUD speed is derived from movement, see 0x10b65
and 0x368e0. Dividing the displayed number by eight does not reproduce
the displacement or its pauses. The old calculation is a fallback for
games without usable programs. The native loader folds instructions up
to each wait into a frame, preserves jumps after introductions and
rejects invalid offsets and unbounded loops before binding any state.
Lazy GRP loading cannot overwrite an active program. The archive digest,
actor state and countdown participate in the peer consistency check.

**Differential check.** In `test_animation`, compare the output of
0x36a18 and 0x10b8c for the 53 named mobile types. Exclude PUD slots
34, 36, 37, 48 and 54. For slot 4 skip the eight unarmed mobile types
and add towers 96–99. Face east, replace actions 10 and 15 with no-ops,
record action 11, and vary the signed speed and cargo bytes at 0x968bd
and 0x968be. Run up to 520 tics for falling, stopping before the first
order marker, then 72 for idle, 256 for walking and 512 for attacking.
Fold X, row, remaining wait, marker and release as successive 32-bit
words with `h = (h ^ word) * 16777619`, starting at 2166136261. All 24
digests matched. Separately, 90 straight and diagonal runs through
`P_Ticker` cover 128 pixels from the initial marker at tic zero.

**Archive comparison (2026-12-29).** The classic installation at
`data/WAR2/DATA/MAINDAT.WAR` has the archive fingerprint recorded under
[Inputs and fingerprints](#inputs-and-fingerprints). Entry 278 decodes
to 4,998 bytes with SHA-256
`70b362fbba1ab6556809b3f03b36d106fd3f8e6b33e2749b2726451cc4584c33`.
This differs from the CD 2X 1.3 bank used above. An independent C trace
of the classic bank, using the documented roster and running the raw
fall instructions up to the first order marker, counted 163 waits
and 6,975 tics and produced digest `4009e1d7`. Running
`SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_animation`
against the same classic installation produced the same digest, where
the CD 2X 1.3 comparison expects `82d35000`. The test still passed
42 projectile traces, 1,092 blast samples, 102 travel times and 30
Wargus attack clocks. Reproducing the actor digests requires entry 278
with the CD 2X 1.3 fingerprint above.

| Unit | Slow | Normal | Haste |
| --- | ---: | ---: | ---: |
| Footman | 124 | 64 | 48 |
| Loaded peon | 172 | 88 | 48 |
| Knight | 92 | 48 | 40 |
| Mage | 140 | 72 | 48 |
| Ballista | 252 | 128 | 68 |
| Battleship | 210 | 106 | 64 |

### Construction, repairs, production and resources

**Confirmed.** 0x445c3 assigns an initial tenth of full HP capped at
40. 0x44e4e invokes 0x4340c. Every twelfth tic distributes another share
of the missing HP, retaining the integer remainder and any damage.
Progress is the larger of the time and health fractions scaled to 255.
0x433bc changes the art at 64 and 128. Completion follows the final
marker at 0x43539. A damaged site may require an additional step.

| Fixture | First art change | Second art change | Completion | HP, progress and frame digest |
| --- | ---: | ---: | ---: | --- |
| Farm | 204 | 540 | 1212 | `3d228e73` |
| Town Hall | 696 | 1488 | 3072 | `650e799f` |
| Scout Tower | 132 | 336 | 732 | `cd6df38d` |
| Farm hit for 25 at tic 200 | 288 | 612 | 1224 | `17d41ebb` |

`test_construction` checks the per-tic sequence before completion.
The isolated x86 caller initialized +0x1a to foundation HP, +0x80 to
time cost and +0x82 to missing HP. The final farm retained 25 damage.
0x21fdc requires one gold and one lumber to repair. Every second stroke
on the building spends that pair. Each ordinary stroke repairs four HP.
Open-rts retains assistance during construction and its own exit choice.

0x19f4a and 0x19fee double the unit or research cost. 0x44fc0 sets a
three-tic delay and slot 5 adds ten before the first production callback.
0x1a440 advances at five-tic intervals. One more callback after progress
255 completes the order. The active duration is `13 + 10 * cost`.
The former open-rts queue began this clock on acceptance and omitted
the possible wait of up to four tics for a preceding idle marker.
0x1a0c3 and 0x450c7 carry the amount of damage over to the upgraded type.

| Order | Tics | Completed steps and progress digest |
| --- | ---: | --- |
| Peasant | 463 | `66fc8101` |
| Footman | 613 | `22ed1880` |
| Keep | 2013 | `72a73835` |
| First sword upgrade | 2013 | `72a73835` |

The table records the CD counters at +0x66 and +0x1e. The current
`test_research` follows the [Stratagus clock](#production-and-campaign-reference-rules-2026-12-16).
`test_save` restores two-item queues from both previous clocks, keeps
the remaining fraction and rejects an unknown duration.
A building from a six-tic save migrates on its next construction step.
These fixtures do not establish compatibility with every old save.

0x2657b deducts a load from the deposit on entry. 0x2653b calls 0x260c4
to credit goods when entering the depot. A worker or tanker waits inside
for 150 tics at 0x2643a, then outside for 25 at 0x26382. The last load
survives depletion. 0x26559 and 0x2629b select the occupied mine and
platform poses. 0x25ea1 requires 51 chops. See `test_harvest` and
`test_naval` for repeated trips, the final load and interrupted delivery.

0x219fd counts producer decisions on idle callbacks, five tics apart.
0x318f0 skips unplaceable sites. Worker decisions and producer turns
can have disjoint schedules. Considering skipped sites on both schedules
lets an island player continue building when no mine can be claimed.
`test_ai` checks LAND_SEA, ISLANDS and DRAGON including landings.

### Recovery, corpses and spells

**Confirmed.** The per-actor timers at 0x43790 restore one mana every
40 tics below capacity. Researched berserkers (PUD 19) recover one HP
every 240 tics. The hero at PUD 53 does not get this recovery.
`test_animation` checks the first 1,000 and 8,000 tics against the
original loop with the rune sweep disabled. Give the mage 85 mana,
the paladin 255, spend 110 on tic 113 and start both trolls at 30 HP.
The two digests are `3289f53a` and `08294791`.

- 0x444dc and 0x438cf count 255 intervals from the unit decay table,
  then take five HP per interval. Intervals are three tics for an eye
  and 100 for a skeleton.
- 0x216c3 maps the dead type through 0x81f89 to one of three programs
  for PUD 105, MAINDAT 120. The ogre facing remap is at 0x81f7c.
  Following the fall, land remains last 800 tics and transfer to neutral
  after 200. Wrecks last 200. Open-rts retains the dead actor's type.
  0x399a0 raises eligible land corpses within six cells for 50 mana each.
- 0x39336 limits a heal to 40 HP at six mana per point. 0x39388 and
  0x39094 visit undead in square rings to radius three at four per HP.
  0x395b3 and 0x86054 give Flame Shield an 80 mana cost and 500 tics.
- 0x3967a and 0x39e8e offset opposing speed durations against each
  other. 0x39f18 halves HP with a minimum of one for Unholy Armor,
  which lasts 500 tics. 0x43814 removes volatile units under armor or
  invisibility.
- 0x39a84 spends Death Coil mana before scanning a five-by-five square
  on both layers. 0x39c62 sorts targets by ascending HP. It distributes
  up to 50 points, launches an ordinary shot per target, overwrites the
  damage at 0x39d98 and heals the caster on launch at 0x39da2.
  `test_features` places the wounded target farther away.

### Ordinary projectiles and area damage

**Confirmed.** 0x1d17c and 0x1d354 create shots from mobile attackers and
towers. 0x1d0c8 uses the target centre or the centre of a ground tile.
The mobile launcher adds `(roll & 7) - 3` on each axis after setting
damage. Towers omit this scatter. A direct shot stores the 0x21260 roll
and its target at launch. 0x1da5e applies it to that target even after
movement. For kinds 7, 13, 14 and 24, 0x818e8 selects area damage and
0x211d0 stores the sum of both damage components capped at 255.

0x2aa50 initializes an integer error from half the longer axis, minimum
one. 0x2aaf0 subtracts the shorter axis each step, taking the minor step
and adding the longer axis when the error reaches zero or below.
0x818ca gives the step in pixels. Arrows and axes advance 12, siege
shots eight and submarine shots 16. 0x81924 sets minimum distances
of 64 pixels for cannon shots and 96 for siege. 0x1d64c switches to
the impact program only when the remaining distance becomes negative.
Each step consumes a synchronized roll. 0x1d6cc adds a second roll
while selecting one of five arc phases for a rock or small cannon.
The effect directory supplies launch, flight and impact slots. Lightning
waits ten extra tics, Touch of Death fifteen, rocks and daemon fire four.

At 0x1d858 the centre tile precedes a row-major scan and each unit
is hit once. 0x1d778 compares the larger squared pixel offset to 0x1ff
and 0x6ff. The resulting bands are 0–22 pixels at full strength, 23–42
at a quarter, and no hit beyond 42. Armor applies after division. The
shooter is excluded. A small cannon targeting a flyer also considers
the air layer. Walls take the centre impact and a quarter on the four
axial neighbours. 0x212f8 adds at least one damage step per hit, otherwise
one per four points. Twenty steps destroy a wall. `test_walls` checks
the conversion to a 40 HP tile and the melee and siege orders.

**Differential check.** Seed 0xa82dc with seven and allocate free
52-byte records at the pointer in 0x910e4. For each of 14 attacker
types aim from pixel (400,400) at a grunt with offsets (128,0),
(-143,68) and (37,-117). Use 0x10b8c and dispatch markers through
0x81944 up to the first impact callback. `test_animation` compares
damage at launch, impact tic and the digest of X, Y, row and RNG at
each preceding tic. All 42 trajectories matched. A second probe recorded
the damage passed to 0x21390 by 0x1d778 for four shots against a grunt,
a farm and a town hall at offsets (d,-d) from -45 through 45. The 1,092
damage and RNG samples matched. `test_save` resumes an arrow after
60 pixels and checks consistency after the hit.

**Still open.** Group paths, turning under obstruction, original placement
and exit choices, the siege minimum override on certain computer wall
orders, overlapping units, bouncing shots, persistent area spells, audio
events and the order of RNG calls over a whole battle need more checks.
The sampled functions establish specific behaviours only.

### Integration checks

`test_match --full` ran 601 tics on EARS, `--opening` ran 8,401 on HOURGLAS
and `--computers` ran 2,461 on ARENA. Each pair of UDP peers compared
the simulation every tic without a resync. Two local Linux mcview clients
using the same WASM module trained and moved workers and infantry of both
races on scenario 228, Opposing City States. Both reached the results
screen after successive surrenders.

All 52 English and Russian campaign logs matched after the 1,800-tic
save round trip per map. Human 1 and Orc 1 won through player commands
at 16,171 and 15,631 tics. In a separate unattended run, 51 maps remained
active after 9,000 tics. Human 25 ended with Turalyon's death at 8,461.

**Additional campaign checks.** A separate run used normal orders throughout
the second and third missions for both factions. Both languages gave the
same results. These are open-rts playthroughs, independent of the x86
function comparisons.

| CD mission | Last tic | Simulation digest | Observed condition |
| --- | ---: | --- | --- |
| Human 2 | 4,681 | `37ae7edc` | Breach (10,6), free the six original archers, hold the circle |
| Orc 2 | 6,391 | `c5acbe13` | Breach (51,11), escort Zul'jin past the guards to the circle |
| Human 3 | 48,001 | `51126001` | Replace the opposing platform at (57,57) |
| Orc 3 | 48,541 | `c43a3c9b` | Replace the opposing platform at (59,1) |

Use `test_campaign data/WAR2 --soak` on a 2X set. The model starts from
each original PUD independently. The player's script knows the map and
selects reachable sites. It issues ordinary orders and advances the world
until the mission ends. No resources, positions, units or victory flags
are injected during these six runs. For the other 46 missions the tests
still stage the objective conditions separately from the opening soak.

## CD 2X 1.3 movement orders and defence (2026-12-16)

The same English and Russian LE executable has SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
The comparisons used the relocated code at 0x10000 and data at 0x80000.
In the isolated qemu-i386 runs, initialize the UDTA fields with MAINDAT
472 via descriptor pairs 0x88980 through 0x88a80. Set 0x80322 to the map
width and provide terrain, region, ground and air planes at the pointers
in 0x8ffa0, 0x8ff8c, 0x8ffa8 and 0x8ff90. The actor stride is 132 bytes.
Each digest below uses the word fold from the preceding section.

### Orders, movement and facing

**Confirmed.** 0x32c68 dispatches a context order per selected unit through
the entries at 0x849cc, indexed by the byte at 0x9916c plus the unit type.
0x36720 handles explicit orders. Both call 0x43a40. 0x43dac installs the
target pointer at +0x80 and goal coordinates at +0x7c and +0x7e.
0x4508c writes the pending order at +0x27. 0x44ec8 transfers it to +0x26
on an order marker. Slot 60 denotes no pending order.

For a reference click put the acting player at 0x8fb77 and selected
pointers in that player's nine entries at 0x96050. Give the acting unit
idle order 2, visibility byte +0x21 equal to 255 and owner +0x24 equal
to zero. Mark owner 1 hostile at 0x804bb. Call 0x32c68 with X in EAX,
Y in EDX and the picked unit in EBX, zero for terrain. Inspect +0x27.

| Context | Handler | Observed order |
| --- | --- | --- |
| Fighter on empty terrain | 0x32bbc, 0x2df1c | 3, move |
| Own mobile unit | 0x2df1c | 6, follow, then 7 on arrival |
| Own transport clicked by a land unit | 0x2dd84 | 34, board |
| Hostile unit clicked by a fighter | 0x32bbc, 0x2e0bc | 9, attack a unit |
| Wall under a fighter's cursor | 0x32bbc | 11, attack the wall |
| Empty worker on a mine or forest | 0x32aac, 0x2de40 | 23, harvest |
| Loaded worker clicking a matching depot | 0x32aac | 24, deliver |
| Worker clicking an injured building | 0x32aac | 27, repair |
| Empty tanker on an owned platform, loaded tanker at a shipyard | 0x32a58 | 23 or 24, according to cargo |

**Correction.** An ordinary right-click to move has flags 0x0004 in
0x846c2. The moving dispatcher at 0x3008c does not acquire targets in
that order. Attack on an empty cell selects order 10 and can react to
being attacked through 0x19100. Patrol (5) stores the starting point at
+0x64 and +0x66 in 0x2e010 and exchanges ends at 0x19de0. Each selected
actor receives its own return point. The open-rts route book remains
available. An escort follows the saved actor reference across stops.
`test_movement`, `test_transport`, `test_harvest`, `test_hud` and
`test_save` exercise command delivery, including a mixed selection,
a more distant depot and restoring a follow order.

0x3653c measures the selection's bounding box and mean on each axis.
Clicking inside the box or on either wall flag disables translation.
Otherwise each axis spanning at most three cells preserves offsets from
its truncated mean. 0x3668c clamps the translated origins to the map.
`test_movement` checks eight digests for groups of 1, 2, 4 and 9 on a
32 by 32 map. Use the same positions as the test for each pair of spans
0 through 7. Fold X and Y in group order at every destination, with and
without wall bit 4. All 2,097,152 individual destinations matched before
resolving collisions.

0x2a920 uses a half-axis threshold for eight facings. 0x2a9b0 aims a tile
into a building. 0x2aa08 uses the previous facing and table 0x834d9 to
present the side of a surface ship. Set its anchor to (16,16) and aim at
every cell with a grunt or town hall and eight previous headings. Compare
the low byte of EAX for both calls. The four digests in `test_movement`
cover 32,768 headings.

**Adaptation.** The shared planner still reserves the nearest free cell
for coincident destinations. The map can accommodate larger selections
than the CD. Shared crowd separation used to knock a unit off the axis
of a one-cell breach by less than a pixel. Replanning then exhausted
all eight attempts. The Warcraft II steering check now preserves the
lateral coordinate while entering the gap. This fixes both mission 2
breaches without modifying the terrain or reducing collision radii.

### Acquisition, range and defensive response

**Correction.** 0x18a50 selects a search rectangle using the current order's
flags. A human player's idle unit uses attack range. A patrol can use the
larger human reaction radius from 0x99214. Computer fighters use 0x992f0.
Towers include an extra column and row on the far side. Targets need to
intersect the rectangle at 0x189dc. UDTA 0x98920 gives ships and flyers
one cell in this calculation even when they require two for navigation.
0x1f990 measures the longer axis from the attacker's anchor to the target,
accounting for building size. For automatic targeting the minimum comes
from 0x81924 minus one for nonzero entries. The direct reach check for
order 9 at 0x2fde0 omits that minimum. A close siege shot may overshoot.

In `test_combat` use a 32 by 32 sample grid with one candidate per call.
Set the count at 0x97f0c to one, put the candidate pointer at 0x975a8 and
set its visibility mask at +0x21 to 255. Use the same slot and hostility
setup as the click test. Position the attacker at (16,16). Test PUD types
0, 4, 8, 30, 32, 42, 96 and 98 against types 1, 30, 43 and 75 at every
sample point. Set the sea or flying bit in the target word at +0x14.
The four modes are a direct search (EDX = 1), human idle, computer idle
and human patrol. Towers use order 14 throughout. Fold whether the function
returned the candidate, then combine the four digests starting at zero.
All 131,072 decisions matched. For the six mobile types also compare
0x2fde0 with order 9 and the same target at +0x80. The 24,576 additional
samples matched. These tests check isolated eligibility and reach. Ties
between multiple equally ranked units still use open-rts thinker order.

**Confirmed.** When a unit or building takes damage, 0x21390 calls
0x1931c before checking the armor spell. The first hostile source at
+0x4c causes 0x18e88 to alert idle fighters of the same owner.
The search extends two tiles for a human player's land unit, four for
a ship and thirteen for a computer player. Its lower Y bound is unusual.
0x18650 starts three rows earlier and this caller only retests X.
A posted computer guard with bit 2 at +0x57 also needs to be within
four tiles of the victim (0x190bd). 0x2beb4 sets the flag for assigned
map guards. Workers, volatile units, mages, death knights and towers are
excluded from this call for help. They retain their separate behaviours.

For the eight response digests move one footman over (6,6) through
(45,45). Call 0x18e88 with the victim at (24,24) and an opposing archer
at (32,28). Record whether pending order 12 was set. Stub 0x28ee0 to
avoid changing the test guard's post. The victim is a footman, destroyer
or town hall. In 12,800 positions the eligible counts were 40, 108, 88
for the human, 810, 810, 990 for the computer and 81, 144 for the posted
cases. All eight digests matched. Open-rts additionally checks player
visibility and uses a saved reference to avoid repeated alerts. During
escort that reference holds the leader.

### Sustained ground fire

**Disproven.** The previous single-shot interpretation of ground fire
failed the CD test. 0x367a7 admits
only UDTA flag 0x4000 (types 4, 5, 32 and 33). 0x2e114 selects order 17
or approach order 18. 0x19d0c returns to 17 after the approach. 0x19aa4
repeats the release through 0x10ed8. A wall attack uses order 11 and
0x1971f checks for a wall before the next cycle. An explicit ground order
keeps the point even if a unit there moves away.

`test_ground_attack` starts at anchor (16,16), fires at (20,16) and checks
799 tics. The reference run used 0x44ec8, the interpreter at 0x10b8c
and the callback at 0x8436c indexed by +0x26. Count allocated records
at the pointer in 0x910e4 without advancing the projectiles. For the
wall case clear terrain bit 4 on tic 310. The first two launches occur
in both cases. Only the point order continues for the next pair.

| PUD type | Observed point release tics |
| --- | --- |
| 4, ballista | 29, 229, 429, 629 |
| 5, catapult | 4, 204, 404, 604 |
| 32 and 33, capital ships | 4, 234, 464, 694 |

### Integrated checks and limits

Both languages and the sanitizer build produced identical
`test_campaign data/WAR2 --soak` logs. The second mission scripts stop
at guard posts and explicitly attack the wall. The Human script now
breaks through at (5,9) and clears the gate for returning archers. The
naval scripts regroup off the eastern platform before committing ships.

| CD mission | Last tic | Simulation digest |
| --- | ---: | --- |
| Human 2 | 4,981 | `3d86c89f` |
| Orc 2 | 7,291 | `0891a45d` |
| Human 3 | 48,031 | `e8c624fb` |
| Orc 3 | 48,541 | `a6251993` |

Both first missions still win at 16,171 and 15,631 tics. The unattended
9,000-tic run again left 51 missions active. Human 25 lost Turalyon at
tic 8,641. The other 46 missions have staged objective checks.

`test_match --opening` now sends the new fighters to escort workers
and starts a patrol before surrender. Two independent peers compared
the simulation every tic on HOURGLAS, EARS and ARENA. Two Linux mcview
clients also exercised training, patrol, follow, formation changes and
successive surrenders in a real WASM session on scenario 228.

**Unknown.** Exact crowd queues, approach to unreachable shores, the
duration of each command transition in a running battle, defender
decisions with multiple simultaneous threats and recovery of a patrol
after pursuit still need full-session comparisons. The isolated checks
do not establish a percentage for the whole game.

## CD 2X 1.3 objectives and transfers (2026-12-16)

The English and Russian LE binaries share SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
The isolated qemu-i386 runs use the same relocated objects, actor stride
and UDTA initialization as the movement tests above. The executable and
the probes remain outside the engine. All checks below use original PUD
type numbers, one less than the corresponding MT value.

**Confirmed.** 0x48d4c sets the word at 0x981a4 to one. 0x111ab calls
0x49184 after the actor update. It decrements that word, calls the
function at 0x981a0 upon underflow and reloads 200. Starting at tic 1,
the first five calls in isolation occurred on tics 2, 203, 404, 605 and
806. The callbacks select 0x49254 for victory or 0x4939c for defeat.
The engine displays the result when selected. Multiplayer surrender
requests a check on the command tic. Snapshot restoration now retains
the poll countdown in skirmish and multiplayer as well as campaign
games. The countdown participates in the network consistency check.

**Confirmed.** 0x20904 registers buildings in 0x90620 and mobile actors
in 0x90640. Bit 7 at actor offset +0x16 gates completed-type counters
at 0x819c4 and callbacks at 0x81d34. 0x47a98 and 0x47cc5 subtract oil
tankers (0x903e0), transports (0x90460) and flying scouts (0x902a0)
from the mobile count. 0x47a98 also checks the connection state of a
human slot. A side with only these support units can still appear in
the results. In solo play 0x47c08 treats the local player separately.
Unit training in 0x80336 and construction in 0x80376 defer the generic
check. With no mobile actors the player needs at least 400 gold and
a completed producer counted by 0x90540. This includes PUD types
60–61, 72–75, 88–91 and 96–99.

Reproduce `test_obj_human` with 600 zeroed actor records at the pointer
in 0x910e0 and connected human status 1 at 0x8fc08 + 36 times the slot.
Register actors with 0x20904, bypassing 0x20798 and 0x3ef00 during
isolated counter setup. The eight `balance` cases vary gold, presence of
a footman for the other side, unit training, construction and completion
state. Use slots zero and one in both directions. For each of 93 types
per owner fold the return from 0x47c08 with objective mask 0x100, then
the owning slot's result from 0x47a98. Start each digest at 2166136261
and multiply by 16777619 after XOR with each result, modulo 2^32.
All eight digests agreed over 1,488 pairs of results.

**Confirmed.** For the 52 handlers use the two dwords for each index
from 0x8202c and 0x820fc as words at 0x802dc and 0x802de. Use the
`campaigns` roster in `test_obj_human`, slot 1 for Human, 5 for Orc,
10,000 gold per player, eight transfers and a uniform region. Link
owners through 0x8fd70 and actor +0x60. Call 0x48d4c with the diplomacy
and redraw calls 0x45124 and 0x4542c stubbed out. Supply the required
arrivals in 0x802e2 for up to three objective calls, stopping on either
result handler. This lets two-stage objectives arm before the verdict.
For each opposing slot and each of the 93 types in ascending order
fold 0 for pending, 1 for defeat or 2 for victory. Repeat with unfinished
structures. All 104 digests agreed over 67,704 last-opponent cases.
This isolates the effect of one opposing type with positive conditions
met. Tactics, completing the positive goals and losing a hero require
separate tests.

Several earlier interpretations above need qualification.

- 0x47d68 counts four farms including the initial farm and one barracks.
  0x48d0c counts four completed platforms even if the shipyard is lost.
  0x47da0 checks all other slots for refineries. 0x47ed4 checks opposing
  transports, shipyards and platforms. An intact refinery can remain.
- 0x47e18 checks a completed castle and elimination. 0x47e9c arms
  elimination after a transfer. 0x47f8c checks for a surviving runestone,
  its capture and the absence of an opposing castle or fortress.
- 0x480b4 counts slot 6 buildings and the spellcaster counter 0x9030c.
  0x4828c excludes transports from the fleet objective but includes
  tankers. 0x4833c checks a daemon in slot 1. 0x48384 checks a rescued
  mage and the survival of slots 6, 0 and 2. A prior arrival counts.
- 0x48590 separately requires three living heroes and three eligible
  arrivals. 0x486cc exempts slot 4 from the keep and castle check.
  0x48858 checks slot 4 itself. Both switch permanently to the escort
  handler and rearm early arrivals. 0x48ac0 accepts generic elimination
  or less than 400 gold in every other slot, including eliminated slots.
  0x48494 marks the neutral portal for transfer in the final Orc mission.

**Confirmed.** On entry 209, 0x2bfd0 loads REGM as 16-bit cells via the
pointer at 0x8ff8c. 0x2bc60 takes the region at marker 100's origin
(65,21) for objective 10. Its word is 0x4001 on 521 cells. 0x48000
checks the completed Orc shipyard and fortress with 0x1f7d4. Any cell
of each footprint can intersect this region. The previous rectangular
test missed the irregular shoreline. The engine retains a bit per map
cell on maps with this marker and plane. In row-major order, 694 of
8,836 shipyard origins and 754 of 8,649 fortress origins match. The
digests in `test_campaign` are 886a2511 and b4269ebb. The comparison
covers membership independent of construction and terrain legality.

**Confirmed.** 0x2be30 marks rescue actors of both OWNR 6 and 7.
0x44994 scans the ground occupancy plane in row order. The upper and
left margins are two tiles if actor +0x14 has bit 1, one otherwise.
0x44464 initializes that word from 0x8244c using the movement class.
0x44af0 checks the hall bit before transferring the remaining slot.
With a captive at (24,24), move one human footman over the 12 by 12
square starting at (20,20). Stub 0x448d0 to record the selected owner.
The four digests in `contacts` cover 576 positions. There were 9 hits
for an archer, 36 for a hall and 16 each for a destroyer and a dragon.

0x21888 reads exactly the four ground cells of the circle. An eligible
unit has bit zero of +0x15 set and a human controller. 0x21940 increments
the count, 0x21951 clears eligibility and 0x21981 sets the wait to 50.
A hero adds 0x1000 when requested. Repeating the scan with no sound
callback recorded one arrival on each inside position and none outside.
The actor stays present. Human 10 requires four different arrivals. A
save in `test_campaign --soak` keeps two peasants in the marker across
a load, checks the legacy solid tiles, then brings the other two in.

**Adaptations and unknowns.** The engine retains the existing early
defeat when no Human 11 captive can be saved and the Khadgar-only final
attack from the briefing. It uses stable IDs and saved arrival flags for
escorts. Ground contact during continuous movement, the first phase of
the circle's wait and exact transition time to the CD result scene still
need live comparisons. The tests do not establish end-to-end equivalence
for all 52 missions.

## CD 2X 1.3 transport orders and production exits (2026-12-16)

The same English and Russian LE binaries have SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
Use the relocated code and data at 0x10000 and 0x80000, the MAINDAT
472 descriptors and the four map planes described above. For the
following isolated qemu-i386 runs use a 64 by 64 map and fold packed
coordinates x | (y << 16) with the word digest from the objective tests.

**Confirmed.** When a transport receives a land destination, 0x43dac
checks its transport flag and terrain, then calls 0x3085c. From open
water, 0x30734 walks from the click back toward the ship using 0x2aa50
and 0x2aaf0, the same integer line step used for projectiles. It keeps
the last tile before entering water in the ship's region. If necessary
0x1f918 searches around the click with mask 2, movement class 3, limit
8 and the destination's REGM constraint. The engine now keeps the map's
16-bit REGM plane instead of the earlier Orc 9 bit mask, so the mission,
ship orders and landing checks share the original region numbers.

For `test_transport` place PUD 28 at (32,32) with movement class 2
and word 10 at +0x14. Set 0x8ffa0 cells to 1 for land, 2 for coast,
64 for water, and give the land and coast region 0x4000, water zero.
For an edge at 18, also test the stepped edge 18 + ((y / 4) & 3),
each reflected and transposed. Write each land destination at +0x7c
and read it back after 0x3085c. All eight digests agreed over 9,600
inland clicks.

**Confirmed.** The function at 0x43b50 wraps 0x1163c with predicate
0x43a78. The search starts immediately west of the top-left cell and
moves south, east, north and west, including an extra step on the last
side. The limit applies to the width before each expansion. Air and
sea anchors use even coordinates. 0x1a17d passes the producer's origin
and footprint to 0x44274, which supplies limit 12 without a region
constraint. 0x43c50 uses a 1 by 1 anchor at the ship, limit 6 and
matching REGM. 0x21cd8 only unloads on terrain with bit 2 set.
This supersedes the earlier description of the generic eight-direction
production search and the adjacent-only unload ring.

Start at (28,28) with EAX pointing at the packed origin, EDX the
movement class, EBX the packed size and ECX the original position.
Supply the two stack arguments above. After each successful search
mark the anchor occupied (0x100 for surface, 0x200 for air) and repeat.
Each complete sequence below matched the C test, including exhaustion.

| Source | Class | Distinct anchors | Digest |
| --- | ---: | ---: | --- |
| Beached transport | 0 | 49 | da354f47 |
| 4 by 4 hall | 0 | 129 | a1afc49a |
| 3 by 3 barracks | 0 | 161 | c07e5629 |
| 3 by 3 aviary | 1 | 32 | 0815b615 |
| 3 by 3 shipyard | 2 | 32 | 0815b615 |

**Confirmed.** 0x21a30 accepts offsets through two cells on both axes
from the ship's anchor. Across a 9 by 9 square, 25 were accepted
(digest c841b2c4). 0x43d54 accepts a ship with order 32 and fills the
first free word in six slots at +0x68. Empty is 0xffff. 0x21cd8 visits
them in reverse order. In the isolated run, leave occupancy registration
at 0x20098 active and stub order changes and redraw at 0x44ff0, 0x4508c
and 0x3ef00. Board actor numbers 4, 2, 6, 1, 3 and 5, unload 2 at
(27,28) using 0x43c50, then board 7. The slots become 4, 7, 6, 1, 3,
5. With land west of x = 28, order 29 places those actors at (26,30),
(26,29), (26,28), (26,27), (27,27) and (27,29) respectively.
The engine stores one-based passenger slots in the previous padding
beside the escort byte. Zero falls back to list order for earlier saves.

**Adaptations.** The embedded and SDL versions keep the larger hull
clearance of open-rts. A beach cell under the hull anchors a landing.
New ships need a clear block of water. Open-rts retains allied boarding
and individual passenger orders. The AI previews the same exit as a
player, releases partial groups and retries a blocked landing within its
existing ferry deadline. These retries are an engine decision. Their
timing has not been measured in a CD match.

In the old ferry loop four units landed and two stayed aboard for
4,000 simulation tics. The new `test_transport` exercises the full trip
starting with six soldiers on land. It lands all six after 301 tics on
a free beach and 997 tics when 27 units block the beach after departure.
The third CD missions now finish on tic 46,232 on both sides through
ordinary orders. The Russian, English and sanitizer soak logs matched.

## CD 2X 1.3 workers, regions and island missions (2026-12-16)

The English and Russian LE binaries have SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
The isolated qemu-i386 runs use the same relocated objects, actor
stride and MAINDAT 472 initialization as the transport checks. Each
digest starts at 2166136261. XOR the next word, then multiply by
16777619 modulo 2^32.

**Confirmed.** 0x263e7 puts a worker inside a resource building at
its anchor. 0x262b1 starts with this anchor as its destination. On a
loaded trip 0x2630c looks for a store. On return 0x2636c can dispatch
the previous resource order. The 25-tic outside delay at 0x26382
follows the 150-tic inside wait. 0x26386 and 0x4362d both call
0x441f8, which uses the next destination at +0x7c when calling 0x43b50.
A tanker completing a platform goes to the resource order at 0x43608.
The original can also eject a builder from a lost site at 0x441b4.

In 0x1163c, the initial edge depends on the destination relative to
the footprint. A destination strictly inside the horizontal span starts
the search along the top or bottom. A destination on the left boundary
or farther left starts it down or up the west side. The right edge is
the mirror image. A destination below the building reverses the vertical
direction. Reproduce `test_harvest` with origin (28,28), a 64 by 64 map
and all combinations of destination x and y in {20,29,40}. Pass the
actor in EAX and the footprint pointer at 0x98920 + 4 times PUD type
in EDX. Keep 0x20098 enabled so it registers each exit, and stub the
failure callback 0x43eec. Fold x | (y << 16) until exhaustion. All
27 sequences match for mine, hall and shipyard, with 161, 129 and 32
distinct positions per direction respectively.

**Confirmed.** For orders 23 and 24, 0x2fde0 starts with one cell from
0x8473c and adds one for a tanker. 0x2fda0 and 0x1cda4 clamp the target
to the building footprint. Place the destination at (16,16) in +0x80
and vary the actor's anchor over 10 through 27 on each axis. The eight
`test_work_range` cases match all 2,592 sampled decisions by digest.
There are 25 accepted positions for the mine and lumber mill, 36 for a
hall, and 49 for an oil platform, shipyard or refinery. In open-rts the
closest navigation node supplies the anchor for a fractional position.
The old exact-point arrival test could strand a loaded tanker touching
its shipyard after another ship pushed it aside.

**Confirmed.** 0x30e64 chooses the receiving store. Workers use
0x30d94 and require matching REGM words at the two origins. Tankers
use 0x30cf4 and accept the water region at any cell of the depot.
0x30aac compares 0x1f990 tile distances and replaces on equality.
0x16a67 puts a new actor at the head of the owner list. The equivalent
forward traversal keeps the first store when distances tie.

For `test_depots`, link four stores in reverse creation order at
0x8fd70 through +0x60. The anchors are (9,13), (37,42), (43,9) and
(25,24). Mark the last one unfinished. Set the cargo flags at +0x6d
to 0x80, 0x40 or 0x20 for gold, lumber or oil. Compare the chosen
store index, zero for none, at all 4,096 positions, first in a single
region and then with boundaries at x = 24 and y = 43. All six digests
agreed over 24,576 decisions. Explicit drop-off orders still select the
requested depot when reachable.

**Confirmed.** 0x41194 stores the lumberjack's current region at
0x9686e. A felled tree at 0x41065 or a removed rock at 0x414bb adopts
that region. 0x40ec8 can also select the first adjacent land label in
row order, falling back to 0x4000. 0x40dd0 merges other neighbouring
land labels across the map. A 0xfffa cell invokes the 3 by 3 patch
at 0x40d50. In `test_walls` the three 512-case sweeps of 0x40ec8
produce 141ac931, 9cfe199e and 8dd80ed4 for water, rock and special
coast neighbours. The probes include map edges and remote cells with
the same label. The earlier immutable REGM assumption could leave
workers standing in 0xfffe after cutting through a forest.

**Engine behaviour.** Maps with regions require a tagged REGM block
alongside the saved map planes. The loader rejects missing region data
before changing the active map.
The running region digest participates in lockstep. The larger navigation
footprint of ships remains an adaptation. The CD's failure path for an
entirely sealed exit is not reproduced for workers already in play.
Open-rts keeps the worker at its previous position in that case.

In entry 198 a builder approaching the foundry could oscillate at
(13,25) beside an archer and a farm. In entry 199 a farm order
exhibited the same problem on the approach past the hall. The new
one-sided clearance check retained all 1,920 orders in the wall-lane
test. The previous build lost 720. A second case involved two archers
queued at (13,22). Protecting the next straight segment through the
turn let both board the second transport.

**Scope.** The worker and tanker AI call the same store routines at
0x31c89 and 0x31d81. The CD gold and oil selectors at 0x30f74 and
0x31388 also score a source by distance from the depot plus half of
the source-to-worker distance. 0x310e0 calls the worker-centred tree
search at 0x41354. The exact initial AI source assignment and task
timing remain separate from the verified return-trip changes. The
campaign checks in WAR2_PORTAL.md exercise complete fourth missions using normal
player orders and the CD computer programs. They do not measure
whole-game fidelity.

## Production and campaign reference rules (2026-12-16)

The [pinned Wargus and Stratagus sources](../REFERENCES.md#warcraft-ii-production-and-early-campaign-goals-2026-12-16)
take precedence for the following rules. The CD measurements above
remain useful when comparing older saves and replays.

- A producer advances on its first tic and then every sixth tic. A unit,
  upgrade or research costing N time units takes `1 + 6 * (N - 1)` tics.
  At default prices this gives 265 for a worker, 355 for infantry and
  1,195 for the keep. Worker-built foundations retain their CD clock.
- Check current demand at admission and delivery. A paid order at full
  progress can wait for food or a unit slot. Its remaining time stays
  zero, so old save records need no new fields. The model retries on
  each simulation tic, up to five tics sooner than Stratagus. A sealed
  exit still uses the separate placement failure and refund path.
  The AI includes the outstanding demand when planning farms.
- The first and third Tides missions require the player's own faction's
  buildings. The third mission checks that the shipyard still stands.
  This deliberately differs from the platform count at CD 0x48d0c.

In `test_match --supply`, both EARS.PUD players queue five workers with
four spare places. The fifth waits while both players build a second
farm. Each player finishes with six workers, two farms and exactly five
training fees paid. The peers compare the consistency digest over all
3,600 tics. `test_hud` compares the localized warning pixels after a
new selection and checks that the warning clears on release.

## Naval campaign rules compared with Wargus (2026-12-16)

The DOS observations above apply to the English and Russian CD 2X LE
executable with SHA-256
`7507b42411a975c1ecf56949c82aa84210498202a404899d7dc8ecdc30be4a1e`.
The following are deliberate choices for Open RTS based on the
[pinned campaign and spell sources](../REFERENCES.md#warcraft-ii-naval-campaigns-and-spell-targets-2026-12-16).
The earlier CD observations remain useful for comparison.

- **Crestfall.** The CD's 0x47ed4 checks opposing transports, shipyards
  and platforms. Wargus checks completed Orc transports, shipyards and
  refineries owned by slot zero. The initial port has one transport,
  four yards and three refineries. The objective text in the English
  and Russian briefing and F10 menu follows this change. The Human 12
  spell mask changes from `0x1000db` to `0x1003db`, enabling Polymorph
  and Blizzard research at the mage tower.
- **Lordaeron.** Wargus counts hostile players with any surviving
  non-wall unit, including a tanker, transport or flying scout. On
  both maps the player's last unit or building keeps the player in
  the game. Network games retain the separate CD elimination rules.
- **Healing and Exorcism.** A paladin spends six mana per missing HP
  or four per undead HP on the selected unit. The CD's 40 HP limit
  at 0x39336 and ring scan at 0x39388 do not apply. With 255 mana the
  paladin heals 42 HP. Killing a three-HP target uses 12 mana and
  leaves other nearby undead unharmed.
- **Passengers.** Flame Shield costs 50 mana and spawns five effects
  lasting 600 through 628 tics at seven-tic intervals. Each one follows
  the transport while the subject is aboard, then follows the passenger
  again. The carrier is excluded from that shield's damage. In a
  96-tic test the adjacent ship loses 60 HP. Manual casts can stack.
  An invisible demolition squad can board and land alive. Unholy Armor
  kills a volatile target immediately. On an unprotected unit with 101 HP
  the same spell leaves 51 HP and grants protection for 500 tics.
- **Movement and targeting.** Haste and Slow each replace the opposing
  effect for 1,000 tics. The 128-pixel transport route takes 126 tics
  slowed and 64 at either normal speed or with Haste. Its movement
  waits are already at the one-tic minimum. Unit spells follow the
  target. Blizzard and Death and Decay use the selected cell even if a
  ship moves away, with five fields of eleven delayed effects per volley.
- **Navigation.** The CD boarding range and six-slot handoff still
  apply. The local ship can now choose a berth connected to both
  the passenger's land region and its own sea region. Lumber workers
  retry from their current position after a failed route. Friendly
  flyers reserve separate destinations and idle flyers separate on
  the air layer. This still permits crossing paths in flight.

Run `test_campaign data/WAR2 --fleet`, `test_obj_human --fleet`,
`test_transport`, `test_naval`, `test_animation`, `test_ai`, `test_harvest`
and `test_movement` with dummy SDL video and audio. The
[campaign report](WAR2_PORTAL.md#two-naval-missions-with-spellcasters)
separates the staged checks from two full games. Exact frame timing
against a running Stratagus build and other strategies remain unverified.

## Converging in the Orc 1 starting area (2026-12-18)

**Confirmed in open-rts.** Load MAINDAT entry 193 (archive SHA-256
`eef9189547acd7171367d0a9dd37fb3f3f246bdd19cb6ce085bef90dd20c0afb`).
Select the three initial grunts and right-click (25,19), using zero-based
cells. The second grunt was assigned (25,18), already occupied by the
peon. In 19 tics its facing switched twelve times between west and
northwest, including five immediate reversals. From the same opening,
(27,16) exhausted eight replans and (25,15) still had a moving order
after 630 tics. The isolated diagonal walk and CD travel times passed.

**Engine adaptation.** The raw destinations from 0x3653c and 0x3668c
remain intact. To resolve overlaps, prefer the closer approach among
equidistant land slots and check idle occupancy before committing a
route. The alternate clicks (25,17) and (26,18) can otherwise shift a
different slot onto the peon. Keep AI ferry staging separate. Applying
this preference to every ground order left a soldier behind in
`test_transport`. The CD's tie-breaking rule remains unknown.

With dummy SDL video and audio, run `test_campaign data/WAR2` for all
five clicks. All 15 grunts arrive without an immediate facing reversal.
`test_movement` checks the original formation digests, `test_animation`
checks 102 travel times and `test_transport` lands all six troops on
both the free and contested shore.

**Correction for single orders.** Restrict idle-cell reassignment to
formations. A solo Move retains its explicit destination even if a unit
is there when the order arrives. Applying the same reassignment to solo
orders changed the Lordaeron replay checksum to `6de11a88`. Restricting
only that step restores `9144e64e` at tic 247835 and preserves the five
Orc 1 checks. Run `test_movement` and the two local fleet recordings
with `--demo-check` to verify the result.

The effect state table keeps the CD launch marker, pixel movement and
post-flight rows separate from current endpoint, bounce and spell runs.
Effect animation rows and wait counts are stored in the shared actor
state. Disk and peer snapshots with an active effect in the old
`W2_EFFECT_STATE` layout are rejected because that state number does
not identify a phase. Legacy CD replay commands still start new shots
with the native launch and impact rules. Existing demo recordings carry
an initial signature of the previous state table. The new effect states
change that signature. A recording made before the change needs a
signature and checksum migration to pass the playback fingerprint
and terminal consistency checks.

On ALAMO.PUD the CD projectile fixture passes all 42 flight traces and
1,092 blast samples. The separate unit-animation fixture still records
`4009e1d7` for death slot 1, speed −1, cargo 0, where the expected
digest is `82d35000`. This mismatch also occurs before the effect state
change.
