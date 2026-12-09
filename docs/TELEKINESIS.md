# Telekinesis controls

This controller is for single-player experimentation with qualified local NPCs,
vehicles and objects. The menu and hotkeys call the same controller. A current
process receipt, physics/velocity contracts and native target eligibility are still
required. These source changes are CPU-tested; integrated gameplay acceptance
must be recorded separately.

## In gameplay

Enable telekinesis controls, then press **F2** or **both stick buttons together**
(LS+RS / L3+R3) to equip the ability. F4 → Character → Movement & powers → Telekinesis controls the same mode. Press F2 or the stick-button chord again to disarm and drop safely.
No Insert key is needed. F6 remains the runtime's mouse-capture shortcut.

| Action while armed | Keyboard | Xbox / PlayStation |
| --- | --- | --- |
| Grab the aimed target, or drop the held target | O | A / Cross |
| Throw held target; force blast when empty-handed | U | X / Square |
| Pull the held target to 2.5 metres | N | Y / Triangle |
| Farther / closer while holding | Page Up / Page Down | RB / LB, R1 / L1 |
| Disarm and drop | F2 | B / Circle, or both stick buttons |

Each grab starts at the target's observed camera distance. Hold controls share
the 2–500 metre limit; this is a query/control maximum, not a promise that distant
collision or physics is available. See [targeting](TELEKINESIS_TARGETING.md).

I/J/K/L, arrows and normal player movement remain outside the ability router.
The controller bridge consumes only the armed ability's digital buttons and the
complete mode chord. It leaves stick axes, triggers and D-pad unchanged. Bare
letters and page keys do nothing to the trainer while the mode is off.

Opening F4/F10 retains the armed input mode, but **drops the held target and
releases its manipulation lease**. It also cancels pending grabs before any
entity is acquired and exits an active free camera or no-clip mode. Held keys/buttons require a
real release before they can act after closing that menu; closing it does not
reacquire a target. Disabling the controls
or losing foreground focus **disarms** instead; the plugin begins held-target
cleanup. Ordinary Escape, Menu or View input while playing disarms and passes
through to the game's pause/map menu. Escape inside an already-owned F4/F10 menu
retains its normal menu behavior without disarming.

The controller path requires the matching runtime input bridge. It uses the same
normalized SDL/XInput slots as the game; it is not a separate physical-XInput
poller. On an older runtime without this bridge, use the keyboard/menu controls.
Bindings are audited against the supplied runtime defaults; custom `controls.ini`
assignments can introduce additional conflicts.

## Finding and holding a target

A target query can be asynchronous. One grab waits up to two seconds for that
same query, preserving its original actor and deadline. It does not acquire a
manipulation lease, freeze an entity or change collision while the query is
pending. If a hit completes on a callback without a valid script owner, its exact
entity identity is cached until a valid owner callback arrives. The original
two-second deadline and actor remain unchanged, and the ray is not queried or
restarted after its result is cached. The current physical snapshot is read
again before acquiring that same entity. A completed miss ends the request. Cancellation, timeout or actor/focus
handoff cancels the intent; an uncancellable native query is retained only for
bounded cleanup by the adapter, even after the controller is off.

The adapter decides whether a hit is eligible. Networked entities, other players,
protected mission entities, the player's current vehicle, seated NPCs and incompatible targets remain
unavailable according to the qualified local-target policy. Catalog presence or
a readable entity reference does not establish permission to manipulate it.

Dynamic holding keeps the existing physics body and world collision enabled.
For NPCs it first requests a bounded, qualified ragdoll transition and waits for
actual state readback. The held target then receives bounded velocity feedback
toward the rendered camera's selected distance. This path does not freeze the
entity, disable global collision or call either coordinate setter. A current
actor/target identity change, unqualified read, timeout or uncertain velocity
call ends the hold without repeating an uncertain operation.

The controller uses gain 8 with a 30 m/s vector limit. Distance remains editable
while holding. If an NPC leaves ragdoll, preparation is bounded again; a new
transition may be requested only after the previous readiness was actually
observed. An uncertain transition is never repeated. Other gameplay tasks and
permanent ragdoll, gravity and damage flags are not overwritten.

## Drop, throw and recovery

Drop ends velocity feedback and releases the temporary manipulation lease. It
never deletes the entity or adopts its mission/spawn lifetime. NPC task recovery
and visible movement are live acceptance checks; a task request is not proof of
ragdoll or an unconditional recovery-time guarantee.

Throw captures the current camera direction, finishes any bounded NPC physics
preparation, wakes the existing body and requests one qualified world impulse.
A target/player handoff cancels that request. An uncertain impulse is recorded
and never resent. Force blast uses the same qualified physics contracts and a
bounded forward population sample; it can report incomplete coverage.

No-clip and free camera retain their separate captured freeze/collision/camera
restoration paths. Their cleanup is not used to hold a telekinesis target.
Temporary collision changes preserve an existing object physics body; disabling
collision must not remove and later recreate that body.

Native invocation, physical movement, visible gameplay effect and recovery are
separate evidence levels. The old frozen-coordinate hold failed live acceptance;
its replacement needs its own integrated gameplay results. A successful CPU test
or void native return does not qualify a feature for release.

## Algorithm references

The preserved MIT-licensed [aridai implementation](https://github.com/Hackbesh/GTA5-TelekinesisMod/blob/167e114/TelekinesisMod/src/Telekinesis.cs)
was reviewed for its ragdoll and velocity-feedback approach. The C++ controller
is original; foreign native argument layouts, invincibility changes, explosion
behavior and repeated throws were not imported. The older Lua mod was reviewed
for behavior only; no unlicensed source was copied into this project.

## Integration interface

- `SandboxHotkeys` (alias `SandboxInputRouter`) is a pure, mutex-protected shared
  mode/router for keyboard, script and runtime input-poll threads.
- `configure(enabled, allowed)` keeps control availability separate from mode.
  Disabled controls disarm. Enabled but disallowed routing suspends, drains
  pending commands, latches held inputs, and preserves the armed state.
- `armed()` reads mode. `set_armed(bool)` is an explicit menu action: it respects
  enabled state, quarantines held controls, and emits no synthetic action.
- `keyboard(key, down, allowed)` never re-enables a suspended class. F2 emits
  `ArmToggle`; normal pause input emits `Disarm` and passes through.
- `pads(raw[4], allowed)` returns **consumption masks**, separately per normalized
  slot. `gamepad(slot, raw, allowed)` is a single-slot equivalent. Thumb halves
  from different pads cannot form a chord. The caller preserves all axes.
- `take(allowed)` consumes at most one queued command. Existing `HoldRelease`,
  `Throw` and `PullNear` numeric IDs remain stable; `ArmToggle` and `Disarm` are
  appended. The plugin performs the actual actions on its owning script thread.
- `distance_axis()` supplies a bounded level from armed Page Up/Down or RB/LB.
  `SandboxKeyboard.input(true).distance` remains zero; bare arrows cannot become
  telekinesis distance input.
- `clear()` is an explicit focus-loss/disarm operation, not menu suspension.
- `hold_distance()` / `hold_distance(float)`, `nearer(now)`, `farther(now)` and
  `pull_near(now)` retain the bounded controller behavior.
- `held_subject()` is captured identity/state, not live qualification.
- `target_pending()`, `cancel_target()` and `poll_target_cleanup()` supervise the
  original asynchronous query. Idle cleanup adapters do no native/profile work.

The runtime bridge ABI is `pm_trainer_gamepad_input_v1(count, raw, consume, flags)`:
exactly four slots; flag bit 0 marks existing runtime-menu ownership; other flags
are invalid. The plugin validates its current lease/focus/menu state before
routing. The runtime clamps per-slot consumption to allowed digital controls and
retains its own menu priority. No direct game calls occur in an input callback.

UI integration retains `sandbox.hold`, `sandbox.release`, and `sandbox.throw`.
No native binding tables, catalogs, game assets or process captures ship here.

## Equipped ability and super jump

This is an equip/holster ability mode in the trainer, not an inserted inventory
weapon or weapon-wheel entry. Existing gun firing, trigger axes and mouse buttons
retain their normal mappings in this revision. Use the documented ability keys.
A genuine inventory weapon and trigger remapping need separate integration.

When nothing is held, T / X requests the bounded forward [force blast](FORCE_BLAST.md).
It samples local registered references, launches up to twelve eligible targets,
and reports truncation; it is not a complete nearby-world census.

F4 → Character → Super jump is off by default. After enabling it and standing
on foot, use the normal jump control. One qualified rising jump can receive one
vertical boost while preserving horizontal velocity. Walking off ledges, actor
changes and enabling midair do not trigger a boost. Disabled means no monitoring.
CPU tests and native-span checks are recorded separately from live acceptance.

## Latest acceptance boundary

The current addon passed CPU/native-contract checks, but Windows refused
desktop input during the integrated acceptance pass. Aimed hold/throw/blast,
jump/dash/hop, and playable-model controls therefore remain WIP and physically
untested in that pass. Successful typed menu navigation and qualified native
spans do not substitute for visible movement, input and cleanup acceptance.

### Rejection diagnostics

Camera targeting exposes a cached last-result snapshot from the existing physics poll: status, hit flag, guarded-output validity, hit point, entity identity and a precise rejection. It distinguishes an invalid handle, no collision hit, world geometry without an entity, an off-ray result and pending or discarded output. Reading diagnostics performs no extra native calls. Nonfinite diagnostic coordinates must be shown as unavailable when serialized.

Force-blast outcomes preserve the adapter's immediate eligibility rejection where supplied; frozen and collision-disabled snapshots have separate reasons. A recorded velocity submission remains a request, not proof of visible movement.
