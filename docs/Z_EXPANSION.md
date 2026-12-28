# Z Expansion CD compatibility

The WinZ disc uses a different filename layout. Its two JMP2 archives
contain the same kinds of entries that the DOS reader expects in one file.
The following preparation uses the disc's own files. No game executable
is needed at runtime.

| CD file within Z/ | Destination within data/Z/ |
|---|---|
| LEVELS.EXP, SPRITES.EXP | LEVELS.DAT, SPRITES.RSC |
| ROBOTS.EXP, MULT.EXP | Keep the EXP files and copy each with the DAT extension for earlier map entries |
| HEADFX.EXP, SHEADFX.EXP, DOOR.EXP | HEADFX.PAC, SHEADFX.PAC, DOOR.PAC |
| Main.exp, Wardata.exp | WARDATA.PAC, as detailed below |
| LEVELnn/, AUDIO/, EDITDATA/ | Keep the directories and uppercase filenames |

For each JMP2 file, the last eight bytes contain the little-endian member
count and the magic. The directory immediately before that trailer uses 24
bytes per member. Concatenate the two data regions, then both directories,
adding the length of the first data region to the offset at +16 of every
second-directory record. Append the combined count (140 + 7) and JMP2.
This preserves all compressed members. The resulting SHA-256 is
`07b537d089bdc6a4362697c500d8d55f2932d66f7410fbb0c420a807f5a8b66c`.

## Edition and levels

These observations apply to LEVELS.EXP SHA-256
`296f1ac4e0d37af795a8eccb1b81cdc8d5a534fd47523c7954bff6f50b060717`.
The runtime checks its 160 × 240-byte length and FNV-1a fingerprint
(`c41d9f41`) before enabling the WinZ branch. Other catalogs follow the
DOS rules. The two 0xf7 map sizes are 56,433 and 98,202 bytes. On levels
10, 18, 28, 32 and 40 both LEVELnn and EXPMAPnn exist. Bytes 6657 through
42896 match exactly on every pair, including the cliff and ground planes.
The 520-byte bridge files append eight unused records to the usual twelve.
The loader rejects additional live bridges.

WinZ executable SHA-256
`dc0004ad00b10216bd551fe7f538ef5fdafc17d6009d49c75100e810fd1c90ca`.
The following are static file offsets, inspected without executing it.

- Offsets 0x169a29, 0x169a98 and 0x169afb hold the two-, three- and
  four-player lists. Ignore reserved editor IDs 100 and above. The 57
  installed multiplayer IDs match the DWORD list at 0x1ad314. The other
  35 installed maps are available from Replay. The Expansion button (E)
  switches between 1–20 and the additional 41–50 and 87–91.
- The pointer table at 0x1af304 selects the starting position pairs.
  Subtract 0x402e00 from each pointer to obtain its file offset. The
  signed 16-bit X/Y pairs are relative to the fort. Only mobile groups
  consume pairs. Emplacement order comes from the six-letter rows at
  0x169eb2. The 16-bit fort ratings from 0x19ae1d start at level one.
- Multiplayer maps have one connected fort marker cluster per starting
  side. The two-fort DOS scan skips adjacent clusters on the same row
  and misses player zero on LEVEL35. The WinZ network path takes the
  first marker of each active team's territory.
- Named RAW records have 33-byte spacing and a rate at filename +21
  (for example CLICK1L at 0xa1d04 and RIFLE3 at 0xa2044). The selected
  clips use unsigned mono PCM at 11,025 Hz. Effect assignments by name,
  AOPTIONS.MID in menus and world-specific MIDI in levels are presentation
  choices. There are no film assets in this CD image.

## WinZ menu sprites

The WinZ menu mapping requires both the level catalog above and an
independent match for the sprite directory. Its two-byte count (7,302)
and 7,302 little-endian offsets occupy 29,210 bytes with FNV-1a
`58b2ed7f`. An unrecognized directory keeps the DOS menu IDs.

The two 84-character strips start at 831 and 915. In this directory
sprite 830 is a 32 × 16 panel. The ID offsets below apply only to the
menu images used by this port.

| DOS menu IDs | WinZ offset | Example |
|---|---:|---|
| 1118–1136 | +9 | 1138 matches MANE.LBM at (16, 24) |
| 2869–3768 | +11 | 3602 matches MULTI.LBM at (24, 24) |
| 6640–6913 | +91 | 7003 and 7004 form the Start button panel |

The active 640 × 400 pixels matched between native SDL and WAMR on
the main menu, both replay lists, two- and three-player setup, and the
waiting lobby.

## Verification and limits

All 97 shipped MAP files (92 indexed maps and five alternate files)
passed native `--check`. Local network checks ran 24 ticks for every
multiplayer map at its listed player count and compared every peer hash.
The original menu test and a separate switch to the last expansion
mission passed. The sound probe loaded 13 samples and captured menu
and in-game music. This establishes loading and short synchronized
play, not complete DOS behavior. Eight DOS-specific tests also fail
on the unmodified loader with these WinZ files, including its original
palette/panel expectations and the test that requires ZED.EXE.
