# Trainer menu organization

The standalone F4 menu uses one action model. This presentation change keeps
existing typed action IDs, capability checks, pending-operation ownership and
model-switch behavior. It does not add a second trainer or a new model swap.

## Primary sections

| Section | Everyday controls | Details and research |
| --- | --- | --- |
| Character | Models & animals first; Health & stamina; Movement & powers; Wanted level | Appearance, player-model, body, reference, lookup and NPC wardrobe laboratories under Advanced |
| Wardrobe | Clear by actual category; restore outfit; undo; alphabetized garment categories and choices | Coverage, cancellation, protection and unavailable ownership controls under Advanced |
| Weapons & Armor | Search; category lists; body armor; ammunition and equipment controls | Inventory details, manual grants, unidentified entries and audit qualification under Advanced |
| Vehicles | Search and category lists; current-vehicle repair, wash, jump, doors, lights and driving | Speed and power together; experimental gravity separate; spawn transaction details under Advanced |
| Teleport | Waypoint, saved places, remember/return, cancel and unfreeze | Explicit coordinates and disabled casino research under Advanced |
| World | Time of day, weather, game speed, population | Raw entity spawning and clock inspection under Advanced |
| Tools | Save tools, controls/options, About | Diagnostics, benchmark tools, grouped live tests, progress research and unavailable built-in cheats under Advanced |

Models & animals starts with Animals & NPCs, then the Lucia-specific Mandy/Vicki
appearance picker and Keep selected look. Animals retains its prepared taxonomy,
family variants, favorites and searchable human models. Unidentified models stay
under the model browser's Advanced route. Mandy/Vicki still require logical Lucia;
physical model selection has its existing separate capability checks. A logical
player handoff refreshes the Models submenu itself, hides Lucia-only controls
for Jason and returns an open Lucia picker to its valid Models parent. Generic
model restoration remains available.

No section heading is a selectable fake action: headings are actual subpages.
Workflows keep configure/apply/reset adjacent; catalog choices sort by readable
name, case-insensitively. Existing model family/variant taxonomy and action IDs
remain unchanged. Favorite suggestions include the requested common animal and
folklore labels only when such a label exists in private local metadata. No model
keys are embedded by this display preference. Menu population does not establish ownership, compatibility,
physical fit, gameplay success or a supported attack loadout.

## Checks and limits

`tests/trainer_model_tests.cpp` walks every reachable menu and submenu using only
navigation. It checks labels, unique row IDs, nonempty pages, child navigation,
Back/selection restoration, retained compatibility actions and catalog sorting.
The optional existing private-input argument additionally checks every prepared
animal model against its actual category and emits a complete private menu audit.
It invokes no gameplay action. Test reports and installation-derived inputs stay
outside the repository.

This CPU evidence does not replace a live menu/input/actor-handoff check. The
integration agent owns that acceptance and the combined addon build. This change
requires no shader or pipeline rebuild and adds no per-frame catalog scans.

## Bigfoot discovery boundary

A named mission, localized story reference or location is not a model identity.
Only a definition-to-model relationship can qualify a selectable creature entry.
Unresolved identities are not renamed based on nearby labels or similar hashes.
Private discovery evidence remains outside source control; no recovered names,
tables or generated reports are shipped by this document.
