# Feature status

This is an experimental single-player trainer with one supported LARP/ScriptHook
adapter. Menu, hotkeys and typed automation share the same action model.
Evidence is specific to the operation and build tested.

| Area | Implemented behavior | Evidence and limits |
| --- | --- | --- |
| Mandy / Vicki | Lucia appearance tools, clothing preservation, selected-look persistence | Mandy has bounded face/body/hair evidence. Vicki shares a guarded route. All scenes, rigs, costumes, clones and reloads are not qualified. |
| Animals / models | Search, taxonomy/families, variants, favorites and actor/control handoff | Selected animals, including raccoon and eagle, have user-observed gameplay evidence. Movement, attacks, flight, swimming and story continuity remain model-specific. |
| Model safety | Local rejection reasons checked before player/World spawning | Known failures remain accounted for under Advanced â†’ Unavailable models. No species-wide/name-pattern ban. Unknown compatibility is experimental. |
| Telekinesis | Grab, distance, pull, drop, mass-scaled throw, bounded force blast | Selected visible effects have bounded evidence. Latest asynchronous/range repairs need matching live acceptance. Waterborne boats/all object classes are not blanket-qualified. |
| Movement | Super jump, air dash, bounded air steering, separate free camera/no-clip | CPU/native contracts exist. Physical trajectory/input varies; no general hover/Superman mode. |
| Wardrobe | Category/family/variant browsing, apply, clear, undo and restore | Selected operations/recovery have bounded evidence. All-item naming, fit and in-game ownership remain incomplete. |
| Weapons / armor | Category/search browsing, selected grant/equip/ammo/armor actions | Selected transaction/readback evidence. Exhaustive equip/fire/carry/absorption and persistence are not established. |
| Vehicles | Named classes, selected spawn/entry; driver repair, wash, stop, upright, boost and hop | Representative evidence; all-model behavior and persistent garages unqualified. |
| Teleport | Waypoint/coordinates, remembered places and collision/freeze cleanup | Particular travel/thaw outcomes passed. Interior, mission and collision constraints remain. |
| Health / resources | Refill, invincibility, stamina, reserve ammo and no reload | Separate supported controls default off. Setters/readbacks do not qualify sustained consumption or every actor. |
| World | Time, qualified weather and population controls | Story scripts may override results. |
| SaveGarage import | Detect local exports, stage decoded JSAV/plain ASAV against a template, back up/install one slot | Companion size-mirror repair is covered by crash evidence and synthetic checks. Cross-build script/schema compatibility and arbitrary imported-save gameplay need actual reload acceptance. No save ships. |
| Creator SDK alpha | Versioned Python actions, correlated receipts, scoped permissions, game-free simulator, declarative packages and launcher demo | Synthetic conformance and lifecycle checks; live adapter support is separately reported per session. No general-purpose scripting VM or native scene editor. |
| Automation / host | Correlated process-bound menu requests; ScriptHook ABI and original LARP startup/input adapters | No unrestricted native execution or full external engine in the source export. The new creator SDK is an explicitly scoped alpha. Setup downloads pinned licensed definitions and verifies local handler identities; process/actor qualification remains required. |

## Interpreting results

A model entry is metadata, not gameplay authority. A native return is not proof
of visible effect; appearance is not proof of story continuity. Generic model
transformation creates an actor and hands off control. Descriptor-hash diagnostics
alone do not establish mission progress, protagonist identity or police response.

The latest targeting code shares range limits, services pending queries separately
from expensive preview work, keeps bounded occlusion-tested rays and reports
failure stages. See [targeting](TELEKINESIS_TARGETING.md). Versioned private
indexes preserve unresolved names/mappings explicitly. No all-items success,
universal replacement, full mission/game-mode SDK, persistent flight or voice
replacement is claimed.

## Original work and foundations

Original work includes appearance/composition recovery; correlated trainer
operations; local catalog lifecycle; input/physics ownership; model browsing and
rejection handling; SaveGarage import/container repair; and launcher integration.
ScriptHook, LARP/runtime UI, forge9 and SixNG adaptations retain credits/licenses
in [NOTICE.txt](../NOTICE.txt). Runtime FPS gains are not unique trainer inventions.
There is no hardware-independent FPS guarantee.

A binary release must identify its compiled components and actual checks. Source,
CPU checks and older gameplay observations do not qualify a later executable.
