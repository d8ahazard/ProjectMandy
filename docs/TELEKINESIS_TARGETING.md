# Telekinesis targeting

Acquisition and hold-distance controls share a 500-metre upper bound. This is
a maximum query distance, not a promise that distant entities have streamed
collision or physics. A new grab starts at the target's observed distance;
it does not reuse the previous target's pull distance.

The camera query is asynchronous. Pending native handles must be serviced on
every eligible gameplay callback, even when preview rendering or controller
work is throttled. Terminal results are consumed once and retained locally
until geometry and entity eligibility have been checked. Cancellation drains
owned queries without accepting their results or repeating a mutation.

The reticle uses independently occluded camera rays. An ineligible entity on
one ray must not abort the remaining aperture rays. This does not permit
selecting an entity hidden behind a wall. Boats use the existing vehicle path;
there is no boat-type exclusion. The installed water-only probe forces raw
category 0x80 through the same collision-mask converter; solid-world/ground
uses a separate category. Grab excludes only that water category, preserving
all other categories and wall/ground occlusion. This follows the actual native
contract rather than flag names from another game. Whether a reported boat
failure was specifically a water hit still requires live correlation.

Diagnostics distinguish native pending/invalid handles, geometric misses,
ineligible entities and successful acquisition. Source tests establish query
lifetime, range and result handling. Actual waterborne boat manipulation still
requires a live boat test; accepting a vehicle result is not that evidence.

## Visibility cache and presentation

The owning script thread shares one bounded service between preview and Grab.
Rendering reads only its published color state, without collision queries or
entity-pool scans. Center plus four offset rays preserve independent occlusion.

A successful hit is reusable for at most 180 ms and refreshed after 80 ms,
starting with its winning ray. A pending refresh never extends that expiry.
Camera displacement over 10 cm, aim change over half a degree, or actor/model/
process changes invalidate reuse. Completed hits must remain in the current
aim aperture. Candidates still need current existence, model and physics
checks; movement over 50 cm from a cached pose invalidates the proof.

Only expensive preview work uses the 25/80 ms cadence. Native pending-handle
service is independent of those timers. Searches remain bounded to five rays,
one outstanding handle and a two-second deadline. Holstering, menu/focus
interruption and acquisition clear preview proof and drain abandoned handles.

The contrast-backed cue uses green for eligible, amber for pending, muted gray
for empty/world geometry, red for rejected and purple while holding. Its corner
marks are an aiming cue, not a calibrated outline of the angular rays. Color
alone is not current validity, and an uncertain result cannot extend a cache.

Diagnostic counters are snapshots, with no native work caused by reading them.
