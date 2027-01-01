// SPDX-License-Identifier: GPL-3.0-only
/*
 *  IEEE 802.3 CRC-32 and safe ZIP EOCD / ZIP64 EOCD binary parsing.
 */

use std::fs::File;
use std::io::{self, Read};
use std::path::Path;

const IO_BUF_SIZE: usize = 64 * 1024;
const CRC32_POLY: u32 = 0xEDB8_8320;

const fn make_crc32_table() -> [u32; 256] {
    let mut table = [0u32; 256];
    let mut i = 0usize;
    while i < 256 {
        let mut crc = i as u32;
        let mut j = 0;
        while j < 8 {
            if (crc & 1) != 0 {
                crc = (crc >> 1) ^ CRC32_POLY;
            } else {
                crc >>= 1;
            }
            j += 1;
        }
        table[i] = crc;
        i += 1;
    }
    table
}

const CRC32_TABLE: [u32; 256] = make_crc32_table();

pub fn crc32_update(mut crc: u32, data: &[u8]) -> u32 {
    for &b in data {
        let idx = ((crc ^ (b as u32)) & 0xFF) as usize;
        crc = (crc >> 8) ^ CRC32_TABLE[idx];
    }
    crc
}

pub fn crc32_bytes(data: &[u8]) -> u32 {
    if data.is_empty() {
        return 0;
    }
    !crc32_update(0xFFFF_FFFF, data)
}

pub fn crc32_file(path: &Path) -> io::Result<(u32, u64)> {
    let mut file = File::open(path)?;
    let mut crc = 0xFFFF_FFFFu32;
    let mut total = 0u64;
    let mut buf = vec![0u8; IO_BUF_SIZE];
    loop {
        let n = file.read(&mut buf)?;
        if n == 0 {
            break;
        }
        crc = crc32_update(crc, &buf[..n]);
        total = total.wrapping_add(n as u64);
    }
    Ok((!crc, total))
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct HaloZipEocdInfo {
    pub valid: u8,
    pub cd_offset: u64,
    pub cd_size: u64,
    pub entry_count: u64,
}

fn read_u16_le(bytes: &[u8], offset: usize) -> Option<u16> {
    let slice = bytes.get(offset..offset + 2)?;
    Some(u16::from_le_bytes([slice[0], slice[1]]))
}

fn read_u32_le(bytes: &[u8], offset: usize) -> Option<u32> {
    let slice = bytes.get(offset..offset + 4)?;
    Some(u32::from_le_bytes([slice[0], slice[1], slice[2], slice[3]]))
}

fn read_u64_le(bytes: &[u8], offset: usize) -> Option<u64> {
    let slice = bytes.get(offset..offset + 8)?;
    Some(u64::from_le_bytes([
        slice[0], slice[1], slice[2], slice[3], slice[4], slice[5], slice[6], slice[7],
    ]))
}

pub fn parse_eocd(tail: &[u8], tail_start_offset: u64, total_zip_size: u64) -> HaloZipEocdInfo {
    let mut info = HaloZipEocdInfo::default();
    if tail.len() < 22 {
        return info;
    }

    let mut eocd_pos: Option<usize> = None;
    let mut pos = tail.len() - 22;
    loop {
        if tail.get(pos..pos + 4) == Some(b"PK\x05\x06") {
            if let Some(comment_len) = read_u16_le(tail, pos + 20) {
                if pos.saturating_add(22).saturating_add(comment_len as usize) <= tail.len() {
                    eocd_pos = Some(pos);
                    break;
                }
            }
        }
        if pos == 0 {
            break;
        }
        pos -= 1;
    }

    let eocd_pos = match eocd_pos {
        Some(p) => p,
        None => return info,
    };

    let (Some(entry_count16), Some(cd_size32), Some(cd_offset32)) = (
        read_u16_le(tail, eocd_pos + 10),
        read_u32_le(tail, eocd_pos + 12),
        read_u32_le(tail, eocd_pos + 16),
    ) else {
        return info;
    };

    info.entry_count = entry_count16 as u64;
    info.cd_size = cd_size32 as u64;
    info.cd_offset = cd_offset32 as u64;

    let needs_zip64 = entry_count16 == 0xFFFF || cd_size32 == 0xFFFF_FFFF || cd_offset32 == 0xFFFF_FFFF;
    if needs_zip64 && eocd_pos >= 20 {
        let loc_pos = eocd_pos - 20;
        if tail.get(loc_pos..loc_pos + 4) == Some(b"PK\x06\x07") {
            if let Some(zip64_abs_offset) = read_u64_le(tail, loc_pos + 8) {
                if zip64_abs_offset >= tail_start_offset {
                    let rel = zip64_abs_offset - tail_start_offset;
                    if let Ok(rel_pos) = usize::try_from(rel) {
                        if rel_pos.checked_add(56).map(|end| end <= tail.len()).unwrap_or(false)
                            && tail.get(rel_pos..rel_pos + 4) == Some(b"PK\x06\x06")
                        {
                            if let (Some(ec), Some(cs), Some(co)) = (
                                read_u64_le(tail, rel_pos + 32),
                                read_u64_le(tail, rel_pos + 40),
                                read_u64_le(tail, rel_pos + 48),
                            ) {
                                info.entry_count = ec;
                                info.cd_size = cs;
                                info.cd_offset = co;
                            }
                        }
                    }
                }
            }
        }
    }

    if info.cd_size > 0 && info.cd_offset <= total_zip_size && info.cd_size <= total_zip_size - info.cd_offset {
        info.valid = 1;
    }
    info
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc32_standard_vectors() {
        assert_eq!(crc32_bytes(b""), 0);
        assert_eq!(crc32_bytes(b"123456789"), 0xCBF4_3926);
        assert_eq!(crc32_bytes(b"abc"), 0x3524_41C2);
    }

    #[test]
    fn parse_eocd_standard_and_truncated() {
        assert_eq!(parse_eocd(b"short", 0, 5).valid, 0);

        let mut tail = vec![0u8; 22];
        tail[0..4].copy_from_slice(b"PK\x05\x06");
        tail[10..12].copy_from_slice(&42u16.to_le_bytes());
        tail[12..16].copy_from_slice(&128u32.to_le_bytes());
        tail[16..20].copy_from_slice(&1000u32.to_le_bytes());
        let info = parse_eocd(&tail, 1000, 1150);
        assert_eq!(info.valid, 1);
        assert_eq!(info.entry_count, 42);
        assert_eq!(info.cd_size, 128);
        assert_eq!(info.cd_offset, 1000);
    }

    #[test]
    fn parse_eocd_zip64() {
        let mut tail = vec![0u8; 56 + 20 + 22];
        // Zip64 EOCD record at 0
        tail[0..4].copy_from_slice(b"PK\x06\x06");
        tail[32..40].copy_from_slice(&70000u64.to_le_bytes());
        tail[40..48].copy_from_slice(&2048u64.to_le_bytes());
        tail[48..56].copy_from_slice(&500_000_000_000u64.to_le_bytes());
        // Zip64 Locator at 56
        tail[56..60].copy_from_slice(b"PK\x06\x07");
        tail[64..72].copy_from_slice(&500_000_002_048u64.to_le_bytes());
        // EOCD at 76
        tail[76..80].copy_from_slice(b"PK\x05\x06");
        tail[86..88].copy_from_slice(&0xFFFFu16.to_le_bytes());
        tail[88..92].copy_from_slice(&0xFFFF_FFFFu32.to_le_bytes());
        tail[92..96].copy_from_slice(&0xFFFF_FFFFu32.to_le_bytes());

        let info = parse_eocd(&tail, 500_000_002_048, 500_000_002_146);
        assert_eq!(info.valid, 1);
        assert_eq!(info.entry_count, 70000);
        assert_eq!(info.cd_size, 2048);
        assert_eq!(info.cd_offset, 500_000_000_000);
    }
}
