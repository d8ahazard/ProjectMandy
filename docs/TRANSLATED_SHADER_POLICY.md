# Explicit translated-shader policy

Existing profiles keep `shader_policy: replacement-pack` by default. Their
external replacement inventory, file fingerprints and path guards remain in
force. No current private test profile or its defaults are changed.

An explicitly selected `shader_policy: translated-only` uses the supported
runtime setting `LARP_SHADER_REPLACE=0`. It needs no replacement folder or
inventory. This is not an empty-directory workaround. The backend profile,
portable manifest and prepared session retain the policy. Preparation and launch
progress include a nonblocking warning that performance and fidelity are
unqualified without the replacement pack.

```text
pm_larp_backend.py prepare ... --shader-policy translated-only
```

A translated-only portable omits replacement payloads entirely. Relocation
preparation creates no empty dependency folder and uses a distinct default cache
suffix. Each policy now uses a stable cache folder across runtime updates;
existing EXE-hash folders are retained. An explicit user cache override remains
explicit. Native shader/settings and GPU/driver checks still reject incompatible
entries; a changed executable or dependency path can invalidate the faster warm
manifest without deleting the underlying cache. A manifest cannot merely rename
a package containing replacement payloads as translated-only: verification
rejects that contradiction.

The policy only removes that shader-pack prerequisite. It does not generate
native bindings, clear unrelated external binary redistribution, remove private
metadata or establish playable rendering. Compatible runtime support and an
actual translated-only preload/gameplay pass remain required for qualification.
Synthetic tests exercise profiles, inherited-environment override, package
omission, relocation, notices and unchanged replacement-pack hash enforcement;
no host process or GPU is launched by them.
