# Local model rejection metadata

An installation-produced `ProjectMandy.UserModels` version1 row may include
`spawn_blocked_reason`: an optional string of at most384 printable UTF-8 bytes.
Control characters, non-string values and longer text are refused. Omission or
an empty string preserves the previous behavior. This field reports a concrete
local qualification failure; it contains neither a process pointer nor mutation
authority. Model identities and discovered data remain outside source control.

A rejected model keeps its stable action ID and original metadata. It appears
under Character → Models & animals → Animals & NPCs → Advanced → Unavailable
models, with the exact reason available through Details. It is excluded from
ordinary animal/human categories, named search and both automatic and saved
favorites. Adding it as a new favorite is refused; an existing saved favorite
can still be removed without changing the stored model record.

The rejection is checked before appearance adapters, player transformation or
World spawning callbacks. World's raw model browser also moves rejected entries
to Unavailable models under its Advanced route. The direct player and World
adapters cross-check known ped rejections for the same full model identity, so
using a different action ID cannot bypass a recorded rejection. This does not
classify any species or name pattern as unsafe. A model registered as a ped is
not automatically qualified for every native component, behavior or player role.

Synthetic tests use invented identities and names to verify parsing, category,
search, favorites, Details, direct-ID and World callback protection. A healthy
invented fish remains available. The test suite does not create game actors.
The integration owner writes actual findings into a new private index generation
and performs live UI acceptance. No rejected game model or recovered table is
embedded in this implementation.
