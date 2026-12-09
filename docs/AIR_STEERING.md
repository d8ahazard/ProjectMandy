# Air steering

Air steering is an original, separate opt-in airborne velocity mode. It is not
hover, collision bypass or a gravity toggle. Natural gravity, collision, tasks,
freeze state, cameras and engine settings remain unchanged.

## Integration

```cpp
NativeAirSteeringPort port(native, [&] {
    return AirSteeringQualification{process, jump_velocity, rendered_view, host_ready};
});
AirSteeringController steering(port);
steering.set_enabled(true); // explicit menu choice; default is off
steering.advance(now, {forward, right, up}, gameplay_controls_available);
```

The port outlives the controller. Root integration owns the menu, input mapping,
held-key release quarantine and mutual exclusion with other velocity/movement
abilities. Never feed trainer UI navigation into these axes. Call advance even
with neutral input while enabled so actor/death/landing and deadline checks run.
Use allowed=false for pause, focus loss, an owned menu or conflicting activity.
An enabled option awaiting its first directional input can wait through the menu
without reads. Once a burst is active, losing control availability turns it off.

The qualification fields reuse the current-process jump/state/velocity proof and
final-rendered camera rotation proof. No new native hashes or binding tables are
embedded. Native Euler radians are converted directly to a camera-relative basis;
forward follows view pitch, right is horizontal, and up is world vertical.

## Bounded behavior

The first non-neutral airborne input starts a maximum 15-second burst. The timer
keeps running through neutral input; repeated set_enabled(true) cannot extend it.
Velocity requests are paced at 50 ms and bounded to a total magnitude of 20 m/s.
Neutral input submits no velocity and does not maintain a hover. A natural landing,
extreme fall, ragdoll, frozen/dead/seated actor, identity change, missing gameplay
interval over 250 ms or backwards clock disables the mode. Input ownership loss
also disables an active burst. Re-enabling is an explicit new user choice.

The native port re-reads and revalidates the full entity/model/process and airborne
state immediately before every setter. A refused dispatch ends the mode. A setter
exception records Unknown before entry and ends the entire mode with no retry.
No restoration setter is required because no persistent engine setting or tag
was acquired; disabling simply stops sending velocities and normal physics runs.
This is submission evidence, not proof of actual flight or collision response.
The supported core still lacks an exported per-native fault-status API; that
existing limitation is not weakened or hidden here.

## Evidence

45 strict CPU fixture checks cover default-off zero work, menu-enable waiting,
neutral no writes, pacing, diagonal bounds, 15-second expiry, redundant-enable
behavior, handoff, loss of control, death/ragdoll/freeze/vehicle/landing/extreme
fall, missing intervals, backwards clock, known refusal, unknown/throw outcomes,
final-rendered radians, exact native cells and absence of unrelated mutations.
Live movement/input/collision acceptance is pending primary-agent integration.
