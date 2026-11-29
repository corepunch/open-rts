# Zero Manifest. StarCraft, Tarsonis Orbital. Coordinates are native map cells.
# The director starts each beat with a small cast. Orders run at the 30 Hz
# simulation rate. The gunfire, movement, boarding and deaths are unscripted.
duration 600

# 00:00  The perimeter. A quiet watch and then an actual skirmish.
0 spawn Voss 2 41.8 30.0 0
0 spawn Rook 1 41.3 31.9 0
0 spawn Kade 1 43.3 31.4 0
0 spawn Watch 126 40.5 27.8 0
0 spawn Tank 6 44.0 29.3 0
0 cut 42.7 30.2 1.65
2 title 5 ZERO MANIFEST
8 say Voss 5 CAPTAIN VOSS|Check the lower deck. Keep your shots for the breach.
14 move Rook 38.5 31.7
14 follow Rook
18 expect Rook moved
18 expect Rook idle
18 say Rook 5 SERGEANT ROOK|The outpost lights just went out.
24 cut 38.8 30.8 1.45
25 spawn Scout 38 34.8 29.3 1
25 move Scout 37.5 30.6
28 say Rook 3 SERGEANT ROOK|One runner. There will be more.
32 expect Scout dead
32 spawn Zed1 38 34.1 32.4 1
32 spawn Zed2 38 34.6 31.5 1
32 spawn Zed3 38 35.8 31.5 1
33 attack Zed1 Rook
33 attack Zed2 Rook
33 move Rook 43.9 33.1
35 attack? Zed3 Kade
35 attack? Kade Zed3
35 cut 42.0 31.4 1.35
37 spawn Hydra1 39 36.6 29.9 1
38 attack Hydra1 Watch
40 deploy Tank
45 cut 41.5 28.5 1.6
47 damage Watch 300
48 say Voss 4 CAPTAIN VOSS|We just lost the perimeter bunker.
53 expect Watch dead
54 say - 6 COMMAND // RADIO|Orbital fire in seven minutes, thirty seconds.
61 say Voss 4 CAPTAIN VOSS|Copy. Fall back to the service depot.
65 move? Rook 46.8 34.1
65 move? Kade 48.4 33.6
65 move Voss 46.3 32.9
66 pan 5 47.2 33.1 1.35

# 01:15  The manifest. A few figures represent the full evacuee column.
72 spawn Shelter 110 48.0 30.8 0
72 cut 47.8 32.3 1.75
75 spawn Nera 8 48.0 33.2 0
77 say Nera 5 ENGINEER NERA|I have sixty-three people below this deck.
83 say Voss 5 CAPTAIN VOSS|The manifest said the shelter was empty.
89 say Nera 4 ENGINEER NERA|Who signed that manifest?
95 say Voss 3 CAPTAIN VOSS|I did.
103 say - 5 PILOT GRAY // RADIO|Flight Seven. I can take them from the freight pad.
112 spawn Lin 16 47.4 33.8 0
112 spawn Dell 16 48.0 34.3 0
112 spawn Sol 16 49.1 33.5 0
113 say Nera 4 ENGINEER NERA|Rook, take the first group. I'll bring the rest.
119 move? Rook 51.5 33.9
119 move? Kade 52.3 32.9
119 move Lin 51.3 35.2
120 move Dell 52.0 34.4
120 move Sol 52.8 35.4
121 move Nera 50.3 35.4
121 move Voss 52.9 32.1
122 pan 6 52.8 34.2 1.55
129 expect Dell moved
129 expect Dell idle
130 say Lin 5 LIN|Does Command know we're down here?
137 say Nera 5 ENGINEER NERA|They will.

# 02:30  A hold on the way to the pad.
147 cut 55.2 33.6 1.4
148 spawn Crossroads 126 55.8 36.7 0
149 spawn Goliath 4 56.6 32.3 0
153 say - 5 DECK CONTROL // RADIO|Movement on the service bridge.
159 spawn Bridge1 38 60.6 33.9 1
159 spawn Bridge2 38 61.9 34.4 1
161 attack Bridge1 Goliath
161 attack Bridge2 Goliath
162 attack Goliath Bridge1
166 spawn Bridge3 39 62.8 35.5 1
167 attack Bridge3 Goliath
168 attack? Goliath Bridge3
170 move? Rook 56.0 34.1
172 cut 56.6 34.5 1.7
177 say - 5 DECK CONTROL // RADIO|Clear when you're ready.
185 move Lin 57.0 34.3
185 move Dell 57.5 35.0
186 move Sol 56.3 34.3
187 move Nera 56.7 35.5
188 move Voss 56.0 32.6
194 expect Lin idle
194 expect Voss alive
195 say Voss 4 CAPTAIN VOSS|Go. The deck has a clear lane.

# 03:20  Flight Seven. The pilot evades two genuine aerial attackers.
201 spawn Flight 12 68.0 25.8 0
201 spawn PadTurret 125 66.0 30.0 0
201 spawn PadGuard 125 62.8 30.4 0
201 spawn Escort 9 65.2 26.0 0
201 spawn PadWorks 123 68.2 33.3 0
205 cut 66.1 29.6 1.35
208 move Flight 65.1 29.0
214 say Flight 5 PILOT GRAY|Flight Seven on approach. Keep the pad clear.
223 expect Voss alive
223 spawn Wing1 44 70.0 24.2 1
223 spawn Wing2 44 70.8 25.7 1
224 attack Wing1 Flight
224 attack Wing2 PadTurret
224 attack Escort Wing2
224 attack PadGuard Wing1
224.2 move Flight 61.7 20.3
225 follow Flight
226 attack? PadTurret Wing1
227 move? Wing1 81.2 19.6
228 move Flight 60.2 23.3
233 cut 64.0 27.0 1.35
235 damage PadWorks 2000
238 say Flight 4 PILOT GRAY|The freight pad is burning.
245 expect Flight alive
245 expect Flight damaged
246 say - 5 NERA // RADIO|Try the maintenance dock. We'll meet you up there.
252 move Flight 76.4 29.2
256 remove? Wing1
256 remove? Wing2

# 04:20  The heavy breach. An Ultralisk fights a tank and its screen.
261 cut 59.0 33.3 1.45
261 expect Voss alive
261 move Voss 53.1 30.8
262 spawn Heavy 40 65.9 34.0 1
262 spawn Reserve 6 57.3 32.9 0
262 spawn Cannon 31 58.7 29.8 0
262 spawn Sapper 33 58.4 35.1 0
268 say - 5 TANK INTERCOM|Something just moved the blast door.
274 move Heavy 62.6 33.8
277 expect Heavy moved
277 expect Heavy idle
281 cut 61.7 33.6 1.45
283 deploy Reserve
285 attack Heavy Reserve
286 attack Reserve Heavy
286 attack Cannon Heavy
288 attack Sapper Heavy
292 attack? Goliath Heavy
295 move? Heavy 68.8 38.0
300 move Voss 60.4 31.5
301 say - 4 TANK INTERCOM|I've drawn it away. Get the civilians past.
303 move Lin 62.5 32.3
303 move Dell 62.7 31.4
304 move Sol 61.6 31.7
304 move Nera 63.8 31.7
305 move? Rook 64.7 32.2
310 cut 63.6 32.1 1.65
312 damage? Reserve 2000
315 expect Heavy dead
315 say Nera 5 ENGINEER NERA|Past the tank. Eyes on the far door.
321 move Lin 68.3 33.2
322 move Dell 67.6 32.6
322 move Sol 68.6 31.5
323 move Nera 69.4 32.5
324 move Voss 68.1 31.8
325 move? Rook 68.4 34.4
328 expect Nera alive
330 pan 6 69.1 33.0 1.6

# 05:40  Command's order and the crossing to the guard post.
336 spawn Relay 110 71.0 32.7 0
337 say Nera 5 ENGINEER NERA|The dock interlock is dead. Manual lever at the guard post.
345 say - 5 COMMAND // RADIO|Confirm zero civilians aboard the station.
353 say Voss 5 CAPTAIN VOSS|There are sixty-three at the dock.
362 say - 5 COMMAND // RADIO|Captain, you signed off on that manifest.
370 say Voss 5 CAPTAIN VOSS|Nera. Count them as they board.
378 cut 69.8 31.7 1.55
379 move Voss 66.9 27.4
380 follow Voss
385 expect Voss moved
390 spawn Post 126 66.9 26.4 0
392 expect Voss idle
393 say Voss 5 CAPTAIN VOSS|I've got the lever. Bring Flight Seven in.
400 cut 73.5 31.2 1.45

# 06:45  Real boarding. The three named civilians disappear into the cargo hold.
402 move Flight 74.3 31.3
405 move Lin 72.2 31.0
405 move Dell 72.9 31.6
406 move Sol 72.8 32.6
406 move Nera 71.8 32.8
410 say Flight 5 PILOT GRAY|Ramp's down. Send them in.
416 board Lin Flight
418 board Dell Flight
420 board Sol Flight
424 expect Lin loaded
424 expect Dell loaded
424 expect Sol loaded
425 say Nera 4 ENGINEER NERA|Thirty-nine.
432 spawn Dock1 38 65.0 36.0 1
433 move Dock1 68.0 34.8
434 spawn Dock2 39 64.4 34.4 1
436 attack? Rook Dock1
436 attack Dock2 Relay
440 cut 69.4 32.4 1.5
441 say - 4 PILOT GRAY // RADIO|The stabilizer's failing. I can't hold much longer.
446 damage Relay 1000
450 cut 73.8 31.9 1.6
454 say Nera 5 ENGINEER NERA|Sixty-two. One more down at the door.
461 move Nera 73.4 31.0
468 say Nera 5 ENGINEER NERA|Sixty-three. Everyone's aboard.
475 board Nera Flight
479 expect Nera loaded

# 08:00  Voss stays. Actual Battlecruiser weapons fire, real structure deaths.
480 cut 66.3 28.5 1.55
481 say Voss 4 CAPTAIN VOSS|Take off. I'll keep the door open.
486 spawn Final1 39 65.5 23.3 1
486 spawn Final2 38 66.7 23.3 1
487 attack Final1 Post
488 attack Final2 Post
490 cut 74.7 31.8 1.5
492 move Flight 79.2 29.9
493 say - 5 COMMAND // RADIO|Orbital battery has the station. Flight Seven, break away.
498 spawn Battery 13 62.5 23.4 0
499 cut 64.5 26.2 1.35
500 attack Battery Final1
501 attack? Battery Final2
504 damage Post 2000
506 damage? Voss 999
507 expect Post dead
510 damage Shelter 2000
511 cut 74.8 30.6 1.35
512 move Flight 88.4 33.4
513 follow Flight
515 spawn Pursuer 44 76.8 31.4 1
516 attack Pursuer Flight
516 attack? Escort Pursuer
518 attack Battery Pursuer
521 say Flight 4 PILOT GRAY|I can set us down on the far deck.
522 move? Pursuer 72.0 21.5
525 move Flight 89.9 34.2
531 cut 90.1 34.7 1.7

# 09:00  The correction. End on the actual unloaded passengers.
535 unload Flight 89.9 34.2
542 expect Nera visible
542 expect Lin visible
545 say Nera 5 ENGINEER NERA|Roll call. Lin? Dell? Sol?
551 say Lin 4 LIN|We're here.
558 say - 5 COMMAND // RADIO|Flight Seven. Confirm your evacuee count.
566 say Nera 5 ENGINEER NERA|Sixty-three civilians.
574 say - 5 COMMAND // RADIO|The manifest says zero.
583 say Nera 5 ENGINEER NERA|Open the manifest.
591 pan 8 93.0 32.5 1.4
594 title 6 ZERO MANIFEST
