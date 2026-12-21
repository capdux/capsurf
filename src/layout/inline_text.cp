// Source: 1:1 port from _ref/moli/moli-layout/src/{text_normalization,inline/line_clamp,replaced,form,list}.rs | Synced: 2026-12-04
// Pure CP inline text normalization, Parley-backed text measurement & line-clamp,
// replaced element intrinsic/concrete sizing, HTML form control metrics, and list marker formatting.

import * as stylo from "cap:css/stylo";
import * as parley from "parley";
import { ParleyTextStyle } from "./style_bridge.cp";

// ============================================================================
// Constants
// ============================================================================

const DEFAULT_REPLACED_WIDTH: f32 = 300.0;
const DEFAULT_REPLACED_HEIGHT: f32 = 150.0;
const ELLIPSIS_CODEPOINT: u32 = 0x2026;
const REPLACE_CHAR: u32 = 0xFFFD;

// ============================================================================
// UTF-8 & ASCII Helpers (Module-Local `it_` Prefix)
// ============================================================================

struct Utf8Step {
    code: u32 = 0,
    len: usize = 0,
}

fn it_decodeUtf8(bytes: []const u8, index: usize): Utf8Step {
    if (index >= bytes.len) {
        return Utf8Step{ code: 0, len: 0 };
    }
    const b0: u8 = bytes[index];
    if (b0 < 0x80) {
        return Utf8Step{ code: @as(u32, b0), len: 1 };
    }
    if ((b0 & 0xE0) == 0xC0 && index + 1 < bytes.len) {
        const b1: u8 = bytes[index + 1];
        if ((b1 & 0xC0) == 0x80) {
            const cp: u32 = ((@as(u32, b0 & 0x1F)) << 6) | @as(u32, b1 & 0x3F);
            return Utf8Step{ code: cp, len: 2 };
        }
    }
    if ((b0 & 0xF0) == 0xE0 && index + 2 < bytes.len) {
        const b1: u8 = bytes[index + 1];
        const b2: u8 = bytes[index + 2];
        if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
            const cp: u32 = ((@as(u32, b0 & 0x0F)) << 12)
                | ((@as(u32, b1 & 0x3F)) << 6)
                | @as(u32, b2 & 0x3F);
            return Utf8Step{ code: cp, len: 3 };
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
            return Utf8Step{ code: cp, len: 4 };
        }
    }
    return Utf8Step{ code: REPLACE_CHAR, len: 1 };
}

fn it_appendUtf8(list: *std.ArrayListUnmanaged(u8), allocator: std.mem.Allocator, code: u32)! {
    if (code < 0x80) {
        list.append(allocator, @as(u8, @intCast(code)))?;
    } else if (code < 0x800) {
        const b0: u8 = @as(u8, @intCast(0xC0 | (code >> 6)));
        const b1: u8 = @as(u8, @intCast(0x80 | (code & 0x3F)));
        list.append(allocator, b0)?;
        list.append(allocator, b1)?;
    } else if (code < 0x10000) {
        const b0: u8 = @as(u8, @intCast(0xE0 | (code >> 12)));
        const b1: u8 = @as(u8, @intCast(0x80 | ((code >> 6) & 0x3F)));
        const b2: u8 = @as(u8, @intCast(0x80 | (code & 0x3F)));
        list.append(allocator, b0)?;
        list.append(allocator, b1)?;
        list.append(allocator, b2)?;
    } else if (code <= 0x10FFFF) {
        const b0: u8 = @as(u8, @intCast(0xF0 | (code >> 18)));
        const b1: u8 = @as(u8, @intCast(0x80 | ((code >> 12) & 0x3F)));
        const b2: u8 = @as(u8, @intCast(0x80 | ((code >> 6) & 0x3F)));
        const b3: u8 = @as(u8, @intCast(0x80 | (code & 0x3F)));
        list.append(allocator, b0)?;
        list.append(allocator, b1)?;
        list.append(allocator, b2)?;
        list.append(allocator, b3)?;
    } else {
        list.append(allocator, 0xEF)?;
        list.append(allocator, 0xBF)?;
        list.append(allocator, 0xBD)?;
    }
}

fn it_countCodepoints(text: []const u8): usize {
    let count: usize = 0;
    let i: usize = 0;
    while (i < text.len) {
        const step = it_decodeUtf8(text, i);
        if (step.len == 0) break;
        i += step.len;
        count += 1;
    }
    return count;
}

fn it_asciiLowerByte(b: u8): u8 {
    if (b >= 'A' && b <= 'Z') {
        return b + 32;
    }
    return b;
}

fn it_eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (it_asciiLowerByte(a[i]) != it_asciiLowerByte(b[i])) {
            return false;
        }
    }
    return true;
}

fn it_isCombiningMark(code: u32): bool {
    return (code >= 0x0300 && code <= 0x036F)
        || (code >= 0x1AB0 && code <= 0x1AFF)
        || (code >= 0x1DC0 && code <= 0x1DFF)
        || (code >= 0x20D0 && code <= 0x20FF)
        || (code >= 0xFE20 && code <= 0xFE2F);
}

fn it_isAlphabetic(code: u32): bool {
    if ((code >= 'A' && code <= 'Z') || (code >= 'a' && code <= 'z')) {
        return true;
    }
    if ((code >= 0x00C0 && code <= 0x00D6)
        || (code >= 0x00D8 && code <= 0x00F6)
        || (code >= 0x00F8 && code <= 0x02FF))
    {
        return true;
    }
    if ((code >= 0x0370 && code <= 0x052F) || (code >= 0x1E00 && code <= 0x1FFF)) {
        return true;
    }
    return false;
}

fn it_isAlphanumeric(code: u32): bool {
    if (code >= '0' && code <= '9') return true;
    return it_isAlphabetic(code);
}

fn it_toUpperCodepoint(code: u32): u32 {
    if (code >= 'a' && code <= 'z') {
        return code - 32;
    }
    if ((code >= 0x00E0 && code <= 0x00F6) || (code >= 0x00F8 && code <= 0x00FE)) {
        return code - 32;
    }
    if (code >= 0x0430 && code <= 0x044F) {
        return code - 32;
    }
    return code;
}

fn it_toLowerCodepoint(code: u32): u32 {
    if (code >= 'A' && code <= 'Z') {
        return code + 32;
    }
    if ((code >= 0x00C0 && code <= 0x00D6) || (code >= 0x00D8 && code <= 0x00DE)) {
        return code + 32;
    }
    if (code >= 0x0410 && code <= 0x042F) {
        return code + 32;
    }
    return code;
}

fn it_maxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn it_minF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn it_clampF32(v: f32, lo: f32, hi: f32): f32 {
    let out = v;
    if (out < lo) out = lo;
    if (out > hi) out = hi;
    return out;
}

// ============================================================================
// 1. CSS Text 3 Whitespace Normalization & Text Transform (text_normalization.rs)
// ============================================================================

pub enum TextWhiteSpaceCollapse: u8 {
    Collapse = 0,
    Preserve = 1,
    PreserveBreaks = 2,
    BreakSpaces = 3,

    static fn fromStylo(ws: stylo.WhiteSpaceKind): TextWhiteSpaceCollapse {
        switch (ws) {
            .Normal, .NoWrap => return .Collapse,
            .Pre, .PreWrap => return .Preserve,
            .PreLine => return .PreserveBreaks,
        }
    }
}

pub enum TextTransformMode: u8 {
    None = 0,
    Uppercase = 1,
    Lowercase = 2,
    Capitalize = 3,

    static fn fromStylo(tt: stylo.TextTransformKind): TextTransformMode {
        switch (tt) {
            .None => return .None,
            .Uppercase => return .Uppercase,
            .Lowercase => return .Lowercase,
            .Capitalize => return .Capitalize,
        }
    }
}

pub enum AnonymousInlineRunRole: u8 {
    MixedFlow = 0,
    FlexItem = 1,
    GridItem = 2,
}

pub enum TextCharacterKind: u8 {
    Collapsible = 0,
    ForcedBreak = 1,
    Preserved = 2,
}

pub struct ClassifiedTextCharacter {
    kind: TextCharacterKind = .Preserved,
    codepoint: u32 = 0,
    segment_break: bool = false,
    preserve_pending: bool = false,
    break_after: bool = false,
}

pub struct TextTransformState {
    word_start: bool = true,

    fn reset(*_) {
        _.word_start = true;
    }

    /// Observe source codepoints before whitespace folding or control filtering.
    /// Mirrors `TextTransformState::transform` in text_normalization.rs L96-112.
    fn transformCodepoint(*_, code: u32, mode: TextTransformMode): u32 {
        let out: u32 = code;
        switch (mode) {
            .None => {
                out = code;
            },
            .Uppercase => {
                out = it_toUpperCodepoint(code);
            },
            .Lowercase => {
                out = it_toLowerCodepoint(code);
            },
            .Capitalize => {
                if (_.word_start && it_isAlphabetic(code)) {
                    out = it_toUpperCodepoint(code);
                }
            },
        }
        if (it_isAlphanumeric(code)) {
            _.word_start = false;
        } else if (!it_isCombiningMark(code)) {
            _.word_start = true;
        }
        return out;
    }
}

/// Classifies a single Unicode codepoint under CSS `white-space-collapse` rules
/// (1:1 port of `classify_text_character` in text_normalization.rs L121-144).
pub fn classifyTextCharacter(code: u32, mode: TextWhiteSpaceCollapse): ClassifiedTextCharacter {
    const segment_break: bool = code == '\n' || code == '\r' || code == 0x000C;
    const collapsible: bool = code == ' ' || code == '\t' || segment_break;
    switch (mode) {
        .Collapse => {
            if (collapsible) {
                return ClassifiedTextCharacter{
                    kind: .Collapsible,
                    codepoint: code,
                    segment_break: segment_break,
                    preserve_pending: false,
                    break_after: false,
                };
            }
        },
        .PreserveBreaks => {
            if (segment_break) {
                return ClassifiedTextCharacter{
                    kind: .ForcedBreak,
                    codepoint: '\n',
                    segment_break: true,
                    preserve_pending: false,
                    break_after: false,
                };
            }
            if (collapsible) {
                return ClassifiedTextCharacter{
                    kind: .Collapsible,
                    codepoint: code,
                    segment_break: false,
                    preserve_pending: false,
                    break_after: false,
                };
            }
        },
        .Preserve, .BreakSpaces => {
            if (segment_break) {
                return ClassifiedTextCharacter{
                    kind: .ForcedBreak,
                    codepoint: '\n',
                    segment_break: true,
                    preserve_pending: true,
                    break_after: false,
                };
            }
        },
    }
    return ClassifiedTextCharacter{
        kind: .Preserved,
        codepoint: code,
        segment_break: false,
        preserve_pending: false,
        break_after: mode == .BreakSpaces && code == ' ',
    };
}

pub fn textContainsOnlyCssWhitespace(text: []const u8): bool {
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        const b = text[i];
        if (b != ' ' && b != '\t' && b != '\n' && b != '\r' && b != 0x0C) {
            return false;
        }
    }
    return true;
}

pub fn whitespaceTextIsIgnorable(text: []const u8, mode: TextWhiteSpaceCollapse): bool {
    if (text.len == 0) return true;
    if (!textContainsOnlyCssWhitespace(text)) return false;
    switch (mode) {
        .Collapse => return true,
        .PreserveBreaks => {
            let i: usize = 0;
            while (i < text.len) : (i += 1) {
                const b = text[i];
                if (b == '\n' || b == '\r' || b == 0x0C) return false;
            }
            return true;
        },
        .Preserve, .BreakSpaces => return false,
    }
}

pub fn textIsIgnorableInAnonymousRun(
    text: []const u8,
    mode: TextWhiteSpaceCollapse,
    run_role: AnonymousInlineRunRole,
): bool {
    switch (run_role) {
        .MixedFlow => return whitespaceTextIsIgnorable(text, mode),
        .FlexItem, .GridItem => return textContainsOnlyCssWhitespace(text),
    }
}

/// Normalizes CSS whitespace (`Normal`/`NoWrap`/`Pre`/`PreWrap`/`PreLine`) and applies
/// CSS `text-transform` (`None`/`Uppercase`/`Lowercase`/`Capitalize`) into a newly allocated buffer.
pub fn normalizeWhitespace(
    allocator: std.mem.Allocator,
    raw: []const u8,
    ws: stylo.WhiteSpaceKind,
    transform: stylo.TextTransformKind,
): []u8! {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    errdefer out.deinit(allocator);
    if (raw.len == 0) {
        return out.toOwnedSlice(allocator)?;
    }
    out.ensureTotalCapacity(allocator, raw.len)?;

    const mode = TextWhiteSpaceCollapse.fromStylo(ws);
    const tt = TextTransformMode.fromStylo(transform);
    let tf_state = TextTransformState{};

    let pending_space: bool = false;
    let at_line_start: bool = true;
    let i: usize = 0;

    while (i < raw.len) {
        const step = it_decodeUtf8(raw, i);
        if (step.len == 0) break;
        i += step.len;

        // Normalize CRLF into a single segment break.
        if (step.code == '\r' && i < raw.len && raw[i] == '\n') {
            i += 1;
        }

        const classified = classifyTextCharacter(step.code, mode);
        switch (classified.kind) {
            .Collapsible => {
                // Feed space to transform state so word boundaries stay accurate.
                * = tf_state.transformCodepoint(' ', tt);
                if (mode == .PreserveBreaks && at_line_start) {
                    // CSS Text 3: collapsible spaces immediately after a forced break are removed.
                    continue;
                }
                pending_space = true;
            },
            .ForcedBreak => {
                * = tf_state.transformCodepoint('\n', tt);
                if (classified.preserve_pending && pending_space) {
                    out.append(allocator, ' ')?;
                }
                pending_space = false;
                out.append(allocator, '\n')?;
                at_line_start = true;
            },
            .Preserved => {
                const mapped = tf_state.transformCodepoint(classified.codepoint, tt);
                if (pending_space) {
                    out.append(allocator, ' ')?;
                    pending_space = false;
                }
                it_appendUtf8(&out, allocator, mapped)?;
                at_line_start = false;
            },
        }
    }

    if (pending_space) {
        // In Collapse mode, trailing collapsible whitespace collapses to a single space
        // (matching inter-run whitespace preservation in inline formatting contexts).
        if (mode == .Collapse) {
            out.append(allocator, ' ')?;
        }
    }

    return out.toOwnedSlice(allocator)?;
}

// ============================================================================
// 2. Parley-Backed Inline Text Measurement & Line Clamp (inline.rs + line_clamp.rs)
// ============================================================================

pub struct TextMeasureResult {
    width: f32 = 0.0,
    height: f32 = 0.0,
    min_content_width: f32 = 0.0,
    max_content_width: f32 = 0.0,
    last_line_width: f32 = 0.0,
    line_count: u32 = 0,
    first_baseline: f32 = 0.0,
    last_baseline: f32 = 0.0,
    clamped: bool = false,
}

pub struct LineClampReservation {
    line_index: u32 = 0,
    marker_width: f32 = 0.0,
    should_clamp: bool = false,
}

fn it_isCjkCodepoint(code: u32): bool {
    return (code >= 0x2E80 && code <= 0x2EFF)
        || (code >= 0x3000 && code <= 0x303F)
        || (code >= 0x3040 && code <= 0x309F)
        || (code >= 0x30A0 && code <= 0x30FF)
        || (code >= 0x3100 && code <= 0x312F)
        || (code >= 0x3130 && code <= 0x318F)
        || (code >= 0x3400 && code <= 0x4DBF)
        || (code >= 0x4E00 && code <= 0x9FFF)
        || (code >= 0xAC00 && code <= 0xD7AF)
        || (code >= 0xF900 && code <= 0xFAFF)
        || (code >= 0xFE30 && code <= 0xFE4F)
        || (code >= 0xFF01 && code <= 0xFF60)
        || (code >= 0xFFE0 && code <= 0xFFE6)
        || (code >= 0x20000 && code <= 0x2FA1F);
}

fn it_isEmojiCodepoint(code: u32): bool {
    return (code >= 0x1F300 && code <= 0x1F5FF)
        || (code >= 0x1F600 && code <= 0x1F64F)
        || (code >= 0x1F680 && code <= 0x1F6FF)
        || (code >= 0x1F700 && code <= 0x1F77F)
        || (code >= 0x1F900 && code <= 0x1F9FF)
        || (code >= 0x1FA00 && code <= 0x1FAFF)
        || (code >= 0x2600 && code <= 0x26FF)
        || (code >= 0x2700 && code <= 0x27BF)
        || (code >= 0x1F1E6 && code <= 0x1F1FF);
}

fn it_isCombiningOrControl(code: u32): bool {
    if ((code >= 0x0300 && code <= 0x036F)
        || (code >= 0x1AB0 && code <= 0x1AFF)
        || (code >= 0x1DC0 && code <= 0x1DFF)
        || (code >= 0x20D0 && code <= 0x20FF)
        || (code >= 0xFE00 && code <= 0xFE0F)
        || (code >= 0xFE20 && code <= 0xFE2F)
        || (code >= 0xE0100 && code <= 0xE01EF)) return true;
    if ((code >= 0x202A && code <= 0x202E)
        || (code >= 0x2066 && code <= 0x2069)
        || code == 0x200E
        || code == 0x200F
        || code == 0x061C) return true;
    return code == 0x200B
        || code == 0x200C
        || code == 0x200D
        || code == 0xFEFF
        || code == 0x00AD;
}

fn it_codepointAdvance(code: u32, style: *const ParleyTextStyle): f32 {
    if (code == '\n' || code == '\r') return 0.0;
    if (it_isCombiningOrControl(code)) return 0.0;
    if (style.font_size == 0.0) return 0.0;
    const font_size: f32 = if (style.font_size > 0.0) style.font_size else 16.0;
    let adv: f32 = 0.0;
    const wf_r = style.webfont.advanceRatioForCodepoint(code);
    if (style.webfont.is_ahem && wf_r > 0.0) {
        adv = font_size * wf_r;
    } else if (it_isEmojiCodepoint(code)) {
        adv = font_size * 1.25;
    } else if (it_isCjkCodepoint(code)) {
        adv = font_size;
    } else if (wf_r > 0.0) {
        adv = font_size * wf_r;
    } else if (!style.is_monospace && code == ' ') {
        adv = font_size * 0.25;
    } else {
        adv = parley.fallbackAdvanceForCodepoint(code, font_size, style.is_monospace);
    }
    if (style.synthetic_bold && code != ' ' && code != '\t' && code != 0x00A0) {
        adv *= 1.04;
    }
    if (style.font_weight.value != 400.0 && code != ' ' && code != '\t' && code != 0x00A0) {
        adv *= 1.0 + (style.font_weight.value - 400.0) * 0.00015;
    }
    adv += style.letter_spacing;
    if (code == 0x20 || code == 0x09 || code == 0x00A0) {
        adv += style.word_spacing;
    }
    if (adv < 0.0) adv = 0.0;
    return adv;
}

/// Measures the inline advance of the U+2026 ellipsis marker used by `-webkit-line-clamp`
/// (aligned with `InlineLineClamp::new` in line_clamp.rs L22-37).
pub fn measureEllipsisWidth(style: *const ParleyTextStyle): f32 {
    return it_codepointAdvance(ELLIPSIS_CODEPOINT, style);
}

/// Computes the line-clamp ellipsis reservation on the final visible line
/// (aligned with `InlineLineClamp::marker_reservation` in line_clamp.rs L40-50).
pub fn computeLineClampReservation(
    total_lines: u32,
    line_clamp: u32,
    available_width: f32,
    style: *const ParleyTextStyle,
): LineClampReservation {
    if (line_clamp == 0 || total_lines <= line_clamp) {
        return LineClampReservation{
            line_index: 0,
            marker_width: 0.0,
            should_clamp: false,
        };
    }
    const marker_w = measureEllipsisWidth(style);
    if (marker_w > 0.0 && marker_w <= available_width) {
        return LineClampReservation{
            line_index: line_clamp - 1,
            marker_width: marker_w,
            should_clamp: true,
        };
    }
    return LineClampReservation{
        line_index: line_clamp - 1,
        marker_width: 0.0,
        should_clamp: true,
    };
}

fn it_isSpaceLike(code: u32): bool {
    return code == ' ' || code == '\t';
}

/// Conditional Japanese Starters (UAX #14 CJ, CSS Text 3 §5.3).
fn it_isCjStarter(cp: u32): bool {
    if (cp >= 0x31F0 && cp <= 0x31FF) return true;
    if (cp >= 0xFF67 && cp <= 0xFF70) return true;
    switch (cp) {
        0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063,
        0x3083, 0x3085, 0x3087, 0x308E, 0x3095, 0x3096,
        0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3,
        0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F5, 0x30F6,
        0x30FC => return true,
        else => return false,
    }
}

/// Centered punctuation marks (CSS Text 3 §5.3).
fn it_isCenteredPunct(cp: u32): bool {
    switch (cp) {
        0x30FB, 0xFF1A, 0xFF1B, 0xFF65,
        0x203C, 0x2047, 0x2048, 0x2049,
        0xFF01, 0xFF1F => return true,
        else => return false,
    }
}

/// Postfix characters with East Asian Width A, F, or W (CSS Text 3 §5.3).
fn it_isEaPostfix(cp: u32): bool {
    switch (cp) {
        0x00B0, 0x2030, 0x2032, 0x2033, 0x2035,
        0x2103, 0x2109, 0xFE6A, 0xFF05, 0xFFE0 => return true,
        else => return false,
    }
}

/// Prefix characters with East Asian Width A, F, or W (CSS Text 3 §5.3).
fn it_isEaPrefix(cp: u32): bool {
    switch (cp) {
        0x00B1, 0x20AC, 0x2116, 0xFE69,
        0xFF04, 0xFFE1, 0xFFE5, 0xFFE6 => return true,
        else => return false,
    }
}

/// Inseparable characters (UAX #14 IN, CSS Text 3 §5.3).
fn it_isInseparable(cp: u32): bool {
    return cp == 0x2024 || cp == 0x2025 || cp == 0x2026;
}

/// Iteration marks (CSS Text 3 §5.3).
fn it_isIterationMark(cp: u32): bool {
    switch (cp) {
        0x3005, 0x303B, 0x309D, 0x309E, 0x30FD, 0x30FE => return true,
        else => return false,
    }
}

/// Japanese/Chinese hyphens (CSS Text 3 §5.3).
fn it_isCjkHyphen(cp: u32): bool {
    return cp == 0x2010 || cp == 0x2013 || cp == 0x301C || cp == 0x30A0;
}

/// CSS Text 3 §5.3 `line-break` aware soft break opportunity check.
/// `style.line_break`: 0=auto, 1=loose, 2=normal, 3=strict, 4=anywhere.
fn it_isSoftBreakAllowedBetween(
    prev_code: u32,
    next_code: u32,
    style: *const ParleyTextStyle,
    prev_was_sp: bool,
): bool {
    if (style.line_break == 4) return true; // line-break: anywhere
    if (prev_was_sp) return true;
    const lb = style.line_break;
    const is_cjk_lang = style.is_cjk_lang;
    const is_loose = (lb == 1);
    const is_strict = (lb == 3);

    // CSS Text 3 §5.3: Conditional Japanese Starters (CJ)
    if (it_isCjStarter(next_code)) {
        if (is_strict) return false;
        if (style.word_break != .KeepAll && (it_isCjkCodepoint(prev_code) || it_isCjStarter(prev_code))) return true;
    }
    // CSS Text 3 §5.3: Centered Punctuation Marks
    if (it_isCenteredPunct(next_code)) {
        if (is_loose && is_cjk_lang && style.word_break != .KeepAll) return true;
        return false;
    }
    // CSS Text 3 §5.3: Postfix characters with East Asian Width A/F/W
    if (it_isEaPostfix(next_code)) {
        if (is_loose && is_cjk_lang && style.word_break != .KeepAll) return true;
        return false;
    }
    // CSS Text 3 §5.3: Prefix characters with East Asian Width A/F/W
    if (it_isEaPrefix(next_code)) {
        if (is_cjk_lang && !is_loose) return false;
        if (style.word_break != .KeepAll && it_isCjkCodepoint(prev_code)) return true;
    }
    // CSS Text 3 §5.3: Inseparable characters & Iteration marks
    if (it_isInseparable(next_code) || it_isIterationMark(next_code)) {
        if (is_loose && style.word_break != .KeepAll) return true;
        return false;
    }
    // CSS Text 3 §5.3: Hyphens before line break
    if (it_isCjkHyphen(next_code)) {
        if (is_loose && is_cjk_lang && style.word_break != .KeepAll) return true;
        return false;
    }
    // Allow break after CJ/PR/PO/CPM before a following CJK ideograph
    if (style.word_break != .KeepAll && it_isCjkCodepoint(next_code)
        && (it_isCjStarter(prev_code) || it_isCenteredPunct(prev_code) || it_isEaPostfix(prev_code) || it_isEaPrefix(prev_code)))
    {
        return true;
    }
    return parley.isSoftBreakAllowedBetween(prev_code, next_code, style.word_break, prev_was_sp);
}

fn it_tabAdvance(pos: f32, style: *const ParleyTextStyle): f32 {
    const space_adv = it_codepointAdvance(' ', style);
    const tab_w: f32 = if (style.tab_size_is_length)
        style.tab_size
    else
        (if (style.tab_size >= 0.0) style.tab_size else 8.0) * space_adv;
    if (tab_w <= 0.001) return 0.0;
    const safe_pos = if (pos >= 0.0) pos else 0.0;
    const stop_idx = @floor((safe_pos + 0.0001) / tab_w) + 1.0;
    const delta = stop_idx * tab_w - safe_pos;
    return if (delta > 0.001) delta else tab_w;
}

/// Measures inline text layout, intrinsic min/max-content widths, soft/hard line breaking,
/// baselines, and `-webkit-line-clamp` truncation using Parley font metrics and UAX #14 rules.
pub fn measureInlineText(
    text: []const u8,
    style: *const ParleyTextStyle,
    max_width: f32?,
    line_clamp: u32,
): TextMeasureResult {
    if (text.len == 0) {
        return TextMeasureResult{};
    }

    const font_size: f32 = if (style.font_size >= 0.0 && std.math.isFinite(style.font_size)) style.font_size else 16.0;
    const has_wf_vmetrics: bool = (style.wf_ascent_ratio > 0.0 || style.wf_descent_ratio > 0.0);
    const nat_ascent: f32 = if (has_wf_vmetrics)
        font_size * style.wf_ascent_ratio
    else if (style.is_monospace)
        @round(font_size * 0.80)
    else
        @round(font_size * (17.0 / 16.0));
    const nat_descent: f32 = if (has_wf_vmetrics)
        font_size * style.wf_descent_ratio
    else if (style.is_monospace)
        @round(font_size * 0.20)
    else
        @round(font_size * (5.0 / 16.0));
    const nat_line_gap: f32 = if (has_wf_vmetrics)
        font_size * style.wf_line_gap_ratio
    else
        0.0;
    const line_height: f32 = if (!style.line_height_is_normal && style.line_height_px >= 0.0)
        style.line_height_px
    else
        nat_ascent + nat_descent + nat_line_gap;
    const half_leading: f32 = (line_height - (nat_ascent + nat_descent)) * 0.5;
    const baseline_in_line: f32 = half_leading + nat_ascent;

    const allow_wrap: bool = style.text_wrap_mode == .Wrap
        && style.white_space != .NoWrap
        && style.white_space != .Pre;
    const break_all: bool = style.word_break == .BreakAll
        || style.overflow_wrap == .Anywhere;
    const break_word_overflow: bool = style.overflow_wrap == .BreakWord
        || style.overflow_wrap == .Anywhere
        || style.word_break == .BreakAll;
    const preserve_trailing_space: bool = style.white_space == .Pre
        || style.white_space == .PreWrap
        || style.white_space_collapse == .Preserve;

    // Pass 1: Compute intrinsic min-content and max-content widths across explicit lines.
    let max_content_w: f32 = 0.0;
    let min_content_w: f32 = 0.0;
    {
        let seg_visible_w: f32 = 0.0;
        let seg_trailing_space_w: f32 = 0.0;
        let atom_w: f32 = 0.0;
        let prev_code: u32 = 0;
        let has_prev: bool = false;
        let prev_was_sp: bool = false;

        let idx: usize = 0;
        while (idx < text.len) {
            const step = it_decodeUtf8(text, idx);
            if (step.len == 0) break;
            idx += step.len;

            if (step.code == '\r' && idx < text.len && text[idx] == '\n') {
                idx += 1;
            }
            if (step.code == '\n' || step.code == '\r') {
                const seg_w = if (preserve_trailing_space)
                    seg_visible_w + seg_trailing_space_w
                else
                    seg_visible_w;
                if (seg_w > max_content_w) max_content_w = seg_w;
                if (atom_w > min_content_w) min_content_w = atom_w;
                seg_visible_w = 0.0;
                seg_trailing_space_w = 0.0;
                atom_w = 0.0;
                has_prev = false;
                prev_was_sp = false;
                continue;
            }

            const adv = if (step.code == '\t' && preserve_trailing_space)
                it_tabAdvance(seg_visible_w + seg_trailing_space_w, style)
            else
                it_codepointAdvance(step.code, style);
            if (it_isSpaceLike(step.code)) {
                seg_trailing_space_w += adv;
                if (atom_w > min_content_w) min_content_w = atom_w;
                atom_w = 0.0;
                prev_code = step.code;
                has_prev = true;
                prev_was_sp = true;
                continue;
            }

            // Non-space character commits any pending space into the segment width.
            seg_visible_w += seg_trailing_space_w + adv;
            seg_trailing_space_w = 0.0;

            if (allow_wrap) {
                if (break_all) {
                    if (adv > min_content_w) min_content_w = adv;
                    atom_w = 0.0;
                } else {
                    const can_break = has_prev
                        && it_isSoftBreakAllowedBetween(prev_code, step.code, style, prev_was_sp);
                    if (can_break) {
                        if (atom_w > min_content_w) min_content_w = atom_w;
                        atom_w = adv;
                    } else {
                        atom_w += adv;
                    }
                }
            }

            prev_code = step.code;
            has_prev = true;
            prev_was_sp = false;
        }

        const final_seg_w = if (preserve_trailing_space)
            seg_visible_w + seg_trailing_space_w
        else
            seg_visible_w;
        if (final_seg_w > max_content_w) max_content_w = final_seg_w;
        if (atom_w > min_content_w) min_content_w = atom_w;
    }

    if (!allow_wrap) {
        min_content_w = max_content_w;
    } else if (min_content_w > max_content_w) {
        min_content_w = max_content_w;
    }

    // Pass 2: Perform actual line breaking under `max_width` and track line-clamp metrics.
    const LINE_WRAP_EPS: f32 = 1.0e-3;
    const has_limit: bool = allow_wrap && max_width != null;
    const limit_w: f32 = if (mw := max_width)
        it_maxF32(mw, 0.0) + LINE_WRAP_EPS
    else
        std.math.inf(f32);

    let line_count: u32 = 1;
    let cur_line_w: f32 = 0.0;
    let pending_sp_w: f32 = 0.0;
    let word_w: f32 = 0.0;
    let all_max_w: f32 = 0.0;
    let clamped_max_w: f32 = 0.0;

    let prev_code: u32 = 0;
    let has_prev: bool = false;
    let prev_was_sp: bool = false;

    let i: usize = 0;
    while (i < text.len) {
        const step = it_decodeUtf8(text, i);
        if (step.len == 0) break;
        i += step.len;

        if (step.code == '\r' && i < text.len && text[i] == '\n') {
            i += 1;
        }

        if (step.code == '\n' || step.code == '\r') {
            // Flush pending word onto current (or wrapped) line.
            if (word_w > 0.0) {
                if (has_limit && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > limit_w) {
                    if (cur_line_w > all_max_w) all_max_w = cur_line_w;
                    if (line_clamp == 0 || line_count <= line_clamp) {
                        if (cur_line_w > clamped_max_w) clamped_max_w = cur_line_w;
                    }
                    line_count += 1;
                    cur_line_w = word_w;
                } else {
                    cur_line_w += pending_sp_w + word_w;
                }
                word_w = 0.0;
                pending_sp_w = 0.0;
            } else if (preserve_trailing_space && pending_sp_w > 0.0) {
                cur_line_w += pending_sp_w;
                pending_sp_w = 0.0;
            } else {
                pending_sp_w = 0.0;
            }

            if (cur_line_w > all_max_w) all_max_w = cur_line_w;
            if (line_clamp == 0 || line_count <= line_clamp) {
                if (cur_line_w > clamped_max_w) clamped_max_w = cur_line_w;
            }
            line_count += 1;
            cur_line_w = 0.0;
            has_prev = false;
            prev_was_sp = false;
            continue;
        }

        const adv = if (step.code == '\t' && preserve_trailing_space)
            it_tabAdvance(cur_line_w + pending_sp_w + word_w, style)
        else
            it_codepointAdvance(step.code, style);

        if (it_isSpaceLike(step.code)) {
            if (word_w > 0.0) {
                if (has_limit && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > limit_w) {
                    if (cur_line_w > all_max_w) all_max_w = cur_line_w;
                    if (line_clamp == 0 || line_count <= line_clamp) {
                        if (cur_line_w > clamped_max_w) clamped_max_w = cur_line_w;
                    }
                    line_count += 1;
                    cur_line_w = word_w;
                } else {
                    cur_line_w += pending_sp_w + word_w;
                }
                word_w = 0.0;
                pending_sp_w = adv;
            } else {
                pending_sp_w += adv;
            }
            prev_code = step.code;
            has_prev = true;
            prev_was_sp = true;
            continue;
        }

        // Check soft break opportunity before this non-space character.
        const soft_break_before: bool = has_limit && (
            break_all
            || (has_prev && !prev_was_sp && it_isSoftBreakAllowedBetween(prev_code, step.code, style, false))
        );

        if (soft_break_before && word_w > 0.0) {
            if (cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > limit_w) {
                if (cur_line_w > all_max_w) all_max_w = cur_line_w;
                if (line_clamp == 0 || line_count <= line_clamp) {
                    if (cur_line_w > clamped_max_w) clamped_max_w = cur_line_w;
                }
                line_count += 1;
                cur_line_w = word_w;
            } else {
                cur_line_w += pending_sp_w + word_w;
            }
            word_w = 0.0;
            pending_sp_w = 0.0;
        }

        // Handle overflow-wrap: break-word / anywhere / break-all when a single word exceeds `limit_w`.
        if (has_limit && break_word_overflow && word_w > 0.0 && cur_line_w == 0.0 && word_w + adv > limit_w) {
            if (word_w > all_max_w) all_max_w = word_w;
            if (line_clamp == 0 || line_count <= line_clamp) {
                if (word_w > clamped_max_w) clamped_max_w = word_w;
            }
            line_count += 1;
            word_w = adv;
            pending_sp_w = 0.0;
        } else if (has_limit && break_all && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w + adv > limit_w) {
            const committed_w = cur_line_w + (if (word_w > 0.0) pending_sp_w + word_w else 0.0);
            if (committed_w > all_max_w) all_max_w = committed_w;
            if (line_clamp == 0 || line_count <= line_clamp) {
                if (committed_w > clamped_max_w) clamped_max_w = committed_w;
            }
            line_count += 1;
            cur_line_w = 0.0;
            pending_sp_w = 0.0;
            word_w = adv;
        } else {
            word_w += adv;
        }

        prev_code = step.code;
        has_prev = true;
        prev_was_sp = false;
    }

    // Flush remaining word / trailing whitespace on final line.
    if (word_w > 0.0) {
        if (has_limit && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > limit_w) {
            if (cur_line_w > all_max_w) all_max_w = cur_line_w;
            if (line_clamp == 0 || line_count <= line_clamp) {
                if (cur_line_w > clamped_max_w) clamped_max_w = cur_line_w;
            }
            line_count += 1;
            cur_line_w = word_w;
        } else {
            cur_line_w += pending_sp_w + word_w;
        }
    } else if (preserve_trailing_space && pending_sp_w > 0.0) {
        cur_line_w += pending_sp_w;
    }

    if (cur_line_w > all_max_w) all_max_w = cur_line_w;
    if (line_clamp == 0 || line_count <= line_clamp) {
        if (cur_line_w > clamped_max_w) clamped_max_w = cur_line_w;
    }

    const is_clamped: bool = line_clamp > 0 && line_count > line_clamp;
    const effective_lines: u32 = if (is_clamped) line_clamp else line_count;
    let final_width: f32 = if (is_clamped) clamped_max_w else all_max_w;
    if (is_clamped) {
        const resv = computeLineClampReservation(line_count, line_clamp, limit_w, style);
        if (resv.should_clamp && resv.marker_width > 0.0 && !has_limit) {
            final_width += resv.marker_width;
        }
    }

    const total_height: f32 = @as(f32, @floatFromInt(effective_lines)) * line_height;
    const last_baseline: f32 = @as(f32, @floatFromInt(effective_lines - 1)) * line_height + baseline_in_line;

    return TextMeasureResult{
        width: final_width,
        height: total_height,
        min_content_width: min_content_w,
        max_content_width: max_content_w,
        last_line_width: cur_line_w,
        line_count: effective_lines,
        first_baseline: baseline_in_line,
        last_baseline: last_baseline,
        clamped: is_clamped,
    };
}

// ============================================================================
// 3. Replaced Element Intrinsic & Concrete Sizing (replaced.rs)
// ============================================================================

pub struct IntrinsicSizeInfo {
    width: f32? = null,
    height: f32? = null,
    aspect_ratio: f32? = null,
}

enum ConstraintViolation: u8 {
    None = 0,
    Min = 1,
    Max = 2,
}

fn it_validDim(v: f32?): f32? {
    if (val := v) {
        if (std.math.isFinite(val) && val >= 0.0) {
            return val;
        }
    }
    return null;
}

fn it_validRatio(v: f32?): f32? {
    if (val := v) {
        if (std.math.isFinite(val) && val > 0.0) {
            return val;
        }
    }
    return null;
}

fn it_deriveRatio(w: f32?, h: f32?): f32? {
    if (wv := w) {
        if (hv := h) {
            if (wv > 0.0 && hv > 0.0) {
                return wv / hv;
            }
        }
    }
    return null;
}

fn it_concreteObjectSize(
    w: f32?,
    h: f32?,
    ratio: f32?,
    default_w: f32,
    default_h: f32,
): [2]f32 {
    if (wv := w) {
        if (hv := h) {
            const out: [2]f32 = [wv, hv];
            return out;
        }
        if (r := ratio) {
            const out: [2]f32 = [wv, wv / r];
            return out;
        }
        const out: [2]f32 = [wv, default_h];
        return out;
    }
    if (hv := h) {
        if (r := ratio) {
            const out: [2]f32 = [hv * r, hv];
            return out;
        }
        const out: [2]f32 = [default_w, hv];
        return out;
    }
    if (r := ratio) {
        if (default_w > 0.0 && default_h > 0.0) {
            const w_at_def_h = default_h * r;
            if (w_at_def_h <= default_w) {
                const out: [2]f32 = [w_at_def_h, default_h];
                return out;
            } else {
                const out: [2]f32 = [default_w, default_w / r];
                return out;
            }
        }
    }
    const out: [2]f32 = [default_w, default_h];
    return out;
}

/// Resolves intrinsic dimensions and aspect ratio for replaced HTML elements following
/// CSS Images 3 default object sizing rules (`img`/`svg`/`canvas`/`video`/`iframe`/`hr`/`br`,
/// with `300x150` default fallback).
pub fn resolveReplacedIntrinsicSize(
    tag: []const u8,
    attr_width: f32?,
    attr_height: f32?,
    natural_w: f32?,
    natural_h: f32?,
): IntrinsicSizeInfo {
    const aw = it_validDim(attr_width);
    const ah = it_validDim(attr_height);
    const nw = it_validDim(natural_w);
    const nh = it_validDim(natural_h);

    if (it_eqlIgnoreCaseAscii(tag, "br")) {
        return IntrinsicSizeInfo{
            width: 0.0,
            height: 0.0,
            aspect_ratio: null,
        };
    }

    if (it_eqlIgnoreCaseAscii(tag, "hr")) {
        return IntrinsicSizeInfo{
            width: aw ?? nw,
            height: ah ?? nh ?? 2.0,
            aspect_ratio: null,
        };
    }

    // Canvas width/height attributes define the intrinsic bitmap coordinate space independently
    // (replaced.rs L64-74): specifying only width does not scale the default 150px height.
    if (it_eqlIgnoreCaseAscii(tag, "canvas")) {
        const cw: f32 = aw ?? nw ?? DEFAULT_REPLACED_WIDTH;
        const ch: f32 = ah ?? nh ?? DEFAULT_REPLACED_HEIGHT;
        let ratio: f32? = null;
        if (cw > 0.0 && ch > 0.0) {
            ratio = cw / ch;
        }
        return IntrinsicSizeInfo{
            width: cw,
            height: ch,
            aspect_ratio: ratio,
        };
    }

    // Image: natural pixels take priority; HTML width/height attributes provide fallback dimensions
    // and aspect-ratio hint before decode; unloaded images without dimensions default to 0x0.
    if (it_eqlIgnoreCaseAscii(tag, "img")) {
        const ratio = it_deriveRatio(nw, nh) ?? it_deriveRatio(aw, ah);
        const eff_w = nw ?? aw;
        const eff_h = nh ?? ah;
        if (eff_w == null && eff_h == null) {
            return IntrinsicSizeInfo{
                width: 0.0,
                height: 0.0,
                aspect_ratio: ratio,
            };
        }
        const resolved = it_concreteObjectSize(eff_w, eff_h, ratio, 0.0, 0.0);
        return IntrinsicSizeInfo{
            width: resolved[0],
            height: resolved[1],
            aspect_ratio: ratio,
        };
    }

    // SVG / video / iframe / embed / object / generic replaced: 300x150 default object size.
    const is_svg = it_eqlIgnoreCaseAscii(tag, "svg");
    const ratio = it_deriveRatio(nw, nh) ?? it_deriveRatio(aw, ah);
    const eff_w = nw ?? aw;
    const eff_h = nh ?? ah;

    if (is_svg && eff_w == null && eff_h == null) {
        const resolved = it_concreteObjectSize(null, null, ratio, DEFAULT_REPLACED_WIDTH, DEFAULT_REPLACED_HEIGHT);
        return IntrinsicSizeInfo{
            width: resolved[0],
            height: resolved[1],
            aspect_ratio: ratio ?? (DEFAULT_REPLACED_WIDTH / DEFAULT_REPLACED_HEIGHT),
        };
    }

    const resolved = it_concreteObjectSize(eff_w, eff_h, ratio, DEFAULT_REPLACED_WIDTH, DEFAULT_REPLACED_HEIGHT);
    let final_ratio = ratio;
    if (final_ratio == null && resolved[0] > 0.0 && resolved[1] > 0.0) {
        if (it_eqlIgnoreCaseAscii(tag, "video") || is_svg) {
            final_ratio = resolved[0] / resolved[1];
        }
    }
    return IntrinsicSizeInfo{
        width: resolved[0],
        height: resolved[1],
        aspect_ratio: final_ratio,
    };
}

/// Solves the concrete `[width, height]` of a replaced element given its intrinsic sizing info,
/// definite CSS width/height/aspect-ratio, and min/max bounds per CSS 2.1 §10.3.2, §10.4, §10.6.2
/// (1:1 port of the 9-branch constraint table in replaced.rs L452-591).
pub fn computeReplacedConcreteSize(
    info: IntrinsicSizeInfo,
    css_w: f32?,
    css_h: f32?,
    css_ratio: f32?,
    min_w: f32,
    max_w: f32,
    min_h: f32,
    max_h: f32,
): [2]f32 {
    const definite_w = it_validDim(css_w);
    const definite_h = it_validDim(css_h);
    const ratio = it_validRatio(css_ratio)
        ?? it_validRatio(info.aspect_ratio)
        ?? it_deriveRatio(info.width, info.height);

    // Step 1: Resolve unclamped size from CSS size + intrinsic info + aspect ratio.
    let w: f32 = 0.0;
    let h: f32 = 0.0;
    if (dw := definite_w) {
        if (dh := definite_h) {
            w = dw;
            h = dh;
        } else {
            w = dw;
            if (r := ratio) {
                h = dw / r;
            } else {
                h = info.height ?? DEFAULT_REPLACED_HEIGHT;
            }
        }
    } else if (dh := definite_h) {
        h = dh;
        if (r := ratio) {
            w = dh * r;
        } else {
            w = info.width ?? DEFAULT_REPLACED_WIDTH;
        }
    } else {
        const def_w: f32 = info.width ?? DEFAULT_REPLACED_WIDTH;
        const def_h: f32 = info.height ?? DEFAULT_REPLACED_HEIGHT;
        const obj = it_concreteObjectSize(info.width, info.height, ratio, def_w, def_h);
        w = obj[0];
        h = obj[1];
    }

    if (w < 0.0) w = 0.0;
    if (h < 0.0) h = 0.0;

    // Step 2: Normalize min/max bounds (min takes precedence over max per CSS 2.1 §10.4).
    const lo_w: f32 = if (std.math.isFinite(min_w) && min_w > 0.0) min_w else 0.0;
    let hi_w: f32 = if (std.math.isFinite(max_w) && max_w >= 0.0) max_w else std.math.inf(f32);
    if (hi_w < lo_w) hi_w = lo_w;

    const lo_h: f32 = if (std.math.isFinite(min_h) && min_h > 0.0) min_h else 0.0;
    let hi_h: f32 = if (std.math.isFinite(max_h) && max_h >= 0.0) max_h else std.math.inf(f32);
    if (hi_h < lo_h) hi_h = lo_h;

    // Step 3: If no aspect ratio (or both CSS axes are explicitly specified), clamp independently.
    const has_auto_axis: bool = definite_w == null || definite_h == null;
    if (ratio == null || !has_auto_axis) {
        const out: [2]f32 = [
            it_clampF32(w, lo_w, hi_w),
            it_clampF32(h, lo_h, hi_h),
        ];
        return out;
    }

    const r: f32 = ratio.?;

    // Step 4: Classify min/max constraint violations on both axes.
    let w_viol: ConstraintViolation = .None;
    if (w < lo_w) {
        w_viol = .Min;
    } else if (w > hi_w) {
        w_viol = .Max;
    }

    let h_viol: ConstraintViolation = .None;
    if (h < lo_h) {
        h_viol = .Min;
    } else if (h > hi_h) {
        h_viol = .Max;
    }

    // Step 5: 9-branch aspect-ratio coupled constraint resolution (CSS 2.1 §10.4 / replaced.rs L470-590).
    let out_w: f32 = w;
    let out_h: f32 = h;

    if (w_viol == .None && h_viol == .None) {
        out_w = w;
        out_h = h;
    } else if (w_viol == .Max && h_viol == .None) {
        out_w = hi_w;
        out_h = it_maxF32(hi_w / r, lo_h);
    } else if (w_viol == .Min && h_viol == .None) {
        out_w = lo_w;
        out_h = it_minF32(lo_w / r, hi_h);
    } else if (w_viol == .None && h_viol == .Max) {
        out_w = it_maxF32(hi_h * r, lo_w);
        out_h = hi_h;
    } else if (w_viol == .None && h_viol == .Min) {
        out_w = it_minF32(lo_h * r, hi_w);
        out_h = lo_h;
    } else if (w_viol == .Max && h_viol == .Max) {
        const w_scale: f32 = if (w > 0.0) hi_w / w else 0.0;
        const h_scale: f32 = if (h > 0.0) hi_h / h else 0.0;
        if (w_scale <= h_scale) {
            out_w = hi_w;
            out_h = it_maxF32(hi_w / r, lo_h);
        } else {
            out_w = it_maxF32(hi_h * r, lo_w);
            out_h = hi_h;
        }
    } else if (w_viol == .Min && h_viol == .Min) {
        const w_scale: f32 = if (w > 0.0) lo_w / w else std.math.inf(f32);
        const h_scale: f32 = if (h > 0.0) lo_h / h else std.math.inf(f32);
        if (w_scale <= h_scale) {
            out_w = it_minF32(lo_h * r, hi_w);
            out_h = lo_h;
        } else {
            out_w = lo_w;
            out_h = it_minF32(lo_w / r, hi_h);
        }
    } else if (w_viol == .Min && h_viol == .Max) {
        out_w = lo_w;
        out_h = hi_h;
    } else {
        // (Max, Min)
        out_w = hi_w;
        out_h = lo_h;
    }

    const res: [2]f32 = [
        it_maxF32(out_w, 0.0),
        it_maxF32(out_h, 0.0),
    ];
    return res;
}

// ============================================================================
// 4. HTML Form Control Intrinsic Dimensions (form.rs)
// ============================================================================

pub fn selectRowHeight(font_size: f32, line_height: f32): f32 {
    return it_maxF32(line_height, font_size) + 5.0;
}

/// Computes the intrinsic `[width, height]` of HTML form controls (`input`, `button`, `textarea`,
/// `select`, `progress`, `meter`) matching Blink/Moli defaults (`form.rs` L344-462).
pub fn measureFormControl(
    tag: []const u8,
    input_type: []const u8,
    value_text: []const u8,
    placeholder: []const u8,
    font_size: f32,
    cols: u32,
    rows: u32,
): [2]f32 {
    const fs: f32 = if (font_size > 0.0) font_size else 16.0;
    const char_w: f32 = it_maxF32(fs * 0.6, 1.0);
    const line_h: f32 = fs * 1.2;
    const single_line_h: f32 = it_maxF32(line_h, fs);

    if (it_eqlIgnoreCaseAscii(tag, "input")) {
        if (it_eqlIgnoreCaseAscii(input_type, "checkbox") || it_eqlIgnoreCaseAscii(input_type, "radio")) {
            const out: [2]f32 = [13.0, 13.0];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "color")) {
            const out: [2]f32 = [44.0, 23.0];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "range")) {
            const out: [2]f32 = [129.0, 20.0];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "hidden")) {
            const out: [2]f32 = [0.0, 0.0];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "image")) {
            const out: [2]f32 = [DEFAULT_REPLACED_WIDTH, DEFAULT_REPLACED_HEIGHT];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "submit")
            || it_eqlIgnoreCaseAscii(input_type, "reset")
            || it_eqlIgnoreCaseAscii(input_type, "button"))
        {
            const val_chars: usize = it_countCodepoints(value_text);
            let default_len: usize = 0;
            if (it_eqlIgnoreCaseAscii(input_type, "submit")) {
                default_len = 6; // "Submit"
            } else if (it_eqlIgnoreCaseAscii(input_type, "reset")) {
                default_len = 5; // "Reset"
            }
            const eff_chars: usize = if (val_chars > default_len) val_chars else default_len;
            const w: f32 = it_maxF32(@as(f32, @floatFromInt(eff_chars)) * char_w, 40.0);
            const out: [2]f32 = [w, single_line_h];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "file")) {
            const sz: u32 = if (cols > 0) cols else 20;
            const w: f32 = @as(f32, @floatFromInt(sz)) * char_w + 72.0;
            const out: [2]f32 = [w, single_line_h];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "number")) {
            const sz: u32 = if (cols > 0) cols else 20;
            const w: f32 = @as(f32, @floatFromInt(sz)) * char_w + 16.0;
            const out: [2]f32 = [w, single_line_h];
            return out;
        }
        if (it_eqlIgnoreCaseAscii(input_type, "date")
            || it_eqlIgnoreCaseAscii(input_type, "datetime-local")
            || it_eqlIgnoreCaseAscii(input_type, "month")
            || it_eqlIgnoreCaseAscii(input_type, "time")
            || it_eqlIgnoreCaseAscii(input_type, "week"))
        {
            const sz: u32 = if (cols > 0) cols else 14;
            const w: f32 = @as(f32, @floatFromInt(sz)) * char_w;
            const out: [2]f32 = [w, single_line_h];
            return out;
        }
        // Default text-like inputs: text, search, email, password, tel, url, etc.
        const sz: u32 = if (cols > 0) cols else 20;
        const w: f32 = @as(f32, @floatFromInt(sz)) * char_w;
        const out: [2]f32 = [w, single_line_h];
        return out;
    }

    if (it_eqlIgnoreCaseAscii(tag, "textarea")) {
        const eff_cols: u32 = if (cols > 0) cols else 20;
        const eff_rows: u32 = if (rows > 0) rows else 2;
        const w: f32 = @as(f32, @floatFromInt(eff_cols)) * char_w + 15.0;
        const h: f32 = @as(f32, @floatFromInt(eff_rows)) * single_line_h;
        const out: [2]f32 = [w, h];
        return out;
    }

    if (it_eqlIgnoreCaseAscii(tag, "select")) {
        const eff_rows: u32 = if (rows > 0) rows else 1;
        const is_listbox: bool = eff_rows > 1;
        const label = if (value_text.len > 0) value_text else placeholder;
        let chars: usize = it_countCodepoints(label);
        if (cols > 0 && @as(usize, cols) > chars) {
            chars = @as(usize, cols);
        }
        if (chars < 1) chars = 1;
        const gutter: f32 = if (is_listbox) 4.0 else 18.0;
        const row_h: f32 = if (is_listbox) selectRowHeight(fs, line_h) else single_line_h;
        const w: f32 = @as(f32, @floatFromInt(chars)) * char_w + gutter;
        const h: f32 = @as(f32, @floatFromInt(eff_rows)) * row_h;
        const out: [2]f32 = [w, h];
        return out;
    }

    if (it_eqlIgnoreCaseAscii(tag, "progress") || it_eqlIgnoreCaseAscii(tag, "meter")) {
        const out: [2]f32 = [160.0, 16.0];
        return out;
    }

    if (it_eqlIgnoreCaseAscii(tag, "button")) {
        const label = if (value_text.len > 0) value_text else placeholder;
        const chars: usize = it_countCodepoints(label);
        const w: f32 = it_maxF32(@as(f32, @floatFromInt(chars)) * char_w, 40.0);
        const out: [2]f32 = [w, single_line_h];
        return out;
    }

    // Generic form control fallback (replaced.rs L45-48).
    const fallback: [2]f32 = [160.0, 24.0];
    return fallback;
}

// ============================================================================
// 5. List Item Counter & Marker Formatting / Measurement (list.rs)
// ============================================================================

/// HTML list numbering counter supporting `start`, `reversed`, and per-item `value`
/// (1:1 port of `ListCounter` in list.rs L16-40).
pub struct ListCounter {
    value: i32 = 1,
    step: i32 = 1,

    static fn init(start: i32?, reversed: bool, item_count: usize): ListCounter {
        let initial: i32 = 1;
        if (s := start) {
            initial = s;
        } else if (reversed) {
            if (item_count > 2147483647) {
                initial = 2147483647;
            } else {
                initial = @as(i32, @intCast(item_count));
            }
        }
        return ListCounter{
            value: initial,
            step: if (reversed) -1 else 1,
        };
    }

    fn nextValue(*_, explicit_value: i32?): i32 {
        const current: i32 = explicit_value ?? _.value;
        _.value = current +| _.step;
        return current;
    }
}

/// Formats a CSS list-item marker via `stylo.formatListMarker` into `out_buf` (appending
/// the standard trailing marker space when space permits) and measures it with `measureInlineText`.
pub fn formatAndMeasureListMarker(
    kind: stylo.ListStyleTypeKind,
    index: i32,
    style: *const ParleyTextStyle,
    out_buf: []u8,
): TextMeasureResult {
    if (kind == .None) {
        return TextMeasureResult{};
    }

    const raw_marker = stylo.formatListMarker(kind, index, out_buf);
    if (raw_marker.len == 0) {
        return TextMeasureResult{};
    }

    // Ensure the formatted marker plus a trailing space is available in `out_buf` when capacity permits.
    let measured_slice: []const u8 = raw_marker;
    if (out_buf.len >= raw_marker.len + 1) {
        // Copy into out_buf if `raw_marker` points to a static literal (e.g. Disc/Circle/Square).
        const same_ptr: bool = unsafe { @intFromPtr(raw_marker.ptr) == @intFromPtr(out_buf.ptr) };
        if (!same_ptr) {
            let k: usize = 0;
            while (k < raw_marker.len) : (k += 1) {
                out_buf[k] = raw_marker[k];
            }
        }
        out_buf[raw_marker.len] = ' ';
        measured_slice = out_buf[0 .. raw_marker.len + 1];
    }

    return measureInlineText(measured_slice, style, null, 0);
}
