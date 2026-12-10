# ProjectMandy recipe packages v1

Status: implemented creator alpha for SDK **0.1.0**. Package execution is explicit
and uses the shared SDK. The built-in CLI host is the game-free simulator.

## Two documents

A source project contains `mandy.project.json`: package identity, human-readable
metadata, exact SDK/version, contexts, requested capability IDs, exact dependency
versions and an explicit `include` list.

A built ZIP contains root `mandy.mod.json`: the same information, with `files`
replacing `include`. Each file record contains its exact byte length and SHA256.
The JSON recipe is an inventoried entry, and its ID and used capability IDs must
match the manifest. Documentation can also be included.

```json
{
  "schemaVersion": 1,
  "id": "example.small-mod",
  "name": "Small Mod",
  "version": "0.1.0",
  "license": "MIT",
  "sdk": "0.1.0",
  "runtime": "recipe-v1",
  "entry": "recipe.json",
  "capabilities": ["world.snapshot"],
  "contexts": ["simulator"],
  "dependencies": {},
  "description": "An original synthetic example.",
  "include": ["recipe.json", "README.md"]
}
```

Recipe:

```json
{
  "schemaVersion": 1,
  "sdk": "0.1.0",
  "id": "example.small-mod",
  "steps": [
    {"id": "observe", "capability": "world.snapshot", "arguments": {}}
  ]
}
```

The registry validates actual action names and arguments. A manifest cannot add
a capability to a host or establish that a particular game item works. Capability
IDs and permission scopes are distinct: `world.snapshot` requires `world.read`.

## Bounds and rejection rules

- Exact SDK **0.1.0** compatibility, schema **1**, and `recipe-v1` runtime only.
- At most 8 MiB archive bytes, 16 MiB expanded payload, 256 inventoried files,
  1 MiB per payload file and 64 KiB manifest. The SDK further bounds a recipe to
  64 KiB and 128 steps.
- JSON, Markdown and text files only; UTF-8. No executable files, interpreter
  source, native libraries, dynamic imports or opaque binary payloads.
- Root manifest required; complete file allowlist and integrity checks. JSON
  duplicate keys, unknown manifest fields, non-finite constants, excessive
  nesting, archive encryption and unsupported compression are refused.
- No traversal, absolute paths, backslashes, drive prefixes, reserved Windows
  names, links, reparse points, case collisions or a file used as a directory.
- Package IDs are lower-case dotted/hyphenated names; package/dependency versions
  are exact `major.minor.patch`. No online resolution or dependency downloads.

These bounds constrain this format and prevent accidental code execution by its
manager. They are not an OS sandbox, malware certification or a guarantee about
every interpreter/library bug. A process running with the user's own account can
still tamper with their files. Integrity is rechecked at each enable and run.

## Local lifecycle

The store has `packages/<id>/<version>/`, `package-data/<id>/` and an atomically
published `package-state.json`. User data is never inside immutable package
versions. Operations serialize through a process-released OS file lock.

1. **Inspect** reads the bounded archive without extracting or executing it.
2. **Install** writes a new owned staging directory, verifies it, then renames it
   into a new immutable version. Installation leaves the package disabled.
3. **Enable** requires an explicit context and exact approval of the registry's
   permission scopes. Dependencies must already be installed and enabled at their
   exact versions for that context. Cycles and conflicts are refused.
4. **Run** revalidates the manifest, every content byte, dependencies and stored
   approvals, then passes the immutable recipe to the shared SDK. Preview is the
   default; execution must be explicit.
5. **Disable** changes future selection only. It refuses to break an enabled
   dependent package. It neither deletes data nor claims to unload a live client.
6. **Rollback** selects a previously approved immutable version and rechecks its
   dependencies, context, permissions and contents. It does not undo game saves
   or arbitrary gameplay state.

An enabled dependency cannot be upgraded out from under a package that pins it.
The first manager validates dependency order; it does not implicitly execute
dependency recipes.

If files commit but the state write fails, the manager reports an error and keeps
the unregistered version. `package recovery` reports unregistered versions and
interrupted staging without deleting them. Explicitly installing the identical
archive can reconcile a complete unregistered version. Different content is
never silently substituted. A failure before the files commit may leave owned
staging for inspection; it is never automatically promoted.

## Validation performed

The synthetic suite covers archive integrity/path errors, exact-version
compatibility, permission/context refusal, dependency cycles/conflicts,
installation without execution, interrupted publication/reconciliation,
disable/rollback, per-package data preservation and concurrent-manager refusal.
The starter was run against the actual SDK and simulator and produced nine
correlated completed receipts with zero remaining owned resources/clients.

Live package installation into a gameplay host, native plugins, Lua, signed
remote catalogs and automatic updates are outside this revision. Those need
their own interfaces and qualification before being advertised.
