# The Council Wars campaign objects

## Data boundary

The combined installation keeps the original resources at its root. Additional
SPR and FIN files also live under `SPRITES/` and `ANIMATE/`. The expansion's
118-row `EXP/GAMESTAT/GAMESTAT.TXT` has SHA-256
`2aed41af311514e9c1ac85394bc2b5eb91ef76a82195d3334d67a4e84d6b2334`.
`GXMESTAT.TXT` has only 106 rows.

Only maps in `SCENARIO/AEROGEN/` and `SCENARIO/COUNCIL/` with that additional
table enable the new objects. The loader reads speed, day/night sight, movement
layer and health at the column offsets used by `gamestat.h`. A nonnegative SCN
health overrides the default. Layer 2 follows the existing airborne convention
of SCGM, ORTU and ZISP. The base actor IDs, state IDs, sprite indices and
save signature span stay unchanged.

## Evidence

SCN object records follow the eight TEAM blocks. Columns 3–5 are the native
type, team and health. TRO reinforcement payloads are type/count pairs after
team and coordinates. The last two columns below give the FIN resource and
zero-based STAND0/MOVE0/DIE0 frame intervals. A single number denotes one pose.

| ID | Source | Sheet | FIN ranges |
|---|---|---|---|
| 106 | COUN08 reinforcement commands | VATO | 0 / 124 / 87–106 |
| 107 | AERO08 reinforcement command | URUR | 61–67 / 0–6 / VATO 63–82 |
| 108 | AERO08, 15 objects on team 2 | PIMP | 0–2 / — / 71–90 |
| 109 | COUN03, 16 objects on team 7 | SCID | 20 / 8 / 447–501 |
| 111 | AERO04, 8 objects on team 1 with 50 HP | HORN | 0 / — / 1–24 |
| 113 | COUN04, 18 objects on team 6 | CARR | 0 / 64 / CARB 16–36 |
| 117 | COUN08, 1 object on team 3 | SCID | 20 / — / — |

The `URURDIE0` label is in VATO.FIN. CARA uses the labels `CARASTAND0` and
`CARAMOVE0` in CARR.FIN and `CARADIE0` in CARB.FIN. CARB.FIN references
CARR.SPR and has no separate CARB.SPR. The in-game frame index is the SPR
cell count plus the FIN frame index. Multi-frame sequences use the existing
19 Hz conversion in `tests/dark-colony/test_drop_fin_states.c`. For PIMPSTAND0
the original delays 13, 13 and 6 give 5, 4 and 2 engine tics.

The table calls 117 a transmitter but explicitly names SCID and gives zero
speed. It gets that stationary pose. No link to TRAN.FIN is established.
Eleven type 110 records in COUN04 have team −1 and a distinct final field 9.
Their placement semantics remain unknown. Types 112 and 114–116 have no
verified initial placements or reinforcement payloads in these 16 missions.
Special abilities, AI behaviour and combat stats for the new actors remain
unverified. Animation labels alone do not establish those rules.

## Verification

Run the native binary against a combined installation, with DC_ROOT pointing
to the directory containing SCENARIO and EXP.

```sh
for path in "$DC_ROOT"/SCENARIO/AEROGEN/*.MAP "$DC_ROOT"/SCENARIO/COUNCIL/*.MAP; do
    SDL_VIDEODRIVER=dummy build/bin/dark-colony "$DC_ROOT" --map "${path#"$DC_ROOT"/}" --nosound --check || exit 1
done
```

All 16 campaign maps loaded. AERO04 increased from 113 to 121 initial
objects, AERO08 from 126 to 141, COUN03 from 76 to 92, COUN04 from 138 to
156, and COUN08 from 151 to 152. The other eleven totals were unchanged.
An isolated test verified actor identities, frame bounds, both reinforcement
types and save/load consistency in those five missions. In the original data
set all 107 MAP checks matched the previous output byte for byte. A Human01
save from the earlier build also loaded with the same consistency checksum.
