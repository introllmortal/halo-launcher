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

/**
 * IEEE 802.3 CRC-32 for an in-memory buffer (0 for empty buffer).
 */
uint32_t halo_crc32_bytes(const uint8_t* ptr, size_t len);

/**
 * Streams a UTF-8 file path in 64 KiB chunks and writes its CRC-32 and byte length.
 * Returns 0 on success, non-zero on error.
 */
int32_t halo_crc32_file(const char* path, uint32_t* out_crc, uint64_t* out_size);

typedef struct HaloZipEocdInfo {
    uint8_t valid;
    uint64_t cd_offset;
    uint64_t cd_size;
    uint64_t entry_count;
} HaloZipEocdInfo;

/**
 * Safely parses a standard EOCD or ZIP64 EOCD record from the tail slice of a ZIP archive.
 * Returns 0 on success (inspect out_info->valid), -1 on invalid arguments / error.
 */
int32_t halo_parse_zip_eocd(const uint8_t* tail_ptr,
                            size_t tail_len,
                            uint64_t tail_start_offset,
                            uint64_t total_zip_size,
                            HaloZipEocdInfo* out_info);

/**
 * Single-pass zero-regex log anonymizer (all 17 rules of AnonymizeLog.cpp).
 *
 * Returns:
 *   0  -> no changes needed (input clean, out_buf untouched)
 *   1  -> anonymized bytes written to out_buf (*out_needed = written length)
 *   2  -> out_cap too small (*out_needed = required capacity; caller should retry)
 *  -1  -> invalid arguments / internal error
 */
int32_t halo_anonymize_log(const uint8_t* in_ptr,
                           size_t in_len,
                           uint8_t* out_buf,
                           size_t out_cap,
                           size_t* out_needed);

/**
 * Parallel symlink-safe recursive directory measurement (parity with InstanceStorageCleaner::measurePath).
 * Returns 0 on success, -1 on invalid arguments / internal error.
 */
int32_t halo_measure_path(const char* path, size_t max_depth, uint64_t* out_bytes, uint64_t* out_files);

/**
 * Returns required minimum Java major version (21, 17, 16, 8, or 0) for a Minecraft version string.
 */
int32_t halo_required_java_major(const char* mc_ver_ptr, size_t mc_ver_len);

/**
 * Normalizes a mod JAR filename to its version-stripped lowercase slug.
 * Returns 1 on success (written NUL-terminated string), 0 if empty, -1 if buffer too small / error.
 */
int32_t halo_normalize_mod_slug(const char* name_ptr, size_t name_len, char* out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif
