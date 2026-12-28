# Dark Colony and The Council Wars

The expansion disc's README requires a full installation of Dark Colony.
Keep that installation, including the base menu, voices and object table.
The DC directory on the expansion disc has only part of the original data.
The reader prefers an exact path and accepts a unique case-insensitive
match. An extracted base game containing a nested `EXP` folder can keep
its expansion terrain, animation and scenario files there. A missing
lookup never resolves an ambiguous pair of case variants.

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
The combined menu and direct mission selection are engine features.
The [current campaign checks](DC_EXE_FINDINGS.md#campaign-continuity-with-the-revised-simulation)
cover all 60 missions with both fresh starts and returning commanders.
The [measured comparison](DC_EXE_FINDINGS.md#live-comparisons-placement-and-animation-2026-12-19)
lists the remaining differences from two running originals.

## Computer opponents and campaign continuity

Campaigns, training, skirmishes and LAN use the same Krusty controller.
The campaign screen only asks for race, leader name and, in Council Wars,
the starting mission. A scenario can keep guards on patrol, turn AI on
during play or change troop weights. A LAN host can still select AI or
AI+ per seat. AI+ receives twice the income with the same decision logic.

Rank, experience and medals follow the commander into the next briefing.
Opening an earlier open-rts save discards the obsolete AI selector. When
there is no archived tactical state, the controller builds its roster and
observations from the restored battlefield. New saves keep those decisions,
last sightings and the scrollable mission message history. A disconnected
client hands its army to Krusty at the host's confirmed checkpoint.
The relay host must remain connected. Packaged editions retain their own save prefixes, with
`classic` keeping unprefixed filenames.

## Movies

The standard build skips cutscenes. For an SDL2 build with the bundled CPU
decoders, install the SDL2 development package and a C++17 compiler and run
the following from the repository root.

```sh
make MOVIES=1 build/movies/bin/dark-colony
build/movies/bin/dark-colony data/DCOLONY
```

`RTS_MOVIES=1` is equivalent to `MOVIES=1`. The engine reads RIFF/AVI,
decodes Cinepak directly and uses the bundled [PacketVideo decoder](../third_party/pvdec/NOTICE)
for MPEG-4 Part 2. SDL2 presents the frames and plays stereo PCM. This
mode requires no FFmpeg headers, libraries or external players.

To select libavformat, libavcodec and libavutil, install their development
packages and use `make RTS_MOVIES_FFMPEG=1 build/movies-ffmpeg/bin/dark-colony`.
This mode implies movie support. `MOVIES_FFMPEG=1` is an alias.
`MOVIE_CFLAGS` and `MOVIE_LIBS` override pkg-config for cross builds.
See [embedding](EMBEDDING.md#optional-full-color-cutscenes) for the host interface.

Use the main menu's introduction button (INTROE control 16) to play
`AVI/INTRO.AVI`. On the Council Wars setup page, **Intro** plays
`EXP/AVI/INTRO.AVI`. Escape, Space, Enter or a mouse click skips a movie.
The menu omits an introduction button when its file is absent. A missing
or unsupported result movie leaves the normal debrief flow intact.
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

The tested XviD files use a flat `movi` list, a 56-byte stream header and
an in-band VOL in the first video packet. The Cinepak files use `rec `
sublists and a 64-byte stream header. The Cinepak pictures have two
full-width strips of 92 and 88 rows, with color V1/V4 codebooks. Keeping
separate codebooks across pictures and retaining skipped blocks matched
all 6,877 nonempty expansion pictures against a reference RGBA decode.
The 58 empty packets carry a full frame interval each. All 16,317 XviD
packets and 6,935 Cinepak intervals were presented in the bundled build.

```sh
ffprobe -v error -show_streams data/DCOLONY/AVI/INTRO.AVI
ffprobe -v error -select_streams v -show_entries packet=pts,size -of csv=p=0 data/DCOLONY/EXP/AVI/HVAD6.AVI
```

The embedded decoder ran all 85 files through end of stream. An SDL
probe invoked victory and defeat on HUMAN01, AERO01 and COUN01. It
verified directory and clip selection, frame presentation, early skip,
missing-file handling and propagation of a quit event.
