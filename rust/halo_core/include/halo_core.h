// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Halo Launcher - Minecraft Launcher
 *  Copyright (C) 2026 introllmortal <introllmortal@users.noreply.github.com>
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Computes lowercase hex SHA-1 digests for multiple UTF-8 file paths in parallel.
 *
 * paths:     array of `count` null-terminated UTF-8 file paths.
 * out_hex:   array of `count` pointers to buffers of at least 41 bytes (40 hex + NUL).
 *            On read failure for an entry, that buffer is set to "".
 * max_threads: max worker threads (0 = auto based on CPU count, capped at 8).
 *
 * Returns number of files hashed successfully, or -1 on invalid arguments / internal error.
 */
int32_t halo_hash_files_sha1_batch(const char* const* paths, char* const* out_hex, size_t count, size_t max_threads);

/**
 * Computes lowercase hex SHA-256 digest for a single UTF-8 file path.
 *
 * out_hex: buffer of at least 65 bytes (64 hex + NUL).
 * Returns 0 on success, non-zero on error.
 */
int32_t halo_hash_file_sha256(const char* path, char* out_hex, size_t out_cap);

/**
 * Normalizes a raw ZIP entry path for instance metadata (`mmc-pack.json`).
 * Exact parity with ZipRangeUtils::normalizeInstanceMetadataPath.
 *
 * Writes normalized UTF-8 string into `out_buf` (with NUL terminator) if accepted,
 * or empty string if rejected. Returns 1 if accepted, 0 if rejected, -1 on error.
 */
int32_t halo_normalize_metadata_path(const char* raw_ptr, size_t raw_len, char* out_buf, size_t out_cap);

/**
 * Finds the starting byte offset of the crash zone inside a UTF-8 console log
 * using zero-allocation backward scanning (parity with CrashEvidenceCollector::extractCrashZone).
 *
 * Returns byte offset in [0, log_len], or log_len on error.
 */
size_t halo_find_crash_zone_offset(const uint8_t* log_ptr, size_t log_len);

#ifdef __cplusplus
}
#endif
