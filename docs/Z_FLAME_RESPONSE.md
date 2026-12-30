# Z flame flight response

This reference records the in-flight response modeled for issue #100. The
native evidence comes from the controlled LEVEL20 calls in
[`Z_EXE_FINDINGS.md`](Z_EXE_FINDINGS.md#shared-flight-slots-and-flame-response-in-level20)
and the alias analysis in [`Z_FIRE_LIMITS.md`](Z_FIRE_LIMITS.md#flame-response-0x67-alias).

## Native order and candidate selection

The 50 flight records update in ascending slot order. A flame step advances
its current pixel, checks the terrain height, and only then scans units. The
candidate bins are centered on the stored aim. The response distance is
measured from the post-step current pixel to each candidate's native top-left.
Candidates are visited in bin-list order, with no ranking. The scan covers
nine 128-pixel bins and each list holds at most 32 entries.

The native filter skips the launcher's low-two-bit team, fixed-gun class 2,
the response latch at unit `+0x62` bit `0x40`, team/class bit `0x40`, and action
values 2, 7, and `0x12`. In the engine, a live unit with a move order represents
action 2. `Z_FormationLeader` identifies followers. Boarded crew is stored
outside the unit bins. A successful response sets the latch and adds two
speed levels through `+0x89`. Arrival, replacement, cancellation, death or
a team change releases that state. Installing a deferred plan for the
same move keeps it active.

The pinned open-source reference is `reference/zod` at
`5ccb43ab76ee08c9f624906fb465dc3ba76a7a35`. `DodgeMissile` inserts or updates a
front `DODGE_WP` and refuses to replace other active orders. `ProcessDodgeWP`
starts movement and removes the waypoint after reaching its target. This
supports using the existing move order and clearing the represented response
state on arrival. The eligibility and destination arithmetic come from
the recorded native code.

The ordinary radius is `min(127, accuracy + (accuracy >> 2)) >> 2` pixels.
At accuracy 64 this admits 20 pixels and excludes 21. An alias with its
high bit set would use `accuracy >> 2`. For zero-based slots 0 through 47
an initialized arc leaves that bit clear. Slot 48 aliases the next
table's record 1 countdown (0–2). Slot 49 aliases record 5 byte 9.
The installed image and archived snapshot contain zero there. Table
reset, creation and advance leave that byte untouched. Retail save
transfers include the byte, so this conclusion applies to ordinary reuse
from startup. [The alias trace](Z_FIRE_LIMITS.md#flame-response-0x67-alias)
lists the reads, writes and arithmetic bounds.

## Controlled LEVEL20 evidence

The distance probe used a unit at `(0x0130,0x0650)`, aim `(0x0138,0x0660)`,
projectile current position `(0x011f,0x0650)`, and seed `0x1234`. A 17-pixel
candidate was accepted and the seed became `0x5b52`. Its destination was
`(0x0150,0x0688)`. At 20 pixels the candidate was accepted. At 21 it was
skipped and the seed stayed `0x1234`. The same 20-pixel case with seed `0x0001`
accepted at `(0x010a,0x0688)` and ended at seed `0x0004`.

The native call at `0x59894` was reached only after the flame step's terrain
check passed. A terrain-blocked step exits before unit scanning. For a live
candidate, the response latch is set before movement initialization and the
native movement speed field is set to 2.

## Headless engine fixture

[`test_flame_response.c`](../tests/z/test_flame_response.c) uses the normal
LEVEL20 model, `Z_LaunchFlame`, `Z_RunProjectiles`, `P_MoveUnitTo`, and the game
save API. It fills one-based slots 1–49 with flights aimed at a different
bin, then checks the fiftieth flight (zero-based slot 49). The controlled
cases suppress the preceding water-event draw to match the recorded seed
at the response call. The first native destination (336,1672) converts
to a Jeep center. LEVEL20 navigation stores
the measured fixed goal `(1409024,6914048)`. The fixture pins that post-path
value and the seed `0x30c1` after the two accepted candidates. Separate cases
put an ally, a moving unit, a fixed gun, or a latched unit within an otherwise
accepted radius. Another checks formation following.

The fixture also checks the actual `+2` vehicle speed level from a controlled
body speed and pattern level, save replay while the units are mid-dodge,
arrival and replacement-order clears, the inclusive 20/21 boundary, and a
terrain intercept before scanning. A one-pixel terminal flight responds before
impact. From seed `0x1234`, two response draws and three fire draws end at
`0x5d84`. Saving immediately before that response and replaying the native
step reproduces the latch, ground fire and seed.

[The full LEVEL20 scene](../tests/z/test_projectile_slots.c) keeps the
installed Psycho squad at (304,1616) and normal water events. AI orders
are disabled. A temporary Pyro launches from (286,1615) toward (312,1632)
at seed `0x1234` and leaves before the first tick. The Psycho responds on
that tick. It arrives 100 more game ticks later, clearing its latch and
speed bonus. Saving immediately after the response and reloading produces
identical checksums through arrival. This is measured in open-rts. The
archived original observations above did not time the whole route.

Run both checks from the repository root.

```sh
make -s -j2 build/bin/tests/z/test_flame_response build/bin/tests/z/test_projectile_slots
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/z/test_flame_response
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy build/bin/tests/z/test_projectile_slots
```
