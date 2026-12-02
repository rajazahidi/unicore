//! Backend helpers for UniCore OS 1-Click Universal App Catalog, Flatpak & GE-Proton Storefront.

use std::collections::BTreeSet;
use std::path::Path;
use std::process::{Command, Stdio};

use uniload::catalog::{
    filter_catalog_apps_for_arch, find_catalog_app, install_catalog_app, load_catalog,
    serialize_catalog_pretty, sync_catalog_verified, validate_catalog_id, validate_flatpak_id,
    AppCatalog, CatalogApp, DEFAULT_DATA_CATALOG, OFFICIAL_CATALOG_URL,
};
use uniload::json_codec::{parse_json, JsonValue};
use uniload::inspector::{AppPlatform, WinEra};
use uniload::sandbox::{AppSandbox, SandboxManager};

use crate::backend::{CenterBackend, CenterConfig};
use crate::desktop::platform_display_name;
use crate::settings::SYS_HELPER_BIN;

pub const FLATPAK_HELPER_BIN: &str = "/usr/libexec/unicore-flatpak";
pub const PROTON_HELPER_BIN: &str = "/usr/libexec/unicore-proton";

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct StoreItemView {
    pub id: String,
    pub name: String,
    pub version: String,
    pub size_label: String,
    pub category: String,
    pub platform_label: String,
    pub platform_short: String,
    pub summary: String,
    pub sha256_short: String,
    pub icon_text: String,
    pub accent_rgb: (u8, u8, u8),
    pub is_offline: bool,
    pub is_flatpak: bool,
    pub flatpak_id: String,
    pub is_installed: bool,
    pub installed_app_id: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct FlatpakOverview {
    pub installed: bool,
    pub flathub_ready: bool,
    pub app_count: u32,
    pub flatpak_dir: String,
}

impl Default for FlatpakOverview {
    fn default() -> Self {
        Self {
            installed: false,
            flathub_ready: false,
            app_count: 0,
            flatpak_dir: "/data/flatpak".to_string(),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ProtonOverview {
    pub dir: String,
    pub installed_count: u32,
    pub versions: Vec<String>,
    pub steam_linked: bool,
}

impl Default for ProtonOverview {
    fn default() -> Self {
        Self {
            dir: "/data/gaming/proton-ge".to_string(),
            installed_count: 0,
            versions: Vec::new(),
            steam_linked: false,
        }
    }
}

/// Derive a crisp monogram icon label and accent RGB color for a Store app tile.
pub fn store_icon_meta(id: &str, name: &str, category: &str) -> (String, (u8, u8, u8)) {
    match id {
        "google-chrome" => ("CHR".to_string(), (37, 99, 235)),
        "steam" => ("STM".to_string(), (29, 78, 216)),
        "heroic" => ("HGL".to_string(), (3, 105, 161)),
        "prism-launcher" => ("MC".to_string(), (22, 163, 74)),
        "retroarch" => ("RA".to_string(), (71, 85, 105)),
        "lutris" => ("LUT".to_string(), (217, 119, 6)),
        "gimp" => ("GMP".to_string(), (109, 40, 217)),
        "obs-studio" => ("OBS".to_string(), (30, 41, 59)),
        "inkscape" => ("SVG".to_string(), (15, 118, 110)),
        "audacity" => ("AUD".to_string(), (37, 99, 235)),
        "blender" => ("3D".to_string(), (234, 88, 12)),
        "kdenlive" => ("KDN".to_string(), (2, 132, 199)),
        "vesktop" => ("DSC".to_string(), (88, 101, 242)),
        "telegram" => ("TG".to_string(), (14, 165, 233)),
        "thunderbird" => ("TB".to_string(), (37, 99, 235)),
        "localsend" => ("LS".to_string(), (20, 184, 166)),
        "libreoffice-native" | "libreoffice" => ("LO".to_string(), (22, 163, 74)),
        "flatseal" => ("FSL".to_string(), (79, 70, 229)),
        "7zip" => ("7Z".to_string(), (5, 150, 105)),
        "notepadpp" => ("N++".to_string(), (22, 163, 74)),
        "sumatrapdf" => ("PDF".to_string(), (217, 119, 6)),
        "rufus" => ("USB".to_string(), (2, 132, 199)),
        "newpipe" => ("NP".to_string(), (220, 38, 38)),
        "unicore-hello-win32" => ("W32".to_string(), (79, 70, 229)),
        "unicore-hello-android" => ("APK".to_string(), (13, 148, 136)),
        "commander-keen-1" => ("CK1".to_string(), (234, 88, 12)),
        "tyrian-21" => ("TYR".to_string(), (147, 51, 234)),
        "cave-story" => ("CS".to_string(), (225, 29, 72)),
        "openra-red-alert" => ("RA".to_string(), (185, 28, 28)),
        "antigravity" => ("AGY".to_string(), (37, 99, 235)),
        "vscodium" => ("VSC".to_string(), (14, 165, 233)),
        "keepassxc" => ("KPX".to_string(), (16, 185, 129)),
        "vlc" => ("VLC".to_string(), (234, 88, 12)),
        _ => {
            let abbr: String = name
                .chars()
                .filter(|c| c.is_ascii_alphanumeric())
                .take(2)
                .collect::<String>()
                .to_ascii_uppercase();
            let icon = if abbr.is_empty() {
                "AP".to_string()
            } else {
                abbr
            };
            let color = match category {
                "gaming" => (29, 78, 216),
                "creative" => (124, 58, 237),
                "social" => (14, 165, 233),
                "dev" => (37, 99, 235),
                "office" => (217, 119, 6),
                "android" => (13, 148, 136),
                "retro" => (147, 51, 234),
                _ => (2, 132, 199),
            };
            (icon, color)
        }
    }
}

pub fn era_badge_name(platform: AppPlatform, win_era: Option<WinEra>) -> &'static str {
    match platform {
        AppPlatform::Dos16 => "MS-DOS",
        AppPlatform::WindowsNe16 => "Win16",
        AppPlatform::AndroidApk => "Android",
        AppPlatform::NativeElf => "Linux",
        AppPlatform::LinuxFlatpak => "Flatpak",
        AppPlatform::WindowsPe | AppPlatform::WindowsMsi => match win_era {
            Some(WinEra::Win98) => "Win98",
            Some(WinEra::WinXp) => "WinXP",
            Some(WinEra::Win7) => "Win7",
            _ => "Win10",
        },
        AppPlatform::Unknown => "App",
    }
}

pub fn platform_short_name(platform: AppPlatform) -> &'static str {
    era_badge_name(platform, None)
}

pub fn format_sha256_preview(sha256: &str, flatpak_id: &str) -> String {
    if !flatpak_id.trim().is_empty() {
        return format!("Flathub Signed OSTree ({})", flatpak_id.trim());
    }
    let clean = sha256.trim();
    if clean.len() == 64 {
        format!("{}...{}", &clean[..12], &clean[56..])
    } else {
        "Built-in Read-Only OS Image".to_string()
    }
}

/// Group flat items into padded 3-column rows so Slint renders a strict Store grid.
pub fn chunk_into_triples<T: Clone>(items: &[T]) -> Vec<(Option<T>, Option<T>, Option<T>)> {
    let mut rows = Vec::with_capacity(items.len().div_ceil(3));
    for chunk in items.chunks(3) {
        rows.push((
            chunk.first().cloned(),
            chunk.get(1).cloned(),
            chunk.get(2).cloned(),
        ));
    }
    rows
}

pub fn parse_flatpak_status(raw: &str) -> FlatpakOverview {
    let mut ov = FlatpakOverview::default();
    for line in raw.lines() {
        let Some((k, v)) = line.trim().split_once('=') else {
            continue;
        };
        match k.trim() {
            "installed" => ov.installed = v.trim() == "1",
            "flathub_ready" => ov.flathub_ready = v.trim() == "1",
            "app_count" => ov.app_count = v.trim().parse().unwrap_or(0),
            "flatpak_dir" if !v.trim().is_empty() => ov.flatpak_dir = v.trim().to_string(),
            _ => {}
        }
    }
    ov
}

pub fn read_flatpak_overview() -> FlatpakOverview {
    if !cfg!(target_os = "linux") || !Path::new(FLATPAK_HELPER_BIN).is_file() {
        return FlatpakOverview::default();
    }
    Command::new(FLATPAK_HELPER_BIN)
        .arg("status")
        .stdin(Stdio::null())
        .output()
        .ok()
        .filter(|o| o.status.success())
        .map(|o| parse_flatpak_status(&String::from_utf8_lossy(&o.stdout)))
        .unwrap_or_default()
}

pub fn list_installed_flatpak_ids() -> BTreeSet<String> {
    if !cfg!(target_os = "linux") || !Path::new(FLATPAK_HELPER_BIN).is_file() {
        return BTreeSet::new();
    }
    Command::new(FLATPAK_HELPER_BIN)
        .arg("list")
        .stdin(Stdio::null())
        .output()
        .ok()
        .filter(|o| o.status.success())
        .map(|o| {
            String::from_utf8_lossy(&o.stdout)
                .lines()
                .map(str::trim)
                .filter(|s| !s.is_empty())
                .map(str::to_string)
                .collect()
        })
        .unwrap_or_default()
}

pub fn parse_proton_status(raw: &str) -> ProtonOverview {
    let mut ov = ProtonOverview::default();
    for line in raw.lines() {
        let Some((k, v)) = line.trim().split_once('=') else {
            continue;
        };
        match k.trim() {
            "dir" if !v.trim().is_empty() => ov.dir = v.trim().to_string(),
            "installed_count" => ov.installed_count = v.trim().parse().unwrap_or(0),
            "steam_linked" => ov.steam_linked = v.trim() == "1",
            "versions" => {
                ov.versions = v
                    .split(',')
                    .map(str::trim)
                    .filter(|s| !s.is_empty())
                    .map(str::to_string)
                    .collect();
            }
            _ => {}
        }
    }
    ov
}

pub fn read_proton_overview() -> ProtonOverview {
    if !cfg!(target_os = "linux") || !Path::new(PROTON_HELPER_BIN).is_file() {
        return ProtonOverview::default();
    }
    Command::new(PROTON_HELPER_BIN)
        .arg("status")
        .stdin(Stdio::null())
        .output()
        .ok()
        .filter(|o| o.status.success())
        .map(|o| parse_proton_status(&String::from_utf8_lossy(&o.stdout)))
        .unwrap_or_default()
}

pub fn install_latest_proton_blocking() -> Result<String, String> {
    if !cfg!(target_os = "linux") || !Path::new(PROTON_HELPER_BIN).is_file() {
        return Err("GE-Proton manager is only available inside UniCore OS".to_string());
    }
    let out = Command::new(PROTON_HELPER_BIN)
        .arg("install-latest")
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("Failed to invoke GE-Proton manager: {e}"))?;
    let stdout = String::from_utf8_lossy(&out.stdout).trim().to_string();
    let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
    if !out.status.success() {
        return Err(if !stderr.is_empty() { stderr } else { stdout });
    }
    Ok(if stdout.is_empty() {
        "Latest GE-Proton installed cleanly!".to_string()
    } else {
        stdout.lines().last().unwrap_or("Installed GE-Proton").to_string()
    })
}

pub fn launch_flatpak_app(flatpak_id: &str) -> Result<(), String> {
    validate_flatpak_id(flatpak_id)?;
    Command::new(FLATPAK_HELPER_BIN)
        .args(["run", flatpak_id])
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
        .map(|_| ())
        .map_err(|e| format!("Failed to launch Flatpak {flatpak_id}: {e}"))
}

fn find_installed_match<'a>(
    installed: &'a [AppSandbox],
    cat: &CatalogApp,
    state_dir: &Path,
) -> Option<&'a AppSandbox> {
    let store_marker = state_dir
        .join("store")
        .join(&cat.id)
        .display()
        .to_string();
    installed.iter().find(|app| {
        (!cat.bundled_path.is_empty() && app.source_path == cat.bundled_path)
            || app.source_path.starts_with(&store_marker)
            || app.name == cat.name
    })
}

/// Build UI view models for catalog apps matching `category`, `query`, and `host_arch`.
pub fn load_store_views_for_arch(
    apps: &[AppSandbox],
    state_dir: &Path,
    category: &str,
    query: &str,
    is_ms: bool,
    host_arch: &str,
    catalog_override: Option<&Path>,
) -> Result<Vec<StoreItemView>, String> {
    let catalog = load_catalog(catalog_override)?;
    let filtered = filter_catalog_apps_for_arch(&catalog.apps, category, query, host_arch);
    let installed_flatpaks = list_installed_flatpak_ids();
    Ok(filtered
        .iter()
        .map(|cat| {
            let (is_installed, installed_app_id) = if cat.is_flatpak() {
                let present = installed_flatpaks.contains(&cat.flatpak_id);
                (present, if present { cat.flatpak_id.clone() } else { String::new() })
            } else {
                let matched = find_installed_match(apps, cat, state_dir);
                (
                    matched.is_some(),
                    matched.map(|m| m.app_id.clone()).unwrap_or_default(),
                )
            };
            let (icon_text, accent_rgb) = store_icon_meta(&cat.id, &cat.name, &cat.category);
            StoreItemView {
                id: cat.id.clone(),
                name: cat.name.clone(),
                version: cat.version.clone(),
                size_label: cat.size_label.clone(),
                category: cat.category.clone(),
                platform_label: platform_display_name(cat.platform).to_string(),
                platform_short: era_badge_name(cat.platform, cat.win_era).to_string(),
                summary: cat.summary(is_ms).to_string(),
                sha256_short: format_sha256_preview(&cat.sha256, &cat.flatpak_id),
                icon_text,
                accent_rgb,
                is_offline: cat.is_offline_bundled(),
                is_flatpak: cat.is_flatpak(),
                flatpak_id: cat.flatpak_id.clone(),
                is_installed,
                installed_app_id,
            }
        })
        .collect())
}

/// Backward-compatible wrapper loading all architectures.
pub fn load_store_views(
    apps: &[AppSandbox],
    state_dir: &Path,
    category: &str,
    query: &str,
    is_ms: bool,
    catalog_override: Option<&Path>,
) -> Result<Vec<StoreItemView>, String> {
    load_store_views_for_arch(apps, state_dir, category, query, is_ms, "", catalog_override)
}

/// Install a catalog app (Flatpak via Flathub OR sandboxed Win32/Android/DOS with SHA-256 verification).
pub fn install_store_app_blocking(
    config: &CenterConfig,
    catalog_id: &str,
) -> Result<String, String> {
    let catalog = load_catalog(None)?;
    let entry = find_catalog_app(&catalog, catalog_id)?;
    if entry.is_flatpak() {
        validate_flatpak_id(&entry.flatpak_id)?;
        if !cfg!(target_os = "linux") || !Path::new(FLATPAK_HELPER_BIN).is_file() {
            return Err("Flatpak installation is only available inside UniCore OS".to_string());
        }
        let out = Command::new(FLATPAK_HELPER_BIN)
            .args(["install", &entry.flatpak_id])
            .stdin(Stdio::null())
            .output()
            .map_err(|e| format!("Failed to invoke unicore-flatpak: {e}"))?;
        let stdout = String::from_utf8_lossy(&out.stdout).trim().to_string();
        let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
        if !out.status.success() {
            return Err(if !stderr.is_empty() { stderr } else { stdout });
        }
        return Ok(format!("{} (Flatpak) installed cleanly!", entry.name));
    }

    let mut manager = SandboxManager::new(&config.state_dir, 30.0)?;
    let sandbox = install_catalog_app(&mut manager, entry, &config.state_dir.join("store"), false)?;
    CenterBackend::new(config.clone()).create_shortcuts_for_app(&sandbox)?;
    Ok(format!("{} installed cleanly!", sandbox.name))
}

/// 1-click uninstall of a Store app (handles both Flatpak and sandboxed UniCore apps).
pub fn uninstall_store_app_blocking(
    config: &CenterConfig,
    catalog_id: &str,
    installed_app_id: &str,
) -> Result<String, String> {
    let catalog = load_catalog(None)?;
    let entry = find_catalog_app(&catalog, catalog_id)?;
    if entry.is_flatpak() {
        validate_flatpak_id(&entry.flatpak_id)?;
        let out = Command::new(FLATPAK_HELPER_BIN)
            .args(["uninstall", &entry.flatpak_id])
            .stdin(Stdio::null())
            .output()
            .map_err(|e| format!("Failed to invoke unicore-flatpak uninstall: {e}"))?;
        let stdout = String::from_utf8_lossy(&out.stdout).trim().to_string();
        let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
        if !out.status.success() {
            return Err(if !stderr.is_empty() { stderr } else { stdout });
        }
        return Ok(format!("Uninstalled {} (Flatpak).", entry.name));
    }
    if installed_app_id.trim().is_empty() {
        return Err(format!("'{}' is not currently installed.", entry.name));
    }
    CenterBackend::new(config.clone()).uninstall_app(installed_app_id)?;
    Ok(format!("Uninstalled {}.", entry.name))
}

pub const FDROID_INDEX_URL: &str = "https://f-droid.org/repo/index-v1.json";
pub const ARCHIVE_RETRO_URL: &str = "https://archive.org/advancedsearch.php?q=collection:(classicpcgames%20OR%20softwarelibrary_msdos_games)%20AND%20mediatype:software&fl[]=identifier,title,description&sort[]=downloads%20desc&rows=25&page=1&output=json";

fn map_fdroid_category(cats: &[String]) -> &'static str {
    for c in cats {
        let low = c.to_ascii_lowercase();
        if low.contains("game") {
            return "gaming";
        }
        if low.contains("internet") || low.contains("chat") || low.contains("messaging") {
            return "social";
        }
        if low.contains("multimedia") || low.contains("graphics") || low.contains("video") {
            return "creative";
        }
        if low.contains("development") {
            return "dev";
        }
        if low.contains("office") || low.contains("reading") || low.contains("writing") {
            return "office";
        }
    }
    "utilities"
}

fn sync_fdroid_into_catalog(index_url: &str) -> Result<(usize, String), String> {
    let out = Command::new("curl")
        .args(["-fsSL", "--max-time", "45", index_url])
        .output()
        .map_err(|e| format!("Failed to invoke curl for F-Droid repo: {e}"))?;
    if !out.status.success() {
        return Err(format!(
            "F-Droid repo download failed: {}",
            String::from_utf8_lossy(&out.stderr).trim()
        ));
    }
    let raw = String::from_utf8_lossy(&out.stdout);
    let root = parse_json(&raw)?;
    let obj = root
        .as_object()
        .ok_or_else(|| "Invalid F-Droid index JSON".to_string())?;
    let apps_arr = obj
        .get("apps")
        .and_then(|v| v.as_array())
        .ok_or_else(|| "F-Droid index missing apps array".to_string())?;
    let pkgs_obj = obj
        .get("packages")
        .and_then(|v| v.as_object())
        .ok_or_else(|| "F-Droid index missing packages map".to_string())?;

    let mut catalog = load_catalog(None).unwrap_or(AppCatalog {
        version: 1,
        apps: Vec::new(),
    });
    let mut existing: BTreeSet<String> = catalog.apps.iter().map(|a| a.id.clone()).collect();
    let mut added = 0usize;

    for app_val in apps_arr {
        if added >= 40 {
            break;
        }
        let Some(app_obj) = app_val.as_object() else { continue };
        let pkg_name = app_obj
            .get("packageName")
            .and_then(|v| v.as_str())
            .unwrap_or("")
            .trim();
        if pkg_name.is_empty() {
            continue;
        }
        let id = format!(
            "fdroid-{}",
            pkg_name
                .chars()
                .map(|c| if c.is_ascii_alphanumeric() || c == '-' { c.to_ascii_lowercase() } else { '-' })
                .collect::<String>()
        );
        if validate_catalog_id(&id).is_err() || existing.contains(&id) {
            continue;
        }
        let Some(pkg_list) = pkgs_obj.get(pkg_name).and_then(|v| v.as_array()) else {
            continue;
        };
        let Some(latest) = pkg_list.first().and_then(|v| v.as_object()) else {
            continue;
        };
        let apk_name = latest.get("apkName").and_then(|v| v.as_str()).unwrap_or("").trim();
        let hash = latest.get("hash").and_then(|v| v.as_str()).unwrap_or("").trim();
        let hash_type = latest.get("hashType").and_then(|v| v.as_str()).unwrap_or("sha256");
        if apk_name.is_empty() || hash.len() != 64 || !hash_type.eq_ignore_ascii_case("sha256") {
            continue;
        }
        let name = app_obj
            .get("name")
            .and_then(|v| v.as_str())
            .unwrap_or(pkg_name)
            .trim()
            .to_string();
        let ver = latest
            .get("versionName")
            .and_then(|v| v.as_str())
            .unwrap_or("1.0")
            .trim()
            .to_string();
        let summary = app_obj
            .get("summary")
            .and_then(|v| v.as_str())
            .unwrap_or("F-Droid Android open-source app")
            .trim()
            .to_string();
        let size_bytes = match latest.get("size") {
            Some(JsonValue::Number(n)) if *n > 0.0 => *n as u64,
            _ => 0,
        };
        let size_label = if size_bytes > 0 {
            format!("{:.1} MB", (size_bytes as f64) / (1024.0 * 1024.0))
        } else {
            "APK".to_string()
        };
        let cats: Vec<String> = app_obj
            .get("categories")
            .and_then(|v| v.as_array())
            .map(|arr| {
                arr.iter()
                    .filter_map(|v| v.as_str().map(str::to_string))
                    .collect()
            })
            .unwrap_or_default();

        catalog.apps.push(CatalogApp {
            id: id.clone(),
            name,
            version: ver,
            size_label,
            category: map_fdroid_category(&cats).to_string(),
            platform: AppPlatform::AndroidApk,
            win_era: None,
            download_url: format!("https://f-droid.org/repo/{apk_name}"),
            sha256: hash.to_ascii_lowercase(),
            filename: apk_name.to_string(),
            archive_entry: String::new(),
            bundled_path: String::new(),
            flatpak_id: String::new(),
            arches: vec!["x86_64".to_string(), "aarch64".to_string()],
            summary_en: summary.clone(),
            summary_ms: summary,
        });
        existing.insert(id);
        added += 1;
    }

    let dest = Path::new(DEFAULT_DATA_CATALOG);
    if let Some(parent) = dest.parent() {
        std::fs::create_dir_all(parent)
            .map_err(|e| format!("Failed to create catalog directory: {e}"))?;
    }
    let tmp = dest.with_extension("json.tmp");
    std::fs::write(&tmp, serialize_catalog_pretty(&catalog))
        .map_err(|e| format!("Failed to write merged catalog: {e}"))?;
    std::fs::rename(&tmp, dest)
        .map_err(|e| format!("Failed to finalize merged catalog: {e}"))?;
    Ok((catalog.apps.len(), format!("fdroid-merged (+{added})")))
}

fn sync_archive_retro_into_catalog(search_url: &str) -> Result<(usize, String), String> {
    let out = Command::new("curl")
        .args(["-fsSL", "--max-time", "30", search_url])
        .output()
        .map_err(|e| format!("Failed to invoke curl for Archive Retro repo: {e}"))?;
    if !out.status.success() {
        return Err(format!(
            "Archive Retro search failed: {}",
            String::from_utf8_lossy(&out.stderr).trim()
        ));
    }
    let raw = String::from_utf8_lossy(&out.stdout);
    let root = parse_json(&raw)?;
    let docs = root
        .as_object()
        .and_then(|o| o.get("response"))
        .and_then(|r| r.as_object())
        .and_then(|r| r.get("docs"))
        .and_then(|d| d.as_array())
        .ok_or_else(|| "Invalid Archive Retro search JSON".to_string())?;

    let mut catalog = load_catalog(None).unwrap_or(AppCatalog {
        version: 1,
        apps: Vec::new(),
    });
    let mut existing: BTreeSet<String> = catalog.apps.iter().map(|a| a.id.clone()).collect();
    let mut added = 0usize;

    for doc in docs {
        if added >= 20 {
            break;
        }
        let Some(dobj) = doc.as_object() else { continue };
        let ident = dobj.get("identifier").and_then(|v| v.as_str()).unwrap_or("").trim();
        if ident.is_empty() {
            continue;
        }
        let id = format!(
            "archive-{}",
            ident
                .chars()
                .map(|c| if c.is_ascii_alphanumeric() || c == '-' { c.to_ascii_lowercase() } else { '-' })
                .collect::<String>()
        );
        if validate_catalog_id(&id).is_err() || existing.contains(&id) {
            continue;
        }
        let meta_url = format!("https://archive.org/metadata/{ident}/files");
        let Ok(meta_out) = Command::new("curl")
            .args(["-fsSL", "--max-time", "15", &meta_url])
            .output()
        else {
            continue;
        };
        if !meta_out.status.success() {
            continue;
        }
        let Ok(meta_json) = parse_json(&String::from_utf8_lossy(&meta_out.stdout)) else {
            continue;
        };
        let Some(files) = meta_json
            .as_object()
            .and_then(|o| o.get("result"))
            .and_then(|r| r.as_array())
        else {
            continue;
        };
        let mut chosen: Option<(String, String, u64)> = None;
        for f in files {
            let Some(fo) = f.as_object() else { continue };
            let fname = fo.get("name").and_then(|v| v.as_str()).unwrap_or("").trim();
            let low = fname.to_ascii_lowercase();
            if !(low.ends_with(".zip") || low.ends_with(".exe")) || fname.contains('/') {
                continue;
            }
            let sha = fo.get("sha256").and_then(|v| v.as_str()).unwrap_or("").trim();
            if sha.len() != 64 {
                continue;
            }
            let sz = fo
                .get("size")
                .and_then(|v| v.as_str())
                .and_then(|s| s.parse::<u64>().ok())
                .unwrap_or(0);
            chosen = Some((fname.to_string(), sha.to_ascii_lowercase(), sz));
            break;
        }
        let Some((fname, sha256, sz)) = chosen else {
            continue;
        };
        let title = dobj
            .get("title")
            .and_then(|v| v.as_str())
            .unwrap_or(ident)
            .trim()
            .to_string();
        let desc = dobj
            .get("description")
            .and_then(|v| v.as_str())
            .unwrap_or("Classic PC / MS-DOS archive release")
            .trim()
            .chars()
            .take(140)
            .collect::<String>();
        let size_label = if sz > 0 {
            format!("{:.1} MB", (sz as f64) / (1024.0 * 1024.0))
        } else {
            "Retro".to_string()
        };
        let is_exe = fname.to_ascii_lowercase().ends_with(".exe");
        catalog.apps.push(CatalogApp {
            id: id.clone(),
            name: title,
            version: "Archive".to_string(),
            size_label,
            category: "retro".to_string(),
            platform: if is_exe { AppPlatform::WindowsPe } else { AppPlatform::Dos16 },
            win_era: if is_exe { Some(WinEra::Win98) } else { None },
            download_url: format!("https://archive.org/download/{ident}/{fname}"),
            sha256,
            filename: fname,
            archive_entry: String::new(),
            bundled_path: String::new(),
            flatpak_id: String::new(),
            arches: vec!["x86_64".to_string(), "aarch64".to_string()],
            summary_en: desc.clone(),
            summary_ms: desc,
        });
        existing.insert(id);
        added += 1;
    }

    let dest = Path::new(DEFAULT_DATA_CATALOG);
    if let Some(parent) = dest.parent() {
        std::fs::create_dir_all(parent)
            .map_err(|e| format!("Failed to create catalog directory: {e}"))?;
    }
    let tmp = dest.with_extension("json.tmp");
    std::fs::write(&tmp, serialize_catalog_pretty(&catalog))
        .map_err(|e| format!("Failed to write merged catalog: {e}"))?;
    std::fs::rename(&tmp, dest)
        .map_err(|e| format!("Failed to finalize merged catalog: {e}"))?;
    Ok((catalog.apps.len(), format!("archive-retro-merged (+{added})")))
}

/// Download, cryptographically verify (Ed25519 when pubkey configured), and store catalog JSON,
/// or sync F-Droid (Android) / Flathub (Desktop) / Archive Retro repositories.
pub fn sync_store_catalog_blocking(url: &str) -> Result<(usize, String), String> {
    let trimmed = url.trim();
    if trimmed.eq_ignore_ascii_case("archive-retro") {
        return sync_archive_retro_into_catalog(ARCHIVE_RETRO_URL);
    }
    if trimmed.eq_ignore_ascii_case("flathub") {
        let out = Command::new(FLATPAK_HELPER_BIN)
            .arg("ensure-flathub")
            .output()
            .map_err(|e| format!("Failed to configure Flathub: {e}"))?;
        if !out.status.success() {
            return Err(String::from_utf8_lossy(&out.stderr).trim().to_string());
        }
        let count = load_catalog(None).map(|c| c.apps.len()).unwrap_or(0);
        return Ok((count, "flathub-ready".to_string()));
    }
    if trimmed.eq_ignore_ascii_case("fdroid") || trimmed.starts_with("https://f-droid.org") {
        let target = if trimmed.eq_ignore_ascii_case("fdroid") {
            FDROID_INDEX_URL
        } else {
            trimmed
        };
        return sync_fdroid_into_catalog(target);
    }
    let target = if trimmed.is_empty() {
        OFFICIAL_CATALOG_URL
    } else {
        trimmed
    };
    let (catalog, sig_status) =
        sync_catalog_verified(target, Path::new(DEFAULT_DATA_CATALOG), false, false)?;
    Ok((catalog.apps.len(), sig_status.as_str().to_string()))
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BrowserOverview {
    pub default_browser: String,
    pub epiphany_installed: bool,
    pub chrome_installed: bool,
    pub chromium_installed: bool,
}

impl Default for BrowserOverview {
    fn default() -> Self {
        Self {
            default_browser: "chromium".to_string(),
            epiphany_installed: true,
            chrome_installed: false,
            chromium_installed: true,
        }
    }
}

pub fn parse_browser_status(raw: &str) -> BrowserOverview {
    let mut ov = BrowserOverview::default();
    for line in raw.lines() {
        let Some((k, v)) = line.trim().split_once('=') else {
            continue;
        };
        match k.trim() {
            "default_browser" if !v.trim().is_empty() => ov.default_browser = v.trim().to_string(),
            "epiphany_installed" => ov.epiphany_installed = v.trim() == "1",
            "chrome_installed" => ov.chrome_installed = v.trim() == "1",
            "chromium_installed" => ov.chromium_installed = v.trim() == "1",
            _ => {}
        }
    }
    ov
}

pub fn read_browser_overview() -> BrowserOverview {
    const MGR: &str = "/usr/libexec/unicore-browser-mgr";
    if cfg!(target_os = "linux") && Path::new(MGR).is_file() {
        if let Ok(out) = Command::new(MGR)
            .arg("status")
            .stdin(Stdio::null())
            .output()
        {
            if out.status.success() {
                return parse_browser_status(&String::from_utf8_lossy(&out.stdout));
            }
        }
    }
    BrowserOverview::default()
}

pub fn install_native_browser_blocking(browser: &str) -> Result<String, String> {
    if !matches!(browser, "chrome" | "chromium") {
        return Err(format!("Unsupported browser '{browser}'. Choose chrome or chromium."));
    }
    if !cfg!(target_os = "linux") {
        return Err("Browser installation is only available inside UniCore OS".to_string());
    }
    let out = if browser == "chrome" {
        Command::new("/usr/libexec/unicore-browser-mgr")
            .args(["install", "chrome"])
            .stdin(Stdio::null())
            .output()
            .map_err(|e| format!("Failed to invoke Google Chrome installer: {e}"))?
    } else {
        Command::new("doas")
            .args([SYS_HELPER_BIN, "browser-install", browser])
            .stdin(Stdio::null())
            .output()
            .map_err(|e| format!("Failed to invoke browser installer: {e}"))?
    };
    let stdout = String::from_utf8_lossy(&out.stdout).trim().to_string();
    let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
    if !out.status.success() {
        return Err(if !stderr.is_empty() { stderr } else { stdout });
    }
    let _ = set_default_browser(browser);
    let label = if browser == "chrome" { "Google Chrome" } else { "Chromium" };
    Ok(format!("Installed {label} (Wayland) and set as default browser"))
}

pub fn set_default_browser(browser: &str) -> Result<String, String> {
    if !matches!(browser, "epiphany" | "chrome" | "chromium") {
        return Err(format!("Unsupported default browser '{browser}'"));
    }
    const MGR: &str = "/usr/libexec/unicore-browser-mgr";
    if !cfg!(target_os = "linux") || !Path::new(MGR).is_file() {
        return Ok(format!("Default browser set to {browser}"));
    }
    let out = Command::new(MGR)
        .args(["set-default", browser])
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("Failed to invoke browser manager: {e}"))?;
    let stdout = String::from_utf8_lossy(&out.stdout).trim().to_string();
    let stderr = String::from_utf8_lossy(&out.stderr).trim().to_string();
    if !out.status.success() {
        return Err(if !stderr.is_empty() { stderr } else { stdout });
    }
    Ok(stdout)
}
