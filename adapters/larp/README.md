# LARP adapter source boundary

These three original GPL-3.0-or-later modules expose the runtime-side boundary
required by the trainer. They contain no game code, assets, headers, native
tables, catalogs, shader replacements or runtime binary. The source exporter
copies the canonical modules into this folder and records their exact original
paths and hashes. They are not a second independently maintained implementation.
Retain the root LICENSE/NOTICE and the external runtime's own notices.

**An unmodified stock LARP executable is not a supported trainer host.** Loading
an ASI from its mods folder does not establish the mapped-title callback, input
lease or current-process qualification. The renderer remains external. This
package does not reconstruct or redistribute a whole engine.

The original three modules remain byte-identical across the reviewed integration
and stable LARP v1.2.4 (`00af3db58c7dd218888584cac1f94c7232286f49`) source
integration. Earlier configured v1.2.3 used
`eb85fe362f24b4c7379e20e68ad657e33910d0b6`; the later private source base was
`5807999432e8636aa619180ee2defe1999cb8c0e`. This records source compatibility,
not a completed live qualification on v1.2.4. Start from a complete external
upstream revision and preserve its renderer, shader, synchronization and memory
implementations. Later revisions require call-site review and new live evidence;
a matching tag or a compiling adapter alone is not compatibility qualification.

## Startup: projectmandy_host.rs

Place the module at `apps/larp/src/projectmandy_host.rs` in the external source and
declare it in the Windows app module tree. After the title image has its imports,
stock patches, hooks and late-DLL loader installed, but immediately before its
single `spawn_main`, retain the image in the existing closure and call:

```rust,ignore
let base = image.base();
let image_bytes = image.info().size_of_image as u64;
let start = || unsafe {
    Arc::new(image).spawn_main(dlls, larp_hle::modules::placement::title_thread)
};
let main = unsafe {
    crate::projectmandy_host::before_title(base, image_bytes, exe, &hash, start)
}?;
```

`hash` is the runtime's existing original executable hash, not a guessed value.
Keep its normal join/return path unchanged. If a separately reviewed preparation
mode runs without gameplay, bypass addon loading there; do not inject a trainer
into a metadata acquisition helper. That helper lifecycle is an additional
runtime extension, not supplied by these three modules.

`PROJECTMANDY_HOST_DLLS` is an explicit semicolon-separated list of trusted
absolute DLL paths. Missing means the legacy `VICTORY_LOAD_DLLS` may be read;
explicitly empty disables the fallback. Stage the separately qualified core
before the original ProjectMandyHost.dll. Do not scan a mods folder or load a
second copy automatically. Configure external core/native bindings privately.

One callback alias is called per DLL: `victory_on_title_mapped`, otherwise
`project_mandy_on_title_mapped`. C ABI v1 `TitleInfo` is 32 bytes on x64:
u32 size/version; mapped image pointer at8; u64 mapped bytes at16; retained
UTF16 original executable path pointer at24. The struct is borrowed for the
call, loaded modules/path storage remain alive for process lifetime. This
callback identifies the mapped image; it grants no native mutation authority.

## Input: mod_capture.rs and addon_pad.rs

Place both modules beside the external runtime's `gameinput` submodules and
declare `mod mod_capture; mod addon_pad;` in `modules/gameinput.rs`. Expose:

```rust,ignore
pub(crate) fn addon_input_captured() -> bool { mod_capture::active() }
```

The addon publishes `Local\\ProjectMandy.InputCapture.v1.<current-pid>`, one
aligned atomic u64 containing a GetTickCount64 deadline; zero releases. A valid
deadline is strictly future and at most5000ms away. The consumer fails open on
absence, stale/malformed data or an unloaded/stalled addon. Bit63 is a reserved
legacy selective-page flag; current standalone F4 uses full capture. Preserve
the consumer's interpretation instead of treating the raw u64 as a boolean.

In the existing input polling path, retain each physical pad's normalized
button words **before** menu consumption. After SDL/XInput normalization and
before delivering title readings, combine the runtime menu/preload ownership
with `mod_capture::mode()`. Full capture must clear delivered gamepad states and
keyboard keys after keyboard-to-pad fallback/tap processing, not merely stop
Win32 keyboard messages. Discard pending mouse movement on ownership handoff.

Call `addon_pad::masks(raw_four_slots, ui_owned)` once per normalized poll.
`ui_owned` includes the runtime settings overlay, F4 capture, any other trainer
lease and a pipeline/startup input hold. This still notifies the addon to drain
held-button latches while another UI owns input. Subtract the returned mask only
from the corresponding slot's actual digital buttons. Preserve analog movement,
triggers, Menu/View and D-pad according to the module's explicit allowed mask.
The module pins only an already loaded `project_mandy.asi` and calls its optional
atomics-only `pm_trainer_gamepad_input_v1(count4, raw, consumed, flags)` export;
it never loads a plugin, invokes a title native or guesses an entity.

Also gate the runtime's direct mouse camera, map mouse update/hit-test and mapped
mouse-to-pad path with `addon_input_captured()` alongside its own settings-open
predicate. On the reviewed base these sites are in `mousehook.rs`, `mapmouse.rs`
and `modules/gameinput/mouse.rs`. Otherwise a visually open trainer can leak
mouse aiming or map clicks. These are call-site adaptations to upstream input
code, not replacement input backends. Preserve its normal focus/preload priority.

## Build and qualification

The minimal contract crate is for isolated CPU tests after exporting the source:

```powershell
cargo test --locked --manifest-path adapters/larp/Cargo.toml --target-dir <outside-source-adapter-tests>
```

For an actual host, integrate the modules/call sites in a separate external LARP
checkout and use that checkout's documented locked build. No recovered game
inputs are needed to compile the adapter; actual execution requires the user's
installation and separately qualified core/bindings. The public source tools do
not build or download that external renderer automatically.

First test addon disabled, then one explicit addon-enabled session. Verify exact
PID/creation/image/core/body contracts; F4 open/close and held-key release;
keyboard/controller/mouse non-leakage; cleanup and an ordinary action. Missing
qualification remains unavailable. Shared sources or unit tests do not grant
live appearance, arbitrary model, save or performance acceptance. Launcher
preparation/bootstrap, startup selection and graphics-setting extensions have
additional capability checks; these three boundary modules do not claim to
implement those optional runtime protocols.
