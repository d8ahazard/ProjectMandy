![ProjectMandy — Make it yours](assets/projectmandy-banner.png)

# ProjectMandy 1.3.1-r5

**Make it yours.** A single-player trainer, launcher and experimental creator SDK for building and sharing your own tools.

[Download the installer or portable](https://github.com/d8ahazard/ProjectMandy/releases/tag/v1.3.1-r5) | [Feature status](docs/FEATURE_STATUS.md) | [Known issues](docs/KNOWN_ISSUES.md) | [Contribute](CONTRIBUTING.md)

## Download and play

1. Run the MSI installer (installs for your account only, no administrator prompt; newer MSIs update it in place), or extract the portable ZIP and keep **ProjectMandy.exe** beside **Data**. Both share the same saves and settings in `%LOCALAPPDATA%\ProjectMandy`.
2. Open ProjectMandy.exe and choose your own supported game installation.
3. Pick the recommended settings and click **Launch**. **Preload** also prepares and keeps the same game window open.

No CMD launcher or separate Python installation is needed. Public builds use the normal game menus; automatic A-button/player-selection input is disabled, and developer test pages are hidden. The LARP backend and trainer are included. This ProjectMandy revision targets the **LARP v1.3.1 plus canonical-main fixes through `938a268f`** backend. The product revision and SDK version are recorded separately from that backend baseline.

The in-game loading sequence is **Pipelines → Catalog preparation → Gameplay**. Catalog preparation has its own progress display. Normal gameplay and trainer shortcuts remain held until the trainer has installed its catalogs and the launcher has verified their counts. The same game window continues into play.

**If you already have saves, press Enter (or A) when the pipelines finish.** The game then waits at its player-selection prompt, and the screen can stay black behind the progress panel. Catalog preparation needs the game past that prompt and gives up after about three minutes; if it reports "Native catalog installation is still pending", close the game window and Preload again.

This revision integrates canonical LarpCity source through `938a268f90de2f83dafaa3cb91e18d6462a20c63`, including NVIDIA shader corrections, descriptor/upload fixes and input repairs. Changed shader translations require correct new cache entries. Compatible content-addressed pipeline blobs are retained; caches are not cleared on each launch. Performance depends on hardware, settings and scene, with no promised native FPS.

This build also carries four standalone host changes ported from [VODKA](https://github.com/skuza-oss/vodka) (GPL-3.0-or-later): the audio decoder thread registers for Windows "Pro Audio" scheduling (`LARP_AUDIO_MMCSS=0` turns it off), game threads flush denormal floats to zero as the console does (`LARP_DENORMALS=keep` turns it off), NVIDIA's mapped shader-cache files are trimmed from the working set (`LARP_DRIVER_CACHE_TRIM=0` turns it off), and the release backend is built with full link-time optimization. Their effect on frame time, audio and memory has not yet been measured here.

Release 1.3.1-r8 fixes catalog preparation, which failed after its archive scan in r6 and r7 because one Python module was missing from the package. A catalog is now built once per game version and reused by every install and storage folder: code updates no longer trigger a rescan, a failed attempt keeps its completed scan for the next try, and catalogs prepared by an earlier ProjectMandy folder on the same PC are copied instead of rebuilt. The backend, trainer and launcher are unchanged from r7.

Release 1.3.1-r7 adds standalone ports of [VODKA v0.7.4–v0.7.6](https://github.com/skuza-oss/vodka/releases/tag/v0.7.6) fixes on the same LARP base:

- **GPU host:** card-side constant copies use scoped buffer barriers, the fix behind VODKA's missing falling-rain streaks. FidelityFX is no longer called on a removed device. Released resources retire their staged descriptor views at once. Alt+Enter is disabled on every DXGI factory, and exclusive fullscreen is left again if DXGI takes it. Idle command allocators can be retired with `LARP_ALLOCATOR_RESETS`.
- **Audio:** audio workers opt out of Windows power throttling and the DSP pool follows physical cores (VODKA's 8C/16T crackle fix). `LARP_AUDIO_CORES=fast|primary` binds audio threads; `LARP_AUDIO_MMCSS=1` registers all audio threads, `0` none.
- **Streaming:** sharded memory and DirectStorage indexes, and a DirectStorage read refused for lack of system resources (error 1450) is retried once.
- **Rain Fix (opt-in):** `LARP_RAIN_FIX=1` makes free-roam rainy weather actually rain, based on KetcappDev's Larp Universal Rain Fix (MIT).
- **Crash reports:** written to `crashes.log` before stderr and without the heap, so a full launcher pipe or broken heap no longer loses them.

Release 1.3.1-r6 added superhero suits on the trainer's **Wardrobe / Costumes** page (experimental), including a female-cut Colossus suit.

Release 1.3.1-r5 adds a per-user **MSI installer** that updates an existing install in place and keeps settings and saves, and **automatic save pickup**: on the first Preload or Launch with an empty profile, the newest saves from another LARP-family setup are copied in with a backup and receipt (see **Existing saves** below). The backend and trainer are unchanged from r4.

Release 1.3.1-r4 added standalone ports of [VODKA v0.7.3](https://github.com/skuza-oss/vodka/releases/tag/v0.7.3) stability and performance fixes on the same LARP base:

- **Audio:** Opus decoding and reverb run on their own threads (`LARP_AUDIO_ASYNC=0` reverts). Shared XMA context updates are atomic, so concurrent refills are no longer lost. Large audio allocations no longer stall the mixer. Decoded blocks stay inside their ring.
- **CPU:** subrender workers scale with the CPU threads the game may use (`LARP_SUBRENDER_WORKERS=8` restores the old default). A task-queue callback can no longer deadlock waiting to terminate its own queue.
- **GPU host:** descriptor views are no longer swept just after publication. Emptied 128 MiB heaps are released on a background thread while memory allows. `LARP_COPY_SLAB=0` disables copy-slab placement. Scoped barriers are opt-in with `VODKA_SCOPED_BARRIERS=1`.
- **Streaming:** DirectStorage cache writes are batched, mip reads use pooled buffers (`LARP_MIPS_READ_POOL=0` reverts), and a CPU fence wait no longer starts device creation.

These were checked with compiler and CPU unit tests. Their in-game effect on frame time, audio and stability has not yet been measured. VODKA's fast BCPack decoder was not taken because it does not decode identically to this base's decoder.

## Screenshots

All screenshots are captured in game with ProjectMandy; no game assets are included in this repository.

![Mandy flying over downtown with Neo flight](assets/screenshots/mandy-flight-downtown.png)
*Neo flight over downtown — double press jump in the air, steer with the stick and camera.*

![Playable Bald Eagle in flight over a city street](assets/screenshots/bald-eagle-flight.png)
*Play as animals, including a Bald Eagle over the city.*

![Vicki appearance on a rooftop](assets/screenshots/vicki-rooftop.png)
*Vicki — one of the two featured Lucia appearance options, keeping the current outfit.*

![Mandy portrait](assets/screenshots/mandy-portrait.png)
*Mandy, the other featured appearance.*

![Playable Australian Shepherd on a sidewalk](assets/screenshots/australian-shepherd.png)
*Hundreds of searchable playable models, from dogs to birds.*

![Mandy flying at night along the coast](assets/screenshots/mandy-night-flight.png)
*Neo flight at night along the coast, with time controls set to 21:30.*

![Mandy beside a spawned vehicle](assets/screenshots/mandy-spawned-vehicle.png)
*Spawned vehicle on the beach, with the contextual power hints visible.*

![Mandy on a rooftop above a canal](assets/screenshots/mandy-rooftop-canal.png)
*Rooftop above the canal after a flight and landing.*

![Lucia in the Colossus superhero suit](assets/screenshots/colossus-suit.png)
*The Colossus superhero suit, put on from the trainer's Wardrobe / Costumes page.*

## Requirements

- Windows 10/11 x64, a Direct3D 12-capable GPU and a supported local installation. The current adapter validates one executable profile; other titles and builds are not automatically compatible.
- Enough RAM, VRAM and free disk space for that installation and its generated shader/pipeline caches. There is no verified universal minimum or guaranteed FPS.
- Internet for the first pinned, licensed native-metadata download. A validated cached copy can be reused.
- Your own installation and saves. Neither is supplied. Back up saves before experimenting with model changes or imports.

## Things to try

- **Telekinesis:** equip powers, grab NPCs/vehicles/objects, adjust distance, pull, throw, drop, push and lift/slam surrounding targets. F2 controls the complete qualified powers mode, including supported jump and dash. Reach uses the supported world-coordinate envelope and still depends on streamed collision. Walls block targeting; water surfaces are excluded from grab rays.
- **Models and animals:** restored the named actor-switch binding used by animal replacement. Mandy/Vicki appearance options for Lucia, searchable playable models, animal families and favorites. Model behavior varies; some forms lack compatible attacks or animations. Damaging predator attacks remain experimental; a charge does not establish a working bite/swipe. Known incompatible models remain unavailable with reasons.
- **Vehicles:** spawn available models, enter them, repair, upright, stop, boost and hop. Vehicle ownership and persistence are separate from spawning.
- **Wardrobe and loadout:** categorized clothing, verified variants, clear/restore, weapon selection, ammunition and armor tools. Metadata presence does not prove physical fit or equip compatibility.
- **Character and world:** health, invincibility, stamina/ammo controls, wanted level, time, supported weather controls, super jump, air dash and camera/movement tools.
- **Neo flight:** with powers on, double press Space/A in the air (tap to jump, tap twice) and you fly. The stick flies along the camera, and ordinary camera tilt keeps you level; look well up or down to climb or dive. Sprint boosts, hold Space/A to rise, crouch to sink, and with no input you hover in place. Double press again, or sink to the ground, to land. Speed is under F4 → Movement & powers. Flight moves you only inside the game script's own update, where position changes are safe.
- **Super jump:** hold Space/A after takeoff to keep climbing (about 20 m in a three-second hold), let go to coast. You stay invincible and upright until you land, and a fast fall is slowed just above the ground. With Neo flight on, Space/A in the air is used for flight instead of air dash. **High jump** (on by default) gains height by moving you up while you climb; the game's script host occasionally abandons one of those moves, the climb then stops, and rarely the game can crash a few seconds later. Turn High jump off for a safe jump of about 2.5 m.
- **Travel:** map-waypoint and coordinate travel, remembered places and cleanup of owned freeze/focus state. Reticle teleport reaches farther (up to 16 km, streaming the destination in stages) and keeps you invincible until you have landed, without changing other cheats.
- **Existing saves:** saves from LARP, VODKA, Darner, VIctory/FoxHound and earlier ProjectMandy setups are found automatically. If ProjectMandy has no saves yet, the newest complete profile is copied in (with a backup and receipt) when you first Preload or Launch; **Import saves / SaveGarage...** lets you pick another. Sources are never changed. See [save import](docs/SAVE_IMPORT.md).
- **SaveGarage:** discover and import supported decoded exports with staging and backups. Your saves stay local; general story-progress editing and Xbox cloud access are not promised.

F4 opens/closes the standalone menu. F2 equips/holsters the powers kit: grab/drop, pull, throw/push, Force Slam, reticle travel and qualified movement controls. O grabs/drops, U throws/pushes, N pulls, Page Up/Down adjusts distance, and F11 travels to the reticle. Native controls use the active keyboard/controller mapping; see [the complete binding table](docs/SANDBOX_CONTROLS.md). F2 restores pre-existing jump/dash settings on exit. One shared action model backs menu, hotkeys and typed automation.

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
| F11 | Teleport to solid ground at the reticle while powers are equipped (controller: LB + Y) |
| F12 | Animal Charge, with powers holstered (controller: RB + B). Ordinary melee/attack remains separate. |
| Arrow keys | Navigate or adjust a selection |
| Enter | Select or apply |
| Backspace / Escape | Back or close |
| O / U / N | Grab/drop · throw/blast · pull |
| Page Up / Page Down | Adjust held-target distance |

F5/F6/F8 are keyboard/mouse backend controls, not cheats. Custom key bindings and other software can override keys. Diagnostic developer builds may repurpose F7/F8 for capture/recording; the portable is the ordinary release build.

Powers use the game's own on-screen hints. They follow context: Grab appears only when something grabbable is aimed at, and Teleport only over a valid surface. The hint table is data: edit `control-hints.json` in the trainer settings folder and it reloads in about a second, or tune it in game under F4 → Telekinesis → Control hints, which also shows why each hint is shown or hidden. Space/A jumps, climbs and flies as described above; controller Y grabs/drops and RB+Y pulls a held target. The O/U/N keyboard shortcuts remain available. Force blast and slam can also move the player's arms toward the target (F4 → Telekinesis → Power gestures; experimental and not yet confirmed in game).

Use the current contextual hints for controller bindings and model-specific actions. Some animals do not support normal human controls. A blocked or pending operation is reported rather than silently repeated.

## Preparation and troubleshooting

Preload prepares shader/pipeline caches and installation metadata as separate reported stages. Catalog preparation reports the current archive and actual available counts, with an elapsed-time heartbeat when a total is unknown. Ordinary setup uses metadata-first preparation and the supervised registry helper; complete deep archive traversal is reserved for explicit audits. Deferred/unresolved coverage is reported rather than labeled complete. Launch reuses valid results; menu opening does not scan archives. First-time compilation can be lengthy, and newly encountered pipelines may still require compilation. Preserve compatible caches rather than clearing them after every run.

**Logs:** the launcher's right panel shows a live log under **Logs**, with errors marked `ERROR`. It starts with a short system check (Windows version, GPU, portable `Data` files, writable user folder, game folder). **Copy logs** puts the full report on the clipboard so it can be pasted into an email or issue. **Export logs…** saves it as a text file, including the newest game session's log files. **Open log folder** opens the folder where logs are kept. If the launcher cannot start at all, it shows an error dialog and writes `launcher-startup-error.log` to `%LOCALAPPDATA%\ProjectMandy` (or beside the exe). Check a report for personal paths before sharing it publicly.

**My saves are missing:** ProjectMandy keeps its own profile under its storage folder. On the first Preload/Launch with an empty profile it copies the newest saves it finds from other LARP-family setups; the log line starting `Save pickup:` says which. If it picked the wrong one, or you already had ProjectMandy saves, use **Import saves / SaveGarage...** (or Browse folder... for a `7952987A` folder it did not find). Every import backs up the saves it replaces under `save-backups`.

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
