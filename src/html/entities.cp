// src/html/entities.cp
// CapSurf W3C HTML5 Named and Numeric Character Entity Reference Decoder
// Zero-allocation decoding of HTML entities with attribute context protection.

import { NamedEntityEntry, NAMED_ENTITIES } from "./entities_table.cp";

pub struct DecodedCharRef {
    codepoints: [2]u32 = [0, 0];
    len: u8 = 0;
    bytes_consumed: usize = 0;

    fn isSingle(): bool {
        return _.len == 1;
    }

    /// Encodes the decoded codepoints into a UTF-8 byte slice in `buf`.
    /// `buf` must have at least 8 bytes of space. Returns number of bytes written.
    fn toUtf8(buf: []u8): usize {
        let written: usize = 0;
        let i: u8 = 0;
        while (i < _.len) : (i += 1) {
            const cp = _.codepoints[@as(usize, i)];
            written += encodeCodepointUtf8(cp, buf[written..]);
        }
        return written;
    }
}

/// Encodes a single Unicode codepoint into UTF-8 in `out_buf` (at least 4 bytes).
pub fn encodeCodepointUtf8(cp: u32, out_buf: []u8): usize {
    if (cp <= 0x7F) {
        out_buf[0] = @intCast(cp);
        return 1;
    } else if (cp <= 0x7FF) {
        out_buf[0] = @intCast(0xC0 | ((cp >> 6) & 0x1F));
        out_buf[1] = @intCast(0x80 | (cp & 0x3F));
        return 2;
    } else if (cp <= 0xFFFF) {
        out_buf[0] = @intCast(0xE0 | ((cp >> 12) & 0x0F));
        out_buf[1] = @intCast(0x80 | ((cp >> 6) & 0x3F));
        out_buf[2] = @intCast(0x80 | (cp & 0x3F));
        return 3;
    } else if (cp <= 0x10FFFF) {
        out_buf[0] = @intCast(0xF0 | ((cp >> 18) & 0x07));
        out_buf[1] = @intCast(0x80 | ((cp >> 12) & 0x3F));
        out_buf[2] = @intCast(0x80 | ((cp >> 6) & 0x3F));
        out_buf[3] = @intCast(0x80 | (cp & 0x3F));
        return 4;
    }
    // Replacement character U+FFFD (0xEF, 0xBF, 0xBD)
    out_buf[0] = 0xEF;
    out_buf[1] = 0xBF;
    out_buf[2] = 0xBD;
    return 3;
}

/// Maps Windows-1252 0x80..0x9F codepoints to correct Unicode per HTML5 spec 13.2.5.72.
fn mapWindows1252(cp: u32): u32 {
    return switch (cp) {
        0x80 => 0x20AC, // Euro
        0x82 => 0x201A, // Single Low-9 Quotation Mark
        0x83 => 0x0192, // Latin Small Letter F with Hook
        0x84 => 0x201E, // Double Low-9 Quotation Mark
        0x85 => 0x2026, // Horizontal Ellipsis
        0x86 => 0x2020, // Dagger
        0x87 => 0x2021, // Double Dagger
        0x88 => 0x02C6, // Modifier Letter Circumflex Accent
        0x89 => 0x2030, // Per Mille Sign
        0x8A => 0x0160, // Latin Capital Letter S with Caron
        0x8B => 0x2039, // Single Left-Pointing Angle Quotation Mark
        0x8C => 0x0152, // Latin Capital Ligature OE
        0x8E => 0x017D, // Latin Capital Letter Z with Caron
        0x91 => 0x2018, // Left Single Quotation Mark
        0x92 => 0x2019, // Right Single Quotation Mark
        0x93 => 0x201C, // Left Double Quotation Mark
        0x94 => 0x201D, // Right Double Quotation Mark
        0x95 => 0x2022, // Bullet
        0x96 => 0x2013, // En Dash
        0x97 => 0x2014, // Em Dash
        0x98 => 0x02DC, // Small Tilde
        0x99 => 0x2122, // Trade Mark Sign
        0x9A => 0x0161, // Latin Small Letter S with Caron
        0x9B => 0x203A, // Single Right-Pointing Angle Quotation Mark
        0x9C => 0x0153, // Latin Small Ligature OE
        0x9E => 0x017E, // Latin Small Letter Z with Caron
        0x9F => 0x0178, // Latin Capital Letter Y with Diaeresis
        * => cp,
    };
}

/// Decodes an entity starting with '&' at `slice[0]`.
/// Returns `DecodedCharRef` with Unicode codepoint and total byte length consumed (including '&' and ';').
pub fn decodeEntity(slice: []const u8, in_attribute: bool): DecodedCharRef? {
    if (slice.len < 3 || slice[0] != '&') return null;

    // 1. Numeric character references: &#1234; or &#xABCD;
    if (slice[1] == '#') {
        let is_hex = false;
        let start_idx: usize = 2;
        if (slice.len >= 4 && (slice[2] == 'x' || slice[2] == 'X')) {
            is_hex = true;
            start_idx = 3;
        }

        let num: u32 = 0;
        let overflow: bool = false;
        let idx = start_idx;
        while (idx < slice.len) : (idx += 1) {
            const ch = slice[idx];
            if (ch == ';') {
                break;
            }
            if (is_hex) {
                let digit: u32 = 0;
                if (ch >= '0' && ch <= '9') {
                    digit = @as(u32, ch - '0');
                } else if (ch >= 'a' && ch <= 'f') {
                    digit = @as(u32, ch - 'a' + 10);
                } else if (ch >= 'A' && ch <= 'F') {
                    digit = @as(u32, ch - 'A' + 10);
                } else {
                    break;
                }
                if (!overflow) {
                    if (num > (0x10FFFF - digit) >> 4) {
                        overflow = true;
                    } else {
                        num = (num << 4) | digit;
                    }
                }
            } else {
                if (ch >= '0' && ch <= '9') {
                    const digit = @as(u32, ch - '0');
                    if (!overflow) {
                        if (num > (0x10FFFF - digit) / 10) {
                            overflow = true;
                        } else {
                            num = (num * 10) + digit;
                        }
                    }
                } else {
                    break;
                }
            }
        }

        if (idx == start_idx) return null; // No digits found

        let consumed = idx;
        if (idx < slice.len && slice[idx] == ';') {
            consumed += 1;
        }

        // Apply HTML5 numeric character reference rules
        if (overflow || num == 0 || (num >= 0xD800 && num <= 0xDFFF) || num > 0x10FFFF) {
            num = 0xFFFD;
        } else if (num >= 0x80 && num <= 0x9F) {
            num = mapWindows1252(num);
        }

        return DecodedCharRef {
            codepoints: [num, 0],
            len: 1,
            bytes_consumed: consumed,
        };
    }

    // 2. Full W3C HTML5 named character references (2,231 entries, binary search longest-prefix match)
    // Per HTML5 Spec 13.2.5.72 (Named character reference state):
    // - Longest matching prefix wins (up to 33 bytes, e.g. &CounterClockwiseContourIntegral;).
    // - If matched name does NOT end with ';', and in_attribute is true, and the next byte
    //   is '=' or ASCII alphanumeric, do NOT consume/decode the reference.
    const max_scan: usize = if (slice.len > 33) 33 else slice.len;
    let max_end: usize = 1;
    while (max_end < max_scan) : (max_end += 1) {
        const ch = slice[max_end];
        if (ch == ';') {
            max_end += 1;
            break;
        }
        if (!std.ascii.isAlphanumeric(ch)) {
            break;
        }
    }

    let len = max_end;
    while (len >= 3) : (len -= 1) {
        const cand = slice[0..len];
        if (ent := lookupNamedEntity(cand)) {
            if (cand[len - 1] != ';' && in_attribute && len < slice.len) {
                const next_ch = slice[len];
                if (next_ch == '=' || std.ascii.isAlphanumeric(next_ch)) {
                    return null;
                }
            }
            if (ent.cp2 != 0) {
                return DecodedCharRef {
                    codepoints: [ent.cp1, ent.cp2],
                    len: 2,
                    bytes_consumed: len,
                };
            }
            return DecodedCharRef {
                codepoints: [ent.cp1, 0],
                len: 1,
                bytes_consumed: len,
            };
        }
    }

    return null;
}

/// Binary search in sorted NAMED_ENTITIES table.
fn lookupNamedEntity(name: []const u8): NamedEntityEntry? {
    let lo: usize = 0;
    let hi: usize = NAMED_ENTITIES.len;
    while (lo < hi) {
        const mid = lo + (hi - lo) / 2;
        const entry = NAMED_ENTITIES[mid];
        const ord = std.mem.order(u8, name, entry.name);
        if (ord == .eq) {
            return entry;
        } else if (ord == .lt) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return null;
}
