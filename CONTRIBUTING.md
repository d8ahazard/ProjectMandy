# Contributing to ProjectMandy

ProjectMandy is an evolving single-player trainer and modding framework. Its
current Windows adapter is qualified against a specific executable/runtime
profile; another host or game needs its own adapter and evidence.

## Useful contributions

Improve labels and setup instructions, suggest a creative workflow, write an
original example, report a reproducible problem or fix a concrete controller/
adapter defect. Useful feedback does not require programming expertise or a
private runtime upload.

The trainer's shared action model, typed transport, actor/process checks and
cleanup ownership are the extension points. There is no stable general-purpose
Lua/plugin SDK or unrestricted native-call endpoint. Discuss broader interface
changes before adding another runtime or trainer presentation.

## Evidence and implementation

- Explain the trigger, expected result and actual behavior. For live results,
  record the source/runtime revision, supported executable profile, action,
  observed outcome and whether owned cleanup completed.
- Preserve exact native cell contracts, process/title fingerprints, model/actor
  checks, asynchronous correlation and resource/task ownership.
- Keep metadata discovery, readable naming, ownership, compatibility, native
  acceptance, readback and visible gameplay evidence distinct.
- Use synthetic fixtures for meaningful state/transport regressions. A passing
  compiler or mock is not a live fit, animation, physics or persistence test.
- Keep stable action IDs when simplifying visible labels. A pending/uncertain
  mutation is not permission to resend it.
- Bound background work and keep disabled features quiet. Restore only the
  state/resources the controller actually owns; do not overwrite unrelated
  story, wardrobe, camera or input state.

See [feature status](docs/FEATURE_STATUS.md) and [setup](docs/GETTING_STARTED.md).
Build outputs stay outside source. One owner coordinates its exact game process;
do not rebuild/reload native host components while that game is running.

## Source and data boundary

Do not submit game binaries/archives, models, textures, shaders, audio, saves,
voice datasets, extracted catalogs/localization, native-binding tables, cipher
key/table dumps, decompilation or private runtime logs. Local generated inputs
and current-session qualification remain outside the repository. Small original
interoperability constants and fingerprint checks require review; they do not
justify importing a recovered table or game fixture.

Share sanitized steps and concise diagnostics. A private test package or whole
session directory is not an appropriate issue attachment. SFW UI images can help
explain a bug; crop personal details and keep captures out of source archives.

## Attribution and licensing

Authored contributions use the project's GPL-3.0-or-later terms. Preserve
[LICENSE](LICENSE), [NOTICE.txt](NOTICE.txt), component licenses, author credits
and required source obligations. Identify donor revision and the actual adapted
files when importing licensed work. Never copy unlicensed material or imply that
a dependency's implementation is original ProjectMandy work.

The external core/runtime and optional save tooling remain separately configured.
The catalog reader has its own combined GPL-3.0-only scope and retained MIT/GPL
notices. Binary dependencies, artwork and generated private inputs need separate
payload review before any public distribution.

## Packages

Public packages use an explicit reviewed allowlist, content checks and a hashed
manifest. Adding a source file does not automatically approve it for export.
Build tools in a public source snapshot must work without private worker history,
machine-specific checkpoints or internal build receipts. Keep the development
integration gate separate from that public build path.

Release claims should match the evidence in that release. Keep experimental,
verified and unavailable features visible rather than promising universal
coverage, stable FPS or save persistence. Publication decisions remain with the
maintainer; preparing an archive does not publish it.
