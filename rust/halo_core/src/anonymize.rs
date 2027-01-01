// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Zero-regex single-pass UTF-8 log anonymizer matching all 17 rules of AnonymizeLog.cpp.
 */

fn is_word_byte(b: u8) -> bool {
    b.is_ascii_alphanumeric() || b == b'_'
}

fn is_ws(b: u8) -> bool {
    matches!(b, b' ' | b'\t' | b'\r' | b'\n' | 0x0B | 0x0C)
}

fn is_jwt_char(b: u8) -> bool {
    b.is_ascii_alphanumeric() || b == b'_' || b == b'-'
}

fn starts_with_ci(bytes: &[u8], pos: usize, needle_lower: &[u8]) -> bool {
    if pos + needle_lower.len() > bytes.len() {
        return false;
    }
    bytes[pos..pos + needle_lower.len()]
        .iter()
        .zip(needle_lower.iter())
        .all(|(a, b)| a.to_ascii_lowercase() == *b)
}

fn starts_with_exact(bytes: &[u8], pos: usize, needle: &[u8]) -> bool {
    bytes.get(pos..pos + needle.len()) == Some(needle)
}

fn skip_ws(bytes: &[u8], mut pos: usize) -> usize {
    while pos < bytes.len() && is_ws(bytes[pos]) {
        pos += 1;
    }
    pos
}

fn scan_non_ws(bytes: &[u8], mut pos: usize) -> usize {
    while pos < bytes.len() && !is_ws(bytes[pos]) {
        pos += 1;
    }
    pos
}

fn match_win_users(bytes: &[u8], pos: usize, sep: u8, needle_lower: &[u8]) -> Option<(usize, usize)> {
    // ([A-Za-z]:\\Users\\)[^\\\r\n\s"']+  or  ([A-Za-z]:/Users/)[^/\r\n\s"']+
    if pos + needle_lower.len() + 1 > bytes.len() || !bytes[pos].is_ascii_alphabetic() {
        return None;
    }
    if !starts_with_ci(bytes, pos + 1, needle_lower) {
        return None;
    }
    let prefix_end = pos + 1 + needle_lower.len();
    let mut end = prefix_end;
    while end < bytes.len() {
        let b = bytes[end];
        if b == sep || is_ws(b) || b == b'"' || b == b'\'' {
            break;
        }
        end += 1;
    }
    if end > prefix_end {
        Some((prefix_end, end))
    } else {
        None
    }
}

fn match_unix_user_dir(bytes: &[u8], pos: usize, prefix_lower: &[u8]) -> Option<(usize, usize)> {
    // (?<!\w)/(home|Users)/[^/\r\n]+/
    if pos > 0 && is_word_byte(bytes[pos - 1]) {
        return None;
    }
    if !starts_with_ci(bytes, pos, prefix_lower) {
        return None;
    }
    let prefix_end = pos + prefix_lower.len();
    let mut end = prefix_end;
    while end < bytes.len() {
        let b = bytes[end];
        if b == b'\r' || b == b'\n' {
            return None;
        }
        if b == b'/' {
            return if end > prefix_end { Some((prefix_end, end + 1)) } else { None };
        }
        end += 1;
    }
    None
}

fn match_env_var(bytes: &[u8], pos: usize) -> Option<(usize, usize)> {
    // ^(USERNAME|USERPROFILE|COMPUTERNAME)=[^\r\n]+
    if pos > 0 && bytes[pos - 1] != b'\n' && bytes[pos - 1] != b'\r' {
        return None;
    }
    const KEYS: [&[u8]; 3] = [b"username=", b"userprofile=", b"computername="];
    for key in KEYS {
        if starts_with_ci(bytes, pos, key) {
            let prefix_end = pos + key.len();
            let mut end = prefix_end;
            while end < bytes.len() && bytes[end] != b'\r' && bytes[end] != b'\n' {
                end += 1;
            }
            if end > prefix_end {
                return Some((prefix_end, end));
            }
        }
    }
    None
}

fn match_cli_arg(bytes: &[u8], pos: usize, flag: &[u8]) -> Option<(usize, usize)> {
    // (--flag(?:=|\s+))\S+
    if !starts_with_exact(bytes, pos, flag) {
        return None;
    }
    let after = pos + flag.len();
    if after >= bytes.len() {
        return None;
    }
    let val_start = if bytes[after] == b'=' {
        after + 1
    } else if is_ws(bytes[after]) {
        skip_ws(bytes, after)
    } else {
        return None;
    };
    let val_end = scan_non_ws(bytes, val_start);
    if val_end > val_start {
        Some((val_start, val_end))
    } else {
        None
    }
}

fn match_json_secret(bytes: &[u8], pos: usize) -> Option<(usize, usize)> {
    // ("(?:accessToken|access_token|refresh_token|clientToken|id_token)"\s*:\s*)"[^"]+"
    const KEYS: [&[u8]; 5] = [
        b"\"accesstoken\"",
        b"\"access_token\"",
        b"\"refresh_token\"",
        b"\"clienttoken\"",
        b"\"id_token\"",
    ];
    for key in KEYS {
        if starts_with_ci(bytes, pos, key) {
            let mut p = skip_ws(bytes, pos + key.len());
            if bytes.get(p) != Some(&b':') {
                return None;
            }
            p = skip_ws(bytes, p + 1);
            if bytes.get(p) != Some(&b'"') {
                return None;
            }
            let val_start = p + 1;
            let mut end = val_start;
            while end < bytes.len() && bytes[end] != b'"' {
                end += 1;
            }
            if end < bytes.len() && end > val_start {
                return Some((val_start, end));
            }
            return None;
        }
    }
    None
}

fn match_jwt(bytes: &[u8], pos: usize) -> Option<usize> {
    // \beyJ[A-Za-z0-9_-]{6,}\.[A-Za-z0-9_-]{6,}\.[A-Za-z0-9_-]{6,}\b
    if pos > 0 && is_word_byte(bytes[pos - 1]) {
        return None;
    }
    if !starts_with_exact(bytes, pos, b"eyJ") {
        return None;
    }
    let mut p = pos + 3;
    let mut seg1 = 0usize;
    while p < bytes.len() && is_jwt_char(bytes[p]) {
        p += 1;
        seg1 += 1;
    }
    if seg1 < 6 || bytes.get(p) != Some(&b'.') {
        return None;
    }
    p += 1;
    let mut seg2 = 0usize;
    while p < bytes.len() && is_jwt_char(bytes[p]) {
        p += 1;
        seg2 += 1;
    }
    if seg2 < 6 || bytes.get(p) != Some(&b'.') {
        return None;
    }
    p += 1;
    let mut seg3 = 0usize;
    while p < bytes.len() && is_jwt_char(bytes[p]) {
        p += 1;
        seg3 += 1;
    }
    if seg3 < 6 {
        return None;
    }
    if p < bytes.len() && is_word_byte(bytes[p]) {
        return None;
    }
    Some(p)
}

fn match_url_creds(bytes: &[u8], pos: usize) -> Option<(usize, usize)> {
    // ((?:https?|socks5h?)://)([^/\s:@]+):([^/\s@]+)@
    const SCHEMES: [&[u8]; 4] = [b"https://", b"http://", b"socks5h://", b"socks5://"];
    for scheme in SCHEMES {
        if starts_with_ci(bytes, pos, scheme) {
            let user_start = pos + scheme.len();
            let mut p = user_start;
            while p < bytes.len() && !is_ws(bytes[p]) && bytes[p] != b'/' && bytes[p] != b':' && bytes[p] != b'@' {
                p += 1;
            }
            if p == user_start || bytes.get(p) != Some(&b':') {
                return None;
            }
            let pass_start = p + 1;
            p = pass_start;
            while p < bytes.len() && !is_ws(bytes[p]) && bytes[p] != b'/' && bytes[p] != b'@' {
                p += 1;
            }
            if p == pass_start || bytes.get(p) != Some(&b'@') {
                return None;
            }
            return Some((user_start, p));
        }
    }
    None
}

/// Anonymizes sensitive tokens and paths in a single pass.
/// Returns `None` if no rule matched (zero allocations on clean logs).
pub fn anonymize_log_bytes(input: &[u8]) -> Option<Vec<u8>> {
    let mut out: Option<Vec<u8>> = None;
    let mut i = 0usize;
    let mut last_copied = 0usize;

    let replace_range = |out: &mut Option<Vec<u8>>, last: &mut usize, start: usize, end: usize, repl: &[u8]| {
        let buf = out.get_or_insert_with(|| Vec::with_capacity(input.len() + 64));
        buf.extend_from_slice(&input[*last..start]);
        buf.extend_from_slice(repl);
        *last = end;
    };

    while i < input.len() {
        let b = input[i];

        // Windows paths: X:\Users\<user> or X:/Users/<user>
        if b.is_ascii_alphabetic() && input.get(i + 1) == Some(&b':') {
            if let Some((s, e)) = match_win_users(input, i, b'\\', b":\\users\\") {
                replace_range(&mut out, &mut last_copied, s, e, b"********");
                i = e;
                continue;
            }
            if let Some((s, e)) = match_win_users(input, i, b'/', b":/users/") {
                replace_range(&mut out, &mut last_copied, s, e, b"********");
                i = e;
                continue;
            }
        }

        // Unix/macOS paths
        if b == b'/' {
            if let Some((s, e)) = match_unix_user_dir(input, i, b"/home/") {
                replace_range(&mut out, &mut last_copied, s, e, b"********/");
                i = e;
                continue;
            }
            if let Some((s, e)) = match_unix_user_dir(input, i, b"/users/") {
                replace_range(&mut out, &mut last_copied, s, e, b"********/");
                i = e;
                continue;
            }
        }

        // hs_err env vars at start of line
        if matches!(b, b'u' | b'U' | b'c' | b'C') {
            if let Some((s, e)) = match_env_var(input, i) {
                replace_range(&mut out, &mut last_copied, s, e, b"********");
                i = e;
                continue;
            }
        }

        // (Session ID is ...)
        if b == b'(' && starts_with_ci(input, i, b"(session id is ") {
            let val_start = i + 15;
            if let Some(rel_end) = input[val_start..].iter().position(|&ch| ch == b')') {
                if rel_end > 0 {
                    replace_range(&mut out, &mut last_copied, val_start, val_start + rel_end, b"<SESSION_TOKEN>");
                    i = val_start + rel_end + 1;
                    continue;
                }
            }
        }

        // new refresh token: "..."
        if matches!(b, b'n' | b'N') && starts_with_ci(input, i, b"new refresh token: \"") {
            let val_start = i + 20;
            if let Some(rel_end) = input[val_start..].iter().position(|&ch| ch == b'"') {
                if rel_end > 0 {
                    replace_range(&mut out, &mut last_copied, val_start, val_start + rel_end, b"<TOKEN>");
                    i = val_start + rel_end + 1;
                    continue;
                }
            }
        }

        // "device_code" : "..." and JSON secret fields
        if b == b'"' {
            if starts_with_ci(input, i, b"\"device_code\"") {
                let mut p = skip_ws(input, i + 13);
                if input.get(p) == Some(&b':') {
                    p = skip_ws(input, p + 1);
                    if input.get(p) == Some(&b'"') {
                        let val_start = p + 1;
                        if let Some(rel_end) = input[val_start..].iter().position(|&ch| ch == b'"') {
                            if rel_end > 0 {
                                let end = val_start + rel_end + 1;
                                replace_range(&mut out, &mut last_copied, i, end, b"\"device_code\" :  \"<DEVICE_CODE>\"");
                                i = end;
                                continue;
                            }
                        }
                    }
                }
            }
            if let Some((s, e)) = match_json_secret(input, i) {
                replace_range(&mut out, &mut last_copied, s, e, b"<REDACTED>");
                i = e + 1;
                continue;
            }
        }

        // CLI arguments
        if b == b'-' && input.get(i + 1) == Some(&b'-') {
            let mut matched = false;
            for (flag, repl) in [
                (&b"--accessToken"[..], &b"<ACCESS_TOKEN>"[..]),
                (&b"--uuid"[..], &b"<UUID>"[..]),
                (&b"--clientId"[..], &b"<CLIENT_ID>"[..]),
                (&b"--xuid"[..], &b"<XUID>"[..]),
            ] {
                if let Some((s, e)) = match_cli_arg(input, i, flag) {
                    replace_range(&mut out, &mut last_copied, s, e, repl);
                    i = e;
                    matched = true;
                    break;
                }
            }
            if matched {
                continue;
            }
        }

        // token:<access>:<profile>
        if b == b't' && starts_with_exact(input, i, b"token:") {
            let s1 = i + 6;
            let mut p = s1;
            while p < input.len() && input[p] != b':' && !is_ws(input[p]) {
                p += 1;
            }
            if p > s1 && input.get(p) == Some(&b':') {
                let s2 = p + 1;
                let mut e2 = s2;
                while e2 < input.len() && input[e2] != b':' && !is_ws(input[e2]) {
                    e2 += 1;
                }
                if e2 > s2 {
                    replace_range(&mut out, &mut last_copied, s1, e2, b"<ACCESS_TOKEN>:<PROFILE_ID>");
                    i = e2;
                    continue;
                }
            }
        }

        // Authorization: Bearer <token>
        if matches!(b, b'a' | b'A') && starts_with_ci(input, i, b"authorization") {
            let mut p = skip_ws(input, i + 13);
            if input.get(p) == Some(&b':') {
                p = skip_ws(input, p + 1);
                if starts_with_ci(input, p, b"bearer") {
                    let after_bearer = p + 6;
                    if after_bearer < input.len() && is_ws(input[after_bearer]) {
                        let tok_start = skip_ws(input, after_bearer);
                        let tok_end = scan_non_ws(input, tok_start);
                        if tok_end > tok_start {
                            replace_range(&mut out, &mut last_copied, tok_start, tok_end, b"<BEARER_TOKEN>");
                            i = tok_end;
                            continue;
                        }
                    }
                }
            }
        }

        // JWT token
        if b == b'e' {
            if let Some(end) = match_jwt(input, i) {
                replace_range(&mut out, &mut last_copied, i, end, b"<JWT_TOKEN>");
                i = end;
                continue;
            }
        }

        // URL credentials
        if matches!(b, b'h' | b'H' | b's' | b'S') {
            if let Some((s, e)) = match_url_creds(input, i) {
                replace_range(&mut out, &mut last_copied, s, e, b"***:***");
                i = e + 1;
                continue;
            }
        }

        i += 1;
    }

    if let Some(mut buf) = out {
        buf.extend_from_slice(&input[last_copied..]);
        Some(buf)
    } else {
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn clean_log_does_not_allocate() {
        let log = b"Minecraft 1.21.1 launching\nConnecting to 192.168.1.10:25565\n";
        assert!(anonymize_log_bytes(log).is_none());
    }

    #[test]
    fn redacts_all_sensitive_rules() {
        let raw = concat!(
            "D:\\Users\\Alice\\AppData\\log\n",
            "E:/Users/Иван/game/options.txt\n",
            "USERNAME=SecretName\n",
            "/home/bob/.local/share\n",
            "/Users/carol/Library\n",
            "(Session ID is sess_123)\n",
            "new refresh token: \"ref_456\"\n",
            "\"device_code\" : \"dev_789\"\n",
            "--accessToken a1 --uuid u2 --clientId c3 --xuid x4\n",
            "token:t1:p2\n",
            "Authorization: Bearer br_secret\n",
            "eyJhbGciOiJSUzI1NiJ9.eyJzdWIiOiIxMjM0NTY3ODkwIn0.sigPart123456\n",
            "{\"accessToken\":\"v1\",\"refresh_token\":\"v2\"}\n",
            "http://user:pass@proxy.example:8080\n",
        );
        let out = String::from_utf8(anonymize_log_bytes(raw.as_bytes()).unwrap()).unwrap();
        for leaked in [
            "Alice", "Иван", "SecretName", "bob", "carol", "sess_123", "ref_456",
            "dev_789", "a1", "u2", "c3", "x4", "t1", "p2", "br_secret", "sigPart123456",
            "v1", "v2", "user:pass",
        ] {
            assert!(!out.contains(leaked), "leaked {leaked} in:\n{out}");
        }
        assert!(out.contains("D:\\Users\\********\\AppData\\log"));
        assert!(out.contains("E:/Users/********/game/options.txt"));
        assert!(out.contains("USERNAME=********"));
        assert!(out.contains("\"device_code\" :  \"<DEVICE_CODE>\""));
        assert!(out.contains("http://***:***@proxy.example:8080"));
    }
}
