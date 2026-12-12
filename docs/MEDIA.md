# Game movies and sound

Build the SDL executable with `make MOVIES=1 build/movies/bin/<game>`, or
use `make PLATFORM=embedded RTS_MOVIES=1 <game>`. The embedded host
provides the optional RGBA callback alongside the normal indexed output.
Use Escape to skip a movie. Without the callback, a supported file or the
movie build option, gameplay can continue. For Dark Colony only,
`RTS_MOVIES_FFMPEG=1` selects the optional FFmpeg decoder in place of
the bundled AVI decoders. Other games keep their own format readers.

| Game and disc layout | Movies | Audio |
| --- | --- | --- |
| [Dark Colony](DC_COUNCIL_WARS.md) | Cinepak and MPEG-4 Part 2 in AVI | PCM |
| [Dark Reign](DR_MEDIA.md) | Smacker, including the expansion | FTG samples, Ogg Vorbis |
| [Dune 2000](D2K_MEDIA.md) | High-color VQA 2 | AUD, WAV |
| [KKnD](KKND_CD.md) | SIFF/VBV1 | SLV samples, SON, MP3 |
| [StarCraft](SC_COMBINED_DATA.md) | Smacker, including title cards | WAV |
| [Warcraft II](WAR2_PORTAL.md) | Smacker records in WAR and CUD | WAV, MP3 |
| [Z](Z_EXPANSION.md) | No films on the tested WinZ CD | RAW, MIDI |

The game-specific music hooks feed the same 22,050 Hz stereo mixer as
the effects. File access and resampling run outside the mixer callback.
Music works with movies disabled. Compile-time format selection keeps
unrelated decoders out of each executable. Library origins and notices
are in [REFERENCES.md](../REFERENCES.md#game-audio-and-video).

## Smacker streaming checks

The movie reader consumes one indexed chunk at a time. It checks each
subrecord against the current chunk and the selected audio track against
its advertised capacity. Unselected tracks are skipped by encoded length.
In the Russian Warcraft II intro, frame 1140 has 22,128 decoded bytes on
unused track 4 with an advertised capacity of 18,440. Track 0 is intact.

Two cases require reading packets separately from the public file API
of the bundled libsmacker. The movie build includes its implementation in
one translation unit to reuse its tree, palette, video and DPCM routines.
The original StarCraft menu sprite loader continues to use the public API.

* Palette copies read from a snapshot of the previous palette. In
  STARINTR.SMK frame 713, entries 12–13 are copied to 13–14. In both
  Warcraft II editions a 399-frame movie copies entries 240–245 to
  244–249 in frame 115. Split these commands into shorter, disjoint
  ranges in a scratch buffer. The original packet can have just one
  padding byte. All offsets into the original audio and video stay valid.
* The ten StarCraft `pre*.smk` files declare a 12-byte FULL tree with no
  node capacity. Only its zero presence bit precedes the TYPE tree.
  Consuming a second bit loses the first bit of TYPE.

An embedded capture with a synthetic clock decoded 61,473 frames across
72 streams (17 in each Warcraft II language, 30 StarCraft and eight Dark
Reign). All reached their declared counts except the damaged SEGUE.SMK
described in the Dark Reign notes. The ten title cards matched FFmpeg
frame by frame. For preterran_2.smk the reference audio included one
additional silent stereo sample at the end.
