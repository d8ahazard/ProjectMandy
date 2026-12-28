# Importing saves

## Saves from LARP, VODKA, Darner, VIctory/FoxHound and earlier ProjectMandy

These runtimes all keep one profile folder, `<data>\7952987A`, holding `saves\`
and `storage\`. ProjectMandy finds them on its own:

- **Automatic pickup.** When you press Preload or Launch and ProjectMandy's own
  profile has **no** story saves yet, it copies the complete profile with the
  newest save into its profile. The launcher log names the source, the copied
  file count, the receipt (`<storage>\save-imports\*.json`) and the backup. If
  ProjectMandy already has saves, nothing is overwritten; newer saves found
  elsewhere are only mentioned in the log. Save Garage exports are never picked
  up automatically. Set `"auto_import_saves": false` in `portable-settings.json`
  (or `PROJECTMANDY_SAVE_PICKUP=0`) to turn this off; a rollback also turns it off.
- **Import saves / SaveGarage...** on the Main page lists every profile found
  (kind, folder, slot count, newest save) and imports the selected one after a
  confirmation. **Browse folder...** accepts any file inside another `7952987A`
  folder. **Save Garage export...** opens the Save Garage chooser described below.

Discovery is read-only. It checks `%LOCALAPPDATA%\larp\data` (LARP's and VODKA's
default), `%LOCALAPPDATA%\darner\data`, `%LOCALAPPDATA%\victory\data`, LARP-family
folders under `%LOCALAPPDATA%` and `%APPDATA%`, `LARP_DATA_DIR`, the `data` folder
beside the game folder, `data` folders beside any `larp.exe`, `vodka.exe` or
`darner.exe` (including packaged `Larp\bin\larp.exe` with `Larp\data`), and
earlier ProjectMandy storage: `%LOCALAPPDATA%\ProjectMandy`, `PROJECTMANDY_DATA_DIR`,
configured `state_root`/`data_directory`, data folders recorded by earlier
sessions, and other portable packages (`ProjectMandy_Launcher.exe`, the earlier
top-level `ProjectMandy.exe`, or the runtime `Data\app\bin\ProjectMandy.exe`,
with `Data\state` or a configured `state_root`). Executables are searched in Desktop, Downloads,
Documents, Games, Program Files, beside the game folder and on fixed drives two
or three folders deep, for at most a few seconds. Links and junctions are not
followed. A nested `7952987A\7952987A` is listed as its own profile. Only
profiles with both `saves\` and `storage\` and at least one story slot can be
imported; ProjectMandy's current profile is never listed as a source.

Import follows LARP's migration rules. It refuses while any game or preloader
runs, copies **both** folders to a temporary folder beside the destination,
verifies file count, sizes and SHA-256, then moves the destination's existing
`saves\` and `storage\` (if any) to `<storage>\save-backups\<time>-<id>\` and
renames the copy into place. Slot folders are never merged: LARP opens the
highest complete numbered version and prunes older ones. The source is never
changed, and `settings.ini` is left alone. The same operation from a terminal:

```powershell
python tools/save_sources.py discover --json
python tools/save_sources.py import --source "C:\Users\Me\AppData\Local\larp\data\7952987A" --json
python tools/save_sources.py rollback --backup "C:\Users\Me\AppData\Local\ProjectMandy\save-backups\20261214T230000Z-1a2b3c4d" --json
```

Run these with the portable's `Data\python-runtime\python.exe` from the `Data`
folder, or add `--profile <launch profile>` / `--data <folder> --state <folder>`.
Rollback copies the backup back in after backing up the current saves in turn,
so it can itself be undone. A copied profile is still a separate runtime's save:
load it and make a new save before relying on it.

## Save Garage exports

Save Garage stays a separate application. ProjectMandy imports its **decoded save
file** and creates a new private staging directory. It does not require Save
Garage source, keys, accounts, generated tables or network access.

In Save Garage, export the decoded local file, or select **PS5 file** (the
payload is JSAV even when named `SARCnnnn` or `memory.dat`). Inspect it:

```powershell
python tools/import_save.py "C:/MyExports/SARC0001"
```

To stage it, select a known-good **local plain story-slot template**: the runtime
version folder containing `0`, `1` and `manifest`. Use a separate new directory:

```powershell
python tools/import_save.py "C:/MyExports/SARC0001" --template "C:/MyBackups/HotelSlot/v1" --output "C:/MyImports/Hotel-edited"
```

The JSON result identifies the validated `container` directory and receipt.
The imported JSAV bytes are preserved; the local template supplies the supported
outer ASAV header, destination slot and companion files. The importer verifies
checksums, bounded LZ4, JSAV indexes and a complete staged decode. This is
structural validation, **not proof the game will accept or reload the result**.
The template's menu title and displayed progress are retained cosmetic metadata;
they may differ from the mission/progress stored inside the imported payload.

Plain ASAV-v2 and ZIPs containing supported plain story slots can also be read.
Use `--slot SARC0001` when a ZIP contains several saves. Source and local template
must use the same slot when the source has an ASAV/container slot; cross-slot
container conversion is not qualified. A raw decoded JSAV has no outer slot:
its `SARCnnnn` filename is a hint, so explicitly selecting a validated local
manual-slot template binds the unchanged JSAV body to that destination without
renaming the source. The staging receipt records `source_slot_hint`,
`target_slot` and `slot_binding`; gameplay reload still requires testing. ZIP members are
read within strict size/path limits, never extracted directly. Foreign Player,
settings and storage containers are not copied into the staged result.

Save Garage's Xbox and VIctory exports normally contain **encrypted ASAV**.
The inspector recognizes these and explains how to export decoded JSAV instead.
This tool does not decrypt them; native runtime acceptance of those encrypted
exports is separately unqualified, rather than declared incompatible.

## Deployment boundary

The launcher can discover existing local Save Garage downloads and decoded edits:

```powershell
python tools/savegarage_import.py --profile "C:/MyRuntime/profile.json" discover --json
```

Discovery reads only bounded local export/cache directories and Downloads, never
Save Garage keys, authentication files or cloud services. It reports decoded and
encrypted sources separately and lists validated existing local destination
slots. **Browse** uses `discover --source "C:/MyExports/SARC0001" --json`.
Filename-derived slot labels are hints, not container validation. Encrypted
sources remain unavailable for conversion; select the decoded local save.

After explicitly selecting a source and destination, the launcher uses:

```powershell
python tools/savegarage_import.py --profile "C:/MyRuntime/profile.json" import --source "C:/MyExports/SARC0001" --target-version "C:/MyRuntimeData/7952987A/saves/0009000000000001/00000000-0000-0000-0000-00007952987a/SARC0001~f3a9b5e1a0576e49/v1" --json
```

This combines the same staging and installation adapters described below. It
refuses while a game/preloader is running and validates that the selected slot
belongs to this launch profile. Staging and exact backups use a new job beneath
`save-imports`, beside the profile's runtime data directory, or an explicit
`--output-root`. The result returns `backup` and `installed_version`. Keep that
backup for the existing rollback tool. A successful import still requires a
gameplay reload test; it does not prove mission or story compatibility.

The current LARP adapter does not wire the older runtime's save-sharing service.
After staging, close the game and explicitly install for the next launch:

```powershell
python tools/install_save_import.py install "C:/MyImports/Hotel-edited" --target-version "C:/MyRuntimeData/7952987A/saves/0009000000000001/00000000-0000-0000-0000-00007952987a/SARC0001~f3a9b5e1a0576e49/v1" --backup "C:/MyBackups/Before-import"
```

Use the **current version in your actual runtime data**, with the same slot and
exact baseline used for staging. The installer checks that no game/preloader is
running, verifies the staging receipt and SHA256 values, and validates the local
title/account/container identity. It backs up the entire selected story container
to a new external directory, then writes/verifies `vN.new` and commits a new
version by rename. Existing versions, other slots, Player, settings and storage
are not replaced. Keep the backup: the runtime can prune old versions at startup.
The process check is repeated before commit; keep the game closed during this
short operation. No cloud or account API is used.

The JSON result supplies `installed_version`. To restore the backed-up payload,
close the game and use that exact version:

```powershell
python tools/install_save_import.py rollback "C:/MyBackups/Before-import" --target-version "C:/MyRuntimeData/7952987A/saves/0009000000000001/00000000-0000-0000-0000-00007952987a/SARC0001~f3a9b5e1a0576e49/v2"
```

Rollback creates another committed version containing the prior payload. It
refuses if the imported slot changed or a newer complete version exists, so it
cannot silently overwrite later progress. Validate the next load **and a later
manual save/reload**; structural checks do not establish gameplay compatibility.
Never copy a ZIP over the whole profile or replace blobs during gameplay.

The reusable original API is
`projectmandy_save.import_stage.inspect_export(source)` and
`stage_import(source, template, output, slot=None)`. Both return JSON-ready
metadata. Explicit deployment APIs are
`projectmandy_save.install_stage.install_import(staging, target_version, backup)`
and `rollback_import(backup, target_version)`. They use the runtime's Windows
active-title guard and do not start, stop or control the game.
