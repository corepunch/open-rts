# Z ambient bursts

## Supported behavior

A qualifying hit removes an ambient inhabitant immediately and starts one saved
mobj burst using the existing building debris motion path. The burst uses the
combat random stream and the cached base pose sprite from the inhabitant. It
keeps the existing native projection order: project the current position, then
advance position and height. The projected point is the native sprite's
top-left; the centered mobj renderer stores it plus integer half-width and
half-height in `core.position`. Dimensions come from the current map's already
loaded `SPRITES.RSC` index, so this adds no per-frame asset load. Integer halves
also align odd dimensions with the renderer's top-left calculation. Landing
and hit anchors continue to use the unshifted projected point. Native bounds,
lifetime, horizontal damping and rise acceleration are shared with building
debris.

New bursts stay hidden until their first projected point passes the map bounds
check. This keeps a just-spawned actor from drawing at the origin. Sprite IDs
are checked against the shared `SPRITES.RSC` index table; rotation is preserved
as state, with no unverified frame transform inferred.

The native particle table has 2000 records and is shared with particle classes
that this runtime does not model. The implementation assigns one-based slots
among represented building debris and ambient bursts only. It does not claim
to reproduce total native particle occupancy or the allocation/RNG effects of
unrepresented fragments.

## Timing and landing

The projectile pass calls ambient updates, then burst updates, before bullets
and flights. A burst created during a hit in the pass can therefore be stepped
on that same native step when its represented slot is later in the temporary
slot order. Earlier slots wait until the next step. Landing invokes the
measured strength-10 chained area hit and unit-box damage path through the
ambient view. Child bursts follow the same ordering rule.

## Verified live comparison

A controlled LEVEL01 bullet fixture hit an inhabitant at `(768,768)` and
created a burst with origin `(608,676)`, velocity `(-6,2)`, rise `-6`, rotation
`15`, and lifetime `400`. The combat seed after initialization was `0xFA2F`.
The rendered top-left after step 1 was `(768,776)`; after step 5 the particle
fields were `(-30,10,-30)` and top-left `(756,767)`. At step 20 the fields were
`(-90,15,-90)` and top-left `(722,739)`. At step 45 they were `(-105,15,-90)`
and `(712,736)`. At step 65 they were `(-105,15,0)` and `(716,776)`. The
landing callback still ran on step 66 at the unshifted projection `(717,778)`.

The landing fixture verified that ambient hits roll the scan centre for each
match, and that children allocated later in slot order advance in that same
pass. The blast damages units through the shared native damage path; there is
no team exemption for this chain. These comparisons cover the supplied
fixtures only, not unrepresented terrain debris or exact native particle-table
occupancy.

## Save and validation

Burst motion, sprite, rotation and represented particle slot are persistent
mobj state and contribute to the simulation hash. Save validation rejects
invalid burst fields and duplicate or out-of-range represented particle slots.
