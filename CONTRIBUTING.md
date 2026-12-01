# Contributing to Project Mandy

Project Mandy is an experimental, independent addon framework. Contributions
should keep the trainer and its typed host boundary separate from renderer,
shader and performance development in Victory/XValkyrie.

## Scope

The current priorities are Mandy appearance while preserving the logical player
and explicit wardrobe choices, followed by useful trainer controls and save
inspection/editing. Intro/cutscene clones, arbitrary rigs, character switches and
disk persistence need their own evidence. Do not mark them supported based on a
successful native call, catalogue entry, compilation or synthetic test.

## Code and evidence

Nonprogrammers can improve setup text, suggest clearer menu labels, describe a
creative workflow or report a small repeatable problem. Useful feedback does not
require a game-data upload or a full diagnostic folder.

- Use small changes with a concrete trigger and expected result.
- Preserve process/title fingerprint checks, actor binding, typed argument
  contracts, async result correlation and resource/Task cleanup.
- Separate discovery, ownership, compatibility, native readback and visual proof.
- Add focused synthetic checks for meaningful state/transport changes. Do not
  turn game assets or captured runtime data into fixtures.
- For a gameplay fix, state the tested source revision, title profile, scene,
  action, actual outcome and limitations. Avoid unsupported universal claims.
- Keep existing action IDs usable when simplifying visible menu labels.

The source preview does not provide a stable Lua/plugin SDK. Extend the existing
typed interfaces and development command protocol; discuss larger interface
changes before adding another runtime.

## Files that do not belong here

Do not submit game executables, archives, extracted assets, saves, audio, voice
datasets/models, native-binding catalogues, recovered text dictionaries,
decompilation or private runtime logs. Keep these local and outside
the source tree. Issues and discussions should contain sanitized steps and a
small explanation; do not upload a whole runtime folder or private profile.

Ordinary SFW UI screenshots are welcome in bug reports when useful. Crop
personal details. Screenshots and promotional media stay outside source packages.

ScriptHook and its sample/core implementation are external dependencies. Do not
copy them into this project. Retain all relevant notices for permitted external
dependencies, including the GPL save-engine lineage and MinHook where used.

## Builds and source packages

Read [developer setup](docs/GETTING_STARTED.md). Some current build/launch helpers
still depend on local paths and qualification inputs; this is not a turnkey
installer. Build artifacts stay outside source. Do not build/reload a host or run
GPU/preload tests while an owned game session is alive.

The source-only archive tool packages an explicit tracked manifest and checksums;
it refuses runtime payloads. Commit the reviewed source snapshot before packaging.
Keep Git history and public release decisions with the project maintainer.

Contributed authored source is distributed under this project's GPL-3.0-or-later
terms. Preserve [LICENSE](LICENSE), [NOTICE.txt](NOTICE.txt) and dependency notices.
