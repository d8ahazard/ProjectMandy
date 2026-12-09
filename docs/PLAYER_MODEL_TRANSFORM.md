# Current-player model transformation

`src/trainer/player_transform.hpp` is an original, experimental controller and
native adapter intended to change the current player's physical model. A usable
model change has not yet been demonstrated; the installed setter only enqueues a
request. That diagnostic route does not spawn an NPC, possess an entity,
change the logical story persona or substitute the
pinned Mandy/Vicki appearance-composition path.

The owning gameplay callback constructs `NativePlayerTransformPort(api, native,
qualification)` and `PlayerTransformController(adapter.hooks())`. Submit
`begin({full64_model_key, unique_correlation}, monotonic_ms)`; tick
`advance(monotonic_ms, allowed_to_submit)`. `active()` means an operation or its
cleanup is pending. `cancel()` releases an unsubmitted model request. After a
submission it only reconciles the original operation. `recover()` is observation
and resource cleanup, never a second model call.

`PlayerTransformQualification` has process_verified, setter_verified,
observation_verified, camera_verified and process_token. These are fresh session
authority from the integration, never fields read from an item catalog. Existing
entity/pose/streaming contracts qualify observations; the new read-only
`tools/player_transform_qualification.py::verify` checks the exact setter,
queue-forwarder, player-index, player-ped and ped-model predicate bodies.

The adapter captures the full actor identity, exact full64 model, player index,
logical persona, pose, health and optional gameplay-camera state. It requests one
model, waits for loaded/valid/ped predicates, rechecks the current actor, and calls
the original three-cell setter once with bool flag zero. The original wrapper
copies the low player-index byte, full64 model and flag into a 16-entry ring. It
has no completion result. A matching wrapper is not proof the queue is consumed.

Completion requires three fresh `PLAYER_PED_ID` and full64 model observations
agreeing on the same new actor, unchanged logical player/persona and captured
camera state when that observation is qualified. The old actor is never written.
The result exposes before/after snapshots, original_model for an explicit Restore
action, confirmed_model, current_actor, correlation, submitted, model_changed,
pending and resources_released. No automatic rollback is sent while the original
request could still execute. A late result remains reconcilable.

A timeout retains the original correlation and streaming ownership. It never
resends the setter, pretends cancellation succeeded, freezes the player, changes
collision or captures input. Conflicting transform/appearance/travel actions must
join the integration's existing busy policy; ordinary gameplay stays available.
Changing process invalidates mutation and cleanup authority rather than applying
old work to a new process. Disable conflicting replacement aliases before an
explicit generic transformation; do not infer this from a model's name.

`ok/model_changed` means physical-model readback only. Movement, camera feel,
animation, animal abilities, inventory compatibility, cutscenes and save/reload
require live acceptance. `physical_controls_verified` therefore remains false.
Captured pose/health are reported, not blindly rewritten: no unqualified health,
position or control setters are introduced. Model requests observed historically
remaining unconsumed are an explicit pending outcome, not a successful feature.

The installed metadata ledger accounts 2,714 resident ped-type identities, but
their readable names and human/animal/player suitability remain unresolved.
Keep unresolved rows in a private ledger/Advanced; do not turn hashes into ordinary
labels or guess species from prefixes. The existing data-free UserModels parser
can provide user-supplied named full64 keys. Reuse the same typed keys in this API.

Synthetic tests exercise controller and fingerprint contracts. They do not prove
the title consumes its queue or a selected model can be played. Root-owned live
qualification must begin with one known human model, observe the result without
resubmission, verify movement/camera, then separately test explicit restoration.

## Diagnosing an unconsumed request

The installed producer drops a call without a return value when its 16-entry
ring is full. Wrapper qualification therefore cannot distinguish enqueue from
silent rejection. The read-only helper exposes a stable ring sample through
`observe_queue(reader, mapped_title_base)` and classifies two samples with
`compare_submission(before, after, player_index=index, model=full64_key)`.
The caller must first perform exact process/creation-time/title/body validation.
Take the samples immediately before and after the existing once-only submission;
the diagnostic must never submit another request itself.

`matching_enqueue_observed` means the tail advanced, the count increased by one,
and the new slot contains that exact player byte, full64 model, producer sentinel
and flag. It is not proof of consumption, actor handoff or playability. An
unchanged matching slot is stale evidence. `full_queue_unchanged` identifies the
producer's full-ring rejection condition. `queue_count_decreased` is queue
activity, not completion of this particular transaction. Other changes remain
`concurrent_or_unresolved`. Every outcome explicitly grants no completion,
cancellation or resubmission authority.

A bounded follow-up scan of the installed original code found only the two
enqueue routines referring to the ring base/count/tail; it did not establish a
consumer or the logical-player handoff. Absence from that reference search is
not proof against every possible indirect reference. Keep current-player model
readback as the sole completion evidence, and record a real human and land-animal
movement/restoration test before advertising this route as working.

## Original actor recreation path

`NativePlayerRecreationPort` is the new experimental implementation for a fresh
session. Its constructor receives the existing HostApi/native port, read-only
Task observer, monotonic clock, player qualification and creation qualification.
Its `hooks()` feeds the same `PlayerTransformController`; no second menu or
independent transaction model is required. Append `recreation_verified` to the
existing process-bound qualification only after `RECREATION_SPANS` and the
existing ped creation/cleanup contracts have all passed.

The port uses a separate internal `HostSpawnAdapter`/`SpawnController` to prepare
one addon-owned actor at the captured player's position and heading. It requires
the actual ped-model predicate, a pinned original creation Task and three exact
actor/model reads. Creation owns and balances its one streaming request and Task
pin. It then invokes the existing six-cell binding `_0x0AB768C90340657C` once:
player index, the complete prepared actor GUID, and three zero boolean flags.
No story-persona hash or raw actor pointer is supplied.

The original native resolves that GUID and enters the actor transfer manager.
Its transfer routine assigns the old actor's player-kind bits to the new actor,
clears those bits on the old actor, transfers components/references, registers
the active player and updates camera associations. The boolean flags remain on
their zero branches; their full gameplay effects are not claimed as named
options. Live acceptance must confirm unchanged logical persona, movement and
camera behavior for each supported model class.

Cancellation before handoff reconciles the original creation Task, deletes only
the addon-created temporary actor and requires three absent reads. A synchronous
handoff refusal likewise cleans that temporary actor. An uncertain submitted
handoff is never resent and never permits deletion of a possible current player.
Once the controller confirms the new current actor/model, the adapter relinquishes
the temporary actor to the game's player lifecycle. It never deletes the old
game-owned actor: the original transfer routine owns its references and lifetime.
Restore creates the captured original model through the same transaction; it
does not reuse a stale old-actor pointer. Old-actor retirement remains a separate
live observation, not a fabricated addon cleanup result.

The earlier dormant queue request must not be erased or reinterpreted as this
operation. Start this adapter in a fresh qualified process. Model readback and
synthetic tests still do not establish animal locomotion, species abilities,
cutscene compatibility or persistent save behavior.

The installed ped mapper can now retain an exact species key independently of
an unresolved model name. `species_references()` accepts actual installed
`CAnimalAnimationContexts/SpeciesName` identifiers with source provenance;
`resolve(..., species_names=...)` joins those keys without guessing breeds.
The read-only ped snapshot checks five original initializer/predicate spans,
includes the stable model-info species field, and distinguishes the original
human predicate from animal species only when that observation is qualified.
Neither species labels nor classification change a model's unresolved naming
disposition or grant player-substitution authority.

## Mapped Windows TLS qualification

The supported runtime translates the original transfer routine's static TLS
array load. This is a loader rewrite, not a PE relocation or a gameplay-model
patch. `verify_recreation()` accepts only the one measured site after proving
its exact call/nop form and the complete sixteen-register TLS thunk bank from
the runtime loader's documented constructor. Every thunk must have the correct
register, shared bounded slot displacement, return and padding, and the bank and
function are re-read for stability. Reconstructing that single original load in
a local byte copy must then match the full original function SHA256.

Other span bytes, bindings, argument counts and all other feature qualifiers
remain exact. No arbitrary byte mask, alternate unverified digest or process
write is used. Unsupported/unstable loader transformations remain unavailable.
The producer records the proven TLS translation separately from native names;
this does not establish that a requested model is playable.

## Integrated recreation qualification and launch glue

The candidate uses NativePlayerRecreationPort rather than the dormant queue
adapter. Its observations have ten independent wrapper proofs (including health,
logical identity, position/heading and vehicle state); its six-cell actor handoff
has ten additional exact body proofs. Current ped creation/task/cleanup proofs are
also required in the same process. The legacy queue report is diagnostic only;
setter_verified is explicitly false in the recreation adapter qualification.
A snapshot does not authorize calling the old setter, and that mutation path
retains its original gate.

The plugin supplies its existing read-only process reader, monotonic clock and
ped-only qualified creation receipt. Generic selection always disables Preserve
Look and model request redirection before starting. Appearance changes and
re-enabling persistence are refused while its transaction/cleanup is pending.
A new process creates this controller; old uncertain requests are not cleared.

The player should stand still during preparation. If the player moves more than
one metre from the prepared actor pose before handoff, the unsubmitted transfer
is refused and only its temporary actor is cleaned. The addon never freezes or
teleports the original player to conceal that drift. Status reports before/after
logical identity and actually observed model independently of confirmed_model;
a zero confirmed value is not a claim that the game's current model became zero.

## Preparation reconciliation and refusal reporting

Loss of foreground permission stops new creation and player handoff, but still
polls an already submitted creation task and releases its task/model resources.
Explicit continuation uses the existing correlation and deadline; it cannot
restart a completed request, extend a deadline, or resend an attempted handoff.

The recreation port exposes a pure status snapshot: task state and correlation,
resource release, exact candidate, measured pose drift, and the refusal stage.
Native invocation status separately records whether the host boundary was
attempted, whether it returned, and its raw result. A zero host return with an
unchanged player is reported as a host/core or native refusal, not proof that
the original native executed. These fields remain after temporary-actor cleanup.
Human/animal physical control acceptance is still a separate live requirement.

The optional candidate-kind observation uses IS_ENTITY_A_PED only when its
existing independent process proof is supplied. An observed non-ped is refused
before handoff. Unqualified or missing predicates remain unobserved. This kind
read is distinct from the original transfer resolver's virtual class predicate.
