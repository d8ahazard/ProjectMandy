# Setup and building

ProjectMandy is an experimental Windows trainer framework. Its current adapter
is tied to the supported executable profile (`1794606036`) and a compatible
LARP-based runtime/core. It is not an official PC release or a universal adapter.

## Portable release

Download the versioned portable from the ProjectMandy GitHub release. Extract it, keep ProjectMandy_Launcher.exe beside Data, open it, choose the supported local game folder and click Launch. Optional Preload prepares and keeps the same game window open. Python and the compatible backend are included. Settings, catalogs, caches and logs default to %LOCALAPPDATA%/ProjectMandy.

Setup needs internet access for the pinned, licensed ScriptHook interoperability definitions on first use. It verifies them against the local executable and retains their CC-BY attribution. Versioned name/hash mapping tables ship with the app; preparation joins them to local definitions and registered metadata. No game executable, assets, saves or private development captures ship. Preload reports shader/pipeline and catalog work separately. Initial v1.3.0 cache preparation may be slow; subsequent compatible launches reuse it.

## Building the source

The reviewed source repository contains the addon/framework and narrow adapters. The matching corresponding-source release archive also contains the modified GPL runtime/core inputs required to reproduce distributed components. Follow component notices; do not rebuild by copying private setup files.

Development needs Windows x64, Git, Python3.10+ for source helpers, MSVC C++20/Windows SDK, and the Rust toolchains recorded in Cargo manifests. The host DLL uses the documented external MinHook build dependency. Public preparation and source archives include reviewed display mappings, with no game assets, personal saves or process-bound indexes.

## Public source versus internal development

A public source export has an explicit reviewed manifest and source identity.
It must be buildable without the maintainer's worker registry, old Git ancestry,
private checkpoint or machine-specific cache folders. Internal candidate builds
retain their separate clean-main/integration gate.

When starting from an extracted source archive without Git history, initialize
ordinary local history before using the public build helpers:

```powershell
git init -b main
git add .
git commit -m "Import ProjectMandy source snapshot"
python tools/public_source.py verify --root .
```

A normal source clone already has Git history; do not reinitialize it. Verification
checks the reviewed export's hashes. After editing, commit the actual changes;
build evidence must distinguish the original export from your modified source.
Use `python tools/public_source.py verify --root . --development` to check that
committed development tree and report its modified-from-export status.

## Build the components

From an x64 developer shell, choose output directories outside the source tree:

```powershell
python tools/build_trainer.py --out <trainer-output>
python tools/build_host.py --output <host-output> `
  --minhook-include <external-minhook-include> `
  --minhook-library <external-x64-minhook.lib>
python tools/build_launcher.py --target-dir <launcher-output> --tests
python tools/build_catalog_reader.py --target-dir <reader-output>
```

Consult each helper's `--help` for toolchain/dependency overrides. The source
snapshot's reviewed public-build mode validates its own files; it does not import
private integration history or suppress input checks. Preserve compiler output,
source identity and dependency hashes. CPU fixtures test contracts and state
machines; they do not establish live GPU, appearance or physics acceptance.

The frontend build is separate from the renderer. A successful frontend/addon
build does not produce or qualify an external rendering runtime. Do not rebuild,
reload or replace native components while their owned game process is running.

## Configure and launch

The supported portable application layout is `ProjectMandy_Launcher.exe` beside `Data`. The game itself runs as `Data/app/bin/ProjectMandy.exe` in a window titled `Project Mandy`.
Select the installed game folder in the graphical app; Prewarm and Launch share
preparation. Defaults keep mutable caches, sessions, settings and generated
indexes under `%LOCALAPPDATA%/ProjectMandy`; `PROJECTMANDY_DATA_DIR` selects a
different storage root. The immutable application payload is separate.

Development-only layouts may contain private `Data/setup` inputs. Those inputs are excluded from the public portable, which instead performs licensed local preparation. Component notices and matching corresponding source accompany the public binary. The source archive itself contains no runtime binaries, save or game installation.

Prepare local metadata against your installation and let the session qualifier
validate the current process/actor. If preparation is incomplete or a binding
input differs, address the reported dependency; opening F4 must not be treated
as a reason to start unbounded archive scans. A cached name is never physical-fit
or fresh native-authority proof.

An empty data directory initially has no runtime-created graphics settings file.
Some native-file settings therefore wait for first initialization. The launcher
reports that limitation instead of inventing an account directory or borrowing a
personal save.

## First gameplay check

Open F4 only after the player exists. Start with a read-only status/character
inspection. Test one ordinary action, let its correlated operation and cleanup
finish, then verify actual behavior. Keep new powers and model transformations
experimental until their input, visible result, actor handoff and restoration
have passed on your runtime.

For travel, check settled location, released freeze/focus and movement. For
clothing, check the selected garment plus protected hair/identity and unrelated
parts. A native accepting a request or a catalog listing it is not success.

The development transport accepts a user-supplied owned session:

```powershell
python tools/menu.py status --state <your-session-state.json>
```

It sends typed actions and waits for correlated results; it is not unrestricted
native execution or a general script hot loader. Never resend an uncertain
mutation merely because its timeout expired.

## SaveGarage imports

The launcher supports discovery of local SaveGarage exports and the original
import/staging helpers. Use a decoded JSAV or supported plain ASAV export with
a local story-slot template. Imports preserve the source and create a verified
backup before installing one new local version. The companion packed/expanded
size fields are updated together. Container checks still require a subsequent
gameplay reload; they do not establish arbitrary cross-build story compatibility.
No save, encryption key or recovered save fixture is distributed.

## Optional save tooling

Save inspection/staged editing uses an external, pinned GPL dependency selected
through `PROJECT_MANDY_SAVE_ENGINE`. The optional fetch helper requires an explicit `--repository` URL (or `PROJECT_MANDY_SAVE_ENGINE_REPOSITORY`) for the documented Story Workbench revision. Normal SaveGarage import does not need that optional editor dependency. Keep its license and attribution. Work on
private copies, preserve originals and do not claim general edited-save reload
or persistence until an actual reload test passes. No private checkpoint is a
public build prerequisite or distributed fixture.

See [feature status](FEATURE_STATUS.md), [known limitations](KNOWN_ISSUES.md) and
[NOTICE.txt](../NOTICE.txt) before making support or redistribution claims.
