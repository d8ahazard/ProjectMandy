//! Optional Explorer/taskbar icon, authored outside the source tree.
use std::path::{Path, PathBuf};
use std::process::Command;

fn icon_path(folder: &Path, exists: impl Fn(&Path) -> bool) -> Option<PathBuf> {
    ["Mandylineart.ico", "launcher-icon.ico"]
        .into_iter()
        .map(|name| folder.join(name))
        .find(|path| exists(path))
}
fn resource_script(icon: &Path) -> Result<String, String> {
    let raw = icon.to_str().ok_or("Icon path is not valid Unicode")?;
    if raw.chars().any(|ch| ch == '"' || ch.is_control()) {
        return Err("Invalid icon resource path".into());
    }
    let path = if let Some(tail) = raw.strip_prefix(r"\\?\UNC\") {
        format!("//{}", tail.replace('\\', "/"))
    } else {
        raw.strip_prefix(r"\\?\").unwrap_or(raw).replace('\\', "/")
    };
    Ok(format!("#pragma code_page(65001)\n1 ICON \"{path}\"\n"))
}
fn main() -> Result<(), Box<dyn std::error::Error>> {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=PROJECTMANDY_LAUNCHER_ASSET_DIR");
    println!("cargo:rerun-if-env-changed=RC");
    if std::env::var("CARGO_CFG_TARGET_ENV").as_deref() != Ok("msvc") {
        return Ok(());
    }
    let Some(folder) = std::env::var_os("PROJECTMANDY_LAUNCHER_ASSET_DIR") else {
        return Ok(());
    };
    let icon = icon_path(Path::new(&folder), Path::is_file)
        .ok_or("Requested artwork directory needs Mandylineart.ico or launcher-icon.ico")?;
    let icon = std::fs::canonicalize(icon)?;
    println!("cargo:rerun-if-changed={}", icon.display());
    let output = PathBuf::from(std::env::var_os("OUT_DIR").ok_or("Cargo OUT_DIR missing")?);
    let script = output.join("projectmandy-icon.rc");
    let resource = output.join("projectmandy-icon.res");
    std::fs::write(&script, resource_script(&icon)?)?;
    let compiler = std::env::var_os("RC").unwrap_or_else(|| "rc.exe".into());
    let status = Command::new(compiler)
        .arg("/nologo")
        .arg("/fo")
        .arg(&resource)
        .arg(&script)
        .status()?;
    if !status.success() {
        return Err("ProjectMandy Explorer icon resource compilation failed".into());
    }
    println!("cargo:rustc-link-arg-bins={}", resource.display());
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn lineart_icon_is_preferred_with_legacy_asset_name_fallback() {
        let dir = Path::new("assets");
        assert_eq!(icon_path(dir, |_| true), Some(dir.join("Mandylineart.ico")));
        assert_eq!(
            icon_path(dir, |p| p.ends_with("launcher-icon.ico")),
            Some(dir.join("launcher-icon.ico"))
        );
        assert_eq!(icon_path(dir, |_| false), None);
    }
    #[test]
    fn unicode_spaces_and_verbatim_paths_make_one_safe_resource_statement() {
        let text = resource_script(Path::new(r"\\?\C:\Art space\Mándy.ico")).unwrap();
        assert_eq!(
            text,
            "#pragma code_page(65001)\n1 ICON \"C:/Art space/Mándy.ico\"\n"
        );
        assert!(resource_script(Path::new("bad\".ico")).is_err());
        assert!(resource_script(Path::new("bad\n1.ico")).is_err());
        assert!(
            resource_script(Path::new(r"\\?\UNC\server\share\Mandy.ico"))
                .unwrap()
                .contains("//server/share/Mandy.ico")
        );
    }
}
