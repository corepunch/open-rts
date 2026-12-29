# Warcraft II campaign archives with Beyond the Dark Portal

## Identification

Both checked English and Russian sets have 528 MAINDAT, 127 STRDAT,
104 REZDAT, 111 SNDDAT and 19 MUDDAT entries. The MAINDAT SHA-256 values
are `8587c3cbf8d70d8305ab7bd2de1543e9f073b361a35d3edc0180ba4f786ba965`
and `eef9189547acd7171367d0a9dd37fb3f3f246bdd19cb6ce085bef90dd20c0afb`.
All 52 campaign PUDs were byte-identical across the two languages. The
numbering below agrees with the Wargus `wartool.h` catalog linked from
[REFERENCES.md](../REFERENCES.md).

An additional Russian installation from
`Warcraft_2_Beyond_the_Dark_Portal_RUS.rar` has MAINDAT SHA-256
`d5ccec7baac315f404feebd9a70fe2473bc50f1e5fb01065f9cb038c5df61cd4`.
Its directory counts match those above, with 385 entries in SFXDAT.
Using `w2_archive_extract` and hashing the decoded bytes reproduced the
documented lengths and SHA-256 values for [upgrades, AI programs and unit
defaults](WAR2_EXE_FINDINGS.md#cd-2x-13-simulation-comparisons-2026-12-16)
and [animation programs](WAR2_EXE_FINDINGS.md#cd-2x-13-clocks-actor-programs-and-missiles-2026-12-16).
These comparisons cover entries 1, 277, 472 and 278. The four matching
entries explain why the full archive hash can differ while the simulation
tests still reproduce the CD results.

The expansion menu requires valid PUD metadata for all 24 additional
entries, the expansion text layout and both additional buttons in REZDAT
scene 3043. The classic dialog continues to open the first briefing directly.
The expansion dialog has two captions and four native race buttons. IDs 1
and 2 select the original Orc and Human campaigns. IDs 3 and 4 select the
expansion Orc and Human campaigns. In this layout open-rts uses the native
full-screen list from scene 3065 to let the player choose an installed
mission. This list is a convenience provided by open-rts.

## Entries and slots

For the one-based episode mission number, let `i = 2 * (number - 1) + orc`,
with 0 for Humans and 1 for Orcs. Table slots below are zero-based.

| Data | Original campaign on these discs | Beyond the Dark Portal |
| --- | --- | --- |
| Number per race | 14 | 12 |
| Engine and save ID per race | 1–14 | 15–26 |
| PUD in MAINDAT | 192 + i | 446 + i |
| Objectives in STRDAT 54 | i | 28 + i |
| Titles in STRDAT 54 | 59 + i | 87 + i |
| Briefing prose in STRDAT, slot 0 | 65 + i | 99 + i |
| Narration in SNDDAT | 4–45 | 55–109 |

STRDAT 54 contains 117 strings, with the custom-game objective in slot
58. Classic-only data uses STRDAT 53 with the custom objective in slot
34 and titles from 35. Fixed table references from Setup through Scenarios
move up by one in the expansion layout. REZDAT records already contain
absolute string IDs. The expansion version of Select Scenario (scene
3089) uses control 13 for OK.

The swamp set occupies MAINDAT 438–441 with unpacked lengths 768, 12,288,
245,952 and 6,636 bytes. Its HUD uses icons 471. The older layout retains
the existing wasteland fallback. The expansion's eight 640×480 act maps
are REZDAT 96–103 with palette 17. These are separate from the briefing
panels. No automatic act transitions were inferred. Expansion briefings
use the first native briefing background for their race.

## Deathwing graphics

The unit graphics table starts at UDTA byte 222 in a PUD, with one
little-endian 16-bit value per unit. The default 5,948-byte UDTA in
MAINDAT entry 472 omits the first two bytes and starts this table at 220.
In both languages the default table and all 24 expansion maps contain
`0x040c` for Deathwing (PUD type 35) and `0x840c` for Dragon (type 43).
The lower 15 bits select resource 1036, MAINDAT entry 36. The 28 original
maps leave type 35 at `0xffff`. The loader checks the expansion table
before binding the sprite. The [Wargus unit definitions](https://github.com/Wargus/wargus/blob/cde1a0718a0058cc651ecd56ff8149fc39f624e9/scripts/orc/units.lua#L600-L632)
independently associate both units with the same 88×80 image.

The decoded entry is 69,649 bytes in both languages, SHA-256
`29f9ee8ddfa633fc70febd210973c176fe863e390848d9e7f04b6de3e016bc82`.
Its 50 pictures supply ten phases with eight facings each. The two
campaign UNIT records for Deathwing occur at (72, 86) for player 5
in entry 458 and (120, 8) for player 0 in entry 469. A native render
with visibility temporarily enabled and the fallback sprite disabled
drew the 800 HP actor on both maps in each language.

## Checks and boundaries

- Native SDL dummy runs loaded all 52 maps per language with `--check`
  and no missing-sprite warnings.
  Each campaign selection was exercised through the menu, including arrow
  keys, returning to the final row and pressing OK. The extracted bytes,
  mission ID, race, title, objectives and briefing matched the archive.
  The custom picker showed 28 built-in scenarios and launched entry 221.
- Both languages produced nonzero 22,050 Hz stereo PCM for all 97
  briefing WAVs with CD playback disabled. The test captured the mixer
  output in memory while advancing the menus.
- Save metadata survived round trips for each mission. The file-based
  save/load path also passed on IDs 1, 14, 15 and 26 for both races and
  languages. Injected victory results exercised the score screen and
  confirmed that mission 14 ends the original campaign. Accumulated
  scores restart at ID 15. The initial and final mission results were
  tested independently of campaign triggers.
- All 28 original PUDs in both sets returned the same checksums after
  30 solo tics before and after the changes. A temporary synthetic
  classic layout with four race-dialog records, STRDAT 53 and 438 MAINDAT
  entries confirmed direct launch of both first missions. No separate
  classic-only installation was available.
- The original archive integration only checked defeat. The objective
  implementation and its checks below supersede that limitation.

## New campaign games (2026-12-18)

New games read the same PUDs. The Wargus campaign triggers take priority
over the original objectives. ORTSDEMO1 retains the earlier checks.
The mission list remains open. Continue selects the last started mission
or the next mission after victory. The four campaigns have separate
positions and best scores in `campaign.bin` under the user directory.
When the directory is read-only these preferences last for the session.

The Human 2 rescue checks the surviving archers in slot 6 and the
rescued escort at the circle for 120 qualifying cycles. Human 10
converts slot 4 to attack peasants and checks four simultaneous
arrivals. In Human 8 the seven rebels attack the settlement instead
of being assigned to gather. Human 13 starts Lothar at 25 HP.
Orc 9 uses the five shore rectangles defined by level09o.

In the expansion, Human 3 checks the keeps of slots 0, 3 and 4.
Human 6 requires slot 5 to fall. Human 10 checks all five heroes
and slots 2, 3 and 6. Orc 7 checks battleships, destroyers and
transports of slots 1 and 2. Orc 11 checks the mage towers in
slot 6 in addition to slot 3. The last Orc mission now uses the
opponent check in levelx12o. The Human ending requires Khadgar to
survive and the neutral portal to fall.

The computer still interprets MAINDAT 277. Wargus difficulty rules
adjust force quotas, waits and economy. The timing and composition
of every Lua attack sequence have not been reproduced.

Run `test_campaign data/WAR2 --soak` with dummy SDL video and audio.
On the English and Russian 2X sets, ordinary commands won missions
1 through 4 on both sides and Orc 6. The player chose a surviving
grunt for the rescue, replaced lost tankers, and tried the second
beach if passengers could not disembark. Both languages returned the
same checksums. The test also ran 1,800 tics and round-tripped saves
on all 52 maps. The two historical recordings below exercise the older rules.

Use `test_campaign --play 26h 145000` for a separate attempt using
ordinary player commands. The first two digits select mission 01 to 26,
followed by h or o. The optional tick limit defaults to 145000.
This mode bypasses the staged objective fixtures and reports a victory,
defeat, exhausted budget or test error. Only victory returns zero.
In Human 26 Kurdran can hold north of the portal, deal with the pursuer
and destroy the portal at range. That route won after 22149 tics with
checksum `70cc22ac`. There are now ten verified command-only routes.
The other 42 maps still need winning strategies. An automated defeat
or timeout does not establish that the map is unwinnable.

## Campaign checks (2026-12-16)

Run the C tests with SDL_VIDEODRIVER=dummy and SDL_AUDIODRIVER=dummy.
The working directory must contain data/WAR2. Each test_campaign process
uses a temporary directory for the extracted maps.

- `test_campaign` plays both first missions to victory using resource
  gathering and construction commands. On the 2X CD it also plays both
  second missions by breaching the walls and escorting prisoners to the
  circle of power. For all 52 maps it checks startup,
  rescue ownership changes, extra save data and the ability to reach a
  victory through controlled world-state fixtures. Selected failure cases
  include losing heroes, the roost or the portal.
- `test_campaign data/WAR2 --soak` also runs 1,800 simulation tics per map
  with computer players, serializes the whole level, reloads it and compares
  the checksum. Using the English and Russian CD roots gave identical logs
  across both runs. On the 2X maps this mode plays both third missions
  through the normal economy, naval combat and construction. Both maps
  have three neutral deposits. The last platform requires recovering a
  fourth patch by destroying an opposing platform. Since the CD exit
  search moved the first worker's route, the test now orders construction
  once the previous product exists, resources cover the cost, the builder
  is selectable and a site is available. The final patch must be the one
  previously occupied by the enemy. The Human fleet covers the tanker
  passing the remaining Orc patrol.
- On entries 198 and 199 the same run plays the fourth missions to
  victory. The test player knows the sea routes, pickup points and
  beaches and targets only visible opponents. It harvests, builds the
  port and foundry, researches ships, fights the opposing fleet and
  lands eight infantry and four archers from two transports. Both fleets
  guard their shipyards against the first enemy landing.
  The Human landing occurs at 73,980 and the Orc landing at 51,750. All twelve
  soldiers must disembark before the march inland. The model decides
  the result without position, health, resource or outcome overrides.

The following results come from the earlier eight-game run. The two-map
naval check below runs separately.

| CD map with the Stratagus production clock | Human victory tic | Orc victory tic |
| --- | ---: | ---: |
| 1. Four farms in total and a barracks | 16,685 | 16,082 |
| 2. Rescue and escort | 5,027 | 7,439 |
| 3. Shipyard and four platforms | 46,433 | 45,428 |
| 4. Island crossing and elimination | 86,633 | 67,940 |

- Human 2 and 10 keep the initial prisoners' object IDs so a starting
  archer or a newly trained worker cannot stand in for the prisoner. The
  map recreates these IDs on load. The optional fixed-width save tail holds
  rescue progress, escort progress and the objective timers. Skirmish and
  network snapshots now carry the timers too. The old layout without
  progress starts with a fresh clock. The Human 10 soak restores a partial
  escort with the old solid map planes and checks distinct arrivals.
- `test_obj_human` covers the dispatch for all 52 maps with 67,704
  variations of the remaining opponent. The Crestfall and Lordaeron
  cases follow Wargus. The test also checks the solo and
  network elimination counters, transfer order and escort timing.
  `test_campaign` checks the REGM predicate at 17,485 origins on Orc 9.
  The CD counts finished platforms in mission 3 even if the shipyard
  was destroyed. The Wargus triggers used here require the yard as well.
  The fixtures supply the correct faction's buildings in missions 1
  and 3 and separately check foreign and unfinished structures.

## Two naval missions with spellcasters

`test_campaign data/WAR2 --fleet` checks the opening 1,800 tics and
save round trip through portable map names, then the original menu
extraction path and staged end conditions. The English and Russian 2X
archives gave identical checksums, `780e302d` for Human 12 and `d765c312`
for Orc 14. `test_obj_human --fleet` checks 2,604 combinations of
last opponent, owner and construction state across this pair. It also
buys both newly available spells and tests victory and defeat with
support craft, refineries, oil platforms and walls.

Separate scripted players played both missions from their starting
positions through victory. The players knew the map, chose landing
sites and could bombard terrain. They issued normal commands for
gathering, construction, production, research, movement, boarding and
combat. They only targeted visible opponents by ID. There were no
resource, health, position or result overrides during these two games.
The recordings contain commands and camera notes. Replaying a recording
requires the matching archives. The recordings are local test artifacts.

| Mission | MAINDAT | Commands | Victory tic | Consistency | Save round trips |
| --- | ---: | ---: | ---: | --- | ---: |
| Human 12, The Battle at Crestfall | 214 | 2,596 | 78,191 | `5ceca5cd` | 6 |
| Orc 14, The Fall of Lordaeron | 219 | 30,150 | 247,835 | `9144e64e` | 12 |

- At Crestfall six mages landed on tic 69,806. The player paid for
  35 Blizzard volleys. The fleet finished clearing slot zero's ports
  and transports. Only the completed Orc shipyards, refineries and
  transports in that slot matter for victory.
- At Lordaeron four death knights, an ogre mage and a grunt landed
  on tic 69,295. Six more death knights landed on tic 129,115 and
  four peons on tic 136,517. The peons established a second base.
  The player used Bloodlust, Haste, Unholy Armor and 56 Death and
  Decay volleys. Enemy paladins healed and cast Exorcism. The last
  three opponents were submarines near the original base.

Headless playback checks the same orders in native SDL and the WASI
module with both data sets. The save checks interrupt a separate model
playback, including loaded transports and active bombardments. They
compare each restored checksum and the eventual victory checksum.

The other 42 missions lack full playthroughs. The staged objective
tests manipulate positions and unit health. An automated victory
only covers one strategy. The CD interpreter executes MAINDAT 277
for active computer slots.
`test_campaign data/WAR2 --soak` checks that each active
slot has an instruction pointer and that Orc 2 starts with eleven guards.
[The CD dispatch analysis](WAR2_EXE_FINDINGS.md) describes the difference
between matching the interpreter and matching an entire battle.
