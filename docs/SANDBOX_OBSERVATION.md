# On-demand sandbox readback

Use the existing PID/creation-bound typed menu transport:

```text
python tools/menu.py activate sandbox.observe --state <current-launch-state>
```

The owning gameplay thread performs one read-only capture and returns it under
result.sandbox_observation. Regular status requests only serialize the stored
snapshot; they do not call a native, scan an archive/pool or renew a diagnostic
lease. The same action is available as Observe physics in Movement & camera.
It needs current native read qualification, not permission to mutate the game.

The snapshot contains a monotonic sequence and sample time, fresh player identity,
model and XYZ, frozen/collision flags, qualified world velocity, and the final
rendered camera origin/rotation in degrees/FOV. This is the actual view rather
than the sometimes-different gameplay camera used by older benchmark captures.
Velocity and view remain explicit null values when their contracts/readback are
unavailable. A changed actor/model/process during capture rejects mixed results.
This is a bounded sequence of reads, not an atomic physics-frame snapshot.

For a held-target test, capture once while the lease exists. Then change distance
or pull, capture again and compare target.position against the displayed view.
Drop or throw, then capture again: the observer remembers only that full target
identity for readback after the manipulation lease is gone. It does not retain
or acquire mutation authority, freeze/collision ownership or entity lifetime.
A different process clears this historical identity; a reused Entity with a
changed model is rejected. No camera-turn or arbitrary native setter is exposed.

The observation does not itself prove a velocity setter succeeded. Obtain
separate fresh samples and inspect displacement/velocity together with the
controller's terminal cleanup state. The supported core's unavailable per-native
fault status remains an explicit limitation; zero values are not treated as
mutation authorization. Observing an operation does not submit or retry it.
