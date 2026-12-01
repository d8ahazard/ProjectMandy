PROJECT MANDY APPEARANCE RUNTIME

appearance.cpp is original addon code. It hooks a measured 64-bit model lookup
using an external MinHook build. Link bcrypt, kernel32 and MinHook. Call attach
before guest entry, never from DllMain. Installation validates the mapped PE,
size, timestamp, executable memory ranges and complete fingerprints of both
the 227-byte model lookup and 424-byte model-request entry function.
The runtime contains interoperability identities and hashes, not game code.

OFF: no hook, no image inspection.
OBSERVE: transparent forwarding and bounded Lucia/Mandy request events.
EXPERIMENTAL MODEL ALIAS: redirect Lucia's full 64-bit key to Mandy before
calling the original lookup. The original therefore returns BOTH Mandy's
pointer/token AND the matching output index. Raw mode and nullable out pointer
are unchanged. If Mandy is missing, query Lucia normally. This is not a
pointer-only swap and does not manually overwrite engine-owned objects.
The paired model-request hook substitutes the key before the original request
function runs, so its model-info lookup, streaming request construction and
later key consumers all receive the same effective key. A thread-local request
scope prevents a live mode toggle from changing the lookup independently during
that original call. A false request result is NOT treated as a missing model:
it can be a normal pending request, so it is returned unchanged.
EXPERIMENTAL CALLER ALIAS: same operation, but only for an explicitly supplied
allowlists of return-address RVAs from the mapped guest, one for independent
lookups and one for model requests. No default allowlist is claimed to be
appearance-only. Either missing list is refused for this mode.

Both alias modes require explicit experimental consent. Neither mode proves
Lucia's wardrobe or logical model identity is preserved. A broad model alias
can affect model queries that scripts use as identity tests. It cannot guarantee
coverage of other streaming entrypoints, existing actors, cached cutscene
actors, component assembly or outfit selection. Snapshot fields deliberately
report wardrobe_retention_verified=false and global_scene_coverage_verified=false.

The intended finished replacement remains Mandy's face/hair/body appearance
with Lucia's clothing and story persona. That requires a verified appearance
assembly boundary and component compatibility mapping; do not rename this
diagnostic into a complete replacement. The public API supports scoped
experiments while that boundary is being established.

Keep SHVI_MODEL_LOOKUP_TRACE=0 when enabling this hook: the external observer
hooks the same function. A conflict refuses installation, rather than stacking
unverified hooks. Failed profile/hash checks leave the title untouched.

An installed module is pinned for process lifetime. Disabling observation or
aliasing changes an atomic mode and keeps forwarding alive. Never unload the
module, remove the hook, or uninitialize shared MinHook during a live run.
Successful attach is not visual qualification. set_mode cannot retroactively
rebuild actors whose appearance has already been assembled.

tools/appearance_build.py builds production code and an authored synthetic
function test. It runs actual MinHook against that test, not the game. The test
checks coherent return/index substitution, nullable outputs, full key widths,
LastError, full request flags, missing-target fallback, caller scoping,
mid-request mode changes, bounded concurrent events,
invalid PE/profile/hash rejection and original restoration after test callers
join. Build artifacts and receipts must stay outside the repository.

Measured request-path correction (private disassembly is not shipped): the
REQUEST_MODEL wrapper calls a small request wrapper, which tail-jumps to the
424-byte request function. That function resolves model info then separately
uses its ORIGINAL input key to build the streaming request. The outer native's
last tail-jump is lock release, not streaming. This is why aliasing only the
lookup would be inconsistent, and why both entrypoints are fingerprinted.

Read-only appearance graph probe

tools/appearance_live_probe.py accepts --state <isolated run/state.json> and
--out <private cache/report.json>. It binds the PID to the exact process image
and creation FILETIME, opens QUERY_INFORMATION|VM_READ only, and validates the
mapped title PE profile and four unchanged function tails against the complete
original title SHA-256. It finds the prepared image through module enumeration
or this run's explicit mapping log; neither route bypasses byte validation.

The probe follows measured compiled-preset arrays, included kit/state pairs,
leaf-kit parents and category/tag metadata. Total bytes, calls, groups, indices,
nodes, depth and per-array lengths are bounded. Changed root pointers or bucket
headers reject the snapshot. This is not an atomic game pause, and no result
proves visual identity. Reports must stay in D:/XValkyrie-cache/ProjectMandy.
Optional --catalogue-key <u32> checks the measured catalogue resource index
without acquiring a handle or requesting/streaming anything. This distinguishes
available catalogue assets from the compiled definitions currently registered.
Optional --model-key <u64> inspects the raw model registry, mode0 exclusions,
resident index, stored full key and measured type bits, independently of alias
hooks. --find-model-name <u32> opts into a resident type6 pool census (at most
65536 slots and100000 read calls), useful when the expected full key is absent.
That census cannot find unloaded or composite models. It validates pool headers,
occupancy and pointer tables before/after, and rechecks each matching identity.
The synthetic Python test exercises graph recursion, cycles, invalid pointers,
index/name mismatch, budgets, index mutation, catalogue collisions/cycles and
root mutation, raw model filters/types and resident name census without game data.

Live qualification found that a stored Mandy model key can coexist with Lucia's
appearance. Therefore registry aliasing alone is insufficient, and the UI must
not describe a token match as a complete Mandy face/body/hair replacement.
Early global aliasing can also interfere with model registration: one observed
aliased run had Mandy's type6 descriptor but no raw Lucia key or matching Lucia
ModelName among2713 resident type6 peds. Native predicates then rejected the raw
Lucia key. Start subsequent normal model-change experiments in OBSERVE mode.

Read-only script qualification

tools/appearance_script_probe.py inspects only the linked native script from a
PID/creation-bound run. Supply --sdk-source pointing at the external host's
vi_script.h instruction metadata, --handler for bounded native wrapper searches,
--window offset:bytes for a private wrapper fingerprint and --type-token for a
bounded closed-type metadata check. No external instruction table, bytecode or
decoded game code is stored in this repository. All generated reports must stay
in the private cache. Changed program headers or code reject the snapshot.

The current experiment prepares a model/outfit appearance asynchronously, pins
the returned Task, checks its actual closed type and completed result, and uses
the game's separate packed-descriptor readiness/apply/release natives. Its
purpose is to exercise the real appearance loader without changing Lucia's
logical persona. A successful call is not visual acceptance or wardrobe proof.
The appearance graph probe can independently check which Mandy presets and kits
became registered after that preparation. The original synthetic decoder tests
check bounds, external metadata rejection and operand decoding without SDK or
title bytes. tools/appearance_vm_cases.py supports bounded private inspection
when an instruction's stack semantics need independent validation.
