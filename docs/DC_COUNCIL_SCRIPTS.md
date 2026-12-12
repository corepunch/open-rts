# The Council Wars mission scripts

`DC_CouncilMap` selects this interpreter path for AEROGEN and COUNCIL maps
when the expansion's 118-row unit table is present. The same combined game
directory can still run the original campaigns and skirmishes.

## Evidence from the English expansion

These observations use the 16 `.TRO` files in `EXPENG/EXP/SCENARIO` together
with their `.SCN`, `.MSG` and briefing files. The interpretation below
comes from the data and engine tests. The retail executable was not run.

| Evidence | Implemented behavior |
|---|---|
| `COUN03.SCN` lines 317–332 place 16 type-109 drones on team 7. `COUN03.TRO` blocks 2, 10 and 12 test `s(7,0,109)>15` and `>8`. Message 4 announces drone destruction. | Count deaths by SCN team and native type in `G_UnitKilled`. The two thresholds fire at the ninth and sixteenth deaths. A live-unit count would already satisfy both at startup. |
| `COUN08.SCN` line 312 places one type-117 transmitter at (8,6) on team 3. Block 8 requires `s(3,0,117)==1` and requests a type-106 reinforcement at (8,5). The briefing links the reward to destroying the excavation site. | The transmitter's death triggers the reward once. The existing `reinforce2` path handles the spawn. |
| `COUN04.SCN` lines 428–445 give team 6 exactly 18 type-113 objects. Message 5 describes the prototypes. Block 20 uses `s(6,6)<1` for victory. | This form tests that the team has no live objects. Other meanings of the two-argument `s` operator remain unverified. |
| `COUN06.TRO` starts with block 1. Block 5 tests four commander ranks, schedules `setarray 0 (c+280)` and enables block 6. | A loss of any listed rank satisfies the OR. `norm 0` is dormant. `setlifes` selects the declared block ID even for sparse or reordered IDs. The timer reads the third argument of `s(0,2,n)`. |
| `AERO08.TRO` blocks 3, 4 and 7 write distinct flags. Block 2 requires all three. Block 4 also requests type 107. | Store script flags and timers separately from losses. Honor the conjunction regardless of the order in which the three hives fall. |
| `COUN08.TRO` line 38 is 334 bytes before CRLF. Its 25 `b` tests span teams 1–4 and 7. | Check every named city slot against the current team's module types, including upgraded buildings. A surviving module on the last team still blocks victory. |
| `AERO01.TRO` block 2 and `COUN04.TRO` block 1 attach `bail 2 2` to losing the commander. `COUN07.TRO` blocks 1 and 2 use `bail 3 2` and `bail 3 3` for the player's and ally's base. | Those outcomes lose the mission. The exact distinction between the retail debrief variants 1, 2 and 3 remains unknown. |

The save format keeps the original mission structure size. The expansion
uses the reserved 16 script words for its mode and variables. Its condition
data shares storage with the original building predicate. The original
parser produced byte-identical initial mission archives on all 86 tested
HUMAN, ALIEN and MPLAYER maps after the change.

## Limits

The observed script set has 174 blocks. Five have no executable condition
in this implementation. `AERO04` block 1 and `COUN04` block 6 have no
established trigger location. `AERO08` block 13 contains only the unknown
`funkytower` action. `COUN08` blocks 7 and 9 combine a timer with the
unresolved `s(0,10)` condition. They stay inactive to avoid spawning units
on a timer alone. Other `trip` blocks retain the existing proximity rule.
The commands `abduct`, `ai`, `ally`, `vision` and `funkytower` remain
unsupported. A mission loading successfully does not establish full parity.

## Verification

Run the following from the open-rts root with `root` pointing to the
combined directory containing the merged SCENARIO and the original EXP tree.

```sh
make build/bin/dark-colony
for map in "$root"/SCENARIO/AEROGEN/*.MAP "$root"/SCENARIO/COUNCIL/*.MAP; do
    SDL_VIDEODRIVER=dummy OPEN_RTS_DEBUG_SCRIPT=1 build/bin/dark-colony \
        --data "$root" --map "${map#"$root"/}" --net-check 12 || exit 1
done
```

All 16 maps reached tic 12. A focused model check removed individual city
teams and applied lethal `P_DamageMobj` calls to the specified objectives.
It verified both orders of the two objectives on COUN03 and AERO06,
restoration of the drone count after saving at eight, the last surviving
prototype on COUN04, both artifact rewards, and the five-team gate on
COUN08. The base-game `test_exo_income` also passed.

| Input | SHA-256 |
|---|---|
| `GAMESTAT/GAMESTAT.TXT` | `2aed41af311514e9c1ac85394bc2b5eb91ef76a82195d3334d67a4e84d6b2334` |
| `AEROGEN/AERO08.TRO` | `c2cfc4d1a202d1133c7e2f7379785a8eff697a0e60f0a3b631ac0698564f12b6` |
| `COUNCIL/COUN03.TRO` | `94d978d473e269aa32ae4ddb362e356bf9e4e2b152a50c0e8d7c22de009cd807` |
| `COUNCIL/COUN04.TRO` | `ea47761936d3baaa01c427bfd8d159b8bd77b5e2a967871fc834bac381492639` |
| `COUNCIL/COUN08.TRO` | `23d4dc5080fa48e5f117e21e95369221ad4343ec75849adda4b59d1c90dac662` |
