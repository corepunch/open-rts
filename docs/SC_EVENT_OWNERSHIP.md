# StarCraft actor events

The shared actor ticker advances compiled states before the StarCraft hook.
A compiled state runs its action when entered, including entry from another
action. IScript runs frame zero in `sc_script_begin`. The 24 Hz frame count
for later cursor steps is the difference of the integer frame clocks at the
start and end of the engine tic. A tic that crosses no script frames can
still run shared state actions and continuous order checks.

| Sequence | Event owner and handoff |
| --- | --- |
| Direct attack | The compiled attack state enters `A_Attack` or `A_AttackCue`. The cue can play a leading sound, then the strike, then the melee sound and the wait draw. The opening state can own a separate opening sound. These cues read their compiled opcode operands without starting another cursor for the attack. The compiled action owns the strike and cooldown. |
| Delayed hit | The strike creates an appear-at-target or appear-at-source shot. The shot enters its Death script synchronously. A scheduled Flame Thrower shot waits for its copied 1, 3 or 4 frame release and samples the live attacker's current order and position then. A made shot continues independently of that attacker. `domissiledmg`/`dogrddamage` claims its pending hit before applying damage and entering `S_NULL`. An ended, absent or malformed script with a still-pending hit uses the same completion path. |
| Flight and bounce | The flight step spends the first native projectile frame on Init's wait. Subsequent steps own travel, trail emission and arrival or expiry. Impact chooses a bounce candidate before damage. Intermediate impacts run SpecialState1 and spawn the SporeHit image before handing the next leg to the same shot. The final impact starts the Death sound cursor and enters the compiled impact visual; the retired weapon cannot re-enter flight. The visual chain owns its expiry. |
| Door | The open/close order sets indefinite actor tics and starts Enable/Disable. Cursor `playfram` owns the pose, including frame zero. `sigorder 1` latches the order and yields. The next eligible door order step commits disabled state and map blocking. |
| Burrow | The order starts the compiled picture states and the matching Burrow/UnBurrow cursor. `sigorder 4` latches completion, which the order consumes later in the same actor update when signaled by that update. If no cursor remains, a settled picture can complete the order. The order owns the flags and return to the idle state. |
| Psionic Storm | The order pays energy once and starts the Cast cursor. The cursor's `castspell` releases that order on frame 4 for High Templar/Tassadar or frame 7 for Infested Kerrigan. The field owns the storm sound and damage pulses. The order is consumed at release; the following `sigorder` clears the cursor. An interrupted or invalid cast clears its pending release. |

A signal that replaces the cursor ends the current script-frame dispatch.
The next step sees the replacement cursor and its own wait. The original
script's suffix cannot overwrite it. A cast that consumes its order while
leaving the cursor in place still runs the rest of that frame.

The world larva pass owns rephasing before parent and larva actions at the
same native frame. New actors are visible to later dispatch in that pass.
The add-on pass owns materializing a queued building at a parent's pad before
the production path advances the site. The common production path consumes
the placed site, while generic building release skips unplaced add-ons.
Campaign triggers and map creep retain their world passes.

The [IScript checks](../tests/starcraft/test_iscript.c) cover both attack
cues, scripted release frames, sound, random draw order, cursor replacement
and malformed saves. The [flight checks](../tests/starcraft/test_projectiles.c),
[delayed hits](../tests/starcraft/test_delayed_damage.c) and
[flames](../tests/starcraft/test_flames.c) cover saved shots, attribution and
the flight and release checkpoints. The installed-asset IScript fixture
reports a missing `PDTRdy00.WAV` separately from event timing.

The actor probe in the installed-asset IScript fixture matched all 164
before/after records against `db40b28e`. It recorded the engine tic,
computed 24 Hz frame, actor ID, compiled state, cursor offset and wait,
latched order signal, RNG, latest sound row and target HP. The 30 Hz
engine fixture includes tics with no native frame and with one native
frame. The synthetic cursor test also verifies that a signal can yield
with an active replacement cursor before the old suffix runs.

The door replay fixture saves on the two sides of the left door's frame-18
signal, then matches the pending and completed consistency hashes. A
Zergling burrow replay starts from the saved cursor, matches the completion
tick, sound count and consistency hash, and checks that the unit is still
above ground on the preceding tic. A compiled attack cue applies its
following random wait only while it still owns the same active state frame.
