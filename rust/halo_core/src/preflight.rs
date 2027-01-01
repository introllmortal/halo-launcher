// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Zero-regex preflight helpers (parity with LaunchPreflightCheck.cpp).
 */

fn parse_digits(bytes: &[u8], mut pos: usize) -> Option<(i32, usize)> {
    let start = pos;
    let mut val = 0i32;
    while pos < bytes.len() && bytes[pos].is_ascii_digit() {
        val = val.saturating_mul(10).saturating_add((bytes[pos] - b'0') as i32);
        pos += 1;
    }
    if pos > start {
        Some((val, pos))
    } else {
        None
    }
}

/// Parity port of `LaunchPreflightCheck::requiredJavaMajorForMinecraft`.
pub fn required_java_major(mc_version: &str) -> i32 {
    let trimmed = mc_version.trim_start();
    let bytes = trimmed.as_bytes();
    let Some((major, p1)) = parse_digits(bytes, 0) else {
        return 0;
    };
    if bytes.get(p1) != Some(&b'.') {
        return 0;
    }
    let Some((minor, p2)) = parse_digits(bytes, p1 + 1) else {
        return 0;
    };
    let patch = if bytes.get(p2) == Some(&b'.') {
        parse_digits(bytes, p2 + 1).map(|(v, _)| v).unwrap_or(0)
    } else {
        0
    };

    if major > 1 || (major == 1 && (minor > 20 || (minor == 20 && patch >= 5))) {
        21
    } else if major == 1 && minor >= 18 {
        17
    } else if major == 1 && minor == 17 {
        16
    } else if major >= 1 {
        8
    } else {
        0
    }
}

fn is_version_boundary_at(bytes: &[u8], pos: usize) -> bool {
    // Matches: (?:[-_+](?:v?\d[\d.]*|mc\d[\d.]*|build\.\d+)).*$ (case-insensitive)
    if !matches!(bytes.get(pos), Some(b'-' | b'_' | b'+')) {
        return false;
    }
    let p = pos + 1;
    let Some(&first) = bytes.get(p) else {
        return false;
    };
    if first.is_ascii_digit() {
        return true;
    }
    if matches!(first, b'v' | b'V') && bytes.get(p + 1).map(|b| b.is_ascii_digit()).unwrap_or(false) {
        return true;
    }
    if bytes.get(p..p + 2).map(|s| s.eq_ignore_ascii_case(b"mc")).unwrap_or(false)
        && bytes.get(p + 2).map(|b| b.is_ascii_digit()).unwrap_or(false)
    {
        return true;
    }
    if bytes.get(p..p + 6).map(|s| s.eq_ignore_ascii_case(b"build.")).unwrap_or(false)
        && bytes.get(p + 6).map(|b| b.is_ascii_digit()).unwrap_or(false)
    {
        return true;
    }
    false
}

/// Parity port of `LaunchPreflightCheck::normalizeModSlug`.
pub fn normalize_mod_slug(file_name: &str) -> String {
    let mut stem = file_name;
    if stem.len() >= 4 && stem[stem.len() - 4..].eq_ignore_ascii_case(".jar") {
        stem = &stem[..stem.len() - 4];
    }
    let bytes = stem.as_bytes();
    let mut cut = stem.len();
    for i in 0..bytes.len() {
        if is_version_boundary_at(bytes, i) {
            cut = i;
            break;
        }
    }
    stem[..cut].trim().to_lowercase()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn java_version_rules() {
        assert_eq!(required_java_major("1.21.1"), 21);
        assert_eq!(required_java_major("1.20.5"), 21);
        assert_eq!(required_java_major("1.20.6"), 21);
        assert_eq!(required_java_major("1.20.4"), 17);
        assert_eq!(required_java_major("1.18.2"), 17);
        assert_eq!(required_java_major("1.17.1"), 16);
        assert_eq!(required_java_major("1.16.5"), 8);
        assert_eq!(required_java_major("1.12.2"), 8);
        assert_eq!(required_java_major("2.0"), 21);
        assert_eq!(required_java_major("invalid"), 0);
    }

    #[test]
    fn mod_slug_normalization() {
        assert_eq!(normalize_mod_slug("create-1.21.1-6.0.6.jar"), "create");
        assert_eq!(normalize_mod_slug("Diorama_mc1.21.1-0.16.0.JAR"), "diorama");
        assert_eq!(normalize_mod_slug("jei+v19.2.0.jar"), "jei");
        assert_eq!(normalize_mod_slug("coolmod-build.42.jar"), "coolmod");
        assert_eq!(normalize_mod_slug("no-version-mod.jar"), "no-version-mod");
    }
}
