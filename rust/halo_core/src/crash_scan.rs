// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Zero-allocation backward byte scanner matching CrashEvidenceCollector::extractCrashZone.
 */

fn contains_bytes(haystack: &[u8], needle: &[u8]) -> bool {
    if needle.is_empty() || needle.len() > haystack.len() {
        return false;
    }
    haystack.windows(needle.len()).any(|w| w == needle)
}

fn contains_ascii_case_insensitive(haystack: &[u8], needle_lower: &[u8]) -> bool {
    if needle_lower.is_empty() || needle_lower.len() > haystack.len() {
        return false;
    }
    haystack
        .windows(needle_lower.len())
        .any(|w| w.iter().zip(needle_lower.iter()).all(|(a, b)| a.to_ascii_lowercase() == *b))
}

fn is_crash_marker(line: &[u8]) -> bool {
    contains_bytes(line, b"---- Minecraft Crash Report ----")
        || contains_bytes(line, b"# A fatal error has been detected")
        || contains_bytes(line, b"Exception in thread ")
        || contains_ascii_case_insensitive(line, b"fatal error")
}

/// Returns the byte offset inside `log` where the crash zone starts.
/// Matches `CrashEvidenceCollector::extractCrashZone` without allocating a line vector.
pub fn find_crash_zone_offset(log: &[u8]) -> usize {
    if log.is_empty() {
        return 0;
    }

    // Collect start byte offsets of up to the last 801 lines (enough to detect <= 400 and search last 800).
    const MAX_TRACK: usize = 801;
    let mut line_starts = Vec::with_capacity(MAX_TRACK);
    let mut pos = log.len();
    let mut truncated = false;

    loop {
        let search_end = pos;
        let line_start = match log[..search_end].iter().rposition(|&b| b == b'\n') {
            Some(nl) => nl + 1,
            None => 0,
        };
        line_starts.push(line_start);
        if line_starts.len() >= MAX_TRACK {
            truncated = line_start > 0;
            break;
        }
        if line_start == 0 {
            break;
        }
        pos = line_start - 1;
    }

    // `line_starts` is currently in reverse order (last line first).
    let total_tracked = line_starts.len();
    if !truncated && total_tracked <= 400 {
        return 0;
    }

    let search_count = total_tracked.min(800);
    let mut marker_from_end: Option<usize> = None;

    for i in 0..search_count {
        let start = line_starts[i];
        let end = if i == 0 { log.len() } else { line_starts[i - 1] - 1 };
        if is_crash_marker(&log[start..end]) {
            marker_from_end = Some(i);
            break;
        }
    }

    let start_from_end = match marker_from_end {
        Some(m) => {
            // markerIndex - 20 clamped to searchFloor and max 500 lines from end.
            let expanded = (m + 20).min(search_count - 1);
            expanded.min(499)
        }
        None => 399.min(total_tracked - 1),
    };

    line_starts[start_from_end]
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn short_log_returns_zero() {
        let log = b"line1\nline2\nline3";
        assert_eq!(find_crash_zone_offset(log), 0);
        assert_eq!(find_crash_zone_offset(b""), 0);
    }

    #[test]
    fn long_log_without_marker_returns_last_400_lines() {
        let mut s = String::new();
        for i in 0..1000 {
            s.push_str(&format!("info line {i}\n"));
        }
        let off = find_crash_zone_offset(s.as_bytes());
        let tail = std::str::from_utf8(&s.as_bytes()[off..]).unwrap();
        assert_eq!(tail.split('\n').count(), 400);
        assert!(tail.starts_with("info line 601\n"));
    }

    #[test]
    fn long_log_with_marker_backs_up_20_lines() {
        let mut s = String::new();
        for i in 0..1000 {
            if i == 700 {
                s.push_str("---- Minecraft Crash Report ----\n");
            } else {
                s.push_str(&format!("info line {i}\n"));
            }
        }
        let off = find_crash_zone_offset(s.as_bytes());
        let tail = std::str::from_utf8(&s.as_bytes()[off..]).unwrap();
        assert!(tail.starts_with("info line 680\n"));
        assert!(tail.contains("---- Minecraft Crash Report ----"));
    }
}
