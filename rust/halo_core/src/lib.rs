// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Halo Launcher - Rust core acceleration library (C FFI).
 */

pub mod crash_scan;
pub mod sha;
pub mod zip_path;

use std::ffi::CStr;
use std::os::raw::c_char;
use std::panic::catch_unwind;
use std::path::Path;
use std::slice;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::thread;

fn write_c_str(out_buf: *mut c_char, out_cap: usize, value: &str) -> bool {
    if out_buf.is_null() || out_cap == 0 {
        return false;
    }
    let bytes = value.as_bytes();
    if bytes.len() + 1 > out_cap {
        return false;
    }
    unsafe {
        std::ptr::copy_nonoverlapping(bytes.as_ptr(), out_buf as *mut u8, bytes.len());
        *out_buf.add(bytes.len()) = 0;
    }
    true
}

#[no_mangle]
pub extern "C" fn halo_hash_files_sha1_batch(
    paths: *const *const c_char,
    out_hex: *const *mut c_char,
    count: usize,
    max_threads: usize,
) -> i32 {
    if count == 0 {
        return 0;
    }
    if paths.is_null() || out_hex.is_null() {
        return -1;
    }

    let result = catch_unwind(|| {
        let mut owned_paths = Vec::with_capacity(count);
        let mut out_ptrs = Vec::with_capacity(count);
        unsafe {
            for i in 0..count {
                let p = *paths.add(i);
                let o = *out_hex.add(i);
                if o.is_null() {
                    return -1;
                }
                *o = 0;
                out_ptrs.push(o as usize);
                if p.is_null() {
                    owned_paths.push(None);
                } else {
                    match CStr::from_ptr(p).to_str() {
                        Ok(s) if !s.is_empty() => owned_paths.push(Some(s.to_owned())),
                        _ => owned_paths.push(None),
                    }
                }
            }
        }

        let detected = thread::available_parallelism().map(|n| n.get()).unwrap_or(2);
        let worker_cap = if max_threads == 0 { 8 } else { max_threads };
        let num_workers = detected.min(worker_cap).min(count).max(1);

        let next_idx = AtomicUsize::new(0);
        let ok_count = AtomicUsize::new(0);
        let paths_ref = &owned_paths;
        let out_ref = &out_ptrs;

        thread::scope(|scope| {
            for _ in 0..num_workers {
                let next_idx = &next_idx;
                let ok_count = &ok_count;
                scope.spawn(move || loop {
                    let i = next_idx.fetch_add(1, Ordering::Relaxed);
                    if i >= count {
                        break;
                    }
                    if let Some(ref path_str) = paths_ref[i] {
                        if let Ok(hex) = sha::hash_file_sha1_hex(Path::new(path_str)) {
                            if write_c_str(out_ref[i] as *mut c_char, 41, &hex) {
                                ok_count.fetch_add(1, Ordering::Relaxed);
                            }
                        }
                    }
                });
            }
        });

        ok_count.load(Ordering::Relaxed) as i32
    });

    result.unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn halo_hash_file_sha256(path: *const c_char, out_hex: *mut c_char, out_cap: usize) -> i32 {
    if path.is_null() || out_hex.is_null() || out_cap < 65 {
        return -1;
    }
    let result = catch_unwind(|| {
        let s = unsafe {
            match CStr::from_ptr(path).to_str() {
                Ok(v) => v,
                Err(_) => return -2,
            }
        };
        match sha::hash_file_sha256_hex(Path::new(s)) {
            Ok(hex) if write_c_str(out_hex, out_cap, &hex) => 0,
            _ => -3,
        }
    });
    result.unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn halo_normalize_metadata_path(
    raw_ptr: *const c_char,
    raw_len: usize,
    out_buf: *mut c_char,
    out_cap: usize,
) -> i32 {
    if out_buf.is_null() || out_cap == 0 {
        return -1;
    }
    unsafe {
        *out_buf = 0;
    }
    if raw_ptr.is_null() || raw_len == 0 {
        return 0;
    }
    let result = catch_unwind(|| {
        let bytes = unsafe { slice::from_raw_parts(raw_ptr as *const u8, raw_len) };
        let raw = match std::str::from_utf8(bytes) {
            Ok(v) => v,
            Err(_) => return 0,
        };
        match zip_path::normalize_instance_metadata_path(raw) {
            Some(normalized) => {
                if write_c_str(out_buf, out_cap, normalized) {
                    1
                } else {
                    -1
                }
            }
            None => 0,
        }
    });
    result.unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn halo_find_crash_zone_offset(log_ptr: *const u8, log_len: usize) -> usize {
    if log_ptr.is_null() || log_len == 0 {
        return 0;
    }
    let result = catch_unwind(|| {
        let bytes = unsafe { slice::from_raw_parts(log_ptr, log_len) };
        crash_scan::find_crash_zone_offset(bytes)
    });
    result.unwrap_or(log_len)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::CString;

    #[test]
    fn ffi_batch_sha1_matches_single() {
        let tmp = std::env::temp_dir().join("halo_core_batch_test.bin");
        std::fs::write(&tmp, b"abc").unwrap();
        let cpath = CString::new(tmp.to_string_lossy().as_ref()).unwrap();
        let missing = CString::new("C:\\nonexistent\\halo_core_nope.bin").unwrap();
        let paths = [cpath.as_ptr(), missing.as_ptr()];
        let mut buf0 = [0u8; 41];
        let mut buf1 = [0u8; 41];
        let outs = [buf0.as_mut_ptr() as *mut c_char, buf1.as_mut_ptr() as *mut c_char];

        let ok = halo_hash_files_sha1_batch(paths.as_ptr(), outs.as_ptr(), 2, 2);
        let _ = std::fs::remove_file(&tmp);

        assert_eq!(ok, 1);
        assert_eq!(
            unsafe { CStr::from_ptr(buf0.as_ptr() as *const c_char) }.to_str().unwrap(),
            "a9993e364706816aba3e25717850c26c9cd0d89d"
        );
        assert_eq!(unsafe { CStr::from_ptr(buf1.as_ptr() as *const c_char) }.to_str().unwrap(), "");
    }
}
