# Powers and current-driver vehicle integration

The standalone Character menu now includes Air steering, separately opt-in and
off by default. It uses keyboard WASD and Q/E with normal camera aiming. The
current digital controller transport has no analog-axis payload; controller air
steering is explicitly unsupported. Normal jump/dash bindings are unchanged.
The model-specific Character refresh retains these power controls.

Vehicle repair, wash, horizontal stop, forward boost and upright retain their
existing action IDs. They use WorldVehicleControls.request, close F4 and wait at
least250ms plus foreground/menu input-release eligibility before one setter.
The private qualification producer and C++ receipt gate require the existing
current-driver proof plus exact per-action spans. Repair/upright/motion get
independent readback; wash stays accepted-only because no qualified dirt getter
is available. Legacy direct calls for those five operations are no longer used.

Vehicle work joins existing correlated feature jobs and the menu.py client waits
for the exact job ID. Submitted and verified remain separate; wash cannot acquire
physical verification merely because its request was accepted. Status exposes
vehicle_controls pending/submitted/verified/token/message and air_steering state.

A shared model motion guard prevents competing player, teleport, model, held-body,
blast, hop or vehicle actions while a vehicle request is pending or Air steering
is enabled. Passive jump/dash polls and shortcut submissions are suppressed by
the same service/steering ownership checks. Air steering enable disables passive
jump/dash; it stops on menu, lost focus, identity/life change or uncertainty.

Physical damage protection captures the full Entity and model. Restoration is
sent once, retains its prior receipt while readback disagrees or is unavailable,
and refuses a different model reusing the same Entity. A late agreeing readback
releases ownership. A new actor is not protected by overwriting an unresolved
old restoration receipt. The status reports damage_restore_pending explicitly.

These are source/CPU integration results, not live-effect evidence. The primary
agent owns the combined build, fresh native qualification, control/input checks
and physical acceptance. Diagnostic-only background semantic leases, if added,
are a separate root-owned change; this integration does not relax foreground.

## Start acquisition barrier repair

The plugin constructs SandboxController with a250ms start delay. This delay is
inside the controller, not just its advance loop: even an immediately ready
script owner, synchronous target or no-clip/freecam request cannot freeze,
disable collision, acquire a manipulation target or create a camera in activate.
Cancel, focus/menu ownership and actor changes during the barrier prevent all
acquisition. Standalone controller callers retain a default zero delay.
The diagnostic Hold foreground exception additionally requires the current or
pending mode to be Telekinesis; a leftover Hold lease cannot authorize no-clip
or free camera. Keyboard/controller foreground gates remain unchanged.
