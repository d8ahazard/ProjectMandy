# Connect to your own running session

The first live adapter implements session inspection, trainer menu open/close,
and qualified health read/refill. The simulator supports additional synthetic
scene, panel, event and catalog capabilities. Its results are not live evidence.

Use an explicit, immutable launch receipt from the application you started.
`LiveHost` checks the process creation time, executable identity and checksum,
owned trainer directory and unchanged receipt. It does not search for a process
or read game memory. Unsupported or unqualified sessions refuse actions.

```powershell
python tools/sdk_session.py --session "path/to/launch.private.json"
python tools/sdk_session.py --session "path/to/launch.private.json" --action health
```

These commands inspect only. An explicit `--action refill` additionally grants
the character modification scope, reads fresh health, refreshes the SDK session,
and submits one actor-pinned refill. The gameplay thread validates the actor
and observation revision before invoking the existing trainer action. Completion
requires a newer, agreeing health readback for that actor.

The portable equivalent uses `Data/python-runtime/python.exe -B` and
`Data/tools/sdk_session.py`. No system Python installation is required.

The Python entry point is `projectmandy_host.LiveHost`. Supply the host to the
same `projectmandy_sdk.Client` used by the simulator. Permission grants are
explicit, and the host defaults to read/UI scopes. Its capability report is the
authority for this adapter; a registry entry alone grants nothing.

Exit 3 means an original operation or cleanup is unresolved. Preserve the
receipt ID and the in-process client for reconciliation; do not repeat a refill
or rerun a recipe to resolve a timeout. The small inspection CLI is not a durable
cross-process job manager. All session receipts and reports stay private.

## Agent play over MCP

`tools/mandy_mcp.py --receipt <launch.private.json>` serves the Model Context
Protocol over stdio for the same owned session. Its tools capture a fresh
native frame, drive the trainer menu (page, activate, set), read status
sections, and send native PAD steps (`move`, `pad`). PAD steps need a private
session whose profile sets `diagnostic_live_input` to an absolute file path and
grants the diagnostic action lease; public releases refuse it. Every call
first checks the receipt's exact process identity and sends nothing once that
process has ended. `--call <tool> --args <json>` runs one tool from a shell.

Scopes protect cooperative SDK clients. This local API is not an OS sandbox
against other software running as the same user or native plugins. Gameplay
actions continue through the shared trainer on its owning thread. There is no
unrestricted native execution or remote network service.
