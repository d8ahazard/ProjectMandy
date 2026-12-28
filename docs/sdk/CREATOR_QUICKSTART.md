# Make your first Mandy mod

The creator preview contains Mandy SDK **0.1.0**, a game-free simulator and a
small declarative package format. Start here before using a live adapter.
Everything in this walkthrough uses original synthetic data. No game files,
extracted catalogs, saves, credentials or graphics compilation are required.

## Run the starter

From a source checkout with Python 3.10 or later:

```powershell
python tools/mandy.py demo
python tools/mandy.py demo --execute
```

In a portable containing the creator tools, use its included interpreter:

You can also open **Advanced → Creator tools** in ProjectMandy_Launcher.exe, then choose
**Run simulator demo**. The window shows elapsed progress and the actual result.
This uses the same bundled starter and never starts or attaches to a game.

```powershell
Data/python-runtime/python.exe -B Data/tools/mandy.py demo --execute
```

`demo` previews the plan. `demo --execute` explicitly runs the bundled synthetic
example. It changes simulated panel/scene state, queries a synthetic catalog,
reads an event and cleans up. The report shows nine correlated receipts and
final ownership counts. This is a **headless simulator**, not an in-game panel,
renderer or evidence that a live adapter supports the scene APIs.

The example has no arbitrary Python or Lua code. Open
`examples/creator-starter/recipe.json`, change the welcome text and cube position,
then run it again. The file is an ordered series of typed SDK calls. The first
format deliberately has no loops, expressions, external imports or filesystem
commands. Hot reload of live scripts is not part of this revision.

## Build a shareable package

`mandy.project.json` describes the package and lists exactly which original files
to include. The builder reads those files, computes their SHA256 values and
writes a root `mandy.mod.json` in the archive. It does not alter the project.

```powershell
python tools/mandy.py package build examples/creator-starter --output "$env:TEMP/creator-starter.mandy.zip"
python tools/mandy.py package inspect "$env:TEMP/creator-starter.mandy.zip"
```

Use a new output filename for another build. A published version must not be
reused with different content. Identical inputs produce identical ZIP bytes.

## Install, approve and run

The manager defaults to the user's ProjectMandy storage root under `creator/`.
`PROJECTMANDY_DATA_DIR` selects the shared storage root; `--root` selects an
explicit creator-store directory for an individual command. Package files and
per-package user data are stored separately, outside the application.

```powershell
python tools/mandy.py package install "$env:TEMP/creator-starter.mandy.zip"
python tools/mandy.py package list
python tools/mandy.py package enable example.creator-starter --version 0.1.0 --context simulator --approve ui.panel --approve catalog.read --approve scene.owned --approve world.read --approve events.read
python tools/mandy.py package run example.creator-starter
python tools/mandy.py package run example.creator-starter --execute
python tools/mandy.py package disable example.creator-starter
```

Installation is inert and disabled by default. Enabling selects a version for a
future explicit run; it does not start a game, inject code or grant arbitrary
native access. The selected context and exact permission list are rechecked
before running. `package run` is a preview unless `--execute` is present.

The starter supports **simulator** only. The CLI currently runs recipes in the
simulator; it does not silently connect to a running game. A live adapter must
declare and qualify the required capabilities independently. Do not replace
synthetic model IDs with guessed game hashes.

## Understand a result

- Exit **0** means a valid inspection, plan or completed run.
- Exit **2** means refusal, validation failure or explicit execution failure.
- Exit **3** means accepted/pending/indeterminate work or incomplete cleanup.

A pending result is not permission to repeat a mutation. Keep its request ID and
reconcile it through the SDK's job/status contract. The first recipe executor
stops at a pending result and does not run later steps. It does not promise an
automatic rollback of gameplay changes.

Each run closes its scoped SDK client, and the report includes the actual host
cleanup result. Disabling an installed package affects future runs; a running
client still needs its own lifecycle cleanup. Native plugin isolation and a
general-purpose scripting VM are not offered by this data-only package format.

## Continue building

- [Generated API reference](../../sdk/API_REFERENCE.md)
- [Package format and lifecycle](PACKAGE_FORMAT.md)
- [Manifest JSON schema](../../sdk/mod-manifest.schema.json)
- [Starter project](../../examples/creator-starter/README.md)

Keep originals, scripts and recipes that you have permission to share in a
package. Do not add game assets, extracted catalogs, saves, private profiles or
credentials. Format validation is not a legal/content review.
