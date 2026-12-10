# Public portable packaging

A public release is one `ProjectMandy.exe` beside one `Data` directory. The backend, addon and private Python interpreter are included. The user selects the installed game directory, clicks Launch or Preload; preparation keeps that same game process open. Mutable settings, locally prepared metadata, saves, logs and compatible caches default to `%LOCALAPPDATA%/ProjectMandy`; `PROJECTMANDY_DATA_DIR` overrides that single root.

## Assembly API

`build_portable.assemble(..., public_release=review)` enables the public policy. The CLI equivalent is `--public-release-file <review.json>`. The normal integration/build barrier still applies. The application release version comes from `larp_release_registry.profile_release(profile)`, rather than a separately invented preview version.

The review file contains a `components` array. Every component has:

- A unique `name`, an accurate `license`, and explicit `redistributable: true` after review.
- `notice: {"path": "local reviewed license/notice file", "sha256": "exact hash"}`.
- `source: {"url": "https://matching-source-or-vendor-distribution", "revision": "exact revision/version"}`.
- `payloads`: relative `Data` paths/prefixes covered by that component. The top-level frontend uses the special exact path `ProjectMandy.exe`.
- Optional `source_archive: {"path": "matching local .zip/.gz/.xz/.zst", "sha256": "exact hash"}`; it is copied beside that component's notice.

Examples of distinct reviewed components are the matching LARP runtime, ProjectMandy addon/frontend, ScriptHook VI core, Python interpreter, installation reader, GPU vendor libraries and any replacement shader pack. Component review is an explicit distribution decision, not an automatic conclusion drawn from a DLL or repository name. GPL components require the matching corresponding source, including modifications; reference the actual distributed revision and include its source archive when appropriate. Vendor libraries use their actual redistribution terms.

All executable, DLL, extension and shader payloads require component coverage. Notices and an immutable component manifest are stored in `Data/licenses/`. Missing coverage fails assembly. The release retains artifact hashes and compiled-component provenance; reused components are not relabeled as rebuilt.

## Clean local preparation

Public packages force `licensed-scripthook-db-v1` for native metadata preparation. `native_binding_preparation.prepare_licensed(executable, storage_root)` downloads pinned licensed public metadata and its attribution into local state, validates it against the supported local executable and returns a fresh receipt. No private development table is copied or embedded. The first download requires Internet; a validated local result can be reused. Metadata coverage does not establish that every gameplay feature has been tested.

The installation reader and existing supervised preparation pipeline build the local item/model indexes. Reviewed bundled name/hash mappings provide display names for the supported executable; they are not installation coverage, ownership or application authority. Public packages use installation-driven `prepared` mode, which reports unresolved records instead of claiming complete physical compatibility. Menu opening does not start archive scans. No game assets, save, runtime binding table, private profile or process authority is distributed. Public builds reject private-input flags and path overrides; existing private builds retain their separate behavior.

Translated-only shader mode is supported without an empty replacement directory. It is explicitly unqualified for performance/fidelity parity with a tested replacement pack. A pack may be included only with its own reviewed license and matching-source provenance. Compatible shader/pipeline caches are generated locally and are never bundled.

CPU package checks establish layout, hashes, isolation and helper behavior. Root-level clean-state prewarm/launch and gameplay checks remain required before announcing a tested release.
