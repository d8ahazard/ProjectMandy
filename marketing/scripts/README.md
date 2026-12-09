# Repeatable demo recipes

These original Python helpers drive the trainer's existing **typed menu transport**. They are not a general scripting VM, native-call console, or public game scripting engine. Runtime catalogues and game data are not included.

Python 3.10+ and a configured, qualified Project Mandy session are required. Supply that session's immutable state file; the helper never selects `latest.json` implicitly.

```powershell
# Preview the plan. Dry-run is the default and sends no requests.
python marketing/scripts/demo_session.py photo --state <private-run>/state.json

# Explicit execution; exact names come from this run's catalogue.
python marketing/scripts/demo_session.py mandywardrobe --state <private-run>/state.json --garment "<exact loaded garment name>" --execute
python marketing/scripts/demo_session.py ride --state <private-run>/state.json --vehicle "<exact runtime vehicle name>" --execute
python marketing/scripts/demo_session.py loadout --state <private-run>/state.json --weapon "<exact owned weapon name>" --ammo 100 --execute
python marketing/scripts/demo_session.py photo --state <private-run>/state.json --execute
```

Names are matched exactly, ignoring case. A missing or ambiguous name refuses execution. `--garment-key` plus `--garment-state`, `--vehicle-key`, and `--weapon-key` can select exact runtime identifiers without baking an index or game catalogue into a recipe. Vehicle keys retain all 64 bits. A display name is not proof of ownership, availability, fit, or a particular clothing color.

`mandywardrobe` requires the desired **Full Catalog** page to have finished loading in the trainer before execution. It freezes the exact name/key/state and checks the actual selected UI row and backend preview capability. It does not silently refresh a different page, infer an Owned mapping, or pick the first matching variant. It applies Mandy while retaining clothing, waits for a new verified persistence revision, then wears the frozen garment once.

`ride` spawns the explicitly selected vehicle once, waits for its correlated completion, then requests entry into that spawned vehicle. Use an operator-confirmed clear outdoor location and a previously qualified model. The helper does not teleport, position the actor, or guess a spawn destination.

`loadout` equips an **already owned** explicitly selected weapon and sets its selected ammo target through the qualified readback workflow. It does not give items, remove weapons, perform Swap, or claim every catalogue entry works.

`photo` checks the chosen Mandy selection is verified and closes the trainer. All recipes leave framing and native screenshot capture to the operator. They send no camera keys or capture requests.

## Request and failure behavior

Use one operator/client at a time and leave the game controls alone during a recipe. The helper's private lock prevents concurrent helper sessions; it does not lock out physical input or other clients. It checks the state bytes, executable SHA-256, PID, creation time, and image path. Each menu invocation also uses the existing owned-session checks. The engine still revalidates actual actor/native authority before mutations.

The helper submits each action once. A delayed reply is followed using its exact control ID and gameplay job ID; older receipts cannot complete it. **Exit code 2 means pending, not permission to retry.** Inspect the original run receipts and wait for cleanup. Exit code 1 means refusal/failure. No automatic retry, guessed rollback, or resource-release claim is made.

Execution writes a receipt under the private run's `demo-sessions/` directory, including successful steps preceding any failure. Dry-run writes no receipt or transport request. Keep runtime receipts, executable files, catalogues, saves, screenshots, and game assets outside the source repository.

## Validation scope

Twenty-two synthetic tests exercise asynchronous completion, stale/failing receipts, ambiguity, process drift, selection changes, and dry-run behavior. Supervised live execution passed `photo` and `loadout` (owned Girardi ES9 plus selected-ammo readback). `mandywardrobe` safely refused a redundant Mandy capture before applying; its separately frozen named-garment wear substep passed. Do not describe that complete recipe as live-passed. The new helper's `ride` recipe remains unexecuted; earlier vehicle spawn/entry evidence is separate.

Existing live proof covers the qualified active-player Mandy/clothing workflow, selected weapons, and two vehicle models. Scene/cutscene clones, arbitrary physical models, every catalogue variant, game restarts, and a natural story-writer restoration regression are not globally verified. These recipes do not expand those boundaries.

Run the CPU-only suite with:

```powershell
python -B -m unittest discover -s tests -p test_demo_session.py
```

## Plain screenshot captions

`caption_capture.py` requires Pillow and adds a small 32-pixel footer to an actual local capture. It preserves every source pixel, leaves the raw file separate, and reports input/output SHA-256 hashes. It never publishes anything. Use short descriptions such as `Weapons & Armor` or `Pistol equipped`, without slogans or claims not demonstrated by the image.

```powershell
python marketing/scripts/caption_capture.py <actual-capture.png> <local-export.png> --label "Weapons & Armor"
```
