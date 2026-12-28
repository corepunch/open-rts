# Dark Reign media and The Shadowhand

Use the directory containing `graphics`, `deftxt`, `scenario` and `shell` as
the data root. Keep base assets in place when installing expansion data.

## Missions and graphics

Single Player shows the expansion if the installed shell provides its
button coordinates, `local/MlstrnEx.cfg` provides the label and both first
scenarios are installed. This page lists Xenite (`FGX1` through `FGX7`) and
Shadowhand (`SH1` through `SH7`) missions that have both SCN and BRF files.
Each entry opens its briefing before launch. The expansion installation's
custom list includes the remaining FIXED scenarios and MISSION maps.

The numbered expansion missions and SCNs declaring team side 4 or 5 use
`deftxtex` definitions when available. The side IDs come from the expansion's
`SetSide` declarations and `PlrSide4ButtonTitle` / `PlrSide5ButtonTitle`.
On those campaign and bonus maps, a local `Units.txt` takes precedence.
FGX3 defines FGXGrendelRider2 there and Tribewar defines GrayGrendel there.
The base campaign still uses `deftxt`.

The expansion's `PackmnEx.cfg` identifies the additional sprite and sound
banks and the Alien terrain directory. Standard graphics paths are tried
first. Keep `graphics/ALIEN/ALIEN.TIL` and `graphics/ALIEN/ALIEN.PAL`, and
keep the additional `SPRITEEX.FTG` archives beside their original banks.
The reader checks the BOTG directory and reads only the selected entry.

These changes cover mission access, resource lookup and presentation.
The existing actor table and simulation still determine unit abilities,
AI, production and mission progression. Loading an expansion map does
not establish full gameplay parity.

## Playback

* With `RTS_MOVIES=1`, Replay Intro uses `movies/INTRO.SMK` or the expansion
  page's `movies/RSINTRO.SMK`. Movies lists the installed intro, greeting,
  transition and ending files from both releases by filename. Escape skips
  playback and leaves the current page open.
* Put the optional disc tracks under `music/TrackNN.ogg`. Streaming proceeds
  by track number, skipping missing numbers. No score order is inferred
  from individual mission paths.
* Unit selection, order responses and deaths use `SetSelectSounds`,
  `SetResponseSounds` and `SetDeathSfx`. The loader matches the definition's
  `SetType` against existing actor IDs and fetches WAVs on demand from
  `sndfx/SOUNDS.FTG` and, on expansion maps, `sndfx/SOUNDSEX.FTG`.

## Checks

The combined installation passed native `--check --nosound` for 161 SCNs.
Menu checks opened all 14 expansion briefings and selected their SCN paths.
The embedded build played and skipped the first 15 frames of each of the
eight SMKs, returned to the gallery and launched SH1. An installation copy
without expansion files, movies, music or sound banks still opened the menu
and loaded M01F. A separate [decoder check](MEDIA.md) reached the end
of seven movies. The supplied `SEGUE.SMK` has 302,084 trailing zero bytes.
Its first invalid packet is frame 692 (zero-based) of 729. Playback
ends there and returns control to the menu.
