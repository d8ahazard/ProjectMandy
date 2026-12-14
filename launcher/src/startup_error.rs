//! The launcher has no console. A failure before or outside the window must
//! still be readable: show it in a dialog and keep a copy beside the user data.
use std::path::PathBuf;

fn report_path() -> Option<PathBuf> {
    let root = std::env::var_os("PROJECTMANDY_DATA_DIR")
        .filter(|v| !v.is_empty())
        .map(PathBuf::from)
        .or_else(|| std::env::var_os("LOCALAPPDATA").map(|p| PathBuf::from(p).join("ProjectMandy")))
        .or_else(|| std::env::current_exe().ok()?.parent().map(|p| p.to_owned()))?;
    std::fs::create_dir_all(&root).ok()?;
    Some(root.join("launcher-startup-error.log"))
}

fn text(message: &str) -> String {
    let exe = std::env::current_exe().map(|p| p.display().to_string()).unwrap_or_default();
    format!("ProjectMandy launcher {}\r\nExecutable: {exe}\r\n\r\n{message}\r\n", env!("CARGO_PKG_VERSION"))
}

pub(crate) fn report(message: &str) {
    let body = text(message);
    let saved = report_path().filter(|path| std::fs::write(path, body.as_bytes()).is_ok());
    let shown = match &saved {
        Some(path) => format!("ProjectMandy could not start.\n\n{message}\n\nThis report was saved to:\n{}\n\nPress Ctrl+C in this dialog to copy it.", path.display()),
        None => format!("ProjectMandy could not start.\n\n{message}\n\nPress Ctrl+C in this dialog to copy it."),
    };
    #[cfg(windows)]
    dialog(&shown);
    #[cfg(not(windows))]
    eprintln!("{shown}");
}

pub(crate) fn install_panic_report() {
    let previous = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        let location = info.location().map(|l| format!(" at {}:{}", l.file(), l.line())).unwrap_or_default();
        let payload = info.payload().downcast_ref::<&str>().map(|s| s.to_string())
            .or_else(|| info.payload().downcast_ref::<String>().cloned())
            .unwrap_or_else(|| "unknown panic".into());
        report(&format!("Unexpected launcher error{location}: {payload}"));
        previous(info);
    }));
}

#[cfg(windows)]
fn dialog(message: &str) {
    use windows_sys::Win32::UI::WindowsAndMessaging::{MessageBoxW, MB_ICONERROR, MB_OK};
    let wide = |s: &str| s.encode_utf16().chain([0]).collect::<Vec<u16>>();
    let (body, title) = (wide(message), wide("ProjectMandy"));
    // SAFETY: both NUL-terminated buffers outlive the modal call; no owner window.
    unsafe { MessageBoxW(std::ptr::null_mut(), body.as_ptr(), title.as_ptr(), MB_OK | MB_ICONERROR); }
}

#[cfg(test)]
mod tests {
    #[test]
    fn report_text_names_the_version_and_keeps_the_error() {
        let body = super::text("Data/python-runtime/python.exe is missing");
        assert!(body.contains(env!("CARGO_PKG_VERSION")) && body.contains("python.exe is missing"));
    }
}
