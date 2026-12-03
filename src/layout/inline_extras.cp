// Source: 1:1 port from _ref/moli/moli-layout/src/{text/font_source.rs, inline/numeric_reuse.rs, inline/numeric_reuse/measurement.rs, inline/line_clamp.rs, replaced.rs, form.rs, list.rs} | Synced: 2026-12-04
//
// Group 4 inline/text/replaced/form/list layout extras for CapSurf:
// 1. FontSource registry, SFNT/TTC validation, alias resolution, CSS Fonts 4 face matching
// 2. NumericReuse fast-path text measurement & bounded per-owner IFC measurement LRU cache
// 3. LineClamp ellipsis reservation and marker placement geometry
// 4. Replaced element intrinsic sizing, object-fit/object-position painting rects, SVG viewBox
// 5. Form control intrinsic metrics, placeholder resolution, password masking & selection mapping
// 6. CSS Counter Styles Level 3 marker formatting and outside marker geometry

import { LayoutPoint, LayoutSize, LayoutRect, EdgeSizes } from "./layout_model.cp";

// ============================================================================
// Internal Shared Constants & Pure Numeric / Byte Helpers
// ============================================================================

const IE_FNV1A_OFFSET: u64 = 14695981039346656037;
const IE_FNV1A_PRIME: u64 = 1099511628211;
const IE_SFNT_CHECKSUM_ADJUST: u32 = 0xb1b0afba;
const IE_DEFAULT_MAX_FACES: usize = 4096;
const IE_DEFAULT_NUMERIC_CACHE_CAP: usize = 256;
const IE_MEASUREMENT_LRU_CAP: usize = 8;
const IE_MAX_ALIAS_DEPTH: usize = 8;
const IE_DEFAULT_REPLACED_WIDTH: f32 = 300.0;
const IE_DEFAULT_REPLACED_HEIGHT: f32 = 150.0;

/// Computes a 64-bit FNV-1a hash over raw bytes.
fn ie_fnv1a64(bytes: []const u8): u64 {
    let h: u64 = IE_FNV1A_OFFSET;
    for (b of bytes) {
        h ^= @as(u64, b);
        h *%= IE_FNV1A_PRIME;
    }
    return h;
}

/// Converts an ASCII uppercase byte to lowercase; leaves all other bytes unchanged.
fn ie_asciiLower(b: u8): u8 {
    if (b >= 'A' && b <= 'Z') {
        return b + 32;
    }
    return b;
}

/// Computes an ASCII case-insensitive 64-bit FNV-1a hash for CSS family matching.
fn ie_fnv1a64IgnoreCaseAscii(bytes: []const u8): u64 {
    let h: u64 = IE_FNV1A_OFFSET;
    for (b of bytes) {
        h ^= @as(u64, ie_asciiLower(b));
        h *%= IE_FNV1A_PRIME;
    }
    return h;
}

/// Performs ASCII case-insensitive equality comparison on two byte slices.
fn ie_eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) {
        return false;
    }
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (ie_asciiLower(a[i]) != ie_asciiLower(b[i])) {
            return false;
        }
    }
    return true;
}

/// Returns the larger of two finite `f32` values.
fn ie_maxF32(a: f32, b: f32): f32 {
    return if (a >= b) a else b;
}

/// Returns the smaller of two finite `f32` values.
fn ie_minF32(a: f32, b: f32): f32 {
    return if (a <= b) a else b;
}

/// Clamps `v` into the closed interval `[lo, hi]`.
fn ie_clampF32(v: f32, lo: f32, hi: f32): f32 {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

/// Returns the absolute value of `v`.
fn ie_absF32(v: f32): f32 {
    return if (v < 0.0) -v else v;
}

/// Returns true iff `v` is finite and strictly greater than zero.
fn ie_isFinitePos(v: f32): bool {
    return std.math.isFinite(v) && v > 0.0;
}

/// Returns true iff `v` is finite and non-negative.
fn ie_isFiniteNonNeg(v: f32): bool {
    return std.math.isFinite(v) && v >= 0.0;
}

/// Filters an optional `f32` dimension, keeping only finite non-negative values.
fn ie_validDim(v: f32?): f32? {
    if (val := v) {
        if (ie_isFiniteNonNeg(val)) {
            return val;
        }
    }
    return null;
}

/// Filters an optional `f32` aspect ratio, keeping only finite positive values.
fn ie_validRatio(v: f32?): f32? {
    if (val := v) {
        if (ie_isFinitePos(val)) {
            return val;
        }
    }
    return null;
}

/// Bitwise equality helper for optional `f32` values used in cache key comparison.
fn ie_optF32Eql(a: f32?, b: f32?): bool {
    if (va := a) {
        if (vb := b) {
            return @as(u32, @bitCast(va)) == @as(u32, @bitCast(vb));
        }
        return false;
    }
    return b == null;
}

/// Reads a big-endian `u16` from `bytes` starting at `offset`.
fn ie_readU16BE(bytes: []const u8, offset: usize): u16 {
    return (@as(u16, bytes[offset]) << 8) | @as(u16, bytes[offset + 1]);
}

/// Reads a big-endian `u32` from `bytes` starting at `offset`.
fn ie_readU32BE(bytes: []const u8, offset: usize): u32 {
    return (@as(u32, bytes[offset]) << 24)
        | (@as(u32, bytes[offset + 1]) << 16)
        | (@as(u32, bytes[offset + 2]) << 8)
        | @as(u32, bytes[offset + 3]);
}

/// Writes a big-endian `u16` into `out` starting at `offset`.
fn ie_writeU16BE(out: []u8, offset: usize, value: u16) {
    out[offset] = @as(u8, @truncate(value >> 8));
    out[offset + 1] = @as(u8, @truncate(value));
}

/// Writes a big-endian `u32` into `out` starting at `offset`.
fn ie_writeU32BE(out: []u8, offset: usize, value: u32) {
    out[offset] = @as(u8, @truncate(value >> 24));
    out[offset + 1] = @as(u8, @truncate(value >> 16));
    out[offset + 2] = @as(u8, @truncate(value >> 8));
    out[offset + 3] = @as(u8, @truncate(value));
}

/// Appends a Unicode scalar value encoded as UTF-8 into an unmanaged byte buffer.
fn ie_appendUtf8(list: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, cp: u32)! {
    if (cp <= 0x7F) {
        list.append(alloc, @as(u8, @truncate(cp)))?;
    } else if (cp <= 0x7FF) {
        list.append(alloc, @as(u8, @truncate(0xC0 | (cp >> 6))))?;
        list.append(alloc, @as(u8, @truncate(0x80 | (cp & 0x3F))))?;
    } else if (cp <= 0xFFFF) {
        list.append(alloc, @as(u8, @truncate(0xE0 | (cp >> 12))))?;
        list.append(alloc, @as(u8, @truncate(0x80 | ((cp >> 6) & 0x3F))))?;
        list.append(alloc, @as(u8, @truncate(0x80 | (cp & 0x3F))))?;
    } else if (cp <= 0x10FFFF) {
        list.append(alloc, @as(u8, @truncate(0xF0 | (cp >> 18))))?;
        list.append(alloc, @as(u8, @truncate(0x80 | ((cp >> 12) & 0x3F))))?;
        list.append(alloc, @as(u8, @truncate(0x80 | ((cp >> 6) & 0x3F))))?;
        list.append(alloc, @as(u8, @truncate(0x80 | (cp & 0x3F))))?;
    } else {
        list.append(alloc, 0xEF)?;
        list.append(alloc, 0xBF)?;
        list.append(alloc, 0xBD)?;
    }
}

/// Computes the byte length of the UTF-8 sequence starting at `lead`.
fn ie_utf8SeqLen(lead: u8): usize {
    if (lead < 0x80) {
        return 1;
    }
    if ((lead & 0xE0) == 0xC0) {
        return 2;
    }
    if ((lead & 0xF0) == 0xE0) {
        return 3;
    }
    if ((lead & 0xF8) == 0xF0) {
        return 4;
    }
    return 1;
}

/// Counts Unicode codepoints in a UTF-8 byte slice.
fn ie_countCodepoints(text: []const u8): usize {
    let count: usize = 0;
    let i: usize = 0;
    while (i < text.len) {
        const step = ie_utf8SeqLen(text[i]);
        i += if (i + step <= text.len) step else 1;
        count += 1;
    }
    return count;
}

// ============================================================================
// Section 1: FontSource Subsystem (1:1 port of text/font_source.rs)
// ============================================================================

/// Read-only font source contract for querying registered font families.
pub trait FontSource {
    /// Returns the number of distinct registered font families.
    fn familyCount(): usize;
    /// Returns true if the given font family (or alias target) is registered.
    fn hasFamily(family: []const u8): bool;
}

/// Standard CSS Fonts 4 numeric weight classes (100..900).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum FontWeightClass: u16 {
    Thin = 100,
    ExtraLight = 200,
    Light = 300,
    Normal = 400,
    Medium = 500,
    SemiBold = 600,
    Bold = 700,
    ExtraBold = 800,
    Black = 900,

    /// Maps an arbitrary numeric weight (1..1000) to the nearest standard class.
    static fn nearest(weight: u16): FontWeightClass {
        if (weight < 150) {
            return .Thin;
        } else if (weight < 250) {
            return .ExtraLight;
        } else if (weight < 350) {
            return .Light;
        } else if (weight < 450) {
            return .Normal;
        } else if (weight < 550) {
            return .Medium;
        } else if (weight < 650) {
            return .SemiBold;
        } else if (weight < 750) {
            return .Bold;
        } else if (weight < 850) {
            return .ExtraBold;
        }
        return .Black;
    }

    /// Returns true if this weight class is considered bold (>= 600).
    fn isBold(): bool {
        return @intFromEnum(_) >= 600;
    }

    /// Returns the unsigned distance from this weight class to `target`.
    fn distanceTo(target: u16): u16 {
        const self_w: u16 = @intFromEnum(_);
        return if (self_w >= target) self_w - target else target - self_w;
    }
}

/// CSS `font-style` slope classification.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum FontStyleSlope: u8 {
    Normal = 0,
    Italic = 1,
    Oblique = 2,

    /// Returns true if this slope is slanted (`Italic` or `Oblique`).
    fn isSlanted(): bool {
        return _ == .Italic || _ == .Oblique;
    }
}

/// Status and error codes returned when registering a font face.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum FontRegistrationError: u8 {
    None = 0,
    EmptyData = 1,
    InvalidHeader = 2,
    DuplicateFace = 3,
    CapacityExceeded = 4,

    /// Returns true when registration succeeded without error.
    fn isOk(): bool {
        return _ == .None;
    }
}

/// Recognized SFNT / WebFont binary container formats.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum FontContainerFormat: u8 {
    Unknown = 0,
    TrueType = 1,
    OpenTypeCff = 2,
    TrueTypeCollection = 3,
    Woff1 = 4,
    Woff2 = 5,

    /// Returns true if the format is a raw SFNT outline or collection container.
    fn isRawSfnt(): bool {
        return _ == .TrueType || _ == .OpenTypeCff || _ == .TrueTypeCollection;
    }
}

/// Compact, hashable descriptor for a single font face and its unicode range.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct FontDescriptor {
    family_hash: u64 = 0;
    weight: u16 = 400;
    slope: FontStyleSlope = .Normal;
    stretch_pct: u16 = 100;
    unicode_start: u32 = 0;
    unicode_end: u32 = 0x10FFFF;

    /// Creates a descriptor covering the full Unicode scalar range.
    static fn fullRange(family_hash: u64, weight: u16, slope: FontStyleSlope): FontDescriptor {
        return FontDescriptor{
            family_hash: family_hash,
            weight: weight,
            slope: slope,
            stretch_pct: 100,
            unicode_start: 0,
            unicode_end: 0x10FFFF,
        };
    }

    /// Returns true if `cp` falls within this face's declared unicode-range.
    fn containsCodepoint(cp: u32): bool {
        return cp >= _.unicode_start && cp <= _.unicode_end;
    }

    /// Computes CSS Fonts 4 slope match penalty (0 = exact, 1 = slanted fallback, 2 = mismatch).
    fn slopePenalty(requested: FontStyleSlope): u32 {
        if (_.slope == requested) {
            return 0;
        }
        if (requested == .Italic && _.slope == .Oblique) {
            return 1;
        }
        if (requested == .Oblique && _.slope == .Italic) {
            return 1;
        }
        if (requested == .Normal && _.slope == .Oblique) {
            return 2;
        }
        return 3;
    }

    /// Computes CSS Fonts 4 weight distance penalty for `requested_weight`.
    fn weightPenalty(requested_weight: u16): u32 {
        const w = _.weight;
        const diff: u32 = if (w >= requested_weight)
            @as(u32, w - requested_weight)
        else
            @as(u32, requested_weight - w);
        // CSS Fonts 4 §5.2 directional preference:
        // - For 400..500: prefer 400..500 first, then lighter, then heavier.
        // - For < 400: prefer lighter weights before heavier ones.
        // - For > 500: prefer heavier weights before lighter ones.
        if (requested_weight >= 400 && requested_weight <= 500) {
            if (w >= requested_weight && w <= 500) {
                return diff;
            }
            if (w < requested_weight) {
                return 200 + diff;
            }
            return 400 + diff;
        }
        if (requested_weight < 400) {
            if (w <= requested_weight) {
                return diff;
            }
            return 500 + diff;
        }
        if (w >= requested_weight) {
            return diff;
        }
        return 500 + diff;
    }

    /// Combines slope, stretch, and weight penalties into a single sortable score.
    fn matchScore(requested_weight: u16, requested_slope: FontStyleSlope): u32 {
        const slope_pen = _.slopePenalty(requested_slope) * 10000;
        const stretch_diff: u32 = if (_.stretch_pct >= 100)
            @as(u32, _.stretch_pct - 100)
        else
            @as(u32, 100 - _.stretch_pct);
        const weight_pen = _.weightPenalty(requested_weight);
        return slope_pen + stretch_diff * 1000 + weight_pen;
    }
}

/// Parsed SFNT table directory record (16 bytes big-endian in font files).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct SfntTableRecord {
    tag: u32 = 0;
    checksum: u32 = 0;
    offset: u32 = 0;
    length: u32 = 0;

    /// Returns true if this record is a `DSIG` digital signature table.
    fn isDsig(): bool {
        return _.tag == 0x44534947;
    }

    /// Returns true if this record is the mandatory `head` font header table.
    fn isHead(): bool {
        return _.tag == 0x68656164;
    }
}

/// Summary of a validated SFNT or WebFont binary header.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct SfntHeaderInfo {
    format: FontContainerFormat = .Unknown;
    sfnt_version: u32 = 0;
    num_tables: u16 = 0;
    face_count: u32 = 0;
    is_valid: bool = false;
}

/// A registered font face entry stored inside `FontSourceRegistry`.
pub struct RegisteredFontFace {
    family: []const u8;
    descriptor: FontDescriptor;
    data_len: usize;
    face_index: u32;
    is_system_fallback: bool;
}

/// Family alias mapping (e.g., `"sans-serif"` -> `"DejaVu Sans"`).
pub struct FontAliasEntry {
    alias: []const u8;
    alias_hash: u64;
    target: []const u8;
}

/// Platform-local font name index entry (Full Name & PostScript Name lookup).
pub struct LocalFontNameEntry {
    full_name: []const u8;
    postscript_name: []const u8;
    face_index: u32;
    family_hash: u64;
}

/// Detects the font container format from the leading 4-byte magic tag.
pub fn detectFontContainerFormat(bytes: []const u8): FontContainerFormat {
    if (bytes.len < 4) {
        return .Unknown;
    }
    const magic = ie_readU32BE(bytes, 0);
    if (magic == 0x00010000 || magic == 0x74727565) {
        return .TrueType;
    }
    if (magic == 0x4F54544F) {
        return .OpenTypeCff;
    }
    if (magic == 0x74746366) {
        return .TrueTypeCollection;
    }
    if (magic == 0x774F4646) {
        return .Woff1;
    }
    if (magic == 0x774F4632) {
        return .Woff2;
    }
    return .Unknown;
}

/// Validates an SFNT / WOFF / TTC header without decoding glyph outlines.
/// Rejects bare 4-byte headers without table directories (matching `font_source.rs`).
pub fn validateSfntHeader(bytes: []const u8): SfntHeaderInfo {
    const fmt = detectFontContainerFormat(bytes);
    if (fmt == .Unknown) {
        return SfntHeaderInfo{};
    }
    const magic = ie_readU32BE(bytes, 0);
    if (fmt == .TrueType || fmt == .OpenTypeCff) {
        if (bytes.len < 12) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic };
        }
        const num_tables = ie_readU16BE(bytes, 4);
        if (num_tables == 0 || num_tables > 4095) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic, num_tables: num_tables };
        }
        const dir_end: usize = 12 + @as(usize, num_tables) * 16;
        if (bytes.len < dir_end) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic, num_tables: num_tables };
        }
        return SfntHeaderInfo{
            format: fmt,
            sfnt_version: magic,
            num_tables: num_tables,
            face_count: 1,
            is_valid: true,
        };
    }
    if (fmt == .TrueTypeCollection) {
        if (bytes.len < 16) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic };
        }
        const num_fonts = ie_readU32BE(bytes, 8);
        if (num_fonts == 0 || num_fonts > 1024) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic, face_count: num_fonts };
        }
        const table_end: usize = 12 + @as(usize, num_fonts) * 4;
        if (bytes.len < table_end) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic, face_count: num_fonts };
        }
        return SfntHeaderInfo{
            format: fmt,
            sfnt_version: magic,
            num_tables: 0,
            face_count: num_fonts,
            is_valid: true,
        };
    }
    if (fmt == .Woff1) {
        if (bytes.len < 44) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic };
        }
        const num_tables = ie_readU16BE(bytes, 12);
        if (num_tables == 0 || bytes.len < 44 + @as(usize, num_tables) * 20) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic, num_tables: num_tables };
        }
        return SfntHeaderInfo{
            format: fmt,
            sfnt_version: magic,
            num_tables: num_tables,
            face_count: 1,
            is_valid: true,
        };
    }
    if (fmt == .Woff2) {
        if (bytes.len < 48) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic };
        }
        const num_tables = ie_readU16BE(bytes, 12);
        if (num_tables == 0) {
            return SfntHeaderInfo{ format: fmt, sfnt_version: magic, num_tables: 0 };
        }
        return SfntHeaderInfo{
            format: fmt,
            sfnt_version: magic,
            num_tables: num_tables,
            face_count: 1,
            is_valid: true,
        };
    }
    return SfntHeaderInfo{};
}

/// Computes the standard big-endian 32-bit wrapping SFNT table/file checksum.
pub fn computeSfntChecksum(bytes: []const u8): u32 {
    let sum: u32 = 0;
    let i: usize = 0;
    while (i + 4 <= bytes.len) : (i += 4) {
        sum +%= ie_readU32BE(bytes, i);
    }
    if (i < bytes.len) {
        let tail: u32 = 0;
        let shift: u5 = 24;
        while (i < bytes.len) : (i += 1) {
            tail |= @as(u32, bytes[i]) << shift;
            if (shift >= 8) {
                shift -= 8;
            }
        }
        sum +%= tail;
    }
    return sum;
}

/// Computes SFNT offset-table binary search parameters `[searchRange, entrySelector, rangeShift]`.
pub fn computeSfntSearchParams(num_tables: u16): [3]u16 {
    if (num_tables == 0) {
        const zero_out: [3]u16 = [ @as(u16, 0), @as(u16, 0), @as(u16, 0) ];
        return zero_out;
    }
    let selector: u16 = 0;
    let max_pow2: u16 = 1;
    while (max_pow2 * 2 <= num_tables) {
        max_pow2 *= 2;
        selector += 1;
    }
    const search_range: u16 = max_pow2 * 16;
    const range_shift: u16 = num_tables * 16 - search_range;
    const out: [3]u16 = [ search_range, selector, range_shift ];
    return out;
}

/// Extracts a standalone SFNT face from a TrueType Collection (TTC) buffer,
/// stripping `DSIG` and recomputing the `head` checkSumAdjustment (`0xB1B0AFBA`).
pub fn extractStandaloneTtcFace(
    alloc: std.mem.Allocator,
    bytes: []const u8,
    face_index: u32,
): ([]u8)? {
    const info = validateSfntHeader(bytes);
    if (!info.is_valid || info.format != .TrueTypeCollection || face_index >= info.face_count) {
        return null;
    }
    const face_offset_pos: usize = 12 + @as(usize, face_index) * 4;
    const face_offset: usize = @as(usize, ie_readU32BE(bytes, face_offset_pos));
    if (face_offset + 12 > bytes.len) {
        return null;
    }
    const sfnt_version = ie_readU32BE(bytes, face_offset);
    const raw_count = ie_readU16BE(bytes, face_offset + 4);
    if (raw_count == 0 || raw_count > 4095) {
        return null;
    }
    if (face_offset + 12 + @as(usize, raw_count) * 16 > bytes.len) {
        return null;
    }

    let records = std.ArrayListUnmanaged(SfntTableRecord).empty;
    defer records.deinit(alloc);

    let r_idx: usize = 0;
    while (r_idx < @as(usize, raw_count)) : (r_idx += 1) {
        const pos = face_offset + 12 + r_idx * 16;
        const rec = SfntTableRecord{
            tag: ie_readU32BE(bytes, pos),
            checksum: ie_readU32BE(bytes, pos + 4),
            offset: ie_readU32BE(bytes, pos + 8),
            length: ie_readU32BE(bytes, pos + 12),
        };
        if (rec.isDsig()) {
            continue;
        }
        const t_off: usize = @as(usize, rec.offset);
        const t_len: usize = @as(usize, rec.length);
        if (t_off + t_len > bytes.len) {
            return null;
        }
        records.append(alloc, rec) catch return null;
    }
    if (records.items.len == 0 || records.items.len > 4095) {
        return null;
    }

    // Insertion-sort records by ascending SFNT tag as required by the OpenType spec.
    let i: usize = 1;
    while (i < records.items.len) : (i += 1) {
        const key_rec = records.items[i];
        let j: usize = i;
        while (j > 0 && records.items[j - 1].tag > key_rec.tag) : (j -= 1) {
            records.items[j] = records.items[j - 1];
        }
        records.items[j] = key_rec;
    }

    const count: u16 = @as(u16, @truncate(records.items.len));
    const search = computeSfntSearchParams(count);

    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(alloc);

    const header_len: usize = @as(usize, 12) + records.items.len * 16;
    out.resize(alloc, header_len) catch return null;
    @memset(out.items, 0);

    ie_writeU32BE(out.items, 0, sfnt_version);
    ie_writeU16BE(out.items, 4, count);
    ie_writeU16BE(out.items, 6, search[0]);
    ie_writeU16BE(out.items, 8, search[1]);
    ie_writeU16BE(out.items, 10, search[2]);

    let head_offset: usize? = null;
    let idx: usize = 0;
    while (idx < records.items.len) : (idx += 1) {
        const rec = records.items[idx];
        const src_start: usize = @as(usize, rec.offset);
        const src_len: usize = @as(usize, rec.length);
        const dst_offset = out.items.len;
        out.appendSlice(alloc, bytes[src_start .. src_start + src_len]) catch return null;
        const pad = (4 - (out.items.len % 4)) % 4;
        let p: usize = 0;
        while (p < pad) : (p += 1) {
            out.append(alloc, 0) catch return null;
        }
        if (rec.isHead()) {
            if (src_len < 12) {
                out.deinit(alloc);
                return null;
            }
            ie_writeU32BE(out.items, dst_offset + 8, 0);
            head_offset = dst_offset;
        }
        const table_cs = computeSfntChecksum(out.items[dst_offset..]);
        const entry = 12 + idx * 16;
        ie_writeU32BE(out.items, entry, rec.tag);
        ie_writeU32BE(out.items, entry + 4, table_cs);
        ie_writeU32BE(out.items, entry + 8, @as(u32, @truncate(dst_offset)));
        ie_writeU32BE(out.items, entry + 12, rec.length);
    }

    if (head := head_offset) {
        const adjustment = IE_SFNT_CHECKSUM_ADJUST -% computeSfntChecksum(out.items);
        ie_writeU32BE(out.items, head + 8, adjustment);
    } else {
        out.deinit(alloc);
        return null;
    }

    const owned = out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
    return owned;
}

/// Document-scoped font source registry storing validated font faces,
/// CSS family aliases, and platform-local Full/PostScript name mappings.
pub struct FontSourceRegistry {
    alloc: std.mem.Allocator;
    faces: std.ArrayListUnmanaged(RegisteredFontFace) = std.ArrayListUnmanaged(RegisteredFontFace).empty;
    aliases: std.ArrayListUnmanaged(FontAliasEntry) = std.ArrayListUnmanaged(FontAliasEntry).empty;
    local_names: std.ArrayListUnmanaged(LocalFontNameEntry) = std.ArrayListUnmanaged(LocalFontNameEntry).empty;
    max_faces: usize = IE_DEFAULT_MAX_FACES;

    /// Initializes an empty `FontSourceRegistry` with default face capacity.
    static fn init(alloc: std.mem.Allocator): FontSourceRegistry {
        return FontSourceRegistry{
            alloc: alloc,
            faces: std.ArrayListUnmanaged(RegisteredFontFace).empty,
            aliases: std.ArrayListUnmanaged(FontAliasEntry).empty,
            local_names: std.ArrayListUnmanaged(LocalFontNameEntry).empty,
            max_faces: IE_DEFAULT_MAX_FACES,
        };
    }

    /// Initializes an empty `FontSourceRegistry` with an explicit maximum face cap.
    static fn initWithCapacity(alloc: std.mem.Allocator, max_faces: usize): FontSourceRegistry {
        return FontSourceRegistry{
            alloc: alloc,
            faces: std.ArrayListUnmanaged(RegisteredFontFace).empty,
            aliases: std.ArrayListUnmanaged(FontAliasEntry).empty,
            local_names: std.ArrayListUnmanaged(LocalFontNameEntry).empty,
            max_faces: max_faces,
        };
    }

    /// Releases all backing storage owned by the registry.
    fn deinit(*_) {
        _.faces.deinit(_.alloc);
        _.aliases.deinit(_.alloc);
        _.local_names.deinit(_.alloc);
    }

    /// Registers a font face with family name, weight, slope, and payload length.
    fn registerFace(
        *_,
        family: []const u8,
        weight: u16,
        slope: FontStyleSlope,
        data_len: usize,
    ): FontRegistrationError {
        if (data_len == 0) {
            return .EmptyData;
        }
        if (family.len == 0) {
            return .InvalidHeader;
        }
        const fam_hash = ie_fnv1a64IgnoreCaseAscii(family);
        const desc = FontDescriptor.fullRange(fam_hash, weight, slope);
        return _.registerFaceFull(family, desc, data_len, 0, false);
    }

    /// Registers a font face with full descriptor, collection index, and fallback flag.
    fn registerFaceFull(
        *_,
        family: []const u8,
        descriptor: FontDescriptor,
        data_len: usize,
        face_index: u32,
        is_system_fallback: bool,
    ): FontRegistrationError {
        if (data_len == 0) {
            return .EmptyData;
        }
        if (family.len == 0) {
            return .InvalidHeader;
        }
        if (_.faces.items.len >= _.max_faces) {
            return .CapacityExceeded;
        }
        for (existing of _.faces.items) {
            if (existing.descriptor.family_hash == descriptor.family_hash
                && existing.descriptor.weight == descriptor.weight
                && existing.descriptor.slope == descriptor.slope
                && existing.descriptor.stretch_pct == descriptor.stretch_pct
                && existing.descriptor.unicode_start == descriptor.unicode_start
                && existing.descriptor.unicode_end == descriptor.unicode_end
                && existing.face_index == face_index)
            {
                return .DuplicateFace;
            }
        }
        _.faces.append(_.alloc, RegisteredFontFace{
            family: family,
            descriptor: descriptor,
            data_len: data_len,
            face_index: face_index,
            is_system_fallback: is_system_fallback,
        }) catch return .CapacityExceeded;
        return .None;
    }

    /// Validates raw SFNT/WOFF bytes and registers the face on success.
    fn registerFaceFromBytes(
        *_,
        family: []const u8,
        weight: u16,
        slope: FontStyleSlope,
        bytes: []const u8,
    ): FontRegistrationError {
        if (bytes.len == 0) {
            return .EmptyData;
        }
        const info = validateSfntHeader(bytes);
        if (!info.is_valid) {
            return .InvalidHeader;
        }
        return _.registerFace(family, weight, slope, bytes.len);
    }

    /// Registers a platform-local Full Name / PostScript Name lookup entry.
    fn registerLocalName(
        *_,
        full_name: []const u8,
        postscript_name: []const u8,
        face_index: u32,
        family_hash: u64,
    )! {
        _.local_names.append(_.alloc, LocalFontNameEntry{
            full_name: full_name,
            postscript_name: postscript_name,
            face_index: face_index,
            family_hash: family_hash,
        })?;
    }

    /// Looks up a local font face index strictly by Full Name or PostScript Name
    /// (never matching CSS generic aliases, mirroring `LocalFontSources::find`).
    fn findLocalFaceIndex(name: []const u8): u32? {
        if (name.len == 0) {
            return null;
        }
        for (entry of _.local_names.items) {
            if (entry.full_name.len > 0 && ie_eqlIgnoreCaseAscii(entry.full_name, name)) {
                return entry.face_index;
            }
            if (entry.postscript_name.len > 0 && ie_eqlIgnoreCaseAscii(entry.postscript_name, name)) {
                return entry.face_index;
            }
        }
        return null;
    }

    /// Registers or updates a CSS font family alias (`alias` -> `target`).
    fn registerAlias(*_, alias: []const u8, target: []const u8)! {
        const alias_hash = ie_fnv1a64IgnoreCaseAscii(alias);
        for (*entry of _.aliases.items) {
            if (entry.alias_hash == alias_hash && ie_eqlIgnoreCaseAscii(entry.alias, alias)) {
                entry.target = target;
                return;
            }
        }
        _.aliases.append(_.alloc, FontAliasEntry{
            alias: alias,
            alias_hash: alias_hash,
            target: target,
        })?;
    }

    /// Resolves a CSS font family through registered aliases (with cycle guard).
    fn resolveAlias(family: []const u8): []const u8 {
        let current = family;
        let depth: usize = 0;
        while (depth < IE_MAX_ALIAS_DEPTH) : (depth += 1) {
            const h = ie_fnv1a64IgnoreCaseAscii(current);
            let found = false;
            for (entry of _.aliases.items) {
                if (entry.alias_hash == h && ie_eqlIgnoreCaseAscii(entry.alias, current)) {
                    current = entry.target;
                    found = true;
                    break;
                }
            }
            if (!found) {
                break;
            }
        }
        return current;
    }

    /// Selects the best matching registered font face for `(family, weight, slope)`
    /// using CSS Fonts 4 matching rules, falling back to system fallback faces if needed.
    fn matchBestFace(
        family: []const u8,
        weight: u16,
        slope: FontStyleSlope,
    ): RegisteredFontFace? {
        const resolved = _.resolveAlias(family);
        const target_hash = ie_fnv1a64IgnoreCaseAscii(resolved);

        let best: RegisteredFontFace? = null;
        let best_score: u32 = 0xFFFFFFFF;

        for (face of _.faces.items) {
            if (face.descriptor.family_hash == target_hash
                && ie_eqlIgnoreCaseAscii(face.family, resolved))
            {
                const score = face.descriptor.matchScore(weight, slope);
                if (score < best_score) {
                    best_score = score;
                    best = face;
                }
            }
        }
        if (best != null) {
            return best;
        }

        // Fall back to registered system fallback faces if no exact family match exists.
        for (face of _.faces.items) {
            if (face.is_system_fallback) {
                const score = face.descriptor.matchScore(weight, slope);
                if (score < best_score) {
                    best_score = score;
                    best = face;
                }
            }
        }
        return best;
    }

    /// Returns the number of distinct registered font families.
    fn familyCount(): usize {
        let count: usize = 0;
        let i: usize = 0;
        while (i < _.faces.items.len) : (i += 1) {
            const h = _.faces.items[i].descriptor.family_hash;
            let seen = false;
            let j: usize = 0;
            while (j < i) : (j += 1) {
                if (_.faces.items[j].descriptor.family_hash == h
                    && ie_eqlIgnoreCaseAscii(_.faces.items[j].family, _.faces.items[i].family))
                {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                count += 1;
            }
        }
        return count;
    }

    /// Returns true if `family` (or its resolved alias target) has at least one registered face.
    fn hasFamily(family: []const u8): bool {
        if (family.len == 0) {
            return false;
        }
        const resolved = _.resolveAlias(family);
        const target_hash = ie_fnv1a64IgnoreCaseAscii(resolved);
        for (face of _.faces.items) {
            if (face.descriptor.family_hash == target_hash
                && ie_eqlIgnoreCaseAscii(face.family, resolved))
            {
                return true;
            }
        }
        return false;
    }

    /// Returns the total number of registered faces across all families.
    fn faceCount(): usize {
        return _.faces.items.len;
    }
}

/// Lightweight trait-adapter view over `FontSourceRegistry`.
pub struct FontSourceAdapter {
    registry: *const FontSourceRegistry,
}

impl FontSource for FontSourceAdapter {
    fn familyCount(): usize {
        return _.registry.familyCount();
    }

    fn hasFamily(family: []const u8): bool {
        return _.registry.hasFamily(family);
    }
}

// ============================================================================
// Section 2: NumericReuse Fast Path & IFC Measurement LRU Cache
// (1:1 port of inline/numeric_reuse.rs + inline/numeric_reuse/measurement.rs)
// ============================================================================

/// Pre-shaped per-glyph advance metrics for fast-path numeric text runs.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct NumericGlyphMetrics {
    digit_advance: f32 = 8.0;
    minus_advance: f32 = 5.0;
    plus_advance: f32 = 8.0;
    dot_advance: f32 = 4.0;
    comma_advance: f32 = 4.0;
    colon_advance: f32 = 4.0;
    slash_advance: f32 = 5.0;
    percent_advance: f32 = 12.0;
    space_advance: f32 = 4.0;
    line_height: f32 = 19.2;
    ascent: f32 = 14.4;
    descent: f32 = 4.8;

    /// Builds heuristic tabular numeric metrics proportional to `font_size`.
    static fn fromFontSize(font_size: f32): NumericGlyphMetrics {
        const fs = if (ie_isFinitePos(font_size)) font_size else 16.0;
        const lh = fs * 1.2;
        return NumericGlyphMetrics{
            digit_advance: fs * 0.6,
            minus_advance: fs * 0.35,
            plus_advance: fs * 0.6,
            dot_advance: fs * 0.28,
            comma_advance: fs * 0.28,
            colon_advance: fs * 0.28,
            slash_advance: fs * 0.35,
            percent_advance: fs * 0.85,
            space_advance: fs * 0.28,
            line_height: lh,
            ascent: lh * 0.75,
            descent: lh * 0.25,
        };
    }

    /// Returns the advance width for an eligible ASCII numeric byte, or `null`.
    fn advanceForByte(b: u8): f32? {
        if (b >= '0' && b <= '9') {
            return _.digit_advance;
        }
        return switch (b) {
            '-' => _.minus_advance,
            '+' => _.plus_advance,
            '.' => _.dot_advance,
            ',' => _.comma_advance,
            ':' => _.colon_advance,
            '/' => _.slash_advance,
            '%' => _.percent_advance,
            ' ' => _.space_advance,
            else => null,
        };
    }
}

/// Hashable key for a cached fast-path numeric run measurement.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct NumericCacheKey {
    font_hash: u64 = 0;
    font_size_bits: u32 = 0;
    letter_spacing_bits: u32 = 0;
    text_hash: u64 = 0;
    text_len: u32 = 0;

    /// Constructs a canonical cache key from font identity, size, spacing, and text.
    static fn make(
        font_hash: u64,
        font_size_px: f32,
        letter_spacing: f32,
        text: []const u8,
    ): NumericCacheKey {
        const fs_norm: f32 = if (font_size_px == 0.0) 0.0 else font_size_px;
        const ls_norm: f32 = if (letter_spacing == 0.0) 0.0 else letter_spacing;
        return NumericCacheKey{
            font_hash: font_hash,
            font_size_bits: @as(u32, @bitCast(fs_norm)),
            letter_spacing_bits: @as(u32, @bitCast(ls_norm)),
            text_hash: ie_fnv1a64(text),
            text_len: @as(u32, @truncate(text.len)),
        };
    }

    /// Returns true if two cache keys are bit-for-bit identical.
    fn eql(other: NumericCacheKey): bool {
        return _.font_hash == other.font_hash
            && _.font_size_bits == other.font_size_bits
            && _.letter_spacing_bits == other.letter_spacing_bits
            && _.text_hash == other.text_hash
            && _.text_len == other.text_len;
    }
}

/// Single entry inside `NumericReuseCache`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct NumericCacheEntry {
    key: NumericCacheKey;
    width: f32;
    last_used_tick: u64;
}

/// Returns true iff `text` is non-empty and consists solely of fast-path numeric
/// characters: `0-9`, `-`, `+`, `.`, `,`, `:`, `/`, `%`, and ASCII space `' '`.
pub fn isNumericReusableText(text: []const u8): bool {
    if (text.len == 0) {
        return false;
    }
    for (b of text) {
        const ok = (b >= '0' && b <= '9')
            || b == '-'
            || b == '+'
            || b == '.'
            || b == ','
            || b == ':'
            || b == '/'
            || b == '%'
            || b == ' ';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/// Measures a fast-path numeric run by summing tabular glyph advances and
/// inter-character `letter_spacing`, clamping negative totals to zero.
pub fn measureNumericRunFast(
    text: []const u8,
    metrics: NumericGlyphMetrics,
    letter_spacing: f32,
): f32 {
    if (text.len == 0) {
        return 0.0;
    }
    const ls: f32 = if (std.math.isFinite(letter_spacing)) letter_spacing else 0.0;
    let total: f32 = 0.0;
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        if (adv := metrics.advanceForByte(text[i])) {
            total += adv;
        } else {
            total += metrics.digit_advance;
        }
        if (i + 1 < text.len) {
            total += ls;
        }
    }
    return ie_maxF32(total, 0.0);
}

/// Bounded LRU cache for fast-path numeric text run widths.
pub struct NumericReuseCache {
    alloc: std.mem.Allocator;
    entries: std.ArrayListUnmanaged(NumericCacheEntry) = std.ArrayListUnmanaged(NumericCacheEntry).empty;
    max_entries: usize = IE_DEFAULT_NUMERIC_CACHE_CAP;
    hits: u64 = 0;
    misses: u64 = 0;
    tick: u64 = 0;

    /// Initializes an empty `NumericReuseCache`.
    static fn init(alloc: std.mem.Allocator): NumericReuseCache {
        return NumericReuseCache{
            alloc: alloc,
            entries: std.ArrayListUnmanaged(NumericCacheEntry).empty,
            max_entries: IE_DEFAULT_NUMERIC_CACHE_CAP,
            hits: 0,
            misses: 0,
            tick: 0,
        };
    }

    /// Initializes an empty `NumericReuseCache` with a custom entry limit.
    static fn initWithCapacity(alloc: std.mem.Allocator, max_entries: usize): NumericReuseCache {
        const cap = if (max_entries == 0) 1 else max_entries;
        return NumericReuseCache{
            alloc: alloc,
            entries: std.ArrayListUnmanaged(NumericCacheEntry).empty,
            max_entries: cap,
            hits: 0,
            misses: 0,
            tick: 0,
        };
    }

    /// Releases all backing memory owned by the cache.
    fn deinit(*_) {
        _.entries.deinit(_.alloc);
    }

    /// Clears all cached entries without resetting lifetime hit/miss counters.
    fn clear(*_) {
        _.entries.clearRetainingCapacity();
    }

    /// Returns the number of cached numeric measurements.
    fn len(): usize {
        return _.entries.items.len;
    }

    /// Returns the total number of cache hits.
    fn hitCount(): u64 {
        return _.hits;
    }

    /// Returns the total number of cache misses.
    fn missCount(): u64 {
        return _.misses;
    }

    /// Looks up a cached numeric run width or measures and inserts it on miss.
    fn lookupOrMeasure(
        *_,
        font_hash: u64,
        font_size_px: f32,
        text: []const u8,
        metrics: NumericGlyphMetrics,
        letter_spacing: f32,
    ): f32 {
        _.tick += 1;
        const key = NumericCacheKey.make(font_hash, font_size_px, letter_spacing, text);
        let i: usize = 0;
        while (i < _.entries.items.len) : (i += 1) {
            if (_.entries.items[i].key.eql(key)) {
                _.entries.items[i].last_used_tick = _.tick;
                _.hits += 1;
                return _.entries.items[i].width;
            }
        }
        _.misses += 1;
        const measured = measureNumericRunFast(text, metrics, letter_spacing);
        if (_.entries.items.len < _.max_entries) {
            _.entries.append(_.alloc, NumericCacheEntry{
                key: key,
                width: measured,
                last_used_tick: _.tick,
            }) catch {};
        } else if (_.entries.items.len > 0) {
            // Evict least-recently-used entry.
            let lru_idx: usize = 0;
            let lru_tick: u64 = _.entries.items[0].last_used_tick;
            let j: usize = 1;
            while (j < _.entries.items.len) : (j += 1) {
                if (_.entries.items[j].last_used_tick < lru_tick) {
                    lru_tick = _.entries.items[j].last_used_tick;
                    lru_idx = j;
                }
            }
            _.entries.items[lru_idx] = NumericCacheEntry{
                key: key,
                width: measured,
                last_used_tick: _.tick,
            };
        }
        return measured;
    }
}

/// Taffy-compatible layout run mode for retained IFC reuse validation.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum NumericRunMode: u8 {
    PerformLayout = 0,
    ComputeSize = 1,
    PerformHiddenLayout = 2,
}

/// Available-space constraint kind for an axis.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum NumericAvailableKind: u8 {
    Definite = 0,
    MinContent = 1,
    MaxContent = 2,
}

/// Single-axis available space constraint (`Definite(px)` | `MinContent` | `MaxContent`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct NumericAvailableAxis {
    kind: NumericAvailableKind = .MaxContent;
    value: f32 = 0.0;

    /// Constructs a definite pixel available-space constraint.
    static fn definite(px: f32): NumericAvailableAxis {
        return NumericAvailableAxis{ kind: .Definite, value: px };
    }

    /// Constructs a `min-content` available-space constraint.
    static fn minContent(): NumericAvailableAxis {
        return NumericAvailableAxis{ kind: .MinContent, value: 0.0 };
    }

    /// Constructs a `max-content` available-space constraint.
    static fn maxContent(): NumericAvailableAxis {
        return NumericAvailableAxis{ kind: .MaxContent, value: 0.0 };
    }

    /// Returns true if this constraint is definite with a finite non-negative length.
    fn isFiniteNonNegDefinite(): bool {
        return _.kind == .Definite && ie_isFiniteNonNeg(_.value);
    }

    /// Bitwise equality comparison for cache key matching.
    fn eql(other: NumericAvailableAxis): bool {
        if (_.kind != other.kind) {
            return false;
        }
        if (_.kind != .Definite) {
            return true;
        }
        return @as(u32, @bitCast(_.value)) == @as(u32, @bitCast(other.value));
    }
}

/// Style-derived flags indicating whether raw parent widths/heights can be
/// normalized out of the IFC reuse comparison key (1:1 port of `ComparisonLengths`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ComparisonLengths {
    width_independent: bool = false;
    height_independent: bool = false;
}

/// External numeric layout inputs for an inline formatting context owner
/// (1:1 port of `InlineNumericInputs` + `InlineMeasurementInputs`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct InlineNumericInputs {
    run_mode: NumericRunMode = .PerformLayout;
    is_horizontal_tb: bool = true;
    parent_horizontal_tb: bool = true;
    known_width: f32? = null;
    known_height: f32? = null;
    parent_width: f32? = null;
    parent_height: f32? = null;
    available_width: NumericAvailableAxis = NumericAvailableAxis.maxContent();
    available_height: NumericAvailableAxis = NumericAvailableAxis.maxContent();
    measure_baselines: bool = false;
    parent_is_flex_or_grid: bool = false;
    style_hash: u64 = 0;

    /// Normalizes proven-unused raw width constraints for final-layout comparison.
    fn comparisonKey(lengths: ComparisonLengths): InlineNumericInputs {
        const eligible_mode = _.run_mode == .PerformLayout || _.run_mode == .ComputeSize;
        if (!eligible_mode || !_.is_horizontal_tb || !_.parent_horizontal_tb || !lengths.width_independent) {
            return _;
        }
        if (kw := _.known_width) {
            if (!ie_isFiniteNonNeg(kw)) {
                return _;
            }
        } else {
            return _;
        }
        if (pw := _.parent_width) {
            if (!ie_isFiniteNonNeg(pw)) {
                return _;
            }
        } else {
            return _;
        }
        if (!_.available_width.isFiniteNonNegDefinite()) {
            return _;
        }
        return InlineNumericInputs{
            run_mode: _.run_mode,
            is_horizontal_tb: _.is_horizontal_tb,
            parent_horizontal_tb: _.parent_horizontal_tb,
            known_width: _.known_width,
            known_height: _.known_height,
            parent_width: 0.0,
            parent_height: _.parent_height,
            available_width: NumericAvailableAxis.definite(0.0),
            available_height: _.available_height,
            measure_baselines: _.measure_baselines,
            parent_is_flex_or_grid: _.parent_is_flex_or_grid,
            style_hash: _.style_hash,
        };
    }

    /// Normalizes unused height constraints for `ComputeSize` pure-text probes.
    fn measurementComparisonKey(lengths: ComparisonLengths): InlineNumericInputs {
        const base = _.comparisonKey(lengths);
        if (!base.is_horizontal_tb) {
            return base;
        }
        const norm_parent_h: f32? = if (base.parent_horizontal_tb && lengths.height_independent)
            null
        else
            base.parent_height;
        return InlineNumericInputs{
            run_mode: base.run_mode,
            is_horizontal_tb: base.is_horizontal_tb,
            parent_horizontal_tb: base.parent_horizontal_tb,
            known_width: base.known_width,
            known_height: base.known_height,
            parent_width: base.parent_width,
            parent_height: norm_parent_h,
            available_width: base.available_width,
            available_height: NumericAvailableAxis.maxContent(),
            measure_baselines: base.measure_baselines,
            parent_is_flex_or_grid: base.parent_is_flex_or_grid,
            style_hash: base.style_hash,
        };
    }

    /// Returns true if two normalized input records match identically.
    fn eql(other: InlineNumericInputs): bool {
        return _.run_mode == other.run_mode
            && _.is_horizontal_tb == other.is_horizontal_tb
            && _.parent_horizontal_tb == other.parent_horizontal_tb
            && ie_optF32Eql(_.known_width, other.known_width)
            && ie_optF32Eql(_.known_height, other.known_height)
            && ie_optF32Eql(_.parent_width, other.parent_width)
            && ie_optF32Eql(_.parent_height, other.parent_height)
            && _.available_width.eql(other.available_width)
            && _.available_height.eql(other.available_height)
            && _.measure_baselines == other.measure_baselines
            && _.parent_is_flex_or_grid == other.parent_is_flex_or_grid
            && _.style_hash == other.style_hash;
    }
}

/// Cached IFC layout output dimensions and optional first baseline.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct InlineNumericOutput {
    width: f32 = 0.0;
    height: f32 = 0.0;
    first_baseline: f32? = null;
    content_width: f32 = 0.0;
    content_height: f32 = 0.0;
}

/// Internal measurement result entry with cross-pass restoration marker.
struct InlineMeasurementResultEntry {
    owner_id: u32;
    inputs: InlineNumericInputs;
    output: InlineNumericOutput;
    restored: bool;
}

/// Bounded per-owner LRU store for `ComputeSize` IFC measurements (cap = 8 per owner),
/// matching `inline/numeric_reuse/measurement.rs::InlineMeasurements`.
pub struct InlineMeasurementLru {
    alloc: std.mem.Allocator;
    entries: std.ArrayListUnmanaged(InlineMeasurementResultEntry) = std.ArrayListUnmanaged(InlineMeasurementResultEntry).empty;
    retained_hits: usize = 0;

    /// Initializes an empty `InlineMeasurementLru`.
    static fn init(alloc: std.mem.Allocator): InlineMeasurementLru {
        return InlineMeasurementLru{
            alloc: alloc,
            entries: std.ArrayListUnmanaged(InlineMeasurementResultEntry).empty,
            retained_hits: 0,
        };
    }

    /// Releases all backing memory.
    fn deinit(*_) {
        _.entries.deinit(_.alloc);
    }

    /// Returns true if any measurement entry exists for `owner_id`.
    fn contains(owner_id: u32): bool {
        for (entry of _.entries.items) {
            if (entry.owner_id == owner_id) {
                return true;
            }
        }
        return false;
    }

    /// Discards all cached measurements belonging to `owner_id`.
    fn discardOwner(*_, owner_id: u32) {
        let i: usize = 0;
        while (i < _.entries.items.len) {
            if (_.entries.items[i].owner_id == owner_id) {
                * = _.entries.orderedRemove(i);
            } else {
                i += 1;
            }
        }
    }

    /// Marks surviving entries as restored from a prior pass and resets hit count.
    fn resetHits(*_) {
        _.retained_hits = 0;
        for (*entry of _.entries.items) {
            entry.restored = true;
        }
    }

    /// Returns the number of cross-pass restored hits in the current pass.
    fn hits(): usize {
        return _.retained_hits;
    }

    /// Looks up a cached measurement for `(owner_id, inputs)`, promoting on hit.
    fn lookup(
        *_,
        owner_id: u32,
        inputs: InlineNumericInputs,
        lengths: ComparisonLengths,
    ): InlineNumericOutput? {
        const key = inputs.measurementComparisonKey(lengths);
        let i: usize = 0;
        while (i < _.entries.items.len) : (i += 1) {
            const entry = _.entries.items[i];
            if (entry.owner_id == owner_id && entry.inputs.eql(key)) {
                const removed = _.entries.orderedRemove(i);
                if (removed.restored) {
                    _.retained_hits += 1;
                }
                _.entries.append(_.alloc, removed) catch {};
                return removed.output;
            }
        }
        return null;
    }

    /// Stores a `ComputeSize` measurement for `owner_id`, enforcing the per-owner cap of 8.
    fn store(
        *_,
        owner_id: u32,
        inputs: InlineNumericInputs,
        lengths: ComparisonLengths,
        output: InlineNumericOutput,
    )! {
        const key = inputs.measurementComparisonKey(lengths);
        let owner_count: usize = 0;
        let first_owner_idx: usize? = null;
        let i: usize = 0;
        while (i < _.entries.items.len) {
            if (_.entries.items[i].owner_id == owner_id) {
                if (_.entries.items[i].inputs.eql(key)) {
                    * = _.entries.orderedRemove(i);
                    continue;
                }
                if (first_owner_idx == null) {
                    first_owner_idx = i;
                }
                owner_count += 1;
            }
            i += 1;
        }
        if (owner_count >= IE_MEASUREMENT_LRU_CAP) {
            if (evict := first_owner_idx) {
                * = _.entries.orderedRemove(evict);
            }
        }
        _.entries.append(_.alloc, InlineMeasurementResultEntry{
            owner_id: owner_id,
            inputs: key,
            output: output,
            restored: false,
        })?;
    }
}

// ============================================================================
// Section 3: LineClamp Subsystem (1:1 port of inline/line_clamp.rs)
// ============================================================================

/// Computed `-webkit-line-clamp` truncation plan for a multi-line block.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LineClampPlan {
    max_lines: u32 = 0;
    clamped: bool = false;
    visible_lines: u32 = 0;
    ellipsis_width: f32 = 0.0;
    available_last_line_width: f32 = 0.0;

    /// Returns the 0-based index of the clamped last visible line, if clamped.
    fn lastVisibleLineIndex(): u32? {
        if (!_.clamped || _.visible_lines == 0) {
            return null;
        }
        return _.visible_lines - 1;
    }
}

/// Positioned ellipsis marker output for the clamped last line.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LineClampMarkerPlacement {
    line_index: u32 = 0;
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    visible: bool = false;
}

/// Per-line inline geometry required to place the ellipsis marker accurately.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct LineClampLineMetrics {
    inline_min_coord: f32 = 0.0;
    inline_max_coord: f32 = 0.0;
    offset: f32 = 0.0;
    visible_advance: f32 = 0.0;
    hanging_advance: f32 = 0.0;
    baseline: f32 = 0.0;
}

/// Computes the `-webkit-line-clamp` truncation plan from total line count,
/// clamp limit, container width, and measured ellipsis width.
pub fn computeLineClampPlan(
    total_lines: u32,
    max_lines: u32,
    container_width: f32,
    ellipsis_width: f32,
): LineClampPlan {
    const safe_cw = if (ie_isFiniteNonNeg(container_width)) container_width else 0.0;
    const safe_ew = if (ie_isFiniteNonNeg(ellipsis_width)) ellipsis_width else 0.0;

    if (max_lines == 0 || total_lines <= max_lines) {
        return LineClampPlan{
            max_lines: max_lines,
            clamped: false,
            visible_lines: total_lines,
            ellipsis_width: 0.0,
            available_last_line_width: safe_cw,
        };
    }

    const eff_ellipsis = if (safe_ew <= safe_cw) safe_ew else safe_cw;
    const avail_last = ie_maxF32(safe_cw - eff_ellipsis, 0.0);
    return LineClampPlan{
        max_lines: max_lines,
        clamped: true,
        visible_lines: max_lines,
        ellipsis_width: eff_ellipsis,
        available_last_line_width: avail_last,
    };
}

/// Returns true iff an ellipsis reservation should be applied on the last clamped line
/// (mirroring `InlineLineClamp::marker_reservation`).
pub fn shouldReserveLineClampMarker(
    total_lines: u32,
    max_lines: u32,
    available_width: f32,
    ellipsis_width: f32,
): bool {
    if (max_lines == 0 || total_lines <= max_lines) {
        return false;
    }
    if (!ie_isFinitePos(ellipsis_width) || !ie_isFiniteNonNeg(available_width)) {
        return false;
    }
    return ellipsis_width <= available_width;
}

/// Computes the exact paint coordinates for the line-clamp ellipsis marker on the
/// clamped last line, suppressing it if an unbreakable item overflowed the reservation
/// (mirroring `InlineLineClamp::marker_layout`).
pub fn computeLineClampMarkerPlacement(
    plan: LineClampPlan,
    last_line: LineClampLineMetrics,
    marker_baseline: f32,
    is_rtl: bool,
): LineClampMarkerPlacement? {
    if (!plan.clamped || plan.visible_lines == 0 || plan.ellipsis_width <= 0.0) {
        return null;
    }
    const reserved_width = last_line.inline_max_coord - last_line.inline_min_coord;
    const eps: f32 = 1.1920929e-7;
    const tolerance = ie_maxF32(ie_absF32(reserved_width), 1.0) * eps * 8.0;
    const net_visible = last_line.visible_advance - last_line.hanging_advance;
    if (net_visible > reserved_width + tolerance) {
        return null;
    }
    let x = last_line.inline_min_coord + last_line.offset;
    if (is_rtl) {
        x += last_line.hanging_advance - plan.ellipsis_width;
    } else {
        x += net_visible;
    }
    const y = last_line.baseline - marker_baseline;
    return LineClampMarkerPlacement{
        line_index: plan.visible_lines - 1,
        x: x,
        y: y,
        width: plan.ellipsis_width,
        visible: true,
    };
}

// ============================================================================
// Section 4: Replaced Element Deep Geometry Subsystem
// (1:1 port of replaced.rs + CSS Images 3 object-fit / object-position)
// ============================================================================

/// Read-only intrinsic geometry contract for a replaced element source.
pub trait ReplacedContentProvider {
    /// Returns the intrinsic width in CSS pixels, if known.
    fn intrinsicWidth(): f32?;
    /// Returns the intrinsic height in CSS pixels, if known.
    fn intrinsicHeight(): f32?;
    /// Returns the intrinsic aspect ratio (`width / height`), if known and positive.
    fn intrinsicRatio(): f32?;
}

/// Classification of HTML/SVG replaced elements for intrinsic sizing defaults.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ReplacedElementKind: u8 {
    Image = 0,
    Svg = 1,
    Video = 2,
    Canvas = 3,
    Iframe = 4,
    Object = 5,
    Embed = 6,

    /// Returns the CSS 2.1 / HTML default object size for this replaced element kind.
    fn defaultObjectSize(): LayoutSize {
        if (_ == .Image) {
            // An HTML <img> without available natural dimensions represents no content (0x0).
            return LayoutSize.zero();
        }
        return LayoutSize.new(IE_DEFAULT_REPLACED_WIDTH, IE_DEFAULT_REPLACED_HEIGHT);
    }

    /// Returns true if HTML width/height attributes may provide an aspect-ratio hint
    /// before decoded media pixels are available.
    fn usesAttributeRatioHint(): bool {
        return _ == .Image || _ == .Video;
    }
}

/// CSS Images Level 3 `object-fit` mode for replaced content painting.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ObjectFitMode: u8 {
    Fill = 0,
    Contain = 1,
    Cover = 2,
    None = 3,
    ScaleDown = 4,
}

/// Indicates which physical margins the parent has already subtracted from available space
/// (1:1 port of `replaced.rs::AvailableSpaceMargins`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum AvailableSpaceMargins: u8 {
    Included = 0,
    HorizontalExcluded = 1,
    Excluded = 2,
}

/// Parsed SVG `viewBox="min_x min_y width height"` attribute.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct SvgViewBox {
    min_x: f32 = 0.0;
    min_y: f32 = 0.0;
    width: f32 = 0.0;
    height: f32 = 0.0;

    /// Returns true iff all fields are finite and both `width` and `height` are strictly positive.
    fn isValid(): bool {
        return std.math.isFinite(_.min_x)
            && std.math.isFinite(_.min_y)
            && ie_isFinitePos(_.width)
            && ie_isFinitePos(_.height);
    }

    /// Returns `width / height` when the viewBox is valid, otherwise `null`.
    fn aspectRatio(): f32? {
        return resolveSvgViewBoxRatio(_);
    }
}

/// Computed content box and object-fit paint rectangle for a replaced element.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ReplacedPaintRects {
    content_box: LayoutRect;
    paint_rect: LayoutRect;
    clipped: bool;
}

/// Resolves the intrinsic aspect ratio from an `SvgViewBox`, returning `null`
/// if either dimension is non-positive or non-finite.
pub fn resolveSvgViewBoxRatio(vb: SvgViewBox): f32? {
    if (!ie_isFinitePos(vb.width) || !ie_isFinitePos(vb.height)) {
        return null;
    }
    const ratio = vb.width / vb.height;
    if (!ie_isFinitePos(ratio)) {
        return null;
    }
    return ratio;
}

/// Resolves the CSS Images 3 default sizing algorithm for a concrete object size
/// given optional intrinsic width, height, aspect ratio, and default object size
/// (1:1 port of `replaced.rs::concrete_object_size`).
pub fn resolveConcreteObjectSize(
    width: f32?,
    height: f32?,
    ratio: f32?,
    default_size: LayoutSize,
): LayoutSize {
    const w_opt = ie_validDim(width);
    const h_opt = ie_validDim(height);
    const r_opt = ie_validRatio(ratio);

    if (w := w_opt) {
        if (h := h_opt) {
            return LayoutSize.new(w, h);
        }
        if (r := r_opt) {
            return LayoutSize.new(w, w / r);
        }
        return LayoutSize.new(w, default_size.height);
    }

    if (h := h_opt) {
        if (r := r_opt) {
            return LayoutSize.new(h * r, h);
        }
        return LayoutSize.new(default_size.width, h);
    }

    if (r := r_opt) {
        if (default_size.width > 0.0 && default_size.height > 0.0) {
            const width_at_default_h = default_size.height * r;
            if (width_at_default_h <= default_size.width) {
                return LayoutSize.new(width_at_default_h, default_size.height);
            }
            return LayoutSize.new(default_size.width, default_size.width / r);
        }
    }

    return default_size;
}

/// Resolves the CSS Images 3 `object-fit` and `object-position` paint rectangle
/// inside `content_box` for a replaced element with intrinsic `(intrinsic_w, intrinsic_h)`.
///
/// `pos_x_ratio` and `pos_y_ratio` represent normalized `object-position` percentages
/// (e.g., `0.5` for `50%`, `0.0` for `left`/`top`, `1.0` for `right`/`bottom`).
pub fn resolveObjectFitRect(
    content_box: LayoutRect,
    intrinsic_w: f32,
    intrinsic_h: f32,
    fit: ObjectFitMode,
    pos_x_ratio: f32,
    pos_y_ratio: f32,
): ReplacedPaintRects {
    const cw = ie_maxF32(if (std.math.isFinite(content_box.width)) content_box.width else 0.0, 0.0);
    const ch = ie_maxF32(if (std.math.isFinite(content_box.height)) content_box.height else 0.0, 0.0);
    const px = if (std.math.isFinite(pos_x_ratio)) pos_x_ratio else 0.5;
    const py = if (std.math.isFinite(pos_y_ratio)) pos_y_ratio else 0.5;

    if (cw <= 0.0 || ch <= 0.0) {
        return ReplacedPaintRects{
            content_box: content_box,
            paint_rect: LayoutRect.new(content_box.x, content_box.y, 0.0, 0.0),
            clipped: false,
        };
    }

    // Without valid positive intrinsic dimensions, paint fills the content box directly.
    if (!ie_isFinitePos(intrinsic_w) || !ie_isFinitePos(intrinsic_h)) {
        return ReplacedPaintRects{
            content_box: content_box,
            paint_rect: LayoutRect.new(content_box.x, content_box.y, cw, ch),
            clipped: false,
        };
    }

    let paint_w: f32 = cw;
    let paint_h: f32 = ch;

    if (fit == .Fill) {
        paint_w = cw;
        paint_h = ch;
    } else if (fit == .Contain) {
        const scale = ie_minF32(cw / intrinsic_w, ch / intrinsic_h);
        paint_w = intrinsic_w * scale;
        paint_h = intrinsic_h * scale;
    } else if (fit == .Cover) {
        const scale = ie_maxF32(cw / intrinsic_w, ch / intrinsic_h);
        paint_w = intrinsic_w * scale;
        paint_h = intrinsic_h * scale;
    } else if (fit == .None) {
        paint_w = intrinsic_w;
        paint_h = intrinsic_h;
    } else {
        // ScaleDown: pick the smaller concrete size between `None` and `Contain`.
        const contain_scale = ie_minF32(cw / intrinsic_w, ch / intrinsic_h);
        const eff_scale = ie_minF32(contain_scale, 1.0);
        paint_w = intrinsic_w * eff_scale;
        paint_h = intrinsic_h * eff_scale;
    }

    const paint_x = content_box.x + (cw - paint_w) * px;
    const paint_y = content_box.y + (ch - paint_h) * py;
    const eps: f32 = 0.001;
    const is_clipped = (paint_x < content_box.x - eps)
        || (paint_y < content_box.y - eps)
        || (paint_x + paint_w > content_box.x + cw + eps)
        || (paint_y + paint_h > content_box.y + ch + eps);

    return ReplacedPaintRects{
        content_box: content_box,
        paint_rect: LayoutRect.new(paint_x, paint_y, paint_w, paint_h),
        clipped: is_clipped,
    };
}

/// Complete intrinsic source metadata for a replaced element, implementing
/// `ReplacedContentProvider` and mirroring `replaced.rs::ReplacedContext`.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ReplacedIntrinsicSource {
    kind: ReplacedElementKind = .Image;
    natural_width: f32? = null;
    natural_height: f32? = null;
    attribute_width: f32? = null;
    attribute_height: f32? = null;
    explicit_ratio: f32? = null;
    view_box: SvgViewBox? = null;

    /// Returns the resolved intrinsic width, accounting for Canvas bitmap rules.
    fn intrinsicWidth(): f32? {
        if (_.kind == .Canvas) {
            if (aw := ie_validDim(_.attribute_width)) {
                return aw;
            }
            if (nw := ie_validDim(_.natural_width)) {
                return nw;
            }
            return IE_DEFAULT_REPLACED_WIDTH;
        }
        return ie_validDim(_.natural_width);
    }

    /// Returns the resolved intrinsic height, accounting for Canvas bitmap rules.
    fn intrinsicHeight(): f32? {
        if (_.kind == .Canvas) {
            if (ah := ie_validDim(_.attribute_height)) {
                return ah;
            }
            if (nh := ie_validDim(_.natural_height)) {
                return nh;
            }
            return IE_DEFAULT_REPLACED_HEIGHT;
        }
        return ie_validDim(_.natural_height);
    }

    /// Returns the resolved intrinsic aspect ratio from explicit ratio, SVG viewBox,
    /// natural dimensions, or HTML width/height attribute hints.
    fn intrinsicRatio(): f32? {
        if (r := ie_validRatio(_.explicit_ratio)) {
            return r;
        }
        if (vb := _.view_box) {
            if (vr := resolveSvgViewBoxRatio(vb)) {
                return vr;
            }
        }
        if (nw := _.intrinsicWidth()) {
            if (nh := _.intrinsicHeight()) {
                if (nh > 0.0) {
                    const r = nw / nh;
                    if (ie_isFinitePos(r)) {
                        return r;
                    }
                }
            }
        }
        if (_.kind.usesAttributeRatioHint()) {
            if (aw := ie_validDim(_.attribute_width)) {
                if (ah := ie_validDim(_.attribute_height)) {
                    if (ah > 0.0) {
                        const r = aw / ah;
                        if (ie_isFinitePos(r)) {
                            return r;
                        }
                    }
                }
            }
        }
        return null;
    }

    /// Returns true if this is an SVG with a viewBox/ratio but no natural dimensions.
    fn isSvgWithoutIntrinsicSize(): bool {
        return _.kind == .Svg
            && ie_validDim(_.natural_width) == null
            && ie_validDim(_.natural_height) == null;
    }

    /// Resolves the concrete inherent object size using CSS Images 3 defaults.
    fn resolveConcreteIntrinsicSize(): LayoutSize {
        return resolveConcreteObjectSize(
            _.intrinsicWidth(),
            _.intrinsicHeight(),
            _.intrinsicRatio(),
            _.kind.defaultObjectSize(),
        );
    }
}

/// Lightweight trait-adapter view over `ReplacedIntrinsicSource`.
pub struct ReplacedContentAdapter {
    source: *const ReplacedIntrinsicSource,
}

impl ReplacedContentProvider for ReplacedContentAdapter {
    fn intrinsicWidth(): f32? {
        return _.source.intrinsicWidth();
    }

    fn intrinsicHeight(): f32? {
        return _.source.intrinsicHeight();
    }

    fn intrinsicRatio(): f32? {
        return _.source.intrinsicRatio();
    }
}

/// Min/max constraint violation classification for CSS 2.1 §10.4 replaced sizing.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ReplacedConstraintViolation: u8 {
    None = 0,
    Min = 1,
    Max = 2,
}

/// Full CSS box sizing and min/max constraint specification for replaced sizing.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ReplacedConstraintSpec {
    known_width: f32? = null;
    known_height: f32? = null;
    min_width: f32? = null;
    max_width: f32? = null;
    min_height: f32? = null;
    max_height: f32? = null;
    padding_border_w: f32 = 0.0;
    padding_border_h: f32 = 0.0;
    border_box_sizing: bool = false;
}

/// Computes the CSS 2.1 §10.4 ratio-basis scale factor for content-box or border-box sizing
/// (1:1 port of `replaced.rs::ratio_basis_scale`).
pub fn computeRatioBasisScale(
    constrained: f32,
    original: f32,
    inset: f32,
    border_box_sizing: bool,
): f32 {
    if (border_box_sizing) {
        const denom = original + inset;
        if (denom <= 0.0) {
            return 1.0;
        }
        return (constrained + inset) / denom;
    }
    if (original <= 0.0) {
        return 1.0;
    }
    return constrained / original;
}

/// Classifies whether `value` violates `[min_val, max_val]`.
fn ie_classifyViolation(value: f32, min_val: f32?, max_val: f32?): ReplacedConstraintViolation {
    if (mn := min_val) {
        if (value < mn) {
            return .Min;
        }
    }
    if (mx := max_val) {
        if (value > mx) {
            return .Max;
        }
    }
    return .None;
}

/// Resolves the final border-box size of a replaced element under CSS 2.1 §10.4
/// min/max width & height constraint conflict resolution (1:1 port of `replaced.rs::measure_replaced`).
pub fn resolveReplacedSizeWithConstraints(
    source: ReplacedIntrinsicSource,
    spec: ReplacedConstraintSpec,
): LayoutSize {
    const pb_w = ie_maxF32(if (std.math.isFinite(spec.padding_border_w)) spec.padding_border_w else 0.0, 0.0);
    const pb_h = ie_maxF32(if (std.math.isFinite(spec.padding_border_h)) spec.padding_border_h else 0.0, 0.0);
    const inherent = source.resolveConcreteIntrinsicSize();
    const ratio_opt = source.intrinsicRatio();

    // Normalize min/max constraints into content-box space.
    const min_w: f32? = if (v := ie_validDim(spec.min_width))
        ie_maxF32(if (spec.border_box_sizing) v - pb_w else v, 0.0)
    else
        null;
    const max_w: f32? = if (v := ie_validDim(spec.max_width))
        ie_maxF32(if (spec.border_box_sizing) v - pb_w else v, 0.0)
    else
        null;
    const min_h: f32? = if (v := ie_validDim(spec.min_height))
        ie_maxF32(if (spec.border_box_sizing) v - pb_h else v, 0.0)
    else
        null;
    const max_h: f32? = if (v := ie_validDim(spec.max_height))
        ie_maxF32(if (spec.border_box_sizing) v - pb_h else v, 0.0)
    else
        null;

    // Resolve tentative content-box width and height.
    const kw: f32? = if (v := ie_validDim(spec.known_width))
        ie_maxF32(if (spec.border_box_sizing) v - pb_w else v, 0.0)
    else
        null;
    const kh: f32? = if (v := ie_validDim(spec.known_height))
        ie_maxF32(if (spec.border_box_sizing) v - pb_h else v, 0.0)
    else
        null;

    let cw: f32 = inherent.width;
    let ch: f32 = inherent.height;

    if (w := kw) {
        if (h := kh) {
            cw = w;
            ch = h;
        } else if (r := ratio_opt) {
            cw = w;
            ch = w / r;
        } else {
            cw = w;
            ch = inherent.height;
        }
    } else if (h := kh) {
        if (r := ratio_opt) {
            cw = h * r;
            ch = h;
        } else {
            cw = inherent.width;
            ch = h;
        }
    }

    // Apply CSS 2.1 §10.4 constraint transfer table when aspect ratio is active
    // and neither axis was explicitly locked to both definite dimensions.
    const transfer_ratio = (kw == null && kh == null) && ratio_opt != null;
    if (transfer_ratio) {
        const ratio = ratio_opt.?;
        const w_viol = ie_classifyViolation(cw, min_w, max_w);
        const h_viol = ie_classifyViolation(ch, min_h, max_h);

        if (w_viol == .Max && h_viol == .None) {
            const mw = max_w.?;
            cw = mw;
            ch = ie_maxF32(mw / ratio, min_h ?? 0.0);
        } else if (w_viol == .Min && h_viol == .None) {
            const mnw = min_w.?;
            cw = mnw;
            ch = if (mxh := max_h) ie_minF32(mnw / ratio, mxh) else mnw / ratio;
        } else if (w_viol == .None && h_viol == .Max) {
            const mxh = max_h.?;
            ch = mxh;
            cw = ie_maxF32(mxh * ratio, min_w ?? 0.0);
        } else if (w_viol == .None && h_viol == .Min) {
            const mnh = min_h.?;
            ch = mnh;
            cw = if (mxw := max_w) ie_minF32(mnh * ratio, mxw) else mnh * ratio;
        } else if (w_viol == .Max && h_viol == .Max) {
            const mxw = max_w.?;
            const mxh = max_h.?;
            const sw = computeRatioBasisScale(mxw, cw, pb_w, spec.border_box_sizing);
            const sh = computeRatioBasisScale(mxh, ch, pb_h, spec.border_box_sizing);
            if (sw <= sh) {
                cw = mxw;
                ch = ie_maxF32(mxw / ratio, min_h ?? 0.0);
            } else {
                ch = mxh;
                cw = ie_maxF32(mxh * ratio, min_w ?? 0.0);
            }
        } else if (w_viol == .Min && h_viol == .Min) {
            const mnw = min_w.?;
            const mnh = min_h.?;
            const sw = computeRatioBasisScale(mnw, cw, pb_w, spec.border_box_sizing);
            const sh = computeRatioBasisScale(mnh, ch, pb_h, spec.border_box_sizing);
            if (sw >= sh) {
                cw = mnw;
                ch = if (mxh := max_h) ie_minF32(mnw / ratio, mxh) else mnw / ratio;
            } else {
                ch = mnh;
                cw = if (mxw := max_w) ie_minF32(mnh * ratio, mxw) else mnh * ratio;
            }
        } else if (w_viol == .Min && h_viol == .Max) {
            cw = min_w.?;
            ch = max_h.?;
        } else if (w_viol == .Max && h_viol == .Min) {
            cw = max_w.?;
            ch = min_h.?;
        }
    }

    // Final independent clamping (min wins over max per CSS Sizing 3).
    if (mxw := max_w) {
        cw = ie_minF32(cw, mxw);
    }
    if (mnw := min_w) {
        cw = ie_maxF32(cw, mnw);
    }
    if (mxh := max_h) {
        ch = ie_minF32(ch, mxh);
    }
    if (mnh := min_h) {
        ch = ie_maxF32(ch, mnh);
    }

    return LayoutSize.new(ie_maxF32(cw, 0.0) + pb_w, ie_maxF32(ch, 0.0) + pb_h);
}

// ============================================================================
// Section 5: Form Control Deep Subsystem (1:1 port of form.rs)
// ============================================================================

/// Exhaustive HTML form input and control classification.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum FormInputKind: u8 {
    Text = 0,
    Password = 1,
    Search = 2,
    Email = 3,
    Url = 4,
    Tel = 5,
    Number = 6,
    Range = 7,
    Color = 8,
    Checkbox = 9,
    Radio = 10,
    Submit = 11,
    Reset = 12,
    Button = 13,
    File = 14,
    Date = 15,
    Time = 16,
    DatetimeLocal = 17,
    Month = 18,
    Week = 19,
    Hidden = 20,
    Image = 21,
    Textarea = 22,
    Select = 23,
    Meter = 24,
    Progress = 25,

    /// Returns true if this control displays an author placeholder when empty.
    fn supportsPlaceholder(): bool {
        return formControlSupportsPlaceholder(_);
    }

    /// Returns true if this control renders as an atomic inline-replaced widget.
    fn isReplacedInline(): bool {
        return _ != .Hidden;
    }
}

/// Computed intrinsic layout metrics for an HTML form control.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct FormControlMetrics {
    intrinsic_width: f32 = 0.0;
    intrinsic_height: f32 = 0.0;
    baseline_offset: f32 = 0.0;
    padding_inline: f32 = 0.0;
    padding_block: f32 = 0.0;
    border_width: f32 = 0.0;
    is_replaced_inline: bool = true;

    /// Returns total outer border-box width including inline padding and border.
    fn borderBoxWidth(): f32 {
        return _.intrinsic_width + _.padding_inline * 2.0 + _.border_width * 2.0;
    }

    /// Returns total outer border-box height including block padding and border.
    fn borderBoxHeight(): f32 {
        return _.intrinsic_height + _.padding_block * 2.0 + _.border_width * 2.0;
    }
}

/// UTF-16 code-unit selection range inside a form text control.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct FormTextSelection {
    start: usize = 0;
    end: usize = 0;

    /// Returns true when start and end collapse to a caret position.
    fn isCaret(): bool {
        return _.start == _.end;
    }

    /// Returns the number of selected code units.
    fn len(): usize {
        return if (_.end >= _.start) _.end - _.start else _.start - _.end;
    }
}

/// Row height used for multi-row `<select size="N">` listboxes (1:1 port of `form.rs::select_row_height`).
pub fn selectListboxRowHeight(font_size: f32, line_height: f32): f32 {
    const fs = if (ie_isFinitePos(font_size)) font_size else 16.0;
    const lh = if (ie_isFinitePos(line_height)) line_height else fs * 1.2;
    return ie_maxF32(lh, fs) + 5.0;
}

/// Computes intrinsic dimensions, baseline offset, default padding, and border width
/// for any HTML form control (1:1 port of `form.rs::form_control_context`).
pub fn computeFormControlMetrics(
    kind: FormInputKind,
    font_size: f32,
    line_height: f32,
    cols_or_size: u32,
    rows: u32,
): FormControlMetrics {
    const fs = if (ie_isFinitePos(font_size)) font_size else 16.0;
    const lh = if (ie_isFinitePos(line_height)) line_height else fs * 1.2;
    const char_w = ie_maxF32(fs * 0.6, 1.0);
    const single_h = ie_maxF32(lh, fs);
    const default_baseline = single_h * 0.8;

    if (kind == .Hidden) {
        return FormControlMetrics{
            intrinsic_width: 0.0,
            intrinsic_height: 0.0,
            baseline_offset: 0.0,
            padding_inline: 0.0,
            padding_block: 0.0,
            border_width: 0.0,
            is_replaced_inline: false,
        };
    }

    if (kind == .Checkbox || kind == .Radio) {
        return FormControlMetrics{
            intrinsic_width: 13.0,
            intrinsic_height: 13.0,
            baseline_offset: 13.0,
            padding_inline: 0.0,
            padding_block: 0.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Color) {
        return FormControlMetrics{
            intrinsic_width: 44.0,
            intrinsic_height: 23.0,
            baseline_offset: 18.0,
            padding_inline: 2.0,
            padding_block: 1.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Range) {
        return FormControlMetrics{
            intrinsic_width: 129.0,
            intrinsic_height: 20.0,
            baseline_offset: 16.0,
            padding_inline: 0.0,
            padding_block: 0.0,
            border_width: 0.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Image) {
        return FormControlMetrics{
            intrinsic_width: IE_DEFAULT_REPLACED_WIDTH,
            intrinsic_height: IE_DEFAULT_REPLACED_HEIGHT,
            baseline_offset: IE_DEFAULT_REPLACED_HEIGHT,
            padding_inline: 0.0,
            padding_block: 0.0,
            border_width: 0.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Meter || kind == .Progress) {
        return FormControlMetrics{
            intrinsic_width: 160.0,
            intrinsic_height: 16.0,
            baseline_offset: 16.0,
            padding_inline: 0.0,
            padding_block: 0.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Submit || kind == .Reset || kind == .Button) {
        const default_chars: u32 = if (kind == .Submit)
            6
        else if (kind == .Reset)
            5
        else
            0;
        const eff_chars = if (cols_or_size > default_chars) cols_or_size else default_chars;
        const w = ie_maxF32(@as(f32, @floatFromInt(eff_chars)) * char_w, 40.0);
        return FormControlMetrics{
            intrinsic_width: w,
            intrinsic_height: single_h,
            baseline_offset: default_baseline,
            padding_inline: 6.0,
            padding_block: 2.0,
            border_width: 2.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Date || kind == .Time || kind == .DatetimeLocal || kind == .Month || kind == .Week) {
        const eff_size: u32 = if (cols_or_size > 0) cols_or_size else 14;
        const w = @as(f32, @floatFromInt(eff_size)) * char_w;
        return FormControlMetrics{
            intrinsic_width: w,
            intrinsic_height: single_h,
            baseline_offset: default_baseline,
            padding_inline: 2.0,
            padding_block: 1.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .File) {
        const eff_size: u32 = if (cols_or_size > 0) cols_or_size else 20;
        const w = @as(f32, @floatFromInt(eff_size)) * char_w + 72.0;
        return FormControlMetrics{
            intrinsic_width: w,
            intrinsic_height: single_h,
            baseline_offset: default_baseline,
            padding_inline: 2.0,
            padding_block: 1.0,
            border_width: 0.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Number) {
        const eff_size: u32 = if (cols_or_size > 0) cols_or_size else 20;
        const w = @as(f32, @floatFromInt(eff_size)) * char_w + 16.0;
        return FormControlMetrics{
            intrinsic_width: w,
            intrinsic_height: single_h,
            baseline_offset: default_baseline,
            padding_inline: 2.0,
            padding_block: 1.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Textarea) {
        const eff_cols: u32 = if (cols_or_size > 0) cols_or_size else 20;
        const eff_rows: u32 = if (rows > 0) rows else 2;
        // Blink reserves a 15px editing/scrollbar gutter even when border/padding are 0.
        const w = @as(f32, @floatFromInt(eff_cols)) * char_w + 15.0;
        const h = @as(f32, @floatFromInt(eff_rows)) * single_h;
        return FormControlMetrics{
            intrinsic_width: w,
            intrinsic_height: h,
            baseline_offset: default_baseline,
            padding_inline: 2.0,
            padding_block: 2.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    if (kind == .Select) {
        const eff_rows: u32 = if (rows > 0) rows else 1;
        const is_listbox = eff_rows > 1;
        const eff_chars: u32 = if (cols_or_size > 0) cols_or_size else 8;
        const extra_w: f32 = if (is_listbox) 4.0 else 18.0;
        const row_h: f32 = if (is_listbox) selectListboxRowHeight(fs, lh) else single_h;
        const w = @as(f32, @floatFromInt(eff_chars)) * char_w + extra_w;
        const h = @as(f32, @floatFromInt(eff_rows)) * row_h;
        return FormControlMetrics{
            intrinsic_width: w,
            intrinsic_height: h,
            baseline_offset: default_baseline,
            padding_inline: 4.0,
            padding_block: 1.0,
            border_width: 1.0,
            is_replaced_inline: true,
        };
    }

    // Text, Password, Search, Email, Url, Tel
    const eff_size: u32 = if (cols_or_size > 0) cols_or_size else 20;
    const w = @as(f32, @floatFromInt(eff_size)) * char_w;
    return FormControlMetrics{
        intrinsic_width: w,
        intrinsic_height: single_h,
        baseline_offset: default_baseline,
        padding_inline: 2.0,
        padding_block: 1.0,
        border_width: 1.0,
        is_replaced_inline: true,
    };
}

/// Returns true if `kind` displays placeholder text when its value is empty
/// (matching `form.rs::form_control_text_with_selection`).
pub fn formControlSupportsPlaceholder(kind: FormInputKind): bool {
    return kind == .Textarea
        || kind == .Text
        || kind == .Search
        || kind == .Email
        || kind == .Tel
        || kind == .Password
        || kind == .Url
        || kind == .Number;
}

/// Returns the built-in UA default label for button-like and file inputs.
pub fn formControlDefaultLabel(kind: FormInputKind): []const u8 {
    return switch (kind) {
        .Reset => "Reset",
        .Submit => "Submit",
        .File => "Choose File",
        else => "",
    };
}

/// Masks a UTF-8 password value into Unicode bullets `•` (U+2022), one per codepoint.
pub fn maskPasswordText(alloc: std.mem.Allocator, value: []const u8): []u8! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(alloc);
    const count = ie_countCodepoints(value);
    out.ensureTotalCapacity(alloc, count * 3)?;
    let i: usize = 0;
    while (i < count) : (i += 1) {
        ie_appendUtf8(*out, alloc, 0x2022)?;
    }
    return out.toOwnedSlice(alloc)?;
}

/// Projects a UTF-16 text selection range through password bullet masking
/// (mirroring `form.rs::mask_password`).
pub fn projectPasswordSelection(value: []const u8, sel: FormTextSelection): FormTextSelection {
    let src_utf16: usize = 0;
    let masked_start: usize = 0;
    let masked_end: usize = 0;
    let i: usize = 0;
    while (i < value.len) {
        const step = ie_utf8SeqLen(value[i]);
        const adv = if (i + step <= value.len) step else 1;
        if (src_utf16 < sel.start) {
            masked_start += 1;
        }
        if (src_utf16 < sel.end) {
            masked_end += 1;
        }
        // 4-byte UTF-8 sequences correspond to UTF-16 surrogate pairs (2 code units).
        src_utf16 += if (adv == 4) 2 else 1;
        i += adv;
    }
    return FormTextSelection{
        start: masked_start,
        end: masked_end,
    };
}

/// Resolves the visible display text of a form control, handling password bullet masking,
/// UA default labels (`Submit`, `Reset`, `Choose File`), and placeholder fallback.
pub fn resolveFormControlVisibleText(
    alloc: std.mem.Allocator,
    kind: FormInputKind,
    value: []const u8,
    placeholder: []const u8,
): []u8! {
    if (kind == .Password && value.len > 0) {
        return maskPasswordText(alloc, value)?;
    }
    if (kind == .Checkbox
        || kind == .Radio
        || kind == .Color
        || kind == .Hidden
        || kind == .Image
        || kind == .Range
        || kind == .Meter
        || kind == .Progress)
    {
        return alloc.dupe(u8, "")?;
    }
    if (kind == .Submit || kind == .Reset || kind == .File) {
        const chosen = if (value.len > 0) value else formControlDefaultLabel(kind);
        return alloc.dupe(u8, chosen)?;
    }
    if (kind == .Button) {
        return alloc.dupe(u8, value)?;
    }
    if (value.len > 0) {
        return alloc.dupe(u8, value)?;
    }
    if (formControlSupportsPlaceholder(kind) || kind == .Select) {
        return alloc.dupe(u8, placeholder)?;
    }
    return alloc.dupe(u8, "")?;
}

// ============================================================================
// Section 6: List CSS Counter Styles Level 3 Subsystem (1:1 port of list.rs)
// ============================================================================

/// Extended CSS Counter Styles Level 3 predefined list-style-type enumeration.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub enum ListStyleTypeExt: u8 {
    None = 0,
    Disc = 1,
    Circle = 2,
    Square = 3,
    Decimal = 4,
    DecimalLeadingZero = 5,
    LowerRoman = 6,
    UpperRoman = 7,
    LowerAlpha = 8,
    UpperAlpha = 9,
    LowerGreek = 10,
    CjkDecimal = 11,
    DisclosureOpen = 12,
    DisclosureClosed = 13,

    /// Returns true if this style is a fixed non-numeric glyph symbol.
    fn isSymbolic(): bool {
        return _ == .Disc
            || _ == .Circle
            || _ == .Square
            || _ == .DisclosureOpen
            || _ == .DisclosureClosed;
    }

    /// Returns true if this style suppresses marker generation completely.
    fn isNone(): bool {
        return _ == .None;
    }
}

/// Positioned box geometry for an `outside` list item `::marker` box.
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct OutsideMarkerGeometry {
    marker_x: f32 = 0.0;
    marker_y: f32 = 0.0;
    marker_width: f32 = 0.0;
    marker_height: f32 = 0.0;
    baseline_y: f32 = 0.0;

    /// Converts this outside marker geometry into a `LayoutRect`.
    fn toRect(): LayoutRect {
        return LayoutRect.new(_.marker_x, _.marker_y, _.marker_width, _.marker_height);
    }
}

/// Stateful HTML `<ol>` / `<ul>` list counter supporting `start`, `reversed`, and
/// per-item explicit `<li value="N">` overrides (1:1 port of `list.rs::ListCounter`).
@[Copy, Clone, PartialEq, Eq, Debug, Hash]
pub struct ListCounterState {
    value: i32 = 1;
    step: i32 = 1;
    reversed: bool = false;

    /// Initializes a counter for a list with optional `start`, `reversed` flag, and item count.
    static fn init(start: i32?, reversed: bool, item_count: usize): ListCounterState {
        let initial: i32 = 1;
        if (s := start) {
            initial = s;
        } else if (reversed) {
            const max_i32_u: usize = @as(usize, @intCast(std.math.maxInt(i32)));
            initial = if (item_count > max_i32_u)
                std.math.maxInt(i32)
            else
                @as(i32, @intCast(item_count));
        }
        return ListCounterState{
            value: initial,
            step: if (reversed) -1 else 1,
            reversed: reversed,
        };
    }

    /// Consumes the next list item ordinal, honoring an optional explicit `value` attribute.
    fn nextValue(*_, explicit_value: i32?): i32 {
        const current = explicit_value ?? _.value;
        _.value = current +| _.step;
        return current;
    }
}

/// Appends signed decimal digits of `value` into `out`.
fn ie_appendSignedDecimal(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, value: i32)! {
    let mag: u32 = 0;
    if (value < 0) {
        out.append(alloc, '-')?;
        const wide: i64 = -@as(i64, value);
        mag = @as(u32, @intCast(wide));
    } else {
        mag = @as(u32, @intCast(value));
    }
    let buf: [16]u8 = undefined;
    let len: usize = 0;
    if (mag == 0) {
        buf[0] = '0';
        len = 1;
    } else {
        let v = mag;
        while (v > 0) {
            buf[len] = @as(u8, @truncate(v % 10)) + '0';
            v /= 10;
            len += 1;
        }
    }
    let i: usize = len;
    while (i > 0) {
        i -= 1;
        out.append(alloc, buf[i])?;
    }
}

/// Appends CSS Counter Styles 3 `decimal-leading-zero` representation into `out`.
fn ie_appendDecimalLeadingZero(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, value: i32)! {
    if (value >= 0 && value <= 9) {
        out.append(alloc, '0')?;
        out.append(alloc, @as(u8, @intCast(value)) + '0')?;
        return;
    }
    if (value <= -1 && value >= -9) {
        out.append(alloc, '-')?;
        out.append(alloc, '0')?;
        const digit: u8 = @as(u8, @intCast(-value));
        out.append(alloc, digit + '0')?;
        return;
    }
    ie_appendSignedDecimal(out, alloc, value)?;
}

/// Appends CSS Counter Styles 3 `lower-roman` or `upper-roman` (1..=3999),
/// falling back to signed decimal outside the additive range.
fn ie_appendRoman(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, value: i32, uppercase: bool)! {
    if (value < 1 || value > 3999) {
        ie_appendSignedDecimal(out, alloc, value)?;
        return;
    }
    const vals: [13]u16 = [
        @as(u16, 1000), @as(u16, 900), @as(u16, 500), @as(u16, 400),
        @as(u16, 100),  @as(u16, 90),  @as(u16, 50),  @as(u16, 40),
        @as(u16, 10),   @as(u16, 9),   @as(u16, 5),   @as(u16, 4),
        @as(u16, 1),
    ];
    const upper_syms: [13][]const u8 = [
        "M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I",
    ];
    const lower_syms: [13][]const u8 = [
        "m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i",
    ];
    let rem: u16 = @as(u16, @intCast(value));
    let i: usize = 0;
    while (i < 13) : (i += 1) {
        while (rem >= vals[i]) {
            const sym = if (uppercase) upper_syms[i] else lower_syms[i];
            out.appendSlice(alloc, sym)?;
            rem -= vals[i];
        }
    }
}

/// Appends CSS Counter Styles 3 bijective base-26 alphabetic marker (`a..z`, `aa..`).
fn ie_appendAlpha(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, value: i32, uppercase: bool)! {
    if (value <= 0) {
        ie_appendSignedDecimal(out, alloc, value)?;
        return;
    }
    let buf: [16]u8 = undefined;
    let len: usize = 0;
    let v: u32 = @as(u32, @intCast(value));
    const base: u8 = if (uppercase) 'A' else 'a';
    while (v > 0) {
        v -= 1;
        buf[len] = base + @as(u8, @truncate(v % 26));
        v /= 26;
        len += 1;
    }
    let i: usize = len;
    while (i > 0) {
        i -= 1;
        out.append(alloc, buf[i])?;
    }
}

/// Appends CSS Counter Styles 3 `lower-greek` bijective base-24 marker (`α..ω`, skipping `ς`).
fn ie_appendLowerGreek(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, value: i32)! {
    if (value <= 0) {
        ie_appendSignedDecimal(out, alloc, value)?;
        return;
    }
    const greek_cps: [24]u32 = [
        @as(u32, 0x03B1), @as(u32, 0x03B2), @as(u32, 0x03B3), @as(u32, 0x03B4),
        @as(u32, 0x03B5), @as(u32, 0x03B6), @as(u32, 0x03B7), @as(u32, 0x03B8),
        @as(u32, 0x03B9), @as(u32, 0x03BA), @as(u32, 0x03BB), @as(u32, 0x03BC),
        @as(u32, 0x03BD), @as(u32, 0x03BE), @as(u32, 0x03BF), @as(u32, 0x03C0),
        @as(u32, 0x03C1), @as(u32, 0x03C3), @as(u32, 0x03C4), @as(u32, 0x03C5),
        @as(u32, 0x03C6), @as(u32, 0x03C7), @as(u32, 0x03C8), @as(u32, 0x03C9),
    ];
    let rev: [16]u32 = undefined;
    let len: usize = 0;
    let v: u32 = @as(u32, @intCast(value));
    while (v > 0) {
        v -= 1;
        rev[len] = greek_cps[@as(usize, v % 24)];
        v /= 24;
        len += 1;
    }
    let i: usize = len;
    while (i > 0) {
        i -= 1;
        ie_appendUtf8(out, alloc, rev[i])?;
    }
}

/// Appends CSS Counter Styles 3 `cjk-decimal` representation (`〇一二三四五六七八九`).
fn ie_appendCjkDecimal(out: *std.ArrayListUnmanaged(u8), alloc: std.mem.Allocator, value: i32)! {
    const cjk_digits: [10]u32 = [
        @as(u32, 0x3007), @as(u32, 0x4E00), @as(u32, 0x4E8C), @as(u32, 0x4E09),
        @as(u32, 0x56DB), @as(u32, 0x4E94), @as(u32, 0x516D), @as(u32, 0x4E03),
        @as(u32, 0x516B), @as(u32, 0x4E5D),
    ];
    let mag: u32 = 0;
    if (value < 0) {
        out.append(alloc, '-')?;
        const wide: i64 = -@as(i64, value);
        mag = @as(u32, @intCast(wide));
    } else {
        mag = @as(u32, @intCast(value));
    }
    let digits: [16]u8 = undefined;
    let len: usize = 0;
    if (mag == 0) {
        digits[0] = 0;
        len = 1;
    } else {
        let v = mag;
        while (v > 0) {
            digits[len] = @as(u8, @truncate(v % 10));
            v /= 10;
            len += 1;
        }
    }
    let i: usize = len;
    while (i > 0) {
        i -= 1;
        ie_appendUtf8(out, alloc, cjk_digits[@as(usize, digits[i])])?;
    }
}

/// Formats a list item counter `value` according to CSS Counter Styles Level 3.
/// When `suffix` is true, appends the style's standard suffix (`" "` for symbolic styles,
/// `"、"` for `CjkDecimal`, and `". "` for numeric/alphabetic/roman/greek styles).
pub fn formatCounterStyle(
    alloc: std.mem.Allocator,
    style: ListStyleTypeExt,
    value: i32,
    suffix: bool,
): []u8! {
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(alloc);

    if (style == .None) {
        return out.toOwnedSlice(alloc)?;
    }

    if (style == .Disc) {
        ie_appendUtf8(*out, alloc, 0x2022)?;
        if (suffix) {
            out.append(alloc, ' ')?;
        }
        return out.toOwnedSlice(alloc)?;
    }
    if (style == .Circle) {
        ie_appendUtf8(*out, alloc, 0x25E6)?;
        if (suffix) {
            out.append(alloc, ' ')?;
        }
        return out.toOwnedSlice(alloc)?;
    }
    if (style == .Square) {
        ie_appendUtf8(*out, alloc, 0x25AA)?;
        if (suffix) {
            out.append(alloc, ' ')?;
        }
        return out.toOwnedSlice(alloc)?;
    }
    if (style == .DisclosureOpen) {
        ie_appendUtf8(*out, alloc, 0x25BE)?;
        if (suffix) {
            out.append(alloc, ' ')?;
        }
        return out.toOwnedSlice(alloc)?;
    }
    if (style == .DisclosureClosed) {
        ie_appendUtf8(*out, alloc, 0x25B8)?;
        if (suffix) {
            out.append(alloc, ' ')?;
        }
        return out.toOwnedSlice(alloc)?;
    }

    if (style == .Decimal) {
        ie_appendSignedDecimal(*out, alloc, value)?;
    } else if (style == .DecimalLeadingZero) {
        ie_appendDecimalLeadingZero(*out, alloc, value)?;
    } else if (style == .LowerRoman) {
        ie_appendRoman(*out, alloc, value, false)?;
    } else if (style == .UpperRoman) {
        ie_appendRoman(*out, alloc, value, true)?;
    } else if (style == .LowerAlpha) {
        ie_appendAlpha(*out, alloc, value, false)?;
    } else if (style == .UpperAlpha) {
        ie_appendAlpha(*out, alloc, value, true)?;
    } else if (style == .LowerGreek) {
        ie_appendLowerGreek(*out, alloc, value)?;
    } else if (style == .CjkDecimal) {
        ie_appendCjkDecimal(*out, alloc, value)?;
        if (suffix) {
            ie_appendUtf8(*out, alloc, 0x3001)?;
        }
        return out.toOwnedSlice(alloc)?;
    }

    if (suffix) {
        out.appendSlice(alloc, ". ")?;
    }
    return out.toOwnedSlice(alloc)?;
}

/// Computes the CSS `list-style-position: outside` marker box coordinates relative
/// to the principal list item's content box, honoring LTR vs RTL inline start edge.
pub fn computeOutsideMarkerGeometry(
    content_x: f32,
    content_y: f32,
    content_width: f32,
    marker_width: f32,
    line_height: f32,
    baseline_offset: f32,
    is_rtl: bool,
): OutsideMarkerGeometry {
    const safe_cx = if (std.math.isFinite(content_x)) content_x else 0.0;
    const safe_cy = if (std.math.isFinite(content_y)) content_y else 0.0;
    const safe_cw = ie_maxF32(if (std.math.isFinite(content_width)) content_width else 0.0, 0.0);
    const safe_mw = ie_maxF32(if (std.math.isFinite(marker_width)) marker_width else 0.0, 0.0);
    const safe_lh = ie_maxF32(if (std.math.isFinite(line_height)) line_height else 0.0, 0.0);
    const safe_bo = if (std.math.isFinite(baseline_offset)) baseline_offset else safe_lh * 0.8;

    const mx = if (is_rtl) safe_cx + safe_cw else safe_cx - safe_mw;
    return OutsideMarkerGeometry{
        marker_x: mx,
        marker_y: safe_cy,
        marker_width: safe_mw,
        marker_height: safe_lh,
        baseline_y: safe_cy + safe_bo,
    };
}
