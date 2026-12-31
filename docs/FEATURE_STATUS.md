# Feature status

This is an experimental single-player trainer with one supported LARP/ScriptHook
adapter. Menu, hotkeys and typed automation share the same action model.
Evidence is specific to the operation and build tested.

| Area | Implemented behavior | Evidence and limits |
| --- | --- | --- |
| Mandy / Vicki | Lucia appearance tools, clothing preservation, selected-look persistence | Mandy has bounded face/body/hair evidence. Vicki shares a guarded route. All scenes, rigs, costumes, clones and reloads are not qualified. |
| Animals / models | Search, taxonomy/families, variants, favorites and actor/control handoff | Selected animals, including raccoon and eagle, have user-observed gameplay evidence. Movement, attacks, flight, swimming and story continuity remain model-specific. |
| Model safety | Local rejection reasons checked before player/World spawning | Known failures remain accounted for under Advanced â†’ Unavailable models. No species-wide/name-pattern ban. Unknown compatibility is experimental. |
| Powers | Grab, adjust distance, pull, release, throw, blast, slam, lightning and reticle travel | Targeting depends on streamed collision. Water and distant objects can refuse selection. |
| Movement | Super jump, air dash, Neo flight, hover, climb, boost and landing, plus free camera and noclip | In-game flight observed. Pose, collision and landing can vary. |
| Wardrobe | Highlight preview, keep or cancel, clear a slot, choose a preset, save and load eight looks, costumes | Live outfit changes observed. Some combinations clip, especially accessories. |
| Character behavior | Wanted level, heat, transfer, police ignore, aggression, one to five stars, off duty, restore roles, crowd presets | NPC stars and role restoration observed. Police response, arrests and responder infighting remain inconsistent. |
| Body and money | Shape sliders and resets, cash and bank controls with custom amounts | Not every body supports the same adjustments. Back up before testing save edits. |
| Weapons / armor | Category/search browsing, selected grant/equip/ammo/armor actions | Selected transaction/readback evidence. Exhaustive equip/fire/carry/absorption and persistence are not established. |
| Vehicles | Browse by class, spawn a vehicle, get in, repair it, wash it, stop it, flip it upright, boost or hop | Tested a selection of models. Persistent garage storage is unverified. |
| Teleport | Waypoint/coordinates, remembered places and collision/freeze cleanup | Particular travel/thaw outcomes passed. Interior, mission and collision constraints remain. |
| Health / resources | Refill, invincibility, stamina, reserve ammo and no reload | Separate supported controls default off. Setters/readbacks do not qualify sustained consumption or every actor. |
| World | Time, qualified weather and population controls | Story scripts may override results. |
| SaveGarage import | Detect local exports, stage decoded JSAV/plain ASAV against a template, back up/install one slot | Companion size-mirror repair is covered by crash evidence and synthetic checks. Cross-build script/schema compatibility and arbitrary imported-save gameplay need actual reload acceptance. No save ships. |
| Creator SDK alpha | Versioned Python actions, correlated receipts, scoped permissions, game-free simulator, declarative packages and launcher demo | Simulator checks passed. Each session reports its own live support. No general-purpose scripting VM or native scene editor. |
| Automation / host | Process-specific menu requests, ScriptHook ABI and LARP startup and input adapters | No unrestricted native execution or full external engine in the source export. The new creator SDK is an explicitly scoped alpha. Setup downloads pinned licensed definitions and verifies local handler identities. The trainer still checks the current game process and character. |

## Interpreting results

A model entry is metadata, not gameplay authority. A native return is not proof
of visible effect. Appearance is not proof of story continuity. Generic model
transformation creates an actor and hands off control. Descriptor-hash diagnostics
alone do not establish mission progress, protagonist identity or police response.

The latest targeting code shares range limits, services pending queries separately
from expensive preview work, keeps bounded occlusion-tested rays and reports
failure stages. See [targeting](TELEKINESIS_TARGETING.md). Versioned private
indexes preserve unresolved names/mappings explicitly. No all-items success,
universal replacement, full mission/game-mode SDK, persistent flight or voice
replacement is claimed.

## Original work and foundations

The team built appearance recovery, trainer actions, catalog management,
input and physics controls, model browsing, SaveGarage import and repair,
and the launcher integration.
ScriptHook, LARP/runtime UI, forge9 and SixNG adaptations retain credits/licenses
in [NOTICE.txt](../NOTICE.txt). Runtime FPS gains are not unique trainer inventions.
There is no hardware-independent FPS guarantee.

A binary release must identify its compiled components and actual checks. Source,
CPU checks and older gameplay observations do not qualify a later executable.
