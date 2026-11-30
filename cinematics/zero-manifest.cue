# Zero Manifest. StarCraft, Tarsonis Orbital. Coordinates are native map cells.
# Cues use the continuous 30 Hz simulation clock. Omit ranges cut the
# recording while gameplay, including the gunfire and transport, keeps running.
# Late arrivals are staged in omitted intervals and revealed on a new shot.
duration 600

# Perimeter watch and breach.
0 omit 14
0 spawn Voss 2 41.8 30.0 0
0 spawn Rook 1 41.3 31.9 0
0 spawn Kade 1 43.3 31.4 0
0 spawn Watch 126 40.5 27.8 0
0 spawn Tank 6 44.0 29.3 0
0 spawn Barracks 112 49.0 24.0 0
0 spawn Shelter 110 48.0 30.8 0
0 spawn Crossroads 126 55.8 36.7 0
0 spawn PadTurret 125 66.0 30.0 0
0 spawn PadGuard 125 62.8 30.4 0
0 spawn PadWorks 123 68.2 33.3 0
0 spawn Relay 110 71.0 32.7 0
0 cut 41.7 30.7 1
8 say Voss 5 CAPTAIN VOSS|Check the lower deck. Keep your shots for the breach.
14 move Rook 38.5 31.7
14 follow Rook
18 expect Rook moved
18 expect Rook idle
18 say Rook 5 SERGEANT ROOK|The outpost lights just went out.
20 omit 4
24 omit 2
25 spawn Scout 38 34.8 29.3 1
25 move Scout 37.5 30.6
26 cut 37.1 30.0 1
28 say Rook 3 SERGEANT ROOK|One runner. There will be more.
31 cut 37.4 31.4 1
31.5 omit 2
32 expect Scout dead
32 spawn Zed1 38 34.1 32.4 1
32 spawn Zed2 38 34.6 31.5 1
32 spawn Zed3 38 35.8 31.5 1
33 attack Zed1 Rook
33 attack Zed2 Rook
33 move Rook 43.9 33.1
33.5 cut 39.2 32.3 1
35 attack? Zed3 Kade
35 attack? Kade Zed3
35 cut 41.4 31.2 1
36.5 omit 2.5
37 spawn Hydra1 39 36.6 29.9 1
38 attack Hydra1 Watch
39 cut 42.0 29.0 1
40 deploy Tank
42 omit 3
45 cut 40.8 28.5 1
47 damage Watch 300
52 expect Watch dead
52 say Voss 2 CAPTAIN VOSS|We just lost the perimeter bunker.
54 say - 6 COMMAND // RADIO|Orbital fire authorized. Clear the station.
54 cut 42.7 30.4 1
58 omit 6
61 say Voss 4 CAPTAIN VOSS|Copy. Fall back to the service depot.
65 move? Rook 46.8 34.1
65 move? Kade 48.4 33.6
65 move Voss 46.3 32.9
66 pan 3 47.2 33.1 1
70 omit 4

# The shelter and the missing count.
72 cut 47.8 32.3 1
73 spawn Nera 8 48.0 33.2 0
74 cut 47.8 32.4 1
77 say Nera 5 ENGINEER NERA|I have sixty-three people below this deck.
81 omit 2
83 say Voss 5 CAPTAIN VOSS|The manifest said the shelter was empty.
83 cut 46.9 33.0 1
87 omit 2
89 say Nera 4 ENGINEER NERA|Who signed that manifest?
89 cut 48.0 33.0 1
93 omit 2
95 say Voss 3 CAPTAIN VOSS|I did.
95 cut 46.3 32.9 1
98 omit 13
103 say - 5 PILOT GRAY // RADIO|Flight Seven. I can take them from the freight pad.
110 spawn Lin 16 47.4 33.8 0
110 spawn Dell 16 48.0 34.3 0
110 spawn Sol 16 49.1 33.5 0
111 cut 48.5 34.0 1
113 say Nera 4 ENGINEER NERA|Rook, take the first group. I'll bring the rest.
118 cut 49.4 34.0 1
119 move? Rook 51.5 33.9
119 move? Kade 52.3 32.9
119 move Lin 51.3 35.2
120 move Dell 52.0 34.4
120 move Sol 52.8 35.4
121 move Nera 50.3 35.4
121 move Voss 52.9 32.1
122 pan 3 52.8 34.2 1
127 omit 28
129 expect Dell moved
129 expect Dell idle
130 say Lin 5 LIN|Does Command know we're down here?
137 say Nera 5 ENGINEER NERA|They will.

# The service bridge.
147 cut 55.2 33.6 1
149 spawn Goliath 4 56.6 32.3 0
153 say - 5 DECK CONTROL // RADIO|Movement on the service bridge.
155 cut 58.1 34.1 1
158.5 omit 3
159 spawn Bridge1 38 60.6 33.9 1
159 spawn Bridge2 38 61.9 34.4 1
161 attack Bridge1 Goliath
161 attack Bridge2 Goliath
161.5 cut 59.8 33.4 1
162 attack Goliath Bridge1
165 cut 59.7 34.2 1
165.5 omit 2
166 spawn Bridge3 39 62.8 35.5 1
167 attack Bridge3 Goliath
167.5 cut 61.8 34.4 1
168 attack? Goliath Bridge3
170 move? Rook 56.0 34.1
172 cut 56.6 34.5 1
173 omit 11
177 say - 5 DECK CONTROL // RADIO|Clear when you're ready.
184 cut 54.3 34.6 1
185 move Lin 57.0 34.3
185 move Dell 57.5 35.0
186 move Sol 56.3 34.3
187 move Nera 56.7 35.5
188 move Voss 56.0 32.6
192 omit 13
194 expect Lin idle
194 expect Voss alive
195 say Voss 4 CAPTAIN VOSS|Go. The deck has a clear lane.

# Freight pad approach and interception.
201 spawn Flight 12 68.0 25.8 0
201 spawn Escort 9 65.2 26.0 0
205 cut 66.9 27.6 1
208 move Flight 65.1 29.0
212 omit 9
214 say Flight 5 PILOT GRAY|Flight Seven on approach. Keep the pad clear.
221 cut 68.3 26.4 1
222.5 omit 2
223 expect Voss alive
223 spawn Wing1 44 70.0 24.2 1
223 spawn Wing2 44 70.8 25.7 1
224 attack Wing1 Flight
224 attack Wing2 PadTurret
224 attack Escort Wing2
224 attack PadGuard Wing1
224.2 move Flight 61.7 20.3
224.5 cut 67.0 25.0 1
225 follow Flight
226 attack? PadTurret Wing1
226.5 cut 66.1 26.7 1
227 move? Wing1 81.2 19.6
228 move Flight 60.2 23.3
231 omit 2
233 cut 67.3 31.5 1
235 damage PadWorks 2000
237 cut 61.4 25.5 1
238 say Flight 4 PILOT GRAY|The freight pad is burning.
241 omit 5
245 expect Flight alive
245 expect Flight damaged
246 say - 5 NERA // RADIO|Try the maintenance dock. We'll meet you up there.
251 omit 1
252 move Flight 76.4 29.2
252 follow Flight
256 remove? Wing1
256 remove? Wing2
256 omit 11

# Ultralisk and the tank screen.
261 cut 59.0 33.3 1
261 expect Voss alive
261 move Voss 53.1 30.8
262 spawn Heavy 40 65.9 34.0 1
262 spawn Reserve 6 57.3 32.9 0
262 spawn Cannon 31 58.7 29.8 0
262 spawn Sapper 33 58.4 35.1 0
267 cut 63.5 33.7 1
268 say - 5 TANK INTERCOM|Something just moved the blast door.
273 cut 64.5 34.0 1
274 move Heavy 62.6 33.8
277 expect Heavy moved
277 expect Heavy idle
278 omit 3
281 cut 61.0 32.6 1
283 deploy Reserve
285 attack Heavy Reserve
286 attack Reserve Heavy
286 attack Cannon Heavy
287 cut 60.5 33.1 1
288 attack Sapper Heavy
292 attack? Goliath Heavy
295 move? Heavy 68.8 38.0
295 omit 5
300 move Voss 60.4 31.5
300 cut 58.3 33.4 1
301 say - 4 TANK INTERCOM|I've drawn it away. Get the civilians past.
303 move Lin 62.5 32.3
303 move Dell 62.7 31.4
304 move Sol 61.6 31.7
304 move Nera 63.8 31.7
305 move? Rook 64.7 32.2
307 omit 3
310 cut 60.2 33.4 1
312 damage? Reserve 2000
315 expect Heavy dead
315 say Nera 5 ENGINEER NERA|Past the tank. Eyes on the far door.
318 omit 3
321 move Lin 68.3 33.2
321 cut 66.0 32.6 1
322 move Dell 67.6 32.6
322 move Sol 68.6 31.5
323 move Nera 69.4 32.5
324 move Voss 68.1 31.8
325 move? Rook 68.4 34.4
328 expect Nera alive
330 move Escort 60.5 23.5
330 pan 2 69.1 33.0 1
331 omit 5.5

# Report to Command and cross to the guard post.
336.5 cut 69.4 32.5 1
337 say Nera 5 ENGINEER NERA|The dock interlock is dead. Manual lever at the guard post.
341 omit 3
344 move Voss 70.5 31.1
344 cut 69.9 31.7 1
345 say - 5 COMMAND // RADIO|Confirm zero civilians aboard the station.
346 stock 0 0 100
346 construct Nera 126 63 27
346 cut 65.5 28.8 1
352 expect Voss near 70.5 31.1 1.8
352 cut 70.5 31.1 1
353 say Voss 5 CAPTAIN VOSS|There are sixty-three at the dock.
355 site Post 126 63 27
355 expect Post building
357 omit 4
361 move Voss 69.0 29.9
361 cut 64.8 28.2 1
362 say - 5 COMMAND // RADIO|Captain, you signed off on that manifest.
366 omit 3
369 cut 64.8 28.2 1
370 say Nera 4 ENGINEER NERA|Bunker is up. I'll meet you at the dock.
374 omit 4
378 cut 68.3 29.3 1
379 move Voss 66.9 27.4
380 follow Voss
382 expect Post built
385 expect Voss moved
385 omit 7
392 expect Voss idle
392 cut 66.9 27.1 1
393 say Voss 5 CAPTAIN VOSS|I've got the lever. Bring Flight Seven in.
398 omit 2

# Repair and board the Dropship.
400 cut 73.2 31.2 1
402 move Flight 74.3 31.3
405 move Lin 72.2 31.0
405 move Dell 72.9 31.6
406 move Sol 72.8 32.6
406 move Nera 71.8 32.8
410 say Flight 5 PILOT GRAY|Ramp's down. Send them in.
412 stock 0 0 100
412 stock 0 1 100
412 repair Nera Flight
415 cut 74.2 31.7 1
416 board Lin Flight
418 board Dell Flight
420 board Sol Flight
424 expect Lin loaded
424 expect Flight healthy
424 expect Dell loaded
424 expect Sol loaded
424 cut 73.6 32.0 1
425 say Nera 4 ENGINEER NERA|Thirty-nine.
429 omit 6
432 spawn Dock1 38 65.0 36.0 1
433 move Dock1 68.0 34.8
434 spawn Dock2 39 64.4 34.4 1
435 cut 66.0 35.3 1
436 attack? Rook Dock1
436 attack Dock2 Relay
439 cut 69.4 33.0 1
440 cut 69.4 32.4 1
441 say - 4 PILOT GRAY // RADIO|The stabilizer's failing. I can't hold much longer.
446 damage Relay 1000
448 omit 5
450 cut 73.8 31.9 1
453 cut 73.8 31.9 1
454 say Nera 5 ENGINEER NERA|Sixty-two. One more down at the door.
458 omit 2
460 cut 73.1 32.0 1
461 move Nera 73.4 31.0
465 omit 3
468 say Nera 5 ENGINEER NERA|Sixty-three. Everyone's aboard.
468 cut 74.0 31.6 1
475 board Nera Flight
479 expect Nera loaded

# Orbital fire and Flight Seven breaks away.
480 cut 66.7 27.7 1
481 say Voss 4 CAPTAIN VOSS|Take off. I'll keep the door open.
481 omit 3
485.5 omit 2.5
486 spawn Final1 39 65.5 23.3 1
486 spawn Final2 38 66.7 23.3 1
487 attack Final1 Post
488 attack Final2 Post
488 cut 66.0 25.7 1
490 cut 74.7 31.4 1
492 move Flight 79.2 29.9
493 say - 5 COMMAND // RADIO|Orbital battery has the station. Flight Seven, break away.
497.5 omit 1.5
498 spawn Battery 13 62.5 23.4 0
499 cut 64.9 24.8 1
500 attack? Battery Final1
501 attack? Battery Final2
503 cut 64.8 27.5 1
504 damage Post 2000
506 damage? Voss 999
507 expect Post dead
507 omit 4
510 damage Shelter 2000
511 cut 77.7 30.7 1
512 move Flight 88.4 33.4
513 follow Flight
514.5 omit 2
515 spawn Pursuer 44 76.8 31.4 1
516 attack Pursuer Flight
516 attack? Escort Pursuer
516.5 cut 79.2 31.2 1
517 follow Flight
518 attack Battery Pursuer
521 say Flight 4 PILOT GRAY|I can set us down on the far deck.
522 move? Pursuer 72.0 21.5
525 move Flight 89.9 34.2
528 omit 6
531 cut 89.9 34.3 1

# Unload and correct the manifest.
535 unload Flight 89.9 34.2
542 expect Nera visible
542 expect Lin visible
542 cut 90.1 34.4 1
545 say Nera 5 ENGINEER NERA|Roll call. Lin? Dell? Sol?
546 move Lin 92.3 33.6
547 move Dell 91.0 32.2
548 move Sol 91.3 34.2
550 omit 1
551 say Lin 4 LIN|We're here.
551 expect Lin near 92.3 33.6 1.5
551 follow Lin
555 omit 3
558 say - 5 COMMAND // RADIO|Flight Seven. Confirm your evacuee count.
558 cut 90.2 34.2 1
563 omit 3
566 say Nera 5 ENGINEER NERA|Sixty-three civilians.
567 move Nera 91.0 33.8
571 omit 3
574 say - 5 COMMAND // RADIO|The manifest says zero.
579 omit 4
583 say Nera 5 ENGINEER NERA|Open the manifest.
583 cut 91.1 33.8 1
588 omit 6
594 pan 4 93.0 32.5 1
598 omit 2
