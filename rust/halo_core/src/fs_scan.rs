// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Parallel symlink-safe recursive directory measurement (parity with InstanceStorageCleaner::measurePath).
 */

use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, AtomicUsize, Ordering};
use std::thread;

const DEFAULT_MAX_DEPTH: usize = 64;

fn walk_sequential(dir: &Path, depth: usize, max_depth: usize, out_bytes: &mut u64, out_files: &mut u64) {
    if depth > max_depth {
        return;
    }
    let Ok(entries) = fs::read_dir(dir) else {
        return;
    };
    for entry_res in entries {
        let Ok(entry) = entry_res else {
            continue;
        };
        let path = entry.path();
        let Ok(meta) = fs::symlink_metadata(&path) else {
            continue;
        };
        if meta.file_type().is_symlink() {
            continue;
        }
        if meta.is_dir() {
            walk_sequential(&path, depth + 1, max_depth, out_bytes, out_files);
        } else if meta.is_file() {
            *out_bytes = out_bytes.saturating_add(meta.len());
            *out_files = out_files.saturating_add(1);
        }
    }
}

pub fn measure_path(path: &Path, max_depth: usize) -> (u64, u64) {
    let limit = if max_depth == 0 { DEFAULT_MAX_DEPTH } else { max_depth };
    let Ok(meta) = fs::symlink_metadata(path) else {
        return (0, 0);
    };
    if meta.file_type().is_symlink() {
        return (0, 0);
    }
    if meta.is_file() {
        return (meta.len(), 1);
    }
    if !meta.is_dir() {
        return (0, 0);
    }

    let Ok(entries) = fs::read_dir(path) else {
        return (0, 0);
    };

    let mut total_bytes = 0u64;
    let mut total_files = 0u64;
    let mut subdirs: Vec<PathBuf> = Vec::new();

    for entry_res in entries {
        let Ok(entry) = entry_res else {
            continue;
        };
        let child = entry.path();
        let Ok(child_meta) = fs::symlink_metadata(&child) else {
            continue;
        };
        if child_meta.file_type().is_symlink() {
            continue;
        }
        if child_meta.is_dir() {
            subdirs.push(child);
        } else if child_meta.is_file() {
            total_bytes = total_bytes.saturating_add(child_meta.len());
            total_files = total_files.saturating_add(1);
        }
    }

    if subdirs.is_empty() || limit == 0 {
        return (total_bytes, total_files);
    }

    if subdirs.len() < 2 {
        for sub in &subdirs {
            walk_sequential(sub, 1, limit, &mut total_bytes, &mut total_files);
        }
        return (total_bytes, total_files);
    }

    let detected = thread::available_parallelism().map(|n| n.get()).unwrap_or(2);
    let workers = detected.min(8).min(subdirs.len()).max(1);
    let next = AtomicUsize::new(0);
    let acc_bytes = AtomicU64::new(total_bytes);
    let acc_files = AtomicU64::new(total_files);
    let subdirs_ref = &subdirs;

    thread::scope(|scope| {
        for _ in 0..workers {
            let next = &next;
            let acc_bytes = &acc_bytes;
            let acc_files = &acc_files;
            scope.spawn(move || {
                let mut local_bytes = 0u64;
                let mut local_files = 0u64;
                loop {
                    let idx = next.fetch_add(1, Ordering::Relaxed);
                    if idx >= subdirs_ref.len() {
                        break;
                    }
                    walk_sequential(&subdirs_ref[idx], 1, limit, &mut local_bytes, &mut local_files);
                }
                acc_bytes.fetch_add(local_bytes, Ordering::Relaxed);
                acc_files.fetch_add(local_files, Ordering::Relaxed);
            });
        }
    });

    (acc_bytes.load(Ordering::Relaxed), acc_files.load(Ordering::Relaxed))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn measures_nested_directories_and_files() {
        let root = std::env::temp_dir().join("halo_fs_scan_test");
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("a/nested")).unwrap();
        fs::create_dir_all(root.join("b")).unwrap();
        fs::write(root.join("top.bin"), vec![1u8; 10]).unwrap();
        fs::write(root.join("a/nested/f1.bin"), vec![2u8; 25]).unwrap();
        fs::write(root.join("b/f2.bin"), vec![3u8; 40]).unwrap();

        let (bytes, files) = measure_path(&root, 64);
        let _ = fs::remove_dir_all(&root);

        assert_eq!(files, 3);
        assert_eq!(bytes, 75);
    }

    #[test]
    fn missing_path_returns_zero() {
        let (bytes, files) = measure_path(Path::new("C:\\nonexistent\\halo_fs_scan_nope"), 64);
        assert_eq!((bytes, files), (0, 0));
    }
}
