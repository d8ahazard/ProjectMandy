# Air dash

Air dash is an optional horizontal velocity burst, off by default. Enable it,
jump normally, then request one dash. It follows the displayed camera's yaw,
preserves freshly observed vertical velocity and refuses seated, dead, ragdoll,
frozen or extreme-falling states. It does not acquire gravity, collision, freeze,
camera or input-control flags.

One request spends the airborne intent before dispatch. Another needs a settled
landing observed twice and the original 750 ms cooldown. Toggling cannot reset
that limit. An uncertain call is recorded and never automatically repeated.
An actor/model/process handoff requires a new landing. Disabling stops monitoring.

`NativeAirDashPort` uses the existing qualified super-jump velocity contracts and
final-rendered-camera rotation. Native yaw is radians; pitch adds no vertical
thrust. `AirDashController::request(now, allowed)` returns an explicit
NotSubmitted, Submitted or Unknown outcome. Submitted describes one returned
native call, not verified physical travel. Gameplay acceptance is separate from
the synthetic controller/adapter checks.

Physical flight is not exposed by this change. The installed bindings contain
gravity setters but no matching gravity-state getter, and their force flags and
mass/time-step policy have not been qualified. No-clip is not a flight substitute.

## Latest acceptance boundary

The current addon passed CPU/native-contract checks, but Windows refused
desktop input during the integrated acceptance pass. Aimed hold/throw/blast,
jump/dash/hop, and playable-model controls therefore remain WIP and physically
untested in that pass. Successful typed menu navigation and qualified native
spans do not substitute for visible movement, input and cleanup acceptance.
