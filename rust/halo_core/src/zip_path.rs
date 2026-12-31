// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Parity port of ZipRangeUtils::normalizeInstanceMetadataPath.
 */

const BLOCKED_TOP_DIRS: &[&str] = &[
    ".minecraft",
    "minecraft",
    "overrides",
    "patches",
    "saves",
    "screenshots",
    "backups",
    "logs",
    "crash-reports",
    ".delta_staging",
    ".delta_backup",
    "mods",
    "kubejs",
    "config",
    "defaultconfigs",
    "resourcepacks",
    "shaderpacks",
    "datapacks",
];

pub fn normalize_instance_metadata_path(raw: &str) -> Option<&'static str> {
    if raw.is_empty() || raw.starts_with('/') || raw.starts_with('\\') || raw.contains(':') {
        return None;
    }

    let mut cleaned = raw.replace('\\', "/");
    while let Some(stripped) = cleaned.strip_prefix("./") {
        cleaned = stripped.to_string();
    }
    if cleaned.is_empty() || cleaned.starts_with('/') || cleaned.ends_with('/') {
        return None;
    }

    let parts: Vec<&str> = cleaned.split('/').collect();
    if parts.is_empty() || parts.len() > 2 {
        return None;
    }
    if parts.iter().any(|p| p.is_empty() || *p == "." || *p == "..") {
        return None;
    }
    if !parts[parts.len() - 1].eq_ignore_ascii_case("mmc-pack.json") {
        return None;
    }
    if parts.len() == 2 {
        let top = parts[0].to_ascii_lowercase();
        if BLOCKED_TOP_DIRS.contains(&top.as_str()) {
            return None;
        }
    }
    Some("mmc-pack.json")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn accepts_valid_metadata_paths() {
        assert_eq!(normalize_instance_metadata_path("mmc-pack.json"), Some("mmc-pack.json"));
        assert_eq!(normalize_instance_metadata_path("./mmc-pack.json"), Some("mmc-pack.json"));
        assert_eq!(normalize_instance_metadata_path("PackRoot/MMC-PACK.JSON"), Some("mmc-pack.json"));
        assert_eq!(normalize_instance_metadata_path(".\\PackRoot\\mmc-pack.json"), Some("mmc-pack.json"));
    }

    #[test]
    fn rejects_unsafe_or_blocked_paths() {
        assert_eq!(normalize_instance_metadata_path(""), None);
        assert_eq!(normalize_instance_metadata_path("/mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path("C:/mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path("../mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path("a/b/mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path("mods/mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path(".minecraft/mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path("overrides/mmc-pack.json"), None);
        assert_eq!(normalize_instance_metadata_path("instance.cfg"), None);
    }
}
