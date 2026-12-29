# StarCraft classic format reference

## Per-player research rules (2026-11-13)

CHK `UPGR`/`PTEC` carry base-game per-player starting upgrade levels and
technology availability/researched flags. `PUPx`/`PTEx` carry expanded rows
and overlay the base sections when present. Their byte layout is two complete
player-major tables followed by global defaults and per-player `useDefault`
bytes. UPGR blocks are max levels at offset 0, starting levels at 552, global
max at 1104, global start at 1150, and default flags at 1196. PTEC blocks are
availability at 0, researched at 288, global availability at 576, global
researched at 600, and default flags at 624. PUPx/PTEx use this order with
61/44 rows.

The sources conflict: PyMS's `CHKSectionUPGR.py` and `CHKSectionPTEC.py`
interleave the two per-player tables in their reader/writer. Independent
scmJS byte offsets and OpenBW's `upgrade_restrictions` / `tech_restrictions`
instead use complete tables, and the runtime follows those offsets. Exact
payload lengths are UPGR 1748, PUPx 2318, PTEC 912, PTEx 1672 bytes. Values
initialize saved `level.upgrades`; availability gates new research and
upgrade caps also honor the DAT maximum.

The format reference identifies these as Use Map Settings rules. UPGR/PTEC
apply to `VER` 59, 63 and 64; Brood War `VER` 205/206 ignores those base
sections and reads PUPx/PTEx. Extended sections overlay base values on 59, 63
and 64. The runtime has explicit Campaign, Use Map Settings and Melee modes.
OpenBW enables Use Map Settings when external `victory_condition`,
`tournament_mode`, and `starting_units` are all zero; these setup fields are
not present in CHK. As an approximation, Campaign and explicit Use Map Settings
decode the sections, while Melee ignores them. This permits real campaign maps
such as Terran 01, whose CHK contains UPGR and PTEC, to use their authored
rules. Exact retail/OpenBW campaign setup values have not been traced.
Campaign briefing launches set Campaign; the single-player custom-map screen
and network lobby set Melee. Direct map loads default to Campaign. No current
UI selects explicit UMS; network UMS is not represented. `TYPE` identifies
RAWS/RAWB file flavor, not the selected mode. Each loaded mission saves and
hashes its mode, decoded marker, and pending single-player custom slot/race
selection. Save/load restores them before later map loads so Restart Mission
can apply the same custom roster; an explicit new mode clears the pending
selection. Peers share the same network Melee mode. Tests distinguish custom
single-player Melee from Campaign, exercise
explicit UMS decoding, and load the real Terran 01 campaign CHK. Treat
Campaign's UMS mapping as a documented inference until a retail setup trace is
available.

The runtime has the 46 base upgrade definitions, so PUPx rows 47–61 are
parsed as part of the section size but are not applied. Brood War's 44 tech
rows are represented in the existing technology slots. This is CHK-format
source evidence, not a trace of the retail executable; Stargus only validates
these lengths and skips the chunks. Focused regression:
`build/bin/tests/starcraft/test_map` (run with `SDL_VIDEODRIVER=dummy`); save
and synchronization coverage is in `test_save`.

The pinned PyMS `PyMS/FileFormats/TRG.py` normal-trigger action table identifies
IDs 54, 55 and 56 as Pause Timer, Unpause Timer and Draw, respectively; 57 is
Set Alliance Status. Earlier open-rts dispatch shifted the first three by one,
which made a Draw unpause the timer. `tests/starcraft/test_mission.c` exercises
the encoded IDs and countdown behavior. This is format-reference evidence,
not a trace of the retail executable.

Pinned OpenBW `bwgame.h` action 46 iterates matching units without excluding
hallucinations; the open-rts Order trigger now does the same. Its action 52
uses `trigger_players_pred`, which rejects player slots 8 and above, including
neutral resource owner 11. Existing open-rts resource triggers support those
owners; retail behavior and the reason for the OpenBW difference remain
unverified, so this is not treated as retail proof. The mission regression
exercises hallucinated units and resource selection separately.

Pinned OpenBW action 44 uses the action's `num_n` byte at offset 27 as the
Create Unit count, including zero; offset 20 is a separate 32-bit field. The
former implementation read offset 20 and always created at least one unit.
`test_mission` covers zero and three for both Create Unit forms. eudplib's
`stockact.py` constructs action 11 with the property slot at +20 and count at
+27; `proptable.py` explicitly numbers slots from 1. The property lookup now
subtracts one. A CHK fixture sets slot 1 to 50% HP and creates three Marines,
checking both fields together. These are tool-source findings, not a retail
executable trace; other property fields and placement remain incomplete.
OpenBW action 44 also forces mineral fields and geysers to neutral owner 11,
irrespective of the selected player, and initializes them with 1500 minerals
or 5000 gas in `trigger_create_unit`. Trigger-created deposits now use the
same vent representation as map-loaded resources. The mission regression
checks both kinds, mines and returns minerals, and checks vent closure when
the source is removed. OpenBW also initializes directly created Refinery,
Extractor and Assimilator units with 5000 gas; these keep the selected owner
and receive active vents. A save regression round-trips a dynamically added
geyser and its vent. Another fixture builds a refinery over a trigger-created
zero-gas geyser and gathers its depleted two-gas yield.
Resource-vent slots are appended and closed rather than removed when a source
disappears, preserving harvester indices; repeated create/remove triggers can
therefore grow the vent array until level teardown.
eudplib `unitprp.py` identifies UPRP data-valid bit 0x10 and the resource u32
at +8. Create Unit with Properties installs a vent using that amount (or the
standard default when absent), clamped to the engine's signed range. A
24-mineral fixture is mined and a zero-gas refinery checks depleted yield.
Applying action 44's defaults and neutral owner to action 11 is inferred:
OpenBW does not implement action 11 directly. Set Resource Amount restores
the normal rate when replenishing a depleted gas vent.
The action 52 quantity at +27 was previously ignored: the eudplib constructor
defines a bounded count (zero means All). It is now honored; a fixture sets a
different decoy at +8 and verifies only one of two deposits changes. Pinned
OpenBW's action 52 ignores the count, so this is an explicit tool-reference
choice rather than a claim of OpenBW or retail equivalence.
UPRP data-valid bits 0x04 and 0x08 select shield and energy percentages at
bytes +6 and +7, respectively, per eudplib `unitprp.py`; those values now
initialize the corresponding native fixed-point fields. Mission fixtures create
a 75%-shield Zealot and a 75%-energy Ghost. The OpenBW initial-UNIT loader
truncates shields to whole points before shifting, but computes energy in
fixed point. One-percent shields and an upgraded 33%-energy Ghost exercise the
rounding difference; applying these formulas to action 11 is inferred.

OpenBW action 24 walks the selected players' complete unit lists and does not
exclude hallucinations. Remove Unit now traverses the thinker list directly,
including hallucinations and units beyond the former 256-entry temporary
buffer. `test_mission` covers 260 units. OpenBW hides and kills those units;
open-rts invokes the unit-killed hook before its existing deferred removal so
transport cargo cleanup runs. It does not call the ordinary damage death
path, so secondary death effects and death statistics are not established as
equivalent.
OpenBW action 25 also iterates matching units at the location without excluding
hallucinations. The all-units form now has the same complete traversal; a
mission fixture covers 260 inside units and one outside. The bounded-count form
also includes hallucinations and stops at the count in the PyMS CHK action
definition; its test checks one removal. OpenBW's case 25 does not apply that
field, so its exact retail selection ordering remains unknown. Location
selection follows OpenBW's `find_units` scan over DAT inner collision bounds.
The scan's `to` edge is strict, except that it extends that edge by one when
the query's inclusive span is smaller than the largest unit extent. The x
scan also extends its endpoint range to the maximum unit width. This makes
small rectangles include edge contact while broad rectangles can exclude a
unit whose bound begins exactly at `to`; fixtures cover both, negative bounds,
and a one-pixel gap. The checked-in DAT-derived dimensions have maximum extents
of 256 pixels wide and 160 pixels high; the test asserts those values. This
matches the pinned finder implementation, not independently verified retail
behavior.
OpenBW action 25 also descends from each matched carrier into its loaded
passengers before applying owner/type selection. The mission fixture uses a
carrier whose bounds overlap the location while the passenger's own bounds do
not; it verifies that the passenger is removed for its owner while the
carrier remains. Removing a selected carrier now runs the unit-killed hook
first: mobile transports kill remaining cargo, while a Bunker unloads
passengers into free adjacent cells and kills those that cannot exit. A
regression removes a Dropship with an unselected passenger, then ticks the
simulation, and another removes a Bunker with room to eject its passenger. A
blocked Bunker ejection kills the passenger, and an orphaned loaded passenger
also dies if no Bunker ejection cell is available, preventing invisible cargo
from remaining stuck.
OpenBW's `kill_unit` unloads Bunker cargo and kills cargo in mobile transports;
the blocked-exit result follows the local placement check and has not been
verified against retail. The bounded count continues to use the PyMS-derived
engine behavior because OpenBW ignores that field. Loaded-unit elevation uses
the passenger's stored position, which loading and the transport ticker
synchronize with its carrier; if the passenger thinker runs before a moving
carrier in the same tick, that synchronization can lag by one movement update.
OpenBW checks the passenger sprite position rather than substituting the
carrier position, so the local predicate preserves the directly observed
source behavior despite that update-order limitation.

OpenBW action 22 similarly walks each selected player's full unit list without
excluding hallucinations. Kill Unit now uses that selection and the existing
damage/death path. The 260-unit mission regression checks that all deaths,
including a hallucination, enter the current death counter and give no player
a kill. OpenBW's `on_kill_unit` hook does not establish retail hallucination
statistics, so this regression documents current engine accounting only.
Kill Unit at Location (action 23) now uses the same unbounded or count-limited
selection and death path. PyMS identifies its count and location fields;
including hallucinations is inferred from OpenBW's action 22 and location
predicate, not a direct OpenBW action 23 implementation. Its mission tests
cover all 260 matches, an outside unit, and a one-unit limit.
PyMS defines Set Invincibility (action 43) with a player, unit, location and
state but no count. Its selection now reaches every matching unit, including
hallucinations, rather than truncating at 256. Inclusion of hallucinations is
inferred from OpenBW's general location predicate; OpenBW does not implement
action 43 directly. Tests cover enable, disable and toggle across 260 units,
with an outside unit unchanged.

The implemented TRIG action field reads were compared against eudplib's
`stockact.py` constructors and `action.py` layout: outcomes/preserve/wait
(1–4), transmission/text/view (7, 9–10, 12, 28), create (11, 44), switch
and timer (13–14, 54–56), AI scripts (15–16), kill/remove/resources/score
(22–27), location/unit movement and next scenario (38–39, 41), invincibility,
deaths, order, ownership and vitals (43, 45–46, 48–52), and alliance (57).
The reviewed fields agree after the +20 vitals and action 52 count corrections.
This audit does not assert full behavior: for example, transmission timing,
Move Unit placement, player-group cases and location geometry remain
incomplete, and unsupported actions were not included.
PyMS identifies action 27 as Set Score with Player, Modifier, Number and
ScoreType fields. The engine now stores the Custom category per player and
supports its Set/Add/Subtract operations for Custom. Blizzard's StarEdit
trigger FAQ also identifies minerals, gas and all score types as variables for
players who are not active in the game. Direct Set Resources/Set Score actions
and Accumulate/Score conditions use direct selectors for OWNR Inactive (0) and
Closed (8) slots. The FAQ confirms the non-active-player rule; including
Closed is an inference from the checked-in PyMS `Closed (Invalid)` owner
definition, not a retail executable finding. Defeated Human/Computer slots
(OWNR 5/6 with a defeat result) remain distinct and are not variable slots.
Ordinary unit selectors, groups and Highest/Lowest ranking participants retain
their active-slot filtering; the FAQ does not specify group/ranking membership.
Fixed non-player score categories 0–6 use separate saved variables while
active slots retain computed game scores; Custom is stored for all eligible
slots. Set Score on active categories 0–6 remains unsupported. OpenBW does not
implement action 27, so its operation semantics are format-based inference.
Score Add wraps at uint32 and score Subtract floors at zero; resource
Add/Subtract instead clamp to `[0, INT_MAX]` using a 64-bit intermediate.
Retail overflow behavior for both is unverified. These values are saved and
hashed.
eudplib `stockact.py` identifies Play WAV (8) and Transmission (7) sound
string IDs at +8. Both now play extracted scenario WAVs for the local trigger
owner using the existing briefing voice channel. The dummy-audio test checks
both paths with a native Terran 01 recording. This shared single channel,
transmission timing and portrait behavior remain approximations; unsupported
or missing WAVs are silent.
eudplib `MoveUnit` describes action 39 as teleporting selected units, not
issuing a movement order. Mobile units now move immediately using the existing
Recall placement search near the destination center; a two-unit fixture checks
bounded and All selection, immediate relocation and distinct ground positions.
That search is an engine approximation, not native placement. Blizzard's 1.03
patch notes explicitly discuss Move Unit acting on buildings; grounded
buildings without production now move to a clear footprint-aligned destination,
and blocking is rebuilt. Existing lift/land add-on detach and reconnect rules
are shared with this action. Directly moving an attached add-on also detaches
it using the lift lifecycle. Fixtures cover both forms of detachment,
reconnection at the native add-on offset and keeping the original link when
placement fails. Whether a moved add-on itself reconnects at its destination
is unknown; only moving a parent currently attempts reconnection.
The same 1.03 notes and OpenBW `trigger_create_unit` also reconnect an add-on
when a building is created. Create Unit applies the shared rule after snapping
its spawned building to a footprint-aligned position; a Factory and neutral
Machine Shop fixture exercises it.
OpenBW `trigger_create_unit` first clamps the unit's native collision bounds,
snaps the building's placement top-left to 32-pixel tiles, then invokes
`can_place_building` with the trigger owner and flags `(true, false)` before
spawning. Its placement check includes owner visibility, creep and psi,
resource-depot spacing, refinery/geyser handling and unit collision. Trigger
creation now applies the modeled `P_CanPlaceBuilding` subset (CV5 and VF4
terrain flags, occupancy, static/dynamic creep, recipient-owned psi and
build-on-type) plus footprint snapping. Refineries bypass these terrain
checks, matching OpenBW's early refinery branch, while existing build-on-type
and occupancy checks remain. It still does not reproduce owner visibility or
all special refinery/resource-depot rules, and intentionally does not charge
resources or invoke construction side effects. Those remaining native
differences are open.
OpenBW directly creates trigger-created refineries and initializes their
resource count; the worker construction path instead morphs the existing
geyser. The model retains separate geyser and trigger-refinery resource
records, and does not claim to reproduce the native hidden-tile refinery
placement exception.
OpenBW `trigger_create_unit` also assigns directly created add-ons to neutral
owner 11. Both Create Unit actions use this default here; the action 11
case is inferred from the shared creation path because OpenBW does not
implement that action. An action 11 UPRP owner property currently overrides
the neutral default; its native precedence remains unverified. Fixtures check
both defaults and the current property override.
A regression checks successful relocation and a
blocked destination. The building's own footprint is temporarily excluded
from placement checks while authored terrain and other objects remain blocked;
one-tile overlap and an authored obstacle in the overlap are tested. The
construction check also enforces creep and psi for relocation; whether retail
Move Unit applies those rules is unknown. Footprint placement is an engine approximation, and
other linked buildings, construction, gas structures, loaded units,
hallucinations and exact collision/order behavior remain open.
The action rejects destination centers outside the map before calling the
placement helper; this protects aircraft, whose Recall placement does not
perform a bounds check. The previous walking implementation also accepted an
unchecked aircraft goal. A boundary fixture covers the rejection. Retail
out-of-bounds Move Unit behavior is unknown, so rejection is an engine guard,
not a claim that the native game rejects rather than clamps.

OpenBW action 46 explicitly unburrows a selected burrowed mobile unit and
queues its requested order. This path uses the existing unburrow animation
and order queue; a fixture burrows a Zergling and executes two orders in one
trigger, checking that the latter replaces the pending order and runs after
emerging.
The same OpenBW action excludes Interceptors, Scarabs, Nuclear Missiles and
units belonging to either rescuable controller type. A fixture checks these
exclusions alongside an eligible Marine. OpenBW also skips buildings whose
current order is liftoff or landing; the fixture checks both transitions
remain intact when a trigger issues an Order.

OpenBW classifies trigger groups 14/15/16 from directed relation statuses
Enemy/Ally/Neutral (0/2/1), excluding the current owner and inactive slots.
During load, Rescue Passive and Neutral controllers receive neutral relation
in both directions with every player slot; the runtime keeps this third state
separate from combat alliance and shared vision. A normal owner selects
neutral/rescue slots, while a neutral owner can select all active players.
PyMS maps action 57 to Enemy, Ally and Allied Victory; OpenBW does not
implement it, so replacing the directed neutral relation on those assignments
is a format-based inference. Mission and save tests cover group actions,
Accumulate conditions, directed transitions and save/hash persistence.
OpenBW checks `player_slot_active` before testing every player selector.
Direct selectors for modeled slots 0–7 now use this gate too; the existing
resource-deposit path handles owners 8–11 separately. A mission test contrasts
active and OWNR Inactive player 2 for a Modify Resources action.
OpenBW creates running trigger instances only for occupied owners; triggers
enabled only for an inactive owner do not run. This supports excluding
inactive owners, but does not establish parity for the additional active
controller classes modeled by this runtime.

MRGN's 16-bit field at +18 excludes low, middle and high air and ground
heights. OpenBW checks it using VF4 minitile height for Bring, Move Location,
Order, Remove Unit at Location and Modify Unit Resources. Location-based
matching now reads those flags and uses native VF4 height and flight status;
the same filtering for other location actions is inferred. Global Command,
Kill Unit and Remove Unit do not use a location filter. A fixture covers all
six flags and distinguishes global Command from Bring at location 64. If
native terrain is unavailable or the unit is outside the map, filtering is
skipped because its native height is unknown. This adds fields to the saved
mission layout and increments its version.

OpenBW's Bring condition uses completed-unit counts for At Least and Exactly,
including transported passengers at their transport's location and elevation;
At Most uses the visible-unit count and omits hidden passengers. Bring now
handles loaded passengers this way, including when their stored position is
stale. A fixture tests both sides of a location boundary for all three
comparisons. OpenBW clears completed status while Zerg units and buildings
morph. Command and Bring now omit actively morphing Eggs, Cocoons and Zerg
buildings from At Least/Exactly counts, while At Most still counts them;
researching buildings and completed Eggs remain counted. Fixtures cover both
conditions and all comparisons. The engine does not represent unfinished
placed structures as mobjs, so broader native completion counting remains
incomplete, as does handling of powerups. OpenBW also counts stored Carrier
Interceptors and ready Nuclear Silo missiles in completed Bring counts;
both now use the owning hangar's location and height, with all three
comparison types tested. Its completed Reaver branch credits its inside count
to the Reaver type rather than Scarab; the local Bring counter now preserves
that source-specific behavior, while a Scarab selector does not count those
stored Reaver contents. The nested hangar contents are added only to specific
unit-type counters: they do not increment the completed Men or Any Unit
counters, which reflect the Carrier/Reaver itself.
Global Command reads the persistent unit counters instead of spatially
searching, and its fighter production creates real unit records before hiding
them inside the Carrier/Reaver. Those completed hidden fighters therefore
count in Command as well. Because this engine stores docked fighters only as a
hangar count, Command now adds it only for the matching fighter and the
fighter's DAT group flags. Scarabs have only the Protoss group flag, so they
count for the specific Scarab selector but not Men or Any Unit; Interceptors
carry the Men flag. A ready Silo missile is also a hidden unit in global
Command counters, including At Most. When fighter training starts, OpenBW
creates one hidden, incomplete unit immediately; Command At Most counts that
active product, but not later queued products. The local check reads only the
active production item plus stored hangar contents. Bring retains its separate
completed-only rules above. `test_mission` checks stored Interceptors and
Scarabs across all comparisons, Scarab Any Unit, Carrier+Interceptor Bring
Any/Men, the Reaver-specific Bring credit, a ready missile, and an active
fighter production with a queued tail. Starting Nuclear Strike consumes the
Silo's stored missile locally and records `SC_ORDER_NUKE` on the Ghost; the
Command counter now counts that order as one virtual missile until the channel
resolves, avoiding a gap after Silo consumption. The local model still resolves
the strike immediately at the end of the paint order instead of creating and
tracking OpenBW's missile projectile during flight.
The installed retail Command and Bring handlers select each player's
counter, including for a specific unit and At Most. The All Players loop
sums the active players then slots 8 through 11. The earlier OpenBW
interpretation multiplied the trigger owner's count by the group size,
which lost two rescue missions immediately. See the [executable trace and
campaign checks](SC_EXE_FINDINGS.md#command-and-bring-player-selection).
Bring At Most still omits loaded passengers and stored hangar contents.

OpenBW classifies Gantrithor and Warbringer as Carrier and Reaver variants,
allows them to build and launch Interceptors and Scarabs, and fixes their
hangar capacities at eight and ten regardless of upgrades. The native
units table identifies their rows as 82 and 81 respectively. These heroes
now use the shared production, launch, AI and trigger hangar paths. Fixtures
build and launch each fighter and exercise Modify Hangar and Gantrithor Bring.
PyMS identifies the UNIT +14 validity bit 0x20 and +24 hangar count; Stargus
also reads the count, and Blizzard 1.03 explicitly mentions neutral preplaced
Carriers with a nonzero count. Those fields now initialize Carrier/Reaver
variants, including neutral owners. The corresponding UPRP +12 field is
handled for Create Unit with Properties by inference from PyMS's matching
schema. OpenBW parses but does not apply these counts, so native treatment of
out-of-range values is unknown; this engine clamps initial counts to the
current hangar capacity to prevent unbounded fighter creation. Fixtures cover
validity flags, neutral ownership, oversized values and save/load.
OpenBW's UNIT loader also applies valid shield and energy percentages at
bytes +18/+19, with shield points truncated before fixed-point conversion and
energy scaled against the owner's maximum, both capped at their maximum.
UNIT and UPRP now share that initialization; fixtures cover absent flags,
one-percent shields, upgraded fractional energy, oversized percentages and
save/load. OpenBW stores explicit energy for non-casters too, using 200 as
the ordinary maximum and 250 for heroes; UNIT now preserves that state, with
the same UPRP behavior inferred from the shared property path. Non-casters
still expose no usable energy in the engine. Initial UNIT hit-point precision
uses OpenBW's fixed-point percent calculation, capped at maximum with a
minimum of 1/256 HP for a nonzero-max unit. The existing integer HP and wound
fields preserve that fraction; UPRP uses the same rule by inference. Fixtures
cover zero, one, invalid and over-100 percentages and a save round trip.
Modify Unit Hit Points and an Archon merge clear the previous fractional wound
when setting whole health. General morph health scaling remains a separate
approximation.
OpenBW's UNIT loader enables invincibility when both the +12 valid-status
word and +26 state word contain bit 0x10. This now initializes the existing
invincibility flag; a fixture checks all four bit combinations and damage
immunity. Its status ticker also skips Plague damage while a unit is
invincible, and Irradiate uses `weapon_deal_damage`, which rejects invincible
targets. The local periodic Irradiate and Plague ticks now preserve that
immunity. Tests use their native 37- and 75-beat durations: an invincible
Irradiate host still damages a vulnerable neighbor while a separate invincible
neighbor stays unharmed; combat is disabled on all three units. Both effects
expire while their invincible host stays unharmed, and Plague damage resumes if
invincibility clears before its timer ends. OpenBW's `deal_irradiate_damage`
also handles a burrowed host as a self-only target and redirects a loaded
host's effect to its carrier; area ticks exclude other burrowed units, Larva,
Eggs and Lurker Eggs. Focused fixtures check the burrowed and loaded paths.
OpenBW measures area distance between unit bounding boxes; a test confirms a
large Ultralisk 36 pixels from the host is still within range although its
centre is beyond 32 pixels. Frozen Marine fixtures distinguish 32-pixel from
33-pixel box gaps and diagonal `(24,24)` / `(25,24)` gaps, which OpenBW's
integer approximation counts as 32 / 33 respectively. These diagonal gaps
use the asymmetric Ghost and Marine DAT boxes. Allied and enemy organic
victims are both tested.
These edge cases are OpenBW source parity, not retail verification. OpenBW initializes hallucinations
when bit 8 is set in both words,
starts a 1350-frame lifetime except for turret subunits, removes Carrier
interceptors and marks Reaver scarabs as illusions. UNIT now initializes that
lifecycle; UPRP shares it by inference. Fixtures cover both flag words,
lifetime, Carrier/Reaver hangars, non-damaging illusion scarabs and save/load.
OpenBW gives each already-stored Reaver scarab its own timer; this engine's
integer hangar starts a scarab's lifetime only when it launches, so docked
illusion scarabs do not independently expire.
OpenBW `create_hallucination` gives each copy full hit points and duplicates
both stored and deployed Reaver scarabs into its hangar. Spell-created copies
now do the same; fixtures cover a wounded target and both scarab sources.
OpenBW `unit_tech_target_valid` rejects Interceptors as Hallucination targets.
The spell now rejects them before spending energy; a unit fixture checks the
rejection alongside a valid Zealot cast.
OpenBW allows hero Tassadar (units.dat row 79) to use Psionic Storm and
Hallucination without player research. Tassadar now exposes and casts both;
the command card and computer tactics use the same hero-aware research check
as casting. Fixtures exercise direct casts, enabled buttons and autonomous
Storm without research.
OpenBW's Psionic Storm splash loop measures each target from the spell point
to the target's bounding box; the local strike now uses that same range rule.
Frozen Ultralisk fixtures distinguish 48-pixel from 49-pixel box gaps and
diagonal gaps `(37,35)` / `(38,35)`, which OpenBW's integer approximation
counts as 48 / 49 respectively. The point-to-box cases use the Ultralisk DAT
box and one immediate cast, without duplicate storm creation.
OpenBW indexes each unit by its inner box, and Dark Swarm protection searches
the target's inner box in that index. The finder expands each query's upper
edge by one only when that query axis is smaller than the largest unit extent
(OpenBW `unit_finder` constructor); a max-width query keeps its strict upper
edge. The local check models that per-axis rule. Ultralisk fixtures check
horizontal centers at 98/99/100 pixels and vertical centers at 95/96 pixels,
matching the asymmetric DAT extents. The 256-pixel Floor Hatch type (units.dat
row 204, marked UNUSED and non-building) checks the maximum-width case: a cloud
whose inner `from.x` is one pixel before the query's `to.x` overlaps, while a
cloud whose `from.x == query.to.x` is excluded because no expansion applies.
OpenBW also classifies the Matriarch (units.dat row 49) as a Queen and the
Unclean One (row 52) as a Defiler for their spell sets, with their
research-gated spells available to heroes. Their abilities now appear and
work through the same card, casting and AI paths. Fixtures exercise direct
casts, unresearched command buttons and autonomous Broodling/Plague use.
OpenBW lists Infested Kerrigan (units.dat row 51) as a caster of Consume,
Ensnare and Psionic Storm without research. She now exposes and casts all
three and uses existing spell tactics; fixtures cover direct casts, an AI
Storm and enabled command buttons. The engine's generic card also uses an
otherwise empty slot when a unit has four abilities; exact native card
placement remains an approximation.
OpenBW's Ghost classification includes Sarah Kerrigan (units.dat row 16),
allowing her Lockdown and Personnel Cloaking without research. Her existing
cloak path is now joined by Lockdown and the Ghost AI tactic. Fixtures check
direct casts, enabled ability buttons and autonomous Lockdown; nuclear strike
is not added, since OpenBW's Nuke Paint order requires the ordinary Ghost.
OpenBW likewise names Magellan (units.dat row 22) as a Science Vessel caster
of Defensive Matrix, EMP and Irradiate, with hero research exemptions for
the latter two. Magellan now has those casting, card and AI paths; fixtures
cover each spell, autonomous Irradiate and enabled buttons without research.
OpenBW also grants Yamato Gun without research to the Battlecruiser heroes
Hyperion and Norad II (units.dat rows 28 and 29). Both now use the existing
casting, card and AI paths; fixtures check direct damage, autonomous use and
unresearched buttons. OpenBW also lists the Brood War hero Gerard DuGalle,
which is not identified in this checked-in unit table.
OpenBW classifies Edmund Duke's tank and siege variants (units.dat rows 23
and 25) as Siege Tanks and lets the hero transform without research. Duke now
uses dedicated transform states and his own two unit types, including the
command card and AI tactic. Fixtures exercise both directions, retained HP
and selection, and saving during a transform. The transform timing remains
the engine's existing two-second approximation; adding states shifts compiled
script state IDs, so the StarCraft save layout version was incremented.
OpenBW's UNIT loader also assigns a preplaced Broodling a 1800-frame removal
timer. It now uses the same lifecycle as spawned Broodlings, retaining the
shorter 1350-frame timer when also hallucinated. A fixture checks both
lifetimes and expiration.
OpenBW's global Command counters exclude hallucinations, while Bring's
spatial counters include them; both exclude turret subunits. The engine now
mirrors that distinction, and Move Location can select an illusion as in
OpenBW `trigger_find_unit`. Fixtures cover all three comparisons, turret
exclusion and Move Location. Move Location also excludes turret subunits,
which OpenBW never inserts into its spatial unit finder. Other trigger selectors' hallucination handling
remains approximate.
OpenBW `trigger_unit_pred` checks a transport's loaded passengers when
selecting a Move Location anchor, then returns the transport's position.
Move Location now matches loaded cargo by its own owner/type while using the
transport's position and elevation; fixtures exercise stale passenger
positions on both sides of a location and differing ownership. Nested cargo
and carried powerups remain unimplemented.
OpenBW's global Kill and Remove actions explicitly skip turret subunits,
and Remove at Location does likewise. Shared type matching now excludes
them for those selectors and other unit-targeting actions; behavior for the
remaining actions, including Kill at Location, is inferred. Fixtures verify
all four Kill/Remove action variants against an eligible Marine.
OpenBW initializes a preplaced resource unit's amount to zero and reads UNIT
+20 only when +14 validity bit 0x10 is set. The loader now follows that rule
for mineral fields, geysers and refineries, including zero-resource vent
state; oversized values clamp to the engine's signed storage range. A fixture
checks valid and invalid fields, depleted gas behavior and mining a valid
preplaced patch. OpenBW removes a zero-resource mineral field when a worker
finishes gathering it; such a field now remains targetable until that harvest,
then disappears without yielding resources, as exercised by a second fixture.

OpenBW's Wait action allows only one outstanding wait per trigger owner;
other triggers continue until they reach their own Wait. Trigger execution
now enforces that contention while retaining per-trigger saved progress. A
two-trigger fixture checks that actions before the second Wait still run,
then the two waits finish in sequence. Expired waits recheck contention when
resuming; a reverse-order fixture also saves and restores that pending state.
Wait timing remains tied to this engine's mission ticks rather than a claim
of native trigger-cycle timing.

OpenBW's Set Resources reads the action quantity as an unsigned 32-bit value.
The engine stores resource balances as signed integers, so Set and Add now
clamp to `INT_MAX` and Subtract clamps to zero instead of overflowing or
interpreting high-bit quantities as negative. This is a storage limitation,
not a claim of native overflow behavior; score accounting also remains an
approximation. A fixture exercises all three operations with `0x80000000`.
Harvest income, production refunds and the approximate gathered/spent
counters also saturate at the signed storage limit; mining and cancellation
fixtures cover credits arriving near that limit.
Countdown action 14 also carries an unsigned seconds quantity. Set, Add and
Subtract use widened millisecond arithmetic and clamp to the current signed
storage range; a high-bit quantity fixture covers all three. Blizzard's 1.03
notes state a countdown maximum of 99:99:99, but its exact internal limit is
not established here, so this storage clamp is not claimed as native timing.

OpenBW's `orders.dat` `targets_enemies` flag covers Fire Yamato Gun,
Move-to-Fire Yamato Gun, Cast Lockdown, Cast Parasite and Cast Spawn
Broodlings. When Give Units changes a target so one of these active casts is
no longer against an enemy, OpenBW clears the order's target-unit reference.
This runtime cancels that cast and stops its approach, because its cast step
would otherwise continue moving toward the cached target position. Other
casts, such as Irradiate, retain their order because their native flag is
clear. A fixture checks a moving Lockdown caster and verifies that a
previously queued attack survives the target's transfer and activates; this
engine's command queue is separate from the active cast/order state.

The implemented condition field reads were compared against eudplib
`stockcond.py` and `condition.py`: timer (1, 12), Command/Bring/resources/kills
(2–5), Command Most/Least and their location forms (6–7, 16–17), switch (11),
opponents (14), deaths (15), Always/Never (22–23). Conditions 6, 7, 16 and 17
have no player argument: they compare the executing trigger owner. They formerly
used the unused player field, normally zero; two-player fixtures now use a
conflicting player-field value for all four cases. eudplib also describes
neutral and rescuable players participating in Most/Least comparisons. Fixtures
cover active OWNR 7 and 3 slots within 0–7 for both conditions; owner slot 11
is still excluded by the engine's eight-player selector. Tie behavior,
completion and collision-box location semantics remain incomplete or unverified.

eudplib `SetDeaths` and `Deaths` use 32-bit quantities. Death counters now use
unsigned 32-bit storage and comparisons; Add wraps at 32 bits and Subtract
clamps at zero, consistent with eudplib trigger arithmetic. Mission tests
cover values above INT_MAX, wrap, subtraction and a 3-billion aggregate
resource comparison; the save test round-trips a high counter. Natural death
increments still saturate at UINT32_MAX; native behavior at that boundary is
unknown. Score presentation retains its former 65535 cap. The changed saved
mission layout increments the StarCraft save signature, so older engine saves
are rejected rather than misread.

PyMS defines Modify Unit Hit Points (action 49) with a quantity that may be
All and a percentage in 0–100. It now shares the complete traversal used by
energy and shield modification instead of truncating All at 256 units; the
mission regression checks 260. Correction: eudplib `stockact.py` encodes the
percentage for actions 49–51 at +20, not +8 as previously implemented and
tested. Fixtures now use conflicting values in those two fields to verify the
correct field. The existing exclusion of hallucinations and center-based
location matching remain unverified approximations.
PyMS `action_destplayer` allows Current Player (13) as a Give Units destination.
Action 48 resolves it to the trigger owner. Pinned OpenBW `trigger_give_unit_to`
rejects direct resource, hallucination, fighter and add-on targets and transfers
passengers, fighters and attached structures; `give_unit_to` deselects, cancels
production and idles completed units. The implementation transfers the linked
mobjs, clears ordinary orders and selection, and cancels/refunds supported
production. Completed units reset through action-free spawn initialization, so
they cannot fire during the transfer; units retaining construction production
keep their state. The mission test covers passengers, add-ons, fighters and a factory
queue. OpenBW transfers one hidden worker harvesting a completed refinery; our
worker remains outside while mining, so transferring one same-owner worker in
the mining phase on that refinery's vent is an approximation of that condition.
The regression sends an SCV to mine gas, then checks the transfer, release of
its vent claim, and a worker still traveling to the refinery. OpenBW
also grants unit-specific technologies and copies higher upgrade levels from
the old owner. The implemented classic-unit mappings use techdata/upgrades.dat
rows; the mission regression checks Marine U-238 and unconditional Stim Pack
granting. Brood War-only mappings, cancellation failure and other destination
groups remain incomplete. Loaded units cannot be selected directly; they move
with their transport. The action counts successful transfers and its All form
does not use the former 256-entry buffer. OpenBW's action 48 itself
is not implemented in the pinned source, so the trigger call is inferred from
its ownership-transfer procedure. OpenBW `set_unit_owner` at 2699–2726 clears
an active order target only when that order targets enemies and the transferred
unit is no longer an enemy. The runtime therefore preserves `attack.target`
for `MF_HEAL`/`MF_REPAIR` support orders, and uses the attacker's directed
alliance bit to classify the target after transfer. OpenBW's
`unit_target_is_enemy` at 8156–60 uses `sprite.owner` when `owner` is 11.
The model stores that value separately as `sc.sprite_owner`; neutralized units
keep `team == 11`, so sight and AI allegiance continue to use the neutral
team. OpenBW `give_unit_to` sets sprite owner to a new active
owner (lines 3196–3198) but keeps it when transferring to owner 11; the engine
does the same. Scenario and production spawns initialize the field, as do
UPRP owner overrides; add-on reconnection and Command Center infestation set
it to their new active owner. In-place morphs preserve it. It is saved and
hashed. OpenBW image modifier 14 also reads `sprite.owner` at lines 14540–14543;
the StarCraft renderer now selects the sprite-owner palette only for neutral
units while leaving `team` untouched for sight and AI. A retained player owner
uses that player's palette map; an originally neutral owner retains palette
id 11 because player palette maps only cover IDs 0–7. The mapping follows
source ownership fields; retail pixels were not independently traced. Pending
queued attacks remain untouched; mission tests cover
one-way alliance, neutralization, sight and AI behavior, support targets, and
queued target retention. The save test checks persistence and hash coverage.
The shared `P_DamageMobj` call subtracts HP directly; shield absorption, armor,
and invincibility checks occur in StarCraft's combat path before that call.
The mission regression also kills a shielded Zealot and an invincible Zealot
and verifies both death counts, consistent with OpenBW's direct `kill_unit`.

Pinned OpenBW action 38 searches the action's first location for a matching
unit, shifts the second location by the unit's offset from the first location's
center, and clamps the shifted rectangle to map bounds. The previous open-rts
implementation searched the second location and recentered the first. The
mission regression checks an offset match and both locations. Location
elevation flags and OpenBW's recursive loaded-unit matching remain unmodeled.
When no unit matches, OpenBW still clamps the target location; the test covers
this. OpenBW's unit finder scans inner collision-box endpoint entries and
applies span-dependent bounds as described above; the current selector applies
the same candidate bounds in thinker order. Bring and actions 23/25 now have
boundary tests. Multiple candidates can still differ because open-rts does not
use OpenBW's spatial ordering.
An all-zero ordinary MRGN rectangle no longer expands to the whole map. The
special Anywhere location remains 64; OpenBW uses the stored location rectangle
for ordinary location searches. A Bring-condition regression checks that a
unit away from the origin does not satisfy an all-zero location. OpenBW's
Bring finder visits the carrier, then counts its loaded units recursively; the
carrier must first pass the same span-dependent finder bounds. The loaded
passenger fixture covers both a match and a wide-rectangle edge exclusion.

The mission runtime accepts up to 256 MRGN records and preserves all of them
through save/load and consistency hashing. OpenBW's `bwgame.h` documents MRGN
as 64 or 256 entries and reads each 20-byte record; Stargus `Chk.cpp` accepts
any MRGN length divisible by 20. PyMS `CHKSectionMRGN.py` instead pads older
maps to 64 records and VER SC104+ maps to 255. This is an unresolved source
conflict about the extended count; the runtime uses the requested 256-record
bound and rejects malformed or larger sections. A synthetic CHK verifies
trigger selection with location 65 and rejects 257 records.

Pinned OpenBW action 15 recognizes AI script IDs `+Vi0` through `+Vi7` as
granting the trigger owner vision from the named player. open-rts now applies
these IDs to its per-viewer sight masks without changing combat alliances;
`test_mission` checks directionality. Sight masks already round-trip in shared
save data. The action refreshes sight immediately so newly shared terrain is
marked explored, and the mission and save tests cover that and persistence.
Other AI scripts remain outside this focused implementation.
PyMS `Docs/PyTRG.html` also identifies `-Vi0` through `-Vi7` as disabling
shared vision. These scripts now clear the corresponding viewer mask and
refresh sight; a mission test checks that current vision ends while explored
terrain remains. OpenBW's pinned switch only implements the enable scripts.
The engine retains a player's own sight when the script names itself; retail
self-target behavior is unverified.
OpenBW `trigger_opponent_count` counts active player slots without requiring
units and uses non-allied-victory status, which requires alliance in both
directions. Opponents conditions now follow those two rules for playable slots;
the regression covers empty and asymmetrically allied players and an inactive
source. OpenBW's `trigger_players_pred` implements its group 26 check with
mutual alliance but does not implement Set Alliance Status (action 57).
open-rts collapses that action's Ally and Allied Victory values to the same
mask, so any distinct victory-status effects are not modeled. Rescue/neutral
controller treatment and defeated-player state remain incomplete; this is not
a claim of full opponent-count parity.
eudplib `ModifyUnitHangarCount` defines action 53 as adding at most the +20
quantity to the hangars of the +27 count of units at a location (zero means
All). It now adds docked interceptors or scarabs to Carrier/Reaver hangars,
bounded by the engine's upgrade-aware capacity and counting launched fighters
already linked to the unit. Fixtures cover both types, normal and upgraded
capacities, bounded and All selection, an in-flight fighter and a decoy +8
field; a save fixture round-trips the hangar and its linked fighter. The capacity accounting,
center-based selection, hallucination exclusion, heroes and other unit types
remain approximations; OpenBW does not implement action 53 in its trigger
switch, so this is not an executable or full retail behavior claim.
PyMS defines Run AI Script and Run AI Script at Location (actions 15 and 16)
with a script ID and, for the latter, a location, but no player parameter.
Their existing generic-AI fallback now enables the executing trigger owner
instead of treating an unused field as a player selector; a two-player mission
test covers both forms. The fallback is an engine approximation and does not
execute or establish the behavior of arbitrary native AI scripts.

This document records the native formats examined while adding the StarCraft
catalog, checked against the local retail files and pinned reference sources
on 2026-10-08. It is an implementation reference, not a complete StarCraft
specification. Implementation descriptions (including “current” below) refer
to the initial catalog baseline, commit `a23c42d`, except the terrain/map
addendum in section 7. All offsets below are decimal unless prefixed `0x`.
Multibyte integers are little-endian; `u8/u16/u32` and `s8` denote unsigned
and signed fixed-width values. File offsets are absolute unless stated otherwise.

Read alongside [investigation findings](SC_EXE_FINDINGS.md), which contain
input fingerprints, extraction results, disproven assumptions, and fidelity
limits, and [source provenance](../REFERENCES.md#starcraft--stargus-2026-10-08).

Evidence labels used here:

- **Confirmed locally:** inspected bytes and/or exercised by our C decoder/tests.
- **Reference-defined:** described by the pinned Stargus/PyMS sources; not every
  field has been independently verified in the retail executable.
- **Implementation:** current plugin behavior, which may be a deliberate subset.
- **Unknown:** not established; no executable address or behavior is invented.

## 1. Containers, names, and inventory

The local input chain is:

```text
StarCraft.iso
  -> disc/INSTALL.EXE                     installer containing an MPQ
     -> install/files/stardat.mpq         game MPQ
        -> native/arr, rez, unit, ...     unchanged member bytes
     -> install/files/font/*.fnt          fonts outside the game MPQ
     -> install/files/starcraft.exe       original executable, retained
```

ISO extraction uses `bsdtar`. MPQ extraction uses StormLib's C API through
`tools/sc_import/main.c`; the runtime does not parse MPQ archives. MPQ hash
entries do not provide a complete directory of original filenames on their
own: Stargus's `mpqlist.txt` supplies known names. Installer lookup additionally
tries the `files\` prefix. Therefore “all enumerated entries extracted” is
not a claim that every unknown name was recovered. StormLib's synthetic names
are retained when used. Paths are normalized to lowercase `/`; data bytes
are not rewritten. No original EXE is executed during extraction.

A full import produced 782 installer output files and 2,897 game output files.
See the [post-import layout](SC_EXE_FINDINGS.md#verified-post-import-layout-2026-12-13)
for the files to keep after extraction.
Use `rg --files --hidden --no-ignore` when recounting: ordinary `rg --files`
hides eleven installer files under the current ignore rules. The game output
includes 782 GRPs, 477 SMKs, 368 PCXs, 966 WAVs, 79 BINs, 20 TBLs and 11 DATs.
These are archive inventory counts; the renderer currently uses 148 unique
unit GRPs, not every graphic in the archive.

| Family/path | Role | Initial implementation |
| --- | --- | --- |
| `arr/*.dat` | Parallel unit/image/portrait/rule columns | Selected image and portrait chains; offline unit balance import |
| `arr/*.tbl`, `rez/stat_txt.tbl` | String and filename tables | Image/portrait filenames and unit names |
| `unit/**/*.grp` | Unit images, effects, command icons, wireframes | All 228 unit slots; command and wireframe subsets |
| `unit/**/*.lo?` | Per-frame overlay locations | Special-overlay LOL positions for turrets |
| `scripts/iscript.bin` | Image animation bytecode | Bounded visual-path compiler |
| `rez/*.bin` | Dialog/control layout resources | Main menu, pause menu and catalog HUD records |
| `glue/**/*.pcx`, `game/*.pcx`, `dlgs/*.grp` | UI art and palette ramps | Original menu and Terran console |
| `portrait/**/*.smk`, `glue/mainmenu/*.smk` | Portrait and menu animation | Video and per-frame palettes |
| `tileset/*.cv5/vx4/vr4/wpe` | Terrain composition and palette | Badlands |
| `tileset/*.vf4`, `tileset/*/dddata.bin` | Additional terrain metadata | Retained, not decoded by this plugin |
| Other BINs, TRGs, GOTs, maps and WAVs | AI/map/rule/sound resources | Retained; not evidence of implemented gameplay |

The extension `.bin` does not identify a single format. Never run a dialog
parser on IScript, AI bytecode, or terrain `dddata.bin` just because the suffix
matches. SCM/SCX/CHK mission parsing was not investigated in this task; the
catalog is constructed in C rather than loaded from a retail mission.

## 2. TBL string tables

Confirmed lookup used by `tbl_string` in `games/starcraft/w_assets.c`:

| Offset | Type | Meaning |
| --- | --- | --- |
| 0 | u16 | Number of string entries, N |
| 2 | N × u16 | Offsets of NUL-terminated strings |
| Offset from table | bytes | String data; not assumed to be UTF-8 |

Native filename references are **one-based**: reference `k` reads the u16
at file offset `2*k`; zero means no entry. Thus reference 1 reads the first
offset at byte 2. Validate both the offset span and a terminating NUL.
Multiple references can share strings; do not require distinct offsets.

For unit slot `i`, the importer reads `stat_txt.tbl` entry `i+1`. It keeps the
first NUL-terminated name, removes bytes below 32, escapes quotes/backslashes,
and writes non-ASCII bytes as C octal escapes. This is sufficient for the
local data, not a complete localized text/markup implementation.

## 3. DAT: column arrays, not interleaved records

DAT columns are stored back-to-back. A per-entry size such as 15 for flingy
or 38 for images is the sum of field widths, **not** a disk record stride.
For a column of width W beginning at B, entry i is at `B + W*i`.

### units.dat

The importer accepts classic 19,192-byte and expanded 19,876-byte layouts.
Both sizes were verified on the [combined discs](SC_COMBINED_DATA.md).
Both have 228 slots. Width-zero columns below are absent from classic data
and have width one in the expanded layout. Their classic offsets mark the
insertion boundary, not a readable field. Short columns have their own index
ranges: infestation/addon positions cover native IDs 106..201; ready/annoyed/
acknowledgement sounds cover IDs 0..105. Do not index those arrays by an
unadjusted arbitrary unit ID.

Field names come from Stargus's `src/kaitai/units_dat.ksy`. Offsets are computed
from the widths/counts used by our C importer and checked to end at the two
accepted file lengths. Names for unused fields are reference-defined.

| Column | Field | Classic width | Entries | Classic start | Expanded start |
| --- | --- | --- | --- | --- | --- |
| 0 | `flingy` | 1 | 228 | 0 | 0 |
| 1 | `subunit1` | 2 | 228 | 228 | 228 |
| 2 | `subunit2` | 2 | 228 | 684 | 684 |
| 3 | `infestation` | 2 | 96 | 1140 | 1140 |
| 4 | `construction_animation` | 4 | 228 | 1332 | 1332 |
| 5 | `unit_direction` | 1 | 228 | 2244 | 2244 |
| 6 | `shield_enable` | 1 | 228 | 2472 | 2472 |
| 7 | `shield_amount` | 2 | 228 | 2700 | 2700 |
| 8 | `hit_points` | 4 | 228 | 3156 | 3156 |
| 9 | `elevation_level` | 1 | 228 | 4068 | 4068 |
| 10 | `unknown` | 1 | 228 | 4296 | 4296 |
| 11 | `rank` | 1 | 228 | 4524 | 4524 |
| 12 | `ai_computer_idle` | 1 | 228 | 4752 | 4752 |
| 13 | `ai_human_idle` | 1 | 228 | 4980 | 4980 |
| 14 | `ai_return_to_idle` | 1 | 228 | 5208 | 5208 |
| 15 | `ai_attack_unit` | 1 | 228 | 5436 | 5436 |
| 16 | `ai_attack_move` | 1 | 228 | 5664 | 5664 |
| 17 | `ground_weapon` | 1 | 228 | 5892 | 5892 |
| 18 | `max_ground_hits` | 0 | 228 | 6120 | 6120 |
| 19 | `air_weapon` | 1 | 228 | 6120 | 6348 |
| 20 | `max_air_hits` | 0 | 228 | 6348 | 6576 |
| 21 | `ai_internal` | 1 | 228 | 6348 | 6804 |
| 22 | `special_ability_flags` | 4 | 228 | 6576 | 7032 |
| 23 | `target_acquisition_range` | 1 | 228 | 7488 | 7944 |
| 24 | `sight_range` | 1 | 228 | 7716 | 8172 |
| 25 | `armor_upgrade` | 1 | 228 | 7944 | 8400 |
| 26 | `unit_size` | 1 | 228 | 8172 | 8628 |
| 27 | `armor` | 1 | 228 | 8400 | 8856 |
| 28 | `right_click_action` | 1 | 228 | 8628 | 9084 |
| 29 | `ready_sound` | 2 | 106 | 8856 | 9312 |
| 30 | `what_sound_start` | 2 | 228 | 9068 | 9524 |
| 31 | `what_sound_end` | 2 | 228 | 9524 | 9980 |
| 32 | `piss_sound_start` | 2 | 106 | 9980 | 10436 |
| 33 | `piss_sound_end` | 2 | 106 | 10192 | 10648 |
| 34 | `yes_sound_start` | 2 | 106 | 10404 | 10860 |
| 35 | `yes_sound_end` | 2 | 106 | 10616 | 11072 |
| 36 | `staredit_placement_box` | 4 | 228 | 10828 | 11284 |
| 37 | `addon_position` | 4 | 96 | 11740 | 12196 |
| 38 | `unit_dimension` | 8 | 228 | 12124 | 12580 |
| 39 | `portrait` | 2 | 228 | 13948 | 14404 |
| 40 | `mineral_cost` | 2 | 228 | 14404 | 14860 |
| 41 | `vespene_cost` | 2 | 228 | 14860 | 15316 |
| 42 | `build_time` | 2 | 228 | 15316 | 15772 |
| 43 | `requirements` | 2 | 228 | 15772 | 16228 |
| 44 | `staredit_group_flags` | 1 | 228 | 16228 | 16684 |
| 45 | `supply_provided` | 1 | 228 | 16456 | 16912 |
| 46 | `supply_required` | 1 | 228 | 16684 | 17140 |
| 47 | `space_required` | 1 | 228 | 16912 | 17368 |
| 48 | `space_provided` | 1 | 228 | 17140 | 17596 |
| 49 | `build_score` | 2 | 228 | 17368 | 17824 |
| 50 | `destroy_score` | 2 | 228 | 17824 | 18280 |
| 51 | `unit_map_string` | 2 | 228 | 18280 | 18736 |
| 52 | `broodwar_flag` | 0 | 228 | 18736 | 19192 |
| 53 | `staredit_availability_flags` | 2 | 228 | 18736 | 19420 |

The committed `units.inc` contains name, integer HP, special flags, placement
width/height, sight, right-click action, editor group bits, mineral/gas costs,
portrait ID, and `staredit_availability_flags`. That final u16 comes from
column 53 at byte offset 18736 in classic DAT and 19420 in expanded Brood War
DAT, and covers all 228 units. HP is stored in DAT as a u32 with eight
fractional bits;
our importer shifts it right by eight. Placement is two u16 pixel dimensions;
unit dimensions are a separate eight-byte field and are not substituted for
placement dimensions. The current field named `race` stores editor group bits,
not a normalized race enum; `orders` stores the default right-click action,
not the complete orders.dat state machine. These naming differences matter
when extending the plugin.
Later columns hold build time, supply, armor, scores, shields, subunit, the
ground and air weapons.dat rows, size and top speed; `weapons.inc` and
`techs.inc` come from `sc_catalog native weapons` and `native techs` (see
[the combat findings](SC_EXE_FINDINGS.md#combat-model-from-the-dats-2026-10-09)).

Balance remains committed C literals under this repo's architecture. Runtime
DAT reads resolve artwork; editing retail HP bytes alone will not change the
compiled catalog's balance. Re-run `sc_catalog` and review the literal diff.

### flingy.dat

Confirmed size 2,760 bytes, N=184. Reference-defined columns:

| Column | Start | Width | Usage |
| --- | --- | --- | --- |
| sprite | 0 | 2 | Runtime native sprite ID |
| speed | 2N | 4 | Top speed, 1/256 px per frame; `units.inc` speed |
| acceleration | 6N | 2 | Not simulated |
| halt_distance | 8N | 4 | Not simulated |
| turn_radius | 12N | 1 | Not simulated |
| unused | 13N | 1 | Unknown purpose |
| movement_control | 14N | 1 | 2: the walking script moves the unit (catalog speed) |

### sprites.dat

The 2,081-byte classic table has 386 rows. Its image column occupies
bytes 0 through 771 as little-endian 16-bit indices. The health bar
column covers sprites 207 through 385, followed by one unknown byte
per sprite. The visibility column starts at byte 1337. It contains a
zero for sprite 370, which [OpenBW hides on creation](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/bwgame.h#L15323-L15326).
The [projectile comparison](SC_PROJECTILE_VISUALS.md#flame-thrower-behavior-5-test_flames)
checks its hidden damage carriers.

The [expanded layout](https://github.com/OpenBW/openbw/blob/4b046d5f65302b10cb0a745f0fecd37ec85b20a8/data_loading.h#L1658-L1682)
starts its three short columns at sprite 130. Its row formula
`130 + (size - 520) / 7` yields 353 on the classic data, missing
door references near the end of the image column.

### images.dat

Confirmed size 28,690 bytes, N=755. Fields and column starts:

| Field | Start | Width | Current use |
| --- | --- | --- | --- |
| grp | 0 | 4 | One-based images.tbl filename |
| gfx_turns | 4N | 1 | Directional grouping |
| clickable | 5N | 1 | Not interpreted |
| use_full_iscript | 6N | 1 | Not interpreted |
| draw_if_cloaked | 7N | 1 | Not interpreted |
| draw_function | 8N | 1 | Not implemented |
| remapping | 9N | 1 | SCVGlow's fire lookup implemented; other modes remain unimplemented |
| iscript | 10N | 4 | Animation script ID |
| shield_overlay | 14N | 4 | Not implemented |
| attack_overlay | 18N | 4 | Not implemented |
| damage_overlay | 22N | 4 | Not implemented |
| special_overlay | 26N | 4 | One-based images.tbl LOL path |
| landing_dust_overlay | 30N | 4 | Not implemented |
| lift_off_dust_overlay | 34N | 4 | Not implemented |

The complete runtime image chain for native unit slot i is:

```text
units.dat[i]                                  -> flingy ID f
u16(flingy.dat + 2*f)                          -> sprite ID s
u16(sprites.dat + 2*s)                         -> image ID m
u32(images.dat + 4*m)                         -> TBL reference k
images.tbl[k]                                 -> relative filename
"unit/" + filename                            -> GRP
images.dat[4*N + m]                            -> turns flag
u32(images.dat + 10*N + 4*m)                  -> IScript ID
```

A spot-check during discovery found Marine 0 -> flingy 78 -> sprite 235 ->
image 239, and Goliath 3 -> 75 -> 232 -> 234. These are diagnostic examples,
not special cases in the loader. Different units sharing an image ID alias one
owned sprite sheet; each keeps its own type/state references. Native unit i
maps to engine type `i+1` because engine type/state zero is reserved.

### portdata.dat and portraits

Confirmed size 1,080 bytes, N=90. Reference-defined parallel arrays are idle
video references (u32 at 0), talking references (u32 at 4N), idle variation
(u8 at 8N), talking variation (u8 at 9N), and two unknown byte arrays at 10N
and 11N. Idle references index portdata.tbl one-based.

The current path is `portrait/<TBL string>0.smk`. For example the string
`tmarine\TMaFid0` becomes `portrait/tmarine/tmafid00.smk`. The extra zero
selects the first numbered variant; do not remove the string's existing zero.
Out-of-range portrait IDs are rejected. Only the selected unit's idle movie
is resident; it is freed when the portrait ID changes. Talking/variant
selection and the reference-defined variation probabilities are not simulated.

Other DAT files are retained but were not interpreted: mapdata (128 bytes),
orders (3,872), sfxdata (8,712), techdata (432), upgrades (920), weapons (4,200).
These sizes are local observations, not accepted-format specifications.

## 4. GRP indexed images

Confirmed structure:

| Header offset | Type | Meaning |
| --- | --- | --- |
| 0 | u16 | Physical frame count |
| 2 | u16 | Nominal canvas width |
| 4 | u16 | Nominal canvas height |
| 6 | count × 8 bytes | Frame descriptors |

Each descriptor is `(x_offset:u8, y_offset:u8, width:u8, height:u8,
image_offset:u32)`. Offsets place the cropped rectangle in the nominal
canvas. A crop's engine ground point is
`(canvas_width/2 - x_offset, canvas_height/2 - y_offset)`.
Do not center the cropped pixels independently or add compensating offsets.

For compressed frames, `image_offset` begins a `height × u16` row-offset
array. Each row offset is **relative to image_offset**. Row packets are:

| Control byte | Operation |
| --- | --- |
| bit 7 set | Skip `control & 0x7f` transparent pixels |
| bit 7 clear, bit 6 set | Repeat following palette index `control & 0x3f` times |
| both high bits clear | Copy `control` literal palette indices |

Rows stop after the declared crop width. The implementation rejects zero
lengths, overshoots, truncated literals/repeats, invalid crop extents and
out-of-file references. Empty frames retain a logical cell with zero visible
bounds. The engine represents transparency with index zero; native skip runs
carry the transparency information. This is not proof that palette index zero
is universally transparent in every StarCraft format/rendering mode.

Some GRPs are raw indexed rectangles with no row-offset/RLE layer. Following
Stargus, the loader compares the first frame-data offset plus the sum of
`width*height` for unique data offsets against total file length. Equality
selects raw decoding. This is a layout discriminator, not a format tag;
retain bounds checks and do not assume it identifies arbitrary malformed data.

If images.dat enables turns, consecutive groups of 17 physical frames cover
north through south clockwise. For shared renderer direction d=0..31:

```text
native_direction = (32-d) % 32
slot = native_direction <= 16 ? native_direction : 32-native_direction
physical_frame = logical_frame*17 + slot
mirror_x = native_direction > 16
```

North uses slot 0, south 16, east/west share slot 8 with one mirrored. A partial
last set retains only authored frames; missing directions are not fabricated.
Nondirectional GRPs use one physical frame per logical frame. Keeping all
physical frames is independent of how many are used by the current animation
compiler.

## 5. LO overlay-location files

The parsed LOL structure has u32 frame count at 0, u32 locations-per-frame at
4, and a u32 absolute data offset per frame from byte 8. Each frame's data
contains that many `(x:s8, y:s8)` pairs. Signed interpretation is essential.
Other `.lo?` files are retained; their semantic roles were not all investigated.

Turrets follow units.subunit1 and the subunit flag `0x10`, and resolve the
body's images.special_overlay through images.tbl. Each body picture's mount is
its pivot plus the first LOL location for that picture; the engine stands the
subunit's own sheet there by its pivot and turns it by the unit's aim at the
subunit's flingy.dat turn rate (`games/starcraft/g_game.c`). Mounts are kept
unmirrored and a mirrored body mirrors them. The turret shows its idle frame;
its own attack animations and generic IScript overlays are not used yet. A
sieged tank's body has one direction, so its turret aims on its own.

## 6. IScript animation BIN

Reference-defined header selection, also used by the implementation: if the
u32 at byte 2 is zero, byte 0's u16 points to the entry table; otherwise the
entry table starts at zero. Entries are `(iscript_id:u16, offset:u16)` until
`FFFF 0000`. A script header starts with `SCPE`, one type byte, three padding
bytes, and an array of u16 absolute animation entry offsets. Zero means no
entry. Reference-defined type/entry counts:

| Header types | Animation entries |
| --- | --- |
| 0, 1 | 2 |
| 2 | 4 |
| 12, 13 | 14 |
| 14, 15 | 15 |
| 20, 21 | 21 |
| 23 | 23 |
| 24 | 25 |
| 26, 27, 28, 29 | 27 |

Do not extrapolate meanings for unlisted types. Our compact reader currently
uses broader numeric ranges than the reference's explicit list; malformed or
unfamiliar types need a stricter audit before broader compatibility is claimed.

The catalog tries animation 23 (StarEditInit), falls back to 0 (Init), and
separately compiles animation 11 (Walking). StarEditInit was historically
called InitTurret in some references; it is not a command to create turrets.

| Opcode | Reference meaning | Current compiler behavior |
| --- | --- | --- |
| 0x00 | playfram, u16 frame | Sets frame; divides by 17 for directional sheets |
| 0x01 | playframtile, u16 frame | Treated like playfram; tileset-specific semantics not modeled |
| 0x05 | wait, u8 ticks | Emits a shared timed state |
| 0x06 | waitrand, two u8 bounds | Uses the first bound, not a random value |
| 0x07 | goto, u16 offset | Follows the jump |
| 0x16 | end | Stops this visual path |
| 0x30 | ignorerest | Stops this visual path |
| 0x35 | call, u16 offset | Pushes return address and follows target |
| 0x36 | return | Pops return address |
| Other opcodes | Sound, movement, effects, conditions, etc. | Skipped using operand-length table; not simulated |

Conditional branches are not evaluated. Revisited wait instructions close the
compiled loop. Bounds are 2,048 instructions per path, 128 recorded waits,
16 call frames and 8,192 shared state slots. A missing path keeps its default
first-frame state. Tick conversion currently assumes native 24 Hz and computes
`(max(wait,1)*30 + 12)/24`; that conversion is an implementation timing model,
not an independently measured retail timing trace. The log's “1,322 visual
states” is the next-free state index, including reserved slot zero in its span.

**Correction to the earlier audit finding:** the current `oplen` entries for
0x3f (`liftoffcondjmp`, two-byte target), 0x41 (`orderdone`, one-byte signal)
and 0x42 (`grdsprol`, four-byte sprite/offset operands) match both pinned
Stargus `doc/iscript.txt` and PyMS `FileFormats/IScriptBIN.py` (opcode entries
63–66 and 526–529 respectively). The prior finding that these entries were
zero was incorrect; `games/starcraft/w_assets.c` already carries the correct
lengths. A complete opcode audit and control-flow semantics are still
outstanding; these three corrections alone do not prove general VM fidelity.

## 7. Terrain composition

Confirmed Badlands inputs: CV5 86,580 bytes (1,665 groups), VX4 155,008 bytes
(4,844 megatiles), VR4 1,679,808 bytes (26,247 minitiles), VF4 155,008 bytes,
and WPE 1,024 bytes. VF4 is retained but not read by the catalog loader.

- WPE: 256 entries of red, green, blue, unused byte. The fourth byte is not
  interpreted as alpha.
- CV5: 52-byte group records. The flag word is at byte 2; sixteen u16
  megatile IDs begin at byte 20. Open-rts retains these flags for terrain
  cover and placement: OpenBW maps low-byte 0x40 to creep and 0x80 to
  unbuildable. Terrain placement also rejects partially walkable VF4
  megatiles. This is pinned-reference behavior, not retail trace evidence;
  see [CV5 findings](SC_EXE_FINDINGS.md#cv5-terrain-placement-flags-2026-11-13)
  for the implemented subset and limitations.
- VX4: each megatile is 16 u16 references, arranged 4×4. `reference >> 1`
  is a VR4 minitile ID; bit zero reflects that minitile horizontally.
- VR4: each minitile is 64 palette indices, 8×8 row-major pixels.

For minitile slot m, local pixel (x,y) writes to megatile pixel
`((m%4)*8+x, (m/4)*8+y)`; the source x is `7-x` when reflected. Resulting
megatiles are 32×32. The shared lookup index is `group*16+variant`, not a
VX4 ID directly. The catalog uses lookup indices 32..47 (group 2).

### CHK map-loader addendum

The subsequent loader reads `DIM `, `ERA `, runtime `MTXM`, `OWNR`, `UNIT`
and `THG2` from an extracted CHK. Single Player now opens Terran 01 instead
of the catalog. `MTXM` values address the CV5 lookup described above. ERA
selects the native tileset resources and palette; all five original-disc
tilesets have native-pixel regression coverage. VF4 bit zero supplies coarse
ground blocking: wholly unwalkable megatiles block the current 32px path grid.
UNIT placements retain native pixel coordinates and owner IDs; type 214
sets a player's camera start. THG2 flag 0x1000 distinguishes sprite doodads
from unit placements. Sprite doodads currently use the first GRP frame.

See [CHK findings](SC_EXE_FINDINGS.md#native-chk-terrain-and-placements-2026-10-08)
for exact offsets, fingerprints, tests and limits. Earlier catalog-only
statements elsewhere in this baseline audit describe `a23c42d`. Elevation,
creep, exact minitile pathing, triggers and animated/disabled doodad semantics
remain outside the implemented map support.

## 8. PCX, font, and color formats

### PCX

The shared C reader handles the encountered 128-byte PCX header, 8-bit single
plane, RLE encoding. Width/height are inclusive max-minus-min plus one.
Header byte 65 must specify one plane; u16 at 66 is padded bytes per scanline.
Packets with high bits `11` repeat their following byte `control & 0x3f`
times; other bytes are literal pixels. Consume row padding but do not draw it.
The last 769 bytes are marker `0x0c` and 256 RGB triples. Unsupported encodings
are rejected; this is not a general-purpose PCX implementation.

A PCX can be a picture or a palette lookup image. For lookup images, use the
pixel indices to select colors from the embedded palette; copying the palette
alone does not apply the lookup.

### FONT/FNT

Header: `FONT` at bytes 0..3, low/high inclusive character codes at 4/5,
maximum glyph width/height at 6/7; `(high-low+1)` u32 glyph offsets follow.
Offset zero is an empty glyph. Glyph data begins width, height, x offset,
y offset (one byte each), followed by encoded ink positions.

For each byte: advance by `byte >> 3`, then write `byte & 7` at the current
position and advance one. Interpret this position in the cropped glyph's
row-major rectangle and add its x/y origin. Ink zero is transparent. The
engine reserves index zero and stores nonzero inks as `ink+1`, then builds
palette maps for the authored ramps. The current advance width is
`x_offset + width + 1`; this is the adapter's spacing rule, not a traced EXE
kerning routine. `font8` is used for the selected-unit status panel;
`font10`, `font14`, `font16` and `font16x` serve the other UI.

### Palette roles

| Asset | Confirmed local dimensions | Mapping |
| --- | --- | --- |
| `game/tunit.pcx` | 128×1 | Eight-color player ramps; plugin uses first eight players |
| `game/twire.pcx` | 24×1 | Wireframe health/shield color lookup |
| `unit/cmdbtns/ticon.pcx` | 96×1 | Six 16-color command-icon ramps; initial UI uses first |
| `tileset/badlands/ofire.pcx` | 256×63 | SCVGlow source index 1..63 selects row 0..62, current background index selects column |
| `glue/palmm/tfont.pcx` | Loaded at runtime | Main-menu text ramps |
| `game/tfontgam.pcx` | Loaded at runtime | In-game text ramps |

Player p remaps GRP indices `8+k` to `tunit[p*8+k]`, k=0..7. The remapped
indices are rendered using the world palette. The UI uses tunit's embedded
palette for console/widget art, ticon's first 16 **pixel-selected colors** for
command icons, and twire's full-health mappings for wireframes. See the
findings journal for the exact wireframe index table and its primary source.
The moving SCV's `thingy/tscGlow.grp` uses `images.dat` draw function 9 and
remapping 1. Its source indices (1..46 in this disc) select a row of the
active tileset's `ofire.pcx`; each destination pixel selects the column.
Index 0 is transparent. Damaged-section colors and other generic
`images.dat` drawing and remapping modes remain unimplemented.

## 9. Dialog BIN and SMK descriptors

Classic control records are 86 bytes, rooted at file offset zero. This table
accounts for the full record; fields marked unknown retain PyMS's uncertainty.

| Offset | Type | Meaning |
| --- | --- | --- |
| 0 | u32 | Next sibling file offset |
| 4, 6 | u16, u16 | x1, y1 |
| 8, 10 | u16, u16 | x2, y2; adapter uses width/height instead |
| 12, 14 | u16, u16 | Width, height |
| 16 | u32 | Unknown1 |
| 20 | u32 | String/path file offset, zero for none |
| 24 | u32 | Flags |
| 28 | u32 | Unknown2 |
| 32 | u16 | Control identifier |
| 34 | u32 | Type |
| 38, 42, 46, 50 | four u32 | Unknown3..6 |
| 54, 56, 58, 60 | four u16 | Responsive x1,y1,x2,y2 |
| 62 | u32 | Unknown7 |
| 66 | u32 | Root child pointer or control SMK descriptor pointer |
| 70, 72 | u16, u16 | Text x/y offsets |
| 74, 76 | u16, u16 | Responsive width/height |
| 78, 82 | u32, u32 | Unknown8/9 |

Child coordinates are relative to the root dialog origin. Do not add the
root origin to a file pointer. Sibling offset zero terminates the list.
The adapter bounds traversal to 96 controls and four SMK descriptors per
control, rejects invalid spans/types/zero extents, and limits copied strings
to 127 bytes. These are engine limits, not proven retail maxima. `gluchat.bin`
has 79 controls, so a cap of 64 rejected that dialog. Remastered's 88-byte
records are reference-defined but unsupported here.

Reference-defined types: 0 dialog; 1 default button; 2 button; 3 option button;
4 checkbox; 5 image; 6 slider; 7 unknown; 8 textbox; 9/10/11 left/center/right
labels; 12 listbox; 13 combobox; 14 highlighted/animated button. The glue
adapter now maps these known types to shared menu widgets, with theme-specific
native chrome. Slider ranges and screen callbacks still require runtime
configuration; type 7 remains unknown. See the dated
[complete glue audit](SC_EXE_FINDINGS.md#complete-glue-asset-and-shortcut-audit-2026-10-09)
for the frame map, corrected shortcuts, supported screens and remaining gaps.

Relevant reference-defined flags:

| Mask | Meaning |
| --- | --- |
| 0x2, 0x8, 0x10 | Disabled, visible, responsive |
| 0x40 | Cancel button |
| 0x100, 0x200 | Virtual hotkey / character hotkey prefix |
| 0x400, 0x800, 0x4000, 0x10000 | Fonts 10, 16, 16x, 14 |
| 0x2000, 0x40000 | Transparency / translucency |
| 0x80000, 0x100000 | Default button / on top |
| 0x200000, 0x400000, 0x800000 | Center / right / second center alignment flag |
| 0x1000000, 0x2000000, 0x4000000 | Top / middle / bottom alignment |
| 0x80, 0x40000000 | Suppress hover / click sound |

Not all flags are acted upon. In particular exact responsive bounds,
translucency, virtual-key translation and retail text-color behavior remain
incomplete. The loader records byte-4 to byte-1 highlight spans; the adapter
retains metadata but does not implement the full original color interpreter.

A linked SMK descriptor occupies 30 bytes: next descriptor u32 at 0, flags
u16 at 4, unknown u32 at 6, filename offset u32 at 10, unknown u32 at 14,
x/y u16 at 18/20, and unknown u32 values at 22/26. Known flags include fade-in
1, dark 2, loop 4 and hover-only 8. Only loop/hover behavior is applied.
Descriptors are movie overlays at offsets within the control. Normal overlays
must remain visible underneath hover overlays.

### Native screens actually mapped

| File | Native root/role | Adapter action |
| --- | --- | --- |
| `glumain.bin` | 640×480, ten child controls | Single Player opens the registry, episode and briefing dialogs. Multiplayer opens the connection, game list, create, name and chat dialogs |
| `glulogin.bin`, `glunewch.bin` | Registry and new-character dialogs | Name entry, then the episode select |
| `glucmpgn.bin`, `glurdyt.bin` | Episode select and briefing | Start reads the mission briefing and loads the map |
| `gluconn.bin` | 640×480 connection dialog | One LAN row, titled with the retail "IPX network" label |
| `glujoin.bin` | 640×480 game list | Lists advertised games and local maps; select a map before Create Game, which preserves that selection in setup |
| `glucreat.bin` | 640×480 create dialog | Map list, Melee only; subtype, slider and slot picture stay hidden |
| `glupedit.bin` | 360×200, centred | Game name, then host |
| `gluchat.bin` | 640×480, 79 controls | Seats, race, ready and chat on the retail chat dialog |
| `gamemenu.bin` | (184,32), 264×288 | Pause menu with original button geometry |
| `minimap.bin` | (0,315), 138×165 | Minimap at (6,348), 128×128 |
| `statdata.bin` | (138,388), 270×92 | Selected wireframe, name, HP, energy/shields, rank, kills and equipment slots; production uses the same status area |
| `tcmdbtns.grp`, `zcmdbtns.grp`, `pcmdbtns.grp` | five 36×36 queue slots | Native blue borders and slot numerals; displayed beside the wireframe |
| `weapons.dat` icon column | 16-bit frame ID at `40 × weapon count` | The selected unit's equipment weapon picture uses its own weapon icon |
| `tpbrempt.pcx`, `tpbrfull.pcx` | 108×9 each | Native production progress track and fill |
| `statbtnt.bin` | (496,354), 144×126 | Nine native slots; Move 228 and Stop 229 icons |
| `statport.bin` | (408,408), 88×72 | Portrait at (413,410), 60×56 |
| `stat_f10.bin` | (408,388), 88×20 | Menu button at (416,388), 64×20 |
| `statres.bin` | (220,0), 420×20 | Six native resource fields; mineral, gas and supply icons/counters now use the classic top strip |
| `statlb.bin` | Leaderboard layout | Inspected/retained |

Runtime content such as selection labels is absent/hidden in many records
until executable logic fills it. Do not conclude that a hidden label is unused.
The menu button's native virtual-key prefix is explicitly overridden to SDL F10.

Native menu art includes `glue/palmm/backgnd.pcx`, `glue/mainmenu/etail.pcx`,
and the single/multi/editor/exit SMK pairs. Panel frames use `dlgs/tile.grp`
indices 0..8 in 3×3 order. `dlgs/terran.grp` has authored button pieces:
normal center-style left/middle/right 115..117, pressed 118..120, disabled
112..114. References that deduplicate GRP frames can report different indices;
our raw native frame numbering is preserved.

## 10. SMK decoding and playback scope

`games/starcraft/w_smk.c` delegates the compressed bitstream to the pinned
libsmacker C library in `third_party/libsmacker`. It obtains dimensions, frame count and microseconds per
frame, enables video, and copies both indexed pixels and a 256-color palette
for each frame. This is not an independent reverse engineering of Smacker's
compression or audio formats.

Limits: at most 1,024 frames and 640×480 pixels per frame; decoded frames are
resident in memory. Frame milliseconds are `max(1, floor(microseconds/1000))`.
Playback uses SDL ticks; hover does not restart a movie clock. Menu index zero
is transparent in the adapter; portraits are drawn opaque. Audio is not
enabled. Fade/darken behavior and retail startup/hover timing are unverified.

## 11. Coordinates, verification, and next investigations

All native world/UI coordinates stay top-left, X right, Y down. The plugin
builds with `RTS_WORLD_Y_UP=0`, matching Warcraft II. Native pixels convert
to the shared 32-pixel grid at the engine boundary; no asset, world, mouse or
pathfinding Y coordinate is independently flipped. Renderer-facing direction
lookup and horizontal GRP mirroring are separate from world coordinates.
No framebuffer-flip change was needed.

The catalog's 128×128 map, regular spacing, fully revealed terrain, common
Terran console and restricted command panel are authored
sandbox choices. They must not be cited as retail mechanics. In particular
the rectangular viewport currently reserves 128/480 of the window height;
this is not a recovered retail occlusion mask for the console's irregular edge.

Reproduction and regression commands, from the repository root:

```sh
make build/sc_catalog
build/sc_catalog data/STARCRAFT/native > /tmp/sc-units.inc
cmp /tmp/sc-units.inc games/starcraft/units.inc
make test-starcraft
env SDL_VIDEODRIVER=dummy build/bin/starcraft --check
env SDL_VIDEODRIVER=dummy build/bin/starcraft --screenshot /tmp/sc-menu.bmp
env SDL_VIDEODRIVER=dummy build/bin/starcraft --map catalog --screenshot /tmp/sc-map.bmp
rg --files --hidden --no-ignore data/STARCRAFT/install | wc -l
rg --files --hidden --no-ignore data/STARCRAFT/native | wc -l
```

`--check` alone reports the fallback sheet (zero frames) and does not establish
complete sprite-cache coverage. The focused native test explicitly checks all
228 cache entries, 148 unique GRPs, 7,667 physical frames, native dialog
geometry, representative facing/mirroring, selected portrait and actual
movement. Passing it does not establish correctness of every animation path,
all race HUDs, or every original game rule.

Further evidence needed: complete IScript operand/branch audit, original
movement/timing, images.dat drawing/remapping modes, shadows and overlay
lifecycle, every UI state/control callback, full text/hotkey handling, health
wireframe randomization, retail map/pathing semantics, sound playback, and
Brood War/Remastered compatibility. Follow [REVERSE_ENGINEERING.md](../REVERSE_ENGINEERING.md)
when executable investigation begins; no StarCraft function addresses were
established in this work.

### Gameplay integration follow-up (2026-10-08)

The initial inspection-only scope is superseded for basic orders, economic
queues and menu navigation. See [the shared gameplay findings](SC_EXE_FINDINGS.md#shared-gameplay-and-single-player-flow-2026-10-08)
for the new weapons/build-time columns, initialization resources, MBRF text,
responsive input bounds, sprite cache lifecycle and shared minimap fog. That
section also distinguishes the implemented engine behavior from still-unverified
retail simulation and campaign rules.
