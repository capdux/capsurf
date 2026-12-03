// Source: 1:1 port from _ref/moli/moli-layout/src/paint/{geometry,clip_path,filters,image,text,inline_boxes,table,form_controls,scrollbar,mask,links}.rs | Synced: 2026-12-04
//
// Pure CP paint subsystems complementing `paint_list.cp`:
//   1. geometry.rs      — CSS Backgrounds 3 corner-radius normalization, rounded-rect inset & hit-testing, BoxAreas
//   2. clip_path.rs     — CSS Masking clip-path basic shapes, SVG path commands, ray-cast / winding hit-testing
//   3. filters.rs       — CSS Filter Effects 1 filter chain parser, identity detection, ink outset & color matrix
//   4. image.rs         — CSS Images object-fit / object-position paint plan & unavailable-image fallback
//   5. text.rs          — Text decoration line geometry (solid/double/dashed/dotted/wavy), selection & caret plans
//   6. inline_boxes.rs  — Fragmented inline box (<span>) background/border/radius slices across line breaks
//   7. table.rs         — CSS 2.1 table 6-layer paint order, empty-cells hiding & CollapsedBorderGrid emission
//   8. form_controls.rs — Native form control visual primitives (checkbox, radio, button, text-input, range, progress)
//   9. scrollbar.rs     — Classic & Fluent scrollbar tracks, pill thumbs & pixel-snapped arrow triangles
//  10. mask.rs          — CSS Masking layer specs, composite mode mapping & mask layer emission
//  11. links.rs         — Hyperlink hit-region collection & reverse-order hit-testing for AI Agents / PDF / a11y

import * as stylo from "cap:css/stylo";
import {
    LayoutPoint,
    LayoutSize,
    LayoutRect,
    LayoutTransform2D,
    EdgeSizes,
    LayoutBoxNode,
    MoliLayoutTree,
    NULL_BOX,
    NULL_DOM_NODE,
} from "./layout_model.cp";
import {
    PaintCommandKind,
    PaintCommand,
    PaintList,
} from "./paint_list.cp";
import {
    ScrollbarReservation,
    LayoutScrollbarColors,
    LayoutScrollbarGeometry,
    LayoutScrollbarControls,
    LayoutScrollbarAxis,
    PaintSpace,
    PaintPixelGrid,
} from "./projection.cp";
import {
    DeepTableResult,
    DeepTableCellLayout,
    CollapsedBorderGrid,
    CollapsedBorderSegment,
} from "./table_deep.cp";

// ============================================================================
// Section 0: Shared Constants, Safe Math & Lightweight CSS Value Parsers
// ============================================================================

const PE_EPSILON: f32 = 1.0e-5;
const PE_EPSILON_F64: f64 = 1.0e-9;
const PE_PI_F64: f64 = 3.14159265358979323846;
const PE_PI_F32: f32 = 3.14159265;
const PE_KAPPA: f32 = 0.552_284_8;
const PE_ID_MAT: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];

pub const PE_COLOR_TRANSPARENT: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 0 };
pub const PE_COLOR_BLACK: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 255 };
pub const PE_COLOR_WHITE: stylo.RgbaColor = stylo.RgbaColor{ r: 255, g: 255, b: 255, a: 255 };
pub const PE_COLOR_LIGHT_GRAY: stylo.RgbaColor = stylo.RgbaColor{ r: 211, g: 211, b: 211, a: 255 };
pub const PE_COLOR_MID_GRAY: stylo.RgbaColor = stylo.RgbaColor{ r: 128, g: 128, b: 128, a: 255 };
pub const PE_COLOR_DISABLED_ACCENT: stylo.RgbaColor = stylo.RgbaColor{ r: 209, g: 209, b: 209, a: 255 };
pub const PE_COLOR_BUTTON_FACE: stylo.RgbaColor = stylo.RgbaColor{ r: 239, g: 239, b: 239, a: 255 };
pub const PE_COLOR_BUTTON_BORDER: stylo.RgbaColor = stylo.RgbaColor{ r: 118, g: 118, b: 118, a: 255 };
pub const PE_COLOR_INPUT_BORDER: stylo.RgbaColor = stylo.RgbaColor{ r: 133, g: 133, b: 133, a: 255 };
pub const PE_COLOR_CONTROL_ACCENT: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 117, b: 255, a: 255 };
pub const PE_COLOR_TRACK_BG: stylo.RgbaColor = stylo.RgbaColor{ r: 229, g: 229, b: 229, a: 255 };

// Text selection highlight color from `paint/text.rs`: rgb(180, 213, 255).
pub const TEXT_SELECTION_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 180, g: 213, b: 255, a: 255 };
// Synthetic embolden expansion ratios and cap from `paint/text.rs` (Blitz d788124a).
pub const SYNTHETIC_EMBOLDEN_X_EM: f32 = 0.015_125;
pub const SYNTHETIC_EMBOLDEN_Y_EM: f32 = 0.012_1;
pub const MAX_SYNTHETIC_EMBOLDEN_PX: f32 = 0.3;
pub const CARET_DEFAULT_WIDTH_PX: f32 = 1.5;

// Default Fluent scrollbar palette from `paint/scrollbar.rs`.
pub const DEFAULT_SCROLLBAR_TRACK: stylo.RgbaColor = stylo.RgbaColor{ r: 252, g: 252, b: 252, a: 255 };
pub const DEFAULT_SCROLLBAR_THUMB: stylo.RgbaColor = stylo.RgbaColor{ r: 139, g: 139, b: 139, a: 255 };
pub const FLUENT_BUTTON_LENGTH: f32 = 18.0;
pub const FLUENT_ARROW_SIDE: f32 = 9.0;

fn pe_minF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn pe_maxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn pe_clampF32(v: f32, lo: f32, hi: f32): f32 {
    if (!std.math.isFinite(v)) {
        return lo;
    }
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

fn pe_nonNegF32(v: f32): f32 {
    if (!std.math.isFinite(v) || v <= 0.0) {
        return 0.0;
    }
    return v;
}

fn pe_absF32(v: f32): f32 {
    return if (v < 0.0) -v else v;
}

fn pe_minF64(a: f64, b: f64): f64 {
    return if (a < b) a else b;
}

fn pe_maxF64(a: f64, b: f64): f64 {
    return if (a > b) a else b;
}

fn pe_clampF64(v: f64, lo: f64, hi: f64): f64 {
    if (!std.math.isFinite(v)) {
        return lo;
    }
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

fn pe_nonNegF64(v: f64): f64 {
    if (!std.math.isFinite(v) || v <= 0.0) {
        return 0.0;
    }
    return v;
}

fn pe_absF64(v: f64): f64 {
    return if (v < 0.0) -v else v;
}

fn pe_hypotF64(a: f64, b: f64): f64 {
    return @sqrt(a * a + b * b);
}

fn pe_remEuclidF32(a: f32, b: f32): f32 {
    if (b <= 0.0 || !std.math.isFinite(a) || !std.math.isFinite(b)) {
        return 0.0;
    }
    const r = @mod(a, b);
    return if (r < 0.0) r + b else r;
}

fn pe_rectIsFinite(r: LayoutRect): bool {
    return std.math.isFinite(r.x)
        && std.math.isFinite(r.y)
        && std.math.isFinite(r.width)
        && std.math.isFinite(r.height);
}

fn pe_colorChannelToU8(v: f32): u8 {
    const clamped = pe_clampF32(@round(v), 0.0, 255.0);
    return @as(u8, @intFromFloat(clamped));
}

fn pe_normToU8(v: f32): u8 {
    const clamped = pe_clampF32(@round(v * 255.0), 0.0, 255.0);
    return @as(u8, @intFromFloat(clamped));
}

fn pe_isSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0C;
}

fn pe_asciiLower(ch: u8): u8 {
    if (ch >= 'A' && ch <= 'Z') {
        return ch + 32;
    }
    return ch;
}

fn pe_trim(s: string): string {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && pe_isSpace(s[start])) {
        start += 1;
    }
    while (end > start && pe_isSpace(s[end - 1])) {
        end -= 1;
    }
    return s[start..end];
}

fn pe_eqIgnoreCase(a: string, b: string): bool {
    if (a.len != b.len) {
        return false;
    }
    let idx: usize = 0;
    while (idx < a.len) : (idx += 1) {
        if (pe_asciiLower(a[idx]) != pe_asciiLower(b[idx])) {
            return false;
        }
    }
    return true;
}

fn pe_hasPrefixIgnoreCase(s: string, prefix: string): bool {
    if (s.len < prefix.len) {
        return false;
    }
    return pe_eqIgnoreCase(s[0..prefix.len], prefix);
}

fn pe_hasSuffixIgnoreCase(s: string, suffix: string): bool {
    if (s.len < suffix.len) {
        return false;
    }
    return pe_eqIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn pe_findByte(s: string, target: u8, start_idx: usize): usize? {
    let idx = start_idx;
    while (idx < s.len) : (idx += 1) {
        if (s[idx] == target) {
            return idx;
        }
    }
    return null;
}

fn pe_findMatchingParen(s: string, open_idx: usize): usize? {
    if (open_idx >= s.len || s[open_idx] != '(') {
        return null;
    }
    let depth: u32 = 0;
    let idx = open_idx;
    while (idx < s.len) : (idx += 1) {
        const ch = s[idx];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            if (depth == 0) {
                return null;
            }
            depth -= 1;
            if (depth == 0) {
                return idx;
            }
        }
    }
    return null;
}

struct ParsedNumber {
    value: f64 = 0.0;
    end_idx: usize = 0;
    valid: bool = false;
}

fn pe_parseNumberAt(s: string, start: usize): ParsedNumber {
    let idx = start;
    while (idx < s.len && pe_isSpace(s[idx])) {
        idx += 1;
    }
    if (idx >= s.len) {
        return ParsedNumber{};
    }
    let neg = false;
    if (s[idx] == '+') {
        idx += 1;
    } else if (s[idx] == '-') {
        neg = true;
        idx += 1;
    }
    let int_part: f64 = 0.0;
    let frac_part: f64 = 0.0;
    let frac_scale: f64 = 1.0;
    let has_digits = false;

    while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) {
        has_digits = true;
        const digit: f64 = @floatFromInt(s[idx] - '0');
        int_part = int_part * 10.0 + digit;
    }
    if (idx < s.len && s[idx] == '.') {
        idx += 1;
        while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) {
            has_digits = true;
            const digit: f64 = @floatFromInt(s[idx] - '0');
            frac_scale *= 10.0;
            frac_part += digit / frac_scale;
        }
    }
    if (!has_digits) {
        return ParsedNumber{};
    }
    let val = int_part + frac_part;
    if (idx < s.len && (s[idx] == 'e' || s[idx] == 'E')) {
        let exp_idx = idx + 1;
        let exp_neg = false;
        if (exp_idx < s.len && s[exp_idx] == '+') {
            exp_idx += 1;
        } else if (exp_idx < s.len && s[exp_idx] == '-') {
            exp_neg = true;
            exp_idx += 1;
        }
        let exp_val: i32 = 0;
        let has_exp = false;
        while (exp_idx < s.len && s[exp_idx] >= '0' && s[exp_idx] <= '9') : (exp_idx += 1) {
            has_exp = true;
            if (exp_val < 300) {
                exp_val = exp_val * 10 + @as(i32, s[exp_idx] - '0');
            }
        }
        if (has_exp) {
            idx = exp_idx;
            const signed_exp: f64 = @floatFromInt(if (exp_neg) -exp_val else exp_val);
            val *= std.math.pow(f64, 10.0, signed_exp);
        }
    }
    if (neg) {
        val = -val;
    }
    if (!std.math.isFinite(val)) {
        return ParsedNumber{};
    }
    return ParsedNumber{
        value: val,
        end_idx: idx,
        valid: true,
    };
}

struct ParsedLengthPercent {
    value: f64 = 0.0;
    is_percent: bool = false;
    valid: bool = false;
}

/// Parses a CSS `<length-percentage>` token (px, %, em, rem, vw/vh fallback, or 0)
/// and resolves it against `basis` in CSS pixels.
fn pe_parseLengthPercent(raw_tok: string, basis: f64): ParsedLengthPercent {
    const tok = pe_trim(raw_tok);
    if (tok.len == 0) {
        return ParsedLengthPercent{};
    }
    const num = pe_parseNumberAt(tok, 0);
    if (!num.valid) {
        return ParsedLengthPercent{};
    }
    const unit = pe_trim(tok[num.end_idx..tok.len]);
    if (unit.len == 0) {
        return ParsedLengthPercent{ value: num.value, is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "%")) {
        return ParsedLengthPercent{ value: basis * (num.value / 100.0), is_percent: true, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "px")) {
        return ParsedLengthPercent{ value: num.value, is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "em") || pe_eqIgnoreCase(unit, "rem")) {
        return ParsedLengthPercent{ value: num.value * 16.0, is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "pt")) {
        return ParsedLengthPercent{ value: num.value * (96.0 / 72.0), is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "pc")) {
        return ParsedLengthPercent{ value: num.value * 16.0, is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "cm")) {
        return ParsedLengthPercent{ value: num.value * (96.0 / 2.54), is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "mm")) {
        return ParsedLengthPercent{ value: num.value * (96.0 / 25.4), is_percent: false, valid: true };
    }
    if (pe_eqIgnoreCase(unit, "in")) {
        return ParsedLengthPercent{ value: num.value * 96.0, is_percent: false, valid: true };
    }
    return ParsedLengthPercent{};
}

/// Parses a CSS `<angle>` token (`deg`, `rad`, `grad`, `turn`, or bare `0`) into radians.
fn pe_parseAngleRadians(raw_tok: string): f32? {
    const tok = pe_trim(raw_tok);
    if (tok.len == 0) {
        return null;
    }
    const num = pe_parseNumberAt(tok, 0);
    if (!num.valid) {
        return null;
    }
    const unit = pe_trim(tok[num.end_idx..tok.len]);
    if (unit.len == 0) {
        if (num.value == 0.0) {
            return 0.0;
        }
        return null;
    }
    if (pe_eqIgnoreCase(unit, "deg")) {
        const rad: f32 = @floatCast(num.value * (PE_PI_F64 / 180.0));
        return rad;
    }
    if (pe_eqIgnoreCase(unit, "rad")) {
        const rad: f32 = @floatCast(num.value);
        return rad;
    }
    if (pe_eqIgnoreCase(unit, "grad")) {
        const rad: f32 = @floatCast(num.value * (PE_PI_F64 / 200.0));
        return rad;
    }
    if (pe_eqIgnoreCase(unit, "turn")) {
        const rad: f32 = @floatCast(num.value * (2.0 * PE_PI_F64));
        return rad;
    }
    return null;
}

/// Parses a `<number-percentage>` (e.g., `1.5`, `150%`, `0.5`, `50%`) to a unitless ratio.
fn pe_parseNumberOrPercent(raw_tok: string): f32? {
    const tok = pe_trim(raw_tok);
    if (tok.len == 0) {
        return null;
    }
    const num = pe_parseNumberAt(tok, 0);
    if (!num.valid) {
        return null;
    }
    const unit = pe_trim(tok[num.end_idx..tok.len]);
    if (unit.len == 0) {
        const v: f32 = @floatCast(num.value);
        return v;
    }
    if (pe_eqIgnoreCase(unit, "%")) {
        const v: f32 = @floatCast(num.value / 100.0);
        return v;
    }
    return null;
}

fn pe_hexDigit(ch: u8): u8? {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return null;
}

/// Parses a CSS color token (`#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa`, `rgb(...)`, `rgba(...)`, or common keywords).
fn pe_parseCssColor(raw_tok: string): stylo.RgbaColor? {
    const tok = pe_trim(raw_tok);
    if (tok.len == 0) {
        return null;
    }
    if (tok[0] == '#') {
        const hex = tok[1..tok.len];
        if (hex.len == 3 || hex.len == 4) {
            const r_opt = pe_hexDigit(hex[0]);
            const g_opt = pe_hexDigit(hex[1]);
            const b_opt = pe_hexDigit(hex[2]);
            if (r_opt == null || g_opt == null || b_opt == null) return null;
            const r_n = r_opt.?;
            const g_n = g_opt.?;
            const b_n = b_opt.?;
            let a_n: u8 = 15;
            if (hex.len == 4) {
                if (av := pe_hexDigit(hex[3])) {
                    a_n = av;
                } else {
                    return null;
                }
            }
            return stylo.RgbaColor{
                r: r_n * 17,
                g: g_n * 17,
                b: b_n * 17,
                a: a_n * 17,
            };
        }
        if (hex.len == 6 || hex.len == 8) {
            const r0_opt = pe_hexDigit(hex[0]);
            const r1_opt = pe_hexDigit(hex[1]);
            const g0_opt = pe_hexDigit(hex[2]);
            const g1_opt = pe_hexDigit(hex[3]);
            const b0_opt = pe_hexDigit(hex[4]);
            const b1_opt = pe_hexDigit(hex[5]);
            if (r0_opt == null || r1_opt == null || g0_opt == null || g1_opt == null || b0_opt == null || b1_opt == null) {
                return null;
            }
            let a_byte: u8 = 255;
            if (hex.len == 8) {
                const a0_opt = pe_hexDigit(hex[6]);
                const a1_opt = pe_hexDigit(hex[7]);
                if (a0_opt == null || a1_opt == null) return null;
                a_byte = a0_opt.? * 16 + a1_opt.?;
            }
            return stylo.RgbaColor{
                r: r0_opt.? * 16 + r1_opt.?,
                g: g0_opt.? * 16 + g1_opt.?,
                b: b0_opt.? * 16 + b1_opt.?,
                a: a_byte,
            };
        }
        return null;
    }
    if (pe_hasPrefixIgnoreCase(tok, "rgba(") || pe_hasPrefixIgnoreCase(tok, "rgb(")) {
        const open_opt = pe_findByte(tok, '(', 0);
        if (open_idx := open_opt) {
            const close_opt = pe_findMatchingParen(tok, open_idx);
            if (close_idx := close_opt) {
                const inner = pe_trim(tok[open_idx + 1 .. close_idx]);
                let vals: [4]f32 = [0.0, 0.0, 0.0, 1.0];
                let count: usize = 0;
                let pos: usize = 0;
                while (pos < inner.len && count < 4) {
                    while (pos < inner.len && (pe_isSpace(inner[pos]) || inner[pos] == ',' || inner[pos] == '/')) {
                        pos += 1;
                    }
                    if (pos >= inner.len) break;
                    const parsed = pe_parseNumberAt(inner, pos);
                    if (!parsed.valid) break;
                    pos = parsed.end_idx;
                    let v: f32 = @floatCast(parsed.value);
                    if (pos < inner.len && inner[pos] == '%') {
                        pos += 1;
                        if (count < 3) {
                            v = v * 2.55;
                        } else {
                            v = v / 100.0;
                        }
                    }
                    vals[count] = v;
                    count += 1;
                }
                if (count >= 3) {
                    return stylo.RgbaColor{
                        r: pe_colorChannelToU8(vals[0]),
                        g: pe_colorChannelToU8(vals[1]),
                        b: pe_colorChannelToU8(vals[2]),
                        a: pe_normToU8(vals[3]),
                    };
                }
            }
        }
        return null;
    }
    if (pe_eqIgnoreCase(tok, "transparent")) return PE_COLOR_TRANSPARENT;
    if (pe_eqIgnoreCase(tok, "black")) return PE_COLOR_BLACK;
    if (pe_eqIgnoreCase(tok, "white")) return PE_COLOR_WHITE;
    if (pe_eqIgnoreCase(tok, "red")) return stylo.RgbaColor{ r: 255, g: 0, b: 0, a: 255 };
    if (pe_eqIgnoreCase(tok, "green")) return stylo.RgbaColor{ r: 0, g: 128, b: 0, a: 255 };
    if (pe_eqIgnoreCase(tok, "lime")) return stylo.RgbaColor{ r: 0, g: 255, b: 0, a: 255 };
    if (pe_eqIgnoreCase(tok, "blue")) return stylo.RgbaColor{ r: 0, g: 0, b: 255, a: 255 };
    if (pe_eqIgnoreCase(tok, "yellow")) return stylo.RgbaColor{ r: 255, g: 255, b: 0, a: 255 };
    if (pe_eqIgnoreCase(tok, "cyan") || pe_eqIgnoreCase(tok, "aqua")) return stylo.RgbaColor{ r: 0, g: 255, b: 255, a: 255 };
    if (pe_eqIgnoreCase(tok, "magenta") || pe_eqIgnoreCase(tok, "fuchsia")) return stylo.RgbaColor{ r: 255, g: 0, b: 255, a: 255 };
    if (pe_eqIgnoreCase(tok, "gray") || pe_eqIgnoreCase(tok, "grey")) return PE_COLOR_MID_GRAY;
    if (pe_eqIgnoreCase(tok, "silver")) return stylo.RgbaColor{ r: 192, g: 192, b: 192, a: 255 };
    if (pe_eqIgnoreCase(tok, "orange")) return stylo.RgbaColor{ r: 255, g: 165, b: 0, a: 255 };
    if (pe_eqIgnoreCase(tok, "purple")) return stylo.RgbaColor{ r: 128, g: 0, b: 128, a: 255 };
    if (pe_eqIgnoreCase(tok, "navy")) return stylo.RgbaColor{ r: 0, g: 0, b: 128, a: 255 };
    return null;
}

// ============================================================================
// Section 1: geometry.rs — CSS Backgrounds 3 Rounded-Rect & Box Area Geometry
// ============================================================================

/// Shared CSS box model area selector (`paint/geometry.rs::BoxModelBox`).
pub enum BoxModelBox: u8 {
    Border = 0,
    Padding = 1,
    Content = 2,
    BorderArea = 3,
    Text = 4,
}

/// Elliptical corner radius `(rx, ry)` in CSS pixels.
pub struct CornerRadius {
    x: f32 = 0.0;
    y: f32 = 0.0;

    static fn zero(): CornerRadius {
        return CornerRadius{ x: 0.0, y: 0.0 };
    }

    static fn new(x: f32, y: f32): CornerRadius {
        return CornerRadius{
            x: pe_nonNegF32(x),
            y: pe_nonNegF32(y),
        };
    }

    static fn circular(r: f32): CornerRadius {
        const clamped = pe_nonNegF32(r);
        return CornerRadius{ x: clamped, y: clamped };
    }

    fn isZero(): bool {
        return _.x <= PE_EPSILON || _.y <= PE_EPSILON;
    }
}

/// Four elliptical corner radii for a CSS box (`border-radius`).
pub struct CornerRadii {
    top_left: CornerRadius = CornerRadius{};
    top_right: CornerRadius = CornerRadius{};
    bottom_right: CornerRadius = CornerRadius{};
    bottom_left: CornerRadius = CornerRadius{};

    static fn zero(): CornerRadii {
        return CornerRadii{
            top_left: CornerRadius.zero(),
            top_right: CornerRadius.zero(),
            bottom_right: CornerRadius.zero(),
            bottom_left: CornerRadius.zero(),
        };
    }

    static fn all(r: CornerRadius): CornerRadii {
        return CornerRadii{
            top_left: r,
            top_right: r,
            bottom_right: r,
            bottom_left: r,
        };
    }

    static fn uniform(r: f32): CornerRadii {
        const cr = CornerRadius.circular(r);
        return CornerRadii.all(cr);
    }

    fn isZero(): bool {
        return _.top_left.isZero()
            && _.top_right.isZero()
            && _.bottom_right.isZero()
            && _.bottom_left.isZero();
    }

    fn maxRadius(): f32 {
        let m = pe_maxF32(_.top_left.x, _.top_left.y);
        m = pe_maxF32(m, pe_maxF32(_.top_right.x, _.top_right.y));
        m = pe_maxF32(m, pe_maxF32(_.bottom_right.x, _.bottom_right.y));
        m = pe_maxF32(m, pe_maxF32(_.bottom_left.x, _.bottom_left.y));
        return m;
    }
}

/// Axis-aligned rectangle paired with normalized elliptical corner radii.
pub struct RoundedRect {
    rect: LayoutRect = LayoutRect{};
    radii: CornerRadii = CornerRadii{};

    static fn new(rect: LayoutRect, radii: CornerRadii): RoundedRect {
        const norm = normalizeCornerRadii(rect.width, rect.height, radii);
        return RoundedRect{
            rect: rect,
            radii: norm,
        };
    }

    static fn fromRect(rect: LayoutRect): RoundedRect {
        return RoundedRect{
            rect: rect,
            radii: CornerRadii.zero(),
        };
    }

    fn isEmpty(): bool {
        return _.rect.isEmpty();
    }

    fn isRectangular(): bool {
        return _.radii.isZero();
    }
}

/// CSS Backgrounds & Borders Level 3 §5.5 (Overlapping Curves):
/// When the sum of any two adjacent corner radii exceeds the corresponding
/// box side length, reduce ALL corner radii proportionally by the single
/// uniform factor `f = min(w/(r_tl.x+r_tr.x), w/(r_bl.x+r_br.x), h/(r_tl.y+r_bl.y), h/(r_tr.y+r_br.y))`.
pub fn normalizeCornerRadii(w: f32, h: f32, radii: CornerRadii): CornerRadii {
    const safe_w = pe_nonNegF32(w);
    const safe_h = pe_nonNegF32(h);
    if (safe_w <= 0.0 || safe_h <= 0.0) {
        return CornerRadii.zero();
    }
    const tl_x = pe_nonNegF32(radii.top_left.x);
    const tl_y = pe_nonNegF32(radii.top_left.y);
    const tr_x = pe_nonNegF32(radii.top_right.x);
    const tr_y = pe_nonNegF32(radii.top_right.y);
    const br_x = pe_nonNegF32(radii.bottom_right.x);
    const br_y = pe_nonNegF32(radii.bottom_right.y);
    const bl_x = pe_nonNegF32(radii.bottom_left.x);
    const bl_y = pe_nonNegF32(radii.bottom_left.y);

    let factor: f32 = 1.0;
    const top_sum = tl_x + tr_x;
    if (top_sum > 0.0) {
        factor = pe_minF32(factor, safe_w / top_sum);
    }
    const bottom_sum = bl_x + br_x;
    if (bottom_sum > 0.0) {
        factor = pe_minF32(factor, safe_w / bottom_sum);
    }
    const left_sum = tl_y + bl_y;
    if (left_sum > 0.0) {
        factor = pe_minF32(factor, safe_h / left_sum);
    }
    const right_sum = tr_y + br_y;
    if (right_sum > 0.0) {
        factor = pe_minF32(factor, safe_h / right_sum);
    }
    if (factor >= 1.0) {
        return CornerRadii{
            top_left: CornerRadius{ x: tl_x, y: tl_y },
            top_right: CornerRadius{ x: tr_x, y: tr_y },
            bottom_right: CornerRadius{ x: br_x, y: br_y },
            bottom_left: CornerRadius{ x: bl_x, y: bl_y },
        };
    }
    return CornerRadii{
        top_left: CornerRadius{ x: tl_x * factor, y: tl_y * factor },
        top_right: CornerRadius{ x: tr_x * factor, y: tr_y * factor },
        bottom_right: CornerRadius{ x: br_x * factor, y: br_y * factor },
        bottom_left: CornerRadius{ x: bl_x * factor, y: bl_y * factor },
    };
}

/// Insets corner radii by border/padding edge widths (1:1 port of `geometry.rs::inset_radii`).
pub fn insetCornerRadii(radii: CornerRadii, edges: EdgeSizes): CornerRadii {
    const top = pe_nonNegF32(edges.top);
    const right = pe_nonNegF32(edges.right);
    const bottom = pe_nonNegF32(edges.bottom);
    const left = pe_nonNegF32(edges.left);
    return CornerRadii{
        top_left: CornerRadius.new(radii.top_left.x - left, radii.top_left.y - top),
        top_right: CornerRadius.new(radii.top_right.x - right, radii.top_right.y - top),
        bottom_right: CornerRadius.new(radii.bottom_right.x - right, radii.bottom_right.y - bottom),
        bottom_left: CornerRadius.new(radii.bottom_left.x - left, radii.bottom_left.y - bottom),
    };
}

/// Outsets corner radii by positive edge widths (used for outline/shadow spread).
/// Zero radii remain sharp per CSS Backgrounds 3 §7.1.
pub fn outsetCornerRadii(radii: CornerRadii, edges: EdgeSizes): CornerRadii {
    const top = pe_nonNegF32(edges.top);
    const right = pe_nonNegF32(edges.right);
    const bottom = pe_nonNegF32(edges.bottom);
    const left = pe_nonNegF32(edges.left);
    return CornerRadii{
        top_left: if (radii.top_left.isZero())
            CornerRadius.zero()
        else
            CornerRadius.new(radii.top_left.x + left, radii.top_left.y + top),
        top_right: if (radii.top_right.isZero())
            CornerRadius.zero()
        else
            CornerRadius.new(radii.top_right.x + right, radii.top_right.y + top),
        bottom_right: if (radii.bottom_right.isZero())
            CornerRadius.zero()
        else
            CornerRadius.new(radii.bottom_right.x + right, radii.bottom_right.y + bottom),
        bottom_left: if (radii.bottom_left.isZero())
            CornerRadius.zero()
        else
            CornerRadius.new(radii.bottom_left.x + left, radii.bottom_left.y + bottom),
    };
}

/// Insets both the rectangle and its corner radii by `edges`, re-normalizing
/// the resulting radii against the inset dimensions.
pub fn insetRoundedRect(r: RoundedRect, edges: EdgeSizes): RoundedRect {
    const top = pe_nonNegF32(edges.top);
    const right = pe_nonNegF32(edges.right);
    const bottom = pe_nonNegF32(edges.bottom);
    const left = pe_nonNegF32(edges.left);
    const inner_rect = r.rect.insetBy(top, right, bottom, left);
    const inner_radii = insetCornerRadii(r.radii, edges);
    return RoundedRect.new(inner_rect, inner_radii);
}

/// Exact point-in-rounded-rectangle hit test.
/// Rejects points outside the outer bounding box, then checks each elliptical
/// corner quadrant using `(dx / rx)^2 + (dy / ry)^2 <= 1.0`.
pub fn roundedRectContainsPoint(r: RoundedRect, px: f32, py: f32): bool {
    if (!std.math.isFinite(px) || !std.math.isFinite(py)) {
        return false;
    }
    if (!r.rect.containsPoint(px, py)) {
        return false;
    }
    const norm = normalizeCornerRadii(r.rect.width, r.rect.height, r.radii);
    if (norm.isZero()) {
        return true;
    }
    const x0 = r.rect.x;
    const y0 = r.rect.y;
    const x1 = r.rect.right();
    const y1 = r.rect.bottom();

    // Top-left corner quadrant
    if (norm.top_left.x > PE_EPSILON && norm.top_left.y > PE_EPSILON) {
        const cx = x0 + norm.top_left.x;
        const cy = y0 + norm.top_left.y;
        if (px < cx && py < cy) {
            const dx = (cx - px) / norm.top_left.x;
            const dy = (cy - py) / norm.top_left.y;
            if (dx * dx + dy * dy > 1.0) {
                return false;
            }
        }
    }
    // Top-right corner quadrant
    if (norm.top_right.x > PE_EPSILON && norm.top_right.y > PE_EPSILON) {
        const cx = x1 - norm.top_right.x;
        const cy = y0 + norm.top_right.y;
        if (px > cx && py < cy) {
            const dx = (px - cx) / norm.top_right.x;
            const dy = (cy - py) / norm.top_right.y;
            if (dx * dx + dy * dy > 1.0) {
                return false;
            }
        }
    }
    // Bottom-right corner quadrant
    if (norm.bottom_right.x > PE_EPSILON && norm.bottom_right.y > PE_EPSILON) {
        const cx = x1 - norm.bottom_right.x;
        const cy = y1 - norm.bottom_right.y;
        if (px > cx && py > cy) {
            const dx = (px - cx) / norm.bottom_right.x;
            const dy = (py - cy) / norm.bottom_right.y;
            if (dx * dx + dy * dy > 1.0) {
                return false;
            }
        }
    }
    // Bottom-left corner quadrant
    if (norm.bottom_left.x > PE_EPSILON && norm.bottom_left.y > PE_EPSILON) {
        const cx = x0 + norm.bottom_left.x;
        const cy = y1 - norm.bottom_left.y;
        if (px < cx && py > cy) {
            const dx = (cx - px) / norm.bottom_left.x;
            const dy = (py - cy) / norm.bottom_left.y;
            if (dx * dx + dy * dy > 1.0) {
                return false;
            }
        }
    }
    return true;
}

/// Discriminant for an owned 2D vector path segment (port of `PaintPathElement`).
pub enum PaintPathElementKind: u8 {
    MoveTo = 0,
    LineTo = 1,
    QuadTo = 2,
    CubicTo = 3,
    Close = 4,
}

/// Single vector path command with up to 3 control/end points.
pub struct PaintPathElement {
    kind: PaintPathElementKind = .Close;
    p0: LayoutPoint = LayoutPoint{};
    p1: LayoutPoint = LayoutPoint{};
    p2: LayoutPoint = LayoutPoint{};

    static fn moveTo(p: LayoutPoint): PaintPathElement {
        return PaintPathElement{ kind: .MoveTo, p0: p };
    }

    static fn lineTo(p: LayoutPoint): PaintPathElement {
        return PaintPathElement{ kind: .LineTo, p0: p };
    }

    static fn quadTo(ctrl: LayoutPoint, end: LayoutPoint): PaintPathElement {
        return PaintPathElement{ kind: .QuadTo, p0: ctrl, p1: end };
    }

    static fn cubicTo(c1: LayoutPoint, c2: LayoutPoint, end: LayoutPoint): PaintPathElement {
        return PaintPathElement{ kind: .CubicTo, p0: c1, p1: c2, p2: end };
    }

    static fn close(): PaintPathElement {
        return PaintPathElement{ kind: .Close };
    }
}

/// Owned 2D vector path with cached bounding box (`PaintPath`).
pub struct PaintPath {
    allocator: std.mem.Allocator;
    elements: std.ArrayListUnmanaged(PaintPathElement) = std.ArrayListUnmanaged(PaintPathElement).empty;
    bounds: LayoutRect = LayoutRect{};

    static fn init(allocator: std.mem.Allocator): PaintPath {
        return PaintPath{
            allocator: allocator,
            elements: std.ArrayListUnmanaged(PaintPathElement).empty,
            bounds: LayoutRect.zero(),
        };
    }

    fn deinit(*_) {
        _.elements.deinit(_.allocator);
    }

    fn push(*_, el: PaintPathElement)! {
        _.elements.append(_.allocator, el)?;
    }

    fn recomputeBounds(*_) {
        let has_pt = false;
        let min_x: f32 = 0.0;
        let min_y: f32 = 0.0;
        let max_x: f32 = 0.0;
        let max_y: f32 = 0.0;
        for (el of _.elements.items) {
            if (el.kind == .Close) continue;
            let pts: [3]LayoutPoint = [el.p0, el.p1, el.p2];
            let count: usize = 1;
            if (el.kind == .QuadTo) count = 2;
            if (el.kind == .CubicTo) count = 3;
            let idx: usize = 0;
            while (idx < count) : (idx += 1) {
                const pt = pts[idx];
                if (!has_pt) {
                    min_x = pt.x;
                    min_y = pt.y;
                    max_x = pt.x;
                    max_y = pt.y;
                    has_pt = true;
                } else {
                    if (pt.x < min_x) min_x = pt.x;
                    if (pt.y < min_y) min_y = pt.y;
                    if (pt.x > max_x) max_x = pt.x;
                    if (pt.y > max_y) max_y = pt.y;
                }
            }
        }
        if (has_pt) {
            _.bounds = LayoutRect.new(min_x, min_y, pe_nonNegF32(max_x - min_x), pe_nonNegF32(max_y - min_y));
        } else {
            _.bounds = LayoutRect.zero();
        }
    }
}

/// Discriminant for a canonical paint shape (`geometry.rs::canonical_shape`).
pub enum PaintShapeKind: u8 {
    Rect = 0,
    RoundedRect = 1,
}

/// Canonical box shape (either sharp rectangle or normalized rounded rectangle).
pub struct PaintShape {
    kind: PaintShapeKind = .Rect;
    rect: LayoutRect = LayoutRect{};
    radii: CornerRadii = CornerRadii{};

    fn bounds(): LayoutRect {
        return _.rect;
    }
}

/// Returns `PaintShape.Rect` when all radii are zero, else `PaintShape.RoundedRect`
/// (1:1 port of `geometry.rs::canonical_shape`).
pub fn canonicalShape(rect: LayoutRect, radii: CornerRadii): PaintShape {
    const norm = normalizeCornerRadii(rect.width, rect.height, radii);
    if (norm.isZero()) {
        return PaintShape{
            kind: .Rect,
            rect: rect,
            radii: CornerRadii.zero(),
        };
    }
    return PaintShape{
        kind: .RoundedRect,
        rect: rect,
        radii: norm,
    };
}

/// Shared CSS box areas and derived corner radii (`paint/geometry.rs::BoxAreas`).
pub struct BoxAreas {
    margin_rect: LayoutRect = LayoutRect{};
    border_rect: LayoutRect = LayoutRect{};
    padding_rect: LayoutRect = LayoutRect{};
    content_rect: LayoutRect = LayoutRect{};
    border_radii: CornerRadii = CornerRadii{};
    padding_radii: CornerRadii = CornerRadii{};
    content_radii: CornerRadii = CornerRadii{};

    /// Constructs degenerate box areas where all four CSS boxes equal `rect`.
    static fn forRect(rect: LayoutRect): BoxAreas {
        return BoxAreas{
            margin_rect: rect,
            border_rect: rect,
            padding_rect: rect,
            content_rect: rect,
            border_radii: CornerRadii.zero(),
            padding_radii: CornerRadii.zero(),
            content_radii: CornerRadii.zero(),
        };
    }

    /// Computes all four CSS box rects and inset corner radii for a layout box.
    /// Per `geometry.rs::BoxAreas::for_box`, CSS ignores `border-radius` on boxes
    /// participating in the collapsed table border model.
    static fn fromBoxParts(
        border_rect: LayoutRect,
        margin: EdgeSizes,
        border: EdgeSizes,
        padding: EdgeSizes,
        raw_border_radii: CornerRadii,
        collapsed_table_border_part: bool,
    ): BoxAreas {
        const eff_radii = if (collapsed_table_border_part)
            CornerRadii.zero()
        else
            normalizeCornerRadii(border_rect.width, border_rect.height, raw_border_radii);
        const margin_rect = border_rect.outsetBy(margin.top, margin.right, margin.bottom, margin.left);
        const padding_rect = border_rect.insetBy(border.top, border.right, border.bottom, border.left);
        const content_rect = padding_rect.insetBy(padding.top, padding.right, padding.bottom, padding.left);
        const bp = EdgeSizes{
            top: border.top + padding.top,
            right: border.right + padding.right,
            bottom: border.bottom + padding.bottom,
            left: border.left + padding.left,
        };
        return BoxAreas{
            margin_rect: margin_rect,
            border_rect: border_rect,
            padding_rect: padding_rect,
            content_rect: content_rect,
            border_radii: eff_radii,
            padding_radii: normalizeCornerRadii(padding_rect.width, padding_rect.height, insetCornerRadii(eff_radii, border)),
            content_radii: normalizeCornerRadii(content_rect.width, content_rect.height, insetCornerRadii(eff_radii, bp)),
        };
    }

    /// Returns the rectangle corresponding to `area` (`geometry.rs::BoxAreas::rect`).
    fn rectFor(area: BoxModelBox): LayoutRect {
        switch (area) {
            .Border, .BorderArea => return _.border_rect,
            .Padding => return _.padding_rect,
            .Content, .Text => return _.content_rect,
        }
    }

    /// Returns the normalized corner radii corresponding to `area`.
    fn radiiFor(area: BoxModelBox): CornerRadii {
        switch (area) {
            .Border, .BorderArea => return _.border_radii,
            .Padding => return _.padding_radii,
            .Content, .Text => return _.content_radii,
        }
    }

    /// Returns the canonical paint shape for `area` (`geometry.rs::BoxAreas::shape`).
    fn shapeFor(area: BoxModelBox): PaintShape {
        return canonicalShape(_.rectFor(area), _.radiiFor(area));
    }
}

/// Builds a cubic-Bezier vector path for a rounded rectangle using `PE_KAPPA`
/// (generalizing `form_controls.rs::rounded_rect_path` to elliptical per-corner radii).
pub fn buildRoundedRectPath(allocator: std.mem.Allocator, rect: LayoutRect, radii: CornerRadii): PaintPath! {
    let path = PaintPath.init(allocator);
    if (rect.isEmpty()) {
        return path;
    }
    const norm = normalizeCornerRadii(rect.width, rect.height, radii);
    const x0 = rect.x;
    const y0 = rect.y;
    const x1 = rect.right();
    const y1 = rect.bottom();

    const tlx = norm.top_left.x;
    const tly = norm.top_left.y;
    const trx = norm.top_right.x;
    const try_r = norm.top_right.y;
    const brx = norm.bottom_right.x;
    const bry = norm.bottom_right.y;
    const blx = norm.bottom_left.x;
    const bly = norm.bottom_left.y;

    path.push(PaintPathElement.moveTo(LayoutPoint.new(x0 + tlx, y0)))?;
    path.push(PaintPathElement.lineTo(LayoutPoint.new(x1 - trx, y0)))?;
    if (trx > PE_EPSILON || try_r > PE_EPSILON) {
        path.push(PaintPathElement.cubicTo(
            LayoutPoint.new(x1 - trx + trx * PE_KAPPA, y0),
            LayoutPoint.new(x1, y0 + try_r - try_r * PE_KAPPA),
            LayoutPoint.new(x1, y0 + try_r),
        ))?;
    }
    path.push(PaintPathElement.lineTo(LayoutPoint.new(x1, y1 - bry)))?;
    if (brx > PE_EPSILON || bry > PE_EPSILON) {
        path.push(PaintPathElement.cubicTo(
            LayoutPoint.new(x1, y1 - bry + bry * PE_KAPPA),
            LayoutPoint.new(x1 - brx + brx * PE_KAPPA, y1),
            LayoutPoint.new(x1 - brx, y1),
        ))?;
    }
    path.push(PaintPathElement.lineTo(LayoutPoint.new(x0 + blx, y1)))?;
    if (blx > PE_EPSILON || bly > PE_EPSILON) {
        path.push(PaintPathElement.cubicTo(
            LayoutPoint.new(x0 + blx - blx * PE_KAPPA, y1),
            LayoutPoint.new(x0, y1 - bly + bly * PE_KAPPA),
            LayoutPoint.new(x0, y1 - bly),
        ))?;
    }
    path.push(PaintPathElement.lineTo(LayoutPoint.new(x0, y0 + tly)))?;
    if (tlx > PE_EPSILON || tly > PE_EPSILON) {
        path.push(PaintPathElement.cubicTo(
            LayoutPoint.new(x0, y0 + tly - tly * PE_KAPPA),
            LayoutPoint.new(x0 + tlx - tlx * PE_KAPPA, y0),
            LayoutPoint.new(x0 + tlx, y0),
        ))?;
    }
    path.push(PaintPathElement.close())?;
    path.bounds = rect;
    return path;
}

// ============================================================================
// Section 2: clip_path.rs — CSS Masking clip-path Geometry & Hit Testing
// ============================================================================
// Direct port of `moli-layout/src/paint/clip_path.rs` (Blitz 5081c658) with
// pure-CP CSS basic-shape parsing, SVG path command lowering, and exact
// point containment (including polygon ray-casting even-odd and nonzero winding).

/// Discriminant for a resolved CSS `clip-path` shape.
pub enum ClipPathShapeKind: u8 {
    None = 0,
    Inset = 1,
    Circle = 2,
    Ellipse = 3,
    Polygon = 4,
    GeometryBox = 5,
    Path = 6,
}

/// Fill rule for polygon / path `clip-path` hit testing.
pub enum ClipFillRule: u8 {
    NonZero = 0,
    EvenOdd = 1,
}

/// Reference geometry box keyword for `clip-path` (`ShapeGeometryBox`).
pub enum ShapeGeometryBoxKind: u8 {
    BorderBox = 0,
    PaddingBox = 1,
    ContentBox = 2,
    MarginBox = 3,
    FillBox = 4,
    StrokeBox = 5,
    ViewBox = 6,
}

/// Radius specification for `circle()` / `ellipse()` (`GenericShapeRadius`).
pub enum ShapeRadiusKeyword: u8 {
    Length = 0,
    ClosestSide = 1,
    FarthestSide = 2,
    ClosestCorner = 3,
    FarthestCorner = 4,
}

pub const MAX_CLIP_POLYGON_POINTS: usize = 64;

/// Resolved `clip-path` geometry ready for hit testing and path lowering.
pub struct ClipPathGeometry {
    kind: ClipPathShapeKind = .None;
    fill_rule: ClipFillRule = .NonZero;
    geometry_box: ShapeGeometryBoxKind = .BorderBox;
    reference_box: LayoutRect = LayoutRect{};
    /// For `.Inset` and `.GeometryBox`, the resolved clipping rectangle.
    inset_rect: LayoutRect = LayoutRect{};
    /// For `.Inset`, the optional `round <border-radius>` corner radii.
    radii: CornerRadii = CornerRadii{};
    /// For `.Circle` and `.Ellipse`, center coordinates in CSS pixels.
    cx: f32 = 0.0;
    cy: f32 = 0.0;
    /// For `.Circle`, `rx == ry == r`. For `.Ellipse`, horizontal & vertical semi-axes.
    rx: f32 = 0.0;
    ry: f32 = 0.0;
    /// For `.Polygon`, up to `MAX_CLIP_POLYGON_POINTS` resolved vertices in CSS pixels.
    polygon_points: [MAX_CLIP_POLYGON_POINTS]LayoutPoint = undefined;
    polygon_len: usize = 0;
    /// True when the input was `url(...)` (deferred to SVG clipPath reference).
    is_url_unsupported: bool = false;

    static fn none(): ClipPathGeometry {
        return ClipPathGeometry{
            kind: .None,
        };
    }

    fn isActive(): bool {
        return _.kind != .None;
    }
}

/// Resolves a `ShapeGeometryBoxKind` against `BoxAreas`
/// (1:1 port of `clip_path.rs::resolve_geometry_box`).
pub fn resolveGeometryBox(areas: BoxAreas, box_kind: ShapeGeometryBoxKind): LayoutRect {
    switch (box_kind) {
        .BorderBox, .StrokeBox, .ViewBox => return areas.border_rect,
        .PaddingBox => return areas.padding_rect,
        .FillBox, .ContentBox => return areas.content_rect,
        .MarginBox => return areas.margin_rect,
    }
}

/// Resolves a CSS basic-shape radius (`<length-percentage>`, `closest-side`,
/// `farthest-side`, `closest-corner`, `farthest-corner`)
/// (1:1 port of `clip_path.rs::resolve_shape_radius`).
pub fn resolveShapeRadius(
    kind: ShapeRadiusKeyword,
    length_px: f64,
    primary_size: f64,
    secondary_size: f64,
    center_offset_primary: f64,
    center_offset_secondary: f64,
): f64 {
    switch (kind) {
        .Length => return pe_nonNegF64(length_px),
        .ClosestSide => {
            const d0 = pe_minF64(center_offset_primary, primary_size - center_offset_primary);
            const d1 = pe_minF64(center_offset_secondary, secondary_size - center_offset_secondary);
            return pe_nonNegF64(pe_minF64(d0, d1));
        },
        .FarthestSide => {
            const d0 = pe_maxF64(center_offset_primary, primary_size - center_offset_primary);
            const d1 = pe_maxF64(center_offset_secondary, secondary_size - center_offset_secondary);
            return pe_nonNegF64(pe_maxF64(d0, d1));
        },
        .FarthestCorner => {
            const primary = pe_maxF64(center_offset_primary, primary_size - center_offset_primary);
            const secondary = pe_maxF64(center_offset_secondary, secondary_size - center_offset_secondary);
            return pe_hypotF64(primary, secondary);
        },
        .ClosestCorner => {
            const primary = pe_nonNegF64(pe_minF64(center_offset_primary, primary_size - center_offset_primary));
            const secondary = pe_nonNegF64(pe_minF64(center_offset_secondary, secondary_size - center_offset_secondary));
            return pe_hypotF64(primary, secondary);
        },
    }
}

/// Resolves a circle/ellipse radius keyword for a single axis (for `ellipse()`,
/// `closest-side` / `farthest-side` inspect only the corresponding axis).
fn cp_resolveAxisRadius(
    kind: ShapeRadiusKeyword,
    length_px: f64,
    axis_size: f64,
    center_offset: f64,
): f64 {
    switch (kind) {
        .Length => return pe_nonNegF64(length_px),
        .ClosestSide, .ClosestCorner => {
            return pe_nonNegF64(pe_minF64(center_offset, axis_size - center_offset));
        },
        .FarthestSide, .FarthestCorner => {
            return pe_nonNegF64(pe_maxF64(center_offset, axis_size - center_offset));
        },
    }
}

struct ClipTokenSpan {
    start: usize = 0;
    end: usize = 0;
}

/// Splits a string on ASCII whitespace, keeping parenthesized groups intact.
fn cp_splitTokens(s: string, out: *[]ClipTokenSpan): usize {
    let count: usize = 0;
    let idx: usize = 0;
    while (idx < s.len && count < out.len) {
        while (idx < s.len && pe_isSpace(s[idx])) {
            idx += 1;
        }
        if (idx >= s.len) break;
        const start = idx;
        let depth: u32 = 0;
        while (idx < s.len) : (idx += 1) {
            const ch = s[idx];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && pe_isSpace(ch)) {
                break;
            }
        }
        out[count] = ClipTokenSpan{ start: start, end: idx };
        count += 1;
    }
    return count;
}

/// Splits a string on top-level commas (outside parentheses).
fn cp_splitCommas(s: string, out: *[]ClipTokenSpan): usize {
    let count: usize = 0;
    let idx: usize = 0;
    let start: usize = 0;
    let depth: u32 = 0;
    while (idx <= s.len && count < out.len) : (idx += 1) {
        const at_end = idx == s.len;
        let is_split = at_end;
        if (!at_end) {
            const ch = s[idx];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')') {
                if (depth > 0) depth -= 1;
            } else if (ch == ',' && depth == 0) {
                is_split = true;
            }
        }
        if (is_split) {
            let a = start;
            let b = idx;
            while (a < b && pe_isSpace(s[a])) a += 1;
            while (b > a && pe_isSpace(s[b - 1])) b -= 1;
            if (b > a) {
                out[count] = ClipTokenSpan{ start: a, end: b };
                count += 1;
            }
            start = idx + 1;
        }
    }
    return count;
}

fn cp_parsePositionComponent(tok: string, basis: f64, is_vertical: bool): f64? {
    if (pe_eqIgnoreCase(tok, "center")) {
        return basis * 0.5;
    }
    if (!is_vertical) {
        if (pe_eqIgnoreCase(tok, "left")) return 0.0;
        if (pe_eqIgnoreCase(tok, "right")) return basis;
    } else {
        if (pe_eqIgnoreCase(tok, "top")) return 0.0;
        if (pe_eqIgnoreCase(tok, "bottom")) return basis;
    }
    const lp = pe_parseLengthPercent(tok, basis);
    if (lp.valid) {
        return lp.value;
    }
    return null;
}

struct ResolvedPos {
    x: f64 = 0.0;
    y: f64 = 0.0;
}

fn cp_parsePosition(
    s: string,
    tokens: []const ClipTokenSpan,
    start_idx: usize,
    tok_count: usize,
    ref_box: LayoutRect,
): ResolvedPos {
    const ox: f64 = @floatCast(ref_box.x);
    const oy: f64 = @floatCast(ref_box.y);
    const w: f64 = @floatCast(ref_box.width);
    const h: f64 = @floatCast(ref_box.height);

    let cx = ox + w * 0.5;
    let cy = oy + h * 0.5;
    if (start_idx >= tok_count) {
        return ResolvedPos{ x: cx, y: cy };
    }
    const t0 = s[tokens[start_idx].start..tokens[start_idx].end];
    if (start_idx + 1 == tok_count) {
        // Single position token: top/bottom sets Y, left/right/length sets X.
        if (pe_eqIgnoreCase(t0, "top")) {
            cy = oy;
        } else if (pe_eqIgnoreCase(t0, "bottom")) {
            cy = oy + h;
        } else if (vx := cp_parsePositionComponent(t0, w, false)) {
            cx = ox + vx;
        }
        return ResolvedPos{ x: cx, y: cy };
    }
    const t1 = s[tokens[start_idx + 1].start..tokens[start_idx + 1].end];
    if (pe_eqIgnoreCase(t0, "top") || pe_eqIgnoreCase(t0, "bottom")) {
        if (vy := cp_parsePositionComponent(t0, h, true)) {
            cy = oy + vy;
        }
        if (vx := cp_parsePositionComponent(t1, w, false)) {
            cx = ox + vx;
        }
    } else {
        if (vx := cp_parsePositionComponent(t0, w, false)) {
            cx = ox + vx;
        }
        if (vy := cp_parsePositionComponent(t1, h, true)) {
            cy = oy + vy;
        }
    }
    return ResolvedPos{ x: cx, y: cy };
}

struct ParsedRadiusToken {
    kind: ShapeRadiusKeyword = .ClosestSide;
    len_px: f64 = 0.0;
    valid: bool = false;
}

fn cp_parseRadiusToken(tok: string, basis: f64): ParsedRadiusToken {
    if (pe_eqIgnoreCase(tok, "closest-side")) {
        return ParsedRadiusToken{ kind: .ClosestSide, len_px: 0.0, valid: true };
    }
    if (pe_eqIgnoreCase(tok, "farthest-side")) {
        return ParsedRadiusToken{ kind: .FarthestSide, len_px: 0.0, valid: true };
    }
    if (pe_eqIgnoreCase(tok, "closest-corner")) {
        return ParsedRadiusToken{ kind: .ClosestCorner, len_px: 0.0, valid: true };
    }
    if (pe_eqIgnoreCase(tok, "farthest-corner")) {
        return ParsedRadiusToken{ kind: .FarthestCorner, len_px: 0.0, valid: true };
    }
    const lp = pe_parseLengthPercent(tok, basis);
    if (lp.valid) {
        return ParsedRadiusToken{ kind: .Length, len_px: lp.value, valid: true };
    }
    return ParsedRadiusToken{ kind: .ClosestSide, len_px: 0.0, valid: false };
}

fn cp_parseInsetShape(inner: string, ref_box: LayoutRect): ClipPathGeometry {
    let toks: [16]ClipTokenSpan = undefined;
    const tok_count = cp_splitTokens(inner, toks[0..16]);
    if (tok_count == 0) {
        return ClipPathGeometry.none();
    }
    // Split inset edges before optional `round` keyword.
    let round_idx: usize = tok_count;
    let idx: usize = 0;
    while (idx < tok_count) : (idx += 1) {
        if (pe_eqIgnoreCase(inner[toks[idx].start..toks[idx].end], "round")) {
            round_idx = idx;
            break;
        }
    }
    if (round_idx == 0 || round_idx > 4) {
        return ClipPathGeometry.none();
    }
    const w: f64 = @floatCast(ref_box.width);
    const h: f64 = @floatCast(ref_box.height);
    let edges: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let e_idx: usize = 0;
    while (e_idx < round_idx) : (e_idx += 1) {
        const basis = if (e_idx == 0 || e_idx == 2) h else w;
        const parsed = pe_parseLengthPercent(inner[toks[e_idx].start..toks[e_idx].end], basis);
        if (!parsed.valid) {
            return ClipPathGeometry.none();
        }
        edges[e_idx] = parsed.value;
    }
    let top_in: f64 = edges[0];
    let right_in: f64 = edges[0];
    let bottom_in: f64 = edges[0];
    let left_in: f64 = edges[0];
    if (round_idx == 2) {
        top_in = edges[0];
        bottom_in = edges[0];
        right_in = edges[1];
        left_in = edges[1];
    } else if (round_idx == 3) {
        top_in = edges[0];
        right_in = edges[1];
        left_in = edges[1];
        bottom_in = edges[2];
    } else if (round_idx == 4) {
        top_in = edges[0];
        right_in = edges[1];
        bottom_in = edges[2];
        left_in = edges[3];
    }
    const ox: f64 = @floatCast(ref_box.x);
    const oy: f64 = @floatCast(ref_box.y);
    const x0 = ox + left_in;
    const y0 = oy + top_in;
    const x1 = ox + w - right_in;
    const y1 = oy + h - bottom_in;
    const rect_w: f32 = @floatCast(pe_nonNegF64(x1 - x0));
    const rect_h: f32 = @floatCast(pe_nonNegF64(y1 - y0));
    const rect_x: f32 = @floatCast(x0);
    const rect_y: f32 = @floatCast(y0);
    const inset_rect = LayoutRect.new(rect_x, rect_y, rect_w, rect_h);

    let radii = CornerRadii.zero();
    if (round_idx + 1 < tok_count) {
        const rad_count = tok_count - (round_idx + 1);
        let r_vals: [4]f32 = [0.0, 0.0, 0.0, 0.0];
        const min_basis = pe_minF64(w, h);
        let r_i: usize = 0;
        while (r_i < rad_count && r_i < 4) : (r_i += 1) {
            const rt = inner[toks[round_idx + 1 + r_i].start..toks[round_idx + 1 + r_i].end];
            const lp = pe_parseLengthPercent(rt, min_basis);
            if (lp.valid) {
                const rf: f32 = @floatCast(pe_nonNegF64(lp.value));
                r_vals[r_i] = rf;
            }
        }
        if (rad_count == 1) {
            radii = CornerRadii.uniform(r_vals[0]);
        } else if (rad_count == 2) {
            radii = CornerRadii{
                top_left: CornerRadius.circular(r_vals[0]),
                top_right: CornerRadius.circular(r_vals[1]),
                bottom_right: CornerRadius.circular(r_vals[0]),
                bottom_left: CornerRadius.circular(r_vals[1]),
            };
        } else if (rad_count == 3) {
            radii = CornerRadii{
                top_left: CornerRadius.circular(r_vals[0]),
                top_right: CornerRadius.circular(r_vals[1]),
                bottom_right: CornerRadius.circular(r_vals[2]),
                bottom_left: CornerRadius.circular(r_vals[1]),
            };
        } else {
            radii = CornerRadii{
                top_left: CornerRadius.circular(r_vals[0]),
                top_right: CornerRadius.circular(r_vals[1]),
                bottom_right: CornerRadius.circular(r_vals[2]),
                bottom_left: CornerRadius.circular(r_vals[3]),
            };
        }
        radii = normalizeCornerRadii(inset_rect.width, inset_rect.height, radii);
    }

    return ClipPathGeometry{
        kind: .Inset,
        reference_box: ref_box,
        inset_rect: inset_rect,
        radii: radii,
    };
}

fn cp_parseCircleShape(inner: string, ref_box: LayoutRect): ClipPathGeometry {
    let toks: [8]ClipTokenSpan = undefined;
    const tok_count = cp_splitTokens(inner, toks[0..8]);
    let at_idx: usize = tok_count;
    let idx: usize = 0;
    while (idx < tok_count) : (idx += 1) {
        if (pe_eqIgnoreCase(inner[toks[idx].start..toks[idx].end], "at")) {
            at_idx = idx;
            break;
        }
    }
    const ox: f64 = @floatCast(ref_box.x);
    const oy: f64 = @floatCast(ref_box.y);
    const w: f64 = @floatCast(ref_box.width);
    const h: f64 = @floatCast(ref_box.height);

    const pos = if (at_idx + 1 < tok_count)
        cp_parsePosition(inner, toks[0..tok_count], at_idx + 1, tok_count, ref_box)
    else
        ResolvedPos{ x: ox + w * 0.5, y: oy + h * 0.5 };

    // CSS Shapes 1 §2.2: circle() percentage radius resolves against
    // `sqrt(w^2 + h^2) / sqrt(2)`.
    const diag_basis = pe_hypotF64(w, h) / @sqrt(@as(f64, 2.0));
    let rad_kind: ShapeRadiusKeyword = .ClosestSide;
    let rad_len: f64 = 0.0;
    if (at_idx >= 1) {
        const parsed = cp_parseRadiusToken(inner[toks[0].start..toks[0].end], diag_basis);
        if (!parsed.valid) {
            return ClipPathGeometry.none();
        }
        rad_kind = parsed.kind;
        rad_len = parsed.len_px;
    }
    const r = resolveShapeRadius(rad_kind, rad_len, w, h, pos.x - ox, pos.y - oy);
    const cx_f: f32 = @floatCast(pos.x);
    const cy_f: f32 = @floatCast(pos.y);
    const r_f: f32 = @floatCast(r);
    return ClipPathGeometry{
        kind: .Circle,
        reference_box: ref_box,
        cx: cx_f,
        cy: cy_f,
        rx: r_f,
        ry: r_f,
    };
}

fn cp_parseEllipseShape(inner: string, ref_box: LayoutRect): ClipPathGeometry {
    let toks: [8]ClipTokenSpan = undefined;
    const tok_count = cp_splitTokens(inner, toks[0..8]);
    let at_idx: usize = tok_count;
    let idx: usize = 0;
    while (idx < tok_count) : (idx += 1) {
        if (pe_eqIgnoreCase(inner[toks[idx].start..toks[idx].end], "at")) {
            at_idx = idx;
            break;
        }
    }
    const ox: f64 = @floatCast(ref_box.x);
    const oy: f64 = @floatCast(ref_box.y);
    const w: f64 = @floatCast(ref_box.width);
    const h: f64 = @floatCast(ref_box.height);

    const pos = if (at_idx + 1 < tok_count)
        cp_parsePosition(inner, toks[0..tok_count], at_idx + 1, tok_count, ref_box)
    else
        ResolvedPos{ x: ox + w * 0.5, y: oy + h * 0.5 };

    let rx_kind: ShapeRadiusKeyword = .ClosestSide;
    let rx_len: f64 = 0.0;
    let ry_kind: ShapeRadiusKeyword = .ClosestSide;
    let ry_len: f64 = 0.0;
    if (at_idx >= 1) {
        const px_r = cp_parseRadiusToken(inner[toks[0].start..toks[0].end], w);
        if (!px_r.valid) return ClipPathGeometry.none();
        rx_kind = px_r.kind;
        rx_len = px_r.len_px;
    }
    if (at_idx >= 2) {
        const py_r = cp_parseRadiusToken(inner[toks[1].start..toks[1].end], h);
        if (!py_r.valid) return ClipPathGeometry.none();
        ry_kind = py_r.kind;
        ry_len = py_r.len_px;
    }
    const rx = cp_resolveAxisRadius(rx_kind, rx_len, w, pos.x - ox);
    const ry = cp_resolveAxisRadius(ry_kind, ry_len, h, pos.y - oy);
    const cx_f: f32 = @floatCast(pos.x);
    const cy_f: f32 = @floatCast(pos.y);
    const rx_f: f32 = @floatCast(rx);
    const ry_f: f32 = @floatCast(ry);
    return ClipPathGeometry{
        kind: .Ellipse,
        reference_box: ref_box,
        cx: cx_f,
        cy: cy_f,
        rx: rx_f,
        ry: ry_f,
    };
}

fn cp_parsePolygonShape(inner: string, ref_box: LayoutRect): ClipPathGeometry {
    let parts: [MAX_CLIP_POLYGON_POINTS + 1]ClipTokenSpan = undefined;
    const part_count = cp_splitCommas(inner, parts[0 .. MAX_CLIP_POLYGON_POINTS + 1]);
    if (part_count == 0) {
        return ClipPathGeometry.none();
    }
    let fill_rule: ClipFillRule = .NonZero;
    let start_idx: usize = 0;
    const first_part = pe_trim(inner[parts[0].start..parts[0].end]);
    if (pe_eqIgnoreCase(first_part, "evenodd")) {
        fill_rule = .EvenOdd;
        start_idx = 1;
    } else if (pe_eqIgnoreCase(first_part, "nonzero")) {
        fill_rule = .NonZero;
        start_idx = 1;
    }
    const ox: f64 = @floatCast(ref_box.x);
    const oy: f64 = @floatCast(ref_box.y);
    const w: f64 = @floatCast(ref_box.width);
    const h: f64 = @floatCast(ref_box.height);

    let out = ClipPathGeometry{
        kind: .Polygon,
        fill_rule: fill_rule,
        reference_box: ref_box,
    };
    let idx = start_idx;
    while (idx < part_count && out.polygon_len < MAX_CLIP_POLYGON_POINTS) : (idx += 1) {
        const seg = inner[parts[idx].start..parts[idx].end];
        let xy_toks: [4]ClipTokenSpan = undefined;
        const xy_count = cp_splitTokens(seg, xy_toks[0..4]);
        if (xy_count < 2) {
            return ClipPathGeometry.none();
        }
        const lx = pe_parseLengthPercent(seg[xy_toks[0].start..xy_toks[0].end], w);
        const ly = pe_parseLengthPercent(seg[xy_toks[1].start..xy_toks[1].end], h);
        if (!lx.valid || !ly.valid) {
            return ClipPathGeometry.none();
        }
        const px_f: f32 = @floatCast(ox + lx.value);
        const py_f: f32 = @floatCast(oy + ly.value);
        out.polygon_points[out.polygon_len] = LayoutPoint.new(px_f, py_f);
        out.polygon_len += 1;
    }
    if (out.polygon_len < 3) {
        return ClipPathGeometry.none();
    }
    return out;
}

/// Parses a CSS `clip-path` value string against `ref_box` into `ClipPathGeometry`.
/// Supports `none`, `url(...)`, geometry-box keywords, `inset()`, `circle()`,
/// `ellipse()`, and `polygon(evenodd|nonzero, ...)`.
pub fn parseClipPath(raw: string, ref_box: LayoutRect): ClipPathGeometry {
    const trimmed = pe_trim(raw);
    if (trimmed.len == 0 || pe_eqIgnoreCase(trimmed, "none")) {
        return ClipPathGeometry.none();
    }
    if (pe_hasPrefixIgnoreCase(trimmed, "url(")) {
        return ClipPathGeometry{
            kind: .None,
            reference_box: ref_box,
            is_url_unsupported: true,
        };
    }
    // Check standalone geometry-box keywords.
    if (pe_eqIgnoreCase(trimmed, "border-box")
        || pe_eqIgnoreCase(trimmed, "padding-box")
        || pe_eqIgnoreCase(trimmed, "content-box")
        || pe_eqIgnoreCase(trimmed, "margin-box")
        || pe_eqIgnoreCase(trimmed, "fill-box")
        || pe_eqIgnoreCase(trimmed, "stroke-box")
        || pe_eqIgnoreCase(trimmed, "view-box"))
    {
        let gb: ShapeGeometryBoxKind = .BorderBox;
        if (pe_eqIgnoreCase(trimmed, "padding-box")) gb = .PaddingBox;
        if (pe_eqIgnoreCase(trimmed, "content-box")) gb = .ContentBox;
        if (pe_eqIgnoreCase(trimmed, "margin-box")) gb = .MarginBox;
        if (pe_eqIgnoreCase(trimmed, "fill-box")) gb = .FillBox;
        if (pe_eqIgnoreCase(trimmed, "stroke-box")) gb = .StrokeBox;
        if (pe_eqIgnoreCase(trimmed, "view-box")) gb = .ViewBox;
        return ClipPathGeometry{
            kind: .GeometryBox,
            geometry_box: gb,
            reference_box: ref_box,
            inset_rect: ref_box,
        };
    }
    // Extract function name and parenthesized argument body.
    const open_opt = pe_findByte(trimmed, '(', 0);
    if (open_idx := open_opt) {
        const close_opt = pe_findMatchingParen(trimmed, open_idx);
        if (close_idx := close_opt) {
            const fn_name = pe_trim(trimmed[0..open_idx]);
            const inner = pe_trim(trimmed[open_idx + 1 .. close_idx]);
            if (pe_eqIgnoreCase(fn_name, "inset")) {
                return cp_parseInsetShape(inner, ref_box);
            }
            if (pe_eqIgnoreCase(fn_name, "circle")) {
                return cp_parseCircleShape(inner, ref_box);
            }
            if (pe_eqIgnoreCase(fn_name, "ellipse")) {
                return cp_parseEllipseShape(inner, ref_box);
            }
            if (pe_eqIgnoreCase(fn_name, "polygon")) {
                return cp_parsePolygonShape(inner, ref_box);
            }
        }
    }
    return ClipPathGeometry.none();
}

/// Computes the axis-aligned bounding box of a resolved `ClipPathGeometry`.
pub fn clipPathBoundingBox(shape: *const ClipPathGeometry): LayoutRect {
    switch (shape.kind) {
        .None => return shape.reference_box,
        .Inset, .GeometryBox => return shape.inset_rect,
        .Circle, .Ellipse => {
            return LayoutRect.new(
                shape.cx - shape.rx,
                shape.cy - shape.ry,
                shape.rx * 2.0,
                shape.ry * 2.0,
            );
        },
        .Polygon => {
            if (shape.polygon_len == 0) {
                return LayoutRect.zero();
            }
            let min_x = shape.polygon_points[0].x;
            let min_y = shape.polygon_points[0].y;
            let max_x = min_x;
            let max_y = min_y;
            let idx: usize = 1;
            while (idx < shape.polygon_len) : (idx += 1) {
                const pt = shape.polygon_points[idx];
                if (pt.x < min_x) min_x = pt.x;
                if (pt.y < min_y) min_y = pt.y;
                if (pt.x > max_x) max_x = pt.x;
                if (pt.y > max_y) max_y = pt.y;
            }
            return LayoutRect.new(min_x, min_y, pe_nonNegF32(max_x - min_x), pe_nonNegF32(max_y - min_y));
        },
        .Path => return shape.reference_box,
    }
}

/// Exact point-in-clip-path hit test.
/// Supports `Inset` (with rounded corners), `Circle`, `Ellipse`, `GeometryBox`,
/// and `Polygon` using horizontal ray-casting (even-odd) and Dan Sunday's
/// winding-number algorithm (non-zero).
pub fn clipPathContainsPoint(shape: *const ClipPathGeometry, px: f32, py: f32): bool {
    if (!std.math.isFinite(px) || !std.math.isFinite(py)) {
        return false;
    }
    switch (shape.kind) {
        .None => return true,
        .GeometryBox => return shape.inset_rect.containsPoint(px, py),
        .Inset => {
            const rr = RoundedRect{
                rect: shape.inset_rect,
                radii: shape.radii,
            };
            return roundedRectContainsPoint(rr, px, py);
        },
        .Circle => {
            if (shape.rx <= 0.0) {
                return false;
            }
            const dx: f64 = @floatCast(px - shape.cx);
            const dy: f64 = @floatCast(py - shape.cy);
            const r: f64 = @floatCast(shape.rx);
            return dx * dx + dy * dy <= r * r;
        },
        .Ellipse => {
            if (shape.rx <= 0.0 || shape.ry <= 0.0) {
                return false;
            }
            const dx: f64 = @floatCast(px - shape.cx);
            const dy: f64 = @floatCast(py - shape.cy);
            const rx: f64 = @floatCast(shape.rx);
            const ry: f64 = @floatCast(shape.ry);
            const nx = dx / rx;
            const ny = dy / ry;
            return nx * nx + ny * ny <= 1.0;
        },
        .Polygon => {
            const n = shape.polygon_len;
            if (n < 3) {
                return false;
            }
            const pxf: f64 = @floatCast(px);
            const pyf: f64 = @floatCast(py);
            if (shape.fill_rule == .EvenOdd) {
                // Horizontal ray-casting to +infinity.
                let inside = false;
                let prev = n - 1;
                let curr: usize = 0;
                while (curr < n) : (curr += 1) {
                    const ax: f64 = @floatCast(shape.polygon_points[prev].x);
                    const ay: f64 = @floatCast(shape.polygon_points[prev].y);
                    const bx: f64 = @floatCast(shape.polygon_points[curr].x);
                    const by: f64 = @floatCast(shape.polygon_points[curr].y);
                    const cond_a = ay > pyf;
                    const cond_b = by > pyf;
                    if (cond_a != cond_b) {
                        const denom = by - ay;
                        if (pe_absF64(denom) > PE_EPSILON_F64) {
                            const x_intersect = ax + ((pyf - ay) * (bx - ax)) / denom;
                            if (pxf < x_intersect) {
                                inside = !inside;
                            }
                        }
                    }
                    prev = curr;
                }
                return inside;
            }
            // NonZero winding number algorithm.
            let winding: i32 = 0;
            let prev = n - 1;
            let curr: usize = 0;
            while (curr < n) : (curr += 1) {
                const ax: f64 = @floatCast(shape.polygon_points[prev].x);
                const ay: f64 = @floatCast(shape.polygon_points[prev].y);
                const bx: f64 = @floatCast(shape.polygon_points[curr].x);
                const by: f64 = @floatCast(shape.polygon_points[curr].y);
                if (ay <= pyf) {
                    if (by > pyf) {
                        // Upward crossing: check if point is left of edge.
                        const cross = (bx - ax) * (pyf - ay) - (pxf - ax) * (by - ay);
                        if (cross > 0.0) {
                            winding += 1;
                        }
                    }
                } else {
                    if (by <= pyf) {
                        // Downward crossing: check if point is right of edge.
                        const cross = (bx - ax) * (pyf - ay) - (pxf - ax) * (by - ay);
                        if (cross < 0.0) {
                            winding -= 1;
                        }
                    }
                }
                prev = curr;
            }
            return winding != 0;
        },
        .Path => return shape.reference_box.containsPoint(px, py),
    }
}

/// Lowers a `ClipPathGeometry` into an owned `PaintPath` (4-segment cubic Bezier
/// approximation for Circle/Ellipse, polygon edges for Polygon, rounded rect for Inset).
pub fn clipPathToPaintPath(allocator: std.mem.Allocator, shape: *const ClipPathGeometry): PaintPath! {
    switch (shape.kind) {
        .None => return PaintPath.init(allocator),
        .GeometryBox => return buildRoundedRectPath(allocator, shape.inset_rect, CornerRadii.zero()),
        .Inset => return buildRoundedRectPath(allocator, shape.inset_rect, shape.radii),
        .Circle, .Ellipse => {
            let path = PaintPath.init(allocator);
            if (shape.rx <= 0.0 || shape.ry <= 0.0) {
                return path;
            }
            const cx = shape.cx;
            const cy = shape.cy;
            const rx = shape.rx;
            const ry = shape.ry;
            const kx = rx * PE_KAPPA;
            const ky = ry * PE_KAPPA;
            path.push(PaintPathElement.moveTo(LayoutPoint.new(cx + rx, cy)))?;
            path.push(PaintPathElement.cubicTo(
                LayoutPoint.new(cx + rx, cy + ky),
                LayoutPoint.new(cx + kx, cy + ry),
                LayoutPoint.new(cx, cy + ry),
            ))?;
            path.push(PaintPathElement.cubicTo(
                LayoutPoint.new(cx - kx, cy + ry),
                LayoutPoint.new(cx - rx, cy + ky),
                LayoutPoint.new(cx - rx, cy),
            ))?;
            path.push(PaintPathElement.cubicTo(
                LayoutPoint.new(cx - rx, cy - ky),
                LayoutPoint.new(cx - kx, cy - ry),
                LayoutPoint.new(cx, cy - ry),
            ))?;
            path.push(PaintPathElement.cubicTo(
                LayoutPoint.new(cx + kx, cy - ry),
                LayoutPoint.new(cx + rx, cy - ky),
                LayoutPoint.new(cx + rx, cy),
            ))?;
            path.push(PaintPathElement.close())?;
            path.bounds = LayoutRect.new(cx - rx, cy - ry, rx * 2.0, ry * 2.0);
            return path;
        },
        .Polygon => {
            let path = PaintPath.init(allocator);
            if (shape.polygon_len == 0) {
                return path;
            }
            path.push(PaintPathElement.moveTo(shape.polygon_points[0]))?;
            let idx: usize = 1;
            while (idx < shape.polygon_len) : (idx += 1) {
                path.push(PaintPathElement.lineTo(shape.polygon_points[idx]))?;
            }
            path.push(PaintPathElement.close())?;
            path.recomputeBounds();
            return path;
        },
        .Path => return PaintPath.init(allocator),
    }
}

/// Reflects `last_control` across `current` for smooth cubic/quadratic SVG path commands
/// (1:1 port of `clip_path.rs::reflect_point`).
fn cp_reflectPoint(last_control: LayoutPoint?, current: LayoutPoint): LayoutPoint {
    if (ctrl := last_control) {
        return LayoutPoint.new(2.0 * current.x - ctrl.x, 2.0 * current.y - ctrl.y);
    }
    return current;
}

/// Parses an SVG `path("...")` command string into an owned `PaintPath` translated
/// by `(origin_x, origin_y)` (port of `clip_path.rs::svg_path_to_bezpath`).
/// Supports M/m, L/l, H/h, V/v, C/c, S/s, Q/q, T/t, Z/z.
pub fn parseSvgPathToPaintPath(
    allocator: std.mem.Allocator,
    d: string,
    origin_x: f32,
    origin_y: f32,
): PaintPath! {
    let path = PaintPath.init(allocator);
    let idx: usize = 0;
    let cmd: u8 = 0;
    let current = LayoutPoint.new(origin_x, origin_y);
    let subpath_start = current;
    let last_cubic_ctrl: LayoutPoint? = null;
    let last_quad_ctrl: LayoutPoint? = null;

    while (idx < d.len) {
        while (idx < d.len && (pe_isSpace(d[idx]) || d[idx] == ',')) {
            idx += 1;
        }
        if (idx >= d.len) break;
        const ch = d[idx];
        const is_alpha = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
        if (is_alpha) {
            cmd = ch;
            idx += 1;
            if (cmd == 'Z' || cmd == 'z') {
                path.push(PaintPathElement.close())?;
                current = subpath_start;
                last_cubic_ctrl = null;
                last_quad_ctrl = null;
                continue;
            }
        }
        if (cmd == 0) break;

        if (cmd == 'M' || cmd == 'm' || cmd == 'L' || cmd == 'l' || cmd == 'T' || cmd == 't') {
            const nx = pe_parseNumberAt(d, idx);
            if (!nx.valid) break;
            idx = nx.end_idx;
            while (idx < d.len && (pe_isSpace(d[idx]) || d[idx] == ',')) idx += 1;
            const ny = pe_parseNumberAt(d, idx);
            if (!ny.valid) break;
            idx = ny.end_idx;

            const vx: f32 = @floatCast(nx.value);
            const vy: f32 = @floatCast(ny.value);
            const is_rel = cmd >= 'a' && cmd <= 'z';
            const pt = if (is_rel)
                LayoutPoint.new(current.x + vx, current.y + vy)
            else
                LayoutPoint.new(origin_x + vx, origin_y + vy);

            if (cmd == 'M' || cmd == 'm') {
                path.push(PaintPathElement.moveTo(pt))?;
                current = pt;
                subpath_start = pt;
                last_cubic_ctrl = null;
                last_quad_ctrl = null;
                cmd = if (cmd == 'M') 'L' else 'l';
            } else if (cmd == 'L' || cmd == 'l') {
                path.push(PaintPathElement.lineTo(pt))?;
                current = pt;
                last_cubic_ctrl = null;
                last_quad_ctrl = null;
            } else {
                const ctrl = cp_reflectPoint(last_quad_ctrl, current);
                path.push(PaintPathElement.quadTo(ctrl, pt))?;
                last_quad_ctrl = ctrl;
                last_cubic_ctrl = null;
                current = pt;
            }
        } else if (cmd == 'H' || cmd == 'h' || cmd == 'V' || cmd == 'v') {
            const nv = pe_parseNumberAt(d, idx);
            if (!nv.valid) break;
            idx = nv.end_idx;
            const vf: f32 = @floatCast(nv.value);
            if (cmd == 'H') {
                current = LayoutPoint.new(origin_x + vf, current.y);
            } else if (cmd == 'h') {
                current = LayoutPoint.new(current.x + vf, current.y);
            } else if (cmd == 'V') {
                current = LayoutPoint.new(current.x, origin_y + vf);
            } else {
                current = LayoutPoint.new(current.x, current.y + vf);
            }
            path.push(PaintPathElement.lineTo(current))?;
            last_cubic_ctrl = null;
            last_quad_ctrl = null;
        } else if (cmd == 'Q' || cmd == 'q' || cmd == 'S' || cmd == 's') {
            let nums: [4]f32 = [0.0, 0.0, 0.0, 0.0];
            let k: usize = 0;
            let ok = true;
            while (k < 4) : (k += 1) {
                while (idx < d.len && (pe_isSpace(d[idx]) || d[idx] == ',')) idx += 1;
                const parsed = pe_parseNumberAt(d, idx);
                if (!parsed.valid) {
                    ok = false;
                    break;
                }
                idx = parsed.end_idx;
                const fv: f32 = @floatCast(parsed.value);
                nums[k] = fv;
            }
            if (!ok) break;
            const is_rel = cmd >= 'a' && cmd <= 'z';
            const p1 = if (is_rel)
                LayoutPoint.new(current.x + nums[0], current.y + nums[1])
            else
                LayoutPoint.new(origin_x + nums[0], origin_y + nums[1]);
            const p2 = if (is_rel)
                LayoutPoint.new(current.x + nums[2], current.y + nums[3])
            else
                LayoutPoint.new(origin_x + nums[2], origin_y + nums[3]);

            if (cmd == 'Q' || cmd == 'q') {
                path.push(PaintPathElement.quadTo(p1, p2))?;
                last_quad_ctrl = p1;
                last_cubic_ctrl = null;
                current = p2;
            } else {
                const c1 = cp_reflectPoint(last_cubic_ctrl, current);
                path.push(PaintPathElement.cubicTo(c1, p1, p2))?;
                last_cubic_ctrl = p1;
                last_quad_ctrl = null;
                current = p2;
            }
        } else if (cmd == 'C' || cmd == 'c') {
            let nums: [6]f32 = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0];
            let k: usize = 0;
            let ok = true;
            while (k < 6) : (k += 1) {
                while (idx < d.len && (pe_isSpace(d[idx]) || d[idx] == ',')) idx += 1;
                const parsed = pe_parseNumberAt(d, idx);
                if (!parsed.valid) {
                    ok = false;
                    break;
                }
                idx = parsed.end_idx;
                const fv: f32 = @floatCast(parsed.value);
                nums[k] = fv;
            }
            if (!ok) break;
            const is_rel = cmd == 'c';
            const c1 = if (is_rel)
                LayoutPoint.new(current.x + nums[0], current.y + nums[1])
            else
                LayoutPoint.new(origin_x + nums[0], origin_y + nums[1]);
            const c2 = if (is_rel)
                LayoutPoint.new(current.x + nums[2], current.y + nums[3])
            else
                LayoutPoint.new(origin_x + nums[2], origin_y + nums[3]);
            const end_pt = if (is_rel)
                LayoutPoint.new(current.x + nums[4], current.y + nums[5])
            else
                LayoutPoint.new(origin_x + nums[4], origin_y + nums[5]);
            path.push(PaintPathElement.cubicTo(c1, c2, end_pt))?;
            last_cubic_ctrl = c2;
            last_quad_ctrl = null;
            current = end_pt;
        } else {
            // Skip unrecognized command tokens cleanly.
            idx += 1;
        }
    }
    path.recomputeBounds();
    return path;
}

// ============================================================================
// Section 3: filters.rs — CSS Filter Effects 1 Chain & Ink Outset
// ============================================================================
// 1:1 port of `moli-layout/src/paint/filters.rs` (Blitz d788124a).

/// Discriminant for a single CSS Filter Effects 1 operation.
pub enum FilterOpKind: u8 {
    Blur = 0,
    Brightness = 1,
    Contrast = 2,
    Grayscale = 3,
    HueRotate = 4,
    Invert = 5,
    Opacity = 6,
    Saturate = 7,
    Sepia = 8,
    DropShadow = 9,
}

/// Single resolved CSS filter operation.
pub struct FilterOp {
    kind: FilterOpKind = .Blur;
    /// Scalar parameter: blur radius (px), ratio (brightness/contrast/etc.), or angle (radians).
    amount: f32 = 0.0;
    /// Drop-shadow horizontal offset in CSS px.
    offset_x: f32 = 0.0;
    /// Drop-shadow vertical offset in CSS px.
    offset_y: f32 = 0.0;
    /// Drop-shadow Gaussian blur radius in CSS px.
    blur_radius: f32 = 0.0;
    /// Drop-shadow color.
    color: stylo.RgbaColor = PE_COLOR_BLACK;
}

pub const MAX_FILTER_OPS: usize = 16;

/// Ordered chain of non-identity CSS filter operations (`ProjectedFilters`).
pub struct FilterChain {
    ops: [MAX_FILTER_OPS]FilterOp = undefined;
    len: usize = 0;
    has_identity_effect: bool = false;
    skipped_url: bool = false;
    has_backdrop_filter: bool = false;

    static fn empty(): FilterChain {
        return FilterChain{};
    }

    fn isEmpty(): bool {
        return _.len == 0;
    }

    fn push(*_, op: FilterOp) {
        if (_.len < MAX_FILTER_OPS) {
            _.ops[_.len] = op;
            _.len += 1;
        }
    }
}

/// Returns true when a color filter operation is an exact mathematical identity
/// (1:1 port of `filters.rs::is_identity_color_filter`).
pub fn isIdentityColorFilter(op: FilterOp): bool {
    switch (op.kind) {
        .Brightness, .Contrast, .Opacity, .Saturate => return op.amount == 1.0,
        .Grayscale, .HueRotate, .Invert, .Sepia => return op.amount == 0.0,
        .Blur, .DropShadow => return false,
    }
}

fn flt_parseDropShadow(inner: string): FilterOp? {
    let toks: [8]ClipTokenSpan = undefined;
    const tok_count = cp_splitTokens(inner, toks[0..8]);
    if (tok_count < 2) {
        return null;
    }
    let lengths: [3]f32 = [0.0, 0.0, 0.0];
    let len_count: usize = 0;
    let color = PE_COLOR_BLACK;
    let has_color = false;

    let idx: usize = 0;
    while (idx < tok_count) : (idx += 1) {
        const tok = inner[toks[idx].start..toks[idx].end];
        const lp = pe_parseLengthPercent(tok, 0.0);
        if (lp.valid && !lp.is_percent && len_count < 3) {
            const vf: f32 = @floatCast(lp.value);
            lengths[len_count] = vf;
            len_count += 1;
        } else if (!has_color) {
            if (parsed_col := pe_parseCssColor(tok)) {
                color = parsed_col;
                has_color = true;
            }
        }
    }
    if (len_count < 2) {
        return null;
    }
    return FilterOp{
        kind: .DropShadow,
        offset_x: lengths[0],
        offset_y: lengths[1],
        blur_radius: pe_nonNegF32(lengths[2]),
        color: color,
    };
}

/// Parses a CSS `filter` property string into a `FilterChain`, dropping
/// identity color filters and recording `has_identity_effect` / `skipped_url`
/// (1:1 port of `filters.rs::project_filters`).
pub fn parseFilterChain(raw: string): FilterChain {
    let chain = FilterChain.empty();
    const trimmed = pe_trim(raw);
    if (trimmed.len == 0 || pe_eqIgnoreCase(trimmed, "none")) {
        return chain;
    }
    let pos: usize = 0;
    while (pos < trimmed.len) {
        while (pos < trimmed.len && pe_isSpace(trimmed[pos])) {
            pos += 1;
        }
        if (pos >= trimmed.len) break;
        const open_opt = pe_findByte(trimmed, '(', pos);
        if (open_idx := open_opt) {
            const close_opt = pe_findMatchingParen(trimmed, open_idx);
            if (close_idx := close_opt) {
                const fn_name = pe_trim(trimmed[pos..open_idx]);
                const inner = pe_trim(trimmed[open_idx + 1 .. close_idx]);
                pos = close_idx + 1;

                if (pe_eqIgnoreCase(fn_name, "url")) {
                    chain.skipped_url = true;
                    continue;
                }
                let parsed_op: FilterOp? = null;
                if (pe_eqIgnoreCase(fn_name, "blur")) {
                    if (inner.len == 0) {
                        parsed_op = FilterOp{ kind: .Blur, amount: 0.0 };
                    } else {
                        const lp = pe_parseLengthPercent(inner, 0.0);
                        if (lp.valid) {
                            const r: f32 = @floatCast(pe_nonNegF64(lp.value));
                            parsed_op = FilterOp{ kind: .Blur, amount: r };
                        }
                    }
                } else if (pe_eqIgnoreCase(fn_name, "brightness")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 1.0);
                    parsed_op = FilterOp{ kind: .Brightness, amount: pe_nonNegF32(v) };
                } else if (pe_eqIgnoreCase(fn_name, "contrast")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 1.0);
                    parsed_op = FilterOp{ kind: .Contrast, amount: pe_nonNegF32(v) };
                } else if (pe_eqIgnoreCase(fn_name, "grayscale")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 0.0);
                    parsed_op = FilterOp{ kind: .Grayscale, amount: pe_clampF32(v, 0.0, 1.0) };
                } else if (pe_eqIgnoreCase(fn_name, "hue-rotate")) {
                    const v = if (inner.len == 0) 0.0 else (pe_parseAngleRadians(inner) ?? 0.0);
                    parsed_op = FilterOp{ kind: .HueRotate, amount: v };
                } else if (pe_eqIgnoreCase(fn_name, "invert")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 0.0);
                    parsed_op = FilterOp{ kind: .Invert, amount: pe_clampF32(v, 0.0, 1.0) };
                } else if (pe_eqIgnoreCase(fn_name, "opacity")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 1.0);
                    parsed_op = FilterOp{ kind: .Opacity, amount: pe_clampF32(v, 0.0, 1.0) };
                } else if (pe_eqIgnoreCase(fn_name, "saturate")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 1.0);
                    parsed_op = FilterOp{ kind: .Saturate, amount: pe_nonNegF32(v) };
                } else if (pe_eqIgnoreCase(fn_name, "sepia")) {
                    const v = if (inner.len == 0) 1.0 else (pe_parseNumberOrPercent(inner) ?? 0.0);
                    parsed_op = FilterOp{ kind: .Sepia, amount: pe_clampF32(v, 0.0, 1.0) };
                } else if (pe_eqIgnoreCase(fn_name, "drop-shadow")) {
                    parsed_op = flt_parseDropShadow(inner);
                }

                if (op := parsed_op) {
                    if (isIdentityColorFilter(op)) {
                        chain.has_identity_effect = true;
                    } else {
                        chain.push(op);
                    }
                }
            } else {
                break;
            }
        } else {
            break;
        }
    }
    return chain;
}

/// Computes the positive ink-overflow outset on each edge caused by `blur()`
/// and `drop-shadow()` filters (3x Gaussian blur radius + directional shadow offset).
/// Mirrors AnyRender's filter expansion rectangle used by Blitz (`filters.rs::expanded_filter_clip`).
pub fn computeFilterInkOutset(chain: *const FilterChain): EdgeSizes {
    let left_out: f32 = 0.0;
    let top_out: f32 = 0.0;
    let right_out: f32 = 0.0;
    let bottom_out: f32 = 0.0;

    let idx: usize = 0;
    while (idx < chain.len) : (idx += 1) {
        const op = chain.ops[idx];
        switch (op.kind) {
            .Blur => {
                const expansion = pe_nonNegF32(op.amount) * 3.0;
                left_out = pe_maxF32(left_out, expansion);
                top_out = pe_maxF32(top_out, expansion);
                right_out = pe_maxF32(right_out, expansion);
                bottom_out = pe_maxF32(bottom_out, expansion);
            },
            .DropShadow => {
                const expansion = pe_nonNegF32(op.blur_radius) * 3.0;
                const ox = op.offset_x;
                const oy = op.offset_y;
                const neg_ox = -ox;
                const neg_oy = -oy;
                left_out = pe_maxF32(left_out, expansion + pe_nonNegF32(neg_ox));
                top_out = pe_maxF32(top_out, expansion + pe_nonNegF32(neg_oy));
                right_out = pe_maxF32(right_out, expansion + pe_nonNegF32(ox));
                bottom_out = pe_maxF32(bottom_out, expansion + pe_nonNegF32(oy));
            },
            .Brightness, .Contrast, .Grayscale, .HueRotate, .Invert, .Opacity, .Saturate, .Sepia => {},
        }
    }
    return EdgeSizes{
        top: top_out,
        right: right_out,
        bottom: bottom_out,
        left: left_out,
    };
}

/// Expands `rect` by the filter chain's ink outset (`filters.rs::expanded_filter_clip`).
pub fn expandedFilterClip(rect: LayoutRect, chain: *const FilterChain): LayoutRect {
    const outset = computeFilterInkOutset(chain);
    return rect.outsetBy(outset.top, outset.right, outset.bottom, outset.left);
}

/// Applies the CSS Filter Effects 1 color-matrix operations in `chain` to an RGBA color.
pub fn applyColorFilterToRgba(chain: *const FilterChain, color: stylo.RgbaColor): stylo.RgbaColor {
    let r: f32 = @as(f32, @floatFromInt(color.r)) / 255.0;
    let g: f32 = @as(f32, @floatFromInt(color.g)) / 255.0;
    let b: f32 = @as(f32, @floatFromInt(color.b)) / 255.0;
    let a: f32 = @as(f32, @floatFromInt(color.a)) / 255.0;

    let idx: usize = 0;
    while (idx < chain.len) : (idx += 1) {
        const op = chain.ops[idx];
        switch (op.kind) {
            .Brightness => {
                r = pe_clampF32(r * op.amount, 0.0, 1.0);
                g = pe_clampF32(g * op.amount, 0.0, 1.0);
                b = pe_clampF32(b * op.amount, 0.0, 1.0);
            },
            .Contrast => {
                const c = op.amount;
                r = pe_clampF32((r - 0.5) * c + 0.5, 0.0, 1.0);
                g = pe_clampF32((g - 0.5) * c + 0.5, 0.0, 1.0);
                b = pe_clampF32((b - 0.5) * c + 0.5, 0.0, 1.0);
            },
            .Grayscale => {
                const t = pe_clampF32(op.amount, 0.0, 1.0);
                const lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                r = pe_clampF32(r + (lum - r) * t, 0.0, 1.0);
                g = pe_clampF32(g + (lum - g) * t, 0.0, 1.0);
                b = pe_clampF32(b + (lum - b) * t, 0.0, 1.0);
            },
            .Sepia => {
                const t = pe_clampF32(op.amount, 0.0, 1.0);
                const sr = pe_clampF32(0.393 * r + 0.769 * g + 0.189 * b, 0.0, 1.0);
                const sg = pe_clampF32(0.349 * r + 0.686 * g + 0.168 * b, 0.0, 1.0);
                const sb = pe_clampF32(0.272 * r + 0.534 * g + 0.131 * b, 0.0, 1.0);
                r = r + (sr - r) * t;
                g = g + (sg - g) * t;
                b = b + (sb - b) * t;
            },
            .Invert => {
                const t = pe_clampF32(op.amount, 0.0, 1.0);
                r = r + ((1.0 - r) - r) * t;
                g = g + ((1.0 - g) - g) * t;
                b = b + ((1.0 - b) - b) * t;
            },
            .Opacity => {
                a = pe_clampF32(a * op.amount, 0.0, 1.0);
            },
            .Saturate => {
                const s = op.amount;
                const lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                r = pe_clampF32(lum + (r - lum) * s, 0.0, 1.0);
                g = pe_clampF32(lum + (g - lum) * s, 0.0, 1.0);
                b = pe_clampF32(lum + (b - lum) * s, 0.0, 1.0);
            },
            .HueRotate => {
                const cos_a = @cos(op.amount);
                const sin_a = @sin(op.amount);
                const nr = (0.213 + cos_a * 0.787 - sin_a * 0.213) * r
                    + (0.715 - cos_a * 0.715 - sin_a * 0.715) * g
                    + (0.072 - cos_a * 0.072 + sin_a * 0.928) * b;
                const ng = (0.213 - cos_a * 0.213 + sin_a * 0.143) * r
                    + (0.715 + cos_a * 0.285 + sin_a * 0.140) * g
                    + (0.072 - cos_a * 0.072 - sin_a * 0.283) * b;
                const nb = (0.213 - cos_a * 0.213 - sin_a * 0.787) * r
                    + (0.715 - cos_a * 0.715 + sin_a * 0.715) * g
                    + (0.072 + cos_a * 0.928 + sin_a * 0.072) * b;
                r = pe_clampF32(nr, 0.0, 1.0);
                g = pe_clampF32(ng, 0.0, 1.0);
                b = pe_clampF32(nb, 0.0, 1.0);
            },
            .Blur, .DropShadow => {},
        }
    }
    return stylo.RgbaColor{
        r: pe_normToU8(r),
        g: pe_normToU8(g),
        b: pe_normToU8(b),
        a: pe_normToU8(a),
    };
}

// ============================================================================
// Section 4: image.rs — CSS Images object-fit / object-position Paint Plans
// ============================================================================
// 1:1 port of `moli-layout/src/paint/image.rs` (Blitz d788124a).

/// CSS Images 3 `object-fit` sizing algorithm selector.
pub enum ObjectFitKind: u8 {
    Fill = 0,
    Contain = 1,
    Cover = 2,
    None = 3,
    ScaleDown = 4,
}

/// Image resampling filter mode (`image-rendering`).
pub enum ImageSamplingKind: u8 {
    Linear = 0,
    Nearest = 1,
}

/// Complete source/destination/clip paint plan for a replaced image box.
pub struct ImagePaintPlan {
    /// Sub-rectangle of the natural image (in intrinsic image pixels) visible inside `clip_rect`.
    src_rect: LayoutRect = LayoutRect{};
    /// Unclipped destination rectangle in layout coordinates after `object-fit` & `object-position`.
    dst_rect: LayoutRect = LayoutRect{};
    /// Box content-area clip rectangle in layout coordinates.
    clip_rect: LayoutRect = LayoutRect{};
    /// True when `dst_rect` escapes `clip_rect` (so a clip layer is actually required).
    needs_clip: bool = false;
    sampling: ImageSamplingKind = .Linear;
    valid: bool = false;

    static fn invalid(): ImagePaintPlan {
        return ImagePaintPlan{
            valid: false,
        };
    }
}

/// Parses a CSS `object-fit` keyword string into `ObjectFitKind`.
pub fn parseObjectFit(raw: string): ObjectFitKind {
    const t = pe_trim(raw);
    if (pe_eqIgnoreCase(t, "contain")) return .Contain;
    if (pe_eqIgnoreCase(t, "cover")) return .Cover;
    if (pe_eqIgnoreCase(t, "none")) return .None;
    if (pe_eqIgnoreCase(t, "scale-down")) return .ScaleDown;
    return .Fill;
}

/// Computes the painted image size inside `container` for an image with intrinsic
/// dimensions `object` under CSS `object-fit` (1:1 port of `image.rs::compute_object_fit`).
pub fn computeObjectFitSize(container: LayoutSize, object: LayoutSize, fit: ObjectFitKind): LayoutSize {
    if (container.width <= 0.0 || container.height <= 0.0 || object.width <= 0.0 || object.height <= 0.0) {
        return LayoutSize.zero();
    }
    switch (fit) {
        .None => return object,
        .Fill => return container,
        .Contain => {
            const ratio = pe_minF32(container.width / object.width, container.height / object.height);
            return LayoutSize.new(object.width * ratio, object.height * ratio);
        },
        .Cover => {
            const ratio = pe_maxF32(container.width / object.width, container.height / object.height);
            return LayoutSize.new(object.width * ratio, object.height * ratio);
        },
        .ScaleDown => {
            const ratio = pe_minF32(container.width / object.width, container.height / object.height);
            const contain = LayoutSize.new(object.width * ratio, object.height * ratio);
            if (object.width <= contain.width && object.height <= contain.height) {
                return object;
            }
            return contain;
        },
    }
}

/// Computes the full `ImagePaintPlan` (`src_rect`, `dst_rect`, `clip_rect`, `needs_clip`)
/// for a replaced image box with intrinsic size `(natural_w, natural_h)`, `object-fit`,
/// and `object-position` percentages (`pos_x_pct`, `pos_y_pct` in `[0.0, 100.0]`, default `50.0`).
pub fn computeImagePaintPlan(
    box_rect: LayoutRect,
    natural_w: f32,
    natural_h: f32,
    fit: ObjectFitKind,
    pos_x_pct: f32,
    pos_y_pct: f32,
): ImagePaintPlan {
    const cw = pe_nonNegF32(box_rect.width);
    const ch = pe_nonNegF32(box_rect.height);
    const nw = pe_nonNegF32(natural_w);
    const nh = pe_nonNegF32(natural_h);
    if (cw <= 0.0 || ch <= 0.0 || nw <= 0.0 || nh <= 0.0) {
        return ImagePaintPlan.invalid();
    }

    const container = LayoutSize.new(cw, ch);
    const object = LayoutSize.new(nw, nh);
    const painted = computeObjectFitSize(container, object, fit);
    if (painted.width <= 0.0 || painted.height <= 0.0) {
        return ImagePaintPlan.invalid();
    }

    // Free space = container - painted (may be negative for `cover` or oversized `none`).
    const free_w = cw - painted.width;
    const free_h = ch - painted.height;
    const fx = if (std.math.isFinite(pos_x_pct)) pos_x_pct / 100.0 else 0.5;
    const fy = if (std.math.isFinite(pos_y_pct)) pos_y_pct / 100.0 else 0.5;
    const offset_x = free_w * fx;
    const offset_y = free_h * fy;

    const dst_rect = LayoutRect.new(
        box_rect.x + offset_x,
        box_rect.y + offset_y,
        painted.width,
        painted.height,
    );
    const clip_rect = LayoutRect.new(box_rect.x, box_rect.y, cw, ch);

    const needs_clip = dst_rect.x < clip_rect.x - PE_EPSILON
        || dst_rect.y < clip_rect.y - PE_EPSILON
        || dst_rect.right() > clip_rect.right() + PE_EPSILON
        || dst_rect.bottom() > clip_rect.bottom() + PE_EPSILON;

    // Intersect `dst_rect` with `clip_rect` and map back into natural image pixel coordinates
    // to yield the exact visible `src_rect`.
    const visible_dst = dst_rect.clipBy(clip_rect);
    let src_rect = LayoutRect.zero();
    if (!visible_dst.isEmpty()) {
        const scale_x = nw / painted.width;
        const scale_y = nh / painted.height;
        const sx = pe_clampF32((visible_dst.x - dst_rect.x) * scale_x, 0.0, nw);
        const sy = pe_clampF32((visible_dst.y - dst_rect.y) * scale_y, 0.0, nh);
        const sw = pe_clampF32(visible_dst.width * scale_x, 0.0, nw - sx);
        const sh = pe_clampF32(visible_dst.height * scale_y, 0.0, nh - sy);
        src_rect = LayoutRect.new(sx, sy, sw, sh);
    }

    return ImagePaintPlan{
        src_rect: src_rect,
        dst_rect: dst_rect,
        clip_rect: clip_rect,
        needs_clip: needs_clip,
        sampling: .Linear,
        valid: true,
    };
}

/// Returns true only when a content clip has actual work to do: rounded content
/// corners or an `object-fit`/`object-position` destination that escapes the box
/// (1:1 port of `image.rs::replaced_content_clip_needed`).
pub fn replacedContentClipNeeded(areas: BoxAreas, destination: LayoutRect): bool {
    return !areas.content_radii.isZero()
        || destination.x < areas.content_rect.x
        || destination.y < areas.content_rect.y
        || destination.right() > areas.content_rect.right()
        || destination.bottom() > areas.content_rect.bottom();
}

/// Emits Blink's unavailable-image 1px light-gray (`rgb(211,211,211)`) content-box
/// outline when `content_rect` is larger than 2x2 CSS px
/// (1:1 port of `image.rs::project_unavailable_image`).
pub fn emitUnavailableImageCommands(
    box_id: u32,
    dom_node: u32,
    content_rect: LayoutRect,
    out_cmds: *PaintList,
)! {
    if (content_rect.width <= 2.0 || content_rect.height <= 2.0) {
        return;
    }
    out_cmds.push(PaintCommand{
        kind: .StrokeBorder,
        box_id: box_id,
        dom_node: dom_node,
        rect: content_rect,
        color: PE_COLOR_LIGHT_GRAY,
        border_widths: EdgeSizes{ top: 1.0, right: 1.0, bottom: 1.0, left: 1.0 },
        border_radius: 0.0,
    })?;
}

/// Emits balanced `PushClip` / `DrawImage` / `PopClip` commands for a valid `ImagePaintPlan`.
pub fn emitImagePaintCommands(
    box_id: u32,
    dom_node: u32,
    plan: ImagePaintPlan,
    content_radii: CornerRadii,
    out_cmds: *PaintList,
)! {
    if (!plan.valid || plan.dst_rect.isEmpty()) {
        return;
    }
    const do_clip = plan.needs_clip || !content_radii.isZero();
    if (do_clip) {
        out_cmds.push(PaintCommand{
            kind: .PushClip,
            box_id: box_id,
            dom_node: dom_node,
            rect: plan.clip_rect,
            border_radius: content_radii.maxRadius(),
        })?;
    }
    out_cmds.push(PaintCommand{
        kind: .DrawImage,
        box_id: box_id,
        dom_node: dom_node,
        rect: plan.dst_rect,
        color: PE_COLOR_WHITE,
        border_radius: content_radii.maxRadius(),
    })?;
    if (do_clip) {
        out_cmds.push(PaintCommand{
            kind: .PopClip,
            box_id: box_id,
            dom_node: dom_node,
            rect: plan.clip_rect,
        })?;
    }
}

// ============================================================================
// Section 5: text.rs — Text Decorations, Synthetic Bold, Selection & Caret
// ============================================================================
// 1:1 port of `moli-layout/src/paint/text.rs` (Blitz d788124a).

/// Bitmask flags for CSS `text-decoration-line`.
pub const TEXT_DECO_UNDERLINE: u8 = 1;
pub const TEXT_DECO_OVERLINE: u8 = 2;
pub const TEXT_DECO_LINE_THROUGH: u8 = 4;

/// CSS `text-decoration-style` line rendering style.
pub enum TextDecorationStyleKind: u8 {
    Solid = 0,
    Double = 1,
    Dotted = 2,
    Dashed = 3,
    Wavy = 4,
}

/// Text paint phase (`text.rs::TextPaintPhase`): Foreground vs `background-clip: text` ClipMask.
pub enum TextPaintPhase: u8 {
    Foreground = 0,
    ClipMask = 1,
}

/// Font metrics needed to position underline, overline, and line-through decorations.
pub struct TextFontMetrics {
    ascent: f32 = 12.0;
    descent: f32 = 4.0;
    underline_offset: f32 = -2.0;
    underline_size: f32 = 1.0;
    strikethrough_offset: f32 = 4.5;
    font_size: f32 = 16.0;
    /// Optional author `text-underline-offset` in CSS px (null = auto from font metrics).
    author_underline_offset: f32? = null;
    /// Optional author `text-decoration-thickness` in CSS px (null = auto from font metrics).
    author_thickness: f32? = null;

    static fn defaultForFontSize(font_size: f32): TextFontMetrics {
        const fs = if (font_size > 0.0 && std.math.isFinite(font_size)) font_size else 16.0;
        return TextFontMetrics{
            ascent: fs * 0.8,
            descent: fs * 0.2,
            underline_offset: -(fs * 0.125),
            underline_size: pe_maxF32(fs / 16.0, 1.0),
            strikethrough_offset: fs * 0.3,
            font_size: fs,
        };
    }
}

pub const MAX_DECO_SEGMENTS: usize = 64;

/// Single concrete stroke or wave half-cycle segment of a text decoration line.
pub struct TextDecorationSegment {
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    thickness: f32 = 0.0;
    /// For `.Wavy` style, peak Y coordinate of this wave crest/trough.
    wave_peak_y: f32 = 0.0;
    is_wave: bool = false;
}

/// Resolved geometry and dash/dot/double/wave segments for one decoration line
/// (underline, overline, or line-through).
pub struct TextDecorationLine {
    kind_bit: u8 = 0;
    x: f32 = 0.0;
    y: f32 = 0.0;
    width: f32 = 0.0;
    thickness: f32 = 1.0;
    style: TextDecorationStyleKind = .Solid;
    color: stylo.RgbaColor = PE_COLOR_BLACK;
    segments: [MAX_DECO_SEGMENTS]TextDecorationSegment = undefined;
    segment_len: usize = 0;
}

/// Complete resolved set of up to 3 decoration lines (underline, overline, line-through)
/// for a single shaped text fragment.
pub struct TextDecorationGeometry {
    lines: [3]TextDecorationLine = undefined;
    line_count: usize = 0;
    total_ink_rect: LayoutRect = LayoutRect{};

    static fn empty(): TextDecorationGeometry {
        return TextDecorationGeometry{
            line_count: 0,
            total_ink_rect: LayoutRect.zero(),
        };
    }
}

fn txt_populateLineSegments(line: *TextDecorationLine) {
    line.segment_len = 0;
    if (line.width <= 0.0 || line.thickness <= 0.0) {
        return;
    }
    switch (line.style) {
        .Solid => {
            line.segments[0] = TextDecorationSegment{
                x: line.x,
                y: line.y,
                width: line.width,
                thickness: line.thickness,
                wave_peak_y: line.y,
                is_wave: false,
            };
            line.segment_len = 1;
        },
        .Double => {
            // Two parallel lines separated by `thickness` (CSS Text Decoration 3).
            const gap = pe_maxF32(line.thickness, 1.0);
            line.segments[0] = TextDecorationSegment{
                x: line.x,
                y: line.y - gap * 0.5,
                width: line.width,
                thickness: line.thickness,
                wave_peak_y: line.y - gap * 0.5,
                is_wave: false,
            };
            line.segments[1] = TextDecorationSegment{
                x: line.x,
                y: line.y + gap * 0.5 + line.thickness,
                width: line.width,
                thickness: line.thickness,
                wave_peak_y: line.y + gap * 0.5 + line.thickness,
                is_wave: false,
            };
            line.segment_len = 2;
        },
        .Dashed => {
            const dash_w = pe_maxF32(line.thickness * 3.0, 2.0);
            const gap_w = pe_maxF32(line.thickness * 1.5, 1.5);
            const step = dash_w + gap_w;
            let cursor: f32 = 0.0;
            while (cursor < line.width && line.segment_len < MAX_DECO_SEGMENTS) {
                const seg_w = pe_minF32(dash_w, line.width - cursor);
                if (seg_w <= PE_EPSILON) break;
                line.segments[line.segment_len] = TextDecorationSegment{
                    x: line.x + cursor,
                    y: line.y,
                    width: seg_w,
                    thickness: line.thickness,
                    wave_peak_y: line.y,
                    is_wave: false,
                };
                line.segment_len += 1;
                cursor += step;
            }
        },
        .Dotted => {
            const dot_w = pe_maxF32(line.thickness, 1.0);
            const step = dot_w * 2.0;
            let cursor: f32 = 0.0;
            while (cursor < line.width && line.segment_len < MAX_DECO_SEGMENTS) {
                const seg_w = pe_minF32(dot_w, line.width - cursor);
                if (seg_w <= PE_EPSILON) break;
                line.segments[line.segment_len] = TextDecorationSegment{
                    x: line.x + cursor,
                    y: line.y,
                    width: seg_w,
                    thickness: line.thickness,
                    wave_peak_y: line.y,
                    is_wave: false,
                };
                line.segment_len += 1;
                cursor += step;
            }
        },
        .Wavy => {
            // Alternating triangular/sinusoidal wave half-cycles with amplitude = 1.25 * thickness.
            const amplitude = pe_maxF32(line.thickness * 1.25, 1.25);
            const half_period = pe_maxF32(amplitude * 2.0, 2.5);
            let cursor: f32 = 0.0;
            let up = true;
            while (cursor < line.width && line.segment_len < MAX_DECO_SEGMENTS) {
                const seg_w = pe_minF32(half_period, line.width - cursor);
                if (seg_w <= PE_EPSILON) break;
                const peak = if (up) line.y - amplitude else line.y + amplitude;
                line.segments[line.segment_len] = TextDecorationSegment{
                    x: line.x + cursor,
                    y: line.y,
                    width: seg_w,
                    thickness: line.thickness,
                    wave_peak_y: peak,
                    is_wave: true,
                };
                line.segment_len += 1;
                cursor += half_period;
                up = !up;
            }
        },
    }
}

fn txt_lineInkRect(line: *const TextDecorationLine): LayoutRect {
    if (line.width <= 0.0 || line.thickness <= 0.0) {
        return LayoutRect.zero();
    }
    const half_t = line.thickness * 0.5;
    if (line.style == .Double) {
        const gap = pe_maxF32(line.thickness, 1.0);
        const top_y = line.y - gap * 0.5 - half_t;
        const bot_y = line.y + gap * 0.5 + line.thickness + half_t;
        return LayoutRect.new(line.x, top_y, line.width, pe_nonNegF32(bot_y - top_y));
    }
    if (line.style == .Wavy) {
        const amplitude = pe_maxF32(line.thickness * 1.25, 1.25);
        return LayoutRect.new(
            line.x,
            line.y - amplitude - half_t,
            line.width,
            amplitude * 2.0 + line.thickness,
        );
    }
    return LayoutRect.new(line.x, line.y - half_t, line.width, line.thickness);
}

/// Computes exact `underline`, `overline`, and `line-through` geometry, thickness,
/// and style-specific segments for a text fragment (`paint/text.rs::TextRunPaint::project_run`).
pub fn computeTextDecorationLines(
    frag_rect: LayoutRect,
    baseline: f32,
    metrics: TextFontMetrics,
    deco_line_mask: u8,
    deco_style: TextDecorationStyleKind,
    deco_color: stylo.RgbaColor,
): TextDecorationGeometry {
    let geom = TextDecorationGeometry.empty();
    const width = pe_nonNegF32(frag_rect.width);
    if (width <= 0.0 || deco_line_mask == 0 || deco_color.a == 0) {
        return geom;
    }

    let base_thickness = pe_maxF32(metrics.underline_size, 1.0);
    if (auth_t := metrics.author_thickness) {
        base_thickness = auth_t;
    }
    const thickness = pe_maxF32(base_thickness, 0.5);

    if ((deco_line_mask & TEXT_DECO_UNDERLINE) != 0) {
        let y = baseline - metrics.underline_offset + thickness * 0.5;
        if (auth_off := metrics.author_underline_offset) {
            y = baseline + auth_off + thickness * 0.5;
        }
        let line = TextDecorationLine{
            kind_bit: TEXT_DECO_UNDERLINE,
            x: frag_rect.x,
            y: y,
            width: width,
            thickness: thickness,
            style: deco_style,
            color: deco_color,
        };
        txt_populateLineSegments(*line);
        const ink = txt_lineInkRect(&line);
        geom.lines[geom.line_count] = line;
        geom.line_count += 1;
        geom.total_ink_rect = geom.total_ink_rect.unionWith(ink);
    }

    if ((deco_line_mask & TEXT_DECO_OVERLINE) != 0) {
        const y = baseline - metrics.ascent + thickness * 0.5;
        let line = TextDecorationLine{
            kind_bit: TEXT_DECO_OVERLINE,
            x: frag_rect.x,
            y: y,
            width: width,
            thickness: thickness,
            style: deco_style,
            color: deco_color,
        };
        txt_populateLineSegments(*line);
        const ink = txt_lineInkRect(&line);
        geom.lines[geom.line_count] = line;
        geom.line_count += 1;
        geom.total_ink_rect = geom.total_ink_rect.unionWith(ink);
    }

    if ((deco_line_mask & TEXT_DECO_LINE_THROUGH) != 0) {
        const y = baseline - metrics.strikethrough_offset + thickness * 0.5;
        let line = TextDecorationLine{
            kind_bit: TEXT_DECO_LINE_THROUGH,
            x: frag_rect.x,
            y: y,
            width: width,
            thickness: thickness,
            style: deco_style,
            color: deco_color,
        };
        txt_populateLineSegments(*line);
        const ink = txt_lineInkRect(&line);
        geom.lines[geom.line_count] = line;
        geom.line_count += 1;
        geom.total_ink_rect = geom.total_ink_rect.unionWith(ink);
    }

    return geom;
}

/// Computes Blitz-compatible synthetic bold embolden radii (capped at 0.3 CSS px)
/// (`paint/text.rs::TextRunPaint::project_run`).
pub fn computeSyntheticEmbolden(font_size: f32, synthetic_bold_allowed: bool): LayoutPoint {
    if (!synthetic_bold_allowed) {
        return LayoutPoint.zero();
    }
    const fs = pe_nonNegF32(font_size);
    return LayoutPoint.new(
        pe_minF32(SYNTHETIC_EMBOLDEN_X_EM * fs, MAX_SYNTHETIC_EMBOLDEN_PX),
        pe_minF32(SYNTHETIC_EMBOLDEN_Y_EM * fs, MAX_SYNTHETIC_EMBOLDEN_PX),
    );
}

/// Computes the 1.5 CSS px wide text-input caret rectangle
/// (1:1 port of `paint/text.rs::caret_rect`).
pub fn computeCaretRect(
    origin_x: f32,
    origin_y: f32,
    caret_x: f32,
    line_y: f32,
    line_height: f32,
    color: stylo.RgbaColor,
): LayoutRect? {
    if (color.a == 0 || line_height <= 0.0) {
        return null;
    }
    return LayoutRect.new(
        origin_x + caret_x,
        origin_y + line_y,
        CARET_DEFAULT_WIDTH_PX,
        line_height,
    );
}

/// Computes a line-aligned text selection highlight rectangle
/// (1:1 port of `paint/text.rs::selection_rect`).
pub fn computeSelectionRect(
    origin_x: f32,
    origin_y: f32,
    start_x: f32,
    end_x: f32,
    line_y: f32,
    line_height: f32,
): LayoutRect? {
    const lo = pe_minF32(start_x, end_x);
    const hi = pe_maxF32(start_x, end_x);
    const width = hi - lo;
    if (width <= 0.0 || line_height <= 0.0) {
        return null;
    }
    return LayoutRect.new(origin_x + lo, origin_y + line_y, width, line_height);
}

/// Emits `FillRect` commands for every resolved segment in `TextDecorationGeometry`.
pub fn emitTextDecorationCommands(
    box_id: u32,
    dom_node: u32,
    geom: *const TextDecorationGeometry,
    out_cmds: *PaintList,
)! {
    let l_idx: usize = 0;
    while (l_idx < geom.line_count) : (l_idx += 1) {
        const line = geom.lines[l_idx];
        if (line.color.a == 0) continue;
        let s_idx: usize = 0;
        while (s_idx < line.segment_len) : (s_idx += 1) {
            const seg = line.segments[s_idx];
            const seg_y = if (seg.is_wave)
                pe_minF32(seg.y, seg.wave_peak_y)
            else
                seg.y - seg.thickness * 0.5;
            const seg_h = if (seg.is_wave)
                pe_absF32(seg.wave_peak_y - seg.y) + seg.thickness
            else
                seg.thickness;
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: LayoutRect.new(seg.x, seg_y, seg.width, seg_h),
                color: line.color,
            })?;
        }
    }
}

/// Emits selection background rects and optional caret rect into `out_cmds`
/// (`paint/text.rs::project_selection`).
pub fn emitSelectionAndCaretCommands(
    box_id: u32,
    dom_node: u32,
    rects: []const LayoutRect,
    caret: LayoutRect?,
    caret_color: stylo.RgbaColor,
    out_cmds: *PaintList,
)! {
    for (r of rects) {
        if (!r.isEmpty()) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: r,
                color: TEXT_SELECTION_COLOR,
            })?;
        }
    }
    if (c_rect := caret) {
        if (!c_rect.isEmpty() && caret_color.a > 0) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: c_rect,
                color: caret_color,
            })?;
        }
    }
}

// ============================================================================
// Section 6: inline_boxes.rs — Fragmented Inline <span> Paint Slices
// ============================================================================
// 1:1 port of `moli-layout/src/paint/inline_boxes.rs` with full support for
// `box-decoration-break: slice | clone`, LTR/RTL edge preservation, and
// cumulative border-image strip offsets.

/// Input geometry for one line fragment of a flattened inline box (`<span>`).
pub struct InlineFragmentInput {
    box_id: u32 = NULL_BOX;
    dom_node: u32 = NULL_DOM_NODE;
    line_index: u32 = 0;
    /// Fragment content box relative to the IFC owner's content origin.
    rect: LayoutRect = LayoutRect{};
    /// True when this fragment carries the logical inline-start edge of the `<span>`.
    has_start_edge: bool = true;
    /// True when this fragment carries the logical inline-end edge of the `<span>`.
    has_end_edge: bool = true;
}

/// Resolved visual style of an inline `<span>` element.
pub struct InlineSpanStyle {
    background_color: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    border_color: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    padding: EdgeSizes = EdgeSizes{};
    border: EdgeSizes = EdgeSizes{};
    margin: EdgeSizes = EdgeSizes{};
    radii: CornerRadii = CornerRadii{};
    is_rtl: bool = false;
    is_visible: bool = true;
    /// Content-origin offset of the owning IFC block box (`border.left + padding.left`, `border.top + padding.top`).
    owner_origin_x: f32 = 0.0;
    owner_origin_y: f32 = 0.0;
}

/// Resolved paint geometry for a single line slice of a fragmented inline box.
pub struct InlineBoxPaintSlice {
    box_id: u32 = NULL_BOX;
    dom_node: u32 = NULL_DOM_NODE;
    line_index: u32 = 0;
    border_rect: LayoutRect = LayoutRect{};
    padding_rect: LayoutRect = LayoutRect{};
    content_rect: LayoutRect = LayoutRect{};
    margin_rect: LayoutRect = LayoutRect{};
    border_widths: EdgeSizes = EdgeSizes{};
    padding_widths: EdgeSizes = EdgeSizes{};
    border_radii: CornerRadii = CornerRadii{};
    padding_radii: CornerRadii = CornerRadii{};
    content_radii: CornerRadii = CornerRadii{};
    background_color: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    border_color: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    has_left_edge: bool = true;
    has_right_edge: bool = true;
    /// Cumulative horizontal offset within the joined inline strip (for `border-image` / backgrounds).
    strip_offset_x: f32 = 0.0;
    total_strip_width: f32 = 0.0;
}

/// Builds per-line background/border/radius paint slices for a fragmented inline `<span>`.
/// - When `box_decoration_break_clone == false` (`slice`, CSS default): only the
///   physical left/right edges belonging to the start/end of the inline receive
///   border, padding, margin, and corner radii.
/// - When `box_decoration_break_clone == true` (`clone`): every line fragment
///   independently receives all four border edges, padding edges, and corner radii.
pub fn buildInlineBoxPaintSlices(
    allocator: std.mem.Allocator,
    frags: []const InlineFragmentInput,
    span_style: InlineSpanStyle,
    box_decoration_break_clone: bool,
): std.ArrayListUnmanaged(InlineBoxPaintSlice)! {
    let out = std.ArrayListUnmanaged(InlineBoxPaintSlice).empty;
    if (!span_style.is_visible || frags.len == 0) {
        return out;
    }

    // Precompute total strip width across all fragments (`inline_boxes.rs::inline_border_images`).
    let total_strip_width: f32 = 0.0;
    for (f of frags) {
        total_strip_width += pe_nonNegF32(f.rect.width);
    }

    let advance: f32 = 0.0;
    for (frag of frags) {
        const has_left_edge = if (box_decoration_break_clone)
            true
        else if (!span_style.is_rtl)
            frag.has_start_edge
        else
            frag.has_end_edge;

        const has_right_edge = if (box_decoration_break_clone)
            true
        else if (!span_style.is_rtl)
            frag.has_end_edge
        else
            frag.has_start_edge;

        const left_margin = if (has_left_edge) pe_nonNegF32(span_style.margin.left) else 0.0;
        const right_margin = if (has_right_edge) pe_nonNegF32(span_style.margin.right) else 0.0;

        const border_rect = LayoutRect.new(
            span_style.owner_origin_x + frag.rect.x + left_margin,
            span_style.owner_origin_y + frag.rect.y - span_style.padding.top - span_style.border.top,
            pe_nonNegF32(frag.rect.width - left_margin - right_margin),
            pe_nonNegF32(
                frag.rect.height
                    + span_style.padding.top
                    + span_style.padding.bottom
                    + span_style.border.top
                    + span_style.border.bottom,
            ),
        );

        const strip_offset = if (!span_style.is_rtl)
            advance
        else
            pe_nonNegF32(total_strip_width - advance - frag.rect.width);
        advance += pe_nonNegF32(frag.rect.width);

        if (border_rect.width <= 0.0 || border_rect.height <= 0.0) {
            continue;
        }

        const border_widths = EdgeSizes{
            top: pe_nonNegF32(span_style.border.top),
            right: if (has_right_edge) pe_nonNegF32(span_style.border.right) else 0.0,
            bottom: pe_nonNegF32(span_style.border.bottom),
            left: if (has_left_edge) pe_nonNegF32(span_style.border.left) else 0.0,
        };
        const padding_widths = EdgeSizes{
            top: pe_nonNegF32(span_style.padding.top),
            right: if (has_right_edge) pe_nonNegF32(span_style.padding.right) else 0.0,
            bottom: pe_nonNegF32(span_style.padding.bottom),
            left: if (has_left_edge) pe_nonNegF32(span_style.padding.left) else 0.0,
        };

        // Zero corner radii on severed (non-cloned) split edges.
        const raw_radii = CornerRadii{
            top_left: if (has_left_edge) span_style.radii.top_left else CornerRadius.zero(),
            top_right: if (has_right_edge) span_style.radii.top_right else CornerRadius.zero(),
            bottom_right: if (has_right_edge) span_style.radii.bottom_right else CornerRadius.zero(),
            bottom_left: if (has_left_edge) span_style.radii.bottom_left else CornerRadius.zero(),
        };
        const border_radii = normalizeCornerRadii(border_rect.width, border_rect.height, raw_radii);
        const padding_rect = border_rect.insetBy(
            border_widths.top,
            border_widths.right,
            border_widths.bottom,
            border_widths.left,
        );
        const content_rect = padding_rect.insetBy(
            padding_widths.top,
            padding_widths.right,
            padding_widths.bottom,
            padding_widths.left,
        );
        const margin_rect = LayoutRect.new(
            border_rect.x - left_margin,
            border_rect.y - span_style.margin.top,
            pe_nonNegF32(border_rect.width + left_margin + right_margin),
            pe_nonNegF32(border_rect.height + span_style.margin.top + span_style.margin.bottom),
        );
        const bp_widths = EdgeSizes{
            top: border_widths.top + padding_widths.top,
            right: border_widths.right + padding_widths.right,
            bottom: border_widths.bottom + padding_widths.bottom,
            left: border_widths.left + padding_widths.left,
        };

        out.append(allocator, InlineBoxPaintSlice{
            box_id: frag.box_id,
            dom_node: frag.dom_node,
            line_index: frag.line_index,
            border_rect: border_rect,
            padding_rect: padding_rect,
            content_rect: content_rect,
            margin_rect: margin_rect,
            border_widths: border_widths,
            padding_widths: padding_widths,
            border_radii: border_radii,
            padding_radii: normalizeCornerRadii(padding_rect.width, padding_rect.height, insetCornerRadii(border_radii, border_widths)),
            content_radii: normalizeCornerRadii(content_rect.width, content_rect.height, insetCornerRadii(border_radii, bp_widths)),
            background_color: span_style.background_color,
            border_color: span_style.border_color,
            has_left_edge: has_left_edge,
            has_right_edge: has_right_edge,
            strip_offset_x: strip_offset,
            total_strip_width: total_strip_width,
        })?;
    }
    return out;
}

/// Emits background `FillRect` and `StrokeBorder` commands for precomputed inline box slices.
pub fn emitInlineBoxSliceCommands(
    slices: []const InlineBoxPaintSlice,
    include_backgrounds: bool,
    out_cmds: *PaintList,
)! {
    for (slice of slices) {
        if (slice.border_rect.isEmpty()) continue;
        const max_r = slice.border_radii.maxRadius();
        if (include_backgrounds && slice.background_color.a > 0) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: slice.box_id,
                dom_node: slice.dom_node,
                rect: slice.border_rect,
                color: slice.background_color,
                border_radius: max_r,
            })?;
        }
        const has_border = slice.border_widths.top > 0.0
            || slice.border_widths.right > 0.0
            || slice.border_widths.bottom > 0.0
            || slice.border_widths.left > 0.0;
        if (has_border && slice.border_color.a > 0) {
            out_cmds.push(PaintCommand{
                kind: .StrokeBorder,
                box_id: slice.box_id,
                dom_node: slice.dom_node,
                rect: slice.border_rect,
                color: slice.border_color,
                border_widths: slice.border_widths,
                border_radius: max_r,
            })?;
        }
    }
}

// ============================================================================
// Section 7: table.rs — Table Layers, Empty-Cells & Collapsed Border Emission
// ============================================================================
// 1:1 port of `moli-layout/src/paint/table.rs` combined with CSS 2.1 §17.5.1
// 6-layer table background painting and `CollapsedBorderGrid` segment emission.

/// Optional per-layer colors and flags for painting a `DeepTableResult`.
pub struct TablePaintColors {
    table_box_id: u32 = NULL_BOX;
    table_dom_node: u32 = NULL_DOM_NODE;
    table_bg: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    col_bg: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    section_bg: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    row_bg: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    cell_bg: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    caption_bg: stylo.RgbaColor = PE_COLOR_TRANSPARENT;
    /// True when the table uses `border-collapse: separate` (cells paint own borders).
    separate_borders: bool = false;
    /// True when `empty-cells: hide` applies in separate-border mode.
    empty_cells_hide: bool = false;

    static fn defaults(): TablePaintColors {
        return TablePaintColors{};
    }
}

/// Emits joint-adjusted collapsed border segments from `CollapsedBorderGrid`
/// into ordinary `StrokeBorder` paint commands, translating each segment by
/// `(origin_x, origin_y)` (1:1 port of `paint/table.rs::project_collapsed_table_borders`).
pub fn emitCollapsedBorderGridCommands(
    grid: *const CollapsedBorderGrid,
    table_box_id: u32,
    origin_x: f32,
    origin_y: f32,
    out_cmds: *PaintList,
)! {
    for (seg of grid.segments.items) {
        if (seg.style == .None || seg.style == .Hidden || seg.color.a == 0) {
            continue;
        }
        const rect = seg.rect.offsetBy(origin_x, origin_y);
        if (rect.isEmpty()) {
            continue;
        }
        let widths = EdgeSizes.zero();
        if (seg.horizontal) {
            widths.top = rect.height;
        } else {
            widths.left = rect.width;
        }
        out_cmds.push(PaintCommand{
            kind: .StrokeBorder,
            box_id: table_box_id,
            dom_node: NULL_DOM_NODE,
            rect: rect,
            color: seg.color,
            border_widths: widths,
            border_radius: 0.0,
        })?;
    }
}

/// Emits full CSS 2.1 §17.5.1 table paint commands with custom layer colors:
/// 1. Table grid background
/// 2. Column groups / columns
/// 3. Row groups (sections)
/// 4. Rows
/// 5. Cells (respecting `is_hidden_empty` for `empty-cells: hide`, plus separate-model cell borders)
/// 6. Collapsed border grid segments (outer frame + shared internal edges)
/// 7. Table captions
pub fn emitTablePaintCommandsWithColors(
    allocator: std.mem.Allocator,
    table_result: *const DeepTableResult,
    origin_x: f32,
    origin_y: f32,
    colors: TablePaintColors,
    out_cmds: *PaintList,
)! {
    * = allocator;

    // Layer 1: Table grid background.
    const grid_rect = table_result.grid_rect.offsetBy(origin_x, origin_y);
    if (colors.table_bg.a > 0 && !grid_rect.isEmpty()) {
        out_cmds.push(PaintCommand{
            kind: .FillRect,
            box_id: colors.table_box_id,
            dom_node: colors.table_dom_node,
            rect: grid_rect,
            color: colors.table_bg,
        })?;
    }

    // Layer 2: Columns / column groups.
    if (colors.col_bg.a > 0) {
        for (col of table_result.columns.items) {
            const r = col.rect.offsetBy(origin_x, origin_y);
            if (!r.isEmpty()) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: col.box_id,
                    dom_node: NULL_DOM_NODE,
                    rect: r,
                    color: colors.col_bg,
                })?;
            }
        }
    }

    // Layer 3: Row groups (thead / tbody / tfoot).
    if (colors.section_bg.a > 0) {
        for (sec of table_result.sections.items) {
            const r = sec.rect.offsetBy(origin_x, origin_y);
            if (!r.isEmpty()) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: colors.table_box_id,
                    dom_node: NULL_DOM_NODE,
                    rect: r,
                    color: colors.section_bg,
                })?;
            }
        }
    }

    // Layer 4: Table rows.
    if (colors.row_bg.a > 0) {
        for (row of table_result.rows.items) {
            const r = row.rect.offsetBy(origin_x, origin_y);
            if (!r.isEmpty()) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: row.box_id,
                    dom_node: row.dom_node,
                    rect: r,
                    color: colors.row_bg,
                })?;
            }
        }
    }

    // Layer 5: Table cells (skipping hidden empty cells when `empty-cells: hide`).
    for (cell of table_result.cells.items) {
        if (cell.is_hidden_empty && colors.empty_cells_hide) {
            continue;
        }
        const cell_rect = cell.rect.offsetBy(origin_x, origin_y);
        if (cell_rect.isEmpty()) {
            continue;
        }
        if (colors.cell_bg.a > 0 && !cell.is_hidden_empty) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: cell.box_id,
                dom_node: cell.dom_node,
                rect: cell_rect,
                color: colors.cell_bg,
            })?;
        }
        // In separate-border mode, emit per-cell resolved borders directly.
        if (colors.separate_borders && !cell.is_hidden_empty) {
            const tw = if (cell.resolved_top.canPaint()) cell.resolved_top.effectiveWidth() else 0.0;
            const rw = if (cell.resolved_right.canPaint()) cell.resolved_right.effectiveWidth() else 0.0;
            const bw = if (cell.resolved_bottom.canPaint()) cell.resolved_bottom.effectiveWidth() else 0.0;
            const lw = if (cell.resolved_left.canPaint()) cell.resolved_left.effectiveWidth() else 0.0;
            if (tw > 0.0 || rw > 0.0 || bw > 0.0 || lw > 0.0) {
                let b_color = cell.resolved_top.color;
                if (tw <= 0.0) {
                    if (rw > 0.0) {
                        b_color = cell.resolved_right.color;
                    } else if (bw > 0.0) {
                        b_color = cell.resolved_bottom.color;
                    } else {
                        b_color = cell.resolved_left.color;
                    }
                }
                if (b_color.a > 0) {
                    out_cmds.push(PaintCommand{
                        kind: .StrokeBorder,
                        box_id: cell.box_id,
                        dom_node: cell.dom_node,
                        rect: cell_rect,
                        color: b_color,
                        border_widths: EdgeSizes{ top: tw, right: rw, bottom: bw, left: lw },
                    })?;
                }
            }
        }
    }

    // Layer 6: Collapsed border grid (outer frame + shared internal edges).
    if (!colors.separate_borders && table_result.collapsed_grid.segments.items.len > 0) {
        emitCollapsedBorderGridCommands(
            &table_result.collapsed_grid,
            colors.table_box_id,
            origin_x,
            origin_y,
            out_cmds,
        )?;
    }

    // Layer 7: Table captions.
    if (colors.caption_bg.a > 0) {
        for (cap of table_result.captions.items) {
            const cap_rect = cap.rect.offsetBy(origin_x, origin_y);
            if (!cap_rect.isEmpty()) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: cap.box_id,
                    dom_node: cap.dom_node,
                    rect: cap_rect,
                    color: colors.caption_bg,
                })?;
            }
        }
    }
}

/// Convenience entry point for emitting table paint commands (cells + collapsed
/// border grid) at `(origin_x, origin_y)`.
pub fn emitTablePaintCommands(
    allocator: std.mem.Allocator,
    table_result: *const DeepTableResult,
    origin_x: f32,
    origin_y: f32,
    out_cmds: *PaintList,
)! {
    const has_collapsed = table_result.collapsed_grid.segments.items.len > 0;
    const colors = TablePaintColors{
        separate_borders: !has_collapsed,
        empty_cells_hide: true,
    };
    emitTablePaintCommandsWithColors(allocator, table_result, origin_x, origin_y, colors, out_cmds)?;
}

// ============================================================================
// Section 8: form_controls.rs — Native Form Control Visual Primitives
// ============================================================================
// 1:1 port of `moli-layout/src/paint/form_controls.rs` (Blitz d788124a),
// extended to cover button, text-input, range, and progress native controls.

/// Native HTML form control visual archetype.
pub enum FormControlPaintKind: u8 {
    Checkbox = 0,
    Radio = 1,
    Button = 2,
    TextInput = 3,
    Range = 4,
    Progress = 5,
}

/// Customizable color palette for native form control painting.
pub struct FormControlPaintStyle {
    accent_color: stylo.RgbaColor = PE_COLOR_CONTROL_ACCENT;
    background_color: stylo.RgbaColor = PE_COLOR_WHITE;
    border_color: stylo.RgbaColor = PE_COLOR_INPUT_BORDER;
    track_color: stylo.RgbaColor = PE_COLOR_TRACK_BG;
    disabled: bool = false;

    static fn defaultForState(disabled: bool): FormControlPaintStyle {
        if (disabled) {
            return FormControlPaintStyle{
                accent_color: PE_COLOR_DISABLED_ACCENT,
                background_color: PE_COLOR_BUTTON_FACE,
                border_color: PE_COLOR_DISABLED_ACCENT,
                track_color: PE_COLOR_BUTTON_FACE,
                disabled: true,
            };
        }
        return FormControlPaintStyle{
            accent_color: PE_COLOR_CONTROL_ACCENT,
            background_color: PE_COLOR_WHITE,
            border_color: PE_COLOR_INPUT_BORDER,
            track_color: PE_COLOR_TRACK_BG,
            disabled: false,
        };
    }
}

/// Builds the Blitz 3-point checkmark vector path `(2,9)->(6,13)->(14,2)` scaled
/// to `rect` (`form_controls.rs::project_form_control_appearance`).
pub fn buildCheckboxCheckmarkPath(allocator: std.mem.Allocator, rect: LayoutRect): PaintPath! {
    let path = PaintPath.init(allocator);
    if (rect.isEmpty()) {
        return path;
    }
    const minimum = pe_minF32(rect.width, rect.height);
    const scale = pe_nonNegF32(minimum - 4.0) / 16.0;
    const p0 = LayoutPoint.new(rect.x + (2.0 + 2.0) * scale, rect.y + (9.0 + 1.0) * scale);
    const p1 = LayoutPoint.new(rect.x + (6.0 + 2.0) * scale, rect.y + (13.0 + 1.0) * scale);
    const p2 = LayoutPoint.new(rect.x + (14.0 + 2.0) * scale, rect.y + (2.0 + 1.0) * scale);
    path.push(PaintPathElement.moveTo(p0))?;
    path.push(PaintPathElement.lineTo(p1))?;
    path.push(PaintPathElement.lineTo(p2))?;
    path.bounds = rect;
    return path;
}

/// Emits native form control paint commands with explicit box/DOM identity and style.
pub fn emitFormControlCommandsStyled(
    kind: FormControlPaintKind,
    box_id: u32,
    dom_node: u32,
    rect: LayoutRect,
    checked: bool,
    progress_ratio: f32,
    font_size: f32,
    style: FormControlPaintStyle,
    out_cmds: *PaintList,
)! {
    if (rect.width <= 0.0 || rect.height <= 0.0) {
        return;
    }
    const accent = if (style.disabled) PE_COLOR_DISABLED_ACCENT else style.accent_color;
    const minimum = pe_minF32(rect.width, rect.height);
    const scale = pe_nonNegF32(minimum - 4.0) / 16.0;
    const frame_radius = scale * 2.0;

    switch (kind) {
        .Checkbox => {
            if (checked) {
                // Filled rounded checkbox body.
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: rect,
                    color: accent,
                    border_radius: frame_radius,
                })?;
                // Two-stroke white checkmark approximating `(2,9)->(6,13)->(14,2)`.
                const stroke_w = pe_maxF32(2.0 * scale, 1.0);
                const left_leg = LayoutRect.new(
                    rect.x + 4.0 * scale,
                    rect.y + 10.0 * scale,
                    pe_maxF32(4.0 * scale, stroke_w),
                    pe_maxF32(4.0 * scale, stroke_w),
                );
                const right_leg = LayoutRect.new(
                    rect.x + 8.0 * scale,
                    rect.y + 3.0 * scale,
                    pe_maxF32(8.0 * scale, stroke_w),
                    pe_maxF32(11.0 * scale, stroke_w),
                );
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: left_leg,
                    color: PE_COLOR_WHITE,
                    border_radius: stroke_w * 0.5,
                })?;
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: right_leg,
                    color: PE_COLOR_WHITE,
                    border_radius: stroke_w * 0.5,
                })?;
            } else {
                // Unchecked white rounded box + 1px accent outline.
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: rect,
                    color: PE_COLOR_WHITE,
                    border_radius: frame_radius,
                })?;
                out_cmds.push(PaintCommand{
                    kind: .StrokeBorder,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: rect,
                    color: accent,
                    border_widths: EdgeSizes{ top: 1.0, right: 1.0, bottom: 1.0, left: 1.0 },
                    border_radius: frame_radius,
                })?;
            }
        },
        .Radio => {
            // Concentric circles (`8*scale`, `6*scale`, `4*scale`) centered in `rect`.
            const cx = rect.x + rect.width * 0.5;
            const cy = rect.y + rect.height * 0.5;
            const r_outer = 8.0 * scale;
            const r_mid = 6.0 * scale;
            const r_inner = 4.0 * scale;
            const outer_rect = LayoutRect.new(cx - r_outer, cy - r_outer, r_outer * 2.0, r_outer * 2.0);
            const mid_rect = LayoutRect.new(cx - r_mid, cy - r_mid, r_mid * 2.0, r_mid * 2.0);
            const inner_rect = LayoutRect.new(cx - r_inner, cy - r_inner, r_inner * 2.0, r_inner * 2.0);

            if (checked) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: outer_rect,
                    color: accent,
                    border_radius: r_outer,
                })?;
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: mid_rect,
                    color: PE_COLOR_WHITE,
                    border_radius: r_mid,
                })?;
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: inner_rect,
                    color: accent,
                    border_radius: r_inner,
                })?;
            } else {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: outer_rect,
                    color: PE_COLOR_MID_GRAY,
                    border_radius: r_outer,
                })?;
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: mid_rect,
                    color: PE_COLOR_WHITE,
                    border_radius: r_mid,
                })?;
            }
        },
        .Button => {
            const btn_radius = pe_clampF32(font_size * 0.18, 2.0, 4.0);
            const face = if (style.disabled) PE_COLOR_TRACK_BG else PE_COLOR_BUTTON_FACE;
            const b_col = if (style.disabled) PE_COLOR_DISABLED_ACCENT else PE_COLOR_BUTTON_BORDER;
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: rect,
                color: face,
                border_radius: btn_radius,
            })?;
            out_cmds.push(PaintCommand{
                kind: .StrokeBorder,
                box_id: box_id,
                dom_node: dom_node,
                rect: rect,
                color: b_col,
                border_widths: EdgeSizes{ top: 1.0, right: 1.0, bottom: 1.0, left: 1.0 },
                border_radius: btn_radius,
            })?;
        },
        .TextInput => {
            const input_radius = pe_clampF32(font_size * 0.15, 2.0, 3.0);
            const bg = if (style.disabled) PE_COLOR_BUTTON_FACE else style.background_color;
            const b_col = if (style.disabled) PE_COLOR_DISABLED_ACCENT else style.border_color;
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: rect,
                color: bg,
                border_radius: input_radius,
            })?;
            out_cmds.push(PaintCommand{
                kind: .StrokeBorder,
                box_id: box_id,
                dom_node: dom_node,
                rect: rect,
                color: b_col,
                border_widths: EdgeSizes{ top: 1.0, right: 1.0, bottom: 1.0, left: 1.0 },
                border_radius: input_radius,
            })?;
        },
        .Range => {
            const ratio = pe_clampF32(progress_ratio, 0.0, 1.0);
            const thumb_d = pe_clampF32(pe_minF32(rect.height, font_size), 12.0, 18.0);
            const thumb_r = thumb_d * 0.5;
            const track_h = pe_clampF32(font_size * 0.25, 4.0, 6.0);
            const track_y = rect.y + (rect.height - track_h) * 0.5;
            const track_rect = LayoutRect.new(rect.x, track_y, rect.width, track_h);

            // Full track background pill.
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: track_rect,
                color: style.track_color,
                border_radius: track_h * 0.5,
            })?;
            // Active filled track portion up to thumb center.
            const travel = pe_nonNegF32(rect.width - thumb_d);
            const thumb_x = rect.x + travel * ratio;
            const fill_w = pe_clampF32(thumb_x + thumb_r - rect.x, 0.0, rect.width);
            if (fill_w > 0.0) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: LayoutRect.new(rect.x, track_y, fill_w, track_h),
                    color: accent,
                    border_radius: track_h * 0.5,
                })?;
            }
            // Circular range slider thumb.
            const thumb_y = rect.y + (rect.height - thumb_d) * 0.5;
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: LayoutRect.new(thumb_x, thumb_y, thumb_d, thumb_d),
                color: accent,
                border_radius: thumb_r,
            })?;
        },
        .Progress => {
            const ratio = pe_clampF32(progress_ratio, 0.0, 1.0);
            const bar_h = pe_minF32(rect.height, pe_maxF32(font_size * 0.65, 8.0));
            const bar_y = rect.y + (rect.height - bar_h) * 0.5;
            const bar_r = bar_h * 0.5;
            const track_rect = LayoutRect.new(rect.x, bar_y, rect.width, bar_h);

            // Progress bar track + subtle border.
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                box_id: box_id,
                dom_node: dom_node,
                rect: track_rect,
                color: style.track_color,
                border_radius: bar_r,
            })?;
            out_cmds.push(PaintCommand{
                kind: .StrokeBorder,
                box_id: box_id,
                dom_node: dom_node,
                rect: track_rect,
                color: PE_COLOR_DISABLED_ACCENT,
                border_widths: EdgeSizes{ top: 1.0, right: 1.0, bottom: 1.0, left: 1.0 },
                border_radius: bar_r,
            })?;
            // Filled progress indicator bar.
            const fill_w = rect.width * ratio;
            if (fill_w > 0.0) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: LayoutRect.new(rect.x, bar_y, fill_w, bar_h),
                    color: accent,
                    border_radius: bar_r,
                })?;
            }
        },
    }
}

/// Emits native form control visual commands using default platform styling.
pub fn emitFormControlCommands(
    kind: FormControlPaintKind,
    rect: LayoutRect,
    checked: bool,
    disabled: bool,
    progress_ratio: f32,
    font_size: f32,
    out_cmds: *PaintList,
)! {
    const style = FormControlPaintStyle.defaultForState(disabled);
    emitFormControlCommandsStyled(
        kind,
        NULL_BOX,
        NULL_DOM_NODE,
        rect,
        checked,
        progress_ratio,
        font_size,
        style,
        out_cmds,
    )?;
}

// ============================================================================
// Section 9: scrollbar.rs — Classic & Fluent Scrollbar Paint Primitives
// ============================================================================
// 1:1 port of `moli-layout/src/paint/scrollbar.rs` (Chromium NativeThemeFluent
// pill thumb + pixel-snapped arrow triangles).

/// Resolved Fluent scrollbar arrow triangle vertices & bounding box in device pixels.
pub struct FluentArrowTriangle {
    p0: LayoutPoint = LayoutPoint{};
    p1: LayoutPoint = LayoutPoint{};
    tip: LayoutPoint = LayoutPoint{};
    bounds: LayoutRect = LayoutRect{};
    valid: bool = false;
}

/// Ports Chromium's `NativeThemeFluent::GetArrowRect` and `NativeThemeBase::PathForArrow`
/// in device pixels (1:1 port of `paint/scrollbar.rs::fluent_arrow_path`).
pub fn computeFluentArrowTriangle(
    button: LayoutRect,
    axis: LayoutScrollbarAxis,
    forward: bool,
): FluentArrowTriangle {
    if (button.width <= 0.0 || button.height <= 0.0) {
        return FluentArrowTriangle{ valid: false };
    }
    const min_side = @round(pe_minF32(button.width, button.height));
    const max_side = @round(pe_maxF32(button.width, button.height));
    const scale = max_side / FLUENT_BUTTON_LENGTH;
    let side = pe_minF32(@ceil(FLUENT_ARROW_SIDE * scale), min_side);
    const difference = min_side - side;
    if (pe_remEuclidF32(difference, 2.0) >= 1.0) {
        side += 1.0;
    }
    if (side <= 0.0) {
        return FluentArrowTriangle{ valid: false };
    }

    let arrow_x = @floor(button.x + (button.width - side) / 2.0);
    let arrow_y = @floor(button.y + (button.height - side) / 2.0);
    const direction: f32 = if (forward) 1.0 else -1.0;
    const offset = @round(direction * scale);
    if (axis == .Horizontal) {
        arrow_x += offset;
    } else {
        arrow_y += offset;
    }
    const arrow = LayoutRect.new(arrow_x, arrow_y, side, side);
    const half = side / 2.0;

    let first = LayoutPoint.zero();
    let second = LayoutPoint.zero();
    let tip = LayoutPoint.zero();

    if (axis == .Vertical) {
        const arrow_height = @floor(@round(side) / 2.0) + 1.0;
        const base_y = arrow.bottom() - @floor(arrow_height / 2.0) + 1.0;
        first = LayoutPoint.new(arrow.x, base_y);
        second = LayoutPoint.new(arrow.right(), base_y);
        tip = LayoutPoint.new(arrow.x + half, base_y - arrow_height);
    } else {
        const arrow_width = @floor(@round(side) / 2.0) + 1.0;
        const base_x = arrow.x + @floor(arrow_width / 2.0);
        first = LayoutPoint.new(base_x, arrow.y);
        second = LayoutPoint.new(base_x, arrow.bottom());
        tip = LayoutPoint.new(base_x + arrow_width, arrow.y + half);
    }

    if (axis == .Vertical && forward) {
        const center = arrow.y + half;
        first = LayoutPoint.new(first.x, center * 2.0 - first.y);
        second = LayoutPoint.new(second.x, center * 2.0 - second.y);
        tip = LayoutPoint.new(tip.x, center * 2.0 - tip.y);
    } else if (axis == .Horizontal && !forward) {
        const center = arrow.x + half;
        first = LayoutPoint.new(center * 2.0 - first.x, first.y);
        second = LayoutPoint.new(center * 2.0 - second.x, second.y);
        tip = LayoutPoint.new(center * 2.0 - tip.x, tip.y);
    }

    return FluentArrowTriangle{
        p0: first,
        p1: second,
        tip: tip,
        bounds: arrow,
        valid: true,
    };
}

/// Builds an owned 4-command `PaintPath` (`MoveTo -> LineTo -> LineTo -> Close`)
/// for a Fluent scrollbar arrow button (`paint/scrollbar.rs::fluent_arrow_path`).
pub fn buildFluentArrowPath(
    allocator: std.mem.Allocator,
    button: LayoutRect,
    axis: LayoutScrollbarAxis,
    forward: bool,
): PaintPath?! {
    const tri = computeFluentArrowTriangle(button, axis, forward);
    if (!tri.valid) {
        return null;
    }
    let path = PaintPath.init(allocator);
    path.push(PaintPathElement.moveTo(tri.p0))?;
    path.push(PaintPathElement.lineTo(tri.p1))?;
    path.push(PaintPathElement.lineTo(tri.tip))?;
    path.push(PaintPathElement.close())?;
    path.bounds = tri.bounds;
    return path;
}

/// Emits classic/Fluent scrollbar track, pill thumb, and corner paint commands
/// from a `ScrollbarReservation` and `LayoutScrollbarColors`.
pub fn emitScrollbarPaintCommands(
    res: *const ScrollbarReservation,
    colors: LayoutScrollbarColors,
    out_cmds: *PaintList,
)! {
    const track_color = if (colors.track.a > 0) colors.track else DEFAULT_SCROLLBAR_TRACK;
    const thumb_color = if (colors.thumb.a > 0) colors.thumb else DEFAULT_SCROLLBAR_THUMB;

    if (res.has_horizontal && !res.horizontal_track.isEmpty()) {
        // Horizontal track.
        out_cmds.push(PaintCommand{
            kind: .FillRect,
            rect: res.horizontal_track,
            color: track_color,
        })?;
        // Horizontal pill thumb (oversized radius normalized to pill by rasterizer).
        if (!res.horizontal_thumb.isEmpty()) {
            const thumb_r = pe_minF32(res.horizontal_thumb.width, res.horizontal_thumb.height) * 0.5;
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: res.horizontal_thumb,
                color: thumb_color,
                border_radius: thumb_r,
            })?;
        }
    }

    if (res.has_vertical && !res.vertical_track.isEmpty()) {
        // Vertical track.
        out_cmds.push(PaintCommand{
            kind: .FillRect,
            rect: res.vertical_track,
            color: track_color,
        })?;
        // Vertical pill thumb.
        if (!res.vertical_thumb.isEmpty()) {
            const thumb_r = pe_minF32(res.vertical_thumb.width, res.vertical_thumb.height) * 0.5;
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: res.vertical_thumb,
                color: thumb_color,
                border_radius: thumb_r,
            })?;
        }
    }

    // Bottom-right / bottom-left scrollbar corner when both bars are present.
    if (res.has_horizontal && res.has_vertical && !res.horizontal_track.isEmpty() && !res.vertical_track.isEmpty()) {
        const corner_rect = LayoutRect.new(
            res.vertical_track.x,
            res.horizontal_track.y,
            res.vertical_track.width,
            res.horizontal_track.height,
        );
        if (!corner_rect.isEmpty()) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: corner_rect,
                color: track_color,
            })?;
        }
    }
}

fn sb_emitSingleControl(
    scrollbar: LayoutScrollbarGeometry,
    track: stylo.RgbaColor,
    thumb: stylo.RgbaColor,
    paint_space: PaintSpace,
    pixel_grid: PaintPixelGrid,
    out_cmds: *PaintList,
)! {
    // Track frame.
    if (track.a > 0) {
        if (snapped_frame := paint_space.pixelSnappedRect(scrollbar.frame, pixel_grid)) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: snapped_frame,
                color: track,
            })?;
        }
    }
    // NativeThemeFluent pill thumb (999.0px radius normalized by backend to full pill).
    if (thumb.a > 0) {
        if (snapped_thumb := paint_space.pixelSnappedRect(scrollbar.painted_thumb, pixel_grid)) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: snapped_thumb,
                color: thumb,
                border_radius: 999.0,
            })?;
        }
        // Back and forward arrow button glyphs.
        const back_tri = computeFluentArrowTriangle(scrollbar.back_button, scrollbar.axis, false);
        if (back_tri.valid && !back_tri.bounds.isEmpty()) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: paint_space.preTransformRect(back_tri.bounds),
                color: thumb,
            })?;
        }
        const fwd_tri = computeFluentArrowTriangle(scrollbar.forward_button, scrollbar.axis, true);
        if (fwd_tri.valid && !fwd_tri.bounds.isEmpty()) {
            out_cmds.push(PaintCommand{
                kind: .FillRect,
                rect: paint_space.preTransformRect(fwd_tri.bounds),
                color: thumb,
            })?;
        }
    }
}

/// Emits complete pixel-snapped Fluent scrollbar controls (horizontal bar,
/// vertical bar, arrow buttons, and corner) into `out_cmds`
/// (1:1 port of `paint/scrollbar.rs::project_scrollbars`).
pub fn emitScrollbarControlsCommands(
    controls: *const LayoutScrollbarControls,
    paint_space: PaintSpace,
    pixel_grid: PaintPixelGrid,
    out_cmds: *PaintList,
)! {
    let track = DEFAULT_SCROLLBAR_TRACK;
    let thumb = DEFAULT_SCROLLBAR_THUMB;
    if (c := controls.colors) {
        track = c.track;
        thumb = c.thumb;
    }

    if (horiz := controls.horizontal) {
        sb_emitSingleControl(horiz, track, thumb, paint_space, pixel_grid, out_cmds)?;
    }
    if (vert := controls.vertical) {
        sb_emitSingleControl(vert, track, thumb, paint_space, pixel_grid, out_cmds)?;
    }
    if (corner := controls.corner) {
        if (track.a > 0) {
            if (snapped_corner := paint_space.pixelSnappedRect(corner, pixel_grid)) {
                out_cmds.push(PaintCommand{
                    kind: .FillRect,
                    rect: snapped_corner,
                    color: track,
                })?;
            }
        }
    }
}

// ============================================================================
// Section 10: mask.rs — CSS Masking Layer Specs & Composite Mode Mapping
// ============================================================================
// 1:1 port of `moli-layout/src/paint/mask.rs` (Blitz d788124a): cyclic mask
// longhand expansion, `mask-composite` -> `PaintCompositeMode` mapping,
// luminance fallback inspection, and bottom-to-top layer emission.

/// Discriminant for a CSS `mask-image` layer source.
pub enum MaskImageKind: u8 {
    None = 0,
    Url = 1,
    LinearGradient = 2,
    RadialGradient = 3,
    ConicGradient = 4,
    Unsupported = 5,
}

/// CSS Masking 1 `mask-composite` operator.
pub enum MaskCompositeKind: u8 {
    Add = 0,
    Subtract = 1,
    Intersect = 2,
    Exclude = 3,
}

/// CSS Masking 1 `mask-mode` interpretation.
pub enum MaskModeKind: u8 {
    MatchSource = 0,
    Alpha = 1,
    Luminance = 2,
}

/// CSS Masking 1 `mask-repeat` tiling mode.
pub enum MaskRepeatKind: u8 {
    Repeat = 0,
    NoRepeat = 1,
    Space = 2,
    Round = 3,
}

/// Rasterizer Porter-Duff composite mode (`PaintCompositeMode`).
pub enum PaintCompositeModeKind: u8 {
    SrcOver = 0,
    SrcOut = 1,
    SrcIn = 2,
    Xor = 3,
    DestIn = 4,
}

/// Inspection outcome for a box's `mask-*` style (`mask.rs::CssMaskPlan`).
pub enum CssMaskPlanKind: u8 {
    None = 0,
    Supported = 1,
    ResourceDeferred = 2,
}

/// Inspection summary returned by `inspectMaskSpec`.
pub struct CssMaskPlan {
    kind: CssMaskPlanKind = .None;
    luminance_fallback: bool = false;
    layer_count: usize = 0;
}

/// Complete resolved specification for one CSS mask layer.
pub struct MaskLayerSpec {
    image_kind: MaskImageKind = .None;
    image_raw: string = "";
    composite: MaskCompositeKind = .Add;
    mode: MaskModeKind = .MatchSource;
    origin: BoxModelBox = .Border;
    clip: BoxModelBox = .Border;
    repeat_x: MaskRepeatKind = .Repeat;
    repeat_y: MaskRepeatKind = .Repeat;
    position_x_pct: f32 = 0.0;
    position_y_pct: f32 = 0.0;
    size_w: f32? = null;
    size_h: f32? = null;
    size_cover: bool = false;
    size_contain: bool = false;

    static fn empty(): MaskLayerSpec {
        return MaskLayerSpec{};
    }
}

pub const MAX_MASK_LAYERS: usize = 8;

/// Ordered list of CSS mask layers (front-most at index 0, painted bottom-up).
pub struct MaskSpec {
    layers: [MAX_MASK_LAYERS]MaskLayerSpec = undefined;
    layer_count: usize = 0;
    plan: CssMaskPlan = CssMaskPlan{};

    static fn empty(): MaskSpec {
        return MaskSpec{};
    }
}

/// Maps CSS `mask-composite` to Porter-Duff `PaintCompositeModeKind`
/// (1:1 port of `mask.rs::project_css_mask`).
/// The bottom-most layer always composites as `SrcOver`.
pub fn maskCompositeToPaintMode(composite: MaskCompositeKind, is_bottom_layer: bool): PaintCompositeModeKind {
    if (is_bottom_layer) {
        return .SrcOver;
    }
    switch (composite) {
        .Add => return .SrcOver,
        .Subtract => return .SrcOut,
        .Intersect => return .SrcIn,
        .Exclude => return .Xor,
    }
}

fn msk_classifyImage(raw_tok: string): MaskImageKind {
    const t = pe_trim(raw_tok);
    if (t.len == 0 || pe_eqIgnoreCase(t, "none")) return .None;
    if (pe_hasPrefixIgnoreCase(t, "url(")) return .Url;
    if (pe_hasPrefixIgnoreCase(t, "linear-gradient(") || pe_hasPrefixIgnoreCase(t, "repeating-linear-gradient(")) {
        return .LinearGradient;
    }
    if (pe_hasPrefixIgnoreCase(t, "radial-gradient(") || pe_hasPrefixIgnoreCase(t, "repeating-radial-gradient(")) {
        return .RadialGradient;
    }
    if (pe_hasPrefixIgnoreCase(t, "conic-gradient(") || pe_hasPrefixIgnoreCase(t, "repeating-conic-gradient(")) {
        return .ConicGradient;
    }
    return .Unsupported;
}

fn msk_parseComposite(raw_tok: string): MaskCompositeKind {
    const t = pe_trim(raw_tok);
    if (pe_eqIgnoreCase(t, "subtract")) return .Subtract;
    if (pe_eqIgnoreCase(t, "intersect")) return .Intersect;
    if (pe_eqIgnoreCase(t, "exclude")) return .Exclude;
    return .Add;
}

fn msk_parseMode(raw_tok: string): MaskModeKind {
    const t = pe_trim(raw_tok);
    if (pe_eqIgnoreCase(t, "alpha")) return .Alpha;
    if (pe_eqIgnoreCase(t, "luminance")) return .Luminance;
    return .MatchSource;
}

fn msk_parseBoxModel(raw_tok: string): BoxModelBox {
    const t = pe_trim(raw_tok);
    if (pe_eqIgnoreCase(t, "padding-box")) return .Padding;
    if (pe_eqIgnoreCase(t, "content-box")) return .Content;
    if (pe_eqIgnoreCase(t, "no-clip")) return .BorderArea;
    return .Border;
}

/// Inspects a parsed `MaskSpec` to determine whether masking is inactive,
/// directly supported (with optional luminance fallback), or resource-deferred
/// (1:1 port of `mask.rs::inspect_css_mask`).
pub fn inspectMaskSpec(spec: *const MaskSpec): CssMaskPlan {
    let has_image = false;
    let luminance_fallback = false;
    let idx: usize = 0;
    while (idx < spec.layer_count) : (idx += 1) {
        const layer = spec.layers[idx];
        switch (layer.image_kind) {
            .None => {},
            .Url, .LinearGradient, .RadialGradient, .ConicGradient => {
                has_image = true;
            },
            .Unsupported => {
                return CssMaskPlan{
                    kind: .ResourceDeferred,
                    luminance_fallback: false,
                    layer_count: spec.layer_count,
                };
            },
        }
        if (layer.mode == .Luminance) {
            luminance_fallback = true;
        }
    }
    if (!has_image) {
        return CssMaskPlan{
            kind: .None,
            luminance_fallback: false,
            layer_count: 0,
        };
    }
    return CssMaskPlan{
        kind: .Supported,
        luminance_fallback: luminance_fallback,
        layer_count: spec.layer_count,
    };
}

/// Parses comma-separated CSS `mask-image`, `mask-composite`, `mask-mode`,
/// `mask-origin`, and `mask-clip` longhands with cyclic repetition per CSS
/// Masking 1 (`mask.rs::get_cyclic`).
pub fn parseMaskSpec(
    raw_image: string,
    raw_composite: string,
    raw_mode: string,
    raw_origin: string,
    raw_clip: string,
): MaskSpec {
    let spec = MaskSpec.empty();
    let img_spans: [MAX_MASK_LAYERS]ClipTokenSpan = undefined;
    const img_count = cp_splitCommas(raw_image, img_spans[0..MAX_MASK_LAYERS]);
    if (img_count == 0) {
        return spec;
    }
    let comp_spans: [MAX_MASK_LAYERS]ClipTokenSpan = undefined;
    const comp_count = cp_splitCommas(raw_composite, comp_spans[0..MAX_MASK_LAYERS]);

    let mode_spans: [MAX_MASK_LAYERS]ClipTokenSpan = undefined;
    const mode_count = cp_splitCommas(raw_mode, mode_spans[0..MAX_MASK_LAYERS]);

    let orig_spans: [MAX_MASK_LAYERS]ClipTokenSpan = undefined;
    const orig_count = cp_splitCommas(raw_origin, orig_spans[0..MAX_MASK_LAYERS]);

    let clip_spans: [MAX_MASK_LAYERS]ClipTokenSpan = undefined;
    const clip_count = cp_splitCommas(raw_clip, clip_spans[0..MAX_MASK_LAYERS]);

    let idx: usize = 0;
    while (idx < img_count && idx < MAX_MASK_LAYERS) : (idx += 1) {
        const img_tok = raw_image[img_spans[idx].start..img_spans[idx].end];
        let layer = MaskLayerSpec{
            image_kind: msk_classifyImage(img_tok),
            image_raw: img_tok,
        };
        if (comp_count > 0) {
            const c_sp = comp_spans[idx % comp_count];
            layer.composite = msk_parseComposite(raw_composite[c_sp.start..c_sp.end]);
        }
        if (mode_count > 0) {
            const m_sp = mode_spans[idx % mode_count];
            layer.mode = msk_parseMode(raw_mode[m_sp.start..m_sp.end]);
        }
        if (orig_count > 0) {
            const o_sp = orig_spans[idx % orig_count];
            layer.origin = msk_parseBoxModel(raw_origin[o_sp.start..o_sp.end]);
        }
        if (clip_count > 0) {
            const cl_sp = clip_spans[idx % clip_count];
            layer.clip = msk_parseBoxModel(raw_clip[cl_sp.start..cl_sp.end]);
        }
        spec.layers[idx] = layer;
        spec.layer_count += 1;
    }
    spec.plan = inspectMaskSpec(&spec);
    return spec;
}

/// Resolves the positioning/origin tile rectangle for one mask layer.
pub fn resolveMaskLayerTileRect(areas: BoxAreas, layer: MaskLayerSpec): LayoutRect {
    const origin_rect = areas.rectFor(layer.origin);
    if (origin_rect.isEmpty()) {
        return LayoutRect.zero();
    }
    let tile_w = origin_rect.width;
    let tile_h = origin_rect.height;
    if (sw := layer.size_w) {
        tile_w = pe_nonNegF32(sw);
    }
    if (sh := layer.size_h) {
        tile_h = pe_nonNegF32(sh);
    }
    const free_w = origin_rect.width - tile_w;
    const free_h = origin_rect.height - tile_h;
    const tx = origin_rect.x + free_w * (layer.position_x_pct / 100.0);
    const ty = origin_rect.y + free_h * (layer.position_y_pct / 100.0);
    return LayoutRect.new(tx, ty, tile_w, tile_h);
}

/// Emits bottom-to-top mask layer clip/image commands for a supported `MaskSpec`
/// (1:1 port of `mask.rs::project_css_mask` layer ordering).
pub fn emitMaskLayerCommands(
    box_id: u32,
    dom_node: u32,
    areas: BoxAreas,
    spec: *const MaskSpec,
    out_cmds: *PaintList,
)! {
    if (spec.plan.kind != .Supported || spec.layer_count == 0) {
        return;
    }
    // CSS lists the front-most mask first; paint from bottom-most to front.
    let rev_i: usize = spec.layer_count;
    while (rev_i > 0) {
        rev_i -= 1;
        const layer = spec.layers[rev_i];
        const clip_shape = areas.shapeFor(layer.clip);
        const clip_rect = clip_shape.bounds();
        const clip_r = clip_shape.radii.maxRadius();

        out_cmds.push(PaintCommand{
            kind: .PushClip,
            box_id: box_id,
            dom_node: dom_node,
            rect: clip_rect,
            border_radius: clip_r,
        })?;

        if (layer.image_kind != .None && layer.image_kind != .Unsupported) {
            const tile_rect = resolveMaskLayerTileRect(areas, layer);
            if (!tile_rect.isEmpty()) {
                out_cmds.push(PaintCommand{
                    kind: .DrawImage,
                    box_id: box_id,
                    dom_node: dom_node,
                    rect: tile_rect,
                    color: PE_COLOR_WHITE,
                })?;
            }
        }

        out_cmds.push(PaintCommand{
            kind: .PopClip,
            box_id: box_id,
            dom_node: dom_node,
            rect: clip_rect,
        })?;
    }
}

// ============================================================================
// Section 11: links.rs — Hyperlink Hit Regions for AI Agents / PDF / A11y
// ============================================================================
// 1:1 port of `moli-layout/src/paint/links.rs`: resolves ancestor `<a href>`
// targets onto projected layout boxes, maps rectangles into viewport space,
// and resolves internal `#fragment` destination points.

/// Input hyperlink annotation attached to a DOM node (e.g., `<a href="...">`).
pub struct LinkTargetEntry {
    dom_node: u32 = NULL_DOM_NODE;
    href: string = "";
    /// Optional target DOM node ID for in-document `#anchor` links (`NULL_DOM_NODE` if external).
    destination_node: u32 = NULL_DOM_NODE;
}

/// Clickable hyperlink hit region in both layout and viewport coordinates,
/// consumable directly by AI Agents, accessibility trees, and PDF link writers.
pub struct LinkHitRegion {
    dom_node: u32 = NULL_DOM_NODE;
    box_id: u32 = NULL_BOX;
    href: string = "";
    /// Box border-box rectangle in layout coordinates.
    rect: LayoutRect = LayoutRect{};
    /// Clipped box rectangle in viewport coordinates after `viewport_transform`.
    viewport_rect: LayoutRect = LayoutRect{};
    /// Optional resolved in-document destination point in viewport coordinates.
    destination_point: LayoutPoint? = null;
    has_destination: bool = false;
    /// Paint-command index immediately preceding this region (matches `PaintLink::before_fragment`).
    before_command: usize = 0;
}

fn lnk_findEntry(entries: []const LinkTargetEntry, dom_node: u32): LinkTargetEntry? {
    if (dom_node == NULL_DOM_NODE) {
        return null;
    }
    for (entry of entries) {
        if (entry.dom_node == dom_node && entry.href.len > 0) {
            return entry;
        }
    }
    return null;
}

fn lnk_resolveAncestorLink(
    tree: *const MoliLayoutTree,
    start_box_id: u32,
    entries: []const LinkTargetEntry,
): LinkTargetEntry? {
    let cur = start_box_id;
    let guard: u32 = 0;
    while (cur != NULL_BOX && cur < tree.boxes.items.len && guard < 256) : (guard += 1) {
        const node = tree.boxes.items[cur];
        if (found := lnk_findEntry(entries, node.dom_node)) {
            return found;
        }
        if (node.parent == cur) break;
        cur = node.parent;
    }
    return null;
}

fn lnk_resolveDestinationPoint(
    tree: *const MoliLayoutTree,
    dest_dom_node: u32,
    viewport_transform: LayoutTransform2D,
): LayoutPoint? {
    if (dest_dom_node == NULL_DOM_NODE) {
        return null;
    }
    let idx: usize = 1;
    while (idx < tree.boxes.items.len) : (idx += 1) {
        const box_node = tree.boxes.items[idx];
        if (box_node.dom_node == dest_dom_node) {
            const origin = LayoutPoint.new(box_node.border_box.x, box_node.border_box.y);
            return viewport_transform.mapPoint(origin);
        }
    }
    return null;
}

/// Collects clickable `<a href>` viewport hit regions from `tree` and `link_entries`
/// (1:1 port of `paint/links.rs::LinkProjection`), mapping box rects through
/// `viewport_transform`, clipping against `viewport_rect`, and resolving any
/// in-document anchor destinations.
pub fn collectLinkRegions(
    allocator: std.mem.Allocator,
    tree: *const MoliLayoutTree,
    link_entries: []const LinkTargetEntry,
    viewport_transform: LayoutTransform2D,
    viewport_rect: LayoutRect,
    out_regions: *std.ArrayListUnmanaged(LinkHitRegion),
)! {
    if (link_entries.len == 0 || tree.boxes.items.len <= 1) {
        return;
    }
    let box_idx: usize = 1;
    while (box_idx < tree.boxes.items.len) : (box_idx += 1) {
        const box_node = tree.boxes.items[box_idx];
        if (!box_node.visible || box_node.border_box.width <= 0.0 || box_node.border_box.height <= 0.0) {
            continue;
        }
        const box_id: u32 = @intCast(box_idx);
        const entry_opt = lnk_resolveAncestorLink(tree, box_id, link_entries);
        if (entry := entry_opt) {
            const transformed = viewport_transform.mapRect(box_node.border_box);
            const clipped = if (!viewport_rect.isEmpty())
                transformed.clipBy(viewport_rect)
            else
                transformed;
            if (clipped.isEmpty()) {
                continue;
            }
            const dest_pt = lnk_resolveDestinationPoint(tree, entry.destination_node, viewport_transform);
            out_regions.append(allocator, LinkHitRegion{
                dom_node: entry.dom_node,
                box_id: box_id,
                href: entry.href,
                rect: box_node.border_box,
                viewport_rect: clipped,
                destination_point: dest_pt,
                has_destination: dest_pt != null,
                before_command: 0,
            })?;
        }
    }
}

/// Reverse-order (top-most paint order) hit test over collected `LinkHitRegion`s.
/// Returns the index into `regions` of the top-most link containing `(px, py)`.
pub fn hitTestLinkRegions(regions: []const LinkHitRegion, px: f32, py: f32): usize? {
    if (!std.math.isFinite(px) || !std.math.isFinite(py) || regions.len == 0) {
        return null;
    }
    let idx: usize = regions.len;
    while (idx > 0) {
        idx -= 1;
        if (regions[idx].viewport_rect.containsPoint(px, py)) {
            return idx;
        }
    }
    return null;
}

/// Finds the first collected `LinkHitRegion` matching `href` (exact match).
pub fn findLinkRegionByHref(regions: []const LinkHitRegion, href: string): usize? {
    let idx: usize = 0;
    while (idx < regions.len) : (idx += 1) {
        if (std.mem.eql(u8, regions[idx].href, href)) {
            return idx;
        }
    }
    return null;
}
