//! Optional addon input ownership. The addon renews a process-local lease;
//! an absent, unloaded or stalled addon can never leave input captured forever.
//! ABI v1: Local\ProjectMandy.InputCapture.v1.<pid>, one aligned atomic u64
//! containing a GetTickCount64 deadline in milliseconds, zero means released.
//! Bit63 marks native-page selective capture; legacy unflagged leases stay full.

const NATIVE_PAGE: u64 = 1 << 63;
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(super) enum Capture { Released, Full, NativePage }
fn decode(value: u64, now: u64) -> Capture {
    let deadline = value & !NATIVE_PAGE;
    if !live(deadline, now) { Capture::Released }
    else if value & NATIVE_PAGE != 0 { Capture::NativePage }
    else { Capture::Full }
}
pub(super) fn native_key(vk: u8) -> bool {
    matches!(vk, 0x09 | 0x21 | 0x22 | b'Q' | b'E' | 0x10 | 0xa0 | 0xa1)
}
pub(super) fn native_buttons(buttons: u32) -> u32 { buttons & 0xc00 }

fn live(deadline: u64, now: u64) -> bool {
    deadline > now && deadline - now <= 5_000
}

#[cfg(windows)]
pub(super) fn mode() -> Capture {
    use std::sync::{OnceLock, atomic::{AtomicU64, Ordering}};
    // Keep this small Windows ABI independent of the renderer and its features.
    use std::ffi::c_void;
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn CreateFileMappingW(file: *mut c_void, security: *const c_void, protect: u32,
            high: u32, low: u32, name: *const u16) -> *mut c_void;
        fn MapViewOfFile(mapping: *mut c_void, access: u32, high: u32, low: u32, bytes: usize) -> *mut c_void;
        fn CloseHandle(handle: *mut c_void) -> i32;
        fn GetTickCount64() -> u64;
        fn GetCurrentProcessId() -> u32;
    }
    struct View { _handle: usize, address: usize }
    // The process owns this mapping until exit. Neither pointer is a title address;
    // only the aligned atomic cell is read, concurrently with the addon publisher.
    static VIEW: OnceLock<Option<View>> = OnceLock::new();
    let view = VIEW.get_or_init(|| {
        // SAFETY: process identity query, not a guest-provided PID.
        let pid = unsafe { GetCurrentProcessId() };
        let name: Vec<u16> = format!("Local\\ProjectMandy.InputCapture.v1.{pid}").encode_utf16().chain(Some(0)).collect();
        // SAFETY: page-file-backed 8-byte section with a terminated name and default security.
        let handle = unsafe { CreateFileMappingW(-1isize as *mut c_void, std::ptr::null(), 0x04, 0, 8, name.as_ptr()) };
        if handle.is_null() { return None; }
        // SAFETY: maps the owned section; Windows aligns the view beyond AtomicU64's requirements.
        let address = unsafe { MapViewOfFile(handle, 0x0002, 0, 0, 8) } as usize;
        if address == 0 {
            // SAFETY: the failed view did not consume our valid section handle.
            unsafe { CloseHandle(handle); }
            return None;
        }
        Some(View { _handle: handle as usize, address })
    });
    let Some(view) = view else { return Capture::Released; };
    // SAFETY: the process-lifetime view owns an aligned 8-byte atomic cell. The
    // publisher uses InterlockedExchange64, matching this x64 acquire load.
    let deadline = unsafe { &*(view.address as *const AtomicU64) }.load(Ordering::Acquire);
    // SAFETY: shared Windows monotonic clock, also used by the addon.
    decode(deadline, unsafe { GetTickCount64() })
}

#[cfg(not(windows))]
pub(super) fn mode() -> Capture { Capture::Released }

#[cfg(test)]
mod tests {
    #[test]
    fn native_mode_preserves_only_stock_sections_and_expires_normally() {
        use super::*;
        assert_eq!(decode(3000,1000), Capture::Full);
        assert_eq!(decode(NATIVE_PAGE|3000,1000), Capture::NativePage);
        for value in [0,NATIVE_PAGE,NATIVE_PAGE|999,NATIVE_PAGE|6001,u64::MAX] {
            assert_eq!(decode(value,1000), Capture::Released);
        }
        for key in [b'Q', b'E', 0x09,0x21,0x22,0x10,0xa0,0xa1] { assert!(native_key(key)); }
        for key in [0x26,0x28,0x25,0x27,0x0d,0x20,0x1b,0x11,0xa2,0xa3,0x08,b'W',b'Y',0x73] {
            assert!(!native_key(key));
        }
        assert_eq!(native_buttons(u32::MAX),0xc00);
        assert_eq!(native_buttons(0x4|0x8|0x40|0x80|0x1|0x2),0);
    }
    #[test]
    fn lease_expires_and_malformed_future_deadlines_fail_open() {
        assert!(super::live(3_000, 1_000));
        for deadline in [0, 999, 1_000, 6_001, u64::MAX] {
            assert!(!super::live(deadline, 1_000));
        }
    }

    #[cfg(windows)]
    #[test]
    fn current_process_publisher_controls_only_a_live_bounded_lease() {
        use std::{ffi::c_void, sync::atomic::{AtomicU64, Ordering}};
        #[link(name = "kernel32")]
        unsafe extern "system" {
            fn OpenFileMappingW(access: u32, inherit: i32, name: *const u16) -> *mut c_void;
            fn MapViewOfFile(mapping: *mut c_void, access: u32, high: u32, low: u32, bytes: usize) -> *mut c_void;
            fn UnmapViewOfFile(view: *const c_void) -> i32;
            fn CloseHandle(handle: *mut c_void) -> i32;
            fn GetCurrentProcessId() -> u32;
            fn GetTickCount64() -> u64;
        }
        assert!(!(super::mode() != super::Capture::Released));
        // SAFETY: test publisher names this test process only and owns its view.
        unsafe {
            let name: Vec<u16> = format!("Local\\ProjectMandy.InputCapture.v1.{}", GetCurrentProcessId())
                .encode_utf16().chain(Some(0)).collect();
            let handle = OpenFileMappingW(0x0002, 0, name.as_ptr());
            assert!(!handle.is_null());
            let view = MapViewOfFile(handle, 0x0002, 0, 0, 8);
            assert!(!view.is_null());
            let deadline = &*(view as *const AtomicU64);
            deadline.store(GetTickCount64() + 1000, Ordering::Release);
            assert!((super::mode() != super::Capture::Released));
            deadline.store(GetTickCount64() + 6000, Ordering::Release);
            assert!(!(super::mode() != super::Capture::Released));
            deadline.store(0, Ordering::Release);
            assert!(!(super::mode() != super::Capture::Released));
            assert_ne!(UnmapViewOfFile(view), 0);
            assert_ne!(CloseHandle(handle), 0);
        }
    }
}
