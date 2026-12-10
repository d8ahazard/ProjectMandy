//! Local, game-free creator starter. Only the bundled demo command is executable.
use super::*;
use std::sync::{
    atomic::{AtomicIsize, Ordering},
    mpsc,
};

const RUN: i32 = 301;
const QUICKSTART: i32 = 302;
const PACKAGES: i32 = 303;
const CLOSE: i32 = 304;
const REPORT: i32 = 305;
const NOTE: i32 = 306;
const TICK: usize = 72;
const MAX_REPLY: u64 = 256 * 1024;
const DEMO_ARGUMENTS: [&str; 2] = ["demo", "--execute"];
static WINDOW: AtomicIsize = AtomicIsize::new(0);

struct CreatorState {
    parent: usize,
    settings: Settings,
    job: Option<mpsc::Receiver<Result<String>>>,
    started: Option<std::time::Instant>,
}

pub(super) fn route(message: &MSG) -> bool {
    let hwnd = WINDOW.load(Ordering::Relaxed) as HWND;
    !hwnd.is_null() && unsafe { IsDialogMessageW(hwnd, message) != 0 }
}

unsafe fn state(hwnd: HWND) -> Option<&'static mut CreatorState> {
    unsafe { (GetWindowLongPtrW(hwnd, GWLP_USERDATA) as *mut CreatorState).as_mut() }
}

fn label(hwnd: HWND, id: i32, value: &str) {
    unsafe {
        SetWindowTextW(GetDlgItem(hwnd, id), wide(value).as_ptr());
    }
}

fn source_root(portable: Option<PathBuf>, helper: &str) -> Result<PathBuf> {
    if let Some(root) = portable {
        return Ok(root);
    }
    let path = Path::new(helper);
    anyhow::ensure!(
        path.is_absolute(),
        "Choose the source launch helper on Advanced, or use the complete portable application"
    );
    path.parent()
        .and_then(Path::parent)
        .map(Path::to_path_buf)
        .context("The source launch helper has no project directory")
}

fn root(settings: &Settings) -> Result<PathBuf> {
    source_root(portable_root(), &settings.helper)
}

fn command(settings: &Settings) -> Result<Command> {
    let portable = portable_root();
    let root = source_root(portable.clone(), &settings.helper)?;
    let helper = root.join("tools/mandy.py");
    anyhow::ensure!(
        helper.is_file(),
        "Creator tools are missing from this application: {}",
        helper.display()
    );
    anyhow::ensure!(
        root.join("examples/creator-starter/recipe.json").is_file(),
        "The bundled creator starter is missing; reinstall the complete application"
    );
    let python = if portable.is_some() {
        let path = root.join("python-runtime/python.exe");
        anyhow::ensure!(
            path.is_file(),
            "The bundled Python runtime is missing; reinstall the complete application"
        );
        path.into_os_string()
    } else if settings.python.trim().is_empty() {
        "python".into()
    } else {
        settings.python.clone().into()
    };
    let mut cmd = Command::new(python);
    // This fixed original example never attaches to a game or accepts user code.
    cmd.arg("-B")
        .arg(helper)
        .args(DEMO_ARGUMENTS)
        .current_dir(root)
        .env_remove("PYTHONPATH")
        .env_remove("PYTHONHOME")
        .env("PYTHONNOUSERSITE", "1")
        .env("PYTHONUTF8", "1")
        .env("PYTHONIOENCODING", "utf-8");
    Ok(cmd)
}

fn report(bytes: &[u8], success: bool) -> Result<String> {
    let envelope: serde_json::Value =
        serde_json::from_slice(bytes).context("The creator demo returned an invalid report")?;
    let value = &envelope["result"];
    let completed = value["execution"]["state"].as_str() == Some("completed");
    let cleaned = value["cleanup"]["closed"].as_bool() == Some(true)
        && value["cleanup"]["cleanup"].as_str() == Some("complete");
    let no_game = value["game_accessed"].as_bool() == Some(false)
        && value["host"].as_str() == Some("simulator");
    let detail = serde_json::to_string_pretty(&envelope)?;
    anyhow::ensure!(
        success && envelope["ok"].as_bool() == Some(true) && completed && cleaned && no_game,
        "Creator demo did not complete with verified simulator cleanup.\n\n{detail}"
    );
    let count = value["execution"]["receipts"]
        .as_array()
        .map_or(0, Vec::len);
    Ok(format!(
        "Completed {count} simulator actions. Owned resources released. No game accessed.\n\n{detail}"
    ))
}

fn execute(settings: Settings) -> Result<String> {
    let mut cmd = command(&settings)?;
    cmd.creation_flags(0x08000000)
        .stdin(Stdio::null())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    let mut child = cmd.spawn().context("Starting the bundled creator demo")?;
    let stdout = child.stdout.take().context("Creator report pipe missing")?;
    let stderr = child.stderr.take().context("Creator error pipe missing")?;
    let read = |pipe: Box<dyn Read + Send>| {
        std::thread::spawn(move || {
            let mut bytes = Vec::new();
            pipe.take(MAX_REPLY + 1)
                .read_to_end(&mut bytes)
                .map(|_| bytes)
        })
    };
    let output = read(Box::new(stdout));
    let errors = read(Box::new(stderr));
    let until = std::time::Instant::now() + std::time::Duration::from_secs(30);
    let waited = (|| -> Result<std::process::ExitStatus> {
        loop {
            if let Some(code) = child.try_wait()? {
                return Ok(code);
            }
            anyhow::ensure!(
                std::time::Instant::now() < until,
                "The game-free creator demo exceeded its 30-second deadline. No game was started"
            );
            std::thread::sleep(std::time::Duration::from_millis(30));
        }
    })();
    if waited.is_err() {
        let _ = child.kill();
        let _ = child.wait();
    }
    let bytes = output
        .join()
        .map_err(|_| anyhow::anyhow!("Creator report reader failed"))??;
    let errors = errors
        .join()
        .map_err(|_| anyhow::anyhow!("Creator error reader failed"))??;
    let code = waited?;
    anyhow::ensure!(
        bytes.len() <= MAX_REPLY as usize && errors.len() <= MAX_REPLY as usize,
        "Creator demo output exceeded the 256 KiB limit"
    );
    if bytes.is_empty() {
        anyhow::bail!(
            "The creator demo returned no JSON report.\n\n{}",
            String::from_utf8_lossy(&errors)
        );
    }
    report(&bytes, code.success())
}

fn run(hwnd: HWND) {
    let Some(s) = (unsafe { state(hwnd) }) else {
        return;
    };
    if s.job.is_some() {
        return;
    }
    let settings = s.settings.clone();
    let (sender, receiver) = mpsc::channel();
    s.job = Some(receiver);
    s.started = Some(std::time::Instant::now());
    for id in [RUN, QUICKSTART, PACKAGES, CLOSE] {
        unsafe {
            EnableWindow(GetDlgItem(hwnd, id), 0);
        }
    }
    label(hwnd, NOTE, "Running the game-free demo... 0 seconds");
    label(
        hwnd,
        REPORT,
        "Starting the bundled SDK, simulator and original starter recipe.\r\nWaiting for correlated results and ownership cleanup.\r\nNo game, pipeline build or package installation is involved.",
    );
    unsafe {
        SetTimer(hwnd, TICK, 250, None);
    }
    std::thread::spawn(move || {
        let _ = sender.send(execute(settings));
    });
}

fn poll(hwnd: HWND) {
    let Some(s) = (unsafe { state(hwnd) }) else {
        return;
    };
    let Some(receiver) = &s.job else {
        return;
    };
    let result = match receiver.try_recv() {
        Ok(result) => result,
        Err(mpsc::TryRecvError::Empty) => {
            label(
                hwnd,
                NOTE,
                &format!(
                    "Running the game-free demo... {} seconds",
                    s.started.map_or(0, |t| t.elapsed().as_secs())
                ),
            );
            return;
        }
        Err(mpsc::TryRecvError::Disconnected) => Err(anyhow::anyhow!(
            "The creator demo worker stopped without a report"
        )),
    };
    s.job = None;
    s.started = None;
    unsafe {
        KillTimer(hwnd, TICK);
    }
    for id in [RUN, QUICKSTART, PACKAGES, CLOSE] {
        unsafe {
            EnableWindow(GetDlgItem(hwnd, id), 1);
        }
    }
    match result {
        Ok(value) => {
            label(
                hwnd,
                NOTE,
                "Demo completed. Results and cleanup are shown below.",
            );
            label(hwnd, REPORT, &value.replace('\n', "\r\n"));
        }
        Err(error) => {
            label(
                hwnd,
                NOTE,
                "Demo failed. Review the report before trying again.",
            );
            label(hwnd, REPORT, &format!("{error:#}").replace('\n', "\r\n"));
        }
    }
}

fn document(hwnd: HWND, path: &str) {
    let result = (|| -> Result<String> {
        let s = unsafe { state(hwnd) }.context("Creator tools window closed")?;
        let path = root(&s.settings)?.join(path);
        let mut bytes = Vec::new();
        std::fs::File::open(&path)
            .with_context(|| format!("Reading local guide {}", path.display()))?
            .take(128 * 1024 + 1)
            .read_to_end(&mut bytes)?;
        anyhow::ensure!(bytes.len() <= 128 * 1024, "The local guide exceeds 128 KiB");
        Ok(format!(
            "{}\n\n{}",
            path.display(),
            String::from_utf8(bytes).context("The local guide is not UTF-8")?
        ))
    })();
    match result {
        Ok(text) => {
            label(hwnd, NOTE, "Local guide. No code is executed.");
            label(hwnd, REPORT, &text.replace('\n', "\r\n"));
        }
        Err(error) => {
            label(hwnd, NOTE, "Guide unavailable in this application.");
            label(hwnd, REPORT, &format!("{error:#}"));
        }
    }
}

pub(super) fn open(parent: HWND) {
    unsafe {
        if super::state(parent).is_some_and(|s| s.busy) {
            return;
        }
        let class = wide("ProjectMandyCreatorTools");
        let instance = GetModuleHandleW(std::ptr::null());
        RegisterClassW(&WNDCLASSW {
            lpfnWndProc: Some(proc),
            hInstance: instance,
            hCursor: LoadCursorW(std::ptr::null_mut(), IDC_ARROW),
            hbrBackground: (COLOR_WINDOW + 1) as HBRUSH,
            lpszClassName: class.as_ptr(),
            ..Default::default()
        });
        let initial = Box::into_raw(Box::new(CreatorState {
            parent: parent as usize,
            settings: current(parent),
            job: None,
            started: None,
        }));
        let dpi = window_dpi(parent);
        let hwnd = CreateWindowExW(
            WS_EX_DLGMODALFRAME,
            class.as_ptr(),
            wide("ProjectMandy · Creator tools").as_ptr(),
            WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_CLIPCHILDREN,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            850 * dpi / 96,
            610 * dpi / 96,
            parent,
            std::ptr::null_mut(),
            instance,
            initial.cast(),
        );
        if hwnd.is_null() {
            drop(Box::from_raw(initial));
            status(parent, "Could not open Creator tools");
            return;
        }
        if let Some(s) = super::state(parent) {
            s.busy = true;
        }
        EnableWindow(parent, 0);
        WINDOW.store(hwnd as isize, Ordering::Relaxed);
        ShowWindow(hwnd, SW_SHOW);
    }
}

unsafe extern "system" fn proc(hwnd: HWND, msg: u32, w: WPARAM, l: LPARAM) -> LRESULT {
    unsafe {
        match msg {
            WM_CREATE => {
                let create = &*(l as *const CREATESTRUCTW);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, create.lpCreateParams as isize);
                let font = state(hwnd)
                    .and_then(|s| super::state(s.parent as HWND))
                    .map(|s| s.font)
                    .unwrap_or(std::ptr::null_mut());
                let dpi = window_dpi(hwnd);
                for (class, title, id, x, y, width, height, style) in [
                    (
                        "STATIC",
                        "Create with Mandy SDK 0.1.0. Start with the game-free example and local guides.",
                        310,
                        24,
                        20,
                        790,
                        42,
                        0,
                    ),
                    (
                        "BUTTON",
                        "Run starter demo",
                        RUN,
                        24,
                        72,
                        175,
                        34,
                        WS_TABSTOP | BS_DEFPUSHBUTTON as u32,
                    ),
                    (
                        "BUTTON",
                        "Read quickstart",
                        QUICKSTART,
                        211,
                        72,
                        165,
                        34,
                        WS_TABSTOP,
                    ),
                    (
                        "BUTTON",
                        "Package format",
                        PACKAGES,
                        388,
                        72,
                        165,
                        34,
                        WS_TABSTOP,
                    ),
                    ("BUTTON", "Close", CLOSE, 698, 72, 116, 34, WS_TABSTOP),
                    (
                        "STATIC",
                        "Ready. The demo uses synthetic data and never attaches to a game.",
                        NOTE,
                        24,
                        119,
                        790,
                        26,
                        0,
                    ),
                    (
                        "EDIT",
                        "Run starter demo to see real capability checks, correlated action receipts and cleanup.\r\n\r\nThe sample opens a synthetic panel, searches a synthetic catalog and creates an owned scene. The report is text; it is not an in-game visual preview.\r\n\r\nNo package is installed or enabled by this window.",
                        REPORT,
                        24,
                        153,
                        790,
                        390,
                        WS_TABSTOP
                            | WS_VSCROLL
                            | ES_READONLY as u32
                            | ES_MULTILINE as u32
                            | ES_AUTOVSCROLL as u32,
                    ),
                ] {
                    let control = CreateWindowExW(
                        0,
                        wide(class).as_ptr(),
                        wide(title).as_ptr(),
                        WS_CHILD | WS_VISIBLE | style,
                        x * dpi / 96,
                        y * dpi / 96,
                        width * dpi / 96,
                        height * dpi / 96,
                        hwnd,
                        id as usize as HMENU,
                        GetModuleHandleW(std::ptr::null()),
                        std::ptr::null(),
                    );
                    SendMessageW(control, WM_SETFONT, font as usize, 1);
                }
                SendMessageW(GetDlgItem(hwnd, REPORT), EM_SETLIMITTEXT, 512 * 1024, 0);
                0
            }
            WM_COMMAND => {
                match (w & 0xffff) as i32 {
                    RUN => run(hwnd),
                    QUICKSTART => document(hwnd, "docs/sdk/CREATOR_QUICKSTART.md"),
                    PACKAGES => document(hwnd, "docs/sdk/PACKAGE_FORMAT.md"),
                    CLOSE | 2 => {
                        SendMessageW(hwnd, WM_CLOSE, 0, 0);
                    }
                    _ => {}
                }
                0
            }
            WM_TIMER if w == TICK => {
                poll(hwnd);
                0
            }
            WM_CLOSE => {
                if state(hwnd).is_some_and(|s| s.job.is_some()) {
                    label(
                        hwnd,
                        NOTE,
                        "The demo is running (30-second maximum). Waiting for its actual report and cleanup.",
                    );
                } else {
                    DestroyWindow(hwnd);
                }
                0
            }
            WM_NCDESTROY => {
                let p = GetWindowLongPtrW(hwnd, GWLP_USERDATA) as *mut CreatorState;
                if !p.is_null() {
                    let s = Box::from_raw(p);
                    WINDOW.store(0, Ordering::Relaxed);
                    let parent = s.parent as HWND;
                    if let Some(owner) = super::state(parent) {
                        owner.busy = false;
                    }
                    EnableWindow(parent, 1);
                    backend_controls(parent);
                    SetForegroundWindow(parent);
                    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                }
                DefWindowProcW(hwnd, msg, w, l)
            }
            _ => DefWindowProcW(hwnd, msg, w, l),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;
    #[test]
    fn portable_does_not_depend_on_developer_helper_path() {
        let root = PathBuf::from("X:/portable/Data");
        assert_eq!(source_root(Some(root.clone()), "missing").unwrap(), root);
        assert!(source_root(None, "relative.py").is_err());
        assert_eq!(
            source_root(None, "D:/checkout/tools/portable_launch.py").unwrap(),
            PathBuf::from("D:/checkout")
        );
        assert_eq!(DEMO_ARGUMENTS, ["demo", "--execute"]);
    }
    #[test]
    fn success_requires_actual_completion_and_owned_cleanup() {
        let result = json!({"host":"simulator","game_accessed":false,
            "execution":{"state":"completed","receipts":[{},{}]},
            "cleanup":{"closed":true,"cleanup":"complete"}});
        let value = json!({"ok":true,"result":result});
        assert!(
            report(&serde_json::to_vec(&value).unwrap(), true)
                .unwrap()
                .contains("Completed 2")
        );
        assert!(report(&serde_json::to_vec(&value).unwrap(), false).is_err());
        for (path, replacement) in [
            ("execution", json!({"state":"pending"})),
            ("cleanup", json!({"closed":false,"cleanup":"pending"})),
            ("game_accessed", json!(true)),
            ("host", json!("live")),
        ] {
            let mut bad = value.clone();
            bad["result"][path] = replacement;
            assert!(report(&serde_json::to_vec(&bad).unwrap(), true).is_err());
        }
        let mut refused = value.clone();
        refused["ok"] = json!(false);
        assert!(report(&serde_json::to_vec(&refused).unwrap(), true).is_err());
        assert!(report(b"not JSON", true).is_err());
    }
}
