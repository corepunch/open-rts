# open-rts

![Dark Reign, Dark Colony, 7th Legion, KKnD, Warcraft II, and StarCraft](docs/screenshots/games.jpg)

`open-rts` is a shared C engine for recreating sprite-based real-time strategy
games of the 1990s. One simulation, one indexed renderer, one menu toolkit, and
one lockstep network loop serve every title. Each game is a directory that
decodes that title's own retail files and fills in the behavior those files
do not share.

The games are Dark Reign: The Future of War, Dark Colony, 7th Legion,
KKnD (Krush, Kill 'N' Destroy), Warcraft II, and StarCraft. You supply a legitimate
copy of the retail data under `data/`. The engine does not ship those assets,
and it does not convert them to a private format.

This is a preservation project. The aim is to keep these games runnable,
readable, and playable against the computer or with friends on a LAN, without
rebuilding a period-correct machine or an abandoned network stack.

## Contribute

The [documentation site](https://corepunch.github.io/open-rts/) covers the
engine architecture, adding a game, and the complete Rustfront roster. Its
Markdown source is in [docs/](docs/).

Contributors are very welcome. If you'd like to playtest, report a bug, or
help with the code or documentation, we'd love to hear from you.

Pick a classic RTS you want to work on. You can improve an existing game by
reproducing a retail behavior, implementing a missing feature, or fixing a
bug. You can also bring another classic RTS to the shared engine and propose
a first playable map.

Start with the [contribution guide](CONTRIBUTING.md) for game directories,
retail data paths, build and test commands, and how to propose a new game.

## Why it is built this way

The layout follows Doom, Heretic, and Hexen. Those engines stayed small
because the interesting data was compiled in, and the loop that advanced it
was ordinary C:

- `G_*` coordinates a game, `P_*` owns the simulation, `R_*` draws, `W_*`
  reads files, and `HU_*` owns the HUD.
- A unit is an `mobj_t` on one thinker list. Its animation and behavior are a
  row in a `state_t` table. When a state is entered, its C action runs.
- Simulation advances in fixed tics. Rendered frames are separate. Network
  play exchanges each player's commands for a tic and waits until every peer
  has that tic. Positions are not synchronized.

Shared code is added when two games already do the same thing. A loader, a
mission script, or a sidebar that is shaped like one retail game stays in
that game's directory.

Gameplay tables are C. A unit's numbers, its animation, and the function
that runs when that animation starts are all in one translation unit. The
compiler checks the field names. A wrong type is a build error. There is no
plugin registry and no embedded language. Original assets are decoded
directly into the indexed images the renderer already draws.

C99 designated initializers are the configuration language. You name the
field, you nest the struct, and every field you leave out is zero. The
Warcraft II footman is a row in `games/warcraft-2/info.c`. `.grp` is an index
into retail `MAINDAT.WAR`, the same GRP the 1995 game drew. The row in the
file also stores reaction range, points, and the rest of the native block;
these are the fields that line up with the Lua further down:

```c
[MT_FOOTMAN] = { /* PUD 0: unit-footman */
    .doomednum = 1, .spawnhealth = 60,
    .name = "footman", .label = "Footman",
    .w2 = {
        .projectile = W2_FX_NONE,
        .flags = W2_MOBILE | W2_COMBAT,
        .footprint = {1, 1}, .box = {31, 31},
        .grp = {45, 0, 0, 0},
        .speed = 10, .armor = 2,
        .basic_damage = 6, .piercing_damage = 3,
        .sight = 4, .attack_range = 1,
        .costs = {.time = 60, .resources = {600, 0, 0}},
        .food = {0, 1},
        .attributes = W2_ORGANIC | W2_RECT_SELECT | W2_CAN_ATTACK,
    },
},
```

The moving state in `games/starcraft/info.c` is the same kind of row.
`.action` is a function, so the debugger lands in `A_Chase` when the state
is entered:

```c
states[walk] = (state_t){
    .sprite = i, .tics = 1, .action = A_Chase,
    .nextstate = walk, .group = 2,
};
```

Policy that would otherwise be a pile of globals is one struct. This is the
Warcraft II `gameinfo_t` in `games/warcraft-2/info.c`:

```c
game_info = (gameinfo_t){
    .sprnames = (const char *const *)sprnames,
    .sprite_count = W2_SPRITE_COUNT,
    .states = states,
    .state_count = W2_STATE_COUNT,
    .mobjinfo = mobjinfo,
    .mobj_type_count = W2_MOBJ_COUNT,
    .null_state = 0,
    .state_coord_mode = RTS_STATE_COORDS_GROUND_OFFSET,
    .selection_marker = { .style = SELECTION_STYLE_DEFAULT },
    .draw_underlays = w2_draw_selection,
    .draw_overlays = w2_draw_buffs,
    .policy = { .input = INPUT_RIGHT_CLICK_ORDERS, .sight = SIGHT_RADIAL,
                .select = SELECT_ANY, .f10 = F10_CONTROL_MENU, .turning = TURN_INSTANT },
    .sound = &w2_soundinfo,
    .draw_fog = w2_draw_fog,
};
```

[Stratagus](https://github.com/Wargus/stratagus) throws that away and then
rebuilds it badly. Wargus describes the same footman in Lua, and the picture
is a PNG that an extractor wrote out of the GRP:

```lua
DefineUnitType("unit-footman", { Name = _("Footman"),
  Image = {"file", "human/units/footman.png", "size", {72, 72}},
  Animations = "animations-footman", Icon = "icon-footman",
  Costs = {"time", 60, "gold", 600},
  Speed = 10,
  HitPoints = 60,
  -- ...
  Sounds = {
    "selected", "footman-selected",
    "acknowledge", "footman-acknowledge",
    "ready", "footman-ready",
    "help", "basic human voices help 1",
    "dead", "basic human voices dead"} } )
```

[Stargus](https://github.com/Wargus/stargus) is the same pipeline with the
conversion left in the open. `ImagesConverter` reads the retail GRP, and
`Grp::save` stitches it into a PNG (`SaveStitchedPNG`). The converter then
emits a Lua file whose only job is to remember the path of the PNG it just
wrote. Stratagus boots, interprets the Lua, and `CGraphic::Load` hands the
file to SDL_image:

```cpp
mSurface = IMG_Load_RW(CFile::to_SDL_RWops(std::move(fp)), 1);
```

So a 256-color sprite is rewritten as a PNG, named from a script, parsed by
Lua, and decoded back into pixels by libpng.
Stratagus also ships `png2stratagus`, whose own comment tells you to paint
an RGBA image in Gimp, quantize it to 227 colors, and run the tool so the
engine will accept the palette. The palette was already in the GRP.

`games/starcraft/w_assets.c` reads that GRP. Frame offsets, the RLE of each
row, and the 17-facing mirror stay indexed. Nothing is resampled, and
nothing is handed to another language on the way to the framebuffer.

[OpenRA](https://github.com/OpenRA/OpenRA) does the same kind of damage with
YAML. A rifleman is a pile of trait names, inherited from `^Soldier` and
merged at startup:

```yaml
E1:
	Inherits: ^Soldier
	Inherits@EXPERIENCE: ^GainsExperience
	Inherits@AUTOTARGET: ^AutoTargetGroundAssaultMove
	Valued:
		Cost: 100
	Health:
		HP: 5000
	Mobile:
		Speed: 54
	Armament:
		Weapon: M16
	WithInfantryBody:
		IdleSequences: idle1,idle2,idle3,idle4
```

Supporting that meant writing a language. `OpenRA.Game/MiniYaml.cs` is a
parser, a string pool, an inheritance walker, and a deletion syntax: a key
that starts with `-` removes a trait a parent already added. The engineer
in that same file is `E6`, and it deletes an inherited attack with
`-AttackFrontal`. `FieldLoader` then reflects the surviving
strings onto C# objects. A misspelled field is a runtime exception. The
equivalent mistake in the footman row above is a compiler error, and the
field you did not mention is zero rather than "whatever `^Soldier` last
merged".

Lua and YAML are fine for a project whose point is user mods. They are a
strange foundation for a program whose job is to do what a 1990s executable
already did in C.

## What the tree contains

```text
driver/             startup, the main loop, file and image I/O, lockstep net
game/               level lifecycle, commands, the shared save format
play/               thinkers, movement, pathfinding, sight, combat, production
render/             the 8-bit map, sprites, fog, and viewport
hud/                menu and HUD widgets, shared multiplayer screens
interface/          the SDL window and the indexed-framebuffer present
sound/              channels and the listener, over a small mixer
games/<id>/         one retail game: loaders, tables, actions, screens
include/engine.h    the engine and the names a game must define
include/<id>.h      what tests and tools call on that game
tests/              headless suites, linked against one game at a time
tools/              C extractors and table generators; not part of the runtime
docs/               per-game findings, formats, and fidelity limits
data/               retail files you provide (gitignored)
```

`make` builds one binary per game. The engine sources are compiled into each one
with that game's directory on the include path. `build/bin/dark-colony` is
the Dark Colony program; it cannot load Warcraft II. Adding a file under
`games/<id>/` or under an engine directory picks it up automatically.

Reference checkouts (Doom, OpenDR, OpenKrush, Wargus, Stargus, and others)
live in `reference/` and are gitignored. Provenance is in
[REFERENCES.md](REFERENCES.md).

## What the engine does

The engine owns the parts that are the same once a map is a grid of cells
and a unit is an object with a state:

- An 8-bit framebuffer. Terrain, sprites, fog, and chrome are indexed pixels.
  Palette lookups happen at draw time, so water can cycle colors without a
  second copy of the tiles. SDL uploads that buffer as one texture.
- The thinker loop. Objects are allocated, linked, and removed the way Doom
  removes them. `P_Ticker` advances movement, combat, production, and mission
  scripts on the tic.
- Orders. Selection, movement, attack, harvest, and production enter as
  commands. The same commands drive the window and the headless tests.
- Pathfinding and sight on the game's cell grid, and a fog-of-war calculation
  the game paints in its own tiles.
- Menu and HUD behavior. A screen is a `menu_t` of `menuitem_t` rows. The
  engine hit-tests, keeps focus, edits text, scrolls lists, and draws. A
  game describes the screen; it does not run its own responder loop.
- Lockstep networking in `driver/d_net.c`, and the shared create, browse,
  join, and lobby flow in `hud/m_net.c` for games that use it.
- A saved-game format in `game/g_save.c` for the level and its objects.
- A computer-player scheduler (economy, defense, attack waves, a build
  ladder). The game answers which products exist and how to buy them.

Rendering reads simulation state. It does not decide who won.

## What a game supplies

A game is `games/<id>/`, linked as its own binary. `-I./games/<id>` makes
that directory's `info.h` and `mobj_data.h` the headers the engine includes.
The engine calls the functions below by name. Nothing is registered at
startup.

**Identity.** `g_game_id`, `g_game_name`, the default data root, map, and
sprite, the map cell size (`g_cell_w`, `g_cell_h`), and the `actor_types`
table.

**Two object tables.** `info.h` defines `mobjinfo_t`, sprite names, state
numbers, and type numbers in the Doom shape. `info.c` fills `states[]`,
`mobjinfo[]`, and a `gameinfo_t`. `mobjinfo` is the type's state entry
points (spawn, walk, attack, death). `states[]` is the animation: sprite,
frame run, duration in tics, the action called on entry, and the next state.
`gameinfo_t` tells the renderer how selection is drawn, whether the right
button issues orders, how fog is painted, and whether the game has sound.

**Stats, as C.** `actor_types` is an array of `mobjtype_t`. A row is speed,
hit points, sight, weapon, harvest, footprint, and trait flags such as
`MF_MOBILE`, `MF_ATTACK`, and `MF_HARVESTER`. The numbers are taken from the
retail data and written as literals. The running game does not re-read a
binary stat table to spawn a unit.

**Fields that belong to one game.** `mobj_data.h` defines
`MOBJ_GAME_FIELDS`, which is pasted into `mobj_t`. An empty macro is a
complete implementation. Dark Colony uses it for dropship payloads; Warcraft
II uses it for lumber, construction, and spells. Those fields have one owner,
the object, and they live until the thinker is freed.

**Loaders.** The game turns retail bytes into the engine's containers.

- `G_DoLoadLevel` fills a `level_t`: dimensions, tile ids, the blocked mask,
  resources, and any mission pointer the map owns.
- `P_LoadThings` spawns the map's starting objects.
- `W_LoadAssets` and `R_InitSprites` decode tiles and sprites into the shared
  indexed images.

Native coordinates stay native until the screen edge. Dark Colony's world
axis runs upward; the other five games run downward. The Makefile sets that
with the binary. Loaders do not flip the map to match another game.

**Screens.** `G_InitMenus`, `G_ControlPanel`, and `G_ShutdownMenus` build the
front end. `G_InitHUD` and `G_ShutdownHUD` build the in-game panel. Both are
`menu_t` tables. Pictures the table cannot express use an `ownerdraw`
callback. `G_WorldViewport` is the rectangle of the window that shows the map.

**Production and the mission.** A product table records cost, producer, time,
and prerequisites. `G_UpdateProduction` advances queues during play.
`G_MissionTicker` advances the script attached to the level, and
`G_MissionState` reports an active game, a win, or a loss. `G_AiInterface`
connects the shared computer player, or the game keeps that logic itself.

**Actions.** Anything an animation does is `void Action(mobj_t *actor)`,
stored on the state. Spawning does not call the action; entering the state
does.

A game that must save more than the level and its objects defines
`G_SaveExtraSize`, `G_SaveExtra`, and `G_LoadExtra`. The engine copies are
weak and store nothing. Dark Colony uses its own saver to include the mission
script. Both loaders accept only the current format. When a stored layout or
its meaning changes, bump the save version or the game's `G_SaveLayout` tag.
Leave older files on disk and reject them without changing the running match.

A game with retail audio fills a `soundinfo_t` and points `gameinfo_t.sound` at it.

<a id="the-six-games"></a>
## The games

| Game | Binary | Retail data | What that directory decodes |
| --- | --- | --- | --- |
| Dark Reign | `build/bin/dark-reign` | `data/REIGN/dark` | `.SCN` / `.MAP`, `.TIL` tiles, `.SPR` sprites, `SHELL.RLD` menus |
| Dark Colony | `build/bin/dark-colony` | `data/DCOLONY` | `.MAP`, `.SPR`, `.FIN` animation, `SOUND/` |
| 7th Legion | `build/bin/7legion` | `data/7LEGION` | `GFX/*.BIM` sprites and tiles, mission maps |
| KKnD | `build/bin/kknd` | `data/KKND` | `.LVL` containers, `MAPD` terrain, `MOBD` sprites, `UNITS.CFG` |
| Warcraft II | `build/bin/warcraft-2` | `data/WAR2` | `.PUD` maps, `DATA/MAINDAT.WAR` |
| StarCraft | `build/bin/starcraft` | `data/STARCRAFT` | unpacked `CHK`, `GRP`, `PCX`, `FNT`, `DAT`, `TBL`, terrain |
| Z | `build/bin/z` | `data/Z` | `.MAP` levels, native sprites and animation |
| Dune 2000 | `build/bin/dune2000` | `data/DUNE2000` (see [layout](docs/D2K_DATA.md)) | `.MAP` / `.MIS`, `TILEDATA.BIN`, indexed terrain and object sprites |

### Dark Reign

The shell is the retail one: `SHELL.RLD` art and the `SHELLCFG.H` layout.
**Single Player → Start New Game** shows the mission map; pick a faction and
**Launch** from the briefing. **Instant Action** is the skirmish setup.
**Multi Player → Local Area Network** lists games; **Create Game** and
**Manual IP** reach the lobby, where each player sets side and team and
presses **READY**. In a level, Escape or the HUD **MENU** button opens the
options screen.

The campaign starts from the Freedom Guard mission data, with construction
crews, transporters, and the authored product list. Ground and hover
harvesters, the native HUD chrome, and route waypoints are in. Passenger
transports, phasing, and the full mission state machine are tracked in
[docs/DR_DEVELOPMENT_STATUS.md](docs/DR_DEVELOPMENT_STATUS.md). Findings:
[docs/DR_EXE_FINDINGS.md](docs/DR_EXE_FINDINGS.md).

```sh
make dark-reign
build/bin/dark-reign data/REIGN/dark scenario/FIXED/M01F/M01F.SCN ucfcnst0.spr
```

### Optional game media

See [movie and audio support](docs/MEDIA.md) for per-game formats, menu
controls, configuration, library notices and tested disc layouts.

### Dark Colony

Pan with WASD or the arrow keys. Use Shift+M for Move Only, Shift+A
for Move & Attack, Shift+S to stop and Shift+W to start marking a patrol.
Confirm with Enter, right-click or another click on the first or last
point. Escape cancels the draft. A single destination is a one-way order.

An optional [combined installation with The Council Wars](docs/DC_COUNCIL_WARS.md)
adds the Human and Gray expansion campaigns. With both games installed,
`make test-dark-colony-campaign TEST_JOBS=8` exercises all 30 base
missions, 14 tutorials and 16 expansion missions through victory. The
tests use map knowledge and issue ordinary orders. See [coverage and
limits](docs/DC_EXE_FINDINGS.md#campaign-coverage-with-ordinary-orders)
for the separate debrief checks and remaining differences in the AI.

Build with `make MOVIES=1 build/movies/bin/dark-colony` to play supported
[AVI cutscenes](docs/DC_COUNCIL_WARS.md#movies) using the bundled CPU
decoders. FFmpeg is an optional alternative. The default build omits movies.

Dark Colony is very close to completion. We've played several sessions with
friends over LAN and had a great time.

Dark Colony is the game the engine is being matched against first. When a
generic mechanism and `DC.EXE` disagree, `DC.EXE` wins.

The native main menu is implemented. **New Campaign** asks for Human or Gray
and a leader name, then **Start Campaign → Next → To Battle**. Training uses
the same setup. Escape opens the menu and pauses a single-player game.
**Load Game** reads engine saves from the in-game Save dialog. Those saves
store thinkers, production, resources, fog, alliances, the computer player,
mission progress, and the camera. They are a versioned engine format, tied
to the map and the state tables, and they are not `DC.EXE` save files. Saves
and `settings.cfg` live in SDL's `open-rts/dark-colony` preference directory.
`OPEN_RTS_USER_DIR` overrides that directory.

The third sidebar tab is Quit (Q), Save (F11), Options (O), Allies, Pause
(T), and Objectives (J). Allies lists players in their original slots. Peace
and shared vision are reciprocal. The transfer button sends 1000 credits when
the sender has more than that. Sounds are the retail set: acknowledgements,
weapons, deaths, dropships, ambience, and button clicks, faded by distance
from the view. `--nosound` disables them.

```sh
make dark-colony
build/bin/dark-colony -map=SCENARIO/HUMAN/HUMAN01.MAP
```

Findings: [docs/DC_EXE_FINDINGS.md](docs/DC_EXE_FINDINGS.md).

### 7th Legion

The directory loads `BIM` sprites and tiles and the mission map, and it
spawns the units whose stats have been taken from the retail data. Production
uses the shared queue on a plain sidebar. The front end is the engine's
simple menu, not a decoded retail shell. Unit coverage and the mission
encoding are in [docs/7LEGION_EXE_FINDINGS.md](docs/7LEGION_EXE_FINDINGS.md).

```sh
make 7legion
```

### KKnD

A `.LVL` supplies the `MAPD` terrain layers, the embedded palette, and the
`CPLC` placements, including the opening camera. `MOBD` sprites come from
`SPRITES.LVL`, with the native stand, attack, and walk sequences. Stats for
the actor table come from `UNITS.CFG`. Product costs, producers, and research
are C rows imported once from the OpenKrush rules and drawn on the engine
HUD. The retail sidebar and font are not reproduced.
[docs/KKND_EXE_FINDINGS.md](docs/KKND_EXE_FINDINGS.md).

```sh
make kknd
```

### Warcraft II

The binary opens `data/WAR2` and defaults to `ALAMO.PUD`. Menus come from the
retail dialog records. The left panel, fog tiles, gathering, construction,
combat, repair, transport, and spells live in `games/warcraft-2/`. Orders are
on the right button. Sound is the retail set. Multiplayer uses the shared
session, dressed with the Warcraft panel. Extra save data (dice and campaign
progress) goes through `G_SaveExtra`.

```sh
make warcraft-2
build/bin/warcraft-2 --map SOME.PUD
```

Both races have objectives for the 14 original and 12 Beyond the Dark Portal
missions. The CD build supplies the base restrictions, in-game messages
and score labels. Crestfall also permits Polymorph and Blizzard. Its Wargus
objective counts Orc shipyards, refineries and transports. In the final Orc
mission the last enemy tanker or scout still counts as an opponent.
New games use the Wargus unit and research defaults. Explicit PUD
patches still take priority. AIPL selects the computer program unless
the host or solo player chooses another strategy. Saves retain program
positions and counters. The campaign browser offers five difficulty
levels, free mission selection, Continue and personal best scores.
Training, research and building upgrades use the Stratagus action clock.
Training charges for each queued unit immediately. Only units in play
consume food. When a completed unit is waiting for food, select the
building to see the warning. Finish a farm to release the unit, or
cancel the order for a full refund.
See [campaign checks and limits](docs/WAR2_PORTAL.md) and
[executable findings](docs/WAR2_EXE_FINDINGS.md) for what has been verified.
Run `test_campaign data/WAR2 --soak` for opening simulations and save checks.
Run `test_match --opening` for a two-process UDP match from one worker to
surrender and `test_match --supply` for a paid queue waiting on a farm.
Run `test_match --allies` for a two-player test of deliberate attacks on
friendly targets and buildings. Allow several minutes and set
`SDL_VIDEODRIVER=dummy` for tests.

#### Reproduce orders and network problems

The full suite needs the CD 2X 1.3 expansion archives and loose multiplayer
maps. Place the expansion's `DATA/`, loose maps and `PUDS/MULTI/` under
`data/WAR2X/` or set `WAR2_TEST_ROOT` to its installation directory.
Run `make check-warcraft-2-data` to verify the layout. The game still uses
`data/WAR2`. See [Warcraft II test data](docs/WAR2_DATA.md#test-data-and-edition-checks).

`make warcraft-2-checks` builds the game and writes a list of the current
test binaries to `build/bin/tests/warcraft-2/tests.list`. Run the following
from a working directory containing `data/WAR2`. The catalog also audits
100 unit types and 19 spell definitions if `reference/wargus` is present.

```sh
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
tests=build/bin/tests/warcraft-2
"$tests/test_catalog"
"$tests/test_orders"
"$tests/test_transport"
"$tests/test_random_orders" --seed 42 --orders 5000 --output build/orders.json --demo build/orders.ortsdemo
build/bin/warcraft-2 --nosound --demo-check build/orders.ortsdemo
"$tests/test_campaign" --play 26h 145000
"$tests/test_stress" --players 4 --units 500 --ticks 300 --seed 571 --delay 0 --loss 0 --outage 0
"$tests/test_stress" --players 4 --units 500 --ticks 300 --seed 571 --delay 50 --loss 10 --outage 2500
```

The seeded test sets up an EARS beach encounter and checks every tic
against a second simulation interrupted by save and restore. On failure
it tries up to 32 deletions of command blocks while retaining the failing
condition. Keep the seed and order count alongside the demo. Demo playback
checks commands, while repeating the seeded test also checks the restores.

Compare the last confirmed hashes of both UDP runs. The stress fixture
starts 2, 4 or 8 local processes on 3VS5.PUD. The number of fighters is
the total across all seats. Delay is in milliseconds per direction. Loss
is in percent and also enables duplicate packets. The optional
`--endurance` raises the health of seven in eight fighters to keep the
battle active. At 200 percent game speed, 216000 tics take at least one
hour. The driver reports tics per second and peak resident memory per
player. The native stress test runs without graphics.

#### Naval scenarios and replays

To focus on the two naval missions, run the following from the repository root
after building the Warcraft II test binaries.

```sh
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_campaign data/WAR2 --fleet
env SDL_VIDEODRIVER=dummy build/bin/tests/warcraft-2/test_obj_human --fleet
```

In an offline game you can address archived maps by name. For example,
`build/bin/warcraft-2 --map campaign-level12h.pud` starts Crestfall and
`--map campaign-level14o.pud` starts The Fall of Lordaeron. Add
`--record-demo match.ortsdemo` to record orders. Run the same binary with
`--play-demo match.ortsdemo` to watch or `--demo-check match.ortsdemo`
to check the final tic and consistency hash. Each player supplies the
matching game data. A loose PUD of the same name takes priority.

The single-player menu can also record new games. Replays lists up to
64 recordings in the save directory. ORTSDEMO2 includes the launch
settings. Opening ORTSDEMO1 selects the earlier rules and consistency
checks until playback ends. Both formats need the matching map and
archive files.

| Control | Action |
| --- | --- |
| Drag across troops and buildings | Select only the troops, including workers |
| Drag across buildings alone | Select a single building or a group of barracks of the same type |
| Ctrl + A | Select your visible mobile units |
| Shift + order | Append a task for each unit in the selection |
| Alt + Shift + placement | Place another construction site |
| Double-click or Ctrl + click | Select visible units of the same type |
| Ctrl + digit, Shift + digit, digit | Store, extend or recall a group |
| Wheel over portraits or click the page strip | Browse nine portraits at a time without reducing the group |
| Right-click with a production building selected | Set a rally order for recruits |
| Ctrl + repair or eligible spell button | Toggle automatic use |
| X on an air scout | Explore |
| A, then left-click a friendly unit or building | Order an explicit attack on that target |
| Esc on a construction site | Cancel construction and recover 75 percent of its cost |
| D on a demolition squad or sappers | Detonate at the current position, damaging nearby friendly units too |
| Alt + I, Space | Find an idle worker or jump to the last alert |
| Shift + F2 through F4, then F2 through F4 | Store and recall camera positions |
| Ctrl + T, Alt + C | Track or center the selected units |
| F9, Enter, Shift + Enter | Diplomacy, general chat, team chat in LAN |

See [LAN setup and recovery](docs/NETWORK.md#warcraft-ii-lobby-and-match-controls).
The flying machine and zeppelin scout. Each naval transport carries six
land units.

### StarCraft

The original animated main menu is the front end. **Single Player** reads a
race's briefing and starts that campaign. **Multiplayer** opens the original
connection and chat screens over a TCP melee; each player picks Terran, Zerg,
or Protoss. The right button moves, attacks, and gathers. The command card
builds, trains and morphs: Zerg larvae, eggs and building tiers, creep and
psi are simulated, and so are add-ons, Bunkers, siege mode, Carrier and Reaver
hangars, Archons, research and a subset of abilities. The command card also offers
Hold Position, attack-move, Patrol, Return Cargo and SCV Repair. Campaign missions
run the shared computer player. Native repair reach, Terran lift/land, Follow,
full transports, several abilities, save/load, gameplay audio and complete retail
script behavior remain unfinished. See the
[completeness audit](docs/BLIZZARD_COMPLETENESS_AUDIT.md) and
[docs/SC_EXE_FINDINGS.md](docs/SC_EXE_FINDINGS.md).

Runtime files are unpacked retail assets. The game does not open an MPQ.
`make starcraft-unpack` extracts a disc image from
`data/STARCRAFT/StarCraft.iso` into `data/STARCRAFT/`. The importer needs
CMake, StormLib, zlib, bzip2, and bsdtar; pinned sources are listed in
[REFERENCES.md](REFERENCES.md#starcraft--stargus-2026-10-08). Byte layouts:
[docs/SC_FORMATS.md](docs/SC_FORMATS.md).

```sh
make starcraft
build/bin/starcraft --map install/campaign/terran/terran01/staredit/scenario.chk
make starcraft-catalog    # browse the 228 retail unit slots with [ and ]
make test-starcraft
```

### Z

The default map is `LEVEL01/LEVEL01.MAP`. Format details and executable
findings are documented in [docs/Z_FORMATS.md](docs/Z_FORMATS.md) and
[docs/Z_EXE_FINDINGS.md](docs/Z_EXE_FINDINGS.md).

```sh
make z
```

### Dune 2000

Open-RTS runs installed Dune 2000 maps through the shared engine. The
front end offers campaign and skirmish map selection. Campaign maps
spawn their preplaced units and buildings with native indexed art.

```sh
make dune2000
build/bin/dune2000 --map Missions/A1v1.map
make test-dune2000
```

See the [setup, data layout, and smoke checks](docs/D2K_DATA.md) and the
[pinned source references](REFERENCES.md#dune-2000).

## Build

SDL2 must be visible to `pkg-config`. A C11 compiler is enough for every
binary except the StarCraft unpacker.

```sh
make
make dark-reign
make dark-colony
make 7legion
make kknd
make warcraft-2
make starcraft
```

`make run` and `make mission-1` / `make mission-2` start Dark Reign.

### Embedding in another application

`make PLATFORM=embedded rustfront` produces `build/lib/libopen-rts-rustfront.a`.
Omit the game ID to build one library per title. The host supplies input,
timing, indexed video output and optional stereo audio and UDP callbacks.
See the [C interface](include/rts_embed.h) and [host example](docs/EMBEDDING.md).
The default desktop and Android builds still use SDL.

### Android

Android 6.0 or newer is supported on ARM64 devices and x86-64 emulators.
Each game has its own app. Releases include signed `open-rts-<game>-android.apk`
files alongside the desktop archives. Install the APK, open it, select
**Import game data ZIP**, and then **Play**. The ZIP must contain the same
`data/<game>/` tree used on desktop, for example `data/DCOLONY/SCENARIO/...`.
Retail files are supplied by the player and are not embedded in the APK.
File names are case-sensitive. StarCraft needs unpacked assets, as on desktop.
Imported files live in private app storage; clearing storage or uninstalling
removes them. Touch supplies left-click and drag; a mouse and keyboard are
recommended, especially for games that use right-click orders.

To build locally, install JDK 17 and the Android SDK command-line tools,
set `JAVA_HOME` and `ANDROID_HOME`, and initialize the pinned SDL2 submodule:

```sh
git submodule update --init --depth 1 third_party/SDL
sdkmanager 'platforms;android-35' 'build-tools;35.0.0' 'ndk;28.0.13004108' 'cmake;3.22.1'
make android                                    # all games, debug APKs
make android ANDROID_TASK=assembleDarkColonyDebug # one game
```

Other flavor names are `DarkReign`, `Legion`, `Kknd`, `Warcraft2`, `Starcraft`,
and `Z`. APKs are under `android/app/build/outputs/apk/`. Android Studio can
also open the `android/` directory. The wrapper pins Gradle 8.11.1; CMake
builds the existing C engine with SDL 2.32.10. Native libraries use NDK r28
for 16 KB page support. Desktop builds do not require the submodule or SDK.

The Android workflow builds both native architectures, runs Android lint,
and verifies APK signatures and native library packaging for every game on
pull requests. CI artifacts are installable debug builds. Published releases
and manual runs of the Release workflow build the selected tag and attach
release APKs signed with these repository Actions secrets:

- `ANDROID_KEYSTORE_BASE64`: base64-encoded release keystore.
- `ANDROID_KEYSTORE_PASSWORD`: keystore password.
- `ANDROID_KEY_ALIAS`: signing key alias.
- `ANDROID_KEY_PASSWORD`: signing key password.

Keep that key for future updates. Release builds fail if signing secrets are
missing. For local signed builds, export `ANDROID_KEYSTORE_PATH` pointing to
the keystore plus the three password/alias variables above, then run
`make android ANDROID_TASK=assembleRelease`. Without them, local release
builds are unsigned. Pass `-PversionCode=<integer> -PversionName=<tag>` to
Gradle for a local release version; CI uses the source commit timestamp (seconds since 2020-01-01)
and release tag. Debug and release apps use different signing keys, so remove
a debug installation before installing a release APK with the same app ID.

Passing a map on the command line skips the front end and loads that map.
`--map <path>`, `--map=<path>`, and a positional map argument all do this.
`--check` and `--screenshot` load without a window and force the software
present path. A `--screenshot` with no map captures the main menu.

```sh
env SDL_VIDEODRIVER=dummy build/bin/dark-colony --check
env SDL_VIDEODRIVER=dummy build/bin/warcraft-2 --screenshot /tmp/war2.bmp
```

## Window

Every game opens at 1280×960. The HUD and menus are drawn at 2×. Terrain and
unit sprites stay at their retail pixel size, so the window shows twice the
retail view in each direction. Resizing changes the world framebuffer. The
UI scales by a whole number. `--window 640x480` is the retail UI size.

`RTS_NATIVE_WORLD` is on by default. `make clean && make NATIVE_WORLD=0`
restores a fixed 640×480 framebuffer scaled up to the window.

`--software` selects SDL's software backend for the texture upload. The map
is indexed pixels either way. Use it when a GPU driver paints every cell with
the same tile.

## Controls

Dark Reign, Dark Colony, 7th Legion, and KKnD:

- Left click selects a friendly unit, or orders the selection to move, attack,
  or harvest
- Left drag box-selects; Shift-click adds to the selection
- Right click clears the selection
- WASD, arrows, middle drag, and the wheel pan the camera
- `G` toggles the grid; `Ctrl+A` selects everything you own

Warcraft II and StarCraft keep selection on the left button and put move,
attack, and gather on the right button (`gameinfo_t.policy.input`).

Alt-click debug-spawns an enemy from `g_debug_enemy_type`.

## Network

Host and join are engine commands. Both processes need the same build and the
same retail data. The host chooses the map and the slots.

```sh
build/bin/dark-colony --player-name Alex --host --map SCENARIO/MPLAYER/D2PLAY01.MAP
build/bin/dark-colony --player-name Sam --join 192.168.1.10
```

Set `OPEN_RTS_PLAYER_NAME` for a default name across games. The command-line
option takes precedence. Embedded hosts can also supply `--player-name` through
`RtsConfig.argv`. Dark Colony lets both players edit their names on its LAN
screen. The host name appears in the list of available games.

`127.0.0.1` runs two windows on one machine. `J2PLAY01.MAP` is human versus
human. `--players 4` with `SCENARIO/MPLAYER/J4PLAY01.MAP` is four players.
Dark Colony, Dark Reign, Warcraft II, and StarCraft each present that session
with their own screens. Setup, the protocol, and the tests are in
[docs/NETWORK.md](docs/NETWORK.md).

## Tests

```sh
make test
make test-soak
make test-starcraft
```

`make test` runs the headless model, loader, per-game, and short network checks
in parallel with a five-second budget per test. Set `TEST_JOBS` or
`TEST_BUDGET` to change the parallelism or budget. `make test-soak` runs the
full-game AI simulations, complete Dark Colony menu animation and LAN checks,
and longer network sessions with a longer budget. `make test-network` runs
all network cases by themselves.
The suites expect retail data under `data/` and do not open a visible window;
set `SDL_VIDEODRIVER=dummy` when you run a single test binary yourself.

## Further reading

- [ARCHITECTURE.md](ARCHITECTURE.md) — objects, tics, production, menus
- [REVERSE_ENGINEERING.md](REVERSE_ENGINEERING.md) — how a retail executable is traced
- [REFERENCES.md](REFERENCES.md) — external sources and local data notes
- Paul Bettner and Mark Terrano, “1500 Archers on a 28.8: Network Programming
  in Age of Empires and Beyond”:
  https://zoo.cs.yale.edu/classes/cs538/readings/papers/terrano_1500arch.pdf
