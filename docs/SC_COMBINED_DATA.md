# StarCraft and Brood War in one data directory

## Disc layout

The checked English discs expose MPQ data inside each `INSTALL.EXE`. Read
them as archives. No installer is needed. The inner `stardat.mpq` and
`broodat.mpq` fingerprints in this check were:

| Archive | SHA-256 |
| --- | --- |
| `stardat.mpq` | `4a503190f79289d827bb7ea99f06b8b9f18a120e360f8442e10933939eafb525` |
| `broodat.mpq` | `5ffed644ff0f439f261ffbd55be0c945e2b0fd34e18ee97f6237caa27bcab428` |

The import used StormLib 9.24 and the Stargus MPQ list from
[REFERENCES.md](../REFERENCES.md). Use lower-case paths and forward slashes.
Keep classic archive contents in `native/` and classic CD assets in
`install/`. Add new Brood War files to those trees. At the same relative
path, keep a byte-identical file only once and put a differing expansion
copy under `broodwar/native/` or `broodwar/install/`. This preserves both
versions of the scripts, DAT tables and music. Extract each map's
`staredit/scenario.chk` below its SCM or SCX directory in `maps/`.

This layout contained 35 original and 33 expansion campaign CHKs, including
tutorials and branches. The 62 and 147 map archives yielded 206 distinct
map paths after merging identical copies. The native multiplayer filter
accepted 201. The complete tree had 5,281 files (1,994,474,131 bytes),
including 627 SMKs with menu art and portraits, and 2,393 WAVs.

## Choosing assets and scripts

The 33 expansion campaigns start with a four-byte `TYPE` chunk containing
`RAWB` and have `VER` 205. The 35 classic campaigns had versions 57 or 59.
Only the `TYPE RAWB` signature enables expansion overrides. A map's directory
or name alone does not select the data revision. Both script caches follow
the selected filename when loading another map.

In the original 30,228-byte `aiscript.bin`, 83 records of 16 bytes occur
before and after the code. The 59,610-byte expansion file begins with the
offset 54,918 to a trailing table of 293 records. The table ends with a
zero ID. All 156 zero offsets in this table correspond to IDs in the
26,458-byte `bwscript.bin`, whose trailing table starts at 25,206 with
eight-byte ID and offset pairs. Bound each script by the next higher
offset in its own file or the start of its table. Campaign trigger actions
15 and 16 referenced 24 distinct IDs in the main file and 93 in the second.
The existing interpreter still stops on unsupported opcodes at or above
0x50. A successful lookup does not imply full AI behaviour.

## Campaign and movie menus

The expansion supplies `rez/glugamemode.bin` with
`glue/palmm/retail_ex.pcx` (360×200, controls 6 and 7) and
`rez/gluexpcmpgn.bin` (6 Protoss, 7 Terran, 8 Zerg). Classic-only data
retains direct access to the profile screen and first mission.
With both editions, the episode buttons open `rez/gluhist.bin` over
`glue/campaign/phist.pcx` (380×251). List control 6 shows the installed
campaign directories and CHK titles. Action 41 in expansion CHKs supplies
filenames such as `Terran05b.scx`. All 46 references resolved to sibling
directories, including both Terran 05 variants, Zerg 04a through 04f and
the bonus mission.

With `RTS_SMACKER`, View Intro (control 8) selects `starintr.smk` or
`starxintr.smk`. The episode lists also expose the four numbered movies per
original race and one `x<race>.smk` movie per expansion race. Classic lists
include the available `pre<race>_<number>.smk` title cards and the three
shared clips `blizzard.smk`, `diablo2.smk` and `waradven.smk`. No automatic
mission-to-movie sequence is assumed.

## Native checks

- With the SDL dummy video driver, all 68 campaign paths passed
  `--map <path> --check`. Synthetic mouse events selected both editions,
  six episodes and Start for every briefing. All 36 movie entries (30
  distinct files) rendered three frames and accepted Escape. A separate
  [decoder check](MEDIA.md) reached the declared frame counts for all 30.
  Completing every mission remains unverified.
- With dummy audio, 435 of 435 non-empty briefing WAV actions across 67
  voiced briefings started playback. The music channel loaded race music
  from the matching edition on all six first missions.
- Alternating classic and expansion maps twice in one process resolved all
  83 and 293 script IDs and selected the corresponding 34,880 and 40,482-byte
  `iscript.bin` files. Truncated and out-of-range secondary tables failed
  validation.
- The [loopback checks](SC_NETWORK_CHECK.md) also passed on
  `maps/broodwar/(2)ice floes.scx/staredit/scenario.chk`, a `RAWB` map.
  Both peers reached tic 120 with checksum `c4751e2c`.
- On the classic-only tree, `test_native`, `test_map`, `test_save`,
  `test_sounds` and `test_aiscript_inventory` passed. The separate
  `test_ai` spore defense assertion failed both with these changes and with
  the original StarCraft sources before the campaign changes.
