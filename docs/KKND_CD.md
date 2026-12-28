# KKnD CD data and the two-player menu

The supplied disc image has 251,466 Mode 2 sectors of 2,352 bytes. The ISO
volume descriptor starts at sector 16 plus 24 bytes. Reading 2,048 bytes
from offset 24 in every sector exposes `KKND/LEVELS`, `KKND/FMV`,
`KKND/UNITS.CFG` and `MP3`. Install those four entries, with uppercase
names, directly in `data/KKND`. Setup programs and drivers are unnecessary.
The supplied KKND.EXE SHA-256 is
`2a96857b94c9ca39c6ad68180e910b3397ea81db3df65bf02c66ffa12c5c5d95`.
It was inspected as data only.

## Levels, skirmishes and LAN

The menu's side and mission selectors enumerate the installed SURV and MUTE
sequences, 01 through 15. **Multiplayer** (M) keeps the original
open-rts lobby on SURV_01 with two to four seats. **MLTI LAN 2P** (L)
opens a separate two-player lobby with faction selection for installed
MLTI maps 01 through 10. The extra button is hidden without those maps.
Both players should use the same menu entry before Create Game or Join
Game. In the MLTI lobby each player chooses a faction and presses Start.

**Skirmish** (K) opens the shared local lobby on the installed MLTI maps.
Choose a faction for each side, a map and Normal or Plus for the computer.
Plus doubles the computer's harvested income. This is a shared open-rts
rule. It does not change the faction's oil reserves or tanker capacity.

MUTE_07.LVL (`ab32dab3525b5d1560ac3ee31cd889424c4b1b62c33c394ee4f58789bc19764e`)
has LRCS layers measuring 50×42 and 52×42. The final two offsets in each
overlay row are zero. The decoder uses the stored stride and rejects
nonempty overflow columns.

The ten MLTI files have no playable starting armies in their CPLC records.
They have twelve neutral UNIT_SURV_BARBEDWIRE entries plus six or seven
neutral UNIT_DUMMY entries with MOBD 20 at +32 and zero at +40. Other
dummy records use MOBD 51. The original game's exact start algorithm is
unknown. The [manual, Multiplayer](https://www.bestoldgames.net/download/games/kknd/kknd-dos-manual.pdf#page=35)
describes mobile bases and escorts.

**Open-rts rule.** For a local skirmish or two-player LAN match with
this layout and no authored playable units, the farthest pair of MOBD 20
positions becomes the two starts. Each seat receives its faction's mobile
base and five infantry, matching the starting rifle groups in SURV_01.
Escorts line up beyond the edge of the deployed building. The old
adjacent row blocked deployment at all 40 combinations of map, start
and faction checked by `test_skirmish`. All 40 now have room to deploy.
This is a deterministic playable setup. Native lobby parity is unverified.

## Sound and video

The SURV and MUTE SLV archives use the DATA directory with a SOUN list.
Each sample has little-endian count, rate, bits, bytes per sample and
payload offset at +0..+16. The filename begins at +52. Count times stride
fits the mono PCM payload, with up to three bytes of alignment padding.
The menu and game use a subset of named samples for clicks, orders,
production, attacks and deaths. Those event choices and rotating the
disc's MP3 playlist in the menu and faction SON tracks in levels are
open-rts presentation choices.

The main menu offers INTRO, SURVOUT, EVOLVOUT and MH_FMV in that order.
The arrows beside the title or the `[` and `]` keys cycle through the
installed clips. Click the title or press I to play the selected clip.
INTRO is selected first when present. The row disappears if no clips are
installed. HEADS01–15 and HEADM01–15 play before the corresponding
Survivor and Evolved missions. The matching numbered filename sequences
also occur in the supplied executable. No automatic ending is inferred.

All 34 files contain SIFF/VBV1. Several outer container sizes are stale.
The 16-bit VBHD frame count and 32-bit little-endian packet sizes span
the actual files. Packet flags describe global motion, mono 22,050 Hz
audio, a 4×4 block stream and optional RGB palette. The following period
is 66/67 ms at 15 Hz or 80 ms at 12.5 Hz. Some packets end with an extra
text chunk, which is skipped. The 64 masks were measured with a synthetic
32×32 picture containing selectors 0 through 63.

## Verification

Use `--check --map LEVELS/640/MUTE_07.LVL` and pair a host on
`--map LEVELS/640/MLTI_01.LVL --host` with `--join 127.0.0.1`, both using
`--net-check 24`. All 40 levels passed loading and all ten two-process
sessions matched. The audio probe loaded 16 samples and captured nonzero
menu and level music. The embedded movie test compared all 16,096 RGBA
frames byte for byte with FFmpeg using passthrough timestamps. It also
checked Escape on both frame sizes and rejected 23 damaged inputs.
