# Sandbox controls: implementation and qualification

The standalone trainer has original bounded no-clip, script-camera and owned-target controllers in `src/trainer/sandbox_motion.hpp`, with native cell adapters in `sandbox_native.hpp`. They are source/CPU tested, not live qualified by their presence.

Plugin integration (owned by the integration worker): construct `NativeSandboxPort` with `NativePort`, the actual size-gated `HostApi`, a fresh `SandboxQualification` callback and an optional callback identifying still-tracked trainer-spawned entities. Construct `SandboxController` with that port. Call `advance(now, keyboard.input(), trainer_menu_open)` on the normal owning script callback. Forward keyboard down/up into `SandboxKeyboard`; clear keys on loss of focus/unload. WASD moves, E/Q rises/descends, arrows turn the free camera, Shift accelerates and Ctrl slows. The open F4 menu pauses sandbox motion. Call `stop` and continue advancing cleanup before releasing the controller or unloading.

Menu actions: `set_noclip(bool,now)`, `set_free_camera(bool,now)`, `hold_target(now)`, `release_target(now,throw_speed)` (zero means release), `stop(now)` and explicit `recover(now)`. `blocked(mode)` supplies the actionable prerequisite; `cleanup_pending`, `verified`, `mode` and `message` distinguish desired settings, physical confirmation and recovery. Speed accepts 1–100 m/s and FOV 15–110 degrees.

The qualification callback binds a nonzero current-process token. `entity_reads` requires the existing current-player/entity profile; `pose` requires navigation plus benchmark camera proof. New `collision`, `camera`, `targeting` and `velocity` groups are checked with `tools/sandbox_qualification.py::verify(reader,title,table,GROUP)`, using the current process and stable original native spans. The helper neither invokes natives nor confers live physics acceptance. Never turn flags on merely because native names exist.

Free camera additionally requires an independently qualified API 1.10 host and `owner_tick=true`; the adapter checks both HostApi size and function presence, then requires a successful owner-script tick at creation/destruction. It refuses to start over an existing script/cutscene camera. Its own camera is independently checked for existence, rendering and placement. A takeover stops the controller without globally disabling the replacement camera. The old 184-byte core remains explicitly unavailable for free camera.

No-clip is initially on-foot only. It captures the original freeze and collision settings, preserves tasks on coordinate writes, permits one unacknowledged movement, bounds frame delta and world coordinates, and restores captured settings on disable/handoff. Gravity is not guessed or blindly reset. The donor reports ped-height offsets when moving frozen actors; this implementation stops on unacknowledged movement rather than accumulating an unverified correction. Live movement remains a required acceptance check.

Telekinesis can consider qualified local objects, vehicles and non-player NPCs through a temporary manipulation lease. Existing world-target, dynamic-physics and actor/process checks reject networked, mission-protected, static, attached, streaming or otherwise ineligible entities; player/occupied-player-vehicle restrictions remain explicit. No network-ownership-stealing native is called. Metadata or an entity pointer alone does not establish eligibility. Release restores captured collision/freeze; throw requests one bounded velocity change only after restoration readback. The velocity setter returning is not proof that a throw occurred.

Interrupted operations retain ownership and recovery state. A timeout never resubmits a submitted placement, destroy, grant or throw. Missing subject readback is not treated as proof of deletion. A process/model/generation mismatch refuses restoration to an unrelated replacement.

References: reviewed GPL-3.0-or-later ScriptHook VI source at `bfb9a3e3b48bc6299fcce8296d1768f9ef941de9` demonstrates native camera cells, owner-tick requirements and task-preserving movement. Controllers/adapters here are original; no generated native catalogs, model lists, assets or donor core are embedded. Existing `licenses/scripthook-vi/LICENSE` and `NOTICE.txt` retain donor attribution.

## Latest acceptance boundary

The current addon passed CPU/native-contract checks, but Windows refused
desktop input during the integrated acceptance pass. Aimed hold/throw/blast,
jump/dash/hop, and playable-model controls therefore remain WIP and physically
untested in that pass. Successful typed menu navigation and qualified native
spans do not substitute for visible movement, input and cleanup acceptance.

## Shared powers input contract

F2 equips the qualified powers kit. The on-screen hints are the game's own
prompts. Keyboard play also listens for single unused keys: O grab/drop, U
throw or force blast, N pull, Page Down/Up distance, F11 reticle teleport, Y
air dash, semicolon Force Slam, and apostrophe force push. F12 is animal
charge. R stays with the game. F stays with doors and interact. F4,
Telekinesis, Keyboard controls changes one key at a time; Enter starts the
change and Esc cancels. The chosen keys are saved beside the addon home as
keyboard-bindings.txt.

Controller bindings use one shared table: Y grab/drop; X push/throw; RB+Y pull;
LB/RB distance while holding; LB+Y reticle teleport; LB+RB dash; RB+X Force Slam;
LB+X push; normal A jump with qualified human-only boost; B holster.
LB+A remains an optional native-jump alias. The native prompt glyph follows the
game's binding for that button. Dash is included only after a qualified
airborne actor read confirms it is available.
Animal flight is left to the original body controls; the kit does not apply a
human jump boost to animals.

## Control hints

Which native prompts show is set by `control-hints.json` in the trainer
settings folder (`PROJECTMANDY_USER_SETTINGS_DIR`, otherwise
`%LOCALAPPDATA%\ProjectMandy\trainer-settings`). The plugin writes the default
table there on first start and reloads the file within a second of each save.
A file that fails validation is reported and the previous table stays in use.

Each hint names an `action`, an optional built-in `label`, an `order`, and a
`when` list of conditions; `!` excludes a condition. Conditions are
`equipped`, `holding`, `aim_grabbable` (the aim probe found a target Grab
accepts), `aim_surface` (the aim probe hit something within
`teleport_max_metres`), `airborne`, `dash_ready`, `jump_ready`, `animal`,
`animal_combat` and `animal_charge`. Power actions always use the chord that
dispatches the power, so a hint cannot show a button that does nothing. Only
`jump` and the animal attacks, which the game performs itself, accept an
`input` override. A button the game refuses to bind is dropped from later
sets and reported, rather than hiding every hint.

Options: `max_visible`, `contextual` (attribute 37), `contextual_limit`,
`one_per_button`, `poll_ms`, `show_after_ms` / `hide_after_ms` (aim and body
readings must hold for this long before the hints follow) and
`teleport_max_metres`. The attribute-37 path appends to a four-slot engine
list without a bounds check, so `contextual_limit` defaults to 4; it can be
raised for testing.

F4, Telekinesis, Control hints shows every row with its live state: shown,
hidden and why, refused by the HUD with the engine's reason code, or
flickering with a change count. The same data is in the status reply under
`control_hints` and in `control-hints-live.json` in the addon home. The HUD
state is read from the engine's own prompt records for our handles only.

Animal Attack uses the native attack and melee glyphs, which follow the game's
own keys. Separate Charge uses the charge key on a keyboard and the RB+B chord
on a controller. Ordinary X/native melee is not an automatic Charge request.

`powers_kit.bindings` includes readable action, controller chord, explicit alias,
native action names, qualification, held-target context and input ownership.
Unavailable input is reported without claiming that a target or movement is safe.

Native prompt storage accepts twelve registrations, but this is not evidence of
twelve simultaneous visible hints. Holding a target used to register eight
contextual prompts, past the four-slot list described above, and the prompts
cycled. No overlay, rotation, arbitrary prompt flags or weakened teleport
landing checks are used.
