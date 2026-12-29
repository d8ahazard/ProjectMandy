# Bounded force blast

Force blast requests a forward launch for eligible dynamic local entities. It
uses the qualified wake and mass-scaled world impulse contract, with a typed submission result.
It does not guess force flags, clear tasks, freeze/unfreeze entities,
change collision, alter player health/injury flags or take mission ownership.

The equipped ability routes Throw contextually: with a held target it throws that
target; without a held target it requests a blast. The parent integration owns
keyboard B or U / controller X and the direct `sandbox.blast` menu action. Input
callbacks must queue work for the owning script thread, never invoke this port.

## Limits and eligibility

The blast allows up to 650 ms to resolve one target on the original camera
ray. A confirmed target can be beyond the nearby cone and counts toward the
same limit of 24. If the ray misses or times out, the nearby blast still runs.
A visible model needs a loaded physics body to receive force. The distant
target does not create a second shockwave.

Default settings are a 60-metre radius, 85-degree half-angle, forward delta velocity 45
and upward lift 10. The cone originates at the captured on-foot player position
and uses the captured final-rendered camera direction. A 1.5-metre near exclusion
keeps the player and immediate body space out of the sample. The vector magnitude
is capped at 50 and each component stays below the existing velocity contract's
50-unit bound, below the separately qualified impulse adapter's 200-unit magnitude bound. These are impulse requests, not guaranteed observed launches.

One activation samples at most 512 ped references, 512 vehicle references and 256
object references from the supported host's three known entity kinds. It scans
at most 64 position-only candidates and 16 full inspections, and attempts at most
three distinct targets per script advance. A steady-clock four-millisecond
budget yields between candidates; individual native calls cannot be preempted.
No more than 24 targets are attempted in one activation. A 1.5-second
activation cooldown limits repeated enumeration; the batch has a three-second
deadline. Full Entity identities are deduplicated across lists.

Every target is inspected and checked again through the existing qualified
physics backend. Player entities, the current player vehicle, seated NPCs,
networked entities, static scenery, attached entities, incomplete collision, frozen bodies
and collision-disabled bodies are excluded. The player must be on foot and not
already frozen/collision-disabled. Another active sandbox lease blocks the blast.
Ordinary ambient vehicles carrying NPCs can still be launched; this path does not
claim to inspect every seat. Actor/process/model identity is rechecked immediately
before each submission.

## Sampling is not a broadphase

`HostApi::world_get_all` is a verified global-pool enumeration API, not a
nearby-entity query. Its total can exceed the copied capacity. The bounded prefix
can miss nearby entities elsewhere in that pool. No line-of-sight/occlusion test
is added, so a body inside the geometric cone can be behind a wall. Do not label
this feature as affecting everything in the scene or as a complete nearby census.

The result reports population, sampled slots, discovered unique non-null
references, considered candidates, eligible/attempted targets, submitted,
not-submitted, unknown, skipped and unattempted counts. Truncation and the target
limit are explicit. A per-entity outcome describes every considered candidate.
A partially copied or unavailable pool is never reported as complete.

## Reference and cleanup ownership

The supported core first looks for an existing entity script reference. For a
previously unreferenced entity it may create one only while retaining its fixed
pool reserve. The **entity owns that cached reference until it dies**; this is
not a per-call addon lease. Repeated enumeration reuses that reference. The
sampling caller must not delete, release or otherwise manipulate these foreign
references to emulate cleanup. The bounded sample can still create up to 1,280
new cached references in one activation; that cost is documented, not hidden.
A future existing-reference-only host API would remove it.

The native adapter acquires only one short-lived local manipulation lease per
velocity request, then releases it for all typed outcomes. It never acquires
physical freeze/collision state. Known preflight rejection is recorded and not
resent. An uncertain request stops the remaining batch, retains its result and
is never automatically retried. Cancel, lost qualification or actor handoff
stops unattempted work. Another explicit activation is a new user intent after
the cooldown, not a resumed uncertain batch.

## Integration API

```cpp
NativeForceBlastPort port(*native_sandbox_port, host_api, native_port);
ForceBlastController blast(port);
auto request = blast.begin(now, ForceBlastConfig{});
blast.advance(now); // each owning script tick only while active
```

The port must outlive the controller. Public controller methods are `begin`,
`advance`, `cancel`, `active`, and `result`. Call `cancel` rather than discarding
an active instance. There are no physical cleanup resources retained across
advances. Do not begin while the held-target controller or appearance/travel
work owns a conflicting operation; the shared native adapter independently
refuses an existing manipulation/freeze lease.

Synthetic CPU checks cover cone/range/self filtering, counts and duplicates,
bounds/cooldown, actor handoff, uncertain submission, exact native cell
shape, dynamic eligibility, temporary lease release,
SDK capacity/canary handling, and no freeze/collision calls. Integrated gameplay
and actual physical effect remain separate acceptance checks.

## Historical acceptance boundary

An earlier addon passed CPU/native-contract checks, but Windows refused
desktop input during the integrated acceptance pass. Aimed hold/throw/blast,
jump/dash/hop, and playable-model controls therefore remain WIP and physically
untested in that pass. Successful typed menu navigation and qualified native
spans do not substitute for visible movement, input and cleanup acceptance.

## Pool coverage repair (8 December 2026)

The original 64/64/32 prefix could exclude a nearby body after the first 64
references even with correct qualification. The larger 512/512/256 prefix is
still bounded and uses the same core population/copy contract. It is not a
nearby query: larger pools or the three-second deadline can leave candidates
unexamined. Per-tick scanning, write limits and eligibility remain unchanged.
CPU regression includes a nearby target at pool index 100 after 100 distant
entries, expanded native capacity/canary checks and per-kind hard limits.

A separate held-state repair stops continuous movement if an already-confirmed
freeze or collision state disappears. It restores the captured state; it does
not repeatedly acquire tags or remain active indefinitely. Live effect and
cleanup acceptance remain the primary agent's qualification step.

Read-only preparation failures return a bounded error. A pool-entry observation
failure cancels the remaining batch and records that entry as skipped before
submission; a subsequent script tick cannot silently continue the request.
Previously submitted outcomes remain recorded and are never repeated.

## Position-only discovery repair

The pool prefix is not sorted by distance. Reject out-of-cone references using
the already qualified existence and coordinate getters before obtaining model,
type, freeze and collision state. This point is a rejection hint only: every
accepted candidate receives a fresh full inspection and final lifetime/physics
checks before one impulse. Counters distinguish coarse reads/rejections, full
inspections and elapsed-budget yields. The stronger default and 60m radius do
not add pool enumeration, a larger reference sample or unbounded per-tick work.
A bounded queue of 24 pending NPC preparations alternates with new candidates.
An NPC awaiting ragdoll does not block a ready vehicle or prop. Each preparation
retains its original one-second observation deadline; the full burst still ends
after three seconds. At most three new knockout requests and three impulses run
per tick, alongside the coarse/full inspection and elapsed-time budgets.

NPC preparation requests the normal two-second knockout path and waits for
actual ragdoll. The engine owns task recovery; requested duration is not proof
of observed recovery. No task list is cleared and no actor-state restoration is
guessed. Whole-scene coverage and physical effects require live evidence.
