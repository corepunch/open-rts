# Dune 2000 media

Keep optional media relative to the same data root as `Data` and `Missions`.
The existing case-insensitive file lookup also applies to these directories.

## Movies

With `RTS_MOVIES=1`, Movies lists installed `Movies/*.VQA` files in pages
of ten. Escape skips playback and returns to the current page. File names
are shown as installed, so localized and bonus videos remain accessible.

The intro buttons and campaign briefings use the length-prefixed key/value
pairs in `Data/UI_DATA/text.uib`. Keys `mve_intro1`, `mve_intro2` and
`mve_briefing_<house><number>` select available files. Choosing a campaign
scenario from the menu plays its briefing before launch. A missing video
or translation table does not block the map. Endings and loss movies can
be viewed manually without depending on mission outcome logic.

## Audio

* `Data/GAMESFX/SOUND.RS` stores a directory of NUL-terminated filenames,
  offsets and lengths. The UI click reads `BUTTON1.WAV`. Unit selection,
  order responses and house announcements use the short AUD samples
  identified in `samples.uib`. Only the active house and supported special
  units have voice groups.
* The menu uses `Music/OPTIONS.AUD`. In `Data/UI_DATA/campaign.uib`, the
  campaign has ten 260-byte records per house. The score starts at offset
  244 of the record preceding the matching pair of map names. A matching
  score selects the initial track. Subsequent music follows the list of
  score keys from `text.uib`, skipping missing tracks.
* The supported AUD variant is mono 22050 Hz, flags 2, compression 99.
  Chunks use the 0xDEAF marker. Equal input and output lengths describe
  stored signed 16-bit little-endian samples. Compressed music uses
  Westwood IMA ADPCM with a continuous predictor and step index across
  chunks. The player decodes up to 1024 samples at a time and duplicates
  the mono channel for the stereo mixer. Invalid chunks stop the track
  and allow the playlist to advance.

## Checks

The tested installation passed native `--check --nosound` for 69 MAP files.
All 251 voice files and 16 of 17 music tracks decoded through the end.
The tested copy of `ARAKATAK.AUD` has an invalid block after 1,961,984
samples. The source file was left intact. Capture checks produced nonzero
samples for the UI, house voices and music.

The embedded build displayed the first 15 frames of each of 43 VQAs and
returned from the gallery to map selection after a skip. A copy without
movies, music, GAMESFX or UI_DATA still loaded the menu and A1V1 and H1V1.

A separate decoder run used the FINF table to advance through all 43
movies. The localized disc has damaged packets, including invalid chunk
headers in A_BR07_E, G_INT1_E, O_BR05_E and TS_SIZZL. The next valid
packet restores the ADPCM seek state from SN2J. Missing data can leave
visible artifacts or short audio gaps. G_PLN2_E has no soundtrack.

For A_BR02_E the first 24 RGBA frames matched FFmpeg. G_MAPS_E, G_PLNT_E
and A_MNTG_E end a codebook update within a vector. Keeping the unchanged
tail and honoring the header's vector capacity matched the first eight
frames and 11,687 mono samples of each clip.

## LAN coverage and limitations

The Multiplayer menu offers skirmish maps and house selection. A network
map with eight start markers and only preplaced sandworms can use the
network starting profile. It gives each participant an MCV, up to ten
escort units from the technology level 7 rows of `Data/Bin/TECHPOS.BIN`,
and 5000 credits. Starting cells use the same passability checks as movement.
Campaign maps, offline starts and existing armies bypass this profile.

On all 26 skirmish maps, two native processes on an isolated local network
agreed on their state checksum after 120 simulation ticks. The check was
repeated at 640×480 with mouse input on each peer. Each player selected a
different local MCV and ordered it to move. Both peers observed both moves.
The lobby check also exercised discovery, joining, changing the second
player's house to Ordos and starting 2play1 with that choice. Offline
`--check --nosound` logs for the 69 maps matched those before the LAN change.

This verifies a two-player match launch and control of both sides. Larger
lobbies and long matches remain unverified. The port still has incomplete
economy, production, mission scripting and other gameplay systems.
