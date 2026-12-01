# Developer setup

Project Mandy is currently a source preview for developers with an independently
configured, compatible local runtime. These instructions describe the actual
boundaries of this checkout; they do not supply the game or a ready-made runtime.

## Prerequisites

- Windows x64, Python 3.10 or newer and Git.
- MSVC with C++20 support and a Windows SDK. The trainer builder looks for
  `cl.exe` on PATH; run it from an x64 developer shell.
- A separately installed compatible Victory host and ScriptHook runtime.
  Project Mandy does not fetch, copy into source or redistribute the core, SDK
  helpers, sample trainer or native-binding tables.
- Your own title installation matching the measured `1794606036` profile, plus
  private native bindings and process-qualified metadata for that installation.
- For the host DLL, an external MinHook source/include directory and x64 static
  library. Preserve its license with a binary distribution.

The optional save engine is external and pinned. Its setup helper supports an
explicit destination outside this source checkout:

```powershell
python tools/setup_save_engine.py --destination <external-dependency-directory>
```

The save worker accepts `PROJECT_MANDY_SAVE_ENGINE` for that dependency. Retain
the dependency's Story Workbench `LICENSE`, `NOTICE` and attribution with any
corresponding derivative distribution. Runtime data and dependency checkouts
must stay outside this repository.

## Build boundaries

```powershell
python tools/build_trainer.py --out <external-trainer-build-directory>
python tools/build_host.py --output <external-host-build-directory>
```

The trainer command builds the authored ASI and CPU contract fixtures. The host
command builds the authored DLL separately from Victory. **The host builder
still pins a developer-specific MSVC/SDK installation and MinHook paths.** Inspect
and adapt those local inputs before attempting it on another machine. Other
helpers still use a development-cache default; a portable configuration layer is
not complete. These commands alone do not establish gameplay compatibility.

Do not rebuild a host or run a preload/GPU test while a game is alive. Keep one
coordinating process responsible for launching/stopping its exact owned session.

## Launch prerequisites

`tools/project_mandy.py configure` currently reads an already verified local
checkpoint receipt and launch plan. A profile also identifies the external host,
core, native bindings and authored addon by exact paths/hashes. The launcher
checks those inputs and creates a fresh private checkpoint copy per run.

That verified checkpoint, its receipts and its metadata are not public payloads.
The default `Start-ProjectMandy.cmd` therefore is not a fresh-install wizard.
You must establish a compatible private profile and qualification evidence first;
do not invent a successful receipt or bypass the title fingerprints to launch.

Qualification tools accept explicit `--state` and, where applicable, `--exe`
paths. Consult each tool's `--help`. Keep generated catalogues, recovered text,
logs and snapshots outside source. No public sample profile points to a shared
game installation, and no save is bundled.

## First bounded test

After your compatible session is fully loaded, open F4 and inspect the status.
Use the simple Character/Wardrobe controls first; keep diagnostics and experimental
actions separate. Let accepted asynchronous operations and cleanup finish before
changing the actor or travelling. A native accepting a request is not a visual
pass. Record the exact source revision, title profile, scene, expected result,
actual result and cleanup status.

Save inspection/staging works on frozen copies. Do not deploy an edited save to
your original save directory. General edited-save reload acceptance remains
unqualified; see [save worker details](save_worker.txt).

## Existing automation

`tools/menu.py` sends bounded menu actions to an exact owned session and waits
for the matching request/job result. It does not expose unrestricted native calls
or load arbitrary scripts. Action IDs and diagnostics can still change during
this source preview. Read-only status is a useful starting point:

```powershell
python tools/menu.py status --state <private-session-state.json>
```

Use synthetic fixtures for transport and model changes; use separate live
qualification for visual/gameplay claims. Keep runtime evidence private and
share concise sanitized reproductions in public issues.
