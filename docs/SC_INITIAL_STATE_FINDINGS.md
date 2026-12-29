# StarCraft initial cloak and burrow state

## Confirmed

- PyMS `CHKSectionUNIT.py` defines `CLOAK = 1 << 0` and `BURROW = 1 << 1`; its decoder reads `validAbilities` and `abilityStates` as separate 16-bit fields. `CHKSectionUPRP.py` serializes the same fields in the same 20-byte property record. The runtime applies an initial state only when the matching valid and state bits are both set. `In Transit` is bit 2 in both formats and is intentionally not interpreted here.
- Pinned OpenBW [`set_unit_burrowed`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L3540-L3548) sets Burrowed and passively-cloaked together. [`update_unit_energy`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L1183-L1204) charges cloak energy only when the unit is not passively cloaked. Therefore a burrowed spellcaster must not lose energy to cloak upkeep.
- `w_assets.c::animation()` returns the final compiled state. For Burrow, this is the authored hold state: the chain's last state points to itself and has one tic (lines 278–80). `sc_burrow_states[][0]` remains the animation head for actual Burrow orders; initial Burrow uses the returned final state instead. `R_InitSprites()` preserves that state after loading graphics.
- The focused test `tests/starcraft/test_initial_states.c` exercises UNIT cloak/burrow, a trigger-created UPRP-burrowed Defiler, the distinct head/final IDs for both units, passive cloak ticking, and save/restore of status flags and traits.

## Manual research gate

Pinned OpenBW's [`unit_can_use_tech`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L18645-L18706) requires Burrowing researched for ordinary units, with exceptions for heroes and Lurkers. Its separate [`unburrow_unit`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L13527-L13536) path for automatic reactions does not repeat that research check. The manual command handlers also apply the research gate to units with initial UNIT or UPRP states, as detailed below. Manual cloak separately checks and debits energy. The pinned source review and the retail command trace settle the manual behavior.

## Manual toggle gate (issue 99, item 4): earlier OpenBW-only notes (superseded below)

Pinned OpenBW checks that decide whether a unit may start Burrow or Cloak
(`unit_can_use_tech`): `u_completed`, not hallucinated, not disabled, tech
available to the player, then per tech: Burrowing needs the research unless the
unit is a hero or a Lurker, and the unit must be one of Lurker, Drone, Infested
Terran, Defiler, Zergling, Hydralisk or the Unclean One, Devouring One and Hunter
Killer heroes; Cloaking Field and Personnel Cloaking need the research unless the
unit is a hero, and the unit must be a Wraith or Ghost respectively. This check
does not read the unit's current state or initial CHK state. The manual cloak
handler separately checks and debits energy. Cloak upkeep in
`update_unit_energy` skips passively cloaked and burrowed units.
`unburrow_unit` (automatic reaction to damage) does not repeat the research check.

That earlier review had only the game logic files and could not inspect the
player command handlers. The pinned `actions.h` review below resolves the
OpenBW source question. The separate retail command trace records executable
evidence.

## Earlier research on manual state changes

Searched `/tmp/openbw-bwgame.h`, `openbw-game_types.h` and `openbw-data_types.h`
for burrow, unburrow, cloak and decloak by name, by `Orders::` id and by command
wording (`action_`, `user_action`, `issue_order`, `unit_can_receive_order`,
`unit_order_allowed`, `set_queued_order`).

What the earlier source slice contained:

- Order functions `order_Burrowing`, `order_Burrowed`, `order_Unburrowing`;
  secondary orders `secondary_order_Cloak` (cloak) and `secondary_order_Decloak`
  (just sets the secondary order to Nothing). None checks research or CHK state.
- `unburrow_unit` (hit reaction), the energy-out decloak in `update_unit_energy`,
  and `give_unit_to`, which on an ownership change grants the new owner the
  techs of each unit type (Marine/Firebat Stim, Ghost Lockdown and Personnel
  Cloaking, Wraith Cloaking Field, Zergling/Hydralisk/Drone/Defiler/Infested
  Terran Burrowing, and so on), so a given or rescued unit can use its tech.
- `unit_can_receive_order`: a burrowed non-Lurker accepts only `Unburrowing`.
  `unit_order_allowed` has no case for Burrowing, Unburrowing, Cloak or Decloak.
  `set_queued_order` raises `error("cloak fixme")` for a Cloak order, so Cloak
  never comes through that path.
- `unit_can_use_tech` had only three callers in that earlier source slice (Healing,
  `order_SpiderMine`); the research test for Burrowing and the two cloaks is
  reached by nothing that turns a click into an order.

That earlier search omitted the player command handlers, so it could not
resolve the manual research gate. The pinned `actions.h` review below and the
separate retail command trace now resolve that question.

Lurker: the exemption in `unit_can_use_tech` cannot be aligned because the
Lurker is a Brood War unit this port does not have (no `MT_LURKER`); hero
exemption already exists in `sc_unit_has_tech`.

The OpenBW action source and the retail trace now cover manual toggles. A
separate, evidence-backed gap is that this port does not grant a unit type's
techs to the new owner when `give_unit_to` changes ownership. That behavior
belongs with the trigger Give Units action.

## Retail trace of the four toggle commands (batch three): settled

Source: `data/STARCRAFT/install/files/starcraft.exe` (sha256 `16cd8f0d...b2f5`, base
0x400000). Method: `r2 -q -e scr.color=0 -e asm.bytes=false -e bin.relocs.apply=true
-c "pD 0xd5000 @ 0x401000"` to a text file, then grep. Order ids come from PyMS
`Orders.txt` (line-1): Cloak 0x6d, Decloak 0x6e, Burrow 0x74, Burrowed 0x75, Unburrow 0x76.

**Command dispatcher 0x46d148** (ecx = stream, edx = length; called per player slot
from the loop at 0x46ce03, which sets the commanding player in `[0x4e49b0]` and the
selection owner in `[0x4e49b4]`). Switch on `byte - 5`, byte index table 0x46d7bc,
jump table 0x46d6e4, each case checks the remaining length, then `call`s the handler:
0x21 Cloak -> 0x46a7f0, 0x22 Decloak -> 0x46a8d0, 0x2c Burrow -> 0x46a600,
0x2d Unburrow -> 0x46a710 (each 2 bytes: id, queued flag). Senders: 0x46a5e0 (0x2c),
0x46a6f0 (0x2d), 0x46a7d0 (0x21), 0x46a8b0 (0x22). 0x14/0x15 are at 0x46d33d/0x46d325.

**Common gate `CanUseTech` 0x4019f0** (ecx = tech, edx = player, stack = unit; returns
1, else stores a reason in `[0x67fed0]` via 0x4a9c70). In order: tech < 0x18; unit owner
== player (`[unit+0x4c]`); status Completed; not Disabled (`[unit+0xdc]` 0x400) and
timers `[unit+0x10f]`, `[unit+0x111]` zero (lockdown, stasis by the usual CUnit layout);
not Hallucination (0x40000000); tech "available" byte `0x4fdb3c[player*24+tech]` (or
cheat flag `[0x50a100]` 0x1000); then the requirement script (opcode interpreter 0x401280,
scripts at 0x4db4f8). Burrowing (tech 11) script: group 1 = unit type is Hero
(type flag 0x40) OR researched (`0x4fdc5c[player*24+tech]`, or the cheat flag); group 2 =
unit type in {Zergling, Hydralisk, Drone, Defiler, Infested Terran, Unclean One,
Hunter Killer, Devouring One}. Cloak techs: same group 1, whitelist Ghost-type or
Wraith-type heroes and units. No check reads energy, the current burrowed/cloaked state or
CHK origin. Failure only stores the reason (the message routine 0x482780 is a bare `ret`).

**Handlers** (all iterate the commanding player's selection 0x491d30 / 0x491cc0):
- Burrow 0x46a600: type flag Burrowable (0x100000), `CanUseTech(11)`; skipped if status
  Burrowed (0x10) or order already 0x74; else `0x425370` issues order 0x74 (queued by flag).
- Unburrow 0x46a710: Burrowable, `CanUseTech(11)` again (research or hero required), then
  0x438c70, which issues 0x76 only if the order is 0x74 or 0x75.
- Cloak 0x46a7f0: tech from 0x4305f0 (Ghost 1/Kerrigan 0x10/0x33 -> 10; Wraith 8/0x15 -> 9;
  else 0x18, which fails), `CanUseTech`, then 0x42fe70: no-op if already cloaked (status
  0x100); energy < cost aborts (equal passes), else deducts and sets secondary 0x6d.
- Decloak 0x46a8d0: same `CanUseTech`, then secondary order 0x6e via 0x4254e0.

**Answer.** A player without the research can neither unburrow nor decloak a CHK-cloaked
or CHK-burrowed unit by command, and cannot re-toggle it; heroes can without research.
Disabled (lockdown/stasis) units can do none of the four. Cloak costs energy (strict
`<`), decloak, burrow and unburrow cost none. Computer players: AI code calls the same
0x4019f0 with tech 11 before its own burrow order (0x4845ec..0x484600), so the research
or hero rule applies to them too; there is no separate player-type check.

**Order handlers (item 2).** Primary order dispatch is 0x434e50 (3 nested switches;
final byte table 0x435768, table 0x4355a8): 0x74 -> 0x438ab0, 0x75 -> 0x438c40,
0x76 -> 0x438c90. None of them calls 0x4019f0: Burrowing finishes by setting status
0x810 (burrowed + passive cloak), secondary 0x6d and order 0x75; Unburrowing clears it.
Orders 0x6d/0x6e are secondary orders, not primary-dispatched. So research is enforced
only when the command (or AI) is accepted, never at order execution.

**Command-card conditions** (button records 20 bytes: position, icon, condition fn,
action fn, condition var, action var, strings; Burrow at 0x4e5d24, Unburrow 0x4e5d38,
Cloak 0x4e729c / 0x4e74fc, Decloak 0x4e72b0 / 0x4e7510). Burrow 0x495fa0: any selected
Burrowable unit that passes `CanUseTech(11)` and is not burrowed. Unburrow 0x496010:
every selected Burrowable unit is burrowed and passes `CanUseTech(11)`. Cloak 0x495c30:
a selected unit passes `CanUseTech`, is not passively cloaked (0x800) and bit 0x100 is
clear. Decloak 0x495ca0: all pass `CanUseTech`, none passive, bit 0x100 set. (Corrected
below: an unresearched button is greyed, not hidden.)

**Engine.** `sc_cast` already required research or hero for both directions of both
toggles and charged cloak energy with the same boundary. The one divergence fixed: a
disabled (lockdown/stasis) unit could still toggle cloak (Burrow already refused). Tests:
`tests/starcraft/test_initial_states.c` (unresearched Ghost and Zergling stuck, researched
toggles, lockdown, energy 24/25, free decloak, hero without research).

The save regression also reselects the exact Ghost and Zergling parsed
from the CHK by their restored IDs. With research clear, both remain
hidden after the human player's commands. Enabling research allows
decloak and unburrow. The Ghost can cloak again immediately. A second
Burrow during Unburrow leaves the order intact. After the animation
restores mobility, Burrow completes and cloaks the Zergling. These are
engine observations checked against the handler gates above. The
animation sequence still needs a live retail comparison.

**Command card, settled (issue 99).** Read again in starcraft.exe:

- Values. The card builder at 0x497640 calls each record's condition (`call [edi+4]`)
  for its slot: 0 skips the record (hidden; the next record may take the slot), a
  positive value enables the button, a negative one greys it (0x4cbbc0) and its
  second string becomes the tooltip (Burrow: "Burrow: Evolve at Hatchery", Wraith
  Cloak: "Cloaking Field: Research at Control Tower").
- `CanUseTech` 0x4019f0 returns 0 for another player's unit (error 1), an unfinished
  one (0x14), a disabled one (0xa: status 0x400, timers +0x10f/+0x111), a
  hallucination (0x16) or a tech the map withholds (0x4fdb3c, the per-player
  availability table, error 2), all before research is looked at. Research is the
  requirement list at 0x4db4f8, run by 0x401280: Burrowing, Personnel Cloaking and
  Cloaking Field all begin `0xff1c OR 0xff0f` (units.dat flag 0x40 Hero, or the
  researched table 0x4fdc5c that 0x4360f2 sets when research ends), then the caster
  types. A failed group with nothing yet matched returns -1 (error 8). So an
  unresearched Burrow or Cloak is GREYED, as `m_menu.c` already did; the earlier
  "hides" reading took error 2 (availability) for research.
- Multiple units. Burrow 0x495fa0 walks the selection, skips types that cannot
  burrow, and the first burrowable unit decides: `CanUseTech` other than 1 is
  returned as is (greyed or hidden), a unit up returns 1, a unit already down passes
  to the next; none left is 0. Unburrow 0x496010: every burrowable unit is down and
  passes, else 0 (never greyed). Both sit at position 9 and Burrow, listed first,
  wins when not hidden; so a burrowed unit without the research shows Burrow greyed.
  Cloak 0x495c30 and Decloak 0x495ca0 (position 7) follow the same pattern over every
  selected unit.
- Mixed selections (0x4977a0). The active unit's set is kept when every selected
  unit's set is the same, shares its record array (Zergling and Hydralisk: 0x4e5e58)
  or is the other's fallback; otherwise set 0xf2 (Move, Stop, Attack, Patrol, Hold),
  replaced by 0xf3 when all are workers (flag 0x8), 0xf4 when all can cloak (flag
  0x200: Cloak 0x495d00, Decloak 0x495d60, each unit's own tech via 0x4305f0; a unit
  failing `CanUseTech` is skipped rather than deciding), or 0xf5 when all are Zerg
  (group flag 1) and not airborne (status 0x4) and one can burrow (the Zergling
  record array).
- The actions (OpenBW `action_burrow`, `action_cloak` and reverses) act on each
  selected unit they apply to.

Implemented in `games/starcraft/m_menu.c` (`can_use_tech`, `burrow_button`,
`cloak_button`, `toggle`): Burrow/Unburrow and Cloak/Decloak take their state and
lock from the whole selection by the rules above, retail icons (259/260, 252/253) and
hotkeys (U, C from stat_txt), and a press goes only to the units on the button's
side; sets 0xf4 and 0xf5 for mixed selections. `p_units.c` maps a cloak order to
each unit's own cloak tech. Tests: `toggle_cards` in `tests/starcraft/test_gameplay.c`.

### Arbiter fields and manual cloak controls

The installed `starcraft.exe` has SHA-256
`16cd8f0d1098f8bcd0625d5e13964c2facf2df4874636acb01c2e0bfb062b2f5`.
In the mixed card's Cloak predicate, `0x495d2e` tests status 0x800.
A passive unit contributes zero and the loop continues at `0x495d43`.
An eligible, uncloaked Wraith still enables Cloak when a field covers
the selected Ghost. Decloak at `0x495d8e` tests the same bit but branches
through `0x495d9f` to failure at `0x495db6`. Every member must qualify.
The one-type card at `0x495c30/0x495ca0` keeps the tech gate described above.

The field simulation follows the pinned OpenBW
[`bwgame.h`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L8306-L8327).
`order_InitializeArbiter` excludes hallucinations and `execute_secondary_order`
skips disabled sources. `secondary_order_CloakNearbyUnits` uses the air
weapon's range, a square search with an exclusive upper edge, then the
distance between collision boxes. It covers the same owner's eligible units.
Other Arbiters (including Danimoth), buildings, hallucinations, powerups,
nuclear missiles and units absent from the spatial search are excluded.
The units.dat powerup flag 0x800 and the runtime passive status 0x800
belong to different fields.

The port recomputes coverage from the live thinkers at the end of each
24 Hz frame. It records whether the field is the sole source of cloak.
Overlapping emitters can leave in either order. The last departure restores
self-cloak upkeep, permanent cloak or burrow as applicable. A field-covered
Ghost gains 8/256 energy per frame. A self-cloaked Ghost outside the field
spends 13/256. These follow `update_unit_energy` and the end-of-frame
cloak pass at lines 12949–12962. The model resolves sources together
after movement. Exact retail ordering within a frame, cloak animation and
the detector refresh phase still need a live comparison.

Save layout 30 uses a former padding byte for this distinction. Earlier
layouts are rejected. The consistency hash includes the marker and the
loader rejects values outside the three defined states or field coverage
without the cloaked trait. The combat fixture checks overlapping sources,
disabled and ineligible units, the exact upper edge, manual toggle rejection
and both energy rates. The gameplay fixture tests single and mixed cards,
including stale callbacks. The save fixture round-trips coverage and checks
the hash and validation.

```sh
r2 -q -e bin.cache=true -e bin.relocs.apply=true \
  -c 'pd 64 @ 0x495c30' -c 'pd 76 @ 0x495d00' -c q \
  data/STARCRAFT/install/files/starcraft.exe
SDL_VIDEODRIVER=dummy make test-starcraft
```

**Other open questions.** The mixed worker card 0xf3 and the shared-record
rule for other types such as Marine and Firebat Stim remain unmodelled.
Outside mixed cards, the local order of abilities can differ from the
retail positions for Burrow (9) and Cloak (7). The role of the flag cleared
by `0xff02` after reading 0x4f5afc is unresolved. The research group runs
first for these casters. Cheat bits 0x1000/0x800 at 0x50a100 and the names
of timers +0x10f/+0x111 remain unverified. This executable predates Brood
War and omits the Lurker from its whitelist.

## Pinned OpenBW manual toggle source

At OpenBW commit `4b046d5f65302b10cb0a745f0fecd37ec85b20a8`,
[`actions.h`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/actions.h#L779-L810)
contains the manual Cloak and Decloak handlers. Each selects Personnel Cloaking
for a Ghost or Cloaking Field for a Wraith, checks ownership and calls
`unit_can_use_tech`. Cloak also rejects insufficient energy, pays the cost and
sets the Cloak secondary order. Decloak uses the same research gate and sets
Decloak. Both methods leave their return value false even after issuing an
order, so that value does not report whether a unit changed state.

[`action_burrow` and `action_unburrow`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/actions.h#L902-L923)
call the overload that receives the player owner. It rejects a different owner
before forwarding to the general overload. The general overload in
[`bwgame.h`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L18640-L18710)
requires a completed, non-hallucinated and enabled unit with the technology
available to its owner. Ordinary Wraiths need Cloaking Field research, Ghosts
need Personnel Cloaking, and Defilers need Burrowing research. Heroes and
Lurkers are exceptions to the research check. The handlers contain no exception
for a CHK-granted initial state. Lurkers are Brood War units and are absent from
this port, so that exception remains untested locally.

The existing retail command trace and the pinned OpenBW source agree on the research requirement.
`tests/starcraft/test_initial_states.c` now includes a CHK
Wraith and the UPRP-created Defiler beside the existing Ghost and Zergling. Its
checks cover saved initial state, denied commands without the matching research,
researched toggles, Wraith energy debit, and Defiler readiness after both
burrow animations. The fixture does not test the absent Lurker exception or the
OpenBW action return value.

## Burrow animation handover

Pinned OpenBW [`bwgame.h` `order_Burrowing`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L6586-L6620)
and [`order_Unburrowing`](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L6665-L6714)
wait for `order_signal & 4` before applying or clearing the burrowed state.
The local IScript interpreter
now keeps signal bit 4 only when the current Burrow or UnBurrow order matches
the running animation. `burrow_step` completes from that signal and uses the
settled-state fallback only after that animation is no longer running.

The focused fixture writes a CHK to a unique file in the system temporary
directory with `mkstemp`, then removes it at test exit. It contains a Ghost,
Zergling and Wraith plus a trigger-created UPRP Defiler. The test loads it
through `G_DoLoadLevel`, `P_LoadThings` and `G_MissionTicker`, with
graphics and IScript from `data/STARCRAFT`. The Defiler is owned by player 1
and starts with that owner's Burrowing research disabled. It stays buried on
the denied command, then unburrows and burrows after that owner's research is
enabled. The Wraith starts at 49 energy for the paid toggle, declines a cloak
without Cloaking Field research, decloaks for free with it, and spends 25
energy when cloaking again. Its measured change was 49 to 24. The Ghost paid
cloak check explicitly starts at 50 energy and ends at 25.

The Defiler and Zergling kept `SC_BURROWED` throughout their UnBurrow orders,
including after repeated manual and trigger-style helper calls and across the
save. That status cleared at signal handover. They each had five engine tics
before a mid-animation save.
The restored IScript cursor remained active and the immediate `G_Consistency`
hash matched the pre-save hash. Both completed one engine tic after load, six
total from their orders. Defiler burrow completed in six engine tics and
Zergling burrow in seven. These are 30 Hz engine tics. Their IScript animations
advance at 24 Hz. Defiler energy was 50 before and after unburrow. Cloak
visibility still follows its existing order-start transition.

Before the signal fix, the UPRP Defiler stayed in `SC_ORDER_UNBURROW` after
240 `P_Ticker` calls. At the sampled tick its generated state was 2346 with
`nextstate` 2347, its IScript cursor had stopped, and its traits were `0x5`
while its native ready mask was `0x2` for mobility. `settled()` only accepts a
self-loop, so this state could not hand the order back to `dug_out`. The order
signal was needed to complete the transition independently of generated idle
state links.

The no-asset direct fixture also runs Zergling unburrow and burrow with no
loaded IScript program or generated burrow states. Both settle within two
engine tics. Existing `test_iscript` checks Spider Mine's Burrow script and
`test_abilities` checks a live Spider Mine burrowing through its production
path. Lurker behavior remains outside this port.
