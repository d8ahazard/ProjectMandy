# Scheduled player handoff

The experimental adapter queues a correlated full entity reference and services
it from the engine's existing scheduled player-switch node. It does not execute
the transfer from the addon's script callback, invent a persistent-character
identifier, or write the engine's pending-manager fields.

The installed implementation registers the player-switch callback and its
condition as one graph node. The ordinary condition accepts only an original
pending character switch. ProjectMandy preserves that condition and additionally
accepts its own valid queued request. The callback runs the original callback
first and leaves our request queued while an original switch remains pending.
It then uses the same transfer helper used by the original scheduled updater.
The original node's placement and dependencies remain intact. This is evidence
for using that phase, not proof of a universal exclusion lock or successful
repeated transformations.

Before installing either hook, the host checks the image identity and complete
bounded fingerprints for the callback, condition, registration, manager and
identity/position helpers. Both hooks are enabled as a pair. At title mapping,
the original native-base global may still be zero:
its original PE storage is zero-filled, and linking occurs later. Static hook
installation accepts only zero or the exact mapped title base. Dynamic
capability, request submission and dispatch require that global to equal the
actual title base; zero never grants mutation authority. The hooks preserve
original-only behavior until that readiness check passes. The host pins its
module and retains trampolines during explicit quiescent shutdown. That export
can refuse a request which has not entered; it refuses shutdown while a callback,
entered or uncertain request is active. It must not run under the loader lock.
The existing host has no unload callback; process-lifetime pinning remains the
normal ownership boundary. Installation capability is separate from live
qualification of the full transfer path.

The fixed version-one ABI is in `src/trainer/player_handoff_schedule.hpp`.
Requests bind the process creation FILETIME, monotonically increasing correlation,
full source and target references, models, index, logical persona and three
existing transfer flags. A second request cannot displace an outstanding one.
Recent duplicate requests observe their original result. A high-water mark
prevents replay even after the bounded receipt history expires.

At dispatch, the host freshly resolves both full references, verifies their
actor UIDs and type, current player, models and persona, and repeats those
observations immediately before calling the original transfer once. Newly
created candidates must still be within the unchanged half-metre pose limit.
Returning to an existing story body instead requires the exact registered
persona and persistent-instance-to-actor relationship. Source pointers are never
transported from the script callback.

An unentered request expires after fifteen seconds as **Refused**. After entry,
a fault is **Unknown** and blocks another handoff; it cannot trigger a direct
fallback or retry. **Returned false** remains an actual invoked result, rather
than being mislabeled as not submitted. The trainer separately verifies the
physical player and manages candidate or original-body ownership.

With no owned request, the condition adds only an atomic check after its
original condition. It performs no file reads, process-time reads or code hashing
on that idle path. Compatible shader and pipeline caches are unchanged.

CPU queue regressions and source parsing do not qualify live lifecycle behavior.
Repeated human/animal transitions, original-body return and old-updater cleanup
must pass a fresh gameplay session before the adapter is promoted.
