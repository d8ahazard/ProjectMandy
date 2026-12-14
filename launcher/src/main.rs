#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
#[cfg(all(windows, feature = "launcher-control"))]
mod control;
#[cfg(windows)]
#[path = "../../runtime/apps/victory/src/launcher.rs"]
mod ui;
mod portable;
mod startup_error;
fn run() -> anyhow::Result<()> {
    portable::bootstrap()?;
    let args: Vec<_> = std::env::args().skip(1).collect();
    if !args.is_empty() {
        anyhow::ensure!(args.len() == 2 && args[0] == "--preload-scope" && ["used", "all"].contains(&args[1].as_str()), "Use --preload-scope used|all");
        // Before the UI and control threads start.
        unsafe { std::env::set_var("PROJECTMANDY_PRELOAD_SCOPE", &args[1]); }
    }
    #[cfg(windows)] { ui::run() }
    #[cfg(not(windows))] { anyhow::bail!("The native launcher requires Windows") }
}
fn main() -> std::process::ExitCode {
    startup_error::install_panic_report();
    match run() {
        Ok(()) => std::process::ExitCode::SUCCESS,
        Err(error) => {
            startup_error::report(&format!("{error:#}"));
            std::process::ExitCode::FAILURE
        }
    }
}
