//! ProjectMandy's optional startup-only mapped-title host boundary.
//!
//! Original adapter for the existing external host ABI, not a renderer patch.
//! Disabled unless an explicit DLL list is configured. No frame, draw, memory
//! journal, native-binding or GPU hook is registered by this module.
use std::ffi::c_void;
use std::path::{Path, PathBuf};

const DLLS: &str = "PROJECTMANDY_HOST_DLLS";
const LEGACY_DLLS: &str = "VICTORY_LOAD_DLLS";

/// Public v1 mapped-title ABI already consumed by the external ScriptHook core
/// and src/host/host.cpp. The struct is borrowed only for the callback.
#[repr(C)]
struct TitleInfo {
    struct_size: u32,
    version: u32,
    image_base: *mut c_void,
    image_size: u64,
    exe_path: *const u16,
}
#[cfg(target_pointer_width = "64")]
const _: () = {
    assert!(size_of::<TitleInfo>() == 32);
    assert!(align_of::<TitleInfo>() == 8);
    assert!(std::mem::offset_of!(TitleInfo, image_base) == 8);
    assert!(std::mem::offset_of!(TitleInfo, image_size) == 16);
    assert!(std::mem::offset_of!(TitleInfo, exe_path) == 24);
};
type MappedCallback = unsafe extern "C" fn(*const TitleInfo) -> i32;

/// A metadata bootstrap that does not continue into gameplay. Fails closed:
/// any bootstrap value other than `0` counts, whatever validates it later.
pub(crate) fn metadata_preparation_only() -> bool {
    larp_gpu::pipeline::metadata_preparation_only() || preparation_only(
        std::env::var_os("PROJECTMANDY_METADATA_BOOTSTRAP").as_deref(),
        std::env::var_os("PROJECTMANDY_PREPARE_CONTINUE").as_deref(),
    )
}
fn preparation_only(bootstrap: Option<&std::ffi::OsStr>, continues: Option<&std::ffi::OsStr>) -> bool {
    bootstrap.is_some_and(|v| v != "0") && continues.is_none_or(|v| v != "1")
}

fn paths(spec: &str) -> Result<Vec<PathBuf>, &'static str> {
    if spec.contains('\0') { return Err("DLL list contains a NUL"); }
    Ok(spec.split(';').map(str::trim).filter(|p| !p.is_empty()).map(PathBuf::from).collect())
}
fn valid_image(base: usize, size: u64, hash: &str) -> bool {
    base != 0 && size != 0 && usize::try_from(size).ok().and_then(|size| base.checked_add(size)).is_some()
        && hash.len() == 64 && hash.bytes().all(|b| b.is_ascii_hexdigit())
}

/// Order-only helper: callback failure does not suppress later DLLs or entry.
fn notify_with(
    paths: &[PathBuf], info: &TitleInfo,
    mut load: impl FnMut(&Path, &TitleInfo) -> Result<Option<i32>, String>,
    mut report: impl FnMut(&Path, Result<Option<i32>, String>),
) {
    for path in paths { report(path, load(path, info)); }
}

#[cfg(windows)]
#[link(name = "kernel32")]
unsafe extern "system" {
    fn LoadLibraryW(name: *const u16) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const u8) -> *const c_void;
    fn GetLastError() -> u32;
    fn SetLastError(error: u32);
    fn GetCurrentProcess() -> *mut c_void;
    fn GetCurrentProcessId() -> u32;
    // FILETIMEs as u64, as evidence/windows.rs declares it.
    fn GetProcessTimes(process: *mut c_void, created: *mut u64, ended: *mut u64,
        kernel: *mut u64, user: *mut u64) -> i32;
}

/// Process identity is diagnostic ownership, not permission to mutate another
/// process. Only the current process pseudo-handle is ever queried here.
#[cfg(windows)]
#[derive(Debug)]
struct ProcessIdentity { pid: u32, created: u64, executable: PathBuf }
#[cfg(windows)]
fn process_identity() -> std::io::Result<ProcessIdentity> {
    let (mut created, mut ended, mut kernel, mut user) = (0u64, 0u64, 0u64, 0u64);
    // SAFETY: process pseudo-handle and live FILETIME output storage; no handle
    // enumeration, foreign process opening, suspension or memory access.
    let ok = unsafe { GetProcessTimes(GetCurrentProcess(), &mut created, &mut ended, &mut kernel, &mut user) };
    if ok == 0 { return Err(std::io::Error::last_os_error()); }
    // SAFETY: queries this process ID; it is paired with its creation time.
    let pid = unsafe { GetCurrentProcessId() };
    Ok(ProcessIdentity { pid, created,
        executable: std::env::current_exe()?.canonicalize()? })
}
#[cfg(windows)]
struct LastError(u32);
#[cfg(windows)]
impl LastError {
    fn preserve() -> Self {
        // SAFETY: reads the calling thread's error slot only.
        Self(unsafe { GetLastError() })
    }
}
#[cfg(windows)]
impl Drop for LastError {
    fn drop(&mut self) {
        // SAFETY: restores that same calling thread's slot before title entry.
        unsafe { SetLastError(self.0) };
    }
}

/// Run immediately before spawn_main, AFTER the stock mapping/import/hook work.
/// `original_hash` is prepared.original_hash, not a hash of patched image bytes.
///
/// # Safety
/// `base..base+size` is the actual mapped title image and remains alive through
/// title exit. No title thread has started. Explicit DLLs are trusted native
/// code, implement the published callback ABI and may retain hooks for the run.
#[cfg(windows)]
pub(crate) unsafe fn before_title<T>(
    base: usize, size: u64, exe: &Path, original_hash: &str, start: impl FnOnce() -> T,
) -> T {
    use std::os::windows::ffi::OsStrExt;
    let preserve = LastError::preserve();
    // An explicitly empty preferred variable disables the legacy fallback.
    let spec = std::env::var_os(DLLS).or_else(|| std::env::var_os(LEGACY_DLLS));
    let configured = match spec {
        None => None,
        Some(spec) => match spec.into_string() {
            Ok(spec) => Some(spec),
            Err(_) => { tracing::warn!("ProjectMandy host DLL list is not Unicode; no addon loaded"); None }
        },
    };
    let selected = configured.as_deref().map(paths).transpose();
    let selected = match selected {
        Ok(Some(paths)) => paths,
        Ok(None) => Vec::new(),
        Err(error) => { tracing::warn!(%error, "ProjectMandy host configuration refused"); Vec::new() }
    };
    if !selected.is_empty() {
        let title = std::fs::canonicalize(exe);
        let owner = process_identity();
        match (valid_image(base, size, original_hash), title, owner) {
            (true, Ok(title), Ok(owner)) => {
                // Retained for ABI consumers; no allocation happens when off.
                let path: &'static [u16] = Vec::leak(title.as_os_str().encode_wide().chain(Some(0)).collect());
                let info = TitleInfo { struct_size: size_of::<TitleInfo>() as u32, version: 1,
                    image_base: base as *mut c_void, image_size: size, exe_path: path.as_ptr() };
                tracing::info!(pid=owner.pid, created=owner.created, host=%owner.executable.display(),
                    title=%title.display(), original_blake3=original_hash, base, size,
                    "ProjectMandy explicit host startup identity (not addon qualification)");
                notify_with(&selected, &info, load_native, |path, result| match result {
                    Ok(Some(0)) => tracing::info!(dll=%path.display(), "ProjectMandy mapped-title callback accepted"),
                    Ok(Some(code)) => tracing::warn!(dll=%path.display(), code, "ProjectMandy mapped-title callback refused"),
                    Ok(None) => tracing::warn!(dll=%path.display(), "Host DLL loaded but no supported mapped-title callback exported"),
                    Err(error) => tracing::warn!(dll=%path.display(), %error, "ProjectMandy host DLL not loaded"),
                });
            }
            (_, title, owner) => tracing::warn!(?title, ?owner,
                "ProjectMandy exact startup identity unavailable; no addon loaded"),
        }
    }
    drop(preserve);
    start()
}

#[cfg(windows)]
fn load_native(path: &Path, info: &TitleInfo) -> Result<Option<i32>, String> {
    use std::os::windows::ffi::OsStrExt;
    // Only explicitly named files; never scan mods/, PATH or native catalogs.
    let path = path.canonicalize().map_err(|e| e.to_string())?;
    if !path.is_file() { return Err("selected host DLL is not a file".into()); }
    let wide: Vec<u16> = path.as_os_str().encode_wide().chain(Some(0)).collect();
    // SAFETY: trusted configured file, valid terminated absolute UTF16 path.
    // Never FreeLibrary: the external core/addon may retain callbacks/hooks.
    let module = unsafe { LoadLibraryW(wide.as_ptr()) };
    if module.is_null() { return Err(std::io::Error::last_os_error().to_string()); }
    // Call ONE alias only. The external core currently uses the legacy name;
    // our original host DLL supports both names with the identical v1 layout.
    for name in [c"victory_on_title_mapped", c"project_mandy_on_title_mapped"] {
        // SAFETY: valid retained module and fixed NUL-terminated ABI symbol.
        let entry = unsafe { GetProcAddress(module, name.as_ptr().cast()) };
        if !entry.is_null() {
            // SAFETY: explicit trusted DLL promises this exact callback ABI.
            let callback: MappedCallback = unsafe { std::mem::transmute(entry) };
            // SAFETY: caller supplies a live mapped image; path is retained and
            // the borrowed TitleInfo itself is valid only during this call.
            return Ok(Some(unsafe { callback(info) }));
        }
    }
    Ok(None)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn explicit_paths_and_no_default_search() {
        assert!(paths(" ; ").unwrap().is_empty());
        assert_eq!(paths("one.dll; D:/my mods/two.dll;").unwrap(), [PathBuf::from("one.dll"), PathBuf::from("D:/my mods/two.dll")]);
        assert!(paths("one.dll;bad\0.dll").is_err());
    }
    #[test]
    fn only_a_continuing_bootstrap_keeps_the_addon_host() {
        use std::ffi::OsStr;
        let s = |v: &'static str| Some(OsStr::new(v));
        assert!(!preparation_only(None, None));
        assert!(!preparation_only(s("0"), None));
        assert!(preparation_only(s("1"), None));
        assert!(preparation_only(s("1"), s("0")));
        assert!(preparation_only(s("yes"), None));
        assert!(!preparation_only(s("1"), s("1")));
    }
    #[test]
    fn bounded_mapped_image_identity_is_required() {
        let hash = "ab".repeat(32);
        assert!(valid_image(0x10000, 4096, &hash));
        assert!(!valid_image(0, 4096, &hash));
        assert!(!valid_image(usize::MAX, 4096, &hash));
        assert!(!valid_image(0x10000, 0, &hash));
        assert!(!valid_image(0x10000, 4096, "not-a-hash"));
    }
    #[test]
    fn ordered_callbacks_keep_later_siblings_after_refusal() {
        let path = [120u16, 0];
        let mut image = [0u8; 16];
        let info = TitleInfo { struct_size: 32, version: 1, image_base: image.as_mut_ptr().cast(),
            image_size: 16, exe_path: path.as_ptr() };
        let paths = paths("core.dll;host.dll").unwrap();
        let mut seen = Vec::new();
        notify_with(&paths, &info,
            |path, info| { assert_eq!(info.image_size, 16); Ok(Some(if path == Path::new("core.dll") {-1} else {0})) },
            |path, result| seen.push((path.to_owned(), result.unwrap())));
        assert_eq!(seen, [(PathBuf::from("core.dll"),Some(-1)),(PathBuf::from("host.dll"),Some(0))]);
        assert_eq!(image, [0;16]);
    }
}
