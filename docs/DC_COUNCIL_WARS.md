# Dark Colony and The Council Wars

The expansion disc's README requires a full installation of Dark Colony.
Keep that installation, including the base menu, voices and object table.
The DC directory on the expansion disc has only part of the original data.
Use uppercase names on case-sensitive filesystems.

## Combined data layout

Start with the contents of the base game in `data/DCOLONY`. The English
expansion on the tested disc starts at `EXPENG/EXP`. Copy its additional
resources with these rules relative to the same data root.

| Source | Destination |
|---|---|
| New scenario sets AEROGEN, COUNCIL and their shared terrain | `SCENARIO/` |
| Additional HXSCENE, GXSCENE and GXMESTAT tables | `GAMESTAT/` |
| New animation and sprite files | `ANIMATE/` and `SPRITES/` |
| Expansion GAMESTAT.TXT, conflicting files and entire SOUND, MISSION and INTRFACE trees | `EXP/` with relative paths preserved |
| Disc DC/INTRFACE/MFONTO5.SPR | `EXP/INTRFACE/MFONTO5.SPR` for English prose on localized installations |
| Optional alternate skirmish map sets sharing MPLAYER filenames | `SCENARIO/EXTRA/` |

The menu checks both scene counts, the first two starting maps, both
stories and the 118-entry expansion object table. Select **The Council
Wars**, choose Human or Gray and enter a leader name. The mission button
cycles through that side's starting missions. The game reads the scene
prefix from the selected table. Debriefing resolves the map against all
installed campaigns so a restored game can continue in the same campaign.
Skirmish variants have an [ALT] suffix.

## Evidence and limits

Each expanded scene table lists eight factions, the count 8 and eight
entries. HXSCENE names AERO01–08. GXSCENE names COUN01–08. Comparing the
English installation with EXPFRE, EXPITA and EXPSPA gives identical hashes
for 16 files each of MAP, MTG, PTH, SCN and TRO, plus four BTS files per
language. Language variants do not add maps. Seven sets of optional J maps
in a base installation's MULTI~13 directory differ from their namesakes
in MPLAYER. Keep both copies.

See the [object table](DC_COUNCIL_OBJECTS.md), [script conditions and
limitations](DC_COUNCIL_SCRIPTS.md) and [sound banks](DC_COUNCIL_AUDIO.md).
The combined menu and direct mission selection are engine features. They
are not a claim about the original expansion menu layout. The mission
checks cover initial loading, selected triggers, saves and restoration.
Full campaign playthroughs remain unverified.
