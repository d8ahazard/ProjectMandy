//! Optional atomics-only addon routing after pad, keyboard and tap normalization.
//! Never loads an addon or calls a title native. Missing/stale addon fails open.

use std::time::{Duration, Instant};

const PADS: usize = 4;
// GameInput's normalized digital bits, not XInput wButtons values. Deliberately
// excludes Menu/View, D-pad, triggers and all analog axes.
const ALLOWED: u32 = 0x4 | 0x8 | 0x10 | 0x20 | 0x400 | 0x800 | 0x1000 | 0x2000;
type Context = unsafe extern "C" fn(u32) -> i32;
static CONTEXT: std::sync::OnceLock<Context> = std::sync::OnceLock::new();

/// Settings and vehicle ownership are read by the addon's keyboard callback.
/// Without the pinned companion export or a fresh grant all axes remain blocked.
pub(super) fn context(settings: bool, seated: bool) -> bool {
    if CONTEXT.get().is_none() { let _ = callback(); }
    CONTEXT.get().is_some_and(|publish| {
        // SAFETY: the exact, process-pinned export below, flags only, no pointers.
        unsafe { publish(u32::from(settings) | (u32::from(seated) << 1)) == 1 }
    })
}

type Callback = unsafe extern "C" fn(u32, *const u32, *mut u32, u32) -> i32;

#[derive(Default)]
struct Lookup {
    callback: Option<Callback>,
    next: Option<Instant>,
}
impl Lookup {
    fn resolve(
        &mut self,
        now: Instant,
        find: impl FnOnce() -> Option<Callback>,
    ) -> Option<Callback> {
        if self.callback.is_some() {
            return self.callback;
        }
        if self.next.is_some_and(|at| now < at) {
            return None;
        }
        self.next = Some(now + Duration::from_secs(1));
        self.callback = find();
        self.callback
    }
}

/// The buttons of the title's one gamepad the addon takes. Runtime overlays
/// and preload retain priority; the addon is still told while UI owns input,
/// so its mode and held-button latches drain without stealing keys.
pub(super) fn mask(pad: u32, ui_owned: bool) -> u32 {
    joined_mask(pad, ui_owned, callback())
}

/// The host's pads, the script and the keyboard are already one gamepad
/// (`merged`, `with_keys`); the callback ABI keeps its four words, the
/// joined pad in word zero and the others empty.
fn joined_mask(pad: u32, ui_owned: bool, callback: Option<Callback>) -> u32 {
    route([pad, 0, 0, 0], ui_owned, callback)[0]
}

fn route(raw: [u32; PADS], ui_owned: bool, callback: Option<Callback>) -> [u32; PADS] {
    let Some(callback) = callback else {
        return [0; PADS];
    };
    let mut output = [0x91a2b3c4, 0, 0, 0, 0, 0x5e6f7081];
    // SAFETY: only the fixed, pinned original addon export is accepted. It may
    // read four raw button words and write four masks; flags1 means UI-owned.
    // Its implementation is atomics-only, usable from this host polling thread.
    let status = unsafe {
        callback(
            PADS as u32,
            raw.as_ptr(),
            output.as_mut_ptr().add(1),
            u32::from(ui_owned),
        )
    };
    if ui_owned || status != 0 || output[0] != 0x91a2b3c4 || output[5] != 0x5e6f7081 {
        return [0; PADS];
    }
    std::array::from_fn(|slot| output[slot + 1] & raw[slot] & ALLOWED)
}

#[cfg(windows)]
fn callback() -> Option<Callback> {
    use std::{ffi::c_void, sync::Mutex};
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GetModuleHandleExW(flags: u32, name: *const u16, module: *mut *mut c_void) -> i32;
        fn GetProcAddress(
            module: *mut c_void,
            name: *const u8,
        ) -> Option<unsafe extern "system" fn()>;
        fn FreeLibrary(module: *mut c_void) -> i32;
    }
    static LOOKUP: Mutex<Lookup> = Mutex::new(Lookup {
        callback: None,
        next: None,
    });
    let mut cache = LOOKUP.lock().unwrap_or_else(|e| e.into_inner());
    cache.resolve(Instant::now(), || {
        let name: Vec<u16> = "project_mandy.asi\0".encode_utf16().collect();
        let mut module = std::ptr::null_mut();
        // SAFETY: fixed already-loaded module name; acquires one temporary
        // reference. In particular this is not LoadLibrary or a path from input.
        if unsafe { GetModuleHandleExW(0, name.as_ptr(), &mut module) } == 0 {
            return None;
        }
        // SAFETY: module is referenced across lookup and the optional pin.
        let found =
            unsafe { GetProcAddress(module, c"pm_trainer_gamepad_input_v1".as_ptr().cast()) };
        let result = found.and_then(|function| {
            let mut pinned = std::ptr::null_mut();
            // SAFETY: PIN only after finding the versioned export in this
            // referenced module. Cached executable code cannot later unload.
            if unsafe { GetModuleHandleExW(1, name.as_ptr(), &mut pinned) } == 0 || pinned != module
            {
                return None;
            }
            // SAFETY: the same pinned module owns this versioned scalar-only export.
            if let Some(context) = unsafe { GetProcAddress(module, c"pm_trainer_input_context_v1".as_ptr().cast()) } {
                // SAFETY: exact extern C signature in ProjectMandy's plugin.cpp.
                let _ = CONTEXT.set(unsafe { std::mem::transmute::<unsafe extern "system" fn(), Context>(context) });
            }
            // SAFETY: exact optional C ABI declared above; exported original
            // addon code, with the module now pinned for process lifetime.
            Some(unsafe { std::mem::transmute::<unsafe extern "system" fn(), Callback>(function) })
        });
        // SAFETY: releases only our temporary reference; successful PIN remains.
        unsafe {
            FreeLibrary(module);
        }
        result
    })
}

#[cfg(not(windows))]
fn callback() -> Option<Callback> {
    None
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::atomic::{AtomicU32, Ordering};
    static CALLS: AtomicU32 = AtomicU32::new(0);
    static UI_CALLS: AtomicU32 = AtomicU32::new(0);
    unsafe extern "C" fn consume_all(count: u32, _: *const u32, out: *mut u32, flags: u32) -> i32 {
        assert_eq!(count, 4);
        CALLS.fetch_add(1, Ordering::Relaxed);
        assert!(flags <= 1);
        for i in 0..4 {
            unsafe {
                *out.add(i) = u32::MAX;
            }
        }
        0
    }
    unsafe extern "C" fn inactive(_: u32, _: *const u32, out: *mut u32, _: u32) -> i32 {
        for i in 0..4 {
            unsafe {
                *out.add(i) = u32::MAX;
            }
        }
        -1
    }
    unsafe extern "C" fn menu_owned(count: u32, _: *const u32, out: *mut u32, flags: u32) -> i32 {
        assert_eq!(count, 4);
        assert_eq!(flags, 1);
        UI_CALLS.fetch_add(1, Ordering::Relaxed);
        for i in 0..4 {
            unsafe {
                *out.add(i) = u32::MAX;
            }
        }
        0
    }
    unsafe extern "C" fn chord(_: u32, raw: *const u32, out: *mut u32, _: u32) -> i32 {
        for i in 0..4 {
            unsafe {
                *out.add(i) = if *raw.add(i) & 0x3000 == 0x3000 {
                    0x3000
                } else {
                    0
                };
            }
        }
        0
    }
    unsafe extern "C" fn overrun(_: u32, _: *const u32, out: *mut u32, _: u32) -> i32 {
        // Fifth word is an intentionally allocated adjacent canary, not OOB.
        unsafe {
            *out.add(4) = 0;
        }
        0
    }
    #[test]
    fn absent_and_inactive_addons_preserve_every_button() {
        assert_eq!(route([u32::MAX; 4], false, None), [0; 4]);
        assert_eq!(route([u32::MAX; 4], false, Some(inactive)), [0; 4]);
    }
    #[test]
    fn only_explicit_normalized_bits_of_each_actual_slot_can_be_consumed() {
        let raw = [u32::MAX, 0x4 | 0x2, 0x400 | 0x80, 0];
        assert_eq!(
            route(raw, false, Some(consume_all)),
            [ALLOWED, 0x4, 0x400, 0]
        );
        assert_eq!(ALLOWED & (0x1 | 0x2 | 0x40 | 0x80 | 0x100 | 0x200), 0);
    }
    #[test]
    fn ui_owns_input_but_addon_receives_drain_notification() {
        let before = UI_CALLS.load(Ordering::Relaxed);
        assert_eq!(route([u32::MAX; 4], true, Some(menu_owned)), [0; 4]);
        assert_eq!(UI_CALLS.load(Ordering::Relaxed), before + 1);
    }
    #[test]
    fn chord_never_combines_two_different_controllers() {
        assert_eq!(route([0x1000, 0x2000, 0, 0], false, Some(chord)), [0; 4]);
        assert_eq!(
            route([0, 0x3000, 0, 0], false, Some(chord)),
            [0, 0x3000, 0, 0]
        );
    }
    #[test]
    fn malformed_output_fails_open() {
        assert_eq!(route([u32::MAX; 4], false, Some(overrun)), [0; 4]);
    }
    #[test]
    fn the_joined_pad_reaches_the_callback_in_word_zero() {
        use std::sync::Mutex;
        static SEEN: Mutex<Vec<[u32; 4]>> = Mutex::new(Vec::new());
        unsafe extern "C" fn record(count: u32, raw: *const u32, out: *mut u32, flags: u32) -> i32 {
            assert_eq!((count, flags), (4, 0));
            let words = std::array::from_fn(|i| unsafe { *raw.add(i) });
            SEEN.lock().unwrap().push(words);
            for i in 0..4 {
                unsafe { *out.add(i) = words[i] };
            }
            0
        }
        assert_eq!(joined_mask(4 | 16, false, Some(record)), 4 | 16);
        assert_eq!(*SEEN.lock().unwrap(), vec![[4 | 16, 0, 0, 0]]);
    }
    #[test]
    fn a_buffered_keyboard_tap_is_owned_once_and_cannot_replay_after_release() {
        use super::super::{PadState, taps::Taps};
        let mut taps = Taps::default();
        let press = PadState { buttons: 4, ..Default::default() };
        taps.poll(press, true, 8_000);
        // Physical release between polls: the final sample still contains
        // the buffered tap and must reach the addon before the title.
        let buffered = taps.poll(PadState::default(), true, 16_000);
        assert_eq!(buffered.buttons, 4);
        let mask = joined_mask(buffered.buttons, false, Some(consume_all));
        taps.consume_buttons(mask);
        assert_eq!(buffered.buttons & !mask, 0);
        assert_eq!(taps.poll(PadState::default(), true, 24_000).buttons, 0);
    }
    #[test]
    fn ui_priority_drains_mapped_hold_until_release_before_a_new_action() {
        use std::cell::RefCell;
        #[derive(Default)]
        struct Owner{previous:[u32;4],quarantined:[u32;4],actions:u32}
        thread_local!{static OWNER:RefCell<Owner>=RefCell::new(Owner::default());}
        unsafe extern "C" fn quarantine(_:u32,raw:*const u32,out:*mut u32,ui:u32)->i32{
            OWNER.with(|owner|{
                let mut owner=owner.borrow_mut();
                for i in 0..4{
                    let buttons=unsafe{*raw.add(i)};
                    owner.quarantined[i]&=buttons;
                    if ui!=0{owner.quarantined[i]|=buttons;}
                    else if buttons&!owner.previous[i]&!owner.quarantined[i]&ALLOWED!=0{owner.actions+=1;}
                    owner.previous[i]=buttons;
                    unsafe{*out.add(i)=buttons&ALLOWED};
                }
            });0
        }
        assert_eq!(joined_mask(4, true, Some(quarantine)), 0);
        assert_eq!(joined_mask(4, false, Some(quarantine)), 4);
        OWNER.with(|owner| assert_eq!(owner.borrow().actions, 0));
        joined_mask(0, false, Some(quarantine));
        joined_mask(4, false, Some(quarantine));
        OWNER.with(|owner| assert_eq!(owner.borrow().actions, 1));
    }
    #[test]
    fn absent_symbol_is_retried_at_most_once_a_second_then_pinned_callback_is_reused() {
        let mut cache = Lookup::default();
        let now = Instant::now();
        let mut calls = 0;
        assert!(
            cache
                .resolve(now, || {
                    calls += 1;
                    None
                })
                .is_none()
        );
        assert!(
            cache
                .resolve(now + Duration::from_millis(999), || {
                    calls += 1;
                    None
                })
                .is_none()
        );
        assert_eq!(calls, 1);
        assert!(
            cache
                .resolve(now + Duration::from_secs(1), || {
                    calls += 1;
                    Some(chord)
                })
                .is_some()
        );
        assert!(
            cache
                .resolve(now + Duration::from_secs(50), || {
                    calls += 1;
                    None
                })
                .is_some()
        );
        assert_eq!(calls, 2);
    }
}
