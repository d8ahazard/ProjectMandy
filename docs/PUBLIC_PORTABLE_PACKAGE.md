# Public portable packaging

A public release is one `ProjectMandy_Launcher.exe` beside one `Data` directory; the game runtime is `Data/app/bin/ProjectMandy.exe`. The backend, addon and private Python interpreter are included. The user selects the installed game directory, clicks Launch or Preload; preparation keeps that same game process open. Mutable settings, locally prepared metadata, saves, logs and compatible caches default to `%LOCALAPPDATA%/ProjectMandy`; `PROJECTMANDY_DATA_DIR` overrides that single root.

## Assembly API

`build_portable.assemble(..., public_release=review)` enables the public policy. The CLI equivalent is `--public-release-file <review.json>`. The normal integration/build barrier still applies. The application release version comes from `larp_release_registry.profile_release(profile)`, rather than a separately invented preview version.

The review file contains a `components` array. Every component has:

- A unique `name`, an accurate `license`, and explicit `redistributable: true` after review.
- `notice: {"path": "local reviewed license/notice file", "sha256": "exact hash"}`.
- `source: {"url": "https://matching-source-or-vendor-distribution", "revision": "exact revision/version"}`.
- `payloads`: relative `Data` paths/prefixes covered by that component. The top-level frontend uses the special exact path `ProjectMandy_Launcher.exe` (reviews written before the rename listed `ProjectMandy.exe` and must be updated). The game runtime is covered by `app/bin`.
- Optional `source_archive: {"path": "matching local .zip/.gz/.xz/.zst", "sha256": "exact hash"}`; it is copied beside that component's notice.

Examples of distinct reviewed components are the matching LARP runtime, ProjectMandy addon/frontend, ScriptHook VI core, Python interpreter, installation reader, GPU vendor libraries and any replacement shader pack. Component review is an explicit distribution decision, not an automatic conclusion drawn from a DLL or repository name. GPL components require the matching corresponding source, including modifications; reference the actual distributed revision and include its source archive when appropriate. Vendor libraries use their actual redistribution terms.

All executable, DLL, extension and shader payloads require component coverage. Notices and an immutable component manifest are stored in `Data/licenses/`. Missing coverage fails assembly. The release retains artifact hashes and compiled-component provenance; reused components are not relabeled as rebuilt.

## Clean local preparation

Public packages force `licensed-scripthook-db-v1` for native metadata preparation. `native_binding_preparation.prepare_licensed(executable, storage_root)` downloads pinned licensed public metadata and its attribution into local state, validates it against the supported local executable and returns a fresh receipt. No private development table is copied or embedded. The first download requires Internet; a validated local result can be reused. Metadata coverage does not establish that every gameplay feature has been tested.

The installation reader and existing supervised preparation pipeline build the local item/model indexes. Reviewed bundled name/hash mappings provide display names for the supported executable; they are not installation coverage, ownership or application authority. Public packages use installation-driven `prepared` mode, which reports unresolved records instead of claiming complete physical compatibility. Menu opening does not start archive scans. No game assets, save, runtime binding table, private profile or process authority is distributed. Public builds reject private-input flags and path overrides; existing private builds retain their separate behavior.

Translated-only shader mode is supported without an empty replacement directory. It is explicitly unqualified for performance/fidelity parity with a tested replacement pack. A pack may be included only with its own reviewed license and matching-source provenance. Compatible shader/pipeline caches are generated locally and are never bundled.

## MSI installer

`tools/build_msi.py` wraps an already assembled portable in a per-user Windows Installer package. It installs exactly the portable payload (`ProjectMandy_Launcher.exe` and `Data/`) and nothing else:

```powershell
python tools/build_msi.py --portable <assembled Portable folder> --output <out>/ProjectMandy-<version>.msi
```

The script first runs `portable_launch.verify` on the folder, requires exactly `ProjectMandy_Launcher.exe` and `Data/` at the top level, generates the payload fragment into the work folder (never into source), runs `wix build` (WiX Toolset 5.0.2 with the UI and Util extensions), then runs `wix msi validate`. ICE errors fail the build. The expected warnings are ICE61 (same-version upgrades are allowed), ICE69 (shortcuts reference the executable's component in the same feature) and ICE91 (per-user file locations). A receipt `<msi>.receipt.json` records the portable manifest and per-file hashes, the package source and generated fragment hashes, the Git commit, WiX version, ICE summary and the MSI's SHA256.

Install behavior:

- Per-user scope: `%LOCALAPPDATA%\Programs\ProjectMandy`, no administrator prompt. Start-menu shortcut, optional desktop shortcut (checkbox; `INSTALLDESKTOPSHORTCUT=""` skips it on the command line), Apps & Features entry with the reviewed launcher icon, and an optional "Launch ProjectMandy" checkbox on the final page.
- Upgrades: the UpgradeCode in `distribution/msi/ProjectMandy.wxs` is permanent. A newer MSI removes the previous version and installs the new payload in its place, so files dropped from a release are removed. Upgrading an install from before the executable rename removes its `ProjectMandy.exe` frontend and shortcuts; the shortcuts are recreated for `ProjectMandy_Launcher.exe`. Reinstalling the same version also works. Installing an older MSI over a newer one is refused with a message.
- Each file is its own component. Component GUIDs are UUIDv5 values of the lower-cased relative path in the UpgradeCode namespace, so a path keeps its identity across releases. Because the files live in the user profile, each component's key path is an HKCU value under `Software\ProjectMandy\Installer` (ICE38); those values are removed on uninstall.
- User data is never touched. Saves, settings, prepared metadata and caches remain in `%LOCALAPPDATA%\ProjectMandy` (or `PROJECTMANDY_DATA_DIR` / `state_root`), which the MSI neither authors nor removes. Install, upgrade and uninstall leave it intact. An extracted portable ZIP uses the same folder, so moving from the ZIP to the MSI (or back) keeps saves and settings. The MSI does not find or remove an existing ZIP extraction; delete that folder yourself when you no longer want it.
- The installed folder is treated like the portable package: the launcher and helper only write into the state root. A legacy relative `state_root` such as `state` would point inside the install folder and is rejected by `portable_launch`, so keep the release default (empty) or use an absolute path.

Version mapping: Windows Installer compares only `major.minor.build`, and build is at most 65535. The portable `product_version` `vMAJOR.MINOR.PATCH-rREV` maps to `MAJOR.MINOR.(PATCH*100+REV)`: `v1.3.1-r4` is `1.3.104`, `v1.3.1-r5` is `1.3.105` and `v1.4.0` is `1.4.0`. Revisions above 99, or a patch above 654, are refused rather than wrapped. The original label is kept in the package description and the Apps & Features comment.

CPU package checks establish layout, hashes, isolation and helper behavior. Root-level clean-state prewarm/launch and gameplay checks remain required before announcing a tested release.
