# GTAMCP

In the portable launcher open **Advanced** and check **GTAMCP**. The launcher starts a local named-pipe service. Uncheck the box or exit the launcher to disconnect it. Each launcher starts with access off. The service waits for one qualified game in the launcher's own profile. The stdio adapter can stay connected through a restart.

Use the included `Data/python-runtime/python.exe` as the MCP client command. Pass `-I`, `-B`, the absolute path to `Data/tools/gtamcp.py`, and, for a custom profile, `--state-root` followed by the absolute profile directory. Use the same Windows account as the launcher. Do not pass `--serve` to the client. Keep the profile private. Agents with access to this profile can affect the current game and changes may survive a save.

| Tool | Usage |
| --- | --- |
| game_status | Confirm the process, registered inputs and function counts. |
| game_search | Supply a term and an offset starting at zero. Results separate source menu IDs, visible rows, typed calls and discovery-only names. |
| game_control | Register a named input after checking the local game registry. |
| game_console | Send a single command from the [console guide](LIVE_CONSOLE.md). Try `observe`, `show input_capture` or `read partner GET_ENTITY_SPEED`. Use `poll` for a pending menu job. |
| game_native | Pass a qualified name and typed arguments. For example, use `{"name":"GET_ENTITY_COORDS","args":["player",true]}`. |

Use an isolated save. Start with observations, change one thing, then check the effect. Native completion alone cannot verify gameplay. Actions can interrupt tasks or crash the game. Entity arguments accept player, partner or the player's vehicle. Confirm the entity is appropriate for that specific function. Vectors are arrays of three numbers. Memory inspection is restricted to the verified title image. Unknown signatures, raw pointers, network operations, arbitrary memory writes and script injection are outside this interface.

No browser, cloud service or externally listening port is required. The launcher owns the broker process. The stdio adapter exchanges bounded JSON messages with it over an authenticated Windows pipe. If the game closes, the next request looks for the new process. A client timeout does not cancel an action already sent to the trainer. Check state before retrying.
