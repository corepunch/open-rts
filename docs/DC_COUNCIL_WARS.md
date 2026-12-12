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
| Disc DC/AVI/ | `EXP/AVI/` alongside the original installation's separate `AVI/` |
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

## Movies

Install the SDL2 and FFmpeg development packages with pkg-config metadata.
For an SDL build with movies, run the following from the repository root.

```sh
make MOVIES=1 build/movies/bin/dark-colony
build/movies/bin/dark-colony data/DCOLONY
```

For static or cross builds, `MOVIE_CFLAGS` and `MOVIE_LIBS` can supply
the include and link options. The normal build remains independent of
FFmpeg. See [embedding](EMBEDDING.md#optional-full-color-cutscenes) for
the host interface.

Use the main menu's introduction button (INTROE control 16) to play
`AVI/INTRO.AVI`. On the Council Wars setup page, **Intro** plays
`EXP/AVI/INTRO.AVI`. Escape, Space, Enter or a mouse click skips a movie.
The player returns to the game if a file is missing or unsupported.
Single-player campaign results select the corresponding clip before the
debrief. Playback is disabled during network games.

### Data and interpretation

The two lines following each map prefix in the scene tables name AVI
files. Both HSCENE and HXSCENE give HENDING as the first entry for the
final human mission. GSCENE and GXSCENE give AENDING in the same position.
The final training entries name HTRAIN and ATRAIN followed by PP. This
supports interpreting the first path as victory and the second as defeat.
The exact transition timing in the original executable is unverified.
The tested installation lacks PP.AVI, referenced throughout training.
The engine skips those requests.

The 59 base files in the tested installation use XviD, and the 26 files
from the English expansion disc use Cinepak. All carry 320×180 video at
15 Hz and uncompressed 11025 Hz unsigned 8-bit mono audio. This is the
supported profile. The expansion copy of INTRO has 1114 frame intervals,
the base copy 2210. They are separate clips even where the filenames match.
The gap from timestamp 0 to 30 in the expansion HVAD6 stream requires
holding one picture while playing audio for the intervening intervals.

```sh
ffprobe -v error -show_streams data/DCOLONY/AVI/INTRO.AVI
ffprobe -v error -select_streams v -show_entries packet=pts,size -of csv=p=0 data/DCOLONY/EXP/AVI/HVAD6.AVI
```

The embedded decoder ran all 85 files through end of stream. An SDL
probe invoked victory and defeat on HUMAN01, AERO01 and COUN01. It
verified directory and clip selection, frame presentation, early skip,
missing-file handling and propagation of a quit event.
