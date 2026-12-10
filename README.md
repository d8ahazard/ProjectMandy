![ProjectMandy — Make it yours](assets/projectmandy-banner.png)

# ProjectMandy 1.3.0-r5

**Make it yours.** A single-player trainer, launcher and experimental creator SDK for building and sharing your own tools.

[Download the portable](https://github.com/d8ahazard/ProjectMandy/releases/tag/v1.3.0-r5) | [Feature status](docs/FEATURE_STATUS.md) | [Known issues](docs/KNOWN_ISSUES.md) | [Contribute](CONTRIBUTING.md)

## Download and play

1. Extract the portable ZIP. Keep **ProjectMandy.exe** beside **Data**.
2. Open ProjectMandy.exe and choose your own supported game installation.
3. Pick the recommended settings and click **Launch**. **Preload** also prepares and keeps the same game window open.

No CMD launcher or separate Python installation is needed. Public builds use the normal game menus; automatic A-button/player-selection input is disabled, and developer test pages are hidden. The LARP backend and trainer are included. This ProjectMandy revision targets the **LARP v1.3.0** backend. The product revision and SDK version are recorded separately from that backend baseline.

The in-game loading sequence is **Pipelines → Catalog preparation → Gameplay**. Catalog preparation has its own progress display. Normal gameplay and trainer shortcuts remain held until the trainer has installed its catalogs and the launcher has verified their counts. The same game window continues into play.

This revision integrates upstream fixes through `491a9eb2141b`, including NVIDIA sun-shadow sampling and mesh-shader root-data repairs. Changed shader translations need fresh cache entries; first preparation can take tens of minutes. Keep the cache; subsequent starts reuse compatible results. Performance depends on hardware, settings and scene. There is no promised native FPS.

## Requirements

- Windows 10/11 x64, a Direct3D 12-capable GPU and a supported local installation. The current adapter validates one executable profile; other titles and builds are not automatically compatible.
- Enough RAM, VRAM and free disk space for that installation and its generated shader/pipeline caches. There is no verified universal minimum or guaranteed FPS.
- Internet for the first pinned, licensed native-metadata download. A validated cached copy can be reused.
- Your own installation and saves. Neither is supplied. Back up saves before experimenting with model changes or imports.

## Things to try

- **Telekinesis:** equip powers, grab NPCs/vehicles/objects, adjust distance, pull, throw, drop and send a bounded force blast. Grab reach is capped at 500 m and still depends on streamed collision. Walls block targeting; water surfaces are excluded from grab rays.
- **Models and animals:** restored the named actor-switch binding used by animal replacement. Mandy/Vicki appearance options for Lucia, searchable playable models, animal families and favorites. Model behavior varies; some forms lack compatible attacks or animations. Known incompatible models remain unavailable with reasons.
- **Vehicles:** spawn available models, enter them, repair, upright, stop, boost and hop. Vehicle ownership and persistence are separate from spawning.
- **Wardrobe and loadout:** categorized clothing, verified variants, clear/restore, weapon selection, ammunition and armor tools. Metadata presence does not prove physical fit or equip compatibility.
- **Character and world:** health, invincibility, stamina/ammo controls, wanted level, time, supported weather controls, super jump, air dash and camera/movement tools.
- **Travel:** map-waypoint and coordinate travel, remembered places and cleanup of owned freeze/focus state.
- **SaveGarage:** discover and import supported decoded exports with staging and backups. Your saves stay local; general story-progress editing and Xbox cloud access are not promised.

F4 opens/closes the standalone menu. F2 equips/holsters telekinesis; O grabs/drops, U throws/blasts, N pulls and Page Up/Down adjusts distance. Controller mappings and contextual hints appear in the trainer. One shared action model backs menu, hotkeys and typed automation.

Read the feature matrix for tested versus experimental behavior. A successful native call, catalog entry or compiler check is not proof that every scenario works. Animal handoff is not a guarantee of preserved story identity, wanted behavior or mission compatibility. This is for single-player use.

## Menu and controls

**Character · Wardrobe · Weapons & Armor · Vehicles · Teleport · World · Tools.** Ordinary actions are grouped first; diagnostics and research controls stay under Advanced. The native Settings-page experiment has been retired: F4 is the trainer.

| Key | Action |
| --- | --- |
| F1 | No fixed ProjectMandy shortcut in this build |
| F2 | Equip or holster powers |
| F3 / F9 | Cycle performance panel: hidden, compact, detailed; includes native FPS and measured FG output |
| F4 | Open or close the standalone trainer |
| F5 | Toggle the keyboard/mouse on-foot input override; useful when automatic driving controls misdetect your state |
| F6 | Release or capture the mouse cursor |
| F7 | Toggle first-person view on the supported executable profile |
| F8 | Cycle vehicle-camera auto-centering: automatic, off, on; requires the active vehicle-camera hook |
| F10 | Open or close backend graphics/performance/controls settings; this is separate from the F4 trainer |
| F11 / F12 | No fixed ProjectMandy shortcuts in this build |
| Arrow keys | Navigate or adjust a selection |
| Enter | Select or apply |
| Backspace / Escape | Back or close |
| O / U / N | Grab/drop · throw/blast · pull |
| Page Up / Page Down | Adjust held-target distance |

F5/F6/F8 are keyboard/mouse backend controls, not cheats. Custom key bindings and other software can override keys. Diagnostic developer builds may repurpose F7/F8 for capture/recording; the portable is the ordinary release build.

Use the current contextual hints for controller bindings and model-specific actions. Some animals do not support normal human controls. A blocked or pending operation is reported rather than silently repeated.

## Preparation and troubleshooting

Preload prepares shader/pipeline caches and installation metadata as separate reported stages. Catalog preparation reports the current archive and actual available counts, with an elapsed-time heartbeat when a total is unknown. Ordinary setup uses metadata-first preparation and the supervised registry helper; complete deep archive traversal is reserved for explicit audits. Deferred/unresolved coverage is reported rather than labeled complete. Launch reuses valid results; menu opening does not scan archives. First-time compilation can be lengthy, and newly encountered pipelines may still require compilation. Preserve compatible caches rather than clearing them after every run.

If setup fails, use the launcher's reported log/error and [known issues](docs/KNOWN_ISSUES.md). Missing local definitions, unsupported executable identities and unresolved item mappings need their actual dependency resolved. Do not download somebody else's private binding tables or overwrite saves to bypass an error. Native and measured frame-generation output are distinct; requested 2× generation is not a measured FPS claim.

## How setup gets its information

**Small name/hash mapping tables are bundled for the supported executable.** They supply clothing base names, model identifiers and vehicle names when installation metadata lacks readable strings. These tables contain display metadata, not textures, meshes, audio, saves, process addresses or native-binding authority. No game executable, private profiles or warm pipeline cache are bundled. Preparation combines these mappings with the user's installation and registered runtime metadata to create local indexes. Those indexes, settings, caches and logs normally live under `%LOCALAPPDATA%/ProjectMandy`; the storage root can be changed.

Not all information is discovered live. Bundled mappings are versioned display inputs; preparation validates their installation identity and combines them with observed definitions before ordinary browsing. Session checks establish current actor/process eligibility. A base garment name does not identify a color variant, establish ownership or prove physical fit. Unresolved names or mappings remain explicit rather than being invented.

The portable's prepared preview observes streamed appearance definitions one record at a time, checking each record and its metadata before retaining it. It does not claim one simultaneous, complete registry snapshot. Changed rows and unresolved relationships remain unavailable; browsing metadata never grants permission to apply an item. Strict installation audits still require a consistent whole generation.

ScriptHook VI provides the host ABI and native-call foundation. Setup fetches its pinned, **CC-BY-4.0 licensed NativeDB definitions**, retains attribution, and verifies handler identities against the local executable before staging them. These are external interoperability definitions, not a claim that we independently recovered every native or derive every semantic name from the game at runtime. Process-bound gameplay qualification remains separate.

SaveGarage integration covers local exported saves; it does not ship someone else's save or connect to an Xbox account. The optional deeper save editor has its own dependency and qualification limits.

## Release contents and source

The portable has **one entry point, ProjectMandy.exe, beside Data/**. Its backend, addon, private Python runtime, component notices, versions and hashes are included. Mutable data defaults to `%LOCALAPPDATA%/ProjectMandy`; `PROJECTMANDY_DATA_DIR` selects another single storage root.

The release includes a framework source ZIP and a matching runtime/core corresponding-source ZIP, plus checksums. This repository is the reviewed framework snapshot, not our private development history or generated user data. Source-only users build the components listed in the [build guide](docs/GETTING_STARTED.md); they still need compatible external dependencies.

The public portable uses translated shaders without the private replacement pack. That is an explicit packaging choice; performance and visual parity with development configurations are not promised. See the [shader policy](docs/TRANSLATED_SHADER_POLICY.md).

## Creator preview: Mandy SDK 0.1.0

Build against typed, versioned actions instead of copying trainer internals. The preview includes a Python client, correlated operation receipts, scoped permissions, a game-free simulator and an inert declarative package format. Packages install disabled and require explicit permission approval before a run. Pending actions are observed by their original ID, never automatically repeated.

Start with the [creator quickstart](docs/sdk/CREATOR_QUICKSTART.md), [API reference](sdk/API_REFERENCE.md) and [original starter recipe](examples/creator-starter/README.md). The starter runs without game files and demonstrates a synthetic panel, catalog, scene, events and ownership cleanup. It is a simulator example, not a screenshot or claim of live scene editing.

The live adapter is deliberately smaller than the simulator. Its capability report identifies what the connected process actually supports; simulator-only capabilities remain unavailable. This is an alpha API, not a general-purpose Lua runtime or completed mission editor.

## License and source

ProjectMandy maintains its own launcher, trainer/action architecture, ownership cleanup, preparation tools and creator SDK. Required attribution and component provenance are retained in [NOTICE.txt](NOTICE.txt) and the release notices. The companion corresponding-source archive covers the modified backend and bundled GPL components. We do not claim third-party work as our invention or imply endorsement.

Authored ProjectMandy code is GPL-3.0-or-later. Third-party components retain their terms, including separately licensed GPU/system runtimes. Build-specific interoperability identifiers remain code contracts; this is not a universal or clean-room implementation.

## Build and extend

The [self-hosted website](site/README.md) includes a ready-to-build static page and
Nginx Proxy Manager deployment guide for projectMandy.com. Hosting uses no game
files, accounts, analytics or application backend.

[Setup/build guide](docs/GETTING_STARTED.md) | [Public packaging](docs/PUBLIC_PORTABLE_PACKAGE.md) | [Native setup](docs/NATIVE_BINDING_PREPARATION.md) | [Typed demos](marketing/scripts/README.md)

Contribute clearer names and controls, original scripts, adapter work, bug fixes or reproducible reports. Nonprogrammers can help with documentation and creative ideas. Please exclude game files, native/catalog dumps, private logs and saves from public issues.
