// src/css/cascade/values.cp
// CSS value parsers: LengthPercentageOrAuto, CalcEvalParser, Color4 light-dark(), FilterChain (via cap:css), ObjectPos, Border/Font/Time/Mask/Gap.

import { StringSlice } from "../../dom/dom.cp";
import {
    CssColor,
    CssUnit,
    CssLength,
    CssCalc,
    CssFilterList,
    CssFilterKind,
    FilterLengthUnit,
    FilterAngleUnit,
} from "cap:css";
import {
    IntrinsicSizeKeyword,
    cascadeViewportW,
    cascadeViewportH,
    cascadeRootLhPx,
    cascadeCurrentLhPx,
    ViewportUnitKind,
    parseViewportLength,
    resolveViewportUnitPx,
    CssFontFeature,
    CssFontVariantCaps,
    ParsedFontFeatures,
    ParsedBorderWidth,
    ParsedBorderShorthand,
    MaskMode,
    MaskPosAxis,
    MaskPosOffset,
    MaskPosPair,
    FilterOpKind,
    FilterOp,
    FilterChain,
    ParsedCssFilterImage,
    nextCssValueToken,
} from "./types.cp";

pub struct LegacyClipRect {
    has_clip: bool = false;
    top: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.autoVal();
}

pub enum ClipRefBox {
    BorderBox,
    PaddingBox,
    ContentBox,
    MarginBox,
}

pub struct ClipPathInset {
    has_clip: bool = false;
    ref_box: ClipRefBox = ClipRefBox.BorderBox;
    top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

pub enum ClipPathKind {
    None,
    Box,
    Circle,
    Ellipse,
    Polygon,
    Xywh,
    Rect,
    Url,
}

pub enum ClipRadiusKind {
    ClosestSide,
    FarthestSide,
    ClosestCorner,
    FarthestCorner,
    Length,
}

pub struct ClipRadius {
    kind: ClipRadiusKind = ClipRadiusKind.ClosestSide;
    value: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

pub struct ClipPolygonPoint {
    x: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    y: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}

pub struct ClipPath {
    kind: ClipPathKind = ClipPathKind.None;
    ref_box: ClipRefBox = ClipRefBox.BorderBox;
    cx: LengthPercentageOrAuto = LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 50.0, unit: CssUnit.Percent } };
    cy: LengthPercentageOrAuto = LengthPercentageOrAuto { is_auto: false, length: CssLength { value: 50.0, unit: CssUnit.Percent } };
    rx: ClipRadius = ClipRadius{};
    ry: ClipRadius = ClipRadius{};
    fill_rule_evenodd: bool = false;
    round_radius: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    point_count: u8 = 0;
    points: [32]ClipPolygonPoint = [ClipPolygonPoint{}; 32];
    url_id: []const u8 = "";
}

pub struct CssBoxShadow {
    has_shadow: bool = false;
    inset: bool = false;
    offset_x: f32 = 0.0;
    offset_y: f32 = 0.0;
    blur: f32 = 0.0;
    spread: f32 = 0.0;
    color: CssColor = CssColor.rgba(0, 0, 0, 255);
    has_color: bool = false;
}


pub struct LengthPercentageOrAuto {
    is_auto: bool = false;
    is_none: bool = false;
    is_calc: bool = false;
    intrinsic: IntrinsicSizeKeyword = IntrinsicSizeKeyword.None;
    calc_expr: []const u8 = "";
    length: CssLength = CssLength { value: 0.0, unit: CssUnit.Px };
    vp_unit: ViewportUnitKind = ViewportUnitKind.None;
    has_anim_mix: bool = false;
    anim_px: f32 = 0.0;
    anim_pct: f32 = 0.0;

    fn isIntrinsic(): bool {
        return _.intrinsic != IntrinsicSizeKeyword.None;
    }

    static fn minContentVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.MinContent };
    }

    static fn maxContentVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.MaxContent };
    }

    static fn fitContentVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.FitContent };
    }

    static fn stretchVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto { intrinsic: IntrinsicSizeKeyword.Stretch };
    }

    static fn zeroPx(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength.px(0.0),
        };
    }

    static fn autoVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: true,
        };
    }

    static fn noneVal(): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_none: true,
        };
    }

    static fn px(v: f32): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength.px(@as(f64, v)),
        };
    }

    static fn em(v: f32): LengthPercentageOrAuto {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength { value: @as(f64, v), unit: CssUnit.Em },
        };
    }

    static fn extractAnchorFallback(raw: []const u8): StringSlice? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        let inner: []const u8 = "";
        if (std.ascii.startsWithIgnoreCase(s, "anchor-size(") && s.len > 12 && s[s.len - 1] == ')') {
            inner = s[12 .. s.len - 1];
        } else if (std.ascii.startsWithIgnoreCase(s, "anchor(") && s.len > 7 && s[s.len - 1] == ')') {
            inner = s[7 .. s.len - 1];
        } else {
            return null;
        }

        let depth: i32 = 0;
        let last_comma: usize = 0;
        let found_comma = false;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            const c = inner[i];
            if (c == '(') {
                depth += 1;
            } else if (c == ')') {
                depth -= 1;
            } else if (c == ',' && depth == 0) {
                last_comma = i;
                found_comma = true;
            }
        }

        if (found_comma && last_comma + 1 < inner.len) {
            const fallback = std.mem.trim(u8, inner[last_comma + 1 ..], " \t\r\n");
            if (fallback.len > 0) {
                return fallback;
            }
        }
        return null;
    }

    static fn substituteAnchorFallbacks(expr: []const u8, out_buf: []u8): []const u8 {
        let in_idx: usize = 0;
        let out_idx: usize = 0;
        while (in_idx < expr.len) {
            let anchor_kind: usize = 0;
            if (in_idx + 12 <= expr.len && std.ascii.eqlIgnoreCase(expr[in_idx .. in_idx + 12], "anchor-size(")) {
                anchor_kind = 2;
            } else if (in_idx + 7 <= expr.len && std.ascii.eqlIgnoreCase(expr[in_idx .. in_idx + 7], "anchor(")) {
                anchor_kind = 1;
            }

            if (anchor_kind > 0) {
                const open_paren = if (anchor_kind == 2) in_idx + 11 else in_idx + 6;
                let depth: i32 = 1;
                let close_paren = open_paren + 1;
                let last_comma: usize = 0;
                let found_comma = false;
                while (close_paren < expr.len && depth > 0) : (close_paren += 1) {
                    const ch = expr[close_paren];
                    if (ch == '(') {
                        depth += 1;
                    } else if (ch == ')') {
                        depth -= 1;
                        if (depth == 0) break;
                    } else if (ch == ',' && depth == 1) {
                        last_comma = close_paren;
                        found_comma = true;
                    }
                }

                if (depth == 0) {
                    let fallback: []const u8 = "0px";
                    if (found_comma && last_comma + 1 < close_paren) {
                        const trimmed_fb = std.mem.trim(u8, expr[last_comma + 1 .. close_paren], " \t\r\n");
                        if (trimmed_fb.len > 0) {
                            fallback = trimmed_fb;
                        }
                    }
                    let fi: usize = 0;
                    while (fi < fallback.len) : (fi += 1) {
                        if (out_idx < out_buf.len) {
                            out_buf[out_idx] = fallback[fi];
                            out_idx += 1;
                        }
                    }
                    in_idx = close_paren + 1;
                    continue;
                }
            }

            if (out_idx < out_buf.len) {
                out_buf[out_idx] = expr[in_idx];
                out_idx += 1;
            }
            in_idx += 1;
        }
        return out_buf[0..out_idx];
    }

    static fn parse(raw: []const u8): LengthPercentageOrAuto? {
        const s = std.mem.trim(u8, raw, " \t\r\n");
        if (s.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(s, "auto")) {
            return LengthPercentageOrAuto.autoVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "none")) {
            return LengthPercentageOrAuto.noneVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "min-content") || std.ascii.eqlIgnoreCase(s, "-webkit-min-content") || std.ascii.eqlIgnoreCase(s, "-moz-min-content")) {
            return LengthPercentageOrAuto.minContentVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "max-content") || std.ascii.eqlIgnoreCase(s, "-webkit-max-content") || std.ascii.eqlIgnoreCase(s, "-moz-max-content")) {
            return LengthPercentageOrAuto.maxContentVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "fit-content") || std.ascii.eqlIgnoreCase(s, "-webkit-fit-content") || std.ascii.eqlIgnoreCase(s, "-moz-fit-content")) {
            return LengthPercentageOrAuto.fitContentVal();
        }
        if (std.ascii.eqlIgnoreCase(s, "stretch") || std.ascii.eqlIgnoreCase(s, "-webkit-fill-available") || std.ascii.eqlIgnoreCase(s, "-moz-available") || std.ascii.eqlIgnoreCase(s, "fill-available")) {
            return LengthPercentageOrAuto.stretchVal();
        }
        if (std.ascii.startsWithIgnoreCase(s, "calc-size(") && s.len >= 12 && s[s.len - 1] == ')') {
            return LengthPercentageOrAuto {
                is_calc: true,
                calc_expr: s,
            };
        }
        if (std.ascii.startsWithIgnoreCase(s, "calc(") ||
            std.ascii.startsWithIgnoreCase(s, "min(") ||
            std.ascii.startsWithIgnoreCase(s, "max(") ||
            std.ascii.startsWithIgnoreCase(s, "clamp(") ||
            std.ascii.startsWithIgnoreCase(s, "hypot(") ||
            std.ascii.startsWithIgnoreCase(s, "pow(") ||
            std.ascii.startsWithIgnoreCase(s, "sqrt(") ||
            std.ascii.startsWithIgnoreCase(s, "abs(") ||
            std.ascii.startsWithIgnoreCase(s, "sign(") ||
            std.ascii.startsWithIgnoreCase(s, "round(") ||
            std.ascii.startsWithIgnoreCase(s, "mod(") ||
            std.ascii.startsWithIgnoreCase(s, "rem("))
        {
            return LengthPercentageOrAuto {
                is_calc: true,
                calc_expr: s,
            };
        }
        if (std.ascii.startsWithIgnoreCase(s, "anchor(") || std.ascii.startsWithIgnoreCase(s, "anchor-size(")) {
            if (fb := LengthPercentageOrAuto.extractAnchorFallback(s)) {
                return LengthPercentageOrAuto.parse(fb);
            }
            return LengthPercentageOrAuto {
                is_calc: true,
                calc_expr: s,
            };
        }
        if (s.len > 1 && s[0] == '-') {
            if (p := LengthPercentageOrAuto.parse(s[1..])) {
                let neg_p = p;
                neg_p.length.value = 0.0 - neg_p.length.value;
                return neg_p;
            }
        }
        if (len_v := CssLength.parse(s)) {
            return LengthPercentageOrAuto {
                is_auto: false,
                length: len_v,
            };
        }
        if (len_v := LengthPercentageOrAuto.parseSciCssLength(s)) {
            return LengthPercentageOrAuto {
                is_auto: false,
                length: len_v,
            };
        }
        if (vp := parseViewportLength(s)) {
            return LengthPercentageOrAuto {
                is_auto: false,
                length: CssLength.px(vp.value),
                vp_unit: vp.kind,
            };
        }
        if (s.len > 4 && std.ascii.endsWithIgnoreCase(s, "rcap")) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 4], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 0.8, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "cap")) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 0.8, unit: CssUnit.Em },
                };
            }
        }
        if (s.len > 3 && (std.ascii.endsWithIgnoreCase(s, "rex") || std.ascii.endsWithIgnoreCase(s, "rch"))) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 0.5, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "rlh")) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (cascadeRootLhPx() > 0.0) {
                    return LengthPercentageOrAuto.px(v * cascadeRootLhPx());
                }
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "lh") && !std.ascii.isAlphabetic(s[s.len - 3])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                if (cascadeCurrentLhPx() > 0.0) {
                    return LengthPercentageOrAuto.px(v * cascadeCurrentLhPx());
                }
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v * 1.2, unit: CssUnit.Em },
                };
            }
        }
        if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "ric") && !std.ascii.isAlphabetic(s[s.len - 4])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v, unit: CssUnit.Rem },
                };
            }
        }
        if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "ic") && !std.ascii.isAlphabetic(s[s.len - 3])) {
            const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
            if (v := std.fmt.parseFloat(f32, num_s) catch null) {
                return LengthPercentageOrAuto {
                    is_auto: false,
                    length: CssLength { value: v, unit: CssUnit.Em },
                };
            }
        }
        return null;
    }

    static fn parseSciCssLength(s: []const u8): CssLength? {
        if (s.len < 3) return null;
        let i: usize = 0;
        if (s[i] == '+' || s[i] == '-') i += 1;
        let has_digit = false;
        let has_dot = false;
        while (i < s.len) : (i += 1) {
            if (s[i] >= '0' && s[i] <= '9') {
                has_digit = true;
            } else if (s[i] == '.' && !has_dot) {
                has_dot = true;
            } else {
                break;
            }
        }
        if (!has_digit || i >= s.len) return null;
        if (s[i] != 'e' && s[i] != 'E') return null;
        let exp_i = i + 1;
        if (exp_i < s.len && (s[exp_i] == '+' || s[exp_i] == '-')) exp_i += 1;
        let has_exp_digit = false;
        while (exp_i < s.len && s[exp_i] >= '0' && s[exp_i] <= '9') : (exp_i += 1) {
            has_exp_digit = true;
        }
        if (!has_exp_digit) return null;
        const num_s = s[0..exp_i];
        const unit_s = std.mem.trim(u8, s[exp_i..], " \t\r\n");
        if (unit_s.len == 0 || unit_s.len > 30) return null;
        const val = std.fmt.parseFloat(f32, num_s) catch return null;
        let buf: [32]u8 = std.mem.zeroes([32]u8);
        buf[0] = '1';
        @memcpy(buf[1 .. 1 + unit_s.len], unit_s);
        if (base := CssLength.parse(buf[0 .. 1 + unit_s.len])) {
            return CssLength { value: val, unit: base.unit };
        }
        return null;
    }

    static fn evalCalcPx(
        expr: []const u8,
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
    ): f64? {
        return LengthPercentageOrAuto.evalCalcPxWithWritingMode(expr, parent_px, element_font_px, root_font_px, viewport_w, viewport_h, false);
    }

    static fn evalCalcPxWithWritingMode(
        expr: []const u8,
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
        is_vertical: bool,
    ): f64? {
        const s = std.mem.trim(u8, expr, " \t\r\n");
        if (s.len == 0) return null;
        let parser = CalcEvalParser {
            src: s,
            pos: 0,
            parent_px: parent_px,
            element_font_px: element_font_px,
            root_font_px: root_font_px,
            viewport_w: viewport_w,
            viewport_h: viewport_h,
            is_vertical: is_vertical,
            depth: 0,
        };
        const res = parser.parseExpr();
        if (res == null) return null;
        parser.skipWs();
        if (parser.pos != parser.src.len) return null;
        return res;
    }

    fn resolvePx(
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
    ): f32 {
        return _.resolvePxWithWritingMode(parent_px, element_font_px, root_font_px, viewport_w, viewport_h, false);
    }

    fn resolvePxWithWritingMode(
        parent_px: f32,
        element_font_px: f32,
        root_font_px: f32,
        viewport_w: f32,
        viewport_h: f32,
        is_vertical: bool,
    ): f32 {
        if (_.is_auto || _.is_none || _.isIntrinsic()) {
            return 0.0;
        }
        if (_.has_anim_mix) {
            return _.anim_px + (_.anim_pct / 100.0) * parent_px;
        }
        if (_.is_calc) {
            let expr = _.calc_expr;
            if (expr.len >= 12 && std.ascii.startsWithIgnoreCase(expr, "calc-size(")) {
                return 0.0;
            }
            let buf: [512]u8 = std.mem.zeroes([512]u8);
            if (std.mem.indexOf(u8, expr, "anchor") != null) {
                expr = LengthPercentageOrAuto.substituteAnchorFallbacks(expr, &buf);
            }
            if (v := LengthPercentageOrAuto.evalCalcPxWithWritingMode(expr, parent_px, element_font_px, root_font_px, viewport_w, viewport_h, is_vertical)) {
                return @floatCast(v);
            }
            if (v2 := CssCalc.evalPx(expr, @as(f64, root_font_px), @as(f64, viewport_w), @as(f64, viewport_h))) {
                return @floatCast(v2);
            }
            return 0.0;
        }
        if (_.vp_unit != ViewportUnitKind.None) {
            return @floatCast(resolveViewportUnitPx(_.length.value, _.vp_unit, viewport_w, viewport_h, is_vertical));
        }
        if (_.length.unit == CssUnit.Percent) {
            const ratio: f32 = @floatCast(_.length.value / 100.0);
            return ratio * parent_px;
        }
        if (_.length.unit == CssUnit.Em) {
            const em_mult: f32 = @floatCast(_.length.value);
            return em_mult * element_font_px;
        }
        if (_.length.unit == CssUnit.Ch || _.length.unit == CssUnit.Ex) {
            const ch_mult: f32 = @floatCast(_.length.value);
            return ch_mult * element_font_px * 0.5;
        }
        const px_f64 = _.length.toPx(@as(f64, root_font_px), @as(f64, viewport_w), @as(f64, viewport_h));
        return @floatCast(px_f64);
    }
}

pub struct CalcEvalParser {
    src: []const u8,
    pos: usize = 0,
    parent_px: f32 = 0.0,
    element_font_px: f32 = 16.0,
    root_font_px: f32 = 16.0,
    viewport_w: f32 = 800.0,
    viewport_h: f32 = 600.0,
    is_vertical: bool = false,
    depth: u32 = 0,

    fn skipWs(*_) {
        while (_.pos < _.src.len) : (_.pos += 1) {
            const c = _.src[_.pos];
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
        }
    }

    fn parseExpr(*_): f64? {
        if (_.depth > 16) return null;
        _.depth += 1;
        defer _.depth -= 1;
        const lhs_opt = _.parseMulDiv();
        if (lhs_opt == null) return null;
        let acc = lhs_opt.?;
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const c = _.src[_.pos];
            if (c != '+' && c != '-') break;
            _.pos += 1;
            const rhs_opt = _.parseMulDiv();
            if (rhs_opt == null) return null;
            if (c == '+') {
                acc += rhs_opt.?;
            } else {
                acc -= rhs_opt.?;
            }
        }
        return acc;
    }

    fn parseMulDiv(*_): f64? {
        const lhs_opt = _.parseUnary();
        if (lhs_opt == null) return null;
        let acc = lhs_opt.?;
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const c = _.src[_.pos];
            if (c != '*' && c != '/') break;
            _.pos += 1;
            const rhs_opt = _.parseUnary();
            if (rhs_opt == null) return null;
            const rhs = rhs_opt.?;
            if (c == '*') {
                acc *= rhs;
            } else {
                if (rhs == 0.0) {
                    if (acc == 0.0 || std.math.isNan(acc)) {
                        acc = std.math.nan(f64);
                    } else {
                        const acc_neg = std.math.signbit(acc);
                        const rhs_neg = std.math.signbit(rhs);
                        acc = if (acc_neg != rhs_neg) (0.0 - std.math.inf(f64)) else std.math.inf(f64);
                    }
                } else {
                    acc /= rhs;
                }
            }
        }
        return acc;
    }

    fn parseUnary(*_): f64? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        const c = _.src[_.pos];
        if (c == '+') {
            _.pos += 1;
            return _.parseUnary();
        }
        if (c == '-') {
            _.pos += 1;
            const v_opt = _.parseUnary();
            if (v_opt == null) return null;
            const v = v_opt.?;
            return 0.0 - v;
        }
        return _.parsePrimary();
    }

    fn parsePrimary(*_): f64? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        const c = _.src[_.pos];
        if (c == '(') {
            _.pos += 1;
            const v_opt = _.parseExpr();
            if (v_opt == null) return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return v_opt;
        }
        if (std.ascii.isAlphabetic(c)) {
            const start = _.pos;
            while (_.pos < _.src.len) : (_.pos += 1) {
                const ch = _.src[_.pos];
                if (!std.ascii.isAlphanumeric(ch) && ch != '-' && ch != '_') break;
            }
            const ident = _.src[start.._.pos];
            if (_.pos < _.src.len && _.src[_.pos] == '(') {
                _.pos += 1;
                return _.parseMathFunc(ident);
            }
            if (std.ascii.eqlIgnoreCase(ident, "pi")) return 3.14159265358979323846;
            if (std.ascii.eqlIgnoreCase(ident, "e")) return 2.71828182845904523536;
            if (std.ascii.eqlIgnoreCase(ident, "infinity")) return std.math.inf(f64);
            if (std.ascii.eqlIgnoreCase(ident, "nan")) return std.math.nan(f64);
            return null;
        }
        return _.parseNumberAndUnit();
    }

    fn parseMathFunc(*_, name: []const u8): f64? {
        if (std.ascii.eqlIgnoreCase(name, "calc")) {
            const v_opt = _.parseExpr();
            if (v_opt == null) return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return v_opt;
        }
        if (std.ascii.eqlIgnoreCase(name, "round")) {
            _.skipWs();
            let strategy: u8 = 0; // 0=nearest, 1=up, 2=down, 3=to-zero
            const saved_pos = _.pos;
            if (_.pos < _.src.len && std.ascii.isAlphabetic(_.src[_.pos])) {
                let k_end = _.pos;
                while (k_end < _.src.len) : (k_end += 1) {
                    const ch = _.src[k_end];
                    if (!std.ascii.isAlphanumeric(ch) && ch != '-') break;
                }
                const kw = _.src[_.pos..k_end];
                let is_strat = false;
                if (std.ascii.eqlIgnoreCase(kw, "nearest")) { strategy = 0; is_strat = true; }
                else if (std.ascii.eqlIgnoreCase(kw, "up")) { strategy = 1; is_strat = true; }
                else if (std.ascii.eqlIgnoreCase(kw, "down")) { strategy = 2; is_strat = true; }
                else if (std.ascii.eqlIgnoreCase(kw, "to-zero")) { strategy = 3; is_strat = true; }
                if (is_strat) {
                    _.pos = k_end;
                    _.skipWs();
                    if (_.pos < _.src.len && _.src[_.pos] == ',') {
                        _.pos += 1;
                    } else {
                        _.pos = saved_pos;
                    }
                }
            }
            const a_opt = _.parseExpr();
            if (a_opt == null) return null;
            const a = a_opt.?;
            let b: f64 = 1.0;
            _.skipWs();
            if (_.pos < _.src.len && _.src[_.pos] == ',') {
                _.pos += 1;
                const b_opt = _.parseExpr();
                if (b_opt == null) return null;
                b = b_opt.?;
            }
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            if (b == 0.0) return null;
            const q = a / b;
            if (strategy == 1) return @ceil(q) * b;
            if (strategy == 2) return @floor(q) * b;
            if (strategy == 3) return @trunc(q) * b;
            return @round(q) * b;
        }
        let args: [16]f64 = std.mem.zeroes([16]f64);
        let argc: usize = 0;
        while (true) {
            if (argc >= 16) return null;
            const arg_opt = _.parseExpr();
            if (arg_opt == null) return null;
            args[argc] = arg_opt.?;
            argc += 1;
            _.skipWs();
            if (_.pos >= _.src.len) return null;
            if (_.src[_.pos] == ',') {
                _.pos += 1;
                continue;
            }
            if (_.src[_.pos] == ')') {
                _.pos += 1;
                break;
            }
            return null;
        }
        if (argc == 0) return null;
        if (std.ascii.eqlIgnoreCase(name, "min")) {
            let best = args[0];
            if (std.math.isNan(best)) return std.math.nan(f64);
            let idx: usize = 1;
            while (idx < argc) : (idx += 1) {
                if (std.math.isNan(args[idx])) return std.math.nan(f64);
                if (args[idx] < best) best = args[idx];
            }
            return best;
        }
        if (std.ascii.eqlIgnoreCase(name, "max")) {
            let best = args[0];
            if (std.math.isNan(best)) return std.math.nan(f64);
            let idx: usize = 1;
            while (idx < argc) : (idx += 1) {
                if (std.math.isNan(args[idx])) return std.math.nan(f64);
                if (args[idx] > best) best = args[idx];
            }
            return best;
        }
        if (std.ascii.eqlIgnoreCase(name, "clamp")) {
            if (argc != 3) return null;
            if (std.math.isNan(args[0]) || std.math.isNan(args[1]) || std.math.isNan(args[2])) {
                return std.math.nan(f64);
            }
            let cv = args[1];
            if (cv > args[2]) cv = args[2];
            if (cv < args[0]) cv = args[0];
            return cv;
        }
        if (std.ascii.eqlIgnoreCase(name, "hypot")) {
            let sum_sq: f64 = 0.0;
            let idx: usize = 0;
            while (idx < argc) : (idx += 1) {
                if (std.math.isNan(args[idx])) return std.math.nan(f64);
                sum_sq += args[idx] * args[idx];
            }
            return std.math.sqrt(sum_sq);
        }
        if (std.ascii.eqlIgnoreCase(name, "sqrt")) {
            if (argc != 1) return null;
            if (args[0] < 0.0 || std.math.isNan(args[0])) return std.math.nan(f64);
            return std.math.sqrt(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "pow")) {
            if (argc != 2) return null;
            return std.math.pow(f64, args[0], args[1]);
        }
        if (std.ascii.eqlIgnoreCase(name, "abs")) {
            if (argc != 1) return null;
            const v0 = args[0];
            if (std.math.isNan(v0)) return std.math.nan(f64);
            return if (v0 < 0.0) (0.0 - v0) else v0;
        }
        if (std.ascii.eqlIgnoreCase(name, "sign")) {
            if (argc != 1) return null;
            if (std.math.isNan(args[0])) return std.math.nan(f64);
            if (args[0] > 0.0) return 1.0;
            if (args[0] < 0.0) return -1.0;
            return args[0];
        }
        if (std.ascii.eqlIgnoreCase(name, "mod")) {
            if (argc != 2) return null;
            if (args[1] == 0.0 || std.math.isNan(args[0]) || std.math.isNan(args[1])) return std.math.nan(f64);
            return args[0] - @floor(args[0] / args[1]) * args[1];
        }
        if (std.ascii.eqlIgnoreCase(name, "rem")) {
            if (argc != 2) return null;
            if (args[1] == 0.0 || std.math.isNan(args[0]) || std.math.isNan(args[1])) return std.math.nan(f64);
            return args[0] - @trunc(args[0] / args[1]) * args[1];
        }
        if (std.ascii.eqlIgnoreCase(name, "exp")) {
            if (argc != 1) return null;
            return @exp(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "log")) {
            if (argc == 1) {
                if (std.math.isNan(args[0]) || args[0] < 0.0) return std.math.nan(f64);
                if (args[0] == 0.0) return 0.0 - std.math.inf(f64);
                return @log(args[0]);
            }
            if (argc == 2) {
                if (std.math.isNan(args[0]) || std.math.isNan(args[1]) || args[0] < 0.0 || args[1] < 0.0 || args[1] == 1.0) return std.math.nan(f64);
                if (args[0] == 0.0) return 0.0 - std.math.inf(f64);
                if (args[1] == 0.0) return 0.0;
                return @log(args[0]) / @log(args[1]);
            }
            return null;
        }
        if (std.ascii.eqlIgnoreCase(name, "sin")) {
            if (argc != 1) return null;
            return @sin(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "cos")) {
            if (argc != 1) return null;
            return @cos(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "tan")) {
            if (argc != 1) return null;
            return @tan(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "asin")) {
            if (argc != 1) return null;
            return std.math.asin(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "acos")) {
            if (argc != 1) return null;
            return std.math.acos(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "atan")) {
            if (argc != 1) return null;
            return std.math.atan(args[0]);
        }
        if (std.ascii.eqlIgnoreCase(name, "atan2")) {
            if (argc != 2) return null;
            return std.math.atan2(args[0], args[1]);
        }
        return null;
    }

    fn parseNumberAndUnit(*_): f64? {
        const start = _.pos;
        let has_digit = false;
        while (_.pos < _.src.len && _.src[_.pos] >= '0' && _.src[_.pos] <= '9') : (_.pos += 1) {
            has_digit = true;
        }
        if (_.pos < _.src.len && _.src[_.pos] == '.') {
            if (_.pos + 1 < _.src.len && _.src[_.pos + 1] >= '0' && _.src[_.pos + 1] <= '9') {
                _.pos += 1;
                while (_.pos < _.src.len && _.src[_.pos] >= '0' && _.src[_.pos] <= '9') : (_.pos += 1) {
                    has_digit = true;
                }
            }
        }
        if (!has_digit) return null;
        if (_.pos < _.src.len && (_.src[_.pos] == 'e' || _.src[_.pos] == 'E')) {
            let exp_p = _.pos + 1;
            if (exp_p < _.src.len && (_.src[exp_p] == '+' || _.src[exp_p] == '-')) exp_p += 1;
            if (exp_p < _.src.len && _.src[exp_p] >= '0' && _.src[exp_p] <= '9') {
                _.pos = exp_p;
                while (_.pos < _.src.len && _.src[_.pos] >= '0' && _.src[_.pos] <= '9') : (_.pos += 1) {}
            }
        }
        const num_str = _.src[start.._.pos];
        const num = std.fmt.parseFloat(f64, num_str) catch return null;

        const unit_start = _.pos;
        if (_.pos < _.src.len && _.src[_.pos] == '%') {
            _.pos += 1;
            return (num / 100.0) * @as(f64, _.parent_px);
        }
        while (_.pos < _.src.len && std.ascii.isAlphabetic(_.src[_.pos])) : (_.pos += 1) {}
        const unit = _.src[unit_start.._.pos];
        if (unit.len == 0) return num;
        if (std.ascii.eqlIgnoreCase(unit, "px")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "em")) return num * @as(f64, _.element_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "rem")) return num * @as(f64, _.root_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "ch") || std.ascii.eqlIgnoreCase(unit, "ex")) return num * @as(f64, _.element_font_px) * 0.5;
        if (std.ascii.eqlIgnoreCase(unit, "rch") || std.ascii.eqlIgnoreCase(unit, "rex")) return num * @as(f64, _.root_font_px) * 0.5;
        if (std.ascii.eqlIgnoreCase(unit, "cap")) return num * @as(f64, _.element_font_px) * 0.8;
        if (std.ascii.eqlIgnoreCase(unit, "rcap")) return num * @as(f64, _.root_font_px) * 0.8;
        if (std.ascii.eqlIgnoreCase(unit, "ic")) return num * @as(f64, _.element_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "ric")) return num * @as(f64, _.root_font_px);
        if (std.ascii.eqlIgnoreCase(unit, "lh")) {
            const lh_base = if (cascadeCurrentLhPx() > 0.0) @as(f64, cascadeCurrentLhPx()) else (@round(@as(f64, _.element_font_px) * (17.0 / 16.0)) + @round(@as(f64, _.element_font_px) * (5.0 / 16.0)));
            return num * lh_base;
        }
        if (std.ascii.eqlIgnoreCase(unit, "rlh")) return num * @as(f64, cascadeRootLhPx());
        if (std.ascii.eqlIgnoreCase(unit, "in")) return num * 96.0;
        if (std.ascii.eqlIgnoreCase(unit, "cm")) return num * (96.0 / 2.54);
        if (std.ascii.eqlIgnoreCase(unit, "mm")) return num * (96.0 / 25.4);
        if (std.ascii.eqlIgnoreCase(unit, "q")) return num * (96.0 / 101.6);
        if (std.ascii.eqlIgnoreCase(unit, "pt")) return num * (96.0 / 72.0);
        if (std.ascii.eqlIgnoreCase(unit, "pc")) return num * 16.0;
        if (std.ascii.eqlIgnoreCase(unit, "deg")) return num * (3.14159265358979323846 / 180.0);
        if (std.ascii.eqlIgnoreCase(unit, "rad")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "grad")) return num * (3.14159265358979323846 / 200.0);
        if (std.ascii.eqlIgnoreCase(unit, "turn")) return num * (2.0 * 3.14159265358979323846);
        if (std.ascii.eqlIgnoreCase(unit, "s")) return num * 1000.0;
        if (std.ascii.eqlIgnoreCase(unit, "ms")) return num;
        const full_tok = _.src[start.._.pos];
        if (vp_val := parseViewportLength(full_tok)) {
            return resolveViewportUnitPx(vp_val.value, vp_val.kind, _.viewport_w, _.viewport_h, _.is_vertical);
        }
        if (len_val := CssLength.parse(full_tok)) {
            return len_val.toPx(@as(f64, _.root_font_px), @as(f64, _.viewport_w), @as(f64, _.viewport_h));
        }
        return null;
    }
}


pub fn cssFontIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\x0c';
}

pub fn cssFontHexDigit(c: u8): u32? {
    if (c >= '0' && c <= '9') return @as(u32, c - '0');
    if (c >= 'a' && c <= 'f') return @as(u32, c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return @as(u32, c - 'A' + 10);
    return null;
}

pub fn parseCssFontFeatureSettings(raw: []const u8): ParsedFontFeatures? {
    const s = std.mem.trim(u8, raw, " \t\r\n\x0c");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "normal")) {
        return ParsedFontFeatures{};
    }
    let out = ParsedFontFeatures{};
    let i: usize = 0;
    const max_u32: u64 = 4294967295;
    while (true) {
        while (i < s.len && cssFontIsWs(s[i])) : (i += 1) {}
        if (i >= s.len) return null;
        const q = s[i];
        if (q != '"' && q != '\'') return null;
        i += 1;

        let tag: [4]u8 = [0; 4];
        let tag_len: usize = 0;
        let closed = false;
        while (i < s.len) {
            const c = s[i];
            if (c == q) {
                i += 1;
                closed = true;
                break;
            }
            if (c == '\n' || c == '\r' || c == '\x0c') return null;
            let ch_byte: u8 = 0;
            if (c == '\\') {
                i += 1;
                if (i >= s.len) return null;
                if (s[i] == '\n' || s[i] == '\x0c') {
                    i += 1;
                    continue;
                }
                if (s[i] == '\r') {
                    i += 1;
                    if (i < s.len && s[i] == '\n') i += 1;
                    continue;
                }
                if (hd0 := cssFontHexDigit(s[i])) {
                    let cp: u32 = hd0;
                    i += 1;
                    let hex_cnt: usize = 1;
                    while (i < s.len && hex_cnt < 6) : (hex_cnt += 1) {
                        if (hd := cssFontHexDigit(s[i])) {
                            cp = (cp << 4) | hd;
                            i += 1;
                        } else {
                            break;
                        }
                    }
                    if (i < s.len && cssFontIsWs(s[i])) {
                        const ws = s[i];
                        i += 1;
                        if (ws == '\r' && i < s.len && s[i] == '\n') i += 1;
                    }
                    if (cp < 0x20 || cp > 0x7E) return null;
                    ch_byte = @intCast(cp);
                } else {
                    const lit = s[i];
                    i += 1;
                    if (lit < 0x20 || lit > 0x7E) return null;
                    ch_byte = lit;
                }
            } else {
                if (c < 0x20 || c > 0x7E) return null;
                ch_byte = c;
                i += 1;
            }
            if (tag_len >= 4) return null;
            tag[tag_len] = ch_byte;
            tag_len += 1;
        }
        if (!closed || tag_len != 4) return null;

        while (i < s.len && cssFontIsWs(s[i])) : (i += 1) {}

        let feat_val: u32 = 1;
        if (i < s.len && s[i] != ',') {
            const tok_start = i;
            while (i < s.len && !cssFontIsWs(s[i]) && s[i] != ',') : (i += 1) {}
            const val_tok = s[tok_start..i];
            if (val_tok.len == 0) return null;
            if (std.ascii.eqlIgnoreCase(val_tok, "on")) {
                feat_val = 1;
            } else if (std.ascii.eqlIgnoreCase(val_tok, "off")) {
                feat_val = 0;
            } else {
                let di: usize = 0;
                if (val_tok[0] == '+') {
                    di = 1;
                    if (di >= val_tok.len) return null;
                }
                let acc: u64 = 0;
                while (di < val_tok.len) : (di += 1) {
                    const dc = val_tok[di];
                    if (dc < '0' || dc > '9') return null;
                    acc = acc * 10 + @as(u64, dc - '0');
                    if (acc > max_u32) {
                        acc = max_u32;
                    }
                }
                feat_val = @intCast(acc);
            }
            while (i < s.len && cssFontIsWs(s[i])) : (i += 1) {}
        }

        let existing_idx: usize = 16;
        let fi: usize = 0;
        while (fi < @as(usize, out.count)) : (fi += 1) {
            if (out.items[fi].tag[0] == tag[0] &&
                out.items[fi].tag[1] == tag[1] &&
                out.items[fi].tag[2] == tag[2] &&
                out.items[fi].tag[3] == tag[3])
            {
                existing_idx = fi;
                break;
            }
        }
        if (existing_idx < 16) {
            out.items[existing_idx].value = feat_val;
        } else if (out.count < 16) {
            out.items[@as(usize, out.count)] = CssFontFeature{ tag: tag, value: feat_val };
            out.count += 1;
        }

        if (i >= s.len) break;
        if (s[i] != ',') return null;
        i += 1;
    }
    return out;
}

pub fn cssIsFontVariantOtherToken(tok: []const u8): bool {
    if (std.ascii.eqlIgnoreCase(tok, "common-ligatures") ||
        std.ascii.eqlIgnoreCase(tok, "no-common-ligatures") ||
        std.ascii.eqlIgnoreCase(tok, "discretionary-ligatures") ||
        std.ascii.eqlIgnoreCase(tok, "no-discretionary-ligatures") ||
        std.ascii.eqlIgnoreCase(tok, "historical-ligatures") ||
        std.ascii.eqlIgnoreCase(tok, "no-historical-ligatures") ||
        std.ascii.eqlIgnoreCase(tok, "contextual") ||
        std.ascii.eqlIgnoreCase(tok, "no-contextual") ||
        std.ascii.eqlIgnoreCase(tok, "sub") ||
        std.ascii.eqlIgnoreCase(tok, "super") ||
        std.ascii.eqlIgnoreCase(tok, "lining-nums") ||
        std.ascii.eqlIgnoreCase(tok, "oldstyle-nums") ||
        std.ascii.eqlIgnoreCase(tok, "proportional-nums") ||
        std.ascii.eqlIgnoreCase(tok, "tabular-nums") ||
        std.ascii.eqlIgnoreCase(tok, "diagonal-fractions") ||
        std.ascii.eqlIgnoreCase(tok, "stacked-fractions") ||
        std.ascii.eqlIgnoreCase(tok, "ordinal") ||
        std.ascii.eqlIgnoreCase(tok, "slashed-zero") ||
        std.ascii.eqlIgnoreCase(tok, "historical-forms") ||
        std.ascii.eqlIgnoreCase(tok, "jis78") ||
        std.ascii.eqlIgnoreCase(tok, "jis83") ||
        std.ascii.eqlIgnoreCase(tok, "jis90") ||
        std.ascii.eqlIgnoreCase(tok, "jis04") ||
        std.ascii.eqlIgnoreCase(tok, "simplified") ||
        std.ascii.eqlIgnoreCase(tok, "traditional") ||
        std.ascii.eqlIgnoreCase(tok, "full-width") ||
        std.ascii.eqlIgnoreCase(tok, "proportional-width") ||
        std.ascii.eqlIgnoreCase(tok, "ruby") ||
        std.ascii.eqlIgnoreCase(tok, "text") ||
        std.ascii.eqlIgnoreCase(tok, "emoji") ||
        std.ascii.eqlIgnoreCase(tok, "unicode"))
    {
        return true;
    }
    if (tok.len >= 3 && tok[tok.len - 1] == ')') {
        if (lp := std.mem.indexOfScalar(u8, tok, '(')) {
            const fn_name = tok[0..lp];
            const inner = std.mem.trim(u8, tok[lp + 1 .. tok.len - 1], " \t\r\n\x0c");
            if (inner.len > 0 && (
                std.ascii.eqlIgnoreCase(fn_name, "stylistic") ||
                std.ascii.eqlIgnoreCase(fn_name, "styleset") ||
                std.ascii.eqlIgnoreCase(fn_name, "character-variant") ||
                std.ascii.eqlIgnoreCase(fn_name, "swash") ||
                std.ascii.eqlIgnoreCase(fn_name, "ornaments") ||
                std.ascii.eqlIgnoreCase(fn_name, "annotation")))
            {
                return true;
            }
        }
    }
    return false;
}

pub fn parseCssFontVariantShorthandCaps(raw: []const u8): CssFontVariantCaps? {
    const s = std.mem.trim(u8, raw, " \t\r\n\x0c");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "normal") || std.ascii.eqlIgnoreCase(s, "none")) {
        return CssFontVariantCaps.Normal;
    }
    let caps: CssFontVariantCaps = CssFontVariantCaps.Normal;
    let saw_caps = false;
    let tok_count: usize = 0;
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && cssFontIsWs(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        let depth: i32 = 0;
        while (i < s.len) : (i += 1) {
            const c = s[i];
            if (c == '(') {
                depth += 1;
            } else if (c == ')') {
                if (depth == 0) return null;
                depth -= 1;
            } else if (depth == 0 && cssFontIsWs(c)) {
                break;
            }
        }
        if (depth != 0) return null;
        const tok = s[start..i];
        tok_count += 1;
        if (std.ascii.eqlIgnoreCase(tok, "normal") || std.ascii.eqlIgnoreCase(tok, "none")) {
            return null;
        }
        if (parsed_caps := CssFontVariantCaps.parse(tok)) {
            if (saw_caps) return null;
            caps = parsed_caps;
            saw_caps = true;
        } else if (!cssIsFontVariantOtherToken(tok)) {
            return null;
        }
    }
    if (tok_count == 0) return null;
    return caps;
}


pub fn resolveRawBorderWidth(raw: f32, unit: u8, font_size_px: f32): f32 {
    if (!std.math.isFinite(raw) || raw <= 0.0) return 0.0;
    if (unit == 1) return raw * font_size_px;
    if (unit == 2) return raw * font_size_px * 0.5;
    if (unit == 3) return raw * font_size_px * 0.5;
    return raw;
}

pub fn parseBorderStyleKeyword(tok: []const u8): u8? {
    if (std.ascii.eqlIgnoreCase(tok, "none")) return 0;
    if (std.ascii.eqlIgnoreCase(tok, "hidden")) return 2;
    if (std.ascii.eqlIgnoreCase(tok, "solid") ||
        std.ascii.eqlIgnoreCase(tok, "dashed") ||
        std.ascii.eqlIgnoreCase(tok, "dotted") ||
        std.ascii.eqlIgnoreCase(tok, "double") ||
        std.ascii.eqlIgnoreCase(tok, "groove") ||
        std.ascii.eqlIgnoreCase(tok, "ridge") ||
        std.ascii.eqlIgnoreCase(tok, "inset") ||
        std.ascii.eqlIgnoreCase(tok, "outset"))
    {
        return 1;
    }
    return null;
}

pub fn parseSingleBorderWidth(tok: []const u8, root_font_px: f32): ParsedBorderWidth? {
    if (std.ascii.eqlIgnoreCase(tok, "thin")) return ParsedBorderWidth { value: 1.0, unit: 0 };
    if (std.ascii.eqlIgnoreCase(tok, "medium")) return ParsedBorderWidth { value: 3.0, unit: 0 };
    if (std.ascii.eqlIgnoreCase(tok, "thick")) return ParsedBorderWidth { value: 5.0, unit: 0 };
    if (len_v := CssLength.parse(tok)) {
        if (!std.math.isFinite(len_v.value) || len_v.value < 0.0) return null;
        if (len_v.unit == CssUnit.Percent) return null;
        if (len_v.unit == CssUnit.Unitless && len_v.value != 0.0) return null;
        if (len_v.unit == CssUnit.Em) return ParsedBorderWidth { value: @floatCast(len_v.value), unit: 1 };
        if (len_v.unit == CssUnit.Ex) return ParsedBorderWidth { value: @floatCast(len_v.value), unit: 2 };
        if (len_v.unit == CssUnit.Ch) return ParsedBorderWidth { value: @floatCast(len_v.value), unit: 3 };
        const px: f32 = @floatCast(len_v.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
        if (!std.math.isFinite(px) || px < 0.0) return null;
        return ParsedBorderWidth { value: px, unit: 0 };
    }
    if (vp := parseViewportLength(tok)) {
        const px: f32 = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), false));
        if (!std.math.isFinite(px) || px < 0.0) return null;
        return ParsedBorderWidth { value: px, unit: 0 };
    }
    return null;
}

pub fn parseBorderShorthand(val_str: []const u8, root_font_px: f32): ParsedBorderShorthand? {
    let out = ParsedBorderShorthand {};
    let saw_width = false;
    let saw_style = false;
    let saw_color = false;
    let tok_cnt: usize = 0;

    if (ld := parseLightDarkPairFromShorthand(val_str)) {
        out.has_light_dark = true;
        out.light_color = ld.light;
        out.dark_color = ld.dark;
        saw_color = true;
    }

    let pos: usize = 0;
    while (tok := nextCssValueToken(val_str, &pos)) {
        tok_cnt += 1;
        if (std.ascii.startsWithIgnoreCase(tok, "light-dark(")) {
            continue;
        }
        if (st := parseBorderStyleKeyword(tok)) {
            if (saw_style) return null;
            out.style = st;
            saw_style = true;
            continue;
        }
        if (bw := parseSingleBorderWidth(tok, root_font_px)) {
            if (saw_width) return null;
            out.width = bw;
            saw_width = true;
            continue;
        }
        if (c := CssColor.parse(tok)) {
            if (saw_color) return null;
            out.has_color = true;
            out.color = c;
            saw_color = true;
            continue;
        }
        // Invalid token (e.g. negative border width like -1px or unknown ident) invalidates shorthand
        return null;
    }
    if (tok_cnt == 0) return null;
    return out;
}

pub struct TimeCalcParser {
    src: []const u8;
    p: usize;
    fn skip(*_) {
        while (_.p < _.src.len && (_.src[_.p] == ' ' || _.src[_.p] == '\t' || _.src[_.p] == '\r' || _.src[_.p] == '\n')) : (_.p += 1) {}
    }
    fn parseE(*_): f32? {
        let l = _.parseT() ?? return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '+' && _.src[_.p] != '-')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseT() ?? return null;
            l = if (op == '+') l + r else l - r;
        }
        return l;
    }
    fn parseT(*_): f32? {
        let l = _.parseF() ?? return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF() ?? return null;
            if (op == '/') {
                if (r == 0.0) return null;
                l = l / r;
            } else {
                l = l * r;
            }
        }
        return l;
    }
    fn parseF(*_): f32? {
        _.skip();
        if (_.p >= _.src.len) return null;
        if (_.src[_.p] == '+') { _.p += 1; return _.parseF(); }
        if (_.src[_.p] == '-') {
            _.p += 1;
            const v = _.parseF() ?? return null;
            return -v;
        }
        if (_.src[_.p] == '(') {
            _.p += 1;
            const v = _.parseE() ?? return null;
            _.skip();
            if (_.p >= _.src.len || _.src[_.p] != ')') return null;
            _.p += 1;
            return v;
        }
        const start = _.p;
        let has_digit = false;
        while (_.p < _.src.len && _.src[_.p] >= '0' && _.src[_.p] <= '9') : (_.p += 1) { has_digit = true; }
        if (_.p < _.src.len && _.src[_.p] == '.') {
            _.p += 1;
            while (_.p < _.src.len && _.src[_.p] >= '0' && _.src[_.p] <= '9') : (_.p += 1) { has_digit = true; }
        }
        if (!has_digit) return null;
        let val = std.fmt.parseFloat(f32, _.src[start.._.p]) catch return null;
        if (_.p + 2 <= _.src.len && std.ascii.eqlIgnoreCase(_.src[_.p .. _.p + 2], "ms")) {
            _.p += 2;
            val = val / 1000.0;
        } else if (_.p < _.src.len && (_.src[_.p] == 's' || _.src[_.p] == 'S')) {
            _.p += 1;
        }
        return val;
    }
}

pub fn parseCssTimeSeconds(raw: []const u8): f32? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (std.mem.eql(u8, s, "0")) return 0.0;
    if (s.len >= 6 && std.ascii.startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        const inner = std.mem.trim(u8, s[5 .. s.len - 1], " \t\r\n");
        let parser = TimeCalcParser{ src: inner, p: 0 };
        const v = parser.parseE() ?? return null;
        parser.skip();
        if (parser.p != inner.len || !std.math.isFinite(v)) return null;
        return v;
    }
    if (s.len >= 2 && std.ascii.endsWithIgnoreCase(s, "ms")) {
        const num_str = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_str) catch null) {
            return v / 1000.0;
        }
        return null;
    }
    if (s.len >= 1 && (s[s.len - 1] == 's' || s[s.len - 1] == 'S')) {
        const num_str = std.mem.trim(u8, s[0 .. s.len - 1], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_str) catch null) {
            return v;
        }
        return null;
    }
    return null;
}

pub fn isAnimationKeywordOrNumber(tok: []const u8): bool {
    if (tok.len == 0) return true;
    if (std.ascii.eqlIgnoreCase(tok, "ease") ||
        std.ascii.eqlIgnoreCase(tok, "linear") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in") ||
        std.ascii.eqlIgnoreCase(tok, "ease-out") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in-out") ||
        std.ascii.eqlIgnoreCase(tok, "step-start") ||
        std.ascii.eqlIgnoreCase(tok, "step-end") ||
        std.ascii.eqlIgnoreCase(tok, "normal") ||
        std.ascii.eqlIgnoreCase(tok, "reverse") ||
        std.ascii.eqlIgnoreCase(tok, "alternate") ||
        std.ascii.eqlIgnoreCase(tok, "alternate-reverse") ||
        std.ascii.eqlIgnoreCase(tok, "forwards") ||
        std.ascii.eqlIgnoreCase(tok, "backwards") ||
        std.ascii.eqlIgnoreCase(tok, "both") ||
        std.ascii.eqlIgnoreCase(tok, "running") ||
        std.ascii.eqlIgnoreCase(tok, "paused") ||
        std.ascii.eqlIgnoreCase(tok, "infinite") ||
        std.ascii.eqlIgnoreCase(tok, "none") ||
        std.ascii.startsWithIgnoreCase(tok, "cubic-bezier(") ||
        std.ascii.startsWithIgnoreCase(tok, "steps("))
    {
        return true;
    }
    if ((std.fmt.parseFloat(f32, tok) catch null) != null) return true;
    return false;
}

pub fn isAnimationTimingFuncToken(tok: []const u8): bool {
    if (tok.len == 0) return false;
    return std.ascii.eqlIgnoreCase(tok, "ease") ||
        std.ascii.eqlIgnoreCase(tok, "linear") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in") ||
        std.ascii.eqlIgnoreCase(tok, "ease-out") ||
        std.ascii.eqlIgnoreCase(tok, "ease-in-out") ||
        std.ascii.eqlIgnoreCase(tok, "step-start") ||
        std.ascii.eqlIgnoreCase(tok, "step-end") ||
        std.ascii.startsWithIgnoreCase(tok, "cubic-bezier(") ||
        std.ascii.startsWithIgnoreCase(tok, "steps(");
}

pub fn decomposeLpaPxAndPct(
    lpa: LengthPercentageOrAuto,
    elem_font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
    is_vertical: bool,
    out_px: *f32,
    out_pct: *f32,
) {
    if (lpa.has_anim_mix) {
        out_px.* = lpa.anim_px;
        out_pct.* = lpa.anim_pct;
        return;
    }
    if (!lpa.is_calc && lpa.vp_unit == ViewportUnitKind.None && lpa.length.unit == CssUnit.Percent) {
        out_px.* = 0.0;
        out_pct.* = @floatCast(lpa.length.value);
        return;
    }
    if (lpa.is_calc) {
        const p0 = lpa.resolvePxWithWritingMode(0.0, elem_font_px, root_font_px, vw, vh, is_vertical);
        const p100 = lpa.resolvePxWithWritingMode(100.0, elem_font_px, root_font_px, vw, vh, is_vertical);
        out_px.* = p0;
        out_pct.* = p100 - p0;
        return;
    }
    out_px.* = lpa.resolvePxWithWritingMode(0.0, elem_font_px, root_font_px, vw, vh, is_vertical);
    out_pct.* = 0.0;
}

pub fn interpolateLpa(
    a: LengthPercentageOrAuto,
    b: LengthPercentageOrAuto,
    t: f32,
    elem_font_px: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
    is_vertical: bool,
): LengthPercentageOrAuto {
    if (a.is_auto || a.is_none || a.isIntrinsic() || b.is_auto || b.is_none || b.isIntrinsic()) {
        return if (t < 0.5) a else b;
    }
    let a_px: f32 = 0.0;
    let a_pct: f32 = 0.0;
    let b_px: f32 = 0.0;
    let b_pct: f32 = 0.0;
    decomposeLpaPxAndPct(a, elem_font_px, root_font_px, vw, vh, is_vertical, &a_px, &a_pct);
    decomposeLpaPxAndPct(b, elem_font_px, root_font_px, vw, vh, is_vertical, &b_px, &b_pct);
    const out_px = a_px * (1.0 - t) + b_px * t;
    const out_pct = a_pct * (1.0 - t) + b_pct * t;
    if (out_pct == 0.0) {
        return LengthPercentageOrAuto.px(out_px);
    }
    if (out_px == 0.0) {
        return LengthPercentageOrAuto {
            is_auto: false,
            length: CssLength { value: @as(f64, out_pct), unit: CssUnit.Percent },
        };
    }
    return LengthPercentageOrAuto {
        is_auto: false,
        has_anim_mix: true,
        anim_px: out_px,
        anim_pct: out_pct,
    };
}


pub struct CalcLinearPxPct {
    px: f32 = 0.0;
    pct_ratio: f32 = 0.0;
}

pub fn evalCalcLinearPxPct(expr: []const u8, font_size_px: f32, root_font_px: f32): CalcLinearPxPct? {
    const s = std.mem.trim(u8, expr, " \t\r\n");
    if (s.len < 6) return null;
    if (!std.ascii.startsWithIgnoreCase(s, "calc(") &&
        !std.ascii.startsWithIgnoreCase(s, "min(") &&
        !std.ascii.startsWithIgnoreCase(s, "max(") &&
        !std.ascii.startsWithIgnoreCase(s, "clamp("))
    {
        return null;
    }
    const v0 = LengthPercentageOrAuto.evalCalcPx(s, 0.0, font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH()) ?? return null;
    const v100 = LengthPercentageOrAuto.evalCalcPx(s, 100.0, font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH()) ?? return null;
    if (std.math.isNan(v0) || std.math.isInf(v0) || std.math.isNan(v100) || std.math.isInf(v100)) {
        return null;
    }
    const px_f: f32 = @floatCast(v0);
    const pct_f: f32 = @floatCast((v100 - v0) / 100.0);
    return CalcLinearPxPct { px: px_f, pct_ratio: pct_f };
}

pub struct ObjectPos {
    x_pct: f32 = 0.5;
    x_px: f32 = 0.0;
    y_pct: f32 = 0.5;
    y_px: f32 = 0.0;

    static fn parseOffsetPxOrPct(tok: []const u8, font_size_px: f32): (struct { is_pct: bool, val: f32 })? {
        const s = std.mem.trim(u8, tok, " \t\r\n");
        if (s.len == 0) return null;
        if (s[s.len - 1] == '%') {
            const v = std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch return null;
            return .{ is_pct: true, val: v / 100.0 };
        }
        if (s.len >= 3) {
            const unit3 = s[s.len - 3 ..];
            if (std.ascii.eqlIgnoreCase(unit3, "rem")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 3]) catch return null;
                return .{ is_pct: false, val: v * 16.0 };
            }
        }
        if (s.len >= 2) {
            const unit2 = s[s.len - 2 ..];
            if (std.ascii.eqlIgnoreCase(unit2, "px")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "pt")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * (96.0 / 72.0) };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "pc")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * 16.0 };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "in")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * 96.0 };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "cm")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * (96.0 / 2.54) };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "mm")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * (96.0 / 25.4) };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "em")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * font_size_px };
            }
            if (std.ascii.eqlIgnoreCase(unit2, "ex") || std.ascii.eqlIgnoreCase(unit2, "ch")) {
                const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
                return .{ is_pct: false, val: v * font_size_px * 0.5 };
            }
        }
        if (s.len >= 2 && (s[s.len - 1] == 'q' || s[s.len - 1] == 'Q')) {
            const v = std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch return null;
            return .{ is_pct: false, val: v * (96.0 / 101.6) };
        }
        if (v := std.fmt.parseFloat(f32, s) catch null) {
            if (v == 0.0) {
                return .{ is_pct: false, val: 0.0 };
            }
        }
        return null;
    }

    static fn parseOffsetPxAndPct(tok: []const u8, font_size_px: f32): CalcLinearPxPct? {
        if (c := evalCalcLinearPxPct(tok, font_size_px, 16.0)) {
            return c;
        }
        if (p := ObjectPos.parseOffsetPxOrPct(tok, font_size_px)) {
            if (p.is_pct) {
                return CalcLinearPxPct { px: 0.0, pct_ratio: p.val };
            }
            return CalcLinearPxPct { px: p.val, pct_ratio: 0.0 };
        }
        return null;
    }

    static fn parse(raw: []const u8, default_pct: f32): ObjectPos {
        return ObjectPos.parseWithFont(raw, default_pct, 16.0);
    }

    static fn parseWithFont(raw: []const u8, default_pct: f32, font_size_px: f32): ObjectPos {
        let res = ObjectPos { x_pct: default_pct, x_px: 0.0, y_pct: default_pct, y_px: 0.0 };
        let toks: [4][]const u8 = ["", "", "", ""];
        let count: usize = 0;
        let tok_pos: usize = 0;
        while (t := nextCssValueToken(raw, &tok_pos)) {
            if (count < 4) {
                toks[count] = t;
                count += 1;
            }
        }
        if (count == 0) return res;
        // 1-token case
        if (count == 1) {
            const t = toks[0];
            if (std.ascii.eqlIgnoreCase(t, "center")) { res.x_pct = 0.5; res.y_pct = 0.5; }
            else if (std.ascii.eqlIgnoreCase(t, "left")) { res.x_pct = 0.0; res.y_pct = 0.5; }
            else if (std.ascii.eqlIgnoreCase(t, "right")) { res.x_pct = 1.0; res.y_pct = 0.5; }
            else if (std.ascii.eqlIgnoreCase(t, "top")) { res.x_pct = 0.5; res.y_pct = 0.0; }
            else if (std.ascii.eqlIgnoreCase(t, "bottom")) { res.x_pct = 0.5; res.y_pct = 1.0; }
            else if (p := ObjectPos.parseOffsetPxAndPct(t, font_size_px)) {
                res.x_pct = p.pct_ratio;
                res.x_px = p.px;
                res.y_pct = 0.5;
                res.y_px = 0.0;
            }
            return res;
        }
        // Parse 2..4 tokens with optional edge keywords (left/right/top/bottom/center).
        // Per CSS Values / Backgrounds, `<edge-keyword> <length-percentage>` offset pairs only
        // apply in 3-value and 4-value syntax (`count >= 3`); in 2-value syntax (`left 100%`),
        // the second token is the vertical axis value.
        let has_x = false;
        let has_y = false;
        let center_on_x = false;
        let center_on_y = false;
        let i: usize = 0;
        while (i < count) : (i += 1) {
            const t = toks[i];
            if (std.ascii.eqlIgnoreCase(t, "left") || std.ascii.eqlIgnoreCase(t, "right")) {
                const is_right = std.ascii.eqlIgnoreCase(t, "right");
                let xp: f32 = if (is_right) 1.0 else 0.0;
                let xpx: f32 = 0.0;
                if (count >= 3 && i + 1 < count) {
                    if (off := ObjectPos.parseOffsetPxAndPct(toks[i + 1], font_size_px)) {
                        xp = if (is_right) (1.0 - off.pct_ratio) else off.pct_ratio;
                        xpx = if (is_right) (0.0 - off.px) else off.px;
                        i += 1;
                    }
                }
                if (has_x && center_on_x && !has_y) {
                    res.y_pct = 0.5; res.y_px = 0.0; has_y = true; center_on_x = false;
                }
                res.x_pct = xp; res.x_px = xpx; has_x = true; center_on_x = false;
            } else if (std.ascii.eqlIgnoreCase(t, "top") || std.ascii.eqlIgnoreCase(t, "bottom")) {
                const is_bot = std.ascii.eqlIgnoreCase(t, "bottom");
                let yp: f32 = if (is_bot) 1.0 else 0.0;
                let ypx: f32 = 0.0;
                if (count >= 3 && i + 1 < count) {
                    if (off := ObjectPos.parseOffsetPxAndPct(toks[i + 1], font_size_px)) {
                        yp = if (is_bot) (1.0 - off.pct_ratio) else off.pct_ratio;
                        ypx = if (is_bot) (0.0 - off.px) else off.px;
                        i += 1;
                    }
                }
                if (has_y && center_on_y && !has_x) {
                    res.x_pct = 0.5; res.x_px = 0.0; has_x = true; center_on_y = false;
                }
                res.y_pct = yp; res.y_px = ypx; has_y = true; center_on_y = false;
            } else if (std.ascii.eqlIgnoreCase(t, "center")) {
                if (!has_x && (i == 0 || has_y)) {
                    res.x_pct = 0.5; res.x_px = 0.0; has_x = true; center_on_x = true;
                } else {
                    res.y_pct = 0.5; res.y_px = 0.0; has_y = true; center_on_y = true;
                }
            } else if (off := ObjectPos.parseOffsetPxAndPct(t, font_size_px)) {
                if (!has_x) {
                    res.x_pct = off.pct_ratio;
                    res.x_px = off.px;
                    has_x = true;
                } else if (!has_y) {
                    res.y_pct = off.pct_ratio;
                    res.y_px = off.px;
                    has_y = true;
                }
            }
        }
        if (has_x && !has_y) { res.y_pct = 0.5; res.y_px = 0.0; }
        else if (has_y && !has_x) { res.x_pct = 0.5; res.x_px = 0.0; }
        return res;
    }
}


pub struct LightDarkPair {
    light: CssColor = CssColor.rgba(0, 0, 0, 0),
    dark: CssColor = CssColor.rgba(0, 0, 0, 0),
}

pub fn parseLightDarkPair(raw: []const u8): LightDarkPair? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 13) return null;
    if (!std.ascii.startsWithIgnoreCase(s, "light-dark(") || s[s.len - 1] != ')') return null;
    const inner = std.mem.trim(u8, s[11 .. s.len - 1], " \t\r\n");
    let depth: i32 = 0;
    let split_idx: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') {
            depth += 1;
        } else if (inner[i] == ')') {
            depth -= 1;
        } else if (inner[i] == ',' && depth == 0) {
            split_idx = i;
            break;
        }
    }
    if (si := split_idx) {
        const light_s = std.mem.trim(u8, inner[0..si], " \t\r\n");
        const dark_s = std.mem.trim(u8, inner[si + 1 ..], " \t\r\n");
        if (lc := CssColor.parse(light_s)) {
            if (dc := CssColor.parse(dark_s)) {
                return LightDarkPair{ light: lc, dark: dc };
            }
        }
    }
    return null;
}

pub fn parseSystemColorPair(raw: []const u8): LightDarkPair? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(s, "canvas")) {
        return LightDarkPair{ light: CssColor.rgb(255, 255, 255), dark: CssColor.rgb(18, 18, 18) };
    }
    if (std.ascii.eqlIgnoreCase(s, "canvastext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 0), dark: CssColor.rgb(255, 255, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "field")) {
        return LightDarkPair{ light: CssColor.rgb(255, 255, 255), dark: CssColor.rgb(59, 59, 59) };
    }
    if (std.ascii.eqlIgnoreCase(s, "fieldtext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 0), dark: CssColor.rgb(255, 255, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "buttonface")) {
        return LightDarkPair{ light: CssColor.rgb(240, 240, 240), dark: CssColor.rgb(107, 107, 107) };
    }
    if (std.ascii.eqlIgnoreCase(s, "buttontext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 0), dark: CssColor.rgb(255, 255, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "linktext")) {
        return LightDarkPair{ light: CssColor.rgb(0, 0, 238), dark: CssColor.rgb(158, 158, 255) };
    }
    if (std.ascii.eqlIgnoreCase(s, "visitedtext")) {
        return LightDarkPair{ light: CssColor.rgb(85, 26, 139), dark: CssColor.rgb(208, 173, 240) };
    }
    if (std.ascii.eqlIgnoreCase(s, "activetext")) {
        return LightDarkPair{ light: CssColor.rgb(255, 0, 0), dark: CssColor.rgb(255, 102, 102) };
    }
    if (std.ascii.eqlIgnoreCase(s, "graytext")) {
        return LightDarkPair{ light: CssColor.rgb(128, 128, 128), dark: CssColor.rgb(160, 160, 160) };
    }
    return null;
}

pub fn parseSystemOrLightDarkPair(raw: []const u8): LightDarkPair? {
    if (ld := parseLightDarkPair(raw)) return ld;
    return parseSystemColorPair(raw);
}

pub fn parseLightDarkPairFromShorthand(raw: []const u8): LightDarkPair? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (direct := parseSystemOrLightDarkPair(s)) return direct;
    let i: usize = 0;
    while (i + 11 <= s.len) : (i += 1) {
        if (std.ascii.startsWithIgnoreCase(s[i..], "light-dark(")) {
            let depth: i32 = 0;
            let j: usize = i + 10;
            while (j < s.len) : (j += 1) {
                if (s[j] == '(') {
                    depth += 1;
                } else if (s[j] == ')') {
                    depth -= 1;
                    if (depth == 0) {
                        if (ld := parseLightDarkPair(s[i .. j + 1])) return ld;
                        break;
                    }
                }
            }
        }
    }
    let pos: usize = 0;
    while (tok := nextCssValueToken(s, &pos)) {
        if (sc := parseSystemColorPair(tok)) return sc;
    }
    return null;
}


pub struct BoxQuad {
    top: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    right: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    bottom: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
    left: LengthPercentageOrAuto = LengthPercentageOrAuto.zeroPx();
}


pub fn parseMaskMode(val: []const u8): MaskMode? {
    let tv = std.mem.trim(u8, val, " \t\r\n");
    if (comma := std.mem.indexOfScalar(u8, tv, ',')) {
        tv = std.mem.trim(u8, tv[0..comma], " \t\r\n");
    }
    if (std.ascii.eqlIgnoreCase(tv, "luminance")) return MaskMode.Luminance;
    if (std.ascii.eqlIgnoreCase(tv, "alpha")) return MaskMode.Alpha;
    if (std.ascii.eqlIgnoreCase(tv, "match-source")) return MaskMode.MatchSource;
    return null;
}

pub fn parseMaskPosOffset(tok: []const u8): MaskPosOffset? {
    const t = std.mem.trim(u8, tok, " \t\r\n");
    if (t.len == 0) return null;
    if (t[t.len - 1] == '%') {
        const num = std.fmt.parseFloat(f32, t[0 .. t.len - 1]) catch return null;
        return MaskPosOffset{ is_percent: true, value: num };
    }
    if (std.ascii.endsWithIgnoreCase(t, "px")) {
        const num = std.fmt.parseFloat(f32, t[0 .. t.len - 2]) catch return null;
        return MaskPosOffset{ is_percent: false, value: num };
    }
    const num = std.fmt.parseFloat(f32, t) catch return null;
    if (num == 0.0) return MaskPosOffset{ is_percent: false, value: 0.0 };
    return null;
}

pub fn parseMaskPosition(val: []const u8): MaskPosPair {
    let tv = std.mem.trim(u8, val, " \t\r\n");
    if (comma := std.mem.indexOfScalar(u8, tv, ',')) {
        tv = std.mem.trim(u8, tv[0..comma], " \t\r\n");
    }
    let toks: [4][]const u8 = [""; 4];
    let n: usize = 0;
    let it = std.mem.tokenizeAny(u8, tv, " \t\r\n");
    while (tok := it.next()) {
        if (n >= 4) break;
        toks[n] = tok;
        n += 1;
    }
    let ax_x = MaskPosAxis{};
    let ax_y = MaskPosAxis{};
    let has_x = false;
    let has_y = false;
    if (n == 0) return MaskPosPair{ x: ax_x, y: ax_y };
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const t = toks[i];
        if (std.ascii.eqlIgnoreCase(t, "left")) {
            ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
            has_x = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "right")) {
            ax_x = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
            has_x = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_x = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "top")) {
            ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 0.0 };
            has_y = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "bottom")) {
            ax_y = MaskPosAxis{ from_end: true, is_percent: true, value: 0.0 };
            has_y = true;
            if (i + 1 < n) {
                if (off := parseMaskPosOffset(toks[i + 1])) {
                    ax_y = MaskPosAxis{ from_end: true, is_percent: off.is_percent, value: off.value };
                    i += 1;
                }
            }
        } else if (std.ascii.eqlIgnoreCase(t, "center")) {
            if (i == 0 && n == 1) {
                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                has_x = true;
                has_y = true;
            } else if (i == 0) {
                ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                has_x = true;
            } else {
                ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
                has_y = true;
            }
        } else if (off := parseMaskPosOffset(t)) {
            if (i == 0) {
                ax_x = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                has_x = true;
            } else {
                ax_y = MaskPosAxis{ from_end: false, is_percent: off.is_percent, value: off.value };
                has_y = true;
            }
        }
    }
    if (has_x && !has_y) {
        ax_y = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
    } else if (!has_x && has_y) {
        ax_x = MaskPosAxis{ from_end: false, is_percent: true, value: 50.0 };
    }
    return MaskPosPair{ x: ax_x, y: ax_y };
}


pub fn filterOpIdentity(kind: FilterOpKind): f32 {
    return switch (kind) {
        .Brightness, .Contrast, .Opacity, .Saturate => 1.0,
        else => 0.0,
    };
}

fn filterLenUnitToPx(val: f32, unit: FilterLengthUnit): f32 {
    return switch (unit) {
        .px => val,
        .em, .rem => val * 16.0,
    };
}

fn filterAngleUnitToDeg(val: f32, unit: FilterAngleUnit): f32 {
    return switch (unit) {
        .deg => val,
        .rad => val * (180.0 / 3.14159265358979323846),
        .grad => val * 0.9,
        .turn => val * 360.0,
    };
}

pub fn parseFilterChain(val_str: []const u8): FilterChain {
    let chain = FilterChain{};
    const tv = std.mem.trim(u8, val_str, " \t\r\n");
    if (tv.len == 0 || std.ascii.eqlIgnoreCase(tv, "none") || std.ascii.eqlIgnoreCase(tv, "initial") || std.ascii.eqlIgnoreCase(tv, "unset")) {
        return chain;
    }
    const parsed = CssFilterList.parse(tv) ?? return chain;
    if (parsed.is_none) return chain;
    let i: usize = 0;
    while (i < parsed.len) : (i += 1) {
        const f = parsed.items[i];
        if (f.kind == CssFilterKind.url) {
            const u = f.url_ref;
            if (u.len > 1 && u[0] == '#') {
                chain.url_id = u[1..];
            } else if (u.len > 0) {
                chain.url_id = u;
            }
            continue;
        }
        if (@as(usize, chain.count) >= 12) continue;
        let op = FilterOp{};
        switch (f.kind) {
            .blur => {
                op = FilterOp{ kind: FilterOpKind.Blur, amount: @max(0.0, filterLenUnitToPx(f.value, f.len_unit)) };
            },
            .brightness => {
                op = FilterOp{ kind: FilterOpKind.Brightness, amount: f.value };
            },
            .contrast => {
                op = FilterOp{ kind: FilterOpKind.Contrast, amount: f.value };
            },
            .grayscale => {
                op = FilterOp{ kind: FilterOpKind.Grayscale, amount: f.value };
            },
            .hue_rotate => {
                op = FilterOp{ kind: FilterOpKind.HueRotate, amount: filterAngleUnitToDeg(f.value, f.angle_unit) };
            },
            .invert => {
                op = FilterOp{ kind: FilterOpKind.Invert, amount: f.value };
            },
            .opacity => {
                op = FilterOp{ kind: FilterOpKind.Opacity, amount: f.value };
            },
            .saturate => {
                op = FilterOp{ kind: FilterOpKind.Saturate, amount: f.value };
            },
            .sepia => {
                op = FilterOp{ kind: FilterOpKind.Sepia, amount: f.value };
            },
            .drop_shadow => {
                const ds = f.shadow;
                let color = CssColor.rgb(0, 0, 0);
                let has_color = false;
                if (ds.color.len > 0) {
                    if (std.ascii.eqlIgnoreCase(ds.color, "currentcolor")) {
                        has_color = true;
                    } else if (c := CssColor.parse(ds.color)) {
                        color = c;
                        has_color = true;
                    } else {
                        continue;
                    }
                }
                const blur_px = if (ds.has_blur) filterLenUnitToPx(ds.blur, ds.blur_unit) else 0.0;
                op = FilterOp{
                    kind: FilterOpKind.DropShadow,
                    amount: blur_px,
                    offset_x: filterLenUnitToPx(ds.x_offset, ds.x_unit),
                    offset_y: filterLenUnitToPx(ds.y_offset, ds.y_unit),
                    blur_radius: blur_px,
                    color: color,
                    has_color: has_color,
                };
            },
            .url => {},
        }
        if (op.kind != FilterOpKind.None) {
            chain.ops[@as(usize, chain.count)] = op;
            chain.count += 1;
        }
    }
    return chain;
}

pub fn parseWillChangeBackdropRoot(val_str: []const u8): bool {
    let it = std.mem.splitScalar(u8, val_str, ',');
    while (part := it.next()) {
        const p = std.mem.trim(u8, part, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(p, "filter")
            || std.ascii.eqlIgnoreCase(p, "backdrop-filter")
            || std.ascii.eqlIgnoreCase(p, "opacity")
            || std.ascii.eqlIgnoreCase(p, "transform")
            || std.ascii.eqlIgnoreCase(p, "mix-blend-mode")
            || std.ascii.eqlIgnoreCase(p, "isolation")
            || std.ascii.eqlIgnoreCase(p, "clip-path")
            || std.ascii.eqlIgnoreCase(p, "mask")
            || std.ascii.eqlIgnoreCase(p, "mask-image")
            || std.ascii.eqlIgnoreCase(p, "perspective"))
        {
            return true;
        }
    }
    return false;
}

pub fn extractFirstCssUrl(val_str: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + 4 <= val_str.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(val_str[i .. i + 4], "url(")) {
            let j = i + 4;
            while (j < val_str.len && val_str[j] != ')') : (j += 1) {}
            if (j >= val_str.len) return null;
            let inner = std.mem.trim(u8, val_str[i + 4 .. j], " \t\r\n");
            if (inner.len >= 2 && ((inner[0] == '"' && inner[inner.len - 1] == '"') || (inner[0] == '\'' && inner[inner.len - 1] == '\''))) {
                inner = inner[1 .. inner.len - 1];
            }
            return std.mem.trim(u8, inner, " \t\r\n");
        }
    }
    return null;
}

pub fn extractFirstCssGradient(val_str: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < val_str.len) : (i += 1) {
        const rest = val_str[i..];
        const is_lin = rest.len >= 16 && std.ascii.startsWithIgnoreCase(rest, "linear-gradient(");
        const is_rlin = rest.len >= 26 && std.ascii.startsWithIgnoreCase(rest, "repeating-linear-gradient(");
        const is_rad = rest.len >= 16 && std.ascii.startsWithIgnoreCase(rest, "radial-gradient(");
        if (is_lin || is_rlin || is_rad) {
            let j = i;
            let depth: i32 = 0;
            let started = false;
            while (j < val_str.len) : (j += 1) {
                if (val_str[j] == '(') {
                    depth += 1;
                    started = true;
                } else if (val_str[j] == ')') {
                    depth -= 1;
                    if (started && depth == 0) {
                        return val_str[i .. j + 1];
                    }
                }
            }
            return null;
        }
    }
    return null;
}

pub fn parseCssFilterImage(val_str: []const u8): ParsedCssFilterImage? {
    let i: usize = 0;
    let pdepth: usize = 0;
    let in_sq = false;
    let in_dq = false;
    while (i < val_str.len) : (i += 1) {
        const ch = val_str[i];
        if (in_sq) {
            if (ch == '\\' && i + 1 < val_str.len) { i += 1; continue; }
            if (ch == '\'') in_sq = false;
            continue;
        }
        if (in_dq) {
            if (ch == '\\' && i + 1 < val_str.len) { i += 1; continue; }
            if (ch == '"') in_dq = false;
            continue;
        }
        if (ch == '\'') { in_sq = true; continue; }
        if (ch == '"') { in_dq = true; continue; }
        if (ch == '(') { pdepth += 1; continue; }
        if (ch == ')') { if (pdepth > 0) pdepth -= 1; continue; }
        if (pdepth == 0 && i + 7 <= val_str.len && std.ascii.startsWithIgnoreCase(val_str[i..], "filter(")) {
            if (i > 0) {
                const prev = val_str[i - 1];
                const is_ident_prev = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9') || prev == '-' || prev == '_';
                if (is_ident_prev) continue;
            }
            const body_start = i + 7;
            let j = body_start;
            let depth: usize = 1;
            let b_sq = false;
            let b_dq = false;
            let comma_pos: usize? = null;
            while (j < val_str.len && depth > 0) : (j += 1) {
                const c2 = val_str[j];
                if (b_sq) {
                    if (c2 == '\\' && j + 1 < val_str.len) { j += 1; continue; }
                    if (c2 == '\'') b_sq = false;
                    continue;
                }
                if (b_dq) {
                    if (c2 == '\\' && j + 1 < val_str.len) { j += 1; continue; }
                    if (c2 == '"') b_dq = false;
                    continue;
                }
                if (c2 == '\'') { b_sq = true; continue; }
                if (c2 == '"') { b_dq = true; continue; }
                if (c2 == '(') {
                    depth += 1;
                } else if (c2 == ')') {
                    depth -= 1;
                    if (depth == 0) break;
                } else if (c2 == ',' && depth == 1 && comma_pos == null) {
                    comma_pos = j;
                }
            }
            if (depth != 0) return null;
            if (cp := comma_pos) {
                const img_s = std.mem.trim(u8, val_str[body_start..cp], " \t\r\n");
                const flt_s = std.mem.trim(u8, val_str[cp + 1 .. j], " \t\r\n");
                if (img_s.len == 0) return null;
                return ParsedCssFilterImage{
                    image_str: img_s,
                    chain: parseFilterChain(flt_s),
                };
            }
            return null;
        }
    }
    return null;
}


pub fn parseTransformOriginToken(tok: []const u8, is_y: bool, out_val: *f32, out_is_px: *bool): bool {
    const s = std.mem.trim(u8, tok, " \t\r\n");
    if (s.len == 0) return false;
    if (std.ascii.eqlIgnoreCase(s, "center")) {
        out_val.* = 0.5;
        out_is_px.* = false;
        return true;
    }
    if (!is_y) {
        if (std.ascii.eqlIgnoreCase(s, "left")) {
            out_val.* = 0.0;
            out_is_px.* = false;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(s, "right")) {
            out_val.* = 1.0;
            out_is_px.* = false;
            return true;
        }
    } else {
        if (std.ascii.eqlIgnoreCase(s, "top")) {
            out_val.* = 0.0;
            out_is_px.* = false;
            return true;
        }
        if (std.ascii.eqlIgnoreCase(s, "bottom")) {
            out_val.* = 1.0;
            out_is_px.* = false;
            return true;
        }
    }
    if (s[s.len - 1] == '%') {
        if (pct := std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch null) {
            out_val.* = pct / 100.0;
            out_is_px.* = false;
            return true;
        }
        return false;
    }
    if (s.len > 2 && std.ascii.eqlIgnoreCase(s[s.len - 2 ..], "px")) {
        if (px := std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch null) {
            out_val.* = px;
            out_is_px.* = true;
            return true;
        }
        return false;
    }
    if (std.mem.eql(u8, s, "0")) {
        out_val.* = 0.0;
        out_is_px.* = true;
        return true;
    }
    if (v := std.fmt.parseFloat(f32, s) catch null) {
        if (v == 0.0) {
            out_val.* = 0.0;
            out_is_px.* = true;
            return true;
        }
    }
    return false;
}


pub fn parseBoxQuad(val_str: []const u8): BoxQuad? {
    let items: [4]LengthPercentageOrAuto = [LengthPercentageOrAuto.zeroPx(); 4];
    let count: usize = 0;
    let i: usize = 0;
    const s = std.mem.trim(u8, val_str, " \t\r\n");
    while (i < s.len && count < 4) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        let depth: i32 = 0;
        while (i < s.len) : (i += 1) {
            const c = s[i];
            if (c == '(') {
                depth += 1;
            } else if (c == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) {
                break;
            }
        }
        const tok = s[start..i];
        if (tok.len > 0) {
            if (parsed := LengthPercentageOrAuto.parse(tok)) {
                items[count] = parsed;
                count += 1;
            } else {
                return null;
            }
        }
    }
    if (count == 0) return null;
    if (count == 1) {
        return BoxQuad{ top: items[0], right: items[0], bottom: items[0], left: items[0] };
    }
    if (count == 2) {
        return BoxQuad{ top: items[0], right: items[1], bottom: items[0], left: items[1] };
    }
    if (count == 3) {
        return BoxQuad{ top: items[0], right: items[1], bottom: items[2], left: items[1] };
    }
    return BoxQuad{ top: items[0], right: items[1], bottom: items[2], left: items[3] };
}

pub fn parseBorderWidthToken(val_str: []const u8, root_font_px: f32): f32 {
    let style_it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
    while (tok := style_it.next()) {
        if (std.ascii.eqlIgnoreCase(tok, "none") || std.ascii.eqlIgnoreCase(tok, "hidden")) {
            return 0.0;
        }
    }
    let it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
    while (tok := it.next()) {
        if (std.ascii.eqlIgnoreCase(tok, "thin")) return 1.0;
        if (std.ascii.eqlIgnoreCase(tok, "medium")) return 3.0;
        if (std.ascii.eqlIgnoreCase(tok, "thick")) return 5.0;
        if (len_v := CssLength.parse(tok)) {
            return @floatCast(len_v.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
        }
        if (vp := parseViewportLength(tok)) {
            return @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), false));
        }
    }
    return 0.0;
}

/// Parses a color value either directly (`#2563eb`, `rgb(1, 2, 3)`) or from a shorthand (`1px solid #2563eb`).
pub fn parseColorTokenFromShorthand(val_str: []const u8): CssColor? {
    const s = std.mem.trim(u8, val_str, " \t\r\n");
    if (direct := CssColor.parse(s)) {
        return direct;
    }
    // Check for `rgb(...)` / `rgba(...)` / `hsl(...)` functional notation inside shorthand
    if (paren_open := std.mem.indexOfScalar(u8, s, '(')) {
        if (paren_close := std.mem.indexOfScalarPos(u8, s, paren_open, ')')) {
            let start = paren_open;
            while (start > 0 && s[start - 1] != ' ' && s[start - 1] != '\t') : (start -= 1) {}
            if (func_color := CssColor.parse(s[start .. paren_close + 1])) {
                return func_color;
            }
        }
    }
    let pos: usize = 0;
    while (tok := nextCssValueToken(s, &pos)) {
        if (std.ascii.eqlIgnoreCase(tok, "solid") ||
            std.ascii.eqlIgnoreCase(tok, "dashed") ||
            std.ascii.eqlIgnoreCase(tok, "dotted") ||
            std.ascii.eqlIgnoreCase(tok, "double") ||
            std.ascii.eqlIgnoreCase(tok, "none") ||
            std.ascii.eqlIgnoreCase(tok, "hidden") ||
            std.ascii.eqlIgnoreCase(tok, "thin") ||
            std.ascii.eqlIgnoreCase(tok, "medium") ||
            std.ascii.eqlIgnoreCase(tok, "thick")) {
            continue;
        }
        if (std.ascii.startsWithIgnoreCase(tok, "linear-gradient(") ||
            std.ascii.startsWithIgnoreCase(tok, "radial-gradient(") ||
            std.ascii.startsWithIgnoreCase(tok, "conic-gradient(") ||
            std.ascii.startsWithIgnoreCase(tok, "url(")) {
            continue;
        }
        if (c := CssColor.parse(tok)) {
            return c;
        }
    }
    return null;
}


pub struct CascadeGapCalc {
    has_calc: bool = false;
    px: f32 = 0.0;
    pct: f32 = 0.0;
}

pub fn cascadeParseGapCalc(raw: []const u8, font_px: f32, root_font_px: f32): CascadeGapCalc {
    let out = CascadeGapCalc{};
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 6) return out;
    if (!std.ascii.eqlIgnoreCase(s[0..5], "calc(") || s[s.len - 1] != ')') return out;
    const inner = std.mem.trim(u8, s[5 .. s.len - 1], " \t\r\n");
    if (inner.len == 0) return out;
    let px_sum: f32 = 0.0;
    let pct_sum: f32 = 0.0;
    let sign: f32 = 1.0;
    let i: usize = 0;
    let any_term = false;
    while (i < inner.len) {
        while (i < inner.len && (inner[i] == ' ' || inner[i] == '\t' || inner[i] == '\r' || inner[i] == '\n')) : (i += 1) {}
        if (i >= inner.len) break;
        if (inner[i] == '+') {
            sign = 1.0;
            i += 1;
            continue;
        }
        if (inner[i] == '-') {
            if (i + 1 < inner.len && (inner[i + 1] == ' ' || inner[i + 1] == '\t')) {
                sign = -1.0;
                i += 1;
                continue;
            }
        }
        const start = i;
        while (i < inner.len && inner[i] != ' ' && inner[i] != '\t' && inner[i] != '\r' && inner[i] != '\n') : (i += 1) {}
        const tok = inner[start..i];
        if (tok.len == 0) continue;
        if (tok.len == 1 && tok[0] == '+') {
            sign = 1.0;
            continue;
        }
        if (tok.len == 1 && tok[0] == '-') {
            sign = -1.0;
            continue;
        }
        if (l := CssLength.parse(tok)) {
            any_term = true;
            if (l.unit == CssUnit.Percent) {
                const pct_v: f32 = @floatCast(l.value);
                pct_sum += sign * (pct_v / 100.0);
            } else if (l.unit == CssUnit.Em) {
                const em_v: f32 = @floatCast(l.value);
                px_sum += sign * em_v * font_px;
            } else {
                const px_v: f32 = @floatCast(l.toPx(@as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
                px_sum += sign * px_v;
            }
            sign = 1.0;
        } else if (vp := parseViewportLength(tok)) {
            any_term = true;
            const vp_px: f32 = @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), false));
            px_sum += sign * vp_px;
            sign = 1.0;
        } else {
            return CascadeGapCalc{};
        }
    }
    if (!any_term) return out;
    out.has_calc = true;
    out.px = px_sum;
    out.pct = pct_sum;
    return out;
}

