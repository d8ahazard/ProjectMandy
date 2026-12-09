# Native binding preparation

The public portable uses `licensed-scripthook-db-v1`. Setup fetches the pinned ScriptHook VI NativeDB and CC-BY-4.0 license from their immutable upstream revision, checks their digests, validates the installed executable identity and executable-section bounds, then checks active handler IDs against the local file. Definitions, license, attribution and cache receipts remain in the configured local storage root; the table is not bundled with the app or source.

The current measured database has 6,829 records: 6,827 active handlers and two denied entries. The 128 independently authored ProjectMandy contracts are cross-checked. Five appearance aliases absent from the authored subset are available through this licensed definition set. `appearance_ready` means binding availability only; native gameplay and physical appearance qualification still run for the fresh process.

The prior `qualified-local-generation-v1` mode remains available for development. It derives only the authored subset, reports missing appearance contracts and cannot establish full trainer readiness. `required-file` remains a private/developer compatibility mode with the original file hash checks. Neither is the public default.

Missing, corrupt, redirected or unsupported input fails with a bounded explanation. No failed download, timeout or cache entry grants mutation authority or licenses invented semantic mappings.
