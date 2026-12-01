<img src="assets/project-mandy-mark.svg" width="80" height="80" alt="Project Mandy mark">

# Project Mandy

**Make GTA VI Yours.**

[Source preview v0.1.0-preview.1](https://github.com/d8ahazard/ProjectMandy/releases/tag/v0.1.0-preview.1) · [Demo recipes](marketing/scripts/README.md) · [Contribute](CONTRIBUTING.md)

Start with a trainer. Build something of your own. Project Mandy is a starting
point for community scripts, character customization, sandbox experiments and new
mod tools. Its original code stays separate from the game, and renderer/FPS work
stays in Victory/XValkyrie.

**This is a developer source preview. It is not a ready-to-run public game mod or
a completed Phase 1 release.** You supply a compatible host, the separately
installed ScriptHook runtime, your own supported game installation and private
runtime metadata. No game files, saves, recovered catalogues, audio, native-binding
tables or third-party runtime binaries are included.

## What works, and where

| Area | Current evidence and limits |
| --- | --- |
| Mandy appearance | Mandy's face, hair and body appearance have replaced the active logical Lucia in bounded apartment/exterior tests. A clothing-preserving route and selection lock have passed specific wardrobe and short-travel checks. Intro, mission cutscenes, clones, character switches and save/reload coverage are incomplete. |
| Wardrobe | Scene, Owned and Catalog browsing; selected Wear, Clear and Restore operations have live passes. Registration and readable names do not establish ownership or fit. Hair and identity categories stay protected from generic clothing controls. |
| Weapons and armor | Selected weapon equip/ammo and armor-value checks have passed. A historical Give all traversal confirmed 42 new inventory entries plus 10 already owned; 116 registered entries remained unconfirmed. Inventory confirmation is not firing, carrying or persistence proof. |
| Vehicles | Registered-model browsing; two vehicle models passed spawn and driver/rider-entry checks. Every model and persistent ownership remain unverified. |
| Travel | Waypoint and coordinate relocation, physical thaw recovery and bounded walking checks have passed. One earlier outfit-reset waypoint regression still needs an exact reproduction. |
| Saves | Inspection, comparison and staged edits to private copies. Actual edited-save persistence and general save/load acceptance remain unqualified. |

Private test metadata currently names 114 registered weapon entries, including
48 of 52 historically inventory-confirmed entries, plus 4,465 clothing names and
34 armor variants across 14 keys. These recovered text/catalogue files are not
distributed. A fresh checkout does not contain those lists, and missing labels
must remain visibly unresolved rather than guessed.

See [known issues](docs/KNOWN_ISSUES.md), [compatibility](docs/compatibility.txt), the [coverage record](docs/mod-set-coverage.json)
and the [Phase 1 scene checklist](docs/phase1-coverage.json). Those records describe
bounded tests, not a percentage of the whole game.

## Getting started

Read [the developer setup guide](docs/GETTING_STARTED.md) before building or
launching. The current launcher consumes a locally qualified runtime profile and
checkpoint receipts; it cannot configure a new machine from this repository alone.
Some development helpers still contain machine-specific defaults.

The qualified host route is Victory's mapped-title DLL notification interface.
An XValkyrie adapter is supplied as source, but its live runtime compatibility is
not yet established. The measured title profile is build/timestamp `1794606036`;
another executable revision needs separate measurement and qualification.

## In-game controls

| Key | Action |
| --- | --- |
| F4 | Open or close Project Mandy |
| Up / Down, or numpad 8 / 2 | Select a row |
| Left / Right, or numpad 4 / 6 | Adjust a selection |
| Enter, or numpad 5 | Activate |
| Backspace / Esc, or numpad 0 | Back |

The main sections are Character, Wardrobe, Player, Weapons & Armor, Vehicles,
Teleport, World and Tools. Place a waypoint through the game's map, close the map, then use the
trainer's waypoint action. Numeric selections take effect through an explicit
action. F4 input capture suppresses the tested game movement, wheel and pause
inputs while the menu is open. Avoid loading another F4 trainer alongside it.

## Automation and extensions

The existing development interface is `tools/menu.py`: identity-bound menu
requests, status and correlated asynchronous results. It is useful for scripted
test sequences, but is not yet a stable general-purpose mod SDK. For example,
with your own qualified session state:

```powershell
python tools/menu.py status --state <private-session-state.json>
python tools/menu.py open --state <private-session-state.json>
python tools/menu.py page wardrobe --state <private-session-state.json>
python tools/menu.py close --state <private-session-state.json>
```

The [save worker](docs/save_worker.txt) accepts documented JSONL requests for
inspection and staged edits. There is no bundled Lua engine or arbitrary
user-script hot loader. Keep extensions behind the existing typed controls,
qualification checks and cleanup ownership.

Four [example recipes](marketing/scripts/demo_session.py) build on the existing
typed menu interface: `mandywardrobe`, `ride`, `loadout` and `photo`. They default
to a dry run; `--execute` explicitly requests their supported menu operations in
your exact qualified session. They do not provide a free camera or capture an
image. Use `--help` for the required explicit item selections.

```powershell
python marketing/scripts/demo_session.py photo --state <private-session-state.json>
```

## Source preview archive

From a committed source checkout, create an archive outside the repository:

```powershell
python tools/package_source.py --source-root . --output-dir ..\ProjectMandy-source --name ProjectMandy-0.1.0-source-preview
```

This packages an explicit Git-tracked source manifest, license/notice files and
checksums. It rejects runtime payloads and does not require a game, a runtime
profile, private catalogues or a compiled addon. The existing `tools/package.py`
is a separate development-only binary packager tied to local runtime setup.

## Contributing and licensing

See [CONTRIBUTING.md](CONTRIBUTING.md). Small, measured fixes and reproducible
reports are welcome. Keep game assets, runtime bindings, decompilation, saves,
recovered text, private logs and voice material outside this repository and issue
attachments. Synthetic fixtures are preferred for automated tests.

Ordinary SFW UI screenshots are welcome in bug reports when they explain a
problem; crop personal details and keep private runtime files out of attachments.
Screenshots and promotional media are not source-package payloads.

You do not need to program to help: suggest a clearer menu label, describe a
creative workflow, improve setup instructions or report a repeatable problem.
The [community ideas](marketing/COMMUNITY_IDEAS.md) describe possible future
demonstrations; they are not completed tests or scheduled public posts.

Authored Project Mandy source is GPL-3.0-or-later; see [LICENSE](LICENSE) and
[NOTICE.txt](NOTICE.txt). External dependencies retain their own terms. ScriptHook
remains separately installed and is not redistributed here. The optional save
adapter uses the pinned external Story Workbench/Save Garage lineage with its
license and attribution retained. This is an independent, unofficial project,
not a game publisher's product or an official release of the listed dependencies.

Phase 1 targets complete Mandy appearance in most representative tested scenes
and a useful trainer. Phase 2 may add the user's local AudioLab voice workflow;
no recordings, voice datasets or trained voice assets ship with this preview.
