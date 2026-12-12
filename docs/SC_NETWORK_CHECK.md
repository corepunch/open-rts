# StarCraft network consistency

The original campaign data and Brood War maps both reproduced a setup mismatch.
The host and client saw the same CHK but sampled different `thinkers` hashes.
On Road War the hashes were `68db5529` and `6cf3f729`. Globals, resources,
upgrades and game-specific hashes agreed. The local player sees its own
worker as `ALLEGIANCE_PLAYER`; the other machine sees that same worker as
`ALLEGIANCE_ENEMY`. Both have the same object ID, owner and team.

The StarCraft network checksum now uses a shared point of view for these two
values. It still includes the owner, team and neutral status. The simulation,
selection colours, command ownership and single-player hashing are unchanged.

## Reproduction

Run two native processes on loopback with the same unpacked content. Use a
separate writable `OPEN_RTS_USER_DIR` per process and `SDL_VIDEODRIVER=dummy`.

```sh
build/bin/starcraft --host --map "maps/(2)road war.scm/staredit/scenario.chk" --port 35029 --net-check 120
build/bin/starcraft --join 127.0.0.1:35029 --net-check 120
```

Both processes reached tic 120 and exited successfully on each map.

| Map in the combined installation | Host | Client |
|---|---|---|
| `maps/(2)road war.scm/staredit/scenario.chk` | `2088497f` | `2088497f` |
| `maps/broodwar/(2)astral balance.scm/staredit/scenario.chk` | `b5b2063c` | `b5b2063c` |

A separate two-process input check centred the 640×480 camera on each
worker and used `R_PickUnit`, `M_MenuResponder` and `G_Responder` for left
selection and a right-click order. Player 2 generated one command for its
own worker (ID 60 on Road War, 68 on Astral Balance). After temporarily
revealing the opposing worker for inspection, no command was generated
for it (ID 55 or 63). Player 1 produced the reciprocal result.

For comparison, running `--net-check 30` without host or join on the original
first missions yielded identical checksums before and after the change:
Terran `38361f1b`, Zerg `68eb0128`, Protoss `1661761d`.
