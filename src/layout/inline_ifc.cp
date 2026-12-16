// Source: 1:1 port from _ref/moli/moli-layout/src/{inline,inline/numeric_reuse,inline/numeric_reuse/measurement,text}.rs | Synced: 2026-12-04
// Pure CP Inline Formatting Context (IFC) line-box layout engine, multi-font fallback & strut
// metrics, full 10-state CSS2.1 §10.8.1 vertical-align solver, CSS2.1 §9.5 float-avoiding line
// breaking, inline box chrome splitting & getClientRects, LTR/RTL text-align & justify,
// multi-line -webkit-line-clamp ellipsis truncation, dual-pass intrinsic min/max-content
// sizing, and bounded per-owner numeric reuse LRU measurement cache.

import * as taffy from "taffy";
import * as parley from "parley";
import { ParleyTextStyle } from "./style_bridge.cp";
import { EdgeSizes, LayoutRect, NULL_DOM_NODE } from "./layout_model.cp";
import {
    measureEllipsisWidth,
    computeLineClampReservation,
} from "./inline_text.cp";

// ============================================================================
// Constants & Module-Local Numeric / UTF-8 Utilities (`ifc_` prefix)
// ============================================================================

/// Sentinel index indicating "no parent span" or "root inline formatting context".
pub const IFC_NO_SPAN: u32 = 0xFFFF_FFFF;

/// Sentinel index indicating "no source inline item" (e.g. synthetic chrome or ellipsis).
pub const IFC_NO_ITEM: u32 = 0xFFFF_FFFF;

/// Bounded per-owner complete-measurement LRU capacity (aligned with Blink / moli-layout
/// `inline/numeric_reuse/measurement.rs` `const CAPACITY: usize = 8`).
pub const IFC_CACHE_LRU_CAPACITY: usize = 8;

/// Maximum float-slot downward retries for a single line box to prevent pathological loops
/// on degenerate zero-width or negative-width containing blocks.
const IFC_MAX_FLOAT_RETRIES: u32 = 128;

/// Tolerance for line-fit checks, absorbing f32 rounding drift (mirrors `taffy.FIT_TOLERANCE`).
const IFC_FIT_TOLERANCE: f32 = 0.001;

/// Default CSS `tab-size` in space-character units (CSS Text 3 §4.2).
const IFC_DEFAULT_TAB_SIZE: f32 = 8.0;

/// Unicode Horizontal Ellipsis (`…`, U+2026) used by `-webkit-line-clamp`.
const IFC_ELLIPSIS_CP: u32 = 0x2026;

/// Unicode Replacement Character (``, U+FFFD).
const IFC_REPLACEMENT_CP: u32 = 0xFFFD;

/// FNV-1a 64-bit offset basis and prime for deterministic cache key hashing.
const IFC_FNV_OFFSET: u64 = 0xCBF2_9CE4_8422_2325;
const IFC_FNV_PRIME: u64 = 0x0100_0000_01B3;

fn ifc_maxF32(a: f32, b: f32): f32 {
    return if (a >= b) a else b;
}

fn ifc_minF32(a: f32, b: f32): f32 {
    return if (a <= b) a else b;
}

fn ifc_absF32(v: f32): f32 {
    return if (v < 0.0) -v else v;
}

fn ifc_clampF32(v: f32, lo: f32, hi: f32): f32 {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

fn ifc_isFiniteNonNeg(v: f32): bool {
    return std.math.isFinite(v) && v >= 0.0;
}

fn ifc_roundF32(v: f32): f32 {
    return @round(v);
}

fn ifc_floorF32(v: f32): f32 {
    return @floor(v);
}

fn ifc_f32Bits(v: f32): u32 {
    // Normalize -0.0 to +0.0 so cache keys never miss on negative zero.
    const normalized: f32 = if (v == 0.0) 0.0 else v;
    return @as(u32, @bitCast(normalized));
}

fn ifc_hashU64(h: u64, val: u64): u64 {
    let acc: u64 = h;
    acc = (acc ^ (val & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 8) & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 16) & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 24) & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 32) & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 40) & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 48) & 0xFF)) *% IFC_FNV_PRIME;
    acc = (acc ^ ((val >> 56) & 0xFF)) *% IFC_FNV_PRIME;
    return acc;
}

fn ifc_hashU32(h: u64, val: u32): u64 {
    return ifc_hashU64(h, @as(u64, val));
}

fn ifc_hashF32(h: u64, val: f32): u64 {
    return ifc_hashU32(h, ifc_f32Bits(val));
}

fn ifc_hashBytes(h: u64, bytes: []const u8): u64 {
    let acc: u64 = h;
    for (b of bytes) {
        acc = (acc ^ @as(u64, b)) *% IFC_FNV_PRIME;
    }
    return acc;
}

/// Decoded UTF-8 scalar value and byte length.
struct IfcUtf8Step {
    code: u32 = 0,
    len: usize = 0,
}

fn ifc_decodeUtf8(bytes: []const u8, index: usize): IfcUtf8Step {
    if (index >= bytes.len) {
        return IfcUtf8Step{ code: 0, len: 0 };
    }
    const b0: u8 = bytes[index];
    if (b0 < 0x80) {
        return IfcUtf8Step{ code: @as(u32, b0), len: 1 };
    }
    if ((b0 & 0xE0) == 0xC0 && index + 1 < bytes.len) {
        const b1: u8 = bytes[index + 1];
        if ((b1 & 0xC0) == 0x80) {
            const cp: u32 = ((@as(u32, b0 & 0x1F)) << 6) | @as(u32, b1 & 0x3F);
            return IfcUtf8Step{ code: cp, len: 2 };
        }
    }
    if ((b0 & 0xF0) == 0xE0 && index + 2 < bytes.len) {
        const b1: u8 = bytes[index + 1];
        const b2: u8 = bytes[index + 2];
        if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
            const cp: u32 = ((@as(u32, b0 & 0x0F)) << 12)
                | ((@as(u32, b1 & 0x3F)) << 6)
                | @as(u32, b2 & 0x3F);
            return IfcUtf8Step{ code: cp, len: 3 };
        }
    }
    if ((b0 & 0xF8) == 0xF0 && index + 3 < bytes.len) {
        const b1: u8 = bytes[index + 1];
        const b2: u8 = bytes[index + 2];
        const b3: u8 = bytes[index + 3];
        if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
            const cp: u32 = ((@as(u32, b0 & 0x07)) << 18)
                | ((@as(u32, b1 & 0x3F)) << 12)
                | ((@as(u32, b2 & 0x3F)) << 6)
                | @as(u32, b3 & 0x3F);
            return IfcUtf8Step{ code: cp, len: 4 };
        }
    }
    return IfcUtf8Step{ code: IFC_REPLACEMENT_CP, len: 1 };
}

/// Broad script/width classification for multi-font fallback and UAX #14 break decisions.
pub enum IfcCodepointClass: u8 {
    Latin = 0,
    Space = 1,
    Tab = 2,
    Newline = 3,
    Cjk = 4,
    Emoji = 5,
    CombiningMark = 6,
    BidiControl = 7,
    PunctuationBreakAfter = 8,
    ZeroWidth = 9,
}

fn ifc_isCjkCodepoint(cp: u32): bool {
    return (cp >= 0x2E80 && cp <= 0x2EFF) // CJK Radicals Supplement
        || (cp >= 0x3000 && cp <= 0x303F) // CJK Symbols and Punctuation
        || (cp >= 0x3040 && cp <= 0x309F) // Hiragana
        || (cp >= 0x30A0 && cp <= 0x30FF) // Katakana
        || (cp >= 0x3100 && cp <= 0x312F) // Bopomofo
        || (cp >= 0x3130 && cp <= 0x318F) // Hangul Compatibility Jamo
        || (cp >= 0x3400 && cp <= 0x4DBF) // CJK Unified Ideographs Extension A
        || (cp >= 0x4E00 && cp <= 0x9FFF) // CJK Unified Ideographs
        || (cp >= 0xAC00 && cp <= 0xD7AF) // Hangul Syllables
        || (cp >= 0xF900 && cp <= 0xFAFF) // CJK Compatibility Ideographs
        || (cp >= 0xFE30 && cp <= 0xFE4F) // CJK Compatibility Forms
        || (cp >= 0xFF01 && cp <= 0xFF60) // Fullwidth ASCII Variants
        || (cp >= 0xFFE0 && cp <= 0xFFE6) // Fullwidth Symbols
        || (cp >= 0x20000 && cp <= 0x2FA1F); // CJK Extensions B-F
}

fn ifc_isEmojiCodepoint(cp: u32): bool {
    return (cp >= 0x1F300 && cp <= 0x1F5FF) // Misc Symbols & Pictographs
        || (cp >= 0x1F600 && cp <= 0x1F64F) // Emoticons
        || (cp >= 0x1F680 && cp <= 0x1F6FF) // Transport & Map
        || (cp >= 0x1F700 && cp <= 0x1F77F) // Alchemical
        || (cp >= 0x1F900 && cp <= 0x1F9FF) // Supplemental Symbols & Pictographs
        || (cp >= 0x1FA00 && cp <= 0x1FAFF) // Symbols & Pictographs Extended-A
        || (cp >= 0x2600 && cp <= 0x26FF) // Misc Symbols
        || (cp >= 0x2700 && cp <= 0x27BF) // Dingbats
        || (cp >= 0x1F1E6 && cp <= 0x1F1FF); // Regional Indicator Symbols
}

fn ifc_isCombiningMark(cp: u32): bool {
    return (cp >= 0x0300 && cp <= 0x036F)
        || (cp >= 0x1AB0 && cp <= 0x1AFF)
        || (cp >= 0x1DC0 && cp <= 0x1DFF)
        || (cp >= 0x20D0 && cp <= 0x20FF)
        || (cp >= 0xFE00 && cp <= 0xFE0F) // Variation Selectors
        || (cp >= 0xFE20 && cp <= 0xFE2F)
        || (cp >= 0xE0100 && cp <= 0xE01EF); // Variation Selectors Supplement
}

fn ifc_isBidiControl(cp: u32): bool {
    return (cp >= 0x202A && cp <= 0x202E)
        || (cp >= 0x2066 && cp <= 0x2069)
        || cp == 0x200E
        || cp == 0x200F
        || cp == 0x061C;
}

fn ifc_isZeroWidth(cp: u32): bool {
    return cp == 0x200B // ZWSP
        || cp == 0x200C // ZWNJ
        || cp == 0x200D // ZWJ
        || cp == 0xFEFF // BOM / ZWNBSP
        || cp == 0x00AD; // Soft hyphen (zero width unless broken)
}

/// Classifies a Unicode scalar value for multi-font advance and line-breaking.
fn ifc_isClosingPunctNoBreakBefore(cp: u32): bool {
    return cp == 0x3001 // 、
        || cp == 0x3002 // 。
        || cp == 0x3009 // 〉
        || cp == 0x300B // 》
        || cp == 0x300D // 」
        || cp == 0x300F // 』
        || cp == 0x3011 // 】
        || cp == 0x3015 // 〕
        || cp == 0x3017 // 〗
        || cp == 0x3019 // 〙
        || cp == 0x301B // 〛
        || cp == 0xFF01 // ！
        || cp == 0xFF09 // ）
        || cp == 0xFF0C // ，
        || cp == 0xFF0E // ．
        || cp == 0xFF1A // ：
        || cp == 0xFF1B // ；
        || cp == 0xFF1F // ？
        || cp == 0xFF3D // ］
        || cp == 0xFF5D; // ｝
}

fn ifc_isOpeningPunctNoBreakAfter(cp: u32): bool {
    return cp == 0x3008 // 〈
        || cp == 0x300A // 《
        || cp == 0x300C // 「
        || cp == 0x300E // 『
        || cp == 0x3010 // 【
        || cp == 0x3014 // 〔
        || cp == 0x3016 // 〖
        || cp == 0x3018 // 〘
        || cp == 0x301A // 〚
        || cp == 0xFF08 // （
        || cp == 0xFF3B // ［
        || cp == 0xFF5B; // ｛
}

pub fn classifyCodepoint(cp: u32): IfcCodepointClass {
    if (cp == '\n' || cp == '\r') return .Newline;
    if (cp == '\t') return .Tab;
    if (cp == ' ' || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200A)) return .Space;
    if (ifc_isBidiControl(cp)) return .BidiControl;
    if (ifc_isCombiningMark(cp)) return .CombiningMark;
    if (ifc_isZeroWidth(cp)) return .ZeroWidth;
    if (ifc_isEmojiCodepoint(cp)) return .Emoji;
    if (ifc_isCjkCodepoint(cp)) return .Cjk;
    if (cp == '-' || cp == '/' || cp == 0x2010 || cp == 0x2013 || cp == 0x2014) {
        return .PunctuationBreakAfter;
    }
    return .Latin;
}

// ============================================================================
// 1. Font Metrics, Multi-Font Fallback & Strut Resolution (from text.rs + inline.rs)
// ============================================================================

/// Controls whether system fonts may satisfy generic or named families (mirrors `text.rs`).
pub enum SystemFontPolicy: u8 {
    Allow = 0,
    Disable = 1,
}

/// Web font slant classification (`text.rs::WebFontStyle`).
pub enum WebFontStyle: u8 {
    Normal = 0,
    Italic = 1,
    Oblique = 2,
}

/// Inclusive Unicode scalar range for `@font-face` `unicode-range` segmentation (`text.rs`).
pub struct WebFontUnicodeRange {
    start: u32 = 0,
    end: u32 = 0x10FFFF,

    static fn all(): WebFontUnicodeRange {
        return WebFontUnicodeRange{ start: 0, end: 0x10FFFF };
    }

    static fn new(start: u32, end: u32): WebFontUnicodeRange {
        if (start <= end) {
            return WebFontUnicodeRange{ start: start, end: end };
        }
        return WebFontUnicodeRange{ start: end, end: start };
    }

    fn contains(cp: u32): bool {
        return cp >= _.start && cp <= _.end;
    }
}

/// Generic / fallback font family bucket used for multi-font metric resolution.
pub enum FontFallbackCategory: u8 {
    SansSerif = 0,
    Serif = 1,
    Monospace = 2,
    Cjk = 3,
    Emoji = 4,
    WebFont = 5,
}

/// Resolved pixel font and strut metrics for a style or fallback font face.
/// Combines `text.rs::InlineFontMetrics` and `inline.rs::InlineStrutMetrics`.
pub struct ResolvedFontMetrics {
    font_size: f32 = 16.0,
    ascent: f32 = 12.8,
    descent: f32 = 3.2,
    leading: f32 = 3.2,
    x_height: f32 = 8.0,
    cap_height: f32 = 11.2,
    underline_offset: f32 = -1.6,
    underline_thickness: f32 = 0.96,
    strikethrough_offset: f32 = 4.8,
    strikethrough_thickness: f32 = 0.96,
    line_height: f32 = 19.2,
    /// Strut distance from line-box top to baseline (`ascent + half_leading_top`).
    line_ascent: f32 = 14.4,
    /// Strut distance from baseline to line-box bottom (`descent + half_leading_bottom`).
    line_descent: f32 = 4.8,
    half_leading_top: f32 = 1.6,
    half_leading_bottom: f32 = 1.6,

    static fn default(): ResolvedFontMetrics {
        return ResolvedFontMetrics{};
    }

    /// Returns the font content-area height (`ascent + descent`, excluding half-leading).
    fn textBoxHeight(): f32 {
        return _.ascent + _.descent;
    }

    /// Returns the total strut height (`line_ascent + line_descent`).
    fn strutHeight(): f32 {
        return _.line_ascent + _.line_descent;
    }

    /// Merges a fallback font's vertical metrics into this metric set when a secondary
    /// font (e.g. CJK or Emoji) has larger ascent/descent than the primary font.
    fn unionWithFallback(other: ResolvedFontMetrics): ResolvedFontMetrics {
        const asc = if (other.ascent > _.ascent) other.ascent else _.ascent;
        const desc = if (other.descent > _.descent) other.descent else _.descent;
        const lasc = if (other.line_ascent > _.line_ascent) other.line_ascent else _.line_ascent;
        const ldesc = if (other.line_descent > _.line_descent) other.line_descent else _.line_descent;
        return ResolvedFontMetrics{
            ascent: asc,
            descent: desc,
            leading: _.leading,
            x_height: _.x_height,
            cap_height: _.cap_height,
            underline_offset: _.underline_offset,
            underline_thickness: _.underline_thickness,
            strikethrough_offset: _.strikethrough_offset,
            strikethrough_thickness: _.strikethrough_thickness,
            line_height: ifc_maxF32(_.line_height, lasc + ldesc),
            line_ascent: lasc,
            line_descent: ldesc,
            half_leading_top: _.half_leading_top,
            half_leading_bottom: _.half_leading_bottom,
        };
    }
}

/// Entry in an ordered multi-font fallback chain (`text.rs::FontFamilyResolutionPlan`).
pub struct FontFallbackEntry {
    category: FontFallbackCategory = .SansSerif,
    unicode_range: WebFontUnicodeRange = WebFontUnicodeRange{},
    ascent_ratio: f32 = 0.80,
    descent_ratio: f32 = 0.20,
    leading_ratio: f32 = 0.20,
    x_height_ratio: f32 = 0.50,
    cap_height_ratio: f32 = 0.70,
    advance_scale: f32 = 1.0,
    is_monospace: bool = false,

    static fn sansSerif(): FontFallbackEntry {
        return FontFallbackEntry{
            category: .SansSerif,
            unicode_range: WebFontUnicodeRange.all(),
            ascent_ratio: 0.80,
            descent_ratio: 0.20,
            leading_ratio: 0.20,
            x_height_ratio: 0.50,
            cap_height_ratio: 0.70,
            advance_scale: 1.0,
            is_monospace: false,
        };
    }

    static fn monospace(): FontFallbackEntry {
        return FontFallbackEntry{
            category: .Monospace,
            unicode_range: WebFontUnicodeRange.all(),
            ascent_ratio: 0.80,
            descent_ratio: 0.20,
            leading_ratio: 0.20,
            x_height_ratio: 0.52,
            cap_height_ratio: 0.72,
            advance_scale: 1.0,
            is_monospace: true,
        };
    }

    static fn cjkFallback(): FontFallbackEntry {
        return FontFallbackEntry{
            category: .Cjk,
            unicode_range: WebFontUnicodeRange.new(0x2E80, 0x2FA1F),
            ascent_ratio: 0.88,
            descent_ratio: 0.12,
            leading_ratio: 0.16,
            x_height_ratio: 0.56,
            cap_height_ratio: 0.80,
            advance_scale: 1.0,
            is_monospace: false,
        };
    }

    static fn emojiFallback(): FontFallbackEntry {
        return FontFallbackEntry{
            category: .Emoji,
            unicode_range: WebFontUnicodeRange.new(0x1F300, 0x1FAFF),
            ascent_ratio: 0.85,
            descent_ratio: 0.15,
            leading_ratio: 0.15,
            x_height_ratio: 0.60,
            cap_height_ratio: 0.80,
            advance_scale: 1.25,
            is_monospace: false,
        };
    }

    fn resolveMetrics(font_size: f32): ResolvedFontMetrics {
        const safe_size: f32 = if (font_size > 0.0) font_size else 16.0;
        const asc: f32 = safe_size * _.ascent_ratio;
        const dsc: f32 = safe_size * _.descent_ratio;
        const lead: f32 = safe_size * _.leading_ratio;
        const lh: f32 = asc + dsc + lead;
        const half_lead: f32 = lead * 0.5;
        return ResolvedFontMetrics{
            font_size: safe_size,
            ascent: asc,
            descent: dsc,
            leading: lead,
            x_height: safe_size * _.x_height_ratio,
            cap_height: safe_size * _.cap_height_ratio,
            underline_offset: -safe_size * 0.10,
            underline_thickness: ifc_maxF32(1.0, safe_size * 0.06),
            strikethrough_offset: safe_size * 0.30,
            strikethrough_thickness: ifc_maxF32(1.0, safe_size * 0.06),
            line_height: lh,
            line_ascent: asc + half_lead,
            line_descent: dsc + half_lead,
            half_leading_top: half_lead,
            half_leading_bottom: half_lead,
        };
    }
}

/// Lightweight fixed-capacity fallback chain (Primary + CJK + Emoji + optional WebFonts).
pub struct FontFallbackChain {
    entries: [6]FontFallbackEntry = [
        FontFallbackEntry{},
        FontFallbackEntry{},
        FontFallbackEntry{},
        FontFallbackEntry{},
        FontFallbackEntry{},
        FontFallbackEntry{},
    ],
    count: u8 = 0,
    policy: SystemFontPolicy = .Allow,

    static fn standard(is_monospace: bool): FontFallbackChain {
        let chain = FontFallbackChain{};
        chain.entries[0] = if (is_monospace) FontFallbackEntry.monospace() else FontFallbackEntry.sansSerif();
        chain.entries[1] = FontFallbackEntry.cjkFallback();
        chain.entries[2] = FontFallbackEntry.emojiFallback();
        chain.count = 3;
        return chain;
    }

    fn push(*_, entry: FontFallbackEntry): bool {
        if (_.count >= 6) return false;
        _.entries[@as(usize, _.count)] = entry;
        _.count += 1;
        return true;
    }

    /// Selects the highest-priority fallback entry whose `unicode_range` matches `cp`.
    fn selectForCodepoint(cp: u32): FontFallbackEntry {
        const cls = classifyCodepoint(cp);
        if (cls == .Emoji) {
            let i: usize = 0;
            while (i < @as(usize, _.count)) : (i += 1) {
                if (_.entries[i].category == .Emoji) return _.entries[i];
            }
            return FontFallbackEntry.emojiFallback();
        }
        if (cls == .Cjk) {
            let i: usize = 0;
            while (i < @as(usize, _.count)) : (i += 1) {
                if (_.entries[i].category == .Cjk) return _.entries[i];
            }
            return FontFallbackEntry.cjkFallback();
        }
        let i: usize = 0;
        while (i < @as(usize, _.count)) : (i += 1) {
            if (_.entries[i].unicode_range.contains(cp)) {
                return _.entries[i];
            }
        }
        if (_.count > 0) return _.entries[0];
        return FontFallbackEntry.sansSerif();
    }
}

/// Resolves `x-height` with the exact fallback ratio used in `text.rs::resolved_inline_x_height`.
fn ifc_resolvedXHeight(ascent: f32, opt_x_height: f32?): f32 {
    if (xh := opt_x_height) {
        if (xh > 0.0) return xh;
    }
    return ascent * 0.56;
}

/// Resolves CSS strut metrics from `ParleyTextStyle` with optional pixel quantization
/// (1:1 port of `inline.rs::inline_strut_metrics` + `text.rs::inline_font_metrics`).
pub fn resolveStrutMetricsQuantized(style: *const ParleyTextStyle, quantize: bool): ResolvedFontMetrics {
    const font_size: f32 = if (style.font_size > 0.0 && std.math.isFinite(style.font_size))
        style.font_size
    else
        16.0;
    const fm = parley.FontMetrics.fallback(font_size);

    const raw_ascent: f32 = if (fm.ascent > 0.0) fm.ascent else font_size * 0.80;
    const raw_descent: f32 = if (fm.descent >= 0.0) fm.descent else font_size * 0.20;
    const raw_x_height: f32 = ifc_resolvedXHeight(raw_ascent, if (fm.x_height > 0.0) fm.x_height else null);
    const raw_cap_height: f32 = if (fm.cap_height > 0.0) fm.cap_height else font_size * 0.70;
    const default_lh: f32 = if (fm.line_height > 0.0) fm.line_height else (raw_ascent + raw_descent + font_size * 0.20);

    const used_line_height: f32 = if (!style.line_height_is_normal && style.line_height_px >= 0.0 && std.math.isFinite(style.line_height_px))
        style.line_height_px
    else if (style.line_height_px > 0.0 && std.math.isFinite(style.line_height_px))
        style.line_height_px
    else
        default_lh;

    let ascent: f32 = raw_ascent;
    let descent: f32 = raw_descent;
    let leading_above: f32 = 0.0;
    let leading_below: f32 = 0.0;

    if (quantize) {
        ascent = ifc_roundF32(raw_ascent);
        descent = ifc_roundF32(raw_descent);
        const leading: f32 = used_line_height - ascent - descent;
        leading_above = ifc_floorF32(leading * 0.5);
        leading_below = ifc_roundF32(leading) - leading_above;
    } else {
        const half_leading: f32 = (used_line_height - raw_ascent - raw_descent) * 0.5;
        leading_above = half_leading;
        leading_below = half_leading;
    }

    const total_leading: f32 = leading_above + leading_below;
    const underline_thick: f32 = if (fm.underline_size > 0.0) fm.underline_size else ifc_maxF32(1.0, font_size * 0.06);
    const strike_thick: f32 = if (fm.strikethrough_size > 0.0) fm.strikethrough_size else ifc_maxF32(1.0, font_size * 0.06);

    return ResolvedFontMetrics{
        font_size: font_size,
        ascent: ascent,
        descent: descent,
        leading: total_leading,
        x_height: raw_x_height,
        cap_height: raw_cap_height,
        underline_offset: if (fm.underline_offset != 0.0) fm.underline_offset else -font_size * 0.10,
        underline_thickness: underline_thick,
        strikethrough_offset: if (fm.strikethrough_offset != 0.0) fm.strikethrough_offset else font_size * 0.30,
        strikethrough_thickness: strike_thick,
        line_height: used_line_height,
        line_ascent: ascent + leading_above,
        line_descent: descent + leading_below,
        half_leading_top: leading_above,
        half_leading_bottom: leading_below,
    };
}

/// Resolves standard unquantized strut metrics for `style` (primary entry point).
pub fn resolveStrutMetrics(style: *const ParleyTextStyle): ResolvedFontMetrics {
    return resolveStrutMetricsQuantized(style, false);
}

/// Advances `current_x` to the next CSS tab stop according to CSS Text 3 §4.2.
/// A tab character advances to the next multiple of `tab_size_spaces * space_advance`
/// strictly greater than `current_x` (minimum advance of one space if aligned).
pub fn advanceTabStop(current_x: f32, tab_size_spaces: f32, space_advance: f32): f32 {
    if (tab_size_spaces < 0.0) {
        const tab_width = -tab_size_spaces;
        if (tab_width <= 0.001) return 0.0;
        const pos: f32 = if (current_x >= 0.0) current_x else 0.0;
        const stop_idx: f32 = ifc_floorF32((pos + 0.0001) / tab_width) + 1.0;
        const delta: f32 = stop_idx * tab_width - pos;
        return if (delta > 0.001) delta else tab_width;
    }
    const safe_spaces: f32 = if (tab_size_spaces > 0.0) tab_size_spaces else IFC_DEFAULT_TAB_SIZE;
    const safe_space_adv: f32 = if (space_advance > 0.0) space_advance else 4.0;
    const tab_width: f32 = safe_spaces * safe_space_adv;
    if (tab_width <= 0.001) return safe_space_adv;
    const pos: f32 = if (current_x >= 0.0) current_x else 0.0;
    const stop_idx: f32 = ifc_floorF32((pos + 0.0001) / tab_width) + 1.0;
    const next_x: f32 = stop_idx * tab_width;
    const delta: f32 = next_x - pos;
    return if (delta > 0.001) delta else tab_width;
}

/// Measures the horizontal advance of a single Unicode codepoint under `style`,
/// accounting for CJK full-width, Emoji wide glyphs, combining marks, zero-width controls,
/// synthetic bold slight widening, `letter-spacing`, and `word-spacing`.
pub fn measureCodepointAdvance(cp: u32, style: *const ParleyTextStyle, is_monospace: bool): f32 {
    if (cp == '\n' || cp == '\r') return 0.0;
    const cls = classifyCodepoint(cp);
    if (cls == .CombiningMark || cls == .BidiControl || cls == .ZeroWidth) {
        return 0.0;
    }

    const font_size: f32 = if (style.font_size > 0.0) style.font_size else 16.0;
    let adv: f32 = 0.0;

    const wf_r = style.webfont.advanceRatioForCodepoint(cp);
    if (style.webfont.is_ahem && wf_r > 0.0) {
        adv = font_size * wf_r;
    } else if (cls == .Emoji) {
        adv = font_size * 1.25;
    } else if (cls == .Cjk) {
        adv = font_size;
    } else if (wf_r > 0.0) {
        adv = font_size * wf_r;
    } else {
        adv = parley.fallbackAdvanceForCodepoint(cp, font_size, is_monospace);
    }

    // Synthetic bold slightly widens glyph advances (~4% matching FreeType embolden).
    if (style.synthetic_bold && cls != .Space && cls != .Tab) {
        adv *= 1.04;
    }
    // Variable font / font-weight advance scaling.
    if (style.font_weight.value != 400.0 && cls != .Space && cls != .Tab) {
        adv *= 1.0 + (style.font_weight.value - 400.0) * 0.00015;
    }

    // CSS Text 3: letter-spacing applies between typographic character units.
    adv += style.letter_spacing;

    // CSS Text 3 §8.1: word-spacing applies to word separator characters (U+0020, U+00A0, U+0009).
    if (cp == 0x20 || cp == 0x00A0 || cp == 0x09) {
        adv += style.word_spacing;
    }

    return if (adv > 0.0) adv else 0.0;
}

/// Measures the exact horizontal width of a UTF-8 text slice starting at `start_x`,
/// including tab-stop expansion, CJK/Emoji advances, letter-spacing, and word-spacing.
pub fn measureTextSliceWidth(
    text: []const u8,
    style: *const ParleyTextStyle,
    start_x: f32,
    tab_size: f32,
    is_monospace: bool,
): f32 {
    const space_adv: f32 = measureCodepointAdvance(' ', style, is_monospace);
    let x: f32 = start_x;
    let i: usize = 0;
    while (i < text.len) {
        const step = ifc_decodeUtf8(text, i);
        if (step.len == 0) break;
        i += step.len;
        if (step.code == '\t') {
            x += advanceTabStop(x, tab_size, space_adv);
        } else if (step.code == '\n' || step.code == '\r') {
            // Hard break has zero horizontal width.
        } else {
            x += measureCodepointAdvance(step.code, style, is_monospace);
        }
    }
    return x - start_x;
}

// ============================================================================
// 2. Full 10-State `vertical-align` & CSS2.1 §10.8.1 Line Box Solver (inline.rs)
// ============================================================================

/// Complete CSS 2.1 §10.8.1 10-state `vertical-align` classification.
pub enum VerticalAlignKind: u8 {
    Baseline = 0,
    Sub = 1,
    Super = 2,
    TextTop = 3,
    TextBottom = 4,
    Middle = 5,
    Top = 6,
    Bottom = 7,
    Length = 8,
    Percent = 9,
}

/// Resolved `vertical-align` specification carrying either a keyword or a numeric value
/// (`value` is pixels for `.Length` and percentage points e.g. `50.0` for `50%` in `.Percent`).
pub struct VerticalAlignSpec {
    kind: VerticalAlignKind = .Baseline,
    value: f32 = 0.0,

    static fn baseline(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Baseline, value: 0.0 };
    }

    static fn sub(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Sub, value: 0.0 };
    }

    static fn superAlign(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Super, value: 0.0 };
    }

    static fn textTop(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .TextTop, value: 0.0 };
    }

    static fn textBottom(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .TextBottom, value: 0.0 };
    }

    static fn middle(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Middle, value: 0.0 };
    }

    static fn top(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Top, value: 0.0 };
    }

    static fn bottom(): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Bottom, value: 0.0 };
    }

    static fn length(px: f32): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Length, value: px };
    }

    static fn percent(pct: f32): VerticalAlignSpec {
        return VerticalAlignSpec{ kind: .Percent, value: pct };
    }

    /// Returns true if this alignment defers positioning to the enclosing line box
    /// (`top` / `bottom` per CSS2.1 §10.8.1).
    fn isLineRelative(): bool {
        return _.kind == .Top || _.kind == .Bottom;
    }

    /// Computes the upward baseline shift in CSS pixels (positive = raise above parent baseline,
    /// matching CSS `vertical-align: +Npx` and `moli-layout` `baseline_shift` convention).
    fn resolveBaselineShift(own_line_height: f32, parent_metrics: ResolvedFontMetrics): f32 {
        switch (_.kind) {
            .Baseline, .TextTop, .TextBottom, .Middle, .Top, .Bottom => return 0.0,
            // CSS2.1 §10.8.1: `sub` lowers baseline; typical browser shift is ~-0.2 * font_size
            // (or ~-0.33 * x_height).
            .Sub => return -parent_metrics.font_size * 0.20,
            // CSS2.1 §10.8.1: `super` raises baseline; typical browser shift is ~+0.4 * font_size.
            .Super => return parent_metrics.font_size * 0.34,
            .Length => return _.value,
            // CSS2.1 §10.8.1: percentage raises/lowers by percentage of element's own `line-height`.
            .Percent => return own_line_height * (_.value * 0.01),
        }
    }
}

/// Vertical extent relative to a reference baseline (`top <= 0` above baseline, `bottom >= 0` below).
/// 1:1 port of `inline.rs::InlineVerticalBounds`.
pub struct InlineVerticalBounds {
    top: f32 = 0.0,
    bottom: f32 = 0.0,

    static fn zero(): InlineVerticalBounds {
        return InlineVerticalBounds{ top: 0.0, bottom: 0.0 };
    }

    static fn fromStrut(strut: ResolvedFontMetrics): InlineVerticalBounds {
        return InlineVerticalBounds{
            top: -strut.line_ascent,
            bottom: strut.line_descent,
        };
    }

    static fn fromAscentDescent(ascent: f32, descent: f32): InlineVerticalBounds {
        return InlineVerticalBounds{
            top: -ascent,
            bottom: descent,
        };
    }

    fn shifted(offset: f32): InlineVerticalBounds {
        return InlineVerticalBounds{
            top: _.top + offset,
            bottom: _.bottom + offset,
        };
    }

    fn height(): f32 {
        return ifc_maxF32(0.0, _.bottom - _.top);
    }

    fn include(*_, other: InlineVerticalBounds) {
        _.top = ifc_minF32(_.top, other.top);
        _.bottom = ifc_maxF32(_.bottom, other.bottom);
    }
}

/// Anchor coordinate frame for a vertically aligned inline box or fragment (`inline.rs`).
pub enum LineVerticalAnchorKind: u8 {
    Root = 0,
    SpanState = 1,
}

pub struct LineVerticalAnchor {
    kind: LineVerticalAnchorKind = .Root,
    state_index: u32 = 0,

    static fn root(): LineVerticalAnchor {
        return LineVerticalAnchor{ kind: .Root, state_index: 0 };
    }

    static fn spanState(idx: u32): LineVerticalAnchor {
        return LineVerticalAnchor{ kind: .SpanState, state_index: idx };
    }
}

/// Per-line vertical alignment state for an active inline `<span>` box (`inline.rs::LineInlineBoxState`).
pub struct LineInlineBoxState {
    span_idx: u32 = IFC_NO_SPAN,
    parent_state_idx: u32 = IFC_NO_SPAN,
    depth: u32 = 0,
    vertical_align: VerticalAlignSpec = VerticalAlignSpec{},
    strut: ResolvedFontMetrics = ResolvedFontMetrics{},
    has_strut_content: bool = false,
    has_line_contribution: bool = false,
    line_contribution: InlineVerticalBounds = InlineVerticalBounds{},
    anchor: LineVerticalAnchor = LineVerticalAnchor{},
    relative_offset: f32 = 0.0,
    global_offset: f32 = 0.0,
}

/// Member deferred to CSS2.1 §10.8.1 pass 2 (`vertical-align: top | bottom`).
pub enum PendingLineMemberKind: u8 {
    SpanState = 0,
    Fragment = 1,
}

/// Pending `top`/`bottom`-aligned subtree or atomic fragment awaiting final line height
/// (`inline.rs::PendingLineAlignment`).
pub struct PendingLineAlignment {
    member_kind: PendingLineMemberKind = .Fragment,
    member_index: u32 = 0,
    bounds: InlineVerticalBounds = InlineVerticalBounds{},
    vertical_align: VerticalAlignSpec = VerticalAlignSpec{},
    baseline_shift: f32 = 0.0,
}

/// Computes the vertical offset (in Y-down coordinates relative to parent baseline) for any
/// non-line-edge `vertical-align` keyword/length/percentage.
/// 1:1 port of `inline.rs::non_edge_vertical_offset` extended with `Sub`, `Super`, `Length`, `Percent`.
pub fn computeNonEdgeVerticalOffset(
    va: VerticalAlignSpec,
    parent_strut: ResolvedFontMetrics,
    item_bounds: InlineVerticalBounds,
    own_line_height: f32,
): f32 {
    // Baseline shift is positive upward in CSS, so Y-down offset negates it.
    const shift_y: f32 = -va.resolveBaselineShift(own_line_height, parent_strut);
    const parent_text_top: f32 = -parent_strut.ascent;
    const parent_text_bottom: f32 = parent_strut.descent;
    const parent_x_height: f32 = parent_strut.x_height;

    let align_offset: f32 = 0.0;
    switch (va.kind) {
        .Baseline, .Sub, .Super, .Length, .Percent => {
            align_offset = 0.0;
        },
        .TextTop => {
            align_offset = parent_text_top - item_bounds.top;
        },
        .Middle => {
            // CSS2.1 §10.8.1: align vertical midpoint of box with parent baseline + half x-height.
            align_offset = -parent_x_height * 0.5 - (item_bounds.top + item_bounds.bottom) * 0.5;
        },
        .TextBottom => {
            align_offset = parent_text_bottom - item_bounds.bottom;
        },
        .Top, .Bottom => {
            align_offset = 0.0;
        },
    }
    return align_offset + shift_y;
}

/// Resolves deferred `vertical-align: top | bottom` subtrees against `target_metrics`,
/// expanding the line box bounds if any `top`/`bottom` subtree is taller than the
/// baseline-aligned group (1:1 port of `inline.rs::resolve_pending_alignments`).
fn ifc_resolvePendingAlignments(
    pending: []const PendingLineAlignment,
    target_anchor: LineVerticalAnchor,
    has_target_metrics: *bool,
    target_metrics: *InlineVerticalBounds,
    states: *[]LineInlineBoxState,
    frag_anchors: *[]LineVerticalAnchor,
    frag_rel_offsets: []f32,
) {
    if (pending.len == 0) return;

    const aligned: InlineVerticalBounds = if (has_target_metrics.*)
        target_metrics.*
    else
        InlineVerticalBounds.zero();

    let maximum: InlineVerticalBounds = aligned;
    for (child of pending) {
        const h: f32 = child.bounds.height();
        if (h <= maximum.height()) {
            continue;
        }
        if (child.vertical_align.kind == .Top) {
            maximum = InlineVerticalBounds{
                top: aligned.top,
                bottom: aligned.top + h,
            };
        } else if (child.vertical_align.kind == .Bottom) {
            maximum = InlineVerticalBounds{
                top: aligned.bottom - h,
                bottom: aligned.bottom,
            };
        }
    }

    for (child of pending) {
        let offset: f32 = 0.0;
        if (child.vertical_align.kind == .Top) {
            offset = maximum.top - child.bounds.top;
        } else if (child.vertical_align.kind == .Bottom) {
            offset = maximum.bottom - child.bounds.bottom;
        }
        offset -= child.baseline_shift;

        const idx: usize = @as(usize, child.member_index);
        if (child.member_kind == .SpanState) {
            if (idx < states.len) {
                states[idx].anchor = target_anchor;
                states[idx].relative_offset = offset;
            }
        } else {
            if (idx < frag_anchors.len) {
                frag_anchors[idx] = target_anchor;
                frag_rel_offsets[idx] = offset;
            }
        }

        const shifted = child.bounds.shifted(offset);
        if (has_target_metrics.*) {
            target_metrics.include(shifted);
        } else {
            target_metrics.* = shifted;
            has_target_metrics.* = true;
        }
    }
}

fn ifc_anchorGlobalOffset(anchor: LineVerticalAnchor, states: []const LineInlineBoxState): f32 {
    if (anchor.kind == .Root) return 0.0;
    const idx: usize = @as(usize, anchor.state_index);
    if (idx < states.len) {
        return states[idx].global_offset;
    }
    return 0.0;
}

/// Finds the nearest enclosing `top` or `bottom`-aligned inline box state for a nested
/// `top`/`bottom` child (`inline.rs::nearest_top_or_bottom_target`).
fn ifc_nearestTopOrBottomTarget(states: []const LineInlineBoxState, start_parent: u32): u32 {
    let cur: u32 = start_parent;
    let guard: u32 = 0;
    while (cur != IFC_NO_SPAN && guard < 256) : (guard += 1) {
        const idx: usize = @as(usize, cur);
        if (idx >= states.len) break;
        if (states[idx].vertical_align.isLineRelative()) {
            return cur;
        }
        cur = states[idx].parent_state_idx;
    }
    return IFC_NO_SPAN;
}

// ============================================================================
// 3. Inline Formatting Context Data Structures (Items, Spans, Fragments, Lines)
// ============================================================================

/// Kind of logical item in an Inline Formatting Context stream (`inline.rs`).
pub enum InlineItemKind: u8 {
    /// Shaped/measurable UTF-8 text run belonging to a DOM text node.
    TextRun = 0,
    /// Atomic inline-level box (`inline-block`, `inline-flex`, `inline-grid`, `inline-table`, replaced `<img>`).
    AtomicInline = 1,
    /// Explicit hard line break (`<br>` or preserved `\n` in `pre` / `pre-wrap` / `pre-line`).
    LineBreak = 2,
    /// Opening boundary of a non-atomic inline box (`<span>`, `<a>`, `<em>`, etc.).
    OpenInlineBox = 3,
    /// Closing boundary of a non-atomic inline box.
    CloseInlineBox = 4,
    /// Inline-level float exclusion placeholder (signals clearance or float intrusion).
    FloatExclusion = 5,
    /// Explicit tab stop item (when pre-segmented out of preserved text).
    TabStop = 6,
}

/// Inline box span descriptor recording the box-model chrome, style, vertical alignment,
/// and resolved font metrics of an inline element (`<span>`, `<a>`, `<strong>`, etc.).
pub struct InlineBoxSpan {
    dom_node: u32 = NULL_DOM_NODE,
    /// Parent span index in the `spans` slice, or `IFC_NO_SPAN` if direct child of the IFC root.
    parent_span: u32 = IFC_NO_SPAN,
    style: ParleyTextStyle = ParleyTextStyle{},
    padding: EdgeSizes = EdgeSizes{},
    border: EdgeSizes = EdgeSizes{},
    margin: EdgeSizes = EdgeSizes{},
    vertical_align: VerticalAlignSpec = VerticalAlignSpec{},
    font_metrics: ResolvedFontMetrics = ResolvedFontMetrics{},
    is_monospace: bool = false,
    tab_size: f32 = IFC_DEFAULT_TAB_SIZE,
    has_background_or_border: bool = false,
    bidi_level: u8 = 0,

    static fn new(dom_node: u32, style: ParleyTextStyle): InlineBoxSpan {
        const fm = resolveStrutMetrics(&style);
        return InlineBoxSpan{
            dom_node: dom_node,
            parent_span: IFC_NO_SPAN,
            style: style,
            padding: EdgeSizes.zero(),
            border: EdgeSizes.zero(),
            margin: EdgeSizes.zero(),
            vertical_align: VerticalAlignSpec.baseline(),
            font_metrics: fm,
            is_monospace: false,
            tab_size: if (style.tab_size_is_length) -style.tab_size else style.tab_size,
            has_background_or_border: false,
            bidi_level: if (style.direction == .Rtl) @as(u8, 1) else @as(u8, 0),
        };
    }

    /// Horizontal start chrome (`margin_left + border_left + padding_left`) applied ONLY on
    /// the first line fragment of this span (CSS2.1 §9.4.2 / CSS Box Model 3).
    fn startChromeWidth(): f32 {
        return _.margin.left + _.border.left + _.padding.left;
    }

    /// Horizontal end chrome (`padding_right + border_right + margin_right`) applied ONLY on
    /// the last line fragment of this span.
    fn endChromeWidth(): f32 {
        return _.padding.right + _.border.right + _.margin.right;
    }

    /// Visual box start inset excluding outer margin (`border_left + padding_left`).
    fn startBorderPadding(): f32 {
        return _.border.left + _.padding.left;
    }

    /// Visual box end inset excluding outer margin (`padding_right + border_right`).
    fn endBorderPadding(): f32 {
        return _.padding.right + _.border.right;
    }

    /// Vertical border + padding added around the font content area for `getClientRects`.
    fn verticalBorderPadding(): f32 {
        return _.border.top + _.padding.top + _.padding.bottom + _.border.bottom;
    }

    fn hasStartChrome(): bool {
        return _.margin.left != 0.0 || _.border.left != 0.0 || _.padding.left != 0.0;
    }

    fn hasEndChrome(): bool {
        return _.margin.right != 0.0 || _.border.right != 0.0 || _.padding.right != 0.0;
    }
}

/// Logical input item fed into `layoutInlineFormattingContext`.
pub struct InlineItem {
    kind: InlineItemKind = .TextRun,
    dom_node: u32 = NULL_DOM_NODE,
    /// Enclosing `InlineBoxSpan` index, or `IFC_NO_SPAN` if directly inside the IFC root.
    span_idx: u32 = IFC_NO_SPAN,
    /// Source UTF-8 text buffer (for `TextRun` / `TabStop`).
    text: []const u8 = "",
    /// Byte offset of this run within `text` (or source text node).
    text_start: usize = 0,
    /// Byte length of this run within `text`.
    text_len: usize = 0,
    /// Outer border-box width of an `AtomicInline` (excluding margins).
    atomic_width: f32 = 0.0,
    /// Outer border-box height of an `AtomicInline` (excluding margins).
    atomic_height: f32 = 0.0,
    /// Optional explicit baseline offset from the top of the atomic border-box (null => bottom margin edge).
    atomic_baseline: f32? = null,
    /// Margins of an `AtomicInline`.
    atomic_margin: EdgeSizes = EdgeSizes{},
    /// Item-level `vertical-align` override (primarily for `AtomicInline`).
    vertical_align: VerticalAlignSpec = VerticalAlignSpec{},
    /// Float side for `FloatExclusion` items.
    float_side: taffy.Float = .None,
    /// Float outer dimensions for `FloatExclusion`.
    float_width: f32 = 0.0,
    float_height: f32 = 0.0,
    /// Clearance requirement for `LineBreak` or `FloatExclusion` (e.g. `<br clear="both">`).
    clear: taffy.Clear = .None,
    /// Resolved UAX #9 BiDi embedding level (even = LTR, odd = RTL).
    bidi_level: u8 = 0,
    /// True if this item represents a collapsible space run.
    is_collapsible_space: bool = false,
    /// True if this `LineBreak` preserves an empty line box even with no preceding content.
    preserve_newline: bool = true,

    static fn textRun(dom_node: u32, span_idx: u32, text: []const u8): InlineItem {
        return InlineItem{
            kind: .TextRun,
            dom_node: dom_node,
            span_idx: span_idx,
            text: text,
            text_start: 0,
            text_len: text.len,
        };
    }

    static fn atomicInline(
        dom_node: u32,
        span_idx: u32,
        width: f32,
        height: f32,
        baseline: f32?,
        margin: EdgeSizes,
        va: VerticalAlignSpec,
    ): InlineItem {
        return InlineItem{
            kind: .AtomicInline,
            dom_node: dom_node,
            span_idx: span_idx,
            atomic_width: width,
            atomic_height: height,
            atomic_baseline: baseline,
            atomic_margin: margin,
            vertical_align: va,
        };
    }

    static fn lineBreak(dom_node: u32, span_idx: u32, clear: taffy.Clear): InlineItem {
        return InlineItem{
            kind: .LineBreak,
            dom_node: dom_node,
            span_idx: span_idx,
            clear: clear,
            preserve_newline: true,
        };
    }

    static fn openInlineBox(dom_node: u32, span_idx: u32): InlineItem {
        return InlineItem{
            kind: .OpenInlineBox,
            dom_node: dom_node,
            span_idx: span_idx,
        };
    }

    static fn closeInlineBox(dom_node: u32, span_idx: u32): InlineItem {
        return InlineItem{
            kind: .CloseInlineBox,
            dom_node: dom_node,
            span_idx: span_idx,
        };
    }

    static fn floatExclusion(dom_node: u32, side: taffy.Float, width: f32, height: f32, clear: taffy.Clear): InlineItem {
        return InlineItem{
            kind: .FloatExclusion,
            dom_node: dom_node,
            float_side: side,
            float_width: width,
            float_height: height,
            clear: clear,
        };
    }

    static fn tabStop(dom_node: u32, span_idx: u32): InlineItem {
        return InlineItem{
            kind: .TabStop,
            dom_node: dom_node,
            span_idx: span_idx,
            text: "\t",
            text_start: 0,
            text_len: 1,
        };
    }
}

/// Kind of visual fragment produced inside a `LineBox`.
pub enum InlineFragmentKind: u8 {
    /// Positioned text run slice (or synthetic `…` ellipsis).
    Text = 0,
    /// Positioned atomic inline box (`inline-block`, `<img>`, form control, etc.).
    Atomic = 1,
    /// Positioned inline box border/padding/background fragment for a `<span>` on one line.
    InlineBoxChrome = 2,
}

/// A single positioned visual fragment within a `LineBox`.
pub struct InlineFragment {
    kind: InlineFragmentKind = .Text,
    /// Horizontal offset relative to the IFC content box left edge.
    x: f32 = 0.0,
    /// Vertical offset relative to the IFC content box top edge.
    y: f32 = 0.0,
    width: f32 = 0.0,
    height: f32 = 0.0,
    /// Baseline Y position relative to the IFC content box top edge.
    baseline: f32 = 0.0,
    /// Fragment ascent above its baseline (used during vertical-align resolution).
    ascent: f32 = 0.0,
    /// Fragment descent below its baseline (used during vertical-align resolution).
    descent: f32 = 0.0,
    /// Source DOM node ID.
    dom_node: u32 = NULL_DOM_NODE,
    /// Enclosing `InlineBoxSpan` index, or `IFC_NO_SPAN`.
    span_idx: u32 = IFC_NO_SPAN,
    /// Source `InlineItem` index, or `IFC_NO_ITEM`.
    item_idx: u32 = IFC_NO_ITEM,
    /// Start byte offset within the source `InlineItem.text`.
    text_start: usize = 0,
    /// Byte length within the source `InlineItem.text`.
    text_len: usize = 0,
    /// True if this is the first visual fragment of its `span_idx` (or item).
    is_first_fragment: bool = true,
    /// True if this is the last visual fragment of its `span_idx` (or item).
    is_last_fragment: bool = true,
    /// Resolved UAX #9 BiDi embedding level.
    bidi_level: u8 = 0,
    /// True if this fragment is a synthetic `-webkit-line-clamp` ellipsis (`…`).
    is_ellipsis: bool = false,
    /// True if this fragment consists solely of collapsible whitespace.
    is_whitespace: bool = false,
    /// Left chrome (`margin + border + padding`) reserved on this fragment (if `InlineBoxChrome`).
    chrome_left: f32 = 0.0,
    /// Right chrome (`padding + border + margin`) reserved on this fragment (if `InlineBoxChrome`).
    chrome_right: f32 = 0.0,
    /// Effective `vertical-align` for this fragment.
    vertical_align: VerticalAlignSpec = VerticalAlignSpec{},
    /// Line index owning this fragment.
    line_index: u32 = 0,

    fn rect(): LayoutRect {
        return LayoutRect.new(_.x, _.y, _.width, _.height);
    }

    fn right(): f32 {
        return _.x + _.width;
    }

    fn bottom(): f32 {
        return _.y + _.height;
    }
}

/// Positioned CSS Line Box holding a contiguous slice of `InlineFragment`s.
pub struct LineBox {
    line_index: u32 = 0,
    /// Left edge of the line box content slot (including float left inset).
    x: f32 = 0.0,
    /// Top edge of the line box relative to the IFC content box top edge.
    y: f32 = 0.0,
    /// Used horizontal width of visible (non-trailing-collapsed) content on this line.
    width: f32 = 0.0,
    /// Final line box height after full CSS2.1 §10.8.1 vertical-align resolution.
    height: f32 = 0.0,
    /// Distance from line top (`y`) to the line's alphabetic baseline.
    ascent: f32 = 0.0,
    /// Distance from the line's alphabetic baseline to line bottom (`y + height`).
    descent: f32 = 0.0,
    /// Baseline Y offset relative to the IFC content box top (`y + ascent`).
    baseline_offset: f32 = 0.0,
    /// Index of the first `InlineFragment` belonging to this line in `IfcLayoutResult.fragments`.
    first_frag: u32 = 0,
    /// Number of `InlineFragment`s belonging to this line.
    frag_count: u32 = 0,
    /// True if this line terminated due to an explicit `<br>` or preserved newline.
    has_hard_break: bool = false,
    /// True if this line is a phantom empty line (no in-flow content and no explicit break).
    is_phantom: bool = false,
    /// True if this line was truncated by `-webkit-line-clamp`.
    is_clamped: bool = false,
    /// Left inset imposed by active left floats on this line's vertical band.
    float_left_inset: f32 = 0.0,
    /// Right inset imposed by active right floats on this line's vertical band.
    float_right_inset: f32 = 0.0,
    /// Total available slot width between left and right floats for this line.
    available_slot_width: f32 = 0.0,
    /// Width of collapsible trailing whitespace excluded from alignment width.
    trailing_ws_width: f32 = 0.0,

    fn bottom(): f32 {
        return _.y + _.height;
    }
}

/// Per-line geometry box for an inline element (`<span>`, `<a>`, etc.) used by
/// CSSOM View `Element.getClientRects()` and `getBoundingClientRect()`.
pub struct InlineClientRect {
    dom_node: u32 = NULL_DOM_NODE,
    span_idx: u32 = IFC_NO_SPAN,
    line_index: u32 = 0,
    rect: LayoutRect = LayoutRect{},
    is_first_fragment: bool = true,
    is_last_fragment: bool = true,
}

/// Complete output of `layoutInlineFormattingContext`.
pub struct IfcLayoutResult {
    total_width: f32 = 0.0,
    total_height: f32 = 0.0,
    min_content_width: f32 = 0.0,
    max_content_width: f32 = 0.0,
    first_baseline: f32 = 0.0,
    last_baseline: f32 = 0.0,
    clamped: bool = false,
    lines: std.ArrayListUnmanaged(LineBox) = .empty,
    fragments: std.ArrayListUnmanaged(InlineFragment) = .empty,
    client_rects: std.ArrayListUnmanaged(InlineClientRect) = .empty,
    allocator: std.mem.Allocator = undefined,
    has_allocator: bool = false,

    static fn empty(allocator: std.mem.Allocator): IfcLayoutResult {
        return IfcLayoutResult{
            allocator: allocator,
            has_allocator: true,
        };
    }

    fn deinit(*_) {
        if (!_.has_allocator) return;
        _.lines.deinit(_.allocator);
        _.fragments.deinit(_.allocator);
        _.client_rects.deinit(_.allocator);
        _.has_allocator = false;
    }

    fn lineCount(): u32 {
        return @as(u32, @intCast(_.lines.items.len));
    }

    fn fragmentCount(): u32 {
        return @as(u32, @intCast(_.fragments.items.len));
    }

    /// Collects all `getClientRects()` rectangles for a given `dom_node` (supports both
    /// multi-line `<span>` boxes via `client_rects` and atomic/text nodes via `fragments`).
    fn getClientRectsForNode(
        dom_node: u32,
        out_rects: *std.ArrayListUnmanaged(LayoutRect),
        allocator: std.mem.Allocator,
    )! {
        let found_span_rects: bool = false;
        for (cr of _.client_rects.items) {
            if (cr.dom_node == dom_node) {
                out_rects.append(allocator, cr.rect)?;
                found_span_rects = true;
            }
        }
        if (found_span_rects) return;

        for (frag of _.fragments.items) {
            if (frag.dom_node == dom_node && frag.kind != .InlineBoxChrome) {
                out_rects.append(allocator, frag.rect())?;
            }
        }
    }

    /// Computes the union `getBoundingClientRect()` for `dom_node` across all its line fragments.
    fn getBoundingRectForNode(dom_node: u32): LayoutRect? {
        let has_any: bool = false;
        let acc: LayoutRect = LayoutRect.zero();

        for (cr of _.client_rects.items) {
            if (cr.dom_node == dom_node) {
                if (!has_any) {
                    acc = cr.rect;
                    has_any = true;
                } else {
                    acc = acc.unionWith(cr.rect);
                }
            }
        }
        if (has_any) return acc;

        for (frag of _.fragments.items) {
            if (frag.dom_node == dom_node && frag.kind != .InlineBoxChrome) {
                const r = frag.rect();
                if (!has_any) {
                    acc = r;
                    has_any = true;
                } else {
                    acc = acc.unionWith(r);
                }
            }
        }
        return if (has_any) acc else null;
    }
}

// ============================================================================
// 4. Inline Tokenization, Float-Avoiding Line Breaking & Span Chrome Splitting
// ============================================================================

/// Internal token produced by segmenting `InlineItem`s into breakable units.
enum IfcTokenKind: u8 {
    Word = 0,
    Space = 1,
    Tab = 2,
    Atomic = 3,
    HardBreak = 4,
    OpenSpan = 5,
    CloseSpan = 6,
    ClearOnly = 7,
}

struct IfcToken {
    kind: IfcTokenKind = .Word,
    item_idx: u32 = IFC_NO_ITEM,
    dom_node: u32 = NULL_DOM_NODE,
    span_idx: u32 = IFC_NO_SPAN,
    text_start: usize = 0,
    text_len: usize = 0,
    /// Pre-measured intrinsic advance (for Tab, recomputed dynamically at current line X).
    width: f32 = 0.0,
    height: f32 = 0.0,
    ascent: f32 = 0.0,
    descent: f32 = 0.0,
    bidi_level: u8 = 0,
    vertical_align: VerticalAlignSpec = VerticalAlignSpec{},
    clear: taffy.Clear = .None,
    /// True if a line break is permitted immediately BEFORE this token.
    can_break_before: bool = false,
    /// True if this token is collapsible whitespace.
    is_collapsible: bool = false,
    /// True if this token has visible in-flow content (suppresses phantom line classification).
    contributes_content: bool = true,
}

/// Resolves the active `ParleyTextStyle` pointer for an item given its `span_idx`.
fn ifc_effectiveStyle(
    span_idx: u32,
    spans: []const InlineBoxSpan,
    container_style: *const ParleyTextStyle,
): *const ParleyTextStyle {
    if (span_idx != IFC_NO_SPAN) {
        const idx: usize = @as(usize, span_idx);
        if (idx < spans.len) {
            return &spans[idx].style;
        }
    }
    return container_style;
}

/// Resolves the effective `ResolvedFontMetrics` for an item given its `span_idx`.
fn ifc_effectiveMetrics(
    span_idx: u32,
    spans: []const InlineBoxSpan,
    root_metrics: ResolvedFontMetrics,
): ResolvedFontMetrics {
    if (span_idx != IFC_NO_SPAN) {
        const idx: usize = @as(usize, span_idx);
        if (idx < spans.len) {
            const fm = spans[idx].font_metrics;
            if (fm.line_height > 0.0 || fm.ascent > 0.0) {
                return fm;
            }
            return resolveStrutMetrics(&spans[idx].style);
        }
    }
    return root_metrics;
}

fn ifc_effectiveMonospace(span_idx: u32, spans: []const InlineBoxSpan, container_style: *const ParleyTextStyle): bool {
    if (span_idx != IFC_NO_SPAN) {
        const idx: usize = @as(usize, span_idx);
        if (idx < spans.len) return spans[idx].is_monospace;
    }
    return container_style.is_monospace;
}

fn ifc_effectiveTabSize(span_idx: u32, spans: []const InlineBoxSpan, container_style: *const ParleyTextStyle): f32 {
    if (span_idx != IFC_NO_SPAN) {
        const idx: usize = @as(usize, span_idx);
        if (idx < spans.len && spans[idx].tab_size != 0.0) return spans[idx].tab_size;
    }
    if (container_style.tab_size_is_length) return -container_style.tab_size;
    if (container_style.tab_size > 0.0) return container_style.tab_size;
    return IFC_DEFAULT_TAB_SIZE;
}

fn ifc_styleAllowsWrap(style: *const ParleyTextStyle): bool {
    return style.text_wrap_mode == .Wrap
        && style.white_space != .NoWrap
        && style.white_space != .Pre;
}

fn ifc_stylePreservesSpaces(style: *const ParleyTextStyle): bool {
    return style.white_space == .Pre
        || style.white_space == .PreWrap
        || style.white_space_collapse == .Preserve;
}

fn ifc_stylePreservesNewlines(style: *const ParleyTextStyle): bool {
    return style.white_space == .Pre
        || style.white_space == .PreWrap
        || style.white_space == .PreLine
        || style.white_space_collapse == .Preserve
        || style.white_space_collapse == .PreserveBreaks;
}

/// Segments the logical `InlineItem` stream into break-aware `IfcToken`s,
/// honoring CSS `white-space`, `word-break`, `overflow-wrap`, CJK per-ideograph breaks,
/// hyphen break-after points, tabs, and span open/close boundaries.
fn ifc_tokenizeItems(
    allocator: std.mem.Allocator,
    items: []const InlineItem,
    spans: []const InlineBoxSpan,
    container_style: *const ParleyTextStyle,
    root_metrics: ResolvedFontMetrics,
    tokens: *std.ArrayListUnmanaged(IfcToken),
)! {
    let prev_was_collapsible_space: bool = false;
    let prev_was_open_punct: bool = false;
    let item_i: usize = 0;
    while (item_i < items.len) : (item_i += 1) {
        const item = items[item_i];
        const item_idx: u32 = @as(u32, @intCast(item_i));
        const style = ifc_effectiveStyle(item.span_idx, spans, container_style);
        const metrics = ifc_effectiveMetrics(item.span_idx, spans, root_metrics);
        const is_mono = ifc_effectiveMonospace(item.span_idx, spans, container_style);
        const preserve_spaces = ifc_stylePreservesSpaces(style);
        const preserve_newlines = ifc_stylePreservesNewlines(style);
        const break_all: bool = style.word_break == .BreakAll || style.overflow_wrap == .Anywhere;
        const keep_all: bool = style.word_break == .KeepAll;

        switch (item.kind) {
            .OpenInlineBox => {
                let start_w: f32 = 0.0;
                let va = VerticalAlignSpec.baseline();
                if (item.span_idx != IFC_NO_SPAN && @as(usize, item.span_idx) < spans.len) {
                    start_w = spans[@as(usize, item.span_idx)].startChromeWidth();
                    va = spans[@as(usize, item.span_idx)].vertical_align;
                }
                tokens.append(allocator, IfcToken{
                    kind: .OpenSpan,
                    item_idx: item_idx,
                    dom_node: item.dom_node,
                    span_idx: item.span_idx,
                    width: start_w,
                    height: metrics.strutHeight(),
                    ascent: metrics.line_ascent,
                    descent: metrics.line_descent,
                    bidi_level: item.bidi_level,
                    vertical_align: va,
                    can_break_before: false,
                    is_collapsible: false,
                    contributes_content: start_w > 0.0,
                })?;
            },
            .CloseInlineBox => {
                let end_w: f32 = 0.0;
                let va = VerticalAlignSpec.baseline();
                if (item.span_idx != IFC_NO_SPAN && @as(usize, item.span_idx) < spans.len) {
                    end_w = spans[@as(usize, item.span_idx)].endChromeWidth();
                    va = spans[@as(usize, item.span_idx)].vertical_align;
                }
                tokens.append(allocator, IfcToken{
                    kind: .CloseSpan,
                    item_idx: item_idx,
                    dom_node: item.dom_node,
                    span_idx: item.span_idx,
                    width: end_w,
                    height: metrics.strutHeight(),
                    ascent: metrics.line_ascent,
                    descent: metrics.line_descent,
                    bidi_level: item.bidi_level,
                    vertical_align: va,
                    can_break_before: false,
                    is_collapsible: false,
                    contributes_content: end_w > 0.0,
                })?;
            },
            .LineBreak => {
                prev_was_collapsible_space = false;
                tokens.append(allocator, IfcToken{
                    kind: .HardBreak,
                    item_idx: item_idx,
                    dom_node: item.dom_node,
                    span_idx: item.span_idx,
                    width: 0.0,
                    height: metrics.strutHeight(),
                    ascent: metrics.line_ascent,
                    descent: metrics.line_descent,
                    bidi_level: item.bidi_level,
                    clear: item.clear,
                    can_break_before: false,
                    is_collapsible: false,
                    contributes_content: false,
                })?;
            },
            .FloatExclusion => {
                if (item.clear != .None) {
                    tokens.append(allocator, IfcToken{
                        kind: .ClearOnly,
                        item_idx: item_idx,
                        dom_node: item.dom_node,
                        span_idx: item.span_idx,
                        clear: item.clear,
                        can_break_before: false,
                        is_collapsible: false,
                        contributes_content: false,
                    })?;
                }
            },
            .TabStop => {
                prev_was_collapsible_space = false;
                const sp_w = measureCodepointAdvance(' ', style, is_mono);
                tokens.append(allocator, IfcToken{
                    kind: .Tab,
                    item_idx: item_idx,
                    dom_node: item.dom_node,
                    span_idx: item.span_idx,
                    text_start: item.text_start,
                    text_len: item.text_len,
                    width: sp_w,
                    height: metrics.strutHeight(),
                    ascent: metrics.line_ascent,
                    descent: metrics.line_descent,
                    bidi_level: item.bidi_level,
                    can_break_before: true,
                    is_collapsible: !preserve_spaces,
                    contributes_content: preserve_spaces,
                })?;
            },
            .AtomicInline => {
                prev_was_collapsible_space = false;
                const total_w: f32 = ifc_maxF32(0.0, item.atomic_width + item.atomic_margin.horizontal());
                const total_h: f32 = ifc_maxF32(0.0, item.atomic_height + item.atomic_margin.vertical());
                // CSS2.1 §10.8.1: baseline of an inline-block/replaced element without an
                // explicit baseline is its bottom margin edge (`ascent = total_h, descent = 0`).
                let asc: f32 = total_h;
                let dsc: f32 = 0.0;
                if (bl := item.atomic_baseline) {
                    asc = item.atomic_margin.top + bl;
                    dsc = total_h - asc;
                }
                tokens.append(allocator, IfcToken{
                    kind: .Atomic,
                    item_idx: item_idx,
                    dom_node: item.dom_node,
                    span_idx: item.span_idx,
                    width: total_w,
                    height: total_h,
                    ascent: asc,
                    descent: dsc,
                    bidi_level: item.bidi_level,
                    vertical_align: item.vertical_align,
                    can_break_before: true,
                    is_collapsible: false,
                    contributes_content: true,
                })?;
            },
            .TextRun => {
                const start_off: usize = if (item.text_start <= item.text.len) item.text_start else item.text.len;
                const end_off: usize = if (start_off + item.text_len <= item.text.len)
                    start_off + item.text_len
                else
                    item.text.len;
                const slice: []const u8 = item.text[start_off..end_off];
                let pos: usize = 0;

                while (pos < slice.len) {
                    const step = ifc_decodeUtf8(slice, pos);
                    if (step.len == 0) break;
                    const cp = step.code;
                    const cls = classifyCodepoint(cp);

                    // Handle newlines according to `white-space`.
                    if (cls == .Newline) {
                        let adv_bytes: usize = step.len;
                        if (cp == '\r' && pos + 1 < slice.len && slice[pos + 1] == '\n') {
                            adv_bytes = 2;
                        }
                        if (preserve_newlines) {
                            prev_was_collapsible_space = false;
                            tokens.append(allocator, IfcToken{
                                kind: .HardBreak,
                                item_idx: item_idx,
                                dom_node: item.dom_node,
                                span_idx: item.span_idx,
                                text_start: start_off + pos,
                                text_len: adv_bytes,
                                width: 0.0,
                                height: metrics.strutHeight(),
                                ascent: metrics.line_ascent,
                                descent: metrics.line_descent,
                                bidi_level: item.bidi_level,
                                can_break_before: false,
                                is_collapsible: false,
                                contributes_content: false,
                            })?;
                        } else {
                            // Collapse newline into a single collapsible space.
                            if (!prev_was_collapsible_space) {
                                prev_was_collapsible_space = true;
                                const sp_w = measureCodepointAdvance(' ', style, is_mono);
                                tokens.append(allocator, IfcToken{
                                    kind: .Space,
                                    item_idx: item_idx,
                                    dom_node: item.dom_node,
                                    span_idx: item.span_idx,
                                    text_start: start_off + pos,
                                    text_len: adv_bytes,
                                    width: sp_w,
                                    height: metrics.strutHeight(),
                                    ascent: metrics.line_ascent,
                                    descent: metrics.line_descent,
                                    bidi_level: item.bidi_level,
                                    can_break_before: true,
                                    is_collapsible: true,
                                    contributes_content: false,
                                })?;
                            }
                        }
                        pos += adv_bytes;
                        continue;
                    }

                    // Handle tab characters.
                    if (cls == .Tab) {
                        if (preserve_spaces) {
                            prev_was_collapsible_space = false;
                            const sp_w = measureCodepointAdvance(' ', style, is_mono);
                            tokens.append(allocator, IfcToken{
                                kind: .Tab,
                                item_idx: item_idx,
                                dom_node: item.dom_node,
                                span_idx: item.span_idx,
                                text_start: start_off + pos,
                                text_len: step.len,
                                width: sp_w,
                                height: metrics.strutHeight(),
                                ascent: metrics.line_ascent,
                                descent: metrics.line_descent,
                                bidi_level: item.bidi_level,
                                can_break_before: true,
                                is_collapsible: false,
                                contributes_content: true,
                            })?;
                        } else {
                            if (!prev_was_collapsible_space) {
                                prev_was_collapsible_space = true;
                                const sp_w = measureCodepointAdvance(' ', style, is_mono);
                                tokens.append(allocator, IfcToken{
                                    kind: .Space,
                                    item_idx: item_idx,
                                    dom_node: item.dom_node,
                                    span_idx: item.span_idx,
                                    text_start: start_off + pos,
                                    text_len: step.len,
                                    width: sp_w,
                                    height: metrics.strutHeight(),
                                    ascent: metrics.line_ascent,
                                    descent: metrics.line_descent,
                                    bidi_level: item.bidi_level,
                                    can_break_before: true,
                                    is_collapsible: true,
                                    contributes_content: false,
                                })?;
                            }
                        }
                        pos += step.len;
                        continue;
                    }

                    // Handle ASCII / Unicode spaces.
                    if (cls == .Space) {
                        if (preserve_spaces) {
                            prev_was_collapsible_space = false;
                            const sp_w = measureCodepointAdvance(cp, style, is_mono);
                            tokens.append(allocator, IfcToken{
                                kind: .Space,
                                item_idx: item_idx,
                                dom_node: item.dom_node,
                                span_idx: item.span_idx,
                                text_start: start_off + pos,
                                text_len: step.len,
                                width: sp_w,
                                height: metrics.strutHeight(),
                                ascent: metrics.line_ascent,
                                descent: metrics.line_descent,
                                bidi_level: item.bidi_level,
                                can_break_before: true,
                                is_collapsible: false,
                                contributes_content: true,
                            })?;
                        } else {
                            if (!prev_was_collapsible_space) {
                                prev_was_collapsible_space = true;
                                const sp_w = measureCodepointAdvance(' ', style, is_mono);
                                tokens.append(allocator, IfcToken{
                                    kind: .Space,
                                    item_idx: item_idx,
                                    dom_node: item.dom_node,
                                    span_idx: item.span_idx,
                                    text_start: start_off + pos,
                                    text_len: step.len,
                                    width: sp_w,
                                    height: metrics.strutHeight(),
                                    ascent: metrics.line_ascent,
                                    descent: metrics.line_descent,
                                    bidi_level: item.bidi_level,
                                    can_break_before: true,
                                    is_collapsible: true,
                                    contributes_content: false,
                                })?;
                            }
                        }
                        pos += step.len;
                        continue;
                    }

                    // Non-space character: accumulate a word / ideograph / emoji cluster.
                    prev_was_collapsible_space = false;
                    const run_start: usize = pos;
                    let run_w: f32 = 0.0;
                    let run_metrics: ResolvedFontMetrics = metrics;
                    const no_break_cl = ifc_isClosingPunctNoBreakBefore(cp);
                    let can_break_before_this: bool = (cls == .Cjk && !keep_all && !no_break_cl && !prev_was_open_punct) || cls == .Emoji || break_all;
                    prev_was_open_punct = ifc_isOpeningPunctNoBreakAfter(cp);

                    // Single-character breakable token for CJK (unless `keep-all`), Emoji, or `break-all`.
                    if ((cls == .Cjk && !keep_all) || cls == .Emoji || break_all) {
                        run_w = measureCodepointAdvance(cp, style, is_mono);
                        pos += step.len;
                        // Attach any trailing combining marks / variation selectors / ZWJ sequences.
                        while (pos < slice.len) {
                            const next_step = ifc_decodeUtf8(slice, pos);
                            if (next_step.len == 0) break;
                            const next_cls = classifyCodepoint(next_step.code);
                            if (next_cls == .CombiningMark || next_step.code == 0x200D) {
                                pos += next_step.len;
                                // If ZWJ, also consume the joined emoji codepoint.
                                if (next_step.code == 0x200D && pos < slice.len) {
                                    const joined = ifc_decodeUtf8(slice, pos);
                                    if (joined.len > 0) pos += joined.len;
                                }
                            } else {
                                break;
                            }
                        }
                        if (cls == .Cjk) {
                            const cjk_m = FontFallbackEntry.cjkFallback().resolveMetrics(metrics.font_size);
                            run_metrics = run_metrics.unionWithFallback(cjk_m);
                        } else if (cls == .Emoji) {
                            const emo_m = FontFallbackEntry.emojiFallback().resolveMetrics(metrics.font_size);
                            run_metrics = run_metrics.unionWithFallback(emo_m);
                        }
                    } else {
                        // Accumulate Latin/general word up to whitespace, CJK, Emoji, or hyphen break.
                        while (pos < slice.len) {
                            const cur_step = ifc_decodeUtf8(slice, pos);
                            if (cur_step.len == 0) break;
                            const cur_cls = classifyCodepoint(cur_step.code);
                            if (cur_cls == .Space || cur_cls == .Tab || cur_cls == .Newline) {
                                break;
                            }
                            if (pos > run_start && ((cur_cls == .Cjk && !keep_all) || cur_cls == .Emoji)) {
                                break;
                            }
                            run_w += measureCodepointAdvance(cur_step.code, style, is_mono);
                            pos += cur_step.len;
                            // Allow breaking immediately AFTER hyphen/slash punctuation (UAX #14 BA).
                            if (cur_cls == .PunctuationBreakAfter) {
                                break;
                            }
                        }
                    }

                    tokens.append(allocator, IfcToken{
                        kind: .Word,
                        item_idx: item_idx,
                        dom_node: item.dom_node,
                        span_idx: item.span_idx,
                        text_start: start_off + run_start,
                        text_len: pos - run_start,
                        width: run_w,
                        height: run_metrics.strutHeight(),
                        ascent: run_metrics.line_ascent,
                        descent: run_metrics.line_descent,
                        bidi_level: item.bidi_level,
                        can_break_before: can_break_before_this,
                        is_collapsible: false,
                        contributes_content: true,
                    })?;
                }
            },
        }
    }
}

/// Active float slot queried from `taffy.FloatContext` for the current line box.
struct IfcFloatSlot {
    segment_id: usize? = null,
    x: f32 = 0.0,
    y: f32 = 0.0,
    width: f32 = 0.0,
    left_inset: f32 = 0.0,
    right_inset: f32 = 0.0,
    has_float_intrusion: bool = false,
}

/// Queries `taffy.FloatContext.findContentSlot` for a line band at `cursor_y` with height `line_h`.
fn ifc_queryFloatSlot(
    float_ctx: (*const taffy.FloatContext)?,
    cursor_y: f32,
    line_h: f32,
    available_width: f32,
    clear: taffy.Clear,
    after_seg: usize?,
): IfcFloatSlot {
    const safe_avail: f32 = if (std.math.isFinite(available_width) && available_width >= 0.0)
        available_width
    else
        1.0e9;
    const safe_h: f32 = if (line_h > 0.0) line_h else 1.0;

    if (fc := float_ctx) {
        const cb_insets = taffy.FloatInsets.zero();
        const slot = fc.findContentSlot(cursor_y, safe_h, cb_insets, clear, after_seg);
        const slot_w: f32 = ifc_maxF32(0.0, ifc_minF32(slot.width, safe_avail));
        const left_in: f32 = ifc_maxF32(0.0, slot.x);
        const right_in: f32 = ifc_maxF32(0.0, safe_avail - left_in - slot_w);
        const intruded: bool = (left_in > IFC_FIT_TOLERANCE) || (right_in > IFC_FIT_TOLERANCE) || (slot.segment_id != null);
        return IfcFloatSlot{
            segment_id: slot.segment_id,
            x: left_in,
            y: ifc_maxF32(cursor_y, slot.y),
            width: slot_w,
            left_inset: left_in,
            right_inset: right_in,
            has_float_intrusion: intruded,
        };
    }

    return IfcFloatSlot{
        segment_id: null,
        x: 0.0,
        y: cursor_y,
        width: safe_avail,
        left_inset: 0.0,
        right_inset: 0.0,
        has_float_intrusion: false,
    };
}

/// Computes the unbreakable minimum width of the leading token cluster starting at `start_idx`
/// (including any immediately attached `OpenSpan` chrome and non-breakable continuation words)
/// so CSS2.1 §9.5 float-avoidance knows whether the first word fits beside active floats.
fn ifc_leadingUnbreakableWidth(
    tokens: []const IfcToken,
    start_idx: usize,
    spans: []const InlineBoxSpan,
    container_style: *const ParleyTextStyle,
): f32 {
    let idx: usize = start_idx;
    let width: f32 = 0.0;
    let saw_content: bool = false;

    while (idx < tokens.len) : (idx += 1) {
        const tok = tokens[idx];
        if (tok.kind == .HardBreak || tok.kind == .ClearOnly) break;
        if (tok.kind == .Space || tok.kind == .Tab) {
            if (!saw_content && tok.is_collapsible) {
                // Leading collapsible space at line start will be collapsed away.
                continue;
            }
            if (saw_content) break;
            width += tok.width;
            saw_content = true;
            break;
        }
        if (tok.kind == .OpenSpan) {
            width += tok.width;
            continue;
        }
        if (tok.kind == .CloseSpan) {
            width += tok.width;
            if (saw_content) {
                if (idx + 1 < tokens.len) {
                    const nxt = tokens[idx + 1];
                    if (nxt.kind == .Space || nxt.kind == .Tab || nxt.kind == .HardBreak || nxt.can_break_before) {
                        break;
                    }
                    continue;
                }
                break;
            }
            continue;
        }
        if (saw_content && tok.can_break_before) {
            break;
        }
        const style = ifc_effectiveStyle(tok.span_idx, spans, container_style);
        if (saw_content && !ifc_styleAllowsWrap(style)) {
            width += tok.width;
            continue;
        }
        width += tok.width;
        saw_content = true;
        if (tok.kind == .Atomic) {
            // Check if immediately followed by closing span chrome.
            if (idx + 1 < tokens.len && tokens[idx + 1].kind == .CloseSpan) {
                width += tokens[idx + 1].width;
            }
            break;
        }
        // If next token is a breakable word or space, stop here.
        if (idx + 1 < tokens.len) {
            const nxt = tokens[idx + 1];
            if (nxt.kind == .Space || nxt.kind == .Tab || nxt.kind == .HardBreak || nxt.can_break_before) {
                break;
            }
        }
    }
    return width;
}

/// Tracks open inline `<span>` boxes on a single line so we can emit `InlineBoxChrome`
/// fragments and `InlineClientRect`s with exact first-line / middle-line / last-line borders.
struct IfcActiveSpanTrack {
    span_idx: u32 = IFC_NO_SPAN,
    dom_node: u32 = NULL_DOM_NODE,
    opened_on_this_line: bool = false,
    closed_on_this_line: bool = false,
    line_start_x: f32 = 0.0,
    line_end_x: f32 = 0.0,
    has_geometry: bool = false,
}

/// Emits `InlineFragmentKind.InlineBoxChrome` and `InlineClientRect` entries for every
/// active `<span>` present on `line`, applying left chrome ONLY on the first fragment
/// and right chrome ONLY on the last fragment (CSS2.1 §9.4.2).
fn ifc_emitLineSpanChromeAndClientRects(
    allocator: std.mem.Allocator,
    line: *LineBox,
    spans: []const InlineBoxSpan,
    active_spans: []const IfcActiveSpanTrack,
    fragments: *std.ArrayListUnmanaged(InlineFragment),
    client_rects: *std.ArrayListUnmanaged(InlineClientRect),
    root_metrics: ResolvedFontMetrics,
)! {
    const line_y: f32 = line.y;
    const line_baseline: f32 = line.baseline_offset;

    for (track of active_spans) {
        if (track.span_idx == IFC_NO_SPAN) continue;
        const s_idx: usize = @as(usize, track.span_idx);
        if (s_idx >= spans.len) continue;
        const sp = spans[s_idx];

        const is_first: bool = track.opened_on_this_line;
        const is_last: bool = track.closed_on_this_line;
        const left_chrome: f32 = if (is_first) sp.startChromeWidth() else 0.0;
        const right_chrome: f32 = if (is_last) sp.endChromeWidth() else 0.0;
        const left_margin: f32 = if (is_first) sp.margin.left else 0.0;
        const right_margin: f32 = if (is_last) sp.margin.right else 0.0;

        // Determine horizontal extent of the span's fragments on this line.
        let min_x: f32 = track.line_start_x;
        let max_x: f32 = track.line_end_x;
        let found_child: bool = false;
        const frag_start: usize = @as(usize, line.first_frag);
        const frag_end: usize = frag_start + @as(usize, line.frag_count);
        let fi: usize = frag_start;
        while (fi < frag_end && fi < fragments.items.len) : (fi += 1) {
            const f = fragments.items[fi];
            if (f.kind == .InlineBoxChrome) continue;
            if (ifc_spanIsAncestorOrSelf(f.span_idx, track.span_idx, spans)) {
                if (!found_child) {
                    min_x = f.x;
                    max_x = f.x + f.width;
                    found_child = true;
                } else {
                    min_x = ifc_minF32(min_x, f.x);
                    max_x = ifc_maxF32(max_x, f.x + f.width);
                }
            }
        }

        // Border-box X excludes outer margin on first/last fragments.
        const box_x: f32 = if (found_child)
            (min_x - (if (is_first) sp.startBorderPadding() else 0.0))
        else
            (track.line_start_x + left_margin);
        const box_right: f32 = if (found_child)
            (max_x + (if (is_last) sp.endBorderPadding() else 0.0))
        else
            ifc_maxF32(box_x, track.line_end_x - right_margin);
        const box_w: f32 = ifc_maxF32(0.0, box_right - box_x);

        const fm = ifc_effectiveMetrics(track.span_idx, spans, root_metrics);
        const box_top: f32 = line_baseline - fm.ascent - sp.padding.top - sp.border.top;
        const box_h: f32 = ifc_maxF32(0.0, fm.textBoxHeight() + sp.verticalBorderPadding());

        // Emit `InlineClientRect` for CSSOM View `getClientRects()`.
        client_rects.append(allocator, InlineClientRect{
            dom_node: sp.dom_node,
            span_idx: track.span_idx,
            line_index: line.line_index,
            rect: LayoutRect.new(box_x, box_top, box_w, box_h),
            is_first_fragment: is_first,
            is_last_fragment: is_last,
        })?;

        // Emit `InlineBoxChrome` fragment when the span has visual chrome or box decoration.
        if (sp.has_background_or_border || left_chrome > 0.0 || right_chrome > 0.0) {
            fragments.append(allocator, InlineFragment{
                kind: .InlineBoxChrome,
                x: box_x,
                y: box_top,
                width: box_w,
                height: box_h,
                baseline: line_baseline,
                ascent: fm.ascent + sp.padding.top + sp.border.top,
                descent: fm.descent + sp.padding.bottom + sp.border.bottom,
                dom_node: sp.dom_node,
                span_idx: track.span_idx,
                item_idx: IFC_NO_ITEM,
                text_start: 0,
                text_len: 0,
                is_first_fragment: is_first,
                is_last_fragment: is_last,
                bidi_level: sp.bidi_level,
                is_ellipsis: false,
                is_whitespace: false,
                chrome_left: left_chrome,
                chrome_right: right_chrome,
                vertical_align: sp.vertical_align,
                line_index: line.line_index,
            })?;
            line.frag_count += 1;
        }
    }
    * = line_y;
}

/// Returns true if `candidate_span` equals `target_span` or has `target_span` as an ancestor.
fn ifc_spanIsAncestorOrSelf(
    candidate_span: u32,
    target_span: u32,
    spans: []const InlineBoxSpan,
): bool {
    let cur: u32 = candidate_span;
    let guard: u32 = 0;
    while (cur != IFC_NO_SPAN && guard < 128) : (guard += 1) {
        if (cur == target_span) return true;
        const idx: usize = @as(usize, cur);
        if (idx >= spans.len) break;
        cur = spans[idx].parent_span;
    }
    return false;
}

/// Applies the full 2-pass CSS2.1 §10.8.1 vertical-align solver to a single `LineBox`
/// and writes final `y`, `baseline`, `height`, `ascent`, `descent`, and `baseline_offset`
/// back to both the `LineBox` and every `InlineFragment` on that line.
fn ifc_solveLineVerticalAlignment(
    allocator: std.mem.Allocator,
    line: *LineBox,
    fragments: *[]InlineFragment,
    spans: []const InlineBoxSpan,
    root_metrics: ResolvedFontMetrics,
)! {
    const start_i: usize = @as(usize, line.first_frag);
    const count: usize = @as(usize, line.frag_count);
    const end_i: usize = if (start_i + count <= fragments.len) start_i + count else fragments.len;
    const line_frags: []InlineFragment = fragments[start_i..end_i];

    // Phantom empty line without hard break collapses to zero height (CSS2.1 §9.4.2).
    if (line.is_phantom && !line.has_hard_break && line_frags.len == 0) {
        line.ascent = 0.0;
        line.descent = 0.0;
        line.height = 0.0;
        line.baseline_offset = line.y;
        return;
    }

    // Build per-line `LineInlineBoxState` table for all spans referenced on this line.
    let states = std.ArrayListUnmanaged(LineInlineBoxState).empty;
    defer states.deinit(allocator);

    for (frag of line_frags) {
        if (frag.kind == .InlineBoxChrome) continue;
        let cur: u32 = frag.span_idx;
        let guard: u32 = 0;
        while (cur != IFC_NO_SPAN && guard < 128) : (guard += 1) {
            const s_idx: usize = @as(usize, cur);
            if (s_idx >= spans.len) break;
            if (ifc_findStateIndex(states.items, cur) == IFC_NO_SPAN) {
                const sp = spans[s_idx];
                const fm = ifc_effectiveMetrics(cur, spans, root_metrics);
                states.append(allocator, LineInlineBoxState{
                    span_idx: cur,
                    parent_state_idx: IFC_NO_SPAN,
                    depth: ifc_computeSpanDepth(cur, spans),
                    vertical_align: sp.vertical_align,
                    strut: fm,
                    has_strut_content: true,
                    has_line_contribution: false,
                    line_contribution: InlineVerticalBounds.zero(),
                    anchor: LineVerticalAnchor.root(),
                    relative_offset: 0.0,
                    global_offset: 0.0,
                })?;
            }
            cur = spans[s_idx].parent_span;
        }
    }

    // Resolve `parent_state_idx` links between `LineInlineBoxState` entries.
    let si: usize = 0;
    while (si < states.items.len) : (si += 1) {
        const sp_idx: usize = @as(usize, states.items[si].span_idx);
        if (sp_idx < spans.len) {
            const p_span = spans[sp_idx].parent_span;
            if (p_span != IFC_NO_SPAN) {
                states.items[si].parent_state_idx = ifc_findStateIndex(states.items, p_span);
            }
        }
    }

    // Allocate per-fragment anchor & relative offset scratch arrays.
    let frag_anchors = std.ArrayListUnmanaged(LineVerticalAnchor).empty;
    defer frag_anchors.deinit(allocator);
    let frag_rel_offsets = std.ArrayListUnmanaged(f32).empty;
    defer frag_rel_offsets.deinit(allocator);
    let frag_bounds = std.ArrayListUnmanaged(InlineVerticalBounds).empty;
    defer frag_bounds.deinit(allocator);

    let fi: usize = 0;
    while (fi < line_frags.len) : (fi += 1) {
        const f = line_frags[fi];
        frag_anchors.append(allocator, LineVerticalAnchor.root())?;
        frag_rel_offsets.append(allocator, 0.0)?;
        frag_bounds.append(allocator, InlineVerticalBounds.fromAscentDescent(f.ascent, f.descent))?;
    }

    // Root strut always participates in standards-mode line box height (CSS2.1 §10.8.1).
    let has_root_bounds: bool = true;
    let root_bounds: InlineVerticalBounds = InlineVerticalBounds.fromStrut(root_metrics);

    let root_pending = std.ArrayListUnmanaged(PendingLineAlignment).empty;
    defer root_pending.deinit(allocator);

    // Pass 1A: Place each fragment relative to its immediate parent span (or root) and
    // accumulate baseline-aligned vertical bounds; defer `top`/`bottom` fragments.
    fi = 0;
    while (fi < line_frags.len) : (fi += 1) {
        const f = line_frags[fi];
        if (f.kind == .InlineBoxChrome) continue;

        const parent_state: u32 = if (f.span_idx != IFC_NO_SPAN)
            ifc_findStateIndex(states.items, f.span_idx)
        else
            IFC_NO_SPAN;
        const parent_strut: ResolvedFontMetrics = if (parent_state != IFC_NO_SPAN)
            states.items[@as(usize, parent_state)].strut
        else
            root_metrics;
        const parent_anchor: LineVerticalAnchor = if (parent_state != IFC_NO_SPAN)
            LineVerticalAnchor.spanState(parent_state)
        else
            LineVerticalAnchor.root();

        const b = frag_bounds.items[fi];
        const va = f.vertical_align;
        const own_lh: f32 = if (f.height > 0.0) f.height else parent_strut.line_height;

        if (va.isLineRelative()) {
            // Defer `top` / `bottom` atomic inline to pass 2.
            root_pending.append(allocator, PendingLineAlignment{
                member_kind: .Fragment,
                member_index: @as(u32, @intCast(fi)),
                bounds: b,
                vertical_align: va,
                baseline_shift: 0.0,
            })?;
        } else {
            const rel_y: f32 = computeNonEdgeVerticalOffset(va, parent_strut, b, own_lh);
            frag_anchors.items[fi] = parent_anchor;
            frag_rel_offsets.items[fi] = rel_y;
            const shifted = b.shifted(rel_y);
            if (parent_state != IFC_NO_SPAN) {
                const ps: usize = @as(usize, parent_state);
                if (states.items[ps].has_line_contribution) {
                    states.items[ps].line_contribution.include(shifted);
                } else {
                    states.items[ps].line_contribution = shifted;
                    states.items[ps].has_line_contribution = true;
                }
            } else {
                root_bounds.include(shifted);
            }
        }
    }

    // Pass 1B: Fold `LineInlineBoxState` entries bottom-up (deepest depth first) so
    // nested `<span>` subtrees propagate their combined bounds to their parents.
    let max_depth: u32 = 0;
    for (st of states.items) {
        if (st.depth > max_depth) max_depth = st.depth;
    }

    let d: i32 = @as(i32, @intCast(max_depth));
    while (d >= 0) : (d -= 1) {
        const cur_depth: u32 = @as(u32, @intCast(d));
        si = 0;
        while (si < states.items.len) : (si += 1) {
            if (states.items[si].depth != cur_depth) continue;

            // Include the span's own strut into its contribution.
            if (states.items[si].has_strut_content) {
                const strut_b = InlineVerticalBounds.fromStrut(states.items[si].strut);
                if (states.items[si].has_line_contribution) {
                    states.items[si].line_contribution.include(strut_b);
                } else {
                    states.items[si].line_contribution = strut_b;
                    states.items[si].has_line_contribution = true;
                }
            }

            if (!states.items[si].has_line_contribution) continue;
            const state_bounds = states.items[si].line_contribution;
            const va = states.items[si].vertical_align;
            const p_state = states.items[si].parent_state_idx;

            if (va.isLineRelative()) {
                // Check if enclosed by an outer `top`/`bottom` span; otherwise defer to root.
                const tb_target = ifc_nearestTopOrBottomTarget(states.items, p_state);
                if (tb_target == IFC_NO_SPAN) {
                    root_pending.append(allocator, PendingLineAlignment{
                        member_kind: .SpanState,
                        member_index: @as(u32, @intCast(si)),
                        bounds: state_bounds,
                        vertical_align: va,
                        baseline_shift: 0.0,
                    })?;
                } else {
                    // Resolve immediately against the enclosing top/bottom subtree.
                    const t_idx: usize = @as(usize, tb_target);
                    let single_arr: [1]PendingLineAlignment = [PendingLineAlignment{
                        member_kind: .SpanState,
                        member_index: @as(u32, @intCast(si)),
                        bounds: state_bounds,
                        vertical_align: va,
                        baseline_shift: 0.0,
                    }];
                    ifc_resolvePendingAlignments(
                        single_arr[0..1],
                        LineVerticalAnchor.spanState(tb_target),
                        &states.items[t_idx].has_line_contribution,
                        &states.items[t_idx].line_contribution,
                        states.items,
                        frag_anchors.items,
                        frag_rel_offsets.items,
                    );
                }
            } else {
                const parent_strut: ResolvedFontMetrics = if (p_state != IFC_NO_SPAN)
                    states.items[@as(usize, p_state)].strut
                else
                    root_metrics;
                const parent_anchor: LineVerticalAnchor = if (p_state != IFC_NO_SPAN)
                    LineVerticalAnchor.spanState(p_state)
                else
                    LineVerticalAnchor.root();
                const rel_y: f32 = computeNonEdgeVerticalOffset(
                    va,
                    parent_strut,
                    state_bounds,
                    states.items[si].strut.line_height,
                );
                states.items[si].anchor = parent_anchor;
                states.items[si].relative_offset = rel_y;

                const shifted = state_bounds.shifted(rel_y);
                if (p_state != IFC_NO_SPAN) {
                    const ps: usize = @as(usize, p_state);
                    if (states.items[ps].has_line_contribution) {
                        states.items[ps].line_contribution.include(shifted);
                    } else {
                        states.items[ps].line_contribution = shifted;
                        states.items[ps].has_line_contribution = true;
                    }
                } else {
                    root_bounds.include(shifted);
                }
            }
        }
    }

    // Pass 2: Resolve all root-level deferred `top` / `bottom` alignments, expanding
    // `root_bounds` if any `top`/`bottom` subtree exceeds the baseline-aligned group height.
    ifc_resolvePendingAlignments(
        root_pending.items,
        LineVerticalAnchor.root(),
        &has_root_bounds,
        &root_bounds,
        states.items,
        frag_anchors.items,
        frag_rel_offsets.items,
    );

    // Pass 3: Propagate `global_offset` top-down (shallowest depth first) from root -> spans.
    let td: u32 = 0;
    while (td <= max_depth) : (td += 1) {
        si = 0;
        while (si < states.items.len) : (si += 1) {
            if (states.items[si].depth != td) continue;
            const anchor_off = ifc_anchorGlobalOffset(states.items[si].anchor, states.items);
            states.items[si].global_offset = anchor_off + states.items[si].relative_offset;
        }
    }

    // Finalize `LineBox` vertical metrics (`ascent = -root_bounds.top`, `descent = root_bounds.bottom`).
    const final_ascent: f32 = ifc_maxF32(0.0, -root_bounds.top);
    const final_descent: f32 = ifc_maxF32(0.0, root_bounds.bottom);
    const final_height: f32 = ifc_maxF32(0.0, root_bounds.height());
    const baseline_y: f32 = line.y + final_ascent;

    line.ascent = final_ascent;
    line.descent = final_descent;
    line.height = final_height;
    line.baseline_offset = baseline_y;

    // Pass 4: Write exact `y` and `baseline` back into every fragment on this line.
    fi = 0;
    while (fi < line_frags.len) : (fi += 1) {
        if (line_frags[fi].kind == .InlineBoxChrome) continue;
        const anchor_off = ifc_anchorGlobalOffset(frag_anchors.items[fi], states.items);
        const total_off: f32 = anchor_off + frag_rel_offsets.items[fi];
        const frag_baseline: f32 = baseline_y + total_off;
        line_frags[fi].baseline = frag_baseline;
        line_frags[fi].y = frag_baseline - line_frags[fi].ascent;
    }
}

fn ifc_findStateIndex(states: []const LineInlineBoxState, span_idx: u32): u32 {
    let i: usize = 0;
    while (i < states.len) : (i += 1) {
        if (states[i].span_idx == span_idx) return @as(u32, @intCast(i));
    }
    return IFC_NO_SPAN;
}

fn ifc_computeSpanDepth(span_idx: u32, spans: []const InlineBoxSpan): u32 {
    let depth: u32 = 0;
    let cur: u32 = span_idx;
    let guard: u32 = 0;
    while (cur != IFC_NO_SPAN && guard < 128) : (guard += 1) {
        const idx: usize = @as(usize, cur);
        if (idx >= spans.len) break;
        const parent = spans[idx].parent_span;
        if (parent == IFC_NO_SPAN) break;
        depth += 1;
        cur = parent;
    }
    return depth;
}

// ============================================================================
// 5. Horizontal Alignment (`text-align`), Justify & BiDi Visual Reordering
// ============================================================================

/// Resolves logical `parley.Alignment` + `parley.BaseDirection` into a physical horizontal
/// alignment mode (`Left`, `Right`, `Center`, `Justify`).
enum IfcPhysicalAlign: u8 {
    Left = 0,
    Right = 1,
    Center = 2,
    Justify = 3,
}

fn ifc_resolvePhysicalAlign(
    alignment: parley.Alignment,
    direction: parley.BaseDirection,
): IfcPhysicalAlign {
    switch (alignment) {
        .Start => return if (direction == .Rtl) .Right else .Left,
        .End => return if (direction == .Rtl) .Left else .Right,
        .Left => return .Left,
        .Right => return .Right,
        .Center => return .Center,
        .Justify => return .Justify,
    }
}

/// Applies UAX #9 L2 BiDi visual level reversal to the content fragments of a single line
/// whenever any fragment on the line has `bidi_level > 0`, and recomputes visual `x` positions.
fn ifc_applyBidiReorderOnLine(
    line: *LineBox,
    fragments: *[]InlineFragment,
) {
    const start_i: usize = @as(usize, line.first_frag);
    const count: usize = @as(usize, line.frag_count);
    if (count <= 1) return;
    const end_i: usize = if (start_i + count <= fragments.len) start_i + count else fragments.len;
    let slice = fragments[start_i..end_i];

    // Scan max/min odd bidi level on this line; fast-path skip for pure LTR (max_level == 0).
    let max_level: u8 = 0;
    let min_odd_level: u8 = 255;
    for (f of slice) {
        if (f.kind == .InlineBoxChrome) continue;
        if (f.bidi_level > max_level) max_level = f.bidi_level;
        if ((f.bidi_level & 1) == 1 && f.bidi_level < min_odd_level) {
            min_odd_level = f.bidi_level;
        }
    }
    if (max_level == 0 || min_odd_level == 255) return;

    // UAX #9 Rule L2: from the highest level down to the lowest odd level, reverse any
    // contiguous sequence of fragments at or above `level`.
    let level: i32 = @as(i32, max_level);
    const stop_level: i32 = @as(i32, min_odd_level);
    while (level >= stop_level) : (level -= 1) {
        const lvl_u8: u8 = @as(u8, @intCast(level));
        let i: usize = 0;
        while (i < slice.len) {
            if (slice[i].kind == .InlineBoxChrome || slice[i].bidi_level < lvl_u8) {
                i += 1;
                continue;
            }
            const run_start: usize = i;
            while (i < slice.len && slice[i].kind != .InlineBoxChrome && slice[i].bidi_level >= lvl_u8) {
                i += 1;
            }
            const run_end: usize = i;
            if (run_end - run_start > 1) {
                let lo: usize = run_start;
                let hi: usize = run_end - 1;
                while (lo < hi) {
                    const tmp = slice[lo];
                    slice[lo] = slice[hi];
                    slice[hi] = tmp;
                    lo += 1;
                    hi -= 1;
                }
            }
        }
    }

    // Repack visual X positions from `line.x` in the reordered sequence.
    let cursor_x: f32 = line.x;
    let k: usize = 0;
    while (k < slice.len) : (k += 1) {
        if (slice[k].kind == .InlineBoxChrome) continue;
        slice[k].x = cursor_x;
        cursor_x += slice[k].width;
    }
}

/// Applies CSS `text-align` (`Start`, `End`, `Left`, `Right`, `Center`, `Justify`) to a
/// finalized `LineBox` and all its `InlineFragment`s (excluding trailing collapsible whitespace
/// from alignment width, and skipping `Justify` on last/hard-broken lines per CSS Text 3 §7.1).
fn ifc_applyHorizontalAlignment(
    line: *LineBox,
    fragments: *[]InlineFragment,
    client_rects: *[]InlineClientRect,
    container_style: *const ParleyTextStyle,
    is_last_line: bool,
) {
    const start_i: usize = @as(usize, line.first_frag);
    const count: usize = @as(usize, line.frag_count);
    const end_i: usize = if (start_i + count <= fragments.len) start_i + count else fragments.len;
    if (start_i >= end_i) return;

    const line_frags = fragments[start_i..end_i];
    const phys = ifc_resolvePhysicalAlign(container_style.text_align, container_style.direction);
    const free_space: f32 = line.available_slot_width - line.width;

    if (phys == .Justify) {
        // CSS Text 3 §7.1: `text-align: justify` does NOT justify the last line of a block
        // or a line ended by a forced hard break (`<br>` / `\n`).
        if (is_last_line || line.has_hard_break || free_space <= IFC_FIT_TOLERANCE) {
            // Fall back to `Start` alignment for the last/hard-broken line.
            if (container_style.direction == .Rtl && free_space > IFC_FIT_TOLERANCE) {
                ifc_shiftLineFragmentsX(line_frags, client_rects, line.line_index, free_space);
            }
            return;
        }

        // Count inter-word whitespace gaps (excluding trailing collapsible spaces).
        let last_visible_idx: usize = 0;
        let has_visible: bool = false;
        let i: usize = 0;
        while (i < line_frags.len) : (i += 1) {
            const f = line_frags[i];
            if (f.kind != .InlineBoxChrome && !f.is_whitespace) {
                last_visible_idx = i;
                has_visible = true;
            }
        }
        if (!has_visible) return;

        let gap_count: u32 = 0;
        i = 0;
        while (i < last_visible_idx) : (i += 1) {
            const f = line_frags[i];
            if (f.kind == .Text && f.is_whitespace) {
                gap_count += 1;
            }
        }

        if (gap_count == 0) {
            if (container_style.direction == .Rtl) {
                ifc_shiftLineFragmentsX(line_frags, client_rects, line.line_index, free_space);
            }
            return;
        }

        const extra_per_gap: f32 = free_space / @as(f32, @floatFromInt(gap_count));
        let accum_shift: f32 = 0.0;
        i = 0;
        while (i < line_frags.len) : (i += 1) {
            if (line_frags[i].kind == .InlineBoxChrome) {
                // Chrome boxes will expand/shift proportionally with the justified span.
                line_frags[i].x += accum_shift;
                continue;
            }
            line_frags[i].x += accum_shift;
            if (i < last_visible_idx && line_frags[i].kind == .Text && line_frags[i].is_whitespace) {
                line_frags[i].width += extra_per_gap;
                accum_shift += extra_per_gap;
            }
        }
        line.width += free_space;
        // Update client_rects on this line to track stretched span bounds.
        ifc_refreshLineClientRectsFromFragments(line, line_frags, client_rects);
        return;
    }

    let shift_x: f32 = 0.0;
    if (phys == .Right) {
        if (free_space > 0.0) shift_x = free_space;
    } else if (phys == .Center) {
        if (free_space > 0.0) shift_x = free_space * 0.5;
    }

    if (ifc_absF32(shift_x) > 0.0001) {
        ifc_shiftLineFragmentsX(line_frags, client_rects, line.line_index, shift_x);
    }
}

fn ifc_shiftLineFragmentsX(
    line_frags: *[]InlineFragment,
    client_rects: *[]InlineClientRect,
    line_index: u32,
    delta_x: f32,
) {
    let i: usize = 0;
    while (i < line_frags.len) : (i += 1) {
        line_frags[i].x += delta_x;
    }
    let ci: usize = 0;
    while (ci < client_rects.len) : (ci += 1) {
        if (client_rects[ci].line_index == line_index) {
            client_rects[ci].rect.x += delta_x;
        }
    }
}

fn ifc_refreshLineClientRectsFromFragments(
    line: *const LineBox,
    line_frags: []const InlineFragment,
    client_rects: *[]InlineClientRect,
) {
    let ci: usize = 0;
    while (ci < client_rects.len) : (ci += 1) {
        if (client_rects[ci].line_index != line.line_index) continue;
        const target_span = client_rects[ci].span_idx;
        let min_x: f32 = 1.0e9;
        let max_x: f32 = -1.0e9;
        let found: bool = false;
        for (f of line_frags) {
            if (f.kind == .InlineBoxChrome) continue;
            if (f.span_idx == target_span) {
                if (!found) {
                    min_x = f.x;
                    max_x = f.x + f.width;
                    found = true;
                } else {
                    min_x = ifc_minF32(min_x, f.x);
                    max_x = ifc_maxF32(max_x, f.x + f.width);
                }
            }
        }
        if (found) {
            client_rects[ci].rect.x = min_x;
            client_rects[ci].rect.width = ifc_maxF32(0.0, max_x - min_x);
        }
    }
}

// ============================================================================
// 6. Multi-Line `-webkit-line-clamp` Truncation & Ellipsis Insertion
// ============================================================================

/// Applies `-webkit-line-clamp` truncation to `result` if `result.lines.items.len > line_clamp`,
/// reusing `computeLineClampReservation` & `measureEllipsisWidth` from `inline_text.cp`.
/// Trims excess lines, trims trailing fragments on the final visible line to fit `…` (U+2026),
/// and appends a synthetic ellipsis `InlineFragment`.
fn ifc_applyLineClampTruncation(
    allocator: std.mem.Allocator,
    result: *IfcLayoutResult,
    container_style: *const ParleyTextStyle,
    root_metrics: ResolvedFontMetrics,
    line_clamp: u32,
)! {
    const total_lines: u32 = @as(u32, @intCast(result.lines.items.len));
    if (line_clamp == 0 || total_lines <= line_clamp) {
        return;
    }

    const last_idx: usize = @as(usize, line_clamp - 1);
    const slot_width: f32 = result.lines.items[last_idx].available_slot_width;
    const reservation = computeLineClampReservation(total_lines, line_clamp, slot_width, container_style);
    if (!reservation.should_clamp) return;

    result.clamped = true;

    // Truncate excess lines beyond `line_clamp`.
    result.lines.items.len = @as(usize, line_clamp);

    // Truncate fragments belonging to dropped lines.
    let kept_frags: usize = 0;
    for (ln of result.lines.items) {
        const end_f: usize = @as(usize, ln.first_frag) + @as(usize, ln.frag_count);
        if (end_f > kept_frags) kept_frags = end_f;
    }
    if (kept_frags < result.fragments.items.len) {
        result.fragments.items.len = kept_frags;
    }

    // Truncate client_rects belonging to dropped lines.
    let write_cr: usize = 0;
    let read_cr: usize = 0;
    while (read_cr < result.client_rects.items.len) : (read_cr += 1) {
        if (result.client_rects.items[read_cr].line_index < line_clamp) {
            result.client_rects.items[write_cr] = result.client_rects.items[read_cr];
            write_cr += 1;
        }
    }
    result.client_rects.items.len = write_cr;

    // Trim trailing fragments on the last kept line so the ellipsis fits within `slot_width`.
    let last_line = *result.lines.items[last_idx];
    last_line.is_clamped = true;
    const ellipsis_w: f32 = if (reservation.marker_width > 0.0)
        reservation.marker_width
    else
        measureEllipsisWidth(container_style);
    const max_content_w: f32 = ifc_maxF32(0.0, last_line.available_slot_width - ellipsis_w);

    const frag_start: usize = @as(usize, last_line.first_frag);
    let frag_end: usize = frag_start + @as(usize, last_line.frag_count);
    if (frag_end > result.fragments.items.len) frag_end = result.fragments.items.len;

    // Pop trailing fragments (ignoring chrome) until remaining width <= max_content_w.
    let cur_right: f32 = last_line.x;
    let keep_end: usize = frag_start;
    let fi: usize = frag_start;
    while (fi < frag_end) : (fi += 1) {
        const f = result.fragments.items[fi];
        if (f.kind == .InlineBoxChrome) {
            keep_end = fi + 1;
            continue;
        }
        const candidate_w: f32 = (f.x + f.width) - last_line.x;
        if (candidate_w <= max_content_w + IFC_FIT_TOLERANCE || keep_end == frag_start) {
            cur_right = ifc_maxF32(cur_right, f.x + f.width);
            keep_end = fi + 1;
        } else {
            break;
        }
    }

    // Trim any trailing whitespace fragments immediately before the ellipsis.
    while (keep_end > frag_start) {
        const tail = result.fragments.items[keep_end - 1];
        if (tail.kind == .Text && tail.is_whitespace) {
            keep_end -= 1;
            cur_right = tail.x;
        } else {
            break;
        }
    }

    result.fragments.items.len = keep_end;
    last_line.frag_count = @as(u32, @intCast(keep_end - frag_start));

    // Append synthetic ellipsis fragment at `cur_right`.
    if (ellipsis_w > 0.0) {
        const ell_x: f32 = ifc_minF32(cur_right, last_line.x + max_content_w);
        result.fragments.append(allocator, InlineFragment{
            kind: .Text,
            x: ell_x,
            y: last_line.baseline_offset - root_metrics.line_ascent,
            width: ellipsis_w,
            height: root_metrics.strutHeight(),
            baseline: last_line.baseline_offset,
            ascent: root_metrics.line_ascent,
            descent: root_metrics.line_descent,
            dom_node: NULL_DOM_NODE,
            span_idx: IFC_NO_SPAN,
            item_idx: IFC_NO_ITEM,
            text_start: 0,
            text_len: 0,
            is_first_fragment: true,
            is_last_fragment: true,
            bidi_level: if (container_style.direction == .Rtl) @as(u8, 1) else @as(u8, 0),
            is_ellipsis: true,
            is_whitespace: false,
            chrome_left: 0.0,
            chrome_right: 0.0,
            vertical_align: VerticalAlignSpec.baseline(),
            line_index: last_line.line_index,
        })?;
        last_line.frag_count += 1;
        last_line.width = ifc_maxF32(0.0, (ell_x + ellipsis_w) - last_line.x);
    }

    // Recompute aggregate total_width, total_height, first_baseline, last_baseline.
    let max_w: f32 = 0.0;
    let max_h: f32 = 0.0;
    for (ln of result.lines.items) {
        if (ln.width > max_w) max_w = ln.width;
        const b = ln.bottom();
        if (b > max_h) max_h = b;
    }
    result.total_width = max_w;
    result.total_height = max_h;
    if (result.lines.items.len > 0) {
        result.first_baseline = result.lines.items[0].baseline_offset;
        result.last_baseline = result.lines.items[result.lines.items.len - 1].baseline_offset;
    }
}

// ============================================================================
// 7. Dual-Pass Intrinsic `min-content` & `max-content` Sizing (inline.rs)
// ============================================================================

/// Result of dual-pass intrinsic width calculation for an Inline Formatting Context.
pub struct IfcIntrinsicWidths {
    min_content: f32 = 0.0,
    max_content: f32 = 0.0,
    has_inline_objects: bool = false,
    has_forced_breaks: bool = false,
}

/// Computes exact CSS Sizing 3 `min-content` and `max-content` widths for an IFC in two
/// clean passes over the tokenized inline stream:
/// - Pass 1 (`min-content`): widest unbreakable cluster (respecting `white-space: nowrap/pre`,
///   atomic inlines, and attached span start/end chrome).
/// - Pass 2 (`max-content`): widest single line between explicit hard breaks (`<br>` / `\n`),
///   including tab-stop expansion and collapsing leading/trailing collapsible spaces per line.
pub fn computeIfcIntrinsicWidths(
    allocator: std.mem.Allocator,
    items: []const InlineItem,
    spans: []const InlineBoxSpan,
    container_style: *const ParleyTextStyle,
): IfcIntrinsicWidths! {
    if (items.len == 0) {
        return IfcIntrinsicWidths{};
    }

    const root_metrics = resolveStrutMetrics(container_style);
    let tokens = std.ArrayListUnmanaged(IfcToken).empty;
    defer tokens.deinit(allocator);
    ifc_tokenizeItems(allocator, items, spans, container_style, root_metrics, &tokens)?;

    let out = IfcIntrinsicWidths{};
    for (tok of tokens.items) {
        if (tok.kind == .Atomic) out.has_inline_objects = true;
        if (tok.kind == .HardBreak) out.has_forced_breaks = true;
    }

    // Pass 1: `min-content` width (widest indivisible run).
    let cur_min_run: f32 = 0.0;
    let pending_open_chrome: f32 = 0.0;
    let i: usize = 0;
    while (i < tokens.items.len) : (i += 1) {
        const tok = tokens.items[i];
        const style = ifc_effectiveStyle(tok.span_idx, spans, container_style);
        const allows_wrap = ifc_styleAllowsWrap(style);

        switch (tok.kind) {
            .HardBreak, .ClearOnly => {
                if (cur_min_run > out.min_content) out.min_content = cur_min_run;
                cur_min_run = 0.0;
                pending_open_chrome = 0.0;
            },
            .OpenSpan => {
                if (allows_wrap) {
                    pending_open_chrome += tok.width;
                } else {
                    cur_min_run += tok.width;
                }
            },
            .CloseSpan => {
                cur_min_run += tok.width;
                if (cur_min_run > out.min_content) out.min_content = cur_min_run;
            },
            .Space => {
                if (allows_wrap) {
                    if (cur_min_run > out.min_content) out.min_content = cur_min_run;
                    cur_min_run = 0.0;
                    pending_open_chrome = 0.0;
                } else {
                    cur_min_run += pending_open_chrome + tok.width;
                    pending_open_chrome = 0.0;
                }
            },
            .Tab => {
                const tab_size = ifc_effectiveTabSize(tok.span_idx, spans, container_style);
                const tab_w = advanceTabStop(cur_min_run + pending_open_chrome, tab_size, tok.width);
                if (allows_wrap) {
                    if (cur_min_run > out.min_content) out.min_content = cur_min_run;
                    cur_min_run = 0.0;
                    pending_open_chrome = 0.0;
                } else {
                    cur_min_run += pending_open_chrome + tab_w;
                    pending_open_chrome = 0.0;
                }
            },
            .Word, .Atomic => {
                if (allows_wrap && tok.can_break_before && cur_min_run > 0.0) {
                    if (cur_min_run > out.min_content) out.min_content = cur_min_run;
                    cur_min_run = 0.0;
                }
                cur_min_run += pending_open_chrome + tok.width;
                pending_open_chrome = 0.0;
                if (cur_min_run > out.min_content) out.min_content = cur_min_run;
            },
        }
    }
    if (cur_min_run > out.min_content) out.min_content = cur_min_run;

    // Pass 2: `max-content` width (widest line between forced breaks).
    let cur_line_w: f32 = 0.0;
    let trailing_ws_w: f32 = 0.0;
    let line_has_content: bool = false;
    i = 0;
    while (i < tokens.items.len) : (i += 1) {
        const tok = tokens.items[i];
        switch (tok.kind) {
            .HardBreak => {
                const visible_w: f32 = ifc_maxF32(0.0, cur_line_w - trailing_ws_w);
                if (visible_w > out.max_content) out.max_content = visible_w;
                cur_line_w = 0.0;
                trailing_ws_w = 0.0;
                line_has_content = false;
            },
            .ClearOnly => {},
            .OpenSpan, .CloseSpan => {
                cur_line_w += tok.width;
                if (tok.width > 0.0) {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
            },
            .Space => {
                if (!line_has_content && tok.is_collapsible) {
                    // Leading collapsible space on a line is trimmed.
                    continue;
                }
                cur_line_w += tok.width;
                if (tok.is_collapsible) {
                    trailing_ws_w += tok.width;
                } else {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
            },
            .Tab => {
                const tab_size = ifc_effectiveTabSize(tok.span_idx, spans, container_style);
                const tab_w = advanceTabStop(cur_line_w, tab_size, tok.width);
                cur_line_w += tab_w;
                if (tok.is_collapsible) {
                    trailing_ws_w += tab_w;
                } else {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
            },
            .Word, .Atomic => {
                cur_line_w += tok.width;
                trailing_ws_w = 0.0;
                line_has_content = true;
            },
        }
    }
    const final_visible_w: f32 = ifc_maxF32(0.0, cur_line_w - trailing_ws_w);
    if (final_visible_w > out.max_content) out.max_content = final_visible_w;

    // Guarantee `max_content >= min_content` invariant.
    if (out.max_content < out.min_content) {
        out.max_content = out.min_content;
    }
    return out;
}

// ============================================================================
// 8. Numeric Reuse & Bounded Per-Owner LRU Measurement Cache
//    (1:1 port of inline/numeric_reuse.rs + inline/numeric_reuse/measurement.rs)
// ============================================================================

/// Cache key for pure-text intrinsic content-widths memoization (`inline.rs::InlineContentWidthsCacheKey`).
pub struct InlineContentWidthsCacheKey {
    indent_bits: u32 = 0,
    each_line: bool = false,
    hanging: bool = false,
    style_hash: u64 = 0,
    content_hash: u64 = 0,

    static fn new(
        indent: f32,
        each_line: bool,
        hanging: bool,
        style_hash: u64,
        content_hash: u64,
    ): InlineContentWidthsCacheKey {
        return InlineContentWidthsCacheKey{
            indent_bits: ifc_f32Bits(indent),
            each_line: each_line,
            hanging: hanging,
            style_hash: style_hash,
            content_hash: content_hash,
        };
    }

    fn eql(other: InlineContentWidthsCacheKey): bool {
        return _.indent_bits == other.indent_bits
            && _.each_line == other.each_line
            && _.hanging == other.hanging
            && _.style_hash == other.style_hash
            && _.content_hash == other.content_hash;
    }
}

/// Single-slot memoizer for repeated Taffy intrinsic probes on a pure-text IFC
/// (`inline.rs::InlineContentWidthsMemo`).
pub struct InlineContentWidthsMemo {
    has_entry: bool = false,
    key: InlineContentWidthsCacheKey = InlineContentWidthsCacheKey{},
    widths: IfcIntrinsicWidths = IfcIntrinsicWidths{},
    hits: usize = 0,

    static fn empty(): InlineContentWidthsMemo {
        return InlineContentWidthsMemo{};
    }

    fn invalidate(*_) {
        _.has_entry = false;
    }

    /// Reuses cached intrinsic widths when the IFC has no atomic inline objects and
    /// `key` matches; otherwise computes and caches fresh widths.
    fn lookupOrCompute(
        *_,
        allocator: std.mem.Allocator,
        items: []const InlineItem,
        spans: []const InlineBoxSpan,
        container_style: *const ParleyTextStyle,
        key: InlineContentWidthsCacheKey,
    ): IfcIntrinsicWidths! {
        if (_.has_entry && !_.widths.has_inline_objects && _.key.eql(key)) {
            _.hits += 1;
            return _.widths;
        }
        const computed = computeIfcIntrinsicWidths(allocator, items, spans, container_style)?;
        if (!computed.has_inline_objects) {
            _.has_entry = true;
            _.key = key;
            _.widths = computed;
        } else {
            _.has_entry = false;
        }
        return computed;
    }
}

/// Computes a deterministic 64-bit fingerprint of a `ParleyTextStyle` for cache validation.
pub fn computeStyleHash(style: *const ParleyTextStyle): u64 {
    let h: u64 = IFC_FNV_OFFSET;
    h = ifc_hashF32(h, style.font_size);
    h = ifc_hashF32(h, style.line_height_px);
    h = ifc_hashU32(h, if (style.line_height_is_normal) 1 else 0);
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.text_align)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.direction)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.text_transform)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.white_space)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.white_space_collapse)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.text_wrap_mode)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.word_break)));
    h = ifc_hashU32(h, @as(u32, @intFromEnum(style.overflow_wrap)));
    h = ifc_hashF32(h, style.letter_spacing);
    h = ifc_hashF32(h, style.word_spacing);
    h = ifc_hashF32(h, style.font_weight.value);
    h = ifc_hashU32(h, if (style.synthetic_bold) 1 else 0);
    return h;
}

/// Computes a deterministic 64-bit fingerprint of the IFC `items` and `spans` stream
/// so incremental relayout can detect unchanged inline content in O(N) bytes.
pub fn computeItemsContentHash(
    items: []const InlineItem,
    spans: []const InlineBoxSpan,
): u64 {
    let h: u64 = IFC_FNV_OFFSET;
    h = ifc_hashU64(h, @as(u64, items.len));
    h = ifc_hashU64(h, @as(u64, spans.len));

    for (sp of spans) {
        h = ifc_hashU32(h, sp.parent_span);
        h = ifc_hashU64(h, computeStyleHash(&sp.style));
        h = ifc_hashF32(h, sp.padding.left);
        h = ifc_hashF32(h, sp.padding.right);
        h = ifc_hashF32(h, sp.border.left);
        h = ifc_hashF32(h, sp.border.right);
        h = ifc_hashF32(h, sp.margin.left);
        h = ifc_hashF32(h, sp.margin.right);
        h = ifc_hashU32(h, @as(u32, @intFromEnum(sp.vertical_align.kind)));
        h = ifc_hashF32(h, sp.vertical_align.value);
        h = ifc_hashF32(h, sp.tab_size);
    }

    for (it of items) {
        h = ifc_hashU32(h, @as(u32, @intFromEnum(it.kind)));
        h = ifc_hashU32(h, it.span_idx);
        h = ifc_hashU32(h, @as(u32, it.bidi_level));
        if (it.kind == .TextRun) {
            const s: usize = if (it.text_start <= it.text.len) it.text_start else it.text.len;
            const e: usize = if (s + it.text_len <= it.text.len) s + it.text_len else it.text.len;
            h = ifc_hashBytes(h, it.text[s..e]);
        } else if (it.kind == .AtomicInline) {
            h = ifc_hashF32(h, it.atomic_width);
            h = ifc_hashF32(h, it.atomic_height);
            h = ifc_hashF32(h, it.atomic_margin.left);
            h = ifc_hashF32(h, it.atomic_margin.right);
            h = ifc_hashF32(h, it.atomic_margin.top);
            h = ifc_hashF32(h, it.atomic_margin.bottom);
            if (bl := it.atomic_baseline) {
                h = ifc_hashU32(h, 1);
                h = ifc_hashF32(h, bl);
            } else {
                h = ifc_hashU32(h, 0);
            }
            h = ifc_hashU32(h, @as(u32, @intFromEnum(it.vertical_align.kind)));
            h = ifc_hashF32(h, it.vertical_align.value);
        } else if (it.kind == .LineBreak || it.kind == .FloatExclusion) {
            h = ifc_hashU32(h, @as(u32, @intFromEnum(it.clear)));
            h = ifc_hashF32(h, it.float_width);
            h = ifc_hashF32(h, it.float_height);
        }
    }
    return h;
}

/// Constraint key for the bounded per-owner IFC measurement LRU cache
/// (1:1 port of `InlineNumericInputs` + `InlineMeasurementInputs::comparison_key`).
pub struct InlineMeasurementCacheKey {
    owner_box_id: u32 = 0,
    available_width_bits: u32 = 0,
    known_width_bits: u32 = 0,
    has_known_width: bool = false,
    parent_width_bits: u32 = 0,
    has_parent_width: bool = false,
    line_clamp: u32 = 0,
    text_align: u8 = 0,
    direction: u8 = 0,
    float_state_hash: u64 = 0,
    style_hash: u64 = 0,
    content_hash: u64 = 0,
    measure_baselines: bool = true,
    is_size_only: bool = false,

    static fn build(
        owner_box_id: u32,
        available_width: f32,
        known_width: f32?,
        parent_width: f32?,
        line_clamp: u32,
        container_style: *const ParleyTextStyle,
        float_state_hash: u64,
        content_hash: u64,
        measure_baselines: bool,
        is_size_only: bool,
    ): InlineMeasurementCacheKey {
        let k = InlineMeasurementCacheKey{
            owner_box_id: owner_box_id,
            available_width_bits: ifc_f32Bits(available_width),
            known_width_bits: 0,
            has_known_width: false,
            parent_width_bits: 0,
            has_parent_width: false,
            line_clamp: line_clamp,
            text_align: @as(u8, @intFromEnum(container_style.text_align)),
            direction: @as(u8, @intFromEnum(container_style.direction)),
            float_state_hash: float_state_hash,
            style_hash: computeStyleHash(container_style),
            content_hash: content_hash,
            measure_baselines: measure_baselines,
            is_size_only: is_size_only,
        };
        if (kw := known_width) {
            if (ifc_isFiniteNonNeg(kw)) {
                k.has_known_width = true;
                k.known_width_bits = ifc_f32Bits(kw);
            }
        }
        if (pw := parent_width) {
            if (ifc_isFiniteNonNeg(pw)) {
                k.has_parent_width = true;
                k.parent_width_bits = ifc_f32Bits(pw);
            }
        }
        return k;
    }

    /// Normalizes proven-unused raw parent/available width constraints when `has_known_width`
    /// is finite and all box lengths are absolute/auto (1:1 port of
    /// `inline/numeric_reuse.rs::InlineNumericInputs::comparison_key`).
    /// Unchanged fixed-width IFCs survive parent column-width changes and auto-scrollbar
    /// feedback without repeating text layout.
    fn normalizedComparisonKey(all_lengths_absolute_or_auto: bool): InlineMeasurementCacheKey {
        const norm = all_lengths_absolute_or_auto && _.has_known_width && _.float_state_hash == 0;
        return InlineMeasurementCacheKey{
            owner_box_id: _.owner_box_id,
            available_width_bits: if (norm) ifc_f32Bits(0.0) else _.available_width_bits,
            known_width_bits: _.known_width_bits,
            has_known_width: _.has_known_width,
            parent_width_bits: if (norm) ifc_f32Bits(0.0) else _.parent_width_bits,
            has_parent_width: if (norm) true else _.has_parent_width,
            style_hash: _.style_hash,
            items_hash: _.items_hash,
            float_state_hash: _.float_state_hash,
            line_clamp: _.line_clamp,
        };
    }

    fn eql(other: InlineMeasurementCacheKey): bool {
        return _.owner_box_id == other.owner_box_id
            && _.available_width_bits == other.available_width_bits
            && _.known_width_bits == other.known_width_bits
            && _.has_known_width == other.has_known_width
            && _.parent_width_bits == other.parent_width_bits
            && _.has_parent_width == other.has_parent_width
            && _.line_clamp == other.line_clamp
            && _.text_align == other.text_align
            && _.direction == other.direction
            && _.float_state_hash == other.float_state_hash
            && _.style_hash == other.style_hash
            && _.content_hash == other.content_hash
            && _.measure_baselines == other.measure_baselines
            && _.is_size_only == other.is_size_only;
    }
}

/// Cached IFC measurement summary stored in `InlineMeasurementCache`.
pub struct InlineMeasurementCacheValue {
    total_width: f32 = 0.0,
    total_height: f32 = 0.0,
    min_content_width: f32 = 0.0,
    max_content_width: f32 = 0.0,
    first_baseline: f32 = 0.0,
    last_baseline: f32 = 0.0,
    line_count: u32 = 0,
    clamped: bool = false,
    restored: bool = false,

    static fn fromLayoutResult(res: *const IfcLayoutResult): InlineMeasurementCacheValue {
        return InlineMeasurementCacheValue{
            total_width: res.total_width,
            total_height: res.total_height,
            min_content_width: res.min_content_width,
            max_content_width: res.max_content_width,
            first_baseline: res.first_baseline,
            last_baseline: res.last_baseline,
            line_count: @as(u32, @intCast(res.lines.items.len)),
            clamped: res.clamped,
            restored: false,
        };
    }
}

struct InlineMeasurementCacheEntry {
    key: InlineMeasurementCacheKey = InlineMeasurementCacheKey{},
    value: InlineMeasurementCacheValue = InlineMeasurementCacheValue{},
}

/// Per-owner bounded LRU bucket (`CAPACITY = 8`, matching `measurement.rs::OwnerEntry`).
struct InlineOwnerCacheBucket {
    owner_box_id: u32 = 0,
    entries: [IFC_CACHE_LRU_CAPACITY]InlineMeasurementCacheEntry = [
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
        InlineMeasurementCacheEntry{},
    ],
    len: u8 = 0,
    last_pass_gen: u32 = 0,
}

/// Document-owned bounded per-owner IFC measurement LRU cache supporting incremental
/// relayout reuse across Taffy size probes and repeated layout passes
/// (1:1 port of `inline/numeric_reuse.rs::InlineNumericReuse` + `measurement.rs::InlineMeasurements`).
pub struct InlineMeasurementCache {
    buckets: std.ArrayListUnmanaged(InlineOwnerCacheBucket) = .empty,
    allocator: std.mem.Allocator = undefined,
    has_allocator: bool = false,
    retained_hits: usize = 0,
    total_hits: usize = 0,
    total_misses: usize = 0,
    pass_generation: u32 = 1,

    static fn init(allocator: std.mem.Allocator): InlineMeasurementCache {
        return InlineMeasurementCache{
            buckets: .empty,
            allocator: allocator,
            has_allocator: true,
            retained_hits: 0,
            total_hits: 0,
            total_misses: 0,
            pass_generation: 1,
        };
    }

    fn deinit(*_) {
        if (!_.has_allocator) return;
        _.buckets.deinit(_.allocator);
        _.has_allocator = false;
    }

    fn clear(*_) {
        _.buckets.items.len = 0;
        _.retained_hits = 0;
        _.total_hits = 0;
        _.total_misses = 0;
    }

    /// Marks all existing entries as restored from a previous layout pass and advances
    /// the pass generation counter (`measurement.rs::reset_hits`).
    fn beginNewLayoutPass(*_) {
        _.pass_generation +%= 1;
        if (_.pass_generation == 0) _.pass_generation = 1;
        _.retained_hits = 0;
        let bi: usize = 0;
        while (bi < _.buckets.items.len) : (bi += 1) {
            let ei: usize = 0;
            const n: usize = @as(usize, _.buckets.items[bi].len);
            while (ei < n) : (ei += 1) {
                _.buckets.items[bi].entries[ei].value.restored = true;
            }
        }
    }

    /// Evicts any owner bucket that was not touched during the current layout pass.
    fn sweepUnusedOwners(*_) {
        let write_i: usize = 0;
        let read_i: usize = 0;
        while (read_i < _.buckets.items.len) : (read_i += 1) {
            if (_.buckets.items[read_i].last_pass_gen == _.pass_generation) {
                if (write_i != read_i) {
                    _.buckets.items[write_i] = _.buckets.items[read_i];
                }
                write_i += 1;
            }
        }
        _.buckets.items.len = write_i;
    }

    /// Discards all cached measurements for `owner_box_id` (`measurement.rs::discard_owner`).
    fn discardOwner(*_, owner_box_id: u32) {
        let i: usize = 0;
        while (i < _.buckets.items.len) : (i += 1) {
            if (_.buckets.items[i].owner_box_id == owner_box_id) {
                const last = _.buckets.items.len - 1;
                if (i != last) {
                    _.buckets.items[i] = _.buckets.items[last];
                }
                _.buckets.items.len = last;
                return;
            }
        }
    }

    fn findBucketIndex(owner_box_id: u32): usize? {
        let i: usize = 0;
        while (i < _.buckets.items.len) : (i += 1) {
            if (_.buckets.items[i].owner_box_id == owner_box_id) {
                return i;
            }
        }
        return null;
    }

    /// Looks up a cached measurement for `raw_key` (normalized by `all_lengths_absolute_or_auto`),
    /// promoting the matched entry to MRU position on hit (`measurement.rs::lookup`).
    fn lookup(
        *_,
        raw_key: InlineMeasurementCacheKey,
        all_lengths_absolute_or_auto: bool,
    ): InlineMeasurementCacheValue? {
        const key = raw_key.normalizedComparisonKey(all_lengths_absolute_or_auto);
        const opt_bi = _.findBucketIndex(key.owner_box_id);
        if (bi := opt_bi) {
            let bucket = *_.buckets.items[bi];
            bucket.last_pass_gen = _.pass_generation;
            const n: usize = @as(usize, bucket.len);
            let ei: usize = 0;
            while (ei < n) : (ei += 1) {
                if (bucket.entries[ei].key.eql(key)) {
                    const matched = bucket.entries[ei];
                    // Move matched entry to MRU slot (`n - 1`).
                    let shift: usize = ei;
                    while (shift + 1 < n) : (shift += 1) {
                        bucket.entries[shift] = bucket.entries[shift + 1];
                    }
                    bucket.entries[n - 1] = matched;
                    _.total_hits += 1;
                    if (matched.value.restored) {
                        _.retained_hits += 1;
                    }
                    return matched.value;
                }
            }
        }
        _.total_misses += 1;
        return null;
    }

    /// Inserts or updates a measurement entry in the owner's bounded LRU bucket, evicting
    /// the oldest slot (`index 0`) if the bucket is at `IFC_CACHE_LRU_CAPACITY`.
    fn insert(
        *_,
        raw_key: InlineMeasurementCacheKey,
        all_lengths_absolute_or_auto: bool,
        value: InlineMeasurementCacheValue,
    )! {
        const key = raw_key.normalizedComparisonKey(all_lengths_absolute_or_auto);
        let bucket_idx: usize = 0;
        if (existing := _.findBucketIndex(key.owner_box_id)) {
            bucket_idx = existing;
        } else {
            _.buckets.append(_.allocator, InlineOwnerCacheBucket{
                owner_box_id: key.owner_box_id,
                len: 0,
                last_pass_gen: _.pass_generation,
            })?;
            bucket_idx = _.buckets.items.len - 1;
        }

        let bucket = *_.buckets.items[bucket_idx];
        bucket.last_pass_gen = _.pass_generation;
        const n: usize = @as(usize, bucket.len);

        // Update in place and promote to MRU if key already exists.
        let ei: usize = 0;
        while (ei < n) : (ei += 1) {
            if (bucket.entries[ei].key.eql(key)) {
                let shift: usize = ei;
                while (shift + 1 < n) : (shift += 1) {
                    bucket.entries[shift] = bucket.entries[shift + 1];
                }
                bucket.entries[n - 1] = InlineMeasurementCacheEntry{
                    key: key,
                    value: value,
                };
                return;
            }
        }

        // Append or evict LRU slot 0.
        if (n < IFC_CACHE_LRU_CAPACITY) {
            bucket.entries[n] = InlineMeasurementCacheEntry{
                key: key,
                value: value,
            };
            bucket.len += 1;
        } else {
            let shift: usize = 0;
            while (shift + 1 < IFC_CACHE_LRU_CAPACITY) : (shift += 1) {
                bucket.entries[shift] = bucket.entries[shift + 1];
            }
            bucket.entries[IFC_CACHE_LRU_CAPACITY - 1] = InlineMeasurementCacheEntry{
                key: key,
                value: value,
            };
        }
    }

    fn ownerCount(): usize {
        return _.buckets.items.len;
    }

    fn hitCount(): usize {
        return _.total_hits;
    }

    fn retainedHitCount(): usize {
        return _.retained_hits;
    }
}

// ============================================================================
// 9. Main Entry Points: `layoutInlineFormattingContext` & Cached Wrapper
// ============================================================================

/// Helper to push an open span onto the current line's active-span tracking list.
fn ifc_trackSpanOpenOnLine(
    allocator: std.mem.Allocator,
    active_spans: *std.ArrayListUnmanaged(IfcActiveSpanTrack),
    span_idx: u32,
    dom_node: u32,
    opened_here: bool,
    start_x: f32,
)! {
    if (span_idx == IFC_NO_SPAN) return;
    for (*tr of active_spans.items) {
        if (tr.span_idx == span_idx) {
            if (opened_here) tr.opened_on_this_line = true;
            return;
        }
    }
    active_spans.append(allocator, IfcActiveSpanTrack{
        span_idx: span_idx,
        dom_node: dom_node,
        opened_on_this_line: opened_here,
        closed_on_this_line: false,
        line_start_x: start_x,
        line_end_x: start_x,
        has_geometry: false,
    })?;
}

fn ifc_trackSpanCloseOnLine(
    active_spans: *std.ArrayListUnmanaged(IfcActiveSpanTrack),
    span_idx: u32,
    end_x: f32,
) {
    if (span_idx == IFC_NO_SPAN) return;
    for (*tr of active_spans.items) {
        if (tr.span_idx == span_idx) {
            tr.closed_on_this_line = true;
            tr.line_end_x = end_x;
            tr.has_geometry = true;
            return;
        }
    }
}

fn ifc_popOpenSpanStack(stack: *std.ArrayListUnmanaged(u32), span_idx: u32) {
    if (stack.items.len == 0) return;
    let i: usize = stack.items.len;
    while (i > 0) {
        i -= 1;
        if (stack.items[i] == span_idx) {
            let j: usize = i;
            while (j + 1 < stack.items.len) : (j += 1) {
                stack.items[j] = stack.items[j + 1];
            }
            stack.items.len -= 1;
            return;
        }
    }
}

/// Primary Inline Formatting Context (IFC) layout engine entry point.
///
/// Executes the complete 7-stage CSS2.1 / CSS Text 3 / CSS Inline 3 layout pipeline:
/// 1. Strut metric resolution (`resolveStrutMetrics`) & dual-pass intrinsic widths
///    (`computeIfcIntrinsicWidths`).
/// 2. Tokenization of `InlineItem`s (`TextRun`, `AtomicInline`, `LineBreak`, `OpenInlineBox`,
///    `CloseInlineBox`, `FloatExclusion`, `TabStop`) with CJK/Emoji/tab-stop metrics.
/// 3. Line breaking with CSS2.1 §9.5 float-avoiding slot search via `taffy.FloatContext`:
///    if the first unbreakable word cannot fit beside active floats, automatically advances
///    downward to the next wider float segment and retries.
/// 4. Per-line CSS2.1 §10.8.1 10-state `vertical-align` 2-pass solver (baseline-aligned group
///    first, then `top`/`bottom` line-height expansion, then exact fragment `y`/`baseline` backfill).
/// 5. Inline `<span>` box chrome splitting across line breaks (`InlineBoxChrome` + `getClientRects`:
///    first line gets `margin_left + border_left + padding_left`, last line gets
///    `padding_right + border_right + margin_right`, middle lines get zero horizontal chrome).
/// 6. UAX #9 L2 BiDi visual reordering & CSS `text-align` (`Start`, `End`, `Left`, `Right`,
///    `Center`, `Justify` with LTR/RTL resolution and trailing collapsible whitespace exclusion).
/// 7. Multi-line `-webkit-line-clamp` truncation & `U+2026` ellipsis insertion.
pub fn layoutInlineFormattingContext(
    allocator: std.mem.Allocator,
    items: []const InlineItem,
    spans: []const InlineBoxSpan,
    container_style: *const ParleyTextStyle,
    available_width: f32,
    float_ctx: (*const taffy.FloatContext)?,
    line_clamp: u32,
): IfcLayoutResult! {
    let result = IfcLayoutResult.empty(allocator);
    errdefer result.deinit();

    if (items.len == 0) {
        return result;
    }

    const root_metrics = resolveStrutMetrics(container_style);
    const intrinsic = computeIfcIntrinsicWidths(allocator, items, spans, container_style)?;
    result.min_content_width = intrinsic.min_content;
    result.max_content_width = intrinsic.max_content;

    let tokens = std.ArrayListUnmanaged(IfcToken).empty;
    defer tokens.deinit(allocator);
    ifc_tokenizeItems(allocator, items, spans, container_style, root_metrics, &tokens)?;

    if (tokens.items.len == 0) {
        return result;
    }

    // Track currently open inline `<span>` stack across line boundaries so multi-line
    // spans emit middle-line and last-line `InlineClientRect` / `InlineBoxChrome` entries.
    let open_span_stack = std.ArrayListUnmanaged(u32).empty;
    defer open_span_stack.deinit(allocator);

    let line_active_spans = std.ArrayListUnmanaged(IfcActiveSpanTrack).empty;
    defer line_active_spans.deinit(allocator);

    const safe_avail_w: f32 = if (std.math.isFinite(available_width) && available_width >= 0.0)
        available_width
    else
        1.0e9;

    let cursor_y: f32 = 0.0;
    let tok_idx: usize = 0;
    let pending_clear: taffy.Clear = .None;

    while (tok_idx < tokens.items.len) {
        const line_idx: u32 = @as(u32, @intCast(result.lines.items.len));
        const first_frag_idx: u32 = @as(u32, @intCast(result.fragments.items.len));
        line_active_spans.items.len = 0;

        // Compute leading unbreakable token width for CSS2.1 §9.5 float-avoidance check.
        const lead_w: f32 = ifc_leadingUnbreakableWidth(tokens.items, tok_idx, spans, container_style);
        const strut_h: f32 = ifc_maxF32(1.0, root_metrics.strutHeight());

        // Query `taffy.FloatContext` for the highest content slot at `cursor_y`; if the
        // first unbreakable word overflows a float-narrowed slot, advance downward to the
        // next float segment and retry (CSS2.1 §9.5).
        let slot = ifc_queryFloatSlot(float_ctx, cursor_y, strut_h, safe_avail_w, pending_clear, null);
        pending_clear = .None;

        let retry: u32 = 0;
        while (retry < IFC_MAX_FLOAT_RETRIES
            && slot.has_float_intrusion
            && lead_w > slot.width + IFC_FIT_TOLERANCE
            && slot.width + IFC_FIT_TOLERANCE < safe_avail_w) : (retry += 1)
        {
            if (seg_id := slot.segment_id) {
                const next_slot = ifc_queryFloatSlot(float_ctx, slot.y, strut_h, safe_avail_w, .None, seg_id);
                if (next_slot.y <= slot.y && next_slot.width <= slot.width) {
                    break;
                }
                slot = next_slot;
            } else {
                break;
            }
        }

        cursor_y = slot.y;
        const slot_x: f32 = slot.x;
        const slot_w: f32 = slot.width;

        // Carry over any already-open spans onto this new line (middle/continuation fragments
        // get `opened_on_this_line = false` => zero left chrome).
        for (open_sp of open_span_stack.items) {
            const s_i: usize = @as(usize, open_sp);
            const dn: u32 = if (s_i < spans.len) spans[s_i].dom_node else NULL_DOM_NODE;
            ifc_trackSpanOpenOnLine(allocator, &line_active_spans, open_sp, dn, false, slot_x)?;
        }

        let pen_x: f32 = slot_x;
        let line_has_content: bool = false;
        let line_has_hard_break: bool = false;
        let trailing_ws_w: f32 = 0.0;
        let placed_any_token: bool = false;

        // Fill the current line box until a hard break or soft wrap overflow.
        while (tok_idx < tokens.items.len) {
            const tok = tokens.items[tok_idx];
            const style = ifc_effectiveStyle(tok.span_idx, spans, container_style);
            const allows_wrap = ifc_styleAllowsWrap(style);

            if (tok.kind == .ClearOnly) {
                if (line_has_content) {
                    // Finish current line first; apply clearance on the next line.
                    pending_clear = tok.clear;
                    tok_idx += 1;
                    break;
                }
                pending_clear = tok.clear;
                tok_idx += 1;
                // Re-query float slot immediately if nothing placed on this line yet.
                const cleared_slot = ifc_queryFloatSlot(float_ctx, cursor_y, strut_h, safe_avail_w, pending_clear, null);
                pending_clear = .None;
                cursor_y = cleared_slot.y;
                pen_x = cleared_slot.x;
                slot = cleared_slot;
                continue;
            }

            if (tok.kind == .HardBreak) {
                line_has_hard_break = true;
                if (tok.clear != .None) {
                    pending_clear = tok.clear;
                }
                tok_idx += 1;
                break;
            }

            if (tok.kind == .OpenSpan) {
                // If opening chrome alone would overflow an already-populated line, wrap before it.
                if (allows_wrap && line_has_content && tok.width > 0.0
                    && (pen_x - slot_x) + tok.width > slot_w + IFC_FIT_TOLERANCE)
                {
                    break;
                }
                open_span_stack.append(allocator, tok.span_idx)?;
                ifc_trackSpanOpenOnLine(allocator, &line_active_spans, tok.span_idx, tok.dom_node, true, pen_x)?;
                pen_x += tok.width;
                if (tok.width > 0.0) {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
                placed_any_token = true;
                tok_idx += 1;
                continue;
            }

            if (tok.kind == .CloseSpan) {
                pen_x += tok.width;
                ifc_trackSpanCloseOnLine(&line_active_spans, tok.span_idx, pen_x);
                ifc_popOpenSpanStack(&open_span_stack, tok.span_idx);
                if (tok.width > 0.0) {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
                placed_any_token = true;
                tok_idx += 1;
                continue;
            }

            if (tok.kind == .Space) {
                // Collapse leading collapsible whitespace at the start of a line box.
                if (!line_has_content && tok.is_collapsible) {
                    tok_idx += 1;
                    continue;
                }
                // Trailing collapsible space does not trigger a wrap by itself (CSS Text 3 §4.1.2).
                if (allows_wrap && !tok.is_collapsible && line_has_content
                    && (pen_x - slot_x) + tok.width > slot_w + IFC_FIT_TOLERANCE)
                {
                    break;
                }
                result.fragments.append(allocator, InlineFragment{
                    kind: .Text,
                    x: pen_x,
                    y: cursor_y,
                    width: tok.width,
                    height: tok.height,
                    baseline: cursor_y + tok.ascent,
                    ascent: tok.ascent,
                    descent: tok.descent,
                    dom_node: tok.dom_node,
                    span_idx: tok.span_idx,
                    item_idx: tok.item_idx,
                    text_start: tok.text_start,
                    text_len: tok.text_len,
                    is_first_fragment: true,
                    is_last_fragment: true,
                    bidi_level: tok.bidi_level,
                    is_ellipsis: false,
                    is_whitespace: true,
                    vertical_align: VerticalAlignSpec.baseline(),
                    line_index: line_idx,
                })?;
                pen_x += tok.width;
                if (tok.is_collapsible) {
                    trailing_ws_w += tok.width;
                } else {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
                placed_any_token = true;
                tok_idx += 1;
                continue;
            }

            if (tok.kind == .Tab) {
                const tab_size = ifc_effectiveTabSize(tok.span_idx, spans, container_style);
                const tab_w = advanceTabStop(pen_x - slot_x, tab_size, tok.width);
                if (allows_wrap && line_has_content && (pen_x - slot_x) + tab_w > slot_w + IFC_FIT_TOLERANCE) {
                    break;
                }
                result.fragments.append(allocator, InlineFragment{
                    kind: .Text,
                    x: pen_x,
                    y: cursor_y,
                    width: tab_w,
                    height: tok.height,
                    baseline: cursor_y + tok.ascent,
                    ascent: tok.ascent,
                    descent: tok.descent,
                    dom_node: tok.dom_node,
                    span_idx: tok.span_idx,
                    item_idx: tok.item_idx,
                    text_start: tok.text_start,
                    text_len: tok.text_len,
                    is_first_fragment: true,
                    is_last_fragment: true,
                    bidi_level: tok.bidi_level,
                    is_ellipsis: false,
                    is_whitespace: true,
                    vertical_align: VerticalAlignSpec.baseline(),
                    line_index: line_idx,
                })?;
                pen_x += tab_w;
                if (tok.is_collapsible) {
                    trailing_ws_w += tab_w;
                } else {
                    trailing_ws_w = 0.0;
                    line_has_content = true;
                }
                placed_any_token = true;
                tok_idx += 1;
                continue;
            }

            // `.Word` or `.Atomic`: check soft-wrap overflow against `slot_w`.
            const used_w: f32 = pen_x - slot_x;
            if (allows_wrap && line_has_content && used_w + tok.width > slot_w + IFC_FIT_TOLERANCE) {
                break;
            }

            // If this is the very first word on a line and it still overflows, check
            // `overflow-wrap: break-word | anywhere` character-level fallback split.
            const frag_kind: InlineFragmentKind = if (tok.kind == .Atomic) .Atomic else .Text;
            result.fragments.append(allocator, InlineFragment{
                kind: frag_kind,
                x: pen_x,
                y: cursor_y,
                width: tok.width,
                height: tok.height,
                baseline: cursor_y + tok.ascent,
                ascent: tok.ascent,
                descent: tok.descent,
                dom_node: tok.dom_node,
                span_idx: tok.span_idx,
                item_idx: tok.item_idx,
                text_start: tok.text_start,
                text_len: tok.text_len,
                is_first_fragment: true,
                is_last_fragment: true,
                bidi_level: tok.bidi_level,
                is_ellipsis: false,
                is_whitespace: false,
                vertical_align: tok.vertical_align,
                line_index: line_idx,
            })?;
            pen_x += tok.width;
            trailing_ws_w = 0.0;
            line_has_content = true;
            placed_any_token = true;
            tok_idx += 1;
        }

        // Update end_x for any still-open spans that wrap onto the next line.
        for (*tr of line_active_spans.items) {
            if (!tr.closed_on_this_line) {
                tr.line_end_x = ifc_maxF32(tr.line_start_x, pen_x - trailing_ws_w);
            }
        }

        const frag_count: u32 = @as(u32, @intCast(result.fragments.items.len)) - first_frag_idx;
        const raw_line_w: f32 = ifc_maxF32(0.0, pen_x - slot_x);
        const visible_line_w: f32 = ifc_maxF32(0.0, raw_line_w - trailing_ws_w);
        const is_phantom: bool = !line_has_content && !line_has_hard_break;

        // Avoid infinite loop if a degenerate token sequence made zero forward progress.
        if (!placed_any_token && !line_has_hard_break && tok_idx < tokens.items.len) {
            tok_idx += 1;
        }

        result.lines.append(allocator, LineBox{
            line_index: line_idx,
            x: slot_x,
            y: cursor_y,
            width: visible_line_w,
            height: 0.0,
            ascent: 0.0,
            descent: 0.0,
            baseline_offset: cursor_y,
            first_frag: first_frag_idx,
            frag_count: frag_count,
            has_hard_break: line_has_hard_break,
            is_phantom: is_phantom,
            is_clamped: false,
            float_left_inset: slot.left_inset,
            float_right_inset: slot.right_inset,
            available_slot_width: slot_w,
            trailing_ws_width: trailing_ws_w,
        })?;

        let cur_line = *result.lines.items[@as(usize, line_idx)];

        // Stage 4: Full 10-state CSS2.1 §10.8.1 vertical-align line-height solver.
        ifc_solveLineVerticalAlignment(
            allocator,
            cur_line,
            result.fragments.items,
            spans,
            root_metrics,
        )?;

        // Stage 5: BiDi visual reordering (UAX #9 L2) before chrome & alignment.
        ifc_applyBidiReorderOnLine(cur_line, result.fragments.items);

        // Stage 6: Emit `InlineBoxChrome` and `InlineClientRect` for every span on this line.
        ifc_emitLineSpanChromeAndClientRects(
            allocator,
            cur_line,
            spans,
            line_active_spans.items,
            &result.fragments,
            &result.client_rects,
            root_metrics,
        )?;

        cursor_y = cur_line.y + cur_line.height;
    }

    // Stage 7: Apply horizontal `text-align` (`Start`, `End`, `Left`, `Right`, `Center`, `Justify`)
    // now that we know which line is the final line of the IFC.
    const num_lines: usize = result.lines.items.len;
    let li: usize = 0;
    while (li < num_lines) : (li += 1) {
        const is_last: bool = (li + 1 == num_lines);
        ifc_applyHorizontalAlignment(
            &result.lines.items[li],
            result.fragments.items,
            result.client_rects.items,
            container_style,
            is_last,
        );
    }

    // Compute aggregate dimensions & baselines prior to line-clamp.
    let max_w: f32 = 0.0;
    let max_h: f32 = 0.0;
    for (ln of result.lines.items) {
        if (ln.width > max_w) max_w = ln.width;
        const b = ln.bottom();
        if (b > max_h) max_h = b;
    }
    result.total_width = max_w;
    result.total_height = max_h;
    if (result.lines.items.len > 0) {
        result.first_baseline = result.lines.items[0].baseline_offset;
        result.last_baseline = result.lines.items[result.lines.items.len - 1].baseline_offset;
    }

    // Stage 8: Multi-line `-webkit-line-clamp` truncation & ellipsis insertion.
    if (line_clamp > 0) {
        ifc_applyLineClampTruncation(allocator, &result, container_style, root_metrics, line_clamp)?;
    }

    return result;
}

/// Convenience size-only probe that consults `InlineMeasurementCache` first, avoiding
/// repeated full IFC line-box allocation during Taffy multi-pass intrinsic/definite probes.
pub fn measureInlineFormattingContextCached(
    allocator: std.mem.Allocator,
    cache: *InlineMeasurementCache,
    owner_box_id: u32,
    items: []const InlineItem,
    spans: []const InlineBoxSpan,
    container_style: *const ParleyTextStyle,
    available_width: f32,
    known_width: f32?,
    parent_width: f32?,
    float_ctx: (*const taffy.FloatContext)?,
    float_state_hash: u64,
    line_clamp: u32,
    all_lengths_absolute_or_auto: bool,
): InlineMeasurementCacheValue! {
    const content_hash = computeItemsContentHash(items, spans);
    const key = InlineMeasurementCacheKey.build(
        owner_box_id,
        available_width,
        known_width,
        parent_width,
        line_clamp,
        container_style,
        float_state_hash,
        content_hash,
        true,
        true,
    );

    if (cached := cache.lookup(key, all_lengths_absolute_or_auto)) {
        return cached;
    }

    let layout = layoutInlineFormattingContext(
        allocator,
        items,
        spans,
        container_style,
        available_width,
        float_ctx,
        line_clamp,
    )?;
    defer layout.deinit();

    const val = InlineMeasurementCacheValue.fromLayoutResult(&layout);
    cache.insert(key, all_lengths_absolute_or_auto, val)?;
    return val;
}
