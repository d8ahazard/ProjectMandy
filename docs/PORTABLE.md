# Portable application

The current portable contains exactly two top-level entries:

```text
ProjectMandy_Launcher.exe frontend (the graphical launcher)
Data/
  app/                    game runtime (bin/ProjectMandy.exe), DLLs and launcher artwork
  python-runtime/         bundled CPython and its standard library/license
  tools/ and python/      authored helper/mapping code
  payload/                selected addon, shader replacements and reader
  identity/ and licenses/ selected dependency identities/notices
  portable-manifest.json  immutable payload hashes and component provenance
  portable-settings.json  portable defaults; per-user overrides live in state
  profile-template.json   portable defaults, without developer paths
  setup/                  optional explicitly bundled PRIVATE metadata
  state/                  optional explicit portable storage override
```

Open **ProjectMandy_Launcher.exe**, select the installed game folder, then use Settings,
Preload or Launch. Preparation retains the same game process; there is no
automatic close/relaunch cycle, command script or system Python requirement.
The archive starts without a game-directory preference. Move the executable and
Data together; relative path preferences resolve against Data. Caches, game-data,
frontend preferences, indexes, logs and bytecode default to
`%LOCALAPPDATA%/ProjectMandy`. Set `PROJECTMANDY_DATA_DIR` to choose one other
storage root. An explicit relative `state_root=state` retains the optional
Data/state layout; it is not the default.
No save or warm shader/pipeline cache is supplied. Different GPUs/drivers may
require rebuilding pipelines. Runtime updates reuse a stable LARP cache folder;
LARP validates shader source/settings and pipeline/GPU/driver identities itself.
An explicit cache_directory still overrides the default. Previous EXE-hash cache
folders are retained; no automatic deletion or unsafe warm-manifest relabeling
is performed.

Public release assembly requires the explicit component redistribution review,
license notices and corresponding source archives. A source export is a separate
artifact. Optional setup/ and Data/state entries above describe private or
explicitly selected configurations, not bundled public installation metadata. The
ordinary assembly excludes extracted catalogs, localization, binding tables,
process qualifications, gameplay captures, game installations and saves.

## Assemble from clean integrated main

```powershell
python tools/build_portable.py --expected-commit (git rev-parse HEAD) `
  --profile <qualified-profile.json> --frontend <compiled-frontend.exe> `
  --python-home <CPython-install-or-embeddable-directory> `
  --output <new-portable-directory>
```

The destination must be new; no earlier portable is replaced. Assembly verifies
runtime/addon/shader hashes and records their actual component provenance. It
never compiles, starts or stops a game. Source helpers use an explicit allowlist;
CPython excludes site-packages and tests. The main app is verified separately
from the hashed immutable Data payload. Mutable settings and state are excluded
from that inventory. Writes inside immutable Data subdirectories are rejected.
The version1 package reader remains supported for older private bundles.
Packages assembled before the executable rename (frontend `ProjectMandy.exe`
beside Data, runtime `Data/app/bin/larp.exe`) still verify and launch; new
packages always use `ProjectMandy_Launcher.exe` and `Data/app/bin/ProjectMandy.exe`.

## Optional local prerequisites for this private user

The selected addon still requires its exact qualified native-binding JSON.
The installation mapper is authored code, but it cannot manufacture a binding
input or pretend unresolved item names/fit are complete. Private read-only
wardrobe reports and label overlays can supply the existing tested catalog path;
they retain partial coverage and do not grant current-process mutation authority.

To make a particular PRIVATE package self-contained for those inputs, choose
**one** explicit option:

```powershell
# Read prerequisite paths from an explicit private JSON object.
... --private-inputs-file <private-inputs.json>

# Or take them from supplied local settings and the qualified source profile.
... --settings <local-settings.json> --bundle-local-inputs
```

Recognized private-input keys are native_bindings, wardrobe_context,
wardrobe_label_input, wardrobe_label_input_sha256, replacement_profile and
menu_layout. The binding file must match the source profile's exact hash.
Wardrobe context copies at most eight transitive JSON reports and its label
input. A semantic metadata projection removes process addresses, source paths,
compatibility assertions and unrelated diagnostic data; original PID/creation
may remain as historical read-only provenance where the catalog schema requires
it. Saves, scene snapshots, queued requests, old session qualification and
mutation authority are excluded. Do not use this option for a public package.

Files are placed under Data/setup with manifest classification
private-local-metadata and redistributable=false. The manifest labels the whole
artifact private-only. On preparation, those reports are staged under the configured storage root
and paths are rebound to the configured storage root after relocation. Old developer absolute paths are not
stored in the settings/template. No generated or recovered input enters source.
A supplied settings file does not silently carry its game/cache/save paths into
the new archive; select those on the destination machine.

## Frontend/helper interface

The graphical app invokes the bundled interpreter, without spawning a second
frontend:

```text
Data/python-runtime/python.exe -B Data/tools/portable_launch.py
  --root <Data-or-package-directory> --game-directory <selected-folder>
  --prepare-only --json
```

Success emits exactly one JSON object on stdout:

```json
{"schema":"ProjectMandy.PortablePreparation","version":1,"ok":true,
 "profile":"<new-private-profile>","frontend":"<ProjectMandy_Launcher.exe>",
 "cwd":"<Data/app>","environment":{},"setup":{}}
```

The environment object contains only required authored subprocess overrides;
inherited environment variables and secrets are never serialized. The caller
merges these overrides into its owned subprocess environment. A missing/invalid
game folder returns ok=false, code=game_directory_required, an actionable error
and exit1. Other preparation failures use code=preparation_failed. No preparation
mode launches or inspects a process. --verify-only checks payloads without
creating a session. A selected game folder is saved only after preparation
succeeds. Notices do not contaminate JSON stdout.

Each preparation creates a fresh addon session. No live addresses, pending
requests or stale native qualifications are staged. The optional
allow_owned_home_migration marker is emitted only for the new Data layout; the
backend must still verify an old launcher-owned link/receipt before migration.
Foreign directories remain errors.

## First-launch and verification limits

An empty game-data directory has no runtime-created */settings.ini yet. Core
settings still apply, but full native graphics-file editing waits for first
initialization. The setup result records that limitation; no invented account
folder or borrowed save is installed. Existing native data can be selected
explicitly by the user.

Synthetic tests cover app/Data layout, both root forms, relocation with spaces,
LocalAppData and optional Data/state, private transitive metadata projection/staging, exact input
fingerprints, immutable tampering, fresh sessions, settings preservation, pure
JSON and environment secrecy, and the version1 reader. These do not claim live
GPU/preload/gameplay acceptance. The primary records those against the exact
integrated artifacts.
