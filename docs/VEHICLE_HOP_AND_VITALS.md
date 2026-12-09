# Vehicle hop and player vitals

## Implemented interfaces

`WorldVehicleControls` also provides an observed, current-driver service for
`repair`, `clean`, `upright`, `stop` and `boost`. Configure its small
`VehicleControlQualification` snapshot with process identity, qualified driver
and host readiness, plus each action's additional proof. `request(action,
value, now)` captures one intent; `advance_vehicle(now, gameplay_allowed)`
dispatches once after the menu relinquishes gameplay, then observes the same
driver/vehicle. `vehicle_pending()`, `vehicle_result()` and `cancel_vehicle()`
let the shared trainer coordinate the operation. The original result's `ok`
and `message` fields remain first; pending/submitted/verified/token are appended.
These five actions cannot use the older direct `vehicle()` route.

Stop zeros horizontal velocity while preserving vertical motion. Boost uses
the vehicle's measured forward vector for a bounded 1–60 m/s horizontal target,
also preserving freshly observed vertical motion. Neither uses a guessed force,
gravity change or persistent top-speed modifier. Two paced agreeing velocity
reads confirm the result. Upright requires low initial horizontal speed and
confirms upright factor above .9 with grounded state. Repair confirms an engine
health improvement; unchanged engine health is reported honestly and does not
prove repaired bodywork. Wash has no qualified dirt getter and therefore ends
explicitly as requested/unverified. Every operation retains its original actor,
driver, vehicle models and process, has a 2.5-second deadline, and never repeats
an entered setter after timeout or exception. All-off service ticks return
before any profile/native work. None of these actions acquires a persistent
freeze, collision or gravity lease.

Additional original-body proof groups live in
`tools/vehicle_controls_qualification.py`: BOOST, REPAIR, UPRIGHT and CLEAN. Each
also requires the existing driver/hop group; merely having a native binding is
insufficient. CPU fixtures exercise ignored setters, native-entry exceptions,
late driver handoff, menu deferral and readback. Physical gameplay acceptance of
this revised service remains pending until the primary's live pass.

`vehicle_hop.hpp` provides an original, one-shot driver-only vehicle hop:
`NativeVehicleHopPort(NativePort&, profile_callback)` and
`VehicleHopController(VehicleHopPort&)`. The callback returns
`VehicleHopQualification{process_token, qualified, host_ready}`. Qualification
requires every name/body in `vehicle_hop_qualification.SPANS`, plus the normal
current-process host identity. No private native table or game data is embedded.

`request(now, vertical_speed=8)` prepares one intent. `advance(now, allowed)`
confirms the same grounded actor/driver/vehicle twice, then submits one upward
velocity request preserving freshly read horizontal velocity. `result()` exposes
ok, pending, submitted, verified, phase, message and optional typed submission.
`active()` and `cancel()` support root coordination. A new request is refused
while another is pending. UI integration must close its menu before advancing;
loss of gameplay permission cancels the intent, rather than dispatching through
an open menu.

The player must be the actual driver, not merely an occupant. The original
GET_DRIVER_OF_VEHICLE wrapper passes/returns full16-byte entity references. Its
query resolves the vehicle seat component and uses the component's recorded
driver-seat selector, rather than assuming that a hardcoded numeric seat is the
driver. Full original wrapper/query/accessor spans are fingerprinted. Networked,
attached, dead, frozen or collision-disabled vehicles and unloaded collision are
refused. Both player and vehicle model/process identities are checked; late
driver handoff blocks dispatch. This route does not claim network ownership or
clear script tasks. It does not suppress a mission script that subsequently
changes physics.

The default8m/s vertical speed is adjustable only in6..14m/s. Preparation and
readback share an unchanged2second deadline; ground samples are50ms apart and
activation cooldown is1second. A rising-velocity readback above2m/s confirms the
observed result; native acceptance alone remains submitted. NotSubmitted,
Submitted and Unknown are separate outcomes. Unknown and timed-out impulses are
never resent. There is no permanent flight mode, repeated airborne bunny hop,
freeze/collision lease, gravity toggle, orientation rewrite or player-health
change. No automatic retry occurs after cancellation, actor handoff or failure.

`TrainerCheats::refill_stamina(now)` restores stamina once with the independently
qualified normalized fraction1. It never interprets that fraction as a raw
maximum. The current actor/model and current/max values are read before dispatch.
An already-full player needs no write. A delayed or uncertain setter is observed
at100ms intervals, up to2seconds, without resubmission. The result carries the
original token and an appended pending flag; use `stamina_refill_pending()` and
`stamina_refill_result()` for completion. Actor handoff never retargets a refill.
The existing unlimited-stamina upkeep skips a duplicate fill while this request
is pending. The one-shot action does not change depletion multipliers or enable
an unlimited-stamina toggle.

Unlimited stamina now reads back the zero depletion multiplier before reporting
enable success. `original_stamina_depletion()` and
`stamina_depletion_confirmed()` expose the captured original and current
confirmation without native calls. If the enable is ignored, its desired toggle
is left off and the original setting remains owned until restored. A timed-out
refill blocks further refills for that actor until a later full readback
reconciles it; it is not a new opportunity to resend the same mutation.

Reserve ammunition and no reload remain separate. Reserve upkeep uses a
correlated absolute-quantity transaction, not the magazine flag. An accepted
transaction without a token or an exception after entering the adapter is
latched uncertain, so automatic grants stop. `ammo_pending()` and
`ammo_outcome_unknown()` expose that condition. No reload submits its qualified
magazine flag once; no supported getter establishes the flag's original external
value or its firing effect, so its message remains submitted/unverified.

`update_capabilities(TrainerCheatProfile)` publishes a small capability snapshot
when the root's qualification generation changes. All-off upkeep exits before
fetching/copying a feature profile. This retains existing bounded ammunition
transactions, no-reload ownership, and original depletion restoration. A submitted
stamina refill may still finish its bounded observation while cheats are off;
that is request reconciliation, not idle monitoring.

## Latest bounded acceptance

An owned in-game typed-API pass confirmed the health action's readback of 198.
The stamina-refill action found stamina already full and submitted no refill;
this is a verified no-op, not a live depleted-stamina restoration test.
Unlimited-stamina enable/disable captured and restored the original depletion
setting, but sustained sprint behavior was not tested. Invincibility and
no-reload requests were accepted; damage prevention, magazine depletion and
actual reload behavior were not exercised.

Windows refused desktop input and the foreground-window observation was
unavailable during this pass. Vehicle hop, jump/dash, aimed physics powers and
playable-model controls remain WIP with physical acceptance pending. CPU tests
and a qualified setter are not evidence that a vehicle visibly hopped.

## Proven contract and remaining gaps

The existing world-velocity getter uses its false argument for world-space
velocity. SET_ENTITY_VELOCITY takes Entity16 plus packedXY and floatZ (four cells)
and forwards to the entity's physical component, including vehicle implementations.
The existing airborne query explicitly handles vehicle entities. Independent
original byte spans and invented CPU fixtures qualify the implementation; live
vehicle jump feel and visible trajectory remain a separate acceptance pass.

Current health refill and invincibility controls live in TrainerModel; the root
integrates fresh-actor validation and exact requested-health readback. This lane
does not change that shared file.

The requested heart/focus/max-stat features are not implemented by guessing:

- The current binding input has special-ability amount/charge/part candidates.
  Original amount code at4516c50 selects a pointer from owner_component+70 using
  a caller-supplied signed index, without demonstrating index-to-HUD semantics.
  Charge and part-fill similarly select that indexed resource; charge clamps a
  fraction and applies it against a resource cap. None establishes which index
  corresponds to the user's heart/focus display, actor availability or original
  depletion policy. These need definition/script/HUD correlation before writes.
- Entity max-health setter3c14790 reaches5daa840 and the ped health-component
  cap adjuster1a448f0/1a44990; the latter rescales subattributes. The wrapper is
  not a simple isolated integer field write. Increasing maximums therefore needs
  complete policy qualification, capture/restore and current/max readback.
- No supported max-stamina setter has been identified in the current input.
  GET_ATTRIBUTE_RANK and SET_ATTRIBUTE_BASE_RANK do not identify a safe stat index
  or prove that progression modifications mean a temporary stamina cap.
- Current vehicle-gravity toggle has no proved prior-state getter/restore
  contract. It is not used for this hop and is not a flight implementation.
  Continuous vehicle flight would need its own collision-preserving motion,
  input, bounds and readback acceptance; no inferred force or gravity native is
  substituted.

Private disassembly/fingerprint evidence stays under the private test directory,
never in source. The source contains only original code, small interoperability
fingerprints, documentation and invented tests. No game mutation or process
start/stop is performed by these tests.
