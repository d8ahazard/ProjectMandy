//! Top-level portable executable bootstrap. Preparation remains a UI action:
//! detecting Data must not require a selected game, profile or native tables.
use std::ffi::OsString;
use std::path::{Path, PathBuf};

struct Bootstrap {
    data: PathBuf,
    values: Vec<(&'static str, OsString)>,
}

const REMOVE: &[&str] = &[
    "PROJECTMANDY_LAUNCH_PROFILE",
    "PROJECTMANDY_LAUNCH_REPLACEMENT_PROFILE",
    "VICTORY_CONFIG",
    "VICTORY_GAME_DIR",
    "PYTHONHOME",
];

impl Bootstrap {
    fn from_exe(exe: &Path, state: &Path, marker: impl FnOnce(&Path) -> bool) -> Option<Self> {
        if !exe.is_absolute() {
            return None;
        }
        let data = exe.parent()?.join("Data");
        if !marker(&data.join("portable-manifest.json")) {
            return None;
        }
        let mut values = vec![
            ("PROJECTMANDY_PORTABLE_ROOT", data.as_os_str().to_owned()),
            ("PROJECTMANDY_BACKEND", OsString::from("larp")),
            (
                "PROJECTMANDY_RUNTIME",
                data.join("app/bin/ProjectMandy.exe").into_os_string(),
            ),
            (
                "PROJECTMANDY_LAUNCH_HELPER",
                data.join("tools/pm_larp_backend.py").into_os_string(),
            ),
            (
                "PROJECTMANDY_PYTHON",
                data.join("python-runtime/python.exe").into_os_string(),
            ),
            ("PROJECTMANDY_PRIVATE_DIR", state.as_os_str().to_owned()),
            (
                "VICTORY_CACHE_DIR",
                state.join("portable-frontend").into_os_string(),
            ),
            (
                "VICTORY_DATA_DIR",
                state.join("frontend-data").into_os_string(),
            ),
            (
                "PROJECTMANDY_LAUNCHER_ASSET_DIR",
                data.join("app/launcher-assets").into_os_string(),
            ),
            ("PYTHONIOENCODING", OsString::from("utf-8")),
            (
                "PYTHONPYCACHEPREFIX",
                state.join("python-bytecode").into_os_string(),
            ),
        ];
        let python = std::env::join_paths([data.join("tools"), data.join("python")]).ok()?;
        values.push(("PYTHONPATH", python));
        Some(Self { data, values })
    }

    /// Must run before the UI/control server starts any threads. No helper is
    /// launched and no game folder or prepared-profile file is read here.
    fn apply(self) -> std::io::Result<()> {
        for name in REMOVE {
            // SAFETY: main calls this before creating UI/control threads.
            unsafe {
                std::env::remove_var(name);
            }
        }
        for (name, value) in self.values {
            // SAFETY: same single-threaded startup boundary as above.
            unsafe {
                std::env::set_var(name, value);
            }
        }
        // Match the former Python launcher's working directory. All important
        // paths above are absolute; this also avoids a caller's victory.toml.
        let cwd = self.data.join("app");
        if cwd.is_dir() {
            std::env::set_current_dir(cwd)?;
        }
        Ok(())
    }
}

pub(crate) fn bootstrap() -> std::io::Result<()> {
    let exe = std::env::current_exe()?;
    let data = exe.parent().unwrap_or(Path::new(".")).join("Data");
    if !data.join("portable-manifest.json").is_file() { return Ok(()); }
    let local = std::env::var_os("LOCALAPPDATA").map(PathBuf::from);
    let explicit = std::env::var_os("PROJECTMANDY_DATA_DIR").filter(|v|!v.is_empty()).map(PathBuf::from);
    let saved = std::fs::read(data.join("portable-settings.json")).ok()
        .and_then(|raw|serde_json::from_slice::<serde_json::Value>(&raw).ok())
        .and_then(|v|v.get("state_root").and_then(|s|s.as_str()).filter(|s|!s.is_empty()).map(PathBuf::from));
    let state = storage_root(&data, local.as_deref(), explicit.as_deref(), saved.as_deref())?;
    if let Some(plan) = Bootstrap::from_exe(&exe, &state, Path::is_file) {
        plan.apply()?;
    }
    Ok(())
}

fn storage_root(data: &Path, local: Option<&Path>, explicit: Option<&Path>, saved: Option<&Path>) -> std::io::Result<PathBuf> {
    if let Some(path)=explicit.or(saved) {
        if path.components().any(|c|c==std::path::Component::ParentDir) {
            return Err(std::io::Error::other("The data folder must not contain parent-directory traversal"));
        }
        let path=if path.is_absolute(){path.to_owned()}else{data.join(path)};
        let resolved=path.canonicalize().unwrap_or(path);
        let app=data.canonicalize().unwrap_or_else(|_|data.to_owned());
        if resolved.starts_with(&app) && !resolved.starts_with(app.join("state")) {
            return Err(std::io::Error::other("Choose a data folder outside application files"));
        }
        return Ok(resolved);
    }
    match local.filter(|p|p.is_absolute()) {
        Some(path)=>Ok(path.join("ProjectMandy")),
        None=>Err(std::io::Error::other("Windows LocalAppData is unavailable; set PROJECTMANDY_DATA_DIR to your data folder")),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn exe(folder: &str) -> PathBuf {
        std::env::temp_dir().join(folder).join("ProjectMandy_Launcher.exe")
    }
    fn state() -> PathBuf { std::env::temp_dir().join("Shared ProjectMandy user data") }
    fn value(plan: &Bootstrap, name: &str) -> PathBuf {
        PathBuf::from(&plan.values.iter().find(|(key, _)| *key == name).unwrap().1)
    }
    #[test]
    fn developer_launcher_without_adjacent_manifest_is_unchanged() {
        assert!(Bootstrap::from_exe(&exe("developer"), &state(), |_| false).is_none());
        assert!(Bootstrap::from_exe(Path::new("relative.exe"), &state(), |_| true).is_none());
    }
    #[test]
    fn every_bundled_component_is_relative_to_the_top_level_executable() {
        let app = exe("Portable with spaces");
        let plan = Bootstrap::from_exe(&app, &state(), |p| {
            p == app.parent().unwrap().join("Data/portable-manifest.json")
        })
        .unwrap();
        assert_eq!(plan.data, app.parent().unwrap().join("Data"));
        for (name, relative) in [
            ("PROJECTMANDY_RUNTIME", "app/bin/ProjectMandy.exe"),
            ("PROJECTMANDY_LAUNCH_HELPER", "tools/pm_larp_backend.py"),
            ("PROJECTMANDY_PYTHON", "python-runtime/python.exe"),
            ("PROJECTMANDY_LAUNCHER_ASSET_DIR", "app/launcher-assets"),
        ] {
            assert_eq!(value(&plan, name), plan.data.join(relative));
        }
    }
    #[test]
    fn writable_frontend_locations_are_private_siblings_not_nested_cache_data() {
        let plan = Bootstrap::from_exe(&exe("Portable"), &state(), |_| true).unwrap();
        let state = state();
        assert_eq!(value(&plan, "PROJECTMANDY_PRIVATE_DIR"), state);
        assert_eq!(
            value(&plan, "VICTORY_CACHE_DIR"),
            state.join("portable-frontend")
        );
        assert_eq!(
            value(&plan, "VICTORY_DATA_DIR"),
            state.join("frontend-data")
        );
        assert!(!value(&plan, "VICTORY_DATA_DIR").starts_with(value(&plan, "VICTORY_CACHE_DIR")));
    }
    #[test]
    fn first_run_needs_neither_game_nor_profile_and_removes_inherited_paths() {
        let plan = Bootstrap::from_exe(&exe("Empty first run"), &state(), |_| true).unwrap();
        assert!(
            plan.values.iter().all(|(name, _)| ![
                "PROJECTMANDY_LAUNCH_PROFILE",
                "VICTORY_GAME_DIR"
            ]
            .contains(name))
        );
        assert!(
            REMOVE.contains(&"PROJECTMANDY_LAUNCH_PROFILE")
                && REMOVE.contains(&"VICTORY_CONFIG")
                && REMOVE.contains(&"PYTHONHOME")
        );
        assert_eq!(value(&plan, "PROJECTMANDY_BACKEND"), PathBuf::from("larp"));
    }
    #[test]
    fn moving_the_portable_keeps_user_state_and_relocates_payloads() {
        let first = Bootstrap::from_exe(&exe("First location"), &state(), |_| true).unwrap();
        let second = Bootstrap::from_exe(&exe("Moved location"), &state(), |_| true).unwrap();
        assert_ne!(first.data, second.data);
        for key in [
            "PROJECTMANDY_RUNTIME",
            "PROJECTMANDY_LAUNCH_HELPER",
            "PROJECTMANDY_PYTHON",
        ] {
            assert!(value(&second, key).starts_with(&second.data));
            assert!(!value(&second, key).starts_with(&first.data));
        }
        for key in ["PROJECTMANDY_PRIVATE_DIR", "VICTORY_CACHE_DIR", "VICTORY_DATA_DIR", "PYTHONPYCACHEPREFIX"] {
            assert_eq!(value(&first,key),value(&second,key));
            assert!(value(&second,key).starts_with(state()));
        }
    }
    #[test]
    fn bundled_python_imports_only_authored_helper_paths() {
        let plan = Bootstrap::from_exe(&exe("Portable"), &state(), |_| true).unwrap();
        let raw = &plan
            .values
            .iter()
            .find(|(key, _)| *key == "PYTHONPATH")
            .unwrap()
            .1;
        assert_eq!(
            std::env::split_paths(raw).collect::<Vec<_>>(),
            vec![plan.data.join("tools"), plan.data.join("python")]
        );
    }
    #[test]
    fn storage_defaults_to_local_app_data_with_one_explicit_override() {
        let data=exe("Portable").parent().unwrap().join("Data");
        let local=std::env::temp_dir().join("InventedLocalAppData");
        let override_path=std::env::temp_dir().join("ChosenDataFolder");
        assert_eq!(storage_root(&data,Some(&local),None,None).unwrap(),local.join("ProjectMandy"));
        assert_eq!(storage_root(&data,Some(&local),Some(&override_path),Some(Path::new("state"))).unwrap(),override_path);
        assert_eq!(storage_root(&data,Some(&local),None,Some(Path::new("state"))).unwrap(),data.join("state"));
        assert!(storage_root(&data,Some(&local),None,Some(Path::new("app"))).is_err());
        assert!(storage_root(&data,Some(&local),None,Some(Path::new("state/../app"))).is_err());
        assert!(storage_root(&data,None,None,None).is_err());
    }
}
